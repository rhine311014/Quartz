// 20260913 ZJH M4-P2 Task5：Modbus TCP 协议实现。所有多字节字段一律大端
#include "ModbusTcp.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

namespace {

constexpr int   kMbapSize   = 7;      // 事务号 2 + 协议号 2 + 长度 2 + 单元号 1
constexpr int   kLenOffset  = 4;      // 长度字段在头里的下标
constexpr quint8 kFcReadHolding   = 0x03;  // 20261031 ZJH FC03 读保持寄存器
constexpr quint8 kFcWriteSingle   = 0x06;  // 20261031 ZJH FC06 写单个寄存器
constexpr quint8 kFcWriteMultiple = 0x10;  // 20261031 ZJH FC16（0x10）写多个寄存器
constexpr quint8 kExceptionBit    = 0x80;  // 20261031 ZJH 异常应答的功能码最高位置 1

// 20261031 ZJH 按大端（高字节在前）追加一个 16 位字
void appendBe16(QByteArray* p, quint16 v) {
    p->append(static_cast<char>((v >> 8) & 0xFF));  // 20261031 ZJH 先写高字节
    p->append(static_cast<char>(v & 0xFF));         // 20261031 ZJH 再写低字节
}

// 20261031 ZJH 从 nAt 起按大端读出一个 16 位字，调用方保证两个字节都在
quint16 readBe16(const QByteArray& b, int nAt) {
    // 20261031 ZJH 高字节左移 8 位与低字节拼合
    return static_cast<quint16>((static_cast<quint8>(b[nAt]) << 8) | static_cast<quint8>(b[nAt + 1]));
}

// 20260913 ZJH Modbus 的地址就是十进制数字，没有软元件前缀。解析不了返回 false，
// 由调用方交出空报文——绝不猜一个默认地址，那会往错误的寄存器写数
bool parseAddr(const QString& strAddr, quint16* pOut) {
    bool bOk = false;  // 20261031 ZJH 十进制解析是否成功
    const uint n = strAddr.trimmed().toUInt(&bOk);  // 20261031 ZJH 去空白后按十进制解析成无符号数
    if (!bOk || n > 0xFFFF) return false;           // 20261031 ZJH 不是数字或超出 16 位地址空间都拒绝
    *pOut = static_cast<quint16>(n);                // 20261031 ZJH 写出解析好的地址
    return true;  // 20261031 ZJH 解析成功
}

}   // namespace

// 20261031 ZJH 构造：定下单元号，以及单字写是否也走 FC16
ModbusTcp::ModbusTcp(quint8 nUnitId, bool bForceFc16)
    : m_nUnitId(nUnitId), m_bForceFc16(bForceFc16) {}

// 20261031 ZJH 拼 MBAP 头加 PDU：事务号、协议号 0、长度、单元号，之后接 PDU 原样
QByteArray ModbusTcp::buildMbap(quint16 nTransId, quint8 nUnitId, const QByteArray& pdu) {
    QByteArray out;  // 20261031 ZJH 拼好的整帧
    out.reserve(kMbapSize + pdu.size());  // 20261031 ZJH 预留整帧长度，免得反复扩容
    appendBe16(&out, nTransId);           // 20261031 ZJH 事务号
    appendBe16(&out, 0);                                                  // 协议号恒 0
    // 20260913 ZJH 长度 = 单元号 1 + PDU。它**不含自己前面那 6 个字节**
    appendBe16(&out, static_cast<quint16>(1 + pdu.size()));
    out.append(static_cast<char>(nUnitId));  // 20261031 ZJH 单元号
    out.append(pdu);  // 20261031 ZJH PDU 原样接在头后面
    return out;       // 20261031 ZJH 返回整帧
}

