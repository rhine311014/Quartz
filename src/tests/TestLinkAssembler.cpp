// 20260914 ZJH HC7-T3/T4/T5：主从接线，以及整条栈的收口判据。
//
// 前面每一块都能单独证明自己是对的，但「每块都对」与「接起来能跑」之间隔着一层没人验过的
// 假设。⑤ 就是那一条：**同一个进程里起一主一从，走真 TCP**，主机触发 → 从机跑真流程 →
// 结果回传 → 件号汇总出全线判定。它一绿，`src/05主从/` 才算真的在生产路径上活着。
//
//   ① 方案没有 link 段 ⇒ 什么都不建（「单机路径里没有一行网络代码」的最后一步）；
//   ② `slave:X` 而 slaves 表里没有 X ⇒ **装配期就失败并点名**，不留到运行期；
//   ③ 本机工位没有运行实例 ⇒ 同样当场失败并点名；
//   ④ 执行器认领正确：本机工位与远程工位各归其主；
//   ⑤ **真 TCP 端到端**：主机触发 → 从机跑流程 → 结果回传 → 全线判定。
#include <doctest/doctest.h>
#include "CommLinkTransport.h"   // 20260914 ZJH HC11：裸从机用真 TCP 监听
#include "Foundation.h"          // 20260914 ZJH HC11：versionString，裸从机的 Hello 要与主机同一出处
#include "HalconEngine.h"
#include "LinkAssembler.h"
#include "LineRuntime.h"   // 20261015 ZJH Q13a 评审 A-I1：纯主机经产线运行时开机
#include "LineSteps.h"     // 20261015 ZJH 同上：main 用的那一份步骤
#include "LinkFrame.h"
#include "LinkWorker.h"
#include "ParamSignature.h"
#include "PluginHost.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QElapsedTimer>   // 20261018 ZJH Q13f-T4：对账限频的用例计时
#include <QTcpServer>
#include <QThread>
#include <atomic>

using namespace quartz;
using namespace quartz::app;
using namespace quartz::vision;

namespace {

ToolRegistry& registry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}

Solution solutionFrom(const char* szJson) {
    Solution sol;
    QString strErr;
    REQUIRE_MESSAGE(sol.fromJson(QJsonDocument::fromJson(szJson).object(), &strErr), strErr.toStdString());
    return sol;
}

SimCameraConfig camTemplate() {
    SimCameraConfig c;
    c.nWidth = 64;
    c.nHeight = 48;
    c.dFps = 100.0;
    c.nPoolBlocks = 8;
    return c;
}

// 20260914 ZJH 要一个空闲端口。绑 0 问出实际端口再放掉——与 TestCommLinkTransport 同款做法。
// 写死端口的用例会在开发机上与别的进程撞车，而那种红灯看着像代码坏了
quint16 freePort() {
    QTcpServer srv;
    REQUIRE(srv.listen(QHostAddress::LocalHost, 0));
    const quint16 n = srv.serverPort();
    srv.close();
    return n;
}

template <class Fn>
bool waitFor(Fn fn, int nMaxMs = 5000) {
    for (int i = 0; i < nMaxMs / 5; ++i) { if (fn()) return true; QThread::msleep(5); }
    return fn();
}

}

TEST_CASE("接线 ①: 方案没有 link 段就什么都不建") {
    // 20260914 ZJH 「单机路径里没有一行网络代码」最后落到组合根的那一步
    REQUIRE(HalconEngine::init(nullptr));
    Solution sol = solutionFrom(R"({"version":1,"name":"单机","stations":[]})");
    SolutionAssembler asmb(registry());
    QString strErr;
    REQUIRE(asmb.build(sol, camTemplate(), &strErr));
    LinkAssembler link;
    REQUIRE_MESSAGE(link.build(sol, asmb, &strErr), strErr.toStdString());
    CHECK_FALSE(link.isActive());
    CHECK(link.role() == quartz::link::LinkRole::Standalone);
    CHECK(link.executorNames().isEmpty());
    CHECK(link.linkStates().isEmpty());
}

TEST_CASE("接线 ②: slave:X 而 slaves 表里没有 X，装配期就失败并点名") {
    // 20260914 ZJH 留到运行期的话，表现是那一站永远没有结果，而件号汇总会把它按「缺席」
    // 判 NG——整线大批判 NG，现场会先去怀疑产品而不是怀疑配置
    REQUIRE(HalconEngine::init(nullptr));
    Solution sol = solutionFrom(R"({
        "version":1, "name":"主机", "stations":[
            {"name":"工位远","executor":"slave:没配的从机","cameras":[],
             "trigger":{"mode":"Software"},"flow":{"nodes":[],"edges":[]}}
        ],
        "link":{"role":"master","slaves":[{"name":"从机A","host":"127.0.0.1","port":7399}]}
    })");
    SolutionAssembler asmb(registry());
    QString strErr;
    REQUIRE(asmb.build(sol, camTemplate(), &strErr));
    LinkAssembler link;
    CHECK_FALSE(link.build(sol, asmb, &strErr));
    CHECK(strErr.contains(QStringLiteral("工位远")));
    CHECK(strErr.contains(QStringLiteral("没配的从机")));
    // 失败要回到「什么都没建」，不留半拉子
    CHECK(link.executorNames().isEmpty());
    CHECK(link.linkStates().isEmpty());
}

TEST_CASE("接线 ③: 执行器不认识时也当场失败并点名") {
    REQUIRE(HalconEngine::init(nullptr));
    Solution sol = solutionFrom(R"({
        "version":1, "name":"主机", "stations":[
            {"name":"工位怪","executor":"remote:甲","cameras":[],
             "trigger":{"mode":"Software"},"flow":{"nodes":[],"edges":[]}}
        ],
        "link":{"role":"master"}
    })");
    SolutionAssembler asmb(registry());
    QString strErr;
    REQUIRE(asmb.build(sol, camTemplate(), &strErr));
    LinkAssembler link;
    CHECK_FALSE(link.build(sol, asmb, &strErr));
    CHECK(strErr.contains(QStringLiteral("工位怪")));
    CHECK(strErr.contains(QStringLiteral("remote:甲")));
}

TEST_CASE("接线 ④: 本机工位与远程工位各归其主") {
    REQUIRE(HalconEngine::init(nullptr));
    const quint16 nPort = freePort();
    Solution sol = solutionFrom(QStringLiteral(R"({
        "version":1, "name":"主机",
        "cameras":{"Sim1":{}},
        "stations":[
            {"name":"工位本机","executor":"local","cameras":["Sim1"],
             "trigger":{"mode":"Software","timeoutMs":200},
             "queue":{"capacity":4,"policy":"DropOldest","maxAgeMs":500},
             "flow":{"nodes":[{"name":"模板","type":"Template","params":{}}],"edges":[]}},
            {"name":"工位远","executor":"slave:从机A","cameras":[],
             "trigger":{"mode":"Software"},"flow":{"nodes":[],"edges":[]}}
        ],
        "link":{"role":"master","slaves":[{"name":"从机A","host":"127.0.0.1","port":%1}]}
    })").arg(nPort).toUtf8().constData());
    SolutionAssembler asmb(registry());
    QString strErr;
    REQUIRE_MESSAGE(asmb.build(sol, camTemplate(), &strErr), strErr.toStdString());
    LinkAssembler link;
    REQUIRE_MESSAGE(link.build(sol, asmb, &strErr), strErr.toStdString());

    CHECK(link.isActive());
    CHECK(link.executorNames().size() == 2);
    REQUIRE(link.executor(QStringLiteral("工位本机")) != nullptr);
    REQUIRE(link.executor(QStringLiteral("工位远")) != nullptr);
    // 本机那个此刻还没 startAll，所以还没就绪；远程那个链路也没起
    CHECK_FALSE(link.executor(QStringLiteral("工位远"))->isReady());
    CHECK(link.linkStates().contains(QStringLiteral("从机A")));
}

TEST_CASE("接线 ⑤: 真 TCP 端到端——主机触发、从机跑流程、结果回传、出全线判定") {
    // 20260914 ZJH 本切片的收口判据。同一个进程里起一主一从，走真 loopback TCP：
    //   主机 RemoteExecutor::trigger(件号 42)
    //     → TCP → 从机 SlaveAgent → LocalExecutor → StationRunner::softTrigger(42)
    //     → 相机出帧、流程跑完、发布 RunRecord（件号 42）
    //     → 从机代理上送 → TCP → 主机 RemoteExecutor::dispatch → PartAggregator
    //     → 全线判定
    // 每一环前面都单独证明过，这一条证明它们**接起来**能跑
    REQUIRE(HalconEngine::init(nullptr));
    const quint16 nPort = freePort();

    // ---- 从机侧 ----
    Solution solSlave = solutionFrom(QStringLiteral(R"({
        "version":1, "name":"从机",
        "cameras":{"Sim1":{}},
        "stations":[
            {"name":"工位甲","executor":"local","cameras":["Sim1"],
             "trigger":{"mode":"Software","timeoutMs":500},
             "queue":{"capacity":4,"policy":"DropOldest","maxAgeMs":500},
             "flow":{"nodes":[{"name":"模板","type":"Template","params":{}}],"edges":[]}}
        ],
        "link":{"role":"slave","listenPort":%1}
    })").arg(nPort).toUtf8().constData());
    SolutionAssembler asmbSlave(registry());
    QString strErr;
    REQUIRE_MESSAGE(asmbSlave.build(solSlave, camTemplate(), &strErr), strErr.toStdString());
    LinkAssembler linkSlave;
    REQUIRE_MESSAGE(linkSlave.build(solSlave, asmbSlave, &strErr), strErr.toStdString());
    // 20260914 ZJH 组合根的扇出：记录既给界面那条链，也给主从这条。本类**不抢**装配器的
    // 发布回调，就是为了这一句能由组合根自己写
    asmbSlave.setPublisher([&linkSlave](const RunRecord& rec) { linkSlave.onRecord(rec); });
    REQUIRE_MESSAGE(asmbSlave.startAll(&strErr), strErr.toStdString());
    REQUIRE(linkSlave.start(&strErr));

    // ---- 主机侧：没有本机工位，只有一个远程工位 ----
    // 20260914 ZJH HC10 起主机那份方案里远程工位的 flow **必须与从机同一份**：主机从自己那份
    // 算指纹、从机从它那份算，对不上的记录会被丢弃。以前这里写空流程是图省事，现在那是错的
    Solution solMaster = solutionFrom(QStringLiteral(R"({
        "version":1, "name":"主机",
        "stations":[
            {"name":"工位甲","executor":"slave:从机A","cameras":[],
             "trigger":{"mode":"Software"},
             "flow":{"nodes":[{"name":"模板","type":"Template","params":{}}],"edges":[]}}
        ],
        "link":{"role":"master","aggregateWindowMs":3000,
                "slaves":[{"name":"从机A","host":"127.0.0.1","port":%1}]}
    })").arg(nPort).toUtf8().constData());
    SolutionAssembler asmbMaster(registry());
    REQUIRE_MESSAGE(asmbMaster.build(solMaster, camTemplate(), &strErr), strErr.toStdString());
    // 20260920 ZJH verdictSink 的写入目标声明在 LinkAssembler 之前：局部对象按声明逆序析构，
    // 而汇总线程要到 ~LinkAssembler → stop() 才停
    std::atomic<int> nVerdicts{0};
    quartz::link::PartVerdict verdict;
    QMutex mutexVerdict;
    LinkAssembler linkMaster;
    REQUIRE_MESSAGE(linkMaster.build(solMaster, asmbMaster, &strErr), strErr.toStdString());

    linkMaster.setVerdictSink([&](const quartz::link::PartVerdict& v) {
        QMutexLocker l(&mutexVerdict);
        verdict = v;
        ++nVerdicts;
    });
    REQUIRE(linkMaster.start(&strErr));

    // 握手
    quartz::link::IStationExecutor* pRemote = linkMaster.executor(QStringLiteral("工位甲"));
    REQUIRE(pRemote != nullptr);
    REQUIRE_MESSAGE(waitFor([pRemote] { return pRemote->isReady(); }),
                    "主从没能在真 TCP 上握手上线");

    // 主机触发第 42 件
    REQUIRE_MESSAGE(pRemote->trigger(42, 0, &strErr), strErr.toStdString());

    // 20260914 ZJH 等判定。件号汇总只有一个工位，所以一凑齐就出判定，不必等超时。
    // 期间要替组合根喂节拍（生产上是无头主循环 / 界面定时器）
    REQUIRE(waitFor([&] { linkMaster.tick(foundation::nowUs()); return nVerdicts.load() >= 1; }));

    QMutexLocker l(&mutexVerdict);
    CHECK(verdict.nPartKey == 42u);          // 主机说的那个件号，原样回来了
    CHECK(verdict.bOk);                      // 模板算子恒通过
    CHECK_FALSE(verdict.bTimedOut);          // 是凑齐出的，不是超时出的
    CHECK(verdict.nReported == 1);
    CHECK(verdict.lstMissing.isEmpty());
    l.unlock();

    linkMaster.stop();
    asmbSlave.stopAll();
    linkSlave.stop();
}

// ======================= HC8：件号源接线 =======================
//
// 20260914 ZJH 这几条用 Modbus **从站**通道当 PLC：寄存器映像在进程内，读写不进网络、
// 不换线程（实测 0.7 µs），于是「写进去 → 件号源读出来 → 驱动工位」全程确定性，
// 不必起 socket 也不靠时序。Modbus 编解码本身是通讯线自己的用例覆盖的，这里不重复测。

TEST_CASE("接线 ⑥: PLC 件号驱动本机工位，件号一路带到全线判定") {
    // 20260914 ZJH 用户 2026-09-14 裁定件号走 PLC 寄存器。这一条把那条链走通：
    //   PLC 寄存器 → PlcPartSource 边沿检测 → 各工位 trigger(件号) → 记录带着件号回来
    //   → PartAggregator 出全线判定
    REQUIRE(HalconEngine::init(nullptr));
    Solution sol = solutionFrom(R"({
        "version":1, "name":"主机",
        "cameras":{"Sim1":{}},
        "comm":{"channels":[
            {"name":"PLC1","kind":"slave","transport":{"type":"tcpServer","port":0},
             "protocol":{"type":"modbusTcp","unitId":1},"registerSize":64}
        ]},
        "stations":[
            {"name":"工位甲","executor":"local","cameras":["Sim1"],
             "trigger":{"mode":"Software","timeoutMs":500},
             "queue":{"capacity":4,"policy":"DropOldest","maxAgeMs":500},
             "flow":{"nodes":[{"name":"模板","type":"Template","params":{}}],"edges":[]}}
        ],
        "link":{"role":"master","aggregateWindowMs":3000,
                "partSource":{"type":"plc","channel":"PLC1","address":10,"pollMs":5}}
    })");
    SolutionAssembler asmb(registry());
    QString strErr;
    REQUIRE_MESSAGE(asmb.build(sol, camTemplate(), &strErr), strErr.toStdString());
    // 20260920 ZJH 同上：verdictSink 的写入目标声明在 LinkAssembler 之前
    std::atomic<int> nVerdicts{0};
    quartz::link::PartVerdict verdict;
    QMutex mutexVerdict;
    LinkAssembler link;
    REQUIRE_MESSAGE(link.build(sol, asmb, &strErr), strErr.toStdString());

    link.setVerdictSink([&](const quartz::link::PartVerdict& v) {
        QMutexLocker l(&mutexVerdict);
        verdict = v;
        ++nVerdicts;
    });
    asmb.setPublisher([&link](const RunRecord& rec) { link.onRecord(rec); });
    REQUIRE_MESSAGE(asmb.startAll(&strErr), strErr.toStdString());
    REQUIRE(link.start(&strErr));

    // PLC 把件号写成 4242。从站通道的写就是往寄存器映像上写，不进网络
    REQUIRE_MESSAGE(asmb.commPool().writeWords(QStringLiteral("PLC1"), 10, {4242}, &strErr), strErr.toStdString());

    REQUIRE(waitFor([&] { link.tick(foundation::nowUs()); return nVerdicts.load() >= 1; }));
    QMutexLocker l(&mutexVerdict);
    CHECK(verdict.nPartKey == 4242u);      // PLC 给的那个号，一路带到了全线判定
    CHECK(verdict.bOk);
    CHECK_FALSE(verdict.bTimedOut);
    l.unlock();

    CHECK(link.partStats().nParts >= 1);
    CHECK(link.partStats().nMissed == 0);
    CHECK(link.triggerFailures() == 0);

    link.stop();
    asmb.stopAll();
}

