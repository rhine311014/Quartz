// 20261012 ZJH Q5 easyTouch 取样与一键调优的算法用例（设计 docs/superpowers/specs/2026-10-12-quartz-q5-easytouch-design.md §1、§5）。
// 合成图用 SyntheticEdge.h 的解析渲染（erf 台阶 + 高斯 PSF + 像元面积积分），边的位置是精确已知的实数；固定种子加噪
#include <doctest/doctest.h>
#include "SyntheticEdge.h"   // renderStepEdge / renderDisc / stepBlurAt
#include "TouchSample.h"     // 被测
#include "BaseTransform.h"   // 20261012 ZJH Q5 评审 A-5：ROI 参考系换算对照工具运行时的像素口径
#include <HalconCpp.h>
#include <QVariantMap>
#include <cmath>
#include <random>
#include <utility>
#include <vector>

using namespace quartz::vision::touch;

namespace {

// 20261012 ZJH 竖直暗条（亮底 dHi、条 dLo）：每条 [a, b]（列，实数），PSF 与像元积分同 renderStepEdge
HalconCpp::HImage renderBars(int nW, int nH, const std::vector<std::pair<double, double>>& vecBars, double dNoise = 1.5, unsigned nSeed = 3,
                             double dLo = 40.0, double dHi = 220.0, double dPsf = 0.8) {
    constexpr int nSub = 16;
    std::vector<double> vecLut(static_cast<std::size_t>(nW));
    for (int k = 0; k < nW; ++k) {
        double dSum = 0.0;
        for (int i = 0; i < nSub; ++i) {
            const double dX = k + (i + 0.5) / nSub - 0.5;   // 20261012 ZJH 像元内子采样
            double dIn = 0.0;                               // 20261012 ZJH 落在暗条里的占比
            for (const auto& b : vecBars) dIn += quartz::testing::stepBlurAt(dX, b.first, dPsf) - quartz::testing::stepBlurAt(dX, b.second, dPsf);
            dSum += dHi - (dHi - dLo) * dIn;
        }
        vecLut[static_cast<std::size_t>(k)] = dSum / nSub;
    }
    std::vector<unsigned char> vecBuf(static_cast<std::size_t>(nW) * static_cast<std::size_t>(nH));
    std::mt19937 rng(nSeed);
    std::normal_distribution<double> nd(0.0, dNoise > 0.0 ? dNoise : 1.0);
    for (int r = 0; r < nH; ++r) {
        for (int c = 0; c < nW; ++c) {
            double dV = vecLut[static_cast<std::size_t>(c)];
            if (dNoise > 0.0) dV += nd(rng);
            vecBuf[static_cast<std::size_t>(r) * static_cast<std::size_t>(nW) + static_cast<std::size_t>(c)] =
                static_cast<unsigned char>(std::clamp<long>(std::lround(dV), 0L, 255L));
        }
    }
    return HalconCpp::HImage("byte", nW, nH, vecBuf.data());
}

// 20261012 ZJH 取样选项：卡尺模式、拾取半径 6、σ 1
TouchOptions caliperOpt(const char* szMode) {
    TouchOptions o;
    o.strCaliperMode = QString::fromLatin1(szMode);
    o.dPickRadiusPx = 6.0;
    o.dSigma = 1.0;
    return o;
}

double rv(const QVariantMap& m, const char* szKey) { return m.value(QString::fromLatin1(szKey)).toDouble(); }   // 20261012 ZJH 取数

}   // namespace

TEST_CASE("Q5-T1 类别：Caliper / FindCircle / FitLine 认得出、别的工具不支持；反查回类型 id") {
    CHECK(touchToolOf(QStringLiteral("Caliper")) == TouchTool::Caliper);
    CHECK(touchToolOf(QStringLiteral("FindCircle")) == TouchTool::Circle);
    CHECK(touchToolOf(QStringLiteral("FitLine")) == TouchTool::Line);
    CHECK(touchToolOf(QStringLiteral("Gray")) == TouchTool::None);   // 20261021 ZJH Q16b：斑点能取样了，换一个仍不支持的（浓淡检测）
    CHECK(touchToolType(TouchTool::Circle) == QStringLiteral("FindCircle"));
    CHECK(touchToolType(TouchTool::None).isEmpty());
}

TEST_CASE("Q5-T1 卡尺单边：光标停在边上 → 量测方向垂直于边、指向亮侧（暗→亮，transition = positive）、中心在边上、阈值落在噪声与幅值之间") {
    // 20261012 ZJH ① 竖直边 x0 = 100.3，右边亮：方向 = +列（φ ≈ 0）
    const HalconCpp::HImage img = quartz::testing::renderStepEdge(200, 200, 100.3, true, 0.8, 2.0, 7);
    TouchProposal p = touchPropose(img, TouchTool::Caliper, 100.0, 101.0, caliperOpt("pos"));
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(p.strRoiKey == QStringLiteral("measureRoi"));
    CHECK(std::fabs(rv(p.roi, "col") - 100.3) < 0.15);
    CHECK(std::fabs(rv(p.roi, "row") - 100.0) <= 6.5);
    CHECK(std::cos(rv(p.roi, "phi")) > 0.995);
    // 20261012 ZJH Q5 评审 A-2：单边框半长不再跟拾取半径走，罩住边与平滑核就够（max(8, 4σ + 4)），原断言「≥ 10」改为新口径
    CHECK(rv(p.roi, "len1") >= 8.0);
    CHECK(rv(p.roi, "len1") <= 20.0);
    CHECK(rv(p.roi, "len2") >= 2.0);
    CHECK(p.params.value(QStringLiteral("transition")).toString() == QStringLiteral("positive"));
    const double dThr = rv(p.params, "threshold");
    INFO("threshold=", dThr, " contrast=", p.dContrast);
    CHECK(dThr >= 10.0);
    CHECK(dThr < p.dContrast);
    CHECK(p.nPolarity == 1);
    CHECK(p.vecPreview.size() >= 2);   // 20261012 ZJH 量测框 + 边
    CHECK_FALSE(p.strSummary.isEmpty());
    // 20261012 ZJH ② 左边亮：方向 = −列（φ ≈ π）
    const HalconCpp::HImage imgL = quartz::testing::renderStepEdge(200, 200, 100.3, true, 0.8, 2.0, 7, 220.0, 40.0);
    p = touchPropose(imgL, TouchTool::Caliper, 100.0, 100.0, caliperOpt("pos"));
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(std::cos(rv(p.roi, "phi")) < -0.995);
    CHECK(std::fabs(rv(p.roi, "col") - 100.3) < 0.15);
    // 20261012 ZJH ③ 水平边 y0 = 100.3，下面亮：方向 = +行，rect2 主轴 (−sinφ, cosφ) = (1, 0) → φ ≈ −π/2
    const HalconCpp::HImage imgH = quartz::testing::renderStepEdge(200, 200, 100.3, false, 0.8, 2.0, 9);
    p = touchPropose(imgH, TouchTool::Caliper, 101.0, 80.0, caliperOpt("pos"));
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(std::sin(rv(p.roi, "phi")) < -0.995);
    CHECK(std::fabs(rv(p.roi, "row") - 100.3) < 0.15);
}

