// 20260912 ZJH A2-T1 亚像素精度评测台。这是 A2 切片的**判据基础设施**，不是某个算子的功能用例：
// 它回答的问题是「这套量测链的定位偏差和重复性到底是多少」，并把答案钉成回归门槛，
// 使得后面任何一次改动（换插值、复用句柄、调参数缺省）都不能在无人察觉的情况下让精度退步。
//
// 判据分两类，全程分开看，不混成一个「精度」数字：
//   · **系统偏差 bias**（量得值减真值的均值）：可以靠标定或补偿消掉，所以门槛相对宽；
//   · **重复性 std**（同一真值多帧的样本标准差）：消不掉，是这条量测链的物理下限，所以它才是
//     「1/N 像素精度」这类指标真正该对应的量。
//
// 真值来自 SyntheticEdge.h 的解析渲染（阶跃 + 高斯 PSF + 像元面积积分），精确已知，
// 不靠另一套算法反推——否则等于拿被测对象给自己打分。渲染细节与成像模型见那个头文件。
//
// 全部门槛都留了余量（实测值的 1.5–3 倍），目的是「退步了要响」而不是「刚好卡在实测值上」——
// 后者会让 HALCON 小版本升级带来的正常抖动变成假红。每条门槛旁边都注了当时的实测值，便于日后对照。
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "SyntheticEdge.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace quartz::testing;
using namespace HalconCpp;

namespace {
std::unique_ptr<ITool> loadTool(ToolRegistry& registry, const QString& strType) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(strType);
}
QVariantMap rect2(double dRow, double dCol, double dPhi, double dLen1, double dLen2) {
    return {{"row", dRow}, {"col", dCol}, {"phi", dPhi}, {"len1", dLen1}, {"len2", dLen2}};
}
// 20260912 ZJH 八个亚像素相位。真值取 200 + 这一列，覆盖「正好落在像素中心」「正好落在像元边界」
// 与两者之间的若干位置——亚像素算法的误差是**相位的周期函数**，只测一个相位测不出东西
constexpr double kPhases[] = {0.0, 0.13, 0.25, 0.37, 0.5, 0.63, 0.75, 0.87};
constexpr int    kNumPhases = 8;
constexpr int    kW = 400, kH = 400;

// 20260912 ZJH 用**卡尺算子**（不是直接调 HALCON）量一条竖边的列坐标：走的是生产路径，
// 连带覆盖参数校验、基准系、结果表这些环节。返回 NaN 表示没量到
double measureEdgeCol(ITool* pTool, ParamSet& ps, const HImage& img, ResultTable& table, ToolContext& ctx) {
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    table.setImage("图像源", "image", img);
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    const QVariantList lst = table.scalar("卡尺.edge1Col");
    return lst.isEmpty() ? std::nan("") : lst[0].toDouble();
}
}   // namespace

// 20260912 ZJH 渲染器自洽：先证明合成图本身是对的，后面所有判据才有意义。
// 三条互相独立：远离边处的灰度等于设定的明暗值；边**正中**的灰度恰好是明暗平均（erf 的奇对称性）；
// 亚像素位移真的体现在像素灰度上（把边挪 0.5 px，边界那一列的灰度必须跟着变，且变化量与解析值相符）
TEST_CASE("亚像素精度 A2: 合成边渲染器自洽（灰度、对称性、亚像素位移可分辨）") {
    const HImage img = renderStepEdge(64, 8, 32.0, true, 0.8, 0.0, 1, 40.0, 220.0);
    HTuple htGray;
    // 远离边的两侧：暗侧 40、亮侧 220（PSF 0.8 px 在 8 px 之外的残余小于 1e-9 灰度）
    HRegion regDark;  regDark.GenRectangle1(0.0, 0.0, 7.0, 20.0);
    HRegion regLight; regLight.GenRectangle1(0.0, 44.0, 7.0, 63.0);
    CHECK(regDark.Intensity(img, &htGray) == doctest::Approx(40.0).epsilon(0.001));
    CHECK(regLight.Intensity(img, &htGray) == doctest::Approx(220.0).epsilon(0.001));
    // 边正中（x0=32.0 恰好是第 32 列的中心）：该列灰度 = (40+220)/2 = 130
    HRegion regMid; regMid.GenRectangle1(0.0, 32.0, 7.0, 32.0);
    CHECK(regMid.Intensity(img, &htGray) == doctest::Approx(130.0).epsilon(0.002));
    // 亚像素位移可分辨：边挪到 32.5（像元边界）后，第 32 列整格都在暗侧之外……
    // 解析值：该像元覆盖 [31.5, 32.5]，边在 32.5，故亮度占比 = ∫ 部分 ≈ erf 的半边积分，
    // 与 32.0 那一档必然不同——这里只要求「确实变了且朝暗的方向」，不钉具体数值
    const HImage imgShift = renderStepEdge(64, 8, 32.5, true, 0.8, 0.0, 1, 40.0, 220.0);
    const double dMid0 = regMid.Intensity(img, &htGray);
    const double dMid1 = regMid.Intensity(imgShift, &htGray);
    CHECK(dMid1 < dMid0 - 20.0);   // 边右移半个像元，这一列必然显著变暗
}