// 20261031 ZJH 拆 MBAP 头：长度字段至少为 1 且实收够数才成功，不要的出参传空指针
bool ModbusTcp::parseMbap(const QByteArray& frame, quint16* pTransId, quint8* pUnitId,
                          QByteArray* pPdu, QString* pErr) {
    if (frame.size() < kMbapSize) {  // 20261031 ZJH 连 7 字节的头都不够
        // 20261031 ZJH 报帧过短，带实收字节数与最少字节数
        if (pErr) *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 帧过短：%1 字节，至少要 %2").arg(frame.size()).arg(kMbapSize);
        return false;                // 20261031 ZJH 帧过短
    }
    const quint16 nLen = readBe16(frame, kLenOffset);  // 20261031 ZJH 长度字段：单元号加 PDU 的字节数
    if (nLen < 1) {                  // 20261031 ZJH 长度为 0 连单元号都没有
        // 20261031 ZJH 报长度字段非法，带出该字段的值
        if (pErr) *pErr = QCoreApplication::translate("ModbusTcp", "Modbus MBAP 长度字段为 %1，至少要 1（单元号）").arg(nLen);
        return false;                // 20261031 ZJH 长度字段非法
    }
    // 20260913 ZJH 头里声明的总长与实收要对得上。对不上说明分帧出了问题，宁可报错也不将就解析
    const int nExpect = 6 + nLen;
    if (frame.size() < nExpect) {  // 20261031 ZJH 实收比声明的短
        if (pErr) {                // 20261031 ZJH 调用方要原因时才写
            // 20261031 ZJH 报帧不完整，带声明与实收字节数
            *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 帧不完整：声明 %1 字节，实收 %2").arg(nExpect).arg(frame.size());
        }
        return false;              // 20261031 ZJH 帧不完整
    }
    if (pTransId) *pTransId = readBe16(frame, 0);  // 20261031 ZJH 事务号在头的最前 2 字节
    if (pUnitId)  *pUnitId  = static_cast<quint8>(frame[6]);  // 20261031 ZJH 单元号在第 6 字节
    if (pPdu)     *pPdu     = frame.mid(kMbapSize, nLen - 1);  // 20261031 ZJH PDU 从第 7 字节起，长度去掉单元号那 1 字节
    return true;  // 20261031 ZJH 拆头成功
}

// 20261031 ZJH Modbus 异常码转含义说明（经翻译），认不出的统一说「未知异常码」
QString ModbusTcp::exceptionText(quint8 nCode) {
    switch (nCode) {  // 20261031 ZJH 按异常码分支，只认 1 到 4
        case 1:  return QCoreApplication::translate("ModbusTcp", "非法功能码");  // 20261031 ZJH 1：从站不支持这个功能码
        case 2:  return QCoreApplication::translate("ModbusTcp", "非法数据地址");  // 20261031 ZJH 2：地址超出从站的寄存器范围
        case 3:  return QCoreApplication::translate("ModbusTcp", "非法数据值");   // 20261031 ZJH 3：数量或值不合法
        case 4:  return QCoreApplication::translate("ModbusTcp", "从站设备故障");  // 20261031 ZJH 4：从站执行时出了故障
        default: break;  // 20261031 ZJH 其余异常码落到下面统一处理
    }
    return QCoreApplication::translate("ModbusTcp", "未知异常码");                // 20261031 ZJH 认不出的异常码
}

// 20261031 ZJH 是否异常应答：MBAP 能拆开且功能码最高位为 1
bool ModbusTcp::isRejectFrame(const QByteArray& frame) const {
    QByteArray pdu;   // 20261005 ZJH 拆出的 PDU（功能码在第 0 字节）
    // 20261005 ZJH MBAP 都拆不开就是格式坏，不是拒绝；不要文案，传空
    if (!parseMbap(frame, nullptr, nullptr, &pdu, nullptr) || pdu.isEmpty()) return false;
    return (static_cast<quint8>(pdu[0]) & kExceptionBit) != 0;   // 20261005 ZJH 功能码最高位置 1 = 异常应答
}

// 20261031 ZJH 应答是否属于最近一次编出的请求：开了防护才核事务号，否则一律算是
bool ModbusTcp::answersLastRequest(const QByteArray& frame) const {
    // 20261029 ZJH 主控收窄影响面：没开防护（通道不是 keepLink 口径）一律当本笔的——照旧不核事务号，不回显事务号的网关照常通
    if (!m_bLateReplyGuard) return true;
    quint16 nTrans = 0;   // 20261029 ZJH 应答里的事务号
    // 20261029 ZJH MBAP 都拆不开：不在这里拦，交给解码去报格式错（拦下会让一帧坏报文变成「等到超时」，原因反而看不见）
    if (!parseMbap(frame, &nTrans, nullptr, nullptr, nullptr)) return true;
    return nTrans == m_nTransId;   // 20261029 ZJH 等于最近一次编出的请求的事务号才是本笔的（异常应答同样回显事务号）
}

