#pragma once
// ============================================================================
// 20261014 ZJH Q11a-T3 周期交换（现场总线 / 网关式）的寄存器映射与设置（设计 docs/superpowers/specs/2026-10-14-quartz-q11a-motion-adapters-design.md §3，
// 裁定 Q11a-R3 / R4 / R5；CONTEXT.md「周期交换」；ADR 0022）。
// 现场总线（Profinet / EtherCAT / EtherNet/IP）在视觉侧的常见落地：PLC 或网关把伺服 / 机器人的过程数据映射成一段寄存器，视觉按周期读写。
//   输出块（视觉写，基址 O）：O+0 控制字（bit0 停止）、O+1 序号、O+2+2k / O+3+2k 第 k 根实轴目标；
//   输入块（执行机构写，基址 I）：I+0 状态字（bit0 就绪、bit1 到位、bit2 故障、bit3 运动中）、I+1 回显序号、I+2 故障码、I+3+2k / I+4+2k 第 k 根实际位置。
// 执行机构侧约定（20261014 ZJH 整分支评审 A-S1 / A-I1 / B-S1 后写全）：
//   · 序号 ≠ 回显 → 新指令：收下目标、开始走、回显写成序号，**同一拍**把到位位清 0；走的途中也收新指令（按新目标走）；走到了置到位位；
//   · **序号 0 永远不算指令**（不收、不回显；Quartz 的从站映像每次重装都清零）；上电或通信恢复后的第一拍把回显取成当前序号、不执行；
//   · 停止位是**中止**不是暂停：置 1 中止当前这一笔并保持停住、不收新指令；清 0 不续走被中止的那一笔，只有新序号才走；
//   · 出错置故障位与故障码；bit3「运动中」只给人看（视觉不判）；总线断开时网关把输入块清零（视觉见状态字全 0 不信位置）。
// 设置在装配定义的 motion.cyclic 段（只在运动输出种类为 cyclic 时写）
// ============================================================================
#include "AsmPlcCodec.h"   // AsmWordFormat / AsmWordOrder
#include <QString>
#include <QtGlobal>

namespace quartz::assembly {

// 20261014 ZJH 地址表（相对各自基址的字偏移）与位
namespace cyclicmap {
inline constexpr int kCtrl = 0;                  // 20261014 ZJH 输出块：控制字
inline constexpr int kSeq = 1;                   // 20261014 ZJH 输出块：序号（每次下发换新值，1–65535；0 永远不算指令）
inline constexpr int kTarget = 2;                // 20261014 ZJH 输出块：第 0 根实轴目标起（每根 2 个字）
inline constexpr int kStatus = 0;                // 20261014 ZJH 输入块：状态字
inline constexpr int kEcho = 1;                  // 20261014 ZJH 输入块：回显序号
inline constexpr int kFault = 2;                 // 20261014 ZJH 输入块：故障码（故障位为 1 时有效）
inline constexpr int kActual = 3;                // 20261014 ZJH 输入块：第 0 根实轴实际位置起（每根 2 个字）
inline constexpr quint16 kCtrlHalt = 0x0001;     // 20261014 ZJH 控制字 bit0：停止（置 1 = 中止当前这一笔、保持停住；清 0 不续走）
inline constexpr quint16 kStReady = 0x0001;      // 20261014 ZJH 状态字 bit0：就绪
inline constexpr quint16 kStInPos = 0x0002;      // 20261014 ZJH 状态字 bit1：到位
inline constexpr quint16 kStFault = 0x0004;      // 20261014 ZJH 状态字 bit2：故障
inline constexpr quint16 kStMoving = 0x0008;     // 20261014 ZJH 状态字 bit3：运动中（只给人看，视觉不判）
inline constexpr int outWords(int nAxes) { return kTarget + 2 * nAxes; }   // 20261014 ZJH 输出块字数（3 轴 8、4 轴 10）
inline constexpr int inWords(int nAxes) { return kActual + 2 * nAxes; }    // 20261014 ZJH 输入块字数（3 轴 9、4 轴 11）
}   // namespace cyclicmap

// 20261014 ZJH 周期交换的设置（装配定义 motion.cyclic）
struct AsmCyclicDef {
    int           nOutBase = 200;                       // 20261014 ZJH 输出块基址 O
    int           nInBase = 220;                        // 20261014 ZJH 输入块基址 I
    AsmWordFormat eFormat = AsmWordFormat::F32;         // 20261014 ZJH 数值格式（缺省 32 位浮点：现场总线的 REAL）
    AsmWordOrder  eOrder = AsmWordOrder::LowFirst;      // 20261014 ZJH 字序（缺省低字在前，同 PLC 通用映射）

    // 20261031 ZJH 相等比较：基址、数值格式、字序四项全同才算相等
    bool operator==(const AsmCyclicDef& o) const {
        return nOutBase == o.nOutBase && nInBase == o.nInBase && eFormat == o.eFormat && eOrder == o.eOrder;   // 20261014 ZJH 逐项比
    }
    bool operator!=(const AsmCyclicDef& o) const { return !(*this == o); }   // 20261014 ZJH 取反
    // 20261014 ZJH 校验（nAxes = 实轴根数）：两块基址 ≥ 0 且放得下（最后一个字 ≤ 65535）、两块不重叠；不合法返回 false 并点名
    bool validate(int nAxes, QString* pWhy) const;
};

// 20261014 ZJH 写法 ↔ 枚举（JSON 用；认不得返回 false）
QString asmWordFormatKey(AsmWordFormat e);
bool asmWordFormatOf(const QString& strKey, AsmWordFormat* pOut);  // 20261031 ZJH JSON 写法转数值格式枚举，认不得返回假
QString asmWordOrderKey(AsmWordOrder e);  // 20261031 ZJH 字序枚举转 JSON 写法
bool asmWordOrderOf(const QString& strKey, AsmWordOrder* pOut);    // 20261031 ZJH JSON 写法转字序枚举，认不得返回假
// 20261014 ZJH 给人看的说法（已译）：「32 位浮点」「× 1000 整数」「低字在前」「高字在前」
QString asmWordFormatText(AsmWordFormat e);
QString asmWordOrderText(AsmWordOrder e);  // 20261031 ZJH 字序给人看的说法（已译）

}   // namespace quartz::assembly
