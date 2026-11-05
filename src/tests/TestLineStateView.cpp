// 20261015 ZJH Q13a-T5 顶栏运行态 chip 与启停按钮显示什么（纯函数 lineViewOf；设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §6）。
// 每种状态的圆点 / 色调 / 文字 / 按钮字样与命令；忙；受控没接管（按钮灰、后缀 PLC）；接管（后缀「接管」、按钮可按）；tooltip 写控制方、通道通断、出错原因、配置问题
#include <doctest/doctest.h>
#include "LineStateView.h"   // 被测

using quartz::ui::ActionButtonState;
using quartz::ui::LineLook;
using quartz::ui::LineTone;
using quartz::ui::LineWidgetState;
using quartz::ui::lineWidgetStateOf;
using quartz::ui::lineWidgetStatePreview;
using quartz::ui::lineWidgetStateWithoutLine;
using quartz::ui::patrolButtonOf;
using quartz::ui::LineViewInput;
using quartz::ui::LineViewState;
using quartz::ui::lineViewOf;
using quartz::vision::LineCommand;
using quartz::vision::LineState;

TEST_CASE("Q13a-T5 line view: each state maps to its dot, tone, text, button label and command") {
    struct Row {
        LineState   eState;   // 20261015 ZJH 状态
        const char* szIcon;   // 20261015 ZJH 圆点（20261028 ZJH P3-z：改成状态图标名，原来是 ● ○ ✕ 字符）
        LineTone    eTone;    // 20261015 ZJH 色调
        const char* szText;   // 20261015 ZJH 文字
        const char* szBtn;    // 20261015 ZJH 按钮字样
        LineCommand eCmd;     // 20261015 ZJH 按下去的命令
        bool        bEnabled;  // 20261015 ZJH 能不能按
    };
    const Row arr[] = {
        {LineState::Ready, "circle", LineTone::Neutral, "就绪", "启动", LineCommand::StartContinuous, true},
        {LineState::Running, "circle-dot", LineTone::Good, "运行中", "停止", LineCommand::Stop, true},
        {LineState::Error, "circle-x", LineTone::Bad, "出错", "复位", LineCommand::Reset, true},
        {LineState::Halted, "circle", LineTone::Neutral, "停机", "复位", LineCommand::Reset, true},
        {LineState::Initialized, "circle", LineTone::Neutral, "未装配", "复位", LineCommand::Reset, true},
        {LineState::Preoperational, "circle", LineTone::Neutral, "启动中", "启动", LineCommand::StartContinuous, false},
    };
    for (const Row& r : arr) {
        INFO("state ", quartz::vision::lineStateName(r.eState).toStdString());
        LineViewInput in;
        in.eState = r.eState;
        const LineViewState v = lineViewOf(in);
        CHECK(v.strIcon == QString::fromLatin1(r.szIcon));   // 20261028 ZJH P3-z：状态图标名
        CHECK(v.eTone == r.eTone);
        CHECK(v.strText == QString::fromUtf8(r.szText));
        CHECK(v.strSuffix.isEmpty());                          // 20261015 ZJH 不受控：没有后缀
        CHECK(v.strButton == QString::fromUtf8(r.szBtn));
        CHECK(v.eButtonCmd == r.eCmd);
        CHECK(v.bButtonEnabled == r.bEnabled);
        CHECK(v.strTooltip.contains(QStringLiteral("本机")));    // 20261015 ZJH 控制方：本机
    }
}

TEST_CASE("Q13a-T5 line view: busy shows the short label in the busy tone and greys the button with the full reason") {
    LineViewInput in;
    in.eState = LineState::Running;
    in.bBusy = true;
    in.strBusyLabel = QStringLiteral("停止中");
    in.strBusyWhat = QStringLiteral("停止中：等动作做完");
    const LineViewState v = lineViewOf(in);
    CHECK(v.eTone == LineTone::Busy);
    CHECK(v.strIcon == QStringLiteral("timer"));   // 20261028 ZJH P3-z：忙的状态图标（原来是「…」字）
    CHECK(v.strText == QStringLiteral("停止中"));
    CHECK_FALSE(v.bButtonEnabled);
    CHECK(v.strButtonTip.contains(QStringLiteral("等动作做完")));
    CHECK(v.strTooltip.contains(QStringLiteral("等动作做完")));
}

