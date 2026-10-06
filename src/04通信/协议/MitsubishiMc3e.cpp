// 20260913 ZJH M4-P2 Task6：三菱 MC 3E 二进制协议实现。副头之后一律**小端**
#include "MitsubishiMc3e.h"
#include <QRegularExpression>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

namespace {

constexpr int    kHeaderSize   = 9;        // 副头 2 + 网络 1 + PC 1 + IO 2 + 站 1 + 数据长 2
constexpr int    kLenOffset    = 7;        // 数据长字段在头里的下标
constexpr quint16 kIoNumber    = 0x03FF;   // 请求目标模块 IO 号，缺省值
constexpr quint16 kCmdBatchReadWord  = 0x0401;
constexpr quint16 kCmdBatchWriteWord = 0x1401;
constexpr quint16 kSubCmdWord        = 0x0000;

void appendLe16(QByteArray* p, quint16 v) {
    p->append(static_cast<char>(v & 0xFF));
    p->append(static_cast<char>((v >> 8) & 0xFF));
}

// 20260913 ZJH 首软元件是**三字节**小端，不是四字节。多写一字节会把软元件代码挤走
void appendLe24(QByteArray* p, quint32 v) {
    p->append(static_cast<char>(v & 0xFF));
    p->append(static_cast<char>((v >> 8) & 0xFF));
    p->append(static_cast<char>((v >> 16) & 0xFF));
}

quint16 readLe16(const QByteArray& b, int nAt) {
    return static_cast<quint16>(static_cast<quint8>(b[nAt]) | (static_cast<quint8>(b[nAt + 1]) << 8));
}

QByteArray buildRequest(quint8 nNetwork, quint8 nPcNo, quint16 nMonitorTimer, const QByteArray& payload) {
    QByteArray out;
    out.reserve(kHeaderSize + 2 + payload.size());
    out.append(static_cast<char>(0x50));           // 副头，注意它本身按 50 00 的字节序上线
    out.append(static_cast<char>(0x00));
    out.append(static_cast<char>(nNetwork));
    out.append(static_cast<char>(nPcNo));
    appendLe16(&out, kIoNumber);                   // 0x03FF → 线上 FF 03
    out.append(static_cast<char>(0x00));           // 请求目标模块站号
    // 20260913 ZJH 请求数据长 = 监视定时器 2 + payload。**不含头部这 9 个字节**
    appendLe16(&out, static_cast<quint16>(2 + payload.size()));
    appendLe16(&out, nMonitorTimer);
    out.append(payload);
    return out;
}

// 20260913 ZJH 应答的公共校验：头长够不够、结束代码是不是零。返回数据段（结束代码之后）
bool takeResponseData(const QByteArray& frame, QByteArray* pData, QString* pErr) {
    if (frame.size() < kHeaderSize + 2) {
        if (pErr) *pErr = QCoreApplication::translate("MitsubishiMc3e", "MC 3E 应答过短：%1 字节").arg(frame.size());
        return false;
    }
    const int nDataLen = readLe16(frame, kLenOffset);
    if (nDataLen < 2) {
        if (pErr) *pErr = QCoreApplication::translate("MitsubishiMc3e", "MC 3E 应答数据长 %1，至少要 2（结束代码）").arg(nDataLen);
        return false;
    }
    if (frame.size() < kHeaderSize + nDataLen) {
        if (pErr) {
            *pErr = QCoreApplication::translate("MitsubishiMc3e", "MC 3E 应答不完整：声明 %1 字节，实收 %2")
                        .arg(kHeaderSize + nDataLen).arg(frame.size());
        }
        return false;
    }
    const quint16 nEnd = readLe16(frame, kHeaderSize);
    if (nEnd != 0) {
        // 20260913 ZJH 线上是小端（如 59 C0），文案要还原成人读的顺序 0xC059 才对得上手册
        if (pErr) {
            *pErr = QCoreApplication::translate("MitsubishiMc3e", "MC 3E 结束代码 0x%1")
                        .arg(QString::number(nEnd, 16).toUpper().rightJustified(4, QLatin1Char('0')));   // 20260930 ZJH P6h：只大写十六进制数（整句 toUpper 会把英文译文与「0x」一起变大写）
        }
        return false;
    }
    if (pData) *pData = frame.mid(kHeaderSize + 2, nDataLen - 2);
    return true;
}

}   // namespace

MitsubishiMc3e::MitsubishiMc3e(quint8 nNetwork, quint8 nPcNo, quint16 nMonitorTimer)
    : m_nNetwork(nNetwork), m_nPcNo(nPcNo), m_nMonitorTimer(nMonitorTimer) {}

