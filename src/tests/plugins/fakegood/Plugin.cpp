// 20260903 ZJH 每个算子 DLL 必须导出且签名永不变更的两个函数（spec §5.7）
#include "FakeTool.h"
#include "IToolRegistry.h"
#include "ToolPluginAbi.h"
#include <QtGlobal>   // 20260903 ZJH qWarning：登记失败时插件自己喊一声，不依赖宿主的 Logger

namespace {
// 20260903 ZJH 在本 DLL 的编译单元里展开 makeFingerprint：拿到的是本 DLL 的 MSVC/Qt/HALCON/Debug
// 20260903 ZJH 名字取 CMake 下发的 QUARTZ_PLUGIN_NAME（终审 M7），与 DLL 目标名永远一致
const quartz::abi::ToolPluginAbi s_abi = quartz::abi::makeFingerprint(QUARTZ_PLUGIN_NAME, "0.1");
}

extern "C" __declspec(dllexport) const quartz::abi::ToolPluginAbi* quartzToolAbi() { return &s_abi; }

extern "C" __declspec(dllexport) void quartzRegisterTools(quartz::abi::IToolRegistry& registry) {
    QString strErr;
    // 20260903 ZJH 返回值不能丢（终审 I1）：重名被拒时若插件吞掉错误，宿主只能从「表没变大」倒推，原因就丢了
    if (!registry.registerTool(quartz::tests::FakeTool::staticTypeName(),
                               [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tests::FakeTool); }, &strErr)) {
        qWarning("%s", qPrintable(QStringLiteral("%1: registerTool(%2) failed: %3")
                                      .arg(QLatin1String(QUARTZ_PLUGIN_NAME),
                                           quartz::tests::FakeTool::staticTypeName(), strErr)));
    }
}
