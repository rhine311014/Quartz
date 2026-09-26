#include "IdleLogout.h"

#ifdef Q_OS_WIN
// 20260925 ZJH 只要 GetLastInputInfo / GetTickCount。NOMINMAX / WIN32_LEAN_AND_MEAN 已由顶层 CMakeLists 全局定义，这里不重复
#include <windows.h>
#endif

namespace quartz::ui {

quint32 idleMsBetween(quint32 nNowTick, quint32 nLastInputTick) {
    return nNowTick - nLastInputTick;   // 无符号相减：now 回绕到小数、last 还停在大数时，差值照样是真实间隔
}

IdleDecision decideIdle(quint32 nIdleMs, bool bEnabled, int nMinutes, bool bElevated) {
    // 20260925 ZJH 三种情况一律不管：开关关着、本来就是操作员、分钟数非法（设置被手改成 0 或负数，当关处理）
    if (!bEnabled || !bElevated || nMinutes <= 0) return {};
    const quint64 nLimitMs = static_cast<quint64>(nMinutes) * 60000ULL;   // 64 位：分钟数再大也不溢出
    if (nIdleMs >= nLimitMs) return {IdleAction::Logout, 0};              // 到点
    const quint64 nLeftMs = nLimitMs - nIdleMs;
    // 20260925 ZJH 进了预警窗：秒数向上取整——剩 0.4 秒写「1 秒」，不写「0 秒」
    if (nLeftMs <= static_cast<quint64>(kIdleWarnSeconds) * 1000ULL) {
        return {IdleAction::Warn, static_cast<int>((nLeftMs + 999ULL) / 1000ULL)};
    }
    return {};   // 还早
}

quint32 systemIdleMs() {
#ifdef Q_OS_WIN
    LASTINPUTINFO lii;
    lii.cbSize = sizeof(lii);   // 结构体自报大小，API 的硬性要求
    if (!GetLastInputInfo(&lii)) return 0;   // 取不到按「刚动过」算（见头文件）
    // 20260925 ZJH 两边都用 32 位 tick：GetTickCount 与 dwTime 同一个时基、同一种回绕
    return idleMsBetween(static_cast<quint32>(GetTickCount()), static_cast<quint32>(lii.dwTime));
#else
    return 0;   // 非 Windows：没有这条系统调用，永不闲置
#endif
}

}
