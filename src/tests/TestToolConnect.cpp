// 20261011 ZJH Q2b-T2 工具工作区连接逻辑的用例：插入计划、参数侧 / 结果侧候选、触发候选、引用值改写、断开后边的去留（设计 §3、§4.2、§4.3）。
// 纯函数；参数规格与输出字段用 build 下真实插件
#include <doctest/doctest.h>
#include "ImageBinding.h"
#include "NodeRefCheck.h"
#include "PluginHost.h"
#include "ToolConnect.h"
#include "ToolRegistry.h"

#include <QCoreApplication>

using namespace quartz;
using namespace quartz::vision;
using namespace quartz::ui;

namespace {

// 20261011 ZJH 真实插件注册表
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

// 20261011 ZJH 图像源 → 形状匹配 → 位置修正 → {卡尺, 斑点} → 判定 → 存图
Flow demo() {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"))
            << mk(QStringLiteral("位置修正"), QStringLiteral("Fixture")) << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"))
            << mk(QStringLiteral("斑点"), QStringLiteral("Blob")) << mk(QStringLiteral("判定"), QStringLiteral("Judge"))
            << mk(QStringLiteral("存图"), QStringLiteral("SendResult"));
    link(f, QStringLiteral("图像源"), QStringLiteral("形状匹配"));
    link(f, QStringLiteral("形状匹配"), QStringLiteral("位置修正"));
    link(f, QStringLiteral("位置修正"), QStringLiteral("卡尺"));
    link(f, QStringLiteral("位置修正"), QStringLiteral("斑点"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("判定"));
    link(f, QStringLiteral("斑点"), QStringLiteral("判定"));
    link(f, QStringLiteral("判定"), QStringLiteral("存图"));
    return f;
}

// 20261011 ZJH 候选里有没有某个「节点.字段」
bool hasCand(const QVector<FieldCand>& vec, const QString& strNode, const QString& strField) {
    for (const FieldCand& c : vec) {
        if (c.strNode == strNode && c.strField == strField) return true;
    }
    return false;
}

// 20261011 ZJH 候选里有没有某个节点（任何字段）
bool hasNode(const QVector<FieldCand>& vec, const QString& strNode) {
    for (const FieldCand& c : vec) {
        if (c.strNode == strNode) return true;
    }
    return false;
}

// 20261011 ZJH 结果侧候选里有没有某个「工具.参数」
bool hasTarget(const QVector<ResultTarget>& vec, const QString& strNode, const QString& strKey) {
    for (const ResultTarget& t : vec) {
        if (t.strNode == strNode && t.strKey == strKey) return true;
    }
    return false;
}

// 20261011 ZJH 某个类型某个输出字段的声明
abi::FieldDesc fieldOf(const QString& strType, const QString& strField) {
    for (const abi::FieldDesc& fd : reg().outputFields(strType)) {
        if (fd.strName == strField) return fd;
    }
    return abi::FieldDesc();
}

}  // namespace

TEST_CASE("Q2b-T2 插入计划：接在选中的工具后面、吃图的连上游最近的图；没选中接最后；空流程没有锚点；不吃图的不给图") {
    const Flow f = demo();
    const ToolInsertPlan p = planToolInsert(f, reg(), QStringLiteral("Caliper"), QStringLiteral("位置修正"));
    CHECK(p.strAnchor == QStringLiteral("位置修正"));
    CHECK(p.bTakesImage);
    CHECK(p.strImageKey == imageKeyForUpstream(f, reg(), QStringLiteral("位置修正")));
    CHECK(p.strImageKey.startsWith(QStringLiteral("图像源.")));   // 20261011 ZJH 这条链上最近的出图节点是图像源
    // 20261011 ZJH 没选中 / 选中的不在：拓扑序最后一个
    CHECK(planToolInsert(f, reg(), QStringLiteral("Blob"), QString()).strAnchor == QStringLiteral("存图"));
    CHECK(planToolInsert(f, reg(), QStringLiteral("Blob"), QStringLiteral("不存在")).strAnchor == QStringLiteral("存图"));
    // 20261011 ZJH 空流程
    const ToolInsertPlan pEmpty = planToolInsert(Flow(), reg(), QStringLiteral("ImageSource"), QString());
    CHECK(pEmpty.strAnchor.isEmpty());
    CHECK(pEmpty.strImageKey.isEmpty());
    // 20261011 ZJH 不吃图的工具（判定）
    REQUIRE_FALSE(nodeTakesImageInput(reg(), QStringLiteral("Judge")));
    const ToolInsertPlan pJudge = planToolInsert(f, reg(), QStringLiteral("Judge"), QStringLiteral("卡尺"));
    CHECK_FALSE(pJudge.bTakesImage);
    CHECK(pJudge.strImageKey.isEmpty());
    CHECK(pJudge.strAnchor == QStringLiteral("卡尺"));
}

TEST_CASE("Q2b-T2 参数连接器：卡尺有输入图（图标页签）；判定有点名与规则字段；位置修正有整节点引用；必填没连上标黄") {
    Flow f = demo();
    const QVector<ParamConnector> vecCal = paramConnectors(f, reg(), QStringLiteral("卡尺"));
    REQUIRE_FALSE(vecCal.isEmpty());
    CHECK(vecCal.first().strKey == QStringLiteral("imageFrom"));
    CHECK(vecCal.first().bImage);
    CHECK(vecCal.first().need == RefNeed::Image);
    bool bUse = false, bRule = false;
    for (const ParamConnector& c : paramConnectors(f, reg(), QStringLiteral("判定"))) {
        if (c.strKey == QStringLiteral("useNodes")) bUse = c.format == NodeRefFormat::NameList;
        if (c.strKey == QStringLiteral("rule1Left")) bRule = c.format == NodeRefFormat::FieldRef && !c.bImage;
    }
    CHECK(bUse);
    CHECK(bRule);
    const QVector<ParamConnector> vecFix = paramConnectors(f, reg(), QStringLiteral("位置修正"));
    const ParamConnector* pA = nullptr;
    for (const ParamConnector& c : vecFix) {
        if (c.strKey == QStringLiteral("nodeA")) pA = &c;
    }
    REQUIRE(pA != nullptr);
    CHECK(pA->format == NodeRefFormat::BareName);
    CHECK(pA->bUnset);   // 20261011 ZJH 位置修正的 nodeA 没填：必填没连上
    // 20261011 ZJH 连上之后不再标黄
    f.node(QStringLiteral("位置修正"))->params.set(QStringLiteral("nodeA"), QStringLiteral("形状匹配"));
    for (const ParamConnector& c : paramConnectors(f, reg(), QStringLiteral("位置修正"))) {
        if (c.strKey == QStringLiteral("nodeA")) CHECK_FALSE(c.bUnset);
    }
    // 20261011 ZJH 不在流程里的节点：没有连接器
    CHECK(paramConnectors(f, reg(), QStringLiteral("不存在")).isEmpty());
}

TEST_CASE("Q2b-T2 参数侧候选：自己与下游不出现、并行支路出现（连上不成环）；要图只给图；点名只给出「通过」的；整节点只给工具") {
    const Flow f = demo();
    // 20261011 ZJH 卡尺的输入图
    const QVector<FieldCand> vecImg = paramSources(f, reg(), QStringLiteral("卡尺"), QStringLiteral("imageFrom"));
    CHECK(hasCand(vecImg, QStringLiteral("图像源"), QStringLiteral("image")));
    CHECK_FALSE(hasNode(vecImg, QStringLiteral("卡尺")));   // 20261011 ZJH 自己
    CHECK_FALSE(hasNode(vecImg, QStringLiteral("判定")));   // 20261011 ZJH 下游
    CHECK_FALSE(hasNode(vecImg, QStringLiteral("存图")));
    for (const FieldCand& c : vecImg) {
        const FlowNode* pN = f.node(c.strNode);
        REQUIRE(pN != nullptr);
        CHECK(fieldKindOf(fieldOf(pN->strType, c.strField)) == FieldKind::Image);   // 20261011 ZJH 只给图
    }
    // 20261011 ZJH 判定的规则左侧：数值；并行支路（卡尺、斑点都在判定上游，换一个：卡尺的数值候选里有斑点——斑点不是卡尺的下游）
    const QVector<FieldCand> vecNum = paramSources(f, reg(), QStringLiteral("判定"), QStringLiteral("rule1Left"));
    CHECK(hasCand(vecNum, QStringLiteral("卡尺"), QStringLiteral("value")));
    CHECK_FALSE(hasNode(vecNum, QStringLiteral("存图")));
    for (const FieldCand& c : vecNum) CHECK(c.bNumeric);
    // 20261011 ZJH 判定点名：只给出「通过」的，字段写 ok
    const QVector<FieldCand> vecOk = paramSources(f, reg(), QStringLiteral("判定"), QStringLiteral("useNodes"));
    CHECK(hasCand(vecOk, QStringLiteral("卡尺"), QStringLiteral("ok")));
    for (const FieldCand& c : vecOk) CHECK(c.strField == QStringLiteral("ok"));
    // 20261011 ZJH 位置修正的整节点引用：只给工具（字段空），自己与下游不出现
    const QVector<FieldCand> vecNode = paramSources(f, reg(), QStringLiteral("位置修正"), QStringLiteral("nodeA"));
    CHECK(hasCand(vecNode, QStringLiteral("形状匹配"), QString()));
    CHECK_FALSE(hasNode(vecNode, QStringLiteral("位置修正")));
    CHECK_FALSE(hasNode(vecNode, QStringLiteral("卡尺")));
    for (const FieldCand& c : vecNode) CHECK(c.strField.isEmpty());
    // 20261011 ZJH 并行支路：斑点不是卡尺的下游，卡尺的输入图候选里可以有它出的图（如果它出图）；至少斑点不该因「不是上游」被排除——检查数值口径
    Flow g = demo();
    g.nodes << mk(QStringLiteral("判定2"), QStringLiteral("Judge"));
    link(g, QStringLiteral("卡尺"), QStringLiteral("判定2"));
    CHECK(hasNode(paramSources(g, reg(), QStringLiteral("判定2"), QStringLiteral("rule1Left")), QStringLiteral("斑点")));   // 20261011 ZJH 斑点与判定2 不相连
}

TEST_CASE("Q2b-T2 结果侧候选：自己与上游不出现；只列接得住的参数；整节点引用不列") {
    const Flow f = demo();
    // 20261011 ZJH 图像源的图：下游吃图的工具的输入图都能接；判定的规则（要数）不列
    const QVector<ResultTarget> vecImg = resultTargets(f, reg(), QStringLiteral("图像源"), QStringLiteral("image"));
    CHECK(hasTarget(vecImg, QStringLiteral("卡尺"), QStringLiteral("imageFrom")));
    CHECK(hasTarget(vecImg, QStringLiteral("斑点"), QStringLiteral("imageFrom")));
    CHECK_FALSE(hasTarget(vecImg, QStringLiteral("判定"), QStringLiteral("rule1Left")));
    CHECK_FALSE(hasTarget(vecImg, QStringLiteral("图像源"), QStringLiteral("imageFrom")));   // 20261011 ZJH 自己
    // 20261011 ZJH 卡尺的量测值：判定的规则能接；上游（位置修正、形状匹配）不出现
    const QVector<ResultTarget> vecVal = resultTargets(f, reg(), QStringLiteral("卡尺"), QStringLiteral("value"));
    CHECK(hasTarget(vecVal, QStringLiteral("判定"), QStringLiteral("rule1Left")));
    for (const ResultTarget& t : vecVal) {
        CHECK(t.strNode != QStringLiteral("位置修正"));
        CHECK(t.strNode != QStringLiteral("形状匹配"));
        CHECK(t.format != NodeRefFormat::BareName);   // 20261011 ZJH 整节点引用不列
    }
    // 20261011 ZJH 卡尺的「通过」：判定点名能接
    CHECK(hasTarget(resultTargets(f, reg(), QStringLiteral("卡尺"), QStringLiteral("ok")), QStringLiteral("判定"), QStringLiteral("useNodes")));
    // 20261011 ZJH 不存在的字段：没有候选
    CHECK(resultTargets(f, reg(), QStringLiteral("卡尺"), QStringLiteral("没有这个字段")).isEmpty());
}

TEST_CASE("Q2b-T2 触发候选：除自己、下游、已直接连着的以外，按拓扑序") {
    const Flow f = demo();
    const QStringList lst = triggerSources(f, QStringLiteral("斑点"));
    CHECK(lst.contains(QStringLiteral("图像源")));
    CHECK(lst.contains(QStringLiteral("形状匹配")));
    CHECK(lst.contains(QStringLiteral("卡尺")));              // 20261011 ZJH 并行支路
    CHECK_FALSE(lst.contains(QStringLiteral("位置修正")));    // 20261011 ZJH 已直接连着
    CHECK_FALSE(lst.contains(QStringLiteral("斑点")));        // 20261011 ZJH 自己
    CHECK_FALSE(lst.contains(QStringLiteral("判定")));        // 20261011 ZJH 下游
    CHECK(lst.indexOf(QStringLiteral("图像源")) < lst.indexOf(QStringLiteral("形状匹配")));   // 20261011 ZJH 拓扑序
}

TEST_CASE("Q2b-T2 引用值改写：单字段 / 输入图写源.字段，整节点写源，点名追加不重复；断开只去掉这一项") {
    CHECK(refValueAfterConnect(NodeRefFormat::FieldRef, QStringLiteral("A.x"), QStringLiteral("B"), QStringLiteral("y")) == QStringLiteral("B.y"));
    CHECK(refValueAfterConnect(NodeRefFormat::FieldRefList, QStringLiteral("图像源.image"), QStringLiteral("B"), QStringLiteral("image")) == QStringLiteral("B.image"));
    CHECK(refValueAfterConnect(NodeRefFormat::BareName, QString(), QStringLiteral("B"), QString()) == QStringLiteral("B"));
    CHECK(refValueAfterConnect(NodeRefFormat::NameList, QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("ok")) == QStringLiteral("A;B"));
    CHECK(refValueAfterConnect(NodeRefFormat::NameList, QStringLiteral("A;B"), QStringLiteral("B"), QStringLiteral("ok")) == QStringLiteral("A;B"));
    CHECK(refValueAfterConnect(NodeRefFormat::NameList, QString(), QStringLiteral("B"), QStringLiteral("ok")) == QStringLiteral("B"));
    CHECK(refValueAfterDisconnect(NodeRefFormat::FieldRef, QStringLiteral("B.y"), QStringLiteral("B")).isEmpty());
    CHECK(refValueAfterDisconnect(NodeRefFormat::FieldRef, QStringLiteral("C.y"), QStringLiteral("B")) == QStringLiteral("C.y"));   // 20261011 ZJH 不读它的原样
    CHECK(refValueAfterDisconnect(NodeRefFormat::BareName, QStringLiteral("B"), QStringLiteral("B")).isEmpty());
    CHECK(refValueAfterDisconnect(NodeRefFormat::NameList, QStringLiteral("A; B ;C"), QStringLiteral("B")) == QStringLiteral("A;C"));
}

TEST_CASE("Q2b-T2 断开后边的去留：因断开从数据变触发才删；基准第一前驱、条件门、别的参数还在读的都留") {
    // 20261011 ZJH ① 判定点名卡尺与斑点，断开斑点：斑点 → 判定 从数据变触发 → 删
    Flow before = demo();
    before.node(QStringLiteral("判定"))->params.set(QStringLiteral("useNodes"), QStringLiteral("卡尺;斑点"));
    Flow after = before;
    after.node(QStringLiteral("判定"))->params.set(QStringLiteral("useNodes"), QStringLiteral("卡尺"));
    CHECK(edgeDropsAfterDisconnect(before, after, &reg(), QStringLiteral("斑点"), QStringLiteral("判定")));
    // 20261011 ZJH ② 规则还在读卡尺：断开点名里的卡尺，边留
    Flow b2 = demo();
    b2.node(QStringLiteral("判定"))->params.set(QStringLiteral("useNodes"), QStringLiteral("卡尺"));
    b2.node(QStringLiteral("判定"))->params.set(QStringLiteral("rule1Left"), QStringLiteral("卡尺.value"));
    Flow a2 = b2;
    a2.node(QStringLiteral("判定"))->params.set(QStringLiteral("useNodes"), QString());
    CHECK_FALSE(edgeDropsAfterDisconnect(b2, a2, &reg(), QStringLiteral("卡尺"), QStringLiteral("判定")));
    // 20261011 ZJH ③ 卡尺跟随基准、位置修正是第一前驱：清掉读位置修正的输入图，边留（基准还沿它走）
    Flow b3 = demo();
    b3.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("位置修正.image"));
    Flow a3 = b3;
    a3.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    CHECK_FALSE(edgeDropsAfterDisconnect(b3, a3, &reg(), QStringLiteral("位置修正"), QStringLiteral("卡尺")));
    // 20261011 ZJH ④ 条件门：怎么改都留
    Flow b4 = demo();
    b4.nodes << mk(QStringLiteral("条件"), QStringLiteral("Condition"));
    link(b4, QStringLiteral("判定"), QStringLiteral("条件"));
    link(b4, QStringLiteral("条件"), QStringLiteral("存图"));
    CHECK_FALSE(edgeDropsAfterDisconnect(b4, b4, &reg(), QStringLiteral("条件"), QStringLiteral("存图")));
    // 20261011 ZJH ⑤ 边本来就不在：不删
    CHECK_FALSE(edgeDropsAfterDisconnect(before, after, &reg(), QStringLiteral("图像源"), QStringLiteral("判定")));
}

