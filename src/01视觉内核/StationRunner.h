#pragma once
#include "FlowEngine.h"
#include "FrameQueue.h"
#include "LatencyHistogram.h"   // 20260913 ZJH HC1-T3：m_latency 的完整类型（按值做成员，必须完整）
#include "MeanAccumulator.h"    // 20260929 ZJH 规范审查 P0-3：m_meanUs 的完整类型
#include "LogThrottle.h"   // 20260905 ZJH S2-b Task 3：m_timeoutThrottle 的完整类型；虽然 FlowEngine.h 已经间接带进来，
                           // 但本类直接用它做成员，显式包含不依赖别的头文件的传递细节
#include "RunRecord.h"
#include "CpkConfig.h"     // 20261109 ZJH CPK 统计 P2：随件落盘的数（RecordValueSpec）
#include "ExposeTypes.h"   // 20261015 ZJH Q13c-T2：开放结果清单的元素类型
#include "CalibSet.h"   // 20261111 ZJH P4：m_calibs 的完整类型（本工位全部相机的标定）
#include "Station.h"
#include "ToolRegistry.h"
#include "WorkerHost.h"
#include <QHash>        // 20261005 ZJH BV 对位 P1-4A：RunReply 的标量表与基准表
#include <QMutex>
#include <QStringList>  // 20261005 ZJH BV 对位 P1-4A：RunRequest::lstCaptureNodes
#include <QVariant>
#include <QVector>      // 20261005 ZJH BV 对位 P1-4A：RunRequest::vecOverrides
#include <QWaitCondition>   // 20261013 ZJH Q10a-T5b 空闲时等上膛
#include <atomic>
#include <deque>        // 20261021 ZJH HC13-P3：待发的漏检
#include <functional>
#include <memory>
#include <optional>     // 20261005 ZJH BV 对位 P1-4A：上膛中 / 正在跑的那一个请求

namespace quartz::vision {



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
    quint64 nRuns = 0;   // 20261031 ZJH 跑过流程的轮次
    quint64 nOk = 0;     // 20261031 ZJH 引擎口径成功的轮次
    quint64 nPass = 0;   // 20260903 ZJH 工位结果 bOk 为真的轮次（判定口径），nOk 是引擎口径
    quint64 nNotOk = 0;  // 20261031 ZJH 引擎口径不成功且没被中止的轮次
    quint64 nAborted = 0;  // 20261031 ZJH 被中止的轮次
    quint64 nTimeouts = 0;  // 20261031 ZJH 无帧超时记录条数：等帧超时、多帧没拍齐、多相机没凑齐
    qint64  nLastUs = 0;    // 20261031 ZJH 最近一轮耗时微秒
    qint64  nAvgUs = 0;     // 20261031 ZJH 平均每轮耗时微秒
    // 20260913 ZJH HC1-T3（HC1 设计 §3.1）：均值掩盖长尾——7×24「不降速」的判据是 P99 与最大值，不是平均。
    // 现场典型形态是绝大多数帧 5 ms、偶尔一帧 300 ms，这种分布下均值几乎不动而 P99 早已翻倍。
    // 四个数由 stats() 在 m_mutex 内从 m_latency 现算，与上面的计数量是**同一瞬间**的快照，
    // 界面不会看到「P99 有值而 nRuns 为 0」这种半截状态。
    // 口径与 nRuns/nAvgUs 一致：只统计真正跑过流程的轮次——软触发超时那一轮没跑流程、没有耗时可言，
    // 不进直方图（超时另有 nTimeouts 记，见 publishTimeout 的口径注释）。
    // **尾部追加**，既有字段顺序一个不动：界面线正在同一片区域改 StatsPanel
    qint64  nP50Us = 0;
    qint64  nP95Us = 0;  // 20261031 ZJH 95 分位耗时微秒
    qint64  nP99Us = 0;  // 20261031 ZJH 99 分位耗时微秒
    qint64  nMaxUs = 0;  // 20261031 ZJH 最长一轮耗时微秒
    // 20261005 ZJH BV 对位 P1-4A：按请求运行时被判成陈帧丢掉的帧数（帧的时刻早于上膛时刻：上膛之前就已到达主机、还在队列 / 流水线里的帧）。
    // 20261006 ZJH 评审 F4：真相机的帧时刻是回调到达主机的时刻，「上一轮超时之后、本次上膛之后才到的迟到帧」不会被计在这里、会被收下（同 BV，S-RT-03）。
    // 现场「请求老是超时」时先看它：涨个不停说明相机出帧的时刻总在上膛之前（连续模式、或触发线被别人抢先按了）。尾部追加
    // 20261029 ZJH 全仓审核 A2-1：普通上膛（softTrigger / armTrigger：软触发、IO、硬触发同步）判出的陈帧也计在这里
    quint64 nStaleDropped = 0;
    // 20261021 ZJH HC13-P3（设计 R3-2）：发出的漏检记录条数（硬触发工位的帧在队列里被挤掉 / 过期丢掉，一帧一件 = 这一件没检）。尾部追加
    quint64 nMissed = 0;
};

// ======================= 20261005 ZJH BV 对位 P1-4A：按请求跑一轮 =======================
// 对位引擎要「请这个位置工位拍一帧、跑一遍流程、把定位节点的原值给我」，而且要与请求一对一配对、
// 不能拿到请求之前的旧帧、临时参数只对这一轮生效、能单轮取消、停机时有回复。softTrigger + publisher
// 一样都做不到（记录不带请求号、结果表跑完即析构、单帧软触发不清队列、setParam 与触发之间有竞态、没有单轮取消、
// 等帧时被停不发任何东西），所以加这一组：requestRun / fireTrigger / abortRequest。
// 全是宿主内部结构，不进 abi（RunContext / ToolContext / ITool 一字不动，kAbiVersion 仍是 4）

