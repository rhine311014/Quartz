// 20260913 ZJH M4 串口切片：Modbus RTU 协议实现
#include "ModbusRtu.h"
#include "AsciiTemplate.h"   // 20260913 ZJH 复用 crc16ModbusOf：同一个算法绝不写第二遍
#include "ModbusTcp.h"       // 20260913 ZJH 复用 exceptionText：异常码含义两边一模一样
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

namespace {

constexpr quint8 kFcReadHolding   = 0x03;  // 20261031 ZJH FC03 读保持寄存器
constexpr quint8 kFcWriteSingle   = 0x06;  // 20261031 ZJH FC06 写单个寄存器
constexpr quint8 kFcWriteMultiple = 0x10;  // 20261031 ZJH FC16（0x10）写多个寄存器
constexpr quint8 kExceptionBit    = 0x80;  // 20261031 ZJH 异常应答的功能码最高位置 1
constexpr int    kCrcSize         = 2;     // 20261031 ZJH 帧尾 CRC16 占 2 字节
// 20260913 ZJH 异常应答总长：从站 1 + 功能码 1 + 异常码 1 + CRC 2
constexpr int    kExceptionFrameLen = 5;
// 20260913 ZJH 写应答总长：FC06 是请求原样回显（8），FC16 是「从站+功能码+起址2+数量2+CRC2」（8），两者相同
constexpr int    kWriteAckFrameLen  = 8;

// 20261031 ZJH 按大端（高字节在前）追加一个 16 位字，寄存器地址与数据都用它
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

// 20261031 ZJH 构造：定下从站地址，以及单字写是否也走 FC16
ModbusRtu::ModbusRtu(quint8 nSlaveId, bool bForceFc16)
    : m_nSlaveId(nSlaveId), m_bForceFc16(bForceFc16) {}

// 20261031 ZJH 给帧体追加 CRC16，低字节在前
QByteArray ModbusRtu::withCrc(const QByteArray& body) {
    const quint16 nCrc = crc16ModbusOf(body);  // 20261031 ZJH 按 CRC-16/MODBUS 算帧体的校验值
    QByteArray out = body;                     // 20261031 ZJH 拷一份帧体，在尾部接 CRC
    // 20260913 ZJH **低字节在前**。这是 RTU 与 ASCII 模板最容易写混的一处：
    // 那边是四位十六进制文本、高位在前；这边是两个裸字节、低位在前
    out.append(static_cast<char>(nCrc & 0xFF));
    out.append(static_cast<char>((nCrc >> 8) & 0xFF));  // 20261031 ZJH 再写高字节
    return out;  // 20261031 ZJH 返回带 CRC 的整帧
}

// 20261031 ZJH 校验并剥掉帧尾 CRC：太短或校验不符都失败，pBody 非空时交出去掉 CRC 的帧体
bool ModbusRtu::stripCrc(const QByteArray& frame, QByteArray* pBody, QString* pErr) {
    if (frame.size() < kCrcSize + 2) {  // 20261031 ZJH 至少要 2 字节帧体加 2 字节 CRC
        // 20261031 ZJH 报帧过短，带实收字节数
        if (pErr) *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 帧过短：%1 字节").arg(frame.size());
        return false;                   // 20261031 ZJH 帧过短
    }
    const QByteArray body = frame.left(frame.size() - kCrcSize);  // 20261031 ZJH 去掉末尾 2 字节 CRC 的帧体
    // 20261031 ZJH 收到的 CRC：倒数第二字节是低位，最后一字节是高位
    const quint16 nGot = static_cast<quint16>(static_cast<quint8>(frame[frame.size() - 2])
                       | (static_cast<quint8>(frame[frame.size() - 1]) << 8));
    const quint16 nWant = crc16ModbusOf(body);                    // 20261031 ZJH 按帧体重算的 CRC
    if (nGot != nWant) {  // 20261031 ZJH 收到的与算出的不符
        // 20260913 ZJH 两个值都给出来：只说「CRC 错」没法判断是线路噪声还是字节序写反了。
        // 若两值恰好是彼此的字节交换，那就是把低字节在前写成了高字节在前——一眼可辨
        if (pErr) {
            // 20261031 ZJH 报校验错，收到与算出的两个值都用四位大写十六进制给出
            *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 校验错：收到 0x%1，算出 0x%2")
                        .arg(QString::number(nGot, 16).toUpper().rightJustified(4, QLatin1Char('0')),
                             QString::number(nWant, 16).toUpper().rightJustified(4, QLatin1Char('0')));   // 20260930 ZJH P6h：只大写十六进制数（同上）
        }
        return false;  // 20261031 ZJH 校验不符
    }
    if (pBody) *pBody = body;  // 20261031 ZJH 交出帧体
    return true;               // 20261031 ZJH 校验通过
}

// 20261031 ZJH 是否异常应答：CRC 对、从站地址是本通道的、功能码最高位为 1
bool ModbusRtu::isRejectFrame(const QByteArray& frame) const {
    QByteArray body;   // 20261005 ZJH 去掉 CRC 的帧体：[从站, 功能码, …]
    // 20261005 ZJH CRC 不对 / 太短是格式坏，不是拒绝；不要文案，传空
    if (!stripCrc(frame, &body, nullptr) || body.size() < 2) return false;
    if (static_cast<quint8>(body[0]) != m_nSlaveId) return false;   // 20261005 ZJH 别的从站的应答：不算本通道被拒
    return (static_cast<quint8>(body[1]) & kExceptionBit) != 0;      // 20261005 ZJH 功能码最高位置 1 = 异常应答
}

// 20261031 ZJH 按请求推期望帧长：异常应答 5 字节，读应答 5 加 2N 字节，写应答 8 字节
int ModbusRtu::frameLength(const QByteArray& buf, const Pending& req) const {
    // 20260913 ZJH RTU 报文没有长度字段也没有结束符，真机上靠 3.5 字符静默分帧，
    // 而 Windows 拿不到那个精度。作为主站我们**知道自己问了什么**，于是从请求推期望长度。
    // 至少要 2 个字节才能看到功能码
    if (buf.size() < 2) return -1;

    const quint8 nFc = static_cast<quint8>(buf[1]);  // 20261031 ZJH 功能码在第 1 字节
    // 20260913 ZJH 异常应答比正常应答**短**。不先判这一位的话，一条 5 字节的异常应答会被
    // 一直等成「还差好几个字节」，最后超时——用户看到的是「PLC 没回」，而其实它明确回了「地址非法」
    const int nExpect = (nFc & kExceptionBit)
                            ? kExceptionFrameLen
                            : (req.kind == Pending::Kind::Read ? 5 + 2 * req.nWordCount : kWriteAckFrameLen);
    if (nExpect <= 0) return -1;   // 防御：请求字数为 0 时不给出 0，否则调用方读循环空转
    return buf.size() >= nExpect ? nExpect : -1;  // 20261031 ZJH 收够了返回帧长，否则继续读
}

// 20261031 ZJH 编 FC03 读请求：从站、功能码、起址、字数，再追加 CRC
QByteArray ModbusRtu::encodeReadWords(const QString& strAddr, int nCount) const {
    quint16 nAddr = 0;  // 20261031 ZJH 解析出的寄存器起址
    if (!parseAddr(strAddr, &nAddr)) return QByteArray();   // 20261031 ZJH 地址不是十进制数字，交出空报文
    if (nCount <= 0 || nCount > 125) return QByteArray();   // FC03 的协议硬上限

    QByteArray body;  // 20261031 ZJH 帧体（不含 CRC）
    body.append(static_cast<char>(m_nSlaveId));             // 20261031 ZJH 从站地址
    body.append(static_cast<char>(kFcReadHolding));         // 20261031 ZJH 功能码 03
    appendBe16(&body, nAddr);  // 20261031 ZJH 起址
    appendBe16(&body, static_cast<quint16>(nCount));        // 20261031 ZJH 要读的字数
    return withCrc(body);      // 20261031 ZJH 追加 CRC 得到整帧
}

// 20261031 ZJH 解 FC03 读应答：验 CRC、从站地址与功能码，字节数须等于请求字数的两倍
bool ModbusRtu::decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const {
    QByteArray body;  // 20261031 ZJH 去掉 CRC 的帧体
    if (!stripCrc(frame, &body, pErr)) return false;  // 20261031 ZJH CRC 不对或太短，pErr 已写好
    if (body.size() < 2) {  // 20261031 ZJH 连从站地址加功能码都不够
        // 20261031 ZJH 报应答过短
        if (pErr) *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 应答过短");
        return false;       // 20261031 ZJH 格式错
    }

    const quint8 nSlave = static_cast<quint8>(body[0]);  // 20261031 ZJH 第 0 字节是从站地址
    if (nSlave != m_nSlaveId) {  // 20261031 ZJH 不是本通道问的那台从站
        // 20260913 ZJH 一条 RS-485 上挂多台从站，从站地址不符意味着**收到了别人的应答**。
        // 这在半双工总线上是真会发生的（时序错开），必须拒绝而不是当成自己的数据用
        if (pErr) {
            // 20261031 ZJH 报应答来自别的从站，带两个从站地址
            *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 应答来自从站 %1，本通道问的是 %2").arg(nSlave).arg(m_nSlaveId);
        }
        return false;  // 20261031 ZJH 不认别人的应答
    }

    const quint8 nFc = static_cast<quint8>(body[1]);  // 20261031 ZJH 第 1 字节是功能码
    if (nFc & kExceptionBit) {                        // 20261031 ZJH 最高位为 1：从站回的是异常应答
        const quint8 nEx = body.size() >= 3 ? static_cast<quint8>(body[2]) : 0;  // 20261031 ZJH 第 2 字节是异常码，缺就当 0
        if (pErr) {  // 20261031 ZJH 调用方要原因时才写
            // 20261031 ZJH 报异常应答，带功能码、原始异常码与含义说明
            *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 异常应答：功能码 0x%1，异常码 %2（%3）")
                        .arg(nFc, 2, 16, QLatin1Char('0')).arg(nEx).arg(ModbusTcp::exceptionText(nEx));
        }
        return false;  // 20261031 ZJH PLC 拒绝了这一笔
    }
    if (nFc != kFcReadHolding) {  // 20261031 ZJH 不是 FC03 的应答
        // 20261031 ZJH 报功能码不符，带上实收功能码
        if (pErr) *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 应答功能码 0x%1，期望 0x03").arg(nFc, 2, 16, QLatin1Char('0'));
        return false;             // 20261031 ZJH 格式错
    }
    if (body.size() < 3) {        // 20261031 ZJH 缺字节数字段
        // 20261031 ZJH 报读应答缺字节数字段
        if (pErr) *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 读应答缺字节数字段");
        return false;             // 20261031 ZJH 格式错
    }

    const int nByteCount = static_cast<quint8>(body[2]);  // 20261031 ZJH 第 2 字节是数据段字节数
    // 20260913 ZJH 与 TCP 同理：应答字数与请求字数不符一律拒。不校验的话上层会拿着
    // 短一截的数组继续算，错得毫无痕迹
    if (nByteCount != nCount * 2) {
        if (pErr) {  // 20261031 ZJH 调用方要原因时才写
            // 20261031 ZJH 报字节数不符，带实收字节数、请求字数与应有字节数
            *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 读应答字节数 %1，按 %2 个字应为 %3")
                        .arg(nByteCount).arg(nCount).arg(nCount * 2);
        }
        return false;  // 20261031 ZJH 字数对不上
    }
    if (body.size() < 3 + nByteCount) {  // 20261031 ZJH 数据段比声明的短
        // 20261031 ZJH 报数据段不完整
        if (pErr) *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 读应答数据段不完整");
        return false;                    // 20261031 ZJH 格式错
    }

    pOut->clear();                       // 20261031 ZJH 清掉调用方传进来的旧内容
    pOut->reserve(nCount);               // 20261031 ZJH 预留请求字数
    for (int i = 0; i < nCount; ++i) pOut->append(readBe16(body, 3 + i * 2));   // 数据仍是大端
    return true;  // 20261031 ZJH 解码成功
}

// 20261031 ZJH 编写请求：单字走 FC06，多字或强制时走 FC16，再追加 CRC
QByteArray ModbusRtu::encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const {
    quint16 nAddr = 0;  // 20261031 ZJH 解析出的寄存器起址
    if (!parseAddr(strAddr, &nAddr)) return QByteArray();  // 20261031 ZJH 地址不是十进制数字，交出空报文
    if (data.isEmpty() || data.size() > 123) return QByteArray();  // 20261031 ZJH 空写或超过 FC16 的 123 字上限，交出空报文

    QByteArray body;  // 20261031 ZJH 帧体（不含 CRC）
    body.append(static_cast<char>(m_nSlaveId));                    // 20261031 ZJH 从站地址
    // 20260913 ZJH 一个字用 FC06、多个字用 FC16，与 TCP 同口径；forceFc16 供只认 FC16 的老设备
    if (data.size() == 1 && !m_bForceFc16) {
        body.append(static_cast<char>(kFcWriteSingle));            // 20261031 ZJH 功能码 06
        appendBe16(&body, nAddr);  // 20261031 ZJH 起址
        appendBe16(&body, data[0]);  // 20261031 ZJH 要写的值
    } else {                       // 20261031 ZJH 多字，或强制走 FC16
        const int nWords = static_cast<int>(data.size());  // 20261031 ZJH 要写的字数
        body.append(static_cast<char>(kFcWriteMultiple));  // 20261031 ZJH 功能码 16
        appendBe16(&body, nAddr);  // 20261031 ZJH 起址
        appendBe16(&body, static_cast<quint16>(nWords));   // 20261031 ZJH 字数
        body.append(static_cast<char>(nWords * 2));        // 20261031 ZJH 数据段字节数
        for (quint16 w : data) appendBe16(&body, w);       // 20261031 ZJH 逐字按大端追加数据
    }
    return withCrc(body);  // 20261031 ZJH 追加 CRC 得到整帧
}

// 20261031 ZJH 解写应答：验 CRC 与从站地址，异常应答报原始异常码，功能码须为 06 或 16
bool ModbusRtu::decodeWriteAck(const QByteArray& frame, QString* pErr) const {
    QByteArray body;  // 20261031 ZJH 去掉 CRC 的帧体
    if (!stripCrc(frame, &body, pErr)) return false;  // 20261031 ZJH CRC 不对或太短，pErr 已写好
    if (body.size() < 2) {  // 20261031 ZJH 连从站地址加功能码都不够
        // 20261031 ZJH 报应答过短
        if (pErr) *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 应答过短");
        return false;       // 20261031 ZJH 格式错
    }
    const quint8 nSlave = static_cast<quint8>(body[0]);  // 20261031 ZJH 第 0 字节是从站地址
    if (nSlave != m_nSlaveId) {  // 20261031 ZJH 不是本通道问的那台从站
        if (pErr) {              // 20261031 ZJH 调用方要原因时才写
            // 20261031 ZJH 报应答来自别的从站，带两个从站地址
            *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 应答来自从站 %1，本通道问的是 %2").arg(nSlave).arg(m_nSlaveId);
        }
        return false;            // 20261031 ZJH 不认别人的应答
    }
    const quint8 nFc = static_cast<quint8>(body[1]);  // 20261031 ZJH 第 1 字节是功能码
    if (nFc & kExceptionBit) {                        // 20261031 ZJH 最高位为 1：从站回的是异常应答
        const quint8 nEx = body.size() >= 3 ? static_cast<quint8>(body[2]) : 0;  // 20261031 ZJH 第 2 字节是异常码，缺就当 0
        if (pErr) {  // 20261031 ZJH 调用方要原因时才写
            // 20261031 ZJH 报异常应答，带功能码、原始异常码与含义说明
            *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 异常应答：功能码 0x%1，异常码 %2（%3）")
                        .arg(nFc, 2, 16, QLatin1Char('0')).arg(nEx).arg(ModbusTcp::exceptionText(nEx));
        }
        return false;  // 20261031 ZJH PLC 拒绝了这一笔
    }
    if (nFc != kFcWriteSingle && nFc != kFcWriteMultiple) {  // 20261031 ZJH 既不是 06 也不是 16 的应答
        if (pErr) {    // 20261031 ZJH 调用方要原因时才写
            // 20261031 ZJH 报功能码不符，带上实收功能码
            *pErr = QCoreApplication::translate("ModbusRtu", "Modbus RTU 写应答功能码 0x%1，期望 0x06 或 0x10").arg(nFc, 2, 16, QLatin1Char('0'));
        }
        return false;  // 20261031 ZJH 格式错
    }
    return true;       // 20261031 ZJH 写应答认可
}

}   // namespace quartz::comm
