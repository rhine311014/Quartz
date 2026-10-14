#pragma once
// ============================================================================
// 20261014 ZJH Q12a-T3 进程级的调度提示（设计 docs/superpowers/specs/2026-10-14-quartz-q12a-latency-design.md §4 C1，裁定 Q12a-R5、R6）：
// Windows 11 会把它认为在后台的进程放进节能调度（EcoQoS：降频、偏小核）——GUI 被别的窗口挡住、无头运行时都可能被放进去。
// 本文件只包进程级接口（SetProcessInformation / GetProcessInformation 的 ProcessPowerThrottling），不碰系统设置（电源计划、核心停放、计时器分辨率）。
// 无状态（只调系统接口）：留在底座静态库里，各模块各链一份无妨（同 ProcMemory）。
// ============================================================================
#include <QString>   // 20261014 ZJH 失败原因

namespace quartz::foundation {

// 20261014 ZJH 本进程的节能调度设定
enum class PowerThrottling {
    System,   // 20261014 ZJH 交回系统管（缺省行为：系统按前台 / 后台自己判）
    Off,      // 20261014 ZJH 退出节能调度：始终按高性能调度（ControlMask = 执行速度、StateMask = 0）
    On,       // 20261014 ZJH 主动进节能调度（只给对照实验用）
};

// 20261014 ZJH 设本进程的节能调度；失败返回假并写原因（系统错误码）。
// 20261014 ZJH Q12a 评审 A-m4：*pbUnsupported = 失败是因为系统没有这一类（Windows 10 1709 之前、Server 2016），调用方据此只记 Info
bool setProcessPowerThrottling(PowerThrottling eSetting, QString* pErr = nullptr, bool* pbUnsupported = nullptr);

// 20261014 ZJH 读回本进程的设定；系统不支持读（较早的 Windows）或读失败返回假并写原因
bool processPowerThrottling(PowerThrottling* pOut, QString* pErr = nullptr);

// 20261014 ZJH Q12a-T3 C1（裁定 Q12a-R10）：环境变量 QUARTZ_POWER_THROTTLING 的值 → 设定（大小写、首尾空白不计）。
// 空 / off = 退出节能调度（缺省）；system = 交回系统管；on = 进节能调度（只给现场对照）。认不得的值按 off，并把 *pbKnown 置假（调用方记告警）
PowerThrottling parsePowerThrottling(const QString& strValue, bool* pbKnown = nullptr);

// 20261014 ZJH Q12a-T3 C1：起程序时调一次——按环境变量设本进程的节能调度，返回一句日志（中文，不进译文）。
// 20261014 ZJH Q12a 评审 A-m4：*pbWarn = 这句该记告警（系统支持却设不上、环境变量认不得、设成了进节能调度）；系统不支持这一类只记 Info。
// 调用处：GUI（日志起来之后）、无头（同）、评估与 FFT 优化（打到标准输出）、quartz_asm_bench、测试程序（评审 A-m2 / A-m3）。
// 缺省退出节能调度的理由：缺省测不出差别，但强制进节能调度时 16 台尾巴 ×4、整拍 P99 ×2（docs/reference/q12a-latency-bench.md）；
// GUI 被挡住 / 最小化、无头运行时 Windows 可能自动把进程放进去
QString applyStartupPowerThrottling(bool* pbWarn = nullptr);

}   // namespace quartz::foundation
