#include "ProcMemory.h"
// 20260913 ZJH windows.h 必须排在 psapi.h 前面（后者依赖前者的基础类型），与 HeadlessRunner.cpp 顶部
// 同款注意事项；NOMINMAX 与 WIN32_LEAN_AND_MEAN 由构建系统全局定义，这里不重复定义
#include <windows.h>
#include <psapi.h>

namespace quartz::foundation {

// 20261031 ZJH 取当前进程的内存快照，取不到时 bValid 为假、四个字段为 0
ProcMemoryInfo procMemory() {
    ProcMemoryInfo info;                // 20261031 ZJH 返回值，缺省 bValid 为假、四个字段为 0
    // 20260913 ZJH 用 EX 版结构体：它比基础版多一个 PrivateUsage（私有提交）字段，判泄漏要看的就是这个。
    // cb 必须填 EX 版自身的大小；填成基础版的大小，系统只会回填前半截，PrivateUsage 读到的是未初始化内存
    PROCESS_MEMORY_COUNTERS_EX pmc{};   // 值初始化清零
    pmc.cb = sizeof(pmc);               // 20261031 ZJH 告诉系统按 EX 版回填，才拿得到 PrivateUsage
    // 20260913 ZJH API 只认基础版指针，EX 版是它的超集（前缀布局相同），转换是 psapi 的既定用法
    if (!GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
        return info;   // bValid 仍为假，四个字段留 0
    }
    info.bValid               = true;  // 20261031 ZJH 取到了，下面四个字段可信
    info.nWorkingSetBytes     = static_cast<quint64>(pmc.WorkingSetSize);  // 20261031 ZJH 当前驻留物理内存的量
    info.nPeakWorkingSetBytes = static_cast<quint64>(pmc.PeakWorkingSetSize);  // 20261031 ZJH 工作集的历史峰值（系统维护）
    info.nPrivateBytes        = static_cast<quint64>(pmc.PrivateUsage);        // 20261031 ZJH 私有提交，判泄漏看这个
    info.nPeakPagefileBytes   = static_cast<quint64>(pmc.PeakPagefileUsage);   // 20261031 ZJH 私有提交的历史峰值（系统里叫页面文件用量峰值）
    return info;  // 20261031 ZJH 返回填好的快照
}

// 20260913 ZJH 两个系统量共用一次 GlobalMemoryStatusEx。失败一律让调用方拿到 0，
// 由调用方按「0 = 问不出来」处理——HC1-T4 的内存闸门就是这么用的：问不出物理内存时不设闸门，
// 而不是拿 0 当上限把所有方案都拒掉（那是把「探测失败」升级成「全线停产」）
static bool globalMemory(MEMORYSTATUSEX* pOut) {
    MEMORYSTATUSEX st{};        // 20261031 ZJH 先取到局部变量里，成功了才拷给调用方
    st.dwLength = sizeof(st);   // 同 pmc.cb：不填系统直接拒绝
    if (!GlobalMemoryStatusEx(&st)) return false;  // 20261031 ZJH 系统调用失败：告诉调用方问不出来
    *pOut = st;                 // 20261031 ZJH 成功才拷出，失败时调用方那份保持清零
    return true;                // 20261031 ZJH 取到了
}

// 20261031 ZJH 本机物理内存总量（字节），取不到返回 0
quint64 systemPhysicalBytes() {
    MEMORYSTATUSEX st{};  // 20261031 ZJH 接系统回填的内存状态，初始全 0
    return globalMemory(&st) ? static_cast<quint64>(st.ullTotalPhys) : quint64{0};  // 20261031 ZJH 取到就返回物理内存总量，失败返回 0
}

// 20261031 ZJH 当前可用物理内存（字节），取不到返回 0
quint64 systemAvailablePhysicalBytes() {
    MEMORYSTATUSEX st{};  // 20261031 ZJH 接系统回填的内存状态，初始全 0
    return globalMemory(&st) ? static_cast<quint64>(st.ullAvailPhys) : quint64{0};  // 20261031 ZJH 取到就返回可用物理内存，失败返回 0
}

}
