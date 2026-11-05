#pragma once
// 20260913 ZJH M4 串口切片：Modbus RTU 协议。与已有的 Modbus TCP 是同一套功能码，
// 但报文形状与分帧规则**完全不同**，三处实质差异都是本协议的风险所在：
//
// ① **没有 MBAP 头**。报文是「从站地址 1 + 功能码 1 + 数据 + CRC16 2」，
//    CRC 覆盖它前面的**全部**字节。TCP 那边靠 MBAP 的长度字段，这里没有任何长度字段。
//
// ② **CRC16 追加时低字节在前**。注意这与 AsciiTemplate 里的写法**相反**（那里是四位十六进制
//    文本、高位在前）。同一个 CRC-16/MODBUS 算法两种摆法，最容易写混，用例逐字节钉住。
//
// ③ **分帧靠 3.5 字符静默间隔**，报文里既没有长度字段也没有结束符。Windows 上拿不到那个
//    时间精度，所以本实现**从请求推期望长度**——`IProtocol::Pending` 这个参数本来就是为此存在的：
//      读应答 = 从站 1 + 功能码 1 + 字节数 1 + 数据 2N + CRC 2 = 5 + 2N
//      写应答（FC06 回显 / FC16 摘要）固定 8 字节
//      **异常应答只有 5 字节**（从站 1 + 功能码|0x80 1 + 异常码 1 + CRC 2）
//    所以 frameLength 必须先看功能码最高位：是异常就期望 5，否则按正常长度。
//    这条逻辑是纯函数，能完整单测，不需要真串口。
#include "../IProtocol.h"
#include <QtGlobal>

namespace quartz::comm {

// 20261031 ZJH Modbus RTU 协议：从站地址加 PDU 加 CRC16，没有长度字段，按请求推期望帧长
class ModbusRtu final : public IProtocol {
public:
    // 20260913 ZJH nSlaveId 是**从站地址**，占报文第一个字节。与 TCP 的 unitId 概念相同，
    // 但在 RTU 上它是总线寻址的唯一依据（一条 RS-485 上挂多台从站），不能省
    explicit ModbusRtu(quint8 nSlaveId = 1, bool bForceFc16 = false);

    QString name() const override { return QStringLiteral("modbusRtu"); }  // 20261031 ZJH 协议代号，与方案配置里的协议类型同名
    int  frameLength(const QByteArray& buf, const Pending& req) const override;  // 20261031 ZJH 先看功能码最高位，异常应答期望 5 字节，否则按请求推长度
    QByteArray encodeReadWords(const QString& strAddr, int nCount) const override;  // 20261031 ZJH 编 FC03 读请求，地址非法或字数不在 1 到 125 返回空
    // 20261031 ZJH 解 FC03 读应答：先验 CRC 与从站地址，异常应答报原始异常码
    bool decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const override;
    // 20261031 ZJH 编写请求：单字走 FC06，多字或强制时走 FC16，至多 123 字
    QByteArray encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const override;
    bool decodeWriteAck(const QByteArray& frame, QString* pErr) const override;     // 20261031 ZJH 解写应答：验 CRC 与从站地址，功能码须为 06 或 16
    int  maxWordsPerRequest() const override { return 123; }   // 读 125 写 123，取小，与 TCP 同口径
    // 20261005 ZJH BV 复刻 P1-2（错误分类）：CRC 对、功能码最高位置 1 的异常应答 = PLC 明确拒绝
    bool isRejectFrame(const QByteArray& frame) const override;

    quint8 slaveId() const { return m_nSlaveId; }  // 20261031 ZJH 构造时给定的从站地址

    // 20260913 ZJH 给报文尾部追加 CRC16（**低字节在前**）。从站夹具与用例都要用，
    // 各写一份的话两边一起写错也照样互通
    static QByteArray withCrc(const QByteArray& body);
    // 20260913 ZJH 校验并剥掉尾部 CRC。失败时 pErr 要同时给出**收到的**与**算出的**两个值——
    // 只说「CRC 错」没法判断是线路噪声还是字节序写反了，而这两种病因的处置完全不同
    static bool stripCrc(const QByteArray& frame, QByteArray* pBody, QString* pErr);

private:
    const quint8 m_nSlaveId;  // 20261031 ZJH 从站地址：每帧第一个字节
    const bool   m_bForceFc16;  // 20261031 ZJH 真 = 单字写也走 FC16，给只认 FC16 的老设备
};

}   // namespace quartz::comm
