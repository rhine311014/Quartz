// 20261010 ZJH Q1-6 PLC 通用映射的数值编解码（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.5）
#include "AsmPlcCodec.h"
#include <QCoreApplication>   // QCoreApplication::translate
#include <cmath>              // std::round / std::isfinite

namespace quartz::assembly {

namespace {
constexpr double kScale = 1000.0;               // 20261010 ZJH × 1000（0.001 mm / 0.001°）
constexpr double kI32Min = -2147483648.0;       // 20261010 ZJH int32 下界
constexpr double kI32Max = 2147483647.0;        // 20261010 ZJH int32 上界
}

bool scaleToInt(double dValue, qint32* pOut) {
    const double dScaled = dValue * kScale;   // 20261010 ZJH 放大
    if (!std::isfinite(dScaled)) return false;   // 20261010 ZJH NaN / 无穷
    const double dRounded = std::round(dScaled);   // 20261010 ZJH std::round 半数远离零
    // 20261010 ZJH 判范围在 double 上做（进位之后再判：2147483.6475 进位成 2147483648 就越界了）
    if (dRounded < kI32Min || dRounded > kI32Max) return false;
    if (pOut) *pOut = static_cast<qint32>(dRounded);   // 20261010 ZJH 已在范围内，转换精确
    return true;   // 20261010 ZJH 成功
}

double intToScale(qint32 nValue) {
    return static_cast<double>(nValue) / kScale;   // 20261010 ZJH ÷ 1000
}

void putI32(QVector<quint16>* pWords, int nOff, qint32 nValue) {
    if (!pWords || nOff < 0 || nOff + 1 >= pWords->size()) return;   // 20261010 ZJH 越界：什么都不做
    const quint32 u = static_cast<quint32>(nValue);                   // 20261010 ZJH 按位重解释（补码）
    (*pWords)[nOff] = static_cast<quint16>(u & 0xFFFFu);              // 20261010 ZJH 低字在前
    (*pWords)[nOff + 1] = static_cast<quint16>((u >> 16) & 0xFFFFu);  // 20261010 ZJH 高字在后
}

qint32 getI32(const QVector<quint16>& vecWords, int nOff) {
    if (nOff < 0 || nOff + 1 >= vecWords.size()) return 0;   // 20261010 ZJH 越界
    const quint32 u = static_cast<quint32>(vecWords.at(nOff)) | (static_cast<quint32>(vecWords.at(nOff + 1)) << 16);   // 20261010 ZJH 低字在前
    return static_cast<qint32>(u);   // 20261010 ZJH 补码还原
}

namespace {
// 20261010 ZJH 三个值 → 六个字
bool encodeTriple(double d0, double d1, double d2, QVector<quint16>* pOut, QString* pErr) {
    QVector<quint16> vec(6, 0);    // 20261010 ZJH 结果
    const double arr[3] = {d0, d1, d2};
    for (int i = 0; i < 3; ++i) {
        qint32 n = 0;   // 20261010 ZJH 整数化
        if (!scaleToInt(arr[i], &n)) {
            if (pErr) *pErr = QCoreApplication::translate("AsmPlcCodec", "值 %1 放大 1000 倍后超出 32 位整数，写不进 PLC").arg(arr[i]);
            return false;
        }
        putI32(&vec, i * 2, n);   // 20261010 ZJH 写进第 i 对字
    }
    if (pOut) *pOut = vec;   // 20261010 ZJH 写出
    return true;             // 20261010 ZJH 成功
}
}   // namespace

bool encodeAxis(const align::Axis3& axis, QVector<quint16>* pOut, QString* pErr) {
    return encodeTriple(axis.dX, axis.dY, axis.dD, pOut, pErr);   // 20261010 ZJH X / Y / D
}

bool decodeAxis(const QVector<quint16>& vecWords, int nOff, align::Axis3* pOut) {
    if (nOff < 0 || nOff + 6 > vecWords.size()) return false;   // 20261010 ZJH 字不够
    if (pOut) {
        pOut->dX = intToScale(getI32(vecWords, nOff));       // 20261010 ZJH X
        pOut->dY = intToScale(getI32(vecWords, nOff + 2));   // 20261010 ZJH Y
        pOut->dD = intToScale(getI32(vecWords, nOff + 4));   // 20261010 ZJH D
    }
    return true;   // 20261010 ZJH 成功
}

bool encodePose(const align::Pose& pose, QVector<quint16>* pOut, QString* pErr) {
    return encodeTriple(pose.dX, pose.dY, pose.dDeg, pOut, pErr);   // 20261010 ZJH X / Y / 角度
}

}   // namespace quartz::assembly
