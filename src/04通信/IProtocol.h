#pragma once
// 20260913 ZJH M4 通信层的协议接口（架构设计 §7.2）。两根正交的轴之二：本文件管「字节长什么样」，
// ITransport 管「字节怎么送」。
//
// frameLength 是整个设计的支点。三菱 MC 3E 靠长度前缀分帧、基恩士 PC-Link 靠行尾分帧、
// Modbus TCP 靠 MBAP 的长度字段——分帧规则由**协议**回答，绝不写死在 socket 层。
// 少了这层分工，每加一个协议就要动一次传输代码。
//
// 地址是**字符串**："D100" / "DM100" / "400001" 各协议自己解析，通道层不认识软元件。
// ICommAccess 那一层的地址是 int，由通道按 addrPrefix 补全前缀后交给协议
#include <QByteArray>
#include <QString>
#include <QVector>

namespace quartz::comm {

// 20261031 ZJH 协议接口：管报文编解码与分帧，地址字符串由各协议自己解析
class IProtocol {
public:
    // 20260913 ZJH 当前正在等哪种应答。有些协议的读写应答长度规则不同，分帧要靠它区分
    struct Pending {
        enum class Kind { Read, Write } kind = Kind::Read;  // 20261031 ZJH 等的是读应答还是写应答，缺省读
        int nWordCount = 0;   // 读方向：问了几个字。应答长度往往由它推出
    };

    virtual ~IProtocol() = default;  // 20261031 ZJH 虚析构：通道经基类指针持有并销毁协议对象

    virtual QString name() const = 0;  // 20261031 ZJH 协议代号（如 modbusTcp），编码报错的文案里带上它

    // 20260913 ZJH 缓冲里够不够一整帧。返回 -1 = 还不够，继续读；返回 >0 = 本帧总字节数。
    // **绝不返回 0**：那会让调用方的读循环空转成死循环
    virtual int frameLength(const QByteArray& buf, const Pending& req) const = 0;

    // 20260913 ZJH 编码失败（地址解析不了、字数越界）返回**空报文**，调用方据此报错。
    // 不抛异常：协议对象会被通道线程反复调用，异常穿过线程边界是灾难
    virtual QByteArray encodeReadWords(const QString& strAddr, int nCount) const = 0;

    // 20260913 ZJH 解码失败必须写 pErr，且文案要带**协议给出的原始错误码**。
    // 只写「解码失败」的话，现场拿着日志也没法查手册
    virtual bool decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const = 0;

    // 20261031 ZJH 把「从 strAddr 起连续写 data」编成一帧请求，编不了（地址不认、字数越界）返回空报文
    virtual QByteArray encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const = 0;
    virtual bool       decodeWriteAck(const QByteArray& frame, QString* pErr) const = 0;  // 20261031 ZJH 解写应答：PLC 拒绝或格式不对返回假，并写 pErr

    // 20260913 ZJH 一次请求最多几个字。读写上限不同的协议（Modbus 读 125 写 123）一律返回**较小**的：
    // 这个值是给调用方拆分长请求用的，取小才对两个方向都安全
    virtual int maxWordsPerRequest() const = 0;

    // 20260913 ZJH 单向发字节时给载荷套上本协议的外壳（起止符、校验）。缺省**恒等**——
    // 字读写类协议没有「裸发一段载荷」的语义，套壳只会把报文弄坏。只有 ASCII 模板会覆盖它。
    // 放在协议层而不是发送结果算子里：这样换一种报文外壳不必改算子，
    // 也不必在每个算子里各实现一遍 BCC/CRC16
    virtual QByteArray wrapPayload(const QByteArray& payload) const { return payload; }

    // 20261005 ZJH BV 复刻 P1-2（错误分类）：解码失败之后通道问一句「这一帧是不是 PLC 明确拒绝」。
    // 是 = 报文完整、格式也认得，只是 PLC 回了错误码（基恩士 E 码、MC 结束码非 0、Modbus 异常应答）→ 分类 PlcNak；
    // 否 = 报文本身不对（点数不符、非法数字）→ 分类 Decode。缺省一律「否」：不认识的协议宁可报格式错，不冒充 PLC 拒绝
    virtual bool isRejectFrame(const QByteArray& /*frame*/) const { return false; }

    // 20261029 ZJH 全仓审核 A4-2：通道收全一帧之后先问一句「这一帧是在应答最近一次编出的那笔请求吗」。
    // 否 = 有序号的协议（Modbus TCP 的事务号）认出它属于更早的请求——上一笔超时后才到的迟到应答。超时不断链口径下它可能在
    // 本笔**发出之后**才到，发送前的 discardInput 清不到；不认的话读数错位一拍、迟到的写应答冒充本笔写成功。
    // 通道据此丢掉这一帧、在本笔剩下的时限里接着收。缺省一律「是」：没有序号的协议（PC-Link、MC 3E、Modbus RTU、ASCII 模板）
    // 认不出迟到帧，这一残余风险写在 04 README「keepLinkOnTimeout」那一条
    // 20261029 ZJH 主控收窄影响面：通道只在 keepLinkOnTimeout 下问这一句（见 setLateReplyGuard）
    virtual bool answersLastRequest(const QByteArray& /*frame*/) const { return true; }

    // 20261029 ZJH 全仓审核 A4-2（主控收窄影响面）：通道告诉协议「开不开迟到应答防护」——只在通道开了 keepLinkOnTimeout 时开。
    // 开：answersLastRequest 核序号、写应答核回显（要求从站回显事务号）；关（缺省）：照旧不核——不开 keepLink 时超时即断链，
    // 迟到应答到不了新连接，核了也没有用处，反倒让现场不回显事务号的网关升级后整条通讯变超时。
    // 主站通道在工作线程起来之前按通道选项设一次；缺省什么都不做（没有序号、没有回显可核的协议）
    virtual void setLateReplyGuard(bool /*bOn*/) {}

    // 20261005 ZJH BV 复刻 S-FRM-02（串口 62 开链路）：读事务被 PLC 拒绝之后，要不要先补发一条「开链路」报文。
    // 返回非空 = 通道把它原样发出去、按本协议的分帧规则收一帧应答（内容只记流水不判，BV 收到 CC 与否都作废本轮，
    // VA.cpp:6856-6883），然后这一笔读**仍按失败返回**（本轮作废，下一轮再读）。缺省返回空 = 不需要。
    // 放在协议层而不是通道接口上：只有基恩士串口上位链路收到 E1 时才要它，别的协议、别的通道形态一概不受影响
    virtual QByteArray linkOpenRequest(const QByteArray& /*rejectFrame*/) const { return QByteArray(); }
};

}   // namespace quartz::comm
