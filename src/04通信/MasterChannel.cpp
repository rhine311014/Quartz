// 20260913 ZJH M4-P1 Task4：主站通道实现
#include "MasterChannel.h"
#include "Clock.h"
#include "Logger.h"
#include <QElapsedTimer>
#include <QSemaphore>
#include <QTimer>
#include <algorithm>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

namespace {
// 20260913 ZJH 退避节奏 1/2/4/8/10 秒封顶，与 CameraSupervisor 的既有策略一致，不另发明一套。
// 现场看到的重连节奏在相机链路与通信链路上是同一个，排障时不用记两套
constexpr int kBackoffMs[] = {1000, 2000, 4000, 8000, 10000};
constexpr int kBackoffCount = static_cast<int>(sizeof(kBackoffMs) / sizeof(kBackoffMs[0]));  // 20261031 ZJH 退避表的档数
}   // namespace

// ---------------------------------------------------------------------------
// 一次交换。工位线程建它、通道线程填它，靠 shared_ptr 保证两边谁后走都不会踩空
// ---------------------------------------------------------------------------
struct MasterChannel::Exchange {
    enum class Kind { ReadWords, WriteWords, SendBytes };  // 20261031 ZJH 这一笔是读字、写字还是发字节
    Kind             kind = Kind::ReadWords;               // 20261031 ZJH 这一笔的种类，缺省读字
    int              nAddr = 0;  // 20261031 ZJH 读写的起始数字地址（未补前缀）
    int              nCount = 0;  // 20261031 ZJH 读方向要读的字数
    QVector<quint16> in;         // 写方向的数据
    QByteArray       bytes;      // 发字节方向的载荷

    QVector<quint16> out;        // 读方向的结果
    bool             bOk = false;  // 20261031 ZJH 这一笔成没成，由通道线程填
    QString          strErr;       // 20261031 ZJH 失败原因，由通道线程填
    // 20261005 ZJH BV 复刻 P1-2：失败分类。通道线程写、调用方在信号量 acquire 之后读（release/acquire 保证可见）
    CommErrorKind    eKind = CommErrorKind::None;
    QSemaphore       done{0};  // 20261031 ZJH 通道线程做完放行一次，调用方在此等结果
    // 20260913 ZJH 调用方超时放弃后置真。通道线程回来发现它为真就只丢弃结果、不 release——
    // 那时调用方早已返回，release 一个没人取的信号量没有意义，而写 out 更是白写
    // 20261029 ZJH 全仓审核 A4-3：布尔弃置换成三态 CAS（照同模块 TextChannel 的 Job）。原来通道线程只在 service 开头看一眼弃置，
    // 调用方到点置弃置时这一笔可能已经发到 PLC——调用方报「没写成」，PLC 却已执行。状态只往前走：
    // 0 等着 → 1 在做（通道线程抢到）或 2 弃置（调用方等不及抢到）。调用方抢到弃置 = 这一笔**一定没发**；
    // 通道线程抢到在做 = 调用方接着等它给真结论
    std::atomic<int> nState{0};
};

// ---------------------------------------------------------------------------
// 活在通道线程里的那一半：持有传输与协议，跑重连定时器，执行交换
// ---------------------------------------------------------------------------
class MasterChannel::Worker final : public foundation::WorkerBase {
public:
    // 20261031 ZJH 构造：接过传输、协议与选项，以及指向通道本体状态、重连计数、流水与就绪信号量的指针
    Worker(QString strName,
           std::unique_ptr<ITransport> pTransport,
           std::unique_ptr<IProtocol>  pProtocol,
           MasterChannelOptions        opts,
           std::atomic<LinkState>*     pState,
           std::atomic<int>*           pRetry,
           CommMonitor*                pMonitor,
           QSemaphore*                 pReady)
        : foundation::WorkerBase(strName)
        , m_strName(std::move(strName))
        , m_pTransport(std::move(pTransport))
        , m_pProtocol(std::move(pProtocol))
        , m_opts(opts)
        , m_pState(pState)
        , m_pRetry(pRetry)
        , m_pMonitor(pMonitor)
        , m_pReady(pReady) {}

    void onStarted() override;  // 20261031 ZJH 通道线程起来后：建重连定时器并做第一次连接尝试
    void onStopping() override;  // 20261031 ZJH 通道线程收尾前：停定时器、关链路
    void service(const std::shared_ptr<Exchange>& pEx);  // 20261031 ZJH 在通道线程上执行一笔交换并回填结果

private:
    void scheduleRetry();  // 20261031 ZJH 置为重连中，武装重连定时器
    void tryReconnect();   // 20261031 ZJH 重连定时器到点：试连一次，失败再排下一次
    // 20261102 ZJH 链路断开与一笔交换超时的唯一处置：关链路、清缓冲、进重连（超时不断链的口径随 BV 删了）
    void onLinkBroken(const QString& strWhy);
    // 20260913 ZJH 数字地址 → 协议要的软元件名。Modbus 前缀为空即纯数字，MC 3E 配 "D"，PC-Link 配 "DM"
    QString addrOf(int nAddr) const { return MasterChannel::deviceAddress(m_opts.strAddrPrefix, nAddr); }   // 20260927 ZJH ③ P2：与校验件同一拼法
    bool    ensureLink(QString* pErr);  // 20261031 ZJH 链路通着返回真，没通就快速失败并确保重连在排队
    // 20261005 ZJH BV 复刻 P1-2：多回填失败分类 pKind（不可空）——链路断 / 超时 / 帧长错各归各类。
    // 20261102 ZJH nTimeoutMs：本次收应答的时限（一笔交换从 service 起算、写读共用剩下的预算，审核 A4-9）
    bool    exchangeFrame(const QByteArray& request, const IProtocol::Pending& pending, int nTimeoutMs,
                          QByteArray* pFrame, QString* pErr, CommErrorKind* pKind);

