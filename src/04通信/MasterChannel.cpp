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
constexpr int kBackoffCount = static_cast<int>(sizeof(kBackoffMs) / sizeof(kBackoffMs[0]));
}   // namespace

// ---------------------------------------------------------------------------
// 一次交换。工位线程建它、通道线程填它，靠 shared_ptr 保证两边谁后走都不会踩空
// ---------------------------------------------------------------------------
struct MasterChannel::Exchange {
    enum class Kind { ReadWords, WriteWords, SendBytes };
    Kind             kind = Kind::ReadWords;
    int              nAddr = 0;
    int              nCount = 0;
    QVector<quint16> in;         // 写方向的数据
    QByteArray       bytes;      // 发字节方向的载荷

    QVector<quint16> out;        // 读方向的结果
    bool             bOk = false;
    QString          strErr;
    QSemaphore       done{0};
    // 20260913 ZJH 调用方超时放弃后置真。通道线程回来发现它为真就只丢弃结果、不 release——
    // 那时调用方早已返回，release 一个没人取的信号量没有意义，而写 out 更是白写
    std::atomic_bool bAbandoned{false};
};

// ---------------------------------------------------------------------------
// 活在通道线程里的那一半：持有传输与协议，跑重连定时器，执行交换
// ---------------------------------------------------------------------------
class MasterChannel::Worker final : public foundation::WorkerBase {
public:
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

    void onStarted() override;
    void onStopping() override;
    void service(const std::shared_ptr<Exchange>& pEx);

private:
    void scheduleRetry();
    void tryReconnect();
    void onLinkBroken(const QString& strWhy);
    // 20260913 ZJH 数字地址 → 协议要的软元件名。Modbus 前缀为空即纯数字，MC 3E 配 "D"，PC-Link 配 "DM"
    QString addrOf(int nAddr) const { return MasterChannel::deviceAddress(m_opts.strAddrPrefix, nAddr); }   // 20260927 ZJH ③ P2：与校验件同一拼法
    bool    ensureLink(QString* pErr);
    bool    exchangeFrame(const QByteArray& request, const IProtocol::Pending& pending,
                          QByteArray* pFrame, QString* pErr);

    const QString               m_strName;
    std::unique_ptr<ITransport> m_pTransport;
    std::unique_ptr<IProtocol>  m_pProtocol;
    MasterChannelOptions        m_opts;
    std::atomic<LinkState>*     m_pState;
    std::atomic<int>*           m_pRetry;
    CommMonitor*                m_pMonitor;
    QSemaphore*                 m_pReady;                  // onStarted 跑完释放一次，start() 在等它
    QTimer*                     m_pRetryTimer = nullptr;   // 归 this 所有（QObject 父子）
    QByteArray                  m_rxBuf;                   // 累积缓冲，只在通道线程里碰
};

void MasterChannel::Worker::onStarted() {
    // 20260913 ZJH 定时器必须在**工作线程**里创建，它的线程亲和才对得上（QObject 规则）。
    // 这正是 WorkerBase 把 onStarted 保证在工作线程执行的用途
    m_pRetryTimer = new QTimer(this);
    m_pRetryTimer->setSingleShot(true);
    QObject::connect(m_pRetryTimer, &QTimer::timeout, this, [this] { tryReconnect(); });

    QString strErr;
    if (m_pTransport->open(&strErr)) {
        m_pState->store(LinkState::Connected, std::memory_order_relaxed);
        QZ_LOGI("Comm", QStringLiteral("通道 %1 已连接").arg(m_strName));
    } else {
        // 20260913 ZJH 首次连不上只记 Warn 并进退避，**不算启动失败**：PLC 后上电是产线常态，
        // 让整个方案因为 PLC 还没通电就起不来是错的
        QZ_LOGW("Comm", QStringLiteral("通道 %1 首次连接失败，进入重连：%2").arg(m_strName, strErr));
        scheduleRetry();
    }
    // 20260913 ZJH 两条出口都要放行 start()：它等的是「第一次尝试做完了」，不是「连上了」
    m_pReady->release();
}

void MasterChannel::Worker::onStopping() {
    if (m_pRetryTimer) m_pRetryTimer->stop();
    m_pTransport->close();
    m_pState->store(LinkState::Offline, std::memory_order_relaxed);
}

