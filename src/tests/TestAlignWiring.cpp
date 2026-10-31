// 20261006 ZJH BetterVision 对位复刻 P1-6b：对位界面接线的用例（不起引擎的部分）。
//   ① AlignBridge 的跨线程投递：用例里另起一条 std::thread 扮引擎线程连发状态，主线程靠 QCoreApplication 事件循环推进——
//      回事件循环之前主线程缓存不动；一批只投递一次（合并）、缓存取最新；改运行数据的指令被后来的状态覆盖也粘住不丢；
//      没有新指令的重复快照不算改数据；当前品种号变了算改数据；信号都在主线程发；retain 删掉不在表里的工位。
//   ② 运行数据改动经桥转到界面模型：AlignPageModel::noteRuntimeDataChanged 按工位名（不分大小写）发 productsChanged(下标)，不认识的不发。
//   ③ 组合根状态映射（AlignWiring::status）在对位没装配好时：按方案 align 段列工位、说「没有装配」、通道不在装配里为 Unknown；
//      桥里有快照时 P / C / O / A、结果码（双字 0 = 成功）、错误「[码] 说明」、轮次逐项映射。
// 起引擎的端到端在 TestAlignAssembler（重装停起顺序、起停、状态开销）与 TestAlignImport（导入 → 重装 → 引擎在跑）。
// 过滤用 ASCII 文件名：build/Debug/quartz_tests.exe -sf="*TestAlignWiring*"。
#include <doctest/doctest.h>
#include "AlignAssembler.h"      // 对位接线（不 build：状态映射走「没装配好」那一支）
#include "AlignBridge.h"         // 被测：状态桥
#include "AlignConfig.h"         // 造 align 段
#include "AlignPageModel.h"      // 界面模型：运行数据改动的落点
#include "AlignWiring.h"         // 被测：组合根钩子
#include "Solution.h"            // 内存版方案
#include "SolutionAssembler.h"   // 装配器（不 build：通道池为空）
#include "ToolRegistry.h"        // 空注册表（导入才用）

#include <QCoreApplication>      // processEvents：推进事件循环
#include <QElapsedTimer>         // 等待上限
#include <QJsonArray>            // comm 段
#include <QThread>               // 主线程判定、msleep
#include <atomic>                // 引擎线程发完的标志
#include <functional>            // 条件函数
#include <string>                // INFO 打印 QString（doctest 把 const char* 打成地址）
#include <thread>                // 扮引擎线程

using quartz::app::AlignAssembler;
using quartz::app::AlignWiring;
using quartz::app::SolutionAssembler;
using quartz::ui::AlignBridge;
using quartz::ui::AlignBridgeEntry;
using quartz::ui::AlignPageModel;
using quartz::ui::AlignStationStatus;
namespace qa = quartz::align;
namespace qv = quartz::vision;

namespace {

std::string s8(const QString& s) { return s.toStdString(); }   // 20261006 ZJH doctest 打印用

// 20261006 ZJH 推进事件循环直到条件成立或超时；返回条件最后是否成立
bool pumpUntil(const std::function<bool()>& fn, int nMaxMs) {
    QElapsedTimer t;   // 20261006 ZJH 计时
    t.start();         // 20261006 ZJH 开始
    // 20261006 ZJH 没成立且没超时：处理一轮事件（投递来的 drain 在这里执行）
    while (!fn() && t.elapsed() < nMaxMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);   // 20261006 ZJH 处理已投递的事件
        QThread::msleep(2);                                           // 20261006 ZJH 让一下
    }
    return fn();   // 20261006 ZJH 最终结果
}

// 20261006 ZJH 造一份引擎快照：工位、处理完的指令数、最近指令名、当前品种
qa::AlignEngineStatus statusOf(const QString& strWs, quint64 nCount, const QString& strCmd, int nProduct = 0) {
    qa::AlignEngineStatus s;      // 20261006 ZJH 快照
    s.strWorkstation = strWs;     // 20261006 ZJH 工位
    s.bRunning = true;            // 20261006 ZJH 在跑
    s.nCommandCount = nCount;     // 20261006 ZJH 指令计数
    s.strLastCmd = strCmd;        // 20261006 ZJH 最近指令
    s.nCurrentProduct = nProduct;  // 20261006 ZJH 当前品种
    return s;                     // 20261006 ZJH 返回
}

