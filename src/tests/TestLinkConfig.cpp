// 20260914 ZJH HC7-T1：方案里的主从链路段。
//
// 八条判据里压舱的是 ① 与 ③：
//   ① **没有 `link` 段就是单机**——所有既有方案一个字不改、行为完全不变。
//      这是「单机是主从的特例」在配置这一层的落法，也是本切片不许碰坏的底线。
//   ③ **role 写错要报错而不是静默回落**。这与界面那边「认不出的图像引擎名一律回落 halcon」
//      是有意不同的两套规矩：引擎名写错最多换一种画法，而 role 写错意味着整台机的身份错了——
//      一台本该当主机的机器悄悄以单机身份起来，整条线的从机全部没人管，界面上还看不出异常。
#include <doctest/doctest.h>
#include "LinkConfig.h"
#include "Solution.h"
#include <QJsonDocument>

using namespace quartz::link;
using namespace quartz::vision;

namespace {
QJsonObject obj(const char* sz) { return QJsonDocument::fromJson(sz).object(); }
}

TEST_CASE("链路配置 ①: 没有 link 段就是单机") {
    LinkConfig c;
    QString strErr;
    REQUIRE(LinkConfig::fromJson(QJsonObject(), &c, &strErr));
    CHECK(c.role == LinkRole::Standalone);
    CHECK(c.vecSlaves.isEmpty());

    // 方案层面同样：既有方案不带 link 段，读出来也是空段
    Solution sol;
    REQUIRE(sol.fromJson(obj(R"({"version":1,"name":"甲","stations":[]})"), &strErr));
    CHECK(sol.link.isEmpty());
    // 20260914 ZJH 而且**存回去也不该凭空多一个 "link": {}**——出货方案的 diff 里
    // 多一行没有任何含义的噪声是要避免的
    CHECK_FALSE(sol.toJson().contains(QStringLiteral("link")));
}

TEST_CASE("链路配置 ②: 主机段解析，缺省值逐条来自架构文档") {
    LinkConfig c;
    QString strErr;
    REQUIRE_MESSAGE(LinkConfig::fromJson(obj(R"({
        "role": "master",
        "password": "线体A",
        "slaves": [
            {"name": "从机A", "host": "192.168.1.20"},
            {"name": "从机B", "host": "192.168.1.21", "port": 7400}
        ]
    })"), &c, &strErr), strErr.toStdString());
    CHECK(c.role == LinkRole::Master);
    CHECK(c.strPassword == QStringLiteral("线体A"));
    REQUIRE(c.vecSlaves.size() == 2);
    CHECK(c.vecSlaves[0].strName == QStringLiteral("从机A"));
    CHECK(c.vecSlaves[0].nPort == 7300);      // 架构文档 §8.4 的缺省
    CHECK(c.vecSlaves[1].nPort == 7400);      // 显式写了就听它的
    REQUIRE(c.slave(QStringLiteral("从机B")) != nullptr);
    CHECK(c.slave(QStringLiteral("从机B"))->strHost == QStringLiteral("192.168.1.21"));
    CHECK(c.slave(QStringLiteral("没这台")) == nullptr);

    // 20260914 ZJH 这七个数**不是我现编的**，逐条对得上架构文档：
    // §8.4 心跳 500 / 漏 3 次 / 退避 100 起封顶 5000 / 对时每 10 s；§8.6 汇总窗口 2 s；§8.7 缓冲 1000 条
    CHECK(c.nHeartbeatMs == 500);
    CHECK(c.nMissesToLose == 3);
    CHECK(c.nBackoffStartMs == 100);
    CHECK(c.nBackoffMaxMs == 5000);
    CHECK(c.nTimeSyncMs == 10'000);
    CHECK(c.nUplinkBufferRecords == 1000);
    CHECK(c.nAggregateWindowMs == 2000);
    CHECK(c.missing == MissingPolicy::MissingIsNg);   // 架构文档 §16-4，用户裁定
}

TEST_CASE("链路配置 ③: role 写错要报错，不静默回落") {
    LinkConfig c;
    QString strErr;
    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"role":"mater"})"), &c, &strErr));
    CHECK(strErr.contains(QStringLiteral("mater")));   // 把写错的那个词原样还给人看
    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"role":123})"), &c, &strErr));
    // 显式写 standalone 是合法的
    REQUIRE(LinkConfig::fromJson(obj(R"({"role":"standalone"})"), &c, &strErr));
    CHECK(c.role == LinkRole::Standalone);
}