// 20261005 ZJH 一条临时改参：只对这一轮生效。跑前随请求在工位线程上应用（基于镜像值 + 覆盖键，照参数规格校验钳位），
// 跑完用镜像值恢复——不写镜像、不进 setParam 的待应用队列、不碰 Solution（不置脏、不写审计、不进配方）
struct RunOverride {
    QString  strNode;   // 20261005 ZJH 节点名
    QString  strKey;    // 20261005 ZJH 参数键（必须是该节点类型声明过的键）
    QVariant value;     // 20261005 ZJH 这一轮用的值
};

// 20261005 ZJH 一次按请求运行的入参
struct RunRequest {
    quint64              nReqId = 0;          // 20261005 ZJH 调用方给的请求号（必须非 0），原样带回回复：请求与结果靠它一对一配对
    quint64              nPartNo = 0;         // 20261005 ZJH 件号：帧上自带件号时以帧为准（同 softTrigger）；0 = 不挂号
    QVector<RunOverride> vecOverrides;        // 20261005 ZJH 只对这一轮生效的临时参数（候补模板下标、软件 Gamma 之类）
    QStringList          lstCaptureNodes;     // 20261005 ZJH 回传这些节点的全部标量与「节点.base」；空 = 不回传
    int                  nTimeoutMs = 0;      // 20261005 ZJH 等帧上限；≤0 = 用工位的 nTriggerTimeoutMs（BV 软触发口径是 1000）
    bool                 bFire = true;        // 20261005 ZJH 真 = 上膛后立刻调本工位的触发函数；假 = 只上膛，由调用方统一戳相机
                                              //（共用相机一帧多站：SolutionAssembler::triggerCamera）或之后调 fireTrigger()
    bool                 bKeepFrame = false;  // 20261005 ZJH 回复里的记录留不留帧：留着就占一块相机池（池块公式没把引擎算作持帧方），缺省放掉
    // 20261012 ZJH Q6 精度体检（设计 docs/superpowers/specs/2026-10-12-quartz-q6-precision-check-design.md §3、裁定 Q6-R1）：诊断运行——照常跑流程、
    // 照常回复（回传节点的标量与基准、可留帧），但不发布（不落库、不出 IO 结果脉冲、不进 SPC / 报警 / 历史）、不注入通信（流程里的通信节点
    // 一个字都发不出去）、不进工位统计、不调节点开始与一轮结束钩子；等帧超时只回 Timeout、不发布那条无帧记录
    // 20261012 ZJH Q6 评审 A-M12：「不发布」只管宿主这一侧；流程里算子自己的状态照样往前走——帧平均的累加器会混进诊断帧、
    // 文件夹图像源的游标会前进、差分比对挂着的训练请求会被这一帧吃掉、软触发超时恢复会记一笔。体检在生产间隙做，这些都接受
    bool                 bDiagnostic = false;
    // 20261012 ZJH Q6：只取帧——上膛、触发、认领帧后不跑流程，回复里带这一帧（不看 bKeepFrame），其余同诊断运行（临时参数不应用）
    bool                 bGrabOnly = false;
};

// 20261005 ZJH 一次按请求运行的结局。switch 不写 default（/w44062 兜底漏项）
enum class RunOutcome {
    Done,       // 20261005 ZJH 跑完了（结果好坏看 rec 与回传的标量；NG 也是 Done）
    Timeout,    // 20261005 ZJH 等帧超时（同时照常发布一条无帧的超时记录）
    Aborted,    // 20261005 ZJH 被 abortRequest / stop 取消（等帧中被取消不发布记录；跑到一半被取消的那一轮照常发布、记录里 bAborted）
    Rejected    // 20261005 ZJH 拿到帧了但临时参数应用不上（节点改不进去）：这一轮不跑、不发布，strErr 说明
};

// 20261005 ZJH 一次按请求运行的回复
struct RunReply {
    quint64                              nReqId = 0;                        // 20261005 ZJH 原样带回的请求号
    RunOutcome                           outcome = RunOutcome::Rejected;    // 20261005 ZJH 结局
    QString                              strErr;                            // 20261005 ZJH 非 Done 时的原因（界面可见，已翻译）
    RunRecord                            rec;                               // 20261005 ZJH 与随后 publish 的是同一条（bKeepFrame 为假时 pFrame 已放掉）
    QHash<QString, QVariantList>         scalars;                           // 20261005 ZJH 「节点.字段」→ 值（只含 lstCaptureNodes 里的节点）
    QHash<QString, HalconCpp::HHomMat2D> bases;                             // 20261005 ZJH 「节点.base」→ 基准坐标系（节点没发基准就没有这一项）
    qint64                               nArmTsUs = 0;                      // 20261005 ZJH 上膛时刻（主机单调时钟 nowUs），与 rec.nFrameTsUs 同一时钟
};

// 20261005 ZJH 回复回调。**通常在工位线程上调**；例外：abortRequest / stop 取消一个还在等帧的请求时，在调用 abortRequest / stop
// 的那条线程上同步调。所以回调必须线程安全、不得阻塞、不得调本工位的 stop()（工位线程上调会自己 join 自己）、不得写 PLC 或做重活；
// 调用 abortRequest / stop 的一方不得持着回调里要取的锁。拷完数据、唤醒等待方即返回
using RunReplyFn = std::function<void(const RunReply&)>;
// ========================================================================================

