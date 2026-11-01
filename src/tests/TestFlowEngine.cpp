// 20260903 ZJH 引擎：实例化、串行报告、基准坐标系传递、失败不中断、停止短路、截止超时、热更新
#include <doctest/doctest.h>
#include "CrashGuard.h"    // 20260929 ZJH 规范审查 P0-6：异常描述钩子
#include "DisplayPack.h"   // 20260918 ZJH 停用节点的显示包口径（Skipped 算通过）
#include "ExceptionText.h"  // 20260929 ZJH 规范审查 P0-6
#include "FlowEngine.h"
#include "Frame.h"        // 20260918 ZJH 图转发用例要给 RunContext 一个占位帧
#include "HalconEngine.h"
#include "LogThrottle.h"
#include "PluginHost.h"   // 20260908 ZJH U1-d：strStopAfter 用例要跑真实的 ImageSource/Judge，从插件目录加载
#include <QCoreApplication>
#include <QJsonDocument>
#include <QThread>
#include <atomic>
#include <limits>      // 20261101 ZJH 基准缺口用例：键不在时的 NaN
#include <stdexcept>   // 20260929 ZJH 规范审查 P0-6：std::runtime_error

using namespace quartz::vision;
using namespace quartz::abi;

namespace quartz::tests {

// 20260903 ZJH 内建测试算子：可睡、可失败、可为下游发基准坐标系；把自己看到的基准 x 平移与节点序号写进结果表
class SpyTool : public ITool {
public:
    QString typeName() const override { return QStringLiteral("Spy"); }
    QString displayName() const override { return QStringLiteral("侦察"); }
    QString category() const override { return QStringLiteral("输出"); }
    const QVector<ParamSpec>& paramSpecs() const override {
        static const QVector<ParamSpec> s_vecSpecs = [] {
            ParamSpec delay; delay.strKey = "delayMs"; delay.strLabel = "睡"; delay.tier = ParamTier::Expert; delay.strGroup = "测试"; delay.type = ParamType::Int; delay.varDefault = 0; delay.varMin = 0; delay.varMax = 1000;
            ParamSpec fail;  fail.strKey = "fail";     fail.strLabel = "失败"; fail.tier = ParamTier::Expert; fail.strGroup = "测试"; fail.type = ParamType::Bool; fail.varDefault = false;
            ParamSpec base;  base.strKey = "emitBase"; base.strLabel = "发基准"; base.tier = ParamTier::Expert; base.strGroup = "测试"; base.type = ParamType::Bool; base.varDefault = false;
            // 20260910 ZJH T2 P1 Task2 修复轮1（评审 I1）：发基准时用的平移量原来硬编 5.0，A 继承给 B 的值
            // 与 B 自己发的值永远相等，「自己发的优先于继承」这条分支反过来也测不出来。加一个可覆盖的参数，
            // 缺省仍是 5.0——不改缺省行为，既有断言（写死 5.0 的那些）全部不用动
            ParamSpec baseTx; baseTx.strKey = "baseTx"; baseTx.strLabel = "发基准X平移"; baseTx.tier = ParamTier::Expert; baseTx.strGroup = "测试"; baseTx.type = ParamType::Double; baseTx.varDefault = 5.0;
            return QVector<ParamSpec>{delay, fail, base, baseTx};
        }();
        return s_vecSpecs;
    }
    QVector<FieldDesc> outputFields() const override { return {}; }
    bool applyParams(const ParamSet& params, QString* pErr) override {
        ParamSet checked = params;
        if (!ParamSet::validate(paramSpecs(), checked, pErr)) return false;
        m_nDelayMs = checked.value("delayMs").toInt();
        m_bFail = checked.value("fail").toBool();
        m_bEmitBase = checked.value("emitBase").toBool();
        m_dBaseTx = checked.value("baseTx").toDouble();   // 20260910 ZJH T2 P1 Task2 修复轮1：缺省 5.0 走 ParamSpec.varDefault，这里不用再兜底
        return true;
    }
    ToolStatus run(ToolContext& ctx) override {
        for (int nLeft = m_nDelayMs; nLeft > 0; nLeft -= 10) {
            if (ctx.stopRequested()) return ToolStatus::Aborted;
            QThread::msleep(static_cast<unsigned long>(nLeft < 10 ? nLeft : 10));
        }
        ctx.table().setScalar(ctx.strNode, "index", {ctx.nNodeIndex});
        ctx.table().setScalar(ctx.strNode, "baseTx", {ctx.hoBase.ConvertToTuple()[2].D()});
        if (m_bEmitBase) {
            HalconCpp::HHomMat2D hoMat;
            hoMat.HomMat2dIdentity();
            // 20260910 ZJH T2 P1 Task2 修复轮1：x 平移量改用 m_dBaseTx（可参数化，缺省仍是 5.0），列平移 7.0
            // 不参与本次修复要验证的事，保持不变
            ctx.table().setFrameMat(ctx.strNode, "base", hoMat.HomMat2dTranslate(m_dBaseTx, 7.0));
        }
        if (m_bFail) { ctx.strError = "spy fail"; return ToolStatus::Failed; }
        return ToolStatus::Ok;
    }
    void save(QJsonObject& o) const override { o.insert("delayMs", m_nDelayMs); o.insert("fail", m_bFail); o.insert("emitBase", m_bEmitBase); o.insert("baseTx", m_dBaseTx); }
    // 20260910 ZJH T2 P1 Task2 修复轮1：load 对缺键回落到缺省——旧键不存在时 toDouble() 的显式缺省给 5.0，
    // 不能像上面几行那样依赖 Qt 的隐式 0，否则老没有 baseTx 键的存档会悄悄把平移量改成 0
    void load(const QJsonObject& o) override { m_nDelayMs = o.value("delayMs").toInt(); m_bFail = o.value("fail").toBool(); m_bEmitBase = o.value("emitBase").toBool(); m_dBaseTx = o.value("baseTx").toDouble(5.0); }
private:
    int    m_nDelayMs = 0;
    bool   m_bFail = false;
    bool   m_bEmitBase = false;
    double m_dBaseTx = 5.0;
};

// 20260929 ZJH 规范审查 P0-6：违约的算子——run() 里真调一次非法参数的 HALCON 算子、不接异常，让 HException 漏到引擎。
// 算子契约是「绝不抛」，这里专门造违约现场，看引擎兜底留下的原因里有没有错误码与算子名
class HalconThrowTool : public ITool {
public:
    QString typeName() const override { return QStringLiteral("HalconThrow"); }
    QString displayName() const override { return QStringLiteral("抛 HALCON 异常"); }
    QString category() const override { return QStringLiteral("输出"); }
    const QVector<ParamSpec>& paramSpecs() const override {
        static const QVector<ParamSpec> s_vecSpecs;   // 没有参数
        return s_vecSpecs;
    }
    QVector<FieldDesc> outputFields() const override { return {}; }
    bool applyParams(const ParamSet&, QString*) override { return true; }
    ToolStatus run(ToolContext&) override {
        HalconCpp::HImage img;
        img.GenImageConst("byte", -1, -1);   // 宽高为负：gen_image_const 抛 HException
        return ToolStatus::Ok;               // 走不到
    }
    void save(QJsonObject&) const override {}
    void load(const QJsonObject&) override {}
};

}

static ToolRegistry& spyRegistry() {
    static ToolRegistry s_registry;
    if (!s_registry.has("Spy")) {
        QString strErr;
        s_registry.registerTool("Spy", [] { return std::unique_ptr<ITool>(new quartz::tests::SpyTool); }, &strErr);
    }
    return s_registry;
}

