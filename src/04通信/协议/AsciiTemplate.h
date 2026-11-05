#pragma once
// 20260913 ZJH M4-P2 Task8：自定义 ASCII 模板协议。给非 PLC 的上位机、读码枪、老式采集器用，
// 也给「发送结果」节点打报文。
//
// 本协议**有意不支持字读写**：encodeReadWords / encodeWriteWords 交出空报文，两个 decode
// 返回 false 并说明原因。模板描述的是**报文形状**（起止符、分隔符、校验），不是寄存器语义；
// 硬凑一套字读写只会让人误以为它能当 PLC 协议用。
// 它的价值在 frameLength、wrap，以及两个校验算法——从站与发送结果节点都要用。
#include "IProtocol.h"
#include <QtGlobal>

namespace quartz::comm {

// 20260913 ZJH 逐字节异或。起始符之后到结束符之前的那一段
quint8 bccOf(const QByteArray& data);

// 20260913 ZJH CRC-16/MODBUS：初值 0xFFFF，多项式 0xA001（0x8005 的反射），逐字节异或进低位后右移八次。
// 标准检查值：crc16ModbusOf("123456789") == 0x4B37。用例拿这个公认向量钉住——
// 自洽的往返照不出「我和对方算得不一样」，而校验一旦算得不同就完全不通
quint16 crc16ModbusOf(const QByteArray& data);

// 20261031 ZJH ASCII 模板的报文外壳选项：起止符、分隔符、校验种类
struct AsciiTemplateOptions {
    QByteArray strStart;                                   // 起始符，可空（如 STX 0x02）
    QByteArray strEnd = QByteArrayLiteral("\r");           // 结束符，分帧靠它，不许为空
    QByteArray strSep = QByteArrayLiteral(",");            // 字段分隔符，供上层拼载荷时参考
    enum class Checksum { None, Bcc, Crc16 } checksum = Checksum::None;  // 20261031 ZJH 校验种类：不加、BCC、CRC16，缺省不加
};

// 20261031 ZJH 自定义 ASCII 模板协议：只给载荷套外壳、按结束符分帧，有意不支持字读写
class AsciiTemplate final : public IProtocol {
public:
    explicit AsciiTemplate(AsciiTemplateOptions opts);  // 20261031 ZJH 构造：收下选项，结束符为空时兜底成 CR

    // 20260913 ZJH IProtocol 之外多出的公开方法：把载荷包成一条完整报文。
    // 校验与起止符归**通道**加（它持有协议对象），不归发送结果算子加——
    // 算子只产载荷，这样换一种报文外壳不必改算子
    QByteArray wrap(const QByteArray& payload) const;
    // 20260913 ZJH 通道单向发字节时会调它。转给 wrap——本协议的外壳就是起止符加校验
    QByteArray wrapPayload(const QByteArray& payload) const override { return wrap(payload); }

    const AsciiTemplateOptions& options() const { return m_opts; }  // 20261031 ZJH 构造时定下的外壳选项

    QString name() const override { return QStringLiteral("ascii"); }  // 20261031 ZJH 协议代号，与方案配置里的协议类型同名
    int  frameLength(const QByteArray& buf, const Pending& req) const override;  // 20261031 ZJH 按结束符分帧，帧长含结束符本身
    QByteArray encodeReadWords(const QString& strAddr, int nCount) const override;  // 20261031 ZJH 有意不支持，恒返回空报文
    // 20261031 ZJH 有意不支持，恒返回假并说明原因
    bool decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const override;
    // 20261031 ZJH 有意不支持，恒返回空报文
    QByteArray encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const override;
    bool decodeWriteAck(const QByteArray& frame, QString* pErr) const override;     // 20261031 ZJH 有意不支持，恒返回假并说明原因
    int  maxWordsPerRequest() const override { return 0; }   // 不支持字读写，故为 0

private:
    AsciiTemplateOptions m_opts;  // 20261031 ZJH 外壳选项，结束符已兜底非空
};

}   // namespace quartz::comm
