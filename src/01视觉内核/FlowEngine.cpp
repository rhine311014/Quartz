#include "FlowEngine.h"
#include "BaseTransform.h"   // 20260928 ZJH ⑤b P6：homToTuple（试跑记下各节点看到的输入基准）
#include "CheckItem.h"   // 20260909 ZJH T2 P1 Task 2：kFieldBase 常量（结果表 "base" 字段名，别处不再各自硬编字符串）
#include "Clock.h"
#include "ExceptionText.h"   // 20260929 ZJH 规范审查 P0-6：节点兜底取异常文本（认得 HALCON）
#include "HalconEngine.h"    // 20261106 ZJH ensureRegionClipFits：本线程区域裁剪范围撑到帧的图幅
#include "Logger.h"
#include "ITool.h"       // 20260918 ZJH forwardImageOfSkipped 要问算子的 outputFields()
#include "InstanceRegions.h"   // 20260928 ZJH ⑤b：逐个检测区（引擎、体检、拾取器共用一个纯函数）
#include "InstanceRun.h"       // 20260928 ZJH ⑤b：源的第 i 个视图、合并报告、写回
#include "NodeRefs.h"    // 20260927 ZJH ④：referencedNodes（汇合检查的引用表）
#include "ResultTable.h"
#include <QHash>   // 20260909 ZJH T2 P1 Task 2：mapEffBase 用；虽然 ResultTable.h 间接带得进来，显式声明不依赖它
#include <QSet>    // 20260927 ZJH ④：不适用集合 / 关着的门
#include <algorithm>   // 20260928 ZJH ⑤b P5a：数有料的穴
#include <exception>
#include <limits>  // 20260928 ZJH ⑤b P3a：件位置缺时的 NaN
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

namespace {

// 20260927 ZJH ④：引擎要认得的算子类型名（01视觉内核不依赖算子插件，与 StationRunner / NodeRefs 同样写字面量）
constexpr const char* kJudgeType = "Judge";           // 判定：停用即写 ok=false（J1）；「至少一个判定参与」（J3）按它数
constexpr const char* kConditionType = "Condition";   // 条件：跑完读 branch 定它后面那一支走不走

// 20260927 ZJH ④ 汇合检查的豁免：读了不适用节点的数据也照跑的类型——判定（不适用的当不参与）、条件（条件源被跳过时
// 引擎在跑它之前就替它关门）、PLC 写 / 发送结果（不适用的字段发中性值：写 0 / 留空）。其余节点读分支里的数据一律报配置错
bool readsBranchSafely(const QString& strType) {
    // 20261031 ZJH 判定、条件、PLC 写、发送结果、计算这几类豁免
    return strType == QLatin1String(kJudgeType) || strType == QLatin1String(kConditionType)
        || strType == QLatin1String("PlcWrite") || strType == QLatin1String("SendResult")
        || strType == QLatin1String("Calc");   // 20260929 ZJH P5c：计算把读不适用节点的那条规则当不参与（同判定）
}

// 20260928 ZJH ④-p：输出节点——把本件结论送出去的（PLC 写 / 发送结果）。汇合在所有分支之后时，各支全关也照跑（见 outputDominators）
bool isOutputType(const QString& strType) {
    return strType == QLatin1String("PlcWrite") || strType == QLatin1String("SendResult");  // 20261031 ZJH PLC 写与发送结果两类
}

// 20260927 ZJH ④ 条件节点的这种写法看不看条件源（比较类才看；「总是执行」不看、也不进落空分组）
bool gateUsesSource(const QString& strOp) {
    // 20261031 ZJH 四种比较写法看条件源
    return strOp == QLatin1String("isTrue") || strOp == QLatin1String("isFalse")
        || strOp == QLatin1String("equals") || strOp == QLatin1String("notEquals");
}

// 20260927 ZJH ④ 本件到此为止有没有别的 NG：有节点状态非 Ok（跳过不算，bAllOk 已排除），或结果表里已有 ok=false。
// J3 与落空只在「此前没有别的 NG」时才补一条（产品评审：没找到时一个根因出三行红，操作员找不到真因）
bool anyNgSoFar(bool bAllOk, const abi::ResultTable& table) {
    if (!bAllOk) return true;   // 已有节点失败 / 超时
    const QString strSuffix = QLatin1Char('.') + QLatin1String(abi::kFieldOk);  // 20261031 ZJH 合格字段的键后缀
    for (const QString& strKey : table.scalarKeys()) {              // 20261031 ZJH 扫结果表全部标量键
        if (!strKey.endsWith(strSuffix)) continue;                  // 20261031 ZJH 不是合格字段：跳过
        const QVariantList lst = table.scalar(strKey);              // 20261031 ZJH 这个合格字段的值
        if (!lst.isEmpty() && !lst.first().toBool()) return true;   // 已有检查判不合格
    }
    return false;  // 20261031 ZJH 此前没有别的 NG
}

// 20260927 ZJH ④ 已进报告的节点补一句原因（J3 / 落空是在后面的节点处理完才定的，要回头改那一条）
void setReportErr(RunReport& rep, const QString& strNode, const QString& strErr) {
    for (qsizetype i = rep.nodes.size() - 1; i >= 0; --i) {  // 20261031 ZJH 从后往前找这个节点的报告
        if (rep.nodes[i].strName == strNode) { rep.nodes[i].strErr = strErr; return; }  // 20261031 ZJH 找到：改它的原因并返回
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
    if (!rc.pTable || strFirstPred.isEmpty()) return;  // 20261031 ZJH 没有结果表或没有前驱：无图可转发
    const auto itTool = inst.tools.find(strName);      // 20261031 ZJH 这个节点的算子实例
    if (itTool == inst.tools.end() || !itTool->second) return;  // 20261031 ZJH 没有实例：不转发
    bool bOutputsImage = false;                        // 20261031 ZJH 它的规格里有没有图输出
    for (const abi::FieldDesc& fd : itTool->second->outputFields()) {  // 20261031 ZJH 逐个输出字段找图
        if (fd.strName == QLatin1String("image")) { bOutputsImage = true; break; }  // 20261031 ZJH 有名为 image 的输出
    }
    if (!bOutputsImage) return;  // 20261031 ZJH 不出图的节点：不转发
    // 20260918 ZJH 「单个节点运行」下这张表是**上一轮留下来的**：本节点自己的 image 可能已经在表里（上一轮它跑过），
    // 那一张比"从前驱转发一张"更贴近事实（下游要的就是上一次这个节点的输出），所以已有就不覆盖
    const QString strMyKey = abi::ResultTable::keyOf(strName, QStringLiteral("image"));
    if (rc.pTable->hasImage(strMyKey)) return;  // 20261031 ZJH 自己已有图：不覆盖
    const QString strSrcKey = abi::ResultTable::keyOf(strFirstPred, QStringLiteral("image"));  // 20261031 ZJH 前驱的图在表里的键
    if (!rc.pTable->hasImage(strSrcKey)) return;  // 20261031 ZJH 前驱没有图：不转发
    rc.pTable->setImage(strName, QStringLiteral("image"), rc.pTable->image(strSrcKey));        // 20261031 ZJH 把前驱的图写成自己的输出图
}

// 20260928 ZJH ⑤b R4（BLOCKER）：有效基准带**发出者**。继承时连发出者一起传；逐个检测时，第 i 个的基准表副本里所有发出者是源的条目
// 换成第 i 个的位姿——源与区之间夹着不发基准的区外节点（恒放行的条件、不跟随的预处理、停用节点）时，区内节点照样拿到第 i 个而不是第 1 个
struct EffBase {
    HalconCpp::HHomMat2D hom;         // 基准坐标系
    QString              strOrigin;   // 发出者（自己发的 = 自己；继承来的 = 上游那个发的）
    // 20261101 ZJH 基准缺口（用户 11-01「位置修正根本没法用」）：这条链上最近的基准提供者（producesBase）这一轮没发基准——
    // 非空 = 提供者的名字，strGapCause = 它的原因摘要。随基准一起沿首前驱接力（继承时整条拷），跟随基准的节点见到就不跑、按失败报。
    // hom / strOrigin 照旧是继承来的值（不跟随基准的节点、试跑记的输入基准与今天逐字相同）；提供者发了基准就换成干净的一条
    QString              strGapNode;
    QString              strGapCause;   // 20261101 ZJH 提供者没发基准的原因摘要（它报告里的原因第一行）
};

// 20261101 ZJH 基准提供者没发基准的原因摘要：取它报告原因的第一行（太长截断）；没写原因时按状态说
QString baseGapCause(const NodeReport& nr) {
    QString strCause = nr.strErr.section(QLatin1Char('\n'), 0, 0).trimmed();   // 20261101 ZJH 原因第一行
    constexpr int kMaxLen = 80;                                                 // 20261101 ZJH 摘要最长字数（卡片与记录里放得下）
    if (strCause.size() > kMaxLen) strCause = strCause.left(kMaxLen) + QStringLiteral("…");   // 20261101 ZJH 太长：截断加省略号
    if (!strCause.isEmpty()) return strCause;                                   // 20261101 ZJH 有原因：就用它
    // 20261101 ZJH 没写原因：跑成了 = 这一轮没找到 / 没量到，否则报状态名
    if (nr.status == abi::ToolStatus::Ok) return QCoreApplication::translate("FlowEngine", "这一轮没找到位置");
    return QString::fromLatin1(abi::toolStatusName(nr.status));                 // 20261101 ZJH 交回状态名（Failed / ConfigError …）
}

// 20260928 ZJH ⑤b：逐个跑时把 rc.pTable 换成第 i 个的隔离表，出作用域（含提前 break）一定换回主表（R3：RAII 守卫）
struct TableSwap {
    abi::RunContext&   rc;     // 被换的运行上下文
    abi::ResultTable*  pOld;   // 原来的表（主表）
    // 20261031 ZJH 构造即把上下文的表换成新表，记下原来的
    TableSwap(abi::RunContext& run, abi::ResultTable* pNew) : rc(run), pOld(run.pTable) { rc.pTable = pNew; }
    ~TableSwap() { rc.pTable = pOld; }  // 20261031 ZJH 析构时换回原来的表
    TableSwap(const TableSwap&) = delete;  // 20261031 ZJH 禁止拷贝，免得换回两次
    TableSwap& operator=(const TableSwap&) = delete;  // 20261031 ZJH 同上，禁止拷贝赋值
};

// 20260928 ZJH ⑤b 快扫：有没有启用、且打开了「逐个检测」的匹配。没有就不算区（零开销，没有逐个检测的方案执行路径与今天逐字相同）。
// toBool 比区的判据（"true" / "1"）宽，只会多算一次、不会漏：快扫说没有，区的计算也一定没有源
bool anyPerInstanceSource(const Flow& flow) {
    for (const FlowNode& n : flow.nodes) {  // 20261031 ZJH 逐个节点找
        // 20261031 ZJH 启用、是匹配源、开了逐个检测：有
        if (n.bEnabled && isInstanceSourceType(n.strType) && n.params.value(QStringLiteral("perInstance")).toBool()) return true;
    }
    return false;  // 20261031 ZJH 一个都没有
}

// 20260928 ZJH ⑤b 引擎版的类型信息（体检用 instanceTypeInfoFor(registry)，引擎手里是算子实例）：
// 参数快照在 instantiate / applyParams 里已按规格校验补齐，有效值直接读 params（不带注册表）；引用表用实例缓存的 refTargets
InstanceTypeInfo engineTypeInfo(const FlowInstance& inst) {
    QSet<QString> setBaseTypes;   // 声明了 base 输出的类型（会发基准：三个匹配、位置修正）
    for (const auto& pr : inst.tools) {  // 20261031 ZJH 逐个算子实例
        if (!pr.second) continue;        // 20261031 ZJH 空实例：跳过
        for (const abi::FieldDesc& fd : pr.second->outputFields()) {  // 20261031 ZJH 看它的输出声明
            // 20261031 ZJH 有 base 输出：记下这种类型，看下一个实例
            if (fd.strName == QLatin1String(abi::kFieldBase)) { setBaseTypes.insert(pr.second->typeName()); break; }
        }
    }
    InstanceTypeInfo info;  // 20261031 ZJH 要返回的回调集
    // 20261031 ZJH 会不会发基准：按上面收集的类型集合查
    info.fnDeclaresBase = [setBaseTypes](const QString& strType) { return setBaseTypes.contains(strType); };
    // 20261031 ZJH 跟不跟随输入基准，不带注册表
    info.fnFollowsBase = [](const FlowNode& node) { return followsBase(node.strType, node.params, nullptr); };
    // 20261031 ZJH 参数有效值直接读快照
    info.fnParam = [](const FlowNode& node, const QString& strKey) { return effectiveRefValue(node.strType, node.params, strKey, nullptr); };
    const FlowInstance* pInst = &inst;   // 回调只在本轮 run / instantiate 里现用现丢，实例比它们活得久
    // 20261031 ZJH 引用表取实例里缓存的
    info.fnRefs = [pInst](const FlowNode& node) { return pInst->refTargets.value(node.strName); };
    return info;  // 20261031 ZJH 返回填好的回调集
}

// 20260928 ZJH ⑤b：源没跑成时区内「没有可测」的原因里用的状态词
QString sourceStatusWord(abi::ToolStatus s) {
    switch (s) {  // 20261031 ZJH 按源的状态取短词
    case abi::ToolStatus::NotFound:    return QStringLiteral("没找到");  // 20261031 ZJH 没找到目标
    case abi::ToolStatus::BadInput:    return QStringLiteral("输入错");  // 20261031 ZJH 输入不合法
    case abi::ToolStatus::ConfigError: return QStringLiteral("配置错");  // 20261031 ZJH 配置错误
    case abi::ToolStatus::Failed:      return QStringLiteral("失败");   // 20261031 ZJH 运行失败
    case abi::ToolStatus::Timeout:     return QStringLiteral("超时");   // 20261031 ZJH 超时
    case abi::ToolStatus::Aborted:     return QStringLiteral("停止");   // 20261031 ZJH 被停止
    case abi::ToolStatus::Ok:  // 20261031 ZJH 正常不需要短词
    case abi::ToolStatus::Skipped:     break;  // 20261031 ZJH 跳过也不需要
    }
    return QString();          // 20261031 ZJH 正常与跳过：返回空串
}

// 20260928 ZJH ⑤b P5a：个级跳过——这一个整个没轮到（只跑第 k 个时的其余个、空穴），与节点自己无关。
// 节点级跳过（停用 / 不适用）每一个都一样，区内逐个跑时只有这两种原因是个级的（逐个跑时节点体不会记沿用上次 / 没有可测）
bool instanceLevelSkip(const NodeReport& nr) {
    // 20261031 ZJH 跳过且原因是只跑别的个或没有可测
    return nr.status == abi::ToolStatus::Skipped && (nr.skipReason == SkipReason::OnlyOther || nr.skipReason == SkipReason::NoInstance);
}

// 20260928 ZJH ⑤b P5a：区内节点真轮到的个数（个级跳过不算；截止记了超时的算——本该跑）。卡片「5 个 · ms」、源徽标按它
int ranInstanceCount(const QVector<NodeReport>& vecPer) {
    // 20261031 ZJH 数不是个级跳过的报告条数
    return static_cast<int>(std::count_if(vecPer.cbegin(), vecPer.cend(), [](const NodeReport& nr) { return !instanceLevelSkip(nr); }));
}

}   // namespace

// 20261031 ZJH 把流程实例化：校验、排拓扑序、逐节点建算子并校验参数，再算引用表与输出节点的支配点
bool FlowEngine::instantiate(const Flow& flow, const ToolRegistry& registry, FlowInstance& out, QString* pErr) {
    if (!Flow::validate(flow, &registry, pErr)) return false;  // 20261031 ZJH 流程本身不合法：返回假
    FlowInstance inst;  // 20261031 ZJH 正在建的实例
    inst.flow = flow;   // 20261031 ZJH 记下流程快照
    inst.order = Flow::topoOrder(flow, pErr);                  // 20261031 ZJH 排拓扑序
    if (inst.order.size() != flow.nodes.size()) return false;  // 20261031 ZJH 排不全（成环）：返回假
    // 20261011 ZJH Q2d：默认支的前驱按边记下（与 preds 同一份快照；validate 已保证默认支只从条件连出）
    for (const FlowEdge& e : inst.flow.edges) {
        if (!e.isElse()) continue;          // 普通边：不记
        inst.elsePreds[e.strTo].insert(e.strFrom);  // 20261031 ZJH 这个节点经默认支连自哪个门
        inst.elseGates.insert(e.strFrom);   // 这个门连出过默认支
    }
    for (const QString& strName : inst.order) {     // 20261031 ZJH 按拓扑序逐个建算子
        FlowNode* pNode = inst.flow.node(strName);  // 20261031 ZJH 快照里的节点
        std::unique_ptr<abi::ITool> pTool = registry.create(pNode->strType);  // 20261031 ZJH 按类型建算子实例
        // 20261031 ZJH 建不出来：报类型并返回假
        if (!pTool) { if (pErr) *pErr = QCoreApplication::translate("FlowEngine", "节点 %1：无法创建类型 %2").arg(strName, pNode->strType); return false; }
        // 20260903 ZJH 参数在宿主侧校验修正（§2 原则 4）；修正后的值写回快照，算子拿到的就是它
        abi::ParamSet params = pNode->params;
        QString strParamErr;  // 20261031 ZJH 参数校验与应用的出错说明
        if (!abi::ParamSet::validate(pTool->paramSpecs(), params, &strParamErr)) {  // 20261031 ZJH 按规格校验修正参数
            if (pErr) *pErr = QCoreApplication::translate("FlowEngine", "节点 %1 参数无效：%2").arg(strName, strParamErr);  // 20261031 ZJH 报参数无效
            return false;     // 20261031 ZJH 实例化失败
        }
        if (!pTool->applyParams(params, &strParamErr)) {  // 20261031 ZJH 交给算子
            if (pErr) *pErr = QCoreApplication::translate("FlowEngine", "节点 %1 applyParams 失败：%2").arg(strName, strParamErr);  // 20261031 ZJH 报算子拒收参数
            return false;  // 20261031 ZJH 实例化失败
        }
        pNode->params = params;  // 20261031 ZJH 修正后的值写回快照
        inst.preds[strName] = flow.predecessors(strName);  // 20261031 ZJH 记下前驱（按连线顺序）
        // 20260927 ZJH ④：引用表（汇合检查用），按校验补齐后的参数算——没写的键已经是规格缺省
        inst.refs.insert(strName, referencedNodes(pNode->strType, pNode->params, pTool->paramSpecs()));
        // 20260928 ZJH ⑤b：带槽位与字段的引用（逐个检测区用），与上一行同一口径同一时机
        inst.refTargets.insert(strName, referencedTargets(pNode->strType, pNode->params, pTool->paramSpecs()));
        inst.tools[strName] = std::move(pTool);  // 20261031 ZJH 收下算子实例
    }
    // 20260928 ZJH ④-p：支配点按拓扑序一遍算完（有向无环图上一遍即收敛）：Dom(n) = {n} ∪ ⋂ Dom(前驱)，没有前驱的是 {n}。
    // 只给输出节点存（引擎只在它们身上用）
    // 20261011 ZJH Q2d：按「拆门图」算——每个门多两个出口点：普通出边经「门·条件」、默认支经「门·默认」。经一条边来的支配集 =
    // 前驱的支配集 + （前驱是门时）这条边走的那个出口点。只挂在默认支上的输出节点因此被「门·默认」支配：门放行时它算关、这一件不写；
    // 原来只看门本体，门开着时它照跑（默认支上的 PLC 写每件都发）。没有默认支的流程，「门·条件」严格支配门支配的一切，结论与原来逐条相同
    QHash<QString, QSet<QString>> mapDom;
    for (const QString& strName : inst.order) {  // 20261031 ZJH 按拓扑序逐个算支配集
        QSet<QString> setDom;                    // 20261031 ZJH 这个节点的支配集
        bool bFirst = true;                      // 20261031 ZJH 第一个前驱直接取，其余求交
        const QSet<QString> setElseIn = inst.elsePreds.value(strName);   // 20261011 ZJH Q2d：经默认支连来的前驱
        for (const QString& strPred : inst.preds[strName]) {             // 20261031 ZJH 逐个前驱
            const auto itPred = mapDom.constFind(strPred);               // 20261031 ZJH 前驱的支配集
            if (itPred == mapDom.cend()) continue;   // 20261031 ZJH 前驱还没算（不该发生）：跳过
            QSet<QString> setVia = itPred.value();   // 20261011 ZJH Q2d：经这条边来的支配集
            const auto itPredTool = inst.tools.find(strPred);            // 20261031 ZJH 前驱的算子实例
            // 20261031 ZJH 前驱是条件：加上这条边走的出口点
            if (itPredTool != inst.tools.end() && itPredTool->second && itPredTool->second->typeName() == QLatin1String(kConditionType)) {
                setVia.insert(gateExitPoint(strPred, setElseIn.contains(strPred)));   // 20261011 ZJH 前驱是门：这条边走的出口点（Flow.h）
            }
            if (bFirst) { setDom = setVia; bFirst = false; }  // 20261031 ZJH 第一个前驱：直接取
            else setDom.intersect(setVia);                    // 20261031 ZJH 其余前驱：求交集
        }
        setDom.insert(strName);  // 20261031 ZJH 加上自己
        mapDom.insert(strName, setDom);                       // 20261031 ZJH 存下这个节点的支配集
        const auto itTool = inst.tools.find(strName);         // 20261031 ZJH 这个节点的算子实例
        // 20261031 ZJH 不是输出节点：不存严格支配点
        if (itTool == inst.tools.end() || !itTool->second || !isOutputType(itTool->second->typeName())) continue;
        QStringList lstStrict;   // 严格支配点，按拓扑序（报原因时取第一个命中的，稳定）
        for (const QString& strD : inst.order) {       // 20261031 ZJH 按拓扑序挑出严格支配点
            if (strD == strName) continue;             // 20261031 ZJH 不含自己
            if (setDom.contains(strD)) lstStrict << strD;  // 20261031 ZJH 真节点支配它就收
            for (const bool bElse : {false, true}) {   // 20261011 ZJH Q2d：门的出口点紧跟在门后面
                const QString strPoint = gateExitPoint(strD, bElse);  // 20261031 ZJH 这个门的出口点名
                if (setDom.contains(strPoint)) lstStrict << strPoint;  // 20261031 ZJH 出口点支配它也收
            }
        }
        inst.outputDominators.insert(strName, lstStrict);              // 20261031 ZJH 存下输出节点的严格支配点
    }
    // 20260928 ZJH ⑤b R2：区不合法绝不让装载失败（②-g ④-g ⑤-b 同立场），只在装载日志里说一次——运行时源每件记一行配置错
    if (anyPerInstanceSource(inst.flow)) {
        const InstanceRegions regions = computeInstanceRegions(inst.flow, inst.order, engineTypeInfo(inst));  // 20261031 ZJH 算一次逐个检测区
        for (const InstanceRegion& reg : regions.vecRegions) {  // 20261031 ZJH 逐个区看合不合法
            // 20261031 ZJH 不合法的区只记一条警告，不让装载失败
            if (!reg.bValid) QZ_LOGW("FlowEngine", QStringLiteral("逐个检测没生效：「%1」——%2（见节点体检）").arg(reg.strSource, reg.strFirstError));
        }
    }
    out = std::move(inst);  // 20261031 ZJH 交出建好的实例
    return true;            // 20261031 ZJH 实例化成功
}

namespace {

// 20260929 ZJH 规范审查 P2-a：一轮运行（原 FlowEngine::run 的函数体）。
// 原来是一个近 780 行的函数：十几个 lambda 按引用共享二十来个局部变量，读一段判据得先到几百行外找它捕获的状态。
// 这次只动结构、不动判据：
//   · 局部状态 → 成员（名字加 m_ 前缀、与原变量一一对应，原注释随行搬过来）；
//   · lambda → 成员函数（afterNode / logStatus / processNode / regionAncestors / inheritOnMain / runRegion）；
//   · processNode 按它原有的几道早退出口拆开：停用或只跑别的 → 不适用 → 没有可测 → 停止 → 截止 → 条件源没跑成 → 真跑；
//   · runRegion 按原注释里的 ①～⑥ 拆开。
// 语句顺序、报告与日志文案逐字不变；行为由 TestFlowEngine / TestCondSkip / TestInstanceRegions / TestLocalFlowRunner 等既有用例钉住。
// 一轮一个对象，只活在 FlowEngine::run 的栈上（工位线程独占），不跨线程
class FlowRun {
public:
    // 20261031 ZJH 构造：记下本轮的实例、上下文、单跑与运行到此的目标、回调和逐个选项
    FlowRun(FlowInstance& inst, abi::RunContext& rc, const QString& strStopAfter, const QString& strOnly,
            const std::function<void(const QString&)>& fnNodeStart, const InstanceRunOpts& instOpts);
    RunReport execute();   // 跑完整轮，返回报告（一个对象只调一次）

private:
    // 20260927 ZJH ④ J3 与落空要知道「最后一个」：最后一个判定处理完才能说「本件一个判定都没参与」；同源条件（一组）的
    // 最后一个处理完才能说「都没放行」。组 = 条件源（去空白）相同、启用的比较类条件（20260928 ZJH ④-o：停用的不进组，只关门）
    struct GateGroup {
        QString strLastMember;       // 拓扑序最后一个组员（到它才判落空）
        bool    bAllAllowNone = true;  // 组员都勾了「落空也算合格」
        bool    bHasElse = false;    // 20261011 ZJH Q2d：组员里有连出默认支的——默认支就是写明了的「都不对时走这里」，不判落空
        int     nEvaluated = 0;      // 求过值的组员（真跑了的；没轮到的不适用组员不算）
        int     nOpen = 0;           // 放行的
        int     nError = 0;          // 跑出错的（出错本身已让本件 NG，不再补落空）
        // 20260927 ZJH 条件源没跑成 / 被跳过时组员一个都没求值（R6 替它们关门，nEvaluated 为 0）；条件源自己判了不合格
        //（形状匹配没找到）时「此前已有 NG」——两种都不补落空，不必另记一个标志
        QString strLastEvaluated;    // 最后一个求过值的组员（落空的 ok=false 写在它身上）
        QString strValueText;        // 读到的值（落空的文案用）
    };
    // 20260928 ZJH ⑤b R3：单节点处理的选项。区外节点用缺省值（行为与原循环体逐字相同）
    struct NodeOpts {
        bool    bInstance = false;   // 逐个模式：不写报告 / 状态表 / 日志、不调 afterNode——全部个跑完合并后由区块统一记一次
        bool    bForceRun = false;   // 单跑时区内目标的祖先：强制跑，不当「沿用上次」（R14）
        QString strNoInstance;       // 非空 = 本区这一件没有可测（R6）：停用 / 不适用之后、停止 / 截止之前出口，记跳过（原因 NoInstance）
        QString strSource;           // 本区的源（没有可测的标记里点名用）
        QString strForceFail;        // 非空 = 这一个位姿无效（R5）：不跑，记 Failed 这句话
        QString strRegionBroken;     // 非空 = 本节点是源、它的区不合法（R2）：跑成 Ok 也改记配置错这句话
    };
    // 20260928 ZJH ⑤b R3：单节点处理的结果
    struct NodeOutcome {
        NodeReport nr;              // 这个节点（逐个模式下是这一个）的报告
        bool       bAbort = false;  // 撞到停止：整轮中止
        bool       bStop = false;   // 到点收尾（运行到此 / 单跑的目标）
    };
    // 20260929 ZJH 规范审查 P2-a：processNode 开头算出的「这个节点」的上下文，各出口共用（原是 processNode 里的一串局部变量）
    struct NodeCtx {
        // 20261031 ZJH 构造：记下下标、节点名、基准表与选项，其余字段由解析函数填
        NodeCtx(int nIdx, const QString& strN, QHash<QString, EffBase>& base, const NodeOpts& o)
            : nIndex(nIdx), strName(strN), mapBase(base), opt(o) {}
        const int                nIndex;          // 在执行顺序里的下标
        const QString&           strName;         // 节点名
        QHash<QString, EffBase>& mapBase;         // 本节点用的有效基准表（区外 = 主表，逐个 = 第 i 个的副本）
        const NodeOpts&          opt;             // 单节点处理的选项
        QStringList              lstPreds;        // 全部前驱（按连线顺序）
        QString                  strFirstPred;    // 首前驱
        QString                  strFirstLive;    // 第一个没被判不适用、也不是关着的门的前驱（④ R5）
        QString                  strType;         // 这个节点的算子类型
        bool                     bJudge = false;  // 是判定
        bool                     bGate = false;   // 是条件
        bool                     bDead = false;   // 本件不适用
        QString                  strDeadCause;    // 不适用的原因
        // 20260910 ZJH T2 P1 Task2 修复轮1（评审 Minor2）：截止分支（节点被跳过）与正常运行后都要「没发
        // 就继承首前驱的有效基准」，原来是逐字重复的一行，抽成局部 lambda 避免重复；按引用捕获——
        // strName/strFirstPred 每次循环都是新的一份，m_mapEffBase 要跨迭代累积，都不能按值捕获
        // 20260927 ZJH ④：继承源改成 strFirstLive（R5），名字随之改
        // 20260928 ZJH ⑤b：继承的是 mapBase（区外 = 主表，逐个 = 第 i 个的副本），连发出者一起传（R4）
        // 20260929 ZJH 规范审查 P2-a：原局部 lambda 改成本结构的成员函数，语句不变
        void inheritFromFirstLive() {
            // 20261031 ZJH 第一个活的前驱有有效基准：继承过来（连发出者一起）
            if (!strFirstLive.isEmpty() && mapBase.contains(strFirstLive)) mapBase.insert(strName, mapBase.value(strFirstLive));
        }
    };
    // 20260929 ZJH 规范审查 P2-a：runRegion 的 ①② 两步算出的「这一区这一件怎么跑」，后面 ③～⑥ 共用（原是 runRegion 里的局部变量）
    struct RegionPlan {
        QStringList   lstExpand;       // 本轮逐个跑哪些成员（区内顺序）
        QSet<QString> setExpand;       // 同上，查找用
        QString       strSType;        // 源的算子类型
        QString       strNoInstance;   // 非空 = 没有可测的原因
        int           nN = 0;          // 找到的个数
        QVector<bool> vecFilled;       // 各穴有没有料（穴位模式才有）
        bool          bCav = false;    // 穴位模式
        int           nOnlyK = -1;     // 单跑只跑第几个（-1 = 全部）
        // 20260929 ZJH 规范审查 P2-a：原 runRegion 里的 filledAt 局部 lambda（第 k 穴有没有料），挪成本结构的成员函数
        bool filledAt(int k) const { return k >= 0 && k < vecFilled.size() && vecFilled[k]; }   // 长度对不上的按空
    };
    // 20260929 ZJH 规范审查 P2-a：runRegion 第 ④ 步逐个跑的产出，⑤⑥ 用（原是 runRegion 里的局部变量）
    struct RegionRun {
        QHash<QString, QVector<NodeReport>>   mapPer;       // 成员 → 逐个的报告
        QHash<QString, QVector<InstanceSnap>> mapSnap;      // 成员 → 逐个的快照
        QString                               strAbortAt;   // 撞到停止的成员（空 = 没撞到）
        NodeReport                            nrAbort;      // 它那一条报告
    };

