// 20260913 ZJH M4-P5 Task15/16/17：三个通信算子。
//
// 算子经**插件宿主真加载 DLL** 再从注册表建实例，与既有算子用例（TestJudge 等）同款——
// 直接链源文件会绕过「算子只认 abi、不链 quartz_comm」这条分层约束，而那条约束正是要守的。
//
// 被测对象接的是一条**从站通道**：从站的映像同步可查，比接主站少一层网络时序，判据更硬。
//
// 最要紧的三条：
//   ① 32 位字序两档结果必须**不同**（弄反在真机上是天文数字级的错值，只跑一档照不出来）；
//   ② f32 是**位模式重解释**而不是整数转浮点；
//   ③ PLC 写失败时**一个字都不许落**（写了一半会让 PLC 拿到新旧混合的一组数，比整条失败危险）。
#include <doctest/doctest.h>
#include "CommConfig.h"
#include "CommPool.h"
#include "ITool.h"
#include "ParamSet.h"
#include "PlcRows.h"   // 20261101 ZJH P2-3：输出分配表的行模型、读写与地址跨度（界面表格编辑写出 rows 用的那一份）
#include "PluginHost.h"
#include "ResultTable.h"
#include "RunContext.h"
#include "ToolContext.h"
#include "ToolRegistry.h"
#include "ToolStatus.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <atomic>

using namespace quartz::comm;
using namespace quartz::vision;
namespace abi = quartz::abi;

namespace {

// 20260913 ZJH 插件只加载一次：PluginHost 每次 loadAll 都会 LoadLibrary 一遍，
// 每条用例各加载一次会让二十来次加载堆在一个进程里
ToolRegistry& sharedRegistry() {
    static ToolRegistry registry;
    static bool bLoaded = [] {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
        return true;
    }();
    Q_UNUSED(bLoaded);
    return registry;
}

std::unique_ptr<abi::ITool> makeTool(const QString& strType) {
    auto p = sharedRegistry().create(strType);
    REQUIRE_MESSAGE(p != nullptr, strType.toStdString());
    return p;
}

CommConfig slaveCfg(int nRegs = 256) {
    CommConfig cfg;
    ChannelConfig c;
    c.strName       = QStringLiteral("s1");
    c.bSlave        = true;
    c.strTransport  = QStringLiteral("tcpServer");
    c.nPort         = 0;
    c.strProtocol   = QStringLiteral("modbusTcp");
    c.nRegisterSize = nRegs;
    cfg.channels.append(c);
    return cfg;
}

// 20260913 ZJH 只有通信与结果表的最小上下文。帧为空是合法的——通信节点不看图，
// 这也顺带钉住了「工位没有相机也能跑通信节点」这条
struct Harness {
    CommPool         pool;
    abi::ResultTable table;
    std::atomic_bool bStop{false};
    abi::RunContext  rc;

    explicit Harness(int nRegs = 256) {
        QString strErr;
        REQUIRE(pool.build(slaveCfg(nRegs), &strErr));
        REQUIRE(pool.startAll(&strErr));
        rc.pTable = &table;
        rc.pStop = &bStop;
        rc.pComm = &pool;
        rc.strStation = QStringLiteral("工位1");
        rc.nRunSeq = 7;
    }
    ~Harness() { pool.stopAll(); }
};

void setParams(abi::ITool& tool, const QVariantMap& kv) {
    abi::ParamSet ps;
    for (auto it = kv.begin(); it != kv.end(); ++it) ps.set(it.key(), it.value());
    QString strErr;
    REQUIRE_MESSAGE(tool.applyParams(ps, &strErr), strErr.toStdString());
}

double firstOf(const abi::ResultTable& t, const QString& strKey) {
    const QVariantList vals = t.scalar(strKey);
    REQUIRE_FALSE(vals.isEmpty());
    return vals.first().toDouble();
}

}   // namespace

// ===================== PLC 读 =====================

TEST_CASE("PLC 读：u16 直读并按 scale 折算") {
    Harness h;
    QString strErr;
    REQUIRE(h.pool.writeWords(QStringLiteral("s1"), 10, {1234}, &strErr));

    auto pTool = makeTool(QStringLiteral("PlcRead"));
    CHECK(pTool->category() == QStringLiteral("通信"));
    setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                       {QStringLiteral("address"), 10},
                       {QStringLiteral("count"),   1},
                       {QStringLiteral("format"),  QStringLiteral("u16")},
                       {QStringLiteral("scale"),   100.0}});
    abi::ToolContext ctx(h.rc);
    ctx.strNode = QStringLiteral("读1");
    REQUIRE_MESSAGE(pTool->run(ctx) == abi::ToolStatus::Ok, ctx.strError.toStdString());
    CHECK(firstOf(h.table, QStringLiteral("读1.values")) == doctest::Approx(12.34));
}

TEST_CASE("PLC 读：s16 负数") {
    Harness h;
    QString strErr;
    REQUIRE(h.pool.writeWords(QStringLiteral("s1"), 0, {0xFFFF}, &strErr));
    auto pTool = makeTool(QStringLiteral("PlcRead"));
    setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                       {QStringLiteral("format"),  QStringLiteral("s16")}});
    abi::ToolContext ctx(h.rc);
    ctx.strNode = QStringLiteral("读1");
    REQUIRE(pTool->run(ctx) == abi::ToolStatus::Ok);
    CHECK(firstOf(h.table, QStringLiteral("读1.values")) == doctest::Approx(-1.0));
}

TEST_CASE("PLC 读：s32 两档字序结果必须不同") {
    Harness h;
    QString strErr;
    // 20260913 ZJH 0x0001 0x0002：highFirst 读作 0x00010002 = 65538，
    // lowFirst 读作 0x00020001 = 131073。只跑一档的用例照不出字序错
    REQUIRE(h.pool.writeWords(QStringLiteral("s1"), 20, {0x0001, 0x0002}, &strErr));

    auto pHi = makeTool(QStringLiteral("PlcRead"));
    setParams(*pHi, {{QStringLiteral("channel"),   QStringLiteral("s1")},
                     {QStringLiteral("address"),   20},
                     {QStringLiteral("format"),    QStringLiteral("s32")},
                     {QStringLiteral("wordOrder"), QStringLiteral("highFirst")}});
    abi::ToolContext c1(h.rc);
    c1.strNode = QStringLiteral("hi");
    REQUIRE_MESSAGE(pHi->run(c1) == abi::ToolStatus::Ok, c1.strError.toStdString());
    CHECK(firstOf(h.table, QStringLiteral("hi.values")) == doctest::Approx(65538.0));

    auto pLo = makeTool(QStringLiteral("PlcRead"));
    setParams(*pLo, {{QStringLiteral("channel"),   QStringLiteral("s1")},
                     {QStringLiteral("address"),   20},
                     {QStringLiteral("format"),    QStringLiteral("s32")},
                     {QStringLiteral("wordOrder"), QStringLiteral("lowFirst")}});
    abi::ToolContext c2(h.rc);
    c2.strNode = QStringLiteral("lo");
    REQUIRE(pLo->run(c2) == abi::ToolStatus::Ok);
    CHECK(firstOf(h.table, QStringLiteral("lo.values")) == doctest::Approx(131073.0));
}

