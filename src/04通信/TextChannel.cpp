// 20261012 ZJH Q9a 文本通道（见 TextChannel.h）
#include "TextChannel.h"
#include "Logger.h"

#include <QCoreApplication>   // QCoreApplication::translate：原因文字
#include <QDateTime>          // 重连时刻
#include <QDeadlineTimer>     // 等行的截止
#include <QElapsedTimer>      // 一问一答的时限
#include <QSemaphore>         // 等通道线程做完
#include <QTimer>             // 读循环
#include <algorithm>          // std::clamp / std::min / std::max

namespace quartz::comm {

namespace {

constexpr int kBackoffMs[] = {1000, 2000, 4000, 8000, 10000};                                // 20261012 ZJH 重连退避（同主站）
constexpr int kBackoffCount = static_cast<int>(sizeof(kBackoffMs) / sizeof(kBackoffMs[0]));   // 20261012 ZJH 表长
constexpr int kWriteTimeoutMs = 1000;        // 20261012 ZJH 写一行的时限
constexpr int kCallerSlackMs = 250;          // 20261012 ZJH 调用方等通道线程比通道自己的时限多等一截（同主站：让通道线程先给出能定位的原因）
constexpr int kRxMaxBytes = 64 * 1024;       // 20261012 ZJH 一直没有结束符的输入最多攒这么多（再多丢掉：对端乱发或结束符配错）
constexpr int kDrainReads = 16;              // 20261012 ZJH 一拍最多连读几次（有积压时一拍读干净，又不霸住线程）

// 20261012 ZJH 选项钳到合理范围（不信任调用方）
TextChannelOptions clamped(TextChannelOptions o) {
    o.nPollMs = std::clamp(o.nPollMs, 1, 50);
    o.nQueueMax = std::clamp(o.nQueueMax, 16, 4096);
    if (o.nReconnectIntervalMs > 0) o.nReconnectIntervalMs = std::clamp(o.nReconnectIntervalMs, 100, 10000);
    o.nConnectTimeoutMs = std::clamp(o.nConnectTimeoutMs, 50, 2000);
    o.nStopTimeoutMs = std::clamp(o.nStopTimeoutMs, 100, 10000);
    return o;   // 20261012 ZJH 交回
}

// 20261012 ZJH 一件交给通道线程做的事。状态只往前走：0 等着 → 1 在做（通道线程抢到）或 2 弃置（调用方等不及抢到）。
// 两边用 CAS 抢：调用方抢到弃置 = 这件事**一定没做**（这一行没发出去）；通道线程抢到在做 = 调用方接着等它做完拿真结论。
// 这样「等不及」不会变成「不知道发没发」——对运动命令，「可能发了也可能没发」比明确的失败难处置得多
struct Job {
    QSemaphore        done;              // 20261012 ZJH 做完放行一次
    std::atomic<int>  nState{0};         // 20261012 ZJH 0 等着 / 1 在做 / 2 弃置
    bool              bOk = false;       // 20261012 ZJH 成没成（done 放行之后才读）
    QString           strErr;            // 20261012 ZJH 原因
};

// 20261012 ZJH 启动闸：start 等第一拍，通道线程做完第一拍放行。两边共享——start 等超时先返回时，通道线程晚到的放行不碰已销毁的栈对象，
// 也不会把一张多余的许可留给下一次 start
struct StartGate {
    QSemaphore        ready;             // 20261012 ZJH 第一拍做完放行一次
    std::atomic_bool  bOk{true};         // 20261012 ZJH 第一拍的结论（服务端监听失败、造不出传输置假）
    QString           strErr;            // 20261012 ZJH 失败的原因（放行之前写好，只在拿到放行之后读）
};

}   // namespace

// ---------------------------------------------------------------------------
// 20261012 ZJH 活在通道线程里的那一半：现造并持有传输，跑读循环与重连
// ---------------------------------------------------------------------------
class TextChannel::Worker final : public foundation::WorkerBase {
public:
    Worker(TextChannel* pOwner, TransportFactory fnMake, std::shared_ptr<StartGate> pGate)
        : foundation::WorkerBase(pOwner->m_strName), m_pOwner(pOwner), m_fnMake(std::move(fnMake)), m_pGate(std::move(pGate)) {}

