#pragma once
// 20260915 ZJH M3-T4（历史与 NG 墙 U-11）：运行画面的「历史」布局面板。左半是两页：「最近 N 件」列表（件号/时间/结果/时延，
// 可只看 NG）与「NG 墙」（缩略图墙，IconMode）；右半是回看：那一件的图（NG 有大图，OK 只有缩略图或没有）+ 它的检查项表。
// 点列表一行或墙上一张 = 回看。数据全在 HistoryStore（内存台账）；本类只摆与转发。
// 台账每件都发 changed，线速高时不能每条都整表重摆——用 300 ms 单发定时器合并，且只在面板可见时重摆
#include "HistoryStore.h"

#include <QWidget>

class QCheckBox;  // 20261031 ZJH 前置声明：「只看 NG」勾选框
class QLabel;     // 20261031 ZJH 前置声明：回看图与说明文字
class QListWidget;  // 20261031 ZJH 前置声明：NG 墙（缩略图列表）
class QTableWidget;  // 20261031 ZJH 前置声明：最近 N 件列表
class QTabWidget;    // 20261031 ZJH 前置声明：列表与墙两页的页签
class QTimer;        // 20261031 ZJH 前置声明：合并重摆的单发定时器
class QGridLayout;   // 20261111 ZJH 前置声明：多路回看的分格布局

namespace quartz::ui {

class CheckItemTable;  // 20261031 ZJH 前置声明：回看那一件的检查项表
class EmptyState;   // 20261028 ZJH P3-g：空状态

// 20261031 ZJH 运行画面「历史」面板：最近 N 件 / NG 墙两页，点一件在右半回看图与检查项
class HistoryPanel : public QWidget {
    Q_OBJECT
public:
    explicit HistoryPanel(QWidget* pParent = nullptr);  // 20261031 ZJH 建两页与回看区，父对象管释放
    void setStore(HistoryStore* pStore);   // 不拥有；订阅它的 changed

protected:
    void showEvent(QShowEvent* pEvent) override;  // 20261031 ZJH 面板重新露出来时补摆一次（看不见时不重摆）

private:
    void scheduleRebuild();                       // 20261031 ZJH 台账变了：启动 300 ms 单发定时器，合并成一次重摆
    void rebuild();  // 20261031 ZJH 按台账整表重摆列表与墙，保住当前回看的选中
    void showEntry(const QString& strStation, quint64 nRunSeq);  // 20261031 ZJH 回看某工位的某一件：摆它的图、说明与检查项
    void fillRouteGrid(const HistoryEntry& entry);   // 20261111 ZJH 多路件：把回看大图区摆成每路一格（角标写路名），行列按运行画面网格的 gridShape

    HistoryStore*   m_pStore = nullptr;  // 20261031 ZJH 历史台账，不拥有
    QTabWidget*     m_pTabs = nullptr;   // 20261031 ZJH 列表与 NG 墙两页
    QTableWidget*   m_pTable = nullptr;  // 20261031 ZJH 最近 N 件列表：件号、时间、结果、时延
    QCheckBox*      m_pOnlyNg = nullptr;  // 20261031 ZJH 勾上后列表只列 NG
    QListWidget*    m_pWall = nullptr;    // 20261031 ZJH NG 墙：缩略图墙
    QLabel*         m_pImage = nullptr;   // 20261031 ZJH 回看图位
    QWidget*        m_pRouteGrid = nullptr;   // 20261111 ZJH 多路件的回看分格区（与 m_pImage 同一格位，两者只露一个）
    QGridLayout*    m_pRouteLayout = nullptr;   // 20261111 ZJH 分格区的网格布局，每次点开多路件都清了重摆
    QLabel*         m_pCaption = nullptr;      // 20261031 ZJH 回看图下面的说明文字
    EmptyState*     m_pImageEmpty = nullptr;   // 20261028 ZJH P3-g：还没点任何一件时代替图位
    CheckItemTable* m_pChecks = nullptr;       // 20261031 ZJH 回看那一件的检查项表
    QTimer*         m_pRebuildTimer = nullptr;  // 20261031 ZJH 合并重摆用的 300 ms 单发定时器
    QString         m_strShownStation;   // 当前回看的那一件（重摆后保住选中）
    quint64         m_nShownSeq = 0;     // 20261031 ZJH 当前回看那一件的运行序号（与工位名一起认这一件）
};

}
