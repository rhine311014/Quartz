// 20260913 ZJH HC2-T2：显示出口的工作线程。四组判据各照住一个设计选择——
//   ① **每工位一槽、覆盖即丢**：显示只关心最新一帧，给显示排队排出来的都是过时画面，
//      而且每条都钉着一块相机池块；
//   ② **产出小图之后放掉源帧**：这是整条出口的收益所在，不放掉就只是把工作挪了个线程；
//   ③ **降采样真的不在调用线程上**：用「调用线程几乎不花时间、而降采样确实发生了」来钉；
//   ④ 出口关着 / 没帧 / 失败三条路都**原样放行**，绝不让显示出口把一帧彻底吞掉。
#include "DisplayWorker.h"
#include "Frame.h"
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

// 20260913 ZJH 造一帧。hoImage 用 HALCON 自有内存（不接池）——本测试关心的是出口的行为，
// 不是池的账；pKeepAlive 用一个带标记的 shared_ptr，用它的引用计数验证「源帧真的被放掉了」
FramePtr makeFrame(const QString& strCamera, int nW, int nH, std::shared_ptr<int> pMarker) {
    auto pF = std::make_shared<Frame>();
    pF->strCamera = strCamera;
    pF->pKeepAlive = std::move(pMarker);
    HImage hoImg;
    hoImg.GenImageConst("byte", nW, nH);
    pF->hoImage = hoImg;
    return pF;
}

RecordView makeView(const QString& strStation, const FramePtr& pFrame) {
    RecordView v;
    v.strStation = strStation;
    v.bHasFrame = static_cast<bool>(pFrame);
    v.pFrame = pFrame;
    return v;
}

// 20260913 ZJH 等信号攒够条数或超时。不用 QSignalSpy::wait 的原因：它一次只等一个信号，
// 而这里要等「处理完 N 条」，逐个等会把超时预算乘上 N
bool waitFor(QSignalSpy& spy, int nCount, int nTimeoutMs) {
    QElapsedTimer t;
    t.start();
    while (spy.count() < nCount && t.elapsed() < nTimeoutMs) {
        QCoreApplication::processEvents();
        QThread::msleep(2);
    }
    return spy.count() >= nCount;
}

}

TEST_CASE("显示出口 ①: 每工位一槽，来不及处理的被新的覆盖并计丢弃") {
    DisplayWorker worker;
    worker.setEnabled(true);
    worker.setViewportSize(QStringLiteral("工位1"), QSize(320, 240));
    QSignalSpy spy(&worker, &DisplayWorker::reduced);
    worker.start();

    // 20260913 ZJH 连灌 20 条同工位的记录。工作线程每处理一条要真做一次降采样，
    // 灌得比它快，中间那些应当被覆盖掉——**不是**排队等着逐条处理
    auto pMarker = std::make_shared<int>(1);
    for (int i = 0; i < 20; ++i) {
        worker.submit(makeView(QStringLiteral("工位1"), makeFrame(QStringLiteral("Cam1"), 1600, 1200, pMarker)));
    }
    // 等它把最后一条处理完
    QElapsedTimer t; t.start();
    while (t.elapsed() < 5000) {
        QCoreApplication::processEvents();
        if (worker.stats().nIn == 20 && worker.stats().nOut + worker.stats().nDropped >= 20) break;
        QThread::msleep(5);
    }
    worker.stop();
    QCoreApplication::processEvents();

    const DisplayOutletStats st = worker.stats();
    INFO("in=" << st.nIn << " out=" << st.nOut << " dropped=" << st.nDropped);
    CHECK(st.nIn == 20);
    // 每一条要么被产出、要么被丢弃，账必须平——这一条能抓住"悄悄吞掉一帧"
    CHECK(st.nOut + st.nDropped == st.nIn);
    // 至少丢掉一些：20 条灌进去不可能条条都轮到（真轮到了说明覆盖逻辑没生效）
    CHECK(st.nDropped > 0);
}