TEST_CASE("链路配置 ④: 从机表的四种写错各自点名") {
    LinkConfig c;
    QString strErr;
    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"slaves":[{"host":"1.2.3.4"}]})"), &c, &strErr));
    CHECK(strErr.contains(QStringLiteral("name")));

    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"slaves":[{"name":"甲"}]})"), &c, &strErr));
    CHECK(strErr.contains(QStringLiteral("甲")));      // 点名是哪一台缺 host

    // 20260914 ZJH 重名要拦：`executor:"slave:甲"` 会指到哪一台完全取决于遍历顺序，
    // 那正是「同样的方案在两台机上表现不同」这类幽灵故障的来源
    CHECK_FALSE(LinkConfig::fromJson(
        obj(R"({"slaves":[{"name":"甲","host":"1.1.1.1"},{"name":"甲","host":"2.2.2.2"}]})"), &c, &strErr));
    CHECK(strErr.contains(QStringLiteral("重复")));

    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"slaves":[{"name":"甲","host":"1.1.1.1","port":70000}]})"), &c, &strErr));
    CHECK(strErr.contains(QStringLiteral("甲")));
    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"slaves":"不是数组"})"), &c, &strErr));
}

TEST_CASE("链路配置 ⑤: 数值项非正或类型不对要报错") {
    // 20260914 ZJH 「心跳周期 0」放过去的话链路会在 poll 里空转，而故障要到现场才显形
    LinkConfig c;
    QString strErr;
    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"heartbeatMs":0})"), &c, &strErr));
    CHECK(strErr.contains(QStringLiteral("heartbeatMs")));
    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"uplinkBufferRecords":-1})"), &c, &strErr));
    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"timeSyncMs":"十秒"})"), &c, &strErr));
    // 退避封顶小于起点：第一次重试就往回缩，是配置写反了
    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"backoffStartMs":5000,"backoffMaxMs":100})"), &c, &strErr));
    CHECK(strErr.contains(QStringLiteral("backoff")));
}

TEST_CASE("链路配置 ⑥: 执行器名到从机名的映射") {
    CHECK(isLocalExecutor(QStringLiteral("local")));
    CHECK(isLocalExecutor(QString()));                 // 手写方案可能整个省掉这个键
    CHECK_FALSE(isLocalExecutor(QStringLiteral("slave:甲")));
    CHECK(slaveNameOf(QStringLiteral("slave:从机A")) == QStringLiteral("从机A"));
    CHECK(slaveNameOf(QStringLiteral("slave: 从机A ")) == QStringLiteral("从机A"));   // 两端空白不算名字的一部分
    CHECK(slaveNameOf(QStringLiteral("local")).isEmpty());
    // 20260914 ZJH 冒号后面什么都没有 ⇒ 空名字，由调用方按「非法执行器」处理；
    // 拿空名字去查从机表会报出「本机没有从机 ""」，那句话没人看得懂
    CHECK(slaveNameOf(QStringLiteral("slave:")).isEmpty());
}

