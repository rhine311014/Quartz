// 20260913 ZJH M4-P4 Task14：装配层注入。三条判据——
// ① **没有 comm 段的方案照旧装配成功**（这条最要紧：default.json 与 grid_demo.json 都属这类，
//    它们的无头闸门一个字节都不能因为通信层的到来而变）；
// ② 有 comm 段时通道真的建起来了、工位真的拿到了 pComm；
// ③ 坏 comm 段在**装配期**就失败并给出具体原因，不留到运行时。
#include <doctest/doctest.h>
#include "CommPool.h"
#include "FakePlc.h"   // 20260927 ZJH ③-P0：主站通道起停再起要一个真对端
#include "Solution.h"
#include "SolutionAssembler.h"
#include "ToolRegistry.h"
#include <QJsonDocument>

using namespace quartz::vision;
using namespace quartz::app;

namespace {

QJsonObject obj(const char* szJson) {
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(QByteArray(szJson), &err);
    REQUIRE_MESSAGE(err.error == QJsonParseError::NoError, err.errorString().toStdString());
    return doc.object();
}

// 20260913 ZJH 从站配 port 0 让 OS 挑端口：用例并行跑时不会撞占用
QJsonObject commSlaveSection() {
    return obj(R"({"channels":[
        {"name":"s1","kind":"slave","transport":{"type":"tcpServer","port":0},
         "protocol":{"type":"modbusTcp"},"registerSize":64}]})");
}

}   // namespace

TEST_CASE("装配注入：没有 comm 段的方案照旧装配成功") {
    ToolRegistry registry;
    Solution sol = Solution::makeDefault();
    CHECK(sol.comm.isEmpty());          // 缺省方案本来就没有 comm 段

    SolutionAssembler assembler(registry);
    QString strErr;
    SimCameraConfig camTemplate;
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), strErr.toStdString());
    // 20260913 ZJH 池是空的，但**存在**——算子拿到的 pComm 不是 nullptr 而是一个空池，
    // 于是「通道 X 不存在」这条错能给出「本方案的 comm 段没有定义任何通道」这种能自救的文案
    CHECK(assembler.commPool().channelNames().isEmpty());
    CHECK(assembler.commPool().isEmpty());
}

TEST_CASE("装配注入：有 comm 段时通道建起来了") {
    ToolRegistry registry;
    Solution sol = Solution::makeDefault();
    sol.comm = commSlaveSection();

    SolutionAssembler assembler(registry);
    QString strErr;
    SimCameraConfig camTemplate;
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), strErr.toStdString());
    CHECK(assembler.commPool().channelNames() == QStringList{QStringLiteral("s1")});
    REQUIRE(assembler.commPool().channel(QStringLiteral("s1")) != nullptr);
}

TEST_CASE("装配注入：坏 comm 段在装配期就失败并给出原因") {
    ToolRegistry registry;
    Solution sol = Solution::makeDefault();
    SolutionAssembler assembler(registry);
    QString strErr;
    SimCameraConfig camTemplate;

    SUBCASE("缺 name") {
        sol.comm = obj(R"({"channels":[{"kind":"master"}]})");
        CHECK_FALSE(assembler.build(sol, camTemplate, &strErr));
        CHECK(strErr.contains(QString::fromUtf8("comm 段")));
    }
    SUBCASE("协议名不认识") {
        sol.comm = obj(R"({"channels":[{"name":"a","kind":"master",
            "transport":{"type":"tcpClient","host":"127.0.0.1","port":502},
            "protocol":{"type":"nope"}}]})");
        CHECK_FALSE(assembler.build(sol, camTemplate, &strErr));
        CHECK(strErr.contains(QStringLiteral("nope")));
    }
    SUBCASE("从站配了客户端传输") {
        sol.comm = obj(R"({"channels":[{"name":"a","kind":"slave",
            "transport":{"type":"tcpClient","host":"127.0.0.1","port":502},
            "protocol":{"type":"modbusTcp"}}]})");
        CHECK_FALSE(assembler.build(sol, camTemplate, &strErr));
        CHECK(strErr.contains(QString::fromUtf8("从站")));
    }
}

TEST_CASE("装配注入：build 失败时不留下还在监听的通道") {
    // 20260913 ZJH 第一次 build 成功、起了一条从站；第二次 build 用坏配置失败。
    // 失败回滚必须把上一次的通道停掉——不停的话它还占着端口、还连着 PLC，
    // 而装配器已经回到「从未 build 过」的状态，那条通道从此无人管理
    ToolRegistry registry;
    SolutionAssembler assembler(registry);
    QString strErr;
    SimCameraConfig camTemplate;

    Solution good = Solution::makeDefault();
    good.comm = commSlaveSection();
    REQUIRE(assembler.build(good, camTemplate, &strErr));
    REQUIRE(assembler.commPool().channelNames().size() == 1);

    Solution bad = Solution::makeDefault();
    bad.comm = obj(R"({"channels":[{"name":"x","kind":"master","protocol":{"type":"nope"}}]})");
    CHECK_FALSE(assembler.build(bad, camTemplate, &strErr));
    CHECK(assembler.commPool().channelNames().isEmpty());
}

