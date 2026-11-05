// 20260913 ZJH M4-P2 Task6：三菱 MC 3E 二进制协议实现。副头之后一律**小端**
#include "MitsubishiMc3e.h"
#include <QRegularExpression>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

namespace {

constexpr int    kHeaderSize   = 9;        // 副头 2 + 网络 1 + PC 1 + IO 2 + 站 1 + 数据长 2
constexpr int    kLenOffset    = 7;        // 数据长字段在头里的下标
constexpr quint16 kIoNumber    = 0x03FF;   // 请求目标模块 IO 号，缺省值
constexpr quint16 kCmdBatchReadWord  = 0x0401;  // 20261031 ZJH 指令：成批读（字单位）
constexpr quint16 kCmdBatchWriteWord = 0x1401;  // 20261031 ZJH 指令：成批写（字单位）
constexpr quint16 kSubCmdWord        = 0x0000;  // 20261031 ZJH 子指令：按字访问

// 20261031 ZJH 按小端（低字节在前）追加一个 16 位字
void appendLe16(QByteArray* p, quint16 v) {
    p->append(static_cast<char>(v & 0xFF));     // 20261031 ZJH 先写低字节
    p->append(static_cast<char>((v >> 8) & 0xFF));  // 20261031 ZJH 再写高字节
}

// 20260913 ZJH 首软元件是**三字节**小端，不是四字节。多写一字节会把软元件代码挤走
void appendLe24(QByteArray* p, quint32 v) {
    p->append(static_cast<char>(v & 0xFF));  // 20261031 ZJH 最低字节
    p->append(static_cast<char>((v >> 8) & 0xFF));  // 20261031 ZJH 中间字节
    p->append(static_cast<char>((v >> 16) & 0xFF));  // 20261031 ZJH 最高字节
}

// 20261031 ZJH 从 nAt 起按小端读出一个 16 位字，调用方保证两个字节都在
quint16 readLe16(const QByteArray& b, int nAt) {
    // 20261031 ZJH 低字节与左移 8 位的高字节拼合
    return static_cast<quint16>(static_cast<quint8>(b[nAt]) | (static_cast<quint8>(b[nAt + 1]) << 8));
}

// 20261031 ZJH 拼完整请求：9 字节请求头，再接监视定时器与载荷
QByteArray buildRequest(quint8 nNetwork, quint8 nPcNo, quint16 nMonitorTimer, const QByteArray& payload) {
    QByteArray out;  // 20261031 ZJH 拼好的整帧
    out.reserve(kHeaderSize + 2 + payload.size());  // 20261031 ZJH 预留头、定时器与载荷的总长
    out.append(static_cast<char>(0x50));           // 副头，注意它本身按 50 00 的字节序上线
    out.append(static_cast<char>(0x00));           // 20261031 ZJH 副头第二字节 00
    out.append(static_cast<char>(nNetwork));       // 20261031 ZJH 网络号
    out.append(static_cast<char>(nPcNo));          // 20261031 ZJH PC 号
    appendLe16(&out, kIoNumber);                   // 0x03FF → 线上 FF 03
    out.append(static_cast<char>(0x00));           // 请求目标模块站号
    // 20260913 ZJH 请求数据长 = 监视定时器 2 + payload。**不含头部这 9 个字节**
    appendLe16(&out, static_cast<quint16>(2 + payload.size()));
    appendLe16(&out, nMonitorTimer);               // 20261031 ZJH 监视定时器，小端
    out.append(payload);  // 20261031 ZJH 载荷：指令、子指令、首软元件、代码、点数与数据
    return out;           // 20261031 ZJH 返回整帧
}

// 20260913 ZJH 应答的公共校验：头长够不够、结束代码是不是零。返回数据段（结束代码之后）
bool takeResponseData(const QByteArray& frame, QByteArray* pData, QString* pErr) {
    if (frame.size() < kHeaderSize + 2) {  // 20261031 ZJH 连头加结束代码都不够
        // 20261031 ZJH 报应答过短，带实收字节数
        if (pErr) *pErr = QCoreApplication::translate("MitsubishiMc3e", "MC 3E 应答过短：%1 字节").arg(frame.size());
        return false;                      // 20261031 ZJH 帧过短
    }
    const int nDataLen = readLe16(frame, kLenOffset);  // 20261031 ZJH 应答数据长：结束代码加数据段的字节数
    if (nDataLen < 2) {                    // 20261031 ZJH 连 2 字节的结束代码都放不下
        // 20261031 ZJH 报数据长非法，带出该字段的值
        if (pErr) *pErr = QCoreApplication::translate("MitsubishiMc3e", "MC 3E 应答数据长 %1，至少要 2（结束代码）").arg(nDataLen);
        return false;                      // 20261031 ZJH 数据长非法
    }
    if (frame.size() < kHeaderSize + nDataLen) {  // 20261031 ZJH 实收比头里声明的短
        if (pErr) {                        // 20261031 ZJH 调用方要原因时才写
            // 20261031 ZJH 报应答不完整，带声明与实收字节数
            *pErr = QCoreApplication::translate("MitsubishiMc3e", "MC 3E 应答不完整：声明 %1 字节，实收 %2")
                        .arg(kHeaderSize + nDataLen).arg(frame.size());
        }
        return false;  // 20261031 ZJH 应答不完整
    }
    const quint16 nEnd = readLe16(frame, kHeaderSize);  // 20261031 ZJH 结束代码紧跟在 9 字节头之后
    if (nEnd != 0) {   // 20261031 ZJH 非 0 表示 PLC 报错
        // 20260913 ZJH 线上是小端（如 59 C0），文案要还原成人读的顺序 0xC059 才对得上手册
        if (pErr) {
            // 20261031 ZJH 报结束代码，按四位大写十六进制给出
            *pErr = QCoreApplication::translate("MitsubishiMc3e", "MC 3E 结束代码 0x%1")
                        .arg(QString::number(nEnd, 16).toUpper().rightJustified(4, QLatin1Char('0')));   // 20260930 ZJH P6h：只大写十六进制数（整句 toUpper 会把英文译文与「0x」一起变大写）
        }
        return false;  // 20261031 ZJH PLC 拒绝了这一笔
    }
    if (pData) *pData = frame.mid(kHeaderSize + 2, nDataLen - 2);  // 20261031 ZJH 交出结束代码之后的数据段
    return true;       // 20261031 ZJH 应答正常
}

}   // namespace