TEST_CASE("PLC 读：f32 是位模式重解释") {
    Harness h;
    QString strErr;
    // 20260913 ZJH 1.5f 的 IEEE 754 位模式是 0x3FC00000。
    // 若实现写成「整数转浮点」，会读出 1069547520 而不是 1.5
    REQUIRE(h.pool.writeWords(QStringLiteral("s1"), 30, {0x3FC0, 0x0000}, &strErr));
    auto pTool = makeTool(QStringLiteral("PlcRead"));
    setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                       {QStringLiteral("address"), 30},
                       {QStringLiteral("format"),  QStringLiteral("f32")}});
    abi::ToolContext ctx(h.rc);
    ctx.strNode = QStringLiteral("读1");
    REQUIRE(pTool->run(ctx) == abi::ToolStatus::Ok);
    CHECK(firstOf(h.table, QStringLiteral("读1.values")) == doctest::Approx(1.5));
}

TEST_CASE("PLC 读：多个值一次读回") {
    Harness h;
    QString strErr;
    REQUIRE(h.pool.writeWords(QStringLiteral("s1"), 40, {11, 22, 33}, &strErr));
    auto pTool = makeTool(QStringLiteral("PlcRead"));
    setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                       {QStringLiteral("address"), 40},
                       {QStringLiteral("count"),   3}});
    abi::ToolContext ctx(h.rc);
    ctx.strNode = QStringLiteral("读1");
    REQUIRE(pTool->run(ctx) == abi::ToolStatus::Ok);
    const QVariantList vals = h.table.scalar(QStringLiteral("读1.values"));
    REQUIRE(vals.size() == 3);
    CHECK(vals[0].toDouble() == doctest::Approx(11.0));
    CHECK(vals[2].toDouble() == doctest::Approx(33.0));
    // 20260928 ZJH ⑤a：单值字段 value = 第 1 个读数（列表不接单值输入之后，判定 / PLC 写读的是它）
    const QVariantList one = h.table.scalar(QStringLiteral("读1.value"));
    REQUIRE(one.size() == 1);
    CHECK(one[0].toDouble() == doctest::Approx(11.0));
    // 每轮开头先清：通道读失败时不留上一轮的值（单跑沿用上一轮的表时尤其要紧）
    setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("没有这个通道")},
                       {QStringLiteral("address"), 40},
                       {QStringLiteral("count"),   3}});
    CHECK(pTool->run(ctx) != abi::ToolStatus::Ok);
    CHECK(h.table.scalar(QStringLiteral("读1.value")).isEmpty());
    CHECK(h.table.scalar(QStringLiteral("读1.values")).isEmpty());
}

TEST_CASE("PLC 读：没有通信、通道名错、地址越界都转 Failed") {
    SUBCASE("方案没配通信") {
        abi::ResultTable table;
        std::atomic_bool bStop{false};
        abi::RunContext rc;
        rc.pTable = &table;
        rc.pStop = &bStop;
        rc.pComm = nullptr;   // 20260913 ZJH 这是运行期常态，不是编程错误
        auto pTool = makeTool(QStringLiteral("PlcRead"));
        setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("s1")}});
        abi::ToolContext ctx(rc);
        ctx.strNode = QStringLiteral("读1");
        CHECK(pTool->run(ctx) == abi::ToolStatus::Failed);
        CHECK(ctx.strError.contains(QString::fromUtf8("未配置通信")));
    }
    SUBCASE("通道名错") {
        Harness h;
        auto pTool = makeTool(QStringLiteral("PlcRead"));
        setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("nope")}});
        abi::ToolContext ctx(h.rc);
        ctx.strNode = QStringLiteral("读1");
        CHECK(pTool->run(ctx) == abi::ToolStatus::Failed);
        CHECK(ctx.strError.contains(QStringLiteral("nope")));
    }
    SUBCASE("通道名为空") {
        Harness h;
        auto pTool = makeTool(QStringLiteral("PlcRead"));
        setParams(*pTool, {{QStringLiteral("channel"), QString()}});
        abi::ToolContext ctx(h.rc);
        ctx.strNode = QStringLiteral("读1");
        CHECK(pTool->run(ctx) == abi::ToolStatus::ConfigError);
    }
    SUBCASE("地址越界") {
        Harness h(64);
        auto pTool = makeTool(QStringLiteral("PlcRead"));
        setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                           {QStringLiteral("address"), 60},
                           {QStringLiteral("count"),   16}});
        abi::ToolContext ctx(h.rc);
        ctx.strNode = QStringLiteral("读1");
        CHECK(pTool->run(ctx) == abi::ToolStatus::Failed);
        CHECK_FALSE(ctx.strError.isEmpty());
    }
}

// ===================== PLC 写 =====================

TEST_CASE("PLC 写：按行打包，读回来对得上") {
    Harness h;
    h.table.setScalar(QStringLiteral("找圆1"), QStringLiteral("diameter"), {12.34});
    h.table.setScalar(QStringLiteral("拟合1"), QStringLiteral("angle"), {-1.0});

    auto pTool = makeTool(QStringLiteral("PlcWrite"));
    setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                       {QStringLiteral("address"), 40},
                       {QStringLiteral("rows"), QString::fromUtf8(
                          R"([{"key":"找圆1.diameter","format":"s32","wordOrder":"highFirst","scale":100},)"
                          R"( {"key":"拟合1.angle","format":"s16","scale":1}])")}});
    abi::ToolContext ctx(h.rc);
    ctx.strNode = QStringLiteral("写1");
    REQUIRE_MESSAGE(pTool->run(ctx) == abi::ToolStatus::Ok, ctx.strError.toStdString());
    CHECK(h.table.scalar(QStringLiteral("写1.wordCount")).first().toInt() == 3);

    QString strErr;
    QVector<quint16> out;
    REQUIRE(h.pool.readWords(QStringLiteral("s1"), 40, 3, &out, &strErr));
    REQUIRE(out.size() == 3);
    // 20260913 ZJH 12.34 × 100 = 1234 = 0x000004D2，highFirst 即高字在低地址
    CHECK(out[0] == 0x0000);
    CHECK(out[1] == 0x04D2);
    CHECK(out[2] == 0xFFFF);   // -1 的 s16 位模式
}

TEST_CASE("PLC 写读往返：两个算子共用同一套编解码口径") {
    // 20260913 ZJH 写进去再用读算子读回来。两个算子共用同一份格式/字序枚举与编解码，
    // 这条钉住的正是「共用」这件事——各写一份的话，「写按 u32、读按 s32」这种错会静默发生
    Harness h;
    h.table.setScalar(QStringLiteral("src"), QStringLiteral("v"), {-12345.678});

    auto pW = makeTool(QStringLiteral("PlcWrite"));
    setParams(*pW, {{QStringLiteral("channel"), QStringLiteral("s1")},
                    {QStringLiteral("address"), 100},
                    {QStringLiteral("rows"), QStringLiteral(
                       R"([{"key":"src.v","format":"f32","wordOrder":"lowFirst","scale":1}])")}});
    abi::ToolContext cw(h.rc);
    cw.strNode = QStringLiteral("w");
    REQUIRE_MESSAGE(pW->run(cw) == abi::ToolStatus::Ok, cw.strError.toStdString());

    auto pR = makeTool(QStringLiteral("PlcRead"));
    setParams(*pR, {{QStringLiteral("channel"),   QStringLiteral("s1")},
                    {QStringLiteral("address"),   100},
                    {QStringLiteral("format"),    QStringLiteral("f32")},
                    {QStringLiteral("wordOrder"), QStringLiteral("lowFirst")}});
    abi::ToolContext cr(h.rc);
    cr.strNode = QStringLiteral("r");
    REQUIRE(pR->run(cr) == abi::ToolStatus::Ok);
    // 20260913 ZJH float 只有约 7 位有效数字，容差按相对量给
    CHECK(firstOf(h.table, QStringLiteral("r.values")) == doctest::Approx(-12345.678).epsilon(1e-5));
}

