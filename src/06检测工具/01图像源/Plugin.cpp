// 20260903 ZJH 每个算子 DLL 必须导出且签名永不变更的两个函数（spec §5.7）
#include "ImageSourceTool.h"
#include "IToolRegistry.h"
#include "ToolPluginAbi.h"
#include <QtGlobal>
namespace {
// 20261031 ZJH 本插件的 ABI 指纹：名字取 CMake 下发的目标名，版本 0.1
const quartz::abi::ToolPluginAbi s_abi = quartz::abi::makeFingerprint(QUARTZ_PLUGIN_NAME, "0.1");
}
// 20261031 ZJH 导出：交回本插件的 ABI 指纹，供宿主核对版本
extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }
// 20261031 ZJH 导出：宿主加载后调它，把图像源的工厂登记进注册表
extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    quartz::abi::guardRegistration(QUARTZ_PLUGIN_NAME, [&] {   // 20260929 ZJH 规范审查 P0-8：异常不许穿出 extern "C" 入口
        QString strErr;  // 20261031 ZJH 登记失败的原因
        // 20261031 ZJH 按类型名登记工厂，重名等原因被拒时返回假
        if (!registry.registerTool(quartz::tools::ImageSourceTool::staticTypeName(),
                                   [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tools::ImageSourceTool); }, &strErr)) {
            // 20261031 ZJH 被拒时打一条警告，不依赖宿主的日志
            qWarning("%s", qPrintable(QStringLiteral("%1: registerTool(%2) failed: %3").arg(QLatin1String(QUARTZ_PLUGIN_NAME), quartz::tools::ImageSourceTool::staticTypeName(), strErr)));
        }
    });
}
