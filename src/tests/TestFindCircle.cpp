// 20260903 ZJH 找圆：合成实心圆半径 40 → 直径 80；限值；随基准系平移；空图不通过
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>
using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;
namespace {
std::unique_ptr<ITool> loadFindCircle(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("FindCircle"));
}
HImage discImage(double dRow, double dCol) {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 30.0);
    HRegion disc; disc.GenCircle(dRow, dCol, 40.0);
    return img.PaintRegion(disc, 220.0, "fill");
}
}
TEST_CASE("找圆: 直径 80、限值判定、随基准系平移、空图不通过、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadFindCircle(registry);
    REQUIRE(pTool);
    CHECK(pTool->category() == "测量");
    ParamSet ps;
    ps.set("circleRoi", QVariantMap{{"row", 100.0}, {"col", 100.0}, {"radius", 42.0}});
    ps.set("diameterMin", 75.0); ps.set("diameterMax", 85.0);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    table.setImage("图像源", "image", discImage(100.0, 100.0));
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "找圆";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("找圆.diameter")[0].toDouble() == doctest::Approx(80.0).epsilon(0.03));
    CHECK(table.scalar("找圆.row")[0].toDouble() == doctest::Approx(100.0).epsilon(0.01));
    CHECK(table.scalar("找圆.col")[0].toDouble() == doctest::Approx(100.0).epsilon(0.01));
    CHECK(table.scalar("找圆.ok")[0].toBool());
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("找圆.items"));
    REQUIRE(items.size() == 1);
    CHECK(items[0].strName == "直径"); CHECK(items[0].bOk);
    const QVector<OverlayItem> ov = overlaysFromList(table.scalar("找圆.overlay"));
    REQUIRE(ov.size() >= 2);                                               // 拟合圆 + 量测点折线
    CHECK(ov[0].kind == OverlayKind::Circle);
    CHECK(ov[0].dRadius == doctest::Approx(40.0).epsilon(0.03));
    ps.set("diameterMax", 78.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar("找圆.ok")[0].toBool());
    ps.set("diameterMax", 85.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    // 20260903 ZJH 基准系平移 (+20, +15)：圆也移过去，ROI 跟着走
    table.setImage("图像源", "image", discImage(120.0, 115.0));
    ctx.hoBase.HomMat2dIdentity();
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(20.0, 15.0);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("找圆.row")[0].toDouble() == doctest::Approx(120.0).epsilon(0.01));
    CHECK(table.scalar("找圆.diameter")[0].toDouble() == doctest::Approx(80.0).epsilon(0.03));
    // 20260903 ZJH 空图：拟合失败 → NaN、不通过、状态 Ok
    HImage flat; flat.GenImageConst("byte", 200, 200);
    table.setImage("图像源", "image", flat);
    ctx.hoBase.HomMat2dIdentity();
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("找圆.diameter")[0].toDouble()));
    CHECK_FALSE(table.scalar("找圆.ok")[0].toBool());
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("FindCircle");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}
