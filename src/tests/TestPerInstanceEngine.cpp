// 20260928 ZJH ⑤b P2 引擎逐个执行（设计 docs/superpowers/specs/2026-09-28-quartz-per-instance-inspection-design.md 修订 v2 R3–R7 / R14）：
// 区内节点对源找到的每一个各跑一遍、每一个用隔离的结果表、基准按发出者换成这一个的位姿、跑完按声明合并写回主表、报告合并成一条；
// 源没跑成 / 一个都没找到 → 区内「没有可测」；区不合法 → 不展开、源报配置错；停止 / 截止 / 单跑 / 运行到此落在区里的口径。
// 精确用例用两个假算子顶替真插件里的类型名（区按类型名认源与可逐个跑的类型，NodeRefs / InstanceRegions 的登记表写的是字面量），
// 末尾一条真形状匹配 + 真卡尺的三件图端到端
#include <doctest/doctest.h>
#include "BaseTransform.h"   // homToTuple / nanHomTuple：假源按真匹配的口径存逐个位姿
#include "CheckItem.h"
#include "Clock.h"           // 截止用例：nowUs
#include "DisplayPack.h"     // 20260928 ZJH ⑤b P3a：简报的个数与第一个不合格
#include "FlowEngine.h"
#include "Frame.h"
#include "InstanceRun.h"     // mergeInstanceReports（合并报告的纯函数）
#include "Overlay.h"         // 20260928 ZJH ⑤b P3a：假量测画真矩形、序号标签
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QDir>
#include <QThread>
#include <QUuid>
#include <HalconCpp.h>
#include <atomic>
#include <cmath>
#include <limits>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;

namespace quartz::tests {

namespace {
// 20260928 ZJH 假算子的参数规格（专家档、「测试」组；数值给宽范围，免得校验把测试值钳掉）
ParamSpec piSpec(const char* szKey, ParamType type, const QVariant& varDefault) {
    ParamSpec s;
    s.strKey = QLatin1String(szKey);
    s.strLabel = s.strKey;
    s.tier = ParamTier::Expert;
    s.strGroup = QStringLiteral("测试");
    s.type = type;
    s.varDefault = varDefault;
    if (type == ParamType::Int) { s.varMin = -1; s.varMax = 1000; }
    if (type == ParamType::Double) { s.varMin = -1e9; s.varMax = 1e9; }
    return s;
}
// 20260928 ZJH 标量字段声明
FieldDesc piField(const char* szName, int nType) {
    FieldDesc f;
    f.strName = QLatin1String(szName);
    f.strDisplay = f.strName;
    f.nType = nType;
    return f;
}
// 20260928 ZJH 列表字段声明（与 ToolHelpers::listField 同口径：nType 列表、bMultiRow 真、声明元素类型与轴）
FieldDesc piList(const char* szName, int nElemType, const char* szAxis) {
    FieldDesc f = piField(szName, QMetaType::QVariantList);
    f.bMultiRow = true;
    f.nElemType = nElemType;
    f.strAxis = QLatin1String(szAxis);
    return f;
}
}   // namespace

// 20260928 ZJH 假源：顶替「NccMatch」（逐个检测的源认类型名）。找到 n 个：第 k 个（0 起）在 (100·(k+1), 10·(k+1))，
// 位姿是纯平移同一个量——区内节点看到的基准行平移就是 100·(k+1)，一眼认得出是第几个
class PiFakeSource : public ITool {
public:
    QString typeName() const override { return QStringLiteral("NccMatch"); }
    QString displayName() const override { return QStringLiteral("假源"); }
    QString category() const override { return QStringLiteral("定位"); }
    const QVector<ParamSpec>& paramSpecs() const override {
        static const QVector<ParamSpec> s_vec = {piSpec("perInstance", ParamType::Bool, false), piSpec("n", ParamType::Int, 3),
                                                 piSpec("nanAt", ParamType::Int, -1), piSpec("okWhenEmpty", ParamType::Bool, false),
                                                 piSpec("fail", ParamType::Bool, false)};
        return s_vec;
    }
    QVector<FieldDesc> outputFields() const override {
        return {piField("base", QMetaType::UnknownType), piField("row", QMetaType::Double), piField("col", QMetaType::Double),
                piField("angle", QMetaType::Double), piField("score", QMetaType::Double), piField("count", QMetaType::Int),
                piField("found", QMetaType::Bool), piList("rows", QMetaType::Double, "instance"), piList("cols", QMetaType::Double, "instance"),
                piList("angles", QMetaType::Double, "instance"), piList("scores", QMetaType::Double, "instance"),
                piList("bases", QMetaType::QVariantList, "instance"), piField("ok", QMetaType::Bool),
                piList("items", QMetaType::QVariantMap, ""), piList("overlay", QMetaType::QVariantMap, "")};
    }
    bool applyParams(const ParamSet& params, QString* pErr) override {
        ParamSet checked = params;
        if (!ParamSet::validate(paramSpecs(), checked, pErr)) return false;
        m_nCount = checked.value("n").toInt();
        m_nNanAt = checked.value("nanAt").toInt();
        m_bOkWhenEmpty = checked.value("okWhenEmpty").toBool();
        m_bFail = checked.value("fail").toBool();
        return true;
    }
    ToolStatus run(ToolContext& ctx) override {
        if (m_bFail) {   // 源自己没跑成：什么都不写
            ctx.strError = QStringLiteral("假源失败");
            return ToolStatus::Failed;
        }
        ResultTable& t = ctx.table();
        const double dNaN = std::numeric_limits<double>::quiet_NaN();
        QVariantList rows, cols, angles, scores, bases;
        for (int k = 0; k < m_nCount; ++k) {
            const double dTx = 100.0 * (k + 1);   // 行平移
            const double dTy = 10.0 * (k + 1);    // 列平移
            HHomMat2D hom;
            hom.HomMat2dIdentity();
            hom = hom.HomMat2dTranslate(dTx, dTy);
            const bool bNan = k == m_nNanAt;      // 这一个的位姿算不出来（形变透视档 w≈0 那种）
            rows << (bNan ? dNaN : dTx);
            cols << (bNan ? dNaN : dTy);
            angles << 0.0;
            scores << 0.9 - 0.1 * k;
            bases.push_back(QVariant(bNan ? nanHomTuple() : homToTuple(hom)));   // push_back 单个元素：<< 一个列表会把六个数摊平
        }
        t.setScalar(ctx.strNode, "rows", rows);
        t.setScalar(ctx.strNode, "cols", cols);
        t.setScalar(ctx.strNode, "angles", angles);
        t.setScalar(ctx.strNode, "scores", scores);
        t.setScalar(ctx.strNode, "bases", bases);
        if (m_nCount > 0) {   // 标量 = 第 1 个（⑤a 约定）
            t.setScalar(ctx.strNode, "row", {rows[0]});
            t.setScalar(ctx.strNode, "col", {cols[0]});
            t.setScalar(ctx.strNode, "angle", {angles[0]});
            t.setScalar(ctx.strNode, "score", {scores[0]});
            if (m_nNanAt != 0) t.setFrameMat(ctx.strNode, "base", homFromTuple(bases[0].toList()));
        }
        t.setScalar(ctx.strNode, "count", {m_nCount});
        t.setScalar(ctx.strNode, "found", {m_nCount > 0});
        t.setScalar(ctx.strNode, "ok", {m_nCount > 0 || m_bOkWhenEmpty});   // 没找到 = 不通过；okWhenEmpty 模拟「个数下限 0」
        t.setScalar(ctx.strNode, "items", {});
        t.setScalar(ctx.strNode, "overlay", {});
        return ToolStatus::Ok;
    }
    void save(QJsonObject&) const override {}
    void load(const QJsonObject&) override {}
private:
    int  m_nCount = 3;
    int  m_nNanAt = -1;
    bool m_bOkWhenEmpty = false;
    bool m_bFail = false;
};

// 20260928 ZJH 假量测：顶替「Caliper」（无条件跟随基准、可逐个跑）。看到的基准行平移记为 tx（第 k 个 = 100·(k+1)），
// value = tx + 1；有轴列表 hits / hitScores（轴 hit，第 k 个出 k+1 个）；无轴载荷 profile；一条检查项「宽度」；按参数在某一个上失败 / 不写 ok / 睡 / 停
class PiFakeMeasure : public ITool {
public:
    static inline std::atomic<int> s_nRuns{0};   // 真跑的次数（单跑用例看区内祖先有没有重跑）
    QString typeName() const override { return QStringLiteral("Caliper"); }
    QString displayName() const override { return QStringLiteral("假量测"); }
    QString category() const override { return QStringLiteral("测量"); }
    const QVector<ParamSpec>& paramSpecs() const override {
        static const QVector<ParamSpec> s_vec = {
            piSpec("failTx", ParamType::Double, -1.0), piSpec("failTx2", ParamType::Double, -1.0), piSpec("noOkTx", ParamType::Double, -1.0),
            piSpec("stopTx", ParamType::Double, -1.0), piSpec("sleepMs", ParamType::Int, 0), piSpec("srcNode", ParamType::Text, QString()),
            piSpec("emitBase", ParamType::Bool, false), piSpec("maxValue", ParamType::Double, 1e9), piSpec("shortTx", ParamType::Double, -1.0)};
        return s_vec;
    }
    QVector<FieldDesc> outputFields() const override {
        return {piField("value", QMetaType::Double), piField("tx", QMetaType::Double), piField("label", QMetaType::QString),
                piField("srcRow", QMetaType::Double), piField("base", QMetaType::UnknownType),
                piList("hits", QMetaType::Double, "hit"), piList("hitScores", QMetaType::Double, "hit"), piList("profile", QMetaType::Double, ""),
                piField("ok", QMetaType::Bool), piList("items", QMetaType::QVariantMap, ""), piList("overlay", QMetaType::QVariantMap, "")};
    }
    bool applyParams(const ParamSet& params, QString* pErr) override {
        ParamSet checked = params;
        if (!ParamSet::validate(paramSpecs(), checked, pErr)) return false;
        m_dFailTx = checked.value("failTx").toDouble();
        m_dFailTx2 = checked.value("failTx2").toDouble();
        m_dNoOkTx = checked.value("noOkTx").toDouble();
        m_dStopTx = checked.value("stopTx").toDouble();
        m_nSleepMs = checked.value("sleepMs").toInt();
        m_strSrc = checked.value("srcNode").toString();
        m_bEmitBase = checked.value("emitBase").toBool();
        m_dMaxValue = checked.value("maxValue").toDouble();
        m_dShortTx = checked.value("shortTx").toDouble();
        return true;
    }
    ToolStatus run(ToolContext& ctx) override {
        ++s_nRuns;
        ResultTable& t = ctx.table();
        const QString& n = ctx.strNode;
        const double dTx = ctx.hoBase.ConvertToTuple()[2].D();   // 看到的基准的行平移
        if (m_nSleepMs > 0) QThread::msleep(static_cast<unsigned long>(m_nSleepMs));
        if (dTx == m_dStopTx && ctx.pRun->pStop) ctx.pRun->pStop->store(true);   // 模拟这一个跑着时用户按了停止
        if (dTx == m_dFailTx || dTx == m_dFailTx2) {
            ctx.strError = QStringLiteral("量不到边对");
            return ToolStatus::Failed;   // 什么都不写：写回要给这一个占位
        }
        t.setScalar(n, "tx", {dTx});
        t.setScalar(n, "value", {dTx + 1.0});
        t.setScalar(n, "label", {QString::number(dTx)});
        if (!m_strSrc.isEmpty()) t.setScalar(n, "srcRow", t.scalar(ResultTable::keyOf(m_strSrc, QStringLiteral("row"))));
        QVariantList hits, hitScores;
        for (int j = 0; j < static_cast<int>(dTx / 100.0); ++j) {   // 第 k 个出 k+1 个
            hits << dTx + j;
            hitScores << 0.5;
        }
        if (dTx == m_dShortTx && !hitScores.isEmpty()) hitScores.removeLast();   // 同轴两条列表这一个不等长（写回要补齐）
        t.setScalar(n, "hits", hits);
        t.setScalar(n, "hitScores", hitScores);
        t.setScalar(n, "profile", {dTx, dTx});
        if (m_bEmitBase) t.setFrameMat(n, "base", ctx.hoBase.HomMat2dTranslate(1.0, 0.0));   // 区内自己发基准：在收到的基准上再挪 1 行
        if (dTx != m_dNoOkTx) {
            CheckItem item;
            item.strName = QStringLiteral("宽度");
            item.strSource = ResultTable::keyOf(n, QStringLiteral("value"));
            item.dValue = dTx + 1.0;
            item.dMin = 0.0;
            item.dMax = m_dMaxValue;
            item.bOk = CheckItem::inRange(item.dValue, item.dMin, item.dMax);
            t.setScalar(n, "items", checkItemsToList({item}));
            t.setScalar(n, "ok", {item.bOk});
        }
        // 20260928 ZJH ⑤b P3a：画一个真矩形（列 20..40、行 tx..tx+10），序号标签放在它的外框左上 (20, tx)
        OverlayItem box;
        box.kind = OverlayKind::Rect;
        box.color = OverlayColor::Ok;
        box.pts = {QPointF(20.0, dTx), QPointF(40.0, dTx), QPointF(40.0, dTx + 10.0), QPointF(20.0, dTx + 10.0)};   // x = 列、y = 行
        t.setScalar(n, "overlay", overlaysToList({box}));
        return ToolStatus::Ok;
    }
    void save(QJsonObject&) const override {}
    void load(const QJsonObject&) override {}
private:
    double  m_dFailTx = -1.0;
    double  m_dFailTx2 = -1.0;
    double  m_dNoOkTx = -1.0;
    double  m_dStopTx = -1.0;
    int     m_nSleepMs = 0;
    QString m_strSrc;
    bool    m_bEmitBase = false;
    double  m_dMaxValue = 1e9;
    double  m_dShortTx = -1.0;
};

// 20260928 ZJH 不认的类型（没登记可不可以逐个跑）：不进区、只跑一次；把看到的基准行平移记下来（区后面主表上的基准接力）
class PiSpy : public ITool {
public:
    QString typeName() const override { return QStringLiteral("PiSpy"); }
    QString displayName() const override { return QStringLiteral("侦察"); }
    QString category() const override { return QStringLiteral("输出"); }
    const QVector<ParamSpec>& paramSpecs() const override {
        static const QVector<ParamSpec> s_vec;
        return s_vec;
    }
    QVector<FieldDesc> outputFields() const override { return {piField("baseTx", QMetaType::Double)}; }
    bool applyParams(const ParamSet&, QString*) override { return true; }
    ToolStatus run(ToolContext& ctx) override {
        ctx.table().setScalar(ctx.strNode, "baseTx", {ctx.hoBase.ConvertToTuple()[2].D()});
        return ToolStatus::Ok;
    }
    void save(QJsonObject&) const override {}
    void load(const QJsonObject&) override {}
};

}   // namespace quartz::tests