TEST_CASE("PLC 写：结果键缺失时按 onMissing 处置") {
    const QString strRows = QString::fromUtf8(R"([{"key":"没有的.键","format":"u16","scale":1}])");

    SUBCASE("缺省整条失败") {
        Harness h;
        auto pTool = makeTool(QStringLiteral("PlcWrite"));
        setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                           {QStringLiteral("rows"), strRows}});
        abi::ToolContext ctx(h.rc);
        ctx.strNode = QStringLiteral("写1");
        CHECK(pTool->run(ctx) == abi::ToolStatus::Failed);
        CHECK(ctx.strError.contains(QString::fromUtf8("没有的.键")));
    }
    SUBCASE("zero 补零") {
        Harness h;
        auto pTool = makeTool(QStringLiteral("PlcWrite"));
        setParams(*pTool, {{QStringLiteral("channel"),   QStringLiteral("s1")},
                           {QStringLiteral("address"),   60},
                           {QStringLiteral("rows"),      strRows},
                           {QStringLiteral("onMissing"), QStringLiteral("zero")}});
        abi::ToolContext ctx(h.rc);
        ctx.strNode = QStringLiteral("写1");
        REQUIRE_MESSAGE(pTool->run(ctx) == abi::ToolStatus::Ok, ctx.strError.toStdString());
        QString strErr;
        QVector<quint16> out;
        REQUIRE(h.pool.readWords(QStringLiteral("s1"), 60, 1, &out, &strErr));
        CHECK(out[0] == 0);
    }
    // 20260927 ZJH ④ 条件跳过（Ruling ④-f）：字段所在节点这一件**不适用**（引擎写了 branch 标记）→ 写 0，缺省 onMissing=fail 也不失败——
    // 汇合之后写两支的结果，每件必有一支没走，照「缺字段整条失败」就是每件都不写、PLC 握手丢
    SUBCASE("④ 不适用节点的字段写 0，不走 onMissing") {
        Harness h;
        h.table.setScalar(QStringLiteral("没有的"), QLatin1String(abi::kFieldSkipped), {QStringLiteral("branch")});
        auto pTool = makeTool(QStringLiteral("PlcWrite"));
        setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                           {QStringLiteral("address"), 61},
                           {QStringLiteral("rows"),    strRows}});   // onMissing 缺省 fail
        abi::ToolContext ctx(h.rc);
        ctx.strNode = QStringLiteral("写1");
        REQUIRE_MESSAGE(pTool->run(ctx) == abi::ToolStatus::Ok, ctx.strError.toStdString());
        QString strErr;
        QVector<quint16> out;
        REQUIRE(h.pool.readWords(QStringLiteral("s1"), 61, 1, &out, &strErr));
        REQUIRE(out.size() == 1);
        CHECK(out[0] == 0);
    }
}

TEST_CASE("PLC 写：任何一行失败都不许写出半份数据") {
    Harness h;
    h.table.setScalar(QStringLiteral("ok"), QStringLiteral("v"), {7.0});
    auto pTool = makeTool(QStringLiteral("PlcWrite"));
    // 20260913 ZJH 第一行好、第二行的键不存在。若实现逐行边算边写，第一行已经落进 PLC，
    // 那就是「写了一半」——PLC 侧拿到新旧混合的一组数
    setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                       {QStringLiteral("address"), 70},
                       {QStringLiteral("rows"), QString::fromUtf8(
                          R"([{"key":"ok.v","format":"u16","scale":1},)"
                          R"( {"key":"没有的.键","format":"u16","scale":1}])")}});
    abi::ToolContext ctx(h.rc);
    ctx.strNode = QStringLiteral("写1");
    CHECK(pTool->run(ctx) == abi::ToolStatus::Failed);

    QString strErr;
    QVector<quint16> out;
    REQUIRE(h.pool.readWords(QStringLiteral("s1"), 70, 2, &out, &strErr));
    CHECK(out[0] == 0);   // 第一行也不许落
    CHECK(out[1] == 0);
}

TEST_CASE("⑤a PLC 写：多值字段不取第一个——整表不写、报配置错并点名这一件几个值；一个值的列表照常写") {
    Harness h;
    h.table.setScalar(QStringLiteral("ok"), QStringLiteral("v"), {7.0});
    h.table.setScalar(QStringLiteral("匹配"), QStringLiteral("rows"), {10.0, 20.0, 30.0});   // 一图三件：三个值
    auto pTool = makeTool(QStringLiteral("PlcWrite"));
    setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                       {QStringLiteral("address"), 80},
                       {QStringLiteral("rows"), QString::fromUtf8(
                          R"([{"key":"ok.v","format":"u16","scale":1},)"
                          R"( {"key":"匹配.rows","format":"u16","scale":1}])")}});
    abi::ToolContext ctx(h.rc);
    ctx.strNode = QStringLiteral("写1");
    CHECK(pTool->run(ctx) == abi::ToolStatus::ConfigError);   // 原先：静默写第一个值 10，PLC 以为这就是那一件
    CHECK(ctx.strError.contains(QStringLiteral("匹配.rows")));
    CHECK(ctx.strError.contains(QStringLiteral("3 个值")));
    QString strErr;
    QVector<quint16> out;
    REQUIRE(h.pool.readWords(QStringLiteral("s1"), 80, 2, &out, &strErr));
    REQUIRE(out.size() == 2);
    CHECK(out[0] == 0);   // 整表不写（守原子性）
    CHECK(out[1] == 0);
    // 一个值的列表（单值即 N=1）照常写
    h.table.setScalar(QStringLiteral("匹配"), QStringLiteral("rows"), {20.0});
    abi::ToolContext ctx2(h.rc);
    ctx2.strNode = QStringLiteral("写1");
    REQUIRE_MESSAGE(pTool->run(ctx2) == abi::ToolStatus::Ok, ctx2.strError.toStdString());
}

TEST_CASE("PLC 写：超量程、坏 JSON、零缩放都拒绝") {
    Harness h;
    h.table.setScalar(QStringLiteral("big"), QStringLiteral("v"), {70000.0});

    SUBCASE("超 u16 量程") {
        auto pTool = makeTool(QStringLiteral("PlcWrite"));
        setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                           {QStringLiteral("address"), 80},
                           {QStringLiteral("rows"), QStringLiteral(R"([{"key":"big.v","format":"u16","scale":1}])")}});
        abi::ToolContext ctx(h.rc);
        ctx.strNode = QStringLiteral("写1");
        CHECK(pTool->run(ctx) == abi::ToolStatus::Failed);
        CHECK(ctx.strError.contains(QString::fromUtf8("量程")));
    }
    SUBCASE("rows 不是合法 JSON") {
        auto pTool = makeTool(QStringLiteral("PlcWrite"));
        setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                           {QStringLiteral("address"), 90},
                           {QStringLiteral("rows"),    QString::fromUtf8("{这不是数组")}});
        abi::ToolContext ctx(h.rc);
        ctx.strNode = QStringLiteral("写1");
        CHECK(pTool->run(ctx) == abi::ToolStatus::ConfigError);
        QString strErr;
        QVector<quint16> out;
        REQUIRE(h.pool.readWords(QStringLiteral("s1"), 90, 1, &out, &strErr));
        CHECK(out[0] == 0);
    }
    SUBCASE("scale 为 0 要拦") {
        auto pTool = makeTool(QStringLiteral("PlcWrite"));
        setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                           {QStringLiteral("rows"), QStringLiteral(R"([{"key":"big.v","format":"u16","scale":0}])")}});
        abi::ToolContext ctx(h.rc);
        ctx.strNode = QStringLiteral("写1");
        CHECK(pTool->run(ctx) == abi::ToolStatus::ConfigError);
        CHECK(ctx.strError.contains(QStringLiteral("scale")));
    }
}