// 20261109 ZJH CPK 统计 P2：按一组「随件落盘的数」从结果表抄值（纯函数；工位线程每轮调，用例直接测）。
//   · 结果表里没有这个键（节点没跑、门没开）：不写这个键；
//   · 有且只有一个值：能转成数就写那个数，转不成（文本、空变体）写 NaN（库里存 null：「量了但不是数」与「没量」分开）；
//   · 多个值（逐个检测的列表）：不写——随件落盘只认单值，列表的统计归检查项那一路（分穴合并）；
//   · bOnlyIfPartOk 的那几条只在 bPartOk 为真时抄。
// 键重复时后抄的覆盖先抄的
QMap<QString, double> captureRecordValues(const RecordValueSpecs& vecSpecs, const abi::ResultTable& table, bool bPartOk);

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

    StationRunner(const StationDef& def, ToolRegistry& registry, int nHalconThreads = 1);  // 20261031 ZJH 按工位定义构造，nHalconThreads 是工位线程给 HALCON 的线程数
    ~StationRunner();  // 20261031 ZJH 析构前会停线程
    StationRunner(const StationRunner&) = delete;     // 20261031 ZJH 不可拷贝：持有线程与队列
    StationRunner& operator=(const StationRunner&) = delete;  // 20261031 ZJH 不可赋值

    bool start(QString* pErr);                        // 20260903 ZJH 实例化流程失败返回 false；已在跑返回 false
    foundation::StopResult stop(int nTimeoutMs = 3000);       // 20261031 ZJH 停工位线程并在限时内等它退出
    // 20261021 ZJH HC13-P2（设计 R2-2）：只喊停、不等——置停止与本轮中止标志、叫醒等上膛的工作线程、停队列（之后的 stop() 才 join）。
    // 幂等；没在跑什么都不做。装配器停线时先给全部工位喊一遍、再逐个 stop：各工位同时收手，总等待 ≈ 最慢那一帧，
    // 不再是「前一个停完后一个才收到停止、期间还在排空自己的队列」的总和。同 stop 不得在工作线程上调
    void requestStop();
    bool isRunning() const;  // 20261031 ZJH 工位线程是否在跑
    // 20261011 ZJH Q2d：正在跑（或刚跑完）的这一轮的件号——帧上有号以帧为准，没有就是软触发挂的号（与 RunRecord::nPartNo 同一个数）。
    // 「触发工位」按它把件号带给目标工位：RunContext 不带件号（ABI 冻结），帧又是几个工位共享的只读对象，算子自己拿不到软触发挂的号
    quint64 currentPartNo() const { return m_nCurrentPartNo.load(); }
    FrameQueue& queue() { return *m_pQueue; }         // 20261031 ZJH 本工位的帧队列，装配层往里推帧
    void setPublisher(RecordPublisher fn);            // 任意时刻可换，锁内拷贝
    void setTriggerFn(TriggerFn fn);                  // 20261031 ZJH 设软触发函数（锁内拷贝）
    // 20260929 ZJH M9 C6c：多帧采集的一步——装配层钩子（改相机参数、设光源），在工位线程上按步调；失败返回假并说明，这一组记超时。
    // 只对配了 capture.steps 的工位有意义；start() 之前设
    using CaptureStepFn = std::function<bool(int nStep, QString* pErr)>;
    void setCaptureStepFn(CaptureStepFn fn);  // 20261031 ZJH 设多帧采集的单步钩子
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
    // 20261029 ZJH 全仓审核 A2-1：上膛（softTrigger / armTrigger 同）与 requestRun 同口径——清空本工位帧队列、记上膛时刻，
    // 工位线程只认到达时刻不早于上膛时刻的帧（早于的按陈帧丢、计 StationStats::nStaleDropped）
    bool softTrigger(quint64 nPartNo = 0);            // 20260903 ZJH 非 Software 模式或未运行返回 false
    // 20261015 ZJH Q13d 评审 B-I1：只上膛、不戳（闸门与判忙同 softTrigger）。单次运行先给参与工位全部上膛、再按触发源（同一台相机 / 同一根同步线）
    // 只让一个工位 fireTrigger 一次：一帧扇给全部已上膛的工位，不多曝光、不在同步线上连打脉冲（第二个会撞最小间隔被拒）
    bool armTrigger(quint64 nPartNo = 0);
    bool setParam(const QString& strNode, const QString& strKey, const QVariant& value, QString* pErr, QStringList* pCorrections = nullptr);  // 20261031 ZJH 改一个节点的一个参数：调用线程校验，工作线程下一轮前应用
    // 20261007 ZJH BV 对位复刻 P2-5a 评审 M1：一次改一个节点的多个键（Solution::setParams 的下一跳）——同一把锁里改镜像、整批校验，
    // **只入队一份**整套参数（逐键 setParam 会入队 N 份、工作线程两拍之间逐份 applyParams）。一个键不认识 / 校验不过：镜像不动、什么都不入队
    bool setParams(const QString& strNode, const QVariantMap& values, QString* pErr);
    // 20261007 ZJH BV 对位复刻 P2 收口 M2：参数入队水位——setParam / setParams 每成功入队一份，序号 +1（0 = 从没入过）。
    // PLC 品种动作同步定位模板之前记下水位，之后用 paramsAppliedState 判断改动是不是已经应用到节点（不是只写进方案）
    quint64 paramsQueuedSeq() const;
    // 20261007 ZJH 序号落在 (nSince, nUpTo] 的入队参数是不是都已应用到节点：1 = 都应用了；0 = 还有在队里的；−1 = 其中有应用失败的（*pErr 写原因）。
    // 没在跑的工位按 1——镜像已经含这些值，下次 start 整套回放之后才会出帧
    int paramsAppliedState(quint64 nSince, quint64 nUpTo, QString* pErr) const;
    StationStats stats() const;                      // 20260903 ZJH 中毒（见类注释）后返回全零且不取锁
    const StationDef& def() const { return m_def; }  // 20261031 ZJH 本工位的定义（只读）
    // 20260913 ZJH M5：本工位的标定（`RunContext::pCalib` 的生产来源）。没有标定时返回 nullptr。
    // 构造时按 StationDef::calibration 一次性加载，之后只读——标定不是热更新对象：换标定等于换测量口径，
    // 必须整方案重载，不能在产线跑着的时候悄悄换掉（否则前后两批件的读数不可比，追溯时无从分辨）
    const abi::ICalibView* calibration() const;
    // 20261111 ZJH P4：某台相机的标定（空 / 主相机 = 主相机那一份），没有返回 nullptr
    const abi::ICalibView* calibrationOf(const QString& strCamera) const;
    // 20261111 ZJH P4：某个节点此刻该用的标定绑定（来源相机、标定、不能给的原因）；界面据此知道这个工具量的是哪台相机、有没有标定
    abi::CalibBinding calibBindingOf(const QString& strNode) const;

    // ---------------- 20261005 ZJH BV 对位 P1-4A：按请求跑一轮（尾部追加，类型说明见上方 RunRequest 一组） ----------------
    // 上膛一次请求。闸门同 softTrigger（中毒、没在跑、不是 Software / Io 工位一律拒），另外拒：多帧采集工位、请求号为 0、
    // 回调为空、临时参数的节点或键不存在 / 值过不了规格、本工位已在等帧（上一个请求或一次软触发还没取到帧）。
    // 成功时依次：清空本工位帧队列 → 记上膛时刻 → 存请求 →（bFire 时）调本工位触发函数。
    // 契约：返回真 ⇒ 之后**恰好一次**回复（Done / Timeout / Aborted / Rejected）；返回假 ⇒ 不会有回复，pErr 说明。
    // 工位线程只认时刻不早于上膛时刻的帧（早于的按陈帧丢掉、继续等，计 StationStats::nStaleDropped；帧时刻是到达主机的时刻，
    // 上膛之后才到的上一轮迟到帧照收，见 claimFrame）；
    // 跑完先回复、再照常 publish（运行画面、落盘、统计、IO 结果脉冲一样不少）
    bool requestRun(const RunRequest& req, RunReplyFn fnReply, QString* pErr);
    // 20261014 ZJH Q10c 评审 A-I1：请求 nReqId 还在等帧吗（上膛了、还没认领到帧、也没被撤 / 判超时）。任意线程，请求锁里读。
    // 采集序列同一台相机拍下一张之前，位置端口等前一张上膛的工位都认领了——不然工位线程一落后，前一张被队列过期或挤掉，它会认领到后一张图
    bool requestAwaitingFrame(quint64 nReqId);
    // 20261005 ZJH 只调本工位的触发函数（相机 softTrigger 或文件来源的节拍器 tick）。配 bFire=false 的 requestRun 用：
    // 先给几个工位上膛、再逐个戳。没上膛（没在等帧）、没装触发函数、没在跑都返回假
    bool fireTrigger();
    // 20261005 ZJH 取消一个请求：还在等帧 → 当场（在调用线程上）回 Aborted、清本工位队列，不发布记录；
    // 正在跑流程 → 置本轮中止标志（rc.pStop），算子协作退出后由工位线程回 Aborted；已回复过 / 不认识的号 → 什么都不做
    void abortRequest(quint64 nReqId);

    // ---------------- 20261010 ZJH Q1 装配：工步追踪的两个通用钩子（设计 2026-10-10-quartz-q1-assembly-engine-design §5.8，尾部追加） ----------------
    // 节点开始：FlowEngine 真跑一个节点之前调（停用 / 不适用 / 单跑跳过的不调），带本轮轮次号（RunRecord::nRunSeq 同一个数）。
    // 一轮结束：回复（requestRun 的回调）与发布之前调，带与发布同一条记录（含超时的无帧记录；临时参数应用不上、不发布的那一轮不调）。
    // 两个都在工位线程上调：必须线程安全、不得阻塞、不得调本工位的 stop()；抛异常只记日志、不影响这一轮。
    // 与 setPublisher 同款语义：任意时刻可换、锁内拷贝，中毒后直接返回
    using NodeStartFn = std::function<void(quint64 nRunSeq, const QString& strNode)>;
    using RunDoneFn = std::function<void(const RunRecord& rec)>;  // 20261031 ZJH 一轮结束钩子的类型，带本轮记录
    void setNodeStartFn(NodeStartFn fn);  // 20261031 ZJH 设节点开始钩子
    void setRunDoneFn(RunDoneFn fn);      // 20261031 ZJH 设一轮结束钩子

    // ---------------- 20261015 ZJH Q13c-T2：开放结果清单（设计 2026-10-15-quartz-q13c-interface-design R7，尾部追加） ----------------
    // 构造时从本工位流程读出（凡是从工位定义建的运行器都有，不靠装配器每处记得注入）；改开放标记时装配器经方案回调热换（锁内换，下一轮生效）。
    // 每轮打完显示包、回复与发布之前按它从结果表抄值进 RunRecord::vecExposed；超时记录带整份清单、标志全 0（本轮没算）
    void setExposedResults(const QVector<ExposeItem>& vecItems);  // 20261015 ZJH 热换开放结果清单（锁内换，下一轮生效）
    QVector<ExposeItem> exposedResults() const;  // 20261015 ZJH 读此刻的开放结果清单（锁内拷贝；用例与装配器核对用）

    // ---------------- 20261109 ZJH CPK 统计 P2：随件落盘的数（设计 2026-11-09-quartz-cpk-design.md §4「P2 定」，尾部追加） ----------------
    // 两组，各是一份**不可变快照**、原子换（工位线程每轮只原子读两个指针，不取锁；换的一方整份换掉、从不改快照本身）：
    //   · 固定组：对位工位的对位结果键（AssemblyAssembler 装配时注入；检测工位为空）；
    //   · 选中组：被选进统计项的工具字段——构造时按工位定义里的统计项读（凡是从工位定义建的运行器都有），之后改统计项经方案回调热换（不重装产线，下一轮生效）。
    // 每轮打完显示包（工位判定已定）、回复与发布之前按两组从结果表抄进 RunRecord::mapVals（先固定组、后选中组）；超时 / 漏检记录不抄
    void setFixedRecordValues(const RecordValueSpecs& vecSpecs);      // 20261109 ZJH 换固定组（中毒后直接返回）
    void setSelectedRecordValues(const RecordValueSpecs& vecSpecs);   // 20261109 ZJH 换选中组（同上；与此刻那份逐字相同就不换）
    RecordValueSpecs fixedRecordValues() const;                       // 20261109 ZJH 此刻的固定组（用例核对）
    RecordValueSpecs selectedRecordValues() const;                    // 20261109 ZJH 此刻的选中组（用例核对）

    // ---------------- 20261015 ZJH Q13d-T1：会话覆盖（设计 2026-10-15-quartz-q13d-single-job-results-design R10 / R13，尾部追加） ----------------
    // PLC 迭代参数落在这里：一组「节点、键、值」，工位线程下一轮开跑前应用一次，之后一直生效到换掉 / 清掉（空组）——不是每轮应用 + 恢复
    // （模板类工具改参会重建模型，每轮两次重建拖垮节拍）。不写方案、不写镜像、不进 setParam 的待应用队列、不记审计。
    // 热更新（setParam）、请求运行的临时参数、重启回放都以「镜像 ⊕ 会话覆盖」为底，不会把覆盖冲掉。
    // 调用线程同步核（同 requestRun 闸门二：节点在、键是该类型声明过的、合并镜像后过得了规格；**被钳了也算不过**——迭代参数要无损，照 MERLIC）；
    // 不过返回假、*pErr 写原因、什么都不改。中毒返回假。没在跑时存下，start 时应用
    bool setSessionOverrides(const QVector<RunOverride>& vecOverrides, QString* pErr);
    QVector<RunOverride> sessionOverrides() const;   // 20261015 ZJH 此刻的会话覆盖（锁内拷贝；中毒返回空）
    // 20261015 ZJH 只给用例：会话覆盖累计应用到节点上几次（每个节点算一次；核「设一次只应用一次」）
    quint64 sessionApplyCountForTest() const { return m_nSessionApplies.load(); }

    // ---- 20261021 ZJH HC13-P3（设计 docs/superpowers/specs/2026-10-21-quartz-hc13-audit-hardening-design.md R3-1 / R3-2）：漏检记录 ----
    // 硬触发工位（相机触发线来一个信号出一帧，**一帧就是一件**、没有人在等它）：帧在本工位队列里被挤掉（满了丢最旧）或过期丢掉，
    // 这一件就没检——原来只是队列计数加 1，PLC 那头等不到这一件的结果。打开后：每丢一帧，工作线程在下一轮取帧之前按件序补发一条
    // **漏检记录**（bMissed、无帧、NG、带被丢那一帧的件号），走全部既有出口（界面判 NG、PLC 结果区 NG、落库一行、主从）。
    // 只对硬触发、单帧（没有采集序列）的工位生效，别的触发方式传真也当假（软触发 / IO / 同步触发每次都在等帧，丢了有超时记录）。
    // 20261021 ZJH 评审 B-I4：IO 触发工位也开——它的「丢」不在队列里，而在触发被拒（IO 沿来时上一件还没检完，softTrigger 回假，这一件没拍），
    // 见 noteTriggerRejected；IO 工位不装队列观察者（帧都是被接下的触发拍的，有人在等）。
    // 组合根在装配之后按「出结果的工位」打开；缺省关（无头、用例行为不变）。任意时刻可调
    void setMissedPartRecords(bool bOn);
    bool missedPartRecords() const { return m_bMissedRecords.load(); }  // 20261031 ZJH 漏检记录开没开
    // 20261021 ZJH HC13-P3（评审 B-I4）：IO 触发被拒（装配器的 IO 沿处理里 softTrigger 回假、而工位在跑）——记一条待发的漏检（原因「触发被拒」），
    // 工作线程下一轮开头发。任意线程可调（IO 插件线程）；没打开 / 不是 IO 触发工位时什么都不做。nPartNo = 这一下挂的件号（不知道 = 0）
    void noteTriggerRejected(quint64 nPartNo);

