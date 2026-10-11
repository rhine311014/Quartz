// 20261011 ZJH Q4-T1 运控平台构型的正逆解（UVW 三构型 × 两种滑块、θXY、XYθ）规格用例。
// 测试向量取自 docs/reference/bettervision/02-对位算法库与标定数学.md §2.8.4 与 alignlib-02（σ 全 +1、缺省连接点、标准方向输入），
// 主会话 10-11 用 Python 双精度原型逐组复算吻合；XY1Y2 的文档列序是 (Y1, Y2, X)，本库轴序是 [X, Y1, Y2]，下面已换好。
// 「增根」「不唯一」两组几何由原型随机搜出再圆整（BV「取 |t| 小的根」在前者选到增根；后者转折点落在允许转角内）
#include <doctest/doctest.h>
#include "AlignStage.h"
#include "AlignTestSupport.h"   // ALIGN_CHECK_NEAR
#include <cmath>                // std::nan、std::isfinite
#include <random>               // std::mt19937：往返用例的随机位姿
#include <string>
#include <vector>

using namespace quartz::align;

namespace {

// 20261011 ZJH UVW 平台参数：构型 + 滑块，其余取 BV 缺省
StageParam uvwStage(UvwLayout eLayout, UvwSlider eSlider) {
    StageParam p;                         // 20261011 ZJH 物理平台参数
    p.eKind = StageKind::Uvw;             // 20261011 ZJH UVW
    p.uvw = uvwDefaultParam(eLayout);     // 20261011 ZJH BV 缺省连接点、σ 全 +1
    p.uvw.eSlider = eSlider;              // 20261011 ZJH 滑块
    return p;                             // 20261011 ZJH 返回
}

// 20261011 ZJH 三轴 UVW，自定连接点
StageParam uvw3(UvwLayout eLayout, UvwSlider eSlider, Vec2 a0, Vec2 a1, Vec2 a2) {
    StageParam p = uvwStage(eLayout, eSlider);   // 20261011 ZJH 先取缺省
    p.uvw.arrAxis[0].vLink = a0;                 // 20261011 ZJH 第 0 根轴的连接点
    p.uvw.arrAxis[1].vLink = a1;                 // 20261011 ZJH 第 1 根
    p.uvw.arrAxis[2].vLink = a2;                 // 20261011 ZJH 第 2 根
    return p;
}

// 20261011 ZJH 一组测试向量
struct Vector {
    UvwLayout eLayout;            // 20261011 ZJH 构型
    UvwSlider eSlider;            // 20261011 ZJH 滑块
    Pose pose;                    // 20261011 ZJH 标准方向输入 (X0, Y0, D0)
    std::vector<double> vecAxes;  // 20261011 ZJH 期望的实轴（本库轴序）
    const char* szName;           // 20261011 ZJH 名字（失败时打出来）
};

}  // namespace

TEST_CASE("Q4-T1 UVW 逆解：BV 10 组测试向量逐位到 1e-6（轴序 X1X2Y=[X1,X2,Y]、XY1Y2=[X,Y1,Y2]）") {
    const std::vector<Vector> vec{
        {UvwLayout::X1X2Y, UvwSlider::Fixed, {1.2, -0.7, 0.3}, {0.898806, 1.495714, 1.005663}, "X1X2Y fixed (1.2,-0.7,0.3)"},
        {UvwLayout::X1X2Y, UvwSlider::Fixed, {0.0, 0.0, 1.0}, {-0.984657, 1.005221, 1.005221}, "X1X2Y fixed (0,0,1)"},
        {UvwLayout::X1X2Y, UvwSlider::Fixed, {0.0, 1.0, 0.0}, {0.0, 0.0, -1.0}, "X1X2Y fixed (0,1,0)"},
        {UvwLayout::X1X2Y, UvwSlider::Moving, {0.0, 1.0, 0.0}, {0.0, 0.0, -1.0}, "X1X2Y moving (0,1,0)"},
        {UvwLayout::X1X2Y, UvwSlider::Moving, {1.2, -0.7, 0.3}, {0.900625, 1.497525, 0.997525}, "X1X2Y moving (1.2,-0.7,0.3)"},
        {UvwLayout::X1X2Y, UvwSlider::Moving, {0.0, 0.0, 1.0}, {-1.005068, 0.984507, 0.984507}, "X1X2Y moving (0,0,1)"},
        {UvwLayout::XY1Y2, UvwSlider::Fixed, {1.2, -0.7, 0.3}, {0.786266, 1.118395, 0.296337}, "XY1Y2 fixed (1.2,-0.7,0.3)"},
        {UvwLayout::XY1Y2, UvwSlider::Fixed, {0.0, 0.0, 1.0}, {-1.359560, 1.382257, -1.358189}, "XY1Y2 fixed (0,0,1)"},
        {UvwLayout::XY1Y2, UvwSlider::Moving, {1.2, -0.7, 0.3}, {0.788017, 1.109940, 0.287894}, "XY1Y2 moving (1.2,-0.7,0.3)"},
        {UvwLayout::XY1Y2, UvwSlider::Moving, {0.0, 0.0, 1.0}, {-1.380675, 1.357982, -1.382046}, "XY1Y2 moving (0,0,1)"},
    };
    for (const Vector& v : vec) {
        INFO("vector=", std::string(v.szName));
        AxisVec axes;   // 20261011 ZJH 逆解输出
        REQUIRE(stageInverse(uvwStage(v.eLayout, v.eSlider), v.pose, &axes) == AlignStatus::Ok);
        REQUIRE(axes.nCount == 3);
        for (int i = 0; i < 3; ++i) ALIGN_CHECK_NEAR(axes.arrV[i], v.vecAxes[i], 1e-6);
    }
}

