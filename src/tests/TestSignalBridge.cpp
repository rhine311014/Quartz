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

// 20260907 ZJH 终审修复波轮 2（简报项 3，对应 D10 阻塞项的用例）：钉住 SignalBridge.cpp 里 nLatencyUs 的
// 时钟纪元闸——(bHasFrame && delta>=0 && delta<60s) 三重条件才采用 nDoneTsUs-nFrameTsUs，任一条件不满足
// 都落到既有的 0 占位（该文件行内注释解释了为什么：插件相机的 nFrameTsUs 是厂商时间戳，与 nDoneTsUs 所属
// 的 foundation::nowUs() 不是同一个时钟纪元，差值可正可负）。四条子用例覆盖闸门的四个分支：
// ① 正常记录（有帧、差值 5000us 的小正数）——放行，原样相减；
// ② 超时记录（bHasFrame=false，没有帧，nFrameTsUs 保持默认 0）——不看差值，直接归零；
// ③ 差值为负（nDoneTsUs 早于 nFrameTsUs，纪元颠倒）——归零；
// ④ 差值超过 60 秒（纪元不一致的典型量级，远超真实产线端到端时延）——归零
TEST_CASE("SignalBridge: nLatencyUs 时钟纪元闸——正常放行，超时/负差值/超 60s 一律归零") {
    quartz::ui::SignalBridge bridge;
    std::vector<quartz::ui::RecordView> vecGot;
    QObject::connect(&bridge, &quartz::ui::SignalBridge::recordReady, &bridge,
                     [&](const quartz::ui::RecordView& v) { vecGot.push_back(v); });
    RecordPublisher publish = bridge.publisher();

    RunRecord recNormal;                           // ① 正常记录：两戳相差 5000us，闸门放行
    recNormal.strStation = "工位闸";
    recNormal.nRunSeq = 1;
    recNormal.bHasFrame = true;
    recNormal.report.bOk = true;
    recNormal.nFrameTsUs = 1'000'000;
    recNormal.nDoneTsUs  = 1'005'000;
    publish(recNormal);

    RunRecord recTimeout;                          // ② 超时记录：没有帧，nFrameTsUs 保持默认值 0
    recTimeout.strStation = "工位闸";
    recTimeout.nRunSeq = 2;
    recTimeout.bHasFrame = false;
    recTimeout.report.bOk = false;
    recTimeout.nDoneTsUs = 2'000'000;              // 若不看 bHasFrame，会跟默认值 0 相减算出 2 s 的假"耗时"（生产里 nowUs 量级下更是荒谬巨数）
    publish(recTimeout);

    RunRecord recNegative;                         // ③ 差值为负：插件相机纪元与 nowUs 不同源，先后顺序不保证
    recNegative.strStation = "工位闸";
    recNegative.nRunSeq = 3;
    recNegative.bHasFrame = true;
    recNegative.report.bOk = true;
    recNegative.nFrameTsUs = 5'000'000;
    recNegative.nDoneTsUs  = 4'999'000;            // 比 nFrameTsUs 还早
    publish(recNegative);

    RunRecord recTooLarge;                         // ④ 差值 > 60s：纪元不一致的典型表现，同样视为不可比
    recTooLarge.strStation = "工位闸";
    recTooLarge.nRunSeq = 4;
    recTooLarge.bHasFrame = true;
    recTooLarge.report.bOk = true;
    recTooLarge.nFrameTsUs = 0;
    recTooLarge.nDoneTsUs  = 60'000'001;
    publish(recTooLarge);

    QElapsedTimer timer;
    timer.start();
    while (static_cast<int>(vecGot.size()) < 4 && timer.elapsed() < 2000) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);   // 信号是 queued 的，要泵事件
    REQUIRE(static_cast<int>(vecGot.size()) == 4);
    CHECK(vecGot[0].nLatencyUs == 5000);            // ① 放行：1'005'000 - 1'000'000
    CHECK(vecGot[1].nLatencyUs == 0);               // ② 超时无帧：归零
    CHECK(vecGot[2].nLatencyUs == 0);               // ③ 负差值：归零
    CHECK(vecGot[3].nLatencyUs == 0);               // ④ 超 60s：归零
}

