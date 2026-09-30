#pragma once
#include "FlowEngine.h"
#include "FrameQueue.h"
#include "LatencyHistogram.h"   // 20260913 ZJH HC1-T3：m_latency 的完整类型（按值做成员，必须完整）
#include "MeanAccumulator.h"    // 20260929 ZJH 规范审查 P0-3：m_meanUs 的完整类型
#include "LogThrottle.h"   // 20260905 ZJH S2-b Task 3：m_timeoutThrottle 的完整类型；虽然 FlowEngine.h 已经间接带进来，
                           // 但本类直接用它做成员，显式包含不依赖别的头文件的传递细节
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

class CalibTable;   // 20260913 ZJH M5：只做成员指针，完整类型在 StationRunner.cpp 里要

// ======================= 用户决策（设计文档 §16 第 1 条，已回填） =======================
// 20260905 ZJH 决策正文（S2 设计 §1 D-S2-2，用户 2026-09-04 当面确认）：软触发后相机在 timeoutMs 内没给帧，
// 用户选定「产 NG 记录并报警」——即本行 kSoftTriggerTimeoutPolicy = 0 早已实现的行为：发布一条无帧的超时记录
// （bHasFrame=false），计入 nTimeouts，不重发触发。「报警」不是本文件的职责：超时记录本身按 NG 处理（下游
// 判定/统计把它当一次不通过），界面标红与 Warn 日志由 S2-b 的 CameraSupervisor/StatsPanel 承担，本切片只
// 负责把「发生过一次超时」如实记下来。
// 策略 1（沿用上一帧）与策略 2（重发触发）明确不实现：策略 1 会让同一个工件在产线上被判两次（旧帧对应的
// 工件早已流走，判定结果对不上当前工件）；策略 2 在 timeoutMs 已经过去之后再补发触发，会把下一次触发的
// 节拍往后挤，造成节拍抖动，且与连续/硬触发两种模式期望的确定性周期相冲突。枚举值 1/2 保留只为将来改主意
// 时有名字可查，不代表会实现。
inline constexpr int kSoftTriggerTimeoutPolicy = 0;   // 0 = 无帧超时记录（已选定）；1 = 沿用上一帧；2 = 重发触发（均不实现）
// ========================================================================================

struct StationStats {
    quint64 nRuns = 0;
    quint64 nOk = 0;
    quint64 nPass = 0;   // 20260903 ZJH 工位结果 bOk 为真的轮次（判定口径），nOk 是引擎口径
    quint64 nNotOk = 0;
    quint64 nAborted = 0;
    quint64 nTimeouts = 0;
    qint64  nLastUs = 0;
    qint64  nAvgUs = 0;
    // 20260913 ZJH HC1-T3（HC1 设计 §3.1）：均值掩盖长尾——7×24「不降速」的判据是 P99 与最大值，不是平均。
    // 现场典型形态是绝大多数帧 5 ms、偶尔一帧 300 ms，这种分布下均值几乎不动而 P99 早已翻倍。
    // 四个数由 stats() 在 m_mutex 内从 m_latency 现算，与上面的计数量是**同一瞬间**的快照，
    // 界面不会看到「P99 有值而 nRuns 为 0」这种半截状态。
    // 口径与 nRuns/nAvgUs 一致：只统计真正跑过流程的轮次——软触发超时那一轮没跑流程、没有耗时可言，
    // 不进直方图（超时另有 nTimeouts 记，见 publishTimeout 的口径注释）。
    // **尾部追加**，既有字段顺序一个不动：界面线正在同一片区域改 StatsPanel
    qint64  nP50Us = 0;
    qint64  nP95Us = 0;
    qint64  nP99Us = 0;
    qint64  nMaxUs = 0;
};

