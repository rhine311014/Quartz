// 20261021 ZJH Q16c-P2 教颜色（取样第十一类，设计 docs/superpowers/specs/2026-10-21-quartz-q16c-color-image-design.md §2）：
// 光标处一块颜色统计成一类写进 classes（同名替换）、Ctrl 并进同名类、颜色不均与灰度图拒绝；合同：教两类后真工具认得出
#include <doctest/doctest.h>
#include "ColorClasses.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include "TouchSample.h"   // 被测
#include <HalconCpp.h>
#include <QCoreApplication>
#include <cmath>
#include <memory>
#include <random>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace quartz::vision::touch;

namespace {

// 20261021 ZJH 竖条彩图：每条 [a, b) 列涂 (r, g, b)，底色灰 128，固定种子噪声（缺省 σ = 2）
HalconCpp::HImage stripes(int nW, int nH, const std::vector<std::vector<double>>& vec, unsigned nSeed = 3, double dSigma = 2.0) {
    std::vector<unsigned char> vecR(static_cast<std::size_t>(nW * nH)), vecG(vecR.size()), vecB(vecR.size());
    std::mt19937 rng(nSeed);
    std::normal_distribution<double> nd(0.0, dSigma);
    for (int r = 0; r < nH; ++r) {
        for (int c = 0; c < nW; ++c) {
            double dR = 128.0, dG = 128.0, dB = 128.0;
            for (const auto& s : vec) {
                if (c >= s[0] && c < s[1]) {
                    dR = s[2];
                    dG = s[3];
                    dB = s[4];
                }
            }
            const std::size_t i = static_cast<std::size_t>(r * nW + c);
            vecR[i] = static_cast<unsigned char>(std::clamp<long>(std::lround(dR + nd(rng)), 0L, 255L));
            vecG[i] = static_cast<unsigned char>(std::clamp<long>(std::lround(dG + nd(rng)), 0L, 255L));
            vecB[i] = static_cast<unsigned char>(std::clamp<long>(std::lround(dB + nd(rng)), 0L, 255L));
        }
    }
    const HalconCpp::HImage hoR("byte", nW, nH, vecR.data()), hoG("byte", nW, nH, vecG.data()), hoB("byte", nW, nH, vecB.data());
    return hoR.Compose3(hoG, hoB);
}

TouchOptions opts(const QVariantMap& mapCur) {
    TouchOptions o;
    o.dPickRadiusPx = 6.0;   // 20261021 ZJH 取样圆半径 18
    o.dSearchHalfPx = 80.0;
    o.mapCur = mapCur;
    return o;
}

// 20261021 ZJH 红 / 绿 / 蓝三条竖带（各 60 列）
const std::vector<std::vector<double>> kStripes = {{0, 60, 220, 30, 30}, {60, 120, 30, 200, 40}, {120, 180, 40, 50, 210}};

}   // namespace