    void onStarted() override {
        // 20261012 ZJH 传输在通道线程上现造（socket、监听的线程亲和）
        m_pTransport = m_fnMake ? m_fnMake() : nullptr;
        if (!m_pTransport) {
            m_pGate->strErr = QCoreApplication::translate("TextChannel", "通道 %1 造不出传输").arg(m_pOwner->m_strName);
            m_pGate->bOk.store(false);
            m_pGate->ready.release();
            return;
        }
        // 20261012 ZJH 定时器必须在通道线程里建（线程亲和）
        m_pTimer = new QTimer(this);
        m_pTimer->setInterval(m_pOwner->m_opts.nPollMs);
        QObject::connect(m_pTimer, &QTimer::timeout, this, [this] { tick(); });
        if (m_pOwner->m_opts.bServer) {
            // 20261012 ZJH 服务端：开始监听；失败是我方配置问题（端口占用），start 报失败（同从站）
            QString strErr;   // 20261012 ZJH 监听失败的原因
            if (m_pTransport->open(&strErr)) {
                m_bListening = true;
            } else {
                QZ_LOGE("Comm", QStringLiteral("文本通道 %1 监听失败：%2").arg(m_pOwner->m_strName, strErr));
                m_pGate->strErr = strErr;
                m_pGate->bOk.store(false);
            }
            m_pOwner->m_eState.store(LinkState::Offline);
        } else {
            tryConnect();   // 20261012 ZJH 客户端：首连不上不算失败，进退避
        }
        m_pTimer->start();
        m_pGate->ready.release();   // 20261012 ZJH 第一拍做完：放行 start
    }

    void onStopping() override {
        if (m_pTimer) m_pTimer->stop();
        if (m_pTransport) m_pTransport->close();
        m_pOwner->m_eState.store(LinkState::Offline);
    }

    // 20261012 ZJH 在通道线程上做一件事（调用方已投递）：先抢「在做」，调用方已弃置就不做
    void run(const std::shared_ptr<Job>& pJob, const std::function<bool(Worker*, QString*)>& fn) {
        int nExpected = 0;   // 20261012 ZJH 只从「等着」抢
        if (!pJob->nState.compare_exchange_strong(nExpected, 1)) return;   // 20261012 ZJH 调用方不等了：不做（这一行不发出去）
        QString strErr;                         // 20261012 ZJH 原因
        const bool bOk = fn(this, &strErr);     // 20261012 ZJH 做
        pJob->bOk = bOk;
        pJob->strErr = strErr;
        pJob->done.release();
    }

    // 20261012 ZJH 丢掉还没读的输入、半行与队列里的行（一问一答发送前）
    void discardAll() {
        if (m_pTransport) m_pTransport->discardInput();
        m_rx.clear();
        m_pOwner->discardLines();
    }

    // 20261012 ZJH 写原样字节；写不出去且链路断了就进重连
    bool writeRaw(const QByteArray& data, QString* pErr) {
        if (!m_pTransport || !m_pTransport->isOpen()) {
            if (pErr) *pErr = QCoreApplication::translate("TextChannel", "通道 %1 没连上").arg(m_pOwner->m_strName);
            return false;
        }
        if (m_pTransport->writeAll(data, kWriteTimeoutMs, pErr)) return true;
        if (!m_pOwner->m_opts.bServer && !m_pTransport->isOpen()) onLinkBroken(pErr ? *pErr : QString());
        return false;
    }

private:
    // 20261012 ZJH 一拍：没连上的客户端到点重连；连着就零等待地读、切行
    void tick() {
        const TextChannelOptions& o = m_pOwner->m_opts;   // 20261012 ZJH 选项
        if (!o.bServer && !m_pTransport->isOpen()) {
            if (QDateTime::currentMSecsSinceEpoch() >= m_nNextRetryMs) tryConnect();
            return;
        }
        if (o.bServer && !m_bListening) return;   // 20261012 ZJH 监听没起来：什么都不做
        QString strErr;   // 20261012 ZJH 读的原因（零等待：没数据也会说超时，不当回事）
        for (int i = 0; i < kDrainReads; ++i) {
            if (!m_pTransport->readAvailable(&m_rx, 0, &strErr)) break;
        }
        const bool bOpen = m_pTransport->isOpen();   // 20261012 ZJH 读完还连着没有（服务端：有没有活动连接）
        if (!o.bServer && !bOpen) {
            onLinkBroken(strErr);   // 20261012 ZJH 客户端：对端断了，进重连
            return;
        }
        m_pOwner->m_eState.store(bOpen ? LinkState::Connected : LinkState::Offline);
        splitLines();
    }

