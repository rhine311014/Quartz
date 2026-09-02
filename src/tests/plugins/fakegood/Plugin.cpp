// 20260903 ZJH 每个算子 DLL 必须导出且签名永不变更的两个函数（spec §5.7）
#include "FakeTool.h"
#include "IToolRegistry.h"
#include "ToolPluginAbi.h"

namespace {
// 20260903 ZJH 在本 DLL 的编译单元里展开 makeFingerprint：拿到的是本 DLL 的 MSVC/Qt/HALCON/Debug
const quartz::abi::ToolPluginAbi s_abi = quartz::abi::makeFingerprint("fakegood", "0.1");
}

extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }

extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    QString strErr;
    registry.registerTool(quartz::tests::FakeTool::staticTypeName(),
                          [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tests::FakeTool); }, &strErr);
}
