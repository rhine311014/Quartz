#pragma once
// 20261020 ZJH Q15a-T3 通讯插件宿主（设计 docs/superpowers/specs/2026-10-20-quartz-q15a-comm-plugin-host-design.md R1–R11，ADR 0039）：
// 发现与加载（plugins/comm/*.dll，同 IO / 运动插件：清单 runtimeDirs、按文件名排序、同文件不加载两次、绝不卸载、重名后来的拒）；
// 实例表（机器级配置 config/comm_plugins.json：增 / 删 / 改 / 起 / 停 / 状态 / 日志尾巴）；
// 事件扇出（运行时的状态 / 错误、汇集器的结果、配方变化 → 每个运行着的实例一条有界队列）；
// 动作（插件任何线程下 → 排到界面线程交运行时，来源 Plugin、调用者「插件:<实例名>」→ 做完发 ActionDone）；
// 查询快照（状态 / 配方 / 最近 N 条结果，插件任何线程读）；运行着的 control 实例算受控来源（位 0x08）。
// 界面线程上的对象；界面（Q15b）只调它
#include "CommAbi.h"           // 20261020 ZJH 插件的 C 边界
#include "CommPluginModel.h"   // 20261020 ZJH 配置、参数、事件 JSON、队列、仓库
#include "LineResults.h"       // 20261020 ZJH 结果汇集器
#include "LineRuntime.h"       // 20261020 ZJH 产线运行时

#include <QHash>         // 20261020 ZJH 按名字找插件
#include <QObject>       // 20261020 ZJH 信号、排队调用
#include <QPointer>      // 20261020 ZJH 弱引用运行时
#include <QSet>          // 20261020 ZJH 加载过的文件
#include <QString>       // 20261020 ZJH 名字、原因
#include <QStringList>   // 20261020 ZJH 日志尾巴
#include <QVector>       // 20261020 ZJH 插件记录、实例

#include <deque>        // 20261020 ZJH 函数表副本（地址稳定）
#include <functional>   // 20261020 ZJH 配方来源
#include <memory>       // 20261020 ZJH 共享状态

namespace quartz::app {   // 20261020 ZJH 应用层（组合根）命名空间

// 20261020 ZJH 每个通讯插件 DLL 的结论（界面「插件」列表、日志）
struct CommPluginRecord {
    QString strFile;              // 20261020 ZJH DLL 全路径
    QString strName;              // 20261020 ZJH 插件名（name()；加载失败时可能为空）
    QString strAbiVersion;        // 20261020 ZJH ABI 版本「主.次」
    QString strVersion;           // 20261020 ZJH 插件自己的版本（version()）
    QString strDescription;       // 20261020 ZJH 一句话说明
    quint32 nCapabilities = 0;    // 20261020 ZJH 能做什么（监视 / 控制位）
    bool    bLoaded = false;      // 20261020 ZJH 加载成没成
    QString strReason;            // 20261020 ZJH 没加载的原因
};

// 20261020 ZJH 实例的运行状态
enum class CommInstanceState {
    Stopped,   // 20261020 ZJH 停着（没启用、手动停了、还没起）
    Running,   // 20261020 ZJH 运行中
    Failed,    // 20261020 ZJH 起不来 / 插件异常（原因看 strError）
};

// 20261020 ZJH 一个实例此刻的样子（界面列表用）
struct CommInstanceInfo {
    CommInstanceConfig cfg;                                // 20261020 ZJH 配置
    CommInstanceState  eState = CommInstanceState::Stopped;   // 20261020 ZJH 状态
    QString            strError;                           // 20261020 ZJH 出错原因（Failed 时）
    quint32            nGranted = 0;                       // 20261020 ZJH 实际授予的访问等级（运行中有效）
    int                nQueued = 0;                        // 20261020 ZJH 事件在排的个数
    quint64            nDropped = 0;                       // 20261020 ZJH 这一次运行累计丢了几个事件
    bool               bPluginMissing = false;             // 20261020 ZJH 配置里的插件没加载
    bool               bPoisoned = false;                  // 20261020 ZJH 插件在宿主调进去时崩过：这个句柄再不碰（要重启程序）
};

inline constexpr int kCommLogTail = 200;          // 20261020 ZJH 每实例留几条日志
inline constexpr int kCommMaxActionsInFlight = 64;   // 20261020 ZJH Q15a 评审 A-M6：每实例排着还没执行的动作最多几个（再多当场拒）

class CommPluginHost : public QObject {
    Q_OBJECT
public:
    // 20261020 ZJH pRuntime、pHub 借用（组合根保证比宿主活得久；pHub 可空 = 没有结果事件）
    CommPluginHost(vision::LineRuntime* pRuntime, vision::LineResultHub* pHub, QObject* pParent = nullptr);
    ~CommPluginHost() override;   // 20261020 ZJH 停全部实例（同 stopAll）