// 20261031 ZJH 构造：定下网络号、PC 号与监视定时器
MitsubishiMc3e::MitsubishiMc3e(quint8 nNetwork, quint8 nPcNo, quint16 nMonitorTimer)
    : m_nNetwork(nNetwork), m_nPcNo(nPcNo), m_nMonitorTimer(nMonitorTimer) {}

// 20261031 ZJH 解析软元件地址：字母前缀加十进制编号，只认 D W R M ZR，无前缀按 D
bool MitsubishiMc3e::parseDevice(const QString& strAddr, quint8* pCode, quint32* pNumber) {
    // 20260913 ZJH 切成「字母前缀 + 十进制编号」。ZR 是两个字母，所以不能只看第一个字符
    static const QRegularExpression re(QStringLiteral("^\\s*([A-Za-z]*)\\s*(\\d+)\\s*$"));
    const QRegularExpressionMatch m = re.match(strAddr);  // 20261031 ZJH 按正则切地址
    if (!m.hasMatch()) return false;                      // 20261031 ZJH 格式不对，认不出

    const QString strPrefix = m.captured(1).toUpper();    // 20261031 ZJH 前缀统一转大写
    bool bOk = false;  // 20261031 ZJH 编号解析是否成功
    const uint nNum = m.captured(2).toUInt(&bOk);         // 20261031 ZJH 十进制编号
    if (!bOk) return false;  // 20261031 ZJH 编号超出无符号整数范围

    quint8 nCode = 0;   // 20261031 ZJH 软元件代码，下面按前缀定
    if (strPrefix.isEmpty() || strPrefix == QLatin1String("D")) {  // 20261031 ZJH 无前缀或 D：数据寄存器
        nCode = 0xA8;   // 20260913 ZJH 无前缀按 D（数据寄存器）——最常用，也是 addrPrefix 留空时的落点
    } else if (strPrefix == QLatin1String("W")) {                  // 20261031 ZJH W：链接寄存器
        nCode = 0xB4;   // 20261031 ZJH W 的软元件代码
    } else if (strPrefix == QLatin1String("R")) {  // 20261031 ZJH R：文件寄存器
        nCode = 0xAF;   // 20261031 ZJH R 的软元件代码
    } else if (strPrefix == QLatin1String("M")) {  // 20261031 ZJH M：内部继电器
        nCode = 0x90;   // 20261031 ZJH M 的软元件代码
    } else if (strPrefix == QLatin1String("ZR")) {  // 20261031 ZJH ZR：文件寄存器（连号访问）
        nCode = 0xB0;   // 20261031 ZJH ZR 的软元件代码
    } else {            // 20261031 ZJH 其余前缀都不认
        return false;   // 认不出就认不出，绝不按 D 猜
    }

    if (pCode)   *pCode = nCode;  // 20261031 ZJH 写出软元件代码
    if (pNumber) *pNumber = nNum;  // 20261031 ZJH 写出编号
    return true;                   // 20261031 ZJH 解析成功
}

