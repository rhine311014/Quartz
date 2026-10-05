#pragma once
// 20260913 ZJH M4-P2 Task5：Modbus TCP 协议。最通用的工业协议，也是本切片从站形态的载体。
//
// MBAP 头 7 字节，全部**大端**：事务号 2、协议号 2（恒 0）、长度 2、单元号 1。
// 长度字段计的是「单元号 + PDU」的字节数，即 1 + pdu.size()——**不含它自己前面的 6 个字节**，
// 所以 frameLength 是 6 + 长度而不是 7 + 长度。这一处最容易差一。
//
// 功能码只做三个：FC03 读保持寄存器、FC06 写单个、FC16 写多个。线圈与离散量区 v1 不做。
#include "IProtocol.h"
#include <QtGlobal>

namespace quartz::comm {

class ModbusTcp final : public IProtocol {
public:
    // 20260913 ZJH bForceFc16：有些老 PLC 只认 FC16 不认 FC06，打开后单字也走 FC16
    explicit ModbusTcp(quint8 nUnitId = 1, bool bForceFc16 = false);

    QString name() const override { return QStringLiteral("modbusTcp"); }
    int  frameLength(const QByteArray& buf, const Pending& req) const override;
    QByteArray encodeReadWords(const QString& strAddr, int nCount) const override;
    bool decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const override;
    QByteArray encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const override;
    bool decodeWriteAck(const QByteArray& frame, QString* pErr) const override;
    // 20260913 ZJH 读上限 125、写上限 123，返回**较小**的 123：这个值给调用方拆分长请求用，取小才两边都安全
    int  maxWordsPerRequest() const override { return 123; }
    // 20261005 ZJH BV 复刻 P1-2（错误分类）：功能码最高位置 1 的异常应答 = PLC 明确拒绝
    bool isRejectFrame(const QByteArray& frame) const override;

    quint8 unitId() const { return m_nUnitId; }

    // 20260913 ZJH 两个 MBAP 工具做成 static：从站通道与假 PLC 夹具都要拼/拆同样的头，
    // 各写一份迟早改歪一边。**从站与主站共用同一份 MBAP 实现**，这也是「两边对同一份报文规格
    // 理解一致」的保证——若各写各的解析器，两边一起错也照样能互通
    static QByteArray buildMbap(quint16 nTransId, quint8 nUnitId, const QByteArray& pdu);
    static bool       parseMbap(const QByteArray& frame, quint16* pTransId, quint8* pUnitId,
                                QByteArray* pPdu, QString* pErr);
    // 20260913 ZJH 异常码 → 中文说明。从站要用它拼错误应答，主站要用它写错误文案
    static QString    exceptionText(quint8 nCode);

private:
    const quint8    m_nUnitId;
    const bool      m_bForceFc16;
    // 20260913 ZJH 事务号是本协议**唯一**的状态。每次编码自增并回绕，用 mutable 让接口保持 const。
    // 解码时**不校验**它：通道是严格串行的一问一答，校验只会在半包恢复后制造假失败
    mutable quint16 m_nTransId = 0;
};

}   // namespace quartz::comm
