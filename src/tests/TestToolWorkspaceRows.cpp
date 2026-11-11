// 20261011 ZJH Q2b-T5 工具工作区显示模型的用例（设计 §4.1）：参数页签（图像 / 引用 / 常用数值、「+」加的）、结果页签、前序与后续卡片（数据、基准）、触发卡片
#include <doctest/doctest.h>
#include "CheckItem.h"   // 20261011 ZJH Q2d-T11：abi::kFieldOk
#include "ITool.h"       // 20261104 ZJH P2a：右栏侦察算子
#include "PluginHost.h"
#include "SolutionInterface.h"   // 20261015 ZJH Q13c-T3：节点上的开放标记
#include "ToolRegistry.h"
#include "ToolWorkspaceRows.h"
#include "PlcEdit.h"             // 20261101 ZJH P2：PLC 读 / 写在工具面板上的纯逻辑
#include "CommConfig.h"          // 20261101 ZJH P2-2：新建通道写出的 JSON 要被 CommConfig 原样读回（用例直接用它当校验函数）
#include "AssemblyAssembler.h"   // 20261101 ZJH P2-1：asmWordChannels（通道候选与它同口径）

#include <QCoreApplication>
#include <QJsonArray>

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

// 20261011 ZJH 图像源 → 形状匹配 → 几何运算 → {卡尺, 斑点} → 判定；判定点名卡尺与斑点、规则 1 读卡尺的量测值（20261103 ZJH 中间原是位置修正，随它删掉换成同样有 nodeA 引用的几何运算）
Flow demo() {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"))
            << mk(QStringLiteral("几何运算"), QStringLiteral("GeoCalc")) << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"))
            << mk(QStringLiteral("斑点"), QStringLiteral("Blob")) << mk(QStringLiteral("判定"), QStringLiteral("Judge"));
    f.nodes[2].params.set(QStringLiteral("nodeA"), QStringLiteral("形状匹配"));
    f.nodes[5].params.set(QStringLiteral("useNodes"), QStringLiteral("卡尺;斑点"));
    f.nodes[5].params.set(QStringLiteral("rule1Left"), QStringLiteral("卡尺.value"));
    link(f, QStringLiteral("图像源"), QStringLiteral("形状匹配"));
    link(f, QStringLiteral("形状匹配"), QStringLiteral("几何运算"));
    link(f, QStringLiteral("几何运算"), QStringLiteral("卡尺"));
    link(f, QStringLiteral("几何运算"), QStringLiteral("斑点"));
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
    // 20261104 ZJH P2b：这里钉的是旧样子（WsLayout::Classic 缺省：装配节点工作区、独立编辑器）——检测排法（现场档全上卡）见文件末尾 P2b 那几例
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
    int nNumR = 0;   // 20261021 ZJH Q17-P1（取舍 D-d）：数的是缺省露出的可编辑页签（不只数值；训练区与连接器不算）
    for (const WsParamTab& t : mr.vecParams) nNumR += (!t.bExtra && !t.bTraining && t.eKind != WsTabKind::Image && t.eKind != WsTabKind::Ref) ? 1 : 0;
    CHECK(nNumR <= kWsBasicParams);   // 20261011 ZJH 至多三个（这个工具「+」里还有，可能是别的档的）
    // 20261011 ZJH 「+」加一个：成了页签、带 bExtra、不再在候选里
    const QString strExtra = mr.lstMoreParams.first();
    const WsModel m2 = buildWorkspace(fr, reg(), QStringLiteral("T"), {strExtra}, {}, lastValue);
    bool bFound = false;
    for (const WsParamTab& t : m2.vecParams) {
        if (t.strKey == strExtra) bFound = t.bExtra;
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
    // 20261011 ZJH 卡尺跟随基准、第一前驱是几何运算：前序有一张基准卡片（页签键空）；几何运算的后续里有卡尺
    const WsModel mCal = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {}, lastValue);
    CHECK(hasCard(mCal.vecPred, QStringLiteral("几何运算"), QString()));
    CHECK(hasCard(mCal.vecSucc, QStringLiteral("判定"), QStringLiteral("value")));   // 20261011 ZJH 判定的规则读卡尺.value
    const WsModel mFix = buildWorkspace(f, reg(), QStringLiteral("几何运算"), {}, {}, lastValue);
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
    // 20261011 ZJH 卡片：只连组外；两个成员都跟几何运算接力的基准——只留一张
    int nBase = 0;
    for (const WsCard& c : m.vecPred) {
        CHECK_FALSE(lstMembers.contains(c.strNode));
        if (c.strNode == QStringLiteral("几何运算") && c.strTabKey.isEmpty()) ++nBase;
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

namespace {
// 20261021 ZJH Q17-P1：某键的参数页签（没有 = 空指针）
const WsParamTab* tabOf(const WsModel& m, const QString& strKey) {
    for (const WsParamTab& t : m.vecParams) {
        if (t.strKey == strKey) return &t;
    }
    return nullptr;
}
// 20261021 ZJH Q17-P1：「+」候选里某键的那一项（没有 = 空指针）
const WsMoreItem* moreOf(const WsModel& m, const QString& strKey) {
    for (const WsMoreItem& it : m.vecMoreParams) {
        if (it.strKey == strKey) return &it;
    }
    return nullptr;
}
}  // namespace

TEST_CASE("Q17-P1 workspace tabs: every editable kind becomes a tab, the first three editable field-tier params show by default, regions go to the training area, the + list is grouped by tier with labels and values") {
    // 20261104 ZJH P2b：旧样子（WsLayout::Classic 缺省）的封顶三个与「+」分组；检测排法的同一个工具见「P2b field layout」那一例
    // 20261021 ZJH 颜色识别：现场档 roi(区域) cells(整数) cellAxis(下拉) teachName(文字) minScore minRatio(小数) showName(开关)；
    //   判定档 expect(文字)；专家档 classes(文字) noiseAug(小数) imageFrom(输入图，走连接器)
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("颜色"), QStringLiteral("ColorRecognize"));
    link(f, QStringLiteral("图像源"), QStringLiteral("颜色"));
    const WsModel m = buildWorkspace(f, reg(), QStringLiteral("颜色"), {}, {}, lastValue);
    REQUIRE(m.bValid);
    // 20261021 ZJH ① 缺省露出：可编辑的前三个（数值 / 下拉 / 文字各一），种类对
    const WsParamTab* pCells = tabOf(m, QStringLiteral("cells"));
    const WsParamTab* pAxis = tabOf(m, QStringLiteral("cellAxis"));
    const WsParamTab* pName = tabOf(m, QStringLiteral("teachName"));
    REQUIRE(pCells != nullptr);
    REQUIRE(pAxis != nullptr);
    REQUIRE(pName != nullptr);
    CHECK(pCells->eKind == WsTabKind::Number);
    CHECK(pAxis->eKind == WsTabKind::Enum);
    CHECK(pAxis->lstEnumValues == QStringList{QStringLiteral("cols"), QStringLiteral("rows")});
    CHECK(pAxis->lstEnumTexts.size() == 2);
    CHECK(pAxis->varValue.toString() == QStringLiteral("cols"));
    CHECK(pName->eKind == WsTabKind::Text);
    CHECK(pName->varValue.toString() == QStringLiteral("颜色1"));
    CHECK(pName->strTier == QStringLiteral("现场"));
    CHECK(tabOf(m, QStringLiteral("minScore")) == nullptr);   // 20261021 ZJH 第四个可编辑的不露
    CHECK(tabOf(m, QStringLiteral("showName")) == nullptr);
    // 20261021 ZJH ② 区域进右上训练区（不算进三个）
    const WsParamTab* pRoi = tabOf(m, QStringLiteral("roi"));
    REQUIRE(pRoi != nullptr);
    CHECK(pRoi->eKind == WsTabKind::Roi);
    CHECK(pRoi->bTraining);
    // 20261021 ZJH ③ 输入图仍是图像页签（连接器），不进「+」
    REQUIRE(tabOf(m, QStringLiteral("imageFrom")) != nullptr);
    CHECK(tabOf(m, QStringLiteral("imageFrom"))->eKind == WsTabKind::Image);
    CHECK(moreOf(m, QStringLiteral("imageFrom")) == nullptr);
    // 20261021 ZJH ④ 「+」：现场档剩下的、判定档、专家档，带档名、中文名（插件原文）与此刻的值；顺序 = 现场在前、判定、专家
    const WsMoreItem* pMinScore = moreOf(m, QStringLiteral("minScore"));
    const WsMoreItem* pShow = moreOf(m, QStringLiteral("showName"));
    const WsMoreItem* pExpect = moreOf(m, QStringLiteral("expect"));
    const WsMoreItem* pNoise = moreOf(m, QStringLiteral("noiseAug"));
    REQUIRE(pMinScore != nullptr);
    REQUIRE(pShow != nullptr);
    REQUIRE(pExpect != nullptr);
    REQUIRE(pNoise != nullptr);
    CHECK(pMinScore->strTier == QStringLiteral("现场"));
    CHECK(pMinScore->strLabel == QStringLiteral("像素分数下限"));
    CHECK(pMinScore->strValue == QStringLiteral("0.010"));
    CHECK(pShow->strTier == QStringLiteral("现场"));
    CHECK(pExpect->strTier == QStringLiteral("判定"));
    CHECK(pNoise->strTier == QStringLiteral("专家"));
    int nIdxShow = -1, nIdxExpect = -1, nIdxNoise = -1;
    for (int i = 0; i < m.vecMoreParams.size(); ++i) {
        if (m.vecMoreParams[i].strKey == QStringLiteral("showName")) nIdxShow = i;
        if (m.vecMoreParams[i].strKey == QStringLiteral("expect")) nIdxExpect = i;
        if (m.vecMoreParams[i].strKey == QStringLiteral("noiseAug")) nIdxNoise = i;
    }
    CHECK(nIdxShow < nIdxExpect);
    CHECK(nIdxExpect < nIdxNoise);
    CHECK(m.lstMoreParams.size() == m.vecMoreParams.size());   // 20261021 ZJH 键表与候选项同序同数
    // 20261021 ZJH ⑤ 「+」加开关与判定档文字：成了页签、种类对、带 bExtra、不再在候选里
    const WsModel m2 = buildWorkspace(f, reg(), QStringLiteral("颜色"), {QStringLiteral("showName"), QStringLiteral("expect")}, {}, lastValue);
    const WsParamTab* pShowTab = tabOf(m2, QStringLiteral("showName"));
    const WsParamTab* pExpectTab = tabOf(m2, QStringLiteral("expect"));
    REQUIRE(pShowTab != nullptr);
    REQUIRE(pExpectTab != nullptr);
    CHECK(pShowTab->eKind == WsTabKind::Bool);
    CHECK(pShowTab->varValue.toBool());
    CHECK(pShowTab->bExtra);
    CHECK(pExpectTab->eKind == WsTabKind::Text);
    CHECK(pExpectTab->strTier == QStringLiteral("判定"));
    CHECK(moreOf(m2, QStringLiteral("showName")) == nullptr);
    CHECK(moreOf(m2, QStringLiteral("expect")) == nullptr);
}

TEST_CASE("Q17-P1 workspace tabs: hidden-tier params are never offered, params hidden by a dependency chain are not offered, buttons go to the training area") {
    // 20261021 ZJH 卡尺：节距两个判定参数依赖「取对」（最宽 / 全部显示），取对又依赖「量测模式」（边对才显示）
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    link(f, QStringLiteral("图像源"), QStringLiteral("卡尺"));
    f.nodes[1].params.set(QStringLiteral("pairSelect"), QStringLiteral("all"));
    const WsModel mPairs = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {}, lastValue);
    REQUIRE(moreOf(mPairs, QStringLiteral("pitchMinMin")) != nullptr);
    CHECK(moreOf(mPairs, QStringLiteral("pitchMinMin"))->strTier == QStringLiteral("判定"));
    f.nodes[1].params.set(QStringLiteral("mode"), QStringLiteral("pos"));   // 20261021 ZJH 单边：取对藏了，节距跟着藏（值仍是「全部」）
    const WsModel mPos = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {}, lastValue);
    CHECK(moreOf(mPos, QStringLiteral("pitchMinMin")) == nullptr);
    CHECK(moreOf(mPos, QStringLiteral("pairSelect")) == nullptr);
    CHECK(tabOf(mPos, QStringLiteral("pairSelect")) == nullptr);
    // 20261021 ZJH 隐藏档：任何工具都不进「+」、不露页签
    for (const QString& strType : reg().typeNames()) {
        Flow g;
        g.nodes << mk(QStringLiteral("T"), strType);
        const WsModel mt = buildWorkspace(g, reg(), QStringLiteral("T"), {}, {}, lastValue);
        const QVector<abi::ParamSpec> vecSpecs = reg().paramSpecs(strType);
        for (const WsMoreItem& it : mt.vecMoreParams) {
            const abi::ParamSpec* p = specOf(vecSpecs, it.strKey);
            REQUIRE(p != nullptr);
            CHECK_MESSAGE(p->tier != abi::ParamTier::Hidden, (strType + QStringLiteral(".") + it.strKey).toStdString());
        }
        for (const WsParamTab& t : mt.vecParams) {
            const abi::ParamSpec* p = specOf(vecSpecs, t.strKey);
            if (!p || !t.strExposed.isEmpty()) continue;   // 20261021 ZJH 连接器页签可能不在规格里（不会）；开放了的照露
            CHECK_MESSAGE(p->tier != abi::ParamTier::Hidden, (strType + QStringLiteral(".") + t.strKey).toStdString());
        }
    }
    // 20261021 ZJH 按钮：形状匹配的「训练」是现场档按钮 → 训练区
    Flow s;
    s.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("匹配"), QStringLiteral("ShapeMatch"));
    link(s, QStringLiteral("图像源"), QStringLiteral("匹配"));
    const WsModel ms = buildWorkspace(s, reg(), QStringLiteral("匹配"), {}, {}, lastValue);
    const WsParamTab* pTrain = tabOf(ms, QStringLiteral("train"));
    REQUIRE(pTrain != nullptr);
    CHECK(pTrain->eKind == WsTabKind::Button);
    CHECK(pTrain->bTraining);
    // 20261021 ZJH 老工具上沿的三个数值保持原样（取舍 D-d）
    QStringList lstNums;
    for (const WsParamTab& t : ms.vecParams) {
        if (!t.bTraining && t.eKind != WsTabKind::Image && t.eKind != WsTabKind::Ref) lstNums << t.strKey;
    }
    CHECK(lstNums == QStringList{QStringLiteral("minScore"), QStringLiteral("angleStart"), QStringLiteral("angleExtent")});
}