TEST_CASE("接线 ⑦: 只驱动 Software/Comm 工位，Continuous 的不碰") {
    // 20260914 ZJH Continuous 与 Hardware 是相机自己出帧的。主机再软触发一次就是平白
    // 多跑一轮，而那一轮拿到的还是同一件的图——结果会以同一个件号重复上报，
    // 件号汇总那边就是「同一件收到两次同工位的结果」
    REQUIRE(HalconEngine::init(nullptr));
    Solution sol = solutionFrom(R"({
        "version":1, "name":"主机",
        "cameras":{"Sim1":{}},
        "comm":{"channels":[
            {"name":"PLC1","kind":"slave","transport":{"type":"tcpServer","port":0},
             "protocol":{"type":"modbusTcp","unitId":1},"registerSize":64}
        ]},
        "stations":[
            {"name":"工位连续","executor":"local","cameras":["Sim1"],
             "trigger":{"mode":"Continuous"},
             "queue":{"capacity":4,"policy":"DropOldest","maxAgeMs":500},
             "flow":{"nodes":[{"name":"模板","type":"Template","params":{}}],"edges":[]}}
        ],
        "link":{"role":"master",
                "partSource":{"type":"plc","channel":"PLC1","address":10,"pollMs":5}}
    })");
    SolutionAssembler asmb(registry());
    QString strErr;
    REQUIRE_MESSAGE(asmb.build(sol, camTemplate(), &strErr), strErr.toStdString());
    LinkAssembler link;
    REQUIRE_MESSAGE(link.build(sol, asmb, &strErr), strErr.toStdString());
    REQUIRE(link.start(&strErr));

    REQUIRE(asmb.commPool().writeWords(QStringLiteral("PLC1"), 10, {7}, &strErr));
    // 20260914 ZJH 等件号源确实读到了这一件，再断言「没去触发任何人」。
    // 不等的话这一条会因为「还没轮询到」而假绿
    REQUIRE(waitFor([&] { return link.partStats().nParts >= 1; }));
    CHECK(link.triggerFailures() == 0);   // 一个都没去触发，自然也没有失败

    link.stop();
}

TEST_CASE("接线 ⑧: 触发失败要计数，但不停整条线") {
    // 20260914 ZJH 工位没启动（startAll 没调）时软触发一定失败。判据是「计数并继续」——
    // 一站没接住就停整条线的话，别的站也跟着不检了
    REQUIRE(HalconEngine::init(nullptr));
    Solution sol = solutionFrom(R"({
        "version":1, "name":"主机",
        "cameras":{"Sim1":{}},
        "comm":{"channels":[
            {"name":"PLC1","kind":"slave","transport":{"type":"tcpServer","port":0},
             "protocol":{"type":"modbusTcp","unitId":1},"registerSize":64}
        ]},
        "stations":[
            {"name":"工位甲","executor":"local","cameras":["Sim1"],
             "trigger":{"mode":"Software","timeoutMs":200},
             "queue":{"capacity":4,"policy":"DropOldest","maxAgeMs":500},
             "flow":{"nodes":[{"name":"模板","type":"Template","params":{}}],"edges":[]}}
        ],
        "link":{"role":"master",
                "partSource":{"type":"plc","channel":"PLC1","address":10,"pollMs":5}}
    })");
    SolutionAssembler asmb(registry());
    QString strErr;
    REQUIRE_MESSAGE(asmb.build(sol, camTemplate(), &strErr), strErr.toStdString());
    LinkAssembler link;
    REQUIRE_MESSAGE(link.build(sol, asmb, &strErr), strErr.toStdString());
    REQUIRE(link.start(&strErr));   // 注意：**没有** asmb.startAll()

    REQUIRE(asmb.commPool().writeWords(QStringLiteral("PLC1"), 10, {1}, &strErr));
    REQUIRE(waitFor([&] { return link.triggerFailures() >= 1; }));

    // 20260914 ZJH 失败之后件号源照常往下走：再来一件仍然会去触发（只是又失败一次）
    REQUIRE(asmb.commPool().writeWords(QStringLiteral("PLC1"), 10, {2}, &strErr));
    REQUIRE(waitFor([&] { return link.triggerFailures() >= 2; }));
    CHECK(link.partStats().nParts >= 2);
    CHECK(link.partStats().nMissed == 0);

    link.stop();
}

TEST_CASE("接线 ⑨: PLC 件号驱动**远程**工位——HC8 的收口判据") {
    // 20260914 ZJH 这一条把两个切片接起来跑一遍，是 HC8 真正新增的那一跳：
    //   PLC 寄存器 → 件号源边沿检测 → RemoteExecutor.trigger(件号)
    //     → **真 TCP** → 从机 SlaveAgent → LocalExecutor → StationRunner.softTrigger(件号)
    //     → 从机跑真流程、记录带着件号 → 上送 → 主机件号汇总 → 全线判定
    // ⑥ 证明了「PLC → 本机工位」，⑤ 证明了「主机触发 → 远程工位」，这一条证明**串起来**成立。
    REQUIRE(HalconEngine::init(nullptr));
    const quint16 nPort = freePort();

    // ---- 从机侧 ----
    Solution solSlave = solutionFrom(QStringLiteral(R"({
        "version":1, "name":"从机",
        "cameras":{"Sim1":{}},
        "stations":[
            {"name":"工位甲","executor":"local","cameras":["Sim1"],
             "trigger":{"mode":"Software","timeoutMs":500},
             "queue":{"capacity":4,"policy":"DropOldest","maxAgeMs":500},
             "flow":{"nodes":[{"name":"模板","type":"Template","params":{}}],"edges":[]}}
        ],
        "link":{"role":"slave","listenPort":%1}
    })").arg(nPort).toUtf8().constData());
    SolutionAssembler asmbSlave(registry());
    QString strErr;
    REQUIRE_MESSAGE(asmbSlave.build(solSlave, camTemplate(), &strErr), strErr.toStdString());
    LinkAssembler linkSlave;
    REQUIRE_MESSAGE(linkSlave.build(solSlave, asmbSlave, &strErr), strErr.toStdString());
    asmbSlave.setPublisher([&linkSlave](const RunRecord& rec) { linkSlave.onRecord(rec); });
    REQUIRE_MESSAGE(asmbSlave.startAll(&strErr), strErr.toStdString());
    REQUIRE(linkSlave.start(&strErr));

    // ---- 主机侧：没有本机工位，一个远程工位 + 一个当 PLC 用的从站通道 ----
    Solution solMaster = solutionFrom(QStringLiteral(R"({
        "version":1, "name":"主机",
        "comm":{"channels":[
            {"name":"PLC1","kind":"slave","transport":{"type":"tcpServer","port":0},
             "protocol":{"type":"modbusTcp","unitId":1},"registerSize":64}
        ]},
        "stations":[
            {"name":"工位甲","executor":"slave:从机A","cameras":[],
             "trigger":{"mode":"Software"},
             "flow":{"nodes":[{"name":"模板","type":"Template","params":{}}],"edges":[]}}
        ],
        "link":{"role":"master","aggregateWindowMs":3000,
                "partSource":{"type":"plc","channel":"PLC1","address":10,"pollMs":5},
                "slaves":[{"name":"从机A","host":"127.0.0.1","port":%1}]}
    })").arg(nPort).toUtf8().constData());
    SolutionAssembler asmbMaster(registry());
    REQUIRE_MESSAGE(asmbMaster.build(solMaster, camTemplate(), &strErr), strErr.toStdString());
    // 20260920 ZJH verdictSink 的写入目标声明在 LinkAssembler 之前：局部对象按声明逆序析构，
    // 而汇总线程要到 ~LinkAssembler → stop() 才停
    std::atomic<int> nVerdicts{0};
    quartz::link::PartVerdict verdict;
    QMutex mutexVerdict;
    LinkAssembler linkMaster;
    REQUIRE_MESSAGE(linkMaster.build(solMaster, asmbMaster, &strErr), strErr.toStdString());

    linkMaster.setVerdictSink([&](const quartz::link::PartVerdict& v) {
        QMutexLocker l(&mutexVerdict);
        verdict = v;
        ++nVerdicts;
    });
    REQUIRE(linkMaster.start(&strErr));

    // 20260914 ZJH 先等链路上线再写件号。不等的话第一件会撞上「链路还没握手完」而白白失败一次——
    // 那是产线开机时真实会发生的事（件号源与链路各自独立起来），但**这一条要测的不是那个**
    quartz::link::IStationExecutor* pRemote = linkMaster.executor(QStringLiteral("工位甲"));
    REQUIRE(pRemote != nullptr);
    REQUIRE_MESSAGE(waitFor([pRemote] { return pRemote->isReady(); }), "主从没能在真 TCP 上握手上线");

    // PLC 把件号写成 4242
    REQUIRE_MESSAGE(asmbMaster.commPool().writeWords(QStringLiteral("PLC1"), 10, {4242}, &strErr), strErr.toStdString());

    REQUIRE(waitFor([&] { linkMaster.tick(foundation::nowUs()); return nVerdicts.load() >= 1; }));
    QMutexLocker l(&mutexVerdict);
    CHECK(verdict.nPartKey == 4242u);      // PLC 给的号，跨了一次 TCP 之后原样回到判定里
    CHECK(verdict.bOk);
    CHECK_FALSE(verdict.bTimedOut);
    CHECK(verdict.nReported == 1);
    l.unlock();
    CHECK(linkMaster.partStats().nMissed == 0);

    linkMaster.stop();
    asmbSlave.stopAll();
    linkSlave.stop();
}

// ======================= HC9：硬触发件号对齐 =======================

namespace {

// 20260914 ZJH 慢相机：件号错位那条用例要看「从机跑在主机前面」，相机太快的话
// 还没断言就已经冲出去几百件，读出来的数字每次都不一样。5 fps 让两边的节奏看得清
SimCameraConfig slowCamTemplate() {
    SimCameraConfig c = camTemplate();
    c.dFps = 5.0;
    return c;
}

// 20260914 ZJH 起一对真 TCP 上的主从，从机那一站是 **Continuous**（相机自己出帧、
// 主机发不了触发），主机配了 PLC 件号源。HC9 要钉的两件事都建立在这个形状上
struct AlignRig {
    quint16 nPort = 0;
    // 20260914 ZJH HC10：主机方案里远程工位的 flow。缺省与从机**同一份**（这是生产上唯一
    // 正确的形状）；⑬ 把它改成另一份，看主机会不会发现
    QString strMasterFlow = QStringLiteral(R"({"nodes":[{"name":"模板","type":"Template","params":{}}],"edges":[]})");
    // 20260914 ZJH HC10：两侧工位的触发模式。缺省 Continuous（相机自己出帧，HC9 那几条要的形状）；
    // ⑭ 改成 Software 且从不触发——工位一条记录都不出，主机只能靠心跳发现方案不一致
    QString strTriggerMode = QStringLiteral("Continuous");
    // 20260914 ZJH HC12：塞进主机 link 段的额外键（带尾逗号），缺省没有
    QString strLinkExtra;
    // 20260920 ZJH 回调的写入目标必须声明在 LinkAssembler **之前**。成员按声明逆序析构，
    // 而 verdictSink / flowMatchFn / lineHoldFn 是在链路线程上跑的（LinkAssembler.cpp
    // onSlaveHeartbeat → noteTrust / addHoldReason），那条线程要到 ~LinkAssembler → stop()
    // 才停。原先这三个声明在 linkMaster 之后 ⇒ 它们先死、linkMaster 后死，中间那段窗口里
    // 回调写进去的就是已析构的对象。vector<bool> 上这个形状会炸成
    // 「cannot seek value-initialized vector<bool> iterator」（push_back 内部是 insert(end())）
    std::atomic<int> nVerdicts{0};
    quartz::link::PartVerdict verdict;
    QMutex mutexVerdict;
    quint64 nFirstPartKey = 0;   // 20261019 ZJH Q13f 评审：第一份判定的件号（受 mutexVerdict 护；verdict 会被后面的判定盖掉）
    // 20261015 ZJH Q13a：从机收下推来的流程就记一笔（在从机链路线程上调——写入目标同样声明在 LinkAssembler 之前）
    bool bSlaveAcceptsFlows = false;   // 20261015 ZJH 真 = 从机接了「收到推送之后怎么办」
    std::atomic<int> nFlowsApplied{0};  // 20261015 ZJH 收下了几次
    QMutex mutexApplied;
    QByteArray lastAppliedFlow;         // 20261015 ZJH 最近一次收下的流程
    SolutionAssembler asmbSlave{registry()}, asmbMaster{registry()};
    LinkAssembler linkSlave, linkMaster;
    // 20260922 ZJH 配方层 P4：主机那份方案留成成员——用例要拿它调 pushFlowToSlaves。
    // 原本是 start() 里的局部变量，build() 之后就没人要了。成员名带 m_ 前缀与那个局部区分开
    // （别的用例里还有两个同名局部变量，不能一起改）
    Solution      m_solMaster;

    // 20260920 ZJH 析构体先于成员析构跑：用例中途 REQUIRE 抛异常会跳过显式的 rig.stop()，
    // 靠这一条兜住——线程一定在任何回调目标析构之前停掉。stop() 幂等，正常路径上重复调没有副作用
    ~AlignRig() { stop(); }

    void start() {
        nPort = freePort();
        QString strErr;
        Solution solSlave = solutionFrom(QStringLiteral(R"({
            "version":1, "name":"从机",
            "cameras":{"Sim1":{}},
            "stations":[
                {"name":"工位甲","executor":"local","cameras":["Sim1"],
                 "trigger":{"mode":"%2"},
                 "queue":{"capacity":4,"policy":"DropOldest","maxAgeMs":500},
                 "flow":{"nodes":[{"name":"模板","type":"Template","params":{}}],"edges":[]}}
            ],
            "link":{"role":"slave","listenPort":%1}
        })").arg(nPort).arg(strTriggerMode).toUtf8().constData());
        REQUIRE_MESSAGE(asmbSlave.build(solSlave, slowCamTemplate(), &strErr), strErr.toStdString());
        if (bSlaveAcceptsFlows) {
            // 20261015 ZJH 必须在 build 之前接（build 才装到各工位的执行器上）
            linkSlave.setFlowApply([this](const QString&, const QByteArray& flowJson, quint32, QString*) {
                {
                    QMutexLocker l(&mutexApplied);
                    lastAppliedFlow = flowJson;
                }
                ++nFlowsApplied;
                return true;
            });
        }
        REQUIRE_MESSAGE(linkSlave.build(solSlave, asmbSlave, &strErr), strErr.toStdString());
        asmbSlave.setPublisher([this](const RunRecord& rec) { linkSlave.onRecord(rec); });
        REQUIRE_MESSAGE(asmbSlave.startAll(&strErr), strErr.toStdString());
        REQUIRE(linkSlave.start(&strErr));

        m_solMaster = solutionFrom(QStringLiteral(R"({
            "version":1, "name":"主机",
            "comm":{"channels":[
                {"name":"PLC1","kind":"slave","transport":{"type":"tcpServer","port":0},
                 "protocol":{"type":"modbusTcp","unitId":1},"registerSize":64}
            ]},
            "stations":[
                {"name":"工位甲","executor":"slave:从机A","cameras":[],
                 "trigger":{"mode":"%3"},"flow":%2}
            ],
            "link":{"role":"master",%4"aggregateWindowMs":3000,
                    "partSource":{"type":"plc","channel":"PLC1","address":10,"pollMs":5},
                    "slaves":[{"name":"从机A","host":"127.0.0.1","port":%1}]}
        })").arg(nPort).arg(strMasterFlow).arg(strTriggerMode).arg(strLinkExtra).toUtf8().constData());
        REQUIRE_MESSAGE(asmbMaster.build(m_solMaster, camTemplate(), &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(linkMaster.build(m_solMaster, asmbMaster, &strErr), strErr.toStdString());
        linkMaster.setVerdictSink([this](const quartz::link::PartVerdict& v) {
            QMutexLocker l(&mutexVerdict);
            verdict = v;
            if (nVerdicts.load() == 0) nFirstPartKey = v.nPartKey;   // 20261019 ZJH Q13f 评审：记下第一份
            ++nVerdicts;
        });
        REQUIRE(linkMaster.start(&strErr));
    }

    // 20260914 ZJH 替组合根喂节拍（生产上是无头主循环 / 界面定时器）。
    // 首次件号对齐就是在 tick 里认出「链路刚上线」发出去的
    // 20261019 ZJH Q13f 评审 A-C2 / B-C1：件号基准改在收心跳的链路线程上立（从机开始出帧那一拍），tick 只还欠推的流程
    void pump() { linkMaster.tick(foundation::nowUs()); }

    void stop() {
        linkMaster.stop();
        asmbSlave.stopAll();
        linkSlave.stop();
    }
};

}

TEST_CASE("接线 ⑩: 链路上线时自动对齐件号，从机的结果从此带着主机的号") {
    // 20260914 ZJH 硬触发/连续触发的工位是相机自己出帧的，主机发不了触发，
    // 于是那些帧上的件号本来恒为 0——而汇总对 0 的约定是「未知」，那些结果整条被扔掉。
    // 对齐之后从机自己往下数，数的是与主机同一套号
    REQUIRE(HalconEngine::init(nullptr));
    AlignRig rig;
    rig.start();

    quartz::link::IStationExecutor* pRemote = rig.linkMaster.executor(QStringLiteral("工位甲"));
    REQUIRE(pRemote != nullptr);
    REQUIRE_MESSAGE(waitFor([pRemote] { return pRemote->isReady(); }), "主从没能握手上线");

    // 20260914 ZJH 上线之后 tick 会认出那个瞬间并发一次对齐。基准 = 主机当前件号 + 1 = 1
    // 20261019 ZJH Q13f 评审：现在是上线后的第一拍心跳立（这个夹具的从机不报产线状态：照旧当「上线时就在跑」）
    REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.alignStats().nBasesSent >= 1; }));
    CHECK(rig.linkMaster.partAligned(QStringLiteral("工位甲")));

    // PLC 也走到第 1 件，于是汇总在等第 1 件；从机的第一帧盖的正是 1
    QString strErr;
    REQUIRE(rig.asmbMaster.commPool().writeWords(QStringLiteral("PLC1"), 10, {1}, &strErr));
    REQUIRE_MESSAGE(waitFor([&] { rig.pump(); return rig.nVerdicts.load() >= 1; }),
                    "对齐之后从机的结果没能凑成全线判定");

    QMutexLocker l(&rig.mutexVerdict);
    CHECK(rig.verdict.nPartKey == 1u);      // 主机发的基准，原样回到了判定里
    CHECK(rig.verdict.nReported == 1);
    l.unlock();
    // 20260914 ZJH HC10：两边方案是同一份 ⇒ 指纹一致 ⇒ **一条记录都不该丢**。
    // 这是 ⑬ 的对照：没有它的话，「丢弃」那条路只要写成「全丢」，⑬ 照样绿
    CHECK(rig.linkMaster.flowStats().nStaleRecords == 0);
    CHECK(rig.linkMaster.flowStats().nMismatchAlarms == 0);
    CHECK(rig.linkMaster.flowMatched(QStringLiteral("工位甲")));
    rig.stop();
}

