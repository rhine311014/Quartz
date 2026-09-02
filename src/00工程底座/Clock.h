#pragma once
#include <QtGlobal>
#include <chrono>

namespace quartz::foundation {
// 20260902 ZJH 单调时钟，微秒。绝不用系统时间：现场 NTP 校时会让系统时间倒走，
// 帧龄会算成负数，队列的过期清除会整批误杀
inline qint64 nowUs() {
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}
}
