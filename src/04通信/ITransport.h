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

class ITransport {
public:
    virtual ~ITransport() = default;

    // 20260913 ZJH 同步连。已经开着时必须幂等返回 true；失败必须写 pErr（调用方要把原因上屏）
    virtual bool open(QString* pErr) = 0;

    // 20260913 ZJH 幂等：没开过、开过又关过，都不许崩
    virtual void close() = 0;

    virtual bool isOpen() const = 0;

    virtual LinkState state() const = 0;

    // 20260913 ZJH 把 data 全部写出去才算成功。部分写出后超时算失败——半条报文比不发更糟，
    // PLC 那边会拿它去凑下一帧的头
    virtual bool writeAll(const QByteArray& data, int nTimeoutMs, QString* pErr) = 0;

    // 20260913 ZJH **追加**到 pBuf 尾部，不清空。分帧靠累积缓冲，清空就永远拼不出半包。
    // 返回 true = 这一次读到了至少一个字节；返回 false = 超时或出错，两者都写 pErr（文案要能区分，
    // 因为上层对「对端断开」与「读超时」的处置不同：前者立刻重连，后者按协议超时语义走）
    virtual bool readAvailable(QByteArray* pBuf, int nTimeoutMs, QString* pErr) = 0;
};

}   // namespace quartz::comm
