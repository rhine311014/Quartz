// 20260903 ZJH 真插件走真目录（exe 旁的 plugins/tools，就是 Paths::pluginsTools() 的缺省根）
#include <doctest/doctest.h>
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <HalconCpp.h>

using namespace quartz::vision;
using namespace quartz::abi;

static std::unique_ptr<ITool> loadTemplateTool(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("Template"));
}

TEST_CASE("模板插件: 从 plugins/tools 加载并创建 Template 算子") {
    PluginHost host;
    ToolRegistry registry;
    REQUIRE(host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry) >= 1);
    const auto recs = host.records();
    auto it = std::find_if(recs.begin(), recs.end(), [](const PluginRecord& r) { return r.strFile == "quartz_tool_template.dll"; });
    REQUIRE(it != recs.end());
    CHECK(it->bLoaded);
    CHECK(it->strName == "quartz_tool_template");   // 20260903 ZJH 指纹名改由 CMake 的 QUARTZ_PLUGIN_NAME 下发（终审 M7），等于 DLL 目标名
    std::unique_ptr<ITool> pTool = registry.create("Template");
    REQUIRE(pTool);
    CHECK(pTool->displayName() == "模板算子");
    CHECK(pTool->category() == "输出");
    CHECK(pTool->paramSpecs().size() == 2);
    CHECK(pTool->paramSpecs()[0].tier == ParamTier::Expert);   // 20260903 ZJH 层级必填：没有分层的参数界面画不出来
    CHECK(pTool->outputFields().size() == 5);
}

TEST_CASE("模板插件: run 写出 elapsedUs 与 width 且状态 Ok；simulateFail 转 Failed") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTemplateTool(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("delayMs", 5);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    auto pFrame = std::make_shared<Frame>();
    pFrame->hoImage.GenImageConst("byte", 64, 48);
    ResultTable table;
    RunContext rc; rc.frame = pFrame; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "模板";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("模板.elapsedUs")[0].toLongLong() >= 5000);
    CHECK(table.scalar("模板.width")[0].toLongLong() == 64);
    ps.set("simulateFail", true);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Failed);
    // 20260914 ZJH M0-T2（U-07）：文案改成中文了——U-07 之后这句话会直接出现在操作员眼前（三处消费），
    // 不再只是给开发者看的日志。括号里仍带参数名，定位的能力没丢
    CHECK(ctx.strError == QStringLiteral("模拟失败（simulateFail=true）"));
}

TEST_CASE("模板插件: load(save()) 恒等与参数校验回显") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTemplateTool(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("delayMs", 5000);                                  // 20260903 ZJH 越上界，应钳到 1000
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o;
    pTool->save(o);
    CHECK(o.value("delayMs").toInt() == 1000);
    std::unique_ptr<ITool> pOther = registry.create("Template");
    REQUIRE(pOther);
    pOther->load(o);
    QJsonObject o2;
    pOther->save(o2);
    CHECK(o2 == o);
}