static Flow chain(const char* szJson) {
    Flow f;
    QString strErr;
    REQUIRE_MESSAGE(f.fromJson(QJsonDocument::fromJson(QByteArray(szJson)).object(), &strErr), strErr.toStdString());
    return f;
}

static const char* kChain = R"({
    "nodes": [{"name":"a","type":"Spy","params":{}},{"name":"b","type":"Spy","params":{}},{"name":"c","type":"Spy","params":{}}],
    "edges": [{"from":"a","to":"b"},{"from":"b","to":"c"}]
})";

TEST_CASE("FlowEngine: 实例化与串行运行，报告含每节点状态、耗时与序号") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst;
    QString strErr;
    REQUIRE_MESSAGE(FlowEngine::instantiate(chain(kChain), spyRegistry(), inst, &strErr), strErr.toStdString());
    CHECK(inst.order == QStringList{"a", "b", "c"});
    CHECK(inst.tools.size() == 3);
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    rc.strStation = "工位1";
    rc.nRunSeq = 7;
    const RunReport rep = FlowEngine::run(inst, rc);
    CHECK(rep.bOk);
    CHECK_FALSE(rep.bAborted);
    REQUIRE(rep.nodes.size() == 3);
    CHECK(rep.nodes[1].strName == "b");
    CHECK(rep.nodes[1].status == ToolStatus::Ok);
    CHECK(rep.nodes[1].nUs >= 0);
    CHECK(rep.nTotalUs >= rep.nodes[0].nUs);
    CHECK(table.scalar("b.index")[0].toInt() == 1);
    CHECK(table.scalar("c.index")[0].toInt() == 2);
}

// 20260929 ZJH 规范审查 P0-6：HALCON 的 HException 不派生自 std::exception。引擎兜底原来只认 std::exception，
// 算子漏出来的 HALCON 异常在报告里只剩「non-std exception」——错误码与算子名全丢，现场无从查因
TEST_CASE("FlowEngine 规范审查 P0-6: 算子漏出 HALCON 异常时，报告里留下错误码与算子名") {
    REQUIRE(HalconEngine::init(nullptr));
    // 20260929 ZJH 先在测试里亲手触发同一个错误，拿到真实的错误码作对照
    qlonglong nCode = 0;   // gen_image_const 宽高为负时的错误码
    try {
        HalconCpp::HImage img;
        img.GenImageConst("byte", -1, -1);
    } catch (const HalconCpp::HException& e) {
        nCode = static_cast<qlonglong>(e.ErrorCode());
    }
    REQUIRE(nCode != 0);
    ToolRegistry registry;
    QString strErr;
    REQUIRE(registry.registerTool("HalconThrow", [] { return std::unique_ptr<ITool>(new quartz::tests::HalconThrowTool); }, &strErr));
    FlowInstance inst;
    REQUIRE_MESSAGE(FlowEngine::instantiate(chain(R"({"nodes":[{"name":"t","type":"HalconThrow","params":{}}],"edges":[]})"),
                                            registry, inst, &strErr),
                    strErr.toStdString());
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    rc.strStation = "工位1";
    const RunReport rep = FlowEngine::run(inst, rc);
    REQUIRE(rep.nodes.size() == 1);
    CHECK(rep.nodes[0].status == ToolStatus::Failed);   // 违约也只算这个节点失败，不穿透工位线程
    INFO("报告里的原因：", rep.nodes[0].strErr.toStdString());
    CHECK(rep.nodes[0].strErr.contains(QString::number(nCode)));             // 错误码
    CHECK(rep.nodes[0].strErr.contains(QStringLiteral("gen_image_const")));  // 出错的算子
}

TEST_CASE("异常描述 规范审查 P0-6: 标准 / HALCON / 其他三类各说成人话；崩溃守卫的钩子缺省只认标准异常，注入后认得 HALCON") {
    REQUIRE(HalconEngine::init(nullptr));
    // 20260929 ZJH 造一个真实的 HALCON 异常对象
    std::exception_ptr pHalcon;   // gen_image_const 宽高为负抛出的 HException
    try {
        HalconCpp::HImage img;
        img.GenImageConst("byte", -1, -1);
    } catch (...) {
        pHalcon = std::current_exception();
    }
    REQUIRE(pHalcon);
    const std::exception_ptr pStd = std::make_exception_ptr(std::runtime_error("boom"));   // 标准异常
    const std::exception_ptr pInt = std::make_exception_ptr(42);                            // 既非标准也非 HALCON

    const QString strHalcon = describeException(pHalcon);
    INFO("HALCON 描述：", strHalcon.toStdString());
    CHECK(strHalcon.contains(QStringLiteral("gen_image_const")));
    CHECK(describeException(pStd) == QStringLiteral("boom"));
    CHECK(describeException(pInt).contains(QStringLiteral("未知异常")));
    CHECK(describeException(std::exception_ptr()).contains(QStringLiteral("没有异常对象")));

    // 20260929 ZJH 崩溃守卫：底座不认识 HALCON，缺省只分得出标准异常
    quartz::foundation::CrashGuard::setExceptionDescriber(nullptr);
    CHECK(quartz::foundation::CrashGuard::describeException(pHalcon) == QStringLiteral("non-std exception"));
    CHECK(quartz::foundation::CrashGuard::describeException(pStd) == QStringLiteral("boom"));
    // 20260929 ZJH 组合根注入视觉层的版本之后，遗言与工作线程逃逸日志就带上错误码与算子名
    quartz::foundation::CrashGuard::setExceptionDescriber(&describeException);
    CHECK(quartz::foundation::CrashGuard::describeException(pHalcon) == strHalcon);
    quartz::foundation::CrashGuard::setExceptionDescriber(nullptr);   // 复原：别的用例看到的是缺省
}

// 20260929 ZJH 规范审查 P0-5：界面进程最后一道网（QuartzApplication::notify）的通用形态。应用类本身在测试进程里建不了
// （一个进程只能有一个应用实例），它唯一的逻辑就是经 invokeGuarded 调基类，所以钉住 invokeGuarded
TEST_CASE("异常描述 规范审查 P0-5: invokeGuarded 正常时交回返回值；抛什么都接住并说成人话，自己绝不抛") {
    REQUIRE(HalconEngine::init(nullptr));
    bool bResult = false;   // fn 的返回值
    QString strErr;         // 接住的异常说成的话
    CHECK(invokeGuarded([] { return true; }, &bResult, &strErr));
    CHECK(bResult);
    CHECK_FALSE(invokeGuarded([]() -> bool { throw std::runtime_error("boom"); }, &bResult, &strErr));
    CHECK(strErr == QStringLiteral("boom"));
    CHECK_FALSE(invokeGuarded([]() -> bool {
        HalconCpp::HImage img;
        img.GenImageConst("byte", -1, -1);   // 抛 HException
        return true;
    }, &bResult, &strErr));
    CHECK(strErr.contains(QStringLiteral("gen_image_const")));
    CHECK_FALSE(invokeGuarded([]() -> bool { throw 42; }, &bResult, &strErr));
    CHECK(strErr.contains(QStringLiteral("未知异常")));
    CHECK(invokeGuarded(std::function<bool()>(), &bResult, &strErr));   // 空函数：不算异常
    CHECK_FALSE(bResult);                                                // 空函数当作「没处理」
}

