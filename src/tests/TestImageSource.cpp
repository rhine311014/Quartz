// 20260903 ZJH 图像源：帧 → 结果表 image/width/height，多通道转灰度；没帧 BadInput；ok/items/overlay 键齐全
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <HalconCpp.h>
using namespace quartz::vision;
using namespace quartz::abi;
namespace {
std::unique_ptr<ITool> loadTool(ToolRegistry& registry, const QString& strType) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(strType);
}
}
TEST_CASE("图像源: 灰度直通、RGB 转灰度、无帧 BadInput、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, "ImageSource");
    REQUIRE(pTool);
    CHECK(pTool->category() == "采集");
    CHECK(pTool->paramSpecs().size() == 1);
    CHECK(pTool->paramSpecs()[0].strKey == "toGray");
    CHECK(pTool->paramSpecs()[0].tier == ParamTier::Field);
    CHECK_FALSE(pTool->paramSpecs()[0].strGroup.isEmpty());
    ParamSet ps;
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    auto pFrame = std::make_shared<Frame>();
    pFrame->hoImage.GenImageConst("byte", 64, 48);
    ResultTable table;
    RunContext rc; rc.frame = pFrame; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "图像源";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.hasImage("图像源.image"));
    CHECK(table.image("图像源.image").Width() == 64);
    CHECK(table.scalar("图像源.width")[0].toLongLong() == 64);
    CHECK(table.scalar("图像源.height")[0].toLongLong() == 48);
    CHECK(table.scalar("图像源.ok")[0].toBool());
    CHECK(table.hasScalar("图像源.items"));
    CHECK(table.hasScalar("图像源.overlay"));
    // 20260903 ZJH RGB 三通道 → 灰度单通道
    auto pRgb = std::make_shared<Frame>();
    HalconCpp::HImage r, g, b;
    r.GenImageConst("byte", 32, 32); g.GenImageConst("byte", 32, 32); b.GenImageConst("byte", 32, 32);
    pRgb->hoImage = r.Compose3(g, b);
    rc.frame = pRgb;
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.image("图像源.image").CountChannels() == 1);
    ps.set("toGray", false);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.image("图像源.image").CountChannels() == 3);
    // 20260903 ZJH 没帧：BadInput，ok=false
    rc.frame.reset();
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    CHECK_FALSE(table.scalar("图像源.ok")[0].toBool());
    CHECK_FALSE(ctx.strError.isEmpty());
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("ImageSource");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
    CHECK(o.value("toGray").toBool() == false);
}
