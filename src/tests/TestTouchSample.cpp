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