// 20261031 ZJH 按 MBAP 长度字段分帧：总长 = 6 + 长度字段，不够一帧返回 -1
int ModbusTcp::frameLength(const QByteArray& buf, const Pending&) const {
    // 20260913 ZJH 不够读出长度字段就先不判。注意是 6 不是 7：长度字段自己不计入它声明的长度
    if (buf.size() < 6) return -1;
    const int nTotal = 6 + readBe16(buf, kLenOffset);  // 20261031 ZJH 本帧总字节数
    return buf.size() >= nTotal ? nTotal : -1;         // 20261031 ZJH 收够了返回帧长，否则继续读
}

// 20261031 ZJH 编 FC03 读请求：地址解析不了或字数不在 1 到 125 返回空报文，编成后事务号加一
QByteArray ModbusTcp::encodeReadWords(const QString& strAddr, int nCount) const {
    quint16 nAddr = 0;  // 20261031 ZJH 解析出的寄存器起址
    if (!parseAddr(strAddr, &nAddr)) return QByteArray();   // 20261031 ZJH 地址不是十进制数字，交出空报文
    if (nCount <= 0 || nCount > 125) return QByteArray();   // FC03 的协议硬上限是 125

    QByteArray pdu;  // 20261031 ZJH PDU：功能码、起址、字数
    pdu.append(static_cast<char>(kFcReadHolding));          // 20261031 ZJH 功能码 03
    appendBe16(&pdu, nAddr);  // 20261031 ZJH 起址
    appendBe16(&pdu, static_cast<quint16>(nCount));         // 20261031 ZJH 要读的字数
    return buildMbap(++m_nTransId, m_nUnitId, pdu);         // 20261031 ZJH 事务号先自增再用，套上 MBAP 头
}

// 20261031 ZJH 解 FC03 读应答：异常应答报原始异常码，功能码、字节数不符或数据段不全都算失败
bool ModbusTcp::decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const {
    QByteArray pdu;  // 20261031 ZJH 拆出的 PDU
    if (!parseMbap(frame, nullptr, nullptr, &pdu, pErr)) return false;  // 20261031 ZJH MBAP 拆不开，pErr 已写好
    if (pdu.isEmpty()) {  // 20261031 ZJH 头后面没有 PDU
        // 20261031 ZJH 报应答没有 PDU
        if (pErr) *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 应答没有 PDU");
        return false;     // 20261031 ZJH 格式错
    }

    const quint8 nFc = static_cast<quint8>(pdu[0]);  // 20261031 ZJH PDU 第 0 字节是功能码
    if (nFc & kExceptionBit) {                       // 20261031 ZJH 最高位为 1：从站回的是异常应答
        // 20260913 ZJH 异常应答：功能码最高位置 1，次字节是异常码。
        // 文案必须带**原始异常码**，只写中文说明的话现场拿着日志查不了手册
        const quint8 nEx = pdu.size() >= 2 ? static_cast<quint8>(pdu[1]) : 0;
        if (pErr) {  // 20261031 ZJH 调用方要原因时才写
            // 20261031 ZJH 报异常应答，带功能码、原始异常码与含义说明
            *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 异常应答：功能码 0x%1，异常码 %2（%3）")
                        .arg(nFc, 2, 16, QLatin1Char('0')).arg(nEx).arg(exceptionText(nEx));
        }
        return false;  // 20261031 ZJH PLC 拒绝了这一笔
    }
    if (nFc != kFcReadHolding) {  // 20261031 ZJH 不是 FC03 的应答
        // 20261031 ZJH 报功能码不符，带上实收功能码
        if (pErr) *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 应答功能码 0x%1，期望 0x03").arg(nFc, 2, 16, QLatin1Char('0'));
        return false;             // 20261031 ZJH 格式错
    }
    if (pdu.size() < 2) {         // 20261031 ZJH 缺字节数字段
        // 20261031 ZJH 报读应答缺字节数字段
        if (pErr) *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 读应答缺字节数字段");
        return false;             // 20261031 ZJH 格式错
    }

    const int nByteCount = static_cast<quint8>(pdu[1]);  // 20261031 ZJH PDU 第 1 字节是数据段字节数
    // 20260913 ZJH 应答字数与请求字数必须相符。不校验的话，应答少给一个字会被悄悄当成
    // 「就读到这些」，上层拿着短一截的数组继续算，错得毫无痕迹
    if (nByteCount != nCount * 2) {
        if (pErr) {  // 20261031 ZJH 调用方要原因时才写
            // 20261031 ZJH 报字节数不符，带实收字节数、请求字数与应有字节数
            *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 读应答字节数 %1，按 %2 个字应为 %3")
                        .arg(nByteCount).arg(nCount).arg(nCount * 2);
        }
        return false;  // 20261031 ZJH 字数对不上
    }
    if (pdu.size() < 2 + nByteCount) {  // 20261031 ZJH 数据段比声明的短
        // 20261031 ZJH 报数据段不完整
        if (pErr) *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 读应答数据段不完整");
        return false;                   // 20261031 ZJH 格式错
    }

    pOut->clear();                      // 20261031 ZJH 清掉调用方传进来的旧内容
    pOut->reserve(nCount);              // 20261031 ZJH 预留请求字数
    for (int i = 0; i < nCount; ++i) pOut->append(readBe16(pdu, 2 + i * 2));  // 20261031 ZJH 逐字按大端取出，数据段从 PDU 第 2 字节起
    return true;                        // 20261031 ZJH 解码成功
}