    const QString               m_strName;  // 20261031 ZJH 通道名，日志前缀
    std::unique_ptr<ITransport> m_pTransport;  // 20261031 ZJH 传输对象，只在通道线程上用
    std::unique_ptr<IProtocol>  m_pProtocol;   // 20261031 ZJH 协议对象，只在通道线程上用
    MasterChannelOptions        m_opts;        // 20261031 ZJH 通道选项（已钳位）
    std::atomic<LinkState>*     m_pState;      // 20261031 ZJH 指向通道本体的链路状态
    std::atomic<int>*           m_pRetry;      // 20261031 ZJH 指向通道本体的重连计数
    CommMonitor*                m_pMonitor;                // 20261031 ZJH 指向通道本体的收发流水
    QSemaphore*                 m_pReady;                  // onStarted 跑完释放一次，start() 在等它
    QTimer*                     m_pRetryTimer = nullptr;   // 归 this 所有（QObject 父子）
    QByteArray                  m_rxBuf;                   // 累积缓冲，只在通道线程里碰
};

// 20261031 ZJH 通道线程起来后：建重连定时器，做第一次连接，连不上进重连，最后放行 start
void MasterChannel::Worker::onStarted() {
    // 20260913 ZJH 定时器必须在**工作线程**里创建，它的线程亲和才对得上（QObject 规则）。
    // 这正是 WorkerBase 把 onStarted 保证在工作线程执行的用途
    m_pRetryTimer = new QTimer(this);
    m_pRetryTimer->setSingleShot(true);  // 20261031 ZJH 单次定时器，每次重连都重新武装
    QObject::connect(m_pRetryTimer, &QTimer::timeout, this, [this] { tryReconnect(); });  // 20261031 ZJH 到点在通道线程上重连

    QString strErr;                      // 20261031 ZJH 首连失败的原因
    if (m_pTransport->open(&strErr)) {   // 20261031 ZJH 第一次连接尝试
        m_pState->store(LinkState::Connected, std::memory_order_relaxed);  // 20261031 ZJH 已连上
        QZ_LOGI("Comm", QStringLiteral("通道 %1 已连接").arg(m_strName));       // 20261031 ZJH 记一条已连接
    } else {  // 20261031 ZJH 没连上
        // 20260913 ZJH 首次连不上只记 Warn 并进退避，**不算启动失败**：PLC 后上电是产线常态，
        // 让整个方案因为 PLC 还没通电就起不来是错的
        QZ_LOGW("Comm", QStringLiteral("通道 %1 首次连接失败，进入重连：%2").arg(m_strName, strErr));
        scheduleRetry();  // 20261031 ZJH 进退避重连
    }
    // 20260913 ZJH 两条出口都要放行 start()：它等的是「第一次尝试做完了」，不是「连上了」
    m_pReady->release();
}

// 20261031 ZJH 通道线程收尾前：停重连定时器、关链路、状态置离线
void MasterChannel::Worker::onStopping() {
    if (m_pRetryTimer) m_pRetryTimer->stop();  // 20261031 ZJH 不再重连
    m_pTransport->close();                     // 20261031 ZJH 关掉链路
    m_pState->store(LinkState::Offline, std::memory_order_relaxed);  // 20261031 ZJH 状态置离线
}

// 20261031 ZJH 置为重连中，按固定间隔或退避表武装单次重连定时器
void MasterChannel::Worker::scheduleRetry() {
    m_pState->store(LinkState::Connecting, std::memory_order_relaxed);  // 20261031 ZJH 状态置为重连中
    const int nIdx = std::min(m_pRetry->load(std::memory_order_relaxed), kBackoffCount - 1);  // 20261031 ZJH 按已重试次数取退避档，超过末档按末档
    m_pRetry->fetch_add(1, std::memory_order_relaxed);                  // 20261031 ZJH 已重试次数加一，报错文案与下一档退避都按它
    // 20261005 ZJH BV 复刻 S-FRM-05：配了固定间隔（构造时已钳到 [100, 10000]）就一律按它，否则走退避表
    const int nDelayMs = m_opts.nReconnectIntervalMs > 0 ? m_opts.nReconnectIntervalMs : kBackoffMs[nIdx];
    if (m_pRetryTimer) m_pRetryTimer->start(nDelayMs);   // 20261005 ZJH 单次定时器：到点在事件循环里 tryReconnect
}

// 20261031 ZJH 重连定时器到点：试连一次，成功复位计数与缓冲，失败排下一次
void MasterChannel::Worker::tryReconnect() {
    if (stopRequested()) return;   // 正在收尾，别再连
    QString strErr;                // 20261031 ZJH 重连失败的原因
    if (m_pTransport->open(&strErr)) {                   // 20261031 ZJH 试连一次
        m_pRetry->store(0, std::memory_order_relaxed);   // 成功即归零，下次断线重新从 1 s 起
        m_pState->store(LinkState::Connected, std::memory_order_relaxed);  // 20261031 ZJH 已连上
        m_rxBuf.clear();                                  // 新连接，旧缓冲一定是垃圾
        QZ_LOGI("Comm", QStringLiteral("通道 %1 重连成功").arg(m_strName));      // 20261031 ZJH 记一条重连成功
        return;  // 20261031 ZJH 重连完成
    }
    scheduleRetry();  // 20261031 ZJH 没连上，排下一次
}

// 20261031 ZJH 链路断开的处置：记 Warn、关链路、清缓冲、进重连
void MasterChannel::Worker::onLinkBroken(const QString& strWhy) {
    // 20260913 ZJH 超时与断线的**唯一**处置：关连接、进退避。绝不重发那条请求
    // 20261102 ZJH 旧链路上还在路上的迟到应答随连接一起作废，到不了新连接（所以协议不必核事务号 / 写回显）
    QZ_LOGW("Comm", QStringLiteral("通道 %1 链路中断，进入重连：%2").arg(m_strName, strWhy));
    m_pTransport->close();  // 20261031 ZJH 关掉链路
    m_rxBuf.clear();      // 20261031 ZJH 清掉累积缓冲
    scheduleRetry();      // 20261031 ZJH 进退避重连
}