    // 20261012 ZJH 把攒着的字节按结束符切成行，进队列
    void splitLines() {
        const bool bCr = m_pOwner->m_opts.eTerminator == TextTerminator::Cr;   // 20261012 ZJH 以 \r 断行
        const char chEnd = bCr ? '\r' : '\n';                                     // 20261012 ZJH 断行字符
        for (;;) {
            const qsizetype nIdx = m_rx.indexOf(chEnd);   // 20261012 ZJH 下一处断行
            if (nIdx < 0) break;
            QByteArray line = m_rx.left(nIdx);            // 20261012 ZJH 这一行
            m_rx.remove(0, nIdx + 1);
            if (bCr) line.replace('\n', QByteArray());    // 20261012 ZJH \r 断行时 \n 当空白丢掉
            else if (line.endsWith('\r')) line.chop(1);   // 20261012 ZJH \n 断行时去掉行尾 \r
            if (line.trimmed().isEmpty()) continue;       // 20261012 ZJH 空行不要
            m_pOwner->pushLine(line);
        }
        // 20261012 ZJH 一直没有结束符：攒太多就丢（对端乱发或结束符配错），记一笔
        if (m_rx.size() > kRxMaxBytes) {
            QZ_LOGW("Comm", QStringLiteral("文本通道 %1 收了 %2 字节还没有结束符：丢掉（检查对端的结束符设置）").arg(m_pOwner->m_strName).arg(m_rx.size()));
            m_rx.clear();
        }
    }

    // 20261012 ZJH 客户端连一次；不成按退避排下一次
    void tryConnect() {
        QString strErr;   // 20261012 ZJH 连不上的原因
        if (m_pTransport->open(&strErr)) {
            m_nRetry = 0;
            m_rx.clear();
            m_pOwner->m_eState.store(LinkState::Connected);
            QZ_LOGI("Comm", QStringLiteral("文本通道 %1 已连接").arg(m_pOwner->m_strName));
            return;
        }
        const int nIdx = std::min(m_nRetry, kBackoffCount - 1);   // 20261012 ZJH 退避表的第几档
        ++m_nRetry;
        const int nDelayMs = m_pOwner->m_opts.nReconnectIntervalMs > 0 ? m_pOwner->m_opts.nReconnectIntervalMs : kBackoffMs[nIdx];
        m_nNextRetryMs = QDateTime::currentMSecsSinceEpoch() + nDelayMs;
        m_pOwner->m_eState.store(LinkState::Connecting);
        QZ_LOGW("Comm", QStringLiteral("文本通道 %1 连不上（%2），%3 ms 后再试").arg(m_pOwner->m_strName, strErr).arg(nDelayMs));
    }

    // 20261012 ZJH 客户端链路断了：关掉、排重连（第一档）
    void onLinkBroken(const QString& strWhy) {
        QZ_LOGW("Comm", QStringLiteral("文本通道 %1 断开：%2").arg(m_pOwner->m_strName, strWhy));
        m_pTransport->close();
        m_rx.clear();
        m_nRetry = 0;
        m_nNextRetryMs = QDateTime::currentMSecsSinceEpoch() + (m_pOwner->m_opts.nReconnectIntervalMs > 0 ? m_pOwner->m_opts.nReconnectIntervalMs : kBackoffMs[0]);
        m_pOwner->m_eState.store(LinkState::Connecting);
    }

