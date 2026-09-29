// 20260916 ZJH M6e P1 表面纹理。每一档都用「缺陷相对背景的可分性」当判据，不是「跑通了」：
//   可分性 = |缺陷区均值 − 背景区均值| ÷ 背景区标准差。增强的意义就是把这个比值抬上去——
//   背景的纹理/渐变被压掉（分母降），缺陷还在（分子留）。每档各一张按书里案例造的合成图：
//   ① 高斯差分带通（书 16.5）：渐变照明 + 细噪点 + 一块污染；
//   ② 正弦带通（书 16.4）：细周期条纹 + 一块缺陷；
//   ③ 顶帽（书 8.3）：大块亮区 + 细亮线，顶帽留细线去大块；
//   ④ Laws（书 7.4）：竖条纹区 vs 平区，滤波响应必须分得开；
//   ⑤ 共生矩阵（书 9.3 表 9.1）：花区能量低/对比度高，平区反之；
//   ⑥ 关档恒等、奇数宽度、出图、判定四条、JSON 往返。
#include <doctest/doctest.h>
#include "BaseTransform.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>
#include <random>
using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;
namespace {
std::unique_ptr<ITool> loadSt(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("SurfaceTexture"));
}
// 用 byte 缓冲直接造图：合成图要精确可控（渐变、条纹、噪声），走 HALCON 画图算子反而绕
struct Canvas {
    int w, h; std::vector<unsigned char> px;
    Canvas(int W, int H, int v) : w(W), h(H), px(static_cast<size_t>(W) * H, static_cast<unsigned char>(v)) {}
    void set(int r, int c, double v) { px[static_cast<size_t>(r) * w + c] = static_cast<unsigned char>(std::clamp(v, 0.0, 255.0)); }
    double get(int r, int c) const { return px[static_cast<size_t>(r) * w + c]; }
    HImage image() const { return HImage("byte", w, h, const_cast<unsigned char*>(px.data())); }
};
// 缺陷区与背景区的可分性：|均值差| / 背景 std。背景区取一个远离缺陷的大块
double separability(const HImage& img, int dr1, int dc1, int dr2, int dc2, int br1, int bc1, int br2, int bc2) {
    HRegion d; d.GenRectangle1(dr1, dc1, dr2, dc2);
    HRegion b; b.GenRectangle1(br1, bc1, br2, bc2);
    HTuple hdDev, hbDev;
    const double dMean = d.Intensity(img, &hdDev)[0].D();
    const double bMean = b.Intensity(img, &hbDev)[0].D();
    const double bDev = std::max(hbDev[0].D(), 1e-6);
    return std::fabs(dMean - bMean) / bDev;
}
void runOn(ITool* pTool, const HImage& img, ResultTable& tab) {
    tab.setImage("图像源", "image", img);
    RunContext rc; rc.pTable = &tab;
    ToolContext ctx(rc); ctx.strNode = "纹理";
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
}
double res(ResultTable& t, const char* k) {
    const QVariantList l = t.scalar(QStringLiteral("纹理.") + QLatin1String(k));
    return l.isEmpty() ? std::numeric_limits<double>::quiet_NaN() : l[0].toDouble();
}
ParamSet baseParams(const char* szMode) {
    ParamSet ps;
    ps.set("mode", QString::fromLatin1(szMode));
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 20.0}, {"c1", 20.0}, {"r2", 491.0}, {"c2", 491.0}});
    return ps;
}
}   // namespace

TEST_CASE("表面纹理: 高斯差分带通——渐变照明 + 细噪点里的污染块，可分性必须明显抬升（书 16.5）") {
    ToolRegistry registry; std::unique_ptr<ITool> pTool = loadSt(registry); REQUIRE(pTool);
    // 512×512：左→右 40→200 的线性渐变，叠 ±25 的均匀噪声，中心放一块 30×30 暗 60 的污染
    Canvas cv(512, 512, 0);
    std::mt19937 rng(7); std::uniform_int_distribution<int> noise(-25, 25);
    for (int r = 0; r < 512; ++r) for (int c = 0; c < 512; ++c) cv.set(r, c, 40.0 + 160.0 * c / 511.0 + noise(rng));
    for (int r = 241; r <= 270; ++r) for (int c = 241; c <= 270; ++c) cv.set(r, c, cv.get(r, c) - 60.0);
    const HImage img = cv.image();
    const double dBefore = separability(img, 241, 241, 270, 270, 40, 40, 200, 471);
    QString strErr;
    ParamSet ps = baseParams("fftDoG"); ps.set("fftSigma", 3.0); ps.set("fftSigmaHigh", 30.0); ps.set("postScale", true);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable t; runOn(pTool.get(), img, t);
    REQUIRE(t.hasImage("纹理.image"));
    const HImage out = t.image("纹理.image");
    CHECK(out.Width() == 512); CHECK(out.Height() == 512);
    const double dAfter = separability(out, 241, 241, 270, 270, 40, 40, 200, 471);
    INFO("可分性 原图 " << dBefore << " → 带通后 " << dAfter);
    // 渐变被压掉后背景 std 大降、污染块还在：可分性至少翻两倍
    CHECK(dAfter > dBefore * 2.0);
    // 跨键校验：带通 σ 大 ≤ 低通 σ 必须拒绝
    ps.set("fftSigmaHigh", 2.0);
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains(QStringLiteral("通带是空的")));
}

