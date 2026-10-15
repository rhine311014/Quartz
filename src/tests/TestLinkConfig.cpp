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
#include "ParamSignature.h"   // 20260914 ZJH HC11
#include "Solution.h"
#include <QJsonDocument>
#include <QSet>

using namespace quartz::link;
using namespace quartz::vision;
namespace abi = quartz::abi;   // 20260914 ZJH HC11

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

// 20260927 ZJH ④（用户 09-27「跳过状态必须纳入主从指纹」）：停用状态进指纹。两条都要钉：
// 停用 ⇒ 变（主机停用、从机启用原先查不出来）；**全启用的方案逐位不变**（否则一升级就全线判方案不一致而停线）
TEST_CASE("链路配置 ⑬: 流程指纹纳入停用状态——停用即变，全启用逐位不变") {
    const QByteArray allOn = QByteArrayLiteral(R"({
        "nodes":[{"name":"a","type":"Template","params":{"d":3}},
                 {"name":"b","type":"Caliper","params":{}}],
        "edges":[{"from":"a","to":"b"}]})");
    // 金值：按**改前**算法（规范串 = 键有序的紧凑 JSON，节点只留 name/params/type，再 CRC-32）用 Python zlib.crc32 独立算出——
    // {"edges":[{"from":"a","to":"b"}],"nodes":[{"name":"a","params":{"d":3},"type":"Template"},{"name":"b","params":{},"type":"Caliper"}]}
    // 改后代码对全启用方案若多写一个键，这里就对不上
    CHECK(flowFingerprint(allOn) == 0xe6553280u);
    // 显式写 enabled:true 与不写一样（Flow::toJson 只在停用时写键，读回缺键即真）
    const QByteArray explicitOn = QByteArrayLiteral(R"({
        "nodes":[{"name":"a","type":"Template","params":{"d":3},"enabled":true},
                 {"name":"b","type":"Caliper","params":{}}],
        "edges":[{"from":"a","to":"b"}]})");
    CHECK(flowFingerprint(explicitOn) == flowFingerprint(allOn));
    // 停用一个节点 ⇒ 变；停的是哪一个也分得开
    const QByteArray bOff = QByteArrayLiteral(R"({
        "nodes":[{"name":"a","type":"Template","params":{"d":3}},
                 {"name":"b","type":"Caliper","params":{},"enabled":false}],
        "edges":[{"from":"a","to":"b"}]})");
    const QByteArray aOff = QByteArrayLiteral(R"({
        "nodes":[{"name":"a","type":"Template","params":{"d":3},"enabled":false},
                 {"name":"b","type":"Caliper","params":{}}],
        "edges":[{"from":"a","to":"b"}]})");
    CHECK(flowFingerprint(bOff) != flowFingerprint(allOn));
    CHECK(flowFingerprint(aOff) != flowFingerprint(allOn));
    CHECK(flowFingerprint(aOff) != flowFingerprint(bOff));
}

// ======================= HC11：参数指纹 =======================

TEST_CASE("链路配置 ⑬: 参数签名只签会静默改判定的四样，按键有序，无界不等于 0") {
    // 20260914 ZJH 与算法线定的四个坑逐条钉住：按 key 排序、无界≠0、显示类字段不进、实现只此一份
    abi::ParamSpec a;
    a.strKey = QStringLiteral("zeta");   a.type = abi::ParamType::Double; a.varMin = 0.0; a.varMax = 50.0;
    a.strLabel = QStringLiteral("阈值"); a.strTip = QStringLiteral("提示"); a.strGroup = QStringLiteral("判定");
    abi::ParamSpec b;
    b.strKey = QStringLiteral("alpha");  b.type = abi::ParamType::Int;                       // 无界
    abi::ParamSpec c;
    c.strKey = QStringLiteral("mid");    c.type = abi::ParamType::Enum; c.lstEnumText = {QStringLiteral("x")};

    const auto sig = abi::paramSignatures({a, b, c});
    REQUIRE(sig.size() == 3);
    CHECK(sig.keys() == QStringList{QStringLiteral("alpha"), QStringLiteral("mid"), QStringLiteral("zeta")});   // 按键有序
    CHECK(sig.value(QStringLiteral("zeta")) == QStringLiteral("Double|0|50"));
    CHECK(sig.value(QStringLiteral("alpha")) == QStringLiteral("Int|~|~"));
    CHECK(sig.value(QStringLiteral("mid")) == QStringLiteral("Enum|~|~"));

    // ① 显示类字段变了签名不变
    abi::ParamSpec a2 = a;
    a2.strLabel = QStringLiteral("改了标签"); a2.strTip = QStringLiteral("改了提示"); a2.strGroup = QStringLiteral("别的组");
    a2.nDecimals = 5; a2.strSuffix = QStringLiteral("mm"); a2.tier = abi::ParamTier::Expert; a2.varDefault = 7.0;
    CHECK(abi::paramSignature(a2) == abi::paramSignature(a));
    // ② 声明顺序变了签名表不变
    CHECK(abi::paramSignatures({c, b, a}) == sig);
    // ③ 无界 ≠ 界为 0
    abi::ParamSpec b0 = b; b0.varMin = 0;
    CHECK(abi::paramSignature(b0) != abi::paramSignature(b));
    // ④ 上界收窄 ⇒ 变（这是那个真正静默的漂移：旧方案里填 30 的从机会被悄悄钳成 20）
    abi::ParamSpec a3 = a; a3.varMax = 20.0;
    CHECK(abi::paramSignature(a3) != abi::paramSignature(a));
    // ⑤ 类型变了 ⇒ 变
    abi::ParamSpec a4 = a; a4.type = abi::ParamType::Int;
    CHECK(abi::paramSignature(a4) != abi::paramSignature(a));
}

