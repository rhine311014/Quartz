#include "FlowEngine.h"
#include "CheckItem.h"   // 20260909 ZJH T2 P1 Task 2：kFieldBase 常量（结果表 "base" 字段名，别处不再各自硬编字符串）
#include "Clock.h"
#include "Logger.h"
#include "ITool.h"       // 20260918 ZJH forwardImageOfSkipped 要问算子的 outputFields()
#include "NodeRefs.h"    // 20260927 ZJH ④：referencedNodes（汇合检查的引用表）
#include "ResultTable.h"
#include <QHash>   // 20260909 ZJH T2 P1 Task 2：mapEffBase 用；虽然 ResultTable.h 间接带得进来，显式声明不依赖它
#include <QSet>    // 20260927 ZJH ④：不适用集合 / 关着的门
#include <exception>

namespace quartz::vision {

namespace {

// 20260927 ZJH ④：引擎要认得的算子类型名（01视觉内核不依赖算子插件，与 StationRunner / NodeRefs 同样写字面量）
constexpr const char* kJudgeType = "Judge";           // 判定：停用即写 ok=false（J1）；「至少一个判定参与」（J3）按它数
constexpr const char* kConditionType = "Condition";   // 条件：跑完读 branch 定它后面那一支走不走

// 20260927 ZJH ④ 汇合检查的豁免：读了不适用节点的数据也照跑的类型——判定（不适用的当不参与）、条件（条件源被跳过时
// 引擎在跑它之前就替它关门）、PLC 写 / 发送结果（不适用的字段发中性值：写 0 / 留空）。其余节点读分支里的数据一律报配置错
bool readsBranchSafely(const QString& strType) {
    return strType == QLatin1String(kJudgeType) || strType == QLatin1String(kConditionType)
        || strType == QLatin1String("PlcWrite") || strType == QLatin1String("SendResult");
}

// 20260928 ZJH ④-p：输出节点——把本件结论送出去的（PLC 写 / 发送结果）。汇合在所有分支之后时，各支全关也照跑（见 outputDominators）
bool isOutputType(const QString& strType) {
    return strType == QLatin1String("PlcWrite") || strType == QLatin1String("SendResult");
}

// 20260927 ZJH ④ 条件节点的这种写法看不看条件源（比较类才看；「总是执行」不看、也不进落空分组）
bool gateUsesSource(const QString& strOp) {
    return strOp == QLatin1String("isTrue") || strOp == QLatin1String("isFalse")
        || strOp == QLatin1String("equals") || strOp == QLatin1String("notEquals");
}

// 20260927 ZJH ④ 本件到此为止有没有别的 NG：有节点状态非 Ok（跳过不算，bAllOk 已排除），或结果表里已有 ok=false。
// J3 与落空只在「此前没有别的 NG」时才补一条（产品评审：没找到时一个根因出三行红，操作员找不到真因）
bool anyNgSoFar(bool bAllOk, const abi::ResultTable& table) {
    if (!bAllOk) return true;   // 已有节点失败 / 超时
    const QString strSuffix = QLatin1Char('.') + QLatin1String(abi::kFieldOk);
    for (const QString& strKey : table.scalarKeys()) {
        if (!strKey.endsWith(strSuffix)) continue;
        const QVariantList lst = table.scalar(strKey);
        if (!lst.isEmpty() && !lst.first().toBool()) return true;   // 已有检查判不合格
    }
    return false;
}

// 20260927 ZJH ④ 已进报告的节点补一句原因（J3 / 落空是在后面的节点处理完才定的，要回头改那一条）
void setReportErr(RunReport& rep, const QString& strNode, const QString& strErr) {
    for (qsizetype i = rep.nodes.size() - 1; i >= 0; --i) {
        if (rep.nodes[i].strName == strNode) { rep.nodes[i].strErr = strErr; return; }
    }
}

// 20260918 ZJH 停用节点的图转发（用户 09-18 节点勾选）。规则：这个节点的算子规格里有名为 "image" 的输出字段
// （预处理 / 几何校正 / 表面纹理这一类"图进图出"的节点），就把它**首前驱那条链上最近一张可用的图**原样写进
// 自己的 <节点>.image。为什么按规格判而不是无脑转发：找圆、卡尺这些节点根本不输出图，凭空给它们造一个
// image 键会让下游的 imageFrom 指到一个本不存在的键上，把"配置写错了"这件事从报错变成静默跑通。
// 为什么找"最近一张"而不是只看首前驱：连着勾掉两个预处理节点时，第二个的首前驱也是停用的，它自己转发出来的
// 图已经在表里（本函数按拓扑序执行，前面那个先跑过），所以只查一跳就够——上一跳要么是真图，要么是它转发的图。
// 找不到（前驱没出图、或本节点没有前驱）就什么都不做：下游会照常报"没有输入图：X.image"，那是实话
void forwardImageOfSkipped(FlowInstance& inst, abi::RunContext& rc, const QString& strName, const QString& strFirstPred) {
    if (!rc.pTable || strFirstPred.isEmpty()) return;
    const auto itTool = inst.tools.find(strName);
    if (itTool == inst.tools.end() || !itTool->second) return;
    bool bOutputsImage = false;
    for (const abi::FieldDesc& fd : itTool->second->outputFields()) {
        if (fd.strName == QLatin1String("image")) { bOutputsImage = true; break; }
    }
    if (!bOutputsImage) return;
    // 20260918 ZJH 「单个节点运行」下这张表是**上一轮留下来的**：本节点自己的 image 可能已经在表里（上一轮它跑过），
    // 那一张比"从前驱转发一张"更贴近事实（下游要的就是上一次这个节点的输出），所以已有就不覆盖
    const QString strMyKey = abi::ResultTable::keyOf(strName, QStringLiteral("image"));
    if (rc.pTable->hasImage(strMyKey)) return;
    const QString strSrcKey = abi::ResultTable::keyOf(strFirstPred, QStringLiteral("image"));
    if (!rc.pTable->hasImage(strSrcKey)) return;
    rc.pTable->setImage(strName, QStringLiteral("image"), rc.pTable->image(strSrcKey));
}

}   // namespace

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
        // 20260927 ZJH ④：引用表（汇合检查用），按校验补齐后的参数算——没写的键已经是规格缺省
        inst.refs.insert(strName, referencedNodes(pNode->strType, pNode->params, pTool->paramSpecs()));
        inst.tools[strName] = std::move(pTool);
    }
    // 20260928 ZJH ④-p：支配点按拓扑序一遍算完（有向无环图上一遍即收敛）：Dom(n) = {n} ∪ ⋂ Dom(前驱)，没有前驱的是 {n}。
    // 只给输出节点存（引擎只在它们身上用）
    QHash<QString, QSet<QString>> mapDom;
    for (const QString& strName : inst.order) {
        QSet<QString> setDom;
        bool bFirst = true;
        for (const QString& strPred : inst.preds[strName]) {
            const auto itPred = mapDom.constFind(strPred);
            if (itPred == mapDom.cend()) continue;
            if (bFirst) { setDom = itPred.value(); bFirst = false; }
            else setDom.intersect(itPred.value());
        }
        setDom.insert(strName);
        mapDom.insert(strName, setDom);
        const auto itTool = inst.tools.find(strName);
        if (itTool == inst.tools.end() || !itTool->second || !isOutputType(itTool->second->typeName())) continue;
        QStringList lstStrict;   // 严格支配点，按拓扑序（报原因时取第一个命中的，稳定）
        for (const QString& strD : inst.order) {
            if (strD != strName && setDom.contains(strD)) lstStrict << strD;
        }
        inst.outputDominators.insert(strName, lstStrict);
    }
    out = std::move(inst);
    return true;
}

