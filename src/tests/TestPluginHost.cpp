// 20260903 ZJH 插件宿主：排序与过滤、指纹不符跳过并写明字段、合格插件登记、重名拒绝、目录缺失、同文件不重复加载
#include <doctest/doctest.h>
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QUuid>

using namespace quartz::vision;
using namespace quartz::abi;

static QString testPluginDir() {
    return QCoreApplication::applicationDirPath() + QStringLiteral("/testroot/plugins/tools");
}

TEST_CASE("PluginHost: 扫描目录按文件名排序并只认 quartz_tool_*.dll") {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_plugins_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    for (const char* szName : {"quartz_tool_b.dll", "quartz_tool_a.dll", "other.dll", "quartz_tool_c.txt"}) {
        QFile f(strDir + QLatin1Char('/') + QLatin1String(szName));
        REQUIRE(f.open(QIODevice::WriteOnly));   // 20260903 ZJH 0 字节文件：LoadLibrary 返回 193（不是有效的 Win32 应用），不会崩
        f.close();
    }
    PluginHost host;
    ToolRegistry registry;
    CHECK(host.loadAll(strDir, registry) == 0);
    const auto recs = host.records();
    REQUIRE(recs.size() == 2);
    CHECK(recs[0].strFile == "quartz_tool_a.dll");
    CHECK(recs[1].strFile == "quartz_tool_b.dll");
    CHECK_FALSE(recs[0].bLoaded);
    CHECK(recs[0].strReason.contains("LoadLibrary"));
    CHECK(registry.count() == 0);
    QDir(strDir).removeRecursively();
}

TEST_CASE("PluginHost: 指纹不符的插件被跳过且原因写明字段") {
    PluginHost host;
    ToolRegistry registry;
    host.loadAll(testPluginDir(), registry);
    const auto recs = host.records();
    auto it = std::find_if(recs.begin(), recs.end(), [](const PluginRecord& r) { return r.strFile == "quartz_tool_fakebad.dll"; });
    REQUIRE(it != recs.end());
    CHECK_FALSE(it->bLoaded);
    CHECK(it->strName == "quartz_tool_fakebad");   // 20260903 ZJH 指纹名改由 CMake 的 QUARTZ_PLUGIN_NAME 下发（终审 M7），等于 DLL 目标名
    CHECK(it->strReason.contains(QStringLiteral("nAbiVersion %1 != 999").arg(kAbiVersion)));   // 20260928 ZJH ⑤a：abi v3；20260930 ZJH v4 起按 kAbiVersion 拼
    CHECK_FALSE(registry.typeNames().contains("ShouldNeverRegister"));
}

TEST_CASE("PluginHost: 合格插件登记工厂，重名拒绝，同文件不重复加载") {
    PluginHost host;
    ToolRegistry registry;
    CHECK(host.loadAll(testPluginDir(), registry) == 1);
    const auto recs = host.records();
    auto it = std::find_if(recs.begin(), recs.end(), [](const PluginRecord& r) { return r.strFile == "quartz_tool_fakegood.dll"; });
    REQUIRE(it != recs.end());
    CHECK(it->bLoaded);
    CHECK(it->nToolsRegistered == 1);
    CHECK(it->strVersion == "0.1");
    REQUIRE(registry.typeNames().contains("FakeTool"));
    QString strErr;
    CHECK_FALSE(registry.registerTool("FakeTool", [] { return std::unique_ptr<ITool>(); }, &strErr));
    CHECK(strErr.contains("重名"));
    std::unique_ptr<ITool> pTool = registry.create("FakeTool");
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "FakeTool");
    ResultTable table;
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "假";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("假.answer")[0].toInt() == 42);
    // 20260903 ZJH 第二次扫同一目录：一个都不再加载，记录数不变
    CHECK(host.loadAll(testPluginDir(), registry) == 0);
    CHECK(host.records().size() == recs.size());
}

TEST_CASE("PluginHost: 目录不存在返回 0 且不报错") {
    PluginHost host;
    ToolRegistry registry;
    CHECK(host.loadAll(QStringLiteral("Z:/quartz/no/such/dir"), registry) == 0);
    CHECK(host.records().isEmpty());
}

TEST_CASE("ToolRegistry: create 未知类型返回空") {
    ToolRegistry registry;
    CHECK(registry.create("Nope") == nullptr);
    CHECK(registry.count() == 0);
    QString strErr;
    CHECK_FALSE(registry.registerTool("", [] { return std::unique_ptr<ITool>(); }, &strErr));
}
