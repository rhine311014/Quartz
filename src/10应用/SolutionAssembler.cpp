#include "SolutionAssembler.h"
#include "CommConfig.h"   // 20260913 ZJH M4-P4：解析 Solution::comm 段
#include "CameraSpec.h"     // 20260904 ZJH Task 6：build() 用它把相机段解析成强类型规格再按品牌分发
#include "Clock.h"          // 20260905 ZJH S2-b：collectStats() 的 nCollectedUs/fps 滑窗都用 foundation::nowUs()
#include "FrameBuilder.h"
#include "FramePoolPlan.h"   // 20260913 ZJH HC4-T1：帧持有者账
#include "Logger.h"
#include "CrashGuard.h"     // 20261014 ZJH Q10a 评审 A-I1：并行触发线程池的线程装崩溃守卫
#include "LatencyProbe.h"   // 20261014 ZJH Q12a-T1：取帧回调里打「采集线程取出」「建帧之后」两个点
#include "PathExpand.h"
#include "PluginCamera.h"   // 20260904 ZJH Task 6：非 Sim 相机走这个类
#include "HalconAcqCamera.h"   // 20260929 ZJH M9 C5：品牌 GenICam 走内置通用 GenICam 相机（HALCON 采集接口），不找插件
#include "ProcMemory.h"     // 20260913 ZJH HC1-T3/T4：collectStats 采进程内存；defaultMemoryBudgetBytes 问物理内存
#include "ResponsiveWait.h"  // 20261021 ZJH HC13-P2：停线、开相机的慢等待离开界面线程
#include <thread>           // 20261021 ZJH HC13-P2：各台相机并行 stopGrab
#include "StationFrameSource.h"   // 20260909 ZJH U1-e A：build() 按"流程里的图像源节点"决定这一站开不开相机
#include <QByteArray>   // 20260913 ZJH HC1-T4：qgetenv 读 QUARTZ_MEM_BUDGET_MB
#include <QDir>
#include <QJsonObject>
#include <QMutexLocker>     // 20261013 ZJH Q10a-T2：并行软触发的就位 / 放行 / 戳完
#include <QThread>
#include <QWaitCondition>   // 20261013 ZJH Q10a-T2：同上
#include <limits>       // 20260913 ZJH HC1-T4：问不出物理内存时用 numeric_limits::max() 表示「不设闸门」
#include <algorithm>        // 20260905 ZJH 终审修复波（I4）：原来的 std::max（插件路径池块数取较大者）已删，
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
                            // 现存唯一用途是 startAll() 里 std::min<qsizetype>（Sim 相机只发触发序列第一条）

namespace quartz::app {

using namespace quartz::vision;  // 20261031 ZJH 本文件大量用视觉内核的类型，省掉前缀

namespace {

// 20261011 ZJH Q2d：注入工位的通信访问。读写发照转通道池（与改动前逐字相同的行为）；「触发工位」交给装配器按名字现查本机工位——
// 重装配会整批换工位对象，这里不缓存任何工位指针
class StationCommAccess final : public abi::ICommAccess {
public:
    using TriggerFn = std::function<bool(const QString& strStation, quint64 nPartNo, QString* pErr)>;  // 20261031 ZJH 触发本机工位的函数形状（工位名、件号、原因）
    // 20261031 ZJH 构造：记下通道池、触发函数与调用方工位
    StationCommAccess(abi::ICommAccess& pool, TriggerFn fnTrigger, const StationRunner* pCaller)
        : m_pool(pool), m_fnTrigger(std::move(fnTrigger)), m_pCaller(pCaller) {}
    // 20261031 ZJH 读字：照转通道池
    bool readWords(const QString& strChannel, int nAddress, int nCount, QVector<quint16>* pOut, QString* pErr) override {
        return m_pool.readWords(strChannel, nAddress, nCount, pOut, pErr);  // 20261031 ZJH 交回通道池的结论
    }
    // 20261031 ZJH 写字：照转通道池
    bool writeWords(const QString& strChannel, int nAddress, const QVector<quint16>& words, QString* pErr) override {
        return m_pool.writeWords(strChannel, nAddress, words, pErr);        // 20261031 ZJH 交回通道池的结论
    }
    bool sendBytes(const QString& strChannel, const QByteArray& data, QString* pErr) override { return m_pool.sendBytes(strChannel, data, pErr); }  // 20261031 ZJH 发字节：照转通道池
    // 20261031 ZJH 触发本机另一个工位，件号优先取调用方这一轮的
    bool triggerStation(const QString& strStation, quint64 nPartNo, QString* pErr) override {
        // 20261011 ZJH 件号以调用方这一轮为准（帧上没号时是软触发挂的号，算子从帧上拿不到）；调用方说不出来才用算子给的
        const quint64 nCallerPartNo = m_pCaller ? m_pCaller->currentPartNo() : 0;
        return m_fnTrigger(strStation, nCallerPartNo != 0 ? nCallerPartNo : nPartNo, pErr);  // 20261031 ZJH 调用方有号用调用方的，否则用算子给的
    }

private:
    abi::ICommAccess& m_pool;            // 通道池（装配器按值持有，寿命比本对象长）
    TriggerFn m_fnTrigger;               // 触发本机工位
    const StationRunner* m_pCaller;      // 调用方工位（运行器先于本对象析构，但它析构后不会再调本对象）
};
// 20260903 ZJH Ruling 13：build() 里除了「已在跑」那条早退，往下任何一条 return false 都必须让三个容器回到清空
// 状态再走——某工位有多台相机、前面几台 open() 成功、后面一台失败时，这一站的局部 pRunner（还没 push 进
// m_vecRunners）在失败分支返回时被析构，但它的裸指针可能已经塞进了前面成功那台相机的 m_mapFanout 条目，
// 不清空就是悬空指针。用一个通用的作用域退出守卫代替在每条 return false 前手写三行 clear()：构造时记下要做的
// 收尾动作，析构时如果没被 dismiss() 就执行；唯一的成功路径（return true 之前）显式 dismiss()，其余分支
// （含以后新增的失败分支）离开作用域时自动收尾，不用每处都记得改。模板而非 std::function：闭包类型在编译期
// 确定，没有类型擦除开销，也不需要额外 #include <functional>
template <typename Fn>
class ScopeGuard {
public:
    explicit ScopeGuard(Fn fn) : m_fn(std::move(fn)) {}  // 20261031 ZJH 构造：记下收尾动作，缺省要执行
    ~ScopeGuard() { if (m_bArmed) m_fn(); }              // 20261031 ZJH 析构：没被解除就执行收尾
    ScopeGuard(const ScopeGuard&) = delete;              // 20261031 ZJH 不可拷贝：收尾只能执行一次
    ScopeGuard& operator=(const ScopeGuard&) = delete;   // 20261031 ZJH 不可赋值
    void dismiss() { m_bArmed = false; }                 // 20261031 ZJH 解除：成功路径调，离开时不再收尾
private:
    Fn   m_fn;  // 20261031 ZJH 收尾动作
    bool m_bArmed = true;  // 20261031 ZJH 还要不要收尾
};
template <typename Fn> ScopeGuard<Fn> makeScopeGuard(Fn fn) { return ScopeGuard<Fn>(std::move(fn)); }  // 20261031 ZJH 造一个守卫（推导闭包类型）

// 20260905 ZJH S2-b：fps 滑窗只保留最近 10 秒的采样点（brief §RuntimeStats 设计），collectStats() 用
constexpr qint64 kFpsWindowUs = 10'000'000;
}
// 20260903 ZJH Ruling 15 的触发模式 → 帧触发来源映射原来在这里本地一份；终审 M1 之后 StationRunner 的超时记录
// 也要同一份映射，两处各写一个 switch 迟早改歪一边，故上移到 Station.h/.cpp 的 triggerSourceOf()，理由写在那边

SolutionAssembler::SolutionAssembler(ToolRegistry& registry, const CameraPluginHost* pCamHost)
    : m_registry(registry), m_pCamHost(pCamHost) {
    // 20261013 ZJH Q10a-T2：触发线程常驻（第一拍建起来之后不再按 30 s 过期回收，免得隔一阵再拍又多一次建线程的延迟）；16 台相机留一倍余量
    m_triggerPool.setExpiryTimeout(-1);
    m_triggerPool.setMaxThreadCount(32);  // 20261031 ZJH 最多 32 条触发线程
}

// 20261031 ZJH 给一个工位造通信访问：读写发照转通道池，另加触发本机工位
abi::ICommAccess* SolutionAssembler::makeStationComm(const StationRunner* pCaller) {
    // 20261011 ZJH Q2d：触发工位——在调用方工位的线程上调（软触发是跨线程安全的原子抢位，不排队）。按名字现查：重装配换了工位对象也查得到新的
    auto fnTrigger = [this](const QString& strStation, quint64 nPartNo, QString* pErr) {
        StationRunner* pTarget = runner(strStation);  // 20261031 ZJH 按名现查本机工位
        if (!pTarget) {  // 20261031 ZJH 不在本机
            // 20261031 ZJH 点名目标工位
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "目标工位「%1」不在本机").arg(strStation);
            return false;  // 20261031 ZJH 交回失败
        }
        if (!pTarget->softTrigger(nPartNo)) {  // 20261031 ZJH 目标工位没收下这次触发
            // 20261031 ZJH 点名目标工位并说明可能的原因
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "目标工位「%1」没有收下这次触发（它没在跑、上一件还没跑完，或不是软触发）").arg(strStation);
            return false;                      // 20261031 ZJH 交回失败
        }
        return true;                        // 20261031 ZJH 触发成功
    };
    // 20261031 ZJH 本装配器持有这个访问对象
    m_vecStationComm.push_back(std::make_unique<StationCommAccess>(m_commPool, std::move(fnTrigger), pCaller));
    return m_vecStationComm.back().get();   // 20261011 ZJH 交回裸指针（本装配器持有）
}
// 20260929 ZJH M9 C6b：停机之后先关 IO 设备——关会等插件回调线程退出，之后成员析构（工位先死）时不会再有输入沿去摸工位
SolutionAssembler::~SolutionAssembler() { stopAll(); closeIoDevices(); closeMotionDevices(); }   // 20261014 ZJH Q11b-T2：运动设备也关（插件先中止全部轴）

// 20261031 ZJH 一台相机的池块数：基数加上第二个起每个消费工位的份额，再加常数与落盘在途
int SolutionAssembler::poolBlocksFor(int nBase, int nQueueCap, int nConsumers, int nPersistInFlight) {
    // 20260913 ZJH HC1-T4：第一个消费工位的那一份已经含在 nBase 里（派生值 nQueueCap×2+4 就是按一条
    // 队列加余量算的），所以只为**第二个起**的每个消费工位各补一份「自己那条满队列 + 正在跑 1 +
    // 节流器 1 + 运行画面 1 + 网格一格 1」。常数 +4 与旧式的 2×1+2 逐字相等，保住 N=1 的既有取值。
    // 详细推导与三档对照见头文件里本函数的声明处
    const int nExtraStations = nConsumers > 1 ? nConsumers - 1 : 0;
    // 20260927 ZJH ① 结果落库：落盘出口按相机限在途 K，这 K 块是硬需求，原样加上（K=0 时逐字是旧值）
    return nBase + nExtraStations * (nQueueCap + 4) + 4 + (nPersistInFlight > 0 ? nPersistInFlight : 0);
}

// 20261031 ZJH 内存闸门的缺省上限：环境变量优先，否则物理内存的 60%
quint64 SolutionAssembler::defaultMemoryBudgetBytes() {
    // 20260913 ZJH 环境变量优先：压测与 CI 要能把闸门压到很小（验证闸门本身）或放得很大。
    // 解析失败或非正数一律当没写，不去猜用户的意思
    const QByteArray baEnv = qgetenv("QUARTZ_MEM_BUDGET_MB");
    if (!baEnv.isEmpty()) {  // 20261031 ZJH 写了环境变量
        bool bOk = false;    // 20261031 ZJH 解析成没成
        const qulonglong nMb = baEnv.toULongLong(&bOk);  // 20261031 ZJH 按无符号整数解析（单位 MB）
        if (bOk && nMb > 0) return static_cast<quint64>(nMb) * 1024ull * 1024ull;  // 20261031 ZJH 解析成且为正：换成字节交回
    }
    const quint64 nPhys = foundation::systemPhysicalBytes();                       // 20261031 ZJH 物理内存字节数（问不出为 0）
    // 20260913 ZJH 问不出物理内存时返回一个很大的数 = 实际上不设闸门。拿 0 当上限会把所有方案都拒掉，
    // 那是把「探测失败」升级成「全线停产」，比不设闸门糟得多
    if (nPhys == 0) return std::numeric_limits<quint64>::max();
    return nPhys / 10 * 6;   // 60%；先除后乘，避免 nPhys×6 溢出
}

// 20261031 ZJH 每个工位线程的 HALCON 线程预算：扣掉非工位预留后平分，至少 1
int SolutionAssembler::halconThreadsPerStation(int nStations, int nReserved) {
    const int nCores = QThread::idealThreadCount() > 0 ? QThread::idealThreadCount() : 1;  // 20261031 ZJH 逻辑处理器数，问不出按 1
    // 20261029 ZJH 审核 A6-3 / A2-18：先扣非工位线程的预留（常驻试跑线程各自设的预算之和），剩下的才给工位分——原来分满全部逻辑处理器，
    // 20261029 ZJH 试跑线程再设的一加就超核数，后设的线程 tsp_thread_num 静默落空
    const int nAvail = nCores - (nReserved > 0 ? nReserved : 0);   // 20261029 ZJH 留给工位的（可能 ≤ 0：核太少，下面兜底 1）
    const int nPer = nStations > 0 ? nAvail / nStations : nAvail;   // 20261029 ZJH 每个工位平分
    return nPer < 1 ? 1 : nPer;   // 20261029 ZJH 至少 1（HALCON 只收 1…processor_num）
}

// 20261031 ZJH 按触发模式排出下发给相机的触发特征序列
QVector<QPair<QString, QString>> SolutionAssembler::triggerFeatureSequence(vision::TriggerMode mode, const QString& strTriggerLine,
                                                                          const QString& strActivation, int nDelayUs) {
    using P = QPair<QString, QString>;  // 20261031 ZJH （特征名, 值）对的简写
    QVector<P> vec;   // 下发序列
    // 20261031 ZJH 按触发模式分支
    switch (mode) {
    case vision::TriggerMode::Continuous:  // 20261031 ZJH 连续采集
        return {P{QStringLiteral("TriggerMode"), QStringLiteral("Off")}};   // 连续模式只关触发：边沿、延时都无意义
    case vision::TriggerMode::Hardware:    // 20261031 ZJH 硬触发
    case vision::TriggerMode::HwSync:   // 20261013 ZJH Q10a-T4 硬触发同步：相机侧同硬触发（触发源 = 相机的触发线）
        // 20260904 ZJH 顺序有意义，别调换：TriggerActivation 在 TriggerMode=Off 时不可访问（真机实测 0x80000106）
        // 20260929 ZJH M9 C4：边沿取工位配置（原来写死上升沿）
        vec = {P{QStringLiteral("TriggerMode"), QStringLiteral("On")},
               P{QStringLiteral("TriggerSource"), strTriggerLine},
               P{QStringLiteral("TriggerActivation"), strActivation.isEmpty() ? QStringLiteral("RisingEdge") : strActivation}};
        break;
    case vision::TriggerMode::Software:  // 20261031 ZJH 软触发
    case vision::TriggerMode::Comm:      // 20261031 ZJH 通信触发
    case vision::TriggerMode::Io:   // 20260929 ZJH M9 C6b：IO 沿换了个人按，相机侧一样
        // 20260904 ZJH 通信触发在相机侧与软触发完全一样，差别只在谁来按那一下（S3 的通信层）
        vec = {P{QStringLiteral("TriggerMode"), QStringLiteral("On")},
               P{QStringLiteral("TriggerSource"), QStringLiteral("Software")}};
        break;
    }
    // 20260929 ZJH M9 C4：触发延时排在触发源之后（触发打开之后才写得进）；0 = 不下发
    if (nDelayUs > 0) vec << P{QStringLiteral("TriggerDelay"), QString::number(nDelayUs)};
    return vec;  // 20261031 ZJH 交回序列
}

// 20261031 ZJH 「相机不存在」的统一文案
QString SolutionAssembler::cameraNotFound(const QString& strCamera) {
    // 20260905 ZJH 折叠 S2-b Task 1 评审 minor ③：startCameraLocked()/restartCamera() 共用同一份文案
    return QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 不存在").arg(strCamera);
}

// 20261031 ZJH 把全部装配容器清空，回到从未装配过
void SolutionAssembler::resetContainers() {
    // 20260903 ZJH build() 开局清空与失败回滚共用这一份：三个容器永远同生共死，不能只清一部分
    // 20260909 ZJH U1-e A：第四个容器 m_mapClocks 一起清，但必须**先把节拍器停掉**再清工位——节拍器的推帧
    // 函数裸捕获了工位队列的引用（见 startAll()），工位随 m_vecRunners.clear() 一起析构之后，一条还在跑的
    // 节拍线程下一次推帧就是往已析构的队列里写。正常路径上 stopAll() 早已停过它们（stop() 幂等，这里再停一次
    // 只是几次原子读），这一句是给"build() 失败回滚"这类没走 stopAll 的路径兜底的
    for (auto& kv : m_mapClocks) kv.second->stop();
    // 20260929 ZJH M9 C6b：塔灯先放、IO 设备先关——关会等插件回调线程退出，之后不会再有输入沿去摸下面要清的工位
    m_pTower.reset();
    closeIoDevices();       // 20261031 ZJH 关全部 IO 设备
    closeMotionDevices();   // 20261014 ZJH Q11b-T2：运动设备关掉（插件先中止全部轴）；借用它的装配工位此刻已被组合根拆掉
    // 20260913 ZJH M4-P4：通道停掉**并清空**。与节拍器同一个理由——build() 失败回滚这类没走 stopAll
    // 的路径，不停的话会留下一条监听着端口、连着 PLC 的通道，下一次 build 重建同名从站时撞端口占用。
    // 用 clear() 不是 stopAll()：本函数的语义是「回到从未 build 过」，只停不清会让 channelNames()
    // 仍报出几条无人管理的通道
    m_commPool.clear();
    m_mapPreview.clear();   // 20260929 ZJH M9 C4：相机对象要重建了，预览随之结束
    m_mapCameras.clear();   // 20261031 ZJH 清相机
    m_vecRunners.clear();       // 20261031 ZJH 清工位
    m_vecStationComm.clear();   // 20261011 ZJH Q2d：排在工位之后——工位持着它们的裸指针
    m_mapFanout.clear();   // 20261031 ZJH 清扇出表
    m_mapClocks.clear();   // 20260909 ZJH 排在 m_vecRunners.clear() 之后：上一句已经把它们停干净，此刻谁先析构都安全
    m_mapIoTriggers.clear();   // 20260929 ZJH M9 C6b
    m_mapIo.clear();           // 20260929 ZJH M9 C6b：排在工位之后——工位的发布包装裸捕获了设备指针
    m_mapMotion.clear();       // 20261014 ZJH Q11b-T2
}

// 20261031 ZJH 是不是从本装配器正在等的局部循环里重入进来的
bool SolutionAssembler::reenteredDuringWait() const {
    // 20261021 ZJH 界面线程正在局部循环里等（ResponsiveWait），而且等的正是本装配器的生命周期动作
    return foundation::ResponsiveWait::active() && m_nLifecycleDepth.load() > 0;
}

