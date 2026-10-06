// 20260913 ZJH M4 串口切片：串口传输实现
#include "SerialTransport.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

bool SerialTransport::parityFromText(const QString& s, QSerialPort::Parity* pOut) {
    const QString t = s.trimmed().toLower();
    if (t.isEmpty() || t == QLatin1String("none")) { *pOut = QSerialPort::NoParity;   return true; }
    if (t == QLatin1String("even"))                { *pOut = QSerialPort::EvenParity; return true; }
    if (t == QLatin1String("odd"))                 { *pOut = QSerialPort::OddParity;  return true; }
    return false;
}

bool SerialTransport::stopBitsFromText(const QString& s, QSerialPort::StopBits* pOut) {
    const QString t = s.trimmed();
    if (t.isEmpty() || t == QLatin1String("1"))   { *pOut = QSerialPort::OneStop;        return true; }
    if (t == QLatin1String("1.5"))                { *pOut = QSerialPort::OneAndHalfStop; return true; }
    if (t == QLatin1String("2"))                  { *pOut = QSerialPort::TwoStop;        return true; }
    return false;
}

bool SerialTransport::flowControlFromText(const QString& s, QSerialPort::FlowControl* pOut) {
    const QString t = s.trimmed().toLower();
    if (t.isEmpty() || t == QLatin1String("none")) { *pOut = QSerialPort::NoFlowControl;       return true; }
    if (t == QLatin1String("hardware"))            { *pOut = QSerialPort::HardwareControl;     return true; }
    if (t == QLatin1String("software"))            { *pOut = QSerialPort::SoftwareControl;     return true; }
    return false;
}

SerialTransport::SerialTransport(SerialPortSettings settings) : m_settings(std::move(settings)) {}

SerialTransport::~SerialTransport() {
    close();   // 20260913 ZJH 析构必须收端口：不关的话这个 COM 口会一直被本进程独占，别的软件打不开
}

bool SerialTransport::open(QString* pErr) {
    if (isOpen()) return true;   // 幂等，与 TCP 同

    if (m_settings.strPort.trimmed().isEmpty()) {
        if (pErr) *pErr = QStringLiteral("串口名为空");   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;
    }

    QSerialPort::Parity      parity{};
    QSerialPort::StopBits    stopBits{};
    QSerialPort::FlowControl flow{};
    if (!parityFromText(m_settings.strParity, &parity)) {
        if (pErr) *pErr = QStringLiteral("串口 %1：校验位「%2」不认识，只接受 none / even / odd")   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
                              .arg(m_settings.strPort, m_settings.strParity);
        return false;
    }
    if (!stopBitsFromText(m_settings.strStopBits, &stopBits)) {
        if (pErr) *pErr = QStringLiteral("串口 %1：停止位「%2」不认识，只接受 1 / 1.5 / 2")   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
                              .arg(m_settings.strPort, m_settings.strStopBits);
        return false;
    }
    if (!flowControlFromText(m_settings.strFlowControl, &flow)) {
        if (pErr) *pErr = QStringLiteral("串口 %1：流控「%2」不认识，只接受 none / hardware / software")   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
                              .arg(m_settings.strPort, m_settings.strFlowControl);
        return false;
    }
    if (m_settings.nDataBits < 5 || m_settings.nDataBits > 8) {
        if (pErr) *pErr = QStringLiteral("串口 %1：数据位 %2 越界，只接受 5–8")   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
                              .arg(m_settings.strPort).arg(m_settings.nDataBits);
        return false;
    }

    m_pPort.reset(new QSerialPort);
    m_pPort->setPortName(m_settings.strPort);
    // 20260913 ZJH 参数必须在 open **之前**设：Qt 的实现里 open 之后再改波特率对某些驱动不生效，
    // 表现是收到一堆乱码而不是报错
    m_pPort->setBaudRate(m_settings.nBaudRate);
    m_pPort->setDataBits(static_cast<QSerialPort::DataBits>(m_settings.nDataBits));
    m_pPort->setParity(parity);
    m_pPort->setStopBits(stopBits);
    m_pPort->setFlowControl(flow);

    if (!m_pPort->open(QIODevice::ReadWrite)) {
        // 20260913 ZJH 文案要带端口名与参数：现场同时接几个串口设备时，
        // 只写「打开失败」既不知道是哪个口，也不知道是不是参数配错
        if (pErr) {
            *pErr = QStringLiteral("打开串口 %1 失败（%2 %3%4%5）：%6")   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
                        .arg(m_settings.strPort)
                        .arg(m_settings.nBaudRate)
                        .arg(m_settings.nDataBits)
                        .arg(m_settings.strParity.left(1).toUpper())
                        .arg(m_settings.strStopBits)
                        .arg(m_pPort->errorString());
        }
        m_pPort.reset();   // 不留半开对象，与 TCP 同
        return false;
    }
    // 20260913 ZJH 打开后清一次收发缓冲：上一次会话遗留的字节会被当成本次应答的开头，
    // 那种错位与「陈旧应答」是同一类病，而且在串口上更常见（没有连接概念，缓冲跨会话残留）
    m_pPort->clear();
    return true;
}

