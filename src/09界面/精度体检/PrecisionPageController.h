#pragma once
// ============================================================================
// 20261012 ZJH Q6-T7 精度体检页的控制器（设计 docs/superpowers/specs/2026-10-12-quartz-q6-precision-check-design.md §0.6）。
// 决策全在这里，页面（PrecisionCheckPage）只摆、只转发——照模板制作页（TemplatePageController / TemplatePage）的分法：
//   · 工位与对象：检测工位一个对象；装配工位每个拍照位置一个对象（走位三步对装配工位、借它的中枢，用选中的位置看 Mark）；
//   · 阈值与参数按工位存 <资产目录>/precision.json（阈值键在顶层，参数在 "params" 下）；改了就存（不要「应用」按钮）；
//   · 结果按「对象 + 步」记最新一次；报告取当前工位的全部结果；
//   · 跑：单步、「一键测纯视觉项」（1 / 2 / 3 / 5 里适用的，当前工位的全部对象）、A 面「金标巡检」（第 1 步 × 全部位置，结论交回看板）；
//   · 设为金样（第 1 步）：取一帧、量指标、存金样——在作业线程上做，完了回界面线程；
//   · 第 9 步手工录入、导出报告（Markdown + CSV）都记审计。
// 线程：全部在界面线程；跑的事交给 PrecisionCheckJob（钩子在作业线程上调）
// ============================================================================
#include "GoldenSample.h"        // 20261012 ZJH vision::precision::GoldenRoi
#include "PrecisionCheckJob.h"   // 20261012 ZJH PrecisionTarget / Hooks / Params / Job

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>

namespace quartz::ui {

// 20261012 ZJH 体检页里的一个工位
struct PrecisionStationEntry {
    QString strName;                                                                              // 20261012 ZJH 工位名
    vision::precision::PrecisionStationKind eKind = vision::precision::PrecisionStationKind::Inspection;   // 20261012 ZJH 装配 / 检测
    QVector<PrecisionTarget> vecTargets;                                                          // 20261012 ZJH 对象：检测 1 个；装配每个位置 1 个
    QString strNote;                                                                              // 20261012 ZJH 提醒（IO 触发的工位：体检要停线做）；空 = 没有
};

// 20261012 ZJH 页面要的外部服务（组合根注入）
struct PrecisionPageHooks {
    std::function<QVector<PrecisionStationEntry>()> fnStations;                       // 20261012 ZJH 列工位（页面露面、方案换了时现取）
    std::function<QString(const QString& strStation)> fnAssetsDir;                    // 20261012 ZJH 工位的资产目录（precision.json 在这；空 = 方案没保存过）
    std::function<QString()> fnReportsDir;                                            // 20261012 ZJH 报告缺省目录
    std::function<QString()> fnOperator;                                              // 20261012 ZJH 当前操作人
    // 20261012 ZJH 评审 B-I5：记审计（改前 / 改后两栏；不是改动的事改前给空、改后写明细）
    std::function<void(const QString& strWhat, const QString& strBefore, const QString& strAfter)> fnAudit;
    std::function<void()> fnBeforeRun;                                                // 20261012 ZJH 开跑前（界面线程）：组合根拍运行器 / 中枢的快照
    // 20261012 ZJH 评审 B-M13：读方案的三个——只在界面线程调。控制器开跑前逐个算好、换成查表填进作业钩子（作业线程不碰方案）
    std::function<vision::precision::PrecisionContext(const PrecisionTarget& t)> fnContext;   // 20261012 ZJH 工位情况（适用性）；空 = 不判
    std::function<QStringList(const QString& strStation)> fnResidualKeys;                      // 20261012 ZJH 第 3 步要读的残差键
    std::function<QString(const QString& strStation)> fnGoldenDir;                             // 20261012 ZJH 金样目录（空串 = 不知道放哪）
    PrecisionHooks job;                                                               // 20261012 ZJH 作业钩子（取帧、诊断运行、走位……；作业线程上调）
};

// 20261012 ZJH 参数 ↔ JSON（precision.json 的 "params"；缺键取缺省）
QJsonObject precisionParamsToJson(const PrecisionParams& p);
PrecisionParams precisionParamsFromJson(const QJsonObject& o);  // 20261031 ZJH JSON 还原成参数：缺键或类型不对的取缺省

// 20261031 ZJH 精度体检页的控制器：工位与对象、阈值与参数、开跑与中止、金样、手工录入与导出报告，全在界面线程
class PrecisionPageController : public QObject {
    Q_OBJECT
public:
    explicit PrecisionPageController(QObject* pParent = nullptr);  // 20261031 ZJH 构造：建好作业对象（子对象）
    ~PrecisionPageController() override;  // 20261031 ZJH 析构：作业随子对象析构中止并收尾
    void setHooks(PrecisionPageHooks hooks);                       // 20261031 ZJH 组合根注入外部服务
    const PrecisionPageHooks& hooks() const { return m_hooks; }    // 20261031 ZJH 注入的外部服务（只读）

