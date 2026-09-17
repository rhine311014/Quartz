// 20260904 ZJH 属性表模型：参数规格 → 行（层/分组/编辑器类型/当前值），依赖键控制可见性，提交走 Solution::setParam 并回显修正
#include <doctest/doctest.h>
#include "PropertyModel.h"
#include "PluginHost.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QVariantMap>
using namespace quartz::ui;
using namespace quartz::vision;
using namespace quartz::abi;
namespace {
ToolRegistry& toolRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { PluginHost host; host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry); s_bLoaded = true; }
    return s_registry;
}
// 20260904 ZJH 一个带形状匹配节点的方案：它的参数覆盖了 Roi/Button/Enum/Double/Int/Text 六种类型与三个层
Solution shapeSolution() {
    Solution s = Solution::makeDefault();
    StationDef* pDef = s.station(QStringLiteral("工位1"));
    REQUIRE(pDef);
    FlowNode node;
    node.strName = QStringLiteral("形状匹配");
    node.strType = QStringLiteral("ShapeMatch");
    pDef->flow.nodes.push_back(node);
    return s;
}
}
TEST_CASE("PropertyModel: 行按层与分组产出，类型与范围齐全，Roi 带形状") {
    Solution s = shapeSolution();
    PropertyModel model;
    model.setNode(s, toolRegistry(), QStringLiteral("工位1"), QStringLiteral("形状匹配"));
    const QVector<PropertyRow> rows = model.rows();
    // 20260912 ZJH A3-T1：形状匹配新增 searchMode / searchRoi 两个现场层参数（可选搜索区域，缺省 full 不改行为），
    // 现场层 18 → 20，总数 39 → 41
    // 20260917 ZJH 纹理模板：形状匹配专家层新增 textureMode / templateSmooth / minSize 三个建模参数，专家 19 → 22，总数 41 → 44
    // 20260917 ZJH 用户 09-17「像基恩士一样干净」：掩模 / 负区域 / 最大重叠 / 排序 / 缩放（1+6）共 11 行挪专家档，现场 20 → 9、专家 22 → 33，总数不变
    REQUIRE(rows.size() == 44);   // 20260907 ZJH SM Task 2 参数集：形状匹配现场 9 + 专家 33 + 判定 2
    int nField = 0, nExpert = 0, nJudge = 0;
    bool bFoundRoi = false, bFoundButton = false, bFoundEnum = false;
    for (const PropertyRow& r : rows) {
        CHECK_FALSE(r.strGroup.isEmpty());
        CHECK_FALSE(r.strLabel.isEmpty());
        if (r.tier == ParamTier::Field) ++nField; else if (r.tier == ParamTier::Expert) ++nExpert; else if (r.tier == ParamTier::Judge) ++nJudge;
        if (r.strKey == QStringLiteral("modelRoi")) { bFoundRoi = true; CHECK(r.type == ParamType::Roi); CHECK(r.strRoiShape == QStringLiteral("rect1")); CHECK(r.varValue.toMap().contains(QStringLiteral("r1"))); }
        if (r.strKey == QStringLiteral("train")) { bFoundButton = true; CHECK(r.type == ParamType::Button); }
        if (r.strKey == QStringLiteral("subpixel")) { bFoundEnum = true; CHECK(r.lstEnumText.size() == r.lstEnumValue.size()); CHECK(r.lstEnumText.size() >= 3); }
        if (r.strKey == QStringLiteral("minScore")) { CHECK(r.type == ParamType::Double); CHECK(r.varMin.toDouble() == doctest::Approx(0.1)); CHECK(r.varMax.toDouble() == doctest::Approx(1.0)); }
    }
    // 20260912 ZJH A3-T1：查找组新增 searchMode / searchRoi，现场层 18 → 20（缺省 full，不改既有行为）
    CHECK(nField == 9);    // 20260917 ZJH 现场档九项：模型区域 / 训练 / 检视 / 最低分数 / 起始角 / 角度范围 / 查找个数 / 搜索范围 / 搜索区域
    CHECK(nExpert == 33);  // 20260917 ZJH 22 + 从现场档挪来的 11
    CHECK(nJudge == 2);    // 20260907 ZJH SM Task 2 参数集：形状匹配判定层计数
    CHECK(bFoundRoi);
    CHECK(bFoundButton);
    CHECK(bFoundEnum);
    // 20260904 ZJH 未知节点/未知工位：空表，不崩
    PropertyModel empty;
    empty.setNode(s, toolRegistry(), QStringLiteral("没有这个工位"), QStringLiteral("x"));
    CHECK(empty.rows().isEmpty());
    empty.setNode(s, toolRegistry(), QStringLiteral("工位1"), QStringLiteral("没有这个节点"));
    CHECK(empty.rows().isEmpty());
}
TEST_CASE("PropertyModel: 提交走 Solution::setParam，钳制回显、拒绝不改值、置脏") {
    Solution s = shapeSolution();
    PropertyModel model;
    model.setNode(s, toolRegistry(), QStringLiteral("工位1"), QStringLiteral("形状匹配"));
    CHECK_FALSE(s.isDirty());
    QString strErr;
    QStringList lstFixes;
    // 20260904 ZJH 越上界：validate 钳到 1.0 并回显，模型里的值跟着变成钳后的
    REQUIRE(model.commit(s, toolRegistry(), QStringLiteral("minScore"), 5.0, &strErr, &lstFixes));
    CHECK_FALSE(lstFixes.isEmpty());
    CHECK(model.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(1.0));
    CHECK(s.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(1.0));
    CHECK(s.isDirty());
    // 20260904 ZJH 未知键：拒绝且不动方案
    s.clearDirty();
    CHECK_FALSE(model.commit(s, toolRegistry(), QStringLiteral("nope"), 1.0, &strErr, &lstFixes));
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(s.isDirty());
    // 20260904 ZJH Roi 提交：整个 QVariantMap 原样进方案
    const QVariantMap roi{{"r1", 1.0}, {"c1", 2.0}, {"r2", 3.0}, {"c2", 4.0}};
    REQUIRE(model.commit(s, toolRegistry(), QStringLiteral("modelRoi"), roi, &strErr, &lstFixes));
    CHECK(model.value(QStringLiteral("modelRoi")).toMap().value(QStringLiteral("c2")).toDouble() == doctest::Approx(4.0));
    // 20260904 ZJH 依赖键可见性：没有 strDependKey 的行永远可见；有的按当前值判断
    for (const PropertyRow& r : model.rows()) if (r.strKey == QStringLiteral("minScore")) CHECK(model.isVisible(r));
    PropertyRow fake;
    fake.strKey = QStringLiteral("fake");
    fake.strDependKey = QStringLiteral("subpixel");
    fake.lstShowWhen = {QStringLiteral("least_squares_high")};   // 20260907 ZJH SM Task 2 参数集：subpixel 缺省改为 least_squares_high
    CHECK(model.isVisible(fake));                                  // 当前值就是 least_squares_high
    fake.lstShowWhen = {QStringLiteral("none")};
    CHECK_FALSE(model.isVisible(fake));
    fake.strDependKey = QStringLiteral("不存在的键");
    CHECK(model.isVisible(fake));                                  // 20260904 ZJH 依赖键不存在时显示，别把参数藏没了
}
// 20260904 ZJH 终审 I5：属性抽屉在提交前用 sameAsRowValue 判「这次编辑器交上来的值到底变没变」。
// 变了才提交，没变就不走内核——否则 Tab 穿过抽屉（编辑器失焦无条件 emit editingFinished）就会置脏，
// 关窗自动存于是每次都重写方案文件。这条规则是纯逻辑，在这里钉住；抽屉那一侧的接线只能靠代码复核
TEST_CASE("PropertyModel: 无变化不提交——按 ParamType 归一化比较编辑器值与当前值") {
    PropertyRow row;
    // 20260904 ZJH Double：spin box 产出 double，方案里存的可能是任何数值底层类型，归一化后比数值
    row.type = ParamType::Double;
    row.varValue = 0.5;
    CHECK(sameAsRowValue(row, 0.5));
    CHECK(sameAsRowValue(row, QVariant(QStringLiteral("0.5"))));   // 同一个数的另一种底层类型，仍算没变
    CHECK_FALSE(sameAsRowValue(row, 0.6));
    // 20260904 ZJH Int：spin box 产出 int，而方案 JSON 里读出来常是 qint64/double——直接拿 QVariant 比会
    // 判不等，等于这个守卫没加，所以必须先归一化成整数再比
    row.type = ParamType::Int;
    row.varValue = QVariant(static_cast<qint64>(7));
    CHECK(sameAsRowValue(row, 7));
    CHECK(sameAsRowValue(row, QVariant(7.0)));
    CHECK_FALSE(sameAsRowValue(row, 8));
    // 20260904 ZJH Text / Bool：按各自的产出类型比
    row.type = ParamType::Text;
    row.varValue = QStringLiteral("a.png");
    CHECK(sameAsRowValue(row, QStringLiteral("a.png")));
    CHECK_FALSE(sameAsRowValue(row, QStringLiteral("b.png")));
    row.type = ParamType::Bool;
    row.varValue = true;
    CHECK(sameAsRowValue(row, true));
    CHECK_FALSE(sameAsRowValue(row, false));
    // 20260904 ZJH Roi：整张表逐键比，任一字段变了就是变了（ROI 编辑的提交也走同一条通路）
    row.type = ParamType::Roi;
    row.varValue = QVariantMap{{"r1", 1.0}, {"c1", 2.0}, {"r2", 3.0}, {"c2", 4.0}};
    CHECK(sameAsRowValue(row, QVariantMap{{"r1", 1.0}, {"c1", 2.0}, {"r2", 3.0}, {"c2", 4.0}}));
    CHECK_FALSE(sameAsRowValue(row, QVariantMap{{"r1", 1.0}, {"c1", 2.0}, {"r2", 3.0}, {"c2", 9.0}}));
    CHECK_FALSE(sameAsRowValue(row, QVariantMap()));   // 空表≠原值：I4 之外的第二道防线，空 ROI 不会被当成"没变"而静默吞掉
    // 20260904 ZJH 行还没有值（模型里查不到这个键）：不能当成"没变"，否则真编辑会被吞掉
    PropertyRow blank;
    blank.type = ParamType::Double;
    CHECK_FALSE(sameAsRowValue(blank, 1.0));
    // 20260904 ZJH Button 不提交值，恒判"不相等"（走不到，兜底不吞事件）
    row.type = ParamType::Button;
    row.varValue = QStringLiteral("train");
    CHECK_FALSE(sameAsRowValue(row, QStringLiteral("train")));
}