// 20260929 ZJH 规范审查 P1-1（打开收窄告警 C4244 后顺着 plcEncodeValue 里 llround 那几行查出）：
// 超出目标格式量程的**有限**大数必须拒绝，寄存器一个字都不许动。
// 旧实现先 std::llround 再判范围——llround 超出 long long 范围时结果未定义，MSVC 实测一律返回 0
// （09-29 探针：1e19 / -1e19 / 3e38 都得 0），而 0 落在每一档整数量程之内，于是 PLC 收到一个看着正常的 0；
// 「结果键缺失」那条用例的注释说的正是这种危险：产线据此判良品。
// f32 同一类：超出 float 范围的 double 转 float 是未定义行为（MSVC 给 inf），也要按超量程拒绝
TEST_CASE("PLC 写：超出整数或 float 范围的有限大数按超量程拒绝，寄存器不动") {
    Harness h;   // 从站通道 s1，256 个寄存器
    // 20260929 ZJH 每组：待写的值、目标格式。前三个值超出 long long 范围（旧实现取整成 0），
    // 最后一组超出 float 范围（旧实现写出 inf 的位模式）
    struct Case { double dValue; const char* szFmt; };
    const Case arrCases[] = {
        {1e19, "u16"}, {1e19, "s16"}, {1e19, "u32"}, {1e19, "s32"},
        {-1e19, "u16"}, {-1e19, "s16"}, {-1e19, "u32"}, {-1e19, "s32"},
        {3e38, "u16"}, {3e38, "s32"},
        {1e39, "f32"}, {-1e39, "f32"},
    };
    int nAddr = 100;   // 每组用独立的两个寄存器，互不干扰
    for (const Case& c : arrCases) {
        // 20260929 ZJH 先拼成一个 std::string 再交给 INFO：doctest 会把裸 const char* 打成地址；
        // 且 INFO 内部按 `构造器 * 表达式` 展开，直接写一串 + 会先和构造器结合、编不过
        const std::string strCase = std::string("值 ") + std::to_string(c.dValue) + " 格式 " + c.szFmt;
        INFO(strCase);
        QString strErr;
        // 20260929 ZJH 先把两个寄存器写成哨兵 0xBEEF：旧实现写出的是 0，与寄存器初值撞在一起分不出来
        REQUIRE(h.pool.writeWords(QStringLiteral("s1"), nAddr, {0xBEEF, 0xBEEF}, &strErr));
        h.table.setScalar(QStringLiteral("huge"), QStringLiteral("v"), {c.dValue});

        auto pTool = makeTool(QStringLiteral("PlcWrite"));
        setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                           {QStringLiteral("address"), nAddr},
                           {QStringLiteral("rows"), QStringLiteral(R"([{"key":"huge.v","format":"%1","scale":1}])")
                                                        .arg(QString::fromLatin1(c.szFmt))}});
        abi::ToolContext ctx(h.rc);
        ctx.strNode = QStringLiteral("写1");
        CHECK(pTool->run(ctx) == abi::ToolStatus::Failed);   // 必须失败，不许当 0 / inf 写出去
        CHECK(ctx.strError.contains(QString::fromUtf8("量程")));

        QVector<quint16> out;   // 读回两个寄存器：必须仍是哨兵
        REQUIRE(h.pool.readWords(QStringLiteral("s1"), nAddr, 2, &out, &strErr));
        REQUIRE(out.size() == 2);
        CHECK(out[0] == 0xBEEF);
        CHECK(out[1] == 0xBEEF);
        nAddr += 2;
    }
}

// 20261029 ZJH 审核 S7（A5 第 1 条）：分配表是现场手敲的 JSON，format / wordOrder 写错（大小写、别名）原来静默回落成 u16 / highFirst——
// 32 位的一行只占 1 个字，这一行之后每一行整体前移一个寄存器写进 PLC，值在 0–65535 内时整条还报 Ok。
// 有键但不认识要整表拒绝（配置错）并点名第几行、写的是什么；缺键才取缺省（u16 / highFirst）
TEST_CASE("审核 S7 PLC 写：format / wordOrder 写错整表拒绝并点名行与原文，寄存器不动；缺键仍取缺省") {
    Harness h;                                                                     // 20261029 ZJH 从站通道 s1，256 个寄存器
    h.table.setScalar(QStringLiteral("src"), QStringLiteral("v"), {7.0});          // 20261029 ZJH 一个在 u16 量程内的值：原实现不会因量程拒绝
    // 20261029 ZJH 每组：rows 文本、报错里必须出现的原文、出错的行号
    struct Case { const char* szRows; const char* szWord; int nRow; };
    const Case arrCases[] = {
        {R"([{"key":"src.v","format":"u16"},{"key":"src.v","format":"S32"},{"key":"src.v","format":"u16"}])", "S32", 2},   // 大小写
        {R"([{"key":"src.v","format":"int32"}])", "int32", 1},                                                             // 别名
        {R"([{"key":"src.v","format":"float"}])", "float", 1},                                                             // 别名
        {R"([{"key":"src.v","format":"u16"},{"key":"src.v","format":"s32","wordOrder":"LowFirst"}])", "LowFirst", 2},      // 字序大小写
        {R"([{"key":"src.v","format":"s32","wordOrder":"little"}])", "little", 1},                                         // 字序别名
        {R"([{"key":"src.v","format":32}])", "32", 1},                                                                     // 不是字符串
    };
    int nAddr = 120;   // 20261029 ZJH 每组用独立的三个寄存器，互不干扰
    // 20261029 ZJH 逐组跑：每组都必须配置错、点名、寄存器不动
    for (const Case& c : arrCases) {
        const std::string strCase = std::string("rows ") + c.szRows;   // 20261029 ZJH 先拼成 std::string 再交 INFO（裸 const char* 会被打成地址）
        INFO(strCase);
        QString strErr;                                                // 20261029 ZJH 夹具读写的错误文案
        // 20261029 ZJH 三个寄存器先写成哨兵 0xBEEF：原实现写出的 7 / 0 与寄存器初值区分得开
        REQUIRE(h.pool.writeWords(QStringLiteral("s1"), nAddr, {0xBEEF, 0xBEEF, 0xBEEF}, &strErr));
        auto pTool = makeTool(QStringLiteral("PlcWrite"));            // 20261029 ZJH 每组一个新算子
        setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                           {QStringLiteral("address"), nAddr},
                           {QStringLiteral("rows"),    QString::fromUtf8(c.szRows)}});
        abi::ToolContext ctx(h.rc);                                    // 20261029 ZJH 一轮的上下文
        ctx.strNode = QStringLiteral("写1");                           // 20261029 ZJH 节点名
        const abi::ToolStatus st = pTool->run(ctx);                    // 20261029 ZJH 跑一轮
        CHECK_MESSAGE(st == abi::ToolStatus::ConfigError, "状态 " << static_cast<int>(st) << "，报错「" << ctx.strError.toStdString() << "」");
        CHECK(ctx.strError.contains(QStringLiteral("第 %1 行").arg(c.nRow)));   // 20261029 ZJH 点名第几行
        CHECK(ctx.strError.contains(QString::fromUtf8(c.szWord)));               // 20261029 ZJH 点名写的是什么
        QVector<quint16> out;                                          // 20261029 ZJH 读回三个寄存器：必须仍是哨兵
        REQUIRE(h.pool.readWords(QStringLiteral("s1"), nAddr, 3, &out, &strErr));
        REQUIRE(out.size() == 3);
        CHECK(out[0] == 0xBEEF);
        CHECK(out[1] == 0xBEEF);
        CHECK(out[2] == 0xBEEF);
        nAddr += 3;   // 20261029 ZJH 下一组换地址
    }

    // 20261029 ZJH 对照：缺 format / wordOrder 键时取缺省 u16 / highFirst，照常写一个字
    h.table.setScalar(QStringLiteral("src"), QStringLiteral("w"), {9.0});   // 20261029 ZJH 第二个值
    auto pTool = makeTool(QStringLiteral("PlcWrite"));                      // 20261029 ZJH 新算子
    setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                       {QStringLiteral("address"), 200},
                       {QStringLiteral("rows"),    QStringLiteral(R"([{"key":"src.v"},{"key":"src.w","format":"u32","wordOrder":"lowFirst"}])")}});
    abi::ToolContext ctx(h.rc);                                             // 20261029 ZJH 一轮的上下文
    ctx.strNode = QStringLiteral("写1");                                    // 20261029 ZJH 节点名
    REQUIRE_MESSAGE(pTool->run(ctx) == abi::ToolStatus::Ok, ctx.strError.toStdString());
    CHECK(h.table.scalar(QStringLiteral("写1.wordCount")).first().toInt() == 3);   // 20261029 ZJH u16 一个字 + u32 两个字
    QString strErr;                                                         // 20261029 ZJH 读回的错误文案
    QVector<quint16> out;                                                   // 20261029 ZJH 读回三个寄存器
    REQUIRE(h.pool.readWords(QStringLiteral("s1"), 200, 3, &out, &strErr));
    REQUIRE(out.size() == 3);
    CHECK(out[0] == 7);   // 20261029 ZJH 缺省 u16
    CHECK(out[1] == 9);   // 20261029 ZJH lowFirst：低位字在低地址
    CHECK(out[2] == 0);
}

