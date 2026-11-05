// 20260905 ZJH 每个算子 DLL 必须导出且签名永不变更的两个函数（spec §5.7）
#include "IToolRegistry.h"
#include "DataCodeTool.h"
#include "ToolPluginAbi.h"
#include <QtGlobal>   // 20260905 ZJH qWarning：登记失败时插件自己喊一声，不依赖宿主的 Logger
namespace {
// 20260905 ZJH 名字取 CMake 下发的 QUARTZ_PLUGIN_NAME：手写字面量与 DLL 目标名会各改各的，
// 面板上「哪个文件登记了哪个名字」就对不上；宏的值就是 target 名，等于 DLL 文件名去掉扩展名
const quartz::abi::ToolPluginAbi s_abi = quartz::abi::makeFingerprint(QUARTZ_PLUGIN_NAME, "0.1");
}
// 20261031 ZJH 导出函数一：宿主装载 DLL 后先取指纹，核对不上就不用这个插件
extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }
// 20261031 ZJH 导出函数二：把本插件的工具工厂登记进宿主的注册表
extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    quartz::abi::guardRegistration(QUARTZ_PLUGIN_NAME, [&] {   // 20260929 ZJH 规范审查 P0-8：异常不许穿出 extern "C" 入口
        QString strErr;  // 20261031 ZJH 登记失败时的原因
        // 20260905 ZJH 返回值不能丢：重名被拒时插件一声不吭，宿主只看到「表没变大」，
        // 用户面对的就是一个没有原因的空插件
        if (!registry.registerTool(quartz::tools::DataCodeTool::staticTypeName(),
                                   [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tools::DataCodeTool); }, &strErr)) {
            // 20261031 ZJH 打一条警告：插件名、类型名与失败原因
            qWarning("%s", qPrintable(QStringLiteral("%1: registerTool(%2) failed: %3")
                                          .arg(QLatin1String(QUARTZ_PLUGIN_NAME),
                                               quartz::tools::DataCodeTool::staticTypeName(), strErr)));
        }
    });
}