// 20261031 ZJH 按方案装配：建通道池、IO、运动设备、工位与相机，失败由守卫整体回滚
bool SolutionAssembler::build(const Solution& solution, const SimCameraConfig& camTemplate, QString* pErr) {
    if (m_bStarted) { if (pErr) *pErr = QStringLiteral("already started"); return false; }  // 20261031 ZJH 已在运行：拒
    // 20261021 ZJH HC13-P2（设计 R2-5）：从「本装配器正在等」的局部循环里重入（排队进来的重装）：拒——外层那一次的容器正被临时线程遍历
    if (reenteredDuringWait()) {
        QZ_LOGE("Assembler", QStringLiteral("装配器正在停 / 装，重入的装配被拒"));   // 20261021 ZJH 不该发生（产线运行时此刻报忙）：留痕
        // 20261031 ZJH 告诉调用方稍后再试
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "装配器正在停线或装配，稍后再试");
        return false;                 // 20261031 ZJH 交回失败
    }
    LifecycleScope lifecycle(this);   // 20261021 ZJH HC13-P2：生命周期动作中（开相机的局部循环里来要统计的回上一份快照）
    // 20261011 ZJH Q2d：触发工位不合法（成环、目标不对）装配时就拒——成环的工位会互相触发、一直跑下去。拆旧的之前判：拒了什么都不动
    if (const QString strTrig = solution.stationTriggerProblem(); !strTrig.isEmpty()) {
        if (pErr) *pErr = strTrig;    // 20261031 ZJH 交回触发工位的问题
        return false;                 // 20261031 ZJH 交回失败，什么都没动
    }
    // 20261005 ZJH BV 对位 P1-4A：下面 resetContainers 会整批析构工位对象——先让对位引擎中止挂起的请求、放掉 StationRunner*
    runBeforeTeardownHook();
    // 20261006 ZJH BV 对位评审 F2：装配代次加一——不论这次成败，上一代的工位、相机、通道对象下面都会被整批析构；
    // 借用它们的组合根部件（AlignAssembler）据此判断自己是不是按当前这一代装配的，不是就拒绝启动（不碰悬空指针）
    ++m_nBuildGeneration;
    // 20260927 ZJH ① 结果落库（修订 v2 R9）：先等落盘出口把写图队列清空——工位此时都停着（上面那行保证），不会再来新图；
    // 队列里一帧就钉住旧相机整块池 arena，不等的话下面新池已经分配、旧池还没放，峰值内存谁也没算过
    if (m_pPersist) m_pPersist->beginAssembly(solution.strName);
    resetContainers();  // 20261031 ZJH 清掉上一代全部容器
    // 20260903 ZJH Ruling 13：从这里开始任何一条失败 return 都要让三个容器回到空状态，见上面 ScopeGuard 的注释；
    // 只有函数末尾成功路径会 dismiss()
    auto guard = makeScopeGuard([this] { resetContainers(); });
    // 20260913 ZJH M4-P4：通道池要在建工位**之前**建好——下面每建一个本地工位就把池指针注入进去。
    // 坏配置在这里就失败并给出具体原因（通道名 + 出错的键），不留到运行时：一条配错的通道
    // 会让「结果发不出去」这件事拖到产线跑起来才暴露。
    // 空 comm 段是合法的，CommConfig::fromJson 会给出零通道——default.json 与 grid_demo.json
    // 都属这类，它们的行为一个字节都不受影响
    {
        comm::CommConfig commCfg;  // 20261031 ZJH 通道配置
        QString strCommErr;        // 20261031 ZJH 解析或建通道失败的原因
        if (!comm::CommConfig::fromJson(solution.comm, &commCfg, &strCommErr)) {  // 20261031 ZJH 解析 comm 段
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "方案 comm 段有误：%1").arg(strCommErr);  // 20261031 ZJH 点名 comm 段的错误
            return false;          // 20261031 ZJH 交回失败（守卫回滚）
        }
        if (!m_commPool.build(commCfg, &strCommErr)) {  // 20261031 ZJH 按配置建通道
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "通信通道建立失败：%1").arg(strCommErr);  // 20261031 ZJH 点名建通道的错误
            return false;  // 20261031 ZJH 交回失败（守卫回滚）
        }
    }
    // 20260929 ZJH M9 C6b：IO 设备先于工位建好——工位的 IO 触发与结果信号要指到它们；配错在这里就失败并点名
    if (!buildIoDevices(solution, pErr)) return false;
    // 20261014 ZJH Q11b-T2：运动设备同 IO 先于工位开好——装配工位的运动输出「运动插件」按名字借用；配错在这里就失败并点名
    if (!buildMotionDevices(solution, pErr)) return false;
    // 20260913 ZJH HC1-T4：全部相机像素池的累计字节数，每开完一台就加上去并比对闸门，见下面那段检查
    quint64 nPoolBytesTotal = 0;
    int nLocal = 0;                    // 20261031 ZJH 本地工位数（分 HALCON 线程预算用）
    for (const StationDef& def : solution.stations) if (def.strExecutor == QStringLiteral("local")) ++nLocal;  // 20261031 ZJH 数执行器是本机的工位
    const int nThreads = halconThreadsPerStation(nLocal, m_nHalconReserved);   // 20261029 ZJH 审核 A6-3：扣掉组合根告诉的非工位预留再分
    m_nLastHalconThreads = nThreads;   // 20261029 ZJH 审核 A6-3：记下这一次给每条工位线程的预算（诊断与用例用）
    // 20261031 ZJH 逐个工位装配
    for (const StationDef& def : solution.stations) {
        if (def.strExecutor != QStringLiteral("local")) {                      // 20261031 ZJH 不是本机执行的工位
            // 20261031 ZJH 记警告并跳过
            QZ_LOGW("Assembler", QStringLiteral("station %1 executor %2 not supported yet, skipped").arg(def.strName, def.strExecutor));
            continue;
        }
        if (def.trigger == TriggerMode::Comm) {  // 20261031 ZJH 通信触发：本切片还不支持
            // 20260913 ZJH M4-P4：通信层本身已经就绪（通道池就在上面几行建好了），但「报文转软触发」
            // 那一跳（CommTrigger）属于 M4-T4，尚未落地。仍然拒绝，只是把原因说准——
            // 原文案「要 S3 的通信层」现在会误导人以为通信没做
            if (pErr) {  // 20261031 ZJH 调用方要原因才写
                // 20261031 ZJH 点名工位，说明通信触发器还没做
                *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "工位 %1：Comm 触发要通信触发器（M4-T4），本切片只做到通道与读写算子")
                            .arg(def.strName);
            }
            return false;  // 20261031 ZJH 交回失败（守卫回滚）
        }
        auto pRunner = std::make_unique<StationRunner>(def, m_registry, nThreads);  // 20261031 ZJH 建这个工位的运行器
        // 20260929 ZJH M9 C6b：IO 触发与结果信号——设备要装配了、线号在路数内；IO 触发登记（设备, 输入线）→ 这个工位
        if (def.trigger == TriggerMode::Io) {
            IoDevice* pIo = ioDevice(def.strIoDevice);  // 20261031 ZJH IO 触发指的设备
            if (!pIo) {  // 20261031 ZJH 没装配
                // 20261031 ZJH 点名工位与设备
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "工位 %1：IO 触发指的 IO 设备 %2 没装配（方案 io.devices 里没有）").arg(def.strName, def.strIoDevice);
                return false;  // 20261031 ZJH 交回失败（守卫回滚）
            }
            if (def.nIoLine >= pIo->inputCount()) {  // 20261031 ZJH 输入线号超出路数
                // 20261031 ZJH 点名工位、线号与设备路数
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "工位 %1：IO 输入线 %2 超出 IO 设备 %3 的输入路数 %4").arg(def.strName).arg(def.nIoLine).arg(def.strIoDevice).arg(pIo->inputCount());
                return false;                        // 20261031 ZJH 交回失败（守卫回滚）
            }
            // 20261031 ZJH 登记：这一路输入沿触发这个工位，并记上升沿还是下降沿
            m_mapIoTriggers[qMakePair(def.strIoDevice, def.nIoLine)].push_back({pRunner.get(), def.strIoEdge == QStringLiteral("RisingEdge")});
        }
        // 20261013 ZJH Q10a-T4 硬触发同步：同步线的设备要装配了、线号在输出路数内
        if (def.trigger == TriggerMode::HwSync) {
            IoDevice* pSync = ioDevice(def.strSyncDevice);  // 20261031 ZJH 同步线的设备
            if (!pSync) {  // 20261031 ZJH 没装配
                // 20261031 ZJH 点名工位与设备
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "工位 %1：硬触发同步指的 IO 设备 %2 没装配（方案 io.devices 里没有）").arg(def.strName, def.strSyncDevice);
                return false;  // 20261031 ZJH 交回失败（守卫回滚）
            }
            if (def.nSyncLine >= pSync->outputCount()) {  // 20261031 ZJH 同步输出线号超出路数
                // 20261031 ZJH 点名工位、线号与设备路数
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "工位 %1：同步输出线 %2 超出 IO 设备 %3 的输出路数 %4").arg(def.strName).arg(def.nSyncLine).arg(def.strSyncDevice).arg(pSync->outputCount());
                return false;  // 20261031 ZJH 交回失败（守卫回滚）
            }
        }
        if (!def.strOutputDevice.isEmpty()) {  // 20261031 ZJH 配了结果信号
            IoDevice* pOut = ioDevice(def.strOutputDevice);  // 20261031 ZJH 结果信号的设备
            if (!pOut) {                       // 20261031 ZJH 没装配
                // 20261031 ZJH 点名工位与设备
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "工位 %1：结果信号指的 IO 设备 %2 没装配（方案 io.devices 里没有）").arg(def.strName, def.strOutputDevice);
                return false;                  // 20261031 ZJH 交回失败（守卫回滚）
            }
            // 20261031 ZJH OK 与 NG 两条线逐个核路数
            for (const int nLine : {def.nOkLine, def.nNgLine}) {
                if (nLine >= pOut->outputCount()) {  // 20261031 ZJH 超出路数
                    // 20261031 ZJH 点名工位、线号与设备路数
                    if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "工位 %1：结果信号输出 %2 超出 IO 设备 %3 的输出路数 %4").arg(def.strName).arg(nLine).arg(def.strOutputDevice).arg(pOut->outputCount());
                    return false;                    // 20261031 ZJH 交回失败（守卫回滚）
                }
            }
        }
        // 20260929 ZJH M9 C6c：多帧采集——只许等外部触发的相机来源工位；光源设备与通道要在；步间改参走钩子（相机控制锁里、不记副本）
        if (!def.vecCaptureSteps.isEmpty()) {
            if (!waitsForTrigger(def.trigger)) {  // 20261031 ZJH 不是等外部触发的工位
                // 20261031 ZJH 点名工位
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "工位 %1：多帧采集只能用在软触发 / IO 触发工位（一次触发拍一组）").arg(def.strName);
                return false;                     // 20261031 ZJH 交回失败（守卫回滚）
            }
            if (frameSourceOf(def).kind != FrameSourceKind::Camera || def.lstCameras.isEmpty()) {  // 20261031 ZJH 不是相机来源或没列相机
                // 20261031 ZJH 点名工位
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "工位 %1：多帧采集要相机来源（文件 / 文件夹来源没有相机可逐帧改参）").arg(def.strName);
                return false;  // 20261031 ZJH 交回失败（守卫回滚）
            }
            // 20261031 ZJH 逐步核每一步用到的光源设备与通道
            for (const CaptureStep& step : def.vecCaptureSteps) {
                // 20261031 ZJH 光源键是「设备:通道」
                for (auto it = step.mapLights.constBegin(); it != step.mapLights.constEnd(); ++it) {
                    const qsizetype nColon = it.key().lastIndexOf(QLatin1Char(':'));   // 20260930 ZJH 合 main：与 QString 下标同型
                    const QString strDev = it.key().left(nColon);                      // 20261031 ZJH 冒号前是设备名
                    const int nChannel = it.key().mid(nColon + 1).toInt();             // 20261031 ZJH 冒号后是通道号
                    IoDevice* pLight = ioDevice(strDev);  // 20261031 ZJH 这台光源设备
                    if (!pLight) {                        // 20261031 ZJH 没装配
                        // 20261031 ZJH 点名工位与设备
                        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "工位 %1：多帧采集的光源设备 %2 没装配（方案 io.devices 里没有）").arg(def.strName, strDev);
                        return false;                     // 20261031 ZJH 交回失败
                    }
                    if (nChannel >= pLight->lightCount()) {  // 20261031 ZJH 通道号超出设备的通道数
                        // 20261031 ZJH 点名工位、通道与设备通道数
                        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "工位 %1：多帧采集的光源通道 %2 超出设备 %3 的通道数 %4").arg(def.strName).arg(nChannel).arg(strDev).arg(pLight->lightCount());
                        return false;                        // 20261031 ZJH 交回失败
                    }
                }
            }
            const QString strCaptureCam = def.lstCameras.first();  // 20261031 ZJH 多帧采集用工位的第一台相机
            const QVector<CaptureStep> vecSteps = def.vecCaptureSteps;  // 20261031 ZJH 拷一份步骤表，闭包按值捕获
            // 20261031 ZJH 接上每一步的执行函数：在工位线程上改参、设光源
            pRunner->setCaptureStepFn([this, strCaptureCam, vecSteps](int nStep, QString* pErrStep) {
                return applyCaptureStep(strCaptureCam, vecSteps.value(nStep), pErrStep);  // 20261031 ZJH 越界的步号取到缺省的空步骤
            });
        }
        // 20260909 ZJH U1-e A（设计 §3.4，用户 09-09 决策 E1）：这一站的图**到底从哪来**，以流程里的图像源
        // 节点为准。U1-d 给图像源加了「来源」之后，"图从哪来"事实上有了两套说法：装配器按方案 cameras 段开
        // 相机当节拍，图像源节点又自己去读盘上的图——重叠的结果就是模拟相机白跑（开着、取着流、占着池块），
        // 而它出的像素在文件来源下一个字节都不会被用到。用户原话「模拟相机为什么会常驻？不应该按照我配置的
        // 流程走吗」问的就是这件事。判据只有 frameSourceOf 一处，装配器与运行画面都问它，谁也不自己解析键名
        const StationFrameSource frameSource = frameSourceOf(def);
        if (frameSource.kind != FrameSourceKind::Camera) {  // 20261031 ZJH 不是相机来源：文件、文件夹或装配节拍
            // 20260909 ZJH 硬触发 = "相机上那根触发线来了信号才出帧"，而这一站根本没有相机。不在装配期拒绝的话，
            // startAll() 照样返回 true、进程照样在跑，这个工位却一轮都不跑——现场只看得到"计数永远是 0"，
            // 排查方向还会被引到相机接线上去，正是 spec §2 原则 3 最忌讳的那种失效（同终审 I6 拒绝共用相机
            // 触发模式冲突的同一条道理：装配器是唯一看得见全局的地方，检测成本只是一个 if）
            // 20261010 ZJH Q1 装配工位（裁定 Q1-a）：一次触发跑一个动作，只能软触发（触发中枢 / 手动）或 IO 触发；
            // 连续触发会让它按节拍空转、硬触发没有相机可接——都在装配期点名拒绝
            if (frameSource.kind == FrameSourceKind::Tick && !waitsForTrigger(def.trigger)) {
                // 20261031 ZJH 点名装配工位
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "装配工位 %1 只能软触发或 IO 触发（动作由触发中枢下发）").arg(def.strName);
                return false;  // 20261031 ZJH 交回失败
            }
            if (def.trigger == TriggerMode::Hardware) {  // 20261031 ZJH 硬触发
                // 20261031 ZJH 点名工位，提示改连续或软触发
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "工位 %1：图像源为文件/文件夹时不支持硬触发，请改连续或软触发").arg(def.strName);
                return false;  // 20261031 ZJH 交回失败
            }
            // 20260909 ZJH 不建相机、不进 m_mapFanout、不计 nConsumers（见下方消费工位计数处的同款判据）：
            // 这一站压根不是任何相机的消费者。方案 cameras 段里那台相机若没有别的工位消费，就根本不会被建出来
            // 20261010 ZJH Q1：来源说法多一种「装配节拍」
            const QString strKind = frameSource.kind == FrameSourceKind::File   ? QStringLiteral("文件")       // i18n: skip（只进日志）
                                    : frameSource.kind == FrameSourceKind::Tick ? QStringLiteral("装配节拍")   // i18n: skip（只进日志）
                                                                                : QStringLiteral("文件夹");    // i18n: skip（只进日志）
            // 20261031 ZJH 记一条：这个工位不开相机，用内部节拍器
            QZ_LOGI("Assembler", QStringLiteral("工位 %1 图像源为%2来源，不开相机（%3，内部节拍 %4 fps）")
                                      .arg(def.strName, strKind, frameSource.strNode).arg(frameSource.dFps));
            // 20261031 ZJH 建这个工位自己的节拍器（帧率、触发源标签）
            auto pClock = std::make_unique<FrameClock>(def.strName, frameSource.dFps, triggerSourceOf(def.trigger));
            pClock->setAssemblyTick(frameSource.kind == FrameSourceKind::Tick);   // 20261010 ZJH 装配工位：帧标签「装配节拍」、不打件号
            if (waitsForTrigger(def.trigger)) {   // 20260929 ZJH M9 C6b：Io 同软触发
                // 20260909 ZJH 软触发工位：触发函数改戳节拍器（相机来源那一支戳的是相机的 softTrigger），
                // 语义完全对齐——"按一下出一帧"。裸捕获的指针指向本表拥有的对象，生命周期见 .h 里 m_mapClocks
                // 的声明顺序注释
                FrameClock* pClockRaw = pClock.get();
                pRunner->setTriggerFn([pClockRaw] { return pClockRaw->tick(); });  // 20261031 ZJH 触发函数改成推节拍器出一帧
            }
            m_mapClocks[def.strName] = std::move(pClock);                     // 20261031 ZJH 节拍器归本表持有
            // 20260927 ZJH ① 文件来源：图进 images_replay、行里 origin=file。
            // 20261109 ZJH CPK 统计 P3（设计「P3 定」origin）：装配节拍来源（对位工位）这里先按文件来源登记，AssemblyAssembler::build 再按它拍照位置用的相机补登
            //（本装配器不认识装配定义：本文件还编进 quartz_host，那里不链装配库）
            if (m_pPersist) m_pPersist->noteStation(def.strName, true, {});   // 20261109 ZJH 先登文件来源（对位工位由组合根补登，见上）
            // 20261111 ZJH 多路存图：多图像源（文件 / 文件夹）工位把各路的帧标签（流程顺序）告诉出口，文件名后缀序号按路在表里的固定位置给；单源 / 装配工位 imageSourceRoutesOf 为空，不登记
            if (m_pPersist) {
                QStringList lstRouteTags;   // 20261111 ZJH 各路帧标签
                for (const QString& strRouteNode : imageSourceRoutesOf(def)) lstRouteTags << routeFrameTag(strRouteNode);   // 20261111 ZJH 与运行时显示帧挂的标签同一个写法
                if (!lstRouteTags.isEmpty()) m_pPersist->noteStationRoutes(def.strName, lstRouteTags);   // 20261111 ZJH 有多路才登记
            }
            pRunner->setCommAccess(makeStationComm(pRunner.get()));   // 20260913 ZJH M4-P4：RunContext::pComm 的生产注入（20261011 ZJH Q2d：包了一层，加触发工位）
            m_vecRunners.push_back(std::move(pRunner));               // 20261031 ZJH 收进工位表
            continue;   // 20260909 ZJH 整段相机装配跳过；节拍器的启动在 startAll()（build() 只组装，不起任何线程）
        }
        // 20260927 ZJH ① 结果落库：相机来源的工位，连同它消费的相机告诉出口（超时记录没有帧，按这几台相机定来源）
        if (m_pPersist) m_pPersist->noteStation(def.strName, false, def.lstCameras);
        // 20261111 ZJH 混合工位（相机来源 + 启用着的读盘图像源）：把「相机表 + 读盘路帧标签」登记成这个工位的路表，同组帧文件名后缀序号按它在表里的固定位置给——
        // 读盘路的图运行时挂在相机主帧的同组帧里（标签同 displayFrameFor），出口把它们存进回放子树；纯相机 / 纯读盘 / 对位工位 diskRoutesOfCameraStation 为空，不登记
        if (m_pPersist) {
            const QStringList lstDiskNodes = diskRoutesOfCameraStation(def);   // 20261111 ZJH 读盘路节点名（流程顺序）
            if (!lstDiskNodes.isEmpty()) {   // 20261111 ZJH 有读盘路才登记
                QStringList lstSlotTags = stationTriggerCameras(def);   // 20261111 ZJH 相机表（去空去重，与出口默认的位置表、运行器凑组同一个口径）
                for (const QString& strDiskNode : lstDiskNodes) lstSlotTags << routeFrameTag(strDiskNode);   // 20261111 ZJH 后面接读盘路的帧标签
                m_pPersist->noteStationRoutes(def.strName, lstSlotTags);   // 20261111 ZJH 登记
            }
        }
        // 20261031 ZJH 逐台处理这个工位列出的相机：首次遇到的开相机建池，再登记扇出与触发
        for (const QString& strCam : def.lstCameras) {
            // 20260904 ZJH Task 6：相机段先解析成强类型 CameraSpec——不管这台相机是不是第一次被引用都重新解析
            // 一遍；fromJson 是纯函数（同一个 strCam 对应同一段 camJson，方案对象在 build() 期间不会被别的线程改），
            // 第二次起重复解析只是重复计算不是重复副作用，换来的是 strTriggerLine 在每个引用它的工位这里都能
            // 就地拿到，不用另外为「相机名 → 触发线」开一张表。解析失败（如 poolBlocks 越界）直接让 build() 失败，
            // 原样带出 CameraSpec::fromJson 给的原因，只加一层「哪台相机」的前缀（与本函数其余错误文案的风格一致）
            const QJsonObject camJson = solution.cameras.value(strCam).toObject();
            CameraSpec spec;  // 20261031 ZJH 解析出的相机配置
            QString strSpecErr;  // 20261031 ZJH 解析失败的原因
            if (!CameraSpec::fromJson(strCam, camJson, &spec, &strSpecErr)) {  // 20261031 ZJH 解析失败
                // 20261031 ZJH 点名相机与原因
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 解析失败：%2").arg(strCam, strSpecErr);
                return false;    // 20261031 ZJH 交回失败
            }
            if (!m_mapCameras.count(strCam)) {  // 20261031 ZJH 第一次遇到这台相机：开相机、建池
                // 20260904 ZJH 终审 I4：池块数回到 spec §5.1 的形状「队列容量 × 2 + 4 + 消费该相机的工位数」。
                // 原实现是「模板给的块数 + 2 × 方案里**全部**工位数」，两处都不对：
                // ① 基数不该是模板的固定值，队列容量才是决定在途帧数的那个量（队列满 + 正在跑 + 采集侧刚借出）；
                // ② 加数按方案总工位数是白给——不把这台相机写进 cameras 的工位一块也不会持。改成数「真的消费这台相机」的工位，
                //    每个这样的工位在最坏路径上多持 1 帧（节流器留的那条最新记录；桥的在途事件已被 SignalBridge 的
                //    在途上限兜住，不再是无界持帧方，所以这里 ×1 就够，见 SignalBridge::kMaxInFlight）。
                // 队列容量取所有消费工位里最大的那个——同一台相机喂多个工位时，最深的那条队列决定在途上限。
                // 20260904 ZJH Task 6：两条分支（Sim/插件）共用这一段计数，各自怎么用这两个数见下方两个分支
                // 20260907 ZJH U1-c Task 4：网格视图上线后，上面「×1 就够」的结论过期——每个消费工位现在同时
                // 常驻两份在途帧：①节流器留的那条最新记录（原有的那 1 份）②网格里对应格子自己持的最新一帧
                // （StationTile 隐藏/放大时也不释放，不算在节流器那份里）。两者叠加是每工位 ×2；另外编辑器预览
                // 条固定占 1 帧、与工位数无关，只需一次性 +1。加数因此从 nConsumers 改成 2×nConsumers+1
                // （设计 §2.3），下方两个分支各改各的公式，日志文案同步
                // 20260909 ZJH U1-d Task 6：常数项由 +1 改成 +2（设计 §5.3）——多出来的这一块当时是**节点设置窗口**：
                // 它可见时把同工位的最近一帧记在 m_pLastLive 里（供「抓当前帧」用），那是一块实打实钉住的池块。
                // 20261111 ZJH S5：节点设置窗口整窗退役，但这一块没有空出来——判定步骤页（JudgeStepPage::showRecord）攥着一帧，同样与工位数无关，
                // FramePoolPlan 里那一项改名「判定页的图」；常数仍是 +2（公式不变，出货池块数不变）。下面各处的「窗口」推导按这条读
                // 与编辑器预览那一块同款，与工位数无关（一次只可能开着一个设置窗口、盯着一个工位），所以是
                // 常数项 +1 而不是 nConsumers 再乘一遍。窗口关掉时它自己 reset() 把块还回去（NodeSetupWindow::
                // closeEvent），但池块预算要按"三方都开着"的最坏情形算——不然一开设置窗口就可能开始丢帧
                int nConsumers = 0, nQueueCap = 0;
                int nCaptureHold = 0;   // 20260929 ZJH M9 C6c：各多帧采集工位收齐前在手的 N−1 帧之和（池块与帧账都要加）
                // 20261031 ZJH 数真正消费这台相机的工位与最深的队列容量
                for (const StationDef& consumer : solution.stations) {
                    if (!consumer.lstCameras.contains(strCam)) continue;  // 20261031 ZJH 没列这台相机：跳过
                    // 20260909 ZJH U1-e A：列了这台相机、但自己是文件/文件夹来源的工位**不是消费者**——它不进
                    // 扇出表、一帧也收不到，自然一块池块都不会持。不排掉的话池块数会按一个永远不来取图的工位
                    // 多算 2 块（公式里的 2×nConsumers），白占内存，且与 cameraStations（界面标红用）算出来的
                    // 消费工位表对不上账
                    if (frameSourceOf(consumer).kind != FrameSourceKind::Camera) continue;
                    ++nConsumers;  // 20261031 ZJH 消费工位数加一
                    if (!consumer.vecCaptureSteps.isEmpty()) nCaptureHold += static_cast<int>(consumer.vecCaptureSteps.size()) - 1;   // 20260929 ZJH M9 C6c
                    if (consumer.nQueueCapacity > nQueueCap) nQueueCap = consumer.nQueueCapacity;  // 20261031 ZJH 取最深的队列容量
                }
                if (spec.isSim()) {  // 20261031 ZJH 模拟相机
                    // 20260903 ZJH S1：方案 cameras 段覆盖模板；回放目录不存在就退回合成图并记警告，程序照常起（设计 §7.1）
                    // 20260904 ZJH Task 6：S1 行为一字不改——这里刻意不用上面刚解析出来的 spec 同名字段（folder/loop/
                    // fps/width/height/startIndex）：CameraSpec::fromJson 对这几个键的缺省值来自结构体自身的硬编码
                    // 默认值，不认识 camTemplate；方案没写某键时，本分支要保留的是「用 camTemplate 的值」而不是
                    // 「换成 CameraSpec 的默认值」——两者眼下可能凑巧相等，但那是巧合不是约定，不能依赖
                    SimCameraConfig cfg = camTemplate;
                    cfg.strName = strCam;  // 20261031 ZJH 相机名
                    // 20261010 ZJH Q1：回放目录可以写相对配方根的路径（演示方案的虚拟场景就这么写，换机器不用改）；绝对路径原样
                    if (camJson.contains(QStringLiteral("folder"))) cfg.strFolder = abi::resolveRecipePath(camJson.value(QStringLiteral("folder")).toString());
                    if (camJson.contains(QStringLiteral("loop"))) cfg.bLoop = camJson.value(QStringLiteral("loop")).toBool(true);  // 20261031 ZJH 方案给了就覆盖是否循环
                    if (camJson.contains(QStringLiteral("fps"))) cfg.dFps = camJson.value(QStringLiteral("fps")).toDouble(cfg.dFps);  // 20261031 ZJH 方案给了就覆盖帧率
                    if (camJson.contains(QStringLiteral("width"))) cfg.nWidth = camJson.value(QStringLiteral("width")).toInt(cfg.nWidth);  // 20261031 ZJH 方案给了就覆盖图宽
                    if (camJson.contains(QStringLiteral("height"))) cfg.nHeight = camJson.value(QStringLiteral("height")).toInt(cfg.nHeight);  // 20261031 ZJH 方案给了就覆盖图高
                    if (camJson.contains(QStringLiteral("startIndex"))) cfg.nStartIndex = camJson.value(QStringLiteral("startIndex")).toInt(0);  // 20261031 ZJH 方案给了就覆盖起始序号
                    const bool bExplicitPoolBlocks = camJson.contains(QStringLiteral("poolBlocks"));   // 20260904 ZJH 方案显式给了就以它为基数，见下
                    if (bExplicitPoolBlocks) cfg.nPoolBlocks = camJson.value(QStringLiteral("poolBlocks")).toInt(cfg.nPoolBlocks);               // 20261031 ZJH 方案显式给了就以它为基数
                    // 20261031 ZJH 回放目录给了但不存在
                    if (!cfg.strFolder.isEmpty() && !QDir(abi::expandEnv(cfg.strFolder)).exists()) {
                        // 20261031 ZJH 记警告，退回合成图
                        QZ_LOGW("Assembler", QStringLiteral("相机 %1 的回放目录不存在（%2），退回合成图").arg(strCam, cfg.strFolder));
                        cfg.strFolder.clear();  // 20261031 ZJH 清掉目录：用合成图
                    }
                    // 20260904 ZJH 方案里显式写了 poolBlocks 就以它为基数：现场按实机调大过的值不该被公式悄悄覆盖掉
                    // 20260907 ZJH U1-c Task 4：加数由 +nConsumers 改为 +2×nConsumers+1——网格视图上线后一台
                    // 相机喂 N 个工位时，在途持帧不再只是「节流器每工位留最新一条」这一份，还多了「网格每工位
                    // 一格常驻持 1 帧」这一份（StationTile 隐藏/放大时也不释放，见设计 §2.3），加上编辑器预览
                    // 条固定占 1 帧——三项来源合起来是 2×N（格+节流器，每工位各一帧）+1（编辑器预览，与工位数无关）
                    // 20260909 ZJH U1-d Task 6：常数项 +1 → +2，第四项是节点设置窗口可见时钉住的那一帧
                    // （NodeSetupWindow::m_pLastLive，供「抓当前帧」用；20261111 S5 起这一块是判定页的图），同样与工位数无关。理由见上方计数处
                    // 20260913 ZJH HC1-T4：改调 poolBlocksFor（U1-c 延后项 M-8）。N=1 时取值与旧式逐字相同，
                    // N>1 时每多一个消费工位补齐它自己那条满队列与三份显示驻留，推导见头文件声明处
                    // 20260927 ZJH ① 结果落库：再加落盘出口的在途 K（没注入出口时 0，池块数逐字不变）
                    cfg.nPoolBlocks = poolBlocksFor(bExplicitPoolBlocks ? cfg.nPoolBlocks : nQueueCap * 2 + 4, nQueueCap, nConsumers,
                                                    m_pPersist ? m_pPersist->inFlightReserve() : 0);
                    cfg.nPoolBlocks += nCaptureHold;   // 20260929 ZJH M9 C6c：多帧采集收齐前在手的帧（硬需求，见帧账）
                    auto pCam = std::make_unique<SimCamera>(cfg);  // 20261031 ZJH 按最终配置建模拟相机
                    QString strErr;                    // 20261031 ZJH 打不开的原因
                    // 20261031 ZJH 打不开：点名相机与原因，交回失败
                    if (!pCam->open(strCam, &strErr)) { if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 打不开：%2").arg(strCam, strErr); return false; }
                    m_mapCameras[strCam] = std::move(pCam);        // 20261031 ZJH 登记相机
                } else {  // 20261031 ZJH 插件相机或内置通用相机
                    // 20260904 ZJH Task 6 插件路径（S2）：按 spec.strBrand 问宿主要函数表，找不到就直接失败——
                    // 报文点名品牌与已加载品牌清单，现场一眼看出是没部署这个品牌的插件还是方案里牌子名打错字
                    // 20260929 ZJH M9 C5：品牌 GenICam 是内置相机（HALCON 采集接口），不要插件宿主、不找函数表；池块数与打开照下面同一条路
                    if (!spec.isGenICam() && !m_pCamHost) {
                        // 20260905 ZJH 终审修复波（M5/⑲）：原报文「未加载相机插件宿主」不点名是哪台相机、
                        // 哪个品牌撞上的——多相机方案里现场看到这句话得自己去反查是哪一行 cameras 配置引发的。
                        // 补齐两处点名，与下面「找不到品牌」分支的报文风格一致
                        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1（品牌 %2）需要相机插件，但未加载相机插件宿主").arg(strCam, spec.strBrand);
                        return false;  // 20261031 ZJH 交回失败
                    }
                    // 20261031 ZJH 插件相机问宿主要函数表，通用相机不要
                    const QuartzCameraVTable* pVt = spec.isGenICam() ? nullptr : m_pCamHost->vtableOf(spec.strBrand);
                    if (!spec.isGenICam() && !pVt) {  // 20261031 ZJH 插件相机找不到函数表
                        // 20261031 ZJH 点名品牌，列出已加载的品牌
                        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "找不到品牌 %1 的相机插件，已加载的品牌：%2")
                                              .arg(spec.strBrand, m_pCamHost->brands().join(QStringLiteral(", ")));
                        return false;                 // 20261031 ZJH 交回失败
                    }
                    // 20260905 ZJH 终审修复波（I4）：改成与上面 Sim 分支同一条规则——(bExplicit ? spec.nPoolBlocks
                    // : 派生值) + nConsumers，去掉原来的 std::max。旧写法「取较大者」在用户显式调小 poolBlocks
                    // （比如现场刻意压内存）时会被派生值悄悄顶回去，与 Sim 分支「方案显式给了就以它为基数」这条
                    // 早就定下的原则矛盾——两条分支该是同一条规则，不该因为走的是插件相机就换一套语义。
                    // CameraSpec::fromJson 不区分「用户没写 poolBlocks」与「用户写了但恰好等于缺省值 8」，
                    // 所以这里另外问一次 camJson 本身有没有这个键（camJson 是上面已经解析出 spec 的同一段 JSON）
                    // 20260907 ZJH U1-c Task 4：加数由 +nConsumers 改为 +2×nConsumers+1，理由与上面 Sim 分支同一
                    // 处批注——网格每工位一格各持一帧 + 节流器每工位一槽 + 编辑器预览一帧（设计 §2.3）
                    // 20260909 ZJH U1-d Task 6：常数项 +1 → +2（第四项：节点设置窗口的最近一帧；20261111 S5 起是判定页的图），同 Sim 分支
                    const bool bExplicitPoolBlocks = camJson.contains(QStringLiteral("poolBlocks"));
                    const int nDerivedPoolBlocks = nQueueCap * 2 + 4;  // 20261031 ZJH 派生基数：队列容量乘 2 加 4
                    // 20260913 ZJH HC1-T4：与 Sim 分支同一条规则、同一个纯函数（U1-c 延后项 M-8）
                    // 20260927 ZJH ① 结果落库：同 Sim 分支，再加落盘出口的在途 K
                    const int nFinalPoolBlocks = poolBlocksFor(bExplicitPoolBlocks ? spec.nPoolBlocks : nDerivedPoolBlocks, nQueueCap, nConsumers,
                                                               m_pPersist ? m_pPersist->inFlightReserve() : 0) + nCaptureHold;   // 20260929 ZJH M9 C6c：多帧采集收齐前在手
                    if (bExplicitPoolBlocks && nFinalPoolBlocks != spec.nPoolBlocks) {  // 20261031 ZJH 最终块数与方案显式值不同
                        // 20260905 ZJH 终审修复波（㉑）：最终值与用户显式值不同时打一行 Info——差值只可能来自
                        // 消费工位加数，现场看统计面板里的池总数对不上方案文件写的数字时，日志能直接说明差值
                        // 是怎么来的，不用去翻公式
                        // 20260907 ZJH U1-c Task 4：差值来源由 +nConsumers 改为 +2×nConsumers+1，文案同步改，
                        // .arg 数量不变（仍是 strCam / 旧值 / 新值 / nConsumers 四个）
                        // 20260909 ZJH U1-d Task 6：常数项改成 +2，文案同步（现场核对池总数时能照着这句反推公式）
                        // 20260913 ZJH HC1-T4：差值来源改成「消费工位各自的队列与显示份额」，文案同步（.arg 个数不变）
                        QZ_LOGI("Assembler", QStringLiteral("相机 %1 poolBlocks %2 → %3（%4 个消费工位各自的队列与显示份额）")
                                                  .arg(strCam).arg(spec.nPoolBlocks).arg(nFinalPoolBlocks).arg(nConsumers));
                    }
                    spec.nPoolBlocks = nFinalPoolBlocks;  // 20261031 ZJH 写回最终块数
                    std::unique_ptr<ICamera> pCam;   // 20260929 ZJH M9 C5：GenICam → 内置通用相机；其余品牌 → 插件相机
                    if (spec.isGenICam()) pCam = std::make_unique<HalconAcqCamera>(spec);  // 20261031 ZJH 通用相机：HALCON 采集接口
                    else pCam = std::make_unique<PluginCamera>(pVt, spec);                 // 20261031 ZJH 其余品牌：插件相机
                    QString strErr;                  // 20261031 ZJH 打不开的原因
                    // 20261021 ZJH HC13-P2（设计 R2-3 / R2-4）：真相机打开（GigE 0.5–2 s，掉线时等 SDK 超时）经 ResponsiveWait 离开界面线程，逐台、不并行
                    //（池在 open 里建，逐台开才保得住「内存闸门超额控制在一台之内」）。相机对象此刻还没入表，局部循环里谁也摸不到它
                    bool bOpened = false;                          // 20261021 ZJH 开没开成
                    vision::ICamera* pOpening = pCam.get();        // 20261021 ZJH 正在开的这台
                    const QString strSerial = spec.strSerial;      // 20261021 ZJH 序列号（按值带进临时线程）
                    // 20261031 ZJH 在临时线程上开相机，界面线程局部循环里等
                    foundation::ResponsiveWait::run([pOpening, &strSerial, &strErr, &bOpened] { bOpened = pOpening->open(strSerial, &strErr); });
                    // 20261031 ZJH 打不开：点名相机与原因，交回失败
                    if (!bOpened) { if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 打不开：%2").arg(strCam, strErr); return false; }
                    m_mapCameras[strCam] = std::move(pCam);        // 20261031 ZJH 登记相机
                }
                // 20260905 ZJH S2-b：与 m_mapCameras 同步建一条运行期状态记录——走到这里 spec 已经是最终值
                // （插件分支上面 spec.nPoolBlocks = nFinalPoolBlocks 那行已经改完；模拟分支不改 spec，原样是
                // fromJson 的解析结果）。只在"这是第一次遇到这台相机"的外层 if 里写一次，与 m_mapCameras
                // 的写入时机严格对齐——startCameraLocked/collectStats/restartCamera 都假定按相机名总能在
                // m_mapRuntime 里查到对应记录，见 collectStats() 实现注释
                // 20260913 ZJH HC1-T4（HC1 设计 §3.3）：开一台查一次内存闸门。相机已经 open() 成功、池也已
                // 建好，这时才问得出真正的块大小（插件相机的块大小由相机的 PayloadSize 决定，事前算不准）。
                // 超限当场失败，上面的作用域守卫会把已经建好的相机连池一起回滚——逐台检查把超额控制在
                // 一台相机之内，不会为了做检查反而先把内存吃光
                {
                    const foundation::BlockPoolStats stPool = m_mapCameras[strCam]->pool()->stats();  // 20261031 ZJH 这台相机的池统计
                    // 20261031 ZJH 本台池字节数：块大小乘块数
                    const quint64 nCamBytes = static_cast<quint64>(stPool.nBlockBytes) * static_cast<quint64>(stPool.nTotal);
                    nPoolBytesTotal += nCamBytes;  // 20261031 ZJH 累加到全部相机
                    if (nPoolBytesTotal > m_nMemoryBudgetBytes) {  // 20261031 ZJH 越过内存闸门
                        // 20261031 ZJH 点名相机，给出本台、累计与闸门的 MB 数和调整办法
                        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", 
                                              "相机 %1 的像素池越过内存闸门：本台 %2 MB（%3 块 × %4 字节），累计 %5 MB，闸门 %6 MB。"
                                              "调小该相机的 poolBlocks 或工位的队列容量，或提高闸门（环境变量 QUARTZ_MEM_BUDGET_MB）")
                                              .arg(strCam)
                                              .arg(nCamBytes / 1048576)
                                              .arg(stPool.nTotal)
                                              .arg(static_cast<qulonglong>(stPool.nBlockBytes))
                                              .arg(nPoolBytesTotal / 1048576)
                                              .arg(m_nMemoryBudgetBytes / 1048576);
                        return false;  // 20261031 ZJH 交回失败（守卫回滚）
                    }
                    // 20260913 ZJH HC4-T1：帧持有者账。内存闸门管的是「总字节数别超」，这一条管的是
                    // 「块数够不够给所有会长期持帧的地方分」——两件事，一个都不能少。
                    // 逐项报告无论过不过都打：现场看统计面板里池块数对不上时，直接看这一行就知道是谁占的，
                    // 不必去翻公式反推（这正是把表达式改成清单的理由）
                    FramePoolInputs poolIn;
                    poolIn.nQueueCapacity = nQueueCap;  // 20261031 ZJH 队列容量
                    poolIn.nConsumers = nConsumers;     // 20261031 ZJH 消费工位数
                    poolIn.bGuiHolders = m_bGuiHolders;   // 20261031 ZJH 界面持帧方是否计入
                    poolIn.bDisplayOutlet = m_bDisplayOutlet;  // 20261031 ZJH 显示出口是否计入
                    poolIn.nPersistInFlight = m_pPersist ? m_pPersist->inFlightReserve() : 0;   // 20260927 ZJH ① 结果落库
                    poolIn.nCaptureHold = nCaptureHold;   // 20260929 ZJH M9 C6c
                    // 20261031 ZJH 按持帧方逐项算帧账
                    const FramePoolPlan poolPlan = planFramePool(poolIn, stPool.nTotal);
                    if (!poolPlan.ok()) {                 // 20261031 ZJH 硬需求都分不出来
                        // 20260913 ZJH **硬需求**都分不出来（工位队列 + 正在跑的 + 已启用的出口队列）：
                        // 采集侧一定会借不到块，当场失败、不自动补足——自动补足会让一个配错的方案悄悄
                        // 吃掉几个 GB，而现场要到内存告急时才发现。在装配期说「差多少块」，
                        // 远好过让相机在凌晨三点开始丢帧
                        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 的池块不够分给所有持帧方：%2。"
                                                         "调大该相机的 poolBlocks，或调小工位队列容量 / 出口队列容量")
                                              .arg(strCam, poolPlan.report());
                        return false;  // 20261031 ZJH 交回失败（守卫回滚）
                    }
                    if (!poolPlan.okWithGuiReserve()) {  // 20261031 ZJH 硬需求够、界面预留不够
                        // 20260913 ZJH 硬需求够、**界面预留**不够：能跑，但界面一开可能开始丢帧。
                        // 这是用户显式把 poolBlocks 配小时的正常情形（现场刻意压内存是他有权做的决定），
                        // 所以只警告不拒绝——HC1 定的「按三方都开着的最坏情形预留」是**预留**不是需求
                        QZ_LOGW("Assembler", QStringLiteral("相机 %1 帧账：%2").arg(strCam, poolPlan.report()));
                    } else {  // 20261031 ZJH 都够
                        // 20261031 ZJH 帧账照样记一行
                        QZ_LOGI("Assembler", QStringLiteral("相机 %1 帧账：%2").arg(strCam, poolPlan.report()));
                    }
                }
                // 20261031 ZJH 与相机表同步建运行期记录
                m_mapRuntime[strCam] = CameraRuntime{spec, spec.isSim()};
                // 20260927 ZJH ① 结果落库（修订 v2 R1）：模拟相机（Sim，含文件夹回放）与假插件 Fake 的帧都算「模拟」——
                // 图进 images_replay、行里 origin=sim，不与生产图混在一起
                // 20260929 ZJH M9 C5：通用 GenICam 相机走文件接口（读盘上的图）同样算「模拟」
                if (m_pPersist) m_pPersist->noteCamera(strCam, spec.isSim() || spec.strBrand.compare(QStringLiteral("Fake"), Qt::CaseInsensitive) == 0 ||
                                                               (spec.isGenICam() && spec.strInterface.compare(QStringLiteral("File"), Qt::CaseInsensitive) == 0));
                // 20260905 ZJH 折叠 S2-b Task 1 评审 minor ②：open() 已经成功，问一次型号填进运行期状态。
                // Sim 分支：SimCamera::getFeature 不认识 "Model"，返回 false，strModel 留空——无所谓，
                // collectStats() 对 Sim 相机仍然硬编码 "SimCamera"，不读这个字段。插件分支：假插件/海康插件
                // 都认识这个语义名（假插件直接返回 "FakeCam"；海康插件的别名表把 "Model" 转到厂商节点
                // "DeviceModelName"，见 HikCamera.cpp::vendorNodeName），失败（真机断线/不支持）也只是留空，
                // 不影响 build() 本身的成败——型号只是展示用的一条信息，不是判断相机能不能用的判据
                QVariant vModel;
                // 20261031 ZJH 问一次型号，问到就记进运行期记录
                if (m_mapCameras[strCam]->getFeature(QStringLiteral("Model"), &vModel, nullptr))
                    m_mapRuntime[strCam].strModel = vModel.toString();
            }
            // 20260903 ZJH Ruling 15：这一站的触发源标签在这里算好存进扇出条目，startAll() 的逐帧回调直接读，不用每帧现算
            // 20260904 ZJH Task 6：一并存 spec.strTriggerLine，理由见 FanoutTarget 定义处注释
            m_mapFanout[strCam].push_back({pRunner.get(), triggerSourceOf(def.trigger), spec.strTriggerLine});
            if (waitsForTrigger(def.trigger)) {   // 20260929 ZJH M9 C6b：Io 同软触发
                // 20260903 ZJH 软触发工位：工位的触发函数直接戳相机（20261026 ZJH P2-c1：多相机工位一下戳全部，见下面那一支）
                // 20260904 ZJH Task 6：这里不再自己 setFeature("TriggerMode","On")——统一挪到 startAll() 里
                // 按 triggerFeatureSequence 下发（startGrab 之前；终审修复波 M7 之后 PluginCamera::open() 会跳过
                // 触发三键，这里是它们唯一的下发方），build() 这一步只管把工位的触发函数接上相机的 softTrigger，
                // 两件事分开各管各的，不重复下发一次
                if (strCam == def.lstCameras.first()) {
                    // 20261031 ZJH 硬触发同步
                    if (def.trigger == TriggerMode::HwSync) {
                        // 20261013 ZJH Q10a-T4 硬触发同步：工位的触发 = 在同步线上打一个脉冲（相机在硬触发模式，不认软触发）
                        const QString strSyncDev = def.strSyncDevice;
                        const int nSyncLine = def.nSyncLine;  // 20261031 ZJH 同步线线号
                        const int nSyncPulseMs = def.nSyncPulseMs;  // 20261031 ZJH 脉冲宽度（毫秒）
                        const QString strSt = def.strName;   // 20261014 ZJH Q10a 评审 A-M10：失败时点名工位
                        // 20261031 ZJH 触发函数：在同步线上打一个脉冲
                        pRunner->setTriggerFn([this, strSyncDev, nSyncLine, nSyncPulseMs, strSt] {
                            QString strErr;   // 20261014 ZJH 打不出去的原因（触发函数只回成败，原因记日志）
                            if (pulseSyncLine(strSyncDev, nSyncLine, nSyncPulseMs, &strErr)) return true;  // 20261031 ZJH 打出去了
                            QZ_LOGW("Assembler", QStringLiteral("工位 %1 打同步脉冲失败：%2").arg(strSt, strErr));   // i18n: skip（日志）
                            return false;     // 20261031 ZJH 打不出：已记日志
                        });
                    } else if (stationTriggerCameras(def).size() > 1) {           // 20261031 ZJH 多相机工位
                        // 20261026 ZJH P2-c1（裁定 P2c-3）：多相机工位一下戳全部相机——Q10a 并行软触发（一次取控制锁、逐台预检、一起放行）。
                        // 一台都没戳出去回假（工位撤回上膛）；部分戳出去回真（照等，缺的那台到截止点名）。相机表去空去重（评审 m3：同名不并发戳两次）
                        const QStringList lstCams = stationTriggerCameras(def);   // 20261026 ZJH 要戳的相机
                        const QString strSt = def.strName;   // 20261026 ZJH 日志点名工位
                        // 20261031 ZJH 触发函数：多台相机一起戳
                        pRunner->setTriggerFn([this, lstCams, strSt] {
                            QVector<CameraFireResult> vecRes;   // 20261026 ZJH 逐台结果
                            bool bBusy = false;                 // 20261026 ZJH 控制锁忙（重连 / 起停 / 预览切换）
                            if (!triggerCameras(lstCams, 100, &vecRes, &bBusy)) {   // 20261026 ZJH 锁 100 ms 内拿不到（只在重连 / 起停期间）
                                QZ_LOGW("Assembler", QStringLiteral("工位 %1 软触发：相机控制锁 100 ms 内拿不到，这次不触发").arg(strSt));   // i18n: skip（日志）
                                return false;   // 20261026 ZJH 工位撤回上膛
                            }
                            bool bAny = false;   // 20261026 ZJH 至少戳出去一台
                            for (const CameraFireResult& r : vecRes) {   // 20261026 ZJH 逐台看
                                // 20261031 ZJH 戳出去一台就算
                                if (r.bOk) bAny = true;
                                else QZ_LOGW("Assembler", QStringLiteral("工位 %1 软触发：%2").arg(strSt, r.strErr));   // i18n: skip（日志）
                            }
                            return bAny;   // 20261026 ZJH 戳出去了就等（没戳出去的那台到截止点名）
                        });
                    } else {               // 20261031 ZJH 单相机：触发函数直接戳相机
                        ICamera* pCam = m_mapCameras[strCam].get();  // 20261031 ZJH 这台相机
                        pRunner->setTriggerFn([pCam] { return pCam->softTrigger(); });  // 20261031 ZJH 软触发它
                    }
                }
            }
        }
        pRunner->setCommAccess(makeStationComm(pRunner.get()));   // 20260913 ZJH M4-P4：RunContext::pComm 的生产注入（20261011 ZJH Q2d：包了一层，加触发工位）
        m_vecRunners.push_back(std::move(pRunner));               // 20261031 ZJH 收进工位表
    }
    // 20260903 ZJH 终审 I6：同一台相机被多个工位共用时，触发模式必须一致。TriggerMode 是相机自己仅有一份的属性，
    // 一个 Software 工位把它切成 On，共用同一台相机的 Continuous 工位就永远等不到帧——`startAll()` 照样返回 true，
    // 进程照样在跑，那个工位的计数永远是 0，一条错误都不打。「工位安静地不工作」在现场最难查，排查方向还会被
    // 指向相机或算子。装配器是唯一看得见全局扇出关系的地方，检测成本只是一个循环，那就在装配期直接拒绝。
    // 放在这里（guard.dismiss() 之前）：拒绝时守卫照常把三个容器清空回「从未 build 过」
    for (const auto& [strCam, vecTargets] : m_mapFanout) {
        // 20261031 ZJH 逐个后面的目标与第一个比
        for (size_t i = 1; i < vecTargets.size(); ++i) {
            if (vecTargets[i].source == vecTargets.front().source) continue;  // 20261031 ZJH 触发源相同：没问题
            // 20260903 ZJH 报文用 triggerModeName 而不是把枚举转成整数：现场看到的要是「Continuous 与 Software」，
            // 不是「0 与 2」。工位名从扇出条目里的运行实例反查，两边都点名，用户一眼知道改哪两处
            const StationDef& defFirst = vecTargets.front().pRunner->def();
            const StationDef& defOther = vecTargets[i].pRunner->def();  // 20261031 ZJH 冲突的那个工位
            // 20261031 ZJH 点名相机与两个工位各自的触发模式
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 被触发模式不同的工位共用（工位 %2 是 %3，工位 %4 是 %5），v1 不支持")
                                  .arg(strCam, defFirst.strName, QLatin1String(triggerModeName(defFirst.trigger)),
                                       defOther.strName, QLatin1String(triggerModeName(defOther.trigger)));
            return false;  // 20261031 ZJH 交回失败（守卫回滚）
        }
    }
    // 20260929 ZJH M9 C6c：多帧采集的相机不许被别的工位共用（逐帧改参会搅乱它们）——与绑定校验同口径
    for (const auto& [strCam, vecTargets] : m_mapFanout) {
        if (vecTargets.size() < 2) continue;  // 20261031 ZJH 只有一个消费工位：不算共用
        // 20261031 ZJH 共用相机里有多帧采集工位就拒
        for (const FanoutTarget& target : vecTargets) {
            if (target.pRunner->def().vecCaptureSteps.isEmpty()) continue;  // 20261031 ZJH 不是多帧采集工位：跳过
            // 20261031 ZJH 点名相机与多帧采集工位
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 被多帧采集的工位 %2 用着，不能再给别的工位（逐帧改参会搅乱它们）").arg(strCam, target.pRunner->def().strName);
            return false;  // 20261031 ZJH 交回失败（守卫回滚）
        }
    }
    // 20260913 ZJH HC1-T4：无论过不过闸门都记一行——现场看统计面板里的池总数与内存对不上时，
    // 这一行能直接回答「像素池到底占了多少、离闸门还有多远」，不用去翻公式或自己乘
    QZ_LOGI("Assembler", QStringLiteral("像素池合计 %1 MB / 闸门 %2 MB（%3%）")
                              .arg(nPoolBytesTotal / 1048576)
                              .arg(m_nMemoryBudgetBytes / 1048576)
                              .arg(m_nMemoryBudgetBytes > 0 ? nPoolBytesTotal * 100 / m_nMemoryBudgetBytes : quint64{0}));
    // 20260929 ZJH M9 C6b：IO 输入沿接到等它的工位（插件线程上回调；这条线程是这些工位唯一的触发来源，满足插件相机「一条触发线程」的约束）
    for (auto& kv : m_mapIo) {
        const QString strDev = kv.first;  // 20261031 ZJH 设备名（按值带进回调）
        // 20261031 ZJH 输入沿转给本类的沿处理
        kv.second->setEdgeHandler([this, strDev](int nLine, bool bRising, qint64) { onIoEdge(strDev, nLine, bRising); });
    }
    // 20260929 ZJH M9 C6b：先把发布包装装上（落盘出口、结果信号）——组合根没设回调时结果脉冲照样出；组合根随后 setPublisher 会换掉
    setPublisher(RecordPublisher{});
    guard.dismiss();   // 20260903 ZJH 走到这里说明全部工位都装配成功，容器保留，不回滚
    return true;       // 20261031 ZJH 装配成功
}

