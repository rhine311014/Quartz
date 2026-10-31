#pragma once
// ============================================================================
// 20261011 ZJH Q3-T5 装配看板（内建面板 asmBoard「装配看板」；设计 docs/superpowers/specs/2026-10-11-quartz-q3-a-face-design.md §2.1）。
// 生产态右栏，自上而下：运行（单次触发、金标巡检 / 精度体检（20261012 ZJH Q6-T7 接上：巡检就地出结论、体检跳 B 面第四页）、品种下拉）、本节拍判定、世界引导量、运动输出、
// 当前品种的模板、贴合残差散点（最近 50 件、±20 µm 门限框）、最近触发（双击跳 B 面看工步）。文字与算术都在 AsmDashboardRows（纯函数）。
// 上屏时每 200 ms 取一次 fnStatus（同阶段板），追踪改动计数变了再取 fnTrace；模板行每 5 s 或宿主说「模板改了」时重算；下屏停。
// 20261015 ZJH Q12c-T3：模板行来自模板状态服务（setTemplateService，与模板状态面板共用一份），界面线程不读盘——定时器与上屏只向服务要一份，
// 换工位先按服务手上那份过滤（立刻有），服务后台读完发 rowsReady 再重涂；换品种作废在读的那次。原来的同步来源（setTemplateRowsFn）已删。
// 20261015 ZJH Q12c 评审 A-M9：服务说读得慢（readSlow）时模板行照摆、上方写明「版本库读了多久还没回来」，新的一份到了再收起
// 整块装在滚动区里（内容再长也不撑窗口）；运行时文字一律会让路的 chip 或折行。
// ============================================================================
#include "AssemblyHooks.h"     // 组合根的钩子与状态快照
#include "TemplateStatus.h"    // TemplateStatusRow（当前品种的模板）

#include <QHash>
#include <QPair>
#include <QPointer>
#include <QVector>
#include <QWidget>
#include <functional>

class QComboBox;  // 20261031 ZJH 前向声明：品种下拉
class QGridLayout;  // 20261031 ZJH 前向声明：引导量与运动输出两张小表
class QLabel;       // 20261031 ZJH 前向声明：标签
class QPushButton;  // 20261031 ZJH 前向声明：按钮
class QTimer;       // 20261031 ZJH 前向声明：取状态、重算模板、提示自清三只定时器
class QTreeWidget;  // 20261031 ZJH 前向声明：模板行与最近触发两张列表
class QVBoxLayout;  // 20261031 ZJH 前向声明：竖排

