// 20260913 ZJH M4-P1 Task2：监听式传输实现
#include "TcpServerTransport.h"
#include "Logger.h"
#include <QHostAddress>
#include <QTcpSocket>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

namespace {
// 20260913 ZJH 日志里标识一条连接用的短名。socket 已断开时 peerAddress 会是空的，给个占位免得日志出现空串
QString peerOf(QTcpSocket* pSock) {
    if (!pSock) return QStringLiteral("<无>");  // 20261031 ZJH 没有连接
    const QString strAddr = pSock->peerAddress().toString();  // 20261031 ZJH 对端 IP 文本
    if (strAddr.isEmpty()) return QStringLiteral("<已断开>");    // 20261031 ZJH socket 已断时对端地址为空，给占位
    return QStringLiteral("%1:%2").arg(strAddr).arg(pSock->peerPort());  // 20261031 ZJH 拼成「IP:端口」
}
}   // namespace

// 20261031 ZJH 构造：只记下端口与通道名，不监听，open 时才开始
TcpServerTransport::TcpServerTransport(quint16 nPort, QString strName)
    : m_nPort(nPort)                       // 0 = 让 OS 挑
    , m_strName(std::move(strName)) {
}

// 20261031 ZJH 析构：对象销毁时监听与连接都要收掉
TcpServerTransport::~TcpServerTransport() {
    close();   // 20260913 ZJH 析构收监听与连接，否则端口会一直占着到进程退出
}

// 20261031 ZJH 开始监听：已在监听直接成功，失败写 pErr
bool TcpServerTransport::open(QString* pErr) {
    if (m_server.isListening()) return true;   // 幂等
    // 20260913 ZJH 监听 Any 而不是 LocalHost：生产上 PLC 从别的网段连进来。
    // 用例连 127.0.0.1 同样能命中，所以这个选择不牺牲可测性
    if (!m_server.listen(QHostAddress::Any, m_nPort)) {
        if (pErr) {  // 20261031 ZJH 调用方要原因时才写
            *pErr = QStringLiteral("监听端口 %1 失败：%2").arg(m_nPort).arg(m_server.errorString());   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        }
        return false;  // 20261031 ZJH 监听失败
    }
    // 20261031 ZJH 记一条开始监听的日志，带通道名与实际端口
    QZ_LOGI("Comm", QStringLiteral("%1 开始监听端口 %2")
                        .arg(m_strName.isEmpty() ? QStringLiteral("服务端传输") : m_strName)
                        .arg(m_server.serverPort()));
    return true;  // 20261031 ZJH 已在监听
}

// 20261031 ZJH 收下排队的新连接，只留最后一个，并清掉已断开且缓冲已空的活动连接
void TcpServerTransport::acceptPending() {
    // 20260913 ZJH 先**非阻塞轮询**一次监听套接字，再问 hasPendingConnections()。
    // 少了这一步是真缺陷，不只是用例写法问题：QTcpServer 要靠自己的 socket 通知器被事件循环派发，
    // 才会把内核 backlog 里的连接搬进 pending 队列。而本类被设计成可在**没有常驻事件循环**的
    // 同步 waitForXxx 风格下使用（MasterChannel 的 worker 有事件循环，用例与将来的同步调用方没有），
    // 那种场景下 hasPendingConnections() 会一直是假 → 新连接永远顶不掉旧连接 → 上层还在读那条
    // 已经没数据的旧连接，最后超时。waitForNewConnection(0) 就是那一次同步轮询
    if (m_server.isListening()) m_server.waitForNewConnection(0);

    // 20261031 ZJH 把排队的新连接逐个收下，最后进来的成为活动连接
    while (m_server.hasPendingConnections()) {
        QTcpSocket* pNew = m_server.nextPendingConnection();  // 20261031 ZJH 取出一条排队的连接，它归监听对象所有
        if (!pNew) break;  // 20261031 ZJH 取不到就不再收
        if (m_pActive) {   // 20261031 ZJH 已有活动连接，要先把它顶掉
            // 20260913 ZJH 新连接顶掉旧连接，并记 Warn。现场「我的连接老是被断」全靠这条日志定位——
            // 十有八九是上一条 TCP 半开没被对端清掉（拔网线的典型后果）
            QZ_LOGW("Comm", QStringLiteral("%1：新连接 %2 顶掉旧连接 %3")
                                .arg(m_strName.isEmpty() ? QStringLiteral("服务端传输") : m_strName,
                                     peerOf(pNew), peerOf(m_pActive)));
            m_pActive->abort();  // 20261031 ZJH 立刻断开旧连接
            m_pActive->deleteLater();  // 20261031 ZJH 旧连接对象排队销毁
        }
        m_pActive = pNew;  // 20261031 ZJH 新连接接替为活动连接
        ++m_nGeneration;   // 20261012 ZJH Q9a 评审 A-M3：换了一条连接（按行收的上层据此丢掉旧连接的半行）
    }
    // 20260913 ZJH 顺手清掉已经断开的活动连接：留着它会让 isOpen() 一直假真，
    // 上层就永远等不到「该重新等一个新客户端」这件事
    if (m_pActive && m_pActive->state() != QAbstractSocket::ConnectedState
        && m_pActive->bytesAvailable() == 0) {
        // 20260913 ZJH bytesAvailable 的判断有意为之：对端发完就关的情况下，socket 已是 Unconnected
        // 但缓冲里还躺着有效数据，这时候丢掉它就丢了一整帧
        m_pActive->deleteLater();
        m_pActive = nullptr;  // 20261031 ZJH 置空，之后按「没有客户端」处理
    }
}

