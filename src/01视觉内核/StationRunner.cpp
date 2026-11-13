#include "StationRunner.h"
#include "CalibTable.h"
#include "CheckItem.h"
#include "Clock.h"
#include "CpkConfig.h"      // 20261109 ZJH CPK 统计 P2：构造时按统计项读选中的工具字段（cpkFieldValueSpecs）
#include "CrashGuard.h"
#include "FrameBuilder.h"   // 20260929 ZJH M9 C6c：buildFrameGroup（多帧采集拼帧组）
#include "HalconEngine.h"
#include "LatencyProbe.h"   // 20261014 ZJH Q12a-T1：工位侧的五个打点（取出、认领、流程前后、回复前）
#include "Logger.h"
#include "Overlay.h"
#include "ResultTable.h"
#include "SolutionInterface.h"   // 20261015 ZJH Q13c-T2：开放结果清单（读流程）与抄值
#include "StationFrameSource.h"  // 20261026 ZJH P2-c1：相机来源的工位才凑组
#include <algorithm>   // 20261026 ZJH P2-c1：std::max
#include <limits>      // 20261109 ZJH CPK 统计 P2：随件落盘的数转不成数时写 NaN
#include <QDateTime>   // 20260927 ZJH ① 结果落库：RunRecord::nWallMs
#include <QSet>        // 20261005 ZJH BV 对位 P1-4A：回传节点集合
#include <QThread>
#include <QTimer>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

// 20260903 ZJH 工作线程对象：onStarted 设 HALCON 线程预算并启动自驱动循环；用 singleShot(0) 链式调度而不是死循环，
// 让事件循环能处理 invoke 与 quit（spec §4.4）
class StationRunner::Worker : public foundation::WorkerBase {
public:
    Worker(StationRunner* pOwner, const QString& strName) : WorkerBase(strName), m_pOwner(pOwner) {}  // 20261031 ZJH 记下所属运行器，线程名用工位名
    // 20261031 ZJH 工作线程起来后：设 HALCON 线程预算，再启动自驱动循环
    void onStarted() override {
        QString strErr;  // 20261031 ZJH 设线程预算失败的原因
        if (!HalconEngine::setThreadNum(m_pOwner->m_nHalconThreads, &strErr)) QZ_LOGW("StationRunner", QStringLiteral("%1 setThreadNum: %2").arg(name(), strErr));  // 20261031 ZJH 设不上只记警告，照样跑
        scheduleNext();  // 20261031 ZJH 排第一拍
    }
    void onStopping() override { m_bStopping = true; }  // 20261031 ZJH 收到停止：不再排下一拍
private:
    // 20261031 ZJH 排下一拍：零延时定时器链式调度，事件循环得以处理退出
    void scheduleNext() {
        if (m_bStopping || stopRequested()) return;     // 20261031 ZJH 停止中或已被要求停：不再排
        QTimer::singleShot(0, this, [this] { beat(); m_pOwner->loopOnce(); scheduleNext(); });  // 20261031 ZJH 一拍 = 喂狗、跑一轮、再排下一拍
    }
    StationRunner* m_pOwner;  // 20261031 ZJH 所属运行器（不持有）
    bool           m_bStopping = false;  // 20261031 ZJH 收到停止后置真
};

// 20261031 ZJH 构造：记定义与注册表，HALCON 线程数至少 1，建帧队列
StationRunner::StationRunner(const StationDef& def, ToolRegistry& registry, int nHalconThreads)
    : m_def(def), m_registry(registry), m_nHalconThreads(nHalconThreads < 1 ? 1 : nHalconThreads)
    , m_pQueue(makeFrameQueue(def.nQueueCapacity, def.nQueueMaxAgeMs)) {
    // 20260913 ZJH M5：按工位定义加载标定，这里是 RunContext::pCalib 的**唯一生产来源**。
    // 放构造函数而不是 start()：标定是这个工位的静态属性，start/stop 反复来回不该反复读盘；
    // 而且界面在工位还没跑起来时就要能问「这一站标了没有」（calibration() != nullptr）。
    //
    // 加载失败**不让装配失败**，只记一条 Warn：整条产线不该因为一个工位的标定文件坏了就起不来，
    // 其余工位（很多是不需要物理单位的，比如只读码、只判有无）照样该能跑。真正受影响的是
    // 像素转物理这类节点——它们拿不到标定会各自报 ConfigError，那句话直接指向病因，
    // 比在装配期给一句笼统的「方案加载失败」有用得多
    // 20261111 ZJH P4（多路检测工位每台相机各自一份标定）：按相机装全部标定文件（主相机 = strCalibration，其余 = mapCameraCalibrations），
    // 并沿流程算出每个节点的来源相机；加载失败 / 不可用只记日志，不让装配失败（日志在 CalibSet::assemble 里）
    m_calibs.assemble(def, paramSpecsOf(registry));   // 20261111 ZJH P4：规格来源 = 注册表（引用解析按引擎同一口径）
    // 20261015 ZJH Q13c-T2（设计 R7）：开放结果清单从本工位流程读出——放构造函数：凡是从工位定义建的运行器都有，不靠装配器每处记得注入；
    // 之后改开放标记由装配器经方案回调热换（setExposedResults）
    QStringList lstExposeWarn;   // 20261015 ZJH Q13c 评审 B-I3：读不了的开放项（以后版本写的、手改坏的）——记日志，不再静默
    m_vecExposes = exposesRunnableOn(flowResultExposes(def.strName, def.flow, &lstExposeWarn), def.flow, registry);  // 20261015 ZJH 从本工位流程读开放结果，再按这份流程与注册表筛掉抄不到的
    for (const QString& strWarn : lstExposeWarn) QZ_LOGW("Station", QStringLiteral("工位 %1：%2").arg(def.strName, strWarn));   // i18n: skip（日志）
    // 20261109 ZJH CPK 统计 P2：随件落盘的两组。固定组先放空（对位工位由装配器注入）；选中组按工位定义里的统计项读——
    // 同开放结果：凡是从工位定义建的运行器都有，之后改统计项由装配器经方案回调热换（setSelectedRecordValues）
    m_pFixedVals.store(std::make_shared<const RecordValueSpecs>());                          // 20261109 ZJH 固定组：空
    m_pSelectedVals.store(std::make_shared<const RecordValueSpecs>(cpkFieldValueSpecs(def)));   // 20261109 ZJH 选中组：这个工位此刻选中的工具字段
    // 20261026 ZJH P2-c1（裁定 P2c-2）：相机来源、两台及以上相机、不是多帧采集（那是一台拍 N 步）——要凑组。文件 / 文件夹来源的帧来自节拍器、不分相机。
    // 评审 m3：相机表去空去重（同名两次时原来第二个槽永远空、持续超时）——与装配器戳的、体检戳的同一张表
    const QStringList lstTrig = stationTriggerCameras(def);   // 20261026 ZJH 一次触发要戳的相机
    m_bGroupCams = lstTrig.size() > 1;                        // 20261026 ZJH 两台及以上才凑
    if (m_bGroupCams) {  // 20261031 ZJH 要凑组：记相机表并按相机数备好空位
        m_lstGroupCams = lstTrig;                                          // 20261026 ZJH 凑组相机表
        m_vecGroup.resize(static_cast<size_t>(m_lstGroupCams.size()));    // 20261026 ZJH 同序的空位
    }
    m_lstRoutes = imageSourceRoutesOf(def);   // 20261111 ZJH 多图像源（文件 / 文件夹）工位的各路：显示帧每一路出一份（单图像源 / 相机工位为空表，老行为）
    m_lstDiskRoutes = diskRoutesOfCameraStation(def);   // 20261111 ZJH 混合工位的读盘路：相机帧当主帧、读盘图挂同组帧（纯相机 / 纯读盘 / 对位工位为空表，老行为）
}

const abi::ICalibView* StationRunner::calibration() const { return m_calibs.primary(); }  // 20261031 ZJH 本工位标定（20261111 ZJH P4：主相机那一份），没有为空
// 20261111 ZJH P4：某台相机的标定（空 / 主相机 = 主相机那一份），没有为空
const abi::ICalibView* StationRunner::calibrationOf(const QString& strCamera) const { return m_calibs.tableOf(m_def.calibKeyOf(strCamera)); }
// 20261111 ZJH P4：某个节点此刻该用的标定绑定（来源相机、标定、不能给的原因）
abi::CalibBinding StationRunner::calibBindingOf(const QString& strNode) const { return m_calibs.bindingOf(strNode); }

StationRunner::~StationRunner() { stop(); }      // 20261031 ZJH 析构先停工作线程

// 20261031 ZJH 起工位线程：建流程实例、回放热更新与会话覆盖、清队列、起线程
bool StationRunner::start(QString* pErr) {
    QMutexLocker lifecycle(&m_lifecycleMutex);   // 20260903 ZJH Ruling 7：start/stop 全程互斥（含 join），工作线程从不取它，不会死锁
    // 20260903 ZJH 终审建议 4：上一次 stop() 是强杀收场的，被杀线程可能正持着 m_mutex，下面任何取锁的动作都会永久
    // 挂住（连这把生命周期锁一起赔进去）。宁可在这里明确拒绝，让上层看见「需重启进程」，也不要挂死在锁上
    if (m_bPoisoned.load()) { if (pErr) *pErr = QCoreApplication::translate("StationRunner", "工位已被强制终止，需重启进程"); return false; }
    if (m_bRunning.load()) { if (pErr) *pErr = QStringLiteral("already running"); return false; }  // 20261031 ZJH 已在跑：拒绝
    auto pFlow = std::make_unique<FlowInstance>();  // 20261031 ZJH 新的流程实例
    if (!FlowEngine::instantiate(m_def.flow, m_registry, *pFlow, pErr)) return false;              // 20261031 ZJH 按流程定义与注册表实例化，失败原因写进 pErr
    // 20260903 ZJH Ruling 8：把上一轮 setParam 生效过的值集回放到这个新实例上，重启不能悄悄丢掉热更新（spec §5.6「下一轮生效」
    // 一直生效到下次改，不是到下次重启）；持久化进方案文件是 Task 5 的事，这里只保证同进程内 stop()+start() 不丢刚生效的值。
    // FlowEngine::applyParams 校验通过后会把值写回 inst.flow 节点的 params 快照（见 FlowEngine.cpp），所以下面重建镜像时
    // 会自然带上这些回放值，不需要再手工塞回镜像；首次 start 时镜像是空的，回放循环什么也不做
    QMap<QString, abi::ParamSet> mapPrevMirror;
    { QMutexLocker locker(&m_mutex); mapPrevMirror = m_mapParamMirror; }  // 20261031 ZJH 锁内拷出上一段运行的参数镜像
    // 20261031 ZJH 逐节点把上一段生效过的参数回放到新实例
    for (auto it = mapPrevMirror.constBegin(); it != mapPrevMirror.constEnd(); ++it) {
        QString strReplayErr;  // 20261031 ZJH 回放失败原因
        if (!FlowEngine::applyParams(*pFlow, it.key(), it.value(), &strReplayErr)) QZ_LOGW("StationRunner", QStringLiteral("%1 重启回放 %2 失败：%3").arg(m_def.strName, it.key(), strReplayErr));  // 20261031 ZJH 回放失败只记警告
    }
    {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 镜像归 m_mutex 保护
        m_mapParamMirror.clear();       // 20261031 ZJH 按新实例重建镜像
        for (const FlowNode& n : pFlow->flow.nodes) m_mapParamMirror.insert(n.strName, n.params);   // 实例化后的生效值（已含上面回放的热更新值）
        m_vecPending.clear();           // 20261031 ZJH 待应用队列清掉（值已在镜像里）
        m_nParamAppliedSeq.store(m_nParamQueuedSeq);   // 20261007 ZJH P2 收口 M2：清掉的那些已随镜像回放进新实例，算应用过
    }
    // 20261015 ZJH Q13d-T1：会话覆盖（PLC 迭代参数）在镜像重建之后应用到新实例——重启不丢；先应用的话 applyParams 会把临时值写回节点快照、混进镜像
    {
        QStringList lstSessionNodes;   // 20261015 ZJH 会话覆盖涉及的节点（按首次出现）
        QHash<QString, abi::ParamSet> mapSessionSets;   // 20261015 ZJH 节点 → 镜像 ⊕ 会话
        {
            QMutexLocker locker(&m_mutex);   // 20261015 ZJH 会话与镜像归 m_mutex
            for (const RunOverride& ov : m_vecSession) {   // 20261015 ZJH 逐条记节点
                if (!lstSessionNodes.contains(ov.strNode)) lstSessionNodes << ov.strNode;   // 20261015 ZJH 每个节点一份
            }
            for (const QString& strNode : lstSessionNodes) mapSessionSets.insert(strNode, effectiveParamsLocked(strNode));   // 20261015 ZJH 合并好的整套值
            m_bSessionDirty = false;   // 20261015 ZJH 这里就应用了，工位线程不用再应用一遍
        }
        for (const QString& strNode : lstSessionNodes) {   // 20261015 ZJH 逐个节点应用到新实例
            QString strSessErr;   // 20261015 ZJH 应用失败原因
            if (!FlowEngine::applyParams(*pFlow, strNode, mapSessionSets.value(strNode), &strSessErr))   // 20261015 ZJH 把合并好的整套值应用到新流程实例；失败只记日志
                QZ_LOGW("StationRunner", QStringLiteral("%1 重启时会话覆盖 %2 应用失败：%3").arg(m_def.strName, strNode, strSessErr));   // 20261015 ZJH 设的时候核过，这里失败只可能是算子自己的问题
            m_nSessionApplies.fetch_add(1);   // 20261015 ZJH 计一次（用例看）
        }
        m_lstSessionApplied = lstSessionNodes;   // 20261015 ZJH 线程还没起：调用线程写
    }
    m_pFlow = std::move(pFlow);                  // 20261031 ZJH 新实例交给工位
    m_calibs.refreshOrigins(m_pFlow->flow);      // 20261111 ZJH P4 评审 S2：回放过热更新 / 会话覆盖的实例流程里引用可能已变，按它重算「节点 → 来源相机」
    m_bStop.store(false);                        // 20261031 ZJH 放回停止标志
    m_bWaitingFrame.store(false);         // 20261031 ZJH 没有在等帧
    std::optional<PendingRun> optStale;   // 20261006 ZJH 评审 F3：上一次运行期残留的上膛请求（理论上没有；有就回 Aborted，不静默丢）
    {
        // 20261005 ZJH BV 对位 P1-4A：本轮中止标志随停止标志一起放回来；上膛表理论上已被 stop() 清空（回过 Aborted），
        // 这里再清一次只是兜底——上一次是强杀收场的话走不到这里（中毒闸在函数开头已拒）
        QMutexLocker reqLock(&m_reqMutex);   // 20261005 ZJH 请求锁：与 requestRun / abortRequest 的上膛、撤销互斥
        m_bRunAbort.store(false);   // 20261005 ZJH 新一轮运行：没有任何取消
        // 20261006 ZJH 评审 F3：残留的请求（requestRun 与 stop 交错时才可能出现）取出来回 Aborted——「返回真 ⇒ 恰好一次回复」不能在这里被静默打破
        if (m_optArmed) {
            optStale = std::move(m_optArmed);   // 20261006 ZJH 取走
            m_optArmed.reset();                 // 20261006 ZJH 上膛表清空
        }
        m_nRunningReqId = 0;        // 20261005 ZJH 没有正在跑的请求
    }
    // 20261006 ZJH 评审 F3：锁外回复（回调不可控），并记错误：这说明有调用方在 stop 期间上了膛
    if (optStale) {
        QZ_LOGE("StationRunner", QStringLiteral("%1 启动时发现上一次运行期残留的请求 %2，回 Aborted").arg(m_def.strName).arg(optStale->req.nReqId));   // 20261006 ZJH 记错误：有调用方在 stop 期间上了膛
        RunRecord rec;                                  // 20261006 ZJH 没有帧、没跑流程：只带工位名
        rec.strStation = m_def.strName;                 // 20261006 ZJH 工位名
        rec.source = triggerSourceOf(m_def.trigger);    // 20261006 ZJH 触发源标签
        deliverReply(*optStale, RunOutcome::Aborted, QCoreApplication::translate("StationRunner", "工位 %1 已停止，请求作废").arg(m_def.strName), rec, nullptr);   // 20261006 ZJH 回 Aborted
    }
    // 20260903 ZJH 终审 M7：restart() 只把停止标志放回来，队列里停机前残留的在途帧仍在。
    // 20261029 ZJH 全仓审核 A2-3（严重）：原注释说「停机瞬间已经采到的帧继续跑完、超龄的由 maxAgeMs 自动清掉兜底」——兜底不存在：
    // BoundedQueue 只在 push 时清过期，pop 不判帧龄，于是停机时没跑的帧下次 start 后不论多旧都会被跑、按旧件号发布，
    // 抢在相机第一帧之前（新一段运行开头冒出旧件号的结果，IO 结果脉冲 / 按序剔除错一位，同 stop 里补发漏检那段的口径）。
    // 改成：放开队列之前先清空。停机时没跑的帧不处理（同 HC13-P2 喊停后不再取帧的口径），清掉的按丢弃计（clear 的约定），
    // 「推入 = 取出 + 丢弃 + 过期 + 在队」照样恒等。此刻队列还关着（stop 关的；首次 start 时相机还没起），清的只会是上一段运行留下的
    const int nLeftover = m_pQueue->size();   // 20261029 ZJH 上一段运行留在队里的帧数（只为留痕）
    if (nLeftover > 0) QZ_LOGI("StationRunner", QStringLiteral("%1 启动时丢弃上一段运行没跑的 %2 帧").arg(m_def.strName).arg(nLeftover));   // 20261029 ZJH 现场追查「那几帧去哪了」
    m_pQueue->clear();     // 20261029 ZJH 清空（按丢弃计数）
    m_pQueue->restart();   // 20261029 ZJH 再放开：此后进来的都是这一段运行的帧
    resetGroup();          // 20261026 ZJH P2-c1：上一段运行没凑齐的组作废（线程还没起：调用线程写）
    m_nGroupArmUs = 0;     // 20261026 ZJH 组不属于任何一膛
    m_nLastFlushedPartNo = 0;   // 20261026 ZJH 新一段运行：没有按 NG 出过的件
    // 20261021 ZJH HC13-P3（评审 B-S1）：上一段运行留下的待发漏检清掉（stop 正常收场时已经补发过；强杀收场的留着也不能发）——新一段运行不出旧件号
    {
        QMutexLocker missedLock(&m_missedMutex);   // 20261021 ZJH 与推帧线程的记录互斥（此刻相机还没起，只是兜底）
        if (!m_deqMissed.empty() || m_nMissedOverflow > 0) {  // 20261031 ZJH 有残留的漏检才记一条
            QZ_LOGW("StationRunner", QStringLiteral("%1 启动时丢弃上一段运行没发出去的漏检 %2 条").arg(m_def.strName).arg(static_cast<qulonglong>(m_deqMissed.size() + m_nMissedOverflow)));  // 20261031 ZJH 说明丢了几条
        }
        m_deqMissed.clear();  // 20261031 ZJH 清掉待发漏检
        m_nMissedOverflow = 0;  // 20261031 ZJH 溢出计数清零
    }
    // 20260903 ZJH 终审 I5：心跳周期取工位配的 heartbeatMs，不再写死。原注释「循环每 ≤50 ms 喂一次」只在没帧可跑时
    // 成立——有帧时 beat() 之间隔的是一整轮流程（取帧 + 跑完 FlowEngine + 发布），也就是**喂狗间隔等于一轮流程的
    // 耗时**。周期定得比现场节拍短，看门狗就会每轮 Warn、十轮升 Alarm，工位一直红着，真报警反而没人信了
    auto pHost = std::make_unique<foundation::WorkerHost>(std::make_unique<Worker>(this, m_def.strName), m_def.nHeartbeatMs);
    if (!pHost->start()) {  // 20261031 ZJH 工作线程起不来：回滚
        // 20260903 ZJH 终审 M4：失败路径必须回滚到「从未 start 过」。上面 restart() 已经把队列放开、m_pFlow 也换了新的，
        // 而 m_bRunning 还是 false，stop() 会走 NotRunning 直接返回，队列从此再没人 stop——相机若已在推帧就一直堆到丢弃
        m_pQueue->stop();
        m_pFlow.reset();  // 20261031 ZJH 扔掉新建的流程实例
        if (pErr) *pErr = QStringLiteral("worker start failed");  // 20261031 ZJH 说明起线程失败
        return false;     // 20261031 ZJH 启动失败
    }
    { QMutexLocker locker(&m_mutex); m_pHost = std::move(pHost); }  // 20261031 ZJH 锁内交出线程宿主
    m_bRunning.store(true);  // 20261031 ZJH 标记在跑
    QZ_LOGI("StationRunner", QStringLiteral("%1 started, trigger=%2, nodes=%3").arg(m_def.strName, QLatin1String(triggerModeName(m_def.trigger))).arg(m_pFlow->order.size()));  // 20261031 ZJH 记启动信息：触发模式与节点数
    return true;             // 20261031 ZJH 启动成功
}