// 20261006 ZJH 两个 BV 工位（WS0 双字、WS1 单字）、引用通道 bv_plc 的 align 段
QJsonObject twoWorkstations() {
    qa::AlignConfig cfg;   // 20261006 ZJH align 段
    for (int i = 0; i < 2; ++i) {
        qa::AlignWorkstationConfig ws;                                   // 20261006 ZJH 一个工位
        ws.strName = QStringLiteral("WS%1").arg(i);                      // 20261006 ZJH 名字
        ws.nBvIndex = i;                                                 // 20261006 ZJH BV 序号
        ws.strDisplayName = (i == 0) ? QStringLiteral("预对位") : QString();   // 20261006 ZJH 显示名（只 WS0 有）  // i18n: skip
        ws.nPositionNum = 2;                                             // 20261006 ZJH 两个位置
        ws.comm.strChannel = QStringLiteral("bv_plc");                   // 20261006 ZJH 通道
        ws.comm.nRegAddress = 100 + 200 * i;                             // 20261006 ZJH 基址错开（不报重叠）
        ws.comm.eRegMode = (i == 0) ? qa::BvRegMode::DoubleWord : qa::BvRegMode::SingleWord;   // 20261006 ZJH 双字 / 单字
        cfg.vecWorkstations.push_back(ws);                               // 20261006 ZJH 收进
    }
    return cfg.toJson();   // 20261006 ZJH 返回
}

}  // namespace

// ============================================================================
// 20261006 ZJH ① AlignBridge
// ============================================================================

