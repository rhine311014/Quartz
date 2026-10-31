// 20261021 ZJH 由 scripts/new_tool.ps1 从 00模板 生成（颜色识别 / ColorRecognize）：算法写进 ColorRecognizeTool::run()，参数写进 ColorRecognizeParams
// 20260903 ZJH 每个算子 DLL 必须导出且签名永不变更的两个函数（spec §5.7）
#include "IToolRegistry.h"
#include "ColorRecognizeTool.h"
#include "ToolPluginAbi.h"
#include <QtGlobal>   // 20260903 ZJH qWarning：登记失败时插件自己喊一声，不依赖宿主的 Logger

namespace {
// 20260903 ZJH 名字取 CMake 下发的 QUARTZ_PLUGIN_NAME（终审 M7）：手写字面量与 DLL 目标名会各改各的，
// 面板上「哪个文件登记了哪个名字」就对不上；宏的值就是 target 名，等于 DLL 文件名去掉扩展名
const quartz::abi::ToolPluginAbi s_abi = quartz::abi::makeFingerprint(QUARTZ_PLUGIN_NAME, "0.1");
}

// 20261031 ZJH 导出函数一：宿主先取这份指纹核对，对不上就跳过本插件、不登记它的算子
extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }

// 20261031 ZJH 导出函数二：指纹核对通过后由宿主调用，登记本算子的工厂
extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    quartz::abi::guardRegistration(QUARTZ_PLUGIN_NAME, [&] {   // 20260929 ZJH 规范审查 P0-8：异常不许穿出 extern "C" 入口
        QString strErr;  // 20261031 ZJH 登记失败时注册表写回的原因
        // 20260903 ZJH 返回值不能丢（终审 I1）：重名被拒时插件一声不吭，宿主只看到「表没变大」，
        // 用户面对的就是一个没有原因的空插件。这里 qWarning 走 Qt 自己的消息处理器，宿主日志没起也打得出来
        if (!registry.registerTool(quartz::tools::ColorRecognizeTool::staticTypeName(),
                                   [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tools::ColorRecognizeTool); }, &strErr)) {
            // 20261031 ZJH 登记被拒时报出插件名、类型名与原因
            qWarning("%s", qPrintable(QStringLiteral("%1: registerTool(%2) failed: %3")
                                          .arg(QLatin1String(QUARTZ_PLUGIN_NAME),
                                               quartz::tools::ColorRecognizeTool::staticTypeName(), strErr)));
        }
    });
}
