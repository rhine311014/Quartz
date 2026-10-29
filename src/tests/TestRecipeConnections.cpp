// 20261024 ZJH P2-a5 工具之间的连线归方案（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §2 P2a-11，用户 10-24 选 A）。
//
// 为什么非测不可：
//   · 连线原来是节点参数、随配方整份覆盖——换型可能换掉连线，「全部用缺省」新建的配方连线全清（工具标黄、跑不起来）；
//   · 改成：连线（整个值就是引用的四种格式）一律取流程的，配方里的不用、不写；发送模板 / PLC 分配表 / 计算规则仍随配方；
//   · 老配方（版本 < 3）连线随配方存过：老程序把没设定的节点重置成缺省、连「尚未设定」标记一起写进了流程文件——
//     流程那份靠不住时要沿用配方的（不丢）；靠得住却不同时以方案为准、逐条报出来（判定规则左右字段归方案、上下限在配方，对不上会误判）；
//   · 只接了一条线不算审过这份配方的参数值（不撤「尚未设定」）；连线不推到别的配方。
#include <doctest/doctest.h>
#include "AtomicFile.h"      // backupPathOf：退备份那条路
#include "FileFormat.h"      // kRecipeFormatVersion
#include "NodeRefs.h"        // isConnectionFormat / connectionKeysFor
#include "PluginHost.h"
#include "RecipeDiff.h"      // 被测：连线行不可推送
#include "RecipeDoc.h"       // 被测：composeSolution / extractRecipe / flowDocOf / saveSolutionFile / loadSolutionFile
#include "RecipeManager.h"   // 被测：另存为新配方写出的流程文件
#include "RecipePush.h"      // 被测：planPush 跳过连线
#include "Solution.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

using namespace quartz;
using namespace quartz::vision;

namespace {

// 20261024 ZJH 一个节点
FlowNode node(const QString& strName, const QString& strType, const QVariantMap& mapParams) {
    FlowNode n;   // 20261024 ZJH 结果
    n.strName = strName;
    n.strType = strType;
    for (auto it = mapParams.constBegin(); it != mapParams.constEnd(); ++it) n.params.set(it.key(), it.value());
    return n;
}

// 20261024 ZJH 流程「线A」：工位 S 里 图像源 → 定位（吃图）→ 判定（看定位、规则左字段）→ 发送（模板里引用定位）
Solution flowA() {
    Solution sol = Solution::makeEmpty(QStringLiteral("线A"));
    StationDef st;
    st.strName = QStringLiteral("S");
    st.flow.nodes << node(QStringLiteral("图像源"), QStringLiteral("ImageSource"), {});
    st.flow.nodes << node(QStringLiteral("定位"), QStringLiteral("ShapeMatchX"),
                          {{QStringLiteral("imageFrom"), QStringLiteral("图像源.image")}, {QStringLiteral("minScore"), 0.5}});
    st.flow.nodes << node(QStringLiteral("判定"), QStringLiteral("Judge"),
                          {{QStringLiteral("useNodes"), QStringLiteral("定位")}, {QStringLiteral("rule1Left"), QStringLiteral("定位.score")}, {QStringLiteral("rule1Min"), 0.8}});
    st.flow.nodes << node(QStringLiteral("发送"), QStringLiteral("SendResult"), {{QStringLiteral("template"), QStringLiteral("{定位.x}")}});
    sol.stations << st;
    return sol;
}

const FlowNode* nodeOf(const Solution& sol, const QString& strNode) {
    return sol.stations.isEmpty() ? nullptr : sol.stations.first().flow.node(strNode);
}

// 20261024 ZJH 一份配方：nVersion 给老版本号就是老程序存的
RecipeDoc recipeOf(const QString& strName, int nVersion) {
    RecipeDoc r;   // 20261024 ZJH 结果
    r.strName = strName;
    r.strFlow = QStringLiteral("线A");
    r.nVersion = nVersion;
    return r;
}

// 20261024 ZJH 一组说明里有没有同时含这几段的
bool anyContains(const QStringList& lst, const QStringList& lstParts) {
    for (const QString& s : lst) {
        bool bAll = true;   // 20261024 ZJH 这一句全都含
        for (const QString& strPart : lstParts) bAll = bAll && s.contains(strPart);
        if (bAll) return true;
    }
    return false;
}

// 20261024 ZJH 真实插件注册表（setParam 按规格校验）
ToolRegistry& connReg() {
    static ToolRegistry s_reg;      // 20261024 ZJH 进程内一份
    static bool s_bLoaded = false;  // 20261024 ZJH 装过没有
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_reg);
        s_bLoaded = true;
    }
    return s_reg;
}

// 20261024 ZJH 读一份 JSON 文件
QJsonObject readJson(const QString& strPath) {
    QFile f(strPath);
    if (!f.open(QIODevice::ReadOnly)) return QJsonObject();
    return QJsonDocument::fromJson(f.readAll()).object();
}

}   // namespace

TEST_CASE("P2-a5 connection formats: the four whole-value reference formats are connections; template, PLC rows and calc rules are not") {
    CHECK(isConnectionFormat(NodeRefFormat::FieldRefList));
    CHECK(isConnectionFormat(NodeRefFormat::FieldRef));
    CHECK(isConnectionFormat(NodeRefFormat::BareName));
    CHECK(isConnectionFormat(NodeRefFormat::NameList));
    CHECK_FALSE(isConnectionFormat(NodeRefFormat::Template));
    CHECK_FALSE(isConnectionFormat(NodeRefFormat::JsonRowsKey));
    CHECK_FALSE(isConnectionFormat(NodeRefFormat::JsonRowsExpr));
    const QStringList lstJudge = connectionKeysFor(QStringLiteral("Judge"));   // 20261024 ZJH 判定：吃图键（所有类型都有）+ useNodes + 规则左右
    CHECK(lstJudge.contains(QStringLiteral("imageFrom")));
    CHECK(lstJudge.contains(QStringLiteral("useNodes")));
    CHECK(lstJudge.contains(QStringLiteral("rule4Right")));
    CHECK_FALSE(connectionKeysFor(QStringLiteral("SendResult")).contains(QStringLiteral("template")));
    CHECK(connectionKeysFor(QStringLiteral("FitPoints")).contains(QStringLiteral("pointsFrom")));   // 20261024 ZJH 裸节点名也是连线
}