TEST_CASE("Q13a-T5 line view: remote control greys the button and adds the PLC suffix; a takeover adds its own suffix and enables the button") {
    LineViewInput in;
    in.eState = LineState::Ready;
    in.bRemote = true;
    in.strCtlSummary = QStringLiteral("PLC 字块：plc · 基址 1000");
    in.bCtlLinkOk = false;
    in.strCtlLinkError = QStringLiteral("connection refused");
    LineViewState v = lineViewOf(in);
    CHECK(v.strSuffix == QStringLiteral("PLC 未连接"));        // 20261015 ZJH Q13a 评审 B-I6：读写断着，顶栏直接看得出
    CHECK_FALSE(v.bButtonEnabled);
    CHECK(v.strTooltip.contains(QStringLiteral("控制：PLC")));   // 20261015 ZJH 评审 B-V25：受控那一行钉住
    CHECK(v.strButtonTip.contains(QStringLiteral("接管")));
    CHECK(v.strTooltip.contains(QStringLiteral("基址 1000")));
    CHECK(v.strTooltip.contains(QStringLiteral("未连接")));
    CHECK(v.strTooltip.contains(QStringLiteral("connection refused")));
    in.bCtlLinkOk = true;
    CHECK(lineViewOf(in).strTooltip.contains(QStringLiteral("已连接")));
    CHECK(lineViewOf(in).strSuffix == QStringLiteral("PLC"));   // 20261015 ZJH 通着：只写控制方
    in.bTakenOver = true;
    in.strTakenBy = QStringLiteral("eng");
    v = lineViewOf(in);
    CHECK(v.strSuffix == QStringLiteral("接管"));
    CHECK(v.bButtonEnabled);
    CHECK(v.strTooltip.contains(QStringLiteral("eng")));
}

TEST_CASE("Q13a-T5 line view: the tooltip carries the error reason in error and the control block problem when it could not start") {
    LineViewInput in;
    in.eState = LineState::Error;
    in.strLastError = QStringLiteral("camera A failed");
    in.strCtlProblem = QStringLiteral("产线控制配置：缺 channel");
    const LineViewState v = lineViewOf(in);
    CHECK(v.strTooltip.contains(QStringLiteral("camera A failed")));
    CHECK(v.strTooltip.contains(QStringLiteral("缺 channel")));
    CHECK(v.strSuffix == QStringLiteral("控制配置有误"));   // 20261015 ZJH Q13a 评审 B-I6：配置坏了没启用成，顶栏写出来
    in.eState = LineState::Ready;   // 20261015 ZJH 不在出错态：不写出错原因（那是历史）
    CHECK_FALSE(lineViewOf(in).strTooltip.contains(QStringLiteral("camera A failed")));
}

TEST_CASE("Q13a review B-V25: a single job counts as running (stop button, good tone)") {
    LineViewInput in;
    in.eState = LineState::SingleExecution;   // 20261015 ZJH 单次执行（Q13c 起会出现）
    const LineViewState v = lineViewOf(in);
    CHECK(v.eTone == LineTone::Good);
    CHECK(v.strIcon == QStringLiteral("circle-dot"));   // 20261028 ZJH P3-z：在跑的状态图标（原来是「●」字）
    CHECK(v.eButtonCmd == LineCommand::Stop);
}