void MasterChannel::Worker::scheduleRetry() {
    m_pState->store(LinkState::Connecting, std::memory_order_relaxed);
    const int nIdx = std::min(m_pRetry->load(std::memory_order_relaxed), kBackoffCount - 1);
    m_pRetry->fetch_add(1, std::memory_order_relaxed);
    if (m_pRetryTimer) m_pRetryTimer->start(kBackoffMs[nIdx]);
}

void MasterChannel::Worker::tryReconnect() {
    if (stopRequested()) return;   // 正在收尾，别再连
    QString strErr;
    if (m_pTransport->open(&strErr)) {
        m_pRetry->store(0, std::memory_order_relaxed);   // 成功即归零，下次断线重新从 1 s 起
        m_pState->store(LinkState::Connected, std::memory_order_relaxed);
        m_rxBuf.clear();                                  // 新连接，旧缓冲一定是垃圾
        QZ_LOGI("Comm", QStringLiteral("通道 %1 重连成功").arg(m_strName));
        return;
    }
    scheduleRetry();
}

void MasterChannel::Worker::onLinkBroken(const QString& strWhy) {
    // 20260913 ZJH 超时与断线的**唯一**处置：关连接、进退避。绝不重发那条请求
    QZ_LOGW("Comm", QStringLiteral("通道 %1 链路中断，进入重连：%2").arg(m_strName, strWhy));
    m_pTransport->close();
    m_rxBuf.clear();
    scheduleRetry();
}

bool MasterChannel::Worker::ensureLink(QString* pErr) {
    if (m_pTransport->isOpen()) return true;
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
    if (pErr) {
        *pErr = QCoreApplication::translate("MasterChannel", "通道 %1 链路未连接（重连中，已重试 %2 次）")
                    .arg(m_strName).arg(m_pRetry->load(std::memory_order_relaxed));
    }
    return false;
}

bool MasterChannel::Worker::exchangeFrame(const QByteArray& request, const IProtocol::Pending& pending,
                                          QByteArray* pFrame, QString* pErr) {
    QString strErr;
    if (!m_pTransport->writeAll(request, m_opts.nRequestTimeoutMs, &strErr)) {
        if (pErr) *pErr = strErr;
        onLinkBroken(strErr);
        return false;
    }
    m_pMonitor->record(CommExchangeLog{0, m_strName, true, request, 0, true, QString()});

    // 20260913 ZJH 每次请求前清累积缓冲。这是**串行一问一答**协议的正确做法：
    // 缓冲里若还剩字节，只可能是上一次超时后迟到的陈旧应答，拿它去凑这一帧会把两次请求的
    // 结果对错位——那种错最难查，因为读数看着「像是对的」，只是晚了一拍
    m_rxBuf.clear();

    QElapsedTimer t;
    t.start();
    int nFrameLen = -1;
    while (true) {
        const int nLeft = m_opts.nRequestTimeoutMs - static_cast<int>(t.elapsed());
        if (nLeft <= 0) {
            const QString strTimeout = QCoreApplication::translate("MasterChannel", "读应答超时（%1 ms，已收 %2 字节）")
                                           .arg(m_opts.nRequestTimeoutMs).arg(m_rxBuf.size());
            if (pErr) *pErr = strTimeout;
            onLinkBroken(strTimeout);
            return false;
        }
        // 20260913 ZJH 每轮给的是**剩余**超时而不是满超时。给满的话，半包分十次到达
        // 就会等成十倍超时，总耗时彻底失控
        if (!m_pTransport->readAvailable(&m_rxBuf, nLeft, &strErr)) {
            if (pErr) *pErr = strErr;
            onLinkBroken(strErr);
            return false;
        }
        nFrameLen = m_pProtocol->frameLength(m_rxBuf, pending);
        if (nFrameLen > 0) break;      // 够一整帧了
        // 20260913 ZJH nFrameLen == -1：还不够，继续读。协议契约保证它绝不返回 0，
        // 否则这里就是死循环
    }

    if (nFrameLen > m_rxBuf.size()) {
        // 防御：协议算出的帧长超过已收字节，说明 frameLength 实现有 bug
        const QString strBad = QCoreApplication::translate("MasterChannel", "协议 %1 报出的帧长 %2 超过已收 %3 字节")
                                   .arg(m_pProtocol->name()).arg(nFrameLen).arg(m_rxBuf.size());
        if (pErr) *pErr = strBad;
        onLinkBroken(strBad);
        return false;
    }

    *pFrame = m_rxBuf.left(nFrameLen);
    // 20260913 ZJH 余下的字节**有意丢弃**（下次请求前 clear 会做掉）。串行协议里帧后余量
    // 只可能是陈旧数据，留着反而会污染下一次
    return true;
}

