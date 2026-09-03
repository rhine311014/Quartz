// 20260903 ZJH 卡尺：合成竖条（列 80..119 亮）→ 沿列方向量宽 40；限值判定；跟基准系平移；量不到边 → NaN 不通过但状态 Ok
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
std::unique_ptr<ITool> loadCaliper(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("Caliper"));
}
HImage barImage(double dColShift = 0.0) {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 30.0);
    HRegion bar; bar.GenRectangle1(0.0, 80.0 + dColShift, 199.0, 119.0 + dColShift);
    return img.PaintRegion(bar, 220.0, "fill");
}
QVariantMap rect2(double row, double col, double phi, double len1, double len2) { return {{"row", row}, {"col", col}, {"phi", phi}, {"len1", len1}, {"len2", len2}}; }
}
TEST_CASE("卡尺: 量宽 40、限值判定、随基准系平移、量不到边 NaN、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadCaliper(registry);
    REQUIRE(pTool);
    CHECK(pTool->category() == "测量");
    ParamSet ps;
    ps.set("measureRoi", rect2(100, 100, 0.0, 60, 10));
    ps.set("min", 35.0); ps.set("max", 45.0);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    table.setImage("图像源", "image", barImage());
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "卡尺";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.value")[0].toDouble() == doctest::Approx(40.0).epsilon(0.03));
    CHECK(table.scalar("卡尺.edge1Col")[0].toDouble() == doctest::Approx(79.5).epsilon(0.02));
    CHECK(table.scalar("卡尺.edge2Col")[0].toDouble() == doctest::Approx(119.5).epsilon(0.02));
    CHECK(table.scalar("卡尺.ok")[0].toBool());
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("卡尺.items"));
    REQUIRE(items.size() == 1);
    CHECK(items[0].strName == "宽度"); CHECK(items[0].strUnit == "px"); CHECK(items[0].bOk);
    const QVector<OverlayItem> ov = overlaysFromList(table.scalar("卡尺.overlay"));
    CHECK(ov.size() == 3);                                                 // 量测矩形 + 两条边
    CHECK(ov[0].kind == OverlayKind::Rect);
    // 20260903 ZJH 上限收紧到 38：不通过但状态 Ok
    ps.set("max", 38.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar("卡尺.ok")[0].toBool());
    ps.set("max", 45.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    // 20260903 ZJH 基准系平移 (0, +30)：条也右移 30，ROI 跟着走仍量到 40
    table.setImage("图像源", "image", barImage(30.0));
    ctx.hoBase.HomMat2dIdentity();
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(0.0, 30.0);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.value")[0].toDouble() == doctest::Approx(40.0).epsilon(0.03));
    CHECK(table.scalar("卡尺.edge1Col")[0].toDouble() == doctest::Approx(109.5).epsilon(0.02));
    // 20260903 ZJH 均匀图：量不到边 → value NaN、ok=false、状态 Ok（业务结果不是故障）
    HImage flat; flat.GenImageConst("byte", 200, 200);
    table.setImage("图像源", "image", flat);
    ctx.hoBase.HomMat2dIdentity();
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("卡尺.value")[0].toDouble()));
    CHECK_FALSE(table.scalar("卡尺.ok")[0].toBool());
    CHECK(checkItemsFromList(table.scalar("卡尺.items")).size() == 1);
    // 20260903 ZJH 没有输入图：BadInput
    ResultTable empty; rc.pTable = &empty;
    ToolContext ctx2(rc); ctx2.strNode = "卡尺";
    CHECK(pTool->run(ctx2) == ToolStatus::BadInput);
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("Caliper");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}
