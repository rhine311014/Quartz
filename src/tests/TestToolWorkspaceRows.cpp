// 20261011 ZJH Q2b-T5 工具工作区显示模型的用例（设计 §4.1）：参数页签（图像 / 引用 / 常用数值、「+」加的）、结果页签、前序与后续卡片（数据、基准）、触发卡片
#include <doctest/doctest.h>
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ToolWorkspaceRows.h"

#include <QCoreApplication>

using namespace quartz;
using namespace quartz::vision;
using namespace quartz::ui;

namespace {

ToolRegistry& reg() {
    static ToolRegistry s;
    static bool bLoaded = false;
    if (!bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s);
        bLoaded = true;
    }
    return s;
}

FlowNode mk(const QString& strName, const QString& strType) {
    FlowNode n;
    n.strName = strName;
    n.strType = strType;
    return n;
}

void link(Flow& f, const QString& a, const QString& b) { f.edges << FlowEdge{a, b}; }

// 20261011 ZJH 图像源 → 形状匹配 → 位置修正 → {卡尺, 斑点} → 判定；判定点名卡尺与斑点、规则 1 读卡尺的量测值
Flow demo() {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"))
            << mk(QStringLiteral("位置修正"), QStringLiteral("Fixture")) << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"))
            << mk(QStringLiteral("斑点"), QStringLiteral("Blob")) << mk(QStringLiteral("判定"), QStringLiteral("Judge"));
    f.nodes[2].params.set(QStringLiteral("nodeA"), QStringLiteral("形状匹配"));
    f.nodes[5].params.set(QStringLiteral("useNodes"), QStringLiteral("卡尺;斑点"));
    f.nodes[5].params.set(QStringLiteral("rule1Left"), QStringLiteral("卡尺.value"));
    link(f, QStringLiteral("图像源"), QStringLiteral("形状匹配"));
    link(f, QStringLiteral("形状匹配"), QStringLiteral("位置修正"));
    link(f, QStringLiteral("位置修正"), QStringLiteral("卡尺"));
    link(f, QStringLiteral("位置修正"), QStringLiteral("斑点"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("判定"));
    link(f, QStringLiteral("斑点"), QStringLiteral("判定"));
    return f;
}

// 20261011 ZJH 上次的值：只有「卡尺.value」有
QString lastValue(const QString& strKey) { return strKey == QStringLiteral("卡尺.value") ? QStringLiteral("12.03") : QString(); }

// 20261011 ZJH 某类型某参数键的规格
const abi::ParamSpec* specOf(const QVector<abi::ParamSpec>& vec, const QString& strKey) {
    for (const abi::ParamSpec& s : vec) {
        if (s.strKey == strKey) return &s;
    }
    return nullptr;
}

// 20261011 ZJH 卡片里有没有（工具, 页签键）
bool hasCard(const QVector<WsCard>& vec, const QString& strNode, const QString& strTabKey) {
    for (const WsCard& c : vec) {
        if (c.strNode == strNode && c.strTabKey == strTabKey) return true;
    }
    return false;
}

}  // namespace

