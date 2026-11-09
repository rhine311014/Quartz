#pragma once
// ============================================================================
// 20261109 ZJH CPK 统计 P1（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §5）：右栏页签「CPK」——内建面板 cpk。
// 只读：一行一条统计项（[工位] | 统计项 | n | 均值 | σ | Cpk | Ppk | 状态；工位多于一个时才有工位列）。
//   · 范围下拉：最近 N 件（缺省 125，旁边的数字框可改）/ 今天；
//   · Cpk 低于门槛那一行用主题的 NG 字色，样本少灰色（次要字色），规格无效琥珀色；颜色跟主题走；
//   · 右上「设置…」：发 settingsRequested（运行画面进调机态、开那个工位「判定」页下面的 CPK 统计项）。
// σ 列是组内 σ（MR̄/d₂，Cpk 用的那个）；整体 σ、Cp、Pp、最小、最大、超规格数、规格在悬停里
// 20261109 ZJH P3：范围多一个「本班」（状态小字先说是哪一班）；「设置…」改成开统计页（RunWindow::openCpkSettings → openCpkStatsPage），不进调机态
// ============================================================================
#include <QColor>
#include <QPointer>
#include <QString>
#include <QWidget>

class QComboBox;      // 20261109 ZJH 前向声明：范围下拉
class QLabel;         // 20261109 ZJH 前向声明：状态小字
class QPushButton;    // 20261109 ZJH 前向声明：「设置…」
class QSpinBox;       // 20261109 ZJH 前向声明：N
class QStackedWidget; // 20261109 ZJH 前向声明：表 / 空状态
class QTableWidget;   // 20261109 ZJH 前向声明：表

namespace quartz::ui {

class CpkStore;     // 20261109 ZJH 数据层
class EmptyState;   // 20261109 ZJH 空状态（ThemedWidgets.h）

// 20261109 ZJH 右栏页签「CPK」
class CpkPanel : public QWidget {
    Q_OBJECT
public:
    // 20261109 ZJH 表的列（工位列只在多工位时露；下面的取值按「逻辑列」认，不受工位列影响）
    enum class Column { Station, Item, N, Mean, Sigma, Cpk, Ppk, Status };

    explicit CpkPanel(CpkStore* pStore, QWidget* pParent = nullptr);   // 20261109 ZJH 建顶行（范围、N、设置…）、状态小字、表与空状态，接上数据层

    void refresh();   // 20261109 ZJH 按数据层重填表（数据层发 changed、切主题时调）

    // ---- 用例口（与用户看到 / 点到的同一份）----
    int rowCount() const;                                    // 20261109 ZJH 行数
    QString cellText(int nRow, Column eCol) const;           // 20261109 ZJH 某行某列的字（越界 / 列没露 = 空）
    QColor rowColor(int nRow) const;                         // 20261109 ZJH 这一行的字色（跟主题的缺省 = 无效色）
    bool stationColumnShown() const;                         // 20261109 ZJH 工位列露没露
    QComboBox* rangeCombo() const { return m_pRange; }       // 20261109 ZJH 范围下拉
    QSpinBox* lastNSpin() const { return m_pLastN; }         // 20261109 ZJH N
    QPushButton* settingsButton() const { return m_pBtnSettings; }   // 20261109 ZJH 「设置…」
    QString noteText() const;                                // 20261109 ZJH 状态小字（读库中 / 截断 / 出错；没有 = 空）
    bool emptyShown() const;                                 // 20261109 ZJH 露的是空状态（还没有统计项）

signals:
    void settingsRequested(const QString& strStation);   // 20261109 ZJH 点了「设置…」：带选中行的工位（没选 = 第一行的；表空 = 空）

private:
    void applyRange();                  // 20261109 ZJH 范围下拉 / N 改了：交给数据层
    int physicalColumn(Column eCol) const;   // 20261109 ZJH 逻辑列 → 表里的列号（工位列没露时它是 -1、后面的前移）

    QPointer<CpkStore> m_pStore;        // 20261109 ZJH 数据层（运行窗口的子对象：先于本面板析构时自动置空）
    QComboBox* m_pRange = nullptr;      // 20261109 ZJH 范围下拉：最近 N 件 / 今天
    QSpinBox* m_pLastN = nullptr;       // 20261109 ZJH N（只在「最近 N 件」时露）
    QPushButton* m_pBtnSettings = nullptr;   // 20261109 ZJH 「设置…」
    QLabel* m_pNote = nullptr;          // 20261109 ZJH 状态小字（读库中 / 截断 / 出错）
    QStackedWidget* m_pStack = nullptr; // 20261109 ZJH 表 / 空状态二选一
    QTableWidget* m_pTable = nullptr;   // 20261109 ZJH 表
    EmptyState* m_pEmpty = nullptr;     // 20261109 ZJH 空状态（还没有统计项）
    bool m_bStationCol = false;         // 20261109 ZJH 此刻工位列露没露
};

}   // namespace quartz::ui