// 20261015 ZJH Q13c-T2：开放结果的值随记录原样到界面线程（编辑器「配方参数和结果」页的最近值就读它）
TEST_CASE("Q13c-T2 SignalBridge: exposed values travel with the record to the UI thread") {
    quartz::ui::SignalBridge bridge;
    quartz::ui::RecordView last;   // 20261015 ZJH 收到的最后一条
    int nCalls = 0;                // 20261015 ZJH 收到几条
    QObject::connect(&bridge, &quartz::ui::SignalBridge::recordReady, &bridge, [&](const quartz::ui::RecordView& v) { ++nCalls; last = v; });
    RunRecord rec;
    rec.strStation = QStringLiteral("工位X");
    ExposedValue val;              // 20261015 ZJH 一项开放结果的值
    val.strName = QStringLiteral("半径");
    val.eType = ExposeType::Real;
    val.nSlot = 2;
    val.value = 3.25f;
    val.nFlags = exposeflag::kValid | exposeflag::kComputed;
    rec.vecExposed = {val};
    bridge.publisher()(rec);       // 20261015 ZJH 本线程发布也走排队信号
    QElapsedTimer timer;
    timer.start();
    while (nCalls < 1 && timer.elapsed() < 2000) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);   // 20261015 ZJH 泵事件
    REQUIRE(nCalls == 1);
    REQUIRE(last.vecExposed.size() == 1);
    CHECK(last.vecExposed[0].strName == QStringLiteral("半径"));
    CHECK(last.vecExposed[0].eType == ExposeType::Real);
    CHECK(last.vecExposed[0].nSlot == 2);
    CHECK(last.vecExposed[0].value.toFloat() == 3.25f);
    CHECK(last.vecExposed[0].nFlags == (exposeflag::kValid | exposeflag::kComputed));
}

// 20261109 ZJH CPK 统计 P2：随件落盘的数与发布那一刻的墙钟随记录原样到界面线程（页签按键取工具字段 / 对位结果、按「墙钟 + 运行序号」认件去重）
TEST_CASE("CPK2 SignalBridge: the part's values and its wall clock travel with the record to the UI thread") {
    quartz::ui::SignalBridge bridge;
    quartz::ui::RecordView last;   // 20261109 ZJH 收到的最后一条
    int nCalls = 0;                // 20261109 ZJH 收到几条
    QObject::connect(&bridge, &quartz::ui::SignalBridge::recordReady, &bridge, [&](const quartz::ui::RecordView& v) { ++nCalls; last = v; });
    RunRecord rec;
    rec.strStation = QStringLiteral("装配1");
    rec.nRunSeq = 42;
    rec.nWallMs = 1762650000123LL;
    rec.mapVals = {{QStringLiteral("asm.dx"), 0.012}, {QStringLiteral("卡尺.width"), 2.5}};
    bridge.publisher()(rec);       // 20261109 ZJH 本线程发布也走排队信号
    QElapsedTimer timer;
    timer.start();
    while (nCalls < 1 && timer.elapsed() < 2000) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);   // 20261109 ZJH 泵事件
    REQUIRE(nCalls == 1);
    CHECK(last.nWallMs == 1762650000123LL);
    CHECK(last.nRunSeq == 42U);
    CHECK(last.mapVals == rec.mapVals);
}

// 20261111 ZJH 多图像源工位：主帧是哪一路（pFrame->strCamera 的路标签）要在「在途上限丢像素」之前抄进记录——
// 上限之上的记录不带 pFrame，界面之后就没处认主图是哪一路了；显示出口放掉源帧也一样
TEST_CASE("SignalBridge: the main frame's route tag is copied into strFrameCamera even when the in-flight cap drops the pixels") {
    quartz::ui::SignalBridge bridge;
    std::vector<quartz::ui::RecordView> vecGot;
    QObject::connect(&bridge, &quartz::ui::SignalBridge::recordReady, &bridge,
                     [&](const quartz::ui::RecordView& v) { vecGot.push_back(v); });
    RecordPublisher publish = bridge.publisher();
    auto pFrame = std::make_shared<quartz::abi::Frame>();
    pFrame->strCamera = QStringLiteral("@route/B源");
    pFrame->hoImage.GenImageConst("byte", 8, 8);
    const int nCap = quartz::ui::SignalBridge::kMaxInFlight;
    for (int i = 1; i <= nCap + 2; ++i) {   // 20261111 ZJH 不泵事件：最后两条超过在途上限、不带帧
        RunRecord rec;
        rec.strStation = "工位R";
        rec.nRunSeq = static_cast<quint64>(i);
        rec.bHasFrame = true;
        rec.pFrame = pFrame;
        publish(rec);
    }
    RunRecord recNoFrame;   // 20261111 ZJH 超时记录：没有帧，标签为空
    recNoFrame.strStation = "工位R";
    recNoFrame.bHasFrame = false;
    publish(recNoFrame);
    QElapsedTimer timer;
    timer.start();
    while (vecGot.size() < static_cast<size_t>(nCap + 3) && timer.elapsed() < 2000) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    REQUIRE(vecGot.size() == static_cast<size_t>(nCap + 3));
    CHECK(vecGot.front().pFrame);                                                   // 20261111 ZJH 上限之内：带帧
    CHECK(vecGot.front().strFrameCamera == QStringLiteral("@route/B源"));
    CHECK_FALSE(vecGot.at(static_cast<size_t>(nCap)).pFrame);                       // 20261111 ZJH 上限之上：丢了像素
    CHECK(vecGot.at(static_cast<size_t>(nCap)).strFrameCamera == QStringLiteral("@route/B源"));   // 20261111 ZJH 但标签照带
    CHECK(vecGot.at(static_cast<size_t>(nCap + 1)).strFrameCamera == QStringLiteral("@route/B源"));
    CHECK(vecGot.back().strFrameCamera.isEmpty());                                  // 20261111 ZJH 没有帧的记录：空
}