namespace {
using quartz::tests::PiFakeMeasure;
using quartz::tests::PiFakeSource;
using quartz::tests::PiSpy;

// 20260928 ZJH 真插件全部加载（条件 / 预处理 / 判定要真的），再把 NccMatch / Caliper 换成假算子
void loadWithFakes(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    registry.unregisterTool(QStringLiteral("NccMatch"));
    registry.unregisterTool(QStringLiteral("Caliper"));
    QString strErr;
    REQUIRE_MESSAGE(registry.registerTool(QStringLiteral("NccMatch"), [] { return std::unique_ptr<ITool>(new PiFakeSource); }, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(registry.registerTool(QStringLiteral("Caliper"), [] { return std::unique_ptr<ITool>(new PiFakeMeasure); }, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(registry.registerTool(QStringLiteral("PiSpy"), [] { return std::unique_ptr<ITool>(new PiSpy); }, &strErr), strErr.toStdString());
}

FlowNode piNode(const QString& strName, const char* szType, const QVariantMap& mapParams = {}, bool bEnabled = true) {
    FlowNode n;
    n.strName = strName;
    n.strType = QLatin1String(szType);
    n.bEnabled = bEnabled;
    for (auto it = mapParams.cbegin(); it != mapParams.cend(); ++it) n.params.set(it.key(), it.value());
    return n;
}

Flow piFlow(const QVector<FlowNode>& vecNodes, const QVector<QPair<QString, QString>>& vecEdges) {
    Flow f;
    f.nodes = vecNodes;
    for (const auto& e : vecEdges) {
        FlowEdge fe;
        fe.strFrom = e.first;
        fe.strTo = e.second;
        f.edges.push_back(fe);
    }
    return f;
}

void piInstantiate(const Flow& flow, const ToolRegistry& registry, FlowInstance& inst) {
    QString strErr;
    REQUIRE_MESSAGE(FlowEngine::instantiate(flow, registry, inst, &strErr), strErr.toStdString());
}

RunReport piRun(FlowInstance& inst, ResultTable& table, const QString& strStopAfter = QString(), const QString& strOnly = QString(),
                std::atomic_bool* pStop = nullptr, qint64 nDeadlineUs = 0) {
    RunContext rc;
    rc.frame = std::make_shared<Frame>();
    rc.pTable = &table;
    rc.pStop = pStop;
    rc.nDeadlineUs = nDeadlineUs;
    return FlowEngine::run(inst, rc, strStopAfter, strOnly);
}

const NodeReport* piReport(const RunReport& rep, const QString& strName) {
    for (const NodeReport& nr : rep.nodes) {
        if (nr.strName == strName) return &nr;
    }
    return nullptr;
}

QStringList piNames(const RunReport& rep) {
    QStringList lst;
    for (const NodeReport& nr : rep.nodes) lst << nr.strName;
    return lst;
}

QVector<double> piNums(const QVariantList& lst) {
    QVector<double> vec;
    for (const QVariant& v : lst) vec << v.toDouble();
    return vec;
}

bool piIsNan(const QVariant& v) { return v.isValid() && std::isnan(v.toDouble()); }

// 20260928 ZJH 与 TestShapeMatchMulti 同一份合成件：200×200 暗底（30），中央 60×40 亮矩形 + 右上角亮圆打破旋转对称
HImage piSynthPart() {
    HImage img;
    img.GenImageConst("byte", 200, 200);
    img = img.ScaleImage(0.0, 30.0);
    HRegion rect;
    rect.GenRectangle1(80.0, 70.0, 119.0, 129.0);
    HRegion dot;
    dot.GenCircle(70.0, 140.0, 8.0);
    return img.PaintRegion(rect, 220.0, "fill").PaintRegion(dot, 220.0, "fill");
}
// 20260928 ZJH 三件：原点分别在 (100,110)、(250,110)、(100,260)
HImage piThreeParts() {
    HImage img;
    img.GenImageConst("byte", 400, 400);
    img = img.ScaleImage(0.0, 30.0);
    const double offs[3][2] = {{0.0, 0.0}, {150.0, 0.0}, {0.0, 150.0}};
    for (const auto& o : offs) {
        HRegion rect;
        rect.GenRectangle1(80.0 + o[0], 70.0 + o[1], 119.0 + o[0], 129.0 + o[1]);
        HRegion dot;
        dot.GenCircle(70.0 + o[0], 140.0 + o[1], 8.0);
        img = img.PaintRegion(rect, 220.0, "fill").PaintRegion(dot, 220.0, "fill");
    }
    return img;
}
}   // namespace

TEST_CASE("⑤b 引擎: 源找到 3 个 → 区内节点各跑一遍；标量成逐个列表、有轴列表接起来并记段长、无轴载荷留一个、ok 单值 + oks、检查项盖序号、报告一条") {
    ToolRegistry registry;
    loadWithFakes(registry);
    FlowInstance inst;
    piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}}), piNode("卡尺", "Caliper")}, {{"源", "卡尺"}}), registry, inst);
    ResultTable t;
    const RunReport rep = piRun(inst, t);
    REQUIRE(rep.nodes.size() == 2);   // 区内节点只出一条合并的报告
    CHECK(rep.nodes[1].strName == QStringLiteral("卡尺"));
    CHECK(rep.nodes[1].status == ToolStatus::Ok);
    CHECK(rep.nodes[1].strErr.isEmpty());
    CHECK(rep.bOk);
    CHECK(piNums(t.scalar("卡尺.tx")) == QVector<double>{100, 200, 300});   // 每一个看到的是自己的位姿
    CHECK(piNums(t.scalar("卡尺.value")) == QVector<double>{101, 201, 301});
    CHECK(t.scalar("卡尺.label") == QVariantList{QStringLiteral("100"), QStringLiteral("200"), QStringLiteral("300")});
    CHECK(piNums(t.scalar("卡尺.hits")) == QVector<double>{100, 200, 201, 300, 301, 302});
    CHECK(t.scalar("卡尺.hitScores").size() == 6);
    CHECK(piNums(t.scalar("卡尺.seg_hit")) == QVector<double>{1, 2, 3});   // 各个在 hit 轴上的段长
    CHECK(piNums(t.scalar("卡尺.profile")) == QVector<double>{100, 100});   // 无轴载荷不拼：都合格时留第 1 个
    CHECK(piNums(t.scalar("卡尺.payloadInst")) == QVector<double>{0});
    CHECK(t.scalar("卡尺.ok") == QVariantList{true});   // ok 保持单值（Ruling ⑤b-h）
    CHECK(t.scalar("卡尺.oks") == QVariantList{true, true, true});
    const QVariantList items = t.scalar("卡尺.items");
    REQUIRE(items.size() == 3);
    for (int k = 0; k < 3; ++k) {
        CHECK(items[k].toMap().value(QStringLiteral("inst")).toInt() == k);   // 引擎盖的序号（0 起）
        CHECK(items[k].toMap().value(QStringLiteral("value")).toDouble() == 100.0 * (k + 1) + 1.0);
    }
    CHECK(t.scalar("卡尺.overlay").size() == 6);   // 3 个矩形 + 3 个序号标签（P3a）
    CHECK_FALSE(t.hasScalar("卡尺.skipped"));
    // 源自己不动：标量仍是第 1 个、逐个列表仍是 3 个（视图只写在每一个的隔离表里）
    CHECK(piNums(t.scalar("源.row")) == QVector<double>{100});
    CHECK(t.scalar("源.rows").size() == 3);
}