TEST_CASE("Q2b-T5 工作区参数页签：输入图在前、常用数值至多三个（现场档、露着的整数 / 小数）、「+」加的排在后面并从候选里去掉") {
    const Flow f = demo();
    const WsModel m = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {}, lastValue);
    REQUIRE(m.bValid);
    CHECK(m.strType == QStringLiteral("Caliper"));
    REQUIRE_FALSE(m.vecParams.isEmpty());
    CHECK(m.vecParams.first().eKind == WsTabKind::Image);
    CHECK(m.vecParams.first().strKey == QStringLiteral("imageFrom"));
    const QVector<abi::ParamSpec> vecSpecs = reg().paramSpecs(QStringLiteral("Caliper"));
    int nNum = 0;
    for (const WsParamTab& t : m.vecParams) {
        if (t.eKind != WsTabKind::Number) continue;
        ++nNum;
        const abi::ParamSpec* p = specOf(vecSpecs, t.strKey);
        REQUIRE(p != nullptr);
        CHECK((p->type == abi::ParamType::Int || p->type == abi::ParamType::Double));
        CHECK(p->tier == abi::ParamTier::Field);
        CHECK(t.dStep > 0.0);
    }
    CHECK(nNum <= kWsBasicNumbers);
    // 20261011 ZJH 「+」：挑一个现场档露着的数值参数多于三个的工具（哪个工具有几个是插件的事，不写死）
    QString strRich;   // 20261011 ZJH 那个工具的类型名
    for (const QString& strType : reg().typeNames()) {
        Flow g;
        g.nodes << mk(QStringLiteral("T"), strType);
        const WsModel mt = buildWorkspace(g, reg(), QStringLiteral("T"), {}, {}, lastValue);
        if (!mt.lstMoreParams.isEmpty()) { strRich = strType; break; }
    }
    REQUIRE_FALSE(strRich.isEmpty());
    Flow fr;
    fr.nodes << mk(QStringLiteral("T"), strRich);
    const WsModel mr = buildWorkspace(fr, reg(), QStringLiteral("T"), {}, {}, lastValue);
    int nNumR = 0;
    for (const WsParamTab& t : mr.vecParams) nNumR += t.eKind == WsTabKind::Number ? 1 : 0;
    CHECK(nNumR == kWsBasicNumbers);   // 20261011 ZJH 多于三个时正好露三个
    // 20261011 ZJH 「+」加一个：成了页签、带 bExtra、不再在候选里
    const QString strExtra = mr.lstMoreParams.first();
    const WsModel m2 = buildWorkspace(fr, reg(), QStringLiteral("T"), {strExtra}, {}, lastValue);
    bool bFound = false;
    for (const WsParamTab& t : m2.vecParams) {
        if (t.strKey == strExtra) bFound = t.bExtra && t.eKind == WsTabKind::Number;
    }
    CHECK(bFound);
    CHECK_FALSE(m2.lstMoreParams.contains(strExtra));
}

TEST_CASE("Q2b-T5 工作区结果页签：至多四个、不列多值与叠加、带上次的值；「+」加的排在后面") {
    const Flow f = demo();
    const WsModel m = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {}, lastValue);
    REQUIRE(m.bValid);
    CHECK(m.vecResults.size() <= kWsBasicResults);
    REQUIRE_FALSE(m.vecResults.isEmpty());
    CHECK(m.vecResults.first().strField == QStringLiteral("value"));
    CHECK(m.vecResults.first().strValue == QStringLiteral("12.03"));
    for (const WsResultTab& r : m.vecResults) {
        CHECK(r.strField != QStringLiteral("items"));
        CHECK(r.strField != QStringLiteral("overlay"));
        CHECK(r.strField != QStringLiteral("profile"));
    }
    REQUIRE_FALSE(m.lstMoreResults.isEmpty());
    const QString strExtra = m.lstMoreResults.first();
    const WsModel m2 = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {strExtra}, lastValue);
    CHECK(m2.vecResults.last().strField == strExtra);
    CHECK(m2.vecResults.last().bExtra);
    // 20261011 ZJH 图像源的图：图标页签
    const WsModel mSrc = buildWorkspace(f, reg(), QStringLiteral("图像源"), {}, {}, lastValue);
    REQUIRE_FALSE(mSrc.vecResults.isEmpty());
    CHECK(mSrc.vecResults.first().strField == QStringLiteral("image"));
    CHECK(mSrc.vecResults.first().bImage);
}

TEST_CASE("Q2b-T5 工作区卡片：前序按它读谁（点名、规则字段、基准第一前驱），后续按谁读它") {
    const Flow f = demo();
    const WsModel mJudge = buildWorkspace(f, reg(), QStringLiteral("判定"), {}, {}, lastValue);
    CHECK(hasCard(mJudge.vecPred, QStringLiteral("卡尺"), QStringLiteral("useNodes")));
    CHECK(hasCard(mJudge.vecPred, QStringLiteral("斑点"), QStringLiteral("useNodes")));
    CHECK(hasCard(mJudge.vecPred, QStringLiteral("卡尺"), QStringLiteral("rule1Left")));
    // 20261011 ZJH 卡尺跟随基准、第一前驱是位置修正：前序有一张基准卡片（页签键空）；位置修正的后续里有卡尺
    const WsModel mCal = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {}, lastValue);
    CHECK(hasCard(mCal.vecPred, QStringLiteral("位置修正"), QString()));
    CHECK(hasCard(mCal.vecSucc, QStringLiteral("判定"), QStringLiteral("value")));   // 20261011 ZJH 判定的规则读卡尺.value
    const WsModel mFix = buildWorkspace(f, reg(), QStringLiteral("位置修正"), {}, {}, lastValue);
    CHECK(hasCard(mFix.vecSucc, QStringLiteral("卡尺"), QString()));
    CHECK(hasCard(mFix.vecPred, QStringLiteral("形状匹配"), QStringLiteral("nodeA")));
    // 20261011 ZJH 卡片带类型名（部件按目录取显示名）
    for (const WsCard& c : mJudge.vecPred) CHECK_FALSE(c.strType.isEmpty());
}

