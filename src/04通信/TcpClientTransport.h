#pragma once
// 20260913 ZJH M4-P1：主动连 PLC 的传输（架构设计 §7.2 的 TcpClientTransport）。
// 线程约束：socket 在首次 open() 时于**调用线程**创建，之后只许该线程用它——生产上那就是通道线程
// （MasterChannel::Worker 在自己的线程里 open）。用例里就是用例线程。
// 职责边界：本类**不自己重连**。重连的退避节奏归 MasterChannel 管（它要跟请求排队、监视流水协同），
// 传输只回答「现在通不通」以及「这一次收发成不成」。把重连塞进传输会让两处都想管重连，谁也管不干净
#include "ITransport.h"
#include <QTcpSocket>
#include <memory>

namespace quartz::comm {

// 20261031 ZJH 主动连 PLC 的 TCP 客户端传输：同步连接与收发，不自己重连
class TcpClientTransport final : public ITransport {
public:
    // 20260913 ZJH nConnectTimeoutMs：单次连接尝试的上限。与请求超时是两回事，别混
    TcpClientTransport(QString strHost, quint16 nPort, int nConnectTimeoutMs);
    ~TcpClientTransport() override;  // 20261031 ZJH 析构时断开连接

    bool      open(QString* pErr) override;  // 20261031 ZJH 同步连，已连着直接成功
    void      close() override;              // 20261031 ZJH 断开并销毁 socket，可重复调
    bool      isOpen() const override;       // 20261031 ZJH socket 是否处于已连接态
    LinkState state() const override;        // 20261031 ZJH 只给 Offline / Connected 两档
    bool      writeAll(const QByteArray& data, int nTimeoutMs, QString* pErr) override;  // 20261031 ZJH 整段写出并等刷出才算成功
    bool      readAvailable(QByteArray* pBuf, int nTimeoutMs, QString* pErr) override;   // 20261031 ZJH 读一次，追加到 pBuf 尾部
    // 20261005 ZJH BV 复刻 S-FRM-05：丢掉 Qt 缓冲与内核里已经到了的字节（零等待地问一次内核），返回丢弃的字节数
    qint64    discardInput() override;
    // 20261012 ZJH Q9a 评审 A-I3：对端发完就关时 socket 已断但缓冲里还有字节——不看连没连，把 Qt 缓冲里已有的读出来
    qint64    readLeftover(QByteArray* pBuf) override;

    QString host() const { return m_strHost; }   // 20260913 ZJH 日志与错误文案要带上「连的是谁」
    quint16 port() const { return m_nPort; }     // 20261031 ZJH 目标端口，用途同上

private:
    const QString               m_strHost;       // 20261031 ZJH 目标主机名或 IP
    const quint16               m_nPort;         // 20261031 ZJH 目标端口
    const int                   m_nConnectTimeoutMs;  // 20261031 ZJH 单次连接尝试的超时，毫秒
    // 20260913 ZJH 用 unique_ptr 而不是值成员：连接失败时要**整个销毁**，不留半开的 socket 对象。
    // QTcpSocket 复用同一个实例反复 connectToHost 在某些错误路径上会留下脏状态（实测过 abort 之后
    // 再 connect 偶发立刻 RemoteHostClosedError），每次重来一个新的最省心
    std::unique_ptr<QTcpSocket> m_pSock;
};

}   // namespace quartz::comm
