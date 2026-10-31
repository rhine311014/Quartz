#pragma once
// 20260913 ZJH M4 通信层的传输接口（架构设计 §7.2）。两根正交的轴之一：本文件管「字节怎么送」，
// IProtocol 管「字节长什么样」。一个通道 = 一个传输 × 一个协议。
// 线程约束：实现类的 socket 一律活在通道线程，绝不跨线程访问——Qt 的 QAbstractSocket 有线程亲和，
// 在另一条线程上调它的方法在 Debug 版会直接断言，Release 版是数据竞争
#include <QByteArray>
#include <QString>

namespace quartz::comm {

// 20260913 ZJH 链路状态。三档的含义要分清：
//   Offline    没连上，且当前没有正在进行的重连尝试
//   Connecting 正在退避重连中（由 MasterChannel 的退避定时器驱动，传输自己不产这个状态）
//   Connected  连着
enum class LinkState { Offline, Connecting, Connected };

// 20260913 ZJH 状态名，日志与界面共用一份，避免两处各写一套中文对不上
const char* linkStateName(LinkState state);

// 20261031 ZJH 传输接口：只管把字节送出去、收回来，不认识报文格式，实现类的 socket 只在通道线程里用
class ITransport {
public:
    virtual ~ITransport() = default;  // 20261031 ZJH 虚析构：通道经基类指针持有并销毁具体传输

    // 20260913 ZJH 同步连。已经开着时必须幂等返回 true；失败必须写 pErr（调用方要把原因上屏）
    virtual bool open(QString* pErr) = 0;

    // 20260913 ZJH 幂等：没开过、开过又关过，都不许崩
    virtual void close() = 0;

    virtual bool isOpen() const = 0;  // 20261031 ZJH 链路此刻是否打开可用

    virtual LinkState state() const = 0;  // 20261031 ZJH 当前链路状态，三档含义见上面的枚举说明

    // 20260913 ZJH 把 data 全部写出去才算成功。部分写出后超时算失败——半条报文比不发更糟，
    // PLC 那边会拿它去凑下一帧的头
    virtual bool writeAll(const QByteArray& data, int nTimeoutMs, QString* pErr) = 0;

    // 20260913 ZJH **追加**到 pBuf 尾部，不清空。分帧靠累积缓冲，清空就永远拼不出半包。
    // 返回 true = 这一次读到了至少一个字节；返回 false = 超时或出错，两者都写 pErr（文案要能区分，
    // 因为上层对「对端断开」与「读超时」的处置不同：前者立刻重连，后者按协议超时语义走）
    virtual bool readAvailable(QByteArray* pBuf, int nTimeoutMs, QString* pErr) = 0;

    // 20261005 ZJH BV 复刻 S-FRM-05：丢掉接收方向上已经到了、还没被读走的字节，返回丢了多少字节。
    // 一问一答的通道在**每笔发送之前**调它（BV 在发送前清空接收队列，BVA.cpp:1090-1094）：上一笔超时后
    // 迟到的应答、PLC 多发的重复帧都躺在这里，不清就会被下一笔当成自己的应答——读数「像是对的」只是晚了一拍。
    // 缺省什么都不做（返回 0），只有真有接收缓冲的传输才覆盖；不阻塞（最多零等待地问一次内核）
    virtual qint64 discardInput() { return 0; }

    // 20261012 ZJH Q9a 评审 A-I3 / A-M3：把当前连接（含刚断开、缓冲里还有字节的）已经收进缓冲的字节**追加**到 pBuf，返回读了多少字节。
    // 与 readAvailable 的分别：不看连没连、不等、不收新连接。对端「发完一行就断」时，这一行已经躺在缓冲里，而 readAvailable
    // 见链路断了就不读、重连 / 顶掉旧连接又会把缓冲连同这一行一起扔掉——按行收的上层在判断断线之前先调它。缺省什么都不做（返回 0）
    virtual qint64 readLeftover(QByteArray* pBuf) {
        (void)pBuf;   // 20261012 ZJH 缺省没有缓冲可读
        return 0;     // 20261012 ZJH 读了 0 字节
    }

    // 20261012 ZJH Q9a 评审 A-M3：连接的代号——底层换了一条连接（服务端新连接顶掉旧连接）就变。按行收的上层据此丢掉上一条连接留下的半行，
    // 免得拼到新连接的第一行前面。缺省 0（不换连接或不在乎）
    virtual quint64 linkGeneration() const { return 0; }
};

}   // namespace quartz::comm