TEST_CASE("Q17-P1 workspace tabs persisted on the node: tabs added with + are read back from the node, written only when non-empty, unknown keys are skipped") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("颜色"), QStringLiteral("ColorRecognize"));
    link(f, QStringLiteral("图像源"), QStringLiteral("颜色"));
    // 20261021 ZJH 空：不写键（老方案逐字节不变）
    writeNodeWsTabs(f.nodes[1], {}, {});
    CHECK_FALSE(f.nodes[1].extra.contains(QStringLiteral("wsTabs")));
    writeNodeWsTabs(f.nodes[1], {QStringLiteral("showName"), QStringLiteral("没有这个键")}, {QStringLiteral("ok")});   // 20261021 ZJH ok 不在缺省露出的前四个里
    REQUIRE(f.nodes[1].extra.contains(QStringLiteral("wsTabs")));
    QStringList lstP, lstR;
    readNodeWsTabs(f.nodes[1], &lstP, &lstR);
    CHECK(lstP == QStringList{QStringLiteral("showName"), QStringLiteral("没有这个键")});
    CHECK(lstR == QStringList{QStringLiteral("ok")});
    // 20261021 ZJH 工作区按节点上存的露页签（不用会话里再加一次）；不认识的键跳过
    const WsModel m = buildWorkspace(f, reg(), QStringLiteral("颜色"), {}, {}, lastValue);
    const WsParamTab* pShow = tabOf(m, QStringLiteral("showName"));
    REQUIRE(pShow != nullptr);
    CHECK(pShow->bExtra);
    CHECK(tabOf(m, QStringLiteral("没有这个键")) == nullptr);
    bool bOkTab = false;
    for (const WsResultTab& r : m.vecResults) bOkTab = bOkTab || (r.strField == QStringLiteral("ok") && r.bExtra);
    CHECK(bOkTab);
    // 20261021 ZJH 清空：删键
    writeNodeWsTabs(f.nodes[1], {}, {});
    CHECK_FALSE(f.nodes[1].extra.contains(QStringLiteral("wsTabs")));
}

// 20261021 ZJH Q17 评审（B-F6 / B-F5 / A-5 / B-F3）：只收奇数的步长 2、悬停带说明与范围、下拉留规格原值、引用格式的文字页签记格式
TEST_CASE("Q17 review: odd-only tabs step by two with a full hover, enum tabs keep the raw spec values, reference-format text tabs carry their format") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("二值"), QStringLiteral("Binarize"))
            << mk(QStringLiteral("发送"), QStringLiteral("SendResult"));
    f.nodes[1].params.set(QStringLiteral("method"), QStringLiteral("dynamic"));   // 20261021 ZJH 动态阈值：邻域尺寸才显示
    link(f, QStringLiteral("图像源"), QStringLiteral("二值"));
    link(f, QStringLiteral("二值"), QStringLiteral("发送"));
    const WsModel m = buildWorkspace(f, reg(), QStringLiteral("二值"), {QStringLiteral("maskSize")}, {}, lastValue);
    const WsParamTab* pMask = tabOf(m, QStringLiteral("maskSize"));
    REQUIRE(pMask != nullptr);
    CHECK(pMask->bOddOnly);
    CHECK(pMask->dStep == 2.0);                                         // 20261021 ZJH 原来 1：15 往下点得 14、被拨回 15，永远走不动
    CHECK(pMask->strHover.contains(QStringLiteral("只能取奇数")));
    CHECK(pMask->strHover.contains(QStringLiteral("maskSize")));       // 20261021 ZJH 键名
    CHECK(pMask->strHover.contains(QStringLiteral("3")));              // 20261021 ZJH 范围下限
    const WsParamTab* pMethod = tabOf(m, QStringLiteral("method"));
    REQUIRE(pMethod != nullptr);
    CHECK(pMethod->lstEnumRaw.size() == pMethod->lstEnumValues.size());
    CHECK(pMethod->lstEnumRaw.value(2).toString() == QStringLiteral("dynamic"));
    CHECK(pMethod->nRefFormat < 0);                                    // 20261021 ZJH 下拉不是引用
    const WsModel ms = buildWorkspace(f, reg(), QStringLiteral("发送"), {QStringLiteral("template")}, {}, lastValue);
    const WsParamTab* pTpl = tabOf(ms, QStringLiteral("template"));
    REQUIRE(pTpl != nullptr);
    CHECK(pTpl->eKind == WsTabKind::Text);
    CHECK(pTpl->nRefFormat == static_cast<int>(quartz::vision::NodeRefFormat::Template));   // 20261021 ZJH 发送模板：右键「选引用…」、写之前过引用闸
}

// 20261021 ZJH Q17 变异 R1（评审 T22）：显隐沿依赖链往上——上一层藏着下一层也藏；依赖键不在本工具（规格里没有）时按显示算；写成环不死循环
TEST_CASE("Q17 review: tab visibility follows the dependency chain, a dependency key outside the tool counts as shown, a cycle terminates") {
    abi::ParamSpec a, b, c;   // 20261021 ZJH a 依赖 b = on，b 依赖 c = yes
    a.strKey = QStringLiteral("a");
    a.strDependKey = QStringLiteral("b");
    a.lstShowWhen = {QStringLiteral("on")};
    b.strKey = QStringLiteral("b");
    b.type = abi::ParamType::Enum;
    b.strDependKey = QStringLiteral("c");
    b.lstShowWhen = {QStringLiteral("yes")};
    c.strKey = QStringLiteral("c");
    c.type = abi::ParamType::Enum;
    const QVector<abi::ParamSpec> vecChain{a, b, c};
    abi::ParamSet p;
    p.set(QStringLiteral("b"), QStringLiteral("on"));
    p.set(QStringLiteral("c"), QStringLiteral("yes"));
    CHECK(wsParamVisible(a, vecChain, p));
    p.set(QStringLiteral("c"), QStringLiteral("no"));
    CHECK_FALSE(wsParamVisible(a, vecChain, p));   // 20261021 ZJH b 藏着：a 跟着藏（虽然 b 的值是 on）
    abi::ParamSpec d;   // 20261021 ZJH 依赖键不在本工具的规格里，参数里却有值
    d.strKey = QStringLiteral("d");
    d.strDependKey = QStringLiteral("elsewhere");
    d.lstShowWhen = {QStringLiteral("x")};
    abi::ParamSet pd;
    pd.set(QStringLiteral("elsewhere"), QStringLiteral("x"));
    CHECK(wsParamVisible(d, QVector<abi::ParamSpec>{d}, pd));   // 20261021 ZJH 同属性面板：按显示算
    abi::ParamSpec e, g;   // 20261021 ZJH e ↔ g 互相依赖
    e.strKey = QStringLiteral("e");
    e.strDependKey = QStringLiteral("g");
    e.lstShowWhen = {QStringLiteral("1")};
    g.strKey = QStringLiteral("g");
    g.strDependKey = QStringLiteral("e");
    g.lstShowWhen = {QStringLiteral("1")};
    abi::ParamSet pe;
    pe.set(QStringLiteral("e"), QStringLiteral("1"));
    pe.set(QStringLiteral("g"), QStringLiteral("1"));
    (void)wsParamVisible(e, QVector<abi::ParamSpec>{e, g}, pe);   // 20261021 ZJH 能返回就算过（深度上限 8）
    CHECK(true);
}

