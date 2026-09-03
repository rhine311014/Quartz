#pragma once
#include "FlowEngine.h"
#include "FrameQueue.h"
#include "RunRecord.h"
#include "Station.h"
#include "ToolRegistry.h"
#include "WorkerHost.h"
#include <QMutex>
#include <QVariant>
#include <atomic>
#include <functional>
#include <memory>

namespace quartz::vision {

// ======================= 用户决策（设计文档 §16 第 1 条） =======================
// 20260903 ZJH 软触发后相机在 timeoutMs 内没给帧怎么办：停线报警、沿用上一帧、还是重发触发？本切片实现的是
// 「发布一条无帧的超时记录（bHasFrame=false），计入 nTimeouts，不重发」。请用户在此写 5 到 10 行决策，
// 并按决策改 kSoftTriggerTimeoutPolicy 的取值与 StationRunner::publishTimeout 的分支
inline constexpr int kSoftTriggerTimeoutPolicy = 0;   // 0 = 无帧超时记录；1 = 沿用上一帧；2 = 重发触发（后两者待决策后实现）
// ==============================================================================

struct StationStats {
    quint64 nRuns = 0;
    quint64 nOk = 0;
    quint64 nNotOk = 0;
    quint64 nAborted = 0;
    quint64 nTimeouts = 0;
    qint64  nLastUs = 0;
    qint64  nAvgUs = 0;
};

// 20260903 ZJH 工位线程（spec §5.5）：组合一个 WorkerHost（不继承：宿主一次性，每次 start 新建）加一条有界帧队列；
// 循环「等触发 → 取帧 → 跑 FlowEngine → 打包 RunRecord → 发布」。热更新在两轮之间应用：setParam 在调用线程同步校验回显，
// 校验过的值集入队，工作线程下一轮开跑前 applyParams。线程契约：start/stop 彼此串行（m_lifecycleMutex 串行化整个函数体，
// 含 join）；setParam/softTrigger/stats 与它们并发无妨；queue() 的 push 任意线程；发布回调在工作线程上执行；
// stop() 不得在工作线程上调用（例如发布回调内部）——那会让工作线程等自己 join 自己，死锁
class StationRunner {
public:
    using TriggerFn = std::function<bool()>;   // 20260903 ZJH Software 模式：让相机发一次软触发

    StationRunner(const StationDef& def, ToolRegistry& registry, int nHalconThreads = 1);
    ~StationRunner();
    StationRunner(const StationRunner&) = delete;
    StationRunner& operator=(const StationRunner&) = delete;

    bool start(QString* pErr);                        // 20260903 ZJH 实例化流程失败返回 false；已在跑返回 false
    foundation::StopResult stop(int nTimeoutMs = 3000);
    bool isRunning() const;
    FrameQueue& queue() { return *m_pQueue; }
    void setPublisher(RecordPublisher fn);            // 任意时刻可换，锁内拷贝
    void setTriggerFn(TriggerFn fn);
    bool softTrigger();                               // 20260903 ZJH 非 Software 模式或未运行返回 false
    bool setParam(const QString& strNode, const QString& strKey, const QVariant& value, QString* pErr, QStringList* pCorrections = nullptr);
    StationStats stats() const;
    const StationDef& def() const { return m_def; }

private:
    class Worker;
    friend class Worker;
    void loopOnce();                                  // 工作线程：一轮
    void applyPendingParams();                        // 工作线程
    void runOne(const abi::FramePtr& pFrame);         // 工作线程
    void publishTimeout();                            // 工作线程：软触发超时
    void publish(const RunRecord& rec);

    StationDef                                 m_def;
    ToolRegistry&                              m_registry;
    int                                        m_nHalconThreads;
    std::unique_ptr<FrameQueue>                m_pQueue;
    std::unique_ptr<FlowInstance>              m_pFlow;             // 20260903 ZJH start 时在调用线程建，之后只有工作线程碰
    std::unique_ptr<foundation::WorkerHost>    m_pHost;
    mutable QMutex                             m_mutex;             // 20260903 ZJH 护 m_publisher、m_triggerFn、m_stats、m_vecPending、m_mapParamMirror、m_pHost
    QMutex                                      m_lifecycleMutex;    // 20260903 ZJH 串行化 start/stop 全程（含 join）；工作线程从不取它，不会死锁
    RecordPublisher                            m_publisher;
    TriggerFn                                  m_triggerFn;
    StationStats                               m_stats;
    QVector<QPair<QString, abi::ParamSet>>     m_vecPending;        // 待应用的（节点，已校验值集）
    QMap<QString, abi::ParamSet>               m_mapParamMirror;    // 20260903 ZJH 每节点当前生效值的镜像：setParam 在调用线程校验用
    std::atomic<bool>                          m_bStop{false};      // 20260903 ZJH 兼作 RunContext::pStop
    std::atomic<bool>                          m_bRunning{false};
    std::atomic<bool>                          m_bWaitingFrame{false};
    std::atomic<qint64>                        m_nWaitDeadlineUs{0};
    std::atomic<quint64>                       m_nRunSeq{0};
};

}