    // ---- 20260929 ZJH 规范审查 P2-a：准备阶段（原 run 开头按顺序的三段）----
    void prepareRegions();     // 逐个检测区、执行顺序、区不合法的配置错
    void seedOnlyMode();       // 单跑：从上一轮表里的 branch 标记播种不适用集合
    void buildGateGroups();    // 条件分组、最后一个判定的下标

    // ---- 原 lambda ----
    void afterNode(int nIndex, const QString& strNodeName);
    void logStatus(const QString& strName, const NodeReport& nr);  // 20261031 ZJH 非 Ok 节点的节流日志
    NodeOutcome processNode(int i, const QString& strName, QHash<QString, EffBase>& mapBase, const NodeOpts& opt);  // 20261031 ZJH 处理一个节点：依次过各道出口，都不命中才真跑
    QSet<QString> regionAncestors(const QString& strX, const QStringList& lstMem) const;  // 20261031 ZJH 区内某节点在区内的全部祖先
    void inheritOnMain(const QString& strName);                    // 20261031 ZJH 区内节点在主表上的基准接力
    NodeOutcome runRegion(int nFirst, const InstanceRegion& reg);  // 20261031 ZJH 整块处理一个合法的逐个检测区

    // ---- 20260929 ZJH 规范审查 P2-a：processNode 的各段（顺序见 processNode）----
    void resolveNode(NodeCtx& n) const;                        // 前驱、第一个活的前驱、类型、不适用
    // ---- 20261011 ZJH Q2d：按边取活（默认支与普通边判据不同）----
    bool isElseEdge(const QString& strPred, const QString& strNode) const;     // strPred → strNode 是不是默认支
    bool edgeLive(const QString& strPred, const QString& strNode) const;       // 这条边这一件活不活
    QString deadCauseVia(const QString& strPred, const QString& strNode) const;   // 经这条边不活的原因（给界面）
    bool dominatorClosed(const QString& strDom, QString* pCause) const;        // 输出节点的这个支配点这一件关没关（真节点 / 门的出口点）
    bool exitDisabledOrOther(NodeCtx& n, NodeOutcome& oc);     // 停用 / 单跑时的别的节点
    bool exitDead(NodeCtx& n, NodeOutcome& oc);                // 不适用（条件没放行的那一支）
    bool exitNoInstance(NodeCtx& n, NodeOutcome& oc);          // 没有可测（逐个检测的源这一件没跑成 / 一个都没找到）
    bool exitStopped(NodeCtx& n, NodeOutcome& oc);             // 停机
    bool exitDeadline(NodeCtx& n, NodeOutcome& oc);            // 工位截止已过
    bool exitGateSourceNotRun(NodeCtx& n, NodeOutcome& oc);    // 条件的条件源这一件没跑成 / 没运行
    void runAndRecord(NodeCtx& n, NodeOutcome& oc);            // 真跑、记报告、刷新基准与开关