// 20261024 ZJH P2-a5（设计 §1 a5，原型 v13）：小标「方案 / 配方」与合成同一口径——连线随方案、其余参数随配方、按钮不标
TEST_CASE("P2-a5 workspace scope tags: connection tabs are solution, value tabs recipe, buttons none; group tabs follow the member's type; clearWsScopes clears all") {
    const Flow f = demo();
    const WsModel mCal = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {}, lastValue);
    REQUIRE(mCal.bValid);
    int nRecipe = 0;   // 20261024 ZJH 标配方的页签数
    for (const WsParamTab& t : mCal.vecParams) {
        CAPTURE(t.strKey.toStdString());
        if (t.eKind == WsTabKind::Image || t.eKind == WsTabKind::Ref) CHECK(t.eScope == WsScope::Solution);
        else if (t.eKind == WsTabKind::Button) CHECK(t.eScope == WsScope::None);
        else { CHECK(t.eScope == WsScope::Recipe); ++nRecipe; }
    }
    CHECK(nRecipe > 0);
    const WsModel mJudge = buildWorkspace(f, reg(), QStringLiteral("判定"), {}, {}, lastValue);
    bool bUseNodes = false;   // 20261024 ZJH 点名（节点名表）也是连线
    for (const WsParamTab& t : mJudge.vecParams) {
        if (t.strKey == QStringLiteral("useNodes")) { bUseNodes = true; CHECK(t.eScope == WsScope::Solution); }
    }
    CHECK(bUseNodes);
    // 20261024 ZJH 发送模板是文字页签里夹着引用：随配方（不是连线）
    Flow fs = demo();
    fs.nodes << mk(QStringLiteral("发送"), QStringLiteral("SendResult"));
    const WsModel mSend = buildWorkspace(fs, reg(), QStringLiteral("发送"), {QStringLiteral("template")}, {}, lastValue);
    bool bTemplate = false;   // 20261024 ZJH 模板页签在
    for (const WsParamTab& t : mSend.vecParams) {
        if (t.strKey == QStringLiteral("template")) { bTemplate = true; CHECK(t.eScope == WsScope::Recipe); }
    }
    CHECK(bTemplate);
    // 20261024 ZJH 按钮（训练这类）：挑一个训练区里有按钮的工具
    bool bButton = false;
    for (const QString& strType : reg().typeNames()) {
        Flow g;
        g.nodes << mk(QStringLiteral("T"), strType);
        for (const WsParamTab& t : buildWorkspace(g, reg(), QStringLiteral("T"), {}, {}, lastValue).vecParams) {
            if (t.eKind != WsTabKind::Button) continue;
            bButton = true;
            CHECK(t.eScope == WsScope::None);
        }
        if (bButton) break;
    }
    CHECK(bButton);
    // 20261024 ZJH 群组：页签按所属成员的类型定
    const WsModel mGroup = buildGroupWorkspace(f, reg(), QStringLiteral("组合"), {QStringLiteral("卡尺"), QStringLiteral("斑点")}, {}, {}, lastValue);
    REQUIRE(mGroup.bValid);
    bool bGroupConn = false;   // 20261024 ZJH 有一个成员的连线页签
    for (const WsParamTab& t : mGroup.vecParams) {
        CAPTURE(t.tabId().toStdString());
        CHECK_FALSE(t.strOwner.isEmpty());
        if (t.eKind == WsTabKind::Image || t.eKind == WsTabKind::Ref) { bGroupConn = true; CHECK(t.eScope == WsScope::Solution); }
        else if (t.eKind != WsTabKind::Button) CHECK(t.eScope == WsScope::Recipe);
    }
    CHECK(bGroupConn);
    // 20261024 ZJH 老的单文件方案：编辑器清掉
    WsModel mClear = mCal;
    clearWsScopes(mClear);
    for (const WsParamTab& t : mClear.vecParams) CHECK(t.eScope == WsScope::None);
    CHECK_FALSE(mClear == mCal);   // 20261024 ZJH 小标变了算模型变了（要重建）
}

// ============================================================================
// 20261101 ZJH P2（用户 11-01 现场走查「输出在界面上能配完」）：PLC 读 / 写在工具面板上的纯逻辑
// ============================================================================

namespace {
// 20261101 ZJH 一条通道（只写名字与协议类型：候选只看这两个键）
QJsonObject plcCh(const QString& strName, const QString& strType) {
    return QJsonObject{{QStringLiteral("name"), strName}, {QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), strType}}}};   // 20261101 ZJH 名字 + 协议
}
// 20261101 ZJH 用例里的校验函数 = 组合根注入的那一个（CommConfig::fromJson）
bool plcCheck(const QJsonObject& comm, QString* pErr) {
    comm::CommConfig cfg;                                 // 20261101 ZJH 读出来的（不用）
    return comm::CommConfig::fromJson(comm, &cfg, pErr);  // 20261101 ZJH 过不过
}
}   // namespace

// 20261101 ZJH P2-1：通道下拉的候选——comm 段里能读写寄存器的通道，口径与 10应用 asmWordChannels 一字不差（09 不能依赖 10，自己只读名字与协议类型）
TEST_CASE("P2-1 PLC channel choices: word-capable channels of the comm section in order, the same as asmWordChannels; a value missing from them is shown tagged") {
    // 20261102 ZJH 六种协议各一条（第 3 刀 P3：pcLinkBv 随 BV 删了），外加一条空名、一条缺协议（缺省 modbusTcp）
    QJsonArray arr;
    arr << plcCh(QStringLiteral("mb"), QStringLiteral("modbusTcp")) << plcCh(QStringLiteral("rtu"), QStringLiteral("modbusRtu"))
        << plcCh(QStringLiteral("mc"), QStringLiteral("mc3e")) << plcCh(QStringLiteral("kv"), QStringLiteral("pcLink"))
        << plcCh(QStringLiteral("up"), QStringLiteral("ascii"))
        << plcCh(QStringLiteral("arm"), QStringLiteral("text")) << plcCh(QStringLiteral("  "), QStringLiteral("modbusTcp"))
        << QJsonObject{{QStringLiteral("name"), QStringLiteral("dflt")}};
    const QJsonObject comm{{QStringLiteral("channels"), arr}};   // 20261101 ZJH comm 段
    const QStringList lstWant{QStringLiteral("mb"), QStringLiteral("rtu"), QStringLiteral("mc"), QStringLiteral("kv"), QStringLiteral("dflt")};
    CHECK(plcWordChannels(comm) == lstWant);                         // 20261101 ZJH 去掉 ascii / text 与空名
    CHECK(plcWordChannels(comm) == app::asmWordChannels(comm));      // 20261101 ZJH 与装配那一份同口径
    CHECK(plcWordChannels(QJsonObject()).isEmpty());                 // 20261101 ZJH 没有 comm 段：没有候选
    CHECK(isPlcTool(QStringLiteral("PlcWrite")));
    CHECK(isPlcTool(QStringLiteral("PlcRead")));
    CHECK_FALSE(isPlcTool(QStringLiteral("SendResult")));
    // 20261101 ZJH 格上的字：空 → 说怎么做；在候选里 → 名字；不在 → 名字 + 标注
    CHECK(plcChannelShown(QString(), lstWant) == QString::fromUtf8("点这里选"));
    CHECK(plcChannelShown(QStringLiteral("mc"), lstWant) == QStringLiteral("mc"));
    CHECK(plcChannelShown(QStringLiteral("old"), lstWant) == QString::fromUtf8("old（方案里没有这个通道）"));
}

// 20261101 ZJH P2-2：新建 PLC 通道——缺省名字自增不撞名；写出的一条 CommConfig 原样读回；校验先过 CommConfig、不过点名哪一项
TEST_CASE("P2-2 new PLC channel: default name skips used names, the written channel round-trips through CommConfig unchanged, and a failing check names the field") {
    QJsonArray arr;   // 20261101 ZJH 方案里已有 PLC1（大写）、plc2（小写）、一条文本通道 arm
    arr << QJsonObject{{QStringLiteral("name"), QStringLiteral("PLC1")}, {QStringLiteral("transport"), QJsonObject{{QStringLiteral("host"), QStringLiteral("10.0.0.1")}, {QStringLiteral("port"), 502}}}}
        << QJsonObject{{QStringLiteral("name"), QStringLiteral("plc2")}, {QStringLiteral("transport"), QJsonObject{{QStringLiteral("host"), QStringLiteral("10.0.0.2")}, {QStringLiteral("port"), 502}}}}
        << QJsonObject{{QStringLiteral("name"), QStringLiteral("arm")}, {QStringLiteral("transport"), QJsonObject{{QStringLiteral("host"), QStringLiteral("10.0.0.3")}, {QStringLiteral("port"), 6000}}},
                       {QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), QStringLiteral("text")}}}};
    const QJsonObject comm{{QStringLiteral("channels"), arr}};   // 20261101 ZJH comm 段
    REQUIRE(plcCheck(comm, nullptr));                            // 20261101 ZJH 原有的配置是好的
    CHECK(nextPlcChannelName(QJsonObject()) == QStringLiteral("PLC1"));   // 20261101 ZJH 空方案：PLC1
    CHECK(nextPlcChannelName(comm) == QStringLiteral("PLC3"));            // 20261101 ZJH PLC1、plc2 都占了（不分大小写）
    // 20261101 ZJH 协议表：只列能读写寄存器的，显示名有 Modbus TCP / 三菱 MC 3E / Modbus RTU
    QStringList lstTexts;
    for (const PlcProtocolInfo& info : plcProtocols()) lstTexts << info.strText;
    CHECK(lstTexts.contains(QStringLiteral("Modbus TCP")));
    CHECK(lstTexts.contains(QString::fromUtf8("三菱 MC 3E")));
    CHECK(lstTexts.contains(QString::fromUtf8("Modbus RTU（串口）")));
    CHECK(plcProtocolOf(QStringLiteral("modbusTcp")).nDefaultPort == 502);
    // 20261101 ZJH 网口与串口各写一条：CommConfig 读进去再写出来，与写进去的一字不差
    PlcChannelForm fNet;                                                  // 20261101 ZJH Modbus TCP
    fNet.strName = QStringLiteral("PLC3");
    fNet.strHost = QStringLiteral("192.168.0.10");
    fNet.nUnitId = 3;
    PlcChannelForm fSer;                                                  // 20261101 ZJH Modbus RTU
    fSer.strName = QStringLiteral("RTU1");
    fSer.strProtocol = QStringLiteral("modbusRtu");
    fSer.strSerialPort = QStringLiteral("COM3");
    fSer.nBaud = 19200;
    PlcChannelForm fBoard;                                                // 20261110 ZJH 三菱 CC-Link IE 板卡
    fBoard.strName = QStringLiteral("CCL1");
    fBoard.strProtocol = QStringLiteral("melsecBoard");
    fBoard.nBoardStation = 2;
    CHECK(lstTexts.contains(QString::fromUtf8("三菱 CC-Link IE 板卡")));
    CHECK(plcChannelJson(fBoard).value(QStringLiteral("protocol")).toObject().value(QStringLiteral("type")).toString() == QStringLiteral("mc3e"));   // 20261110 ZJH 写进 comm 段的协议是 mc3e
    CHECK(plcChannelSummary(fBoard) == QString::fromUtf8("三菱 CC-Link IE 板卡 通道 151，网络 1 站 2"));
    for (const PlcChannelForm& f : {fNet, fSer, fBoard}) {
        const QJsonObject oCh = plcChannelJson(f);                        // 20261101 ZJH 写出的一条
        const QJsonObject commNew = commWithChannel(comm, oCh);            // 20261101 ZJH 接在后面
        comm::CommConfig cfg;
        QString strErr;
        REQUIRE_MESSAGE(comm::CommConfig::fromJson(commNew, &cfg, &strErr), strErr.toStdString());
        REQUIRE(cfg.channels.size() == 4);
        CHECK(cfg.toJson().value(QStringLiteral("channels")).toArray().at(3).toObject() == oCh);   // 20261101 ZJH 往返不变
        CHECK(plcChannelProblem(f, comm, plcCheck, nullptr).isEmpty());   // 20261101 ZJH 校验过
    }
    CHECK(plcChannelSummary(fNet) == QStringLiteral("Modbus TCP 192.168.0.10:502"));
    // 20261101 ZJH 校验不过：点名哪一项
    const auto fnField = [&](const PlcChannelForm& f) {
        QString strField;                                                 // 20261101 ZJH 哪一项
        const QString strWhy = plcChannelProblem(f, comm, plcCheck, &strField);   // 20261101 ZJH 原因
        CHECK_FALSE(strWhy.isEmpty());
        return strField;                                                  // 20261101 ZJH 交回哪一项
    };
    PlcChannelForm f = fNet;
    f.strName = QStringLiteral("PLC1");   // 20261101 ZJH 撞名
    CHECK(fnField(f) == QStringLiteral("name"));
    f = fNet;
    f.strName.clear();                    // 20261101 ZJH 没名字
    CHECK(fnField(f) == QStringLiteral("name"));
    f = fNet;
    f.strHost.clear();                    // 20261101 ZJH 网口没 IP
    CHECK(fnField(f) == QStringLiteral("host"));
    f = fSer;
    f.strSerialPort.clear();              // 20261101 ZJH 串口没串口名
    CHECK(fnField(f) == QStringLiteral("serial"));
    f = fBoard;
    f.nBoardStation = 300;                // 20261110 ZJH 板卡站号越界
    CHECK(fnField(f) == QStringLiteral("boardStation"));
    QString strNoCheck;                 // 20261101 ZJH 没接校验：不能建
    CHECK_FALSE(plcChannelProblem(fNet, comm, CommCheckFn(), &strNoCheck).isEmpty());
}

