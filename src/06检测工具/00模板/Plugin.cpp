// 20260903 ZJH 每个算子 DLL 必须导出且签名永不变更的两个函数（spec §5.7）
#include "IToolRegistry.h"
#include "TemplateTool.h"
#include "ToolPluginAbi.h"

namespace {
const quartz::abi::ToolPluginAbi s_abi = quartz::abi::makeFingerprint("template", "0.1");
}

extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }

extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    QString strErr;
    registry.registerTool(quartz::tools::TemplateTool::staticTypeName(),
                          [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tools::TemplateTool); }, &strErr);
}
