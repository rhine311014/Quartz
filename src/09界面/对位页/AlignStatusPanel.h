#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-6a：运行画面的对位面板（布局面板 PanelId::kAlign，缺省不上屏；计划 P1-6 第 2 条）。
//
// 每个 BV 工位一行简表：工位 / 最近指令 / 结果 / 产品偏差 P / 轮次 / 通信（文字与对位窗口「运行」页同一份 alignStatusRows）。
// 顶上一行摘要（在跑几个、断开几个）。数据经组合根注入的状态函数取（P1-6b 接 AlignHooks::fnStatus）；只在上屏时每秒刷新一次，
// 没上屏不取（布局里缺省隐藏）。摘要用 ElidedChip：运行画面是无边框全屏窗口，装运行时文字的标签不能把窗口撑出屏幕。
// ============================================================================
#include "AlignHooks.h"   // AlignStationStatus
#include "BvTemplateEdit.h"   // 20261007 ZJH P2-5a：BvTemplateEntry（「改模板」入口）

#include <QStringList>    // 各行的 BV 工位名
#include <QWidget>        // 面板
#include <functional>     // 状态函数

class QShowEvent;         // 20261031 ZJH 前向声明：上屏事件
class QHideEvent;         // 20261031 ZJH 前向声明：下屏事件
class QTableWidget;       // 20261031 ZJH 前向声明：简表部件
class QTimer;             // 20261031 ZJH 前向声明：每秒刷新的定时器

namespace quartz::ui {

class ElidedChip;  // 20261031 ZJH 前向声明：会让路的摘要标签

// 20261031 ZJH 运行画面的对位面板：每个对位工位一行简表，顶上一行摘要
class AlignStatusPanel : public QWidget {
    Q_OBJECT
public:
    using StatusFn = std::function<QVector<AlignStationStatus>()>;   // 20261005 ZJH 取各工位状态

    explicit AlignStatusPanel(QWidget* pParent = nullptr);           // 20261031 ZJH 构造：建摘要、简表与定时器，没接源时显示说明
    void setSource(StatusFn fn);   // 20261005 ZJH 组合根注入状态函数（空 = 没接对位：面板只显示一句说明）
    void refreshNow();             // 20261005 ZJH 立刻取一次并重摆
    // ---- 20261007 ZJH P2-5a「改模板」（BV UI-24 视图右键改模板的 Quartz 形态）：右键某个工位行 → 菜单列出它每个位置的目标 / 对象 / 标定 / 虚拟对象节点 ----
    using EntriesFn = std::function<QVector<BvTemplateEntry>(const QString& strWorkstation)>;
    void setTemplateEntriesFn(EntriesFn fn) { m_fnEntries = std::move(fn); }   // 20261007 ZJH 组合根注入（空 = 右键没有菜单）
    // 20261007 ZJH 第 nRow 行（BV 工位）的第 nEntry 个入口：等于用户在右键菜单里点了它（离屏驱动程序也走这里——合成右键事件会挂死）。越界返回假
    bool requestTemplateEdit(int nRow, int nEntry);
    QStringList rowWorkstations() const { return m_lstRowWs; }   // 20261007 ZJH 各行的 BV 工位名

signals:
    // 20261007 ZJH 用户要改某个位置的模板：组合根切调机态、编辑区跳到这个工位的这个节点并预选对位当前品种
    void templateEditRequested(const QString& strStation, const QString& strNode);

protected:
    void showEvent(QShowEvent* pEvent) override;   // 20261005 ZJH 上屏：立刻刷一次并开始定时
    void hideEvent(QHideEvent* pEvent) override;   // 20261005 ZJH 下屏：停定时

private:
    StatusFn m_fnStatus;                  // 20261005 ZJH 状态函数
    ElidedChip* m_pSummary = nullptr;     // 20261005 ZJH 摘要一行
    QTableWidget* m_pTable = nullptr;     // 20261005 ZJH 简表
    QTimer* m_pTimer = nullptr;           // 20261005 ZJH 上屏时每秒刷新
    EntriesFn m_fnEntries;                // 20261007 ZJH P2-5a「改模板」入口（组合根注入）
    QStringList m_lstRowWs;               // 20261007 ZJH 各行对应的 BV 工位名（右键时按行认工位）
    void onContextMenu(const QPoint& pt);  // 20261007 ZJH 右键菜单
};

}  // namespace quartz::ui
