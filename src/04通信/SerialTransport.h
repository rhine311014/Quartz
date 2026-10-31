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

// 20261031 ZJH 串口参数：端口名、波特率、数据位，以及校验位 / 停止位 / 流控的文本写法
struct SerialPortSettings {
    QString strPort;                                   // "COM3" / "/dev/ttyUSB0"
    int     nBaudRate = 9600;  // 20261031 ZJH 波特率
    int     nDataBits = 8;                             // 5–8
    QString strParity = QStringLiteral("none");        // none / even / odd
    QString strStopBits = QStringLiteral("1");         // 1 / 1.5 / 2
    QString strFlowControl = QStringLiteral("none");   // none / hardware / software
};

// 20261031 ZJH 串口传输：语义与 TCP 传输一致，底层换成 QSerialPort，没有「对端断开」
class SerialTransport final : public ITransport {
public:
    explicit SerialTransport(SerialPortSettings settings);  // 20261031 ZJH 构造：只记下串口参数，不打开
    ~SerialTransport() override;  // 20261031 ZJH 析构时关掉串口，释放 COM 口

    bool      open(QString* pErr) override;                 // 20261031 ZJH 按参数打开串口，参数不认识或打不开都失败
    void      close() override;   // 20261031 ZJH 关掉串口，可重复调
    bool      isOpen() const override;                      // 20261031 ZJH 串口句柄是否开着（不代表对面有设备）
    LinkState state() const override;                       // 20261031 ZJH 只给 Offline / Connected 两档
    bool      writeAll(const QByteArray& data, int nTimeoutMs, QString* pErr) override;  // 20261031 ZJH 整段写出并等刷出才算成功
    bool      readAvailable(QByteArray* pBuf, int nTimeoutMs, QString* pErr) override;   // 20261031 ZJH 读一次，追加到 pBuf 尾部
    // 20261005 ZJH BV 复刻 S-FRM-05：清空接收方向（Qt 缓冲 + 驱动缓冲），返回 Qt 缓冲里丢掉的字节数
    qint64    discardInput() override;

    const SerialPortSettings& settings() const { return m_settings; }  // 20261031 ZJH 构造时给的串口参数

    // 20260913 ZJH 三个字符串枚举的转换做成 static：配置解析与本类共用同一套口径，
    // 各写一份迟早改歪一边。认不出的值返回 false，由调用方在**装配期**拒绝——
    // 串口参数配错的表现是收到一堆乱码，比明确报错难查得多
    static bool parityFromText(const QString& s, QSerialPort::Parity* pOut);
    static bool stopBitsFromText(const QString& s, QSerialPort::StopBits* pOut);  // 20261031 ZJH 停止位文本转枚举，认不出返回假
    static bool flowControlFromText(const QString& s, QSerialPort::FlowControl* pOut);  // 20261031 ZJH 流控文本转枚举，认不出返回假

private:
    const SerialPortSettings      m_settings;  // 20261031 ZJH 构造时定下的串口参数
    std::unique_ptr<QSerialPort>  m_pPort;     // 20261031 ZJH 串口对象，open 时新建、close 时销毁
};

}   // namespace quartz::comm