// 20260912 ZJH 卡尺 + 不旋转 ROI：这是最有利的姿态（取样点正好落在像素中心那一列上，插值不起作用）。
// 实测（HALCON 26.05）PSF=0.8 时八相位最大偏差 0.029 px、平均 0.014 px；理想无 PSF 时最大 0.008 px。
// 门槛给到 0.06 px（约实测两倍），退步到「肉眼可见的半像素级」必响
TEST_CASE("亚像素精度 A2: 卡尺不旋转 ROI 的定位偏差优于 1/16 px") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("Caliper"));
    REQUIRE(pTool);
    ResultTable table;
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("卡尺");
    ParamSet ps;
    ps.set("measureRoi", rect2(200, 200, 0.0, 60, 10));
    ps.set("mode", QStringLiteral("pos"));
    ps.set("edgeSelect", QStringLiteral("first"));
    ps.set("sigma", 1.0);
    ps.set("threshold", 30.0);
    ps.set("min", -1e9); ps.set("max", 1e9);
    for (double dPsf : {0.0, 0.8}) {
        std::vector<double> vecErr;
        for (int i = 0; i < kNumPhases; ++i) {
            const double dTrue = 200.0 + kPhases[i];
            const double dGot = measureEdgeCol(pTool.get(), ps, renderStepEdge(kW, kH, dTrue, true, dPsf), table, ctx);
            REQUIRE_FALSE(std::isnan(dGot));
            vecErr.push_back(dGot - dTrue);
        }
        double dMaxAbs = 0.0;
        for (double dE : vecErr) dMaxAbs = std::max(dMaxAbs, std::fabs(dE));
        const BiasStd st = biasStdOf(vecErr);
        INFO("PSF=" << dPsf << " 最大|偏差|=" << dMaxAbs << " bias=" << st.dBias);
        CHECK(dMaxAbs < 0.06);
    }
}