TEST_CASE("Q5-T1 卡尺边对：光标在边的哪一侧就往哪一侧找对边——暗条里找到暗条另一边（中间暗、negative），亮缝里找到隔壁暗条的边（中间亮、positive）；外侧没有对边说原因") {
    // 20261012 ZJH 两条暗条：[30.2, 50.6] 与 [80.4, 120.7]（亮底 220、条 40）
    const HalconCpp::HImage img = renderBars(200, 200, {{30.2, 50.6}, {80.4, 120.7}});
    // 20261012 ZJH ① 光标在右边那条暗条里、靠它的左边缘（列 82）：对边是 120.7，宽 40.3，方向 +列
    TouchProposal p = touchPropose(img, TouchTool::Caliper, 100.0, 82.0, caliperOpt("pairs"));
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(p.params.value(QStringLiteral("transition")).toString() == QStringLiteral("negative"));
    CHECK(p.nPolarity == -1);
    CHECK(std::cos(rv(p.roi, "phi")) > 0.99);
    CHECK(std::fabs(rv(p.roi, "col") - 100.55) < 0.2);
    CHECK(rv(p.roi, "len1") > 20.15);   // 20261012 ZJH 半宽 + 余量：两条边都在框里
    CHECK(p.vecPreview.size() >= 3);    // 20261012 ZJH 量测框 + 两条边
    INFO(p.strSummary.toStdString());
    CHECK(p.strSummary.contains(QStringLiteral("40.")));
    // 20261012 ZJH ② 光标在两条暗条之间的亮缝里、靠右边暗条（列 78）：往左找到 50.6，量的是亮缝（宽 29.8），方向 −列
    p = touchPropose(img, TouchTool::Caliper, 100.0, 78.0, caliperOpt("pairs"));
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(p.params.value(QStringLiteral("transition")).toString() == QStringLiteral("positive"));
    CHECK(p.nPolarity == 1);
    CHECK(std::cos(rv(p.roi, "phi")) < -0.99);
    CHECK(std::fabs(rv(p.roi, "col") - 65.5) < 0.2);
    // 20261012 ZJH ③ 光标在左边暗条的外侧（列 25）：往外找到图边都没有对边——说原因
    p = touchPropose(img, TouchTool::Caliper, 100.0, 25.0, caliperOpt("pairs"));
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("成对")));
}

TEST_CASE("Q5-T1 卡尺：光标附近没有边、光标在图外、没有图、不支持的工具——都说原因不崩；贴着图边的边照样能取") {
    // 20261012 ZJH 平场 + 噪声：没有边
    const HalconCpp::HImage flat = quartz::testing::renderStepEdge(200, 200, 1000.0, true, 0.8, 2.0, 5, 128.0, 128.0);
    TouchProposal p = touchPropose(flat, TouchTool::Caliper, 100.0, 100.0, caliperOpt("pos"));
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("没有边")));
    p = touchPropose(flat, TouchTool::Caliper, -20.0, 50.0, caliperOpt("pos"));
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("图外")));
    p = touchPropose(HalconCpp::HImage(), TouchTool::Caliper, 10.0, 10.0, caliperOpt("pos"));
    CHECK_FALSE(p.bOk);
    p = touchPropose(flat, TouchTool::None, 10.0, 10.0, caliperOpt("pos"));
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("不支持")));
    // 20261012 ZJH 边在列 4.3（离左图边 4 px），光标在列 3：取得到、中心在边上
    const HalconCpp::HImage imgNear = quartz::testing::renderStepEdge(200, 200, 4.3, true, 0.8, 1.0, 11);
    p = touchPropose(imgNear, TouchTool::Caliper, 100.0, 3.0, caliperOpt("pos"));
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(std::fabs(rv(p.roi, "col") - 4.3) < 0.2);
}

TEST_CASE("Q5-T1 卡尺预检：σ 超过量测半长的一半、阈值越界、边极性不认识、单边配「最强」档——都拒并说原因；合法的收") {
    const QVariantMap roiOk{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 100.0}, {QStringLiteral("phi"), 0.0}, {QStringLiteral("len1"), 16.0}, {QStringLiteral("len2"), 5.0}};
    const QVariantMap cur{{QStringLiteral("sigma"), 1.0}, {QStringLiteral("mode"), QStringLiteral("pos")}};
    QString strWhy;
    CHECK(touchValidate(TouchTool::Caliper, roiOk, {{QStringLiteral("threshold"), 20.0}, {QStringLiteral("transition"), QStringLiteral("positive")}}, cur, &strWhy));
    QVariantMap roiShort = roiOk;
    roiShort.insert(QStringLiteral("len1"), 1.5);
    CHECK_FALSE(touchValidate(TouchTool::Caliper, roiShort, {}, cur, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("σ")));
    CHECK_FALSE(touchValidate(TouchTool::Caliper, roiOk, {{QStringLiteral("threshold"), 300.0}}, cur, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("阈值")));
    CHECK_FALSE(touchValidate(TouchTool::Caliper, roiOk, {{QStringLiteral("transition"), QStringLiteral("bogus")}}, cur, &strWhy));
    CHECK_FALSE(touchValidate(TouchTool::Caliper, roiOk, {{QStringLiteral("transition"), QStringLiteral("positive_strongest")}}, cur, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("单边")));
    QVariantMap roiBad = roiOk;
    roiBad.insert(QStringLiteral("len2"), -1.0);
    CHECK_FALSE(touchValidate(TouchTool::Caliper, roiBad, {}, cur, &strWhy));
}

// ============================================================================
// 20261012 ZJH Q5-T2 找圆与拟合直线
// ============================================================================

namespace {

// 20261012 ZJH 找圆的取样选项
TouchOptions circleOpt() {
    TouchOptions o;
    o.dPickRadiusPx = 6.0;
    o.dSearchHalfPx = 160.0;
    o.dSigma = 1.0;
    return o;
}

// 20261012 ZJH 一条斜直线台阶边（过点 (dR0, dC0)、方向角 dDeg：沿边方向 (−sin, cos)（行、列）），法向左侧亮。逐像素 4×4 子采样 + PSF
HalconCpp::HImage renderSlantEdge(int nW, int nH, double dR0, double dC0, double dDeg, double dNoise = 1.5, unsigned nSeed = 13,
                                  double dLo = 40.0, double dHi = 220.0, double dPsf = 0.8) {
    constexpr int nSub = 4;
    const double dA = dDeg * 3.14159265358979323846 / 180.0;
    const double dNr = -std::cos(dA), dNc = -std::sin(dA);   // 20261012 ZJH 法向（行、列）：沿边方向 (−sin, cos) 左转 90°
    std::vector<unsigned char> vecBuf(static_cast<std::size_t>(nW) * static_cast<std::size_t>(nH));
    std::mt19937 rng(nSeed);
    std::normal_distribution<double> nd(0.0, dNoise > 0.0 ? dNoise : 1.0);
    for (int r = 0; r < nH; ++r) {
        for (int c = 0; c < nW; ++c) {
            double dSum = 0.0;
            for (int i = 0; i < nSub; ++i) {
                for (int j = 0; j < nSub; ++j) {
                    const double dRr = r + (i + 0.5) / nSub - 0.5, dCc = c + (j + 0.5) / nSub - 0.5;
                    const double dS = (dRr - dR0) * dNr + (dCc - dC0) * dNc;   // 20261012 ZJH 到边的带符号距离（法向为正）
                    dSum += quartz::testing::stepBlurAt(dS, 0.0, dPsf);
                }
            }
            double dV = dLo + (dHi - dLo) * dSum / (nSub * nSub);
            if (dNoise > 0.0) dV += nd(rng);
            vecBuf[static_cast<std::size_t>(r) * static_cast<std::size_t>(nW) + static_cast<std::size_t>(c)] =
                static_cast<unsigned char>(std::clamp<long>(std::lround(dV), 0L, 255L));
        }
    }
    return HalconCpp::HImage("byte", nW, nH, vecBuf.data());
}

}   // namespace