TEST_CASE("FlowEngine: 基准坐标系取自第一个前驱的 base，否则单位阵") {
    REQUIRE(HalconEngine::init(nullptr));
    Flow f = chain(kChain);
    f.node("a")->params.set("emitBase", true);
    FlowInstance inst;
    QString strErr;
    REQUIRE(FlowEngine::instantiate(f, spyRegistry(), inst, &strErr));
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    REQUIRE(FlowEngine::run(inst, rc).bOk);
    CHECK(table.scalar("a.baseTx")[0].toDouble() == doctest::Approx(0.0));   // 没有前驱：单位阵
    CHECK(table.scalar("b.baseTx")[0].toDouble() == doctest::Approx(5.0));   // a 发了 base
    // 20260909 ZJH T2 P1 Task 2：b 自己没发 base，但沿首前驱链继承自 a——c 也看到 5.0（旧引擎只查一跳会是
    // 0，见下面新增的专门用例覆盖三跳链继承与「中间节点自发覆盖」两条路径）
    CHECK(table.scalar("c.baseTx")[0].toDouble() == doctest::Approx(5.0));
}

TEST_CASE("FlowEngine: 基准沿首前驱链继承——A(发基准)→B→C，C 也看到 A 的基准；中间节点自发 base 则覆盖") {
    // 20260909 ZJH T2 P1 Task 2：现场典型链「形状匹配→卡尺→浓淡」，卡尺不发 base，浓淡以前拿到的是单位矩阵；
    // 建法照本文件既有的 strStopAfter 用例（显式构造 Flow/FlowNode/FlowEdge，不走 chain()/JSON 那条路）
    REQUIRE(HalconEngine::init(nullptr));
    Flow flow;
    FlowNode a; a.strName = QStringLiteral("A"); a.strType = QStringLiteral("Spy"); a.params.set(QStringLiteral("emitBase"), true);
    FlowNode b; b.strName = QStringLiteral("B"); b.strType = QStringLiteral("Spy");
    FlowNode c; c.strName = QStringLiteral("C"); c.strType = QStringLiteral("Spy");
    flow.nodes = {a, b, c};
    FlowEdge eAB; eAB.strFrom = QStringLiteral("A"); eAB.strTo = QStringLiteral("B");
    FlowEdge eBC; eBC.strFrom = QStringLiteral("B"); eBC.strTo = QStringLiteral("C");
    flow.edges = {eAB, eBC};
    FlowInstance inst;
    QString strErr;
    REQUIRE(FlowEngine::instantiate(flow, spyRegistry(), inst, &strErr));
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    FlowEngine::run(inst, rc);
    CHECK(table.scalar(QStringLiteral("B.baseTx"))[0].toDouble() == doctest::Approx(5.0));
    CHECK(table.scalar(QStringLiteral("C.baseTx"))[0].toDouble() == doctest::Approx(5.0));   // 旧引擎这里是 0：C 只查直接前驱 B，B 没发 base 就回单位阵
    CHECK_FALSE(table.hasFrameMat(QStringLiteral("B.base")));                                 // 透传不写表：B 自己没发，结果表里不能凭空多出 B.base
    // 20260910 ZJH T2 P1 Task2 修复轮1（评审 I1）：中间节点自己发 base，且发的值（11）故意不同于 A 的（5）——
    // 只有两边数值不同，「C 看到 B 自己的」与「C 看到穿透继承来的 A 的」才是可区分的两个结果；原来两边都
    // 硬编 5.0，就算把引擎里「自己发的优先于继承」这条判断颠倒了，断言也测不出来
    flow.nodes[1].params.set(QStringLiteral("emitBase"), true);
    flow.nodes[1].params.set(QStringLiteral("baseTx"), 11.0);
    REQUIRE(FlowEngine::instantiate(flow, spyRegistry(), inst, &strErr));
    ResultTable table2;
    rc.pTable = &table2;
    FlowEngine::run(inst, rc);
    CHECK(table2.scalar(QStringLiteral("B.baseTx"))[0].toDouble() == doctest::Approx(5.0));    // B 跑之前看到的仍是 A 的基准（继承而来），与它自己随后发的 11 无关
    CHECK(table2.scalar(QStringLiteral("C.baseTx"))[0].toDouble() == doctest::Approx(11.0));   // C 看到 B 自己发的 11，不是穿透继承来的 A 的 5——自己发的优先于继承
    CHECK(table2.hasFrameMat(QStringLiteral("B.base")));
}

TEST_CASE("FlowEngine: 失败不中断后续；停止短路记 Aborted；截止已过记 Timeout") {
    REQUIRE(HalconEngine::init(nullptr));
    Flow f = chain(kChain);
    f.node("b")->params.set("fail", true);
    FlowInstance inst;
    QString strErr;
    REQUIRE(FlowEngine::instantiate(f, spyRegistry(), inst, &strErr));
    {
        ResultTable table;
        RunContext rc;
        rc.pTable = &table;
        const RunReport rep = FlowEngine::run(inst, rc);
        CHECK_FALSE(rep.bOk);
        CHECK_FALSE(rep.bAborted);
        REQUIRE(rep.nodes.size() == 3);
        CHECK(rep.nodes[1].status == ToolStatus::Failed);
        CHECK(rep.nodes[1].strErr == "spy fail");
        CHECK(table.hasScalar("c.index"));                                    // 20260903 ZJH b 失败了 c 照跑
    }
    {
        ResultTable table;
        std::atomic_bool bStop{true};
        RunContext rc;
        rc.pTable = &table;
        rc.pStop = &bStop;
        const RunReport rep = FlowEngine::run(inst, rc);
        CHECK(rep.bAborted);
        CHECK_FALSE(rep.bOk);
        REQUIRE(rep.nodes.size() == 1);
        CHECK(rep.nodes[0].status == ToolStatus::Aborted);
        CHECK(rep.nodes[0].strErr == QStringLiteral("已中止（停机）"));        // 20260928 ZJH ⑤b P8：给人看的原因写中文（原来是 "stop requested"）
        CHECK_FALSE(table.hasScalar("a.index"));                              // 一个节点都没跑
    }
    {
        ResultTable table;
        RunContext rc;
        rc.pTable = &table;
        rc.nDeadlineUs = quartz::foundation::nowUs() - 1;
        const RunReport rep = FlowEngine::run(inst, rc);
        CHECK_FALSE(rep.bOk);
        CHECK_FALSE(rep.bAborted);
        REQUIRE(rep.nodes.size() == 3);
        for (const NodeReport& nr : rep.nodes) {
            CHECK(nr.status == ToolStatus::Timeout);
            CHECK(nr.strErr == QStringLiteral("超时（工位截止时间已过）"));   // 20260928 ZJH ⑤b P8：与逐个的合并原因同一句（原来是 "deadline passed"）
        }
    }
}

TEST_CASE("FlowEngine: instantiate 拒绝未登记类型；applyParams 热更新生效并回显修正") {
    REQUIRE(HalconEngine::init(nullptr));
    Flow bad = chain(kChain);
    bad.node("a")->strType = "Nope";
    FlowInstance instBad;
    QString strErr;
    CHECK_FALSE(FlowEngine::instantiate(bad, spyRegistry(), instBad, &strErr));
    CHECK(strErr.contains("未登记"));
    FlowInstance inst;
    REQUIRE(FlowEngine::instantiate(chain(kChain), spyRegistry(), inst, &strErr));
    ParamSet ps;
    ps.set("delayMs", 5000);                                                  // 越界，钳到 1000
    QStringList fixes;
    REQUIRE(FlowEngine::applyParams(inst, "a", ps, &strErr, &fixes));
    REQUIRE(fixes.size() == 1);
    CHECK(fixes[0].contains("delayMs"));
    CHECK(inst.flow.node("a")->params.value("delayMs").toInt() == 1000);       // 快照记的是生效值
    CHECK_FALSE(FlowEngine::applyParams(inst, "没有", ps, &strErr));
    ps.set("delayMs", 30);
    REQUIRE(FlowEngine::applyParams(inst, "a", ps, &strErr));
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    const RunReport rep = FlowEngine::run(inst, rc);
    CHECK(rep.bOk);
    CHECK(rep.nodes[0].nUs >= 30000);                                          // 20260903 ZJH 新参数下一轮生效
}