void SerialTransport::close() {
    if (!m_pPort) return;   // 幂等
    if (m_pPort->isOpen()) m_pPort->close();
    m_pPort.reset();
}

bool SerialTransport::isOpen() const {
    return m_pPort && m_pPort->isOpen();
}

LinkState SerialTransport::state() const {
    // 20260913 ZJH 与 TCP 同：本类只产 Offline 与 Connected。
    // Connecting（退避重连中）的语义由 MasterChannel 给出。
    // 注意「Connected」在串口上只意味着**这个口打开着**，不代表对面有人——
    // 串口没有握手，这一点与 TCP 有本质区别
    return isOpen() ? LinkState::Connected : LinkState::Offline;
}

bool SerialTransport::writeAll(const QByteArray& data, int nTimeoutMs, QString* pErr) {
    if (!isOpen()) {
        if (pErr) *pErr = QCoreApplication::translate("SerialTransport", "串口 %1 未打开").arg(m_settings.strPort);
        return false;
    }
    if (data.isEmpty()) return true;

    qint64 nSent = 0;
    while (nSent < data.size()) {
        const qint64 n = m_pPort->write(data.constData() + nSent, data.size() - nSent);
        if (n < 0) {
            if (pErr) *pErr = QCoreApplication::translate("SerialTransport", "串口 %1 写出失败：%2").arg(m_settings.strPort, m_pPort->errorString());
            return false;
        }
        nSent += n;
        if (!m_pPort->waitForBytesWritten(nTimeoutMs)) {
            // 20260913 ZJH 与 TCP 同：部分写出后超时算失败。半条报文比不发更糟——
            // 从站会拿它去凑下一帧的头，而 RTU 靠静默分帧，一条残帧能把后面好几次交换全带歪
            if (pErr) {
                *pErr = QCoreApplication::translate("SerialTransport", "串口 %1 写出超时（已写 %2/%3 字节）：%4")
                            .arg(m_settings.strPort).arg(nSent).arg(data.size()).arg(m_pPort->errorString());
            }
            return false;
        }
    }
    return true;
}

bool SerialTransport::readAvailable(QByteArray* pBuf, int nTimeoutMs, QString* pErr) {
    if (!pBuf) return false;
    if (!isOpen()) {
        if (pErr) *pErr = QCoreApplication::translate("SerialTransport", "串口 %1 未打开").arg(m_settings.strPort);
        return false;
    }

    // 20260913 ZJH 缓冲里已有数据就先取走，理由同 TCP：不先取的话，明明有数据却还去
    // waitForReadyRead 等新数据，会白等满一个超时
    if (m_pPort->bytesAvailable() > 0) {
        pBuf->append(m_pPort->readAll());
        return true;
    }

    if (!m_pPort->waitForReadyRead(nTimeoutMs)) {
        // 20260913 ZJH 串口**没有「对端断开」这回事**（点对点物理链路，对方掉电只表现为收不到数据），
        // 所以这里不像 TCP 那样分两种。真正的断链是拔掉 USB 转串口，那时 QSerialPort 报 ResourceError
        if (m_pPort->error() == QSerialPort::ResourceError) {
            if (pErr) *pErr = QCoreApplication::translate("SerialTransport", "串口 %1 已断开（设备被拔出？）").arg(m_settings.strPort);
            close();   // 20260913 ZJH 主动关掉：设备已经不在了，句柄留着只会让后续每次都失败
            return false;
        }
        if (pErr) *pErr = QCoreApplication::translate("SerialTransport", "串口 %1 读超时（%2 ms）").arg(m_settings.strPort).arg(nTimeoutMs);
        return false;
    }

    pBuf->append(m_pPort->readAll());   // 追加不清空：分帧靠累积
    return true;
}

qint64 SerialTransport::discardInput() {
    if (!isOpen()) return 0;   // 20261005 ZJH 没开就没有可丢的
    const qint64 nDropped = m_pPort->bytesAvailable();   // 20261005 ZJH Qt 缓冲里躺着的字节数（驱动里的数不出来，只清不计）
    // 20261005 ZJH clear(Input) 同时清 Qt 的读缓冲与驱动的接收缓冲（PurgeComm）：串口上「陈旧应答」比 TCP 更常见，
    // BV 发送前清接收队列（BVA.cpp:1090-1094）正是为它
    m_pPort->clear(QSerialPort::Input);
    return nDropped;   // 返回丢弃的字节数
}

}   // namespace quartz::comm