// 20260912 ZJH **本切片最重要的一条**：ROI 一带旋转角，取样点就落在像素之间，插值档位直接决定亚像素精度。
// 实测（HALCON 26.05，phi=0.3 rad、PSF=0.8）八相位的平均 |偏差|：
//   最近邻 0.1199 px（最坏 0.2064）· 双线性 0.0051 px · 双三次 0.0079 px
// 最近邻比双线性差约 23 倍，而它正是 T2 P1 定下的缺省值（理由是"保持老行为"）——位置修正几乎必带旋转，
// 所以现场跑的就是最差那一档。A2-T3 据此把缺省改成双线性（用户 09-12「全做」里已批准这条行为变更）。
// 本用例的三条判据缺一不可：
//   ① 双线性必须优于 0.02 px —— 这是改缺省之后要守住的水平；
//   ② 最近邻必须劣于 0.05 px —— **分辨力自证**。没有这一条，万一哪天三档都退化成同样的差，
//      判据 ① 会先红，但没人知道「插值到底还起不起作用」；
//   ③ 双线性必须明显优于最近邻（至少 3 倍）—— 这才是「换缺省值」这个决定的直接依据。
TEST_CASE("亚像素精度 A2: 旋转 ROI 下双线性插值比最近邻准一个数量级") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("Caliper"));
    REQUIRE(pTool);
    ResultTable table;
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("卡尺");
    ParamSet ps;
    ps.set("measureRoi", rect2(200, 200, 0.3, 60, 10));   // 0.3 rad ≈ 17.2°，非特殊角
    ps.set("mode", QStringLiteral("pos"));
    ps.set("edgeSelect", QStringLiteral("first"));
    ps.set("sigma", 1.0);
    ps.set("threshold", 30.0);
    ps.set("min", -1e9); ps.set("max", 1e9);
    auto meanAbsErr = [&](const char* szInterp) {
        ps.set("interpolation", QString::fromLatin1(szInterp));
        double dSumAbs = 0.0;
        for (int i = 0; i < kNumPhases; ++i) {
            const double dTrue = 200.0 + kPhases[i];
            const double dGot = measureEdgeCol(pTool.get(), ps, renderStepEdge(kW, kH, dTrue, true, 0.8), table, ctx);
            REQUIRE_FALSE(std::isnan(dGot));
            dSumAbs += std::fabs(dGot - dTrue);
        }
        return dSumAbs / kNumPhases;
    };
    const double dNearest = meanAbsErr("nearest_neighbor");
    const double dBilinear = meanAbsErr("bilinear");
    const double dBicubic = meanAbsErr("bicubic");
    INFO("旋转 ROI 平均|偏差| 最近邻=" << dNearest << " 双线性=" << dBilinear << " 双三次=" << dBicubic);
    CHECK(dBilinear < 0.02);                    // ① 双线性要守住的水平（实测 0.0051）
    CHECK(dBicubic < 0.03);                     // 双三次也可用，但实测不如双线性（0.0079）
    CHECK(dNearest > 0.05);                     // ② 分辨力自证：最近邻确实明显更差（实测 0.1199）
    CHECK(dNearest > dBilinear * 3.0);          // ③ 换缺省值这个决定的直接依据（实测约 23 倍）
}

// 20260912 ZJH 噪声下的重复性：同一条边、同一真值，只换噪声种子跑 N 帧，看偏差的**标准差**。
// 这才是「这条量测链能分辨多小的变化」的答案，bias 不是。实测（PSF=0.8、len2=10）：
//   噪声 σ=3 灰度：平滑 σ=1.0 → std 0.0100 px；平滑 σ=2.0 → std 0.0077 px
//   噪声 σ=8 灰度：平滑 σ=1.0 → std 0.0268 px；平滑 σ=2.0 → std 0.0208 px
// 两条结论钉进判据：① σ=3 这档的重复性优于 1/50 px；② 加大平滑 σ 一定能改善重复性
// （现场调参的直接依据：噪声大就把平滑 σ 往上提，代价是分辨不开靠得很近的两条边）
TEST_CASE("亚像素精度 A2: 噪声下的重复性与平滑 σ 的作用") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("Caliper"));
    REQUIRE(pTool);
    ResultTable table;
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("卡尺");
    ParamSet ps;
    ps.set("measureRoi", rect2(200, 200, 0.0, 60, 10));
    ps.set("mode", QStringLiteral("pos"));
    ps.set("edgeSelect", QStringLiteral("first"));
    ps.set("threshold", 30.0);
    ps.set("min", -1e9); ps.set("max", 1e9);
    constexpr double kTrue = 200.37;   // 刻意取一个非特殊相位
    constexpr int kFrames = 24;
    auto repeatability = [&](double dNoise, double dSmooth) {
        ps.set("sigma", dSmooth);
        std::vector<double> vecErr;
        for (unsigned s = 1; s <= kFrames; ++s) {
            const double dGot = measureEdgeCol(pTool.get(), ps, renderStepEdge(kW, kH, kTrue, true, 0.8, dNoise, s), table, ctx);
            if (!std::isnan(dGot)) vecErr.push_back(dGot - kTrue);
        }
        REQUIRE(vecErr.size() >= static_cast<size_t>(kFrames - 2));   // 噪声不该让边"量不到"
        return biasStdOf(vecErr);
    };
    const BiasStd st3s1 = repeatability(3.0, 1.0);
    const BiasStd st3s2 = repeatability(3.0, 2.0);
    const BiasStd st8s1 = repeatability(8.0, 1.0);
    const BiasStd st8s2 = repeatability(8.0, 2.0);
    INFO("σn=3: 平滑1.0 std=" << st3s1.dStd << " 平滑2.0 std=" << st3s2.dStd
         << " | σn=8: 平滑1.0 std=" << st8s1.dStd << " 平滑2.0 std=" << st8s2.dStd);
    CHECK(st3s1.dStd < 0.02);    // ① σn=3 优于 1/50 px（实测 0.0100）
    CHECK(st8s1.dStd < 0.05);    // σn=8 优于 1/20 px（实测 0.0268）
    // ② 加大平滑必定改善重复性——两档噪声下都要成立，这是现场调参建议的依据
    CHECK(st3s2.dStd < st3s1.dStd);
    CHECK(st8s2.dStd < st8s1.dStd);
    // 系统偏差在本姿态下始终很小，且加大平滑也会一并减小（实测 −0.024 → −0.010）
    CHECK(std::fabs(st3s1.dBias) < 0.06);
    CHECK(std::fabs(st3s2.dBias) < std::fabs(st3s1.dBias));
}