TEST_CASE("Q13b review B-M17: an unprepared Initialized line reads 未装配（已卸载） with the prepare-or-reset hint; a plain Initialized line does not") {
    LineViewInput in;
    in.eState = LineState::Initialized;
    in.bUnprepared = true;                 // 20261015 ZJH PLC 发了 3
    LineViewState v = lineViewOf(in);
    CHECK(v.strText == QStringLiteral("未装配（已卸载）"));
    CHECK(v.strTooltip.contains(QStringLiteral("配方已卸载：准备一份配方或复位")));
    CHECK(v.eButtonCmd == LineCommand::Reset);   // 20261015 ZJH 按钮仍是复位（复位装回来）
    in.bUnprepared = false;                // 20261015 ZJH 普通的未装配（方案里没工位）
    v = lineViewOf(in);
    CHECK(v.strText != QStringLiteral("未装配（已卸载）"));
    CHECK_FALSE(v.strTooltip.contains(QStringLiteral("配方已卸载")));
}

// 20261018 ZJH Q13e-T1：后缀、tooltip、按钮提示写此刻的控制方；IO 控制线断着写「IO 未连接」；IO 配置坏了同控制块
TEST_CASE("Q13e-T1 line view: the remote suffix and tooltip name the controlling sources; an IO line that lost its device says so") {
    LineViewInput in;
    in.eState = LineState::Ready;
    in.bRemote = true;
    in.strRemoteBy = QStringLiteral("IO");
    LineViewState v = lineViewOf(in);
    CHECK(v.strSuffix == QStringLiteral("IO"));
    CHECK(v.strTooltip.contains(QStringLiteral("控制：IO——")));
    CHECK(v.strButtonTip.contains(QStringLiteral("产线由 IO 控制")));
    CHECK_FALSE(v.bButtonEnabled);
    // 20261018 ZJH 两份都在
    in.strRemoteBy = QStringLiteral("PLC + IO");
    CHECK(lineViewOf(in).strSuffix == QStringLiteral("PLC + IO"));
    // 20261018 ZJH IO 控制线读写断着：顶栏直接看得出
    in.strIoSummary = QStringLiteral("IO 控制线：Fake / sim");
    in.bIoLinkOk = false;
    in.strIoLinkError = QStringLiteral("read failed");
    v = lineViewOf(in);
    CHECK(v.strSuffix == QStringLiteral("IO 未连接"));
    CHECK(v.strTooltip.contains(QStringLiteral("IO 控制线：Fake / sim · 未连接（read failed）")));
    // 20261018 ZJH 通着：只写控制方
    in.bIoLinkOk = true;
    v = lineViewOf(in);
    CHECK(v.strSuffix == QStringLiteral("PLC + IO"));
    CHECK(v.strTooltip.contains(QStringLiteral("IO 控制线：Fake / sim · 已连接")));
    // 20261018 ZJH 控制块与 IO 线都断着：先说 PLC（它的命令带错误码，断了影响更大）
    in.strCtlSummary = QStringLiteral("PLC 字块：plc · 基址 1000");
    in.bCtlLinkOk = false;
    in.bIoLinkOk = false;
    CHECK(lineViewOf(in).strSuffix == QStringLiteral("PLC 未连接"));
    // 20261018 ZJH 接管：tooltip 写交还给谁
    in.bTakenOver = true;
    in.strTakenBy = QStringLiteral("eng");
    v = lineViewOf(in);
    CHECK(v.strSuffix == QStringLiteral("接管"));
    CHECK(v.strTooltip.contains(QStringLiteral("「交还 PLC + IO」")));
    // 20261018 ZJH 不受控、IO 配置坏了：后缀「控制配置有误」、tooltip 写原因
    LineViewInput in2;
    in2.eState = LineState::Ready;
    in2.strIoProblem = QStringLiteral("line 9 out of range");
    v = lineViewOf(in2);
    CHECK(v.strSuffix == QStringLiteral("控制配置有误"));
    CHECK(v.strTooltip.contains(QStringLiteral("IO 控制线没启用：line 9 out of range")));
    CHECK(v.strTooltip.contains(QStringLiteral("控制：本机")));
    CHECK(v.bButtonEnabled);   // 20261018 ZJH 没启用成 = 本机直接控制
}

// ============================================================================
// 20261019 ZJH Q14b 产线控制控件的纯判据（设计 docs/superpowers/specs/2026-10-19-quartz-q14b-line-control-design.md R2–R6 / R9）
// ============================================================================

