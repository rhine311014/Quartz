// 20260913 ZJH M4-P3 Task11：Modbus 从站通道实现
#include "SlaveChannel.h"
#include "Logger.h"
#include "协议/ModbusTcp.h"
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

namespace {

void appendBe16(QByteArray* p, quint16 v) {
    p->append(static_cast<char>((v >> 8) & 0xFF));
    p->append(static_cast<char>(v & 0xFF));
}
quint16 readBe16(const QByteArray& b, int nAt) {
    return static_cast<quint16>((static_cast<quint8>(b[nAt]) << 8) | static_cast<quint8>(b[nAt + 1]));
}

// 20261029 ZJH 审核 A4-5：Modbus 规范的单次数量上限。FC03 读保持寄存器 1–125（应答字节计数 2×125=250 正好一个字节放得下）；
// FC16 写多个寄存器 1–123（请求帧受 PDU 最大 253 字节所限）。超出一律回异常码 3（非法数据值）
constexpr int kMaxReadRegs  = 125;   // 20261029 ZJH FC03 一次最多读几个字
constexpr int kMaxWriteRegs = 123;   // 20261029 ZJH FC16 一次最多写几个字

}   // namespace

// ---------------------------------------------------------------------------
// 活在通道线程里的那一半：监听、收请求、从映像取数应答。纯事件驱动，绝不阻塞
// ---------------------------------------------------------------------------
class SlaveChannel::Worker final : public foundation::WorkerBase {
public:
    Worker(QString strName, SlaveChannelOptions opts, RegisterImage* pImage,
           std::atomic<LinkState>* pState, std::atomic<quint16>* pBoundPort,
           std::atomic_bool* pListenOk, QString* pListenErr,
           CommMonitor* pMonitor, QSemaphore* pReady)
        : foundation::WorkerBase(strName)
        , m_strName(std::move(strName))
        , m_opts(opts)
        , m_pImage(pImage)
        , m_pState(pState)
        , m_pBoundPort(pBoundPort)
        , m_pListenOk(pListenOk)
        , m_pListenErr(pListenErr)
        , m_pMonitor(pMonitor)
        , m_pReady(pReady) {}

    void onStarted() override;
    void onStopping() override;

private:
    void onNewConnection();
    void onData();
    QByteArray handle(const QByteArray& req);

    const QString           m_strName;
    SlaveChannelOptions     m_opts;
    RegisterImage*          m_pImage;
    std::atomic<LinkState>* m_pState;
    std::atomic<quint16>*   m_pBoundPort;
    std::atomic_bool*       m_pListenOk;
    QString*                m_pListenErr;
    CommMonitor*            m_pMonitor;
    QSemaphore*             m_pReady;
    QTcpServer*             m_pServer = nullptr;   // 归 this 所有（QObject 父子）
    QTcpSocket*             m_pSock = nullptr;     // 归 m_pServer 所有
    QByteArray              m_rx;
};

void SlaveChannel::Worker::onStarted() {
    // 20260913 ZJH 服务端必须在**工作线程**里创建，线程亲和才对得上
    m_pServer = new QTcpServer(this);
    // 20260913 ZJH 监听 Any 而不是 LocalHost：生产上 PLC 从别的网段连进来。
    // 用例连 127.0.0.1 同样能命中，所以这个选择不牺牲可测性
    if (!m_pServer->listen(QHostAddress::Any, m_opts.nPort)) {
        *m_pListenErr = m_pServer->errorString();
        m_pListenOk->store(false, std::memory_order_relaxed);
        QZ_LOGE("Comm", QStringLiteral("从站通道 %1 监听端口 %2 失败：%3")
                            .arg(m_strName).arg(m_opts.nPort).arg(*m_pListenErr));
        m_pReady->release();
        return;
    }
    m_pBoundPort->store(m_pServer->serverPort(), std::memory_order_relaxed);
    m_pListenOk->store(true, std::memory_order_relaxed);
    // 20260913 ZJH 监听着但没人连 = Offline。「在监听」不等于「能收发」
    m_pState->store(LinkState::Offline, std::memory_order_relaxed);
    QObject::connect(m_pServer, &QTcpServer::newConnection, this, [this] { onNewConnection(); });
    QZ_LOGI("Comm", QStringLiteral("从站通道 %1 监听端口 %2，寄存器 %3 个")
                        .arg(m_strName).arg(m_pServer->serverPort()).arg(m_pImage->size()));
    m_pReady->release();
}

