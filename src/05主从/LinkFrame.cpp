#include "LinkFrame.h"
#include <array>
#include <cstring>   // 20260913 ZJH std::memcmp 比 magic

namespace quartz::link {

namespace {

constexpr char kMagic[4] = {'Q', 'Z', 'L', 'K'};  // 20261031 ZJH 每帧开头的四字节标记，失步后靠它重新对齐

// 20260913 ZJH CRC-32/IEEE 查表法。多项式 0xEDB88320（0x04C11DB7 的位反序形式），
// 初值与末值都取反——这是各家实现（zlib、PNG、Ethernet）共用的那一套参数，
// 所以 "123456789" 必然得到 0xCBF43926。TestLinkFrame ② 用这个向量钉住它
const std::array<quint32, 256>& crcTable() {
    static const std::array<quint32, 256> s_table = [] {  // 20261031 ZJH 静态表只在第一次调用时算一次
        std::array<quint32, 256> t{};                     // 20261031 ZJH 256 项查表，按字节索引
        for (quint32 i = 0; i < 256; ++i) {               // 20261031 ZJH 逐个算 0 到 255 每个字节值的表项
            quint32 c = i;  // 20261031 ZJH 从字节值本身起算
            for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);  // 20261031 ZJH 按位右移 8 次，最低位为 1 时异或多项式
            t[i] = c;       // 20261031 ZJH 写进表
        }
        return t;           // 20261031 ZJH 算好的表交给静态变量
    }();
    return s_table;         // 20261031 ZJH 返回同一张表
}

// 20261031 ZJH 按大端写入 16 位整数
void putU16(QByteArray* p, quint16 v) {
    p->append(static_cast<char>((v >> 8) & 0xFF));  // 20261031 ZJH 先写高字节
    p->append(static_cast<char>(v & 0xFF));         // 20261031 ZJH 再写低字节
}
// 20261031 ZJH 按大端写入 32 位整数
void putU32(QByteArray* p, quint32 v) {
    p->append(static_cast<char>((v >> 24) & 0xFF));  // 20261031 ZJH 最高字节
    p->append(static_cast<char>((v >> 16) & 0xFF));  // 20261031 ZJH 次高字节
    p->append(static_cast<char>((v >> 8) & 0xFF));   // 20261031 ZJH 次低字节
    p->append(static_cast<char>(v & 0xFF));          // 20261031 ZJH 最低字节
}
// 20261031 ZJH 按大端读出 16 位整数
quint16 readU16(const char* p) {
    return static_cast<quint16>((static_cast<quint8>(p[0]) << 8) | static_cast<quint8>(p[1]));  // 20261031 ZJH 高字节左移 8 位拼上低字节
}
// 20261031 ZJH 按大端读出 32 位整数
quint32 readU32(const char* p) {
    // 20261031 ZJH 四个字节从高到低依次左移 24、16、8、0 位后拼起来
    return (static_cast<quint32>(static_cast<quint8>(p[0])) << 24) |
           (static_cast<quint32>(static_cast<quint8>(p[1])) << 16) |
           (static_cast<quint32>(static_cast<quint8>(p[2])) << 8) |
           static_cast<quint32>(static_cast<quint8>(p[3]));
}

}

// 20261031 ZJH 算 CRC-32，参数取标准的 IEEE 那一套
quint32 crc32Of(const QByteArray& data) {
    // 20260913 ZJH 空数据返回 0（而不是 0xFFFFFFFF 取反后的值）——与 zlib 的 crc32(0,NULL,0) 一致
    if (data.isEmpty()) return 0u;
    const std::array<quint32, 256>& t = crcTable();  // 20261031 ZJH 取查表
    quint32 c = 0xFFFFFFFFu;  // 20261031 ZJH 初值全 1
    for (char ch : data) c = t[(c ^ static_cast<quint8>(ch)) & 0xFFu] ^ (c >> 8);  // 20261031 ZJH 逐字节查表更新
    return c ^ 0xFFFFFFFFu;   // 20261031 ZJH 末值取反
}