TEST_CASE("链路配置 ⑭: 规格比对只比交集，不一致时点名算子与键，未知不算错") {
    ToolSpecMap local, remote;
    local.insert(QStringLiteral("Caliper"), {{QStringLiteral("threshold"), QStringLiteral("Double|0|50")},
                                            {QStringLiteral("gain"), QStringLiteral("Int|1|8")}});
    local.insert(QStringLiteral("Blob"),    {{QStringLiteral("minArea"), QStringLiteral("Int|0|~")}});
    local.insert(QStringLiteral("Unused"),  {{QStringLiteral("k"), QStringLiteral("Int|0|1")}});
    remote = local;
    const QSet<QString> setUsed{QStringLiteral("Caliper"), QStringLiteral("Blob")};

    QString strWhy;
    // ① 一样 ⇒ 兼容
    CHECK(toolSpecsCompatible(local, remote, setUsed, &strWhy));
    // ② 用不到的算子从机怎么装都不管（只比交集）
    remote[QStringLiteral("Unused")][QStringLiteral("k")] = QStringLiteral("Int|0|999");
    remote.remove(QStringLiteral("Blob"));   // 先拿掉，下面 ⑤ 再放回
    remote.insert(QStringLiteral("Blob"), local.value(QStringLiteral("Blob")));
    CHECK(toolSpecsCompatible(local, remote, setUsed, &strWhy));
    // ③ 上界收窄 ⇒ 不兼容，点名算子、键、两边签名
    remote[QStringLiteral("Caliper")][QStringLiteral("threshold")] = QStringLiteral("Double|0|100");
    strWhy.clear();
    CHECK_FALSE(toolSpecsCompatible(local, remote, setUsed, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("算子 Caliper")));
    CHECK(strWhy.contains(QStringLiteral("键 threshold")));
    CHECK(strWhy.contains(QStringLiteral("Double|0|50")));
    CHECK(strWhy.contains(QStringLiteral("Double|0|100")));
    CHECK_FALSE(strWhy.contains(QStringLiteral("Blob")));   // 没问题的算子不点名
    // ④ 主机有的键从机没有（那个「没人读」的静默漂移）⇒ 点名「只有主机有」；从机多出来的键也点名
    remote[QStringLiteral("Caliper")][QStringLiteral("threshold")] = QStringLiteral("Double|0|50");
    remote[QStringLiteral("Caliper")].remove(QStringLiteral("gain"));
    remote[QStringLiteral("Caliper")].insert(QStringLiteral("extra"), QStringLiteral("Bool|~|~"));
    strWhy.clear();
    CHECK_FALSE(toolSpecsCompatible(local, remote, setUsed, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("键 gain 只有主机有")));
    CHECK(strWhy.contains(QStringLiteral("键 extra 只有从机有")));
    // ⑤ 从机根本没装 ⇒ 点名「从机没有装」
    remote = local;
    remote.remove(QStringLiteral("Blob"));
    strWhy.clear();
    CHECK_FALSE(toolSpecsCompatible(local, remote, setUsed, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("算子 Blob：从机没有装")));
    // ⑥ 主机自己没装（前提三）⇒ 不判，但列进「两端都没法校验」
    remote = local;
    QStringList lstUnverifiable;
    CHECK(toolSpecsCompatible(local, remote, {QStringLiteral("Caliper"), QStringLiteral("OnlyOnSlave")}, &strWhy, &lstUnverifiable));
    CHECK(lstUnverifiable == QStringList{QStringLiteral("OnlyOnSlave")});
    // ⑦ 从机没报（老版本）⇒ 未知不算错
    CHECK(toolSpecsCompatible(local, ToolSpecMap{}, setUsed, &strWhy));

    // toolTypesOf：流程里用到的算子类型；解不开就是空集
    const QSet<QString> got = toolTypesOf(QByteArrayLiteral(R"({"nodes":[{"name":"a","type":"Caliper"},{"name":"b","type":"Blob"},{"name":"c","type":"Caliper"}],"edges":[]})"));
    CHECK(got == QSet<QString>{QStringLiteral("Caliper"), QStringLiteral("Blob")});
    CHECK(toolTypesOf(QByteArrayLiteral("{坏的")).isEmpty());
}