TEST_CASE("Q16c-P2 color touch: a click teaches the patch under the cursor as the teach-name class, same name replaces, ctrl merges, mixed colors and gray images refuse") {
    CHECK(touchToolOf(QStringLiteral("ColorRecognize")) == TouchTool::ColorClass);
    CHECK(touchToolType(TouchTool::ColorClass) == QStringLiteral("ColorRecognize"));
    CHECK(touchTraits(TouchTool::ColorClass).bCtrlWidens);
    CHECK_FALSE(touchTraits(TouchTool::ColorClass).bWritesRoi);
    CHECK_FALSE(touchTraits(TouchTool::ColorClass).bTunable);
    CHECK(touchRoiKey(TouchTool::ColorClass).isEmpty());
    const HalconCpp::HImage img = stripes(180, 120, kStripes);
    // 20261021 ZJH ① 教「红」：只写 classes 一个键，里面一类
    TouchProposal p = touchPropose(img, TouchTool::ColorClass, 60.0, 30.0, opts({{QStringLiteral("teachName"), QStringLiteral("红")}}));
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK(p.strRoiKey.isEmpty());
    CHECK(p.params.size() == 1);
    QVector<ColorClass> vec = parseColorClasses(p.params.value(QStringLiteral("classes")).toString());
    REQUIRE(vec.size() == 1);
    CHECK(vec[0].strName == QStringLiteral("红"));
    CHECK(vec[0].dCount > 500.0);   // 20261021 ZJH 半径 18 的圆约 1000 点
    CHECK(p.strSummary.contains(QStringLiteral("红")));
    CHECK(p.vecPreview.size() == 1);
    // 20261021 ZJH ② 当前已有「红」，再教「绿」：追加；再教「红」（停在绿条上）：替换同名
    QVariantMap cur{{QStringLiteral("teachName"), QStringLiteral("绿")}, {QStringLiteral("classes"), p.params.value(QStringLiteral("classes"))}};
    p = touchPropose(img, TouchTool::ColorClass, 60.0, 90.0, opts(cur));
    REQUIRE(p.bOk);
    vec = parseColorClasses(p.params.value(QStringLiteral("classes")).toString());
    REQUIRE(vec.size() == 2);
    const double dMuRed = vec[0].dMuV;   // 20261021 ZJH 红的 V（偏大）
    cur.insert(QStringLiteral("classes"), p.params.value(QStringLiteral("classes")));
    cur.insert(QStringLiteral("teachName"), QStringLiteral("红"));
    p = touchPropose(img, TouchTool::ColorClass, 60.0, 90.0, opts(cur));
    REQUIRE(p.bOk);
    vec = parseColorClasses(p.params.value(QStringLiteral("classes")).toString());
    REQUIRE(vec.size() == 2);   // 20261021 ZJH 同名替换，不多一类
    CHECK(std::abs(vec[0].dMuV - dMuRed) > 20.0);   // 20261021 ZJH 「红」现在是绿条的统计
    // 20261021 ZJH ③ Ctrl：并进同名类（样本数加起来、均值落在两者之间）
    QVariantMap curRed{{QStringLiteral("teachName"), QStringLiteral("红")}};
    const TouchProposal pa = touchPropose(img, TouchTool::ColorClass, 60.0, 30.0, opts(curRed));
    REQUIRE(pa.bOk);
    curRed.insert(QStringLiteral("classes"), pa.params.value(QStringLiteral("classes")));
    const TouchProposal pb = touchPropose(img, TouchTool::ColorClass, 60.0, 150.0, opts(curRed));   // 20261021 ZJH 蓝条
    REQUIRE(pb.bOk);
    const TouchProposal w = touchWiden(pb, curRed);
    REQUIRE(w.bOk);
    const QVector<ColorClass> vecW = parseColorClasses(w.params.value(QStringLiteral("classes")).toString());
    REQUIRE(vecW.size() == 1);
    const QVector<ColorClass> vecA = parseColorClasses(pa.params.value(QStringLiteral("classes")).toString());
    CHECK(vecW[0].dCount == doctest::Approx(2.0 * vecA[0].dCount).epsilon(0.05));
    CHECK(colorSpread(vecW[0]) > colorSpread(vecA[0]) * 3.0);   // 20261021 ZJH 合并后的类散得多（红 + 蓝）
    CHECK(w.strSummary.contains(QStringLiteral("并进")));
    // 20261021 ZJH ④ 停在两条带的交界（圆里一半红一半绿）：颜色不均，拒绝
    p = touchPropose(img, TouchTool::ColorClass, 60.0, 60.0, opts(curRed));
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("不均")));
    // 20261021 ZJH ⑤ 没填名字 / 灰度图：拒绝
    p = touchPropose(img, TouchTool::ColorClass, 60.0, 30.0, opts({{QStringLiteral("teachName"), QStringLiteral(" ")}}));
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("颜色名")));
    p = touchPropose(img.Rgb1ToGray(), TouchTool::ColorClass, 60.0, 30.0, opts(curRed));
    CHECK_FALSE(p.bOk);
    CHECK(p.strWhy.contains(QStringLiteral("三通道")));
    // 20261021 ZJH ⑥ 预检：classes 坏了拒；不追加工具（照抄空）
    QString strWhy;
    CHECK(touchValidate(TouchTool::ColorClass, QVariantMap(), pa.params, QVariantMap(), &strWhy));
    CHECK_FALSE(touchValidate(TouchTool::ColorClass, QVariantMap(), {{QStringLiteral("classes"), QStringLiteral("[1,2]")}}, QVariantMap(), &strWhy));
    CHECK(touchCarryParams(TouchTool::ColorClass, curRed).isEmpty());
}

