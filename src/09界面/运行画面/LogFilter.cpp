// 20260915 ZJH M3-T5：日志行筛选（见 LogFilter.h 头注）
#include "LogFilter.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

QString logLevelFilterName(LogLevelFilter f) {
    switch (f) {
    case LogLevelFilter::All:       return QCoreApplication::translate("quartz::ui::LogFilter", "全部");
    case LogLevelFilter::WarnAndUp: return QCoreApplication::translate("quartz::ui::LogFilter", "警告及以上");
    case LogLevelFilter::ErrorOnly: return QCoreApplication::translate("quartz::ui::LogFilter", "只看错误");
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
