// 20261011 ZJH Q2b-T5 工具工作区显示模型的用例（设计 §4.1）：参数页签（图像 / 引用 / 常用数值、「+」加的）、结果页签、前序与后续卡片（数据、基准）、触发卡片
#include <doctest/doctest.h>
#include "CheckItem.h"   // 20261011 ZJH Q2d-T11：abi::kFieldOk
#include "PluginHost.h"
#include "SolutionInterface.h"   // 20261015 ZJH Q13c-T3：节点上的开放标记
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

TEST_CASE("Q2d-T11 群组的工作区：只露跨边界的（读组外的图 / 引用、成员露着的常用数值、组外在读或「+」加过的结果），名字带成员；卡片只连组外且去重；不能加参数") {
    const Flow f = demo();
    const QStringList lstMembers{QStringLiteral("卡尺"), QStringLiteral("斑点")};
    const WsModel m = buildGroupWorkspace(f, reg(), QStringLiteral("组合"), lstMembers, {}, {}, lastValue);
    REQUIRE(m.bValid);
    CHECK(m.bGroup);
    CHECK(m.strNode == QStringLiteral("组合"));
    CHECK(m.lstMembers == lstMembers);
    QStringList lstIds;   // 20261011 ZJH 参数页签的标识（成员.键）
    for (const WsParamTab& t : m.vecParams) {
        lstIds << t.tabId();
        CHECK(lstMembers.contains(t.strOwner));   // 20261011 ZJH 每个页签都记着是哪个成员的
    }
    CHECK(lstIds.contains(QStringLiteral("卡尺.imageFrom")));   // 20261011 ZJH 读组外的图像源（缺省值）
    CHECK(lstIds.contains(QStringLiteral("斑点.imageFrom")));
    REQUIRE_FALSE(m.vecParams.isEmpty());
    CHECK(m.vecParams.first().eKind == WsTabKind::Image);   // 20261011 ZJH 图标参数排最前（MERLIC 图像在左）
    // 20261011 ZJH 常用数值：成员自己工作区露着的那几个，一个不少、不多
    const WsModel mCal = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {}, lastValue);
    const WsModel mBlob = buildWorkspace(f, reg(), QStringLiteral("斑点"), {}, {}, lastValue);
    int nNumExpected = 0;
    for (const WsModel* pm : {&mCal, &mBlob}) {
        for (const WsParamTab& t : pm->vecParams) {
            if (t.eKind != WsTabKind::Number) continue;
            ++nNumExpected;
            CHECK(lstIds.contains(pm->strNode + QLatin1Char('.') + t.strKey));
        }
    }
    int nNum = 0;
    for (const WsParamTab& t : m.vecParams) nNum += t.eKind == WsTabKind::Number ? 1 : 0;
    CHECK(nNum == nNumExpected);
    // 20261011 ZJH 结果：判定读卡尺.value → 露；卡尺别的、没人读的结果不露
    QStringList lstRes;
    for (const WsResultTab& r : m.vecResults) lstRes << r.tabId();
    CHECK(lstRes.contains(QStringLiteral("卡尺.value")));
    for (const WsResultTab& r : mCal.vecResults) {
        if (r.strField == QStringLiteral("value") || r.strField == QLatin1String(abi::kFieldOk)) continue;
        CHECK_FALSE(lstRes.contains(QStringLiteral("卡尺.") + r.strField));
    }
    // 20261011 ZJH 卡片：只连组外；两个成员都跟位置修正的基准——只留一张
    int nBase = 0;
    for (const WsCard& c : m.vecPred) {
        CHECK_FALSE(lstMembers.contains(c.strNode));
        if (c.strNode == QStringLiteral("位置修正") && c.strTabKey.isEmpty()) ++nBase;
    }
    CHECK(nBase == 1);
    CHECK(hasCard(m.vecPred, QStringLiteral("图像源"), QStringLiteral("卡尺.imageFrom")));
    CHECK(hasCard(m.vecSucc, QStringLiteral("判定"), QStringLiteral("卡尺.value")));
    for (const WsCard& c : m.vecSucc) CHECK_FALSE(lstMembers.contains(c.strNode));
    CHECK(m.lstMoreParams.isEmpty());   // 20261011 ZJH 群组不能加参数
    CHECK(m.lstMoreResults.isEmpty());
    // 20261011 ZJH 判定也进组：它点名 / 规则读的都在组内——不露
    const WsModel m3 = buildGroupWorkspace(f, reg(), QStringLiteral("组合"), {QStringLiteral("卡尺"), QStringLiteral("斑点"), QStringLiteral("判定")}, {}, {}, lastValue);
    REQUIRE(m3.bValid);
    for (const WsParamTab& t : m3.vecParams) {
        CHECK(t.tabId() != QStringLiteral("判定.useNodes"));
        CHECK(t.tabId() != QStringLiteral("判定.rule1Left"));
    }
    // 20261011 ZJH 「+」加过的结果也露（组合前加的——MERLIC「组合前加成 MVApp 结果的」）
    REQUIRE_FALSE(mCal.lstMoreResults.isEmpty());
    const QString strExtra = mCal.lstMoreResults.first();
    const WsModel m4 = buildGroupWorkspace(f, reg(), QStringLiteral("组合"), lstMembers, {}, {{QStringLiteral("卡尺"), {strExtra}}}, lastValue);
    bool bExtra = false;
    for (const WsResultTab& r : m4.vecResults) bExtra = bExtra || r.tabId() == QStringLiteral("卡尺.") + strExtra;
    CHECK(bExtra);
}