TEST_CASE("LogThrottle: 同键同状态窗口内只放行一条，状态变化立即放行，恢复 Ok 报一次并带略过计数") {
    quartz::vision::LogThrottle th(5'000'000);   // 5 s 窗口
    int nSup = -1;
    CHECK(th.shouldLog("卡尺", 4, 1'000'000, &nSup));        // 第一条 Failed：放行
    CHECK(nSup == 0);
    CHECK_FALSE(th.shouldLog("卡尺", 4, 2'000'000, &nSup));  // 1 s 后同状态：压住
    CHECK_FALSE(th.shouldLog("卡尺", 4, 3'000'000, &nSup));
    CHECK(th.shouldLog("卡尺", 2, 3'500'000, &nSup));        // 状态变了（BadInput）：立即放行，带上略过的 2 条
    CHECK(nSup == 2);
    CHECK_FALSE(th.shouldLog("卡尺", 2, 4'000'000, &nSup));
    CHECK(th.shouldLog("卡尺", 2, 9'000'000, &nSup));        // 窗口到期：放行，略过 1 条
    CHECK(nSup == 1);
    CHECK(th.shouldLog("找圆", 4, 9'000'000, &nSup));        // 不同键互不影响
    CHECK(nSup == 0);
    CHECK_FALSE(th.shouldLog("卡尺", 2, 9'500'000, &nSup));
    CHECK(th.noteOk("卡尺", &nSup));                         // 恢复 Ok：报一次，期间略过 1 条
    CHECK(nSup == 1);
    CHECK_FALSE(th.noteOk("卡尺", &nSup));                   // 一直 Ok：不报
    CHECK_FALSE(th.noteOk("从没坏过", &nSup));
    CHECK(th.shouldLog("卡尺", 4, 9'600'000, &nSup));        // 恢复后再坏：立即放行（窗口从头算）
    CHECK(nSup == 0);
}

// 20260908 ZJH U1-d：本地「运行到此」——跑到 strStopAfter（含）即正常收尾，其后节点不出现在报告里
TEST_CASE("FlowEngine: strStopAfter 跑到指定节点即收尾，其后节点不进报告") {
    ToolRegistry registry;   // 20260908 ZJH 本用例要跑真实算子（ImageSource/Judge），不能用本文件顶部的 SpyTool
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);   // 参考 TestImageSource.cpp 的 loadTool 写法
    Flow flow;
    FlowNode a; a.strName = QStringLiteral("图像源"); a.strType = QStringLiteral("ImageSource");
    a.params.set(QStringLiteral("source"), QStringLiteral("file"));
    a.params.set(QStringLiteral("imageFile"), QStringLiteral("${HALCONEXAMPLES}/images/brake_disk/brake_disk_bike_01.png"));
    FlowNode b; b.strName = QStringLiteral("判定"); b.strType = QStringLiteral("Judge");
    flow.nodes = {a, b};
    FlowEdge e; e.strFrom = a.strName; e.strTo = b.strName; flow.edges = {e};
    FlowInstance inst;   // 20260908 ZJH FlowInstance 是 quartz::vision 命名空间下的独立结构体，不是 FlowEngine 的嵌套类型（见 FlowEngine.h）
    QString strErr;
    REQUIRE(FlowEngine::instantiate(flow, registry, inst, &strErr));
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    const RunReport rep = FlowEngine::run(inst, rc, QStringLiteral("图像源"));   // 停在「图像源」：判定节点不跑
    REQUIRE(rep.nodes.size() == 1);
    CHECK(rep.nodes[0].strName == QStringLiteral("图像源"));
    CHECK(rep.nodes[0].status == ToolStatus::Ok);
    CHECK(rep.bOk);
    CHECK_FALSE(rep.bAborted);   // 20260908 ZJH 正常收尾，不是中止
    // 名字不在 order 里 → 判断永远不成立，等价于跑完整条
    ResultTable table2;
    RunContext rc2;
    rc2.pTable = &table2;
    const RunReport rep2 = FlowEngine::run(inst, rc2, QStringLiteral("不存在的节点"));
    CHECK(rep2.nodes.size() == 2);
}

// 20260909 ZJH U1-d 终审修复波（I1）：strStopAfter 命中的那个节点的 break 原来只写在循环体末尾（跑完算子
// 之后），而「截止已过」分支记完 Timeout 就直接 continue，绕过了它——预算耗尽时「运行到此」会把截断点
// 之后的每个节点都记成 Timeout（本该只记到截断点这一个）。本用例复现并钉住修复：deadline 已过 + strStopAfter
// 命中第一个节点时，只有这一个节点进报告；对照组（不设 stopAfter）两个节点都因截止已过记 Timeout，不受影响
TEST_CASE("FlowEngine: strStopAfter 与截止已过协同——命中节点记 Timeout 后立即收尾，不继续处理后续节点") {
    ToolRegistry registry;   // 20260909 ZJH 同上面「strStopAfter 跑到指定节点即收尾」那条既有用例：要跑真实算子（ImageSource/Judge），不用 SpyTool
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    Flow flow;
    FlowNode a; a.strName = QStringLiteral("图像源"); a.strType = QStringLiteral("ImageSource");
    a.params.set(QStringLiteral("source"), QStringLiteral("file"));
    a.params.set(QStringLiteral("imageFile"), QStringLiteral("${HALCONEXAMPLES}/images/brake_disk/brake_disk_bike_01.png"));
    FlowNode b; b.strName = QStringLiteral("判定"); b.strType = QStringLiteral("Judge");
    flow.nodes = {a, b};
    FlowEdge e; e.strFrom = a.strName; e.strTo = b.strName; flow.edges = {e};
    FlowInstance inst;
    QString strErr;
    REQUIRE(FlowEngine::instantiate(flow, registry, inst, &strErr));
    {
        ResultTable table;
        RunContext rc;
        rc.pTable = &table;
        rc.nDeadlineUs = quartz::foundation::nowUs() - 1;   // 已过期：进入循环即刻记 Timeout，不会真的跑算子
        const RunReport rep = FlowEngine::run(inst, rc, QStringLiteral("图像源"));   // 命中的是第一个节点
        REQUIRE(rep.nodes.size() == 1);   // 修复前这里是 2（「判定」被继续处理并多记一条 Timeout）
        CHECK(rep.nodes[0].strName == QStringLiteral("图像源"));
        CHECK(rep.nodes[0].status == ToolStatus::Timeout);
        CHECK_FALSE(rep.bOk);
        CHECK_FALSE(rep.bAborted);   // 20260909 ZJH 到点即停是正常收尾，不是中止（与正常 stopAfter 收尾同一语义）
    }
    {
        // 对照：不设 stopAfter，两个节点都因截止已过记 Timeout（行为不受本次修复影响）
        ResultTable table;
        RunContext rc;
        rc.pTable = &table;
        rc.nDeadlineUs = quartz::foundation::nowUs() - 1;
        const RunReport rep = FlowEngine::run(inst, rc);
        REQUIRE(rep.nodes.size() == 2);
        for (const NodeReport& nr : rep.nodes) CHECK(nr.status == ToolStatus::Timeout);
    }
}

