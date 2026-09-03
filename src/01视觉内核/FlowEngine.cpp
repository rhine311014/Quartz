#include "FlowEngine.h"
#include "Clock.h"
#include "Logger.h"
#include "ResultTable.h"
#include <exception>

namespace quartz::vision {

bool FlowEngine::instantiate(const Flow& flow, ToolRegistry& registry, FlowInstance& out, QString* pErr) {
    if (!Flow::validate(flow, &registry, pErr)) return false;
    FlowInstance inst;
    inst.flow = flow;
    inst.order = Flow::topoOrder(flow, pErr);
    if (inst.order.size() != flow.nodes.size()) return false;
    for (const QString& strName : inst.order) {
        FlowNode* pNode = inst.flow.node(strName);
        std::unique_ptr<abi::ITool> pTool = registry.create(pNode->strType);
        if (!pTool) { if (pErr) *pErr = QStringLiteral("节点 %1：无法创建类型 %2").arg(strName, pNode->strType); return false; }
        // 20260903 ZJH 参数在宿主侧校验修正（§2 原则 4）；修正后的值写回快照，算子拿到的就是它
        abi::ParamSet params = pNode->params;
        QString strParamErr;
        if (!abi::ParamSet::validate(pTool->paramSpecs(), params, &strParamErr)) {
            if (pErr) *pErr = QStringLiteral("节点 %1 参数无效：%2").arg(strName, strParamErr);
            return false;
        }
        if (!pTool->applyParams(params, &strParamErr)) {
            if (pErr) *pErr = QStringLiteral("节点 %1 applyParams 失败：%2").arg(strName, strParamErr);
            return false;
        }
        pNode->params = params;
        inst.preds[strName] = flow.predecessors(strName);
        inst.tools[strName] = std::move(pTool);
    }
    out = std::move(inst);
    return true;
}

RunReport FlowEngine::run(FlowInstance& inst, abi::RunContext& rc) {
    RunReport rep;
    const qint64 nStart = foundation::nowUs();
    bool bAllOk = true;
    for (int i = 0; i < inst.order.size(); ++i) {
        const QString& strName = inst.order[i];
        NodeReport nr;
        nr.strName = strName;
        if (rc.pStop && rc.pStop->load()) {
            nr.status = abi::ToolStatus::Aborted;
            nr.strErr = QStringLiteral("stop requested");
            rep.nodes.push_back(nr);
            rep.bAborted = true;
            break;
        }
        if (rc.nDeadlineUs > 0 && foundation::nowUs() > rc.nDeadlineUs) {
            nr.status = abi::ToolStatus::Timeout;   // 20260903 ZJH 截止已过：不跑但记下来，后面每个节点都记，判定算子看得见缺了什么
            nr.strErr = QStringLiteral("deadline passed");
            rep.nodes.push_back(nr);
            bAllOk = false;
            continue;
        }
        abi::ToolContext ctx(rc);
        ctx.strNode = strName;
        ctx.nNodeIndex = i;
        const QStringList& lstPreds = inst.preds[strName];
        if (!lstPreds.isEmpty()) {
            // 20260903 ZJH 基准坐标系取第一个前驱的 <前驱>.base；没有就是单位阵，算子里不许出现「有没有基准」的分支
            const QString strKey = abi::ResultTable::keyOf(lstPreds.first(), QStringLiteral("base"));
            if (rc.pTable && rc.pTable->hasFrameMat(strKey)) ctx.hoBase = rc.pTable->frameMat(strKey);
        }
        abi::ITool* pTool = inst.tools[strName].get();
        const qint64 nNodeStart = foundation::nowUs();
        try {
            nr.status = pTool->run(ctx);
        } catch (const std::exception& e) {   // 20260903 ZJH 算子契约是绝不抛；真抛了也不许穿透工位线程（§2 原则 7）
            nr.status = abi::ToolStatus::Failed;
            ctx.strError = QStringLiteral("exception: %1").arg(QString::fromUtf8(e.what()));
        } catch (...) {
            nr.status = abi::ToolStatus::Failed;
            ctx.strError = QStringLiteral("non-std exception");
        }
        nr.nUs = foundation::nowUs() - nNodeStart;
        nr.strErr = ctx.strError;
        rep.nodes.push_back(nr);
        if (nr.status == abi::ToolStatus::Aborted) { rep.bAborted = true; break; }
        if (nr.status != abi::ToolStatus::Ok) {
            bAllOk = false;
            QZ_LOGW("FlowEngine", QStringLiteral("%1/%2 node %3 %4: %5").arg(rc.strStation).arg(rc.nRunSeq).arg(strName, QLatin1String(abi::toolStatusName(nr.status)), nr.strErr));
        }
    }
    rep.nTotalUs = foundation::nowUs() - nStart;
    rep.bOk = bAllOk && !rep.bAborted;
    return rep;
}

bool FlowEngine::applyParams(FlowInstance& inst, const QString& strNode, const abi::ParamSet& params, QString* pErr, QStringList* pCorrections) {
    const auto it = inst.tools.find(strNode);
    if (it == inst.tools.end()) { if (pErr) *pErr = QStringLiteral("节点不存在：%1").arg(strNode); return false; }
    abi::ParamSet checked = params;
    if (!abi::ParamSet::validate(it->second->paramSpecs(), checked, pErr, pCorrections)) return false;
    if (!it->second->applyParams(checked, pErr)) return false;
    if (FlowNode* pNode = inst.flow.node(strNode)) pNode->params = checked;   // 快照跟着走，save 出去的是生效值
    return true;
}

}
