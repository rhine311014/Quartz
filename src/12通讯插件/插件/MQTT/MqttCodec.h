#pragma once
// 20261020 ZJH Q15d-P1（设计 docs/superpowers/specs/2026-10-20-quartz-q15d-mqtt-design.md R2，取舍 D-a / D-b）：MQTT 3.1.1 的编解码（OASIS 标准 2014-10-29）。
// 纯逻辑、header-only、只用标准库：剩余长度变长编码、UTF-8 串、客户端要发的包（CONNECT / PUBLISH / 四种应答 / SUBSCRIBE / PINGREQ / DISCONNECT）、
// 客户端要收的包（CONNACK / PUBLISH / 应答 / SUBACK / PINGRESP）的解析，流式拆包与坏包判定；用例当 broker 时要的 CONNECT / SUBSCRIBE 解析与 CONNACK / SUBACK / PINGRESP 编码也在这里。
// 插件（Mqtt.cpp）与用例共用；对称错误靠用例按标准字节写死来防（取舍 D-b）
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace quartz::mqtt {

// 20261020 ZJH 包类型（固定头第一个字节的高 4 位，标准 2.2.1）
enum class PacketType : std::uint8_t {
    // 20261031 ZJH 取值即固定头高 4 位，0 与 15 保留不用
    Connect = 1, Connack = 2, Publish = 3, Puback = 4, Pubrec = 5, Pubrel = 6, Pubcomp = 7,
    Subscribe = 8, Suback = 9, Unsubscribe = 10, Unsuback = 11, Pingreq = 12, Pingresp = 13, Disconnect = 14,
};

constexpr std::uint32_t kMaxRemaining = 268435455u;   // 20261020 ZJH 剩余长度上限（4 字节变长编码能表示的最大值，标准 2.2.3）

// 20261020 ZJH 解码的结论
enum class Decode { Ok, NeedMore, Bad };

// ===========================================================================
// 20261020 ZJH 基础编码
// ===========================================================================
// 20261020 ZJH 剩余长度的变长编码（每字节 7 位，高位 = 还有下一个字节；1–4 字节）
inline std::string encodeRemaining(std::uint32_t n) {
    std::string strOut;   // 20261020 ZJH 结果
    // 20261031 ZJH 至少写一个字节（长度 0 也要写一个 0）
    do {
        std::uint8_t b = static_cast<std::uint8_t>(n % 128u);  // 20261031 ZJH 取低 7 位
        n /= 128u;               // 20261031 ZJH 剩下的高位留给下一个字节
        if (n > 0) b |= 0x80u;   // 20261020 ZJH 还有下一个字节
        strOut.push_back(static_cast<char>(b));                // 20261031 ZJH 追加这一字节
    } while (n > 0);             // 20261031 ZJH 还有剩余就继续
    return strOut;               // 20261031 ZJH 返回 1 到 4 字节的编码
}

// 20261020 ZJH 解剩余长度：Ok 时 *pValue = 值、*pUsed = 用了几个字节；字节不够 NeedMore；超过 4 字节 Bad
inline Decode decodeRemaining(std::string_view sv, std::uint32_t* pValue, std::size_t* pUsed) {
    std::uint32_t nValue = 0;        // 20261020 ZJH 累加值
    std::uint32_t nMultiplier = 1;   // 20261020 ZJH 这一位的权
    for (std::size_t i = 0; i < 4; ++i) {  // 20261031 ZJH 最多看 4 个字节
        if (i >= sv.size()) return Decode::NeedMore;  // 20261031 ZJH 字节还没收齐
        const std::uint8_t b = static_cast<std::uint8_t>(sv[i]);  // 20261031 ZJH 第 i 个长度字节
        nValue += (b & 0x7Fu) * nMultiplier;                      // 20261031 ZJH 低 7 位按权累加
        if ((b & 0x80u) == 0) {                       // 20261031 ZJH 最高位为 0：这是最后一个长度字节
            *pValue = nValue;  // 20261031 ZJH 交出长度值
            *pUsed = i + 1;    // 20261031 ZJH 交出长度占的字节数
            return Decode::Ok;                        // 20261031 ZJH 解成了
        }
        nMultiplier *= 128u;   // 20261031 ZJH 下一个字节的权乘 128
    }
    return Decode::Bad;   // 20261020 ZJH 第 4 个字节还说「还有」：坏包
}

// 20261020 ZJH 写 2 字节大端整数
inline void put16(std::string* p, std::uint16_t n) {
    p->push_back(static_cast<char>(n >> 8));  // 20261031 ZJH 高字节在前
    p->push_back(static_cast<char>(n & 0xFFu));  // 20261031 ZJH 低字节在后
}

// 20261020 ZJH 读 2 字节大端整数（调用方保证够长）
inline std::uint16_t get16(std::string_view sv, std::size_t nPos) {
    return static_cast<std::uint16_t>((static_cast<std::uint8_t>(sv[nPos]) << 8) | static_cast<std::uint8_t>(sv[nPos + 1]));  // 20261031 ZJH 高字节左移 8 位拼低字节
}

// 20261020 ZJH UTF-8 串：2 字节长度前缀 + 字节（标准 1.5.3；超过 65535 字节截断——调用方先校验）
inline void putString(std::string* p, std::string_view s) {
    const std::size_t n = s.size() > 65535u ? 65535u : s.size();  // 20261031 ZJH 长度最多 65535，超了截断
    put16(p, static_cast<std::uint16_t>(n));                      // 20261031 ZJH 写长度前缀
    p->append(s.data(), n);  // 20261031 ZJH 写串本体
}

// 20261020 ZJH 读一个带长度前缀的串；不够长返回假
inline bool getString(std::string_view sv, std::size_t* pPos, std::string* pOut) {
    if (*pPos + 2 > sv.size()) return false;  // 20261031 ZJH 连长度前缀都不够
    const std::size_t n = get16(sv, *pPos);   // 20261031 ZJH 读长度前缀
    if (*pPos + 2 + n > sv.size()) return false;  // 20261031 ZJH 串本体不够长
    pOut->assign(sv.substr(*pPos + 2, n));        // 20261031 ZJH 取出串本体
    *pPos += 2 + n;  // 20261031 ZJH 读位置跳过前缀与本体
    return true;     // 20261031 ZJH 读成了
}

// 20261020 ZJH 拼一个整包：固定头（类型 + 标志）+ 剩余长度 + 体
inline std::string packet(PacketType e, std::uint8_t nFlags, const std::string& strBody) {
    std::string strOut;   // 20261020 ZJH 结果
    strOut.push_back(static_cast<char>((static_cast<std::uint8_t>(e) << 4) | (nFlags & 0x0Fu)));  // 20261031 ZJH 首字节：类型在高 4 位，标志在低 4 位
    strOut += encodeRemaining(static_cast<std::uint32_t>(strBody.size()));                        // 20261031 ZJH 剩余长度 = 体的字节数
    strOut += strBody;    // 20261031 ZJH 接上体
    return strOut;        // 20261031 ZJH 返回完整的包
}

// ===========================================================================
// 20261020 ZJH 客户端发的包
// ===========================================================================
// 20261020 ZJH CONNECT 的选项
struct ConnectOptions {
    std::string   strClientId;          // 20261020 ZJH 客户端 ID
    std::uint16_t nKeepAliveSec = 30;   // 20261020 ZJH 保活秒数（0 = 不保活）
    bool          bCleanSession = true;  // 20261020 ZJH 清会话（取舍：每次重做订阅）
    bool          bHasUser = false;     // 20261020 ZJH 带用户名
    std::string   strUser;              // 20261020 ZJH 用户名
    bool          bHasPassword = false;  // 20261020 ZJH 带密码（标准：带密码必须带用户名）
    std::string   strPassword;          // 20261020 ZJH 密码
};

// 20261020 ZJH CONNECT（标准 3.1）：协议名 "MQTT"、级别 4、连接标志、保活；载荷：客户端 ID、[用户名]、[密码]
inline std::string encodeConnect(const ConnectOptions& opt) {
    std::string strBody;   // 20261020 ZJH 可变头 + 载荷
    putString(&strBody, "MQTT");  // 20261031 ZJH 协议名 MQTT
    strBody.push_back(4);   // 20261020 ZJH 协议级别 4 = 3.1.1
    std::uint8_t nFlags = 0;   // 20261020 ZJH 连接标志
    if (opt.bHasUser) nFlags |= 0x80u;  // 20261031 ZJH 用户名标志位
    if (opt.bHasUser && opt.bHasPassword) nFlags |= 0x40u;  // 20261031 ZJH 密码标志位（没有用户名就不带）
    if (opt.bCleanSession) nFlags |= 0x02u;                 // 20261031 ZJH 清会话标志位
    strBody.push_back(static_cast<char>(nFlags));           // 20261031 ZJH 写连接标志
    put16(&strBody, opt.nKeepAliveSec);                     // 20261031 ZJH 保活秒数
    putString(&strBody, opt.strClientId);                   // 20261031 ZJH 载荷第一项：客户端 ID
    if (opt.bHasUser) putString(&strBody, opt.strUser);     // 20261031 ZJH 有用户名就写
    if (opt.bHasUser && opt.bHasPassword) putString(&strBody, opt.strPassword);  // 20261031 ZJH 有用户名且有密码才写密码
    return packet(PacketType::Connect, 0, strBody);         // 20261031 ZJH 固定头标志为 0
}

// 20261020 ZJH PUBLISH（标准 3.3）：标志 DUP(3) QoS(2-1) RETAIN(0)；QoS > 0 才有包号
inline std::string encodePublish(std::string_view topic, std::string_view payload, int nQos, bool bRetain, bool bDup, std::uint16_t nPacketId) {
    std::string strBody;   // 20261020 ZJH 主题 + [包号] + 载荷
    putString(&strBody, topic);   // 20261020 ZJH 主题：两字节长度 + UTF-8
    if (nQos > 0) put16(&strBody, nPacketId);   // 20261020 ZJH 只有 QoS 1 / 2 带包号（标准 3.3.2.2）
    strBody.append(payload.data(), payload.size());   // 20261020 ZJH 载荷不带长度：剩到包尾都是
    std::uint8_t nFlags = static_cast<std::uint8_t>((nQos & 0x3) << 1);   // 20261020 ZJH QoS 位
    if (bRetain) nFlags |= 0x01u;   // 20261020 ZJH RETAIN 位
    if (bDup && nQos > 0) nFlags |= 0x08u;   // 20261020 ZJH QoS 0 的 DUP 必须是 0
    return packet(PacketType::Publish, nFlags, strBody);   // 20261020 ZJH 整包
}

// 20261020 ZJH 只带包号的应答：PUBACK / PUBREC / PUBREL（标志必须 0010）/ PUBCOMP / UNSUBACK
inline std::string encodeAck(PacketType e, std::uint16_t nPacketId) {
    std::string strBody;   // 20261020 ZJH 体 = 两字节包号
    put16(&strBody, nPacketId);  // 20261031 ZJH 体只有包号
    return packet(e, static_cast<std::uint8_t>(e == PacketType::Pubrel ? 0x02u : 0u), strBody);   // 20261020 ZJH 只有 PUBREL 的标志是 0010
}

// 20261020 ZJH SUBSCRIBE（标准 3.8，标志必须 0010）：包号 + 一个主题过滤器与要的 QoS
inline std::string encodeSubscribe(std::uint16_t nPacketId, std::string_view topic, int nQos) {
    std::string strBody;   // 20261020 ZJH 包号 + 主题过滤器 + 要的 QoS
    put16(&strBody, nPacketId);   // 20261020 ZJH 包号（SUBACK 按它对回来）
    putString(&strBody, topic);   // 20261020 ZJH 主题过滤器
    strBody.push_back(static_cast<char>(nQos & 0x3));   // 20261020 ZJH 要的 QoS（高 6 位保留为 0）
    return packet(PacketType::Subscribe, 0x02u, strBody);   // 20261020 ZJH 标志 0010
}

// 20261020 ZJH PINGREQ / DISCONNECT：只有固定头、剩余长度 0
inline std::string encodePingreq() { return packet(PacketType::Pingreq, 0, std::string()); }
inline std::string encodeDisconnect() { return packet(PacketType::Disconnect, 0, std::string()); }  // 20261031 ZJH 断开：只有固定头

// ===========================================================================
// 20261020 ZJH broker 发的包（用例当 broker 用）
// ===========================================================================
// 20261020 ZJH CONNACK（标准 3.2）：确认标志（只有 session present 一位）+ 返回码
inline std::string encodeConnack(bool bSessionPresent, std::uint8_t nReturnCode) {
    std::string strBody;   // 20261020 ZJH 两个字节
    strBody.push_back(static_cast<char>(bSessionPresent ? 1 : 0));   // 20261020 ZJH 确认标志
    strBody.push_back(static_cast<char>(nReturnCode));   // 20261020 ZJH 返回码（0 = 接受）
    return packet(PacketType::Connack, 0, strBody);      // 20261031 ZJH CONNACK 的固定头标志为 0
}
// 20261020 ZJH SUBACK（标准 3.9）：包号 + 一个返回码（0 / 1 / 2 = 给的 QoS，0x80 = 拒绝）
inline std::string encodeSuback(std::uint16_t nPacketId, std::uint8_t nReturnCode) {
    std::string strBody;   // 20261020 ZJH 包号 + 返回码
    put16(&strBody, nPacketId);   // 20261020 ZJH 对回 SUBSCRIBE 的包号
    strBody.push_back(static_cast<char>(nReturnCode));   // 20261020 ZJH 返回码
    return packet(PacketType::Suback, 0, strBody);       // 20261031 ZJH SUBACK 的固定头标志为 0
}
// 20261020 ZJH PINGRESP：只有固定头
inline std::string encodePingresp() { return packet(PacketType::Pingresp, 0, std::string()); }

// ===========================================================================
// 20261020 ZJH 拆包与解析
// ===========================================================================
// 20261020 ZJH 一个完整的包（体 = 可变头 + 载荷）
struct Packet {
    PacketType   eType = PacketType::Pingresp;   // 20261020 ZJH 类型
    std::uint8_t nFlags = 0;                     // 20261020 ZJH 固定头的低 4 位
    std::string  strBody;                        // 20261020 ZJH 体
};

// 20261020 ZJH 这一类包的固定头标志合不合规（标准 2.2.2：PUBREL / SUBSCRIBE / UNSUBSCRIBE 必须 0010，PUBLISH 的 QoS 不能是 3，其余必须 0）
inline bool flagsValid(PacketType e, std::uint8_t nFlags) {
    switch (e) {  // 20261031 ZJH 按包类型查标志规则
        case PacketType::Publish: return ((nFlags >> 1) & 0x3u) != 3u;  // 20261031 ZJH PUBLISH：QoS 两位不能是 3
        case PacketType::Pubrel:  // 20261031 ZJH PUBREL 标志固定 0010
        case PacketType::Subscribe:  // 20261031 ZJH SUBSCRIBE 标志固定 0010
        case PacketType::Unsubscribe: return nFlags == 0x02u;           // 20261031 ZJH UNSUBSCRIBE 标志固定 0010（上面三类共用这一判断）
        default: return nFlags == 0;  // 20261031 ZJH 其余类型标志必须全 0
    }
}

// 20261020 ZJH 从 buf 开头取一个完整的包：Ok 时 *pUsed = 整包字节数；不够 NeedMore；类型 0 / 15、标志不合规、剩余长度超过 nMaxBody → Bad
inline Decode takePacket(std::string_view buf, Packet* pOut, std::size_t* pUsed, std::uint32_t nMaxBody = kMaxRemaining) {
    if (buf.empty()) return Decode::NeedMore;                    // 20261031 ZJH 一个字节都还没有
    const std::uint8_t b0 = static_cast<std::uint8_t>(buf[0]);   // 20261020 ZJH 固定头第一个字节
    const std::uint8_t nType = static_cast<std::uint8_t>(b0 >> 4);  // 20261031 ZJH 高 4 位是包类型
    if (nType == 0 || nType == 15) return Decode::Bad;           // 20261020 ZJH 保留的类型
    const auto eType = static_cast<PacketType>(nType);           // 20261031 ZJH 转成枚举
    const std::uint8_t nFlags = static_cast<std::uint8_t>(b0 & 0x0Fu);  // 20261031 ZJH 低 4 位是标志
    if (!flagsValid(eType, nFlags)) return Decode::Bad;                 // 20261031 ZJH 标志不合规：坏包
    std::uint32_t nRemaining = 0;   // 20261020 ZJH 剩余长度
    std::size_t nLenBytes = 0;      // 20261020 ZJH 它占几个字节
    const Decode d = decodeRemaining(buf.substr(1), &nRemaining, &nLenBytes);  // 20261031 ZJH 从第二个字节起解剩余长度
    if (d != Decode::Ok) return d;                   // 20261031 ZJH 字节不够或长度编码坏：照原结论返回
    if (nRemaining > nMaxBody) return Decode::Bad;   // 20261020 ZJH 太大：不收（防对端撑爆内存）
    const std::size_t nTotal = 1 + nLenBytes + nRemaining;   // 20261020 ZJH 整包
    if (buf.size() < nTotal) return Decode::NeedMore;        // 20261031 ZJH 体还没收齐
    pOut->eType = eType;  // 20261031 ZJH 交出类型
    pOut->nFlags = nFlags;  // 20261031 ZJH 交出标志
    pOut->strBody.assign(buf.substr(1 + nLenBytes, nRemaining));  // 20261031 ZJH 拷出体
    *pUsed = nTotal;        // 20261031 ZJH 告诉调用方这一包用了多少字节
    return Decode::Ok;      // 20261031 ZJH 拆出一个完整包
}

// 20261020 ZJH 一条收到的 PUBLISH
struct PublishInfo {
    std::string   strTopic;        // 20261020 ZJH 主题
    std::string   strPayload;      // 20261020 ZJH 载荷
    int           nQos = 0;        // 20261020 ZJH QoS
    bool          bRetain = false;  // 20261020 ZJH retain
    bool          bDup = false;    // 20261020 ZJH 重发
    std::uint16_t nPacketId = 0;   // 20261020 ZJH 包号（QoS > 0）
};

// 20261031 ZJH 解析一条 PUBLISH：主题、QoS、retain、dup、包号、载荷
inline bool parsePublish(const Packet& pk, PublishInfo* pOut) {
    if (pk.eType != PacketType::Publish) return false;  // 20261031 ZJH 不是 PUBLISH
    std::size_t nPos = 0;   // 20261020 ZJH 读到哪
    if (!getString(pk.strBody, &nPos, &pOut->strTopic)) return false;  // 20261031 ZJH 先读主题，不够长就是坏包
    pOut->nQos = (pk.nFlags >> 1) & 0x3;                // 20261031 ZJH QoS 在标志第 1、2 位
    pOut->bRetain = (pk.nFlags & 0x01u) != 0;           // 20261031 ZJH retain 在第 0 位
    pOut->bDup = (pk.nFlags & 0x08u) != 0;              // 20261031 ZJH dup 在第 3 位
    pOut->nPacketId = 0;  // 20261031 ZJH QoS 0 没有包号，先清零
    if (pOut->nQos > 0) {  // 20261031 ZJH QoS 1 或 2 带包号
        if (nPos + 2 > pk.strBody.size()) return false;  // 20261031 ZJH 包号不够两字节
        pOut->nPacketId = get16(pk.strBody, nPos);       // 20261031 ZJH 读包号
        if (pOut->nPacketId == 0) return false;   // 20261020 ZJH 包号不能是 0（标准 2.3.1）
        nPos += 2;  // 20261031 ZJH 跳过包号
    }
    pOut->strPayload.assign(pk.strBody, nPos, std::string::npos);  // 20261031 ZJH 余下全部是载荷
    return true;    // 20261031 ZJH 解析成功
}

// 20261020 ZJH 只带包号的应答（PUBACK / PUBREC / PUBREL / PUBCOMP / UNSUBACK）：体正好 2 字节
inline bool parseAckId(const Packet& pk, std::uint16_t* pId) {
    if (pk.strBody.size() != 2) return false;  // 20261031 ZJH 体不是 2 字节：坏包
    *pId = get16(pk.strBody, 0);               // 20261031 ZJH 读包号
    return true;  // 20261031 ZJH 解析成功
}

// 20261031 ZJH 解析 CONNACK：session present 与返回码
inline bool parseConnack(const Packet& pk, bool* pSessionPresent, std::uint8_t* pReturnCode) {
    if (pk.eType != PacketType::Connack || pk.strBody.size() != 2) return false;  // 20261031 ZJH 类型不对或体不是 2 字节
    if ((static_cast<std::uint8_t>(pk.strBody[0]) & 0xFEu) != 0) return false;   // 20261020 ZJH 保留位必须 0
    *pSessionPresent = (pk.strBody[0] & 0x01) != 0;  // 20261031 ZJH 最低位是 session present
    *pReturnCode = static_cast<std::uint8_t>(pk.strBody[1]);                     // 20261031 ZJH 第二个字节是返回码
    return true;  // 20261031 ZJH 解析成功
}

// 20261031 ZJH 解析 SUBACK：包号与每个主题的返回码
inline bool parseSuback(const Packet& pk, std::uint16_t* pId, std::vector<std::uint8_t>* pCodes) {
    if (pk.eType != PacketType::Suback || pk.strBody.size() < 3) return false;  // 20261031 ZJH 类型不对或少于包号加一个返回码
    *pId = get16(pk.strBody, 0);  // 20261031 ZJH 前两字节是包号
    pCodes->clear();              // 20261031 ZJH 清掉旧的返回码
    for (std::size_t i = 2; i < pk.strBody.size(); ++i) pCodes->push_back(static_cast<std::uint8_t>(pk.strBody[i]));  // 20261031 ZJH 余下每个字节是一个返回码
    return true;                  // 20261031 ZJH 解析成功
}

// 20261020 ZJH broker 侧（用例）：解析 CONNECT
inline bool parseConnect(const Packet& pk, ConnectOptions* pOut) {
    if (pk.eType != PacketType::Connect) return false;  // 20261031 ZJH 不是 CONNECT
    std::size_t nPos = 0;   // 20261031 ZJH 读位置
    std::string strProto;   // 20261020 ZJH 协议名
    if (!getString(pk.strBody, &nPos, &strProto) || strProto != "MQTT") return false;  // 20261031 ZJH 先读协议名，必须是 MQTT
    if (nPos + 4 > pk.strBody.size()) return false;                       // 20261031 ZJH 级别、标志、保活共 4 字节
    if (static_cast<std::uint8_t>(pk.strBody[nPos]) != 4) return false;   // 20261020 ZJH 只认 3.1.1
    const std::uint8_t nFlags = static_cast<std::uint8_t>(pk.strBody[nPos + 1]);       // 20261031 ZJH 连接标志字节
    if (nFlags & 0x01u) return false;   // 20261020 ZJH 保留位必须 0
    pOut->bCleanSession = (nFlags & 0x02u) != 0;  // 20261031 ZJH 清会话位
    pOut->bHasUser = (nFlags & 0x80u) != 0;       // 20261031 ZJH 用户名位
    pOut->bHasPassword = (nFlags & 0x40u) != 0;   // 20261031 ZJH 密码位
    pOut->nKeepAliveSec = get16(pk.strBody, nPos + 2);  // 20261031 ZJH 保活秒数
    nPos += 4;                     // 20261031 ZJH 跳过级别、标志、保活
    if (!getString(pk.strBody, &nPos, &pOut->strClientId)) return false;  // 20261031 ZJH 载荷第一项：客户端 ID
    if ((nFlags & 0x04u) != 0) {   // 20261020 ZJH 有遗嘱：跳过遗嘱主题与消息
        std::string strSkip;       // 20261031 ZJH 读出来就扔
        if (!getString(pk.strBody, &nPos, &strSkip) || !getString(pk.strBody, &nPos, &strSkip)) return false;  // 20261031 ZJH 遗嘱主题与遗嘱消息各读一个串
    }
    if (pOut->bHasUser && !getString(pk.strBody, &nPos, &pOut->strUser)) return false;  // 20261031 ZJH 有用户名就读
    if (pOut->bHasPassword && !getString(pk.strBody, &nPos, &pOut->strPassword)) return false;                 // 20261031 ZJH 有密码就读
    return nPos == pk.strBody.size();  // 20261031 ZJH 刚好读到体末尾才算合规
}

// 20261020 ZJH broker 侧（用例）：解析 SUBSCRIBE（主题过滤器与要的 QoS）
inline bool parseSubscribe(const Packet& pk, std::uint16_t* pId, std::vector<std::pair<std::string, int>>* pTopics) {
    if (pk.eType != PacketType::Subscribe || pk.strBody.size() < 2) return false;  // 20261031 ZJH 类型不对或连包号都不够
    *pId = get16(pk.strBody, 0);  // 20261031 ZJH 前两字节是包号
    std::size_t nPos = 2;         // 20261031 ZJH 主题列表从第 3 字节起
    pTopics->clear();             // 20261031 ZJH 清掉旧列表
    while (nPos < pk.strBody.size()) {  // 20261031 ZJH 逐条读主题过滤器加要的 QoS
        std::string strTopic;           // 20261031 ZJH 这一条的主题过滤器
        if (!getString(pk.strBody, &nPos, &strTopic) || nPos >= pk.strBody.size()) return false;  // 20261031 ZJH 读主题，后面必须还有 QoS 字节
        pTopics->emplace_back(strTopic, static_cast<std::uint8_t>(pk.strBody[nPos]) & 0x3);       // 20261031 ZJH 记下主题与要的 QoS（只取低两位）
        ++nPos;  // 20261031 ZJH 跳过 QoS 字节
    }
    return !pTopics->empty();  // 20261031 ZJH 至少一条主题才合规
}

// 20261020 ZJH CONNACK 返回码的说法（标准 3.2.2.3）
inline const char* connackText(std::uint8_t nCode) {
    switch (nCode) {  // 20261031 ZJH 按返回码给英文说法
        case 0: return "accepted";  // 20261031 ZJH 接受
        case 1: return "unacceptable protocol version";  // 20261031 ZJH 协议版本不被接受
        case 2: return "identifier rejected";            // 20261031 ZJH 客户端 ID 被拒
        case 3: return "server unavailable";             // 20261031 ZJH 服务端不可用
        case 4: return "bad user name or password";      // 20261031 ZJH 用户名或密码错
        case 5: return "not authorized";                 // 20261031 ZJH 未授权
        default: return "unknown return code";           // 20261031 ZJH 标准外的返回码
    }
}

}   // namespace quartz::mqtt