TEST_CASE("Q14b line widgets: the run button is the top bar button in every state (command, label, enabled, tip)") {
    const LineState arr[] = {LineState::Preoperational, LineState::Initialized, LineState::Ready, LineState::SingleExecution,
                             LineState::Running, LineState::Error, LineState::Halted};
    for (LineState eState : arr) {
        for (int nCase = 0; nCase < 3; ++nCase) {   // 20261019 ZJH 0 不受控；1 受控没接管；2 忙
            INFO("state ", quartz::vision::lineStateName(eState).toStdString(), " case ", nCase);
            LineViewInput in;
            in.eState = eState;
            in.bRemote = nCase == 1;
            in.bBusy = nCase == 2;
            in.strBusyWhat = QStringLiteral("换型中：等装配做完");
            const LineWidgetState s = lineWidgetStateOf(in);
            const LineViewState v = lineViewOf(in);
            CHECK(s.bHasLine);
            CHECK(s.eRunCmd == v.eButtonCmd);
            CHECK(s.strRunText == v.strButton);
            CHECK(s.bRunEnabled == v.bButtonEnabled);
            CHECK(s.strRunTip == v.strButtonTip);
        }
    }
    // 20261019 ZJH 钉几个具体值（出错时这一颗是复位：MERLIC 没有出错态，Quartz 的复位放在这里）
    LineViewInput in;
    in.eState = LineState::Error;
    CHECK(lineWidgetStateOf(in).eRunCmd == LineCommand::Reset);
    CHECK(lineWidgetStateOf(in).strRunText == QStringLiteral("复位"));
    in.eState = LineState::Running;
    CHECK(lineWidgetStateOf(in).eRunCmd == LineCommand::Stop);
    in.eState = LineState::Ready;
    CHECK(lineWidgetStateOf(in).eRunCmd == LineCommand::StartContinuous);
    CHECK(lineWidgetStateOf(in).bRunEnabled);
}

TEST_CASE("Q14b line widgets: single run only when ready, controllable and not busy, and the tip says why not") {
    LineViewInput in;
    in.eState = LineState::Ready;
    LineWidgetState s = lineWidgetStateOf(in);
    CHECK(s.bSingleEnabled);                                       // 20261019 ZJH 不受控、就绪
    CHECK(s.strSingleTip.contains(QStringLiteral("运行一次")));
    in.eState = LineState::Running;
    s = lineWidgetStateOf(in);
    CHECK_FALSE(s.bSingleEnabled);                                 // 20261019 ZJH 在跑：不行
    CHECK(s.strSingleTip.contains(QStringLiteral("就绪时才能运行一次")));
    CHECK(s.strSingleTip.contains(QStringLiteral("运行中")));      // 20261019 ZJH 说此刻的状态
    for (LineState eState : {LineState::Initialized, LineState::Error, LineState::Halted, LineState::Preoperational, LineState::SingleExecution}) {
        INFO("state ", quartz::vision::lineStateName(eState).toStdString());
        in.eState = eState;
        CHECK_FALSE(lineWidgetStateOf(in).bSingleEnabled);         // 20261019 ZJH 只有就绪能单次
    }
    in.eState = LineState::Ready;
    in.bBusy = true;
    in.strBusyWhat = QStringLiteral("换型中：等装配做完");
    s = lineWidgetStateOf(in);
    CHECK_FALSE(s.bSingleEnabled);                                 // 20261019 ZJH 忙：不行
    CHECK(s.strSingleTip.contains(QStringLiteral("等装配做完")));
    in.bBusy = false;
    in.bRemote = true;
    in.strRemoteBy = QStringLiteral("IO");
    s = lineWidgetStateOf(in);
    CHECK_FALSE(s.bSingleEnabled);                                 // 20261019 ZJH 受控没接管：不行
    CHECK(s.strSingleTip.contains(QStringLiteral("IO")));
    CHECK(s.strSingleTip.contains(QStringLiteral("接管后")));
    in.bTakenOver = true;
    CHECK(lineWidgetStateOf(in).bSingleEnabled);                   // 20261019 ZJH 接管了：可以
}

