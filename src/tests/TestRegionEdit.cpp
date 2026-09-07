// 20260907 ZJH SM P2：区域编辑的纯逻辑——多边形 ROI 换算（Task 6）与累加会话状态机（Task 8）。界面本体无法在 QCoreApplication 下构造，走人工验收
#include <doctest/doctest.h>
#include "ViewGeometry.h"
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>
using namespace quartz::ui;
using namespace HalconCpp;
TEST_CASE("多边形 ROI: 正多边形生成 → HTuple → 回 map 恒等；少于 3 点拒绝") {
    const QVariantMap sq = regularPolygonRoi(4, 100.0, 100.0, 50.0);
    const QVariantList rows = sq.value("rows").toList(), cols = sq.value("cols").toList();
    REQUIRE(rows.size() == 4);
    CHECK(rows[0].toDouble() == doctest::Approx(50.0));  CHECK(cols[0].toDouble() == doctest::Approx(100.0));   // 顶
    CHECK(rows[1].toDouble() == doctest::Approx(100.0)); CHECK(cols[1].toDouble() == doctest::Approx(150.0));   // 右
    CHECK(rows[2].toDouble() == doctest::Approx(150.0)); CHECK(cols[2].toDouble() == doctest::Approx(100.0));   // 底
    CHECK(rows[3].toDouble() == doctest::Approx(100.0)); CHECK(cols[3].toDouble() == doctest::Approx(50.0));    // 左
    HTuple htR, htC; QString strErr;
    REQUIRE(polygonRoiToTuples(sq, &htR, &htC, &strErr));
    CHECK(htR.Length() == 4);
    const QVariantMap back = tuplesToPolygonRoi(htR, htC);
    for (int i = 0; i < 4; ++i) {
        CHECK(back.value("rows").toList()[i].toDouble() == doctest::Approx(rows[i].toDouble()));
        CHECK(back.value("cols").toList()[i].toDouble() == doctest::Approx(cols[i].toDouble()));
    }
    QVariantMap two{{"rows", QVariantList{0.0, 1.0}}, {"cols", QVariantList{0.0, 1.0}}};
    CHECK_FALSE(polygonRoiToTuples(two, &htR, &htC, &strErr));
    CHECK(strErr.contains("3"));
    // 20260907 ZJH 修复轮 1 minor(d)：只断言消息里有个"3"太松——凑巧含数字"3"不代表真的在说"顶点数不够"，
    // 一并断言关键词"顶点"，把断言钉在 ViewGeometry.cpp 实际写的那句"多边形至少 3 个顶点，收到 %1 个"上
    CHECK(strErr.contains(QStringLiteral("顶点")));
    QVariantMap mismatch{{"rows", QVariantList{0.0, 1.0, 2.0}}, {"cols", QVariantList{0.0, 1.0}}};
    CHECK_FALSE(polygonRoiToTuples(mismatch, &htR, &htC, &strErr));
    // 20260907 ZJH 修复轮 1 minor(d)：原用例只断言换算失败（false），没断言 pErr 说的是不是真的"数量不一致"
    // 这条原因——补上，对应 ViewGeometry.cpp 那句"多边形 rows/cols 数量不一致（%1/%2）"
    CHECK(strErr.contains(QStringLiteral("不一致")));
    // 20260907 ZJH 修复轮 1 minor(d)：regularPolygonRoi 的顶点数下限钉在 3（ViewGeometry.cpp 用
    // std::max(3, nVertices)），传 2 应该被夹到 3，不是"生成一个 2 点的退化多边形"
    const QVariantMap clamped = regularPolygonRoi(2, 0.0, 0.0, 10.0);
    CHECK(clamped.value("rows").toList().size() == 3);
    CHECK(clamped.value("cols").toList().size() == 3);
}