// 20261101 ZJH P2-3：分配表在工作区写摘要——「N 项 · D起–D止」/「点这里选要写的结果」，读不了也不露原文；页签不再按 JSON 弹原文编辑框
TEST_CASE("P2-3 PLC rows summary: N items with the address span from the start address, an empty table says pick results, unreadable text never shows raw JSON, and the workspace tab carries the summary") {
    CHECK(plcAddrText(100, 1) == QStringLiteral("D100"));
    CHECK(plcAddrText(101, 2) == QString::fromUtf8("D101–D102"));
    CHECK(plcRowsSummary(QStringLiteral("[]"), 100) == QString::fromUtf8("点这里选要写的结果"));
    CHECK(plcRowsSummary(QString(), 100) == QString::fromUtf8("点这里选要写的结果"));
    const QString strRows = QString::fromUtf8(R"([{"key":"卡尺.a","format":"s32"},{"key":"卡尺.b","format":"u16"},{"key":"卡尺.c","format":"f32"}])");
    CHECK(plcRowsSummary(strRows, 100) == QString::fromUtf8("3 项 · D100–D104"));
    CHECK_FALSE(plcRowsSummary(QStringLiteral("[{oops"), 100).contains(QLatin1Char('[')));   // 20261101 ZJH 坏原文不露
    CHECK(plcFormatText(QStringLiteral("s32")) == QString::fromUtf8("32 位整数"));
    // 20261101 ZJH 工作区模型：PLC 写的分配表格写摘要、不弹原文编辑框
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("写"), QStringLiteral("PlcWrite"));
    f.nodes[1].params.set(QStringLiteral("address"), 100);
    f.nodes[1].params.set(QStringLiteral("rows"), strRows);
    link(f, QStringLiteral("图像源"), QStringLiteral("写"));
    const WsModel m = buildWorkspace(f, reg(), QStringLiteral("写"), {}, {}, lastValue);
    const WsParamTab* pRows = nullptr;   // 20261101 ZJH 分配表格
    for (const WsParamTab& t : m.vecParams) {
        if (t.strKey == QStringLiteral("rows")) pRows = &t;
    }
    REQUIRE(pRows != nullptr);
    CHECK(pRows->strValue == QString::fromUtf8("3 项 · D100–D104"));
    CHECK_FALSE(pRows->bMultiLine);      // 20261101 ZJH 不再按 JSON 弹原文编辑框
}

// 20261101 ZJH P2 追加：「发送结果」的通道下拉候选——它只往能发报文的通道发：ASCII 模板与文本协议（寄存器协议发出去是乱码，从站不发字节）
TEST_CASE("P2-5 send result channel choices: only ascii / text channels of the comm section in order") {
    QJsonArray arr;   // 20261101 ZJH 各种协议各一条
    arr << plcCh(QStringLiteral("mb"), QStringLiteral("modbusTcp")) << plcCh(QStringLiteral("up"), QStringLiteral("ascii"))
        << plcCh(QStringLiteral("kv"), QStringLiteral("pcLink")) << plcCh(QStringLiteral("arm"), QStringLiteral("text")) << plcCh(QStringLiteral("  "), QStringLiteral("text"))
        << QJsonObject{{QStringLiteral("name"), QStringLiteral("dflt")}};
    const QJsonObject comm{{QStringLiteral("channels"), arr}};   // 20261101 ZJH comm 段
    CHECK(sendChannels(comm) == QStringList({QStringLiteral("up"), QStringLiteral("arm")}));   // 20261101 ZJH 只要 ascii / text，空名跳过、缺协议（modbusTcp）不算
    CHECK(sendChannels(QJsonObject()).isEmpty());
    CHECK(isSendTool(QStringLiteral("SendResult")));
    CHECK_FALSE(isSendTool(QStringLiteral("PlcWrite")));
}