TEST_CASE("P1-6b AlignBridge 跨线程投递：引擎线程连发只投递一次、缓存取最新；改运行数据的指令粘住不丢；信号在主线程；retain 删旧工位") {
    AlignBridge bridge;                                     // 20261006 ZJH 被测（建在主线程）
    QThread* pMain = QThread::currentThread();              // 20261006 ZJH 主线程
    int nUpdated = 0;                                       // 20261006 ZJH statusUpdated 次数
    bool bAllOnMain = true;                                 // 20261006 ZJH 信号是不是都在主线程发
    QStringList lstData;                                    // 20261006 ZJH runtimeDataChanged 的工位
    QObject::connect(&bridge, &AlignBridge::statusUpdated, [&](const QString&) {
        ++nUpdated;                                         // 20261006 ZJH 计数
        bAllOnMain = bAllOnMain && (QThread::currentThread() == pMain);   // 20261006 ZJH 线程核对
    });
    QObject::connect(&bridge, &AlignBridge::runtimeDataChanged, [&](const QString& strWs) {
        lstData << strWs;                                   // 20261006 ZJH 收下
        bAllOnMain = bAllOnMain && (QThread::currentThread() == pMain);   // 20261006 ZJH 线程核对
    });
    // ---- 20261006 ZJH 一批：扮引擎线程连发。WS0 = FTGT → FOFS → FGOF（最新是 FGOF，FOFS 改过补偿要粘住）；WS1 = FTGT → FOBJ ----
    std::thread engine([&] {
        bridge.postStatus(statusOf(QStringLiteral("WS0"), 1, QStringLiteral("FTGT")));
        bridge.postStatus(statusOf(QStringLiteral("WS1"), 1, QStringLiteral("FTGT")));
        bridge.postStatus(statusOf(QStringLiteral("WS0"), 2, QStringLiteral("FOFS")));
        bridge.postStatus(statusOf(QStringLiteral("WS1"), 2, QStringLiteral("FOBJ")));
        bridge.postStatus(statusOf(QStringLiteral("WS0"), 3, QStringLiteral("FGOF")));
    });
    engine.join();                                          // 20261006 ZJH 引擎线程发完
    CHECK(bridge.find(QStringLiteral("WS0")) == nullptr);   // 20261006 ZJH 没回事件循环：主线程缓存一个字没动
    CHECK(nUpdated == 0);
    REQUIRE(pumpUntil([&] { return nUpdated >= 2; }, 2000));   // 20261006 ZJH 推进事件循环
    QCoreApplication::processEvents();                      // 20261006 ZJH 再推一轮：确认没有多投递
    CHECK(nUpdated == 2);                                   // 20261006 ZJH 两个工位各一次（五份状态合并成一批）
    CHECK(bAllOnMain);
    CHECK(lstData == QStringList{QStringLiteral("WS0")});   // 20261006 ZJH FOFS 被 FGOF 覆盖了也不丢；WS1 没改数据
    const AlignBridgeEntry* p0 = bridge.find(QStringLiteral("WS0"));
    REQUIRE(p0 != nullptr);
    CHECK(p0->status.strLastCmd == QStringLiteral("FGOF"));  // 20261006 ZJH 缓存取最新
    CHECK(p0->status.nCommandCount == 3);
    CHECK(p0->dtLastCommand.isValid());                      // 20261006 ZJH 有新指令：记了完成时刻
    CHECK(p0->nSeq == 1);                                    // 20261006 ZJH 一批
    CHECK(bridge.workstations() == QStringList({QStringLiteral("WS0"), QStringLiteral("WS1")}));
    // ---- 20261006 ZJH 二批：WS0 计数不变的重复快照（通信状态变化时引擎也会报一次）——最近指令还是 FOFS 也不算改数据 ----
    lstData.clear();
    nUpdated = 0;
    std::thread engine2([&] { bridge.postStatus(statusOf(QStringLiteral("WS0"), 3, QStringLiteral("FOFS"))); });
    engine2.join();
    REQUIRE(pumpUntil([&] { return nUpdated >= 1; }, 2000));
    CHECK(lstData.isEmpty());
    // ---- 20261006 ZJH 三批：WS1 当前品种号变了（别处切的品种）算改数据；FCLB 新指令算改数据 ----
    nUpdated = 0;
    std::thread engine3([&] {
        bridge.postStatus(statusOf(QStringLiteral("WS1"), 2, QStringLiteral("FOBJ"), 2));   // 20261006 ZJH 计数没变、品种 0 → 2
        bridge.postStatus(statusOf(QStringLiteral("WS0"), 4, QStringLiteral("FCLB")));      // 20261006 ZJH 标定
    });
    engine3.join();
    REQUIRE(pumpUntil([&] { return nUpdated >= 2; }, 2000));
    lstData.sort();
    CHECK(lstData == QStringList({QStringLiteral("WS0"), QStringLiteral("WS1")}));
    CHECK(bridge.find(QStringLiteral("WS1"))->status.nCurrentProduct == 2);
    // ---- 20261006 ZJH retain：重装后只剩 WS1 ----
    bridge.retain({QStringLiteral("WS1")});
    CHECK(bridge.find(QStringLiteral("WS0")) == nullptr);
    CHECK(bridge.find(QStringLiteral("WS1")) != nullptr);
    // ---- 20261006 ZJH 指令分类：五条改数据，别的不算 ----
    for (const char* sz : {"FOFS", "FSPC", "FSSV", "FCLB", "FCCI"}) CHECK(AlignBridge::isDataCommand(QString::fromLatin1(sz)));
    for (const char* sz : {"FTGT", "FACO", "FALL", "FALC", "FGOF", "UNKNOWN", ""}) CHECK_FALSE(AlignBridge::isDataCommand(QString::fromLatin1(sz)));
}

