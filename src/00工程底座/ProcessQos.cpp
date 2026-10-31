#include "ProcessQos.h"
#include <QtGlobal>           // 20261014 ZJH qEnvironmentVariable
#ifndef NOMINMAX              // 20261031 ZJH 构建系统没定义时才补上
#define NOMINMAX              // 20261014 ZJH 别让 windows.h 的 min / max 宏撞 std::min / std::max
#endif
#ifndef WIN32_LEAN_AND_MEAN   // 20261031 ZJH 构建系统没定义时才补上
#define WIN32_LEAN_AND_MEAN   // 20261014 ZJH Q12a：windows.h 只带常用部分（少编译、少宏冲突）
#endif
#include <windows.h>          // 20261014 ZJH SetProcessInformation / GetProcessInformation（ProcessPowerThrottling）

namespace quartz::foundation {

// 20261031 ZJH 设本进程的节能调度：失败返回假并写原因，系统没有这一类时置 pbUnsupported
bool setProcessPowerThrottling(PowerThrottling eSetting, QString* pErr, bool* pbUnsupported) {
    if (pbUnsupported) *pbUnsupported = false;   // 20261014 ZJH 先当系统支持
    PROCESS_POWER_THROTTLING_STATE st{};          // 20261014 ZJH 节能调度设定
    st.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;   // 20261014 ZJH 结构版本（系统按它认字段）
    // 20261014 ZJH ControlMask 有「执行速度」位 = 由本进程自己定；StateMask 有该位 = 进节能调度、没有 = 退出
    st.ControlMask = eSetting == PowerThrottling::System ? 0u : static_cast<ULONG>(PROCESS_POWER_THROTTLING_EXECUTION_SPEED);
    // 20261031 ZJH 只有「进节能调度」才置状态位，另外两种都清零
    st.StateMask = eSetting == PowerThrottling::On ? static_cast<ULONG>(PROCESS_POWER_THROTTLING_EXECUTION_SPEED) : 0u;
    // 20261014 ZJH 设不上：报系统错误码；参数错 / 不支持 = 这个系统没有这一类（Windows 10 1709 起才有，Q12a 评审 A-m4）
    if (!SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &st, sizeof(st))) {
        const DWORD nCode = GetLastError();   // 20261014 ZJH 系统错误码
        // 20261031 ZJH 参数错或不支持 = 这个系统没有这一类设定
        if (pbUnsupported) *pbUnsupported = nCode == ERROR_INVALID_PARAMETER || nCode == ERROR_NOT_SUPPORTED;
        if (pErr) *pErr = QStringLiteral("SetProcessInformation(ProcessPowerThrottling) failed, error %1").arg(nCode);   // i18n: skip（日志）
        return false;   // 20261014 ZJH 失败
    }
    return true;   // 20261014 ZJH 设上了
}

// 20261031 ZJH 读回本进程的节能调度设定，读不了返回假并写原因
bool processPowerThrottling(PowerThrottling* pOut, QString* pErr) {
    PROCESS_POWER_THROTTLING_STATE st{};   // 20261014 ZJH 读回的设定
    st.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;   // 20261014 ZJH 结构版本
    // 20261014 ZJH 读不了（较早的系统不支持读这一类）：报系统错误码
    if (!GetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &st, sizeof(st))) {
        if (pErr) *pErr = QStringLiteral("GetProcessInformation(ProcessPowerThrottling) failed, error %1").arg(GetLastError());   // i18n: skip（日志）
        return false;   // 20261014 ZJH 失败
    }
    // 20261014 ZJH 没有「执行速度」控制位 = 交回系统；有则看状态位：进 / 退出节能调度
    if ((st.ControlMask & PROCESS_POWER_THROTTLING_EXECUTION_SPEED) == 0) {
        if (pOut) *pOut = PowerThrottling::System;   // 20261014 ZJH 系统管
    } else {       // 20261031 ZJH 有控制位：本进程自己定的，再看状态位
        if (pOut) *pOut = (st.StateMask & PROCESS_POWER_THROTTLING_EXECUTION_SPEED) != 0 ? PowerThrottling::On : PowerThrottling::Off;   // 20261014 ZJH 本进程定的
    }
    return true;   // 20261014 ZJH 读到了
}