// 20261031 ZJH 只喊停不等：置停止与中止标志、叫醒等待、停队列
void StationRunner::requestStop() {
    QMutexLocker lifecycle(&m_lifecycleMutex);   // 20261021 ZJH 与 start / stop 串行（stop 持着它 join 时这里等它做完：那时本来就停了）
    if (!m_bRunning.load()) return;               // 20261021 ZJH 没在跑：什么都不做（stop 用 exchange 判，这里只读，不改运行位）
    m_bStop.store(true);                          // 20261021 ZJH 引擎在节点间看它，长算子在 stopRequested 里看它（同 stop）
    {
        QMutexLocker reqLock(&m_reqMutex);   // 20261021 ZJH 请求锁：同 stop，保证与工作线程每轮开跑前的复位不交错
        m_bRunAbort.store(true);             // 20261021 ZJH 本轮中止：正在跑的那一轮协作退出
        m_condArmed.wakeAll();               // 20261021 ZJH 空闲等上膛的工作线程当场醒来看停机
    }
    m_pQueue->stop();   // 20261021 ZJH 唤醒卡在 pop 里的工作线程；之后再推的帧被拒（源已在停）
}

// 20261031 ZJH 停工位线程：喊停、限时等退出、补发漏检、回复在等帧的请求
foundation::StopResult StationRunner::stop(int nTimeoutMs) {
    QMutexLocker lifecycle(&m_lifecycleMutex);   // 20260903 ZJH Ruling 7：与 start() 共享同一把生命周期锁；绝不能在工作线程（发布回调内）调用本函数，否则工作线程会等自己 join 自己
    if (!m_bRunning.exchange(false)) return foundation::StopResult::NotRunning;  // 20261031 ZJH 没在跑：直接返回
    m_bStop.store(true);                      // 20260903 ZJH 引擎在节点间看它，长算子在 stopRequested 里看它
    {
        // 20261005 ZJH BV 对位 P1-4A：rc.pStop 现在指向本轮中止标志，停机必须也置它，否则正在跑的那一轮看不见停机。
        // 在请求锁里写：工作线程每轮开跑前也在这把锁里按 m_bStop 复位它，锁保证「先复位后置位」或「先置位后复位成真」，
        // 不会出现工作线程读到旧的 m_bStop=false、在这里置真之后又把它复位成假的交错
        QMutexLocker reqLock(&m_reqMutex);   // 20261005 ZJH 请求锁（与工作线程的复位互斥）
        m_bRunAbort.store(true);   // 20261005 ZJH 本轮中止：正在跑的那一轮协作退出
        m_condArmed.wakeAll();     // 20261013 ZJH Q10a-T5b 空闲等上膛的工作线程当场醒来看停机
    }
    m_pQueue->stop();                         // 唤醒卡在 pop 里的工作线程
    std::unique_ptr<foundation::WorkerHost> pHost;  // 20261031 ZJH 线程宿主，锁外 stop
    { QMutexLocker locker(&m_mutex); pHost = std::move(m_pHost); }  // 20261031 ZJH 锁内取走宿主
    const foundation::StopResult result = pHost ? pHost->stop(nTimeoutMs) : foundation::StopResult::NotRunning;  // 20261031 ZJH 限时等工作线程退出，超时会被强杀
    // 20261021 ZJH HC13-P3（评审 B-S1）：工作线程已退出——停线前被丢、还没来得及发的漏检在这里（调 stop 的线程上）补发：它们是这一段运行里没检的件，
    // 留到下次启动才发就成了「新作业开头冒出一条旧件号的 NG」（IO 脉冲剔除错一位）。强杀收场时 m_mutex 可能永远拿不到：不发，清掉（start 也会清）
    if (result != foundation::StopResult::Terminated && m_bMissedRecords.load()) publishMissed();
    if (result == foundation::StopResult::Terminated) {  // 20261031 ZJH 被强杀：置中毒
        // 20260903 ZJH 终审建议 4：被 TerminateThread 杀掉的线程可能正持着 m_mutex（runOne 的统计段、publish 的
        // 取回调段都在锁内），那把锁再也不会被释放。置毒标志让后续 start/setParam/softTrigger 直接报错、stats() 走
        // 不取锁的零值分支，把「永久死锁」换成「一条能查的错误」。恢复只有一条路：重启进程
        m_bPoisoned.store(true);
        QZ_LOGF("StationRunner", QStringLiteral("%1 worker terminated，工位已中毒，需重启进程").arg(m_def.strName));  // 20261031 ZJH 致命日志：需重启进程
    }
    // 20261005 ZJH BV 对位 P1-4A：还在等帧的请求回 Aborted——原来等帧期间被停什么都不发，调用方只能干等到自己的超时（S-RT-02：
    // 停止必须打断全部等待并返回失败）。工作线程此时已经退出（或被强杀），回复只能在这条（调用 stop 的）线程上调。
    // 强杀收场时被杀线程可能正持着请求锁：只试一次、拿不到就放弃（那个请求由调用方自己的超时兜底），绝不在这里挂死
    std::optional<PendingRun> optAborted;   // 20261005 ZJH 从上膛表里取走、要回 Aborted 的请求
    bool bLocked = true;                    // 20261005 ZJH 拿没拿到请求锁
    if (result == foundation::StopResult::Terminated) bLocked = m_reqMutex.tryLock();   // 20261005 ZJH 强杀收场：只试一次
    else m_reqMutex.lock();                                                              // 20261005 ZJH 正常收场：工作线程已退出，锁一定拿得到
    if (bLocked) {   // 20261005 ZJH 拿到锁才收上膛表
        if (m_optArmed) { optAborted = std::move(m_optArmed); m_optArmed.reset(); }   // 20261005 ZJH 取走上膛的请求
        m_bWaitingFrame.store(false);   // 20261005 ZJH 等帧位一并放掉（下次 start 也会复位，这里放掉让中毒前的状态也干净）
        m_reqMutex.unlock();   // 20261005 ZJH 放锁（回复在锁外调）
    }
    if (optAborted) {   // 20261005 ZJH 锁外回 Aborted（回调不可控）
        RunRecord rec;   // 20261005 ZJH 没有帧、没跑流程：只带工位名，调用方按 outcome 判
        rec.strStation = m_def.strName;                 // 20261005 ZJH 工位名
        rec.source = triggerSourceOf(m_def.trigger);    // 20261005 ZJH 触发源标签
        deliverReply(*optAborted, RunOutcome::Aborted, QCoreApplication::translate("StationRunner", "工位 %1 已停止，请求作废").arg(m_def.strName), rec, nullptr);   // 20261005 ZJH 回 Aborted
    }
    QZ_LOGI("StationRunner", QStringLiteral("%1 stopped").arg(m_def.strName));  // 20261031 ZJH 记停止
    return result;  // 20261031 ZJH 交回停机结局（正常、超时强杀等）
}

bool StationRunner::isRunning() const { return m_bRunning.load(); }  // 20261031 ZJH 工作线程是否在跑
// 20260903 ZJH 定向复审：这两个也要过中毒闸。被强杀的线程可能正持着 m_mutex，而 SolutionAssembler::setPublisher
// 会挨个工位调过来——一个中毒工位就能把整条装配层的换回调挂死。中毒后静默返回：反正这个工位再也不会跑了
void StationRunner::setPublisher(RecordPublisher fn) { if (m_bPoisoned.load()) return; QMutexLocker locker(&m_mutex); m_publisher = std::move(fn); }
void StationRunner::setTriggerFn(TriggerFn fn) { if (m_bPoisoned.load()) return; QMutexLocker locker(&m_mutex); m_triggerFn = std::move(fn); }               // 20261031 ZJH 换软触发函数，中毒后不换
void StationRunner::setCaptureStepFn(CaptureStepFn fn) { if (m_bPoisoned.load()) return; QMutexLocker locker(&m_mutex); m_captureStepFn = std::move(fn); }   // 20260929 ZJH M9 C6c
// 20260913 ZJH M4-P4：通信访问注入。与上面两个 setter 同款——中毒后直接返回（那个工位再也不会跑，
// 换回调没有意义），其余情况锁内改。裸指针只是借用，所有权在装配层的 CommPool
void StationRunner::setCommAccess(abi::ICommAccess* pComm) { if (m_bPoisoned.load()) return; QMutexLocker locker(&m_mutex); m_pComm = pComm; }
// 20261010 ZJH Q1 装配：工步追踪的两个钩子（与 setPublisher 同款：中毒后直接返回，其余锁内换）
void StationRunner::setNodeStartFn(NodeStartFn fn) { if (m_bPoisoned.load()) return; QMutexLocker locker(&m_mutex); m_nodeStartFn = std::move(fn); }
void StationRunner::setRunDoneFn(RunDoneFn fn) { if (m_bPoisoned.load()) return; QMutexLocker locker(&m_mutex); m_runDoneFn = std::move(fn); }  // 20261031 ZJH 换一轮结束钩子，中毒后不换
// 20261015 ZJH Q13c-T2：热换开放结果清单（锁内换，下一轮生效）；中毒后同别的设置直接返回
// 20261015 ZJH Q13c 评审 A-Q1：按手上的流程筛——重装还没做完时方案里已是新流程，新节点名 / 新类型的项这一份流程抄不到（丢掉，重装时按新流程读）
void StationRunner::setExposedResults(const QVector<ExposeItem>& vecItems) {
    if (m_bPoisoned.load()) return;   // 20261015 ZJH 中毒后同别的设置直接返回
    const QVector<ExposeItem> vecRunnable = exposesRunnableOn(vecItems, m_def.flow, m_registry);   // 20261015 ZJH 锁外筛（只读工位定义与注册表）
    QMutexLocker locker(&m_mutex);  // 20261015 ZJH 工位线程每轮锁内读清单，换也要在锁内
    m_vecExposes = vecRunnable;   // 20261015 ZJH 锁内换
}
// 20261015 ZJH Q13c-T2：此刻的开放结果清单（锁内拷一份）
QVector<ExposeItem> StationRunner::exposedResults() const {
    if (m_bPoisoned.load()) return {};   // 20261015 ZJH Q13c 评审 A-M7：中毒后不取锁（线程可能卡在锁里）
    QMutexLocker locker(&m_mutex);  // 20261015 ZJH 与热换互斥
    return m_vecExposes;  // 20261015 ZJH 返回拷贝（隐式共享），出函数即放锁
}

// 20261109 ZJH CPK 统计 P2：换固定组（整份新快照原子换上；工位线程下一轮读到的就是它）
void StationRunner::setFixedRecordValues(const RecordValueSpecs& vecSpecs) {
    if (m_bPoisoned.load()) return;   // 20261109 ZJH 中毒后同别的设置直接返回
    m_pFixedVals.store(std::make_shared<const RecordValueSpecs>(vecSpecs));   // 20261109 ZJH 新快照（旧的那份由还在读它的一方放掉）
}

// 20261109 ZJH CPK 统计 P2：换选中组（与此刻那份逐字相同就不换：方案回调每改一次统计项都来，多半没碰工具字段）
void StationRunner::setSelectedRecordValues(const RecordValueSpecs& vecSpecs) {
    if (m_bPoisoned.load()) return;   // 20261109 ZJH 中毒后直接返回
    const std::shared_ptr<const RecordValueSpecs> pCur = m_pSelectedVals.load();   // 20261109 ZJH 此刻那份
    if (pCur && *pCur == vecSpecs) return;                                         // 20261109 ZJH 没变：不换
    m_pSelectedVals.store(std::make_shared<const RecordValueSpecs>(vecSpecs));     // 20261109 ZJH 整份换上（下一轮生效）
}

// 20261109 ZJH CPK 统计 P2：此刻的固定组（拷一份）
RecordValueSpecs StationRunner::fixedRecordValues() const {
    const std::shared_ptr<const RecordValueSpecs> p = m_pFixedVals.load();   // 20261109 ZJH 原子读指针
    return p ? *p : RecordValueSpecs();                                     // 20261109 ZJH 没有 = 空
}

// 20261109 ZJH CPK 统计 P2：此刻的选中组（拷一份）
RecordValueSpecs StationRunner::selectedRecordValues() const {
    const std::shared_ptr<const RecordValueSpecs> p = m_pSelectedVals.load();   // 20261109 ZJH 原子读指针
    return p ? *p : RecordValueSpecs();                                        // 20261109 ZJH 没有 = 空
}

// 20261109 ZJH CPK 统计 P2：按一组「随件落盘的数」从结果表抄值（口径见头文件）
QMap<QString, double> captureRecordValues(const RecordValueSpecs& vecSpecs, const abi::ResultTable& table, bool bPartOk) {
    QMap<QString, double> map;   // 20261109 ZJH 结果
    for (const RecordValueSpec& s : vecSpecs) {   // 20261109 ZJH 逐条
        if (s.strKey.isEmpty()) continue;                 // 20261109 ZJH 没有存盘键：不抄（坏条目）
        if (s.bOnlyIfPartOk && !bPartOk) continue;        // 20261109 ZJH 只要判 OK 的件（贴合残差）：这一件 NG，不抄
        const QVariantList lst = table.scalar(abi::ResultTable::keyOf(s.strNode, s.strField));   // 20261109 ZJH 结果表里的值（缺键 = 空表）
        if (lst.size() != 1) continue;                    // 20261109 ZJH 没有（节点没跑 / 门没开）或多值（逐个检测）：不写
        bool bNum = false;                                // 20261109 ZJH 能不能转成数
        const double d = lst.first().toDouble(&bNum);     // 20261109 ZJH 转数（整数、浮点都行；布尔 / 文本看 Qt 的转换）
        map.insert(s.strKey, bNum ? d : std::numeric_limits<double>::quiet_NaN());   // 20261109 ZJH 转不成写 NaN（库里存 null）
    }
    return map;   // 20261109 ZJH 交回
}

// 20261031 ZJH 软触发：上膛并戳一下相机
bool StationRunner::softTrigger(quint64 nPartNo) {
    return armImpl(nPartNo, true);   // 20261015 ZJH Q13d 评审 B-I1：上膛并戳（实现与 armTrigger 共用）
}

// 20261015 ZJH Q13d：只上膛不戳（单次运行时多个工位先都上膛，再统一戳）
bool StationRunner::armTrigger(quint64 nPartNo) {
    return armImpl(nPartNo, false);   // 20261015 ZJH Q13d 评审 B-I1：只上膛（由调用方按触发源统一 fireTrigger）
}