TEST_CASE("P1-6b 评审 m10 AlignBridge::retain：停旧引擎时报的、retain 之后才 drain 的状态不让删掉的工位复活；删掉的工位的指令计数一并清掉") {
    AlignBridge bridge;                                     // 20261006 ZJH 被测
    QStringList lstData;                                    // 20261006 ZJH runtimeDataChanged 的工位
    QObject::connect(&bridge, &AlignBridge::runtimeDataChanged, [&](const QString& strWs) { lstData << strWs; });
    // ---- 20261006 ZJH ① 两个工位都有缓存（WS9 处理过 5 条指令）----
    std::thread engine([&] {
        bridge.postStatus(statusOf(QStringLiteral("WS0"), 1, QStringLiteral("FTGT")));
        bridge.postStatus(statusOf(QStringLiteral("WS9"), 5, QStringLiteral("FTGT")));
    });
    engine.join();
    REQUIRE(pumpUntil([&] { return bridge.find(QStringLiteral("WS0")) != nullptr && bridge.find(QStringLiteral("WS9")) != nullptr; }, 2000));
    // ---- 20261006 ZJH ② 重装删掉 WS9：停旧引擎时它在控制线程上又报一次（只进合并区、drain 还排在事件队列里）→ 重装完 retain → 回事件循环 ----
    std::thread stopping([&] { bridge.postStatus(statusOf(QStringLiteral("WS9"), 5, QStringLiteral("FTGT"))); });
    stopping.join();
    bridge.retain({QStringLiteral("WS0")});                 // 20261006 ZJH 重装之后只剩 WS0
    CHECK(bridge.find(QStringLiteral("WS9")) == nullptr);
    pumpUntil([] { return false; }, 150);                   // 20261006 ZJH 推 150 ms 事件循环：排着的 drain 执行
    CHECK(bridge.find(QStringLiteral("WS9")) == nullptr);   // 20261006 ZJH 删掉的工位不复活（原来 drain 把它又加回缓存）
    CHECK(bridge.workstations() == QStringList{QStringLiteral("WS0")});
    // ---- 20261006 ZJH ③ 之后 WS9 又被加回来（新引擎从 0 数起，第一批恰好又数到 5）：照样算处理完了新指令（旧计数随 retain 清掉了）----
    lstData.clear();
    std::thread engine2([&] { bridge.postStatus(statusOf(QStringLiteral("WS9"), 5, QStringLiteral("FOFS"))); });
    engine2.join();
    REQUIRE(pumpUntil([&] { return bridge.find(QStringLiteral("WS9")) != nullptr; }, 2000));
    CHECK(bridge.find(QStringLiteral("WS9"))->dtLastCommand.isValid());   // 20261006 ZJH 新指令：记了完成时刻
    CHECK(lstData == QStringList{QStringLiteral("WS9")});                // 20261006 ZJH FOFS 改了补偿：窗口要刷新
}

TEST_CASE("P1-6b AlignBridge 高频：引擎线程连发 2000 份、主线程同时推事件循环——最后缓存是最后一份，投递批数远少于份数") {
    AlignBridge bridge;                                     // 20261006 ZJH 被测
    int nUpdated = 0;                                       // 20261006 ZJH 批数（单工位 = 信号次数）
    QObject::connect(&bridge, &AlignBridge::statusUpdated, [&](const QString&) { ++nUpdated; });
    std::atomic<bool> bDone{false};                         // 20261006 ZJH 引擎线程发完
    std::thread engine([&] {
        for (quint64 i = 1; i <= 2000; ++i) bridge.postStatus(statusOf(QStringLiteral("WS0"), i, QStringLiteral("FTGT")));   // 20261006 ZJH 连发
        bDone.store(true);
    });
    // 20261006 ZJH 主线程一边推事件循环一边等它发完（并发：投递与 drain 交错）
    REQUIRE(pumpUntil([&] { return bDone.load(); }, 5000));
    engine.join();
    REQUIRE(pumpUntil([&] {
        const AlignBridgeEntry* p = bridge.find(QStringLiteral("WS0"));
        return p != nullptr && p->status.nCommandCount == 2000;   // 20261006 ZJH 最后一份到了
    }, 2000));
    INFO("批数 ", nUpdated);
    CHECK(nUpdated >= 1);
    CHECK(nUpdated < 2000);   // 20261006 ZJH 合并过（主线程来不及处理期间的只留最新一份）
    CHECK(bridge.find(QStringLiteral("WS0"))->nSeq == static_cast<quint64>(nUpdated));
}

