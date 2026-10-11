// 20261012 ZJH Q5 easyTouch 取样与一键调优的算法用例（设计 docs/superpowers/specs/2026-10-12-quartz-q5-easytouch-design.md §1、§5）。
// 合成图用 SyntheticEdge.h 的解析渲染（erf 台阶 + 高斯 PSF + 像元面积积分），边的位置是精确已知的实数；固定种子加噪
#include <doctest/doctest.h>
#include "SyntheticEdge.h"   // renderStepEdge / renderDisc / stepBlurAt
#include "TouchSample.h"     // 被测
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
    CHECK(touchToolOf(QStringLiteral("Blob")) == TouchTool::None);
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
    CHECK(rv(p.roi, "len1") >= 10.0);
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
    CHECK(dThr > 12.0);            // 20261012 ZJH 压过弱边（幅值约 9）
    CHECK(dThr < p.dContrast);     // 20261012 ZJH 强边（幅值约 47）量得到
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
                          {QStringLiteral("measureRoi"), QVariantMap{}}};
    const QVariantMap c1 = touchCarryParams(TouchTool::Caliper, cur);
    CHECK(c1.size() == 2);
    CHECK(c1.value(QStringLiteral("mode")).toString() == QStringLiteral("pos"));
    CHECK(c1.value(QStringLiteral("sigma")).toDouble() == doctest::Approx(2.0));
    const QVariantMap c2 = touchCarryParams(TouchTool::Circle, cur);
    CHECK(c2.size() == 1);
    CHECK(c2.contains(QStringLiteral("sigma")));
    CHECK(touchCarryParams(TouchTool::Line, {{QStringLiteral("mode"), QStringLiteral("pos")}}).isEmpty());   // 20261012 ZJH 没有 σ、模式不归它
    CHECK(touchCarryParams(TouchTool::None, cur).isEmpty());
}