// 20260918 ZJH 用户 09-18 节点勾选：引擎跳过停用节点。四件事一起钉——记 Skipped 而不是静默消失、
// 不拉低 bOk（用户的处置不是故障）、后续节点照跑、基准链不断在停用节点上
TEST_CASE("FlowEngine 09-18: 停用的节点跳过——记 Skipped、不算失败、后续照跑、基准链继承不断") {
    REQUIRE(HalconEngine::init(nullptr));
    Flow f = chain(kChain);                       // a → b → c
    f.node("a")->params.set("emitBase", true);    // a 发基准（x 平移 5）
    f.node("b")->bEnabled = false;                // 中间那个停用
    FlowInstance inst;
    QString strErr;
    REQUIRE(FlowEngine::instantiate(f, spyRegistry(), inst, &strErr));
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    const RunReport rep = FlowEngine::run(inst, rc);
    // 三个节点都进报告：b 也在，状态是 Skipped——判定算子要看得见"这一轮它没有结论"
    REQUIRE(rep.nodes.size() == 3);
    CHECK(rep.nodes[1].strName == "b");
    CHECK(rep.nodes[1].status == ToolStatus::Skipped);
    CHECK_FALSE(rep.nodes[1].strErr.isEmpty());          // 说清是"已停用"，不是空着让人猜
    CHECK(rep.nodes[1].nUs == 0);                        // 没跑，耗时就是 0，不能记上一轮的数
    // 停用不算失败、不算中止：整条报告仍然 bOk
    CHECK(rep.bOk);
    CHECK_FALSE(rep.bAborted);
    // b 的算子一次都没被调到：它的输出键在表里根本不存在
    CHECK_FALSE(table.hasScalar("b.index"));
    // c 照跑，且看到的基准仍是 a 发的那个（链没断在 b 上）
    REQUIRE(table.hasScalar("c.index"));
    CHECK(table.scalar("c.baseTx")[0].toDouble() == doctest::Approx(5.0));
    // 显示包口径：停用的节点算通过，整体 bOk
    const DisplayPack pack = buildDisplayPack(rep, table, {});
    REQUIRE(pack.nodes.size() == 3);
    CHECK(pack.nodes[1].status == ToolStatus::Skipped);
    CHECK(pack.nodes[1].bOk);
    CHECK(pack.bOk);
    // 把 b 改回启用：它又跑了（同一份 flow 重新实例化，证明标志是逐次生效的，不是一次性的建模属性）
    f.node("b")->bEnabled = true;
    REQUIRE(FlowEngine::instantiate(f, spyRegistry(), inst, &strErr));
    ResultTable table2;
    rc.pTable = &table2;
    const RunReport rep2 = FlowEngine::run(inst, rc);
    CHECK(rep2.nodes[1].status == ToolStatus::Ok);
    CHECK(table2.hasScalar("b.index"));
}

namespace quartz::tests {
// 20260927 ZJH ④：引擎靠 typeName()=="Judge" 认判定（与 StationRunner 同口径）。测试里用一个改了类型名的侦察算子充当，
// 不拉真判定插件——要验的是引擎的跳过出口，不是判定算子本身
class FakeJudgeTool : public SpyTool {
public:
    QString typeName() const override { return QStringLiteral("Judge"); }
};
}
static ToolRegistry& judgeRegistry() {
    static ToolRegistry s_registry;
    if (!s_registry.has("Spy")) {
        QString strErr;
        s_registry.registerTool("Spy", [] { return std::unique_ptr<ITool>(new quartz::tests::SpyTool); }, &strErr);
        s_registry.registerTool("Judge", [] { return std::unique_ptr<ITool>(new quartz::tests::FakeJudgeTool); }, &strErr);
    }
    return s_registry;
}

// 20260927 ZJH ④ J1（用户 09-27「手动停用的判定判 NG」）：口径写在引擎里——停用的判定由引擎往结果表写 ok=false，
// 发送结果的 {result}、别的判定扫 .ok 键、显示包都读同一张表，不会出现屏幕 NG、上位机 OK。三件事一起钉：
// ① 停用的判定写 ok=false，原因说清后果；② 普通停用的节点什么都不写（与今天一致）；③ 单跑时跳过的判定不写（那一轮本就只跑别的）
TEST_CASE("④ FlowEngine J1: 停用的判定写 ok=false；普通停用不写；单跑跳过的判定不写；跳过原因分得清") {
    REQUIRE(HalconEngine::init(nullptr));
    Flow f = chain(R"({
        "nodes": [{"name":"a","type":"Spy","params":{}},{"name":"b","type":"Spy","params":{}},{"name":"判定","type":"Judge","params":{}}],
        "edges": [{"from":"a","to":"b"},{"from":"b","to":"判定"}]
    })");
    f.node("b")->bEnabled = false;
    f.node("判定")->bEnabled = false;
    FlowInstance inst;
    QString strErr;
    REQUIRE_MESSAGE(FlowEngine::instantiate(f, judgeRegistry(), inst, &strErr), strErr.toStdString());
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    const RunReport rep = FlowEngine::run(inst, rc);
    REQUIRE(rep.nodes.size() == 3);
    CHECK(rep.nodes[1].status == ToolStatus::Skipped);
    CHECK(rep.nodes[1].skipReason == SkipReason::Disabled);
    CHECK_FALSE(table.hasScalar("b.ok"));                              // ② 普通停用：不写 ok，与今天逐字相同
    CHECK(rep.nodes[2].status == ToolStatus::Skipped);
    CHECK(rep.nodes[2].skipReason == SkipReason::Disabled);
    REQUIRE(table.hasScalar("判定.ok"));                               // ① 停用的判定：引擎写了 ok=false
    CHECK_FALSE(table.scalar("判定.ok")[0].toBool());
    CHECK(rep.nodes[2].strErr.contains(QStringLiteral("每件判不合格")));
    CHECK(rep.nodes[0].skipReason == SkipReason::None);               // 真跑的节点原因为 None
    const DisplayPack pack = buildDisplayPack(rep, table, {QStringLiteral("判定")});
    CHECK_FALSE(pack.bOk);                                             // 显示包照常读表：本件判不合格

    // ③ 单跑排在判定**之后**的节点 c：判定这一轮是「只跑别的」而被跳过（单跑优先于停用），不写 ok——
    // 单跑沿用的是调用方给的上一轮的表，这里若写 ok=false 会把上一轮的结论改掉
    Flow f2 = chain(R"({
        "nodes": [{"name":"判定","type":"Judge","params":{}},{"name":"c","type":"Spy","params":{}}],
        "edges": [{"from":"判定","to":"c"}]
    })");
    f2.node("判定")->bEnabled = false;
    FlowInstance inst2;
    REQUIRE_MESSAGE(FlowEngine::instantiate(f2, judgeRegistry(), inst2, &strErr), strErr.toStdString());
    ResultTable tableOnly;
    rc.pTable = &tableOnly;
    const RunReport repOnly = FlowEngine::run(inst2, rc, QString(), QStringLiteral("c"));
    REQUIRE(repOnly.nodes.size() == 2);
    CHECK(repOnly.nodes[0].skipReason == SkipReason::OnlyOther);
    CHECK_FALSE(tableOnly.hasScalar("判定.ok"));
    CHECK(repOnly.nodes[1].status == ToolStatus::Ok);
}

