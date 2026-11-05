#pragma once
// ============================================================================
// 20261102 ZJH 第 3 刀 P3（对照 docs/界面与原型操作对照-2026-11-02.md U2：删 BV；用户 11-02 拍 D2）：老方案通信段里
// 「基恩士上位链路 · BV 口径」的通道换成普通基恩士上位链路。
// BV 口径（protocol.type = "pcLinkBv"，帧带 .H 后缀、4 位十六进制）随 BV 一起删了；老方案打开时这里把这种通道就地改成 "pcLink"
//（无后缀、5 位十进制）。两种帧对 PLC 程序读写的是同一批字——KV 按请求后缀决定应答写法，换口径不改 PLC 里的数。
// protocol 段里 BV 口径独有的三个键普通上位链路一个都不认（它的 protocol 段只有各协议通用的 unitId / forceFc16）：
//   terminator   普通上位链路结束符固定 CR
//   maxWords     普通上位链路一帧固定最多 64 个字
//   openLinkOnE1 普通上位链路收到 E1 不补发开链路
// 三个键一律拿掉；其中和普通上位链路的固定行为不一样的（结束符不是 CR、一帧不是 64 字、开了 E1 开链路）在告警里按通道点名。
// protocol 段别的键、通道级的键（addrPrefix / requestTimeoutMs / reconnectIntervalMs …）原样不动。
// 20261102 ZJH 通道级的 keepLinkOnTimeout（超时不断链）也随 BV 删了，这里同样不动它：CommConfig 对未知键一向放行（留进 extra、
// 不起作用、不报错），老数据照常装载，用不着在这里换算
// 纯 JSON 换算，不认识 04通信 的类（内核不依赖通信层）；所有装载（开机、换型、编辑器打开、无头）都经 loadSolutionFile 走这里
// ============================================================================
#include "Solution.h"   // Solution：就地改 comm 段

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace quartz::vision {

// 20261102 ZJH 老的 BV 口径协议名（数据里认它；协议本身已删）
inline constexpr const char* kLegacyPcLinkBvType = "pcLinkBv";
// 20261102 ZJH 换成的普通基恩士上位链路协议名
inline constexpr const char* kPcLinkType = "pcLink";

// 20261102 ZJH 这一条通道（comm.channels 的一项）是不是 BV 口径：protocol.type 恰为 "pcLinkBv"（与 CommConfig 一样区分大小写）
bool isLegacyPcLinkBvChannel(const QJsonObject& channel);

// 20261102 ZJH 一条通道换成普通上位链路（纯函数）：不是 BV 口径的原样交回；是的话 protocol.type 改 "pcLink"、拿掉三个 BV 独有的键，
// 其余一字不动。pLost 非空时追加没带过去、且和普通上位链路不一样的设置（界面语言，如「结束符 CRLF」「一帧 200 个字」）
QJsonObject legacyPcLinkBvChannelToPcLink(const QJsonObject& channel, QStringList* pLost);

// 20261102 ZJH 整份方案就地换：交回换了几条通道；换了就置脏、记审计、记日志，并往 pWarn 追加**一句**（点名通道，
// 有没带过去的设置再按通道点名）。pWarn 空 = 只为比对读盘：照换、置脏，不记审计不写日志。pSol 空交回 0；comm 段没有 / channels 不是数组的不动（坏段留给装配期的 CommConfig 报）
int upgradeLegacyPcLinkBv(Solution* pSol, QStringList* pWarn);

}  // namespace quartz::vision
