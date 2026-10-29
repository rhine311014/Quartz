// 20260913 ZJH M4-P2 Task5：Modbus TCP 协议实现。所有多字节字段一律大端
#include "ModbusTcp.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

namespace {

constexpr int   kMbapSize   = 7;      // 事务号 2 + 协议号 2 + 长度 2 + 单元号 1
constexpr int   kLenOffset  = 4;      // 长度字段在头里的下标
constexpr quint8 kFcReadHolding   = 0x03;
constexpr quint8 kFcWriteSingle   = 0x06;
constexpr quint8 kFcWriteMultiple = 0x10;
constexpr quint8 kExceptionBit    = 0x80;

void appendBe16(QByteArray* p, quint16 v) {
    p->append(static_cast<char>((v >> 8) & 0xFF));
    p->append(static_cast<char>(v & 0xFF));
}

quint16 readBe16(const QByteArray& b, int nAt) {
    return static_cast<quint16>((static_cast<quint8>(b[nAt]) << 8) | static_cast<quint8>(b[nAt + 1]));
}

// 20260913 ZJH Modbus 的地址就是十进制数字，没有软元件前缀。解析不了返回 false，
// 由调用方交出空报文——绝不猜一个默认地址，那会往错误的寄存器写数
bool parseAddr(const QString& strAddr, quint16* pOut) {
    bool bOk = false;
    const uint n = strAddr.trimmed().toUInt(&bOk);
    if (!bOk || n > 0xFFFF) return false;
    *pOut = static_cast<quint16>(n);
    return true;
}

}   // namespace

ModbusTcp::ModbusTcp(quint8 nUnitId, bool bForceFc16)
    : m_nUnitId(nUnitId), m_bForceFc16(bForceFc16) {}

QByteArray ModbusTcp::buildMbap(quint16 nTransId, quint8 nUnitId, const QByteArray& pdu) {
    QByteArray out;
    out.reserve(kMbapSize + pdu.size());
    appendBe16(&out, nTransId);
    appendBe16(&out, 0);                                                  // 协议号恒 0
    // 20260913 ZJH 长度 = 单元号 1 + PDU。它**不含自己前面那 6 个字节**
    appendBe16(&out, static_cast<quint16>(1 + pdu.size()));
    out.append(static_cast<char>(nUnitId));
    out.append(pdu);
    return out;
}

bool ModbusTcp::parseMbap(const QByteArray& frame, quint16* pTransId, quint8* pUnitId,
                          QByteArray* pPdu, QString* pErr) {
    if (frame.size() < kMbapSize) {
        if (pErr) *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 帧过短：%1 字节，至少要 %2").arg(frame.size()).arg(kMbapSize);
        return false;
    }
    const quint16 nLen = readBe16(frame, kLenOffset);
    if (nLen < 1) {
        if (pErr) *pErr = QCoreApplication::translate("ModbusTcp", "Modbus MBAP 长度字段为 %1，至少要 1（单元号）").arg(nLen);
        return false;
    }
    // 20260913 ZJH 头里声明的总长与实收要对得上。对不上说明分帧出了问题，宁可报错也不将就解析
    const int nExpect = 6 + nLen;
    if (frame.size() < nExpect) {
        if (pErr) {
            *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 帧不完整：声明 %1 字节，实收 %2").arg(nExpect).arg(frame.size());
        }
        return false;
    }
    if (pTransId) *pTransId = readBe16(frame, 0);
    if (pUnitId)  *pUnitId  = static_cast<quint8>(frame[6]);
    if (pPdu)     *pPdu     = frame.mid(kMbapSize, nLen - 1);
    return true;
}

QString ModbusTcp::exceptionText(quint8 nCode) {
    switch (nCode) {
        case 1:  return QCoreApplication::translate("ModbusTcp", "非法功能码");
        case 2:  return QCoreApplication::translate("ModbusTcp", "非法数据地址");
        case 3:  return QCoreApplication::translate("ModbusTcp", "非法数据值");
        case 4:  return QCoreApplication::translate("ModbusTcp", "从站设备故障");
        default: break;
    }
    return QCoreApplication::translate("ModbusTcp", "未知异常码");
}

bool ModbusTcp::isRejectFrame(const QByteArray& frame) const {
    QByteArray pdu;   // 20261005 ZJH 拆出的 PDU（功能码在第 0 字节）
    // 20261005 ZJH MBAP 都拆不开就是格式坏，不是拒绝；不要文案，传空
    if (!parseMbap(frame, nullptr, nullptr, &pdu, nullptr) || pdu.isEmpty()) return false;
    return (static_cast<quint8>(pdu[0]) & kExceptionBit) != 0;   // 20261005 ZJH 功能码最高位置 1 = 异常应答
}