TEST_CASE("显示出口 ②: 产出缩小图之后，源帧被放掉——池块当场归还") {
    DisplayWorker worker;
    worker.setEnabled(true);
    worker.setViewportSize(QStringLiteral("工位1"), QSize(320, 240));
    QSignalSpy spy(&worker, &DisplayWorker::reduced);
    worker.start();

    auto pMarker = std::make_shared<int>(42);
    const long nBefore = pMarker.use_count();
    worker.submit(makeView(QStringLiteral("工位1"), makeFrame(QStringLiteral("Cam1"), 1600, 1200, pMarker)));
    REQUIRE(waitFor(spy, 1, 5000));
    worker.stop();
    QCoreApplication::processEvents();

    const RecordView out = spy.at(0).at(0).value<RecordView>();
    REQUIRE(out.pReduced);                       // 真缩了
    CHECK(out.pReduced->nSrcWidth == 1600);
    CHECK(out.pReduced->nLevel > 0);
    CHECK_FALSE(out.pFrame);                     // **源帧已放掉**，这是本切片的收益所在
    // 保活标记的引用计数回到起点：除了测试自己这一份，没有别人还扣着那一帧
    CHECK(pMarker.use_count() == nBefore);

    // 缩小图在源帧没了之后仍然可读（像素是 HALCON 自有内存）
    CHECK(static_cast<int>(out.pReduced->hoImage.Width()) > 0);
}

TEST_CASE("显示出口 ③: 保留源帧的开关生效") {
    DisplayWorker worker;
    worker.setEnabled(true);
    worker.setKeepSourceFrame(true);             // 放大到 1:1 查细节的消费者要这个
    worker.setViewportSize(QStringLiteral("工位1"), QSize(320, 240));
    QSignalSpy spy(&worker, &DisplayWorker::reduced);
    worker.start();
    auto pMarker = std::make_shared<int>(7);
    worker.submit(makeView(QStringLiteral("工位1"), makeFrame(QStringLiteral("Cam1"), 1600, 1200, pMarker)));
    REQUIRE(waitFor(spy, 1, 5000));
    worker.stop();
    QCoreApplication::processEvents();
    const RecordView out = spy.at(0).at(0).value<RecordView>();
    REQUIRE(out.pReduced);
    CHECK(out.pFrame);                           // 这次留着
}

TEST_CASE("显示出口 ④: 关着 / 没帧 都原样放行，绝不吞帧") {
    // 出口关着（缺省态）：原样放行，pReduced 为空、pFrame 原样留着
    {
        DisplayWorker worker;
        CHECK_FALSE(worker.isEnabled());          // 缺省关，见 DisplayWorker.h
        QSignalSpy spy(&worker, &DisplayWorker::reduced);
        worker.start();
        auto pMarker = std::make_shared<int>(1);
        worker.submit(makeView(QStringLiteral("工位1"), makeFrame(QStringLiteral("Cam1"), 800, 600, pMarker)));
        REQUIRE(waitFor(spy, 1, 5000));
        worker.stop();
        QCoreApplication::processEvents();
        const RecordView out = spy.at(0).at(0).value<RecordView>();
        CHECK_FALSE(out.pReduced);
        CHECK(out.pFrame);
        CHECK(worker.stats().nPassThrough == 1);
    }
    // 开着但这一条根本没帧（桥在途超限只带计数不带像素，或软触发超时）：同样原样放行
    {
        DisplayWorker worker;
        worker.setEnabled(true);
        QSignalSpy spy(&worker, &DisplayWorker::reduced);
        worker.start();
        worker.submit(makeView(QStringLiteral("工位1"), FramePtr()));
        REQUIRE(waitFor(spy, 1, 5000));
        worker.stop();
        QCoreApplication::processEvents();
        const RecordView out = spy.at(0).at(0).value<RecordView>();
        CHECK_FALSE(out.pReduced);
        CHECK(worker.stats().nPassThrough == 1);
        CHECK(worker.stats().nFailed == 0);       // 没帧不是失败
    }
}

TEST_CASE("显示出口 ⑤: 降采样不在调用线程上，且耗时进了统计") {
    DisplayWorker worker;
    worker.setEnabled(true);
    worker.setViewportSize(QStringLiteral("工位1"), QSize(640, 480));
    QSignalSpy spy(&worker, &DisplayWorker::reduced);
    worker.start();

    auto pMarker = std::make_shared<int>(1);
    // 20260913 ZJH 4000×3000 缩到 640×480 要降三级，够慢到能量出差别
    const FramePtr pFrame = makeFrame(QStringLiteral("Cam1"), 4000, 3000, pMarker);
    QElapsedTimer t;
    t.start();
    worker.submit(makeView(QStringLiteral("工位1"), pFrame));
    const qint64 nSubmitUs = t.nsecsElapsed() / 1000;   // submit 在**调用线程**上花了多久

    REQUIRE(waitFor(spy, 1, 10000));
    worker.stop();
    QCoreApplication::processEvents();

    const DisplayOutletStats st = worker.stats();
    INFO("submit 耗时 " << nSubmitUs << " us；工作线程降采样 p50 " << st.nP50Us << " us");
    CHECK(st.nP50Us > 0);                         // 降采样确实发生了，而且计了时
    // 调用线程只是加了把锁塞进一个 map 再投递一次——必须比降采样本身快一个数量级以上。
    // 判据给得很松（10 倍），它要抓的是"降采样其实还在调用线程上跑"这种实现错，不是测性能
    CHECK(nSubmitUs * 10 < st.nP50Us);
}

