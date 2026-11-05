// 20261010 ZJH Q1-9 内置工具的注册（ADR 0002）；20261011 ZJH Q2a-T3 原「对位计算」换成计算段五个工步
#include "AsmToolRegistry.h"
#include "AsmToolsAction.h"   // 动作
#include "AsmToolsCalib.h"    // 20261011 ZJH Q2a-T5：标定段三个工步
#include "AsmToolsCompute.h"  // 20261011 ZJH Q2a-T3：计算段五个工步
#include "AsmToolsPick.h"     // 20261013 ZJH Q9c-T3：拾取求解
#include "AsmSlots.h"         // 20261011 ZJH Q2a-T9：拍照阶段的类型名
#include "AsmToolsSlot.h"     // 20261011 ZJH Q2a-T9：卡槽区的拍照阶段节点
#include "AsmToolsSteps.h"    // 拍照、闭环、复检
#include "AsmTrunk.h"         // 类型名

namespace quartz::assembly {

// 20261031 ZJH 把装配的全部内置工步登记进工具注册表，任一登记失败即返回假
bool registerAssemblyTools(vision::ToolRegistry& registry, std::shared_ptr<AsmRuntimeDirectory> pDir, QString* pErr) {
    // 20261010 ZJH 每个工厂各持一份目录（shared_ptr），注册表活多久目录就活多久
    using Make = std::function<std::unique_ptr<abi::ITool>()>;
    // 20261031 ZJH 类型名到工厂的对照表，工厂捕获运行时目录
    const QList<QPair<QLatin1String, Make>> lst = {
        {QLatin1String(kTypeAction), [pDir] { return std::unique_ptr<abi::ITool>(new AsmActionTool(pDir)); }},  // 20261031 ZJH 动作头节点
        {QLatin1String(kTypeCapture), [pDir] { return std::unique_ptr<abi::ITool>(new AsmCaptureTool(pDir)); }},
        {QLatin1String(kTypePixelToWorld), [pDir] { return std::unique_ptr<abi::ITool>(new AsmPixelToWorldTool(pDir)); }},
        {QLatin1String(kTypeCompensate), [pDir] { return std::unique_ptr<abi::ITool>(new AsmCompensateTool(pDir)); }},
        {QLatin1String(kTypeAlignSolve), [pDir] { return std::unique_ptr<abi::ITool>(new AsmAlignSolveTool(pDir)); }},
        {QLatin1String(kTypeJudge), [pDir] { return std::unique_ptr<abi::ITool>(new AsmJudgeTool(pDir)); }},
        {QLatin1String(kTypeMotionOut), [pDir] { return std::unique_ptr<abi::ITool>(new AsmMotionOutTool(pDir)); }},
        {QLatin1String(kTypeLoop), [pDir] { return std::unique_ptr<abi::ITool>(new AsmClosedLoopTool(pDir)); }},
        {QLatin1String(kTypeRecheck), [pDir] { return std::unique_ptr<abi::ITool>(new AsmRecheckTool(pDir)); }},
        {QLatin1String(kTypeCalibWalk), [pDir] { return std::unique_ptr<abi::ITool>(new AsmCalibWalkTool(pDir)); }},     // 20261011 ZJH Q2a-T5
        {QLatin1String(kTypeCalibSolve), [pDir] { return std::unique_ptr<abi::ITool>(new AsmCalibSolveTool(pDir)); }},
        {QLatin1String(kTypeCalibSave), [pDir] { return std::unique_ptr<abi::ITool>(new AsmCalibSaveTool(pDir)); }},
        {QLatin1String(kTypeShotPhase), [] { return std::unique_ptr<abi::ITool>(new AsmShotPhaseTool()); }},   // 20261011 ZJH Q2a-T9（不用运行时）
        {QLatin1String(kTypePick), [pDir] { return std::unique_ptr<abi::ITool>(new AsmPickTool(pDir)); }},     // 20261013 ZJH Q9c-T3
    };
    // 20261031 ZJH 逐个登记，遇到失败立即停
    for (const auto& item : lst) {
        if (!registry.registerTool(item.first, item.second, pErr)) return false;   // 20261010 ZJH 重名等：原因由注册表给
    }
    return true;   // 20261010 ZJH 全部注册上
}

}   // namespace quartz::assembly
