// 20261012 ZJH Q9a 文本通道（见 TextChannel.h）
#include "TextChannel.h"
#include "Logger.h"

#include <QCoreApplication>   // QCoreApplication::translate：原因文字
#include <QDeadlineTimer>     // 等行的截止
#include <QElapsedTimer>      // 重连时刻（单调时钟）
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
    o.nPollMs = std::clamp(o.nPollMs, 1, 50);  // 20261031 ZJH 读循环一拍钳到 1 到 50 ms
    o.nQueueMax = std::clamp(o.nQueueMax, 16, 4096);  // 20261031 ZJH 队列上限钳到 16 到 4096 行
    // 20261031 ZJH 固定重连间隔只钳正数，0 表示用退避表
    if (o.nReconnectIntervalMs > 0) o.nReconnectIntervalMs = std::clamp(o.nReconnectIntervalMs, 100, 10000);
    o.nConnectTimeoutMs = std::clamp(o.nConnectTimeoutMs, 50, 2000);  // 20261031 ZJH 连接时限钳到 50 到 2000 ms
    o.nStopTimeoutMs = std::clamp(o.nStopTimeoutMs, 100, 10000);      // 20261031 ZJH 停机等待钳到 100 到 10000 ms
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
    // 20261031 ZJH 构造：记下外面那一半、传输工厂与启动闸，传输到 onStarted 才造
    Worker(TextChannel* pOwner, TransportFactory fnMake, std::shared_ptr<StartGate> pGate)
        : foundation::WorkerBase(pOwner->m_strName), m_pOwner(pOwner), m_fnMake(std::move(fnMake)), m_pGate(std::move(pGate)) {}

    // 20261031 ZJH 通道线程起来后：造传输、建读循环定时器，服务端开始监听、客户端试连一次，最后放行 start
    void onStarted() override {
        m_clock.start();   // 20261012 ZJH 重连时刻用单调时钟（墙钟往回校时会让下一次重连推后同样多，Q9a 评审 B-A1 同理）
        // 20261012 ZJH 传输在通道线程上现造（socket、监听的线程亲和）
        m_pTransport = m_fnMake ? m_fnMake() : nullptr;
        if (!m_pTransport) {  // 20261031 ZJH 造不出传输
            // 20261031 ZJH 启动闸记下原因
            m_pGate->strErr = QCoreApplication::translate("TextChannel", "通道 %1 造不出传输").arg(m_pOwner->m_strName);
            m_pGate->bOk.store(false);  // 20261031 ZJH 第一拍结论为失败
            m_pGate->ready.release();   // 20261031 ZJH 放行 start，让它读到失败
            return;                     // 20261031 ZJH 到此为止
        }
        // 20261012 ZJH 定时器必须在通道线程里建（线程亲和）
        m_pTimer = new QTimer(this);
        m_pTimer->setInterval(m_pOwner->m_opts.nPollMs);  // 20261031 ZJH 每 nPollMs 跑一拍
        QObject::connect(m_pTimer, &QTimer::timeout, this, [this] { tick(); });  // 20261031 ZJH 每拍调 tick
        if (m_pOwner->m_opts.bServer) {                   // 20261031 ZJH 服务端传输
            // 20261012 ZJH 服务端：开始监听；失败是我方配置问题（端口占用），start 报失败（同从站）
            QString strErr;   // 20261012 ZJH 监听失败的原因
            if (m_pTransport->open(&strErr)) {            // 20261031 ZJH 开始监听
                m_bListening = true;                      // 20261031 ZJH 记下在监听
            } else {          // 20261031 ZJH 监听失败
                // 20261031 ZJH 记一条监听失败的错误日志
                QZ_LOGE("Comm", QStringLiteral("文本通道 %1 监听失败：%2").arg(m_pOwner->m_strName, strErr));
                m_pGate->strErr = strErr;                 // 20261031 ZJH 启动闸记下原因
                m_pGate->bOk.store(false);                // 20261031 ZJH 第一拍结论为失败
            }
            m_pOwner->m_eState.store(LinkState::Offline);  // 20261031 ZJH 监听着但没人连 = 离线
        } else {            // 20261031 ZJH 客户端传输
            tryConnect();   // 20261012 ZJH 客户端：首连不上不算失败，进退避
        }
        m_pTimer->start();          // 20261031 ZJH 开始跑读循环
        m_pGate->ready.release();   // 20261012 ZJH 第一拍做完：放行 start
    }

    // 20261031 ZJH 通道线程收尾前：停读循环、关传输、状态置离线
    void onStopping() override {
        if (m_pTimer) m_pTimer->stop();  // 20261031 ZJH 停读循环
        if (m_pTransport) m_pTransport->close();  // 20261031 ZJH 关掉传输
        m_pOwner->m_eState.store(LinkState::Offline);  // 20261031 ZJH 状态置离线
    }

    // 20261012 ZJH 在通道线程上做一件事（调用方已投递）：先抢「在做」，调用方已弃置就不做
    void run(const std::shared_ptr<Job>& pJob, const std::function<bool(Worker*, QString*)>& fn) {
        int nExpected = 0;   // 20261012 ZJH 只从「等着」抢
        if (!pJob->nState.compare_exchange_strong(nExpected, 1)) return;   // 20261012 ZJH 调用方不等了：不做（这一行不发出去）
        QString strErr;                         // 20261012 ZJH 原因
        const bool bOk = fn(this, &strErr);     // 20261012 ZJH 做
        pJob->bOk = bOk;                        // 20261031 ZJH 回填成败
        pJob->strErr = strErr;                  // 20261031 ZJH 回填原因
        pJob->done.release();                   // 20261031 ZJH 放行等着的调用方
    }

    // 20261012 ZJH 丢掉还没读的输入、半行与队列里的行（一问一答发送前）
    void discardAll() {
        if (m_pTransport) m_pTransport->discardInput();  // 20261031 ZJH 丢掉传输里已到未读的字节
        m_rx.clear();  // 20261031 ZJH 丢掉半行
        m_pOwner->discardLines();                        // 20261031 ZJH 丢掉队列里的行
    }

    // 20261012 ZJH 写原样字节；写不出去且链路断了就进重连
    bool writeRaw(const QByteArray& data, QString* pErr) {
        if (!m_pTransport || !m_pTransport->isOpen()) {  // 20261031 ZJH 传输没造出或没连着
            // 20261031 ZJH 报没连上
            if (pErr) *pErr = QCoreApplication::translate("TextChannel", "通道 %1 没连上").arg(m_pOwner->m_strName);
            return false;  // 20261031 ZJH 写不了
        }
        if (m_pTransport->writeAll(data, kWriteTimeoutMs, pErr)) return true;  // 20261031 ZJH 整段写出即成功
        // 20261031 ZJH 客户端写失败且链路已断：走断线处理
        if (!m_pOwner->m_opts.bServer && !m_pTransport->isOpen()) linkLost(pErr ? *pErr : QString());
        return false;  // 20261031 ZJH 写失败
    }