TEST_CASE("Q5-T2 找圆：光标停在圆周上 → 圆心半径与真值差 < 0.3 px、整圆完整性 > 0.9；暗盘亮底与亮盘暗底的极性相反；缺一角的圆完整性跟着降") {
    // 20261012 ZJH ① 亮盘暗底：圆心 (150.3, 160.7)、R 60.4
    const HalconCpp::HImage imgB = quartz::testing::renderDisc(320, 300, 150.3, 160.7, 60.4, 0.8, 1.5, 5);
    TouchProposal p = touchPropose(imgB, TouchTool::Circle, 150.3, 160.7 + 60.4 + 0.5, circleOpt());   // 20261012 ZJH 光标在右侧圆周上
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(p.strRoiKey == QStringLiteral("circleRoi"));
    CHECK(std::fabs(rv(p.roi, "row") - 150.3) < 0.3);
    CHECK(std::fabs(rv(p.roi, "col") - 160.7) < 0.3);
    CHECK(std::fabs(rv(p.roi, "radius") - 60.4) < 0.3);
    CHECK(p.dCompleteness > 0.9);
    const QString strTrBright = p.params.value(QStringLiteral("transition")).toString();
    CHECK((strTrBright == QStringLiteral("positive") || strTrBright == QStringLiteral("negative")));
    CHECK(rv(p.params, "measureLength1") >= 5.0);
    CHECK(rv(p.params, "minScore") > 0.2);
    CHECK(rv(p.params, "threshold") >= 5.0);
    CHECK_FALSE(p.vecPreview.isEmpty());
    // 20261012 ZJH ② 暗盘亮底：极性与亮盘相反
    const HalconCpp::HImage imgD = quartz::testing::renderDisc(320, 300, 150.3, 160.7, 60.4, 0.8, 1.5, 6, 220.0, 40.0);
    p = touchPropose(imgD, TouchTool::Circle, 150.3 - 60.4 - 0.3, 160.7, circleOpt());   // 20261012 ZJH 光标在上方圆周上
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(std::fabs(rv(p.roi, "radius") - 60.4) < 0.3);
    const QString strTrDark = p.params.value(QStringLiteral("transition")).toString();
    CHECK((strTrDark == QStringLiteral("positive") || strTrDark == QStringLiteral("negative")));
    CHECK(strTrDark != strTrBright);
    CHECK(p.nPolarity == -1);   // 20261012 ZJH 暗盘
    // 20261012 ZJH ③ 圆被一个方块盖掉右上四分之一：完整性 0.6–0.85，圆照样定得出
    HalconCpp::HImage imgCut = imgB;
    HalconCpp::HRegion hoCover;
    hoCover.GenRectangle1(0.0, 160.7, 150.3, 319.0);
    imgCut = imgCut.PaintRegion(hoCover, 40.0, "fill");
    p = touchPropose(imgCut, TouchTool::Circle, 150.3 + 60.4 * 0.7071, 160.7 - 60.4 * 0.7071, circleOpt());   // 20261012 ZJH 光标在左下圆周上
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(std::fabs(rv(p.roi, "radius") - 60.4) < 0.5);
    CHECK(p.dCompleteness > 0.6);
    CHECK(p.dCompleteness < 0.85);
}

TEST_CASE("Q5-T2 找圆：光标停在直线边上（不像圆弧）、附近没有边——说原因") {
    const HalconCpp::HImage img = quartz::testing::renderStepEdge(200, 200, 100.3, true, 0.8, 1.5, 7);
    TouchProposal p = touchPropose(img, TouchTool::Circle, 100.0, 100.5, circleOpt());
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("圆弧")));
    const HalconCpp::HImage flat = quartz::testing::renderStepEdge(200, 200, 1000.0, true, 0.8, 2.0, 5, 128.0, 128.0);
    p = touchPropose(flat, TouchTool::Circle, 100.0, 100.0, circleOpt());
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("没有边")));
}

TEST_CASE("Q5-T2 拟合直线：光标停在斜边上 → 线段沿边（角度差 < 0.3°）、过真值线（中心到线距离 < 0.3 px）、长度覆盖可见的边；两段共线接起来；光标停在圆上说原因") {
    // 20261012 ZJH ① 斜边：过 (150, 160)、方向 20°（沿边 (−sin20°, cos20°)），左侧亮
    const HalconCpp::HImage img = renderSlantEdge(320, 300, 150.0, 160.0, 20.0);
    TouchOptions o = circleOpt();
    TouchProposal p = touchPropose(img, TouchTool::Line, 150.0, 160.0, o);
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(p.strRoiKey == QStringLiteral("lineRoi"));
    const double dPhi = rv(p.roi, "phi");
    const double dDiff = std::fabs(std::remainder(dPhi - 20.0 * 3.14159265358979323846 / 180.0, 3.14159265358979323846));   // 20261012 ZJH 方向差（线不分正反）
    CHECK(dDiff < 0.3 * 3.14159265358979323846 / 180.0);
    const double dA = 20.0 * 3.14159265358979323846 / 180.0;
    const double dNr = -std::cos(dA), dNc = -std::sin(dA);   // 20261012 ZJH 真值线的法向
    CHECK(std::fabs((rv(p.roi, "row") - 150.0) * dNr + (rv(p.roi, "col") - 160.0) * dNc) < 0.3);
    CHECK(rv(p.roi, "len1") > 60.0);   // 20261012 ZJH 窗口内可见的边很长
    CHECK(rv(p.roi, "len2") >= 5.0);
    const QString strTr = p.params.value(QStringLiteral("transition")).toString();
    CHECK((strTr == QStringLiteral("positive") || strTr == QStringLiteral("negative")));
    CHECK(rv(p.params, "minScore") > 0.2);
    // 20261012 ZJH ② 光标停在圆周上：不像直线
    const HalconCpp::HImage imgC = quartz::testing::renderDisc(200, 200, 100.0, 100.0, 30.0, 0.8, 1.5, 5);
    p = touchPropose(imgC, TouchTool::Line, 100.0, 130.4, o);
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("直线")));
}

TEST_CASE("Q5-T2 找圆 / 拟合直线预检：ROI 尺寸、σ 超过量测半长一半、minScore 越界、边极性不认识——都拒") {
    QString strWhy;
    const QVariantMap circle{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 100.0}, {QStringLiteral("radius"), 40.0}};
    const QVariantMap cur{{QStringLiteral("sigma"), 1.0}, {QStringLiteral("measureLength1"), 20.0}};
    CHECK(touchValidate(TouchTool::Circle, circle, {{QStringLiteral("threshold"), 20.0}, {QStringLiteral("transition"), QStringLiteral("negative")}}, cur, &strWhy));
    CHECK_FALSE(touchValidate(TouchTool::Circle, {{QStringLiteral("row"), 1.0}, {QStringLiteral("col"), 1.0}, {QStringLiteral("radius"), -3.0}}, {}, cur, &strWhy));
    CHECK_FALSE(touchValidate(TouchTool::Circle, circle, {{QStringLiteral("measureLength1"), 1.5}}, cur, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("σ")));
    CHECK_FALSE(touchValidate(TouchTool::Circle, circle, {{QStringLiteral("minScore"), 1.5}}, cur, &strWhy));
    CHECK_FALSE(touchValidate(TouchTool::Circle, circle, {{QStringLiteral("transition"), QStringLiteral("all_strongest")}}, cur, &strWhy));
    const QVariantMap line{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 100.0}, {QStringLiteral("phi"), 0.3}, {QStringLiteral("len1"), 60.0}, {QStringLiteral("len2"), 1.5}};
    CHECK_FALSE(touchValidate(TouchTool::Line, line, {}, {{QStringLiteral("sigma"), 1.0}}, &strWhy));   // 20261012 ZJH σ 1 > 0.5 × 搜索半宽 1.5
    CHECK(strWhy.contains(QStringLiteral("σ")));
    QVariantMap lineOk = line;
    lineOk.insert(QStringLiteral("len2"), 10.0);
    CHECK(touchValidate(TouchTool::Line, lineOk, {{QStringLiteral("minScore"), 0.6}}, {{QStringLiteral("sigma"), 1.0}}, &strWhy));
}

TEST_CASE("Q5-T2 找圆·大圆：局部窗口里只看得到一小段弧（R = 280）——第二遍收全圆的弧段精估，圆心半径与真值差 < 0.3 px") {
    const HalconCpp::HImage img = quartz::testing::renderDisc(700, 680, 340.3, 350.7, 280.4, 0.8, 3.0, 19);
    TouchOptions o;
    o.dPickRadiusPx = 6.0;
    o.dSearchHalfPx = 160.0;   // 20261012 ZJH 第一遍窗口半宽 80：只看得到约 9% 的圆周
    const TouchProposal p = touchPropose(img, TouchTool::Circle, 340.3, 350.7 + 280.4 + 0.4, o);
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    INFO("row=", rv(p.roi, "row"), " col=", rv(p.roi, "col"), " r=", rv(p.roi, "radius"));
    CHECK(std::fabs(rv(p.roi, "row") - 340.3) < 0.3);
    CHECK(std::fabs(rv(p.roi, "col") - 350.7) < 0.3);
    CHECK(std::fabs(rv(p.roi, "radius") - 280.4) < 0.3);
}

// ============================================================================
// 20261012 ZJH Q5-T3 一键调优
// ============================================================================