TEST_CASE("P2-a5 compose: connections come from the flow whatever the recipe says; values from the recipe; a differing recipe connection is reported per key") {
    const Solution flow = flowA();
    RecipeDoc recipe = recipeOf(QStringLiteral("手改配方"), kRecipeFormatVersion);   // 20261024 ZJH 新格式里却写着连线（手改 / 别处拷来）
    abi::ParamSet psLocate;
    psLocate.set(QStringLiteral("imageFrom"), QStringLiteral("别的.image"));   // 20261024 ZJH 与流程不同
    psLocate.set(QStringLiteral("minScore"), 0.7);                            // 20261024 ZJH 尺寸相关的值
    recipe.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("定位")), psLocate);
    abi::ParamSet psJudge;   // 20261024 ZJH 配方里没写 useNodes / rule1Left：照样取流程的
    psJudge.set(QStringLiteral("rule1Min"), 0.9);
    recipe.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("判定")), psJudge);
    abi::ParamSet psSend;    // 20261024 ZJH 模板仍随配方
    psSend.set(QStringLiteral("template"), QStringLiteral("{定位.y}"));
    recipe.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("发送")), psSend);
    ToolRegistry reg;   // 20261024 ZJH 空注册表（没写的节点缺省为空）
    Solution out;
    QString strErr;
    QStringList lstWarn, lstConflict;
    REQUIRE_MESSAGE(composeSolution(flow, recipe, reg, &out, &strErr, &lstWarn, &lstConflict), strErr.toStdString());
    const FlowNode* pLocate = nodeOf(out, QStringLiteral("定位"));
    REQUIRE(pLocate != nullptr);
    CHECK(pLocate->params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("图像源.image"));   // 20261024 ZJH 流程的
    CHECK(pLocate->params.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.7));             // 20261024 ZJH 配方的
    const FlowNode* pJudge = nodeOf(out, QStringLiteral("判定"));
    REQUIRE(pJudge != nullptr);
    CHECK(pJudge->params.value(QStringLiteral("useNodes")).toString() == QStringLiteral("定位"));
    CHECK(pJudge->params.value(QStringLiteral("rule1Left")).toString() == QStringLiteral("定位.score"));
    CHECK(pJudge->params.value(QStringLiteral("rule1Min")).toDouble() == doctest::Approx(0.9));
    CHECK(nodeOf(out, QStringLiteral("发送"))->params.value(QStringLiteral("template")).toString() == QStringLiteral("{定位.y}"));   // 20261024 ZJH 模板随配方
    REQUIRE(lstConflict.size() == 1);   // 20261024 ZJH 逐节点一句：只有定位这一处不同
    CHECK(anyContains(lstConflict, {QStringLiteral("手改配方"), QStringLiteral("S/定位"), QStringLiteral("imageFrom"), QStringLiteral("别的.image"), QStringLiteral("图像源.image")}));
    CHECK_FALSE(anyContains(lstWarn, {QStringLiteral("连线")}));   // 20261024 ZJH 给了冲突出参：不再混进告警
    // 20261024 ZJH 不给冲突出参：进告警（老调用方照样看得见）
    QStringList lstWarnOnly;
    REQUIRE(composeSolution(flow, recipe, reg, &out, &strErr, &lstWarnOnly));
    CHECK(anyContains(lstWarnOnly, {QStringLiteral("S/定位"), QStringLiteral("imageFrom")}));
}

TEST_CASE("P2-a5 compose: equal connections say nothing, old or new recipe") {
    for (const int nVersion : {1, kRecipeFormatVersion}) {
        CAPTURE(nVersion);
        RecipeDoc recipe = recipeOf(QStringLiteral("一致"), nVersion);
        abi::ParamSet psLocate;   // 20261024 ZJH 连线与流程一字不差
        psLocate.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
        psLocate.set(QStringLiteral("minScore"), 0.6);
        recipe.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("定位")), psLocate);
        abi::ParamSet psJudge;
        psJudge.set(QStringLiteral("useNodes"), QStringLiteral("定位"));
        psJudge.set(QStringLiteral("rule1Left"), QStringLiteral("定位.score"));
        recipe.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("判定")), psJudge);
        ToolRegistry reg;
        Solution out;
        QString strErr;
        QStringList lstWarn, lstConflict;
        REQUIRE(composeSolution(flowA(), recipe, reg, &out, &strErr, &lstWarn, &lstConflict));
        CHECK(lstConflict.isEmpty());
        CHECK_FALSE(anyContains(lstWarn, {QStringLiteral("连线")}));
    }
}

TEST_CASE("P2-a5 compose: a bare-name connection (FitPoints pointsFrom) also comes from the flow") {
    Solution flow = flowA();
    flow.stations.first().flow.nodes << node(QStringLiteral("拟合"), QStringLiteral("FitPoints"),
                                             {{QStringLiteral("pointsFrom"), QStringLiteral("定位")}, {QStringLiteral("minPoints"), 5}});
    RecipeDoc recipe = recipeOf(QStringLiteral("配方"), kRecipeFormatVersion);
    abi::ParamSet psFit;
    psFit.set(QStringLiteral("pointsFrom"), QStringLiteral("别的"));
    psFit.set(QStringLiteral("minPoints"), 7);
    recipe.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("拟合")), psFit);
    ToolRegistry reg;
    Solution out;
    QString strErr;
    QStringList lstConflict;
    REQUIRE(composeSolution(flow, recipe, reg, &out, &strErr, nullptr, &lstConflict));
    CHECK(nodeOf(out, QStringLiteral("拟合"))->params.value(QStringLiteral("pointsFrom")).toString() == QStringLiteral("定位"));
    CHECK(nodeOf(out, QStringLiteral("拟合"))->params.value(QStringLiteral("minPoints")).toInt() == 7);
    CHECK(anyContains(lstConflict, {QStringLiteral("S/拟合"), QStringLiteral("pointsFrom")}));
    const RecipeDoc back = extractRecipe(out, QStringLiteral("线A"), QStringLiteral("配方"));   // 20261024 ZJH 存回去也不写
    CHECK_FALSE(back.mapParams.value(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("拟合"))).contains(QStringLiteral("pointsFrom")));
}

