#pragma once
// 20261005 ZJH BetterVision 对位复刻 P1-2（A 阶段 第 3 条）：UDP 传输（transport.type = "udp"）。
// 服务 BV 协议号 36（三菱 MC 3E 二进制走 UDP）与 35（MC 3E ASCII 走 UDP，首期不做协议）：
// BV 对这两个号打开端口时强制 UDP，其余网口一律 TCP（05 §2.1 补充说明，BVA.cpp:30778-30787）。
//
// 语义与 TcpClientTransport 对齐（同步 waitForXxx、追加读、幂等开关、失败文案带对端地址），三处实质差异：
// ① **没有连接**。open 里的 connectToHost 对 UDP 只是绑定本地端口并记下缺省目的地址，**一个字节都不发**，所以
//    open 成功不代表 PLC 在线——与串口同理，判断「通没通」只能看第一笔交换有没有应答；
// ② **一次写 = 一个数据报**。MC 3E 一帧就是一个数据报（最长约 2 KB，远小于 UDP 上限），写不全即失败，不存在「写一半」；
// ③ **没有「对端断开」**。收不到应答一律按读超时报；就绪了却取不到数据报（如系统把 ICMP 端口不可达报成一次空读）
//    不算收到，继续等到时限用完。
//
// 线程约束同 TCP：QUdpSocket 有线程亲和，只许在 open 所在的线程（生产上是通道线程）用
#include "ITransport.h"
#include <QUdpSocket>
#include <memory>

namespace quartz::comm {

// 20261031 ZJH UDP 传输：open 只绑本地端口并记下目的地址，一次写一个数据报，没有「对端断开」
class UdpTransport final : public ITransport {
public:
    // 20261005 ZJH nConnectTimeoutMs：只在主机名需要解析时才真用得上（IP 字面量立即就绪）；非正值按 1 s
    UdpTransport(QString strHost, quint16 nPort, int nConnectTimeoutMs);
    ~UdpTransport() override;  // 20261031 ZJH 析构时关掉 socket，释放本地端口

    bool      open(QString* pErr) override;  // 20261031 ZJH 绑定本地端口并定下目的地址，不发任何报文
    void      close() override;              // 20261031 ZJH 关掉 socket，可重复调
    bool      isOpen() const override;       // 20261031 ZJH socket 已绑定且目的地址已定即为开着
    LinkState state() const override;        // 20261031 ZJH 只给 Offline / Connected 两档
    bool      writeAll(const QByteArray& data, int nTimeoutMs, QString* pErr) override;  // 20261031 ZJH 一次写一个数据报，超时参数不用
    bool      readAvailable(QByteArray* pBuf, int nTimeoutMs, QString* pErr) override;   // 20261031 ZJH 限时收数据报，追加到 pBuf 尾部
    // 20261005 ZJH S-FRM-05：把已经到了的数据报全部收下丢掉（迟到应答），返回丢弃的字节数
    qint64    discardInput() override;

    QString host() const { return m_strHost; }   // 20261005 ZJH 日志与错误文案要带上「发给谁」
    quint16 port() const { return m_nPort; }     // 20261031 ZJH 对端端口，用途同上
    quint16 localPort() const;                   // 20261005 ZJH 本地绑定的端口（用例核对、现场抓包对照用）；没开返回 0

private:
    // 20261005 ZJH 把当前排队的数据报全部取出追加到 pBuf（pBuf 为空则只丢弃），返回取出的字节数
    qint64 drainDatagrams(QByteArray* pBuf);

    const QString               m_strHost;             // 对端主机名或点分十进制
    const quint16               m_nPort;               // 对端端口
    const int                   m_nConnectTimeoutMs;   // 主机名解析的上限
    // 20261005 ZJH unique_ptr：open 失败时整个销毁、下次重来一个新的，与 TcpClientTransport 同一理由（不复用带脏状态的实例）
    std::unique_ptr<QUdpSocket> m_pSock;
};

}   // namespace quartz::comm