void SlaveChannel::Worker::onStopping() {
    if (m_pSock) { m_pSock->abort(); m_pSock = nullptr; }
    if (m_pServer) m_pServer->close();
    m_pState->store(LinkState::Offline, std::memory_order_relaxed);
}

void SlaveChannel::Worker::onNewConnection() {
    while (m_pServer->hasPendingConnections()) {
        QTcpSocket* pNew = m_pServer->nextPendingConnection();
        if (!pNew) break;
        if (m_pSock) {
            // 20260913 ZJH 单活动连接、新踢旧，与 TcpServerTransport 同款语义（架构设计 §7.2 明文）
            QZ_LOGW("Comm", QStringLiteral("从站通道 %1：新连接顶掉旧连接").arg(m_strName));
            // 20261029 ZJH 审核 S6：先取局部量再动它。abort() 对已连上的 socket 会**同步**发 disconnected，
            // 原来接在上面的回调当场把 m_pSock 置空，随后对空指针 deleteLater → 通道线程访问违例、整个进程退出
            QTcpSocket* pOld = m_pSock;   // 20261029 ZJH 被顶掉的旧连接
            m_pSock = nullptr;            // 20261029 ZJH 当前连接先摘掉，下面马上换成新的
            pOld->disconnect(this);       // 20261029 ZJH 断开旧连接上接到本 Worker 的回调：它的断开不许改通道状态、不许再收数据
            pOld->abort();                // 20261029 ZJH 立即关掉旧连接（不等发送缓冲排空）
            pOld->deleteLater();          // 20261029 ZJH 回到事件循环再删：此刻可能还在它自己的信号栈里
        }
        m_pSock = pNew;                   // 20261029 ZJH 新连接成为当前连接
        m_rx.clear();                     // 20261029 ZJH 旧连接没收完的半帧作废
        m_pState->store(LinkState::Connected, std::memory_order_relaxed);
        // 20261029 ZJH 审核 S6：回调的上下文对象由 socket 改成本 Worker（同一线程，仍是直连）——
        // 这样踢旧时 pOld->disconnect(this) 能一把断干净；socket 析构时 Qt 也会自动断开它发出的连接
        QObject::connect(pNew, &QTcpSocket::readyRead, this, [this] { onData(); });   // 20261029 ZJH 有数据到：按当前连接收帧应答
        QObject::connect(pNew, &QTcpSocket::disconnected, this, [this, pNew] {   // 20261029 ZJH 这条连接断开：捕获它自己，不读 m_pSock 当身份
            // 20261029 ZJH 只有断开的正是当前连接时才改状态：别的连接（已被顶掉的）断开与通道状态无关
            if (m_pSock == pNew) {
                m_pState->store(LinkState::Offline, std::memory_order_relaxed);   // 20261029 ZJH 没人连了 = 离线
                m_pSock = nullptr;                                                // 20261029 ZJH 当前没有连接
                m_rx.clear();                                                     // 20261029 ZJH 半帧作废
            }
            // 20261029 ZJH 审核 S6：断开的连接交给事件循环删掉。原来只置空不删，对每次轮询都重连的 HMI / PLC，
            // 连接对象挂在 m_pServer 名下直到通道停，7×24 下逐条累积
            pNew->deleteLater();   // 20261029 ZJH 断开的连接一律删（顶掉的那条在踢旧处已删，这里不会再来）
        });
    }
}

void SlaveChannel::Worker::onData() {
    if (!m_pSock) return;
    m_rx += m_pSock->readAll();
    QByteArray outAll;
    while (true) {
        // 20260913 ZJH 请求方向的分帧规则与应答方向相同（MBAP 长度字段），
        // 复用 Modbus 的算法而不另写一份
        if (m_rx.size() < 6) break;
        const int nTotal = 6 + readBe16(m_rx, 4);
        if (m_rx.size() < nTotal) break;
        const QByteArray req = m_rx.left(nTotal);
        m_rx.remove(0, nTotal);
        m_pMonitor->record(CommExchangeLog{0, m_strName, false, req, 0, true, QString()});
        const QByteArray resp = handle(req);
        if (!resp.isEmpty()) {
            outAll += resp;
            m_pMonitor->record(CommExchangeLog{0, m_strName, true, resp, 0, true, QString()});
        }
    }
    if (!outAll.isEmpty() && m_pSock) {
        m_pSock->write(outAll);
        m_pSock->flush();
    }
}