TEST_CASE("P2-a5 compose: a connection the flow leaves at default is not taken from the recipe; an unset node still gets the flow's connections") {
    Solution flow = flowA();
    flow.stations.first().flow.nodes[1].params = abi::ParamSet();   // 20261024 ZJH 流程里「定位」什么都没写（连线 = 缺省）
    flow.stations.first().flow.nodes[1].params.set(QStringLiteral("minScore"), 0.5);
    RecipeDoc recipe = recipeOf(QStringLiteral("配方"), kRecipeFormatVersion);   // 20261024 ZJH 新格式：不认配方里的连线
    abi::ParamSet psLocate;
    psLocate.set(QStringLiteral("imageFrom"), QStringLiteral("别的.image"));
    psLocate.set(QStringLiteral("minScore"), 0.6);
    recipe.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("定位")), psLocate);
    // 20261024 ZJH 判定、发送不在配方里（全部用缺省新建的那种）
    ToolRegistry reg;
    Solution out;
    QString strErr;
    REQUIRE(composeSolution(flow, recipe, reg, &out, &strErr, nullptr));
    CHECK_FALSE(nodeOf(out, QStringLiteral("定位"))->params.contains(QStringLiteral("imageFrom")));   // 20261024 ZJH 流程没写：缺省，不用配方的
    const FlowNode* pJudge = nodeOf(out, QStringLiteral("判定"));
    CHECK(pJudge->extra.value(QStringLiteral("recipeUnset")).toBool());                                 // 20261024 ZJH 没设定照样标
    CHECK(pJudge->params.value(QStringLiteral("useNodes")).toString() == QStringLiteral("定位"));       // 20261024 ZJH 连线照样是流程的（原来清成缺省）
    CHECK(pJudge->params.value(QStringLiteral("rule1Left")).toString() == QStringLiteral("定位.score"));
    CHECK_FALSE(pJudge->params.contains(QStringLiteral("rule1Min")));                                   // 20261024 ZJH 值用缺省（空注册表 = 不写）
    CHECK_FALSE(nodeOf(out, QStringLiteral("发送"))->params.contains(QStringLiteral("template")));       // 20261024 ZJH 模板随配方：没设定就是缺省
}

TEST_CASE("P2-a5 compose: an old recipe keeps its own connections where the flow has none it can trust (reset by the old program, or never written); a trusted flow still wins") {
    // 20261024 ZJH 老程序的现场：上一次存盘时开着的配方没设定「定位」→ 它被重置成缺省、连「尚未设定」标记一起写进了流程文件；
    // 判定在流程里没写 useNodes（更老的流程文件）；规则左字段流程里写的是 定位.score
    Solution flow = flowA();
    FlowNode& locate = flow.stations.first().flow.nodes[1];
    locate.params = abi::ParamSet();
    locate.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));   // 20261024 ZJH 重置出来的缺省
    locate.extra.insert(QStringLiteral("recipeUnset"), true);                         // 20261024 ZJH 老程序带进流程文件的标记
    FlowNode& judge = flow.stations.first().flow.nodes[2];
    judge.params = abi::ParamSet();
    judge.params.set(QStringLiteral("rule1Left"), QStringLiteral("定位.score"));
    RecipeDoc recipe = recipeOf(QStringLiteral("老配方"), 1);   // 20261024 ZJH 老程序存的（连线随配方）
    abi::ParamSet psLocate;
    psLocate.set(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));   // 20261024 ZJH 真正接好的线
    psLocate.set(QStringLiteral("minScore"), 0.7);
    recipe.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("定位")), psLocate);
    abi::ParamSet psJudge;
    psJudge.set(QStringLiteral("useNodes"), QStringLiteral("定位"));       // 20261024 ZJH 流程没写：沿用
    psJudge.set(QStringLiteral("rule1Left"), QStringLiteral("定位.angle"));   // 20261024 ZJH 流程写着别的：以方案为准、报出来
    psJudge.set(QStringLiteral("rule1Min"), 0.9);
    recipe.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("判定")), psJudge);
    ToolRegistry reg;
    Solution out;
    QString strErr;
    QStringList lstWarn, lstConflict;
    REQUIRE(composeSolution(flow, recipe, reg, &out, &strErr, &lstWarn, &lstConflict));
    CHECK(nodeOf(out, QStringLiteral("定位"))->params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("预处理.image"));   // 20261024 ZJH 沿用，不丢
    CHECK_FALSE(nodeOf(out, QStringLiteral("定位"))->extra.contains(QStringLiteral("recipeUnset")));   // 20261024 ZJH 配方设定过它
    CHECK(nodeOf(out, QStringLiteral("判定"))->params.value(QStringLiteral("useNodes")).toString() == QStringLiteral("定位"));
    CHECK(nodeOf(out, QStringLiteral("判定"))->params.value(QStringLiteral("rule1Left")).toString() == QStringLiteral("定位.score"));
    CHECK(anyContains(lstWarn, {QStringLiteral("老配方"), QStringLiteral("S/定位"), QStringLiteral("imageFrom"), QStringLiteral("沿用")}));
    CHECK(anyContains(lstWarn, {QStringLiteral("S/判定"), QStringLiteral("useNodes"), QStringLiteral("沿用")}));
    REQUIRE(lstConflict.size() == 1);   // 20261024 ZJH 只有规则左字段这一处
    CHECK(anyContains(lstConflict, {QStringLiteral("S/判定"), QStringLiteral("rule1Left"), QStringLiteral("定位.angle"), QStringLiteral("定位.score")}));
    CHECK_FALSE(anyContains(lstConflict, {QStringLiteral("useNodes")}));
    // 20261024 ZJH 同样的内容若是新格式（本程序存的）：流程说了算，一处也不沿用
    recipe.nVersion = kRecipeFormatVersion;
    QStringList lstConflictNew;
    REQUIRE(composeSolution(flow, recipe, reg, &out, &strErr, nullptr, &lstConflictNew));
    CHECK(nodeOf(out, QStringLiteral("定位"))->params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("图像源.image"));
    CHECK_FALSE(nodeOf(out, QStringLiteral("判定"))->params.contains(QStringLiteral("useNodes")));
    CHECK(lstConflictNew.size() == 2);   // 20261024 ZJH 定位、判定各一句
    // 20261024 ZJH 评审第二轮重要 2：新配方设定了定位、却没人接过线——流程那份仍是重置出来的，标记留着（存盘时带进流程）；老配方沿用后才撤
    CHECK(nodeOf(out, QStringLiteral("定位"))->extra.value(QLatin1String(kConnResetKey)).toBool());
    CHECK_FALSE(nodeOf(out, QStringLiteral("判定"))->extra.contains(QLatin1String(kConnResetKey)));   // 20261024 ZJH 流程里判定没带标记
    CHECK_FALSE(out.isDirty());   // 20261024 ZJH 没沿用：不置脏
}