// 20261015 ZJH Q13d：上膛的共用实现；bFire 为真时上膛后顺手戳一下（softTrigger），为假只上膛（armTrigger）
bool StationRunner::armImpl(quint64 nPartNo, bool bFire) {
    // 20260903 ZJH 终审建议 4：中毒的工位不再接受触发（下面要取 m_mutex 拿触发函数，可能永远拿不到）
    // 20260929 ZJH M9 C6b：Io 同 Software（等外部按一下），见 waitsForTrigger
    if (m_bPoisoned.load() || !m_bRunning.load() || !waitsForTrigger(m_def.trigger)) return false;
    TriggerFn fn;  // 20261031 ZJH 触发函数，锁内拷出、锁外调
    { QMutexLocker locker(&m_mutex); fn = m_triggerFn; }  // 20261031 ZJH 锁内拷出触发函数
    // 20260903 ZJH 截止时间必须先于置等帧位写入（Ruling 7）：工作线程（loopOnce）只有看到 waiting=true 才会去读这个截止时间，
    // 先写后置就不会出现「等帧位置上了、读到的还是上一轮的旧截止时间」而误发假超时。20260913 ZJH HC6-T5：件号同理。
    // 20261011 ZJH Q2d 评审 A-C1：判忙、写截止与件号、置等帧位整段放进请求锁（工作线程的认领 / 判超时、requestRun 的上膛都在这把锁里）。
    // 原来是「先写后抢」：抢位失败的输家已经把件号与截止写进去了——目标正在等第 41 件的帧时再来一次 42 号的触发，第 41 件的记录就记成 42、
    // 截止也被推后（每件都来触发、相机又不出帧时永远不超时）。原注释说「输家白写、赢家紧接着会覆盖」只对输家先写的交错成立。现在输家什么都不写
    {
        QMutexLocker reqLock(&m_reqMutex);   // 20261011 ZJH 请求锁
        if (m_bWaitingFrame.load()) return false;   // 20261011 ZJH 正在等一帧（上一件 / 已上膛的请求）：忙——不碰它的截止与件号
        m_nWaitDeadlineUs.store(foundation::nowUs() + static_cast<qint64>(m_def.nTriggerTimeoutMs) * 1000);   // 20261011 ZJH 先写截止
        m_nPendingPartNo.store(nPartNo);   // 20261011 ZJH 再写件号
        // 20261029 ZJH 全仓审核 A2-1（严重）：同 requestRun「抢等帧位 → 清队列 → 记上膛时刻」——队里残留的帧全是这一膛之前的
        //（上一件超时后才到的、共用相机给闲着的工位扇来的、单次运行多戳出来的），原来不清，下一件一上膛就认领它，从此永远慢一帧。
        // 清掉的按丢弃计数（队列统计恒等式照样成立）；清完之后才进队、但到达时刻早于上膛的（流水线里的旧帧）由 claimFrame 按陈帧丢
        m_pQueue->clear();   // 20261029 ZJH 清队列（锁序同 requestRun：请求锁里取队列锁，队列锁里从不取请求锁）
        m_nArmTsUs.store(foundation::nowUs());   // 20261026 ZJH P2-c1：上膛时刻（多相机凑组按它清组、丢陈帧）；20261029 ZJH 单相机的陈帧判定（claimFrame）也按它
        m_bWaitingFrame.store(true);       // 20261011 ZJH 最后置等帧位：并发调用只有一个赢家，不会双发触发
        m_condArmed.wakeAll();             // 20261013 ZJH Q10a-T5b 叫醒空闲的工作线程
    }
    // 20260929 ZJH M9 C6c：多帧采集工位——触发只登记「要跑一组」（截止、件号、等帧位上面都写好了），不直接戳相机：
    // 整组的改参 / 触发 / 收帧在工作线程上按步走（runCaptureSequence）
    if (!m_def.vecCaptureSteps.isEmpty()) return true;
    if (!bFire) return true;   // 20261015 ZJH Q13d 评审 B-I1：只上膛——戳由调用方做
    if (fn && !fn()) {                       // 20261031 ZJH 戳了但触发没发出去
        QMutexLocker reqLock(&m_reqMutex);   // 20261011 ZJH Q2d 评审 A-C1：回滚也在请求锁里（与认领 / 判超时互斥）
        m_bWaitingFrame.store(false);        // 20261011 ZJH 触发没发出去：放掉等帧位
        return false;                        // 20261031 ZJH 触发失败
    }
    return true;  // 20261031 ZJH 上膛并触发成功
}

// 20261031 ZJH 改一个节点的一个参数：调用线程校验并写镜像，入队给工作线程应用
bool StationRunner::setParam(const QString& strNode, const QString& strKey, const QVariant& value, QString* pErr, QStringList* pCorrections) {
    // 20260903 ZJH 终审建议 4：中毒的工位下面取不到 m_mutex，直接说清楚，别挂死在锁上
    if (m_bPoisoned.load()) { if (pErr) *pErr = QCoreApplication::translate("StationRunner", "工位已被强制终止，需重启进程"); return false; }
    const FlowNode* pNode = m_def.flow.node(strNode);   // 20260903 ZJH m_def 是构造后只读的副本，不需要锁
    if (!pNode) { if (pErr) *pErr = QCoreApplication::translate("StationRunner", "节点不存在：%1").arg(strNode); return false; }  // 20261031 ZJH 节点不存在：拒绝
    const QVector<abi::ParamSpec> vecSpecs = m_registry.paramSpecs(pNode->strType);   // 20260903 ZJH 注册表自带锁与缓存，锁外查
    bool bKnownKey = false;  // 20261031 ZJH 这个键是不是该类型声明过的参数
    for (const abi::ParamSpec& s : vecSpecs) if (s.strKey == strKey) { bKnownKey = true; break; }  // 20261031 ZJH 在参数声明里找这个键
    if (!bKnownKey) { if (pErr) *pErr = QCoreApplication::translate("StationRunner", "节点 %1 没有参数 %2").arg(strNode, strKey); return false; }  // 20261031 ZJH 没声明过的键：拒绝
    // 20260903 ZJH 终审 I3：读镜像—改一个键—校验—写回镜像并入队，整段必须在同一把锁里。分成两段（锁外改与校验）时，
    // 两个线程各改同一节点的一个键，都读到同一份旧镜像、各自写回**整套**值集，后写者会把先写者的键覆盖回旧值——
    // 丢的是配置，现场表现为「我明明改了，跑起来还是老值」，比崩溃难查。ParamSet::validate 是纯计算：不回调、不阻塞、
    // 不取别的锁，放锁内跑没有死锁风险，代价只是几微秒。校验失败时 validate 保证 params 不动，镜像也没写，事务语义完整
    QMutexLocker locker(&m_mutex);
    abi::ParamSet params = m_mapParamMirror.value(strNode, pNode->params);              // 20261031 ZJH 当前镜像，没有就用节点定义里的值
    params.set(strKey, value);  // 20261031 ZJH 改这一个键
    if (!abi::ParamSet::validate(vecSpecs, params, pErr, pCorrections)) return false;   // 在调用线程同步校验回显（§2 原则 4）
    m_mapParamMirror.insert(strNode, params);  // 20261031 ZJH 校验通过：写回镜像
    m_vecPending.push_back({strNode, params, ++m_nParamQueuedSeq});   // 校验过的整套值入队，工作线程两轮之间应用（20261007 ZJH 带入队序号）
    return true;  // 20261031 ZJH 入队成功
}

// 20261031 ZJH 一次改一个节点的多个键：整批校验，只入队一份
bool StationRunner::setParams(const QString& strNode, const QVariantMap& values, QString* pErr) {
    if (values.isEmpty()) return true;                                                   // 20261007 ZJH 没有要改的
    // 20261007 ZJH 中毒的工位取不到锁（同 setParam）
    if (m_bPoisoned.load()) { if (pErr) *pErr = QCoreApplication::translate("StationRunner", "工位已被强制终止，需重启进程"); return false; }
    const FlowNode* pNode = m_def.flow.node(strNode);                                    // 20261007 ZJH 构造后只读的副本，不用锁
    if (!pNode) { if (pErr) *pErr = QCoreApplication::translate("StationRunner", "节点不存在：%1").arg(strNode); return false; }   // 20261007 ZJH 不在：拒
    const QVector<abi::ParamSpec> vecSpecs = m_registry.paramSpecs(pNode->strType);       // 20261007 ZJH 规格（锁外查）
    for (auto it = values.cbegin(); it != values.cend(); ++it) {                         // 20261007 ZJH 每个键都得认识
        bool bKnownKey = false;                                                          // 20261007 ZJH 认不认识
        for (const abi::ParamSpec& s : vecSpecs) if (s.strKey == it.key()) { bKnownKey = true; break; }   // 20261007 ZJH 查规格
        if (!bKnownKey) { if (pErr) *pErr = QCoreApplication::translate("StationRunner", "节点 %1 没有参数 %2").arg(strNode, it.key()); return false; }   // 20261007 ZJH 拒
    }
    // 20261007 ZJH 读镜像—改—校验—写镜像并入队在同一把锁里（理由同 setParam 的终审 I3）
    QMutexLocker locker(&m_mutex);
    abi::ParamSet params = m_mapParamMirror.value(strNode, pNode->params);               // 20261007 ZJH 当前镜像
    for (auto it = values.cbegin(); it != values.cend(); ++it) params.set(it.key(), it.value());   // 20261007 ZJH 逐键改
    if (!abi::ParamSet::validate(vecSpecs, params, pErr, nullptr)) return false;         // 20261007 ZJH 整批校验
    m_mapParamMirror.insert(strNode, params);                                            // 20261007 ZJH 写镜像
    m_vecPending.push_back({strNode, params, ++m_nParamQueuedSeq});                      // 20261007 ZJH 只入队一份（带入队序号）
    return true;                                                                         // 20261007 ZJH 成功
}

// 20261031 ZJH 统计快照：计数、平均与分位数，同一瞬间
StationStats StationRunner::stats() const {
    // 20260903 ZJH 终审建议 4：中毒后**不取锁**——被强杀的工作线程可能正持着 m_mutex，这里一取就是永久挂起，
    // 而 stats() 的调用方是界面刷新与无头统计行，挂住主线程比读到一行零值糟糕得多
    if (m_bPoisoned.load()) return StationStats{};
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与 runOne 的统计段互斥
    StationStats out = m_stats;     // 20261031 ZJH 拷出计数量
    // 20260913 ZJH HC1-T3：分位数在这里现算，不在 runOne 里每帧算。record() 是 O(1)，quantile() 要扫
    // 1728 个桶；stats() 的调用节奏是界面刷新与 soak 采样（约 1 Hz），扫一遍无所谓，而每帧算三遍要在
    // 工位线程的临界区里多花约 5 µs，还会拉长 setParam 也要争的这把锁——那是拿产线节拍换一个没人每帧看的数。
    // 仍在同一段临界区里读，所以四个分位数与上面拷走的计数量是同一瞬间的快照
    out.nP50Us = m_latency.quantile(0.50);
    out.nP95Us = m_latency.quantile(0.95);        // 20261031 ZJH 95 分位
    out.nP99Us = m_latency.quantile(0.99);        // 20261031 ZJH 99 分位
    out.nMaxUs = m_latency.max();                 // 20261031 ZJH 最长一轮
    out.nStaleDropped = m_nStaleDropped.load();   // 20261005 ZJH BV 对位 P1-4A：陈帧丢弃数（原子量，不归 m_mutex 管）
    return out;  // 20261031 ZJH 返回快照
}

// 20261031 ZJH 参数入队水位：最近一份入队的序号
quint64 StationRunner::paramsQueuedSeq() const {
    if (m_bPoisoned.load()) return 0;   // 20261007 ZJH 中毒不取锁（同 stats）
    QMutexLocker locker(&m_mutex);      // 20261007 ZJH 与入队互斥
    return m_nParamQueuedSeq;           // 20261007 ZJH 交回水位
}

// 20261031 ZJH 某段入队序号的参数是否都已应用：1 都应用、0 还在队里、-1 有失败
int StationRunner::paramsAppliedState(quint64 nSince, quint64 nUpTo, QString* pErr) const {
    // 20261007 ZJH 中毒：工作线程被强杀过，永远应用不了
    if (m_bPoisoned.load()) {
        if (pErr) *pErr = QCoreApplication::translate("StationRunner", "工位已被强制终止，需重启进程");   // 20261007 ZJH 原因
        return -1;   // 20261007 ZJH 失败
    }
    QMutexLocker locker(&m_mutex);   // 20261007 ZJH 失败记录与入队同一把锁
    // 20261007 ZJH 这一段里有应用失败的一份：如实交回原因
    if (m_nParamFailedSeq > nSince && m_nParamFailedSeq <= nUpTo) {
        if (pErr) *pErr = m_strParamFailed;   // 20261007 ZJH 那一份失败的原因
        return -1;                            // 20261007 ZJH 失败
    }
    // 20261007 ZJH 没在跑：镜像已含这些值，下次 start 整套回放后才出帧——按已应用
    if (!m_bRunning.load()) return 1;
    return m_nParamAppliedSeq.load() >= nUpTo ? 1 : 0;   // 20261007 ZJH 工作线程应用到哪一份了
}

// 20261031 ZJH 工作线程：把待应用的参数逐份应用到流程实例
void StationRunner::applyPendingParams() {
    QVector<PendingParams> vecPending;   // 20261007 ZJH 这一拍要应用的（带入队序号）
    { QMutexLocker locker(&m_mutex); vecPending.swap(m_vecPending); }   // 20261007 ZJH 锁里整队换出来（锁外应用）
    quint64 nLastSeq = 0;   // 20261111 ZJH 这一批处理到的最后一份的入队序号
    // 20261007 ZJH 按入队顺序逐份应用
    for (const PendingParams& pend : vecPending) {
        QString strErr;   // 20261007 ZJH 应用失败的原因
        abi::ParamSet params = pend.params;   // 20261015 ZJH Q13d-T1：入队的是镜像（纯配方值）——盖上会话覆盖再应用，热更新别的键不冲掉 PLC 的临时值
        {
            QMutexLocker locker(&m_mutex);   // 20261015 ZJH 会话归 m_mutex
            for (const RunOverride& ov : m_vecSession) {   // 20261015 ZJH 这个节点的覆盖键盖上
                if (ov.strNode == pend.strNode) params.set(ov.strKey, ov.value);   // 20261015 ZJH 只盖本节点的
            }
        }
        // 20261007 ZJH 应用到流程实例（校验 / 重训在里面）；失败只记日志，这一份不生效
        if (!FlowEngine::applyParams(*m_pFlow, pend.strNode, params, &strErr)) {   // 20261015 ZJH Q13d：应用的是盖过会话覆盖的那份 params
            QZ_LOGE("StationRunner", QStringLiteral("%1 applyParams %2: %3").arg(m_def.strName, pend.strNode, strErr));  // 20261031 ZJH 记错误日志：哪个节点、什么原因
            // 20261007 ZJH P2 收口 M2：记下哪一份没应用成（品种动作的回执据此回失败，不把「没生效」当成同步好了）
            QMutexLocker locker(&m_mutex);   // 20261007 ZJH 失败记录与查询同一把锁
            m_nParamFailedSeq = pend.nSeq;   // 20261007 ZJH 失败的那一份
            m_strParamFailed = QStringLiteral("%1/%2：%3").arg(m_def.strName, pend.strNode, strErr);   // i18n: skip（工位名 / 节点名 / 原文拼接）
        }
        nLastSeq = pend.nSeq;   // 20261007 ZJH 处理到这一份了（成败都算处理过）；水位在下面绑定重算之后才抬——等回执的人读到的绑定一定是新的（20261111 ZJH P4 评审 S2）
    }
    if (!vecPending.isEmpty()) {
        m_calibs.refreshOrigins(m_pFlow->flow);   // 20261111 ZJH P4 评审 S2：引擎随改参重算了引用，标定绑定同一时机、同一线程重算
        m_nParamAppliedSeq.store(nLastSeq);       // 20261007 ZJH 应用到这一批最后一份了
    }
}

// 20261031 ZJH 开关漏检记录：只对单帧、不凑组的硬触发工位与单帧 IO 触发工位生效
void StationRunner::setMissedPartRecords(bool bOn) {
    // 20261021 ZJH HC13-P3（设计 R3-1）：只有硬触发、单帧的工位「一帧就是一件、没人在等它」——别的触发方式丢了帧有超时记录，传真也当假。
    // 20261021 ZJH 评审 B-I4：IO 触发、单帧的工位也开（它的「丢」在触发被拒，见 noteTriggerRejected；不装队列观察者）
    const bool bSingleFrame = m_def.vecCaptureSteps.isEmpty();                          // 20261021 ZJH 单帧工位
    // 20261026 ZJH P2-c1：多相机凑组的硬触发工位不按丢帧记漏检——一台的帧被丢，那一组凑不齐、放太久会出一条无帧 NG（同一件不记两次）
    const bool bHardware = m_def.trigger == TriggerMode::Hardware && bSingleFrame && !m_bGroupCams;    // 20261021 ZJH 硬触发：队列丢帧 = 漏检
    const bool bIo = m_def.trigger == TriggerMode::Io && bSingleFrame;                // 20261021 ZJH IO 触发：触发被拒 = 漏检
    m_bMissedRecords.store(bOn && (bHardware || bIo));   // 20261021 ZJH 实际开不开
    // 20261021 ZJH 观察者装在本工位自己的队列上（队列归本对象所有，生命周期一致）；关了 / 不是硬触发就摘（之后丢帧只计数，同原来）
    if (bOn && bHardware) m_pQueue->setDiscardObserver([this](const abi::FramePtr& pFrame, bool bExpired) { noteMissed(pFrame, bExpired); });
    else m_pQueue->setDiscardObserver(nullptr);          // 20261031 ZJH 关了或不是硬触发：摘掉观察者
}

// 20261031 ZJH IO 触发被拒：记一条待发的漏检
void StationRunner::noteTriggerRejected(quint64 nPartNo) {
    // 20261021 ZJH HC13-P3（评审 B-I4）：只对开了漏检的 IO 触发工位记（硬触发工位的丢在队列里）
    if (!m_bMissedRecords.load() || m_def.trigger != TriggerMode::Io) return;
    MissedFrame mf;                                   // 20261021 ZJH 没有帧：只有时刻与件号
    mf.nPartNo = nPartNo;                             // 20261021 ZJH 这一下挂的件号（不知道 = 0）
    mf.nTsUs = foundation::nowUs();                   // 20261021 ZJH 被拒的时刻
    mf.source = triggerSourceOf(m_def.trigger);       // 20261021 ZJH 触发源标签（同超时记录）
    mf.nKind = 2;                                     // 20261021 ZJH 原因：触发被拒
    QMutexLocker lock(&m_missedMutex);                // 20261021 ZJH 插件线程上：只入表
    if (static_cast<int>(m_deqMissed.size()) >= kMaxPendingMissed) { ++m_nMissedOverflow; return; }   // 20261021 ZJH 超了上限只计数
    m_deqMissed.push_back(mf);                        // 20261031 ZJH 入待发表
}

// 20261031 ZJH 队列丢帧观察者：记下被丢那一帧的身份，待发漏检
void StationRunner::noteMissed(const abi::FramePtr& pFrame, bool bExpired) {
    if (!pFrame) return;   // 20261021 ZJH 不会：队列里只放有效帧
    MissedFrame mf;                          // 20261021 ZJH 只记身份，帧随返回释放（池块当场还回去）
    mf.nFrameId = pFrame->nFrameId;          // 20261021 ZJH 帧号
    mf.nPartNo = pFrame->nPartNo;            // 20261021 ZJH 件号（硬触发 / PLC 打在帧上的）
    mf.nTsUs = pFrame->nTsUs;                // 20261021 ZJH 帧时刻
    mf.source = pFrame->source;              // 20261021 ZJH 触发源
    mf.bExpired = bExpired;                  // 20261021 ZJH 怎么丢的
    QMutexLocker lock(&m_missedMutex);       // 20261021 ZJH 推帧线程上：只做入表（不阻塞采集）
    if (static_cast<int>(m_deqMissed.size()) >= kMaxPendingMissed) {  // 20261031 ZJH 待发表已满
        ++m_nMissedOverflow;                 // 20261021 ZJH 超了上限：只计数（工作线程收尾时一并报）
        return;  // 20261031 ZJH 不入表
    }
    m_deqMissed.push_back(mf);               // 20261031 ZJH 入待发表
}

