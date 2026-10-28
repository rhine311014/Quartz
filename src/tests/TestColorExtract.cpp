// 20260918 ZJH P3 颜色提取（用户 09-18 对照参考软件 XXVision）。用例钉五件事：
//   ① 六个通道**各取各的**——合成一张纯红图，R 通道 255、G/B 通道 0、S（饱和度）255。
//      只测 R 的话，一个"不管选哪个通道都返回第一个通道"的实现也能过；
//   ② 颜色距离算的是**有符号差的平方和**——半红半蓝的图上，参考红时选中一半、参考蓝时选中另一半，
//      两次加起来正好铺满。这一条同时照出"忘了转 real 导致负差被截断"（那样两次都会选中太多）；
//   ③ 距离图的读数对得上手算：纯红处距离 0，纯蓝处 √(255²+255²) ≈ 360，超过 255 被夹到 255；
//   ④ 灰度图进来当场报，且话里说清要的是彩色图；
//   ⑤ 跨键校验（容差 0 + 二值输出）、判定与 JSON 往返。
#include <doctest/doctest.h>

#include "CheckItem.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"

#include <QCoreApplication>
#include <QJsonObject>
#include <HalconCpp.h>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;

namespace {

std::unique_ptr<ITool> loadColor(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("ColorExtract"));
}

constexpr Hlong kW = 100, kH = 80;

HImage constGray(double dGray) {
    HImage img;
    img.GenImageConst("byte", kW, kH);
    return img.ScaleImage(0.0, dGray);
}

// 20260918 ZJH 合成一张单色的三通道图：三个常数通道拼起来
HImage solidColor(double dR, double dG, double dB) {
    return constGray(dR).Compose3(constGray(dG), constGray(dB));
}

// 左半纯红、右半纯蓝的三通道图。每一半正好占一半图幅，选中占比是可以手算的 0.5
HImage halfRedHalfBlue() {
    HRegion regLeft;
    regLeft.GenRectangle1(0.0, 0.0, static_cast<double>(kH - 1), static_cast<double>(kW / 2 - 1));
    const HImage imgR = constGray(0.0).PaintRegion(regLeft, 255.0, HTuple("fill"));     // 左半红
    const HImage imgG = constGray(0.0);
    const HImage imgB = constGray(255.0).PaintRegion(regLeft, 0.0, HTuple("fill"));     // 右半蓝
    return imgR.Compose3(imgG, imgB);
}

struct Out {
    HImage img;
    double dCount = 0.0, dRatio = 0.0, dMean = 0.0;
    bool bOk = false;
    ToolStatus st = ToolStatus::Failed;
    QString strErr;
};

Out runColor(ITool* pTool, const ParamSet& ps, const HImage& imgIn) {
    Out o;
    ResultTable table;
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), imgIn);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("颜色提取");
    o.st = pTool->run(ctx);
    o.strErr = ctx.strError;
    if (o.st != ToolStatus::Ok) return o;
    const QString strNode = QStringLiteral("颜色提取");
    o.img = table.image(ResultTable::keyOf(strNode, QStringLiteral("image")));
    const QVariantList lstC = table.scalar(ResultTable::keyOf(strNode, QStringLiteral("selectedCount")));
    const QVariantList lstR = table.scalar(ResultTable::keyOf(strNode, QStringLiteral("selectedRatio")));
    const QVariantList lstM = table.scalar(ResultTable::keyOf(strNode, QStringLiteral("meanValue")));
    const QVariantList lstOk = table.scalar(ResultTable::keyOf(strNode, QLatin1String(kFieldOk)));
    REQUIRE_FALSE(lstC.isEmpty());
    REQUIRE_FALSE(lstR.isEmpty());
    REQUIRE_FALSE(lstM.isEmpty());
    REQUIRE_FALSE(lstOk.isEmpty());
    o.dCount = lstC.first().toDouble();
    o.dRatio = lstR.first().toDouble();
    o.dMean = lstM.first().toDouble();
    o.bOk = lstOk.first().toBool();
    return o;
}

ParamSet channelPs(const QString& strChannel) {
    ParamSet ps;
    ps.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    ps.set(QStringLiteral("mode"), QStringLiteral("channel"));
    ps.set(QStringLiteral("channel"), strChannel);
    return ps;
}

ParamSet distancePs(double dR, double dG, double dB, double dTol) {
    ParamSet ps;
    ps.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    ps.set(QStringLiteral("mode"), QStringLiteral("distance"));
    ps.set(QStringLiteral("refR"), dR);
    ps.set(QStringLiteral("refG"), dG);
    ps.set(QStringLiteral("refB"), dB);
    ps.set(QStringLiteral("tolerance"), dTol);
    return ps;
}

}   // namespace

