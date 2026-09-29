// 20260928 ZJH ⑤b P6a「穴位」页的纯逻辑（src/09界面/节点设置/CavityTeach.h，设计修订 v2 R11）：
// 编号（先行后列 / 先列后行 × 四个起点角，行按行带聚类不出锯齿）、穴位 JSON、位姿正投影与求逆（与 HALCON 对得上）、
// 按输入基准反投影、加穴拒重合、补新穴不动已有编号、半间距
#include <doctest/doctest.h>
#include "BaseTransform.h"   // homToTuple：拿 HALCON 的位姿对照
#include "CavityTeach.h"
#include "CheckItem.h"   // 20260928 ZJH ⑤b P6b：kFieldCavityFilled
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

// 20260928 ZJH ⑤b P6b：「穴位」页重喂时判列表变没变
TEST_CASE("⑤b P6b 穴位列表相同: 个数、顺序、坐标都一样才算") {
    const QVector<CavityPt> a = {CavityPt{1, 2}, CavityPt{3, 4}};
    CHECK(sameCavities(a, a));
    CHECK(sameCavities({}, {}));
    CHECK_FALSE(sameCavities(a, {CavityPt{1, 2}}));                    // 个数不同
    CHECK_FALSE(sameCavities(a, {CavityPt{3, 4}, CavityPt{1, 2}}));    // 顺序不同（重新编号）
    CHECK_FALSE(sameCavities(a, {CavityPt{1, 2}, CavityPt{3, 4.5}}));  // 列不同
    CHECK_FALSE(sameCavities(a, {CavityPt{1.5, 2}, CavityPt{3, 4}}));  // 行不同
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

// ============================================================================
// 20260928 ZJH ⑤b P6b：「穴位」页接线用的纯函数
// ============================================================================

namespace {
// 20260928 ZJH 查找个数规格：min..max
QVector<quartz::abi::ParamSpec> numMatchesSpec(int nMin, int nMax) {
    quartz::abi::ParamSpec s;
    s.strKey = QStringLiteral("numMatches");
    s.varMin = nMin;
    s.varMax = nMax;
    return {s};
}
}   // namespace

TEST_CASE("⑤b P6b 找到的位置: 两列逐个配对，无效占位与 NaN 跳过，不等长按短的") {
    const double dNan = std::numeric_limits<double>::quiet_NaN();
    const QVector<CavityPt> vec = foundPositions({10.0, QVariant(), 30.0, dNan, 50.0}, {1.0, 2.0, 3.0, 4.0});
    REQUIRE(vec.size() == 2);
    CHECK(vec[0].dRow == 10.0);
    CHECK(vec[0].dCol == 1.0);
    CHECK(vec[1].dRow == 30.0);   // 第 2 个是空穴占位、第 4 个行是 NaN、第 5 个没有列
    CHECK(vec[1].dCol == 3.0);
    CHECK(foundPositions({}, {}).isEmpty());
}

TEST_CASE("⑤b P6b 删穴: 乱序重复选中照删，后面的号往前补，越界的不理") {
    const QVector<CavityPt> vec = {CavityPt{0, 1}, CavityPt{0, 2}, CavityPt{0, 3}, CavityPt{0, 4}, CavityPt{0, 5}};
    QStringList lstNos;
    const QVector<CavityPt> out = removeCavities(vec, {3, 1, 3, 9, -1}, &lstNos);
    CHECK(lstNos == QStringList{QStringLiteral("2"), QStringLiteral("4")});
    REQUIRE(out.size() == 3);
    CHECK(out[0].dCol == 1);
    CHECK(out[1].dCol == 3);   // 原 3 号成了 2 号
    CHECK(out[2].dCol == 5);
    CHECK(removeCavities(vec, {}, &lstNos).size() == 5);
    CHECK(lstNos.isEmpty());
}

TEST_CASE("⑤b P6b 在不在穴上的距离: 容差钳到半间距；只有一个穴看找到的件；都定不出为 0") {
    const QVector<CavityPt> grid = {CavityPt{0, 0}, CavityPt{0, 200}, CavityPt{0, 400}};   // 间距 200
    CHECK(cavityGap(grid, {}, 0.0) == doctest::Approx(100.0));      // 自动 = 半间距
    CHECK(cavityGap(grid, {}, 30.0) == doctest::Approx(30.0));      // 用户给的小于半间距：照用
    CHECK(cavityGap(grid, {}, 300.0) == doctest::Approx(100.0));    // 大于半间距：钳住（与算子同口径）
    const QVector<CavityPt> one = {CavityPt{0, 0}};
    CHECK(cavityGap(one, grid, 0.0) == doctest::Approx(100.0));     // 一个穴：看这次找到的件的间距
    CHECK(cavityGap(one, {CavityPt{5, 5}}, 0.0) == 0.0);            // 两边都只有一个又没设容差：定不出
    CHECK(cavityGap(one, {CavityPt{5, 5}}, 40.0) == doctest::Approx(40.0));
}

// 20260928 ZJH 按新模型重新归位——各穴换成离它最近、还空着的新位置（容差内），找不到的留着、编号不动
TEST_CASE("⑤b P6b 重新归位: 就近换位置、一个新位置只给一个穴、容差外的留着") {
    const QVector<CavityPt> vecOld = {CavityPt{100, 100}, CavityPt{100, 300}, CavityPt{100, 500}};
    const QVector<CavityPt> vecFound = {CavityPt{103, 302}, CavityPt{98, 104}, CavityPt{400, 500}};   // 1、2 号挪了几个像素，3 号附近没有
    int nMoved = -1;
    const QVector<CavityPt> vec = relocateCavities(vecOld, vecFound, 50.0, &nMoved);
    CHECK(nMoved == 2);
    REQUIRE(vec.size() == 3);
    CHECK(vec[0].dCol == 104);   // 1 号穴换到 (98,104)
    CHECK(vec[1].dCol == 302);   // 2 号穴换到 (103,302)
    CHECK(vec[2].dRow == 100);   // 3 号穴附近没有：原样留着
    // 两个穴抢同一个新位置：先到先得，后面那个留着
    const QVector<CavityPt> vecTwo = relocateCavities({CavityPt{0, 0}, CavityPt{0, 10}}, {CavityPt{0, 5}}, 50.0, &nMoved);
    CHECK(nMoved == 1);
    REQUIRE(vecTwo.size() == 2);
    CHECK(vecTwo[0].dCol == 5);
    CHECK(vecTwo[1].dCol == 10);
    // 容差无穷大（一个穴、定不出间距时窗口这么给）：最近的照认
    const QVector<CavityPt> vecFar = relocateCavities({CavityPt{0, 0}}, {CavityPt{0, 900}}, std::numeric_limits<double>::infinity(), &nMoved);
    CHECK(nMoved == 1);
    CHECK(vecFar[0].dCol == 900);
}

TEST_CASE("⑤b P6b 示教参数与写回: 查找个数放开 / 钳住，清空不动查找个数") {
    CHECK(teachMatchCount(numMatchesSpec(0, 1000)) == 0);    // 灰度 / 形变：0 = 找全部
    CHECK(teachMatchCount(numMatchesSpec(1, 100)) == 100);   // 形状匹配不许 0：给上限
    CHECK(teachMatchCount({}) == 0);
    quartz::abi::ParamSet params;
    params.set(QStringLiteral("cavities"), QStringLiteral("[{\"r\":1,\"c\":2}]"));
    params.set(QStringLiteral("numMatches"), 7);
    prepareTeachParams(&params, numMatchesSpec(1, 100));
    CHECK(params.value(QStringLiteral("cavities")).toString().isEmpty());
    CHECK(params.value(QStringLiteral("numMatches")).toInt() == 100);

    const QVector<CavityPt> vec = {CavityPt{1, 2}, CavityPt{3, 4}};
    QVector<QPair<QString, QVariant>> plan = cavityWritePlan(vec, QStringLiteral("fp"), numMatchesSpec(1, 100));
    REQUIRE(plan.size() == 3);
    CHECK(plan[0].first == QStringLiteral("cavities"));
    CHECK(parseCavityJson(plan[0].second.toString()).size() == 2);
    CHECK(plan[1].first == QStringLiteral("cavityFp"));
    CHECK(plan[1].second.toString() == QStringLiteral("fp"));
    CHECK(plan[2].first == QStringLiteral("numMatches"));
    CHECK(plan[2].second.toInt() == 3);   // 穴位数 + 1
    // 穴位比规格上限还多：钳到上限（体检会提醒查找个数不够）
    QVector<CavityPt> vecMany;
    for (int i = 0; i < 120; ++i) vecMany << CavityPt{0.0, i * 100.0};
    plan = cavityWritePlan(vecMany, QStringLiteral("fp"), numMatchesSpec(1, 100));
    REQUIRE(plan.size() == 3);
    CHECK(plan[2].second.toInt() == 100);
    // 清空：只清穴位与指纹，查找个数不动
    plan = cavityWritePlan({}, QStringLiteral("fp"), numMatchesSpec(1, 100));
    REQUIRE(plan.size() == 2);
    CHECK(plan[0].second.toString().isEmpty());
    CHECK(plan[1].first == QStringLiteral("cavityFp"));
    CHECK(plan[1].second.toString().isEmpty());
}

TEST_CASE("⑤b P6b 临时示教流程: 相机来源接本节点副本，清穴位、放开个数、读来源的图、停用的也跑") {
    quartz::vision::Flow flow;
    quartz::vision::FlowNode up;
    up.strName = QStringLiteral("定位");
    up.strType = QStringLiteral("ShapeMatch");
    quartz::vision::FlowNode me;
    me.strName = QStringLiteral("找件");
    me.strType = QStringLiteral("NccMatch");
    me.bEnabled = false;
    me.params.set(QStringLiteral("cavities"), QStringLiteral("[{\"r\":1,\"c\":2}]"));
    me.params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));
    me.params.set(QStringLiteral("minScore"), 0.7);
    flow.nodes = {up, me};
    flow.edges = {quartz::vision::FlowEdge{QStringLiteral("定位"), QStringLiteral("找件")}};
    const quartz::vision::Flow f = cavityTeachFlow(flow, QStringLiteral("找件"), numMatchesSpec(0, 1000));
    REQUIRE(f.nodes.size() == 2);
    CHECK(f.nodes[0].strType == QStringLiteral("ImageSource"));
    CHECK(f.nodes[0].params.value(QStringLiteral("source")).toString() == QStringLiteral("camera"));
    const quartz::vision::FlowNode* pMe = f.node(QStringLiteral("找件"));
    REQUIRE(pMe != nullptr);
    CHECK(pMe->bEnabled);
    CHECK(pMe->params.value(QStringLiteral("cavities")).toString().isEmpty());
    CHECK(pMe->params.value(QStringLiteral("numMatches")).toInt() == 0);
    CHECK(pMe->params.value(QStringLiteral("imageFrom")).toString() == f.nodes[0].strName + QStringLiteral(".image"));
    CHECK(pMe->params.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.7));   // 其余参数照原样
    REQUIRE(f.edges.size() == 1);
    CHECK(f.edges[0].strFrom == f.nodes[0].strName);   // 只有来源这一个前驱：没有上游基准（单位阵）
    CHECK(f.edges[0].strTo == QStringLiteral("找件"));
    CHECK(f.predecessors(QStringLiteral("找件")) == QStringList{f.nodes[0].strName});
    CHECK(cavityTeachFlow(flow, QStringLiteral("没有"), {}).nodes.isEmpty());
    // 节点恰好叫「示教参考图」：来源另起名，不撞
    flow.nodes[1].strName = QStringLiteral("示教参考图");
    const quartz::vision::Flow g = cavityTeachFlow(flow, QStringLiteral("示教参考图"), {});
    REQUIRE(g.nodes.size() == 2);
    CHECK(g.nodes[0].strName != g.nodes[1].strName);
}