// 20261031 ZJH 把待发的漏检逐条发成 NG 记录
void StationRunner::publishMissed() {
    std::deque<MissedFrame> deq;   // 20261021 ZJH 这一批
    quint64 nOverflow = 0;         // 20261021 ZJH 没记下身份的条数
    {
        QMutexLocker lock(&m_missedMutex);   // 20261021 ZJH 整批取走
        if (m_deqMissed.empty() && m_nMissedOverflow == 0) return;   // 20261021 ZJH 没有：最常见的路径，一次加锁
        deq.swap(m_deqMissed);               // 20261031 ZJH 整批换出来，锁外发
        nOverflow = m_nMissedOverflow;       // 20261031 ZJH 取走溢出计数
        m_nMissedOverflow = 0;               // 20261031 ZJH 溢出计数清零
    }
    // 20261021 ZJH 洪水里超了上限：没身份的那些不发记录（件号都不知道），记一条错误日志
    if (nOverflow > 0) QZ_LOGE("Station", QStringLiteral("工位 %1 漏检过多：另有 %2 件没记下身份（不出漏检记录，只计数）").arg(m_def.strName).arg(nOverflow));
    QVector<ExposeItem> vecExposes;   // 20261021 ZJH 开放结果清单（同超时记录：带整份清单、标志全 0）
    { QMutexLocker exposeLock(&m_mutex); vecExposes = m_vecExposes; }  // 20261031 ZJH 锁内拷出开放结果清单
    // 20261031 ZJH 每条漏检发一条记录
    for (const MissedFrame& mf : deq) {
        RunRecord rec;                                   // 20261021 ZJH 漏检记录
        rec.strStation = m_def.strName;                  // 20261021 ZJH 工位名
        rec.nRunSeq = m_nRunSeq.fetch_add(1) + 1;        // 20261021 ZJH 轮次号照常递增（下游按它排序 / 去重）
        rec.nFrameId = mf.nFrameId;                      // 20261021 ZJH 被丢那一帧的帧号
        rec.nPartNo = mf.nPartNo;                        // 20261021 ZJH 被丢那一帧的件号：主从汇总 / PLC 结果按它对上这一件
        rec.nFrameTsUs = mf.nTsUs;                       // 20261021 ZJH 采集时刻
        rec.source = mf.source;                          // 20261021 ZJH 触发源
        rec.bHasFrame = false;                           // 20261021 ZJH 没有帧（像素早已还池）
        rec.bMissed = true;                              // 20261021 ZJH 这一件没检
        rec.nMissedKind = mf.nKind;                      // 20261021 ZJH 为什么没检（队列丢 / 触发被拒）
        rec.bOk = false;                                 // 20261021 ZJH 按 NG：宁可剔掉一件好的，不放过一件没检的
        rec.report.bOk = false;                          // 20261021 ZJH 引擎口径同样不通过
        rec.nDoneTsUs = foundation::nowUs();             // 20261021 ZJH 发出时刻
        rec.nWallMs = QDateTime::currentMSecsSinceEpoch();   // 20261021 ZJH 墙钟（落库按天）
        rec.queueStats = m_pQueue->stats();              // 20261021 ZJH 队列统计（丢弃数里含它）
        if (!vecExposes.isEmpty()) rec.vecExposed = captureExposedValues(vecExposes, abi::ResultTable());   // 20261021 ZJH 每项都是「本轮没算」
        { QMutexLocker locker(&m_mutex); ++m_stats.nMissed; }   // 20261021 ZJH 计数
        notifyRunDone(rec);   // 20261021 ZJH 一轮结束钩子（同超时记录）
        publish(rec);         // 20261021 ZJH 走全部既有出口
    }
    // 20261021 ZJH 节流告警：同一工位持续丢帧时每秒最多一行（与软触发超时同一个节流器、不同的键）
    int nSuppressed = 0;
    if (m_timeoutThrottle.shouldLog(QStringLiteral("missed:") + m_def.strName, 1, foundation::nowUs(), &nSuppressed)) {  // 20261031 ZJH 节流：每秒最多一行告警
        QZ_LOGW("Station", QStringLiteral("工位 %1 漏检 %2 件（%3，按 NG 出；期间抑制 %4 条）").arg(m_def.strName).arg(deq.size())       // 20261031 ZJH 告警：漏了几件、为什么丢
                               .arg(m_def.trigger == TriggerMode::Io ? QStringLiteral("触发来时上一件还没检完") : QStringLiteral("帧在队列里被丢弃")).arg(nSuppressed));
    }
}

// 20261031 ZJH 工作线程的一拍：发漏检、应用改参、等触发或取帧、跑一轮
void StationRunner::loopOnce() {
    // 20261021 ZJH HC13-P3（设计 R3-2）：先把上一轮期间被丢的帧发成漏检记录——被丢的是当时队列里最旧的，比刚跑完的那一帧新、比队列里剩下的都旧，
    // 排在这里发正好是真实件序。没开（不是硬触发工位）时只是一次原子读
    if (m_bMissedRecords.load()) publishMissed();
    // 20261021 ZJH HC13-P2（评审 A-I1）：已经喊停（requestStop）、还没轮到 stop 来 join——不再取帧、不空转：睡 2 ms 让出 CPU 等退出请求。
    // 原来喊停之后队列已关且空，pop(50) 立刻返回、软触发工位也不睡，每个工位满核空转到 stop 为止（与还在收尾那一帧的工位抢 CPU，
    // 把它推过 3 s 的强杀线）；队列里剩的帧也不再逐帧按「已中止」发布——同原来 stop 的口径（停机时没跑的帧不处理）
    if (m_bStop.load()) {
        QThread::msleep(2);  // 20261031 ZJH 已喊停：睡 2 ms 让出 CPU，等退出
        return;              // 20261031 ZJH 本拍不取帧
    }
    applyPendingParams();    // 20261031 ZJH 先应用待生效的改参
    applySessionIfDirty();   // 20261015 ZJH Q13d-T1：会话覆盖换过就应用一次（改参之后：两者都以「镜像 ⊕ 会话」为底）
    const bool bSoftware = waitsForTrigger(m_def.trigger);   // 20260929 ZJH M9 C6b：Io 同软触发——没触发不取帧、带超时
    // 20260903 ZJH 没触发就不取帧；小睡让出 CPU
    // 20261013 ZJH Q10a-T5b（裁定 Q10a-R9）：小睡改成「等上膛」——上膛 / 停机当场叫醒，最多睡 5 ms（照旧回事件循环看停止、应用改参）。
    // 原来 msleep(5)：上膛落在小睡中间要等它睡完（系统时钟 15.6 ms 一跳时十几毫秒），快相机几毫秒就出帧，这段直接加进整拍
    if (bSoftware && !m_bWaitingFrame.load()) {
        // 20261026 ZJH P2-c1 评审 m1：没在等（认领了 / 超时了 / 撤了）——上一膛剩在组里的帧放掉：池块还回去，下一膛超时点名也不读残留
        if (m_bGroupCams && m_nGroupHave > 0) resetGroup();
        QMutexLocker reqLock(&m_reqMutex);   // 20261013 ZJH 与上膛同一把锁：锁里再看一眼，锁外刚发生的上膛不会漏
        if (!m_bWaitingFrame.load() && !m_bStop.load()) m_condArmed.wait(&m_reqMutex, 5);  // 20261031 ZJH 锁里再看一眼：还没上膛也没停，就等上膛最多 5 ms
        return;  // 20261031 ZJH 本拍不取帧，回事件循环
    }
    if (bSoftware && !m_def.vecCaptureSteps.isEmpty()) { runCaptureSequence(); return; }   // 20260929 ZJH M9 C6c：多帧采集工位触发后按步拍一组
    abi::FramePtr pFrame;  // 20261031 ZJH 这一拍取到的帧
    if (m_pQueue->pop(pFrame, 50)) {  // 20261031 ZJH 最多等 50 ms 取一帧
        // 20261014 ZJH Q12a-T1 延迟探针（设计 docs/superpowers/specs/2026-10-14-quartz-q12a-latency-design.md §1）：工位取出这一帧（交接 2 的终点；
        // 先取到陈帧再取到这一帧时后一次覆盖）。探针恒关时只是一次原子读
        foundation::LatencyProbe::mark(pFrame->strCamera, foundation::LatencyProbe::Stage::Popped);
        // 20261026 ZJH P2-c1（裁定 P2c-2）：多相机工位先凑组——齐了拿到组帧（主帧挂上同组的）往下认领、跑；没齐往下走：
        // 软触发类照样看截止（一台一直有帧来、另一台不来时也要按时判超时），连续 / 硬触发看组放了多久
        if (m_bGroupCams) pFrame = collectGroup(pFrame, bSoftware);
        if (pFrame) {   // 20261026 ZJH 单相机工位恒真；多相机 = 凑齐了
            // 20261005 ZJH BV 对位 P1-4A：弹出来的帧先「认领」——等待被取消了、或者是早于上膛时刻的陈帧，就丢掉这一帧接着等；
            // 认领成功时上膛的请求变成「正在跑」，本轮中止标志在请求锁里复位。原来这里直接清等帧位就跑
            // 20261029 ZJH 全仓审核 A2-4：这一轮挂的件号（软触发类在认领的请求锁里、放等帧位之前取走；连续 / 硬触发恒 0）
            quint64 nTriggerPartNo = 0;   // 20261029 ZJH claimFrame 填（认领不了时不用它）
            if (!claimFrame(pFrame, bSoftware, &nTriggerPartNo)) return;   // 20261005 ZJH 认领不了（陈帧 / 等待已撤销）：丢掉这一帧
            // 20261021 ZJH HC13-P3（评审 B-I1）：取到这一帧之后、跑它之前，再发一次漏检——队列锁内报丢弃，取帧要拿同一把锁，
            // 所以比这一帧早被丢的此刻一定都记下了；先发它们，件序才对（原来只在一轮开头发，空档里被丢的会排到这一帧后面）
            if (m_bMissedRecords.load()) publishMissed();
            foundation::LatencyProbe::mark(pFrame->strCamera, foundation::LatencyProbe::Stage::Claimed);   // 20261014 ZJH Q12a-T1：认领之后
            runOne(pFrame, nTriggerPartNo);   // 20261029 ZJH 件号随帧传下去（不再在 runOne 里取：那时等帧位早已放掉，下一次触发会改写它）
            finishRunningRequest();   // 20261005 ZJH 放掉「正在跑」的请求（回复已在 runOne 里发过）
            return;                   // 20261031 ZJH 本拍完了
        }
    }
    if (!bSoftware) {   // 20261005 ZJH 连续 / 硬触发工位没有等帧截止可言
        if (m_bGroupCams) expireOldGroup();   // 20261026 ZJH P2-c1：不齐的组放太久——出一条无帧 NG
        return;   // 20261026 ZJH 这一轮完了
    }
    // 20261005 ZJH BV 对位 P1-4A：截止判定挪进请求锁——请求有自己的截止时刻；abortRequest 可能刚撤掉了等待（那就不该再记超时）
    bool bExpired = false;   // 20261005 ZJH 这一轮是否判超时
    quint64 nTimeoutPartNo = 0;   // 20261029 ZJH 全仓审核 A2-4：超时的这一件的件号（判超时的请求锁里、放等帧位之前取走）
    {
        QMutexLocker reqLock(&m_reqMutex);   // 20261005 ZJH 请求锁（与上膛、撤销互斥）
        if (!m_bWaitingFrame.load()) return;   // 20261005 ZJH 等待已被撤销（abortRequest / 触发失败回滚）：不记超时
        // 20261005 ZJH 请求在等：用请求自己的截止；否则是普通软触发：用 softTrigger 写的截止（原逻辑）
        const qint64 nDeadlineUs = m_optArmed ? m_optArmed->nDeadlineUs : m_nWaitDeadlineUs.load();   // 20261005 ZJH 这一次等帧的截止
        if (foundation::nowUs() > nDeadlineUs) {   // 20261005 ZJH 过了截止：判超时
            bExpired = true;   // 20261005 ZJH 记下（锁外发布）
            if (m_optArmed) {   // 20261005 ZJH 请求超时：挪成「正在处理」，publishTimeout 据此回 Timeout
                m_nRunningReqId = m_optArmed->req.nReqId;   // 20261005 ZJH 当前这一轮归它
                m_optRunning = std::move(m_optArmed);       // 20261005 ZJH 挪成「正在处理」
                m_optArmed.reset();                         // 20261005 ZJH 上膛表清空
            }
            // 20261029 ZJH 全仓审核 A2-4：件号在放等帧位之前取走——原来到 publishTimeout 才取，那时下一次触发可能已经判忙通过、把它改写成下一件的号
            nTimeoutPartNo = m_nPendingPartNo.exchange(0);   // 20261029 ZJH 取走即清（锁外交给 publishTimeout）
            m_bWaitingFrame.store(false);   // 20261005 ZJH 等帧位放掉
        }
    }
    if (bExpired) {   // 20261005 ZJH 判了超时：发布无帧记录（请求先回 Timeout）
        QString strMissing;   // 20261026 ZJH P2-c1：多相机工位缺哪几台（一台都没到 = 全部）
        if (m_bGroupCams) {   // 20261026 ZJH 多相机：点名
            // 20261026 ZJH 评审 m1：组属于上一膛（撤了马上又上膛、这一膛一帧都没来）——先清，不拿残留点名
            if (m_nArmTsUs.load() != m_nGroupArmUs) resetGroup();
            strMissing = groupMissing().join(QStringLiteral("、"));   // 20261026 ZJH 缺的（分隔符同界面）
            resetGroup();   // 20261026 ZJH 这一膛的组作废（池块还回去）
        }
        publishTimeout(nTimeoutPartNo, strMissing);   // 20261005 ZJH 回 Timeout + 发布（20261029 ZJH 带锁里取走的件号）
        finishRunningRequest();   // 20261005 ZJH 放掉「正在处理」的请求
    }
}

// 20261005 ZJH BV 对位 P1-4A：工作线程认领刚弹出的一帧。全程在请求锁里做，与 requestRun / abortRequest 的上膛、撤销互斥：
// requestRun 在锁里「抢等帧位 → 清队列 → 记上膛时刻 → 存请求」，所以这里要么看见完整的请求，要么根本没看见它的等帧位
bool StationRunner::claimFrame(const abi::FramePtr& pFrame, bool bSoftware, quint64* pPartNo) {
    if (pPartNo) *pPartNo = 0;   // 20261029 ZJH 全仓审核 A2-4：缺省不挂号（连续 / 硬触发；软触发类认领成功时下面填）
    QMutexLocker reqLock(&m_reqMutex);   // 20261005 ZJH 请求锁
    if (bSoftware) {   // 20261005 ZJH 软触发类工位才有等帧位与上膛请求
        // 20261005 ZJH 软触发类工位：等帧位在弹帧之前还是真的（loopOnce 开头看过），现在假了 = 等待被 abortRequest 撤销或触发失败回滚，
        // 这一帧不属于任何人。原来会把它当成一次正常触发跑掉并发布
        if (!m_bWaitingFrame.load()) return false;   // 20261005 ZJH 没人等：这一帧丢掉
        // 20261005 ZJH 陈帧：帧的时刻早于上膛时刻——上膛前就已到达主机、还在采集流水线里的帧（共用相机给闲着的工位扇来的旧帧等）。
        // 20261006 ZJH 评审 F4：真相机的 nTsUs 是回调到达主机的时刻、不是曝光时刻，所以「上一轮超时后、本次上膛之后才到的迟到帧」判不出来、
        // 照样被收下——与 BV「置开始标志后到达的第一帧」一致（S-RT-03），D-028 已按此更正。nTsUs 为 0 = 来源没盖时刻，判不了新旧，
        // 按新帧收（宁可收下也不要让请求饿死）
        // 20261026 ZJH P2-c1：多相机组帧按组里最早的那一帧判（任何一台的帧早于上膛，这一组就不是这一膛拍的）。凑组时已按上膛时刻丢过陈帧，
        // 这里兜的是「上膛抢到等帧位、还没写上膛时刻」那一瞬里放进组的帧
        // 20261029 ZJH 全仓审核 A2-1（严重）：原来只在 m_optArmed（按请求运行）时判——普通 softTrigger / armTrigger（软触发、IO、硬触发同步）不判，
        // 上一件超时后才到、留在队里的帧被下一件认领，从此永远慢一帧（Q2d A-I2 留作「另开」的根治就是这一步）。现在两种上膛同一口径
        qint64 nEarliestUs = pFrame->nTsUs;   // 20261026 ZJH 组里最早的帧时刻（0 = 来源没盖）
        for (const abi::FramePtr& pPeer : pFrame->vecPeers) {   // 20261026 ZJH 同组各台
            if (pPeer && pPeer->nTsUs > 0 && (nEarliestUs <= 0 || pPeer->nTsUs < nEarliestUs)) nEarliestUs = pPeer->nTsUs;   // 20261026 ZJH 更早的（盖了时刻的）
        }
        // 20261029 ZJH 这一膛的上膛时刻：按请求运行用请求自己记的（与 m_nArmTsUs 同一刻写）；普通上膛用 armImpl 在请求锁里记的
        const qint64 nArmTsUs = m_optArmed ? m_optArmed->nArmTsUs : m_nArmTsUs.load();   // 20261029 ZJH 早于它到达的帧是陈帧
        if (nEarliestUs > 0 && nEarliestUs < nArmTsUs) {   // 20261005 ZJH 早于上膛：陈帧
            m_nStaleDropped.fetch_add(1);   // 20261005 ZJH 原子计数：不在请求锁里再取 m_mutex（两把锁从不嵌套），stats() 读时并进快照
            return false;   // 20261005 ZJH 丢掉、接着等（等帧位与件号都不动）
        }
        if (m_optArmed) {   // 20261005 ZJH 有上膛的请求：认领
            m_nRunningReqId = m_optArmed->req.nReqId;   // 20261005 ZJH 这一帧归这个请求
            m_optRunning = std::move(m_optArmed);       // 20261005 ZJH 挪成「正在跑」（只有工作线程碰）
            m_optArmed.reset();                         // 20261005 ZJH 上膛表清空
        }
        // 20261029 ZJH 全仓审核 A2-4：件号在放等帧位之前、在这把锁里取走，随帧传给 runOne。原来到 runOne 才取——等帧位一放，
        // 下一次 softTrigger 就能判忙通过、把它改写成下一件的号（这一帧记成下一件、下一件的记录只剩 0）。请求那一轮用请求自己的号，这里照样取一次清掉
        const quint64 nPending = m_nPendingPartNo.exchange(0);   // 20261029 ZJH 取走即清，只用一次
        if (pPartNo) *pPartNo = nPending;                         // 20261029 ZJH 交给调用方
        m_bWaitingFrame.store(false);   // 20261005 ZJH 等帧位放掉：之后的 softTrigger / requestRun 可以上膛下一次
    }
    m_bRunAbort.store(m_bStop.load());   // 20261005 ZJH 本轮中止标志复位成「工位是否在停」（abortRequest 置位只对认领之后的这一轮有效）
    return true;   // 20261005 ZJH 认领成功：这一帧跑
}

