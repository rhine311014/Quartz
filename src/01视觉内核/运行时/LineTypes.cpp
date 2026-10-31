// 20261015 ZJH Q13a-T1 产线运行时的公共类型：编码与名字（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §2、§4）
#include "LineTypes.h"

#include "Audit.h"   // 20261015 ZJH 界面来的命令记在当前登录用户头上

#include <QCoreApplication>

namespace quartz::vision {

// 20261031 ZJH 产线状态转成 MERLIC 状态码（按位拼的整数），供 PLC 读
int lineStateCode(LineState eState, bool bTakenOver) {
    // 20261015 ZJH 接管时照 MERLIC 报 OperationalFrontendAccessMode（第 3、8 位），取代自动模式下的子状态
    if (bTakenOver) return 264;
    switch (eState) {                                  // 20261015 ZJH 枚举全覆盖、不写 default：漏值时 /w44062 报出来
        case LineState::Preoperational:  return 1;     // 20261015 ZJH 第 0 位
        case LineState::Halted:          return 2;     // 20261015 ZJH 第 1 位
        case LineState::Error:           return 4;     // 20261015 ZJH 第 2 位
        case LineState::Initialized:     return 24;    // 20261015 ZJH 第 3、4 位（自动模式 + 已初始化）
        case LineState::Ready:           return 40;    // 20261015 ZJH 第 3、5 位
        case LineState::SingleExecution: return 72;    // 20261015 ZJH 第 3、6 位
        case LineState::Running:         return 136;   // 20261015 ZJH 第 3、7 位（连续执行）
    }
    return 4;   // 20261015 ZJH 兜底：上面已全覆盖，这行只为消掉「不是所有路径都返回值」
}

// 20261031 ZJH 产线状态转成本软件自定义的状态位字，供 PLC 与界面按位读
quint16 lineStatusBits(LineState eState, bool bBusy, bool bTakenOver) {
    quint16 nBits = 0;   // 20261015 ZJH 逐位拼
    // 20261015 ZJH 就绪位 = 此刻收得下「启动」：就绪、不忙、没被界面接管
    if (eState == LineState::Ready && !bBusy && !bTakenOver) nBits |= linebits::kReady;
    // 20261015 ZJH 运行位：连续或单次
    if (eState == LineState::Running || eState == LineState::SingleExecution) nBits |= linebits::kRunning;
    if (eState == LineState::Error) nBits |= linebits::kError;                 // 20261015 ZJH 出错
    if (bTakenOver) nBits |= linebits::kTakenOver;                             // 20261015 ZJH 界面已接管
    if (bBusy) nBits |= linebits::kBusy;                                       // 20261015 ZJH 生命周期动作进行中
    if (eState == LineState::Halted) nBits |= linebits::kHalted;               // 20261015 ZJH 停机
    if (eState == LineState::Initialized) nBits |= linebits::kInitialized;     // 20261015 ZJH 未装配
    if (eState == LineState::Preoperational) nBits |= linebits::kPreop;        // 20261015 ZJH 启动中
    return nBits;   // 20261015 ZJH 交回
}

// 20261018 ZJH Q13f-T4：状态位字 → 一个词（见头文件）
QString lineBitsWord(quint16 nBits) {
    if (nBits & linebits::kError) return QCoreApplication::translate("LineTypes", "出错");            // 20261018 ZJH 出错态
    if (nBits & linebits::kTakenOver) return QCoreApplication::translate("LineTypes", "已接管");      // 20261018 ZJH 界面接管着（那台机本机在操作）
    if (nBits & linebits::kHalted) return QCoreApplication::translate("LineTypes", "停机");           // 20261018 ZJH 停机（要复位）
    if (nBits & linebits::kInitialized) return QCoreApplication::translate("LineTypes", "未装配");   // 20261018 ZJH 没有可运行的工位 / 已卸载
    if (nBits & linebits::kPreop) return QCoreApplication::translate("LineTypes", "启动中");          // 20261018 ZJH 开机 / 复位途中
    if (nBits & linebits::kBusy) return QCoreApplication::translate("LineTypes", "忙");               // 20261018 ZJH 生命周期动作进行中
    if (nBits & linebits::kRunning) return QCoreApplication::translate("LineTypes", "运行中");        // 20261018 ZJH 连续或单次运行
    if (nBits & linebits::kReady) return QCoreApplication::translate("LineTypes", "就绪");            // 20261018 ZJH 停着、能起
    return QCoreApplication::translate("LineTypes", "状态未知");                                       // 20261018 ZJH 一位都没有（不该出现）
}

// 20261031 ZJH 产线状态的中文原名，写审计与日志用，不翻译
QString lineStateName(LineState eState) {
    // 20261015 ZJH 审计与日志用的中文原文（i18n: skip）
    switch (eState) {
        case LineState::Preoperational:  return QStringLiteral("启动中");     // i18n: skip
        case LineState::Initialized:     return QStringLiteral("未装配");     // i18n: skip
        case LineState::Ready:           return QStringLiteral("就绪");       // i18n: skip
        case LineState::SingleExecution: return QStringLiteral("单次运行");   // i18n: skip
        case LineState::Running:         return QStringLiteral("运行中");     // i18n: skip
        case LineState::Error:           return QStringLiteral("出错");       // i18n: skip
        case LineState::Halted:          return QStringLiteral("停机");       // i18n: skip
    }
    return QStringLiteral("出错");   // 20261015 ZJH 兜底（i18n: skip）
}

// 20261031 ZJH 产线状态的界面文字，随界面语言翻译
QString lineStateText(LineState eState) {
    // 20261015 ZJH 界面文字（翻译）
    switch (eState) {
        // 20261031 ZJH 启动中：开机或复位途中
        case LineState::Preoperational:  return QCoreApplication::translate("quartz::vision::LineRuntime", "启动中");
        // 20261031 ZJH 未装配：没有可运行的工位或已卸载
        case LineState::Initialized:     return QCoreApplication::translate("quartz::vision::LineRuntime", "未装配");
        // 20261031 ZJH 就绪：停着、收得下启动
        case LineState::Ready:           return QCoreApplication::translate("quartz::vision::LineRuntime", "就绪");
        // 20261031 ZJH 单次运行：只跑一件
        case LineState::SingleExecution: return QCoreApplication::translate("quartz::vision::LineRuntime", "单次运行");
        // 20261031 ZJH 运行中：连续执行
        case LineState::Running:         return QCoreApplication::translate("quartz::vision::LineRuntime", "运行中");
        // 20261031 ZJH 出错：要确认错误才能继续
        case LineState::Error:           return QCoreApplication::translate("quartz::vision::LineRuntime", "出错");
        // 20261031 ZJH 停机：要复位才能再起
        case LineState::Halted:          return QCoreApplication::translate("quartz::vision::LineRuntime", "停机");
    }
    return QCoreApplication::translate("quartz::vision::LineRuntime", "出错");   // 20261015 ZJH 兜底
}

// 20261031 ZJH 把 PLC 送来的整数命令码转成命令枚举，认不得返回假
bool lineCommandFromCode(int nCode, LineCommand* pOut) {
    // 20261015 ZJH 只认 MERLIC 定义的 0..11；其余（含负数）一律不认，交给调用方回「命令码不认识」
    if (nCode < 0 || nCode > static_cast<int>(LineCommand::AcknowledgeError)) return false;
    if (pOut) *pOut = static_cast<LineCommand>(nCode);   // 20261015 ZJH 取值连续，直接转
    return true;   // 20261015 ZJH 认得
}

// 20261031 ZJH 命令的中文原名，写审计与日志用，不翻译
QString lineCommandName(LineCommand eCmd) {
    // 20261015 ZJH 审计与日志用的中文原文（i18n: skip）
    switch (eCmd) {
        case LineCommand::None:                return QStringLiteral("无命令");     // i18n: skip
        case LineCommand::SelectModeAutomatic: return QStringLiteral("选自动模式");  // i18n: skip
        case LineCommand::PrepareRecipe:       return QStringLiteral("准备配方");   // i18n: skip
        case LineCommand::UnprepareRecipe:     return QStringLiteral("卸载配方");   // i18n: skip
        case LineCommand::StartSingleJob:      return QStringLiteral("单次运行");   // i18n: skip
        case LineCommand::StartContinuous:     return QStringLiteral("产线启动");   // i18n: skip
        case LineCommand::Halt:                return QStringLiteral("产线停机");   // i18n: skip
        case LineCommand::Reset:               return QStringLiteral("产线复位");   // i18n: skip
        case LineCommand::Stop:                return QStringLiteral("产线停止");   // i18n: skip
        case LineCommand::Abort:               return QStringLiteral("产线中止");   // i18n: skip
        case LineCommand::DequeueResult:       return QStringLiteral("结果出队");   // i18n: skip
        case LineCommand::AcknowledgeError:    return QStringLiteral("确认错误");   // i18n: skip
    }
    return QStringLiteral("无命令");   // 20261015 ZJH 兜底（i18n: skip）
}

// 20261031 ZJH 算出这条命令记在谁头上，审计的操作者一栏用
QString lineActorOf(const LineCaller& caller) {
    if (!caller.strUser.isEmpty()) return caller.strUser;   // 20261015 ZJH 调用方点了名就用它
    switch (caller.eSource) {  // 20261031 ZJH 没点名时按命令来源给一个固定称呼
        case LineSource::Ui:         return foundation::Audit::user();   // 20261015 ZJH 界面：当前登录用户（空时审计写「未登录」）
        case LineSource::Plc:        return QStringLiteral("PLC");      // i18n: skip
        case LineSource::Io:         return QStringLiteral("IO");       // i18n: skip
        case LineSource::Boot:       return QStringLiteral("系统");     // i18n: skip
        case LineSource::Recipe:     return QStringLiteral("系统");     // i18n: skip
        case LineSource::Reassemble: return QStringLiteral("系统");     // i18n: skip
        case LineSource::Link:       return QStringLiteral("主机");     // i18n: skip
        case LineSource::Plugin:     return QStringLiteral("通讯插件");  // 20261020 ZJH Q15a：没点名的插件命令（宿主都会点名「插件:<实例名>」；i18n: skip）
    }
    return QStringLiteral("系统");   // 20261015 ZJH 兜底（i18n: skip）
}

}   // namespace quartz::vision
