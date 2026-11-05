#include "LinkMessage.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSet>
#include <cmath>   // 20261019 ZJH Q13f 评审 B-M8：心跳 line 段核整数（std::floor）
#include <limits>  // 20261029 ZJH 审核 A3-7：quiet_NaN（取整数字段时的「缺键」哨兵）
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::link {

namespace {

// 20260913 ZJH 解 JSON 顶层对象。坏 JSON / 顶层不是对象 / 空载荷都给原因，绝不静默当成空对象——
// 静默的话，一条被截断的报文会变成「所有字段都取缺省」的合法命令
bool parseObject(const QByteArray& payload, QJsonObject* pOut, QString* pErr) {
    const auto fail = [pErr](const QString& s) { if (pErr) *pErr = s; return false; };  // 20261031 ZJH 写原因并返回 false 的小工具
    if (payload.isEmpty()) return fail(QCoreApplication::translate("LinkMessage", "载荷为空"));  // 20261031 ZJH 空载荷直接拒
    QJsonParseError err{};  // 20261031 ZJH 解析错误信息
    const QJsonDocument doc = QJsonDocument::fromJson(payload, &err);                        // 20261031 ZJH 解析 JSON
    // 20261031 ZJH 解析出错，报出错位置与原因
    if (err.error != QJsonParseError::NoError)
        return fail(QCoreApplication::translate("LinkMessage", "JSON 解析失败（偏移 %1）：%2").arg(err.offset).arg(err.errorString()));
    if (!doc.isObject()) return fail(QCoreApplication::translate("LinkMessage", "JSON 顶层不是对象"));  // 20261031 ZJH 顶层不是对象，拒
    *pOut = doc.object();  // 20261031 ZJH 写回解出的对象
    return true;           // 20261031 ZJH 解析成功
}

// 20261031 ZJH 把 JSON 对象编成紧凑字节，控制消息都走它
QByteArray dump(const QJsonObject& o) {
    return QJsonDocument(o).toJson(QJsonDocument::Compact);  // 20261031 ZJH 紧凑格式不含空白，抓包也能直接看
}

// 20260913 ZJH 取字段一律**显式验类型**，不靠 Qt 的静默退化（toInt 对字符串返回 0、
// toString 对数字返回空）。bRequired 为真时缺字段也算错
bool takeString(const QJsonObject& o, const char* szKey, QString* pOut, QString* pErr, bool bRequired) {
    const QJsonValue v = o.value(QLatin1String(szKey));  // 20261031 ZJH 按键名取值
    if (v.isUndefined() || v.isNull()) {                 // 20261031 ZJH 缺键或为 null
        if (!bRequired) return true;                     // 20261031 ZJH 可选字段缺了不算错，输出保持缺省
        if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "缺少字段 %1").arg(QLatin1String(szKey));  // 20261031 ZJH 必填字段缺了，点名哪个键
        return false;  // 20261031 ZJH 拒
    }
    if (!v.isString()) {  // 20261031 ZJH 类型不是字符串
        if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "字段 %1 应为字符串").arg(QLatin1String(szKey));  // 20261031 ZJH 点名哪个键类型不对
        return false;     // 20261031 ZJH 拒
    }
    *pOut = v.toString();  // 20261031 ZJH 取到字符串
    return true;           // 20261031 ZJH 取到了
}

// 20261031 ZJH 取一个数字字段，缺键时按 bRequired 决定算不算错，类型不对一律拒
bool takeNumber(const QJsonObject& o, const char* szKey, double* pOut, QString* pErr, bool bRequired) {
    const QJsonValue v = o.value(QLatin1String(szKey));  // 20261031 ZJH 按键名取值
    if (v.isUndefined() || v.isNull()) {                 // 20261031 ZJH 缺键或为 null
        if (!bRequired) return true;                     // 20261031 ZJH 可选字段缺了不算错，输出保持缺省
        if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "缺少字段 %1").arg(QLatin1String(szKey));  // 20261031 ZJH 必填字段缺了，点名哪个键
        return false;  // 20261031 ZJH 拒
    }
    if (!v.isDouble()) {  // 20261031 ZJH 类型不是数字
        if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "字段 %1 应为数字").arg(QLatin1String(szKey));  // 20261031 ZJH 点名哪个键类型不对
        return false;     // 20261031 ZJH 拒
    }
    *pOut = v.toDouble();  // 20261031 ZJH 取到数字
    return true;           // 20261031 ZJH 取到了
}

// 20261031 ZJH 取一个布尔字段，缺键不算错，类型不对拒
bool takeBool(const QJsonObject& o, const char* szKey, bool* pOut, QString* pErr) {
    const QJsonValue v = o.value(QLatin1String(szKey));  // 20261031 ZJH 按键名取值
    if (v.isUndefined() || v.isNull()) return true;   // 布尔缺省即 false，不算错
    if (!v.isBool()) {  // 20261031 ZJH 类型不是布尔
        if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "字段 %1 应为布尔").arg(QLatin1String(szKey));  // 20261031 ZJH 点名哪个键类型不对
        return false;   // 20261031 ZJH 拒
    }
    *pOut = v.toBool();  // 20261031 ZJH 取到布尔值
    return true;         // 20261031 ZJH 取到了
}

// 20260913 ZJH JSON 的数字是 double，53 位以内的整数精确。件号/帧号用 quint64 声明是为了
// 与内核类型一致；真要超过 2^53 才会失真，那等于连续跑十几年不重启且每微秒一件，不现实
// 20261029 ZJH 审核 A3-7：原来 toU64 只判了负数（负的静默变 0）、其余字段直接 static_cast——浮点转整数超出目标类型是未定义行为
//（MSVC 上成 0x8000…：件号变成另一件、ackSeq 让 Stop 的应答判断失真）。改成先判「范围内的整数」再转（同 AsmVars 的 msOf），越界按报文坏了拒收
constexpr double kExactIntMax = 9007199254740992.0;   // 20261029 ZJH 2^53：double 能精确表示的整数上界
constexpr double kU32Max = 4294967295.0;              // 20261029 ZJH 32 位无符号上界

// 20261029 ZJH 一个数是不是 [dMin, dMax] 里的整数；不是就点名字段、写原因
bool wholeIn(double d, double dMin, double dMax, const QString& strKey, QString* pErr) {
    if (d >= dMin && d <= dMax && d == std::floor(d)) return true;   // 20261029 ZJH 范围内的整数（NaN 两个比较都假，落到下面）
    if (pErr) {   // 20261029 ZJH 调用方要原因才写
        // 20261031 ZJH 点名字段并写出允许的范围
        *pErr = QCoreApplication::translate("LinkMessage", "字段 %1 应为 %2 到 %3 之间的整数")
                    .arg(strKey, QString::number(dMin, 'f', 0), QString::number(dMax, 'f', 0));
    }
    return false;   // 20261029 ZJH 越界 / 不是整数：按坏报文
}

// 20261029 ZJH 取一个整数字段：缺键 / 类型不对同 takeNumber（缺键时 *pOut 保持缺省）；有值就先判 [dMin, dMax] 的整数，范围内才转
template <class T>
bool takeWhole(const QJsonObject& o, const char* szKey, double dMin, double dMax, T* pOut, QString* pErr, bool bRequired) {
    double d = std::numeric_limits<double>::quiet_NaN();   // 20261029 ZJH 哨兵：JSON 里没有 NaN，取完还是它 = 缺键
    if (!takeNumber(o, szKey, &d, pErr, bRequired)) return false;   // 20261029 ZJH 缺必填 / 不是数
    if (std::isnan(d)) return true;                                  // 20261029 ZJH 可选字段缺键：保持缺省
    if (!wholeIn(d, dMin, dMax, QLatin1String(szKey), pErr)) return false;   // 20261029 ZJH 越界 / 不是整数：拒
    *pOut = static_cast<T>(d);   // 20261029 ZJH 范围内：精确
    return true;                 // 20261029 ZJH 取到了
}