TEST_CASE("Q2b-T5 工作区触发卡片：只定先后的边进输入 / 输出触发；条件门标条件；条件节点自己标 bCondition；工具不在给无效") {
    Flow f = demo();
    link(f, QStringLiteral("形状匹配"), QStringLiteral("斑点"));   // 20261011 ZJH 斑点的第二个前驱：只定先后
    f.nodes << mk(QStringLiteral("条件"), QStringLiteral("Condition")) << mk(QStringLiteral("存图"), QStringLiteral("SendResult"));
    link(f, QStringLiteral("判定"), QStringLiteral("条件"));
    link(f, QStringLiteral("条件"), QStringLiteral("存图"));
    const WsModel mBlob = buildWorkspace(f, reg(), QStringLiteral("斑点"), {}, {}, lastValue);
    bool bTrig = false;
    for (const WsCard& c : mBlob.vecTrigIn) {
        if (c.strNode == QStringLiteral("形状匹配")) bTrig = c.eKind == ToolEdgeKind::Trigger;
    }
    CHECK(bTrig);
    const WsModel mShape = buildWorkspace(f, reg(), QStringLiteral("形状匹配"), {}, {}, lastValue);
    CHECK(hasCard(mShape.vecTrigOut, QStringLiteral("斑点"), QString()));
    const WsModel mSave = buildWorkspace(f, reg(), QStringLiteral("存图"), {}, {}, lastValue);
    bool bGate = false;
    for (const WsCard& c : mSave.vecTrigIn) {
        if (c.strNode == QStringLiteral("条件")) bGate = c.eKind == ToolEdgeKind::Gate;
    }
    CHECK(bGate);
    const WsModel mCond = buildWorkspace(f, reg(), QStringLiteral("条件"), {}, {}, lastValue);
    CHECK(mCond.bCondition);
    CHECK(hasCard(mCond.vecTrigOut, QStringLiteral("存图"), QString()));
    CHECK_FALSE(buildWorkspace(f, reg(), QStringLiteral("不存在"), {}, {}, lastValue).bValid);
    CHECK_FALSE(buildWorkspace(f, reg(), QString(), {}, {}, lastValue).bValid);
}

TEST_CASE("Q2d-T5 工作区：条件工具的两支分列（条件 / 默认）；默认支后面的工具输入触发卡片写「默认」") {
    Flow f = demo();
    f.nodes << mk(QStringLiteral("条件"), QStringLiteral("Condition")) << mk(QStringLiteral("存图"), QStringLiteral("SendResult"))
            << mk(QStringLiteral("报警"), QStringLiteral("SendResult"));
    link(f, QStringLiteral("判定"), QStringLiteral("条件"));
    link(f, QStringLiteral("条件"), QStringLiteral("存图"));
    f.edges << FlowEdge{QStringLiteral("条件"), QStringLiteral("报警"), QString::fromLatin1(kBranchElse)};
    const WsModel mCond = buildWorkspace(f, reg(), QStringLiteral("条件"), {}, {}, lastValue);
    CHECK(hasCard(mCond.vecTrigOut, QStringLiteral("存图"), QString()));
    CHECK_FALSE(hasCard(mCond.vecTrigOut, QStringLiteral("报警"), QString()));   // 20261011 ZJH 默认支不混进条件支
    CHECK(hasCard(mCond.vecElseOut, QStringLiteral("报警"), QString()));
    CHECK_FALSE(hasCard(mCond.vecElseOut, QStringLiteral("存图"), QString()));
    const WsModel mAlarm = buildWorkspace(f, reg(), QStringLiteral("报警"), {}, {}, lastValue);
    bool bElse = false;   // 20261011 ZJH 报警的输入触发卡片：来自条件、种类默认支、标签「默认」
    for (const WsCard& c : mAlarm.vecTrigIn) {
        if (c.strNode == QStringLiteral("条件")) bElse = c.eKind == ToolEdgeKind::GateElse && c.strLabel == QStringLiteral("默认");
    }
    CHECK(bElse);
    CHECK(buildWorkspace(f, reg(), QStringLiteral("存图"), {}, {}, lastValue).vecElseOut.isEmpty());   // 20261011 ZJH 不是条件：没有默认支
}
