#pragma once
// 20261015 ZJH Q13a-T5 顶栏运行态 chip 与启停按钮显示什么（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §6）。
// 纯函数：输入产线运行时与控制服务此刻的事实，输出 chip 的圆点 / 文字 / 后缀 / 色调 / tooltip、启停按钮的字样 / 可用 / 提示 / 按下去发哪条命令。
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
    QString            strDot;           // 20261015 ZJH 圆点字符（● ○ ✕ …）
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
    bool    bIoLinkOk = false; // 20261018 ZJH 最近一拍读写成没成
    QString strIoLinkError;    // 20261018 ZJH 最近一次读写失败原文
    QString strIoProblem;      // 20261018 ZJH 配置坏了 / 起不来的原因（没启用成）
};

// 20261015 ZJH 按事实算显示
LineViewState lineViewOf(const LineViewInput& in);

}   // namespace quartz::ui