void MasterChannel::Worker::service(const std::shared_ptr<Exchange>& pEx) {
    if (pEx->bAbandoned.load(std::memory_order_relaxed)) return;   // 调用方已超时走人

    QElapsedTimer t;
    t.start();
    QString strErr;

    if (!ensureLink(&strErr)) {
        pEx->bOk = false;
        pEx->strErr = strErr;
    } else if (pEx->kind == Exchange::Kind::SendBytes) {
        // 20260913 ZJH 只发不等应答：发送结果节点是单向上报，没有应答语义
        // 20260913 ZJH 载荷先经协议套壳（ASCII 模板加起止符与校验，其余协议恒等返回）——
        // 算子只产载荷，报文外壳归协议，换一种外壳不必改算子
        const QByteArray framed = m_pProtocol->wrapPayload(pEx->bytes);
        if (m_pTransport->writeAll(framed, m_opts.nRequestTimeoutMs, &strErr)) {
            pEx->bOk = true;
        } else {
            pEx->bOk = false;
            pEx->strErr = strErr;
            onLinkBroken(strErr);
        }
        m_pMonitor->record(CommExchangeLog{0, m_strName, true, framed,
                                           t.nsecsElapsed() / 1000, pEx->bOk, pEx->strErr});
    } else if (pEx->kind == Exchange::Kind::ReadWords) {
        const QByteArray req = m_pProtocol->encodeReadWords(addrOf(pEx->nAddr), pEx->nCount);
        if (req.isEmpty()) {
            pEx->bOk = false;
            pEx->strErr = MasterChannel::readEncodeError(m_pProtocol->name(), addrOf(pEx->nAddr), pEx->nCount);   // 20260927 ZJH ③ P2：共用文案
        } else {
            const IProtocol::Pending pending{IProtocol::Pending::Kind::Read, pEx->nCount};
            QByteArray frame;
            if (!exchangeFrame(req, pending, &frame, &strErr)) {
                pEx->bOk = false;
                pEx->strErr = strErr;
            } else {
                pEx->bOk = m_pProtocol->decodeReadWords(frame, pEx->nCount, &pEx->out, &strErr);
                if (!pEx->bOk) pEx->strErr = strErr;
                m_pMonitor->record(CommExchangeLog{0, m_strName, false, frame,
                                                   t.nsecsElapsed() / 1000, pEx->bOk, pEx->strErr});
            }
        }
    } else {   // WriteWords
        const QByteArray req = m_pProtocol->encodeWriteWords(addrOf(pEx->nAddr), pEx->in);
        if (req.isEmpty()) {
            pEx->bOk = false;
            pEx->strErr = MasterChannel::writeEncodeError(m_pProtocol->name(), addrOf(pEx->nAddr), static_cast<int>(pEx->in.size()));   // 20260927 ZJH ③ P2：共用文案
        } else {
            const IProtocol::Pending pending{IProtocol::Pending::Kind::Write, static_cast<int>(pEx->in.size())};
            QByteArray frame;
            if (!exchangeFrame(req, pending, &frame, &strErr)) {
                pEx->bOk = false;
                pEx->strErr = strErr;
            } else {
                pEx->bOk = m_pProtocol->decodeWriteAck(frame, &strErr);
                if (!pEx->bOk) pEx->strErr = strErr;
                m_pMonitor->record(CommExchangeLog{0, m_strName, false, frame,
                                                   t.nsecsElapsed() / 1000, pEx->bOk, pEx->strErr});
            }
        }
    }

    // 20260913 ZJH 先查弃置再 release：调用方超时返回后，那个 Exchange 只剩本线程一个引用，
    // release 没人取，白占一次信号量操作
    if (!pEx->bAbandoned.load(std::memory_order_relaxed)) pEx->done.release();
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
    if (m_opts.nConnectTimeoutMs <= 0) m_opts.nConnectTimeoutMs = 1000;
}

MasterChannel::~MasterChannel() {
    stop();   // 20260913 ZJH 必须等线程退出：Worker 持有指向本类成员的指针
}

