#include "FlowEngine.h"
#include "CheckItem.h"   // 20260909 ZJH T2 P1 Task 2：kFieldBase 常量（结果表 "base" 字段名，别处不再各自硬编字符串）
#include "Clock.h"
#include "Logger.h"
#include "ResultTable.h"
#include <QHash>   // 20260909 ZJH T2 P1 Task 2：mapEffBase 用；虽然 ResultTable.h 间接带得进来，显式声明不依赖它
#include <exception>

namespace quartz::vision {

bool FlowEngine::instantiate(const Flow& flow, const ToolRegistry& registry, FlowInstance& out, QString* pErr) {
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

RunReport FlowEngine::run(FlowInstance& inst, abi::RunContext& rc, const QString& strStopAfter) {
    RunReport rep;
    const qint64 nStart = foundation::nowUs();
    bool bAllOk = true;
    // 20260909 ZJH T2 P1 Task 2：节点看到的基准 = 首前驱链上最近一个发过 base 的节点的 base，不再只查直接
    // 前驱这一跳（现场典型链「形状匹配→卡尺→浓淡」，卡尺不发 base，浓淡以前查一跳只能拿到单位矩阵）。
    // mapEffBase 是引擎内部按拓扑序累积的「有效基准」缓存，只用来传递，不写回结果表——谁的 base 谁自己发，
    // 透传节点的 <name>.base 键依旧不存在（下面 TestFlowEngine 的 hasFrameMat 断言钉住这一点）
    QHash<QString, HalconCpp::HHomMat2D> mapEffBase;
    for (int i = 0; i < inst.order.size(); ++i) {
        const QString& strName = inst.order[i];
        NodeReport nr;
        nr.strName = strName;
        // 20260909 ZJH T2 P1 Task 2：首前驱名字提到这里算一次，「停止」「截止」「正常运行」三条分支共用。
        // 这里在 try 外面没有 catch 兜底，改用 find 不用 at()——找不到就当没有前驱（静默），不在没人接得住
        // 异常的地方抛出（下面 try 块里 tools.at() 那条 M5 注释讲的是同一个道理，那处没动，这处是新挪出来的）
        const auto itPreds = inst.preds.find(strName);
        const QString strFirstPred = (itPreds != inst.preds.end() && !itPreds->second.isEmpty()) ? itPreds->second.first() : QString();
        // 20260910 ZJH T2 P1 Task2 修复轮1（评审 Minor2）：截止分支（节点被跳过）与正常运行后都要「没发
        // 就继承首前驱的有效基准」，原来是逐字重复的一行，抽成局部 lambda 避免重复；按引用捕获——
        // strName/strFirstPred 每次循环都是新的一份，mapEffBase 要跨迭代累积，都不能按值捕获
        const auto inheritFromFirstPred = [&mapEffBase, &strFirstPred, &strName] {
            if (!strFirstPred.isEmpty() && mapEffBase.contains(strFirstPred)) mapEffBase.insert(strName, mapEffBase.value(strFirstPred));
        };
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
            // 20260909 ZJH T2 P1 Task 2：这个节点没跑、自己发不了 base，但链不能断在它这里——把首前驱的有效
            // 基准接力传下去，后面的节点（哪怕也被跳过）才能继续往下传，保持链不断
            inheritFromFirstPred();
            // 20260909 ZJH U1-d 终审修复波（I1）：strStopAfter 命中判断必须在这里也做一遍，不能只留在循环体
            // 末尾——那里靠 continue 到不了。原来的写法是预算耗尽时一路 continue 到 order 跑完，「运行到此」
            // 会把截断点之后的每个节点都多记一条 Timeout（本该只记到截断点这一个）。命中就 break：这个节点
            // 已经记过 Timeout 了，语义与「正常跑完 strStopAfter 后收尾」一致——到点即停，只是这次记录的
            // 状态是 Timeout 而不是 Ok；不命中（含 strStopAfter 为空）则照旧 continue，行为不变
            if (!strStopAfter.isEmpty() && strName == strStopAfter) break;
            continue;
        }
        abi::ToolContext ctx(rc);
        ctx.strNode = strName;
        ctx.nNodeIndex = i;
        qint64 nNodeStart = foundation::nowUs();
        try {
            // 20260909 ZJH T2 P1 Task 2：基准坐标系改查 mapEffBase（首前驱的「有效基准」——可能是它自己发的，
            // 也可能是它接力继承来的），不再只看直接前驱这一跳发没发 base；删掉了原来的 keyOf + hasFrameMat
            // 两行「只看一跳」的取法
            ctx.hoBase.HomMat2dIdentity();
            if (!strFirstPred.isEmpty() && mapEffBase.contains(strFirstPred)) ctx.hoBase = mapEffBase.value(strFirstPred);
            // 20260903 ZJH 终审 M5：tools 查表用 at() 而不是 operator[]。非 const 的 operator[] 在键不存在时会
            // **默认插入**：插进一个空 unique_ptr，紧接着 pTool->run(ctx) 就是空指针解引用——发生在工位线程，
            // WorkerHost 的 try 只接异常接不住访问违例，结果是带 dump 的进程崩溃，栈顶在引擎里，看不出根因是
            // 「有人改了 inst.flow 却没重新 instantiate」。at() 抛 std::out_of_range，被下面自己的 catch 转成 Failed
            // 并把节点名与异常文本记进报告，定位立刻清楚（20260909 ZJH：preds 那一处查表挪到 try 外面给三条
            // 分支共用、改用 find 了，这里 tools 的 at() 不变，道理仍然成立）
            abi::ITool* pTool = inst.tools.at(strName).get();
            nNodeStart = foundation::nowUs();   // 20260903 ZJH 查表与取基准坐标系不算进节点耗时：nUs 的口径仍是「算子自己跑了多久」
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
        // 20260909 ZJH T2 P1 Task 2：跑完（无论状态，Failed/Aborted 也一样——S0-b3 约定 base 与 ok 无关）都要
        // 刷新「有效基准」：自己发了 base（结果表里有 <name>.base）就用自己的覆盖继承值；没发就把首前驱的
        // 有效基准接力传下去，下一个节点查 mapEffBase 时才不断链
        const QString strKey = abi::ResultTable::keyOf(strName, QLatin1String(abi::kFieldBase));
        if (rc.pTable && rc.pTable->hasFrameMat(strKey)) mapEffBase.insert(strName, rc.pTable->frameMat(strKey));   // 自己发的优先
        else inheritFromFirstPred();   // 否则继承
        if (nr.status == abi::ToolStatus::Aborted) { rep.bAborted = true; break; }
        if (nr.status != abi::ToolStatus::Ok) {
            bAllOk = false;
            // 20260903 ZJH 节流（S0-b3 遗留 6）：判定类非 Ok 是正常业务结果，NG 批次不能每帧刷一条 Warn 把真告警淹掉。
            // 同节点同状态 5 s 内只记一条，状态变化立即记，期间略过的条数带在文案里
            int nSuppressed = 0;
            if (inst.throttle.shouldLog(strName, static_cast<int>(nr.status), foundation::nowUs(), &nSuppressed)) {
                QZ_LOGW("FlowEngine", QStringLiteral("%1/%2 node %3 %4: %5（期间略过 %6 条）").arg(rc.strStation).arg(rc.nRunSeq).arg(strName, QLatin1String(abi::toolStatusName(nr.status)), nr.strErr).arg(nSuppressed));
            }
        } else {
            int nSuppressed = 0;
            if (inst.throttle.noteOk(strName, &nSuppressed)) QZ_LOGI("FlowEngine", QStringLiteral("%1/%2 node %3 恢复 Ok（期间略过 %4 条）").arg(rc.strStation).arg(rc.nRunSeq).arg(strName).arg(nSuppressed));
        }
        // 20260908 ZJH U1-d「运行到此」：跑完 strStopAfter 这个节点就正常收尾——不是中止（bAborted 不置位），
        // 只是后面的节点不跑也不进报告；名字不在 order 里时本条件永远不成立，等价于跑完整条
        if (!strStopAfter.isEmpty() && strName == strStopAfter) break;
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