TEST_CASE("⑤b 引擎: 没开逐个检测 → 与今天一样只量第 1 个（标量单值、没有 oks、没有段长）") {
    ToolRegistry registry;
    loadWithFakes(registry);
    FlowInstance inst;
    piInstantiate(piFlow({piNode("源", "NccMatch"), piNode("卡尺", "Caliper")}, {{"源", "卡尺"}}), registry, inst);
    ResultTable t;
    const RunReport rep = piRun(inst, t);
    CHECK(piNames(rep) == QStringList{QStringLiteral("源"), QStringLiteral("卡尺")});
    CHECK(piNums(t.scalar("卡尺.tx")) == QVector<double>{100});
    CHECK_FALSE(t.hasScalar("卡尺.oks"));
    CHECK_FALSE(t.hasScalar("卡尺.seg_hit"));
    CHECK_FALSE(t.hasScalar("卡尺.payloadInst"));
}

TEST_CASE("⑤b 引擎 R5: 区内按节点名读源的 row，拿到的是这一个的（第 i 个视图）") {
    ToolRegistry registry;
    loadWithFakes(registry);
    FlowInstance inst;
    piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}}), piNode("卡尺", "Caliper", {{"srcNode", QStringLiteral("源")}})},
                         {{"源", "卡尺"}}), registry, inst);
    ResultTable t;
    piRun(inst, t);
    CHECK(piNums(t.scalar("卡尺.srcRow")) == QVector<double>{100, 200, 300});
}

