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

// 20261031 ZJH Modbus TCP 协议：只管报文的编码、解码与分帧，字节怎么收发归传输层
class ModbusTcp final : public IProtocol {
public:
    // 20260913 ZJH bForceFc16：有些老 PLC 只认 FC16 不认 FC06，打开后单字也走 FC16
    explicit ModbusTcp(quint8 nUnitId = 1, bool bForceFc16 = false);

    QString name() const override { return QStringLiteral("modbusTcp"); }  // 20261031 ZJH 协议名，与方案配置里的协议类型「modbusTcp」同名
    int  frameLength(const QByteArray& buf, const Pending& req) const override;  // 20261031 ZJH 按 MBAP 长度字段分帧，读写应答同一规则，不够一帧返回 -1
    QByteArray encodeReadWords(const QString& strAddr, int nCount) const override;  // 20261031 ZJH 编 FC03 读请求，地址非法或字数不在 1 到 125 返回空，编成才自增事务号
    // 20261031 ZJH 解 FC03 读应答：异常应答报出原始异常码，功能码不是 03 或字节数不等于请求字数的两倍都算失败
    bool decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const override;
    // 20261031 ZJH 编一笔写请求：单字走 FC06，多字或开了强制 FC16 走 FC16。地址非法、没有数据或超过 123 字返回空，编成才自增事务号并记下本笔供核写应答回显
    QByteArray encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const override;
    bool decodeWriteAck(const QByteArray& frame, QString* pErr) const override;     // 20261031 ZJH 解写应答：认 FC06 / FC16，开了迟到应答防护且编过写请求时还核回显
    // 20260913 ZJH 读上限 125、写上限 123，返回**较小**的 123：这个值给调用方拆分长请求用，取小才两边都安全
    int  maxWordsPerRequest() const override { return 123; }
    // 20261005 ZJH BV 复刻 P1-2（错误分类）：功能码最高位置 1 的异常应答 = PLC 明确拒绝
    bool isRejectFrame(const QByteArray& frame) const override;
    // 20261029 ZJH 全仓审核 A4-2：应答的事务号等于最近一次编出的请求的才算本笔的；不等 = 上一笔超时后迟到的应答，通道丢掉接着收
    bool answersLastRequest(const QByteArray& frame) const override;
    // 20261029 ZJH 主控收窄影响面：事务号与写回显只在开了防护（通道 keepLinkOnTimeout）时核，缺省不核（同原行为）
    void setLateReplyGuard(bool bOn) override { m_bLateReplyGuard = bOn; }

    quint8 unitId() const { return m_nUnitId; }  // 20261031 ZJH 构造时给定的单元号，构造后不变

    // 20260913 ZJH 两个 MBAP 工具做成 static：从站通道与假 PLC 夹具都要拼/拆同样的头，
    // 各写一份迟早改歪一边。**从站与主站共用同一份 MBAP 实现**，这也是「两边对同一份报文规格
    // 理解一致」的保证——若各写各的解析器，两边一起错也照样能互通
    static QByteArray buildMbap(quint16 nTransId, quint8 nUnitId, const QByteArray& pdu);
    // 20261031 ZJH 拆 MBAP 头：长度字段至少为 1 且实收字节够数才成功，拆出事务号、单元号与 PDU，不要的出参传空指针
    static bool       parseMbap(const QByteArray& frame, quint16* pTransId, quint8* pUnitId,
                                QByteArray* pPdu, QString* pErr);
    // 20260913 ZJH 异常码 → 中文说明。从站要用它拼错误应答，主站要用它写错误文案
    static QString    exceptionText(quint8 nCode);

private:
    const quint8    m_nUnitId;  // 20261031 ZJH 单元号：每笔请求 MBAP 头的末字节
    const bool      m_bForceFc16;  // 20261031 ZJH 真 = 单字写也走 FC16，给不认 FC06 的老 PLC
    // 20260913 ZJH 事务号是本协议**唯一**的状态。每次编码自增并回绕，用 mutable 让接口保持 const。
    // 解码时**不校验**它：通道是严格串行的一问一答，校验只会在半包恢复后制造假失败
    // 20261029 ZJH 全仓审核 A4-2：上一句的前提在「超时不断链」口径（10-05 BV 复刻加的）下不成立了——上一笔超时后迟到的应答可能落在
    // 本笔发出之后。解码仍不核它，改由 answersLastRequest 在**分帧之后**核：不等的那一帧通道丢掉接着收（不是当场判本笔失败），
    // 所以不会制造假失败
    mutable quint16 m_nTransId = 0;
    // 20261029 ZJH 全仓审核 A4-2：最近一次编出的写请求。写应答要回显它的功能码、起址与「数量（FC16）/ 值（FC06）」，
    // 对不上就是别的写的应答。只在通道线程里碰（同 m_nTransId）；没编过写的对象（用例直接解码）只核功能码，同原行为
    mutable bool    m_bHasLastWrite = false;   // 20261029 ZJH 编过写请求没有
    mutable quint8  m_nLastWriteFc = 0;        // 20261029 ZJH 功能码 0x06 / 0x10
    mutable quint16 m_nLastWriteAddr = 0;      // 20261029 ZJH 起址
    mutable quint16 m_nLastWriteArg = 0;       // 20261029 ZJH FC16 的数量 / FC06 的值
    // 20261029 ZJH 主控收窄影响面：迟到应答防护开没开（通道在工作线程起来之前设一次，之后只在通道线程里读）。
    // 关（缺省）：answersLastRequest 恒真、写应答只核功能码，与 10-29 之前逐字相同
    bool            m_bLateReplyGuard = false;
};

}   // namespace quartz::comm