    // ---- 工位与对象 ----
    void refreshStations();                                                // 20261012 ZJH 重列工位（尽量保持当前选择）
    const QVector<PrecisionStationEntry>& stations() const { return m_vecStations; }  // 20261031 ZJH 当前工位表
    bool selectStation(const QString& strName);                            // 20261012 ZJH 选工位（读它的 precision.json）；不存在返回假
    QString currentStation() const { return m_strStation; }                // 20261031 ZJH 当前工位名
    const PrecisionStationEntry* currentEntry() const;                     // 20261012 ZJH 当前工位（没有 = 空）
    bool selectTarget(int nIndex);                                         // 20261012 ZJH 选对象（越界返回假）
    int currentTargetIndex() const { return m_nTarget; }                   // 20261031 ZJH 当前对象下标
    const PrecisionTarget* currentTarget() const;                          // 20261012 ZJH 当前对象（没有 = 空）

    // ---- 适用性与结果（当前对象）----
    bool applicable(vision::precision::PrecisionStep eStep, QString* pWhy) const;
    bool handEyeWalks() const;   // 20261013 ZJH Q9b 评审 B-M5：当前对象的第 6 步走不走位（不走 = 读残差；不知道工位情况按不走）
    const vision::precision::PrecisionResult* resultOf(vision::precision::PrecisionStep eStep) const;  // 20261031 ZJH 当前对象这一步的最新结果（没测过为空）
    const vision::precision::PrecisionResult* resultFor(const PrecisionTarget& t, vision::precision::PrecisionStep eStep) const;  // 20261031 ZJH 指定对象这一步的最新结果（没测过为空）

    // ---- 阈值与参数（当前工位；改了就存）----
    const vision::precision::PrecisionThresholds& thresholds() const { return m_thr; }
    bool setThresholds(const vision::precision::PrecisionThresholds& t, QString* pErr);  // 20261031 ZJH 改阈值：都要大于 0，生效后存盘并记审计，没变不存
    const PrecisionParams& params() const { return m_params; }  // 20261031 ZJH 当前工位的参数
    bool setParams(const PrecisionParams& p, QString* pErr);    // 20261031 ZJH 改参数：生效后存盘并记审计，没变不存

    // ---- 跑 ----
    bool busy() const;
    bool runStep(vision::precision::PrecisionStep eStep, QString* pErr);   // 20261012 ZJH 当前对象测这一步
    bool runPureVision(QString* pErr);                                     // 20261012 ZJH 当前工位全部对象的 1 / 2 / 3 / 5（适用的）
    // 20261012 ZJH A 面金标巡检：这个工位全部对象跑第 1 步，结论一句话交回（界面线程）。
    // 20261012 ZJH 评审 B-I1：用被巡检工位自己的阈值（读它的 precision.json），不动页面当前选中的工位与阈值
    using PatrolDoneFn = std::function<void(const QString& strSummary, bool bAllPass)>;
    bool runGoldenPatrol(const QString& strStation, PatrolDoneFn fnDone, QString* pErr);  // 20261031 ZJH 开跑金标巡检，做完在界面线程回调结论
    // 20261019 ZJH Q14b 评审 B-D1 / A-S1：生产中（线在跑）巡哪个工位、巡不巡得了——画面里的绑定巡检按钮用。
    // 现取工位表（接了钩子问钩子，没接用页面的表；页面的表只在体检页露面时刷，开机没进过第 4 页时是空的、换型后是旧的），不动页面的表与选择。
    // strStation 空 = 第一个能巡的。能巡 = 有对象，且不是带停线提醒的检测工位（IO / 软触发 / 硬触发同步、共用相机：线在跑时巡检会
    // 吞掉或串掉生产帧，体检页提醒「先停线再测」；装配工位借中枢，同看板）。返回那个工位的条目；巡不了返回空条目、*pWhy 写原因
    PrecisionStationEntry productionPatrolEntry(const QString& strStation, QString* pWhy) const;
    void abort();                                                          // 20261012 ZJH 中止（走位步照样回起点、还中枢）
    // 20261012 ZJH 评审 B-I3：这一次在跑的是谁发起的。离开调机态（闲置降权、换人、方案上锁强退）、没了「做标定」权限时
    // 只中止 B 面页面发起的；A 面巡检在生产态本来就合法，看板上有自己的「中止巡检」
    bool runningFromPage() const;                                          // 20261012 ZJH 在跑、且是页面发起的（单步 / 一键测 / 设金样）
    bool patrolRunning() const;                                            // 20261012 ZJH 在跑、且是 A 面巡检
    void abortPageRuns(const QString& strWhy);                             // 20261012 ZJH 页面发起的在跑就中止，状态行说原因
    void abortPatrol();                                                    // 20261012 ZJH A 面巡检在跑就中止
    void abortAndWait();                                                   // 20261012 ZJH 中止并等作业线程收尾（重装 / 停机前的拆工位钩子用）
    bool setGolden(const vision::precision::GoldenRoi& roi, QString* pErr);   // 20261012 ZJH 当前对象取一帧设为金样（异步，完了发 message / changed）
    bool hasGolden() const;                                                // 20261012 ZJH 当前对象有没有金样
    void enterManual(double dJumpUm, const QString& strNote);              // 20261012 ZJH 第 9 步手工录入（当前对象）