TEST_CASE("⑤b 引擎 R7: #2、#3 失败 → 合并成一条 Failed「#2 量不到边对；另有 1 个出错」、ok=false、oks 逐个、数值占位 NaN、文本占位无效、补 NaN 检查项") {
    ToolRegistry registry;
    loadWithFakes(registry);
    FlowInstance inst;
    piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}}), piNode("卡尺", "Caliper", {{"failTx", 200.0}, {"failTx2", 300.0}})},
                         {{"源", "卡尺"}}), registry, inst);
    ResultTable t;
    const RunReport rep = piRun(inst, t);
    const NodeReport* p = piReport(rep, QStringLiteral("卡尺"));
    REQUIRE(p);
    CHECK(p->status == ToolStatus::Failed);
    CHECK(p->strErr == QStringLiteral("#2 量不到边对；另有 1 个出错"));
    CHECK_FALSE(rep.bOk);
    const QVariantList value = t.scalar("卡尺.value");
    REQUIRE(value.size() == 3);
    CHECK(value[0].toDouble() == 101.0);
    CHECK(piIsNan(value[1]));   // 有件但没量到 → NaN（判不合格并点名 #k）
    CHECK(piIsNan(value[2]));
    const QVariantList label = t.scalar("卡尺.label");
    REQUIRE(label.size() == 3);
    CHECK(label[0].toString() == QStringLiteral("100"));
    CHECK_FALSE(label[1].isValid());   // 文本不用空串当占位
    CHECK_FALSE(label[2].isValid());
    CHECK(t.scalar("卡尺.ok") == QVariantList{false});
    CHECK(t.scalar("卡尺.oks") == QVariantList{true, false, false});
    CHECK(piNums(t.scalar("卡尺.seg_hit")) == QVector<double>{1, 0, 0});
    const QVariantList items = t.scalar("卡尺.items");
    REQUIRE(items.size() == 3);   // 没跑成的个按同节点出过的（名, 来源）补 NaN 项，表与 SPC 不静默缺行
    const QVariantMap it1 = items[1].toMap();
    CHECK(it1.value(QStringLiteral("inst")).toInt() == 1);
    CHECK(it1.value(QStringLiteral("name")).toString() == QStringLiteral("宽度"));
    CHECK(it1.value(QStringLiteral("source")).toString() == QStringLiteral("卡尺.value"));
    CHECK(std::isnan(it1.value(QStringLiteral("value")).toDouble()));
    CHECK_FALSE(it1.value(QStringLiteral("ok")).toBool());
    CHECK(it1.value(QStringLiteral("note")).toString() == QStringLiteral("量不到边对"));
    CHECK(items[2].toMap().value(QStringLiteral("inst")).toInt() == 2);
    // 不合格的个没出载荷：退回第一个有载荷的
    CHECK(piNums(t.scalar("卡尺.profile")) == QVector<double>{100, 100});
    CHECK(piNums(t.scalar("卡尺.payloadInst")) == QVector<double>{0});
}

TEST_CASE("⑤b 引擎 R7: 某一个跑成却没写 ok → ok=false（缺了算假）、不补检查项；无轴载荷优先留第一个不合格的") {
    ToolRegistry registry;
    loadWithFakes(registry);
    FlowInstance inst;
    piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}}), piNode("卡尺", "Caliper", {{"noOkTx", 200.0}, {"maxValue", 250.0}})},
                         {{"源", "卡尺"}}), registry, inst);
    ResultTable t;
    const RunReport rep = piRun(inst, t);
    const NodeReport* p = piReport(rep, QStringLiteral("卡尺"));
    REQUIRE(p);
    CHECK(p->status == ToolStatus::Ok);
    CHECK(t.scalar("卡尺.ok") == QVariantList{false});
    CHECK(t.scalar("卡尺.oks") == QVariantList{true, false, false});   // #2 没写 ok（缺了算假）、#3 超上限
    CHECK(t.scalar("卡尺.items").size() == 2);   // #2 跑成了只是没出项：不替它补（Ruling ⑤b-w）
    CHECK(piNums(t.scalar("卡尺.profile")) == QVector<double>{200, 200});
    CHECK(piNums(t.scalar("卡尺.payloadInst")) == QVector<double>{1});
}

TEST_CASE("⑤b 引擎 R6: 源一个都没找到 → 区内「没有可测」（跳过、标记 {noinstance, 源}、不写 ok 与字段）；判定只判区内的项 → 没有可判的项判 NG") {
    ToolRegistry registry;
    loadWithFakes(registry);
    const QVariantMap mapJudge{{"useNodes", QStringLiteral("卡尺")}, {"rule1Agg", QStringLiteral("all")}, {"rule1Left", QStringLiteral("卡尺.value")},
                               {"rule1Min", 0.0}, {"rule1Max", 1000.0}};
    SUBCASE("源自己已 NG（没找到）：判定不另写原因——一个根因一行红") {
        FlowInstance inst;
        piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}, {"n", 0}}), piNode("卡尺", "Caliper"), piNode("判定", "Judge", mapJudge)},
                             {{"源", "卡尺"}, {"卡尺", "判定"}}), registry, inst);
        ResultTable t;
        const RunReport rep = piRun(inst, t);
        const NodeReport* p = piReport(rep, QStringLiteral("卡尺"));
        REQUIRE(p);
        CHECK(p->status == ToolStatus::Skipped);
        CHECK(p->skipReason == SkipReason::NoInstance);
        CHECK(p->strErr == QStringLiteral("没有可测：「源」一个都没找到"));
        CHECK(t.scalar("卡尺.skipped") == QVariantList{QStringLiteral("noinstance"), QStringLiteral("源")});
        CHECK_FALSE(t.hasScalar("卡尺.ok"));
        CHECK_FALSE(t.hasScalar("卡尺.value"));
        CHECK(t.scalar("判定.ok") == QVariantList{false});
        const NodeReport* pJ = piReport(rep, QStringLiteral("判定"));
        REQUIRE(pJ);
        CHECK(pJ->strErr.isEmpty());
    }
    SUBCASE("源放行空盘（个数下限 0）：判定点名源") {
        FlowInstance inst;
        piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}, {"n", 0}, {"okWhenEmpty", true}}), piNode("卡尺", "Caliper"),
                              piNode("判定", "Judge", mapJudge)},
                             {{"源", "卡尺"}, {"卡尺", "判定"}}), registry, inst);
        ResultTable t;
        const RunReport rep = piRun(inst, t);
        CHECK(t.scalar("判定.ok") == QVariantList{false});
        const NodeReport* pJ = piReport(rep, QStringLiteral("判定"));
        REQUIRE(pJ);
        CHECK(pJ->strErr == QStringLiteral("逐个检测的「源」一个都没找到，没有可判的项"));
    }
    SUBCASE("源没跑成：区内没有可测，原因说没跑成（失败）") {
        FlowInstance inst;
        piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}, {"fail", true}}), piNode("卡尺", "Caliper")}, {{"源", "卡尺"}}), registry, inst);
        ResultTable t;
        const RunReport rep = piRun(inst, t);
        const NodeReport* p = piReport(rep, QStringLiteral("卡尺"));
        REQUIRE(p);
        CHECK(p->skipReason == SkipReason::NoInstance);
        CHECK(p->strErr == QStringLiteral("没有可测：「源」没跑成（失败）"));
    }
}

TEST_CASE("⑤b 引擎 R4: 基准按发出者换——源与区之间隔着不发基准的区外节点（恒放行的条件、不跟随的预处理、停用的预处理），区内每一个仍拿到自己的位姿") {
    ToolRegistry registry;
    loadWithFakes(registry);
    const auto check = [&registry](const FlowNode& mid) {
        FlowInstance inst;
        piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}}), mid, piNode("卡尺", "Caliper")},
                             {{"源", mid.strName}, {mid.strName, "卡尺"}}), registry, inst);
        ResultTable t;
        HImage img;
        img.GenImageConst("byte", 64, 64);
        t.setImage("图像源", "image", img);   // 预处理读它
        const RunReport rep = piRun(inst, t);
        INFO(mid.strName.toStdString() << (mid.bEnabled ? "" : "（停用）"));
        CHECK(piNums(t.scalar("卡尺.tx")) == QVector<double>{100, 200, 300});
        const NodeReport* p = piReport(rep, QStringLiteral("卡尺"));
        REQUIRE(p);
        CHECK(p->status == ToolStatus::Ok);
    };
    check(piNode("条件", "Condition", {{"op", QStringLiteral("always")}}));
    check(piNode("预处理", "Preprocess"));
    check(piNode("预处理", "Preprocess", {}, false));
}

TEST_CASE("⑤b 引擎 R4: 区内自己发基准的节点照常成为新发出者，它后面的区内节点用它发的") {
    ToolRegistry registry;
    loadWithFakes(registry);
    FlowInstance inst;
    piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}}), piNode("卡尺A", "Caliper", {{"emitBase", true}}), piNode("卡尺B", "Caliper")},
                         {{"源", "卡尺A"}, {"卡尺A", "卡尺B"}}), registry, inst);
    ResultTable t;
    piRun(inst, t);
    CHECK(piNums(t.scalar("卡尺B.tx")) == QVector<double>{101, 201, 301});
    CHECK_FALSE(t.hasFrameMat("卡尺A.base"));   // 逐个的坐标系不写回主表
}