TEST_CASE("⑤b P6b 页上的话: 核对结果、容差提示、示教结果") {
    CHECK(cavityVerifyText(4, {true, false, true, false}, 1) == QStringLiteral("4 个穴 2 个有料，1 个穴位外（空：2、4 号）"));
    CHECK(cavityVerifyText(2, {true, true}, 0) == QStringLiteral("2 个穴 2 个有料，0 个穴位外"));
    QHash<QString, QVariantList> mapScalars;
    CHECK(cavityVerifyOf(mapScalars, QStringLiteral("找件")).isEmpty());   // 不是穴位模式：不说
    // 20260928 ZJH ⑤b P8 验收抓到：变长模式算子照样写 cavityFilled，只是空列表（⑤a 不变式）——也不是穴位模式，不说「0 个穴…」
    mapScalars.insert(QStringLiteral("找件.") + QLatin1String(quartz::abi::kFieldCavityFilled), {});
    CHECK(cavityVerifyOf(mapScalars, QStringLiteral("找件")).isEmpty());
    mapScalars.insert(QStringLiteral("找件.") + QLatin1String(quartz::abi::kFieldCavityFilled), {true, false, true});
    mapScalars.insert(QStringLiteral("找件.outside"), {2});
    CHECK(cavityVerifyOf(mapScalars, QStringLiteral("找件")) == QStringLiteral("3 个穴 2 个有料，2 个穴位外（空：2 号）"));
    CHECK(cavityVerifyOf(mapScalars, QStringLiteral("别的")).isEmpty());
    CHECK(cavityToleranceText(0.0, 75.0, 6) == QStringLiteral("自动：相邻穴最小间距的一半 = 75.0 px"));
    CHECK(cavityToleranceText(0.0, 0.0, 1) == QStringLiteral("自动：只有一个穴时按模型区短边的一半"));
    CHECK(cavityToleranceText(0.0, 0.0, 0) == QStringLiteral("自动：示教后按相邻穴最小间距的一半算"));   // 20260928 ZJH ⑤b P8：还没示教别说「只有一个穴」
    CHECK(cavityToleranceText(90.0, 75.0, 6).startsWith(QStringLiteral("容差 90.0 px 大于相邻穴间距的一半（75.0），会按 75.0 算")));
    CHECK(cavityToleranceText(75.0, 75.0, 6) == QStringLiteral("容差 75.0 px（自动会是 75.0）"));   // 等于半间距不算超
    CHECK(cavityToleranceText(30.0, 75.0, 6) == QStringLiteral("容差 30.0 px（自动会是 75.0）"));
    CHECK(cavityToleranceText(30.0, 0.0, 1) == QStringLiteral("容差 30.0 px"));
    CHECK(cavityTeachText(0, true).startsWith(QStringLiteral("参考图上没找到件")));
    CHECK(cavityTeachText(0, false).startsWith(QStringLiteral("当前工作图上没找到件")));
    CHECK(cavityTeachText(1, true).startsWith(QStringLiteral("参考图上只找到 1 个")));
    CHECK(cavityTeachText(1, false) == QStringLiteral("示教了 1 个穴"));   // 当前工作图上一个也照样示教（单穴料盘）
    CHECK(cavityTeachText(6, true) == QStringLiteral("示教了 6 个穴"));
    CHECK_FALSE(cavityTeachUsable(0, false));
    CHECK_FALSE(cavityTeachUsable(1, true));    // Ruling ⑤b-o：参考图上不到 2 个不写
    CHECK(cavityTeachUsable(1, false));
    CHECK(cavityTeachUsable(2, true));
}