// 20260912 ZJH 找圆与拟合直线的**系统偏差**。实测（PSF=0.8、真值圆心 (200.37, 200.61) 半径 60.23）：
//   找圆：圆心偏差 0.005–0.040 px（可接受）；**半径恒偏小约 0.081 px**，与量测点数（30/100）
//         和噪声（0/3/8 灰度）都无关 —— 是系统性的，不是随机误差；直径口径下就是偏小 0.16 px。
//   拟合直线：位置偏小 0.023–0.029 px，同方向但只有一半量级。
// 两者同向（都偏向"物体更小"）指向同一个来源：阶跃边在 PSF 下的强度重心与几何边界之间的固定偏置，
// 在圆上沿整圈累积、在直线上只体现一次。A2-T4 据此判断要不要补偿；本用例先把现状钉住，
// 防止它在后续改动里**变大**而无人察觉。门槛按「不得劣于当前两倍」设，不是按"必须为零"设——
// 后者会在补偿方案落地前一直红，那样的红灯没人会看。
TEST_CASE("亚像素精度 A2: 找圆半径与拟合直线位置的系统偏差（现状钉板）") {
    ToolRegistry registry;
    ResultTable table;
    RunContext rc; rc.pTable = &table;
    QString strErr;

    // ---- 找圆 ----
    {
        std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("FindCircle"));
        REQUIRE(pTool);
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("找圆");
        constexpr double kRow = 200.37, kCol = 200.61, kRad = 60.23;
        ParamSet ps;
        ps.set("circleRoi", QVariantMap{{"row", 200.0}, {"col", 200.0}, {"radius", 60.0}});   // 标称值故意与真值差一点
        ps.set("numMeasures", 60);
        ps.set("threshold", 30.0);
        ps.set("diameterMin", -1e9); ps.set("diameterMax", 1e9);
        REQUIRE(pTool->applyParams(ps, &strErr));
        table.setImage("图像源", "image", renderDisc(kW, kH, kRow, kCol, kRad, 0.8));
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        const double dGotRow = table.scalar("找圆.row")[0].toDouble();
        const double dGotCol = table.scalar("找圆.col")[0].toDouble();
        const double dGotRad = table.scalar("找圆.radius")[0].toDouble();
        REQUIRE_FALSE(std::isnan(dGotRad));
        INFO("找圆 圆心偏差=(" << (dGotRow - kRow) << ", " << (dGotCol - kCol) << ") 半径偏差=" << (dGotRad - kRad));
        CHECK(std::fabs(dGotRow - kRow) < 0.10);   // 圆心（实测 0.006 / 0.021）
        CHECK(std::fabs(dGotCol - kCol) < 0.10);
        // 20260912 ZJH A2-T4：弧-弦修正已落地（缺省开），半径偏差从 −0.082 降到 −0.017 量级。
        // 判据相应收紧到 0.05 px —— 这条门槛只有在修正真的生效时才过得去，所以它同时是「修正没被误删」的看门狗
        CHECK(std::fabs(dGotRad - kRad) < 0.05);
    }

    // ---- 找圆：弧-弦修正的标度律与开关 ----
    // 20260912 ZJH A2-T4 的机理判据。修正量是 L²/(6R) 的**解析式**，不是拟合系数，所以它必须表现出
    // 「随切向半宽 L 平方增长」这条标度律。这里在同一张图上取两个差一倍的 L：
    //   · 关掉修正时，L 大的那一档偏差应当约为 L 小那一档的 4 倍（L² 律）；
    //   · 打开修正后两档都应收进 0.05 px 以内，且 L 大的那一档改善幅度明显更大。
    // 没有这一组判据，「修正」和「凑一个常数」在用例里是分不开的
    {
        std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("FindCircle"));
        REQUIRE(pTool);
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("找圆");
        constexpr double kRow = 200.37, kCol = 200.61, kRad = 60.23;
        table.setImage("图像源", "image", renderDisc(kW, kH, kRow, kCol, kRad, 0.8));
        ParamSet ps;
        ps.set("circleRoi", QVariantMap{{"row", 200.0}, {"col", 200.0}, {"radius", 60.0}});
        ps.set("numMeasures", 60);
        ps.set("threshold", 30.0);
        ps.set("diameterMin", -1e9); ps.set("diameterMax", 1e9);
        auto radiusErr = [&](double dLen2, bool bCorrect) {
            ps.set("measureLength2", dLen2);
            ps.set("arcCorrection", bCorrect);
            QString strErrLocal;
            REQUIRE(pTool->applyParams(ps, &strErrLocal));
            REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
            const double dR = table.scalar("找圆.radius")[0].toDouble();
            REQUIRE_FALSE(std::isnan(dR));
            return dR - kRad;
        };
        const double dRawSmall = radiusErr(4.0, false);
        const double dRawBig   = radiusErr(8.0, false);
        const double dFixSmall = radiusErr(4.0, true);
        const double dFixBig   = radiusErr(8.0, true);
        INFO("弧弦修正 L=4 原始=" << dRawSmall << " 修正后=" << dFixSmall
             << " | L=8 原始=" << dRawBig << " 修正后=" << dFixBig);
        // 关修正：两档都偏小，且大 L 那一档明显更差（L² 律 ⇒ 约 4 倍）
        CHECK(dRawSmall < 0.0);
        CHECK(dRawBig < 0.0);
        CHECK(std::fabs(dRawBig) > std::fabs(dRawSmall) * 2.5);
        // 开修正：两档都收进 0.05 px，且大 L 那一档的绝对改善更大
        CHECK(std::fabs(dFixSmall) < 0.05);
        CHECK(std::fabs(dFixBig) < 0.05);
        CHECK((std::fabs(dRawBig) - std::fabs(dFixBig)) > (std::fabs(dRawSmall) - std::fabs(dFixSmall)));
    }

    // ---- 拟合直线 ----
    {
        std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("FitLine"));
        REQUIRE(pTool);
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("拟合线");
        constexpr double kEdgeRow = 200.37;
        ParamSet ps;
        ps.set("lineRoi", QVariantMap{{"row", 200.0}, {"col", 200.0}, {"phi", 0.0}, {"len1", 120.0}, {"len2", 20.0}});
        ps.set("numMeasures", 30);
        ps.set("threshold", 30.0);
        ps.set("angleRef", 0.0); ps.set("angleTol", 1e9);
        REQUIRE(pTool->applyParams(ps, &strErr));
        table.setImage("图像源", "image", renderStepEdge(kW, kH, kEdgeRow, false, 0.8));   // 水平边
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        const double dR1 = table.scalar("拟合线.row1")[0].toDouble();
        const double dR2 = table.scalar("拟合线.row2")[0].toDouble();
        REQUIRE_FALSE(std::isnan(dR1));
        const double dGotRow = 0.5 * (dR1 + dR2);
        const double dPhiDeg = table.scalar("拟合线.phi")[0].toDouble();
        INFO("拟合直线 行偏差=" << (dGotRow - kEdgeRow) << " 角度=" << dPhiDeg);
        CHECK(std::fabs(dGotRow - kEdgeRow) < 0.10);   // 实测 −0.029
        CHECK(std::fabs(dPhiDeg) < 0.02);              // 水平边：角度应当是 0（实测 0.00000°）
    }
}
