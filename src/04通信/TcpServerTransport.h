#pragma once
// 20260913 ZJH M4-P1：监听式传输（架构设计 §7.2 的 TcpServerTransport）。PLC 或上位机主动连进来，
// 我方被动接。用在自定义 ASCII 的服务端模式，以及 Modbus 从站通道的底座。
//
// **只保留一个活动连接，新连接踢旧**——这是架构文档的明文要求，不是实现偷懒。理由：本传输之上是
// 一问一答的同步语义，同时留着两个连接就没法回答「这条应答对应谁的请求」；而且现场真出现第二个连接时，
// 十有八九是上一条 TCP 半开没被对端清掉（拔网线的典型后果），踢掉旧的正是想要的行为。
// 踢掉时必须记一条 Warn：现场排查「为什么我的连接老是被断」全靠这条日志
//
// 线程约束同 TcpClientTransport：QTcpServer 与 socket 都只许在创建它们的那条线程上用
#include "ITransport.h"
#include <QTcpServer>

namespace quartz::comm {

// 20261031 ZJH 监听式 TCP 传输：对端连进来，只留一个活动连接，新连接顶掉旧连接
class TcpServerTransport final : public ITransport {
public:
    // 20260913 ZJH nPort 传 0 表示让 OS 挑一个空闲端口，之后用 boundPort() 问实际值（用例靠它避开端口占用）
    explicit TcpServerTransport(quint16 nPort, QString strName = QString());
    ~TcpServerTransport() override;             // 20261031 ZJH 析构时关掉监听与活动连接

    bool      open(QString* pErr) override;     // 20260913 ZJH 这里的「open」是开始监听，不是连上了谁
    void      close() override;                 // 20261031 ZJH 断开活动连接并停止监听，可重复调
    bool      isOpen() const override;          // 20260913 ZJH 判据是「有活动连接」，不是「在监听」
    LinkState state() const override;           // 20261031 ZJH 有活动连接为 Connected，否则 Offline
    bool      writeAll(const QByteArray& data, int nTimeoutMs, QString* pErr) override;  // 20261031 ZJH 写给当前活动连接，整段写出才算成功
    bool      readAvailable(QByteArray* pBuf, int nTimeoutMs, QString* pErr) override;   // 20261031 ZJH 读一次，没有客户端时先等一个连进来
    // 20261005 ZJH BV 复刻 S-FRM-05：丢掉当前活动连接上已经到了的字节，返回丢弃的字节数
    qint64    discardInput() override;
    // 20261012 ZJH Q9a 评审 A-M3：活动连接（含刚断开、缓冲里还有字节的）缓冲里已有的字节读出来；不收新连接、不看连没连
    qint64    readLeftover(QByteArray* pBuf) override;
    // 20261012 ZJH Q9a 评审 A-M3：新连接每顶掉 / 接替一次活动连接就加一
    quint64   linkGeneration() const override { return m_nGeneration; }

    bool    isListening() const { return m_server.isListening(); }  // 20261031 ZJH 是否在监听（与有没有客户端无关）
    quint16 boundPort() const { return m_server.serverPort(); }     // 20261031 ZJH 实际监听的端口（构造传 0 时由系统挑）

private:
    // 20260913 ZJH 把待处理的新连接全部收下，只留最后一个；顶掉旧的时记 Warn。
    // 在每个收发入口都调一次，而不是靠 newConnection 信号——本类可能被用在没有常驻事件循环的
    // 场景里（同步 waitForXxx 风格），信号未必有机会派发
    void acceptPending();

    const quint16 m_nPort;        // 20261031 ZJH 构造时指定的监听端口，0 表示让系统挑
    const QString m_strName;      // 20260913 ZJH 日志前缀，通道名；空则用端口代替
    QTcpServer    m_server;              // 20261031 ZJH 监听套接字
    QTcpSocket*   m_pActive = nullptr;   // 归 m_server 所有；踢掉时显式 deleteLater
    quint64       m_nGeneration = 0;     // 20261012 ZJH Q9a 评审 A-M3：活动连接的代号（换一条加一）
};

}   // namespace quartz::comm