QByteArray SlaveChannel::Worker::handle(const QByteArray& req) {
    quint16 nTrans = 0;
    quint8  nUnit = 0;
    QByteArray pdu;
    QString strErr;
    if (!ModbusTcp::parseMbap(req, &nTrans, &nUnit, &pdu, &strErr) || pdu.isEmpty()) return QByteArray();

    const quint8 nFc = static_cast<quint8>(pdu[0]);
    auto exception = [&](quint8 nCode) {
        QByteArray p;
        p.append(static_cast<char>(nFc | 0x80));
        p.append(static_cast<char>(nCode));
        return ModbusTcp::buildMbap(nTrans, nUnit, p);
    };

    // 20260913 ZJH 单元号不符按「非法数据地址」回。不静默丢弃：对方会一直等到超时，
    // 而超时的原因是「你问错了单元」——回一个异常码远比让他猜有用
    if (nUnit != m_opts.nUnitId) return exception(2);

    if (nFc == 0x03 && pdu.size() >= 5) {
        const int nAddr = readBe16(pdu, 1);
        const int nQty  = readBe16(pdu, 3);
        // 20261029 ZJH 审核 A4-5：数量必须在规范的 1–125 内，否则回异常码 3（非法数据值）。
        // 超过 125 时应答的字节计数（2×数量）一个字节装不下，原来被截断成畸形帧，主站按字节数解就错位
        if (nQty < 1 || nQty > kMaxReadRegs) return exception(3);   // 20261029 ZJH 数量不在 1–125：非法数据值
        QVector<quint16> vals;
        if (!m_pImage->read(nAddr, nQty, &vals, &strErr)) return exception(2);
        QByteArray p;
        p.append(static_cast<char>(0x03));
        p.append(static_cast<char>(nQty * 2));
        for (quint16 w : vals) appendBe16(&p, w);
        return ModbusTcp::buildMbap(nTrans, nUnit, p);
    }
    if (nFc == 0x06 && pdu.size() >= 5) {
        const int     nAddr = readBe16(pdu, 1);
        const quint16 nVal  = readBe16(pdu, 3);
        if (!m_pImage->write(nAddr, {nVal}, &strErr)) return exception(2);
        return ModbusTcp::buildMbap(nTrans, nUnit, pdu);          // FC06 原样回显
    }
    if (nFc == 0x10 && pdu.size() >= 6) {
        const int nAddr = readBe16(pdu, 1);
        const int nQty  = readBe16(pdu, 3);
        if (nQty <= 0 || pdu.size() < 6 + nQty * 2) return exception(3);   // 非法数据值
        // 20261029 ZJH 审核 A4-5：数量超过规范上限 123，或字节计数（pdu[5]）不等于 2×数量，都是非法数据值——
        // 原来只看数据够不够长，字节计数写错的畸形帧照样落进映像
        if (nQty > kMaxWriteRegs || static_cast<quint8>(pdu[5]) != nQty * 2) return exception(3);   // 20261029 ZJH 超 123 或字节计数不符：非法数据值
        QVector<quint16> vals;
        vals.reserve(nQty);
        for (int i = 0; i < nQty; ++i) vals.append(readBe16(pdu, 6 + i * 2));
        if (!m_pImage->write(nAddr, vals, &strErr)) return exception(2);
        QByteArray p;
        p.append(static_cast<char>(0x10));
        appendBe16(&p, static_cast<quint16>(nAddr));
        appendBe16(&p, static_cast<quint16>(nQty));
        return ModbusTcp::buildMbap(nTrans, nUnit, p);
    }
    return exception(1);   // 非法功能码
}

