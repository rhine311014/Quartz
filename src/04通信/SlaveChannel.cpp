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

// 20261031 ZJH 按大端追加一个 16 位字
void appendBe16(QByteArray* p, quint16 v) {
    p->append(static_cast<char>((v >> 8) & 0xFF));  // 20261031 ZJH 先写高字节
    p->append(static_cast<char>(v & 0xFF));         // 20261031 ZJH 再写低字节
}
// 20261031 ZJH 从 nAt 起按大端读出一个 16 位字，调用方保证两个字节都在
quint16 readBe16(const QByteArray& b, int nAt) {
    // 20261031 ZJH 高字节左移 8 位与低字节拼合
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
    // 20261031 ZJH 构造：接过选项，以及指向映像、状态、端口、监听结果、流水与就绪信号量的指针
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

    void onStarted() override;  // 20261031 ZJH 通道线程起来后：开始监听，成败都放行 start
    void onStopping() override;  // 20261031 ZJH 通道线程收尾前：断开连接、关监听

private:
    void onNewConnection();      // 20261031 ZJH 有新连接：顶掉旧的，接上收数与断开回调
    void onData();               // 20261031 ZJH 当前连接有数据：按 MBAP 分帧，逐帧应答
    QByteArray handle(const QByteArray& req);  // 20261031 ZJH 处理一帧请求，返回应答帧，不应答时返回空

    const QString           m_strName;         // 20261031 ZJH 通道名
    SlaveChannelOptions     m_opts;            // 20261031 ZJH 从站选项
    RegisterImage*          m_pImage;          // 20261031 ZJH 指向通道本体的映像
    std::atomic<LinkState>* m_pState;          // 20261031 ZJH 指向通道本体的链路状态
    std::atomic<quint16>*   m_pBoundPort;      // 20261031 ZJH 指向通道本体的监听端口
    std::atomic_bool*       m_pListenOk;       // 20261031 ZJH 指向通道本体的监听结果
    QString*                m_pListenErr;      // 20261031 ZJH 指向通道本体的监听失败原因
    CommMonitor*            m_pMonitor;        // 20261031 ZJH 指向通道本体的收发流水
    QSemaphore*             m_pReady;              // 20261031 ZJH 指向通道本体的就绪信号量，onStarted 跑完放行
    QTcpServer*             m_pServer = nullptr;   // 归 this 所有（QObject 父子）
    QTcpSocket*             m_pSock = nullptr;     // 归 m_pServer 所有
    QByteArray              m_rx;                  // 20261031 ZJH 当前连接的累积缓冲
};

// 20261031 ZJH 通道线程起来后：建监听对象并开始监听，记下端口与成败，最后放行 start
void SlaveChannel::Worker::onStarted() {
    // 20260913 ZJH 服务端必须在**工作线程**里创建，线程亲和才对得上
    m_pServer = new QTcpServer(this);
    // 20260913 ZJH 监听 Any 而不是 LocalHost：生产上 PLC 从别的网段连进来。
    // 用例连 127.0.0.1 同样能命中，所以这个选择不牺牲可测性
    if (!m_pServer->listen(QHostAddress::Any, m_opts.nPort)) {
        *m_pListenErr = m_pServer->errorString();  // 20261031 ZJH 记下监听失败的原因
        m_pListenOk->store(false, std::memory_order_relaxed);  // 20261031 ZJH 标记监听失败
        // 20261031 ZJH 记一条监听失败的错误日志
        QZ_LOGE("Comm", QStringLiteral("从站通道 %1 监听端口 %2 失败：%3")
                            .arg(m_strName).arg(m_opts.nPort).arg(*m_pListenErr));
        m_pReady->release();  // 20261031 ZJH 放行 start，让它读到失败
        return;               // 20261031 ZJH 监听失败，到此为止
    }
    m_pBoundPort->store(m_pServer->serverPort(), std::memory_order_relaxed);  // 20261031 ZJH 记下实际监听的端口
    m_pListenOk->store(true, std::memory_order_relaxed);                      // 20261031 ZJH 标记监听成功
    // 20260913 ZJH 监听着但没人连 = Offline。「在监听」不等于「能收发」
    m_pState->store(LinkState::Offline, std::memory_order_relaxed);
    // 20261031 ZJH 有新连接进来时在通道线程上处理
    QObject::connect(m_pServer, &QTcpServer::newConnection, this, [this] { onNewConnection(); });
    // 20261031 ZJH 记一条开始监听的日志，带端口与寄存器字数
    QZ_LOGI("Comm", QStringLiteral("从站通道 %1 监听端口 %2，寄存器 %3 个")
                        .arg(m_strName).arg(m_pServer->serverPort()).arg(m_pImage->size()));
    m_pReady->release();  // 20261031 ZJH 放行 start
}

