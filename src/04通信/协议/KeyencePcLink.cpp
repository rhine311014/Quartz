// 20260913 ZJH M4-P2 Task7：基恩士 PC-Link ASCII 协议实现
#include "KeyencePcLink.h"
#include <QRegularExpression>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

namespace {

constexpr char kTerm = '\r';  // 20261031 ZJH 行尾符 CR，见到它就是一帧

// 20260913 ZJH 应答里的错误行形如 E0 / E1 / E4。E 后面跟一位或多位数字
bool isErrorLine(const QByteArray& line, QString* pErr) {
    const QByteArray t = line.trimmed();  // 20261031 ZJH 去掉行尾符与首尾空白
    if (t.size() < 2 || (t[0] != 'E' && t[0] != 'e')) return false;  // 20261031 ZJH 不到两个字符或首字符不是 E：不是错误行
    bool bAllDigit = true;                // 20261031 ZJH E 后面是否全是数字
    for (int i = 1; i < t.size(); ++i) {  // 20261031 ZJH 从第 2 个字符起逐个检查
        if (t[i] < '0' || t[i] > '9') { bAllDigit = false; break; }  // 20261031 ZJH 碰到非数字就记下并停止检查
    }
    if (!bAllDigit) return false;         // 20261031 ZJH 夹了非数字：不是错误行
    // 20260913 ZJH 文案带**原始 E 码**：现场查手册靠的是这个码，不是我们的中文转述
    if (pErr) *pErr = QCoreApplication::translate("KeyencePcLink", "PC-Link 错误应答 %1").arg(QString::fromLatin1(t));
    return true;  // 20261031 ZJH 是错误行
}

}   // namespace

// 20261031 ZJH 规整地址：纯数字补 DM 前缀，带前缀的转大写原样送出，空串原样返回
QString KeyencePcLink::normalizeAddr(const QString& strAddr) {
    const QString s = strAddr.trimmed();  // 20261031 ZJH 去首尾空白
    if (s.isEmpty()) return s;            // 20261031 ZJH 空地址原样返回，调用方据此交出空报文
    // 20260913 ZJH 纯数字就补 DM 前缀；已经带字母前缀的原样送出，不猜也不改写
    static const QRegularExpression reDigits(QStringLiteral("^\\d+$"));
    if (reDigits.match(s).hasMatch()) return QStringLiteral("DM") + s;  // 20261031 ZJH 纯数字：补数据存储器前缀 DM
    return s.toUpper();  // 20261031 ZJH 已带前缀：只转大写
}

// 20261031 ZJH 是否 PLC 明确拒绝：E 后面全是数字的错误行
bool KeyencePcLink::isRejectFrame(const QByteArray& frame) const {
    // 20261005 ZJH 与解码同一个判据（isErrorLine）：E 后面全是数字。不要文案，传空
    return isErrorLine(frame, nullptr);
}

// 20261031 ZJH 按行尾 CR 分帧：帧长含 CR 本身，还没收到 CR 返回 -1
int KeyencePcLink::frameLength(const QByteArray& buf, const Pending&) const {
    const qsizetype nIdx = buf.indexOf(kTerm);   // 20260929 ZJH 行尾符的位置，-1 = 还没收到
    // 20260929 ZJH 规范审查 P1-1：接口按 int 报帧长；接收缓冲只在一个请求的超时窗口内累积，显式转换不会越界
    return nIdx < 0 ? -1 : static_cast<int>(nIdx + 1);   // 含行尾符本身
}

// 20261031 ZJH 编读请求：单点 RD、多点 RDS，地址空或点数越界返回空报文
QByteArray KeyencePcLink::encodeReadWords(const QString& strAddr, int nCount) const {
    const QString strDev = normalizeAddr(strAddr);  // 20261031 ZJH 无前缀补 DM，带前缀转大写
    if (strDev.isEmpty()) return QByteArray();      // 20261031 ZJH 地址为空，交出空报文
    if (nCount <= 0 || nCount > maxWordsPerRequest()) return QByteArray();  // 20261031 ZJH 点数不在 1 到 64，交出空报文

    // 20260913 ZJH 单点用 RD、多点用 RDS。发单点时用 RDS 1 有些机型不认，所以要分流
    if (nCount == 1) return QStringLiteral("RD %1\r").arg(strDev).toLatin1();
    return QStringLiteral("RDS %1 %2\r").arg(strDev).arg(nCount).toLatin1();  // 20261031 ZJH 多点：RDS 地址 点数
}