// 20260903 ZJH 工位线程（spec §5.5）：组合一个 WorkerHost（不继承：宿主一次性，每次 start 新建）加一条有界帧队列；
// 循环「等触发 → 取帧 → 跑 FlowEngine → 打包 RunRecord → 发布」。热更新在两轮之间应用：setParam 在调用线程同步校验回显，
// 校验过的值集入队，工作线程下一轮开跑前 applyParams。线程契约：start/stop 彼此串行（m_lifecycleMutex 串行化整个函数体，
// 含 join）；setParam/softTrigger/stats 与它们并发无妨（相机侧另有更窄约束：见 PluginCamera.h 线程契约，不得与相机的
// startGrab/stopGrab 交叠）；queue() 的 push 任意线程；发布回调在工作线程上执行；
// stop() 不得在工作线程上调用（例如发布回调内部）——那会让工作线程等自己 join 自己，死锁
// 20260903 ZJH 终审 I3：setParam 之间也可并发——整段「读镜像 → 改一个键 → 校验 → 写回镜像并入队」在同一把
// m_mutex 里做，两个线程各改一个键不会互相覆盖（S1 属性表、S3 远程改参就是第二、第三个调用方）
// 20260903 ZJH 终审建议 4：stop() 拿到 Terminated（工作线程被 TerminateThread 强杀）就置 m_bPoisoned。被杀的
// 线程可能正持着 m_mutex（runOne 的统计段、publish 的取回调段都在锁内），那把锁永远不会被释放，此后任何取锁的
// 成员都会永久死锁。所以中毒之后：start/setParam 直接返回 false 并说明「工位已被强制终止，需重启进程」，
// softTrigger 返回 false，setPublisher/setTriggerFn 直接返回（这个工位再也不会跑，换回调没有意义，更不该把装配层
// 的逐工位换回调挂死），stats() 返回全零且**不取锁**——报错比死锁强得多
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
    // 20260929 ZJH M9 C6c：多帧采集的一步——装配层钩子（改相机参数、设光源），在工位线程上按步调；失败返回假并说明，这一组记超时。
    // 只对配了 capture.steps 的工位有意义；start() 之前设
    using CaptureStepFn = std::function<bool(int nStep, QString* pErr)>;
    void setCaptureStepFn(CaptureStepFn fn);
    // 20260913 ZJH M4-P4：本工位的通信访问（`RunContext::pComm` 的生产来源）。传 nullptr 表示本方案
    // 没有 comm 段，通信类算子会各自报 Failed 并说明原因。与 setPublisher / setTriggerFn 同款语义：
    // 任意时刻可换、锁内拷贝；中毒后直接返回。
    // 指向的对象（装配层的 CommPool）必须活得比本工位久——SolutionAssembler 里 CommPool 声明在
    // 工位表之前，析构逆序，所以工位先死、池后死，顺序是对的
    void setCommAccess(abi::ICommAccess* pComm);
    // 20260913 ZJH HC6-T5：软触发。nPartNo 非 0 时**给这一次触发挂一个件号**，由随后那一轮
    // 的记录带出去（帧自己带了号则以帧为准，见 runOne）。
    // 为什么需要它：主机说「触发第 42 件」之后，必须能在回来的结果上认出那个 42，
    // 否则 PartAggregator 按件号汇总就落空了。而件号平时是 FrameClock/相机打在帧上的，
    // 软触发这条路上没有任何人打——主机触发的工位于是永远报 0 号件。
    // 缺省 0 = 不挂号，既有调用方一个字不用改
    bool softTrigger(quint64 nPartNo = 0);            // 20260903 ZJH 非 Software 模式或未运行返回 false
    bool setParam(const QString& strNode, const QString& strKey, const QVariant& value, QString* pErr, QStringList* pCorrections = nullptr);
    StationStats stats() const;                       // 20260903 ZJH 中毒（见类注释）后返回全零且不取锁
    const StationDef& def() const { return m_def; }
    // 20260913 ZJH M5：本工位的标定（`RunContext::pCalib` 的生产来源）。没有标定时返回 nullptr。
    // 构造时按 StationDef::calibration 一次性加载，之后只读——标定不是热更新对象：换标定等于换测量口径，
    // 必须整方案重载，不能在产线跑着的时候悄悄换掉（否则前后两批件的读数不可比，追溯时无从分辨）
    const abi::ICalibView* calibration() const;

