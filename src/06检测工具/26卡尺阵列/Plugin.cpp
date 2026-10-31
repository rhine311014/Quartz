// 20260903 ZJH 每个算子 DLL 必须导出且签名永不变更的两个函数（spec §5.7）
#include "CaliperArrayTool.h"
#include "IToolRegistry.h"
#include "ToolPluginAbi.h"
#include <QtGlobal>
namespace {
// 20261031 ZJH 本插件的指纹：ABI 版本、编译器、Qt 与 HALCON 版本、是否 Debug，取自本 DLL 的编译环境，插件版本号 0.1
const quartz::abi::ToolPluginAbi s_abi = quartz::abi::makeFingerprint(QUARTZ_PLUGIN_NAME, "0.1");
}
// 20261031 ZJH 导出函数一：宿主加载时先取指纹比对，对不上就不加载
extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }
// 20261031 ZJH 导出函数二：指纹对上后宿主调它，把本 DLL 的算子工厂登记进注册表
extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    quartz::abi::guardRegistration(QUARTZ_PLUGIN_NAME, [&] {   // 20260929 ZJH 规范审查 P0-8：异常不许穿出 extern "C" 入口
        QString strErr;  // 20261031 ZJH 登记失败时注册表给的原因
        // 20261031 ZJH 按类型名登记一个工厂（每调用一次新建一个算子实例），重名会被拒绝
        if (!registry.registerTool(quartz::tools::CaliperArrayTool::staticTypeName(),
                                   [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tools::CaliperArrayTool); }, &strErr)) {
            // 20261031 ZJH 登记失败只告警、不抛：报出插件名、类型名与原因
            qWarning("%s", qPrintable(QStringLiteral("%1: registerTool(%2) failed: %3").arg(QLatin1String(QUARTZ_PLUGIN_NAME), quartz::tools::CaliperArrayTool::staticTypeName(), strErr)));
        }
    });
}
