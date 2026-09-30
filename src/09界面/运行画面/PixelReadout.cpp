#include "PixelReadout.h"

#include <QStringList>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20260925 ZJH 整数值（8/16 位图）不带小数；浮点图（去模糊、光度立体的输出）给 5 位有效数字
// 20260929 ZJH 16 位显示：由匿名的 valueText 改名公开为 pixelValueText，GL 引擎的读数共用这一套写法
QString pixelValueText(double d) {
    if (std::isfinite(d) && d == std::floor(d) && std::fabs(d) < 1e9) return QString::number(static_cast<qint64>(d));
    return QString::number(d, 'g', 5);
}

QString pixelReadoutText(int nW, int nH, bool bInside, int nRow, int nCol, const QVector<double>& vecVals,
                         const QString& strLabel) {
    if (nW <= 0 || nH <= 0) return QString();   // 没有底图：什么都不写
    const QString strSize = QStringLiteral("%1 %2×%3").arg(strLabel).arg(nW).arg(nH);   // 20260925 ZJH B5：前缀可换
    if (!bInside) return strSize;               // 鼠标在图外：只报尺寸
    QString strText = QStringLiteral("%1 · x %2 y %3").arg(strSize).arg(nCol).arg(nRow);
    if (vecVals.isEmpty()) return strText;      // 取不到值：坐标照报
    if (vecVals.size() == 1) return strText + QCoreApplication::translate("quartz::ui::PixelReadout", " · 灰度 ") + pixelValueText(vecVals.first());
    QStringList lst;
    for (double d : vecVals) lst << pixelValueText(d);
    const QString strTag = vecVals.size() == 3 ? QStringLiteral("RGB ") : QString();
    return strText + QStringLiteral(" · ") + strTag + lst.join(QLatin1Char(','));
}

}