// ---------------------------------------------------------------------------
SlaveChannel::SlaveChannel(QString strName, SlaveChannelOptions opts)
    : m_strName(std::move(strName))
    , m_opts(opts)
    , m_image(opts.nRegisterSize)
    , m_monitor(opts.nMonitorCapacity) {}

SlaveChannel::~SlaveChannel() { stop(); }

bool SlaveChannel::start(QString* pErr) {
    if (m_pHost && m_pHost->isRunning()) return true;   // 幂等
    auto pWorker = std::make_unique<Worker>(m_strName, m_opts, &m_image, &m_state, &m_nBoundPort,
                                            &m_bListenOk, &m_strListenErr, &m_monitor, &m_readySem);
    m_pHost = std::make_unique<foundation::WorkerHost>(std::move(pWorker));
    if (!m_pHost->start()) {
        if (pErr) *pErr = QCoreApplication::translate("SlaveChannel", "从站通道 %1 工作线程启动失败").arg(m_strName);
        m_pHost.reset();
        return false;
    }
    // 20260913 ZJH 等 onStarted 把 listen 做完。与主站不同，这里的失败**要报出去**：
    // 端口占用是我方的配置问题，不是「对方还没上电」，装配层必须看得见
    if (!m_readySem.tryAcquire(1, 3000)) {
        if (pErr) *pErr = QCoreApplication::translate("SlaveChannel", "从站通道 %1 监听未在 3 秒内就绪").arg(m_strName);
        stop();
        return false;
    }
    if (!m_bListenOk.load(std::memory_order_relaxed)) {
        if (pErr) {
            *pErr = QCoreApplication::translate("SlaveChannel", "从站通道 %1 监听端口 %2 失败：%3")
                        .arg(m_strName).arg(m_opts.nPort).arg(m_strListenErr);
        }
        stop();
        return false;
    }
    return true;
}

void SlaveChannel::stop() {
    if (!m_pHost) return;
    m_pHost->stop();
    m_pHost.reset();
    m_state.store(LinkState::Offline, std::memory_order_relaxed);
    m_nBoundPort.store(0, std::memory_order_relaxed);
    m_bListenOk.store(false, std::memory_order_relaxed);
}

bool SlaveChannel::isRunning() const {
    return m_pHost && m_pHost->isRunning();
}

bool SlaveChannel::readWords(int nAddr, int nCount, QVector<quint16>* pOut, QString* pErr, CommErrorKind* pKind) {
    // 20260913 ZJH **在调用者线程直接读映像**，不投递、不等待。这是从站形态的全部价值所在：
    // 视觉线程一次都不阻塞
    const bool bOk = m_image.read(nAddr, nCount, pOut, pErr);   // 20261005 ZJH 映像读：越界 / 数量不对返回假
    // 20261005 ZJH BV 复刻 P1-2：从站的失败只可能是请求本身不合法（不进网络、没有链路与 PLC 拒绝可言）→ Encode
    if (pKind) *pKind = bOk ? CommErrorKind::None : CommErrorKind::Encode;
    return bOk;   // 20261005 ZJH 成败原样交回
}

bool SlaveChannel::writeWords(int nAddr, const QVector<quint16>& words, QString* pErr, CommErrorKind* pKind) {
    if (pKind) *pKind = CommErrorKind::None;   // 20261005 ZJH 先按成功填，失败分支再改
    if (words.isEmpty()) return true;          // 20260913 ZJH 写零个字不算错
    const bool bOk = m_image.write(nAddr, words, pErr);   // 20261005 ZJH 映像写：越界返回假
    if (!bOk && pKind) *pKind = CommErrorKind::Encode;     // 20261005 ZJH 越界即请求不合法 → Encode
    return bOk;   // 20261005 ZJH 成败原样交回
}

bool SlaveChannel::sendBytes(const QByteArray&, QString* pErr) {
    // 20260913 ZJH 从站是被动应答的角色，没有「主动发一条报文」这个语义。
    // 与其悄悄成功不如明说，否则配错通道类型的人会一直等不到报文却看不到任何错
    if (pErr) *pErr = QCoreApplication::translate("SlaveChannel", "从站通道 %1 不发字节：从站只应答主站的请求").arg(m_strName);
    return false;
}

}   // namespace quartz::comm