    // ---- 报告 ----
    vision::precision::PrecisionSession session() const;                  // 20261012 ZJH 当前工位的结果（按对象、步号排）
    QString defaultReportDir() const;  // 20261031 ZJH 报告缺省目录（组合根给，没接为空）
    bool exportReport(const QString& strDir, QStringList* pFiles, QString* pErr);   // 20261012 ZJH 写 <工位>_<时刻>.md / .csv，记审计

signals:
    void changed();                                      // 20261012 ZJH 工位 / 对象 / 结果 / 阈值变了（页面重刷）
    void message(const QString& strText, int nLevel);    // 20261012 ZJH 提示（0 信息、1 警告、2 错误）
    void busyChanged(bool bBusy);                        // 20261012 ZJH 开跑 / 跑完

private:
    enum class RunOrigin { Page, Patrol };   // 20261012 ZJH 评审 B-I3：谁发起的
    QString keyOf(const PrecisionTarget& t, vision::precision::PrecisionStep eStep) const;   // 20261012 ZJH 结果表的键
    QString configFile(const QString& strStation) const;                                      // 20261012 ZJH <资产目录>/precision.json（空 = 没地方存）
    // 20261012 ZJH 评审 B-I1：读某个工位的阈值（与参数；pParams 空 = 不要），不动当前工位的。坏文件照缺省、*pWarn 说原因
    void readStationConfig(const QString& strStation, vision::precision::PrecisionThresholds* pThr, PrecisionParams* pParams, QString* pWarn) const;
    void loadStationConfig();                                                                  // 20261012 ZJH 读当前工位的阈值与参数
    bool saveStationConfig(QString* pErr);                                                     // 20261012 ZJH 存
    // 20261031 ZJH 开跑一批任务：先在界面线程算好读方案的几张表，再交作业线程，跑完调 fnAfter
    bool startTasks(const QVector<PrecisionTask>& vecTasks, const vision::precision::PrecisionThresholds& thr, RunOrigin eOrigin,
                    std::function<void(bool bAborted)> fnAfter, QString* pErr);
    void storeResult(const PrecisionTarget& t, const vision::precision::PrecisionResult& r);   // 20261031 ZJH 记下一条结果：同一对象同一步只留最新一次

    PrecisionPageHooks m_hooks;                         // 20261012 ZJH 外部服务
    QVector<PrecisionStationEntry> m_vecStations;       // 20261012 ZJH 工位表
    QString m_strStation;                               // 20261012 ZJH 当前工位
    int m_nTarget = 0;                                  // 20261012 ZJH 当前对象下标
    vision::precision::PrecisionThresholds m_thr;       // 20261012 ZJH 当前工位的阈值
    PrecisionParams m_params;                           // 20261012 ZJH 当前工位的参数
    QHash<QString, vision::precision::PrecisionResult> m_mapResults;   // 20261012 ZJH 「工位 · 位置工位 · 步号」→ 最新结果（20261012 ZJH 评审 B-M2：按位置工位名，不按下标）
    QHash<QString, QString> m_hashAssetsDir;            // 20261012 ZJH 评审 B-M2：上次列工位时各工位的资产目录（变了 = 换了方案：旧结果清掉、阈值重读）
    RunOrigin m_eOrigin = RunOrigin::Page;              // 20261012 ZJH 评审 B-I3：这一次在跑的是谁发起的
    PrecisionCheckJob* m_pJob = nullptr;                // 20261012 ZJH 作业（子对象）
    QVector<PrecisionTarget> m_vecRunTargets;           // 20261012 ZJH 这一次在跑的任务对应的对象（与任务同序）
    bool m_bBusy = false;                               // 20261012 ZJH 在跑（含设金样）
};

}   // 20261012 ZJH namespace quartz::ui