TEST_CASE("链路配置 ⑦: 往返不丢，且多出来的字段被忽略") {
    LinkConfig c;
    QString strErr;
    REQUIRE(LinkConfig::fromJson(obj(R"({
        "role": "slave", "listenPort": 7301, "password": "p",
        "heartbeatMs": 250, "timeSyncMs": 5000, "missingIsNg": false,
        "将来才有的键": {"a": 1}
    })"), &c, &strErr));
    CHECK(c.role == LinkRole::Slave);
    CHECK(c.nListenPort == 7301);
    CHECK(c.nHeartbeatMs == 250);
    CHECK(c.missing == MissingPolicy::MissingIsIgnored);

    LinkConfig back;
    REQUIRE(LinkConfig::fromJson(c.toJson(), &back, &strErr));
    CHECK(back.role == c.role);
    CHECK(back.nListenPort == c.nListenPort);
    CHECK(back.nHeartbeatMs == c.nHeartbeatMs);
    CHECK(back.nTimeSyncMs == c.nTimeSyncMs);
    CHECK(back.missing == c.missing);
    CHECK(back.strPassword == c.strPassword);
}

TEST_CASE("链路配置 ⑧: 方案带 link 段时原样存取") {
    Solution sol;
    QString strErr;
    REQUIRE(sol.fromJson(obj(R"({
        "version": 1, "name": "甲", "stations": [],
        "link": {"role":"master","slaves":[{"name":"从机A","host":"10.0.0.2"}]}
    })"), &strErr));
    REQUIRE_FALSE(sol.link.isEmpty());
    LinkConfig c;
    REQUIRE_MESSAGE(LinkConfig::fromJson(sol.link, &c, &strErr), strErr.toStdString());
    CHECK(c.role == LinkRole::Master);
    REQUIRE(c.vecSlaves.size() == 1);
    CHECK(c.vecSlaves[0].strHost == QStringLiteral("10.0.0.2"));
    // 存回去不丢
    CHECK(sol.toJson().value(QStringLiteral("link")).toObject() == sol.link);
}

// 20260914 ZJH HC8-T2 追加：件号源配置段。

TEST_CASE("链路配置 ⑨: 件号源缺省不启用；plc 段解析") {
    // 20260914 ZJH 缺省不启用 = 现有的一切行为不变。件号源是主机侧新增的一条驱动路径，
    // 没配它的方案不该凭空多出一条 20 ms 的 PLC 轮询
    LinkConfig c;
    QString strErr;
    REQUIRE(LinkConfig::fromJson(obj(R"({"role":"master"})"), &c, &strErr));
    CHECK(c.partSource.kind == PartSourceKind::None);

    REQUIRE_MESSAGE(LinkConfig::fromJson(obj(R"({
        "role":"master",
        "partSource":{"type":"plc","channel":"PLC1","address":100,"words":2,
                      "highWordFirst":false,"pollMs":50,"idleValue":65535}
    })"), &c, &strErr), strErr.toStdString());
    CHECK(c.partSource.kind == PartSourceKind::Plc);
    CHECK(c.partSource.strChannel == QStringLiteral("PLC1"));
    CHECK(c.partSource.nAddress == 100);
    CHECK(c.partSource.nWords == 2);
    CHECK_FALSE(c.partSource.bHighWordFirst);
    CHECK(c.partSource.nPollMs == 50);
    CHECK(c.partSource.nIdleValue == 65535u);

    // 只写必填项时，其余用架构文档的缺省
    REQUIRE(LinkConfig::fromJson(obj(R"({
        "role":"master","partSource":{"type":"plc","channel":"PLC1","address":7}
    })"), &c, &strErr));
    CHECK(c.partSource.nWords == 1);
    CHECK(c.partSource.bHighWordFirst);
    CHECK(c.partSource.nPollMs == 20);      // 架构文档 §7
    CHECK(c.partSource.nIdleValue == 0u);
}

TEST_CASE("链路配置 ⑩: 件号源写错要报错并点名，counter 明确说没实现") {
    LinkConfig c;
    QString strErr;
    // 20260914 ZJH counter 认得出名字但明确拒绝：主机自己数的件号断电重启后与 PLC 对不上，
    // 硬触发时还会与从机的触发计数漂移。报出来好过悄悄回落成另一种行为——
    // 那会让方案写的与实际跑的不是一回事
    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"partSource":{"type":"counter"}})"), &c, &strErr));
    CHECK(strErr.contains(QStringLiteral("counter")));
    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"partSource":{"type":"寄存器"}})"), &c, &strErr));
    CHECK(strErr.contains(QStringLiteral("寄存器")));

    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"partSource":{"type":"plc","address":1}})"), &c, &strErr));
    CHECK(strErr.contains(QStringLiteral("channel")));
    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"partSource":{"type":"plc","channel":"P"}})"), &c, &strErr));
    CHECK(strErr.contains(QStringLiteral("address")));
    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"partSource":{"type":"plc","channel":"P","address":-1}})"), &c, &strErr));

    // 20260914 ZJH words 只认 1 与 2。夹一夹的话，一个配错的方案会读出一个看着合理的数
    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"partSource":{"type":"plc","channel":"P","address":1,"words":4}})"), &c, &strErr));
    CHECK(strErr.contains(QStringLiteral("words")));
    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"partSource":{"type":"plc","channel":"P","address":1,"pollMs":0}})"), &c, &strErr));
    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"partSource":"不是对象"})"), &c, &strErr));

    // 往返不丢
    REQUIRE(LinkConfig::fromJson(obj(R"({
        "role":"master","partSource":{"type":"plc","channel":"PLC1","address":100,"words":2}
    })"), &c, &strErr));
    LinkConfig back;
    REQUIRE_MESSAGE(LinkConfig::fromJson(c.toJson(), &back, &strErr), strErr.toStdString());
    CHECK(back.partSource.kind == PartSourceKind::Plc);
    CHECK(back.partSource.strChannel == c.partSource.strChannel);
    CHECK(back.partSource.nAddress == c.partSource.nAddress);
    CHECK(back.partSource.nWords == c.partSource.nWords);
}

