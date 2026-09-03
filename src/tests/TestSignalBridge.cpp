// 20260903 ZJH 桥：工位线程上的发布回调 → 主线程信号，整条记录（含帧与显示包指针）零拷贝到达
#include <doctest/doctest.h>
#include "SignalBridge.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QThread>
#include <thread>
using namespace quartz::vision;
TEST_CASE("SignalBridge: 跨线程发布在主线程发信号，记录字段、帧与显示包指针原样到达") {
    quartz::ui::SignalBridge bridge;
    int nCalls = 0;
    quartz::ui::RecordView last;
    Qt::HANDLE hSignalThread = nullptr;
    QObject::connect(&bridge, &quartz::ui::SignalBridge::recordReady, &bridge,
                     [&](const quartz::ui::RecordView& v) { ++nCalls; last = v; hSignalThread = QThread::currentThreadId(); });
    RecordPublisher publish = bridge.publisher();
    auto pFrame = std::make_shared<quartz::abi::Frame>();
    pFrame->hoImage.GenImageConst("byte", 64, 48);
    std::thread worker([&] {
        for (quint64 i = 1; i <= 5; ++i) {
            RunRecord rec;
            rec.strStation = "工位X";
            rec.nRunSeq = i;
            rec.bHasFrame = true;
            rec.report.bOk = true;
            rec.bOk = (i % 2 == 1);
            rec.pFrame = pFrame;
            auto pPack = std::make_shared<DisplayPack>();
            pPack->bOk = rec.bOk;
            pPack->nodes.push_back({QStringLiteral("模板"), quartz::abi::ToolStatus::Ok, 100});
            rec.pDisplay = pPack;
            publish(rec);
        }
    });
    worker.join();
    QElapsedTimer timer;
    timer.start();
    while (nCalls < 5 && timer.elapsed() < 2000) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);   // 20260903 ZJH 信号是 queued 的，要泵事件
    CHECK(nCalls == 5);
    CHECK(last.strStation == "工位X");
    CHECK(last.nRunSeq == 5);
    CHECK(last.bOk);
    CHECK(last.bEngineOk);
    REQUIRE(last.pFrame);
    CHECK(last.pFrame->hoImage.Width() == 64);
    REQUIRE(last.pDisplay);
    CHECK(last.pDisplay->nodes.size() == 1);
    CHECK(pFrame.use_count() == 2);                            // 20260903 ZJH 只有测试自己 + last 持着：队列里的 4 份已随事件消费释放
    CHECK(hSignalThread == QThread::currentThreadId());        // 在主线程发出，不在 worker 线程
}
