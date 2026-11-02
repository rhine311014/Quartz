// 20261010 ZJH Q1-13 阶段板与工步追踪的显示文字（见头文件）
#include "AsmBoardRows.h"
#include "AsmSlots.h"          // 20261011 ZJH Q2a-T11 recordStationName：只记录卡槽的挂载处
#include "AsmStepCore.h"       // 20261102 ZJH 第 2 刀 P1 asmMissingReference：卡片上的「未设基准」
#include "AsmTrunk.h"          // trunkSteps / trunk::k…：主干清单与节点名
#include "ToolCatalog.h"       // 20261011 ZJH Q2a-T11 工具类别：缺省挂法

#include <QCoreApplication>    // translate：自由函数的翻译入口
#include <QDateTime>           // 追踪列表的时刻
#include <QMap>                // 闭环子步按轮归组
#include <QSet>                // 20261011 ZJH Q2a-T11 卡槽名去重
#include <algorithm>           // std::max

namespace quartz::ui {

namespace {

// 20261010 ZJH 阶段名（设计 §4 表头）
QString stageName(int nStage) {
    // 20261010 ZJH 四个阶段各一句；越界给数字（主干模板以后多出阶段时不至于空白）
    switch (nStage) {
    case 1: return QCoreApplication::translate("AsmBoardRows", "来料预检");             // 20261010 ZJH 阶段 1
    case 2: return QCoreApplication::translate("AsmBoardRows", "核心装配引导");         // 20261010 ZJH 阶段 2
    case 3: return QCoreApplication::translate("AsmBoardRows", "机构动作与安全互锁");   // 20261010 ZJH 阶段 3
    case 4: return QCoreApplication::translate("AsmBoardRows", "贴后质检与自补偿");     // 20261010 ZJH 阶段 4
    case 5: return QCoreApplication::translate("AsmBoardRows", "标定");                 // 20261011 ZJH Q2a-T5 标定段（维护动作，不属于贴装四个阶段）
    default: break;                                                                    // 20261010 ZJH 越界：落到下面
    }
    return QString::number(nStage);   // 20261010 ZJH 越界：原样给数字
}

// 20261010 ZJH 毫米 / 度四位小数（精度门槛是 0.005，四位才看得出够不够）
QString num4(double d) { return QString::number(d, 'f', 4); }

// 20261010 ZJH 三元组「(x, y, d°)」
QString triple(double dX, double dY, double dD) {
    return QStringLiteral("(%1, %2, %3°)").arg(num4(dX), num4(dY), num4(dD));   // i18n: skip（数字与符号）
}

// 20261010 ZJH 一次触发里某个节点的记录（没有返回空）
const assembly::AsmTraceNode* nodeOf(const assembly::AsmTraceEntry* pEntry, const QString& strNode) {
    if (!pEntry) return nullptr;   // 20261010 ZJH 还没有触发
    // 20261010 ZJH 按名字找
    for (const assembly::AsmTraceNode& n : pEntry->vecNodes) {
        if (n.strNode == strNode) return &n;   // 20261010 ZJH 找到
    }
    return nullptr;   // 20261010 ZJH 这一轮的记录里没有它
}

// 20261010 ZJH 一个节点记录的状态词与语气（卡片与时间轴共用一处，免得两边说法不一样）
void judgeNode(const assembly::AsmTraceNode& n, QString* pText, ResultTone* pTone) {
    // 20261010 ZJH 干成了：有原因 = 判不合格（AsmStepTool::done 的约定：成功不写说明），没有 = 合格
    if (n.status == abi::ToolStatus::Ok) {
        const bool bOk = n.strErr.isEmpty();                              // 20261010 ZJH 合格
        *pText = bOk ? QStringLiteral("OK") : QStringLiteral("NG");       // 20261010 ZJH 状态词
        *pTone = bOk ? ResultTone::Ok : ResultTone::Ng;                   // 20261010 ZJH 绿 / 红
        return;  // 20261031 ZJH 已定结论，不走下面的状态词表
    }
    *pText = nodeStatusText(n.status, true, true, n.skip);   // 20261010 ZJH 其余与流程清单同一套词（不适用 / 失败 / 超时 / 已停止…）
    // 20261010 ZJH 语气：没跑与被叫停是中性，超时琥珀，其余干不成是红（与流程清单的 flowRowResultTone 同口径）
    switch (n.status) {
    case abi::ToolStatus::Ok: *pTone = ResultTone::Ok; break;            // 20261010 ZJH 上面已返回，这里只为枚举写全
    case abi::ToolStatus::Skipped:                                        // 20261010 ZJH 不适用 / 已停用：没有新结论
    case abi::ToolStatus::Aborted: *pTone = ResultTone::Dim; break;      // 20261010 ZJH 被叫停不是判废
    case abi::ToolStatus::Timeout: *pTone = ResultTone::Warn; break;     // 20261010 ZJH 超时：琥珀
    case abi::ToolStatus::NotFound:                                       // 20261010 ZJH 没找到
    case abi::ToolStatus::BadInput:                                       // 20261010 ZJH 输入错
    case abi::ToolStatus::ConfigError:                                    // 20261010 ZJH 配置错
    case abi::ToolStatus::Failed: *pTone = ResultTone::Ng; break;        // 20261010 ZJH 失败：红
    }
}

// 20261010 ZJH 一个拍照位置的一行：「点 1 · 目标1  (1224.50, 1024.25)  0.500°  分 0.91」；没找到写明
// 20261013 ZJH Q9c-T6 bPart = 料：点号是料 Mark 的序号，写「Mark 1 · 料1」（不说「点」：料不配对，不是一个点）
QString markLine(int nPoint, const assembly::AsmMark& m, bool bPart = false) {
    const QString strHead = bPart ? QCoreApplication::translate("AsmBoardRows", "Mark %1 · %2").arg(nPoint).arg(m.strPosition)   // 20261013 ZJH 料 Mark 序号与位置名
                                  : QCoreApplication::translate("AsmBoardRows", "点 %1 · %2").arg(nPoint).arg(m.strPosition);   // 20261010 ZJH 点号与位置名
    if (!m.bValid) return QCoreApplication::translate("AsmBoardRows", "%1  没找到").arg(strHead);                       // 20261010 ZJH 这一次没定位成功
    // 20261031 ZJH 找到了：像素坐标、角度与分数
    return QCoreApplication::translate("AsmBoardRows", "%1  (%2, %3)  %4°  分 %5")
        .arg(strHead, QString::number(m.dX, 'f', 2), QString::number(m.dY, 'f', 2), QString::number(m.dAngle, 'f', 3), QString::number(m.dScore, 'f', 2));   // 20261010 ZJH 像素、角度、分数
}

}  // namespace

// 20261031 ZJH 阶段板各列：按阶段建空列、主干工步分进各列，空列写明为什么空
QVector<AsmBoardColumn> asmBoardColumns(const assembly::AssemblyDef& def) {
    QVector<AsmBoardColumn> cols;   // 20261010 ZJH 各列
    // 20261010 ZJH 先建空列（阶段 1–4；20261011 ZJH Q2a-T5 加阶段 5「标定」）
    for (int nStage = 1; nStage <= kAsmBoardStages; ++nStage) {
        AsmBoardColumn c;                                                           // 20261010 ZJH 一列
        c.nStage = nStage;                                                          // 20261010 ZJH 阶段号
        c.strTitle = QStringLiteral("%1 %2").arg(nStage).arg(stageName(nStage));   // i18n: skip（序号 + 已译的阶段名）
        cols.push_back(c);                                                          // 20261010 ZJH 收下
    }
    // 20261010 ZJH 主干清单按阶段分进各列（头节点阶段 0 不进列）
    for (const assembly::AsmTrunkStep& st : assembly::trunkSteps(def)) {
        if (st.nStage < 1 || st.nStage > kAsmBoardStages) continue;   // 20261010 ZJH 头节点「动作」：阶段板单独摆在列上方
        AsmBoardItem it;                 // 20261010 ZJH 一格
        it.bGate = st.bGate;             // 20261010 ZJH 门 / 卡片
        it.strNode = st.strNode;         // 20261010 ZJH 节点名
        // 20261010 ZJH 门：标题写明它放行哪些动作（「门·拍目标 · 拍目标 / 全流程」）；卡片：就是节点名
        if (st.bGate) {
            QStringList lstActions;   // 20261010 ZJH 动作名
            for (assembly::AsmAction eA : st.vecActions) lstActions << assembly::actionText(eA);   // 20261010 ZJH 逐个
            it.strTitle = QStringLiteral("%1 · %2").arg(st.strNode, lstActions.join(QStringLiteral(" / ")));   // i18n: skip（节点名 + 已译的动作名）
        } else {                        // 20261031 ZJH 不是门：卡片
            it.strTitle = st.strNode;   // 20261010 ZJH 卡片标题
        }
        cols[st.nStage - 1].vecItems.push_back(it);   // 20261010 ZJH 进它那一列
    }
    // 20261010 ZJH 一个工步都没有的列（Q1 主干的来料预检）摆卡槽占位：检测工具放进卡槽在 Q2
    // 20261013 ZJH Q9c 评审 B-M6：只有阶段 1 能挂卡槽（「＋」只在那里）；没生成闭环段 / 复检段时那几列说清楚为什么空（按模板说原因）
    const QString strNoLoopWhy = !def.hasCore() ? QCoreApplication::translate("AsmBoardRows", "只拾取不闭环")
                               : def.strTemplate == assembly::kAsmTemplatePlace ? QCoreApplication::translate("AsmBoardRows", "贴装不闭环")
                                                                                 : QCoreApplication::translate("AsmBoardRows", "设置里关了闭环段");
    // 20261031 ZJH 没生成复检段的原因：只拾取，或设置里关了
    const QString strNoRecheckWhy = !def.hasCore() ? QCoreApplication::translate("AsmBoardRows", "只拾取没有复检")
                                                   : QCoreApplication::translate("AsmBoardRows", "设置里关了复检段");
    for (AsmBoardColumn& c : cols) {           // 20261031 ZJH 逐列看有没有工步
        if (!c.vecItems.isEmpty()) continue;   // 20261013 ZJH 有工步
        if (c.nStage == 1) {                   // 20261031 ZJH 阶段 1：可以挂卡槽
            c.strSlotNote = QCoreApplication::translate("AsmBoardRows", "卡槽：点下面的「挂卡槽」挂来料检测工具（读码、缺陷……）");   // 20261011 ZJH Q2a-T11 卡槽已开放；20261028 ZJH P3-b：按钮字已不带 ＋，说法跟着改
        } else if (c.nStage == 3) {            // 20261031 ZJH 阶段 3：闭环段没生成
            // 20261031 ZJH 说明没生成闭环段的原因
            c.strSlotNote = QCoreApplication::translate("AsmBoardRows", "这个工位没生成闭环段（%1）").arg(strNoLoopWhy);
        } else if (c.nStage == 4) {  // 20261031 ZJH 阶段 4：复检段没生成
            // 20261031 ZJH 说明没生成复检段的原因，也挂不了卡槽
            c.strSlotNote = QCoreApplication::translate("AsmBoardRows", "这个工位没生成复检段（%1）：贴后质检没有工步，也挂不了卡槽").arg(strNoRecheckWhy);
        } else {  // 20261031 ZJH 其余阶段：模板本来就没有
            // 20261031 ZJH 说明这个模板没有这一阶段的工步
            c.strSlotNote = QCoreApplication::translate("AsmBoardRows", "这个工艺模板没有这一阶段的工步");
        }
    }
    return cols;   // 20261010 ZJH 交回
}

// 20261031 ZJH 卡片状态（本轮在跑时）：开跑过的节点按本轮说，没开跑的照上一轮
AsmCardState asmCardState(const QString& strNode, const assembly::AsmTraceEntry* pLast, const QStringList& lstLive) {
    const qsizetype n = lstLive.indexOf(strNode);   // 20261011 ZJH 这一轮开跑了没有
    if (n < 0) return asmCardState(strNode, pLast);   // 20261011 ZJH 没开跑：照上一轮
    AsmCardState s;                                   // 20261011 ZJH 本轮的
    if (n == lstLive.size() - 1) {                    // 20261031 ZJH 是最后一个开跑的
        s.strStatus = QCoreApplication::translate("AsmBoardRows", "进行中");   // 20261011 ZJH 最后一个开跑的：正在跑
        s.eTone = ResultTone::Warn;                   // 20261031 ZJH 琥珀：正在跑
    } else {  // 20261031 ZJH 前面已开跑过的
        s.strStatus = QCoreApplication::translate("AsmBoardRows", "本轮已跑");   // 20261011 ZJH 前面的：跑完了，结论等这一轮收尾
        s.eTone = ResultTone::Dim;                    // 20261031 ZJH 中性：结论等本轮收尾
    }
    return s;   // 20261011 ZJH 交回（耗时与原因等这一轮收尾再给）
}

// 20261031 ZJH 这个节点名是不是阶段门（按主干清单认）
bool asmIsGate(const QString& strNode) {
    // 20261010 ZJH 按主干清单认（不另抄一份门名单，模板改了这里自动跟上）
    // 20261013 ZJH Q9c-T6 裁定 Q9c-R11：拿全部段都生成的定义认（缺省定义没有拾取段，可选段关掉的也认不出）
    static const assembly::AssemblyDef s_defAll = [] {
        assembly::AssemblyDef d;      // 20261013 ZJH 引导对位：核心段都在
        d.sections.bLoop = true;      // 20261013 ZJH 闭环段
        d.sections.bRecheck = true;   // 20261013 ZJH 复检段
        d.sections.bPick = true;      // 20261013 ZJH 拾取段
        return d;                     // 20261031 ZJH 交回全部段都生成的定义
    }();
    for (const assembly::AsmTrunkStep& st : assembly::trunkSteps(s_defAll)) {  // 20261031 ZJH 逐个主干工步看
        if (st.bGate && st.strNode == strNode) return true;   // 20261010 ZJH 是门
    }
    return false;   // 20261010 ZJH 不是
}

// 20261031 ZJH 卡片状态（按上一轮）：状态词、语气、耗时与 NG 原因
AsmCardState asmCardState(const QString& strNode, const assembly::AsmTraceEntry* pLast) {
    AsmCardState s;                                                   // 20261010 ZJH 结果
    const assembly::AsmTraceNode* pNode = nodeOf(pLast, strNode);    // 20261010 ZJH 这一轮的记录
    // 20261010 ZJH 还没有触发 / 这一轮里没有它：「—」
    if (!pNode) {
        s.strStatus = QStringLiteral("—");   // i18n: skip（占位符）
        s.eTone = ResultTone::Dim;           // 20261031 ZJH 中性
        return s;  // 20261031 ZJH 交回占位状态
    }
    judgeNode(*pNode, &s.strStatus, &s.eTone);                                       // 20261010 ZJH 状态词与语气
    if (pNode->status != abi::ToolStatus::Skipped) s.strTime = asmUsText(pNode->nUs);   // 20261010 ZJH 跑了才有耗时
    if (s.eTone == ResultTone::Ng || s.eTone == ResultTone::Warn) s.strWhy = pNode->strErr;   // 20261010 ZJH NG / 失败 / 超时带原因
    return s;   // 20261010 ZJH 交回
}

// 20261102 ZJH 第 2 刀 P1：「拍照定位·对象」卡片顶上的「未设基准」一句（见头文件）
QString asmRefMissingLine(const QString& strNode, const assembly::AssemblyDef& def, const AsmStatusView& view) {
    if (strNode != assembly::trunk::kCapObject || !view.bHasRuntime) return QString();   // 20261102 ZJH 不是这张卡片 / 没装配上：不说
    const QString strNoRef = assembly::asmMissingReference(def, view.vars);              // 20261102 ZJH 第一个还没设基准的目标+对象位置（空 = 都设了）
    if (strNoRef.isEmpty()) return QString();                                            // 20261102 ZJH 都设了
    // 20261102 ZJH 点名位置、说去哪设（点这张卡片，检查器里就是基准段；P3-b 界面文字不用符号图标）
    return QCoreApplication::translate("AsmBoardRows", "未设基准：「%1」——点这张卡片，在检查器「基准」里设").arg(strNoRef);
}

// 20261102 ZJH 第 2 刀 P3：基准十字（见头文件）
QVector<abi::OverlayItem> asmRefOverlays(const assembly::AsmRefPose& ref, const QString& strPosition, int nImageW, int nImageH) {
    const int nLong = std::max(nImageW, nImageH);                                       // 20261102 ZJH 图幅长边
    const double dArm = std::max(20.0, (nLong > 0 ? nLong : 1000) * 0.06);             // 20261102 ZJH 臂长：长边的 6%、至少 20 px
    QVector<abi::OverlayItem> vec;   // 20261102 ZJH 交回的图元
    abi::OverlayItem h;              // 20261102 ZJH 横的一段
    h.kind = abi::OverlayKind::Polyline;   // 20261102 ZJH 折线
    h.color = abi::OverlayColor::Info;     // 20261102 ZJH 信息色（不是判定）
    h.pts = {QPointF(ref.dX - dArm, ref.dY), QPointF(ref.dX + dArm, ref.dY)};   // 20261102 ZJH 过基准点的水平线
    vec << h;                        // 20261102 ZJH 收下
    abi::OverlayItem v = h;          // 20261102 ZJH 竖的一段（同色同种）
    v.pts = {QPointF(ref.dX, ref.dY - dArm), QPointF(ref.dX, ref.dY + dArm)};   // 20261102 ZJH 过基准点的竖直线
    vec << v;                        // 20261102 ZJH 收下
    abi::OverlayItem t;              // 20261102 ZJH 字
    t.kind = abi::OverlayKind::Text;       // 20261102 ZJH 文字
    t.color = abi::OverlayColor::Info;     // 20261102 ZJH 同色
    t.pts = {QPointF(ref.dX + dArm * 0.15, ref.dY - dArm * 0.15)};   // 20261102 ZJH 锚在右上角一点（不压在十字上）
    t.strText = QCoreApplication::translate("AsmBoardRows", "基准 %1").arg(strPosition);   // 20261102 ZJH 点名位置
    vec << t;                        // 20261102 ZJH 收下
    return vec;                      // 20261102 ZJH 交回
}

// 20261031 ZJH 卡片下面的细节行：按节点种类各写各的（拍照位置、抓取位姿、目标 A、偏差、闭环各轮、残差等）
QStringList asmCardLines(const QString& strNode, const AsmStatusView& view, const assembly::AsmTraceEntry* pLast) {
    QStringList lst;   // 20261010 ZJH 逐行
    // 20261010 ZJH 拍照：同一用途的全部位置逐行（点号升序）
    if (strNode == assembly::trunk::kCapTarget || strNode == assembly::trunk::kCapObject) {
        const QMap<int, assembly::AsmMark>& map = (strNode == assembly::trunk::kCapTarget) ? view.vars.mapTargets : view.vars.mapObjects;   // 20261010 ZJH 目标 / 对象
        for (auto it = map.cbegin(); it != map.cend(); ++it) lst << markLine(it.key(), it.value());   // 20261010 ZJH 一个点一行
        lst << asmShotLines(nodeOf(pLast, strNode));   // 20261013 ZJH Q10a-T3 最近一次的节拍
        return lst;  // 20261031 ZJH 交回拍照这几行
    }
    // 20261013 ZJH Q9c-T6 拍料：逐个料 Mark（序号升序）
    if (strNode == assembly::trunk::kCapPart) {
        for (auto it = view.vars.mapParts.cbegin(); it != view.vars.mapParts.cend(); ++it) lst << markLine(it.key(), it.value(), true);   // 20261013 ZJH 一个 Mark 一行
        lst << asmShotLines(nodeOf(pLast, strNode));   // 20261013 ZJH Q10a-T3 最近一次的节拍
        return lst;  // 20261031 ZJH 交回拍料这几行
    }
    // 20261013 ZJH Q9c-T6 拾取求解：最近一次的抓取位姿（用的槽）与料偏差（拾取过才有）；抓取位与示教一句
    if (strNode == assembly::trunk::kPickSolve) {
        const assembly::AsmPickVars& k = view.vars.pick;   // 20261013 ZJH 拾取段的引擎变量
        if (k.bHasLast) {  // 20261031 ZJH 拾取过才有抓取位姿与料偏差
            // 20261031 ZJH 抓取位姿与用的槽
            lst << QCoreApplication::translate("AsmBoardRows", "抓取位姿 %1 · 槽 %2").arg(triple(k.axisLast.dX, k.axisLast.dY, k.axisLast.dD)).arg(k.nLastSlot);
            // 20261031 ZJH 料相对示教的偏差
            lst << QCoreApplication::translate("AsmBoardRows", "料偏差 %1").arg(triple(k.poseLastDev.dX, k.poseLastDev.dY, k.poseLastDev.dDeg));
        }
        lst << asmGripText(k);  // 20261031 ZJH 抓取位与示教了几槽
        return lst;             // 20261031 ZJH 交回拾取这几行
    }
    // 20261011 ZJH Q2a-T3 运动输出：目标轴位 A（算过才有）
    if (strNode == assembly::trunk::kMotionOut) {
        if (!view.vars.bHasOutput) return lst;           // 20261011 ZJH 没算过
        const align::Axis3& a = view.vars.axisOutput;    // 20261011 ZJH A
        // 20261031 ZJH 目标轴位 A
        lst << QCoreApplication::translate("AsmBoardRows", "目标轴位 A %1").arg(triple(a.dX, a.dY, a.dD));
        return lst;  // 20261031 ZJH 交回运动输出这一行
    }
    // 20261011 ZJH Q2a-T3 超限与精度判定：产品偏差 P（算过才有）
    if (strNode == assembly::trunk::kJudge) {
        if (!view.vars.bHasOutput) return lst;           // 20261011 ZJH 没算过
        const align::Pose& p = view.vars.poseProduct;    // 20261011 ZJH P
        // 20261031 ZJH 产品偏差 P
        lst << QCoreApplication::translate("AsmBoardRows", "产品偏差 P %1").arg(triple(p.dX, p.dY, p.dDeg));
        return lst;  // 20261031 ZJH 交回判定这一行
    }
    // 20261010 ZJH 闭环对位：最近一次触发里的子步，一轮一行（「第 1 轮  拍对象 12.0 ms · 计算 0.10 ms · 下发并等到位 175.0 ms」）
    if (strNode == assembly::trunk::kLoop) {
        const assembly::AsmTraceNode* pNode = nodeOf(pLast, strNode);   // 20261010 ZJH 这一轮的记录
        if (!pNode) return lst;                                          // 20261010 ZJH 没有
        QMap<int, QStringList> mapRound;                                 // 20261010 ZJH 轮号 → 子步
        for (const assembly::AsmTraceSub& sub : pNode->vecSub) mapRound[sub.nRound] << QStringLiteral("%1 %2").arg(sub.strStep, asmUsText(sub.nUs));   // i18n: skip（子步名 + 耗时）
        // 20261010 ZJH 按轮号升序
        for (auto it = mapRound.cbegin(); it != mapRound.cend(); ++it) {
            // 20261031 ZJH 一轮一行：第几轮与各子步耗时
            lst << QCoreApplication::translate("AsmBoardRows", "第 %1 轮  %2").arg(it.key()).arg(it.value().join(QStringLiteral(" · ")));
        }
        return lst;  // 20261031 ZJH 交回闭环这几行
    }
    // 20261011 ZJH Q2a-T5 标定走位：最近一次触发里走了几步（每步一个子步）
    if (strNode == assembly::trunk::kCalibWalk) {
        const assembly::AsmTraceNode* pNode = nodeOf(pLast, strNode);   // 20261011 ZJH 这一轮的记录
        if (!pNode || pNode->vecSub.isEmpty()) return lst;               // 20261011 ZJH 没走
        // 20261031 ZJH 走了几步
        lst << QCoreApplication::translate("AsmBoardRows", "走了 %1 步").arg(pNode->vecSub.size());
        return lst;  // 20261031 ZJH 交回标定走位这一行
    }
    // 20261011 ZJH Q2a-T5 标定求解 / 存标定：逐条子步一行（相机或键 + 说明）
    if (strNode == assembly::trunk::kCalibSolve || strNode == assembly::trunk::kCalibSave) {
        const assembly::AsmTraceNode* pNode = nodeOf(pLast, strNode);   // 20261011 ZJH 这一轮的记录
        if (!pNode) return lst;                                          // 20261011 ZJH 没跑
        for (const assembly::AsmTraceSub& sub : pNode->vecSub) lst << QStringLiteral("%1  %2").arg(sub.strStep, sub.strNote);   // i18n: skip（名字 + 说明）
        return lst;  // 20261031 ZJH 交回标定求解 / 存标定这几行
    }
    // 20261010 ZJH 复检：残差（复检过才有）
    if (strNode == assembly::trunk::kRecheck) {
        if (!view.vars.bHasResidual) return lst;          // 20261010 ZJH 没复检过
        const align::Pose& r = view.vars.poseResidual;   // 20261010 ZJH 残差
        // 20261031 ZJH 残差
        lst << QCoreApplication::translate("AsmBoardRows", "残差 %1").arg(triple(r.dX, r.dY, r.dDeg));
        return lst;  // 20261031 ZJH 交回复检这一行
    }
    // 20261010 ZJH 动作：本轮动作与来源
    if (strNode == assembly::trunk::kAction) {
        if (!pLast) return lst;   // 20261010 ZJH 还没有触发
        // 20261031 ZJH 本轮的动作与来源
        lst << QCoreApplication::translate("AsmBoardRows", "本轮：%1（%2）").arg(assembly::actionText(pLast->eAction), assembly::sourceText(pLast->eSource));
        return lst;               // 20261031 ZJH 交回动作这一行
    }
    return lst;   // 20261010 ZJH 门与不认识的节点：没有细节
}

// 20261031 ZJH 动作条右边「最近结果」一句话与语气：没装配、还没动作，或最近一次的动作、判定、闭环次数与偏差
QString asmLastText(const AsmStatusView& view, ResultTone* pTone) {
    ResultTone eTone = ResultTone::Dim;   // 20261010 ZJH 语气
    QString str;                          // 20261010 ZJH 一句话
    if (!view.bHasRuntime) {              // 20261031 ZJH 没装配上
        // 20261010 ZJH 没装配上：动作发不出去，说清楚怎么办
        eTone = ResultTone::Warn;
        str = QCoreApplication::translate("AsmBoardRows", "没装配：启动一次或重装之后才能触发");  // 20261031 ZJH 说要先启动或重装
    } else if (view.last.nReqId == 0) {  // 20261031 ZJH 开机后还没有完成过动作
        // 20261010 ZJH 开机后还没有动作
        str = QCoreApplication::translate("AsmBoardRows", "开机后还没有动作");
    } else {  // 20261031 ZJH 有最近一次完成
        const assembly::AsmCompletion& c = view.last;                       // 20261010 ZJH 最近一次完成
        const QString strAction = assembly::actionText(c.req.eAction);      // 20261010 ZJH 动作名
        if (c.bOk) {  // 20261031 ZJH 判定合格
            eTone = ResultTone::Ok;                                         // 20261010 ZJH 绿
            str = QStringLiteral("%1 OK").arg(strAction);                   // i18n: skip（动作名 + OK）
        } else {                      // 20261031 ZJH 不合格或干不成
            eTone = ResultTone::Ng;   // 20261010 ZJH 红
            // 20261010 ZJH 判不合格（超限 / 没收敛 / 复检超差，PLC 状态 3）说 NG；干不成（PLC 状态 4）只说错误码的话
            const bool bJudged = c.eErr == assembly::AsmErr::OverRun || c.eErr == assembly::AsmErr::NotConverged || c.eErr == assembly::AsmErr::RecheckOutOfTol;
            str = bJudged ? QStringLiteral("%1 NG · %2").arg(strAction, assembly::errText(c.eErr))   // i18n: skip（拼接）
                          : QStringLiteral("%1 · %2").arg(strAction, assembly::errText(c.eErr));      // i18n: skip（拼接）
            if (!c.strErr.isEmpty()) str += QStringLiteral(" · ") + c.strErr;                          // 20261010 ZJH 原因
        }
        if (c.nLoops > 0) str += QStringLiteral(" · ") + QCoreApplication::translate("AsmBoardRows", "闭环 %1 次").arg(c.nLoops);   // 20261010 ZJH 闭环次数
        // 20261010 ZJH 偏差：计算 = 产品偏差；复检 / 全流程 = 残差；20261013 ZJH Q9c-T6 拾取 = 料相对示教的偏差（裁定 Q9c-R14）
        if (c.bHasDev) {
            // 20261031 ZJH 偏差的名字：计算为产品偏差，拾取为料偏差，其余为残差
            const QString strName = c.req.eAction == assembly::AsmAction::Compute ? QCoreApplication::translate("AsmBoardRows", "产品偏差")
                                    : c.req.eAction == assembly::AsmAction::Pick  ? QCoreApplication::translate("AsmBoardRows", "料偏差")
                                                                                   : QCoreApplication::translate("AsmBoardRows", "残差");
            str += QStringLiteral(" · %1 %2").arg(strName, triple(c.poseDev.dX, c.poseDev.dY, c.poseDev.dDeg));   // i18n: skip（拼接）
        }
    }
    if (pTone) *pTone = eTone;   // 20261010 ZJH 交回语气
    return str;                  // 20261010 ZJH 交回文字
}

// 20261031 ZJH 动作条的状态词与语气：没接上、没装配、产线停着、忙（或被谁占用）、空闲
QString asmStateText(const AsmStatusView& view, bool bHooked, ResultTone* pTone) {
    ResultTone eTone = ResultTone::Warn;   // 20261010 ZJH 除了「空闲」都是要人留意的
    QString str;                           // 20261010 ZJH 状态词
    // 20261010 ZJH 按先后：没接上 → 没装配 → 产线停着 → 忙 → 空闲
    if (!bHooked) {
        str = QCoreApplication::translate("AsmBoardRows", "没接上");                         // 20261010 ZJH 无头 / 测试宿主
    } else if (!view.bHasRuntime) {  // 20261031 ZJH 接上了但没装配
        str = QCoreApplication::translate("AsmBoardRows", "没装配");                         // 20261010 ZJH 装配失败或还没装
    } else if (!view.bLineRunning) {  // 20261031 ZJH 装配上了但产线没在跑
        str = QCoreApplication::translate("AsmBoardRows", "产线停着（先按顶栏「启动」）");   // 20261010 ZJH 装上了没起：动作发不出去
    } else if (view.bBusy) {  // 20261031 ZJH 有动作在跑或被借走
        // 20261012 ZJH Q6 评审 B-I3：被借走的点名借用者（「精度体检占用」）——操作员要知道 PLC 动作为什么一直回忙、找谁停
        str = view.strBorrower.isEmpty() ? QCoreApplication::translate("AsmBoardRows", "忙")   // 20261010 ZJH 有动作在跑
                                         : QCoreApplication::translate("AsmBoardRows", "%1占用").arg(view.strBorrower);
    } else {  // 20261031 ZJH 空闲
        str = QCoreApplication::translate("AsmBoardRows", "空闲");                           // 20261010 ZJH 可以发
        eTone = ResultTone::Ok;  // 20261031 ZJH 只有空闲是绿
    }
    if (pTone) *pTone = eTone;   // 20261010 ZJH 交回语气
    return str;                  // 20261010 ZJH 交回
}

// 20261031 ZJH 抓取位与示教一句：抓取位记没记（记了带位姿与时刻）、示教过几槽
QString asmGripText(const assembly::AsmPickVars& pick) {
    int nTaught = 0;   // 20261013 ZJH 示教过的槽数
    for (const assembly::AsmPickTeach& t : pick.vecSlots) {  // 20261031 ZJH 数示教过的槽
        if (t.bValid) ++nTaught;   // 20261013 ZJH 这一槽示教过
    }
    // 20261013 ZJH 记下的抓取位：位姿与时刻（示教用掉就清，裁定 Q9c-R5）
    const QString strGrip = pick.bHasGrip
                                ? QCoreApplication::translate("AsmBoardRows", "抓取位已记 %1 %2")
                                      .arg(triple(pick.axisGrip.dX, pick.axisGrip.dY, pick.axisGrip.dD),
                                           QDateTime::fromMSecsSinceEpoch(pick.nGripMs).toString(QStringLiteral("HH:mm:ss")))   // i18n: skip（时刻格式）
                                : QCoreApplication::translate("AsmBoardRows", "抓取位没记");
    return QCoreApplication::translate("AsmBoardRows", "%1 · 已示教 %2 槽").arg(strGrip).arg(nTaught);   // 20261013 ZJH 交回
}

// 20261031 ZJH 现在能不能发动作
bool asmCanFire(const AsmStatusView& view) {
    return view.bHasRuntime && view.bLineRunning && !view.bBusy;   // 20261010 ZJH 装配上、产线在跑、不忙
}

// 20261031 ZJH 追踪列表一行：时刻、动作、来源、结果与语气、耗时
AsmTraceListRow asmTraceListRow(const assembly::AsmTraceEntry& e) {
    AsmTraceListRow r;   // 20261010 ZJH 结果
    r.strTime = e.nWallMs > 0 ? QDateTime::fromMSecsSinceEpoch(e.nWallMs).toString(QStringLiteral("HH:mm:ss")) : QStringLiteral("—");   // i18n: skip（时刻格式）
    r.strAction = assembly::actionText(e.eAction);   // 20261010 ZJH 动作
    r.strSource = assembly::sourceText(e.eSource);   // 20261010 ZJH 来源
    // 20261010 ZJH 结果：等帧超时没跑 / 被中止 / OK / NG
    if (!e.bHasFrame) {
        r.strResult = QCoreApplication::translate("AsmBoardRows", "没跑");     // 20261010 ZJH 等帧超时，一个节点都没跑
        r.eTone = ResultTone::Warn;  // 20261031 ZJH 琥珀
    } else if (e.bAborted) {         // 20261031 ZJH 被中止
        r.strResult = QCoreApplication::translate("AsmBoardRows", "被中止");   // 20261010 ZJH 停工位 / 中枢中止
        r.eTone = ResultTone::Dim;   // 20261031 ZJH 中性
    } else if (e.bOk) {              // 20261031 ZJH 合格
        r.strResult = QStringLiteral("OK");                                    // 20261010 ZJH 合格
        r.eTone = ResultTone::Ok;    // 20261031 ZJH 绿
    } else {  // 20261031 ZJH 不合格或干不成
        r.strResult = QStringLiteral("NG");                                    // 20261010 ZJH 不合格 / 干不成
        r.eTone = ResultTone::Ng;    // 20261031 ZJH 红
    }
    r.strCost = e.bHasFrame ? asmUsText(e.nTotalUs) : QStringLiteral("—");   // i18n: skip（占位符）
    return r;   // 20261010 ZJH 交回
}

// 20261031 ZJH 时间轴的条：跑过的工步各一条、子步跟在后面，并交回最晚结束时刻作满刻度
QVector<AsmTimelineBar> asmTimelineBars(const assembly::AsmTraceEntry& e, qint64* pSpanUs) {
    QVector<AsmTimelineBar> vec;   // 20261010 ZJH 结果
    qint64 nSpan = 0;              // 20261010 ZJH 最晚结束时刻
    // 20261010 ZJH 按执行顺序：跑了的工步一条，复合节点的子步跟在它后面
    for (const assembly::AsmTraceNode& n : e.vecNodes) {
        if (n.nStartUs < 0 || asmIsGate(n.strNode)) continue;   // 20261010 ZJH 没跑的、门：不上轴
        AsmTimelineBar b;              // 20261010 ZJH 工步这一条
        b.strLabel = n.strNode;        // 20261010 ZJH 标签
        b.nStartUs = n.nStartUs;       // 20261010 ZJH 开始偏移
        b.nUs = n.nUs;                 // 20261010 ZJH 耗时
        QString strWord;               // 20261010 ZJH 状态词
        judgeNode(n, &strWord, &b.eTone);              // 20261031 ZJH 状态词与语气与卡片同一口径
        b.strNote = n.strErr.isEmpty() ? strWord : QStringLiteral("%1 · %2").arg(strWord, n.strErr);   // i18n: skip（拼接）
        vec.push_back(b);              // 20261031 ZJH 收下工步这一条
        nSpan = std::max(nSpan, n.nStartUs + n.nUs);   // 20261010 ZJH 更新最晚结束
        // 20261010 ZJH 子步（闭环对位的每轮拍对象 / 计算 / 下发并等到位）
        for (const assembly::AsmTraceSub& sub : n.vecSub) {
            AsmTimelineBar c;                                                                                          // 20261010 ZJH 子步这一条
            // 20261010 ZJH 标签；20261014 ZJH Q10a 评审 B-M1：轮次 0（拍照节点的逐位置子步不分轮）只写子步名
            c.strLabel = sub.nRound > 0 ? QCoreApplication::translate("AsmBoardRows", "第 %1 轮 · %2").arg(sub.nRound).arg(sub.strStep) : sub.strStep;
            c.nStartUs = sub.nStartUs;                                                                                 // 20261010 ZJH 开始偏移
            c.nUs = sub.nUs;                                                                                           // 20261010 ZJH 耗时
            c.bSub = true;                                                                                             // 20261010 ZJH 缩进画
            c.eTone = sub.bOk ? ResultTone::Ok : ResultTone::Ng;                                                       // 20261010 ZJH 子步结论
            c.strNote = sub.strNote;                                                                                   // 20261010 ZJH 偏差、轴位、失败原因
            vec.push_back(c);  // 20261031 ZJH 收下子步这一条
            nSpan = std::max(nSpan, sub.nStartUs + sub.nUs);   // 20261010 ZJH 更新最晚结束
        }
    }
    if (pSpanUs) *pSpanUs = nSpan;   // 20261010 ZJH 交回满刻度
    return vec;                      // 20261010 ZJH 交回
}

// 20261031 ZJH 拍照节点的两行：逐位置的出帧时延，以及各位置帧到达时刻最晚减最早的偏差
QStringList asmShotLines(const assembly::AsmTraceNode* pNode) {
    QStringList lst;   // 20261013 ZJH 交回的行
    if (!pNode || pNode->vecSub.isEmpty()) return lst;   // 20261013 ZJH 最近一次没跑这个节点 / 没有戳过相机（文件来源）
    QStringList lstLat;          // 20261013 ZJH 逐位置「位置 时延」
    qint64 nFrameMin = 0;        // 20261013 ZJH 最早的帧时刻（偏移；0 = 还没有）
    qint64 nFrameMax = 0;        // 20261013 ZJH 最晚的
    int nFrames = 0;             // 20261013 ZJH 拿到帧的位置数
    for (const assembly::AsmTraceSub& s : pNode->vecSub) {  // 20261031 ZJH 逐个位置的子步
        if (!s.bOk) {   // 20261013 ZJH 戳了没出帧
            // 20261031 ZJH 记下这个位置没出帧
            lstLat << QCoreApplication::translate("AsmBoardRows", "%1 没出帧").arg(s.strStep);
            continue;
        }
        lstLat << QStringLiteral("%1 %2").arg(s.strStep, asmUsText(s.nUs));   // i18n: skip（位置名 + 耗时）
        const qint64 nFrame = s.nStartUs + s.nUs + 1;   // 20261013 ZJH 帧到达的偏移（+1：偏移 0 也算拿到）
        nFrameMin = nFrames == 0 ? nFrame : std::min(nFrameMin, nFrame);      // 20261031 ZJH 第一个到的作初值，后面取更早的
        nFrameMax = std::max(nFrameMax, nFrame);        // 20261031 ZJH 记下最晚到的
        ++nFrames;  // 20261031 ZJH 拿到帧的位置数加一
    }
    // 20261031 ZJH 第一行：逐位置时延
    lst << QCoreApplication::translate("AsmBoardRows", "出帧 %1").arg(lstLat.join(QStringLiteral(" · ")));
    // 20261014 ZJH Q10a 评审 B-M7：尾行只留偏差——节点耗时卡片头上已有（还含读轴位、写变量），与工步输出 shotMs 的「整拍耗时」不是一段时间
    lst << QCoreApplication::translate("AsmBoardRows", "偏差 %1").arg(nFrames > 0 ? asmUsText(nFrameMax - nFrameMin) : QStringLiteral("—"));
    return lst;  // 20261031 ZJH 交回两行
}

// 20261031 ZJH 微秒写成毫秒文字
QString asmUsText(qint64 nUs) {
    const double dMs = static_cast<double>(nUs) / 1000.0;   // 20261010 ZJH 微秒 → 毫秒
    // 20261010 ZJH ≥ 1 ms 一位小数，不到 1 ms 两位（门、计算这类几十微秒的也看得出来）
    return QStringLiteral("%1 ms").arg(dMs, 0, 'f', dMs >= 1.0 ? 1 : 2);   // i18n: skip（数字 + 单位）
}

// 20261031 ZJH 卡槽卡片：标题、位置与挂法一行、状态（占位 / 跳过 / OK·NG / 失败）
AsmSlotCardView asmSlotCard(const assembly::AsmSlot& slot, const QString& strToolDisplay, const vision::NodeBrief* pBrief) {
    AsmSlotCardView v;   // 20261011 ZJH 结果
    // 20261031 ZJH 标题：卡槽名与工具显示名（没有显示名用类型）
    v.strTitle = QCoreApplication::translate("AsmBoardRows", "%1 · %2").arg(slot.strName, strToolDisplay.isEmpty() ? slot.strToolType : strToolDisplay);
    // 20261011 ZJH 一行：位置 · 挂法（只记录的写明挂在记录工位）
    v.strLine = slot.eMode == assembly::AsmSlotMode::Affect
                    ? QCoreApplication::translate("AsmBoardRows", "%1 · 影响回复").arg(slot.strPosition)
                    : QCoreApplication::translate("AsmBoardRows", "%1 · 只记录（记录工位）").arg(slot.strPosition);
    // 20261011 ZJH 状态：没有记录「—」
    if (!pBrief) {
        v.state.strStatus = QStringLiteral("—");   // i18n: skip（占位符）
        v.state.eTone = ResultTone::Dim;           // 20261031 ZJH 中性
        return v;  // 20261031 ZJH 交回占位状态
    }
    // 20261011 ZJH 跳过（阶段门关着、或上游不适用）：中性；被引擎判了不合格的跳过按 NG
    if (pBrief->status == abi::ToolStatus::Skipped) {
        if (vision::skippedButNg(pBrief->status, pBrief->bOk, pBrief->skipReason)) {  // 20261031 ZJH 被引擎判了不合格的跳过
            v.state.strStatus = QStringLiteral("NG");   // i18n: skip（判定词）
            v.state.eTone = ResultTone::Ng;             // 20261031 ZJH 按 NG 显示
            v.state.strWhy = pBrief->strError;          // 20261031 ZJH 带上原因
        } else {  // 20261031 ZJH 普通的跳过
            // 20261031 ZJH 写「跳过」
            v.state.strStatus = QCoreApplication::translate("AsmBoardRows", "跳过");
            v.state.eTone = ResultTone::Dim;            // 20261031 ZJH 中性
        }
        return v;  // 20261031 ZJH 交回跳过状态
    }
    // 20261011 ZJH 跑成了：看自己的判定
    if (pBrief->status == abi::ToolStatus::Ok) {
        v.state.strStatus = pBrief->bOk ? QStringLiteral("OK") : QStringLiteral("NG");   // i18n: skip（判定词）
        v.state.eTone = pBrief->bOk ? ResultTone::Ok : ResultTone::Ng;                   // 20261031 ZJH 绿或红
        if (!pBrief->bOk) v.state.strWhy = pBrief->strError;   // 20261011 ZJH NG 带原因
        v.state.strTime = asmUsText(pBrief->nUs);              // 20261011 ZJH 耗时
        return v;  // 20261031 ZJH 交回跑成的状态
    }
    // 20261011 ZJH 没跑成（失败 / 配置错 / 超时……）：失败，带原因
    v.state.strStatus = QCoreApplication::translate("AsmBoardRows", "失败");
    v.state.eTone = ResultTone::Ng;  // 20261031 ZJH 红
    v.state.strWhy = pBrief->strError;  // 20261031 ZJH 带上原因
    return v;   // 20261011 ZJH 交回
}

// 20261031 ZJH 卡槽挂在哪个工位：只记录挂记录工位，影响回复挂位置工位
QString asmSlotHost(const QString& strAsm, const assembly::AssemblyDef& def, const assembly::AsmSlot& slot) {
    if (slot.eMode == assembly::AsmSlotMode::Record) return assembly::recordStationName(strAsm, slot.strPosition);   // 20261011 ZJH 记录工位
    const assembly::AsmPosition* pPos = def.positionNamed(slot.strPosition);   // 20261011 ZJH 位置
    return pPos ? pPos->strStation : assembly::positionStationName(strAsm, slot.strPosition);   // 20261011 ZJH 位置工位（表里没写按规则）
}

// 20261031 ZJH 新卡槽名：基名没撞就用，撞了依次加 2、3……直到不撞
QString asmSlotNewName(const assembly::AssemblyDef& def, const QString& strBase) {
    // 20261011 ZJH 不能用的名字：已有卡槽、固定节点（图像源、各位置的定位节点、拍照阶段、两个阶段门）
    QSet<QString> setTaken{assembly::slotnode::kImage, assembly::slotnode::kShotPhase, assembly::slotnode::kGateIncoming, assembly::slotnode::kGateRecheck};
    for (const assembly::AsmSlot& s : def.vecSlots) setTaken.insert(s.strName);  // 20261031 ZJH 已有卡槽名
    for (const assembly::AsmPosition& p : def.vecPositions) setTaken.insert(p.strMarkNode);  // 20261031 ZJH 各位置的定位节点名
    if (!setTaken.contains(strBase)) return strBase;   // 20261011 ZJH 没撞：就用它
    for (int k = 2;; ++k) {  // 20261031 ZJH 从 2 起加序号，必能找到一个空着的
        const QString str = strBase + QString::number(k);   // 20261011 ZJH 加序号
        if (!setTaken.contains(str)) return str;            // 20261031 ZJH 不撞就用它
    }
}

// 20261031 ZJH 卡槽的缺省挂法：读码类与 OCR 影响回复，其余只记录
assembly::AsmSlotMode asmSlotDefaultMode(const QString& strToolType) {
    // 20261011 ZJH 读码识别类（工具目录的「读码识别」）：读不出来就是这件不能用，缺省影响回复；其余缺省只记录。
    // 20261027 ZJH A1（裁定 A1-3）：OCR 搬进「AI」类后照旧影响回复（按类型点名：同类的三个深度学习工具照旧只记录）
    const bool bAffect = ToolCatalog::info(strToolType).category == ToolCategory::Code || strToolType == QLatin1String("Ocr");
    return bAffect ? assembly::AsmSlotMode::Affect : assembly::AsmSlotMode::Record;  // 20261031 ZJH 交回挂法
}

// 20261031 ZJH 挂卡槽时列不列这个工具：测量、读码识别、匹配、AI 四类
bool asmSlotToolOffered(const ToolInfo& ti) {
    if (ti.bHiddenByDefault) return false;   // 20261027 ZJH 缺省隐藏的不列
    // 20261031 ZJH 只列这四类
    return ti.category == ToolCategory::Measure || ti.category == ToolCategory::Code || ti.category == ToolCategory::Match || ti.category == ToolCategory::Ai;
}

// 20261031 ZJH 卡槽的缺省位置：第一个对象位置，没有就第一个非标定点的位置
QString asmSlotDefaultPosition(const assembly::AssemblyDef& def) {
    for (const assembly::AsmPosition& p : def.vecPositions) {         // 20261031 ZJH 先找对象位置
        if (p.eRole == assembly::AsmRole::Object) return p.strName;   // 20261011 ZJH 第一个对象位置
    }
    // 20261011 ZJH 没有对象位置：第一个（20261012 ZJH Q9b-T3 跳过标定点：卡槽不许挂在它上面）
    for (const assembly::AsmPosition& p : def.vecPositions) {
        if (p.eRole != assembly::AsmRole::Calib) return p.strName;  // 20261031 ZJH 不是标定点就用它
    }
    return QString();  // 20261031 ZJH 一个可用的位置都没有
}

// 20261031 ZJH 卡槽挂好后的提示：挂到哪、输入图与跟随哪个定位节点、影响回复还是只记录
QString asmSlotMountedHint(const assembly::AssemblyDef& def, const assembly::AsmSlot& slot) {
    const assembly::AsmPosition* pPos = def.positionNamed(slot.strPosition);   // 20261011 ZJH 位置
    const QString strMark = pPos ? pPos->strMarkNode : QStringLiteral("Mark");   // i18n: skip（节点名是数据）
    const QString strImage = assembly::slotnode::kImage + QStringLiteral(".image");   // i18n: skip（结果表键）
    // 20261011 ZJH 影响回复挂在位置工位；只记录挂在记录工位
    if (slot.eMode == assembly::AsmSlotMode::Affect) {
        // 20261031 ZJH 影响回复：说明判 NG 时这个位置定位失败
        return QCoreApplication::translate("AsmBoardRows", "已挂到位置「%1」：输入图 = %2，跟随 = %3（影响回复：判 NG 时这个位置拍照定位失败）")
            .arg(slot.strPosition, strImage, strMark);
    }
    // 20261031 ZJH 只记录：说明结果进记录库与 NG 图，不改回复
    return QCoreApplication::translate("AsmBoardRows", "已挂到位置「%1」的记录工位：输入图 = %2，跟随 = %3（只记录：结果进记录库与 NG 图，不改回复）")
        .arg(slot.strPosition, strImage, strMark);
}

}  // namespace quartz::ui
