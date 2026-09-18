// 20260918 ZJH P3 边缘图（用户 09-18 对照参考软件 XXVision）。用例钉五件事：
//   ① **常数图一条边都没有**——这是最能照出"幅值图其实是原图"这类错的一条：原图搬过来的话，
//      一张全 180 的图会整幅超过阈值，边缘占比直接顶到 1；
//   ② 有方块的图上，边缘**落在方块的边界上**（重心在方块中心，点数远小于方块面积，与周长同量级）；
//   ③ Canny 的边比 Sobel 的**细**——要在糊过的图上比才看得出来（理想阶跃上 Sobel 本来就只有 2 px 宽，
//      NMS 没东西可压，实测两者几乎一样）；不钉住的话两档接反了也没人发现；
//   ④ 图糊了幅值就低——证明幅值真是梯度，不是别的什么量；
//   ⑤ 二值输出是真 0/255；跨键校验（低阈高于高阈）；判定与 JSON 往返。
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

std::unique_ptr<ITool> loadEdge(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("EdgeImage"));
}

constexpr Hlong kW = 200, kH = 200;
constexpr double kBlockR1 = 70.0, kBlockC1 = 60.0, kBlockR2 = 129.0, kBlockC2 = 139.0;   // 60 行 × 80 列
constexpr double kBlockArea = 60.0 * 80.0;

HImage flatImage(double dGray) {
    HImage img;
    img.GenImageConst("byte", kW, kH);
    return img.ScaleImage(0.0, dGray);
}

HImage blockImage() {
    HRegion rect;
    rect.GenRectangle1(kBlockR1, kBlockC1, kBlockR2, kBlockC2);
    return flatImage(30.0).PaintRegion(rect, 220.0, HTuple("fill"));
}

struct Out {
    HImage img;
    double dCount = 0.0, dRatio = 0.0, dMaxAmp = 0.0;
    bool bOk = false;
    ToolStatus st = ToolStatus::Failed;
    QString strErr;
};

Out runEdge(ITool* pTool, const ParamSet& ps, const HImage& imgIn) {
    Out o;
    ResultTable table;
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), imgIn);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("边缘图");
    o.st = pTool->run(ctx);
    o.strErr = ctx.strError;
    if (o.st != ToolStatus::Ok) return o;
    const QString strNode = QStringLiteral("边缘图");
    o.img = table.image(ResultTable::keyOf(strNode, QStringLiteral("image")));
    const QVariantList lstC = table.scalar(ResultTable::keyOf(strNode, QStringLiteral("edgeCount")));
    const QVariantList lstR = table.scalar(ResultTable::keyOf(strNode, QStringLiteral("edgeRatio")));
    const QVariantList lstM = table.scalar(ResultTable::keyOf(strNode, QStringLiteral("maxAmp")));
    const QVariantList lstOk = table.scalar(ResultTable::keyOf(strNode, QLatin1String(kFieldOk)));
    REQUIRE_FALSE(lstC.isEmpty());
    REQUIRE_FALSE(lstR.isEmpty());
    REQUIRE_FALSE(lstM.isEmpty());
    REQUIRE_FALSE(lstOk.isEmpty());
    o.dCount = lstC.first().toDouble();
    o.dRatio = lstR.first().toDouble();
    o.dMaxAmp = lstM.first().toDouble();
    o.bOk = lstOk.first().toBool();
    return o;
}

ParamSet basePs(const QString& strMethod) {
    ParamSet ps;
    ps.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    ps.set(QStringLiteral("method"), strMethod);
    return ps;
}

}   // namespace

TEST_CASE("EdgeImage 09-18: 常数图一条边都没有") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadEdge(registry);
    REQUIRE(pTool);
    // 20260918 ZJH 这一条看着平淡，其实是全组最硬的：如果实现把原图当幅值图交出去，
    // 一张全 180 的图会整幅超过阈值 30，边缘占比顶到 1.0，这里当场爆
    const Out o = runEdge(pTool.get(), basePs(QStringLiteral("sobel")), flatImage(180.0));
    REQUIRE(o.st == ToolStatus::Ok);
    CHECK(o.dCount == doctest::Approx(0.0));
    CHECK(o.dRatio == doctest::Approx(0.0));
    CHECK(o.dMaxAmp == doctest::Approx(0.0));
}

