#pragma once
// ============================================================================
// 20261109 ZJH CPK 统计 P3（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §5「独立统计页」「P3 定」）：主窗口里的一页「统计」。
// 同系统设置页：两态都能开，盖住面板区（面板区只藏不换父），顶栏「统计」/ 右栏页签「设置…」进、「返回」回原来的画面；不弹窗。
//   · 左栏筛选：时间段（今天 / 本班 / 昨天 / 近 7 天 / 自定义起止）、班次（全部 / 各班）、配方（全部 + 库里读到过的 + 当前配方）、工位、统计项（全部 / 某一条）；
//   · 右上汇总表：统计项 | n | 均值 | σ组内 | σ整体 | Cp | Cpk | Pp | Ppk | 最小 | 最大 | 超规格 | 状态（同页签口径：computeCpk；低于门槛 NG 色、样本少灰、规格无效琥珀）；
//   · 右下：选中那一行的直方图（叠拟合正态曲线、USL / LSL / 均值竖线，CpkHistogram）+ 单值图 / 移动极差图（复用 SpcChart，限线按这段数据算）；
//   · 最下：CPK 设置（CpkSettingsPanel 第三个实例，跟着筛选里的工位；提交 / 候选由宿主接，生产态也登记撤销，见设计「P3 定」撤销）。
// 数据：统计页查的是**记录库里的历史**（不接来件、不用页签数据层的实时合并）——读库函数同页签那一个（宿主从 CpkStore 拿），
// 在本页自己的后台线程上跑（BackgroundIo）；换筛选条件当场作废在途的那一次（取消标志 + 代号）；超 20 万件截断并明说。
// 只改统计项 / 规格时：统计项的取值变了（加了一条、改了节点）重查，只差规格当场重算（不重查）
// 20261109 ZJH P4：顶行「导出 CSV…」——按页上此刻那一份（表上的行与那一次 computeCpk 的结果、按班次筛过的件）一次写两份 CSV（汇总 + 明细，CpkExport），
// 只用系统另存框；写盘在页上第二条后台线程跑（与读库线程分开），没有件 / 查询在途 / 导出在途时置灰并悬停说原因；不加权限、不记审计（照系统页的记录导出）
// ============================================================================
#include "CpkExport.h"      // 20261109 ZJH P4：导出的快照与纯函数
#include "CpkHistogram.h"   // 20261109 ZJH 直方图
#include "CpkShifts.h"      // 20261109 ZJH 班次与时间段
#include "CpkStats.h"       // 20261109 ZJH 读库请求 / 结果、能力计算

#include <QColor>
#include <QStringList>
#include <QWidget>
#include <atomic>
#include <functional>
#include <memory>

class QComboBox;       // 20261109 ZJH 前向声明：筛选下拉
class QDateTimeEdit;   // 20261109 ZJH 前向声明：自定义起止
class QLabel;          // 20261109 ZJH 前向声明：说明行
class QPushButton;     // 20261109 ZJH 前向声明：返回 / 撤销 / 重做
class QStackedWidget;  // 20261109 ZJH 前向声明：表 / 空状态
class QTableWidget;    // 20261109 ZJH 前向声明：汇总表

namespace quartz::vision {
class Solution;   // 20261109 ZJH 前向声明：方案（统计项、规格）
}

namespace quartz::ui {

class BackgroundIo;       // 20261109 ZJH 后台读库线程（模板制作/BackgroundIo.h）
class CpkSettingsPanel;   // 20261109 ZJH CPK 设置（第三个实例）
class EmptyState;         // 20261109 ZJH 空状态
class SpcChart;           // 20261109 ZJH 单值图 / 移动极差图

// 20261109 ZJH 统计页
class CpkStatsPage : public QWidget {
    Q_OBJECT
public:
    // 20261109 ZJH 汇总表的列
    enum class Column { Item, N, Mean, SigmaWithin, SigmaOverall, Cp, Cpk, Pp, Ppk, Min, Max, OutOfSpec, Status };

    explicit CpkStatsPage(vision::Solution& sol, QWidget* pParent = nullptr);   // 20261109 ZJH 建顶行、左栏筛选、右边表 / 图 / 设置
    ~CpkStatsPage() override;   // 20261109 ZJH 作废在途查询、停后台线程

