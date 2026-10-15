// 20261015 ZJH Q13a-T5 顶栏运行态 chip 与启停按钮显示什么（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §6）
#include "LineStateView.h"

#include <QCoreApplication>
#include <QStringList>

namespace quartz::ui {

// 20261015 ZJH 界面文字一律直接写 QCoreApplication::translate（翻译抽取只认直接写在里面的字面量）

LineViewState lineViewOf(const LineViewInput& in) {
    LineViewState v;   // 20261015 ZJH 输出
    const bool bRunning = in.eState == vision::LineState::Running || in.eState == vision::LineState::SingleExecution;
    // ---- chip：圆点、色调、文字 ----
    if (in.bBusy) {
        v.strDot = QStringLiteral("…");                                           // 20261015 ZJH 在做事
        v.eTone = LineTone::Busy;
        v.strText = in.strBusyLabel.isEmpty() ? QCoreApplication::translate("quartz::ui::LineStateView", "忙") : in.strBusyLabel;     // 20261015 ZJH 启动中 / 停止中 / 换型中…
    } else if (bRunning) {
        v.strDot = QStringLiteral("●");                                           // 20261015 ZJH 实心：在跑
        v.eTone = LineTone::Good;
        v.strText = vision::lineStateText(in.eState);
    } else if (in.eState == vision::LineState::Error) {
        v.strDot = QStringLiteral("✕");                                           // 20261015 ZJH 出错
        v.eTone = LineTone::Bad;
        v.strText = vision::lineStateText(in.eState);
    } else {
        v.strDot = QStringLiteral("○");                                           // 20261015 ZJH 空心：停着（就绪 / 未装配 / 停机 / 启动中）
        v.eTone = LineTone::Neutral;
        v.strText = vision::lineStateText(in.eState);
        // 20261015 ZJH Q13b：卸载了的未装配说清楚（不是方案里没工位）
        if (in.eState == vision::LineState::Initialized && in.bUnprepared) v.strText = QCoreApplication::translate("quartz::ui::LineStateView", "未装配（已卸载）");
    }
    // 20261015 ZJH 控制方后缀：只在受控（或控制块配置有误）时出现（不受控的现场顶栏宽度一点不变）。
    // Q13a 评审 B-I6（设计 §4.1 / §4.3）：PLC 读写断着写「PLC 未连接」、配置坏了没启用成写「控制配置有误」——原来只在 tooltip 里，顶栏看不出
    if (in.bRemote) {
        if (in.bTakenOver) v.strSuffix = QCoreApplication::translate("quartz::ui::LineStateView", "接管");
        else if (!in.strCtlSummary.isEmpty() && !in.bCtlLinkOk) v.strSuffix = QCoreApplication::translate("quartz::ui::LineStateView", "PLC 未连接");
        else v.strSuffix = QCoreApplication::translate("quartz::ui::LineStateView", "PLC");
    } else if (!in.strCtlProblem.isEmpty()) {
        v.strSuffix = QCoreApplication::translate("quartz::ui::LineStateView", "控制配置有误");
    }
    // ---- tooltip：全文 ----
    QStringList lst;   // 20261015 ZJH 一行一项
    lst << QCoreApplication::translate("quartz::ui::LineStateView", "产线：%1").arg(in.bBusy ? (in.strBusyWhat.isEmpty() ? v.strText : in.strBusyWhat) : vision::lineStateText(in.eState));
    if (!in.bRemote) {
        lst << QCoreApplication::translate("quartz::ui::LineStateView", "控制：本机（没有启用产线控制块）");
    } else if (in.bTakenOver) {
        lst << QCoreApplication::translate("quartz::ui::LineStateView", "控制：界面接管（%1）——PLC 的启停、复位命令不执行；用完在这里「交还 PLC」").arg(in.strTakenBy);
    } else {
        lst << QCoreApplication::translate("quartz::ui::LineStateView", "控制：PLC——本机启停、换型、进调机要先「接管产线」（点这里）");
    }
    if (!in.strCtlSummary.isEmpty()) {
        lst << (in.bCtlLinkOk ? QCoreApplication::translate("quartz::ui::LineStateView", "%1 · 已连接").arg(in.strCtlSummary)
                              : QCoreApplication::translate("quartz::ui::LineStateView", "%1 · 未连接%2").arg(in.strCtlSummary, in.strCtlLinkError.isEmpty() ? QString() : QCoreApplication::translate("quartz::ui::LineStateView", "（%1）").arg(in.strCtlLinkError)));
    }
    if (!in.strCtlProblem.isEmpty()) lst << QCoreApplication::translate("quartz::ui::LineStateView", "产线控制块没启用：%1").arg(in.strCtlProblem);
    if (in.eState == vision::LineState::Error && !in.strLastError.isEmpty()) lst << QCoreApplication::translate("quartz::ui::LineStateView", "出错原因：%1").arg(in.strLastError);
    if (in.eState == vision::LineState::Initialized && in.bUnprepared) lst << QCoreApplication::translate("quartz::ui::LineStateView", "配方已卸载：准备一份配方或复位");   // 20261015 ZJH 卸载态：说怎么回来
    v.strTooltip = lst.join(QLatin1Char('\n'));
    // ---- 启停按钮：字样 = 按下去会发生什么 ----
    if (bRunning) {
        v.strButton = QCoreApplication::translate("quartz::ui::LineStateView", "停止");
        v.eButtonCmd = vision::LineCommand::Stop;
    } else if (in.eState == vision::LineState::Ready || in.eState == vision::LineState::Preoperational) {
        v.strButton = QCoreApplication::translate("quartz::ui::LineStateView", "启动");
        v.eButtonCmd = vision::LineCommand::StartContinuous;
    } else {
        v.strButton = QCoreApplication::translate("quartz::ui::LineStateView", "复位");   // 20261015 ZJH 出错 / 停机 / 未装配：先复位（照 MERLIC）
        v.eButtonCmd = vision::LineCommand::Reset;
    }
    // 20261015 ZJH 能不能按：忙、受 PLC 控制没接管、还在启动，都不能
    if (in.bBusy) {
        v.bButtonEnabled = false;
        v.strButtonTip = QCoreApplication::translate("quartz::ui::LineStateView", "忙：%1").arg(in.strBusyWhat.isEmpty() ? v.strText : in.strBusyWhat);
    } else if (in.bRemote && !in.bTakenOver) {
        v.bButtonEnabled = false;
        v.strButtonTip = QCoreApplication::translate("quartz::ui::LineStateView", "产线由 PLC 控制：接管后才能在本机启停（点左边的运行态打开菜单）");
    } else if (in.eState == vision::LineState::Preoperational) {
        v.bButtonEnabled = false;
        v.strButtonTip = QCoreApplication::translate("quartz::ui::LineStateView", "产线还在启动");
    } else {
        v.bButtonEnabled = true;
        if (v.eButtonCmd == vision::LineCommand::Stop) v.strButtonTip = QCoreApplication::translate("quartz::ui::LineStateView", "停止产线：在跑的装配动作做完再停");
        else if (v.eButtonCmd == vision::LineCommand::StartContinuous) v.strButtonTip = QCoreApplication::translate("quartz::ui::LineStateView", "启动产线");
        else v.strButtonTip = QCoreApplication::translate("quartz::ui::LineStateView", "复位：按当前方案重新装配，回到就绪（不启动）");
    }
    return v;   // 20261015 ZJH 交回
}

}   // namespace quartz::ui