namespace quartz::ui {

class ElidedChip;              // 会让路的 chip
class AsmResidualScatter;      // 贴合残差散点（本文件自画）
class TemplateStatusService;   // 20261015 ZJH Q12c-T3 模板状态服务（后台读版本库）

// 20261031 ZJH 生产态右栏的装配看板：运行、本节拍判定、引导量、运动输出、模板、贴合残差、最近触发
class AsmDashboard : public QWidget {
    Q_OBJECT
public:
    explicit AsmDashboard(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：搭各段，缺省摆成没有装配工位
    void setHooks(AssemblyHooks hooks);   // 20261011 ZJH 组合根的钩子（为空的功能如实说「没接上」）
    using StreakFn = std::function<int(const QString& strStation, const QString& strNode)>;   // 连续定位失败件数
    // 20261015 ZJH Q12c-T3：接上模板状态服务（宿主建、与模板状态面板共用）。只向它要、按本工位过滤它交来的那份；空 = 写「没接上」
    void setTemplateService(TemplateStatusService* pService);
    void setStreakFn(StreakFn fn);  // 20261031 ZJH 接上连续失败数来源（模板行要显示连续没找到几件）
    // 20261011 ZJH 看哪个装配工位（宿主按左栏选中算好给）；空 = 方案里没有装配工位（整块写明）
    void setStation(const QString& strStation, const assembly::AssemblyDef& def);
    QString station() const { return m_strStation; }  // 20261031 ZJH 现在看的装配工位（空 = 没有）
    void refreshNow();          // 20261011 ZJH 立刻取一次状态（上屏时每 200 ms 自己取）
    void refreshTemplates();    // 20261011 ZJH 立刻重算模板行（上屏时每 5 s；模板改了宿主调）
    void noteStreaksChanged();  // 20261011 ZJH 连续失败数变了：只重涂模板行（不读盘）

    // ---- 20261011 ZJH 用例读 / 按（与用户点控件同一条路）----
    QString verdictHead() const;      // 判定大字
    QString verdictDetail() const;    // 动作 · 来源 · 请求号
    QString verdictReason() const;    // NG 原因
    QStringList guidanceTexts() const;   // 「ΔX 0.0123 mm」…
    QString guidanceTitle() const;       // 20261013 ZJH Q9c 评审 B-M4：引导量那一段的标题（按模板）
    QString shotText() const;            // 20261013 ZJH Q10a-T6 「拍照」一行（最近一次拍照的节拍）
    QStringList motionTexts() const;     // 「X 10.0000 mm +1.0000 mm」…
    QString motionNote() const;          // 运动输出脚注
    QStringList templateTexts() const;   // 当前品种的模板行
    QString templateHintText() const;    // 20261015 ZJH Q12c-T3 模板段的说明（「读取中…」「没接上…」；摆着表时为空）
    int residualPointCount() const;      // 散点上的点数
    QString residualText() const;        // 残差摘要
    QString ewmaText() const;            // 20261012 ZJH Q7-T5 EWMA 偏置一行
    bool biasMarkerShown() const;        // 20261012 ZJH Q7-T5 散点上画着「不扣 B」的十字
    align::Pose biasMarkerPose() const;  // 20261012 ZJH Q7 评审 B-T3：交给散点的十字位置（残差口径，钉边前）
    bool biasMarkerPinned() const;       // 20261012 ZJH Q7 评审 B-I1：十字出了量程、钉在边上
    QStringList recentTexts() const;     // 最近触发的行
    quint64 recentRunSeq(int nRow) const;   // 第 nRow 行（0 = 最新）的轮次号；越界 0
    bool activateRecent(int nRow);       // 与双击同一条路；越界返回假
    bool singleTriggerEnabled() const;   // 20261031 ZJH 单次触发亮不亮（用例读）
    QString singleTriggerTip() const;    // 20261031 ZJH 单次触发的悬停说明（用例读）
    bool clickSingleTrigger();           // 按钮灰着返回假
    bool goldenEnabled() const;          // 20261031 ZJH 金标巡检亮不亮（用例读）
    QString goldenTip() const;           // 20261031 ZJH 金标巡检的悬停说明（用例读）
    bool diagEnabled() const;            // 20261031 ZJH 精度体检亮不亮（用例读）
    QString diagTip() const;             // 20261031 ZJH 精度体检的悬停说明（用例读）
    bool clickGolden();                  // 20261012 ZJH Q6-T7：与点「金标巡检」同一条路；灰着返回假
    bool clickDiag();                    // 20261012 ZJH Q6-T7：与点「精度体检」同一条路；灰着返回假
    // 20261012 ZJH Q6-T7：金标巡检的结论（宿主跑完交回；一直留着，直到这个工位的下一次巡检）。
    // 20261012 ZJH 评审 B-M9：按工位记——看板换到别的装配工位时显示那个工位的上一次结论（没巡检过就空）
    void showGoldenResult(const QString& strStation, const QString& strText, bool bPass);
    // 20261019 ZJH Q14b 评审 A-M5：宿主没接这次巡检（精度体检在跑别的：画面里的绑定巡检按钮、页面上的单步）——
    // 不记结论：按钮回「金标巡检」、结论回到点之前（这个工位上一次的，没有就空）；不是在等的那个工位就什么都不做
    void cancelGoldenRequest(const QString& strStation);
    QString goldenResultText() const;    // 20261031 ZJH 金标巡检的结论（用例读）
    QString goldenButtonText() const;    // 20261012 ZJH 评审 B-I3：「金标巡检」/ 巡检中「中止巡检」
    QString stateText() const;           // 20261012 ZJH 评审 B-I3：状态词（空闲 / 忙 / 「精度体检占用」……）
    QString hintText() const;            // 运行段下面那一行提示

signals:
    // 20261011 ZJH 双击最近触发一行：宿主切调机态、选中这个装配工位、工步追踪选中这一轮
    void traceJumpRequested(const QString& strStation, quint64 nRunSeq);
    // 20261011 ZJH 双击模板一行：对这个工位「改模板」并选中这一条（Q3-T6 接）
    void templateEditRequested(const QString& strStation, const QString& strNode);
    // 20261012 ZJH Q6-T7：点了「金标巡检」：宿主对这个装配工位全部位置跑第 1 步，结论经 showGoldenResult 交回（不跳页）
    void goldenPatrolRequested(const QString& strStation);
    // 20261012 ZJH 评审 B-I3：巡检在跑时再点那颗按钮（「中止巡检」）：宿主中止巡检（当前这一拍做完就停、还中枢）
    void goldenPatrolAbortRequested(const QString& strStation);
    // 20261012 ZJH Q6-T7：点了「精度体检」：宿主切调机态第四页并选中这个装配工位
    void precisionRequested(const QString& strStation);

protected:
    void showEvent(QShowEvent* pEvent) override;   // 20261011 ZJH 上屏：立刻取一次并开始定时
    void hideEvent(QHideEvent* pEvent) override;   // 20261011 ZJH 下屏：停定时

private:
    void buildUi();                                // 20261011 ZJH 建各段
    void applyStatus(const AsmStatusView& v);      // 20261011 ZJH 摆一次状态
    void applyTrace(const QVector<assembly::AsmTraceEntry>& vecTrace);   // 20261011 ZJH 最近触发
    void repaintTemplates();                       // 20261011 ZJH 模板行按缓存与连续失败数重写
    void pullTemplateRows();                       // 20261015 ZJH Q12c-T3 从服务手上那份取本工位那一组，重涂
    void onTemplateServiceRows();                  // 20261015 ZJH Q12c-T3 服务交来新的一份：上着屏才取
    void onSingleTrigger();                        // 20261011 ZJH 按了单次触发
    void onProductActivated(int nIndex);           // 20261011 ZJH 品种下拉选了一项
    void setHint(const QString& strText, bool bError);   // 20261011 ZJH 运行段下面一行提示（5 秒后清）

    AssemblyHooks m_hooks;                    // 20261011 ZJH 钩子
    QPointer<TemplateStatusService> m_pTplService;   // 20261015 ZJH Q12c-T3 模板状态服务（宿主持有；QPointer：宿主先删了也不悬空）
    StreakFn m_fnStreak;                      // 20261011 ZJH 连续失败数来源
    QString m_strStation;                     // 20261011 ZJH 看的装配工位（空 = 没有）
    assembly::AssemblyDef m_def;              // 20261011 ZJH 它的定义
    QString m_strDefSig;                      // 20261011 ZJH 定义签名（没变不重摆）
    quint64 m_nTraceRev = ~0ULL;              // 20261011 ZJH 上次取追踪时的改动计数（~0 = 还没取过）
    QVector<TemplateStatusRow> m_vecTplRows;  // 20261011 ZJH 这个装配工位那一组的模板行（缓存）
    QVector<quint64> m_vecRecentSeq;          // 20261011 ZJH 最近触发各行的轮次号（与表行一一对应）
    bool m_bBusy = false;                     // 20261011 ZJH 最近一次状态：忙
    bool m_bSyncing = false;                  // 20261011 ZJH 程序化改下拉（不当成用户选）

    // ---- 20261011 ZJH 部件 ----
    ElidedChip* m_pTitle = nullptr;           // 「装配看板 · 装配1」
    ElidedChip* m_pState = nullptr;           // 空闲 / 忙 / 产线停着 / 没装配
    QWidget* m_pBody = nullptr;               // 有装配工位时的整块（没有时藏起，换成说明）
    QLabel* m_pNone = nullptr;                // 「方案里没有装配工位」
    QPushButton* m_pBtnSingle = nullptr;      // 单次触发
    QPushButton* m_pBtnGolden = nullptr;      // 金标巡检（Q6）
    QPushButton* m_pBtnDiag = nullptr;        // 精度体检（Q6）
    QLabel* m_pGoldenResult = nullptr;        // 20261012 ZJH Q6-T7：金标巡检的结论（折行；一直留着）
    QLabel* m_pShot = nullptr;                // 20261013 ZJH Q10a-T6 「拍照」一行（最近一次拍照的台数、最慢出帧、偏差；折行）
    bool m_bPatrolling = false;               // 20261012 ZJH Q6-T7：巡检在跑（等结论；20261012 ZJH 评审 B-I3：按钮变「中止巡检」）
    QString m_strPatrolStation;               // 20261012 ZJH 评审 B-I3：在巡检的是哪个装配工位
    QHash<QString, QPair<QString, bool>> m_hashGolden;   // 20261012 ZJH 评审 B-M9：各装配工位上一次巡检的结论与通过与否
    QComboBox* m_pProduct = nullptr;          // 品种
    QLabel* m_pHint = nullptr;                // 运行段提示（折行）
    QLabel* m_pVerdictHead = nullptr;         // 判定大字
    ElidedChip* m_pVerdictDetail = nullptr;   // 动作 · 来源 · 请求号
    QLabel* m_pVerdictReason = nullptr;       // NG 原因（折行）
    QLabel* m_pGuideTitle = nullptr;          // 20261013 ZJH Q9c 评审 B-M4：引导量那一段的标题（按模板换）
    QVector<QLabel*> m_vecGuideVal;           // 引导量三格的值
    QVector<QLabel*> m_vecGuideName;          // 引导量三格的名
    QGridLayout* m_pMotionGrid = nullptr;     // 运动输出表
    QVector<QLabel*> m_vecMotion;             // 运动输出的格（每行三格：轴 / 目标 / 增量）
    QLabel* m_pMotionNote = nullptr;          // 运动输出脚注（折行）
    QTreeWidget* m_pTplTree = nullptr;        // 当前品种的模板（条目 / 版本与状态；双击 = 改模板）
    QLabel* m_pTplHint = nullptr;             // 模板段没有行 / 没接上时的说明
    AsmResidualScatter* m_pScatter = nullptr;  // 贴合残差散点
    QLabel* m_pResidualText = nullptr;        // 残差摘要（折行）
    QLabel* m_pEwma = nullptr;                // 20261012 ZJH Q7-T5 EWMA 偏置一行（折行）
    QTreeWidget* m_pRecent = nullptr;         // 最近触发
    QTimer* m_pPoll = nullptr;                // 200 ms 取状态
    QTimer* m_pTplPoll = nullptr;             // 5 s 重算模板行
    QTimer* m_pHintTimer = nullptr;           // 提示自清
};

}  // namespace quartz::ui