    void setFetchFn(CpkFetchFn fn);                             // 20261109 ZJH 读库函数（宿主从 CpkStore 拿；空 = 库没开）
    void setShifts(const CpkShiftTable& shifts);                // 20261109 ZJH 班次表（系统页改了就换；班次下拉重列，开着就重查）
    void setClockFn(std::function<qint64()> fn) { m_fnClock = std::move(fn); }   // 20261109 ZJH 墙钟毫秒（用例钉「此刻」；缺省系统钟）
    // 20261109 ZJH 打开：工位表与当前配方按方案重列，选这个工位（空 = 留着原来选的 / 第一个），查一遍
    void activate(const QString& strStation);
    void reloadSolution();     // 20261109 ZJH 换了方案 / 配方：工位表、当前配方重列，设置块重读，开着就重查
    void syncFromSolution();   // 20261109 ZJH 方案里的统计项 / 规格改了（三处设置、撤销）：取值变了重查，只差规格当场重算；设置块跟上
    QString station() const;   // 20261109 ZJH 此刻筛选里的工位
    // 20261109 ZJH 撤销 / 重做两颗钮（宿主按会话刷：生产态才露——调机态用顶栏那一对）
    void setUndoState(bool bVisible, bool bCanUndo, const QString& strUndoText, bool bCanRedo, const QString& strRedoText);
    CpkSettingsPanel* settingsPanel() const { return m_pSettings; }   // 20261109 ZJH 本页的 CPK 设置（宿主接提交 / 候选、设只读）
    // ---- 20261109 ZJH 给 P4 导出用：此刻页上那一份（与表、图同一份，不另查库）----
    CpkStatsFilter currentFilter() const { return filter(); }        // 20261109 ZJH 此刻左栏的筛选（文件名带时间段用）
    const CpkStatsQuery& query() const { return m_query; }            // 20261109 ZJH 上一次发出去的查询（时刻段 span、配方、工位、班次筛）
    const QVector<CpkPart>& parts() const { return m_vecParts; }      // 20261109 ZJH 读回来、按班次筛过的件（时间升序；带件号、判定、配方）
    const QVector<vision::CpkItem>& queryItems() const { return m_vecItems; }   // 20261109 ZJH 与 parts() 里 vecValues 平行的统计项
    const QVector<vision::CpkItem>& rowItems() const { return m_vecRowItems; }  // 20261109 ZJH 汇总表各行的统计项（按「统计项」下拉筛过）
    // ---- 20261109 ZJH P4 导出 ----
    CpkExportData exportSnapshot() const;           // 20261109 ZJH 此刻页上那一份的快照（表上的行 + 那一次 computeCpk 的结果、件、截断；按值）
    QString exportDefaultName() const;              // 20261109 ZJH 另存框里的缺省文件名（汇总；明细自动写在同一目录）
    QString exportBlockedWhy() const;               // 20261109 ZJH 此刻不能导出的原因（能导 = 空；按钮置灰时的悬停就是它）
    // 20261109 ZJH 导出到这个路径（汇总；明细在同一目录）：同按钮那条路，只是不弹另存框（用例口）。不能导 / 已在导交回假
    bool exportTo(const QString& strSummaryPath);
    bool exporting() const { return m_bExporting; } // 20261109 ZJH 有导出在途

