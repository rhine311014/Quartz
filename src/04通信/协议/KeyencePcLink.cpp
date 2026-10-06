// 20260913 ZJH M4-P2 Task7：基恩士 PC-Link ASCII 协议实现
#include "KeyencePcLink.h"
#include <QRegularExpression>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

namespace {

constexpr char kTerm = '\r';

// 20260913 ZJH 应答里的错误行形如 E0 / E1 / E4。E 后面跟一位或多位数字
bool isErrorLine(const QByteArray& line, QString* pErr) {
    const QByteArray t = line.trimmed();
    if (t.size() < 2 || (t[0] != 'E' && t[0] != 'e')) return false;
    bool bAllDigit = true;
    for (int i = 1; i < t.size(); ++i) {
        if (t[i] < '0' || t[i] > '9') { bAllDigit = false; break; }
    }
    if (!bAllDigit) return false;
    // 20260913 ZJH 文案带**原始 E 码**：现场查手册靠的是这个码，不是我们的中文转述
    if (pErr) *pErr = QCoreApplication::translate("KeyencePcLink", "PC-Link 错误应答 %1").arg(QString::fromLatin1(t));
    return true;
}

}   // namespace

QString KeyencePcLink::normalizeAddr(const QString& strAddr) {
    const QString s = strAddr.trimmed();
    if (s.isEmpty()) return s;
    // 20260913 ZJH 纯数字就补 DM 前缀；已经带字母前缀的原样送出，不猜也不改写
    static const QRegularExpression reDigits(QStringLiteral("^\\d+$"));
    if (reDigits.match(s).hasMatch()) return QStringLiteral("DM") + s;
    return s.toUpper();
}

bool KeyencePcLink::isRejectFrame(const QByteArray& frame) const {
    // 20261005 ZJH 与解码同一个判据（isErrorLine）：E 后面全是数字。不要文案，传空
    return isErrorLine(frame, nullptr);
}

int KeyencePcLink::frameLength(const QByteArray& buf, const Pending&) const {
    const qsizetype nIdx = buf.indexOf(kTerm);   // 20260929 ZJH 行尾符的位置，-1 = 还没收到
    // 20260929 ZJH 规范审查 P1-1：接口按 int 报帧长；接收缓冲只在一个请求的超时窗口内累积，显式转换不会越界
    return nIdx < 0 ? -1 : static_cast<int>(nIdx + 1);   // 含行尾符本身
}

QByteArray KeyencePcLink::encodeReadWords(const QString& strAddr, int nCount) const {
    const QString strDev = normalizeAddr(strAddr);
    if (strDev.isEmpty()) return QByteArray();
    if (nCount <= 0 || nCount > maxWordsPerRequest()) return QByteArray();

    // 20260913 ZJH 单点用 RD、多点用 RDS。发单点时用 RDS 1 有些机型不认，所以要分流
    if (nCount == 1) return QStringLiteral("RD %1\r").arg(strDev).toLatin1();
    return QStringLiteral("RDS %1 %2\r").arg(strDev).arg(nCount).toLatin1();
}

bool KeyencePcLink::decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const {
    const QByteArray body = frame.trimmed();
    if (isErrorLine(body, pErr)) return false;
    if (body.isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("KeyencePcLink", "PC-Link 读应答为空");
        return false;
    }

    // 20260913 ZJH 多点应答用空格分隔。simplified 之后再切，容忍对方多打空格
    const QList<QByteArray> parts = body.simplified().split(' ');
    if (parts.size() != nCount) {
        if (pErr) {
            *pErr = QCoreApplication::translate("KeyencePcLink", "PC-Link 读应答点数 %1，请求的是 %2").arg(parts.size()).arg(nCount);
        }
        return false;
    }

    QVector<quint16> vals;
    vals.reserve(nCount);
    for (const QByteArray& p : parts) {
        bool bOk = false;
        // 20260913 ZJH **十进制**，基数显式写 10。写成 toUInt(&bOk, 0) 会让 "0123" 被当成八进制，
        // 而定宽五位前补零的应答里前导零是常态——那会静默读错
        const uint v = p.toUInt(&bOk, 10);
        if (!bOk || v > 0xFFFF) {
            if (pErr) {
                *pErr = QCoreApplication::translate("KeyencePcLink", "PC-Link 读应答含非法数值：%1").arg(QString::fromLatin1(p));
            }
            return false;
        }
        vals.append(static_cast<quint16>(v));
    }
    *pOut = vals;
    return true;
}

QByteArray KeyencePcLink::encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const {
    const QString strDev = normalizeAddr(strAddr);
    if (strDev.isEmpty()) return QByteArray();
    if (data.isEmpty() || data.size() > maxWordsPerRequest()) return QByteArray();

    if (data.size() == 1) {
        return QStringLiteral("WR %1 %2\r").arg(strDev).arg(data[0]).toLatin1();
    }
    QString s = QStringLiteral("WRS %1 %2").arg(strDev).arg(data.size());
    for (quint16 w : data) s += QStringLiteral(" %1").arg(w);
    s += QStringLiteral("\r");
    return s.toLatin1();
}

bool KeyencePcLink::decodeWriteAck(const QByteArray& frame, QString* pErr) const {
    const QByteArray body = frame.trimmed();
    if (isErrorLine(body, pErr)) return false;
    if (body == QByteArrayLiteral("OK") || body == QByteArrayLiteral("ok")) return true;
    if (pErr) {
        *pErr = QCoreApplication::translate("KeyencePcLink", "PC-Link 写应答不是 OK：%1").arg(QString::fromLatin1(body));
    }
    return false;
}

}   // namespace quartz::comm
