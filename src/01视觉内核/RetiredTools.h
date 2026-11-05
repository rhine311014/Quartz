#pragma once
// 20261103 ZJH 退役算子的装载期迁移（用户 11-03 拍板「位置修正整个删掉」）。
//
// 为什么要有：位置修正（Fixture）算子插件已删，老方案 / 配方里还留着这种节点——不处理的话引擎建实例时报「没有这个算子」、整个工位起不来。
// 而它本来就是多余的一道：匹配类算子（轮廓 / 灰度 / 形变匹配）自己就发基准，下游沿首前驱接力跟它走（NodeRefs::baseProducerOf）；
// 位置修正只是在匹配后面再「示教一次」，现场嫌每次都要「试跑一帧 → 把这一帧设为基准」。
//
// 做法：装载时把每个位置修正节点摘掉，它的后继改接到它的首前驱上（接在它原来那条边的位置：后继的首前驱先后不变，基准接力不变），
// 群组成员里去掉它，再交回给人看的一句话（界面语言）。调用方报警一次、记审计、方案置脏（下次存盘写下去，之后再读就没有了）。
// 引用了它输出的节点（判定读 shift、几何运算读 curRow……）不改写、不删，体检会把悬空引用标出来——这里在提醒里点名。
// 纯逻辑：只认 Flow / Solution / ToolRegistry，不碰界面；注册表可空（不点名下游跟谁、不查谁引用了它）
#include "Flow.h"
#include <QString>
#include <QStringList>
namespace quartz::vision {
class Solution;
class ToolRegistry;
inline constexpr const char* kRetiredFixtureType = "Fixture";   // 20261103 ZJH 已退役的位置修正的类型名（老方案里认它）
// 20261103 ZJH 摘掉一条流程里的全部位置修正节点并接上前后。strStation = 工位名（只用于提醒的说法）；pRegistry 可空。
// 返回: 每摘掉一个节点一句提醒（没有位置修正 = 空表，流程一个字不动）
QStringList retireFixtureNodes(Flow& flow, const QString& strStation, const ToolRegistry* pRegistry);
// 20261103 ZJH 整份方案逐个工位做一遍；摘了任何一个就把方案置脏。返回全部提醒
QStringList retireToolNodes(Solution* pSol, const ToolRegistry* pRegistry);
}   // namespace quartz::vision