TEST_CASE("Q4-T1 UVW 轴增量：IK(P_end) − IK(P_end − Δ)（BV 增量例 X1X2Y 固定滑块）") {
    AxisVec inc;   // 20261011 ZJH 增量
    REQUIRE(stageIncrement(uvwStage(UvwLayout::X1X2Y, UvwSlider::Fixed), Pose{1.2, -0.7, 0.3}, Pose{0.1, 0.05, 0.2}, &inc) == AlignStatus::Ok);
    REQUIRE(inc.nCount == 3);
    ALIGN_CHECK_NEAR(inc.arrV[0], -0.100504, 1e-6);
    ALIGN_CHECK_NEAR(inc.arrV[1], 0.297436, 1e-6);
    ALIGN_CHECK_NEAR(inc.arrV[2], 0.154156, 1e-6);
    // 20261011 ZJH 不是对偏差直接逆解：直接逆解 Δ 得到的 ΔX1 与增量不同（非线性的那部分）
    AxisVec direct;   // 20261011 ZJH 对偏差直接逆解（错误做法）
    REQUIRE(stageInverse(uvwStage(UvwLayout::X1X2Y, UvwSlider::Fixed), Pose{0.1, 0.05, 0.2}, &direct) == AlignStatus::Ok);
    CHECK(std::fabs(direct.arrV[0] - inc.arrV[0]) > 1e-4);
}

TEST_CASE("Q4-T1 UVW 正解往返：三构型 × 两种滑块 × 随机位姿（含一般连接点走一元二次那支）误差 < 1e-9") {
    std::mt19937 rng(20261011);                                     // 20261011 ZJH 固定种子
    std::uniform_real_distribution<double> uXY(-5.0, 5.0);          // 20261011 ZJH 平移 mm
    std::uniform_real_distribution<double> uD(-8.0, 8.0);           // 20261011 ZJH 转角（允许转角 10° 以内）
    std::vector<StageParam> vecStage;                               // 20261011 ZJH 参与的平台
    for (UvwSlider eS : {UvwSlider::Fixed, UvwSlider::Moving}) {
        vecStage.push_back(uvwStage(UvwLayout::X1X2Y, eS));          // 20261011 ZJH 缺省几何（退化分支：X1、X2 的 x 相同）
        vecStage.push_back(uvwStage(UvwLayout::XY1Y2, eS));          // 20261011 ZJH 缺省几何（退化分支：Y1、Y2 的 y 相同）
        vecStage.push_back(uvwStage(UvwLayout::X1X2Y1Y2, eS));       // 20261011 ZJH 四轴缺省几何（X1、X2 的 x 不同：一元二次）
        vecStage.push_back(uvw3(UvwLayout::X1X2Y, eS, {60.0, -50.0}, {80.0, 55.0}, {-50.0, 70.0}));   // 20261011 ZJH 一般几何
        vecStage.push_back(uvw3(UvwLayout::XY1Y2, eS, {70.0, -78.5}, {-70.0, 60.0}, {85.0, 90.0}));   // 20261011 ZJH 一般几何
    }
    double dWorst = 0.0;   // 20261011 ZJH 最大往返误差
    for (const StageParam& p : vecStage) {
        REQUIRE(validateStageParam(p) == AlignStatus::Ok);
        for (int k = 0; k < 500; ++k) {
            const Pose pose{uXY(rng), uXY(rng), uD(rng)};   // 20261011 ZJH 随机位姿
            AxisVec axes;
            REQUIRE(stageInverse(p, pose, &axes) == AlignStatus::Ok);
            Pose back;     // 20261011 ZJH 正解回来
            REQUIRE(stageForward(p, axes, &back) == AlignStatus::Ok);
            dWorst = std::max({dWorst, std::fabs(back.dX - pose.dX), std::fabs(back.dY - pose.dY), std::fabs(back.dDeg - pose.dDeg)});
        }
    }
    INFO("worst=", dWorst);
    CHECK(dWorst < 1e-9);
}

