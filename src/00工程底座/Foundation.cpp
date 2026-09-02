#include "Foundation.h"
#include "Logger.h"
#include "Watchdog.h"
#include <string>
namespace quartz::foundation {
const char* versionString() {
    // 20260902 ZJH 唯一真值是头文件里的两个常量；S0-b 的插件指纹按字符串精确比对，绝不能手写第二份
    static const std::string s_strVersion = std::to_string(kVersionMajor) + "." + std::to_string(kVersionMinor);
    return s_strVersion.c_str();
}

void shutdownFoundation() {
    // 20260902 ZJH 这条日志得赶在停日志之前写，否则「底座停机」这件事在日志里一点痕迹都没有
    QZ_LOGI("Foundation", QStringLiteral("底座停机：先停看门狗，再停日志"));
    // 20260902 ZJH 先看门狗：巡检线程一停，正在退出的 worker 就不会再被误报 Warn/Alarm
    Watchdog::instance().stop();
    // 20260902 ZJH 日志垫底：stop 会排空队列并 flush 全部 sink，上面几步的停机日志到这里才真正落盘
    Logger::instance().stop();
}
}