// 20261029 ZJH 三种常用的：无符号 64 位（件号、帧号、计数）、32 位无符号（方案指纹、应答序号）、有符号时刻（单调时钟微秒，可以为负：对时里从机钟慢时）
bool takeU64(const QJsonObject& o, const char* szKey, quint64* pOut, QString* pErr, bool bRequired) {
    return takeWhole(o, szKey, 0.0, kExactIntMax, pOut, pErr, bRequired);   // 20261029 ZJH [0, 2^53]
}
// 20261031 ZJH 取 32 位无符号整数字段
bool takeU32(const QJsonObject& o, const char* szKey, quint32* pOut, QString* pErr, bool bRequired) {
    return takeWhole(o, szKey, 0.0, kU32Max, pOut, pErr, bRequired);        // 20261029 ZJH [0, 2^32−1]
}
// 20261031 ZJH 取有符号 64 位时刻字段
bool takeI64(const QJsonObject& o, const char* szKey, qint64* pOut, QString* pErr, bool bRequired) {
    return takeWhole(o, szKey, -kExactIntMax, kExactIntMax, pOut, pErr, bRequired);   // 20261029 ZJH [−2^53, 2^53]
}

// ImageChunk 的定长头：站名长度(2) + 帧号(8) + 片序(4) + 片数(4) + **像素字节数(4)**，大端，
// 随后是站名字节与裸像素。
// 20260913 ZJH 像素字节数**是必需的**，虽然帧层已经有长度与 CRC：没有它的话，
// 「被截断的分片」与「本来就短的分片」在本层完全分不开——写用例时就是被这一条照出来的。
// 多 4 个字节换来消息**自校验**，而且分片一旦被存盘或转发到帧之外（将来的补发缓冲就是这种），
// 帧层那道保护就不在了
constexpr int kChunkFixedHeader = 2 + 8 + 4 + 4 + 4;

void putU16(QByteArray* p, quint16 v) { p->append(char((v >> 8) & 0xFF)); p->append(char(v & 0xFF)); }  // 20261031 ZJH 按大端写入 16 位整数
// 20261031 ZJH 按大端写入 32 位整数
void putU32(QByteArray* p, quint32 v) {
    for (int i = 3; i >= 0; --i) p->append(char((v >> (i * 8)) & 0xFF));  // 20261031 ZJH 从最高字节往低逐字节写
}
// 20261031 ZJH 按大端写入 64 位整数
void putU64(QByteArray* p, quint64 v) {
    for (int i = 7; i >= 0; --i) p->append(char((v >> (i * 8)) & 0xFF));  // 20261031 ZJH 从最高字节往低逐字节写
}
quint16 getU16(const char* p) { return quint16((quint8(p[0]) << 8) | quint8(p[1])); }  // 20261031 ZJH 按大端读出 16 位整数
// 20261031 ZJH 按大端读出 32 位整数
quint32 getU32(const char* p) {
    quint32 v = 0;  // 20261031 ZJH 累加结果
    for (int i = 0; i < 4; ++i) v = (v << 8) | quint8(p[i]);  // 20261031 ZJH 每读一字节左移 8 位再拼上
    return v;       // 20261031 ZJH 返回拼好的值
}
// 20261031 ZJH 按大端读出 64 位整数
quint64 getU64(const char* p) {
    quint64 v = 0;  // 20261031 ZJH 累加结果
    for (int i = 0; i < 8; ++i) v = (v << 8) | quint8(p[i]);  // 20261031 ZJH 每读一字节左移 8 位再拼上
    return v;       // 20261031 ZJH 返回拼好的值
}

}

// ========================= 握手 =========================

QByteArray HelloMsg::toPayload() const {
    // 20261031 ZJH Hello 编成 JSON：协议、软件、HALCON 版本与口令
    QJsonObject o;
    o.insert(QStringLiteral("protocol"), static_cast<int>(nProtocolVersion));  // 20261031 ZJH 协议版本
    o.insert(QStringLiteral("software"), strSoftwareVersion);                  // 20261031 ZJH 软件版本
    o.insert(QStringLiteral("halcon"), strHalconVersion);                      // 20261031 ZJH HALCON 版本
    o.insert(QStringLiteral("password"), strPassword);  // 20261031 ZJH 口令，只用于配错机器的护栏
    return dump(o);  // 20261031 ZJH 紧凑格式编成字节
}

// 20261031 ZJH 从载荷解出 Hello，三个版本必填、口令可缺
bool HelloMsg::fromPayload(const QByteArray& payload, HelloMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }  // 20261031 ZJH 没给输出位置
    QJsonObject o;  // 20261031 ZJH 解出的 JSON 对象
    if (!parseObject(payload, &o, pErr)) return false;  // 20261031 ZJH 载荷不是合法 JSON 对象就拒
    HelloMsg m;     // 20261031 ZJH 先在局部解，全部通过才写回
    if (!takeWhole(o, "protocol", 0.0, 65535.0, &m.nProtocolVersion, pErr, true)) return false;   // 20261029 ZJH 审核 A3-7：16 位范围内的整数才收
    if (!takeString(o, "software", &m.strSoftwareVersion, pErr, true)) return false;              // 20261031 ZJH 软件版本必填
    if (!takeString(o, "halcon", &m.strHalconVersion, pErr, true)) return false;                  // 20261031 ZJH HALCON 版本必填
    if (!takeString(o, "password", &m.strPassword, pErr, false)) return false;                    // 20261031 ZJH 口令可缺
    *pOut = m;  // 20261031 ZJH 全部字段合法，写回输出
    return true;  // 20261031 ZJH 解码成功
}

// 20261031 ZJH HelloAck 编成 JSON：版本、算子清单，有签名表时一并带上
QByteArray HelloAckMsg::toPayload() const {
    QJsonObject o;  // 20261031 ZJH 要编出的 JSON 对象
    o.insert(QStringLiteral("protocol"), static_cast<int>(nProtocolVersion));  // 20261031 ZJH 协议版本
    o.insert(QStringLiteral("software"), strSoftwareVersion);                  // 20261031 ZJH 软件版本
    o.insert(QStringLiteral("halcon"), strHalconVersion);                      // 20261031 ZJH HALCON 版本
    QJsonArray arr;  // 20261031 ZJH 算子清单数组
    for (const QString& s : lstTools) arr.append(s);  // 20261031 ZJH 逐个放入算子名
    o.insert(QStringLiteral("tools"), arr);           // 20261031 ZJH 写入算子清单
    if (!mapToolSpecs.isEmpty()) {                    // 20261031 ZJH 有签名表才写
        QJsonObject specs;  // 20261031 ZJH 算子名到它的参数签名表
        for (auto it = mapToolSpecs.constBegin(); it != mapToolSpecs.constEnd(); ++it) {  // 20261031 ZJH 逐个算子
            QJsonObject one;  // 20261031 ZJH 这个算子的键到签名
            for (auto jt = it.value().constBegin(); jt != it.value().constEnd(); ++jt) one.insert(jt.key(), jt.value());  // 20261031 ZJH 逐个参数键放入签名
            specs.insert(it.key(), one);  // 20261031 ZJH 写入这个算子
        }
        o.insert(QStringLiteral("toolSpecs"), specs);  // 20261031 ZJH 写入签名表
    }
    return dump(o);  // 20261031 ZJH 紧凑格式编成字节
}

