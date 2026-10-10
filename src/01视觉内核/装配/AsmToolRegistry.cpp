// 20261010 ZJH Q1-9 五个内置工具的注册（ADR 0002）
#include "AsmToolRegistry.h"
#include "AsmToolsAction.h"   // 动作
#include "AsmToolsSteps.h"    // 四个工步
#include "AsmTrunk.h"         // 类型名

namespace quartz::assembly {

bool registerAssemblyTools(vision::ToolRegistry& registry, std::shared_ptr<AsmRuntimeDirectory> pDir, QString* pErr) {
    // 20261010 ZJH 每个工厂各持一份目录（shared_ptr），注册表活多久目录就活多久
    using Make = std::function<std::unique_ptr<abi::ITool>()>;
    const QList<QPair<QLatin1String, Make>> lst = {
        {QLatin1String(kTypeAction), [pDir] { return std::unique_ptr<abi::ITool>(new AsmActionTool(pDir)); }},
        {QLatin1String(kTypeCapture), [pDir] { return std::unique_ptr<abi::ITool>(new AsmCaptureTool(pDir)); }},
        {QLatin1String(kTypeSolve), [pDir] { return std::unique_ptr<abi::ITool>(new AsmSolveTool(pDir)); }},
        {QLatin1String(kTypeLoop), [pDir] { return std::unique_ptr<abi::ITool>(new AsmClosedLoopTool(pDir)); }},
        {QLatin1String(kTypeRecheck), [pDir] { return std::unique_ptr<abi::ITool>(new AsmRecheckTool(pDir)); }},
    };
    for (const auto& item : lst) {
        if (!registry.registerTool(item.first, item.second, pErr)) return false;   // 20261010 ZJH 重名等：原因由注册表给
    }
    return true;   // 20261010 ZJH 全部注册上
}

}   // namespace quartz::assembly