// 20261031 ZJH 把方案的改参回调接到对应工位的运行实例，下一轮生效
void SolutionAssembler::bindSolution(Solution& solution) {
    // 20260903 ZJH 终审 I4：§5.6 热更新链的中间一跳——方案侧校验通过后，把值转给对应工位的运行实例，下一轮生效。
    // 回调在调用线程（界面/控制线程）同步执行，StationRunner::setParam 自己再校验一次并入队，工作线程两轮之间应用。
    // 回调裸捕获 this：本装配器必须比 solution 活得久（谁调 bindSolution 谁保证声明顺序）
    solution.setParamChanged([this](const QString& strStation, const QString& strNode,
                                    const QString& strKey, const QVariant& value) {
        StationRunner* pRunner = runner(strStation);  // 20261031 ZJH 本机的运行实例
        if (!pRunner) return;   // 20260903 ZJH 工位没装配（slave:* 执行器 / 本机不跑它）：方案里改了，本机没有运行实例可通知，不是错误
        QString strErr;         // 20261031 ZJH 热更新失败的原因
        // 20261031 ZJH 转给工位，失败记警告
        if (!pRunner->setParam(strNode, strKey, value, &strErr)) {
            // 20261101 ZJH 用户 11-01 现场日志：停线时每改一次编辑器后加的节点就刷一条「热更新失败：节点不存在」WARN。运行器是装配那一刻的流程，
            // 后加的节点它当然没有；值已存进方案、下次起线重装就生效——没在跑、且运行器里没有这个节点时降成调试级，真在跑却找不到照旧 WARN
            if (!pRunner->isRunning() && !pRunner->def().flow.node(strNode))
                QZ_LOGD("Assembler", QStringLiteral("%1/%2/%3 没热更新：产线没在跑、运行器里还没有这个节点，值已存进方案，下次起线生效").arg(strStation, strNode, strKey));
            else
                QZ_LOGW("Assembler", QStringLiteral("%1/%2/%3 热更新失败：%4").arg(strStation, strNode, strKey, strErr));   // 20261101 ZJH 其余照旧警告
        }
        // 20261011 ZJH Q2a-T3 再通知额外的改参监听（装配组合根：主干节点参数镜像）
        const QVariantMap mapOne{{strKey, value}};   // 20261011 ZJH 一组键值
        // 20261031 ZJH 逐个额外的改参监听
        for (auto it = m_mapParamListeners.cbegin(); it != m_mapParamListeners.cend(); ++it) {
            if (it.value()) it.value()(strStation, strNode, mapOne);  // 20261031 ZJH 有函数才通知
        }
    });
    // 20261007 ZJH BV 对位复刻 P2-5a 评审 M1：批量写（Solution::setParams）同样转给工位，只入队一份整套参数
    solution.setParamsChanged([this](const QString& strStation, const QString& strNode, const QVariantMap& values) {
        StationRunner* pRunner = runner(strStation);                                     // 20261007 ZJH 本机的运行实例
        if (!pRunner) return;                                                            // 20261007 ZJH 本机不跑它：不是错误
        QString strErr;                                                                  // 20261007 ZJH 原因
        if (!pRunner->setParams(strNode, values, &strErr)) {                             // 20261007 ZJH 热更新失败：记日志（同逐键）
            // 20261101 ZJH 同逐键：没在跑、运行器里没有这个节点（编辑器后加的）降成调试级，其余照旧警告
            if (!pRunner->isRunning() && !pRunner->def().flow.node(strNode))
                QZ_LOGD("Assembler", QStringLiteral("%1/%2（%3 个键）没热更新：产线没在跑、运行器里还没有这个节点，值已存进方案，下次起线生效").arg(strStation, strNode).arg(values.size()));
            else
                QZ_LOGW("Assembler", QStringLiteral("%1/%2（%3 个键）热更新失败：%4").arg(strStation, strNode).arg(values.size()).arg(strErr));   // 20261101 ZJH 其余照旧警告
        }
        // 20261011 ZJH Q2a-T3 再通知额外的改参监听（同逐键）
        for (auto it = m_mapParamListeners.cbegin(); it != m_mapParamListeners.cend(); ++it) {
            if (it.value()) it.value()(strStation, strNode, values);  // 20261031 ZJH 有函数才通知
        }
    });
    // 20261015 ZJH Q13c-T2（设计 R7）：开放标记改了 → 热换这个工位运行器的抄值清单（下一轮生效；开放标记不改变流程行为，不重装工位）
    solution.setExposesChanged([this](const QString& strStation, const QVector<ExposeItem>& vecResults) {
        StationRunner* pRunner = runner(strStation);   // 20261015 ZJH 本机的运行实例
        if (pRunner) pRunner->setExposedResults(vecResults);   // 20261015 ZJH 锁内换，下一轮用；本机不跑它（远程工位、没装配）不是错误
        if (m_fnExposesListener) m_fnExposesListener();   // 20261015 ZJH Q13d-T4：组合根重算结果区清单
    });
    // 20261109 ZJH CPK 统计 P2（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §4「P2 定」）：统计项改了（设置页加 / 删工具字段、撤 / 重做）→
    // 按此刻的方案热换这个工位运行器的「选中组」（只存被选进统计项的工具字段；整份快照原子换，不重装，下一件生效）。
    // 只认绑定的这一份方案（按对象地址比，不解引用存下的指针）：方案拷贝时回调跟着拷，在副本上试改不会经这条路动运行器
    const vision::Solution* pBound = &solution;   // 20261109 ZJH 绑定的方案（只拿来比地址）
    solution.setCpkItemsChanged([this, pBound](const vision::Solution& sol, const QString& strStation) {
        if (&sol != pBound) return;                              // 20261109 ZJH 副本发的：不管
        StationRunner* pRunner = runner(strStation);             // 20261109 ZJH 本机的运行实例
        const vision::StationDef* pSt = sol.station(strStation);   // 20261109 ZJH 此刻方案里的这个工位
        if (pRunner && pSt) pRunner->setSelectedRecordValues(vision::cpkFieldValueSpecs(*pSt));   // 20261109 ZJH 本机不跑它 / 工位没了：不是错误
    });
}

