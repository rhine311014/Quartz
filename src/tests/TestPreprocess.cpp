// 20260913 ZJH M6a 预处理节点。五组用例：
//   ① **帧平均真的把噪声压下去**——这是本节点最值钱的一段，也是自研 SIMD 内核的生产消费者。
//      判据不是「调用过内核」，而是拿合成图量出「平均之后残余噪声按约 √N 下降」这个物理事实。
//   ② 「保持」语义：第一组攒满之前原样出当前帧，攒满之后一直出那一张，直到下一组攒满。
//   ③ 四段 HALCON 流水各自真的生效，且**与直接调 HALCON 的结果逐字节相同**（证明参数没传错、
//      顺序没摆错，尤其是中值那段「界面给边长、算子要半径」的换算与形态学 (高,宽) 的参数序）。
//   ④ 灰度统计（自研内核算的 mean/deviation）与独立参考实现一致。
//   ⑤ 参数校验（四处奇数掩码）、非 byte 图开帧平均要明确拒绝、往返。
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "SyntheticEdge.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <HalconCpp.h>
#include <cmath>
#include <cstdint>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace quartz::testing;
using namespace HalconCpp;

namespace {
std::unique_ptr<ITool> loadPreprocess(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("Preprocess"));
}
// 20260913 ZJH 把一张 byte 图的像素抠成 vector，用来做逐字节比较与自己算统计。
// 比 HALCON 的 abs_diff_image + min_max_gray 直白：差在哪一个像素、差多少，断言失败时一眼能看到
std::vector<std::uint8_t> pixelsOf(const HImage& img) {
    HString hsType; Hlong nW = 0, nH = 0;
    const void* p = img.GetImagePointer1(&hsType, &nW, &nH);
    const std::size_t n = static_cast<std::size_t>(nW) * static_cast<std::size_t>(nH);
    const std::uint8_t* pu = static_cast<const std::uint8_t*>(p);
    return std::vector<std::uint8_t>(pu, pu + n);
}
// 跑一帧，返回输出图
HImage runOnce(ITool* pTool, ResultTable& table, const HImage& imgIn, ToolStatus* pStatus = nullptr) {
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), imgIn);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("预处理");
    const ToolStatus st = pTool->run(ctx);
    if (pStatus) *pStatus = st;
    else REQUIRE(st == ToolStatus::Ok);
    return table.image(QStringLiteral("预处理.image"));
}
// 一张图相对「无噪声真值图」的残余噪声（RMS 灰度差）。帧平均的效果就体现在这个数上
double rmsVsTruth(const std::vector<std::uint8_t>& vecGot, const std::vector<std::uint8_t>& vecTruth) {
    REQUIRE(vecGot.size() == vecTruth.size());
    double dSum = 0.0;
    for (std::size_t i = 0; i < vecGot.size(); ++i) {
        const double d = static_cast<double>(vecGot[i]) - static_cast<double>(vecTruth[i]);
        dSum += d * d;
    }
    return std::sqrt(dSum / vecGot.size());
}
constexpr int kW = 200, kH = 200;
}   // namespace