TEST_CASE("表面纹理: 正弦带通——细周期条纹里的缺陷块，条纹被压掉、缺陷留下（书 16.4）") {
    ToolRegistry registry; std::unique_ptr<ITool> pTool = loadSt(registry); REQUIRE(pTool);
    // 周期 4 px 的竖条纹（120/180 交替），中心一块 24×24 的暗缺陷 60
    Canvas cv(512, 512, 0);
    for (int r = 0; r < 512; ++r) for (int c = 0; c < 512; ++c) cv.set(r, c, (c / 2) % 2 ? 180.0 : 120.0);
    for (int r = 244; r <= 267; ++r) for (int c = 244; c <= 267; ++c) cv.set(r, c, 60.0);
    const HImage img = cv.image();
    const double dBefore = separability(img, 244, 244, 267, 267, 40, 40, 200, 471);
    QString strErr;
    ParamSet ps = baseParams("fftSin"); ps.set("sinFrequency", 0.2); ps.set("postScale", true);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t; runOn(pTool.get(), img, t);
    const HImage out = t.image("纹理.image");
    const double dAfter = separability(out, 244, 244, 267, 267, 40, 40, 200, 471);
    INFO("可分性 原图 " << dBefore << " → 正弦带通后 " << dAfter);
    CHECK(dAfter > dBefore * 1.5);
}