// ============================================================================
// 20261006 ZJH ② 运行数据改动 → 界面模型
// ============================================================================

TEST_CASE("P1-6b 引擎改了运行数据：桥 → AlignPageModel::noteRuntimeDataChanged → productsChanged(工位下标)；工位名不分大小写，不认识的不发") {
    qv::Solution sol = qv::Solution::makeEmpty(QStringLiteral("P1-6b"));   // 20261006 ZJH 内存版方案
    sol.align = twoWorkstations();                          // 20261006 ZJH WS0、WS1
    quartz::ui::AlignHooks hooks;                           // 20261006 ZJH 只给方案
    hooks.fnSolution = [&sol] { return &sol; };
    AlignPageModel model(hooks);                            // 20261006 ZJH 界面模型
    model.reload();                                         // 20261006 ZJH 读方案
    REQUIRE(model.workstationCount() == 2);
    QVector<int> vecChanged;                                // 20261006 ZJH productsChanged 的下标
    QObject::connect(&model, &AlignPageModel::productsChanged, [&](int nWs) { vecChanged << nWs; });
    AlignBridge bridge;                                     // 20261006 ZJH 桥
    // 20261006 ZJH 组合根的那条接线（main.cpp 里多一句「窗口开着才转」）
    QObject::connect(&bridge, &AlignBridge::runtimeDataChanged, &model, [&model](const QString& strWs) { model.noteRuntimeDataChanged(strWs); });
    std::thread engine([&] {
        bridge.postStatus(statusOf(QStringLiteral("ws1"), 1, QStringLiteral("FOFS")));   // 20261006 ZJH 小写也认
        bridge.postStatus(statusOf(QStringLiteral("WS9"), 1, QStringLiteral("FSPC")));   // 20261006 ZJH 方案里没有这个工位
    });
    engine.join();
    REQUIRE(pumpUntil([&] { return bridge.find(QStringLiteral("WS9")) != nullptr; }, 2000));
    CHECK(vecChanged == QVector<int>{1});                   // 20261006 ZJH 只发 WS1 的下标；WS9 不发
    CHECK_FALSE(model.hasPendingStructure());               // 20261006 ZJH 没碰结构草稿
}

// ============================================================================
// 20261006 ZJH ③ 组合根状态映射（对位没装配好）
// ============================================================================

