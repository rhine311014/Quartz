#pragma once
// 20261015 ZJH Q13a-T5 顶栏运行态 chip 与启停按钮显示什么（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §6）。
// 纯函数：输入产线运行时与控制服务此刻的事实，输出 chip 的圆点 / 文字 / 后缀 / 色调 / tooltip、启停按钮的字样 / 可用 / 提示 / 按下去发哪条命令。
// 20261028 ZJH P3-z：「圆点」现在是状态图标名（见 LineViewState::strIcon），不再是字符
// 抽出来是为了用例直接核每一种组合（不起窗口）；TopBar 只照着摆
#include "LineTypes.h"   // 20261015 ZJH 状态、命令

#include <QString>

namespace quartz::ui {

// 20261015 ZJH 输入：此刻的事实
struct LineViewInput {
    vision::LineState eState = vision::LineState::Preoperational;   // 20261015 ZJH 产线状态
    bool    bBusy = false;          // 20261015 ZJH 生命周期动作进行中
    QString strBusyLabel;           // 20261015 ZJH 在做什么的短说法（启动中 / 停止中 / 换型中…）
    QString strBusyWhat;            // 20261015 ZJH 在做什么的全文（tooltip）
    bool    bRemote = false;        // 20261015 ZJH 受 PLC 控制（Q13e：受任何一方控制）
    QString strRemoteBy;            // 20261018 ZJH Q13e-T1：受谁控制（「PLC」「IO」「PLC + IO」；空 = 按「PLC」，只有控制块时的老口径）
    bool    bTakenOver = false;     // 20261015 ZJH 界面接管着
    QString strTakenBy;             // 20261015 ZJH 接管人
    QString strLastError;           // 20261015 ZJH 最近一次进出错态的原因
    QString strCtlSummary;          // 20261015 ZJH 控制块一句话（通道、地址、基址；没启用 = 空）
    bool    bCtlLinkOk = false;     // 20261015 ZJH 控制块最近一拍读写成没成
    QString strCtlLinkError;        // 20261015 ZJH 控制块最近一次读写失败原文
    QString strCtlProblem;          // 20261015 ZJH 控制块配置坏了 / 起不来的原因（没启用成）
    QString strIoSummary;           // 20261018 ZJH Q13e-T1：IO 控制线一句话（设备、线；没启用 = 空）
    bool    bIoLinkOk = false;      // 20261018 ZJH IO 控制线最近一拍读写成没成
    QString strIoLinkError;         // 20261018 ZJH IO 控制线最近一次读写失败原文
    QString strIoProblem;           // 20261018 ZJH IO 控制线配置坏了 / 起不来的原因（没启用成）
    bool    bUnprepared = false;    // 20261015 ZJH Q13b：配方被卸载了（PLC 发 3）
};

// 20261015 ZJH chip 的色调（TopBar 按主题取色）
enum class LineTone {
    Neutral,   // 20261015 ZJH 停着（就绪 / 未装配 / 停机）
    Good,      // 20261015 ZJH 运行中
    Bad,       // 20261015 ZJH 出错
    Busy,      // 20261015 ZJH 生命周期动作进行中
};

// 20261015 ZJH 输出：顶栏照着摆
struct LineViewState {
    // 20261028 ZJH P3-z（设计 §2 不拿 ● ○ ✕ 当图标）：原来是圆点字符 strDot（● ○ ✕ …）、拼在 chip 文字前面；改成图标名（IconNames.h），
    // 顶栏挂在 chip 左边的图标位、按色调取色——在跑 circle-dot、停着 circle、出错 circle-x、忙 timer
    QString            strIcon;          // 20261028 ZJH 状态图标名
    LineTone           eTone = LineTone::Neutral;   // 20261015 ZJH 色调
    QString            strText;          // 20261015 ZJH 状态文字（运行中 / 就绪 / 出错 / 启动中…）
    QString            strSuffix;        // 20261015 ZJH 控制方后缀（受控：「PLC」；接管：「接管」；不受控：空）。Q13e：受控写控制方（PLC / IO / PLC + IO）
    QString            strTooltip;       // 20261015 ZJH 全文（状态、控制方、控制块通道、最近一次出错）
    QString            strButton;        // 20261015 ZJH 启停按钮字样（启动 / 停止 / 复位）
    bool               bButtonEnabled = false;   // 20261015 ZJH 按钮能不能按
    QString            strButtonTip;     // 20261015 ZJH 按钮提示（不能按时写为什么）
    vision::LineCommand eButtonCmd = vision::LineCommand::None;   // 20261015 ZJH 按下去发哪条命令
};

// 20261015 ZJH 产线控制服务此刻的情况（组合根经 RunWindow::setLineControlInfoFn 给；界面层不认识控制服务）
struct LineControlInfo {
    QString strSummary;     // 20261015 ZJH 一句话（通道、地址、基址；没启用 = 空）
    bool    bLinkOk = false;   // 20261015 ZJH 最近一拍读写成没成
    QString strLinkError;   // 20261015 ZJH 最近一次读写失败原文
    QString strProblem;     // 20261015 ZJH 配置坏了 / 起不来的原因（没启用成）
    // 20261018 ZJH Q13e-T1：IO 控制线的同四项（没启用 = 空）
    QString strIoSummary;      // 20261018 ZJH 一句话（设备、线）
    bool    bIoLinkOk = false;  // 20261018 ZJH 最近一拍读写成没成
    QString strIoLinkError;    // 20261018 ZJH 最近一次读写失败原文
    QString strIoProblem;      // 20261018 ZJH 配置坏了 / 起不来的原因（没启用成）
};

// 20261015 ZJH 按事实算显示
LineViewState lineViewOf(const LineViewInput& in);

// ---------------------------------------------------------------------------
// 20261019 ZJH Q14b 产线控制控件（设计 docs/superpowers/specs/2026-10-19-quartz-q14b-line-control-design.md R2–R4 / R8 / R9）：
// 运行画面里的执行控制、执行状态、接管开关此刻怎么显示。同 lineViewOf 一样是纯函数（用例不起窗口直接核）；
// 启停复位那颗直接用 lineViewOf 的按钮规则——与顶栏同一份，现场两处看到的永远一致
// ---------------------------------------------------------------------------

// 20261019 ZJH 执行状态字块用哪一套配色
enum class LineLook {
    Running,   // 20261019 ZJH 运行中 / 单次运行：「运行」那套（字与底色可配）
    Stopped,   // 20261019 ZJH 就绪 / 未装配 / 启动中：「停止」那套（字与底色可配）
    Fault,     // 20261019 ZJH 出错 / 停机：主题 NG 色（不给配）
    Busy,      // 20261019 ZJH 生命周期动作进行中（换型、优雅停止……）：主题警示色（不给配）
};

// 20261019 ZJH 三种系统控件与动态按钮要的状态
struct LineWidgetState {
    bool    bHasLine = false;          // 20261019 ZJH 有没有产线运行时（没有：全灰，悬停说「没有产线运行时」）
    // ---- 执行控制「连续」那颗 = 顶栏启停按钮（启动 / 停止 / 复位）----
    vision::LineCommand eRunCmd = vision::LineCommand::StartContinuous;   // 20261019 ZJH 按下去发哪条
    QString strRunText;                // 20261019 ZJH 字样（启动 / 停止 / 复位）——绑定按钮「启动 / 停止」没填标题时照它换字（R5）
    bool    bRunEnabled = false;       // 20261019 ZJH 能不能按
    QString strRunTip;                 // 20261019 ZJH 悬停（同顶栏按钮的提示）
    // ---- 执行控制「单次」那颗 ----
    bool    bSingleEnabled = false;    // 20261019 ZJH 能不能按（界面能控制、不忙、就绪——同运行态菜单的「运行一次」）
    QString strSingleTip;              // 20261019 ZJH 悬停（不能按时说为什么）
    // ---- 执行状态 ----
    LineLook eLook = LineLook::Stopped;   // 20261019 ZJH 用哪一套配色
    QString strStateText;              // 20261019 ZJH 状态字（运行中 / 就绪 / 出错 / 忙的短说法……，同顶栏运行态）
    QString strStateTip;               // 20261019 ZJH 悬停（同顶栏运行态的全文：控制方、通道通断、出错原因）
    // ---- 接管开关 ----
    bool    bTakeOverOn = false;       // 20261019 ZJH 开 = 已接管
    bool    bTakeOverEnabled = false;  // 20261019 ZJH 能不能拨（受控时才能；忙时只能交还、不能接管）
    QString strTakeOverTip;            // 20261019 ZJH 悬停（谁接管的、受控方是谁；不能拨时说为什么）
    // 20261019 ZJH Q14b 评审 A-M3：逐项比（控件收到一样的就不重画——运行画面每条记录都会刷一遍）
    bool operator==(const LineWidgetState&) const = default;
};

// 20261019 ZJH 按此刻的事实算（输入与顶栏同一份）
LineWidgetState lineWidgetStateOf(const LineViewInput& in);
// 20261019 ZJH 没有产线运行时（无头、测试宿主）：全灰、悬停说清楚
LineWidgetState lineWidgetStateWithoutLine();
// 20261019 ZJH 设计页预览画的示意状态（R9：就绪、能启动、能单次、没接管——不接产线）
LineWidgetState lineWidgetStatePreview();

// 20261019 ZJH 动态按钮（绑定按钮）此刻的样子：可点、字、悬停。字空 = 不换字（R5：用户填了标题时只有可点跟着变）
struct ActionButtonState {
    bool    bEnabled = false;   // 20261019 ZJH 能不能按
    QString strText;            // 20261019 ZJH 字样（空 = 用按钮原来的字）
    QString strTip;             // 20261019 ZJH 悬停
    // 20261019 ZJH 字样压过用户填的标题：点下去做的事变了（巡检中再点 = 中止），还显示用户的「巡检」会让人以为再巡一次
    bool    bOverrideLabel = false;
    // 20261019 ZJH Q14b 评审 A-M3：逐项比（按钮收到一样的就不重设字与悬停）
    bool operator==(const ActionButtonState&) const = default;
};

// 20261019 ZJH 金标巡检按钮（R6，同装配看板那颗）：没接上精度体检 → 灰；巡检中 → 「中止巡检」、可点；体检在跑别的 → 灰；
// 这颗按钮的工位在生产中巡不了（strBlock 非空：带停线提醒的检测工位、找不到、没有对象——评审 A-S1）→ 灰、悬停写原因；
// 线没在跑 → 灰（巡检要拍照）；否则可点。strLast = 上一次巡检的结论（空 = 还没巡过），写进悬停
ActionButtonState patrolButtonOf(bool bHasPrecision, bool bPatrolRunning, bool bPrecisionBusy, const QString& strBlock, bool bLineRunning,
                                 const QString& strLast);   // 20261019 ZJH 续行：上一次的结论

}   // namespace quartz::ui
