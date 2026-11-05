// 20260913 ZJH M4-P1 Task1：主动连 PLC 的传输实现
#include "TcpClientTransport.h"
#include <QHostAddress>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

// 20261031 ZJH 构造：只记下目标与连接超时，不发起连接，socket 到 open 时才建
TcpClientTransport::TcpClientTransport(QString strHost, quint16 nPort, int nConnectTimeoutMs)
    : m_strHost(std::move(strHost))                                   // 主机名或点分十进制
    , m_nPort(nPort)                                                  // 目标端口
    , m_nConnectTimeoutMs(nConnectTimeoutMs > 0 ? nConnectTimeoutMs : 1000) {   // 非正值按缺省 1 s，不信任调用方
}

// 20261031 ZJH 析构：对象销毁时连接必须跟着断开
TcpClientTransport::~TcpClientTransport() {
    close();   // 20260913 ZJH 析构必须收连接：忘了关会把 fd 漏到进程结束
}

// 20261031 ZJH 同步连 PLC：在调用线程新建 socket 并限时等连上，失败写 pErr
bool TcpClientTransport::open(QString* pErr) {
    // 20260913 ZJH 幂等：已经连着就直接成功。上层的重连逻辑会无脑调 open，不该每次都拆了重连
    if (isOpen()) return true;

    // 20260913 ZJH 前一次失败可能留下对象，先清干净再来（见头文件里「不复用实例」的注释）
    m_pSock.reset(new QTcpSocket);
    m_pSock->connectToHost(m_strHost, m_nPort);  // 20261031 ZJH 向目标发起连接（异步，下一行等结果）
    if (!m_pSock->waitForConnected(m_nConnectTimeoutMs)) {  // 20261031 ZJH 限时等连上，超过连接超时算失败
        // 20260913 ZJH 失败文案要带「连的是谁」：现场同时接几台 PLC 时，只写「连接失败」没法定位
        if (pErr) {
            *pErr = QStringLiteral("连接 %1:%2 失败：%3")   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
                        .arg(m_strHost).arg(m_nPort).arg(m_pSock->errorString());
        }
        m_pSock.reset();   // 不留半开对象
        return false;      // 20261031 ZJH 连接失败
    }
    return true;           // 20261031 ZJH 已连上
}

// 20261031 ZJH 断开并销毁 socket，可重复调用
void TcpClientTransport::close() {
    if (!m_pSock) return;   // 幂等：没开过直接返回
    // 20260913 ZJH 用 abort 不用 disconnectFromHost：后者会等优雅四次挥手，重连路径上没必要等，
    // 而且对端已经死掉时它会一直挂到 socket 超时
    m_pSock->abort();
    m_pSock.reset();  // 20261031 ZJH 销毁 socket 对象，下次 open 重新创建
}

// 20261031 ZJH 有 socket 且处于已连接态才算开着
bool TcpClientTransport::isOpen() const {
    return m_pSock && m_pSock->state() == QAbstractSocket::ConnectedState;  // 20261031 ZJH 返回是否已连通
}

// 20261031 ZJH 链路状态：只按此刻连没连给两档
LinkState TcpClientTransport::state() const {
    // 20260913 ZJH 本类只产 Offline 与 Connected 两档。Connecting 是「退避重连中」的语义，
    // 由 MasterChannel 按自己的退避定时器给出，传输不知道上层打算重连几次
    return isOpen() ? LinkState::Connected : LinkState::Offline;
}

// 20261031 ZJH 把整段 data 写出去并等它刷出，部分写出或超时都算失败
bool TcpClientTransport::writeAll(const QByteArray& data, int nTimeoutMs, QString* pErr) {
    if (!isOpen()) {  // 20261031 ZJH 没连着不能写
        // 20261031 ZJH 报链路未连接，带上目标地址
        if (pErr) *pErr = QCoreApplication::translate("TcpClientTransport", "链路未连接（%1:%2）").arg(m_strHost).arg(m_nPort);
        return false;                  // 20261031 ZJH 没写出去
    }
    if (data.isEmpty()) return true;   // 20260913 ZJH 空报文不算错，直接成功

    qint64 nSent = 0;                                  // 已经写出去的字节数
    while (nSent < data.size()) {                      // 20261031 ZJH 直到全部字节都写出才退出
        const qint64 n = m_pSock->write(data.constData() + nSent, data.size() - nSent);  // 20261031 ZJH 把剩余部分交给 socket，返回它收下的字节数，负数是出错
        if (n < 0) {  // 20261031 ZJH socket 报错，写不下去
            // 20261031 ZJH 报写出失败，带上 socket 的错误描述
            if (pErr) *pErr = QCoreApplication::translate("TcpClientTransport", "写出失败：%1").arg(m_pSock->errorString());
            return false;  // 20261031 ZJH 写出失败
        }
        nSent += n;        // 20261031 ZJH 累计已写字节数
        // 20260913 ZJH 每轮都要等真正刷出去。不等的话 write 只是塞进 Qt 的发送缓冲，
        // 上层以为发完了就去等应答，而字节还没上线——超时判据会整个失真
        if (!m_pSock->waitForBytesWritten(nTimeoutMs)) {
            // 20260913 ZJH 部分写出后超时算失败：半条报文比不发更糟，PLC 会拿它去凑下一帧的头
            if (pErr) {
                // 20261031 ZJH 报写出超时，带已写与总字节数及 socket 错误
                *pErr = QCoreApplication::translate("TcpClientTransport", "写出超时（已写 %1/%2 字节）：%3")
                            .arg(nSent).arg(data.size()).arg(m_pSock->errorString());
            }
            return false;  // 20261031 ZJH 超时，按失败返回
        }
    }
    return true;           // 20261031 ZJH 全部写出且已刷出
}