// 20260914 ZJH HC10 追加：从机不许跑 PLC 类算子（架构文档 §8.2，用户 2026-09-14 裁定「拦」）。

TEST_CASE("链路配置 ⑪: 只许主机用的算子，推方案时要拦并点名") {
    // 20260914 ZJH §8.2 的理由不是洁癖：一条线上有两个地方能写 PLC，写进去的顺序就不再由
    // 任何人控制，而 PLC 那边看到的是两个互相矛盾的信号。
    // 「指望没人这么配」在产线上从来不成立，所以真的拦
    CHECK(isMasterOnlyTool(QStringLiteral("PlcRead")));
    CHECK(isMasterOnlyTool(QStringLiteral("PlcWrite")));
    CHECK(isMasterOnlyTool(QStringLiteral("SendResult")));
    CHECK_FALSE(isMasterOnlyTool(QStringLiteral("Caliper")));
    // 20260914 ZJH 写死一张表而不是按「名字里带 Plc」猜：猜法会在将来某个叫
    // PlcSimulator 的算子上误伤，而误伤的表现是「方案推不动」，没人会想到是名字匹配干的
    CHECK_FALSE(isMasterOnlyTool(QStringLiteral("PlcSimulator")));

    QString strErr;
    const QByteArray ok = QByteArrayLiteral(
        R"({"nodes":[{"name":"模板","type":"Template"},{"name":"卡尺","type":"Caliper"}],"edges":[]})");
    CHECK(flowAllowedOnSlave(QStringLiteral("工位甲"), ok, &strErr));

    const QByteArray bad = QByteArrayLiteral(
        R"({"nodes":[{"name":"模板","type":"Template"},{"name":"写PLC","type":"PlcWrite"}],"edges":[]})");
    CHECK_FALSE(flowAllowedOnSlave(QStringLiteral("工位甲"), bad, &strErr));
    // 20260914 ZJH 报文里工位、节点、算子类型三样都要有——现场拿着这句话能直接去方案里
    // 找到那一行。少一样就得再翻一次
    CHECK(strErr.contains(QStringLiteral("工位甲")));
    CHECK(strErr.contains(QStringLiteral("写PLC")));
    CHECK(strErr.contains(QStringLiteral("PlcWrite")));

    // 解不开的 JSON 也算不通过：与其放一段看不懂的东西过去，不如当场说清
    CHECK_FALSE(flowAllowedOnSlave(QStringLiteral("工位甲"), QByteArrayLiteral("{不是 JSON"), &strErr));
    CHECK(strErr.contains(QStringLiteral("工位甲")));
}

// 20260914 ZJH HC11 追加：流程指纹（架构文档 §8.7「方案版本戳保证重连后不用旧方案」）。

