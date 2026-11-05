// 20260913 ZJH M4 串口切片：串口传输实现
#include "SerialTransport.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

// 20261031 ZJH 校验位文本转枚举：空或 none 为无校验，认不出返回假
bool SerialTransport::parityFromText(const QString& s, QSerialPort::Parity* pOut) {
    const QString t = s.trimmed().toLower();  // 20261031 ZJH 去空白并转小写，大小写不敏感
    if (t.isEmpty() || t == QLatin1String("none")) { *pOut = QSerialPort::NoParity;   return true; }  // 20261031 ZJH 空或 none：无校验
    if (t == QLatin1String("even"))                { *pOut = QSerialPort::EvenParity; return true; }  // 20261031 ZJH 偶校验
    if (t == QLatin1String("odd"))                 { *pOut = QSerialPort::OddParity;  return true; }  // 20261031 ZJH 奇校验
    return false;  // 20261031 ZJH 认不出的写法
}

// 20261031 ZJH 停止位文本转枚举：空或 1 为一位，认不出返回假
bool SerialTransport::stopBitsFromText(const QString& s, QSerialPort::StopBits* pOut) {
    const QString t = s.trimmed();  // 20261031 ZJH 只去空白，数字写法无大小写之分
    if (t.isEmpty() || t == QLatin1String("1"))   { *pOut = QSerialPort::OneStop;        return true; }  // 20261031 ZJH 空或 1：一位停止位
    if (t == QLatin1String("1.5"))                { *pOut = QSerialPort::OneAndHalfStop; return true; }  // 20261031 ZJH 一位半停止位
    if (t == QLatin1String("2"))                  { *pOut = QSerialPort::TwoStop;        return true; }  // 20261031 ZJH 两位停止位
    return false;  // 20261031 ZJH 认不出的写法
}

// 20261031 ZJH 流控文本转枚举：空或 none 为无流控，认不出返回假
bool SerialTransport::flowControlFromText(const QString& s, QSerialPort::FlowControl* pOut) {
    const QString t = s.trimmed().toLower();  // 20261031 ZJH 去空白并转小写，大小写不敏感
    if (t.isEmpty() || t == QLatin1String("none")) { *pOut = QSerialPort::NoFlowControl;       return true; }  // 20261031 ZJH 空或 none：无流控
    if (t == QLatin1String("hardware"))            { *pOut = QSerialPort::HardwareControl;     return true; }  // 20261031 ZJH 硬件流控（RTS / CTS）
    if (t == QLatin1String("software"))            { *pOut = QSerialPort::SoftwareControl;     return true; }  // 20261031 ZJH 软件流控（XON / XOFF）
    return false;  // 20261031 ZJH 认不出的写法
}

SerialTransport::SerialTransport(SerialPortSettings settings) : m_settings(std::move(settings)) {}  // 20261031 ZJH 构造：只记下串口参数，open 时才建串口对象

// 20261031 ZJH 析构：对象销毁时串口必须跟着关掉
SerialTransport::~SerialTransport() {
    close();   // 20260913 ZJH 析构必须收端口：不关的话这个 COM 口会一直被本进程独占，别的软件打不开
}