private:
    // 20261012 ZJH 一拍：没连上的客户端到点重连；连着就零等待地读、切行
    void tick() {
        const TextChannelOptions& o = m_pOwner->m_opts;   // 20261012 ZJH 选项
        if (!o.bServer && !m_pTransport->isOpen()) {      // 20261031 ZJH 客户端且链路没开
            // 20261012 ZJH Q9a 评审 A-I3：两拍之间对端「发完一行就断」——事件循环已把这一行收进缓冲、链路已断。
            // 原来直接重连（重连会扔掉旧 socket 连同这一行，也不记「断开」、不走退避）；现在先读干净切行，再按断线处理
            if (m_bLinked) {
                linkLost(QCoreApplication::translate("TextChannel", "对端已断开"));  // 20261031 ZJH 上一拍还连着：刚断，读干净后按断线处理
                return;  // 20261031 ZJH 本拍到此为止
            }
            if (m_clock.elapsed() >= m_nNextRetryMs) tryConnect();              // 20261031 ZJH 到了重连时刻就试连一次
            return;      // 20261031 ZJH 没连着，本拍不读
        }
        if (o.bServer && !m_bListening) return;   // 20261012 ZJH 监听没起来：什么都不做
        // 20261012 ZJH Q9a 评审 A-M3：服务端先把活动连接（含刚断开的）缓冲里已有的读出来——下面收新连接时旧连接连缓冲一起被顶掉。
        // 先跟上连接代号（两拍之间发送时可能已经换了连接），再读：读出来的属于此刻的活动连接
        if (o.bServer) {
            followGeneration();  // 20261031 ZJH 先跟上连接代号
            m_pTransport->readLeftover(&m_rx);  // 20261031 ZJH 把活动连接缓冲里已有的读出来
        }
        QString strErr;   // 20261012 ZJH 读的原因（零等待：没数据也会说超时，不当回事）
        for (int i = 0; i < kDrainReads; ++i) {  // 20261031 ZJH 连读几次，把积压读干净
            QByteArray chunk;   // 20261012 ZJH 这一次读到的（先放一边：读的时候可能换了连接）
            if (!m_pTransport->readAvailable(&chunk, 0, &strErr)) break;  // 20261031 ZJH 零等待读，没数据就停
            followGeneration();   // 20261012 ZJH 这一块属于读完时的那条连接：换过就先把上一条的整行切走、半行丢掉
            m_rx += chunk;        // 20261031 ZJH 攒进缓冲
        }
        const bool bOpen = m_pTransport->isOpen();   // 20261012 ZJH 读完还连着没有（服务端：有没有活动连接）
        if (!o.bServer && !bOpen) {                  // 20261031 ZJH 客户端且读完已断
            linkLost(strErr);   // 20261012 ZJH 客户端：对端断了（先把这一拍读到的切成行），进重连
            return;             // 20261031 ZJH 本拍到此为止
        }
        // 20261031 ZJH 按读完时有没有连接更新链路状态
        m_pOwner->m_eState.store(bOpen ? LinkState::Connected : LinkState::Offline);
        splitLines();           // 20261031 ZJH 按结束符切行进队列
    }

    // 20261012 ZJH Q9a 评审 A-M3：传输换了连接（服务端新连接顶掉旧连接）——攒着的字节里整行照收，旧连接没收完的半行丢掉，
    // 免得拼到新连接的第一行前面
    void followGeneration() {
        const quint64 nGen = m_pTransport->linkGeneration();   // 20261012 ZJH 传输此刻的连接代号
        if (nGen == m_nRxGen) return;                           // 20261012 ZJH 没换
        splitLines();                                           // 20261012 ZJH 旧连接的整行先进队列
        if (!m_rx.isEmpty()) {  // 20261031 ZJH 有旧连接没收完的半行
            // 20261031 ZJH 记一条丢半行的 Warn，带字节数
            QZ_LOGW("Comm", QStringLiteral("文本通道 %1 换了连接：丢掉旧连接没收完的半行（%2 字节）").arg(m_pOwner->m_strName).arg(m_rx.size()));
        }
        m_rx.clear();      // 20261031 ZJH 丢掉旧连接的半行
        m_nRxGen = nGen;   // 20261012 ZJH 之后攒的是新连接的
    }

    // 20261012 ZJH Q9a 评审 A-I3：客户端链路断了——先把缓冲里已经到了的读干净、切出整行（对端「ERR 急停」后关 socket 时这一行不丢），
    // 再关、记日志、排重连（半行丢掉）
    void linkLost(const QString& strWhy) {
        m_pTransport->readLeftover(&m_rx);  // 20261031 ZJH 把传输缓冲里已到的读出来
        splitLines();                       // 20261031 ZJH 切出整行进队列
        onLinkBroken(strWhy);               // 20261031 ZJH 再关、记日志、排重连
    }

    // 20261012 ZJH 把攒着的字节按结束符切成行，进队列
    void splitLines() {
        const bool bCr = m_pOwner->m_opts.eTerminator == TextTerminator::Cr;   // 20261012 ZJH 以 \r 断行
        const char chEnd = bCr ? '\r' : '\n';                                     // 20261012 ZJH 断行字符
        for (;;) {  // 20261031 ZJH 逐个切出整行
            const qsizetype nIdx = m_rx.indexOf(chEnd);   // 20261012 ZJH 下一处断行
            if (nIdx < 0) break;  // 20261031 ZJH 没有结束符了，剩下的是半行
            QByteArray line = m_rx.left(nIdx);            // 20261012 ZJH 这一行
            m_rx.remove(0, nIdx + 1);                     // 20261031 ZJH 从缓冲里移走这一行连同结束符
            if (bCr) line.replace('\n', QByteArray());    // 20261012 ZJH \r 断行时 \n 当空白丢掉
            else if (line.endsWith('\r')) line.chop(1);   // 20261012 ZJH \n 断行时去掉行尾 \r
            if (line.trimmed().isEmpty()) continue;       // 20261012 ZJH 空行不要
            m_pOwner->pushLine(line);                     // 20261031 ZJH 进队列
        }
        // 20261012 ZJH 一直没有结束符：攒太多就丢（对端乱发或结束符配错），记一笔
        if (m_rx.size() > kRxMaxBytes) {
            // 20261031 ZJH 记一条丢弃的 Warn，带字节数
            QZ_LOGW("Comm", QStringLiteral("文本通道 %1 收了 %2 字节还没有结束符：丢掉（检查对端的结束符设置）").arg(m_pOwner->m_strName).arg(m_rx.size()));
            m_rx.clear();  // 20261031 ZJH 丢掉攒着的字节
        }
    }

    // 20261012 ZJH 客户端连一次；不成按退避排下一次
    void tryConnect() {
        QString strErr;   // 20261012 ZJH 连不上的原因
        if (m_pTransport->open(&strErr)) {  // 20261031 ZJH 连一次
            m_nRetry = 0;                   // 20261031 ZJH 连上即清零重连计数
            m_rx.clear();       // 20261031 ZJH 新连接，旧字节作废
            m_bLinked = true;   // 20261012 ZJH 连着（之后见传输没开就是刚断，走断线处理）
            m_pOwner->m_eState.store(LinkState::Connected);  // 20261031 ZJH 已连接
            QZ_LOGI("Comm", QStringLiteral("文本通道 %1 已连接").arg(m_pOwner->m_strName));  // 20261031 ZJH 记一条已连接
            return;             // 20261031 ZJH 连上了
        }
        const int nIdx = std::min(m_nRetry, kBackoffCount - 1);   // 20261012 ZJH 退避表的第几档
        ++m_nRetry;             // 20261031 ZJH 连续失败次数加一，再失败时退避升一档
        // 20261031 ZJH 配了固定间隔就用它，否则按退避表
        const int nDelayMs = m_pOwner->m_opts.nReconnectIntervalMs > 0 ? m_pOwner->m_opts.nReconnectIntervalMs : kBackoffMs[nIdx];
        m_nNextRetryMs = m_clock.elapsed() + nDelayMs;            // 20261031 ZJH 下一次重连的时刻
        m_pOwner->m_eState.store(LinkState::Connecting);          // 20261031 ZJH 状态置为重连中
        // 20261031 ZJH 记一条连不上的 Warn，带原因与下次间隔
        QZ_LOGW("Comm", QStringLiteral("文本通道 %1 连不上（%2），%3 ms 后再试").arg(m_pOwner->m_strName, strErr).arg(nDelayMs));
    }

    // 20261012 ZJH 客户端链路断了：关掉、排重连（第一档）
    void onLinkBroken(const QString& strWhy) {
        QZ_LOGW("Comm", QStringLiteral("文本通道 %1 断开：%2").arg(m_pOwner->m_strName, strWhy));  // 20261031 ZJH 记一条断开的 Warn
        m_pTransport->close();  // 20261031 ZJH 关掉传输
        m_rx.clear();        // 20261031 ZJH 半行丢掉
        m_bLinked = false;   // 20261012 ZJH 断了（之后按退避重连）
        m_nRetry = 0;        // 20261031 ZJH 重连计数从头算
        // 20261031 ZJH 下一次重连在固定间隔或退避第一档之后
        m_nNextRetryMs = m_clock.elapsed() + (m_pOwner->m_opts.nReconnectIntervalMs > 0 ? m_pOwner->m_opts.nReconnectIntervalMs : kBackoffMs[0]);
        m_pOwner->m_eState.store(LinkState::Connecting);  // 20261031 ZJH 状态置为重连中
    }

    TextChannel*                m_pOwner;              // 20261012 ZJH 外面那一半（活得比本对象久：stop 等线程收尾）
    TransportFactory            m_fnMake;              // 20261012 ZJH 传输工厂（onStarted 调一次）
    std::shared_ptr<StartGate>  m_pGate;               // 20261012 ZJH 启动闸
    std::unique_ptr<ITransport> m_pTransport;          // 20261012 ZJH 传输（只在通道线程上碰；随本对象在通道线程上销毁）
    QTimer*                     m_pTimer = nullptr;    // 20261012 ZJH 读循环（归 this）
    QByteArray                  m_rx;                  // 20261012 ZJH 攒着的字节（半行）
    quint64                     m_nRxGen = 0;          // 20261012 ZJH Q9a 评审 A-M3：m_rx 里的字节属于哪一条连接（传输的连接代号）
    bool                        m_bListening = false;  // 20261012 ZJH 服务端在监听
    bool                        m_bLinked = false;     // 20261012 ZJH Q9a 评审 A-I3：客户端连着（见传输没开时分得清「刚断」与「在等重连」）
    int                         m_nRetry = 0;          // 20261012 ZJH 连续重连失败次数
    QElapsedTimer               m_clock;               // 20261012 ZJH 单调时钟（onStarted 起表）
    qint64                      m_nNextRetryMs = 0;    // 20261012 ZJH 下一次重连的时刻（m_clock 的毫秒）
};

