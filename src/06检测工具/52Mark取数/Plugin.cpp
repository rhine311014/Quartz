// 20261109 ZJH 每个算子 DLL 必须导出且签名永不变更的两个函数（spec §5.7）；与 13几何运算 的 Plugin.cpp 同一写法，只换类名
#include "IToolRegistry.h"
#include "MarkPickTool.h"
#include "ToolPluginAbi.h"
#include <QtGlobal>   // 20261109 ZJH qWarning：登记失败时插件自己喊一声，不依赖宿主的 Logger
namespace {
// 20261109 ZJH 名字取 CMake 下发的 QUARTZ_PLUGIN_NAME（= target 名 = DLL 文件名去掉扩展名）
const quartz::abi::ToolPluginAbi s_abi = quartz::abi::makeFingerprint(QUARTZ_PLUGIN_NAME, "0.1");
}
// 20261109 ZJH 导出函数一：宿主装载 DLL 后先取指纹，核对不上就不用这个插件
extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }
// 20261109 ZJH 导出函数二：把本插件的工具工厂登记进宿主的注册表
extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    quartz::abi::guardRegistration(QUARTZ_PLUGIN_NAME, [&] {   // 20261109 ZJH 异常不许穿出 extern "C" 入口
        QString strErr;  // 20261109 ZJH 登记失败时的原因
        // 20261109 ZJH 返回值不能丢：重名被拒时插件一声不吭，宿主只看到「表没变大」
        if (!registry.registerTool(quartz::tools::MarkPickTool::staticTypeName(),
                                   [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tools::MarkPickTool); }, &strErr)) {
            // 20261109 ZJH 打一条警告：插件名、类型名与失败原因
            qWarning("%s", qPrintable(QStringLiteral("%1: registerTool(%2) failed: %3")
                                          .arg(QLatin1String(QUARTZ_PLUGIN_NAME),
                                               quartz::tools::MarkPickTool::staticTypeName(), strErr)));
        }
    });
}