// 20261031 ZJH 起一台相机的检测取流：按工位触发模式下发触发特征，再按扇出回调取流（调用方已持控制锁）
bool SolutionAssembler::startCameraLocked(const QString& strCamera, QString* pErr) {
    // 20260905 ZJH S2-b：原 startAll() 逐相机那段原样搬到这里，供 startAll()/startCamera()/restartCamera() 共用；
    // 调用方必须已持有 m_cameraCtrlMutex（本函数自己不加锁），见 .h 里 *Locked 一组函数的类注释
    const auto it = m_mapCameras.find(strCamera);
    if (it == m_mapCameras.end()) {  // 20261031 ZJH 相机不在
        if (pErr) *pErr = cameraNotFound(strCamera);  // 20261031 ZJH 点名相机不存在
        return false;                // 20261031 ZJH 交回失败
    }
    ICamera* pCamRaw = it->second.get();              // 20261031 ZJH 要起的相机
    // 20260905 ZJH S2-b 终审修复波（M1）：原来这里用 operator[]——找不到键时会往 m_mapFanout 插一个新的空 vector，
    // 是一次结构性修改；collectStats()（任意线程可调，见其类头注释）遍历 m_mapFanout 时不持任何锁，前提正是
    // "build() 之后这几张表的结构不再变"。这台相机理论上必然已经在 build() 里写过至少一条扇出（下面
    // vecTargets.empty() 分支的注释也这么写），但"理论上"不该是并发安全的唯一保障——改 find()，找不到就地
    // 退化成空 vector（不改 map 结构），下面已有的 empty() 分支照常处理这种情况
    const auto itFanout = m_mapFanout.find(strCamera);
    // 20261031 ZJH 拷一份扇出目标（找不到就是空表，不改 map 结构）
    const std::vector<FanoutTarget> vecTargets = itFanout != m_mapFanout.end() ? itFanout->second : std::vector<FanoutTarget>{};
    // 20260903 ZJH Ruling 15：一台相机的一帧只建一个 Frame 对象、扇出给所有目标共用同一个 FramePtr——池块的归还
    // 回调（FrameBuilder.cpp 的 clearProc）挂在 HImage 身上，同一块内存建两个 HImage 就是两次归还、双重释放。
    // 所以触发源标签只能整帧共用一个值，取第一个目标工位算好的那个；触发模式不一致的共用相机已经在 build() 里
    // 被拒绝（终审 I6），走到这里的目标标签必然全都一样，取哪个都相同
    const abi::TriggerSource source = vecTargets.empty() ? abi::TriggerSource::Continuous : vecTargets.front().source;

    // 20260904 ZJH Task 6：在 startGrab 之前、按这台相机对应工位的触发模式下发 triggerFeatureSequence——
    // 必须排在 startGrab 之前（相机此时还没真正开始取流，改触发相关特征是安全的）。终审修复波 M7 之后
    // PluginCamera::open() 会跳过 features 里的 TriggerMode/TriggerSource/TriggerActivation，所以这里是触发
    // 三键唯一的下发方——工位的触发模式是唯一真相，方案作者不必也不能在 features 里另写一份。
    // 触发模式与触发线同 source 一样取第一个目标工位算好的那份
    // （vecTargets 为空是防御性分支，理论到不了——建过的相机在 build() 里必然至少有一条扇出，见 m_mapFanout 的写入处）
    const TriggerMode mode = vecTargets.empty() ? TriggerMode::Continuous : vecTargets.front().pRunner->def().trigger;
    const QString strTriggerLine = vecTargets.empty() ? QString() : vecTargets.front().strTriggerLine;  // 20261031 ZJH 硬触发线，取第一个目标工位的
    // 20260929 ZJH M9 C4：边沿与延时同触发模式一样取第一个目标工位的（共用一台相机的工位要求一致，设备窗口应用前由 Solution::bindingProblem 预检）
    const QString strActivation = vecTargets.empty() ? QStringLiteral("RisingEdge") : vecTargets.front().pRunner->def().strTriggerActivation;
    const int     nDelayUs      = vecTargets.empty() ? 0 : vecTargets.front().pRunner->def().nTriggerDelayUs;  // 20261031 ZJH 触发延时（微秒），取第一个目标工位的
    // 20261031 ZJH 按触发模式、触发线、边沿与延时排出要下发的特征序列
    const QVector<QPair<QString, QString>> vecTrigSeq = triggerFeatureSequence(mode, strTriggerLine, strActivation, nDelayUs);
    // 20260904 ZJH SimCamera::setFeature 不认识 TriggerSource/TriggerActivation（该函数里未知特征名直接
    // 返回 false，只认 TriggerMode/Fps/Folder/Loop/StartIndex/ExposureTime/Gain），全量下发会在第二条就把
    // startAll() 拖垮——Continuous 模式的序列本来就只有一条不受影响，但 Software 模式的模拟相机场景会
    // 因为这一条新增下发直接启动失败，S1 回放不能因为这个跟真机对齐的动作而起不来。模拟相机唯一需要生效
    // 的只是「触发模式开关」本身（决定定时器要不要自己产帧），所以 isSim 分支只发序列的第一条；插件相机
    // （真机／假插件）四条特征都认，全量下发
    const bool bIsSim = pCamRaw->brand() == QStringLiteral("Sim");
    // 20261031 ZJH 模拟相机只发第一条，插件相机全量下发
    const qsizetype nSendCount = bIsSim ? std::min<qsizetype>(1, vecTrigSeq.size()) : vecTrigSeq.size();
    // 20261031 ZJH 逐条下发
    for (qsizetype i = 0; i < nSendCount; ++i) {
        QString strTrigErr;  // 20261031 ZJH 相机给的失败原因
        if (!pCamRaw->setFeature(vecTrigSeq[i].first, vecTrigSeq[i].second, &strTrigErr)) {  // 20261031 ZJH 写不进
            // 20260929 ZJH M9 C4：触发延时不是每台相机都有 / 都可写（09-04 真机探测时 MV-CU120 读不出它），写不进只告警、不拒启动——
            // 延时是锦上添花，为它整台相机起不来得不偿失
            if (vecTrigSeq[i].first == QStringLiteral("TriggerDelay")) {
                // 20261031 ZJH 触发延时写不进只告警
                QZ_LOGW("Assembler", QStringLiteral("相机 %1 写触发延时 %2 µs 失败（跳过）：%3").arg(strCamera, vecTrigSeq[i].second, strTrigErr));
                continue;
            }
            // 20261031 ZJH 点名相机、特征名与原因
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 下发触发特征 %2 失败：%3").arg(strCamera, vecTrigSeq[i].first, strTrigErr);
            return false;  // 20261031 ZJH 交回失败
        }
    }

    // 20260914 ZJH HC9：件号盖章函数按值捕获一份。**不捕获 this**——相机回调跑在采集线程上，
    // 而装配器可能正在被主线程 stopAll/build；捕获 this 就是在采集线程上读一个正在被改的成员
    const PartStampFn partStamp = m_partStamp;
    const std::shared_ptr<FrameArrivalBoard> pArrivals = m_pArrivals;   // 20261014 ZJH Q10c-T2 帧到达通知：同上，按值捕获，不捕获 this
    // 20261031 ZJH 起取流：每帧建好后扇出给全部消费工位，并记帧到达时刻
    if (!pCamRaw->startGrab([pCamRaw, strCamera, vecTargets, source, partStamp, pArrivals](const RawFrame& raw) {
            // 20261014 ZJH Q12a-T1 延迟探针（设计 §1）：采集线程刚从 SPSC 取出这一帧（排空循环取出即调本回调；交接 1 的终点）
            foundation::LatencyProbe::mark(strCamera, foundation::LatencyProbe::Stage::Drained);
            QString strBuildErr;  // 20261031 ZJH 建帧失败的原因
            // 20260929 ZJH ③ 复查顺带核实：非从机（没装盖章）传 RawFrame 自带的件号——原来传 0，buildFrame 拿参数无条件覆盖，
            // 模拟相机按文件夹回放的件号（1 起、一张图一件）自 HC9 起全被清成 0。从机照旧只认发号器（没对齐时 0 = 未知）
            const quint64 nPartNo = partStamp ? partStamp(strCamera) : raw.nPartNo;
            // 20261031 ZJH 原始帧建成带池保活的帧，盖触发源与件号
            abi::FramePtr p = buildFrame(raw, pCamRaw->pool(), strCamera, source, &strBuildErr, nPartNo);
            if (!p) return;  // 20261031 ZJH 建帧失败：块已归还，丢这一帧
            // 20261014 ZJH Q12a-T1 延迟探针：建帧之后、推工位队列之前（交接 2 的起点——一推进去工位就可能醒，「推完」的点与工位取出没有先后保证，不设）
            foundation::LatencyProbe::mark(strCamera, foundation::LatencyProbe::Stage::Built);
            for (const FanoutTarget& target : vecTargets) target.pRunner->queue().push(p);   // 20260903 ZJH 同一帧扇出；满了各自丢最旧
            pArrivals->note(strCamera, p->nTsUs);   // 20261014 ZJH Q10c-T2：扇出之后记帧时刻（等它的执行器醒来时帧已在工位队列里）
        }, pErr)) {  // 20261031 ZJH 起不来的原因写进 *pErr
        return false;  // 20261031 ZJH 交回失败
    }
    return true;       // 20261031 ZJH 起好了
}

// 20261031 ZJH 启动：通道先起，再起工位、节拍器、相机，最后挂掉线监视器，失败整体停掉
bool SolutionAssembler::startAll(QString* pErr) {
    if (m_bStarted) return true;  // 20261031 ZJH 已在运行：直接成功
    // 20261021 ZJH HC13-P2（设计 R2-5）：从「本装配器正在等」的局部循环里重入的启动：拒（见 build 同一处）
    if (reenteredDuringWait()) {
        QZ_LOGE("Assembler", QStringLiteral("装配器正在停 / 装，重入的启动被拒"));   // 20261021 ZJH 留痕
        // 20261031 ZJH 告诉调用方稍后再试
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "装配器正在停线或装配，稍后再试");
        return false;  // 20261031 ZJH 交回失败
    }
    // 20260927 ZJH ③ P2：真的要启动了——先让组合根收掉试跑自有的真通道池（见 setBeforeStartHook）。排在通道起之前：
    // 试跑池要先放手，产线池才连得上（串口独占、有的 PLC 限连接数）
    if (m_fnBeforeStart) m_fnBeforeStart();
    // 20260913 ZJH M4-P4：通道**先于**工位起。工位一开跑第一帧就可能调 PLC 读/写，
    // 那时通道必须已经在了。反过来的话头几帧会白白报「通道未运行」
    if (!m_commPool.startAll(pErr)) return false;
    // 20261031 ZJH 逐个起工位，失败就整体停掉
    for (auto& pRunner : m_vecRunners) {
        if (!pRunner->start(pErr)) { stopAll(); return false; }   // 20260905 ZJH 此刻还没碰 m_cameraCtrlMutex，下面 stopAll() 正常加锁不会撞
    }
    // 20260909 ZJH U1-e A（设计 §3.4）：工位起来之后启动各内部节拍器。必须排在工位 start() 之后——同"先起工位
    // 再起相机"的既有理由：帧不该丢进一条还没人消费的队列。与下面相机那段的先后无所谓（两者喂的是不相交的
    // 工位集合：一个工位要么有相机、要么有节拍器，不会两者都有），放在相机之前只是让"帧源"这两段挨在一起读。
    // 失败按相机同款回滚（stopAll 会把已经起来的工位与节拍器一起停掉）
    for (auto& kv : m_mapClocks) {
        StationRunner* pRunner = runner(kv.first);  // 20261031 ZJH 这个节拍器对应的工位
        if (!pRunner) {  // 20261031 ZJH 没有运行实例
            // 20260909 ZJH 理论到不了：build() 里每建一个节拍器都紧接着把同名工位 push 进 m_vecRunners。
            // 防御性分支——真发生了说明两张表已经不同步，此刻推帧无处可去，宁可启动失败也不要静默地不出帧
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "工位 %1 有节拍器却没有运行实例").arg(kv.first);
            stopAll();  // 20261031 ZJH 已起的全停掉
            return false;  // 20261031 ZJH 交回失败
        }
        // 20260909 ZJH 推帧目标就是这个工位自己的队列（不扇出——节拍器与工位一对一）。捕获裸指针：工位由
        // m_vecRunners 拥有，且 stopAll() 保证"先停节拍器再停工位"，见 stopAll() 顶部与 .h 的声明顺序注释。
        // bContinuous 只看触发模式：Software 不起线程、只等 tick()（build() 已把 tick 接到 setTriggerFn 上）；
        // Hardware 在 build() 就被拒了，Comm 更早被拒，走到这里只剩 Continuous 与 Software 两种
        const bool bContinuous = pRunner->def().trigger == TriggerMode::Continuous;
        // 20261031 ZJH 起节拍器，帧推进这个工位自己的队列
        if (!kv.second->start([pRunner](const abi::FramePtr& p) { pRunner->queue().push(p); }, bContinuous, pErr)) {
            stopAll();  // 20261031 ZJH 起不来：已起的全停掉
            return false;  // 20261031 ZJH 交回失败
        }
    }
    {
        // 20260906 ZJH 修复轮 2（M1，不改，仅注释）：这里仍是无超时的 QMutexLocker，C2 只加固了 stopAll()
        // 的退出路径（tryLock(3000)），没有把 startAll() 这个入口路径也一并改掉。若监视线程此刻曾经被强杀
        // 且仍持有这把锁（C2 描述的那种场景），startAll() 会在这里无限等下去——但届时进程状态本就已经不可信
        // （见 C2 注释：建议重启），startAll() 挂死不是一个需要额外加固的新风险点，用户下一步动作大概率也是
        // 杀掉进程重来，不值得为这条本就该重启的路径再引入一层 tryLock 的复杂度
        QMutexLocker lock(&m_cameraCtrlMutex);
        // 20260905 ZJH 按名字逐台调 startCameraLocked——不直接用结构化绑定里的 value（unique_ptr<ICamera>），
        // 避免引入一个只在这里用一次的别名；startCameraLocked 自己会按名字再查一次 m_mapCameras，相机数很小，
        // 这次多余的查找可以忽略不计
        for (const auto& kv : m_mapCameras) {
            if (m_mapPreview.count(kv.first) > 0) continue;   // 20260929 ZJH M9 C4：正在预览的相机留在预览，退预览时（产线在跑）再接检测
            if (!startCameraLocked(kv.first, pErr)) {         // 20261031 ZJH 起这台相机的检测取流
                lock.unlock();   // 20260905 ZJH 下面 stopAll() 自己要加 m_cameraCtrlMutex——非递归锁，不先解锁就是自死锁
                stopAll();       // 20261031 ZJH 已起的全停掉
                return false;    // 20261031 ZJH 交回失败
            }
        }
    }
    m_bStarted = true;    // 20261031 ZJH 标记在运行
    if (m_pTower) m_pTower->setRunning(true);   // 20260929 ZJH M9 C6b：塔灯转运行（绿）
    attachSupervisor();   // 20260905 ZJH S2-b Task 2：相机都起流成功之后再挂监视器——build()/startAll() 期间的
                           // 中间失败态不该被监视器看见（那些失败分支各自已经在往回滚，不是"掉线"）
    return true;
}

