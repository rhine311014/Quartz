// 20261005 ZJH BetterVision 对位复刻 P1-4（B / C 阶段）：对位引擎——线程与分拍、指令分派、回复、运行数据与状态快照。
// 管理族执行体在 AlignEngineManage.cpp，拍照族在 AlignEngineSnap.cpp，对位族在 AlignEngineAlign.cpp，标定族在 AlignEngineCalib.cpp（接口说明见 AlignEngine.h）。
#include "AlignEngine.h"
#include "AlignOutput.h"      // 20261006 ZJH absoluteTargetAxis / absoluteBaseAxisIndex：FALG 失败回复现算的 A（评审 F4）
#include "Clock.h"            // foundation::nowUs：单调时钟
#include "Logger.h"           // QZ_LOG*：引擎日志
#include "WorkerHost.h"       // foundation::WorkerHost / WorkerBase：每工位一条线程
#include <QCoreApplication>   // QCoreApplication::translate：报错在产生处翻译
#include <QDateTime>          // 最近日志的时刻
#include <QFile>              // SearchData 文件在不在（轴位槽有没有值）
#include <QJsonArray>         // 品种 extra 里的 bvUnsupported
#include <QTimer>             // 链式 singleShot 分拍
#include <algorithm>          // std::min / std::max
#include <array>              // 回复译文的轴位整数
#include <exception>          // 执行体兜底
#include <thread>             // std::this_thread::sleep_for：分片睡

namespace quartz::align {

namespace {

constexpr const char* kLogTag = "AlignEngine";   // 20261005 ZJH 日志模块名

// 20261005 ZJH 写错误并返回假（start 的报错路径用）
bool fail(QString* pErr, const QString& strMsg) {
    if (pErr != nullptr) {   // 20261005 ZJH 调用方要原因
        *pErr = strMsg;      // 20261005 ZJH 写出
    }
    return false;            // 20261005 ZJH 恒假
}

// 20261005 ZJH 指令名：表内取 4 字母名，表外写 UNKNOWN（日志与状态用，英文标识符）
QString commandName(const BvCommand& cmd) {
    return QString::fromLatin1(bvCommandName(cmd.eCmd));   // 20261005 ZJH bvCommandName 对 Unknown 返回 "UNKNOWN"
}

}  // namespace

// 20261005 ZJH 读失败的分类 → BV 通信错误码（只进状态，S-HSK-11）
AlignErrCode AlignEngine::ioErrorCode(BvIoError eError) {
    switch (eError) {                                                                  // 20261005 ZJH 枚举全覆盖、不写 default
        case BvIoError::None:     return AlignErrCode::CommProRegAnalysizeReadDataErr; // 20261005 ZJH 不该出现：按解析失败记
        case BvIoError::LinkDown: return AlignErrCode::CommSendDataErr;                // 20261005 ZJH 发不出去
        case BvIoError::Timeout:  return AlignErrCode::CommRecvDataTimeOut;            // 20261005 ZJH 接收超时
        case BvIoError::PlcNak:   return AlignErrCode::CommProRegAnalysizeReadDataErr; // 20261005 ZJH PLC 拒绝
        case BvIoError::Encode:   return AlignErrCode::CommProRegPackErr;              // 20261005 ZJH 打包失败
        case BvIoError::Decode:   return AlignErrCode::CommProRegAnalysizeReadDataErr; // 20261005 ZJH 应答不对
    }
    return AlignErrCode::CommProRegAnalysizeReadDataErr;   // 20261005 ZJH 兜底（已全覆盖）
}

// ============================================================================
// 20261005 ZJH 线程对象：onStarted 起第一拍（启动延时之后），每拍跑完按返回的延时链式 singleShot 下一拍——
// 不写死循环，事件循环在两拍之间照常处理 quit 与投递（同 StationRunner::Worker 的做法）
// ============================================================================
class AlignEngine::Worker : public foundation::WorkerBase {
public:
    Worker(AlignEngine* pOwner, const QString& strName) : WorkerBase(strName), m_pOwner(pOwner) {}
    void onStarted() override {
        m_pOwner->onThreadStarted(this);                 // 20261005 ZJH 记下线程对象、下发品种相机参数
        // 20261005 ZJH S-HSK-02：启动后先等（BV Sleep(2000)）。
        // 20261006 ZJH P1-4D：只在这个引擎对象**第一次**起线程时等——BV 的「停止」是工作线程挂起、「运行」是恢复，Sleep(2000) 只在线程
        // 创建时做一次；Quartz 停止即收线程、启动再建，组合根重装（编辑器停手 1.5 s 自动重装）还会复用引擎重启线程，每次都等 2 s 就是多出来的延迟
        schedule(m_pOwner->m_bStartupDelayDone.load() ? 0 : m_pOwner->m_opts.nStartupDelayMs, true);
    }
    void onStopping() override {
        m_bStopping = true;               // 20261005 ZJH 之后不再调度
        m_pOwner->onThreadStopping();     // 20261005 ZJH 写一次挂起 / 退出状态
    }
    void feed() { beat(); }               // 20261005 ZJH 喂看门狗（beat 是受保护成员，长指令的等待里经它喂）

private:
    // 20261005 ZJH 调度下一拍：bFirst 表示这是启动延时之后的第一拍
    void schedule(int nDelayMs, bool bFirst) {
        // 20261005 ZJH 已在停：不再调度（stop 已经置了停止标志，事件循环随后处理 quit）
        if (m_bStopping || stopRequested() || m_pOwner->stopRequested()) {
            return;
        }
        // 20261005 ZJH 以本对象为上下文：线程收尾删掉本对象时，还没到点的定时器随之失效，不会回调到已删对象
        QTimer::singleShot(std::max(0, nDelayMs), this, [this, bFirst] {
            beat();   // 20261005 ZJH 每拍喂一次看门狗
            // 20261005 ZJH 启动延时结束：心跳计时从这一刻起（BV 在 Sleep(2000) 之后取 GetTickCount）
            if (bFirst) {
                m_pOwner->onPollingStarted();
            }
            const int nNext = m_pOwner->tick();   // 20261005 ZJH 跑一拍
            // 20261005 ZJH 返回 −1 = 停止中，不再调度
            if (nNext >= 0) {
                schedule(nNext, false);   // 20261005 ZJH 下一拍
            }
        });
    }

