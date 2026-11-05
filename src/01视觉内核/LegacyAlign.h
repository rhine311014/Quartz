#pragma once
// ============================================================================
// 20261102 ZJH 第 3 刀（对照 docs/界面与原型操作对照-2026-11-02.md U2：删 BV）：老方案里的 BV 对位配置段（顶层键 "align"）装载时拿掉。
// BV 对位引擎、对位配置（AlignConfig）与运行数据随 BV 一起删了，Solution 不再认这个段：老文件读进来时它按未知键落在 Solution::extra
//（未知键原样往返的老规矩），这里在装载时把它从 extra 里拿掉并置脏——下次存盘方案 / 流程文件里就没有它了。
// 段里 workstations[].positions[].station 点名的「拍照位置工位」是当年对位引擎逐个请来拍照的普通工位：引擎没了就没有谁再触发它们。
// 工位本身不动（现场可能另有用处），告警里点名、让人不用就删掉。
// 纯 JSON，不认识工具注册表与装配；所有装载（开机、换型、编辑器打开、无头）都经 loadSolutionFile 走这里
// ============================================================================
#include "Solution.h"   // Solution：就地改 extra

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace quartz::vision {

// 20261102 ZJH 老的 BV 对位配置段的顶层键（数据里认它；对位配置本身已删）
inline constexpr const char* kLegacyAlignKey = "align";

// 20261102 ZJH 对位配置段里点名的拍照位置工位（workstations[].positions[].station，原 Solution 里 alignUserOf 的读法）：
// 按出现顺序、去首尾空白、去重，空名不收；段的形状不对（不是对象、没有 workstations、项不是对象）的部分读不出就跳过（纯函数）
QStringList legacyAlignPositionStations(const QJsonObject& align);

// 20261102 ZJH 整份方案就地拿掉 align 段（在 pSol->extra 里，值是什么都拿）：交回拿没拿掉。拿掉了就置脏，并往 pWarn 追加**一句**
//（段里点名、此刻还在方案里的拍照位置工位逐个点名，说它们没人触发了、不用就删），同时记审计与日志。
// pWarn 空 = 只为比对读盘：照拿、置脏，不记审计不写日志。pSol 空或没有这个段：交回假、什么都不动
bool upgradeLegacyAlignSection(Solution* pSol, QStringList* pWarn);

}  // namespace quartz::vision