// 20261026 ZJH P2-c1（裁定 P2c-2）：工作线程把刚弹出的一帧放进组。齐了返回组帧——主帧（工位第一台的）拷一份、挂上同组其它几台的；
// 没齐（或这一帧丢掉）返回空。组只有工作线程碰，不加锁
abi::FramePtr StationRunner::collectGroup(const abi::FramePtr& pFrame, bool bSoftware) {
    const qsizetype nIdx = m_lstGroupCams.indexOf(pFrame->strCamera);   // 20261026 ZJH 这一帧是凑组相机表里第几台的
    if (nIdx < 0) {   // 20261026 ZJH 不是本工位相机的帧（扇出只按工位相机推，到不了；防御）：丢、记一笔（评审 m2，节流）
        int nSuppressed = 0;   // 20261026 ZJH 节流期间压下的条数
        if (m_timeoutThrottle.shouldLog(QStringLiteral("foreign:") + m_def.strName, 1, foundation::nowUs(), &nSuppressed)) {  // 20261031 ZJH 节流：每秒最多一行告警
            QZ_LOGW("Station", QStringLiteral("工位 %1 收到不是本工位相机的帧（%2），丢掉（期间抑制 %3 条）").arg(m_def.strName, pFrame->strCamera).arg(nSuppressed));  // 20261031 ZJH 告警：收到别的相机的帧
        }
        return {};   // 20261026 ZJH 丢
    }
    if (bSoftware) {   // 20261026 ZJH 软触发类：组属于一膛
        const qint64 nArmUs = m_nArmTsUs.load();   // 20261026 ZJH 最近一次上膛时刻
        if (nArmUs != m_nGroupArmUs) {   // 20261026 ZJH 换了一膛：上一膛剩下的不算数
            resetGroup();             // 20261026 ZJH 清
            m_nGroupArmUs = nArmUs;   // 20261026 ZJH 组归这一膛
        }
        if (pFrame->nTsUs > 0 && pFrame->nTsUs < nArmUs) {   // 20261026 ZJH 早于上膛：陈帧（同 claimFrame 的口径）
            m_nStaleDropped.fetch_add(1);   // 20261026 ZJH 计进陈帧丢弃
            return {};   // 20261026 ZJH 丢
        }
    } else {   // 20261026 ZJH 评审 S2：连续 / 硬触发——帧上有件号时按件拆组；硬触发一帧就是一件
        const quint64 nPart = pFrame->nPartNo;   // 20261026 ZJH 这一帧的件号（0 = 没号）
        if (nPart != 0 && nPart == m_nLastFlushedPartNo) {   // 20261026 ZJH 这一件已经按 NG 出过（另几台丢了 / 这一台晚到）：不再开组（同一件不记两条）
            m_nStaleDropped.fetch_add(1);   // 20261026 ZJH 计进陈帧丢弃（迟到帧）
            return {};   // 20261026 ZJH 丢
        }
        const quint64 nGroupPart = groupPartNo();   // 20261026 ZJH 组里那一件
        if (nPart != 0 && nGroupPart != 0 && nPart != nGroupPart) {  // 20261031 ZJH 两边都有件号却对不上
            flushGroup();   // 20261026 ZJH 件号对不上：组里那一件凑不齐了，按 NG 出掉（不跨件配对）
        } else if (m_def.trigger == TriggerMode::Hardware && m_vecGroup[static_cast<size_t>(nIdx)]) {  // 20261031 ZJH 硬触发：这台的槽里已经有一帧
            flushGroup();   // 20261026 ZJH 硬触发：这台又来一帧 = 上一件另几台的帧丢了——上一件按 NG 出掉，这一帧开下一件（原来换掉旧帧，上一件无声无息）
        }
    }
    abi::FramePtr& pSlot = m_vecGroup[static_cast<size_t>(nIdx)];   // 20261026 ZJH 这台在组里的位置
    if (!pSlot) ++m_nGroupHave;   // 20261026 ZJH 这台头一回到
    if (m_nGroupFirstUs == 0) m_nGroupFirstUs = foundation::nowUs();   // 20261026 ZJH 组里第一帧放进来的时刻（判放太久）
    pSlot = pFrame;   // 20261026 ZJH 放进去（软触发 / 连续：同一台再来一帧换掉旧的、留最新的；硬触发上面已先把旧的那件出掉）
    if (m_nGroupHave < static_cast<int>(m_vecGroup.size())) return {};   // 20261026 ZJH 还缺
    auto pMain = std::make_shared<abi::Frame>(*m_vecGroup.front());   // 20261026 ZJH 主帧拷一份（HImage 引用计数、池随 pKeepAlive 共享，不拷像素）
    pMain->vecPeers.assign(m_vecGroup.begin() + 1, m_vecGroup.end());   // 20261026 ZJH 挂上同组其它几台的（同工位相机表序）
    resetGroup();   // 20261026 ZJH 这一组交出去了
    return pMain;   // 20261026 ZJH 组帧
}

// 20261026 ZJH P2-c1：组里还缺哪几台
QStringList StationRunner::groupMissing() const {
    QStringList lstMissing;   // 20261026 ZJH 缺的相机名
    for (size_t i = 0; i < m_vecGroup.size(); ++i) {   // 20261026 ZJH 逐个槽
        if (!m_vecGroup[i]) lstMissing << m_lstGroupCams.at(static_cast<qsizetype>(i));   // 20261026 ZJH 空位 = 那台没到
    }
    return lstMissing;   // 20261026 ZJH 交回
}

// 20261026 ZJH 评审 S2：组里帧上的件号（硬触发 / PLC 打的；取第一个有号的）
quint64 StationRunner::groupPartNo() const {
    for (const abi::FramePtr& pSlot : m_vecGroup) {   // 20261026 ZJH 逐个槽
        if (pSlot && pSlot->nPartNo != 0) return pSlot->nPartNo;   // 20261026 ZJH 有号的那一帧
    }
    return 0;   // 20261026 ZJH 都没号
}

// 20261026 ZJH P2-c1：清组（帧放掉、池块还回去）
void StationRunner::resetGroup() {
    for (abi::FramePtr& pSlot : m_vecGroup) pSlot.reset();   // 20261026 ZJH 帧放掉（池块还回去）
    m_nGroupHave = 0;       // 20261026 ZJH 一台都没有
    m_nGroupFirstUs = 0;    // 20261026 ZJH 组空
}

// 20261026 ZJH 评审 S2：组里有帧就按无帧 NG 出掉（点名缺哪台、带组里的件号；同软触发超时的口径：计 nTimeouts、走全部出口）、清组
void StationRunner::flushGroup() {
    if (m_nGroupHave == 0) return;   // 20261026 ZJH 组空：没有要出的
    const quint64 nPartNo = groupPartNo();                                   // 20261026 ZJH 这一件
    const QString strMissing = groupMissing().join(QStringLiteral("、"));   // 20261026 ZJH 缺的
    m_nLastFlushedPartNo = nPartNo;   // 20261026 ZJH 记下：这一件晚到的帧丢掉
    resetGroup();                     // 20261026 ZJH 清
    publishTimeout(nPartNo, strMissing);   // 20261026 ZJH 无帧 NG（20261029 ZJH 件号挪到第一个参数：连续 / 硬触发没有软触发挂的号，就是组里帧上的）
}

// 20261026 ZJH P2-c1：连续 / 硬触发——组里第一帧放了超过 max(1 s, 等帧超时) 还不齐，出一条无帧 NG（点名缺哪台）、清组
void StationRunner::expireOldGroup() {
    if (m_nGroupFirstUs == 0) return;   // 20261026 ZJH 组空
    const qint64 nLimitUs = std::max<qint64>(1000 * 1000, static_cast<qint64>(m_def.nTriggerTimeoutMs) * 1000);   // 20261026 ZJH 放多久算太久
    if (foundation::nowUs() - m_nGroupFirstUs <= nLimitUs) return;   // 20261026 ZJH 还等得起
    flushGroup();   // 20261026 ZJH 放太久：组里那一件按无帧 NG 出掉（带件号、点名缺哪台）
}

// 20261005 ZJH 工作线程：请求锁里复位本轮中止标志（多帧采集那条路径不经 claimFrame，开跑前单独复位）
void StationRunner::resetRunAbort() {
    QMutexLocker reqLock(&m_reqMutex);   // 20261005 ZJH 请求锁（与 abortRequest / stop 的置位互斥）
    m_bRunAbort.store(m_bStop.load());   // 20261005 ZJH 复位成「工位是否在停」
}

// 20261005 ZJH 工作线程：一轮收尾。「正在跑」的请求号清零要在锁里（abortRequest 读它），请求本体只有工作线程碰、锁外放
void StationRunner::finishRunningRequest() {
    {
        QMutexLocker reqLock(&m_reqMutex);   // 20261005 ZJH 请求锁
        m_nRunningReqId = 0;   // 20261005 ZJH 之后再来的 abortRequest 认不出它：什么都不做
    }
    m_optRunning.reset();   // 20261005 ZJH 请求本体只有工作线程碰：锁外放
}

