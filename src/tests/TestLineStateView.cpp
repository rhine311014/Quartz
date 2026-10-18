// 20261015 ZJH Q13a-T5 顶栏运行态 chip 与启停按钮显示什么（纯函数 lineViewOf；设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §6）。
// 每种状态的圆点 / 色调 / 文字 / 按钮字样与命令；忙；受控没接管（按钮灰、后缀 PLC）；接管（后缀「接管」、按钮可按）；tooltip 写控制方、通道通断、出错原因、配置问题
#include <doctest/doctest.h>
#include "LineStateView.h"   // 被测

using quartz::ui::LineTone;
using quartz::ui::LineViewInput;
using quartz::ui::LineViewState;
using quartz::ui::lineViewOf;
using quartz::vision::LineCommand;
using quartz::vision::LineState;

TEST_CASE("Q13a-T5 line view: each state maps to its dot, tone, text, button label and command") {
    struct Row {
        LineState   eState;   // 20261015 ZJH 状态
        const char* szDot;    // 20261015 ZJH 圆点
        LineTone    eTone;    // 20261015 ZJH 色调
        const char* szText;   // 20261015 ZJH 文字
        const char* szBtn;    // 20261015 ZJH 按钮字样
        LineCommand eCmd;     // 20261015 ZJH 按下去的命令
        bool        bEnabled; // 20261015 ZJH 能不能按
    };
    const Row arr[] = {
        {LineState::Ready, "○", LineTone::Neutral, "就绪", "启动", LineCommand::StartContinuous, true},
        {LineState::Running, "●", LineTone::Good, "运行中", "停止", LineCommand::Stop, true},
        {LineState::Error, "✕", LineTone::Bad, "出错", "复位", LineCommand::Reset, true},
        {LineState::Halted, "○", LineTone::Neutral, "停机", "复位", LineCommand::Reset, true},
        {LineState::Initialized, "○", LineTone::Neutral, "未装配", "复位", LineCommand::Reset, true},
        {LineState::Preoperational, "○", LineTone::Neutral, "启动中", "启动", LineCommand::StartContinuous, false},
    };
    for (const Row& r : arr) {
        INFO("state ", quartz::vision::lineStateName(r.eState).toStdString());
        LineViewInput in;
        in.eState = r.eState;
        const LineViewState v = lineViewOf(in);
        CHECK(v.strDot == QString::fromUtf8(r.szDot));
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
    CHECK(v.strDot == QStringLiteral("●"));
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