TEST_CASE("P2-a5 extract: recipes no longer carry connections; values, templates and rows stay") {
    const RecipeDoc doc = extractRecipe(flowA(), QStringLiteral("线A"), QStringLiteral("小件"));
    const abi::ParamSet psLocate = doc.mapParams.value(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("定位")));
    CHECK_FALSE(psLocate.contains(QStringLiteral("imageFrom")));
    CHECK(psLocate.contains(QStringLiteral("minScore")));
    const abi::ParamSet psJudge = doc.mapParams.value(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("判定")));
    CHECK_FALSE(psJudge.contains(QStringLiteral("useNodes")));
    CHECK_FALSE(psJudge.contains(QStringLiteral("rule1Left")));
    CHECK(psJudge.contains(QStringLiteral("rule1Min")));
    CHECK(doc.mapParams.value(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("发送"))).contains(QStringLiteral("template")));
    CHECK(doc.toJson().value(QStringLiteral("version")).toInt() == kRecipeFormatVersion);   // 20261024 ZJH 写 3：认到 2 的旧程序拒开
    CHECK(kRecipeFormatVersion >= kConnInFlowVersion);
    // 20261024 ZJH 来回一趟：抽出来的配方合回流程，连线是流程的、值不变
    ToolRegistry reg;
    Solution out;
    QString strErr;
    REQUIRE(composeSolution(flowA(), doc, reg, &out, &strErr, nullptr));
    CHECK(nodeOf(out, QStringLiteral("定位"))->params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("图像源.image"));
    CHECK(nodeOf(out, QStringLiteral("定位"))->params.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.5));
}

TEST_CASE("P2-a5 save and load: two recipes share one flow; a connection changed while one is open reaches the other; flow files carry no recipe-unset marks") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strFlowDir = flowDirOf(tmp.path());   // 20261024 ZJH <tmp>/flows
    REQUIRE(QDir().mkpath(strFlowDir));
    ToolRegistry reg;   // 20261024 ZJH 空注册表：没设定的节点缺省为空
    QString strErr;
    // 20261024 ZJH 甲：设定了定位与判定（发送没设定）；乙：只设定了定位
    RecipeDoc docA = recipeOf(QStringLiteral("甲"), kRecipeFormatVersion);
    abi::ParamSet psA;
    psA.set(QStringLiteral("minScore"), 0.7);
    docA.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("定位")), psA);
    abi::ParamSet psJudgeA;
    psJudgeA.set(QStringLiteral("rule1Min"), 0.9);
    docA.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("判定")), psJudgeA);
    RecipeDoc docB = recipeOf(QStringLiteral("乙"), kRecipeFormatVersion);
    abi::ParamSet psB;
    psB.set(QStringLiteral("minScore"), 0.6);
    docB.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("定位")), psB);
    const QString strPathA = tmp.path() + QStringLiteral("/甲.recipe.json");
    const QString strPathB = tmp.path() + QStringLiteral("/乙.recipe.json");
    Solution solA;
    REQUIRE(composeSolution(flowA(), docA, reg, &solA, &strErr, nullptr));
    REQUIRE(nodeOf(solA, QStringLiteral("发送"))->extra.value(QStringLiteral("recipeUnset")).toBool());   // 20261024 ZJH 甲没设定发送
    REQUIRE_MESSAGE(saveSolutionFile(solA, strPathA, strFlowDir, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(docB.save(strPathB, &strErr), strErr.toStdString());
    // 20261024 ZJH 流程文件里没有「尚未设定」标记（它是配方层的；留着会被当成老程序重置的缺省）
    const QJsonObject oFlow = readJson(strFlowDir + QLatin1Char('/') + RecipeDoc::flowFileName(QStringLiteral("线A")));
    REQUIRE_FALSE(oFlow.isEmpty());
    CHECK_FALSE(QString::fromUtf8(QJsonDocument(oFlow).toJson()).contains(QStringLiteral("recipeUnset")));
    CHECK(oFlow.value(QStringLiteral("version")).toInt() == kConnInFlowVersion);   // 20261024 ZJH 评审第二轮重要 4：流程写 3，认到 2 的旧程序拒开
    // 20261024 ZJH 开着甲改一条连线（定位改读预处理）、存盘
    Solution openA;
    REQUIRE_MESSAGE(loadSolutionFile(strPathA, strFlowDir, reg, &openA, &strErr), strErr.toStdString());
    openA.stations.first().flow.node(QStringLiteral("定位"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));
    REQUIRE_MESSAGE(saveSolutionFile(openA, strPathA, strFlowDir, &strErr), strErr.toStdString());
    const QJsonObject oRecipeA = readJson(strPathA);
    CHECK(oRecipeA.value(QStringLiteral("version")).toInt() == kRecipeFormatVersion);
    CHECK_FALSE(QString::fromUtf8(QJsonDocument(oRecipeA).toJson()).contains(QStringLiteral("imageFrom")));   // 20261024 ZJH 配方里不写连线
    // 20261024 ZJH 换到乙：连线是甲那边改过的（同一条流程），值是乙自己的；一句冲突也没有
    Solution openB;
    QStringList lstConflict;
    REQUIRE_MESSAGE(loadSolutionFile(strPathB, strFlowDir, reg, &openB, &strErr, nullptr, nullptr, &lstConflict), strErr.toStdString());
    CHECK(nodeOf(openB, QStringLiteral("定位"))->params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("预处理.image"));
    CHECK(nodeOf(openB, QStringLiteral("定位"))->params.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.6));
    CHECK(nodeOf(openB, QStringLiteral("判定"))->params.value(QStringLiteral("rule1Left")).toString() == QStringLiteral("定位.score"));   // 20261024 ZJH 乙没设定判定：连线照样在
    CHECK(lstConflict.isEmpty());
}

TEST_CASE("P2-a5 flowDocOf: flow name, no recipe-only keys, no recipe-unset marks; the running solution is left alone") {
    Solution sol = flowA();
    sol.strName = QStringLiteral("小件");
    sol.extra.insert(QStringLiteral("flow"), QStringLiteral("线A"));
    sol.extra.insert(QStringLiteral("assetDir"), QStringLiteral("assets/小件"));
    sol.extra.insert(QStringLiteral("recipeNo"), 3);
    sol.stations.first().flow.nodes[2].extra.insert(QStringLiteral("recipeUnset"), true);
    sol.stations.first().flow.nodes[2].extra.insert(QStringLiteral("outputs"), QStringLiteral("x"));   // 20261024 ZJH 别的 extra 照留
    sol.stations.first().flow.nodes[2].extra.insert(QLatin1String(kConnResetKey), true);   // 20261024 ZJH 流程层的连线重置标记照留
    const Solution flow = flowDocOf(sol, QStringLiteral("线A"));
    CHECK(flow.strName == QStringLiteral("线A"));
    CHECK(nodeOf(flow, QStringLiteral("判定"))->extra.value(QLatin1String(kConnResetKey)).toBool());
    CHECK(flow.toJson().value(QStringLiteral("version")).toInt() == kConnInFlowVersion);   // 20261024 ZJH 流程至少写 3
    CHECK(sol.toJson().value(QStringLiteral("version")).toInt() == 1);                     // 20261024 ZJH 方案本身照旧按内容写
    CHECK_FALSE(flow.extra.contains(QStringLiteral("flow")));
    CHECK_FALSE(flow.extra.contains(QStringLiteral("assetDir")));
    CHECK_FALSE(flow.extra.contains(QStringLiteral("recipeNo")));
    CHECK_FALSE(nodeOf(flow, QStringLiteral("判定"))->extra.contains(QStringLiteral("recipeUnset")));
    CHECK(nodeOf(flow, QStringLiteral("判定"))->extra.contains(QStringLiteral("outputs")));
    CHECK(nodeOf(sol, QStringLiteral("判定"))->extra.value(QStringLiteral("recipeUnset")).toBool());   // 20261024 ZJH 方案本身不动
}