TEST_CASE("接线 ⑪: 从机跑在主机前面要报错位，且**不自动重新对齐**") {
    // 20260914 ZJH 架构文档 §8.6：「偏差超过 1 立即报警并要求复位」。要求复位 =
    // **不自动修**。自动重发对齐会把一次真故障（相机多打了一下）悄悄抹平，
    // 而抹平之后每条记录看着都正常、汇总照样「凑齐」，只是凑的是别的件的数据——
    // 那是这一整套里最安静也最贵的一种错
    REQUIRE(HalconEngine::init(nullptr));
    AlignRig rig;
    rig.start();
    quartz::link::IStationExecutor* pRemote = rig.linkMaster.executor(QStringLiteral("工位甲"));
    REQUIRE(pRemote != nullptr);
    REQUIRE(waitFor([pRemote] { return pRemote->isReady(); }));
    REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.alignStats().nBasesSent >= 1; }));

    // 主机停在第 1 件，而从机的相机一直在出帧（Continuous）——件号会一路冲到主机前面
    QString strErr;
    REQUIRE(rig.asmbMaster.commPool().writeWords(QStringLiteral("PLC1"), 10, {1}, &strErr));
    REQUIRE_MESSAGE(waitFor([&] { rig.pump(); return rig.linkMaster.alignStats().nDriftAlarms >= 1; }, 15000),
                    "从机冲到主机前面了，却没报件号错位");

    CHECK_FALSE(rig.linkMaster.partAligned(QStringLiteral("工位甲")));   // 标记为失准
    CHECK(rig.linkMaster.alignStats().nMisaligned >= 1);
    // 20260914 ZJH 压舱的一条：报警之后**没有**再发对齐。发了的话故障就被抹平了
    CHECK(rig.linkMaster.alignStats().nBasesSent == 1);

    // 20260914 ZJH 而且不刷屏：一个工位只报一次，直到显式复位
    const quint64 nAlarms = rig.linkMaster.alignStats().nDriftAlarms;
    QThread::msleep(1500);
    rig.pump();
    CHECK(rig.linkMaster.alignStats().nDriftAlarms == nAlarms);

    // 显式复位之后重新对齐、恢复可信
    rig.linkMaster.realignParts();
    CHECK(rig.linkMaster.alignStats().nBasesSent == 2);
    CHECK(rig.linkMaster.partAligned(QStringLiteral("工位甲")));
    rig.stop();
}

TEST_CASE("接线 ⑫: 推送出口——链路状态每一档都推，件号错位也推") {
    // 20260914 ZJH 界面线（quartz-17）要的：**别只给 getter**。
    // 链路四档里「握手中」可能只存在几百毫秒，而那恰恰是排查「为什么上不了线」最有用的一档——
    // 界面轮询要么太密（白烧）要么太疏（漏掉它）。状态**转变**只有这一层知道得准，所以由它推。
    REQUIRE(HalconEngine::init(nullptr));
    // 20260920 ZJH 同 ⑬：linkStateFn / partAlignFn 的写入目标声明在 rig 之前。
    // 这两个不是 vector<bool>，撞上拆台窗口不一定当场断言，而是静默写进已释放的栈——更难查
    QMutex mutexPush;
    std::vector<quartz::link::SessionState> vecStates;
    std::vector<QString> vecDrift;
    QString strDriftWhy;
    AlignRig rig;

    rig.linkMaster.setLinkStateFn([&](const QString&, quartz::link::SessionState st) {
        QMutexLocker l(&mutexPush);
        vecStates.push_back(st);
    });
    rig.linkMaster.setPartAlignFn([&](const QString& strStation, bool bAligned, const QString& strWhy) {
        QMutexLocker l(&mutexPush);
        CHECK_FALSE(bAligned);            // 出事时推的是「不可信」
        vecDrift.push_back(strStation);
        strDriftWhy = strWhy;
    });

    rig.start();
    quartz::link::IStationExecutor* pRemote = rig.linkMaster.executor(QStringLiteral("工位甲"));
    REQUIRE(pRemote != nullptr);
    REQUIRE(waitFor([&] { rig.pump(); return pRemote->isReady(); }));

    {
        QMutexLocker l(&mutexPush);
        REQUIRE_FALSE(vecStates.empty());
        // 最后一档必是「已上线」
        CHECK(vecStates.back() == quartz::link::SessionState::Online);
        // 20260914 ZJH 而且**不只推上线那一档**：上线之前一定经过别的档（Connecting / Handshaking）。
        // 只推 Online 的话，界面就永远看不到「正在握手」——那正是界面线点名要的那一档
        bool bSawIntermediate = false;
        for (quartz::link::SessionState st : vecStates)
            if (st != quartz::link::SessionState::Online) bSawIntermediate = true;
        CHECK(bSawIntermediate);
    }

    // 主机停在第 1 件而从机的相机一直出帧 ⇒ 件号冲到主机前面 ⇒ 错位
    QString strErr;
    REQUIRE(rig.asmbMaster.commPool().writeWords(QStringLiteral("PLC1"), 10, {1}, &strErr));
    REQUIRE_MESSAGE(waitFor([&] { rig.pump(); QMutexLocker l(&mutexPush); return !vecDrift.empty(); }, 15000),
                    "件号错位了，却没推给界面");

    QMutexLocker l(&mutexPush);
    CHECK(vecDrift[0] == QStringLiteral("工位甲"));
    // 20260914 ZJH 推过去的原因要**带上两个数**：界面要显示「从机报第几件、主机在第几件」，
    // 只给一句「错位了」的话操作员没法判断是差一点还是差得离谱
    CHECK(strDriftWhy.contains(QStringLiteral("从机报第")));
    CHECK(strDriftWhy.contains(QStringLiteral("主机在第")));
    l.unlock();
    rig.stop();
}

// ======================= HC10：方案版本戳 =======================

TEST_CASE("接线 ⑬: 两台机方案不一致——主机报警、推给界面、丢掉那一站的记录") {
    // 20260914 ZJH 架构文档 §8.7「方案版本戳保证重连后不用旧方案」。现场最常见的形状是
    // **主机上改了方案、忘了同步到从机**：两边各跑各的，每条记录看着都正常，只是从机检的
    // 是旧规格。这一条钉三件事：主机要发现（不需要谁先推一次方案）、要推给界面、
    // 那一站的记录**一条都不能进汇总**
    REQUIRE(HalconEngine::init(nullptr));
    // 20260920 ZJH 这三个是 flowMatchFn 的写入目标，必须声明在 rig **之前**：局部对象同样
    // 按声明逆序析构，声明在后就会先死，而 rig 里的链路线程要到 ~AlignRig 才停
    QMutex mutexPush;
    std::vector<bool> vecMatched;
    QString strWhy;
    AlignRig rig;
    // 主机那份多了一个参数值——最小的一种「不是同一份」
    rig.strMasterFlow = QStringLiteral(R"({"nodes":[{"name":"模板","type":"Template","params":{"delayMs":1}}],"edges":[]})");

    rig.linkMaster.setFlowMatchFn([&](const QString& strStation, bool bMatched, const QString& s) {
        QMutexLocker l(&mutexPush);
        CHECK(strStation == QStringLiteral("工位甲"));
        vecMatched.push_back(bMatched);
        strWhy = s;
    });
    rig.start();
    quartz::link::IStationExecutor* pRemote = rig.linkMaster.executor(QStringLiteral("工位甲"));
    REQUIRE(pRemote != nullptr);
    REQUIRE(waitFor([&] { rig.pump(); return pRemote->isReady(); }));

    REQUIRE_MESSAGE(waitFor([&] { rig.pump(); return rig.linkMaster.flowStats().nMismatchAlarms >= 1; }, 15000),
                    "两台机跑的不是同一份方案，主机却没发现");
    CHECK_FALSE(rig.linkMaster.flowMatched(QStringLiteral("工位甲")));
    CHECK(rig.linkMaster.flowStats().nMismatched == 1);

    // 从机的相机 5 fps 一直出帧、一直上送——主机要**丢**，一条都不进汇总
    REQUIRE_MESSAGE(waitFor([&] { rig.pump(); return rig.linkMaster.flowStats().nStaleRecords >= 1; }, 15000),
                    "对不上指纹的记录没有被丢弃");
    CHECK(rig.nVerdicts.load() == 0);

    // 不刷屏：一个工位只报一次，直到它变回来
    const quint64 nAlarms = rig.linkMaster.flowStats().nMismatchAlarms;
    QThread::msleep(1200);
    rig.pump();
    CHECK(rig.linkMaster.flowStats().nMismatchAlarms == nAlarms);
    CHECK(nAlarms == 1);

    {
        QMutexLocker l(&mutexPush);
        REQUIRE(vecMatched.size() == 1);
        CHECK_FALSE(vecMatched[0]);
        // 20260914 ZJH 推过去的原因要带**两个指纹**：操作员要能拿它对照两台机上的方案文件
        CHECK(strWhy.contains(QStringLiteral("从机跑的方案指纹是")));
        CHECK(strWhy.contains(QStringLiteral("主机方案里这一站是")));
    }
    rig.stop();
}

TEST_CASE("接线 ⑭: 工位一条记录都没出，也要靠心跳发现方案不一致") {
    // 20260914 ZJH ⑬ 里从机的相机一直出帧，报警既可能来自心跳也可能来自被丢的记录——
    // 分不出是哪条路在起作用。这一条把记录那条路堵死（Software 触发且从不触发），
    // 于是**只有心跳**能把指纹带上来。它保证的是：产线还没开、工位还没跑，
    // 开机检查那一刻主机就已经知道两台机的方案不是同一份
    REQUIRE(HalconEngine::init(nullptr));
    AlignRig rig;
    rig.strTriggerMode = QStringLiteral("Software");
    rig.strMasterFlow = QStringLiteral(R"({"nodes":[{"name":"模板","type":"Template","params":{"delayMs":2}}],"edges":[]})");
    rig.start();
    quartz::link::IStationExecutor* pRemote = rig.linkMaster.executor(QStringLiteral("工位甲"));
    REQUIRE(pRemote != nullptr);
    REQUIRE(waitFor([&] { rig.pump(); return pRemote->isReady(); }));

    REQUIRE_MESSAGE(waitFor([&] { rig.pump(); return rig.linkMaster.flowStats().nMismatchAlarms >= 1; }, 15000),
                    "工位没跑，主机就发现不了方案不一致——心跳那条路没接上");
    CHECK_FALSE(rig.linkMaster.flowMatched(QStringLiteral("工位甲")));
    // 压舱的一条：一条记录都没有，所以报警**只可能**来自心跳
    CHECK(rig.linkMaster.flowStats().nStaleRecords == 0);
    CHECK(rig.nVerdicts.load() == 0);
    rig.stop();
}

// ======================= HC11：参数指纹 =======================

namespace {

// 20260914 ZJH 裸从机：只握手、不跑工位。**报什么算子规格由用例定**——同一个进程里两个
// LinkAssembler 用的是同一份插件，规格永远一样，造不出「从机装着旧版插件」这个形状；
// 裸从机把 HelloAck 里那张表交给用例，就能造了。记录也由用例手工发
struct RawSlave {
    std::unique_ptr<quartz::link::LinkWorker> pWorker;
    // 20260914 ZJH 心跳里报的流程指纹：0 = 不报。用例中途改它，好看主机对「方案恢复」怎么反应
    std::atomic<quint32> nHeartbeatFlow{0};
    void start(quint16 nPort, const quartz::link::ToolSpecMap& specs) {
        quartz::link::LinkWorker::Config wc;
        wc.strName = QStringLiteral("裸从机");
        wc.session.bIsMaster = false;
        // 与 LinkAssembler 的 makeHello 同一出处，否则握手先被版本挡下
        wc.session.hello.nProtocolVersion = quartz::link::LinkFrame::kProtocolVersion;
        wc.session.hello.strSoftwareVersion = QString::fromLatin1(foundation::versionString());
        wc.session.hello.strHalconVersion = HalconEngine::versionString();
        wc.session.lstLocalTools = registry().typeNames();
        wc.session.mapLocalToolSpecs = specs;
        pWorker = std::make_unique<quartz::link::LinkWorker>(wc, [nPort] { return makeTcpLinkAcceptor(nPort); });
        pWorker->setFrameSink([](const quartz::link::LinkFrame&) {});   // 对时、触发一概不理
        pWorker->setHeartbeatPayload([this] {
            quartz::link::HeartbeatMsg hb;
            const quint32 n = nHeartbeatFlow.load();
            if (n != 0) hb.mapFlowVersion.insert(QStringLiteral("工位甲"), n);
            return hb.toPayload();
        });
        REQUIRE(pWorker->start());
    }
    void stop() { if (pWorker) pWorker->stop(); }
};

// 主机自己那份签名表（与 LinkAssembler 装配时算的一样：同一份实现、同一个算子表）
quartz::link::ToolSpecMap localSpecs() {
    quartz::link::ToolSpecMap map;
    for (const QString& s : registry().typeNames()) map.insert(s, quartz::abi::paramSignatures(registry().paramSpecs(s)));
    return map;
}

const char* kSpecFlow = R"({"nodes":[{"name":"模板","type":"Template","params":{}}],"edges":[]})";

// 20260914 ZJH 一台主机 + 一台裸从机。主机方案里只有一个远程工位，用 Template
struct SpecRig {
    quint16 nPort = 0;
    // 20260920 ZJH 与 AlignRig 同一条纪律：回调的写入目标声明在 linkMaster 之前，
    // 保证它们比链路线程活得久（成员按声明逆序析构）
    std::atomic<int> nVerdicts{0};
    QMutex mutexPush;
    std::vector<bool> vecTrust;
    QString strWhy;
    // 20261031 ZJH 审核 P3e：可信回调先睡这么久再记（0 = 不睡）。noteTrust 在锁里加计数、出锁后才回调——
    // 20261031 ZJH 睡一下把「计数已加、回调还没到」那一拍拉长，等计数器就去读回调结果的写法必红（负载高时本来 8 次红 2 次）
    std::atomic<int> nTrustDelayMs{0};
    RawSlave slave;
    SolutionAssembler asmbMaster{registry()};
    LinkAssembler linkMaster;