// 20261031 ZJH 停一台相机的取流（调用方已持控制锁）
void SolutionAssembler::stopCameraLocked(const QString& strCamera) {
    const auto it = m_mapCameras.find(strCamera);  // 20261031 ZJH 按名找相机
    if (it != m_mapCameras.end()) it->second->stopGrab();  // 20261031 ZJH 在就停取流
}

// 20261031 ZJH 停全部相机取流并清预览表（调用方已持控制锁）
void SolutionAssembler::stopAllLocked() {
    // 20260903 ZJH 先停源：工位停了以后没人再往队列推。
    // 20261021 ZJH HC13-P2（设计 R2-3）：各台相机同时停——每台的 stopGrab 只碰它自己（等它的采集线程收尾、断回调、还池块），
    // 相机掉线 / SDK 卡住时一台最长 3 s，原来逐台排队要 3 s × 台数。只有一台时就地停，不另起线程
    if (m_mapCameras.size() <= 1) {
        for (auto& kv : m_mapCameras) kv.second->stopGrab();   // 20261021 ZJH 一台（或没有）：就地
    } else {  // 20261031 ZJH 多台：各台同时停
        std::vector<std::thread> vecStops;   // 20261021 ZJH 每台一条临时线程
        vecStops.reserve(m_mapCameras.size());                   // 20261031 ZJH 预留每台一条线程
        // 20261031 ZJH 每台起一条临时线程去停
        for (auto& kv : m_mapCameras) {
            vision::ICamera* pCam = kv.second.get();             // 20261021 ZJH 这台（容器此刻不变：本函数只在 stopAll 里、持着相机控制锁调）
            vecStops.emplace_back([pCam] { pCam->stopGrab(); });  // 20261021 ZJH stopGrab 自己不抛（接口约定）
        }
        for (std::thread& t : vecStops) t.join();   // 20261021 ZJH 全部停完再往下（预览表、工位停止都排在它之后）
    }
    m_mapPreview.clear();   // 20260929 ZJH M9 C4：停机连预览一起停（预览取流上面已停）；之后 endPreview 是空操作
    // 20260909 ZJH U1-e A：内部节拍器（另一类帧源）**不在这里**停，而是在 stopAll() 顶部、这把锁之外先停掉——
    // 它们与 m_cameraCtrlMutex 毫无关系（不碰任何相机对象），放进这段临界区只会让"相机控制锁卡死"这条既有的
    // 降级路径（stopAll 里的 tryLock 超时分支）连带把节拍器也停不下来。本函数的唯一调用方就是 stopAll()，
    // 那边先停节拍器再调本函数，"先停全部帧源再停工位"这条顺序照样成立
}

// 20261031 ZJH 挂相机掉线监视器：每次 startAll 成功都新建一个，逐台登记判据与重连函数
void SolutionAssembler::attachSupervisor() {
    // 20260906 ZJH 修复轮 2（I1，回归）：复位每台相机的 rt.strState/rt.nAttempt——本函数每次 startAll()
    // 成功都会重新调用一次（每次都新建一个 CameraSupervisor，见下面注释），但 m_mapRuntime 本身跨越整个
    // 装配器生命周期只建一次（build() 时），不会随 stop()/start() 重新初始化。终审 C1 修复之后 collectStats()
    // 的 strState 只认 rt.strState 这个唯一真相：如果上一轮相机曾经掉线（rt.strState 停在 "Reconnecting"）、
    // 用户点了「停止」（旧监视器随 stopAll() 销毁，不再发任何回调，rt.strState 原地不动，见运行画面窗口类
    // onToggleRun 的 I2 修复注释——同一个"监视器销毁后不会再有回调"的道理）、相机物理侧其实已经恢复、用户
    // 再点「启动」——新监视器从"当前健康"起步，checkOne() 从未观察到一次"从连接到断开"的跃迁，
    // setCameraState() 也就永远不会再被调用，rt.strState 会永久卡在上一轮遗留的 "Reconnecting"，
    // StatsPanel/RailBar 从此一直显示这台其实健康的相机在掉线重连，且永远等不到恢复。
    // 修法：每次重新挂监视器之前，先把全部相机的状态乐观复位成 "Connected"（新监视器如果发现相机其实还没
    // 连上，checkOne() 会在下一次巡检里正常判掉线、重新走一遍 setCameraState()，不会被这里的乐观复位盖住）、
    // nAttempt 复位成 0（上一轮的重试计数与这一轮无关）；下面 start() 失败分支仍会在这基础上再改写成
    // "Offline"，两者不冲突，后者晚执行、后者赢
    {
        QMutexLocker lock(&m_statsMutex);  // 20261031 ZJH 护运行期状态字段
        // 20261031 ZJH 全部相机乐观复位成已连接、重试计数清零
        for (auto& kv : m_mapRuntime) { kv.second.strState = QStringLiteral("Connected"); kv.second.nAttempt = 0; }
    }
    // 20260905 ZJH S2-b Task 2：startAll() 成功之后调用一次（见 startAll() 尾部）。每次都新建一个
    // CameraSupervisor——它内部的 WorkerHost 宿主一次性，不能跨 stop()/start() 复用，同 SimCamera::startGrab
    // 每次都新建 WorkerHost 的既有约定
    m_pSupervisor = std::make_unique<CameraSupervisor>();
    // 20261031 ZJH 逐台相机登记进监视器
    for (auto& kv : m_mapCameras) {
        const QString& strCam = kv.first;  // 20261031 ZJH 相机名
        ICamera* pCamRaw = kv.second.get();  // 20261031 ZJH 相机对象
        // 20260905 ZJH Sim 恒真、fnLastFrameUs 恒返回"现在"——监视器接的是同一套代码路径，
        // 只是对 Sim 相机形同虚设（判据永远算不出"掉线"），不用为 Sim 另开一条分支
        // 20260929 ZJH M9 C5：连接状态与运行计数上提成 ICamera 的虚函数（原来是 PluginCamera 独有、这里 dynamic_cast 取），
        // 通用 GenICam 相机走同一条路；模拟相机的缺省实现就是上面那两条（恒连着、不提供计数 → 报「现在」）
        SupervisedCamera sc;
        sc.strName = strCam;  // 20261031 ZJH 相机名
        sc.fnIsConnected = [pCamRaw] { return pCamRaw->isConnected(); };  // 20261031 ZJH 连没连着：问相机
        // 20261031 ZJH 最近一帧的时刻：没有计数时报「现在」
        sc.fnLastFrameUs = [pCamRaw] {
            CameraRunCounters rc;  // 20261031 ZJH 运行计数
            return pCamRaw->runCounters(&rc) ? rc.nLastFrameUs : foundation::nowUs();  // 20261031 ZJH 有计数就用最近一帧时刻
        };

        // 20260905 ZJH 触发模式取这台相机第一个消费工位的 def().trigger——同一台相机被多个工位共用时触发模式
        // 必须一致（build() 终审 I6 已经拒绝了不一致的情形），取第一个即可，同 startCameraLocked() 的既有手法
        const std::vector<FanoutTarget>& vecTargets = m_mapFanout[strCam];
        const TriggerMode mode = vecTargets.empty() ? TriggerMode::Continuous : vecTargets.front().pRunner->def().trigger;  // 20261031 ZJH 这台相机的触发模式（第一个消费工位的）
        sc.nSilenceLimitUs = 0;  // 20261031 ZJH 缺省 0：不按无帧判掉线
        if (mode == TriggerMode::Continuous) {  // 20261031 ZJH 连续采集才按静默时长判掉线
            // 20260905 ZJH fps 来源顺序与 PluginCamera::watchdogPeriodMs() 同一份公式（S2 设计 §5.4）：
            // spec.dExpectedFps → spec.mapFeatures["AcquisitionFrameRate"] → 兜底 5 fps。两处各算各的、
            // 用途不同（那边算 Watchdog 登记周期的毫秒数，这里算掉线判据的静默上限微秒数），公式形状相同但
            // 单位与地板值都不同（3000ms 对 3e6us），不值得为了这几行共用抽一个跨两种单位的辅助函数
            const auto itRt = m_mapRuntime.find(strCam);
            double dFps = itRt != m_mapRuntime.end() ? itRt->second.spec.dExpectedFps : 0.0;  // 20261031 ZJH 先取方案里的期望帧率
            bool bFellBack = false;  // 20261031 ZJH 是不是用了兜底帧率
            // 20261031 ZJH 期望帧率没给：退到 features 里的采集帧率
            if (dFps <= 0.0 && itRt != m_mapRuntime.end()) {
                const auto itFeat = itRt->second.spec.mapFeatures.constFind(QStringLiteral("AcquisitionFrameRate"));  // 20261031 ZJH 找采集帧率特征
                if (itFeat != itRt->second.spec.mapFeatures.constEnd()) dFps = itFeat.value().toDouble();             // 20261031 ZJH 有就用它
            }
            // 20260905 ZJH 设计 §5.4 措辞已改（本任务同步修订）：三者都取不到时不再让判据整体失效，
            // 兜底按 5 fps 计算（与 S2-a 给看门狗定的周期同源），并写一条 Info 日志说明用了兜底
            if (dFps <= 0.0) { dFps = 5.0; bFellBack = true; }
            // 20261031 ZJH 静默上限取 3 帧间隔与 3 秒中较大的
            sc.nSilenceLimitUs = static_cast<qint64>(std::max(3.0 * 1'000'000.0 / dFps, 3'000'000.0));
            if (bFellBack)  // 20261031 ZJH 用了兜底：记一条说明
                QZ_LOGI("Assembler", QStringLiteral("相机 %1 未配置帧率（expectedFps 与 features.AcquisitionFrameRate 均缺失），"
                                                     "掉线判据兜底按 5 fps 计算静默上限（与 S2-a 给看门狗定的周期同源）").arg(strCam));
        }
        sc.fnRestart = [this, strCam](QString* pErr) { return restartCamera(strCam, pErr); };  // 20261031 ZJH 重连函数：调本类的 restartCamera
        m_pSupervisor->add(sc);  // 20261031 ZJH 登记进监视器
    }
    // 20261031 ZJH 监视器状态回调（在监视线程上调）：落盘状态、点塔灯、转发给外部
    m_pSupervisor->setStateCallback([this](const QString& strCam, CameraLink state, int nAttempt, int nReconnects, const QString& strDetail) {
        // 20260905 ZJH 监视线程上调（CameraSupervisor::StateFn 的既定约定）：只做 setCameraState 落盘 + 转发给
        // 外部回调这两件轻量的事，不做重活——真正的界面更新/告警联动是 m_fnCameraLink 接收方（Task 3 AlarmBridge）自己的事
        setCameraState(strCam, state == CameraLink::Connected ? QStringLiteral("Connected") : QStringLiteral("Reconnecting"), nAttempt, nReconnects);
        // 20260929 ZJH M9 C6b：相机掉线 → 塔灯报警；重连成功撤掉（塔灯自带锁；重装配只在停机后，监视器那时已停）
        if (m_pTower) m_pTower->setAlarm(QStringLiteral("camera:") + strCam, state != CameraLink::Connected);
        // 20260905 ZJH 评审修复轮 1（I3）：m_fnCameraLink 可能与 setCameraLinkCallback() 并发被改写——
        // std::function 的拷贝/赋值不是原子操作，一个线程在读（这里）、另一个线程在写（setCameraLinkCallback），
        // 没有同步就是 UB。锁内拷一份出来，锁外再调：调用外部回调是不可控代码（AlarmBridge 可能做任意事），
        // 绝不能在持锁时调用它，否则它如果反过来调本类任何要 m_statsMutex 的函数就是自死锁
        CameraSupervisor::StateFn fnLink;
        { QMutexLocker lock(&m_statsMutex); fnLink = m_fnCameraLink; }  // 20261031 ZJH 锁内拷一份转发目标
        if (fnLink) fnLink(strCam, state, nAttempt, nReconnects, strDetail);  // 20261031 ZJH 锁外调外部回调
    });
    if (!m_pSupervisor->start()) {  // 20261031 ZJH 监视器线程没起来
        // 20260905 ZJH S2-b 终审修复波（C1 配套）：监视器线程没起来，往后不会再有任何一次 setCameraState() 调用——
        // 每台相机的 rt.strState 会永远停在 CameraRuntime 的缺省值 "Connected"，哪怕相机其实已经掉线，
        // collectStats() 现在只认 rt.strState（上面 C1 那条修复），界面会一直显示假的"正常"，操作员毫无
        // 察觉。这里显式把每台相机标成 "Offline"——RuntimeStats.h 类头注释里三选一状态之一，此前全代码库
        // 从无产出点，本次是它第一次真正被写入。锁 m_statsMutex：与 collectStats()/setCameraState() 的读写
        // 用同一把锁保护 CameraRuntime 的状态字段，见 .h 类注释
        QMutexLocker lock(&m_statsMutex);
        for (auto& kv : m_mapRuntime) kv.second.strState = QStringLiteral("Offline");  // 20261031 ZJH 全部相机标成离线
        // 20261031 ZJH 记错误：本次运行不会自动重连
        QZ_LOGE("Assembler", QStringLiteral("相机掉线监视器线程启动失败，本次运行不会自动重连；全部相机状态已标记 Offline"));
    }
}

// 20261031 ZJH 产线停机：先停，再把装配容器整个拆掉，回到从未装配过
void SolutionAssembler::releaseAll() {
    // 20261021 ZJH HC13-P2（设计 R2-5）：从「本装配器正在等」的局部循环里重入：什么都不做（外层那一次正在停，不能在它脚下拆容器）
    if (reenteredDuringWait()) {
        QZ_LOGE("Assembler", QStringLiteral("装配器正在停 / 装，重入的拆除被忽略"));   // 20261021 ZJH 留痕
        return;                       // 20261031 ZJH 外层正在停：不动
    }
    LifecycleScope lifecycle(this);   // 20261021 ZJH HC13-P2：生命周期动作中
    stopAll();           // 20261015 ZJH Q13a-T2 先停（拆工位钩子照跑：对位 / 装配工位先放手）
    // 20261015 ZJH Q13a 评审 A-M3：守 build 的不变式「析构上一代对象之前代次加一」——对位、设备运动钩子靠代次判断手里的指针还能不能用
    ++m_nBuildGeneration;
    resetContainers();   // 20261015 ZJH 再拆：相机、IO、运动设备、通道关掉，回到从未 build 过（之后只有 build 能回来）
}

// 20261031 ZJH 停线：拆工位钩子、停帧源与工位、停通道、塔灯转停机
void SolutionAssembler::stopAll() {
    // 20261021 ZJH HC13-P2（设计 R2-5）：从「本装配器正在等」的局部循环里重入的停：什么都不做——外层那一次正在停（或正在装、装完由它的调用方决定起不起）
    if (reenteredDuringWait()) {
        QZ_LOGE("Assembler", QStringLiteral("装配器正在停 / 装，重入的停止被忽略"));   // 20261021 ZJH 留痕
        return;                       // 20261031 ZJH 外层正在停：不动
    }
    LifecycleScope lifecycle(this);   // 20261021 ZJH HC13-P2：生命周期动作中（局部循环里来要统计的回上一份快照）
    // 20261005 ZJH BV 对位 P1-4A：最先调拆工位钩子——对位引擎在相机、工位停下之前中止挂起请求并放掉 StationRunner*，
    // 不让它在停机途中还往工位上膛、戳相机（停下之后工位对象可能随下一次 build 整批换掉）
    // 20261021 ZJH HC13-P2：钩子留在调用线程上（对位 / 装配工位引擎有界面线程定时器，亲和换不了；它们各自有截止）
    runBeforeTeardownHook();
    // 20261021 ZJH HC13-P2（设计 R2-4）：停节拍器 / 停监视器 / 停相机 / 停工位这一段是纯等待（最长：监视器在重连 10 s、每个卡住的工位 3 s），
    // 原来在界面线程上死等，窗口「未响应」、顶栏「停止中」画不出来。现在经 ResponsiveWait：界面模式放临时线程、界面线程局部循环里等；
    // 无头 / 用例照旧就地做。顺序与原来逐字相同（见 stopSourcesAndStations 里每段的原注释）
    foundation::ResponsiveWait::run([this] { stopSourcesAndStations(); });
    m_pSupervisor.reset();   // 20260905 ZJH 宿主一次性：下次 startAll() 成功会在 attachSupervisor() 里重新建一个。20261021 ZJH 销毁留在调用线程上
    // 20260913 ZJH M4-P4：通道**最后**停，与 startAll 里「通道先起」正好相反。
    // 反过来的话，一个还在跑最后一帧的工位会拿到已经停掉的通道，那一帧的结果发不出去却看不出原因。
    // 这与既有的「先停相机源、后停工位」是同一条依赖顺序的两端：帧源在消费者之前停，
    // 结果出口在消费者之后停。20261021 ZJH 留在调用线程上（通道对象有线程亲和）
    m_commPool.stopAll();
    if (m_pTower) m_pTower->setRunning(false);   // 20260929 ZJH M9 C6b：塔灯转停机（黄）
    m_bStarted = false;  // 20261031 ZJH 标记已停
}

// 20261031 ZJH 停帧源与工位的纯等待段：节拍器、监视器、相机、工位依次停
void SolutionAssembler::stopSourcesAndStations() {
    // 20260909 ZJH U1-e A（设计 §3.4）：先停内部节拍器，再停相机与工位。节拍器与相机同属"帧源"，遵循与
    // "先停源再停工位"完全一样的既有顺序（源停了才轮到消费者停，否则帧会继续往一条正在关的队列里灌）。
    // 放在整个函数最顶上、任何锁之外：节拍器不属于相机控制段（不碰 m_cameraCtrlMutex），也就不该被下面
    // 那把锁的 tryLock 超时路径连累——相机控制锁哪怕真的卡死，节拍器也必须停得下来。
    // 本函数是 stopAllLocked() 的唯一调用方，所以"先停节拍器"这条顺序对两条路径同时成立
    for (auto& kv : m_mapClocks) kv.second->stop();
    // 20260905 ZJH S2-b Task 2：死锁审计——停监视器必须在这里，在拿 m_cameraCtrlMutex 之前、在锁外。
    // 监视线程的 fnRestart 最终会调 restartCamera()，它要拿 m_cameraCtrlMutex；本函数往下要 join 监视线程
    // （m_pSupervisor->stop() 内部的 WorkerHost::stop() 会等巡检线程收尾，巡检线程可能正卡在 fnRestart 里）。
    // 如果本函数先拿 m_cameraCtrlMutex 再调 m_pSupervisor->stop()：本线程持锁等监视线程退出，监视线程卡在
    // fnRestart 里等同一把锁——两边互等，死锁。所以必须先在锁外把监视器停掉、等它的线程真正退出，
    // 此时它不可能再持有或再去申请 m_cameraCtrlMutex，本函数再往下拿锁停相机才是安全的。
    // 顺带避免了另一个问题：相机在下面被主动停止的过程中，监视器如果还在跑，会把这次正常关闭误判成掉线、
    // 抢着去重连——先停监视器，这个误判的窗口根本不存在
    // 20261021 ZJH HC13-P2：这里只停（join 巡检线程），对象的销毁挪到 stopAll 里、回到调用线程上做
    if (m_pSupervisor) m_pSupervisor->stop();
    // 20260905 ZJH S2-b 终审修复波（C2）：上面 m_pSupervisor->stop() 内部的 WorkerHost::stop() 若巡检线程正卡在
    // fnRestart()（慢重连，真机断网时 open() 可能阻塞数秒）里迟迟不返回，等到超时会把巡检线程强制终止——
    // 强杀发生在线程持有 m_cameraCtrlMutex 的期间，被杀的线程永远不会执行到 unlock，这把非递归 QMutex 就此
    // 永久上锁。原来这里用 QMutexLocker 无超时地等这把锁，遇到这种情况本函数（进而调用它的界面「停止」按钮/
    // 主线程）会永久卡死——用户唯一能做的是杀掉整个进程。改用 tryLock(3000)：3 秒内拿不到就放弃停相机这一步，
    // 只记一条 Fatal 日志说明「进程状态已不可信」（相机控制锁被卡死意味着 m_mapCameras 的相机对象随时可能处于
    // 半开状态，不宜继续信任），把决定权交给操作员（人工重启进程）。下面工位停止那段不占用这把锁，无论
    // 拿没拿到相机控制锁都必须照常执行——工位停下来不依赖相机是否已停，让它继续跑没有任何好处
    if (!m_cameraCtrlMutex.tryLock(3000)) {
        // 20261031 ZJH 控制锁拿不到：记致命日志，跳过停相机
        QZ_LOGF("Assembler", QStringLiteral("相机控制锁 3 秒内拿不到（监视线程可能已被强制终止且持锁），跳过停相机；进程状态已不可信，建议重启"));
    } else {  // 20261031 ZJH 拿到了控制锁
        stopAllLocked();  // 20261031 ZJH 停全部相机取流
        m_cameraCtrlMutex.unlock();  // 20261031 ZJH 放锁
    }
    // 20260903 ZJH 相机已停，工位停不属于"相机控制段"，不占 m_cameraCtrlMutex。
    // 20261021 ZJH HC13-P2（设计 R2-2）：先给全部工位喊停（不等），再逐个 stop（join）——各工位同时收手，总等待 ≈ 最慢的那一帧。
    // 原来逐个 stop：后面的工位要等前面的 join 完才收到停止，期间还在把自己队列里的帧一帧帧跑完（相机已停，队列里最多 capacity 帧）
    for (auto& pRunner : m_vecRunners) pRunner->requestStop();   // 20261021 ZJH 全部喊停
    for (auto& pRunner : m_vecRunners) pRunner->stop();          // 20261021 ZJH 逐个 join（中毒判定照旧逐个：3 s 没停下强杀、置毒）
}

// 20261031 ZJH 起一台相机的检测取流（加控制锁）
bool SolutionAssembler::startCamera(const QString& strCamera, QString* pErr) {
    QMutexLocker lock(&m_cameraCtrlMutex);  // 20261031 ZJH 整段在相机控制锁内
    return startCameraLocked(strCamera, pErr);  // 20261031 ZJH 交回起没起成
}

// 20261031 ZJH 停一台相机的取流（加控制锁）
void SolutionAssembler::stopCamera(const QString& strCamera) {
    QMutexLocker lock(&m_cameraCtrlMutex);  // 20261031 ZJH 整段在相机控制锁内
    stopCameraLocked(strCamera);            // 20261031 ZJH 停取流
}

// 20261031 ZJH 断线重连：停流、关、按原参数重开，再按预览或检测接回
bool SolutionAssembler::restartCamera(const QString& strCamera, QString* pErr) {
    QMutexLocker lock(&m_cameraCtrlMutex);  // 20261031 ZJH 整段在相机控制锁内
    const auto it = m_mapCameras.find(strCamera);  // 20261031 ZJH 按名找相机
    if (it == m_mapCameras.end()) {                // 20261031 ZJH 相机不在
        if (pErr) *pErr = cameraNotFound(strCamera);  // 20261031 ZJH 点名相机不存在
        return false;  // 20261031 ZJH 交回失败
    }
    ICamera* pCam = it->second.get();                 // 20261031 ZJH 要重连的相机
    // 20260905 ZJH spec/bIsSim 只在 build() 写一次、此后终身只读（见 CameraRuntime 类注释），这里不需要
    // m_statsMutex；决定 open() 的参数：Sim 传相机名、插件传序列号——与 build() 里两条分支各自 open() 的
    // 参数完全一致（Sim 分支 pCam->open(strCam,...)；插件分支 pCam->open(spec.strSerial,...)，见 build() 实现）
    const auto itRt = m_mapRuntime.find(strCamera);
    // itRt 理论上总能找到：build() 与 m_mapCameras 同步写入 m_mapRuntime，见 build() 里 m_mapRuntime[strCam] = ... 那行；
    // 查不到时退化按插件相机处理但序列号给空——open() 自然会因为序列号不对而失败并报错，不会崩
    const bool bIsSim = itRt != m_mapRuntime.end() && itRt->second.bIsSim;
    // 20261031 ZJH 重开的参数：模拟相机传相机名，插件相机传序列号
    const QString strOpenArg = bIsSim ? strCamera : (itRt != m_mapRuntime.end() ? itRt->second.spec.strSerial : QString());

    pCam->stopGrab();   // 20260905 ZJH brief 步骤①②分开写：close() 内部本就会先调 stopGrab（幂等），这里显式调一次让"先停流"的意图在读代码时一眼可见
    pCam->close();      // 20261031 ZJH 关相机
    QString strOpenErr;                 // 20261031 ZJH 打不开的原因
    if (!pCam->open(strOpenArg, &strOpenErr)) {  // 20261031 ZJH 重开
        if (pErr) *pErr = strOpenErr;   // 20260905 ZJH open 失败原样带出错误，不额外加前缀
        return false;                   // 20261031 ZJH 交回失败
    }
    // 20260929 ZJH M9 C4：这台在预览就照样接预览——原来一律接回检测回调，预览会无声中断（界面还停在预览、却再也收不到帧）
    if (m_mapPreview.count(strCamera) > 0) return startPreviewLocked(strCamera, pErr);
    return startCameraLocked(strCamera, pErr);  // 20261031 ZJH 不在预览：按工位触发接回检测
}