// 20261031 ZJH 链路通着返回真，没通就快速失败并写原因，没有重连在排队时补排一次
bool MasterChannel::Worker::ensureLink(QString* pErr) {
    if (m_pTransport->isOpen()) return true;  // 20261031 ZJH 链路通着
    // 20260913 ZJH 链路没通就**快速失败**，不在这里同步重连。两个理由：
    // ① 退避节奏要守住，每来一个请求就试一次等于把退避作废、把 PLC 和自己都打满；
    // ② service() 阻塞事件循环期间定时器跑不了，同步重连会把重连时机推得更晚。
    // 重连交给 m_pRetryTimer 在事件循环里做。
    //
    // 20260913 ZJH 修复（跑间不稳的自愈用例最终查出的**真缺陷**，不是用例问题）：
    // 到这里却发现**没有任何重连在排队**时，必须自己武装一次定时器。
    // 原来漏了这一步，于是存在一条永久卡死的路径——onLinkBroken 只在「请求过程中失败」
    // 时被调用，而链路完全可能在**两次请求之间静默断掉**（对端进程退出、网线拔掉、
    // 上一次重连成功把计数归零且单次定时器已经打完）。那种情况下没有任何人再去安排重连，
    // 通道从此永远连不回来，而错误文案还一直写着「重连中」——一句彻头彻尾的谎话，
    // 现场只会看到「一直在重连但永远连不上」，方向完全被带偏。
    // 判据用「定时器没在跑」而不是「状态不是 Connecting」：定时器是重连是否真的在排队的
    // 唯一事实来源，状态量只是它的影子
    if (m_pRetryTimer && !m_pRetryTimer->isActive()) scheduleRetry();
    if (pErr) {  // 20261031 ZJH 调用方要原因时才写
        // 20261031 ZJH 报链路未连接，带通道名与已重试次数
        *pErr = QCoreApplication::translate("MasterChannel", "通道 %1 链路未连接（重连中，已重试 %2 次）")
                    .arg(m_strName).arg(m_pRetry->load(std::memory_order_relaxed));
    }
    return false;  // 20261031 ZJH 链路没通
}

// 20261031 ZJH 一问一答：发送前丢弃迟到字节，写出请求，在剩余时限内收够一帧交给调用方
bool MasterChannel::Worker::exchangeFrame(const QByteArray& request, const IProtocol::Pending& pending, int nTimeoutMs,
                                          QByteArray* pFrame, QString* pErr, CommErrorKind* pKind) {
    QString strErr;  // 20261031 ZJH 传输层报的原因
    // 20261005 ZJH BV 复刻 S-FRM-05：**发送之前**先把接收方向上躺着的字节丢掉（BV 发送前清空接收队列，BVA.cpp:1090-1094）。
    // 只清下面那行的应用层缓冲不够：上一笔完成之后才到的迟到应答 / 重复帧还在 socket（或内核）里，
    // 发完再清只清得到应用层，那几个字节会在第一次 readAvailable 时排在真应答前面，被当成这一笔的应答
    const qint64 nStale = m_pTransport->discardInput();
    if (nStale > 0) {  // 20261031 ZJH 真丢掉了迟到字节
        // 20261005 ZJH 只记调试级：迟到帧本身是上一笔超时或 PLC 重发的后果，那边已经各自记过
        QZ_LOGD("Comm", QStringLiteral("通道 %1 发送前丢弃 %2 字节迟到数据").arg(m_strName).arg(nStale));
    }
    // 20261029 ZJH 全仓审核 A4-9：写与读共用一个截止。计时从发送之前起算，nTimeoutMs 是调用方从 service 开始剩下的预算；
    // 原来写给满一个请求时限、读再从写完起给满一个，写阶段卡住（串口 CTS 拉低、TCP 对端零窗口）时一笔最坏 2T，
    // 越过 WorkerHost::stop 的停机预算，通道线程被强杀、通道置毒（README「requestTimeoutMs 上限」那条的前提就是一笔 ≤ T）
    QElapsedTimer t;
    t.start();  // 20261031 ZJH 从发送之前起算本笔时限
    if (!m_pTransport->writeAll(request, nTimeoutMs, &strErr)) {  // 20261031 ZJH 整段写出请求
        if (pErr) *pErr = strErr;           // 20261031 ZJH 交出写失败的原因
        *pKind = CommErrorKind::LinkDown;   // 20261005 ZJH 写不出去：链路层面的失败（随后断连进退避）
        onLinkBroken(strErr);               // 20261031 ZJH 写不出去：断链进重连
        return false;                       // 20261031 ZJH 交换失败
    }
    m_pMonitor->record(CommExchangeLog{0, m_strName, true, request, 0, true, QString()});  // 20261031 ZJH 记一条发方向流水

    // 20260913 ZJH 每次请求前清累积缓冲。这是**串行一问一答**协议的正确做法：
    // 缓冲里若还剩字节，只可能是上一次超时后迟到的陈旧应答，拿它去凑这一帧会把两次请求的
    // 结果对错位——那种错最难查，因为读数看着「像是对的」，只是晚了一拍
    m_rxBuf.clear();

    int nFrameLen = -1;  // 20261031 ZJH 收到的这一帧有多长，-1 = 还不够
    while (true) {       // 20261031 ZJH 收够一整帧或失败为止
        const int nLeft = nTimeoutMs - static_cast<int>(t.elapsed());   // 20261005 ZJH 本次交换剩下的时限
        if (nLeft <= 0) {  // 20261031 ZJH 时限用完
            // 20261031 ZJH 拼读应答超时的文案，带时限与已收字节数
            const QString strTimeout = QCoreApplication::translate("MasterChannel", "读应答超时（%1 ms，已收 %2 字节）")
                                           .arg(nTimeoutMs).arg(m_rxBuf.size());
            if (pErr) *pErr = strTimeout;      // 20261031 ZJH 交出超时原因
            *pKind = CommErrorKind::Timeout;   // 20261005 ZJH 时限用完还没收全一帧
            onLinkBroken(strTimeout);          // 20261102 ZJH 超时即断链重连、绝不重发
            return false;                      // 20261031 ZJH 交换失败
        }
        // 20260913 ZJH 每轮给的是**剩余**超时而不是满超时。给满的话，半包分十次到达
        // 就会等成十倍超时，总耗时彻底失控
        if (!m_pTransport->readAvailable(&m_rxBuf, nLeft, &strErr)) {
            if (pErr) *pErr = strErr;  // 20261031 ZJH 交出读失败的原因
            // 20261005 ZJH 传输只回 bool + 文案（文案已翻译，不能拿来判断）。用「链路还开着没有」区分：
            // 还开着 = 这一轮等满了也没数据（读超时）；已经关了 = 对端断开 / 设备被拔（传输自己关掉了句柄）
            if (m_pTransport->isOpen()) {
                *pKind = CommErrorKind::Timeout;   // 20261005 ZJH 读超时
                onLinkBroken(strErr);              // 20261102 ZJH 超时即断链重连、绝不重发
            } else {  // 20261031 ZJH 链路已关
                *pKind = CommErrorKind::LinkDown;  // 20261102 ZJH 对端断开：断链重连
                onLinkBroken(strErr);              // 20261031 ZJH 断链进重连
            }
            return false;  // 20261031 ZJH 交换失败
        }
        nFrameLen = m_pProtocol->frameLength(m_rxBuf, pending);  // 20261031 ZJH 问协议：缓冲里够不够一帧
        if (nFrameLen > 0) break;      // 够一整帧了
        // 20260913 ZJH nFrameLen == -1：还不够，继续读。协议契约保证它绝不返回 0，
        // 否则这里就是死循环
    }

    if (nFrameLen > m_rxBuf.size()) {  // 20261031 ZJH 帧长超过已收字节
        // 防御：协议算出的帧长超过已收字节，说明 frameLength 实现有 bug
        const QString strBad = QCoreApplication::translate("MasterChannel", "协议 %1 报出的帧长 %2 超过已收 %3 字节")
                                   .arg(m_pProtocol->name()).arg(nFrameLen).arg(m_rxBuf.size());
        if (pErr) *pErr = strBad;         // 20261031 ZJH 交出原因
        *pKind = CommErrorKind::Decode;   // 20261005 ZJH 分帧规则自相矛盾：归「报文格式」一类
        onLinkBroken(strBad);             // 20261031 ZJH 断链进重连
        return false;                     // 20261031 ZJH 交换失败
    }

    *pFrame = m_rxBuf.left(nFrameLen);    // 20261031 ZJH 交出这一帧
    // 20260913 ZJH 余下的字节**有意丢弃**（下次请求前 clear 会做掉）。串行协议里帧后余量
    // 只可能是陈旧数据，留着反而会污染下一次
    *pKind = CommErrorKind::None;   // 20261005 ZJH 收全一帧：交换本身成功（应答内容对不对由调用方解码再判）
    return true;                    // 20261031 ZJH 收全一帧
}