// 20261031 ZJH 把一帧编成线上字节：magic、版本、类型、序号、长度、载荷、CRC
QByteArray encodeFrame(const LinkFrame& frame) {
    QByteArray out;  // 20261031 ZJH 编好的整帧
    out.reserve(LinkFrame::kHeaderBytes + frame.payload.size() + LinkFrame::kCrcBytes);  // 20261031 ZJH 一次预留整帧长度，免得反复扩容
    out.append(kMagic, 4);  // 20261031 ZJH 先写 magic
    // 20260913 ZJH CRC 覆盖 ver 起到 payload 末尾，**不含 magic**：magic 是定值，
    // 校验它没有信息量；而覆盖 ver/type/seq/len 能抓住头部被污染（长度被改是最危险的一种）
    QByteArray covered;
    covered.reserve(12 + frame.payload.size());  // 20261031 ZJH CRC 覆盖部分是 12 字节头加载荷
    putU16(&covered, frame.nVersion);            // 20261031 ZJH 版本
    putU16(&covered, static_cast<quint16>(frame.type));  // 20261031 ZJH 消息类型
    putU32(&covered, frame.nSeq);                        // 20261031 ZJH 序号
    putU32(&covered, static_cast<quint32>(frame.payload.size()));  // 20261031 ZJH 载荷长度
    covered.append(frame.payload);                       // 20261031 ZJH 载荷本体

    out.append(covered);  // 20261031 ZJH magic 之后接覆盖部分
    putU32(&out, crc32Of(covered));                      // 20261031 ZJH 末尾追加覆盖部分的 CRC
    return out;           // 20261031 ZJH 返回整帧
}

// 20261031 ZJH 改过头部字段的帧按新内容重算 CRC，只给用例用
void rewriteCrcForTest(QByteArray* pWire) {
    if (!pWire || pWire->size() < LinkFrame::kHeaderBytes + LinkFrame::kCrcBytes) return;  // 20261031 ZJH 空指针或短于最小帧长就不动
    const qsizetype nCovered = pWire->size() - 4 - LinkFrame::kCrcBytes;   // 去掉 magic 与末尾 CRC
    const QByteArray covered = pWire->mid(4, nCovered);                    // 20261031 ZJH CRC 覆盖的那一段
    const quint32 nCrc = crc32Of(covered);                        // 20261031 ZJH 重算 CRC
    const qsizetype nAt = pWire->size() - LinkFrame::kCrcBytes;   // 20260929 ZJH CRC 四个字节的起点
    (*pWire)[nAt]     = static_cast<char>((nCrc >> 24) & 0xFF);   // 20261031 ZJH 按大端写回最高字节
    (*pWire)[nAt + 1] = static_cast<char>((nCrc >> 16) & 0xFF);   // 20261031 ZJH 次高字节
    (*pWire)[nAt + 2] = static_cast<char>((nCrc >> 8) & 0xFF);    // 20261031 ZJH 次低字节
    (*pWire)[nAt + 3] = static_cast<char>(nCrc & 0xFF);           // 20261031 ZJH 最低字节
}

void FrameParser::append(const QByteArray& chunk) { m_buf.append(chunk); }  // 20261031 ZJH 收到的字节追加到缓冲尾部

// 20261031 ZJH 向前扫下一个 magic，找到就把它挪到缓冲开头，返回是否找到
bool FrameParser::resync() {
    // 20260913 ZJH 从第 1 个字节起向前找下一个 magic（第 0 个已经确认不是）。
    // 找不到就把「不可能再含 magic 起点」的部分扔掉，只留最后 3 个字节——
    // magic 有 4 字节，可能正好被切在缓冲边界上，留 3 个才不会把它切掉
    const qsizetype nAt = m_buf.indexOf(QByteArray(kMagic, 4), 1);   // 20260929 ZJH 下一个 magic 的位置，-1 = 没有
    if (nAt < 0) {  // 20261031 ZJH 没找到 magic
        const qsizetype nKeep = qMin(m_buf.size(), static_cast<qsizetype>(3));   // 20260929 ZJH 留下的尾巴字节数
        const qsizetype nDrop = m_buf.size() - nKeep;   // 20260929 ZJH 扔掉的字节数
        if (nDrop > 0) {  // 20261031 ZJH 有可扔的字节
            m_stats.nDiscardedBytes += static_cast<quint64>(nDrop);              // 20261031 ZJH 计入重同步扔掉的字节数
            m_buf = m_buf.right(nKeep);                 // 20261031 ZJH 只留尾巴那几个字节
        }
        return false;  // 20261031 ZJH 没对齐，等更多字节
    }
    m_stats.nDiscardedBytes += static_cast<quint64>(nAt);  // 20261031 ZJH magic 前面的字节都扔掉并计数
    m_buf = m_buf.mid(nAt);  // 20261031 ZJH 让缓冲从 magic 开始
    return true;             // 20261031 ZJH 已对齐
}

