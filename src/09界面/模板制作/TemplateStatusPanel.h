#pragma once
// ============================================================================
// 20261011 ZJH Q3-T5 模板状态面板（内建面板 tplStatus「模板状态」；设计 docs/superpowers/specs/2026-10-11-quartz-q3-a-face-design.md §2.2）。
// 表：条目 / 版本 / 状态（最近回测一句，或「连续 N 件没找到」）。连续定位失败 ≥ 3 件整行红；回测未过、没训练、版本库读不出琥珀。
// 行由宿主给的函数算（读版本库）：上屏时每 5 s 一次、宿主说「模板改了」时立刻一次；连续失败数从宿主的计数器现取——
// 计数变了只重涂（合并成 300 ms 一次，不读盘、不重建表），记录再密也不会每件整表重摆。双击一行 = 对这个工位「改模板」（宿主接）
// ============================================================================
#include "TemplateStatus.h"   // TemplateStatusRow / TemplateFailTracker::kAlarmStreak

#include <QVector>
#include <QWidget>
#include <functional>

class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

namespace quartz::ui {

class ElidedChip;   // 会让路的 chip（没有行时的说明）

class TemplateStatusPanel : public QWidget {
    Q_OBJECT
public:
    explicit TemplateStatusPanel(QWidget* pParent = nullptr);
    using RowsFn = std::function<QVector<TemplateStatusRow>()>;                              // 全方案模板状态行（读版本库）
    using StreakFn = std::function<int(const QString& strStation, const QString& strNode)>;  // 连续定位失败件数
    void setRowsFn(RowsFn fn);        // 20261011 ZJH 组合根给；空 = 写「没接上」
    void setStreakFn(StreakFn fn);    // 20261011 ZJH 宿主的计数器；空 = 都按 0
    void refreshNow();                // 20261011 ZJH 立刻重算行（模板改了、换型、上屏）
    void noteStreaksChanged();        // 20261011 ZJH 计数变了：合并到下一次重涂（不读盘）

    // ---- 20261011 ZJH 用例读（与用户看到的同一份）----
    int rowCount() const;                // 数据行数（不含组标题）
    QString rowText(int nRow) const;     // 一行三列连起来
    bool rowAlarm(int nRow) const;       // 整行红（连续没找到到门限）
    bool rowWarn(int nRow) const;        // 琥珀（回测未过 / 没训练 / 版本库读不出）
    bool activateRow(int nRow);          // 与双击同一条路；越界返回假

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

    RowsFn m_fnRows;                         // 20261011 ZJH 行的来源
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
