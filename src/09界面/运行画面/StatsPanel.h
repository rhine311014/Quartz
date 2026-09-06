#pragma once
#include "RuntimeStats.h"
#include <QSet>
#include <QWidget>
#include <functional>

class QTreeWidget;
class QTreeWidgetItem;
class QTimer;
class QShowEvent;
class QHideEvent;

namespace quartz::ui {

// 20260905 ZJH 统计面板（S2-b 设计 §7/§8；U1-a Task 4 起改嵌运行画面右栏「统计」页签，不再是 S1-b 那版悬浮
// 在图像左下角的浮层）：把 Task 1 的 RuntimeStats 摆成一棵两列「项 | 值」的 QTreeWidget——四个顶层分组
// （相机/队列/工位/看门狗）下面各挂若干实例子树（每台相机/每工位/每 worker 一棵），子树下是具体指标叶子行。
// 只在可见时轮询（showEvent 起 1 秒定时器、hideEvent 停——页签切到别处即隐藏，天然触发 hideEvent），
// provider 由 RunWindow::setStatsProvider 注入——本类不认识 SolutionAssembler，
// 只认一个会返回 RuntimeStats 快照的函数（同 RunWindow::RunControlFn 的分层写法，界面层不认应用层的具体类型）
class StatsPanel : public QWidget {
    Q_OBJECT
public:
    explicit StatsPanel(QWidget* pParent = nullptr);
    using ProviderFn = std::function<vision::RuntimeStats()>;
    // 20260905 ZJH main.cpp 注入。面板此刻若已经可见（理论上不该发生的时序，但代价很低），立刻用新源刷一次
    void setProvider(ProviderFn fn);

protected:
    void showEvent(QShowEvent* pEvent) override;   // 起 1 秒定时器，并立即刷一次（不等第一个 tick 才有数据）
    void hideEvent(QHideEvent* pEvent) override;    // 停定时器：不显示时零开销，不调 provider

private:
    void refresh();             // 定时器槽：调 provider，按四个分组刷新
    void ensureCategories();    // 懒建 4 个顶层分组，只建一次——之后的 refresh 绝不再 clear() 整树，这是"保留展开状态"的关键

    // 20260905 ZJH 按列 0 的文字（分组名/实例名/指标名，创建后从不改写）找已有子项，找不到就新建并追加；
    // 新建的子项默认展开，已存在的子项这里绝不touch 展开状态——用户手动折叠过的下一秒刷新不会被强制弹开
    static QTreeWidgetItem* findOrCreateChild(QTreeWidgetItem* pParent, const QString& strLabel);
    static void setRowAlarm(QTreeWidgetItem* pItem, bool bAlarm);   // 红/默认色切换，两列一起上色，brief 指定 QBrush(Qt::red)
    void setLeaf(QTreeWidgetItem* pParent, const QString& strLabel, const QString& strValue, bool bAlarm);
    // 20260905 ZJH 删掉这一轮数据里已经不存在的旧子项（防御性：正常运行期实例集合不会变，但换方案/相机拔插等
    // 边界场景不该在面板里留幽灵行）
    static void pruneStale(QTreeWidgetItem* pParent, const QSet<QString>& setKeep);

    void refreshCameras(const QVector<vision::CameraStats>& vecCameras);
    void refreshQueues(const QVector<QPair<QString, foundation::QueueStats>>& vecQueues);
    void refreshStations(const QVector<QPair<QString, vision::StationStats>>& vecStations);
    void refreshWorkers(const QVector<foundation::Watchdog::WorkerStatus>& vecWorkers);

    QTreeWidget*     m_pTree = nullptr;
    QTreeWidgetItem* m_pCatCameras  = nullptr;
    QTreeWidgetItem* m_pCatQueues   = nullptr;
    QTreeWidgetItem* m_pCatStations = nullptr;
    QTreeWidgetItem* m_pCatWorkers  = nullptr;
    QTimer*          m_pTimer = nullptr;
    ProviderFn       m_fnProvider;   // 空 = 未接统计源（refresh() 此时只显示占位提示行）
};

}
