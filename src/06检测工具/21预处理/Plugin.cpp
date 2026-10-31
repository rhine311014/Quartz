// 20260903 ZJH 每个算子 DLL 必须导出且签名永不变更的两个函数（spec §5.7）
#include "PreprocessTool.h"
#include "IToolRegistry.h"
#include "ToolPluginAbi.h"
#include <QtGlobal>   // 20260903 ZJH qWarning：登记失败时插件自己喊一声，不依赖宿主的 Logger

namespace {
// 20260903 ZJH 名字取 CMake 下发的 QUARTZ_PLUGIN_NAME（终审 M7）：手写字面量与 DLL 目标名会各改各的
const quartz::abi::ToolPluginAbi s_abi = quartz::abi::makeFingerprint(QUARTZ_PLUGIN_NAME, "0.1");
}

// 20261031 ZJH 导出一：交回本插件的 ABI 指纹，宿主据此判断能不能加载
extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }

// 20261031 ZJH 导出二：把预处理算子的工厂登记进宿主的注册表
extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    quartz::abi::guardRegistration(QUARTZ_PLUGIN_NAME, [&] {   // 20260929 ZJH 规范审查 P0-8：异常不许穿出 extern "C" 入口
        QString strErr;  // 20261031 ZJH 登记失败时的原因
        // 20261031 ZJH 登记被拒（例如重名）时不能一声不吭
        if (!registry.registerTool(quartz::tools::PreprocessTool::staticTypeName(),
                                   [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tools::PreprocessTool); }, &strErr)) {
            // 20261031 ZJH 打一条警告，点名插件、类型名与原因
            qWarning("%s", qPrintable(QStringLiteral("%1: registerTool(%2) failed: %3")
                                          .arg(QLatin1String(QUARTZ_PLUGIN_NAME),
                                               quartz::tools::PreprocessTool::staticTypeName(), strErr)));
        }
    });
}