namespace {

// 20261012 ZJH 台阶：40 | 70（弱上升沿 90.2）| 220（强上升沿 100.3）——单边「首条」会先量到弱边
HalconCpp::HImage staircase() {
    constexpr int nW = 200, nH = 200, nSub = 16;
    std::vector<double> vecLut(nW);
    for (int k = 0; k < nW; ++k) {
        double dSum = 0.0;
        for (int i = 0; i < nSub; ++i) {
            const double dX = k + (i + 0.5) / nSub - 0.5;
            dSum += 40.0 + 30.0 * quartz::testing::stepBlurAt(dX, 90.2, 0.8) + 150.0 * quartz::testing::stepBlurAt(dX, 100.3, 0.8);
        }
        vecLut[static_cast<std::size_t>(k)] = dSum / nSub;
    }
    std::vector<unsigned char> vecBuf(static_cast<std::size_t>(nW * nH));
    std::mt19937 rng(23);
    std::normal_distribution<double> nd(0.0, 1.0);
    for (int r = 0; r < nH; ++r) {
        for (int c = 0; c < nW; ++c) {
            vecBuf[static_cast<std::size_t>(r * nW + c)] = static_cast<unsigned char>(std::clamp<long>(std::lround(vecLut[static_cast<std::size_t>(c)] + nd(rng)), 0L, 255L));
        }
    }
    return HalconCpp::HImage("byte", nW, nH, vecBuf.data());
}

QVariantMap rect2(double dRow, double dCol, double dPhi, double dLen1, double dLen2) {
    return {{QStringLiteral("row"), dRow}, {QStringLiteral("col"), dCol}, {QStringLiteral("phi"), dPhi}, {QStringLiteral("len1"), dLen1}, {QStringLiteral("len2"), dLen2}};
}

}   // namespace

TEST_CASE("Q5-T3 一键调优·卡尺单边：阈值偏高调下来、极性从全部改成暗→亮、阈值压过前面的同极性弱边；调过之后再调说已是合适的值") {
    const HalconCpp::HImage img = staircase();
    const QVariantMap roi = rect2(100.0, 95.0, 0.0, 15.0, 5.0);   // 20261012 ZJH 框住弱边 90.2 与强边 100.3
    QVariantMap cur{{QStringLiteral("measureRoi"), roi}, {QStringLiteral("mode"), QStringLiteral("pos")}, {QStringLiteral("threshold"), 200.0},
                    {QStringLiteral("transition"), QStringLiteral("all")}, {QStringLiteral("sigma"), 1.0}};
    TouchProposal p = touchTune(img, TouchTool::Caliper, QVariantMap(), cur);
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(p.strRoiKey.isEmpty());   // 20261012 ZJH 一键调优不改 ROI
    REQUIRE(p.params.contains(QStringLiteral("threshold")));
    const double dThr = rv(p.params, "threshold");
    INFO("threshold=", dThr, " contrast=", p.dContrast, " summary=", p.strSummary.toStdString());
    CHECK(dThr > 30.0);            // 20261012 ZJH 压过弱边（measure_pos 幅值约等于台阶高度 30；Q5 评审 A-11 订正原注释「约 9」）
    CHECK(dThr < p.dContrast);     // 20261012 ZJH 强边（幅值约 150）量得到
    CHECK(p.params.value(QStringLiteral("transition")).toString() == QStringLiteral("positive"));
    CHECK(p.strSummary.contains(QStringLiteral("→")));
    // 20261012 ZJH 写进去再调一次：没有要改的
    for (auto it = p.params.cbegin(); it != p.params.cend(); ++it) cur.insert(it.key(), it.value());
    const TouchProposal p2 = touchTune(img, TouchTool::Caliper, QVariantMap(), cur);
    REQUIRE_MESSAGE(p2.bOk, p2.strWhy.toStdString());
    CHECK(p2.params.isEmpty());
    CHECK(p2.strSummary.contains(QStringLiteral("已是")));
}

TEST_CASE("Q5-T3 一键调优·卡尺边对：暗条两边——极性取第一条边的号（亮→暗 = negative）、阈值约对比度一半") {
    const HalconCpp::HImage img = renderBars(200, 200, {{80.4, 120.7}});
    const QVariantMap cur{{QStringLiteral("measureRoi"), rect2(100.0, 100.55, 0.0, 28.0, 5.0)}, {QStringLiteral("mode"), QStringLiteral("pairs")},
                          {QStringLiteral("threshold"), 200.0}, {QStringLiteral("transition"), QStringLiteral("all")}};
    const TouchProposal p = touchTune(img, TouchTool::Caliper, QVariantMap(), cur);
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(p.params.value(QStringLiteral("transition")).toString() == QStringLiteral("negative"));
    const double dThr = rv(p.params, "threshold");
    CHECK(dThr > 0.3 * p.dContrast);
    CHECK(dThr < 0.7 * p.dContrast);
}

TEST_CASE("Q5-T3 一键调优·找圆 / 拟合直线：阈值偏高调下来、极性定下来、最小分数按有边的量测框占比定") {
    // 20261012 ZJH 亮盘：由内向外亮→暗 = negative
    const HalconCpp::HImage imgDisc = quartz::testing::renderDisc(320, 300, 150.3, 160.7, 60.4, 0.8, 1.5, 5);
    const QVariantMap curC{{QStringLiteral("circleRoi"), QVariantMap{{QStringLiteral("row"), 150.3}, {QStringLiteral("col"), 160.7}, {QStringLiteral("radius"), 60.4}}},
                           {QStringLiteral("threshold"), 200.0}, {QStringLiteral("transition"), QStringLiteral("all")}, {QStringLiteral("minScore"), 0.5}};
    TouchProposal p = touchTune(imgDisc, TouchTool::Circle, QVariantMap(), curC);
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(p.params.value(QStringLiteral("transition")).toString() == QStringLiteral("negative"));
    CHECK(rv(p.params, "threshold") < 0.7 * p.dContrast);
    CHECK(rv(p.params, "minScore") == doctest::Approx(0.7).epsilon(0.02));   // 20261012 ZJH 整圆：0.7 × 1
    CHECK(p.dCompleteness > 0.95);
    // 20261012 ZJH 斜边（左侧亮）：工具的量测方向在起点→终点的右侧 → 亮→暗 = negative
    const HalconCpp::HImage imgLine = renderSlantEdge(320, 300, 150.0, 160.0, 20.0);
    const QVariantMap curL{{QStringLiteral("lineRoi"), rect2(150.0, 160.0, 20.0 * 3.14159265358979323846 / 180.0, 80.0, 10.0)},
                           {QStringLiteral("threshold"), 250.0}, {QStringLiteral("transition"), QStringLiteral("all")}};
    p = touchTune(imgLine, TouchTool::Line, QVariantMap(), curL);
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(p.params.value(QStringLiteral("transition")).toString() == QStringLiteral("negative"));
    CHECK(rv(p.params, "threshold") < 0.7 * p.dContrast);
}

TEST_CASE("Q5-T3 一键调优：框里量不到边 / 边太弱——不改并说原因；没有图、不支持的工具说原因") {
    const HalconCpp::HImage flat = quartz::testing::renderStepEdge(200, 200, 1000.0, true, 0.8, 0.0, 5, 128.0, 128.0);   // 20261012 ZJH 平场、不加噪
    const QVariantMap cur{{QStringLiteral("measureRoi"), rect2(100.0, 100.0, 0.0, 20.0, 5.0)}, {QStringLiteral("mode"), QStringLiteral("pos")}};
    TouchProposal p = touchTune(flat, TouchTool::Caliper, QVariantMap(), cur);
    CHECK_FALSE(p.bOk);
    CHECK((p.strWhy.contains(QStringLiteral("量不到边")) || p.strWhy.contains(QStringLiteral("太弱"))));
    const HalconCpp::HImage noisy = quartz::testing::renderStepEdge(200, 200, 1000.0, true, 0.8, 4.0, 5, 128.0, 128.0);   // 20261012 ZJH 只有噪声
    p = touchTune(noisy, TouchTool::Caliper, QVariantMap(), cur);
    CHECK_FALSE(p.bOk);
    p = touchTune(HalconCpp::HImage(), TouchTool::Caliper, QVariantMap(), cur);
    CHECK_FALSE(p.bOk);
    p = touchTune(flat, TouchTool::None, QVariantMap(), cur);
    CHECK_FALSE(p.bOk);
}