// 20261031 ZJH 是否 PLC 明确拒绝：头与结束代码都在，且结束代码非 0
bool MitsubishiMc3e::isRejectFrame(const QByteArray& frame) const {
    // 20261005 ZJH 头与结束代码都在（9 字节头 + 2 字节结束代码）、声明长度至少容得下结束代码，且结束代码非 0
    if (frame.size() < kHeaderSize + 2) return false;     // 太短：连结束代码都没有，是格式坏不是拒绝
    if (readLe16(frame, kLenOffset) < 2) return false;     // 声明长度连结束代码都放不下：格式坏
    return readLe16(frame, kHeaderSize) != 0;              // 20261005 ZJH 结束代码非 0 = PLC 拒绝
}

// 20261031 ZJH 按头里的数据长分帧：总长 = 9 字节头 + 数据长，不够一帧返回 -1
int MitsubishiMc3e::frameLength(const QByteArray& buf, const Pending&) const {
    if (buf.size() < kHeaderSize) return -1;  // 20261031 ZJH 连头都不够，还看不到数据长
    const int nTotal = kHeaderSize + readLe16(buf, kLenOffset);  // 20261031 ZJH 本帧总字节数
    return buf.size() >= nTotal ? nTotal : -1;                   // 20261031 ZJH 收够了返回帧长，否则继续读
}

// 20261031 ZJH 编成批读字请求：软元件认不出、点数不在 1 到 960 或编号超三字节都返回空报文
QByteArray MitsubishiMc3e::encodeReadWords(const QString& strAddr, int nCount) const {
    quint8  nCode = 0;  // 20261031 ZJH 软元件代码
    quint32 nNum = 0;   // 20261031 ZJH 软元件编号
    if (!parseDevice(strAddr, &nCode, &nNum)) return QByteArray();  // 20261031 ZJH 软元件认不出，交出空报文
    if (nCount <= 0 || nCount > maxWordsPerRequest()) return QByteArray();  // 20261031 ZJH 点数越界，交出空报文
    if (nNum > 0xFFFFFF) return QByteArray();   // 首软元件只有三字节

    QByteArray payload;  // 20261031 ZJH 载荷：指令、子指令、首软元件、代码、点数
    appendLe16(&payload, kCmdBatchReadWord);    // 20261031 ZJH 指令：成批读
    appendLe16(&payload, kSubCmdWord);          // 20261031 ZJH 子指令：字单位
    appendLe24(&payload, nNum);                 // 20261031 ZJH 首软元件编号，三字节小端
    payload.append(static_cast<char>(nCode));   // 20261031 ZJH 软元件代码
    appendLe16(&payload, static_cast<quint16>(nCount));  // 20261031 ZJH 读的点数
    return buildRequest(m_nNetwork, m_nPcNo, m_nMonitorTimer, payload);  // 20261031 ZJH 套上请求头
}

