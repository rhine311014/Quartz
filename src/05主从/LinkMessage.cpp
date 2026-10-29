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
    const auto fail = [pErr](const QString& s) { if (pErr) *pErr = s; return false; };
    if (payload.isEmpty()) return fail(QCoreApplication::translate("LinkMessage", "载荷为空"));
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(payload, &err);
    if (err.error != QJsonParseError::NoError)
        return fail(QCoreApplication::translate("LinkMessage", "JSON 解析失败（偏移 %1）：%2").arg(err.offset).arg(err.errorString()));
    if (!doc.isObject()) return fail(QCoreApplication::translate("LinkMessage", "JSON 顶层不是对象"));
    *pOut = doc.object();
    return true;
}

QByteArray dump(const QJsonObject& o) {
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

// 20260913 ZJH 取字段一律**显式验类型**，不靠 Qt 的静默退化（toInt 对字符串返回 0、
// toString 对数字返回空）。bRequired 为真时缺字段也算错
bool takeString(const QJsonObject& o, const char* szKey, QString* pOut, QString* pErr, bool bRequired) {
    const QJsonValue v = o.value(QLatin1String(szKey));
    if (v.isUndefined() || v.isNull()) {
        if (!bRequired) return true;
        if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "缺少字段 %1").arg(QLatin1String(szKey));
        return false;
    }
    if (!v.isString()) {
        if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "字段 %1 应为字符串").arg(QLatin1String(szKey));
        return false;
    }
    *pOut = v.toString();
    return true;
}

bool takeNumber(const QJsonObject& o, const char* szKey, double* pOut, QString* pErr, bool bRequired) {
    const QJsonValue v = o.value(QLatin1String(szKey));
    if (v.isUndefined() || v.isNull()) {
        if (!bRequired) return true;
        if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "缺少字段 %1").arg(QLatin1String(szKey));
        return false;
    }
    if (!v.isDouble()) {
        if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "字段 %1 应为数字").arg(QLatin1String(szKey));
        return false;
    }
    *pOut = v.toDouble();
    return true;
}

bool takeBool(const QJsonObject& o, const char* szKey, bool* pOut, QString* pErr) {
    const QJsonValue v = o.value(QLatin1String(szKey));
    if (v.isUndefined() || v.isNull()) return true;   // 布尔缺省即 false，不算错
    if (!v.isBool()) {
        if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "字段 %1 应为布尔").arg(QLatin1String(szKey));
        return false;
    }
    *pOut = v.toBool();
    return true;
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
bool takeU32(const QJsonObject& o, const char* szKey, quint32* pOut, QString* pErr, bool bRequired) {
    return takeWhole(o, szKey, 0.0, kU32Max, pOut, pErr, bRequired);        // 20261029 ZJH [0, 2^32−1]
}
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

void putU16(QByteArray* p, quint16 v) { p->append(char((v >> 8) & 0xFF)); p->append(char(v & 0xFF)); }
void putU32(QByteArray* p, quint32 v) {
    for (int i = 3; i >= 0; --i) p->append(char((v >> (i * 8)) & 0xFF));
}
void putU64(QByteArray* p, quint64 v) {
    for (int i = 7; i >= 0; --i) p->append(char((v >> (i * 8)) & 0xFF));
}
quint16 getU16(const char* p) { return quint16((quint8(p[0]) << 8) | quint8(p[1])); }
quint32 getU32(const char* p) {
    quint32 v = 0;
    for (int i = 0; i < 4; ++i) v = (v << 8) | quint8(p[i]);
    return v;
}
quint64 getU64(const char* p) {
    quint64 v = 0;
    for (int i = 0; i < 8; ++i) v = (v << 8) | quint8(p[i]);
    return v;
}

}

// ========================= 握手 =========================

QByteArray HelloMsg::toPayload() const {
    QJsonObject o;
    o.insert(QStringLiteral("protocol"), static_cast<int>(nProtocolVersion));
    o.insert(QStringLiteral("software"), strSoftwareVersion);
    o.insert(QStringLiteral("halcon"), strHalconVersion);
    o.insert(QStringLiteral("password"), strPassword);
    return dump(o);
}