// 20261031 ZJH 从载荷解出 HelloAck，版本必填，算子清单与签名表可缺
bool HelloAckMsg::fromPayload(const QByteArray& payload, HelloAckMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }  // 20261031 ZJH 没给输出位置
    QJsonObject o;  // 20261031 ZJH 解出的 JSON 对象
    if (!parseObject(payload, &o, pErr)) return false;  // 20261031 ZJH 载荷不是合法 JSON 对象就拒
    HelloAckMsg m;  // 20261031 ZJH 先在局部解，全部通过才写回
    if (!takeWhole(o, "protocol", 0.0, 65535.0, &m.nProtocolVersion, pErr, true)) return false;   // 20261029 ZJH 审核 A3-7：16 位范围内的整数才收
    if (!takeString(o, "software", &m.strSoftwareVersion, pErr, true)) return false;              // 20261031 ZJH 软件版本必填
    if (!takeString(o, "halcon", &m.strHalconVersion, pErr, true)) return false;                  // 20261031 ZJH HALCON 版本必填
    const QJsonValue vTools = o.value(QStringLiteral("tools"));  // 20261031 ZJH 算子清单键
    if (!vTools.isUndefined() && !vTools.isNull()) {             // 20261031 ZJH 写了才解析
        if (!vTools.isArray()) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "字段 tools 应为数组"); return false; }  // 20261031 ZJH 不是数组，拒
        for (const QJsonValue& v : vTools.toArray()) if (v.isString()) m.lstTools << v.toString();  // 20261031 ZJH 只收字符串项
    }
    // 20260914 ZJH HC11：可选。缺键 ⇒ 空表 ⇒ 主机不比（老版本从机）。
    // 一个算子零个参数也要占一格空对象——「有这个算子但没参数」与「没这个算子」是两回事
    const QJsonValue vSpecs = o.value(QStringLiteral("toolSpecs"));
    if (!vSpecs.isUndefined() && !vSpecs.isNull()) {  // 20261031 ZJH 写了签名表才解析
        if (!vSpecs.isObject()) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "字段 toolSpecs 应为对象"); return false; }  // 20261031 ZJH 不是对象，拒
        const QJsonObject specs = vSpecs.toObject();  // 20261031 ZJH 签名表对象
        for (auto it = specs.constBegin(); it != specs.constEnd(); ++it) {  // 20261031 ZJH 逐个算子
            if (!it.value().isObject()) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "toolSpecs.%1 应为对象").arg(it.key()); return false; }  // 20261031 ZJH 某个算子的值不是对象，拒并点名
            QMap<QString, QString> one;               // 20261031 ZJH 这个算子的键到签名
            const QJsonObject oo = it.value().toObject();                   // 20261031 ZJH 这个算子的对象
            for (auto jt = oo.constBegin(); jt != oo.constEnd(); ++jt) {    // 20261031 ZJH 逐个参数键
                if (!jt.value().isString()) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "toolSpecs.%1.%2 应为字符串").arg(it.key(), jt.key()); return false; }  // 20261031 ZJH 签名不是字符串，拒并点名算子与键
                one.insert(jt.key(), jt.value().toString());                // 20261031 ZJH 记下这个键的签名
            }
            m.mapToolSpecs.insert(it.key(), one);  // 20261031 ZJH 记下这个算子
        }
    }
    *pOut = m;  // 20261031 ZJH 全部字段合法，写回输出
    return true;  // 20261031 ZJH 解码成功
}

// 20261031 ZJH 比对两端协议、软件、HALCON 版本，任一不同就拒并说明是哪一个
bool handshakeCompatible(const HelloMsg& local, const HelloAckMsg& remote, QString* pWhy) {
    const auto no = [pWhy](const QString& s) { if (pWhy) *pWhy = s; return false; };  // 20261031 ZJH 写原因并返回 false 的小工具
    if (pWhy) pWhy->clear();  // 20261031 ZJH 先清空旧原因
    // 20261031 ZJH 协议版本不同，报出两端各是什么
    if (local.nProtocolVersion != remote.nProtocolVersion)
        return no(QCoreApplication::translate("LinkMessage", "协议版本不一致：本机 %1，对端 %2")
                      .arg(local.nProtocolVersion).arg(remote.nProtocolVersion));
    // 20261031 ZJH 软件版本不同，报出两端各是什么
    if (local.strSoftwareVersion != remote.strSoftwareVersion)
        return no(QCoreApplication::translate("LinkMessage", "软件版本不一致：本机 %1，对端 %2")
                      .arg(local.strSoftwareVersion, remote.strSoftwareVersion));
    // 20261031 ZJH HALCON 版本不同，报出两端各是什么
    if (local.strHalconVersion != remote.strHalconVersion)
        return no(QCoreApplication::translate("LinkMessage", "HALCON 版本不一致：本机 %1，对端 %2（同一张图可能算出不同的数）")
                      .arg(local.strHalconVersion, remote.strHalconVersion));
    return true;  // 20261031 ZJH 三个版本都一致
}

// 20261031 ZJH 口令校验：两端都空或相等就放行，原因里绝不写口令
bool passwordAccepted(const QString& strLocal, const QString& strRemote, QString* pWhy) {
    if (pWhy) pWhy->clear();  // 20261031 ZJH 先清空旧原因
    if (strLocal.isEmpty() && strRemote.isEmpty()) return true;   // 两端都没配：放行
    if (strLocal == strRemote) return true;                       // 20261031 ZJH 两端相等，放行
    // 20260913 ZJH **绝不把口令写进报文**——日志会被拷来拷去、截图发到群里。
    // 只说「对不上」以及两端各自「配没配」，那已经足够定位漏配这种最常见的原因
    if (pWhy) {
        // 20261031 ZJH 只说两端各自配没配
        *pWhy = QCoreApplication::translate("LinkMessage", "握手口令不匹配（本机%1，对端%2）")
                    .arg(strLocal.isEmpty() ? QCoreApplication::translate("LinkMessage", "未配置") : QCoreApplication::translate("LinkMessage", "已配置"),
                         strRemote.isEmpty() ? QCoreApplication::translate("LinkMessage", "未配置") : QCoreApplication::translate("LinkMessage", "已配置"));
    }
    return false;  // 20261031 ZJH 口令不符
}

// 20261031 ZJH 列出流程要用而对端没有的算子，去重且保持首次出现的顺序
QStringList missingTools(const QStringList& lstRequired, const QStringList& lstAvailable) {
    const QSet<QString> setHave(lstAvailable.begin(), lstAvailable.end());  // 20261031 ZJH 对端已有的算子集合
    QSet<QString> setSeen;  // 20261031 ZJH 已经报过的算子，用于去重
    QStringList lstOut;     // 20261031 ZJH 结果列表
    for (const QString& s : lstRequired) {  // 20261031 ZJH 逐个看流程要用的算子
        if (setHave.contains(s) || setSeen.contains(s)) continue;  // 20261031 ZJH 对端有，或已报过，跳过
        setSeen.insert(s);                  // 20261031 ZJH 记为已报
        lstOut << s;   // 去重且保持首次出现的顺序
    }
    return lstOut;     // 20261031 ZJH 返回缺的算子
}