// 20261031 ZJH 解读应答：E 码报 PLC 拒绝，点数须与请求一致，每个数按十进制解且不超 65535
bool KeyencePcLink::decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const {
    const QByteArray body = frame.trimmed();  // 20261031 ZJH 去掉行尾符与首尾空白
    if (isErrorLine(body, pErr)) return false;  // 20261031 ZJH E 码行：PLC 拒绝，文案已写
    if (body.isEmpty()) {                       // 20261031 ZJH 空应答
        // 20261031 ZJH 报读应答为空
        if (pErr) *pErr = QCoreApplication::translate("KeyencePcLink", "PC-Link 读应答为空");
        return false;  // 20261031 ZJH 格式错
    }

    // 20260913 ZJH 多点应答用空格分隔。simplified 之后再切，容忍对方多打空格
    const QList<QByteArray> parts = body.simplified().split(' ');
    if (parts.size() != nCount) {  // 20261031 ZJH 点数与请求不符
        if (pErr) {                // 20261031 ZJH 调用方要原因时才写
            // 20261031 ZJH 报点数不符，带实收与请求的点数
            *pErr = QCoreApplication::translate("KeyencePcLink", "PC-Link 读应答点数 %1，请求的是 %2").arg(parts.size()).arg(nCount);
        }
        return false;              // 20261031 ZJH 点数对不上
    }

    QVector<quint16> vals;         // 20261031 ZJH 解出的值，全部合法才交出
    vals.reserve(nCount);          // 20261031 ZJH 预留请求点数
    for (const QByteArray& p : parts) {  // 20261031 ZJH 逐个数解析
        bool bOk = false;                // 20261031 ZJH 十进制解析是否成功
        // 20260913 ZJH **十进制**，基数显式写 10。写成 toUInt(&bOk, 0) 会让 "0123" 被当成八进制，
        // 而定宽五位前补零的应答里前导零是常态——那会静默读错
        const uint v = p.toUInt(&bOk, 10);
        if (!bOk || v > 0xFFFF) {  // 20261031 ZJH 不是数字或超出一个字的范围
            if (pErr) {            // 20261031 ZJH 调用方要原因时才写
                // 20261031 ZJH 报含非法数值，带出那一段原文
                *pErr = QCoreApplication::translate("KeyencePcLink", "PC-Link 读应答含非法数值：%1").arg(QString::fromLatin1(p));
            }
            return false;          // 20261031 ZJH 数值非法
        }
        vals.append(static_cast<quint16>(v));  // 20261031 ZJH 收下这个字
    }
    *pOut = vals;  // 20261031 ZJH 全部合法才写出
    return true;   // 20261031 ZJH 解码成功
}

// 20261031 ZJH 编写请求：单点 WR 地址 值，多点 WRS 地址 点数 各值，数值按十进制写
QByteArray KeyencePcLink::encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const {
    const QString strDev = normalizeAddr(strAddr);  // 20261031 ZJH 无前缀补 DM，带前缀转大写
    if (strDev.isEmpty()) return QByteArray();      // 20261031 ZJH 地址为空，交出空报文
    if (data.isEmpty() || data.size() > maxWordsPerRequest()) return QByteArray();  // 20261031 ZJH 空写或点数超上限，交出空报文

    if (data.size() == 1) {  // 20261031 ZJH 单点用 WR
        return QStringLiteral("WR %1 %2\r").arg(strDev).arg(data[0]).toLatin1();    // 20261031 ZJH WR 地址 值，加行尾 CR
    }
    QString s = QStringLiteral("WRS %1 %2").arg(strDev).arg(data.size());           // 20261031 ZJH 多点：WRS 地址 点数
    for (quint16 w : data) s += QStringLiteral(" %1").arg(w);                       // 20261031 ZJH 逐个追加空格与十进制值
    s += QStringLiteral("\r");  // 20261031 ZJH 行尾 CR
    return s.toLatin1();        // 20261031 ZJH 转成 ASCII 字节
}

// 20261031 ZJH 解写应答：E 码报 PLC 拒绝，OK 为成功，其余算格式错
bool KeyencePcLink::decodeWriteAck(const QByteArray& frame, QString* pErr) const {
    const QByteArray body = frame.trimmed();  // 20261031 ZJH 去掉行尾符与首尾空白
    if (isErrorLine(body, pErr)) return false;  // 20261031 ZJH E 码行：PLC 拒绝，文案已写
    if (body == QByteArrayLiteral("OK") || body == QByteArrayLiteral("ok")) return true;  // 20261031 ZJH 全大写 OK 或全小写 ok 即写成功
    if (pErr) {  // 20261031 ZJH 调用方要原因时才写
        // 20261031 ZJH 报写应答不是 OK，带出原文
        *pErr = QCoreApplication::translate("KeyencePcLink", "PC-Link 写应答不是 OK：%1").arg(QString::fromLatin1(body));
    }
    return false;  // 20261031 ZJH 认不出的应答
}

}   // namespace quartz::comm