TEST_CASE("P2-a5 setParam / setParams: wiring a connection keeps recipe-unset; touching any value clears it") {
    ToolRegistry& reg = connReg();
    const QVector<abi::ParamSpec> vecSpecs = reg.paramSpecs(QStringLiteral("Blob"));
    REQUIRE_FALSE(vecSpecs.isEmpty());
    QString strValueKey;   // 20261024 ZJH 斑点的一个数值键（不是连线）
    QVariant varValue;     // 20261024 ZJH 它的缺省
    for (const abi::ParamSpec& s : vecSpecs) {
        if ((s.type == abi::ParamType::Double || s.type == abi::ParamType::Int) && !connectionKeysFor(QStringLiteral("Blob")).contains(s.strKey)) {
            strValueKey = s.strKey;
            varValue = s.varDefault;
            break;
        }
    }
    REQUIRE_FALSE(strValueKey.isEmpty());
    Solution sol = Solution::makeEmpty(QStringLiteral("线A"));
    StationDef st;
    st.strName = QStringLiteral("S");
    st.flow.nodes << node(QStringLiteral("图像源"), QStringLiteral("ImageSource"), {});
    st.flow.nodes << node(QStringLiteral("预处理"), QStringLiteral("ImageSource"), {});
    FlowNode blob = node(QStringLiteral("斑点"), QStringLiteral("Blob"), {{QStringLiteral("imageFrom"), QStringLiteral("图像源.image")}});
    blob.extra.insert(QStringLiteral("recipeUnset"), true);   // 20261024 ZJH 换型合成时打的
    st.flow.nodes << blob;
    sol.stations << st;
    const auto fnUnset = [&sol] { return sol.stations.first().flow.node(QStringLiteral("斑点"))->extra.value(QStringLiteral("recipeUnset")).toBool(); };
    // 20261024 ZJH 评审第二轮重要 2：流程层的「连线是重置出来的缺省」——接线撤、改值不撤
    const auto fnReset = [&sol] { return sol.stations.first().flow.node(QStringLiteral("斑点"))->extra.value(QLatin1String(kConnResetKey)).toBool(); };
    const auto fnMarkReset = [&sol] { sol.stations.first().flow.node(QStringLiteral("斑点"))->extra.insert(QLatin1String(kConnResetKey), true); };
    fnMarkReset();
    QString strErr;
    REQUIRE_MESSAGE(sol.setParam(QStringLiteral("S"), QStringLiteral("斑点"), QStringLiteral("imageFrom"), QStringLiteral("预处理.image"), reg, &strErr), strErr.toStdString());
    CHECK(fnUnset());   // 20261024 ZJH 只接了线：标记还在
    CHECK_FALSE(fnReset());   // 20261024 ZJH 接了线：流程这份有人定过
    fnMarkReset();
    QVariantMap mapConn;
    mapConn.insert(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    REQUIRE_MESSAGE(sol.setParams(QStringLiteral("S"), QStringLiteral("斑点"), mapConn, reg, &strErr), strErr.toStdString());
    CHECK(fnUnset());   // 20261024 ZJH 整批只有连线：标记还在
    CHECK_FALSE(fnReset());
    fnMarkReset();
    QVariantMap mapValue;   // 20261024 ZJH 整批只有值：重置标记还在
    mapValue.insert(strValueKey, varValue);
    REQUIRE_MESSAGE(sol.setParams(QStringLiteral("S"), QStringLiteral("斑点"), mapValue, reg, &strErr), strErr.toStdString());
    CHECK(fnReset());
    CHECK_FALSE(fnUnset());   // 20261024 ZJH 改到值：撤
    sol.stations.first().flow.node(QStringLiteral("斑点"))->extra.insert(QStringLiteral("recipeUnset"), true);
    QVariantMap mapMixed = mapConn;
    mapMixed.insert(strValueKey, varValue);
    REQUIRE_MESSAGE(sol.setParams(QStringLiteral("S"), QStringLiteral("斑点"), mapMixed, reg, &strErr), strErr.toStdString());
    CHECK_FALSE(fnUnset());   // 20261024 ZJH 改到值：撤
    CHECK_FALSE(fnReset());   // 20261024 ZJH 也接了线：撤
    sol.stations.first().flow.node(QStringLiteral("斑点"))->extra.insert(QStringLiteral("recipeUnset"), true);
    fnMarkReset();
    REQUIRE_MESSAGE(sol.setParam(QStringLiteral("S"), QStringLiteral("斑点"), strValueKey, varValue, reg, &strErr), strErr.toStdString());
    CHECK_FALSE(fnUnset());   // 20261024 ZJH setParam 改值：撤
    CHECK(fnReset());         // 20261024 ZJH 改值不碰重置标记
}

namespace {
// 20261024 ZJH 老程序留下的现场：流程文件里「定位」被重置成缺省（读 图像源.image），连「尚未设定」一起写了进去；版本 1
void writeOldProgramFlow(const QString& strFlowDir) {
    Solution flow = flowA();
    FlowNode& locate = flow.stations.first().flow.nodes[1];
    locate.params = abi::ParamSet();
    locate.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    locate.extra.insert(QStringLiteral("recipeUnset"), true);
    QDir().mkpath(strFlowDir);
    QString strErr;
    REQUIRE_MESSAGE(flow.save(strFlowDir + QLatin1Char('/') + RecipeDoc::flowFileName(QStringLiteral("线A")), &strErr), strErr.toStdString());
}
// 20261024 ZJH 老程序存的配方（没有 version 键）：定位真正接的是 预处理.image
QString writeOldProgramRecipe(const QString& strDir, const QString& strName) {
    const QString strPath = strDir + QLatin1Char('/') + strName + QStringLiteral(".recipe.json");
    QJsonObject oLocate;
    oLocate.insert(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));
    oLocate.insert(QStringLiteral("minScore"), 0.7);
    QJsonObject oParams;
    oParams.insert(QStringLiteral("S/定位"), oLocate);
    QJsonObject o;
    o.insert(QStringLiteral("name"), strName);
    o.insert(QStringLiteral("flow"), QStringLiteral("线A"));
    o.insert(QStringLiteral("params"), oParams);
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(QJsonDocument(o).toJson());
    return strPath;
}
}   // namespace

