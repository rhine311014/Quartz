// 20261109 ZJH 对位 Mark 工具链 P1（设计 docs/superpowers/specs/2026-11-09-quartz-mark-tool-chain-design.md §3.3）：
// 端口读哪个节点（有「Mark 取数」读它、没有照旧读 Mark）、链的上游顺序、取数节点的读法；图像级全流程（组合根 + 真位置端口）：
// 取数照读 Mark 的点与角度 → 收敛到位；取数指向不存在的工具 → 对位失败、原因点名；链上工具失败 → 原因点名那个工具
#include <doctest/doctest.h>
#include "AsmImageRig.h"     // 图像级夹具（组合根全流程）
#include "AsmMarkChain.h"
#include "AsmTrunk.h"
#include "RecipeDoc.h"     // 20261109 ZJH 评审重要 1：方案级参数在合成配方时盖上
#include <cmath>

using namespace quartz::assembly;
using quartz::vision::Flow;
using quartz::vision::FlowEdge;
using quartz::vision::FlowNode;

namespace {

// 20261109 ZJH 造一个节点
FlowNode mk(const QString& strName, const QString& strType) {
    FlowNode n;
    n.strName = strName;
    n.strType = strType;
    return n;
}

// 20261109 ZJH 给夹具里每个位置工位的 Mark 后面接一串节点（vecChain 依次串起，最后一个后面接取数节点 psPick）
void addChain(quartz::test::AsmImageRig& rig, const QVector<FlowNode>& vecChain, const quartz::abi::ParamSet& psPick) {
    for (const AsmPosition& pos : rig.def.vecPositions) {
        quartz::vision::StationDef* pSt = rig.sol.station(pos.strStation);
        REQUIRE(pSt != nullptr);
        QString strPrev = pos.strMarkNode;   // 20261109 ZJH 链从 Mark 起
        for (const FlowNode& n : vecChain) {
            pSt->flow.nodes << n;
            pSt->flow.edges << FlowEdge{strPrev, n.strName};
            strPrev = n.strName;
        }
        FlowNode pick = mk(kMarkPickNode, kMarkPickType);
        pick.params = psPick;
        pSt->flow.nodes << pick;
        pSt->flow.edges << FlowEdge{strPrev, pick.strName};
    }
}

}   // namespace

