// 20260929 ZJH P5b：每个算子 DLL 必须导出且签名永不变更的两个函数（spec §5.7）
#include "CalcTool.h"
#include "IToolRegistry.h"
#include "ToolPluginAbi.h"
#include <QtGlobal>
namespace {
// 20261031 ZJH 本插件的 ABI 指纹：名字取 CMake 下发的目标名，版本 0.1
const quartz::abi::ToolPluginAbi s_abi = quartz::abi::makeFingerprint(QUARTZ_PLUGIN_NAME, "0.1");
}
// 20261031 ZJH 导出一：交回本插件的 ABI 指纹，宿主据此判断能不能加载
extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }
// 20261031 ZJH 导出二：把计算算子的工厂登记进宿主的注册表
extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    QString strErr;  // 20261031 ZJH 登记失败时的原因
    // 20261031 ZJH 登记被拒（例如重名）时不能一声不吭
    if (!registry.registerTool(quartz::tools::CalcTool::staticTypeName(),
                               [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tools::CalcTool); }, &strErr)) {
        // 20261031 ZJH 打一条警告，点名插件、类型名与原因
        qWarning("%s", qPrintable(QStringLiteral("%1: registerTool(%2) failed: %3").arg(QLatin1String(QUARTZ_PLUGIN_NAME), quartz::tools::CalcTool::staticTypeName(), strErr)));
    }
}