bool ModbusTcp::answersLastRequest(const QByteArray& frame) const {
    // 20261029 ZJH 主控收窄影响面：没开防护（通道不是 keepLink 口径）一律当本笔的——照旧不核事务号，不回显事务号的网关照常通
    if (!m_bLateReplyGuard) return true;
    quint16 nTrans = 0;   // 20261029 ZJH 应答里的事务号
    // 20261029 ZJH MBAP 都拆不开：不在这里拦，交给解码去报格式错（拦下会让一帧坏报文变成「等到超时」，原因反而看不见）
    if (!parseMbap(frame, &nTrans, nullptr, nullptr, nullptr)) return true;
    return nTrans == m_nTransId;   // 20261029 ZJH 等于最近一次编出的请求的事务号才是本笔的（异常应答同样回显事务号）
}

int ModbusTcp::frameLength(const QByteArray& buf, const Pending&) const {
    // 20260913 ZJH 不够读出长度字段就先不判。注意是 6 不是 7：长度字段自己不计入它声明的长度
    if (buf.size() < 6) return -1;
    const int nTotal = 6 + readBe16(buf, kLenOffset);
    return buf.size() >= nTotal ? nTotal : -1;
}

QByteArray ModbusTcp::encodeReadWords(const QString& strAddr, int nCount) const {
    quint16 nAddr = 0;
    if (!parseAddr(strAddr, &nAddr)) return QByteArray();
    if (nCount <= 0 || nCount > 125) return QByteArray();   // FC03 的协议硬上限是 125

    QByteArray pdu;
    pdu.append(static_cast<char>(kFcReadHolding));
    appendBe16(&pdu, nAddr);
    appendBe16(&pdu, static_cast<quint16>(nCount));
    return buildMbap(++m_nTransId, m_nUnitId, pdu);
}

bool ModbusTcp::decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const {
    QByteArray pdu;
    if (!parseMbap(frame, nullptr, nullptr, &pdu, pErr)) return false;
    if (pdu.isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 应答没有 PDU");
        return false;
    }

    const quint8 nFc = static_cast<quint8>(pdu[0]);
    if (nFc & kExceptionBit) {
        // 20260913 ZJH 异常应答：功能码最高位置 1，次字节是异常码。
        // 文案必须带**原始异常码**，只写中文说明的话现场拿着日志查不了手册
        const quint8 nEx = pdu.size() >= 2 ? static_cast<quint8>(pdu[1]) : 0;
        if (pErr) {
            *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 异常应答：功能码 0x%1，异常码 %2（%3）")
                        .arg(nFc, 2, 16, QLatin1Char('0')).arg(nEx).arg(exceptionText(nEx));
        }
        return false;
    }
    if (nFc != kFcReadHolding) {
        if (pErr) *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 应答功能码 0x%1，期望 0x03").arg(nFc, 2, 16, QLatin1Char('0'));
        return false;
    }
    if (pdu.size() < 2) {
        if (pErr) *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 读应答缺字节数字段");
        return false;
    }

    const int nByteCount = static_cast<quint8>(pdu[1]);
    // 20260913 ZJH 应答字数与请求字数必须相符。不校验的话，应答少给一个字会被悄悄当成
    // 「就读到这些」，上层拿着短一截的数组继续算，错得毫无痕迹
    if (nByteCount != nCount * 2) {
        if (pErr) {
            *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 读应答字节数 %1，按 %2 个字应为 %3")
                        .arg(nByteCount).arg(nCount).arg(nCount * 2);
        }
        return false;
    }
    if (pdu.size() < 2 + nByteCount) {
        if (pErr) *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 读应答数据段不完整");
        return false;
    }

    pOut->clear();
    pOut->reserve(nCount);
    for (int i = 0; i < nCount; ++i) pOut->append(readBe16(pdu, 2 + i * 2));
    return true;
}