TEST_CASE("Q5-T5 取样选项与照抄键：模式与 σ 从工具参数来、不合法取缺省；Ctrl 追加照抄卡尺的模式与 σ、找圆 / 拟合直线只抄 σ") {
    const TouchOptions o1 = touchOptionsFrom({{QStringLiteral("mode"), QStringLiteral("pos")}, {QStringLiteral("sigma"), 2.5}}, 7.0, 150.0);
    CHECK(o1.strCaliperMode == QStringLiteral("pos"));
    CHECK(o1.dSigma == doctest::Approx(2.5));
    CHECK(o1.dPickRadiusPx == doctest::Approx(7.0));
    CHECK(o1.dSearchHalfPx == doctest::Approx(150.0));
    const TouchOptions o2 = touchOptionsFrom({{QStringLiteral("sigma"), QStringLiteral("abc")}}, 6.0, 160.0);   // 20261012 ZJH 读不出数
    CHECK(o2.strCaliperMode.isEmpty());
    CHECK(o2.dSigma == doctest::Approx(1.0));
    CHECK(touchOptionsFrom({{QStringLiteral("sigma"), -1.0}}, 6.0, 160.0).dSigma == doctest::Approx(1.0));   // 20261012 ZJH 非正
    const QVariantMap cur{{QStringLiteral("mode"), QStringLiteral("pos")}, {QStringLiteral("sigma"), 2.0}, {QStringLiteral("threshold"), 30.0},
                          {QStringLiteral("measureRoi"), QVariantMap{}}, {QStringLiteral("edgeSelect"), QStringLiteral("last")}};
    const QVariantMap c1 = touchCarryParams(TouchTool::Caliper, cur);
    CHECK(c1.size() == 3);   // 20261012 ZJH Q5 评审 A-6：卡尺另抄 edgeSelect（单边选哪条，建议按它算）
    CHECK(c1.value(QStringLiteral("edgeSelect")).toString() == QStringLiteral("last"));
    CHECK(touchOptionsFrom(cur, 6.0, 160.0).strEdgeSelect == QStringLiteral("last"));
    CHECK(c1.value(QStringLiteral("mode")).toString() == QStringLiteral("pos"));
    CHECK(c1.value(QStringLiteral("sigma")).toDouble() == doctest::Approx(2.0));
    const QVariantMap c2 = touchCarryParams(TouchTool::Circle, cur);
    CHECK(c2.size() == 1);
    CHECK(c2.contains(QStringLiteral("sigma")));
    CHECK(touchCarryParams(TouchTool::Line, {{QStringLiteral("mode"), QStringLiteral("pos")}}).isEmpty());   // 20261012 ZJH 没有 σ、模式不归它
    CHECK(touchCarryParams(TouchTool::None, cur).isEmpty());
}

TEST_CASE("11-03 Ctrl append carries the caliper's find method: a threshold caliper appends a threshold caliper, an auto one carries its SNR gate and channel; a locked edge is not carried") {
    // 20261103 ZJH 阈值档：method 抄过去（新建卡尺缺省是自动档，不抄会变成自动档）
    const QVariantMap thr{{QStringLiteral("mode"), QStringLiteral("pairs")}, {QStringLiteral("sigma"), 1.0}, {QStringLiteral("edgeSelect"), QStringLiteral("first")},
                          {QStringLiteral("method"), QStringLiteral("threshold")}, {QStringLiteral("minSnr"), 4.0}, {QStringLiteral("channel"), QStringLiteral("auto")}};
    const QVariantMap c1 = touchCarryParams(TouchTool::Caliper, thr);
    CHECK(c1.value(QStringLiteral("method")).toString() == QStringLiteral("threshold"));
    CHECK(c1.size() == 6);
    // 20261103 ZJH 自动档：信噪比门槛与通道一起抄；锁定的「指定位置」换成离框中心最近（锁的是原卡尺那条边的点）
    const QVariantMap aut{{QStringLiteral("mode"), QStringLiteral("pos")}, {QStringLiteral("sigma"), 1.0}, {QStringLiteral("edgeSelect"), QStringLiteral("position")},
                          {QStringLiteral("method"), QStringLiteral("auto")}, {QStringLiteral("minSnr"), 7.5}, {QStringLiteral("channel"), QStringLiteral("texture")}};
    const QVariantMap c2 = touchCarryParams(TouchTool::Caliper, aut);
    CHECK(c2.value(QStringLiteral("method")).toString() == QStringLiteral("auto"));
    CHECK(c2.value(QStringLiteral("minSnr")).toDouble() == doctest::Approx(7.5));
    CHECK(c2.value(QStringLiteral("channel")).toString() == QStringLiteral("texture"));
    CHECK(c2.value(QStringLiteral("edgeSelect")).toString() == QStringLiteral("center"));
    CHECK_FALSE(touchCarryParams(TouchTool::Circle, aut).contains(QStringLiteral("method")));   // 20261103 ZJH 找圆不抄
}

// ============================================================================
// 20261012 ZJH Q5 评审修正（报告 .superpowers/sdd/2026-10-12-q5-easytouch/review-report-A.md）
// ============================================================================

