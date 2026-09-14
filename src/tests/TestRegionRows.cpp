// 20260914 ZJH M1-T6：「区域」页的纯逻辑——形状枚举怎么认、哪些 Roi 行该列。
// 这一组用例照的设计选择：形状枚举**不按键名猜**，而是"被某个 Roi 行的 strDependKey 指到的 Enum 行"；
// segMode 那种与形状无关的枚举一定不能被当成形状下拉，否则用户在「区域」页改的是分割方式
#include <doctest/doctest.h>
#include "RegionRows.h"
#include <QVariantMap>
using namespace quartz::ui;
using namespace quartz::abi;

namespace {
PropertyRow enumRow(const QString& strKey, const QStringList& lstText, const QVariantList& lstValue, const QVariant& varValue) {
    PropertyRow r;
    r.strKey = strKey; r.strLabel = strKey; r.type = ParamType::Enum;
    r.lstEnumText = lstText; r.lstEnumValue = lstValue; r.varValue = varValue;
    return r;
}
PropertyRow roiRow(const QString& strKey, const QString& strShape, const QString& strDepend, const QVariantList& lstShowWhen, const QVariantMap& roi) {
    PropertyRow r;
    r.strKey = strKey; r.strLabel = QStringLiteral("区域 ") + strKey; r.type = ParamType::Roi;
    r.strRoiShape = strShape; r.lstEnumText = {strShape};
    r.strDependKey = strDepend; r.lstShowWhen = lstShowWhen; r.varValue = roi;
    r.strTip = QStringLiteral("相对基准坐标系");
    return r;
}
// 20260914 ZJH 与 PropertyModel::isVisible 同一条规则的手工版：没依赖键就显示；依赖键不在行集里也显示；
// 否则看当前值在不在 lstShowWhen 里
std::function<bool(const PropertyRow&)> visibleIn(const QVector<PropertyRow>& vecRows) {
    return [vecRows](const PropertyRow& row) {
        if (row.strDependKey.isEmpty()) return true;
        for (const PropertyRow& r : vecRows) {
            if (r.strKey != row.strDependKey) continue;
            if (row.lstShowWhen.isEmpty()) return true;
            for (const QVariant& v : row.lstShowWhen) if (v == r.varValue) return true;
            return false;
        }
        return true;
    };
}
}   // namespace

TEST_CASE("RegionRows: 形状枚举按 Roi 行的依赖键认，只列当前形状那一行") {
    QVector<PropertyRow> rows;
    rows.push_back(enumRow(QStringLiteral("shape"), {QStringLiteral("矩形"), QStringLiteral("旋转矩形"), QStringLiteral("圆")},
                           {QStringLiteral("rect1"), QStringLiteral("rect2"), QStringLiteral("circle")}, QStringLiteral("circle")));
    rows.push_back(roiRow(QStringLiteral("roiRect1"), QStringLiteral("rect1"), QStringLiteral("shape"), {QStringLiteral("rect1")}, {{"r1", 1.0}, {"c1", 2.0}, {"r2", 3.0}, {"c2", 4.0}}));
    rows.push_back(roiRow(QStringLiteral("roiRect2"), QStringLiteral("rect2"), QStringLiteral("shape"), {QStringLiteral("rect2")}, {}));
    rows.push_back(roiRow(QStringLiteral("roiCircle"), QStringLiteral("circle"), QStringLiteral("shape"), {QStringLiteral("circle")}, {{"row", 10.0}, {"col", 20.0}, {"radius", 5.0}}));
    // 与形状无关的枚举，且排在前面也不能被误认
    rows.push_front(enumRow(QStringLiteral("segMode"), {QStringLiteral("固定阈值")}, {QStringLiteral("fixed")}, QStringLiteral("fixed")));
    // 不依赖任何枚举的搜索区域：永远显示
    rows.push_back(roiRow(QStringLiteral("searchRoi"), QStringLiteral("rect1"), QString(), {}, {{"r1", 0.0}, {"c1", 0.0}, {"r2", 9.0}, {"c2", 9.0}}));

    const RegionView view = regionViewOf(rows, visibleIn(rows));
    CHECK(view.strShapeKey == "shape");
    REQUIRE(view.lstShapeText.size() == 3);
    CHECK(view.lstShapeText[2] == "圆");
    CHECK(view.nShapeIndex == 2);
    REQUIRE(view.vecRois.size() == 2);   // roiCircle + searchRoi；rect1/rect2 两行被 lstShowWhen 藏起来
    CHECK(view.vecRois[0].strKey == "roiCircle");
    CHECK(view.vecRois[0].strShape == "circle");
    CHECK(view.vecRois[0].roi.value("radius").toDouble() == doctest::Approx(5.0));
    CHECK(view.vecRois[0].strTip == "相对基准坐标系");
    CHECK(view.vecRois[1].strKey == "searchRoi");
}

TEST_CASE("RegionRows: 没有形状枚举的算子——下拉隐藏，Roi 行全列") {
    QVector<PropertyRow> rows;
    rows.push_back(enumRow(QStringLiteral("segMode"), {QStringLiteral("固定阈值")}, {QStringLiteral("fixed")}, QStringLiteral("fixed")));
    rows.push_back(roiRow(QStringLiteral("roi"), QStringLiteral("rect2"), QString(), {}, {{"row", 1.0}, {"col", 2.0}, {"phi", 0.0}, {"len1", 3.0}, {"len2", 4.0}}));
    const RegionView view = regionViewOf(rows, visibleIn(rows));
    CHECK(view.strShapeKey.isEmpty());
    CHECK(view.lstShapeText.isEmpty());
    CHECK(view.nShapeIndex == -1);
    REQUIRE(view.vecRois.size() == 1);
    CHECK(view.vecRois[0].strShape == "rect2");
}

TEST_CASE("RegionRows: 当前形状值不在枚举表里——下标 -1、一行 Roi 都不列，不默默选第一项") {
    // 20260914 ZJH 方案文件手改成了一个算子不认识的形状名：页面要把"对不上"显出来，而不是把下拉停在第一项
    // ——那会让用户以为方案里存的就是第一项
    QVector<PropertyRow> rows;
    rows.push_back(enumRow(QStringLiteral("shape"), {QStringLiteral("矩形"), QStringLiteral("圆")},
                           {QStringLiteral("rect1"), QStringLiteral("circle")}, QStringLiteral("hexagon")));
    rows.push_back(roiRow(QStringLiteral("roiRect1"), QStringLiteral("rect1"), QStringLiteral("shape"), {QStringLiteral("rect1")}, {}));
    rows.push_back(roiRow(QStringLiteral("roiCircle"), QStringLiteral("circle"), QStringLiteral("shape"), {QStringLiteral("circle")}, {}));
    const RegionView view = regionViewOf(rows, visibleIn(rows));
    CHECK(view.strShapeKey == "shape");
    CHECK(view.nShapeIndex == -1);
    CHECK(view.vecRois.isEmpty());
}

TEST_CASE("RegionRows: 没给可见性函数时全部 Roi 行都列") {
    QVector<PropertyRow> rows;
    rows.push_back(roiRow(QStringLiteral("a"), QStringLiteral("rect1"), QStringLiteral("shape"), {QStringLiteral("rect1")}, {}));
    rows.push_back(roiRow(QStringLiteral("b"), QStringLiteral("circle"), QStringLiteral("shape"), {QStringLiteral("circle")}, {}));
    const RegionView view = regionViewOf(rows, nullptr);
    CHECK(view.vecRois.size() == 2);
}