// 20261031 ZJH 汇总一份运行统计：相机、队列、工位、节拍器、看门狗与相机到工位的对照
RuntimeStats SolutionAssembler::collectStats() {
    // 20260905 ZJH 任意线程可调、绝不取 m_cameraCtrlMutex——重连（restartCamera）可能耗时到秒级，统计读锁着
    // 相机控制锁等它就是本任务要避免的"统计被重连卡住"。m_mapCameras/m_vecRunners/m_mapFanout/m_mapRuntime
    // 四个容器的结构只在 build() 时改变，调用规则要求 build() 与本函数不并发（同 stationNames()/camera() 等
    // 既有只读函数的既定假设），所以遍历它们的结构不需要另外加锁；需要锁的只是 CameraRuntime 里会被监视器
    // （setCameraState）并发改写的状态字段和 fps 滑窗，见下面 m_statsMutex 临界区
    // 20260905 ZJH 折叠 S2-b Task 1 评审 minor ①（S2-b 终审修复波 M8 改写措辞）：本函数不与自身并发调用——但调用点
    // 不止一个："唯一调用方"这个说法不准确，实际有界面定时器（StatsPanel 轮询）、链路回调槽
    // （运行画面窗口类 onCameraLinkChanged 现问一次 provider）、soak 循环三处都会调。三者从不会真的同时进来：
    // 界面定时器与链路回调槽同在主线程的 Qt 事件循环里排队执行，从不并发；soak 循环是无头模式（quartz.exe
    // --headless）下唯一的控制线程，无头进程根本没有 StatsPanel/运行画面窗口，与前两者不会共存于同一进程。
    // 只在一条线程上串行调用（界面定时器 / 链路回调槽 / soak 循环都在主线程或无头控制线程）——这才是本函数
    // 真正依赖的前提。fps 滑窗的采样点在 m_statsMutex 外取值（nNowUs/nFramesNow 在进临界区之前就已经算好）、
    // push 在锁内——这个顺序假定只有一个调用者，两个并发调用方各自算一次采样点、再各自 push，push 的先后顺序
    // 未必等于取值的先后顺序，会让滑窗里的点乱序（新点在旧点前面），dFps 算出负值
    // 20261021 ZJH HC13-P2（设计 R2-5）：生命周期动作（停线 / 装配）进行中——界面模式下那段等待在临时线程上、界面线程在局部循环里，
    // 运行画面的统计定时器照常响。此刻不碰正在停 / 正在开的相机与工位（容器正在建 / 对象正在收尾），回上一份快照
    if (m_nLifecycleDepth.load() > 0) {
        QMutexLocker lockLast(&m_lastStatsMutex);   // 20261021 ZJH 护快照
        return m_lastStats;                          // 20261021 ZJH 上一份（从没统计过 = 空）
    }
    RuntimeStats out;  // 20261031 ZJH 要交回的统计
    const qint64 nNowUs = foundation::nowUs();       // 20261031 ZJH 这一拍的采样时刻
    out.nCollectedUs = nNowUs;                       // 20261031 ZJH 记下采样时刻
    // 20260913 ZJH HC1-T3：每次统计顺手采一次进程内存。一次系统调用、微秒级，与下面遍历相机/队列
    // 同一节奏；采不到时 bValid 为假，消费者按「这一拍没有内存数」处理，不要拿 0 当真值画图
    out.memory = foundation::procMemory();

    // 20261031 ZJH 逐台相机
    for (auto& kv : m_mapCameras) {
        const QString& strCam = kv.first;  // 20261031 ZJH 相机名
        ICamera* pRaw = kv.second.get();   // 20261031 ZJH 相机对象
        CameraStats cs;                    // 20261031 ZJH 这台相机的统计
        cs.strName = strCam;               // 20261031 ZJH 相机名

        const auto itRt = m_mapRuntime.find(strCam);   // 理论上总能找到，见 build() 里的写入注释
        if (itRt != m_mapRuntime.end()) {              // 20261031 ZJH 有运行期记录才填品牌与序列号
            cs.strBrand  = itRt->second.spec.strBrand;  // 20261031 ZJH 品牌
            cs.strSerial = itRt->second.spec.strSerial;  // 20261031 ZJH 序列号
        }

        SimCamera* pSim = dynamic_cast<SimCamera*>(pRaw);  // 20261031 ZJH 是不是模拟相机
        CameraRunCounters rc;   // 20260929 ZJH M9 C5：插件相机与通用 GenICam 相机都走接口（原来 dynamic_cast 取 PluginCamera::stats）
        quint64 nFramesNow = 0;  // 20261031 ZJH 这一拍的累计帧数（算帧率用）
        if (pSim) {              // 20261031 ZJH 模拟相机：直接问它
            cs.strBrand = QStringLiteral("Sim");  // 20261031 ZJH 品牌固定写「Sim」
            cs.strModel = QStringLiteral("SimCamera");  // 20261031 ZJH 型号固定写「SimCamera」
            nFramesNow  = pSim->framesProduced();       // 20261031 ZJH 累计出帧数
            cs.nFrames  = nFramesNow;                   // 20261031 ZJH 累计帧
            cs.pool     = pSim->poolStats();            // 20261031 ZJH 池统计
        } else if (pRaw->runCounters(&rc)) {            // 20261031 ZJH 插件或通用相机：问运行计数
            nFramesNow      = rc.nFrames;               // 20261031 ZJH 累计帧
            cs.nFrames      = rc.nFrames;               // 20261031 ZJH 累计帧
            cs.nLostPacket  = rc.nLostPacket;           // 20261031 ZJH 累计丢包
            cs.nPoolStarved = rc.nPoolStarved;          // 20261031 ZJH 池借不到的次数
            cs.nSpscDropped = rc.nSpscDropped;          // 20261031 ZJH 采集队列满丢的帧
            if (const auto pPool = pRaw->pool()) cs.pool = pPool->stats();   // 20260905 ZJH pool() 是 ICamera 接口本身的虚函数，不必再 dynamic_cast
            // 20260905 ZJH 折叠 S2-b Task 1 评审 minor ②：build() 里 getFeature("Model") 填的型号，失败则留空
            if (itRt != m_mapRuntime.end()) cs.strModel = itRt->second.strModel;
        }
        // 20260905 ZJH S2-b 终审修复波（C1）：原来这里有一行 `pPlugin && !pPlugin->isConnected()`——collectStats()
        // 任意线程可调（本函数类头注释），isConnected() 转发到插件句柄（PluginCamera::isConnected() 直接问
        // vtable），与监视线程 restartCamera() 里的 close()/open()（同一句柄）并发，是双线程同时摸同一个 SDK
        // 实例——PluginCamera.h 类头线程契约明文只许控制线程串行调 open/close/…，在非控制线程上问 isConnected()
        // 就是违反契约，真机 SDK 没有承诺这种交叠安全，可能撞用后释放/未定义行为；假插件用 std::atomic<bool>
        // 存 bConnected，天然线程安全，把这个坑整个掩盖掉了，用例测不出来。修法：strState 只认监视器通过
        // setCameraState 落盘的 rt.strState——它是巡检线程一条线程串行产生的，是"这台相机现在什么状态"唯一
        // 该问的人，不该在 collectStats() 里再另开一条问 isConnected() 的近路。副作用：Sim 相机与"从未被监视过"
        // 的相机的 rt.strState 缺省就是 "Connected"（CameraRuntime 定义），不受影响；attachSupervisor() 若
        // start() 失败会把每台相机的 rt.strState 显式置 "Offline"（见该函数实现），避免这种情况下无人写过
        // strState 却仍显示假的 "Connected"——同时解决 I1（无帧判据掉线时 StatsPanel/RailBar 与这里此前一直
        // 不一致，界面看起来仍是"正常"）

        // 20260905 ZJH 状态三字段（strState/nAttempt/nReconnects）由监视器通过 setCameraState 在另一条线程写，
        // 与本函数的读、以及本函数对 fps 滑窗的写，一起护在 m_statsMutex 下——临界区只做纯内存的表操作，
        // 不调用任何相机/IO，持锁时间是几次 vector 操作，微秒级，不会顶到相机控制的慢路径
        if (itRt != m_mapRuntime.end()) {
            QMutexLocker lock(&m_statsMutex);  // 20261031 ZJH 护状态字段与帧率滑窗
            CameraRuntime& rt = itRt->second;  // 20261031 ZJH 这台相机的运行期记录
            cs.nAttempt    = rt.nAttempt;      // 20261031 ZJH 本轮重连第几次
            cs.nReconnects = rt.nReconnects;   // 20261031 ZJH 累计重连次数
            // strState：监视器写的状态是唯一真相（见上面 C1 修复注释）——不再现查 isConnected()
            cs.strState = rt.strState;

            // 20260905 ZJH fps 滑窗：本次采样点先入窗，再清掉 10 秒以外的旧点，最后用剩下窗口里最早与最新两点算速率；
            // 只有一个点（刚 push 完还没来得及被清掉的第一次采样）时 size()<2，dFps 保持默认值 0.0（brief 原话）
            rt.vecFpsWindow.push_back({nNowUs, nFramesNow});
            // 20261031 ZJH 清掉窗口（10 秒）以外的旧点
            while (!rt.vecFpsWindow.isEmpty() && nNowUs - rt.vecFpsWindow.front().first > kFpsWindowUs)
                rt.vecFpsWindow.removeFirst();
            if (rt.vecFpsWindow.size() >= 2) {  // 20261031 ZJH 至少两个点才算帧率
                const auto& oldest = rt.vecFpsWindow.front();  // 20261031 ZJH 窗口里最早的点
                const auto& newest = rt.vecFpsWindow.back();   // 20261031 ZJH 窗口里最新的点
                const qint64 nDtUs = newest.first - oldest.first;  // 20261031 ZJH 两点的时间差（微秒）
                // 20261031 ZJH 时间差为正且帧数没倒退才算
                if (nDtUs > 0 && newest.second >= oldest.second)
                    cs.dFps = static_cast<double>(newest.second - oldest.second) / (static_cast<double>(nDtUs) / 1'000'000.0);
            }
        }
        out.cameras.push_back(cs);  // 20261031 ZJH 收进统计
    }

    // 20261031 ZJH 逐个工位：队列统计与工位统计
    for (const auto& pRunner : m_vecRunners) {
        out.queues.push_back({pRunner->def().strName, pRunner->queue().stats()});  // 20261031 ZJH 工位队列统计
        out.stations.push_back({pRunner->def().strName, pRunner->stats()});        // 20261031 ZJH 工位运行统计
    }

    // 20260909 ZJH U1-e A（设计 §3.4）：文件/文件夹来源工位的节拍器出帧数。m_mapClocks 的结构只在 build() 时
    // 改变（同上面几张表的既定假设，见本函数开头的注释），遍历它不需要加锁；framesProduced() 本身是原子读，
    // 与节拍线程并发安全。相机来源的工位不在这张表里，那一栏就是空的——不是"0 帧"，是"这个工位没有节拍器"
    for (const auto& kv : m_mapClocks) out.clocks.push_back({kv.first, kv.second->framesProduced()});

    out.workers = foundation::Watchdog::instance().snapshot();  // 20261031 ZJH 看门狗看到的各条线程

    // 20261031 ZJH 相机到消费它的工位名
    for (const auto& kv : m_mapFanout) {
        QStringList lst;  // 20261031 ZJH 这台相机的消费工位名
        for (const FanoutTarget& target : kv.second) lst << target.pRunner->def().strName;  // 20261031 ZJH 逐个扇出目标取工位名
        out.cameraStations.insert(kv.first, lst);  // 20261031 ZJH 记进对照表
    }

    {
        QMutexLocker lockLast(&m_lastStatsMutex);   // 20261021 ZJH HC13-P2：留一份，生命周期动作中回它
        m_lastStats = out;  // 20261031 ZJH 留一份快照
    }
    return out;             // 20261031 ZJH 交回统计
}

// 20261031 ZJH 监视器回调写一台相机的链路状态
void SolutionAssembler::setCameraState(const QString& strCamera, const QString& strState, int nAttempt, int nReconnects) {
    // 20260905 ZJH S2-b Task 2 的监视器回调写；只改三个状态字段，护 m_statsMutex（与相机控制锁分开，见 .h 类注释与 collectStats() 实现）
    QMutexLocker lock(&m_statsMutex);
    const auto it = m_mapRuntime.find(strCamera);  // 20261031 ZJH 按名找运行期记录
    if (it == m_mapRuntime.end()) return;   // 相机名不存在：静默忽略，不该让监视器线程因为查不到就崩
    it->second.strState    = strState;      // 20261031 ZJH 链路状态
    it->second.nAttempt    = nAttempt;      // 20261031 ZJH 本轮重连第几次
    it->second.nReconnects = nReconnects;   // 20261031 ZJH 累计重连次数
}

// 20261031 ZJH 设置相机链路变化的转发目标
void SolutionAssembler::setCameraLinkCallback(CameraSupervisor::StateFn fn) {
    // 20260905 ZJH 评审修复轮 1（I3）：可以在任意时刻调用，不要求与监视线程不并发——与 attachSupervisor() 里
    // 转发点用同一把 m_statsMutex（这把锁本来就是护"会被监视线程碰的状态"，这个回调成员正是这一类）
    QMutexLocker lock(&m_statsMutex);
    m_fnCameraLink = std::move(fn);  // 20261031 ZJH 换上新的转发目标
}

// 20261031 ZJH 多帧采集的一步：控制锁里改相机参数，再设光源，在工位线程上调
bool SolutionAssembler::applyCaptureStep(const QString& strCamera, const CaptureStep& step, QString* pErr) {
    {
        QMutexLocker lock(&m_cameraCtrlMutex);   // 与在线改参、重连同一把控制锁
        const auto it = m_mapCameras.find(strCamera);  // 20261031 ZJH 按名找相机
        if (it == m_mapCameras.end()) { if (pErr) *pErr = cameraNotFound(strCamera); return false; }  // 20261031 ZJH 相机不在：点名并交回失败
        // 20261031 ZJH 逐个参数写到相机
        for (auto f = step.mapFeatures.constBegin(); f != step.mapFeatures.constEnd(); ++f) {
            // 只写相机、不 rememberFeature：断线重连照方案值重放，不留最后一步的值
            if (!it->second->setFeature(f.key(), f.value(), pErr)) return false;
        }
    }
    // 20261031 ZJH 逐个光源通道：键是「设备:通道」
    for (auto l = step.mapLights.constBegin(); l != step.mapLights.constEnd(); ++l) {
        const qsizetype nColon = l.key().lastIndexOf(QLatin1Char(':'));   // 20260930 ZJH 合 main：与 QString 下标同型
        IoDevice* pLight = ioDevice(l.key().left(nColon));   // 装配期已查过在不在
        if (!pLight) { if (pErr) *pErr = QStringLiteral("光源设备 %1 没装配").arg(l.key().left(nColon)); return false; }   // 20260930 ZJH P6f：只进日志（StationRunner 的 QZ_LOGW）（i18n: skip）
        if (!pLight->setLight(l.key().mid(nColon + 1).toInt(), l.value(), pErr)) return false;                      // 20261031 ZJH 通道号取冒号之后的部分，设亮度失败就交回失败
    }
    return true;  // 20261031 ZJH 这一步做完
}

// 20261031 ZJH 手动停止锁存：置位或清除，装配着的那台当场生效
void SolutionAssembler::setMotionHeld(const QString& strName, bool bHeld) {
    if (bHeld) m_setMotionHeld.insert(strName);   // 20261014 ZJH 记下（重装后照样锁着）
    else m_setMotionHeld.remove(strName);         // 20261014 ZJH 放开
    if (MotionDevice* pDev = motionDevice(strName)) pDev->setHeld(bHeld);   // 20261014 ZJH 装配着的那台当场生效
}

// 20261031 ZJH 按名取运动设备
vision::MotionDevice* SolutionAssembler::motionDevice(const QString& strName) {
    const auto it = m_mapMotion.find(strName);                         // 20261014 ZJH Q11b-T2 按名字找
    return it == m_mapMotion.end() ? nullptr : it->second.get();        // 20261014 ZJH 没有 = 空
}

// 20261031 ZJH 关全部运动设备
void SolutionAssembler::closeMotionDevices() {
    for (auto& kv : m_mapMotion) kv.second->close();   // 20261014 ZJH Q11b-T2 插件 close 先中止全部轴（MotionAbi.h 约定）
}

// 20261031 ZJH 按方案 motion 段逐台开运动设备，同一台控制器只许一项
bool SolutionAssembler::buildMotionDevices(const Solution& solution, QString* pErr) {
    const QJsonObject devs = solution.motion.value(QStringLiteral("devices")).toObject();   // 20261014 ZJH Q11b-T2 方案里的运动设备
    QMap<QString, QString> mapController;   // 20261014 ZJH 评审 A-I2「品牌\n去空白的设备名」→ 先配它的设备名（同一台控制器只许一项）
    for (auto it = devs.constBegin(); it != devs.constEnd(); ++it) {   // 20261014 ZJH 逐台开
        const QJsonObject d = it.value().toObject();                                 // 20261014 ZJH 这一台的设置
        const QString strBrand = d.value(QStringLiteral("brand")).toString();       // 20261014 ZJH 品牌
        const QString strDevice = d.value(QStringLiteral("device")).toString();     // 20261014 ZJH 插件里的设备名
        // 20261014 ZJH 评审 A-M1：设备名首尾带空白（或为空）拒——装配工位、设备窗口都按原名找，独占核对按去空白比，口径会错开
        if (it.key().isEmpty() || it.key() != it.key().trimmed()) {
            if (pErr) {  // 20261031 ZJH 调用方要原因才写
                // 20261031 ZJH 点名设备名，提示改成不带空白的名字
                *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "运动设备名「%1」为空或首尾带空白：改成不带空白的名字（装配工位的 motion.device 跟着改）").arg(it.key());
            }
            return false;  // 20261031 ZJH 交回失败
        }
        // 20261014 ZJH 评审 A-I2：同一台控制器（品牌 + 设备名）只许配一项——配两项时按设备名独占、点动借中枢、停止中止动作全都失效。
        // 同一台控制器的不同写法（IP 与 IP:端口）认不出，只能尽力查
        const QString strCtrlKey = strBrand + QLatin1Char('\n') + strDevice.trimmed();   // 20261014 ZJH 控制器的键
        if (mapController.contains(strCtrlKey)) {  // 20261031 ZJH 同一台控制器已经配过
            if (pErr) {  // 20261031 ZJH 调用方要原因才写
                // 20261031 ZJH 点名两项与控制器
                *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "运动设备「%1」与「%2」是同一台控制器（品牌 %3、设备 %4）：一台控制器只配一项，各装配工位用 motion.axisMap 分轴")
                            .arg(mapController.value(strCtrlKey), it.key(), strBrand, strDevice);
            }
            return false;       // 20261031 ZJH 交回失败
        }
        mapController.insert(strCtrlKey, it.key());   // 20261014 ZJH 登记
        if (!m_pMotionHost) {   // 20261014 ZJH 组合根没注入宿主
            if (pErr) {         // 20261031 ZJH 调用方要原因才写
                // 20261031 ZJH 点名设备与品牌
                *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "运动设备 %1（品牌 %2）需要运动插件，但未加载运动插件宿主").arg(it.key(), strBrand);
            }
            return false;       // 20261031 ZJH 交回失败
        }
        const QuartzMotionVTable* pVt = m_pMotionHost->vtableOf(strBrand);   // 20261014 ZJH 这个品牌的函数表
        if (!pVt) {   // 20261014 ZJH 没有这个品牌的插件：列出已加载的
            if (pErr) {  // 20261031 ZJH 调用方要原因才写
                // 20261031 ZJH 点名品牌与设备，列出已加载的品牌
                *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "找不到品牌 %1 的运动插件（运动设备 %2），已加载的品牌：%3")
                            .arg(strBrand, it.key(), m_pMotionHost->brands().join(QStringLiteral(", ")));
            }
            return false;  // 20261031 ZJH 交回失败
        }
        auto pDev = std::make_unique<MotionDevice>(pVt, it.key());   // 20261014 ZJH 包一层
        QString strErr;                                               // 20261014 ZJH 打不开的原因
        if (!pDev->open(strDevice, &strErr)) {                        // 20261031 ZJH 打不开
            if (pErr) *pErr = strErr;   // 20261014 ZJH 原因自带设备名
            return false;               // 20261031 ZJH 交回失败
        }
        if (m_setMotionHeld.contains(it.key())) pDev->setHeld(true);   // 20261014 ZJH 评审 A-S2：重装前被手动停止锁着的，重装后照样锁着
        m_mapMotion[it.key()] = std::move(pDev);   // 20261014 ZJH 登记
    }
    return true;   // 20261014 ZJH 全部开好
}

// 20261031 ZJH 按名取 IO 设备
vision::IoDevice* SolutionAssembler::ioDevice(const QString& strName) {
    const auto it = m_mapIo.find(strName);  // 20261031 ZJH 按名找
    return it == m_mapIo.end() ? nullptr : it->second.get();  // 20261031 ZJH 没有交回空
}

// 20260929 ZJH M9 C6b：外部报警来源记在装配器里——换型 / 重装配会重建塔灯，新塔灯建好时照这份重新点上（不然要等下一次报警变化才变红）
void SolutionAssembler::setTowerAlarm(const QString& strSource, bool bOn) {
    if (bOn) m_setTowerAlarms.insert(strSource);  // 20261031 ZJH 报警：记下来源
    else m_setTowerAlarms.remove(strSource);      // 20261031 ZJH 解除：去掉来源
    if (m_pTower) m_pTower->setAlarm(strSource, bOn);  // 20261031 ZJH 有塔灯就当场点亮或熄灭
}

// 20261031 ZJH 关全部 IO 设备：先摘沿处理器再关
void SolutionAssembler::closeIoDevices() {
    // 20261031 ZJH 逐台
    for (auto& kv : m_mapIo) {
        kv.second->setEdgeHandler(nullptr);  // 20261031 ZJH 摘沿处理器
        kv.second->close();   // 关会等插件回调线程退出（IoAbi.h 约定）：之后不会再有输入沿进来
    }
}

