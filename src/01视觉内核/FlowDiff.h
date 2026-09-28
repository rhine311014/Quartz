#pragma once
// 20260927 ZJH ④ 条件跳过（用户 09-27 原话「跳过状态必须纳入主从指纹和审计」）：应用流程时审计写**逐项差异**。
//
// 为什么非改不可：Solution::replaceFlow 原先只审计「N 节点 / M 边 → N' 节点 / M' 边」。画布上停用 / 启用一个节点、
// 新拖入一个条件节点并带着参数应用、改名同步改写了别的节点的引用、远程推流程……这些都走 replaceFlow，
// 而节点数与边数一样都没变——审计日志里什么都看不出来。属性面板改参走 setParam 逐键审计，只覆盖了一半。
//
// 口径：
//   · 参数按**有效值**比（没写的键取规格缺省）——「缺省值变成显式键」不是改动，不许刷出假条目；
//   · 改参带值（过长截断），条件节点的 op / value 这类改动只看键名等于没记；
//   · 连线按多重集比增删；集合不变而顺序变了单独记一条（首前驱决定基准，顺序有语义）；
//   · 条目太多时截断并注明「等 N 项」，一条审计不能长成一页。
// 纯函数、不碰审计文件：用例直接断言文本
#include "Flow.h"

#include <QString>

namespace quartz::vision {

class ToolRegistry;

// 20260927 ZJH 两份流程的差异文本，条目之间用「；」分隔；没有差异返回「无变化」。
// pRegistry 为空时参数按字面比（没写的键当空值）
QString flowAuditText(const Flow& before, const Flow& after, const ToolRegistry* pRegistry);

}   // namespace quartz::vision
