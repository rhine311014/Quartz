#pragma once
// 20260913 ZJH M4-P2 Task9：假 PLC 测试夹具。本机 TCP 服务端，按三种方言应答，并能主动注入故障。
//
// 它**自己维护一片寄存器**，读写都落到那片上，所以「写进去再读回来」是真往返而不是回声——
// 回声式的假设备能让编码与解码一起错却照样对上，那种用例是假绿。
//
// 线程：内部起自己的 QThread 跑事件循环，socket 活在那条线程；对外的方法全部加锁，
// 可以从用例线程随便调。这一点是必须的——被测的 MasterChannel 用的是阻塞 waitForXxx，
// 它不跑完整事件循环，假 PLC 与它同线程的话信号永远派发不到（TestTransport 里踩过）。
//
// 它属于测试夹具，不进生产库：放在 src/tests 下，只被 quartz_tests 编译
#include <QByteArray>
#include <QMutex>
#include <QString>
#include <QVector>
#include <QtGlobal>
#include <atomic>
#include <memory>

namespace quartz::test {

class FakePlc {
public:
    enum class Dialect { ModbusTcp, Mc3e, PcLink };

    explicit FakePlc(Dialect dialect, int nRegisters = 1024);
    ~FakePlc();

    FakePlc(const FakePlc&) = delete;
    FakePlc& operator=(const FakePlc&) = delete;

    bool    listen(QString* pErr);   // 20260913 ZJH 端口由 OS 挑，用例不必操心占用
    quint16 port() const;
    void    stop();

    // ---- 故障注入 ----
    void dropNow();                       // 主动断开当前连接（拔网线）
    void setSilent(bool b);               // 收下请求但不应答（PLC 卡死 / 报文丢失）
    void setSplitFrames(bool b);          // 应答拆两半发，中间隔一拍（半包）
    void setCoalesceFrames(bool b);       // 一次 write 里塞两帧（粘包）
    void setExceptionCode(int n);         // 非 0 时一律回异常应答（PLC 报错）

    // ---- 观测与预置 ----
    int              requestCount() const;
    QVector<quint16> peek(int nAddr, int nCount) const;
    void             poke(int nAddr, const QVector<quint16>& words);

private:
    class Impl;
    std::unique_ptr<Impl> m_pImpl;
};

}   // namespace quartz::test