TEST_CASE("⑤b 引擎 R2: 区有错（源与区之间的条件读源的逐个字段）→ 本轮不展开、区内照今天跑一遍、源报配置错「逐个检测没生效」") {
    ToolRegistry registry;
    loadWithFakes(registry);
    FlowInstance inst;
    piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}}),
                          piNode("条件", "Condition", {{"op", QStringLiteral("isTrue")}, {"source", QStringLiteral("源.score")}}), piNode("卡尺", "Caliper")},
                         {{"源", "条件"}, {"条件", "卡尺"}}), registry, inst);
    ResultTable t;
    const RunReport rep = piRun(inst, t);
    const NodeReport* pS = piReport(rep, QStringLiteral("源"));
    REQUIRE(pS);
    CHECK(pS->status == ToolStatus::ConfigError);
    CHECK(pS->strErr.startsWith(QStringLiteral("逐个检测没生效：")));
    CHECK(pS->strErr.endsWith(QStringLiteral("（见节点体检）")));
    CHECK_FALSE(rep.bOk);
    CHECK(piNums(t.scalar("卡尺.tx")) == QVector<double>{100});   // 没展开：只量第 1 个，与今天相同
    const NodeReport* pC = piReport(rep, QStringLiteral("卡尺"));
    REQUIRE(pC);
    CHECK(pC->status == ToolStatus::Ok);
}

TEST_CASE("⑤b 引擎: 第 2 个跑着时按了停止 → 整轮中止、区不写回、报告到中止处") {
    ToolRegistry registry;
    loadWithFakes(registry);
    FlowInstance inst;
    piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}}), piNode("卡尺A", "Caliper", {{"stopTx", 200.0}}), piNode("卡尺B", "Caliper")},
                         {{"源", "卡尺A"}, {"卡尺A", "卡尺B"}}), registry, inst);
    ResultTable t;
    std::atomic_bool bStop{false};
    const RunReport rep = piRun(inst, t, QString(), QString(), &bStop);
    CHECK(rep.bAborted);
    CHECK_FALSE(rep.bOk);
    REQUIRE(piNames(rep) == QStringList{QStringLiteral("源"), QStringLiteral("卡尺A"), QStringLiteral("卡尺B")});
    CHECK(rep.nodes[1].status == ToolStatus::Ok);        // 卡尺A 跑过的两个都 Ok
    CHECK(rep.nodes[1].nInstances == 2);                 // 20260928 ZJH ⑤b P3a：中止前跑了两个
    CHECK(rep.nodes[2].status == ToolStatus::Aborted);   // 卡尺B 在第 2 个上撞到停止
    CHECK_FALSE(t.hasScalar("卡尺A.value"));             // 区不写回
    CHECK_FALSE(t.hasScalar("卡尺B.value"));
}

TEST_CASE("⑤b 引擎: 截止在第 1 个跑完之后到点 → 第 2、3 个记超时（中文原因）、数值占位、ok=false") {
    ToolRegistry registry;
    loadWithFakes(registry);
    FlowInstance inst;
    piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}}), piNode("卡尺", "Caliper", {{"sleepMs", 80}})}, {{"源", "卡尺"}}), registry, inst);
    ResultTable t;
    const RunReport rep = piRun(inst, t, QString(), QString(), nullptr, quartz::foundation::nowUs() + 40000);
    const NodeReport* p = piReport(rep, QStringLiteral("卡尺"));
    REQUIRE(p);
    CHECK(p->status == ToolStatus::Timeout);
    CHECK(p->strErr == QStringLiteral("#2 超时（工位截止时间已过）；另有 1 个出错"));
    const QVariantList value = t.scalar("卡尺.value");
    REQUIRE(value.size() == 3);
    CHECK(value[0].toDouble() == 101.0);
    CHECK(piIsNan(value[1]));
    CHECK(piIsNan(value[2]));
    CHECK(t.scalar("卡尺.ok") == QVariantList{false});
    CHECK(t.scalar("卡尺.oks") == QVariantList{true, false, false});
}

TEST_CASE("⑤b 引擎 R5: 位姿无效的个 → 区内记 Failed「位姿无效」、不跑；其余个照跑") {
    ToolRegistry registry;
    loadWithFakes(registry);
    FlowInstance inst;
    piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}, {"nanAt", 1}}), piNode("卡尺", "Caliper")}, {{"源", "卡尺"}}), registry, inst);
    ResultTable t;
    const int nRunsBefore = PiFakeMeasure::s_nRuns;
    const RunReport rep = piRun(inst, t);
    CHECK(PiFakeMeasure::s_nRuns - nRunsBefore == 2);   // 位姿无效的那一个不跑
    const NodeReport* p = piReport(rep, QStringLiteral("卡尺"));
    REQUIRE(p);
    CHECK(p->status == ToolStatus::Failed);
    CHECK(p->strErr.startsWith(QStringLiteral("#2 位姿无效")));
    const QVariantList value = t.scalar("卡尺.value");
    REQUIRE(value.size() == 3);
    CHECK(value[0].toDouble() == 101.0);
    CHECK(piIsNan(value[1]));
    CHECK(value[2].toDouble() == 301.0);
    CHECK(t.scalar("卡尺.oks") == QVariantList{true, false, true});
}

TEST_CASE("⑤b 引擎: 运行到此停在区内 → 每一个跑到它为止，它后面的不跑也不进报告") {
    ToolRegistry registry;
    loadWithFakes(registry);
    FlowInstance inst;
    piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}}), piNode("卡尺A", "Caliper"), piNode("卡尺B", "Caliper")},
                         {{"源", "卡尺A"}, {"卡尺A", "卡尺B"}}), registry, inst);
    ResultTable t;
    const RunReport rep = piRun(inst, t, QStringLiteral("卡尺A"));
    CHECK(piNames(rep) == QStringList{QStringLiteral("源"), QStringLiteral("卡尺A")});
    CHECK_FALSE(rep.bAborted);
    CHECK(piNums(t.scalar("卡尺A.value")) == QVector<double>{101, 201, 301});
    CHECK_FALSE(t.hasScalar("卡尺B.value"));
}

TEST_CASE("⑤b 引擎 R14: 单跑区内的目标 → 只重跑区内它的祖先 + 它，区内别的节点与上游沿用上次") {
    ToolRegistry registry;
    loadWithFakes(registry);
    FlowInstance inst;
    // 卡尺0 与卡尺A 同层、名字小的先出：执行顺序固定为 源、卡尺0、卡尺A、卡尺B
    piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}}), piNode("卡尺0", "Caliper"), piNode("卡尺A", "Caliper", {{"emitBase", true}}),
                          piNode("卡尺B", "Caliper")},
                         {{"源", "卡尺0"}, {"源", "卡尺A"}, {"卡尺A", "卡尺B"}}), registry, inst);
    ResultTable t;
    piRun(inst, t);
    REQUIRE(piNums(t.scalar("卡尺B.tx")) == QVector<double>{101, 201, 301});
    ResultTable t2 = t;   // 单跑沿用上一轮的表（LocalFlowRunner 的做法）
    const RunReport rep = piRun(inst, t2, QString(), QStringLiteral("卡尺B"));
    REQUIRE(piNames(rep) == QStringList{QStringLiteral("源"), QStringLiteral("卡尺0"), QStringLiteral("卡尺A"), QStringLiteral("卡尺B")});
    CHECK(rep.nodes[0].skipReason == SkipReason::OnlyOther);   // 源沿用上次
    CHECK(rep.nodes[1].skipReason == SkipReason::OnlyOther);   // 卡尺0 不是目标的祖先：沿用上次
    CHECK(rep.nodes[2].status == ToolStatus::Ok);              // 卡尺A 是目标的祖先：按个重跑（它发的基准逐个的，不在主表里）
    CHECK(rep.nodes[2].skipReason == SkipReason::None);
    CHECK(rep.nodes[3].status == ToolStatus::Ok);
    CHECK(piNums(t2.scalar("卡尺B.tx")) == QVector<double>{101, 201, 301});   // 卡尺A 没重跑的话它拿到的是源的位姿（100…）
    CHECK(piNums(t2.scalar("卡尺0.tx")) == QVector<double>{100, 200, 300});   // 沿用上一轮写回的列表
    // 表里还没有源的结果（没整条跑过）就单跑区内节点：没有可测，提示先整条跑
    ResultTable tFresh;
    const RunReport repFresh = piRun(inst, tFresh, QString(), QStringLiteral("卡尺B"));
    const NodeReport* p = piReport(repFresh, QStringLiteral("卡尺B"));
    REQUIRE(p);
    CHECK(p->skipReason == SkipReason::NoInstance);
    CHECK(p->strErr == QStringLiteral("没有可测：「源」还没有结果——先整条跑一次"));
}