// ============================================================================
// ① 帧平均把噪声压下去（自研 SIMD 内核的生产消费者）
// ============================================================================
// 20260913 ZJH 判据是物理事实而不是「调用过内核」：同一条边渲染 N 次、只换噪声种子，喂进帧平均，
// 攒满之后输出图相对无噪声真值的 RMS 残差应当按约 √N 下降。这条同时证明了三件事——
// 累加内核对、取回的四舍五入对、「攒满才换图」的计数对。
// 门槛给的是「至少降到 1/√N 的 1.35 倍以内」而不是精确 1/√N：像素被钳到 [0,255] 且量化成整数，
// 理论值本来就到不了；留这点余量是为了「退步了要响」，不是为了卡在实测值上。
TEST_CASE("预处理 ①: 帧平均按约 √N 压低噪声（自研 SIMD 内核）") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadPreprocess(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "Preprocess");
    CHECK(pTool->category() == "采集");

    // 无噪声真值：同一条边，噪声为 0
    const std::vector<std::uint8_t> vecTruth = pixelsOf(renderStepEdge(kW, kH, 100.37, true, 0.8, 0.0, 1));
    constexpr double kNoise = 12.0;   // 灰度标准差；取大一点让效果明显、也更接近低照度的真实情形

    // 单帧（不开帧平均）的残差，作为基线
    ResultTable tab0;
    ParamSet ps;
    ps.set("frameAvg", 1);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    const double dRms1 = rmsVsTruth(pixelsOf(runOnce(pTool.get(), tab0, renderStepEdge(kW, kH, 100.37, true, 0.8, kNoise, 1))), vecTruth);
    INFO("单帧残差 RMS = " << dRms1);
    CHECK(dRms1 > kNoise * 0.7);    // 单帧就该有接近设定噪声量级的残差（自证：噪声真的加上去了）

    for (int nN : {4, 16}) {
        ps.set("frameAvg", nN);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        ResultTable tab;
        HImage imgOut;
        for (int k = 0; k < nN; ++k)
            imgOut = runOnce(pTool.get(), tab, renderStepEdge(kW, kH, 100.37, true, 0.8, kNoise, static_cast<unsigned>(100 + k)));
        const double dRmsN = rmsVsTruth(pixelsOf(imgOut), vecTruth);
        const double dExpect = dRms1 / std::sqrt(static_cast<double>(nN));
        INFO("N=" << nN << " 残差 RMS = " << dRmsN << "，单帧 " << dRms1 << "，理论 1/√N ≈ " << dExpect);
        CHECK(dRmsN < dRms1 * 0.8);          // 确实降了（分辨力：没生效的话这条先红）
        CHECK(dRmsN < dExpect * 1.35);       // 降到了 √N 该有的量级
        // 攒满那一帧过后计数归零，下一组从头开始
        CHECK(tab.scalar("预处理.frameCount")[0].toInt() == 0);
    }
}

// ============================================================================
// ② 「保持」语义
// ============================================================================
// 20260913 ZJH 三条：第一组攒满之前**原样出当前帧**（下游每帧都要图，不能等）；攒满那一帧起
// 输出换成平均图；之后到下一组攒满之前**一直是同一张**（内容逐字节不变）。
// 这一条挡的是「组满就重置、组内输出部分平均」那种实现——那样画质每 N 帧从好跌回一帧的水平，
// 现场看到的是周期性脉动
TEST_CASE("预处理 ②: 帧平均的保持语义——攒满前出原帧、攒满后一直出同一张") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadPreprocess(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("frameAvg", 4);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tab;

    std::vector<std::uint8_t> vecFirstAvg;
    for (int k = 0; k < 4; ++k) {
        const HImage imgIn = renderStepEdge(kW, kH, 100.37, true, 0.8, 10.0, static_cast<unsigned>(k + 1));
        const std::vector<std::uint8_t> vecIn = pixelsOf(imgIn);
        const std::vector<std::uint8_t> vecOut = pixelsOf(runOnce(pTool.get(), tab, imgIn));
        if (k < 3) {
            CHECK(vecOut == vecIn);                                     // 还没攒满：原样出当前帧
            CHECK(tab.scalar("预处理.frameCount")[0].toInt() == k + 1);
        } else {
            CHECK(vecOut != vecIn);                                     // 攒满：换成平均图
            CHECK(tab.scalar("预处理.frameCount")[0].toInt() == 0);     // 计数归零，开下一组
            vecFirstAvg = vecOut;
        }
    }
    REQUIRE_FALSE(vecFirstAvg.empty());
    // 下一组的前 3 帧：输出必须**一直是刚才那张平均图**（保持），而不是新来的帧
    for (int k = 0; k < 3; ++k) {
        const HImage imgIn = renderStepEdge(kW, kH, 100.37, true, 0.8, 10.0, static_cast<unsigned>(50 + k));
        const std::vector<std::uint8_t> vecOut = pixelsOf(runOnce(pTool.get(), tab, imgIn));
        CHECK(vecOut == vecFirstAvg);
    }
    // 改参数要把攒到一半的那组作废：张数变了，两套设定下的帧不能混进同一张平均图
    ps.set("frameAvg", 8);
    REQUIRE(pTool->applyParams(ps, &strErr));
    const HImage imgIn = renderStepEdge(kW, kH, 100.37, true, 0.8, 10.0, 99);
    CHECK(pixelsOf(runOnce(pTool.get(), tab, imgIn)) == pixelsOf(imgIn));   // 回到「原样出帧」
    CHECK(tab.scalar("预处理.frameCount")[0].toInt() == 1);
}