    void start(const quartz::link::ToolSpecMap& slaveSpecs) {
        nPort = freePort();
        slave.start(nPort, slaveSpecs);
        QString strErr;
        Solution sol = solutionFrom(QStringLiteral(R"({
            "version":1, "name":"主机",
            "stations":[
                {"name":"工位甲","executor":"slave:从机A","cameras":[],
                 "trigger":{"mode":"Software"},"flow":%2}
            ],
            "link":{"role":"master","aggregateWindowMs":3000,
                    "slaves":[{"name":"从机A","host":"127.0.0.1","port":%1}]}
        })").arg(nPort).arg(QString::fromUtf8(kSpecFlow)).toUtf8().constData());
        REQUIRE_MESSAGE(asmbMaster.build(sol, camTemplate(), &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(linkMaster.build(sol, asmbMaster, &strErr), strErr.toStdString());
        linkMaster.setVerdictSink([this](const quartz::link::PartVerdict&) { ++nVerdicts; });
        linkMaster.setFlowMatchFn([this](const QString& strStation, bool bTrusted, const QString& s) {
            // 20261031 ZJH 审核 P3e：用例要求时先睡一下再记（锁外睡，不挡用例读）
            if (const int nMs = nTrustDelayMs.load(); nMs > 0) QThread::msleep(static_cast<unsigned long>(nMs));
            QMutexLocker l(&mutexPush);
            CHECK(strStation == QStringLiteral("工位甲"));
            vecTrust.push_back(bTrusted);
            strWhy = s;
        });
        REQUIRE(linkMaster.start(&strErr));
        quartz::link::IStationExecutor* pRemote = linkMaster.executor(QStringLiteral("工位甲"));
        REQUIRE(pRemote != nullptr);
        REQUIRE_MESSAGE(waitFor([&] { linkMaster.tick(foundation::nowUs()); return pRemote->isReady(); }), "主从没能握手上线");
    }
    // 裸从机手工上送一条记录，指纹缺省与主机那份流程一致（HC10 那道门要放它过）
    void sendRecord(quint64 nPartNo, quint32 nFlowVersion = 0) {
        quartz::link::RunRecordMsg m;
        m.strStation = QStringLiteral("工位甲");
        m.nPartNo = nPartNo; m.nRunSeq = nPartNo; m.bOk = true; m.nTotalUs = 100; m.nDoneTsUs = 1;
        m.nFlowVersion = nFlowVersion != 0 ? nFlowVersion : quartz::link::flowFingerprint(QByteArray(kSpecFlow));
        QString strErr;
        REQUIRE_MESSAGE(slave.pWorker->send(quartz::link::LinkMsgType::RunRecord, m.toPayload(), &strErr), strErr.toStdString());
    }
    void stop() { linkMaster.stop(); slave.stop(); }
    // 20260920 ZJH 与 AlignRig 同款兜底：REQUIRE 抛异常跳过显式 rig.stop() 时，
    // 靠析构体在成员析构之前把线程停掉
    ~SpecRig() { stop(); }
};

}

TEST_CASE("接线 ⑮: 从机的算子参数规格与主机不一致——上线即发现、点名算子与键、拒推、记录不进汇总") {
    // 20260914 ZJH 用户 2026-09-14 裁定：规格不一致 ⇒ 拒绝推送并报明哪个算子哪些键。
    // 这一条钉的形状是「从机装着旧版 Template 插件」：同名、版本号也同（实践中恒为 0.1），
    // 只有参数规格不同。握手只比名字时它整条路是通的、且全程无人报错
    REQUIRE(HalconEngine::init(nullptr));
    quartz::link::ToolSpecMap slaveSpecs = localSpecs();
    REQUIRE(slaveSpecs.contains(QStringLiteral("Template")));
    REQUIRE(slaveSpecs[QStringLiteral("Template")].contains(QStringLiteral("delayMs")));
    const QString strReal = slaveSpecs[QStringLiteral("Template")][QStringLiteral("delayMs")];
    slaveSpecs[QStringLiteral("Template")][QStringLiteral("delayMs")] = QStringLiteral("Int|0|1");   // 上界收窄
    REQUIRE(strReal != QStringLiteral("Int|0|1"));

    SpecRig rig;
    // 20261031 ZJH 审核 P3e：回调每次先睡 150 ms——钉住「等回调本身、不等计数器」（等计数器的写法在这里必红）
    rig.nTrustDelayMs.store(150);
    rig.start(slaveSpecs);
    // ① 上线那一刻就判出来了，不用等谁推方案
    // 20261031 ZJH 审核 P3e：等推给界面的那一次（回调）本身，不等计数器——noteTrust 在锁里先加计数、出锁后才回调，
    // 20261031 ZJH 等到计数就去读回调结果是竞态（机器负载高时 8 次红 2 次）。回调到了，锁里的计数与结论一定已经写好
    REQUIRE_MESSAGE(waitFor([&] { QMutexLocker l(&rig.mutexPush); return !rig.vecTrust.empty(); }),
                    "从机的算子规格与主机不同，主机上线时却没发现");
    CHECK(rig.linkMaster.flowStats().nSpecMismatchAlarms == 1);   // 20261031 ZJH 计数也到了（回调之前就加好了）
    CHECK_FALSE(rig.linkMaster.flowMatched(QStringLiteral("工位甲")));
    CHECK(rig.linkMaster.flowStats().nMismatched == 1);
    {
        QMutexLocker l(&rig.mutexPush);
        REQUIRE(rig.vecTrust.size() == 1);
        CHECK_FALSE(rig.vecTrust[0]);
        // 推过去的原因要点名算子与键、两边签名都带：现场拿它对照两台机的插件版本
        CHECK(rig.strWhy.contains(QStringLiteral("算子 Template")));
        CHECK(rig.strWhy.contains(QStringLiteral("键 delayMs")));
        CHECK(rig.strWhy.contains(strReal));
        CHECK(rig.strWhy.contains(QStringLiteral("Int|0|1")));
    }
    // ② 推方案被拒，原因同样点名
    QString strErr;
    CHECK_FALSE(rig.linkMaster.executor(QStringLiteral("工位甲"))->pushFlow(QByteArray(kSpecFlow), 1, &strErr));
    CHECK(strErr.contains(QStringLiteral("算子 Template")));
    CHECK(strErr.contains(QStringLiteral("键 delayMs")));
    // ③ 这一站的记录不进汇总：指纹对得上（HC10 那道门放行）也照丢，因为算它的算子不可信
    rig.sendRecord(7);
    REQUIRE_MESSAGE(waitFor([&] { rig.linkMaster.tick(foundation::nowUs()); return rig.linkMaster.flowStats().nStaleRecords >= 1; }),
                    "规格不一致的工位的记录进了汇总");
    CHECK(rig.nVerdicts.load() == 0);
    // ④ 不刷屏
    CHECK(rig.linkMaster.flowStats().nSpecMismatchAlarms == 1);

    // ⑤ 方案文件也不一致了（记录带着别的指纹）⇒ HC10 那路也报一次；两路都坏，仍是一个工位
    const quint32 nRight = quartz::link::flowFingerprint(QByteArray(kSpecFlow));
    rig.sendRecord(9, nRight + 1);
    // 20261031 ZJH 审核 P3e：同 ①，等第二次回调本身（不等 nMismatchAlarms：它在回调之前就加了）
    REQUIRE(waitFor([&] { rig.linkMaster.tick(foundation::nowUs()); QMutexLocker l(&rig.mutexPush); return rig.vecTrust.size() >= 2; }));
    CHECK(rig.linkMaster.flowStats().nMismatchAlarms == 1);   // 20261031 ZJH 方案那路报了一次
    CHECK(rig.linkMaster.flowStats().nMismatched == 1);
    { QMutexLocker l(&rig.mutexPush); REQUIRE(rig.vecTrust.size() == 2); CHECK_FALSE(rig.vecTrust[1]); }
    // ⑥ 方案恢复一致（心跳报回正确指纹）而规格仍坏 ⇒ 推给界面的**仍是不可信**，并说明为什么。
    //    只推「恢复」两个字的话，界面会先绿一下——而那一站的结果还是不能信
    rig.slave.nHeartbeatFlow.store(nRight);
    REQUIRE_MESSAGE(waitFor([&] { rig.linkMaster.tick(foundation::nowUs()); QMutexLocker l(&rig.mutexPush); return rig.vecTrust.size() >= 3; }),
                    "方案恢复一致了，却没有推送");
    {
        QMutexLocker l(&rig.mutexPush);
        CHECK_FALSE(rig.vecTrust[2]);
        CHECK(rig.strWhy.contains(QStringLiteral("恢复")));
        CHECK(rig.strWhy.contains(QStringLiteral("但算子参数规格仍不一致")));
    }
    CHECK_FALSE(rig.linkMaster.flowMatched(QStringLiteral("工位甲")));
    CHECK(rig.linkMaster.flowStats().nMismatched == 1);
    rig.stop();
}

TEST_CASE("接线 ⑯: 规格一致时什么都不报、照推、记录照进汇总——⑮ 的对照") {
    // 20260914 ZJH 没有这一条的话，「比对」写成「永远不一致」⑮ 照样绿
    REQUIRE(HalconEngine::init(nullptr));
    SpecRig rig;
    rig.start(localSpecs());
    QThread::msleep(300);
    CHECK(rig.linkMaster.flowStats().nSpecMismatchAlarms == 0);
    CHECK(rig.linkMaster.flowMatched(QStringLiteral("工位甲")));
    { QMutexLocker l(&rig.mutexPush); CHECK(rig.vecTrust.empty()); }
    QString strErr;
    CHECK_MESSAGE(rig.linkMaster.executor(QStringLiteral("工位甲"))->pushFlow(QByteArray(kSpecFlow), 1, &strErr), strErr.toStdString());
    rig.sendRecord(8);
    REQUIRE_MESSAGE(waitFor([&] { rig.linkMaster.tick(foundation::nowUs()); return rig.nVerdicts.load() >= 1; }),
                    "规格一致，记录却没进汇总");
    CHECK(rig.linkMaster.flowStats().nStaleRecords == 0);
    rig.stop();
}

// ======================= 审核 S4：件号汇总不混用两台机的单调时钟 =======================

namespace {

// 20261029 ZJH 审核 S4（A3 第 1 条）：一台主机 + 一台裸从机，主机方案里两个远程工位（工位甲、工位乙）都派给这台从机。
// 记录由用例手工上送，完成时刻 nDoneTsUs 用例指定——模拟从机自己的 steady_clock（两台机开机时刻不同，差值可以是任意数）
struct ClockRig {
    quint16 nPort = 0;                                    // 20261029 ZJH 裸从机监听端口
    // 20261029 ZJH 与 SpecRig 同一条纪律：回调的写入目标声明在 linkMaster 之前，比链路线程活得久
    QMutex mutexVerdict;                                  // 20261029 ZJH 护 vecVerdicts（判定在 tick 线程上回调）
    std::vector<quartz::link::PartVerdict> vecVerdicts;   // 20261029 ZJH 收到的全线判定
    RawSlave slave;                                       // 20261029 ZJH 裸从机
    SolutionAssembler asmbMaster{registry()};             // 20261029 ZJH 主机装配器
    LinkAssembler linkMaster;                             // 20261029 ZJH 主机链路装配

    // 20261029 ZJH 起主从并等到握手上线。nWindowMs = 汇总窗口（毫秒）
    void start(int nWindowMs) {
        nPort = freePort();                               // 20261029 ZJH 挑一个空闲端口
        slave.start(nPort, localSpecs());                 // 20261029 ZJH 从机算子规格与主机一致：两站都可信
        QString strErr;                                   // 20261029 ZJH 装配错误文案
        Solution sol = solutionFrom(QStringLiteral(R"({
            "version":1, "name":"主机",
            "stations":[
                {"name":"工位甲","executor":"slave:从机A","cameras":[],"trigger":{"mode":"Software"},"flow":%3},
                {"name":"工位乙","executor":"slave:从机A","cameras":[],"trigger":{"mode":"Software"},"flow":%3}
            ],
            "link":{"role":"master","aggregateWindowMs":%2,
                    "slaves":[{"name":"从机A","host":"127.0.0.1","port":%1}]}
        })").arg(nPort).arg(nWindowMs).arg(QString::fromUtf8(kSpecFlow)).toUtf8().constData());
        REQUIRE_MESSAGE(asmbMaster.build(sol, camTemplate(), &strErr), strErr.toStdString());   // 20261029 ZJH 装配主机方案
        REQUIRE_MESSAGE(linkMaster.build(sol, asmbMaster, &strErr), strErr.toStdString());      // 20261029 ZJH 装配主从
        // 20261029 ZJH 收判定：拷一份进表
        linkMaster.setVerdictSink([this](const quartz::link::PartVerdict& v) {
            QMutexLocker l(&mutexVerdict);
            vecVerdicts.push_back(v);
        });
        REQUIRE(linkMaster.start(&strErr));               // 20261029 ZJH 起链路
        quartz::link::IStationExecutor* pRemote = linkMaster.executor(QStringLiteral("工位甲"));   // 20261029 ZJH 任一远程工位
        REQUIRE(pRemote != nullptr);
        REQUIRE_MESSAGE(waitFor([&] { linkMaster.tick(foundation::nowUs()); return pRemote->isReady(); }), "主从没能握手上线");
    }
    // 20261029 ZJH 裸从机上送一条记录：工位、件号、从机时钟上的完成时刻；指纹与主机那份流程一致（HC10 那道门放行）
    void sendRecord(const QString& strStation, quint64 nPartNo, qint64 nDoneTsUs) {
        quartz::link::RunRecordMsg m;                     // 20261029 ZJH 上报报文
        m.strStation = strStation;
        m.nPartNo = nPartNo; m.nRunSeq = nPartNo; m.bOk = true; m.nTotalUs = 100;
        m.nDoneTsUs = nDoneTsUs;                          // 20261029 ZJH 从机自己的单调时钟
        m.nFlowVersion = quartz::link::flowFingerprint(QByteArray(kSpecFlow));
        QString strErr;                                   // 20261029 ZJH 发送错误文案
        REQUIRE_MESSAGE(slave.pWorker->send(quartz::link::LinkMsgType::RunRecord, m.toPayload(), &strErr), strErr.toStdString());
    }
    // 20261029 ZJH 已收到几条判定
    int verdictCount() { QMutexLocker l(&mutexVerdict); return static_cast<int>(vecVerdicts.size()); }
    // 20261029 ZJH 第 i 条判定（拷贝）
    quartz::link::PartVerdict verdictAt(int i) { QMutexLocker l(&mutexVerdict); return vecVerdicts.at(static_cast<size_t>(i)); }
    void stop() { linkMaster.stop(); slave.stop(); }
    ~ClockRig() { stop(); }   // 20261029 ZJH 与 SpecRig 同款兜底：REQUIRE 抛出时也先停线程
};

constexpr qint64 kOneHourUs = 3600LL * 1000 * 1000;   // 20261029 ZJH 两台机开机时刻相差一小时（现场任意值都可能）

}   // namespace

TEST_CASE("审核 S4 接线: 从机时钟比主机慢一小时——远程工位先到的件不当场判超时，另一站到了凑齐出判定") {
    // 20261029 ZJH 原实现拿从机时钟上的 nDoneTsUs 当「第一条到达时刻」、再用主机时钟 tick：差出一小时，下一拍就按超时结算，
    // 缺席的工位乙判 NG；工位乙随后到达被当成迟到丢掉——只要远程先到，整件就判 NG
    REQUIRE(HalconEngine::init(nullptr));
    ClockRig rig;
    rig.start(30'000);                                                         // 20261029 ZJH 30 s 窗口：用例全程不该有超时
    rig.sendRecord(QStringLiteral("工位甲"), 5, foundation::nowUs() - kOneHourUs);   // 20261029 ZJH 从机开机比主机晚一小时
    // 20261029 ZJH 推进 300 ms（回环上记录早到了）：这期间不许出判定
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 300) { rig.linkMaster.tick(foundation::nowUs()); QThread::msleep(5); }
    CHECK_MESSAGE(rig.verdictCount() == 0, "只到了一站、窗口 30 s，却已经出了判定");
    // 20261029 ZJH 工位乙到达：凑齐，出一条「凑齐」的判定
    rig.sendRecord(QStringLiteral("工位乙"), 5, foundation::nowUs() - kOneHourUs);
    REQUIRE_MESSAGE(waitFor([&] { rig.linkMaster.tick(foundation::nowUs()); return rig.verdictCount() >= 1; }), "两站都到了却没有判定");
    const quartz::link::PartVerdict v = rig.verdictAt(0);                     // 20261029 ZJH 第一条判定
    CHECK(v.nPartKey == 5);
    CHECK_FALSE(v.bTimedOut);                                                  // 20261029 ZJH 凑齐出的，不是超时
    CHECK(v.lstMissing.isEmpty());
    CHECK(v.bOk);
    // 20261029 ZJH 跨度按主机时钟算：两站间隔 300 ms 出头，绝不是一小时量级
    CHECK(v.nSpanUs >= 0);
    CHECK(v.nSpanUs < 10'000'000);
    rig.stop();
}

TEST_CASE("审核 S4 接线: 从机时钟比主机快一小时——远程工位先到、另一站不来，照样按主机时钟超时出判定") {
    // 20261029 ZJH 原实现：nNowUs − nFirstUs 是负数，永远到不了超时，只能等汇总表攒满 256 件才被淘汰——缺席判定晚出 256 件
    REQUIRE(HalconEngine::init(nullptr));
    ClockRig rig;
    rig.start(300);                                                            // 20261029 ZJH 300 ms 窗口
    rig.sendRecord(QStringLiteral("工位甲"), 6, foundation::nowUs() + kOneHourUs);   // 20261029 ZJH 从机开机比主机早一小时
    // 20261029 ZJH 3 s 内必须按超时出判定（窗口 300 ms，留足余量）
    REQUIRE_MESSAGE(waitFor([&] { rig.linkMaster.tick(foundation::nowUs()); return rig.verdictCount() >= 1; }, 3000),
                    "从机时钟比主机快时，缺一站的件永远不超时");
    const quartz::link::PartVerdict v = rig.verdictAt(0);                     // 20261029 ZJH 第一条判定
    CHECK(v.nPartKey == 6);
    CHECK(v.bTimedOut);                                                        // 20261029 ZJH 超时出的
    REQUIRE(v.lstMissing.size() == 1);
    CHECK(v.lstMissing.first() == QStringLiteral("工位乙"));                  // 20261029 ZJH 点名没到的那一站
    CHECK_FALSE(v.bOk);                                                        // 20261029 ZJH 缺席按 NG
    // 20261029 ZJH 跨度按主机时钟算：至少一个窗口、至多几秒
    CHECK(v.nSpanUs >= 300'000);
    CHECK(v.nSpanUs < 10'000'000);
    rig.stop();
}

// ======================= HC12：停线闸 =======================

TEST_CASE("接线 ⑰: 件号错位 ⇒ 停线：件号源不再驱动、PLC 收到停线字、推给界面；人工复位才放行") {
    // 20260914 ZJH 用户 2026-09-14 裁定「错数据 ⇒ 默认停线 + 人工复位」。这一条把「停线」三件事
    // 与「复位」一起钉住：件到了不触发、PLC 那个字变了、界面收到推送；复位之后三样都回来
    REQUIRE(HalconEngine::init(nullptr));
    // 20260920 ZJH 同 ⑬：lineHoldFn 的写入目标声明在 rig 之前，保证它们比链路线程活得久
    QMutex mutexHold;
    std::vector<bool> vecHeld;
    QString strHoldWhy;
    AlignRig rig;
    rig.strLinkExtra = QStringLiteral(R"("holdOutput":{"channel":"PLC1","address":20},)");
    rig.linkMaster.setLineHoldFn([&](bool bHeld, const QString& s) {
        QMutexLocker l(&mutexHold);
        vecHeld.push_back(bHeld);
        strHoldWhy = s;
    });
    rig.start();
    quartz::link::IStationExecutor* pRemote = rig.linkMaster.executor(QStringLiteral("工位甲"));
    REQUIRE(pRemote != nullptr);
    REQUIRE(waitFor([&] { rig.pump(); return pRemote->isReady(); }));
    REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.alignStats().nBasesSent >= 1; }));
    CHECK_FALSE(rig.linkMaster.lineHeld());