// 20261031 ZJH 解成批读应答：先过公共校验，数据字节数须等于点数的两倍，值按小端取
bool MitsubishiMc3e::decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const {
    QByteArray data;  // 20261031 ZJH 结束代码之后的数据段
    if (!takeResponseData(frame, &data, pErr)) return false;  // 20261031 ZJH 头不全或结束代码非 0，pErr 已写好
    // 20260913 ZJH 与 Modbus 同理：应答点数与请求点数不符要拒，不许悄悄返回短一截的数组
    if (data.size() != nCount * 2) {
        if (pErr) {  // 20261031 ZJH 调用方要原因时才写
            // 20261031 ZJH 报数据字节数不符，带实收字节数、点数与应有字节数
            *pErr = QCoreApplication::translate("MitsubishiMc3e", "MC 3E 读应答数据 %1 字节，按 %2 个字应为 %3")
                        .arg(data.size()).arg(nCount).arg(nCount * 2);
        }
        return false;  // 20261031 ZJH 点数对不上
    }
    pOut->clear();     // 20261031 ZJH 清掉调用方传进来的旧内容
    pOut->reserve(nCount);  // 20261031 ZJH 预留点数
    for (int i = 0; i < nCount; ++i) pOut->append(readLe16(data, i * 2));   // 值也是小端
    return true;            // 20261031 ZJH 解码成功
}

// 20261031 ZJH 编成批写字请求：软元件认不出、点数越界或编号超三字节都返回空报文
QByteArray MitsubishiMc3e::encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const {
    quint8  nCode = 0;  // 20261031 ZJH 软元件代码
    quint32 nNum = 0;   // 20261031 ZJH 软元件编号
    if (!parseDevice(strAddr, &nCode, &nNum)) return QByteArray();  // 20261031 ZJH 软元件认不出，交出空报文
    if (data.isEmpty() || data.size() > maxWordsPerRequest()) return QByteArray();  // 20261031 ZJH 空写或点数超上限，交出空报文
    if (nNum > 0xFFFFFF) return QByteArray();                       // 20261031 ZJH 首软元件只有三字节

    QByteArray payload;  // 20261031 ZJH 载荷：指令、子指令、首软元件、代码、点数、数据
    appendLe16(&payload, kCmdBatchWriteWord);                       // 20261031 ZJH 指令：成批写
    appendLe16(&payload, kSubCmdWord);  // 20261031 ZJH 子指令：字单位
    appendLe24(&payload, nNum);         // 20261031 ZJH 首软元件编号，三字节小端
    payload.append(static_cast<char>(nCode));                       // 20261031 ZJH 软元件代码
    appendLe16(&payload, static_cast<quint16>(data.size()));        // 20261031 ZJH 写的点数
    for (quint16 w : data) appendLe16(&payload, w);                 // 20261031 ZJH 逐字按小端追加数据
    return buildRequest(m_nNetwork, m_nPcNo, m_nMonitorTimer, payload);  // 20261031 ZJH 套上请求头
}

// 20261031 ZJH 解写应答：只过公共校验（头长与结束代码）
bool MitsubishiMc3e::decodeWriteAck(const QByteArray& frame, QString* pErr) const {
    // 20260913 ZJH 写应答只有结束代码，没有数据段。takeResponseData 已经把结束代码判掉了
    return takeResponseData(frame, nullptr, pErr);
}

}   // namespace quartz::comm
