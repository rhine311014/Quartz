#pragma once
// ============================================================================
// 20261011 ZJH Q2b-T2 工具工作区的连接逻辑（设计 docs/superpowers/specs/2026-10-11-quartz-q2b-inspection-editor-design.md §3、§4.2、§4.3）：
// 插入工具的计划（插到哪个工具下面、自动连哪张图）、参数侧与结果侧的连接候选、引用值的改写、断开后边的去留——全是纯函数。
// 编辑器（FlowEditController）按这里的结果拼撤销宏；工作区（ToolWorkspace）按这里的结果出菜单与页签。
// 判据一律与现有体检同一份（refNeedOf / fieldFits / refSlotsFor / referencedTargets），不另起一套
// ============================================================================
#include "FieldPicker.h"    // FieldCand：候选的一行
#include "Flow.h"
#include "NodeRefCheck.h"   // RefNeed
#include "NodeRefs.h"       // NodeRefFormat
#include "ParamSet.h"       // 20261101 ZJH F2：fixtureAutoSource 交回要写的参数
#include "ToolRegistry.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::ui {

// 20261011 ZJH 插入一个工具的计划（设计 §3）
struct ToolInsertPlan {
    QString strAnchor;          // 锚点：新工具接在它后面（选中的工具；20261029 ZJH 选中的在群组里 = 群组拓扑序最后一个成员；没选中 = 拓扑序最后一个；流程空 = 空）
    bool bTakesImage = false;   // 新工具吃不吃图
    QString strImageKey;        // 吃图时的输入图「节点.字段」：从锚点往上游找最近的出图节点（没有 = 空，留规格缺省）
};
// 20261011 ZJH 出插入计划。strSelected 不在流程里按没选中处理
ToolInsertPlan planToolInsert(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strType, const QString& strSelected);

// 20261011 ZJH 工作区上的一个参数连接器（页签）
struct ParamConnector {
    QString strKey;                                                // 参数键
    QString strLabel;                                              // 参数显示名（插件原文；上屏时再按界面语言译）
    vision::NodeRefFormat format = vision::NodeRefFormat::FieldRef;   // 引用格式
    vision::RefNeed need = vision::RefNeed::Numeric;               // 这个参数要什么
    bool bImage = false;                                           // 输入图（画图标页签）
    QString strValue;                                              // 此刻的有效值（按规格补了缺省）
    bool bUnset = false;                                           // 没连上 / 连的东西不在（页签标黄）
};
// 20261011 ZJH 一个工具的参数连接器：本类型登记的引用槽里能在工作区连的（输入图、整节点、点名列表、单个字段；整表类不列），此刻面板上露着的
QVector<ParamConnector> paramConnectors(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strNode);

// 20261011 ZJH 参数侧「连接自…」的候选：除自己和自己的全部下游以外的工具（连上不会成环）里，这个参数接得住的结果；
// 整节点引用只列工具（字段空）；点名列表只列出「通过」的工具。按拓扑序
QVector<FieldCand> paramSources(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strNode, const QString& strKey);

// 20261011 ZJH 结果侧「连接至…」的一个候选
struct ResultTarget {
    QString strNode;                                                // 目标工具
    QString strKey;                                                 // 目标参数键
    QString strKeyLabel;                                            // 目标参数显示名
    vision::NodeRefFormat format = vision::NodeRefFormat::FieldRef;    // 目标参数的格式
};
// 20261011 ZJH 结果侧「连接至…」的候选：除自己和自己的全部上游以外的工具里，能接这个结果的参数（整节点引用不列：它们不吃某个字段）。按拓扑序、槽的登记顺序
QVector<ResultTarget> resultTargets(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strNode, const QString& strField);

// 20261011 ZJH Q2d-T11：群组里某个成员的参数「连接自…」候选——只列组外的，且不在群组下游（接了它就夹在成员中间，群组收不起来；MERLIC：只能连组外的前序）
QVector<FieldCand> groupParamSources(const vision::Flow& flow, const vision::ToolRegistry& registry, const QStringList& lstMembers,
                                     const QString& strMember, const QString& strKey);