bool HelloMsg::fromPayload(const QByteArray& payload, HelloMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }
    QJsonObject o;
    if (!parseObject(payload, &o, pErr)) return false;
    HelloMsg m;
    if (!takeWhole(o, "protocol", 0.0, 65535.0, &m.nProtocolVersion, pErr, true)) return false;   // 20261029 ZJH 审核 A3-7：16 位范围内的整数才收
    if (!takeString(o, "software", &m.strSoftwareVersion, pErr, true)) return false;
    if (!takeString(o, "halcon", &m.strHalconVersion, pErr, true)) return false;
    if (!takeString(o, "password", &m.strPassword, pErr, false)) return false;
    *pOut = m;
    return true;
}

QByteArray HelloAckMsg::toPayload() const {
    QJsonObject o;
    o.insert(QStringLiteral("protocol"), static_cast<int>(nProtocolVersion));
    o.insert(QStringLiteral("software"), strSoftwareVersion);
    o.insert(QStringLiteral("halcon"), strHalconVersion);
    QJsonArray arr;
    for (const QString& s : lstTools) arr.append(s);
    o.insert(QStringLiteral("tools"), arr);
    if (!mapToolSpecs.isEmpty()) {
        QJsonObject specs;
        for (auto it = mapToolSpecs.constBegin(); it != mapToolSpecs.constEnd(); ++it) {
            QJsonObject one;
            for (auto jt = it.value().constBegin(); jt != it.value().constEnd(); ++jt) one.insert(jt.key(), jt.value());
            specs.insert(it.key(), one);
        }
        o.insert(QStringLiteral("toolSpecs"), specs);
    }
    return dump(o);
}

bool HelloAckMsg::fromPayload(const QByteArray& payload, HelloAckMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }
    QJsonObject o;
    if (!parseObject(payload, &o, pErr)) return false;
    HelloAckMsg m;
    if (!takeWhole(o, "protocol", 0.0, 65535.0, &m.nProtocolVersion, pErr, true)) return false;   // 20261029 ZJH 审核 A3-7：16 位范围内的整数才收
    if (!takeString(o, "software", &m.strSoftwareVersion, pErr, true)) return false;
    if (!takeString(o, "halcon", &m.strHalconVersion, pErr, true)) return false;
    const QJsonValue vTools = o.value(QStringLiteral("tools"));
    if (!vTools.isUndefined() && !vTools.isNull()) {
        if (!vTools.isArray()) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "字段 tools 应为数组"); return false; }
        for (const QJsonValue& v : vTools.toArray()) if (v.isString()) m.lstTools << v.toString();
    }
    // 20260914 ZJH HC11：可选。缺键 ⇒ 空表 ⇒ 主机不比（老版本从机）。
    // 一个算子零个参数也要占一格空对象——「有这个算子但没参数」与「没这个算子」是两回事
    const QJsonValue vSpecs = o.value(QStringLiteral("toolSpecs"));
    if (!vSpecs.isUndefined() && !vSpecs.isNull()) {
        if (!vSpecs.isObject()) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "字段 toolSpecs 应为对象"); return false; }
        const QJsonObject specs = vSpecs.toObject();
        for (auto it = specs.constBegin(); it != specs.constEnd(); ++it) {
            if (!it.value().isObject()) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "toolSpecs.%1 应为对象").arg(it.key()); return false; }
            QMap<QString, QString> one;
            const QJsonObject oo = it.value().toObject();
            for (auto jt = oo.constBegin(); jt != oo.constEnd(); ++jt) {
                if (!jt.value().isString()) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "toolSpecs.%1.%2 应为字符串").arg(it.key(), jt.key()); return false; }
                one.insert(jt.key(), jt.value().toString());
            }
            m.mapToolSpecs.insert(it.key(), one);
        }
    }
    *pOut = m;
    return true;
}