// 20260918 ZJH 用户 09-18 节点勾选：**出图节点被停用时把上游的图转发出去**。这是"勾掉预处理，下游照常跑"
// 能不能用的关键——下游的 imageFrom 仍写着「预处理.image」，不转发就全部报"没有输入图"。
// 用真算子（ImageSource → Preprocess → Preprocess2）而不是 SpyTool：转发的判据是算子规格里有没有 image 输出字段，
// 假算子没有这个字段，测不到真正的分支
TEST_CASE("FlowEngine 09-18: 停用的出图节点把上游的图原样转发，下游不至于断粮") {
    REQUIRE(HalconEngine::init(nullptr));
    ToolRegistry registry;
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    REQUIRE(registry.has(QStringLiteral("ImageSource")));
    REQUIRE(registry.has(QStringLiteral("Preprocess")));

    Flow f;
    FlowNode src; src.strName = QStringLiteral("图像源"); src.strType = QStringLiteral("ImageSource");
    src.params.set(QStringLiteral("source"), QStringLiteral("file"));
    src.params.set(QStringLiteral("imageFile"), QStringLiteral("${HALCONEXAMPLES}/images/brake_disk/brake_disk_bike_01.png"));
    FlowNode pre; pre.strName = QStringLiteral("预处理"); pre.strType = QStringLiteral("Preprocess");
    pre.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    pre.bEnabled = false;                                   // ← 勾掉它
    FlowNode post; post.strName = QStringLiteral("下游"); post.strType = QStringLiteral("Preprocess");
    post.params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));   // 仍然指着被停用的那个节点
    f.nodes = {src, pre, post};
    f.edges = {{QStringLiteral("图像源"), QStringLiteral("预处理")}, {QStringLiteral("预处理"), QStringLiteral("下游")}};

    FlowInstance inst;
    QString strErr;
    REQUIRE_MESSAGE(FlowEngine::instantiate(f, registry, inst, &strErr), strErr.toStdString());
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    rc.frame = std::make_shared<Frame>();   // 20260918 ZJH 测试文件已 using namespace quartz::abi，写 abi:: 反而找不到（quartz 没被 using 进来）
    const RunReport rep = FlowEngine::run(inst, rc);
    REQUIRE(rep.nodes.size() == 3);
    CHECK(rep.nodes[1].status == ToolStatus::Skipped);
    // 转发的证据：被停用节点的 image 键存在，且尺寸与上游那张一致
    REQUIRE(table.hasImage(QStringLiteral("预处理.image")));
    CHECK(table.image(QStringLiteral("预处理.image")).Width() == table.image(QStringLiteral("图像源.image")).Width());
    // 下游因此跑成了（读的是「预处理.image」）
    CHECK(rep.nodes[2].status == ToolStatus::Ok);
    CHECK(table.hasImage(QStringLiteral("下游.image")));
}

// 20260925 ZJH A3a（阿丘对照时挖出）：**单跑一个节点时，上游的坐标基准要用缓存，不能丢**。
// 事故原貌：「图像源 → 形状匹配 → 卡尺」，单跑卡尺时形状匹配被跳过；跳过分支只做 inheritFromFirstPred，
// 不读结果表里形状匹配**上一轮自己发的** base ——卡尺拿到单位矩阵，ROI 回到模板原位去量。
// 节点设置窗口「改参 0.3 s 后自动单跑」走的正是这条路：调卡尺参数时看到的结果，是在错的位置上量出来的。
// 「上游用缓存」本来就是单节点运行的语义（图像那一侧早就这么做了：forwardImageOfSkipped 不覆盖已有的图）
namespace {
Flow abcChain() {
    Flow flow;
    FlowNode a; a.strName = QStringLiteral("A"); a.strType = QStringLiteral("Spy"); a.params.set(QStringLiteral("emitBase"), true);
    FlowNode b; b.strName = QStringLiteral("B"); b.strType = QStringLiteral("Spy");
    FlowNode c; c.strName = QStringLiteral("C"); c.strType = QStringLiteral("Spy");
    flow.nodes = {a, b, c};
    FlowEdge eAB; eAB.strFrom = QStringLiteral("A"); eAB.strTo = QStringLiteral("B");
    FlowEdge eBC; eBC.strFrom = QStringLiteral("B"); eBC.strTo = QStringLiteral("C");
    flow.edges = {eAB, eBC};
    return flow;
}
}   // namespace

TEST_CASE("FlowEngine A3a: 单跑下游节点——上游这一轮没跑，基准用它上一轮发的，结果与整条跑一致") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst;
    QString strErr;
    REQUIRE(FlowEngine::instantiate(abcChain(), spyRegistry(), inst, &strErr));
    ResultTable table;   // 同一张表跨两轮：单节点运行就是这么用的（上游的产出留在表里当缓存）
    RunContext rc;
    rc.pTable = &table;

    FlowEngine::run(inst, rc);   // 整条跑一次：A 发了 base（平移 5）
    const double dFull = table.scalar(QStringLiteral("C.baseTx"))[0].toDouble();
    REQUIRE(dFull == doctest::Approx(5.0));

    // 只跑 C：A、B 都跳过。C 必须仍然看到 A 上一轮发的基准——否则 ROI 回到模板原位去量
    const RunReport rep = FlowEngine::run(inst, rc, QString(), QStringLiteral("C"));
    REQUIRE(rep.nodes.size() == 3);
    CHECK(rep.nodes[0].status == ToolStatus::Skipped);
    CHECK(table.scalar(QStringLiteral("C.baseTx"))[0].toDouble() == doctest::Approx(dFull));   // 修复前这里是 0
}

TEST_CASE("FlowEngine A3a: 停用的上游**不**沿用它上一轮的基准——它这一轮根本不参与") {
    // 20260925 ZJH 与上一条对照：单跑是"上游用缓存"，停用是"这一格不存在"。停用节点表里残留的 base 可能早就过时了
    //（它被勾掉之后件换了、位置变了），拿它当下游的基准会在一个没人检查的坐标系里量——宁可退回单位矩阵
    REQUIRE(HalconEngine::init(nullptr));
    Flow flow = abcChain();
    FlowInstance inst;
    QString strErr;
    REQUIRE(FlowEngine::instantiate(flow, spyRegistry(), inst, &strErr));
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    FlowEngine::run(inst, rc);   // A 还启用着时跑过一轮，表里留下了 A.base
    REQUIRE(table.hasFrameMat(QStringLiteral("A.base")));

    flow.node(QStringLiteral("A"))->bEnabled = false;
    REQUIRE(FlowEngine::instantiate(flow, spyRegistry(), inst, &strErr));
    FlowEngine::run(inst, rc);
    CHECK(table.scalar(QStringLiteral("C.baseTx"))[0].toDouble() == doctest::Approx(0.0));   // 单位矩阵，不是残留的 5
}

