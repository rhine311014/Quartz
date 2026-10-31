#include "PixelReadout.h"

#include <QStringList>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20260925 ZJH 整数值（8/16 位图）不带小数；浮点图（去模糊、光度立体的输出）给 5 位有效数字
// 20260929 ZJH 16 位显示：由匿名的 valueText 改名公开为 pixelValueText，GL 引擎的读数共用这一套写法
QString pixelValueText(double d) {
    if (std::isfinite(d) && d == std::floor(d) && std::fabs(d) < 1e9) return QString::number(static_cast<qint64>(d));  // 20261031 ZJH 有限的整数值：按整数写，不带小数点
    return QString::number(d, 'g', 5);  // 20261031 ZJH 其余按 5 位有效数字写
}

// 20261031 ZJH 拼图像角落的读数：尺寸、鼠标坐标、该点的值
QString pixelReadoutText(int nW, int nH, bool bInside, int nRow, int nCol, const QVector<double>& vecVals,
                         const QString& strLabel) {
    if (nW <= 0 || nH <= 0) return QString();   // 没有底图：什么都不写
    const QString strSize = QStringLiteral("%1 %2×%3").arg(strLabel).arg(nW).arg(nH);   // 20260925 ZJH B5：前缀可换
    if (!bInside) return strSize;               // 鼠标在图外：只报尺寸
    QString strText = QStringLiteral("%1 · x %2 y %3").arg(strSize).arg(nCol).arg(nRow);  // 20261031 ZJH 尺寸后跟鼠标所在的列 x、行 y
    if (vecVals.isEmpty()) return strText;      // 取不到值：坐标照报
    if (vecVals.size() == 1) return strText + QCoreApplication::translate("quartz::ui::PixelReadout", " · 灰度 ") + pixelValueText(vecVals.first());  // 20261031 ZJH 单通道：按灰度报
    QStringList lst;  // 20261031 ZJH 多通道各通道的值
    for (double d : vecVals) lst << pixelValueText(d);  // 20261031 ZJH 每个通道按同一写法转成字
    const QString strTag = vecVals.size() == 3 ? QStringLiteral("RGB ") : QString();  // 20261031 ZJH 正好三通道才标「RGB」，其余通道数不标
    return strText + QStringLiteral(" · ") + strTag + lst.join(QLatin1Char(','));     // 20261031 ZJH 尺寸坐标后跟各通道值，逗号隔开
}

}