// ======================= HC12：停线闸 =======================

TEST_CASE("链路配置 ⑮: 停线开关缺省开；PLC 停线输出的四种写错各自点名，往返不丢") {
    LinkConfig c;
    QString strErr;
    // ① 缺省：停线开、没配 PLC 输出
    REQUIRE(LinkConfig::fromJson(obj(R"({"role":"master"})"), &c, &strErr));
    CHECK(c.bStopLineOnError);
    CHECK_FALSE(c.holdOutput.configured());
    // ② 显式关掉；配 PLC 输出，缺省值 1 / 0
    REQUIRE(LinkConfig::fromJson(obj(R"({"role":"master","stopLineOnError":false,
        "holdOutput":{"channel":"PLC1","address":200}})"), &c, &strErr));
    CHECK_FALSE(c.bStopLineOnError);
    CHECK(c.holdOutput.configured());
    CHECK(c.holdOutput.strChannel == QStringLiteral("PLC1"));
    CHECK(c.holdOutput.nAddress == 200);
    CHECK(c.holdOutput.nHoldValue == 1);
    CHECK(c.holdOutput.nRunValue == 0);
    // ③ 往返
    LinkConfig back;
    REQUIRE(LinkConfig::fromJson(c.toJson(), &back, &strErr));
    CHECK(back.bStopLineOnError == c.bStopLineOnError);
    CHECK(back.holdOutput.strChannel == c.holdOutput.strChannel);
    CHECK(back.holdOutput.nAddress == c.holdOutput.nAddress);
    CHECK(back.holdOutput.nHoldValue == c.holdOutput.nHoldValue);
    CHECK(back.holdOutput.nRunValue == c.holdOutput.nRunValue);
    // ④ 写错各自点名
    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"role":"master","stopLineOnError":"yes"})"), &c, &strErr));
    CHECK(strErr.contains(QStringLiteral("stopLineOnError")));
    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"role":"master","holdOutput":{"address":1}})"), &c, &strErr));
    CHECK(strErr.contains(QStringLiteral("channel")));
    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"role":"master","holdOutput":{"channel":"PLC1"}})"), &c, &strErr));
    CHECK(strErr.contains(QStringLiteral("address")));
    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"role":"master","holdOutput":{"channel":"PLC1","address":-1}})"), &c, &strErr));
    CHECK(strErr.contains(QStringLiteral("不能为负")));
    // 20260914 ZJH 越界当场拒：写 65536 进 PLC 会静默截成 0，那正好是「放行」
    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"role":"master","holdOutput":{"channel":"PLC1","address":1,"holdValue":65536}})"), &c, &strErr));
    CHECK(strErr.contains(QStringLiteral("holdValue")));
    // 停与行写成同一个值，PLC 分不出
    CHECK_FALSE(LinkConfig::fromJson(obj(R"({"role":"master","holdOutput":{"channel":"PLC1","address":1,"holdValue":5,"runValue":5}})"), &c, &strErr));
    CHECK(strErr.contains(QStringLiteral("相同")));
}

// 20261015 ZJH Q13c（设计 §6）：节点上的开放标记不改变流程行为，不进主从流程指纹——否则主机开放一个结果，从机就报「方案不一致」
TEST_CASE("Q13c link: exposing a parameter or result on a node leaves the flow fingerprint unchanged") {
    const QByteArray plain = QByteArrayLiteral(R"({"nodes":[{"name":"甲","type":"Template","params":{"delayMs":3}}],"edges":[]})");
    const QByteArray exposed = QByteArrayLiteral(R"({"nodes":[{"name":"甲","type":"Template","params":{"delayMs":3},
        "expose":[{"kind":"result","ref":"width","name":"宽度","type":"DINT","slot":0}]}],"edges":[]})");
    CHECK(flowFingerprint(plain) == flowFingerprint(exposed));
}