    AlignEngine* m_pOwner;      // 20261005 ZJH 引擎（活得比线程久）
    bool m_bStopping = false;   // 20261005 ZJH onStopping 已到
};

// ============================================================================
// 20261005 ZJH 构造 / 析构 / 启停
// ============================================================================

AlignEngine::AlignEngine(const AlignWorkstationConfig& ws, const AlignSystemConfig& sys, IBvWordIo* pIo, IPositionPort* pPort,
                         AlignDataStore* pStore, const AlignEngineOptions& opts)
    : m_ws(ws), m_sys(sys), m_pIo(pIo), m_pPort(pPort), m_pStore(pStore), m_opts(opts) {
    // 20261005 ZJH 协议层只建一次、跨启停保留：FCHK 特殊握手成功旗在 BV 是工作线程的局部量，挂起 / 恢复不会让 PLC 重新握手
    if (m_pIo != nullptr) {
        BvLinkOptions lo = m_ws.linkOptions(m_sys);   // 20261005 ZJH 生效倍率按 S-REG-09 算好
        lo.nMmvaTimeoutMs = std::max(1, m_opts.nMmvaTimeoutMs);   // 20261005 ZJH MMVA 等到位上限（生产 30 s 常量；用例调短）
        m_pLink = std::make_unique<BvLink>(m_pIo, lo);            // 20261005 ZJH 协议层
    }
    m_status.strWorkstation = m_ws.strName;   // 20261005 ZJH 快照里的工位名（构造时线程还没起，不用锁）
    // 20261006 ZJH P2-2b R-066：对位工具状态只在构造时初始化（BV 对位工具构造），之后跨启停、跨切品种保留——
    // 最近输出与残留偏差靠成员缺省值（全 0、m_bHasOutputs 假），K-11 旧值表按位置数建 N 个缺省点
    m_vecObjectPlatCache.assign(static_cast<std::size_t>(std::max(0, m_ws.nPositionNum)), CoordPos());
}

AlignEngine::~AlignEngine() {
    stop(true);   // 20261005 ZJH 还在跑：按「软件退出」停（写 3，S-HSK-08）
}

bool AlignEngine::start(QString* pErr) {
    // 20261005 ZJH 已在跑：拒绝（start / stop 由控制线程串行调用）
    if (m_pHost) {
        return fail(pErr, QCoreApplication::translate("AlignEngine", "对位工位 %1 的引擎已在运行").arg(m_ws.strName));
    }
    // 20261005 ZJH 上次停止被强杀：协议层与端口的状态不可信（强杀的线程可能正持着锁），只能重启进程
    if (m_bPoisoned.load()) {
        return fail(pErr, QCoreApplication::translate("AlignEngine", "对位工位 %1 的引擎上次被强制终止，需重启程序").arg(m_ws.strName));
    }
    // 20261005 ZJH 依赖齐全
    if (m_pIo == nullptr || m_pPort == nullptr || m_pStore == nullptr || !m_pLink) {
        return fail(pErr, QCoreApplication::translate("AlignEngine", "对位工位 %1：PLC 读写、位置端口或运行数据没有接上").arg(m_ws.strName));
    }
    // 20261005 ZJH P1 不支持的结构（S-CFG-09、10 章 §1.3）：一次说全，拒绝起引擎
    QStringList lstUnsupported = m_ws.unsupportedReasons();
    const QJsonArray arrMarks = m_ws.extra.value(QStringLiteral("bvUnsupported")).toArray();   // 20261005 ZJH 导入器放行时留下的标记
    // 20261005 ZJH 导入时放行过的不支持项（迁移预演）：引擎装配据此拒绝
    for (const QJsonValue& v : arrMarks) {
        lstUnsupported << QCoreApplication::translate("AlignEngine", "对位工位 %1：导入时标记为不支持的功能 %2").arg(m_ws.strName, v.toString());
    }
    // 20261005 ZJH 有任何不支持项：不起
    if (!lstUnsupported.isEmpty()) {
        return fail(pErr, lstUnsupported.join(QLatin1Char('\n')));
    }
    // 20261005 ZJH 运行数据必须已成功加载（S-CFG-17：加载失败时不静默重建）
    if (!m_pStore->isLoaded()) {
        return fail(pErr, QCoreApplication::translate("AlignEngine", "对位工位 %1 的运行数据没有加载成功，引擎不能启动").arg(m_ws.strName));
    }
    // 20261005 ZJH 品种数按配置补齐（S-CFG-08：只补不删；BV 启动时 ReSetTotalDataInfo）
    const int nNeed = m_ws.productCount(m_sys);   // 20261005 ZJH 应有的品种数
    // 20261005 ZJH 少了才补（补齐会写盘）
    if (m_pStore->productCount() < nNeed) {
        QString strErr;   // 20261005 ZJH 补齐失败原因
        if (!m_pStore->ensureProductCount(nNeed, &strErr)) {
            return fail(pErr, strErr);   // 20261005 ZJH 补不上：不起
        }
    }
    // 20261005 ZJH 一个品种都没有：BV 初始化报 0x10000000（无产品），引擎不起
    if (m_pStore->productCount() <= 0) {
        return fail(pErr, QCoreApplication::translate("AlignEngine", "对位工位 %1 的品种表为空").arg(m_ws.strName));
    }
    // 20261005 ZJH 当前品种的结果槽：先清再从 SearchData 恢复（含 Valid，S-SNP-10 / C-04）
    if (!loadRuntime(m_pStore->currentIndex(), pErr)) {
        return false;   // 20261005 ZJH 原因已写
    }
    m_bAutoAlign = false;                // 20261005 ZJH 新一轮运行从非自动对位开始
    m_nAlignTime = 1;                    // 20261005 ZJH 轮次从 1 起
    m_bHoldCommands.store(false);        // 20261006 ZJH 评审 F7：上次重装前暂停的接收随新一轮运行放开
    // 20261006 ZJH P2-2a 评审 M1：上一轮留下的内部指令与验证旗作废（stop() 收尾已清过一次；这里再清，兜住停着时迟到的投递与置位）——
    // 否则停之前没取走的内部 FACO 会在新一轮里被执行（不回 PLC 却清掉 OK 并落盘），验证旗留着则新一轮不轮询不心跳
    discardInternalState();
    m_bStop.store(false);                // 20261005 ZJH 清停止标志
    m_bExitOnStop.store(false);          // 20261005 ZJH 缺省按「挂起」停
    publishStatus();                     // 20261005 ZJH 线程起来之前先发一份快照（此时只有本线程碰运行状态）
    // 20261005 ZJH 建线程：每次 start 新建宿主（宿主一次性）
    auto pWorker = std::make_unique<Worker>(this, QStringLiteral("AlignEngine-%1").arg(m_ws.strName));
    m_pHost = std::make_unique<foundation::WorkerHost>(std::move(pWorker), m_opts.nWatchdogPeriodMs);
    // 20261005 ZJH 起不来：收拾干净
    if (!m_pHost->start()) {
        m_pHost.reset();   // 20261005 ZJH 宿主作废
        return fail(pErr, QCoreApplication::translate("AlignEngine", "对位工位 %1 的引擎线程起不来").arg(m_ws.strName));
    }
    m_bRunning.store(true);   // 20261005 ZJH 在跑
    QZ_LOGI(kLogTag, QStringLiteral("对位工位 %1 引擎启动：品种 %2，位置 %3%4").arg(m_ws.strName).arg(m_nProduct + 1).arg(m_ws.nPositionNum)
                         .arg(m_ws.bTargetObjectSeparate ? QStringLiteral("（目标对象分离）") : QString()));
    return true;   // 20261005 ZJH 起来了
}

void AlignEngine::requestStop(bool bExit) {
    // 20261006 ZJH 没在跑：什么都不做（stop() 同样会直接返回）
    if (!m_pHost) {
        return;
    }
    m_bExitOnStop.store(bExit);   // 20261006 ZJH 线程收尾时写「退出」还是「挂起」（stop() 会按同一个值再写一次）
    m_bStop.store(true);          // 20261006 ZJH 置停止标志：在途指令的每一片等待（含位置端口里的等锁、等门）都会看到它
}

void AlignEngine::stop(bool bExit) {
    // 20261005 ZJH 没在跑：什么都不做
    if (!m_pHost) {
        return;
    }
    m_bExitOnStop.store(bExit);   // 20261005 ZJH 线程收尾时写「退出」还是「挂起」
    m_bStop.store(true);          // 20261005 ZJH 先置停止标志：在途指令的每一片等待都会看到它（S-RT-02）
    const foundation::StopResult eResult = m_pHost->stop(m_opts.nStopTimeoutMs);   // 20261005 ZJH 等线程退出（超时强杀）
    // 20261005 ZJH 被强杀：协议层与端口状态不可信，之后拒绝再启动
    if (eResult == foundation::StopResult::Terminated) {
        m_bPoisoned.store(true);
        QZ_LOGF(kLogTag, QStringLiteral("对位工位 %1 引擎线程在 %2 ms 内没退出，已强制终止").arg(m_ws.strName).arg(m_opts.nStopTimeoutMs));
    }
    m_pHost.reset();          // 20261005 ZJH 宿主作废（一次性）
    m_pWorker = nullptr;      // 20261005 ZJH 线程对象已随线程收尾释放
    m_bInCommand.store(false);   // 20261006 ZJH P1-4D：线程已退（或被强杀在指令中途）：不再有在执行的指令
    discardInternalState();   // 20261006 ZJH P2-2a 评审 M1：线程已退，没取走的内部指令与验证旗作废（不带进下一轮运行）
    m_bRunning.store(false);  // 20261005 ZJH 不在跑
    publishStatus();          // 20261005 ZJH 线程已停，控制线程刷一份快照
    QZ_LOGI(kLogTag, QStringLiteral("对位工位 %1 引擎%2").arg(m_ws.strName, bExit ? QStringLiteral("退出") : QStringLiteral("停止")));
}

bool AlignEngine::waitIdle(int nMaxMs) const {
    const qint64 nDeadlineUs = foundation::nowUs() + static_cast<qint64>(std::max(0, nMaxMs)) * 1000;   // 20261006 ZJH 截止时刻（单调时钟）
    // 20261006 ZJH 线程在跑且正在执行指令就接着等；每片 ≤5 ms（只读一个原子量，不碰运行状态）
    while (m_bRunning.load() && m_bInCommand.load()) {
        // 20261006 ZJH 到点了：如实返回「还在忙」，由调用方决定照样停
        if (foundation::nowUs() >= nDeadlineUs) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));   // 20261006 ZJH 睡一小片
    }
    return true;   // 20261006 ZJH 不在执行指令（或线程没在跑）
}

bool AlignEngine::postInternalCommand(const BvCommand& cmd, QString* pErr) {
    // 20261006 ZJH P2-2a 评审 m4：白名单只放 FACO——BV 固定目标验证由界面直接调 OnlineAlignExFACO；别的指令经这个口执行会绕过 PLC 的握手与回复约定
    //（拍照族不回复却落盘、标定族走位、管理族改品种），一律拒绝并点名
    if (cmd.eCmd != BvCmd::FACO) {
        return fail(pErr, QCoreApplication::translate("AlignEngine", "对位工位 %1 的内部指令只收 FACO，不收 %2")
                              .arg(m_ws.strName, QString::fromLatin1(bvCommandName(cmd.eCmd))));
    }
    // 20261006 ZJH 没在跑：没人取
    if (!m_bRunning.load()) {
        return fail(pErr, QCoreApplication::translate("AlignEngine", "对位工位 %1 的引擎没在运行，不能执行内部指令").arg(m_ws.strName));
    }
    BvCommand cmdQueued = cmd;                        // 20261006 ZJH 入队的副本
    cmdQueued.eClass = BvCommandClass::Normal;        // 20261006 ZJH 评审 m4：类别强制为表内指令（调用方给成未知 / 已注释时不走只清触发的分支）
    std::lock_guard<std::mutex> lock(m_mutexInternal);   // 20261006 ZJH 与引擎线程互斥
    constexpr std::size_t kMaxInternal = 16;             // 20261006 ZJH 排队上限（界面一次投一条，满了说明引擎卡住了）
    // 20261006 ZJH 满了：拒绝
    if (m_queInternal.size() >= kMaxInternal) {
        return fail(pErr, QCoreApplication::translate("AlignEngine", "对位工位 %1 的内部指令排队已满").arg(m_ws.strName));
    }
    InternalItem item;                    // 20261006 ZJH P2-3 队列项（内部指令）
    item.cmd = cmdQueued;                 // 20261006 ZJH 指令
    m_queInternal.push_back(item);        // 20261006 ZJH 入队（引擎线程下一拍取）
    return true;                          // 20261006 ZJH 投好
}