// 20261029 ZJH 审核 A5「违反模块规定」1（06检测工具 README 检查清单第 12 条）：每轮开头先把声明的输出 wordCount 清成缺省（空列表）。
// 单跑沿用上一轮的结果表，失败路径不清就挂着上一轮的字数，下游读到的是一次没发生的写
TEST_CASE("审核 A5 PLC 写：每轮开头清 wordCount——成功一轮后再失败，表里不许留上一轮的字数") {
    Harness h;                                                               // 20261029 ZJH 从站通道 s1
    h.table.setScalar(QStringLiteral("src"), QStringLiteral("v"), {5.0});    // 20261029 ZJH 一个可写的值
    auto pTool = makeTool(QStringLiteral("PlcWrite"));                       // 20261029 ZJH 同一个算子跑两轮
    setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                       {QStringLiteral("address"), 230},
                       {QStringLiteral("rows"),    QStringLiteral(R"([{"key":"src.v","format":"s32"}])")}});
    {
        abi::ToolContext ctx(h.rc);                                          // 20261029 ZJH 第一轮：成功
        ctx.strNode = QStringLiteral("写1");
        REQUIRE_MESSAGE(pTool->run(ctx) == abi::ToolStatus::Ok, ctx.strError.toStdString());
        REQUIRE(h.table.scalar(QStringLiteral("写1.wordCount")).first().toInt() == 2);   // 20261029 ZJH s32 两个字
    }
    // 20261029 ZJH 第二轮：同一张表、上游字段没了（onMissing 缺省整条失败）
    h.table.clear();                                                          // 20261029 ZJH 清掉上游字段
    h.table.setScalar(QStringLiteral("写1"), QStringLiteral("wordCount"), {2});   // 20261029 ZJH 模拟单跑沿用上一轮的表：上一轮的字数还在
    abi::ToolContext ctx(h.rc);                                              // 20261029 ZJH 第二轮的上下文
    ctx.strNode = QStringLiteral("写1");
    CHECK(pTool->run(ctx) == abi::ToolStatus::Failed);                       // 20261029 ZJH 字段缺失：失败
    // 20261029 ZJH 失败路径上 wordCount 必须是缺省（空列表），不是上一轮的 2
    CHECK_MESSAGE(h.table.scalar(QStringLiteral("写1.wordCount")).isEmpty(),
                  "失败一轮后 wordCount 仍是 " << h.table.scalar(QStringLiteral("写1.wordCount")).value(0).toInt());
    // 20261029 ZJH 没有通信那条更早的失败路径也一样要清
    abi::RunContext rcNoComm = h.rc;                                         // 20261029 ZJH 复制上下文
    rcNoComm.pComm = nullptr;                                                // 20261029 ZJH 去掉通信
    h.table.setScalar(QStringLiteral("写1"), QStringLiteral("wordCount"), {2});   // 20261029 ZJH 再放一个旧字数
    abi::ToolContext ctxNoComm(rcNoComm);                                    // 20261029 ZJH 没有通信的上下文
    ctxNoComm.strNode = QStringLiteral("写1");
    CHECK(pTool->run(ctxNoComm) == abi::ToolStatus::Failed);                 // 20261029 ZJH 没有通信：失败
    CHECK(h.table.scalar(QStringLiteral("写1.wordCount")).isEmpty());        // 20261029 ZJH 也清了
}

TEST_CASE("PLC 写：空表合法，写零个字") {
    Harness h;
    auto pTool = makeTool(QStringLiteral("PlcWrite"));
    setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("s1")},
                       {QStringLiteral("rows"),    QStringLiteral("[]")}});
    abi::ToolContext ctx(h.rc);
    ctx.strNode = QStringLiteral("写1");
    REQUIRE(pTool->run(ctx) == abi::ToolStatus::Ok);
    CHECK(h.table.scalar(QStringLiteral("写1.wordCount")).first().toInt() == 0);
}

