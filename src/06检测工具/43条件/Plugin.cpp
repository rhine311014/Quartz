// 20260903 ZJH 每个算子 DLL 必须导出且签名永不变更的两个函数（spec §5.7）
#include "ConditionTool.h"
#include "IToolRegistry.h"
#include "ToolPluginAbi.h"
#include <QtGlobal>
namespace {
// 20261031 ZJH 本插件的指纹：abi 版本、编译器、Qt、HALCON 版本与调试发布档，宿主加载时逐项比对，插件名只作标识不参与比对
const quartz::abi::ToolPluginAbi s_abi = quartz::abi::makeFingerprint(QUARTZ_PLUGIN_NAME, "0.1");
}
// 20261031 ZJH 导出函数一：宿主先取这份指纹核对，对不上就跳过本插件、不登记它的算子
extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }
// 20261031 ZJH 导出函数二：指纹核对通过后由宿主调用，把本算子的工厂登记进注册表
extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    quartz::abi::guardRegistration(QUARTZ_PLUGIN_NAME, [&] {   // 20260929 ZJH 规范审查 P0-8：异常不许穿出 extern "C" 入口
        QString strErr;  // 20261031 ZJH 登记失败时注册表写回的原因
        // 20261031 ZJH 按类型名「Condition」登记工厂，工厂每次新建一个条件算子实例
        if (!registry.registerTool(quartz::tools::ConditionTool::staticTypeName(),
                                   [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tools::ConditionTool); }, &strErr)) {
            // 20261031 ZJH 登记被拒（如重名）时报出插件名、类型名与原因
            qWarning("%s", qPrintable(QStringLiteral("%1: registerTool(%2) failed: %3").arg(QLatin1String(QUARTZ_PLUGIN_NAME), quartz::tools::ConditionTool::staticTypeName(), strErr)));
        }
    });
}