RunReport FlowEngine::run(FlowInstance& inst, abi::RunContext& rc, const QString& strStopAfter, const QString& strOnly,
                          const std::function<void(const QString&)>& fnNodeStart) {
    RunReport rep;
    const qint64 nStart = foundation::nowUs();
    bool bAllOk = true;
    // 20260909 ZJH T2 P1 Task 2：节点看到的基准 = 首前驱链上最近一个发过 base 的节点的 base，不再只查直接
    // 前驱这一跳（现场典型链「形状匹配→卡尺→浓淡」，卡尺不发 base，浓淡以前查一跳只能拿到单位矩阵）。
    // mapEffBase 是引擎内部按拓扑序累积的「有效基准」缓存，只用来传递，不写回结果表——谁的 base 谁自己发，
    // 透传节点的 <name>.base 键依旧不存在（下面 TestFlowEngine 的 hasFrameMat 断言钉住这一点）
    QHash<QString, HalconCpp::HHomMat2D> mapEffBase;
    // ---- 20260927 ZJH ④ 条件跳过：本轮状态（设计 docs/superpowers/specs/2026-09-27-quartz-conditional-skip-design.md 修订 v2）----
    // 单跑模式（strOnly 命中）**不算分支**：只从上一轮表里的 branch 标记播种不适用集合，规则与整条跑同一套（R4）
    const bool bOnlyMode = !strOnly.isEmpty() && inst.tools.count(strOnly) > 0;
    QSet<QString> setDead;                       // 本件不适用的节点（条件没放行的那一支）
    QHash<QString, QString> mapDeadCause;        // 不适用的节点 → 给界面的原因（追到的第一个关着的门）
    QSet<QString> setClosedGate;                 // 关着的门：跑了没放行 / 跑出错 / 被停用（R3：停用的门 = 关门）
    QHash<QString, QString> mapGateCause;        // 关着的门 → 它下游节点的原因
    QHash<QString, abi::ToolStatus> mapStatus;   // 已处理节点本轮的状态（跑条件之前查它的条件源，R6）
    if (bOnlyMode && rc.pTable) {
        for (const QString& strNodeName : inst.order) {
            if (!abi::isBranchSkipped(*rc.pTable, strNodeName)) continue;
            setDead.insert(strNodeName);
            mapDeadCause.insert(strNodeName, QStringLiteral("不适用：上一轮整条跑时这一支没走——这张图走的是别的支，换一张走这一支的图再调"));
        }
    }
    // 20260927 ZJH ④ J3 与落空要知道「最后一个」：最后一个判定处理完才能说「本件一个判定都没参与」；同源条件（一组）的
    // 最后一个处理完才能说「都没放行」。组 = 条件源（去空白）相同、启用的比较类条件（20260928 ZJH ④-o：停用的不进组，只关门）
    struct GateGroup {
        QString strLastMember;       // 拓扑序最后一个组员（到它才判落空）
        bool    bAllAllowNone = true;// 组员都勾了「落空也算合格」
        int     nEvaluated = 0;      // 求过值的组员（真跑了的；没轮到的不适用组员不算）
        int     nOpen = 0;           // 放行的
        int     nError = 0;          // 跑出错的（出错本身已让本件 NG，不再补落空）
        // 20260927 ZJH 条件源没跑成 / 被跳过时组员一个都没求值（R6 替它们关门，nEvaluated 为 0）；条件源自己判了不合格
        //（形状匹配没找到）时「此前已有 NG」——两种都不补落空，不必另记一个标志
        QString strLastEvaluated;    // 最后一个求过值的组员（落空的 ok=false 写在它身上）
        QString strValueText;        // 读到的值（落空的文案用）
    };
    QHash<QString, GateGroup> mapGroups;   // 条件源 → 组
    QHash<QString, QString> mapGroupOf;    // 条件节点 → 它所在组的条件源
    int nLastJudge = -1;                   // 拓扑序里最后一个判定的下标
    for (int j = 0; j < inst.order.size(); ++j) {
        const QString& strNodeName = inst.order[j];
        const auto itT = inst.tools.find(strNodeName);
        if (itT == inst.tools.end() || !itT->second) continue;
        const QString strT = itT->second->typeName();
        if (strT == QLatin1String(kJudgeType)) nLastJudge = j;
        if (strT != QLatin1String(kConditionType)) continue;
        const FlowNode* pGateNode = inst.flow.node(strNodeName);
        if (!pGateNode || !gateUsesSource(pGateNode->params.value(QStringLiteral("op")).toString())) continue;   // 「总是执行」不进分组
        // 20260928 ZJH ④ 终审复查 R1（Ruling ④-o）：停用的条件**不进分组**——它只关自己那一支，不算「求过值」。
        // 原先按「关门」计进组：它若在没走的外层支里、或条件源被停用，照样被算成求过值，每件补一条假落空；
        // 停用的孤门则每件 NG，与画布「那一支不跑」的提示相反。同组有真跑且按值关门的组员时照样落空（写在真跑的那个上）
        if (!pGateNode->bEnabled) continue;
        const QString strSourceKey = pGateNode->params.value(QStringLiteral("source")).toString().trimmed();
        if (strSourceKey.isEmpty()) continue;   // 没填条件源：跑起来报配置错，不进分组
        GateGroup& g = mapGroups[strSourceKey];
        g.strLastMember = strNodeName;          // 按拓扑序覆盖，留下的就是最后一个
        if (!pGateNode->params.value(QStringLiteral("allowNone")).toBool()) g.bAllAllowNone = false;
        mapGroupOf.insert(strNodeName, strSourceKey);
    }
    int nJudgeCounted = 0;      // 本件计入的判定（单跑时跳过的不算）
    int nJudgeLive = 0;         // 其中真跑了的
    QString strLastDeadJudge;   // 最后一个不适用的判定（J3 的 ok=false 写在它身上）
    // 20260927 ZJH ④ 每个节点处理完（无论跑、停用、不适用、截止）都调一次：到了组的最后一个就判落空（R7），
    // 到了最后一个判定就判 J3。单跑不判（那一轮只跑一个节点）；只在「此前没有别的 NG」时补
    const auto afterNode = [&](int nIndex, const QString& strNodeName) {
        if (bOnlyMode || !rc.pTable) return;
        const auto itGroupKey = mapGroupOf.constFind(strNodeName);
        if (itGroupKey != mapGroupOf.cend()) {
            const GateGroup& g = mapGroups[itGroupKey.value()];
            if (g.strLastMember == strNodeName && g.nEvaluated >= 1 && g.nOpen == 0 && g.nError == 0
                && !g.bAllAllowNone && !g.strLastEvaluated.isEmpty() && !anyNgSoFar(bAllOk, *rc.pTable)) {
                rc.pTable->setScalar(g.strLastEvaluated, QLatin1String(abi::kFieldOk), {false});
                setReportErr(rep, g.strLastEvaluated,
                             QStringLiteral("落空：「%1」读到「%2」，没有对应的分支——这一件一项都没检，判不合格")
                                 .arg(itGroupKey.value(), g.strValueText.isEmpty() ? QStringLiteral("（空）") : g.strValueText));
            }
        }
        if (nIndex == nLastJudge && nJudgeCounted >= 1 && nJudgeLive == 0 && !strLastDeadJudge.isEmpty() && !anyNgSoFar(bAllOk, *rc.pTable)) {
            rc.pTable->setScalar(strLastDeadJudge, QLatin1String(abi::kFieldOk), {false});
            setReportErr(rep, strLastDeadJudge, QStringLiteral("不适用——本件一个判定都没参与，判不合格"));
        }
    };
    for (int i = 0; i < inst.order.size(); ++i) {
        const QString& strName = inst.order[i];
        NodeReport nr;
        nr.strName = strName;
        // 20260909 ZJH T2 P1 Task 2：首前驱名字提到这里算一次，「停止」「截止」「正常运行」三条分支共用。
        // 这里在 try 外面没有 catch 兜底，改用 find 不用 at()——找不到就当没有前驱（静默），不在没人接得住
        // 异常的地方抛出（下面 try 块里 tools.at() 那条 M5 注释讲的是同一个道理，那处没动，这处是新挪出来的）
        const auto itPreds = inst.preds.find(strName);
        const QStringList lstPreds = itPreds != inst.preds.end() ? itPreds->second : QStringList();   // 20260927 ZJH ④：不适用判定要看全部前驱
        const QString strFirstPred = lstPreds.isEmpty() ? QString() : lstPreds.first();
        // 20260927 ZJH ④ R5（引擎评审）：图的转发、基准的继承、跑时取基准，三处一律取**第一个没被判不适用的前驱**——
        // if / else 汇合时首前驱可能在没走的那支里，按首前驱会经死链拿到门之前的基准，在错的坐标系里量。
        // 前驱全都不适用时退回首前驱（只有这个节点自己也不适用时才会发生）；不适用集合为空时与原来逐字相同（停用的节点不在集合里）
        // 20260928 ZJH ④ 终审复查 R1：**关着的门也跳过**。门本身跑了（不在不适用集合里），关的是它后面那一支；
        // 门直连汇合、连线顺序又是 [关着的门, 走了的支] 时，原先取到关着的门，基准是它从门前继承来的，卡尺在模板原位静默地量
        QString strFirstLive = strFirstPred;
        for (const QString& strPred : lstPreds) {
            if (!setDead.contains(strPred) && !setClosedGate.contains(strPred)) { strFirstLive = strPred; break; }
        }
        // 20260910 ZJH T2 P1 Task2 修复轮1（评审 Minor2）：截止分支（节点被跳过）与正常运行后都要「没发
        // 就继承首前驱的有效基准」，原来是逐字重复的一行，抽成局部 lambda 避免重复；按引用捕获——
        // strName/strFirstPred 每次循环都是新的一份，mapEffBase 要跨迭代累积，都不能按值捕获
        // 20260927 ZJH ④：继承源改成 strFirstLive（R5），名字随之改
        const auto inheritFromFirstLive = [&mapEffBase, &strFirstLive, &strName] {
            if (!strFirstLive.isEmpty() && mapEffBase.contains(strFirstLive)) mapEffBase.insert(strName, mapEffBase.value(strFirstLive));
        };
        // 20260927 ZJH ④：这个节点的算子类型（判定 / 条件要特殊对待）
        const auto itTool = inst.tools.find(strName);
        const QString strType = (itTool != inst.tools.end() && itTool->second) ? itTool->second->typeName() : QString();
        const bool bJudge = strType == QLatin1String(kJudgeType);
        const bool bGate = strType == QLatin1String(kConditionType);
        // 20260927 ZJH ④ 不适用？整条跑：有前驱、且每个前驱要么不适用、要么是关着的门（OR 汇合：任一前驱走了就跑）。
        // 单跑：只看播种的标记（上一轮整条跑的结论）。「运行到此」的目标不强制执行（R4）——强制会让它读没走的上游
        bool bDead = false;
        QString strDeadCause;
        if (bOnlyMode) {
            bDead = setDead.contains(strName);
            strDeadCause = mapDeadCause.value(strName);
        } else if (!lstPreds.isEmpty()) {
            bDead = true;
            for (const QString& strPred : lstPreds) {
                if (setDead.contains(strPred) || setClosedGate.contains(strPred)) continue;
                bDead = false;   // 有一个前驱走了：跑
                break;
            }
            if (bDead) strDeadCause = setClosedGate.contains(strFirstPred) ? mapGateCause.value(strFirstPred) : mapDeadCause.value(strFirstPred);
            // 20260928 ZJH ④ 终审复查 R1（Ruling ④-p）：输出节点前驱全不适用时，再看有没有**支配它**的节点不适用 / 是关着的门。
            // 没有 = 它汇合在所有分支之后（落空、J3、条件源失败时各支全关）：照跑，本件的 NG 才送得出去、PLC 握手不丢；
            // 有 = 分支里的输出，这一件本就不该写，照旧不适用
            if (bDead && isOutputType(strType)) {
                bDead = false;
                for (const QString& strDom : inst.outputDominators.value(strName)) {
                    if (!setDead.contains(strDom) && !setClosedGate.contains(strDom)) continue;
                    bDead = true;
                    strDeadCause = setClosedGate.contains(strDom) ? mapGateCause.value(strDom) : mapDeadCause.value(strDom);
                    break;
                }
            }
        }
        // 20260918 ZJH 用户 09-18 节点勾选：停用的节点整个跳过。排在停止/截止两道闸**之前**——
        // 用户勾掉它就是"这一格不参与"，连"要不要因为超预算而记一条 Timeout"都不该轮到它。
        // 三件事必须做全：① 记一条 Skipped（下游判定要看得见"这个节点这一轮没有结论"，静默消失会让
        // 判定算子的 lstMissing 报一句没头没脑的缺字段）；② bAllOk **不置假**（这是用户的处置，不是故障）；
        // ③ 出图节点要把输入图原样转发成自己的输出图——现场把「预处理」勾掉时，下游的 imageFrom 仍写着
        // 「预处理.image」，不转发的话下游全部报"没有输入图"，等于勾掉一个节点就废掉半条流程
        // 20260918 ZJH 用户 09-18「单个节点运行」：strOnly 命中时，**别的节点**全部按跳过处理。与"停用"走同一条
        // 出口（同样记 Skipped、同样转发图、同样继承基准），差别只在错误文案——用户要能一眼看出"这一轮我只跑了
        // 那一个"，而不是以为这些节点被自己勾掉了。图转发在这里同样重要：只跑「找圆」时，它的 imageFrom 指着
        // 「预处理.image」，而预处理这一轮没跑——上一轮的表里有那张图，转发那一步会原样留着它（hasImage 为真时
        // 不覆盖），所以找圆读到的是上一次预处理的输出，正是"上游用缓存"该有的样子
        const bool bOnlyOther = !strOnly.isEmpty() && strName != strOnly && inst.tools.count(strOnly) > 0;
        const vision::FlowNode* pDefNode = inst.flow.node(strName);
        if (bOnlyOther || (pDefNode && !pDefNode->bEnabled)) {
            nr.status = abi::ToolStatus::Skipped;
            nr.skipReason = bOnlyOther ? SkipReason::OnlyOther : SkipReason::Disabled;   // 20260927 ZJH ④：界面按它措辞，不再猜错误串
            nr.strErr = bOnlyOther ? QStringLiteral("本轮只跑「%1」，未运行").arg(strOnly)
                                   : QStringLiteral("已停用（未运行）");
            // 20260927 ZJH ④ J1（用户 09-27 裁定「手动停用的判定判 NG」）：停用的判定节点**由引擎写 ok=false** 进结果表，
            // 不只在显示包里判——发送结果的 {result}、别的判定扫 .ok 键，都在流程运行中读表（SendResultParams.cpp 的 {result}），
            // 只在显示包判会让屏幕记 NG、上位机收 OK。单跑时跳过的不算（那一轮本就只跑别的节点，表是上一轮的）
            if (!bOnlyOther && rc.pTable && bJudge) {
                rc.pTable->setScalar(strName, QLatin1String(abi::kFieldOk), {false});
                nr.strErr = QStringLiteral("判定已停用——停用判定时工位每件判不合格");
            }
            rep.nodes.push_back(nr);
            mapStatus.insert(strName, nr.status);   // 20260927 ZJH ④：条件查源节点时看得到「被跳过」
            if (!bOnlyOther) {
                // 20260927 ZJH ④ R3（产品评审）：停用的条件节点 = 关门——勾掉「反面」本意是不测反面，当透明会让正面件也跑反面测量
                if (bGate) {   // 20260928 ZJH ④-o：停用的条件只关门，不进落空分组（分组时已排除），这里不计数
                    setClosedGate.insert(strName);
                    mapGateCause.insert(strName, QStringLiteral("不适用：条件「%1」已停用").arg(strName));
                }
                // 20260927 ZJH ④：停用的节点若同时处在没走的支里，照样进不适用集合——传播不能断在它这里
                if (bDead) {
                    setDead.insert(strName);
                    mapDeadCause.insert(strName, strDeadCause);
                }
                if (bJudge) ++nJudgeCounted;   // 20260927 ZJH ④ J3：停用的判定计入、不算活（它已按 J1 写了 ok=false）
            }
            forwardImageOfSkipped(inst, rc, strName, strFirstLive);   // 20260927 ZJH ④ R5：取第一个没被判不适用的前驱
            // 20260925 ZJH A3a（阿丘对照时挖出，界面线改动、引擎线文件——见 HANDOFF 跨线说明）：
            // **单节点运行时，上游的基准用它上一轮发的**。原先两种跳过一律只做 inheritFromFirstPred：
            // 「图像源 → 形状匹配 → 卡尺」单跑卡尺，形状匹配被跳过，卡尺拿到单位矩阵，ROI 回到模板原位去量——
            // 节点设置窗口「改参 0.3 s 后自动单跑」走的正是这条路，调卡尺时看到的结果是在错的位置上量出来的。
            // 「上游用缓存」本就是单节点运行的语义（上面 forwardImageOfSkipped 对图也是这么做的：表里已有就不覆盖）。
            // **只对 bOnlyOther 这么做**：停用的节点这一轮根本不参与，表里残留的 base 可能早就过时了
            //（勾掉之后件换了、位置变了），拿它当下游基准等于在一个没人检查的坐标系里量——宁可继承首前驱
            const QString strBaseKey = abi::ResultTable::keyOf(strName, QLatin1String(abi::kFieldBase));
            if (bOnlyOther && rc.pTable && rc.pTable->hasFrameMat(strBaseKey)) {
                mapEffBase.insert(strName, rc.pTable->frameMat(strBaseKey));
            } else {
                inheritFromFirstLive();   // 基准链不能断在它这里：它没发 base，把首前驱的接力传下去（④ 起取第一个没被判不适用的）
            }
            afterNode(i, strName);   // 20260927 ZJH ④：落空 / J3 的「最后一个」可能就是它
            if (!strStopAfter.isEmpty() && strName == strStopAfter) break;
            continue;
        }
        // 20260927 ZJH ④ 不适用（条件没放行的那一支）：新出口，形同停用——记 Skipped（原因 Branch）、不算失败、不记日志、
        // 转发图、继承基准；另外往结果表写 <节点>.skipped="branch" 标记，判定据此当它不参与、PLC 写 / 发送结果据此发中性值
        if (bDead) {
            nr.status = abi::ToolStatus::Skipped;
            nr.skipReason = SkipReason::Branch;
            nr.strErr = strDeadCause;
            if (rc.pTable) rc.pTable->setScalar(strName, QLatin1String(abi::kFieldSkipped), {QStringLiteral("branch")});
            rep.nodes.push_back(nr);
            mapStatus.insert(strName, nr.status);
            setDead.insert(strName);
            mapDeadCause.insert(strName, strDeadCause);
            if (bJudge) {   // J2：随分支没走的判定不参与；J3 要记住最后一个，必要时在它身上判
                ++nJudgeCounted;
                strLastDeadJudge = strName;
            }
            forwardImageOfSkipped(inst, rc, strName, strFirstLive);
            inheritFromFirstLive();
            afterNode(i, strName);
            if (!strOnly.isEmpty() && strName == strOnly) break;   // 单跑的目标本件不适用：记下「换图」提示就收尾
            if (!strStopAfter.isEmpty() && strName == strStopAfter) break;
            continue;
        }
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
            mapStatus.insert(strName, nr.status);   // 20260927 ZJH ④
            bAllOk = false;
            // 20260927 ZJH ④：超时的判定算「活的」（本件已因超时 NG，J3 不必再补）；超时的条件**不算关门**——它下游照常记超时，
            // 写成「条件没放行」会让报告与留痕把一次超时说成分支没走（兼容评审）
            if (bJudge) { ++nJudgeCounted; ++nJudgeLive; }
            // 20260909 ZJH T2 P1 Task 2：这个节点没跑、自己发不了 base，但链不能断在它这里——把首前驱的有效
            // 基准接力传下去，后面的节点（哪怕也被跳过）才能继续往下传，保持链不断
            inheritFromFirstLive();
            afterNode(i, strName);
            // 20260909 ZJH U1-d 终审修复波（I1）：strStopAfter 命中判断必须在这里也做一遍，不能只留在循环体
            // 末尾——那里靠 continue 到不了。原来的写法是预算耗尽时一路 continue 到 order 跑完，「运行到此」
            // 会把截断点之后的每个节点都多记一条 Timeout（本该只记到截断点这一个）。命中就 break：这个节点
            // 已经记过 Timeout 了，语义与「正常跑完 strStopAfter 后收尾」一致——到点即停，只是这次记录的
            // 状态是 Timeout 而不是 Ok；不命中（含 strStopAfter 为空）则照旧 continue，行为不变
            if (!strStopAfter.isEmpty() && strName == strStopAfter) break;
            continue;
        }
        // 20260928 ZJH ④ 终审复查 R1：R6 挪到停止 / 截止两道闸**之后**。原先排在前面：条件源因截止记了超时，
        // 门与整支却记成「不适用」、写 branch 标记、进记录库的「不适用的节点」——把一次超时说成分支没走（兼容评审要避免的）。
        // 挪后：截止已过时门自己记超时、它后面照常记超时；源自己返回超时（工位截止没到）时仍按 R6 不判断
        // 20260927 ZJH ④ R6（产品评审）：跑条件之前先看它的条件源本轮怎样了。源节点没跑成（失败 / 超时…）或被跳过（停用 / 不适用），
        // 条件不跑、这一支不适用，**不出红行**——源节点自己已经红了（或是有意跳过），条件再报一行「配置错」只会把根因淹掉。
        // 单跑不查：上游是「沿用上次」，状态是 Skipped，但它上一轮的值就在表里
        if (bGate && !bOnlyMode) {
            const FlowNode* pGateNode = inst.flow.node(strName);
            const QString strOp = pGateNode ? pGateNode->params.value(QStringLiteral("op")).toString() : QString();
            if (gateUsesSource(strOp)) {
                const QString strSource = pGateNode->params.value(QStringLiteral("source")).toString().trimmed();
                const int nDot = strSource.lastIndexOf(QLatin1Char('.'));
                const QString strSrcNode = nDot > 0 ? strSource.left(nDot) : QString();
                const auto itSrc = mapStatus.constFind(strSrcNode);   // 没处理过（排在后面 / 不存在）：让条件自己去报配置错
                if (itSrc != mapStatus.cend() && itSrc.value() != abi::ToolStatus::Ok) {
                    nr.status = abi::ToolStatus::Skipped;
                    nr.skipReason = SkipReason::Branch;
                    nr.strErr = itSrc.value() == abi::ToolStatus::Skipped
                                    ? QStringLiteral("不适用：条件源「%1」这一件没运行，不判断").arg(strSrcNode)
                                    : QStringLiteral("不适用：条件源「%1」这一件没跑成（%2），不判断").arg(strSrcNode, QLatin1String(abi::toolStatusName(itSrc.value())));
                    if (rc.pTable) rc.pTable->setScalar(strName, QLatin1String(abi::kFieldSkipped), {QStringLiteral("branch")});
                    rep.nodes.push_back(nr);
                    mapStatus.insert(strName, nr.status);
                    setDead.insert(strName);            // 它自己不适用，它后面那一支随之不适用（组员没求值：这一组不补落空）
                    mapDeadCause.insert(strName, nr.strErr);
                    inheritFromFirstLive();
                    afterNode(i, strName);
                    if (!strStopAfter.isEmpty() && strName == strStopAfter) break;
                    continue;
                }
                // 条件源跑了但自己判了不合格（形状匹配没找到：状态 Ok、ok=false）：条件照跑（多半读到空、静默不放行）；
                // 根因在源节点，而那时「此前已有 NG」，落空与 J3 都不会再补
            }
        }
        abi::ToolContext ctx(rc);
        ctx.strNode = strName;
        ctx.nNodeIndex = i;
        qint64 nNodeStart = foundation::nowUs();
        // 20260927 ZJH ④ §3.4 汇合读分支数据（第一期规矩）：走了的节点若经参数引用了这一件不适用的节点，不跑、报配置错——
        // 汇合节点的输入图键与字段引用是静态参数，只能指向某一支；那一支没走时它读不到东西（多半报「没有输入图」），
        // 这里先把真因说清楚。豁免见 readsBranchSafely。引用表随改参重算（instantiate / applyParams），不会拿旧引用误报
        QString strDeadRef;
        if (!readsBranchSafely(strType)) {
            for (const QString& strRef : inst.refs.value(strName)) {
                if (setDead.contains(strRef)) { strDeadRef = strRef; break; }
            }
        }
        // 20260927 ZJH ④：单跑沿用上一轮的表时，节点真跑之前把自己的旧 branch 标记写成空列表（判定按「有且非空」认标记）
        if (rc.pTable && abi::isBranchSkipped(*rc.pTable, strName)) rc.pTable->setScalar(strName, QLatin1String(abi::kFieldSkipped), {});
        // 20260928 ZJH ④ 终审复查 R1：条件节点自己不写 ok，它的 ok 只可能是上一轮整条跑时引擎补的「落空」。单跑沿用上一轮的表时
        // 真跑之前改回通过——否则改对比较值、自动单跑后门已放行，卡片仍是红的「落空」、试跑判 NG，要整条重跑才消失。
        // 整条跑每轮是新表，这一句不起作用；落空若这一轮仍成立，由 afterNode 重新写上
        const QString strOkKey = abi::ResultTable::keyOf(strName, QLatin1String(abi::kFieldOk));
        if (bGate && rc.pTable && rc.pTable->hasScalar(strOkKey)) rc.pTable->setScalar(strName, QLatin1String(abi::kFieldOk), {true});
        if (!strDeadRef.isEmpty()) {
            nr.status = abi::ToolStatus::ConfigError;
            ctx.strError = QStringLiteral("读的「%1」这一件不适用（%2）——汇合之后的节点不能读分支里的结果：删掉从分支连来的线，或在每支里各放一个")
                               .arg(strDeadRef, mapDeadCause.value(strDeadRef));
        } else try {
            // 20260909 ZJH T2 P1 Task 2：基准坐标系改查 mapEffBase（首前驱的「有效基准」——可能是它自己发的，
            // 也可能是它接力继承来的），不再只看直接前驱这一跳发没发 base；删掉了原来的 keyOf + hasFrameMat
            // 两行「只看一跳」的取法
            // 20260927 ZJH ④ R5：取第一个没被判不适用的前驱的有效基准（汇合时首前驱可能在没走的那支里）
            ctx.hoBase.HomMat2dIdentity();
            if (!strFirstLive.isEmpty() && mapEffBase.contains(strFirstLive)) ctx.hoBase = mapEffBase.value(strFirstLive);
            // 20260903 ZJH 终审 M5：tools 查表用 at() 而不是 operator[]。非 const 的 operator[] 在键不存在时会
            // **默认插入**：插进一个空 unique_ptr，紧接着 pTool->run(ctx) 就是空指针解引用——发生在工位线程，
            // WorkerHost 的 try 只接异常接不住访问违例，结果是带 dump 的进程崩溃，栈顶在引擎里，看不出根因是
            // 「有人改了 inst.flow 却没重新 instantiate」。at() 抛 std::out_of_range，被下面自己的 catch 转成 Failed
            // 并把节点名与异常文本记进报告，定位立刻清楚（20260909 ZJH：preds 那一处查表挪到 try 外面给三条
            // 分支共用、改用 find 了，这里 tools 的 at() 不变，道理仍然成立）
            abi::ITool* pTool = inst.tools.at(strName).get();
            // 20260927 ZJH ③：真跑这个节点之前告诉调用方（本地试跑据此给通信调用标节点名）。放在 try 里：回调抛了也只算这个节点失败
            if (fnNodeStart) fnNodeStart(strName);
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
        mapStatus.insert(strName, nr.status);   // 20260927 ZJH ④：后面的条件查源节点用
        // 20260909 ZJH T2 P1 Task 2：跑完（无论状态，Failed/Aborted 也一样——S0-b3 约定 base 与 ok 无关）都要
        // 刷新「有效基准」：自己发了 base（结果表里有 <name>.base）就用自己的覆盖继承值；没发就把首前驱的
        // 有效基准接力传下去，下一个节点查 mapEffBase 时才不断链
        const QString strKey = abi::ResultTable::keyOf(strName, QLatin1String(abi::kFieldBase));
        if (rc.pTable && rc.pTable->hasFrameMat(strKey)) mapEffBase.insert(strName, rc.pTable->frameMat(strKey));   // 自己发的优先
        else inheritFromFirstLive();   // 否则继承（④ 起取第一个没被判不适用的前驱）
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
        // 20260927 ZJH ④ 条件跑完：读 branch 定开关。状态 Ok 按值（没放行即关门）；出错（配置错等）也关门，下游原因写「出错」；
        // 超时不算关门（上面截止分支同理）。单跑不记开关（那一轮只跑一个节点，下游不跑）
        if (bGate && !bOnlyMode && nr.status != abi::ToolStatus::Timeout) {
            GateGroup* pGroup = mapGroupOf.contains(strName) ? &mapGroups[mapGroupOf.value(strName)] : nullptr;
            if (nr.status == abi::ToolStatus::Ok) {
                const QVariantList lstBranch = rc.pTable ? rc.pTable->scalar(abi::ResultTable::keyOf(strName, QLatin1String(abi::kFieldBranch))) : QVariantList();
                const bool bOpen = !lstBranch.isEmpty() && lstBranch.first().toBool();
                const QVariantList lstText = rc.pTable ? rc.pTable->scalar(abi::ResultTable::keyOf(strName, QStringLiteral("sourceText"))) : QVariantList();
                const QString strText = lstText.isEmpty() ? QString() : lstText.first().toString();
                if (!bOpen) {
                    setClosedGate.insert(strName);
                    mapGateCause.insert(strName, strText.isEmpty() ? QStringLiteral("不适用：条件「%1」没放行").arg(strName)
                                                                   : QStringLiteral("不适用：条件「%1」没放行（读到「%2」）").arg(strName, strText));
                }
                if (pGroup) {
                    ++pGroup->nEvaluated;
                    if (bOpen) ++pGroup->nOpen;
                    pGroup->strLastEvaluated = strName;
                    if (!strText.isEmpty()) pGroup->strValueText = strText;
                }
            } else {
                setClosedGate.insert(strName);
                mapGateCause.insert(strName, QStringLiteral("不适用：条件「%1」出错（%2），这一支没跑").arg(strName, QLatin1String(abi::toolStatusName(nr.status))));
                if (pGroup) {
                    ++pGroup->nEvaluated;
                    ++pGroup->nError;
                    pGroup->strLastEvaluated = strName;
                }
            }
        }
        if (bJudge && !bOnlyMode) { ++nJudgeCounted; ++nJudgeLive; }   // 20260927 ZJH ④ J3：真跑了的判定
        afterNode(i, strName);
        // 20260908 ZJH U1-d「运行到此」：跑完 strStopAfter 这个节点就正常收尾——不是中止（bAborted 不置位），
        // 只是后面的节点不跑也不进报告；名字不在 order 里时本条件永远不成立，等价于跑完整条
        // 20260918 ZJH 「单个节点运行」：跑完那一个也在这里收尾。为什么不像"跳过"那样继续把后面的记成 Skipped——
        // 后面的节点本轮既没跑、也不该显示成"被这次单跑跳过"（用户看的是它们**上一轮**的结论，画布上那份配色
        // 正是靠"不在本次报告里"才留得住，见 FlowCanvas::applyBriefs 对缺席节点的处理）
        if (!strOnly.isEmpty() && strName == strOnly) break;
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
    if (FlowNode* pNode = inst.flow.node(strNode)) {
        pNode->params = checked;   // 快照跟着走，save 出去的是生效值
        // 20260927 ZJH ④：引用表随改参重算——只在建实例时算的话，热改参数后汇合检查会拿旧引用误报或漏报（三路评审 BLOCKER）
        inst.refs.insert(strNode, referencedNodes(pNode->strType, checked, it->second->paramSpecs()));
    }
    return true;
}

}