TEST_CASE("⑤b 引擎 R7: 单跑沿用上一轮的表——每一个开跑前清掉区内节点的旧键、写回前清掉主表的旧键") {
    ToolRegistry registry;
    loadWithFakes(registry);
    FlowInstance inst;
    piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}}), piNode("卡尺", "Caliper", {{"srcNode", QStringLiteral("源")}})},
                         {{"源", "卡尺"}}), registry, inst);
    ResultTable t;
    piRun(inst, t);
    REQUIRE(t.hasScalar("卡尺.srcRow"));
    // 改参：#2 这回会失败、不再读源的 row
    ParamSet ps = inst.flow.node(QStringLiteral("卡尺"))->params;
    ps.set(QStringLiteral("failTx"), 200.0);
    ps.set(QStringLiteral("srcNode"), QString());
    QString strErr;
    REQUIRE_MESSAGE(FlowEngine::applyParams(inst, QStringLiteral("卡尺"), ps, &strErr), strErr.toStdString());
    piRun(inst, t, QString(), QStringLiteral("卡尺"));
    const QVariantList value = t.scalar("卡尺.value");
    REQUIRE(value.size() == 3);
    CHECK(value[0].toDouble() == 101.0);
    CHECK(piIsNan(value[1]));   // 占位——不是上一轮留在表里的 201
    CHECK(value[2].toDouble() == 301.0);
    CHECK_FALSE(t.hasScalar("卡尺.srcRow"));   // 这回谁都没写：上一轮的不留
}

TEST_CASE("⑤b 引擎 R7: 全部个都没跑成 → ok=false 照写（缺了算假）、oks 全假") {
    ToolRegistry registry;
    loadWithFakes(registry);
    FlowInstance inst;
    piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}, {"nanAt", 2}}), piNode("卡尺", "Caliper", {{"failTx", 100.0}, {"failTx2", 200.0}})},
                         {{"源", "卡尺"}}), registry, inst);
    ResultTable t;
    piRun(inst, t);
    CHECK(t.scalar("卡尺.ok") == QVariantList{false});
    CHECK(t.scalar("卡尺.oks") == QVariantList{false, false, false});
}

TEST_CASE("⑤b 引擎 R7: 同一个里同轴的列表先补齐到等长（缺的补 NaN），段长按最长的记") {
    ToolRegistry registry;
    loadWithFakes(registry);
    FlowInstance inst;
    piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}}), piNode("卡尺", "Caliper", {{"shortTx", 200.0}})}, {{"源", "卡尺"}}), registry, inst);
    ResultTable t;
    piRun(inst, t);
    const QVariantList scores = t.scalar("卡尺.hitScores");
    REQUIRE(scores.size() == 6);   // 与 hits 等长
    CHECK(scores[1].toDouble() == 0.5);
    CHECK(piIsNan(scores[2]));     // #2 的第 2 个：补的
    CHECK(piNums(t.scalar("卡尺.seg_hit")) == QVector<double>{1, 2, 3});
}

TEST_CASE("⑤b 引擎: 区内节点在没走的分支里 → 每一个都不适用，合并成一条不适用；标记单值、不写 ok 与载荷序号") {
    ToolRegistry registry;
    loadWithFakes(registry);
    FlowInstance inst;
    // 条件读源的 found（节点级字段，与个无关）：不是区的问题；isFalse 读到真 → 不放行
    piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}}),
                          piNode("条件", "Condition", {{"op", QStringLiteral("isFalse")}, {"source", QStringLiteral("源.found")}}), piNode("卡尺", "Caliper")},
                         {{"源", "条件"}, {"条件", "卡尺"}}), registry, inst);
    ResultTable t;
    const RunReport rep = piRun(inst, t);
    const NodeReport* p = piReport(rep, QStringLiteral("卡尺"));
    REQUIRE(p);
    CHECK(p->status == ToolStatus::Skipped);
    CHECK(p->skipReason == SkipReason::Branch);
    CHECK(p->strErr.startsWith(QStringLiteral("不适用：条件「条件」没放行")));   // 与个无关：不加序号
    CHECK(t.scalar("卡尺.skipped") == QVariantList{QStringLiteral("branch")});
    CHECK_FALSE(t.hasScalar("卡尺.ok"));
    CHECK_FALSE(t.hasScalar("卡尺.payloadInst"));
    CHECK_FALSE(t.hasScalar("卡尺.overlay"));   // 20260928 ZJH ⑤b P3a：一个都没画：不补序号标签
}

TEST_CASE("⑤b 引擎 R4: 区后面接着不逐个跑的节点 → 主表上沿区内节点接力到源的第 1 个位姿（今天的口径）") {
    ToolRegistry registry;
    loadWithFakes(registry);
    FlowInstance inst;
    piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}}), piNode("卡尺", "Caliper"), piNode("侦察", "PiSpy")},
                         {{"源", "卡尺"}, {"卡尺", "侦察"}}), registry, inst);
    ResultTable t;
    const RunReport rep = piRun(inst, t);
    CHECK(piNames(rep) == QStringList{QStringLiteral("源"), QStringLiteral("卡尺"), QStringLiteral("侦察")});
    CHECK(piNums(t.scalar("侦察.baseTx")) == QVector<double>{100});
}

TEST_CASE("⑤b 视图 writeInstanceView: 第 i 个的标量与坐标系写进隔离表、hom 写空、主表不动；位姿缺或含 NaN 返回假") {
    ResultTable t0;
    HHomMat2D h0, h1;
    h0.HomMat2dIdentity();
    h1.HomMat2dIdentity();
    h1 = h1.HomMat2dTranslate(250.0, 30.0);
    t0.setScalar("源", "rows", {100.0, 250.0, 400.0});
    t0.setScalar("源", "cols", {10.0, 30.0, 50.0});
    t0.setScalar("源", "angles", {0.0, 0.5, 1.0});
    t0.setScalar("源", "scores", {0.9, 0.8, 0.7});
    QVariantList bases;
    bases.push_back(QVariant(homToTuple(h0)));
    bases.push_back(QVariant(homToTuple(h1)));
    bases.push_back(QVariant(nanHomTuple()));
    t0.setScalar("源", "bases", bases);
    t0.setScalar("源", "row", {100.0});
    t0.setScalar("源", "hom", {1.0, 0.0, 0.0});
    t0.setFrameMat("源", "base", h0);
    ResultTable ti = t0;
    HHomMat2D hom;
    REQUIRE(writeInstanceView(ti, t0, QStringLiteral("源"), QStringLiteral("NccMatch"), 1, &hom));
    CHECK(piNums(ti.scalar("源.row")) == QVector<double>{250});
    CHECK(piNums(ti.scalar("源.col")) == QVector<double>{30});
    CHECK(piNums(ti.scalar("源.angle")) == QVector<double>{0.5});
    CHECK(piNums(ti.scalar("源.score")) == QVector<double>{0.8});
    CHECK(ti.scalar("源.hom").isEmpty());
    CHECK(ti.frameMat("源.base").ConvertToTuple()[2].D() == 250.0);   // 区内按表读 <源>.base 的也拿到这一个的
    CHECK(hom.ConvertToTuple()[2].D() == 250.0);
    CHECK(piNums(t0.scalar("源.row")) == QVector<double>{100});        // 主表不动
    CHECK_FALSE(writeInstanceView(ti, t0, QStringLiteral("源"), QStringLiteral("NccMatch"), 2, &hom));   // NaN 位姿
    CHECK_FALSE(writeInstanceView(ti, t0, QStringLiteral("源"), QStringLiteral("NccMatch"), 3, &hom));   // 越界
    CHECK(instanceCountOf(t0, QStringLiteral("源")) == 3);
    CHECK(instanceCountOf(t0, QStringLiteral("别的")) == -1);
}