TEST_CASE("EdgeImage 09-18: 边缘落在方块的边界上，点数与周长同量级") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadEdge(registry);
    REQUIRE(pTool);
    const Out o = runEdge(pTool.get(), basePs(QStringLiteral("sobel")), blockImage());
    REQUIRE(o.st == ToolStatus::Ok);

    // 20260918 ZJH 周长 = 2×(60+80) = 280。Sobel 3×3 的边有两三像素宽，所以点数该在周长的
    // 一倍到六倍之间，且**远小于方块面积 4800**——"远小于面积"这一句才是判据的要害：
    // 一个把整个方块都算成边缘的实现（比如忘了求梯度）会在这里露馅
    CHECK(o.dCount > 280.0);
    CHECK(o.dCount < 280.0 * 6.0);
    CHECK(o.dCount < kBlockArea * 0.5);
    CHECK(o.dRatio == doctest::Approx(o.dCount / (static_cast<double>(kW) * kH)));

    // 边缘区域的重心 = 方块中心（边框是对称的）
    const HRegion regEdge = o.img.Threshold(30.0, 255.0);
    double dRow = 0.0, dCol = 0.0;
    regEdge.AreaCenter(&dRow, &dCol);
    CHECK(dRow == doctest::Approx(0.5 * (kBlockR1 + kBlockR2)).epsilon(0.05));
    CHECK(dCol == doctest::Approx(0.5 * (kBlockC1 + kBlockC2)).epsilon(0.05));
}

TEST_CASE("EdgeImage 09-18: Canny 的边比 Sobel 的细；图糊了幅值就低") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadEdge(registry);
    REQUIRE(pTool);
    const HImage img = blockImage();

    const Out oSobel = runEdge(pTool.get(), basePs(QStringLiteral("sobel")), img);
    REQUIRE(oSobel.st == ToolStatus::Ok);

    // 20260918 ZJH 比"细"必须在**糊过的图**上比，这一点是实测教会的：
    // 合成图上的方块是个理想阶跃，Sobel 3×3 对它的响应本来就只有 2 px 宽（梯度在相邻两像素上对称），
    // 非极大值抑制没有东西可压——实测 Canny 540 对 Sobel 560，几乎一样。
    // 边被糊开之后才有区别：Sobel 的幅值摊在好几个像素上，Canny 的 NMS 只留脊线那一条
    const HImage imgBlur = img.GaussFilter(9);
    ParamSet psSobelBlur = basePs(QStringLiteral("sobel"));
    psSobelBlur.set(QStringLiteral("edgeThreshold"), 8.0);
    const Out oSobelBlur = runEdge(pTool.get(), psSobelBlur, imgBlur);
    REQUIRE(oSobelBlur.st == ToolStatus::Ok);
    ParamSet psCannyBlur = basePs(QStringLiteral("canny"));
    psCannyBlur.set(QStringLiteral("smooth"), 1.0);
    psCannyBlur.set(QStringLiteral("lowThreshold"), 5.0);
    psCannyBlur.set(QStringLiteral("highThreshold"), 15.0);
    psCannyBlur.set(QStringLiteral("edgeThreshold"), 8.0);
    const Out oCannyBlur = runEdge(pTool.get(), psCannyBlur, imgBlur);
    REQUIRE_MESSAGE(oCannyBlur.st == ToolStatus::Ok, oCannyBlur.strErr.toStdString());
    CHECK(oCannyBlur.dCount > 0.0);                              // 边还在
    CHECK(oCannyBlur.dCount < oSobelBlur.dCount * 0.7);          // 但明显比 Sobel 的细

    // 20260918 ZJH 图糊了 → 边变缓 → 梯度变小。这条证明幅值真的是**梯度**，
    // 而不是别的什么随图变化的量（比如灰度本身：糊一下均值根本不变）
    const Out oBlur = runEdge(pTool.get(), basePs(QStringLiteral("sobel")), imgBlur);
    REQUIRE(oBlur.st == ToolStatus::Ok);
    CHECK(oBlur.dMaxAmp < oSobel.dMaxAmp);
}