// 20261031 ZJH 读一次：缓冲里有数据就直接取，否则限时等新数据，读到的追加到 pBuf 尾部
bool TcpClientTransport::readAvailable(QByteArray* pBuf, int nTimeoutMs, QString* pErr) {
    if (!pBuf) return false;   // 防御：调用方传空指针是编程错误，但不值得为它崩
    if (!isOpen()) {           // 20261031 ZJH 没连着不读
        // 20261031 ZJH 报链路未连接，带上目标地址
        if (pErr) *pErr = QCoreApplication::translate("TcpClientTransport", "链路未连接（%1:%2）").arg(m_strHost).arg(m_nPort);
        return false;          // 20261031 ZJH 没读到
    }

    // 20260913 ZJH 上一轮 waitForReadyRead 之后可能已经有数据躺在 Qt 的接收缓冲里
    //（比如粘包时一次到达两帧），先把它取走再决定要不要等。不先取的话，
    // 缓冲里明明有下一帧却还去 waitForReadyRead 等新数据，会白等满一个超时
    if (m_pSock->bytesAvailable() > 0) {
        pBuf->append(m_pSock->readAll());  // 20261031 ZJH 把缓冲里已有的全部追加到 pBuf
        return true;                       // 20261031 ZJH 这次读到了数据
    }

    if (!m_pSock->waitForReadyRead(nTimeoutMs)) {  // 20261031 ZJH 限时等新数据，超时或断开都进这里
        // 20260913 ZJH 两种失败要分开报：上层对它们的处置不同。
        // 对端断开 → 立刻进重连；读超时 → 按协议超时语义走（断连加退避，绝不重发）
        if (m_pSock->state() != QAbstractSocket::ConnectedState) {
            // 20261031 ZJH 已不在连接态：报对端断开
            if (pErr) *pErr = QCoreApplication::translate("TcpClientTransport", "对端已断开（%1:%2）").arg(m_strHost).arg(m_nPort);
        } else {  // 20261031 ZJH 仍在连接态，说明只是没等到数据
            // 20261031 ZJH 报读超时，带上这次等的毫秒数
            if (pErr) *pErr = QCoreApplication::translate("TcpClientTransport", "读超时（%1 ms）").arg(nTimeoutMs);
        }
        return false;                   // 20261031 ZJH 没读到，原因已写进 pErr
    }

    pBuf->append(m_pSock->readAll());   // 追加不清空：分帧靠累积
    return true;                        // 20261031 ZJH 读到了至少一个字节
}

// 20261031 ZJH 丢掉已到未读的字节：先零等待地问一次内核，再把缓冲整段读掉
qint64 TcpClientTransport::discardInput() {
    if (!isOpen()) return 0;   // 20261005 ZJH 没连着就没有可丢的
    // 20261005 ZJH 通道线程在两笔交换之间未必处理过套接字通知，迟到的字节可能还在内核里没进 Qt 缓冲。
    // Qt 缓冲为空时零等待地问一次内核（waitForReadyRead(0) 不阻塞；对端已关时它会把状态改成断开，下一笔写自然报链路断）
    if (m_pSock->bytesAvailable() == 0) m_pSock->waitForReadyRead(0);
    if (!isOpen()) return 0;   // 20261005 ZJH 刚才那一问发现对端已断：交给下一笔写去报，这里不丢也不报
    return m_pSock->readAll().size();   // 20261005 ZJH 整段读出即丢弃，返回丢了多少字节
}

// 20261031 ZJH 不管连没连，把 Qt 缓冲里剩下的字节追加到 pBuf，返回字节数
qint64 TcpClientTransport::readLeftover(QByteArray* pBuf) {
    // 20261012 ZJH 没有 socket（没连过 / 已 close）或缓冲是空的：没有可读的
    if (!pBuf || !m_pSock || m_pSock->bytesAvailable() <= 0) return 0;
    const QByteArray data = m_pSock->readAll();   // 20261012 ZJH 断开之后 QIODevice 还开着，缓冲照样读得出
    pBuf->append(data);                           // 20261012 ZJH 追加不清空（同 readAvailable）
    return data.size();                           // 20261012 ZJH 读了多少字节
}

}   // namespace quartz::comm