// 20261031 ZJH 在通道线程上做一笔交换：先抢在做，再按种类发字节、读字或写字，最后放行调用方
void MasterChannel::Worker::service(const std::shared_ptr<Exchange>& pEx) {
    // 20261029 ZJH 全仓审核 A4-3：先抢「在做」（只从「等着」抢）。抢不到 = 调用方已弃置走人：一个字节都不发。
    // 抢到之后调用方再也弃置不了，它会一直等到下面的 release 拿真结论
    int nExpected = 0;   // 20261029 ZJH 只从「等着」抢
    if (!pEx->nState.compare_exchange_strong(nExpected, 1)) return;   // 调用方已超时走人

    QElapsedTimer t;     // 20261031 ZJH 本笔耗时，进流水并算剩余预算
    t.start();           // 20261031 ZJH 从这一笔开始做起算
    QString strErr;      // 20261031 ZJH 各步失败的原因
    // 20261029 ZJH 全仓审核 A4-9：一笔交换（写 + 读）共用的预算——从 service 开始算，剩多少给多少（编码、查链路只花微秒；下限 1 ms）
    const auto budgetMs = [this, &t] { return std::max(1, m_opts.nRequestTimeoutMs - static_cast<int>(t.elapsed())); };

    if (!ensureLink(&strErr)) {                 // 20261031 ZJH 链路没通：快速失败
        pEx->bOk = false;                       // 20261031 ZJH 本笔失败
        pEx->strErr = strErr;                   // 20261031 ZJH 交出原因
        pEx->eKind = CommErrorKind::LinkDown;   // 20261005 ZJH 链路没通、快速失败
    } else if (pEx->kind == Exchange::Kind::SendBytes) {  // 20261031 ZJH 发字节
        // 20260913 ZJH 只发不等应答：发送结果节点是单向上报，没有应答语义
        // 20260913 ZJH 载荷先经协议套壳（ASCII 模板加起止符与校验，其余协议恒等返回）——
        // 算子只产载荷，报文外壳归协议，换一种外壳不必改算子
        const QByteArray framed = m_pProtocol->wrapPayload(pEx->bytes);
        if (m_pTransport->writeAll(framed, m_opts.nRequestTimeoutMs, &strErr)) {  // 20261031 ZJH 整段写出，不等应答
            pEx->bOk = true;  // 20261031 ZJH 发出即成功
        } else {              // 20261031 ZJH 写不出去
            pEx->bOk = false;                       // 20261031 ZJH 本笔失败
            pEx->strErr = strErr;                   // 20261031 ZJH 交出原因
            pEx->eKind = CommErrorKind::LinkDown;   // 20261005 ZJH 写不出去：链路层面的失败
            onLinkBroken(strErr);                   // 20261031 ZJH 断链进重连
        }
        // 20261031 ZJH 记一条发方向流水，带耗时与成败
        m_pMonitor->record(CommExchangeLog{0, m_strName, true, framed,
                                           t.nsecsElapsed() / 1000, pEx->bOk, pEx->strErr});
    } else if (pEx->kind == Exchange::Kind::ReadWords) {  // 20261031 ZJH 读字
        const QByteArray req = m_pProtocol->encodeReadWords(addrOf(pEx->nAddr), pEx->nCount);                     // 20261031 ZJH 数字地址补前缀后交给协议编读请求
        if (req.isEmpty()) {                      // 20261031 ZJH 编不出读请求
            pEx->bOk = false;                     // 20261031 ZJH 本笔失败
            pEx->strErr = MasterChannel::readEncodeError(m_pProtocol->name(), addrOf(pEx->nAddr), pEx->nCount);   // 20260927 ZJH ③ P2：共用文案
            pEx->eKind = CommErrorKind::Encode;   // 20261005 ZJH 字数超协议上限 / 地址解析不了
        } else {  // 20261031 ZJH 编好了，发出并收应答
            const IProtocol::Pending pending{IProtocol::Pending::Kind::Read, pEx->nCount};                        // 20261031 ZJH 等的是读应答，带请求字数
            QByteArray frame;                     // 20261031 ZJH 收到的一整帧应答
            // 20261029 ZJH 审核 A4-9：给的是 service 起剩下的预算，写读共用（原来给满一个时限）
            if (!exchangeFrame(req, pending, budgetMs(), &frame, &strErr, &pEx->eKind)) {
                pEx->bOk = false;                 // 20261031 ZJH 交换失败
                pEx->strErr = strErr;             // 20261031 ZJH 交出原因
            } else {  // 20261031 ZJH 收全一帧，交给协议解码
                // 20261031 ZJH 按协议解出读到的字
                pEx->bOk = m_pProtocol->decodeReadWords(frame, pEx->nCount, &pEx->out, &strErr);
                if (!pEx->bOk) {                  // 20261031 ZJH 解不出
                    pEx->strErr = strErr;         // 20261031 ZJH 交出原因
                    // 20261005 ZJH 收到了一整帧却解不出：PLC 回了错误码（PlcNak）还是报文本身不对（Decode），问协议
                    pEx->eKind = m_pProtocol->isRejectFrame(frame) ? CommErrorKind::PlcNak : CommErrorKind::Decode;
                }
                // 20261031 ZJH 记一条收方向流水，带耗时与成败
                m_pMonitor->record(CommExchangeLog{0, m_strName, false, frame,
                                                   t.nsecsElapsed() / 1000, pEx->bOk, pEx->strErr});
            }
        }
    } else {   // WriteWords
        const QByteArray req = m_pProtocol->encodeWriteWords(addrOf(pEx->nAddr), pEx->in);  // 20261031 ZJH 数字地址补前缀后交给协议编写请求
        if (req.isEmpty()) {                      // 20261031 ZJH 编不出写请求
            pEx->bOk = false;                     // 20261031 ZJH 本笔失败
            pEx->strErr = MasterChannel::writeEncodeError(m_pProtocol->name(), addrOf(pEx->nAddr), static_cast<int>(pEx->in.size()));   // 20260927 ZJH ③ P2：共用文案
            pEx->eKind = CommErrorKind::Encode;   // 20261005 ZJH 字数超协议上限 / 地址解析不了
        } else {  // 20261031 ZJH 编好了，发出并收应答
            // 20261031 ZJH 等的是写应答，带写的字数
            const IProtocol::Pending pending{IProtocol::Pending::Kind::Write, static_cast<int>(pEx->in.size())};
            QByteArray frame;                     // 20261031 ZJH 收到的一整帧应答
            // 20261029 ZJH 审核 A4-9：同读方向，写读共用 service 起剩下的预算
            if (!exchangeFrame(req, pending, budgetMs(), &frame, &strErr, &pEx->eKind)) {
                pEx->bOk = false;                 // 20261031 ZJH 交换失败
                pEx->strErr = strErr;             // 20261031 ZJH 交出原因
            } else {  // 20261031 ZJH 收全一帧，交给协议核写应答
                pEx->bOk = m_pProtocol->decodeWriteAck(frame, &strErr);  // 20261031 ZJH 按协议核写应答
                if (!pEx->bOk) {                  // 20261031 ZJH 写应答不是成功
                    pEx->strErr = strErr;         // 20261031 ZJH 交出原因
                    // 20261005 ZJH 写应答不是成功：PLC 明确拒绝（E 码 / 结束码）还是应答格式坏，问协议
                    pEx->eKind = m_pProtocol->isRejectFrame(frame) ? CommErrorKind::PlcNak : CommErrorKind::Decode;
                }
                // 20261031 ZJH 记一条收方向流水，带耗时与成败
                m_pMonitor->record(CommExchangeLog{0, m_strName, false, frame,
                                                   t.nsecsElapsed() / 1000, pEx->bOk, pEx->strErr});
            }
        }
    }

    // 20260913 ZJH 先查弃置再 release：调用方超时返回后，那个 Exchange 只剩本线程一个引用，
    // release 没人取，白占一次信号量操作
    // 20261029 ZJH 全仓审核 A4-3：开头已抢到「在做」，调用方再也弃置不了，它一定在等（或马上来等）这个结论——无条件放行
    pEx->done.release();
}