// 20261101 ZJH P2-3（用户 11-01 现场走查：输出分配表是 JSON 原文）：界面的表格编辑用 abi/PlcRows.h 写出 rows——
// 写出来的文本必须被真算子原样解析（参数键与 JSON 形状不改），每行的起始地址 / 整表字数与算子真写进寄存器的位置一一对上；读回原文得到同一张表
TEST_CASE("P2-3 PLC write rows table: rows written by the table editor are parsed by the real tool, row start addresses and the word count match the registers, and reading the text back gives the same table") {
    // 20261101 ZJH 三行：s32（两个字、高位字在前、×100）、u16（一个字）、f32（两个字、低位字在前）
    QVector<abi::PlcRowSpec> vecRows(3);
    vecRows[0].strKey = QStringLiteral("找圆1.diameter");   // 20261101 ZJH 第 1 行：直径
    vecRows[0].strFormat = QStringLiteral("s32");          // 20261101 ZJH 32 位整数
    vecRows[0].dScale = 100.0;                             // 20261101 ZJH ×100 留两位小数
    vecRows[1].strKey = QStringLiteral("计数.count");       // 20261101 ZJH 第 2 行：个数
    vecRows[1].strFormat = QStringLiteral("u16");          // 20261101 ZJH 16 位无符号
    vecRows[2].strKey = QStringLiteral("拟合1.angle");      // 20261101 ZJH 第 3 行：角度
    vecRows[2].strFormat = QStringLiteral("f32");          // 20261101 ZJH 32 位小数
    vecRows[2].strOrder = QStringLiteral("lowFirst");      // 20261101 ZJH 低位字在前
    // 20261101 ZJH 地址跨度：从 100 起 → 100、102、103，共 5 个字
    CHECK(abi::plcFormatWords(QStringLiteral("u16")) == 1);
    CHECK(abi::plcFormatWords(QStringLiteral("s32")) == 2);
    CHECK(abi::plcRowStarts(100, vecRows) == QVector<int>{100, 102, 103});
    CHECK(abi::plcRowsWordCount(vecRows) == 5);
    const QString strJson = abi::plcRowsToJson(vecRows);   // 20261101 ZJH 表格编辑写回 rows 的原文
    INFO(strJson.toStdString());
    // 20261101 ZJH 形状：键名与运行期解析的一致；16 位格式不写字序
    CHECK(strJson == QString::fromUtf8(R"([{"format":"s32","key":"找圆1.diameter","scale":100,"wordOrder":"highFirst"},)"
                                       R"({"format":"u16","key":"计数.count","scale":1},)"
                                       R"({"format":"f32","key":"拟合1.angle","scale":1,"wordOrder":"lowFirst"}])"));
    QVector<abi::PlcRowSpec> vecBack;   // 20261101 ZJH 读回来的表
    CHECK(abi::plcRowsFromJson(strJson, &vecBack));
    CHECK(vecBack == vecRows);          // 20261101 ZJH 往返不丢不改
    CHECK(abi::plcRowsFromJson(QString(), &vecBack));   // 20261101 ZJH 空文本 = 空表
    CHECK(vecBack.isEmpty());
    CHECK_FALSE(abi::plcRowsFromJson(QStringLiteral("{\"key\":1}"), &vecBack));   // 20261101 ZJH 不是数组：读不了
    // 20261101 ZJH 真算子写进从站映像：按每行起始地址读回，值与格式对得上
    Harness h;
    h.table.setScalar(QStringLiteral("找圆1"), QStringLiteral("diameter"), {12.34});   // 20261101 ZJH 12.34 × 100 = 1234
    h.table.setScalar(QStringLiteral("计数"), QStringLiteral("count"), {7});           // 20261101 ZJH 7
    h.table.setScalar(QStringLiteral("拟合1"), QStringLiteral("angle"), {-1.5});       // 20261101 ZJH -1.5 的 f32 位模式
    auto pTool = makeTool(QStringLiteral("PlcWrite"));
    setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("s1")}, {QStringLiteral("address"), 100}, {QStringLiteral("rows"), strJson}});
    abi::ToolContext ctx(h.rc);
    ctx.strNode = QStringLiteral("写1");
    REQUIRE_MESSAGE(pTool->run(ctx) == abi::ToolStatus::Ok, ctx.strError.toStdString());
    CHECK(h.table.scalar(QStringLiteral("写1.wordCount")).first().toInt() == abi::plcRowsWordCount(vecRows));   // 20261101 ZJH 字数一致
    QString strErr;
    QVector<quint16> out;
    REQUIRE(h.pool.readWords(QStringLiteral("s1"), 100, 5, &out, &strErr));
    REQUIRE(out.size() == 5);
    CHECK(out[0] == 0x0000);   // 20261101 ZJH 第 1 行起于 100：1234 = 0x000004D2，高位字在前
    CHECK(out[1] == 0x04D2);
    CHECK(out[2] == 7);        // 20261101 ZJH 第 2 行起于 102
    // 20261101 ZJH 第 3 行起于 103：-1.5f = 0xBFC00000，低位字在前
    CHECK(out[3] == 0x0000);
    CHECK(out[4] == 0xBFC0);
}

// 20261101 ZJH P2-4（用户 11-01 现场走查：试跑报「未指定通道名」、整站 NG，没说去哪里配）：没选通道、通道不在方案里，都说清在哪选、没有怎么建
TEST_CASE("P2-4 PLC read / write channel errors: no channel chosen and a channel missing from the solution both say where to pick one and how to create one") {
    const QString strPick = QString::fromUtf8("工具面板「通道」下拉");   // 20261101 ZJH 两句都要指到这里
    const QString strNew = QString::fromUtf8("新建 PLC 通道…");          // 20261101 ZJH 没有就建
    for (const QString& strType : {QStringLiteral("PlcWrite"), QStringLiteral("PlcRead")}) {   // 20261101 ZJH 两个算子同一口径
        INFO(strType.toStdString());
        Harness h;   // 20261101 ZJH 方案里只有一条从站通道 s1
        auto pTool = makeTool(strType);
        // 20261101 ZJH ① 没选通道：配置错，说还没选、在哪选、没有怎么建
        setParams(*pTool, {{QStringLiteral("channel"), QString()}, {QStringLiteral("rows"), QStringLiteral("[]")}});
        abi::ToolContext ctx(h.rc);
        ctx.strNode = QStringLiteral("节点");
        CHECK(pTool->run(ctx) == abi::ToolStatus::ConfigError);
        INFO(ctx.strError.toStdString());
        CHECK(ctx.strError.startsWith(QString::fromUtf8("还没选 PLC 通道")));
        CHECK(ctx.strError.contains(strPick));
        CHECK(ctx.strError.contains(strNew));
        // 20261101 ZJH ② 通道不在方案里：照旧判失败，话换成「不在方案里」+ 在哪重选、没有怎么建
        h.table.setScalar(QStringLiteral("src"), QStringLiteral("v"), {1.0});
        setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("nope")},
                           {QStringLiteral("rows"), QStringLiteral(R"([{"key":"src.v","format":"u16"}])")}});
        abi::ToolContext ctx2(h.rc);
        ctx2.strNode = QStringLiteral("节点");
        CHECK(pTool->run(ctx2) == abi::ToolStatus::Failed);
        INFO(ctx2.strError.toStdString());
        CHECK(ctx2.strError.contains(QString::fromUtf8("通道「nope」不在方案里")));
        CHECK(ctx2.strError.contains(strPick));
        CHECK(ctx2.strError.contains(strNew));
        // 20261101 ZJH ③ 通道在、只是别的原因失败（这里地址越界）：保留通道层的原话，不说「不在方案里」
        setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("s1")}, {QStringLiteral("address"), 65535},
                           {QStringLiteral("count"), 16}, {QStringLiteral("rows"), QStringLiteral(R"([{"key":"src.v","format":"s32"}])")}});
        abi::ToolContext ctx3(h.rc);
        ctx3.strNode = QStringLiteral("节点");
        CHECK(pTool->run(ctx3) == abi::ToolStatus::Failed);
        CHECK_FALSE(ctx3.strError.contains(QString::fromUtf8("不在方案里")));
    }
    // 20261101 ZJH 通道池回答「有没有这条通道」（算子据此换话）
    Harness h;
    CHECK(h.pool.hasChannel(QStringLiteral("s1")));
    CHECK_FALSE(h.pool.hasChannel(QStringLiteral("nope")));
}

// ===================== 发送结果 =====================

namespace {

// 20260913 ZJH 收报文的服务端加一条 ASCII 主站通道。发送结果的判据都在这上面跑——
// 模板展开的结果既能从 text 字段读到，也能从服务端收到的字节里读到，
// 两边一起断言才能钉住「算子只产载荷、通道加外壳」这条分工
struct SendFixture {
    QTcpServer       srv;
    QByteArray       received;
    QTcpSocket*      pPeer = nullptr;
    CommPool         pool;
    abi::ResultTable table;
    std::atomic_bool bStop{false};
    abi::RunContext  rc;

    explicit SendFixture(AsciiTemplateOptions::Checksum sum = AsciiTemplateOptions::Checksum::None) {
        REQUIRE(srv.listen(QHostAddress::LocalHost, 0));
        QObject::connect(&srv, &QTcpServer::newConnection, &srv, [this] {
            pPeer = srv.nextPendingConnection();
            QObject::connect(pPeer, &QTcpSocket::readyRead, pPeer, [this] { received += pPeer->readAll(); });
        });
        CommConfig cfg;
        ChannelConfig c;
        c.strName      = QStringLiteral("up");
        c.strTransport = QStringLiteral("tcpClient");
        c.strHost      = QStringLiteral("127.0.0.1");
        c.nPort        = srv.serverPort();
        c.strProtocol  = QStringLiteral("ascii");
        c.ascii.strEnd = QByteArrayLiteral("\r");
        c.ascii.checksum = sum;
        cfg.channels.append(c);

        QString strErr;
        REQUIRE(pool.build(cfg, &strErr));
        REQUIRE(pool.startAll(&strErr));
        rc.pTable = &table;
        rc.pStop = &bStop;
        rc.pComm = &pool;
        rc.strStation = QStringLiteral("工位1");
        rc.nRunSeq = 5;
    }
    ~SendFixture() { pool.stopAll(); }