    // ---- 用例口（与用户看到 / 点到的同一份）----
    QComboBox* periodCombo() const { return m_pPeriod; }    // 20261109 ZJH 时间段
    QComboBox* shiftCombo() const { return m_pShift; }      // 20261109 ZJH 班次
    QComboBox* recipeCombo() const { return m_pRecipe; }    // 20261109 ZJH 配方
    QComboBox* stationCombo() const { return m_pStation; }  // 20261109 ZJH 工位
    QComboBox* itemCombo() const { return m_pItem; }        // 20261109 ZJH 统计项
    QDateTimeEdit* fromEdit() const { return m_pFrom; }     // 20261109 ZJH 自定义：起
    QDateTimeEdit* toEdit() const { return m_pTo; }         // 20261109 ZJH 自定义：止
    QPushButton* backButton() const { return m_pBtnBack; }  // 20261109 ZJH 「返回」
    QPushButton* undoButton() const { return m_pBtnUndo; }  // 20261109 ZJH 「撤销」
    QPushButton* redoButton() const { return m_pBtnRedo; }  // 20261109 ZJH 「重做」
    QPushButton* exportButton() const { return m_pBtnExport; }   // 20261109 ZJH P4：「导出 CSV…」
    int rowCount() const;                                   // 20261109 ZJH 汇总表行数
    QString cellText(int nRow, Column eCol) const;          // 20261109 ZJH 某格的字（越界 = 空）
    QColor rowColor(int nRow) const;                        // 20261109 ZJH 这一行的字色（跟主题的缺省 = 无效色）
    void selectRow(int nRow);                               // 20261109 ZJH 选中这一行（图跟着换）
    int selectedRow() const;                                // 20261109 ZJH 选中的行（没有 = -1）
    QString noteText() const;                               // 20261109 ZJH 提示行（读库中 / 出错 / 截断 / 没有件 / 未填规格 / 从几点起才有数据；没有 = 空）
    QString queryText() const;                              // 20261109 ZJH 说明行（工位 · 配方 · 时间段 · 班次 · 几件）
    bool loading() const { return m_bLoading; }             // 20261109 ZJH 有查询在途
    bool idle() const;                                      // 20261109 ZJH 没有在途查询、后台没有活（用例等它；20261109 ZJH P4：也没有在途导出）
    CpkFetchRequest lastRequest() const { return m_query.req; }   // 20261109 ZJH 上一次发出去的读库请求（用例核时刻段、配方、工位）
    int lastShiftFilter() const { return m_query.nShift; }        // 20261109 ZJH 上一次查询读回来后按哪一班留（-1 = 不筛）
    int fetchCount() const { return m_nFetches; }                 // 20261109 ZJH 发过几次读库（用例核「只改规格不重查」）
    QVector<double> valuesOf(const QString& strId) const;         // 20261109 ZJH 某条统计项这一段的值（件的先后；用例对纯函数）
    CpkHistogramView* histogramView() const { return m_pHist; }   // 20261109 ZJH 直方图
    SpcChart* individualChart() const { return m_pIChart; }       // 20261109 ZJH 单值图
    SpcChart* movingRangeChart() const { return m_pMrChart; }     // 20261109 ZJH 移动极差图

signals:
    void backRequested();                              // 20261109 ZJH 点了「返回」
    void undoRequested(bool bUndo);                    // 20261109 ZJH 点了「撤销」（真）/「重做」（假）：宿主走顶栏同一条路
    void stationChanged(const QString& strStation);    // 20261109 ZJH 筛选里的工位换了（宿主按权限给设置块设只读）

private:
    void requery();                                    // 20261109 ZJH 按此刻的筛选查一次（作废在途的那一次）
    void onFetched(quint64 nGen, const CpkStatsQuery& q, const QVector<vision::CpkItem>& vecItems, const CpkFetchResult& res);   // 20261109 ZJH 查回来（界面线程）
    void recompute();                                  // 20261109 ZJH 按此刻的件与规格重算汇总表、提示行、图
    void showSelected();                               // 20261109 ZJH 选中那一行的直方图与单值 / 移动极差图
    void refillStations();                             // 20261109 ZJH 工位下拉按方案重列（选回原来的）
    void refillItems();                                // 20261109 ZJH 统计项下拉按工位重列（选回原来的）
    void refillShifts();                               // 20261109 ZJH 班次下拉按班次表重列（选回原来的）
    void refillRecipes();                              // 20261109 ZJH 配方下拉：全部 + 读到过的 + 当前配方（选回原来的）
    void syncPeriodWidgets();                          // 20261109 ZJH 自定义时露起止框、本班时班次下拉锁在此刻那一班
    CpkStatsFilter filter() const;                     // 20261109 ZJH 此刻左栏的筛选
    QVector<vision::CpkItem> stationItems() const;     // 20261109 ZJH 此刻工位的统计项（方案里现读）
    QString itemsSignature() const;                    // 20261109 ZJH 此刻工位统计项的取值签名（种类 + 节点 + 键：变了才重查）
    qint64 nowMs() const;                              // 20261109 ZJH 墙钟毫秒（假钟 / 系统钟）
    // ---- 20261109 ZJH P4 导出 ----
    void onExportClicked();                            // 20261109 ZJH 点「导出 CSV…」：取快照 → 另存框 → 开导
    bool startExport(const CpkExportData& snap, const QString& strSummaryPath);   // 20261109 ZJH 在导出线程上写两份（快照按值带进去）
    // 20261109 ZJH 导出收尾（界面线程）：放开按钮、提示行说导了几件与两份路径 / 没成的原因
    void finishExport(bool bOk, const QString& strSummary, const QString& strDetail, int nParts, const QString& strWhy);
    void syncExportButton();                           // 20261109 ZJH 按此刻的状态摆按钮（可点 / 置灰 + 悬停说原因）
    void refreshNote();                                // 20261109 ZJH 提示行 = 数据那几句（recompute 记下）+ 导出那一句