bool handshakeCompatible(const HelloMsg& local, const HelloAckMsg& remote, QString* pWhy) {
    const auto no = [pWhy](const QString& s) { if (pWhy) *pWhy = s; return false; };
    if (pWhy) pWhy->clear();
    if (local.nProtocolVersion != remote.nProtocolVersion)
        return no(QCoreApplication::translate("LinkMessage", "协议版本不一致：本机 %1，对端 %2")
                      .arg(local.nProtocolVersion).arg(remote.nProtocolVersion));
    if (local.strSoftwareVersion != remote.strSoftwareVersion)
        return no(QCoreApplication::translate("LinkMessage", "软件版本不一致：本机 %1，对端 %2")
                      .arg(local.strSoftwareVersion, remote.strSoftwareVersion));
    if (local.strHalconVersion != remote.strHalconVersion)
        return no(QCoreApplication::translate("LinkMessage", "HALCON 版本不一致：本机 %1，对端 %2（同一张图可能算出不同的数）")
                      .arg(local.strHalconVersion, remote.strHalconVersion));
    return true;
}

bool passwordAccepted(const QString& strLocal, const QString& strRemote, QString* pWhy) {
    if (pWhy) pWhy->clear();
    if (strLocal.isEmpty() && strRemote.isEmpty()) return true;   // 两端都没配：放行
    if (strLocal == strRemote) return true;
    // 20260913 ZJH **绝不把口令写进报文**——日志会被拷来拷去、截图发到群里。
    // 只说「对不上」以及两端各自「配没配」，那已经足够定位漏配这种最常见的原因
    if (pWhy) {
        *pWhy = QCoreApplication::translate("LinkMessage", "握手口令不匹配（本机%1，对端%2）")
                    .arg(strLocal.isEmpty() ? QCoreApplication::translate("LinkMessage", "未配置") : QCoreApplication::translate("LinkMessage", "已配置"),
                         strRemote.isEmpty() ? QCoreApplication::translate("LinkMessage", "未配置") : QCoreApplication::translate("LinkMessage", "已配置"));
    }
    return false;
}

QStringList missingTools(const QStringList& lstRequired, const QStringList& lstAvailable) {
    const QSet<QString> setHave(lstAvailable.begin(), lstAvailable.end());
    QSet<QString> setSeen;
    QStringList lstOut;
    for (const QString& s : lstRequired) {
        if (setHave.contains(s) || setSeen.contains(s)) continue;
        setSeen.insert(s);
        lstOut << s;   // 去重且保持首次出现的顺序
    }
    return lstOut;
}

// 20260913 ZJH 借 Qt 的 JSON 编解码器：包成单元素数组 → 转成字节 → 剥掉两端方括号。
// 手写转义表是经典出错点，而带引号、反斜杠、中文的参数值现场都会出现
QString encodeParamValue(const QVariant& value) {
    QJsonArray arr;
    arr.append(QJsonValue::fromVariant(value));
    const QByteArray bytes = QJsonDocument(arr).toJson(QJsonDocument::Compact).trimmed();
    if (bytes.size() < 2 || bytes.front() != '[' || bytes.back() != ']') return QString();
    return QString::fromUtf8(bytes.mid(1, bytes.size() - 2));
}

bool decodeParamValue(const QString& strValueJson, QVariant* pOut, QString* pErr) {
    const auto fail = [pErr](const QString& s) { if (pErr) *pErr = s; return false; };
    if (!pOut) return fail(QCoreApplication::translate("LinkMessage", "输出指针为空"));
    if (strValueJson.isEmpty()) return fail(QCoreApplication::translate("LinkMessage", "参数值为空"));
    // 20260913 ZJH 反向也借 Qt：包回数组再解。顺带把「顶层裸标量各家解析器支持不一」这件事绕开了
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson("[" + strValueJson.toUtf8() + "]", &err);
    if (err.error != QJsonParseError::NoError)
        return fail(QCoreApplication::translate("LinkMessage", "参数值不是合法 JSON（偏移 %1）：%2").arg(err.offset).arg(err.errorString()));
    const QJsonArray arr = doc.array();
    if (arr.size() != 1) return fail(QCoreApplication::translate("LinkMessage", "参数值应当只有一个"));
    const QJsonValue v = arr.at(0);
    // 20260913 ZJH null 不是「没配」而是**配错了**：参数没有「空」这种取值，
    // 放过去的话算子会拿到一个默认构造的 QVariant，行为等同于那个类型的零值
    if (v.isNull() || v.isUndefined()) return fail(QCoreApplication::translate("LinkMessage", "参数值为 null"));
    *pOut = v.toVariant();
    return true;
}