TEST_CASE("Mark 工具链: 端口读哪个节点——有类型对的「Mark 取数」读它，没有 / 同名不同类型照旧读 Mark；上游按执行顺序、不含挂在旁边的卡槽支") {
    Flow f;
    f.nodes = {mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")), mk(QStringLiteral("Mark"), QStringLiteral("ShapeMatch"))};
    f.edges = {FlowEdge{QStringLiteral("图像源"), QStringLiteral("Mark")}};
    CHECK(asmMarkReadNode(f, QStringLiteral("Mark")) == QStringLiteral("Mark"));   // 20261109 ZJH 老方案：读 Mark
    // 20261109 ZJH 同名却不是取数类型（现场手工起的名字）：不认
    Flow fOdd = f;
    fOdd.nodes << mk(kMarkPickNode, QStringLiteral("GeoCalc"));
    CHECK(asmMarkReadNode(fOdd, QStringLiteral("Mark")) == QStringLiteral("Mark"));
    // 20261109 ZJH Mark → 找圆1 → Mark 取数，旁边挂着卡槽门：读取数；上游 = 图像源、Mark、找圆1（不含门与卡槽）
    f.nodes << mk(QStringLiteral("找圆1"), QStringLiteral("FindCircle")) << mk(kMarkPickNode, kMarkPickType)
            << mk(QStringLiteral("门·来料预检"), QStringLiteral("Condition")) << mk(QStringLiteral("读码"), QStringLiteral("DataCode"));
    f.edges << FlowEdge{QStringLiteral("Mark"), QStringLiteral("找圆1")} << FlowEdge{QStringLiteral("找圆1"), kMarkPickNode}
            << FlowEdge{QStringLiteral("Mark"), QStringLiteral("门·来料预检")} << FlowEdge{QStringLiteral("门·来料预检"), QStringLiteral("读码")};
    CHECK(asmMarkReadNode(f, QStringLiteral("Mark")) == kMarkPickNode);
    CHECK(asmMarkUpstream(f, kMarkPickNode) == QStringList{QStringLiteral("图像源"), QStringLiteral("Mark"), QStringLiteral("找圆1")});
    CHECK(asmMarkUpstream(f, QStringLiteral("不在")).isEmpty());
    // 20261109 ZJH 取数节点的读法：对位口径，不取反、看 found
    AsmLocatorOutputs lo;
    REQUIRE(asmLocatorOutputs(kMarkPickType, &lo));
    CHECK(lo.strX == QStringLiteral("x"));
    CHECK(lo.strY == QStringLiteral("y"));
    CHECK(lo.strAngle == QStringLiteral("angle"));
    CHECK_FALSE(lo.bNegateAngle);
    CHECK(lo.strFound == QStringLiteral("found"));
}

TEST_CASE("Mark 工具链 P2 纯逻辑: 加工具接在链尾、第一次加一并建取数（缺省读 Mark、结果不变）、名字取没用过的序号、卡槽支不动") {
    // 20261109 ZJH 位置工位：图像源 → Mark（形状匹配），Mark 旁边挂着卡槽门
    Flow f;
    f.nodes = {mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")), mk(QStringLiteral("Mark"), QStringLiteral("ShapeMatch")),
               mk(QStringLiteral("门·来料预检"), QStringLiteral("Condition"))};
    f.edges = {FlowEdge{QStringLiteral("图像源"), QStringLiteral("Mark")}, FlowEdge{QStringLiteral("Mark"), QStringLiteral("门·来料预检")}};
    CHECK(asmMarkChainTools(f, QStringLiteral("Mark")) == QStringList{QStringLiteral("Mark")});
    CHECK(asmMarkChainSummary(f, QStringLiteral("Mark")).isEmpty());   // 20261109 ZJH 没有链：卡片上不写
    AsmChainKind kCircle;
    REQUIRE(asmMarkChainKind(QStringLiteral("circle"), &kCircle));
    QString strNew, strErr;
    REQUIRE(asmMarkChainAdd(&f, QStringLiteral("Mark"), QStringLiteral("ShapeMatch"), kCircle, &strNew, &strErr));
    CHECK(strNew == QStringLiteral("找圆1"));
    CHECK(f.node(strNew)->strType == QStringLiteral("FindCircle"));
    // 20261109 ZJH 一并建了取数：缺省点取 Mark、角度取 Mark 的匹配角度（结果与加之前一样）
    const FlowNode* pPick = f.node(kMarkPickNode);
    REQUIRE(pPick != nullptr);
    CHECK(pPick->strType == kMarkPickType);
    CHECK(pPick->params.value(QStringLiteral("pointFrom")).toString() == QStringLiteral("Mark"));
    CHECK(pPick->params.value(QStringLiteral("angleFrom")).toString() == QStringLiteral("Mark.angle"));
    CHECK(f.predecessors(QStringLiteral("找圆1")) == QStringList{QStringLiteral("Mark")});
    CHECK(f.predecessors(kMarkPickNode) == QStringList{QStringLiteral("找圆1")});
    CHECK(f.predecessors(QStringLiteral("门·来料预检")) == QStringList{QStringLiteral("Mark")});   // 20261109 ZJH 卡槽支不动
    // 20261109 ZJH 再加一条找线：接在链尾、取数改接在它后面
    AsmChainKind kLine;
    REQUIRE(asmMarkChainKind(QStringLiteral("findLine"), &kLine));
    REQUIRE(asmMarkChainAdd(&f, QStringLiteral("Mark"), QStringLiteral("ShapeMatch"), kLine, &strNew, &strErr));
    CHECK(strNew == QStringLiteral("找线1"));
    CHECK(f.predecessors(QStringLiteral("找线1")) == QStringList{QStringLiteral("找圆1")});
    CHECK(f.predecessors(kMarkPickNode) == QStringList{QStringLiteral("找线1")});
    CHECK(asmMarkChainTools(f, QStringLiteral("Mark")) == QStringList{QStringLiteral("Mark"), QStringLiteral("找圆1"), QStringLiteral("找线1")});
    REQUIRE(asmMarkChainAdd(&f, QStringLiteral("Mark"), QStringLiteral("ShapeMatch"), kLine, &strNew, &strErr));
    CHECK(strNew == QStringLiteral("找线2"));   // 20261109 ZJH 序号往上取
    QString strErr2;
    CHECK(Flow::validate(f, nullptr, &strErr2));   // 20261109 ZJH 结构合法（无环、边两头都在）
    // 20261109 ZJH 二次匹配：指定区域里找（跟粗定位的基准）
    AsmChainKind kFine;
    REQUIRE(asmMarkChainKind(QStringLiteral("fineShape"), &kFine));
    CHECK(kFine.strType == QStringLiteral("ShapeMatch"));
    CHECK(kFine.psInit.value(QStringLiteral("searchMode")).toString() == QStringLiteral("roi"));
    // 20261109 ZJH 卡尺：出点（边对中点）、按坐标可取边 1 列 / 行；拟合直线出点与 phi；找圆不出角度
    CHECK(asmChainOutputs(QStringLiteral("Caliper")).bPoint);
    CHECK(asmChainOutputs(QStringLiteral("Caliper")).lstCoords.contains(QStringLiteral("edge1Col")));
    CHECK(asmChainOutputs(QStringLiteral("FitLine")).strAngle == QStringLiteral("phi"));
    CHECK(asmChainOutputs(QStringLiteral("FindCorner")).strAngle == QStringLiteral("dir"));
    CHECK(asmChainOutputs(QStringLiteral("FindCircle")).strAngle.isEmpty());
}

TEST_CASE("Mark 工具链 P2 纯逻辑: 设取数只认链上的工具与它出的字段；几何运算按工具定线 / 点；删工具前后接上、引用退回 Mark，删光回到老样子") {
    Flow f;
    f.nodes = {mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")), mk(QStringLiteral("Mark"), QStringLiteral("FindCorner"))};
    f.edges = {FlowEdge{QStringLiteral("图像源"), QStringLiteral("Mark")}};
    AsmChainKind kLine, kGeo, kCal;
    REQUIRE(asmMarkChainKind(QStringLiteral("findLine"), &kLine));
    REQUIRE(asmMarkChainKind(QStringLiteral("intersect"), &kGeo));
    REQUIRE(asmMarkChainKind(QStringLiteral("caliper"), &kCal));
    QString strNew, strErr;
    REQUIRE(asmMarkChainAdd(&f, QStringLiteral("Mark"), QStringLiteral("FindCorner"), kLine, &strNew, &strErr));   // 找线1
    // 20261109 ZJH 找顶点当 Mark：取数缺省角度取 dir
    CHECK(f.node(kMarkPickNode)->params.value(QStringLiteral("angleFrom")).toString() == QStringLiteral("Mark.dir"));
    REQUIRE(asmMarkChainAdd(&f, QStringLiteral("Mark"), QStringLiteral("FindCorner"), kLine, &strNew, &strErr));   // 找线2
    REQUIRE(asmMarkChainAdd(&f, QStringLiteral("Mark"), QStringLiteral("FindCorner"), kGeo, &strNew, &strErr));    // 交点1
    CHECK(strNew == QStringLiteral("交点1"));
    // 20261109 ZJH 几何运算：两条线求交点，类型按工具定
    REQUIRE(asmMarkChainSetGeo(&f, QStringLiteral("Mark"), QStringLiteral("交点1"), QStringLiteral("找线1"), QStringLiteral("找线2"), QStringLiteral("intersect"), &strErr));
    const FlowNode* pGeo = f.node(QStringLiteral("交点1"));
    CHECK(pGeo->params.value(QStringLiteral("nodeA")).toString() == QStringLiteral("找线1"));
    CHECK(pGeo->params.value(QStringLiteral("kindA")).toString() == QStringLiteral("line"));
    CHECK(pGeo->params.value(QStringLiteral("kindB")).toString() == QStringLiteral("line"));
    CHECK(pGeo->params.value(QStringLiteral("measure")).toString() == QStringLiteral("intersect"));
    // 20261109 ZJH 元素不在链上 / 算法认不得：拒、流程不动
    const Flow fBefore = f;
    CHECK_FALSE(asmMarkChainSetGeo(&f, QStringLiteral("Mark"), QStringLiteral("交点1"), QStringLiteral("不在"), QStringLiteral("找线2"), QStringLiteral("intersect"), &strErr));
    CHECK_FALSE(asmMarkChainSetGeo(&f, QStringLiteral("Mark"), QStringLiteral("交点1"), QStringLiteral("找线1"), QStringLiteral("找线2"), QStringLiteral("distance"), &strErr));
    CHECK(f.toJson() == fBefore.toJson());
    // 20261109 ZJH 设取数：点取交点1、角度取找线1 的方向
    quartz::abi::ParamSet ps;
    ps.set(QStringLiteral("pointFrom"), QStringLiteral("交点1"));
    ps.set(QStringLiteral("angleFrom"), QStringLiteral("找线1.phi"));
    REQUIRE(asmMarkChainSetPick(&f, QStringLiteral("Mark"), ps, &strErr));
    CHECK(f.node(kMarkPickNode)->params.value(QStringLiteral("pointFrom")).toString() == QStringLiteral("交点1"));
    CHECK(f.node(kMarkPickNode)->params.value(QStringLiteral("xFrom")).toString().isEmpty());   // 20261109 ZJH 没给的键清空
    CHECK_FALSE(asmMarkChainSummary(f, QStringLiteral("Mark")).isEmpty());
    // 20261109 ZJH 引用不在链上 / 字段不是那种工具出的：拒、流程不动
    const Flow fPick = f;
    quartz::abi::ParamSet psBad;
    psBad.set(QStringLiteral("pointFrom"), QStringLiteral("不在"));
    CHECK_FALSE(asmMarkChainSetPick(&f, QStringLiteral("Mark"), psBad, &strErr));
    psBad = quartz::abi::ParamSet();
    psBad.set(QStringLiteral("pointFrom"), QStringLiteral("交点1"));
    psBad.set(QStringLiteral("angleFrom"), QStringLiteral("交点1.phi"));   // 20261109 ZJH 几何运算不出角度
    CHECK_FALSE(asmMarkChainSetPick(&f, QStringLiteral("Mark"), psBad, &strErr));
    CHECK(f.toJson() == fPick.toJson());
    // 20261109 ZJH 删找线1：前后接上；交点1 的元素 A 清空、取数角度退回 Mark 的 dir
    REQUIRE(asmMarkChainRemove(&f, QStringLiteral("Mark"), QStringLiteral("FindCorner"), QStringLiteral("找线1"), &strErr));
    CHECK(f.node(QStringLiteral("找线1")) == nullptr);
    CHECK(f.predecessors(QStringLiteral("找线2")) == QStringList{QStringLiteral("Mark")});
    CHECK(f.node(QStringLiteral("交点1"))->params.value(QStringLiteral("nodeA")).toString().isEmpty());
    CHECK(f.node(kMarkPickNode)->params.value(QStringLiteral("angleFrom")).toString() == QStringLiteral("Mark.dir"));
    CHECK(f.node(kMarkPickNode)->params.value(QStringLiteral("pointFrom")).toString() == QStringLiteral("Mark"));   // 20261109 ZJH 评审次要 7：交点的元素 A 没了（断了）——取数的点级联退回 Mark
    // 20261109 ZJH Mark 与取数不能删
    CHECK_FALSE(asmMarkChainRemove(&f, QStringLiteral("Mark"), QStringLiteral("FindCorner"), QStringLiteral("Mark"), &strErr));
    CHECK_FALSE(asmMarkChainRemove(&f, QStringLiteral("Mark"), QStringLiteral("FindCorner"), kMarkPickNode, &strErr));
    // 20261109 ZJH 删光：取数跟着删、边接回原样
    REQUIRE(asmMarkChainRemove(&f, QStringLiteral("Mark"), QStringLiteral("FindCorner"), QStringLiteral("找线2"), &strErr));
    REQUIRE(asmMarkChainRemove(&f, QStringLiteral("Mark"), QStringLiteral("FindCorner"), QStringLiteral("交点1"), &strErr));
    CHECK(f.node(kMarkPickNode) == nullptr);
    CHECK(f.nodes.size() == 2);
    CHECK(f.edges.size() == 1);
    CHECK(asmMarkReadNode(f, QStringLiteral("Mark")) == QStringLiteral("Mark"));
}

TEST_CASE("Mark 工具链 评审: 交点的算法 / 元素类型与二次匹配的「只在框里找」随方案——别的配方没这个节点、或存着旧值，合成后照样是方案那份") {
    quartz::vision::ToolRegistry registry;
    quartz::vision::PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    Flow f;
    f.nodes = {mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")), mk(QStringLiteral("Mark"), QStringLiteral("ShapeMatch"))};
    f.edges = {FlowEdge{QStringLiteral("图像源"), QStringLiteral("Mark")}};
    AsmChainKind kLine, kGeo, kFine;
    REQUIRE(asmMarkChainKind(QStringLiteral("findLine"), &kLine));
    REQUIRE(asmMarkChainKind(QStringLiteral("intersect"), &kGeo));
    REQUIRE(asmMarkChainKind(QStringLiteral("fineShape"), &kFine));
    QString strNew, strErr;
    REQUIRE(asmMarkChainAdd(&f, QStringLiteral("Mark"), QStringLiteral("ShapeMatch"), kLine, &strNew, &strErr));
    REQUIRE(asmMarkChainAdd(&f, QStringLiteral("Mark"), QStringLiteral("ShapeMatch"), kLine, &strNew, &strErr));
    REQUIRE(asmMarkChainAdd(&f, QStringLiteral("Mark"), QStringLiteral("ShapeMatch"), kGeo, &strNew, &strErr));
    REQUIRE(asmMarkChainAdd(&f, QStringLiteral("Mark"), QStringLiteral("ShapeMatch"), kFine, &strNew, &strErr));   // 精定位1
    // 20261109 ZJH 交点改成两线中点（算法随方案）
    REQUIRE(asmMarkChainSetGeo(&f, QStringLiteral("Mark"), QStringLiteral("交点1"), QStringLiteral("找线1"), QStringLiteral("找线2"), QStringLiteral("midpoint"), &strErr));
    quartz::vision::Solution flowDoc = quartz::vision::Solution::makeEmpty(QStringLiteral("链"));
    quartz::vision::StationDef st;
    st.strName = QStringLiteral("位置1");
    st.flow = f;
    flowDoc.stations << st;
    for (int nCase = 0; nCase < 2; ++nCase) {   // 20261109 ZJH 0 = 配方没有这几个节点；1 = 配方存着旧值
        INFO("case ", nCase);
        quartz::vision::RecipeDoc recipe;
        recipe.strName = QStringLiteral("B");
        if (nCase == 1) {
            quartz::abi::ParamSet psOld;
            psOld.set(QStringLiteral("measure"), QStringLiteral("distance"));
            psOld.set(QStringLiteral("kindA"), QStringLiteral("point"));
            recipe.mapParams.insert(quartz::vision::RecipeDoc::paramKey(QStringLiteral("位置1"), QStringLiteral("交点1")), psOld);
            quartz::abi::ParamSet psFine;
            psFine.set(QStringLiteral("searchMode"), QStringLiteral("full"));
            recipe.mapParams.insert(quartz::vision::RecipeDoc::paramKey(QStringLiteral("位置1"), QStringLiteral("精定位1")), psFine);
        }
        quartz::vision::Solution out;
        REQUIRE(quartz::vision::composeSolution(flowDoc, recipe, registry, &out, &strErr));
        const FlowNode* pGeo = out.station(QStringLiteral("位置1"))->flow.node(QStringLiteral("交点1"));
        const FlowNode* pFine = out.station(QStringLiteral("位置1"))->flow.node(QStringLiteral("精定位1"));
        REQUIRE(pGeo != nullptr);
        REQUIRE(pFine != nullptr);
        CHECK(pGeo->params.value(QStringLiteral("measure")).toString() == QStringLiteral("midpoint"));
        CHECK(pGeo->params.value(QStringLiteral("kindA")).toString() == QStringLiteral("line"));
        CHECK(pGeo->params.value(QStringLiteral("nodeA")).toString() == QStringLiteral("找线1"));   // 20261109 ZJH 元素本就是连线键
        CHECK(pFine->params.value(QStringLiteral("searchMode")).toString() == QStringLiteral("roi"));
    }
}

TEST_CASE("Mark 工具链 评审: 卡尺不能当几何运算的元素；删找线时交点断了——取数退回 Mark；角度字段指着被删的不清合法的两点连线") {
    Flow f;
    f.nodes = {mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")), mk(QStringLiteral("Mark"), QStringLiteral("ShapeMatch"))};
    f.edges = {FlowEdge{QStringLiteral("图像源"), QStringLiteral("Mark")}};
    AsmChainKind kLine, kGeo, kCal, kCircle;
    REQUIRE(asmMarkChainKind(QStringLiteral("findLine"), &kLine));
    REQUIRE(asmMarkChainKind(QStringLiteral("intersect"), &kGeo));
    REQUIRE(asmMarkChainKind(QStringLiteral("caliper"), &kCal));
    REQUIRE(asmMarkChainKind(QStringLiteral("circle"), &kCircle));
    QString strNew, strErr;
    for (const AsmChainKind* k : {&kLine, &kLine, &kCal, &kCircle, &kCircle, &kGeo}) {   // 找线1 找线2 卡尺1 找圆1 找圆2 交点1
        REQUIRE(asmMarkChainAdd(&f, QStringLiteral("Mark"), QStringLiteral("ShapeMatch"), *k, &strNew, &strErr));
    }
    CHECK_FALSE(asmChainGeoElementOk(QStringLiteral("Caliper")));
    CHECK(asmChainGeoElementOk(QStringLiteral("FitLine")));
    CHECK_FALSE(asmMarkChainSetGeo(&f, QStringLiteral("Mark"), QStringLiteral("交点1"), QStringLiteral("卡尺1"), QStringLiteral("找圆1"), QStringLiteral("midpoint"), &strErr));
    REQUIRE(asmMarkChainSetGeo(&f, QStringLiteral("Mark"), QStringLiteral("交点1"), QStringLiteral("找线1"), QStringLiteral("找线2"), QStringLiteral("intersect"), &strErr));
    quartz::abi::ParamSet ps;
    ps.set(QStringLiteral("pointFrom"), QStringLiteral("交点1"));
    ps.set(QStringLiteral("angleFrom"), QStringLiteral("找线1.phi"));
    ps.set(QStringLiteral("lineFrom"), QStringLiteral("找圆1;找圆2"));
    REQUIRE(asmMarkChainSetPick(&f, QStringLiteral("Mark"), ps, &strErr));
    REQUIRE(asmMarkChainRemove(&f, QStringLiteral("Mark"), QStringLiteral("ShapeMatch"), QStringLiteral("找线1"), &strErr));
    const FlowNode* pPick = f.node(kMarkPickNode);
    REQUIRE(pPick != nullptr);
    CHECK(f.node(QStringLiteral("交点1"))->params.value(QStringLiteral("nodeA")).toString().isEmpty());
    CHECK(pPick->params.value(QStringLiteral("pointFrom")).toString() == QStringLiteral("Mark"));      // 20261109 ZJH 交点断了：点退回 Mark
    CHECK(pPick->params.value(QStringLiteral("lineFrom")).toString() == QStringLiteral("找圆1;找圆2"));   // 20261109 ZJH 合法的连线留着
}

TEST_CASE("Mark 工具链 变异补漏: 删掉取数直接指着的工具——点退回 Mark；交点的元素排在它后面——拒") {
    Flow f;
    f.nodes = {mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")), mk(QStringLiteral("Mark"), QStringLiteral("ShapeMatch"))};
    f.edges = {FlowEdge{QStringLiteral("图像源"), QStringLiteral("Mark")}};
    AsmChainKind kCircle, kGeo, kLine;
    REQUIRE(asmMarkChainKind(QStringLiteral("circle"), &kCircle));
    REQUIRE(asmMarkChainKind(QStringLiteral("intersect"), &kGeo));
    REQUIRE(asmMarkChainKind(QStringLiteral("findLine"), &kLine));
    QString strNew, strErr;
    for (const AsmChainKind* k : {&kCircle, &kCircle, &kGeo, &kLine}) {   // 找圆1 找圆2 交点1 找线1
        REQUIRE(asmMarkChainAdd(&f, QStringLiteral("Mark"), QStringLiteral("ShapeMatch"), *k, &strNew, &strErr));
    }
    // 20261109 ZJH 交点1 的元素选排在它后面的找线1：拒（它跑的时候找线1 还没跑）
    CHECK_FALSE(asmMarkChainSetGeo(&f, QStringLiteral("Mark"), QStringLiteral("交点1"), QStringLiteral("找圆1"), QStringLiteral("找线1"), QStringLiteral("midpoint"), &strErr));
    REQUIRE(asmMarkChainSetGeo(&f, QStringLiteral("Mark"), QStringLiteral("交点1"), QStringLiteral("找圆1"), QStringLiteral("找圆2"), QStringLiteral("midpoint"), &strErr));
    quartz::abi::ParamSet ps;
    ps.set(QStringLiteral("pointFrom"), QStringLiteral("找线1"));
    REQUIRE(asmMarkChainSetPick(&f, QStringLiteral("Mark"), ps, &strErr));
    REQUIRE(asmMarkChainRemove(&f, QStringLiteral("Mark"), QStringLiteral("ShapeMatch"), QStringLiteral("找线1"), &strErr));
    CHECK(f.node(kMarkPickNode)->params.value(QStringLiteral("pointFrom")).toString() == QStringLiteral("Mark"));   // 20261109 ZJH 点退回 Mark
}

TEST_CASE("Mark 工具链 P2 纯逻辑: Mark 换了类型——取数里 Mark 的角度字段跟着换（找圆不出角度就清掉）；别的引用不动") {
    Flow f;
    f.nodes = {mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")), mk(QStringLiteral("Mark"), QStringLiteral("ShapeMatch"))};
    f.edges = {FlowEdge{QStringLiteral("图像源"), QStringLiteral("Mark")}};
    AsmChainKind kCircle;
    REQUIRE(asmMarkChainKind(QStringLiteral("circle"), &kCircle));
    QString strNew, strErr;
    REQUIRE(asmMarkChainAdd(&f, QStringLiteral("Mark"), QStringLiteral("ShapeMatch"), kCircle, &strNew, &strErr));
    CHECK(f.node(kMarkPickNode)->params.value(QStringLiteral("angleFrom")).toString() == QStringLiteral("Mark.angle"));
    f.node(QStringLiteral("Mark"))->strType = QStringLiteral("FindCorner");   // 20261109 ZJH 位置表把定位方式换成找顶点
    CHECK(asmMarkPickReconcile(&f, QStringLiteral("Mark"), QStringLiteral("FindCorner")));
    CHECK(f.node(kMarkPickNode)->params.value(QStringLiteral("angleFrom")).toString() == QStringLiteral("Mark.dir"));
    f.node(QStringLiteral("Mark"))->strType = QStringLiteral("FindCircle");   // 20261109 ZJH 再换成找圆：不出角度
    CHECK(asmMarkPickReconcile(&f, QStringLiteral("Mark"), QStringLiteral("FindCircle")));
    CHECK(f.node(kMarkPickNode)->params.value(QStringLiteral("angleFrom")).toString().isEmpty());
    CHECK_FALSE(asmMarkPickReconcile(&f, QStringLiteral("Mark"), QStringLiteral("FindCircle")));   // 20261109 ZJH 再来一次：没动
}

TEST_CASE("Mark 工具链 图像级: 两个点的位置工位都接「Mark 取数」照读 Mark 的点与角度——全流程收敛、真实残差 < 0.005 mm") {
    quartz::test::AsmImageRig rig(2);
    quartz::abi::ParamSet ps;
    ps.set(QStringLiteral("pointFrom"), QStringLiteral("Mark"));
    ps.set(QStringLiteral("angleFrom"), QStringLiteral("Mark.angle"));   // 20261109 ZJH 匹配角度：取数节点取反，与直接读 Mark 同一口径
    addChain(rig, {}, ps);
    rig.start();
    const AsmCompletion c = rig.fire(AsmAction::Full);
    INFO("错误：", c.strErr.toStdString());
    CHECK(c.outcome == quartz::vision::RunOutcome::Done);
    CHECK(c.bOk);
    const auto pStage = rig.pAsm->simStage(QStringLiteral("装配1"));
    const auto pScene = rig.pAsm->scene(QStringLiteral("装配1"));
    REQUIRE(pStage != nullptr);
    REQUIRE(pScene != nullptr);
    double dDeg = 0.0;
    const double dMm = pScene->residualMm(pStage->axis(), &dDeg);
    CHECK(dMm < 0.005);
    CHECK(dDeg < 0.005);
}

TEST_CASE("Mark 工具链 图像级: 取数指向不存在的工具 → 对位失败、原因点名；链上工具失败（取数没跑到）→ 原因点名那个工具") {
    SUBCASE("取数的点指向不存在的工具") {
        quartz::test::AsmImageRig rig(1);
        quartz::abi::ParamSet ps;
        ps.set(QStringLiteral("pointFrom"), QStringLiteral("不存在的工具"));
        addChain(rig, {}, ps);
        rig.start();
        const AsmCompletion c = rig.fire(AsmAction::Full);
        INFO("错误：", c.strErr.toStdString());
        CHECK_FALSE(c.bOk);
        CHECK(c.strErr.contains(QStringLiteral("不存在的工具")));   // 20261109 ZJH 端口读的是取数节点：原因是它写的
    }
    SUBCASE("链上的几何运算没接好") {
        quartz::test::AsmImageRig rig(1);
        quartz::abi::ParamSet ps;
        ps.set(QStringLiteral("pointFrom"), QStringLiteral("交点1"));
        addChain(rig, {mk(QStringLiteral("交点1"), QStringLiteral("GeoCalc"))}, ps);   // 20261109 ZJH 两个元素都没选：每轮接线错
        rig.start();
        const AsmCompletion c = rig.fire(AsmAction::Full);
        INFO("错误：", c.strErr.toStdString());
        CHECK_FALSE(c.bOk);
        CHECK(c.strErr.contains(QStringLiteral("交点1")));   // 20261109 ZJH 点名链上那个工具（不是只说「取数节点没运行」）
    }
}
