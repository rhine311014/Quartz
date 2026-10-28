#pragma once
// 20260915 ZJH M3-T4（历史与 NG 墙 U-11）：运行画面的「历史」布局面板。左半是两页：「最近 N 件」列表（件号/时间/结果/时延，
// 可只看 NG）与「NG 墙」（缩略图墙，IconMode）；右半是回看：那一件的图（NG 有大图，OK 只有缩略图或没有）+ 它的检查项表。
// 点列表一行或墙上一张 = 回看。数据全在 HistoryStore（内存台账）；本类只摆与转发。
// 台账每件都发 changed，线速高时不能每条都整表重摆——用 300 ms 单发定时器合并，且只在面板可见时重摆
#include "HistoryStore.h"

#include <QWidget>

class QCheckBox;
class QLabel;
class QListWidget;
class QTableWidget;
class QTabWidget;
class QTimer;

namespace quartz::ui {

class CheckItemTable;
class EmptyState;   // 20261028 ZJH P3-g：空状态

class HistoryPanel : public QWidget {
    Q_OBJECT
public:
    explicit HistoryPanel(QWidget* pParent = nullptr);
    void setStore(HistoryStore* pStore);   // 不拥有；订阅它的 changed

protected:
    void showEvent(QShowEvent* pEvent) override;

private:
    void scheduleRebuild();
    void rebuild();
    void showEntry(const QString& strStation, quint64 nRunSeq);

    HistoryStore*   m_pStore = nullptr;
    QTabWidget*     m_pTabs = nullptr;
    QTableWidget*   m_pTable = nullptr;
    QCheckBox*      m_pOnlyNg = nullptr;
    QListWidget*    m_pWall = nullptr;
    QLabel*         m_pImage = nullptr;
    QLabel*         m_pCaption = nullptr;
    EmptyState*     m_pImageEmpty = nullptr;   // 20261028 ZJH P3-g：还没点任何一件时代替图位
    CheckItemTable* m_pChecks = nullptr;
    QTimer*         m_pRebuildTimer = nullptr;
    QString         m_strShownStation;   // 当前回看的那一件（重摆后保住选中）
    quint64         m_nShownSeq = 0;
};

}
