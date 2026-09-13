#pragma once
#include <QtGlobal>

namespace quartz::foundation {

// 20260913 ZJH 进程内存快照（HC1 设计 §3.2）。四个字段分两组，语义差别很要紧：
//   工作集（WorkingSet）= 当前真正驻留物理内存的量。系统在内存紧张时会主动回收它，
//                         所以工作集回落**不等于**内存被释放了，**判泄漏不可靠**；
//   私有提交（PrivateUsage）= 本进程独占的已提交虚存。别人回收不走，只增不减才是真泄漏，
//                             **判泄漏看这个**。
// 各自另有一个由系统维护的历史峰值，不用自己滚动记录。
// 取不到时 bValid 为假且四个字段留 0——绝不留垃圾值（沿用 HeadlessRunner 既有 soak 采样的取舍）
struct ProcMemoryInfo {
    bool    bValid               = false;
    quint64 nWorkingSetBytes     = 0;
    quint64 nPeakWorkingSetBytes = 0;
    quint64 nPrivateBytes        = 0;
    quint64 nPeakPagefileBytes   = 0;
};

ProcMemoryInfo procMemory();                    // 当前进程；一次系统调用，微秒级
quint64        systemPhysicalBytes();           // 本机物理内存总量，取不到返回 0
quint64        systemAvailablePhysicalBytes();  // 当前可用物理内存，取不到返回 0

}