bool AlignEngine::postVirtualTeach(const AlignVirtualTeachRequest& req, QString* pErr, quint64* pnRequestId) {
    // 20261006 ZJH 没在跑：没人取
    if (!m_bRunning.load()) {
        return fail(pErr, QCoreApplication::translate("AlignEngine", "对位工位 %1 的引擎没在运行，不能做虚拟对象示教").arg(m_ws.strName));
    }
    std::lock_guard<std::mutex> lock(m_mutexInternal);   // 20261006 ZJH 与引擎线程互斥
    constexpr std::size_t kMaxInternal = 16;             // 20261006 ZJH 排队上限（与内部指令同一条队列、同一个上限）
    // 20261006 ZJH 满了：拒绝
    if (m_queInternal.size() >= kMaxInternal) {
        return fail(pErr, QCoreApplication::translate("AlignEngine", "对位工位 %1 的内部指令排队已满").arg(m_ws.strName));
    }
    InternalItem item;          // 20261006 ZJH 队列项（示教）
    item.bTeach = true;         // 20261006 ZJH 示教
    item.teach = req;           // 20261006 ZJH 这一步
    item.teach.nRequestId = ++m_nTeachRequestSeq;   // 20261007 ZJH P2-5b 评审 m3：分配请求号（锁内，投递方可能不止一个线程）
    if (pnRequestId != nullptr) *pnRequestId = item.teach.nRequestId;   // 20261007 ZJH 交给调用方（界面按它等自己那一步）
    m_queInternal.push_back(item);   // 20261006 ZJH 入队
    return true;                     // 20261006 ZJH 投好
}

void AlignEngine::reloadToolParams() {
    // 20261007 ZJH 评审 M1：只置旗（任意线程、不阻塞、多次合并）。调用方（界面）先写好运行数据再调，引擎线程取品种时看到旗就重新锁存；
    // 引擎没在跑也照置：下次启动 loadRuntime 先清旗再锁存，结果相同
    m_bToolReloadPending.store(true);
}

void AlignEngine::discardInternalState() {
    std::size_t nDropped = 0;   // 20261006 ZJH 作废的内部指令条数（日志）
    {
        std::lock_guard<std::mutex> lock(m_mutexInternal);   // 20261006 ZJH 与投递方互斥（引擎线程此时不在跑）
        nDropped = m_queInternal.size();                     // 20261006 ZJH 记下条数
        m_queInternal.clear();                               // 20261006 ZJH 清空
    }
    const bool bWasChecking = m_bFixTargetCheck.exchange(false);   // 20261006 ZJH 复位验证旗，记下原值
    // 20261006 ZJH 真有东西作废：记一笔（现场能看出「停之前投的内部指令没执行」）
    if (nDropped > 0 || bWasChecking) {
        QZ_LOGI(kLogTag, QStringLiteral("对位工位 %1：作废未执行的内部指令 %2 条%3").arg(m_ws.strName).arg(nDropped)
                             .arg(bWasChecking ? QStringLiteral("，复位固定目标验证旗") : QString()));
    }
}

void AlignEngine::setDisplaySwitchListener(AlignDisplaySwitchFn fn) {
    std::lock_guard<std::mutex> lock(m_mutexEvents);   // 20261006 ZJH P2-2b 与引擎线程取监听互斥
    m_fnDisplaySwitch = std::move(fn);                  // 20261006 ZJH 换监听
}

void AlignEngine::setProductOpListener(AlignProductOpListener fn) {
    std::lock_guard<std::mutex> lock(m_mutexEvents);   // 20261006 ZJH P2-2b 与引擎线程取监听互斥
    m_fnProductOp = std::move(fn);                      // 20261006 ZJH 换监听
}

AlignEngineStatus AlignEngine::status() const {
    std::lock_guard<std::mutex> lock(m_mutexStatus);   // 20261005 ZJH 拷快照
    return m_status;                                    // 20261005 ZJH 返回副本
}

void AlignEngine::setStatusListener(AlignEngineStatusListener fn) {
    std::lock_guard<std::mutex> lock(m_mutexStatus);   // 20261005 ZJH 与 publishStatus 取监听互斥
    m_fnListener = std::move(fn);                       // 20261005 ZJH 换监听
}

// ============================================================================
// 20261005 ZJH 线程侧
// ============================================================================

void AlignEngine::onThreadStarted(Worker* pWorker) {
    m_pWorker = pWorker;       // 20261005 ZJH 长指令的等待里经它喂看门狗
    m_pLink->markRunning();    // 20261005 ZJH 回到运行：下次挂起再写一次 2（S-HSK-08）
    QString strErr;            // 20261005 ZJH 下发失败原因
    // 20261005 ZJH S-CFG-13：运行开始按当前品种的 Camera.xml 下发曝光、增益（没有这份就算成功）；失败只报警，不阻止运行
    if (!applyProductCameras(m_nProduct, &strErr)) {
        logProcess(QCoreApplication::translate("AlignEngine", "下发品种相机参数失败：%1").arg(strErr));
    }
    publishStatus();           // 20261005 ZJH 线程已起
}

void AlignEngine::onPollingStarted() {
    m_pLink->resetHeartbeatClock(foundation::nowUs() / 1000);   // 20261005 ZJH 心跳计时起点：启动延时之后
    m_bStartupDelayDone.store(true);                            // 20261006 ZJH P1-4D：启动延时等过了，之后再起线程（= BV 恢复运行）不再等
}

void AlignEngine::onThreadStopping() {
    BvIoReport rep;   // 20261005 ZJH 状态写的结果
    // 20261005 ZJH S-HSK-08：挂起只写一次 2、退出写 3（在线状态选项开时；BvLink 自己看选项）
    const BvStatusWrite eWrite = m_bExitOnStop.load() ? m_pLink->writeExit(&rep) : m_pLink->writeSuspended(&rep);
    // 20261005 ZJH 写失败：只记通信状态
    if (eWrite == BvStatusWrite::Failed) {
        noteIoError(rep);
    }
    m_pWorker = nullptr;   // 20261005 ZJH 线程对象马上随线程收尾释放
    publishStatus();       // 20261005 ZJH 最后一份线程侧快照
}

bool AlignEngine::stopRequested() const {
    return m_bStop.load();   // 20261005 ZJH stop() 置位即真
}

bool AlignEngine::sleepSliced(int nMs) {
    int nLeft = std::max(0, nMs);   // 20261005 ZJH 还剩多少 ms
    // 20261005 ZJH 每片 ≤50 ms：看停止标志、喂看门狗（S-RT-02：所有等待都能被打断）
    while (nLeft > 0) {
        // 20261005 ZJH 停了：打断
        if (stopRequested()) {
            return false;
        }
        const int nSlice = std::min(nLeft, kBvMaxWaitSliceMs);                   // 20261005 ZJH 这一片
        std::this_thread::sleep_for(std::chrono::milliseconds(nSlice));         // 20261005 ZJH 睡一片
        nLeft -= nSlice;                                                         // 20261005 ZJH 扣掉
        feedWatchdog();                                                          // 20261005 ZJH 喂狗
    }
    return !stopRequested();   // 20261005 ZJH 睡完时刚好停了也算被打断
}

void AlignEngine::feedWatchdog() {
    // 20261005 ZJH 只在引擎线程上、线程对象还在时喂
    if (m_pWorker != nullptr) {
        m_pWorker->feed();
    }
}