void MasterChannel::setRestartFactories(TransportFactory fnTransport, ProtocolFactory fnProtocol) {
    m_fnTransport = std::move(fnTransport);   // 20260927 ZJH ③-P0：存下来，停过之后的 start 用它现造
    m_fnProtocol  = std::move(fnProtocol);
}

bool MasterChannel::start(QString* pErr) {
    // 20260929 ZJH ③ 修复（P0-1）：上一次 stop 是强杀收场的——被杀的线程可能正持着传输句柄（socket / COM 口）与内部锁，
    // 再用工厂现造一份就是旧句柄泄漏、同一台 PLC 双开。照工位的先例（StationRunner::start）明确拒绝，让上层看见「需重启进程」
    if (m_bPoisoned) {
        if (pErr) *pErr = QCoreApplication::translate("MasterChannel", "通道 %1 上次停止时工作线程被强制终止（传输句柄可能还占着），需重启进程").arg(m_strName);
        return false;
    }
    if (m_pHost && m_pHost->isRunning()) return true;   // 幂等（控制线程自己写的指针，自己读不用锁）
    // 20260927 ZJH ③-P0：上一轮 start 已把传输与协议交给工作线程（stop 时随线程销毁）。有工厂就现造一份，
    // 停线后再启动才走得通；没工厂（直接构造的一次性通道）保持原行为，落到下面的「已停止过」
    if ((!m_pPendingTransport || !m_pPendingProtocol) && m_fnTransport && m_fnProtocol) {
        m_pPendingTransport = m_fnTransport();
        m_pPendingProtocol  = m_fnProtocol();
        m_nRetry.store(0, std::memory_order_relaxed);   // 新的一轮连接，重连计数从零算（界面「已重试 N 次」不该带着上一轮）
    }
    if (!m_pPendingTransport || !m_pPendingProtocol) {
        if (pErr) *pErr = QCoreApplication::translate("MasterChannel", "通道 %1 已停止过，不能重复启动").arg(m_strName);
        return false;
    }
    auto pWorker = std::make_unique<Worker>(m_strName,
                                            std::move(m_pPendingTransport),
                                            std::move(m_pPendingProtocol),
                                            m_opts, &m_state, &m_nRetry, &m_monitor, &m_readySem);
    Worker* pW = pWorker.get();
    auto pHost = std::make_unique<foundation::WorkerHost>(std::move(pWorker));
    if (!pHost->start()) {
        if (pErr) *pErr = QCoreApplication::translate("MasterChannel", "通道 %1 工作线程启动失败").arg(m_strName);
        return false;   // 没挂出去：宿主随局部变量析构（从未跑起来的宿主自己删 worker）
    }
    {
        // 20260929 ZJH ③ 修复（P0-2）：起好了再挂出去，submit 在别的线程读这两个指针
        QMutexLocker lk(&m_hostMutex);
        m_pWorker = pW;
        m_pHost = std::move(pHost);
    }
    // 20260913 ZJH 等 onStarted 把第一次连接尝试做完。上限给连接超时加一截余量：
    // TcpClientTransport::open 最坏就阻塞 nConnectTimeoutMs，再多等 500 ms 覆盖线程起步开销。
    // 等不到也不算失败（线程已经在跑，重连定时器会继续工作），只是 state() 暂时还不准
    if (!m_readySem.tryAcquire(1, m_opts.nConnectTimeoutMs + 500)) {
        QZ_LOGW("Comm", QStringLiteral("通道 %1 首次连接尝试未在预期内完成，状态稍后才准").arg(m_strName));
    }
    return true;
}

void MasterChannel::stop() {
    // 20260929 ZJH ③ 修复（P0-2）：先在锁里把宿主摘下来，再在锁外停——停机可能要等到 nStopTimeoutMs，不能在锁里等；
    // 摘下之后 submit 一律见空、报「未运行」，不会再碰正在拆的宿主
    std::unique_ptr<foundation::WorkerHost> pHost;
    {
        QMutexLocker lk(&m_hostMutex);
        pHost = std::move(m_pHost);
        m_pWorker = nullptr;
    }
    if (!pHost) return;
    // 20260929 ZJH ③ 修复（P0-1）：强杀收场就置毒（见 start）。原来丢弃 stop 的结果，下一次 start 照常现造
    if (pHost->stop(m_opts.nStopTimeoutMs) == foundation::StopResult::Terminated) {
        m_bPoisoned = true;
        QZ_LOGE("Comm", QStringLiteral("通道 %1 停止时工作线程被强制终止：传输句柄可能还占着，本通道拒绝再启动，需重启进程").arg(m_strName));
    }
    pHost.reset();
    m_state.store(LinkState::Offline, std::memory_order_relaxed);
}

