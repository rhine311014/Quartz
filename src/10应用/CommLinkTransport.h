#pragma once
// 20260913 ZJH HC6-T8：把 `04通信` 的传输接到主从会话上。
//
// **为什么这个文件在组合根而不在 `05主从`**：`05主从/README.md` 第 ① 条约束写死了
// 那个目录不依赖 `04通信`——会话不该关心字节从 TCP 还是串口来，而且注入之后用例可以用
// 替身，不占端口、不靠时序、不会偶发红灯。这里就是那条约束说的「生产上的绑定由组合根
// 把 `comm::TcpClientTransport` 包一层接进来」，方向是 `10应用 → 05主从`，没有反向依赖。
//
// 两个接口本来就很像，适配器要做的其实只有一件有决策含量的事：
//
// **把「这一拍没数据」与「断了」分开。** `comm::ITransport::readAvailable` 对两者都返回
// false（它的调用方是请求-应答式的通道，超时本来就是一种失败）；而会话是轮询式的，
// 绝大多数拍本来就没数据，照搬 false 的话会话每一拍都以为断线、每一拍都重连。
// 分辨**靠状态而不靠错误文案**：false 之后如果还 `Connected`，那就是这一拍没数据。
// 靠文案匹配的话，哪天把那句话改一个字就会静默失灵。
//
// 线程约束原样继承 `comm::ITransport`：socket 活在**首次 open 的那条线程**，之后只许该线程
// 碰它。也就是说拥有这个传输的 `LinkSession` 必须始终在同一条线程上 poll。
#include "ITransport.h"
#include "TcpServerTransport.h"
#include "LinkSession.h"
#include <QString>
#include <memory>

namespace quartz::app {

// 20261031 ZJH 适配器：把 04通信 的字节传输包成主从会话要的 ILinkTransport，分清「这一拍没数据」与「断了」
class CommLinkTransport final : public link::ILinkTransport {
public:
    // 20261031 ZJH 适配器的超时配置，构造时钳到合法范围
    struct Config {
        // 20260913 ZJH 写超时：半条帧比不发更糟（对端会拿它去凑下一帧的头），所以写要么全出去
        // 要么算失败。1 s 对局域网够宽
        int nWriteTimeoutMs = 1000;
        // 20260913 ZJH 读超时 0 = **不阻塞**。会话是轮询式的，读这里睡一下等于把调用方的
        // 整个节拍拖住；缓冲里有多少就取多少，没有就这一拍不取
        int nReadTimeoutMs = 0;
    };

    // 20261031 ZJH 客户端式（主机连从机）：pInner 是底层 TCP 客户端，cfg 是读写超时
    explicit CommLinkTransport(std::unique_ptr<comm::ITransport> pInner, const Config& cfg = Config{});
    // 20260913 ZJH 监听式（从机那一端）。多一个构造而不是加一个 bool，是因为两者的
    // `isOpen()` 判据**本质不同**：客户端问的是「连上了没有」，而监听端在还没人连进来时
    // 也是「准备好了」的——会话那时正停在 Handshaking 等对方的 Hello，恰好就是该等的状态。
    // 照搬 `TcpServerTransport::isOpen()`（它的判据是「有活动连接」）的话，会话每一拍都会
    // 以为链路断了，于是 close 掉监听、退避、再重新监听——一直在自己踹自己
    explicit CommLinkTransport(std::unique_ptr<comm::TcpServerTransport> pServer, const Config& cfg = Config{});
    ~CommLinkTransport() override;  // 20261031 ZJH 只释放持有的底层传输

    bool open(QString* pErr) override;  // 20261031 ZJH 打开底层传输，失败原因写进 pErr
    void close() override;              // 20261031 ZJH 关掉底层传输，没有底层时什么都不做
    bool isOpen() const override;       // 20261031 ZJH 会话问链路是否可用：监听端在等人连进来也算开着
    bool writeAll(const QByteArray& data, QString* pErr) override;  // 20261031 ZJH 一次写完整帧，按配置的写超时，写不全算失败
    bool readAvailable(QByteArray* pBuf, QString* pErr) override;   // 20261031 ZJH 不阻塞地取缓冲里已有的字节，没数据但仍连着不算错

private:
    std::unique_ptr<comm::ITransport> m_pInner;                     // 20261031 ZJH 底层传输，适配器持有它的所有权
    // 20260913 ZJH 与 m_pInner 指向同一个对象，只是留着问 isListening()。不持有所有权
    comm::TcpServerTransport*         m_pServer = nullptr;
    Config                            m_cfg;                        // 20261031 ZJH 读写超时，构造时已钳过
};

// 20260913 ZJH 主机连从机：TCP 客户端 + 适配器
std::unique_ptr<link::ILinkTransport> makeTcpLinkTransport(const QString& strHost, quint16 nPort,
                                                           int nConnectTimeoutMs = 2000);

// 20260913 ZJH 从机等主机连进来：TCP 监听 + 适配器。nPort 传 0 让系统挑一个空闲端口
// （用例靠它避开端口占用），实际端口用 pBoundPort 取回
std::unique_ptr<link::ILinkTransport> makeTcpLinkAcceptor(quint16 nPort, quint16* pBoundPort = nullptr);

}