// 20261031 ZJH 从缓冲里取下一帧好帧，坏帧就地计数并跳过
bool FrameParser::next(LinkFrame* pOut) {
    if (!pOut) return false;  // 20261031 ZJH 没给输出位置
    while (true) {            // 20261031 ZJH 一直试到取出一帧或字节不够为止
        if (m_buf.size() < 4) return false;                        // 连 magic 都不够

        if (std::memcmp(m_buf.constData(), kMagic, 4) != 0) {      // 20261031 ZJH 缓冲开头不是 magic
            ++m_stats.nResyncs;  // 20261031 ZJH 重同步计数加一
            if (!resync()) return false;                           // 扫不到，等更多字节
            continue;            // 20261031 ZJH 对齐后重新判
        }
        if (m_buf.size() < LinkFrame::kHeaderBytes) return false;  // 头还没齐

        const char* p = m_buf.constData();  // 20261031 ZJH 缓冲首地址
        const quint16 nVer = readU16(p + 4);                       // 20261031 ZJH 版本字段
        const quint16 nType = readU16(p + 6);                      // 20261031 ZJH 消息类型字段
        const quint32 nSeq = readU32(p + 8);                       // 20261031 ZJH 序号字段
        const quint32 nLen = readU32(p + 12);                      // 20261031 ZJH 载荷长度字段

        // 20260913 ZJH **在分配之前**按上限拒掉：长度是从线上来的不可信数据，
        // 先按它分配再校验的话，一个坏字节就能把进程打爆。
        // 拒掉之后只能扫 magic 重新对齐（这个长度不可信，跳不准）
        if (nLen > static_cast<quint32>(LinkFrame::kMaxPayload)) {
            ++m_stats.nOversized;  // 20261031 ZJH 超长计数加一
            ++m_stats.nResyncs;    // 20261031 ZJH 重同步计数加一
            if (!resync()) return false;  // 20261031 ZJH 扫不到 magic，等更多字节
            continue;
        }

        const qsizetype nTotal = LinkFrame::kHeaderBytes + static_cast<qsizetype>(nLen) + LinkFrame::kCrcBytes;  // 20261031 ZJH 整帧长度：头、载荷、CRC
        if (m_buf.size() < nTotal) return false;                   // 整帧还没到齐

        const QByteArray covered = m_buf.mid(4, 12 + static_cast<qsizetype>(nLen));  // 20261031 ZJH CRC 覆盖的那一段
        const quint32 nCrcGot = readU32(m_buf.constData() + LinkFrame::kHeaderBytes + static_cast<qsizetype>(nLen));  // 20261031 ZJH 帧尾带的 CRC
        if (nCrcGot != crc32Of(covered)) {  // 20261031 ZJH CRC 不符
            // 20260913 ZJH CRC 不符：整个头都不可信（长度也可能是错的），所以不能按 nLen 跳，
            // 只能扫 magic。坏一帧不毁链路——重连的代价远大于丢一帧
            ++m_stats.nBadCrc;
            ++m_stats.nResyncs;  // 20261031 ZJH 重同步计数加一
            if (!resync()) return false;  // 20261031 ZJH 扫不到 magic，等更多字节
            continue;
        }

        if (nVer != LinkFrame::kProtocolVersion) {  // 20261031 ZJH 版本不认识
            // 20260913 ZJH 版本不认识，但 CRC 已经过了 ⇒ **长度是可信的**，可以精确跳过这一帧，
            // 后面那帧一个字节不丢。这是将来主从两端版本不一致时不至于整条链路瘫痪的前提
            ++m_stats.nBadVersion;
            m_buf = m_buf.mid(nTotal);  // 20261031 ZJH 按可信的长度跳过整帧
            continue;
        }

        // 20261031 ZJH 好帧：把头部字段与载荷交给调用方
        pOut->nVersion = nVer;
        pOut->type = static_cast<LinkMsgType>(nType);  // 20261031 ZJH 消息类型
        pOut->nSeq = nSeq;  // 20261031 ZJH 序号
        pOut->payload = m_buf.mid(LinkFrame::kHeaderBytes, static_cast<qsizetype>(nLen));  // 20261031 ZJH 载荷
        m_buf = m_buf.mid(nTotal);                     // 20261031 ZJH 从缓冲里摘掉这一帧
        ++m_stats.nFrames;  // 20261031 ZJH 成功取出计数加一
        return true;        // 20261031 ZJH 取到一帧
    }
}

}