// ============================================================================
// 20261104 ZJH P2a（设计 2026-11-03-quartz-field-layout-design §4 P2）：整页右栏上块的参数行——判定 / 专家 / 显示三组、组内规格顺序、
// 现场档 / 隐藏档 / 区域与按钮 / 连接器不列、依赖链不满足不列、群组为空、「未标定」判据与工作区同一个
// ============================================================================
namespace {

// 20261104 ZJH 右栏侦察算子：各档、各种类、两条依赖链（一条挂在现场档上、一条挂在专家档开关上并再往下挂一层）
class SideProbeTool : public abi::ITool {
public:
    QString typeName() const override { return QStringLiteral("SideProbe"); }
    QString displayName() const override { return QStringLiteral("右栏侦察"); }
    QString category() const override { return QStringLiteral("测试"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override {
        static const QVector<abi::ParamSpec> s_vec = [] {
            using T = abi::ParamTier;   // 20261104 ZJH 简写
            using P = abi::ParamType;   // 20261104 ZJH 简写
            auto fnSpec = [](const char* szKey, const char* szLabel, T eTier, P eType, const QVariant& varDef) {
                abi::ParamSpec s;   // 20261104 ZJH 一条规格
                s.strKey = QString::fromUtf8(szKey);
                s.strLabel = QString::fromUtf8(szLabel);
                s.tier = eTier;
                s.type = eType;
                s.varDefault = varDef;
                return s;
            };
            QVector<abi::ParamSpec> v;
            v << fnSpec("fieldNum", "常用数", T::Field, P::Double, 1.0);                               // 20261104 ZJH 现场档：工作区卡片，右栏不列
            abi::ParamSpec fm = fnSpec("fieldMode", "常用档", T::Field, P::Enum, QStringLiteral("x"));   // 20261104 ZJH 现场档的上游
            fm.lstEnumValue = {QStringLiteral("x"), QStringLiteral("y")};
            fm.lstEnumText = {QStringLiteral("叉"), QStringLiteral("歪")};
            v << fm;
            abi::ParamSpec jl = fnSpec("jLow", "下限", T::Judge, P::Double, -5.0);   // 20261104 ZJH 判定档数值（带单位、范围）
            jl.varMin = -100.0;
            jl.varMax = 100.0;
            jl.strSuffix = QStringLiteral("px");
            jl.strTip = QStringLiteral("量到的值不得低于它");
            v << jl;
            v << fnSpec("eBtn", "训练", T::Expert, P::Button, QVariant());   // 20261104 ZJH 专家档按钮：不列
            v << fnSpec("eLock", "锁定", T::Expert, P::Bool, false);        // 20261104 ZJH 专家档开关（下面两行的上游）
            abi::ParamSpec ep = fnSpec("eLockPos", "锁定位置", T::Expert, P::Double, 0.0);   // 20261104 ZJH 锁定开着才露
            ep.strDependKey = QStringLiteral("eLock");
            ep.lstShowWhen = {QStringLiteral("true")};
            v << ep;
            abi::ParamSpec ec = fnSpec("eChain", "锁定细调", T::Expert, P::Int, 3);   // 20261104 ZJH 挂在锁定位置上（锁定位置藏了它也藏）
            ec.strDependKey = QStringLiteral("eLockPos");
            ec.lstShowWhen = {QStringLiteral("0")};
            v << ec;
            abi::ParamSpec jm = fnSpec("jMode", "判法", T::Judge, P::Enum, QStringLiteral("a"));   // 20261104 ZJH 判定档下拉
            jm.lstEnumValue = {QStringLiteral("a"), QStringLiteral("b")};
            jm.lstEnumText = {QStringLiteral("甲"), QStringLiteral("乙")};
            v << jm;
            abi::ParamSpec jd = fnSpec("jDep", "歪档上限", T::Judge, P::Double, 9.0);   // 20261104 ZJH 挂在现场档上游：常用档 = 歪 才露
            jd.strDependKey = QStringLiteral("fieldMode");
            jd.lstShowWhen = {QStringLiteral("y")};
            v << jd;
            v << fnSpec("dShow", "画叠加", T::Display, P::Bool, true);    // 20261104 ZJH 显示档
            v << fnSpec("hSecret", "藏着的", T::Hidden, P::Double, 0.5);  // 20261104 ZJH 隐藏档：不列
            abi::ParamSpec er = fnSpec("eRoi", "区域", T::Expert, P::Roi, QVariantMap());   // 20261104 ZJH 专家档区域：不列
            er.lstEnumText = {QStringLiteral("rect1")};
            v << er;
            v << fnSpec("eNote", "备注", T::Expert, P::Text, QStringLiteral("无"));   // 20261104 ZJH 专家档文字
            return v;
        }();
        return s_vec;
    }
    QVector<abi::FieldDesc> outputFields() const override { return {}; }
    bool applyParams(const abi::ParamSet&, QString*) override { return true; }
    abi::ToolStatus run(abi::ToolContext&) override { return abi::ToolStatus::Ok; }
    void save(QJsonObject&) const override {}
    void load(const QJsonObject&) override {}
};

// 20261104 ZJH 插件 + 侦察算子的注册表（进程内只建一次）
ToolRegistry& sideReg() {
    static ToolRegistry s;
    static bool bLoaded = false;
    if (!bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s);
        QString strErr;
        s.registerTool(QStringLiteral("SideProbe"), [] { return std::unique_ptr<abi::ITool>(new SideProbeTool); }, &strErr);
        bLoaded = true;
    }
    return s;
}

// 20261104 ZJH 右栏里某一行（没有 = 空）
const WsParamTab* sideRow(const WsSideModel& m, const QString& strKey) {
    for (const WsSideGroup& g : m.vecGroups) {
        for (const WsParamTab& t : g.vecRows) {
            if (t.strKey == strKey) return &t;
        }
    }
    return nullptr;
}

// 20261104 ZJH 各组的档名（顺序）
QStringList sideTiers(const WsSideModel& m) {
    QStringList lst;
    for (const WsSideGroup& g : m.vecGroups) lst << g.strTier;
    return lst;
}

}  // namespace

TEST_CASE("P2a side params: judge / expert / display groups in that order, spec order inside, field / hidden tiers, regions and buttons left out") {
    Flow f;
    f.nodes << mk(QStringLiteral("探"), QStringLiteral("SideProbe"));
    const WsSideModel m = buildSideParams(f, sideReg(), QStringLiteral("探"));
    REQUIRE(m.bValid);
    CHECK_FALSE(m.bGroup);
    CHECK(m.strNode == QStringLiteral("探"));
    CHECK(m.strType == QStringLiteral("SideProbe"));
    // 20261104 ZJH 三组：判定 → 专家 → 显示（档名是插件原文写法）
    CHECK(sideTiers(m) == QStringList({QString::fromUtf8("判定"), QString::fromUtf8("专家"), QString::fromUtf8("显示")}));
    REQUIRE(m.vecGroups.size() == 3);
    CHECK(m.vecGroups[0].eTier == abi::ParamTier::Judge);
    CHECK(m.vecGroups[1].eTier == abi::ParamTier::Expert);
    CHECK(m.vecGroups[2].eTier == abi::ParamTier::Display);
    // 20261104 ZJH 组内规格顺序；锁定没开：锁定位置与挂在它下面的细调都不露；常用档 = 叉：歪档上限不露
    CHECK(wsSideKeys(m) == QStringList({QStringLiteral("jLow"), QStringLiteral("jMode"), QStringLiteral("eLock"), QStringLiteral("eNote"), QStringLiteral("dShow")}));
    // 20261104 ZJH 现场档、隐藏档、按钮、区域一个都不列
    for (const char* sz : {"fieldNum", "fieldMode", "hSecret", "eBtn", "eRoi"}) CHECK(sideRow(m, QString::fromLatin1(sz)) == nullptr);
    // 20261104 ZJH 行 = 工作区页签同一份：数值带单位、范围、悬停说明；下拉带取值与显示文字；开关、文字带此刻的值
    const WsParamTab* pLow = sideRow(m, QStringLiteral("jLow"));
    REQUIRE(pLow != nullptr);
    CHECK(pLow->eKind == WsTabKind::Number);
    CHECK(pLow->strLabel == QString::fromUtf8("下限"));
    CHECK(pLow->strSuffix == QStringLiteral("px"));
    CHECK(pLow->bHasRange);
    CHECK(pLow->dMin == doctest::Approx(-100.0));
    CHECK(pLow->dValue == doctest::Approx(-5.0));
    CHECK(pLow->strTier == QString::fromUtf8("判定"));
    CHECK(pLow->strHover.contains(QString::fromUtf8("量到的值不得低于它")));
    const WsParamTab* pMode = sideRow(m, QStringLiteral("jMode"));
    REQUIRE(pMode != nullptr);
    CHECK(pMode->eKind == WsTabKind::Enum);
    CHECK(pMode->lstEnumValues == QStringList({QStringLiteral("a"), QStringLiteral("b")}));
    CHECK(pMode->lstEnumTexts == QStringList({QString::fromUtf8("甲"), QString::fromUtf8("乙")}));
    const WsParamTab* pLock = sideRow(m, QStringLiteral("eLock"));
    REQUIRE(pLock != nullptr);
    CHECK(pLock->eKind == WsTabKind::Bool);
    CHECK_FALSE(pLock->varValue.toBool());
    const WsParamTab* pNote = sideRow(m, QStringLiteral("eNote"));
    REQUIRE(pNote != nullptr);
    CHECK(pNote->eKind == WsTabKind::Text);
    CHECK(pNote->varValue.toString() == QString::fromUtf8("无"));
    REQUIRE(sideRow(m, QStringLiteral("dShow")) != nullptr);
    CHECK(sideRow(m, QStringLiteral("dShow"))->eKind == WsTabKind::Bool);
    // 20261104 ZJH 工具不在：无效、一组都没有
    const WsSideModel mNone = buildSideParams(f, sideReg(), QStringLiteral("没有"));
    CHECK_FALSE(mNone.bValid);
    CHECK(mNone.vecGroups.isEmpty());
    // 20261104 ZJH 写过的值按写的出（不是缺省）；值变了模型就不相等（部件按它刷）
    f.nodes[0].params.set(QStringLiteral("jLow"), 7.5);
    const WsSideModel m2 = buildSideParams(f, sideReg(), QStringLiteral("探"));
    REQUIRE(sideRow(m2, QStringLiteral("jLow")) != nullptr);
    CHECK(sideRow(m2, QStringLiteral("jLow"))->dValue == doctest::Approx(7.5));
    CHECK_FALSE(m2 == m);
}

TEST_CASE("P2a side params: rows whose dependency chain is not met are left out and come back when the upstream value changes") {
    Flow f;
    f.nodes << mk(QStringLiteral("探"), QStringLiteral("SideProbe"));
    // 20261104 ZJH 专家档开关打开：锁定位置露、挂在它下面的细调也露（锁定位置 = 0）；顺序照规格
    f.nodes[0].params.set(QStringLiteral("eLock"), true);
    WsSideModel m = buildSideParams(f, sideReg(), QStringLiteral("探"));
    CHECK(wsSideKeys(m) == QStringList({QStringLiteral("jLow"), QStringLiteral("jMode"), QStringLiteral("eLock"), QStringLiteral("eLockPos"), QStringLiteral("eChain"),
                                        QStringLiteral("eNote"), QStringLiteral("dShow")}));
    // 20261104 ZJH 锁定位置改成非 0：细调藏（直接依赖不满足）
    f.nodes[0].params.set(QStringLiteral("eLockPos"), 2.0);
    m = buildSideParams(f, sideReg(), QStringLiteral("探"));
    CHECK(sideRow(m, QStringLiteral("eLockPos")) != nullptr);
    CHECK(sideRow(m, QStringLiteral("eChain")) == nullptr);
    // 20261104 ZJH 锁定位置回 0、关掉锁定：锁定位置藏，挂在它下面的细调跟着藏（链上一层藏了下一层也藏，值满足也不露）
    f.nodes[0].params.set(QStringLiteral("eLockPos"), 0.0);
    f.nodes[0].params.set(QStringLiteral("eLock"), false);
    m = buildSideParams(f, sideReg(), QStringLiteral("探"));
    CHECK(sideRow(m, QStringLiteral("eLockPos")) == nullptr);
    CHECK(sideRow(m, QStringLiteral("eChain")) == nullptr);
    // 20261104 ZJH 上游在现场档（工作区卡片）：常用档切到「歪」，判定组里多出歪档上限（排在判法后面，规格顺序）
    f.nodes[0].params.set(QStringLiteral("fieldMode"), QStringLiteral("y"));
    m = buildSideParams(f, sideReg(), QStringLiteral("探"));
    REQUIRE_FALSE(m.vecGroups.isEmpty());
    QStringList lstJudge;
    for (const WsParamTab& t : m.vecGroups[0].vecRows) lstJudge << t.strKey;
    CHECK(lstJudge == QStringList({QStringLiteral("jLow"), QStringLiteral("jMode"), QStringLiteral("jDep")}));
}

TEST_CASE("P2a side params: the caliper lists its limits and expert rows (the input image key is a connector, not a row), carries the exposed name and scope tag; a group has none") {
    Flow f = demo();
    WsSideModel m = buildSideParams(f, reg(), QStringLiteral("卡尺"));
    REQUIRE(m.bValid);
    const QStringList lstTiers = sideTiers(m);
    CHECK(lstTiers.size() >= 2);
    CHECK(lstTiers.value(0) == QString::fromUtf8("判定"));
    CHECK(lstTiers.value(1) == QString::fromUtf8("专家"));
    CHECK(sideRow(m, QStringLiteral("min")) != nullptr);
    CHECK(sideRow(m, QStringLiteral("max")) != nullptr);
    CHECK(sideRow(m, QStringLiteral("interpolation")) != nullptr);
    CHECK(sideRow(m, QStringLiteral("imageFrom")) == nullptr);    // 20261104 ZJH 输入图键是连接器（工作区图像页签），不当文字行
    CHECK(sideRow(m, QStringLiteral("measureRoi")) == nullptr);   // 20261104 ZJH 现场档区域
    CHECK(sideRow(m, QStringLiteral("sigma")) == nullptr);        // 20261104 ZJH 现场档数值
    // 20261104 ZJH 每一行的档都是它所在组的档；现场档一个都没有
    const QVector<abi::ParamSpec> vecSpecs = reg().paramSpecs(QStringLiteral("Caliper"));
    for (const WsSideGroup& g : m.vecGroups) {
        for (const WsParamTab& t : g.vecRows) {
            const abi::ParamSpec* p = specOf(vecSpecs, t.strKey);
            REQUIRE(p != nullptr);
            CHECK(p->tier == g.eTier);
            CHECK(p->tier != abi::ParamTier::Field);
        }
    }
    // 20261104 ZJH 小标照 wsScopeOf（判定限随配方）；老方案清成不标
    REQUIRE(sideRow(m, QStringLiteral("min")) != nullptr);
    CHECK(sideRow(m, QStringLiteral("min"))->eScope == WsScope::Recipe);
    WsSideModel mClr = m;
    clearWsSideScopes(mClr);
    REQUIRE(sideRow(mClr, QStringLiteral("min")) != nullptr);
    CHECK(sideRow(mClr, QStringLiteral("min"))->eScope == WsScope::None);
    // 20261104 ZJH 开放了的行带开放名
    ExposeItem it;
    it.eKind = ExposeKind::Param;
    it.strRef = QStringLiteral("max");
    it.strName = QStringLiteral("卡尺上限");
    it.eType = ExposeType::Real;
    writeNodeExposes(*f.node(QStringLiteral("卡尺")), {it});
    m = buildSideParams(f, reg(), QStringLiteral("卡尺"));
    REQUIRE(sideRow(m, QStringLiteral("max")) != nullptr);
    CHECK(sideRow(m, QStringLiteral("max"))->strExposed == QStringLiteral("卡尺上限"));
    REQUIRE(sideRow(m, QStringLiteral("min")) != nullptr);
    CHECK(sideRow(m, QStringLiteral("min"))->strExposed.isEmpty());
    // 20261104 ZJH 群组：有效、标群组、一组都没有；成员不足两个不成群组
    const WsSideModel mg = buildSideGroupParams(QStringLiteral("群组1"), {QStringLiteral("卡尺"), QStringLiteral("斑点")});
    CHECK(mg.bValid);
    CHECK(mg.bGroup);
    CHECK(mg.strNode == QStringLiteral("群组1"));
    CHECK(mg.vecGroups.isEmpty());
    CHECK(wsSideKeys(mg).isEmpty());
    CHECK_FALSE(buildSideGroupParams(QStringLiteral("群组1"), {QStringLiteral("卡尺")}).bValid);
}

TEST_CASE("P2a calibration hint rule: a selected tool with pixel results on an uncalibrated station, not an assembly step") {
    const Flow f = demo();
    const WsModel mCal = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {}, lastValue);   // 20261104 ZJH 卡尺：量测值是 px
    REQUIRE(wsHasPixelResult(mCal));
    CHECK(wsCalibHintDue(mCal, false, false));               // 20261104 ZJH 没标定：露
    CHECK_FALSE(wsCalibHintDue(mCal, false, true));          // 20261104 ZJH 标定过：不露
    CHECK_FALSE(wsCalibHintDue(mCal, true, false));          // 20261104 ZJH 装配工步：不露
    CHECK_FALSE(wsCalibHintDue(WsModel{}, false, false));    // 20261104 ZJH 没选工具：不露
    const WsModel mJudge = buildWorkspace(f, reg(), QStringLiteral("判定"), {}, {}, lastValue);   // 20261104 ZJH 判定：没有像素结果
    CHECK_FALSE(wsCalibHintDue(mJudge, false, false));
}

// ============================================================================
// 20261104 ZJH P2b（设计 2026-11-03-quartz-field-layout-design §4 P2）：检测排法的工具页——现场档全上卡、判定 / 专家不上卡、依赖链、
// 老方案「+」加过的照样上卡、输入连接那一句的拼法、图下读数
// ============================================================================
namespace {
// 20261104 ZJH 规格缺省补齐后的参数（依赖链按有效值判，同 buildWorkspace）
abi::ParamSet p2bFilled(const FlowNode& node, const QVector<abi::ParamSpec>& vecSpecs) {
    abi::ParamSet filled = node.params;   // 20261104 ZJH 先拷节点上写过的
    for (const abi::ParamSpec& s : vecSpecs) {
        if (!filled.contains(s.strKey)) filled.set(s.strKey, s.varDefault);   // 20261104 ZJH 没写的取缺省
    }
    return filled;   // 20261104 ZJH 交回
}
// 20261104 ZJH 卡片的键（连接器不算：检测排法里它们收进标题那一句 / 输入图卡），按模型顺序
QStringList p2bCardKeys(const WsModel& m) {
    QStringList lst;   // 20261104 ZJH 交回的键
    for (const WsParamTab& t : m.vecParams) {
        if (t.eKind != WsTabKind::Image && t.eKind != WsTabKind::Ref) lst << t.strKey;   // 20261104 ZJH 不是连接器
    }
    return lst;   // 20261104 ZJH 交回
}
// 20261104 ZJH 期望的卡片：现场档、依赖链此刻满足、不是连接器——可编辑的按规格顺序在前，区域 / 按钮（训练）在后（同 buildWorkspace 的摆法）
QStringList p2bWantField(const FlowNode& node, const WsModel& m) {
    const QVector<abi::ParamSpec> vecSpecs = reg().paramSpecs(node.strType);   // 20261104 ZJH 规格
    const abi::ParamSet filled = p2bFilled(node, vecSpecs);                    // 20261104 ZJH 有效值
    QSet<QString> setConn;                                                      // 20261104 ZJH 连接器的键
    for (const WsParamTab& t : m.vecParams) {
        if (t.eKind == WsTabKind::Image || t.eKind == WsTabKind::Ref) setConn.insert(t.strKey);   // 20261104 ZJH 模型里的连接器
    }
    QStringList lstEdit, lstTrain;   // 20261104 ZJH 可编辑的、训练区的
    for (const abi::ParamSpec& s : vecSpecs) {
        if (s.tier != abi::ParamTier::Field || setConn.contains(s.strKey) || !wsParamVisible(s, vecSpecs, filled)) continue;   // 20261104 ZJH 不是现场档 / 连接器 / 此刻藏着
        (s.type == abi::ParamType::Roi || s.type == abi::ParamType::Button ? lstTrain : lstEdit) << s.strKey;   // 20261104 ZJH 分两类
    }
    return lstEdit + lstTrain;   // 20261104 ZJH 可编辑在前、训练在后
}
}  // namespace

