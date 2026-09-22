// 20260923 ZJH 景深融合 / EDOF（用户 09-22：「现场有高低差，这个算法可以在视野内让成像完全一致进行检测」）。
// 覆盖策略与 TestPhotometric 逐字相同：参数层必跑，算子层在没有 3D Metrology 授权时判为许可错误。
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
std::unique_ptr<ITool> loadEdof(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("DepthOfFieldFusion"));
}
// 20260923 ZJH 造一层"某个区域清晰、别处糊"的图：先画几块方块（高频细节），
// 再对**整张**做不同强度的高斯模糊——模糊越轻越"清晰"。
// 三层用不同模糊强度，depth_from_focus 应当能分出哪层最清晰
HImage focusLayer(double dBlurSigma) {
    HImage img;
    img.GenImageConst("byte", 128, 128);
    img = img.ScaleImage(0.0, 40.0);
    // 几块亮方块当细节
    HRegion r1; r1.GenRectangle1(20.0, 20.0, 50.0, 50.0);
    HRegion r2; r2.GenRectangle1(70.0, 70.0, 100.0, 100.0);
    img = img.PaintRegion(r1, 220.0, "fill");
    img = img.PaintRegion(r2, 200.0, "fill");
    if (dBlurSigma > 0.01) img = img.GaussFilter(static_cast<Hlong>(dBlurSigma) * 2 + 1);
    return img;
}
}   // namespace

TEST_CASE("景深融合 参数层: 层数下限与 255 上限") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadEdof(registry);
    REQUIRE_MESSAGE(pTool, "DepthOfFieldFusion 插件没装上——检查 quartz_tool_edof 是否进了依赖表");
    CHECK(pTool->typeName() == "DepthOfFieldFusion");
    CHECK(pTool->displayName() == QStringLiteral("景深融合"));

    ParamSet ps;
    QString strErr;

    SUBCASE("三层的正常配法：过") {
        ps.set("imageFrom", QStringLiteral("焦1.image,焦2.image,焦3.image"));
        CHECK_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    }

    SUBCASE("只有一层：拒——没有多层就无所谓融合") {
        ps.set("imageFrom", QStringLiteral("焦1.image"));
        CHECK_FALSE(pTool->applyParams(ps, &strErr));
        CHECK(strErr.contains(QStringLiteral("至少要 2 个对焦层")));
    }

    SUBCASE("**超过 255 层要拦住**：深度图是 byte，像素值就是层号，再多会被悄悄截断") {
        QStringList lst;
        for (int i = 0; i < 300; ++i) lst << QStringLiteral("焦%1.image").arg(i);
        ps.set("imageFrom", lst.join(QLatin1Char(',')));
        CHECK_FALSE(pTool->applyParams(ps, &strErr));
        CHECK(strErr.contains(QStringLiteral("255")));
        // 拦住比让用户拿到一张悄悄截断的深度图好——后者看起来完全正常
    }
}

TEST_CASE("景深融合 参数层: 每个声明过的键都必须能存盘再读回来") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadEdof(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("imageFrom", QStringLiteral("a.image,b.image,c.image,d.image"));
    ps.set("filter", QStringLiteral("highpass"));
    ps.set("filterMask", 11);
    ps.set("selection", QStringLiteral("next_maximum"));
    ps.set("outputFused", false);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());

    QJsonObject saved;
    pTool->save(saved);
    std::unique_ptr<ITool> pBack = registry.create(QStringLiteral("DepthOfFieldFusion"));
    REQUIRE(pBack);
    pBack->load(saved);
    QJsonObject again;
    pBack->save(again);

    for (const ParamSpec& spec : pTool->paramSpecs()) {
        if (spec.type == ParamType::Button) continue;
        CAPTURE(spec.strKey.toStdString());
        CHECK_MESSAGE(saved.contains(spec.strKey), "这个键声明过却没被 toJson 写出去：存盘再打开就会丢");
        CHECK(saved.value(spec.strKey) == again.value(spec.strKey));
    }
}