// 20261031 ZJH 打开串口：先校验各项参数，再新建串口对象、设参数、打开并清掉残留字节
bool SerialTransport::open(QString* pErr) {
    if (isOpen()) return true;   // 幂等，与 TCP 同

    if (m_settings.strPort.trimmed().isEmpty()) {    // 20261031 ZJH 没配串口名，无从打开
        if (pErr) *pErr = QStringLiteral("串口名为空");   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;  // 20261031 ZJH 参数错，不打开
    }

    QSerialPort::Parity      parity{};  // 20261031 ZJH 校验位枚举，下面由文本转出
    QSerialPort::StopBits    stopBits{};  // 20261031 ZJH 停止位枚举，下面由文本转出
    QSerialPort::FlowControl flow{};      // 20261031 ZJH 流控枚举，下面由文本转出
    if (!parityFromText(m_settings.strParity, &parity)) {  // 20261031 ZJH 校验位写法认不出就拒绝打开
        if (pErr) *pErr = QStringLiteral("串口 %1：校验位「%2」不认识，只接受 none / even / odd")   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
                              .arg(m_settings.strPort, m_settings.strParity);
        return false;  // 20261031 ZJH 参数错，不打开
    }
    if (!stopBitsFromText(m_settings.strStopBits, &stopBits)) {                // 20261031 ZJH 停止位写法认不出就拒绝打开
        if (pErr) *pErr = QStringLiteral("串口 %1：停止位「%2」不认识，只接受 1 / 1.5 / 2")   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
                              .arg(m_settings.strPort, m_settings.strStopBits);
        return false;  // 20261031 ZJH 参数错，不打开
    }
    if (!flowControlFromText(m_settings.strFlowControl, &flow)) {  // 20261031 ZJH 流控写法认不出就拒绝打开
        if (pErr) *pErr = QStringLiteral("串口 %1：流控「%2」不认识，只接受 none / hardware / software")   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
                              .arg(m_settings.strPort, m_settings.strFlowControl);
        return false;  // 20261031 ZJH 参数错，不打开
    }
    if (m_settings.nDataBits < 5 || m_settings.nDataBits > 8) {       // 20261031 ZJH 数据位只接受 5 到 8
        if (pErr) *pErr = QStringLiteral("串口 %1：数据位 %2 越界，只接受 5–8")   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
                              .arg(m_settings.strPort).arg(m_settings.nDataBits);
        return false;  // 20261031 ZJH 参数错，不打开
    }

    m_pPort.reset(new QSerialPort);  // 20261031 ZJH 每次新建串口对象，万一还留着旧对象就整个换掉
    m_pPort->setPortName(m_settings.strPort);  // 20261031 ZJH 指定要打开的串口名
    // 20260913 ZJH 参数必须在 open **之前**设：Qt 的实现里 open 之后再改波特率对某些驱动不生效，
    // 表现是收到一堆乱码而不是报错
    m_pPort->setBaudRate(m_settings.nBaudRate);
    m_pPort->setDataBits(static_cast<QSerialPort::DataBits>(m_settings.nDataBits));  // 20261031 ZJH 数据位
    m_pPort->setParity(parity);  // 20261031 ZJH 校验位
    m_pPort->setStopBits(stopBits);  // 20261031 ZJH 停止位
    m_pPort->setFlowControl(flow);   // 20261031 ZJH 流控

    if (!m_pPort->open(QIODevice::ReadWrite)) {  // 20261031 ZJH 以读写方式打开，被占用或不存在都会失败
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
        return false;      // 20261031 ZJH 打开失败
    }
    // 20260913 ZJH 打开后清一次收发缓冲：上一次会话遗留的字节会被当成本次应答的开头，
    // 那种错位与「陈旧应答」是同一类病，而且在串口上更常见（没有连接概念，缓冲跨会话残留）
    m_pPort->clear();
    return true;  // 20261031 ZJH 已打开且缓冲已清
}

// 20261031 ZJH 关掉并销毁串口对象，可重复调用
void SerialTransport::close() {
    if (!m_pPort) return;   // 幂等
    if (m_pPort->isOpen()) m_pPort->close();  // 20261031 ZJH 开着才需要关
    m_pPort.reset();        // 20261031 ZJH 销毁串口对象，下次 open 重新创建
}

// 20261031 ZJH 有串口对象且已打开才算开着
bool SerialTransport::isOpen() const {
    return m_pPort && m_pPort->isOpen();  // 20261031 ZJH 返回是否开着
}

// 20261031 ZJH 链路状态：串口开着为 Connected，否则 Offline
LinkState SerialTransport::state() const {
    // 20260913 ZJH 与 TCP 同：本类只产 Offline 与 Connected。
    // Connecting（退避重连中）的语义由 MasterChannel 给出。
    // 注意「Connected」在串口上只意味着**这个口打开着**，不代表对面有人——
    // 串口没有握手，这一点与 TCP 有本质区别
    return isOpen() ? LinkState::Connected : LinkState::Offline;
}