// ---------------------------------------------------------------------------
// 通道本体（活在调用方线程）
// ---------------------------------------------------------------------------
MasterChannel::MasterChannel(QString strName,
                             std::unique_ptr<ITransport> pTransport,
                             std::unique_ptr<IProtocol>  pProtocol,
                             MasterChannelOptions        opts)
    : m_strName(std::move(strName))
    , m_opts(opts)
    , m_pPendingTransport(std::move(pTransport))
    , m_pPendingProtocol(std::move(pProtocol))
    , m_monitor(opts.nMonitorCapacity) {
    // 20260913 ZJH 钳到 [50, 2000]。上界的理由见头文件：必须小于 WorkerHost::stop 的 3000 缺省，
    // 否则一次卡住的请求能把停机拖成强制终止（那会记 Fatal）。下界防手滑配成 0 导致每次都超时
    m_opts.nRequestTimeoutMs = std::clamp(m_opts.nRequestTimeoutMs, 50, 2000);
    if (m_opts.nConnectTimeoutMs <= 0) m_opts.nConnectTimeoutMs = 1000;  // 20261031 ZJH 非正的连接超时按缺省 1 s
    // 20261005 ZJH BV 复刻 S-FRM-05：固定重连间隔。0 及负数一律当「用退避表」；正数钳到 [100, 10000]（理由见头文件）
    if (m_opts.nReconnectIntervalMs > 0) {
        m_opts.nReconnectIntervalMs = std::clamp(m_opts.nReconnectIntervalMs, 100, 10000);  // 20261031 ZJH 正数钳到 100 到 10000
    } else {  // 20261031 ZJH 未配或负数
        m_opts.nReconnectIntervalMs = 0;   // 20261005 ZJH 负数归零，与「没配」同义
    }
    // 20261005 ZJH BV 复刻 P1-2：协议的单帧上限抄一份。协议在 start 时就交给工作线程，之后本类拿不到它；
    // 空协议（调用方编程错误）记 0，上层按「一个字都发不了」处理，比崩溃好查
    m_nMaxWords = m_pPendingProtocol ? m_pPendingProtocol->maxWordsPerRequest() : 0;
}