int AlignEngine::tick() {
    // 20261005 ZJH 停止中：不再轮询
    if (stopRequested()) {
        return -1;
    }
    // 20261006 ZJH P2-2a ⓪ 内部指令（界面经 postInternalCommand 投进来的）：先于 PLC 轮询执行，一拍一条、一律不回复
    InternalItem itemInternal;    // 20261006 ZJH 取出的内部队列项（20261006 ZJH P2-3：指令或虚拟对象示教）
    bool bHasInternal = false;    // 20261006 ZJH 有没有
    // 20261006 ZJH 组合根要重装（已暂停接收）时内部指令也不取，留到恢复运行
    if (!m_bHoldCommands.load()) {
        std::lock_guard<std::mutex> lock(m_mutexInternal);   // 20261006 ZJH 与投递方互斥
        if (!m_queInternal.empty()) {
            itemInternal = m_queInternal.front();            // 20261006 ZJH 取队头
            m_queInternal.pop_front();                       // 20261006 ZJH 出队
            bHasInternal = true;                             // 20261006 ZJH 有
        }
    }
    if (bHasInternal) {
        m_bInCommand.store(true);   // 20261006 ZJH 进指令（重装前 waitIdle 等它）
        m_bInternalCmd = true;      // 20261006 ZJH 内部指令：replyAllowed 一律不回
        // 20261006 ZJH 执行体抛出的异常在这里兜住（同 PLC 指令）
        const QString strName = itemInternal.bTeach ? QStringLiteral("VirtualTeach") : commandName(itemInternal.cmd);   // 20261006 ZJH 日志名
        try {
            // 20261006 ZJH P2-3：示教一步走自己的执行体（不是 PLC 指令，不计指令数）
            if (itemInternal.bTeach) {
                executeVirtualTeach(itemInternal.teach);
            } else {
                executeCommand(itemInternal.cmd);
            }
        } catch (const std::exception& e) {
            QZ_LOGE(kLogTag, QStringLiteral("对位工位 %1 执行内部指令 %2 时异常：%3").arg(m_ws.strName, strName, QString::fromLocal8Bit(e.what())));
        } catch (...) {
            QZ_LOGE(kLogTag, QStringLiteral("对位工位 %1 执行内部指令 %2 时未知异常").arg(m_ws.strName, strName));
        }
        m_bInternalCmd = false;      // 20261006 ZJH 复位
        m_bInCommand.store(false);   // 20261006 ZJH 出指令
        return m_opts.nAfterCommandMs;   // 20261006 ZJH 执行过指令：按指令后节拍
    }
    // 20261006 ZJH P2-2a 固定目标验证中（S-CMD-15）：BV 工作线程见到 m_bIsExecuteFixTargetCheck 直接 continue（VA.cpp:1165）——
    // 不写心跳、不轮询 PLC（PLC 的触发留在 B+0 上，验证结束后再收），只执行内部指令
    if (m_bFixTargetCheck.load()) {
        return m_opts.nPollIdleMs;   // 20261006 ZJH 按空闲节拍再看
    }
    const qint64 nNowMs = foundation::nowUs() / 1000;   // 20261005 ZJH 现在（ms，单调时钟）
    BvIoReport repBeat;                                  // 20261005 ZJH 心跳写的结果
    // 20261005 ZJH ① 心跳（到期才重开链路 / 写 B+48；S-HSK-08）
    if (m_pLink->heartbeat(nNowMs, &repBeat) == BvStatusWrite::Failed) {
        noteIoError(repBeat);   // 20261005 ZJH 只记通信状态
    }
    // 20261029 ZJH 全仓审核 A1-3：先置「在执行指令」、再看暂停接收，最后才轮询。轮询读到触发会当场清 B+0（这条指令已被收下），
    // 原来置位晚于轮询：重装前的 waitIdle / 共同截止正撞在轮询读里时看到「闲着」、立刻停机，这条指令随后按「停机中不回复」收场，PLC 收不到回复。
    // 先后关系（两边都是顺序一致的原子操作）：引擎「置在执行 → 读暂停」，控制线程「置暂停 → 读在执行」——两边至少有一边看得到对方：
    // 要么引擎看到暂停、不轮询（马上落下）；要么控制线程看到在执行、等它连同回复一起做完
    m_bInCommand.store(true);
    // 20261006 ZJH 评审 F7：组合根要重装，已暂停接收——不读指令块（PLC 的触发留在 B+0 上，恢复运行后再收，同 BV 挂起先停接收）
    if (m_bHoldCommands.load()) {
        m_bInCommand.store(false);   // 20261029 ZJH 不轮询：马上落下
        return m_opts.nPollIdleMs;   // 20261006 ZJH 按空闲节拍再看（停止标志一来下一拍就退出）
    }
    BvCommand cmd;          // 20261005 ZJH 收到的指令
    BvIoReport repPoll;     // 20261005 ZJH 轮询读写的结果
    // 20261005 ZJH ② 轮询：读到触发下一帧一定是写 B+0=0（S-HSK-01），清零失败本轮作废
    const BvPollStatus ePoll = m_pLink->pollCommand(&cmd, &repPoll);
    // 20261029 ZJH 全仓审核 A1-3：没收下指令（没触发 / 读失败 / 清零失败）：立即落下「在执行」
    if (ePoll != BvPollStatus::Command) {
        m_bInCommand.store(false);
    }
    // 20261005 ZJH 按轮询结果处置
    switch (ePoll) {
        case BvPollStatus::NoTrigger:
            // 20261005 ZJH 读通了：通信恢复（只在从失败转回时记一笔）
            if (m_eLastIoError != BvIoError::None) {
                logProcess(QCoreApplication::translate("AlignEngine", "PLC 通信恢复"));
                m_eLastIoError = BvIoError::None;   // 20261005 ZJH 清通信失败
                m_strLastIoError.clear();           // 20261005 ZJH 清原文
                publishStatus();                    // 20261005 ZJH 刷快照
            }
            break;
        case BvPollStatus::ReadFailed:
        case BvPollStatus::BadReply:
        case BvPollStatus::ClearFailed:
            noteIoError(repPoll);   // 20261005 ZJH 记通信失败（按未触发处理，下一拍再读）
            break;
        case BvPollStatus::Command:
            // 20261006 ZJH P1-4D：进指令（组合根重装前 waitIdle 等它落下）。20261029 ZJH 全仓审核 A1-3：「在执行」已在轮询之前置上，这里不再置
            // 20261005 ZJH ③ 执行：执行体抛出的异常在这里兜住，引擎线程不能因一条指令死掉
            try {
                executeCommand(cmd);
            } catch (const std::exception& e) {
                QZ_LOGE(kLogTag, QStringLiteral("对位工位 %1 执行指令 %2 时异常：%3").arg(m_ws.strName, commandName(cmd), QString::fromLocal8Bit(e.what())));
            } catch (...) {
                QZ_LOGE(kLogTag, QStringLiteral("对位工位 %1 执行指令 %2 时未知异常").arg(m_ws.strName, commandName(cmd)));
            }
            m_pLink->finishCommand();   // 20261005 ZJH 指令结束：之后心跳才会写 B+48
            m_bInCommand.store(false);  // 20261006 ZJH P1-4D：出指令（回复已写完或按规则不回）
            break;
    }
    // 20261005 ZJH ④ 下一拍：执行过指令 5 ms、没有 80 ms（S-HSK-02）
    return (ePoll == BvPollStatus::Command) ? m_opts.nAfterCommandMs : m_opts.nPollIdleMs;
}

// ============================================================================
// 20261005 ZJH 指令分派
// ============================================================================

void AlignEngine::executeCommand(const BvCommand& cmd) {
    m_cmd = CommandCtx();                          // 20261005 ZJH 新指令的执行记录
    m_cmd.cmd = cmd;                               // 20261005 ZJH 指令本体
    m_cmd.nStartUs = foundation::nowUs();          // 20261005 ZJH 开始时刻
    m_eLastError = AlignErrCode::Ok;               // 20261005 ZJH BV 每条指令开始 InitErrCode 清零
    m_vecLastErrorPos.clear();                     // 20261005 ZJH 清出错位置
    m_strLastError.clear();                        // 20261005 ZJH 清说明
    const QString strName = commandName(cmd);      // 20261005 ZJH 指令名
    // 20261005 ZJH S-LOG-02 风格的收令译文：名字 + P1..P5（如 "FOBC 5 1 0 0 1"）
    logProcess(QStringLiteral("%1 %2 %3 %4 %5 %6").arg(strName).arg(cmd.anP[0]).arg(cmd.anP[1]).arg(cmd.anP[2]).arg(cmd.anP[3]).arg(cmd.anP[4]));
    // 20261005 ZJH S-LOG-01：指令前后成对写，格式与 BV 运行日志一致（现场分析工具逐行对比）
    logProcess(QStringLiteral("+指令[%1]:开始执行").arg(strName));   // i18n: skip
    // 20261005 ZJH 按类分派：表内 PLC 指令交执行体，其余只清触发（已清）
    if (cmd.eClass == BvCommandClass::Normal) {
        dispatchNormal(cmd);
    } else {
        handleSilentClass(cmd);
    }
    // 20261005 ZJH X-35 / QZ-33【修】：每条顶层指令结束复位「自动对位中」与轮次（BV 的 FCNT 置真不复位、轮次从不复位，
    // 之后独立的对象拍照会误用视觉记录的当前位与延时 2）
    m_bAutoAlign = false;   // 20261005 ZJH 复位
    m_nAlignTime = 1;       // 20261005 ZJH 复位
    // 20261006 ZJH P2-2b 码 19 / 20 的局部尺寸复核索引：指令结束清（BV FTGT / FOBJ 结束时复位，03 §3.1）
    m_nCheckTargetDistanceIndex = 0;
    m_nCheckObjectDistanceIndex = 0;
    m_dLastCmdMs = static_cast<double>(foundation::nowUs() - m_cmd.nStartUs) / 1000.0;   // 20261005 ZJH 耗时
    logProcess(QStringLiteral("-指令[%1]:执行结束 耗时:%2ms").arg(strName).arg(m_dLastCmdMs, 0, 'f', 3));   // i18n: skip
    ++m_nCommandCount;      // 20261005 ZJH 处理完一条
    publishStatus();        // 20261005 ZJH 刷快照、通知监听
}

