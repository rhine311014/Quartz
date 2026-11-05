#pragma once
// 20260914 ZJH M1-T1：设置态左侧那条五步导航（chip 条）。
//
// 分层与全项目一致：本类**不判断任何业务**——"第 ④ 步现在该是什么状态""提示语说什么"全在
// `SetupSteps.h` 那个纯函数层（有自己的用例），本类只负责把算出来的状态画成 chip、把点击发出去。
// 这样一来"五步 × 三态 × 若干前置组合"那一大堆判据就不必靠看截图来验。
//
// 设计文档：docs/superpowers/specs/2026-09-14-quartz-m1-operation-skeleton-design.md §3.3
#include "SetupSteps.h"

#include <QVector>
#include <QWidget>

class QLabel;  // 20261031 ZJH 前置声明：chip 的两块文字只用指针

namespace quartz::ui {

// 20261031 ZJH 调机态五步导航条：只把纯函数算出的状态画成 chip，并把用户点击发出去
class SetupNavigator : public QWidget {
    Q_OBJECT
public:
    explicit SetupNavigator(QWidget* pParent = nullptr);  // 20261031 ZJH 建五个 chip，接主题重上色

    // 20260914 ZJH 用新的事实重算五个 chip 的状态与提示。调用方（主窗口）每次给的是**全量快照**，
    // 与 CheckItemTable::setContent 同一个约定——没有增量接口，也就没有"忘了更新其中一半"的可能
    void setFacts(const SetupFacts& facts);
    const SetupFacts& facts() const { return m_facts; }  // 20261031 ZJH 此刻的事实快照

    // 20260914 ZJH 程序化选中某一步（切态、或别处的动作把用户带到某一步时用）。
    // **不回发 stepChanged**，同 RailBar::selectStation 的既有约定：回发会让"界面同步自己"和
    // "用户点了"两件事在槽里分不开，接线方只能加标志位去猜
    void selectStep(SetupStep step);
    SetupStep currentStep() const { return m_current; }  // 20261031 ZJH 此刻选中的那一步
    // 20261011 ZJH Q2b-T6：紧凑模式（检测工位调机态摆在右栏顶上那一行）——五个小签横排、只写标题、提示进悬停提示、整条高 44 px；
    // 退出紧凑回到竖排带提示的样子。只改摆法，不改状态与选中
    void setCompact(bool bCompact);
    bool compact() const { return m_bCompact; }  // 20261031 ZJH 是否处在紧凑模式

signals:
    // 20260914 ZJH 用户**真的点了**某一步时发。程序化的 selectStep() 不发，见上
    void stepChanged(SetupStep step);

protected:
    // 20260914 ZJH chip 是裸 QWidget，没有 clicked 信号。装事件过滤器比给每个 chip 派生一个子类省事，
    // 而且五个 chip 行为完全一样，派生五次没有任何收益
    bool eventFilter(QObject* pWatched, QEvent* pEvent) override;

private:
    void rebuild();        // 按当前 facts/选中态重刷全部 chip 的文字与配色
    void applyTheme();     // 只重上色，不动文字与布局（Theme::changed 的槽）

    // 20260914 ZJH 一个 chip 的两块文字。状态与提示都是**算出来的**，不在本类里存——
    // 存一份就会与 SetupSteps 的判据脱钩，那正是"手算颜色不订阅主题"那一类缺陷的同款成因
    struct Chip {
        QWidget* pRoot = nullptr;  // 20261031 ZJH chip 的外框，点击靠事件过滤器收
        QLabel*  pTitle = nullptr;  // 20261031 ZJH 标题行「① 方案」之类
        QLabel*  pHint = nullptr;   // 20261031 ZJH 提示行：这一步还缺什么
    };

    QVector<Chip> m_vecChips;                 // 下标 = SetupStep 的数字值
    SetupFacts    m_facts;                    // 20261031 ZJH 最近一次给的事实快照
    SetupStep     m_current = SetupStep::Recipe;  // 20261031 ZJH 选中的那一步，缺省第一步
    bool          m_bCompact = false;   // 20261011 ZJH Q2b-T6：紧凑模式
};

}