private:
    class Worker;
    friend class Worker;
    void loopOnce();                                  // 工作线程：一轮
    void applyPendingParams();                        // 工作线程
    void runOne(const abi::FramePtr& pFrame);         // 工作线程
    void publishTimeout();                            // 工作线程：软触发超时
    void runCaptureSequence();                        // 20260929 ZJH M9 C6c 工作线程：多帧采集按步改参 → 触发 → 收帧，收齐拼组跑一轮，否则记超时
    void publish(const RunRecord& rec);

    StationDef                                 m_def;
    ToolRegistry&                              m_registry;
    int                                        m_nHalconThreads;
    std::unique_ptr<FrameQueue>                m_pQueue;
    // 20260913 ZJH M5：本工位的标定。用 unique_ptr 而不是按值——CalibTable 的完整类型只在 .cpp 里要，
    // 头文件保持不引 CalibTable.h（它带 HalconCpp 与 QJson，没必要让所有包含本头的翻译单元都背上）
    std::unique_ptr<CalibTable>                m_pCalib;
    std::unique_ptr<FlowInstance>              m_pFlow;             // 20260903 ZJH start 时在调用线程建，之后只有工作线程碰
    std::unique_ptr<foundation::WorkerHost>    m_pHost;
    mutable QMutex                             m_mutex;             // 20260903 ZJH 护 m_publisher、m_triggerFn、m_stats、m_vecPending、m_mapParamMirror、m_pHost
    QMutex                                      m_lifecycleMutex;    // 20260903 ZJH 串行化 start/stop 全程（含 join）；工作线程从不取它，不会死锁
    RecordPublisher                            m_publisher;
    TriggerFn                                  m_triggerFn;
    CaptureStepFn                              m_captureStepFn;   // 20260929 ZJH M9 C6c：受 m_mutex 保护（同 m_triggerFn）
    StationStats                               m_stats;
    QVector<QPair<QString, abi::ParamSet>>     m_vecPending;        // 待应用的（节点，已校验值集）
    QMap<QString, abi::ParamSet>               m_mapParamMirror;    // 20260903 ZJH 每节点当前生效值的镜像：setParam 在调用线程校验用
    // 20260913 ZJH M4-P4：通信访问，由装配层注入。裸指针不持有所有权，见 setCommAccess 的注释
    abi::ICommAccess*                          m_pComm = nullptr;
    std::atomic<bool>                          m_bStop{false};      // 20260903 ZJH 兼作 RunContext::pStop
    std::atomic<bool>                          m_bRunning{false};
    std::atomic<bool>                          m_bPoisoned{false};  // 20260903 ZJH 工作线程被强杀过：m_mutex 可能永远拿不到，见类注释
    std::atomic<bool>                          m_bWaitingFrame{false};
    std::atomic<qint64>                        m_nWaitDeadlineUs{0};
    std::atomic<quint64>                       m_nRunSeq{0};
    // 20260913 ZJH HC6-T5：本次软触发挂的件号，被随后那一轮取走（exchange 成 0，只用一次）。
    // 与 m_nWaitDeadlineUs 一样在抢等帧位**之前**写：工作线程只有看到 waiting=true 才会去读它
    std::atomic<quint64>                       m_nPendingPartNo{0};
    // 20260905 ZJH S2-b Task 3：软触发超时 Warn 节流，键="timeout:"+工位名，窗口 1 s（见 publishTimeout()/runOne()
    // 用法）。LogThrottle 类注释「不加锁」要求单线程独占访问——publishTimeout()/runOne() 都只在工作线程调用
    // （见上面私有成员声明处的类内注释「工作线程：软触发超时」），不会有并发写，因此不放进 m_mutex 保护的那组
    // 字段，也不用做成原子量，写法与 CameraSupervisor::m_logThrottle 是同一个道理（见其成员注释）
    LogThrottle                                m_timeoutThrottle{1000 * 1000};
    // 20260913 ZJH HC1-T3：延迟直方图，受 m_mutex 保护（runOne 写、stats() 读，都在那把锁里）。
    // 它自己不带锁（见 LatencyHistogram 类注释），正是为了塞进这段已有的临界区而不多付一次原子操作。
    // 6.9 KB 常驻，运行期零分配——工位线程上不能有任何一次堆分配
    foundation::LatencyHistogram               m_latency;
    // 20260929 ZJH 规范审查 P0-3：nAvgUs 的来源，受 m_mutex 保护（与 m_latency 同一段临界区里写）
    foundation::MeanAccumulator                m_meanUs;
};

}
