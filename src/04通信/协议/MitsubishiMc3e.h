#pragma once
// 20260913 ZJH M4-P2 Task6：三菱 MC 协议 3E 帧（二进制）。
//
// 【最容易错的两处，实现与用例都要盯住】
// ① **副头之后的多字节字段一律小端**。刚写完 Modbus（全大端）接着写这个，最容易顺手写成大端。
// ② **请求数据长算的是「它自己之后」的字节数**，不含头部那 9 个字节。
//
// 请求头 9 字节：副头 50 00 | 网络号 1 | PC 号 1 | 请求目标模块 IO 号 2 | 站号 1 | 请求数据长 2
// 应答头 9 字节：副头 D0 00 | 网络号 1 | PC 号 1 | IO 号 2 | 站号 1 | 应答数据长 2 | 结束代码 2
//
// 读 D100 两点的完整请求（21 字节）：
//   50 00 | 00 | FF | FF 03 | 00 | 0C 00 | 10 00 | 01 04 | 00 00 | 64 00 00 | A8 | 02 00
//   副头   网络  PC   IO      站   数据长  定时器  指令    子指令  首软元件   代码 点数
#include "IProtocol.h"
#include <QtGlobal>

namespace quartz::comm {

class MitsubishiMc3e final : public IProtocol {
public:
    // 20260913 ZJH nMonitorTimer 单位是 250 ms，0x0010 = 16 即 4 秒。这是 PLC 侧等待的上限，
    // 与我方的 requestTimeoutMs 是两回事：那个是我方等应答的上限
    explicit MitsubishiMc3e(quint8 nNetwork = 0x00, quint8 nPcNo = 0xFF, quint16 nMonitorTimer = 0x0010);

    QString name() const override { return QStringLiteral("mc3e"); }
    int  frameLength(const QByteArray& buf, const Pending& req) const override;
    QByteArray encodeReadWords(const QString& strAddr, int nCount) const override;
    bool decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const override;
    QByteArray encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const override;
    bool decodeWriteAck(const QByteArray& frame, QString* pErr) const override;
    int  maxWordsPerRequest() const override { return 960; }   // 成批读写字的协议上限
    // 20261005 ZJH BV 复刻 P1-2（错误分类）：头完整、结束代码非 0 = PLC 明确拒绝（如 0xC059）
    bool isRejectFrame(const QByteArray& frame) const override;

    // 20260913 ZJH 软元件名 → 代码与编号。只做常用五个：D W R M ZR。
    // 认不出的前缀返回 false，调用方交出空报文——绝不按 D 猜，那会往完全不同的区域写数
    static bool parseDevice(const QString& strAddr, quint8* pCode, quint32* pNumber);

private:
    const quint8  m_nNetwork;
    const quint8  m_nPcNo;
    const quint16 m_nMonitorTimer;
};

}   // namespace quartz::comm
