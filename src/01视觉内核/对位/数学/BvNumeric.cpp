// 20261005 ZJH BetterVision 对位复刻 P1-1：PLC 数值整数化与字拆拼的实现（接口说明见 BvNumeric.h）
#include "BvNumeric.h"
#include <cmath>  // std::pow / std::trunc / std::isfinite

namespace quartz::align {

namespace {

inline constexpr double kInt32Min = -2147483648.0;  // 20261005 ZJH int32 下界（双精度精确可表示）
inline constexpr double kInt32Max = 2147483647.0;   // 20261005 ZJH int32 上界

// 20261005 ZJH 已经取整（整数值）的双精度能否放进 int32
bool fitsInt32(double dIntegral) {
    return dIntegral >= kInt32Min && dIntegral <= kInt32Max;  // 20261005 ZJH 闭区间判断（NaN 为假）
}

}  // namespace

// 20261031 ZJH 浮点值打包成下发用的 int32：nExp 大于 0 时先乘 10 的 nExp 次方，再按远离零四舍五入
AlignStatus bvPackDouble(double dValue, int nExp, std::int32_t* pnOut) {
    // 20261005 ZJH 输出指针校验
    if (pnOut == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    // 20261005 ZJH NaN / Inf 不能下发（BV 强转是未定义行为）
    if (!std::isfinite(dValue)) {
        return AlignStatus::NonFinite;  // 20261005 ZJH 非有限
    }
    double dScaled = dValue;  // 20261005 ZJH v′，缺省不缩放
    // 20261005 ZJH 只在 e>0 时乘 10^e，e≤0 忽略指数（K-17，CPX:7341-7344）
    if (nExp > 0) {
        dScaled = dValue * std::pow(10.0, nExp);  // 20261005 ZJH v′ = v·10^e
    }
    // 20261005 ZJH 0.5 远离零（K-18）：v′≥0 取 (int)(v′+0.5)，否则 (int)(v′−0.5)；(int) 是向零截断，等价于 trunc
    const double dRounded = (dScaled >= 0.0) ? std::trunc(dScaled + 0.5) : std::trunc(dScaled - 0.5);
    // 20261005 ZJH 超出 int32（或乘出 Inf）：BV 未定义，本库拒绝（【修】）
    if (!fitsInt32(dRounded)) {
        return AlignStatus::OutOfRange;  // 20261005 ZJH 越界
    }
    *pnOut = static_cast<std::int32_t>(dRounded);  // 20261005 ZJH 写出
    return AlignStatus::Ok;                         // 20261005 ZJH 成功
}

// 20261031 ZJH 整数值打包成 int32：nExp 大于 0 时乘 10 的 nExp 次方并向零截断，否则原样
AlignStatus bvPackInt(std::int32_t nValue, int nExp, std::int32_t* pnOut) {
    // 20261005 ZJH 输出指针校验
    if (pnOut == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    // 20261005 ZJH e≤0：原样写（触发值、指令码、结果码都走这里，e_U=0）
    if (nExp <= 0) {
        *pnOut = nValue;         // 20261005 ZJH 原样
        return AlignStatus::Ok;  // 20261005 ZJH 成功
    }
    const double dScaled = std::trunc(static_cast<double>(nValue) * std::pow(10.0, nExp));  // 20261005 ZJH (int)(n·10^e) 向零截断
    // 20261005 ZJH 超出 int32：BV 未定义，本库拒绝
    if (!fitsInt32(dScaled)) {
        return AlignStatus::OutOfRange;  // 20261005 ZJH 越界
    }
    *pnOut = static_cast<std::int32_t>(dScaled);  // 20261005 ZJH 写出
    return AlignStatus::Ok;                        // 20261005 ZJH 成功
}

// 20261031 ZJH PLC 读回的整数按 10 的 nExp 次方缩小还原成实数
double bvUnpack(std::int32_t nValue, int nExp) {
    // 20261005 ZJH x = n / 10^e：不取整，e≤0 也除（CPX:7084-7095），与写出方向不对称
    return static_cast<double>(nValue) / std::pow(10.0, nExp);
}

// 20261031 ZJH 算出本工位实际生效的单位指数：用工位自己的通信参数还是系统级参数
BvUnitExp bvEffectiveUnitExp(bool bUsePlatformComm, const BvSystemUnitExp& expSystem, const BvUnitExp& expStation) {
    BvUnitExp expOut;  // 20261005 ZJH 生效值
    // 20261005 ZJH 用工位自己的通信参数
    if (bUsePlatformComm) {
        expOut.nX = expStation.nX;  // 20261005 ZJH 工位 X
        expOut.nY = expStation.nY;  // 20261005 ZJH 工位 Y
        expOut.nD = expStation.nD;  // 20261005 ZJH 工位 D
    } else {                        // 20261031 ZJH 不用工位参数时取系统级指数
        expOut.nX = expSystem.nXY;  // 20261005 ZJH 系统级 XY 指数覆盖 X
        expOut.nY = expSystem.nXY;  // 20261005 ZJH 同一个值覆盖 Y
        expOut.nD = expSystem.nD;   // 20261005 ZJH 系统级 D 指数
    }
    expOut.nU = 0;   // 20261005 ZJH e_U 恒 0（每次新建 CommProtocolParam，界面改不到它）
    return expOut;   // 20261005 ZJH 返回生效指数
}

// 20261031 ZJH 把 32 位值拆成低字与高字两个 16 位寄存器值，哪个指针为空就不写哪个
void bvSplitDWord(std::int32_t nValue, std::int16_t* pnLow, std::int16_t* pnHigh) {
    const std::uint32_t uValue = static_cast<std::uint32_t>(nValue);  // 20261005 ZJH 按位视作无符号，便于移位
    // 20261005 ZJH 低字：低 16 位按有符号解释（C++20 定义为模 2^16）
    if (pnLow != nullptr) {
        *pnLow = static_cast<std::int16_t>(static_cast<std::uint16_t>(uValue & 0xFFFFu));  // 20261031 ZJH 低 16 位
    }
    // 20261005 ZJH 高字：高 16 位按有符号解释
    if (pnHigh != nullptr) {
        *pnHigh = static_cast<std::int16_t>(static_cast<std::uint16_t>(uValue >> 16));  // 20261031 ZJH 高 16 位
    }
}

// 20261031 ZJH 两个 16 位字拼回一个 32 位值，与拆字互逆
std::int32_t bvJoinDWord(std::int16_t nLow, std::int16_t nHigh) {
    const std::uint32_t uLow = static_cast<std::uint16_t>(nLow);    // 20261005 ZJH 低字按位
    const std::uint32_t uHigh = static_cast<std::uint16_t>(nHigh);  // 20261005 ZJH 高字按位
    return static_cast<std::int32_t>((uHigh << 16) | uLow);         // 20261005 ZJH (H << 16) | (L & 0xFFFF)
}

// 20261031 ZJH 32 位值按三菱 MC 协议的字节顺序拆成 4 个字节
std::array<std::uint8_t, 4> bvDWordToMcBytes(std::int32_t nValue) {
    const std::uint32_t uValue = static_cast<std::uint32_t>(nValue);  // 20261005 ZJH 按位视作无符号
    // 20261005 ZJH 低字在前、字内小端 = 4 字节小端
    return {static_cast<std::uint8_t>(uValue & 0xFFu), static_cast<std::uint8_t>((uValue >> 8) & 0xFFu),
            static_cast<std::uint8_t>((uValue >> 16) & 0xFFu), static_cast<std::uint8_t>((uValue >> 24) & 0xFFu)};
}

}  // namespace quartz::align