TEST_CASE("P2-a5 old files on disk: an old recipe's connection is adopted and the result is dirty, so 'new recipe from current' carries it into the flow") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strFlowDir = flowDirOf(tmp.path());
    writeOldProgramFlow(strFlowDir);
    const QString strOld = writeOldProgramRecipe(tmp.path(), QStringLiteral("老配方"));
    ToolRegistry reg;
    QString strErr;
    Solution sol;
    QStringList lstConflict;
    REQUIRE_MESSAGE(loadSolutionFile(strOld, strFlowDir, reg, &sol, &strErr, nullptr, nullptr, &lstConflict), strErr.toStdString());
    CHECK(nodeOf(sol, QStringLiteral("定位"))->params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("预处理.image"));   // 20261024 ZJH 版本号从盘上读：老配方，沿用
    CHECK(lstConflict.isEmpty());
    CHECK(sol.isDirty());   // 20261024 ZJH 评审第二轮严重 1：沿用的只在内存，要置脏
    CHECK_FALSE(nodeOf(sol, QStringLiteral("定位"))->extra.contains(QLatin1String(kConnResetKey)));   // 20261024 ZJH 老配方设定过它：此后靠得住
    // 20261024 ZJH 马上「照抄当前」新建配方：流程跟着写，新配方（不带连线）装回来连线还在
    RecipeManager mgr(sol, strOld);
    mgr.rescan(tmp.path());
    QString strNew;
    REQUIRE_MESSAGE(mgr.saveAsRecipe(QStringLiteral("新配方"), &strErr, RecipeManager::RecipeStart::CopyCurrent, &strNew), strErr.toStdString());
    Solution back;
    REQUIRE_MESSAGE(loadSolutionFile(strNew, strFlowDir, reg, &back, &strErr), strErr.toStdString());
    CHECK(nodeOf(back, QStringLiteral("定位"))->params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("预处理.image"));
    CHECK_FALSE(back.isDirty());   // 20261024 ZJH 新格式配方：不沿用、不置脏
    // 20261024 ZJH 评审第二轮重要 3：老配方被「读-改-存」（删工位清键、推参数）写回时保留版本，连线还当老数据认
    RecipeDoc doc;
    REQUIRE(doc.load(strOld, &strErr));
    REQUIRE(doc.save(strOld, &strErr));
    const QJsonObject oBack = readJson(strOld);
    CHECK(oBack.value(QStringLiteral("version")).toInt() == 1);
    CHECK(QString::fromUtf8(QJsonDocument(oBack).toJson()).contains(QStringLiteral("预处理.image")));
}

TEST_CASE("P2-a5 old files on disk: saving while a recipe that never set the node is open keeps the flow's connection marked as reset, so an old recipe can still adopt; wiring it makes the flow win") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strFlowDir = flowDirOf(tmp.path());
    writeOldProgramFlow(strFlowDir);
    const QString strOld = writeOldProgramRecipe(tmp.path(), QStringLiteral("老配方"));
    RecipeDoc docC = recipeOf(QStringLiteral("丙"), kRecipeFormatVersion);   // 20261024 ZJH 新程序的配方、没设定定位
    abi::ParamSet psJudge;
    psJudge.set(QStringLiteral("rule1Min"), 0.9);
    docC.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("判定")), psJudge);
    const QString strC = tmp.path() + QStringLiteral("/丙.recipe.json");
    QString strErr;
    REQUIRE(docC.save(strC, &strErr));
    ToolRegistry reg;
    Solution solC;
    REQUIRE_MESSAGE(loadSolutionFile(strC, strFlowDir, reg, &solC, &strErr), strErr.toStdString());
    REQUIRE(nodeOf(solC, QStringLiteral("定位"))->extra.value(QLatin1String(kConnResetKey)).toBool());
    CHECK_FALSE(solC.isDirty());
    solC.stations.first().flow.node(QStringLiteral("判定"))->params.set(QStringLiteral("rule1Min"), 0.95);   // 20261024 ZJH 改个值、存盘
    REQUIRE_MESSAGE(saveSolutionFile(solC, strC, strFlowDir, &strErr), strErr.toStdString());
    const QJsonObject oFlow = readJson(strFlowDir + QLatin1Char('/') + RecipeDoc::flowFileName(QStringLiteral("线A")));
    CHECK_FALSE(QString::fromUtf8(QJsonDocument(oFlow).toJson()).contains(QStringLiteral("recipeUnset")));
    CHECK(QString::fromUtf8(QJsonDocument(oFlow).toJson()).contains(QLatin1String(kConnResetKey)));   // 20261024 ZJH 重置标记换成流程层的、留着
    Solution solOld;
    QStringList lstConflict;
    REQUIRE_MESSAGE(loadSolutionFile(strOld, strFlowDir, reg, &solOld, &strErr, nullptr, nullptr, &lstConflict), strErr.toStdString());
    CHECK(nodeOf(solOld, QStringLiteral("定位"))->params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("预处理.image"));   // 20261024 ZJH 还能沿用
    CHECK(lstConflict.isEmpty());
    CHECK_FALSE(nodeOf(solOld, QStringLiteral("定位"))->extra.contains(QLatin1String(kConnResetKey)));   // 20261024 ZJH 老配方设定过：此后靠得住
    CHECK(solOld.isDirty());
    // 20261024 ZJH 在丙上把定位接到图像源（有人定过）、存盘：此后流程说了算，老配方那份报冲突
    REQUIRE_MESSAGE(loadSolutionFile(strC, strFlowDir, reg, &solC, &strErr), strErr.toStdString());
    FlowNode* pLocate = solC.stations.first().flow.node(QStringLiteral("定位"));
    pLocate->params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    pLocate->extra.remove(QLatin1String(kConnResetKey));   // 20261024 ZJH 接线（setParam 撤标记另有用例）
    solC.markDirty();
    REQUIRE_MESSAGE(saveSolutionFile(solC, strC, strFlowDir, &strErr), strErr.toStdString());
    QStringList lstConflict2;
    REQUIRE_MESSAGE(loadSolutionFile(strOld, strFlowDir, reg, &solOld, &strErr, nullptr, nullptr, &lstConflict2), strErr.toStdString());
    CHECK(nodeOf(solOld, QStringLiteral("定位"))->params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("图像源.image"));
    CHECK(anyContains(lstConflict2, {QStringLiteral("S/定位"), QStringLiteral("预处理.image")}));
}