    // ---- 插件 ----
    // 20261020 ZJH 扫一个目录加载插件（主线程启动时调；可调多次，同文件不加载两次）；返回本次加载成功的个数
    int loadAll(const QString& strDir);
    QVector<CommPluginRecord> plugins() const { return m_vecRecords; }   // 20261020 ZJH 每个 DLL 的结论
    const QuartzCommVTable*   vtableOf(const QString& strName) const;    // 20261020 ZJH 按名字给函数表（宿主拷的副本；没有 = 空）
    // 20261020 ZJH 只给用例：不经 DLL 直接登记一张函数表（同名覆盖；不拷副本）
    void registerVTableForTest(const QString& strName, const QuartzCommVTable* pVt);
    // 20261020 ZJH 插件声明的参数（解析过；插件没有 / 声明写坏了 = 空，提醒写进 *pWarnings；取声明时插件崩了 *pCrashed 真）
    QVector<CommParamSpec> paramSpecsOf(const QString& strPlugin, QStringList* pWarnings = nullptr, bool* pCrashed = nullptr) const;

    // ---- 配置 ----
    // 20261020 ZJH 读配置文件（没文件 = 没有实例）：运行着的实例先全部停掉；提醒写进日志。读不了返回假（实例表不变；之后存盘先把原文件备份成 .bad）
    bool loadConfig(const QString& strPath, QString* pErr);
    // 20261020 ZJH 直接换一份配置（同 loadConfig，不读盘；用例与界面「导入」用）
    void setConfig(const CommPluginsConfig& cfg);
    // 20261020 ZJH 写回 loadConfig 读的那个文件（没读过 = commPluginsConfigPath()）。Q15a 评审 B-M6：那个文件读坏过就先备份成 <文件>.bad 再写
    bool saveConfig(QString* pErr);
    CommPluginsConfig config() const;   // 20261020 ZJH 此刻的配置（按编号排）
    // 20261020 ZJH Q15b 评审 B-I4：配置文件读坏过的原因（没读坏 / 已经存过一次 = 空）——界面要说「第一次存盘前会备份成 .bad」
    QString configProblem() const { return m_bConfigBroken ? m_strConfigError : QString(); }
    QString configPath() const { return m_strConfigPath; }   // 20261020 ZJH 读的那个文件