TEST_CASE("P2b field layout: every shown field-tier param is a card (not capped at three), judge / expert / display stay off the cards and only in the add list, hidden never; the classic layout still caps at three") {
    // 20261104 ZJH 颜色识别：现场档 roi(区域) cells cellAxis teachName minScore minRatio showName——多于三个
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("颜色"), QStringLiteral("ColorRecognize"));
    link(f, QStringLiteral("图像源"), QStringLiteral("颜色"));
    const WsModel mF = buildWorkspace(f, reg(), QStringLiteral("颜色"), {}, {}, lastValue, WsLayout::Field);   // 20261104 ZJH 检测排法
    const WsModel mC = buildWorkspace(f, reg(), QStringLiteral("颜色"), {}, {}, lastValue);                    // 20261104 ZJH 旧样子（缺省）
    REQUIRE(mF.bValid);
    const QStringList lstWant = p2bWantField(f.nodes[1], mF);   // 20261104 ZJH 期望的卡片
    INFO("cards = " << p2bCardKeys(mF).join(QLatin1Char(',')).toStdString() << " want = " << lstWant.join(QLatin1Char(',')).toStdString());
    CHECK(p2bCardKeys(mF) == lstWant);                // 20261104 ZJH 现场档全上卡，顺序同规格（训练区的在后）
    CHECK(lstWant.size() > kWsBasicParams + 1);       // 20261104 ZJH 多于三个可编辑 + 一个区域：不封顶
    const QVector<abi::ParamSpec> vecSpecs = reg().paramSpecs(QStringLiteral("ColorRecognize"));   // 20261104 ZJH 规格
    for (const WsParamTab& t : mF.vecParams) {        // 20261104 ZJH 逐张卡
        if (t.eKind == WsTabKind::Image || t.eKind == WsTabKind::Ref) continue;   // 20261104 ZJH 连接器不算
        const abi::ParamSpec* p = specOf(vecSpecs, t.strKey);   // 20261104 ZJH 它的规格
        REQUIRE(p != nullptr);
        CHECK(p->tier == abi::ParamTier::Field);      // 20261104 ZJH 只有现场档（判定 / 专家 / 显示 / 隐藏都不上卡）
        CHECK_FALSE(t.bExtra);                        // 20261104 ZJH 缺省露的（不能收起）
    }
    // 20261104 ZJH 候选里只剩判定 / 专家 / 显示（卡片右键「加到卡片上」用），现场档一个不剩
    REQUIRE(moreOf(mF, QStringLiteral("expect")) != nullptr);
    CHECK(moreOf(mF, QStringLiteral("expect"))->strTier == QStringLiteral("判定"));
    REQUIRE(moreOf(mF, QStringLiteral("noiseAug")) != nullptr);
    CHECK(moreOf(mF, QStringLiteral("noiseAug"))->strTier == QStringLiteral("专家"));
    for (const WsMoreItem& it : mF.vecMoreParams) CHECK(it.strTier != QStringLiteral("现场"));
    CHECK(mF.lstMoreParams.size() == mF.vecMoreParams.size());
    // 20261104 ZJH 旧样子照旧：可编辑的缺省露三个，第四个（minScore）在「+」里
    int nClassic = 0;   // 20261104 ZJH 旧样子缺省露的可编辑页签数
    for (const WsParamTab& t : mC.vecParams) nClassic += (!t.bExtra && !t.bTraining && t.eKind != WsTabKind::Image && t.eKind != WsTabKind::Ref) ? 1 : 0;
    CHECK(nClassic == kWsBasicParams);
    CHECK(tabOf(mC, QStringLiteral("minScore")) == nullptr);
    REQUIRE(moreOf(mC, QStringLiteral("minScore")) != nullptr);
    CHECK(moreOf(mC, QStringLiteral("minScore"))->strTier == QStringLiteral("现场"));
}

TEST_CASE("P2b field layout: cards follow the dependency chain, changing an upstream value shows / hides cards at once; regions are cards too") {
    // 20261104 ZJH 卡尺：平滑 σ / 边幅值阈值只在阈值档、信噪比门槛只在自动档；取对只在边对、取边只在单边
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    link(f, QStringLiteral("图像源"), QStringLiteral("卡尺"));
    f.nodes[1].params.set(QStringLiteral("method"), QStringLiteral("threshold"));
    f.nodes[1].params.set(QStringLiteral("mode"), QStringLiteral("pairs"));
    const WsModel m1 = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {}, lastValue, WsLayout::Field);
    CHECK(p2bCardKeys(m1) == p2bWantField(f.nodes[1], m1));
    CHECK(tabOf(m1, QStringLiteral("sigma")) != nullptr);
    CHECK(tabOf(m1, QStringLiteral("threshold")) != nullptr);
    CHECK(tabOf(m1, QStringLiteral("pairSelect")) != nullptr);
    CHECK(tabOf(m1, QStringLiteral("edgeSelect")) == nullptr);
    CHECK(tabOf(m1, QStringLiteral("minSnr")) == nullptr);
    REQUIRE(tabOf(m1, QStringLiteral("measureRoi")) != nullptr);   // 20261104 ZJH 量测矩形（区域）也是一张卡
    CHECK(tabOf(m1, QStringLiteral("measureRoi"))->bTraining);
    // 20261104 ZJH 改上游：单边找位 + 自动档——取边、信噪比门槛露；取对、σ、阈值藏
    f.nodes[1].params.set(QStringLiteral("mode"), QStringLiteral("pos"));
    f.nodes[1].params.set(QStringLiteral("method"), QStringLiteral("auto"));
    const WsModel m2 = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {}, lastValue, WsLayout::Field);
    CHECK(p2bCardKeys(m2) == p2bWantField(f.nodes[1], m2));
    CHECK(tabOf(m2, QStringLiteral("edgeSelect")) != nullptr);
    CHECK(tabOf(m2, QStringLiteral("minSnr")) != nullptr);
    CHECK(tabOf(m2, QStringLiteral("pairSelect")) == nullptr);
    CHECK(tabOf(m2, QStringLiteral("sigma")) == nullptr);
    CHECK(tabOf(m2, QStringLiteral("threshold")) == nullptr);
    // 20261104 ZJH 判定档（量测值上下限）不上卡，在候选里
    CHECK(tabOf(m2, QStringLiteral("max")) == nullptr);
    CHECK(moreOf(m2, QStringLiteral("max")) != nullptr);
}

TEST_CASE("P2b field layout: an old solution's + tabs stored on the node are still cards / readouts, exposed ones are shown, session-added ones too") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("颜色"), QStringLiteral("ColorRecognize"));
    link(f, QStringLiteral("图像源"), QStringLiteral("颜色"));
    Flow fPlain = f;   // 20261104 ZJH 节点上什么都没存的一份（下面试会话里刚加的）
    writeNodeWsTabs(f.nodes[1], {QStringLiteral("expect")}, {QStringLiteral("ok")});   // 20261104 ZJH 老方案用「+」加过判定档参数与一个结果
    ExposeItem it;   // 20261104 ZJH 再开放一个专家档参数（开放了的一律露）
    it.eKind = ExposeKind::Param;
    it.strRef = QStringLiteral("classes");
    it.strName = QStringLiteral("类别表");
    it.eType = ExposeType::String;
    writeNodeExposes(f.nodes[1], {it});
    const WsModel m = buildWorkspace(f, reg(), QStringLiteral("颜色"), {}, {}, lastValue, WsLayout::Field);
    const WsParamTab* pExpect = tabOf(m, QStringLiteral("expect"));   // 20261104 ZJH 判定档：老方案加过
    const WsParamTab* pClasses = tabOf(m, QStringLiteral("classes")); // 20261104 ZJH 专家档：开放了
    REQUIRE(pExpect != nullptr);
    REQUIRE(pClasses != nullptr);
    CHECK(pExpect->bExtra);   // 20261104 ZJH 「+」加的那一类：能收起
    CHECK(pClasses->strExposed == QStringLiteral("类别表"));
    CHECK(moreOf(m, QStringLiteral("expect")) == nullptr);   // 20261104 ZJH 露着的不再在候选里
    bool bOk = false;   // 20261104 ZJH 结果「ok」照样上读数、带 bExtra
    for (const WsResultTab& r : m.vecResults) bOk = bOk || (r.strField == QStringLiteral("ok") && r.bExtra);
    CHECK(bOk);
    CHECK_FALSE(m.lstMoreResults.contains(QStringLiteral("ok")));
    // 20261104 ZJH 会话里刚加的（卡片右键「加到卡片上」走同一份 lstExtra）也上卡
    const WsModel m2 = buildWorkspace(fPlain, reg(), QStringLiteral("颜色"), {QStringLiteral("noiseAug")}, {}, lastValue, WsLayout::Field);
    REQUIRE(tabOf(m2, QStringLiteral("noiseAug")) != nullptr);
    CHECK(tabOf(m2, QStringLiteral("noiseAug"))->bExtra);
    CHECK(moreOf(m2, QStringLiteral("noiseAug")) == nullptr);
}