    TextChannel*                m_pOwner;              // 20261012 ZJH 外面那一半（活得比本对象久：stop 等线程收尾）
    TransportFactory            m_fnMake;              // 20261012 ZJH 传输工厂（onStarted 调一次）
    std::shared_ptr<StartGate>  m_pGate;               // 20261012 ZJH 启动闸
    std::unique_ptr<ITransport> m_pTransport;          // 20261012 ZJH 传输（只在通道线程上碰；随本对象在通道线程上销毁）
    QTimer*                     m_pTimer = nullptr;    // 20261012 ZJH 读循环（归 this）
    QByteArray                  m_rx;                  // 20261012 ZJH 攒着的字节（半行）
    bool                        m_bListening = false;  // 20261012 ZJH 服务端在监听
    int                         m_nRetry = 0;          // 20261012 ZJH 连续重连失败次数
    qint64                      m_nNextRetryMs = 0;    // 20261012 ZJH 下一次重连的时刻
};

// ---------------------------------------------------------------------------
// 20261012 ZJH 外面那一半
// ---------------------------------------------------------------------------

QByteArray TextChannel::terminatorBytes(TextTerminator e) {
    switch (e) {
    case TextTerminator::CrLf: return QByteArrayLiteral("\r\n");
    case TextTerminator::Cr: return QByteArrayLiteral("\r");
    case TextTerminator::Lf: return QByteArrayLiteral("\n");
    }
    return QByteArrayLiteral("\r\n");   // 20261012 ZJH 越界值：按缺省
}

QString TextChannel::wordsRefusedText(const QString& strName) {
    return QCoreApplication::translate("TextChannel", "通道 %1 是文本通道（一行一问一答），不读写字").arg(strName);
}

TextChannel::TextChannel(QString strName, TransportFactory fnMakeTransport, TextChannelOptions opts)
    : m_strName(std::move(strName)), m_fnMakeTransport(std::move(fnMakeTransport)), m_opts(clamped(opts)) {}

TextChannel::~TextChannel() {
    stop();   // 20261012 ZJH 析构自己收尾：Worker 借用着本对象
}

bool TextChannel::start(QString* pErr) {
    QMutexLocker lk(&m_mutexLife);   // 20261012 ZJH 整个启动串行（通道线程从不拿这把锁，持着等第一拍不会死锁）
    if (m_bPoisoned) {
        if (pErr) *pErr = QCoreApplication::translate("TextChannel", "通道 %1 上次停止时工作线程被强制终止（连接可能还占着），需重启进程").arg(m_strName);
        return false;
    }
    if (m_pHost) return true;   // 20261012 ZJH 幂等
    auto pGate = std::make_shared<StartGate>();   // 20261012 ZJH 这一次启动的闸
    auto pWorker = std::make_unique<Worker>(this, m_fnMakeTransport, pGate);
    Worker* pW = pWorker.get();
    auto pHost = std::make_unique<foundation::WorkerHost>(std::move(pWorker));
    {
        QMutexLocker lq(&m_mutexQueue);   // 20261012 ZJH 新的一轮：上一轮剩下的行作废，开始收
        m_lstQueue.clear();
        m_bClosed = false;
    }
    if (!pHost->start()) {
        {
            QMutexLocker lq(&m_mutexQueue);
            m_bClosed = true;
        }
        if (pErr) *pErr = QCoreApplication::translate("TextChannel", "通道 %1 工作线程启动失败").arg(m_strName);
        return false;   // 20261012 ZJH 没跑起来的宿主随局部变量析构（自己删 worker）
    }
    // 20261012 ZJH 等第一拍（客户端最坏阻塞一个连接时限）；等不到也不算失败，状态稍后才准
    const bool bReady = pGate->ready.tryAcquire(1, m_opts.nConnectTimeoutMs + 500);
    if (!bReady) QZ_LOGW("Comm", QStringLiteral("文本通道 %1 首次连接尝试未在预期内完成，状态稍后才准").arg(m_strName));
    if (bReady && !pGate->bOk.load()) {
        // 20261012 ZJH 服务端监听失败 / 造不出传输：我方配置问题，整体回滚（宿主还没挂出去，别人碰不到）
        if (pErr) *pErr = QCoreApplication::translate("TextChannel", "文本通道 %1 起不来：%2").arg(m_strName, pGate->strErr);
        if (pHost->stop(m_opts.nStopTimeoutMs) == foundation::StopResult::Terminated) {
            m_bPoisoned = true;
            QZ_LOGE("Comm", QStringLiteral("文本通道 %1 回滚时工作线程被强制终止，本通道拒绝再启动，需重启进程").arg(m_strName));
        }
        {
            QMutexLocker lq(&m_mutexQueue);
            m_bClosed = true;
        }
        m_condQueue.wakeAll();
        return false;
    }
    m_pWorkerRaw = pW;
    m_pHost = std::move(pHost);
    return true;
}

void TextChannel::stop() {
    std::unique_ptr<foundation::WorkerHost> pHost;   // 20261012 ZJH 锁里摘下、锁外停（停可能要等）
    {
        QMutexLocker lk(&m_mutexLife);
        pHost = std::move(m_pHost);
        m_pWorkerRaw = nullptr;
    }
    {
        QMutexLocker lq(&m_mutexQueue);   // 20261012 ZJH 在锁里置，等行的人醒来一定看得见（不丢唤醒）
        m_bClosed = true;
    }
    m_condQueue.wakeAll();   // 20261012 ZJH 叫醒正在等行的人
    if (!pHost) return;
    if (pHost->stop(m_opts.nStopTimeoutMs) == foundation::StopResult::Terminated) {
        QMutexLocker lk(&m_mutexLife);
        m_bPoisoned = true;   // 20261012 ZJH 被杀的线程可能还占着 socket：拒绝再启动（同主站）
        QZ_LOGE("Comm", QStringLiteral("文本通道 %1 停止时工作线程被强制终止：连接可能还占着，本通道拒绝再启动，需重启进程").arg(m_strName));
    }
    pHost.reset();
    m_eState.store(LinkState::Offline);
}

bool TextChannel::isRunning() const {
    QMutexLocker lk(&m_mutexLife);
    return m_pHost && m_pHost->isRunning();
}

bool TextChannel::runOnWorker(const std::function<bool(Worker*, QString*)>& fn, int nWaitMs, QString* pErr) {
    auto pJob = std::make_shared<Job>();   // 20261012 ZJH 两边都活着
    {
        QMutexLocker lk(&m_mutexLife);
        if (!m_pHost || !m_pWorkerRaw) {
            if (pErr) *pErr = QCoreApplication::translate("TextChannel", "通道 %1 未运行").arg(m_strName);
            return false;
        }
        Worker* pW = m_pWorkerRaw;   // 20261012 ZJH 投递的仿函数一定在 worker 的 deleteLater 之前处理（WorkerHost 的收尾顺序保证）
        if (!m_pHost->invoke([pW, pJob, fn] { pW->run(pJob, fn); })) {
            if (pErr) *pErr = QCoreApplication::translate("TextChannel", "通道 %1 未运行或正在停止").arg(m_strName);
            return false;
        }
    }
    if (!pJob->done.tryAcquire(1, nWaitMs + kCallerSlackMs)) {
        int nExpected = 0;   // 20261012 ZJH 只从「等着」抢
        if (pJob->nState.compare_exchange_strong(nExpected, 2)) {
            // 20261012 ZJH 抢到弃置：通道线程还没轮到它，以后也不会做——明确没发出去
            if (pErr) *pErr = QCoreApplication::translate("TextChannel", "通道 %1 的通道线程 %2 ms 内没轮到这一笔（没发出去）").arg(m_strName).arg(nWaitMs + kCallerSlackMs);
            return false;
        }
        // 20261012 ZJH 通道线程已经在做：等它做完拿真结论（写一行有自己的时限，等得到；再等不到只能是线程被杀）
        if (!pJob->done.tryAcquire(1, kWriteTimeoutMs * 2)) {
            if (pErr) *pErr = QCoreApplication::translate("TextChannel", "通道 %1 的通道线程卡住了（这一笔可能已经发出）").arg(m_strName);
            return false;
        }
    }
    if (!pJob->bOk && pErr) *pErr = pJob->strErr;
    return pJob->bOk;
}

void TextChannel::pushLine(const QByteArray& line) {
    {
        QMutexLocker lk(&m_mutexQueue);
        if (m_lstQueue.size() >= m_opts.nQueueMax) {   // 20261012 ZJH 满了丢最旧（没人取：对端只管发）
            m_lstQueue.removeFirst();
            const int nDropped = ++m_nDropped;   // 20261012 ZJH 丢掉的累计
            if (nDropped == 1 || nDropped % 100 == 0) {
                QZ_LOGW("Comm", QStringLiteral("文本通道 %1 的收到队列满了（%2 行），丢掉最旧的（累计 %3 行）").arg(m_strName).arg(m_opts.nQueueMax).arg(nDropped));
            }
        }
        m_lstQueue << line;
    }
    m_condQueue.wakeAll();
}

bool TextChannel::readWords(int, int, QVector<quint16>*, QString* pErr, CommErrorKind* pKind) {
    if (pErr) *pErr = wordsRefusedText(m_strName);
    if (pKind) *pKind = CommErrorKind::Encode;   // 20261012 ZJH 与「编不出报文」同类：配置问题，不是链路问题
    return false;
}

bool TextChannel::writeWords(int, const QVector<quint16>&, QString* pErr, CommErrorKind* pKind) {
    if (pErr) *pErr = wordsRefusedText(m_strName);
    if (pKind) *pKind = CommErrorKind::Encode;
    return false;
}

bool TextChannel::sendBytes(const QByteArray& data, QString* pErr) {
    if (data.isEmpty()) return true;   // 20261012 ZJH 空载荷：直接成功、一个字节都不发（主站同）
    return runOnWorker([data](Worker* pW, QString* pE) { return pW->writeRaw(data, pE); }, kWriteTimeoutMs, pErr);   // 20261012 ZJH 原样发
}

bool TextChannel::sendLine(const QByteArray& line, QString* pErr) {
    const QByteArray data = line + terminatorBytes(m_opts.eTerminator);   // 20261012 ZJH 加结束符
    return runOnWorker([data](Worker* pW, QString* pE) { return pW->writeRaw(data, pE); }, kWriteTimeoutMs, pErr);
}

bool TextChannel::request(const QByteArray& line, QByteArray* pReply, int nTimeoutMs, QString* pErr, bool* pbTimeout) {
    if (pbTimeout) *pbTimeout = false;
    const int nMs = std::clamp(nTimeoutMs, 50, 2000);   // 20261012 ZJH 单次时限（同主站钳到 2 s 内）
    QElapsedTimer t;                                     // 20261012 ZJH 从发起算
    t.start();
    const QByteArray data = line + terminatorBytes(m_opts.eTerminator);   // 20261012 ZJH 加结束符
    // 20261012 ZJH 在通道线程上一步做完「丢旧 → 写」：读循环插不进来，陈旧行不会被当成这一笔的应答
    if (!runOnWorker([data](Worker* pW, QString* pE) {
            pW->discardAll();
            return pW->writeRaw(data, pE);
        }, kWriteTimeoutMs, pErr)) {
        return false;   // 20261012 ZJH 没发出去（或发的时候出错）：不是超时
    }
    const int nLeft = nMs - static_cast<int>(t.elapsed());   // 20261012 ZJH 剩下的时限
    if (nLeft <= 0 || !takeLine(pReply, nLeft)) {
        if (pbTimeout) *pbTimeout = true;
        if (pErr) *pErr = QCoreApplication::translate("TextChannel", "通道 %1 等应答超时（%2 ms；不重发）").arg(m_strName).arg(nMs);
        return false;
    }
    return true;
}

bool TextChannel::takeLine(QByteArray* pLine, int nWaitMs) {
    QMutexLocker lk(&m_mutexQueue);
    QDeadlineTimer deadline(std::max(0, nWaitMs));   // 20261012 ZJH 截止
    while (m_lstQueue.isEmpty() && !m_bClosed) {
        if (!m_condQueue.wait(&m_mutexQueue, deadline)) break;   // 20261012 ZJH 到点了
    }
    if (m_lstQueue.isEmpty()) return false;
    const QByteArray line = m_lstQueue.takeFirst();   // 20261012 ZJH 最早的一行
    if (pLine) *pLine = line;
    return true;
}

void TextChannel::discardLines() {
    QMutexLocker lk(&m_mutexQueue);
    m_lstQueue.clear();   // 20261012 ZJH 全丢
}

int TextChannel::queuedLines() const {
    QMutexLocker lk(&m_mutexQueue);
    return static_cast<int>(m_lstQueue.size());
}

}   // namespace quartz::comm