TEST_CASE("Q14b line widgets: the state block picks busy over running, running, fault for error and halt, stopped otherwise") {
    struct Row {
        LineState eState;   // 20261019 ZJH 状态
        bool      bBusy;    // 20261019 ZJH 忙
        LineLook  eLook;    // 20261019 ZJH 期望的配色
    };
    const Row arr[] = {
        {LineState::Running, false, LineLook::Running},
        {LineState::SingleExecution, false, LineLook::Running},
        {LineState::Ready, false, LineLook::Stopped},
        {LineState::Initialized, false, LineLook::Stopped},
        {LineState::Preoperational, false, LineLook::Stopped},
        {LineState::Error, false, LineLook::Fault},
        {LineState::Halted, false, LineLook::Fault},
        {LineState::Running, true, LineLook::Busy},
        {LineState::Ready, true, LineLook::Busy},
        {LineState::Error, true, LineLook::Busy},
    };
    for (const Row& r : arr) {
        INFO("state ", quartz::vision::lineStateName(r.eState).toStdString(), " busy ", r.bBusy);
        LineViewInput in;
        in.eState = r.eState;
        in.bBusy = r.bBusy;
        in.strBusyLabel = QStringLiteral("停止中");
        in.strLastError = QStringLiteral("camera A failed");
        const LineWidgetState s = lineWidgetStateOf(in);
        const LineViewState v = lineViewOf(in);
        CHECK(s.eLook == r.eLook);
        CHECK(s.strStateText == v.strText);     // 20261019 ZJH 状态字同顶栏（忙时是「停止中」）
        CHECK(s.strStateTip == v.strTooltip);   // 20261019 ZJH 悬停同顶栏全文
        if (r.bBusy) CHECK(s.strStateText == QStringLiteral("停止中"));
    }
    LineViewInput in;
    in.eState = LineState::Error;
    in.strLastError = QStringLiteral("camera A failed");
    CHECK(lineWidgetStateOf(in).strStateTip.contains(QStringLiteral("camera A failed")));   // 20261019 ZJH 出错原因进悬停
    in.eState = LineState::Ready;
    in.bRemote = true;
    CHECK(lineWidgetStateOf(in).strStateText == QStringLiteral("就绪"));   // 20261019 ZJH 控制方后缀不挤进字块（R3）
}

TEST_CASE("Q14b line widgets: the take-over switch is on when taken over, can be flipped only under remote control, and not taken while busy") {
    LineViewInput in;
    in.eState = LineState::Ready;
    LineWidgetState s = lineWidgetStateOf(in);
    CHECK_FALSE(s.bTakeOverOn);                                    // 20261019 ZJH 不受控：关、灰
    CHECK_FALSE(s.bTakeOverEnabled);
    CHECK(s.strTakeOverTip.contains(QStringLiteral("不用接管")));
    in.bRemote = true;
    in.strRemoteBy = QStringLiteral("PLC + IO");
    s = lineWidgetStateOf(in);
    CHECK_FALSE(s.bTakeOverOn);                                    // 20261019 ZJH 受控没接管：关、可拨
    CHECK(s.bTakeOverEnabled);
    CHECK(s.strTakeOverTip.contains(QStringLiteral("PLC + IO")));
    CHECK(s.strTakeOverTip.contains(QStringLiteral("工程师")));
    in.bBusy = true;
    in.strBusyWhat = QStringLiteral("停止中：等动作做完");
    s = lineWidgetStateOf(in);
    CHECK_FALSE(s.bTakeOverEnabled);                               // 20261019 ZJH 忙：不接管（运行时也会拒）
    CHECK(s.strTakeOverTip.contains(QStringLiteral("等动作做完")));
    in.bTakenOver = true;
    in.strTakenBy = QStringLiteral("eng");
    s = lineWidgetStateOf(in);
    CHECK(s.bTakeOverOn);                                          // 20261019 ZJH 已接管：开
    CHECK(s.bTakeOverEnabled);                                     // 20261019 ZJH 忙时也能交还（同运行态菜单）
    CHECK(s.strTakeOverTip.contains(QStringLiteral("eng")));
    CHECK(s.strTakeOverTip.contains(QStringLiteral("交还 PLC + IO")));
    in.bRemote = false;                                            // 20261019 ZJH 没人控制了（接管随之结束的那一拍）
    CHECK_FALSE(lineWidgetStateOf(in).bTakeOverOn);
}