// 20261031 ZJH 工作线程：跑一轮流程并发布记录
void StationRunner::runOne(const abi::FramePtr& pFrame, quint64 nTriggerPartNo) {
    // 20261005 ZJH BV 对位 P1-4A：这一轮属于某个请求时（claimFrame 挪进来的），先把它的临时参数应用上——在工位线程上、
    // 紧挨着跑流程，所以与触发「原子」：不会出现 setParam 式的「参数还没生效帧先到了」。应用不上就这一轮不跑、回 Rejected
    PendingRun* pReq = m_optRunning ? &*m_optRunning : nullptr;   // 20261005 ZJH 这一轮所属的请求（没有 = 普通一轮）
    // 20261012 ZJH Q6 只取帧：认领到帧就带帧回复——不跑流程、不发布、不进统计、不调钩子（临时参数也不应用：不跑流程）
    if (pReq && pReq->req.bGrabOnly) {
        RunRecord recGrab;                                   // 20261012 ZJH 只有帧的身份与帧本身
        recGrab.strStation = m_def.strName;                  // 20261012 ZJH 工位名
        recGrab.nFrameId = pFrame->nFrameId;                 // 20261012 ZJH 帧号
        recGrab.nFrameTsUs = pFrame->nTsUs;                  // 20261012 ZJH 帧时刻
        recGrab.source = pFrame->source;                     // 20261012 ZJH 触发源
        recGrab.nPartNo = pFrame->nPartNo != 0 ? pFrame->nPartNo : pReq->req.nPartNo;   // 20261012 ZJH 帧上有号以帧为准（同 runOne）
        recGrab.bHasFrame = true;  // 20261031 ZJH 带着帧
        recGrab.bOk = true;                                  // 20261012 ZJH 取到了（没有判定可言）
        recGrab.pFrame = pFrame;                             // 20261012 ZJH 帧随回复交出去（deliverReply 不放）
        recGrab.nDoneTsUs = foundation::nowUs();             // 20261031 ZJH 完成时刻
        recGrab.nWallMs = QDateTime::currentMSecsSinceEpoch();                // 20261031 ZJH 墙钟
        deliverReply(*pReq, RunOutcome::Done, QString(), recGrab, nullptr);   // 20261012 ZJH 回 Done（无结果表）
        return;  // 20261031 ZJH 只取帧的请求到此结束
    }
    const bool bQuiet = pReq && pReq->req.bDiagnostic;   // 20261012 ZJH Q6 诊断运行：不发布、不注入通信、不计数、不调钩子
    QStringList lstOverridden;                                    // 20261005 ZJH 已应用临时参数的节点（跑完按镜像恢复）
    if (pReq && !pReq->req.vecOverrides.isEmpty()) {   // 20261005 ZJH 请求带了临时参数：先应用
        QString strOvErr;   // 20261005 ZJH 应用失败的原因
        if (!applyOverrides(pReq->req.vecOverrides, &lstOverridden, &strOvErr)) {   // 20261005 ZJH 应用不上：这一轮不跑
            restoreOverrides(lstOverridden);   // 20261005 ZJH 已经改进去的几个节点先改回来，不留半套
            QZ_LOGW("StationRunner", QStringLiteral("%1 请求 %2 的临时参数应用失败，这一轮不跑：%3").arg(m_def.strName).arg(pReq->req.nReqId).arg(strOvErr));   // 20261005 ZJH 记一笔（原因同时随回复给调用方）
            RunRecord recRejected;   // 20261005 ZJH 没跑流程：只带工位名与帧的身份，不发布
            recRejected.strStation = m_def.strName;     // 20261005 ZJH 工位名
            recRejected.nFrameId = pFrame->nFrameId;    // 20261005 ZJH 帧号
            recRejected.nFrameTsUs = pFrame->nTsUs;     // 20261005 ZJH 帧时刻
            recRejected.source = pFrame->source;        // 20261005 ZJH 触发源
            deliverReply(*pReq, RunOutcome::Rejected, strOvErr, recRejected, nullptr);   // 20261005 ZJH 回 Rejected
            return;   // 20261005 ZJH 回复已发：这一帧作废
        }
    }
    abi::ResultTable table;  // 20261031 ZJH 本轮结果表，只活在本函数栈上
    abi::RunContext rc;      // 20261031 ZJH 本轮运行上下文
    rc.frame = pFrame;       // 20261031 ZJH 本轮的帧
    rc.pTable = &table;      // 20261031 ZJH 结果表交给算子写
    // 20261005 ZJH BV 对位 P1-4A：指向本轮中止标志而不是整个工位的停止标志——abortRequest 只取消这一轮；
    // stop() 两个都置，停机照样能让算子协作退出。RunContext 布局不变（还是一个 atomic_bool*），abi 不升版
    rc.pStop = &m_bRunAbort;   // 20261005 ZJH 本轮中止标志
    // 20260913 ZJH M5：把本工位的标定交给算子（像素转物理等按它换算物理单位）。
    // 没有标定时是 nullptr，算子那边报 ConfigError——**不给一个「1 mm/px 的假标定」**：
    // 那会让读数量纲看着对、数值全错，且没有任何信息指向病因
    rc.pCalib = m_calibs.primary();   // 20261111 ZJH P4：主相机那一份（老算子照旧用它）
    rc.pCalibs = &m_calibs;           // 20261111 ZJH P4：按节点问「本节点那台相机的标定」
    rc.strStation = m_def.strName;  // 20261031 ZJH 工位名，日志与记录用
    rc.nRunSeq = m_nRunSeq.fetch_add(1) + 1;  // 20261031 ZJH 轮次号先加一再取，从 1 起
    // 20260913 ZJH M4-P4：把通道池交给算子（PLC 读/写、发送结果按通道名寻址）。
    // 锁内取一次：setCommAccess 可能在任意线程调（装配层重建通道池时）。
    // 没有 comm 段时是 nullptr，通信算子那边报 Failed 并说明「本方案未配置通信」——
    // 与标定同一条原则：**不给一个假的空实现**，那会让「明明配了却没发出去」变得无从察觉
    { QMutexLocker commLock(&m_mutex); rc.pComm = bQuiet ? nullptr : m_pComm; }   // 20261012 ZJH Q6：诊断运行不注入通信（一个字都不发出去）
    // 20260903 ZJH S1：节拍预算进截止时间（S0-b3 终审 M2 的生产写入方）。0 = 不限，引擎与算子都按 nDeadlineUs > 0 判断
    rc.nDeadlineUs = m_def.nBudgetMs > 0 ? foundation::nowUs() + static_cast<qint64>(m_def.nBudgetMs) * 1000 : 0;
    RunRecord rec;  // 20261031 ZJH 本轮记录
    rec.strStation = m_def.strName;  // 20261031 ZJH 工位名
    rec.nRunSeq = rc.nRunSeq;        // 20261031 ZJH 轮次号
    rec.nFrameId = pFrame->nFrameId;  // 20261031 ZJH 帧号
    // 20260913 ZJH HC6-T5：**以帧为准**。帧上的件号是硬触发信号或 PLC 在那一刻打下来的，
    // 比主机「我以为这是第几件」更接近真相（主机的计数会因为丢帧而错位）。
    // 帧上没有号（软触发路径上没人打）才用本次触发挂的那个；取走即清，只用一次
    // 20261029 ZJH 全仓审核 A2-4：「取走」挪到认领帧 / 多帧采集放等帧位的请求锁里（nTriggerPartNo 由调用方传进来）——
    // 原来在这里 exchange，那时等帧位早已放掉，紧接着来的下一次触发会把它改写成下一件的号
    // 20261005 ZJH BV 对位 P1-4A：请求那一轮用请求自己带的件号——一次撞上来、抢位失败的 softTrigger 会在失败前改写
    // m_nPendingPartNo（softTrigger 的既有写法），不能让它的号挂到请求的结果上。认领时照样 exchange 一次，把那个号清掉
    const quint64 nRoundPartNo = pReq ? pReq->req.nPartNo : nTriggerPartNo;   // 20261005 ZJH 这一轮挂的件号（20261029 ZJH 改名：形参已叫 nTriggerPartNo）
    rec.nPartNo = pFrame->nPartNo != 0 ? pFrame->nPartNo : nRoundPartNo;   // 20261005 ZJH 帧上有号以帧为准
    if (!bQuiet) m_nCurrentPartNo.store(rec.nPartNo);   // 20261011 ZJH Q2d：本轮件号（触发工位带给目标工位）；20261012 ZJH Q6：诊断运行不动它
    rec.nFrameTsUs = pFrame->nTsUs;                     // 20261031 ZJH 采集时刻
    rec.source = pFrame->source;                        // 20261031 ZJH 触发来源
    rec.bHasFrame = true;      // 20261031 ZJH 这一轮有帧
    // 20261010 ZJH Q1 装配：节点开始钩子（工步追踪要每个节点的开始时刻）。锁内拷一次，没装就传空函数——FlowEngine 对空函数不调，零开销
    NodeStartFn fnNodeStart;   // 20261010 ZJH 本轮用的钩子
    { QMutexLocker hookLock(&m_mutex); fnNodeStart = m_nodeStartFn; }  // 20261031 ZJH 锁内拷出节点开始钩子
    if (bQuiet) fnNodeStart = NodeStartFn();   // 20261012 ZJH Q6：诊断运行不进工步追踪
    std::function<void(const QString&)> fnEngineStart;   // 20261010 ZJH 交给引擎的那一层：补上本轮轮次号
    if (fnNodeStart) {                     // 20261031 ZJH 装了钩子才包一层补轮次号
        const quint64 nSeq = rc.nRunSeq;   // 20261010 ZJH 本轮轮次号（与 RunRecord::nRunSeq 同一个数）
        // 20261010 ZJH 钩子自己兜住异常：追踪坏了不能把节点判失败（引擎在 try 里调它，漏出去就算这个节点 Failed）
        fnEngineStart = [&fnNodeStart, nSeq, this](const QString& strNode) {
            try { fnNodeStart(nSeq, strNode); }  // 20261031 ZJH 调钩子，带轮次号与节点名
            catch (...) { QZ_LOGE("StationRunner", QStringLiteral("%1 节点开始钩子抛异常（%2）").arg(m_def.strName, strNode)); }   // i18n: skip（日志）
        };
    }
    foundation::LatencyProbe::mark(pFrame->strCamera, foundation::LatencyProbe::Stage::FlowStart);   // 20261014 ZJH Q12a-T1：跑流程之前
    rec.report = FlowEngine::run(*m_pFlow, rc, QString(), QString(), fnEngineStart);                 // 20261031 ZJH 跑流程，节点开始时回调钩子
    foundation::LatencyProbe::mark(pFrame->strCamera, foundation::LatencyProbe::Stage::FlowEnd);     // 20261014 ZJH Q12a-T1：跑流程之后
    // 20261005 ZJH BV 对位 P1-4A：临时参数只这一轮——跑完立刻用镜像值恢复（结果表里的输出已经落定，恢复不影响它）
    if (!lstOverridden.isEmpty()) restoreOverrides(lstOverridden);   // 20261005 ZJH 按镜像恢复
    // 20260903 ZJH S1 显示包（设计 §5.2）：按拓扑序（report.nodes 的顺序）收各节点的 ok/items/overlay，节点状态与耗时来自报告；
    // 节点没写 ok（S0 的算子）就按「状态 Ok 即通过」。不碰 HALCON、不抛
    // 20260908 ZJH U1-d：打包本体与三道闸门（终审 I1）已抽到 buildDisplayPack（DisplayPack.cpp），编辑器/节点设置窗口的
    // 本地试跑要用同一套口径，不能各写一份；这里只按 typeName()=="Judge" 收判定节点名字表——识别判定节点要看工具实例
    // （m_pFlow->tools），buildDisplayPack 本身不碰 FlowInstance，这一步留在调用方
    {
        QStringList lstJudge, lstImageSource;  // 20261031 ZJH 判定节点名表、图像源节点名表
        // 20261031 ZJH 遍历流程里的工具实例，按类型名收两张表
        for (const auto& kv : m_pFlow->tools) {
            if (!kv.second) continue;          // 20261031 ZJH 没建成的实例跳过
            if (kv.second->typeName() == QStringLiteral("Judge")) lstJudge << kv.first;               // 20261031 ZJH 判定节点
            if (kv.second->typeName() == QStringLiteral("ImageSource")) lstImageSource << kv.first;   // 20260909 ZJH 显示帧替换要认图像源节点
        }
        auto pPack = std::make_shared<DisplayPack>(buildDisplayPack(rec.report, table, lstJudge));    // 20261031 ZJH 打显示包：叠加图元、检查项、节点状态
        rec.bOk = pPack->bOk;  // 20261031 ZJH 工位结论取显示包的结论
        // 20260909 ZJH 用户实测「改了图片运行还是旧图」：文件/文件夹来源下把算子实际看到的图当显示帧（相机来源不变）
        rec.pFrame = displayFrameFor(table, lstImageSource, pFrame, m_lstRoutes, m_lstDiskRoutes);   // 20261111 ZJH 多路工位按流程顺序挑主帧、其余路挂同组帧；m_lstRoutes 空 = 老行为；混合工位：相机帧当主帧、读盘路挂同组帧
        rec.pDisplay = std::move(pPack);  // 20261031 ZJH 显示包挂进记录
    }
    // 20261015 ZJH Q13c-T2（设计 R7）：开放结果抄进记录——结果表只活在本函数栈上，回复与发布之前抄；清单锁内拷一份（界面线程可能正热换）。
    // 没开放就不抄（空清单零开销）；诊断运行也抄（只随回复给请求方，不发布）
    {
        QVector<ExposeItem> vecExposes;   // 20261015 ZJH 本轮用的清单
        { QMutexLocker exposeLock(&m_mutex); vecExposes = m_vecExposes; }  // 20261015 ZJH 锁内只拷清单（隐式共享，很快）就放锁，抄值在锁外做
        if (!vecExposes.isEmpty()) {   // 20261015 ZJH 有开放结果才抄
            rec.vecExposed = captureExposedValues(vecExposes, table);   // 20261015 ZJH 逐项抄值（类型转换与标志见 SolutionInterface）
            QHash<QString, abi::ToolStatus> mapStatus;   // 20261015 ZJH Q13c 评审 A-Q3：这一轮各节点的状态（没跑成的值不可信）
            for (const NodeReport& nr : rec.report.nodes) mapStatus.insert(nr.strName, nr.status);   // 20261015 ZJH 节点 → 状态
            markFailedNodeValues(rec.vecExposed, vecExposes, mapStatus);  // 20261015 ZJH 节点没跑成的，它的值摘掉有效位
        }
    }
    // 20261109 ZJH CPK 统计 P2：随件落盘的数——同开放结果，结果表只活在本函数栈上，回复与发布之前抄；工位判定（rec.bOk）上面已定（贴合残差只要判 OK 的）。
    // 两组各原子读一次指针（不取锁：界面线程改统计项时整份换，这里读到的不是旧的就是新的，不会半截）；诊断运行也抄（只随回复，不发布）
    {
        const std::shared_ptr<const RecordValueSpecs> pFixed = m_pFixedVals.load();         // 20261109 ZJH 固定组（对位结果键）
        const std::shared_ptr<const RecordValueSpecs> pSelected = m_pSelectedVals.load();   // 20261109 ZJH 选中组（工具字段）
        if (pFixed && !pFixed->isEmpty()) rec.mapVals = captureRecordValues(*pFixed, table, rec.bOk);   // 20261109 ZJH 先抄固定组
        if (pSelected && !pSelected->isEmpty()) {   // 20261109 ZJH 再抄选中组（键与固定组重复时以它为准：同一个数，抄哪份都一样）
            const QMap<QString, double> mapSel = captureRecordValues(*pSelected, table, rec.bOk);   // 20261109 ZJH 选中的工具字段
            for (auto it = mapSel.cbegin(); it != mapSel.cend(); ++it) rec.mapVals.insert(it.key(), it.value());   // 20261109 ZJH 并进去
        }
    }
    rec.nDoneTsUs = foundation::nowUs();                 // 20261031 ZJH 完成时刻
    rec.nWallMs = QDateTime::currentMSecsSinceEpoch();   // 20260927 ZJH ① 结果落库：墙钟盖一次，存图文件名与库行共用（RunRecord.h）
    rec.queueStats = m_pQueue->stats();                  // 20261031 ZJH 帧队列统计快照
    if (!bQuiet) {   // 20261012 ZJH Q6：诊断运行不进工位统计（产线的通过率、节拍不被体检冲淡）
        QMutexLocker locker(&m_mutex);                   // 20261031 ZJH 统计段与 stats 互斥
        ++m_stats.nRuns;  // 20261031 ZJH 跑过流程的轮次加一
        if (rec.report.bAborted) ++m_stats.nAborted;     // 20261031 ZJH 被中止
        else if (rec.report.bOk) ++m_stats.nOk;          // 20261031 ZJH 引擎口径成功
        else ++m_stats.nNotOk;  // 20261031 ZJH 引擎口径不成功
        if (rec.bOk) ++m_stats.nPass;                    // 20261031 ZJH 工位结论通过
        m_stats.nLastUs = rec.report.nTotalUs;           // 20261031 ZJH 最近一轮耗时
        // 20260929 ZJH 规范审查 P0-3：均值交给 MeanAccumulator（原来这里手写整数增量均值）
        m_meanUs.add(rec.report.nTotalUs);
        m_stats.nAvgUs = m_meanUs.mean();                // 20261031 ZJH 更新平均耗时
        // 20260913 ZJH HC1-T3：与 nAvgUs 同一口径、同一段临界区。这里**只记不算**——record() 是一次数组
        // 自增（纳秒级），而 quantile() 要扫 1728 个桶；分位数留到 stats() 里现算，见那边的注释
        m_latency.record(rec.report.nTotalUs);
    }
    // 20260905 ZJH S2-b Task 3：这一轮真出帧了——如果之前有过软触发超时（m_timeoutThrottle 记着"坏"），在这里
    // 报一次「恢复」，日志里就看得出超时不是一直卡着、什么时候好的。noteOk 的语义是"之前没坏过就什么也不做、
    // 返回 false"（见 LogThrottle.h），所以连续/硬触发工位（这个键从来不会被 shouldLog 标记为坏）、以及一直
    // 正常出帧的软触发工位，每帧调这一下都是一次廉价的哈希查找加返回 false，不会刷屏
    int nRecoverSuppressed = 0;
    if (m_timeoutThrottle.noteOk(QStringLiteral("timeout:") + m_def.strName, &nRecoverSuppressed)) {  // 20261031 ZJH 之前超时过、这一轮出帧了：报一次恢复
        QZ_LOGI("Station", QStringLiteral("工位 %1 软触发超时已恢复（期间抑制 %2 条）").arg(m_def.strName).arg(nRecoverSuppressed));  // 20261031 ZJH 记信息：期间压下了多少条超时告警
    }
    // 20261010 ZJH Q1 装配：一轮结束钩子排在回复之前——触发中枢收到回复时，工步追踪那一条已经成条（界面按回复去取追踪不会扑空）
    if (!bQuiet) notifyRunDone(rec);   // 20261012 ZJH Q6：诊断运行不报一轮结束
    // 20261014 ZJH Q12a-T1 延迟探针：回复之前（显示包、统计、一轮结束钩子都做完了）
    foundation::LatencyProbe::mark(pFrame->strCamera, foundation::LatencyProbe::Stage::PreReply);
    // 20261005 ZJH BV 对位 P1-4A：**先回复、再发布**。结果表只活在本函数栈上，回复要趁它还在把指定节点的标量与基准拷出去；
    // 先回复让对位引擎不必排在落盘、界面桥、IO 脉冲后面等。被中止的一轮（abortRequest / stop）回 Aborted，记录照常发布
    if (pReq) {   // 20261005 ZJH 这一轮属于某个请求：回复
        const bool bAborted = rec.report.bAborted;   // 20261005 ZJH 引擎看见本轮中止标志后协作收尾
        // 20261031 ZJH 回复请求：跑完回 Done，被中止回 Aborted 并说明
        deliverReply(*pReq, bAborted ? RunOutcome::Aborted : RunOutcome::Done,
                     bAborted ? QCoreApplication::translate("StationRunner", "工位 %1 这一轮被中止").arg(m_def.strName) : QString(),
                     rec, &table);   // 20261005 ZJH 跑完回 Done、被中止回 Aborted（带回传节点的标量与基准）
    }
    if (!bQuiet) publish(rec);   // 20261012 ZJH Q6：诊断运行不发布（不落库、不出 IO 脉冲、不进 SPC）
}

// 20261031 ZJH 发布一条无帧超时记录：等帧超时、多帧没拍齐或多相机没凑齐
void StationRunner::publishTimeout(quint64 nPartNo, const QString& strMissing) {
    // 20261012 ZJH Q6：诊断 / 只取帧请求的等帧超时只回 Timeout——不计超时、不报一轮结束、不发布那条无帧记录（不给 PLC 打 NG 脉冲）
    const bool bQuiet = m_optRunning && (m_optRunning->req.bDiagnostic || m_optRunning->req.bGrabOnly);
    RunRecord rec;  // 20261031 ZJH 超时记录
    rec.strStation = m_def.strName;  // 20261031 ZJH 工位名
    rec.nRunSeq = m_nRunSeq.fetch_add(1) + 1;  // 20261031 ZJH 轮次号照常递增
    // 20260913 ZJH HC6-T5：超时记录**也要带件号**。「第 42 件那一站没拍到图」正是主机最需要
    // 知道的一条，不带号的话它变成一条没人认领的 NG，汇总时那一件反而显示为「工位缺席」
    // 20261029 ZJH 全仓审核 A2-4：件号由调用方传进来——软触发类在判超时 / 多帧采集放等帧位的请求锁里已经取走（原来在这里 exchange，
    // 等帧位早已放掉，下一次触发会改写它）；连续 / 硬触发的不齐组传组里帧上的件号（20261026 ZJH P2-c1）
    rec.nPartNo = nPartNo;
    if (m_optRunning) rec.nPartNo = m_optRunning->req.nPartNo;   // 20261005 ZJH BV 对位 P1-4A：请求超时带请求自己的件号（理由同 runOne）
    rec.bHasFrame = false;  // 20261031 ZJH 这一轮没有帧
    rec.nDoneTsUs = foundation::nowUs();                 // 20261031 ZJH 完成时刻
    rec.nWallMs = QDateTime::currentMSecsSinceEpoch();   // 20260927 ZJH ① 结果落库：超时记录同样要标日期（库里按天查、按天修剪）
    // 20260903 ZJH 终审 M1：超时记录的触发源要如实写这个工位是怎么被触发的（Ruling 15 刚立的规矩），不能留默认的
    // Continuous——超时只可能发生在软触发工位上，标成连续触发会让界面/日志里的这条记录指向错误的排查方向。
    // nFrameTsUs 保持 0：这一轮根本没有帧，没有采集时刻可写，读的人靠 bHasFrame=false 分辨
    rec.source = triggerSourceOf(m_def.trigger);
    rec.report.bOk = false;  // 20261031 ZJH 引擎口径不通过
    rec.queueStats = m_pQueue->stats();  // 20261031 ZJH 帧队列统计快照
    // 20260903 ZJH 终审 M1：超时**不计入 nRuns**，只计 nTimeouts。nRuns 是「真正跑过流程的轮次」，nAvgUs 是这些轮次
    // 的增量均值（见 runOne）；超时那轮没跑流程、没有耗时可算，计进 nRuns 却不更新 nAvgUs，就会让均值的分母被污染，
    // 超时越多均值被拉得越低。两个数各管各的：nRuns/nAvgUs 说「跑起来有多快」，nTimeouts 说「有多少次压根没跑成」
    quint64 nTimeoutsNow = 0;   // 20260905 ZJH 锁内自增顺带取走当前累计值，日志文案里要报「累计第几次」
    if (!bQuiet) { QMutexLocker locker(&m_mutex); nTimeoutsNow = ++m_stats.nTimeouts; }   // 20261012 ZJH Q6：诊断的不计
    // 20260905 ZJH S2-b Task 3：软触发工位一旦长期掉线/取不到帧，每一轮 loopOnce() 都会走到这里——不节流的话，
    // 一个卡住的工位能在几分钟内刷出成百上千条一模一样的 Warn，把 Logger 队列挤爆（droppedCount 涨，
    // 真正有用的日志反而被顶掉）。键="timeout:"+工位名（同一工位的连续超时算一种状态，与另一工位互不影响），
    // 状态码固定传 1（这个类只有"超时"这一种坏状态，用什么数字不重要，同一处 shouldLog/noteOk 只要前后一致），
    // 窗口 1 s：与 CameraSupervisor::m_logThrottle 的节流思路一致，见其成员注释。nowUs 直接复用上面已经取过的
    // rec.nDoneTsUs，不必再问一次时钟——两者本来就该是同一个"现在"
    int nSuppressed = 0;
    if (!bQuiet && m_timeoutThrottle.shouldLog(QStringLiteral("timeout:") + m_def.strName, 1, rec.nDoneTsUs, &nSuppressed)) {   // 20261012 ZJH Q6：诊断的不记产线告警
        if (strMissing.isEmpty()) {  // 20261031 ZJH 没有缺相机名单：普通等帧超时
            // 20261031 ZJH 告警：超时限值、累计次数、压下的条数
            QZ_LOGW("Station", QStringLiteral("工位 %1 软触发超时（timeoutMs=%2，累计 %3 次，期间抑制 %4 条）")
                        .arg(m_def.strName).arg(m_def.nTriggerTimeoutMs).arg(nTimeoutsNow).arg(nSuppressed));
        } else {   // 20261026 ZJH P2-c1：多相机没凑齐——点名缺哪台（现场直接去看那台相机 / 那根触发线）
            // 20261026 ZJH 评审 m4：不报 timeoutMs（连续 / 硬触发的限值是 max(1 s, 超时)、硬触发还会因下一件来了提前出），报件号
            QZ_LOGW("Station", QStringLiteral("工位 %1 多相机没凑齐：缺 %2 的帧（件号 %3，累计 %4 次，期间抑制 %5 条）")
                        .arg(m_def.strName, strMissing).arg(rec.nPartNo).arg(nTimeoutsNow).arg(nSuppressed));
        }
    }
    // 20261015 ZJH Q13c-T2：超时记录也带整份开放结果清单、标志全 0（本轮没算）——消费方（PLC 结果区、面板）按清单逐项处理，不必另判「这条没有」
    {
        QVector<ExposeItem> vecExposes;   // 20261015 ZJH 清单
        { QMutexLocker exposeLock(&m_mutex); vecExposes = m_vecExposes; }  // 20261015 ZJH 锁内拷一份（界面线程可能正热换），出块即放锁
        if (!vecExposes.isEmpty()) rec.vecExposed = captureExposedValues(vecExposes, abi::ResultTable());   // 20261015 ZJH 空表：每项都是「本轮没算」
    }
    if (!bQuiet) notifyRunDone(rec);   // 20261010 ZJH Q1 装配：超时的无帧记录同样报一轮结束（追踪里要看得见「这一下没拍到」）
    // 20261005 ZJH BV 对位 P1-4A：请求的等帧超时——先回 Timeout、再照常发布这条无帧记录（运行画面 / 统计 / NG 脉冲照旧）
    if (m_optRunning) {   // 20261005 ZJH 这次超时属于某个请求
        const qint64 nWaitedMs = (rec.nDoneTsUs - m_optRunning->nArmTsUs) / 1000;   // 20261005 ZJH 实际等了多久（日志与界面报文用）
        // 20261026 ZJH P2-c1：多相机没凑齐时点名缺哪台
        const QString strWhy = strMissing.isEmpty()
                                   ? QCoreApplication::translate("StationRunner", "工位 %1 等帧超时（等了 %2 ms 没有新帧）").arg(m_def.strName).arg(nWaitedMs)
                                   : QCoreApplication::translate("StationRunner", "工位 %1 等帧超时（等了 %2 ms，缺相机 %3 的帧）").arg(m_def.strName).arg(nWaitedMs).arg(strMissing);
        deliverReply(*m_optRunning, RunOutcome::Timeout, strWhy, rec, nullptr);   // 20261005 ZJH 回 Timeout（无帧、无结果表）
    }
    if (!bQuiet) publish(rec);   // 20261012 ZJH Q6：诊断的不发布
}