// 20260913 ZJH 借 Qt 的 JSON 编解码器：包成单元素数组 → 转成字节 → 剥掉两端方括号。
// 手写转义表是经典出错点，而带引号、反斜杠、中文的参数值现场都会出现
QString encodeParamValue(const QVariant& value) {
    // 20261031 ZJH 单元素数组
    QJsonArray arr;
    arr.append(QJsonValue::fromVariant(value));  // 20261031 ZJH 参数值转成 JSON 值放进去
    const QByteArray bytes = QJsonDocument(arr).toJson(QJsonDocument::Compact).trimmed();  // 20261031 ZJH 编成紧凑字节并去掉首尾空白
    if (bytes.size() < 2 || bytes.front() != '[' || bytes.back() != ']') return QString();  // 20261031 ZJH 不是方括号包着的就当编不出，返回空串
    return QString::fromUtf8(bytes.mid(1, bytes.size() - 2));  // 20261031 ZJH 剥掉两端方括号，剩下的就是裸 JSON 值
}

// 20261031 ZJH 把裸 JSON 值解回参数值，解不出一律返回 false 并给原因
bool decodeParamValue(const QString& strValueJson, QVariant* pOut, QString* pErr) {
    const auto fail = [pErr](const QString& s) { if (pErr) *pErr = s; return false; };  // 20261031 ZJH 写原因并返回 false 的小工具
    if (!pOut) return fail(QCoreApplication::translate("LinkMessage", "输出指针为空"));       // 20261031 ZJH 没给输出位置
    if (strValueJson.isEmpty()) return fail(QCoreApplication::translate("LinkMessage", "参数值为空"));  // 20261031 ZJH 空串不是合法的值
    // 20260913 ZJH 反向也借 Qt：包回数组再解。顺带把「顶层裸标量各家解析器支持不一」这件事绕开了
    QJsonParseError err{};  // 20261031 ZJH 解析错误信息
    const QJsonDocument doc = QJsonDocument::fromJson("[" + strValueJson.toUtf8() + "]", &err);    // 20261031 ZJH 包回方括号再解析
    // 20261031 ZJH 不是合法 JSON，报出错位置与原因
    if (err.error != QJsonParseError::NoError)
        return fail(QCoreApplication::translate("LinkMessage", "参数值不是合法 JSON（偏移 %1）：%2").arg(err.offset).arg(err.errorString()));
    const QJsonArray arr = doc.array();  // 20261031 ZJH 解出的数组
    if (arr.size() != 1) return fail(QCoreApplication::translate("LinkMessage", "参数值应当只有一个"));  // 20261031 ZJH 必须恰好一个值，原文是逗号分隔的多个值或只有空白都拒
    const QJsonValue v = arr.at(0);      // 20261031 ZJH 取出那个值
    // 20260913 ZJH null 不是「没配」而是**配错了**：参数没有「空」这种取值，
    // 放过去的话算子会拿到一个默认构造的 QVariant，行为等同于那个类型的零值
    if (v.isNull() || v.isUndefined()) return fail(QCoreApplication::translate("LinkMessage", "参数值为 null"));
    *pOut = v.toVariant();  // 20261031 ZJH 转成参数值写回
    return true;            // 20261031 ZJH 解码成功
}

// ========================= 主 → 从 =========================

QByteArray PushFlowMsg::toPayload() const {
    // 20261031 ZJH PushFlow 编成 JSON：工位、整段流程文本、版本戳
    QJsonObject o;
    o.insert(QStringLiteral("station"), strStation);  // 20261031 ZJH 工位名
    o.insert(QStringLiteral("flow"), QString::fromUtf8(flowJson));  // 20261031 ZJH 流程 JSON 按 UTF-8 文本放进去，不解释
    o.insert(QStringLiteral("flowVersion"), static_cast<double>(nFlowVersion));  // 20261031 ZJH 版本戳
    return dump(o);  // 20261031 ZJH 紧凑格式编成字节
}

// 20261031 ZJH 从载荷解出 PushFlow，工位与流程必填
bool PushFlowMsg::fromPayload(const QByteArray& payload, PushFlowMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }  // 20261031 ZJH 没给输出位置
    QJsonObject o;  // 20261031 ZJH 解出的 JSON 对象
    if (!parseObject(payload, &o, pErr)) return false;  // 20261031 ZJH 载荷不是合法 JSON 对象就拒
    PushFlowMsg m;  // 20261031 ZJH 先在局部解，全部通过才写回
    if (!takeString(o, "station", &m.strStation, pErr, true)) return false;  // 20261031 ZJH 工位名必填
    QString strFlow;  // 20261031 ZJH 流程文本
    if (!takeString(o, "flow", &strFlow, pErr, true)) return false;               // 20261031 ZJH 流程必填
    m.flowJson = strFlow.toUtf8();  // 20261031 ZJH 转回 UTF-8 字节
    if (!takeU32(o, "flowVersion", &m.nFlowVersion, pErr, false)) return false;   // 20261029 ZJH 审核 A3-7：32 位范围内的整数才收（缺 = 0）
    *pOut = m;                      // 20261031 ZJH 全部字段合法，写回输出
    return true;                    // 20261031 ZJH 解码成功
}

// 20261031 ZJH SetParam 编成 JSON：工位、节点、键、裸 JSON 值
QByteArray SetParamMsg::toPayload() const {
    QJsonObject o;  // 20261031 ZJH 要编出的 JSON 对象
    o.insert(QStringLiteral("station"), strStation);  // 20261031 ZJH 工位名
    o.insert(QStringLiteral("node"), strNode);        // 20261031 ZJH 节点名
    o.insert(QStringLiteral("key"), strKey);          // 20261031 ZJH 参数键
    o.insert(QStringLiteral("value"), strValueJson);  // 20261031 ZJH 裸 JSON 值按字符串放
    return dump(o);  // 20261031 ZJH 紧凑格式编成字节
}

// 20261031 ZJH 从载荷解出 SetParam，四个字段都必填
bool SetParamMsg::fromPayload(const QByteArray& payload, SetParamMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }  // 20261031 ZJH 没给输出位置
    QJsonObject o;  // 20261031 ZJH 解出的 JSON 对象
    if (!parseObject(payload, &o, pErr)) return false;  // 20261031 ZJH 载荷不是合法 JSON 对象就拒
    SetParamMsg m;  // 20261031 ZJH 先在局部解，全部通过才写回
    if (!takeString(o, "station", &m.strStation, pErr, true)) return false;  // 20261031 ZJH 工位名必填
    if (!takeString(o, "node", &m.strNode, pErr, true)) return false;        // 20261031 ZJH 节点名必填
    if (!takeString(o, "key", &m.strKey, pErr, true)) return false;          // 20261031 ZJH 参数键必填
    if (!takeString(o, "value", &m.strValueJson, pErr, true)) return false;  // 20261031 ZJH 值必填
    *pOut = m;  // 20261031 ZJH 全部字段合法，写回输出
    return true;  // 20261031 ZJH 解码成功
}

// 20261031 ZJH Trigger 编成 JSON：工位、件号、主机时间戳
QByteArray TriggerMsg::toPayload() const {
    QJsonObject o;  // 20261031 ZJH 要编出的 JSON 对象
    o.insert(QStringLiteral("station"), strStation);  // 20261031 ZJH 工位名
    o.insert(QStringLiteral("partNo"), static_cast<double>(nPartNo));  // 20261031 ZJH 件号
    o.insert(QStringLiteral("masterTsUs"), static_cast<double>(nMasterTsUs));  // 20261031 ZJH 主机时间戳
    return dump(o);  // 20261031 ZJH 紧凑格式编成字节
}