    // 主机停在第 1 件而从机的相机一直出帧 ⇒ 件号错位 ⇒ 停线
    QString strErr;
    REQUIRE(rig.asmbMaster.commPool().writeWords(QStringLiteral("PLC1"), 10, {1}, &strErr));
    REQUIRE_MESSAGE(waitFor([&] { rig.pump(); return rig.linkMaster.lineHeld(); }, 15000), "件号错位了却没停线");
    CHECK(rig.linkMaster.holdStats().nHolds == 1);
    CHECK(rig.linkMaster.holdReason().contains(QStringLiteral("工位甲")));
    CHECK(rig.linkMaster.holdReason().contains(QStringLiteral("件号错位")));
    {
        QMutexLocker l(&mutexHold);
        REQUIRE(vecHeld.size() == 1);
        CHECK(vecHeld[0]);
        CHECK(strHoldWhy.contains(QStringLiteral("件号错位")));
    }
    // ② PLC 那个字：停线 ⇒ 1（在件号源线程上写，最多晚一拍）
    QVector<quint16> vecWord;
    REQUIRE(waitFor([&] {
        vecWord.clear();
        return rig.asmbMaster.commPool().readWords(QStringLiteral("PLC1"), 20, 1, &vecWord, &strErr) && vecWord.size() == 1 && vecWord[0] == 1;
    }));
    CHECK(rig.linkMaster.holdStats().nOutputFailures == 0);
    // ① 停线中件到了不触发：PLC 再给两件，都计进「没检」
    REQUIRE(rig.asmbMaster.commPool().writeWords(QStringLiteral("PLC1"), 10, {2}, &strErr));
    REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.holdStats().nPartsSkipped >= 1; }));
    REQUIRE(rig.asmbMaster.commPool().writeWords(QStringLiteral("PLC1"), 10, {3}, &strErr));
    REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.holdStats().nPartsSkipped >= 2; }));

    // 复位：重新对齐 + 放行；PLC 那个字回 0；界面收到 false
    REQUIRE_MESSAGE(rig.linkMaster.resetLine(&strErr), strErr.toStdString());
    CHECK_FALSE(rig.linkMaster.lineHeld());
    CHECK(rig.linkMaster.holdStats().nReleases == 1);
    CHECK(rig.linkMaster.alignStats().nBasesSent == 2);
    CHECK(rig.linkMaster.partAligned(QStringLiteral("工位甲")));
    REQUIRE(waitFor([&] {
        vecWord.clear();
        return rig.asmbMaster.commPool().readWords(QStringLiteral("PLC1"), 20, 1, &vecWord, &strErr) && vecWord.size() == 1 && vecWord[0] == 0;
    }));
    {
        QMutexLocker l(&mutexHold);
        REQUIRE(vecHeld.size() == 2);
        CHECK_FALSE(vecHeld[1]);
    }
    // 放行之后件号照常驱动（没再计「没检」）
    const quint64 nSkipped = rig.linkMaster.holdStats().nPartsSkipped;
    REQUIRE(rig.asmbMaster.commPool().writeWords(QStringLiteral("PLC1"), 10, {4}, &strErr));
    QThread::msleep(200);
    rig.pump();
    CHECK(rig.linkMaster.holdStats().nPartsSkipped == nSkipped);
    rig.stop();
}

TEST_CASE("接线 ⑱: 停线期间主机驱动的工位一件都不跑，放行后接着跑——手工停线也走同一道闸") {
    // 20260914 ZJH 单机多工位（主机 + 空从机表）+ PLC 件号源 + 本机 Software 工位：
    // 件号到了就触发、出全线判定。停线之后件号照到、判定不再出；放行之后又出。
    // 手工停线不受 stopLineOnError 管：人按下去的一定要停
    REQUIRE(HalconEngine::init(nullptr));
    Solution sol = solutionFrom(R"({
        "version":1, "name":"主机",
        "cameras":{"Sim1":{}},
        "comm":{"channels":[
            {"name":"PLC1","kind":"slave","transport":{"type":"tcpServer","port":0},
             "protocol":{"type":"modbusTcp","unitId":1},"registerSize":64}
        ]},
        "stations":[
            {"name":"工位乙","executor":"local","cameras":["Sim1"],
             "trigger":{"mode":"Software","timeoutMs":500},
             "queue":{"capacity":4,"policy":"DropOldest","maxAgeMs":500},
             "flow":{"nodes":[{"name":"模板","type":"Template","params":{}}],"edges":[]}}
        ],
        "link":{"role":"master","stopLineOnError":false,"aggregateWindowMs":3000,
                "partSource":{"type":"plc","channel":"PLC1","address":10,"pollMs":5}}
    })");
    SolutionAssembler asmb(registry());
    QString strErr;
    REQUIRE_MESSAGE(asmb.build(sol, camTemplate(), &strErr), strErr.toStdString());
    // 20260920 ZJH 同上：verdictSink 的写入目标声明在 LinkAssembler 之前
    std::atomic<int> nVerdicts{0};
    LinkAssembler link;
    REQUIRE_MESSAGE(link.build(sol, asmb, &strErr), strErr.toStdString());
    asmb.setPublisher([&link](const RunRecord& rec) { link.onRecord(rec); });
    link.setVerdictSink([&](const quartz::link::PartVerdict&) { ++nVerdicts; });
    REQUIRE_MESSAGE(asmb.startAll(&strErr), strErr.toStdString());
    REQUIRE(link.start(&strErr));

    REQUIRE(asmb.commPool().writeWords(QStringLiteral("PLC1"), 10, {1}, &strErr));
    REQUIRE(waitFor([&] { link.tick(foundation::nowUs()); return nVerdicts.load() >= 1; }));

    link.holdLine(QStringLiteral("试一下"));          // stopLineOnError 是 false，手工照样停
    CHECK(link.lineHeld());
    CHECK(link.holdReason().contains(QStringLiteral("手工停线：试一下")));
    REQUIRE(asmb.commPool().writeWords(QStringLiteral("PLC1"), 10, {2}, &strErr));
    REQUIRE(waitFor([&] { link.tick(foundation::nowUs()); return link.holdStats().nPartsSkipped >= 1; }));
    QThread::msleep(600);
    link.tick(foundation::nowUs());
    CHECK(nVerdicts.load() == 1);                      // 第 2 件没检，没有判定
    CHECK(link.partStats().nParts >= 2);               // 但件号源照样看到了它

    REQUIRE_MESSAGE(link.resetLine(&strErr), strErr.toStdString());
    CHECK_FALSE(link.lineHeld());
    REQUIRE(asmb.commPool().writeWords(QStringLiteral("PLC1"), 10, {3}, &strErr));
    REQUIRE_MESSAGE(waitFor([&] { link.tick(foundation::nowUs()); return nVerdicts.load() >= 2; }), "放行之后件号没再驱动工位");

    link.stop();
    asmb.stopAll();
}

TEST_CASE("接线 ⑲: 算子规格不一致 ⇒ 停线；原因没清就拒绝复位并说明") {
    // 20260914 ZJH 放了行而原因还在，下一次不会再报（报警只在变化时报一次）——那等于把闸拆了
    REQUIRE(HalconEngine::init(nullptr));
    quartz::link::ToolSpecMap slaveSpecs = localSpecs();
    slaveSpecs[QStringLiteral("Template")][QStringLiteral("delayMs")] = QStringLiteral("Int|0|1");
    SpecRig rig;
    rig.start(slaveSpecs);
    REQUIRE(waitFor([&] { return rig.linkMaster.lineHeld(); }));
    CHECK(rig.linkMaster.holdReason().contains(QStringLiteral("算子参数规格不一致")));
    QString strErr;
    CHECK_FALSE(rig.linkMaster.resetLine(&strErr));
    CHECK(strErr.contains(QStringLiteral("不能放行")));
    CHECK(strErr.contains(QStringLiteral("Template")));
    CHECK(rig.linkMaster.lineHeld());
    CHECK(rig.linkMaster.holdStats().nReleases == 0);
    rig.stop();
}

TEST_CASE("接线 ⑳: 方案不一致 ⇒ 停线；从机换回同一份后原因自清，但仍要人工复位才放行") {
    REQUIRE(HalconEngine::init(nullptr));
    SpecRig rig;
    rig.start(localSpecs());
    const quint32 nRight = quartz::link::flowFingerprint(QByteArray(kSpecFlow));
    rig.sendRecord(5, nRight + 1);                     // 带着别的指纹 ⇒ 方案不一致
    REQUIRE(waitFor([&] { rig.linkMaster.tick(foundation::nowUs()); return rig.linkMaster.lineHeld(); }));
    CHECK(rig.linkMaster.holdReason().contains(QStringLiteral("方案不一致")));
    QString strErr;
    CHECK_FALSE(rig.linkMaster.resetLine(&strErr));   // 原因还在
    // 从机换回同一份（心跳报回正确指纹）⇒ 原因自清，但**不自动放行**
    rig.slave.nHeartbeatFlow.store(nRight);
    REQUIRE(waitFor([&] { rig.linkMaster.tick(foundation::nowUs()); return rig.linkMaster.holdReason().isEmpty(); }));
    CHECK(rig.linkMaster.lineHeld());                  // 用户裁定：要人工复位
    REQUIRE_MESSAGE(rig.linkMaster.resetLine(&strErr), strErr.toStdString());
    CHECK_FALSE(rig.linkMaster.lineHeld());
    CHECK(rig.linkMaster.holdStats().nReleases == 1);
    rig.stop();
}

TEST_CASE("接线 ㉑: stopLineOnError=false 时照样报警、照样丢记录，只是不停线") {
    REQUIRE(HalconEngine::init(nullptr));
    AlignRig rig;
    rig.strLinkExtra = QStringLiteral(R"("stopLineOnError":false,)");
    rig.start();
    quartz::link::IStationExecutor* pRemote = rig.linkMaster.executor(QStringLiteral("工位甲"));
    REQUIRE(pRemote != nullptr);
    REQUIRE(waitFor([&] { rig.pump(); return pRemote->isReady(); }));
    REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.alignStats().nBasesSent >= 1; }));
    QString strErr;
    REQUIRE(rig.asmbMaster.commPool().writeWords(QStringLiteral("PLC1"), 10, {1}, &strErr));
    REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.alignStats().nDriftAlarms >= 1; }, 15000));
    QThread::msleep(300);
    CHECK_FALSE(rig.linkMaster.lineHeld());
    CHECK(rig.linkMaster.holdStats().nHolds == 0);
    rig.stop();
}

TEST_CASE("接线 ㉒: 配了 holdOutput 却没有 partSource ⇒ 装配期就拒并说明") {
    // 20260914 ZJH 停线信号在件号源那条线程上写，没有那条线程就没人写——留到运行期的表现是
    // 「配了停线输出，停线时 PLC 却没收到」，那正是最不该静默的一种错
    REQUIRE(HalconEngine::init(nullptr));
    Solution sol = solutionFrom(R"({
        "version":1, "name":"主机",
        "comm":{"channels":[
            {"name":"PLC1","kind":"slave","transport":{"type":"tcpServer","port":0},
             "protocol":{"type":"modbusTcp","unitId":1},"registerSize":64}
        ]},
        "stations":[],
        "link":{"role":"master","holdOutput":{"channel":"PLC1","address":20}}
    })");
    SolutionAssembler asmb(registry());
    QString strErr;
    REQUIRE_MESSAGE(asmb.build(sol, camTemplate(), &strErr), strErr.toStdString());
    LinkAssembler link;
    CHECK_FALSE(link.build(sol, asmb, &strErr));
    CHECK(strErr.contains(QStringLiteral("holdOutput")));
    CHECK(strErr.contains(QStringLiteral("partSource")));
}

// ================= 20260922 ZJH 配方层 P4：从机跟着主机换配方 =================
// 用户 09-22 追加：「**从机也要用配方切换**」。架构 §8.2 的裁定是主机下发、从机跟随，
// 而 PushFlowMsg 的字段 {工位, flowJson, 版本戳} 与那一行逐字对应——
// src/05主从/README.md 自认缺的只是「谁去调 pushFlow——生产代码里一处都没有」。
// 这一组测的就是新接上的那一段。

TEST_CASE("配方下发 ①: 只推远程工位，本机工位不推；没有链路的要点名报出来") {
    // 为什么要钉「只推远程」：本机工位就在这台机上跑，给自己推一遍流程是纯粹的浪费，
    // 而且会走一遍 LocalExecutor::pushFlow → 重装配，把产线白停一次
    LinkAssembler asmPush;
    Solution sol = solutionFrom(R"({
        "name":"混合",
        "link":{"role":"master","slaves":[]},
        "stations":[
            {"name":"本机甲","executor":"local","cameras":[],"trigger":"Software",
             "flow":{"nodes":[{"name":"模板","type":"Template","params":{}}],"edges":[]}},
            {"name":"远程乙","executor":"slave:从机1","cameras":[],"trigger":"Software",
             "flow":{"nodes":[{"name":"模板","type":"Template","params":{}}],"edges":[]}}
        ]})");

    QStringList lstFailed;
    const int nOk = asmPush.pushFlowToSlaves(sol, &lstFailed);

    // 没装配过 ⇒ 一个执行器都没有。远程那一站要进失败名单，本机那一站**根本不该出现**
    CHECK(nOk == 0);
    REQUIRE(lstFailed.size() == 1);
    CHECK(lstFailed.at(0).contains(QStringLiteral("远程乙")));
    CHECK_FALSE(lstFailed.at(0).contains(QStringLiteral("本机甲")));
    // 失败原因要说得出是「没链路」，不能只给一句空泛的失败——那一站还在按旧配方跑，
    // 是操作员必须知道的事
    CHECK(lstFailed.at(0).contains(QStringLiteral("链路")));
}