// 20261031 ZJH 编写请求：单字走 FC06，多字或强制 FC16 时走 FC16，记下本笔供核写应答回显
QByteArray ModbusTcp::encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const {
    quint16 nAddr = 0;  // 20261031 ZJH 解析出的寄存器起址
    if (!parseAddr(strAddr, &nAddr)) return QByteArray();           // 20261031 ZJH 地址不是十进制数字，交出空报文
    if (data.isEmpty() || data.size() > 123) return QByteArray();   // FC16 的协议硬上限是 123

    QByteArray pdu;  // 20261031 ZJH PDU：按单字或多字两种格式拼
    // 20260913 ZJH 一个字用 FC06、多个字用 FC16；forceFc16 打开则一律 FC16（有些老 PLC 不认 FC06）
    if (data.size() == 1 && !m_bForceFc16) {
        pdu.append(static_cast<char>(kFcWriteSingle));  // 20261031 ZJH 功能码 06
        appendBe16(&pdu, nAddr);                        // 20261031 ZJH 起址
        appendBe16(&pdu, data[0]);         // 20261031 ZJH 要写的值
        m_nLastWriteFc = kFcWriteSingle;   // 20261029 ZJH 审核 A4-2：记下本笔写，应答要原样回显起址与值
        m_nLastWriteArg = data[0];          // 20261029 ZJH FC06 回显的是写入的值
    } else {  // 20261031 ZJH 多字，或强制走 FC16
        const int nWords = static_cast<int>(data.size());  // 20261031 ZJH 要写的字数
        pdu.append(static_cast<char>(kFcWriteMultiple));   // 20261031 ZJH 功能码 16
        appendBe16(&pdu, nAddr);                        // 20261031 ZJH 起址
        appendBe16(&pdu, static_cast<quint16>(nWords));    // 20261031 ZJH 字数
        pdu.append(static_cast<char>(nWords * 2));      // 字节数
        for (quint16 w : data) appendBe16(&pdu, w);          // 20261031 ZJH 逐字按大端追加数据
        m_nLastWriteFc = kFcWriteMultiple;                   // 20261029 ZJH 审核 A4-2：记下本笔写，应答要回显起址与数量
        m_nLastWriteArg = static_cast<quint16>(nWords);      // 20261029 ZJH FC16 回显的是字数
    }
    m_nLastWriteAddr = nAddr;   // 20261029 ZJH 两种写都回显起址
    m_bHasLastWrite = true;     // 20261029 ZJH 此后写应答按本笔核回显
    return buildMbap(++m_nTransId, m_nUnitId, pdu);  // 20261031 ZJH 事务号先自增再用，套上 MBAP 头
}