// 20261031 ZJH 从载荷解出 Trigger，工位必填，件号与时间戳可缺
bool TriggerMsg::fromPayload(const QByteArray& payload, TriggerMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }  // 20261031 ZJH 没给输出位置
    QJsonObject o;  // 20261031 ZJH 解出的 JSON 对象
    if (!parseObject(payload, &o, pErr)) return false;  // 20261031 ZJH 载荷不是合法 JSON 对象就拒
    TriggerMsg m;   // 20261031 ZJH 先在局部解，全部通过才写回
    if (!takeString(o, "station", &m.strStation, pErr, true)) return false;    // 20261031 ZJH 工位名必填
    if (!takeU64(o, "partNo", &m.nPartNo, pErr, false)) return false;          // 20261029 ZJH 审核 A3-7：[0, 2^53] 的整数才收（负的不再静默变 0）
    if (!takeI64(o, "masterTsUs", &m.nMasterTsUs, pErr, false)) return false;  // 20261029 ZJH 审核 A3-7：±2^53 的整数才收
    *pOut = m;  // 20261031 ZJH 全部字段合法，写回输出
    return true;  // 20261031 ZJH 解码成功
}

// 20261031 ZJH Control 编成 JSON：动作名与参数
QByteArray ControlMsg::toPayload() const {
    QJsonObject o;  // 20261031 ZJH 要编出的 JSON 对象
    o.insert(QStringLiteral("action"), strAction);  // 20261031 ZJH 动作名
    o.insert(QStringLiteral("arg"), strArg);        // 20261031 ZJH 动作参数
    return dump(o);  // 20261031 ZJH 紧凑格式编成字节
}

// 20261031 ZJH 从载荷解出 Control，动作必填、参数可缺
bool ControlMsg::fromPayload(const QByteArray& payload, ControlMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }  // 20261031 ZJH 没给输出位置
    QJsonObject o;  // 20261031 ZJH 解出的 JSON 对象
    if (!parseObject(payload, &o, pErr)) return false;  // 20261031 ZJH 载荷不是合法 JSON 对象就拒
    ControlMsg m;   // 20261031 ZJH 先在局部解，全部通过才写回
    if (!takeString(o, "action", &m.strAction, pErr, true)) return false;  // 20261031 ZJH 动作名必填
    if (!takeString(o, "arg", &m.strArg, pErr, false)) return false;       // 20261031 ZJH 参数可缺
    *pOut = m;      // 20261031 ZJH 全部字段合法，写回输出
    return true;    // 20261031 ZJH 解码成功
}

// 20261031 ZJH PartBase 编成 JSON：工位与下一件的件号
QByteArray PartBaseMsg::toPayload() const {
    QJsonObject o;  // 20261031 ZJH 要编出的 JSON 对象
    o.insert(QStringLiteral("station"), strStation);  // 20261031 ZJH 工位名
    o.insert(QStringLiteral("nextPartNo"), static_cast<double>(nNextPartNo));  // 20261031 ZJH 下一件的件号
    return dump(o);  // 20261031 ZJH 紧凑格式编成字节
}

// 20261031 ZJH 从载荷解出 PartBase，工位与件号都必填
bool PartBaseMsg::fromPayload(const QByteArray& payload, PartBaseMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }  // 20261031 ZJH 没给输出位置
    QJsonObject o;  // 20261031 ZJH 解出的 JSON 对象
    if (!parseObject(payload, &o, pErr)) return false;  // 20261031 ZJH 载荷不是合法 JSON 对象就拒
    PartBaseMsg m;  // 20261031 ZJH 先在局部解，全部通过才写回
    if (!takeString(o, "station", &m.strStation, pErr, true)) return false;    // 20261031 ZJH 工位名必填
    // 20260914 ZJH nextPartNo 是**必填**：缺了它就成了「撤销对齐」，而那与「主机想对齐
    // 但漏写了一个键」在线上长得一模一样。对齐这件事不该有默认值
    if (!takeU64(o, "nextPartNo", &m.nNextPartNo, pErr, true)) return false;   // 20261029 ZJH 审核 A3-7：[0, 2^53] 的整数才收
    *pOut = m;  // 20261031 ZJH 全部字段合法，写回输出
    return true;  // 20261031 ZJH 解码成功
}

// 20261031 ZJH RequestImage 编成 JSON：工位、帧号、压缩质量
QByteArray RequestImageMsg::toPayload() const {
    QJsonObject o;  // 20261031 ZJH 要编出的 JSON 对象
    o.insert(QStringLiteral("station"), strStation);  // 20261031 ZJH 工位名
    o.insert(QStringLiteral("frameId"), static_cast<double>(nFrameId));  // 20261031 ZJH 帧号
    o.insert(QStringLiteral("quality"), nQuality);                       // 20261031 ZJH 压缩质量
    return dump(o);  // 20261031 ZJH 紧凑格式编成字节
}

// 20261031 ZJH 从载荷解出 RequestImage，工位必填，帧号与质量可缺
bool RequestImageMsg::fromPayload(const QByteArray& payload, RequestImageMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }  // 20261031 ZJH 没给输出位置
    QJsonObject o;  // 20261031 ZJH 解出的 JSON 对象
    if (!parseObject(payload, &o, pErr)) return false;                    // 20261031 ZJH 载荷不是合法 JSON 对象就拒
    RequestImageMsg m;  // 20261031 ZJH 先在局部解，全部通过才写回
    if (!takeString(o, "station", &m.strStation, pErr, true)) return false;  // 20261031 ZJH 工位名必填
    if (!takeU64(o, "frameId", &m.nFrameId, pErr, false)) return false;   // 20261029 ZJH 审核 A3-7：[0, 2^53] 的整数才收
    m.nQuality = 80;                                                       // 20261029 ZJH 缺键时的缺省（同原来）
    if (!takeWhole(o, "quality", -2147483648.0, 2147483647.0, &m.nQuality, pErr, false)) return false;   // 20261029 ZJH 审核 A3-7：int 范围内的整数才收
    *pOut = m;  // 20261031 ZJH 全部字段合法，写回输出
    return true;  // 20261031 ZJH 解码成功
}

// ========================= 从 → 主 =========================

QByteArray RunRecordMsg::toPayload() const {
    // 20261031 ZJH RunRecord 编成 JSON：工位、件号、序号、判定、耗时、完成时刻、有无帧、方案指纹
    QJsonObject o;
    o.insert(QStringLiteral("station"), strStation);  // 20261031 ZJH 工位名
    o.insert(QStringLiteral("partNo"), static_cast<double>(nPartNo));  // 20261031 ZJH 件号
    o.insert(QStringLiteral("runSeq"), static_cast<double>(nRunSeq));  // 20261031 ZJH 运行序号
    o.insert(QStringLiteral("ok"), bOk);              // 20261031 ZJH 判定
    o.insert(QStringLiteral("totalUs"), static_cast<double>(nTotalUs));  // 20261031 ZJH 总耗时
    o.insert(QStringLiteral("doneTsUs"), static_cast<double>(nDoneTsUs));  // 20261031 ZJH 完成时刻
    o.insert(QStringLiteral("hasFrame"), bHasFrame);                       // 20261031 ZJH 那一轮有没有帧
    o.insert(QStringLiteral("flowVersion"), static_cast<double>(nFlowVersion));  // 20261031 ZJH 方案指纹
    return dump(o);  // 20261031 ZJH 紧凑格式编成字节
}