bool MitsubishiMc3e::parseDevice(const QString& strAddr, quint8* pCode, quint32* pNumber) {
    // 20260913 ZJH 切成「字母前缀 + 十进制编号」。ZR 是两个字母，所以不能只看第一个字符
    static const QRegularExpression re(QStringLiteral("^\\s*([A-Za-z]*)\\s*(\\d+)\\s*$"));
    const QRegularExpressionMatch m = re.match(strAddr);
    if (!m.hasMatch()) return false;

    const QString strPrefix = m.captured(1).toUpper();
    bool bOk = false;
    const uint nNum = m.captured(2).toUInt(&bOk);
    if (!bOk) return false;

    quint8 nCode = 0;
    if (strPrefix.isEmpty() || strPrefix == QLatin1String("D")) {
        nCode = 0xA8;   // 20260913 ZJH 无前缀按 D（数据寄存器）——最常用，也是 addrPrefix 留空时的落点
    } else if (strPrefix == QLatin1String("W")) {
        nCode = 0xB4;
    } else if (strPrefix == QLatin1String("R")) {
        nCode = 0xAF;
    } else if (strPrefix == QLatin1String("M")) {
        nCode = 0x90;
    } else if (strPrefix == QLatin1String("ZR")) {
        nCode = 0xB0;
    } else {
        return false;   // 认不出就认不出，绝不按 D 猜
    }

    if (pCode)   *pCode = nCode;
    if (pNumber) *pNumber = nNum;
    return true;
}

bool MitsubishiMc3e::isRejectFrame(const QByteArray& frame) const {
    // 20261005 ZJH 头与结束代码都在（9 字节头 + 2 字节结束代码）、声明长度至少容得下结束代码，且结束代码非 0
    if (frame.size() < kHeaderSize + 2) return false;     // 太短：连结束代码都没有，是格式坏不是拒绝
    if (readLe16(frame, kLenOffset) < 2) return false;     // 声明长度连结束代码都放不下：格式坏
    return readLe16(frame, kHeaderSize) != 0;              // 20261005 ZJH 结束代码非 0 = PLC 拒绝
}

int MitsubishiMc3e::frameLength(const QByteArray& buf, const Pending&) const {
    if (buf.size() < kHeaderSize) return -1;
    const int nTotal = kHeaderSize + readLe16(buf, kLenOffset);
    return buf.size() >= nTotal ? nTotal : -1;
}

QByteArray MitsubishiMc3e::encodeReadWords(const QString& strAddr, int nCount) const {
    quint8  nCode = 0;
    quint32 nNum = 0;
    if (!parseDevice(strAddr, &nCode, &nNum)) return QByteArray();
    if (nCount <= 0 || nCount > maxWordsPerRequest()) return QByteArray();
    if (nNum > 0xFFFFFF) return QByteArray();   // 首软元件只有三字节

    QByteArray payload;
    appendLe16(&payload, kCmdBatchReadWord);
    appendLe16(&payload, kSubCmdWord);
    appendLe24(&payload, nNum);
    payload.append(static_cast<char>(nCode));
    appendLe16(&payload, static_cast<quint16>(nCount));
    return buildRequest(m_nNetwork, m_nPcNo, m_nMonitorTimer, payload);
}

bool MitsubishiMc3e::decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const {
    QByteArray data;
    if (!takeResponseData(frame, &data, pErr)) return false;
    // 20260913 ZJH 与 Modbus 同理：应答点数与请求点数不符要拒，不许悄悄返回短一截的数组
    if (data.size() != nCount * 2) {
        if (pErr) {
            *pErr = QCoreApplication::translate("MitsubishiMc3e", "MC 3E 读应答数据 %1 字节，按 %2 个字应为 %3")
                        .arg(data.size()).arg(nCount).arg(nCount * 2);
        }
        return false;
    }
    pOut->clear();
    pOut->reserve(nCount);
    for (int i = 0; i < nCount; ++i) pOut->append(readLe16(data, i * 2));   // 值也是小端
    return true;
}

QByteArray MitsubishiMc3e::encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const {
    quint8  nCode = 0;
    quint32 nNum = 0;
    if (!parseDevice(strAddr, &nCode, &nNum)) return QByteArray();
    if (data.isEmpty() || data.size() > maxWordsPerRequest()) return QByteArray();
    if (nNum > 0xFFFFFF) return QByteArray();

    QByteArray payload;
    appendLe16(&payload, kCmdBatchWriteWord);
    appendLe16(&payload, kSubCmdWord);
    appendLe24(&payload, nNum);
    payload.append(static_cast<char>(nCode));
    appendLe16(&payload, static_cast<quint16>(data.size()));
    for (quint16 w : data) appendLe16(&payload, w);
    return buildRequest(m_nNetwork, m_nPcNo, m_nMonitorTimer, payload);
}

bool MitsubishiMc3e::decodeWriteAck(const QByteArray& frame, QString* pErr) const {
    // 20260913 ZJH 写应答只有结束代码，没有数据段。takeResponseData 已经把结束代码判掉了
    return takeResponseData(frame, nullptr, pErr);
}

}   // namespace quartz::comm