// ---------------------------------------------------------------------------
// 20261012 ZJH 外面那一半
// ---------------------------------------------------------------------------

QByteArray TextChannel::terminatorBytes(TextTerminator e) {
    switch (e) {  // 20261031 ZJH 按结束符种类给字节
    case TextTerminator::CrLf: return QByteArrayLiteral("\r\n");  // 20261031 ZJH 回车换行
    case TextTerminator::Cr: return QByteArrayLiteral("\r");      // 20261031 ZJH 只有回车
    case TextTerminator::Lf: return QByteArrayLiteral("\n");      // 20261031 ZJH 只有换行
    }
    return QByteArrayLiteral("\r\n");   // 20261012 ZJH 越界值：按缺省
}

// 20261031 ZJH 「文本通道不读写字」的报错原文，通道与试跑校验件共用
QString TextChannel::wordsRefusedText(const QString& strName) {
    // 20261031 ZJH 拼出原文，带通道名
    return QCoreApplication::translate("TextChannel", "通道 %1 是文本通道（一行一问一答），不读写字").arg(strName);
}

// 20261031 ZJH 构造：记下通道名与传输工厂，选项钳位后保存，不起线程
TextChannel::TextChannel(QString strName, TransportFactory fnMakeTransport, TextChannelOptions opts)
    : m_strName(std::move(strName)), m_fnMakeTransport(std::move(fnMakeTransport)), m_opts(clamped(opts)) {}