// 20261031 ZJH 从载荷解出 RunRecord，工位必填，其余可缺
bool RunRecordMsg::fromPayload(const QByteArray& payload, RunRecordMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QStringLiteral("输出指针为空"); return false; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
    QJsonObject o;  // 20261031 ZJH 解出的 JSON 对象
    if (!parseObject(payload, &o, pErr)) return false;                  // 20261031 ZJH 载荷不是合法 JSON 对象就拒
    RunRecordMsg m;  // 20261031 ZJH 先在局部解，全部通过才写回
    if (!takeString(o, "station", &m.strStation, pErr, true)) return false;  // 20261031 ZJH 工位名必填
    if (!takeU64(o, "partNo", &m.nPartNo, pErr, false)) return false;   // 20261029 ZJH 审核 A3-7：[0, 2^53] 的整数才收
    if (!takeU64(o, "runSeq", &m.nRunSeq, pErr, false)) return false;   // 20261029 ZJH 审核 A3-7：同上
    if (!takeBool(o, "ok", &m.bOk, pErr)) return false;                     // 20261031 ZJH 判定，缺键为不合格
    if (!takeI64(o, "totalUs", &m.nTotalUs, pErr, false)) return false;     // 20261029 ZJH 审核 A3-7：±2^53 的整数才收
    if (!takeI64(o, "doneTsUs", &m.nDoneTsUs, pErr, false)) return false;   // 20261029 ZJH 审核 A3-7：同上（从机单调时钟）
    // 20260913 ZJH 缺这个键时 m.bHasFrame 保持结构体缺省的 true（takeBool 缺字段不改写）——
    // 老版本发来的报文没有它，而那些绝大多数是正常记录，见 LinkMessage.h 的字段注释
    if (!takeBool(o, "hasFrame", &m.bHasFrame, pErr)) return false;
    // 20260914 ZJH HC10：可选。缺键时保持 0（= 未知），主机对 0 不判——老版本从机的记录照收
    if (!takeU32(o, "flowVersion", &m.nFlowVersion, pErr, false)) return false;   // 20261029 ZJH 审核 A3-7：32 位范围内的整数才收
    *pOut = m;  // 20261031 ZJH 全部字段合法，写回输出
    return true;  // 20261031 ZJH 解码成功
}

// 20261031 ZJH Heartbeat 编成 JSON：运行状况、丢弃数，有内容时附上每站件号、指纹与产线状态
QByteArray HeartbeatMsg::toPayload() const {
    QJsonObject o;  // 20261031 ZJH 要编出的 JSON 对象
    o.insert(QStringLiteral("frames"), static_cast<double>(nFrames));  // 20261031 ZJH 累计帧数
    o.insert(QStringLiteral("queueDropped"), static_cast<double>(nQueueDropped));  // 20261031 ZJH 队列丢帧数
    o.insert(QStringLiteral("fps"), dFps);  // 20261031 ZJH 帧率
    o.insert(QStringLiteral("cameraOnline"), bCameraOnline);                       // 20261031 ZJH 相机是否在线
    o.insert(QStringLiteral("flowVersion"), static_cast<double>(nFlowVersion));    // 20261031 ZJH 整机方案版本
    o.insert(QStringLiteral("triggerCount"), static_cast<double>(nTriggerCount));  // 20261031 ZJH 触发计数
    o.insert(QStringLiteral("uplinkDropped"), static_cast<double>(nUplinkDropped));  // 20261031 ZJH 失联期间丢掉的上报条数
    if (!mapLastPartNo.isEmpty()) {  // 20261031 ZJH 有每站件号才写
        QJsonObject lp;              // 20261031 ZJH 工位名到最后件号
        for (auto it = mapLastPartNo.constBegin(); it != mapLastPartNo.constEnd(); ++it)  // 20261031 ZJH 逐站写入
            lp.insert(it.key(), static_cast<double>(it.value()));
        o.insert(QStringLiteral("lastPartNo"), lp);  // 20261031 ZJH 写入每站件号
    }
    if (!mapFlowVersion.isEmpty()) {                 // 20261031 ZJH 有每站指纹才写
        QJsonObject fv;  // 20261031 ZJH 工位名到方案指纹
        for (auto it = mapFlowVersion.constBegin(); it != mapFlowVersion.constEnd(); ++it)  // 20261031 ZJH 逐站写入
            fv.insert(it.key(), static_cast<double>(it.value()));
        o.insert(QStringLiteral("flowVersions"), fv);  // 20261031 ZJH 写入每站指纹
    }
    // 20261018 ZJH Q13f-T1：产线状态段（只在有时写：老版本主机照规矩忽略多余字段）
    if (bHasLine) {
        QJsonObject ln;                                                      // 20261018 ZJH line 段
        ln.insert(QStringLiteral("code"), nLineCode);                        // 20261018 ZJH 状态码
        ln.insert(QStringLiteral("bits"), static_cast<int>(nLineBits));      // 20261018 ZJH 状态位
        if (!strLineError.isEmpty()) ln.insert(QStringLiteral("error"), strLineError);   // 20261018 ZJH 出错原因（有才写）
        o.insert(QStringLiteral("line"), ln);                                // 20261018 ZJH 挂进心跳
    }
    return dump(o);  // 20261031 ZJH 紧凑格式编成字节
}

