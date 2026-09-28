// 20260928 ZJH ⑤b P6a「穴位」页的纯逻辑（src/09界面/节点设置/CavityTeach.h，设计修订 v2 R11）：
// 编号（先行后列 / 先列后行 × 四个起点角，行按行带聚类不出锯齿）、穴位 JSON、位姿正投影与求逆（与 HALCON 对得上）、
// 按输入基准反投影、加穴拒重合、补新穴不动已有编号、半间距
#include <doctest/doctest.h>
#include "BaseTransform.h"   // homToTuple：拿 HALCON 的位姿对照
#include "CavityTeach.h"
#include <HalconCpp.h>
#include <cmath>
#include <limits>

using namespace quartz::ui;

namespace {
// 20260928 ZJH 两行三列的料盘，件摆得不齐（行差几个像素）；故意打乱顺序
QVector<CavityPt> jitteredGrid() {
    return {CavityPt{202, 300}, CavityPt{98, 200}, CavityPt{100, 300}, CavityPt{199, 100}, CavityPt{103, 100}, CavityPt{200, 200}};
}
QVector<double> colsOf(const QVector<CavityPt>& vec) {
    QVector<double> v;
    for (const CavityPt& p : vec) v << p.dCol;
    return v;
}
QVector<double> rowsOf(const QVector<CavityPt>& vec) {
    QVector<double> v;
    for (const CavityPt& p : vec) v << p.dRow;
    return v;
}
}   // namespace

TEST_CASE("⑤b P6a 穴位编号: 先行后列按行带聚类不出锯齿，起点角定方向；先列后行按列带") {
    const QVector<CavityPt> grid = jitteredGrid();
    // 左上起、先行后列：上面一行从左到右，再下面一行
    QVector<CavityPt> v = numberCavities(grid, CavityOrder::RowMajor, CavityCorner::TopLeft, 50.0);
    CHECK(colsOf(v) == QVector<double>{100, 200, 300, 100, 200, 300});
    CHECK(rowsOf(v) == QVector<double>{103, 98, 100, 199, 200, 202});
    // 右上起：上面一行从右到左
    v = numberCavities(grid, CavityOrder::RowMajor, CavityCorner::TopRight, 50.0);
    CHECK(colsOf(v) == QVector<double>{300, 200, 100, 300, 200, 100});
    CHECK(v.first().dRow == 100);
    // 左下起：下面一行先
    v = numberCavities(grid, CavityOrder::RowMajor, CavityCorner::BottomLeft, 50.0);
    CHECK(colsOf(v) == QVector<double>{100, 200, 300, 100, 200, 300});
    CHECK(v.first().dRow == 199);
    // 右下起
    v = numberCavities(grid, CavityOrder::RowMajor, CavityCorner::BottomRight, 50.0);
    CHECK(colsOf(v) == QVector<double>{300, 200, 100, 300, 200, 100});
    CHECK(v.first().dRow == 202);
    // 左上起、先列后行：左边一列从上到下，再下一列
    v = numberCavities(grid, CavityOrder::ColMajor, CavityCorner::TopLeft, 50.0);
    CHECK(colsOf(v) == QVector<double>{100, 100, 200, 200, 300, 300});
    CHECK(rowsOf(v) == QVector<double>{103, 199, 98, 200, 100, 202});
    // 右下起、先列后行：右边一列从下到上，再往左一列
    v = numberCavities(grid, CavityOrder::ColMajor, CavityCorner::BottomRight, 50.0);
    CHECK(colsOf(v) == QVector<double>{300, 300, 200, 200, 100, 100});
    CHECK(rowsOf(v) == QVector<double>{202, 100, 200, 98, 199, 103});
    // 右上起、先列后行：列从右往左、列内从上到下（上下与左右不同向——列带的先后只看左右、带内只看上下）
    v = numberCavities(grid, CavityOrder::ColMajor, CavityCorner::TopRight, 50.0);
    CHECK(colsOf(v) == QVector<double>{300, 300, 200, 200, 100, 100});
    CHECK(rowsOf(v) == QVector<double>{100, 202, 98, 200, 103, 199});
    // 左下起、先列后行：列从左往右、列内从下到上
    v = numberCavities(grid, CavityOrder::ColMajor, CavityCorner::BottomLeft, 50.0);
    CHECK(colsOf(v) == QVector<double>{100, 100, 200, 200, 300, 300});
    CHECK(rowsOf(v) == QVector<double>{199, 103, 200, 98, 202, 100});
    // 不聚类（带宽 0）：纯按行排，上面一行被行差打乱成锯齿——这就是行带的用处
    v = numberCavities(grid, CavityOrder::RowMajor, CavityCorner::TopLeft, 0.0);
    CHECK(colsOf(v) == QVector<double>{200, 300, 100, 100, 200, 300});
    CHECK(numberCavities({}, CavityOrder::RowMajor, CavityCorner::TopLeft, 50.0).isEmpty());
}