// ========================= 主 → 从 =========================

QByteArray PushFlowMsg::toPayload() const {
    QJsonObject o;
    o.insert(QStringLiteral("station"), strStation);
    o.insert(QStringLiteral("flow"), QString::fromUtf8(flowJson));
    o.insert(QStringLiteral("flowVersion"), static_cast<double>(nFlowVersion));
    return dump(o);
}

bool PushFlowMsg::fromPayload(const QByteArray& payload, PushFlowMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }
    QJsonObject o;
    if (!parseObject(payload, &o, pErr)) return false;
    PushFlowMsg m;
    if (!takeString(o, "station", &m.strStation, pErr, true)) return false;
    QString strFlow;
    if (!takeString(o, "flow", &strFlow, pErr, true)) return false;
    m.flowJson = strFlow.toUtf8();
    if (!takeU32(o, "flowVersion", &m.nFlowVersion, pErr, false)) return false;   // 20261029 ZJH 审核 A3-7：32 位范围内的整数才收（缺 = 0）
    *pOut = m;
    return true;
}

QByteArray SetParamMsg::toPayload() const {
    QJsonObject o;
    o.insert(QStringLiteral("station"), strStation);
    o.insert(QStringLiteral("node"), strNode);
    o.insert(QStringLiteral("key"), strKey);
    o.insert(QStringLiteral("value"), strValueJson);
    return dump(o);
}

bool SetParamMsg::fromPayload(const QByteArray& payload, SetParamMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }
    QJsonObject o;
    if (!parseObject(payload, &o, pErr)) return false;
    SetParamMsg m;
    if (!takeString(o, "station", &m.strStation, pErr, true)) return false;
    if (!takeString(o, "node", &m.strNode, pErr, true)) return false;
    if (!takeString(o, "key", &m.strKey, pErr, true)) return false;
    if (!takeString(o, "value", &m.strValueJson, pErr, true)) return false;
    *pOut = m;
    return true;
}

QByteArray TriggerMsg::toPayload() const {
    QJsonObject o;
    o.insert(QStringLiteral("station"), strStation);
    o.insert(QStringLiteral("partNo"), static_cast<double>(nPartNo));
    o.insert(QStringLiteral("masterTsUs"), static_cast<double>(nMasterTsUs));
    return dump(o);
}

bool TriggerMsg::fromPayload(const QByteArray& payload, TriggerMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }
    QJsonObject o;
    if (!parseObject(payload, &o, pErr)) return false;
    TriggerMsg m;
    if (!takeString(o, "station", &m.strStation, pErr, true)) return false;
    if (!takeU64(o, "partNo", &m.nPartNo, pErr, false)) return false;          // 20261029 ZJH 审核 A3-7：[0, 2^53] 的整数才收（负的不再静默变 0）
    if (!takeI64(o, "masterTsUs", &m.nMasterTsUs, pErr, false)) return false;  // 20261029 ZJH 审核 A3-7：±2^53 的整数才收
    *pOut = m;
    return true;
}

QByteArray ControlMsg::toPayload() const {
    QJsonObject o;
    o.insert(QStringLiteral("action"), strAction);
    o.insert(QStringLiteral("arg"), strArg);
    return dump(o);
}