    // ---- 实例 ----
    // 20261020 ZJH 加一个实例（编号 0 = 自动给；名字空 = 「插件 编号」；重名拒）；返回编号，失败返回 0。加了不起（要起调 startInstance）
    int  addInstance(const CommInstanceConfig& cfg, QString* pErr);
    // 20261020 ZJH 改一个实例（按编号；插件名不许改）：运行着的先停、改完照原样再起（受控位只在最后算一次：接管不会被这一停一起撤掉）
    bool updateInstance(const CommInstanceConfig& cfg, QString* pErr);
    bool removeInstance(int nId, QString* pErr);      // 20261020 ZJH 删（运行着的先停）
    bool setInstanceEnabled(int nId, bool bOn);       // 20261020 ZJH Q15b（取舍 B-d）：只改「开机启动」（不停不起）；没有这个编号返回假
    bool startInstance(int nId, QString* pErr);       // 20261020 ZJH 起：收拾参数 → 校验 → create → start；起不来实例置出错
    void stopInstance(int nId);                       // 20261020 ZJH 停：放 Shutdown 事件 → stop → destroy（没在跑什么都不做）
    void startEnabled();                              // 20261020 ZJH 起全部启用的（开机用；起不来的记日志）
    void stopAll();                                   // 20261020 ZJH 停全部（退出用；幂等）
    QVector<CommInstanceInfo> instances() const;      // 20261020 ZJH 每个实例此刻的样子
    QStringList instanceLog(int nId) const;           // 20261020 ZJH 这个实例最近的日志（旧的在前）
    // 20261020 ZJH 校验一份实例配置（不起）：按声明收拾参数（提醒写进 *pTidyWarnings）、调插件 validate；插件没加载 = 一条 error
    CommValidation validateInstance(const CommInstanceConfig& cfg, QStringList* pTidyWarnings) const;

    // ---- 快照的来源 ----
    // 20261020 ZJH 配方表从哪来（组合根接 RecipeManager：号与名字；当前准备着的由运行时判）
    void setRecipeSource(std::function<QVector<CommRecipeEntry>()> fn);
    // 20261020 ZJH 配方表变了（换型管理器重扫 / 切换后组合根调）：更新快照；准备着的配方号变了照发 RecipePrepared / Unprepared（Q15a 评审 B-I2）
    void refreshRecipes();
    quint64 actionsArrivedForTest() const { return m_nActionsArrived; }   // 20261020 ZJH 只给用例：到了界面线程的动作数
    static int graveyardSizeForTest();                                    // 20261020 ZJH 只给用例：坟场里有几份拉黑实例的上下文

signals:
    void instancesChanged();              // 20261020 ZJH 实例增删、起停、出错（排队发、同一轮合并成一次；界面刷新列表）
    void instanceLogChanged(int nId);     // 20261020 ZJH 实例的日志多了（排队发、合并；携带实例编号，界面再拉 instanceLog）

private:
    struct Shared;   // 20261020 ZJH 跨线程共享的状态（事件扇出、快照、仓库、日志）：汇集器收件箱与插件线程都经它
    struct Live;     // 20261020 ZJH 一个运行着的实例（插件经宿主表的上下文）
    struct Inbox;    // 20261020 ZJH 挂到汇集器的收件箱
    struct Instance {
        CommInstanceConfig      cfg;                                // 20261020 ZJH 配置
        CommInstanceState       eState = CommInstanceState::Stopped;   // 20261020 ZJH 状态
        QString                 strError;                           // 20261020 ZJH 出错原因
        const QuartzCommVTable* pVt = nullptr;                      // 20261020 ZJH 运行着时用的函数表
        void*                   hPlugin = nullptr;                  // 20261020 ZJH create 给的句柄（运行着时有）
        std::shared_ptr<Live>   pLive;                              // 20261020 ZJH 运行着时有
        bool                    bPoisoned = false;                  // 20261020 ZJH 崩过
    };
    Instance*       findInstance(int nId);
    const Instance* findInstance(int nId) const;
    void            stopLocked(Instance& inst);                      // 20261020 ZJH 停一个
    void            failInstance(Instance& inst, const QString& strWhy, bool bPoison);   // 20261020 ZJH 置出错（崩了还拉黑句柄、上下文进坟场）
    void            appendLog(int nId, int nLevel, const QString& strText);           // 20261020 ZJH 界面线程上记一条实例日志（按实例的日志级别过滤）
    void            notifyChanged();                                 // 20261020 ZJH 排一个 instancesChanged（同一轮合并）
    void            updateRemoteBit();                               // 20261020 ZJH 运行着的 control 实例有没有 → 受控位（改实例途中不算）
    void            updateSnapshot();                                // 20261020 ZJH 按运行时此刻的样子刷新状态快照
    void            syncRecipe();                                    // 20261020 ZJH 准备着的配方号变了：刷新配方表、发 Unprepared / Prepared
    void            onRuntimeChanged();                              // 20261020 ZJH 运行时状态变了：快照 + 事件
    void            onRuntimeError(const QString& strWhy, quint32 nCode, vision::LineSource eSource);   // 20261020 ZJH 运行时报错：Error 事件
    void            runAction(const std::shared_ptr<Live>& pLive, const CommAction& act, quint32 nActionId);   // 20261020 ZJH 界面线程上执行一个动作
    void            broadcast(int nType, const QByteArray& json);   // 20261020 ZJH 给全部运行着的实例放一个事件
    QByteArray      recipesJsonNow() const;                          // 20261020 ZJH 配方表 JSON（带「准备着」）

