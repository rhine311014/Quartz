// 20261005 ZJH BetterVision 对位复刻 P1-2：基恩士 KV 上位链路 BV 口径方言实现（帧形见头文件）
#include "KeyencePcLinkBv.h"
#include <QCoreApplication>     // 20261005 ZJH 报错文案的翻译（QCoreApplication::translate）
#include <QRegularExpression>   // 20261005 ZJH 地址切分
#include <algorithm>            // 20261005 ZJH std::clamp

namespace quartz::comm {

namespace {

constexpr char kCr = '\r';   // 20261005 ZJH 回车 0x0D：CR 结束符本身，也是 CRLF 的前半
constexpr char kLf = '\n';   // 20261005 ZJH 换行 0x0A：CRLF 的后半

// 20261005 ZJH 应答里的错误行：**恰好两个字符**，E 后面跟一位数字（KV 上位链路只有 E0 / E1 / E2 / E4 / E5 / E6）。pErr 可空（只做判定时）。
// 评审 R7 修正：原来「E 后面全是数字」也算，可 .H 口径读 1 个字时应答正文恰好是一个 4 位十六进制字，
// 0xE000–0xE999 里后三位全是十进制数字的 1000 个值（例如 −6000 = E890）会被误判成 PLC 拒绝；
// 错误码只有两位，数据字永远是四位，按长度一刀切开就不会混淆
bool isErrorLine(const QByteArray& line, QString* pErr) {
    const QByteArray t = line.trimmed();   // 20261005 ZJH 去掉结束符与首尾空白
    // 20261005 ZJH 不是两个字符：不是错误行（4 位的 E890 是数据字）
    if (t.size() != 2) {
        return false;   // 20261005 ZJH 交给数据解析
    }
    // 20261005 ZJH 首字符不是 E：不是错误行
    if (t[0] != 'E' && t[0] != 'e') {
        return false;   // 20261005 ZJH 交给数据解析
    }
    // 20261005 ZJH 第二个字符不是数字：不是错误行（如 EC 这种残帧交给数据解析去报格式错）
    if (t[1] < '0' || t[1] > '9') {
        return false;   // 20261005 ZJH 交给数据解析
    }
    // 20261005 ZJH 文案带**原始 E 码**：现场查手册靠的是这个码，不是我们的中文转述
    if (pErr) {
        // 20261031 ZJH 报错误应答，带原始 E 码
        *pErr = QCoreApplication::translate("KeyencePcLinkBv", "PC-Link(BV) 错误应答 %1").arg(QString::fromLatin1(t));
    }
    return true;   // 20261005 ZJH 是错误行
}

// 20261005 ZJH 一个字 → 4 位大写十六进制（0x000A → "000A"，0xEC78 → "EC78"）。手写查表，不经 QString 的大小写转换
QByteArray hex4(quint16 nWord) {
    static const char kDigits[] = "0123456789ABCDEF";   // 大写十六进制数字表（05 §6.6：基恩士上位链路是大写）
    QByteArray out(4, '0');                              // 定宽 4 位，先全填 0
    // 20261005 ZJH 从最低位往最高位填，共 4 位
    for (int i = 3; i >= 0; --i) {
        out[i] = kDigits[nWord & 0x0F];                  // 取低 4 位对应的数字
        nWord = static_cast<quint16>(nWord >> 4);        // 右移一位十六进制
    }
    return out;   // 4 个字符，高位在前
}

// 20261005 ZJH 4 个字符的十六进制 → 一个字；长度不是 4 或夹了非十六进制字符返回 false。
// 刻意**只认 4 位**：KV 的 .H 应答永远是 4 位，收到 5 位（比如误配成无后缀十进制口径的 00123）要报错，不能将错就错
bool parseHex4(const QByteArray& tok, quint16* pOut) {
    // 20261005 ZJH 不是定宽 4 位：格式错
    if (tok.size() != 4) {
        return false;   // 20261005 ZJH 解析失败
    }
    quint16 nVal = 0;                                     // 累加结果
    // 20261005 ZJH 逐字符换算
    for (char c : tok) {
        int nDigit = -1;                                  // 这一位的数值，-1 = 非法
        if (c >= '0' && c <= '9') nDigit = c - '0';                // 0-9
        else if (c >= 'A' && c <= 'F') nDigit = c - 'A' + 10;      // A-F（KV 发的就是大写）
        else if (c >= 'a' && c <= 'f') nDigit = c - 'a' + 10;      // a-f：宽容小写，值不会因此错
        // 20261005 ZJH 非十六进制字符：格式错
        if (nDigit < 0) {
            return false;   // 20261005 ZJH 解析失败
        }
        nVal = static_cast<quint16>((nVal << 4) | nDigit);  // 左移一位十六进制再并入
    }
    *pOut = nVal;   // 写出结果
    return true;    // 解析成功
}

}   // namespace

// 20261031 ZJH 构造：收下方言选项，并把单帧上限钳到 1 到 1000
KeyencePcLinkBv::KeyencePcLinkBv(KeyencePcLinkBvOptions opts) : m_opts(opts) {
    // 20261005 ZJH 上限钳到 [1, 1000]：0 或负数会让每次请求都编码失败，超过 1000 KV 会回错
    m_opts.nMaxWordsPerRequest = std::clamp(m_opts.nMaxWordsPerRequest, 1, kMaxWordsHardLimit);
}

// 20261031 ZJH 当前结束符字节：CR 或 CR LF
QByteArray KeyencePcLinkBv::terminator() const {
    // 20261005 ZJH BV 配置的字面量 "CR" / "CRLF" 在打开端口时才换成字节（05 §2.2），这里就是那一步
    return m_opts.bCrLf ? QByteArrayLiteral("\r\n") : QByteArrayLiteral("\r");
}

// 20261031 ZJH 解析地址：区名加编号，区只认 DM / EM，无前缀按 DM，编号 0 到 99999
bool KeyencePcLinkBv::parseDevice(const QString& strAddr, QString* pZone, int* pNumber) {
    // 20261005 ZJH 切成「字母前缀 + 十进制编号」，前后空白容忍；不认后缀（.H 由本方言自己加）
    static const QRegularExpression re(QStringLiteral("^\\s*([A-Za-z]*)\\s*(\\d+)\\s*$"));
    const QRegularExpressionMatch m = re.match(strAddr);   // 匹配结果
    // 20261005 ZJH 形状都不对（含后缀、含符号）
    if (!m.hasMatch()) {
        return false;   // 20261005 ZJH 认不出
    }

    QString strZone = m.captured(1).toUpper();              // 区名，统一大写
    if (strZone.isEmpty()) strZone = QStringLiteral("DM");  // 20261005 ZJH 无前缀按 DM（区序号 0，现场缺省）
    // 20261005 ZJH 只认 DM / EM 两个区（05 §2.1：62 / 65 的地址区表只有 0:DM、1:EM）
    if (strZone != QLatin1String("DM") && strZone != QLatin1String("EM")) {
        return false;   // 20261005 ZJH 别的区编不出 BV 帧
    }

    bool bOk = false;                                       // 编号是否解析成功
    const qlonglong nNum = m.captured(2).toLongLong(&bOk);  // 用 64 位接，防止超长数字串回绕
    // 20261005 ZJH 编号超出 5 位：编不出 BV 帧
    if (!bOk || nNum < 0 || nNum > kMaxAddress) {
        return false;   // 20261005 ZJH 认不出
    }

    if (pZone) *pZone = strZone;                            // 写出区名
    if (pNumber) *pNumber = static_cast<int>(nNum);         // 写出编号（已确认在 int 范围内）
    return true;                                            // 解析成功
}

// 20261031 ZJH 拼帧里的软元件字段：区名、5 位补零编号、后缀 .H，地址认不出返回空
QByteArray KeyencePcLinkBv::deviceField(const QString& strAddr) const {
    QString strZone;   // 区名 DM / EM
    int nNum = 0;      // 编号
    // 20261005 ZJH 认不出：空，调用方交出空报文
    if (!parseDevice(strAddr, &strZone, &nNum)) {
        return QByteArray();   // 20261005 ZJH 空 = 编不出
    }
    // 20261005 ZJH 区 + 5 位十进制补零编号 + 固定后缀 .H，如 DM00100.H（05 §2.3.1）
    return strZone.toLatin1() + QByteArray::number(nNum).rightJustified(5, '0') + QByteArrayLiteral(".H");
}

// 20261031 ZJH 按结束符分帧：CRLF 口径找 CR LF，CR 口径见 CR 即一帧并顺带切走紧跟的 LF
int KeyencePcLinkBv::frameLength(const QByteArray& buf, const Pending&) const {
    // 20261005 ZJH CRLF 口径：应答以 CR LF 收尾才算一帧（BV 按配置的终止符切帧，05 §2.3.3）
    if (m_opts.bCrLf) {
        const qsizetype nIdx = buf.indexOf(QByteArrayLiteral("\r\n"));   // CR LF 的位置，-1 = 还没收全
        return nIdx < 0 ? -1 : static_cast<int>(nIdx + 2);               // 含 CR LF 两个字节；单个请求的应答远小于 2 GB
    }
    // 20261005 ZJH CR 口径：见到 CR 就是一帧。KV 的应答实际以 CR LF 收尾（05 §2.3.1【推断】），
    // CR 后面的 LF 已经到了就一并切进本帧；没到的话它会躺在接收方向上，下一笔发送前被 discardInput 丢掉，解码前 trimmed 也容忍
    const qsizetype nIdx = buf.indexOf(kCr);   // CR 的位置，-1 = 还没收到
    if (nIdx < 0) return -1;                   // 还不够一帧
    if (nIdx + 1 < buf.size() && buf[nIdx + 1] == kLf) return static_cast<int>(nIdx + 2);   // CR 后紧跟 LF：一起切走
    return static_cast<int>(nIdx + 1);         // 只到 CR：帧长含 CR 本身（≥1，绝不返回 0）
}

// 20261031 ZJH 编读请求：RDS、软元件字段、4 位字数、结束符，字数越界或地址认不出返回空
QByteArray KeyencePcLinkBv::encodeReadWords(const QString& strAddr, int nCount) const {
    // 20261005 ZJH 字数越界：空报文，通道报编码失败
    if (nCount <= 0 || nCount > m_opts.nMaxWordsPerRequest) {
        return QByteArray();   // 20261005 ZJH 空 = 编不出
    }
    const QByteArray dev = deviceField(strAddr);   // DM00100.H
    // 20261005 ZJH 地址认不出：空报文
    if (dev.isEmpty()) {
        return QByteArray();   // 20261005 ZJH 空 = 编不出
    }
    // 20261005 ZJH RDS {区}{5 位地址}.H {4 位字数}{结束符}。字数为 1 也用 RDS（见头文件）
    return QByteArrayLiteral("RDS ") + dev + ' ' + QByteArray::number(nCount).rightJustified(4, '0') + terminator();
}

// 20261031 ZJH 解读应答：E 码报 PLC 拒绝，点数须与请求一致，每个字须是 4 位十六进制
bool KeyencePcLinkBv::decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const {
    const QByteArray body = frame.trimmed();       // 去掉结束符（CR / CRLF）与前导的残余 LF
    // 20261005 ZJH E 码（恰好两个字符）：PLC 拒绝，文案已写
    if (isErrorLine(body, pErr)) {
        return false;   // 20261005 ZJH 失败（通道再问 isRejectFrame 归 PlcNak）
    }
    // 20261005 ZJH 空应答：格式错
    if (body.isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("KeyencePcLinkBv", "PC-Link(BV) 读应答为空");   // 20261005 ZJH 原因
        return false;   // 20261005 ZJH 失败
    }
    // 20261005 ZJH 字之间用空格分隔；simplified 之后再切，容忍对方多打空格
    const QList<QByteArray> parts = body.simplified().split(' ');
    // 20261005 ZJH 点数必须与请求一致
    if (parts.size() != nCount) {
        // 20261005 ZJH 写原因（可空）
        if (pErr) {
            // 20261031 ZJH 报点数不符，带实收与请求的点数
            *pErr = QCoreApplication::translate("KeyencePcLinkBv", "PC-Link(BV) 读应答点数 %1，请求的是 %2")
                        .arg(parts.size()).arg(nCount);
        }
        return false;   // 20261005 ZJH 失败
    }
    QVector<quint16> vecVals;                      // 解出的字
    vecVals.reserve(nCount);                       // 预留，免得反复扩容
    // 20261005 ZJH 逐个字解析
    for (const QByteArray& p : parts) {
        quint16 nWord = 0;                         // 这个字的值
        // 20261005 ZJH **十六进制、定宽 4 位**。按十进制解会把 0010 静默读成 10（应为 16）
        if (!parseHex4(p, &nWord)) {
            // 20261005 ZJH 写原因（可空）
            if (pErr) {
                // 20261031 ZJH 报含非法十六进制字，带出那一段原文
                *pErr = QCoreApplication::translate("KeyencePcLinkBv", "PC-Link(BV) 读应答含非法十六进制字：%1（应为 4 位十六进制）")
                            .arg(QString::fromLatin1(p));
            }
            return false;   // 20261005 ZJH 失败
        }
        vecVals.append(nWord);                     // 收下
    }
    *pOut = vecVals;   // 全部合法才写出（失败时不留半截结果）
    return true;       // 20261005 ZJH 成功
}

// 20261031 ZJH 编写请求：WRS、软元件字段、4 位字数，再逐字接 4 位大写十六进制与结束符
QByteArray KeyencePcLinkBv::encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const {
    // 20261005 ZJH 字数越界（含空数组）：空报文。通道层写零个字时不会走到这里（直接成功）
    if (data.isEmpty() || data.size() > m_opts.nMaxWordsPerRequest) {
        return QByteArray();   // 20261005 ZJH 空 = 编不出
    }
    const QByteArray dev = deviceField(strAddr);   // DM00100.H
    // 20261005 ZJH 地址认不出：空报文
    if (dev.isEmpty()) {
        return QByteArray();   // 20261005 ZJH 空 = 编不出
    }
    // 20261005 ZJH WRS {区}{5 位地址}.H {4 位字数} {4 位大写十六进制}…{结束符}
    QByteArray out = QByteArrayLiteral("WRS ") + dev + ' '
                   + QByteArray::number(static_cast<int>(data.size())).rightJustified(4, '0');
    // 20261005 ZJH 逐字追加
    for (quint16 w : data) {
        out += ' ';                                // 空格分隔
        out += hex4(w);                            // 4 位大写十六进制
    }
    out += terminator();                           // 结束符
    return out;                                    // 20261005 ZJH 整帧
}

// 20261031 ZJH 解写应答：E 码报 PLC 拒绝，OK 为成功，其余算格式错
bool KeyencePcLinkBv::decodeWriteAck(const QByteArray& frame, QString* pErr) const {
    const QByteArray body = frame.trimmed();       // 去掉结束符
    // 20261005 ZJH E 码：PLC 拒绝
    if (isErrorLine(body, pErr)) {
        return false;   // 20261005 ZJH 失败（通道再问 isRejectFrame 归 PlcNak）
    }
    // 20261005 ZJH 成功应答是 OK（05 §2.2：基恩士上位链路写成功即 OK）。小写 ok 也收，与现有 pcLink 同口径
    if (body == QByteArrayLiteral("OK") || body == QByteArrayLiteral("ok")) {
        return true;   // 20261005 ZJH 写成功
    }
    // 20261005 ZJH 写原因（可空）
    if (pErr) {
        // 20261031 ZJH 报写应答不是 OK，带出原文
        *pErr = QCoreApplication::translate("KeyencePcLinkBv", "PC-Link(BV) 写应答不是 OK：%1").arg(QString::fromLatin1(body));
    }
    return false;   // 20261005 ZJH 认不出的应答：格式错
}

// 20261031 ZJH 是否 PLC 明确拒绝：恰为两个字符的 E 码行
bool KeyencePcLinkBv::isRejectFrame(const QByteArray& frame) const {
    return isErrorLine(frame, nullptr);   // 20261005 ZJH 与解码同一个判据；不要文案
}

// 20261031 ZJH 开链路报文：选项打开且应答恰为 E1 时给「CR」加结束符，否则返回空
QByteArray KeyencePcLinkBv::linkOpenRequest(const QByteArray& rejectFrame) const {
    // 20261005 ZJH 只有串口 62 打开；65 网口与别的协议一概不补
    if (!m_opts.bOpenLinkOnE1) {
        return QByteArray();   // 20261005 ZJH 空 = 不需要
    }
    // 20261005 ZJH 恰为 E1 才补（BV：strInfo == "E1"，VA.cpp:6858）；E0 / E4 等是别的错，开链路解决不了
    if (rejectFrame.trimmed() != QByteArrayLiteral("E1")) {
        return QByteArray();   // 20261005 ZJH 空 = 不需要
    }
    // 20261005 ZJH 上位链路的「开始通信」指令就是字面量 CR，再加本方言的结束符（BV 经 SendCommInfo 统一加终止符）
    return QByteArrayLiteral("CR") + terminator();
}

}   // namespace quartz::comm