    // ---- 20260929 ZJH 规范审查 P2-a：runRegion 的各段（原注释 ①～⑥）----
    RegionPlan planRegion(const InstanceRegion& reg);                                       // ①② 顺带把找到几个写进源的报告
    NodeOutcome runRegionNoInstance(int nFirst, const InstanceRegion& reg, const RegionPlan& plan);   // ③
    void runInstances(int nFirst, const InstanceRegion& reg, const RegionPlan& plan, abi::ResultTable* pT0, RegionRun& rr);   // ④
    NodeOutcome abortRegion(const InstanceRegion& reg, const RegionPlan& plan, const RegionRun& rr);  // ⑤
    // 20261031 ZJH 第六步：写回主表、合并报告、成员收尾
    NodeOutcome writeBackRegion(int nFirst, const InstanceRegion& reg, const RegionPlan& plan, abi::ResultTable* pT0,
                                const RegionRun& rr);                                       // ⑥

    // ---- 输入（调用方持有，本轮期间不变）----
    FlowInstance&                                   m_inst;           // 本工位的流程实例
    abi::RunContext&                                m_rc;             // 运行上下文（逐个跑时 pTable 会被临时换成隔离表）
    const QString&                                  m_strStopAfter;   // 「运行到此」的节点（空 = 整条）
    const QString&                                  m_strOnly;        // 「单个节点运行」的节点（空 = 整条）
    const std::function<void(const QString&)>&      m_fnNodeStart;    // 真跑一个节点之前的回调（本地试跑标通信节点名）
    const InstanceRunOpts&                          m_instOpts;       // 逐个检测的试跑选项

