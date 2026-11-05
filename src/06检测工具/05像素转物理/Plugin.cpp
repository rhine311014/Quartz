// 20260913 ZJH 每个算子 DLL 必须导出且签名永不变更的两个函数（spec §5.7）
#include "IToolRegistry.h"
#include "PixelToPhysicalTool.h"
#include "ToolPluginAbi.h"
#include <QtGlobal>   // 20260913 ZJH qWarning：登记失败时插件自己喊一声，不依赖宿主的 Logger

namespace {
// 20261031 ZJH 本插件的指纹：ABI 版本、MSVC / Qt / HALCON 版本与 Debug 标志在本编译单元编译时固化，宿主加载时逐字段比对
const quartz::abi::ToolPluginAbi s_abi = quartz::abi::makeFingerprint(QUARTZ_PLUGIN_NAME, "0.1");
}

// 20261031 ZJH 导出函数一：宿主加载 DLL 后先取指纹比对，对不上就不注册。返回静态指纹的地址，DLL 在内存里就一直有效
extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }

// 20261031 ZJH 导出函数二：把本插件的算子类型名与工厂登记进宿主的注册表
extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    quartz::abi::guardRegistration(QUARTZ_PLUGIN_NAME, [&] {   // 20260929 ZJH 规范审查 P0-8：异常不许穿出 extern "C" 入口
        QString strErr;  // 20261031 ZJH 登记失败时注册表写回的原因
        // 20261031 ZJH 按类型名登记工厂，工厂每调一次就新建一个算子实例。类型名重名会被拒绝，返回假
        if (!registry.registerTool(quartz::tools::PixelToPhysicalTool::staticTypeName(),
                                   [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tools::PixelToPhysicalTool); }, &strErr)) {
            // 20261031 ZJH 登记失败：插件自己用 qWarning 报出插件名、类型名与原因，不往外抛
            qWarning("%s", qPrintable(QStringLiteral("%1: registerTool(%2) failed: %3")
                                          .arg(QLatin1String(QUARTZ_PLUGIN_NAME),
                                               quartz::tools::PixelToPhysicalTool::staticTypeName(), strErr)));
        }
    });
}