    vision::Solution& m_sol;                    // 20261109 ZJH 方案（组合根那一份）
    CpkFetchFn m_fnFetch;                       // 20261109 ZJH 读库函数（空 = 库没开）
    CpkShiftTable m_shifts = cpkDefaultShifts();   // 20261109 ZJH 班次表
    std::function<qint64()> m_fnClock;          // 20261109 ZJH 假钟（空 = 系统钟）
    bool m_bFilling = false;                    // 20261109 ZJH 正在重列下拉（此间的改动信号不当成用户换筛选）
    QStringList m_lstRecipesSeen;               // 20261109 ZJH 读到过的配方名（配方下拉的候选；跨查询累积）
    // ---- 查询 ----
    quint64 m_nGen = 0;                          // 20261109 ZJH 查询代号（回来的代号对不上 = 作废）
    std::shared_ptr<std::atomic_bool> m_pCancel; // 20261109 ZJH 在途那一次的取消标志（换筛选置位：读库函数逐行看它）
    bool m_bLoading = false;                     // 20261109 ZJH 有查询在途
    int m_nFetches = 0;                          // 20261109 ZJH 发过几次读库
    CpkStatsQuery m_query;                       // 20261109 ZJH 上一次发出去的查询
    QString m_strItemsSig;                       // 20261109 ZJH 上一次查询时工位统计项的取值签名
    QVector<vision::CpkItem> m_vecItems;         // 20261109 ZJH 上一次查询的统计项（读回来的值与它平行）
    QVector<CpkPart> m_vecParts;                 // 20261109 ZJH 读回来（按班次筛过）的件，时间升序
    CpkFetchResult m_res;                        // 20261109 ZJH 读回来的结果（出错原因、截断标志）
    bool m_bHasResult = false;                   // 20261109 ZJH 至少回来过一次
    QVector<vision::CpkItem> m_vecRowItems;      // 20261109 ZJH 汇总表各行的统计项（与行平行）
    QVector<vision::CpkSpec> m_vecRowSpecs;      // 20261109 ZJH P4：汇总表各行的规格（与行平行；导出原样拷）
    QVector<CpkResult> m_vecRowResults;          // 20261109 ZJH P4：汇总表各行那一次 computeCpk 的结果（导出原样拷：表上的数与文件里的数同源）
    QString m_strDataNote;                       // 20261109 ZJH P4：提示行里数据那几句（recompute 算好记下）
    // ---- 20261109 ZJH P4 导出 ----
    bool m_bExporting = false;                   // 20261109 ZJH 有导出在途
    QString m_strExportNote;                     // 20261109 ZJH 提示行里导出那一句（正在导出 / 已导出 / 没成；换筛选重查时清掉，在导时留着）
    QString m_strExportDir;                      // 20261109 ZJH 上一次导出的目录（另存框从这里开；本次运行内记着）
    // ---- 部件 ----
    QPushButton* m_pBtnBack = nullptr;    // 20261109 ZJH 「返回」
    QPushButton* m_pBtnExport = nullptr;  // 20261109 ZJH P4：「导出 CSV…」
    QPushButton* m_pBtnUndo = nullptr;    // 20261109 ZJH 「撤销」（生产态才露）
    QPushButton* m_pBtnRedo = nullptr;    // 20261109 ZJH 「重做」（同上）
    QComboBox* m_pPeriod = nullptr;       // 20261109 ZJH 时间段
    QDateTimeEdit* m_pFrom = nullptr;     // 20261109 ZJH 自定义：起
    QDateTimeEdit* m_pTo = nullptr;       // 20261109 ZJH 自定义：止
    QWidget* m_pCustomRow = nullptr;      // 20261109 ZJH 自定义起止那一块（自定义时才露）
    QComboBox* m_pShift = nullptr;        // 20261109 ZJH 班次
    QComboBox* m_pRecipe = nullptr;       // 20261109 ZJH 配方
    QComboBox* m_pStation = nullptr;      // 20261109 ZJH 工位
    QComboBox* m_pItem = nullptr;         // 20261109 ZJH 统计项
    QLabel* m_pQuery = nullptr;           // 20261109 ZJH 说明行（查的是什么、几件）
    QLabel* m_pNote = nullptr;            // 20261109 ZJH 提示行（读库中 / 出错 / 截断 / 没有件……）
    QStackedWidget* m_pTableStack = nullptr;   // 20261109 ZJH 表 / 空状态
    QTableWidget* m_pTable = nullptr;     // 20261109 ZJH 汇总表
    EmptyState* m_pEmpty = nullptr;       // 20261109 ZJH 空状态（这个工位还没有统计项）
    CpkHistogramView* m_pHist = nullptr;  // 20261109 ZJH 直方图
    SpcChart* m_pIChart = nullptr;        // 20261109 ZJH 单值图
    SpcChart* m_pMrChart = nullptr;       // 20261109 ZJH 移动极差图
    CpkSettingsPanel* m_pSettings = nullptr;   // 20261109 ZJH CPK 设置（第三个实例）
    // 20261109 ZJH P4：导出线程（第一次导出才起；与读库线程分开：写 20 万件时换筛选照样能查）。同下面那条：放在最后、比部件先析构
    std::unique_ptr<BackgroundIo> m_pExportIo;
    std::unique_ptr<BackgroundIo> m_pIo;  // 20261109 ZJH 后台读库线程（最后声明 = 最先析构：收尾不再碰上面的成员）
};

}   // namespace quartz::ui