TEST_CASE("③ FlowEngine: 节点开始回调只对真跑的节点、按执行顺序调；停用 / 单跑时被跳过 / 截止已过 / 停止都不调；不传照旧") {
    // 20260927 ZJH ③：本地试跑靠它给每条通信调用标节点名——标错一个名字，结果页就把报文挂到别的节点下面
    REQUIRE(HalconEngine::init(nullptr));
    Flow f = chain(kChain);   // a → b → c
    f.node("b")->bEnabled = false;   // 停用：引擎跳过，不回调
    FlowInstance inst;
    QString strErr;
    REQUIRE(FlowEngine::instantiate(f, spyRegistry(), inst, &strErr));
    QStringList lstCalled;   // 回调收到的节点名，按先后
    const auto fnSpy = [&lstCalled](const QString& strNode) { lstCalled << strNode; };
    {
        ResultTable table;
        RunContext rc;
        rc.pTable = &table;
        FlowEngine::run(inst, rc, QString(), QString(), fnSpy);
        CHECK(lstCalled == QStringList{QStringLiteral("a"), QStringLiteral("c")});
        // 只跑 c：别的节点跳过，只回调 c
        lstCalled.clear();
        FlowEngine::run(inst, rc, QString(), QStringLiteral("c"), fnSpy);
        CHECK(lstCalled == QStringList{QStringLiteral("c")});
        // 运行到 a：跑完 a 就收尾
        lstCalled.clear();
        FlowEngine::run(inst, rc, QStringLiteral("a"), QString(), fnSpy);
        CHECK(lstCalled == QStringList{QStringLiteral("a")});
        // 不传回调：与改动前一样跑完（产线路径）
        const RunReport rep = FlowEngine::run(inst, rc);
        CHECK(rep.nodes.size() == 3);
    }
    {
        // 截止已过：一个节点都不跑，不回调
        lstCalled.clear();
        ResultTable table;
        RunContext rc;
        rc.pTable = &table;
        rc.nDeadlineUs = quartz::foundation::nowUs() - 1;
        FlowEngine::run(inst, rc, QString(), QString(), fnSpy);
        CHECK(lstCalled.isEmpty());
    }
    {
        // 停止短路：不回调
        lstCalled.clear();
        ResultTable table;
        std::atomic_bool bStop{true};
        RunContext rc;
        rc.pTable = &table;
        rc.pStop = &bStop;
        FlowEngine::run(inst, rc, QString(), QString(), fnSpy);
        CHECK(lstCalled.isEmpty());
    }
}

// ============================================================================
// 20261101 ZJH 用户 11-01 现场「位置修正根本没法用」：基准提供者这一轮没出基准时，跟随基准的工具不在错误位置量
// ============================================================================
namespace quartz::tests {
// 20261101 ZJH 借真类型名的侦察算子：引擎按类型名认「谁跟随基准 / 谁发基准」（NodeRefs 的两张登记表），算子行为同 SpyTool
class TypedSpyTool : public SpyTool {
public:
    explicit TypedSpyTool(const QString& strType) : m_strType(strType) {}   // 20261101 ZJH 记下冒充的类型名
    QString typeName() const override { return m_strType; }               // 20261101 ZJH 引擎看到的类型名
private:
    QString m_strType;   // 20261101 ZJH 冒充的类型名（ShapeMatch = 发基准、Caliper = 跟随、FindCorner = 跟随且开了 emitBase 才发）
};
}   // namespace quartz::tests

// 20261101 ZJH 基准缺口用例的注册表：Spy（不跟随、不发）+ 三个借名的侦察
static ToolRegistry& gapRegistry() {
    static ToolRegistry s_registry;                                            // 20261101 ZJH 进程内一份
    if (!s_registry.has(QStringLiteral("Spy"))) {                              // 20261101 ZJH 第一次用才登记
        QString strErr;                                                        // 20261101 ZJH 登记失败的原因（不会发生）
        s_registry.registerTool(QStringLiteral("Spy"), [] { return std::unique_ptr<ITool>(new quartz::tests::SpyTool); }, &strErr);
        // 20261101 ZJH 三个借名的侦察：发基准的匹配、跟随基准的卡尺、两样都是的找顶点
        for (const QString& strType : {QStringLiteral("ShapeMatch"), QStringLiteral("Caliper"), QStringLiteral("FindCorner")}) {
            s_registry.registerTool(strType, [strType] { return std::unique_ptr<ITool>(new quartz::tests::TypedSpyTool(strType)); }, &strErr);
        }
    }
    return s_registry;   // 20261101 ZJH 交回
}

// 20261101 ZJH 链上的一个节点：名字、类型、参数
struct GapNode {
    QString     strName;   // 20261101 ZJH 节点名
    QString     strType;   // 20261101 ZJH 类型名
    QVariantMap params;    // 20261101 ZJH 参数
};

// 20261101 ZJH 线性链：按顺序连成 n0 → n1 → …
static Flow gapChain(const QVector<GapNode>& vecNodes) {
    Flow flow;                                                                 // 20261101 ZJH 要交回的流程
    for (const GapNode& g : vecNodes) {                                        // 20261101 ZJH 逐个节点
        FlowNode n; n.strName = g.strName; n.strType = g.strType;              // 20261101 ZJH 名字与类型
        for (auto it = g.params.cbegin(); it != g.params.cend(); ++it) n.params.set(it.key(), it.value());   // 20261101 ZJH 参数
        if (!flow.nodes.isEmpty()) {                                           // 20261101 ZJH 不是第一个：从上一个连过来
            FlowEdge e; e.strFrom = flow.nodes.last().strName; e.strTo = g.strName;   // 20261101 ZJH 上一个 → 这一个
            flow.edges.push_back(e);                                           // 20261101 ZJH 收下这条线
        }
        flow.nodes.push_back(n);                                               // 20261101 ZJH 收下节点
    }
    return flow;   // 20261101 ZJH 交回
}

// 20261101 ZJH 报告里某节点那一条（找不到时状态记 Skipped、原因写「不在报告里」，断言会红得说得清）
static NodeReport gapReportOf(const RunReport& rep, const QString& strName) {
    for (const NodeReport& nr : rep.nodes) if (nr.strName == strName) return nr;   // 20261101 ZJH 找到就交回
    NodeReport nr; nr.strName = strName; nr.status = ToolStatus::Skipped; nr.strErr = QStringLiteral("不在报告里");   // 20261101 ZJH 没找到
    return nr;   // 20261101 ZJH 交回占位
}

// 20261101 ZJH 读一个标量的第一个值，键不在时交回 NaN——不能直接 [0]：Debug 版 Qt 对空列表取下标会弹断言框，测试进程静默挂住
static double gapFirst(const ResultTable& table, const QString& strKey) {
    const QVariantList lst = table.scalar(strKey);   // 20261101 ZJH 这个键的值
    return lst.isEmpty() ? std::numeric_limits<double>::quiet_NaN() : lst.first().toDouble();   // 20261101 ZJH 没有就 NaN
}

// 20261101 ZJH 跑一条链一轮，交回报告（结果表交给调用方看）
static RunReport gapRun(const Flow& flow, ResultTable& table) {
    FlowInstance inst;                                                         // 20261101 ZJH 实例
    QString strErr;                                                            // 20261101 ZJH 实例化失败的原因
    REQUIRE_MESSAGE(FlowEngine::instantiate(flow, gapRegistry(), inst, &strErr), strErr.toStdString());
    RunContext rc; rc.pTable = &table;                                         // 20261101 ZJH 上下文
    return FlowEngine::run(inst, rc);                                          // 20261101 ZJH 整条跑一轮
}

