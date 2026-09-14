#pragma once
// 20260915 ZJH M3-T5（日志面板 U-12）：日志行的筛选——纯函数。RingSink 快照是已经格式化好的整行
// （"2026-09-02 17:40:01.123 [INFO ] [模块] [线程] 文本"），面板按级别标记与关键字筛，不重新解析日志结构
#include <QString>
#include <QStringList>

namespace quartz::ui {

enum class LogLevelFilter { All, WarnAndUp, ErrorOnly };

QString logLevelFilterName(LogLevelFilter f);   // 全部 / 警告及以上 / 只看错误
// 20260915 ZJH 按级别标记（"[WARN ]" / "[ERROR]" / "[FATAL]"）与关键字（大小写不敏感的子串，空 = 不筛）过滤；保持原顺序
QStringList filterLogLines(const QStringList& lstLines, LogLevelFilter filter, const QString& strContains = QString());

}