TEST_CASE("Q16c-P2 contract: two colors taught by touch are recognized by the real color tool cell by cell") {
    PluginHost host;
    ToolRegistry registry;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("ColorRecognize"));
    REQUIRE(pTool);
    const HalconCpp::HImage img = stripes(180, 120, kStripes);
    QVariantMap cur{{QStringLiteral("teachName"), QStringLiteral("红")}};
    const TouchProposal p1 = touchPropose(img, TouchTool::ColorClass, 60.0, 30.0, opts(cur));
    REQUIRE(p1.bOk);
    cur.insert(QStringLiteral("classes"), p1.params.value(QStringLiteral("classes")));
    cur.insert(QStringLiteral("teachName"), QStringLiteral("蓝"));
    const TouchProposal p2 = touchPropose(img, TouchTool::ColorClass, 60.0, 150.0, opts(cur));
    REQUIRE(p2.bOk);
    ParamSet ps;
    ps.set(QStringLiteral("classes"), p2.params.value(QStringLiteral("classes")));
    ps.set(QStringLiteral("roi"), QVariantMap{{QStringLiteral("r1"), 10.0}, {QStringLiteral("c1"), 0.0}, {QStringLiteral("r2"), 110.0}, {QStringLiteral("c2"), 179.0}});
    ps.set(QStringLiteral("cells"), 3);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable table;
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("颜色");
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar(QStringLiteral("颜色.sequence"))[0].toString() == QStringLiteral("红,unknown,蓝"));   // 20261021 ZJH 绿没教
}