TEST_CASE("配方下发 ②: 换型窗口内先不判停线，窗口耗尽仍不一致就照旧停线") {
    // **这一条是整个 P4 的要害**。主机换配方时 build() 会按新配方重算期望指纹，而从机要停机、
    // 改方案、重装配、重算指纹才跟得上——这段时间它上报的还是旧指纹。不开窗口的话，
    // 每一次换配方都会当场把整条线停住，而那恰恰是换型**正常工作**的表现。
    //
    // 但窗口**不能是无限容忍**：一台悄悄没换过去的从机比停线危险得多（它在按旧配方判良品）。
    // 所以窗口耗尽之后必须恢复原判据。**两半都要钉**——只钉前一半的话，
    // 「把判据整个删掉」这种改法也能让用例通过。
    //
    // 观测点的选法踩过一次坑，记在这里：第一版把窗口开在**第一次报警之后**，然后等计数再涨——
    // 永远等不到。因为既有的「不刷屏」逻辑是**一个工位只报一次，直到它变回来**
    // （用例 ⑬ 明文钉着这条）。所以窗口必须开在任何一拍心跳被处理**之前**，
    // 让那唯一的一次报警本身成为观测对象：窗口内它不该出现，窗口耗尽它必须出现
    REQUIRE(HalconEngine::init(nullptr));
    AlignRig rig;
    rig.strTriggerMode = QStringLiteral("Software");   // 记录那条路堵死，只让心跳带指纹上来
    // 两台机跑**不同**的流程 ⇒ 指纹必然对不上（与既有用例 ⑬ 同一套造法）
    rig.strMasterFlow = QStringLiteral(R"({"nodes":[{"name":"模板","type":"Template","params":{"delayMs":7}}],"edges":[]})");
    rig.linkMaster.setFlowSwitchGraceMs(4000);   // 缺省 20 秒用例等不起，调成 4 秒
    rig.start();

    // ① **在第一次 pump 之前**开窗口：pump 才是处理心跳的地方，所以此刻一拍都还没判过。
    //    推本身会失败（从机那头没接 flowApply），但**窗口该开还是要开**——
    //    窗口的开启不依赖推成功，这是故意的：推出去了就该给从机时间去换
    QStringList lstFailed;
    rig.linkMaster.pushFlowToSlaves(rig.m_solMaster, &lstFailed);
    CHECK(rig.linkMaster.flowStats().nMismatchAlarms == 0);

    // ② 窗口内（约 4 秒，这里只走 1.5 秒）：指纹一直对不上，但**一次都不该报**。
    //    不这样的话，每次换配方都会在从机还没跟上的那几秒里把整条线停住
    for (int i = 0; i < 5; ++i) { rig.pump(); QThread::msleep(300); }
    CHECK_MESSAGE(rig.linkMaster.flowStats().nMismatchAlarms == 0,
                  "换型窗口里不该报不一致——否则每次换配方都会当场停线");

    // ③ 窗口耗尽之后：照旧报、照旧停线。删掉这半边的话，一台没换过去的从机永远不会被发现，
    //    而它正在按旧配方判良品——那比停线危险得多
    REQUIRE_MESSAGE(waitFor([&] { rig.pump(); return rig.linkMaster.flowStats().nMismatchAlarms >= 1; }, 20000),
                    "换型窗口耗尽之后仍然对不上，主机必须恢复停线——无限容忍比停线危险得多");
    CHECK_FALSE(rig.linkMaster.flowMatched(QStringLiteral("工位甲")));
    rig.stop();
}

// 20261015 ZJH Q13a 评审 A-I1：纯主机（本机零工位、工位全派给从机）——装配器跳过 executor 不是 local 的工位，里面一个工位都没有，
// 产线运行时原来判成「未装配」：开机停住、启动被拒，链路与件号源永远起不来（改前开机的 assembleAndStart 不查空容器，能跑）
TEST_CASE("Q13a review A-I1: a pure master with every station on a slave boots to running through the line steps") {
    const quint16 nPort = freePort();   // 20261015 ZJH 没有从机在听：链路退避重连，不挡开机
    Solution solMaster = solutionFrom(QStringLiteral(R"({
        "version":1, "name":"主机",
        "stations":[
            {"name":"工位甲","executor":"slave:从机A","cameras":[],
             "trigger":{"mode":"Software"},
             "flow":{"nodes":[{"name":"模板","type":"Template","params":{}}],"edges":[]}}
        ],
        "link":{"role":"master","aggregateWindowMs":3000,
                "slaves":[{"name":"从机A","host":"127.0.0.1","port":%1}]}
    })").arg(nPort).toUtf8().constData());
    SolutionAssembler sa(registry());
    LinkAssembler link;
    const SimCameraConfig cam = camTemplate();
    quartz::app::LineStepDeps deps;
    deps.pSa = &sa;
    deps.pSol = &solMaster;
    deps.pCamTemplate = &cam;
    deps.pLink = &link;
    quartz::vision::LineRuntime rt;   // 20261015 ZJH 声明在装配器 / 主从之后：先析构
    rt.setSteps(quartz::app::makeLineSteps(deps));
    QString strErr;
    REQUIRE_MESSAGE(rt.boot(true, &strErr), strErr.toStdString());
    CHECK(sa.stationNames().isEmpty());              // 20261015 ZJH 本机确实没有工位
    CHECK(link.hasRemoteStations());
    CHECK(rt.state() == quartz::vision::LineState::Running);
    CHECK(sa.started());
    rt.shutdown();
    quartz::app::lineStop(deps);                     // 20261015 ZJH 停链路与装配器（运行时不管析构）
}

// 20261015 ZJH Q13a：换型之后主机不再当场推流程（停着换型时链路没起，必失败；在跑换型时链路刚重启，可能在会话上线前被丢），
// 改成登记欠推、链路上线那一拍推；平常的上线（重连）不推，免得打扰从机
TEST_CASE("Q13a link: a requested flow push goes out on the next online beat; an ordinary online pushes nothing") {
    REQUIRE(HalconEngine::init(nullptr));
    {
        AlignRig rig;
        rig.bSlaveAcceptsFlows = true;
        rig.strMasterFlow = QStringLiteral(R"({"nodes":[{"name":"模板","type":"Template","params":{"delayMs":7}}],"edges":[]})");
        rig.start();
        rig.linkMaster.requestFlowPush();   // 20261015 ZJH 换型之后登记（tick 还没认出上线）
        REQUIRE_MESSAGE(waitFor([&] { rig.pump(); return rig.nFlowsApplied.load() >= 1; }, 10000), "上线那一拍没有推");
        QByteArray got;
        {
            QMutexLocker l(&rig.mutexApplied);
            got = rig.lastAppliedFlow;
        }
        const quartz::vision::StationDef* pDef = rig.m_solMaster.station(QStringLiteral("工位甲"));
        REQUIRE(pDef != nullptr);
        CHECK(quartz::link::flowFingerprint(got) == quartz::link::flowFingerprint(QJsonDocument(pDef->flow.toJson()).toJson(QJsonDocument::Compact)));
        for (int i = 0; i < 5; ++i) {   // 20261015 ZJH 只推一次
            rig.pump();
            QThread::msleep(50);
        }
        CHECK(rig.nFlowsApplied.load() == 1);
        rig.stop();
    }
    {
        AlignRig rig;   // 20261015 ZJH 没登记：上线不推
        rig.bSlaveAcceptsFlows = true;
        rig.start();
        REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.alignStats().nBasesSent >= 1; }, 10000));   // 20261015 ZJH tick 认出了上线（20261019 ZJH Q13f 评审：基准改在第一拍心跳立，那时 tick 早已认出上线）
        for (int i = 0; i < 5; ++i) {
            rig.pump();
            QThread::msleep(50);
        }
        CHECK(rig.nFlowsApplied.load() == 0);
        rig.stop();
    }
}

TEST_CASE("Q13a link: a pending push refused by the master-only tool gate is reported through the failure callback") {
    REQUIRE(HalconEngine::init(nullptr));
    AlignRig rig;
    rig.bSlaveAcceptsFlows = true;
    // 20261015 ZJH 远程工位的流程里有只许主机用的算子：推送当场被拒（PLC 是主机全线唯一出口）
    rig.strMasterFlow = QStringLiteral(R"({"nodes":[{"name":"写PLC","type":"PlcWrite","params":{}}],"edges":[]})");
    QStringList lstFailed;   // 20261015 ZJH 失败回调（主线程上调）
    rig.linkMaster.setFlowPushFailedFn([&lstFailed](const QString& strStation, const QString& strWhy) { lstFailed << strStation + QStringLiteral("：") + strWhy; });
    rig.start();
    rig.linkMaster.requestFlowPush();
    REQUIRE_MESSAGE(waitFor([&] { rig.pump(); return !lstFailed.isEmpty(); }, 10000), "推送被拒却没报出来");
    CHECK(lstFailed.first().contains(QStringLiteral("工位甲")));
    CHECK(lstFailed.first().contains(QStringLiteral("PlcWrite")));
    CHECK(rig.nFlowsApplied.load() == 0);
    rig.stop();
}

TEST_CASE("Q13a review A-C2: with an asynchronous flow apply the slave keeps reporting its running flow after accepting a push") {
    // 20261015 ZJH 组合根注入了「收到推送之后怎么办」（应用是异步的）：LinkAssembler 让 SlaveAgent 收下推送时不改指纹，
    // 等真装上了由 buildSlave 登记。本夹具的应用只记一笔、不真装——从机报的应当一直是在跑的旧流程，窗口过后主机照旧判不一致
    REQUIRE(HalconEngine::init(nullptr));
    AlignRig rig;
    rig.bSlaveAcceptsFlows = true;
    rig.strMasterFlow = QStringLiteral(R"({"nodes":[{"name":"模板","type":"Template","params":{"delayMs":7}}],"edges":[]})");
    rig.linkMaster.setFlowSwitchGraceMs(300);   // 20261015 ZJH 换型窗口压短
    rig.start();
    rig.linkMaster.requestFlowPush();
    REQUIRE(waitFor([&] { rig.pump(); return rig.nFlowsApplied.load() >= 1; }, 10000));
    // 20261015 ZJH 窗口过后、心跳又来过几拍：主机看到的仍是旧指纹（收下不等于装上）
    REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.flowStats().nMismatchAlarms >= 1; }, 10000));
    CHECK_FALSE(rig.linkMaster.flowMatched(QStringLiteral("工位甲")));
    rig.stop();
}

TEST_CASE("Q13b review A-I3: an owed flow push survives a release and a rebuild of the master link and goes out when the link comes online") {
    // 20261015 ZJH 停着换型（链路没起）登记欠推 → 起线之前一次重装 / 释放（卸载、同号准备、复位、编辑器应用、启动前补欠装）→ 起线：
    // 原来欠推挂在链路槽上、随 clearAll 一起没了，从机还跑旧流程、指纹不一致停线
    REQUIRE(HalconEngine::init(nullptr));
    AlignRig rig;
    rig.bSlaveAcceptsFlows = true;
    rig.strMasterFlow = QStringLiteral(R"({"nodes":[{"name":"模板","type":"Template","params":{"delayMs":7}}],"edges":[]})");
    rig.start();
    rig.linkMaster.stop();              // 20261015 ZJH 产线停着：链路没起
    rig.linkMaster.requestFlowPush();   // 20261015 ZJH 停着换型之后登记（tick 从没认出过上线：记成欠推）
    rig.linkMaster.release();           // 20261015 ZJH 起线之前的一次释放（卸载）
    QString strErr;
    REQUIRE_MESSAGE(rig.linkMaster.build(rig.m_solMaster, rig.asmbMaster, &strErr), strErr.toStdString());   // 20261015 ZJH 再装（准备 / 复位）
    REQUIRE(rig.linkMaster.start(&strErr));   // 20261015 ZJH 起线
    REQUIRE_MESSAGE(waitFor([&] { rig.pump(); return rig.nFlowsApplied.load() >= 1; }, 10000), "欠推随重装丢了：上线那一拍没有推");
    rig.stop();
}