// ============================================================================
// ③ 四段 HALCON 流水与直接调 HALCON 逐字节相同
// ============================================================================
// 20260913 ZJH 每一段单独开，拿算子的输出与「我自己直接调同一个 HALCON 算子」的结果比**逐字节**。
// 这条挡的是参数传错：尤其中值那段（界面给边长、HALCON 要半径）与形态学那四个（参数序是
// (MaskHeight, MaskWidth)，高在前，与 mean_image 相反）——正方形掩码下写反了看不出来，
// 所以这里特意用一张**非对称**的图，任何坐标轴上的错位都会体现在字节比较上
TEST_CASE("预处理 ③: 各段与直接调 HALCON 的结果逐字节相同") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadPreprocess(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;
    // 非对称场景：横向阶跃 + 一个偏置的亮块，行列方向的行为不同
    HImage img = renderStepEdge(kW, kH, 100.37, true, 0.8, 6.0, 7);
    {
        HRegion blk; blk.GenRectangle1(30.0, 60.0, 50.0, 150.0);
        img = img.PaintRegion(blk, 235.0, "fill");
    }

    auto expectSame = [&](const ParamSet& ps, const HImage& imgExpect, const char* szWhat) {
        QString strLocalErr;
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strLocalErr), strLocalErr.toStdString());
        const std::vector<std::uint8_t> vecGot = pixelsOf(runOnce(pTool.get(), tab, img));
        const std::vector<std::uint8_t> vecExp = pixelsOf(imgExpect);
        INFO(szWhat);
        CHECK(vecGot == vecExp);
    };

    { ParamSet ps; ps.set("shading", QStringLiteral("illuminate")); ps.set("shadingMask", 51); ps.set("shadingFactor", 0.8);
      expectSame(ps, img.Illuminate(51, 51, 0.8), "阴影校正 illuminate(51,51,0.8)"); }
    { ParamSet ps; ps.set("denoise", QStringLiteral("mean")); ps.set("denoiseMask", 7);
      expectSame(ps, img.MeanImage(7, 7), "去噪 mean 7"); }
    { ParamSet ps; ps.set("denoise", QStringLiteral("median")); ps.set("denoiseMask", 7);
      // 界面给边长 7 ⇒ 半径 (7−1)/2 = 3。写错换算这条立刻红
      expectSame(ps, img.MedianImage(HString("circle"), 3, HTuple("mirrored")), "去噪 median 边长7→半径3"); }
    { ParamSet ps; ps.set("denoise", QStringLiteral("gauss")); ps.set("gaussSize", 9);
      expectSame(ps, img.GaussFilter(9), "去噪 gauss 9"); }
    { ParamSet ps; ps.set("enhance", QStringLiteral("emphasize")); ps.set("enhanceMask", 9); ps.set("enhanceFactor", 1.5);
      expectSame(ps, img.Emphasize(9, 9, 1.5), "增强 emphasize(9,9,1.5)"); }
    { ParamSet ps; ps.set("enhance", QStringLiteral("equHisto"));
      expectSame(ps, img.EquHistoImage(), "增强 equHisto"); }
    { ParamSet ps; ps.set("enhance", QStringLiteral("scaleMax"));
      expectSame(ps, img.ScaleImageMax(), "增强 scaleMax"); }
    { ParamSet ps; ps.set("morph", QStringLiteral("open")); ps.set("morphMask", 5);
      expectSame(ps, img.GrayOpeningRect(5, 5), "形态学 open 5"); }
    { ParamSet ps; ps.set("morph", QStringLiteral("close")); ps.set("morphMask", 5);
      expectSame(ps, img.GrayClosingRect(5, 5), "形态学 close 5"); }
    { ParamSet ps; ps.set("morph", QStringLiteral("dilate")); ps.set("morphMask", 3);
      expectSame(ps, img.GrayDilationRect(3, 3), "形态学 dilate 3"); }
    { ParamSet ps; ps.set("morph", QStringLiteral("erode")); ps.set("morphMask", 3);
      expectSame(ps, img.GrayErosionRect(3, 3), "形态学 erode 3"); }

    // 多段串起来：顺序必须是 阴影 → 去噪 → 增强 → 形态学
    // 20260913 ZJH 这条是「定序」这个设计决定的回归保护：把四段同时打开，拿算子输出与按这个顺序
    // 手工串起来的 HALCON 链比。顺序一旦被改动（比如有人把增强挪到去噪之前），这条立刻红
    {
        ParamSet ps;
        ps.set("shading", QStringLiteral("illuminate")); ps.set("shadingMask", 31); ps.set("shadingFactor", 1.0);
        ps.set("denoise", QStringLiteral("gauss")); ps.set("gaussSize", 5);
        ps.set("enhance", QStringLiteral("emphasize")); ps.set("enhanceMask", 7); ps.set("enhanceFactor", 1.0);
        ps.set("morph", QStringLiteral("close")); ps.set("morphMask", 3);
        const HImage imgExpect = img.Illuminate(31, 31, 1.0).GaussFilter(5).Emphasize(7, 7, 1.0).GrayClosingRect(3, 3);
        expectSame(ps, imgExpect, "四段串联：阴影→去噪→增强→形态学");
    }
    // 全关：输出必须与输入**逐字节相同**（不是「差不多」——不该有任何多余的拷贝或转换）
    { ParamSet ps; expectSame(ps, img, "全关：原样透传"); }
}

