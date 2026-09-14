// 20260915 ZJH M3-T5：日志行筛选（见 LogFilter.h 头注）
#include "LogFilter.h"

namespace quartz::ui {

QString logLevelFilterName(LogLevelFilter f) {
    switch (f) {
    case LogLevelFilter::All:       return QStringLiteral("全部");
    case LogLevelFilter::WarnAndUp: return QStringLiteral("警告及以上");
    case LogLevelFilter::ErrorOnly: return QStringLiteral("只看错误");
    }
    return QString();
}

QStringList filterLogLines(const QStringList& lstLines, LogLevelFilter filter, const QString& strContains) {
    QStringList out;
    for (const QString& strLine : lstLines) {
        const bool bError = strLine.contains(QLatin1String("[ERROR]")) || strLine.contains(QLatin1String("[FATAL]"));
        const bool bWarn = strLine.contains(QLatin1String("[WARN ]"));
        if (filter == LogLevelFilter::ErrorOnly && !bError) continue;
        if (filter == LogLevelFilter::WarnAndUp && !bError && !bWarn) continue;
        if (!strContains.isEmpty() && !strLine.contains(strContains, Qt::CaseInsensitive)) continue;
        out << strLine;
    }
    return out;
}

}
