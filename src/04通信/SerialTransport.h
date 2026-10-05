#pragma once
// 20260913 ZJH M4 串口切片：串口传输。语义与两个 TCP 传输**完全一致**（同步 waitForXxx、
// 追加读、幂等开关、失败文案带端口名），差别只在底层换成 QSerialPort。
//
// 线程约束同 TCP：QSerialPort 有线程亲和，只许在创建它的那条线程上用——生产上就是通道线程。
//
// 【与 TCP 的两处实质差异】
// ① **没有「对端断开」这回事**。串口是点对点物理链路，对方掉电时我方读不到数据但 open 依然成立。
//    所以 readAvailable 的失败一律是「读超时」，不像 TCP 还要区分对端断开。
//    真正的断链表现是拔掉 USB 转串口——那时 QSerialPort 会报 ResourceError，这里转成链路断开。
// ② **打开成功不代表对面有人**。TCP 的 connect 成功至少证明对端在监听；串口 open 成功
//    只证明这个 COM 口存在且没被别人占用。所以「首次 open 成功」在串口上比在 TCP 上弱得多，
//    通道那一侧的重连语义不变，但现场排障时要清楚这一点
#include "ITransport.h"
#include <QSerialPort>
#include <memory>

namespace quartz::comm {

struct SerialPortSettings {
    QString strPort;                                   // "COM3" / "/dev/ttyUSB0"
    int     nBaudRate = 9600;
    int     nDataBits = 8;                             // 5–8
    QString strParity = QStringLiteral("none");        // none / even / odd
    QString strStopBits = QStringLiteral("1");         // 1 / 1.5 / 2
    QString strFlowControl = QStringLiteral("none");   // none / hardware / software
};

class SerialTransport final : public ITransport {
public:
    explicit SerialTransport(SerialPortSettings settings);
    ~SerialTransport() override;

    bool      open(QString* pErr) override;
    void      close() override;
    bool      isOpen() const override;
    LinkState state() const override;
    bool      writeAll(const QByteArray& data, int nTimeoutMs, QString* pErr) override;
    bool      readAvailable(QByteArray* pBuf, int nTimeoutMs, QString* pErr) override;
    // 20261005 ZJH BV 复刻 S-FRM-05：清空接收方向（Qt 缓冲 + 驱动缓冲），返回 Qt 缓冲里丢掉的字节数
    qint64    discardInput() override;

    const SerialPortSettings& settings() const { return m_settings; }

    // 20260913 ZJH 三个字符串枚举的转换做成 static：配置解析与本类共用同一套口径，
    // 各写一份迟早改歪一边。认不出的值返回 false，由调用方在**装配期**拒绝——
    // 串口参数配错的表现是收到一堆乱码，比明确报错难查得多
    static bool parityFromText(const QString& s, QSerialPort::Parity* pOut);
    static bool stopBitsFromText(const QString& s, QSerialPort::StopBits* pOut);
    static bool flowControlFromText(const QString& s, QSerialPort::FlowControl* pOut);

private:
    const SerialPortSettings      m_settings;
    std::unique_ptr<QSerialPort>  m_pPort;
};

}   // namespace quartz::comm