private:
    class Worker;  // 20261031 ZJH 工作线程的实现类
    friend class Worker;  // 20261031 ZJH 工作线程要访问私有成员
    void loopOnce();                                  // 工作线程：一轮
    bool armImpl(quint64 nPartNo, bool bFire);        // 20261015 ZJH Q13d 评审 B-I1：softTrigger / armTrigger 共用（bFire = 上膛后戳不戳）
    void applyPendingParams();                        // 工作线程
    // 工作线程。20261029 ZJH 全仓审核 A2-4：nTriggerPartNo = 这一轮触发挂的件号，由调用方在放等帧位的请求锁里取走后传进来
    //（claimFrame / runCaptureSequence；连续 / 硬触发传 0）；帧上有号以帧为准、请求那一轮用请求自己的号
    void runOne(const abi::FramePtr& pFrame, quint64 nTriggerPartNo);
    // 工作线程：软触发超时。20261026 ZJH P2-c1：strMissing = 多相机工位没凑齐时缺的相机（日志与请求回复点名）；
    // 20261029 ZJH 全仓审核 A2-4：nPartNo = 这一条超时记录的件号（原 nPartNoHint）——软触发类由调用方在判超时 / 放等帧位的请求锁里取走后传进来，
    // 连续 / 硬触发的不齐组传组里帧上的件号；请求超时仍以请求自己的号为准。放第一个参数、不给缺省：每个调用点都得想清楚件号从哪来
    void publishTimeout(quint64 nPartNo, const QString& strMissing = QString());
    void runCaptureSequence();                        // 20260929 ZJH M9 C6c 工作线程：多帧采集按步改参 → 触发 → 收帧，收齐拼组跑一轮，否则记超时
    void publish(const RunRecord& rec);               // 20261031 ZJH 把一条记录交给发布回调
    void notifyRunDone(const RunRecord& rec);         // 20261010 ZJH Q1 装配：一轮结束钩子（回复与发布之前）

    StationDef                                 m_def;  // 20261031 ZJH 工位定义（参数镜像另存）
    ToolRegistry&                              m_registry;  // 20261031 ZJH 算子注册表，建流程时用
    int                                        m_nHalconThreads;  // 20261031 ZJH 工位线程给 HALCON 的线程数
    std::unique_ptr<FrameQueue>                m_pQueue;          // 20261031 ZJH 本工位的帧队列
    // 20260913 ZJH M5：本工位的标定。用 unique_ptr 而不是按值——CalibTable 的完整类型只在 .cpp 里要，
    // 头文件保持不引 CalibTable.h（它带 HalconCpp 与 QJson，没必要让所有包含本头的翻译单元都背上）
    CalibSet                                   m_calibs;   // 20261111 ZJH P4：本工位全部相机的标定 + 节点 → 来源相机
    std::unique_ptr<FlowInstance>              m_pFlow;             // 20260903 ZJH start 时在调用线程建，之后只有工作线程碰
    std::unique_ptr<foundation::WorkerHost>    m_pHost;             // 20261031 ZJH 承载工位线程的宿主，负责看门狗与强杀
    mutable QMutex                             m_mutex;             // 20260903 ZJH 护 m_publisher、m_triggerFn、m_stats、m_vecPending、m_mapParamMirror、m_pHost
    QMutex                                      m_lifecycleMutex;    // 20260903 ZJH 串行化 start/stop 全程（含 join）；工作线程从不取它，不会死锁
    RecordPublisher                            m_publisher;          // 20261031 ZJH 记录发布回调
    TriggerFn                                  m_triggerFn;       // 20261031 ZJH 软触发函数
    CaptureStepFn                              m_captureStepFn;   // 20260929 ZJH M9 C6c：受 m_mutex 保护（同 m_triggerFn）
    NodeStartFn                                m_nodeStartFn;     // 20261010 ZJH Q1 装配：节点开始钩子（受 m_mutex 保护，每轮锁内拷一次）
    RunDoneFn                                  m_runDoneFn;       // 20261010 ZJH Q1 装配：一轮结束钩子（同上）
    QVector<ExposeItem>                        m_vecExposes;      // 20261015 ZJH Q13c-T2：开放结果清单（受 m_mutex 保护，每轮锁内拷一次）
    // 20261109 ZJH CPK 统计 P2：随件落盘的数的两组快照（原子读写，不受 m_mutex 保护——工位线程每轮只读指针，换的一方整份换）
    std::atomic<std::shared_ptr<const RecordValueSpecs>> m_pFixedVals;      // 20261109 ZJH 固定组（对位结果键）
    std::atomic<std::shared_ptr<const RecordValueSpecs>> m_pSelectedVals;   // 20261109 ZJH 选中组（被选进统计项的工具字段）
    StationStats                               m_stats;           // 20261031 ZJH 工位统计计数（受 m_mutex 保护）
    // 20261007 ZJH P2 收口 M2：一份待应用的参数（节点、已校验值集、入队序号）
    struct PendingParams {
        QString       strNode;    // 20261007 ZJH 节点
        abi::ParamSet params;     // 20261007 ZJH 已校验的整套值
        quint64       nSeq = 0;   // 20261007 ZJH 入队序号
    };
    QVector<PendingParams>                     m_vecPending;        // 待应用的（节点，已校验值集，20261007 ZJH 加入队序号）
    quint64                                    m_nParamQueuedSeq = 0;   // 20261007 ZJH P2 收口 M2：最近一份入队的序号（m_mutex）
    quint64                                    m_nParamFailedSeq = 0;   // 20261007 ZJH 最近一份应用失败的序号（m_mutex；0 = 没失败过）
    QString                                    m_strParamFailed;        // 20261007 ZJH 那一份失败的原因（m_mutex）
    std::atomic<quint64>                       m_nParamAppliedSeq{0};   // 20261007 ZJH 工作线程已应用到的序号
    QMap<QString, abi::ParamSet>               m_mapParamMirror;    // 20260903 ZJH 每节点当前生效值的镜像：setParam 在调用线程校验用
    // 20260913 ZJH M4-P4：通信访问，由装配层注入。裸指针不持有所有权，见 setCommAccess 的注释
    abi::ICommAccess*                          m_pComm = nullptr;
    std::atomic<quint64>                       m_nCurrentPartNo{0};   // 20261011 ZJH Q2d：本轮件号（见 currentPartNo）
    std::atomic<bool>                          m_bStop{false};      // 20260903 ZJH 兼作 RunContext::pStop（20261005 ZJH P1-4A 起 rc.pStop 改指 m_bRunAbort，stop() 两个都置）
    std::atomic<bool>                          m_bRunning{false};   // 20261031 ZJH 工位线程是否在跑
    std::atomic<bool>                          m_bPoisoned{false};  // 20260903 ZJH 工作线程被强杀过：m_mutex 可能永远拿不到，见类注释
    std::atomic<bool>                          m_bWaitingFrame{false};  // 20261031 ZJH 已上膛、正在等帧
    std::atomic<qint64>                        m_nWaitDeadlineUs{0};    // 20261031 ZJH 等帧截止时刻（单调时钟微秒）
    std::atomic<quint64>                       m_nRunSeq{0};            // 20261031 ZJH 工位内运行序号，单调递增
    // 20260913 ZJH HC6-T5：本次软触发挂的件号，被随后那一轮取走（exchange 成 0，只用一次）。
    // 与 m_nWaitDeadlineUs 一样在置等帧位**之前**写：工作线程只有看到 waiting=true 才会去读它
    // （20261011 ZJH Q2d 评审 A-C1：softTrigger 在请求锁里判忙再写——忙的时候一个字节都不写）
    // 20261029 ZJH 全仓审核 A2-4：「取走」也在请求锁里、放等帧位**之前**做（claimFrame 认领帧、loopOnce 判超时、runCaptureSequence 收组），
    // 随帧 / 随超时传下去——原来放位之后才在 runOne / publishTimeout 里取，中间来的下一次触发会改写它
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

    // ---------------- 20261005 ZJH BV 对位 P1-4A：按请求跑一轮的内部状态（尾部追加） ----------------
    // 一个已上膛 / 正在处理的请求：入参、回调、上膛时刻、等帧截止时刻（各请求自带截止，不与 softTrigger 共用 m_nWaitDeadlineUs——
    // 一次撞上来的 softTrigger 抢位失败前会改写那个原子量，不能让它把请求的截止时间挪掉）
    struct PendingRun {
        RunRequest req;               // 20261005 ZJH 入参原样
        RunReplyFn fnReply;           // 20261005 ZJH 回复回调
        qint64     nArmTsUs = 0;      // 20261005 ZJH 上膛时刻：早于它的帧是陈帧
        qint64     nDeadlineUs = 0;   // 20261005 ZJH 等帧截止时刻
    };
    // 20261005 ZJH 工作线程：认领刚弹出的一帧（软触发类工位：核对等帧位与陈帧、把上膛的请求挪成「正在跑」；所有工位：在请求锁里复位本轮中止标志）。
    // 返回假 = 这一帧不跑（陈帧 / 等待已被取消），调用方丢掉它
    // 20261029 ZJH 全仓审核 A2-1 / A2-4：陈帧判定对普通上膛（softTrigger / armTrigger）也做（按 m_nArmTsUs）；认领成功时把软触发挂的件号
    // 在锁里取走写进 *pPartNo（没有 / 不是软触发类 = 0），调用方随帧传给 runOne
    bool claimFrame(const abi::FramePtr& pFrame, bool bSoftware, quint64* pPartNo);
    void resetRunAbort();                                   // 20261005 ZJH 工作线程：请求锁里把本轮中止标志复位成「工位是否在停」
    void finishRunningRequest();                            // 20261005 ZJH 工作线程：一轮（或一次超时）收尾，放掉「正在跑」的请求
    // 20261005 ZJH 临时参数：按节点合并成「镜像值 + 覆盖键」整套，依次应用；pApplied 记下已经应用过的节点（失败时也要恢复它们）
    bool applyOverrides(const QVector<RunOverride>& vecOverrides, QStringList* pApplied, QString* pErr);
    void restoreOverrides(const QStringList& lstNodes);     // 20261005 ZJH 用镜像值把这些节点恢复回去
    // 20261005 ZJH 调回复回调（锁外调、兜住异常）。pTable 非空时按 lstCaptureNodes 拷标量与基准
    static void deliverReply(PendingRun& run, RunOutcome outcome, const QString& strErr, const RunRecord& rec, const abi::ResultTable* pTable);

    // 20261005 ZJH 护 m_optArmed、m_nRunningReqId，以及「请求与工位线程之间」的等帧位转移、m_bRunAbort 的写入。
    // 与 m_mutex 分开：工位线程每帧都要进一次，不该和 setParam / stats 抢同一把锁；两把锁从不嵌套
    QMutex                                     m_reqMutex;
    QWaitCondition                             m_condArmed;           // 20261013 ZJH Q10a-T5b 上膛 / 停机时叫醒空闲的工作线程（配 m_reqMutex）
    std::optional<PendingRun>                  m_optArmed;            // 20261005 ZJH 已上膛、还在等帧的请求（m_reqMutex）
    quint64                                    m_nRunningReqId = 0;   // 20261005 ZJH 正在跑的请求号，0 = 当前一轮不属于任何请求（m_reqMutex）
    std::optional<PendingRun>                  m_optRunning;          // 20261005 ZJH 正在跑的请求本体：只有工作线程碰（runOne / publishTimeout 读）
    // 20261005 ZJH 本轮中止标志，就是 RunContext::pStop 指向的那个：stop() 与 abortRequest() 都置它，工作线程每轮开跑前在 m_reqMutex 里复位。
    // 原来 rc.pStop 指向 m_bStop（整个工位的停止），没法只取消一轮
    std::atomic<bool>                          m_bRunAbort{false};
    std::atomic<quint64>                       m_nStaleDropped{0};    // 20261005 ZJH 陈帧丢弃计数（工作线程写、stats() 读进 StationStats::nStaleDropped）

    // ---------------- 20261015 ZJH Q13d-T1：会话覆盖的内部状态（尾部追加） ----------------
    void applySessionIfDirty();                                   // 20261015 ZJH 工作线程：会话覆盖换过就把涉及的节点按「镜像 ⊕ 会话」应用一次
    abi::ParamSet effectiveParamsLocked(const QString& strNode) const;   // 20261015 ZJH 镜像 ⊕ 会话覆盖（调用方持 m_mutex）
    QVector<RunOverride>                       m_vecSession;          // 20261015 ZJH 会话覆盖（m_mutex）
    bool                                       m_bSessionDirty = false;   // 20261015 ZJH 会话覆盖换过、工位线程还没应用（m_mutex）
    QStringList                                m_lstSessionApplied;   // 20261015 ZJH 流程实例里此刻带着会话覆盖的节点（工作线程独占；start 时线程没起，调用线程写）
    std::atomic<quint64>                       m_nSessionApplies{0};  // 20261015 ZJH 会话覆盖累计应用的节点次数（用例看）

    // ---------------- 20261021 ZJH HC13-P3：漏检记录的内部状态（尾部追加） ----------------
    // 20261021 ZJH 一帧被丢时记下的身份（帧本身不留：池块当场还回去）
    struct MissedFrame {
        quint64            nFrameId = 0;   // 20261021 ZJH 帧号
        quint64            nPartNo = 0;    // 20261021 ZJH 件号（帧上的；0 = 未知）
        qint64             nTsUs = 0;      // 20261021 ZJH 帧时刻
        abi::TriggerSource source = abi::TriggerSource::Hardware;   // 20261021 ZJH 触发源
        bool               bExpired = false;   // 20261021 ZJH 过期丢的（假 = 满了挤掉的）
        int                nKind = 1;          // 20261021 ZJH 原因（RunRecord::nMissedKind：1 队列丢、2 触发被拒）
    };
    void noteMissed(const abi::FramePtr& pFrame, bool bExpired);   // 20261021 ZJH 推帧线程（相机采集线程）：记一笔
    void publishMissed();                                           // 20261021 ZJH 工作线程：把记下的逐条发成漏检记录
    static constexpr int                       kMaxPendingMissed = 256;   // 20261021 ZJH 待发上限（超了只计数：采集侧在洪水里，不让它攒内存）
    QMutex                                     m_missedMutex;         // 20261021 ZJH 护下面两项（推帧线程写、工作线程取）
    std::deque<MissedFrame>                    m_deqMissed;           // 20261021 ZJH 待发的漏检
    quint64                                    m_nMissedOverflow = 0;  // 20261021 ZJH 超了上限没记下身份的条数
    std::atomic<bool>                          m_bMissedRecords{false};   // 20261021 ZJH 漏检记录开没开（已按触发方式过滤）

    // ---------------- 20261026 ZJH P2-c1：多相机凑组（设计 docs/superpowers/specs/2026-10-26-quartz-p2c-multicam-design.md 裁定 P2c-2，尾部追加） ----------------
    // 工位有两台及以上相机（相机来源、不是多帧采集）时，出队的帧按相机放进一组，每台都有一帧了才跑一轮（主帧挂上同组其它几台的）。
    // 软触发类：组属于一膛（上膛换了清组、早于上膛的帧是陈帧），截止时没齐 = 一条无帧 NG、点名缺哪台；
    // 连续 / 硬触发：同一台再来一帧换掉旧的，组里第一帧放了超过 max(1 s, 等帧超时) 还不齐 = 一条无帧 NG（不让一台坏相机把工位卡死）
    // 20261026 ZJH 评审 S2：硬触发一帧就是一件——这台的槽里已有上一件的帧（上一件另几台丢了）、或件号对不上，先把组里那一件按无帧 NG 出掉再开新组；
    // 已按 NG 出过的那一件晚到的帧丢掉（同一件不记两条）
    abi::FramePtr collectGroup(const abi::FramePtr& pFrame, bool bSoftware);   // 20261026 ZJH 工作线程：放进组；齐了返回组帧，没齐 / 丢掉返回空
    QStringList groupMissing() const;                                         // 20261026 ZJH 工作线程：组里还缺哪几台（同凑组相机表序）
    quint64 groupPartNo() const;                                              // 20261026 ZJH 工作线程：组里帧上的件号（第一个有号的；0 = 都没号）
    void resetGroup();                                                        // 20261026 ZJH 工作线程（start 时调用线程）：清组、池块还回去
    void flushGroup();                                                        // 20261026 ZJH 工作线程：组里有帧就按无帧 NG 出掉（点名缺哪台、带件号）、清组
    void expireOldGroup();                                                    // 20261026 ZJH 工作线程：连续 / 硬触发的不齐组放太久就出无帧 NG
    QStringList                                m_lstRoutes;            // 20261111 ZJH 多图像源（文件 / 文件夹）工位的各路图像源节点名（imageSourceRoutesOf，流程顺序；构造时定，之后只读；空 = 不分路）
    QStringList                                m_lstDiskRoutes;        // 20261111 ZJH 混合工位（相机来源 + 启用着的读盘图像源）的读盘路节点名（diskRoutesOfCameraStation，流程顺序；构造时定，之后只读；空 = 不是混合工位）
    bool                                       m_bGroupCams = false;   // 20261026 ZJH 要不要凑组（构造时按工位定义定，之后只读）
    QStringList                                m_lstGroupCams;         // 20261026 ZJH 凑组的相机（stationTriggerCameras：去空去重；构造时定，之后只读）
    std::vector<abi::FramePtr>                 m_vecGroup;             // 20261026 ZJH 组：与 m_lstGroupCams 同序，空 = 那台还没到（工作线程独占）
    quint64                                    m_nLastFlushedPartNo = 0;   // 20261026 ZJH 最近一次按 NG 出掉的那一件（晚到的帧认它丢掉；工作线程独占）
    int                                        m_nGroupHave = 0;       // 20261026 ZJH 组里已有几台（工作线程独占）
    qint64                                     m_nGroupFirstUs = 0;    // 20261026 ZJH 组里第一帧放进来的时刻（nowUs；0 = 组空；工作线程独占）
    qint64                                     m_nGroupArmUs = 0;      // 20261026 ZJH 组属于哪一膛（上膛时刻；工作线程独占）
    std::atomic<qint64>                        m_nArmTsUs{0};          // 20261026 ZJH 最近一次上膛时刻（armImpl / requestRun 在请求锁里写，工作线程读；20261029 ZJH 普通上膛的陈帧判定也按它）
};

}