// 20261031 ZJH 析构：先停通道线程
TextChannel::~TextChannel() {
    stop();   // 20261012 ZJH 析构自己收尾：Worker 借用着本对象
}

// 20261031 ZJH 起通道线程并等第一拍：置过毒返回假，服务端监听失败或造不出传输时整体回滚返回假
bool TextChannel::start(QString* pErr) {
    QMutexLocker lk(&m_mutexLife);   // 20261012 ZJH 整个启动串行（通道线程从不拿这把锁，持着等第一拍不会死锁）
    if (m_bPoisoned) {               // 20261031 ZJH 上次停机是强杀
        // 20261031 ZJH 报上次强杀、需重启进程
        if (pErr) *pErr = QCoreApplication::translate("TextChannel", "通道 %1 上次停止时工作线程被强制终止（连接可能还占着），需重启进程").arg(m_strName);
        return false;           // 20261031 ZJH 拒绝启动
    }
    if (m_pHost) return true;   // 20261012 ZJH 幂等
    auto pGate = std::make_shared<StartGate>();   // 20261012 ZJH 这一次启动的闸
    auto pWorker = std::make_unique<Worker>(this, m_fnMakeTransport, pGate);  // 20261031 ZJH 造工作对象，与 start 共享启动闸
    Worker* pW = pWorker.get();                   // 20261031 ZJH 裸指针留一份，挂出去后供投递用
    auto pHost = std::make_unique<foundation::WorkerHost>(std::move(pWorker));  // 20261031 ZJH 造线程宿主，工作对象归它所有
    {
        QMutexLocker lq(&m_mutexQueue);   // 20261012 ZJH 新的一轮：上一轮剩下的行作废，开始收
        m_lstQueue.clear();               // 20261031 ZJH 清掉上一轮剩下的行
        m_bClosed = false;                // 20261031 ZJH 开始收行
    }
    if (!pHost->start()) {                // 20261031 ZJH 起线程失败
        {
            QMutexLocker lq(&m_mutexQueue);  // 20261031 ZJH 持队列锁
            m_bClosed = true;                // 20261031 ZJH 标记没在跑
        }
        // 20261031 ZJH 报工作线程启动失败
        if (pErr) *pErr = QCoreApplication::translate("TextChannel", "通道 %1 工作线程启动失败").arg(m_strName);
        return false;   // 20261012 ZJH 没跑起来的宿主随局部变量析构（自己删 worker）
    }
    // 20261012 ZJH 等第一拍（客户端最坏阻塞一个连接时限）；等不到也不算失败，状态稍后才准
    const bool bReady = pGate->ready.tryAcquire(1, m_opts.nConnectTimeoutMs + 500);
    // 20261031 ZJH 等不到第一拍：记 Warn，不算失败
    if (!bReady) QZ_LOGW("Comm", QStringLiteral("文本通道 %1 首次连接尝试未在预期内完成，状态稍后才准").arg(m_strName));
    if (bReady && !pGate->bOk.load()) {  // 20261031 ZJH 第一拍做完了，但结论是失败
        // 20261012 ZJH 服务端监听失败 / 造不出传输：我方配置问题，整体回滚（宿主还没挂出去，别人碰不到）
        if (pErr) *pErr = QCoreApplication::translate("TextChannel", "文本通道 %1 起不来：%2").arg(m_strName, pGate->strErr);
        // 20261031 ZJH 停掉线程，强杀收场就置毒
        if (pHost->stop(m_opts.nStopTimeoutMs) == foundation::StopResult::Terminated) {
            m_bPoisoned = true;  // 20261031 ZJH 置毒：之后的 start 一律拒绝
            // 20261031 ZJH 记一条回滚时强杀的错误日志
            QZ_LOGE("Comm", QStringLiteral("文本通道 %1 回滚时工作线程被强制终止，本通道拒绝再启动，需重启进程").arg(m_strName));
        }
        {
            QMutexLocker lq(&m_mutexQueue);  // 20261031 ZJH 持队列锁
            m_bClosed = true;                // 20261031 ZJH 标记没在跑
        }
        m_condQueue.wakeAll();               // 20261031 ZJH 叫醒正在等行的人
        return false;                        // 20261031 ZJH 启动失败
    }
    m_pWorkerRaw = pW;                       // 20261031 ZJH 挂出工作对象
    m_pHost = std::move(pHost);              // 20261031 ZJH 挂出宿主
    return true;  // 20261031 ZJH 启动成功
}

