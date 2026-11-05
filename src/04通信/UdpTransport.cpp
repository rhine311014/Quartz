// 20261005 ZJH BetterVision 对位复刻 P1-2：UDP 传输实现（语义见头文件）
#include "UdpTransport.h"
#include <QCoreApplication>   // 20261005 ZJH 报错文案的翻译（QCoreApplication::translate）
#include <QElapsedTimer>      // 20261005 ZJH 读等待的剩余时限
#include <QNetworkDatagram>   // 20261005 ZJH receiveDatagram 的返回类型

namespace quartz::comm {

// 20261031 ZJH 构造：只记下对端地址与解析时限，不建 socket，open 时才建
UdpTransport::UdpTransport(QString strHost, quint16 nPort, int nConnectTimeoutMs)
    : m_strHost(std::move(strHost))                                   // 对端主机
    , m_nPort(nPort)                                                  // 对端端口
    , m_nConnectTimeoutMs(nConnectTimeoutMs > 0 ? nConnectTimeoutMs : 1000) {   // 非正值按缺省 1 s，不信任调用方
}

// 20261031 ZJH 析构：对象销毁时 socket 必须跟着关掉
UdpTransport::~UdpTransport() {
    close();   // 20261005 ZJH 析构收 socket：不关会把本地端口占到进程结束
}

// 20261031 ZJH 打开：新建 socket，绑本地端口并定下目的地址，主机名解析超时算失败
bool UdpTransport::open(QString* pErr) {
    // 20261005 ZJH 幂等：上层重连逻辑会无脑调 open
    if (isOpen()) {
        return true;   // 20261005 ZJH 已经开着
    }

    // 20261005 ZJH 每次新建一个 socket，前一次失败留下的对象整个丢掉（理由同 TcpClientTransport）
    m_pSock.reset(new QUdpSocket);
    // 20261005 ZJH UDP 的「连接」只是绑本地临时端口 + 记下缺省目的地址，不发任何报文；之后 write 就发往这里，
    // 而且只收这个对端发来的数据报（别的来源被系统过滤），正好对上 PLC 一问一答
    m_pSock->connectToHost(m_strHost, m_nPort);
    // 20261005 ZJH IP 字面量立即就绪；主机名要等解析。等不到就算打开失败
    if (!m_pSock->waitForConnected(m_nConnectTimeoutMs)) {
        // 20261005 ZJH 写原因（可空）
        if (pErr) {
            *pErr = QStringLiteral("UDP 绑定 %1:%2 失败：%3")   // 20261005 ZJH 只进日志（首连失败与重连的 Warn），与 TCP 的同类句子一样留中文（i18n: skip）
                        .arg(m_strHost).arg(m_nPort).arg(m_pSock->errorString());
        }
        m_pSock.reset();   // 不留半开对象
        return false;      // 20261005 ZJH 打开失败，交给通道进重连
    }
    return true;   // 20261005 ZJH 已绑定、目的地址已定
}

// 20261031 ZJH 关掉并销毁 socket，可重复调用
void UdpTransport::close() {
    if (!m_pSock) return;   // 幂等：没开过直接返回
    m_pSock->abort();       // 20261005 ZJH 立即释放本地端口，不等任何收尾
    m_pSock.reset();        // 20261005 ZJH 对象整个丢掉，下次 open 新建
}

// 20261031 ZJH socket 处于已连接态才算开着
bool UdpTransport::isOpen() const {
    // 20261005 ZJH 「开着」= socket 处于已连接（已绑定、目的地址已定）状态。不代表 PLC 在线（见头文件 ①）
    return m_pSock && m_pSock->state() == QAbstractSocket::ConnectedState;
}

// 20261031 ZJH 链路状态：按此刻开没开给两档
LinkState UdpTransport::state() const {
    // 20261005 ZJH 与其余传输同：只产 Offline / Connected，Connecting（退避中）由 MasterChannel 给出
    return isOpen() ? LinkState::Connected : LinkState::Offline;
}

// 20261031 ZJH 本地绑定的端口，没开时为 0
quint16 UdpTransport::localPort() const {
    return m_pSock ? m_pSock->localPort() : 0;   // 20261005 ZJH 没开就是 0
}

// 20261031 ZJH 发一个数据报：没开、发送出错、发不全都算失败（第二个参数是超时，UDP 用不上）
bool UdpTransport::writeAll(const QByteArray& data, int, QString* pErr) {
    // 20261005 ZJH 没打开：链路层面的失败（通道据此判 LinkDown）
    if (!isOpen()) {
        if (pErr) *pErr = QCoreApplication::translate("UdpTransport", "UDP 链路未打开（%1:%2）").arg(m_strHost).arg(m_nPort);   // 20261005 ZJH 原因
        return false;   // 20261005 ZJH 发不出去
    }
    // 20261005 ZJH 空报文不算错，直接成功（不发零长数据报）
    if (data.isEmpty()) {
        return true;   // 20261005 ZJH 无事可做
    }

    // 20261005 ZJH 已连接的 UDP socket 上 write 就是发一个数据报。UDP 不排发送缓冲，写出即返回，
    // 所以不调 waitForBytesWritten（对 UDP 它没有可等的东西），超时参数在这里用不上
    const qint64 nSent = m_pSock->write(data);
    // 20261005 ZJH 发送出错（网卡没了、目的地址非法等）
    if (nSent < 0) {
        // 20261005 ZJH 写原因（可空）
        if (pErr) {
            // 20261031 ZJH 报发送失败，带上对端地址与 socket 错误
            *pErr = QCoreApplication::translate("UdpTransport", "UDP 发送失败（%1:%2）：%3")
                        .arg(m_strHost).arg(m_nPort).arg(m_pSock->errorString());
        }
        return false;   // 20261005 ZJH 发不出去
    }
    // 20261005 ZJH 数据报被截短：PLC 拿到的是残帧，按失败报
    if (nSent != data.size()) {
        // 20261005 ZJH 写原因（可空）
        if (pErr) {
            // 20261031 ZJH 报数据报没发全，带已发与总字节数
            *pErr = QCoreApplication::translate("UdpTransport", "UDP 数据报未发全（已发 %1/%2 字节）").arg(nSent).arg(data.size());
        }
        return false;   // 20261005 ZJH 残帧算失败
    }
    return true;   // 整个数据报发出
}

// 20261031 ZJH 把排队的数据报逐个取出：pBuf 非空就追加进去，为空只丢弃，返回取出的字节数
qint64 UdpTransport::drainDatagrams(QByteArray* pBuf) {
    qint64 nTotal = 0;                           // 本次取出的字节数
    // 20261005 ZJH 直接问系统还有没有排队的数据报（不依赖事件循环），有就逐个取
    while (m_pSock->hasPendingDatagrams()) {
        const QNetworkDatagram dg = m_pSock->receiveDatagram();   // 取一个完整数据报
        const QByteArray payload = dg.data();    // 载荷（错误数据报为空）
        nTotal += payload.size();                // 累计字节
        if (pBuf) pBuf->append(payload);         // 20261005 ZJH 追加不清空：分帧靠累积（一帧一个数据报时也成立）
    }
    return nTotal;   // 取出的总字节数
}

// 20261031 ZJH 限时收数据报：取到就返回真，就绪却取不到就接着等剩余时限，时限用完报读超时
bool UdpTransport::readAvailable(QByteArray* pBuf, int nTimeoutMs, QString* pErr) {
    // 20261005 ZJH 防御：空指针是编程错误
    if (!pBuf) {
        return false;   // 20261005 ZJH 不读
    }
    // 20261005 ZJH 没打开：通道见 isOpen 为假，判 LinkDown
    if (!isOpen()) {
        if (pErr) *pErr = QCoreApplication::translate("UdpTransport", "UDP 链路未打开（%1:%2）").arg(m_strHost).arg(m_nPort);   // 20261005 ZJH 原因
        return false;   // 20261005 ZJH 读不了
    }
    QElapsedTimer t;   // 20261005 ZJH 就绪却取不到数据时要继续等，剩余时限按它算
    t.start();         // 20261031 ZJH 从这里起算本次读的时限
    // 20261005 ZJH 循环直到取到数据或时限用完
    while (true) {
        // 20261005 ZJH 已经有数据报（含刚才排队的）：读到了
        if (drainDatagrams(pBuf) > 0) {
            return true;   // 20261005 ZJH 交给通道分帧
        }
        const qint64 nLeft = nTimeoutMs - t.elapsed();   // 剩余时限
        // 20261005 ZJH 时限用完或等不到就绪：UDP 没有「对端断开」，一律报读超时（socket 照旧开着，通道据此判 Timeout）
        if (nLeft <= 0 || !m_pSock->waitForReadyRead(static_cast<int>(nLeft))) {
            if (pErr) *pErr = QCoreApplication::translate("UdpTransport", "UDP 读超时（%1 ms）").arg(nTimeoutMs);   // 20261005 ZJH 原因
            return false;   // 20261005 ZJH 超时
        }
        // 20261005 ZJH 就绪了：回到循环头取数据报；取不到（空读）就接着等剩余时限
    }
}

// 20261031 ZJH 丢掉已到的全部数据报，返回丢弃的字节数
qint64 UdpTransport::discardInput() {
    // 20261005 ZJH 没开就没有可丢的
    if (!isOpen()) {
        return 0;   // 20261005 ZJH 丢了 0 字节
    }
    return drainDatagrams(nullptr);   // 20261005 ZJH 全部收下丢掉（迟到应答），返回丢的字节数
}

}   // namespace quartz::comm
