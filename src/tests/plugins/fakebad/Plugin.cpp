// 20260903 ZJH 指纹故意不符的插件：nAbiVersion 改成 999，主程序必须跳过它且面板写明「nAbiVersion <当前版本> != 999」（20260928 ZJH 现为 3）
#include "IToolRegistry.h"
#include "ToolPluginAbi.h"

namespace {
const quartz::abi::ToolPluginAbi s_abi = [] {
    // 20260903 ZJH 名字取 CMake 下发的 QUARTZ_PLUGIN_NAME（终审 M7），与 DLL 目标名永远一致
    quartz::abi::ToolPluginAbi fp = quartz::abi::makeFingerprint(QUARTZ_PLUGIN_NAME, "0.1");
    fp.nAbiVersion = 999;
    return fp;
}();
}

extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }

extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    // 20260903 ZJH 永远不该被调到：调到了就登记一个可疑名字，让测试看得见
    QString strErr;
    registry.registerTool(QStringLiteral("ShouldNeverRegister"), [] { return std::unique_ptr<quartz::abi::ITool>(); }, &strErr);
}