namespace {

// 20261012 ZJH 竖直台阶剖面：起始灰度 dBase，每个 (列, 跳变) 在该列加一个带 PSF 0.8 的台阶；固定种子加噪
std::vector<double> stepsLut(int nW, double dBase, const std::vector<std::pair<double, double>>& vecSteps) {
    constexpr int nSub = 16;
    std::vector<double> vecLut(static_cast<std::size_t>(nW));
    for (int k = 0; k < nW; ++k) {
        double dSum = 0.0;
        for (int i = 0; i < nSub; ++i) {
            const double dX = k + (i + 0.5) / nSub - 0.5;
            double dV = dBase;
            for (const auto& s : vecSteps) dV += s.second * quartz::testing::stepBlurAt(dX, s.first, 0.8);
            dSum += dV;
        }
        vecLut[static_cast<std::size_t>(k)] = dSum / nSub;
    }
    return vecLut;
}
HalconCpp::HImage renderSteps(int nW, int nH, double dBase, const std::vector<std::pair<double, double>>& vecSteps, double dNoise = 1.0, unsigned nSeed = 7) {
    const std::vector<double> vecLut = stepsLut(nW, dBase, vecSteps);
    std::vector<unsigned char> vecBuf(static_cast<std::size_t>(nW) * static_cast<std::size_t>(nH));
    std::mt19937 rng(nSeed);
    std::normal_distribution<double> nd(0.0, dNoise > 0.0 ? dNoise : 1.0);
    for (int r = 0; r < nH; ++r) {
        for (int c = 0; c < nW; ++c) {
            const double dV = vecLut[static_cast<std::size_t>(c)] + (dNoise > 0.0 ? nd(rng) : 0.0);
            vecBuf[static_cast<std::size_t>(r) * static_cast<std::size_t>(nW) + static_cast<std::size_t>(c)] =
                static_cast<unsigned char>(std::clamp<long>(std::lround(dV), 0L, 255L));
        }
    }
    return HalconCpp::HImage("byte", nW, nH, vecBuf.data());
}
// 20261012 ZJH 同上，16 位（uint2）
HalconCpp::HImage renderStepsU16(int nW, int nH, double dBase, const std::vector<std::pair<double, double>>& vecSteps, double dNoise, unsigned nSeed) {
    const std::vector<double> vecLut = stepsLut(nW, dBase, vecSteps);
    std::vector<unsigned short> vecBuf(static_cast<std::size_t>(nW) * static_cast<std::size_t>(nH));
    std::mt19937 rng(nSeed);
    std::normal_distribution<double> nd(0.0, dNoise > 0.0 ? dNoise : 1.0);
    for (int r = 0; r < nH; ++r) {
        for (int c = 0; c < nW; ++c) {
            const double dV = vecLut[static_cast<std::size_t>(c)] + (dNoise > 0.0 ? nd(rng) : 0.0);
            vecBuf[static_cast<std::size_t>(r) * static_cast<std::size_t>(nW) + static_cast<std::size_t>(c)] =
                static_cast<unsigned short>(std::clamp<long>(std::lround(dV), 0L, 65535L));
        }
    }
    return HalconCpp::HImage("uint2", nW, nH, vecBuf.data());
}
// 20261012 ZJH 同上，有符号 16 位（int2，比如图像相减的输出）
HalconCpp::HImage renderStepsI16(int nW, int nH, double dBase, const std::vector<std::pair<double, double>>& vecSteps) {
    const std::vector<double> vecLut = stepsLut(nW, dBase, vecSteps);
    std::vector<short> vecBuf(static_cast<std::size_t>(nW) * static_cast<std::size_t>(nH));
    for (int r = 0; r < nH; ++r) {
        for (int c = 0; c < nW; ++c) {
            vecBuf[static_cast<std::size_t>(r) * static_cast<std::size_t>(nW) + static_cast<std::size_t>(c)] =
                static_cast<short>(std::clamp<long>(std::lround(vecLut[static_cast<std::size_t>(c)]), -32768L, 32767L));
        }
    }
    return HalconCpp::HImage("int2", nW, nH, vecBuf.data());
}
// 20261012 ZJH 一条斜直边：过 (dRow0, dCol0)、方向角 dDeg（同 HALCON φ：从列轴逆时针，行向下）；按固定的物理口径「左亮右暗」——
// 亮在 (cos φ, sin φ)（行、列）那一侧的反面。两个角度只差一点、跨过 ±90° 时，物理上是同一种边
HalconCpp::HImage renderSlant(int nW, int nH, double dRow0, double dCol0, double dDeg) {
    const double dPhi = dDeg * 3.14159265358979323846 / 180.0;
    const double dNr = std::cos(dPhi), dNc = std::sin(dPhi);   // 20261012 ZJH 法向（行、列）
    // 20261012 ZJH 法向统一指向 +列 一侧（两条近竖直的线才是同一种「左亮右暗」）
    const double dSign = dNc >= 0.0 ? 1.0 : -1.0;
    std::vector<unsigned char> vecBuf(static_cast<std::size_t>(nW) * static_cast<std::size_t>(nH));
    for (int r = 0; r < nH; ++r) {
        for (int c = 0; c < nW; ++c) {
            double dSum = 0.0;
            for (int i = 0; i < 4; ++i) {
                for (int j = 0; j < 4; ++j) {
                    const double dR = r + (i + 0.5) / 4.0 - 0.5, dC = c + (j + 0.5) / 4.0 - 0.5;
                    const double dD = dSign * ((dR - dRow0) * dNr + (dC - dCol0) * dNc);   // 20261012 ZJH 到线的带符号距离（+列 侧为正）
                    dSum += 220.0 - 180.0 * quartz::testing::stepBlurAt(dD, 0.0, 0.8);    // 20261012 ZJH 左亮右暗
                }
            }
            vecBuf[static_cast<std::size_t>(r) * static_cast<std::size_t>(nW) + static_cast<std::size_t>(c)] = static_cast<unsigned char>(std::lround(dSum / 16.0));
        }
    }
    return HalconCpp::HImage("byte", nW, nH, vecBuf.data());
}
// 20261012 ZJH 大亮盘（只在圆周 ±3 px 内超采样，别处直接填色：2000 × 1500 也跑得动）
HalconCpp::HImage renderBigDisc(int nW, int nH, double dRow0, double dCol0, double dRadius) {
    std::vector<unsigned char> vecBuf(static_cast<std::size_t>(nW) * static_cast<std::size_t>(nH));
    for (int r = 0; r < nH; ++r) {
        for (int c = 0; c < nW; ++c) {
            const double dD = std::hypot(r - dRow0, c - dCol0);
            double dV = 0.0;
            if (dD < dRadius - 3.0) dV = 220.0;
            else if (dD > dRadius + 3.0) dV = 40.0;
            else {
                double dSum = 0.0;
                for (int i = 0; i < 4; ++i) {
                    for (int j = 0; j < 4; ++j) {
                        const double dR = r + (i + 0.5) / 4.0 - 0.5, dC = c + (j + 0.5) / 4.0 - 0.5;
                        dSum += quartz::testing::stepBlurAt(dRadius, std::hypot(dR - dRow0, dC - dCol0), 0.8);
                    }
                }
                dV = 40.0 + 180.0 * dSum / 16.0;
            }
            vecBuf[static_cast<std::size_t>(r) * static_cast<std::size_t>(nW) + static_cast<std::size_t>(c)] = static_cast<unsigned char>(std::lround(dV));
        }
    }
    return HalconCpp::HImage("byte", nW, nH, vecBuf.data());
}
// 20261012 ZJH 卡尺单边的当前参数
QVariantMap posParams(const QVariantMap& roi, double dThr, const char* szTr, const char* szSelect = "first") {
    return {{QStringLiteral("measureRoi"), roi}, {QStringLiteral("mode"), QStringLiteral("pos")}, {QStringLiteral("threshold"), dThr},
            {QStringLiteral("transition"), QString::fromLatin1(szTr)}, {QStringLiteral("sigma"), 1.0}, {QStringLiteral("edgeSelect"), QString::fromLatin1(szSelect)}};
}

}   // namespace

TEST_CASE("Q5R-A1 阈值不变量：竞争边与目标几乎一样强时调优不写并说分不开；多种噪声与竞争边下，取样与调优写出的阈值一律低于目标幅值") {
    // 20261012 ZJH 评审原例：20 →(90.2，+100)→ 120 →(100.3，+110)→ 230，单边「首条」：竞争边 0.91 倍，阈值抬不过去又低于目标
    const HalconCpp::HImage img = renderSteps(200, 200, 20.0, {{90.2, 100.0}, {100.3, 110.0}});
    const TouchProposal p = touchTune(img, TouchTool::Caliper, QVariantMap(), posParams(rect2(100.0, 95.0, 0.0, 15.0, 5.0), 5.0, "all"));
    INFO(p.strWhy.toStdString(), " / ", p.strSummary.toStdString());
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("分不开")));
    // 20261012 ZJH 不变量：竞争边 0.3–0.8 倍、噪声 0–6，单边 / 边对的取样与调优——成功时阈值严格低于对比度（目标幅值）
    int nChecked = 0;
    for (const double dRatio : {0.3, 0.55, 0.7, 0.8}) {
        for (const double dNoise : {0.0, 2.0, 6.0}) {
            // 20261012 ZJH 两级台阶都留在 255 以内（饱和会把强边削弱，弄混谁是目标）
            const HalconCpp::HImage im = renderSteps(220, 160, 10.0, {{90.2, 100.0 * dRatio}, {110.3, 100.0}}, dNoise, 11);
            TouchOptions o = caliperOpt("pos");
            const TouchProposal a = touchPropose(im, TouchTool::Caliper, 80.0, 110.8, o);
            if (a.bOk) {
                ++nChecked;
                CHECK(rv(a.params, "threshold") < a.dContrast);
                CHECK(rv(a.params, "threshold") <= 0.8 * a.dContrast + 0.5);   // 20261012 ZJH 封顶：留两成余量给目标
            }
            const TouchProposal b = touchTune(im, TouchTool::Caliper, QVariantMap(), posParams(rect2(80.0, 100.0, 0.0, 25.0, 5.0), 5.0, "all"));
            if (b.bOk && b.params.contains(QStringLiteral("threshold"))) {
                ++nChecked;
                CHECK(rv(b.params, "threshold") < b.dContrast);
                CHECK(rv(b.params, "threshold") <= 0.8 * b.dContrast + 0.5);   // 20261012 ZJH 抬过竞争边也不越过封顶
            }
        }
    }
    CHECK(nChecked >= 12);   // 20261012 ZJH 大部分组合是能调的（不是全都「分不开」糊弄过去）
    // 20261012 ZJH 3 × 噪声逼近对比度（对比度 40、像素噪声 4–16）：阈值照样封顶在 0.8 × 对比度，不被噪声顶到目标以上
    int nNoisy = 0;
    for (const double dPix : {4.0, 6.0, 8.0, 10.0, 12.0, 14.0, 16.0}) {
        for (const unsigned nSeed : {3u, 9u}) {
            const HalconCpp::HImage im = renderSteps(220, 160, 100.0, {{110.3, 40.0}}, dPix, nSeed);
            const TouchProposal c = touchTune(im, TouchTool::Caliper, QVariantMap(), posParams(rect2(80.0, 110.0, 0.0, 12.0, 5.0), 5.0, "all"));
            if (c.bOk && c.params.contains(QStringLiteral("threshold"))) {
                ++nNoisy;
                INFO("noise=", dPix, " threshold=", rv(c.params, "threshold"), " contrast=", c.dContrast);
                CHECK(rv(c.params, "threshold") <= 0.8 * c.dContrast + 0.5);
            }
        }
    }
    CHECK(nNoisy >= 4);   // 20261012 ZJH 至少几组是调得动的（不是全说「边太弱」）
}

