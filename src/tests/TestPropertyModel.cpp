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
    REQUIRE(rows.size() == 15);   // 形状匹配：现场 6 + 专家 8 + 判定 1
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
    CHECK(nField == 6);
    CHECK(nExpert == 8);
    CHECK(nJudge == 1);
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
    fake.lstShowWhen = {QStringLiteral("least_squares")};
    CHECK(model.isVisible(fake));                                  // 当前值就是 least_squares
    fake.lstShowWhen = {QStringLiteral("none")};
    CHECK_FALSE(model.isVisible(fake));
    fake.strDependKey = QStringLiteral("不存在的键");
    CHECK(model.isVisible(fake));                                  // 20260904 ZJH 依赖键不存在时显示，别把参数藏没了
}