TEST_CASE("表面纹理: 顶帽——留比结构元小的亮细节、去大块亮区（书 8.3）") {
    ToolRegistry registry; std::unique_ptr<ITool> pTool = loadSt(registry); REQUIRE(pTool);
    // 底 50；一条 3 px 宽的竖亮线（200）在 col 100；一块 80×80 的亮方（200）在右下
    Canvas cv(512, 512, 50);
    for (int r = 20; r < 492; ++r) for (int c = 99; c <= 101; ++c) cv.set(r, c, 200.0);
    for (int r = 300; r < 380; ++r) for (int c = 300; c < 380; ++c) cv.set(r, c, 200.0);
    QString strErr;
    ParamSet ps = baseParams("tophat"); ps.set("seSize", 15); ps.set("postScale", false);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t; runOn(pTool.get(), cv.image(), t);
    const HImage out = t.image("纹理.image");
    HRegion line; line.GenRectangle1(100, 99, 400, 101);
    HRegion block; block.GenRectangle1(320, 320, 360, 360);
    HTuple dv;
    const double dLine = line.Intensity(out, &dv)[0].D();
    const double dBlock = block.Intensity(out, &dv)[0].D();
    INFO("顶帽后：细线均值 " << dLine << "，大块内部均值 " << dBlock);
    CHECK(dLine > 100.0);     // 细线（比 15 px 的结构元窄）被留下，响应≈200−50
    CHECK(dBlock < 10.0);     // 大块（比结构元宽）被当背景去掉
    // 底帽对称：暗线在亮底上
    Canvas cv2(512, 512, 200);
    for (int r = 20; r < 492; ++r) for (int c = 99; c <= 101; ++c) cv2.set(r, c, 50.0);
    ps.set("mode", QStringLiteral("bothat"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t2; runOn(pTool.get(), cv2.image(), t2);
    const HImage out2 = t2.image("纹理.image");
    CHECK(line.Intensity(out2, &dv)[0].D() > 100.0);
}

TEST_CASE("表面纹理: Laws 纹理滤波——竖条纹区响应远高于平区（书 7.4）") {
    ToolRegistry registry; std::unique_ptr<ITool> pTool = loadSt(registry); REQUIRE(pTool);
    // 左半竖条纹（周期 8），右半纯平 128
    Canvas cv(512, 512, 128);
    for (int r = 0; r < 512; ++r) for (int c = 0; c < 256; ++c) cv.set(r, c, (c / 4) % 2 ? 170.0 : 86.0);
    QString strErr;
    ParamSet ps = baseParams("laws"); ps.set("lawsFilter", QStringLiteral("le")); ps.set("lawsShift", 2); ps.set("lawsSize", 5); ps.set("postScale", false);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t; runOn(pTool.get(), cv.image(), t);
    const HImage out = t.image("纹理.image");
    HRegion left; left.GenRectangle1(40, 40, 471, 215);
    HRegion right; right.GenRectangle1(40, 296, 471, 471);
    HTuple dl, dr;
    left.Intensity(out, &dl); right.Intensity(out, &dr);
    INFO("Laws(le) 响应 std：条纹区 " << dl[0].D() << "，平区 " << dr[0].D());
    CHECK(dl[0].D() > dr[0].D() * 5.0);
}

// 20260929 ZJH 16 位图（先红后绿，16 位守护扫描扫出来的）：两处都只收特定类型——
//   ① cooc_feature_image 只收 byte：关增强时 hoOut 还是原图的 16 位，原来整节点 Failed（HALCON #9001）；
//   ② gray_tophat / gray_bothat 要求结构元与图同一像素类型：结构元写死 byte，16 位图进顶帽 / 底帽当场 #9001。
// 非 byte 按「最小..最大拉到 0..255」的 8 位副本算纹理特征；一张正好铺满 0..255 的 8 位图 ×257 成 16 位（0..65535），
// 拉回来逐像素相同——关增强时两遍的四个特征必须一样；顶帽按图的类型造结构元，16 位版照样出结论、输出保留 16 位
TEST_CASE("表面纹理 16 位图: 关增强时 16 位版与 8 位版的共生矩阵四特征一致；顶帽 / 底帽不再 Failed，输出保留 16 位") {
    ToolRegistry registry; std::unique_ptr<ITool> pTool = loadSt(registry); REQUIRE(pTool);
    Canvas cv(200, 200, 130);
    std::mt19937 rng(5); std::uniform_int_distribution<int> tex(0, 255);
    for (int r = 0; r < 200; ++r) for (int c = 0; c < 100; ++c) cv.set(r, c, tex(rng));
    cv.set(0, 0, 0.0); cv.set(0, 1, 255.0);   // 保证正好铺满 0..255
    const HImage img8 = cv.image();
    const HImage img16 = img8.ConvertImageType("uint2").ScaleImage(257.0, 0.0);
    REQUIRE(QString::fromUtf8(img16.GetImageType()[0].S().Text()) == QStringLiteral("uint2"));
    ParamSet ps = baseParams("off");
    ps.set("roiRect1", QVariantMap{{"r1", 10.0}, {"c1", 10.0}, {"r2", 189.0}, {"c2", 189.0}});   // 花区 + 平区
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t8; runOn(pTool.get(), img8, t8);
    ResultTable t16; runOn(pTool.get(), img16, t16);   // 缺陷时 run 返回 Failed，runOn 的 REQUIRE 当场红
    for (const char* k : {"energy", "correlation", "homogeneity", "contrast"}) {
        INFO(k);
        CHECK(res(t16, k) == doctest::Approx(res(t8, k)));
    }
    CHECK(QString::fromUtf8(t16.image("纹理.image").GetImageType()[0].S().Text()) == QStringLiteral("uint2"));   // 关增强：输出就是原图
    for (const char* szMode : {"tophat", "bothat"}) {
        INFO(szMode);
        ParamSet psM = ps;
        psM.set("mode", QString::fromLatin1(szMode));
        psM.set("postScale", false);   // 拉满量程（缺省开）会经 scale_image_max 把非 byte 直接变 byte——关掉它，16 位增强图才会走到 cooc
        REQUIRE(pTool->applyParams(psM, &strErr));
        ResultTable tM; runOn(pTool.get(), img16, tM);   // 缺陷时 Failed
        CHECK(QString::fromUtf8(tM.image("纹理.image").GetImageType()[0].S().Text()) == QStringLiteral("uint2"));
        CHECK(std::isfinite(res(tM, "energy")));
    }
    // int2（边缘这类节点的输出）进顶帽：gray_tophat 不收 int2，先转 real 再做
    ParamSet psI = ps;
    psI.set("mode", QStringLiteral("tophat"));
    psI.set("postScale", false);
    REQUIRE(pTool->applyParams(psI, &strErr));
    ResultTable tI; runOn(pTool.get(), img8.ConvertImageType("int2"), tI);
    CHECK(std::isfinite(res(tI, "energy")));
}

TEST_CASE("表面纹理: 共生矩阵四特征——花区能量低/对比度高、平区反之（书表 9.1）；关档恒等；奇数宽度；出图；判定；往返") {
    ToolRegistry registry; std::unique_ptr<ITool> pTool = loadSt(registry); REQUIRE(pTool);
    // 511 宽（奇数）：左半随机纹理 60–200，右半平 130
    Canvas cv(511, 400, 130);
    std::mt19937 rng(3); std::uniform_int_distribution<int> tex(60, 200);
    for (int r = 0; r < 400; ++r) for (int c = 0; c < 255; ++c) cv.set(r, c, tex(rng));
    const HImage img = cv.image();
    QString strErr;
    // ---- 关档：输出与输入逐像素相同，且奇数宽度原样保留 ----
    ParamSet ps = baseParams("off");
    ps.set("roiRect1", QVariantMap{{"r1", 20.0}, {"c1", 20.0}, {"r2", 379.0}, {"c2", 234.0}});   // 花区
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tTex; runOn(pTool.get(), img, tTex);
    const HImage outOff = tTex.image("纹理.image");
    CHECK(outOff.Width() == 511);
    HRegion full; full.GenRectangle1(0, 0, 399, 510);
    HTuple dvDiff;
    const HImage diff = img.AbsDiffImage(outOff, 1.0);
    HTuple hMin, hMax, hRange; full.MinMaxGray(diff, 0.0, &hMin, &hMax, &hRange);
    CHECK(hMax[0].D() == doctest::Approx(0.0));
    const double eTex = res(tTex, "energy"), cTex = res(tTex, "contrast"), hTex = res(tTex, "homogeneity");
    // ---- 平区 ----
    ps.set("roiRect1", QVariantMap{{"r1", 20.0}, {"c1", 276.0}, {"r2", 379.0}, {"c2", 490.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tFlat; runOn(pTool.get(), img, tFlat);
    const double eFlat = res(tFlat, "energy"), cFlat = res(tFlat, "contrast"), hFlat = res(tFlat, "homogeneity");
    INFO("花区 能量 " << eTex << " 对比度 " << cTex << " 均匀性 " << hTex << "；平区 能量 " << eFlat << " 对比度 " << cFlat << " 均匀性 " << hFlat);
    CHECK(eFlat > eTex);        // 表 9.1：平区能量高
    CHECK(cTex > cFlat);        // 花区对比度高
    CHECK(hFlat > hTex);        // 平区均匀性高
    CHECK(eFlat == doctest::Approx(1.0).epsilon(0.01));   // 纯平：所有灰度对都相同 ⇒ 能量 1
    // ---- 奇数宽度过频域路径：图幅必须保持 511 ----
    ps.set("mode", QStringLiteral("fftLowpass")); ps.set("fftSigma", 3.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tOdd; runOn(pTool.get(), img, tOdd);
    CHECK(tOdd.image("纹理.image").Width() == 511);
    CHECK(tOdd.image("纹理.image").Height() == 400);
    // ---- 判定四条恒定，用对比度上限判花区 NG ----
    ps.set("mode", QStringLiteral("off"));
    ps.set("roiRect1", QVariantMap{{"r1", 20.0}, {"c1", 20.0}, {"r2", 379.0}, {"c2", 234.0}});
    ps.set("contrastMax", cFlat + (cTex - cFlat) * 0.5);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tJ; runOn(pTool.get(), img, tJ);
    const QVector<CheckItem> items = checkItemsFromList(tJ.scalar("纹理.items"));
    REQUIRE(items.size() == 4);
    CHECK(items[0].strName == QStringLiteral("能量"));
    CHECK(items[3].strName == QStringLiteral("对比度"));
    CHECK_FALSE(items[3].bOk);
    CHECK_FALSE(tJ.scalar("纹理.ok")[0].toBool());
    // ---- 出图：特征 NaN，图仍照出 ----
    ps.set("contrastMax", 1e9);
    ps.set("roiRect1", QVariantMap{{"r1", 900.0}, {"c1", 900.0}, {"r2", 950.0}, {"c2", 950.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tO; runOn(pTool.get(), img, tO);
    CHECK(std::isnan(res(tO, "energy")));
    CHECK(tO.hasImage("纹理.image"));
    CHECK_FALSE(tO.scalar("纹理.ok")[0].toBool());
    // ---- 无输入图 ----
    { ResultTable t3; RunContext rc; rc.pTable = &t3; ToolContext ctx(rc); ctx.strNode = "纹理"; CHECK(pTool->run(ctx) == ToolStatus::BadInput); }
    // ---- JSON 往返 ----
    ps.set("mode", QStringLiteral("fftSin")); ps.set("sinFrequency", 0.33);
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o; pTool->save(o);
    CHECK(o.value("mode").toString() == QStringLiteral("fftSin"));
    CHECK(o.value("sinFrequency").toDouble() == doctest::Approx(0.33));
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("SurfaceTexture"));
    REQUIRE(pOther); pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}

// 20260928 ZJH HALCON 优化段 5：频域滤波器按「档位 + 频域参数 + 偶数化图幅」缓存（此前每帧重新生成，20 MP 上 10～45 ms）。
// 缓存最怕的是**过期**：参数或图幅变了还拿旧滤波器。所以每一步都拿「同一实例（可能命中缓存）」对「新建实例（必然现算）」逐像素比，
// 覆盖：同参数重跑（命中）、改 σ、换图幅（含奇数宽度，偶数化后宽度也变）、换档位
TEST_CASE("表面纹理: 频域滤波器缓存——命中与现算逐像素相同，改参数 / 图幅 / 档位立即重建") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadSt(registry);   // 被测实例：跨帧持有缓存
    REQUIRE(pTool);
    // 逐像素相同：绝对差图的最大值为 0
    auto sameImage = [](const HImage& a, const HImage& b) {
        if (a.Width() != b.Width() || a.Height() != b.Height()) return false;
        const HImage d = a.AbsDiffImage(b, 1.0);
        HTuple htMin, htMax, htRange;
        d.GetDomain().MinMaxGray(d, 0.0, &htMin, &htMax, &htRange);
        return htMax[0].D() == 0.0;
    };
    // 新建实例现算一帧：它没有任何缓存，是「应该得到什么」的标准答案
    auto freshRun = [&](const ParamSet& ps, const HImage& img) {
        ToolRegistry reg2;
        std::unique_ptr<ITool> pFresh = loadSt(reg2);
        REQUIRE(pFresh);
        QString strErr2;
        REQUIRE_MESSAGE(pFresh->applyParams(ps, &strErr2), strErr2.toStdString());
        ResultTable t2; runOn(pFresh.get(), img, t2);
        return t2.image("纹理.image");
    };
    auto makeImage = [](int nW, int nH) {   // 渐变 + 噪声：频域滤波在它上面结果非平凡
        Canvas cv(nW, nH, 0);
        std::mt19937 rng(11); std::uniform_int_distribution<int> noise(-20, 20);
        for (int r = 0; r < nH; ++r) for (int c = 0; c < nW; ++c) cv.set(r, c, 60.0 + 120.0 * c / (nW - 1.0) + noise(rng));
        return cv.image();
    };
    const HImage img512 = makeImage(512, 400);
    QString strErr;
    ParamSet ps = baseParams("fftDoG"); ps.set("fftSigma", 3.0); ps.set("fftSigmaHigh", 30.0);
    ps.set("roiRect1", QVariantMap{{"r1", 20.0}, {"c1", 20.0}, {"r2", 280.0}, {"c2", 490.0}});   // 对 512×400 与 511×300 两种图幅都在图内
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable t1; runOn(pTool.get(), img512, t1);           // 第 1 帧：建缓存
    const HImage out1 = t1.image("纹理.image");
    ResultTable t2; runOn(pTool.get(), img512, t2);           // 第 2 帧：命中缓存
    CHECK(sameImage(t2.image("纹理.image"), out1));
    CHECK(sameImage(out1, freshRun(ps, img512)));              // 命中缓存的结果 = 现算
    // 改 σ：必须重建（过期缓存会让输出仍等于 out1）
    ps.set("fftSigma", 5.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t3; runOn(pTool.get(), img512, t3);
    CHECK_FALSE(sameImage(t3.image("纹理.image"), out1));
    CHECK(sameImage(t3.image("纹理.image"), freshRun(ps, img512)));
    // 换图幅，且是奇数宽度（511 偶数化成 510，滤波器宽度随之变）
    const HImage img511 = makeImage(511, 300);
    ResultTable t4; runOn(pTool.get(), img511, t4);
    CHECK(t4.image("纹理.image").Width() == 511);
    CHECK(sameImage(t4.image("纹理.image"), freshRun(ps, img511)));
    // 换档位：DoG → 正弦带通
    ParamSet psSin = baseParams("fftSin"); psSin.set("sinFrequency", 0.2);
    psSin.set("roiRect1", QVariantMap{{"r1", 20.0}, {"c1", 20.0}, {"r2", 280.0}, {"c2", 490.0}});
    REQUIRE(pTool->applyParams(psSin, &strErr));
    ResultTable t5; runOn(pTool.get(), img511, t5);
    CHECK(sameImage(t5.image("纹理.image"), freshRun(psSin, img511)));
}
