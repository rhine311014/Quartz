// 20260903 ZJH 每个算子 DLL 必须导出且签名永不变更的两个函数（spec §5.7）
#include "VariationCompareTool.h"
#include "IToolRegistry.h"
#include "ToolPluginAbi.h"
#include <QtGlobal>
namespace {
const quartz::abi::ToolPluginAbi s_abi = quartz::abi::makeFingerprint(QUARTZ_PLUGIN_NAME, "0.1");  // 20261031 ZJH 本插件的 ABI 指纹：名字是 CMake 注入的目标名，版本写死「0.1」
}
// 20261031 ZJH 导出指纹：宿主登记前先调它，与自己的编译环境逐字段比，不一致就不装
extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }
// 20261031 ZJH 导出注册函数：把本算子的工厂登记进宿主的工具注册表
extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    quartz::abi::guardRegistration(QUARTZ_PLUGIN_NAME, [&] {   // 20260929 ZJH 规范审查 P0-8：异常不许穿出 extern "C" 入口
        QString strErr;  // 20261031 ZJH 登记失败时注册表写回的原因
        // 20261031 ZJH 按类型名登记工厂，工厂每调一次新建一个算子实例，重名会被拒绝
        if (!registry.registerTool(quartz::tools::VariationCompareTool::staticTypeName(),
                                   [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tools::VariationCompareTool); }, &strErr)) {
            // 20261031 ZJH 登记失败只落一条告警，不抛异常
            qWarning("%s", qPrintable(QStringLiteral("%1: registerTool(%2) failed: %3").arg(QLatin1String(QUARTZ_PLUGIN_NAME), quartz::tools::VariationCompareTool::staticTypeName(), strErr)));
        }
    });
}