// ============================================================================
// ④ 灰度统计
// ============================================================================
TEST_CASE("预处理 ④: mean/deviation 与独立参考实现一致，且统计的是处理之后的图") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadPreprocess(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;
    const HImage img = renderStepEdge(kW, kH, 100.37, true, 0.8, 5.0, 3);

    // 全关：统计的就是输入图本身
    {
        ParamSet ps;
        REQUIRE(pTool->applyParams(ps, &strErr));
        runOnce(pTool.get(), tab, img);
        const std::vector<std::uint8_t> vec = pixelsOf(img);
        // 与内核完全独立的参考实现（朴素双精度累加）
        double dSum = 0.0, dSumSq = 0.0;
        for (std::uint8_t v : vec) { dSum += v; dSumSq += static_cast<double>(v) * v; }
        const double dN = static_cast<double>(vec.size());
        const double dMean = dSum / dN;
        const double dStd = std::sqrt(dSumSq / dN - dMean * dMean);
        CHECK(tab.scalar("预处理.mean")[0].toDouble() == doctest::Approx(dMean).epsilon(1e-9));
        CHECK(tab.scalar("预处理.deviation")[0].toDouble() == doctest::Approx(dStd).epsilon(1e-9));
    }
    // 开一段会明显改变分布的处理（直方图均衡）：统计必须跟着变，证明统计的是**处理之后**的图
    {
        const double dMeanBefore = tab.scalar("预处理.mean")[0].toDouble();
        ParamSet ps;
        ps.set("enhance", QStringLiteral("equHisto"));
        REQUIRE(pTool->applyParams(ps, &strErr));
        runOnce(pTool.get(), tab, img);
        const double dMeanAfter = tab.scalar("预处理.mean")[0].toDouble();
        INFO("均值 处理前=" << dMeanBefore << " 处理后=" << dMeanAfter);
        CHECK(std::fabs(dMeanAfter - dMeanBefore) > 1.0);
        // 均衡之后的均值应当接近量程中点，标准差显著变大（这是直方图均衡的定义性行为）
        CHECK(tab.scalar("预处理.deviation")[0].toDouble() > 40.0);
    }
}

