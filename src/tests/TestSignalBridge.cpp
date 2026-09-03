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
    // 20260904 ZJH 终审 I4 之后条数改成正好等于在途上限：本用例全程不泵事件，超过上限的记录会被**故意**摘掉帧
    // （那是另一个用例的正题）。这里要验的是「带帧的正常投递」，所以停在上限上，别让两条规则在一个用例里打架
    const quint64 nCap = static_cast<quint64>(quartz::ui::SignalBridge::kMaxInFlight);
    std::thread worker([&] {
        for (quint64 i = 1; i <= nCap; ++i) {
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
    while (nCalls < static_cast<int>(nCap) && timer.elapsed() < 2000) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);   // 20260903 ZJH 信号是 queued 的，要泵事件
    CHECK(nCalls == static_cast<int>(nCap));
    CHECK(last.strStation == "工位X");
    CHECK(last.nRunSeq == nCap);
    // 20260904 ZJH 末条件号是偶数 → bOk=false 而 bEngineOk=true：正好证明两个口径是分别拷过来的，不是同一个值
    CHECK_FALSE(last.bOk);
    CHECK(last.bEngineOk);
    REQUIRE(last.pFrame);
    CHECK(last.pFrame->hoImage.Width() == 64);
    REQUIRE(last.pDisplay);
    CHECK(last.pDisplay->nodes.size() == 1);
    CHECK(pFrame.use_count() == 2);                            // 20260903 ZJH 只有测试自己 + last 持着：队列里的其余份已随事件消费释放
    CHECK(bridge.inFlight() == 0);                             // 20260904 ZJH 在途计数消费完归零，为下一批腾出额度
    CHECK(hSignalThread == QThread::currentThreadId());        // 在主线程发出，不在 worker 线程
}

// 20260904 ZJH 终审 I4：已投递未消费的桥事件原本是一个**无界**的持帧方。主线程一被挡住（模态框、ROI 拖拽、
// HWindow 重绘），事件就堆积，每个都钉住一块相机池块，池空即采集侧丢帧，而检测机漏件是严重后果。
// 本用例就是「主线程堵着」：一口气发布 kMaxInFlight+3 条**一次事件都不泵**，然后验两件事——
// ① 上限之上的记录不再带帧（持帧方有界了）；② 但事件本身照发，计数、bOk、显示包一条不少（界面不缺拍）
TEST_CASE("SignalBridge: 在途上限之上只丢帧不丢记录，计数与显示包照常到达") {
    quartz::ui::SignalBridge bridge;
    std::vector<quartz::ui::RecordView> vecGot;
    QObject::connect(&bridge, &quartz::ui::SignalBridge::recordReady, &bridge,
                     [&](const quartz::ui::RecordView& v) { vecGot.push_back(v); });
    RecordPublisher publish = bridge.publisher();
    auto pFrame = std::make_shared<quartz::abi::Frame>();
    pFrame->hoImage.GenImageConst("byte", 8, 8);
    const int nCap = quartz::ui::SignalBridge::kMaxInFlight;
    const int nPost = nCap + 3;
    for (int i = 1; i <= nPost; ++i) {                          // 20260904 ZJH 全程不泵事件：模拟主线程被挡住
        RunRecord rec;
        rec.strStation = "工位Y";
        rec.nRunSeq = static_cast<quint64>(i);
        rec.bHasFrame = true;                                  // 每一轮都是有帧的正常运行，不是超时记录
        rec.bOk = true;
        rec.report.bOk = true;
        rec.pFrame = pFrame;
        auto pPack = std::make_shared<DisplayPack>();
        pPack->bOk = true;
        pPack->nodes.push_back({QStringLiteral("模板"), quartz::abi::ToolStatus::Ok, 100, true});
        rec.pDisplay = pPack;
        publish(rec);
    }
    CHECK(bridge.inFlight() == nPost);                          // 一条都没被消费，全在队列里
    CHECK(pFrame.use_count() == 1 + nCap);                      // 测试自己 1 份 + 队列里只有前 nCap 条带帧
    QElapsedTimer timer;
    timer.start();
    while (static_cast<int>(vecGot.size()) < nPost && timer.elapsed() < 2000) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    REQUIRE(static_cast<int>(vecGot.size()) == nPost);          // 事件一条不少
    CHECK(bridge.inFlight() == 0);                              // 消费完计数归零，不泄漏
    for (int i = 0; i < nCap; ++i) CHECK(vecGot[static_cast<size_t>(i)].pFrame);
    for (int i = nCap; i < nPost; ++i) {
        const quartz::ui::RecordView& v = vecGot[static_cast<size_t>(i)];
        CHECK_FALSE(v.pFrame);                                  // 上限之上：没有像素
        CHECK(v.bHasFrame);                                     // 但「这一轮本来有帧」的事实照留，节流器不会误记成超时
        CHECK(v.bOk);
        CHECK(v.nRunSeq == static_cast<quint64>(i + 1));
        REQUIRE(v.pDisplay);
        CHECK(v.pDisplay->nodes.size() == 1);
    }
    CHECK(pFrame.use_count() == 1 + nCap);                      // 测试自己 + vecGot 里前 nCap 条
}