// 20261031 ZJH 断开活动连接并停止监听，可重复调用
void TcpServerTransport::close() {
    if (m_pActive) {  // 20261031 ZJH 有活动连接才需要断
        m_pActive->abort();  // 20261031 ZJH 立刻断开，不等四次挥手
        m_pActive->deleteLater();  // 20261031 ZJH 连接对象排队销毁
        m_pActive = nullptr;       // 20261031 ZJH 置空，表示已没有活动连接
    }
    if (m_server.isListening()) m_server.close();  // 20261031 ZJH 还在监听就关掉监听
}

// 20261031 ZJH 有活动连接且处于已连接态才算开着
bool TcpServerTransport::isOpen() const {
    // 20260913 ZJH 判据是「有活动连接」而非「在监听」：上层问 isOpen 是想知道「现在能不能收发」
    return m_pActive && m_pActive->state() == QAbstractSocket::ConnectedState;
}

// 20261031 ZJH 链路状态：有活动连接为 Connected，否则 Offline
LinkState TcpServerTransport::state() const {
    return isOpen() ? LinkState::Connected : LinkState::Offline;  // 20261031 ZJH 返回两档之一
}

// 20261031 ZJH 把整段 data 写给活动连接并等它刷出，部分写出或超时都算失败
bool TcpServerTransport::writeAll(const QByteArray& data, int nTimeoutMs, QString* pErr) {
    acceptPending();  // 20261031 ZJH 先收新连接，写给最新的那一个
    if (!isOpen()) {  // 20261031 ZJH 没有客户端连着，写不了
        // 20261031 ZJH 报没有客户端连接，带上监听端口
        if (pErr) *pErr = QCoreApplication::translate("TcpServerTransport", "无客户端连接（监听端口 %1）").arg(m_server.serverPort());
        return false;  // 20261031 ZJH 没写出去
    }
    if (data.isEmpty()) return true;  // 20261031 ZJH 空报文不算错，直接成功

    qint64 nSent = 0;                 // 20261031 ZJH 已写出的字节数
    while (nSent < data.size()) {     // 20261031 ZJH 直到全部字节都写出才退出
        const qint64 n = m_pActive->write(data.constData() + nSent, data.size() - nSent);  // 20261031 ZJH 把剩余部分交给 socket，返回它收下的字节数，负数是出错
        if (n < 0) {                  // 20261031 ZJH socket 报错，写不下去
            // 20261031 ZJH 报写出失败，带上 socket 的错误描述
            if (pErr) *pErr = QCoreApplication::translate("TcpServerTransport", "写出失败：%1").arg(m_pActive->errorString());
            return false;             // 20261031 ZJH 写出失败
        }
        nSent += n;                   // 20261031 ZJH 累计已写字节数
        if (!m_pActive->waitForBytesWritten(nTimeoutMs)) {  // 20261031 ZJH 等这一轮真正刷出，超时算失败
            if (pErr) {               // 20261031 ZJH 调用方要原因时才写
                // 20261031 ZJH 报写出超时，带已写与总字节数及 socket 错误
                *pErr = QCoreApplication::translate("TcpServerTransport", "写出超时（已写 %1/%2 字节）：%3")
                            .arg(nSent).arg(data.size()).arg(m_pActive->errorString());
            }
            return false;  // 20261031 ZJH 部分写出也算失败
        }
    }
    return true;           // 20261031 ZJH 全部写出且已刷出
}