TEST_CASE("ColorExtract 09-18: 六个通道各取各的") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadColor(registry);
    REQUIRE(pTool);
    const HImage imgRed = solidColor(255.0, 0.0, 0.0);   // 纯红

    // 20260918 ZJH 纯红在各通道上的值是教科书常数：R=255、G=B=0；
    // HSV 里色调 H=0（红是 0°）、饱和度 S=255（纯色）、明度 V=255（最亮的那个分量）
    CHECK(runColor(pTool.get(), channelPs(QStringLiteral("r")), imgRed).dMean == doctest::Approx(255.0));
    CHECK(runColor(pTool.get(), channelPs(QStringLiteral("g")), imgRed).dMean == doctest::Approx(0.0));
    CHECK(runColor(pTool.get(), channelPs(QStringLiteral("b")), imgRed).dMean == doctest::Approx(0.0));
    CHECK(runColor(pTool.get(), channelPs(QStringLiteral("s")), imgRed).dMean == doctest::Approx(255.0));
    CHECK(runColor(pTool.get(), channelPs(QStringLiteral("v")), imgRed).dMean == doctest::Approx(255.0));

    // 20260918 ZJH 灰白件的饱和度是 0 —— 这正是"S 通道一刀切开彩色与灰白"的依据，
    // 也是缺省选 S 的理由。只测纯红的 S=255 说明不了问题，要有对照的一头
    const HImage imgGrayish = solidColor(128.0, 128.0, 128.0);
    CHECK(runColor(pTool.get(), channelPs(QStringLiteral("s")), imgGrayish).dMean == doctest::Approx(0.0));
    CHECK(runColor(pTool.get(), channelPs(QStringLiteral("v")), imgGrayish).dMean == doctest::Approx(128.0));

    // 通道提取不判定，ok 恒真（与图像源/几何校正同一套语义）
    const Out o = runColor(pTool.get(), channelPs(QStringLiteral("s")), imgRed);
    CHECK(o.st == ToolStatus::Ok);
    CHECK(o.bOk);
    CHECK(o.img.CountChannels() == 1);      // 交给下游的是单通道灰度图
    CHECK(o.img.Width().L() == kW);
    CHECK(o.img.Height().L() == kH);
}

TEST_CASE("ColorExtract 09-18: 颜色距离在半红半蓝的图上各选一半，合起来正好铺满") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadColor(registry);
    REQUIRE(pTool);
    const HImage img = halfRedHalfBlue();

    const Out oRed = runColor(pTool.get(), distancePs(255.0, 0.0, 0.0, 60.0), img);
    REQUIRE(oRed.st == ToolStatus::Ok);
    CHECK(oRed.dRatio == doctest::Approx(0.5));

    const Out oBlue = runColor(pTool.get(), distancePs(0.0, 0.0, 255.0, 60.0), img);
    REQUIRE(oBlue.st == ToolStatus::Ok);
    CHECK(oBlue.dRatio == doctest::Approx(0.5));

    // 20260918 ZJH 两次选中**不重叠且合起来铺满**。这一条同时照出"忘了转 real"那个坑：
    // byte 图上负差被截断到 0，于是蓝像素到红的距离会被少算，两边都选中太多，和超过 1.0
    CHECK(oRed.dCount + oBlue.dCount == doctest::Approx(static_cast<double>(kW) * kH));

    // 容差填满（442 = RGB 立方体对角线）→ 全选；容差极小 → 仍然只选与参考色相同的那一半
    CHECK(runColor(pTool.get(), distancePs(255.0, 0.0, 0.0, 442.0), img).dRatio == doctest::Approx(1.0));
    CHECK(runColor(pTool.get(), distancePs(255.0, 0.0, 0.0, 1.0), img).dRatio == doctest::Approx(0.5));
}

TEST_CASE("ColorExtract 09-18: 距离图的灰度对得上手算，二值输出是真 0/255") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadColor(registry);
    REQUIRE(pTool);

    // 纯红图、参考色也是纯红 → 距离处处为 0 → 距离图全黑
    CHECK(runColor(pTool.get(), distancePs(255.0, 0.0, 0.0, 60.0), solidColor(255.0, 0.0, 0.0)).dMean
          == doctest::Approx(0.0));
    // 纯蓝图、参考色纯红 → 距离 √(255² + 255²) ≈ 360.6，超过 byte 上限被夹到 255 → 距离图全白
    CHECK(runColor(pTool.get(), distancePs(255.0, 0.0, 0.0, 60.0), solidColor(0.0, 0.0, 255.0)).dMean
          == doctest::Approx(255.0));
    // 20260918 ZJH 一个**没被夹**的中间值：纯黑图到纯红的距离正好是 255，刚好落在 byte 上限上
    CHECK(runColor(pTool.get(), distancePs(255.0, 0.0, 0.0, 60.0), solidColor(0.0, 0.0, 0.0)).dMean
          == doctest::Approx(255.0));
    // 灰 100 的图到参考色 (100,100,100) 的距离为 0；到 (160,100,100) 的距离正好 60
    CHECK(runColor(pTool.get(), distancePs(160.0, 100.0, 100.0, 60.0), solidColor(100.0, 100.0, 100.0)).dMean
          == doctest::Approx(60.0));

    ParamSet psBin = distancePs(255.0, 0.0, 0.0, 60.0);
    psBin.set(QStringLiteral("binaryOut"), true);
    const Out oBin = runColor(pTool.get(), psBin, halfRedHalfBlue());
    REQUIRE(oBin.st == ToolStatus::Ok);
    HTuple htRel;
    const HTuple htAbs = oBin.img.GrayHisto(HRegion(0.0, 0.0, static_cast<double>(kH - 1),
                                                    static_cast<double>(kW - 1)), &htRel);
    double dOther = 0.0;
    for (Hlong i = 1; i < 255; ++i) dOther += htAbs[i].D();
    CHECK(dOther == doctest::Approx(0.0));
    CHECK(htAbs[255].D() == doctest::Approx(oBin.dCount));
}