bool MasterChannel::isRunning() const {
    QMutexLocker lk(&m_hostMutex);   // 20260929 ZJH ③ 修复（P0-2）：状态行等别的线程也会问
    return m_pHost && m_pHost->isRunning();
}

bool MasterChannel::submit(const std::shared_ptr<Exchange>& pEx, QString* pErr) {
    {
        // 20260929 ZJH ③ 修复（P0-2）：读指针与投递都在锁里——stop 在锁里摘宿主，摘下之后这里一律见空；投递只是入队，不等
        QMutexLocker lk(&m_hostMutex);
        if (!m_pHost || !m_pWorker) {
            if (pErr) *pErr = QCoreApplication::translate("MasterChannel", "通道 %1 未运行").arg(m_strName);
            return false;
        }
        Worker* pW = m_pWorker;
        // 20260913 ZJH 捕获 shared_ptr 让 Exchange 在两边都活着；捕获裸 Worker* 是安全的：
        // 投进 worker 队列的仿函数一定在它的 deleteLater 之前被处理（WorkerHost 的收尾顺序保证）
        if (!m_pHost->invoke([pW, pEx] { pW->service(pEx); })) {
            if (pErr) *pErr = QCoreApplication::translate("MasterChannel", "通道 %1 未运行或正在停止").arg(m_strName);
            return false;
        }
    }
    // 20260913 ZJH 调用方这一侧的等待要比通道线程自己的请求时限**长一截**。两者一样长的话，
    // 调用方总是先超时走人，而通道线程还在读循环里没来得及断链与写具体原因——用户看到的永远是
    // 笼统的「请求超时」，state() 也还停在 Connected。多给 250 ms，让通道线程的超时先到，
    // 由它给出「读应答超时（N ms，已收 M 字节）」这种能定位的文案，并完成断链与退避
    if (!pEx->done.tryAcquire(1, m_opts.nRequestTimeoutMs + 250)) {
        // 20260913 ZJH 先置弃置再补一次零等待的 tryAcquire：通道线程可能恰好在我们超时的
        // 那一瞬间 release 了。不补这一下，一次本已成功的交换会被报成超时
        pEx->bAbandoned.store(true, std::memory_order_relaxed);
        if (!pEx->done.tryAcquire(1, 0)) {
            if (pErr) {
                *pErr = QCoreApplication::translate("MasterChannel", "通道 %1 请求超时（等待 %2 ms 无应答，通道线程未在时限内回话）")
                            .arg(m_strName).arg(m_opts.nRequestTimeoutMs + 250);
            }
            return false;
        }
        pEx->bAbandoned.store(false, std::memory_order_relaxed);   // 其实成了，撤回弃置
    }
    if (!pEx->bOk && pErr) *pErr = pEx->strErr;
    return pEx->bOk;
}

bool MasterChannel::readWords(int nAddr, int nCount, QVector<quint16>* pOut, QString* pErr) {
    if (!pOut) return false;
    if (nCount <= 0) {
        if (pErr) *pErr = MasterChannel::readCountError(nCount);   // 20260927 ZJH ③ P2：共用文案
        return false;
    }
    auto pEx = std::make_shared<Exchange>();
    pEx->kind = Exchange::Kind::ReadWords;
    pEx->nAddr = nAddr;
    pEx->nCount = nCount;
    if (!submit(pEx, pErr)) return false;
    *pOut = pEx->out;
    return true;
}

bool MasterChannel::writeWords(int nAddr, const QVector<quint16>& words, QString* pErr) {
    if (words.isEmpty()) return true;   // 20260913 ZJH 写零个字不算错，直接成功
    auto pEx = std::make_shared<Exchange>();
    pEx->kind = Exchange::Kind::WriteWords;
    pEx->nAddr = nAddr;
    pEx->in = words;
    return submit(pEx, pErr);
}

bool MasterChannel::sendBytes(const QByteArray& data, QString* pErr) {
    if (data.isEmpty()) return true;
    auto pEx = std::make_shared<Exchange>();
    pEx->kind = Exchange::Kind::SendBytes;
    pEx->bytes = data;
    return submit(pEx, pErr);
}

}   // namespace quartz::comm
