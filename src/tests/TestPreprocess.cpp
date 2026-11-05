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
HImage runOnce(ITool* pTool, ResultTable& table, const HImage& imgIn, ToolStatus* pStatus = nullptr, QString* pErr = nullptr) {
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), imgIn);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("预处理");
    const ToolStatus st = pTool->run(ctx);
    if (pStatus) *pStatus = st;
    else REQUIRE(st == ToolStatus::Ok);
    if (pErr) *pErr = ctx.strError;   // 20261021 ZJH Q16c 评审：失败路径要核原因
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

TEST_CASE("Q16c-P4 preprocess gray map: invert, gain / offset, 8-bit scaled / clipped and range-to-8-bit from a region or fixed values with expansion") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadPreprocess(registry);
    REQUIRE(pTool);
    // 20261021 ZJH 左半 50、右半 150 的 byte 图
    HImage img;
    img.GenImageConst("byte", 200, 100);
    HRegion right;
    right.GenRectangle1(0.0, 100.0, 99.0, 199.0);
    img = img.ScaleImage(0.0, 50.0).PaintRegion(right, 150.0, HTuple("fill"));
    QString strErr;
    auto fnRun = [&](const ParamSet& ps, const HImage& in, ResultTable* pT) {
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        return runOnce(pTool.get(), *pT, in);
    };
    ParamSet ps;
    ps.set(QStringLiteral("grayMap"), QStringLiteral("invert"));
    ResultTable t1;
    HImage out = fnRun(ps, img, &t1);
    CHECK(out.GetGrayval(10, 10)[0].D() == doctest::Approx(205.0));   // 20261021 ZJH 255 − 50
    CHECK(std::isnan(t1.scalar(QStringLiteral("预处理.grayLo"))[0].toDouble()));
    ps.set(QStringLiteral("grayMap"), QStringLiteral("gainOffset"));
    ps.set(QStringLiteral("gain"), 2.0);
    ps.set(QStringLiteral("offset"), -20.0);
    ResultTable t2;
    out = fnRun(ps, img, &t2);
    CHECK(out.GetGrayval(10, 10)[0].D() == doctest::Approx(80.0));    // 20261021 ZJH 50 × 2 − 20
    CHECK(out.GetGrayval(10, 150)[0].D() == doctest::Approx(255.0));  // 20261021 ZJH 150 × 2 − 20 = 280 截到 255
    // 20261021 ZJH 16 位图（0 / 4000）转 8 位：拉伸 = 0 / 255；截断 = 0 / 255（4000 截到 255）；按区间（指定 0–4000、外扩 0）= 0 / 255
    HImage img16;
    img16.GenImageConst("uint2", 200, 100);
    img16 = img16.PaintRegion(right, 4000.0, HTuple("fill"));
    ps.set(QStringLiteral("grayMap"), QStringLiteral("byteScaled"));
    ResultTable t3;
    out = fnRun(ps, img16, &t3);
    CHECK(QString::fromUtf8(out.GetImageType().S().Text()) == QStringLiteral("byte"));
    CHECK(out.GetGrayval(10, 150)[0].D() == doctest::Approx(255.0));
    ps.set(QStringLiteral("grayMap"), QStringLiteral("range8"));
    ps.set(QStringLiteral("rangeSource"), QStringLiteral("fixed"));
    ps.set(QStringLiteral("rangeMin"), 0.0);
    ps.set(QStringLiteral("rangeMax"), 8000.0);
    ResultTable t4;
    out = fnRun(ps, img16, &t4);
    CHECK(out.GetGrayval(10, 150)[0].D() == doctest::Approx(127.5).epsilon(0.01));   // 20261021 ZJH 4000 / 8000 × 255
    CHECK(t4.scalar(QStringLiteral("预处理.grayHi"))[0].toDouble() == doctest::Approx(8000.0));
    // 20261021 ZJH 区域里量：区域罩住左右两半 → 区间 [50, 150]，外扩 10% → 外扩量 10、两头各 5（同 MERLIC）→ [45, 155]
    ps.set(QStringLiteral("rangeSource"), QStringLiteral("roi"));
    ps.set(QStringLiteral("rangeRoi"), QVariantMap{{QStringLiteral("r1"), 0.0}, {QStringLiteral("c1"), 0.0}, {QStringLiteral("r2"), 99.0}, {QStringLiteral("c2"), 199.0}});
    ps.set(QStringLiteral("rangeExpand"), 10.0);
    ResultTable t5;
    out = fnRun(ps, img, &t5);
    CHECK(t5.scalar(QStringLiteral("预处理.grayLo"))[0].toDouble() == doctest::Approx(45.0));
    CHECK(t5.scalar(QStringLiteral("预处理.grayHi"))[0].toDouble() == doctest::Approx(155.0));
    CHECK(out.GetGrayval(10, 10)[0].D() == doctest::Approx(11.59).epsilon(0.1));   // 20261021 ZJH (50 − 45) / 110 × 255
    CHECK(t5.scalar(QStringLiteral("预处理.scaleMult"))[0].toDouble() == doctest::Approx(255.0 / 110.0));   // 20261021 ZJH 评审 B-7：g' = g × 系数 + 偏移
    CHECK(t5.scalar(QStringLiteral("预处理.scaleAdd"))[0].toDouble() == doctest::Approx(-45.0 * 255.0 / 110.0));
    // 20261021 ZJH 评审 B-4：缺省整幅里量（区域框只罩左半也不影响）→ [50, 150]
    ParamSet psImg;
    psImg.set(QStringLiteral("grayMap"), QStringLiteral("range8"));
    psImg.set(QStringLiteral("rangeRoi"), QVariantMap{{QStringLiteral("r1"), 0.0}, {QStringLiteral("c1"), 0.0}, {QStringLiteral("r2"), 99.0}, {QStringLiteral("c2"), 50.0}});
    ResultTable t5b;
    out = fnRun(psImg, img, &t5b);
    CHECK(t5b.scalar(QStringLiteral("预处理.grayLo"))[0].toDouble() == doctest::Approx(50.0));
    CHECK(t5b.scalar(QStringLiteral("预处理.grayHi"))[0].toDouble() == doctest::Approx(150.0));
    CHECK(out.GetGrayval(10, 150)[0].D() == doctest::Approx(255.0));
    // 20261021 ZJH 评审 A-6：彩图三个通道合起来量（R 50 / 150、G 20、B 220 → [20, 220]），三个通道都按它缩放、不截掉
    HImage imgG, imgB;
    imgG.GenImageConst("byte", 200, 100);
    imgG = imgG.ScaleImage(0.0, 20.0);
    imgB.GenImageConst("byte", 200, 100);
    imgB = imgB.ScaleImage(0.0, 220.0);
    const HImage imgRgb = img.Compose3(imgG, imgB);
    ResultTable t5c;
    out = fnRun(psImg, imgRgb, &t5c);
    CHECK(t5c.scalar(QStringLiteral("预处理.grayLo"))[0].toDouble() == doctest::Approx(20.0));
    CHECK(t5c.scalar(QStringLiteral("预处理.grayHi"))[0].toDouble() == doctest::Approx(220.0));
    CHECK(out.CountChannels().L() == 3);
    CHECK(out.AccessChannel(3).GetGrayval(10, 10)[0].D() == doctest::Approx(255.0));   // 20261021 ZJH B 220 → 255（只按 R 量会是 [50, 150]、220 截平也是 255，所以再看 G）
    CHECK(out.AccessChannel(2).GetGrayval(10, 10)[0].D() == doctest::Approx(0.0));     // 20261021 ZJH G 20 → 0（只按 R 量也会截成 0）
    CHECK(out.AccessChannel(1).GetGrayval(10, 10)[0].D() == doctest::Approx(38.25).epsilon(0.05));   // 20261021 ZJH R 50 → (50 − 20) / 200 × 255；只按 R 量会是 0
    // 20261021 ZJH 评审 A-6：区域整个在图外 → 配置错、说在图外；区域没面积 → 参数当场拒
    ps.set(QStringLiteral("rangeRoi"), QVariantMap{{QStringLiteral("r1"), 500.0}, {QStringLiteral("c1"), 500.0}, {QStringLiteral("r2"), 600.0}, {QStringLiteral("c2"), 600.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t5d;
    ToolStatus stOut = ToolStatus::Ok;
    QString strOut;
    runOnce(pTool.get(), t5d, img, &stOut, &strOut);
    CHECK(stOut == ToolStatus::ConfigError);
    CHECK(strOut.contains(QStringLiteral("图外")));   // 20261021 ZJH 不是「灰度一样」
    ps.set(QStringLiteral("rangeRoi"), QVariantMap{{QStringLiteral("r1"), 50.0}, {QStringLiteral("c1"), 10.0}, {QStringLiteral("r2"), 40.0}, {QStringLiteral("c2"), 90.0}});
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    // 20261021 ZJH 评审 B-14：截断转 8 位——16 位图里 100 留 100（拉伸档会变成 100 / 4000 × 255 ≈ 6），4000 截到 255
    HImage img16b = img16;
    HRegion topLeft;
    topLeft.GenRectangle1(0.0, 0.0, 9.0, 9.0);
    img16b = img16b.PaintRegion(topLeft, 100.0, HTuple("fill"));
    ParamSet psClip;
    psClip.set(QStringLiteral("grayMap"), QStringLiteral("byteClipped"));
    ResultTable t5e;
    out = fnRun(psClip, img16b, &t5e);
    CHECK(QString::fromUtf8(out.GetImageType().S().Text()) == QStringLiteral("byte"));
    CHECK(out.GetGrayval(5, 5)[0].D() == doctest::Approx(100.0));
    CHECK(out.GetGrayval(10, 150)[0].D() == doctest::Approx(255.0));
    CHECK(out.GetGrayval(50, 50)[0].D() == doctest::Approx(0.0));
    psClip.set(QStringLiteral("grayMap"), QStringLiteral("byteScaled"));
    ResultTable t5f;
    out = fnRun(psClip, img16b, &t5f);
    CHECK(out.GetGrayval(5, 5)[0].D() < 10.0);   // 20261021 ZJH 拉伸档：100 落到 6 左右
    ps.set(QStringLiteral("rangeRoi"), QVariantMap{{QStringLiteral("r1"), 0.0}, {QStringLiteral("c1"), 0.0}, {QStringLiteral("r2"), 99.0}, {QStringLiteral("c2"), 199.0}});
    // 20261021 ZJH 区域里灰度一样平：配置问题（说原因），不是 HALCON 原话
    ps.set(QStringLiteral("rangeRoi"), QVariantMap{{QStringLiteral("r1"), 0.0}, {QStringLiteral("c1"), 0.0}, {QStringLiteral("r2"), 50.0}, {QStringLiteral("c2"), 50.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t6;
    ToolStatus st = ToolStatus::Ok;
    runOnce(pTool.get(), t6, img, &st);
    CHECK(st == ToolStatus::ConfigError);
    // 20261021 ZJH 指定区间上限不大于下限：参数当场拒
    ps.set(QStringLiteral("rangeSource"), QStringLiteral("fixed"));
    ps.set(QStringLiteral("rangeMin"), 100.0);
    ps.set(QStringLiteral("rangeMax"), 100.0);
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    // 20261021 ZJH 往返
    ps.set(QStringLiteral("rangeMax"), 300.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o1;
    pTool->save(o1);
    std::unique_ptr<ITool> pTool2 = loadPreprocess(registry);
    pTool2->load(o1);
    QJsonObject o2;
    pTool2->save(o2);
    CHECK(o1 == o2);
    CHECK(o1.value(QStringLiteral("grayMap")).toString() == QStringLiteral("range8"));
}

// 20261029 ZJH 全仓审核 A5 第 10 条（先红后绿）：帧平均原先只看像素类型（非 byte 拒绝）、不看通道数——彩色相机（图像源关了「转灰度」）
// + frameAvg ≥ 2 时 GetImagePointer1 只取第 1 通道（R），前 N−1 帧出原彩图，攒满那一帧起悄悄变成单通道 R 平均图，
// 下游颜色提取 / 颜色识别从第 N 帧起报「要彩色图」，灰度算子突然改看 R 通道。「悄悄跳过不如明确拒绝」那条原则同样适用
TEST_CASE("预处理 A5-10: 帧平均遇多通道 byte 图要拒绝——不许攒满后悄悄变成只平均第 1 通道的单通道图") {
    ToolRegistry registry;                                                     // 20261029 ZJH 本用例独占的注册表
    std::unique_ptr<ITool> pTool = loadPreprocess(registry);                   // 20261029 ZJH 被测实例
    REQUIRE(pTool);
    QString strErr;                                                            // 20261029 ZJH applyParams 的拒绝原因
    ParamSet ps;                                                               // 20261029 ZJH 只开帧平均
    ps.set("frameAvg", 2);                                                     // 20261029 ZJH 两帧一组：第 2 帧就攒满
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    // 20261029 ZJH 三通道 byte 彩图：R 40、G 120、B 200（三个通道各不相同，混成一个通道一眼可见）
    HImage hoR, hoG, hoB;                                                      // 20261029 ZJH 三个通道
    hoR.GenImageConst("byte", 64, 48); hoR = hoR.ScaleImage(0.0, 40.0);        // 20261029 ZJH R
    hoG.GenImageConst("byte", 64, 48); hoG = hoG.ScaleImage(0.0, 120.0);       // 20261029 ZJH G
    hoB.GenImageConst("byte", 64, 48); hoB = hoB.ScaleImage(0.0, 200.0);       // 20261029 ZJH B
    const HImage hoColor = hoR.Compose3(hoG, hoB);                             // 20261029 ZJH 合成三通道彩图
    REQUIRE(hoColor.CountChannels().L() == 3);                                 // 20261029 ZJH 前提：真是三通道
    ResultTable tab;                                                           // 20261029 ZJH 同一张表连跑两帧（攒满那一帧是第 2 帧）
    for (int nFrame = 1; nFrame <= 2; ++nFrame) {
        CAPTURE(nFrame);
        ToolStatus st = ToolStatus::Ok;                                        // 20261029 ZJH 本帧状态
        QString strRunErr;                                                     // 20261029 ZJH 本帧报文
        const HImage hoOut = runOnce(pTool.get(), tab, hoColor, &st, &strRunErr);   // 20261029 ZJH 跑一帧
        INFO("第 " << nFrame << " 帧：状态 " << static_cast<int>(st) << "，报文 " << strRunErr.toStdString()
             << "，输出通道数 " << (hoOut.IsInitialized() ? hoOut.CountChannels().L() : -1));
        // 20261029 ZJH 关键判据：两帧都明确拒绝（修前第 1 帧 Ok 出彩图、第 2 帧 Ok 出单通道 R 平均图）
        CHECK(st == ToolStatus::ConfigError);
        CHECK(strRunErr.contains(QStringLiteral("通道")));                     // 20261029 ZJH 说清是通道数的问题
    }
    // 20261029 ZJH 关掉帧平均：同一张彩图原样放行（拒绝只针对帧平均，不是不收彩图）
    ps.set("frameAvg", 1);                                                     // 20261029 ZJH 关帧平均
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tabOff;                                                        // 20261029 ZJH 新表
    const HImage hoOff = runOnce(pTool.get(), tabOff, hoColor);                // 20261029 ZJH 必须 Ok（runOnce 内 REQUIRE）
    CHECK(hoOff.CountChannels().L() == 3);                                     // 20261029 ZJH 彩图原样出去
}

// 20261029 ZJH 审核 P3b1（P2d2 相邻报告，先红后绿）：输出统计 mean / deviation 原先经 GetImagePointer1 只扫第 1 通道（R）——
// 彩色相机（图像源关了「转灰度」）上蓝光 / 绿光的增益漂了，这两个数纹丝不动，「照明 / 增益有没有漂」那条用途落空。
// 改为全部通道的样本合起来统计（与本节点第⑥段「彩图三个通道合起来量区间」同一口径）。判据：R 40 / G 120 / B 200 各一半亮暗格的彩图，
// 均值与标准差等于三个通道全部像素一起朴素累加的参考值（修前均值只有 R 通道的值）；只把蓝通道整体提亮，均值必须跟着变
TEST_CASE("预处理 P3b1: 彩图的 mean / deviation 按全部通道合起来统计，不是只看第 1 通道") {
    ToolRegistry registry;                                                     // 20261029 ZJH 本用例独占的注册表
    std::unique_ptr<ITool> pTool = loadPreprocess(registry);                   // 20261029 ZJH 被测实例
    REQUIRE(pTool);                                                            // 20261029 ZJH 插件里必须有预处理
    QString strErr;                                                            // 20261029 ZJH applyParams 的拒绝原因
    REQUIRE_MESSAGE(pTool->applyParams(ParamSet(), &strErr), strErr.toStdString());   // 20261029 ZJH 全关：输出 = 输入
    // 20261029 ZJH 造一个通道：底灰 dBase，左半边再加 30（每个通道内部也有波动，标准差不是纯通道间差）
    auto channelOf = [](double dBase) {
        HImage hoCh; hoCh.GenImageConst("byte", 64, 48);                       // 20261029 ZJH 64×48 全 0
        hoCh = hoCh.ScaleImage(0.0, dBase);                                    // 20261029 ZJH 整幅填底灰
        HRegion hoLeft; hoLeft.GenRectangle1(0.0, 0.0, 47.0, 31.0);           // 20261029 ZJH 左半边
        return hoCh.PaintRegion(hoLeft, dBase + 30.0, "fill");                 // 20261029 ZJH 左半边 +30
    };
    // 20261029 ZJH 朴素参考：三个通道全部像素一起累加
    auto refStats = [](const HImage& hoImg, double* pMean, double* pStd) {
        double dSum = 0.0, dSumSq = 0.0, dN = 0.0;                             // 20261029 ZJH 和、平方和、样本数
        // 20261029 ZJH 逐通道
        for (Hlong k = 1; k <= hoImg.CountChannels().L(); ++k) {
            const std::vector<std::uint8_t> vec = pixelsOf(hoImg.AccessChannel(k));   // 20261029 ZJH 这一通道的像素
            // 20261029 ZJH 逐像素累加
            for (std::uint8_t v : vec) { dSum += v; dSumSq += static_cast<double>(v) * v; }
            dN += static_cast<double>(vec.size());                             // 20261029 ZJH 样本数
        }
        *pMean = dSum / dN;                                                    // 20261029 ZJH 均值
        *pStd = std::sqrt(dSumSq / dN - *pMean * *pMean);                      // 20261029 ZJH 总体标准差（与节点同式）
    };
    const HImage hoColor = channelOf(40.0).Compose3(channelOf(120.0), channelOf(200.0));   // 20261029 ZJH R 40 / G 120 / B 200
    REQUIRE(hoColor.CountChannels().L() == 3);                                 // 20261029 ZJH 前提：真是三通道
    ResultTable tab;                                                           // 20261029 ZJH 结果表
    runOnce(pTool.get(), tab, hoColor);                                        // 20261029 ZJH 跑一帧（必须 Ok）
    double dMean = 0.0, dStd = 0.0;                                            // 20261029 ZJH 参考值
    refStats(hoColor, &dMean, &dStd);                                          // 20261029 ZJH 三通道合起来算
    const double dGotMean = tab.scalar("预处理.mean")[0].toDouble();           // 20261029 ZJH 节点给的均值
    const double dGotStd = tab.scalar("预处理.deviation")[0].toDouble();       // 20261029 ZJH 节点给的标准差
    INFO("节点 mean=" << dGotMean << " deviation=" << dGotStd << "；参考 mean=" << dMean << " deviation=" << dStd);
    // 20261029 ZJH 关键判据：与三通道合起来的参考一致（修前 mean = 55 只是 R 通道、deviation = 15 也只是 R 通道）
    CHECK(dGotMean == doctest::Approx(dMean).epsilon(1e-9));
    CHECK(dGotStd == doctest::Approx(dStd).epsilon(1e-9));
    // 20261029 ZJH 只把蓝通道整体提亮 20（R 不动）：均值必须跟着涨 20/3（修前只看 R，纹丝不动）
    const HImage hoBlueUp = channelOf(40.0).Compose3(channelOf(120.0), channelOf(220.0));   // 20261029 ZJH B 200 → 220
    runOnce(pTool.get(), tab, hoBlueUp);                                       // 20261029 ZJH 再跑一帧
    CHECK(tab.scalar("预处理.mean")[0].toDouble() == doctest::Approx(dGotMean + 20.0 / 3.0).epsilon(1e-9));
    // 20261029 ZJH 对照：单通道图照旧（逐字等于原来的单通道统计）
    const HImage hoGray = channelOf(40.0);                                     // 20261029 ZJH 单通道
    runOnce(pTool.get(), tab, hoGray);                                         // 20261029 ZJH 跑一帧
    refStats(hoGray, &dMean, &dStd);                                           // 20261029 ZJH 单通道参考
    CHECK(tab.scalar("预处理.mean")[0].toDouble() == doctest::Approx(dMean).epsilon(1e-9));
    CHECK(tab.scalar("预处理.deviation")[0].toDouble() == doctest::Approx(dStd).epsilon(1e-9));
}
