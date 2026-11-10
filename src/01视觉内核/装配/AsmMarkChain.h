#pragma once
// ============================================================================
// 20261109 ZJH 对位 Mark 工具链（设计 docs/superpowers/specs/2026-11-09-quartz-mark-tool-chain-design.md；用户 11-09「海康对位能组合不同算法工具，
// 然后选择数据对位，我们的也要能」）：位置工位里 Mark 后面挂一串现有工具（都跟 Mark 发的基准走），链尾一个「Mark 取数」节点选点与角度。
// 链在流程里（方案级，用户 11-09 拍板「跟方案」）；位置表不加键——位置工位里有取数节点，端口就读它，没有照旧读 Mark（老方案一个字节不变）。
// 链是一条直线：Mark → 工具 1 → 工具 2 → … → Mark 取数（同检测工位免连线的工具流程）；卡槽门挂在 Mark 旁边另一支，不在链上。
// 本文件只放纯逻辑（流程上的查询与编辑），装配库、端口（10应用）、界面共用一份口径
// ============================================================================
#include "Flow.h"       // vision::Flow
#include "ParamSet.h"   // abi::ParamSet

#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::assembly {

// 20261109 ZJH 取数节点的类型名与固定节点名（节点名是数据：改名 = 改方案格式；同 slotnode 那几个固定名）
inline const QString kMarkPickType = QStringLiteral("MarkPick");
inline const QString kMarkPickNode = QStringLiteral("Mark 取数");   // i18n: skip（节点名是数据）

// 20261109 ZJH 端口读哪个节点：流程里有叫「Mark 取数」、类型是 MarkPick 的节点就读它（链尾选好的点与角度），否则读定位节点 strMarkNode
QString asmMarkReadNode(const vision::Flow& flow, const QString& strMarkNode);

// 20261109 ZJH strNode 的全部上游节点（不含它自己），按执行先后排（Flow::topoOrder：同层按名字字典序）——
// 端口在取数节点没跑时按这个顺序找第一个失败的工具点名；流程成环 / 节点不在交回空
QStringList asmMarkUpstream(const vision::Flow& flow, const QString& strNode);

// ---- 20261109 ZJH P2：链上能挂的工具与它们出什么 ----

// 20261109 ZJH 「加工具」菜单的一项：节点类型、节点名前缀（数据，不译）、刚加上时的参数（二次匹配在粗定位附近小框里找、几何运算求交点）
struct AsmChainKind {
    QString       strKey;    // 菜单项的键（界面按它取显示名）：findLine / intersect / circle / rect / corner / blob / fineShape / fineNcc / fineDeform / caliper
    QString       strType;   // 节点类型
    QString       strBase;   // 节点名前缀（「找圆」→ 找圆1、找圆2……）
    abi::ParamSet psInit;    // 刚加上时的参数（只写要改缺省的键；其余由节点按规格补）
};
// 20261109 ZJH 菜单顺序：找线 + 交点 / 中点（海康最常用）、四种几何、三种二次匹配、卡尺（用户 11-09 拍板首批全上）
const QVector<AsmChainKind>& asmMarkChainKinds();
// 20261109 ZJH 按键取一项（认不得交回假）
bool asmMarkChainKind(const QString& strKey, AsmChainKind* pOut);

// 20261109 ZJH 一种工具在取数里能被选成什么：出不出点（按点）、角度字段（空 = 不出）、按坐标能选的数值字段（列在前、行在后）
struct AsmChainOutputs {
    bool        bPoint = false;   // 能当点（匹配中心、圆心、矩形中心、顶点、交点、最大斑、卡尺边对中点、线段中点）
    QString     strAngle;         // 角度字段（angle / phi / dir；空 = 不出角度）
    QStringList lstCoords;        // 按坐标可选的字段（如卡尺 edge1Col / edge1Row）
};
// 20261109 ZJH 按节点类型给（认不得 = 什么都不出）
AsmChainOutputs asmChainOutputs(const QString& strType);
// 20261109 ZJH 评审重要 3：能不能当几何运算的元素——找线（当线）或出 row / col 的工具（当点）；卡尺只出边坐标，不行
bool asmChainGeoElementOk(const QString& strType);

// ---- 20261109 ZJH P2：链的查询与编辑（全在一份流程上，失败流程不动）----

// 20261109 ZJH 链上的工具：Mark 打头、按执行顺序，不含取数节点、图像源和旁边挂的卡槽支；没有取数节点 = 只有 Mark
QStringList asmMarkChainTools(const vision::Flow& flow, const QString& strMark);
// 20261109 ZJH 取数节点的缺省参数：点取 Mark，角度取 Mark 自己的角度字段（Mark 不出角度 = 不要角度）——第一次加工具时结果与加之前一样
abi::ParamSet asmMarkPickDefaults(const QString& strMarkType, const QString& strMark);
// 20261109 ZJH 加一个工具：接在链尾（取数节点前面）；还没有取数节点就一并建上（缺省读 Mark）。名字 = 前缀 + 没用过的最小序号，*pNew 交回
bool asmMarkChainAdd(vision::Flow* pFlow, const QString& strMark, const QString& strMarkType, const AsmChainKind& kind, QString* pNew, QString* pErr);
// 20261109 ZJH 删链上一个工具（Mark 与取数节点不能删）：前后接上；取数 / 几何运算里引用它的改掉（点退回 Mark、角度退回 Mark 的、几何运算的元素清空）；
// 删完链上只剩 Mark 就把取数节点也删了（回到老样子）
bool asmMarkChainRemove(vision::Flow* pFlow, const QString& strMark, const QString& strMarkType, const QString& strNode, QString* pErr);
// 20261109 ZJH 设取数：五个引用键整份换（没给的键清空）；引用的节点必须在链上（按坐标 / 角度的字段要是那种工具出的）
bool asmMarkChainSetPick(vision::Flow* pFlow, const QString& strMark, const abi::ParamSet& psRefs, QString* pErr);
// 20261109 ZJH 设链上一个几何运算：元素 A / B 取链上哪两个工具、算什么（intersect 两线交点 / midpoint 两点中点）；类型按工具定（拟合直线 = 线，其余 = 点）
bool asmMarkChainSetGeo(vision::Flow* pFlow, const QString& strMark, const QString& strNode, const QString& strA, const QString& strB,
                        const QString& strMeasure, QString* pErr);
// 20261109 ZJH Mark 换了类型（位置表改了定位方式）：取数里「Mark.旧角度字段」换成新类型的角度字段（新类型不出角度就清掉）。交回动没动
bool asmMarkPickReconcile(vision::Flow* pFlow, const QString& strMark, const QString& strMarkType);
// 20261109 ZJH 一句话说清这个位置的组合（卡片、审计用）：「形状匹配 + 找圆1 → 点 找圆1、角度 Mark」；没有链交回空
QString asmMarkChainSummary(const vision::Flow& flow, const QString& strMark);

}   // namespace quartz::assembly