TEST_CASE("P2-a5 planPush: a connection is not pushed into other recipes; a value next to it still is") {
    RecipeDoc target = recipeOf(QStringLiteral("乙"), kRecipeFormatVersion);
    abi::ParamSet ps;
    ps.set(QStringLiteral("minScore"), 0.5);
    target.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("斑点")), ps);
    ToolRegistry& reg = connReg();
    QString strValueKey;   // 20261024 ZJH 斑点的一个数值键
    QVariant varOther;     // 20261024 ZJH 与缺省不同的值
    for (const abi::ParamSpec& s : reg.paramSpecs(QStringLiteral("Blob"))) {
        // 20261024 ZJH 缺省 +1 还在范围里的（不被钳回原值）
        if (s.type == abi::ParamType::Int && !connectionKeysFor(QStringLiteral("Blob")).contains(s.strKey)
            && (!s.varMax.isValid() || s.varDefault.toInt() < s.varMax.toInt())) {
            strValueKey = s.strKey;
            varOther = s.varDefault.toInt() + 1;
            break;
        }
    }
    REQUIRE_FALSE(strValueKey.isEmpty());
    ui::PushItem conn{QStringLiteral("S"), QStringLiteral("斑点"), QStringLiteral("Blob"), QStringLiteral("imageFrom"), QStringLiteral("输入图"), QStringLiteral("预处理.image")};
    ui::PushItem value{QStringLiteral("S"), QStringLiteral("斑点"), QStringLiteral("Blob"), strValueKey, strValueKey, varOther};
    const ui::PushPlan plan = ui::planPush(target, QStringLiteral("乙"), QStringLiteral("C:/x/乙.recipe.json"), {conn, value}, reg);
    REQUIRE(plan.vecChanges.size() == 1);
    CHECK(plan.vecChanges.first().strKey == strValueKey);
    CHECK(anyContains(plan.lstSkipped, {QStringLiteral("S/斑点"), QStringLiteral("连线")}));
    CHECK_FALSE(target.mapParams.value(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("斑点"))).contains(QStringLiteral("imageFrom")));
}

TEST_CASE("P2-a5 loadSolutionFile: conflicts come out through their own out-param, from the main file and from the backup") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strFlowDir = flowDirOf(tmp.path());
    ToolRegistry reg;
    QString strErr;
    Solution seed;   // 20261024 ZJH 先存一份把流程文件落下
    REQUIRE(composeSolution(flowA(), recipeOf(QStringLiteral("甲"), kRecipeFormatVersion), reg, &seed, &strErr, nullptr));
    REQUIRE_MESSAGE(saveSolutionFile(seed, tmp.path() + QStringLiteral("/甲.recipe.json"), strFlowDir, &strErr), strErr.toStdString());
    RecipeDoc stray = recipeOf(QStringLiteral("丙"), kRecipeFormatVersion);   // 20261024 ZJH 配方里写着与方案不同的连线（手改）
    abi::ParamSet ps;
    ps.set(QStringLiteral("imageFrom"), QStringLiteral("别的.image"));
    ps.set(QStringLiteral("minScore"), 0.6);
    stray.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("定位")), ps);
    const QString strPath = tmp.path() + QStringLiteral("/丙.recipe.json");
    REQUIRE_MESSAGE(stray.save(strPath, &strErr), strErr.toStdString());
    Solution out;
    QStringList lstWarn, lstConflict;
    REQUIRE_MESSAGE(loadSolutionFile(strPath, strFlowDir, reg, &out, &strErr, &lstWarn, nullptr, &lstConflict), strErr.toStdString());
    CHECK(lstConflict.size() == 1);
    CHECK(anyContains(lstConflict, {QStringLiteral("丙"), QStringLiteral("S/定位"), QStringLiteral("imageFrom")}));
    CHECK_FALSE(anyContains(lstWarn, {QStringLiteral("imageFrom")}));   // 20261024 ZJH 不重复进告警
    // 20261024 ZJH 主文件坏了、退备份：备份里那份的冲突照样交出来
    QFile::remove(foundation::backupPathOf(strPath));
    REQUIRE(QFile::copy(strPath, foundation::backupPathOf(strPath)));
    {
        QFile f(strPath);
        REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("{ not json");
    }
    QStringList lstRecovered, lstConflictBak;
    REQUIRE_MESSAGE(loadSolutionFile(strPath, strFlowDir, reg, &out, &strErr, nullptr, &lstRecovered, &lstConflictBak), strErr.toStdString());
    CHECK_FALSE(lstRecovered.isEmpty());
    CHECK(lstConflictBak.size() == 1);
}

TEST_CASE("P2-a5 saveAsRecipe: the flow file it writes carries no recipe-unset marks") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    ToolRegistry reg;
    QString strErr;
    Solution sol;   // 20261024 ZJH 甲没设定判定、发送：合成时标了「尚未设定」
    RecipeDoc doc = recipeOf(QStringLiteral("甲"), kRecipeFormatVersion);
    abi::ParamSet ps;
    ps.set(QStringLiteral("minScore"), 0.7);
    doc.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("定位")), ps);
    REQUIRE(composeSolution(flowA(), doc, reg, &sol, &strErr, nullptr));
    REQUIRE_FALSE(recipeUnsetNodes(sol).isEmpty());
    sol.markDirty();   // 20261024 ZJH 有未存改动：另存为要把流程写回
    RecipeManager mgr(sol, tmp.path() + QStringLiteral("/甲.recipe.json"));
    mgr.rescan(tmp.path());
    REQUIRE_MESSAGE(mgr.saveAsRecipe(QStringLiteral("乙"), &strErr), strErr.toStdString());
    const QJsonObject oFlow = readJson(flowDirOf(tmp.path()) + QLatin1Char('/') + RecipeDoc::flowFileName(QStringLiteral("线A")));
    REQUIRE_FALSE(oFlow.isEmpty());
    CHECK_FALSE(QString::fromUtf8(QJsonDocument(oFlow).toJson()).contains(QStringLiteral("recipeUnset")));
}

TEST_CASE("P2-a5 recipe diff: a differing connection row is not offered for pushing; a differing value row still is") {
    ToolRegistry& reg = connReg();
    const auto fnSol = [](const QString& strImage, double dGray) {
        Solution sol;
        StationDef st;
        st.strName = QStringLiteral("S");
        st.flow.nodes << node(QStringLiteral("图像源"), QStringLiteral("ImageSource"), {});
        st.flow.nodes << node(QStringLiteral("斑点"), QStringLiteral("Blob"), {{QStringLiteral("imageFrom"), strImage}, {QStringLiteral("grayMin"), dGray}});
        sol.stations << st;
        return sol;
    };
    const ui::RecipeDiffResult r = ui::diffSolutions(fnSol(QStringLiteral("图像源.image"), 100.0), fnSol(QStringLiteral("预处理.image"), 120.0), reg,
                                                     [](const QString&) { return QString(); });
    bool bConnRow = false;    // 20261024 ZJH 连线那一行在
    bool bValueRow = false;   // 20261024 ZJH 数值那一行在
    for (const ui::RecipeDiffRow& row : r.rows) {
        if (row.kind != ui::RecipeDiffKind::Changed) continue;
        if (row.strKey == QLatin1String("imageFrom")) { bConnRow = true; CHECK_FALSE(row.bPushable); }
        if (row.strKey == QLatin1String("grayMin")) { bValueRow = true; CHECK(row.bPushable); }
    }
    CHECK(bConnRow);
    CHECK(bValueRow);
}

