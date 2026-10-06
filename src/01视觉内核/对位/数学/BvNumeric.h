#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-1：PLC 数值的整数化、指数选择与 32 位拆拼（S-REG-08、S-REG-09、S-FRM-04）。
//
// 规格：05 §6（整数化、取整与字序）、10 §3.8–3.9。源码：CommProtocolXYDFast.cpp:7322-7355（PackPlcParam）、
// :7060-7281（读入）、:45708-45775（拆拼）；vsBaseVisionAlign.cpp:32106-32137（UpdateCommOptionInfo）。
// 本文件**不复用 PlcWordCodec**（计划全局约束）：BV 的口径与 Quartz 通用编解码不同——
//   · 写出：浮点 v′ = v·10^e（只在 e>0 时乘，K-17），再四舍五入、0.5 远离零（K-18），截成 int32；
//   · 整数类（触发、码、结果、计数、序号）走另一条：e>0 时 (int)(n·10^e)，否则原样；这些量用 e_U，e_U 恒 0；
//   · 读入：x = n / 10^e，不取整，e≤0 也照样除（与写出不对称）。
// 已登记的【修】：BV 超出 int32 时是未定义行为（直接强转），本库返回 OutOfRange；NaN / Inf 返回 NonFinite。
// ============================================================================
#include "AlignTypes.h"  // AlignStatus
#include <array>         // std::array：MC 字节流
#include <cstdint>       // std::int32_t / std::int16_t / std::uint8_t

namespace quartz::align {

// 20261005 ZJH 一组生效倍率指数（BV CommProtocolParam：结构缺省 e_U=0、e_X=4、e_Y=4、e_D=5，CPP.h:19-28）
struct BvUnitExp {
    int nX = 4;  // 20261005 ZJH X 指数（缺省 4 → 0.1 µm）
    int nY = 4;  // 20261005 ZJH Y 指数
    int nD = 5;  // 20261005 ZJH D 指数（缺省 5 → 1e-5°）
    int nU = 0;  // 20261005 ZJH 整数类指数，恒 0（AC-13）
};

// 20261005 ZJH 系统级通信选项里的两项指数（SystemOptionConfig：CommXYUnitExp、CommDUnitExp，X 与 Y 共用一个）
struct BvSystemUnitExp {
    int nXY = 4;  // 20261005 ZJH X、Y 共用指数（现场实际 3）
    int nD = 5;   // 20261005 ZJH D 指数（现场实际 3）
};

// 20261005 ZJH 浮点写出（S-REG-08）：e>0 时乘 10^e，再 round half away from zero 截成 int32。
// 例：e=1 时 0.25→3、−0.25→−3、0.24→2；e≤0 不缩放（2.5→3）。
// 返回: Ok；InvalidArgument（输出空）；NonFinite（v 为 NaN/Inf）；OutOfRange（超出 int32）
AlignStatus bvPackDouble(double dValue, int nExp, std::int32_t* pnOut);

// 20261005 ZJH 整数写出（PackPlcParam 的 int 重载）：e>0 时 (int)(n·10^e)（向零截断），否则原样。
// 返回: Ok；InvalidArgument（输出空）；OutOfRange（超出 int32）
AlignStatus bvPackInt(std::int32_t nValue, int nExp, std::int32_t* pnOut);

// 20261005 ZJH 读入（S-REG-08）：x = n / 10^e，不取整；e≤0 也照样除（K-17 的另一半，e=−1 时放大 10 倍）
double bvUnpack(std::int32_t nValue, int nExp);

// 20261005 ZJH 生效指数（S-REG-09）：工位 UsePlatformComm=0 时 X、Y 取系统 CommXYUnitExp、D 取系统 CommDUnitExp；
// =1 时用工位三值；无论哪种 e_U 都是 0（每次新建 CommProtocolParam，BVA:32106-32137）
BvUnitExp bvEffectiveUnitExp(bool bUsePlatformComm, const BvSystemUnitExp& expSystem, const BvUnitExp& expStation);

// 20261005 ZJH 32 位拆成两个有符号 16 位字（S-FRM-04；DoubleWordToWord）：L = (int16)(D & 0xFFFF)，H = (int16)(D >> 16)。
// 例：123456 → L = −7616、H = 1（低字 ≥ 0x8000 时按有符号解释成负数）
void bvSplitDWord(std::int32_t nValue, std::int16_t* pnLow, std::int16_t* pnHigh);

// 20261005 ZJH 两个 16 位字拼回 32 位（WordToDoubleWord）：D = (H << 16) | (L & 0xFFFF)，低字在低地址
std::int32_t bvJoinDWord(std::int16_t nLow, std::int16_t nHigh);

// 20261005 ZJH 双字在 MC 3E 二进制字节流里的样子：低字在低地址、字内小端 → 整体就是 4 字节小端。
// 例：5000 → 88 13 00 00（05 §6.5 日志证据）
std::array<std::uint8_t, 4> bvDWordToMcBytes(std::int32_t nValue);

}  // namespace quartz::align