// 20261031 ZJH 把整段 data 写到串口并等它刷出，部分写出或超时都算失败
bool SerialTransport::writeAll(const QByteArray& data, int nTimeoutMs, QString* pErr) {
    if (!isOpen()) {  // 20261031 ZJH 没打开不能写
        // 20261031 ZJH 报串口未打开，带上端口名
        if (pErr) *pErr = QCoreApplication::translate("SerialTransport", "串口 %1 未打开").arg(m_settings.strPort);
        return false;  // 20261031 ZJH 没写出去
    }
    if (data.isEmpty()) return true;  // 20261031 ZJH 空报文不算错，直接成功

    qint64 nSent = 0;                 // 20261031 ZJH 已写出的字节数
    while (nSent < data.size()) {     // 20261031 ZJH 直到全部字节都写出才退出
        const qint64 n = m_pPort->write(data.constData() + nSent, data.size() - nSent);  // 20261031 ZJH 把剩余部分交给串口，返回它收下的字节数，负数是出错
        if (n < 0) {                  // 20261031 ZJH 串口报错，写不下去
            // 20261031 ZJH 报写出失败，带端口名与串口错误描述
            if (pErr) *pErr = QCoreApplication::translate("SerialTransport", "串口 %1 写出失败：%2").arg(m_settings.strPort, m_pPort->errorString());
            return false;             // 20261031 ZJH 写出失败
        }
        nSent += n;                   // 20261031 ZJH 累计已写字节数
        if (!m_pPort->waitForBytesWritten(nTimeoutMs)) {  // 20261031 ZJH 等这一轮真正刷出，超时算失败
            // 20260913 ZJH 与 TCP 同：部分写出后超时算失败。半条报文比不发更糟——
            // 从站会拿它去凑下一帧的头，而 RTU 靠静默分帧，一条残帧能把后面好几次交换全带歪
            if (pErr) {
                // 20261031 ZJH 报写出超时，带端口名、已写与总字节数及串口错误
                *pErr = QCoreApplication::translate("SerialTransport", "串口 %1 写出超时（已写 %2/%3 字节）：%4")
                            .arg(m_settings.strPort).arg(nSent).arg(data.size()).arg(m_pPort->errorString());
            }
            return false;  // 20261031 ZJH 部分写出也算失败
        }
    }
    return true;           // 20261031 ZJH 全部写出且已刷出
}

// 20261031 ZJH 读一次：缓冲里有数据就直接取，否则限时等新数据，读到的追加到 pBuf 尾部
bool SerialTransport::readAvailable(QByteArray* pBuf, int nTimeoutMs, QString* pErr) {
    if (!pBuf) return false;  // 20261031 ZJH 防御：调用方传空指针直接失败
    if (!isOpen()) {          // 20261031 ZJH 没打开不读
        // 20261031 ZJH 报串口未打开，带上端口名
        if (pErr) *pErr = QCoreApplication::translate("SerialTransport", "串口 %1 未打开").arg(m_settings.strPort);
        return false;         // 20261031 ZJH 没读到
    }

    // 20260913 ZJH 缓冲里已有数据就先取走，理由同 TCP：不先取的话，明明有数据却还去
    // waitForReadyRead 等新数据，会白等满一个超时
    if (m_pPort->bytesAvailable() > 0) {
        pBuf->append(m_pPort->readAll());  // 20261031 ZJH 把缓冲里已有的全部追加到 pBuf
        return true;                       // 20261031 ZJH 这次读到了数据
    }

    if (!m_pPort->waitForReadyRead(nTimeoutMs)) {  // 20261031 ZJH 限时等新数据，超时或设备被拔都进这里
        // 20260913 ZJH 串口**没有「对端断开」这回事**（点对点物理链路，对方掉电只表现为收不到数据），
        // 所以这里不像 TCP 那样分两种。真正的断链是拔掉 USB 转串口，那时 QSerialPort 报 ResourceError
        if (m_pPort->error() == QSerialPort::ResourceError) {
            // 20261031 ZJH 报串口已断开，提示可能是设备被拔出
            if (pErr) *pErr = QCoreApplication::translate("SerialTransport", "串口 %1 已断开（设备被拔出？）").arg(m_settings.strPort);
            close();   // 20260913 ZJH 主动关掉：设备已经不在了，句柄留着只会让后续每次都失败
            return false;  // 20261031 ZJH 没读到，链路已断
        }
        // 20261031 ZJH 其余情况一律按读超时报，带端口名与等的毫秒数
        if (pErr) *pErr = QCoreApplication::translate("SerialTransport", "串口 %1 读超时（%2 ms）").arg(m_settings.strPort).arg(nTimeoutMs);
        return false;                   // 20261031 ZJH 没读到，原因已写进 pErr
    }

    pBuf->append(m_pPort->readAll());   // 追加不清空：分帧靠累积
    return true;                        // 20261031 ZJH 读到了至少一个字节
}

// 20261031 ZJH 清空接收方向，返回从 Qt 缓冲里丢掉的字节数
qint64 SerialTransport::discardInput() {
    if (!isOpen()) return 0;   // 20261005 ZJH 没开就没有可丢的
    const qint64 nDropped = m_pPort->bytesAvailable();   // 20261005 ZJH Qt 缓冲里躺着的字节数（驱动里的数不出来，只清不计）
    // 20261005 ZJH clear(Input) 同时清 Qt 的读缓冲与驱动的接收缓冲（PurgeComm）：串口上「陈旧应答」比 TCP 更常见，
    // BV 发送前清接收队列（BVA.cpp:1090-1094）正是为它
    m_pPort->clear(QSerialPort::Input);
    return nDropped;   // 返回丢弃的字节数
}

}   // namespace quartz::comm
