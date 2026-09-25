#include "FooterText.h"

namespace quartz::ui {

QString uptimeText(qint64 nSecs) {
    if (nSecs < 0) nSecs = 0;   // 时钟回拨之类的异常输入：按 0 摆，不写负数
    if (nSecs < 60) return QStringLiteral("已运行 %1秒").arg(nSecs);
    const qint64 nMins = nSecs / 60;
    if (nMins < 60) return QStringLiteral("已运行 %1分").arg(nMins);
    const qint64 nHours = nMins / 60;
    if (nHours < 24) return QStringLiteral("已运行 %1时%2分").arg(nHours).arg(nMins % 60, 2, 10, QLatin1Char('0'));
    // 20260925 ZJH 按天之后只到小时：跑了三天的产线，分钟已经没有意义，宽度也要收住
    return QStringLiteral("已运行 %1天%2时").arg(nHours / 24).arg(nHours % 24, 2, 10, QLatin1Char('0'));
}

QString memoryText(quint64 nBytes) {
    if (nBytes == 0) return QStringLiteral("内存 —");   // 取不到：不写「0 MB」，那读起来像"一点没用"
    constexpr double kMiB = 1024.0 * 1024.0;
    const double dMiB = static_cast<double>(nBytes) / kMiB;
    if (dMiB < 1024.0) return QStringLiteral("内存 %1 MB").arg(static_cast<qint64>(dMiB + 0.5));
    return QStringLiteral("内存 %1 GB").arg(dMiB / 1024.0, 0, 'f', 2);
}

QString disabledChipText(int nDisabled) {
    if (nDisabled <= 0) return QString();   // 没有停用的：这一格藏起来
    return QStringLiteral("停用 %1").arg(nDisabled);
}

}