// 20261011 ZJH Q2d-T11：群组里某个成员的结果「连接至…」候选——只列组外的，且不在群组上游
QVector<ResultTarget> groupResultTargets(const vision::Flow& flow, const vision::ToolRegistry& registry, const QStringList& lstMembers,
                                         const QString& strMember, const QString& strField);

// 20261011 ZJH 触发器「+」的候选：除自己、自己的下游、已经直接连到它的以外的工具。按拓扑序
QStringList triggerSources(const vision::Flow& flow, const QString& strNode);

// 20261011 ZJH Q2d：条件 strGate 的「条件」支（bElse 假）/「默认」支（bElse 真）能连到谁：除自己、自己的上游（连上成环）、
// 已在这一支上直连的以外的工具（在另一支上连着的留着——选它 = 原位改挂）。strGate 不是条件给空。按拓扑序
QStringList gateTargets(const vision::Flow& flow, const QString& strGate, bool bElse);

// 20261011 ZJH 连上之后参数的新值：单个字段 / 输入图写「源.字段」，整节点写「源」，点名列表追加「源」（已有不重复）
QString refValueAfterConnect(vision::NodeRefFormat format, const QString& strOld, const QString& strSrc, const QString& strField);
// 20261011 ZJH 断开之后参数的新值：读这个源的单值引用清空，点名列表只去掉这一项；不读这个源的原样
QString refValueAfterDisconnect(vision::NodeRefFormat format, const QString& strOld, const QString& strSrc);

// 20261011 ZJH 断开之后 src → node 这条边要不要一起删：断开前是「数据」、断开后成了「触发」才删（MERLIC：没有数据就没有箭头）；
// 基准第一前驱、条件门、别的参数还在读的边都留
bool edgeDropsAfterDisconnect(const vision::Flow& flowBefore, const vision::Flow& flowAfter, const vision::ToolRegistry* pRegistry,
                              const QString& strSrc, const QString& strNode);

// ---- 20261101 ZJH F2 位置修正的来源（用户 11-01「位置修正根本没法用」：来源要手填节点名或拖页签，现场找不到办法）----
// 判据一律按注册表里的**输出字段**认，不写死类型名：谁输出标量数值 row / col 谁就能当「点」，谁输出以度为单位的标量就能给角度
// 这个类型能不能当「点」用：声明了标量数值字段 row 与 col（位置修正读的就是这两个键）
bool nodeOutputsPoint(const vision::ToolRegistry& registry, const QString& strType);
// 这个类型给角度用哪个字段：声明顺序里第一个单位是度（°、deg）的标量数值字段（轮廓匹配 angle、拟合直线 phi……）；没有 = 空
QString angleFieldOf(const vision::ToolRegistry& registry, const QString& strType);
// 位置修正 strFixture 自动接来源要写的参数：从 strStart 起（空 = 它的首前驱）沿首前驱往上找最近一个能出点的启用节点 X——
//   nodeA 已有值 → 什么都不写（空集）；没找到 → 空集；
//   写 nodeA = X；bNewNode 真（刚插进来的）且 X 还给角度 → 再写 sourceKind = 点 + 角度、nodeB = X、angleField = 那个字段；
//   已有节点只在来源已是「点 + 角度」、nodeB 空、X 给角度时补 nodeB 与 angleField（不改人家选过的基准来源）
abi::ParamSet fixtureAutoSource(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strFixture, const QString& strStart, bool bNewNode);
// 位置修正工具面板「位置来源 / 角度来源 / 第二点来源」下拉的候选：strFixture 的上游（祖先）里的启用节点，按拓扑序——
//   nodeA：能出点的；nodeB：来源「点 + 角度」时给角度的、「两点」时能出点的、「单点」时没有；别的键、不是位置修正 = 空
QStringList fixtureSourceCandidates(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strFixture, const QString& strKey);

}  // namespace quartz::ui