TEST_CASE("Q2b 评审 I3 / I4：断开条件的源不删基准接力的边；触发候选不列条件节点（选条件 = 加门，不是加触发）") {
    Flow before = demo();
    before.nodes << mk(QStringLiteral("条件"), QStringLiteral("Condition")) << mk(QStringLiteral("卡尺B"), QStringLiteral("Caliper"));
    before.node(QStringLiteral("条件"))->params.set(QStringLiteral("source"), QStringLiteral("形状匹配.score"));
    link(before, QStringLiteral("形状匹配"), QStringLiteral("条件"));
    link(before, QStringLiteral("条件"), QStringLiteral("卡尺B"));
    Flow after = before;
    after.node(QStringLiteral("条件"))->params.set(QStringLiteral("source"), QString());
    CHECK_FALSE(edgeDropsAfterDisconnect(before, after, &reg(), QStringLiteral("形状匹配"), QStringLiteral("条件")));
    // 20261011 ZJH 卡尺B 的触发候选里没有条件节点
    CHECK_FALSE(triggerSources(before, QStringLiteral("斑点")).contains(QStringLiteral("条件")));
}

// 20261011 ZJH Q2d-T5：图像源 → 门 →（条件）甲、门 →（默认）乙；丙孤立
TEST_CASE("Q2d-T5 条件的分支候选：去掉自己与上游（连上成环）、同一支已直连的；另一支连着的留着（改挂）；不是条件给空") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("门"), QStringLiteral("Condition"))
            << mk(QStringLiteral("甲"), QStringLiteral("Caliper")) << mk(QStringLiteral("乙"), QStringLiteral("Caliper")) << mk(QStringLiteral("丙"), QStringLiteral("Caliper"));
    link(f, QStringLiteral("图像源"), QStringLiteral("门"));
    link(f, QStringLiteral("门"), QStringLiteral("甲"));
    f.edges << FlowEdge{QStringLiteral("门"), QStringLiteral("乙"), QString::fromLatin1(kBranchElse)};
    const QStringList lstPass = gateTargets(f, QStringLiteral("门"), false);
    CHECK_FALSE(lstPass.contains(QStringLiteral("门")));
    CHECK_FALSE(lstPass.contains(QStringLiteral("图像源")));   // 20261011 ZJH 上游：连上成环
    CHECK_FALSE(lstPass.contains(QStringLiteral("甲")));       // 20261011 ZJH 已是条件支
    CHECK(lstPass.contains(QStringLiteral("乙")));             // 20261011 ZJH 在默认支上：可改挂条件支
    CHECK(lstPass.contains(QStringLiteral("丙")));
    const QStringList lstElse = gateTargets(f, QStringLiteral("门"), true);
    CHECK(lstElse.contains(QStringLiteral("甲")));
    CHECK_FALSE(lstElse.contains(QStringLiteral("乙")));
    CHECK(lstElse.contains(QStringLiteral("丙")));
    CHECK(gateTargets(f, QStringLiteral("甲"), true).isEmpty());   // 20261011 ZJH 甲不是条件
}