// =====================================================================================
// 20261018 ZJH Q13f-T3 从机链路随装配起（设计 docs/superpowers/specs/2026-10-18-quartz-q13f-master-slave-design.md R1、R2）
// =====================================================================================
TEST_CASE("Q13f-T3 link assembler: a slave whose line is stopped is reachable and takes a push; start opens the station gate, stopLine closes it and keeps the link") {
    REQUIRE(HalconEngine::init(nullptr));
    const quint16 nPort = freePort();
    Solution solSlave = solutionFrom(QStringLiteral(R"({
        "version":1, "name":"从机",
        "cameras":{"Sim1":{}},
        "stations":[
            {"name":"工位甲","executor":"local","cameras":["Sim1"],
             "trigger":{"mode":"Software","timeoutMs":500},
             "queue":{"capacity":4,"policy":"DropOldest","maxAgeMs":500},
             "flow":{"nodes":[{"name":"模板","type":"Template","params":{}}],"edges":[]}}
        ],
        "link":{"role":"slave","listenPort":%1}
    })").arg(nPort).toUtf8().constData());
    SolutionAssembler asmbSlave(registry());
    QString strErr;
    REQUIRE_MESSAGE(asmbSlave.build(solSlave, camTemplate(), &strErr), strErr.toStdString());
    std::atomic<int> nPushed{0};   // 20261018 ZJH 从机收下了几次推送（声明在链路之前：链路线程停了它才死）
    LinkAssembler linkSlave;
    linkSlave.setFlowApply([&nPushed](const QString&, const QByteArray&, quint32, QString*) {
        ++nPushed;
        return true;
    });
    REQUIRE_MESSAGE(linkSlave.build(solSlave, asmbSlave, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(linkSlave.startEndpoint(&strErr), strErr.toStdString());   // 20261018 ZJH 产线停着：只起链路
    CHECK(linkSlave.endpointRunning());
    CHECK_FALSE(linkSlave.stationsOpen());   // 20261018 ZJH 门关着
    Solution solMaster = solutionFrom(QStringLiteral(R"({
        "version":1, "name":"主机",
        "stations":[
            {"name":"工位甲","executor":"slave:从机A","cameras":[],
             "trigger":{"mode":"Software"},
             "flow":{"nodes":[{"name":"模板","type":"Template","params":{}}],"edges":[]}}
        ],
        "link":{"role":"master","aggregateWindowMs":3000,
                "slaves":[{"name":"从机A","host":"127.0.0.1","port":%1}]}
    })").arg(nPort).toUtf8().constData());
    SolutionAssembler asmbMaster(registry());
    REQUIRE_MESSAGE(asmbMaster.build(solMaster, camTemplate(), &strErr), strErr.toStdString());
    LinkAssembler linkMaster;
    REQUIRE_MESSAGE(linkMaster.build(solMaster, asmbMaster, &strErr), strErr.toStdString());
    REQUIRE(linkMaster.start(&strErr));
    quartz::link::IStationExecutor* pRemote = linkMaster.executor(QStringLiteral("工位甲"));
    REQUIRE(pRemote != nullptr);
    REQUIRE_MESSAGE(waitFor([pRemote] { return pRemote->isReady(); }), "停着的从机连不上");
    // 20261018 ZJH 停着照样推得下流程
    QStringList lstFailed;
    CHECK(linkMaster.pushFlowToSlaves(solMaster, &lstFailed) == 1);
    CHECK(waitFor([&nPushed] { return nPushed.load() == 1; }));
    // 20261018 ZJH 起线开门；只停线关门、链路照旧（主机那头仍在线）
    REQUIRE(linkSlave.start(&strErr));
    CHECK(linkSlave.stationsOpen());
    linkSlave.stopLine();
    CHECK_FALSE(linkSlave.stationsOpen());
    CHECK(linkSlave.endpointRunning());
    QThread::msleep(100);
    CHECK(pRemote->isReady());
    linkMaster.stop();
    linkSlave.stop();
    CHECK_FALSE(linkSlave.endpointRunning());
}

// =====================================================================================
// 20261018 ZJH Q13f-T4 主机带从机起停（设计 docs/superpowers/specs/2026-10-18-quartz-q13f-master-slave-design.md R5–R7）
// =====================================================================================
namespace {

// 20261018 ZJH 一对真回环 TCP 上的主从：从机停着（只起链路）、主机在跑；从机把收到的 Control 记下来（链路线程上调）
struct CtlPair {
    quint16                          nPort = 0;
    std::atomic<int>                 nStart{0};    // 20261018 ZJH 从机收到几次 Start（声明在链路之前：链路线程停了它才死）
    std::atomic<int>                 nStop{0};     // 20261018 ZJH 从机收到几次 Stop
    std::atomic<int>                 nControlDelayMs{0};   // 20261019 ZJH Q13f 评审：从机收到控制后睡多久再应答（慢应答的用例置上）
    std::unique_ptr<SolutionAssembler> pAsmSlave, pAsmMaster;
    std::unique_ptr<LinkAssembler>   pSlave, pMaster;
    Solution                         solSlave, solMaster;

    // 20261019 ZJH Q13f 评审：nHeartbeatMs = 两边的心跳周期（重连用例要拉长，留出第一拍心跳之前的窗口）
    explicit CtlPair(int nHeartbeatMs = 500) {
        REQUIRE(HalconEngine::init(nullptr));
        nPort = freePort();
        solSlave = solutionFrom(QStringLiteral(R"({
            "version":1, "name":"从机",
            "cameras":{"Sim1":{}},
            "stations":[
                {"name":"工位甲","executor":"local","cameras":["Sim1"],
                 "trigger":{"mode":"Software","timeoutMs":500},
                 "queue":{"capacity":4,"policy":"DropOldest","maxAgeMs":500},
                 "flow":{"nodes":[{"name":"模板","type":"Template","params":{}}],"edges":[]}}
            ],
            "link":{"role":"slave","listenPort":%1,"heartbeatMs":%2}
        })").arg(nPort).arg(nHeartbeatMs).toUtf8().constData());
        QString strErr;
        pAsmSlave = std::make_unique<SolutionAssembler>(registry());
        REQUIRE_MESSAGE(pAsmSlave->build(solSlave, camTemplate(), &strErr), strErr.toStdString());
        pSlave = std::make_unique<LinkAssembler>();
        pSlave->setControl([this](const QString& strAction, const QString&, QString*) {
            const int nDelay = nControlDelayMs.load();   // 20261019 ZJH Q13f 评审：慢应答（从机链路线程上睡，应答跟着晚）
            if (nDelay > 0) QThread::msleep(static_cast<unsigned long>(nDelay));
            if (strAction == QStringLiteral("Start")) ++nStart;
            else if (strAction == QStringLiteral("Stop")) ++nStop;
            return true;
        });
        REQUIRE_MESSAGE(pSlave->build(solSlave, *pAsmSlave, &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(pSlave->startEndpoint(&strErr), strErr.toStdString());
        solMaster = solutionFrom(QStringLiteral(R"({
            "version":1, "name":"主机",
            "stations":[
                {"name":"工位甲","executor":"slave:从机A","cameras":[],
                 "trigger":{"mode":"Software"},
                 "flow":{"nodes":[{"name":"模板","type":"Template","params":{}}],"edges":[]}}
            ],
            "link":{"role":"master","aggregateWindowMs":3000,"heartbeatMs":%2,
                    "slaves":[{"name":"从机A","host":"127.0.0.1","port":%1}]}
        })").arg(nPort).arg(nHeartbeatMs).toUtf8().constData());
        pAsmMaster = std::make_unique<SolutionAssembler>(registry());
        REQUIRE_MESSAGE(pAsmMaster->build(solMaster, camTemplate(), &strErr), strErr.toStdString());
        pMaster = std::make_unique<LinkAssembler>();
        REQUIRE_MESSAGE(pMaster->build(solMaster, *pAsmMaster, &strErr), strErr.toStdString());
    }
    // 20261018 ZJH 先停主机、再停从机（链路线程先于回调目标停：析构体先于成员析构跑）
    ~CtlPair() {
        if (pMaster) pMaster->stop();
        if (pSlave) pSlave->stop();
    }
    // 20261018 ZJH 替组合根喂节拍等一个条件
    template <class Fn>
    bool pumpFor(Fn fn, int nMaxMs) {
        return waitFor([&] {
            pMaster->tick(foundation::nowUs());
            return fn();
        }, nMaxMs);
    }
    // 20261018 ZJH 主机看到的这台从机状态位（不知道 = -1）
    int slaveBits() const {
        const auto map = pMaster->slaveLines();
        const auto it = map.constFind(QStringLiteral("从机A"));
        return (it == map.constEnd() || !it.value().bKnown) ? -1 : static_cast<int>(it.value().nBits);
    }
};

}   // namespace

TEST_CASE("Q13f-T4 link assembler: a running master starts a slave that reports ready, resends only after the retry interval, and leaves a taken-over or failed slave alone") {
    CtlPair p;
    p.pSlave->setLineStatus(40, vision::linebits::kReady, QString());   // 20261018 ZJH 从机就绪
    p.pMaster->setStartRetryMs(400);
    QString strErr;
    REQUIRE(p.pMaster->start(&strErr));   // 20261018 ZJH 主机在跑
    REQUIRE_MESSAGE(p.pumpFor([&p] { return p.nStart.load() >= 1; }, 5000), "从机报就绪、主机没发启动");
    QElapsedTimer t;
    t.start();
    REQUIRE(p.pumpFor([&p] { return p.nStart.load() >= 2; }, 5000));   // 20261018 ZJH 从机一直报就绪：过了间隔再发
    CHECK(t.elapsed() >= 300);
    // 20261018 ZJH 从机本机接管：等主机看到之后不再发
    p.pSlave->setLineStatus(264, vision::linebits::kTakenOver, QString());
    REQUIRE(p.pumpFor([&p] { return p.slaveBits() == static_cast<int>(vision::linebits::kTakenOver); }, 5000));
    const int nAfterTake = p.nStart.load();
    p.pumpFor([] { return false; }, 900);
    CHECK(p.nStart.load() == nAfterTake);
    // 20261018 ZJH 从机出错：同样不发
    p.pSlave->setLineStatus(4, vision::linebits::kError, QStringLiteral("装不上"));
    REQUIRE(p.pumpFor([&p] { return p.slaveBits() == static_cast<int>(vision::linebits::kError); }, 5000));
    p.pumpFor([] { return false; }, 900);
    CHECK(p.nStart.load() == nAfterTake);
    CHECK(p.pMaster->slaveLines().value(QStringLiteral("从机A")).strError == QStringLiteral("装不上"));
}

TEST_CASE("Q13f-T4 link assembler: a trigger to a slave that is not running continuously fails by name, to a continuously running or unknown one it is sent") {
    CtlPair p;
    QString strErr;
    REQUIRE(p.pMaster->start(&strErr));
    quartz::link::IStationExecutor* pRemote = p.pMaster->executor(QStringLiteral("工位甲"));
    REQUIRE(pRemote != nullptr);
    REQUIRE(waitFor([pRemote] { return pRemote->isReady(); }));
    CHECK(pRemote->trigger(1, 0, &strErr));   // 20261018 ZJH 还不知道（从机没报过）：照发
    p.pSlave->setLineStatus(40, vision::linebits::kReady, QString());   // 20261018 ZJH 停着（就绪）
    REQUIRE(p.pumpFor([&p] { return p.slaveBits() == static_cast<int>(vision::linebits::kReady); }, 5000));
    CHECK_FALSE(pRemote->trigger(2, 0, &strErr));
    CHECK(strErr.contains(QStringLiteral("从机A")));
    CHECK(strErr.contains(QStringLiteral("没有在连续运行")));
    p.pSlave->setLineStatus(136, vision::linebits::kRunning, QString());   // 20261018 ZJH 在跑
    REQUIRE(p.pumpFor([&p] { return p.slaveBits() == static_cast<int>(vision::linebits::kRunning); }, 5000));
    CHECK(pRemote->trigger(3, 0, &strErr));
    // 20261019 ZJH Q13f 评审 A-M3 / B-M1：单次运行（运行位同样是 1）不发——从机单次运行时工位门关着，发过去被拒、主机却计成功
    p.pSlave->setLineStatus(72, vision::linebits::kRunning, QString());
    REQUIRE(p.pumpFor([&p] { return p.pMaster->slaveLines().value(QStringLiteral("从机A")).nCode == 72; }, 5000));
    CHECK_FALSE(pRemote->trigger(4, 0, &strErr));
    CHECK(strErr.contains(QStringLiteral("单次运行")));
    // 20261019 ZJH 接管着连续运行（状态码报不含接管的 136）：照发——从机工位门开着
    p.pSlave->setLineStatus(136, vision::linebits::kRunning | vision::linebits::kTakenOver, QString());
    REQUIRE(p.pumpFor([&p] { return p.slaveBits() == static_cast<int>(vision::linebits::kRunning | vision::linebits::kTakenOver); }, 5000));
    CHECK(pRemote->trigger(5, 0, &strErr));
}

TEST_CASE("Q13f-T4 link assembler: Stop sent to the online slaves gets there before the master stops its links; with no slave online nothing is sent") {
    CtlPair p;
    QString strErr;
    REQUIRE(p.pMaster->start(&strErr));
    quartz::link::IStationExecutor* pRemote = p.pMaster->executor(QStringLiteral("工位甲"));
    REQUIRE(pRemote != nullptr);
    REQUIRE(waitFor([pRemote] { return pRemote->isReady(); }));
    // 20261018 ZJH 不是主机：什么都不发（20261019 ZJH Q13f 评审 B-I6：挪到链路在线时核——原来调用时从机已经离线，删了角色判断照样过）
    QElapsedTimer t;
    t.start();
    CHECK(p.pSlave->sendControlToSlaves(QStringLiteral("Stop"), 300) == 0);
    CHECK(t.elapsed() < 100);   // 20261019 ZJH 当场回（删了角色判断：从机会往主机发、白等 300 ms 的应答）
    t.restart();
    CHECK(p.pMaster->sendControlToSlaves(QStringLiteral("Stop"), 300) == 1);   // 20261019 ZJH 应答了一台
    // 20261019 ZJH Q13f 评审 B-I6：返回时从机已经收下（当场核，不用 waitFor：只等队列不等应答的变异要靠 RST 抢先才红）；
    // 等到应答就回、不等满时限（不记应答、序号差一都只是多等 300 ms，原来照不出）
    CHECK(p.nStop.load() == 1);
    CHECK(t.elapsed() < 250);
    // 20261019 ZJH B 变异 #36：链路线程起着、从机掉线了——不发，也不白等
    p.pSlave->stop();
    REQUIRE(waitFor([&p] { return p.pMaster->linkStates().value(QStringLiteral("从机A")) != quartz::link::SessionState::Online; }));
    t.restart();
    CHECK(p.pMaster->sendControlToSlaves(QStringLiteral("Stop"), 300) == 0);
    CHECK(t.elapsed() < 100);
    p.pMaster->stop();
    CHECK(p.pMaster->sendControlToSlaves(QStringLiteral("Stop"), 300) == 0);   // 20261018 ZJH 链路停了：一台都不在线
}

// =====================================================================================
// 20261019 ZJH Q13f 评审修正（两份评审原文在执行台账目录 review-a.md / review-b.md，要点在取舍记录 §3）
// =====================================================================================
TEST_CASE("Q13f review link assembler: after Stop has gone out the master no longer starts a slave that reports ready, until it is started again") {
    // 20261019 ZJH A-C1 / B-C2：主机优雅停止要等装配动作做完（最长 10 s），这期间链路还在、tick 照跑——原来从机停下报就绪就又被发 Start
    CtlPair p;
    p.pMaster->setStartRetryMs(200);
    p.pSlave->setLineStatus(136, vision::linebits::kRunning, QString());   // 20261019 ZJH 从机在连续运行
    QString strErr;
    REQUIRE(p.pMaster->start(&strErr));
    REQUIRE(p.pumpFor([&p] { return p.slaveBits() == static_cast<int>(vision::linebits::kRunning); }, 5000));
    // 20261019 ZJH B 变异 #18：这一会话多发几条命令，把记着的应答序号推高（下面主机停 → 起之后，新会话 Stop 的序号比它小）
    quartz::link::IStationExecutor* pRemote = p.pMaster->executor(QStringLiteral("工位甲"));
    REQUIRE(pRemote != nullptr);
    for (int i = 0; i < 20; ++i) CHECK(pRemote->trigger(static_cast<quint64>(i + 1), 0, &strErr));   // 20261019 ZJH 从机门关着：逐条回拒，应答照回
    REQUIRE(p.pMaster->sendControlToSlaves(QStringLiteral("Stop"), 300) == 1);   // 20261019 ZJH 主机要离开运行：带从机停
    CHECK(p.nStop.load() == 1);
    p.pSlave->setLineStatus(40, vision::linebits::kReady, QString());   // 20261019 ZJH 从机停下、报就绪（主机还在等动作：链路在、tick 照跑）
    REQUIRE(p.pumpFor([&p] { return p.slaveBits() == static_cast<int>(vision::linebits::kReady); }, 5000));
    p.pumpFor([] { return false; }, 800);   // 20261019 ZJH 远超重试间隔
    CHECK(p.nStart.load() == 0);            // 20261019 ZJH 没被拉起来
    // 20261019 ZJH 主机重新起线：对账照常把就绪的从机带起来
    p.pMaster->stop();
    p.pMaster->setStartRetryMs(5000);       // 20261019 ZJH 下面紧跟着发 Stop：要落在「刚发过 Start」的窗口里
    REQUIRE(p.pMaster->start(&strErr));
    REQUIRE(p.pumpFor([&p] { return p.nStart.load() >= 1; }, 5000));
    // 20261019 ZJH B 变异 #18：主机停 → 起之后再发 Stop，返回时从机已经收下（应答与出站序号都按新会话算）——从机晚 200 ms 才回应答：
    // 旧会话记着的应答序号没清零的话它比这一帧的序号大，主机一次都不等就回，那一刻从机还在睡、没收下
    p.nControlDelayMs.store(200);
    CHECK(p.pMaster->sendControlToSlaves(QStringLiteral("Stop"), 300) == 1);
    CHECK(p.nStop.load() == 2);
}

TEST_CASE("Q13f review link assembler: Stop is not sent to a slave known to be stopped, unless a start went to it moments ago") {
    // 20261019 ZJH B-M9：停着的从机每次都会记一条「产线没在运行」；对账刚发过 Start 的（心跳还没跟上）照发
    CtlPair p;
    p.pMaster->setStartRetryMs(5000);
    p.pSlave->setLineStatus(40, vision::linebits::kReady, QString());   // 20261019 ZJH 停着（就绪）
    QString strErr;
    REQUIRE(p.pMaster->start(&strErr));
    REQUIRE(waitFor([&p] { return p.slaveBits() == static_cast<int>(vision::linebits::kReady); }));   // 20261019 ZJH 不喂节拍（不对账）：只等心跳带上来
    CHECK(p.pMaster->sendControlToSlaves(QStringLiteral("Stop"), 300) == 0);   // 20261019 ZJH 已知停着：不发
    QThread::msleep(100);
    CHECK(p.nStop.load() == 0);
    p.pMaster->stop();
    REQUIRE(p.pMaster->start(&strErr));
    REQUIRE(p.pumpFor([&p] { return p.nStart.load() >= 1; }, 5000));   // 20261019 ZJH 对账刚发过 Start
    CHECK(p.pMaster->sendControlToSlaves(QStringLiteral("Stop"), 300) == 1);
    CHECK(p.nStop.load() == 1);
}

TEST_CASE("Q13f review link assembler: a slave that does not acknowledge in time costs at most the wait limit and is not counted") {
    // 20261019 ZJH B 变异 #38：等应答有截止（从机收到控制后 700 ms 才回）；没等到的不算「送到」
    CtlPair p;
    QString strErr;
    REQUIRE(p.pMaster->start(&strErr));
    quartz::link::IStationExecutor* pRemote = p.pMaster->executor(QStringLiteral("工位甲"));
    REQUIRE(pRemote != nullptr);
    REQUIRE(waitFor([pRemote] { return pRemote->isReady(); }));
    p.nControlDelayMs.store(700);
    QElapsedTimer t;
    t.start();
    CHECK(p.pMaster->sendControlToSlaves(QStringLiteral("Stop"), 300) == 0);   // 20261019 ZJH 没等到应答：不算
    CHECK(t.elapsed() >= 290);
    CHECK(t.elapsed() < 650);                                                  // 20261019 ZJH 到时限就回，不等从机
    CHECK(waitFor([&p] { return p.nStop.load() == 1; }, 3000));               // 20261019 ZJH 从机终究收下了（链路还在）
}

TEST_CASE("Q13f review link assembler: stopping the master pushes offline and forgets the slave line state; a state that does not change is pushed once") {
    // 20261019 ZJH A-I2 / B-I3：原来主机停线后状态条一直是「从机A：已上线 · 运行中」；B 变异 #33：状态没变不推
    QMutex mutexPush;                              // 20261019 ZJH 回调写入的东西声明在夹具之前（停链路时推进来，它们后死）
    QList<quartz::link::SessionState> lstStates;   // 20261019 ZJH 推过的链路状态
    QList<bool> lstKnown;                          // 20261019 ZJH 推过的从机产线状态（知不知道）
    CtlPair p;
    p.pMaster->setLinkStateFn([&mutexPush, &lstStates](const QString&, quartz::link::SessionState st) {
        QMutexLocker l(&mutexPush);
        lstStates << st;
    });
    p.pMaster->setSlaveLineFn([&mutexPush, &lstKnown](const QString&, const LinkAssembler::SlaveLine& sl) {
        QMutexLocker l(&mutexPush);
        lstKnown << sl.bKnown;
    });
    p.pSlave->setLineStatus(136, vision::linebits::kRunning, QString());
    QString strErr;
    REQUIRE(p.pMaster->start(&strErr));
    REQUIRE(waitFor([&p] { return p.slaveBits() == static_cast<int>(vision::linebits::kRunning); }));
    int nPushed = 0;   // 20261019 ZJH 看到「在跑」时推过几次
    {
        QMutexLocker l(&mutexPush);
        nPushed = static_cast<int>(lstKnown.size());
    }
    QThread::msleep(1200);   // 20261019 ZJH 又来两拍心跳，状态没变
    {
        QMutexLocker l(&mutexPush);
        CHECK(lstKnown.size() == nPushed);   // 20261019 ZJH 没变不推
    }
    p.pMaster->stop();
    int nStates = 0;   // 20261019 ZJH 停完推过几次链路状态
    {
        QMutexLocker l(&mutexPush);
        REQUIRE_FALSE(lstStates.isEmpty());
        CHECK(lstStates.last() == quartz::link::SessionState::Offline);   // 20261019 ZJH 停了推「离线」
        REQUIRE_FALSE(lstKnown.isEmpty());
        CHECK_FALSE(lstKnown.last());                                     // 20261019 ZJH 从机产线状态清成不知道
        nStates = static_cast<int>(lstStates.size());
    }
    CHECK(p.slaveBits() == -1);
    p.pMaster->stop();   // 20261019 ZJH 已经停着再停：不再推
    QMutexLocker l(&mutexPush);
    CHECK(lstStates.size() == nStates);
}

TEST_CASE("Q13f review link assembler: after a reconnect the slave line state is unknown until the new session's first heartbeat, so no start goes out on the old state") {
    // 20261019 ZJH B 变异 #17：链路状态一变就把那条链路记的从机产线状态清成不知道——心跳调成 2 s，留出重连之后第一拍心跳之前的窗口
    CtlPair p(2000);
    p.pMaster->setStartRetryMs(100);
    p.pSlave->setLineStatus(40, vision::linebits::kReady, QString());   // 20261019 ZJH 从机停着（就绪）
    QString strErr;
    REQUIRE(p.pMaster->start(&strErr));
    REQUIRE(p.pumpFor([&p] { return p.nStart.load() >= 1; }, 8000));   // 20261019 ZJH 第一会话：就绪 → 发了 Start
    // 20261019 ZJH 从机链路断一下再起（从机重装时就是这样）：主机这头掉线、重连
    p.pSlave->stop();
    REQUIRE(waitFor([&p] { return p.pMaster->linkStates().value(QStringLiteral("从机A")) != quartz::link::SessionState::Online; }));
    REQUIRE(p.pSlave->startEndpoint(&strErr));
    REQUIRE(waitFor([&p] { return p.pMaster->linkStates().value(QStringLiteral("从机A")) == quartz::link::SessionState::Online; }, 8000));
    const int nStartAtOnline = p.nStart.load();   // 20261019 ZJH 重连上线那一刻
    CHECK(p.slaveBits() == -1);                   // 20261019 ZJH 新会话还没心跳：不知道
    p.pumpFor([] { return false; }, 300);         // 20261019 ZJH 喂几拍（远超重试间隔）
    CHECK(p.nStart.load() == nStartAtOnline);     // 20261019 ZJH 不拿上一会话的「就绪」发 Start
}

TEST_CASE("Q13f review line steps: the leave-running hook sends Stop to the running master's slaves and returns once the slave has it") {
    // 20261019 ZJH B-I5 / B 变异 #48：原来只核钩子非空——钩子体删空、发成 Start、等 0 ms 都照不出
    CtlPair p;
    QString strErr;
    REQUIRE(p.pMaster->start(&strErr));
    quartz::link::IStationExecutor* pRemote = p.pMaster->executor(QStringLiteral("工位甲"));
    REQUIRE(pRemote != nullptr);
    REQUIRE(waitFor([pRemote] { return pRemote->isReady(); }));
    LineStepDeps deps;              // 20261019 ZJH 只接主从（这个钩子只碰它）
    deps.pLink = p.pMaster.get();
    const LineSteps steps = makeLineSteps(deps);
    REQUIRE(static_cast<bool>(steps.fnLeaveRunning));
    steps.fnLeaveRunning();
    CHECK(p.nStop.load() == 1);     // 20261019 ZJH 返回时从机已经收下
    CHECK(p.nStart.load() == 0);    // 20261019 ZJH 发的是 Stop
}

TEST_CASE("Q13f review link assembler: the part base waits until the slave reports continuous running and carries the master's part number at that moment") {
    // 20261019 ZJH A-C2 / B-C1：从机链路常驻之后，主机上线时从机多半停着——原来上线那一拍就立基准，从机起来时已经晚了好几件
    REQUIRE(HalconEngine::init(nullptr));
    AlignRig rig;
    rig.linkSlave.setLineStatus(40, vision::linebits::kReady, QString());   // 20261019 ZJH 从机产线停着（build 之前设：代理第一拍心跳就带）
    rig.start();
    quartz::link::IStationExecutor* pRemote = rig.linkMaster.executor(QStringLiteral("工位甲"));
    REQUIRE(pRemote != nullptr);
    REQUIRE(waitFor([pRemote] { return pRemote->isReady(); }));
    REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.slaveLines().value(QStringLiteral("从机A")).bKnown; }));   // 20261019 ZJH 主机看到从机停着
    QString strErr;
    REQUIRE(rig.asmbMaster.commPool().writeWords(QStringLiteral("PLC1"), 10, {5}, &strErr));   // 20261019 ZJH 主机走到第 5 件
    REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.partStats().nLastPartNo == 5; }));
    for (int i = 0; i < 20; ++i) {   // 20261019 ZJH 1 s：又来两拍心跳
        rig.pump();
        QThread::msleep(50);
    }
    CHECK(rig.linkMaster.alignStats().nBasesSent == 0);   // 20261019 ZJH 从机停着：不立
    CHECK_FALSE(rig.linkSlave.slavePartNumbering().value(QStringLiteral("Sim1")));   // 20261019 ZJH 从机发号器没对齐（这个夹具的相机照样出帧：盖 0）
    rig.linkSlave.setLineStatus(136, vision::linebits::kRunning, QString());   // 20261019 ZJH 从机开始连续运行
    REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.alignStats().nBasesSent >= 1; }));
    REQUIRE(waitFor([&] { return rig.linkSlave.slavePartNumbering().value(QStringLiteral("Sim1")); }, 3000));
    REQUIRE(rig.asmbMaster.commPool().writeWords(QStringLiteral("PLC1"), 10, {6}, &strErr));
    REQUIRE_MESSAGE(waitFor([&] { rig.pump(); return rig.nVerdicts.load() >= 1; }, 10000), "立了基准之后从机的结果没能凑成全线判定");
    QMutexLocker l(&rig.mutexVerdict);
    CHECK(rig.nFirstPartKey == 6u);   // 20261019 ZJH 基准 = 从机报运行那一刻主机件号 + 1
}