TEST_CASE("EdgeImage 09-18: 二值输出是真 0/255；判定按边缘占比走") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadEdge(registry);
    REQUIRE(pTool);

    ParamSet psBin = basePs(QStringLiteral("sobel"));
    psBin.set(QStringLiteral("binaryOut"), true);
    const Out oBin = runEdge(pTool.get(), psBin, blockImage());
    REQUIRE(oBin.st == ToolStatus::Ok);
    HTuple htRel;
    const HTuple htAbs = oBin.img.GrayHisto(HRegion(0.0, 0.0, static_cast<double>(kH - 1),
                                                    static_cast<double>(kW - 1)), &htRel);
    double dOther = 0.0;
    for (Hlong i = 1; i < 255; ++i) dOther += htAbs[i].D();
    CHECK(dOther == doctest::Approx(0.0));        // 0 与 255 之外一个像素都没有
    CHECK(htAbs[255].D() == doctest::Approx(oBin.dCount));   // 白像素数 = 边缘点数

    // 判定：上限卡在实测占比之下该 NG，之上该 OK
    const double dRatio = oBin.dRatio;
    for (const auto& pr : {std::make_pair(dRatio * 0.5, false), std::make_pair(dRatio * 2.0, true)}) {
        ParamSet ps = basePs(QStringLiteral("sobel"));
        ps.set(QStringLiteral("ratioMax"), pr.first);
        const Out o = runEdge(pTool.get(), ps, blockImage());
        REQUIRE(o.st == ToolStatus::Ok);
        CHECK(o.bOk == pr.second);
    }
}

TEST_CASE("EdgeImage 09-18: 低阈高于高阈当场拒绝；没有输入图报键名；JSON 往返") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadEdge(registry);
    REQUIRE(pTool);
    QString strErr;

    // 20260918 ZJH 低阈 > 高阈 → 滞后阈值接不上断边 → 边碎成一段一段，而节点照样返回 Ok。
    // "跑得通但结果悄悄变差"是最难查的一类，当场拒绝
    ParamSet psBad = basePs(QStringLiteral("canny"));
    psBad.set(QStringLiteral("lowThreshold"), 80.0);
    psBad.set(QStringLiteral("highThreshold"), 40.0);
    CHECK_FALSE(pTool->applyParams(psBad, &strErr));
    CHECK(strErr.contains(QStringLiteral("低阈")));

    // 没有输入图
    ParamSet psOk = basePs(QStringLiteral("sobel"));
    REQUIRE(pTool->applyParams(psOk, &strErr));
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("边缘图");
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    CHECK(ctx.strError.contains(QStringLiteral("图像源.image")));

    // JSON 往返
    ParamSet psFull = basePs(QStringLiteral("canny"));
    psFull.set(QStringLiteral("smooth"), 2.5);
    psFull.set(QStringLiteral("lowThreshold"), 15.0);
    psFull.set(QStringLiteral("highThreshold"), 45.0);
    psFull.set(QStringLiteral("edgeThreshold"), 50.0);
    psFull.set(QStringLiteral("binaryOut"), true);
    REQUIRE(pTool->applyParams(psFull, &strErr));
    QJsonObject o;
    pTool->save(o);
    CHECK(o.value(QStringLiteral("method")).toString() == QStringLiteral("canny"));
    CHECK(o.value(QStringLiteral("smooth")).toDouble() == doctest::Approx(2.5));
    CHECK(o.value(QStringLiteral("binaryOut")).toBool() == true);
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("EdgeImage"));
    REQUIRE(pOther);
    pOther->load(o);
    QJsonObject o2;
    pOther->save(o2);
    CHECK(o2 == o);
}
