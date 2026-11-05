#pragma once
// ============================================================================
// 20261011 ZJH Q2d：群组（MERLIC「组合 / 取消组合」；设计 docs/superpowers/specs/2026-10-11-quartz-q2d-merlic-edit-design.md §4）。
//
// 群组只是**显示与编辑的单位**：工具流程里收成一摞、工作区里当一个工具改。放在 Flow.extra["groups"] = [{name, members[]}]——
// 跟着流程走、老程序原样往返；引擎、体检、主从指纹、试跑拓扑一概不看它。规则（纯函数，组合前查、读入时修）：
//   · 成员 ≥ 2、都在流程里、一个节点最多在一个群组里（不套组）；
//   · 群组名与节点名、别的群组名都不撞（工具流程按名字认方框）；缺省「组合」「组合2」…；
//   · **凸**：任意两个成员之间的路不经过组外节点——MERLIC「组合会丢连接就不让组」在有向无环图上的说法（否则收成一个点以后，
//     组外那个节点既在组前又在组后，排不出上下）。
// ============================================================================
#include <QJsonObject>   // 20261029 ZJH 全仓审核 A2-15：群组项的原文
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::vision {

class Flow;

// 20261011 ZJH Flow.extra 里装群组的键
inline constexpr const char* kGroupsKey = "groups";

// 20261011 ZJH 一个群组
struct FlowGroup {
    QString     strName;      // 群组名（与节点名同一个名字空间）
    QStringList lstMembers;   // 成员节点名（按组合时的顺序）
    // 20261029 ZJH 全仓审核 A2-15：读进来时的整项原文（同开放项 ExposeItem::objRaw）——写回时以它为底、再盖上 name / members，
    // 本版本不认识的键（新版本按 ADR 0010 不升格式版本加的显示用键）原样保留。新建的群组为空对象
    QJsonObject objRaw;       // 20261029 ZJH 群组项原文（新建的为空）
};

QVector<FlowGroup> flowGroups(const Flow& flow);                                   // 读（坏条目跳过；不修）
void setFlowGroups(Flow& flow, const QVector<FlowGroup>& vecGroups);               // 整份写（空 = 删键：没有群组的流程逐字节不变）
QString groupOf(const Flow& flow, const QString& strNode);                         // 节点所在的群组名（不在 = 空）
bool canGroup(const Flow& flow, const QStringList& lstNodes, QString* pWhy);        // 这几个能不能组成一个新群组（不能：*pWhy 说原因）
QString nextGroupName(const Flow& flow);                                           // 缺省名（「组合」「组合2」…，不撞节点与群组）
bool sanitizeGroups(Flow& flow);                                                   // 修：成员不在的去掉、重复的留第一个组、剩不到 2 个的解散；改了返回真
void renameInGroups(Flow& flow, const QString& strOld, const QString& strNew);     // 节点改名：成员名跟着改
void removeFromGroups(Flow& flow, const QString& strNode);                         // 节点删了：从成员里去掉（剩不到 2 个解散）
// 20261029 ZJH 审核 A8-3：插到群组之后的锚点 = 群组里拓扑序最后一个成员（没有别的成员在它下游，新工具接在它后面群组照样凸）。
// 工具流程的右键 / 拖放（ToolFlowView::anchorOf）与工具库双击 / 「添加工具」（planToolInsert）共用这一个口径，别各算各的
QString groupTailMember(const Flow& flow, const QStringList& lstMembers);           // 成员表里拓扑序最后一个（空表 = 空；排不出序退到表里最后一个）
QString insertAnchorFor(const Flow& flow, const QString& strNode);                  // 节点在群组里 → 那个群组的 groupTailMember；不在 → 原样

}   // namespace quartz::vision