TEST_CASE("景深融合 运行层: 缺层与图幅不一致要点名说清楚") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadEdof(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("imageFrom", QStringLiteral("焦1.image,焦2.image,焦3.image"));
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));

    SUBCASE("少接一层：点名是哪一个") {
        ResultTable table;
        table.setImage("焦1", "image", focusLayer(0.0));
        table.setImage("焦2", "image", focusLayer(2.0));
        RunContext rc; rc.pTable = &table;
        ToolContext ctx(rc); ctx.strNode = "融合";
        CHECK(pTool->run(ctx) == ToolStatus::BadInput);
        CHECK(ctx.strError.contains(QStringLiteral("焦3.image")));
    }

    SUBCASE("图幅不一致：说清楚是第几层") {
        ResultTable table;
        table.setImage("焦1", "image", focusLayer(0.0));
        table.setImage("焦2", "image", focusLayer(2.0));
        HImage small; small.GenImageConst("byte", 64, 64);
        table.setImage("焦3", "image", small);
        RunContext rc; rc.pTable = &table;
        ToolContext ctx(rc); ctx.strNode = "融合";
        CHECK(pTool->run(ctx) == ToolStatus::BadInput);
        CHECK(ctx.strError.contains(QStringLiteral("第 3 层")));
    }
}

TEST_CASE("景深融合 算子层: 真跑一遍（没有 3D Metrology 授权时判为许可错误，不算缺陷）") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadEdof(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("imageFrom", QStringLiteral("焦1.image,焦2.image,焦3.image"));
    ps.set("outputFused", true);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));

    ResultTable table;
    table.setImage("焦1", "image", focusLayer(0.0));   // 最清晰
    table.setImage("焦2", "image", focusLayer(2.0));
    table.setImage("焦3", "image", focusLayer(4.0));   // 最糊
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "融合";
    const ToolStatus st = pTool->run(ctx);

    // 20260923 ZJH 硬判必须跑通，理由与 TestPhotometric 那条逐字相同：
    // **判据宽到能容下缺陷，就不是判据了**
    CAPTURE(ctx.strError.toStdString());
    REQUIRE(st == ToolStatus::Ok);
    CHECK(table.hasImage(QStringLiteral("融合.fused")));   // 用户要拿去检测的那一张
    CHECK(table.hasImage(QStringLiteral("融合.depth")));
    CHECK(table.hasImage(QStringLiteral("融合.confidence")));
    CHECK(table.scalar("融合.usedLayers")[0].toInt() == 3);
    CHECK(table.scalar("融合.ok")[0].toBool());
}

// 20260923 ZJH 每个枚举取值都要能真跑，理由同 TestPhotometric
TEST_CASE("景深融合: 枚举里每一个取值都必须真的跑得通") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadEdof(registry);
    REQUIRE(pTool);
    ResultTable table;
    table.setImage("焦1", "image", focusLayer(0.0));
    table.setImage("焦2", "image", focusLayer(2.0));
    table.setImage("焦3", "image", focusLayer(4.0));

    for (const ParamSpec& spec : pTool->paramSpecs()) {
        if (spec.type != ParamType::Enum) continue;
        for (const QVariant& varVal : spec.lstEnumValue) {
            CAPTURE(spec.strKey.toStdString());
            CAPTURE(varVal.toString().toStdString());
            ParamSet ps;
            ps.set("imageFrom", QStringLiteral("焦1.image,焦2.image,焦3.image"));
            ps.set(spec.strKey, varVal);
            QString strErr;
            REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
            RunContext rc; rc.pTable = &table;
            ToolContext ctx(rc); ctx.strNode = "融合";
            const ToolStatus st2 = pTool->run(ctx);
            CAPTURE(ctx.strError.toStdString());
            CHECK_MESSAGE(st2 == ToolStatus::Ok, "这个枚举取值 HALCON 不认——界面上不该摆出来");
        }
    }
}