TEST_CASE("FlowEngine 20261101: 跟随基准的工具，上游基准提供者这一轮没出基准——不在错误位置量，按失败报真原因") {
    REQUIRE(HalconEngine::init(nullptr));                                      // 20261101 ZJH 基准是 HALCON 矩阵
    const QString kSrc = QStringLiteral("图像源"), kMatch = QStringLiteral("匹配"), kCal = QStringLiteral("卡尺");   // 20261101 ZJH 节点名
    const QString kSpy = QStringLiteral("Spy"), kShape = QStringLiteral("ShapeMatch"), kCaliper = QStringLiteral("Caliper");   // 20261101 ZJH 类型名
    const QString kCorner = QStringLiteral("FindCorner"), kMid = QStringLiteral("中间"), kVertex = QStringLiteral("顶点");     // 20261101 ZJH 其余名字

    SUBCASE("匹配失败：卡尺不跑、按失败报「上游「匹配」没出位置基准：<原因>」") {
        ResultTable table;                                                     // 20261101 ZJH 本轮结果表
        const RunReport rep = gapRun(gapChain({{kSrc, kSpy, {}}, {kMatch, kShape, {{"fail", true}}}, {kCal, kCaliper, {}}}), table);
        const NodeReport nr = gapReportOf(rep, kCal);                          // 20261101 ZJH 卡尺那一条
        INFO("卡尺：" << toolStatusName(nr.status) << " " << nr.strErr.toStdString());
        CHECK(nr.status == ToolStatus::Failed);                                // 20261101 ZJH 关键判据：按失败报（原来在原位照量）
        CHECK(nr.strErr.contains(QStringLiteral("上游「匹配」没出位置基准")));  // 20261101 ZJH 点名上游
        CHECK(nr.strErr.contains(QStringLiteral("spy fail")));                // 20261101 ZJH 带上上游自己的原因
        CHECK_FALSE(table.hasScalar(QStringLiteral("卡尺.baseTx")));           // 20261101 ZJH 关键判据：卡尺的算子没被调（没在错误位置量）
        CHECK_FALSE(rep.bOk);                                                  // 20261101 ZJH 本轮不是全部 Ok
    }

    SUBCASE("匹配跑成了但没出基准（没找到）：卡尺同样不量") {
        ResultTable table;                                                     // 20261101 ZJH 本轮结果表
        const RunReport rep = gapRun(gapChain({{kSrc, kSpy, {}}, {kMatch, kShape, {}}, {kCal, kCaliper, {}}}), table);   // 20261101 ZJH 匹配 Ok、不发基准
        CHECK(gapReportOf(rep, kMatch).status == ToolStatus::Ok);              // 20261101 ZJH 匹配自己 Ok（没找到是业务结果）
        const NodeReport nr = gapReportOf(rep, kCal);                          // 20261101 ZJH 卡尺那一条
        INFO("卡尺：" << toolStatusName(nr.status) << " " << nr.strErr.toStdString());
        CHECK(nr.status == ToolStatus::Failed);                                // 20261101 ZJH 不量
        CHECK(nr.strErr.contains(QStringLiteral("上游「匹配」没出位置基准")));  // 20261101 ZJH 点名上游
        CHECK_FALSE(table.hasScalar(QStringLiteral("卡尺.baseTx")));           // 20261101 ZJH 算子没被调
    }

    SUBCASE("中间隔着不跟随基准的节点：照样追到提供者；不跟随的那个照跑") {
        ResultTable table;                                                     // 20261101 ZJH 本轮结果表
        const RunReport rep = gapRun(gapChain({{kSrc, kSpy, {}}, {kMatch, kShape, {{"fail", true}}}, {kMid, kSpy, {}}, {kCal, kCaliper, {}}}), table);
        CHECK(gapReportOf(rep, kMid).status == ToolStatus::Ok);                // 20261101 ZJH 不跟随基准：不受影响
        const NodeReport nr = gapReportOf(rep, kCal);                          // 20261101 ZJH 卡尺那一条
        CHECK(nr.status == ToolStatus::Failed);                                // 20261101 ZJH 基准接力断在匹配：不量
        CHECK(nr.strErr.contains(QStringLiteral("上游「匹配」没出位置基准")));  // 20261101 ZJH 点名的是提供者，不是首前驱「中间」
    }

    SUBCASE("跟随且会发基准的节点被挡下：下游点名的仍是根因那个") {
        ResultTable table;                                                     // 20261101 ZJH 本轮结果表
        const RunReport rep = gapRun(gapChain({{kSrc, kSpy, {}}, {kMatch, kShape, {{"fail", true}}}, {kVertex, kCorner, {{"emitBase", true}}},
                                               {kCal, kCaliper, {}}}), table);
        CHECK(gapReportOf(rep, kVertex).status == ToolStatus::Failed);         // 20261101 ZJH 找顶点跟随基准：也不量
        const NodeReport nr = gapReportOf(rep, kCal);                          // 20261101 ZJH 卡尺那一条
        CHECK(nr.status == ToolStatus::Failed);                                // 20261101 ZJH 不量
        CHECK(nr.strErr.contains(QStringLiteral("上游「匹配」没出位置基准")));  // 20261101 ZJH 根因是匹配，不是被挡下的找顶点
    }

    SUBCASE("不受影响的几种：提供者发了基准、上游根本没有提供者、提供者停用、找顶点没开发基准") {
        {
            ResultTable table;                                                 // 20261101 ZJH 提供者发了基准：照常量、看到它的基准
            const RunReport rep = gapRun(gapChain({{kSrc, kSpy, {}}, {kMatch, kShape, {{"emitBase", true}}}, {kCal, kCaliper, {}}}), table);
            CHECK(gapReportOf(rep, kCal).status == ToolStatus::Ok);            // 20261101 ZJH 照常跑
            CHECK(gapFirst(table, QStringLiteral("卡尺.baseTx")) == doctest::Approx(5.0));   // 20261101 ZJH 看到匹配的基准
        }
        {
            ResultTable table;                                                 // 20261101 ZJH 上游只有图像源（不出基准）：照旧在原位量
            const RunReport rep = gapRun(gapChain({{kSrc, kSpy, {}}, {kCal, kCaliper, {}}}), table);
            CHECK(gapReportOf(rep, kCal).status == ToolStatus::Ok);            // 20261101 ZJH 照常跑
            CHECK(gapFirst(table, QStringLiteral("卡尺.baseTx")) == doctest::Approx(0.0));   // 20261101 ZJH 单位阵
        }
        {
            Flow flow = gapChain({{kSrc, kSpy, {}}, {kMatch, kShape, {{"fail", true}}}, {kCal, kCaliper, {}}});   // 20261101 ZJH 匹配会失败
            flow.node(kMatch)->bEnabled = false;                               // 20261101 ZJH 但用户把它勾掉了：停用的只接力，不算缺口
            ResultTable table;                                                 // 20261101 ZJH 本轮结果表
            const RunReport rep = gapRun(flow, table);
            CHECK(gapReportOf(rep, kCal).status == ToolStatus::Ok);            // 20261101 ZJH 照常跑
        }
        {
            ResultTable table;                                                 // 20261101 ZJH 找顶点没开发基准：它失败只是它自己的事，卡尺跟的仍是匹配
            const RunReport rep = gapRun(gapChain({{kSrc, kSpy, {}}, {kMatch, kShape, {{"emitBase", true}}}, {kVertex, kCorner, {{"fail", true}}},
                                                   {kCal, kCaliper, {}}}), table);
            CHECK(gapReportOf(rep, kVertex).status == ToolStatus::Failed);     // 20261101 ZJH 它自己失败
            CHECK(gapReportOf(rep, kCal).status == ToolStatus::Ok);            // 20261101 ZJH 卡尺照常跑
            CHECK(gapFirst(table, QStringLiteral("卡尺.baseTx")) == doctest::Approx(5.0));   // 20261101 ZJH 跟的是匹配的基准
        }
    }
}