TEST_CASE("⑤b ResultTable::removeNode: 按最后一个点切节点名、四张表都删、不碰名字带点的别的节点") {
    ResultTable t;
    HImage img;
    img.GenImageConst("byte", 8, 8);
    HHomMat2D hom;
    hom.HomMat2dIdentity();
    t.setScalar("卡尺", "value", {1.0});
    t.setFrameMat("卡尺", "base", hom);
    t.setImage("卡尺", "image", img);
    t.setPointCloud("卡尺", "cloud", QByteArray("x"));
    t.setScalar("卡尺.左", "value", {2.0});   // 节点名带点：「卡尺.左」.value
    t.setScalar("卡尺2", "value", {3.0});
    t.removeNode(QStringLiteral("卡尺"));
    CHECK_FALSE(t.hasScalar("卡尺.value"));
    CHECK_FALSE(t.hasFrameMat("卡尺.base"));
    CHECK_FALSE(t.hasImage("卡尺.image"));
    CHECK(t.pointCloud("卡尺.cloud").isEmpty());
    CHECK(t.hasScalar("卡尺.左.value"));
    CHECK(t.hasScalar("卡尺2.value"));
}

TEST_CASE("⑤b 引擎: 单跑只从 branch 标记播种不适用——上一轮留下的 noinstance 标记不会把这一轮当成分支没走") {
    ToolRegistry registry;
    loadWithFakes(registry);
    FlowInstance inst;
    piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}}), piNode("卡尺", "Caliper")}, {{"源", "卡尺"}}), registry, inst);
    ResultTable t;
    piRun(inst, t);
    t.setScalar("卡尺", "skipped", {QStringLiteral("noinstance"), QStringLiteral("源")});
    const RunReport rep = piRun(inst, t, QString(), QStringLiteral("卡尺"));
    const NodeReport* p = piReport(rep, QStringLiteral("卡尺"));
    REQUIRE(p);
    CHECK(p->status == ToolStatus::Ok);
    CHECK(p->skipReason == SkipReason::None);
    CHECK(piNums(t.scalar("卡尺.tx")) == QVector<double>{100, 200, 300});
    CHECK_FALSE(isBranchSkipped(t, QStringLiteral("卡尺")));   // 真跑之前清掉了旧标记
}

TEST_CASE("⑤b P3a 写回: 每一个补序号标签（这一个图形外框左上；没画东西的退回源给的件位置；颜色按这一个的结论）、检查项盖这一个的位置") {
    ToolRegistry registry;
    loadWithFakes(registry);
    FlowInstance inst;
    piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}}), piNode("卡尺", "Caliper", {{"failTx", 200.0}})}, {{"源", "卡尺"}}), registry, inst);
    ResultTable t;
    piRun(inst, t);
    QVector<OverlayItem> vecTags;
    for (const OverlayItem& ov : overlaysFromList(t.scalar("卡尺.overlay"))) {
        if (ov.kind == OverlayKind::Text) vecTags << ov;
    }
    REQUIRE(vecTags.size() == 3);
    CHECK(vecTags[0].strText == QStringLiteral("#1"));
    CHECK(vecTags[0].color == OverlayColor::Ok);
    REQUIRE(vecTags[0].pts.size() == 1);
    CHECK(vecTags[0].pts[0] == QPointF(20.0, 100.0));   // #1 画了矩形：外框左上（列 20、行 100）
    CHECK(vecTags[1].strText == QStringLiteral("#2"));
    CHECK(vecTags[1].color == OverlayColor::Ng);        // #2 没跑成
    REQUIRE(vecTags[1].pts.size() == 1);
    CHECK(vecTags[1].pts[0] == QPointF(20.0, 200.0));   // 没画东西：源给的件位置（列 20、行 200）
    CHECK(vecTags[2].strText == QStringLiteral("#3"));
    CHECK(vecTags[2].color == OverlayColor::Ok);
    const QVector<CheckItem> items = checkItemsFromList(t.scalar("卡尺.items"));
    REQUIRE(items.size() == 3);
    CHECK(items[0].nInstance == 0);
    CHECK(items[0].dInstRow == 100.0);
    CHECK(items[0].dInstCol == 10.0);
    CHECK(items[1].nInstance == 1);                      // 引擎补的 NaN 项
    CHECK(items[1].strNote == QStringLiteral("量不到边对"));
    CHECK(items[1].dInstRow == 200.0);
    CHECK(items[1].dInstCol == 20.0);
    CHECK(items[2].nInstance == 2);
}

TEST_CASE("⑤b P3a 写回（直接调）: 圆按外切正方形算左上；不出结论的节点序号标签中性色、没画东西的退回件位置") {
    OverlayItem circle;
    circle.kind = OverlayKind::Circle;
    circle.dRow = 50.0;
    circle.dCol = 60.0;
    circle.dRadius = 5.0;
    InstanceSnap s0;
    s0.mapScalars.insert(QStringLiteral("overlay"), overlaysToList({circle}));
    InstanceSnap s1;   // 跑成了、没画东西、没写 ok
    ResultTable t;
    writeBackInstances(t, QStringLiteral("预处理"), {}, {s0, s1}, {QPointF(1.0, 2.0), QPointF(3.0, 4.0)});
    CHECK_FALSE(t.hasScalar("预处理.ok"));   // 都没写 ok 且都跑成：不写
    QVector<OverlayItem> vecTags;
    for (const OverlayItem& ov : overlaysFromList(t.scalar("预处理.overlay"))) {
        if (ov.kind == OverlayKind::Text) vecTags << ov;
    }
    REQUIRE(vecTags.size() == 2);
    REQUIRE(vecTags[0].pts.size() == 1);
    CHECK(vecTags[0].pts[0] == QPointF(55.0, 45.0));   // 圆心 (行 50, 列 60)、半径 5 → 左上 (列 55, 行 45)
    CHECK(vecTags[0].color == OverlayColor::Info);
    REQUIRE(vecTags[1].pts.size() == 1);
    CHECK(vecTags[1].pts[0] == QPointF(3.0, 4.0));
    CHECK(vecTags[1].color == OverlayColor::Info);
}

TEST_CASE("⑤b P3a 报告与简报: 区内节点报告带个数、源带找到几个；简报从 oks 算第一个不合格；没有可测时源是 0 个") {
    ToolRegistry registry;
    loadWithFakes(registry);
    FlowInstance inst;
    piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}}), piNode("卡尺", "Caliper", {{"maxValue", 250.0}})}, {{"源", "卡尺"}}), registry, inst);
    ResultTable t;
    const RunReport rep = piRun(inst, t);
    const NodeReport* pC = piReport(rep, QStringLiteral("卡尺"));
    const NodeReport* pS = piReport(rep, QStringLiteral("源"));
    REQUIRE(pC);
    REQUIRE(pS);
    CHECK(pC->nInstances == 3);
    CHECK(pS->nInstances == 3);
    const DisplayPack pack = buildDisplayPack(rep, t, {});
    int nChecked = 0;
    for (const NodeBrief& b : pack.nodes) {
        if (b.strNode == QStringLiteral("卡尺")) {
            CHECK(b.nInstances == 3);
            CHECK(b.nFirstNg == 2);   // #3 的 301 超上限 250
            ++nChecked;
        } else if (b.strNode == QStringLiteral("源")) {
            CHECK(b.nInstances == 3);
            CHECK(b.nFirstNg == -1);
            ++nChecked;
        }
    }
    CHECK(nChecked == 2);
    // 不开逐个检测：-1（不是逐个的）
    FlowInstance inst2;
    piInstantiate(piFlow({piNode("源", "NccMatch"), piNode("卡尺", "Caliper")}, {{"源", "卡尺"}}), registry, inst2);
    ResultTable t2;
    const RunReport rep2 = piRun(inst2, t2);
    const NodeReport* pC2 = piReport(rep2, QStringLiteral("卡尺"));
    REQUIRE(pC2);
    CHECK(pC2->nInstances == -1);
    // 一个都没找到：源 0 个
    FlowInstance inst3;
    piInstantiate(piFlow({piNode("源", "NccMatch", {{"perInstance", true}, {"n", 0}}), piNode("卡尺", "Caliper")}, {{"源", "卡尺"}}), registry, inst3);
    ResultTable t3;
    const RunReport rep3 = piRun(inst3, t3);
    const NodeReport* pS3 = piReport(rep3, QStringLiteral("源"));
    REQUIRE(pS3);
    CHECK(pS3->nInstances == 0);
    // 简报：oks 里的空穴占位（无效值）不算不合格——空穴的 NG 由源节点报（R9）
    RunReport repHand;
    NodeReport nrHand;
    nrHand.strName = QStringLiteral("卡尺");
    repHand.nodes << nrHand;
    ResultTable tHand;
    tHand.setScalar("卡尺", "oks", {QVariant(), false, true, false});
    const DisplayPack packHand = buildDisplayPack(repHand, tHand, {});
    REQUIRE(packHand.nodes.size() == 1);
    CHECK(packHand.nodes[0].nFirstNg == 1);   // 第一个不合格（不是最后一个 #4）
}