void AlignEngine::dispatchNormal(const BvCommand& cmd) {
    // 20261005 ZJH 指令 → 执行体的表（管理族、拍照族、对位族、标定族）。用表而不是 switch：BvCmd 有 70 多个值，switch 要么写全、要么写 default
    using Handler = void (AlignEngine::*)(const BvCommand&);
    struct Entry {
        BvCmd eCmd;       // 20261005 ZJH 指令
        Handler fn;       // 20261005 ZJH 执行体
    };
    static const Entry s_arrHandlers[] = {
        {BvCmd::FRST, &AlignEngine::cmdFrst}, {BvCmd::FCHK, &AlignEngine::cmdFchk},     // 20261005 ZJH 复位、握手
        {BvCmd::FSPC, &AlignEngine::cmdFspc}, {BvCmd::FGSP, &AlignEngine::cmdFgsp},     // 20261005 ZJH 切品种、取品种
        {BvCmd::FSSV, &AlignEngine::cmdFssv}, {BvCmd::FGAL, &AlignEngine::cmdFgal},     // 20261005 ZJH 存品种、取精度
        {BvCmd::FALL, &AlignEngine::cmdFall}, {BvCmd::FGAC, &AlignEngine::cmdFgac},     // 20261005 ZJH 设精度、取次数
        {BvCmd::FALC, &AlignEngine::cmdFalc}, {BvCmd::FGOF, &AlignEngine::cmdFgof},     // 20261005 ZJH 设次数、取补偿
        {BvCmd::FOFS, &AlignEngine::cmdFofs}, {BvCmd::FGPO, &AlignEngine::cmdFgpo},     // 20261005 ZJH 设补偿、取偏差
        {BvCmd::FTGT, &AlignEngine::cmdFtgt}, {BvCmd::FTGC, &AlignEngine::cmdFtgc},     // 20261005 ZJH 目标拍照
        {BvCmd::FOBJ, &AlignEngine::cmdFobj}, {BvCmd::FOBC, &AlignEngine::cmdFobc},     // 20261005 ZJH 对象拍照
        {BvCmd::FCNT, &AlignEngine::cmdFcnt}, {BvCmd::FCNO, &AlignEngine::cmdFcno},     // 20261005 ZJH 图像中心十字
        {BvCmd::FACO, &AlignEngine::cmdFaco}, {BvCmd::FALG, &AlignEngine::cmdFalg},     // 20261005 ZJH 只算偏差、一次对位
        {BvCmd::FAAL, &AlignEngine::cmdFaal}, {BvCmd::FAAC, &AlignEngine::cmdFaac},     // 20261005 ZJH 视觉自驱闭环
        {BvCmd::FXYA, &AlignEngine::cmdFxya},                                            // 20261005 ZJH 对象候补闭环
        {BvCmd::FCLB, &AlignEngine::cmdFclb}, {BvCmd::FCCI, &AlignEngine::cmdFcci},     // 20261005 ZJH 标定、复制标定
        {BvCmd::FMCO, &AlignEngine::cmdFmco}, {BvCmd::FAFO, &AlignEngine::cmdFafo},     // 20261006 ZJH P2-2a 多组补偿、目标固定补偿
        {BvCmd::FGTW, &AlignEngine::cmdFgtw}, {BvCmd::FGTP, &AlignEngine::cmdFgtp},     // 20261006 ZJH P2-2b 跨 PC 目标：拍目标写临时区
        {BvCmd::FGAP, &AlignEngine::cmdFgap}, {BvCmd::FGTC, &AlignEngine::cmdFgtc},     // 20261006 ZJH P2-2b 相对图像中心的偏差
        {BvCmd::FTGG, &AlignEngine::cmdFtgg}, {BvCmd::FOBG, &AlignEngine::cmdFobg},     // 20261006 ZJH P2-2b 回读像点
        {BvCmd::FWLD, &AlignEngine::cmdFwld}, {BvCmd::FWDR, &AlignEngine::cmdFwdr},     // 20261006 ZJH P2-2b 查平台坐标 / 半径
        {BvCmd::FGOW, &AlignEngine::cmdFgow}, {BvCmd::FSPE, &AlignEngine::cmdFspe},     // 20261006 ZJH P2-2b 拍对象取平台坐标、预切曝光
        {BvCmd::FCPI, &AlignEngine::cmdFcpi},                                            // 20261006 ZJH P2-2b 切显示工位
        {BvCmd::FPEP, &AlignEngine::cmdFpep}, {BvCmd::FPCP, &AlignEngine::cmdFpcp},     // 20261006 ZJH P2-2b 清空 / 复制品种
        {BvCmd::FPRN, &AlignEngine::cmdFprn},                                            // 20261006 ZJH P2-2b 品种改名
        {BvCmd::FVAS, &AlignEngine::cmdFvas}, {BvCmd::FVPC, &AlignEngine::cmdFvpc},     // 20261006 ZJH P2-3 虚拟 Mark 开关、位置虚拟模式与产品尺寸
    };
    // 20261005 ZJH 查表执行
    for (const Entry& e : s_arrHandlers) {
        // 20261005 ZJH 找到：执行
        if (e.eCmd == cmd.eCmd) {
            (this->*e.fn)(cmd);
            return;   // 20261005 ZJH 执行完
        }
    }
    handleNotImplemented(cmd);   // 20261005 ZJH 表内但本引擎还没实现（含 P1 之外的指令）
}

void AlignEngine::handleSilentClass(const BvCommand& cmd) {
    // 20261005 ZJH 按类报警（S-HSK-07 / S-HSK-09）：未知 / 已注释 / 换算失败报 5001、握手前的指令报「握手失败」，2/3/4/66 与握手前 P1≠10 的 FCHK 不报警
    switch (cmd.eClass) {
        case BvCommandClass::Normal:
            break;   // 20261005 ZJH 不会到这里（由 dispatchNormal 处理）
        case BvCommandClass::Commented:
            setError(AlignErrCode::CmdCommCommandUnknow, {}, QCoreApplication::translate("AlignEngine", "指令码 %1 的解析分支在 BetterVision 里已注释").arg(cmd.nCode));
            break;
        case BvCommandClass::Unknown:
            setError(AlignErrCode::CmdCommCommandUnknow, {}, QCoreApplication::translate("AlignEngine", "未知指令码 %1").arg(cmd.nCode));
            break;
        case BvCommandClass::AxisConvertFailed:
            setError(AlignErrCode::CmdCommCommandUnknow, {}, QCoreApplication::translate("AlignEngine", "指令码 %1 块尾轴位换算失败，按未知指令处理").arg(cmd.nCode));
            break;
        case BvCommandClass::HandshakeRejected:
            setError(AlignErrCode::CmdCommCommandUnknow, {}, QCoreApplication::translate("AlignEngine", "握手失败：特殊握手成功前收到指令码 %1，丢弃").arg(cmd.nCode));
            break;
        case BvCommandClass::VisionSide:
            logProcess(QCoreApplication::translate("AlignEngine", "PLC 发来视觉主动指令码 %1：只清触发、不回复").arg(cmd.nCode));
            break;
        case BvCommandClass::HandshakeIgnored:
            logProcess(QCoreApplication::translate("AlignEngine", "特殊握手成功前收到 P1≠10 的 FCHK：丢弃、不回复"));
            break;
    }
    // 20261005 ZJH X-55【兼】：缺省照 BV 不回复；修正开关 bReplyFailInsteadOfSilence 打开时回 [原码, 失败] + 触发（BvLink 判类）
    if (!replyAllowed()) {
        return;   // 20261005 ZJH 停机中不回复
    }
    bool bReplied = false;                                                   // 20261005 ZJH 回了没有
    const BvIoReport rep = m_pLink->replySilentAsFailure(cmd, &bReplied);    // 20261005 ZJH 按开关
    // 20261005 ZJH 回了：记回复结果
    if (bReplied) {
        noteReply(rep, m_pLink->resultCode(BvResultKind::Fail));
    }
}

void AlignEngine::handleNotImplemented(const BvCommand& cmd) {
    // 20261005 ZJH S-HSK-07 / QZ-32：Quartz 尚未实现的指令按未知处理——触发已清、不回复、报警注明「未实现」
    setError(AlignErrCode::CmdCommCommandUnknow, {},
             QCoreApplication::translate("AlignEngine", "指令 %1（码 %2）未实现").arg(commandName(cmd)).arg(cmd.nCode));
    // 20261005 ZJH X-55 修正开关打开：与未知指令同样回 [原码, 失败] + 触发（没有合帧分支）
    if (m_pLink->options().bReplyFailInsteadOfSilence && replyAllowed()) {
        const BvIoReport rep = m_pLink->replyRawResult(cmd.nCode, BvResultKind::Fail);   // 20261005 ZJH B+52 [原码, 失败] → 触发
        noteReply(rep, m_pLink->resultCode(BvResultKind::Fail));                          // 20261005 ZJH 记回复
    }
}

// ============================================================================
// 20261005 ZJH 回复
// ============================================================================

bool AlignEngine::replyAllowed() {
    // 20261006 ZJH P2-2a：内部指令（固定目标验证等由界面投进来的）一律不回复 PLC（S-SNP-09：内部调用不回复）
    if (m_bInternalCmd) {
        logProcess(QCoreApplication::translate("AlignEngine", "内部指令，不回复 PLC"));
        return false;   // 20261006 ZJH 不回
    }
    // 20261005 ZJH 停机中不回复：BV 挂起时先停两个口的接收（SuspendWorkThread），在途指令的回复必然写不出去；
    // Quartz 直接不写，免得停机被一串注定失败的写拖到强杀时限
    if (stopRequested()) {
        logProcess(QCoreApplication::translate("AlignEngine", "停止运行中，本条指令不回复"));
        return false;   // 20261005 ZJH 不回
    }
    return true;   // 20261005 ZJH 可以回
}