TEST_CASE("P1-6b AlignWiring::status：没装配好时按方案列工位并说明；桥里有快照时 P / C / O / A、结果码、错误、轮次逐项映射；起停与重装在没装配时如实拒绝") {
    qv::ToolRegistry registry;                              // 20261006 ZJH 空注册表（不导入）
    qv::Solution sol = qv::Solution::makeEmpty(QStringLiteral("P1-6b"));   // 20261006 ZJH 方案
    SolutionAssembler assembler{registry};                  // 20261006 ZJH 装配器（不 build：没有通道）
    AlignBridge bridge;                                     // 20261006 ZJH 桥（声明在对位接线之前）
    AlignAssembler alignAsm;                                // 20261006 ZJH 对位接线（不 build）
    AlignWiring wiring(sol, registry, assembler, alignAsm, bridge);   // 20261006 ZJH 被测
    // ---- 20261006 ZJH 没有 align 段：空表；起被拒 ----
    CHECK(wiring.status().isEmpty());
    QString strErr;
    CHECK_FALSE(wiring.startStop(true, &strErr));
    CHECK(strErr.contains(QStringLiteral("没有装配好的对位工位")));
    CHECK(wiring.startStop(false, &strErr));                // 20261006 ZJH 停没有失败这一说
    CHECK_FALSE(wiring.running());
    // ---- 20261006 ZJH 有 align 段但没装配：两行，说「没有装配」，通道 Unknown ----
    sol.align = twoWorkstations();
    QVector<AlignStationStatus> vec = wiring.status();
    REQUIRE(vec.size() == 2);
    CHECK(vec[0].strWorkstation == QStringLiteral("WS0"));
    CHECK(vec[0].strDisplayName == QStringLiteral("预对位"));
    CHECK_FALSE(vec[0].bEngineRunning);
    CHECK(vec[0].eLink == quartz::ui::AlignLinkState::Unknown);
    CHECK(vec[0].strLinkText.contains(QStringLiteral("bv_plc")));
    CHECK(vec[0].strError.contains(QStringLiteral("没有装配")));
    CHECK(vec[0].nProduct == -1);
    CHECK(vec[0].strLastCommand.isEmpty());
    CHECK(wiring.store(QStringLiteral("WS0")) == nullptr);  // 20261006 ZJH 没装配：没有运行数据
    // ---- 20261006 ZJH 重装：装配器没 build 过，引用对不上 → 失败点名，什么都没装 ----
    CHECK_FALSE(wiring.rebuild(false, &strErr));
    INFO("重装失败原因：", s8(strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(alignAsm.isActive());
    // ---- 20261006 ZJH 桥里有快照：逐项映射 ----
    qa::AlignEngineStatus es0 = statusOf(QStringLiteral("WS0"), 5, QStringLiteral("FACO"), 1);   // 20261006 ZJH WS0：FACO 成功
    es0.bLastReplied = true;
    es0.bLastReplyOk = true;
    es0.nLastResultCode = 0;                                // 20261006 ZJH 双字成功码 0
    es0.dLastCmdMs = 12.5;
    es0.bHasOutputs = true;
    es0.nLastReportTimes = 3;
    es0.lastOutputs.poseProduct = qa::Pose{0.1, 0.2, 0.3};
    es0.lastOutputs.posePlatformDisplay = qa::Pose{1.1, 1.2, 1.3};
    es0.lastOutputs.posePlatformMotion = qa::Pose{2.1, 2.2, 2.3};
    es0.lastOutputs.axisAbsolute = qa::Axis3{3.1, 3.2, 3.3};
    es0.bHasCurrentPlatform = true;
    es0.axisCurrentPlatform = qa::Axis3{4.1, 4.2, 4.3};
    qa::AlignEngineStatus es1 = statusOf(QStringLiteral("WS1"), 2, QStringLiteral("FTGT"));      // 20261006 ZJH WS1：单字、定位失败
    es1.bLastReplied = true;
    es1.bLastReplyOk = true;
    es1.nLastResultCode = 2;                                // 20261006 ZJH 单字失败码 2
    es1.eLastError = qa::AlignErrCode::SearchToolSearchFailed;
    es1.strLastError = QStringLiteral("[位置1]定位失败");   // i18n: skip
    bridge.postStatus(es0);
    bridge.postStatus(es1);
    REQUIRE(pumpUntil([&] { return bridge.find(QStringLiteral("WS1")) != nullptr && bridge.find(QStringLiteral("WS0")) != nullptr; }, 2000));
    // 20261006 ZJH 还是没装配：桥里的快照照样列出来当历史，但「没有装配」压过旧错误
    vec = wiring.status();
    REQUIRE(vec.size() == 2);
    CHECK(vec[0].strLastCommand == QStringLiteral("FACO"));
    CHECK(vec[0].strError.contains(QStringLiteral("没有装配")));
    CHECK(vec[1].strError.contains(QStringLiteral("没有装配")));
    CHECK_FALSE(vec[0].bEngineRunning);
    // ---- 20261006 ZJH 一行的映射（纯函数）：装配好、在跑、通道不在装配里 ----
    qa::AlignConfig cfg;
    REQUIRE_MESSAGE(qa::AlignConfig::fromJson(sol.align, &cfg, &strErr), s8(strErr));
    REQUIRE(cfg.vecWorkstations.size() == 2);
    const AlignStationStatus r0 = AlignWiring::stationStatusOf(cfg.vecWorkstations[0], bridge.find(QStringLiteral("WS0")), true, true, nullptr);
    CHECK(r0.bEngineRunning);
    CHECK(r0.eLink == quartz::ui::AlignLinkState::Unknown);
    CHECK(r0.nProduct == 1);
    CHECK(r0.strLastCommand == QStringLiteral("FACO"));
    CHECK(r0.dtLastCommand.isValid());
    CHECK(r0.dElapsedMs == doctest::Approx(12.5));
    CHECK(r0.bHasResult);
    CHECK(r0.bResultOk);                                    // 20261006 ZJH 双字 0 = 成功
    CHECK(r0.nResultCode == 0);
    CHECK(r0.strError.isEmpty());
    CHECK(r0.bHasOutputs);
    CHECK(r0.product.dX == doctest::Approx(0.1));
    CHECK(r0.product.dD == doctest::Approx(0.3));
    CHECK(r0.platformDisplay.dY == doctest::Approx(1.2));
    CHECK(r0.platformMotion.dX == doctest::Approx(2.1));
    CHECK(r0.axisAbsolute.dD == doctest::Approx(3.3));
    CHECK(r0.nRound == 3);
    CHECK(r0.bHasPlatformPos);
    CHECK(r0.platformPos.dY == doctest::Approx(4.2));
    const AlignStationStatus r1 = AlignWiring::stationStatusOf(cfg.vecWorkstations[1], bridge.find(QStringLiteral("WS1")), true, false, nullptr);
    CHECK_FALSE(r1.bEngineRunning);
    CHECK(r1.bHasResult);
    CHECK_FALSE(r1.bResultOk);                              // 20261006 ZJH 单字 2 = 失败
    CHECK(r1.nResultCode == 2);
    CHECK(r1.strError == QStringLiteral("[2032] [位置1]定位失败"));   // 20261006 ZJH 「[码] 说明」  // i18n: skip
    CHECK_FALSE(r1.bHasOutputs);
    CHECK(r1.nRound == 0);
    // 20261006 ZJH 单字的成功码是 1：同一份快照换成单字工位就不算成功
    const AlignStationStatus r0Single = AlignWiring::stationStatusOf(cfg.vecWorkstations[1], bridge.find(QStringLiteral("WS0")), true, true, nullptr);
    CHECK_FALSE(r0Single.bResultOk);
    // 20261006 ZJH 没有快照、装配好了：只有名字与通道，不说「没有装配」
    const AlignStationStatus rNone = AlignWiring::stationStatusOf(cfg.vecWorkstations[0], nullptr, true, false, nullptr);
    CHECK(rNone.strError.isEmpty());
    CHECK(rNone.nProduct == -1);
    CHECK(rNone.dElapsedMs < 0.0);
    // ---- 20261006 ZJH 钩子一整套都接上了，且走的是同一份本体 ----
    const quartz::ui::AlignHooks hooks = wiring.makeHooks();
    REQUIRE(hooks.fnSolution);
    CHECK(hooks.fnSolution() == &sol);
    REQUIRE(hooks.fnStatus);
    CHECK(hooks.fnStatus().size() == 2);
    REQUIRE(hooks.fnRunning);
    CHECK_FALSE(hooks.fnRunning());
    CHECK(static_cast<bool>(hooks.fnStore));
    CHECK(static_cast<bool>(hooks.fnRebuild));
    CHECK(static_cast<bool>(hooks.fnImport));
    CHECK(static_cast<bool>(hooks.fnStartStop));
    REQUIRE(hooks.fnReloadToolParams);                          // 20261007 ZJH P2-3 评审 M1：对位工具重载钩子接上了
    hooks.fnReloadToolParams(QStringLiteral("WS0"));            // 20261007 ZJH 没装配好的工位：什么都不做、不崩
    hooks.fnReloadToolParams(QStringLiteral("NoSuchWs"));       // 20261007 ZJH 不认识的工位：同上
    CHECK_FALSE(hooks.fnRunning());                             // 20261007 ZJH 不会因此起引擎
}