TEST_CASE("Q14b line widgets: without a runtime everything is grey and says why; the preview is a ready line") {
    const LineWidgetState s = lineWidgetStateWithoutLine();
    CHECK_FALSE(s.bHasLine);
    CHECK_FALSE(s.bRunEnabled);
    CHECK_FALSE(s.bSingleEnabled);
    CHECK_FALSE(s.bTakeOverEnabled);
    CHECK_FALSE(s.bTakeOverOn);
    CHECK(s.strStateText == QStringLiteral("—"));
    for (const QString& strTip : {s.strRunTip, s.strSingleTip, s.strStateTip, s.strTakeOverTip}) CHECK(strTip == QStringLiteral("没有产线运行时"));
    const LineWidgetState p = lineWidgetStatePreview();
    CHECK(p.bHasLine);
    CHECK(p.eRunCmd == LineCommand::StartContinuous);
    CHECK(p.strRunText == QStringLiteral("启动"));
    CHECK(p.bRunEnabled);
    CHECK(p.bSingleEnabled);
    CHECK(p.eLook == LineLook::Stopped);
    CHECK(p.strStateText == QStringLiteral("就绪"));
    CHECK_FALSE(p.bTakeOverOn);
    CHECK(p.bTakeOverEnabled);   // 20261019 ZJH 预览画成可拨的关
}

TEST_CASE("Q14b patrol button: grey without precision, abort while patrolling, grey when precision is busy or the line stopped, last result in the tip") {
    ActionButtonState b = patrolButtonOf(false, false, false, QString(), true, QString());
    CHECK_FALSE(b.bEnabled);                                       // 20261019 ZJH 没接上精度体检
    CHECK(b.strTip.contains(QStringLiteral("没接上精度体检")));
    CHECK(b.strText.isEmpty());                                    // 20261019 ZJH 不换字
    b = patrolButtonOf(true, true, true, QString(), false, QString());
    CHECK(b.bEnabled);                                             // 20261019 ZJH 巡检中：可点（中止），哪怕线停了、体检忙
    CHECK(b.strText == QStringLiteral("中止巡检"));
    b = patrolButtonOf(true, false, true, QString(), true, QString());
    CHECK_FALSE(b.bEnabled);                                       // 20261019 ZJH 体检在跑别的
    CHECK(b.strTip.contains(QStringLiteral("跑别的")));
    b = patrolButtonOf(true, false, false, QString(), false, QString());
    CHECK_FALSE(b.bEnabled);                                       // 20261019 ZJH 线没在跑
    CHECK(b.strTip.contains(QStringLiteral("产线在跑时")));
    b = patrolButtonOf(true, false, false, QString(), true, QStringLiteral("工位1：2 / 2 通过"));
    CHECK(b.bEnabled);                                             // 20261019 ZJH 可以巡
    CHECK(b.strText.isEmpty());
    CHECK(b.strTip.contains(QStringLiteral("上一次：工位1：2 / 2 通过")));   // 20261019 ZJH 上一次的结论进悬停
}

