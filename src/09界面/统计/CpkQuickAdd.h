#pragma once
// ============================================================================
// 20261110 ZJH P3 一键进 CPK：工具页读数右键「加入 CPK 统计」背后的纯逻辑（用户 11-10：几个卡尺量出的距离判定后要出 CPK，不想再去 CPK 页翻候选）。
//   · 哪些结果能加：同 CPK 设置页「添加」的候选（单值数值输出，不含 ok / err）——两处共用 cpkFieldEligible，不各写一份；
//   · 加什么：本工位的一条工具字段类统计项（节点 + 字段）；节点有判定上下限（valueMin / valueMax、卡尺的 min / max……）就带过去当本配方的规格 LSL / USL；
//   · 已加过的不重复加（按 节点 + 字段 认，同 cpkFieldValueKey）。
// 写方案的一步由宿主（RunWindow::commitCpkStep）包：权限、撤销登记、通知页签。本文件不碰界面、不认撤销栈
// ============================================================================
#include "CpkConfig.h"
#include "FieldDesc.h"   // 20261110 ZJH abi::FieldDesc：判能不能加
#include "Flow.h"        // 20261110 ZJH vision::FlowNode：读节点的判定限
#include "ToolRegistry.h"

#include <QString>

namespace quartz::ui {

// 20261110 ZJH 一个结果在 CPK 上的状态
enum class CpkQuickState {
    Unavailable,   // 加不了（工位 / 节点 / 字段不在、字段不是单值数值）
    CanAdd,        // 能加、还没加
    Added,         // 已经在本工位的统计项里
    NotSynced      // 20261111 ZJH 能统计的数值输出，但节点刚插进来、还没同步进方案（稍等再加）；追加在末尾，既有取值不动
};

// 20261110 ZJH 这个输出字段能不能当统计项：单值的数（整数 / 浮点），不含 ok / err（判定与错误码不是测量值）。CPK 设置页的候选与一键加入共用
bool cpkFieldEligible(const abi::FieldDesc& fd);

// 20261110 ZJH 工位 strStation 里节点 strNode 的字段 strField 在 CPK 上的状态（strNode 是方案里的名字）
CpkQuickState cpkQuickState(const vision::Solution& sol, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode, const QString& strField);

// 20261110 ZJH 节点自己的判定上下限（该字段）：有一边写了不是「不限」哨兵的值就交回真，没有的一边保持 ∓kCpkUnlimited。
// 20261111 ZJH 计算节点的限在 rules 原文里：value1..8 取对应第 1..8 条规则的 min / max（缺一边的那边不限、没有对应规则交回假）
bool cpkNodeLimits(const vision::FlowNode& node, const vision::ToolRegistry& registry, const QString& strField, double* pLsl, double* pUsl);

// 20261110 ZJH 把这个结果加进本工位的统计项（一步写方案：统计项 + 有限值时的本配方规格）。成功（含「已经加过」）交回真，*pAdded 说这一次是不是真加了；
// 失败（工位 / 节点 / 字段不对、统计项写不进）交回假、原因进 *pWhy。strDisplay 取字段显示名由调用方给（按界面语言）；空 = 按「节点 · 字段名」拼
bool addToolFieldToCpk(vision::Solution& sol, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode, const QString& strField,
                       const QString& strDisplay, bool* pAdded, QString* pWhy);

}   // namespace quartz::ui