// 20261031 ZJH 停通道线程：锁内摘下宿主、标记没在跑并叫醒等行的人，锁外等收尾，强杀收场就置毒
void TextChannel::stop() {
    std::unique_ptr<foundation::WorkerHost> pHost;   // 20261012 ZJH 锁里摘下、锁外停（停可能要等）
    {
        QMutexLocker lk(&m_mutexLife);               // 20261031 ZJH 持生命周期锁摘指针
        pHost = std::move(m_pHost);                  // 20261031 ZJH 宿主转到局部变量
        m_pWorkerRaw = nullptr;                      // 20261031 ZJH 不再借用工作对象
    }
    {
        QMutexLocker lq(&m_mutexQueue);   // 20261012 ZJH 在锁里置，等行的人醒来一定看得见（不丢唤醒）
        m_bClosed = true;                 // 20261031 ZJH 标记没在跑
    }
    m_condQueue.wakeAll();   // 20261012 ZJH 叫醒正在等行的人
    if (!pHost) return;      // 20261031 ZJH 没在跑，无事可做
    // 20261031 ZJH 等通道线程收尾，强杀收场就置毒
    if (pHost->stop(m_opts.nStopTimeoutMs) == foundation::StopResult::Terminated) {
        QMutexLocker lk(&m_mutexLife);  // 20261031 ZJH 持锁改置毒标记
        m_bPoisoned = true;   // 20261012 ZJH 被杀的线程可能还占着 socket：拒绝再启动（同主站）
        // 20261031 ZJH 记一条强杀的错误日志
        QZ_LOGE("Comm", QStringLiteral("文本通道 %1 停止时工作线程被强制终止：连接可能还占着，本通道拒绝再启动，需重启进程").arg(m_strName));
    }
    pHost.reset();            // 20261031 ZJH 销毁宿主
    m_eState.store(LinkState::Offline);  // 20261031 ZJH 状态置离线
}