// 20261031 ZJH 读一次：没有客户端时先限时等一个连进来，读到的追加到 pBuf 尾部
bool TcpServerTransport::readAvailable(QByteArray* pBuf, int nTimeoutMs, QString* pErr) {
    if (!pBuf) return false;  // 20261031 ZJH 防御：调用方传空指针直接失败
    acceptPending();          // 20261031 ZJH 先收新连接，读最新的那一个

    // 20260913 ZJH 还没有客户端：等一个新连接进来，等到了再收一次。
    // waitForNewConnection 会跑本地事件循环，所以这里也顺带把已排队的连接推进了
    if (!isOpen()) {
        if (!m_server.isListening()) {  // 20261031 ZJH 连监听都没开，不可能有客户端
            if (pErr) *pErr = QCoreApplication::translate("TcpServerTransport", "未在监听");  // 20261031 ZJH 报未在监听
            return false;               // 20261031 ZJH 没读到
        }
        m_server.waitForNewConnection(nTimeoutMs);  // 20261031 ZJH 限时等新客户端连进来
        acceptPending();                // 20261031 ZJH 把刚等到的连接收为活动连接
        if (!isOpen()) {                // 20261031 ZJH 还是没有客户端
            // 20261031 ZJH 报没有客户端连接，带上监听端口
            if (pErr) *pErr = QCoreApplication::translate("TcpServerTransport", "无客户端连接（监听端口 %1）").arg(m_server.serverPort());
            return false;               // 20261031 ZJH 没读到
        }
    }

    // 20260913 ZJH 缓冲里已有数据就先取走，理由同 TcpClientTransport：
    // 粘包时一次到达两帧，不先取会白等满一个超时
    if (m_pActive->bytesAvailable() > 0) {
        pBuf->append(m_pActive->readAll());  // 20261031 ZJH 把缓冲里已有的全部追加到 pBuf
        return true;  // 20261031 ZJH 这次读到了数据
    }

    if (!m_pActive->waitForReadyRead(nTimeoutMs)) {  // 20261031 ZJH 限时等新数据，超时或断开都进这里
        if (m_pActive->state() != QAbstractSocket::ConnectedState) {  // 20261031 ZJH 连接已断
            if (pErr) *pErr = QCoreApplication::translate("TcpServerTransport", "客户端已断开");  // 20261031 ZJH 报客户端已断开
            // 20260913 ZJH 顺手清掉，下一次调用会重新等新客户端
            acceptPending();
        } else {  // 20261031 ZJH 仍连着，只是没等到数据
            // 20261031 ZJH 报读超时，带上这次等的毫秒数
            if (pErr) *pErr = QCoreApplication::translate("TcpServerTransport", "读超时（%1 ms）").arg(nTimeoutMs);
        }
        return false;  // 20261031 ZJH 没读到，原因已写进 pErr
    }

    pBuf->append(m_pActive->readAll());  // 20261031 ZJH 追加不清空：分帧靠累积
    return true;  // 20261031 ZJH 读到了至少一个字节
}

// 20261031 ZJH 丢掉当前活动连接上已到未读的字节，返回丢弃的字节数
qint64 TcpServerTransport::discardInput() {
    // 20261005 ZJH 只丢**当前活动连接**上的积压字节；不在这里收新连接（那是收发入口的事，丢弃不该顺带踢人）
    if (!m_pActive || m_pActive->state() != QAbstractSocket::ConnectedState) return 0;
    // 20261005 ZJH 理由同 TcpClientTransport：Qt 缓冲为空时零等待地问一次内核，把已到的迟到字节拉进来
    if (m_pActive->bytesAvailable() == 0) m_pActive->waitForReadyRead(0);
    if (m_pActive->state() != QAbstractSocket::ConnectedState) return 0;   // 刚发现对端已断：交给下一笔收发去报
    return m_pActive->readAll().size();   // 20261005 ZJH 整段读出即丢弃
}

// 20261031 ZJH 不管连没连，把活动连接缓冲里剩下的字节追加到 pBuf，返回字节数
qint64 TcpServerTransport::readLeftover(QByteArray* pBuf) {
    // 20261012 ZJH 没有活动连接或缓冲是空的：没有可读的（不在这里收新连接：那会顶掉还有字节没读的旧连接）
    if (!pBuf || !m_pActive || m_pActive->bytesAvailable() <= 0) return 0;
    const QByteArray data = m_pActive->readAll();   // 20261012 ZJH 对端发完就关：socket 已 Unconnected，缓冲照样读得出
    pBuf->append(data);                             // 20261012 ZJH 追加不清空
    return data.size();                             // 20261012 ZJH 读了多少字节
}

}   // namespace quartz::comm
