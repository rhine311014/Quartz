// 20260914 ZJH M1-T7b：多选节点对齐/分布的几何——对齐以卡片边缘为准、分布首尾不动中间等间隙、张数不够原样返回
#include <doctest/doctest.h>
#include "NodeAlign.h"
using namespace quartz::ui;

TEST_CASE("NodeAlign: 六种对齐各按边缘/中线") {
    const QVector<QPointF> in = {QPointF(10, 100), QPointF(50, 20), QPointF(30, 60)};
    const double dW = 150, dH = 68;
    auto left = alignPositions(in, dW, dH, NodeAlignMode::Left);
    for (const QPointF& p : left) CHECK(p.x() == doctest::Approx(10));
    CHECK(left[0].y() == doctest::Approx(100));   // 对 X 时 Y 不动
    auto right = alignPositions(in, dW, dH, NodeAlignMode::Right);
    for (const QPointF& p : right) CHECK(p.x() == doctest::Approx(50));   // 右边缘齐到最右那张 (50+150)，左上角 = 50
    auto hc = alignPositions(in, dW, dH, NodeAlignMode::HCenter);
    for (const QPointF& p : hc) CHECK(p.x() == doctest::Approx(30));      // 平均左上角 = (10+50+30)/3 = 30
    auto top = alignPositions(in, dW, dH, NodeAlignMode::Top);
    for (const QPointF& p : top) CHECK(p.y() == doctest::Approx(20));
    auto bottom = alignPositions(in, dW, dH, NodeAlignMode::Bottom);
    for (const QPointF& p : bottom) CHECK(p.y() == doctest::Approx(100));
    auto vc = alignPositions(in, dW, dH, NodeAlignMode::VCenter);
    for (const QPointF& p : vc) CHECK(p.y() == doctest::Approx(60));
}

TEST_CASE("NodeAlign: 分布——首尾不动，中间等间隙；输出下标与输入对应") {
    // 三张卡片 x = 0, 500, 100（乱序给），宽 100：排序后 0 / 100 / 500，跨度 600，卡片总宽 300，两段间隙各 150
    const QVector<QPointF> in = {QPointF(0, 0), QPointF(500, 0), QPointF(100, 0)};
    auto out = alignPositions(in, 100, 50, NodeAlignMode::DistributeH);
    CHECK(out[0].x() == doctest::Approx(0));
    CHECK(out[1].x() == doctest::Approx(500));
    CHECK(out[2].x() == doctest::Approx(250));   // 0 + 100 + 150
    auto outV = alignPositions({QPointF(0, 0), QPointF(0, 30), QPointF(0, 400)}, 100, 50, NodeAlignMode::DistributeV);
    CHECK(outV[1].y() == doctest::Approx(200));   // 跨度 450，卡片 150，间隙 150 → 0+50+150
}

TEST_CASE("NodeAlign: 张数不够原样返回") {
    const QVector<QPointF> one = {QPointF(3, 4)};
    CHECK(alignPositions(one, 10, 10, NodeAlignMode::Left) == one);
    const QVector<QPointF> two = {QPointF(0, 0), QPointF(50, 50)};
    CHECK(alignPositions(two, 10, 10, NodeAlignMode::DistributeH) == two);   // 分布至少三张
    CHECK(alignPositions(two, 10, 10, NodeAlignMode::Top)[1].y() == doctest::Approx(0));   // 对齐两张就够
    CHECK(alignPositions({}, 10, 10, NodeAlignMode::Left).isEmpty());
    CHECK(nodeAlignName(NodeAlignMode::DistributeV) == "垂直等距分布");
}