TEST_CASE("P2b input line: one connector says 接在「X」后面, several say one part each with the parameter name, missing / unresolvable connections are yellow and said, optional ones just 没连; no connector = the cards' tools or 工位的第一个工具") {
    // 20261104 ZJH ① 真流程：卡尺读图像源的图——只有一个连接器，不写参数名
    const Flow f = demo();
    const WsModel mCal = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {}, lastValue, WsLayout::Field);
    const QVector<WsInputSeg> vecCal = wsInputSegments(mCal);
    REQUIRE(vecCal.size() == 1);
    CHECK(vecCal[0].strText == QStringLiteral("← 接在「图像源」后面"));
    CHECK(vecCal[0].strTabId == QStringLiteral("imageFrom"));
    CHECK_FALSE(vecCal[0].bWarn);
    CHECK(wsInputLine(vecCal) == QStringLiteral("← 接在「图像源」后面"));
    // 20261104 ZJH ② 判定：点名读卡尺与斑点、规则 1 左读卡尺——一个连接器一段、带参数名；点名那一段两个工具都写
    const WsModel mJudge = buildWorkspace(f, reg(), QStringLiteral("判定"), {}, {}, lastValue, WsLayout::Field);
    const QVector<WsInputSeg> vecJudge = wsInputSegments(mJudge);
    int nConn = 0;   // 20261104 ZJH 判定的连接器个数
    for (const WsParamTab& t : mJudge.vecParams) nConn += (t.eKind == WsTabKind::Image || t.eKind == WsTabKind::Ref) ? 1 : 0;
    REQUIRE(nConn >= 2);
    CHECK(vecJudge.size() == nConn);
    REQUIRE_FALSE(vecJudge.isEmpty());
    CHECK(vecJudge[0].strText.startsWith(QStringLiteral("← ")));
    bool bNames = false;   // 20261104 ZJH 点名那一段
    for (const WsInputSeg& s : vecJudge) {
        if (s.strTabId == QStringLiteral("useNodes")) bNames = s.strText.contains(QStringLiteral("接在「卡尺」「斑点」后面")) && !s.bWarn;
    }
    CHECK(bNames);
    CHECK(wsInputLine(vecJudge).contains(QStringLiteral(" · ")));
    // 20261104 ZJH ③ 手搭的模型：必填没连（标黄、说必填）、连不上（标黄、点名连的谁）、可不连的没连（不标黄、只说没连）
    WsModel mk2;
    mk2.bValid = true;
    mk2.strNode = QStringLiteral("T");
    WsParamTab tImg;                                   // 20261104 ZJH 输入图：必填没连
    tImg.strKey = QStringLiteral("imageFrom");
    tImg.strLabel = QStringLiteral("输入图键");
    tImg.eKind = WsTabKind::Image;
    tImg.format = NodeRefFormat::FieldRefList;
    tImg.bUnset = true;
    WsParamTab tRef;                                   // 20261104 ZJH 引用：连的工具不在了
    tRef.strKey = QStringLiteral("nodeA");
    tRef.strLabel = QStringLiteral("工具 A");
    tRef.eKind = WsTabKind::Ref;
    tRef.format = NodeRefFormat::BareName;
    tRef.strValue = QStringLiteral("没了的工具");
    tRef.bUnset = true;
    WsParamTab tOpt;                                   // 20261104 ZJH 引用：可不连、没连
    tOpt.strKey = QStringLiteral("nodeB");
    tOpt.strLabel = QStringLiteral("工具 B");
    tOpt.eKind = WsTabKind::Ref;
    tOpt.format = NodeRefFormat::BareName;
    mk2.vecParams << tImg << tRef << tOpt;
    const QVector<WsInputSeg> vecMk = wsInputSegments(mk2);
    REQUIRE(vecMk.size() == 3);
    CHECK(vecMk[0].strText == QStringLiteral("← 输入图键：必填，还没连"));
    CHECK(vecMk[0].bWarn);
    CHECK(vecMk[1].strText == QStringLiteral("工具 A：「没了的工具」连不上"));
    CHECK(vecMk[1].bWarn);
    CHECK(vecMk[2].strText == QStringLiteral("工具 B：没连"));
    CHECK_FALSE(vecMk[2].bWarn);
    // 20261104 ZJH ④ 只有一个连接器、必填没连：不写参数名
    WsModel mk3 = mk2;
    mk3.vecParams = {tImg};
    REQUIRE(wsInputSegments(mk3).size() == 1);
    CHECK(wsInputSegments(mk3)[0].strText == QStringLiteral("← 必填，还没连"));
    CHECK(wsInputSegments(mk3)[0].bWarn);
    // 20261104 ZJH ⑤ 没有连接器：第一个工具说「工位的第一个工具」；有输入触发卡片的说接在它后面
    const WsModel mSrc = buildWorkspace(f, reg(), QStringLiteral("图像源"), {}, {}, lastValue, WsLayout::Field);
    REQUIRE(wsInputSegments(mSrc).size() == 1);
    CHECK(wsInputSegments(mSrc)[0].strText == QStringLiteral("工位的第一个工具"));
    CHECK(wsInputSegments(mSrc)[0].strTabId.isEmpty());
    WsModel mk4;
    mk4.bValid = true;
    mk4.strNode = QStringLiteral("T");
    mk4.vecTrigIn << WsCard{QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"), QStringLiteral("触发"), QString(), ToolEdgeKind::Trigger};
    REQUIRE(wsInputSegments(mk4).size() == 1);
    CHECK(wsInputSegments(mk4)[0].strText == QStringLiteral("← 接在「形状匹配」后面"));
    // 20261104 ZJH ⑥ 没选工具：一段都没有
    CHECK(wsInputSegments(WsModel{}).isEmpty());
}

TEST_CASE("P2b readouts: the first four results with their units, — when there is no value, failed check items mark exactly their field red, images never") {
    const Flow f = demo();
    WsModel m = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {}, lastValue, WsLayout::Field);
    REQUIRE(m.bValid);
    REQUIRE(m.vecResults.size() >= 2);
    // 20261104 ZJH P3c：卡尺在检测排法里按量测模式出（缺省边对量宽：量测值 + 两条边的行列，见末尾 P3c 那一例）；别的工具照旧前四项（其余在「全部结果」页）
    QStringList lstCalFields;   // 20261104 ZJH 卡尺这几项的字段
    for (const WsResultTab& r : m.vecResults) lstCalFields << r.strField;
    CHECK(lstCalFields == QStringList{QStringLiteral("value"), QStringLiteral("edge1Row"), QStringLiteral("edge1Col"), QStringLiteral("edge2Row"), QStringLiteral("edge2Col")});
    const WsModel mBlob = buildWorkspace(f, reg(), QStringLiteral("斑点"), {}, {}, lastValue, WsLayout::Field);   // 20261104 ZJH 斑点：前四项
    REQUIRE(mBlob.bValid);
    CHECK(mBlob.vecResults.size() == kWsBasicResults);
    CHECK(m.vecResults[0].strField == QStringLiteral("value"));
    CHECK(m.vecResults[0].strUnit == QStringLiteral("px"));     // 20261104 ZJH 读数带单位
    CHECK(wsReadoutText(m.vecResults[0]) == QStringLiteral("12.03"));
    CHECK(m.vecResults[1].strValue.isEmpty());                  // 20261104 ZJH 第二项没有上次的值
    CHECK(wsReadoutText(m.vecResults[1]) == QStringLiteral("—"));   // 20261104 ZJH 没有 = 「—」
    // 20261104 ZJH 检查项：卡尺.value 没过 → 只有它标红；别的工具的不算
    markWsResultNg(m, {QStringLiteral("卡尺.value"), QStringLiteral("斑点.count")});
    for (const WsResultTab& r : m.vecResults) CHECK(r.bNg == (r.strField == QStringLiteral("value")));
    markWsResultNg(m, {});   // 20261104 ZJH 这一轮都过了：清掉
    for (const WsResultTab& r : m.vecResults) CHECK_FALSE(r.bNg);
    // 20261104 ZJH 图像结果不标红（没有上下限）
    WsModel mSrc = buildWorkspace(f, reg(), QStringLiteral("图像源"), {}, {}, lastValue, WsLayout::Field);
    REQUIRE_FALSE(mSrc.vecResults.isEmpty());
    markWsResultNg(mSrc, {QStringLiteral("图像源.image")});
    CHECK(mSrc.vecResults[0].bImage);
    CHECK_FALSE(mSrc.vecResults[0].bNg);
}

// ============================================================================
// 20261104 ZJH P2 评审第 5 条（性能）：只有值变了（试跑出了新结果、卡片上改了一个数、没过标红）= 样子一样——检测排法原地改值、不整块重建；
// 卡片集合（依赖链露 / 藏）、读数集合（加一项）、开放、连线、换工具 = 样子变了（整块重建）
// ============================================================================
TEST_CASE("P2 review 5 same shape: new trial values, a card value and the red mark keep the shape; dependencies, added readouts, exposes, connections and another tool change it") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    link(f, QStringLiteral("图像源"), QStringLiteral("卡尺"));
    f.nodes[1].params.set(QStringLiteral("method"), QStringLiteral("threshold"));   // 20261104 ZJH 阈值档：平滑 σ 露
    auto fnA = [](const QString& strKey) { return strKey == QStringLiteral("卡尺.value") ? QStringLiteral("2.5") : QString(); };   // 20261104 ZJH 第一轮试跑
    auto fnB = [](const QString& strKey) { return strKey == QStringLiteral("卡尺.value") ? QStringLiteral("3.5") : QString(); };   // 20261104 ZJH 第二轮试跑
    const WsModel mA = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {}, fnA, WsLayout::Field);
    const WsModel mB = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {}, fnB, WsLayout::Field);
    REQUIRE(mA.bValid);
    CHECK_FALSE(mA == mB);         // 20261104 ZJH 值不同：模型不相等（原来就整块重建）
    CHECK(wsSameShape(mA, mB));    // 20261104 ZJH 只有结果的值变了：样子一样
    CHECK(wsSameShape(mA, mA));    // 20261104 ZJH 自己和自己
    // 20261104 ZJH 没过标红：值
    WsModel mNg = mB;
    markWsResultNg(mNg, {QStringLiteral("卡尺.value")});
    CHECK_FALSE(mNg == mB);
    CHECK(wsSameShape(mNg, mB));
    // 20261104 ZJH 一张数值卡改了值（平滑 σ）：样子一样
    REQUIRE(tabOf(mA, QStringLiteral("sigma")) != nullptr);
    Flow fSig = f;
    fSig.nodes[1].params.set(QStringLiteral("sigma"), tabOf(mA, QStringLiteral("sigma"))->dValue + 1.0);
    const WsModel mSig = buildWorkspace(fSig, reg(), QStringLiteral("卡尺"), {}, {}, fnA, WsLayout::Field);
    CHECK_FALSE(mSig == mA);
    CHECK(wsSameShape(mSig, mA));
    // 20261104 ZJH 依赖链：找边方法换到自动档——σ 藏、信噪比门槛露：卡片集合变了
    Flow fAuto = f;
    fAuto.nodes[1].params.set(QStringLiteral("method"), QStringLiteral("auto"));
    CHECK_FALSE(wsSameShape(buildWorkspace(fAuto, reg(), QStringLiteral("卡尺"), {}, {}, fnA, WsLayout::Field), mA));
    // 20261104 ZJH 读数集合：结果「+」加了一项
    REQUIRE_FALSE(mA.lstMoreResults.isEmpty());
    CHECK_FALSE(wsSameShape(buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {mA.lstMoreResults.first()}, fnA, WsLayout::Field), mA));
    // 20261104 ZJH 开放了一个结果：读数带开放名
    Flow fExp = f;
    ExposeItem it;
    it.eKind = ExposeKind::Result;
    it.strRef = QStringLiteral("value");
    it.strName = QStringLiteral("卡尺量测值");
    it.eType = ExposeType::Real;
    writeNodeExposes(*fExp.node(QStringLiteral("卡尺")), {it});
    CHECK_FALSE(wsSameShape(buildWorkspace(fExp, reg(), QStringLiteral("卡尺"), {}, {}, fnA, WsLayout::Field), mA));
    // 20261104 ZJH 连线：输入图断开（连接器的值就是连线）
    Flow fCut = f;
    fCut.nodes[1].params.set(QStringLiteral("imageFrom"), QString());
    CHECK_FALSE(wsSameShape(buildWorkspace(fCut, reg(), QStringLiteral("卡尺"), {}, {}, fnA, WsLayout::Field), mA));
    // 20261104 ZJH 换了工具
    CHECK_FALSE(wsSameShape(buildWorkspace(f, reg(), QStringLiteral("图像源"), {}, {}, fnA, WsLayout::Field), mA));
}