// 20261031 ZJH 析构：先停通道线程
MasterChannel::~MasterChannel() {
    stop();   // 20260913 ZJH 必须等线程退出：Worker 持有指向本类成员的指针
}

// 20261031 ZJH 存下重启工厂，停过之后的 start 用它现造传输与协议
void MasterChannel::setRestartFactories(TransportFactory fnTransport, ProtocolFactory fnProtocol) {
    m_fnTransport = std::move(fnTransport);   // 20260927 ZJH ③-P0：存下来，停过之后的 start 用它现造
    m_fnProtocol  = std::move(fnProtocol);    // 20261031 ZJH 协议工厂
}

// 20261031 ZJH 起通道线程并等第一次连接尝试做完：置过毒，或已停过又没有工厂时返回假
bool MasterChannel::start(QString* pErr) {
    // 20260929 ZJH ③ 修复（P0-1）：上一次 stop 是强杀收场的——被杀的线程可能正持着传输句柄（socket / COM 口）与内部锁，
    // 再用工厂现造一份就是旧句柄泄漏、同一台 PLC 双开。照工位的先例（StationRunner::start）明确拒绝，让上层看见「需重启进程」
    if (m_bPoisoned) {
        // 20261031 ZJH 报上次强杀、需重启进程
        if (pErr) *pErr = QCoreApplication::translate("MasterChannel", "通道 %1 上次停止时工作线程被强制终止（传输句柄可能还占着），需重启进程").arg(m_strName);
        return false;  // 20261031 ZJH 拒绝启动
    }
    if (m_pHost && m_pHost->isRunning()) return true;   // 幂等（控制线程自己写的指针，自己读不用锁）
    // 20260927 ZJH ③-P0：上一轮 start 已把传输与协议交给工作线程（stop 时随线程销毁）。有工厂就现造一份，
    // 停线后再启动才走得通；没工厂（直接构造的一次性通道）保持原行为，落到下面的「已停止过」
    if ((!m_pPendingTransport || !m_pPendingProtocol) && m_fnTransport && m_fnProtocol) {
        m_pPendingTransport = m_fnTransport();          // 20261031 ZJH 现造传输
        m_pPendingProtocol  = m_fnProtocol();           // 20261031 ZJH 现造协议
        m_nRetry.store(0, std::memory_order_relaxed);   // 新的一轮连接，重连计数从零算（界面「已重试 N 次」不该带着上一轮）
    }
    if (!m_pPendingTransport || !m_pPendingProtocol) {  // 20261031 ZJH 传输或协议已交出，且没有工厂
        // 20261031 ZJH 报已停止过，不能重复启动
        if (pErr) *pErr = QCoreApplication::translate("MasterChannel", "通道 %1 已停止过，不能重复启动").arg(m_strName);
        return false;  // 20261031 ZJH 拒绝启动
    }
    // 20261031 ZJH 造工作对象：交出传输与协议，并给它指向本类状态、计数、流水与信号量的指针
    auto pWorker = std::make_unique<Worker>(m_strName,
                                            std::move(m_pPendingTransport),
                                            std::move(m_pPendingProtocol),
                                            m_opts, &m_state, &m_nRetry, &m_monitor, &m_readySem);
    Worker* pW = pWorker.get();  // 20261031 ZJH 裸指针留一份，挂出去后供投递用
    auto pHost = std::make_unique<foundation::WorkerHost>(std::move(pWorker));  // 20261031 ZJH 造线程宿主，工作对象归它所有
    if (!pHost->start()) {       // 20261031 ZJH 起线程失败
        // 20261031 ZJH 报工作线程启动失败
        if (pErr) *pErr = QCoreApplication::translate("MasterChannel", "通道 %1 工作线程启动失败").arg(m_strName);
        return false;   // 没挂出去：宿主随局部变量析构（从未跑起来的宿主自己删 worker）
    }
    {
        // 20260929 ZJH ③ 修复（P0-2）：起好了再挂出去，submit 在别的线程读这两个指针
        QMutexLocker lk(&m_hostMutex);
        m_pWorker = pW;  // 20261031 ZJH 挂出工作对象
        m_pHost = std::move(pHost);  // 20261031 ZJH 挂出宿主
    }
    // 20260913 ZJH 等 onStarted 把第一次连接尝试做完。上限给连接超时加一截余量：
    // TcpClientTransport::open 最坏就阻塞 nConnectTimeoutMs，再多等 500 ms 覆盖线程起步开销。
    // 等不到也不算失败（线程已经在跑，重连定时器会继续工作），只是 state() 暂时还不准
    if (!m_readySem.tryAcquire(1, m_opts.nConnectTimeoutMs + 500)) {
        // 20261031 ZJH 记一条首连未及时完成的 Warn
        QZ_LOGW("Comm", QStringLiteral("通道 %1 首次连接尝试未在预期内完成，状态稍后才准").arg(m_strName));
    }
    return true;  // 20261031 ZJH 线程已起来，首连成败都算启动成功
}

