// 20260913 ZJH M4 串口切片：Modbus RTU 协议实现
#include "ModbusRtu.h"
#include "AsciiTemplate.h"   // 20260913 ZJH 复用 crc16ModbusOf：同一个算法绝不写第二遍
#include "ModbusTcp.h"       // 20260913 ZJH 复用 exceptionText：异常码含义两边一模一样
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

namespace {

constexpr quint8 kFcReadHolding   = 0x03;
constexpr quint8 kFcWriteSingle   = 0x06;
constexpr quint8 kFcWriteMultiple = 0x10;
constexpr quint8 kExceptionBit    = 0x80;
constexpr int    kCrcSize         = 2;
// 20260913 ZJH 异常应答总长：从站 1 + 功能码 1 + 异常码 1 + CRC 2
constexpr int    kExceptionFrameLen = 5;
// 20260913 ZJH 写应答总长：FC06 是请求原样回显（8），FC16 是「从站+功能码+起址2+数量2+CRC2」（8），两者相同
constexpr int    kWriteAckFrameLen  = 8;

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

ModbusRtu::ModbusRtu(quint8 nSlaveId, bool bForceFc16)
    : m_nSlaveId(nSlaveId), m_bForceFc16(bForceFc16) {}

QByteArray ModbusRtu::withCrc(const QByteArray& body) {
    const quint16 nCrc = crc16ModbusOf(body);
    QByteArray out = body;
    // 20260913 ZJH **低字节在前**。这是 RTU 与 ASCII 模板最容易写混的一处：
    // 那边是四位十六进制文本、高位在前；这边是两个裸字节、低位在前
    out.append(static_cast<char>(nCrc & 0xFF));
    out.append(static_cast<char>((nCrc >> 8) & 0xFF));
    return out;
}

bool ModbusRtu::stripCrc(const QByteArray& frame, QByteArray* pBody, QString* pErr) {
    if (frame.size() < kCrcSize + 2) {
        if (pErr) *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 帧过短：%1 字节").arg(frame.size());
        return false;
    }
    const QByteArray body = frame.left(frame.size() - kCrcSize);
    const quint16 nGot = static_cast<quint16>(static_cast<quint8>(frame[frame.size() - 2])
                       | (static_cast<quint8>(frame[frame.size() - 1]) << 8));
    const quint16 nWant = crc16ModbusOf(body);
    if (nGot != nWant) {
        // 20260913 ZJH 两个值都给出来：只说「CRC 错」没法判断是线路噪声还是字节序写反了。
        // 若两值恰好是彼此的字节交换，那就是把低字节在前写成了高字节在前——一眼可辨
        if (pErr) {
            *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 校验错：收到 0x%1，算出 0x%2")
                        .arg(QString::number(nGot, 16).toUpper().rightJustified(4, QLatin1Char('0')),
                             QString::number(nWant, 16).toUpper().rightJustified(4, QLatin1Char('0')));   // 20260930 ZJH P6h：只大写十六进制数（同上）
        }
        return false;
    }
    if (pBody) *pBody = body;
    return true;
}

bool ModbusRtu::isRejectFrame(const QByteArray& frame) const {
    QByteArray body;   // 20261005 ZJH 去掉 CRC 的帧体：[从站, 功能码, …]
    // 20261005 ZJH CRC 不对 / 太短是格式坏，不是拒绝；不要文案，传空
    if (!stripCrc(frame, &body, nullptr) || body.size() < 2) return false;
    if (static_cast<quint8>(body[0]) != m_nSlaveId) return false;   // 20261005 ZJH 别的从站的应答：不算本通道被拒
    return (static_cast<quint8>(body[1]) & kExceptionBit) != 0;      // 20261005 ZJH 功能码最高位置 1 = 异常应答
}

int ModbusRtu::frameLength(const QByteArray& buf, const Pending& req) const {
    // 20260913 ZJH RTU 报文没有长度字段也没有结束符，真机上靠 3.5 字符静默分帧，
    // 而 Windows 拿不到那个精度。作为主站我们**知道自己问了什么**，于是从请求推期望长度。
    // 至少要 2 个字节才能看到功能码
    if (buf.size() < 2) return -1;

    const quint8 nFc = static_cast<quint8>(buf[1]);
    // 20260913 ZJH 异常应答比正常应答**短**。不先判这一位的话，一条 5 字节的异常应答会被
    // 一直等成「还差好几个字节」，最后超时——用户看到的是「PLC 没回」，而其实它明确回了「地址非法」
    const int nExpect = (nFc & kExceptionBit)
                            ? kExceptionFrameLen
                            : (req.kind == Pending::Kind::Read ? 5 + 2 * req.nWordCount : kWriteAckFrameLen);
    if (nExpect <= 0) return -1;   // 防御：请求字数为 0 时不给出 0，否则调用方读循环空转
    return buf.size() >= nExpect ? nExpect : -1;
}

QByteArray ModbusRtu::encodeReadWords(const QString& strAddr, int nCount) const {
    quint16 nAddr = 0;
    if (!parseAddr(strAddr, &nAddr)) return QByteArray();
    if (nCount <= 0 || nCount > 125) return QByteArray();   // FC03 的协议硬上限

    QByteArray body;
    body.append(static_cast<char>(m_nSlaveId));
    body.append(static_cast<char>(kFcReadHolding));
    appendBe16(&body, nAddr);
    appendBe16(&body, static_cast<quint16>(nCount));
    return withCrc(body);
}

bool ModbusRtu::decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const {
    QByteArray body;
    if (!stripCrc(frame, &body, pErr)) return false;
    if (body.size() < 2) {
        if (pErr) *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 应答过短");
        return false;
    }

    const quint8 nSlave = static_cast<quint8>(body[0]);
    if (nSlave != m_nSlaveId) {
        // 20260913 ZJH 一条 RS-485 上挂多台从站，从站地址不符意味着**收到了别人的应答**。
        // 这在半双工总线上是真会发生的（时序错开），必须拒绝而不是当成自己的数据用
        if (pErr) {
            *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 应答来自从站 %1，本通道问的是 %2").arg(nSlave).arg(m_nSlaveId);
        }
        return false;
    }

    const quint8 nFc = static_cast<quint8>(body[1]);
    if (nFc & kExceptionBit) {
        const quint8 nEx = body.size() >= 3 ? static_cast<quint8>(body[2]) : 0;
        if (pErr) {
            *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 异常应答：功能码 0x%1，异常码 %2（%3）")
                        .arg(nFc, 2, 16, QLatin1Char('0')).arg(nEx).arg(ModbusTcp::exceptionText(nEx));
        }
        return false;
    }
    if (nFc != kFcReadHolding) {
        if (pErr) *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 应答功能码 0x%1，期望 0x03").arg(nFc, 2, 16, QLatin1Char('0'));
        return false;
    }
    if (body.size() < 3) {
        if (pErr) *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 读应答缺字节数字段");
        return false;
    }

    const int nByteCount = static_cast<quint8>(body[2]);
    // 20260913 ZJH 与 TCP 同理：应答字数与请求字数不符一律拒。不校验的话上层会拿着
    // 短一截的数组继续算，错得毫无痕迹
    if (nByteCount != nCount * 2) {
        if (pErr) {
            *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 读应答字节数 %1，按 %2 个字应为 %3")
                        .arg(nByteCount).arg(nCount).arg(nCount * 2);
        }
        return false;
    }
    if (body.size() < 3 + nByteCount) {
        if (pErr) *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 读应答数据段不完整");
        return false;
    }

    pOut->clear();
    pOut->reserve(nCount);
    for (int i = 0; i < nCount; ++i) pOut->append(readBe16(body, 3 + i * 2));   // 数据仍是大端
    return true;
}

QByteArray ModbusRtu::encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const {
    quint16 nAddr = 0;
    if (!parseAddr(strAddr, &nAddr)) return QByteArray();
    if (data.isEmpty() || data.size() > 123) return QByteArray();

    QByteArray body;
    body.append(static_cast<char>(m_nSlaveId));
    // 20260913 ZJH 一个字用 FC06、多个字用 FC16，与 TCP 同口径；forceFc16 供只认 FC16 的老设备
    if (data.size() == 1 && !m_bForceFc16) {
        body.append(static_cast<char>(kFcWriteSingle));
        appendBe16(&body, nAddr);
        appendBe16(&body, data[0]);
    } else {
        const int nWords = static_cast<int>(data.size());
        body.append(static_cast<char>(kFcWriteMultiple));
        appendBe16(&body, nAddr);
        appendBe16(&body, static_cast<quint16>(nWords));
        body.append(static_cast<char>(nWords * 2));
        for (quint16 w : data) appendBe16(&body, w);
    }
    return withCrc(body);
}

bool ModbusRtu::decodeWriteAck(const QByteArray& frame, QString* pErr) const {
    QByteArray body;
    if (!stripCrc(frame, &body, pErr)) return false;
    if (body.size() < 2) {
        if (pErr) *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 应答过短");
        return false;
    }
    const quint8 nSlave = static_cast<quint8>(body[0]);
    if (nSlave != m_nSlaveId) {
        if (pErr) {
            *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 应答来自从站 %1，本通道问的是 %2").arg(nSlave).arg(m_nSlaveId);
        }
        return false;
    }
    const quint8 nFc = static_cast<quint8>(body[1]);
    if (nFc & kExceptionBit) {
        const quint8 nEx = body.size() >= 3 ? static_cast<quint8>(body[2]) : 0;
        if (pErr) {
            *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 异常应答：功能码 0x%1，异常码 %2（%3）")
                        .arg(nFc, 2, 16, QLatin1Char('0')).arg(nEx).arg(ModbusTcp::exceptionText(nEx));
        }
        return false;
    }
    if (nFc != kFcWriteSingle && nFc != kFcWriteMultiple) {
        if (pErr) {
            *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 写应答功能码 0x%1，期望 0x06 或 0x10").arg(nFc, 2, 16, QLatin1Char('0'));
        }
        return false;
    }
    return true;
}

}   // namespace quartz::comm