// 20261104 ZJH P2 评审第 4 条：右栏的文字行写的是摘要（PLC 写的输出分配表：显示「N 项 · D起–D止」、原值是 JSON）时框只读、不当原文写回；
// 普通文字行、多行文字（有自己的编辑框）、数值不算摘要
TEST_CASE("P2 review 4 summary rows: a text row showing a summary instead of its raw value (the PLC rows table) is marked; plain text, multi-line text and numbers are not") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("写"), QStringLiteral("PlcWrite"));
    f.nodes[1].params.set(QStringLiteral("address"), 100);
    f.nodes[1].params.set(QStringLiteral("rows"), QString::fromUtf8(R"([{"key":"卡尺.a","format":"s32"}])"));
    link(f, QStringLiteral("图像源"), QStringLiteral("写"));
    const WsModel m = buildWorkspace(f, reg(), QStringLiteral("写"), {}, {}, lastValue, WsLayout::Field);
    const WsParamTab* pRows = tabOf(m, QStringLiteral("rows"));   // 20261104 ZJH 分配表那一行
    REQUIRE(pRows != nullptr);
    CHECK(pRows->strValue != pRows->varValue.toString());   // 20261104 ZJH 前提：写的是摘要
    CHECK(wsRowShowsSummary(*pRows));
    // 20261104 ZJH 普通文字：显示的就是原值
    Flow fp;
    fp.nodes << mk(QStringLiteral("探"), QStringLiteral("SideProbe"));
    const WsSideModel side = buildSideParams(fp, sideReg(), QStringLiteral("探"));
    const WsParamTab* pNote = sideRow(side, QStringLiteral("eNote"));
    REQUIRE(pNote != nullptr);
    CHECK_FALSE(wsRowShowsSummary(*pNote));
    // 20261104 ZJH 多行文字：有自己的编辑框（不算摘要）；数值：不算
    WsParamTab tMulti = *pNote;
    tMulti.varValue = QStringLiteral("a\nb");
    tMulti.strValue = QStringLiteral("a b");
    tMulti.bMultiLine = true;
    CHECK_FALSE(wsRowShowsSummary(tMulti));
    const WsParamTab* pLow = sideRow(side, QStringLiteral("jLow"));
    REQUIRE(pLow != nullptr);
    CHECK_FALSE(wsRowShowsSummary(*pLow));
}

// ============================================================================
// 20261104 ZJH P3c（设计 §4 P3「卡尺」：图下读数 = 量测值、边 1 的行列、边 2 若有、可选的边几条、位置跟着谁走）：
// 检测排法里卡尺的缺省读数按量测模式出——单边找位 value / edge1Row / edge1Col，边对量宽再加 edge2Row / edge2Col；旧样子照旧前四项；
// 结果页签（输出端口条）与读数同一份；其余进「加一项读数」候选
// ============================================================================
TEST_CASE("P3c caliper readouts: single-edge mode shows the value and edge 1 row / column, pair mode adds edge 2, the classic layout keeps the first four") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    link(f, QStringLiteral("图像源"), QStringLiteral("卡尺"));
    // 20261104 ZJH 结果字段的顺序（模型里读数那几项）
    auto fnFields = [](const WsModel& m) {
        QStringList lst;   // 20261104 ZJH 字段
        for (const WsResultTab& r : m.vecResults) lst << r.strField;
        return lst;
    };
    const QStringList lstPos{QStringLiteral("value"), QStringLiteral("edge1Row"), QStringLiteral("edge1Col")};   // 20261104 ZJH 单边找位
    const QStringList lstPairs = lstPos + QStringList{QStringLiteral("edge2Row"), QStringLiteral("edge2Col")};    // 20261104 ZJH 边对量宽
    // 20261104 ZJH ① 单边找位：没有第二条边
    f.nodes[1].params.set(QStringLiteral("mode"), QStringLiteral("pos"));
    const WsModel mPos = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {}, lastValue, WsLayout::Field);
    REQUIRE(mPos.bValid);
    CHECK(fnFields(mPos) == lstPos);
    CHECK(mPos.vecResults[0].strUnit == QStringLiteral("px"));   // 20261104 ZJH 量测值带单位
    CHECK(mPos.lstMoreResults.contains(QStringLiteral("edge2Row")));   // 20261104 ZJH 没露的进「加一项读数」候选
    CHECK(mPos.lstMoreResults.contains(QStringLiteral("amplitude")));
    CHECK(wsFieldBasicResults(QStringLiteral("Caliper"), f.nodes[1].params) == lstPos);
    // 20261104 ZJH ② 边对量宽：再加边 2 的行列
    f.nodes[1].params.set(QStringLiteral("mode"), QStringLiteral("pairs"));
    const WsModel mPairs = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {}, lastValue, WsLayout::Field);
    CHECK(fnFields(mPairs) == lstPairs);
    CHECK_FALSE(mPairs.lstMoreResults.contains(QStringLiteral("edge2Col")));
    CHECK_FALSE(wsSameShape(mPos, mPairs));   // 20261104 ZJH 换量测模式：读数集合变了（整块重建）
    // 20261104 ZJH ③ 「加一项读数」加过的照旧排在后面
    f.nodes[1].params.set(QStringLiteral("mode"), QStringLiteral("pos"));
    const WsModel mExtra = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {QStringLiteral("amplitude")}, lastValue, WsLayout::Field);
    CHECK(fnFields(mExtra) == lstPos + QStringList{QStringLiteral("amplitude")});
    // 20261104 ZJH ④ 旧样子（装配节点工作区、独立编辑器）不变：前四项
    const WsModel mClassic = buildWorkspace(f, reg(), QStringLiteral("卡尺"), {}, {}, lastValue);
    CHECK(mClassic.vecResults.size() == kWsBasicResults);
    CHECK(fnFields(mClassic).mid(0, 3) == lstPos);
    // 20261104 ZJH ⑤ 别的工具没有自己的缺省读数
    CHECK(wsFieldBasicResults(QStringLiteral("Blob"), abi::ParamSet()).isEmpty());
    // 20261104 ZJH ⑥ 图下说明项：只有字变了样子一样（原地改字），换了一项 / 名变了样子变了；buildWorkspace 自己不填
    CHECK(mPos.vecNotes.isEmpty());
    WsModel mN1 = mPos;
    mN1.vecNotes = {WsReadoutNote{QStringLiteral("edges"), QStringLiteral("1"), QStringLiteral("可选的边"), QStringLiteral("t1")}};
    WsModel mN2 = mN1;
    mN2.vecNotes[0].strValue = QStringLiteral("3");
    mN2.vecNotes[0].strTip = QStringLiteral("t2");
    CHECK_FALSE(mN1 == mN2);
    CHECK(wsSameShape(mN1, mN2));
    WsModel mN3 = mN1;
    mN3.vecNotes[0].strCaption = QStringLiteral("别的");
    CHECK_FALSE(wsSameShape(mN1, mN3));
    CHECK_FALSE(wsSameShape(mN1, mPos));   // 20261104 ZJH 多了一项
}

// 20261111 ZJH 几何运算「取卡尺的边」：所选卡尺是单边模式时，第二边 / 两边中点在下拉里置灰（数据层：helper 与工作区页签）
namespace {
// 20261111 ZJH 图像源 → 卡尺单（单边找位）/ 卡尺对（边对量宽，不写 mode = 缺省）/ 斑点 → 几何运算 nodeA = 卡尺单、nodeB = 卡尺对
Flow geoEdgeFlow() {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("卡尺单"), QStringLiteral("Caliper"))
            << mk(QStringLiteral("卡尺对"), QStringLiteral("Caliper")) << mk(QStringLiteral("斑点"), QStringLiteral("Blob"))
            << mk(QStringLiteral("几何运算"), QStringLiteral("GeoCalc"));
    f.nodes[1].params.set(QStringLiteral("mode"), QStringLiteral("pos"));
    f.nodes[4].params.set(QStringLiteral("nodeA"), QStringLiteral("卡尺单"));
    f.nodes[4].params.set(QStringLiteral("nodeB"), QStringLiteral("卡尺对"));
    link(f, QStringLiteral("图像源"), QStringLiteral("卡尺单"));
    link(f, QStringLiteral("图像源"), QStringLiteral("卡尺对"));
    link(f, QStringLiteral("卡尺单"), QStringLiteral("几何运算"));
    link(f, QStringLiteral("卡尺对"), QStringLiteral("几何运算"));
    return f;
}
const WsParamTab* tabOfKey(const WsModel& m, const QString& strKey) {
    for (const WsParamTab& t : m.vecParams) {
        if (t.strKey == strKey) return &t;
    }
    return nullptr;
}
}

TEST_CASE("GeoCalc edge drop-down: a single-edge caliper greys out second edge and midpoint, a pair-mode caliper greys nothing, the current value is never rewritten") {
    Flow f = geoEdgeFlow();
    const QStringList lstOff{QStringLiteral("edge2"), QStringLiteral("mid")};
    // 20261111 ZJH helper：单边 → 两项；边对（缺省 mode）→ 空；不是卡尺 / 键不对 / 节点不在 → 空
    FlowNode& geo = f.nodes[4];
    CHECK(geoCalcEdgeOffValues(f, geo, QStringLiteral("edgeA"), &reg()) == lstOff);
    CHECK(geoCalcEdgeOffValues(f, geo, QStringLiteral("edgeB"), &reg()).isEmpty());
    CHECK(geoCalcEdgeOffValues(f, geo, QStringLiteral("kindA"), &reg()).isEmpty());
    geo.params.set(QStringLiteral("nodeA"), QStringLiteral("斑点"));
    CHECK(geoCalcEdgeOffValues(f, geo, QStringLiteral("edgeA"), &reg()).isEmpty());
    geo.params.set(QStringLiteral("nodeA"), QStringLiteral("没有这个节点"));
    CHECK(geoCalcEdgeOffValues(f, geo, QStringLiteral("edgeA"), &reg()).isEmpty());
    geo.params.set(QStringLiteral("nodeA"), QStringLiteral("卡尺单"));
    CHECK(geoCalcEdgeOffValues(f, f.nodes[3], QStringLiteral("edgeA"), &reg()).isEmpty());   // 20261111 ZJH 不是几何运算节点
    // 20261111 ZJH 工作区页签：edgeA 灰两项并带说明；edgeB 不灰
    const WsModel m = buildWorkspace(f, reg(), QStringLiteral("几何运算"), {}, {}, lastValue, WsLayout::Field);
    const WsParamTab* pA = tabOfKey(m, QStringLiteral("edgeA"));
    const WsParamTab* pB = tabOfKey(m, QStringLiteral("edgeB"));
    REQUIRE(pA != nullptr);
    REQUIRE(pB != nullptr);
    CHECK(pA->lstEnumOff == lstOff);
    CHECK_FALSE(pA->strEnumOffWhy.isEmpty());
    CHECK(pB->lstEnumOff.isEmpty());
    // 20261111 ZJH 当前值已是 edge2：照旧是 edge2（不自动改），灰项照样灰
    f.nodes[4].params.set(QStringLiteral("edgeA"), QStringLiteral("edge2"));
    const WsModel mKeep = buildWorkspace(f, reg(), QStringLiteral("几何运算"), {}, {}, lastValue, WsLayout::Field);
    const WsParamTab* pKeep = tabOfKey(mKeep, QStringLiteral("edgeA"));
    REQUIRE(pKeep != nullptr);
    CHECK(pKeep->varValue.toString() == QStringLiteral("edge2"));
    CHECK(pKeep->lstEnumOff == lstOff);
    // 20261111 ZJH 卡尺改成边对模式：不再灰
    f.nodes[1].params.set(QStringLiteral("mode"), QStringLiteral("pairs"));
    const WsModel mPairs = buildWorkspace(f, reg(), QStringLiteral("几何运算"), {}, {}, lastValue, WsLayout::Field);
    const WsParamTab* pPairs = tabOfKey(mPairs, QStringLiteral("edgeA"));
    REQUIRE(pPairs != nullptr);
    CHECK(pPairs->lstEnumOff.isEmpty());
    CHECK_FALSE(mKeep == mPairs);   // 20261111 ZJH 灰项变了：模型不相等（面板据此重建）
}
