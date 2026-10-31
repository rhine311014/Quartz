#pragma once
// 20261005 ZJH BetterVision 对位复刻 P1-2（A 阶段 第 1、2 条）：基恩士 KV 上位链路的 **BV 口径**方言（name()=="pcLinkBv"）。
//
// 为什么另起一个类、不给 KeyencePcLink 加开关：现有 pcLink 是「无后缀十进制」口径，它的缺省行为与用例都钉死了，不许动；
// 而 BV 复刻要的是另一种帧形——两者对 PLC 程序读写的值相同，但**帧字节不同**，逐字节兼容（05-AC-02 / AC-31）只认这一种。
//
// 帧形（05 §2.3.1，日志实测 Orig[WS0]:12645-12693；与协议号 62 串口 / 65 网口共用）：
//   读   RDS DM00100.H 0014{结束符}         → 0001 0000 000A 0000 …{CR LF}   每字 4 位大写十六进制，空格分隔
//   写   WRS DM00100.H 0002 0000 0000{结束符} → OK{CR LF}
//   错   E0 软元件号错 / E1 指令错（串口 62：PLC 重启后链路未开）/ E4 写保护 …
// 要点：
//   · 地址补零到 5 位十进制、字数补零到 4 位十进制、数据是 4 位**大写十六进制**，后缀固定 .H；
//   · **字数为 1 也走 RDS / WRS**：S-FRM-02 / 05-AC-02 只规定了 RDS / WRS 两种帧形，没有 RD / WR，规格也没有另行裁定，
//     所以 1 个字照样是 `WRS DM00100.H 0001 0000`（单字模式清触发就是这种帧；待 QF-05 抓包确认）；与现有 pcLink 的 RD / WR 分流不同；
//   · 区只有 DM（序号 0）与 EM（序号 1）两种（05 §2.1 表 62 / 65 行），无前缀按 DM；
//   · 结束符 CR 或 CRLF 可配（BV 配置字面量 "CR" / "CRLF"，05 §2.2；现场抓包待 QF-05），发送用它，应答也按它分帧；
//   · 单帧上限可配，缺省 200（BV 的 MaxRead/WriteRegAddrNum 缺省 200，vsVisionAlignDef.h:1810-1811）；
//   · 串口 62 收到 E1 时要先发 CR 开链路（05 §2.3.1、S-FRM-02）：由 linkOpenRequest 告诉通道，开关缺省关、只有 62 打开。
//
// 【最容易错的一处】应答是**十六进制**。按十进制解的话 0010 会被静默读成 10（应是 16）、000A 直接报错——
// 用例逐字符钉住报文字面量，不做自编自解的往返
#include "IProtocol.h"

namespace quartz::comm {

// 20261005 ZJH 方言选项。POD：配置层（CommConfig）按值持有、往返 JSON
struct KeyencePcLinkBvOptions {
    bool bCrLf = false;                 // 结束符：false = CR（0x0D），true = CRLF（0x0D 0x0A）
    int  nMaxWordsPerRequest = 200;     // 单帧最多几个字；构造时钳到 [1, kMaxWordsHardLimit]
    bool bOpenLinkOnE1 = false;         // 读应答为 E1 时先发 CR 开链路（只有串口 62 打开）
};

// 20261031 ZJH 基恩士 KV 上位链路的 BV 口径方言：RDS / WRS 带 .H 后缀，数据是 4 位大写十六进制
class KeyencePcLinkBv final : public IProtocol {
public:
    // 20261005 ZJH KV 的 RDS / WRS 对 .H 格式一次最多 1000 个字（KV 上位链路手册），再大 PLC 直接回错
    static constexpr int kMaxWordsHardLimit = 1000;
    // 20261005 ZJH 地址只有 5 位十进制的位置（DM00000…DM99999），再大编不出 BV 帧
    static constexpr int kMaxAddress = 99999;

    explicit KeyencePcLinkBv(KeyencePcLinkBvOptions opts = KeyencePcLinkBvOptions());  // 20261031 ZJH 构造：收下选项并钳单帧上限

    QString name() const override { return QStringLiteral("pcLinkBv"); }               // 20261031 ZJH 协议代号，与方案配置里的协议类型同名
    int  frameLength(const QByteArray& buf, const Pending& req) const override;        // 20261031 ZJH 按配置的结束符分帧
    QByteArray encodeReadWords(const QString& strAddr, int nCount) const override;     // 20261031 ZJH 编 RDS 读请求，字数越界或地址认不出返回空
    // 20261031 ZJH 解读应答：每字 4 位十六进制，点数须与请求一致
    bool decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const override;
    // 20261031 ZJH 编 WRS 写请求，字数为 1 也走 WRS
    QByteArray encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const override;
    bool decodeWriteAck(const QByteArray& frame, QString* pErr) const override;        // 20261031 ZJH 解写应答：OK 为成功，E 码为 PLC 拒绝
    int  maxWordsPerRequest() const override { return m_opts.nMaxWordsPerRequest; }    // 20261031 ZJH 单帧上限，取已钳位的选项值
    // 20261005 ZJH E 码行 = PLC 明确拒绝（错误分类 PlcNak）
    bool isRejectFrame(const QByteArray& frame) const override;
    // 20261005 ZJH 开链路：选项打开且应答恰为 E1（BV 用 strInfo == "E1" 比较，VA.cpp:6858）时返回 "CR"+结束符，否则空
    QByteArray linkOpenRequest(const QByteArray& rejectFrame) const override;

    const KeyencePcLinkBvOptions& options() const { return m_opts; }   // 20261005 ZJH 配置往返与用例核对用
    QByteArray terminator() const;                                     // 20261005 ZJH 当前结束符字节（CR 或 CRLF）

    // 20261005 ZJH "DM100" / "EM200" / "100"（无前缀按 DM）→ 区名与编号。区只认 DM / EM，编号 0…kMaxAddress。
    // 认不出返回 false（调用方交出空报文），**绝不按 DM 猜**——猜错区就是往完全不同的存储器写数
    static bool parseDevice(const QString& strAddr, QString* pZone, int* pNumber);

private:
    // 20261005 ZJH 拼「区 + 5 位地址 + .H」，如 DM00100.H；地址认不出返回空
    QByteArray deviceField(const QString& strAddr) const;

    KeyencePcLinkBvOptions m_opts;   // 已钳位的选项
};

}   // namespace quartz::comm