TEST_CASE("Q2d-T11 群组成员的连接候选：只列组外的，且连上不会让组外工具夹在成员中间（参数侧不列群组下游、结果侧不列群组上游）") {
    Flow f = demo();
    // 20261011 ZJH Z 在卡尺下游、不在斑点下游：单看斑点它接得上，可它在群组下游——接上就夹在两个成员中间
    f.nodes << mk(QStringLiteral("Z"), QStringLiteral("ImageSource"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("Z"));
    // 20261011 ZJH Y 在卡尺上游、不在斑点上游：单看斑点的结果它接得住，可它在群组上游
    f.nodes << mk(QStringLiteral("Y"), QStringLiteral("Judge"));
    link(f, QStringLiteral("Y"), QStringLiteral("卡尺"));
    const QStringList lstMembers{QStringLiteral("卡尺"), QStringLiteral("斑点")};
    // 20261011 ZJH 参数侧：斑点的输入图
    bool bZRaw = false;
    for (const FieldCand& c : paramSources(f, reg(), QStringLiteral("斑点"), QStringLiteral("imageFrom"))) bZRaw = bZRaw || c.strNode == QStringLiteral("Z");
    REQUIRE(bZRaw);   // 20261011 ZJH 前提：不按群组时 Z 是候选
    bool bSrc = false;
    for (const FieldCand& c : groupParamSources(f, reg(), lstMembers, QStringLiteral("斑点"), QStringLiteral("imageFrom"))) {
        CHECK_FALSE(lstMembers.contains(c.strNode));
        CHECK(c.strNode != QStringLiteral("Z"));
        bSrc = bSrc || c.strNode == QStringLiteral("图像源");
    }
    CHECK(bSrc);   // 20261011 ZJH 组外上游照样列
    // 20261011 ZJH 结果侧：斑点的某个结果，Y 在不按群组时接得住
    QString strField;   // 20261011 ZJH 那个结果
    for (const abi::FieldDesc& fd : reg().outputFields(QStringLiteral("Blob"))) {
        for (const ResultTarget& t : resultTargets(f, reg(), QStringLiteral("斑点"), fd.strName)) {
            if (t.strNode == QStringLiteral("Y") && strField.isEmpty()) strField = fd.strName;
        }
    }
    REQUIRE_FALSE(strField.isEmpty());   // 20261011 ZJH 前提
    bool bJudge = false;
    for (const ResultTarget& t : groupResultTargets(f, reg(), lstMembers, QStringLiteral("斑点"), strField)) {
        CHECK_FALSE(lstMembers.contains(t.strNode));
        CHECK(t.strNode != QStringLiteral("Y"));
        bJudge = bJudge || t.strNode == QStringLiteral("判定");
    }
    CHECK(bJudge);   // 20261011 ZJH 组外下游照样列
}

// ============================================================================
// 20261101 ZJH F2 用户 11-01 现场「位置修正根本没法用」：来源要手填节点名 / 拖页签、找不到办法；卡尺跟着谁走看不出来
// ============================================================================

// 20261101 ZJH 能不能当点、给角度用哪个字段：按注册表的输出字段认，不写死类型名
TEST_CASE("F2 位置修正来源：能出点 = 声明了标量 row / col；角度字段 = 第一个以度为单位的标量") {
    CHECK(nodeOutputsPoint(reg(), QStringLiteral("ShapeMatch")));               // 20261101 ZJH 轮廓匹配：row / col
    CHECK(nodeOutputsPoint(reg(), QStringLiteral("FindCircle")));               // 20261101 ZJH 找圆：圆心 row / col
    CHECK_FALSE(nodeOutputsPoint(reg(), QStringLiteral("FitLine")));            // 20261101 ZJH 拟合直线：row1 / col1……不算点
    CHECK_FALSE(nodeOutputsPoint(reg(), QStringLiteral("ImageSource")));        // 20261101 ZJH 图像源：没有点
    CHECK_FALSE(nodeOutputsPoint(reg(), QStringLiteral("Fixture")));            // 20261101 ZJH 位置修正自己：curRow 不是 row
    CHECK_FALSE(nodeOutputsPoint(reg(), QStringLiteral("没有这个类型")));         // 20261101 ZJH 注册表里没有：不算
    CHECK(angleFieldOf(reg(), QStringLiteral("ShapeMatch")) == QStringLiteral("angle"));   // 20261101 ZJH 轮廓匹配的角度（°；angles 是列表，不算）
    CHECK(angleFieldOf(reg(), QStringLiteral("FitLine")) == QStringLiteral("phi"));        // 20261101 ZJH 拟合直线的角度（deg）
    CHECK(angleFieldOf(reg(), QStringLiteral("FindCircle")).isEmpty());                    // 20261101 ZJH 找圆不给角度
}

// 20261101 ZJH 图像源 → 找圆 → 轮廓匹配 → 位置修正 → 卡尺；拟合直线挂在图像源旁边（不是位置修正的上游）
static Flow fixtureFlow() {
    Flow f;                                                                    // 20261101 ZJH 交回的流程
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("找圆"), QStringLiteral("FindCircle"))
            << mk(QStringLiteral("轮廓匹配"), QStringLiteral("ShapeMatch")) << mk(QStringLiteral("位置修正"), QStringLiteral("Fixture"))
            << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper")) << mk(QStringLiteral("拟合直线"), QStringLiteral("FitLine"));
    link(f, QStringLiteral("图像源"), QStringLiteral("找圆"));                  // 20261101 ZJH 主链
    link(f, QStringLiteral("找圆"), QStringLiteral("轮廓匹配"));                // 20261101 ZJH 主链
    link(f, QStringLiteral("轮廓匹配"), QStringLiteral("位置修正"));            // 20261101 ZJH 主链
    link(f, QStringLiteral("位置修正"), QStringLiteral("卡尺"));                // 20261101 ZJH 主链
    link(f, QStringLiteral("图像源"), QStringLiteral("拟合直线"));              // 20261101 ZJH 旁支：不是位置修正的上游
    return f;                                                                  // 20261101 ZJH 交回
}