// 20261031 ZJH 通道线程是否在跑
bool TextChannel::isRunning() const {
    QMutexLocker lk(&m_mutexLife);  // 20261031 ZJH 持生命周期锁读指针
    return m_pHost && m_pHost->isRunning();  // 20261031 ZJH 有宿主且线程在跑
}

// 20261031 ZJH 把一件事投到通道线程并等它做完：超时先抢弃置，抢到报没发出，抢不到接着等
bool TextChannel::runOnWorker(const std::function<bool(Worker*, QString*)>& fn, int nWaitMs, QString* pErr) {
    auto pJob = std::make_shared<Job>();   // 20261012 ZJH 两边都活着
    {
        QMutexLocker lk(&m_mutexLife);     // 20261031 ZJH 持生命周期锁读指针并投递
        if (!m_pHost || !m_pWorkerRaw) {   // 20261031 ZJH 通道没在跑
            // 20261031 ZJH 报通道未运行
            if (pErr) *pErr = QCoreApplication::translate("TextChannel", "通道 %1 未运行").arg(m_strName);
            return false;            // 20261031 ZJH 投不出去
        }
        Worker* pW = m_pWorkerRaw;   // 20261012 ZJH 投递的仿函数一定在 worker 的 deleteLater 之前处理（WorkerHost 的收尾顺序保证）
        // 20261031 ZJH 投递：在通道线程上跑这件事
        if (!m_pHost->invoke([pW, pJob, fn] { pW->run(pJob, fn); })) {
            // 20261031 ZJH 报通道未运行或正在停止
            if (pErr) *pErr = QCoreApplication::translate("TextChannel", "通道 %1 未运行或正在停止").arg(m_strName);
            return false;            // 20261031 ZJH 投不出去
        }
    }
    if (!pJob->done.tryAcquire(1, nWaitMs + kCallerSlackMs)) {  // 20261031 ZJH 限时等做完，多等一截余量
        int nExpected = 0;   // 20261012 ZJH 只从「等着」抢
        if (pJob->nState.compare_exchange_strong(nExpected, 2)) {  // 20261031 ZJH 抢弃置，只从等着抢
            // 20261012 ZJH 抢到弃置：通道线程还没轮到它，以后也不会做——明确没发出去
            if (pErr) *pErr = QCoreApplication::translate("TextChannel", "通道 %1 的通道线程 %2 ms 内没轮到这一笔（没发出去）").arg(m_strName).arg(nWaitMs + kCallerSlackMs);
            return false;  // 20261031 ZJH 没发出去
        }
        // 20261012 ZJH 通道线程已经在做：等它做完拿真结论（写一行有自己的时限，等得到；再等不到只能是线程被杀）
        if (!pJob->done.tryAcquire(1, kWriteTimeoutMs * 2)) {
            // 20261031 ZJH 报通道线程卡住，这一笔可能已发出
            if (pErr) *pErr = QCoreApplication::translate("TextChannel", "通道 %1 的通道线程卡住了（这一笔可能已经发出）").arg(m_strName);
            return false;  // 20261031 ZJH 等不到结论
        }
    }
    if (!pJob->bOk && pErr) *pErr = pJob->strErr;  // 20261031 ZJH 失败时交出通道线程写的原因
    return pJob->bOk;  // 20261031 ZJH 返回这件事的成败
}

