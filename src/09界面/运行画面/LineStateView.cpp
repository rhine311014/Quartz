// 20261015 ZJH Q13a-T5 顶栏运行态 chip 与启停按钮显示什么（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §6）
#include "LineStateView.h"
#include "IconNames.h"   // 20261028 ZJH P3-z：状态图标名（原来是 ● ○ ✕ 字符）

#include <QCoreApplication>
#include <QStringList>

namespace quartz::ui {

// 20261015 ZJH 界面文字一律直接写 QCoreApplication::translate（翻译抽取只认直接写在里面的字面量）

// 20261031 ZJH 由产线状态算顶栏运行态：chip 的图标、色调、文字、后缀、悬停全文，以及启停按钮
LineViewState lineViewOf(const LineViewInput& in) {
    LineViewState v;   // 20261015 ZJH 输出
    // 20261031 ZJH 在跑：连续运行或单次运行
    const bool bRunning = in.eState == vision::LineState::Running || in.eState == vision::LineState::SingleExecution;
    // ---- chip：圆点、色调、文字 ----
    // 20261028 ZJH P3-z（设计 §2）：四种圆点字符（… ● ✕ ○）换成图标名，顶栏挂在 chip 左边的图标位
    if (in.bBusy) {
        v.strIcon = QString::fromLatin1(icons::kTimer);                           // 20261015 ZJH 在做事（20261028 ZJH 原「…」，改计时图标）
        v.eTone = LineTone::Busy;  // 20261031 ZJH 忙色
        v.strText = in.strBusyLabel.isEmpty() ? QCoreApplication::translate("quartz::ui::LineStateView", "忙") : in.strBusyLabel;     // 20261015 ZJH 启动中 / 停止中 / 换型中…
    } else if (bRunning) {         // 20261031 ZJH 在跑
        v.strIcon = QString::fromLatin1(icons::kCircleDot);                       // 20261015 ZJH 实心：在跑（20261028 ZJH 原「●」，改圆环带中心点）
        v.eTone = LineTone::Good;  // 20261031 ZJH 好色
        v.strText = vision::lineStateText(in.eState);  // 20261031 ZJH 状态字
    } else if (in.eState == vision::LineState::Error) {  // 20261031 ZJH 出错
        v.strIcon = QString::fromLatin1(icons::kError);                           // 20261015 ZJH 出错（20261028 ZJH 原「✕」，改 circle-x）
        v.eTone = LineTone::Bad;                       // 20261031 ZJH 坏色
        v.strText = vision::lineStateText(in.eState);  // 20261031 ZJH 状态字
    } else {  // 20261031 ZJH 其余：就绪、未装配、停机、启动中
        v.strIcon = QString::fromLatin1(icons::kCircle);                          // 20261015 ZJH 空心：停着（就绪 / 未装配 / 停机 / 启动中）（20261028 ZJH 原「○」）
        v.eTone = LineTone::Neutral;                   // 20261031 ZJH 中性色
        v.strText = vision::lineStateText(in.eState);  // 20261031 ZJH 状态字
        // 20261015 ZJH Q13b：卸载了的未装配说清楚（不是方案里没工位）
        if (in.eState == vision::LineState::Initialized && in.bUnprepared) v.strText = QCoreApplication::translate("quartz::ui::LineStateView", "未装配（已卸载）");
    }
    // 20261015 ZJH 控制方后缀：只在受控（或控制块配置有误）时出现（不受控的现场顶栏宽度一点不变）。
    // Q13a 评审 B-I6（设计 §4.1 / §4.3）：PLC 读写断着写「PLC 未连接」、配置坏了没启用成写「控制配置有误」——原来只在 tooltip 里，顶栏看不出
    // Q13e-T1：受谁控制按来源写（老口径只给 bRemote 时按 PLC）；IO 控制线读写断着同样写「IO 未连接」
    const QString strBy = in.strRemoteBy.isEmpty() ? QStringLiteral("PLC") : in.strRemoteBy;   // 20261018 ZJH 控制方（信号源名，不翻译；i18n: skip）
    if (in.bRemote) {  // 20261031 ZJH 受外部控制
        if (in.bTakenOver) v.strSuffix = QCoreApplication::translate("quartz::ui::LineStateView", "接管");  // 20261031 ZJH 界面已接管：后缀写「接管」
        // 20261031 ZJH 控制块启用了但读写断着：后缀写「PLC 未连接」
        else if (!in.strCtlSummary.isEmpty() && !in.bCtlLinkOk) v.strSuffix = QCoreApplication::translate("quartz::ui::LineStateView", "PLC 未连接");
        // 20261018 ZJH IO 控制线启用了但读写断着：后缀写「IO 未连接」（两边都断时先报 PLC 的）
        else if (!in.strIoSummary.isEmpty() && !in.bIoLinkOk) v.strSuffix = QCoreApplication::translate("quartz::ui::LineStateView", "IO 未连接");   // 20261018 ZJH Q13e-T1
        else v.strSuffix = strBy;   // 20261018 ZJH 通着：只写控制方
    } else if (!in.strCtlProblem.isEmpty() || !in.strIoProblem.isEmpty()) {   // 20261018 ZJH Q13e-T1：两种配置坏了都算
        v.strSuffix = QCoreApplication::translate("quartz::ui::LineStateView", "控制配置有误");  // 20261031 ZJH 后缀写「控制配置有误」
    }
    // ---- tooltip：全文 ----
    QStringList lst;   // 20261015 ZJH 一行一项
    // 20261031 ZJH 第一行：忙时写忙的全文，否则写状态字
    lst << QCoreApplication::translate("quartz::ui::LineStateView", "产线：%1").arg(in.bBusy ? (in.strBusyWhat.isEmpty() ? v.strText : in.strBusyWhat) : vision::lineStateText(in.eState));
    if (!in.bRemote) {  // 20261031 ZJH 不受控
        lst << QCoreApplication::translate("quartz::ui::LineStateView", "控制：本机（没有启用产线控制块与 IO 控制线）");   // 20261018 ZJH Q13e-T1：两种控制方都没有
    } else if (in.bTakenOver) {  // 20261031 ZJH 受控且已接管
        lst << QCoreApplication::translate("quartz::ui::LineStateView", "控制：界面接管（%1）——%2 的启停、复位命令不执行；用完在这里「交还 %2」").arg(in.strTakenBy, strBy);   // 20261018 ZJH Q13e-T1：控制方按来源
    } else {  // 20261031 ZJH 受控、没接管
        lst << QCoreApplication::translate("quartz::ui::LineStateView", "控制：%1——本机启停、换型、进调机要先「接管产线」（点这里）").arg(strBy);   // 20261018 ZJH Q13e-T1：控制方按来源
    }
    if (!in.strCtlSummary.isEmpty()) {  // 20261031 ZJH 启用了产线控制块：写设备与通断
        // 20261031 ZJH 一行：已连接，或未连接并在括号里带原因
        lst << (in.bCtlLinkOk ? QCoreApplication::translate("quartz::ui::LineStateView", "%1 · 已连接").arg(in.strCtlSummary)
                              : QCoreApplication::translate("quartz::ui::LineStateView", "%1 · 未连接%2").arg(in.strCtlSummary, in.strCtlLinkError.isEmpty() ? QString() : QCoreApplication::translate("quartz::ui::LineStateView", "（%1）").arg(in.strCtlLinkError)));
    }
    if (!in.strCtlProblem.isEmpty()) lst << QCoreApplication::translate("quartz::ui::LineStateView", "产线控制块没启用：%1").arg(in.strCtlProblem);  // 20261031 ZJH 控制块配置坏了没启用：写原因
    // 20261018 ZJH Q13e-T1：IO 控制线的设备与通断、配置问题（同控制块那两行）
    if (!in.strIoSummary.isEmpty()) {
        // 20261018 ZJH 一行：设备一句话 + 已连接 / 未连接（断着时括号里带读写失败的原文）
        lst << (in.bIoLinkOk ? QCoreApplication::translate("quartz::ui::LineStateView", "%1 · 已连接").arg(in.strIoSummary)
                             : QCoreApplication::translate("quartz::ui::LineStateView", "%1 · 未连接%2").arg(in.strIoSummary, in.strIoLinkError.isEmpty() ? QString() : QCoreApplication::translate("quartz::ui::LineStateView", "（%1）").arg(in.strIoLinkError)));
    }
    // 20261018 ZJH 配置坏了 / 设备打不开没启用成：写明原因
    if (!in.strIoProblem.isEmpty()) lst << QCoreApplication::translate("quartz::ui::LineStateView", "IO 控制线没启用：%1").arg(in.strIoProblem);
    if (in.eState == vision::LineState::Error && !in.strLastError.isEmpty()) lst << QCoreApplication::translate("quartz::ui::LineStateView", "出错原因：%1").arg(in.strLastError);  // 20261031 ZJH 出错且有原因：写出错原因
    if (in.eState == vision::LineState::Initialized && in.bUnprepared) lst << QCoreApplication::translate("quartz::ui::LineStateView", "配方已卸载：准备一份配方或复位");   // 20261015 ZJH 卸载态：说怎么回来
    v.strTooltip = lst.join(QLatin1Char('\n'));  // 20261031 ZJH 悬停全文一项一行
    // ---- 启停按钮：字样 = 按下去会发生什么 ----
    if (bRunning) {
        v.strButton = QCoreApplication::translate("quartz::ui::LineStateView", "停止");  // 20261031 ZJH 在跑：按钮是「停止」
        v.eButtonCmd = vision::LineCommand::Stop;  // 20261031 ZJH 按下去发停止
    } else if (in.eState == vision::LineState::Ready || in.eState == vision::LineState::Preoperational) {  // 20261031 ZJH 就绪或启动中：按钮是「启动」
        v.strButton = QCoreApplication::translate("quartz::ui::LineStateView", "启动");   // 20261031 ZJH 按钮字「启动」
        v.eButtonCmd = vision::LineCommand::StartContinuous;  // 20261031 ZJH 按下去发连续运行
    } else {  // 20261031 ZJH 其余：先复位
        v.strButton = QCoreApplication::translate("quartz::ui::LineStateView", "复位");   // 20261015 ZJH 出错 / 停机 / 未装配：先复位（照 MERLIC）
        v.eButtonCmd = vision::LineCommand::Reset;            // 20261031 ZJH 按下去发复位
    }
    // 20261015 ZJH 能不能按：忙、受 PLC 控制没接管、还在启动，都不能
    if (in.bBusy) {
        v.bButtonEnabled = false;  // 20261031 ZJH 忙：不可按
        v.strButtonTip = QCoreApplication::translate("quartz::ui::LineStateView", "忙：%1").arg(in.strBusyWhat.isEmpty() ? v.strText : in.strBusyWhat);  // 20261031 ZJH 悬停写忙的全文
    } else if (in.bRemote && !in.bTakenOver) {  // 20261031 ZJH 受控且没接管：不可按
        v.bButtonEnabled = false;  // 20261031 ZJH 不可按
        v.strButtonTip = QCoreApplication::translate("quartz::ui::LineStateView", "产线由 %1 控制：接管后才能在本机启停（点左边的运行态打开菜单）").arg(strBy);   // 20261018 ZJH Q13e-T1：控制方按来源
    } else if (in.eState == vision::LineState::Preoperational) {  // 20261031 ZJH 还在启动：不可按
        v.bButtonEnabled = false;  // 20261031 ZJH 不可按
        v.strButtonTip = QCoreApplication::translate("quartz::ui::LineStateView", "产线还在启动");  // 20261031 ZJH 悬停说还在启动
    } else {                       // 20261031 ZJH 其余都可按
        v.bButtonEnabled = true;   // 20261031 ZJH 可按
        if (v.eButtonCmd == vision::LineCommand::Stop) v.strButtonTip = QCoreApplication::translate("quartz::ui::LineStateView", "停止产线：在跑的装配动作做完再停");  // 20261031 ZJH 停止的悬停说明
        else if (v.eButtonCmd == vision::LineCommand::StartContinuous) v.strButtonTip = QCoreApplication::translate("quartz::ui::LineStateView", "启动产线");  // 20261031 ZJH 启动的悬停说明
        else v.strButtonTip = QCoreApplication::translate("quartz::ui::LineStateView", "复位：按当前方案重新装配，回到就绪（不启动）");  // 20261031 ZJH 复位的悬停说明
    }
    return v;   // 20261015 ZJH 交回
}

// 20261019 ZJH Q14b：系统控件的状态（见头文件）
LineWidgetState lineWidgetStateOf(const LineViewInput& in) {
    LineWidgetState s;   // 20261019 ZJH 输出
    s.bHasLine = true;   // 20261019 ZJH 有运行时
    const LineViewState v = lineViewOf(in);   // 20261019 ZJH 顶栏那一份：状态字、全文、按钮规则都从它来
    const bool bRunning = in.eState == vision::LineState::Running || in.eState == vision::LineState::SingleExecution;   // 20261019 ZJH 在跑（含单次运行）
    const QString strBy = in.strRemoteBy.isEmpty() ? QStringLiteral("PLC") : in.strRemoteBy;   // 20261019 ZJH 控制方（信号源名，不翻译；i18n: skip）
    // ---- 「连续」那颗：照搬顶栏按钮 ----
    s.eRunCmd = v.eButtonCmd;          // 20261019 ZJH 在跑 → 停止；就绪 / 启动中 → 启动；其余 → 复位
    s.strRunText = v.strButton;        // 20261019 ZJH 启动 / 停止 / 复位
    s.bRunEnabled = v.bButtonEnabled;  // 20261019 ZJH 忙、受控没接管、启动中 → 灰
    s.strRunTip = v.strButtonTip;      // 20261019 ZJH 悬停同顶栏
    // ---- 「单次」那颗：同运行态菜单「运行一次」（界面能控制、不忙、就绪）----
    const bool bMay = !in.bRemote || in.bTakenOver;   // 20261019 ZJH 界面能不能控制（不受控，或受控且接管了）
    if (in.bBusy) {   // 20261019 ZJH 忙：先等
        // 20261019 ZJH 悬停写忙的全文（没有全文用短说法）
        s.strSingleTip = QCoreApplication::translate("quartz::ui::LineStateView", "忙：%1").arg(in.strBusyWhat.isEmpty() ? v.strText : in.strBusyWhat);
    } else if (!bMay) {   // 20261019 ZJH 受控没接管：先接管
        // 20261019 ZJH 悬停写受谁控制、怎么办
        s.strSingleTip = QCoreApplication::translate("quartz::ui::LineStateView", "产线由 %1 控制：接管后才能在本机运行一次").arg(strBy);
    } else if (in.eState != vision::LineState::Ready) {   // 20261019 ZJH 不在就绪：说此刻是什么状态
        // 20261019 ZJH 悬停写此刻的状态字
        s.strSingleTip = QCoreApplication::translate("quartz::ui::LineStateView", "就绪时才能运行一次（此刻：%1）").arg(v.strText);
    } else {   // 20261019 ZJH 可以
        s.bSingleEnabled = true;   // 20261019 ZJH 可按
        // 20261019 ZJH 悬停说按下去会怎样
        s.strSingleTip = QCoreApplication::translate("quartz::ui::LineStateView", "运行一次：参与工位各出一条结果，做完回到就绪");
    }
    // ---- 执行状态：忙压过一切（同顶栏 chip），再看在跑、出错 / 停机 ----
    if (in.bBusy) s.eLook = LineLook::Busy;                    // 20261019 ZJH 忙（停止中、换型中……）
    else if (bRunning) s.eLook = LineLook::Running;            // 20261019 ZJH 运行中 / 单次运行
    else if (in.eState == vision::LineState::Error || in.eState == vision::LineState::Halted) s.eLook = LineLook::Fault;   // 20261019 ZJH 出错 / 停机
    else s.eLook = LineLook::Stopped;                          // 20261019 ZJH 就绪 / 未装配 / 启动中
    s.strStateText = v.strText;      // 20261019 ZJH 状态字（忙时是忙的短说法；卸载了的未装配写明「已卸载」）
    s.strStateTip = v.strTooltip;    // 20261019 ZJH 悬停：顶栏运行态的全文（后缀不挤进字块，R3）
    // ---- 接管开关 ----
    s.bTakeOverOn = in.bRemote && in.bTakenOver;   // 20261019 ZJH 开 = 已接管
    if (!in.bRemote) {   // 20261019 ZJH 没人控制：不用接管
        // 20261019 ZJH 悬停说为什么灰
        s.strTakeOverTip = QCoreApplication::translate("quartz::ui::LineStateView", "产线没有被 PLC / IO / 主机控制，不用接管");
    } else if (in.bTakenOver) {   // 20261019 ZJH 已接管：能交还（忙时也能，同运行态菜单）
        s.bTakeOverEnabled = true;   // 20261019 ZJH 可拨（拨回去 = 交还）
        // 20261019 ZJH 悬停写谁接管的、暂停的是哪一方、拨回去交还给谁
        s.strTakeOverTip = QCoreApplication::translate("quartz::ui::LineStateView", "已接管（%1）：期间 %2 的启停、复位命令不执行；拨回去交还 %2").arg(in.strTakenBy, strBy);
    } else if (in.bBusy) {   // 20261019 ZJH 受控、忙：不换控制方（运行时也会拒）
        // 20261019 ZJH 悬停写忙的全文
        s.strTakeOverTip = QCoreApplication::translate("quartz::ui::LineStateView", "忙：%1").arg(in.strBusyWhat.isEmpty() ? v.strText : in.strBusyWhat);
    } else {   // 20261019 ZJH 受控、没接管：能接管
        s.bTakeOverEnabled = true;   // 20261019 ZJH 可拨（拨开 = 接管）
        // 20261019 ZJH 悬停写受谁控制、要什么人
        s.strTakeOverTip = QCoreApplication::translate("quartz::ui::LineStateView", "产线由 %1 控制：拨开接管（要工程师或管理员登录）").arg(strBy);
    }
    return s;   // 20261019 ZJH 交回
}

// 20261019 ZJH Q14b：没有产线运行时（见头文件）
LineWidgetState lineWidgetStateWithoutLine() {
    LineWidgetState s;   // 20261019 ZJH 全灰（缺省值都是不可按）
    const QString strWhy = QCoreApplication::translate("quartz::ui::LineStateView", "没有产线运行时");   // 20261019 ZJH 统一一句
    s.strRunText = QCoreApplication::translate("quartz::ui::LineStateView", "启动");   // 20261019 ZJH 按钮字照常写「启动」（灰着）
    s.strRunTip = strWhy;        // 20261019 ZJH 「连续」那颗
    s.strSingleTip = strWhy;     // 20261019 ZJH 「单次」那颗
    s.strStateText = QStringLiteral("—");   // 20261019 ZJH 字块：破折号（不冒充任何一种状态）
    s.strStateTip = strWhy;      // 20261019 ZJH 字块悬停
    s.strTakeOverTip = strWhy;   // 20261019 ZJH 开关悬停
    return s;   // 20261019 ZJH 交回
}

// 20261019 ZJH Q14b：设计页预览的示意状态（见头文件）
LineWidgetState lineWidgetStatePreview() {
    LineViewInput in;                          // 20261019 ZJH 不受控、就绪
    in.eState = vision::LineState::Ready;      // 20261019 ZJH 就绪：「连续」那颗是启动、单次可按、字块是停止那套
    LineWidgetState s = lineWidgetStateOf(in);  // 20261019 ZJH 与真产线同一份规则算
    s.bTakeOverEnabled = true;                 // 20261019 ZJH 开关画成可拨的关（不受控时本来是灰的，预览要看得出它的样子）
    return s;   // 20261019 ZJH 交回
}

// 20261019 ZJH Q14b：金标巡检按钮（见头文件）
ActionButtonState patrolButtonOf(bool bHasPrecision, bool bPatrolRunning, bool bPrecisionBusy, const QString& strBlock, bool bLineRunning,
                                 const QString& strLast) {   // 20261019 ZJH 续行：上一次的结论
    ActionButtonState st;   // 20261019 ZJH 输出（缺省灰、不换字）
    if (!bHasPrecision) {   // 20261019 ZJH 没接上精度体检（无头、测试宿主）
        st.strTip = QCoreApplication::translate("quartz::ui::LineStateView", "没接上精度体检");   // 20261019 ZJH 悬停说为什么灰
    } else if (bPatrolRunning) {   // 20261019 ZJH 巡检中：变「中止巡检」、可点
        st.bEnabled = true;   // 20261019 ZJH 可点（点了中止）
        st.strText = QCoreApplication::translate("quartz::ui::LineStateView", "中止巡检");   // 20261019 ZJH 换字
        st.bOverrideLabel = true;   // 20261019 ZJH 点下去变成中止：用户填了标题也换成「中止巡检」
        st.strTip = QCoreApplication::translate("quartz::ui::LineStateView", "金标巡检进行中：点了中止");   // 20261019 ZJH 悬停说点了会怎样
    } else if (bPrecisionBusy) {   // 20261019 ZJH 精度体检在跑别的（页面上的单步、设金样）
        st.strTip = QCoreApplication::translate("quartz::ui::LineStateView", "精度体检在跑别的：等它做完再巡检");   // 20261019 ZJH 悬停说为什么灰
    } else if (!strBlock.isEmpty()) {   // 20261019 ZJH 评审 A-S1：这颗按钮的工位在生产中巡不了（带停线提醒的检测工位等）
        st.strTip = strBlock;   // 20261019 ZJH 悬停写原因（体检控制器给的原文：哪一个工位、为什么要停线再测）
    } else if (!bLineRunning) {   // 20261019 ZJH 线没在跑：巡检要拍照（同装配看板）
        st.strTip = QCoreApplication::translate("quartz::ui::LineStateView", "产线在跑时才能金标巡检（巡检要拍照）");   // 20261019 ZJH 悬停说为什么灰
    } else {   // 20261019 ZJH 可以巡
        st.bEnabled = true;   // 20261019 ZJH 可点
        st.strTip = QCoreApplication::translate("quartz::ui::LineStateView", "金标巡检：拍金样、与设金样时的指标比对（不改任何东西）");   // 20261019 ZJH 悬停说按下去做什么
    }
    // 20261019 ZJH 上一次巡检的结论接在悬停后面（R6：结果进底栏 6 s 与按钮的悬停说明）
    if (!strLast.isEmpty()) st.strTip += QLatin1Char('\n') + QCoreApplication::translate("quartz::ui::LineStateView", "上一次：%1").arg(strLast);
    return st;   // 20261019 ZJH 交回
}

}   // namespace quartz::ui