    // 20260913 ZJH 等到收够 nExpect 个字节或超时。**必须给时间**，不能只空转 processEvents()——
    // 空转版本单跑时能过、全量跑时红（机器忙，字节还没到就把 100 次转完了）。
    // processEvents 的第二个参数会让它在这段时间内**阻塞着处理事件**，socket 才有机会把数据交上来
    void pump(int nExpect) {
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < 2000 && received.size() < nExpect) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        }
    }
};

}   // namespace

TEST_CASE("发送结果：占位符替换，内建四项都认") {
    SendFixture f;
    f.table.setScalar(QStringLiteral("找圆1"), QStringLiteral("diameter"), {80.345});
    f.table.setScalar(QStringLiteral("码1"), QStringLiteral("text"), {QStringLiteral("ABC-01")});

    auto pTool = makeTool(QStringLiteral("SendResult"));
    setParams(*pTool, {{QStringLiteral("channel"),    QStringLiteral("up")},
                       {QStringLiteral("template"),   QString::fromUtf8("R,{station},{seq},{partNo},{result},{找圆1.diameter},{码1.text}")},
                       {QStringLiteral("terminator"), QStringLiteral("none")}});
    abi::ToolContext ctx(f.rc);
    ctx.strNode = QStringLiteral("发送1");
    REQUIRE_MESSAGE(pTool->run(ctx) == abi::ToolStatus::Ok, ctx.strError.toStdString());

    // 20260913 ZJH 数值按缺省 %.3f；字符串类字段（读码结果）原样出，不套数值格式。
    // 两者混在一条报文里是产线常态（件号 + 尺寸）
    CHECK(f.table.scalar(QStringLiteral("发送1.text")).first().toString()
          == QString::fromUtf8("R,工位1,5,0,OK,80.345,ABC-01"));
}

TEST_CASE("发送结果：算子只产载荷，结束符由通道加") {
    SendFixture f;
    f.table.setScalar(QStringLiteral("量1"), QStringLiteral("len"), {3.14159});

    auto pTool = makeTool(QStringLiteral("SendResult"));
    setParams(*pTool, {{QStringLiteral("channel"),      QStringLiteral("up")},
                       {QStringLiteral("template"),     QString::fromUtf8("L={量1.len}")},
                       {QStringLiteral("numberFormat"), QStringLiteral("%.2f")},
                       {QStringLiteral("terminator"),   QStringLiteral("none")}});
    abi::ToolContext ctx(f.rc);
    ctx.strNode = QStringLiteral("发送1");
    REQUIRE_MESSAGE(pTool->run(ctx) == abi::ToolStatus::Ok, ctx.strError.toStdString());

    CHECK(f.table.scalar(QStringLiteral("发送1.text")).first().toString() == QStringLiteral("L=3.14"));
    f.pump(7);
    // 20260913 ZJH 算子的 terminator 配了 none，所以尾巴上那个 \r 只能是**通道**按
    // ASCII 模板协议加的。这一条钉住的就是「谁负责加什么」这条分工
    CHECK(f.received == QByteArrayLiteral("L=3.14\r"));
}

TEST_CASE("发送结果：通道的 CRC16 外壳套在载荷上") {
    SendFixture f(AsciiTemplateOptions::Checksum::Crc16);
    auto pTool = makeTool(QStringLiteral("SendResult"));
    setParams(*pTool, {{QStringLiteral("channel"),    QStringLiteral("up")},
                       {QStringLiteral("template"),   QStringLiteral("OK")},
                       {QStringLiteral("terminator"), QStringLiteral("none")}});
    abi::ToolContext ctx(f.rc);
    ctx.strNode = QStringLiteral("发送1");
    REQUIRE_MESSAGE(pTool->run(ctx) == abi::ToolStatus::Ok, ctx.strError.toStdString());
    f.pump(7);
    // 20260913 ZJH "OK" 的 CRC-16/MODBUS 是 0xB775（独立参考实现核算过，见 TestAsciiTemplate）
    CHECK(f.received == QByteArrayLiteral("OKB775\r"));
    // 20260913 ZJH text 只记载荷，不含校验与结束符：它是给人看的
    CHECK(f.table.scalar(QStringLiteral("发送1.text")).first().toString() == QStringLiteral("OK"));
}

TEST_CASE("发送结果：算子自己的结束符与通道的叠加") {
    SendFixture f;
    auto pTool = makeTool(QStringLiteral("SendResult"));
    setParams(*pTool, {{QStringLiteral("channel"),    QStringLiteral("up")},
                       {QStringLiteral("template"),   QStringLiteral("X")},
                       {QStringLiteral("terminator"), QStringLiteral("LF")}});
    abi::ToolContext ctx(f.rc);
    ctx.strNode = QStringLiteral("发送1");
    REQUIRE(pTool->run(ctx) == abi::ToolStatus::Ok);
    f.pump(3);
    CHECK(f.received == QByteArrayLiteral("X\n\r"));
    CHECK(f.table.scalar(QStringLiteral("发送1.bytes")).first().toInt() == 2);   // 载荷 + LF
}

TEST_CASE("发送结果：{result} 看结果表里的判定字段") {
    SendFixture f;
    // 20260913 ZJH 本切片没有工位级判定结果可读（那是 RunRecord::bOk，在全部算子跑完后才定）。
    // 口径是「结果表里已发布的任何 ok 字段有没有为假的」，查不到任何判定字段时取 OK。
    // 这条限制写进了 README 与验收记录的遗留清单
    f.table.setScalar(QStringLiteral("判1"), QStringLiteral("ok"), {false});
    auto pTool = makeTool(QStringLiteral("SendResult"));
    setParams(*pTool, {{QStringLiteral("channel"),    QStringLiteral("up")},
                       {QStringLiteral("template"),   QStringLiteral("{result}")},
                       {QStringLiteral("terminator"), QStringLiteral("none")}});
    abi::ToolContext ctx(f.rc);
    ctx.strNode = QStringLiteral("发送1");
    REQUIRE(pTool->run(ctx) == abi::ToolStatus::Ok);
    CHECK(f.table.scalar(QStringLiteral("发送1.text")).first().toString() == QStringLiteral("NG"));
}

TEST_CASE("发送结果：相邻占位符要切成两个") {
    SendFixture f;
    auto pTool = makeTool(QStringLiteral("SendResult"));
    setParams(*pTool, {{QStringLiteral("channel"),    QStringLiteral("up")},
                       {QStringLiteral("template"),   QStringLiteral("{seq}x{seq}")},
                       {QStringLiteral("terminator"), QStringLiteral("none")}});
    abi::ToolContext ctx(f.rc);
    ctx.strNode = QStringLiteral("发送1");
    REQUIRE(pTool->run(ctx) == abi::ToolStatus::Ok);
    // 20260913 ZJH 贪婪匹配会把 "{seq}x{seq}" 当成一个名叫 "seq}x{seq" 的占位符
    CHECK(f.table.scalar(QStringLiteral("发送1.text")).first().toString() == QStringLiteral("5x5"));
}