// 20261015 ZJH Q13c-T3：开放了的数值参数 / 结果一律露成页签（超出缺省个数也露、算「+」加的）、带开放名；没开放的不带；群组里成员开放过的结果照露
TEST_CASE("Q13c-T3 workspace tabs: exposed numbers and results are always shown with their exposed names, even beyond the default count; groups show members' exposed results") {
    QString strRich;   // 20261015 ZJH 现场档数值参数多于三个的工具（同上面「+」那条用例的挑法）
    for (const QString& strType : reg().typeNames()) {
        Flow g;
        g.nodes << mk(QStringLiteral("T"), strType);
        if (!buildWorkspace(g, reg(), QStringLiteral("T"), {}, {}, lastValue).lstMoreParams.isEmpty()) { strRich = strType; break; }
    }
    REQUIRE_FALSE(strRich.isEmpty());
    Flow fr;
    fr.nodes << mk(QStringLiteral("T"), strRich);
    const QString strHidden = buildWorkspace(fr, reg(), QStringLiteral("T"), {}, {}, lastValue).lstMoreParams.first();   // 20261015 ZJH 缺省不露的那个
    ExposeItem ip;   // 20261015 ZJH 开放它
    ip.eKind = ExposeKind::Param;
    ip.strRef = strHidden;
    ip.strName = QStringLiteral("藏着的");
    ip.eType = ExposeType::Real;
    writeNodeExposes(fr.nodes[0], {ip});
    const WsModel me = buildWorkspace(fr, reg(), QStringLiteral("T"), {}, {}, lastValue);
    bool bShown = false;   // 20261015 ZJH 露成了页签、带开放名、算「+」加的
    for (const WsParamTab& t : me.vecParams) {
        if (t.strKey == strHidden) bShown = t.strExposed == QStringLiteral("藏着的") && t.bExtra && t.eKind == WsTabKind::Number;
        else CHECK(t.strExposed.isEmpty());   // 20261015 ZJH 没开放的不带
    }
    CHECK(bShown);
    CHECK_FALSE(me.lstMoreParams.contains(strHidden));
    // 20261015 ZJH 结果：卡尺缺省不露的第一个结果开放了也露；露着的「量测值」开放了带开放名
    Flow f = demo();
    const QString strHiddenR = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {}, lastValue).lstMoreResults.first();
    ExposeItem ir;   // 20261015 ZJH 缺省不露的结果
    ir.eKind = ExposeKind::Result;
    ir.strRef = strHiddenR;
    ir.strName = QStringLiteral("藏着的结果");
    ir.eType = ExposeType::Real;
    ExposeItem iv = ir;   // 20261015 ZJH 露着的量测值
    iv.strRef = QStringLiteral("value");
    iv.strName = QStringLiteral("量测值");
    iv.nSlot = 1;
    writeNodeExposes(*f.node(QStringLiteral("卡尺")), {ir, iv});
    const WsModel mc = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {}, lastValue);
    bool bHiddenShown = false;   // 20261015 ZJH 缺省不露的露了
    bool bValueNamed = false;    // 20261015 ZJH 露着的带上开放名
    for (const WsResultTab& r : mc.vecResults) {
        if (r.strField == strHiddenR) bHiddenShown = r.strExposed == QStringLiteral("藏着的结果") && r.bExtra;
        if (r.strField == QStringLiteral("value")) bValueNamed = r.strExposed == QStringLiteral("量测值");
    }
    CHECK(bHiddenShown);
    CHECK(bValueNamed);
    CHECK_FALSE(mc.lstMoreResults.contains(strHiddenR));
    // 20261015 ZJH 群组（卡尺 + 斑点）：卡尺开放过的结果照露，带成员与开放名
    const WsModel mg = buildGroupWorkspace(f, reg(), QStringLiteral("组"), {QStringLiteral("卡尺"), QStringLiteral("斑点")}, {}, {}, lastValue);
    REQUIRE(mg.bValid);
    bool bGroupShown = false;   // 20261015 ZJH 群组里露着
    for (const WsResultTab& r : mg.vecResults) {
        if (r.strOwner == QStringLiteral("卡尺") && r.strField == strHiddenR) bGroupShown = r.strExposed == QStringLiteral("藏着的结果") && r.bExtra;   // 20261015 ZJH Q13c 评审 V37：算「+」加的
    }
    CHECK(bGroupShown);
}

// 20261015 ZJH Q13c 评审 B-M2：专家档的数值参数（模板的 delayMs）从页面开放了，工作区照样露成页签、带开放名
TEST_CASE("Q13c review workspace: an exposed expert-tier number is shown as a tab") {
    Flow f;
    f.nodes << mk(QStringLiteral("模"), QStringLiteral("Template"));
    ExposeItem it;   // 20261015 ZJH delayMs 是专家档整数参数
    it.eKind = ExposeKind::Param;
    it.strRef = QStringLiteral("delayMs");
    it.strName = QStringLiteral("延时");
    it.eType = ExposeType::DInt;
    writeNodeExposes(f.nodes[0], {it});
    const WsModel m = buildWorkspace(f, reg(), QStringLiteral("模"), {}, {}, lastValue);
    bool bShown = false;   // 20261015 ZJH 露了、带开放名
    for (const WsParamTab& t : m.vecParams) {
        if (t.strKey == QStringLiteral("delayMs")) bShown = t.eKind == WsTabKind::Number && t.strExposed == QStringLiteral("延时");
    }
    CHECK(bShown);
}
