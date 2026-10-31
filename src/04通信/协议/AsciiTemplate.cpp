// 20260913 ZJH M4-P2 Task8：自定义 ASCII 模板协议实现
#include "AsciiTemplate.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

// 20261031 ZJH BCC 校验：逐字节异或
quint8 bccOf(const QByteArray& data) {
    quint8 nBcc = 0;  // 20261031 ZJH 异或累积值，从 0 起
    for (char c : data) nBcc ^= static_cast<quint8>(c);   // 逐字节异或，空输入得 0
    return nBcc;      // 20261031 ZJH 返回 BCC 校验值
}

// 20261031 ZJH CRC-16/MODBUS：初值 0xFFFF，逐位右移，多项式 0xA001
quint16 crc16ModbusOf(const QByteArray& data) {
    quint16 nCrc = 0xFFFF;                                 // 初值。空输入原样返回它
    for (char c : data) {  // 20261031 ZJH 逐字节并入
        nCrc ^= static_cast<quint8>(c);                    // 异或进**低位**字节，不是高位
        for (int i = 0; i < 8; ++i) {                      // 20261031 ZJH 每个字节处理 8 位
            // 20260913 ZJH 先判最低位再右移。多项式 0xA001 是 0x8005 的位反射，
            // 与「右移」这个方向配套；写成左移配 0x8005 是另一套 CRC（CCITT 族），结果完全不同
            if (nCrc & 0x0001) {
                nCrc = static_cast<quint16>((nCrc >> 1) ^ 0xA001);  // 20261031 ZJH 最低位为 1：右移后异或多项式
            } else {  // 20261031 ZJH 最低位为 0：只右移
                nCrc = static_cast<quint16>(nCrc >> 1);             // 20261031 ZJH 右移一位
            }
        }
    }
    return nCrc;  // 20261031 ZJH 返回 16 位校验值
}

// 20261031 ZJH 构造：收下外壳选项
AsciiTemplate::AsciiTemplate(AsciiTemplateOptions opts) : m_opts(std::move(opts)) {
    // 20260913 ZJH 结束符是分帧的唯一依据，空的话 frameLength 永远返回 -1、读循环必然超时。
    // 与其让现场去查「为什么每条都超时」，不如在这里兜底成 \r
    if (m_opts.strEnd.isEmpty()) m_opts.strEnd = QByteArrayLiteral("\r");
}

// 20261031 ZJH 把载荷包成完整报文：起始符、载荷、按选项加的校验、结束符
QByteArray AsciiTemplate::wrap(const QByteArray& payload) const {
    QByteArray out;  // 20261031 ZJH 拼好的报文
    // 20261031 ZJH 预留起始符、载荷、至多 4 位校验与结束符的长度
    out.reserve(m_opts.strStart.size() + payload.size() + 4 + m_opts.strEnd.size());
    out.append(m_opts.strStart);  // 20261031 ZJH 起始符，可空
    out.append(payload);          // 20261031 ZJH 载荷原样
    // 20260913 ZJH 校验算的是**起始符之后、结束符之前**那一段，也就是载荷本身。
    // 把起始符也算进去是常见错误：多数现场协议的约定是不含起止符
    switch (m_opts.checksum) {
        case AsciiTemplateOptions::Checksum::Bcc:  // 20261031 ZJH BCC：两位大写十六进制
            // 20261031 ZJH 追加载荷 BCC 的两位大写十六进制文本
            out.append(QStringLiteral("%1").arg(bccOf(payload), 2, 16, QLatin1Char('0')).toUpper().toLatin1());
            break;
        case AsciiTemplateOptions::Checksum::Crc16:  // 20261031 ZJH CRC16：四位大写十六进制
            // 20260913 ZJH 四位大写十六进制，**高位在前**（就是这个 16 位值的常规书写顺序）
            out.append(QStringLiteral("%1").arg(crc16ModbusOf(payload), 4, 16, QLatin1Char('0')).toUpper().toLatin1());
            break;
        case AsciiTemplateOptions::Checksum::None:  // 20261031 ZJH 不加校验
        default:  // 20261031 ZJH 其余取值同样不加
            break;
    }
    out.append(m_opts.strEnd);  // 20261031 ZJH 结束符
    return out;                 // 20261031 ZJH 返回整条报文
}

// 20261031 ZJH 按结束符分帧：帧长含结束符本身，还没收到返回 -1
int AsciiTemplate::frameLength(const QByteArray& buf, const Pending&) const {
    const qsizetype nIdx = buf.indexOf(m_opts.strEnd);   // 20260929 ZJH 结束符在缓冲里的位置，-1 = 还没收到
    // 20260929 ZJH 规范审查 P1-1：接口按 int 报帧长；接收缓冲每次请求前清空、只在一个请求的超时窗口内累积，
    // 帧长远在 int 范围内，显式转换
    return nIdx < 0 ? -1 : static_cast<int>(nIdx + m_opts.strEnd.size());
}

// 20261031 ZJH 有意不支持字读：恒返回空报文
QByteArray AsciiTemplate::encodeReadWords(const QString&, int) const {
    return QByteArray();   // 20260913 ZJH 有意不支持，见头文件
}

// 20261031 ZJH 有意不支持字读：恒返回假并说明原因
bool AsciiTemplate::decodeReadWords(const QByteArray&, int, QVector<quint16>*, QString* pErr) const {
    // 20261031 ZJH 报不支持字读写，指向发送结果节点
    if (pErr) *pErr = QCoreApplication::translate("AsciiTemplate", "ASCII 模板协议不支持字读写，请用发送结果节点");
    return false;  // 20261031 ZJH 不支持
}

// 20261031 ZJH 有意不支持字写：恒返回空报文
QByteArray AsciiTemplate::encodeWriteWords(const QString&, const QVector<quint16>&) const {
    return QByteArray();  // 20261031 ZJH 空报文，调用方据此报编码失败
}

// 20261031 ZJH 有意不支持写应答解码：恒返回假并说明原因
bool AsciiTemplate::decodeWriteAck(const QByteArray&, QString* pErr) const {
    // 20261031 ZJH 报不支持字读写，指向发送结果节点
    if (pErr) *pErr = QCoreApplication::translate("AsciiTemplate", "ASCII 模板协议不支持字读写，请用发送结果节点");
    return false;  // 20261031 ZJH 不支持
}

}   // namespace quartz::comm