TEST_CASE("Q4-T1 UVW σ = −1：逆解该轴取反，正解照样回到原位姿") {
    StageParam p = uvwStage(UvwLayout::X1X2Y, UvwSlider::Fixed);   // 20261011 ZJH 缺省 X1X2Y 固定滑块
    p.uvw.arrAxis[0].nSigma = -1;                                    // 20261011 ZJH X1 反向
    p.uvw.arrAxis[2].nSigma = -1;                                    // 20261011 ZJH Y 反向
    AxisVec axes;
    REQUIRE(stageInverse(p, Pose{1.2, -0.7, 0.3}, &axes) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(axes.arrV[0], -0.898806, 1e-6);
    ALIGN_CHECK_NEAR(axes.arrV[1], 1.495714, 1e-6);
    ALIGN_CHECK_NEAR(axes.arrV[2], -1.005663, 1e-6);
    Pose back;
    REQUIRE(stageForward(p, axes, &back) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(back.dX, 1.2, 1e-9);
    ALIGN_CHECK_NEAR(back.dY, -0.7, 1e-9);
    ALIGN_CHECK_NEAR(back.dDeg, 0.3, 1e-9);
}

TEST_CASE("Q4-T1 奇点防护：|D| 超出允许转角逆解报 OutOfRange 且不写输出；正解解出的转角超出也报（BV X-05 照发）") {
    StageParam p = uvwStage(UvwLayout::X1X2Y, UvwSlider::Fixed);
    p.uvw.dMaxDeg = 2.0;                                  // 20261011 ZJH 允许 ±2°
    AxisVec axes;
    axes.nCount = 99;                                     // 20261011 ZJH 哨兵：失败不许动它
    CHECK(stageInverse(p, Pose{0.0, 0.0, 2.5}, &axes) == AlignStatus::OutOfRange);
    CHECK(axes.nCount == 99);
    CHECK(stageInverse(p, Pose{0.0, 0.0, -2.5}, &axes) == AlignStatus::OutOfRange);
    REQUIRE(stageInverse(p, Pose{0.0, 0.0, 2.0}, &axes) == AlignStatus::Ok);   // 20261011 ZJH 正好在边上：收
    // 20261011 ZJH 平台被手动转到 5°（允许 ±10° 时算出来的读数），换成允许 ±2° 的参数去正解 → 越界
    AxisVec far;
    REQUIRE(stageInverse(uvwStage(UvwLayout::X1X2Y, UvwSlider::Fixed), Pose{0.0, 0.0, 5.0}, &far) == AlignStatus::Ok);
    Pose back{7.0, 7.0, 7.0};                             // 20261011 ZJH 哨兵
    CHECK(stageForward(p, far, &back) == AlignStatus::OutOfRange);
    CHECK(back.dX == 7.0);
    CHECK(back.dDeg == 7.0);
}

TEST_CASE("Q4-T1 正解无实根报 NoSolution 且不写输出（BV X-06 静默不写、调用方拿到旧值）") {
    // 20261011 ZJH 移动滑块缺省 X1X2Y：sinθ = (X2 − X1)/114，读数之差 120 mm 超出机构几何
    Pose back{7.0, 7.0, 7.0};   // 20261011 ZJH 哨兵
    AxisVec axes;
    axes.nCount = 3;
    axes.arrV = {100.0, -20.0, 0.0, 0.0};
    CHECK(stageForward(uvwStage(UvwLayout::X1X2Y, UvwSlider::Moving), axes, &back) == AlignStatus::NoSolution);
    CHECK(back.dX == 7.0);
    // 20261011 ZJH 固定滑块四轴缺省几何（P = 135、Q = −114）：X1 − X2 = −135 时判别式 < 0
    AxisVec four;
    four.nCount = 4;
    four.arrV = {0.0, 135.0, 0.0, 0.0};
    CHECK(stageForward(uvwStage(UvwLayout::X1X2Y1Y2, UvwSlider::Fixed), four, &back) == AlignStatus::NoSolution);
    CHECK(back.dDeg == 7.0);
}

TEST_CASE("Q4-T1 正解剔除增根：固定滑块一般几何，BV「取 |t| 小的根」会选到增根（−3.66°），本库回到真位姿（−5.9°）") {
    const StageParam p = uvw3(UvwLayout::X1X2Y, UvwSlider::Fixed, {46.0, -27.0}, {48.0, 75.0}, {-17.0, -16.0});
    REQUIRE(validateStageParam(p) == AlignStatus::Ok);
    AxisVec axes;
    REQUIRE(stageInverse(p, Pose{2.7, 1.35, -5.9}, &axes) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(axes.arrV[0], 5.595637700, 1e-8);   // 20261011 ZJH 原型复算的读数
    ALIGN_CHECK_NEAR(axes.arrV[1], -4.934386136, 1e-8);
    ALIGN_CHECK_NEAR(axes.arrV[2], -3.471003240, 1e-8);
    Pose back;
    REQUIRE(stageForward(p, axes, &back) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(back.dX, 2.7, 1e-9);
    ALIGN_CHECK_NEAR(back.dY, 1.35, 1e-9);
    ALIGN_CHECK_NEAR(back.dDeg, -5.9, 1e-9);
}

TEST_CASE("Q4-T1 正解唯一：同类两轴的连接点几何让转折点落进允许转角 → 参数校验就拒（点名第二根轴）") {
    // 20261011 ZJH X1、X2 连接点的 y 相近（P = −43、Q = 3）：固定滑块转折点 −4.0°、移动滑块 4.0°，都在 ±10° 内
    for (UvwSlider eS : {UvwSlider::Fixed, UvwSlider::Moving}) {
        const StageParam p = uvw3(UvwLayout::X1X2Y, eS, {8.0, 61.0}, {51.0, 58.0}, {-35.0, -14.0});
        int nBad = -9;   // 20261011 ZJH 问题轴
        CHECK(validateStageParam(p, &nBad) == AlignStatus::InvalidArgument);
        CHECK(nBad == 1);
        StageParam q = p;
        // 20261011 ZJH 允许转角收到 3°：转折点落在外面 → 唯一，收。20261012 ZJH Q4 评审 A-9 翻锚点：唯一性要留余量（转折点要超过
        // 允许转角 + max(允许转角, 5°)），转折点只有 4° 的几何（同类两连接点的 y 几乎一样）任何允许转角都不收——转角对读数太不敏感
        q.uvw.dMaxDeg = 3.0;
        CHECK(validateStageParam(q) == AlignStatus::InvalidArgument);
        AxisVec axes;           // 20261011 ZJH 参数不合法时正逆解都拒
        CHECK(stageInverse(p, Pose{0.0, 0.0, 1.0}, &axes) == AlignStatus::InvalidArgument);
    }
}

TEST_CASE("Q4-T1 四轴：读数矛盾超门限报 Inconsistent；门限内照解，x / y 取四轴最小二乘") {
    const StageParam p = uvwStage(UvwLayout::X1X2Y1Y2, UvwSlider::Fixed);   // 20261011 ZJH 缺省门限 0.05 mm
    AxisVec axes;
    REQUIRE(stageInverse(p, Pose{1.2, -0.7, 0.3}, &axes) == AlignStatus::Ok);
    REQUIRE(axes.nCount == 4);
    ALIGN_CHECK_NEAR(axes.arrV[0], 0.898806, 1e-6);   // 20261011 ZJH X1 与 X1X2Y 同几何同值
    // 20261011 ZJH Y2 偏 0.08 mm（超门限）→ 矛盾
    AxisVec bad = axes;
    bad.arrV[3] += 0.08;
    Pose back{7.0, 7.0, 7.0};
    CHECK(stageForward(p, bad, &back) == AlignStatus::Inconsistent);
    CHECK(back.dX == 7.0);
    // 20261011 ZJH Y1、Y2 各偏 +0.01 mm（门限内）：y 取两根 Y 类轴的平均 → 算出的 Y0 比真值少 0.01（Y 类轴向上为正、Y0 向下为正）
    AxisVec near = axes;
    near.arrV[2] += 0.01;
    near.arrV[3] += 0.01;
    REQUIRE(stageForward(p, near, &back) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(back.dY, -0.7 - 0.01, 2e-4);
}

TEST_CASE("Q4-T1 θXY：(X,Y) = R(−D)(x,y)、θ = D，轴量 = s ⊙ 平台量；手算一组与往返") {
    StageParam p;
    p.eKind = StageKind::Dxy;          // 20261011 ZJH θ 在下、XY 在上
    p.dxySign = AxisSign{1, 1, 1};     // 20261011 ZJH 先用全 +1 手算
    AxisVec axes;
    REQUIRE(stageInverse(p, Pose{3.0, 4.0, 90.0}, &axes) == AlignStatus::Ok);
    REQUIRE(axes.nCount == 3);
    ALIGN_CHECK_NEAR(axes.arrV[0], 4.0, 1e-12);    // 20261011 ZJH R(−90°)(3,4) = (4,−3)
    ALIGN_CHECK_NEAR(axes.arrV[1], -3.0, 1e-12);
    ALIGN_CHECK_NEAR(axes.arrV[2], 90.0, 1e-12);
    p.dxySign = AxisSign{};            // 20261011 ZJH XYθ 出厂口径 (+1,−1,−1)
    REQUIRE(stageInverse(p, Pose{3.0, 4.0, 90.0}, &axes) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(axes.arrV[1], 3.0, 1e-12);    // 20261011 ZJH Y、θ 取反
    ALIGN_CHECK_NEAR(axes.arrV[2], -90.0, 1e-12);
    Pose back;
    REQUIRE(stageForward(p, axes, &back) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(back.dX, 3.0, 1e-12);
    ALIGN_CHECK_NEAR(back.dY, 4.0, 1e-12);
    ALIGN_CHECK_NEAR(back.dDeg, 90.0, 1e-12);
    // 20261011 ZJH 大角度也收（转台没有奇点）
    REQUIRE(stageInverse(p, Pose{-1.5, 2.5, 170.0}, &axes) == AlignStatus::Ok);
    REQUIRE(stageForward(p, axes, &back) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(back.dDeg, 170.0, 1e-9);
}

TEST_CASE("Q4-T1 XYθ 原样：实轴就是虚拟轴（3 根，D 原样）") {
    const StageParam p;   // 20261011 ZJH 缺省 XYθ
    AxisVec axes;
    REQUIRE(stageInverse(p, Pose{1.5, -2.5, 0.75}, &axes) == AlignStatus::Ok);
    REQUIRE(axes.nCount == 3);
    CHECK(axes.arrV[0] == 1.5);
    CHECK(axes.arrV[1] == -2.5);
    CHECK(axes.arrV[2] == 0.75);
    Pose back;
    REQUIRE(stageForward(p, axes, &back) == AlignStatus::Ok);
    CHECK(back.dX == 1.5);
    CHECK(back.dY == -2.5);
    CHECK(back.dDeg == 0.75);
}

TEST_CASE("Q4-T1 参数校验：σ 非 ±1、连接点非有限、同类两轴定不出转角、允许转角 / 四轴门限越界 → InvalidArgument 并点名轴") {
    int nBad = -9;
    StageParam p = uvwStage(UvwLayout::X1X2Y, UvwSlider::Fixed);
    REQUIRE(validateStageParam(p, &nBad) == AlignStatus::Ok);
    p.uvw.arrAxis[2].nSigma = 0;                                       // 20261011 ZJH σ 只收 ±1
    CHECK(validateStageParam(p, &nBad) == AlignStatus::InvalidArgument);
    CHECK(nBad == 2);
    p = uvwStage(UvwLayout::X1X2Y, UvwSlider::Fixed);
    p.uvw.arrAxis[1].vLink.dY = std::nan("");                          // 20261011 ZJH 连接点非有限
    CHECK(validateStageParam(p, &nBad) == AlignStatus::InvalidArgument);
    CHECK(nBad == 1);
    p = uvwStage(UvwLayout::X1X2Y, UvwSlider::Moving);
    p.uvw.arrAxis[1].vLink = p.uvw.arrAxis[0].vLink;                   // 20261011 ZJH X1、X2 连接点重合：定不出转角
    CHECK(validateStageParam(p, &nBad) == AlignStatus::InvalidArgument);
    CHECK(nBad == 1);
    p = uvwStage(UvwLayout::X1X2Y, UvwSlider::Fixed);
    p.uvw.dMaxDeg = 0.0;                                               // 20261011 ZJH 允许转角 (0, 45]
    CHECK(validateStageParam(p, &nBad) == AlignStatus::InvalidArgument);
    CHECK(nBad == -1);
    p.uvw.dMaxDeg = 46.0;
    CHECK(validateStageParam(p) == AlignStatus::InvalidArgument);
    p = uvwStage(UvwLayout::X1X2Y1Y2, UvwSlider::Fixed);
    p.uvw.dAgreeMm = 0.0;                                              // 20261011 ZJH 四轴门限 (0, 10]
    CHECK(validateStageParam(p) == AlignStatus::InvalidArgument);
    StageParam d;
    d.eKind = StageKind::Dxy;
    d.dxySign.nY = 0;                                                  // 20261011 ZJH θXY 轴向只收 ±1
    CHECK(validateStageParam(d, &nBad) == AlignStatus::InvalidArgument);
    CHECK(nBad == 1);
}

TEST_CASE("Q4-T1 轴数与轴名（数据不翻译）、角度轴") {
    CHECK(stageAxisCount(StageParam{}) == 3);
    CHECK(stageAxisCount(uvwStage(UvwLayout::X1X2Y1Y2, UvwSlider::Fixed)) == 4);
    const StageParam a = uvwStage(UvwLayout::X1X2Y, UvwSlider::Fixed);
    CHECK(stageAxisName(a, 0) == "X1");
    CHECK(stageAxisName(a, 1) == "X2");
    CHECK(stageAxisName(a, 2) == "Y");
    CHECK(stageAxisName(a, 3).empty());
    const StageParam b = uvwStage(UvwLayout::XY1Y2, UvwSlider::Fixed);
    CHECK(stageAxisName(b, 0) == "X");
    CHECK(stageAxisName(b, 1) == "Y1");
    CHECK(stageAxisName(b, 2) == "Y2");
    const StageParam c = uvwStage(UvwLayout::X1X2Y1Y2, UvwSlider::Fixed);
    CHECK(stageAxisName(c, 3) == "Y2");
    StageParam d;
    d.eKind = StageKind::Dxy;
    CHECK(stageAxisName(d, 2) == "θ");
    CHECK(stageAxisIsAngle(d, 2));
    CHECK_FALSE(stageAxisIsAngle(a, 2));
    CHECK(stageAxisName(StageParam{}, 2) == "D");
    CHECK(stageAxisIsAngle(StageParam{}, 2));
    // 20261011 ZJH 缺省连接点照 BV vsUVW.h（XY1Y2 按本库轴序 [X, Y1, Y2]）
    const UvwParam x = uvwDefaultParam(UvwLayout::XY1Y2);
    CHECK(x.arrAxis[0].vLink.dX == 70.0);
    CHECK(x.arrAxis[0].vLink.dY == -78.5);
    CHECK(x.arrAxis[1].vLink.dX == -78.5);
    CHECK(x.arrAxis[2].vLink.dX == 78.5);
    const UvwParam f = uvwDefaultParam(UvwLayout::X1X2Y1Y2);
    CHECK(f.arrAxis[1].vLink.dX == -67.5);
    CHECK(f.arrAxis[3].vLink.dY == -67.5);
}

TEST_CASE("Q4-T1 非法输入：输出空、输入非有限、轴数不对 → InvalidArgument，不写输出") {
    const StageParam p = uvwStage(UvwLayout::X1X2Y, UvwSlider::Fixed);
    CHECK(stageInverse(p, Pose{0.0, 0.0, 0.0}, nullptr) == AlignStatus::InvalidArgument);
    AxisVec axes;
    axes.nCount = 99;
    CHECK(stageInverse(p, Pose{std::nan(""), 0.0, 0.0}, &axes) == AlignStatus::InvalidArgument);
    CHECK(axes.nCount == 99);
    AxisVec two;
    two.nCount = 2;   // 20261011 ZJH 三轴平台给了两根
    Pose back{7.0, 7.0, 7.0};
    CHECK(stageForward(p, two, &back) == AlignStatus::InvalidArgument);
    CHECK(back.dX == 7.0);
    AxisVec nanAxes;
    nanAxes.nCount = 3;
    nanAxes.arrV = {0.0, std::nan(""), 0.0, 0.0};
    CHECK(stageForward(p, nanAxes, &back) == AlignStatus::InvalidArgument);
    CHECK(stageIncrement(p, Pose{}, Pose{}, nullptr) == AlignStatus::InvalidArgument);
}

// ============================================================================
// 20261012 ZJH Q4 整分支评审修正（评审报告 A：A-3 / A-4 / A-9 与覆盖缺口）
// ============================================================================

TEST_CASE("Q4R-A3 允许转角边上：下发的目标经 PLC 1 µm 量化读回，正解仍收（读回留 0.01° 余量）；读回来的位姿算增量用的逆解带同样余量，下发目标照旧严格") {
    const StageParam p = uvwStage(UvwLayout::X1X2Y, UvwSlider::Fixed);   // 20261012 ZJH 允许 ±10°
    AxisVec ax;
    REQUIRE(stageInverse(p, Pose{0.045, -2.775, 9.9999}, &ax) == AlignStatus::Ok);   // 20261012 ZJH 贴着允许转角的目标（评审 A 的例子）
    AxisVec q = ax;   // 20261012 ZJH PLC 写进去再读回来：× 1000 取整
    for (int i = 0; i < q.nCount; ++i) q.arrV[static_cast<std::size_t>(i)] = std::round(q.arrV[static_cast<std::size_t>(i)] * 1000.0) / 1000.0;
    Pose back;
    REQUIRE(stageForward(p, q, &back) == AlignStatus::Ok);   // 20261012 ZJH 原来报 OutOfRange：刚下发的位姿读回来就越界，之后每次读轴都失败
    CHECK(std::fabs(back.dDeg - 9.9999) < 0.002);
    // 20261012 ZJH 逆解：下发目标严格（10.005° 拒）；读回来的位姿带余量（10.005° 收、10.02° 照拒）
    AxisVec tmp;
    CHECK(stageInverse(p, Pose{0.0, 0.0, 10.005}, &tmp) == AlignStatus::OutOfRange);
    CHECK(stageInverse(p, Pose{0.0, 0.0, 10.005}, &tmp, kStageReadSlackDeg) == AlignStatus::Ok);
    CHECK(stageInverse(p, Pose{0.0, 0.0, -10.02}, &tmp, kStageReadSlackDeg) == AlignStatus::OutOfRange);
    // 20261012 ZJH 正解：真转过余量（10.02°）照报 OutOfRange、不写输出（读数用带大余量的逆解造）
    AxisVec far;
    REQUIRE(stageInverse(p, Pose{0.1, 0.2, 10.02}, &far, 1.0) == AlignStatus::Ok);
    Pose sentinel{7.0, 7.0, 7.0};
    CHECK(stageForward(p, far, &sentinel) == AlignStatus::OutOfRange);
    CHECK(sentinel.dX == 7.0);
}

TEST_CASE("Q4R-A4 四轴门限的下限 0.005 mm：设到 PLC 1 µm 量化的量级会随机报读数矛盾——校验拒，0.005 收") {
    StageParam p = uvwStage(UvwLayout::X1X2Y1Y2, UvwSlider::Fixed);
    StageParamIssue e = StageParamIssue::None;
    p.uvw.dAgreeMm = 0.001;
    CHECK(validateStageParam(p, nullptr, &e) == AlignStatus::InvalidArgument);
    CHECK(e == StageParamIssue::AgreeMm);
    p.uvw.dAgreeMm = 0.004;
    CHECK(validateStageParam(p) == AlignStatus::InvalidArgument);
    p.uvw.dAgreeMm = 0.005;
    CHECK(validateStageParam(p) == AlignStatus::Ok);
}

TEST_CASE("Q4R-A9 正解唯一要留余量：转折点要超出允许转角 + max(允许转角, 5°)；同类两连接点相差不到 1 mm 算重合；收下的几何被推过允许转角时不在允许转角里拿镜像根冒充") {
    // 20261012 ZJH X1(50, 10.395)、X2(−50, −10.395) 固定滑块：转折点 12.0°（评审 A 的例子）
    StageParam p = uvw3(UvwLayout::X1X2Y, UvwSlider::Fixed, {50.0, 10.395}, {-50.0, -10.395}, {-57.0, 67.5});
    StageParamIssue e = StageParamIssue::None;
    int nBad = -1;
    p.uvw.dMaxDeg = 10.0;   // 20261012 ZJH 12 ≤ 10 + 10：拒（原来只要 12 > 10 就收）
    CHECK(validateStageParam(p, &nBad, &e) == AlignStatus::InvalidArgument);
    CHECK(e == StageParamIssue::NotUnique);
    CHECK(nBad == 1);
    p.uvw.dMaxDeg = 7.0;    // 20261012 ZJH 12 ≤ 7 + 7：拒
    CHECK(validateStageParam(p) == AlignStatus::InvalidArgument);
    p.uvw.dMaxDeg = 5.0;    // 20261012 ZJH 12 > 5 + 5：收
    REQUIRE(validateStageParam(p) == AlignStatus::Ok);
    // 20261012 ZJH 收下的几何：平台被手动推到 −15°（越过转折点）——正解报 OutOfRange、不写输出（读数用带大余量的逆解造）
    AxisVec pushed;
    REQUIRE(stageInverse(p, Pose{1.0, 4.5, -15.0}, &pushed, 20.0) == AlignStatus::Ok);
    Pose sentinel{7.0, 7.0, 7.0};
    CHECK(stageForward(p, pushed, &sentinel) == AlignStatus::OutOfRange);
    CHECK(sentinel.dX == 7.0);
    // 20261012 ZJH 同类两连接点只差 0.5 mm：转角对读数太不敏感，按重合拒（原来 1e-12 mm 才算重合）
    const StageParam d = uvw3(UvwLayout::X1X2Y, UvwSlider::Fixed, {67.5, -57.0}, {67.5, -56.5}, {-57.0, 67.5});
    CHECK(validateStageParam(d, &nBad, &e) == AlignStatus::InvalidArgument);
    CHECK(e == StageParamIssue::PairDegenerate);
    // 20261012 ZJH BV 缺省几何照旧都收（三构型 × 两种滑块）
    for (UvwLayout l : {UvwLayout::X1X2Y, UvwLayout::XY1Y2, UvwLayout::X1X2Y1Y2}) {
        for (UvwSlider s : {UvwSlider::Fixed, UvwSlider::Moving}) CHECK(validateStageParam(uvwStage(l, s)) == AlignStatus::Ok);
    }
}

TEST_CASE("Q4R-A 覆盖：四轴照 BV 公式独立算的期望值；非对称四轴几何往返与读数矛盾；P = ±Q 的固定滑块（退成一次）；θXY 轴向 sX·sY ≠ sD 往返") {
    // 20261012 ZJH ① 缺省四轴几何 (1.2, −0.7, 0.3)：评审 A 照 BV 公式另写一份算出的四根（固定 / 移动滑块）
    struct Exp4 { UvwSlider e; double arr[4]; };
    const Exp4 arrExp[] = {{UvwSlider::Fixed, {0.898806, 1.493864, 0.408754, 1.003812}}, {UvwSlider::Moving, {0.900625, 1.499375, 0.400625, 0.999375}}};
    for (const Exp4& c : arrExp) {
        AxisVec ax;
        REQUIRE(stageInverse(uvwStage(UvwLayout::X1X2Y1Y2, c.e), Pose{1.2, -0.7, 0.3}, &ax) == AlignStatus::Ok);
        REQUIRE(ax.nCount == 4);
        for (int i = 0; i < 4; ++i) {
            INFO("axis=", i);
            CHECK(std::fabs(ax.arrV[static_cast<std::size_t>(i)] - c.arr[i]) < 1e-6);
        }
    }
    // 20261012 ZJH ② 非对称四轴几何：往返 < 1e-9；Y2 多 0.08 mm 报矛盾、多 0.02 mm 照解
    for (UvwSlider s : {UvwSlider::Fixed, UvwSlider::Moving}) {
        INFO("slider=", static_cast<int>(s));
        StageParam p = uvwStage(UvwLayout::X1X2Y1Y2, s);
        p.uvw.arrAxis[0].vLink = Vec2{70.0, -50.0};
        p.uvw.arrAxis[1].vLink = Vec2{-60.0, 65.0};
        p.uvw.arrAxis[2].vLink = Vec2{50.0, 80.0};
        p.uvw.arrAxis[3].vLink = Vec2{-75.0, -55.0};
        REQUIRE(validateStageParam(p) == AlignStatus::Ok);
        for (const Pose& pose : {Pose{1.2, -0.7, 0.3}, Pose{-2.5, 1.5, -6.0}, Pose{0.4, 3.0, 8.0}}) {
            AxisVec ax;
            REQUIRE(stageInverse(p, pose, &ax) == AlignStatus::Ok);
            Pose back;
            REQUIRE(stageForward(p, ax, &back) == AlignStatus::Ok);
            CHECK(std::fabs(back.dX - pose.dX) < 1e-9);
            CHECK(std::fabs(back.dY - pose.dY) < 1e-9);
            CHECK(std::fabs(back.dDeg - pose.dDeg) < 1e-9);
            AxisVec bad = ax;
            bad.arrV[3] += 0.08;
            CHECK(stageForward(p, bad, &back) == AlignStatus::Inconsistent);
            bad = ax;
            bad.arrV[3] += 0.02;
            CHECK(stageForward(p, bad, &back) == AlignStatus::Ok);
        }
    }
    // 20261012 ZJH ③ P = ±Q 的固定滑块（P² = Q² 退成一次）：评审 A 给的逆解与往返
    struct PQ { Vec2 a0; Vec2 a1; double arr[3]; };
    const PQ arrPq[] = {{Vec2{50.0, 30.0}, Vec2{-50.0, -70.0}, {1.354101240, 0.829126886, 1.005662558}},
                        {Vec2{50.0, -70.0}, Vec2{-50.0, 30.0}, {0.830497680, 1.352730446, 1.005662558}}};
    for (const PQ& c : arrPq) {
        const StageParam p = uvw3(UvwLayout::X1X2Y, UvwSlider::Fixed, c.a0, c.a1, Vec2{-57.0, 67.5});
        REQUIRE(validateStageParam(p) == AlignStatus::Ok);
        AxisVec ax;
        REQUIRE(stageInverse(p, Pose{1.2, -0.7, 0.3}, &ax) == AlignStatus::Ok);
        REQUIRE(ax.nCount == 3);
        for (int i = 0; i < 3; ++i) CHECK(std::fabs(ax.arrV[static_cast<std::size_t>(i)] - c.arr[i]) < 1e-8);
        Pose back;
        REQUIRE(stageForward(p, ax, &back) == AlignStatus::Ok);
        CHECK(std::fabs(back.dX - 1.2) < 1e-9);
        CHECK(std::fabs(back.dY + 0.7) < 1e-9);
        CHECK(std::fabs(back.dDeg - 0.3) < 1e-9);
    }
    // 20261012 ZJH ④ θXY 轴向 (−1, 1, 1)：往返
    StageParam dxy;
    dxy.eKind = StageKind::Dxy;
    dxy.dxySign = AxisSign{-1, 1, 1};
    AxisVec ax;
    REQUIRE(stageInverse(dxy, Pose{3.0, 4.0, 30.0}, &ax) == AlignStatus::Ok);
    Pose back;
    REQUIRE(stageForward(dxy, ax, &back) == AlignStatus::Ok);
    CHECK(back.dX == doctest::Approx(3.0));
    CHECK(back.dY == doctest::Approx(4.0));
    CHECK(back.dDeg == doctest::Approx(30.0));
}