// 20261026 ZJH P2-e2（设计 2026-10-26-quartz-p2e-production-design 裁定 P2e-6）：多相机检测工位的同组帧也经显示出口——网格副格画它们；
// 源帧照主帧的规矩放掉（不放掉的话副格那几台的池块被显示长期扣着）；某一台缩失败带着源帧放行
TEST_CASE("P2-e2 display outlet: the peers of a multi-camera frame are each reduced in camera order and their sources released with the main frame; keep-source keeps them; a peer that fails to reduce passes with its source") {
    for (const bool bKeep : {false, true}) {
        CAPTURE(bKeep);
        DisplayWorker worker;
        worker.setEnabled(true);
        worker.setKeepSourceFrame(bKeep);
        worker.setViewportSize(QStringLiteral("多"), QSize(320, 240));
        QSignalSpy spy(&worker, &DisplayWorker::reduced);
        worker.start();
        auto pMarkerMain = std::make_shared<int>(1);   // 20261026 ZJH 主帧（CamA）
        auto pMarkerB = std::make_shared<int>(2);      // 20261026 ZJH CamB
        auto pMarkerC = std::make_shared<int>(3);      // 20261026 ZJH CamC
        auto pMarkerD = std::make_shared<int>(4);      // 20261026 ZJH CamD：没有像素（缩不了）
        const long nB0 = pMarkerB.use_count();
        const long nC0 = pMarkerC.use_count();
        {
            auto pMain = std::const_pointer_cast<Frame>(makeFrame(QStringLiteral("CamA"), 1600, 1200, pMarkerMain));
            pMain->vecPeers.push_back(makeFrame(QStringLiteral("CamB"), 1200, 800, pMarkerB));
            pMain->vecPeers.push_back(makeFrame(QStringLiteral("CamC"), 800, 600, pMarkerC));
            auto pBad = std::make_shared<Frame>();   // 20261026 ZJH 没有像素的一台
            pBad->strCamera = QStringLiteral("CamD");
            pBad->pKeepAlive = pMarkerD;
            pMain->vecPeers.push_back(pBad);
            worker.submit(makeView(QStringLiteral("多"), pMain));
        }
        REQUIRE(waitFor(spy, 1, 5000));
        worker.stop();
        QCoreApplication::processEvents();
        const RecordView out = spy.at(0).at(0).value<RecordView>();
        REQUIRE(out.pReduced);
        REQUIRE(out.vecPeers.size() == 3);
        CHECK(out.vecPeers.at(0).strCamera == QStringLiteral("CamB"));
        CHECK(out.vecPeers.at(1).strCamera == QStringLiteral("CamC"));
        CHECK(out.vecPeers.at(2).strCamera == QStringLiteral("CamD"));
        REQUIRE(out.vecPeers.at(0).pReduced);
        REQUIRE(out.vecPeers.at(1).pReduced);
        CHECK(out.vecPeers.at(0).pReduced->nSrcWidth == 1200);   // 20261026 ZJH 各缩各的
        CHECK(out.vecPeers.at(1).pReduced->nSrcWidth == 800);
        CHECK_FALSE(out.vecPeers.at(2).pReduced);                // 20261026 ZJH 缩失败
        CHECK(out.vecPeers.at(2).pFrame);                        // 20261026 ZJH 带着源帧放行
        if (!bKeep) {
            CHECK_FALSE(out.pFrame);
            CHECK_FALSE(out.vecPeers.at(0).pFrame);
            CHECK_FALSE(out.vecPeers.at(1).pFrame);
            CHECK(pMarkerB.use_count() == nB0);   // 20261026 ZJH 同组那几台的池块也还了
            CHECK(pMarkerC.use_count() == nC0);
        } else {
            CHECK(out.pFrame);
            CHECK(out.vecPeers.at(0).pFrame);
            CHECK(out.vecPeers.at(1).pFrame);
        }
    }
}