void AlignEngine::noteReply(const BvIoReport& rep, int nResultCode) {
    m_cmd.bReplied = true;              // 20261005 ZJH 回复过（写失败也算尝试过）
    m_cmd.bReplyOk = rep.bOk;           // 20261005 ZJH 帧都写成功
    m_cmd.nResultCode = nResultCode;    // 20261005 ZJH 结果码 R
    // 20261005 ZJH 写失败：任一帧失败后续不发、不重试（X-63），PLC 只能等自己的超时；这里只记
    if (!rep.bOk) {
        noteIoError(rep);   // 20261005 ZJH 通信状态
        // 20261005 ZJH 指令本身没出错时才记成「写入失败」，别盖掉真正的原因
        if (m_eLastError == AlignErrCode::Ok) {
            setError(AlignErrCode::CommProRegAnalysizeWriteResultErr, {}, rep.strMsg);
        }
    }
}

void AlignEngine::replyResult(BvCmd eCmd, BvResultKind eKind, const std::vector<BvFrame>& vecPre, const std::vector<std::int32_t>& vecExtras) {
    // 20261005 ZJH 停机中不回
    if (!replyAllowed()) {
        return;
    }
    const BvIoReport rep = m_pLink->replyResult(eCmd, eKind, vecPre, vecExtras);   // 20261005 ZJH 数据块 → 结果块 → 触发
    noteReply(rep, m_pLink->resultCode(eKind));                                     // 20261005 ZJH 记
}

void AlignEngine::replyWithAxis(BvCmd eCmd, BvResultKind eKind, const Axis3& axis, const std::vector<BvFrame>& vecPre) {
    // 20261005 ZJH 停机中不回
    if (!replyAllowed()) {
        return;
    }
    // 20261005 ZJH 合帧一帧 / 分体 MOVE_POS → 结果 → 触发；20261006 ZJH P2-2a 先写 vecPre（Bench 区）
    const BvIoReport rep = m_pLink->replyResultWithAxis(eCmd, eKind, axis, vecPre);
    noteReply(rep, m_pLink->resultCode(eKind));                               // 20261005 ZJH 记
    std::array<std::int32_t, 3> anAxis{};                                     // 20261005 ZJH 轴位整数（译文日志用）
    // 20261005 ZJH S-LOG-02 回复译文：「名 R X Y D」带号整数（如 "FOBC +0 +5103 +8747 +4932"，05 §12 G2）；编不出的已按失败记过，不再写译文
    if (m_pLink->packXyd(axis, true, &anAxis)) {
        logProcess(QStringLiteral("%1 %2 %3 %4 %5").arg(QString::fromLatin1(bvCommandName(eCmd)), signedText(m_pLink->resultCode(eKind)),
                                                        signedText(anAxis[0]), signedText(anAxis[1]), signedText(anAxis[2])));
    }
}

QString AlignEngine::signedText(qint64 n) {
    // 20261005 ZJH 非负数补「+」（BV 译文 %+d 口径），负数自带「-」
    return (n >= 0 ? QStringLiteral("+") : QString()) + QString::number(n);
}

void AlignEngine::replyCodeOnly(BvCmd eCmd) {
    // 20261005 ZJH 停机中不回
    if (!replyAllowed()) {
        return;
    }
    const BvIoReport rep = m_pLink->replyCodeOnly(eCmd);   // 20261005 ZJH B+52 [码] → 触发（没有 R）
    // 20261006 ZJH P2-2c D-144：线上没有 R，状态里按本模式的成功码记（双字 0、单字 1）——原来恒记 0，单字下界面把 FRST / FCHK 显示成失败
    noteReply(rep, m_pLink->resultCode(BvResultKind::Ok));
}

void AlignEngine::replyDesignSilence(BvCmd eCmd, const QString& strWhy) {
    // 20261005 ZJH X-55【兼】：BV 设计内的不回复（非法位置码等 else 分支）。缺省照抄不回；修正开关打开时回本指令的失败
    logProcess(QCoreApplication::translate("AlignEngine", "按 BetterVision 不回复：%1").arg(strWhy));
    // 20261005 ZJH 修正开关
    if (m_pLink->options().bReplyFailInsteadOfSilence) {
        replyResult(eCmd, BvResultKind::Fail);   // 20261005 ZJH 回失败
    }
}

std::vector<BvFrame> AlignEngine::backupFrame(const Axis3& v) {
    BvFrame frame;   // 20261005 ZJH BK 区帧
    // 20261005 ZJH FGAL / FGOF / FGPO 的 BK 区不排 YXD（源码核实，K-19）；整数化越界 / 非有限编不出（D-013：一帧不写，指令按失败）
    if (!m_pLink->frameBackup(v, false, &frame)) {
        setError(AlignErrCode::CommProRegPackErr, {}, QCoreApplication::translate("AlignEngine", "数据超出整数化范围，编不出 BK 区"));
        return {};   // 20261005 ZJH 空 = 编不出
    }
    return {frame};   // 20261005 ZJH 一帧
}

// ============================================================================
// 20261005 ZJH 运行数据与状态
// ============================================================================

bool AlignEngine::loadRuntime(int nProduct, QString* pErr) {
    const std::shared_ptr<const AlignSearchData> pSearch = m_pStore->searchData(nProduct);   // 20261005 ZJH 该品种的 SearchData 快照
    // 20261005 ZJH 品种号越界
    if (!pSearch) {
        return fail(pErr, QCoreApplication::translate("AlignEngine", "对位工位 %1：品种 %2 不存在").arg(m_ws.strName).arg(nProduct + 1));
    }
    const AlignStoreShape shape = m_ws.storeShape();   // 20261005 ZJH 工位形状
    AlignSearchData data = *pSearch;                    // 20261005 ZJH 拷一份做工作副本
    QString strShapeErr;                                // 20261005 ZJH 形状不符的原因
    // 20261005 ZJH 形状与工位不一致（位置数改过）：按空缓存起，只告警（SearchData 只是缓存）
    if (!data.matchesShape(shape, &strShapeErr)) {
        QZ_LOGW(kLogTag, QStringLiteral("对位工位 %1 品种 %2 的 SearchData 形状不符（%3），按空缓存起").arg(m_ws.strName).arg(nProduct + 1).arg(strShapeErr));
        data = AlignSearchData::makeDefault(shape);   // 20261005 ZJH 空缓存
    }
    // 20261005 ZJH C-04 / BV InitAlignTool：先把全部 OK 清掉，再从文件恢复——这里「恢复」就是整份换成该品种的文件内容
    m_search = data;
    const int nN = shape.nPositionNum;                                       // 20261005 ZJH 位置数
    const bool bFile = QFile::exists(m_pStore->searchPath(nProduct));        // 20261005 ZJH 文件在 = BV Load*PosInfo 建了轴位槽
    m_vecTargetAxisKnown = QVector<bool>(nN, bFile);                         // 20261005 ZJH 目标轴位槽有没有值
    m_vecObjectAxisKnown = QVector<bool>(nN, bFile);                         // 20261005 ZJH 对象轴位槽有没有值
    m_vecObjectAxisAlign.resize(nN);                                         // 20261005 ZJH 对位用的对象轴位
    bool bTargetAll = nN > 0;                                                // 20261005 ZJH 目标全 OK
    bool bObjectAll = nN > 0;                                                // 20261005 ZJH 对象全 OK
    // 20261005 ZJH 逐位置：对位用的对象轴位取恢复的轴位槽；按 Valid 重设两个「已拍好」旗（IsAllMarkImagePosOK）
    for (int i = 0; i < nN; ++i) {
        m_vecObjectAxisAlign[i] = m_search.vecObject[i].axisPlatform;   // 20261005 ZJH 恢复
        bTargetAll = bTargetAll && m_search.vecTarget[i].bValid;         // 20261005 ZJH 目标
        bObjectAll = bObjectAll && m_search.vecObject[i].bValid;         // 20261005 ZJH 对象
    }
    m_bTargetSucceed = bTargetAll;   // 20261005 ZJH 目标已拍好
    m_bObjectSucceed = bObjectAll;   // 20261005 ZJH 对象已拍好
    m_nProduct = nProduct;           // 20261005 ZJH 当前品种
    // 20261006 ZJH P2-2b R-066（主会话裁定：照 BV）：BV InitAlignTool 只在 m_pAlignerTool 为空时新建对位工具（VA.cpp:30607-30609），
    // 切品种与挂起 / 恢复都沿用同一个工具，SetMarkNum 对已有成员只 resize（BAT:701-735）——工具里的最近输出（P / C / O / A）、
    // 残留偏差与 K-11 旧值表（m_ObjectMarkPlatformPos）都跨启停、跨切品种保留。所以这里**不再清零**它们（只在构造时初始化）：
    // FGPO 回的仍是上一次的 P，FALG 失败带的 A 仍含上一次的残留平台偏差，拍完即对位失败带的轴位仍是上一次的输出。
    // 旧值表长度跟位置数（构造时已按 N 建好；位置数不会在引擎生命期里变，这里只兜底）
    if (m_vecObjectPlatCache.size() != static_cast<std::size_t>(std::max(0, nN))) {
        m_vecObjectPlatCache.assign(static_cast<std::size_t>(std::max(0, nN)), CoordPos());   // 20261006 ZJH 长度不对才重建（缺省构造的 0）
    }
    // 20261006 ZJH 评审 F2：对位工具换成这个品种的参数（BV SetProductAlignerParam）——三个粘滞号取这个品种自己记下的，没设过的是 0
    const OffsetIndexSet idx = m_mapOffsetIndex.value(nProduct);   // 20261006 ZJH 没有这一格时值初始化 = 全 0（BV 构造初值）
    m_nOffsetIndex = idx.nOffset;          // 20261006 ZJH 补偿号
    m_nBenchOffsetIndex = idx.nBench;      // 20261006 ZJH 下料补偿号
    m_nTarFixOffsetIndex = idx.nTarFix;    // 20261006 ZJH 目标固定补偿号
    // 20261006 ZJH P2-2a 评审 M2：扩展号**不**在这里归 0（原 R-048 的推断不成立，已订正）——BV InitAlignTool 只在 m_pAlignerTool 为空时新建
    // 对位工具（VA.cpp:30607-30609），切品种与挂起 / 恢复都沿用同一个工具，m_nAlignnExProductIndex 只在构造与 SetAlignExProductIndex 赋值；
    // 所以启动与 FSPC 都保留上一条指令设的扩展号（构造时为 0，越界已由 clampExIndex 归 0，扩展数随配置不变）
    // 20261006 ZJH P2-2a：扩展槽与多目标槽从这个品种的 SearchData 恢复（BV LoadTarget/ObjectPosInfo 读 ProducetMultiEx* / MutiTargetResult*）；
    // 组数与配置不符（扩展数 / 多目标开关改过）就按空槽起
    m_vecEx.clear();             // 20261006 ZJH 先清
    m_vecMultiTarget.clear();    // 20261006 ZJH 先清
    if (extensionEnabled() && data.vecEx.size() == 1 + m_ws.nCalibExtensionNum) {
        m_vecEx = data.vecEx;    // 20261006 ZJH 恢复扩展槽（形状已在 matchesShape 核过）
    }
    if (m_ws.options.bEnableMultiTarget && data.vecMultiTarget.size() == kBvMultiTargetMax) {
        m_vecMultiTarget = data.vecMultiTarget;   // 20261006 ZJH 恢复多目标槽
    }
    ensureP2Slots();             // 20261006 ZJH 没恢复的按空槽补齐
    // 20261006 ZJH P2-3 D-149：对位工具换成这个品种的参数（BV InitAlignTool → SetProductAlignerParam，VA:30674）——锁存虚拟对象使能与产品尺寸。
    // 20261007 ZJH 评审 M1：先清界面的重载请求再锁存（清之后才投来的请求留到下一条指令再锁一次，结果相同；清之前投来的这次锁存已经覆盖）
    m_bToolReloadPending.store(false);
    latchToolParams(nProduct);
    // 20261006 ZJH P2-3 虚拟对象结果槽按位置数补齐（BV 对位工具 SetMarkNum 只 resize，已有的结果跨切品种保留，同 R-066）
    if (m_vecVirtualSlots.size() != nN) {
        m_vecVirtualSlots.resize(nN);
    }
    return true;                     // 20261005 ZJH 装好
}