// 20261031 ZJH 通道线程收到一行：进队列，满了丢最旧并记日志，再叫醒等行的人
void TextChannel::pushLine(const QByteArray& line) {
    {
        QMutexLocker lk(&m_mutexQueue);                // 20261031 ZJH 持队列锁
        if (m_lstQueue.size() >= m_opts.nQueueMax) {   // 20261012 ZJH 满了丢最旧（没人取：对端只管发）
            m_lstQueue.removeFirst();            // 20261031 ZJH 丢掉最旧的一行
            const int nDropped = ++m_nDropped;   // 20261012 ZJH 丢掉的累计
            if (nDropped == 1 || nDropped % 100 == 0) {  // 20261031 ZJH 第一次丢与每满 100 行记一次，免得刷屏
                // 20261031 ZJH 记一条队列满的 Warn，带上限与累计丢弃行数
                QZ_LOGW("Comm", QStringLiteral("文本通道 %1 的收到队列满了（%2 行），丢掉最旧的（累计 %3 行）").arg(m_strName).arg(m_opts.nQueueMax).arg(nDropped));
            }
        }
        m_lstQueue << line;  // 20261031 ZJH 新行排到队尾
    }
    m_condQueue.wakeAll();   // 20261031 ZJH 叫醒等行的人
}

// 20261031 ZJH 不读写字：恒返回假并说明原因
bool TextChannel::readWords(int, int, QVector<quint16>*, QString* pErr, CommErrorKind* pKind) {
    if (pErr) *pErr = wordsRefusedText(m_strName);  // 20261031 ZJH 文本通道不读写字
    if (pKind) *pKind = CommErrorKind::Encode;   // 20261012 ZJH 与「编不出报文」同类：配置问题，不是链路问题
    return false;  // 20261031 ZJH 不支持
}

// 20261031 ZJH 不读写字：恒返回假并说明原因
bool TextChannel::writeWords(int, const QVector<quint16>&, QString* pErr, CommErrorKind* pKind) {
    if (pErr) *pErr = wordsRefusedText(m_strName);  // 20261031 ZJH 文本通道不读写字
    if (pKind) *pKind = CommErrorKind::Encode;      // 20261031 ZJH 归请求不合法
    return false;  // 20261031 ZJH 不支持
}

// 20261031 ZJH 原样发字节，不加结束符，空载荷直接成功
bool TextChannel::sendBytes(const QByteArray& data, QString* pErr) {
    if (data.isEmpty()) return true;   // 20261012 ZJH 空载荷：直接成功、一个字节都不发（主站同）
    return runOnWorker([data](Worker* pW, QString* pE) { return pW->writeRaw(data, pE); }, kWriteTimeoutMs, pErr);   // 20261012 ZJH 原样发
}

// 20261031 ZJH 发一行：自动加结束符，不等应答
bool TextChannel::sendLine(const QByteArray& line, QString* pErr) {
    const QByteArray data = line + terminatorBytes(m_opts.eTerminator);   // 20261012 ZJH 加结束符
    // 20261031 ZJH 在通道线程上写出
    return runOnWorker([data](Worker* pW, QString* pE) { return pW->writeRaw(data, pE); }, kWriteTimeoutMs, pErr);
}