TEST_CASE("⑤b P6a 穴位 JSON: 两位小数往返；缺坐标 / 坏 JSON 不认") {
    const QString strJson = cavityJson({CavityPt{100.126, 20.004}, CavityPt{5, 6}});
    CHECK(strJson == QStringLiteral(R"js([{"c":20,"r":100.13},{"c":6,"r":5}])js"));
    const QVector<CavityPt> back = parseCavityJson(strJson);
    REQUIRE(back.size() == 2);
    CHECK(back[0].dRow == doctest::Approx(100.13));
    CHECK(back[0].dCol == doctest::Approx(20.0));
    CHECK(parseCavityJson(QStringLiteral(R"js([{"r":1},{"r":2,"c":3}])js")).size() == 1);
    CHECK(parseCavityJson(QStringLiteral("坏")).isEmpty());
    CHECK(cavityJson({}) == QStringLiteral("[]"));
}

TEST_CASE("⑤b P6a 位姿: 正投影与 HALCON 对得上；求逆往返；坏六元组 / 不可逆求逆失败") {
    HalconCpp::HHomMat2D hom;
    hom.HomMat2dIdentity();
    hom = hom.HomMat2dRotate(0.3, 50.0, 60.0).HomMat2dScale(1.2, 0.9, 10.0, 20.0).HomMat2dTranslate(15.0, -7.0);
    const QVariantList lstPose = quartz::abi::homToTuple(hom);
    double dCol = 0.0;
    const double dRow = hom.AffineTransPoint2d(123.0, 45.0, &dCol);   // HALCON：x = 行、y = 列
    const CavityPt p = applyPose(lstPose, CavityPt{123.0, 45.0});
    CHECK(p.dRow == doctest::Approx(dRow));
    CHECK(p.dCol == doctest::Approx(dCol));
    QVariantList lstInv;
    REQUIRE(invertPose(lstPose, &lstInv));
    const CavityPt back = applyPose(lstInv, p);
    CHECK(back.dRow == doctest::Approx(123.0));
    CHECK(back.dCol == doctest::Approx(45.0));
    CHECK_FALSE(invertPose(QVariantList{0, 0, 1, 0, 0, 2}, &lstInv));                    // 退化：不可逆
    CHECK_FALSE(invertPose(QVariantList{1, 0, 0}, &lstInv));                            // 不是 6 个数
    CHECK_FALSE(invertPose(QVariantList{1, 0, std::numeric_limits<double>::quiet_NaN(), 0, 1, 0}, &lstInv));   // 有 NaN
    const CavityPt same = applyPose(QVariantList{}, CavityPt{3, 4});                     // 坏六元组正投影按单位阵
    CHECK(same.dRow == 3);
    CHECK(same.dCol == 4);
}

TEST_CASE("⑤b P6a 反投影: 当前图上找到的位置按 inv(输入基准) 换回参考系；没有基准按单位阵") {
    HalconCpp::HHomMat2D hom;
    hom.HomMat2dIdentity();
    const QVariantList lstShift = quartz::abi::homToTuple(hom.HomMat2dTranslate(0.0, 150.0));   // 上游把整盘往右挪了 150
    const QVector<CavityPt> vecRef = toReference({CavityPt{100, 270}, CavityPt{250, 420}}, lstShift);
    REQUIRE(vecRef.size() == 2);
    CHECK(vecRef[0].dRow == doctest::Approx(100));
    CHECK(vecRef[0].dCol == doctest::Approx(120));
    CHECK(vecRef[1].dCol == doctest::Approx(270));
    const QVector<CavityPt> vecSame = toReference({CavityPt{1, 2}}, QVariantList{});
    REQUIRE(vecSame.size() == 1);
    CHECK(vecSame[0].dCol == 2);
}

TEST_CASE("⑤b P6a 增删: 加穴拒重合；补新穴只补离已有穴够远的、接在末尾不动编号；半间距") {
    QVector<CavityPt> vec = {CavityPt{100, 100}, CavityPt{100, 300}};
    CHECK_FALSE(addCavity(&vec, CavityPt{100, 110}, 50.0));   // 离 1 号穴 10 px：重合，拒
    CHECK(addCavity(&vec, CavityPt{100, 500}, 50.0));
    CHECK_FALSE(addCavity(&vec, CavityPt{std::numeric_limits<double>::quiet_NaN(), 1}, 50.0));   // NaN 不加
    REQUIRE(vec.size() == 3);
    CHECK(vec[2].dCol == 500);
    const int nAdded = mergeNewCavities(&vec, {CavityPt{101, 99}, CavityPt{300, 100}, CavityPt{300, 130}}, 50.0);
    CHECK(nAdded == 1);   // (101,99) 贴着 1 号穴；(300,130) 贴着刚补上的 (300,100)
    REQUIRE(vec.size() == 4);
    CHECK(vec[0].dCol == 100);   // 已有编号不动
    CHECK(vec[3].dRow == 300);
    CHECK(halfMinSpacing(vec) == doctest::Approx(100.0));   // 最近的一对相距 200
    CHECK(halfMinSpacing({CavityPt{1, 1}}) == 0.0);
}