// 20261031 ZJH 停通道线程：锁内摘下宿主，锁外等它收尾，强杀收场就置毒
void MasterChannel::stop() {
    // 20260929 ZJH ③ 修复（P0-2）：先在锁里把宿主摘下来，再在锁外停——停机可能要等到 nStopTimeoutMs，不能在锁里等；
    // 摘下之后 submit 一律见空、报「未运行」，不会再碰正在拆的宿主
    std::unique_ptr<foundation::WorkerHost> pHost;
    {
        QMutexLocker lk(&m_hostMutex);  // 20261031 ZJH 持锁摘指针
        pHost = std::move(m_pHost);     // 20261031 ZJH 宿主转到局部变量
        m_pWorker = nullptr;            // 20261031 ZJH 工作对象随宿主收尾，不再借用
    }
    if (!pHost) return;                 // 20261031 ZJH 没在跑，无事可做
    // 20260929 ZJH ③ 修复（P0-1）：强杀收场就置毒（见 start）。原来丢弃 stop 的结果，下一次 start 照常现造
    if (pHost->stop(m_opts.nStopTimeoutMs) == foundation::StopResult::Terminated) {
        m_bPoisoned = true;             // 20261031 ZJH 置毒：之后的 start 一律拒绝
        // 20261031 ZJH 记一条强杀的错误日志
        QZ_LOGE("Comm", QStringLiteral("通道 %1 停止时工作线程被强制终止：传输句柄可能还占着，本通道拒绝再启动，需重启进程").arg(m_strName));
    }
    pHost.reset();                      // 20261031 ZJH 销毁宿主
    m_state.store(LinkState::Offline, std::memory_order_relaxed);  // 20261031 ZJH 状态置离线
}

// 20261031 ZJH 通道线程是否在跑
bool MasterChannel::isRunning() const {
    QMutexLocker lk(&m_hostMutex);   // 20260929 ZJH ③ 修复（P0-2）：状态行等别的线程也会问
    return m_pHost && m_pHost->isRunning();  // 20261031 ZJH 有宿主且线程在跑
}

// 20261031 ZJH 把一笔交换投到通道线程并等结论：超时先抢弃置，抢到报没发出，抢不到接着等
bool MasterChannel::submit(const std::shared_ptr<Exchange>& pEx, QString* pErr, CommErrorKind* pKind) {
    {
        // 20260929 ZJH ③ 修复（P0-2）：读指针与投递都在锁里——stop 在锁里摘宿主，摘下之后这里一律见空；投递只是入队，不等
        QMutexLocker lk(&m_hostMutex);
        if (!m_pHost || !m_pWorker) {                      // 20261031 ZJH 宿主或工作对象已摘下：通道没在跑
            // 20261031 ZJH 报通道未运行
            if (pErr) *pErr = QCoreApplication::translate("MasterChannel", "通道 %1 未运行").arg(m_strName);
            if (pKind) *pKind = CommErrorKind::LinkDown;   // 20261005 ZJH 通道都没在跑：对调用方等同链路不通
            return false;  // 20261031 ZJH 投不出去
        }
        Worker* pW = m_pWorker;  // 20261031 ZJH 借用工作对象指针
        // 20260913 ZJH 捕获 shared_ptr 让 Exchange 在两边都活着；捕获裸 Worker* 是安全的：
        // 投进 worker 队列的仿函数一定在它的 deleteLater 之前被处理（WorkerHost 的收尾顺序保证）
        if (!m_pHost->invoke([pW, pEx] { pW->service(pEx); })) {
            // 20261031 ZJH 报通道未运行或正在停止
            if (pErr) *pErr = QCoreApplication::translate("MasterChannel", "通道 %1 未运行或正在停止").arg(m_strName);
            if (pKind) *pKind = CommErrorKind::LinkDown;   // 20261005 ZJH 正在停：同上
            return false;  // 20261031 ZJH 投不出去
        }
    }
    // 20260913 ZJH 调用方这一侧的等待要比通道线程自己的请求时限**长一截**。两者一样长的话，
    // 调用方总是先超时走人，而通道线程还在读循环里没来得及断链与写具体原因——用户看到的永远是
    // 笼统的「请求超时」，state() 也还停在 Connected。多给 250 ms，让通道线程的超时先到，
    // 由它给出「读应答超时（N ms，已收 M 字节）」这种能定位的文案，并完成断链与退避
    if (!pEx->done.tryAcquire(1, m_opts.nRequestTimeoutMs + 250)) {
        // 20260913 ZJH 先置弃置再补一次零等待的 tryAcquire：通道线程可能恰好在我们超时的
        // 那一瞬间 release 了。不补这一下，一次本已成功的交换会被报成超时
        // 20261029 ZJH 全仓审核 A4-3：等待从投递算起、含排队（别的调用方的交换占着通道线程时，这一笔可能临到点才开始发）。
        // 改成三态 CAS（照 TextChannel::runOnWorker）：先抢弃置（只从「等着」抢）——抢到 = 通道线程还没轮到它、以后也不会做，
        // 明确「没发出去」；抢不到 = 通道线程已在做（或刚做完），接着等它给真结论。原来到点就报超时，写其实可能已经发到 PLC 并被执行
        int nExpected = 0;   // 20261029 ZJH 只从「等着」抢
        if (pEx->nState.compare_exchange_strong(nExpected, 2)) {  // 20261031 ZJH 抢到弃置：通道线程还没轮到这一笔
            if (pErr) {      // 20261031 ZJH 调用方要原因时才写
                // 20261031 ZJH 报请求超时且没有发出，带等待的毫秒数
                *pErr = QCoreApplication::translate("MasterChannel", "通道 %1 请求超时（等待 %2 ms 通道线程没轮到这一笔，没有发出）")
                            .arg(m_strName).arg(m_opts.nRequestTimeoutMs + 250);
            }
            if (pKind) *pKind = CommErrorKind::Timeout;   // 20261005 ZJH 调用方这一侧等满了：归超时
            return false;  // 20261031 ZJH 这一笔没发出
        }
        // 20261029 ZJH 通道线程已在做：一笔交换（写读共用截止，评审 A4-9）不超过一个请求时限，开始做又早于我们的时限——
        // 再等一个时限加余量一定等得到；再等不到只能是通道线程卡死（被强杀之前），这一笔可能已经发出，照实说
        if (!pEx->done.tryAcquire(1, m_opts.nRequestTimeoutMs + 250)) {
            // 20261031 ZJH 报通道线程卡住，这一笔可能已发出
            if (pErr) *pErr = QCoreApplication::translate("MasterChannel", "通道 %1 的通道线程卡住了（这一笔可能已经发出）").arg(m_strName);
            if (pKind) *pKind = CommErrorKind::Timeout;   // 20261029 ZJH 等不到结论：归超时
            return false;  // 20261031 ZJH 等不到结论
        }
    }
    if (!pEx->bOk && pErr) *pErr = pEx->strErr;  // 20261031 ZJH 失败时交出通道线程写的原因
    // 20261005 ZJH 信号量 acquire 之后读通道线程写的分类是安全的；成功一律报 None（不信任残值）
    if (pKind) *pKind = pEx->bOk ? CommErrorKind::None : pEx->eKind;
    return pEx->bOk;  // 20261031 ZJH 返回这一笔的成败
}