// 20261031 ZJH 一问一答：在通道线程上丢旧并写一行，再等队列里的下一行，超时置 pbTimeout
bool TextChannel::request(const QByteArray& line, QByteArray* pReply, int nTimeoutMs, QString* pErr, bool* pbTimeout) {
    if (pbTimeout) *pbTimeout = false;                  // 20261031 ZJH 先按没超时填
    const int nMs = std::clamp(nTimeoutMs, 50, 2000);   // 20261012 ZJH 单次时限（同主站钳到 2 s 内）
    const QByteArray data = line + terminatorBytes(m_opts.eTerminator);   // 20261012 ZJH 加结束符
    // 20261012 ZJH 在通道线程上一步做完「丢旧 → 写」：读循环插不进来，写之前已经到的陈旧行不会被当成这一笔的应答
    if (!runOnWorker([data](Worker* pW, QString* pE) {
            pW->discardAll();  // 20261031 ZJH 丢掉还没读的输入、半行与队列里的行
            return pW->writeRaw(data, pE);  // 20261031 ZJH 再写这一行
        }, kWriteTimeoutMs, pErr)) {        // 20261031 ZJH 投递与写共用写一行的时限
        return false;   // 20261012 ZJH 没发出去（或发的时候出错）：不是超时
    }
    // 20261012 ZJH Q9a 评审 A-M1：应答时限从写完算——原来从投递之前算，写得慢（对端接收窗口满）时一行都没等就报超时，而这一行其实已经发出去了
    if (takeLine(pReply, nMs)) return true;
    // 20261012 ZJH Q9a 评审 B-A7：分清「等应答时通道停了」与真超时（停了不算超时；这一行已经发出）
    bool bClosed = false;   // 20261012 ZJH 是不是停了
    {
        QMutexLocker lk(&m_mutexQueue);  // 20261031 ZJH 持队列锁读停没停
        bClosed = m_bClosed;             // 20261031 ZJH 记下是不是停了
    }
    if (bClosed) {                       // 20261031 ZJH 等应答时停了
        // 20261031 ZJH 报等应答时停了，这一行已经发出
        if (pErr) *pErr = QCoreApplication::translate("TextChannel", "通道 %1 在等应答时停了（这一行已经发出）").arg(m_strName);
        return false;                    // 20261031 ZJH 不算超时
    }
    if (pbTimeout) *pbTimeout = true;    // 20261031 ZJH 真超时
    // 20261012 ZJH Q9a 评审 B-M6：「不重发」由上层（机械手驱动）说一次，这里只说超时
    if (pErr) *pErr = QCoreApplication::translate("TextChannel", "通道 %1 等应答超时（%2 ms）").arg(m_strName).arg(nMs);
    return false;                        // 20261031 ZJH 超时
}

// 20261031 ZJH 取一行对端来的：最多等 nWaitMs，没在跑立刻返回，有行就取最早的
bool TextChannel::takeLine(QByteArray* pLine, int nWaitMs) {
    QMutexLocker lk(&m_mutexQueue);                  // 20261031 ZJH 持队列锁，等待时让出
    QDeadlineTimer deadline(std::max(0, nWaitMs));   // 20261012 ZJH 截止
    while (m_lstQueue.isEmpty() && !m_bClosed) {                 // 20261031 ZJH 队列空且还在跑就等
        if (!m_condQueue.wait(&m_mutexQueue, deadline)) break;   // 20261012 ZJH 到点了
    }
    if (m_lstQueue.isEmpty()) return false;           // 20261031 ZJH 到点了或停了，仍没有行
    const QByteArray line = m_lstQueue.takeFirst();   // 20261012 ZJH 最早的一行
    if (pLine) *pLine = line;  // 20261031 ZJH 交出这一行
    return true;               // 20261031 ZJH 取到了
}

// 20261031 ZJH 丢掉队列里的全部行
void TextChannel::discardLines() {
    QMutexLocker lk(&m_mutexQueue);  // 20261031 ZJH 持队列锁
    m_lstQueue.clear();   // 20261012 ZJH 全丢
}

// 20261031 ZJH 队列里有几行
int TextChannel::queuedLines() const {
    QMutexLocker lk(&m_mutexQueue);  // 20261031 ZJH 持队列锁
    return static_cast<int>(m_lstQueue.size());  // 20261031 ZJH 返回行数
}

}   // namespace quartz::comm
