#pragma once
// ============================================================================
// 20261011 ZJH Q3-T5 模板状态面板（内建面板 tplStatus「模板状态」；设计 docs/superpowers/specs/2026-10-11-quartz-q3-a-face-design.md §2.2）。
// 表：条目 / 版本 / 状态（最近回测一句，或「连续 N 件没找到」）。连续定位失败 ≥ 3 件整行红；回测未过、没训练、版本库读不出琥珀。
// 行由模板状态服务给（20261015 ZJH Q12c-T3 起；原来是宿主给的函数在界面线程读版本库）：上屏时每 5 s 要一次、宿主说「模板改了」时立刻要一次；连续失败数从宿主的计数器现取——
// 计数变了只重涂（合并成 300 ms 一次，不读盘、不重建表），记录再密也不会每件整表重摆。双击一行 = 对这个工位「改模板」（宿主接）
// 20261015 ZJH Q12c-T3：界面线程不读盘——定时器、上屏、宿主说「模板改了」都只向服务要一份，服务后台读完发 rowsReady 再重建；
// 上屏先画服务手上那份（还没有就写「读取中」）。原来的同步来源（setRowsFn，在界面线程读）已删：生产与用例都走服务这一条路。
// 20261015 ZJH Q12c 评审 A-M9：服务说一次读超过门限还没回来（readSlow），表照摆、表上方写明「版本库读了多久还没回来」，新的一份到了再收起
// ============================================================================
#include "TemplateStatus.h"   // TemplateStatusRow / TemplateFailTracker::kAlarmStreak

#include <QPointer>
#include <QVector>
#include <QWidget>
#include <functional>

class QTimer;  // 20261031 ZJH 前置声明：轮询与合并重涂的定时器
class QTreeWidget;  // 20261031 ZJH 前置声明：状态表
class QTreeWidgetItem;  // 20261031 ZJH 前置声明：状态表的一行

namespace quartz::ui {

class ElidedChip;              // 会让路的 chip（没有行时的说明）
class TemplateStatusService;   // 20261015 ZJH Q12c-T3 模板状态服务（后台读版本库）

// 20261031 ZJH 模板状态面板：列各模板的版本与最近回测，连续没找到的整行标红，双击一行去改模板
class TemplateStatusPanel : public QWidget {
    Q_OBJECT
public:
    explicit TemplateStatusPanel(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：建表、说明行与两个定时器
    using StreakFn = std::function<int(const QString& strStation, const QString& strNode)>;  // 连续定位失败件数
    void setStreakFn(StreakFn fn);    // 20261011 ZJH 宿主的计数器；空 = 都按 0
    // 20261015 ZJH Q12c-T3：接上模板状态服务（宿主建、与看板共用）。只向它要、收到 rowsReady 再重建；空 = 写「没接上」
    void setService(TemplateStatusService* pService);
    void refreshNow();                // 20261011 ZJH 立刻重算行（模板改了、换型、上屏）。20261015 ZJH Q12c-T3 = 向服务要一份（后台读，到了再重建）
    void noteStreaksChanged();        // 20261011 ZJH 计数变了：合并到下一次重涂（不读盘）

    // ---- 20261011 ZJH 用例读（与用户看到的同一份）----
    int rowCount() const;                // 数据行数（不含组标题）
    QString rowText(int nRow) const;     // 一行三列连起来
    bool rowAlarm(int nRow) const;       // 整行红（连续没找到到门限）
    bool rowWarn(int nRow) const;        // 琥珀（回测未过 / 没训练 / 版本库读不出）
    bool activateRow(int nRow);          // 与双击同一条路；越界返回假
    QString hintText() const;            // 20261015 ZJH Q12c 评审 B-M2：表上方说明（「读取中…」「没接上…」「版本库读了…还没回来」；没露出时为空）

signals:
    // 20261011 ZJH 双击一行：对这个工位「改模板」并选中这一条（宿主接）
    void editRequested(const QString& strStation, const QString& strNode);

protected:
    void showEvent(QShowEvent* pEvent) override;   // 20261011 ZJH 上屏：立刻算一次并开始每 5 s
    void hideEvent(QHideEvent* pEvent) override;   // 20261011 ZJH 下屏：停

private:
    void rebuild();                 // 20261011 ZJH 行结构变了：重建表（按签名，不变不重建）
    void repaintRows();             // 20261011 ZJH 只按连续失败数重写状态列与颜色
    void applyRowLook(int nRow);    // 20261011 ZJH 一行的字与颜色
    void onServiceRows();           // 20261015 ZJH Q12c-T3 服务交来新的一份（或上屏时取手上那份）：上着屏才取来重建
    void applySlowHint();           // 20261015 ZJH Q12c 评审 A-M9 有行时：服务读得慢就在表上方写明，否则收起

    QPointer<TemplateStatusService> m_pService;   // 20261015 ZJH Q12c-T3 模板状态服务（宿主持有；QPointer：宿主先删了服务也不悬空）
    StreakFn m_fnStreak;                     // 20261011 ZJH 连续失败数的来源
    QVector<TemplateStatusRow> m_vecRows;    // 20261011 ZJH 最近一次算的行
    QVector<QTreeWidgetItem*> m_vecItems;    // 20261011 ZJH 与 m_vecRows 一一对应的表项
    QString m_strSig;                        // 20261011 ZJH 行结构签名（不变不重建）
    QTreeWidget* m_pTree = nullptr;          // 20261011 ZJH 表
    ElidedChip* m_pHint = nullptr;           // 20261011 ZJH 没有行 / 没接上时的说明
    QTimer* m_pPoll = nullptr;               // 20261011 ZJH 上屏时每 5 s 重算
    QTimer* m_pRepaint = nullptr;            // 20261011 ZJH 合并重涂（300 ms 单发）
};

}  // namespace quartz::ui