// 20261031 ZJH 按方案 io 段逐台开 IO 设备，再按 io.tower 建塔灯
bool SolutionAssembler::buildIoDevices(const Solution& solution, QString* pErr) {
    const QJsonObject devs = solution.io.value(QStringLiteral("devices")).toObject();  // 20261031 ZJH 方案里的 IO 设备
    // 20261031 ZJH 逐台开
    for (auto it = devs.constBegin(); it != devs.constEnd(); ++it) {
        const QJsonObject d = it.value().toObject();  // 20261031 ZJH 这一台的设置
        const QString strBrand = d.value(QStringLiteral("brand")).toString();          // 20261031 ZJH 品牌
        const QString strDevice = d.value(QStringLiteral("device")).toString();        // 20261031 ZJH 插件里的设备名
        if (!m_pIoHost) {  // 20261031 ZJH 组合根没注入 IO 插件宿主
            // 20261031 ZJH 点名设备与品牌
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "IO 设备 %1（品牌 %2）需要 IO 插件，但未加载 IO 插件宿主").arg(it.key(), strBrand);
            return false;  // 20261031 ZJH 交回失败
        }
        const QuartzIoVTable* pVt = m_pIoHost->vtableOf(strBrand);  // 20261031 ZJH 这个品牌的函数表
        if (!pVt) {        // 20261031 ZJH 没有这个品牌的插件
            // 20261031 ZJH 点名品牌与设备，列出已加载的品牌
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "找不到品牌 %1 的 IO 插件（IO 设备 %2），已加载的品牌：%3").arg(strBrand, it.key(), m_pIoHost->brands().join(QStringLiteral(", ")));
            return false;  // 20261031 ZJH 交回失败
        }
        auto pDev = std::make_unique<IoDevice>(pVt, it.key());  // 20261031 ZJH 包一层 IO 设备
        QString strErr;    // 20261031 ZJH 打不开的原因
        if (!pDev->open(strDevice, &strErr)) { if (pErr) *pErr = strErr; return false; }  // 20261031 ZJH 打不开：原因交给调用方
        m_mapIo[it.key()] = std::move(pDev);                    // 20261031 ZJH 登记
    }
    TowerLightConfig tower;  // 20261031 ZJH 塔灯配置
    QString strTowerErr;     // 20261031 ZJH 塔灯配置的错误原因
    // 20261031 ZJH 解析 io.tower 段
    if (!TowerLightConfig::fromJson(solution.io.value(QStringLiteral("tower")).toObject(), &tower, &strTowerErr)) {
        // 20261031 ZJH 点名塔灯配置的错误
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "方案 io.tower 有误：%1").arg(strTowerErr);
        return false;        // 20261031 ZJH 交回失败
    }
    if (tower.strDevice.isEmpty()) return true;   // 没配塔灯
    IoDevice* pDev = ioDevice(tower.strDevice);   // 20261031 ZJH 塔灯接的 IO 设备
    if (!pDev) {  // 20261031 ZJH 没装配
        // 20261031 ZJH 点名设备
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "塔灯指的 IO 设备 %1 没装配（方案 io.devices 里没有）").arg(tower.strDevice);
        return false;  // 20261031 ZJH 交回失败
    }
    // 20261031 ZJH 四路输出逐个核路数
    for (const int nLine : {tower.nGreen, tower.nYellow, tower.nRed, tower.nBuzzer}) {
        if (nLine >= pDev->outputCount()) {  // 20261031 ZJH 超出设备的输出路数
            // 20261031 ZJH 点名超出的线号与设备路数
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "塔灯输出 %1 超出 IO 设备 %2 的输出路数 %3").arg(nLine).arg(tower.strDevice).arg(pDev->outputCount());
            return false;                    // 20261031 ZJH 交回失败
        }
    }
    m_pTower = std::make_unique<TowerLight>(pDev, tower);   // 一建好就点成「停机」
    for (const QString& strSource : m_setTowerAlarms) m_pTower->setAlarm(strSource, true);   // 重建前就在的外部报警
    return true;  // 20261031 ZJH IO 设备与塔灯都建好
}

// 20261031 ZJH IO 输入沿回调：把沿转成等这一路沿的工位的软触发
void SolutionAssembler::onIoEdge(const QString& strDevice, int nLine, bool bRising) {
    // 插件线程上调。表在 build() 写好、之后只读；重装配 / 析构都先关设备（等回调线程退出）再清表
    const auto it = m_mapIoTriggers.find(qMakePair(strDevice, nLine));
    if (it == m_mapIoTriggers.end()) return;  // 20261031 ZJH 没有工位等这一路
    // 20261031 ZJH 逐个等这一路的工位
    for (const IoTrigger& t : it->second) {
        if (t.bRising != bRising) continue;   // 20261021 ZJH 不是它等的沿
        // 没在跑、还在等上一帧的工位自己拒（返回假）。
        // 20261021 ZJH HC13-P3（评审 B-I4）：在跑却拒了 = 来料比检测快、这一件没拍——原来无声无息，现在记一条漏检（工位开了漏检时；没开什么都不做）
        if (!t.pRunner->softTrigger(0) && t.pRunner->isRunning()) t.pRunner->noteTriggerRejected(0);
    }
}

// 20261031 ZJH 给一个工位包发布回调：先落盘、再打结果脉冲、最后交原回调
vision::RecordPublisher SolutionAssembler::wrapPublisher(const StationDef& def, RecordPublisher fn) {
    IRunPersist* pPersist = m_pPersist;  // 20261031 ZJH 落盘出口（可空）
    // 20261031 ZJH 结果信号的 IO 设备（没配为空）
    IoDevice* pOut = def.strOutputDevice.isEmpty() ? nullptr : ioDevice(def.strOutputDevice);
    if (!pPersist && !pOut) return fn;   // 两样都没有：原样交出去
    const int nOk = def.nOkLine;         // 20261031 ZJH OK 信号输出线
    const int nNg = def.nNgLine;         // 20261031 ZJH NG 信号输出线
    const int nPulseMs = def.nOutputPulseMs;  // 20261031 ZJH 结果脉冲宽度（毫秒）
    const QString strStation = def.strName;   // 20261031 ZJH 工位名（日志用）
    // 20261031 ZJH 包出来的发布回调，全部按值捕获
    return [pPersist, pOut, nOk, nNg, nPulseMs, strStation, fn](const RunRecord& rec) {
        if (pPersist) {   // 先交落盘出口（工位线程上只入队，微秒级）；HException 不是 std::exception，catch(...) 兜住
            try { pPersist->onRecord(rec); }  // 20261031 ZJH 交落盘出口入队
            catch (...) { QZ_LOGE("Assembler", QStringLiteral("落盘出口处理 %1 的记录时抛异常").arg(rec.strStation)); }  // 20261031 ZJH 兜住任何异常，只记错误日志
        }
        if (pOut) {       // 结果信号：OK / NG 各打各的脉冲（超时记录没有帧，判 NG）。插件的脉冲不阻塞；打不出只告警，不拖住记录
            const int nLine = rec.bOk ? nOk : nNg;  // 20261031 ZJH OK 打 OK 线，否则打 NG 线
            QString strErr;  // 20261031 ZJH 打不出的原因
            // 20261031 ZJH 配了线才打，打不出只告警
            if (nLine >= 0 && !pOut->pulseOutput(nLine, nPulseMs, &strErr))
                QZ_LOGW("Assembler", QStringLiteral("工位 %1 结果信号没打出去：%2").arg(strStation, strErr));
        }
        if (fn) fn(rec);  // 20261031 ZJH 最后交原回调
    };
}

// 20261031 ZJH 设置发布回调：按工位各包一层再交给运行器
void SolutionAssembler::setPublisher(RecordPublisher fn) {
    // 20260927 ZJH ① 结果落库：注入了落盘出口就包一层——先交出口（工位线程上只入队，微秒级），再交原回调（界面桥 / 主从）。
    // 出口那一步用 catch(...) 兜住：HException 不是 std::exception，漏过去的话 StationRunner::publish 的兜底会把后面的界面回调一起吞掉，
    // 运行画面就少一帧。放在这里而不是三个组合根各包一遍——GUI、无头两条路一次盖住，宿主不注入就等于没包
    // 20260929 ZJH M9 C6b：改成按工位各包一层（结果信号是工位级配置）：先落盘、再打结果脉冲、最后交原回调，见 wrapPublisher
    for (auto& pRunner : m_vecRunners) pRunner->setPublisher(wrapPublisher(pRunner->def(), fn));
}

// 20261031 ZJH 本地工位名清单
QStringList SolutionAssembler::stationNames() const {
    QStringList lst;  // 20261031 ZJH 要交回的清单
    for (const auto& pRunner : m_vecRunners) lst << pRunner->def().strName;  // 20261031 ZJH 逐个运行器取工位名
    return lst;       // 20261031 ZJH 交回清单
}

// 20261031 ZJH 按名取工位运行器
StationRunner* SolutionAssembler::runner(const QString& strStation) {
    for (auto& pRunner : m_vecRunners) if (pRunner->def().strName == strStation) return pRunner.get();  // 20261031 ZJH 线性找，找到就交回
    return nullptr;  // 20261031 ZJH 没有交回空
}

// 20261031 ZJH 按名取相机
ICamera* SolutionAssembler::camera(const QString& strCamera) {
    const auto it = m_mapCameras.find(strCamera);  // 20261031 ZJH 按名找
    return it == m_mapCameras.end() ? nullptr : it->second.get();  // 20261031 ZJH 没有交回空
}

}

namespace quartz::app {
// 20260929 ZJH M9 C4（裁定 M9-f）：结构参数 = 改负载大小或成像区域的（像素格式、ROI、合并 / 抽样）。池只建一次，这些要存方案后重建相机对象
bool SolutionAssembler::isStructuralFeature(const QString& strKey) {
    return vision::isStructuralFeature(strKey);   // 20260929 ZJH M9 C4b：唯一出处挪到相机模块（CameraSpec.h），设备窗口也用它
}

// 20260929 ZJH M9 C4：触发三键归工位触发配置（startCameraLocked 按工位统一下发），不许在线直写——写了也会在下次起流时被工位配置覆盖
bool SolutionAssembler::isTriggerFeature(const QString& strKey) {
    // 20260929 ZJH M9 C4：触发延时也归工位（startCameraLocked 按工位配置下发），不在相机参数里另写一份
    return vision::isTriggerFeature(strKey);   // 20260929 ZJH M9 C4b：唯一出处挪到相机模块（CameraSpec.h）
}

// 20261031 ZJH 在线改一台相机的即时参数：拒触发键与结构键，写成功后记进两份副本
bool SolutionAssembler::setCameraFeature(const QString& strCamera, const QString& strKey, const QString& strValue, QString* pErr) {
    if (isTriggerFeature(strKey)) {  // 20261031 ZJH 触发键
        // 20261031 ZJH 说明触发参数归工位管
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "「%1」是触发参数，归工位的触发配置管（设备窗口「工位」页），这里不直写").arg(strKey);
        return false;                // 20261031 ZJH 交回失败
    }
    if (isStructuralFeature(strKey)) {  // 20261031 ZJH 结构键
        // 20261031 ZJH 说明要存方案重建相机
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "「%1」是结构参数（改负载大小或成像区域），要保存到方案后重建相机才能生效").arg(strKey);
        return false;                        // 20261031 ZJH 交回失败
    }
    QMutexLocker lock(&m_cameraCtrlMutex);   // 与断线重连（restartCamera）、起停互斥：ICamera 的控制调用必须串行
    const auto it = m_mapCameras.find(strCamera);  // 20261031 ZJH 按名找相机
    if (it == m_mapCameras.end()) {                // 20261031 ZJH 相机不在
        if (pErr) *pErr = cameraNotFound(strCamera);  // 20261031 ZJH 点名相机不存在
        return false;  // 20261031 ZJH 交回失败
    }
    QString strCamErr;  // 20261031 ZJH 相机给的失败原因
    if (!it->second->setFeature(strKey, strValue, &strCamErr)) {  // 20261031 ZJH 写到相机
        // 20261031 ZJH 点名相机、键值与原因
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 写 %2=%3 失败：%4").arg(strCamera, strKey, strValue, strCamErr);
        return false;   // 20261031 ZJH 交回失败
    }
    it->second->rememberFeature(strKey, strValue);   // 相机自己的副本：断线重连 open 时照它重放
    const auto itRt = m_mapRuntime.find(strCamera);  // 20261031 ZJH 装配器的运行期记录
    if (itRt != m_mapRuntime.end()) itRt->second.spec.mapFeatures.insert(strKey, strValue);   // 装配器的副本（监视器挂接时读帧率等）
    return true;  // 20261031 ZJH 写成了
}

// 20261031 ZJH 控制锁内读一台相机的参数（死等锁）
bool SolutionAssembler::cameraFeature(const QString& strCamera, const QString& strKey, QVariant* pOut, QString* pErr) {
    QMutexLocker lock(&m_cameraCtrlMutex);  // 20261031 ZJH 整段在相机控制锁内
    const auto it = m_mapCameras.find(strCamera);  // 20261031 ZJH 按名找相机
    if (it == m_mapCameras.end()) {                // 20261031 ZJH 相机不在
        if (pErr) *pErr = cameraNotFound(strCamera);  // 20261031 ZJH 点名相机不存在
        return false;  // 20261031 ZJH 交回失败
    }
    return it->second->getFeature(strKey, pOut, pErr);  // 20261031 ZJH 相机自己读
}

// 20261031 ZJH 控制锁内读一台相机参数的描述（范围、可写否）
bool SolutionAssembler::cameraFeatureInfo(const QString& strCamera, const QString& strKey, vision::FeatureInfo* pOut, QString* pErr) {
    QMutexLocker lock(&m_cameraCtrlMutex);         // 20261031 ZJH 整段在相机控制锁内
    const auto it = m_mapCameras.find(strCamera);  // 20261031 ZJH 按名找相机
    if (it == m_mapCameras.end()) {                // 20261031 ZJH 相机不在
        if (pErr) *pErr = cameraNotFound(strCamera);  // 20261031 ZJH 点名相机不存在
        return false;  // 20261031 ZJH 交回失败
    }
    return it->second->featureInfo(strKey, pOut, pErr);  // 20261031 ZJH 相机自己给参数描述
}

// 20260929 ZJH M9 C4：调用方已持控制锁、m_mapPreview 里有这台的回调。关触发（海康陷阱 #2：上电缺省硬触发，不关一帧都不出）→ 按预览回调取流；
// 帧在相机采集线程上建好（带池保活，与检测的扇出同一做法）再交给回调
bool SolutionAssembler::startPreviewLocked(const QString& strCamera, QString* pErr) {
    const auto it = m_mapCameras.find(strCamera);  // 20261031 ZJH 按名找相机
    const auto itFn = m_mapPreview.find(strCamera);  // 20261031 ZJH 这台的预览回调
    if (it == m_mapCameras.end() || itFn == m_mapPreview.end()) {  // 20261031 ZJH 相机或预览回调不在
        if (pErr) *pErr = cameraNotFound(strCamera);               // 20261031 ZJH 点名相机不存在
        return false;  // 20261031 ZJH 交回失败
    }
    ICamera* pCam = it->second.get();  // 20261031 ZJH 要预览的相机
    const PreviewFrameFn fnFrame = itFn->second;  // 20261031 ZJH 拷一份预览回调，闭包按值捕获
    QString strFeat;                   // 20261031 ZJH 相机给的失败原因
    if (!pCam->setFeature(QStringLiteral("TriggerMode"), QStringLiteral("Off"), &strFeat)) {  // 20261031 ZJH 关触发：连续出帧
        // 20261031 ZJH 点名关不掉触发的相机
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 关不掉触发：%2").arg(strCamera, strFeat);
        return false;                  // 20261031 ZJH 交回失败
    }
    // 20261031 ZJH 按预览回调起取流：每帧建好后交给预览回调
    return pCam->startGrab([pCam, strCamera, fnFrame](const RawFrame& raw) {
            QString strBuildErr;       // 20261031 ZJH 建帧失败的原因（预览不记）
            // 20261031 ZJH 原始帧建成带池保活的帧，触发源记连续
            const abi::FramePtr p = buildFrame(raw, pCam->pool(), strCamera, abi::TriggerSource::Continuous, &strBuildErr, raw.nPartNo);
            if (p) fnFrame(p);   // 建帧失败时块已由 buildFrame 归还；预览掉一帧无伤大雅，不记日志（按帧率跑会刷爆）
        }, pErr);                // 20261031 ZJH 起不来的原因写进 *pErr
}

// 20261031 ZJH 起预览：先摘检测取流，再按预览回调取流，失败时产线在跑就还回检测
bool SolutionAssembler::beginPreview(const QString& strCamera, PreviewFrameFn fnFrame, QString* pErr) {
    if (!fnFrame) {  // 20261031 ZJH 没给回调
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "预览回调为空");  // 20261031 ZJH 说明原因
        return false;  // 20261031 ZJH 交回失败
    }
    QMutexLocker lock(&m_cameraCtrlMutex);  // 20261031 ZJH 整段在相机控制锁内
    if (m_mapCameras.find(strCamera) == m_mapCameras.end()) {  // 20261031 ZJH 相机不在
        if (pErr) *pErr = cameraNotFound(strCamera);           // 20261031 ZJH 点名相机不存在
        return false;                       // 20261031 ZJH 交回失败
    }
    // 20260929 ZJH M9 C4b：已在预览就拒绝——运行画面与设备窗口各有一个预览入口，后开的会把先开的回调顶掉，先开的那边就再也收不到帧
    if (m_mapPreview.count(strCamera) > 0) {
        // 20261031 ZJH 点名相机，提示先在那边停掉
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 已在预览中（运行画面或设备窗口里开着），先在那边停掉").arg(strCamera);
        return false;  // 20261031 ZJH 交回失败
    }
    stopCameraLocked(strCamera);                    // 先摘下检测取流：不摘就是两个回调抢同一路流
    m_mapPreview[strCamera] = std::move(fnFrame);   // 20261031 ZJH 记下预览回调，重连时照它接预览
    if (!startPreviewLocked(strCamera, pErr)) {     // 20261031 ZJH 起预览取流失败
        m_mapPreview.erase(strCamera);              // 20261031 ZJH 撤掉预览回调
        if (m_bStarted) {                           // 摘都摘了：产线在跑就原样还回检测，别把工位丢在哑着的状态
            // 20261031 ZJH 恢复检测失败的原因
            QString strBack;
            // 20261031 ZJH 恢复检测也失败：只记警告
            if (!startCameraLocked(strCamera, &strBack)) QZ_LOGW("Assembler", QStringLiteral("相机 %1 进预览失败后恢复检测也失败：%2").arg(strCamera, strBack));
        }
        return false;  // 20261031 ZJH 交回失败
    }
    return true;       // 20261031 ZJH 进预览了
}

// 20261031 ZJH 退预览：停预览取流，产线在跑才按工位触发接回检测
bool SolutionAssembler::endPreview(const QString& strCamera, QString* pErr) {
    QMutexLocker lock(&m_cameraCtrlMutex);  // 20261031 ZJH 整段在相机控制锁内
    const bool bWas = m_mapPreview.erase(strCamera) > 0;                   // 20261031 ZJH 撤掉预览回调，记下原来在不在预览
    if (m_mapCameras.find(strCamera) == m_mapCameras.end()) return true;   // 相机已不在（重装配过）：预览早已随之结束
    if (!bWas) return true;                                                // 本来就没在预览（停机已清）：什么都不动
    stopCameraLocked(strCamera);  // 20261031 ZJH 停预览取流
    if (!m_bStarted) return true;                                          // 产线停着：留停着（原来退预览总会把相机拉起来）
    return startCameraLocked(strCamera, pErr);                             // 产线在跑：按工位触发接回检测
}

// 20261031 ZJH 这台相机是否在预览（死等控制锁）
bool SolutionAssembler::isPreviewing(const QString& strCamera) {
    QMutexLocker lock(&m_cameraCtrlMutex);  // 20261031 ZJH 预览表只在控制锁里改
    return m_mapPreview.count(strCamera) > 0;  // 20261031 ZJH 预览表里有它就是在预览
}
}

namespace quartz::app {
// ======================= 20261005 ZJH BV 对位 P1-4A：对位引擎用的三样 =======================

bool SolutionAssembler::setCameraFeatureTransient(const QString& strCamera, const QString& strKey, const QString& strValue, QString* pErr, int nLockWaitMs,
                                                  bool* pbLockBusy) {
    if (pbLockBusy) *pbLockBusy = false;   // 20261006 ZJH P1-4D：先按「不是锁忙」写，只有下面拿不到锁那一处改成真
    // 20261005 ZJH 触发键归工位触发配置、结构键要重建相机：与 setCameraFeature 同一口径拒绝
    if (isTriggerFeature(strKey)) {   // 20261005 ZJH 触发键：拒
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "「%1」是触发参数，归工位的触发配置管（设备窗口「工位」页），这里不直写").arg(strKey);   // 20261005 ZJH 原因
        return false;   // 20261005 ZJH 失败（原因已写）
    }
    if (isStructuralFeature(strKey)) {   // 20261005 ZJH 结构键：拒
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "「%1」是结构参数（改负载大小或成像区域），要保存到方案后重建相机才能生效").arg(strKey);   // 20261005 ZJH 原因
        return false;   // 20261005 ZJH 失败（原因已写）
    }
    // 20261005 ZJH 控制锁带时限：引擎线程不能被一次慢重连无限期卡住；拿不到就失败，由引擎按「切曝光失败只报警不中止」处理（04 §3.5）
    if (!m_cameraCtrlMutex.tryLock(nLockWaitMs < 0 ? 0 : nLockWaitMs)) {
        if (pbLockBusy) *pbLockBusy = true;   // 20261006 ZJH P1-4D：锁忙——调用方可以分片再试
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 的控制锁 %2 ms 内拿不到（正在重连、起停或预览切换）").arg(strCamera).arg(nLockWaitMs);   // 20261005 ZJH 原因
        return false;   // 20261005 ZJH 失败（原因已写）
    }
    auto unlockGuard = makeScopeGuard([this] { m_cameraCtrlMutex.unlock(); });   // 20261005 ZJH 下面每条返回路径都放锁
    const auto it = m_mapCameras.find(strCamera);   // 20261005 ZJH 找相机
    if (it == m_mapCameras.end()) {   // 20261005 ZJH 相机不在（重装过、或方案里没有）
        if (pErr) *pErr = cameraNotFound(strCamera);   // 20261005 ZJH 与 setCameraFeature 同一句
        return false;   // 20261005 ZJH 失败（原因已写）
    }
    QString strCamErr;   // 20261005 ZJH 相机自己给的失败原因
    if (!it->second->setFeature(strKey, strValue, &strCamErr)) {   // 20261005 ZJH 相机写失败
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 写 %2=%3 失败：%4").arg(strCamera, strKey, strValue, strCamErr);   // 20261005 ZJH 原因
        return false;   // 20261005 ZJH 失败（原因已写）
    }
    // 20261005 ZJH 与 setCameraFeature 的唯一区别：不 rememberFeature、不写 m_mapRuntime 的副本——这是「只对这一拍」的值
    return true;
}

// 20261031 ZJH 控制锁内给一台相机发一次软触发
bool SolutionAssembler::triggerCamera(const QString& strCamera, int nLockWaitMs, QString* pErr, bool* pbLockBusy) {
    if (pbLockBusy) *pbLockBusy = false;   // 20261006 ZJH P1-4D：先按「不是锁忙」写，只有下面拿不到锁那一处改成真
    // 20261005 ZJH 控制锁带时限：与 restartCamera / stopAll / beginPreview 串行，又不被慢重连无限期卡住
    if (!m_cameraCtrlMutex.tryLock(nLockWaitMs < 0 ? 0 : nLockWaitMs)) {
        if (pbLockBusy) *pbLockBusy = true;   // 20261006 ZJH P1-4D：锁忙——调用方可以分片再试
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 的控制锁 %2 ms 内拿不到（正在重连、起停或预览切换），这次不触发").arg(strCamera).arg(nLockWaitMs);   // 20261005 ZJH 原因
        return false;   // 20261005 ZJH 失败（原因已写）
    }
    auto unlockGuard = makeScopeGuard([this] { m_cameraCtrlMutex.unlock(); });   // 20261005 ZJH 下面每条返回路径都放锁
    vision::ICamera* pCam = triggerableLocked(strCamera, pErr);   // 20261013 ZJH Q10a-T2：预检抽成与 triggerCameras 共用的一份
    if (!pCam) return false;   // 20261005 ZJH 失败（原因已写）
    if (!pCam->softTrigger()) {   // 20261005 ZJH 戳一次（控制锁内）
        // 20261005 ZJH 相机没在取流（产线停着 / 重连中途失败）或 SDK 拒绝
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 拒绝软触发（没在取流或相机报错）").arg(strCamera);   // 20261005 ZJH 原因
        return false;   // 20261005 ZJH 失败（原因已写）
    }
    return true;   // 20261005 ZJH 已发出：帧经扇出进每个消费工位的队列
}