// ============================================================================
// ⑤ 参数校验、非 byte 图、往返
// ============================================================================
TEST_CASE("预处理 ⑤: 四处奇数掩码校验、非 byte 图开帧平均要拒绝、无输入图 BadInput、往返") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadPreprocess(registry);
    REQUIRE(pTool);
    QString strErr;

    // 四处奇数掩码：只在**那一段真的开着**时才校验（关着的段留个偶数值不该拦住保存）
    struct Case { const char* szStage; const char* szValue; const char* szMaskKey; };
    const Case cases[] = {
        {"shading", "illuminate", "shadingMask"},
        {"denoise", "mean",       "denoiseMask"},
        {"enhance", "emphasize",  "enhanceMask"},
        {"morph",   "open",       "morphMask"},
    };
    for (const Case& c : cases) {
        ParamSet ps;
        ps.set(QLatin1String(c.szMaskKey), 8);           // 偶数
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());   // 该段关着 ⇒ 放行
        ps.set(QLatin1String(c.szStage), QString::fromLatin1(c.szValue));
        INFO("段 " << c.szStage << " 开启后，偶数掩码 " << c.szMaskKey << " 必须被拒");
        CHECK_FALSE(pTool->applyParams(ps, &strErr));
        CHECK(strErr.contains(QStringLiteral("奇数")));
        ps.set(QLatin1String(c.szMaskKey), 9);
        CHECK(pTool->applyParams(ps, &strErr));           // 改成奇数立刻能过（拒绝 = 一个字都没改）
    }

    ResultTable tab;
    // 非 byte 图 + 帧平均：必须明确拒绝，不能悄悄跳过（用户会以为开了其实没开）
    {
        ParamSet ps;
        ps.set("frameAvg", 4);
        REQUIRE(pTool->applyParams(ps, &strErr));
        HImage imgReal; imgReal.GenImageConst("real", 64, 64);
        ToolStatus st = ToolStatus::Ok;
        runOnce(pTool.get(), tab, imgReal, &st);
        CHECK(st == ToolStatus::ConfigError);
    }
    // 无输入图：BadInput，报文点名缺哪个键
    {
        ParamSet ps;
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable empty;
        RunContext rc; rc.pTable = &empty;
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("预处理");
        CHECK(pTool->run(ctx) == ToolStatus::BadInput);
        CHECK(ctx.strError.contains(QStringLiteral("图像源.image")));
    }
    // 往返逐位一致
    {
        ParamSet ps;
        ps.set("frameAvg", 8);
        ps.set("shading", QStringLiteral("illuminate")); ps.set("shadingMask", 61);
        ps.set("denoise", QStringLiteral("median")); ps.set("denoiseMask", 9);
        ps.set("enhance", QStringLiteral("emphasize")); ps.set("enhanceMask", 11); ps.set("enhanceFactor", 2.0);
        ps.set("morph", QStringLiteral("erode")); ps.set("morphMask", 7);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        QJsonObject o; pTool->save(o);
        CHECK(o.value("frameAvg").toInt() == 8);
        CHECK(o.value("denoiseMask").toInt() == 9);
        CHECK(o.value("enhanceFactor").toDouble() == doctest::Approx(2.0));
        std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("Preprocess"));
        pOther->load(o);
        QJsonObject o2; pOther->save(o2);
        CHECK(o2 == o);
    }
}