TEST_CASE("装配注入：起停一轮，通道随之起停") {
    ToolRegistry registry;
    // 20260913 ZJH 用**零工位**方案而不是 makeDefault()：本测试进程不加载算子插件，
    // 缺省方案里的模板节点会让 startAll 报「类型 Template 未登记」。
    // 本例要照的是通道的起停，不是工位能不能跑——零工位恰好把变量隔离干净
    Solution sol = Solution::makeEmpty(QStringLiteral("comm-only"));
    sol.comm = commSlaveSection();

    SolutionAssembler assembler(registry);
    QString strErr;
    SimCameraConfig camTemplate;
    REQUIRE(assembler.build(sol, camTemplate, &strErr));
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    CHECK(assembler.started());

    // 20260913 ZJH 通道起来之后能读写映像
    REQUIRE(assembler.commPool().writeWords(QStringLiteral("s1"), 3, {77}, &strErr));
    QVector<quint16> out;
    REQUIRE(assembler.commPool().readWords(QStringLiteral("s1"), 3, 1, &out, &strErr));
    REQUIRE(out.size() == 1);
    CHECK(out[0] == 77);

    assembler.stopAll();
    CHECK_FALSE(assembler.started());
    // 20260913 ZJH 停机后通道对象还在（build 建的），只是不再监听；下一次 startAll 能重新起来
    REQUIRE(assembler.startAll(&strErr));
    assembler.stopAll();
}

TEST_CASE("装配注入：主站通道停线之后能再启动（运行画面「停止」再「启动」）") {
    // 20260927 ZJH ③-P0：原先主站通道的传输与协议在第一次 start 时交给工作线程、stop 时随线程销毁，
    // 第二次 start 报「已停止过，不能重复启动」，通道池整体回滚——含主站的方案点「停止」再点「启动」必然失败。
    // 上面那条「起停一轮」只用了从站，照不到。这里用假 PLC 当对端，停前、停后各写一次，两次都要落地
    quartz::test::FakePlc plc(quartz::test::FakePlc::Dialect::ModbusTcp);
    QString strErr;
    REQUIRE_MESSAGE(plc.listen(&strErr), strErr.toStdString());   // 端口由系统挑
    ToolRegistry registry;
    Solution sol = Solution::makeEmpty(QStringLiteral("comm-master"));   // 零工位：只照通道的起停
    sol.comm = obj(QStringLiteral(R"({"channels":[
        {"name":"m1","kind":"master","transport":{"type":"tcpClient","host":"127.0.0.1","port":%1},
         "protocol":{"type":"modbusTcp"}}]})").arg(plc.port()).toUtf8().constData());

    SolutionAssembler assembler(registry);
    SimCameraConfig camTemplate;
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());   // 第一次起
    REQUIRE_MESSAGE(assembler.commPool().writeWords(QStringLiteral("m1"), 10, {11}, &strErr), strErr.toStdString());
    assembler.stopAll();
    // 第二次起：修之前这里返回 false，文案「通道 m1 已停止过，不能重复启动」
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.commPool().writeWords(QStringLiteral("m1"), 11, {22}, &strErr), strErr.toStdString());
    CHECK(plc.peek(10, 2) == QVector<quint16>{11, 22});   // 两次写都真落到了假 PLC 的寄存器上
    assembler.stopAll();
    plc.stop();
}

TEST_CASE("③ 装配：启动前钩子——每一次真的启动都先调（排在通道起之前）；已在运行时 startAll 不调") {
    // 20260927 ZJH ③ P2：组合根在这里挂「试跑真发复位」。开机、运行画面启动、换型启动、应用到运行、标定重装都经 startAll，
    // 挂这一处一次盖住（评审指出逐个启动回调去挂会漏掉应用到运行与标定重装）
    ToolRegistry registry;
    Solution sol = Solution::makeEmpty(QStringLiteral("hook"));   // 零工位：只照钩子的调用时机
    sol.comm = commSlaveSection();
    SolutionAssembler assembler(registry);
    QString strErr;
    SimCameraConfig camTemplate;
    REQUIRE(assembler.build(sol, camTemplate, &strErr));
    int nCalls = 0;                  // 钩子被调了几次
    bool bPoolUpWhenCalled = true;   // 钩子被调的那一刻通道是不是已经起来了（应当还没有）
    assembler.setBeforeStartHook([&] {
        ++nCalls;
        // 从站通道此刻在不在监听（没启动的从站照样能写映像，所以不能拿写成功当「起来了」）
        const auto* pSlave = dynamic_cast<const quartz::comm::SlaveChannel*>(assembler.commPool().channel(QStringLiteral("s1")));
        bPoolUpWhenCalled = pSlave && pSlave->isRunning();
    });
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    CHECK(nCalls == 1);
    CHECK_FALSE(bPoolUpWhenCalled);   // 排在起之前
    REQUIRE(assembler.startAll(&strErr));   // 已在运行：直接返回
    CHECK(nCalls == 1);
    assembler.stopAll();
    REQUIRE(assembler.startAll(&strErr));   // 停了再起：又是一次真启动
    CHECK(nCalls == 2);
    assembler.stopAll();
}

TEST_CASE("装配注入：Comm 触发的拒绝文案说准了缺什么") {
    // 20260913 ZJH 通信层本身已经就绪，缺的是「报文转软触发」那一跳（M4-T4）。
    // 原文案「要 S3 的通信层」现在会误导人以为通信没做
    ToolRegistry registry;
    Solution sol = Solution::makeDefault();
    REQUIRE(sol.stations.size() >= 1);
    sol.stations[0].trigger = TriggerMode::Comm;

    SolutionAssembler assembler(registry);
    QString strErr;
    SimCameraConfig camTemplate;
    CHECK_FALSE(assembler.build(sol, camTemplate, &strErr));
    CHECK(strErr.contains(QString::fromUtf8("通信触发器")));
    CHECK_FALSE(strErr.contains(QStringLiteral("S3")));
}
