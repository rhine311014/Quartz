// 20261010 ZJH Q1-6 PLC 通用映射的数值编解码（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.5）
#include "AsmPlcCodec.h"
#include <QCoreApplication>   // QCoreApplication::translate
#include <cmath>              // std::round / std::isfinite
#include <cstring>            // 20261014 ZJH Q11a-T3 std::memcpy：浮点与 32 位字按位互转
#include <limits>             // 20261014 ZJH Q11a-T3 单精度上界

namespace quartz::assembly {

namespace {
constexpr double kI32Min = -2147483648.0;       // 20261010 ZJH int32 下界
constexpr double kI32Max = 2147483647.0;        // 20261010 ZJH int32 上界
}

// 20261106 ZJH 现场简化 P4 指数 → 倍率（见头文件）
double plcIntScale(int nExp) {
    // 20261106 ZJH 只收 1–4（查表：不走 pow，倍率精确）；越界按缺省 ×1000
    switch (nExp) {
    case 1: return 10.0;      // 20261106 ZJH 0.1
    case 2: return 100.0;     // 20261106 ZJH 0.01
    case 4: return 10000.0;   // 20261106 ZJH 0.0001
    default: return 1000.0;   // 20261010 ZJH × 1000（0.001 mm / 0.001°）：3 与越界
    }
}

// 20261031 ZJH 浮点乘倍率后取整成 32 位整数：非有限或越界返回假
bool scaleToInt(double dValue, qint32* pOut, int nExp) {
    const double dScaled = dValue * plcIntScale(nExp);   // 20261010 ZJH 放大
    if (!std::isfinite(dScaled)) return false;   // 20261010 ZJH NaN / 无穷
    const double dRounded = std::round(dScaled);   // 20261010 ZJH std::round 半数远离零
    // 20261010 ZJH 判范围在 double 上做（进位之后再判：2147483.6475 进位成 2147483648 就越界了）
    if (dRounded < kI32Min || dRounded > kI32Max) return false;
    if (pOut) *pOut = static_cast<qint32>(dRounded);   // 20261010 ZJH 已在范围内，转换精确
    return true;   // 20261010 ZJH 成功
}

// 20261031 ZJH 32 位整数除以倍率还原成浮点
double intToScale(qint32 nValue, int nExp) {
    return static_cast<double>(nValue) / plcIntScale(nExp);   // 20261010 ZJH ÷ 倍率
}

// 20261031 ZJH 一个 32 位整数写进两个字（低字在前），越界不写
void putI32(QVector<quint16>* pWords, int nOff, qint32 nValue) {
    if (!pWords || nOff < 0 || nOff + 1 >= pWords->size()) return;   // 20261010 ZJH 越界：什么都不做
    const quint32 u = static_cast<quint32>(nValue);                   // 20261010 ZJH 按位重解释（补码）
    (*pWords)[nOff] = static_cast<quint16>(u & 0xFFFFu);              // 20261010 ZJH 低字在前
    (*pWords)[nOff + 1] = static_cast<quint16>((u >> 16) & 0xFFFFu);  // 20261010 ZJH 高字在后
}

// 20261031 ZJH 两个字（低字在前）拼回 32 位整数，越界给 0
qint32 getI32(const QVector<quint16>& vecWords, int nOff) {
    if (nOff < 0 || nOff + 1 >= vecWords.size()) return 0;   // 20261010 ZJH 越界
    const quint32 u = static_cast<quint32>(vecWords.at(nOff)) | (static_cast<quint32>(vecWords.at(nOff + 1)) << 16);   // 20261010 ZJH 低字在前
    return static_cast<qint32>(u);   // 20261010 ZJH 补码还原
}

namespace {
// 20261010 ZJH 三个值 → 六个字
bool encodeTriple(double d0, double d1, double d2, QVector<quint16>* pOut, QString* pErr, int nExp) {
    QVector<quint16> vec(6, 0);    // 20261010 ZJH 结果
    const double arr[3] = {d0, d1, d2};  // 20261031 ZJH 三个值排成数组，好逐个编码
    for (int i = 0; i < 3; ++i) {        // 20261031 ZJH 逐个值整数化，写进各自那对字
        qint32 n = 0;   // 20261010 ZJH 整数化
        if (!scaleToInt(arr[i], &n, nExp)) {   // 20261031 ZJH 整数化失败：值太大或不是有限数
            // 20261031 ZJH 说清哪个值写不进（20261106 ZJH 带上倍率）
            if (pErr) *pErr = QCoreApplication::translate("AsmPlcCodec", "值 %1 放大 %2 倍后超出 32 位整数，写不进 PLC").arg(arr[i]).arg(plcIntScale(nExp), 0, 'f', 0);
            return false;         // 20261031 ZJH 有一个写不进就整体失败，不写出
        }
        putI32(&vec, i * 2, n);   // 20261010 ZJH 写进第 i 对字
    }
    if (pOut) *pOut = vec;   // 20261010 ZJH 写出
    return true;             // 20261010 ZJH 成功
}
}   // namespace

// 20261031 ZJH 平台轴位编成六个字（X / Y / D 各两个字）
bool encodeAxis(const align::Axis3& axis, QVector<quint16>* pOut, QString* pErr, int nExp) {
    return encodeTriple(axis.dX, axis.dY, axis.dD, pOut, pErr, nExp);   // 20261010 ZJH X / Y / D
}

// 20261031 ZJH 从第 nOff 个字起解出三个轴位，字不够返回假
bool decodeAxis(const QVector<quint16>& vecWords, int nOff, align::Axis3* pOut, int nExp) {
    if (nOff < 0 || nOff + 6 > vecWords.size()) return false;   // 20261010 ZJH 字不够
    if (pOut) {  // 20261031 ZJH 调用方要结果时才写
        pOut->dX = intToScale(getI32(vecWords, nOff), nExp);       // 20261010 ZJH X
        pOut->dY = intToScale(getI32(vecWords, nOff + 2), nExp);   // 20261010 ZJH Y
        pOut->dD = intToScale(getI32(vecWords, nOff + 4), nExp);   // 20261010 ZJH D
    }
    return true;   // 20261010 ZJH 成功
}

// 20261031 ZJH 位姿编成六个字（X / Y / 角度 各两个字）
bool encodePose(const align::Pose& pose, QVector<quint16>* pOut, QString* pErr, int nExp) {
    return encodeTriple(pose.dX, pose.dY, pose.dDeg, pOut, pErr, nExp);   // 20261010 ZJH X / Y / 角度
}

// 20261014 ZJH Q11a-T3 一个值写进两个字（按格式与字序，口径见头文件）
bool putValue(QVector<quint16>* pWords, int nOff, double dValue, AsmWordFormat eFormat, AsmWordOrder eOrder) {
    if (!pWords || nOff < 0 || nOff + 1 >= pWords->size()) return false;   // 20261014 ZJH 越界
    quint32 u = 0;                                                          // 20261014 ZJH 32 位原样
    if (eFormat == AsmWordFormat::F32) {                                    // 20261014 ZJH 单精度浮点
        if (!std::isfinite(dValue) || std::fabs(dValue) > static_cast<double>(std::numeric_limits<float>::max())) return false;   // 20261014 ZJH 非有限 / 超单精度
        const float f = static_cast<float>(dValue);                         // 20261014 ZJH 收窄（在范围内，不会变无穷）
        std::memcpy(&u, &f, sizeof(u));                                     // 20261014 ZJH 按位取出
    } else {                                                                // 20261014 ZJH × 1000 整数
        qint32 n = 0;                                                       // 20261014 ZJH 整数化
        if (!scaleToInt(dValue, &n)) return false;                          // 20261014 ZJH 超 int32 / 非有限
        u = static_cast<quint32>(n);                                        // 20261014 ZJH 补码按位
    }
    const quint16 nLow = static_cast<quint16>(u & 0xFFFFu);                 // 20261014 ZJH 低字
    const quint16 nHigh = static_cast<quint16>((u >> 16) & 0xFFFFu);        // 20261014 ZJH 高字
    (*pWords)[nOff] = eOrder == AsmWordOrder::HighFirst ? nHigh : nLow;     // 20261014 ZJH 前一个字
    (*pWords)[nOff + 1] = eOrder == AsmWordOrder::HighFirst ? nLow : nHigh;  // 20261014 ZJH 后一个字
    return true;                                                            // 20261014 ZJH 写成
}

// 20261014 ZJH Q11a-T3 两个字读成一个值（口径见头文件）
bool getValue(const QVector<quint16>& vecWords, int nOff, AsmWordFormat eFormat, AsmWordOrder eOrder, double* pOut) {
    if (nOff < 0 || nOff + 1 >= vecWords.size()) return false;             // 20261014 ZJH 越界
    const quint32 nFirst = vecWords.at(nOff);                               // 20261014 ZJH 前一个字
    const quint32 nSecond = vecWords.at(nOff + 1);                          // 20261014 ZJH 后一个字
    const quint32 u = eOrder == AsmWordOrder::HighFirst ? ((nFirst << 16) | nSecond) : ((nSecond << 16) | nFirst);   // 20261014 ZJH 拼回 32 位
    double d = 0.0;                                                         // 20261014 ZJH 值
    if (eFormat == AsmWordFormat::F32) {                                    // 20261014 ZJH 单精度浮点
        float f = 0.0f;                                                     // 20261014 ZJH 按位还原
        std::memcpy(&f, &u, sizeof(f));   // 20261014 ZJH 按位还原成单精度
        if (!std::isfinite(f)) return false;                                // 20261014 ZJH NaN / 无穷：读坏了或执行机构没填
        // 20261014 ZJH 评审 A-M4：非零的非规格化数（< 1.2e-38）不是真实的位置——字序或格式配反的典型结果（12.5 配反约 2.3e-41），拒
        if (std::fpclassify(f) == FP_SUBNORMAL) return false;
        d = static_cast<double>(f);                                         // 20261014 ZJH 放宽成双精度
    } else {                                                                // 20261014 ZJH × 1000 整数
        d = intToScale(static_cast<qint32>(u));                             // 20261014 ZJH 补码还原、÷ 1000
    }
    if (pOut) *pOut = d;                                                    // 20261014 ZJH 写出
    return true;                                                            // 20261014 ZJH 读成
}

}   // namespace quartz::assembly