TEST_CASE("Q13f review link assembler: a slave that stops has its numbering withdrawn and gets no drift alarm; when it runs again the base is set anew") {
    // 20261019 ZJH A-C2 触发 ②：从机停一下再起（本机接管 → 停 → 交还后对账带起）——原来链路不断、基准不重发，偏差 = 停着期间经过的件数
    REQUIRE(HalconEngine::init(nullptr));
    AlignRig rig;
    rig.linkSlave.setLineStatus(136, vision::linebits::kRunning, QString());   // 20261019 ZJH 从机一上来就在连续运行
    rig.start();
    REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.alignStats().nBasesSent >= 1; }));   // 20261019 ZJH 第一拍心跳：在跑 → 立基准
    REQUIRE(waitFor([&] { return rig.linkSlave.slavePartNumbering().value(QStringLiteral("Sim1")); }, 3000));
    QThread::msleep(1000);      // 20261019 ZJH 让相机按基准盖几件号（从机代理记下最后件号，下面要它被清掉）
    rig.linkSlave.stopLine();   // 20261019 ZJH 从机停线：关门、件号作废
    CHECK_FALSE(rig.linkSlave.slavePartNumbering().value(QStringLiteral("Sim1")));
    rig.asmbSlave.stopAll();    // 20261019 ZJH 相机也停：之后一帧都不出（硬触发线停着没件就是这样）——心跳里只剩代理记着的旧件号
    rig.linkSlave.setLineStatus(40, vision::linebits::kReady, QString());
    REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.slaveLines().value(QStringLiteral("从机A")).nCode == 40; }));
    QString strErr;
    REQUIRE(rig.asmbMaster.commPool().writeWords(QStringLiteral("PLC1"), 10, {30}, &strErr));   // 20261019 ZJH 主机照常往前走
    REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.partStats().nLastPartNo == 30; }));
    for (int i = 0; i < 20; ++i) {   // 20261019 ZJH 1 s：又来两拍心跳
        rig.pump();
        QThread::msleep(50);
    }
    CHECK(rig.linkMaster.alignStats().nDriftAlarms == 0);
    CHECK(rig.linkMaster.alignStats().nBasesSent == 1);
    // 20261019 ZJH 主机这时按了「复位对齐」：基准发给了停着的从机（发号器对齐了）——从机起线时要再作废一次，不然起线到重立基准之间的帧盖的是这个早了的号
    rig.linkMaster.realignParts();
    REQUIRE(waitFor([&] { return rig.linkSlave.slavePartNumbering().value(QStringLiteral("Sim1")); }, 3000));
    REQUIRE(rig.linkSlave.start(&strErr));   // 20261019 ZJH 从机再起（只起链路这一层：相机还停着）
    CHECK_FALSE(rig.linkSlave.slavePartNumbering().value(QStringLiteral("Sim1")));   // 20261019 ZJH 起线作废
    rig.linkSlave.setLineStatus(136, vision::linebits::kRunning, QString());   // 20261019 ZJH 报连续运行那一拍主机重立基准
    REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.alignStats().nBasesSent >= 3; }));
    REQUIRE(waitFor([&] { return rig.linkSlave.slavePartNumbering().value(QStringLiteral("Sim1")); }, 3000));
    for (int i = 0; i < 24; ++i) {   // 20261019 ZJH 1.2 s：又来两拍心跳（相机停着，一件新号都没有）
        rig.pump();
        QThread::msleep(50);
    }
    // 20261019 ZJH 从机停线时代理清掉了记着的最后件号：心跳不带旧号，主机不拿停线前的号（落后主机 20 多件）去比
    CHECK(rig.linkMaster.alignStats().nDriftAlarms == 0);
}

TEST_CASE("Q13f review link assembler: a slave that does not report its line state stays unknown: the base is set on the first heartbeat and triggers still go out") {
    // 20261019 ZJH B 变异 #23 / A5 / A6：无头从机不报产线状态（心跳没有 line 段）——主机当「不知道」：照旧在上线后第一拍心跳立基准、只立一次，触发照发
    REQUIRE(HalconEngine::init(nullptr));
    AlignRig rig;   // 20261019 ZJH 这个夹具的从机不调 setLineStatus
    rig.start();
    REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.alignStats().nBasesSent >= 1; }));   // 20261019 ZJH 第一拍心跳到了、立了基准
    CHECK_FALSE(rig.linkMaster.slaveLines().value(QStringLiteral("从机A")).bKnown);              // 20261019 ZJH 不知道
    quartz::link::IStationExecutor* pRemote = rig.linkMaster.executor(QStringLiteral("工位甲"));
    REQUIRE(pRemote != nullptr);
    QString strErr;
    CHECK(pRemote->trigger(1, 0, &strErr));   // 20261019 ZJH 不知道：照发
    for (int i = 0; i < 24; ++i) {            // 20261019 ZJH 1.2 s：又来两拍心跳
        rig.pump();
        QThread::msleep(50);
    }
    CHECK_FALSE(rig.linkMaster.slaveLines().value(QStringLiteral("从机A")).bKnown);
    CHECK(rig.linkMaster.alignStats().nBasesSent == 1);   // 20261019 ZJH 只在这一会话的第一拍立一次
}

TEST_CASE("Q13f review link assembler: a master that stops and starts again between two ticks still pushes the owed flow on the new session") {
    // 20261019 ZJH A-I2 附带：停链路时把「上一拍看到的状态」清回离线——原来停了马上又起（两拍 tick 之间），tick 看到的是「上线 → 上线」，
    // 认不出新会话上线那一拍，欠着的流程推送就一直欠着
    REQUIRE(HalconEngine::init(nullptr));
    AlignRig rig;
    rig.bSlaveAcceptsFlows = true;
    rig.strMasterFlow = QStringLiteral(R"({"nodes":[{"name":"模板","type":"Template","params":{"delayMs":7}}],"edges":[]})");
    rig.start();
    REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.linkStates().value(QStringLiteral("从机A")) == quartz::link::SessionState::Online; }));
    rig.pump();                          // 20261019 ZJH tick 认出上线（上一拍 = 已上线）
    rig.linkMaster.stop();               // 20261019 ZJH 主机停线
    rig.linkMaster.requestFlowPush();    // 20261019 ZJH 停着换型：欠着
    QString strErr;
    REQUIRE(rig.linkMaster.start(&strErr));   // 20261019 ZJH 起线（中间不喂节拍：tick 看不到离线那一档）
    REQUIRE(waitFor([&] { return rig.linkMaster.linkStates().value(QStringLiteral("从机A")) == quartz::link::SessionState::Online; }));
    REQUIRE_MESSAGE(waitFor([&] { rig.pump(); return rig.nFlowsApplied.load() >= 1; }, 10000), "两拍之间停了又起：欠着的流程没推");
}

TEST_CASE("Q13f review link assembler: part numbers from a slave that reports it is not running are not compared, and the comparison resumes once it runs again") {
    // 20261019 ZJH 自查（评审之外）：从机停着时它报的件号是上一轮的——原来照比，从机停着、主机在跑时几拍之后就报错位并停线。
    // 这个夹具的从机只改报的状态、不停线：相机照样按基准盖号，件号一路冲到主机前面——不跳过就报错位
    REQUIRE(HalconEngine::init(nullptr));
    AlignRig rig;
    rig.linkSlave.setLineStatus(136, vision::linebits::kRunning, QString());
    rig.start();
    REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.alignStats().nBasesSent >= 1; }));
    rig.linkSlave.setLineStatus(40, vision::linebits::kReady, QString());   // 20261019 ZJH 报停着
    REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.slaveLines().value(QStringLiteral("从机A")).nCode == 40; }));
    QString strErr;
    REQUIRE(rig.asmbMaster.commPool().writeWords(QStringLiteral("PLC1"), 10, {1}, &strErr));   // 20261019 ZJH 主机停在第 1 件
    REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.partStats().nLastPartNo == 1; }));
    for (int i = 0; i < 30; ++i) {   // 20261019 ZJH 1.5 s：三拍心跳
        rig.pump();
        QThread::msleep(50);
    }
    CHECK(rig.linkMaster.alignStats().nDriftAlarms == 0);   // 20261019 ZJH 报停着的不比
    // 20261019 ZJH 对照：报回连续运行 → 重立基准（第 2 件起），之后照比——相机冲到主机前面，报错位
    rig.linkSlave.setLineStatus(136, vision::linebits::kRunning, QString());
    REQUIRE(waitFor([&] { rig.pump(); return rig.linkMaster.alignStats().nBasesSent >= 2; }));
    CHECK(waitFor([&] { rig.pump(); return rig.linkMaster.alignStats().nDriftAlarms >= 1; }, 15000));
}