// 20261031 ZJH 通道线程收尾前：断开当前连接、关监听、状态置离线
void SlaveChannel::Worker::onStopping() {
    if (m_pSock) { m_pSock->abort(); m_pSock = nullptr; }  // 20261031 ZJH 有连接就立即断开并摘掉
    if (m_pServer) m_pServer->close();                     // 20261031 ZJH 关掉监听
    m_pState->store(LinkState::Offline, std::memory_order_relaxed);  // 20261031 ZJH 状态置离线
}

// 20261031 ZJH 收下排队的新连接：只留最后一个，顶掉旧的，并接上收数与断开回调
void SlaveChannel::Worker::onNewConnection() {
    while (m_pServer->hasPendingConnections()) {  // 20261031 ZJH 把排队的新连接逐个收下
        QTcpSocket* pNew = m_pServer->nextPendingConnection();  // 20261031 ZJH 取出一条排队的连接
        if (!pNew) break;  // 20261031 ZJH 取不到就不再收
        if (m_pSock) {     // 20261031 ZJH 已有当前连接，先把它顶掉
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
        m_pState->store(LinkState::Connected, std::memory_order_relaxed);             // 20261031 ZJH 有主站连着 = 已连接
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

// 20261031 ZJH 当前连接有数据：追加进缓冲，按 MBAP 长度逐帧切出并应答，最后一次写回
void SlaveChannel::Worker::onData() {
    if (!m_pSock) return;  // 20261031 ZJH 连接已摘掉，不收
    m_rx += m_pSock->readAll();  // 20261031 ZJH 追加不清空：分帧靠累积
    QByteArray outAll;           // 20261031 ZJH 本轮所有应答拼在一起，最后一次写出
    while (true) {               // 20261031 ZJH 缓冲里还有完整的帧就继续切
        // 20260913 ZJH 请求方向的分帧规则与应答方向相同（MBAP 长度字段），
        // 复用 Modbus 的算法而不另写一份
        if (m_rx.size() < 6) break;
        const int nTotal = 6 + readBe16(m_rx, 4);  // 20261031 ZJH 本帧总长 = 6 + 长度字段
        if (m_rx.size() < nTotal) break;           // 20261031 ZJH 不够一帧，等下一批数据
        const QByteArray req = m_rx.left(nTotal);  // 20261031 ZJH 切出一帧请求
        m_rx.remove(0, nTotal);                    // 20261031 ZJH 从缓冲里移走这一帧
        m_pMonitor->record(CommExchangeLog{0, m_strName, false, req, 0, true, QString()});  // 20261031 ZJH 记一条收方向流水
        const QByteArray resp = handle(req);       // 20261031 ZJH 按映像处理，得到应答帧
        if (!resp.isEmpty()) {                     // 20261031 ZJH 有应答才回
            outAll += resp;                        // 20261031 ZJH 拼进本轮应答
            m_pMonitor->record(CommExchangeLog{0, m_strName, true, resp, 0, true, QString()});  // 20261031 ZJH 记一条发方向流水
        }
    }
    if (!outAll.isEmpty() && m_pSock) {  // 20261031 ZJH 有应答且连接还在
        m_pSock->write(outAll);          // 20261031 ZJH 一次写出本轮全部应答
        m_pSock->flush();                // 20261031 ZJH 不阻塞地尽量推给系统发出
    }
}

// 20261031 ZJH 处理一帧请求：认 FC03 / FC06 / FC16，单元号不符、数量不对或越界回异常码，MBAP 拆不开就不回
QByteArray SlaveChannel::Worker::handle(const QByteArray& req) {
    quint16 nTrans = 0;  // 20261031 ZJH 请求的事务号，应答原样带回
    quint8  nUnit = 0;   // 20261031 ZJH 请求的单元号
    QByteArray pdu;      // 20261031 ZJH 拆出的 PDU
    QString strErr;      // 20261031 ZJH 拆头与读写映像的失败原因，只在内部用
    // 20261031 ZJH MBAP 拆不开或没有 PDU：不应答
    if (!ModbusTcp::parseMbap(req, &nTrans, &nUnit, &pdu, &strErr) || pdu.isEmpty()) return QByteArray();

    const quint8 nFc = static_cast<quint8>(pdu[0]);  // 20261031 ZJH PDU 第 0 字节是功能码
    auto exception = [&](quint8 nCode) {             // 20261031 ZJH 拼异常应答：功能码最高位置 1，后跟异常码
        QByteArray p;  // 20261031 ZJH 异常应答的 PDU
        p.append(static_cast<char>(nFc | 0x80));     // 20261031 ZJH 功能码最高位置 1
        p.append(static_cast<char>(nCode));          // 20261031 ZJH 异常码
        return ModbusTcp::buildMbap(nTrans, nUnit, p);  // 20261031 ZJH 套上原事务号与单元号
    };

    // 20260913 ZJH 单元号不符按「非法数据地址」回。不静默丢弃：对方会一直等到超时，
    // 而超时的原因是「你问错了单元」——回一个异常码远比让他猜有用
    if (nUnit != m_opts.nUnitId) return exception(2);

    if (nFc == 0x03 && pdu.size() >= 5) {  // 20261031 ZJH FC03 读保持寄存器，PDU 至少 5 字节
        const int nAddr = readBe16(pdu, 1);  // 20261031 ZJH 起始地址
        const int nQty  = readBe16(pdu, 3);  // 20261031 ZJH 要读的字数
        // 20261029 ZJH 审核 A4-5：数量必须在规范的 1–125 内，否则回异常码 3（非法数据值）。
        // 超过 125 时应答的字节计数（2×数量）一个字节装不下，原来被截断成畸形帧，主站按字节数解就错位
        if (nQty < 1 || nQty > kMaxReadRegs) return exception(3);   // 20261029 ZJH 数量不在 1–125：非法数据值
        QVector<quint16> vals;  // 20261031 ZJH 从映像读出的字
        if (!m_pImage->read(nAddr, nQty, &vals, &strErr)) return exception(2);  // 20261031 ZJH 映像越界回异常码 2（非法数据地址）
        QByteArray p;           // 20261031 ZJH 应答 PDU
        p.append(static_cast<char>(0x03));  // 20261031 ZJH 功能码 03
        p.append(static_cast<char>(nQty * 2));  // 20261031 ZJH 字节数 = 字数乘 2
        for (quint16 w : vals) appendBe16(&p, w);  // 20261031 ZJH 逐字按大端追加
        return ModbusTcp::buildMbap(nTrans, nUnit, p);  // 20261031 ZJH 套上原事务号与单元号
    }
    if (nFc == 0x06 && pdu.size() >= 5) {               // 20261031 ZJH FC06 写单个寄存器，PDU 至少 5 字节
        const int     nAddr = readBe16(pdu, 1);         // 20261031 ZJH 寄存器地址
        const quint16 nVal  = readBe16(pdu, 3);         // 20261031 ZJH 要写的值
        if (!m_pImage->write(nAddr, {nVal}, &strErr)) return exception(2);  // 20261031 ZJH 映像越界回异常码 2
        return ModbusTcp::buildMbap(nTrans, nUnit, pdu);          // FC06 原样回显
    }
    if (nFc == 0x10 && pdu.size() >= 6) {  // 20261031 ZJH FC16 写多个寄存器，PDU 至少 6 字节
        const int nAddr = readBe16(pdu, 1);                       // 20261031 ZJH 起始地址
        const int nQty  = readBe16(pdu, 3);                       // 20261031 ZJH 要写的字数
        if (nQty <= 0 || pdu.size() < 6 + nQty * 2) return exception(3);   // 非法数据值
        // 20261029 ZJH 审核 A4-5：数量超过规范上限 123，或字节计数（pdu[5]）不等于 2×数量，都是非法数据值——
        // 原来只看数据够不够长，字节计数写错的畸形帧照样落进映像
        if (nQty > kMaxWriteRegs || static_cast<quint8>(pdu[5]) != nQty * 2) return exception(3);   // 20261029 ZJH 超 123 或字节计数不符：非法数据值
        QVector<quint16> vals;  // 20261031 ZJH 从请求里取出的字
        vals.reserve(nQty);     // 20261031 ZJH 预留字数
        for (int i = 0; i < nQty; ++i) vals.append(readBe16(pdu, 6 + i * 2));                       // 20261031 ZJH 数据段从 PDU 第 6 字节起，逐字按大端取
        if (!m_pImage->write(nAddr, vals, &strErr)) return exception(2);  // 20261031 ZJH 映像越界回异常码 2
        QByteArray p;           // 20261031 ZJH 应答 PDU
        p.append(static_cast<char>(0x10));  // 20261031 ZJH 功能码 16
        appendBe16(&p, static_cast<quint16>(nAddr));                      // 20261031 ZJH 回显起址
        appendBe16(&p, static_cast<quint16>(nQty));                       // 20261031 ZJH 回显字数
        return ModbusTcp::buildMbap(nTrans, nUnit, p);                    // 20261031 ZJH 套上原事务号与单元号
    }
    return exception(1);   // 非法功能码
}

// ---------------------------------------------------------------------------
SlaveChannel::SlaveChannel(QString strName, SlaveChannelOptions opts)
    : m_strName(std::move(strName))
    , m_opts(opts)
    , m_image(opts.nRegisterSize)
    , m_monitor(opts.nMonitorCapacity) {}

SlaveChannel::~SlaveChannel() { stop(); }               // 20261031 ZJH 析构时停通道线程

// 20261031 ZJH 起通道线程并等监听就绪：线程起不来、3 秒内没就绪或监听失败都返回假
bool SlaveChannel::start(QString* pErr) {
    if (m_pHost && m_pHost->isRunning()) return true;   // 幂等
    // 20261031 ZJH 造工作对象：给它指向映像、状态、端口、监听结果、流水与信号量的指针
    auto pWorker = std::make_unique<Worker>(m_strName, m_opts, &m_image, &m_state, &m_nBoundPort,
                                            &m_bListenOk, &m_strListenErr, &m_monitor, &m_readySem);
    m_pHost = std::make_unique<foundation::WorkerHost>(std::move(pWorker));  // 20261031 ZJH 造线程宿主，工作对象归它所有
    if (!m_pHost->start()) {  // 20261031 ZJH 起线程失败
        // 20261031 ZJH 报工作线程启动失败
        if (pErr) *pErr = QCoreApplication::translate("SlaveChannel", "从站通道 %1 工作线程启动失败").arg(m_strName);
        m_pHost.reset();      // 20261031 ZJH 丢掉没起来的宿主
        return false;         // 20261031 ZJH 启动失败
    }
    // 20260913 ZJH 等 onStarted 把 listen 做完。与主站不同，这里的失败**要报出去**：
    // 端口占用是我方的配置问题，不是「对方还没上电」，装配层必须看得见
    if (!m_readySem.tryAcquire(1, 3000)) {
        // 20261031 ZJH 报 3 秒内没就绪
        if (pErr) *pErr = QCoreApplication::translate("SlaveChannel", "从站通道 %1 监听未在 3 秒内就绪").arg(m_strName);
        stop();  // 20261031 ZJH 停掉线程
        return false;  // 20261031 ZJH 启动失败
    }
    if (!m_bListenOk.load(std::memory_order_relaxed)) {  // 20261031 ZJH 监听失败（如端口被占）
        if (pErr) {    // 20261031 ZJH 调用方要原因时才写
            // 20261031 ZJH 报监听失败，带通道名、端口与原因
            *pErr = QCoreApplication::translate("SlaveChannel", "从站通道 %1 监听端口 %2 失败：%3")
                        .arg(m_strName).arg(m_opts.nPort).arg(m_strListenErr);
        }
        stop();  // 20261031 ZJH 停掉线程
        return false;  // 20261031 ZJH 启动失败
    }
    return true;       // 20261031 ZJH 监听就绪
}

// 20261031 ZJH 停通道线程并复位状态、端口与监听标记，映像保留
void SlaveChannel::stop() {
    if (!m_pHost) return;  // 20261031 ZJH 没在跑，无事可做
    m_pHost->stop();       // 20261031 ZJH 等通道线程收尾
    m_pHost.reset();       // 20261031 ZJH 销毁宿主
    m_state.store(LinkState::Offline, std::memory_order_relaxed);  // 20261031 ZJH 状态置离线
    m_nBoundPort.store(0, std::memory_order_relaxed);              // 20261031 ZJH 端口清零
    m_bListenOk.store(false, std::memory_order_relaxed);           // 20261031 ZJH 监听标记清掉
}

// 20261031 ZJH 通道线程是否在跑
bool SlaveChannel::isRunning() const {
    return m_pHost && m_pHost->isRunning();  // 20261031 ZJH 有宿主且线程在跑
}

// 20261031 ZJH 在调用者线程直接读映像：越界或数量不对返回假，分类记 Encode
bool SlaveChannel::readWords(int nAddr, int nCount, QVector<quint16>* pOut, QString* pErr, CommErrorKind* pKind) {
    // 20260913 ZJH **在调用者线程直接读映像**，不投递、不等待。这是从站形态的全部价值所在：
    // 视觉线程一次都不阻塞
    const bool bOk = m_image.read(nAddr, nCount, pOut, pErr);   // 20261005 ZJH 映像读：越界 / 数量不对返回假
    // 20261005 ZJH BV 复刻 P1-2：从站的失败只可能是请求本身不合法（不进网络、没有链路与 PLC 拒绝可言）→ Encode
    if (pKind) *pKind = bOk ? CommErrorKind::None : CommErrorKind::Encode;
    return bOk;   // 20261005 ZJH 成败原样交回
}

// 20261031 ZJH 在调用者线程直接写映像：写零个字直接成功，越界返回假
bool SlaveChannel::writeWords(int nAddr, const QVector<quint16>& words, QString* pErr, CommErrorKind* pKind) {
    if (pKind) *pKind = CommErrorKind::None;   // 20261005 ZJH 先按成功填，失败分支再改
    if (words.isEmpty()) return true;          // 20260913 ZJH 写零个字不算错
    const bool bOk = m_image.write(nAddr, words, pErr);   // 20261005 ZJH 映像写：越界返回假
    if (!bOk && pKind) *pKind = CommErrorKind::Encode;     // 20261005 ZJH 越界即请求不合法 → Encode
    return bOk;   // 20261005 ZJH 成败原样交回
}

// 20261031 ZJH 从站不发字节：恒返回假并说明原因
bool SlaveChannel::sendBytes(const QByteArray&, QString* pErr) {
    // 20260913 ZJH 从站是被动应答的角色，没有「主动发一条报文」这个语义。
    // 与其悄悄成功不如明说，否则配错通道类型的人会一直等不到报文却看不到任何错
    if (pErr) *pErr = QCoreApplication::translate("SlaveChannel", "从站通道 %1 不发字节：从站只应答主站的请求").arg(m_strName);
    return false;  // 20261031 ZJH 不支持
}

}   // namespace quartz::comm