// 20261031 ZJH 解写应答：异常应答报原始异常码，功能码须为 06 或 16，开了防护且编过写时还核回显
bool ModbusTcp::decodeWriteAck(const QByteArray& frame, QString* pErr) const {
    QByteArray pdu;  // 20261031 ZJH 拆出的 PDU
    if (!parseMbap(frame, nullptr, nullptr, &pdu, pErr)) return false;  // 20261031 ZJH MBAP 拆不开，pErr 已写好
    if (pdu.isEmpty()) {  // 20261031 ZJH 头后面没有 PDU
        // 20261031 ZJH 报应答没有 PDU
        if (pErr) *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 应答没有 PDU");
        return false;     // 20261031 ZJH 格式错
    }

    const quint8 nFc = static_cast<quint8>(pdu[0]);  // 20261031 ZJH PDU 第 0 字节是功能码
    if (nFc & kExceptionBit) {                       // 20261031 ZJH 最高位为 1：从站回的是异常应答
        const quint8 nEx = pdu.size() >= 2 ? static_cast<quint8>(pdu[1]) : 0;  // 20261031 ZJH 次字节是异常码，缺就当 0
        if (pErr) {  // 20261031 ZJH 调用方要原因时才写
            // 20261031 ZJH 报异常应答，带功能码、原始异常码与含义说明
            *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 异常应答：功能码 0x%1，异常码 %2（%3）")
                        .arg(nFc, 2, 16, QLatin1Char('0')).arg(nEx).arg(exceptionText(nEx));
        }
        return false;  // 20261031 ZJH PLC 拒绝了这一笔
    }
    // 20260913 ZJH 写应答可能是 FC06 的原样回显，也可能是 FC16 的「起址 + 数量」，两个都认
    if (nFc != kFcWriteSingle && nFc != kFcWriteMultiple) {
        if (pErr) {  // 20261031 ZJH 调用方要原因时才写
            // 20261031 ZJH 报功能码不符，带上实收功能码
            *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 写应答功能码 0x%1，期望 0x06 或 0x10").arg(nFc, 2, 16, QLatin1Char('0'));
        }
        return false;  // 20261031 ZJH 格式错
    }
    // 20261029 ZJH 全仓审核 A4-2：编过写请求就核回显——功能码、起址与「数量（FC16）/ 值（FC06）」都要是本笔的。
    // 原来只核功能码，超时不断链口径下别的写迟到的应答会冒充本笔写成功（上层以为写进去了，PLC 其实没收到这一笔）
    // 20261029 ZJH 主控收窄影响面：只在开了防护（keepLink 口径）时核——缺省口径超时即断链，迟到应答到不了，原行为不动
    if (m_bLateReplyGuard && m_bHasLastWrite) {
        // 20261029 ZJH 功能码不是本笔的：别的写的应答
        if (nFc != m_nLastWriteFc) {
            if (pErr) {  // 20261031 ZJH 调用方要原因时才写
                // 20261031 ZJH 报功能码与本笔请求不符，带两个功能码
                *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 写应答功能码 0x%1，本笔请求是 0x%2")
                            .arg(nFc, 2, 16, QLatin1Char('0')).arg(m_nLastWriteFc, 2, 16, QLatin1Char('0'));
            }
            return false;   // 20261029 ZJH 不认
        }
        // 20261029 ZJH 回显缺字节（FC06 / FC16 的应答 PDU 都是 1 + 2 + 2 字节）
        if (pdu.size() < 5) {
            // 20261031 ZJH 报写应答缺起址或数量字段
            if (pErr) *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 写应答缺起址 / 数量字段");
            return false;   // 20261029 ZJH 格式坏
        }
        const quint16 nEchoAddr = readBe16(pdu, 1);   // 20261029 ZJH 回显的起址
        const quint16 nEchoArg = readBe16(pdu, 3);    // 20261029 ZJH 回显的数量（FC16）/ 值（FC06）
        // 20261029 ZJH 起址或数量 / 值对不上：别的写的应答
        if (nEchoAddr != m_nLastWriteAddr || nEchoArg != m_nLastWriteArg) {
            if (pErr) {  // 20261031 ZJH 调用方要原因时才写
                // 20261031 ZJH 报回显与本笔不符，带回显与本笔的起址及数量或值
                *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 写应答回显 起址 %1 / %2，与本笔请求（起址 %3 / %4）不符")
                            .arg(nEchoAddr).arg(nEchoArg).arg(m_nLastWriteAddr).arg(m_nLastWriteArg);
            }
            return false;   // 20261029 ZJH 不认
        }
    }
    return true;            // 20261031 ZJH 写应答认可
}

}   // namespace quartz::comm