    // ---- 一轮的状态 ----
    RunReport m_rep;           // 本轮报告
    const qint64 m_nStart;     // 本轮开始时刻（微秒）
    bool m_bAllOk = true;      // 到目前为止没有节点失败 / 超时
    // 20260909 ZJH T2 P1 Task 2：节点看到的基准 = 首前驱链上最近一个发过 base 的节点的 base，不再只查直接
    // 前驱这一跳（现场典型链「形状匹配→卡尺→浓淡」，卡尺不发 base，浓淡以前查一跳只能拿到单位矩阵）。
    // m_mapEffBase 是引擎内部按拓扑序累积的「有效基准」缓存，只用来传递，不写回结果表——谁的 base 谁自己发，
    // 透传节点的 <name>.base 键依旧不存在（下面 TestFlowEngine 的 hasFrameMat 断言钉住这一点）
    // 20260928 ZJH ⑤b R4：值带发出者（EffBase），逐个检测按发出者换成第 i 个的位姿
    QHash<QString, EffBase> m_mapEffBase;
    bool m_bRegions = false;                // 有没有启用了「逐个检测」的匹配
    InstanceRegions m_regions;              // 逐个检测区
    QStringList m_lstRun;                   // 执行顺序（见 prepareRegions）
    QHash<QString, QString> m_mapBroken;    // 区不合法的源 → 它跑成了也要记的配置错（R2：每件一行红）
    bool m_bOnlyMode = false;               // 单跑模式（m_strOnly 命中）
    QSet<QString> m_setDead;                       // 本件不适用的节点（条件没放行的那一支）
    QHash<QString, QString> m_mapDeadCause;        // 不适用的节点 → 给界面的原因（追到的第一个关着的门）
    QSet<QString> m_setClosedGate;                 // 关着的门：跑了没放行 / 跑出错 / 被停用（R3：停用的门 = 关门）
    QSet<QString> m_setOpenGate;                   // 20261011 ZJH Q2d：放行的门（跑了、Ok、条件成立）——它的默认支这一件不活
    QHash<QString, QString> m_mapGateCause;        // 关着的门 → 它下游节点的原因
    QHash<QString, abi::ToolStatus> m_mapStatus;   // 已处理节点本轮的状态（跑条件之前查它的条件源，R6）
    QHash<QString, GateGroup> m_mapGroups;   // 条件源 → 组
    QHash<QString, QString> m_mapGroupOf;    // 条件节点 → 它所在组的条件源
    int m_nLastJudge = -1;                   // 拓扑序里最后一个判定的下标（20260928 ZJH ⑤b：下标按执行顺序 m_lstRun）
    int m_nJudgeCounted = 0;      // 本件计入的判定（单跑时跳过的不算）
    int m_nJudgeLive = 0;         // 其中真跑了的
    QString m_strLastDeadJudge;   // 最后一个不适用的判定（J3 的 ok=false 写在它身上）
};

// 20260929 ZJH 规范审查 P2-a：开始时刻在构造时取——原函数第一件事就是取它，区的计算耗时也算进本轮
FlowRun::FlowRun(FlowInstance& inst, abi::RunContext& rc, const QString& strStopAfter, const QString& strOnly,
                 const std::function<void(const QString&)>& fnNodeStart, const InstanceRunOpts& instOpts)
    : m_inst(inst), m_rc(rc), m_strStopAfter(strStopAfter), m_strOnly(strOnly), m_fnNodeStart(fnNodeStart),
      m_instOpts(instOpts), m_nStart(foundation::nowUs()) {}

// 20261031 ZJH 跑完整轮：先做准备，再按执行顺序逐个处理，最后汇总报告
RunReport FlowRun::execute() {
    prepareRegions();    // ⑤b 逐个检测区
    seedOnlyMode();      // ④ 条件跳过：本轮状态
    buildGateGroups();   // ④ 落空 / J3 的分组
    for (int i = 0; i < m_lstRun.size(); ++i) {  // 20261031 ZJH 按执行顺序逐个处理
        // 20260929 ZJH 规范审查 P2-a：用 at() 取——m_lstRun 是非 const 成员，[] 会走非 const 重载、白白分离一次隐式共享
        const QString& strName = m_lstRun.at(i);
        // 20260928 ZJH ⑤b：走到合法区的第一个成员——整块处理，跳过区内其余成员。单跑的目标不在这个区里时区内照今天逐节点处理（都是「沿用上次」）
        if (m_bRegions) {
            const auto itReg = m_regions.mapRegionOf.constFind(strName);  // 20261031 ZJH 这个节点属于哪个合法区
            const InstanceRegion* pReg = itReg != m_regions.mapRegionOf.cend() ? m_regions.regionOf(itReg.value()) : nullptr;  // 20261031 ZJH 找到它所在区，不在区里为空
            // 20261031 ZJH 区的第一个成员，且整条跑或单跑目标在这个区里：整块处理
            if (pReg && !pReg->lstMembers.isEmpty() && pReg->lstMembers.first() == strName && (!m_bOnlyMode || pReg->lstMembers.contains(m_strOnly))) {
                const NodeOutcome oc = runRegion(i, *pReg);           // 20261031 ZJH 整块处理这个区
                if (oc.bAbort) { m_rep.bAborted = true; break; }      // 20261031 ZJH 撞到停止：整轮中止
                if (oc.bStop) break;  // 20261031 ZJH 到点收尾：不再往后
                i += static_cast<int>(pReg->lstMembers.size()) - 1;   // 区内其余成员已处理
                continue;
            }
        }
        NodeOpts opt;  // 20261031 ZJH 区外节点的处理选项
        opt.strRegionBroken = m_mapBroken.value(strName);   // 区不合法的源：跑成了也记配置错（R2）
        const NodeOutcome oc = processNode(i, strName, m_mapEffBase, opt);  // 20261031 ZJH 按单节点规则处理
        if (oc.bAbort) { m_rep.bAborted = true; break; }                    // 20261031 ZJH 撞到停止：整轮中止
        if (oc.bStop) break;  // 20261031 ZJH 到点收尾：不再往后
    }
    m_rep.nTotalUs = foundation::nowUs() - m_nStart;                        // 20261031 ZJH 整轮耗时
    m_rep.bOk = m_bAllOk && !m_rep.bAborted;  // 20261031 ZJH 全部正常且没被中止才算全部 Ok
    return m_rep;   // 返回本轮报告（拷贝；本对象随即销毁）
}

// 20261031 ZJH 准备逐个检测区与执行顺序，并记下不合法区要报的配置错
void FlowRun::prepareRegions() {
    // ---- 20260928 ZJH ⑤b 逐个检测区：每轮按 m_inst.flow 现算（Ruling ⑤b-b：勾选停用绕过 applyParams 也能跟上），没有开逐个检测的匹配就不算 ----
    m_bRegions = anyPerInstanceSource(m_inst.flow);
    if (m_bRegions) m_regions = computeInstanceRegions(m_inst.flow, m_inst.order, engineTypeInfo(m_inst));  // 20261031 ZJH 有源才算区
    // 执行顺序：每个合法区收缩成一点后的拓扑序（区内节点连续）；没有合法区时与 m_inst.order 逐字相同
    // 20260929 ZJH 规范审查 P2-a：原是指向二者之一的引用，改成成员后存一份拷贝（隐式共享，不复制数据）
    m_lstRun = m_bRegions ? m_regions.lstOrder : m_inst.order;
    for (const InstanceRegion& reg : m_regions.vecRegions) {  // 20261031 ZJH 逐个区看合不合法
        // 20261031 ZJH 不合法的源：跑成了也要记这句配置错
        if (!reg.bValid) m_mapBroken.insert(reg.strSource, QStringLiteral("逐个检测没生效：%1（见节点体检）").arg(reg.strFirstError));
    }
}

// 20261031 ZJH 单跑模式：从上一轮表里的分支标记播种不适用集合
void FlowRun::seedOnlyMode() {
    // ---- 20260927 ZJH ④ 条件跳过：本轮状态（设计 docs/superpowers/specs/2026-09-27-quartz-conditional-skip-design.md 修订 v2）----
    // 单跑模式（m_strOnly 命中）**不算分支**：只从上一轮表里的 branch 标记播种不适用集合，规则与整条跑同一套（R4）
    m_bOnlyMode = !m_strOnly.isEmpty() && m_inst.tools.count(m_strOnly) > 0;
    if (m_bOnlyMode && m_rc.pTable) {  // 20261031 ZJH 单跑且有上一轮的表才播种
        for (const QString& strNodeName : m_inst.order) {  // 20261031 ZJH 按拓扑序看每个节点
            // 20260928 ZJH ⑤b R6：只认 branch 标记——noinstance（逐个检测的源上一轮一个都没有）不是分支没走，播种进来会让单跑记成「不适用」
            if (abi::skipMarkerOf(*m_rc.pTable, strNodeName) != QLatin1String(abi::kSkipBranch)) continue;
            m_setDead.insert(strNodeName);                 // 20261031 ZJH 上一轮这一支没走：进不适用集合
            // 20261031 ZJH 原因提示换一张走这一支的图
            m_mapDeadCause.insert(strNodeName, QStringLiteral("不适用：上一轮整条跑时这一支没走——这张图走的是别的支，换一张走这一支的图再调"));
        }
    }
}

// 20261031 ZJH 建条件的落空分组，并找最后一个判定的下标
void FlowRun::buildGateGroups() {
    for (int j = 0; j < m_lstRun.size(); ++j) {        // 20261031 ZJH 按执行顺序扫一遍
        const QString& strNodeName = m_lstRun.at(j);   // 20260929 ZJH at()：同 execute 里的理由
        const auto itT = m_inst.tools.find(strNodeName);  // 20261031 ZJH 这个节点的算子实例
        if (itT == m_inst.tools.end() || !itT->second) continue;  // 20261031 ZJH 没有实例：跳过
        const QString strT = itT->second->typeName();             // 20261031 ZJH 算子类型名
        if (strT == QLatin1String(kJudgeType)) m_nLastJudge = j;  // 20261031 ZJH 判定：记下下标，留下的是最后一个
        if (strT != QLatin1String(kConditionType)) continue;      // 20261031 ZJH 不是条件：不进分组
        const FlowNode* pGateNode = m_inst.flow.node(strNodeName);  // 20261031 ZJH 条件节点的定义
        if (!pGateNode || !gateUsesSource(pGateNode->params.value(QStringLiteral("op")).toString())) continue;   // 「总是执行」不进分组
        // 20260928 ZJH ④ 终审复查 R1（Ruling ④-o）：停用的条件**不进分组**——它只关自己那一支，不算「求过值」。
        // 原先按「关门」计进组：它若在没走的外层支里、或条件源被停用，照样被算成求过值，每件补一条假落空；
        // 停用的孤门则每件 NG，与画布「那一支不跑」的提示相反。同组有真跑且按值关门的组员时照样落空（写在真跑的那个上）
        if (!pGateNode->bEnabled) continue;
        const QString strSourceKey = pGateNode->params.value(QStringLiteral("source")).toString().trimmed();  // 20261031 ZJH 条件源，作为分组键
        if (strSourceKey.isEmpty()) continue;   // 没填条件源：跑起来报配置错，不进分组
        GateGroup& g = m_mapGroups[strSourceKey];                        // 20261031 ZJH 取或建这一组
        g.strLastMember = strNodeName;          // 按拓扑序覆盖，留下的就是最后一个
        if (m_inst.elseGates.contains(strNodeName)) g.bHasElse = true;   // 20261011 ZJH Q2d：组员连出过默认支
        // 20261031 ZJH 有一个组员没勾「落空也算合格」：整组不豁免落空
        if (!pGateNode->params.value(QStringLiteral("allowNone")).toBool()) g.bAllAllowNone = false;
        m_mapGroupOf.insert(strNodeName, strSourceKey);                  // 20261031 ZJH 记下条件节点所在的组
    }
}

// 20260927 ZJH ④ 每个节点处理完（无论跑、停用、不适用、截止）都调一次：到了组的最后一个就判落空（R7），
// 到了最后一个判定就判 J3。单跑不判（那一轮只跑一个节点）；只在「此前没有别的 NG」时补
void FlowRun::afterNode(int nIndex, const QString& strNodeName) {
    if (m_bOnlyMode || !m_rc.pTable) return;  // 20261031 ZJH 单跑或没有结果表：不判
    const auto itGroupKey = m_mapGroupOf.constFind(strNodeName);  // 20261031 ZJH 这个节点所在的条件组
    if (itGroupKey != m_mapGroupOf.cend()) {                      // 20261031 ZJH 是条件组员
        const GateGroup& g = m_mapGroups[itGroupKey.value()];     // 20261031 ZJH 它的组
        // 20261031 ZJH 组的最后一个、求过值、一个都没放行也没出错、没豁免、此前没别的 NG：判落空
        if (g.strLastMember == strNodeName && g.nEvaluated >= 1 && g.nOpen == 0 && g.nError == 0
            && !g.bAllAllowNone && !g.bHasElse && !g.strLastEvaluated.isEmpty() && !anyNgSoFar(m_bAllOk, *m_rc.pTable)) {
            m_rc.pTable->setScalar(g.strLastEvaluated, QLatin1String(abi::kFieldOk), {false});  // 20261031 ZJH 在最后一个求过值的组员上写不合格
            // 20261031 ZJH 说明落空：读到了什么、没有对应分支
            setReportErr(m_rep, g.strLastEvaluated,
                         QStringLiteral("落空：「%1」读到「%2」，没有对应的分支——这一件一项都没检，判不合格")
                             .arg(itGroupKey.value(), g.strValueText.isEmpty() ? QStringLiteral("（空）") : g.strValueText));
        }
    }
    // 20261031 ZJH 最后一个判定、一个判定都没真跑、此前没别的 NG：在最后一个不适用的判定上判不合格
    if (nIndex == m_nLastJudge && m_nJudgeCounted >= 1 && m_nJudgeLive == 0 && !m_strLastDeadJudge.isEmpty() && !anyNgSoFar(m_bAllOk, *m_rc.pTable)) {
        m_rc.pTable->setScalar(m_strLastDeadJudge, QLatin1String(abi::kFieldOk), {false});  // 20261031 ZJH 写不合格
        setReportErr(m_rep, m_strLastDeadJudge, QStringLiteral("不适用——本件一个判定都没参与，判不合格"));    // 20261031 ZJH 说明为什么判不合格
    }
}

// 20260928 ZJH ⑤b：非 Ok 节点的节流日志（原在循环体里；区内节点按合并后的状态每节点每轮记一次，R3——逐个记会让 noteOk 删条目、每帧刷屏）
void FlowRun::logStatus(const QString& strName, const NodeReport& nr) {
    if (nr.status != abi::ToolStatus::Ok) {  // 20261031 ZJH 非 Ok：按节流规则记警告
        // 20260903 ZJH 节流（S0-b3 遗留 6）：判定类非 Ok 是正常业务结果，NG 批次不能每帧刷一条 Warn 把真告警淹掉。
        // 同节点同状态 5 s 内只记一条，状态变化立即记，期间略过的条数带在文案里
        int nSuppressed = 0;
        if (m_inst.throttle.shouldLog(strName, static_cast<int>(nr.status), foundation::nowUs(), &nSuppressed)) {  // 20261031 ZJH 节流器放行这一条才记
            // 20261031 ZJH 记警告：工位、轮次、节点、状态、原因与略过条数
            QZ_LOGW("FlowEngine", QStringLiteral("%1/%2 node %3 %4: %5（期间略过 %6 条）").arg(m_rc.strStation).arg(m_rc.nRunSeq).arg(strName, QLatin1String(abi::toolStatusName(nr.status)), nr.strErr).arg(nSuppressed));
        }
    } else {  // 20261031 ZJH Ok：坏过的话报一次恢复
        int nSuppressed = 0;  // 20261031 ZJH 坏的期间被压住的条数
        // 20261031 ZJH 之前坏过：记一条恢复日志
        if (m_inst.throttle.noteOk(strName, &nSuppressed)) QZ_LOGI("FlowEngine", QStringLiteral("%1/%2 node %3 恢复 Ok（期间略过 %4 条）").arg(m_rc.strStation).arg(m_rc.nRunSeq).arg(strName).arg(nSuppressed));
    }
}

// 20260928 ZJH ⑤b R3：原主循环体原样抽成函数，区内外同一份代码、不复制判据。mapBase 是本节点用的有效基准表（区外 = 主表，逐个 = 第 i 个的副本）；
// m_rc.pTable 由调用方换（逐个 = 第 i 个的隔离表）。原来的 continue / break 改成返回（bStop / bAbort 由调用方收尾）
// 20260929 ZJH 规范审查 P2-a：函数体按原有的几道早退出口拆成下面几个函数。出口的先后就是原函数里 if … return 的先后，
// 不能调换——停用 / 只跑别的 > 不适用 > 没有可测 > 停止 > 截止 > 条件源没跑成，都不命中才真跑
FlowRun::NodeOutcome FlowRun::processNode(int i, const QString& strName, QHash<QString, EffBase>& mapBase, const NodeOpts& opt) {
    NodeOutcome oc;                        // 20261031 ZJH 这个节点的处理结果
    oc.nr.strName = strName;               // 20261031 ZJH 报告里的节点名
    NodeCtx n(i, strName, mapBase, opt);   // 这个节点的上下文
    resolveNode(n);                        // 前驱、第一个活的前驱、类型、不适用
    if (exitDisabledOrOther(n, oc)) return oc;  // 20261031 ZJH 停用，或单跑时不是目标
    if (exitDead(n, oc)) return oc;             // 20261031 ZJH 本件不适用
    if (exitNoInstance(n, oc)) return oc;       // 20261031 ZJH 逐个检测没有可测
    if (exitStopped(n, oc)) return oc;          // 20261031 ZJH 已停机
    if (exitDeadline(n, oc)) return oc;         // 20261031 ZJH 截止已过
    if (exitGateSourceNotRun(n, oc)) return oc;  // 20261031 ZJH 条件源没跑成
    runAndRecord(n, oc);                        // 20261031 ZJH 都不命中：真跑并记录
    return oc;   // 返回这个节点的报告与收尾标志
}

// 20261031 ZJH 算出这个节点的前驱、第一个活的前驱、类型与是否不适用
void FlowRun::resolveNode(NodeCtx& n) const {
    const QString& strName = n.strName;   // 节点名
    // 20260909 ZJH T2 P1 Task 2：首前驱名字提到这里算一次，「停止」「截止」「正常运行」三条分支共用。
    // 这里在 try 外面没有 catch 兜底，改用 find 不用 at()——找不到就当没有前驱（静默），不在没人接得住
    // 异常的地方抛出（下面 try 块里 tools.at() 那条 M5 注释讲的是同一个道理，那处没动，这处是新挪出来的）
    const auto itPreds = m_inst.preds.find(strName);
    n.lstPreds = itPreds != m_inst.preds.end() ? itPreds->second : QStringList();   // 20260927 ZJH ④：不适用判定要看全部前驱
    n.strFirstPred = n.lstPreds.isEmpty() ? QString() : n.lstPreds.first();         // 20261031 ZJH 首前驱，没有前驱为空
    // 20260927 ZJH ④ R5（引擎评审）：图的转发、基准的继承、跑时取基准，三处一律取**第一个没被判不适用的前驱**——
    // if / else 汇合时首前驱可能在没走的那支里，按首前驱会经死链拿到门之前的基准，在错的坐标系里量。
    // 前驱全都不适用时退回首前驱（只有这个节点自己也不适用时才会发生）；不适用集合为空时与原来逐字相同（停用的节点不在集合里）
    // 20260928 ZJH ④ 终审复查 R1：**关着的门也跳过**。门本身跑了（不在不适用集合里），关的是它后面那一支；
    // 门直连汇合、连线顺序又是 [关着的门, 走了的支] 时，原先取到关着的门，基准是它从门前继承来的，卡尺在模板原位静默地量
    n.strFirstLive = n.strFirstPred;
    for (const QString& strPred : n.lstPreds) {  // 20261031 ZJH 找第一个活的前驱
        if (edgeLive(strPred, strName)) { n.strFirstLive = strPred; break; }   // 20261011 ZJH Q2d：按边判（默认支在门放行时不活）
    }
    // 20260927 ZJH ④：这个节点的算子类型（判定 / 条件要特殊对待）
    const auto itTool = m_inst.tools.find(strName);
    // 20261031 ZJH 这个节点的算子类型，没有实例为空
    n.strType = (itTool != m_inst.tools.end() && itTool->second) ? itTool->second->typeName() : QString();
    n.bJudge = n.strType == QLatin1String(kJudgeType);  // 20261031 ZJH 是不是判定
    n.bGate = n.strType == QLatin1String(kConditionType);  // 20261031 ZJH 是不是条件
    // 20260927 ZJH ④ 不适用？整条跑：有前驱、且每个前驱要么不适用、要么是关着的门（OR 汇合：任一前驱走了就跑）。
    // 单跑：只看播种的标记（上一轮整条跑的结论）。「运行到此」的目标不强制执行（R4）——强制会让它读没走的上游
    if (m_bOnlyMode) {
        n.bDead = m_setDead.contains(strName);  // 20261031 ZJH 单跑：只看播种的标记
        n.strDeadCause = m_mapDeadCause.value(strName);  // 20261031 ZJH 对应的原因
    } else if (!n.lstPreds.isEmpty()) {                  // 20261031 ZJH 整条跑且有前驱
        n.bDead = true;        // 20261031 ZJH 先假设不适用，有一个活的前驱就翻回来
        for (const QString& strPred : n.lstPreds) {      // 20261031 ZJH 逐个前驱看边活不活
            if (!edgeLive(strPred, strName)) continue;   // 20261011 ZJH Q2d：按边判
            n.bDead = false;   // 有一个前驱走了：跑
            break;
        }
        if (n.bDead) n.strDeadCause = deadCauseVia(n.strFirstPred, strName);   // 20261011 ZJH Q2d：原因也按边说
        // 20260928 ZJH ④ 终审复查 R1（Ruling ④-p）：输出节点前驱全不适用时，再看有没有**支配它**的节点不适用 / 是关着的门。
        // 没有 = 它汇合在所有分支之后（落空、J3、条件源失败时各支全关）：照跑，本件的 NG 才送得出去、PLC 握手不丢；
        // 有 = 分支里的输出，这一件本就不该写，照旧不适用
        if (n.bDead && isOutputType(n.strType)) {
            n.bDead = false;        // 20261031 ZJH 先当它适用
            for (const QString& strDom : m_inst.outputDominators.value(strName)) {  // 20261031 ZJH 逐个严格支配点
                QString strCause;   // 20261011 ZJH Q2d：真节点看不适用，门的出口点看门开关（见 dominatorClosed）
                if (!dominatorClosed(strDom, &strCause)) continue;                  // 20261031 ZJH 这个支配点没关：看下一个
                n.bDead = true;     // 20261031 ZJH 被关着的支配点挡住：不适用
                n.strDeadCause = strCause;  // 20261031 ZJH 原因取那个支配点的
                break;
            }
        }
    }
}

// 20261031 ZJH 这条连线是不是默认支
bool FlowRun::isElseEdge(const QString& strPred, const QString& strNode) const {
    const auto it = m_inst.elsePreds.constFind(strNode);   // 20261011 ZJH 这个节点经默认支连来的门
    return it != m_inst.elsePreds.cend() && it->contains(strPred);  // 20261031 ZJH 有记录且包含这个前驱才是默认支
}

// 20261031 ZJH 这条连线这一件活不活：前驱不适用都不活，默认支看门放没放行，普通边看门关没关
bool FlowRun::edgeLive(const QString& strPred, const QString& strNode) const {
    if (m_setDead.contains(strPred)) return false;                                  // 20261011 ZJH 前驱不适用：它连出去的边都不活
    if (isElseEdge(strPred, strNode)) return !m_setOpenGate.contains(strPred);       // 20261011 ZJH 默认支：门放行时不活（关着 / 出错 / 停用 / 超时都活）
    return !m_setClosedGate.contains(strPred);                                      // 20261011 ZJH 普通边：门关着时不活（原判据）
}

// 20261031 ZJH 经这条边不活的原因（给界面看）
QString FlowRun::deadCauseVia(const QString& strPred, const QString& strNode) const {
    if (isElseEdge(strPred, strNode)) {  // 20261031 ZJH 默认支
        // 20261011 ZJH 默认支：门放行 = 这一支不走；否则是门自己不适用（沿用它的原因）
        if (m_setOpenGate.contains(strPred)) return QStringLiteral("不适用：条件「%1」成立，默认支不走").arg(strPred);
        return m_mapDeadCause.value(strPred);  // 20261031 ZJH 门本身不适用：沿用它的原因
    }
    // 20261011 ZJH 普通边：原判据原措辞（关着的门优先——停用的门落在没走的支里时两个集合都有它，原来就报「已停用」）
    return m_setClosedGate.contains(strPred) ? m_mapGateCause.value(strPred) : m_mapDeadCause.value(strPred);
}

// 20261031 ZJH 输出节点的一个支配点这一件关没关，关了回写原因
bool FlowRun::dominatorClosed(const QString& strDom, QString* pCause) const {
    QString strGate;      // 20261011 ZJH 出口点所属的门
    bool bElse = false;   // 20261011 ZJH 是默认支的出口点
    if (!parseGateExitPoint(strDom, &strGate, &bElse)) {  // 20261031 ZJH 不是门的出口点：是真节点
        // 20261011 ZJH 真节点只在不适用时算关：门本体「关着」关的是它的条件支，由「门·条件」这个点管；if / else 汇合后的输出不受门开关影响
        if (!m_setDead.contains(strDom)) return false;
        *pCause = m_setClosedGate.contains(strDom) ? m_mapGateCause.value(strDom) : m_mapDeadCause.value(strDom);   // 原措辞优先级
        return true;  // 20261031 ZJH 真节点不适用：算关
    }
    if (bElse ? !m_setOpenGate.contains(strGate) : !m_setClosedGate.contains(strGate)) return false;                // 20261031 ZJH 默认支看门放行，条件支看门关着，不满足就没关
    // 20261031 ZJH 默认支说条件成立不走，条件支用门的关门原因
    *pCause = bElse ? QStringLiteral("不适用：条件「%1」成立，默认支不走").arg(strGate) : m_mapGateCause.value(strGate);
    return true;  // 20261031 ZJH 关了
}

// 20261031 ZJH 出口一：节点被停用，或单跑时它不是目标——记跳过、转发图、接力基准
bool FlowRun::exitDisabledOrOther(NodeCtx& n, NodeOutcome& oc) {
    const QString& strName = n.strName;   // 节点名
    const NodeOpts& opt = n.opt;          // 单节点处理的选项
    NodeReport& nr = oc.nr;               // 这个节点的报告
    // 20260918 ZJH 用户 09-18 节点勾选：停用的节点整个跳过。排在停止/截止两道闸**之前**——
    // 用户勾掉它就是"这一格不参与"，连"要不要因为超预算而记一条 Timeout"都不该轮到它。
    // 三件事必须做全：① 记一条 Skipped（下游判定要看得见"这个节点这一轮没有结论"，静默消失会让
    // 判定算子的 lstMissing 报一句没头没脑的缺字段）；② m_bAllOk **不置假**（这是用户的处置，不是故障）；
    // ③ 出图节点要把输入图原样转发成自己的输出图——现场把「预处理」勾掉时，下游的 imageFrom 仍写着
    // 「预处理.image」，不转发的话下游全部报"没有输入图"，等于勾掉一个节点就废掉半条流程
    // 20260918 ZJH 用户 09-18「单个节点运行」：m_strOnly 命中时，**别的节点**全部按跳过处理。与"停用"走同一条
    // 出口（同样记 Skipped、同样转发图、同样继承基准），差别只在错误文案——用户要能一眼看出"这一轮我只跑了
    // 那一个"，而不是以为这些节点被自己勾掉了。图转发在这里同样重要：只跑「找圆」时，它的 imageFrom 指着
    // 「预处理.image」，而预处理这一轮没跑——上一轮的表里有那张图，转发那一步会原样留着它（hasImage 为真时
    // 不覆盖），所以找圆读到的是上一次预处理的输出，正是"上游用缓存"该有的样子
    // 20260928 ZJH ⑤b R14：单跑时区内目标的祖先强制跑（bForceRun）——它们的结果是逐个的、不在主表里，不重跑目标就读不到这一个的上游
    const bool bOnlyOther = !opt.bForceRun && !m_strOnly.isEmpty() && strName != m_strOnly && m_inst.tools.count(m_strOnly) > 0;
    const vision::FlowNode* pDefNode = m_inst.flow.node(strName);           // 20261031 ZJH 流程定义里的这个节点
    if (!(bOnlyOther || (pDefNode && !pDefNode->bEnabled))) return false;   // 20260929 ZJH 规范审查 P2-a：不命中，交给下一道出口
    nr.status = abi::ToolStatus::Skipped;  // 20261031 ZJH 记跳过
    nr.skipReason = bOnlyOther ? SkipReason::OnlyOther : SkipReason::Disabled;   // 20260927 ZJH ④：界面按它措辞，不再猜错误串
    // 20261031 ZJH 单跑写「本轮只跑谁」，停用写「已停用」
    nr.strErr = bOnlyOther ? QCoreApplication::translate("FlowEngine", "本轮只跑「%1」，未运行").arg(m_strOnly)
                           : QCoreApplication::translate("FlowEngine", "已停用（未运行）");
    // 20260927 ZJH ④ J1（用户 09-27 裁定「手动停用的判定判 NG」）：停用的判定节点**由引擎写 ok=false** 进结果表，
    // 不只在显示包里判——发送结果的 {result}、别的判定扫 .ok 键，都在流程运行中读表（SendResultParams.cpp 的 {result}），
    // 只在显示包判会让屏幕记 NG、上位机收 OK。单跑时跳过的不算（那一轮本就只跑别的节点，表是上一轮的）
    if (!bOnlyOther && m_rc.pTable && n.bJudge) {
        m_rc.pTable->setScalar(strName, QLatin1String(abi::kFieldOk), {false});  // 20261031 ZJH 停用的判定由引擎写不合格
        nr.strErr = QCoreApplication::translate("FlowEngine", "判定已停用——停用判定时工位每件判不合格");  // 20261031 ZJH 换成说明停用判定的后果
    }
    if (!opt.bInstance) {  // 20261031 ZJH 区外节点才直接进报告
        m_rep.nodes.push_back(nr);                // 20261031 ZJH 记进本轮报告
        m_mapStatus.insert(strName, nr.status);   // 20260927 ZJH ④：条件查源节点时看得到「被跳过」
    }
    if (!bOnlyOther) {   // 20261031 ZJH 真停用（不是单跑跳过）
        // 20260927 ZJH ④ R3（产品评审）：停用的条件节点 = 关门——勾掉「反面」本意是不测反面，当透明会让正面件也跑反面测量
        if (n.bGate) {   // 20260928 ZJH ④-o：停用的条件只关门，不进落空分组（分组时已排除），这里不计数
            m_setClosedGate.insert(strName);  // 20261031 ZJH 停用的条件算关门
            m_mapGateCause.insert(strName, QStringLiteral("不适用：条件「%1」已停用").arg(strName));  // 20261031 ZJH 记下关门原因，给下游用
        }
        // 20260927 ZJH ④：停用的节点若同时处在没走的支里，照样进不适用集合——传播不能断在它这里
        if (n.bDead) {
            m_setDead.insert(strName);     // 20261031 ZJH 也进不适用集合
            m_mapDeadCause.insert(strName, n.strDeadCause);  // 20261031 ZJH 记下不适用原因
        }
        if (n.bJudge) ++m_nJudgeCounted;   // 20260927 ZJH ④ J3：停用的判定计入、不算活（它已按 J1 写了 ok=false）
    }
    forwardImageOfSkipped(m_inst, m_rc, strName, n.strFirstLive);   // 20260927 ZJH ④ R5：取第一个没被判不适用的前驱
    // 20260925 ZJH A3a（阿丘对照时挖出，界面线改动、引擎线文件——见 HANDOFF 跨线说明）：
    // **单节点运行时，上游的基准用它上一轮发的**。原先两种跳过一律只做 inheritFromFirstPred：
    // 「图像源 → 形状匹配 → 卡尺」单跑卡尺，形状匹配被跳过，卡尺拿到单位矩阵，ROI 回到模板原位去量——
    // 节点设置窗口「改参 0.3 s 后自动单跑」走的正是这条路，调卡尺时看到的结果是在错的位置上量出来的。
    // 「上游用缓存」本就是单节点运行的语义（上面 forwardImageOfSkipped 对图也是这么做的：表里已有就不覆盖）。
    // **只对 bOnlyOther 这么做**：停用的节点这一轮根本不参与，表里残留的 base 可能早就过时了
    //（勾掉之后件换了、位置变了），拿它当下游基准等于在一个没人检查的坐标系里量——宁可继承首前驱
    const QString strBaseKey = abi::ResultTable::keyOf(strName, QLatin1String(abi::kFieldBase));
    if (bOnlyOther && m_rc.pTable && m_rc.pTable->hasFrameMat(strBaseKey)) {              // 20261031 ZJH 单跑且上一轮它自己发过基准
        n.mapBase.insert(strName, EffBase{m_rc.pTable->frameMat(strBaseKey), strName});   // 20260928 ZJH ⑤b：上一轮自己发的，发出者是自己
    } else {                        // 20261031 ZJH 停用或上一轮没发基准
        n.inheritFromFirstLive();   // 基准链不能断在它这里：它没发 base，把首前驱的接力传下去（④ 起取第一个没被判不适用的）
    }
    if (!opt.bInstance) afterNode(n.nIndex, strName);   // 20260927 ZJH ④：落空 / J3 的「最后一个」可能就是它
    oc.bStop = !m_strStopAfter.isEmpty() && strName == m_strStopAfter;  // 20261031 ZJH 正好是运行到此的节点：收尾
    return true;   // 已处理
}

// 20261031 ZJH 出口二：本件不适用（条件没放行的那一支）
bool FlowRun::exitDead(NodeCtx& n, NodeOutcome& oc) {
    // 20260927 ZJH ④ 不适用（条件没放行的那一支）：新出口，形同停用——记 Skipped（原因 Branch）、不算失败、不记日志、
    // 转发图、继承基准；另外往结果表写 <节点>.skipped="branch" 标记，判定据此当它不参与、PLC 写 / 发送结果据此发中性值
    if (!n.bDead) return false;           // 20260929 ZJH 规范审查 P2-a：本件适用，交给下一道出口
    const QString& strName = n.strName;   // 节点名
    NodeReport& nr = oc.nr;               // 这个节点的报告
    nr.status = abi::ToolStatus::Skipped;  // 20261031 ZJH 记跳过
    nr.skipReason = SkipReason::Branch;    // 20261031 ZJH 原因是分支没走
    nr.strErr = n.strDeadCause;            // 20261031 ZJH 说明追到的关门原因
    // 20261031 ZJH 往结果表写分支跳过标记，判定与输出节点据此处理
    if (m_rc.pTable) m_rc.pTable->setScalar(strName, QLatin1String(abi::kFieldSkipped), {QString::fromLatin1(abi::kSkipBranch)});
    if (!n.opt.bInstance) {                // 20261031 ZJH 区外节点才直接进报告
        m_rep.nodes.push_back(nr);         // 20261031 ZJH 记进本轮报告
        m_mapStatus.insert(strName, nr.status);  // 20261031 ZJH 记下本轮状态
    }
    m_setDead.insert(strName);                   // 20261031 ZJH 进不适用集合，下游随之不适用
    m_mapDeadCause.insert(strName, n.strDeadCause);  // 20261031 ZJH 记下不适用原因
    if (n.bJudge) {   // J2：随分支没走的判定不参与；J3 要记住最后一个，必要时在它身上判
        ++m_nJudgeCounted;                       // 20261031 ZJH 计入判定数（不算活）
        m_strLastDeadJudge = strName;            // 20261031 ZJH 记下最后一个不适用的判定
    }
    forwardImageOfSkipped(m_inst, m_rc, strName, n.strFirstLive);  // 20261031 ZJH 把输入图转发成自己的输出图
    n.inheritFromFirstLive();                    // 20261031 ZJH 接力基准
    if (!n.opt.bInstance) afterNode(n.nIndex, strName);            // 20261031 ZJH 区外节点：它若是组或判定的最后一个，就判落空与 J3
    // 单跑的目标本件不适用：记下「换图」提示就收尾
    oc.bStop = (!m_strOnly.isEmpty() && strName == m_strOnly) || (!m_strStopAfter.isEmpty() && strName == m_strStopAfter);
    return true;   // 已处理
}

// 20261031 ZJH 出口三：逐个检测的源这一件没有可测——记跳过，不进不适用集合
bool FlowRun::exitNoInstance(NodeCtx& n, NodeOutcome& oc) {
    // 20260928 ZJH ⑤b R6 没有可测（逐个检测的源这一件没跑成 / 一个都没找到）：记 Skipped（原因 NoInstance）、不算失败、不写 ok 与字段，
    // 不在模板原位量出假 OK 行；写 skipped={"noinstance", 源}（判定据此当它不参与并点名源）。**不进不适用集合**——
    // 汇合后的 PLC 写不会因此被判不适用，本件的 NG 照常送出。优先级：停用 > 不适用 > 没有可测（前两个出口已先判）
    const NodeOpts& opt = n.opt;          // 单节点处理的选项
    if (opt.strNoInstance.isEmpty()) return false;   // 20260929 ZJH 规范审查 P2-a：有可测，交给下一道出口
    const QString& strName = n.strName;   // 节点名
    NodeReport& nr = oc.nr;               // 这个节点的报告
    nr.status = abi::ToolStatus::Skipped;            // 20261031 ZJH 记跳过
    nr.skipReason = SkipReason::NoInstance;          // 20261031 ZJH 原因是没有可测
    nr.strErr = opt.strNoInstance;                   // 20261031 ZJH 说明为什么没有可测
    // 20261031 ZJH 写没有可测标记，并点名源
    if (m_rc.pTable) m_rc.pTable->setScalar(strName, QLatin1String(abi::kFieldSkipped), {QString::fromLatin1(abi::kSkipNoInstance), opt.strSource});
    if (!opt.bInstance) {  // 20261031 ZJH 区外节点才直接进报告
        m_rep.nodes.push_back(nr);                // 20261031 ZJH 记进本轮报告
        m_mapStatus.insert(strName, nr.status);   // 后面的条件读它：R6 源检查照旧（被跳过 = 不判断）
    }
    n.inheritFromFirstLive();                     // 20261031 ZJH 接力基准
    if (!opt.bInstance) afterNode(n.nIndex, strName);  // 20261031 ZJH 区外节点：它若是组或判定的最后一个，就判落空与 J3
    // 20261031 ZJH 到了单跑目标或运行到此的节点：收尾
    oc.bStop = (!m_strOnly.isEmpty() && strName == m_strOnly) || (!m_strStopAfter.isEmpty() && strName == m_strStopAfter);
    return true;   // 已处理
}

// 20261031 ZJH 出口四：停机标志已置——记中止，整轮停
bool FlowRun::exitStopped(NodeCtx& n, NodeOutcome& oc) {
    if (!(m_rc.pStop && m_rc.pStop->load())) return false;   // 20260929 ZJH 规范审查 P2-a：没停机，交给下一道出口
    NodeReport& nr = oc.nr;   // 这个节点的报告
    nr.status = abi::ToolStatus::Aborted;                    // 20261031 ZJH 记中止
    nr.strErr = QCoreApplication::translate("FlowEngine", "已中止（停机）");   // 20260928 ZJH ⑤b P8：原因是给人看的，不露英文（原来是 "stop requested"）
    if (!n.opt.bInstance) m_rep.nodes.push_back(nr);                    // 20261031 ZJH 区外节点才直接进报告
    oc.bAbort = true;   // 调用方置 m_rep.bAborted 并收尾（逐个模式由区块记到中止处）
    return true;        // 已处理
}

// 20261031 ZJH 出口五：工位截止时间已过——不跑，记超时，后面照记
bool FlowRun::exitDeadline(NodeCtx& n, NodeOutcome& oc) {
    if (!(m_rc.nDeadlineUs > 0 && foundation::nowUs() > m_rc.nDeadlineUs)) return false;   // 20260929 ZJH 规范审查 P2-a：没到截止，交给下一道出口
    const QString& strName = n.strName;   // 节点名
    NodeReport& nr = oc.nr;               // 这个节点的报告
    nr.status = abi::ToolStatus::Timeout;   // 20260903 ZJH 截止已过：不跑但记下来，后面每个节点都记，判定算子看得见缺了什么
    nr.strErr = QCoreApplication::translate("FlowEngine", "超时（工位截止时间已过）");   // 20260928 ZJH ⑤b P8：与逐个的合并原因同一句，不露英文（评审 m8）
    if (!n.opt.bInstance) {                       // 20261031 ZJH 区外节点才直接进报告
        m_rep.nodes.push_back(nr);                // 20261031 ZJH 记进本轮报告
        m_mapStatus.insert(strName, nr.status);   // 20260927 ZJH ④
    }
    m_bAllOk = false;  // 20261031 ZJH 本轮不再算全部正常
    // 20260927 ZJH ④：超时的判定算「活的」（本件已因超时 NG，J3 不必再补）；超时的条件**不算关门**——它下游照常记超时，
    // 写成「条件没放行」会让报告与留痕把一次超时说成分支没走（兼容评审）
    if (n.bJudge) { ++m_nJudgeCounted; ++m_nJudgeLive; }
    // 20260909 ZJH T2 P1 Task 2：这个节点没跑、自己发不了 base，但链不能断在它这里——把首前驱的有效
    // 基准接力传下去，后面的节点（哪怕也被跳过）才能继续往下传，保持链不断
    n.inheritFromFirstLive();
    if (!n.opt.bInstance) afterNode(n.nIndex, strName);  // 20261031 ZJH 区外节点：它若是组或判定的最后一个，就判落空与 J3
    // 20260909 ZJH U1-d 终审修复波（I1）：m_strStopAfter 命中判断必须在这里也做一遍，不能只留在循环体
    // 末尾——那里靠 continue 到不了。原来的写法是预算耗尽时一路 continue 到 order 跑完，「运行到此」
    // 会把截断点之后的每个节点都多记一条 Timeout（本该只记到截断点这一个）。命中就 break：这个节点
    // 已经记过 Timeout 了，语义与「正常跑完 m_strStopAfter 后收尾」一致——到点即停，只是这次记录的
    // 状态是 Timeout 而不是 Ok；不命中（含 m_strStopAfter 为空）则照旧 continue，行为不变
    oc.bStop = !m_strStopAfter.isEmpty() && strName == m_strStopAfter;
    return true;   // 已处理
}

// 20261031 ZJH 出口六：条件的条件源这一件没跑成或没运行——条件不跑，这一支不适用
bool FlowRun::exitGateSourceNotRun(NodeCtx& n, NodeOutcome& oc) {
    // 20260928 ZJH ④ 终审复查 R1：R6 挪到停止 / 截止两道闸**之后**。原先排在前面：条件源因截止记了超时，
    // 门与整支却记成「不适用」、写 branch 标记、进记录库的「不适用的节点」——把一次超时说成分支没走（兼容评审要避免的）。
    // 挪后：截止已过时门自己记超时、它后面照常记超时；源自己返回超时（工位截止没到）时仍按 R6 不判断
    // 20260927 ZJH ④ R6（产品评审）：跑条件之前先看它的条件源本轮怎样了。源节点没跑成（失败 / 超时…）或被跳过（停用 / 不适用），
    // 条件不跑、这一支不适用，**不出红行**——源节点自己已经红了（或是有意跳过），条件再报一行「配置错」只会把根因淹掉。
    // 单跑不查：上游是「沿用上次」，状态是 Skipped，但它上一轮的值就在表里
    if (!(n.bGate && !m_bOnlyMode)) return false;   // 20260929 ZJH 规范审查 P2-a：不是条件（或单跑），交给真跑
    const QString& strName = n.strName;   // 节点名
    NodeReport& nr = oc.nr;               // 这个节点的报告
    const FlowNode* pGateNode = m_inst.flow.node(strName);  // 20261031 ZJH 条件节点的定义
    const QString strOp = pGateNode ? pGateNode->params.value(QStringLiteral("op")).toString() : QString();  // 20261031 ZJH 条件的比较方式
    if (gateUsesSource(strOp)) {          // 20261031 ZJH 这种比较方式要读条件源
        const QString strSource = pGateNode->params.value(QStringLiteral("source")).toString().trimmed();    // 20261031 ZJH 条件源，形如「节点.字段」
        const qsizetype nDot = strSource.lastIndexOf(QLatin1Char('.'));   // 20260929 ZJH 「节点.字段」里最后一个点的位置
        const QString strSrcNode = nDot > 0 ? strSource.left(nDot) : QString();  // 20261031 ZJH 条件源所在的节点名
        const auto itSrc = m_mapStatus.constFind(strSrcNode);   // 没处理过（排在后面 / 不存在）：让条件自己去报配置错
        if (itSrc != m_mapStatus.cend() && itSrc.value() != abi::ToolStatus::Ok) {  // 20261031 ZJH 条件源本轮处理过且不是正常
            nr.status = abi::ToolStatus::Skipped;               // 20261031 ZJH 记跳过
            nr.skipReason = SkipReason::Branch;                 // 20261031 ZJH 原因按分支没走
            // 20261031 ZJH 源被跳过说没运行，否则说没跑成并带状态
            nr.strErr = itSrc.value() == abi::ToolStatus::Skipped
                            ? QCoreApplication::translate("FlowEngine", "不适用：条件源「%1」这一件没运行，不判断").arg(strSrcNode)
                            : QCoreApplication::translate("FlowEngine", "不适用：条件源「%1」这一件没跑成（%2），不判断").arg(strSrcNode, QLatin1String(abi::toolStatusName(itSrc.value())));
            // 20261031 ZJH 写分支跳过标记
            if (m_rc.pTable) m_rc.pTable->setScalar(strName, QLatin1String(abi::kFieldSkipped), {QString::fromLatin1(abi::kSkipBranch)});
            if (!n.opt.bInstance) {  // 20261031 ZJH 区外节点才直接进报告
                m_rep.nodes.push_back(nr);        // 20261031 ZJH 记进本轮报告
                m_mapStatus.insert(strName, nr.status);  // 20261031 ZJH 记下本轮状态
            }
            m_setDead.insert(strName);            // 它自己不适用，它后面那一支随之不适用（组员没求值：这一组不补落空）
            m_mapDeadCause.insert(strName, nr.strErr);   // 20261031 ZJH 记下不适用原因
            n.inheritFromFirstLive();                    // 20261031 ZJH 接力基准
            if (!n.opt.bInstance) afterNode(n.nIndex, strName);  // 20261031 ZJH 区外节点：它若是组或判定的最后一个，就判落空与 J3
            oc.bStop = !m_strStopAfter.isEmpty() && strName == m_strStopAfter;  // 20261031 ZJH 正好是运行到此的节点：收尾
            return true;   // 已处理
        }
        // 条件源跑了但自己判了不合格（形状匹配没找到：状态 Ok、ok=false）：条件照跑（多半读到空、静默不放行）；
        // 根因在源节点，而那时「此前已有 NG」，落空与 J3 都不会再补
    }
    return false;   // 条件源这一件跑成了（或这种写法不看条件源）：交给真跑
}

// 20261031 ZJH 真跑这个节点，记报告、刷新基准，条件节点再定开关
void FlowRun::runAndRecord(NodeCtx& n, NodeOutcome& oc) {
    const QString& strName = n.strName;   // 节点名
    const NodeOpts& opt = n.opt;          // 单节点处理的选项
    NodeReport& nr = oc.nr;               // 这个节点的报告
    abi::ToolContext ctx(m_rc);           // 20261031 ZJH 这个节点的运行上下文，共享本轮上下文
    ctx.strNode = strName;                // 20261031 ZJH 告诉算子自己叫什么
    ctx.nNodeIndex = n.nIndex;            // 20261031 ZJH 告诉算子自己在执行顺序里排第几
    qint64 nNodeStart = foundation::nowUs();  // 20261031 ZJH 节点开始时刻，进算子前再重取一次
    // 20260927 ZJH ④ §3.4 汇合读分支数据（第一期规矩）：走了的节点若经参数引用了这一件不适用的节点，不跑、报配置错——
    // 汇合节点的输入图键与字段引用是静态参数，只能指向某一支；那一支没走时它读不到东西（多半报「没有输入图」），
    // 这里先把真因说清楚。豁免见 readsBranchSafely。引用表随改参重算（instantiate / applyParams），不会拿旧引用误报
    QString strDeadRef;
    if (!readsBranchSafely(n.strType)) {  // 20261031 ZJH 不是豁免读分支数据的类型：查它读了谁
        for (const QString& strRef : m_inst.refs.value(strName)) {  // 20261031 ZJH 逐个看它参数引用的节点
            if (m_setDead.contains(strRef)) { strDeadRef = strRef; break; }  // 20261031 ZJH 读了不适用的节点：记下第一个
        }
    }
    // 20260927 ZJH ④：单跑沿用上一轮的表时，节点真跑之前把自己的旧 branch 标记写成空列表（判定按「有且非空」认标记）
    // 20260928 ZJH ⑤b：noinstance 标记同样清掉（isBranchSkipped 对两种都为真）
    if (m_rc.pTable && abi::isBranchSkipped(*m_rc.pTable, strName)) m_rc.pTable->setScalar(strName, QLatin1String(abi::kFieldSkipped), {});
    // 20260928 ZJH ④ 终审复查 R1：条件节点自己不写 ok，它的 ok 只可能是上一轮整条跑时引擎补的「落空」。单跑沿用上一轮的表时
    // 真跑之前改回通过——否则改对比较值、自动单跑后门已放行，卡片仍是红的「落空」、试跑判 NG，要整条重跑才消失。
    // 整条跑每轮是新表，这一句不起作用；落空若这一轮仍成立，由 afterNode 重新写上
    const QString strOkKey = abi::ResultTable::keyOf(strName, QLatin1String(abi::kFieldOk));
    // 20261031 ZJH 条件节点上一轮被补写过落空：真跑前先改回通过
    if (n.bGate && m_rc.pTable && m_rc.pTable->hasScalar(strOkKey)) m_rc.pTable->setScalar(strName, QLatin1String(abi::kFieldOk), {true});
    // 20261101 ZJH 基准缺口（用户 11-01：位置修正没设基准时下游四个卡尺全报「量不到边」，看不出真原因）：这个节点跟随基准（followsBase，
    // 与体检、逐个检测区同一张登记表），而它第一个活的前驱那条基准链上最近的提供者这一轮没发基准——不在错误位置量（原来拿单位阵或
    // 更上游的基准照量），这一轮按失败报「上游「X」没出位置基准：X 的原因」。不跟随基准的、链上根本没有提供者的（图像源）不受影响；
    // 停用的提供者只接力、不算缺口。参数读实例快照（instantiate / applyParams 已校验补齐，同 engineTypeInfo）
    QString strGapNode, strGapCause;   // 20261101 ZJH 挡下本节点的提供者与原因（空 = 不挡）
    const auto itLiveBase = n.strFirstLive.isEmpty() ? n.mapBase.cend() : n.mapBase.constFind(n.strFirstLive);   // 20261101 ZJH 第一个活的前驱的有效基准
    if (itLiveBase != n.mapBase.cend() && !itLiveBase->strGapNode.isEmpty()) {   // 20261101 ZJH 那条链上有缺口
        const FlowNode* pDefNode = m_inst.flow.node(strName);                    // 20261101 ZJH 实例快照里的这个节点
        if (pDefNode && followsBase(n.strType, pDefNode->params, nullptr)) {     // 20261101 ZJH 它此刻跟随基准：挡下
            strGapNode = itLiveBase->strGapNode;    // 20261101 ZJH 根因那个提供者
            strGapCause = itLiveBase->strGapCause;  // 20261101 ZJH 它的原因摘要
        }
    }
    if (!strDeadRef.isEmpty()) {  // 20261031 ZJH 读了不适用节点的数据
        nr.status = abi::ToolStatus::ConfigError;  // 20261031 ZJH 报配置错
        // 20261031 ZJH 说明读了哪个不适用的节点及原因，并给改法
        ctx.strError = QCoreApplication::translate("FlowEngine", "读的「%1」这一件不适用（%2）——汇合之后的节点不能读分支里的结果：删掉从分支连来的线，或在每支里各放一个")
                           .arg(strDeadRef, m_mapDeadCause.value(strDeadRef));
    } else if (!opt.strForceFail.isEmpty()) {  // 20261031 ZJH 这一个的位姿无效
        nr.status = abi::ToolStatus::Failed;   // 20260928 ZJH ⑤b R5：这一个的位姿无效——不跑，免得在模板原位（或 NaN 坐标）量出东西
        ctx.strError = opt.strForceFail;       // 20261031 ZJH 失败原因写位姿无效的说明
    } else if (!strGapNode.isEmpty()) {        // 20261101 ZJH 基准提供者这一轮没发基准
        nr.status = abi::ToolStatus::Failed;   // 20261101 ZJH 与 R5 同一立场：不跑，免得在错的位置量出「量不到边」或假 OK
        // 20261101 ZJH 点名提供者并带上它自己的原因（未设基准 / 没选来源 / 没找到……），现场一眼看到真原因
        ctx.strError = QCoreApplication::translate("FlowEngine", "上游「%1」没出位置基准：%2").arg(strGapNode, strGapCause);
    } else try {  // 20261031 ZJH 都没挡住：真跑算子，异常在下面接住
        // 20260909 ZJH T2 P1 Task 2：基准坐标系改查 m_mapEffBase（首前驱的「有效基准」——可能是它自己发的，
        // 也可能是它接力继承来的），不再只看直接前驱这一跳发没发 base；删掉了原来的 keyOf + hasFrameMat
        // 两行「只看一跳」的取法
        // 20260927 ZJH ④ R5：取第一个没被判不适用的前驱的有效基准（汇合时首前驱可能在没走的那支里）
        ctx.hoBase.HomMat2dIdentity();
        // 20261031 ZJH 第一个活的前驱有有效基准：用它作基准坐标系
        if (!n.strFirstLive.isEmpty() && n.mapBase.contains(n.strFirstLive)) ctx.hoBase = n.mapBase.value(n.strFirstLive).hom;
        // 20260928 ZJH ⑤b P6（R11）：试跑要求时记下这个节点看到的输入基准（穴位示教按 inv(它) 反投影回参考系）；逐个跑的个不记
        if (m_instOpts.bRecordInputBases && !opt.bInstance) m_rep.inputBases.insert(strName, abi::homToTuple(ctx.hoBase));
        // 20260903 ZJH 终审 M5：tools 查表用 at() 而不是 operator[]。非 const 的 operator[] 在键不存在时会
        // **默认插入**：插进一个空 unique_ptr，紧接着 pTool->run(ctx) 就是空指针解引用——发生在工位线程，
        // WorkerHost 的 try 只接异常接不住访问违例，结果是带 dump 的进程崩溃，栈顶在引擎里，看不出根因是
        // 「有人改了 m_inst.flow 却没重新 instantiate」。at() 抛 std::out_of_range，被下面自己的 catch 转成 Failed
        // 并把节点名与异常文本记进报告，定位立刻清楚（20260909 ZJH：preds 那一处查表挪到 try 外面给三条
        // 分支共用、改用 find 了，这里 tools 的 at() 不变，道理仍然成立）
        abi::ITool* pTool = m_inst.tools.at(strName).get();
        // 20260927 ZJH ③：真跑这个节点之前告诉调用方（本地试跑据此给通信调用标节点名）。放在 try 里：回调抛了也只算这个节点失败
        if (m_fnNodeStart) m_fnNodeStart(strName);
        nNodeStart = foundation::nowUs();   // 20260903 ZJH 查表与取基准坐标系不算进节点耗时：nUs 的口径仍是「算子自己跑了多久」
        nr.status = pTool->run(ctx);        // 20261031 ZJH 跑算子，拿状态码
    } catch (...) {   // 20260903 ZJH 算子契约是绝不抛；真抛了也不许穿透工位线程（§2 原则 7）
        // 20260929 ZJH 规范审查 P0-6：原来分 std::exception / 其余两支，HALCON 的 HException 不派生自 std::exception，
        // 掉进后一支只剩「non-std exception」，错误码与算子名全丢。统一经 describeCurrentException 取文本
        nr.status = abi::ToolStatus::Failed;
        ctx.strError = QStringLiteral("exception: %1").arg(describeCurrentException());  // 20261031 ZJH 记下异常文本
    }
    nr.nUs = foundation::nowUs() - nNodeStart;  // 20261031 ZJH 节点耗时
    nr.strErr = ctx.strError;                   // 20261031 ZJH 算子写的说明
    // 20260928 ZJH ⑤b R2：源的区不合法——本轮不展开（区内照今天逐节点跑），源跑成了也记配置错：每件一行红，操作员看得见「没生效」。
    // 源自己没跑成时保持原状态（根因优先，Ruling ⑤b-z）。只改报告：状态表记算子真实跑出来的状态——后面的条件读源时
    // 要按「源跑成了」照常判断，否则 ④ R6 会把整支关掉，区内就不是「照今天跑」了
    const abi::ToolStatus stRan = nr.status;   // 算子自己跑出来的状态
    if (!opt.strRegionBroken.isEmpty() && nr.status == abi::ToolStatus::Ok) {  // 20261031 ZJH 源的区不合法而它跑成了
        nr.status = abi::ToolStatus::ConfigError;  // 20261031 ZJH 报告改记配置错
        nr.strErr = opt.strRegionBroken;           // 20261031 ZJH 说明区为何没生效
    }
    if (!opt.bInstance) {                     // 20261031 ZJH 区外节点才直接进报告
        m_rep.nodes.push_back(nr);            // 20261031 ZJH 记进本轮报告
        m_mapStatus.insert(strName, stRan);   // 20260927 ZJH ④：后面的条件查源节点用
    }
    // 20260909 ZJH T2 P1 Task 2：跑完（无论状态，Failed/Aborted 也一样——S0-b3 约定 base 与 ok 无关）都要
    // 刷新「有效基准」：自己发了 base（结果表里有 <name>.base）就用自己的覆盖继承值；没发就把首前驱的
    // 有效基准接力传下去，下一个节点查 m_mapEffBase 时才不断链
    const QString strKey = abi::ResultTable::keyOf(strName, QLatin1String(abi::kFieldBase));
    if (m_rc.pTable && m_rc.pTable->hasFrameMat(strKey)) n.mapBase.insert(strName, EffBase{m_rc.pTable->frameMat(strKey), strName, QString(), QString()});   // 自己发的优先，发出者是自己（20261101 ZJH 链上的缺口到此为止）
    else n.inheritFromFirstLive();   // 否则继承（④ 起取第一个没被判不适用的前驱）
    // 20261101 ZJH 基准缺口的起点：本节点是基准提供者、这一轮真轮到它（没被上面的缺口挡下）却没发基准——失败、配置错、没找到都算。
    // 继承来的基准原样留着（不跟随基准的下游照旧），只在这一条上标「链断在我这里」与原因；被挡下的提供者不另起缺口，
    // 继承来的那条缺口原样往下传，下游点名的是根因（例：位置修正没设基准 → 精定位被挡 → 卡尺说的仍是「位置修正」）
    if (strGapNode.isEmpty() && !(m_rc.pTable && m_rc.pTable->hasFrameMat(strKey))) {   // 20261101 ZJH 没被挡下、也没发基准
        const FlowNode* pDefNode = m_inst.flow.node(strName);                             // 20261101 ZJH 实例快照里的这个节点
        if (pDefNode && producesBase(n.strType, pDefNode->params, nullptr)) {             // 20261101 ZJH 它本该发基准
            EffBase gap;                     // 20261101 ZJH 标了缺口的这一条
            gap.hom.HomMat2dIdentity();      // 20261101 ZJH 上游也没有基准时的缺省（默认构造的矩阵是空元组，不能当单位阵用）
            const auto itInherited = n.mapBase.constFind(strName);   // 20261101 ZJH 刚继承来的那一条
            if (itInherited != n.mapBase.cend()) gap = itInherited.value();   // 20261101 ZJH 有就以它为底（基准与发出者不变）
            gap.strGapNode = strName;        // 20261101 ZJH 链断在本节点
            gap.strGapCause = baseGapCause(nr);   // 20261101 ZJH 本节点的原因摘要
            n.mapBase.insert(strName, gap);  // 20261101 ZJH 写回，下游继承时一并拿到
        }
    }
    if (nr.status == abi::ToolStatus::Aborted) { oc.bAbort = true; return; }  // 20261031 ZJH 被停止：整轮中止
    if (nr.status != abi::ToolStatus::Ok) m_bAllOk = false;   // 20260928 ZJH ⑤b：逐个模式也置假（只会从真变假）
    if (!opt.bInstance) logStatus(strName, nr);               // 20261031 ZJH 区外节点才记日志
    // 20260927 ZJH ④ 条件跑完：读 branch 定开关。状态 Ok 按值（没放行即关门）；出错（配置错等）也关门，下游原因写「出错」；
    // 超时不算关门（上面截止分支同理）。单跑不记开关（那一轮只跑一个节点，下游不跑）
    if (n.bGate && !m_bOnlyMode && nr.status != abi::ToolStatus::Timeout) {
        // 20261031 ZJH 这个条件所在的落空分组，不在组里为空
        GateGroup* pGroup = m_mapGroupOf.contains(strName) ? &m_mapGroups[m_mapGroupOf.value(strName)] : nullptr;
        if (nr.status == abi::ToolStatus::Ok) {         // 20261031 ZJH 条件跑成了：按值定开关
            // 20261031 ZJH 条件写的分支结论
            const QVariantList lstBranch = m_rc.pTable ? m_rc.pTable->scalar(abi::ResultTable::keyOf(strName, QLatin1String(abi::kFieldBranch))) : QVariantList();
            const bool bOpen = !lstBranch.isEmpty() && lstBranch.first().toBool();  // 20261031 ZJH 结论为真才算放行
            if (bOpen) m_setOpenGate.insert(strName);   // 20261011 ZJH Q2d：放行——它的默认支这一件不活
            // 20261031 ZJH 条件读到的值（文字），给原因用
            const QVariantList lstText = m_rc.pTable ? m_rc.pTable->scalar(abi::ResultTable::keyOf(strName, QStringLiteral("sourceText"))) : QVariantList();
            const QString strText = lstText.isEmpty() ? QString() : lstText.first().toString();  // 20261031 ZJH 读到的值，没有就空
            if (!bOpen) {  // 20261031 ZJH 没放行
                m_setClosedGate.insert(strName);  // 20261031 ZJH 关门
                // 20261031 ZJH 记关门原因，读到值时带上
                m_mapGateCause.insert(strName, strText.isEmpty() ? QStringLiteral("不适用：条件「%1」没放行").arg(strName)
                                                                 : QStringLiteral("不适用：条件「%1」没放行（读到「%2」）").arg(strName, strText));
            }
            if (pGroup) {  // 20261031 ZJH 在落空分组里：更新分组计数
                ++pGroup->nEvaluated;  // 20261031 ZJH 求过值的组员加一
                if (bOpen) ++pGroup->nOpen;  // 20261031 ZJH 放行的加一
                pGroup->strLastEvaluated = strName;  // 20261031 ZJH 记下最后一个求过值的组员
                if (!strText.isEmpty()) pGroup->strValueText = strText;  // 20261031 ZJH 记下读到的值
            }
        } else {  // 20261031 ZJH 条件出错
            m_setClosedGate.insert(strName);  // 20261031 ZJH 出错也关门
            // 20261031 ZJH 记关门原因，带上出错状态
            m_mapGateCause.insert(strName, QStringLiteral("不适用：条件「%1」出错（%2），这一支没跑").arg(strName, QLatin1String(abi::toolStatusName(nr.status))));
            if (pGroup) {                     // 20261031 ZJH 在落空分组里
                ++pGroup->nEvaluated;         // 20261031 ZJH 求过值的组员加一
                ++pGroup->nError;             // 20261031 ZJH 出错的加一
                pGroup->strLastEvaluated = strName;  // 20261031 ZJH 记下最后一个求过值的组员
            }
        }
    }
    if (n.bJudge && !m_bOnlyMode) { ++m_nJudgeCounted; ++m_nJudgeLive; }   // 20260927 ZJH ④ J3：真跑了的判定
    if (!opt.bInstance) afterNode(n.nIndex, strName);                      // 20261031 ZJH 区外节点：它若是组或判定的最后一个，就判落空与 J3
    // 20260908 ZJH U1-d「运行到此」：跑完 m_strStopAfter 这个节点就正常收尾——不是中止（bAborted 不置位），
    // 只是后面的节点不跑也不进报告；名字不在 order 里时本条件永远不成立，等价于跑完整条
    // 20260918 ZJH 「单个节点运行」：跑完那一个也在这里收尾。为什么不像"跳过"那样继续把后面的记成 Skipped——
    // 后面的节点本轮既没跑、也不该显示成"被这次单跑跳过"（用户看的是它们**上一轮**的结论，画布上那份配色
    // 正是靠"不在本次报告里"才留得住，见 FlowCanvas::applyBriefs 对缺席节点的处理）
    oc.bStop = (!m_strOnly.isEmpty() && strName == m_strOnly) || (!m_strStopAfter.isEmpty() && strName == m_strStopAfter);
}

// 20260928 ZJH ⑤b R14：区内 strX 的祖先（沿前驱与参数引用往回走，只在区内走）——单跑区内目标时要按个重跑的上游
QSet<QString> FlowRun::regionAncestors(const QString& strX, const QStringList& lstMem) const {
    const QSet<QString> setMem(lstMem.cbegin(), lstMem.cend());  // 20261031 ZJH 区内成员集合，只在区内走
    QSet<QString> setAnc;  // 20261031 ZJH 找到的祖先
    QStringList lstQueue{strX};  // 20261031 ZJH 待展开的点，从目标出发
    while (!lstQueue.isEmpty()) {                        // 20261031 ZJH 往上游展开，直到没有待走的点
        const QString strCur = lstQueue.takeLast();      // 20261031 ZJH 取一个待展开的点
        QStringList lstUp = m_inst.refs.value(strCur);   // 经参数读的上游（nodeA 这类不一定连了线）
        const auto itPreds = m_inst.preds.find(strCur);  // 20261031 ZJH 它连线上的前驱
        if (itPreds != m_inst.preds.end()) lstUp += itPreds->second;  // 20261031 ZJH 也算进上游
        for (const QString& strUp : lstUp) {             // 20261031 ZJH 逐个上游
            if (!setMem.contains(strUp) || setAnc.contains(strUp)) continue;  // 20261031 ZJH 不在区内或已收过：跳过
            setAnc.insert(strUp);                        // 20261031 ZJH 收为祖先
            lstQueue << strUp;  // 20261031 ZJH 继续往上展开
        }
    }
    return setAnc;   // 返回区内的全部祖先
}

// 20260928 ZJH ⑤b R4：区内节点在主表上的基准接力——它们发的基准是逐个的、不写回，按今天规则继承第一个没被判不适用的前驱
//（区外的汇合节点不会被悄悄换坐标系）
void FlowRun::inheritOnMain(const QString& strName) {
    const auto itPreds = m_inst.preds.find(strName);  // 20261031 ZJH 这个节点的前驱
    if (itPreds == m_inst.preds.end() || itPreds->second.isEmpty()) return;  // 20261031 ZJH 没有前驱：没有可继承的
    QString strFirstLive = itPreds->second.first();   // 20261031 ZJH 缺省用首前驱
    for (const QString& strPred : itPreds->second) {  // 20261031 ZJH 找第一个活的前驱
        if (edgeLive(strPred, strName)) { strFirstLive = strPred; break; }   // 20261011 ZJH Q2d：按边判
    }
    if (m_mapEffBase.contains(strFirstLive)) m_mapEffBase.insert(strName, m_mapEffBase.value(strFirstLive));  // 20261031 ZJH 继承它的有效基准
}

// 20260928 ZJH ⑤b R6 / R7 / R14：一个合法区整块处理。nFirst = 区的第一个成员在 m_lstRun 里的下标（区内节点在执行顺序里连续）
// 20260929 ZJH 规范审查 P2-a：原注释的 ①～⑥ 各成一个函数，顺序不变
FlowRun::NodeOutcome FlowRun::runRegion(int nFirst, const InstanceRegion& reg) {
    const RegionPlan plan = planRegion(reg);                                               // ①②
    if (!plan.strNoInstance.isEmpty()) return runRegionNoInstance(nFirst, reg, plan);      // ③
    abi::ResultTable* pT0 = m_rc.pTable;   // 主表（逐个跑时 m_rc.pTable 被换走，守卫负责换回）
    RegionRun rr;                          // ④ 的产出
    runInstances(nFirst, reg, plan, pT0, rr);                                              // ④
    if (!rr.strAbortAt.isEmpty()) return abortRegion(reg, plan, rr);                       // ⑤
    return writeBackRegion(nFirst, reg, plan, pT0, rr);                                    // ⑥
}

// 20261031 ZJH 第一二步：定本轮逐个跑哪些成员、源找到几个、是否穴位模式与只跑第几个
FlowRun::RegionPlan FlowRun::planRegion(const InstanceRegion& reg) {
    RegionPlan plan;                           // 本函数的产出
    const QString& strS = reg.strSource;       // 本区的源
    const QStringList& lstMem = reg.lstMembers;   // 区内成员（区内顺序）
    // ① 本轮逐个跑哪些：单跑 = 区内目标的祖先 + 目标（R14）；运行到此落在区里 = 区内到它为止；其余 = 全部
    QStringList& lstExpand = plan.lstExpand;
    if (m_bOnlyMode) {  // 20261031 ZJH 单跑：只展开目标的区内祖先与目标
        const QSet<QString> setAnc = regionAncestors(m_strOnly, lstMem);  // 20261031 ZJH 目标在区内的全部祖先
        for (const QString& m : lstMem) {  // 20261031 ZJH 按区内顺序挑
            if (setAnc.contains(m) || m == m_strOnly) lstExpand << m;     // 20261031 ZJH 祖先或目标本身：要逐个跑
            if (m == m_strOnly) break;     // 20261031 ZJH 到目标为止
        }
    } else {  // 20261031 ZJH 整条跑或运行到此
        for (const QString& m : lstMem) {  // 20261031 ZJH 按区内顺序全部展开
            lstExpand << m;                // 20261031 ZJH 收下这个成员
            if (m == m_strStopAfter) break;  // 20261031 ZJH 运行到此落在区里：到它为止
        }
    }
    plan.setExpand = QSet<QString>(lstExpand.cbegin(), lstExpand.cend());  // 20261031 ZJH 同一批成员的集合版，查找用
    // ② 展开判据（R6）：整条跑看源本轮跑成没有、找到几个；单跑（源沿用上次）看上一轮表里源的逐个列表
    const FlowNode* pSrcNode = m_inst.flow.node(strS);
    plan.strSType = pSrcNode ? pSrcNode->strType : QString();              // 20261031 ZJH 记下源的算子类型
    QString& strNoInstance = plan.strNoInstance;   // 非空 = 没有可测的原因
    int& nN = plan.nN;                             // 找到的个数
    if (m_bOnlyMode) {  // 20261031 ZJH 单跑：源沿用上次，看上一轮的表
        nN = m_rc.pTable ? instanceCountOf(*m_rc.pTable, strS) : -1;  // 20261031 ZJH 上一轮表里源找到几个
        // 20261031 ZJH 源还没有结果：没有可测，提示先整条跑
        if (nN < 0) strNoInstance = QStringLiteral("没有可测：「%1」还没有结果——先整条跑一次").arg(strS);
        else if (nN == 0) strNoInstance = QStringLiteral("没有可测：「%1」一个都没找到").arg(strS);  // 20261031 ZJH 上一轮一个都没找到
    } else {  // 20261031 ZJH 整条跑：看源本轮的状态
        const abi::ToolStatus stS = m_mapStatus.value(strS, abi::ToolStatus::Skipped);  // 20261031 ZJH 源本轮的状态，没处理过按跳过算
        if (stS == abi::ToolStatus::Skipped) {  // 20261031 ZJH 源本轮被跳过
            // 20261031 ZJH 不适用与没运行分开说
            strNoInstance = m_setDead.contains(strS) ? QStringLiteral("没有可测：「%1」这一件不适用").arg(strS)
                                                   : QStringLiteral("没有可测：「%1」这一件没运行").arg(strS);
        } else if (stS != abi::ToolStatus::Ok) {  // 20261031 ZJH 源跑了但没成
            strNoInstance = QStringLiteral("没有可测：「%1」没跑成（%2）").arg(strS, sourceStatusWord(stS));  // 20261031 ZJH 说明源没跑成及其状态
        } else {  // 20261031 ZJH 源跑成了：看找到几个
            nN = m_rc.pTable ? instanceCountOf(*m_rc.pTable, strS) : -1;  // 20261031 ZJH 本轮表里源找到几个
            if (nN <= 0) strNoInstance = QStringLiteral("没有可测：「%1」一个都没找到").arg(strS);             // 20261031 ZJH 一个都没找到：没有可测
        }
    }
    // 20260928 ZJH ⑤b P5a（R9）：固定穴位模式——源出了 cavityFilled：N = 穴位数（rows 按穴对齐），空穴那一个区内不跑；
    // 一个有料的都没有 = 没有可测（源自己的「有料穴数」项已报 NG）。单跑时看上一轮表里的（源沿用上次）
    plan.bCav = strNoInstance.isEmpty() && m_rc.pTable && cavityModeOf(*m_rc.pTable, strS, &plan.vecFilled);
    const bool bCav = plan.bCav;   // 穴位模式
    // 20261031 ZJH 有料的穴数
    const int nFilled = static_cast<int>(std::count(plan.vecFilled.cbegin(), plan.vecFilled.cend(), true));
    if (bCav && nFilled == 0) strNoInstance = QStringLiteral("没有可测：「%1」穴位全空").arg(strS);  // 20261031 ZJH 穴位模式且一个有料的都没有：没有可测
    // 20260928 ZJH ⑤b P3a：源的报告带上这一件找到几个（源徽标「逐个 ×N」）；不知道（没跑成、单跑时表里还没有）不写
    // 20260928 ZJH ⑤b P5a：穴位模式报有料的个数（rows 长度是穴位数），并标穴位模式（「k 号穴」）
    const int nFound = bCav ? nFilled : (m_rc.pTable ? instanceCountOf(*m_rc.pTable, strS) : -1);
    if (nFound >= 0) {  // 20261031 ZJH 知道个数才写进源的报告
        for (qsizetype r = m_rep.nodes.size() - 1; r >= 0; --r) {  // 20261031 ZJH 从后往前找源的报告
            if (m_rep.nodes[r].strName != strS) continue;          // 20261031 ZJH 不是源：看前一条
            m_rep.nodes[r].nInstances = nFound;                    // 20261031 ZJH 写上找到几个
            m_rep.nodes[r].bCavity = bCav;  // 20261031 ZJH 标上是否穴位模式
            break;
        }
    }
    // 20260928 ZJH ⑤b P4（R14）：单跑且请求只跑第几个、这个个还在（Ruling ⑤b-af：越界退回全部）——只跑它，其余个记跳过
    plan.nOnlyK = (m_bOnlyMode && m_instOpts.nOnly >= 0 && m_instOpts.nOnly < nN) ? m_instOpts.nOnly : -1;
    const int nOnlyK = plan.nOnlyK;   // 只跑第几个（-1 = 全部）
    if (nOnlyK >= 0) m_rep.nOnlyInstance = nOnlyK;   // 界面照这个说话，不照请求
    // 20260928 ZJH ⑤b P5a：只看的那一个是空穴——整区没有可测（说清是哪一穴空），不逐个跑一轮全是跳过
    if (strNoInstance.isEmpty() && bCav && nOnlyK >= 0 && !plan.filledAt(nOnlyK))
        strNoInstance = QStringLiteral("没有可测：%1空").arg(abi::instanceTagText(nOnlyK, true));
    return plan;   // 返回本区这一件的跑法
}

// 20261031 ZJH 区内没有可测时，区内成员逐个按今天的规则各记一次
FlowRun::NodeOutcome FlowRun::runRegionNoInstance(int nFirst, const InstanceRegion& reg, const RegionPlan& plan) {
    NodeOutcome res;   // 只用 bAbort / bStop
    const QStringList& lstMem = reg.lstMembers;   // 区内成员（区内顺序）
    // ③ 没有可测：区内节点各记一次（节点体按停用 > 不适用 > 没有可测的顺序判；单跑时不逐个跑的照今天记沿用上次）
    for (int j = 0; j < lstMem.size(); ++j) {
        const QString& m = lstMem[j];             // 20261031 ZJH 区内成员
        NodeOpts opt;  // 20261031 ZJH 这个成员的处理选项
        opt.bForceRun = m_bOnlyMode && plan.setExpand.contains(m);  // 20261031 ZJH 单跑时要展开的成员强制跑
        if (plan.setExpand.contains(m)) {         // 20261031 ZJH 要展开的成员带上没有可测的原因
            opt.strNoInstance = plan.strNoInstance;                 // 20261031 ZJH 没有可测的原因
            opt.strSource = reg.strSource;        // 20261031 ZJH 本区的源，标记里点名用
        }
        const NodeOutcome oc = processNode(nFirst + j, m, m_mapEffBase, opt);  // 20261031 ZJH 按今天的单节点规则处理
        if (oc.bAbort) { res.bAbort = true; return res; }                      // 20261031 ZJH 撞到停止：整轮中止
        if (oc.bStop) { res.bStop = true; return res; }                        // 20261031 ZJH 到点收尾：不再往后
    }
    return res;   // 区内都处理完，没有中止也没有到点
}

// 20261031 ZJH 区内逐个跑：每一个一张隔离表、一份换过位姿的基准表，收下逐个的报告与快照
void FlowRun::runInstances(int nFirst, const InstanceRegion& reg, const RegionPlan& plan, abi::ResultTable* pT0, RegionRun& rr) {
    const QString& strS = reg.strSource;            // 本区的源
    const QStringList& lstMem = reg.lstMembers;     // 区内成员（区内顺序）
    const QStringList& lstExpand = plan.lstExpand;  // 本轮逐个跑的成员
    const int nOnlyK = plan.nOnlyK;                 // 只跑第几个（-1 = 全部）
    const bool bCav = plan.bCav;                    // 穴位模式
    QHash<QString, QVector<NodeReport>>& mapPer = rr.mapPer;     // 成员 → 逐个的报告
    QHash<QString, QVector<InstanceSnap>>& mapSnap = rr.mapSnap;  // 成员 → 逐个的快照
    // ④ 逐个跑：每一个一张隔离表（主表的浅拷贝，去掉区内节点的键，写上源的第 i 个视图）、一份换过位姿的基准表
    // 20260928 ZJH ⑤b P5a：这一个区内整个不跑（个级跳过：只跑别的个 / 空穴）——逐成员记一条跳过与一个空快照，不拷表不调节点体。
    // 写回时跳过的个不进 ok、oks 写占位、不补项、不标序号（Ruling ⑤b-ae）
    const auto skipInstance = [&](SkipReason reason, const QString& strWhy) {
        for (const QString& m : lstExpand) {  // 20261031 ZJH 每个要展开的成员各记一条
            NodeReport nrK;                   // 20261031 ZJH 这一个的报告
            nrK.strName = m;                  // 20261031 ZJH 成员名
            nrK.status = abi::ToolStatus::Skipped;  // 20261031 ZJH 记跳过
            nrK.skipReason = reason;                // 20261031 ZJH 跳过原因
            nrK.strErr = strWhy;                    // 20261031 ZJH 跳过的说明
            mapPer[m] << nrK;                       // 20261031 ZJH 收进逐个报告
            InstanceSnap snap;                      // 20261031 ZJH 这一个的快照
            snap.status = nrK.status;               // 20261031 ZJH 状态同报告
            snap.strErr = nrK.strErr;               // 20261031 ZJH 说明同报告
            mapSnap[m] << snap;                     // 20261031 ZJH 收进逐个快照
        }
    };
    // 20261031 ZJH 逐个跑，撞到停止就不再往下
    for (int k = 0; k < plan.nN && rr.strAbortAt.isEmpty(); ++k) {
        // 20260928 ZJH ⑤b P4：只跑第 nOnlyK 个——其余个记沿用上次
        if (nOnlyK >= 0 && k != nOnlyK) {
            // 20261031 ZJH 其余个记「本轮只跑第几个」
            skipInstance(SkipReason::OnlyOther, QStringLiteral("本轮只跑 %1").arg(abi::instanceTagText(nOnlyK, bCav)));
            continue;
        }
        // 20260928 ZJH ⑤b P5a（R9）：空穴——区内记没有可测；空穴的 NG 由源那一行报（裁定 1）
        if (bCav && !plan.filledAt(k)) {
            // 20261031 ZJH 空穴：记没有可测
            skipInstance(SkipReason::NoInstance, QStringLiteral("没有可测：%1空").arg(abi::instanceTagText(k, true)));
            continue;
        }
        // 20260928 ZJH 截止快路（Ruling ⑤b-x）：第 2 个起截止已过——上一个里是跳过的照抄跳过，其余记超时，不拷表、不调节点体。
        // 只跑一个时不走（它是这一轮唯一真跑的一个，截止由节点体自己判）
        if (nOnlyK < 0 && k > 0 && m_rc.nDeadlineUs > 0 && foundation::nowUs() > m_rc.nDeadlineUs) {
            for (const QString& m : lstExpand) {  // 20261031 ZJH 每个要展开的成员各补一条
                NodeReport nrK;                   // 20261031 ZJH 这一个的报告
                const QVector<NodeReport>& vecPrev = mapPer[m];  // 20261031 ZJH 这个成员此前逐个的报告
                // 20260928 ZJH ⑤b P5a：抄的是最近一个真轮到的个——个级跳过（空穴 / 只跑别的个）与本节点无关，抄了会把有料穴的超时记成跳过
                const NodeReport* pLast = nullptr;
                for (qsizetype j = vecPrev.size() - 1; j >= 0 && !pLast; --j) {  // 20261031 ZJH 从后往前找最近一个真轮到的
                    if (!instanceLevelSkip(vecPrev[j])) pLast = &vecPrev[j];     // 20261031 ZJH 不是个级跳过：就是它
                }
                if (pLast && pLast->status == abi::ToolStatus::Skipped) {        // 20261031 ZJH 上一个真轮到的是跳过
                    nrK = *pLast;   // 停用 / 不适用与个无关
                    nrK.nUs = 0;    // 20261031 ZJH 跳过不计耗时
                } else {            // 20261031 ZJH 否则记超时
                    nrK.strName = m;  // 20261031 ZJH 成员名
                    nrK.status = abi::ToolStatus::Timeout;  // 20261031 ZJH 超时
                    nrK.strErr = QCoreApplication::translate("FlowEngine", "超时（工位截止时间已过）");   // 20260928 ZJH ⑤b P8：同上（区内快路的那一个）
                    m_bAllOk = false;                       // 20261031 ZJH 本轮不再算全部正常
                }
                mapPer[m] << nrK;  // 20261031 ZJH 收进逐个报告
                InstanceSnap snap;  // 20261031 ZJH 这一个的快照
                snap.status = nrK.status;  // 20261031 ZJH 状态同报告
                snap.strErr = nrK.strErr;  // 20261031 ZJH 说明同报告
                mapSnap[m] << snap;        // 20261031 ZJH 收进逐个快照
            }
            continue;
        }
        abi::ResultTable tableK = pT0 ? *pT0 : abi::ResultTable();   // 隐式共享：拷贝本身不复制数据
        for (const QString& m : lstMem) tableK.removeNode(m);         // 区内节点上一个 / 上一轮的键不许漏进这一个（R7）
        HalconCpp::HHomMat2D homK;  // 20261031 ZJH 第 k 个的位姿
        // 20261031 ZJH 写源的第 k 个视图，位姿有效才为真
        const bool bPose = pT0 && writeInstanceView(tableK, *pT0, strS, plan.strSType, k, &homK);
        QHash<QString, EffBase> mapBaseK = m_mapEffBase;   // 这一个的基准表：发出者是源的条目都换成第 k 个的位姿（R4）
        if (bPose) {                // 20261031 ZJH 位姿有效：换掉基准
            for (auto it = mapBaseK.begin(); it != mapBaseK.end(); ++it) {  // 20261031 ZJH 逐条看基准表
                if (it->strOrigin == strS) it->hom = homK;                  // 20261031 ZJH 发出者是源：换成第 k 个的位姿
                // 20261101 ZJH 源这一轮跑成了、却没发节点级基准（第 1 个的位姿无效时就不发），主表上它那条标了缺口——
                // 可第 k 个的位姿是好的：这一个里换成第 k 个、缺口清掉，区内跟随基准的照常量（不然整区每一个都被挡下）
                else if (it->strGapNode == strS) {
                    it->hom = homK;               // 20261101 ZJH 第 k 个的位姿
                    it->strOrigin = strS;         // 20261101 ZJH 发出者是源
                    it->strGapNode.clear();       // 20261101 ZJH 这一个里链没断
                    it->strGapCause.clear();      // 20261101 ZJH 原因一并清
                }
            }
        }
        {
            const TableSwap guard(m_rc, &tableK);   // 区内节点这一个读写隔离表；出作用域换回主表
            for (const QString& m : lstExpand) {    // 20261031 ZJH 逐个要展开的成员跑这一个
                NodeOpts opt;                       // 20261031 ZJH 这个成员的处理选项
                opt.bInstance = true;               // 20261031 ZJH 逐个模式：不写报告与状态表
                opt.bForceRun = m_bOnlyMode;        // 20261031 ZJH 单跑时区内祖先强制跑
                opt.strSource = strS;               // 20261031 ZJH 本区的源
                // 20261031 ZJH 位姿无效：不跑，记失败并说明是第几个
                if (!bPose) opt.strForceFail = QStringLiteral("位姿无效：「%1」第 %2 个的位姿算不出来，这一个不量").arg(strS).arg(k + 1);
                // 20261031 ZJH 按成员在执行顺序里的下标处理
                const NodeOutcome oc = processNode(nFirst + static_cast<int>(lstMem.indexOf(m)), m, mapBaseK, opt);
                mapPer[m] << oc.nr;                 // 20261031 ZJH 收下这一个的报告
                if (oc.bAbort) {                    // 20261031 ZJH 撞到停止
                    rr.strAbortAt = m;              // 20261031 ZJH 记下中止在哪个成员
                    rr.nrAbort = oc.nr;             // 20261031 ZJH 记下它那条报告
                    break;
                }
                if (oc.bStop) break;   // 到了运行到此 / 单跑的目标（它本就是 lstExpand 的最后一个）
            }
        }
        if (!rr.strAbortAt.isEmpty()) break;  // 20261031 ZJH 撞到停止：不再跑后面的个
        // 20260928 ZJH ⑤b P4（R14）：这一个跑完，隔离表交给试跑执行器收逐个的图（不写进主表）
        if (m_instOpts.fnInstanceDone) {
            QStringList lstRanK;   // 这一个里真轮到的区内节点（运行到此 / 单跑到目标为止）
            for (const QString& m : lstExpand) {  // 20261031 ZJH 逐个成员看这一个有没有轮到
                if (mapPer[m].size() == k + 1) lstRanK << m;  // 20261031 ZJH 报告条数等于 k 加 1：这一个轮到了
            }
            m_instOpts.fnInstanceDone(k, tableK, lstRanK);    // 20261031 ZJH 把隔离表交给试跑执行器
        }
        // 快照：隔离表里区内节点的标量键都是这一个写的（开跑前清过）
        QHash<QString, QHash<QString, QVariantList>> mapBucket;   // 成员 → 字段 → 值
        for (const QString& strKey : tableK.scalarKeys()) {       // 20261031 ZJH 扫隔离表的全部标量键
            const qsizetype nDot = strKey.lastIndexOf(QLatin1Char('.'));  // 20261031 ZJH 键里最后一个点，分开节点名与字段名
            if (nDot <= 0) continue;  // 20261031 ZJH 没有点或点在开头：不是节点字段
            const QString strOwner = strKey.left(nDot);                   // 20261031 ZJH 键的所属节点
            if (!plan.setExpand.contains(strOwner)) continue;             // 20261031 ZJH 不是这轮展开的成员：跳过
            mapBucket[strOwner].insert(strKey.mid(nDot + 1), tableK.scalar(strKey));  // 20261031 ZJH 按成员与字段归桶
        }
        for (const QString& m : lstExpand) {         // 20261031 ZJH 每个成员收这一个的快照
            const QVector<NodeReport>& vecMine = mapPer[m];  // 20261031 ZJH 这个成员逐个的报告
            if (vecMine.size() != k + 1) continue;   // 这一个没轮到它（不会发生：只有停止会提前出，已在上面收尾）
            InstanceSnap snap;                       // 20261031 ZJH 这一个的快照
            snap.mapScalars = mapBucket.value(m);    // 20261031 ZJH 它写的全部标量
            snap.status = vecMine.last().status;     // 20261031 ZJH 状态取这一个的报告
            snap.strErr = vecMine.last().strErr;     // 20261031 ZJH 说明取这一个的报告
            mapSnap[m] << snap;                      // 20261031 ZJH 收进逐个快照
        }
    }
}

// 20261031 ZJH 撞到停止：区内不写回，报告记到中止处为止
FlowRun::NodeOutcome FlowRun::abortRegion(const InstanceRegion& reg, const RegionPlan& plan, const RegionRun& rr) {
    NodeOutcome res;   // 只用 bAbort
    // ⑤ 撞到停止：整轮中止，区不写回，报告到中止处为止（区内顺序：跑过的合并、中止的那个记它自己那条）
    for (const QString& m : reg.lstMembers) {
        if (m == rr.strAbortAt) {  // 20261031 ZJH 到中止的那个成员
            m_rep.nodes.push_back(rr.nrAbort);  // 20261031 ZJH 记它自己那一条
            break;
        }
        // 20260929 ZJH 规范审查 P2-a：原来用非 const 的 mapPer[m]（缺键时插一个空表）；这里 rr 是只读的，改用 value()——
        // 缺键时同样得到空表，判据与结果不变
        const QVector<NodeReport> vecPer = rr.mapPer.value(m);   // 这个成员逐个的报告
        if (plan.setExpand.contains(m) && !vecPer.isEmpty()) {   // 20261031 ZJH 展开过且有逐个报告：合并成一条
            NodeReport merged = mergeInstanceReports(m, vecPer, plan.bCav);  // 20261031 ZJH 合并逐个报告
            merged.nInstances = ranInstanceCount(vecPer);   // 20260928 ZJH ⑤b P3a：中止前跑了几个（P5a：个级跳过不算）
            merged.bCavity = plan.bCav;                     // 20261031 ZJH 标上是否穴位模式
            m_rep.nodes.push_back(merged);                  // 20261031 ZJH 收进本轮报告
        }
    }
    res.bAbort = true;  // 20261031 ZJH 整轮中止
    return res;   // 整轮中止
}

// 20261031 ZJH 把逐个结果写回主表、合并报告，并做每个成员收尾
FlowRun::NodeOutcome FlowRun::writeBackRegion(int nFirst, const InstanceRegion& reg, const RegionPlan& plan, abi::ResultTable* pT0,
                                              const RegionRun& rr) {
    NodeOutcome res;   // 只用 bAbort / bStop
    const QString& strS = reg.strSource;          // 本区的源
    const QStringList& lstMem = reg.lstMembers;   // 区内成员（区内顺序）
    const bool bCav = plan.bCav;                  // 穴位模式
    // 20260928 ZJH ⑤b P3a：各个的件位置（源给的 rows / cols，x = 列、y = 行）——写回时给检查项盖位置、给序号标签兜底放哪
    QVector<QPointF> vecAnchor;
    if (pT0) {  // 20261031 ZJH 有主表才取件位置
        const QVariantList lstRows = pT0->scalar(abi::ResultTable::keyOf(strS, QStringLiteral("rows")));  // 20261031 ZJH 源的逐个行坐标
        const QVariantList lstCols = pT0->scalar(abi::ResultTable::keyOf(strS, QStringLiteral("cols")));  // 20261031 ZJH 源的逐个列坐标
        const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 缺值用 NaN
        for (int k = 0; k < plan.nN; ++k) {  // 20261031 ZJH 每一个一个位置
            // 20261031 ZJH 位置的横坐标是列、纵坐标是行，缺的写 NaN
            vecAnchor << QPointF(k < lstCols.size() ? lstCols.at(k).toDouble() : dNaN, k < lstRows.size() ? lstRows.at(k).toDouble() : dNaN);
        }
    }
    // ⑥ 写回、合并报告（区内顺序）；单跑时不逐个跑的区内节点照今天记「沿用上次」，目标之后的不处理
    for (int j = 0; j < lstMem.size(); ++j) {
        const QString& m = lstMem[j];  // 20261031 ZJH 区内成员
        if (!plan.setExpand.contains(m)) {  // 20261031 ZJH 没展开的成员
            if (!m_bOnlyMode) break;   // 运行到此：到点之后的不跑也不进报告（上一个成员已收尾，不会走到这里）
            const NodeOutcome oc = processNode(nFirst + j, m, m_mapEffBase, NodeOpts{});  // 20261031 ZJH 单跑：按今天规则记沿用上次
            if (oc.bAbort) { res.bAbort = true; return res; }  // 20261031 ZJH 撞到停止：整轮中止
            continue;
        }
        if (pT0) {                // 20261031 ZJH 有主表才写回
            pT0->removeNode(m);   // 单跑沿用上一轮的表：先清掉它上一轮写回的键
            const auto itTool = m_inst.tools.find(m);  // 20261031 ZJH 这个成员的算子实例
            // 20261031 ZJH 取它的输出字段声明，没有实例时为空
            const QVector<abi::FieldDesc> vecDecl = (itTool != m_inst.tools.end() && itTool->second) ? itTool->second->outputFields() : QVector<abi::FieldDesc>();
            writeBackInstances(*pT0, m, vecDecl, rr.mapSnap.value(m), vecAnchor, bCav);   // 20260928 ZJH ⑤b P5a：穴位模式盖 cav、标「k 号穴」
        }
        NodeReport merged = mergeInstanceReports(m, rr.mapPer.value(m), bCav);            // 20261031 ZJH 合并逐个报告
        // 20260928 ZJH ⑤b P3a：画布卡片「6 个 · 72.0 ms」；P4 / P5a：按真轮到的个数（只跑一个 = 1、穴位 = 有料的个数）
        merged.nInstances = ranInstanceCount(rr.mapPer.value(m));
        merged.bCavity = bCav;  // 20261031 ZJH 标上是否穴位模式
        m_rep.nodes.push_back(merged);  // 20261031 ZJH 收进本轮报告
        m_mapStatus.insert(m, merged.status);  // 20261031 ZJH 记下本轮状态，后面的条件与汇合要查
        if (merged.status != abi::ToolStatus::Skipped) logStatus(m, merged);  // 20261031 ZJH 不是跳过才记日志
        inheritOnMain(m);                      // 20261031 ZJH 主表上的基准按今天规则接力
        afterNode(nFirst + j, m);              // 20261031 ZJH 它若是条件组或判定的最后一个，就判落空与 J3
        // 20261031 ZJH 到了单跑目标或运行到此的节点：收尾
        if ((!m_strOnly.isEmpty() && m == m_strOnly) || (!m_strStopAfter.isEmpty() && m == m_strStopAfter)) {
            res.bStop = true;                  // 20261031 ZJH 到点收尾
            return res;                        // 20261031 ZJH 不再处理后面的成员
        }
    }
    return res;   // 区内都处理完，没有中止也没有到点
}

}   // namespace

// 20260929 ZJH 规范审查 P2-a：一轮运行的全部逻辑在上面的 FlowRun 里；这里只建对象、跑一轮
RunReport FlowEngine::run(FlowInstance& inst, abi::RunContext& rc, const QString& strStopAfter, const QString& strOnly,
                          const std::function<void(const QString&)>& fnNodeStart, const InstanceRunOpts& instOpts) {
    // 20261106 ZJH 帧多半在采集线程建，本线程（工位线程）的区域裁剪范围可能还定格在 128×128：先撑到帧的图幅，
    // 不然算子在这条线程上生成的搜索框 / ROI 被悄悄裁掉（AlignSim 实测 11-06：searchMode=roi 一律找不到，见 HalconEngine.h）
    if (rc.frame) HalconEngine::ensureRegionClipFits(rc.frame->hoImage);
    FlowRun run(inst, rc, strStopAfter, strOnly, fnNodeStart, instOpts);   // 一轮一个对象
    return run.execute();   // 返回本轮报告
}

// 20261031 ZJH 热更新一个节点的参数：校验修正、交给算子，并同步快照与引用表
bool FlowEngine::applyParams(FlowInstance& inst, const QString& strNode, const abi::ParamSet& params, QString* pErr, QStringList* pCorrections) {
    const auto it = inst.tools.find(strNode);  // 20261031 ZJH 找这个节点的算子实例
    // 20261031 ZJH 节点不存在：报错
    if (it == inst.tools.end()) { if (pErr) *pErr = QCoreApplication::translate("FlowEngine", "节点不存在：%1").arg(strNode); return false; }
    abi::ParamSet checked = params;            // 20261031 ZJH 拷一份再校验修正
    if (!abi::ParamSet::validate(it->second->paramSpecs(), checked, pErr, pCorrections)) return false;  // 20261031 ZJH 按算子规格校验修正，失败返回假
    if (!it->second->applyParams(checked, pErr)) return false;  // 20261031 ZJH 交给算子，失败返回假
    if (FlowNode* pNode = inst.flow.node(strNode)) {            // 20261031 ZJH 快照里有这个节点才同步
        pNode->params = checked;   // 快照跟着走，save 出去的是生效值
        // 20260927 ZJH ④：引用表随改参重算——只在建实例时算的话，热改参数后汇合检查会拿旧引用误报或漏报（三路评审 BLOCKER）
        inst.refs.insert(strNode, referencedNodes(pNode->strType, checked, it->second->paramSpecs()));
        // 20260928 ZJH ⑤b：带字段的引用同一时机重算（逐个检测区每轮按它算）
        inst.refTargets.insert(strNode, referencedTargets(pNode->strType, checked, it->second->paramSpecs()));
    }
    return true;  // 20261031 ZJH 热更新成功
}

}
