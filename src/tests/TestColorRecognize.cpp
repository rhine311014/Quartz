// 20261021 ZJH Q16c-P1 颜色识别（设计 docs/superpowers/specs/2026-10-21-quartz-q16c-color-image-design.md §1，取舍 C-a / C-b / C-c）。
// 合成彩图：竖条 / 横条若干种颜色（加固定种子噪声）；教颜色在用例里按 YUV 的 U / V 现算（与取样模块走同一份 abi/ColorClasses.h）
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "ColorClasses.h"
#include "Overlay.h"   // 20261021 ZJH 变异补用例：读叠加的颜色与文字
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include <HalconCpp.h>
#include <QCoreApplication>
#include <QJsonObject>
#include <cmath>
#include <memory>
#include <random>
#include <vector>

using namespace quartz::abi;
using namespace quartz::vision;

namespace {

// 20261021 ZJH 一条色带：列（或行）区间 [a, b) 涂成 (r, g, b)
struct Band {
    int a, b;
    double r, g, bl;
};

// 20261021 ZJH 合成彩图：bVertical 真 = 竖条（按列分），假 = 横条（按行分）；底色灰 128，固定种子噪声 σ = 2
HalconCpp::HImage bands(int nW, int nH, const std::vector<Band>& vec, bool bVertical = true, unsigned nSeed = 5) {
    std::vector<unsigned char> vecR(static_cast<std::size_t>(nW * nH)), vecG(vecR.size()), vecB(vecR.size());
    std::mt19937 rng(nSeed);
    std::normal_distribution<double> nd(0.0, 2.0);
    for (int r = 0; r < nH; ++r) {
        for (int c = 0; c < nW; ++c) {
            double dR = 128.0, dG = 128.0, dB = 128.0;   // 20261021 ZJH 底色
            const int nPos = bVertical ? c : r;
            for (const Band& b : vec) {
                if (nPos >= b.a && nPos < b.b) {
                    dR = b.r;
                    dG = b.g;
                    dB = b.bl;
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

// 20261021 ZJH 教一类：取矩形 [r1, r2] × [c1, c2] 里的像素，转 YUV 后统计 U / V
ColorClass teach(const HalconCpp::HImage& img, const QString& strName, int r1, int c1, int r2, int c2) {
    HalconCpp::HImage hoG, hoB;
    const HalconCpp::HImage hoR = img.Decompose3(&hoG, &hoB);
    HalconCpp::HImage hoU, hoV;
    const HalconCpp::HImage hoY = hoR.TransFromRgb(hoG, hoB, &hoU, &hoV, "yuv");
    std::vector<double> vecU, vecV;
    for (int r = r1; r <= r2; ++r) {
        for (int c = c1; c <= c2; ++c) {
            double cu = 0.0, cv = 0.0;   // 20261021 ZJH 亮度归一化的色度（同插件，取舍 C-h）
            chromaOf(hoY.GetGrayval(r, c)[0].D(), hoU.GetGrayval(r, c)[0].D(), hoV.GetGrayval(r, c)[0].D(), &cu, &cv);
            vecU.push_back(cu);
            vecV.push_back(cv);
        }
    }
    return colorStatsOf(strName, vecU.data(), vecV.data(), static_cast<int>(vecU.size()));
}

std::unique_ptr<ITool> loadTool(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("ColorRecognize"));
}

// 20261021 ZJH 跑一次（节点名「颜色」）
ToolStatus runOn(ITool& tool, const HalconCpp::HImage& img, ResultTable* pTable, QString* pErr = nullptr) {
    pTable->setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc;
    rc.pTable = pTable;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("颜色");
    const ToolStatus st = tool.run(ctx);
    if (pErr) *pErr = ctx.strError;
    return st;
}

QVariant first(const ResultTable& t, const char* szKey) {
    const QVariantList lst = t.scalar(QString::fromUtf8(szKey));
    return lst.isEmpty() ? QVariant() : lst.first();
}

QVariantMap roi(double r1, double c1, double r2, double c2) {
    return QVariantMap{{QStringLiteral("r1"), r1}, {QStringLiteral("c1"), c1}, {QStringLiteral("r2"), r2}, {QStringLiteral("c2"), c2}};
}

// 20261021 ZJH 红 / 绿 / 蓝三条竖带（各 60 列宽）+ 一条黄带（没教）
const std::vector<Band> kBands = {{20, 80, 220.0, 30.0, 30.0}, {80, 140, 30.0, 200.0, 40.0}, {140, 200, 40.0, 50.0, 210.0}, {200, 260, 220.0, 210.0, 30.0}};

}   // namespace

TEST_CASE("Q16c-P1 color recognize: the plugin loads and declares color / score / ratio, per-cell lists on the cell axis and the sequence") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    CHECK(pTool->displayName() == QStringLiteral("颜色识别"));
    QStringList lstNames;
    for (const FieldDesc& fd : pTool->outputFields()) {
        lstNames << fd.strName;
        if (fd.strName == QStringLiteral("colors") || fd.strName == QStringLiteral("rows")) CHECK(fd.strAxis == QStringLiteral("cell"));
    }
    for (const char* sz : {"color", "score", "ratio", "colors", "scores", "ratios", "rows", "cols", "sequence", "ok", "items", "overlay"}) {
        INFO(sz);
        CHECK(lstNames.contains(QString::fromLatin1(sz)));
    }
}

TEST_CASE("Q16c-P1 color recognize: three taught colors read back cell by cell, an untaught color is unknown, expectations judge the sequence") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    const HalconCpp::HImage img = bands(300, 120, kBands);
    const QVector<ColorClass> vecClasses = {teach(img, QStringLiteral("红"), 40, 30, 80, 70), teach(img, QStringLiteral("绿"), 40, 90, 80, 130),
                                            teach(img, QStringLiteral("蓝"), 40, 150, 80, 190)};
    ParamSet ps;
    ps.set(QStringLiteral("classes"), serializeColorClasses(vecClasses));
    ps.set(QStringLiteral("roi"), roi(30.0, 20.0, 90.0, 259.0));   // 20261021 ZJH 盖住四条带
    ps.set(QStringLiteral("cells"), 4);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable t;
    REQUIRE_MESSAGE(runOn(*pTool, img, &t, &strErr) == ToolStatus::Ok, strErr.toStdString());
    const QVariantList lstColors = t.scalar(QStringLiteral("颜色.colors"));
    REQUIRE(lstColors.size() == 4);
    CHECK(lstColors[0].toString() == QStringLiteral("红"));
    CHECK(lstColors[1].toString() == QStringLiteral("绿"));
    CHECK(lstColors[2].toString() == QStringLiteral("蓝"));
    CHECK(lstColors[3].toString() == QStringLiteral("unknown"));   // 20261021 ZJH 黄没教
    CHECK(first(t, "颜色.sequence").toString() == QStringLiteral("红,绿,蓝,unknown"));
    CHECK(first(t, "颜色.color").toString() == QStringLiteral("红"));
    CHECK(first(t, "颜色.score").toDouble() > 0.3);
    CHECK(first(t, "颜色.ratio").toDouble() > 0.9);
    CHECK(t.scalar(QStringLiteral("颜色.ratios"))[3].toDouble() < 0.5);
    CHECK_FALSE(first(t, "颜色.ok").toBool());   // 20261021 ZJH 没有期望：有 unknown 就 NG
    // 20261021 ZJH 格中心：第 1 格在第一条带中间（列约 50）
    CHECK(std::abs(t.scalar(QStringLiteral("颜色.cols"))[0].toDouble() - 50.0) < 1.0);
    CHECK(std::abs(t.scalar(QStringLiteral("颜色.rows"))[0].toDouble() - 60.0) < 1.0);
    // 20261021 ZJH 期望：* 不管第 4 格 → 过；第 2 格写错 → NG 并写看到了什么；格数不对 → NG
    ps.set(QStringLiteral("expect"), QStringLiteral("红，绿,蓝,*"));   // 20261021 ZJH 中英文逗号都认
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t2;
    REQUIRE(runOn(*pTool, img, &t2) == ToolStatus::Ok);
    CHECK(first(t2, "颜色.ok").toBool());
    ps.set(QStringLiteral("expect"), QStringLiteral("红,蓝,蓝,*"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t3;
    REQUIRE(runOn(*pTool, img, &t3) == ToolStatus::Ok);
    CHECK_FALSE(first(t3, "颜色.ok").toBool());
    const QVector<CheckItem> items = checkItemsFromList(t3.scalar(QStringLiteral("颜色.items")));
    REQUIRE(items.size() == 1);
    CHECK(items[0].strName == QStringLiteral("颜色序列"));
    CHECK(items[0].strNote.contains(QStringLiteral("红,绿,蓝")));
    ps.set(QStringLiteral("expect"), QStringLiteral("红,绿"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t4;
    REQUIRE(runOn(*pTool, img, &t4) == ToolStatus::Ok);
    CHECK_FALSE(first(t4, "颜色.ok").toBool());
    CHECK(checkItemsFromList(t4.scalar(QStringLiteral("颜色.items")))[0].strNote.contains(QStringLiteral("2 格")));
}

TEST_CASE("Q16c-P1 color recognize: brightness changes keep the color (U / V only), noise augmentation widens a class, rows axis and the single-cell item name") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    // 20261021 ZJH 教的是亮红；识别暗一些的红（R 220 → 170，G / B 同比例降）：归一化后色度不变，仍认作红（取舍 C-h）
    const HalconCpp::HImage imgTeach = bands(120, 120, {{0, 120, 220.0, 30.0, 30.0}});
    const HalconCpp::HImage imgDark = bands(120, 120, {{0, 120, 170.0, 23.0, 23.0}});
    ParamSet ps;
    ps.set(QStringLiteral("classes"), serializeColorClasses({teach(imgTeach, QStringLiteral("红"), 20, 20, 100, 100)}));
    ps.set(QStringLiteral("roi"), roi(20.0, 20.0, 100.0, 100.0));
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t;
    REQUIRE(runOn(*pTool, imgDark, &t) == ToolStatus::Ok);
    INFO("dark red: " << first(t, "颜色.color").toString().toStdString() << " ratio " << first(t, "颜色.ratio").toDouble());
    // 20261021 ZJH 偏色较大的红（G 抬到 80）：没加噪声扩展认不出、加了认得出
    const HalconCpp::HImage imgOff = bands(120, 120, {{0, 120, 220.0, 80.0, 30.0}});
    ResultTable t2;
    REQUIRE(runOn(*pTool, imgOff, &t2) == ToolStatus::Ok);
    CHECK(first(t2, "颜色.color").toString() == QStringLiteral("unknown"));
    ps.set(QStringLiteral("noiseAug"), 30.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t3;
    REQUIRE(runOn(*pTool, imgOff, &t3) == ToolStatus::Ok);
    CHECK(first(t3, "颜色.color").toString() == QStringLiteral("红"));
    CHECK(first(t, "颜色.color").toString() == QStringLiteral("红"));
    // 20261021 ZJH 单格：检查项叫「颜色」、没期望时认出就过
    CHECK(first(t, "颜色.ok").toBool());
    CHECK(checkItemsFromList(t.scalar(QStringLiteral("颜色.items")))[0].strName == QStringLiteral("颜色"));
    // 20261021 ZJH 横带 + 沿行向分格
    const HalconCpp::HImage imgRows = bands(100, 180, {{0, 60, 220.0, 30.0, 30.0}, {60, 120, 30.0, 200.0, 40.0}, {120, 180, 40.0, 50.0, 210.0}}, false);
    ParamSet pr;
    pr.set(QStringLiteral("classes"), serializeColorClasses({teach(imgRows, QStringLiteral("红"), 10, 10, 50, 90), teach(imgRows, QStringLiteral("绿"), 70, 10, 110, 90),
                                                            teach(imgRows, QStringLiteral("蓝"), 130, 10, 170, 90)}));
    pr.set(QStringLiteral("roi"), roi(0.0, 10.0, 179.0, 90.0));
    pr.set(QStringLiteral("cells"), 3);
    pr.set(QStringLiteral("cellAxis"), QStringLiteral("rows"));
    REQUIRE(pTool->applyParams(pr, &strErr));
    ResultTable t4;
    REQUIRE(runOn(*pTool, imgRows, &t4) == ToolStatus::Ok);
    CHECK(first(t4, "颜色.sequence").toString() == QStringLiteral("红,绿,蓝"));
}

TEST_CASE("Q16c-P1 color recognize: gray image and no taught colors are bad input, malformed classes are refused, the frame is outside -> unknown, params round-trip") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    const HalconCpp::HImage img = bands(300, 120, kBands);
    QString strErr;
    ParamSet ps;
    ps.set(QStringLiteral("roi"), roi(30.0, 20.0, 90.0, 79.0));
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t;
    CHECK(runOn(*pTool, img, &t, &strErr) == ToolStatus::BadInput);   // 20261021 ZJH 还没教
    CHECK(strErr.contains(QStringLiteral("还没教颜色")));
    ps.set(QStringLiteral("classes"), serializeColorClasses({teach(img, QStringLiteral("红"), 40, 30, 80, 70)}));
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t2;
    CHECK(runOn(*pTool, img.Rgb1ToGray(), &t2, &strErr) == ToolStatus::BadInput);   // 20261021 ZJH 灰度图
    CHECK(strErr.contains(QStringLiteral("三通道")));
    // 20261021 ZJH classes 格式坏：整份拒（一个字都不改）
    ParamSet bad = ps;
    bad.set(QStringLiteral("classes"), QStringLiteral("{\"name\":\"红\"}"));
    CHECK_FALSE(pTool->applyParams(bad, &strErr));
    CHECK(strErr.contains(QStringLiteral("classes")));
    // 20261021 ZJH 框中心被推出图外：这一格 unknown（业务 NG，不是故障）
    ps.set(QStringLiteral("roi"), roi(30.0, 400.0, 90.0, 500.0));
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t3;
    REQUIRE(runOn(*pTool, img, &t3) == ToolStatus::Ok);
    CHECK(first(t3, "颜色.color").toString() == QStringLiteral("unknown"));
    CHECK_FALSE(first(t3, "颜色.ok").toBool());
    // 20261021 ZJH 往返：存了再读，键值一样
    ps.set(QStringLiteral("cells"), 3);
    ps.set(QStringLiteral("cellAxis"), QStringLiteral("rows"));
    ps.set(QStringLiteral("noiseAug"), 12.5);
    ps.set(QStringLiteral("expect"), QStringLiteral("红,*,蓝"));
    ps.set(QStringLiteral("teachName"), QStringLiteral("黑"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o;
    pTool->save(o);
    ToolRegistry reg2;
    std::unique_ptr<ITool> pTool2 = loadTool(reg2);
    REQUIRE(pTool2);
    pTool2->load(o);
    QJsonObject o2;
    pTool2->save(o2);
    CHECK(o == o2);
    CHECK(o.value(QStringLiteral("teachName")).toString() == QStringLiteral("黑"));
    CHECK(o.value(QStringLiteral("cellAxis")).toString() == QStringLiteral("rows"));
}

TEST_CASE("Q16c-P1 color recognize after review: overlapping classes go to the best score, the min ratio boundary, cells follow a rotated base on both axes, only 8-bit images, large cells sample inside the image domain") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    QString strErr;
    // 20261021 ZJH ① 评审 B-11：红、橙两类，噪声扩展 40 让橙色像素也过红类的门槛——要归到分数最高的橙，不是先教的红
    const HalconCpp::HImage imgRo = bands(200, 100, {{20, 80, 220.0, 30.0, 30.0}, {80, 140, 230.0, 110.0, 30.0}});
    const QVector<ColorClass> vecRo = {teach(imgRo, QStringLiteral("红"), 40, 30, 60, 50), teach(imgRo, QStringLiteral("橙"), 40, 95, 60, 115)};
    ParamSet ps;
    ps.set(QStringLiteral("classes"), serializeColorClasses(vecRo));
    ps.set(QStringLiteral("roi"), roi(20.0, 20.0, 80.0, 139.0));
    ps.set(QStringLiteral("cells"), 2);
    ps.set(QStringLiteral("noiseAug"), 40.0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    {
        // 20261021 ZJH 用例有效：橙色中心对红类的分数确实过门槛（两类在这一档是重叠的）
        CHECK(colorScore(vecRo[0], vecRo[1].dMuU, vecRo[1].dMuV, 40.0) > 0.01);
        ResultTable t;
        REQUIRE(runOn(*pTool, imgRo, &t) == ToolStatus::Ok);
        CHECK(t.scalar(QStringLiteral("颜色.sequence"))[0].toString() == QStringLiteral("红,橙"));
    }
    // 20261021 ZJH ② 评审 B-11：半红半灰的一格（红约占 49%）：占比下限 0.4 认红，0.6 记 unknown（占比照报）
    ps.set(QStringLiteral("classes"), serializeColorClasses({vecRo[0]}));
    ps.set(QStringLiteral("noiseAug"), 0.0);
    ps.set(QStringLiteral("roi"), roi(30.0, 50.0, 70.0, 110.0));
    ps.set(QStringLiteral("cells"), 1);
    for (const double dMinRatio : {0.4, 0.6}) {
        INFO("minRatio " << dMinRatio);
        ps.set(QStringLiteral("minRatio"), dMinRatio);
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable t;
        REQUIRE(runOn(*pTool, imgRo, &t) == ToolStatus::Ok);
        CHECK(first(t, "颜色.ratio").toDouble() == doctest::Approx(30.0 / 61.0).epsilon(0.05));
        CHECK(first(t, "颜色.color").toString() == (dMinRatio < 0.5 ? QStringLiteral("红") : QStringLiteral("unknown")));
    }
    ps.set(QStringLiteral("minRatio"), 0.5);
    // 20261021 ZJH ③ 评审 B-12：整幅绕中心转 30°，基准同一个变换——两个分格方向都按参考图的顺序读出、格中心是参考格中心过基准
    const HalconCpp::HImage imgRef = bands(300, 300, {{50, 117, 220.0, 30.0, 30.0}, {117, 183, 30.0, 200.0, 40.0}, {183, 250, 40.0, 50.0, 210.0}});
    const QVector<ColorClass> vecRgb = {teach(imgRef, QStringLiteral("红"), 140, 70, 160, 90), teach(imgRef, QStringLiteral("绿"), 140, 140, 160, 160),
                                        teach(imgRef, QStringLiteral("蓝"), 140, 205, 160, 225)};
    HalconCpp::HHomMat2D hoBase;
    hoBase.HomMat2dIdentity();
    hoBase = hoBase.HomMat2dRotate(30.0 * 3.14159265358979323846 / 180.0, 150.0, 150.0);
    for (const bool bRowsAxis : {false, true}) {
        INFO("rows axis " << bRowsAxis);
        // 20261021 ZJH 竖排时图也转 90°（色带变横带），参考框改成竖长条
        const HalconCpp::HImage imgAxis = bRowsAxis ? imgRef.RotateImage(90.0, "constant") : imgRef;
        const HalconCpp::HImage imgCur = imgAxis.AffineTransImage(hoBase, "constant", "false");
        ps.set(QStringLiteral("classes"), serializeColorClasses(vecRgb));
        ps.set(QStringLiteral("cells"), 3);
        ps.set(QStringLiteral("cellAxis"), bRowsAxis ? QStringLiteral("rows") : QStringLiteral("cols"));
        ps.set(QStringLiteral("roi"), bRowsAxis ? roi(50.0, 130.0, 249.0, 170.0) : roi(130.0, 50.0, 170.0, 249.0));
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable t;
        t.setImage(QStringLiteral("图像源"), QStringLiteral("image"), imgCur);
        RunContext rc;
        rc.pTable = &t;
        ToolContext ctx(rc);
        ctx.strNode = QStringLiteral("颜色");
        ctx.hoBase = hoBase;
        REQUIRE_MESSAGE(pTool->run(ctx) == ToolStatus::Ok, ctx.strError.toStdString());
        // 20261021 ZJH rotate_image 转 90° 是逆时针：原来从左到右的红绿蓝变成从下到上，竖排沿行向读出来是蓝绿红
        CHECK(t.scalar(QStringLiteral("颜色.sequence"))[0].toString() == (bRowsAxis ? QStringLiteral("蓝,绿,红") : QStringLiteral("红,绿,蓝")));
        const QVariantList lstRows = t.scalar(QStringLiteral("颜色.rows")), lstCols = t.scalar(QStringLiteral("颜色.cols"));
        REQUIRE(lstRows.size() == 3);
        for (int k = 0; k < 3; ++k) {   // 20261021 ZJH 参考格中心过基准
            const double dAlong = 50.0 + (2.0 * k + 1.0) * (199.0 / 6.0);
            const double dRefRow = bRowsAxis ? dAlong : 150.0, dRefCol = bRowsAxis ? 150.0 : dAlong;
            double dExpCol = 0.0;
            const double dExpRow = hoBase.AffineTransPoint2d(dRefRow, dRefCol, &dExpCol);
            CHECK(lstRows[k].toDouble() == doctest::Approx(dExpRow).epsilon(0.01));
            CHECK(lstCols[k].toDouble() == doctest::Approx(dExpCol).epsilon(0.01));
        }
    }
    // 20261021 ZJH ④ 评审 A-1：16 位彩图是输入错、说要 8 位
    {
        HalconCpp::HImage hoG, hoB;
        const HalconCpp::HImage hoR = imgRef.Decompose3(&hoG, &hoB);
        const HalconCpp::HImage img16 = hoR.ConvertImageType("uint2").Compose3(hoG.ConvertImageType("uint2"), hoB.ConvertImageType("uint2"));
        ResultTable t;
        QString strWhy;
        CHECK(runOn(*pTool, img16, &t, &strWhy) == ToolStatus::BadInput);
        CHECK(strWhy.contains(QStringLiteral("8 位")));
    }
    // 20261021 ZJH ⑤ 评审 A-2 / A-9：700 × 700 一整格（超过 40000 点，按网格点抽样）；图的 domain 只有左半（红），右半（绿）不算——占比近 1
    {
        const HalconCpp::HImage imgBig = bands(700, 700, {{0, 350, 220.0, 30.0, 30.0}, {350, 700, 30.0, 200.0, 40.0}});
        HalconCpp::HRegion hoLeft;
        hoLeft.GenRectangle1(0.0, 0.0, 699.0, 349.0);
        const QVector<ColorClass> vecRg = {teach(imgBig, QStringLiteral("红"), 300, 100, 320, 120), teach(imgBig, QStringLiteral("绿"), 300, 500, 320, 520)};
        ps.set(QStringLiteral("classes"), serializeColorClasses(vecRg));
        ps.set(QStringLiteral("cells"), 1);
        ps.set(QStringLiteral("cellAxis"), QStringLiteral("cols"));
        ps.set(QStringLiteral("roi"), roi(0.0, 0.0, 699.0, 699.0));
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable tFull;
        REQUIRE(runOn(*pTool, imgBig, &tFull) == ToolStatus::Ok);
        CHECK(first(tFull, "颜色.ratio").toDouble() == doctest::Approx(0.5).epsilon(0.05));   // 20261021 ZJH 整幅：一半一半（抽样均匀）
        ResultTable tLeft;
        REQUIRE(runOn(*pTool, imgBig.ReduceDomain(hoLeft), &tLeft) == ToolStatus::Ok);
        CHECK(first(tLeft, "颜色.color").toString() == QStringLiteral("红"));
        CHECK(first(tLeft, "颜色.ratio").toDouble() > 0.95);
    }
}

TEST_CASE("Q16c-P1 color model: statistics carry the cross covariance, merging two classes equals the statistics of all their samples, empty sides and the score's noise widening") {
    // 20261021 ZJH 变异 C03 / C04 / C05 / C14 存活后补：纯函数直接核
    // ① 相关样本：v = 2u，协方差 UV 必须是 2·UU（丢掉交叉项就是 0）
    std::vector<double> vecU, vecV;
    for (int i = 0; i < 200; ++i) {
        const double u = (i % 20) - 9.5;
        vecU.push_back(u);
        vecV.push_back(2.0 * u);
    }
    const ColorClass cCorr = colorStatsOf(QStringLiteral("相关"), vecU.data(), vecV.data(), static_cast<int>(vecU.size()));
    CHECK(cCorr.dCovUV == doctest::Approx(2.0 * cCorr.dCovUU).epsilon(0.01));
    CHECK(cCorr.dCovUU > 30.0);
    // ② 两组样本各自统计再合并 = 全部样本一起统计（均值、三个协方差、样本数）；两组样本数不同（按样本数加权）
    std::vector<double> vecUa = {10, 12, 11, 13, 9, 10, 12, 11}, vecVa = {-5, -4, -6, -5, -3, -4, -5, -6};
    std::vector<double> vecUb = {40, 42, 41, 39}, vecVb = {20, 22, 19, 21};
    const ColorClass a = colorStatsOf(QStringLiteral("x"), vecUa.data(), vecVa.data(), static_cast<int>(vecUa.size()));
    const ColorClass b = colorStatsOf(QStringLiteral("x"), vecUb.data(), vecVb.data(), static_cast<int>(vecUb.size()));
    std::vector<double> vecUall = vecUa, vecVall = vecVa;
    vecUall.insert(vecUall.end(), vecUb.begin(), vecUb.end());
    vecVall.insert(vecVall.end(), vecVb.begin(), vecVb.end());
    const ColorClass all = colorStatsOf(QStringLiteral("x"), vecUall.data(), vecVall.data(), static_cast<int>(vecUall.size()));
    const ColorClass m = mergeColorStats(a, b);
    CHECK(m.dCount == doctest::Approx(all.dCount));
    CHECK(m.dMuU == doctest::Approx(all.dMuU));
    CHECK(m.dMuV == doctest::Approx(all.dMuV));
    CHECK(m.dCovUU == doctest::Approx(all.dCovUU));
    CHECK(m.dCovUV == doctest::Approx(all.dCovUV));
    CHECK(m.dCovVV == doctest::Approx(all.dCovVV));
    // ③ 一边是空的：取另一边（两个方向都核）
    const ColorClass empty;
    CHECK(mergeColorStats(empty, b).dMuU == doctest::Approx(b.dMuU));
    CHECK(mergeColorStats(a, empty).dMuU == doctest::Approx(a.dMuU));
    CHECK(mergeColorStats(empty, b).dCount == doctest::Approx(b.dCount));
    // ④ 噪声扩展在 U、V 两个方向都加宽：离中心只差 U（或只差 V）20 的点，加噪声 20 后分数都明显变高
    ColorClass tight;
    tight.dCovUU = 1.0;
    tight.dCovVV = 1.0;
    tight.dCount = 100.0;
    CHECK(colorScore(tight, 20.0, 0.0, 20.0) > 100.0 * colorScore(tight, 20.0, 0.0, 0.0));
    CHECK(colorScore(tight, 0.0, 20.0, 20.0) > 100.0 * colorScore(tight, 0.0, 20.0, 0.0));
    // ⑤ 交叉项的符号：沿 u = v 方向拉长的类，(10, 10) 比 (10, −10) 像得多
    ColorClass diag;
    diag.dCovUU = 50.0;
    diag.dCovVV = 50.0;
    diag.dCovUV = 45.0;
    diag.dCount = 100.0;
    CHECK(colorScore(diag, 10.0, 10.0, 0.0) > 10.0 * colorScore(diag, 10.0, -10.0, 0.0));
    // ⑥ 存盘保留小数（4 位）：协方差 0.25 往返不变成 0
    ColorClass small = tight;
    small.strName = QStringLiteral("细");
    small.dCovUU = 0.25;
    const QVector<ColorClass> back = parseColorClasses(serializeColorClasses({small}));
    REQUIRE(back.size() == 1);
    CHECK(back[0].dCovUU == doctest::Approx(0.25));
}

TEST_CASE("Q16c-P1 color model: malformed class entries are refused (covariance length, negative variance, not an array)") {
    // 20261021 ZJH 变异 C10 / C11 / C12 存活后补
    bool bBad = false;
    parseColorClasses(QStringLiteral("[{\"name\":\"红\",\"mu\":[1,2],\"cov\":[1,0]}]"), &bBad);
    CHECK(bBad);   // 20261021 ZJH 协方差只有两项
    bBad = false;
    parseColorClasses(QStringLiteral("[{\"name\":\"红\",\"mu\":[1,2],\"cov\":[-1,0,1]}]"), &bBad);
    CHECK(bBad);   // 20261021 ZJH 负方差 UU
    bBad = false;
    parseColorClasses(QStringLiteral("[{\"name\":\"红\",\"mu\":[1,2],\"cov\":[1,0,-1]}]"), &bBad);
    CHECK(bBad);   // 20261021 ZJH 负方差 VV
    bBad = false;
    parseColorClasses(QStringLiteral("{\"name\":\"红\"}"), &bBad);
    CHECK(bBad);   // 20261021 ZJH 不是数组
    bBad = true;
    const QVector<ColorClass> ok = parseColorClasses(QStringLiteral("[{\"name\":\"红\",\"mu\":[1,2],\"cov\":[1,0,1]}]"), &bBad);
    CHECK_FALSE(bBad);
    CHECK(ok.size() == 1);
}

TEST_CASE("Q16c-P1 color recognize: scores are below one for real pixels and zero for unknown, overlay colors and names follow the result, a zero-width region is refused, classes are saved") {
    // 20261021 ZJH 变异 R04 / R10 / R11 / P01 / P05 存活后补
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    const HalconCpp::HImage img = bands(300, 100, kBands);
    const QString strClasses = serializeColorClasses({teach(img, QStringLiteral("红"), 30, 30, 60, 60)});
    ParamSet ps;
    ps.set(QStringLiteral("classes"), strClasses);
    ps.set(QStringLiteral("roi"), roi(20.0, 20.0, 80.0, 139.0));   // 20261021 ZJH 两格：红、绿（绿没教）
    ps.set(QStringLiteral("cells"), 2);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable t;
    REQUIRE(runOn(*pTool, img, &t) == ToolStatus::Ok);
    const QVariantList lstScores = t.scalar(QStringLiteral("颜色.scores"));
    REQUIRE(lstScores.size() == 2);
    // 20261021 ZJH 赢的那一类像素的平均 p：有噪声时远不到 1（二维高斯 E[exp(−½χ²)] = 0.5），认不出 = 0
    CHECK(lstScores[0].toDouble() > 0.2);
    CHECK(lstScores[0].toDouble() < 0.9);
    CHECK(lstScores[1].toDouble() == doctest::Approx(0.0));
    // 20261021 ZJH 叠加：认出的框绿（Ok）、unknown 红（Ng）；格中心写颜色名
    int nOkRect = 0, nNgRect = 0;
    QStringList lstText;
    for (const QVariant& v : t.scalar(QStringLiteral("颜色.overlay"))) {
        const OverlayItem it = OverlayItem::fromVariant(v.toMap());
        if (it.kind == OverlayKind::Text) lstText << it.strText;
        else if (it.color == OverlayColor::Ok) ++nOkRect;
        else if (it.color == OverlayColor::Ng) ++nNgRect;
    }
    CHECK(nOkRect == 1);
    CHECK(nNgRect == 1);
    CHECK(lstText == QStringList{QStringLiteral("红"), QStringLiteral("unknown")});
    // 20261021 ZJH 零宽框（c1 == c2）当场拒
    ParamSet psZero = ps;
    psZero.set(QStringLiteral("roi"), roi(20.0, 50.0, 80.0, 50.0));
    CHECK_FALSE(pTool->applyParams(psZero, &strErr));
    // 20261021 ZJH 存盘带着已教的颜色（往返之外再核内容）
    QJsonObject o;
    pTool->save(o);
    CHECK(o.value(QStringLiteral("classes")).toString() == strClasses);
}
