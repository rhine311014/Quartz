#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-6a：运行画面的对位面板（布局面板 PanelId::kAlign，缺省不上屏；计划 P1-6 第 2 条）。
//
// 每个 BV 工位一行简表：工位 / 最近指令 / 结果 / 产品偏差 P / 轮次 / 通信（文字与对位窗口「运行」页同一份 alignStatusRows）。
// 顶上一行摘要（在跑几个、断开几个）。数据经组合根注入的状态函数取（P1-6b 接 AlignHooks::fnStatus）；只在上屏时每秒刷新一次，
// 没上屏不取（布局里缺省隐藏）。摘要用 ElidedChip：运行画面是无边框全屏窗口，装运行时文字的标签不能把窗口撑出屏幕。
// ============================================================================
#include "AlignHooks.h"   // AlignStationStatus

#include <QWidget>        // 面板
#include <functional>     // 状态函数

class QShowEvent;
class QHideEvent;
class QTableWidget;
class QTimer;

namespace quartz::ui {

class ElidedChip;

class AlignStatusPanel : public QWidget {
    Q_OBJECT
public:
    using StatusFn = std::function<QVector<AlignStationStatus>()>;   // 20261005 ZJH 取各工位状态

    explicit AlignStatusPanel(QWidget* pParent = nullptr);
    void setSource(StatusFn fn);   // 20261005 ZJH 组合根注入状态函数（空 = 没接对位：面板只显示一句说明）
    void refreshNow();             // 20261005 ZJH 立刻取一次并重摆

protected:
    void showEvent(QShowEvent* pEvent) override;   // 20261005 ZJH 上屏：立刻刷一次并开始定时
    void hideEvent(QHideEvent* pEvent) override;   // 20261005 ZJH 下屏：停定时

private:
    StatusFn m_fnStatus;                  // 20261005 ZJH 状态函数
    ElidedChip* m_pSummary = nullptr;     // 20261005 ZJH 摘要一行
    QTableWidget* m_pTable = nullptr;     // 20261005 ZJH 简表
    QTimer* m_pTimer = nullptr;           // 20261005 ZJH 上屏时每秒刷新
};

}  // namespace quartz::ui