bool ControlMsg::fromPayload(const QByteArray& payload, ControlMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }
    QJsonObject o;
    if (!parseObject(payload, &o, pErr)) return false;
    ControlMsg m;
    if (!takeString(o, "action", &m.strAction, pErr, true)) return false;
    if (!takeString(o, "arg", &m.strArg, pErr, false)) return false;
    *pOut = m;
    return true;
}

QByteArray PartBaseMsg::toPayload() const {
    QJsonObject o;
    o.insert(QStringLiteral("station"), strStation);
    o.insert(QStringLiteral("nextPartNo"), static_cast<double>(nNextPartNo));
    return dump(o);
}

bool PartBaseMsg::fromPayload(const QByteArray& payload, PartBaseMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }
    QJsonObject o;
    if (!parseObject(payload, &o, pErr)) return false;
    PartBaseMsg m;
    if (!takeString(o, "station", &m.strStation, pErr, true)) return false;
    // 20260914 ZJH nextPartNo 是**必填**：缺了它就成了「撤销对齐」，而那与「主机想对齐
    // 但漏写了一个键」在线上长得一模一样。对齐这件事不该有默认值
    if (!takeU64(o, "nextPartNo", &m.nNextPartNo, pErr, true)) return false;   // 20261029 ZJH 审核 A3-7：[0, 2^53] 的整数才收
    *pOut = m;
    return true;
}

QByteArray RequestImageMsg::toPayload() const {
    QJsonObject o;
    o.insert(QStringLiteral("station"), strStation);
    o.insert(QStringLiteral("frameId"), static_cast<double>(nFrameId));
    o.insert(QStringLiteral("quality"), nQuality);
    return dump(o);
}

bool RequestImageMsg::fromPayload(const QByteArray& payload, RequestImageMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }
    QJsonObject o;
    if (!parseObject(payload, &o, pErr)) return false;
    RequestImageMsg m;
    if (!takeString(o, "station", &m.strStation, pErr, true)) return false;
    if (!takeU64(o, "frameId", &m.nFrameId, pErr, false)) return false;   // 20261029 ZJH 审核 A3-7：[0, 2^53] 的整数才收
    m.nQuality = 80;                                                       // 20261029 ZJH 缺键时的缺省（同原来）
    if (!takeWhole(o, "quality", -2147483648.0, 2147483647.0, &m.nQuality, pErr, false)) return false;   // 20261029 ZJH 审核 A3-7：int 范围内的整数才收
    *pOut = m;
    return true;
}

// ========================= 从 → 主 =========================

QByteArray RunRecordMsg::toPayload() const {
    QJsonObject o;
    o.insert(QStringLiteral("station"), strStation);
    o.insert(QStringLiteral("partNo"), static_cast<double>(nPartNo));
    o.insert(QStringLiteral("runSeq"), static_cast<double>(nRunSeq));
    o.insert(QStringLiteral("ok"), bOk);
    o.insert(QStringLiteral("totalUs"), static_cast<double>(nTotalUs));
    o.insert(QStringLiteral("doneTsUs"), static_cast<double>(nDoneTsUs));
    o.insert(QStringLiteral("hasFrame"), bHasFrame);
    o.insert(QStringLiteral("flowVersion"), static_cast<double>(nFlowVersion));
    return dump(o);
}