TEST_CASE("Q16c-P2 color touch after review: the summary says added or replaced, names that break expectations refuse, dark colors teach, 16-bit images refuse, widening without the taught class keeps the proposal") {
    const HalconCpp::HImage img = stripes(180, 120, kStripes);
    // 20261021 ZJH 评审 B-18：第一次教「红」= 新增；同名再教 = 替换
    TouchProposal p = touchPropose(img, TouchTool::ColorClass, 60.0, 30.0, opts({{QStringLiteral("teachName"), QStringLiteral("红")}}));
    REQUIRE(p.bOk);
    CHECK(p.strSummary.startsWith(QStringLiteral("新增")));
    QVariantMap cur{{QStringLiteral("teachName"), QStringLiteral("红")}, {QStringLiteral("classes"), p.params.value(QStringLiteral("classes"))}};
    const TouchProposal pRe = touchPropose(img, TouchTool::ColorClass, 60.0, 35.0, opts(cur));
    REQUIRE(pRe.bOk);
    CHECK(pRe.strSummary.startsWith(QStringLiteral("替换")));
    // 20261021 ZJH 评审 A-13：颜色名含中英文逗号、是 * 或 unknown（不分大小写）都拒——期望按逗号切、* 是通配、unknown 是认不出
    for (const QString& strBad : {QStringLiteral("红,绿"), QStringLiteral("红，绿"), QStringLiteral("*"), QStringLiteral("Unknown")}) {
        INFO(strBad.toStdString());
        const TouchProposal pBad = touchPropose(img, TouchTool::ColorClass, 60.0, 30.0, opts({{QStringLiteral("teachName"), strBad}}));
        CHECK_FALSE(pBad.bOk);
        CHECK(pBad.strWhy.contains(QStringLiteral("颜色名")));
    }
    // 20261021 ZJH 评审 A-12 / B-15：暗红（Y 约 26）噪声 σ 7：归一化把 U / V 放大约 4 倍，固定门槛会拒；门槛按亮度放宽后教得进
    const HalconCpp::HImage dark = stripes(180, 120, {{0, 90, 60, 12, 12}, {90, 180, 12, 12, 60}}, 9, 7.0);
    const TouchProposal pDark = touchPropose(dark, TouchTool::ColorClass, 60.0, 40.0, opts({{QStringLiteral("teachName"), QStringLiteral("暗红")}}));
    REQUIRE_MESSAGE(pDark.bOk, pDark.strWhy.toStdString());
    const QVector<ColorClass> vecDark = parseColorClasses(pDark.params.value(QStringLiteral("classes")).toString());
    REQUIRE(vecDark.size() == 1);
    CHECK(colorSpread(vecDark[0]) > 12.0);   // 20261021 ZJH 确实超过了亮色的固定门槛（用例有效）
    // 20261021 ZJH 暗色交界（一半暗红一半暗蓝）照样拒：放宽的是噪声，不是混色
    const TouchProposal pDarkMix = touchPropose(dark, TouchTool::ColorClass, 60.0, 90.0, opts({{QStringLiteral("teachName"), QStringLiteral("暗红")}}));
    CHECK_FALSE(pDarkMix.bOk);
    // 20261021 ZJH 评审 A-1：16 位彩图拒（色度口径按 8 位定）
    HalconCpp::HImage hoG16, hoB16;
    const HalconCpp::HImage hoR16 = img.Decompose3(&hoG16, &hoB16).ConvertImageType("uint2");
    const HalconCpp::HImage img16 = hoR16.Compose3(hoG16.ConvertImageType("uint2"), hoB16.ConvertImageType("uint2"));
    const TouchProposal p16 = touchPropose(img16, TouchTool::ColorClass, 60.0, 30.0, opts({{QStringLiteral("teachName"), QStringLiteral("红")}}));
    CHECK_FALSE(p16.bOk);
    CHECK(p16.strWhy.contains(QStringLiteral("8 位")));
    // 20261021 ZJH 评审 A-14：建议是按「红」教的，放宽时当前颜色名已改成「绿」（两边都没有「绿」）：原样，不追加空名类
    const QVariantMap curGreen{{QStringLiteral("teachName"), QStringLiteral("绿")}, {QStringLiteral("classes"), p.params.value(QStringLiteral("classes"))}};
    const TouchProposal w = touchWiden(pRe, curGreen);
    CHECK(w.bOk);
    CHECK(w.params.value(QStringLiteral("classes")) == pRe.params.value(QStringLiteral("classes")));
    QString strWhy;
    CHECK(touchValidate(TouchTool::ColorClass, QVariantMap(), w.params, QVariantMap(), &strWhy));
}

TEST_CASE("Q16c-P2 color touch: the sample disc is clipped to the image domain, at the image border and at a reduced domain") {
    // 20261021 ZJH 变异 T19 存活后补：取样圆不夹 domain 时，贴图边的圆越出图（读不到灰度）、domain 外的另一种颜色混进来
    const HalconCpp::HImage img = stripes(180, 120, kStripes);
    const TouchProposal pEdge = touchPropose(img, TouchTool::ColorClass, 2.0, 30.0, opts({{QStringLiteral("teachName"), QStringLiteral("红")}}));
    CHECK_MESSAGE(pEdge.bOk, pEdge.strWhy.toStdString());   // 20261021 ZJH 圆一半在图外：只用图里那一半
    // 20261021 ZJH domain 只留红条（列 0–59）：停在红条右边沿，圆越过去的绿色不算
    HalconCpp::HRegion hoRed;
    hoRed.GenRectangle1(0.0, 0.0, 119.0, 59.0);
    const TouchProposal pDom = touchPropose(img.ReduceDomain(hoRed), TouchTool::ColorClass, 60.0, 56.0, opts({{QStringLiteral("teachName"), QStringLiteral("红")}}));
    REQUIRE_MESSAGE(pDom.bOk, pDom.strWhy.toStdString());
    const TouchProposal pFull = touchPropose(img, TouchTool::ColorClass, 60.0, 56.0, opts({{QStringLiteral("teachName"), QStringLiteral("红")}}));
    CHECK_FALSE(pFull.bOk);   // 20261021 ZJH 用例有效：整幅时同一处是混色、被拒
}
