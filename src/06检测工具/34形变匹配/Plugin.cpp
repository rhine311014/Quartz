// 20260903 ZJH 每个算子 DLL 必须导出且签名永不变更的两个函数（spec §5.7）
#include "DeformableMatchTool.h"
#include "IToolRegistry.h"
#include "ToolPluginAbi.h"
#include <QtGlobal>
namespace {
// 20261031 ZJH 本插件的指纹：名字取 CMake 下发的「QUARTZ_PLUGIN_NAME」，版本 0.1，编译器 / Qt / HALCON 版本取本编译单元的宏
const quartz::abi::ToolPluginAbi s_abi = quartz::abi::makeFingerprint(QUARTZ_PLUGIN_NAME, "0.1");
}
// 20261031 ZJH 导出函数一：主程序加载 DLL 后先取指纹，与自己的编译环境逐字段比对（名字与版本不比），不符就跳过本插件
extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }
// 20261031 ZJH 导出函数二：指纹核对通过后主程序调它，把本算子的工厂登记进主程序的注册表
extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    quartz::abi::guardRegistration(QUARTZ_PLUGIN_NAME, [&] {   // 20260929 ZJH 规范审查 P0-8：异常不许穿出 extern "C" 入口
        QString strErr;  // 20261031 ZJH 登记失败时注册表写回的原因
        // 20261031 ZJH 按类型名登记工厂：工厂每调一次新建一个算子实例，类型名重名会被拒绝
        if (!registry.registerTool(quartz::tools::DeformableMatchTool::staticTypeName(),
                                   [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tools::DeformableMatchTool); }, &strErr)) {
            // 20261031 ZJH 登记失败：插件自己用「qWarning」报出插件名、类型名与原因，不依赖宿主的日志
            qWarning("%s", qPrintable(QStringLiteral("%1: registerTool(%2) failed: %3").arg(QLatin1String(QUARTZ_PLUGIN_NAME), quartz::tools::DeformableMatchTool::staticTypeName(), strErr)));
        }
    });
}