bool RunRecordMsg::fromPayload(const QByteArray& payload, RunRecordMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QStringLiteral("输出指针为空"); return false; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
    QJsonObject o;
    if (!parseObject(payload, &o, pErr)) return false;
    RunRecordMsg m;
    if (!takeString(o, "station", &m.strStation, pErr, true)) return false;
    if (!takeU64(o, "partNo", &m.nPartNo, pErr, false)) return false;   // 20261029 ZJH 审核 A3-7：[0, 2^53] 的整数才收
    if (!takeU64(o, "runSeq", &m.nRunSeq, pErr, false)) return false;   // 20261029 ZJH 审核 A3-7：同上
    if (!takeBool(o, "ok", &m.bOk, pErr)) return false;
    if (!takeI64(o, "totalUs", &m.nTotalUs, pErr, false)) return false;     // 20261029 ZJH 审核 A3-7：±2^53 的整数才收
    if (!takeI64(o, "doneTsUs", &m.nDoneTsUs, pErr, false)) return false;   // 20261029 ZJH 审核 A3-7：同上（从机单调时钟）
    // 20260913 ZJH 缺这个键时 m.bHasFrame 保持结构体缺省的 true（takeBool 缺字段不改写）——
    // 老版本发来的报文没有它，而那些绝大多数是正常记录，见 LinkMessage.h 的字段注释
    if (!takeBool(o, "hasFrame", &m.bHasFrame, pErr)) return false;
    // 20260914 ZJH HC10：可选。缺键时保持 0（= 未知），主机对 0 不判——老版本从机的记录照收
    if (!takeU32(o, "flowVersion", &m.nFlowVersion, pErr, false)) return false;   // 20261029 ZJH 审核 A3-7：32 位范围内的整数才收
    *pOut = m;
    return true;
}

QByteArray HeartbeatMsg::toPayload() const {
    QJsonObject o;
    o.insert(QStringLiteral("frames"), static_cast<double>(nFrames));
    o.insert(QStringLiteral("queueDropped"), static_cast<double>(nQueueDropped));
    o.insert(QStringLiteral("fps"), dFps);
    o.insert(QStringLiteral("cameraOnline"), bCameraOnline);
    o.insert(QStringLiteral("flowVersion"), static_cast<double>(nFlowVersion));
    o.insert(QStringLiteral("triggerCount"), static_cast<double>(nTriggerCount));
    o.insert(QStringLiteral("uplinkDropped"), static_cast<double>(nUplinkDropped));
    if (!mapLastPartNo.isEmpty()) {
        QJsonObject lp;
        for (auto it = mapLastPartNo.constBegin(); it != mapLastPartNo.constEnd(); ++it)
            lp.insert(it.key(), static_cast<double>(it.value()));
        o.insert(QStringLiteral("lastPartNo"), lp);
    }
    if (!mapFlowVersion.isEmpty()) {
        QJsonObject fv;
        for (auto it = mapFlowVersion.constBegin(); it != mapFlowVersion.constEnd(); ++it)
            fv.insert(it.key(), static_cast<double>(it.value()));
        o.insert(QStringLiteral("flowVersions"), fv);
    }
    // 20261018 ZJH Q13f-T1：产线状态段（只在有时写：老版本主机照规矩忽略多余字段）
    if (bHasLine) {
        QJsonObject ln;                                                      // 20261018 ZJH line 段
        ln.insert(QStringLiteral("code"), nLineCode);                        // 20261018 ZJH 状态码
        ln.insert(QStringLiteral("bits"), static_cast<int>(nLineBits));      // 20261018 ZJH 状态位
        if (!strLineError.isEmpty()) ln.insert(QStringLiteral("error"), strLineError);   // 20261018 ZJH 出错原因（有才写）
        o.insert(QStringLiteral("line"), ln);                                // 20261018 ZJH 挂进心跳
    }
    return dump(o);
}

