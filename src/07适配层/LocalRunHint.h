#pragma once
// 20260909 ZJH U1-d Task 5：一次本地试跑之后提示区该说的那句话，以及它依赖的两个判据。
//
// 为什么单独成文件：这三段原本是 EditorWindow.cpp 匿名命名空间里的文件静态函数（U1-d Task 3 写的）。
// Task 5 的独立节点设置窗口也要在自己的提示行里报同一件事，简报对它的要求是「提示文案与编辑器同口径」——
// 靠复制粘贴维持"同口径"，第一次有人改措辞就会分叉成两句话，而这两句话是给同一个用户在同一天里看的。
// 搬到 07适配层：本文件只依赖 QtCore + vision（LocalRunResult / RunReport / NodeBrief），一行部件代码都没有，
// 符合 07适配层 README 的分工；顺带它现在是可离屏单测的（本切片没加用例，见任务报告的遗留项）。
//
// 20260909 ZJH 搬运是**逐字**的：函数体与注释原样保留（含 Task 3 修复轮 1 的 C1 那段 bOfferUnfreeze 理由），
// 只把 `static`（匿名命名空间）改成有外部链接的普通函数。行为不变，编辑器那一侧的调用点一个字都没动
#include "LocalFlowRunner.h"   // 20260909 ZJH LocalRunResult（含 RunReport 与 RecordView）：三个函数的入参类型
#include "DisplayPack.h"       // 20260909 ZJH vision::NodeBrief：节点配色/异常判据的数据源
#include <QString>
#include <QVector>

namespace quartz::ui {

// 20260909 ZJH 一个节点算不算"异常"（判据见 .cpp 里逐字保留的原注释）
bool isNodeAbnormal(const vision::NodeBrief& brief);
// 20260909 ZJH 第一个异常节点的「名字：原因」；没有异常节点返回空串
QString firstAbnormalText(const vision::RunReport& report, const QVector<vision::NodeBrief>& vecNodes);
// 20260909 ZJH 提示区那句话。strLocalNode 空 = 整条试跑（才写 OK/NG），非空 = 「运行到此」（只报事实）；
// bOfferUnfreeze 决定要不要带上「点「冻结」取消可回到实时」那半句（冻结键被禁用、或宿主根本没有实时画面
// 可回——节点设置窗口就是这种——时传假）
QString localRunHint(const LocalRunResult& result, const QString& strLocalNode,
                     const QVector<vision::NodeBrief>& vecNodes, bool bOfferUnfreeze);

}