// 20261031 ZJH 把环境变量的值解析成设定，认不得的按 off 并把 pbKnown 置假
PowerThrottling parsePowerThrottling(const QString& strValue, bool* pbKnown) {
    const QString strKey = strValue.trimmed().toLower();   // 20261014 ZJH 大小写、首尾空白不计
    if (pbKnown) *pbKnown = true;                          // 20261014 ZJH 先当认得
    if (strKey.isEmpty() || strKey == QStringLiteral("off")) return PowerThrottling::Off;   // 20261014 ZJH 缺省：退出节能调度
    if (strKey == QStringLiteral("system")) return PowerThrottling::System;                 // 20261014 ZJH 交回系统管
    if (strKey == QStringLiteral("on")) return PowerThrottling::On;                         // 20261014 ZJH 进节能调度（现场对照）
    if (pbKnown) *pbKnown = false;                         // 20261014 ZJH 认不得
    return PowerThrottling::Off;                           // 20261014 ZJH 按缺省
}

// 20261031 ZJH 起程序时调一次：按环境变量设节能调度，返回一句日志，pbWarn 表示这句该不该记告警
QString applyStartupPowerThrottling(bool* pbWarn) {
    const QString strEnv = qEnvironmentVariable("QUARTZ_POWER_THROTTLING");   // 20261014 ZJH 现场不改代码做对照的口子（同 HC4 的 QUARTZ_HALCON_MEM_CACHE）
    bool bKnown = true;                                                        // 20261014 ZJH 环境变量认不认得
    const PowerThrottling eSetting = parsePowerThrottling(strEnv, &bKnown);    // 20261014 ZJH 要设成什么
    QString strErr;                                                            // 20261014 ZJH 设不上的原因
    bool bUnsupported = false;                                                 // 20261014 ZJH 系统没有这一类
    const bool bSet = setProcessPowerThrottling(eSetting, &strErr, &bUnsupported);   // 20261014 ZJH 设
    // 20261014 ZJH Q12a 评审 A-m4：该记告警的三种——设不上（系统支持却失败）、环境变量认不得、设成了进节能调度（会降性能，现场对照完别忘了撤）
    if (pbWarn) *pbWarn = (!bSet && !bUnsupported) || !bKnown || (bSet && eSetting == PowerThrottling::On);
    // 20261014 ZJH 系统不支持：只说一句，不当错误
    if (!bSet && bUnsupported) return QStringLiteral("节能调度：这个系统不支持进程级设定（Windows 10 1709 起才有），跳过");   // i18n: skip（日志）
    // 20261014 ZJH 设不上：说原因
    if (!bSet) return QStringLiteral("节能调度设不上（%1）：%2").arg(strEnv.isEmpty() ? QStringLiteral("off") : strEnv, strErr);   // i18n: skip（日志）
    // 20261014 ZJH 设上了：说设成了什么
    QString strLog;   // 20261014 ZJH 一句日志
    // 20261031 ZJH 设成了退出节能调度（缺省）
    if (eSetting == PowerThrottling::Off) {
        strLog = QStringLiteral("节能调度：已退出（Windows 不会给本进程降频、把线程挪到小核）");   // i18n: skip（日志）
    } else if (eSetting == PowerThrottling::System) {                    // 20261031 ZJH 交回系统管
        strLog = QStringLiteral("节能调度：交回系统管");   // i18n: skip（日志）
    } else {  // 20261031 ZJH 设成了进节能调度
        strLog = QStringLiteral("节能调度：已进入（会降频、偏小核，只给现场对照用，对照完撤掉环境变量）");   // i18n: skip（日志）
    }
    // 20261014 ZJH 按环境变量设的：说按哪个值（认不得的说按 off）
    if (!strEnv.isEmpty()) {
        strLog += bKnown ? QStringLiteral("（环境变量 QUARTZ_POWER_THROTTLING=%1）").arg(strEnv)                // i18n: skip（日志）
                         : QStringLiteral("（环境变量 QUARTZ_POWER_THROTTLING=%1 认不得，按 off）").arg(strEnv);   // i18n: skip（日志）
    }
    return strLog;   // 20261014 ZJH 一句日志
}

}   // namespace quartz::foundation