Axis3 AlignEngine::currentMovementAxis() const {
    // 20261006 ZJH a0 下标：不分离取最后一个、分离取前半最后一个；20261006 ZJH P2-3 分离 + 位置虚拟 + 对象虚拟时按模式取（BAT:26585-26624）
    const int nBase = absoluteBaseIndexNow();
    // 20261006 ZJH 下标越界（位置数为 0 / 对象轴位表没建）：BV 会 .at() 抛异常，这里按 0 给（只用于失败回复，PLC 以 R 为准）
    if (nBase < 0 || nBase >= m_vecObjectAxisAlign.size()) {
        return Axis3();
    }
    bool bOk = false;                                                       // 20261006 ZJH 当前品种取到没有
    const AlignProduct product = effectiveProduct(m_nProduct, &bOk);        // 20261006 ZJH 当前品种（工具里的产品参数：反向开关在这里）
    const OutputReverseFlags reverse = bOk ? product.outputReverse : OutputReverseFlags();   // 20261006 ZJH 取不到品种就不取反
    Axis3 axis;                                                             // 20261006 ZJH 结果 A
    // 20261006 ZJH A = a0 + s⊙(残留平台偏差)（BAT:26581-26726；m_poseRawPlatform 只在求解成功时写）。
    // 20261006 ZJH P2-2b R-066：残留偏差跨启停、跨切品种保留（BV 对位工具不重建），只在引擎构造时为 0——没对过位才是 a0 本身。
    // 直线驱动越界（X-05）算不出来：按 a0 给（偏差那一份为 0）
    if (absoluteTargetAxis(m_poseRawPlatform, m_vecObjectAxisAlign[nBase], m_ws.platform, reverse, &axis) != AlignStatus::Ok) {
        return m_vecObjectAxisAlign[nBase];
    }
    return axis;   // 20261006 ZJH 现算的绝对位
}

AlignProduct AlignEngine::effectiveProduct(int nProduct, bool* pbOk) const {
    const std::shared_ptr<const AlignProductTable> pTable = m_pStore->products();   // 20261005 ZJH 品种表快照
    const AlignProduct* pProduct = pTable ? pTable->product(nProduct) : nullptr;    // 20261005 ZJH 该品种
    // 20261005 ZJH 不存在
    if (pProduct == nullptr) {
        *pbOk = false;            // 20261005 ZJH 失败
        return AlignProduct();    // 20261005 ZJH 缺省
    }
    AlignProduct product = *pProduct;   // 20261005 ZJH 存档的副本
    const auto it = m_mapOverlay.constFind(nProduct);   // 20261005 ZJH 内存里还没存盘的改动
    // 20261005 ZJH 叠上未存盘的改动（BV 的产品参数在内存里，FALL / FALC 改了不落盘）
    if (it != m_mapOverlay.constEnd()) {
        // 20261005 ZJH 改过精度
        if (it->bPrecision) {
            product.precision.dX = it->dX;   // 20261005 ZJH X
            product.precision.dY = it->dY;   // 20261005 ZJH Y
            product.precision.dD = it->dD;   // 20261005 ZJH D
        }
        // 20261005 ZJH 改过最多次数
        if (it->bMaxTimes) {
            product.precision.nMaxTimes = it->nMaxTimes;
        }
    }
    *pbOk = true;      // 20261005 ZJH 成功
    return product;    // 20261005 ZJH 返回
}

bool AlignEngine::productAvailable(AlignProduct* pOut) {
    // 20261007 ZJH 评审 M1（D-149 订正）：界面改过品种、请求过对位工具重载——这条指令取品种之前先按当前品种重新锁存（BV 界面改参必伴随一次重载）
    consumeToolReload();
    bool bOk = false;                                        // 20261005 ZJH 取到没有
    const AlignProduct product = effectiveProduct(m_nProduct, &bOk);   // 20261005 ZJH 当前品种
    // 20261005 ZJH BV CheckProductIsSafe：当前品种为空
    if (!bOk) {
        setError(AlignErrCode::ProductDataNull, {}, QCoreApplication::translate("AlignEngine", "当前品种 %1 不存在").arg(m_nProduct + 1));
        return false;   // 20261005 ZJH 不可用
    }
    const QJsonArray arrMarks = product.extra.value(QStringLiteral("bvUnsupported")).toArray();   // 20261005 ZJH 导入时放行的不支持项
    // 20261005 ZJH 品种带 P1 不支持的功能（虚拟模式、多标记点…）：拒绝执行（导入器的约定：引擎据此拒绝）
    if (!arrMarks.isEmpty()) {
        QStringList lst;   // 20261005 ZJH 标识
        for (const QJsonValue& v : arrMarks) lst << v.toString();
        setError(AlignErrCode::ProductDataErr, {}, QCoreApplication::translate("AlignEngine", "当前品种 %1 含暂不支持的功能：%2").arg(m_nProduct + 1).arg(lst.join(QStringLiteral(", "))));
        return false;   // 20261005 ZJH 不可用
    }
    m_prodCmd = product;   // 20261005 ZJH 本条指令用的品种（拍照的延时、候补、曝光表都从这里取）
    // 20261006 ZJH P2-3 D-149：对位计算用的虚拟对象使能与产品尺寸取对位工具里锁存的那份（BV FVAS / FVPC 只改品种、不改工具，要重载才换）；
    // 修正开关打开时不盖（品种里是什么就用什么）。*pOut 仍给品种原样（FGAL 等只读精度、次数，不受影响）
    if (!m_opts.bApplyVirtualParamsNow) {
        m_prodCmd.bVirtualObjectEnable = m_bToolVirtualObjectEnable;   // 20261006 ZJH 工具里的使能
        m_prodCmd.size = m_toolProductSize;                            // 20261006 ZJH 工具里的产品尺寸（Case3 补角点、对角补偿都用它）
    }
    // 20261005 ZJH 输出（可空）
    if (pOut != nullptr) {
        *pOut = product;
    }
    return true;   // 20261005 ZJH 可用
}