QByteArray ModbusTcp::encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const {
    quint16 nAddr = 0;
    if (!parseAddr(strAddr, &nAddr)) return QByteArray();
    if (data.isEmpty() || data.size() > 123) return QByteArray();   // FC16 的协议硬上限是 123

    QByteArray pdu;
    // 20260913 ZJH 一个字用 FC06、多个字用 FC16；forceFc16 打开则一律 FC16（有些老 PLC 不认 FC06）
    if (data.size() == 1 && !m_bForceFc16) {
        pdu.append(static_cast<char>(kFcWriteSingle));
        appendBe16(&pdu, nAddr);
        appendBe16(&pdu, data[0]);
        m_nLastWriteFc = kFcWriteSingle;   // 20261029 ZJH 审核 A4-2：记下本笔写，应答要原样回显起址与值
        m_nLastWriteArg = data[0];          // 20261029 ZJH FC06 回显的是写入的值
    } else {
        const int nWords = static_cast<int>(data.size());
        pdu.append(static_cast<char>(kFcWriteMultiple));
        appendBe16(&pdu, nAddr);
        appendBe16(&pdu, static_cast<quint16>(nWords));
        pdu.append(static_cast<char>(nWords * 2));      // 字节数
        for (quint16 w : data) appendBe16(&pdu, w);
        m_nLastWriteFc = kFcWriteMultiple;                   // 20261029 ZJH 审核 A4-2：记下本笔写，应答要回显起址与数量
        m_nLastWriteArg = static_cast<quint16>(nWords);      // 20261029 ZJH FC16 回显的是字数
    }
    m_nLastWriteAddr = nAddr;   // 20261029 ZJH 两种写都回显起址
    m_bHasLastWrite = true;     // 20261029 ZJH 此后写应答按本笔核回显
    return buildMbap(++m_nTransId, m_nUnitId, pdu);
}

bool ModbusTcp::decodeWriteAck(const QByteArray& frame, QString* pErr) const {
    QByteArray pdu;
    if (!parseMbap(frame, nullptr, nullptr, &pdu, pErr)) return false;
    if (pdu.isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 应答没有 PDU");
        return false;
    }

    const quint8 nFc = static_cast<quint8>(pdu[0]);
    if (nFc & kExceptionBit) {
        const quint8 nEx = pdu.size() >= 2 ? static_cast<quint8>(pdu[1]) : 0;
        if (pErr) {
            *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 异常应答：功能码 0x%1，异常码 %2（%3）")
                        .arg(nFc, 2, 16, QLatin1Char('0')).arg(nEx).arg(exceptionText(nEx));
        }
        return false;
    }
    // 20260913 ZJH 写应答可能是 FC06 的原样回显，也可能是 FC16 的「起址 + 数量」，两个都认
    if (nFc != kFcWriteSingle && nFc != kFcWriteMultiple) {
        if (pErr) {
            *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 写应答功能码 0x%1，期望 0x06 或 0x10").arg(nFc, 2, 16, QLatin1Char('0'));
        }
        return false;
    }
    // 20261029 ZJH 全仓审核 A4-2：编过写请求就核回显——功能码、起址与「数量（FC16）/ 值（FC06）」都要是本笔的。
    // 原来只核功能码，超时不断链口径下别的写迟到的应答会冒充本笔写成功（上层以为写进去了，PLC 其实没收到这一笔）
    // 20261029 ZJH 主控收窄影响面：只在开了防护（keepLink 口径）时核——缺省口径超时即断链，迟到应答到不了，原行为不动
    if (m_bLateReplyGuard && m_bHasLastWrite) {
        // 20261029 ZJH 功能码不是本笔的：别的写的应答
        if (nFc != m_nLastWriteFc) {
            if (pErr) {
                *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 写应答功能码 0x%1，本笔请求是 0x%2")
                            .arg(nFc, 2, 16, QLatin1Char('0')).arg(m_nLastWriteFc, 2, 16, QLatin1Char('0'));
            }
            return false;   // 20261029 ZJH 不认
        }
        // 20261029 ZJH 回显缺字节（FC06 / FC16 的应答 PDU 都是 1 + 2 + 2 字节）
        if (pdu.size() < 5) {
            if (pErr) *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 写应答缺起址 / 数量字段");
            return false;   // 20261029 ZJH 格式坏
        }
        const quint16 nEchoAddr = readBe16(pdu, 1);   // 20261029 ZJH 回显的起址
        const quint16 nEchoArg = readBe16(pdu, 3);    // 20261029 ZJH 回显的数量（FC16）/ 值（FC06）
        // 20261029 ZJH 起址或数量 / 值对不上：别的写的应答
        if (nEchoAddr != m_nLastWriteAddr || nEchoArg != m_nLastWriteArg) {
            if (pErr) {
                *pErr = QCoreApplication::translate("ModbusTcp", "Modbus 写应答回显 起址 %1 / %2，与本笔请求（起址 %3 / %4）不符")
                            .arg(nEchoAddr).arg(nEchoArg).arg(m_nLastWriteAddr).arg(m_nLastWriteArg);
            }
            return false;   // 20261029 ZJH 不认
        }
    }
    return true;
}

}   // namespace quartz::comm