bool HeartbeatMsg::fromPayload(const QByteArray& payload, HeartbeatMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QStringLiteral("输出指针为空"); return false; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
    QJsonObject o;
    if (!parseObject(payload, &o, pErr)) return false;
    HeartbeatMsg m;
    double d = 0;
    if (!takeU64(o, "frames", &m.nFrames, pErr, false)) return false;               // 20261029 ZJH 审核 A3-7：[0, 2^53] 的整数才收
    if (!takeU64(o, "queueDropped", &m.nQueueDropped, pErr, false)) return false;   // 20261029 ZJH 审核 A3-7：同上
    if (!takeNumber(o, "fps", &d, pErr, false)) return false;  m.dFps = d;
    if (!takeBool(o, "cameraOnline", &m.bCameraOnline, pErr)) return false;
    if (!takeU32(o, "flowVersion", &m.nFlowVersion, pErr, false)) return false;     // 20261029 ZJH 审核 A3-7：32 位范围内的整数才收
    if (!takeU64(o, "triggerCount", &m.nTriggerCount, pErr, false)) return false;   // 20261029 ZJH 审核 A3-7：[0, 2^53] 的整数才收
    if (!takeU64(o, "uplinkDropped", &m.nUplinkDropped, pErr, false)) return false; // 20261029 ZJH 审核 A3-7：同上
    const QJsonValue vLp = o.value(QStringLiteral("lastPartNo"));
    if (!vLp.isUndefined() && !vLp.isNull()) {
        if (!vLp.isObject()) { if (pErr) *pErr = QStringLiteral("字段 lastPartNo 应为对象"); return false; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        const QJsonObject lp = vLp.toObject();
        for (auto it = lp.constBegin(); it != lp.constEnd(); ++it) {
            if (!it.value().isDouble()) { if (pErr) *pErr = QStringLiteral("lastPartNo.%1 应为数字").arg(it.key()); return false; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            const double dPart = it.value().toDouble();   // 20261029 ZJH 审核 A3-7：先判 [0, 2^53] 的整数再转
            if (!wholeIn(dPart, 0.0, kExactIntMax, QStringLiteral("lastPartNo.") + it.key(), pErr)) return false;   // 20261029 ZJH 越界 / 不是整数：拒、点名哪一站
            m.mapLastPartNo.insert(it.key(), static_cast<quint64>(dPart));   // 20261029 ZJH 范围内：精确
        }
    }
    const QJsonValue vFv = o.value(QStringLiteral("flowVersions"));
    if (!vFv.isUndefined() && !vFv.isNull()) {
        if (!vFv.isObject()) { if (pErr) *pErr = QStringLiteral("字段 flowVersions 应为对象"); return false; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        const QJsonObject fv = vFv.toObject();
        for (auto it = fv.constBegin(); it != fv.constEnd(); ++it) {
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
    *pOut = m;
    return true;
}

QByteArray AlarmMsg::toPayload() const {
    QJsonObject o;
    o.insert(QStringLiteral("level"), strLevel);
    o.insert(QStringLiteral("module"), strModule);
    o.insert(QStringLiteral("text"), strText);
    return dump(o);
}

bool AlarmMsg::fromPayload(const QByteArray& payload, AlarmMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }
    QJsonObject o;
    if (!parseObject(payload, &o, pErr)) return false;
    AlarmMsg m;
    if (!takeString(o, "level", &m.strLevel, pErr, true)) return false;
    if (!takeString(o, "module", &m.strModule, pErr, false)) return false;
    if (!takeString(o, "text", &m.strText, pErr, false)) return false;
    *pOut = m;
    return true;
}

QByteArray ImageChunkMsg::toPayload() const {
    const QByteArray baStation = strStation.toUtf8();
    QByteArray out;
    out.reserve(kChunkFixedHeader + baStation.size() + bytes.size());
    putU16(&out, static_cast<quint16>(baStation.size()));
    putU64(&out, nFrameId);
    putU32(&out, nChunkIndex);
    putU32(&out, nChunkCount);
    putU32(&out, static_cast<quint32>(bytes.size()));
    out.append(baStation);
    out.append(bytes);   // 20260913 ZJH 裸字节，不 base64——那要膨胀三分之一
    return out;
}

bool ImageChunkMsg::fromPayload(const QByteArray& payload, ImageChunkMsg* pOut, QString* pErr) {
    const auto fail = [pErr](const QString& s) { if (pErr) *pErr = s; return false; };
    if (!pOut) return fail(QCoreApplication::translate("LinkMessage", "输出指针为空"));
    if (payload.size() < kChunkFixedHeader) return fail(QCoreApplication::translate("LinkMessage", "载荷不足以容纳定长头"));
    const char* p = payload.constData();
    const quint16 nNameLen = getU16(p);
    const quint32 nBytes = getU32(p + 18);
    // 20260913 ZJH 两个长度都来自线上，**先验再切**：不验的话一个坏字节就能让 mid() 读出一段垃圾。
    // 这里要求**逐字节相等**而不是「够长就行」——多出来的尾巴同样是坏消息的信号，
    // 静默忽略它等于把一个明确的错误变成一次可能的误判
    const qsizetype nWant = kChunkFixedHeader + static_cast<qsizetype>(nNameLen) + static_cast<qsizetype>(nBytes);
    if (payload.size() != nWant)
        return fail(QCoreApplication::translate("LinkMessage", "分片长度对不上：头里写的是 %1 字节（站名 %2 + 像素 %3），实收 %4")
                        .arg(nWant).arg(nNameLen).arg(nBytes).arg(payload.size()));
    ImageChunkMsg m;
    m.nFrameId = getU64(p + 2);
    m.nChunkIndex = getU32(p + 10);
    m.nChunkCount = getU32(p + 14);
    m.strStation = QString::fromUtf8(payload.mid(kChunkFixedHeader, nNameLen));
    m.bytes = payload.mid(kChunkFixedHeader + nNameLen, static_cast<qsizetype>(nBytes));
    *pOut = m;
    return true;
}

// ========================= 时间同步与应答 =========================

QByteArray TimeSyncMsg::toPayload() const {
    QJsonObject o;
    o.insert(QStringLiteral("t1Us"), static_cast<double>(nT1Us));
    return dump(o);
}

bool TimeSyncMsg::fromPayload(const QByteArray& payload, TimeSyncMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }
    QJsonObject o;
    if (!parseObject(payload, &o, pErr)) return false;
    qint64 nT1 = 0;   // 20261029 ZJH 审核 A3-7：先取进局部（坏了 *pOut 不动），±2^53 的整数才收
    if (!takeI64(o, "t1Us", &nT1, pErr, true)) return false;
    pOut->nT1Us = nT1;   // 20261029 ZJH 取到了才写出
    return true;
}

QByteArray TimeSyncAckMsg::toPayload() const {
    QJsonObject o;
    o.insert(QStringLiteral("t1Us"), static_cast<double>(nT1Us));
    o.insert(QStringLiteral("t2Us"), static_cast<double>(nT2Us));
    o.insert(QStringLiteral("t3Us"), static_cast<double>(nT3Us));
    return dump(o);
}

bool TimeSyncAckMsg::fromPayload(const QByteArray& payload, TimeSyncAckMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QStringLiteral("输出指针为空"); return false; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
    QJsonObject o;
    if (!parseObject(payload, &o, pErr)) return false;
    TimeSyncAckMsg m;
    // 20261029 ZJH 审核 A3-7：三个时刻都是 ±2^53 的整数才收（对时里从机钟慢时 t2 / t3 可以是负数）
    if (!takeI64(o, "t1Us", &m.nT1Us, pErr, true)) return false;
    if (!takeI64(o, "t2Us", &m.nT2Us, pErr, true)) return false;
    if (!takeI64(o, "t3Us", &m.nT3Us, pErr, true)) return false;
    *pOut = m;
    return true;
}

QByteArray AckMsg::toPayload() const {
    QJsonObject o;
    o.insert(QStringLiteral("ackSeq"), static_cast<double>(nAckSeq));
    o.insert(QStringLiteral("ok"), bOk);
    o.insert(QStringLiteral("error"), strError);
    return dump(o);
}

bool AckMsg::fromPayload(const QByteArray& payload, AckMsg* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("LinkMessage", "输出指针为空"); return false; }
    QJsonObject o;
    if (!parseObject(payload, &o, pErr)) return false;
    AckMsg m;
    if (!takeU32(o, "ackSeq", &m.nAckSeq, pErr, true)) return false;   // 20261029 ZJH 审核 A3-7：32 位范围内的整数才收（错号会让 Stop 的应答判断失真）
    if (!takeBool(o, "ok", &m.bOk, pErr)) return false;
    if (!takeString(o, "error", &m.strError, pErr, false)) return false;
    *pOut = m;
    return true;
}

}