    QPointer<vision::LineRuntime> m_pRuntime;                // 20261020 ZJH 产线运行时（借用）
    vision::LineResultHub*        m_pHub = nullptr;          // 20261020 ZJH 汇集器（借用）
    std::shared_ptr<Shared>       m_pShared;                 // 20261020 ZJH 跨线程共享
    std::shared_ptr<Inbox>        m_pInbox;                  // 20261020 ZJH 挂在汇集器上（汇集器只弱持有）
    // 20261020 ZJH Q15g-P1：汇集器清单监听的令牌（析构时摘）。约束：汇集器要比宿主活得久（或同时没）——宿主析构时还要回头摘监听（评审 A）
    int                           m_nLayoutToken = 0;
    QVector<CommPluginRecord>     m_vecRecords;              // 20261020 ZJH 每个 DLL 的结论
    QHash<QString, const QuartzCommVTable*> m_mapVt;         // 20261020 ZJH 名字 → 函数表
    std::deque<QuartzCommVTable>  m_dqVtCopies;              // 20261020 ZJH Q15a 评审 A-M8：插件函数表的宿主副本（SEH 里拷；之后只读副本）
    QSet<QString>                 m_setSeen;                 // 20261020 ZJH 加载过的文件（绝对路径）
    QVector<Instance>             m_vecInst;                 // 20261020 ZJH 实例表（按编号排）
    QString                       m_strConfigPath;           // 20261020 ZJH 读的配置文件（写回用）
    bool                          m_bConfigBroken = false;   // 20261020 ZJH 那个文件读坏过（存盘前先备份）
    QString                       m_strConfigError;          // 20261020 ZJH 读坏的原因
    std::function<QVector<CommRecipeEntry>()> m_fnRecipes;   // 20261020 ZJH 配方表来源
    vision::LineState             m_eLastState = vision::LineState::Preoperational;   // 20261020 ZJH 上一次看到的状态（发 StateChanged 用）
    int                           m_nLastStateCode = 0;      // 20261020 ZJH 上一次看到的状态码（接管 / 交还也发 StateChanged）
    quint32                       m_nLastJobId = 0;          // 20261020 ZJH 上一次报过的作业号（发 JobStarted 用）
    quint32                       m_nEndedJobId = 0;         // 20261020 ZJH 刚结束的作业号（Ready 事件带它）
    int                           m_nLastRecipeNo = 0;       // 20261020 ZJH 上一次看到的准备配方号（发 RecipePrepared / Unprepared 用）
    QString                       m_strRecipeKey;            // 20261020 ZJH Q15d：上一次的配方号与名字（变了发 RecipesChanged；准备着没有不算）
    int                           m_nRemoteHold = 0;         // 20261020 ZJH 改实例途中：受控位先不算
    bool                          m_bChangedPending = false;  // 20261020 ZJH 排着一个 instancesChanged
    quint64                       m_nActionsArrived = 0;     // 20261020 ZJH 到了界面线程的动作数（只给用例）
};

}   // namespace quartz::app