TEST_CASE("F2 位置修正自动接来源：新插的接最近能出点的、带角度就点 + 角度；已有节点只补 nodeA、不改人家的来源；nodeA 有值不动") {
    Flow f = fixtureFlow();                                                    // 20261101 ZJH 流程
    // 20261101 ZJH ① 新插进来的、锚点轮廓匹配：nodeA = 轮廓匹配、点 + 角度、nodeB = 轮廓匹配、角度字段 angle
    abi::ParamSet ps = fixtureAutoSource(f, reg(), QStringLiteral("位置修正"), QStringLiteral("轮廓匹配"), true);
    CHECK(ps.value(QStringLiteral("nodeA")).toString() == QStringLiteral("轮廓匹配"));
    CHECK(ps.value(QStringLiteral("sourceKind")).toString() == QStringLiteral("pointAngle"));
    CHECK(ps.value(QStringLiteral("nodeB")).toString() == QStringLiteral("轮廓匹配"));
    CHECK(ps.value(QStringLiteral("angleField")).toString() == QStringLiteral("angle"));
    // 20261101 ZJH ② 起点空 = 它的首前驱（同 ①）
    CHECK(fixtureAutoSource(f, reg(), QStringLiteral("位置修正"), QString(), true).value(QStringLiteral("nodeA")).toString() == QStringLiteral("轮廓匹配"));
    // 20261101 ZJH ③ 锚点自己不出点（图像源）：沿首前驱往上——图像源是根，没找到 → 空集
    CHECK(fixtureAutoSource(f, reg(), QStringLiteral("位置修正"), QStringLiteral("图像源"), true).keys().isEmpty());
    // 20261101 ZJH ④ 轮廓匹配停用：只接力不出点，往上找到找圆——找圆不给角度：只写 nodeA，来源留单点
    f.node(QStringLiteral("轮廓匹配"))->bEnabled = false;
    ps = fixtureAutoSource(f, reg(), QStringLiteral("位置修正"), QStringLiteral("轮廓匹配"), true);
    CHECK(ps.value(QStringLiteral("nodeA")).toString() == QStringLiteral("找圆"));
    CHECK_FALSE(ps.contains(QStringLiteral("sourceKind")));
    CHECK_FALSE(ps.contains(QStringLiteral("nodeB")));
    f.node(QStringLiteral("轮廓匹配"))->bEnabled = true;
    // 20261101 ZJH ⑤ 已有节点（连线 / 换位）：只补 nodeA，单点不升成点 + 角度
    ps = fixtureAutoSource(f, reg(), QStringLiteral("位置修正"), QString(), false);
    CHECK(ps.value(QStringLiteral("nodeA")).toString() == QStringLiteral("轮廓匹配"));
    CHECK_FALSE(ps.contains(QStringLiteral("sourceKind")));
    // 20261101 ZJH ⑥ 已有节点、来源已是点 + 角度、nodeB 空：补 nodeB 与角度字段
    f.node(QStringLiteral("位置修正"))->params.set(QStringLiteral("sourceKind"), QStringLiteral("pointAngle"));
    ps = fixtureAutoSource(f, reg(), QStringLiteral("位置修正"), QString(), false);
    CHECK(ps.value(QStringLiteral("nodeB")).toString() == QStringLiteral("轮廓匹配"));
    CHECK(ps.value(QStringLiteral("angleField")).toString() == QStringLiteral("angle"));
    // 20261101 ZJH ⑦ nodeA 已有值：一个键都不写（人家选过的来源不碰）
    f.node(QStringLiteral("位置修正"))->params.set(QStringLiteral("nodeA"), QStringLiteral("找圆"));
    CHECK(fixtureAutoSource(f, reg(), QStringLiteral("位置修正"), QString(), true).keys().isEmpty());
    // 20261101 ZJH ⑧ 不是位置修正：空集
    CHECK(fixtureAutoSource(f, reg(), QStringLiteral("卡尺"), QStringLiteral("轮廓匹配"), true).keys().isEmpty());
}