// 20261029 ZJH 全仓审核 A2 第 2 条（严重）：换型（界面下拉 / PLC 准备配方都走 switchToPath）在换内容之后 clearDirty()，
// 抹掉了装载器置的「要存盘」——老配方沿用的连线不会随「照抄当前新建配方」写进流程（新配方判定规则左字段空、判得偏松、没有告警），
// 从 .bak 载入的主文件也不会被修好。正常配方换型后照旧不脏（不能把不该脏的弄脏：换型确认窗会谎称「有未存的改动」）
TEST_CASE("Audit A2-2 switching recipes keeps the loader's dirty flag: an old recipe that adopted a connection and a recipe read from its backup stay dirty after the switch, so 'new recipe from current' carries the connection; a normal recipe is clean") {
    QTemporaryDir tmp;            // 20261029 ZJH 配方目录（临时）
    REQUIRE(tmp.isValid());
    const QString strFlowDir = flowDirOf(tmp.path());   // 20261029 ZJH 流程目录
    writeOldProgramFlow(strFlowDir);                    // 20261029 ZJH 老程序留下的流程：定位被重置成缺省
    const QString strOld = writeOldProgramRecipe(tmp.path(), QStringLiteral("老配方"));   // 20261029 ZJH 老程序存的配方：定位接的是 预处理.image
    QString strErr;   // 20261029 ZJH 失败原因
    // 20261029 ZJH 两份新格式的正常配方（设定了判定、没设定定位）：甲开机用，乙换型用
    abi::ParamSet psJudge;                     // 20261029 ZJH 判定节点的一个值
    psJudge.set(QStringLiteral("rule1Min"), 0.9);
    RecipeDoc docA = recipeOf(QStringLiteral("甲"), kRecipeFormatVersion);   // 20261029 ZJH 甲
    docA.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("判定")), psJudge);
    const QString strA = tmp.path() + QStringLiteral("/甲.recipe.json");
    REQUIRE_MESSAGE(docA.save(strA, &strErr), strErr.toStdString());
    RecipeDoc docB = recipeOf(QStringLiteral("乙"), kRecipeFormatVersion);   // 20261029 ZJH 乙
    docB.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("S"), QStringLiteral("判定")), psJudge);
    const QString strB = tmp.path() + QStringLiteral("/乙.recipe.json");
    REQUIRE_MESSAGE(docB.save(strB, &strErr), strErr.toStdString());
    ToolRegistry reg;   // 20261029 ZJH 空注册表（没写的节点缺省为空，同上面几条）
    // 20261029 ZJH 装载器与组合根同口径：认配方、允许退备份
    const auto fnLoad = [&reg, strFlowDir](const QString& strPath, Solution* pOut, QString* pErr) {
        QStringList lstRecovered;   // 20261029 ZJH 退了备份的说明（组合根报警用；这里不看）
        return loadSolutionFile(strPath, strFlowDir, reg, pOut, pErr, nullptr, &lstRecovered);   // 20261029 ZJH 读并合成
    };
    Solution live;   // 20261029 ZJH 运行中的那一份（开机装甲）
    REQUIRE_MESSAGE(fnLoad(strA, &live, &strErr), strErr.toStdString());
    REQUIRE_FALSE(live.isDirty());   // 20261029 ZJH 正常配方：不脏
    RecipeManager mgr(live, strA);   // 20261029 ZJH 被测
    mgr.setLoader(fnLoad);           // 20261029 ZJH 装载器
    mgr.setAssembler([](QString*) { return true; }, [](QString*) { return true; }, [](QString*) { return true; });   // 20261029 ZJH 不真装配
    mgr.rescan(tmp.path());          // 20261029 ZJH 认识方案目录（另存为要它）
    // 20261029 ZJH 正常配方换型：换完不脏
    REQUIRE_MESSAGE(mgr.openPath(strB, &strErr), strErr.toStdString());
    CHECK_FALSE(live.isDirty());
    // 20261029 ZJH 换到老配方：沿用了它的连线（只在内存里），换完必须还是脏的
    REQUIRE_MESSAGE(mgr.openPath(strOld, &strErr), strErr.toStdString());
    CHECK(nodeOf(live, QStringLiteral("定位"))->params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("预处理.image"));   // 20261029 ZJH 沿用了
    CHECK(live.isDirty());   // 20261029 ZJH 修复前：换型把它清成了「不脏」
    // 20261029 ZJH 后果：马上「照抄当前」新建配方——流程要跟着写，新配方装回来连线还在
    QString strNew;   // 20261029 ZJH 新配方的路径
    REQUIRE_MESSAGE(mgr.saveAsRecipe(QStringLiteral("新配方"), &strErr, RecipeManager::RecipeStart::CopyCurrent, &strNew), strErr.toStdString());
    Solution back;   // 20261029 ZJH 新配方装回来
    REQUIRE_MESSAGE(fnLoad(strNew, &back, &strErr), strErr.toStdString());
    CHECK(nodeOf(back, QStringLiteral("定位"))->params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("预处理.image"));   // 20261029 ZJH 修复前：图像源.image（流程里重置出来的缺省）
    // 20261029 ZJH 乙的主文件坏了、有备份：换过去从备份载入，换完必须还是脏的（下次存盘把主文件修好）
    QFile::remove(foundation::backupPathOf(strB));                  // 20261029 ZJH 先清掉可能有的旧备份
    REQUIRE(QFile::copy(strB, foundation::backupPathOf(strB)));     // 20261029 ZJH 备份 = 现在这份好的
    {
        QFile f(strB);   // 20261029 ZJH 把主文件写坏
        REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("{ not json");
    }
    REQUIRE_MESSAGE(mgr.openPath(strB, &strErr, RecipeManager::UnsavedPolicy::AlreadyForked), strErr.toStdString());   // 20261029 ZJH 不存当前这份（只看换过去之后的脏标记）
    CHECK(live.isDirty());   // 20261029 ZJH 修复前：换型把「从备份载入、要修主文件」的脏标记抹掉了
}
