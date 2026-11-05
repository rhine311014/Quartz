#pragma once
// 20260913 ZJH M4-P2 Task7：基恩士 KV 上位链路协议（PC-Link，ASCII）。行尾 \r 分帧。
//
// 【最容易错的一处】应答数值是**十进制定宽五位、前补零**，不是十六进制。
// 当成十六进制解，00123 会读成 291 而不是 123——量纲对、数值全错，产线上极难发现。
// 用例逐字符钉住报文字面量，不做「编码再解码」的自洽往返，因为那种往返照不出这类错。
//
//   读单点   RD DM100\r          → 00123\r
//   成批读   RDS DM100 2\r       → 00123 00456\r
//   写单点   WR DM100 123\r      → OK\r
//   成批写   WRS DM100 2 1 2\r   → OK\r
//   错误     E0\r（软元件号错）/ E1\r（指令错）/ E4\r（写保护）
#include "IProtocol.h"

namespace quartz::comm {

// 20261031 ZJH 基恩士 KV 上位链路协议（无后缀十进制口径）：ASCII 报文，行尾 CR 分帧
class KeyencePcLink final : public IProtocol {
public:
    KeyencePcLink() = default;  // 20261031 ZJH 无状态，缺省构造即可

    QString name() const override { return QStringLiteral("pcLink"); }  // 20261031 ZJH 协议代号，与方案配置里的协议类型同名
    int  frameLength(const QByteArray& buf, const Pending& req) const override;  // 20261031 ZJH 见到行尾 CR 即为一帧
    QByteArray encodeReadWords(const QString& strAddr, int nCount) const override;  // 20261031 ZJH 单点编 RD、多点编 RDS，地址空或点数越界返回空
    // 20261031 ZJH 解读应答：E 码报 PLC 拒绝，点数须与请求一致，数值按十进制解
    bool decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const override;
    // 20261031 ZJH 编写请求：单点 WR、多点 WRS，数值按十进制写
    QByteArray encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const override;
    bool decodeWriteAck(const QByteArray& frame, QString* pErr) const override;     // 20261031 ZJH 解写应答：OK 为成功，E 码为 PLC 拒绝

    // 20260913 ZJH 64 是**本实现自定的保守上限**，不是协议硬限：KV 各机型的成批点数上限按机型分表，
    // 取一个各型都容得下的值。现场确认机型后可以按型放宽
    int maxWordsPerRequest() const override { return 64; }

    // 20261005 ZJH BV 复刻 P1-2（错误分类）：E 码行（E0 / E1 / E4…）= PLC 明确拒绝。只加分类，报文与解码行为一字不改
    bool isRejectFrame(const QByteArray& frame) const override;

    // 20260913 ZJH 无前缀时补 DM（数据存储器），与 MC 3E 的无前缀补 D 是同一类约定
    static QString normalizeAddr(const QString& strAddr);
};

}   // namespace quartz::comm
