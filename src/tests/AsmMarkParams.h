#pragma once
// 20261102 ZJH 第 3 刀 P1（U2 删 BV）：虚拟场景里 Mark 的形状匹配参数（图像级夹具 AsmImageRig 与演示方案生成器 TestAsmDemo 共用）。
// BV 那份是「区域模板 + 自定模型点 = Mark 中心」；换成形状匹配后要让报出的 row / col 仍是 Mark 中心：
// 训练框取整数角点、以中心就近的整像素为心 → 训练域重心就是那个整像素（不受 HALCON 对小数角点的取整影响），
// 原点偏移补上「真中心 − 整像素」。框只会比原外接框大不到 1 px（原框已含 4 px 余量）
#include "abi/ParamSet.h"   // abi::ParamSet
#include "AlignTypes.h"         // align::Vec2

#include <QRectF>
#include <QString>
#include <QVariantMap>
#include <cmath>

namespace quartz::test {

// 20261102 ZJH strRefImage = 参考图（绝对或相对配方根）；r = 参考图里 Mark 的外接框；c = 参考图里 Mark 的中心（像素，x 列 y 行）
inline quartz::abi::ParamSet asmMarkShapeParams(const QString& strRefImage, const QRectF& r, const quartz::align::Vec2& c) {
    const int nHalf = static_cast<int>(std::ceil(r.width() / 2.0));   // 20261102 ZJH 半边长（向上取整，不比原外接框小）
    const long nRow0 = std::lround(c.dY);   // 20261102 ZJH 中心就近的整像素：行
    const long nCol0 = std::lround(c.dX);   // 20261102 ZJH 中心就近的整像素：列
    quartz::abi::ParamSet ps;   // 20261102 ZJH 交回（其余键按形状匹配缺省：±5°、找 1 个）
    ps.set(QStringLiteral("refImage"), strRefImage);   // 20261102 ZJH 参考图（首次应用就训）
    ps.set(QStringLiteral("modelRoi"), QVariantMap{{QStringLiteral("r1"), static_cast<double>(nRow0 - nHalf)}, {QStringLiteral("c1"), static_cast<double>(nCol0 - nHalf)},
                                                   {QStringLiteral("r2"), static_cast<double>(nRow0 + nHalf)}, {QStringLiteral("c2"), static_cast<double>(nCol0 + nHalf)}});
    ps.set(QStringLiteral("originRow"), c.dY - static_cast<double>(nRow0));   // 20261102 ZJH 原点偏移：行
    ps.set(QStringLiteral("originCol"), c.dX - static_cast<double>(nCol0));   // 20261102 ZJH 原点偏移：列
    ps.set(QStringLiteral("minScore"), 0.6);   // 20261102 ZJH 门限照 BV 那份
    return ps;   // 20261102 ZJH 交回
}

}   // namespace quartz::test
