// 20260903 ZJH 每个算子 DLL 必须导出且签名永不变更的两个函数（spec §5.7）
#include "VariationCompareTool.h"
#include "IToolRegistry.h"
#include "ToolPluginAbi.h"
#include <QtGlobal>
namespace {
const quartz::abi::ToolPluginAbi s_abi = quartz::abi::makeFingerprint(QUARTZ_PLUGIN_NAME, "0.1");
}
extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }
extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    quartz::abi::guardRegistration(QUARTZ_PLUGIN_NAME, [&] {   // 20260929 ZJH 规范审查 P0-8：异常不许穿出 extern "C" 入口
        QString strErr;
        if (!registry.registerTool(quartz::tools::VariationCompareTool::staticTypeName(),
                                   [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tools::VariationCompareTool); }, &strErr)) {
            qWarning("%s", qPrintable(QStringLiteral("%1: registerTool(%2) failed: %3").arg(QLatin1String(QUARTZ_PLUGIN_NAME), quartz::tools::VariationCompareTool::staticTypeName(), strErr)));
        }
    });
}