TEST_CASE("F2 位置修正来源下拉：只列上游里能出点的；角度来源只列给角度的、第二点来源列能出点的、单点没有") {
    Flow f = fixtureFlow();                                                    // 20261101 ZJH 流程
    const QString kFix = QStringLiteral("位置修正");                            // 20261101 ZJH 被测节点
    // 20261101 ZJH 位置来源：找圆、轮廓匹配（拓扑序）；图像源不出点、卡尺是下游、拟合直线不是上游，都不列
    CHECK(fixtureSourceCandidates(f, reg(), kFix, QStringLiteral("nodeA")) == QStringList{QStringLiteral("找圆"), QStringLiteral("轮廓匹配")});
    // 20261101 ZJH 单点：nodeB 不用，没有候选
    CHECK(fixtureSourceCandidates(f, reg(), kFix, QStringLiteral("nodeB")).isEmpty());
    // 20261101 ZJH 点 + 角度：只列给角度的（轮廓匹配）
    f.node(kFix)->params.set(QStringLiteral("sourceKind"), QStringLiteral("pointAngle"));
    CHECK(fixtureSourceCandidates(f, reg(), kFix, QStringLiteral("nodeB")) == QStringList{QStringLiteral("轮廓匹配")});
    // 20261101 ZJH 两点：列能出点的
    f.node(kFix)->params.set(QStringLiteral("sourceKind"), QStringLiteral("twoPoints"));
    CHECK(fixtureSourceCandidates(f, reg(), kFix, QStringLiteral("nodeB")) == QStringList{QStringLiteral("找圆"), QStringLiteral("轮廓匹配")});
    // 20261101 ZJH 停用的上游不列
    f.node(QStringLiteral("找圆"))->bEnabled = false;
    CHECK(fixtureSourceCandidates(f, reg(), kFix, QStringLiteral("nodeA")) == QStringList{QStringLiteral("轮廓匹配")});
    // 20261101 ZJH 别的键、不是位置修正：空
    CHECK(fixtureSourceCandidates(f, reg(), kFix, QStringLiteral("angleField")).isEmpty());
    CHECK(fixtureSourceCandidates(f, reg(), QStringLiteral("卡尺"), QStringLiteral("nodeA")).isEmpty());
}