TEST_CASE("Q5R-A1 16 位图噪声大到阈值上限 255 压不住：调优与取样不写并说原因") {
    const HalconCpp::HImage img = renderStepsU16(200, 160, 1000.0, {{100.3, 20000.0}}, 600.0, 5);
    const TouchProposal p = touchTune(img, TouchTool::Caliper, QVariantMap(), posParams(rect2(80.0, 100.0, 0.0, 30.0, 5.0), 5.0, "all"));
    INFO(p.strWhy.toStdString());
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("压不住")));
}

TEST_CASE("Q5R-A2 单边取样：量测框半长与拾取半径脱钩（放大到看不清时拾取半径到 40，框也不跟着到 84）") {
    const HalconCpp::HImage img = renderSteps(260, 160, 20.0, {{100.3, 180.0}});
    TouchOptions o = caliperOpt("pos");
    o.dPickRadiusPx = 40.0;
    const TouchProposal p = touchPropose(img, TouchTool::Caliper, 80.0, 101.0, o);
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(p.roi.value(QStringLiteral("len1")).toDouble() <= 20.0);
}

TEST_CASE("Q5R-A3 一键调优尊重当前极性：指定了就只在那个极性里挑、不翻号；_strongest 后缀保留；指定的极性一条都没有时不改并说原因") {
    // 20261012 ZJH 暗条：左沿 220→100（−120，亮→暗）、右沿 100→240（+140）；单边、transition = negative（要左沿）
    const HalconCpp::HImage bar = renderSteps(220, 160, 220.0, {{80.4, -120.0}, {120.7, 140.0}});
    const QVariantMap roi = rect2(80.0, 100.0, 0.0, 35.0, 5.0);
    const TouchProposal p = touchTune(bar, TouchTool::Caliper, QVariantMap(), posParams(roi, 200.0, "negative"));
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    INFO(p.strSummary.toStdString());
    CHECK_FALSE(p.params.contains(QStringLiteral("transition")));       // 20261012 ZJH 不翻成 positive
    CHECK(rv(p.params, "threshold") < 120.0);                             // 20261012 ZJH 按左沿（120）定
    CHECK(rv(p.params, "threshold") > 40.0);
    // 20261012 ZJH 指定 positive，框里只有一条亮→暗的边：不改、说原因
    const HalconCpp::HImage one = renderSteps(220, 160, 220.0, {{100.3, -150.0}});
    const TouchProposal q = touchTune(one, TouchTool::Caliper, QVariantMap(), posParams(rect2(80.0, 100.0, 0.0, 25.0, 5.0), 200.0, "positive"));
    CHECK_FALSE(q.bOk);
    CHECK(q.strWhy.contains(QStringLiteral("暗→亮")));
    // 20261012 ZJH 边对 negative_strongest：后缀保留（不降成 negative）
    QVariantMap cur{{QStringLiteral("measureRoi"), roi}, {QStringLiteral("mode"), QStringLiteral("pairs")}, {QStringLiteral("threshold"), 200.0},
                    {QStringLiteral("transition"), QStringLiteral("negative_strongest")}, {QStringLiteral("sigma"), 1.0}};
    const TouchProposal r = touchTune(bar, TouchTool::Caliper, QVariantMap(), cur);
    REQUIRE_MESSAGE(r.bOk, r.strWhy.toStdString());
    CHECK((!r.params.contains(QStringLiteral("transition")) || r.params.value(QStringLiteral("transition")).toString() == QStringLiteral("negative_strongest")));
    // 20261012 ZJH 拟合直线：两条反号的平行边在搜索带里，当前 positive（较弱那条）——调优按 positive 那条定阈值、不翻号
    const HalconCpp::HImage two = renderSteps(220, 220, 60.0, {{100.3, 70.0}, {108.6, -140.0}});
    const QVariantMap line{{QStringLiteral("row"), 110.0}, {QStringLiteral("col"), 104.0}, {QStringLiteral("phi"), 1.5707963267948966},
                           {QStringLiteral("len1"), 80.0}, {QStringLiteral("len2"), 14.0}};
    QVariantMap curL{{QStringLiteral("lineRoi"), line}, {QStringLiteral("threshold"), 200.0}, {QStringLiteral("transition"), QStringLiteral("positive")},
                     {QStringLiteral("sigma"), 1.0}, {QStringLiteral("minScore"), 0.5}};
    const TouchProposal s = touchTune(two, TouchTool::Line, QVariantMap(), curL);
    REQUIRE_MESSAGE(s.bOk, s.strWhy.toStdString());
    INFO(s.strSummary.toStdString());
    CHECK_FALSE(s.params.contains(QStringLiteral("transition")));
    CHECK(rv(s.params, "threshold") < 70.0);
}

// 20261029 ZJH 全仓审核 A1-2：找圆 / 拟合直线的一键调优指定了极性、量测框里只有反号的边时，该框 nBest 停在 −1，
// 修前噪声循环照样读 vec[−1]（Debug 断言 "vector subscript out of range" 后进程终止；Release 读越界内存，阈值随机偏）
TEST_CASE("A1-2 审核 找圆一键调优：指定暗→亮、亮盘每个量测框里只有亮→暗的边——不越界读，不改并说出极性") {
    // 20261029 ZJH 亮盘暗底、不加噪：由内向外每个径向框里只有一条亮→暗（negative）的边、没有任何正号候选
    const HalconCpp::HImage imgDisc = quartz::testing::renderDisc(320, 300, 150.3, 160.7, 60.4, 0.8, 0.0, 5);
    // 20261029 ZJH 工具参数：圆 ROI 与真值一致、阈值偏高、极性指定 positive（暗→亮，与盘的边反号）
    const QVariantMap curC{{QStringLiteral("circleRoi"), QVariantMap{{QStringLiteral("row"), 150.3}, {QStringLiteral("col"), 160.7}, {QStringLiteral("radius"), 60.4}}},
                           {QStringLiteral("threshold"), 200.0}, {QStringLiteral("transition"), QStringLiteral("positive")}, {QStringLiteral("minScore"), 0.5}};
    const TouchProposal p = touchTune(imgDisc, TouchTool::Circle, QVariantMap(), curC);   // 20261029 ZJH 修前在这里越界
    INFO(p.strWhy.toStdString());                                                       // 20261029 ZJH 失败时打出原因
    CHECK_FALSE(p.bOk);                                                                 // 20261029 ZJH 指定的极性一条都没有：不改
    CHECK(p.strWhy.contains(QStringLiteral("暗→亮")));                                  // 20261029 ZJH 原因里点名指定的极性
}

TEST_CASE("Q5R-A7 拟合直线的明暗口径不随 φ 归一跳号：89.7° 与 90.3° 两条同样左亮右暗的边 nPolarity 相同") {
    const HalconCpp::HImage a = renderSlant(240, 240, 120.0, 120.0, 89.7);
    const HalconCpp::HImage b = renderSlant(240, 240, 120.0, 120.0, 90.3);
    const TouchProposal pa = touchPropose(a, TouchTool::Line, 120.0, 120.0, caliperOpt("pos"));
    const TouchProposal pb = touchPropose(b, TouchTool::Line, 120.0, 120.0, caliperOpt("pos"));
    REQUIRE_MESSAGE(pa.bOk, pa.strWhy.toStdString());
    REQUIRE_MESSAGE(pb.bOk, pb.strWhy.toStdString());
    CHECK(pa.nPolarity != 0);
    CHECK(pa.nPolarity == pb.nPolarity);
}