bool AlignEngine::noteUntrained(const QVector<PosResult>& vecResults, AlignErrCode eCode) {
    QVector<int> vecPos;   // 20261006 ZJH 定位节点报未训练的位置
    int nErr = 0;          // 20261006 ZJH 第一个未训练码（说明里带上）
    // 20261006 ZJH 逐个结果：失败且错误号是未训练码
    for (const PosResult& r : vecResults) {
        if (!r.bOk && posToolUntrained(r.nToolErr)) {
            vecPos << r.nPosition;                  // 20261006 ZJH 记位置
            nErr = (nErr == 0) ? r.nToolErr : nErr; // 20261006 ZJH 记第一个码
        }
    }
    // 20261006 ZJH 没有：调用方照常按定位失败记
    if (vecPos.isEmpty()) {
        return false;
    }
    // 20261006 ZJH BV 对没有（或训不成）模板的品种在拍照 / 标定前就报定位工具无效；Quartz 由节点在这一拍报出，码照 BV
    // 20261006 ZJH 更正（核 BV 源码，D-103）：上一句不成立——BV 的 Check*SearchToolValid 只看模板库整体加载结果，单个位置缺模板时照常拍照、
    // 搜索时空工具返回 FALSE、SearchMark 记 2032。Quartz 的拍照流程与 BV 相同（PLC 看不到差别），这里只是把内部码点名得更细（2011 / 2010 / 2015 + 品种）
    setError(eCode, vecPos,
             QCoreApplication::translate("AlignEngine", "品种 %1 在这个位置没有可用的定位模板（定位节点报 Err:%2：品种模板里没有这个品种，或它的模板训练没成功）")
                 .arg(m_nProduct + 1).arg(nErr));
    return true;   // 20261006 ZJH 记过了
}

void AlignEngine::setError(AlignErrCode eCode, const QVector<int>& vecPos, const QString& strDetail) {
    m_eLastError = eCode;          // 20261005 ZJH 错误码（S-HSK-11：只在状态与日志里）
    m_vecLastErrorPos = vecPos;    // 20261005 ZJH 位置
    // 20261005 ZJH 成功：清说明
    if (eCode == AlignErrCode::Ok) {
        m_strLastError.clear();
        return;
    }
    QString strText;   // 20261005 ZJH 说明：BV 失败格式「[位置k]…」
    // 20261005 ZJH 逐个位置（1 起，与界面一致）
    for (int nPos : vecPos) {
        strText += QCoreApplication::translate("AlignEngine", "[位置%1]").arg(nPos + 1);
    }
    strText += alignErrCodeText(eCode);   // 20261005 ZJH 码的说明
    // 20261005 ZJH 附细节
    if (!strDetail.isEmpty()) {
        strText += QStringLiteral("：") + strDetail;   // i18n: skip（全角冒号是分隔符，不是界面文字）
    }
    m_strLastError = strText;   // 20261005 ZJH 存
    logProcess(QStringLiteral("[%1] %2").arg(static_cast<int>(eCode)).arg(strText));   // 20261005 ZJH 报警进最近日志
}

void AlignEngine::noteIoError(const BvIoReport& rep) {
    // 20261005 ZJH 分类没变（例如 PLC 断着，每 80 ms 读失败一次）：不重复记日志
    const bool bChanged = (rep.eError != m_eLastIoError);
    m_eLastIoError = rep.eError;     // 20261005 ZJH 分类
    m_strLastIoError = rep.strMsg;   // 20261005 ZJH 原文
    // 20261005 ZJH 转换时记一笔、刷快照
    if (bChanged) {
        logProcess(QCoreApplication::translate("AlignEngine", "PLC 通信失败（%1）：%2").arg(QString::fromLatin1(bvIoErrorName(rep.eError)), rep.strMsg));
        publishStatus();
    }
}

void AlignEngine::logProcess(const QString& strLine) {
    QZ_LOGI(kLogTag, QStringLiteral("[%1] %2").arg(m_ws.strName, strLine));   // 20261005 ZJH 日志文件
    m_lstLog << QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz ")) + strLine;   // 20261005 ZJH 最近日志
    // 20261005 ZJH 超过上限丢最早的
    while (m_lstLog.size() > std::max(1, m_opts.nRecentLogLines)) {
        m_lstLog.removeFirst();
    }
}

void AlignEngine::publishStatus() {
    AlignEngineStatus s;                               // 20261005 ZJH 新快照
    s.strWorkstation = m_ws.strName;                   // 20261005 ZJH 工位
    s.bRunning = m_bRunning.load() || (m_pWorker != nullptr);   // 20261005 ZJH 线程在跑（线程起来到 start 返回之间也算）
    s.bHandshakeDone = m_pLink ? m_pLink->specialHandshakeDone() : false;   // 20261005 ZJH 握手
    s.nCurrentProduct = m_nProduct;                    // 20261005 ZJH 当前品种
    s.nCommandCount = m_nCommandCount;                 // 20261005 ZJH 指令数
    s.strLastCmd = commandName(m_cmd.cmd);             // 20261005 ZJH 最近指令
    s.nLastCode = m_cmd.cmd.nCode;                     // 20261005 ZJH 原始码
    s.anLastP = m_cmd.cmd.anP;                         // 20261005 ZJH P1..P5
    s.bLastReplied = m_cmd.bReplied;                   // 20261005 ZJH 回了没有
    s.bLastReplyOk = m_cmd.bReplyOk;                   // 20261005 ZJH 写成功
    s.nLastResultCode = m_cmd.nResultCode;             // 20261005 ZJH R
    s.dLastCmdMs = m_dLastCmdMs;                       // 20261005 ZJH 耗时
    s.eLastError = m_eLastError;                       // 20261005 ZJH 内部错误码
    s.vecLastErrorPositions = m_vecLastErrorPos;       // 20261005 ZJH 位置
    s.strLastError = m_strLastError;                   // 20261005 ZJH 说明
    s.bTargetSucceed = m_bTargetSucceed;               // 20261005 ZJH 目标已拍好
    s.bObjectSucceed = m_bObjectSucceed;               // 20261005 ZJH 对象已拍好
    // 20261005 ZJH 结果槽摘要（目标 / 对象）
    for (const AlignSearchSlot& slot : m_search.vecTarget) {
        s.vecTarget.push_back(AlignSlotBrief{slot.bValid, slot.coord.vPos.dX, slot.coord.vPos.dY, slot.coord.dAngle, slot.nCandidate, slot.axisPlatform});
    }
    for (const AlignSearchSlot& slot : m_search.vecObject) {
        s.vecObject.push_back(AlignSlotBrief{slot.bValid, slot.coord.vPos.dX, slot.coord.vPos.dY, slot.coord.dAngle, slot.nCandidate, slot.axisPlatform});
    }
    s.bHasCurrentPlatform = m_bHasCurPlatform;         // 20261005 ZJH 当前平台位有效
    s.axisCurrentPlatform = m_axisCurPlatform;         // 20261005 ZJH 当前平台位
    s.nAlignTime = m_nLastAlignTime;                   // 20261005 ZJH 最近闭环的轮次
    s.nLastReportTimes = m_nLastReportTimes;           // 20261005 ZJH 最近一次对位记下的次数
    s.nMmvaCount = m_nMmvaCount;                       // 20261005 ZJH 累计 MMVA 次数
    s.nOffsetIndex = m_nOffsetIndex;                   // 20261005 ZJH 粘滞号
    s.nBenchOffsetIndex = m_nBenchOffsetIndex;
    s.nTarFixOffsetIndex = m_nTarFixOffsetIndex;
    s.nExProductIndex = m_nExProductIndex;
    s.nMultiTargetIndex = m_nMultiTargetIndex;
    s.bHasOutputs = m_bHasOutputs;                     // 20261005 ZJH 对位输出
    s.lastOutputs = m_lastOutputs;
    refreshTeachSlots();                               // 20261006 ZJH P2-3 两张结果槽的 OK 抄进示教状态（对象槽随拍照族一起变）
    s.virtualTeach = m_teach;                          // 20261006 ZJH P2-3 虚拟对象示教状态
    s.eLastIoError = m_eLastIoError;                   // 20261005 ZJH 通信
    s.strLastIoError = m_strLastIoError;
    s.lstRecentLog = m_lstLog;                         // 20261005 ZJH 最近日志
    AlignEngineStatusListener fn;                      // 20261005 ZJH 锁外调的监听副本
    {
        std::lock_guard<std::mutex> lock(m_mutexStatus);   // 20261005 ZJH 换快照
        m_status = s;                                       // 20261005 ZJH 存
        fn = m_fnListener;                                  // 20261005 ZJH 拷监听
    }
    // 20261005 ZJH 通知监听（锁外调；兜住异常，监听出错不能拖死引擎线程）
    if (fn) {
        try {
            fn(s);
        } catch (...) {
            QZ_LOGE(kLogTag, QStringLiteral("对位工位 %1 的状态监听抛出异常").arg(m_ws.strName));
        }
    }
}

QString AlignEngine::positionStation(int nPos) const {
    const AlignPositionConfig* pPos = m_ws.position(nPos);   // 20261005 ZJH 位置映射
    return pPos ? pPos->strStation : QString();               // 20261005 ZJH 没映射为空
}

QString AlignEngine::positionNode(int nPos, MarkSide eSide) const {
    const AlignPositionConfig* pPos = m_ws.position(nPos);   // 20261005 ZJH 位置映射
    // 20261005 ZJH 没映射
    if (pPos == nullptr) {
        return QString();
    }
    return (eSide == MarkSide::Target) ? pPos->target.strNode : pPos->object.strNode;   // 20261005 ZJH 按侧取节点
}

}  // namespace quartz::align