TEST_CASE("Q14b review: exact tips, fallbacks and branch order of the line widget state") {
    LineViewInput in;
    in.eState = LineState::Ready;
    LineWidgetState s = lineWidgetStateOf(in);
    // 20261019 ZJH 评审 B-T9 / M24：就绪时单次那颗的悬停全等（三条不能按的分支也都带「运行一次」几个字）
    CHECK(s.strSingleTip == QStringLiteral("运行一次：参与工位各出一条结果，做完回到就绪"));
    // 20261019 ZJH M21：受控但没说受谁控制 → 按 PLC 说（老口径）
    in.bRemote = true;
    s = lineWidgetStateOf(in);
    CHECK(s.strSingleTip == QStringLiteral("产线由 PLC 控制：接管后才能在本机运行一次"));
    CHECK(s.strTakeOverTip.contains(QStringLiteral("产线由 PLC 控制")));
    // 20261019 ZJH M23：忙且受控没接管 → 先说忙（忙的分支排在受控前面）
    in.bBusy = true;
    in.strBusyLabel = QStringLiteral("换型中");
    s = lineWidgetStateOf(in);
    // 20261019 ZJH M22：忙但没有全文 → 用忙的短说法（字块上那几个字）
    CHECK(s.strSingleTip == QStringLiteral("忙：换型中"));
    CHECK(s.strTakeOverTip == QStringLiteral("忙：换型中"));
    in.strBusyWhat = QStringLiteral("换型中：装配完新方案");
    s = lineWidgetStateOf(in);
    CHECK(s.strSingleTip == QStringLiteral("忙：换型中：装配完新方案"));   // 20261019 ZJH 有全文用全文
    // 20261019 ZJH M18：没有运行时，连续那颗照常写「启动」（灰着）
    CHECK(lineWidgetStateWithoutLine().strRunText == QStringLiteral("启动"));
    // 20261019 ZJH 评审 A-M3：状态逐项比（控件收到一样的就不重画）
    LineViewInput in2;
    in2.eState = LineState::Ready;
    CHECK(lineWidgetStateOf(in2) == lineWidgetStateOf(in2));
    LineViewInput in3 = in2;
    in3.eState = LineState::Running;
    CHECK_FALSE(lineWidgetStateOf(in2) == lineWidgetStateOf(in3));
}

TEST_CASE("Q14b review: the patrol button overrides the label only while patrolling, names the blocking reason, and appends the last result only when there is one") {
    // 20261019 ZJH M14 / M19：只有巡检中压过用户标题
    CHECK(patrolButtonOf(true, true, false, QString(), true, QString()).bOverrideLabel);
    CHECK_FALSE(patrolButtonOf(true, false, false, QString(), true, QString()).bOverrideLabel);
    CHECK_FALSE(patrolButtonOf(false, false, false, QString(), true, QString()).bOverrideLabel);
    // 20261019 ZJH 评审 A-S1：这颗按钮的工位在生产中巡不了 → 灰、悬停就是那句原因
    const QString strBlock = QStringLiteral("「检测1」不能在生产中巡检：IO 触发的工位：先停线再测");
    ActionButtonState st = patrolButtonOf(true, false, false, strBlock, true, QString());
    CHECK_FALSE(st.bEnabled);
    CHECK(st.strTip == strBlock);
    CHECK(st.strText.isEmpty());
    // 20261019 ZJH 先后：巡检中（中止）压过「巡不了」——中止哪一颗都行；体检在跑别的排在「巡不了」前；「巡不了」排在「线没在跑」前
    CHECK(patrolButtonOf(true, true, false, strBlock, true, QString()).bEnabled);
    CHECK(patrolButtonOf(true, false, true, strBlock, true, QString()).strTip.contains(QStringLiteral("跑别的")));
    CHECK(patrolButtonOf(true, false, false, strBlock, false, QString()).strTip == strBlock);
    // 20261019 ZJH M20：没有上一次的结论就不接「上一次」
    CHECK_FALSE(patrolButtonOf(true, false, false, QString(), true, QString()).strTip.contains(QStringLiteral("上一次")));
    CHECK(patrolButtonOf(true, false, false, QString(), true, QStringLiteral("结论")).strTip.endsWith(QStringLiteral("上一次：结论")));
    // 20261019 ZJH 评审 A-M3：逐项比
    CHECK(patrolButtonOf(true, false, false, QString(), true, QString()) == patrolButtonOf(true, false, false, QString(), true, QString()));
    CHECK_FALSE(patrolButtonOf(true, false, false, QString(), true, QString()) == patrolButtonOf(true, false, false, QString(), false, QString()));
}