// 20261031 ZJH 软触发的预检：相机可用、模式是等触发的、且不是硬触发同步
vision::ICamera* SolutionAssembler::triggerableLocked(const QString& strCamera, QString* pErr) {
    TriggerMode mode = TriggerMode::Continuous;                    // 20261014 ZJH 这台相机的触发模式（工位定）
    vision::ICamera* pCam = usableLocked(strCamera, &mode, pErr);   // 20261014 ZJH Q10a 评审 A-I2：前半段与硬触发同步共用
    if (!pCam) return nullptr;   // 20261014 ZJH 失败（原因已写）
    if (!waitsForTrigger(mode)) {   // 20261005 ZJH 不是软触发 / IO 触发的相机
        // 20261005 ZJH 连续 / 硬触发相机上发软触发：连续模式会多出一帧打乱节拍，硬触发相机根本不认（TriggerSource 不是 Software）
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 的工位是 %2 触发，不接受软触发").arg(strCamera, QLatin1String(triggerModeName(mode)));   // 20261005 ZJH 原因
        return nullptr;   // 20261005 ZJH 失败（原因已写）
    }
    if (mode == TriggerMode::HwSync) {   // 20261013 ZJH Q10a-T4 硬触发同步的相机在硬触发模式：由同步线触发（pulseSyncLine），软触发它不认
        // 20261031 ZJH 点名相机，说明它只认同步线
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 的工位是硬触发同步：由同步线触发，不接受软触发").arg(strCamera);
        return nullptr;                  // 20261031 ZJH 失败（原因已写）
    }
    return pCam;   // 20261013 ZJH 能戳
}

// 20261031 ZJH 硬触发同步的预检：相机可用且模式是硬触发同步
vision::ICamera* SolutionAssembler::syncableLocked(const QString& strCamera, QString* pErr) {
    TriggerMode mode = TriggerMode::Continuous;                    // 20261014 ZJH 这台相机的触发模式
    vision::ICamera* pCam = usableLocked(strCamera, &mode, pErr);   // 20261014 ZJH 相机在、不在预览、有消费工位
    if (!pCam) return nullptr;           // 20261031 ZJH 失败（原因已写）
    if (mode != TriggerMode::HwSync) {   // 20261014 ZJH 不是硬触发同步的相机：打脉冲它不认（也不该由这根线触发）
        // 20261031 ZJH 点名相机与它实际的触发模式
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 的工位是 %2 触发，不是硬触发同步").arg(strCamera, QLatin1String(triggerModeName(mode)));
        return nullptr;                  // 20261031 ZJH 失败（原因已写）
    }
    return pCam;   // 20261014 ZJH 能由同步线触发
}

// 20261031 ZJH 两种预检共用的前半段：相机在、不在预览、有消费工位
vision::ICamera* SolutionAssembler::usableLocked(const QString& strCamera, vision::TriggerMode* pMode, QString* pErr) {
    const auto it = m_mapCameras.find(strCamera);   // 20261005 ZJH 找相机
    if (it == m_mapCameras.end()) {   // 20261005 ZJH 相机不在（重装过、或方案里没有）
        if (pErr) *pErr = cameraNotFound(strCamera);   // 20261005 ZJH 与 setCameraFeature 同一句
        return nullptr;   // 20261005 ZJH 失败（原因已写）
    }
    if (m_mapPreview.count(strCamera) > 0) {   // 20261005 ZJH 这台相机正在预览
        // 20261005 ZJH 预览把检测取流摘下、触发关掉了：戳了也没有工位收得到，请求只会白白超时，不如当场说清楚
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 正在预览（检测取流已摘下），先停预览再触发").arg(strCamera);   // 20261005 ZJH 原因
        return nullptr;   // 20261005 ZJH 失败（原因已写）
    }
    // 20261005 ZJH 消费工位的触发模式：共用一台相机的工位模式一致（build 已拒不一致的），看第一个。表结构只在 build 时变，
    // 调用方（组合根的位置端口）用拆工位钩子保证 build 期间不调这里
    const auto itFanout = m_mapFanout.find(strCamera);   // 20261005 ZJH 这台相机的消费工位
    if (itFanout == m_mapFanout.end() || itFanout->second.empty()) {   // 20261005 ZJH 没有消费工位
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 没有消费它的工位，触发出来的帧没人收").arg(strCamera);   // 20261005 ZJH 原因
        return nullptr;   // 20261005 ZJH 失败（原因已写）
    }
    if (pMode) *pMode = itFanout->second.front().pRunner->def().trigger;   // 20261005 ZJH 这台相机的触发模式（工位定）
    return it->second.get();   // 20261014 ZJH 前半段过了
}

// 20261031 ZJH 打一个同步脉冲（不要等待时间与打出时刻的版本）
bool SolutionAssembler::pulseSyncLine(const QString& strDevice, int nLine, int nPulseMs, QString* pErr) {
    return pulseSyncLineTimed(strDevice, nLine, nPulseMs, pErr, nullptr, nullptr);   // 20261014 ZJH Q10a 评审 A-S1：一样判复位
}

// 20261031 ZJH 打一个同步脉冲：线没复位就不打并给要等多久，打出去记起点与可再打的时刻
bool SolutionAssembler::pulseSyncLineTimed(const QString& strDevice, int nLine, int nPulseMs, QString* pErr, qint64* pnWaitUs, qint64* pnPulseUs) {
    if (pnWaitUs) *pnWaitUs = 0;   // 20261014 ZJH 先按「不用等」写
    // 20261014 ZJH Q10a 评审 A-S1：判复位、打、记起点一气呵成（端口与手动触发可能同时来）；锁里只调 IO 设备 / 假线，不碰相机控制锁
    QMutexLocker lk(&m_syncLineMutex);
    const QPair<QString, int> key = qMakePair(strDevice, nLine);   // 20261014 ZJH 这根线
    const qint64 nNow = foundation::nowUs();                        // 20261014 ZJH 打之前那一刻
    const SyncLineState st = m_mapSyncLine.value(key);              // 20261014 ZJH 上一次
    if (nNow < st.nFreeAtUs) {   // 20261014 ZJH 上一个脉冲还在高电平（或刚落下、低电平还不够长）：再置位没有新上升沿
        if (pnWaitUs) *pnWaitUs = st.nFreeAtUs - nNow;              // 20261031 ZJH 还要等多少微秒
        if (pErr) {              // 20261031 ZJH 调用方要原因才写
            // 20261031 ZJH 点名设备、线号与还要等的毫秒数
            *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "同步线（IO 设备 %1 输出 %2）上一个脉冲还没回到低电平（还要 %3 ms），这次不打")
                        .arg(strDevice).arg(nLine).arg((st.nFreeAtUs - nNow + 999) / 1000);
        }
        return false;   // 20261031 ZJH 这次不打
    }
    bool bOk = false;   // 20261014 ZJH 打出去了
    if (m_fnSyncPulse) {                       // 20261031 ZJH 用例换了假线
        bOk = m_fnSyncPulse(strDevice, nLine, nPulseMs, pErr);   // 20261013 ZJH 用例的假线
    } else {            // 20261031 ZJH 生产：用方案里那台 IO 设备
        IoDevice* pIo = ioDevice(strDevice);   // 20261013 ZJH 方案里那台 IO 设备
        if (!pIo) {  // 20261031 ZJH IO 设备没装配
            // 20261031 ZJH 点名设备
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "硬触发同步的 IO 设备 %1 没装配").arg(strDevice);
            return false;                      // 20261031 ZJH 交回失败
        }
        bOk = pIo->pulseOutput(nLine, nPulseMs, pErr);   // 20261013 ZJH 置位 nPulseMs 毫秒后复位，不阻塞
    }
    if (!bOk) return false;   // 20261014 ZJH 没打出去：不记（线还是原来的状态）
    m_mapSyncLine.insert(key, SyncLineState{nNow, nNow + static_cast<qint64>(nPulseMs) * 1000 + kSyncLowGapUs});   // 20261014 ZJH 记起点与可再打的时刻
    if (pnPulseUs) *pnPulseUs = nNow;  // 20261031 ZJH 回填打之前那一刻
    return true;                       // 20261031 ZJH 打出去了
}

// 20261031 ZJH 这根同步线上一次脉冲的起点（没打过为 0）
qint64 SolutionAssembler::syncLineLastPulseUs(const QString& strDevice, int nLine) const {
    QMutexLocker lk(&m_syncLineMutex);  // 20261031 ZJH 护同步线状态表
    return m_mapSyncLine.value(qMakePair(strDevice, nLine)).nLastPulseUs;   // 20261014 ZJH 没打过 = 0
}

// 20261031 ZJH 硬触发同步的一拍：控制锁里逐台预检，有通过的才打脉冲
bool SolutionAssembler::fireSyncLine(const QString& strDevice, int nLine, int nPulseMs, const QStringList& lstCameras, int nLockWaitMs,
                                     QVector<CameraFireResult>* pOut, qint64* pnWaitUs, bool* pbLockBusy) {
    if (pbLockBusy) *pbLockBusy = false;   // 20261014 ZJH 先按「不是锁忙」写
    if (pnWaitUs) *pnWaitUs = 0;           // 20261031 ZJH 先按「不用等」写
    // 20261014 ZJH Q10a 评审 A-I2：控制锁拿一次——与重连（持锁、相机已停取流）、预览切换、起停串行；锁忙由调用方分片再试、超时按掉线报
    if (!m_cameraCtrlMutex.tryLock(nLockWaitMs < 0 ? 0 : nLockWaitMs)) {
        if (pbLockBusy) *pbLockBusy = true;  // 20261031 ZJH 锁忙：调用方分片再试
        return false;                        // 20261031 ZJH 一台都没动
    }
    auto unlockGuard = makeScopeGuard([this] { m_cameraCtrlMutex.unlock(); });   // 20261014 ZJH 每条返回路径都放锁
    QVector<CameraFireResult> vecRes(lstCameras.size());   // 20261014 ZJH 逐台结果（同序）
    QVector<int> vecPass;                                  // 20261014 ZJH 预检通过的下标
    // 20261031 ZJH 逐台预检
    for (int i = 0; i < lstCameras.size(); ++i) {
        vecRes[i].strCamera = lstCameras.at(i);            // 20261031 ZJH 结果与名单同序
        if (syncableLocked(lstCameras.at(i), &vecRes[i].strErr)) vecPass << i;   // 20261014 ZJH 预检（原因写进这一台的结果）
    }
    if (!vecPass.isEmpty()) {   // 20261014 ZJH 有能用的相机才打（一台都不行时打了也没人收）
        QString strPulseErr;   // 20261014 ZJH 打不出去的原因
        qint64 nWaitUs = 0;    // 20261014 ZJH 线还要多久才复位
        qint64 nPulseUs = 0;   // 20261014 ZJH 打之前那一刻
        // 20261031 ZJH 打脉冲，打出去就把通过的相机记成功
        if (pulseSyncLineTimed(strDevice, nLine, nPulseMs, &strPulseErr, &nWaitUs, &nPulseUs)) {
            // 20261031 ZJH 通过预检的每一台
            for (int i : vecPass) {
                vecRes[i].bOk = true;          // 20261014 ZJH 线上这台同一刻曝光
                vecRes[i].nTrigUs = nPulseUs;  // 20261014 ZJH 被戳的时刻 = 打之前那一刻
            }
        } else {  // 20261031 ZJH 没打出去
            if (pnWaitUs) *pnWaitUs = nWaitUs;                       // 20261014 ZJH 线没复位：调用方等够再来（> 0）
            for (int i : vecPass) vecRes[i].strErr = strPulseErr;    // 20261014 ZJH 其余失败：点名设备与线号
        }
    }
    if (pOut) *pOut = vecRes;  // 20261031 ZJH 调用方要结果才写
    return true;               // 20261031 ZJH 拿到锁就算真，逐台成败在结果里
}

// 20261031 ZJH 一拍多台相机一起软触发：控制锁拿一次，多台时进专用线程池同时戳
bool SolutionAssembler::triggerCameras(const QStringList& lstCameras, int nLockWaitMs, QVector<CameraFireResult>* pOut, bool* pbLockBusy) {
    if (pbLockBusy) *pbLockBusy = false;   // 20261013 ZJH 先按「不是锁忙」写
    QVector<CameraFireResult> vecIgnored;  // 20261014 ZJH Q10a 评审 A-M13：调用方不要结果时落到这里（不解引用空指针）
    if (!pOut) pOut = &vecIgnored;         // 20261031 ZJH 不要结果就写到丢弃用的表
    // 20261013 ZJH 控制锁拿一次（同 triggerCamera 的时限语义）：整拍在锁里——与重连、预览切换、起停串行，每台相机这一刻只有本拍在戳
    if (!m_cameraCtrlMutex.tryLock(nLockWaitMs < 0 ? 0 : nLockWaitMs)) {
        if (pbLockBusy) *pbLockBusy = true;   // 20261013 ZJH 锁忙：调用方分片再试
        return false;  // 20261031 ZJH 一台都没戳
    }
    auto unlockGuard = makeScopeGuard([this] { m_cameraCtrlMutex.unlock(); });   // 20261013 ZJH 每条返回路径都放锁
    QVector<CameraFireResult> vecRes(lstCameras.size());   // 20261013 ZJH 逐台结果（同序）
    QVector<vision::ICamera*> vecCam(lstCameras.size(), nullptr);   // 20261013 ZJH 预检通过的相机（没过 = 空）
    QVector<int> vecFire;   // 20261013 ZJH 要戳的下标
    // 20261031 ZJH 逐台预检
    for (int i = 0; i < lstCameras.size(); ++i) {
        vecRes[i].strCamera = lstCameras.at(i);                     // 20261031 ZJH 结果与名单同序
        vecCam[i] = triggerableLocked(lstCameras.at(i), &vecRes[i].strErr);   // 20261013 ZJH 预检（原因写进这一台的结果）
        if (vecCam[i]) vecFire << i;  // 20261031 ZJH 通过的记下要戳
    }
    // 20261013 ZJH 戳一台：记戳前时刻、戳、记成败
    auto fnFire = [&vecRes, &vecCam, &lstCameras](int i) {
        vecRes[i].nTrigUs = foundation::nowUs();  // 20261031 ZJH 戳之前那一刻
        vecRes[i].bOk = vecCam[i]->softTrigger();  // 20261031 ZJH 戳一次
        if (!vecRes[i].bOk) {                      // 20261031 ZJH 相机拒了
            // 20261031 ZJH 点名拒绝软触发的相机
            vecRes[i].strErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 拒绝软触发（没在取流或相机报错）").arg(lstCameras.at(i));
        }
    };
    if (vecFire.size() == 1) {     // 20261031 ZJH 只有一台
        fnFire(vecFire.first());   // 20261013 ZJH 只有一台：调用线程上戳（不多一次线程交接）
    } else if (vecFire.size() > 1) {  // 20261031 ZJH 多台：线程池里同时戳
        // 20261013 ZJH 多台：每台一个任务进专用线程池；全部任务就位（线程已在跑）之后才一起放行，免得先排上的那台抢跑、后建线程的那台落后
        // 20261014 ZJH Q10a 评审 A-I4：名单比线程上限多时先把上限调到台数——不然前面的任务全卡在放行闸上、后面的排不上，永远等不齐（还一直持着控制锁）
        if (vecFire.size() > m_triggerPool.maxThreadCount()) {
            QZ_LOGW("Assembler", QStringLiteral("并行触发 %1 台相机，超过触发线程上限 %2：上限调到 %1").arg(vecFire.size()).arg(m_triggerPool.maxThreadCount()));   // i18n: skip（日志）
            m_triggerPool.setMaxThreadCount(static_cast<int>(vecFire.size()));  // 20261031 ZJH 上限调到台数
        }
        // 20261014 ZJH Q10a 评审 A-M14：闸的同步对象放进共享块、任务各持一份——最后一个任务放锁时它还活着（不靠互斥量销毁的实现细节）
        struct FireGate {
            QMutex mutex;                 // 20261013 ZJH 护下面三个计数 / 旗
            QWaitCondition cvReady;       // 20261013 ZJH 任务就位 → 叫醒调用方
            QWaitCondition cvGo;          // 20261013 ZJH 放行 → 叫醒全部任务
            QWaitCondition cvDone;        // 20261013 ZJH 任务戳完 → 叫醒调用方
            int nReady = 0;               // 20261013 ZJH 已就位的任务数
            int nDone = 0;                // 20261013 ZJH 已戳完的任务数
            bool bGo = false;             // 20261013 ZJH 放行了
        };
        auto pGate = std::make_shared<FireGate>();                   // 20261031 ZJH 闸的同步对象（任务各持一份共享指针）
        // 20261031 ZJH 每台一个任务
        for (int i : vecFire) {
            // 20261031 ZJH 任务：报到、等放行、戳、报完
            m_triggerPool.start([pGate, &fnFire, i] {
                foundation::CrashGuard::installForCurrentThread();   // 20261014 ZJH Q10a 评审 A-I1：这条线程跑厂商插件的软触发——装崩溃守卫（幂等）
                {
                    QMutexLocker lk(&pGate->mutex);                  // 20261031 ZJH 持闸锁报到
                    ++pGate->nReady;  // 20261031 ZJH 就位数加一
                    pGate->cvReady.wakeOne();                        // 20261031 ZJH 叫醒调用方
                    while (!pGate->bGo) pGate->cvGo.wait(&pGate->mutex);   // 20261013 ZJH 等一起放行
                }
                fnFire(i);   // 20261013 ZJH 锁外戳（各台并行；fnFire 引用的局部量活到调用方等齐 nDone 之后）
                QMutexLocker lk(&pGate->mutex);  // 20261031 ZJH 持闸锁报完
                ++pGate->nDone;                  // 20261031 ZJH 戳完数加一
                pGate->cvDone.wakeOne();         // 20261031 ZJH 叫醒调用方
            });
        }
        QMutexLocker lk(&pGate->mutex);          // 20261031 ZJH 调用方持闸锁等
        while (pGate->nReady < vecFire.size()) pGate->cvReady.wait(&pGate->mutex);   // 20261013 ZJH 全部就位
        pGate->bGo = true;                       // 20261031 ZJH 置放行旗
        pGate->cvGo.wakeAll();                                                       // 20261013 ZJH 一起放行
        while (pGate->nDone < vecFire.size()) pGate->cvDone.wait(&pGate->mutex);     // 20261013 ZJH 全部戳完才放控制锁
    }
    *pOut = vecRes;  // 20261031 ZJH 交出逐台结果
    return true;   // 20261013 ZJH 逐台成败在 *pOut 里
}

// 20261006 ZJH P1-4D：带时限的控制锁内读参。与 cameraFeature 只差「锁拿不到就返回」——位置端口在对位引擎线程上记曝光 / 增益基准，
// 断线重连持锁可达数秒，死等会让急停等不过来（S-RT-02）
bool SolutionAssembler::cameraFeatureTimed(const QString& strCamera, const QString& strKey, QVariant* pOut, QString* pErr, int nLockWaitMs,
                                           bool* pbLockBusy) {
    if (pbLockBusy) *pbLockBusy = false;   // 20261006 ZJH 先按「不是锁忙」写
    // 20261006 ZJH 控制锁带时限：拿不到就如实说「锁忙」，由调用方分片再试
    if (!m_cameraCtrlMutex.tryLock(nLockWaitMs < 0 ? 0 : nLockWaitMs)) {
        if (pbLockBusy) *pbLockBusy = true;   // 20261006 ZJH 锁忙
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::SolutionAssembler", "相机 %1 的控制锁 %2 ms 内拿不到（正在重连、起停或预览切换）").arg(strCamera).arg(nLockWaitMs);   // 20261005 ZJH 原因
        return false;   // 20261006 ZJH 没读到
    }
    auto unlockGuard = makeScopeGuard([this] { m_cameraCtrlMutex.unlock(); });   // 20261006 ZJH 下面每条返回路径都放锁
    const auto it = m_mapCameras.find(strCamera);   // 20261006 ZJH 找相机
    // 20261006 ZJH 相机不在（重装过、或方案里没有）
    if (it == m_mapCameras.end()) {   // 20261005 ZJH 相机不在（重装过、或方案里没有）
        if (pErr) *pErr = cameraNotFound(strCamera);   // 20261006 ZJH 与 cameraFeature 同一句
        return false;                                  // 20261006 ZJH 没读到
    }
    return it->second->getFeature(strKey, pOut, pErr);   // 20261006 ZJH 相机自己读（失败原因由相机写）
}

// 20261006 ZJH P1-4D：带时限地问「这台相机在不在预览」。预览表只在控制锁里改，所以读也要锁；拿不到就返回假、答案不动
bool SolutionAssembler::isPreviewingTimed(const QString& strCamera, int nLockWaitMs, bool* pbPreviewing) {
    // 20261006 ZJH 控制锁带时限
    if (!m_cameraCtrlMutex.tryLock(nLockWaitMs < 0 ? 0 : nLockWaitMs)) {
        return false;   // 20261006 ZJH 锁忙：调用方自己决定当作什么
    }
    auto unlockGuard = makeScopeGuard([this] { m_cameraCtrlMutex.unlock(); });   // 20261006 ZJH 放锁
    // 20261006 ZJH 调用方给了出参才写
    if (pbPreviewing) {
        *pbPreviewing = m_mapPreview.count(strCamera) > 0;   // 20261006 ZJH 预览表里有它 = 在预览
    }
    return true;   // 20261006 ZJH 问到了
}

// 20261031 ZJH 调全部拆工位钩子：按键序调，各自兜住异常
void SolutionAssembler::runBeforeTeardownHook() {
    if (m_mapExtraTeardown.isEmpty()) return;   // 20261005 ZJH 没挂（宿主 DLL、没有装配工位的方案）：什么都不做
    if (m_bInTeardownHook) {   // 20261005 ZJH 重入闸
        // 20261005 ZJH 钩子里又调了 stopAll / build：再调一次钩子就是无限递归。跳过并记错误——这是组合根的接线错
        QZ_LOGE("Assembler", QStringLiteral("拆工位钩子里重入了 stopAll / build，已跳过这次钩子调用"));   // 20261005 ZJH 记错误
        return;   // 20261005 ZJH 跳过
    }
    m_bInTeardownHook = true;   // 20261005 ZJH 进钩子
    // 20261005 ZJH 钩子是组合根的代码：兜住异常，拆工位照常往下走（不拆比拆了更危险——拿着的旧指针会在下一次 build 后悬空）
    // 20261010 ZJH Q1 装配：按键挂的钩子挨个调，每个各自兜住异常（一个抛了不耽误后面的拆）
    QList<std::function<void()>> lstFns;   // 20261010 ZJH 要调的钩子（拷一份：钩子里改表不影响这次）
    for (auto it = m_mapExtraTeardown.cbegin(); it != m_mapExtraTeardown.cend(); ++it) lstFns << it.value();                        // 20261031 ZJH 按键序收下钩子
    // 20261031 ZJH 逐个调
    for (const std::function<void()>& fn : lstFns) {
        try { fn(); }   // 20261005 ZJH 调钩子
        catch (const std::exception& e) { QZ_LOGE("Assembler", QStringLiteral("拆工位钩子抛异常：%1").arg(QString::fromUtf8(e.what()))); }   // 20261005 ZJH 兜住、记错误
        catch (...) { QZ_LOGE("Assembler", QStringLiteral("拆工位钩子抛异常")); }   // 20261005 ZJH 兜住、记错误
    }
    m_bInTeardownHook = false;  // 20261005 ZJH 出钩子
}
}
