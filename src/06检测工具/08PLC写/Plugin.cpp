// 20260903 ZJH 每个算子 DLL 必须导出且签名永不变更的两个函数（spec §5.7）
#include "PlcWriteTool.h"
#include "IToolRegistry.h"
#include "ToolPluginAbi.h"
#include <QtGlobal>
namespace {
// 20261031 ZJH 插件指纹：带 ABI、编译器、Qt 与 HALCON 版本，名字取 CMake 下发的目标名
const quartz::abi::ToolPluginAbi s_abi = quartz::abi::makeFingerprint(QUARTZ_PLUGIN_NAME, "0.1");
}
// 20261031 ZJH 导出函数一：宿主装载 DLL 后先取指纹，核对不上就不用这个插件
extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }
// 20261031 ZJH 导出函数二：把本插件的工具工厂登记进宿主的注册表
extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    quartz::abi::guardRegistration(QUARTZ_PLUGIN_NAME, [&] {   // 20260929 ZJH 规范审查 P0-8：异常不许穿出 extern "C" 入口
        QString strErr;  // 20261031 ZJH 登记失败时的原因
        // 20261031 ZJH 登记「PlcWrite」类型的工厂，返回假（如重名被拒）时要自己报出来
        if (!registry.registerTool(quartz::tools::PlcWriteTool::staticTypeName(),
                                   [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tools::PlcWriteTool); }, &strErr)) {
            // 20261031 ZJH 打一条警告：插件名、类型名与失败原因
            qWarning("%s", qPrintable(QStringLiteral("%1: registerTool(%2) failed: %3").arg(QLatin1String(QUARTZ_PLUGIN_NAME), quartz::tools::PlcWriteTool::staticTypeName(), strErr)));
        }
    });
}