// 20261010 ZJH Q1 装配：一轮结束钩子（工位线程上调；锁内拷、锁外调；抛了只记日志）
void StationRunner::notifyRunDone(const RunRecord& rec) {
    RunDoneFn fn;   // 20261010 ZJH 拷出来的钩子
    { QMutexLocker locker(&m_mutex); fn = m_runDoneFn; }  // 20261031 ZJH 锁内拷出一轮结束钩子
    if (!fn) return;   // 20261010 ZJH 没装：什么都不做
    try { fn(rec); }   // 20261031 ZJH 调钩子，异常只记日志
    catch (...) { QZ_LOGE("StationRunner", QStringLiteral("%1 一轮结束钩子抛异常").arg(m_def.strName)); }   // i18n: skip（日志）
}

// 20261031 ZJH 把一条记录交给发布回调：锁内拷、锁外调，异常只记日志
void StationRunner::publish(const RunRecord& rec) {
    RecordPublisher fn;  // 20261031 ZJH 拷出来的发布回调
    { QMutexLocker locker(&m_mutex); fn = m_publisher; }  // 20261031 ZJH 锁内拷出
    if (!fn) return;     // 20261031 ZJH 没装发布回调：不发
    try { fn(rec); }     // 20261031 ZJH 调发布回调
    // 20261031 ZJH 回调抛标准异常：记错误日志，不让工作线程挂
    catch (const std::exception& e) { QZ_LOGE("StationRunner", QStringLiteral("publisher threw: %1").arg(QString::fromUtf8(e.what()))); }
    catch (...) { QZ_LOGE("StationRunner", QStringLiteral("publisher threw")); }  // 20261031 ZJH 其他异常同样只记日志
}

}

namespace quartz::vision {

// 20260929 ZJH M9 C6c（设计 §1「C6 细化」C6c）：多帧采集的一组——工作线程上按步走：钩子改参 / 设光源 → 软触发 → 等这一步的帧（每步各等一个工位超时），
// 收齐 N 帧拼成帧组跑一轮；任何一步没配上、没触发出去、没等到帧，这一组记超时（件号照登记的走）。停机时这一组作废、不发记录
void StationRunner::runCaptureSequence() {
    const int nSteps = static_cast<int>(m_def.vecCaptureSteps.size());  // 20261031 ZJH 一组要拍几步
    // 先清掉队列里残留的帧（上一组超时后才晚到的那帧）——不清的话会被当成这一组的第一帧。按丢弃计数，统计恒等式照样成立
    m_pQueue->clear();
    TriggerFn fnTrigger;  // 20261031 ZJH 软触发函数，锁内拷出
    CaptureStepFn fnStep;  // 20261031 ZJH 单步钩子（改参、设光源），锁内拷出
    {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 两个回调都归 m_mutex
        fnTrigger = m_triggerFn;        // 20261031 ZJH 拷触发函数
        fnStep = m_captureStepFn;       // 20261031 ZJH 拷单步钩子
    }
    std::vector<abi::FramePtr> vecFrames;   // 收到的各步帧
    vecFrames.reserve(static_cast<size_t>(nSteps));  // 20261031 ZJH 按步数预留
    // 20261031 ZJH 逐步：改参 → 触发 → 等这一步的帧，停机就提前收手
    for (int i = 0; i < nSteps && !m_bStop.load(); ++i) {
        QString strErr;                        // 20261031 ZJH 这一步配不上的原因
        if (fnStep && !fnStep(i, &strErr)) {   // 改参、设光源（装配层钩子，相机控制锁里）
            QZ_LOGW("StationRunner", QStringLiteral("%1 多帧采集第 %2 步没配上：%3").arg(m_def.strName).arg(i + 1).arg(strErr));  // 20261031 ZJH 这一步没配上：记警告，整组作废
            break;
        }
        if (!fnTrigger || !fnTrigger()) {  // 20261031 ZJH 没有触发函数或触发失败
            // 触发发不出去（相机拒了 / 正被停下或重连）：照「这一步没等到帧」处理——往下等满这一步的超时再记整组超时，不当场记。
            // 停机时装配层先停相机、后停工位，当场记会在这个空当里平白给 PLC 打一个 NG 脉冲；等着的时候停机信号一到，这一组就作废（同单帧工位）
            QZ_LOGW("StationRunner", QStringLiteral("%1 多帧采集第 %2 步触发失败").arg(m_def.strName).arg(i + 1));
        }
        const qint64 nDeadlineUs = foundation::nowUs() + static_cast<qint64>(m_def.nTriggerTimeoutMs) * 1000;   // 每步各等一个工位超时
        abi::FramePtr pFrame;  // 20261031 ZJH 这一步收到的帧
        bool bGot = false;     // 20261031 ZJH 收到没有
        while (!m_bStop.load() && foundation::nowUs() < nDeadlineUs) {   // 50 ms 一醒：停机要快
            if (m_pQueue->pop(pFrame, 50)) { bGot = true; break; }       // 20261031 ZJH 取到一帧就收下，跳出等待
        }
        if (!bGot) break;  // 20261031 ZJH 这一步没等到帧：整组记超时
        vecFrames.push_back(std::move(pFrame));  // 20261031 ZJH 收下这一步的帧
    }
    // 20261029 ZJH 全仓审核 A2-4：件号与放等帧位一起在请求锁里做（同 claimFrame）——原来先放位、到 runOne / publishTimeout 才取件号，
    // 中间来的下一次触发会把它改写成下一件的号
    quint64 nGroupPartNo = 0;   // 20261029 ZJH 这一组挂的件号
    {
        QMutexLocker reqLock(&m_reqMutex);           // 20261029 ZJH 请求锁（与上膛互斥）
        nGroupPartNo = m_nPendingPartNo.exchange(0);  // 20261029 ZJH 取走即清
        m_bWaitingFrame.store(false);                // 20261029 ZJH 再放等帧位：之后的触发可以上膛下一组
    }
    if (m_bStop.load()) return;   // 停机：这一组作废，不发记录
    if (static_cast<int>(vecFrames.size()) < nSteps) { publishTimeout(nGroupPartNo); return; }   // 有一步没拍成：整组记超时（20261029 ZJH 带这一组的件号）
    QString strErr;      // 20261031 ZJH 拼帧组失败的原因
    const abi::FramePtr pGroup = buildFrameGroup(vecFrames, &strErr);  // 20261031 ZJH 各步帧拼成一个多通道组帧
    vecFrames.clear();   // 放掉各步帧：组帧是拷出来的，池块这就回池
    if (!pGroup) {       // 20261031 ZJH 拼不成
        QZ_LOGW("StationRunner", QStringLiteral("%1 多帧采集拼帧组失败：%2").arg(m_def.strName, strErr));  // 20261031 ZJH 记警告
        publishTimeout(nGroupPartNo);   // 20261029 ZJH 记超时，带这一组的件号
        return;        // 20261031 ZJH 这一组作废
    }
    resetRunAbort();   // 20261005 ZJH BV 对位 P1-4A：这条路径不经 claimFrame，开跑前单独复位本轮中止标志（rc.pStop 指向它）
    runOne(pGroup, nGroupPartNo);   // 20261029 ZJH 件号随组帧传下去
}

}

