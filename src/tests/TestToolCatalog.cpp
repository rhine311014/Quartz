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

TEST_CASE("工具目录：通信档与三个通信节点") {
    // 20260913 ZJH M4-P5：ToolCategory 原本只有七档、没有通信，而既有的「每个已登记类型都要归类」
    // 那条会因此红——三个新算子会落到「其它」。这里补的是通信档自身的名称与配色
    CHECK(ToolCatalog::categoryName(ToolCategory::Comm) == QStringLiteral("通信"));
    // 20260913 ZJH ThemeTokens 只有 6 个节点色，没有通信专属色，与模板类别一样映射到「其它」色。
    // **有意不动 ThemeTokens**：那是界面线的地盘，为一个新类别加令牌不值得
    CHECK(ToolCatalog::categoryColor(ToolCategory::Comm, darkTokens()) == darkTokens().colorNodeOther);
    for (const QString& strType : {QStringLiteral("PlcRead"), QStringLiteral("PlcWrite"),
                                   QStringLiteral("SendResult")}) {
        const ToolInfo ti = ToolCatalog::info(strType);
        CHECK_MESSAGE(ti.category == ToolCategory::Comm, strType.toStdString());
        CHECK_FALSE(ti.bHiddenByDefault);
        CHECK(ti.strDisplay != strType);   // 有中文名，不是回退值
    }
}