TEST_CASE("发送结果：缺失字段按 onMissing 处置") {
    SUBCASE("缺省整条失败") {
        SendFixture f;
        auto pTool = makeTool(QStringLiteral("SendResult"));
        setParams(*pTool, {{QStringLiteral("channel"),  QStringLiteral("up")},
                           {QStringLiteral("template"), QString::fromUtf8("A{没有.键}B")}});
        abi::ToolContext ctx(f.rc);
        ctx.strNode = QStringLiteral("发送1");
        CHECK(pTool->run(ctx) == abi::ToolStatus::Failed);
        CHECK(ctx.strError.contains(QString::fromUtf8("没有.键")));
    }
    SUBCASE("empty 替成空串") {
        SendFixture f;
        auto pTool = makeTool(QStringLiteral("SendResult"));
        setParams(*pTool, {{QStringLiteral("channel"),    QStringLiteral("up")},
                           {QStringLiteral("template"),   QString::fromUtf8("A{没有.键}B")},
                           {QStringLiteral("onMissing"),  QStringLiteral("empty")},
                           {QStringLiteral("terminator"), QStringLiteral("none")}});
        abi::ToolContext ctx(f.rc);
        ctx.strNode = QStringLiteral("发送1");
        REQUIRE_MESSAGE(pTool->run(ctx) == abi::ToolStatus::Ok, ctx.strError.toStdString());
        CHECK(f.table.scalar(QStringLiteral("发送1.text")).first().toString() == QStringLiteral("AB"));
    }
    // 20260927 ZJH ④ 条件跳过（Ruling ④-f）：占位符所在节点这一件**不适用** → 留空，缺省 onMissing=fail 也不失败
    SUBCASE("④ 不适用节点的字段留空，不走 onMissing") {
        SendFixture f;
        f.table.setScalar(QStringLiteral("没有"), QLatin1String(abi::kFieldSkipped), {QStringLiteral("branch")});
        auto pTool = makeTool(QStringLiteral("SendResult"));
        setParams(*pTool, {{QStringLiteral("channel"),    QStringLiteral("up")},
                           {QStringLiteral("template"),   QString::fromUtf8("A{没有.键}B")},
                           {QStringLiteral("terminator"), QStringLiteral("none")}});   // onMissing 缺省 fail
        abi::ToolContext ctx(f.rc);
        ctx.strNode = QStringLiteral("发送1");
        REQUIRE_MESSAGE(pTool->run(ctx) == abi::ToolStatus::Ok, ctx.strError.toStdString());
        CHECK(f.table.scalar(QStringLiteral("发送1.text")).first().toString() == QStringLiteral("AB"));
    }
}

TEST_CASE("⑤a 发送结果：占位符指着多值字段不取第一个——整条不发并点名几个值（不看 onMissing）") {
    SendFixture f;
    f.table.setScalar(QStringLiteral("码"), QStringLiteral("texts"), {QStringLiteral("A1"), QStringLiteral("B2")});
    auto pTool = makeTool(QStringLiteral("SendResult"));
    setParams(*pTool, {{QStringLiteral("channel"),   QStringLiteral("up")},
                       {QStringLiteral("template"),  QString::fromUtf8("C={码.texts}")},
                       {QStringLiteral("onMissing"), QStringLiteral("empty")}});   // 留空策略也不放过：这是配置错，不是上游没跑
    abi::ToolContext ctx(f.rc);
    ctx.strNode = QStringLiteral("发送1");
    CHECK(pTool->run(ctx) != abi::ToolStatus::Ok);   // 原先：静默发「C=A1」
    CHECK(ctx.strError.contains(QStringLiteral("码.texts")));
    CHECK(ctx.strError.contains(QStringLiteral("2 个值")));
}

TEST_CASE("发送结果：没有通信、空模板、从站通道都给出恰当的错") {
    SUBCASE("方案没配通信") {
        abi::ResultTable table;
        std::atomic_bool bStop{false};
        abi::RunContext rc;
        rc.pTable = &table;
        rc.pStop = &bStop;
        rc.pComm = nullptr;
        auto pTool = makeTool(QStringLiteral("SendResult"));
        setParams(*pTool, {{QStringLiteral("channel"),  QStringLiteral("up")},
                           {QStringLiteral("template"), QStringLiteral("x")}});
        abi::ToolContext ctx(rc);
        ctx.strNode = QStringLiteral("发送1");
        CHECK(pTool->run(ctx) == abi::ToolStatus::Failed);
        CHECK(ctx.strError.contains(QString::fromUtf8("未配置通信")));
    }
    SUBCASE("空模板") {
        SendFixture f;
        auto pTool = makeTool(QStringLiteral("SendResult"));
        setParams(*pTool, {{QStringLiteral("channel"),  QStringLiteral("up")},
                           {QStringLiteral("template"), QString()}});
        abi::ToolContext ctx(f.rc);
        ctx.strNode = QStringLiteral("发送1");
        CHECK(pTool->run(ctx) == abi::ToolStatus::ConfigError);
        CHECK(ctx.strError.contains(QString::fromUtf8("模板")));
    }
    SUBCASE("发到从站通道要明说不行") {
        Harness h;
        auto pTool = makeTool(QStringLiteral("SendResult"));
        setParams(*pTool, {{QStringLiteral("channel"),  QStringLiteral("s1")},
                           {QStringLiteral("template"), QStringLiteral("x")}});
        abi::ToolContext ctx(h.rc);
        ctx.strNode = QStringLiteral("发送1");
        CHECK(pTool->run(ctx) == abi::ToolStatus::Failed);
        CHECK(ctx.strError.contains(QString::fromUtf8("不发字节")));
    }
}

// 20261101 ZJH P2 追加（主控 11-01）：「发送结果」没选通道、通道不在方案里，报错与 PLC 写同一口径——说清在哪选、没有怎么办
//（界面不能新建文本 / ASCII 通道：说去方案文件的通信配置里加）
TEST_CASE("P2-5 send result channel errors: no channel chosen and a channel missing from the solution say where to pick one and where such channels are configured") {
    const QString strPick = QString::fromUtf8("工具面板「通道」下拉");   // 20261101 ZJH 都要指到这里
    const QString strWhere = QString::fromUtf8("通信配置");              // 20261101 ZJH 没有时去哪儿加
    SendFixture f;   // 20261101 ZJH 方案里只有一条 ASCII 主站通道 up
    auto pTool = makeTool(QStringLiteral("SendResult"));
    // 20261101 ZJH ① 没选通道：配置错，说还没选、在哪选、没有去哪儿加
    setParams(*pTool, {{QStringLiteral("channel"), QString()}, {QStringLiteral("template"), QStringLiteral("x")}});
    abi::ToolContext ctx(f.rc);
    ctx.strNode = QStringLiteral("发送1");
    CHECK(pTool->run(ctx) == abi::ToolStatus::ConfigError);
    INFO(ctx.strError.toStdString());
    CHECK(ctx.strError.startsWith(QString::fromUtf8("还没选通道")));
    CHECK(ctx.strError.contains(strPick));
    CHECK(ctx.strError.contains(strWhere));
    // 20261101 ZJH ② 通道不在方案里：照旧判失败，话换成「不在方案里」+ 在哪重选、没有去哪儿加
    setParams(*pTool, {{QStringLiteral("channel"), QStringLiteral("nope")}, {QStringLiteral("template"), QStringLiteral("x")}});
    abi::ToolContext ctx2(f.rc);
    ctx2.strNode = QStringLiteral("发送1");
    CHECK(pTool->run(ctx2) == abi::ToolStatus::Failed);
    INFO(ctx2.strError.toStdString());
    CHECK(ctx2.strError.contains(QString::fromUtf8("通道「nope」不在方案里")));
    CHECK(ctx2.strError.contains(strPick));
    CHECK(ctx2.strError.contains(strWhere));
}