TEST_CASE("Q5R-A8 大圆缩图精估：R = 700 的圆（外接框约 1600 px，缩到 1024 再找）圆心与半径误差 < 0.3 px") {
    const HalconCpp::HImage img = renderBigDisc(2000, 1500, 750.3, 1000.7, 700.4);
    TouchOptions o = caliperOpt("pos");
    o.dSearchHalfPx = 160.0;
    const TouchProposal p = touchPropose(img, TouchTool::Circle, 750.3, 1000.7 + 700.4, o);
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    INFO("row=", rv(p.roi, "row"), " col=", rv(p.roi, "col"), " r=", rv(p.roi, "radius"));
    CHECK(std::fabs(rv(p.roi, "row") - 750.3) < 0.3);
    CHECK(std::fabs(rv(p.roi, "col") - 1000.7) < 0.3);
    CHECK(std::fabs(rv(p.roi, "radius") - 700.4) < 0.3);
}

TEST_CASE("Q5R-A9 有符号 16 位（int2）的图：先裁窗口再转类型，取样与调优的结果与 byte 图一致") {
    const std::vector<std::pair<double, double>> vecSteps{{90.4, -120.0}, {120.7, 140.0}};
    const HalconCpp::HImage b8 = renderSteps(220, 160, 220.0, vecSteps, 0.0);
    const HalconCpp::HImage i16 = renderStepsI16(220, 160, 220.0, vecSteps);
    const TouchProposal pb = touchPropose(b8, TouchTool::Caliper, 80.0, 92.0, caliperOpt("pairs"));
    const TouchProposal pi = touchPropose(i16, TouchTool::Caliper, 80.0, 92.0, caliperOpt("pairs"));
    REQUIRE_MESSAGE(pb.bOk, pb.strWhy.toStdString());
    REQUIRE_MESSAGE(pi.bOk, pi.strWhy.toStdString());
    CHECK(std::fabs(rv(pb.roi, "col") - rv(pi.roi, "col")) < 0.05);
    CHECK(std::fabs(rv(pb.roi, "len1") - rv(pi.roi, "len1")) < 0.05);
}

TEST_CASE("Q5R-A11 两段共线的边接成一条线：中间断开 20 px 的两段，取样出来的线覆盖两段") {
    // 20261012 ZJH 竖直边在第 100.3 列，行 20–90 与 110–180 有边，中间 90–110 整片暗（没有边）
    constexpr int nW = 220, nH = 200;
    const std::vector<double> vecLut = stepsLut(nW, 220.0, {{100.3, -180.0}});
    std::vector<unsigned char> vecBuf(static_cast<std::size_t>(nW) * nH);
    for (int r = 0; r < nH; ++r) {
        for (int c = 0; c < nW; ++c) {
            const bool bEdgeRow = (r >= 20 && r <= 90) || (r >= 110 && r <= 180);
            vecBuf[static_cast<std::size_t>(r) * nW + static_cast<std::size_t>(c)] = static_cast<unsigned char>(std::lround(bEdgeRow ? vecLut[static_cast<std::size_t>(c)] : 40.0));
        }
    }
    const HalconCpp::HImage img("byte", nW, nH, vecBuf.data());
    TouchOptions o = caliperOpt("pos");
    o.dSearchHalfPx = 160.0;
    const TouchProposal p = touchPropose(img, TouchTool::Line, 50.0, 100.3, o);
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    INFO("len1=", rv(p.roi, "len1"));
    CHECK(rv(p.roi, "len1") > 60.0);   // 20261012 ZJH 单段（70 px）只有约 33；接起来（160 px）约 76
}

TEST_CASE("Q5R-A4 图像源给工具的那张图：彩图转灰度、帧组按帧序号取第 k 帧、整组原样、越界与文件来源说原因") {
    const HalconCpp::HImage r = renderSteps(64, 48, 200.0, {}, 0.0), g = renderSteps(64, 48, 30.0, {}, 0.0), b = renderSteps(64, 48, 30.0, {}, 0.0);
    const HalconCpp::HImage rgb = r.Compose3(g, b);
    QString strWhy;
    const HalconCpp::HImage gray = touchSourceImage(rgb, 1, QVariantMap{{QStringLiteral("toGray"), true}}, &strWhy);
    REQUIRE(gray.IsInitialized());
    CHECK(gray.CountChannels().L() == 1);
    CHECK(std::fabs(gray.GetGrayval(10, 10)[0].D() - rgb.Rgb1ToGray().GetGrayval(10, 10)[0].D()) < 0.5);
    const HalconCpp::HImage red = touchSourceImage(rgb, 1, QVariantMap{{QStringLiteral("toGray"), false}}, &strWhy);
    REQUIRE(red.IsInitialized());
    CHECK(red.CountChannels().L() == 3);   // 20261012 ZJH 不转灰度：原样（工具自己取第一通道）
    // 20261012 ZJH 三帧组、帧序号 1 → 第 2 帧（HALCON 通道 2）
    const HalconCpp::HImage k1 = touchSourceImage(rgb, 3, QVariantMap{{QStringLiteral("frameIndex"), 1}, {QStringLiteral("toGray"), true}}, &strWhy);
    REQUIRE(k1.IsInitialized());
    CHECK(k1.CountChannels().L() == 1);
    CHECK(std::fabs(k1.GetGrayval(10, 10)[0].D() - 30.0) < 0.5);
    const HalconCpp::HImage whole = touchSourceImage(rgb, 3, QVariantMap{{QStringLiteral("frameIndex"), -1}, {QStringLiteral("toGray"), true}}, &strWhy);
    REQUIRE(whole.IsInitialized());
    CHECK(whole.CountChannels().L() == 3);   // 20261012 ZJH 整组：多通道原样、不转灰度
    CHECK_FALSE(touchSourceImage(rgb, 3, QVariantMap{{QStringLiteral("frameIndex"), 3}}, &strWhy).IsInitialized());
    CHECK(strWhy.contains(QStringLiteral("帧序号")));
    CHECK_FALSE(touchSourceImage(r, 1, QVariantMap{{QStringLiteral("frameIndex"), 2}}, &strWhy).IsInitialized());
    CHECK_FALSE(touchSourceImage(r, 1, QVariantMap{{QStringLiteral("source"), QStringLiteral("file")}}, &strWhy).IsInitialized());
    CHECK(strWhy.contains(QStringLiteral("文件")));
}

TEST_CASE("Q5R-A5 ROI 在参考系与这一帧之间换算：卡尺 rect2 / 找圆 / 拟合直线往返一致，平移 + 旋转（同工具运行时的像素口径）") {
    HalconCpp::HHomMat2D hoBase;
    hoBase.HomMat2dIdentity();
    hoBase = hoBase.HomMat2dRotate(10.0 * 3.14159265358979323846 / 180.0, 100.0, 100.0).HomMat2dTranslate(5.0, -3.0);
    const QVariantMap ref = rect2(120.0, 80.0, 0.3, 20.0, 5.0);
    const QVariantMap img = touchRoiFromBase(TouchTool::Caliper, ref, hoBase);
    const quartz::abi::BasePoint pt = quartz::abi::transformBasePoint(hoBase, 120.0, 80.0);
    CHECK(std::fabs(rv(img, "row") - pt.dRow) < 1e-9);
    CHECK(std::fabs(rv(img, "col") - pt.dCol) < 1e-9);
    CHECK(std::fabs(rv(img, "phi") - (0.3 + quartz::abi::rotationOfBase(hoBase))) < 1e-9);
    const QVariantMap back = touchRoiToBase(TouchTool::Caliper, img, hoBase);
    for (const char* k : {"row", "col", "phi", "len1", "len2"}) CHECK(std::fabs(rv(back, k) - rv(ref, k)) < 1e-6);
    const QVariantMap circ{{QStringLiteral("row"), 50.0}, {QStringLiteral("col"), 60.0}, {QStringLiteral("radius"), 30.0}};
    const QVariantMap circBack = touchRoiToBase(TouchTool::Circle, touchRoiFromBase(TouchTool::Circle, circ, hoBase), hoBase);
    for (const char* k : {"row", "col", "radius"}) CHECK(std::fabs(rv(circBack, k) - rv(circ, k)) < 1e-6);
    const QVariantMap lineBack = touchRoiToBase(TouchTool::Line, touchRoiFromBase(TouchTool::Line, ref, hoBase), hoBase);
    for (const char* k : {"row", "col", "phi", "len1", "len2"}) CHECK(std::fabs(rv(lineBack, k) - rv(ref, k)) < 1e-6);
}