TEST_CASE("链路配置 ⑫: 流程指纹——同一个流程怎么排版都一样，改了行为就变") {
    // 20260914 ZJH 指纹的用途是「两台机各自算、拿来比」，所以**假不一致**和**漏掉真改动**
    // 一样有害：假不一致多了，现场就开始绕过这道闸
    const QByteArray a = QByteArrayLiteral(R"({
        "nodes":[{"name":"甲","type":"Template","params":{"delayMs":3}},
                 {"name":"乙","type":"Caliper","params":{"阈值":12.5}}],
        "edges":[{"from":"甲","to":"乙"}]})");

    // ① 空白与键序不算改动
    const QByteArray sameDifferentLayout = QByteArrayLiteral(
        R"({"edges":[{"to":"乙","from":"甲"}],"nodes":[{"params":{"delayMs":3},"type":"Template","name":"甲"},{"type":"Caliper","name":"乙","params":{"阈值":12.5}}]})");
    CHECK(flowFingerprint(a) == flowFingerprint(sameDifferentLayout));

    // ② 节点**书写顺序**不算改动——`Flow::topoOrder` 注释明写「顺序与节点在 JSON 里的
    //    书写顺序无关，稳定可复现」，所以排序能消掉一类假不一致
    const QByteArray sameNodesSwapped = QByteArrayLiteral(R"({
        "nodes":[{"name":"乙","type":"Caliper","params":{"阈值":12.5}},
                 {"name":"甲","type":"Template","params":{"delayMs":3}}],
        "edges":[{"from":"甲","to":"乙"}]})");
    CHECK(flowFingerprint(a) == flowFingerprint(sameNodesSwapped));

    // ③ **画布坐标不算改动**：挪一下节点位置是纯装饰，算进去的话两台机只要有人拖过一次
    //    节点就报「方案不一致」
    const QByteArray samePosMoved = QByteArrayLiteral(R"({
        "nodes":[{"name":"甲","type":"Template","params":{"delayMs":3},"pos":{"x":10,"y":20}},
                 {"name":"乙","type":"Caliper","params":{"阈值":12.5},"pos":{"x":999,"y":888}}],
        "edges":[{"from":"甲","to":"乙"}]})");
    CHECK(flowFingerprint(a) == flowFingerprint(samePosMoved));

    // ④ 改参数值 ⇒ 变
    const QByteArray diffParam = QByteArrayLiteral(R"({
        "nodes":[{"name":"甲","type":"Template","params":{"delayMs":4}},
                 {"name":"乙","type":"Caliper","params":{"阈值":12.5}}],
        "edges":[{"from":"甲","to":"乙"}]})");
    CHECK(flowFingerprint(a) != flowFingerprint(diffParam));

    // ⑤ 改算子类型 / 改节点名 / 加减节点 ⇒ 变
    const QByteArray diffType = QByteArrayLiteral(R"({
        "nodes":[{"name":"甲","type":"Blob","params":{"delayMs":3}},
                 {"name":"乙","type":"Caliper","params":{"阈值":12.5}}],
        "edges":[{"from":"甲","to":"乙"}]})");
    CHECK(flowFingerprint(a) != flowFingerprint(diffType));
    const QByteArray oneNodeLess = QByteArrayLiteral(R"({
        "nodes":[{"name":"甲","type":"Template","params":{"delayMs":3}}],"edges":[]})");
    CHECK(flowFingerprint(a) != flowFingerprint(oneNodeLess));

    // ⑥ **改连线 ⇒ 变**，而且边的**顺序**也算——`Flow::predecessors` 返回的前驱是
    //    「按 edges 里出现的顺序」，边序有语义，排序会把真的改动藏起来
    const QByteArray threeNodes = QByteArrayLiteral(R"({
        "nodes":[{"name":"甲","type":"Template","params":{}},
                 {"name":"乙","type":"Template","params":{}},
                 {"name":"丙","type":"Caliper","params":{}}],
        "edges":[{"from":"甲","to":"丙"},{"from":"乙","to":"丙"}]})");
    const QByteArray edgesSwapped = QByteArrayLiteral(R"({
        "nodes":[{"name":"甲","type":"Template","params":{}},
                 {"name":"乙","type":"Template","params":{}},
                 {"name":"丙","type":"Caliper","params":{}}],
        "edges":[{"from":"乙","to":"丙"},{"from":"甲","to":"丙"}]})");
    CHECK(flowFingerprint(threeNodes) != flowFingerprint(edgesSwapped));

    // ⑦ 算不出来返回 0（= 未知）。比对方看到 0 一律不判不一致——
    //    拿一个算错的指纹去报警，比不报警更糟
    CHECK(flowFingerprint(QByteArrayLiteral("{不是 JSON")) == 0u);
    CHECK(flowFingerprint(QByteArray()) == 0u);
    CHECK(flowFingerprint(QByteArrayLiteral("[1,2,3]")) == 0u);   // 顶层不是对象
    // 空流程算得出来，而且不是 0——「空流程」与「算不出」必须分得开
    CHECK(flowFingerprint(QByteArrayLiteral(R"({"nodes":[],"edges":[]})")) != 0u);
}