namespace quartz::vision {

// ======================= 20261005 ZJH BV 对位 P1-4A：按请求跑一轮 =======================

bool StationRunner::requestAwaitingFrame(quint64 nReqId) {
    QMutexLocker reqLock(&m_reqMutex);                                   // 20261014 ZJH Q10c 评审 A-I1：与上膛、认领、撤销同一把锁
    return m_optArmed.has_value() && m_optArmed->req.nReqId == nReqId;   // 20261014 ZJH 还在上膛表里 = 还没认领到帧
}

// 20261031 ZJH 按请求跑一轮：两道闸门核完后上膛，必要时戳相机（契约见头文件）
bool StationRunner::requestRun(const RunRequest& req, RunReplyFn fnReply, QString* pErr) {
    // 20261005 ZJH 闸门一：与 softTrigger 同款——中毒（下面要取锁，可能永远拿不到）、没在跑、不是等外部触发的工位
    if (m_bPoisoned.load()) { if (pErr) *pErr = QCoreApplication::translate("StationRunner", "工位已被强制终止，需重启进程"); return false; }   // 20261005 ZJH 中毒：拒
    if (!m_bRunning.load()) { if (pErr) *pErr = QCoreApplication::translate("StationRunner", "工位 %1 没在运行").arg(m_def.strName); return false; }   // 20261005 ZJH 没在跑：拒（锁里还会再核一次，见下）
    // 20261005 ZJH 连续 / 硬触发工位的帧不由本次请求触发出来，「请求之后的第一帧」无从谈起（QZ-24：对位工位一律配软触发）
    if (!waitsForTrigger(m_def.trigger)) {
        if (pErr) *pErr = QCoreApplication::translate("StationRunner", "工位 %1 是 %2 触发，按请求运行只支持软触发 / IO 触发工位").arg(m_def.strName, QLatin1String(triggerModeName(m_def.trigger)));   // 20261005 ZJH 点名触发模式
        return false;   // 20261005 ZJH 拒
    }
    // 20261005 ZJH 多帧采集一次触发拍一组、按步改相机参数，P1 的位置工位用不到，不叠这一层复杂度
    if (!m_def.vecCaptureSteps.isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("StationRunner", "工位 %1 配了多帧采集，不支持按请求运行").arg(m_def.strName);   // 20261005 ZJH 原因
        return false;   // 20261005 ZJH 拒
    }
    if (req.nReqId == 0) { if (pErr) *pErr = QCoreApplication::translate("StationRunner", "请求号不能为 0"); return false; }   // 20261005 ZJH 0 留作「当前一轮不属于任何请求」
    if (!fnReply) { if (pErr) *pErr = QCoreApplication::translate("StationRunner", "回复回调为空"); return false; }   // 20261005 ZJH 没有回调就没有「恰好一次回复」可言
    // 20261005 ZJH 闸门二：临时参数在调用线程同步预检（节点在、键是该类型声明过的、合并镜像值后过得了规格），错误当场说清楚，
    // 不留到工位线程上才发现。规格表从注册表取（注册表自带锁），锁外取
    QHash<QString, QVector<abi::ParamSpec>> mapSpecs;   // 20261005 ZJH 节点名 → 它的参数规格
    // 20261005 ZJH 逐条临时参数核节点与键
    for (const RunOverride& ov : req.vecOverrides) {
        const FlowNode* pNode = m_def.flow.node(ov.strNode);   // 20261005 ZJH m_def 是构造后只读的副本，不需要锁
        if (!pNode) { if (pErr) *pErr = QCoreApplication::translate("StationRunner", "节点不存在：%1").arg(ov.strNode); return false; }   // 20261005 ZJH 节点不在：拒
        if (!mapSpecs.contains(ov.strNode)) mapSpecs.insert(ov.strNode, m_registry.paramSpecs(pNode->strType));   // 20261005 ZJH 每个节点只查一次
        const QVector<abi::ParamSpec> vecSpecs = mapSpecs.value(ov.strNode);   // 20261005 ZJH 这个节点类型的规格
        bool bKnownKey = false;   // 20261005 ZJH 这个键是不是该类型声明过的
        for (const abi::ParamSpec& s : vecSpecs) if (s.strKey == ov.strKey) { bKnownKey = true; break; }   // 20261005 ZJH 在规格表里找键
        if (!bKnownKey) { if (pErr) *pErr = QCoreApplication::translate("StationRunner", "节点 %1 没有参数 %2").arg(ov.strNode, ov.strKey); return false; }   // 20261005 ZJH 键不在：拒
    }
    TriggerFn fn;   // 20261005 ZJH 本工位的触发函数（锁内拷一份，锁外调）
    {
        QMutexLocker locker(&m_mutex);   // 20261005 ZJH 镜像与触发函数都归 m_mutex
        QHash<QString, abi::ParamSet> mapSets;   // 20261005 ZJH 节点名 → 镜像值 + 覆盖键
        // 20261005 ZJH 按节点合并：镜像值打底、覆盖键盖上
        for (const RunOverride& ov : req.vecOverrides) {
            if (!mapSets.contains(ov.strNode)) mapSets.insert(ov.strNode, effectiveParamsLocked(ov.strNode));   // 20261005 ZJH 第一次见这个节点：取镜像（20261015 ZJH Q13d-T1：⊕ 会话覆盖）
            mapSets[ov.strNode].set(ov.strKey, ov.value);   // 20261005 ZJH 盖上这一条
        }
        // 20261005 ZJH ParamSet::validate 是纯计算，锁内跑无死锁风险（同 setParam）
        for (auto it = mapSets.begin(); it != mapSets.end(); ++it) {
            QString strValErr;   // 20261005 ZJH 校验失败原因
            // 20261005 ZJH 过不了规格：拒
            if (!abi::ParamSet::validate(mapSpecs.value(it.key()), it.value(), &strValErr)) {
                if (pErr) *pErr = QCoreApplication::translate("StationRunner", "节点 %1 的临时参数不合规格：%2").arg(it.key(), strValErr);   // 20261005 ZJH 原因
                return false;   // 20261005 ZJH 拒
            }
        }
        fn = m_triggerFn;   // 20261005 ZJH 拷触发函数
    }
    const int nTimeoutMs = req.nTimeoutMs > 0 ? req.nTimeoutMs : m_def.nTriggerTimeoutMs;   // 20261005 ZJH 请求没给就用工位的软触发超时
    {
        // 20261005 ZJH 上膛：整段在请求锁里，工作线程认领帧（claimFrame）与判超时也在这把锁里——它要么看见完整的请求，要么没看见等帧位
        QMutexLocker reqLock(&m_reqMutex);   // 20261005 ZJH 请求锁
        // 20261006 ZJH 评审 F3：锁里再核一次「在跑、没中毒」。开头那次检查在锁外，stop() 可能恰好在它之后把 m_bRunning 换成假、
        // join 完工作线程、收走上膛表——这时再上膛，请求就挂在一个没有工作线程的工位上，「返回真 ⇒ 恰好一次回复」被打破。
        // stop() 先 exchange 再进这把锁，所以锁里看到真 = stop 收上膛表那一步一定还在后面，会把这次请求回 Aborted
        if (!m_bRunning.load() || m_bPoisoned.load()) {
            if (pErr) *pErr = QCoreApplication::translate("StationRunner", "工位 %1 没在运行").arg(m_def.strName);   // 20261006 ZJH 原因
            return false;   // 20261006 ZJH 不上膛、不回复
        }
        bool bExpected = false;   // 20261005 ZJH 等帧位必须是空的
        // 20261005 ZJH 上一个请求或一次软触发还没取到帧：不叠加（同 softTrigger 的「触发不叠加」），由调用方决定等还是放弃
        if (!m_bWaitingFrame.compare_exchange_strong(bExpected, true)) {
            if (pErr) *pErr = QCoreApplication::translate("StationRunner", "工位 %1 正在等上一次触发的帧，不能再上膛").arg(m_def.strName);   // 20261005 ZJH 原因
            return false;   // 20261005 ZJH 拒
        }
        m_pQueue->clear();   // 20261005 ZJH 队列里残留的帧全是请求之前的：清掉（按丢弃计数，队列统计恒等式照样成立）
        PendingRun run;      // 20261005 ZJH 这次请求的内部状态
        run.req = req;                                                               // 20261005 ZJH 入参原样
        run.fnReply = std::move(fnReply);                                            // 20261005 ZJH 回调（之后只回一次）
        run.nArmTsUs = foundation::nowUs();                                          // 20261005 ZJH 上膛时刻：早于它到达的帧一律是陈帧
        run.nDeadlineUs = run.nArmTsUs + static_cast<qint64>(nTimeoutMs) * 1000;   // 20261005 ZJH 等帧截止
        m_nArmTsUs.store(run.nArmTsUs);   // 20261026 ZJH P2-c1：上膛时刻（多相机凑组按它清组、丢陈帧）
        m_optArmed = std::move(run);                                                 // 20261005 ZJH 存进上膛表
        m_condArmed.wakeAll();                                                       // 20261013 ZJH Q10a-T5b 上膛完整了：叫醒空闲的工作线程
    }
    if (!req.bFire) return true;   // 20261005 ZJH 只上膛：由调用方统一戳相机（共用相机一帧多站）或之后 fireTrigger()
    if (!fn || fn()) return true;  // 20261005 ZJH 没装触发函数（帧由别处送，同 softTrigger 的口径）或触发成功
    // 20261005 ZJH 触发失败：把自己上的膛撤回来。请求可能已经被别人认领（abortRequest 回过 Aborted、或工作线程判了超时）——
    // 那时回复已经 / 将会发出，按契约只能返回真，不能再返回假让调用方以为「没有回复」
    {
        QMutexLocker reqLock(&m_reqMutex);   // 20261005 ZJH 请求锁
        // 20261005 ZJH 还是我们上的那一膛：撤
        if (m_optArmed && m_optArmed->req.nReqId == req.nReqId) {
            m_optArmed.reset();             // 20261005 ZJH 撤掉请求（回调随之丢弃，不回复）
            m_bWaitingFrame.store(false);   // 20261005 ZJH 放掉等帧位
            if (pErr) *pErr = QCoreApplication::translate("StationRunner", "工位 %1 触发失败（相机拒绝软触发或没在取流）").arg(m_def.strName);   // 20261005 ZJH 原因
            return false;   // 20261005 ZJH 没上膛 ⇒ 不会有回复
        }
    }
    return true;   // 20261005 ZJH 已被认领：回复会恰好来一次
}

// 20261031 ZJH 只戳本工位的触发函数（配只上膛的请求用）
bool StationRunner::fireTrigger() {
    // 20261005 ZJH 中毒 / 没在跑 / 不是等外部触发的工位：没有可戳的（同 softTrigger 的闸门）
    if (m_bPoisoned.load() || !m_bRunning.load() || !waitsForTrigger(m_def.trigger)) return false;
    if (!m_bWaitingFrame.load()) return false;   // 20261005 ZJH 没上膛：戳出来的帧没人要，只会变成下一次的陈帧
    TriggerFn fn;   // 20261005 ZJH 锁内拷、锁外调（同 softTrigger）
    { QMutexLocker locker(&m_mutex); fn = m_triggerFn; }   // 20261005 ZJH 拷触发函数
    return fn ? fn() : false;   // 20261005 ZJH 没装触发函数：什么都没戳，如实返回假
}

// 20261031 ZJH 取消一个请求：等帧中当场回 Aborted，正在跑就置本轮中止
void StationRunner::abortRequest(quint64 nReqId) {
    if (nReqId == 0 || m_bPoisoned.load()) return;   // 20261005 ZJH 0 不是请求号；中毒后取不得锁
    std::optional<PendingRun> optAborted;   // 20261005 ZJH 还在等帧、被这里取走的请求
    {
        QMutexLocker reqLock(&m_reqMutex);   // 20261005 ZJH 请求锁
        // 20261005 ZJH 等帧中：当场取走，下面回 Aborted
        if (m_optArmed && m_optArmed->req.nReqId == nReqId) {
            optAborted = std::move(m_optArmed);   // 20261005 ZJH 取走
            m_optArmed.reset();                   // 20261005 ZJH 上膛表清空
            m_bWaitingFrame.store(false);         // 20261005 ZJH 撤销等待：工作线程弹到的帧在 claimFrame 里会被丢掉
            m_pQueue->clear();                    // 20261005 ZJH 这次请求触发出来的帧若已到队里也一并清掉，别留成下一次的陈帧
        } else if (m_nRunningReqId == nReqId) {   // 20261031 ZJH 正在跑这个请求
            m_bRunAbort.store(true);              // 20261005 ZJH 正在跑：置本轮中止标志，算子协作退出后由工作线程回 Aborted
        }
        // 20261005 ZJH 其余（已回复过、不认识的号）：什么都不做
    }
    // 20261005 ZJH 锁外回复（回调不可控，不能持锁调）
    if (optAborted) {
        RunRecord rec;                                  // 20261005 ZJH 没有帧、没跑流程：只带工位名
        rec.strStation = m_def.strName;                 // 20261005 ZJH 工位名
        rec.source = triggerSourceOf(m_def.trigger);    // 20261005 ZJH 触发源标签
        deliverReply(*optAborted, RunOutcome::Aborted, QCoreApplication::translate("StationRunner", "工位 %1 的请求已取消").arg(m_def.strName), rec, nullptr);   // 20261005 ZJH 回 Aborted
    }
}

// 20261031 ZJH 工作线程：把请求的临时参数按节点合并后应用到流程实例
bool StationRunner::applyOverrides(const QVector<RunOverride>& vecOverrides, QStringList* pApplied, QString* pErr) {
    // 20261005 ZJH 按节点合并成整套值集：基于**此刻**的镜像（含本轮开头已应用的热更新）再盖上覆盖键。
    // 用此刻的镜像而不是上膛那一刻的：上膛后到开跑之间用户改过的参数这一轮照样生效，只有被覆盖的那几个键换成临时值
    QStringList lstNodes;                    // 20261005 ZJH 节点按首次出现的顺序应用
    QHash<QString, abi::ParamSet> mapSets;   // 20261005 ZJH 节点名 → 整套值集
    {
        QMutexLocker locker(&m_mutex);   // 20261005 ZJH 镜像归 m_mutex
        // 20261005 ZJH 逐条合并
        for (const RunOverride& ov : vecOverrides) {
            // 20261005 ZJH 第一次见这个节点：镜像打底、记顺序
            if (!mapSets.contains(ov.strNode)) {
                mapSets.insert(ov.strNode, effectiveParamsLocked(ov.strNode));   // 20261005 ZJH 镜像值（20261015 ZJH Q13d-T1：⊕ 会话覆盖；节点不在时给空值集）
                lstNodes << ov.strNode;   // 20261005 ZJH 记顺序
            }
            mapSets[ov.strNode].set(ov.strKey, ov.value);   // 20261005 ZJH 盖上这一条
        }
    }
    // 20261005 ZJH 逐个节点应用
    for (const QString& strNode : lstNodes) {
        pApplied->append(strNode);   // 20261005 ZJH 先记再改：applyParams 失败时算子可能已经改了一半，也要按镜像恢复它
        QString strErr;              // 20261005 ZJH 应用失败原因
        // 20261005 ZJH 应用不上：整轮作废（调用方按镜像恢复已记下的节点）
        if (!FlowEngine::applyParams(*m_pFlow, strNode, mapSets.value(strNode), &strErr)) {
            if (pErr) *pErr = QCoreApplication::translate("StationRunner", "节点 %1 的临时参数应用失败：%2").arg(strNode, strErr);   // 20261005 ZJH 原因
            return false;   // 20261005 ZJH 失败（调用方按镜像恢复，恢复处会重算绑定）
        }
    }
    m_calibs.refreshOrigins(m_pFlow->flow);   // 20261111 ZJH P4 评审 S2：这一次请求的临时改参（PLC 迭代参数）可能改到引用，本轮的绑定要跟上
    return true;   // 20261005 ZJH 全部应用上了
}

// 20261015 ZJH Q13d-T1：镜像 ⊕ 会话覆盖（调用方持 m_mutex）。镜像里没有时取节点的方案值；节点不在给空值集
abi::ParamSet StationRunner::effectiveParamsLocked(const QString& strNode) const {
    const FlowNode* pNode = m_def.flow.node(strNode);   // 20261015 ZJH 节点定义（m_def 构造后只读）
    abi::ParamSet params = m_mapParamMirror.value(strNode, pNode ? pNode->params : abi::ParamSet{});   // 20261015 ZJH 镜像（纯配方值 + 热更新）
    for (const RunOverride& ov : m_vecSession) {   // 20261015 ZJH 盖上这个节点的会话覆盖
        if (ov.strNode == strNode) params.set(ov.strKey, ov.value);   // 20261015 ZJH 只盖本节点的
    }
    return params;   // 20261015 ZJH 交回
}

// 20261015 ZJH Q13d-T1：设会话覆盖——调用线程同步核（节点、键、合并后过规格且不被钳），过了锁内换、置「待应用」
bool StationRunner::setSessionOverrides(const QVector<RunOverride>& vecOverrides, QString* pErr) {
    if (m_bPoisoned.load()) { if (pErr) *pErr = QCoreApplication::translate("StationRunner", "工位已被强制终止，需重启进程"); return false; }   // 20261015 ZJH 中毒不取锁
    QHash<QString, QVector<abi::ParamSpec>> mapSpecs;   // 20261015 ZJH 节点名 → 它的参数规格（注册表自带锁，锁外取）
    for (const RunOverride& ov : vecOverrides) {   // 20261015 ZJH 逐条核节点与键
        const FlowNode* pNode = m_def.flow.node(ov.strNode);   // 20261015 ZJH m_def 构造后只读
        if (!pNode) { if (pErr) *pErr = QCoreApplication::translate("StationRunner", "节点不存在：%1").arg(ov.strNode); return false; }   // 20261015 ZJH 节点不在：拒
        if (!mapSpecs.contains(ov.strNode)) mapSpecs.insert(ov.strNode, m_registry.paramSpecs(pNode->strType));   // 20261015 ZJH 每个节点只查一次
        bool bKnownKey = false;   // 20261015 ZJH 这个键是不是该类型声明过的
        for (const abi::ParamSpec& sp : mapSpecs.value(ov.strNode)) bKnownKey = bKnownKey || sp.strKey == ov.strKey;   // 20261015 ZJH 在规格表里找键
        if (!bKnownKey) { if (pErr) *pErr = QCoreApplication::translate("StationRunner", "节点 %1 没有参数 %2").arg(ov.strNode, ov.strKey); return false; }   // 20261015 ZJH 键不在：拒
    }
    QMutexLocker locker(&m_mutex);   // 20261015 ZJH 镜像与会话归 m_mutex；核与换在同一把锁里（核的底数就是要换上去的那一刻的镜像）
    QHash<QString, abi::ParamSet> mapSets;   // 20261015 ZJH 节点名 → 镜像 + 新覆盖（不带旧会话：整组替换）
    for (const RunOverride& ov : vecOverrides) {   // 20261015 ZJH 按节点合并
        if (!mapSets.contains(ov.strNode)) mapSets.insert(ov.strNode, m_mapParamMirror.value(ov.strNode, m_def.flow.node(ov.strNode)->params));   // 20261015 ZJH 第一次见这个节点：镜像打底
        mapSets[ov.strNode].set(ov.strKey, ov.value);   // 20261015 ZJH 盖上这一条
    }
    for (auto it = mapSets.begin(); it != mapSets.end(); ++it) {   // 20261015 ZJH 逐个节点过规格（validate 是纯计算，锁内跑无死锁风险，同 setParam）
        QString strValErr;            // 20261015 ZJH 校验失败原因
        QStringList lstCorrections;   // 20261015 ZJH 被钳的键
        if (!abi::ParamSet::validate(mapSpecs.value(it.key()), it.value(), &strValErr, &lstCorrections)) {   // 20261015 ZJH 过不了规格：拒
            if (pErr) *pErr = QCoreApplication::translate("StationRunner", "节点 %1 的临时参数不合规格：%2").arg(it.key(), strValErr);   // 20261015 ZJH 写拒因
            return false;   // 20261015 ZJH 整组拒，会话不动
        }
        if (!lstCorrections.isEmpty()) {   // 20261015 ZJH validate 是钳位不是拒绝：被钳了也算不过（迭代参数要无损，照 MERLIC）
            if (pErr) *pErr = QCoreApplication::translate("StationRunner", "节点 %1 的临时参数超出范围：%2").arg(it.key(), lstCorrections.join(QCoreApplication::translate("StationRunner", "；")));   // 20261015 ZJH 写拒因（列出被钳的键）
            return false;   // 20261015 ZJH 整组拒，会话不动
        }
    }
    m_vecSession = vecOverrides;   // 20261015 ZJH 整组替换
    m_bSessionDirty = true;        // 20261015 ZJH 工位线程下一轮开跑前应用（没在跑时 start 应用）
    return true;                   // 20261015 ZJH 成功
}

// 20261015 ZJH Q13d-T1：读当前的会话覆盖（用例 / 界面看）
QVector<RunOverride> StationRunner::sessionOverrides() const {
    if (m_bPoisoned.load()) return {};   // 20261015 ZJH 中毒不取锁（同 stats）
    QMutexLocker locker(&m_mutex);       // 20261015 ZJH 会话归 m_mutex
    return m_vecSession;                 // 20261015 ZJH 交回一份拷贝
}

// 20261015 ZJH Q13d-T1：工作线程——会话覆盖换过就应用一次：旧会话与新会话涉及的节点都按「镜像 ⊕ 新会话」重设（清掉的节点回到镜像值）
void StationRunner::applySessionIfDirty() {
    QStringList lstNodes = m_lstSessionApplied;   // 20261015 ZJH 旧会话涉及的节点（要恢复的也在里面）
    QStringList lstNew;                           // 20261015 ZJH 新会话涉及的节点
    {
        QMutexLocker locker(&m_mutex);   // 20261015 ZJH 会话归 m_mutex
        if (!m_bSessionDirty) return;    // 20261015 ZJH 没换过：什么都不做（每轮只多一次锁内读）
        m_bSessionDirty = false;         // 20261015 ZJH 取走
        for (const RunOverride& ov : m_vecSession) {   // 20261015 ZJH 新会话的节点
            if (!lstNew.contains(ov.strNode)) lstNew << ov.strNode;   // 20261015 ZJH 去重
        }
    }
    for (const QString& strNode : lstNew) {   // 20261015 ZJH 并进要处理的节点
        if (!lstNodes.contains(strNode)) lstNodes << strNode;   // 20261015 ZJH 去重
    }
    for (const QString& strNode : lstNodes) {   // 20261015 ZJH 逐个节点按此刻的「镜像 ⊕ 会话」应用
        abi::ParamSet params;   // 20261015 ZJH 要应用的整套值
        {
            QMutexLocker locker(&m_mutex);              // 20261015 ZJH 镜像与会话归 m_mutex
            params = effectiveParamsLocked(strNode);    // 20261015 ZJH 合并（会话又换了的话下一轮再应用一次）
        }
        QString strErr;   // 20261015 ZJH 应用失败原因
        if (!FlowEngine::applyParams(*m_pFlow, strNode, params, &strErr))   // 20261015 ZJH 设的时候核过：失败只可能是算子自己的问题，记错误
            QZ_LOGE("StationRunner", QStringLiteral("%1 节点 %2 会话覆盖应用失败：%3").arg(m_def.strName, strNode, strErr));   // 20261015 ZJH 记错误日志（工位、节点、原因）
        m_nSessionApplies.fetch_add(1);   // 20261015 ZJH 计一次（用例看）
    }
    m_calibs.refreshOrigins(m_pFlow->flow);   // 20261111 ZJH P4 评审 S2：会话覆盖可能改到 imageFrom / nodeA 等引用，绑定同步重算
    m_lstSessionApplied = lstNew;   // 20261015 ZJH 此刻带着覆盖的节点
}

// 20261031 ZJH 工作线程：请求跑完后把临时改过的节点恢复成镜像值
void StationRunner::restoreOverrides(const QStringList& lstNodes) {
    // 20261005 ZJH 逐个节点按镜像恢复
    for (const QString& strNode : lstNodes) {
        abi::ParamSet params;   // 20261005 ZJH 这个节点的镜像值（= setParam 之后最新的生效值）
        {
            QMutexLocker locker(&m_mutex);   // 20261005 ZJH 镜像归 m_mutex
            params = effectiveParamsLocked(strNode);   // 20261005 ZJH 取镜像（20261015 ZJH Q13d-T1：⊕ 会话覆盖——请求跑完回到 PLC 给的临时值，不回配方值）
        }
        QString strErr;   // 20261005 ZJH 恢复失败原因
        // 20261005 ZJH 恢复失败只记错误：镜像值是上一轮还用得好好的值，这里失败几乎只可能是算子自己出了问题
        if (!FlowEngine::applyParams(*m_pFlow, strNode, params, &strErr))
            QZ_LOGE("StationRunner", QStringLiteral("%1 节点 %2 临时参数恢复失败：%3").arg(m_def.strName, strNode, strErr));
    }
    m_calibs.refreshOrigins(m_pFlow->flow);   // 20261111 ZJH P4 评审 S2：恢复回镜像值之后引用也回去了，绑定同步重算
}

// 20261031 ZJH 回复一个请求（只回一次）：带结局、原因、记录，按需回传节点的标量与基准
void StationRunner::deliverReply(PendingRun& run, RunOutcome outcome, const QString& strErr, const RunRecord& rec, const abi::ResultTable* pTable) {
    RunReplyFn fn = std::move(run.fnReply);   // 20261005 ZJH 一次性：回调取走后清空，同一个请求不可能回两次
    run.fnReply = nullptr;                    // 20261005 ZJH 移走后显式置空（moved-from 状态不作数）
    if (!fn) return;                          // 20261005 ZJH 已经回过：什么都不做
    RunReply reply;                           // 20261005 ZJH 这一次的回复
    reply.nReqId = run.req.nReqId;            // 20261005 ZJH 原样带回
    reply.outcome = outcome;                  // 20261005 ZJH 结局
    reply.strErr = strErr;                    // 20261005 ZJH 原因（Done 时为空）
    reply.rec = rec;                          // 20261005 ZJH 与 publish 的是同一条
    if (!run.req.bKeepFrame && !run.req.bGrabOnly) reply.rec.pFrame.reset();   // 20261005 ZJH 缺省不持帧：引擎囤着回复也不会吃相机池；20261012 ZJH Q6：只取帧一律带帧
    reply.nArmTsUs = run.nArmTsUs;            // 20261005 ZJH 上膛时刻
    // 20261005 ZJH 跑完了且要回传节点：按节点拷标量与基准
    if (pTable && !run.req.lstCaptureNodes.isEmpty()) {
        // 20261005 ZJH 结果表的键是「节点.字段」，按**最后一个点**切出节点名再整段比（与 ResultTable::removeNode 同口径：
        // 节点名可以带点，「卡尺」与「卡尺.左」并存时取「卡尺」不会把「卡尺.左」的键也拷进来）
        const QSet<QString> setNodes(run.req.lstCaptureNodes.cbegin(), run.req.lstCaptureNodes.cend());   // 20261005 ZJH 要回传的节点
        // 20261005 ZJH 逐个标量键筛
        for (const QString& strKey : pTable->scalarKeys()) {
            const qsizetype nDot = strKey.lastIndexOf(QLatin1Char('.'));   // 20261005 ZJH 最后一个点
            if (nDot <= 0) continue;                                   // 20261005 ZJH 没有点的键不属于任何节点
            if (!setNodes.contains(strKey.left(nDot))) continue;      // 20261005 ZJH 不是要回传的节点
            reply.scalars.insert(strKey, pTable->scalar(strKey));     // 20261005 ZJH 拷这一项
        }
        // 20261005 ZJH 逐个节点拷基准坐标系
        for (const QString& strNode : run.req.lstCaptureNodes) {
            const QString strBaseKey = abi::ResultTable::keyOf(strNode, QLatin1String(abi::kFieldBase));   // 20261005 ZJH 「节点.base」
            if (pTable->hasFrameMat(strBaseKey)) reply.bases.insert(strBaseKey, pTable->frameMat(strBaseKey));   // 20261005 ZJH 节点没发基准就不放（不拿单位阵冒充）
        }
    }
    // 20261005 ZJH 回调是不可控代码：兜住异常（HException 不是 std::exception，catch(...) 一起兜），别让它穿出工位线程
    try { fn(reply); }
    // 20261031 ZJH 回调抛标准异常：记错误日志，不让异常穿出工位线程
    catch (const std::exception& e) { QZ_LOGE("StationRunner", QStringLiteral("%1 回复回调抛异常：%2").arg(rec.strStation, QString::fromUtf8(e.what()))); }
    catch (...) { QZ_LOGE("StationRunner", QStringLiteral("%1 回复回调抛异常").arg(rec.strStation)); }  // 20261031 ZJH 其他异常同样只记日志
}

}