// 20261101 ZJH F2 小尾巴：baseProducerOf（界面「跟随：X」、一键调优用）原来按「输出字段里声明了 base」认提供者——找顶点声明了 base，
// 却只在开了「输出基准」时才发；没开时它被当成卡尺的提供者，界面说卡尺跟着找顶点走、其实跟的是更上游的匹配。与引擎 producesBase 同口径
TEST_CASE("F2 baseProducerOf：找顶点没开输出基准不算提供者（与 producesBase 同口径），开了才算；停用的只接力") {
    Flow f;                                                                    // 20261101 ZJH 图像源 → 轮廓匹配 → 找顶点 → 卡尺
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("轮廓匹配"), QStringLiteral("ShapeMatch"))
            << mk(QStringLiteral("找顶点"), QStringLiteral("FindCorner")) << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    link(f, QStringLiteral("图像源"), QStringLiteral("轮廓匹配"));              // 20261101 ZJH 主链
    link(f, QStringLiteral("轮廓匹配"), QStringLiteral("找顶点"));              // 20261101 ZJH 主链
    link(f, QStringLiteral("找顶点"), QStringLiteral("卡尺"));                  // 20261101 ZJH 主链
    // 20261101 ZJH 关键判据：缺省没开输出基准——卡尺的提供者是轮廓匹配（原来是找顶点）
    CHECK(baseProducerOf(f, reg(), QStringLiteral("卡尺")) == QStringLiteral("轮廓匹配"));
    f.node(QStringLiteral("找顶点"))->params.set(QStringLiteral("emitBase"), true);   // 20261101 ZJH 开了输出基准
    CHECK(baseProducerOf(f, reg(), QStringLiteral("卡尺")) == QStringLiteral("找顶点"));
    f.node(QStringLiteral("找顶点"))->bEnabled = false;                              // 20261101 ZJH 停用：只接力
    CHECK(baseProducerOf(f, reg(), QStringLiteral("卡尺")) == QStringLiteral("轮廓匹配"));
    CHECK(baseProducerOf(f, reg(), QStringLiteral("轮廓匹配")).isEmpty());           // 20261101 ZJH 上游没有提供者
}
