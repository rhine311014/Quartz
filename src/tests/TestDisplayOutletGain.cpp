// 20260913 ZJH HC2-T3：显示出口的**收益证明**。
//
// 前两个任务分别给了内核（ImageReducer）与线程（DisplayWorker），但「挪到工作线程有没有用」
// 这件事本身还没有被任何一条用例钉住。本文件就干这一件事：把同一批帧分别按两条路走一遍，
// 量**界面线程被占用了多久**——
//   路径 A（今天的做法）：界面线程自己降采样，那正是 GlImageView 每换一张底图做的事；
//   路径 B（本切片）：交给 DisplayWorker，界面线程只负责收结果。
// 判据不是「B 比 A 快」（总 CPU 其实差不多，活没变少，只是换了条线程做），
// 而是「**界面线程的占用降了一个数量级**」——那才是界面卡不卡的决定因素。
//
// 另一条判据同样要紧：B 路径下源帧被放掉，**相机池块不再被显示方长期扣着**。
#include "DisplayWorker.h"
#include "Frame.h"
#include "ImageReducer.h"
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QSignalSpy>
#include <QThread>
#include <HalconCpp.h>

using namespace quartz::ui;
using namespace quartz::abi;
using namespace HalconCpp;

namespace {

// 20260913 ZJH 用带噪纹理而不是纯色：纯色图会让重采样走捷径，量出来偏乐观
FramePtr makeTexturedFrame(int nW, int nH, const std::shared_ptr<int>& pMarker) {
    auto pF = std::make_shared<Frame>();
    pF->strCamera = QStringLiteral("Bench");
    pF->pKeepAlive = pMarker;
    HImage hoImg;
    hoImg.GenImageConst("byte", nW, nH);
    pF->hoImage = hoImg.AddNoiseWhite(60);
    return pF;
}

RecordView viewOf(const FramePtr& pFrame) {
    RecordView v;
    v.strStation = QStringLiteral("工位1");
    v.bHasFrame = true;
    v.pFrame = pFrame;
    return v;
}

}

TEST_CASE("显示出口收益：界面线程占用降一个数量级，且源帧被放掉") {
    // 20260913 ZJH 图幅取 4096×3072（12 MP）。不取 29/150 MP 是因为**用例要能天天跑**：
    // 12 MP 已经足够把两条路径的差别拉开到数量级，而单次耗时还在几十毫秒量级，
    // 全量用例不会因为这一条变慢太多。真机规模的数在 HC2 设计 §2（独立探针，29/150 MP）
    const int nW = 4096, nH = 3072;
    const int nFrames = 6;
    const QSize vpSize(1280, 960);

    // ---- 路径 A：界面线程自己降采样（今天的做法）----
    qint64 nUiUsA = 0;
    {
        auto pMarker = std::make_shared<int>(1);
        QVector<FramePtr> vecFrames;
        for (int i = 0; i < nFrames; ++i) vecFrames.push_back(makeTexturedFrame(nW, nH, pMarker));
        QElapsedTimer t;
        t.start();
        for (const FramePtr& pF : vecFrames) {
            DisplayImage img;
            QString strErr;
            REQUIRE_MESSAGE(ImageReducer::reduceTo(pF->hoImage, vpSize.width(), vpSize.height(), &img, &strErr),
                            strErr.toStdString());
        }
        nUiUsA = t.nsecsElapsed() / 1000;   // 全部落在**本线程**（模拟界面线程）
    }

    // ---- 路径 B：交给 DisplayWorker，界面线程只收结果 ----
    qint64 nUiUsB = 0;
    long nMarkerAfter = 0, nMarkerBase = 0;
    {
        auto pMarker = std::make_shared<int>(2);
        nMarkerBase = pMarker.use_count();
        QVector<FramePtr> vecFrames;
        for (int i = 0; i < nFrames; ++i) vecFrames.push_back(makeTexturedFrame(nW, nH, pMarker));

        DisplayWorker worker;
        worker.setEnabled(true);
        worker.setViewportSize(QStringLiteral("工位1"), vpSize);
        QSignalSpy spy(&worker, &DisplayWorker::reduced);
        worker.start();

        // 20260913 ZJH 逐帧提交并等它处理完再提交下一帧——本用例要量的是「每帧的界面线程开销」，
        // 一次性灌进去会触发覆盖即丢（那是 TestDisplayWorker ① 的事），量不到逐帧成本
        QElapsedTimer tUi;
        qint64 nAccUs = 0;
        for (int i = 0; i < nFrames; ++i) {
            tUi.restart();
            worker.submit(viewOf(vecFrames[i]));
            nAccUs += tUi.nsecsElapsed() / 1000;      // submit 在界面线程上的开销
            // 等这一条出来（processEvents 的时间**不计入**：那是界面本来就要做的事件派发，
            // 不是显示出口强加的开销）
            const int nWant = i + 1;
            QElapsedTimer tw; tw.start();
            while (spy.count() < nWant && tw.elapsed() < 20000) {
                QCoreApplication::processEvents();
                QThread::msleep(1);
            }
            REQUIRE(spy.count() >= nWant);
        }
        nUiUsB = nAccUs;

        worker.stop();
        QCoreApplication::processEvents();

        // 每一条都真的缩了，而且源帧被放掉
        for (int i = 0; i < nFrames; ++i) {
            const RecordView out = spy.at(i).at(0).value<RecordView>();
            REQUIRE(out.pReduced);
            CHECK(out.pReduced->nSrcWidth == nW);
            CHECK_FALSE(out.pFrame);
        }
        vecFrames.clear();
        nMarkerAfter = pMarker.use_count();
    }

    INFO("界面线程占用：A(自己降采样) " << nUiUsA << " us   B(交给出口) " << nUiUsB << " us");
    CHECK(nUiUsA > 0);
    // 20260913 ZJH 核心判据：界面线程占用降一个数量级以上。门槛给 10 倍（实测约两到三个数量级），
    // 留足余量是因为这条用例要在各种负载下天天跑，不是性能基准
    CHECK(nUiUsB * 10 < nUiUsA);

    // 20260913 ZJH 第二条判据：出口走完之后，没有任何一帧还被显示方扣着。
    // 保活标记的引用计数回到只剩测试自己那一份——这就是「池块当场归还」在用例里的样子
    CHECK(nMarkerAfter == nMarkerBase);
}