// 20261031 ZJH 从载荷解出 Heartbeat，各字段都可缺，写了就必须类型与范围都对
bool HeartbeatMsg::fromPayload(const QByteArray& payload, HeartbeatMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QStringLiteral("输出指针为空"); return false; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
    QJsonObject o;  // 20261031 ZJH 解出的 JSON 对象
    if (!parseObject(payload, &o, pErr)) return false;  // 20261031 ZJH 载荷不是合法 JSON 对象就拒
    HeartbeatMsg m;  // 20261031 ZJH 先在局部解，全部通过才写回
    double d = 0;    // 20261031 ZJH 帧率的中转值
    if (!takeU64(o, "frames", &m.nFrames, pErr, false)) return false;               // 20261029 ZJH 审核 A3-7：[0, 2^53] 的整数才收
    if (!takeU64(o, "queueDropped", &m.nQueueDropped, pErr, false)) return false;   // 20261029 ZJH 审核 A3-7：同上
    if (!takeNumber(o, "fps", &d, pErr, false)) return false;  m.dFps = d;          // 20261031 ZJH 帧率可缺，取到就写进结构
    if (!takeBool(o, "cameraOnline", &m.bCameraOnline, pErr)) return false;         // 20261031 ZJH 相机在线标志
    if (!takeU32(o, "flowVersion", &m.nFlowVersion, pErr, false)) return false;     // 20261029 ZJH 审核 A3-7：32 位范围内的整数才收
    if (!takeU64(o, "triggerCount", &m.nTriggerCount, pErr, false)) return false;   // 20261029 ZJH 审核 A3-7：[0, 2^53] 的整数才收
    if (!takeU64(o, "uplinkDropped", &m.nUplinkDropped, pErr, false)) return false;  // 20261029 ZJH 审核 A3-7：同上
    const QJsonValue vLp = o.value(QStringLiteral("lastPartNo"));                   // 20261031 ZJH 每站件号键
    if (!vLp.isUndefined() && !vLp.isNull()) {  // 20261031 ZJH 写了才解析
        if (!vLp.isObject()) { if (pErr) *pErr = QStringLiteral("字段 lastPartNo 应为对象"); return false; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        const QJsonObject lp = vLp.toObject();  // 20261031 ZJH 每站件号对象
        for (auto it = lp.constBegin(); it != lp.constEnd(); ++it) {  // 20261031 ZJH 逐站解析
            if (!it.value().isDouble()) { if (pErr) *pErr = QStringLiteral("lastPartNo.%1 应为数字").arg(it.key()); return false; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            const double dPart = it.value().toDouble();   // 20261029 ZJH 审核 A3-7：先判 [0, 2^53] 的整数再转
            if (!wholeIn(dPart, 0.0, kExactIntMax, QStringLiteral("lastPartNo.") + it.key(), pErr)) return false;   // 20261029 ZJH 越界 / 不是整数：拒、点名哪一站
            m.mapLastPartNo.insert(it.key(), static_cast<quint64>(dPart));   // 20261029 ZJH 范围内：精确
        }
    }
    const QJsonValue vFv = o.value(QStringLiteral("flowVersions"));          // 20261031 ZJH 每站指纹键
    if (!vFv.isUndefined() && !vFv.isNull()) {  // 20261031 ZJH 写了才解析
        if (!vFv.isObject()) { if (pErr) *pErr = QStringLiteral("字段 flowVersions 应为对象"); return false; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        const QJsonObject fv = vFv.toObject();  // 20261031 ZJH 每站指纹对象
        for (auto it = fv.constBegin(); it != fv.constEnd(); ++it) {  // 20261031 ZJH 逐站解析
            if (!it.value().isDouble()) { if (pErr) *pErr = QStringLiteral("flowVersions.%1 应为数字").arg(it.key()); return false; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            const double dFv = it.value().toDouble();   // 20261029 ZJH 审核 A3-7：先判 32 位范围内的整数再转
            if (!wholeIn(dFv, 0.0, kU32Max, QStringLiteral("flowVersions.") + it.key(), pErr)) return false;   // 20261029 ZJH 越界 / 不是整数：拒、点名哪一站
            m.mapFlowVersion.insert(it.key(), static_cast<quint32>(dFv));   // 20261029 ZJH 范围内：精确
        }
    }
    // 20261018 ZJH Q13f-T1：产线状态段。缺 = 不知道（老版本从机）；写了就要是对象、code / bits 是数、error（可缺）是字符串
    const QJsonValue vLine = o.value(QStringLiteral("line"));
    if (!vLine.isUndefined() && !vLine.isNull()) {  // 20261019 ZJH 写了 line 段才核
        // 20261018 ZJH 不是对象：拒（只进日志，i18n: skip）
        if (!vLine.isObject()) { if (pErr) *pErr = QStringLiteral("字段 line 应为对象"); return false; }   // i18n: skip（只进日志）
        const QJsonObject ln = vLine.toObject();                       // 20261018 ZJH line 段
        const QJsonValue vCode = ln.value(QStringLiteral("code"));     // 20261018 ZJH 状态码
        const QJsonValue vBits = ln.value(QStringLiteral("bits"));     // 20261018 ZJH 状态位
        const QJsonValue vErr = ln.value(QStringLiteral("error"));     // 20261018 ZJH 出错原因（可缺）
        // 20261018 ZJH code / bits 缺或不是数：拒
        if (!vCode.isDouble() || !vBits.isDouble()) { if (pErr) *pErr = QStringLiteral("字段 line.code / line.bits 应为数字"); return false; }   // i18n: skip（只进日志）
        // 20261018 ZJH error 写了却不是字符串：拒
        if (!vErr.isUndefined() && !vErr.isNull() && !vErr.isString()) { if (pErr) *pErr = QStringLiteral("字段 line.error 应为字符串"); return false; }   // i18n: skip（只进日志）
        // 20261019 ZJH Q13f 评审 B-M8：code 要是 int 范围内的整数、bits 要是 0–65535 的整数——原来 toInt 对非整数静默回 0、bits 超 16 位静默截断（文件头：绝不静默退化）
        const double dCode = vCode.toDouble();   // 20261019 ZJH 状态码原值
        const double dBits = vBits.toDouble();   // 20261019 ZJH 状态位原值
        if (dCode != std::floor(dCode) || dCode < -2147483648.0 || dCode > 2147483647.0) { if (pErr) *pErr = QStringLiteral("字段 line.code 应为整数"); return false; }   // i18n: skip（只进日志）
        if (dBits != std::floor(dBits) || dBits < 0.0 || dBits > 65535.0) { if (pErr) *pErr = QStringLiteral("字段 line.bits 应为 0–65535 的整数"); return false; }   // i18n: skip（只进日志）
        m.bHasLine = true;                                             // 20261018 ZJH 知道了
        m.nLineCode = static_cast<int>(dCode);                         // 20261018 ZJH 状态码（上面核过是 int 范围的整数）
        m.nLineBits = static_cast<quint16>(dBits);                     // 20261018 ZJH 状态位（16 位；上面核过范围）
        m.strLineError = vErr.toString();                              // 20261018 ZJH 原因（缺 = 空）
    }
    *pOut = m;  // 20261031 ZJH 全部字段合法，写回输出
    return true;  // 20261031 ZJH 解码成功
}

// 20261031 ZJH Alarm 编成 JSON：级别、模块、文本
QByteArray AlarmMsg::toPayload() const {
    QJsonObject o;  // 20261031 ZJH 要编出的 JSON 对象
    o.insert(QStringLiteral("level"), strLevel);  // 20261031 ZJH 级别
    o.insert(QStringLiteral("module"), strModule);  // 20261031 ZJH 来源模块
    o.insert(QStringLiteral("text"), strText);      // 20261031 ZJH 告警文本
    return dump(o);  // 20261031 ZJH 紧凑格式编成字节
}

// 20261031 ZJH 从载荷解出 Alarm，级别必填，模块与文本可缺
bool AlarmMsg::fromPayload(const QByteArray& payload, AlarmMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }  // 20261031 ZJH 没给输出位置
    QJsonObject o;  // 20261031 ZJH 解出的 JSON 对象
    if (!parseObject(payload, &o, pErr)) return false;  // 20261031 ZJH 载荷不是合法 JSON 对象就拒
    AlarmMsg m;     // 20261031 ZJH 先在局部解，全部通过才写回
    if (!takeString(o, "level", &m.strLevel, pErr, true)) return false;  // 20261031 ZJH 级别必填
    if (!takeString(o, "module", &m.strModule, pErr, false)) return false;  // 20261031 ZJH 模块可缺
    if (!takeString(o, "text", &m.strText, pErr, false)) return false;      // 20261031 ZJH 文本可缺
    *pOut = m;  // 20261031 ZJH 全部字段合法，写回输出
    return true;  // 20261031 ZJH 解码成功
}

// 20261031 ZJH ImageChunk 编成二进制：定长头、站名字节、裸像素
QByteArray ImageChunkMsg::toPayload() const {
    const QByteArray baStation = strStation.toUtf8();  // 20261031 ZJH 站名按 UTF-8 编码
    QByteArray out;  // 20261031 ZJH 输出字节
    out.reserve(kChunkFixedHeader + baStation.size() + bytes.size());  // 20261031 ZJH 一次预留全长
    putU16(&out, static_cast<quint16>(baStation.size()));              // 20261031 ZJH 站名字节数
    putU64(&out, nFrameId);  // 20261031 ZJH 帧号
    putU32(&out, nChunkIndex);  // 20261031 ZJH 片序号
    putU32(&out, nChunkCount);  // 20261031 ZJH 总片数
    putU32(&out, static_cast<quint32>(bytes.size()));  // 20261031 ZJH 像素字节数
    out.append(baStation);      // 20261031 ZJH 站名字节
    out.append(bytes);   // 20260913 ZJH 裸字节，不 base64——那要膨胀三分之一
    return out;          // 20261031 ZJH 返回编好的载荷
}

// 20261031 ZJH 从二进制载荷解出 ImageChunk，头里的两个长度必须与实收字节逐字节对上
bool ImageChunkMsg::fromPayload(const QByteArray& payload, ImageChunkMsg* pOut, QString* pErr) {
    const auto fail = [pErr](const QString& s) { if (pErr) *pErr = s; return false; };  // 20261031 ZJH 写原因并返回 false 的小工具
    if (!pOut) return fail(QCoreApplication::translate("LinkMessage", "输出指针为空"));       // 20261031 ZJH 没给输出位置
    if (payload.size() < kChunkFixedHeader) return fail(QCoreApplication::translate("LinkMessage", "载荷不足以容纳定长头"));  // 20261031 ZJH 连定长头都不够，拒
    const char* p = payload.constData();  // 20261031 ZJH 载荷首地址
    const quint16 nNameLen = getU16(p);   // 20261031 ZJH 站名字节数
    const quint32 nBytes = getU32(p + 18);  // 20261031 ZJH 像素字节数，在第 18 字节处
    // 20260913 ZJH 两个长度都来自线上，**先验再切**：不验的话一个坏字节就能让 mid() 读出一段垃圾。
    // 这里要求**逐字节相等**而不是「够长就行」——多出来的尾巴同样是坏消息的信号，
    // 静默忽略它等于把一个明确的错误变成一次可能的误判
    const qsizetype nWant = kChunkFixedHeader + static_cast<qsizetype>(nNameLen) + static_cast<qsizetype>(nBytes);
    // 20261031 ZJH 头里写的长度与实收不符，报出各段长度
    if (payload.size() != nWant)
        return fail(QCoreApplication::translate("LinkMessage", "分片长度对不上：头里写的是 %1 字节（站名 %2 + 像素 %3），实收 %4")
                        .arg(nWant).arg(nNameLen).arg(nBytes).arg(payload.size()));
    ImageChunkMsg m;  // 20261031 ZJH 先在局部解，全部通过才写回
    m.nFrameId = getU64(p + 2);  // 20261031 ZJH 帧号，第 2 字节起
    m.nChunkIndex = getU32(p + 10);  // 20261031 ZJH 片序号，第 10 字节起
    m.nChunkCount = getU32(p + 14);  // 20261031 ZJH 总片数，第 14 字节起
    m.strStation = QString::fromUtf8(payload.mid(kChunkFixedHeader, nNameLen));  // 20261031 ZJH 站名
    m.bytes = payload.mid(kChunkFixedHeader + nNameLen, static_cast<qsizetype>(nBytes));  // 20261031 ZJH 裸像素
    *pOut = m;                       // 20261031 ZJH 写回输出
    return true;                     // 20261031 ZJH 解码成功
}

// ========================= 时间同步与应答 =========================

QByteArray TimeSyncMsg::toPayload() const {
    // 20261031 ZJH TimeSync 编成 JSON：只带 t1
    QJsonObject o;
    o.insert(QStringLiteral("t1Us"), static_cast<double>(nT1Us));  // 20261031 ZJH 主机发出时刻
    return dump(o);  // 20261031 ZJH 紧凑格式编成字节
}

// 20261031 ZJH 从载荷解出 TimeSync，t1 必填
bool TimeSyncMsg::fromPayload(const QByteArray& payload, TimeSyncMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }  // 20261031 ZJH 没给输出位置
    QJsonObject o;    // 20261031 ZJH 解出的 JSON 对象
    if (!parseObject(payload, &o, pErr)) return false;  // 20261031 ZJH 载荷不是合法 JSON 对象就拒
    qint64 nT1 = 0;   // 20261029 ZJH 审核 A3-7：先取进局部（坏了 *pOut 不动），±2^53 的整数才收
    if (!takeI64(o, "t1Us", &nT1, pErr, true)) return false;  // 20261031 ZJH t1 必填
    pOut->nT1Us = nT1;   // 20261029 ZJH 取到了才写出
    return true;         // 20261031 ZJH 解码成功
}

// 20261031 ZJH TimeSyncAck 编成 JSON：t1、t2、t3
QByteArray TimeSyncAckMsg::toPayload() const {
    QJsonObject o;  // 20261031 ZJH 要编出的 JSON 对象
    o.insert(QStringLiteral("t1Us"), static_cast<double>(nT1Us));  // 20261031 ZJH 原样带回的 t1
    o.insert(QStringLiteral("t2Us"), static_cast<double>(nT2Us));  // 20261031 ZJH 从机收到时刻
    o.insert(QStringLiteral("t3Us"), static_cast<double>(nT3Us));  // 20261031 ZJH 从机回包时刻
    return dump(o);  // 20261031 ZJH 紧凑格式编成字节
}

// 20261031 ZJH 从载荷解出 TimeSyncAck，三个时刻都必填
bool TimeSyncAckMsg::fromPayload(const QByteArray& payload, TimeSyncAckMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QStringLiteral("输出指针为空"); return false; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
    QJsonObject o;  // 20261031 ZJH 解出的 JSON 对象
    if (!parseObject(payload, &o, pErr)) return false;  // 20261031 ZJH 载荷不是合法 JSON 对象就拒
    TimeSyncAckMsg m;  // 20261031 ZJH 先在局部解，全部通过才写回
    // 20261029 ZJH 审核 A3-7：三个时刻都是 ±2^53 的整数才收（对时里从机钟慢时 t2 / t3 可以是负数）
    if (!takeI64(o, "t1Us", &m.nT1Us, pErr, true)) return false;
    if (!takeI64(o, "t2Us", &m.nT2Us, pErr, true)) return false;  // 20261031 ZJH t2 必填
    if (!takeI64(o, "t3Us", &m.nT3Us, pErr, true)) return false;  // 20261031 ZJH t3 必填
    *pOut = m;  // 20261031 ZJH 全部字段合法，写回输出
    return true;  // 20261031 ZJH 解码成功
}

// 20261031 ZJH Ack 编成 JSON：应答序号、成败、原因
QByteArray AckMsg::toPayload() const {
    QJsonObject o;  // 20261031 ZJH 要编出的 JSON 对象
    o.insert(QStringLiteral("ackSeq"), static_cast<double>(nAckSeq));  // 20261031 ZJH 被应答那一帧的序号
    o.insert(QStringLiteral("ok"), bOk);  // 20261031 ZJH 成败
    o.insert(QStringLiteral("error"), strError);                       // 20261031 ZJH 不成时的原因
    return dump(o);                       // 20261031 ZJH 紧凑格式编成字节
}

// 20261031 ZJH 从载荷解出 Ack，序号必填，成败与原因可缺
bool AckMsg::fromPayload(const QByteArray& payload, AckMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }  // 20261031 ZJH 没给输出位置
    QJsonObject o;  // 20261031 ZJH 解出的 JSON 对象
    if (!parseObject(payload, &o, pErr)) return false;                 // 20261031 ZJH 载荷不是合法 JSON 对象就拒
    AckMsg m;       // 20261031 ZJH 先在局部解，全部通过才写回
    if (!takeU32(o, "ackSeq", &m.nAckSeq, pErr, true)) return false;   // 20261029 ZJH 审核 A3-7：32 位范围内的整数才收（错号会让 Stop 的应答判断失真）
    if (!takeBool(o, "ok", &m.bOk, pErr)) return false;                // 20261031 ZJH 成败，缺键为不成
    if (!takeString(o, "error", &m.strError, pErr, false)) return false;  // 20261031 ZJH 原因可缺
    *pOut = m;  // 20261031 ZJH 全部字段合法，写回输出
    return true;  // 20261031 ZJH 解码成功
}

}
