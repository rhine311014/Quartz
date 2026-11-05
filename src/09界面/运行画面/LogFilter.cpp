// 20260915 ZJH M3-T5：日志行筛选（见 LogFilter.h 头注）
#include "LogFilter.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20261031 ZJH 日志级别筛选项在下拉框里显示的名字
QString logLevelFilterName(LogLevelFilter f) {
    switch (f) {  // 20261031 ZJH 按筛选档取译文
    case LogLevelFilter::All:       return QCoreApplication::translate("quartz::ui::LogFilter", "全部");  // 20261031 ZJH 不筛级别
    case LogLevelFilter::WarnAndUp: return QCoreApplication::translate("quartz::ui::LogFilter", "警告及以上");  // 20261031 ZJH 只留警告、错误、致命
    case LogLevelFilter::ErrorOnly: return QCoreApplication::translate("quartz::ui::LogFilter", "只看错误");   // 20261031 ZJH 只留错误与致命
    }
    return QString();  // 20261031 ZJH 未知档：空名
}

// 20261031 ZJH 按级别与关键字筛日志行，保持原顺序
QStringList filterLogLines(const QStringList& lstLines, LogLevelFilter filter, const QString& strContains) {
    QStringList out;  // 20261031 ZJH 筛下来留着的行
    for (const QString& strLine : lstLines) {  // 20261031 ZJH 逐行判，lstLines 全部过一遍
        const bool bError = strLine.contains(QLatin1String("[ERROR]")) || strLine.contains(QLatin1String("[FATAL]"));  // 20261031 ZJH 本行是错误或致命级
        const bool bWarn = strLine.contains(QLatin1String("[WARN ]"));  // 20261031 ZJH 本行是警告级（标签按定宽补了空格）
        if (filter == LogLevelFilter::ErrorOnly && !bError) continue;   // 20261031 ZJH 只看错误：不是错误的跳过
        if (filter == LogLevelFilter::WarnAndUp && !bError && !bWarn) continue;  // 20261031 ZJH 警告及以上：两种都不是的跳过
        if (!strContains.isEmpty() && !strLine.contains(strContains, Qt::CaseInsensitive)) continue;  // 20261031 ZJH 有关键字时不含它的跳过（不分大小写）
        out << strLine;  // 20261031 ZJH 通过筛选，留下
    }
    return out;          // 20261031 ZJH 交回筛剩的行
}

}
