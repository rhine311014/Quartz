#include "ToolCatalog.h"
#include "ToolRegistry.h"
#include "PluginHost.h"
#include "TriggerModeText.h"   // 20260907 ZJH U1-b Task 4：触发模式中文映射的用例（+1），与 ToolCatalog 用例合放一个文件——简报原文：四行映射不值得单独开一个测试文件
#include <doctest/doctest.h>
#include <QCoreApplication>

using namespace quartz;
using namespace quartz::ui;

TEST_CASE("目录覆盖全部已加载算子且中文名非空") {
    vision::ToolRegistry registry;
    vision::PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    const QStringList lstTypes = registry.typeNames();
    REQUIRE(lstTypes.size() >= 12);
    for (const QString& strType : lstTypes) {
        const ToolInfo ti = ToolCatalog::info(strType);
        CHECK_MESSAGE(ti.category != ToolCategory::Other, strType.toStdString());   // 每个已登记类型都要归类
        CHECK_FALSE(ti.strDisplay.isEmpty());
        CHECK(ti.strDisplay != strType);                                              // 中文名不是回退值
    }
}

TEST_CASE("未知类型回退为其它加类型名") {
    const ToolInfo ti = ToolCatalog::info(QStringLiteral("NoSuchTool"));
    CHECK(ti.category == ToolCategory::Other);
    CHECK(ti.strDisplay == QStringLiteral("NoSuchTool"));
    CHECK(ti.strType == QStringLiteral("NoSuchTool"));
}

TEST_CASE("类别名与类别色") {
    CHECK(ToolCatalog::categoryName(ToolCategory::Locate) == QStringLiteral("定位"));
    CHECK(ToolCatalog::categoryColor(ToolCategory::Judge, darkTokens()) == darkTokens().colorNodeJudge);
    CHECK(ToolCatalog::info(QStringLiteral("Template")).bHiddenByDefault);
    CHECK_FALSE(ToolCatalog::info(QStringLiteral("Judge")).bHiddenByDefault);
}

TEST_CASE("triggerModeText: 四种模式中文且未知回退") {
    using quartz::vision::TriggerMode;
    CHECK(quartz::ui::triggerModeText(TriggerMode::Continuous) == QStringLiteral("连续"));
    CHECK(quartz::ui::triggerModeText(TriggerMode::Hardware) == QStringLiteral("硬触发"));
    CHECK(quartz::ui::triggerModeText(TriggerMode::Software) == QStringLiteral("软触发"));
    CHECK(quartz::ui::triggerModeText(TriggerMode::Comm) == QStringLiteral("通信"));
    CHECK_FALSE(quartz::ui::triggerModeText(static_cast<TriggerMode>(99)).isEmpty());
}