// 20261102 ZJH 读字：校验参数，建一笔读交换投出去，成功时交出读到的字（第 3 刀 P3：「被拒不补发开链路」的另一种读随 BV 删了，readImpl 并回这里）
bool MasterChannel::readWords(int nAddr, int nCount, QVector<quint16>* pOut, QString* pErr, CommErrorKind* pKind) {
    if (!pOut) {  // 20261031 ZJH 没给输出位置
        if (pKind) *pKind = CommErrorKind::Encode;   // 20261005 ZJH 没给出参是调用方编程错误，归「请求不合法」
        return false;  // 20261031 ZJH 请求不合法
    }
    if (nCount <= 0) {  // 20261031 ZJH 读的字数不为正
        if (pErr) *pErr = MasterChannel::readCountError(nCount);   // 20260927 ZJH ③ P2：共用文案
        if (pKind) *pKind = CommErrorKind::Encode;   // 20261005 ZJH 数量不为正：请求不合法
        return false;   // 20261031 ZJH 请求不合法
    }
    auto pEx = std::make_shared<Exchange>();         // 20261031 ZJH 建一笔交换，两条线程共享
    pEx->kind = Exchange::Kind::ReadWords;           // 20261031 ZJH 读字
    pEx->nAddr = nAddr;  // 20261031 ZJH 起始数字地址
    pEx->nCount = nCount;  // 20261031 ZJH 要读的字数
    if (!submit(pEx, pErr, pKind)) return false;   // 20261005 ZJH 分类由 submit 回填
    *pOut = pEx->out;      // 20261031 ZJH 交出读到的字
    return true;           // 20261031 ZJH 读成功
}

// 20261031 ZJH 写字：零个字直接成功，否则建一笔写交换投出去
bool MasterChannel::writeWords(int nAddr, const QVector<quint16>& words, QString* pErr, CommErrorKind* pKind) {
    if (words.isEmpty()) {  // 20261031 ZJH 写零个字
        if (pKind) *pKind = CommErrorKind::None;   // 20261005 ZJH 写零个字直接成功，分类也是成功
        return true;   // 20260913 ZJH 写零个字不算错，直接成功
    }
    auto pEx = std::make_shared<Exchange>();       // 20261031 ZJH 建一笔交换，两条线程共享
    pEx->kind = Exchange::Kind::WriteWords;        // 20261031 ZJH 写字
    pEx->nAddr = nAddr;                // 20261031 ZJH 起始数字地址
    pEx->in = words;                   // 20261031 ZJH 要写的字
    return submit(pEx, pErr, pKind);   // 20261005 ZJH 分类由 submit 回填
}

// 20261031 ZJH 发字节：空载荷直接成功，否则建一笔发字节交换投出去
bool MasterChannel::sendBytes(const QByteArray& data, QString* pErr) {
    if (data.isEmpty()) return true;  // 20261031 ZJH 空载荷不发，直接成功
    auto pEx = std::make_shared<Exchange>();  // 20261031 ZJH 建一笔交换，两条线程共享
    pEx->kind = Exchange::Kind::SendBytes;    // 20261031 ZJH 发字节
    pEx->bytes = data;                   // 20261031 ZJH 原样载荷，套壳在通道线程做
    return submit(pEx, pErr, nullptr);   // 20261005 ZJH 字节通道不问分类（接口没有这个出参）
}

}   // namespace quartz::comm