TEST_CASE("⑤b P3a CheckItem: 序号 / 穴位 / 原因 / 位置往返；没有值时不写这几个键（插件照旧写出的项取缺省）") {
    CheckItem it;
    it.strName = QStringLiteral("宽度");
    QVariantMap m = it.toVariant();
    CHECK_FALSE(m.contains(QStringLiteral("inst")));
    CHECK_FALSE(m.contains(QStringLiteral("cav")));
    CHECK_FALSE(m.contains(QStringLiteral("note")));
    CHECK_FALSE(m.contains(QStringLiteral("r")));
    CHECK_FALSE(m.contains(QStringLiteral("c")));
    CheckItem back = CheckItem::fromVariant(m);
    CHECK(back.nInstance == -1);
    CHECK_FALSE(back.bCavity);
    CHECK(back.strNote.isEmpty());
    CHECK(std::isnan(back.dInstRow));
    CHECK(std::isnan(back.dInstCol));
    it.nInstance = 2;
    it.bCavity = true;
    it.strNote = QStringLiteral("量不到边对");
    it.dInstRow = 12.5;
    it.dInstCol = 7.0;
    back = CheckItem::fromVariant(it.toVariant());
    CHECK(back.nInstance == 2);
    CHECK(back.bCavity);
    CHECK(back.strNote == QStringLiteral("量不到边对"));
    CHECK(back.dInstRow == 12.5);
    CHECK(back.dInstCol == 7.0);
}

TEST_CASE("⑤b 合并报告: 全序 Aborted > Failed > ConfigError > BadInput > NotFound > Timeout > Ok；原因取第一个出错的并注明另有几个；与个无关的不加序号；全部同一种跳过才记跳过；耗时求和") {
    const auto nr = [](ToolStatus s, const QString& strErr, SkipReason r = SkipReason::None) {
        NodeReport n;
        n.strName = QStringLiteral("x");
        n.status = s;
        n.strErr = strErr;
        n.nUs = 10;
        n.skipReason = r;
        return n;
    };
    NodeReport m = mergeInstanceReports(QStringLiteral("x"), {nr(ToolStatus::Ok, QString()), nr(ToolStatus::Timeout, QStringLiteral("deadline passed")),
                                                            nr(ToolStatus::Failed, QStringLiteral("炸了"))});
    CHECK(m.strName == QStringLiteral("x"));
    CHECK(m.status == ToolStatus::Failed);
    CHECK(m.strErr == QStringLiteral("#2 超时（工位截止时间已过）；另有 1 个出错"));
    CHECK(m.nUs == 30);
    m = mergeInstanceReports(QStringLiteral("x"), {nr(ToolStatus::Ok, QString()), nr(ToolStatus::NotFound, QStringLiteral("没找到")),
                                                   nr(ToolStatus::BadInput, QStringLiteral("没有图"))});
    CHECK(m.status == ToolStatus::BadInput);
    CHECK(m.strErr == QStringLiteral("#2 没找到；另有 1 个出错"));
    m = mergeInstanceReports(QStringLiteral("x"), {nr(ToolStatus::ConfigError, QStringLiteral("读的「A」不适用")), nr(ToolStatus::ConfigError, QStringLiteral("读的「A」不适用"))});
    CHECK(m.status == ToolStatus::ConfigError);
    CHECK(m.strErr == QStringLiteral("读的「A」不适用"));   // 每个都一样：与个无关，不加序号
    m = mergeInstanceReports(QStringLiteral("x"), {nr(ToolStatus::Failed, QStringLiteral("a")), nr(ToolStatus::Aborted, QStringLiteral("stop requested"))});
    CHECK(m.status == ToolStatus::Aborted);
    m = mergeInstanceReports(QStringLiteral("x"), {nr(ToolStatus::Skipped, QStringLiteral("已停用（未运行）"), SkipReason::Disabled),
                                                   nr(ToolStatus::Skipped, QStringLiteral("已停用（未运行）"), SkipReason::Disabled)});
    CHECK(m.status == ToolStatus::Skipped);
    CHECK(m.skipReason == SkipReason::Disabled);
    CHECK(m.strErr == QStringLiteral("已停用（未运行）"));
    m = mergeInstanceReports(QStringLiteral("x"), {nr(ToolStatus::Ok, QString()), nr(ToolStatus::Ok, QStringLiteral("第二个的提示"))});
    CHECK(m.status == ToolStatus::Ok);
    CHECK(m.skipReason == SkipReason::None);
    CHECK(m.strErr == QStringLiteral("#2 第二个的提示"));
}

TEST_CASE("⑤b 真算子端到端: 形状匹配（逐个检测、按行排）→ 卡尺，三件各量一遍——边 1 各在各件上、宽度都约 60、检查项带序号") {
    ToolRegistry registry;
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_pi_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(strDir);
    struct DirGuard { QString strDir; ~DirGuard() { QDir(strDir).removeRecursively(); } } guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    piSynthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    const QVariantMap mapModelRoi{{"r1", 60.0}, {"c1", 60.0}, {"r2", 140.0}, {"c2", 160.0}};
    const QVariantMap mapMeasure{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 50.0}, {"len2", 5.0}};
    FlowInstance inst;
    piInstantiate(piFlow({piNode("形状匹配", "ShapeMatch", {{"refImage", strRef}, {"modelRoi", mapModelRoi}, {"trainRequest", 1}, {"minScore", 0.5},
                                                          {"numMatches", 5}, {"sortBy", QStringLiteral("row")}, {"perInstance", true}}),
                          piNode("卡尺", "Caliper", {{"measureRoi", mapMeasure}})},
                         {{"形状匹配", "卡尺"}}), registry, inst);
    ResultTable t;
    t.setImage("图像源", "image", piThreeParts());
    const RunReport rep = piRun(inst, t);
    const NodeReport* p = piReport(rep, QStringLiteral("卡尺"));
    REQUIRE(p);
    CHECK_MESSAGE(p->status == ToolStatus::Ok, p->strErr.toStdString());
    const QVector<double> r = piNums(t.scalar("卡尺.edge1Row"));
    const QVector<double> c = piNums(t.scalar("卡尺.edge1Col"));
    const QVector<double> w = piNums(t.scalar("卡尺.value"));
    REQUIRE(r.size() == 3);
    REQUIRE(c.size() == 3);
    REQUIRE(w.size() == 3);
    const double exp[3][2] = {{100.0, 69.5}, {100.0, 219.5}, {250.0, 69.5}};   // 按行排：(100,110) (100,260) (250,110) 三件左边缘
    for (int k = 0; k < 3; ++k) {
        CHECK(r[k] == doctest::Approx(exp[k][0]).epsilon(0.01));
        CHECK(std::abs(c[k] - exp[k][1]) < 1.0);
        CHECK(std::abs(w[k] - 60.0) < 1.5);
    }
    CHECK(t.scalar("卡尺.ok") == QVariantList{true});
    CHECK(t.scalar("卡尺.oks") == QVariantList{true, true, true});
    for (const QVariant& v : t.scalar("卡尺.items")) CHECK(v.toMap().contains(QStringLiteral("inst")));
}

// 20260928 ZJH ⑤b R6：因件而异的跳过判据（记录库 skips 列与无头统计 skipped= 共用）——逐个值钉住：
// MSVC 的 C4062（枚举漏分支）缺省关着，将来新加一种跳过漏了分支编译不报，只能靠这里
TEST_CASE("⑤b 跳过判据: 因件而异的只有不适用与没有可测") {
    using quartz::vision::SkipReason;
    CHECK_FALSE(quartz::vision::skipIsPerPart(SkipReason::None));
    CHECK_FALSE(quartz::vision::skipIsPerPart(SkipReason::Disabled));    // 配置状态，每件都一样
    CHECK_FALSE(quartz::vision::skipIsPerPart(SkipReason::OnlyOther));   // 单跑沿用上次，是操作状态
    CHECK(quartz::vision::skipIsPerPart(SkipReason::Branch));
    CHECK(quartz::vision::skipIsPerPart(SkipReason::NoInstance));
}