TEST_CASE("ColorExtract 09-18: 灰度图进来当场报；判定按选中占比走") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadColor(registry);
    REQUIRE(pTool);

    // 20260918 ZJH 灰度图报的必须是人话：说清"要彩色图、你给的是灰度"，
    // 而不是把 HALCON 那句 decompose3 的英文异常原样甩出来
    const Out oGray = runColor(pTool.get(), channelPs(QStringLiteral("s")), constGray(128.0));
    CHECK(oGray.st == ToolStatus::BadInput);
    CHECK(oGray.strErr.contains(QStringLiteral("彩色")));

    // 判定：半红半蓝的图上参考红选中 0.5，上限卡 0.3 该 NG、卡 0.8 该 OK
    for (const auto& pr : {std::make_pair(0.3, false), std::make_pair(0.8, true)}) {
        ParamSet ps = distancePs(255.0, 0.0, 0.0, 60.0);
        ps.set(QStringLiteral("ratioMax"), pr.first);
        const Out o = runColor(pTool.get(), ps, halfRedHalfBlue());
        REQUIRE(o.st == ToolStatus::Ok);
        CHECK(o.bOk == pr.second);
    }
}

TEST_CASE("ColorExtract 09-18: 容差 0 配二值输出当场拒绝；没有输入图报键名；JSON 往返") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadColor(registry);
    REQUIRE(pTool);
    QString strErr;

    // 容差 0 + 二值输出 = 实拍图上恒为空 = 永远判 NG
    ParamSet psBad = distancePs(255.0, 0.0, 0.0, 0.0);
    psBad.set(QStringLiteral("binaryOut"), true);
    CHECK_FALSE(pTool->applyParams(psBad, &strErr));
    CHECK(strErr.contains(QStringLiteral("容差")));

    // 没有输入图
    ParamSet psOk = channelPs(QStringLiteral("s"));
    REQUIRE(pTool->applyParams(psOk, &strErr));
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("颜色提取");
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    CHECK(ctx.strError.contains(QStringLiteral("图像源.image")));

    // JSON 往返
    ParamSet psFull = distancePs(10.0, 20.0, 30.0, 77.0);
    psFull.set(QStringLiteral("channel"), QStringLiteral("h"));
    psFull.set(QStringLiteral("ratioMin"), 0.1);
    REQUIRE(pTool->applyParams(psFull, &strErr));
    QJsonObject o;
    pTool->save(o);
    CHECK(o.value(QStringLiteral("mode")).toString() == QStringLiteral("distance"));
    CHECK(o.value(QStringLiteral("refG")).toDouble() == doctest::Approx(20.0));
    CHECK(o.value(QStringLiteral("tolerance")).toDouble() == doctest::Approx(77.0));
    CHECK(o.value(QStringLiteral("channel")).toString() == QStringLiteral("h"));
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("ColorExtract"));
    REQUIRE(pOther);
    pOther->load(o);
    QJsonObject o2;
    pOther->save(o2);
    CHECK(o2 == o);
}

TEST_CASE("Q16c-P4 color extract: split mode outputs the three channel images, gray mode converts to one gray image") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadColor(registry);
    REQUIRE(pTool);
    const HImage img = solidColor(200.0, 100.0, 50.0);
    ParamSet ps;
    ps.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    ps.set(QStringLiteral("mode"), QStringLiteral("split"));
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable table;
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("颜色提取");
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.image(QStringLiteral("颜色提取.imageR")).GetGrayval(5, 5)[0].D() == doctest::Approx(200.0));
    CHECK(table.image(QStringLiteral("颜色提取.imageG")).GetGrayval(5, 5)[0].D() == doctest::Approx(100.0));
    CHECK(table.image(QStringLiteral("颜色提取.imageB")).GetGrayval(5, 5)[0].D() == doctest::Approx(50.0));
    CHECK(table.image(QStringLiteral("颜色提取.image")).GetGrayval(5, 5)[0].D() == doctest::Approx(200.0));   // 20261021 ZJH image = R
    CHECK(table.scalar(QStringLiteral("颜色提取.ok"))[0].toBool());
    ps.set(QStringLiteral("mode"), QStringLiteral("gray"));
    const Out o = runColor(pTool.get(), ps, img);
    REQUIRE(o.st == ToolStatus::Ok);
    CHECK(o.img.CountChannels().L() == 1);
    CHECK(o.img.GetGrayval(5, 5)[0].D() == doctest::Approx(img.Rgb1ToGray().GetGrayval(5, 5)[0].D()));
}
