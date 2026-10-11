#include "LinkConfig.h"
#include "LinkFrame.h"   // 20260914 ZJH HC10：crc32Of，流程指纹复用帧格式那一份实现
#include <QMap>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSet>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::link {

namespace {

// 20260914 ZJH 取一个正整数配置项。缺就用缺省、类型不对或非正就报错——
// 「心跳周期 0」「缓冲 -1」这种值静默放过去的话，故障要到现场才显形
// 20260914 ZJH szKey 直接进报文，所以调用方传的是**相对键名**；报文里统一写成 link.<键>。
// 件号源那几个键也走这里，报出来是 link.pollMs 而不是 link.partSource.pollMs——
// 略有出入但仍然唯一，不值得为它再开一个带前缀的重载
bool takeIntPositive(const QJsonObject& o, const char* szKey, int* pOut, QString* pErr) {
    const QJsonValue v = o.value(QLatin1String(szKey));
    if (v.isUndefined() || v.isNull()) return true;
    if (!v.isDouble()) { if (pErr) *pErr = QCoreApplication::translate("LinkConfig", "link.%1 应为数字").arg(QLatin1String(szKey)); return false; }
    const int n = v.toInt();
    if (n <= 0) { if (pErr) *pErr = QCoreApplication::translate("LinkConfig", "link.%1 必须为正数，当前 %2").arg(QLatin1String(szKey)).arg(n); return false; }
    *pOut = n;
    return true;
}

// 20260914 ZJH strWhere 收 QString 而不是 const char*：调用方传进来的是**从机名**，
// 而从机名会是中文。走 QLatin1String 的话每个字节被当成一个 Latin-1 字符，
// 报出来的是一串乱码——现场照着那句话根本找不到是哪一台。用例里钉住了这一条
bool takePort(const QJsonValue& v, const QString& strWhere, quint16* pOut, QString* pErr) {
    if (v.isUndefined() || v.isNull()) return true;          // 用缺省 7300
    if (!v.isDouble()) { if (pErr) *pErr = QCoreApplication::translate("LinkConfig", "%1 的端口应为数字").arg(strWhere); return false; }
    const int n = v.toInt();
    if (n < 1 || n > 65535) { if (pErr) *pErr = QCoreApplication::translate("LinkConfig", "%1 的端口越界：%2（应在 1..65535）").arg(strWhere).arg(n); return false; }
    *pOut = static_cast<quint16>(n);
    return true;
}

}

const char* linkRoleName(LinkRole role) {
    switch (role) {
        case LinkRole::Master: return "master";
        case LinkRole::Slave:  return "slave";
        case LinkRole::Standalone: break;
    }
    return "standalone";
}

bool LinkConfig::fromJson(const QJsonObject& o, LinkConfig* pOut, QString* pErr) {
    const auto fail = [pErr](const QString& s) { if (pErr) *pErr = s; return false; };
    if (!pOut) return fail(QCoreApplication::translate("LinkConfig", "输出指针为空"));
    LinkConfig c;
    // 20260914 ZJH 空段 = 单机。既有方案一个字不改就走这条路
    if (o.isEmpty()) { *pOut = c; return true; }

    const QJsonValue vRole = o.value(QStringLiteral("role"));
    if (!vRole.isUndefined() && !vRole.isNull()) {
        if (!vRole.isString()) return fail(QCoreApplication::translate("LinkConfig", "link.role 应为字符串"));
        const QString strRole = vRole.toString();
        if (strRole == QStringLiteral("standalone")) c.role = LinkRole::Standalone;
        else if (strRole == QStringLiteral("master")) c.role = LinkRole::Master;
        else if (strRole == QStringLiteral("slave")) c.role = LinkRole::Slave;
        // 20260914 ZJH 不认识的 role **报错而不是回落**，理由见头文件那段注释
        else return fail(QCoreApplication::translate("LinkConfig", "link.role 只认 standalone / master / slave，当前是「%1」").arg(strRole));
    }

    const QJsonValue vPw = o.value(QStringLiteral("password"));
    if (!vPw.isUndefined() && !vPw.isNull()) {
        if (!vPw.isString()) return fail(QCoreApplication::translate("LinkConfig", "link.password 应为字符串"));
        c.strPassword = vPw.toString();
    }

    if (!takePort(o.value(QStringLiteral("listenPort")), QStringLiteral("link.listenPort"), &c.nListenPort, pErr)) return false;

    const QJsonValue vSlaves = o.value(QStringLiteral("slaves"));
    if (!vSlaves.isUndefined() && !vSlaves.isNull()) {
        if (!vSlaves.isArray()) return fail(QCoreApplication::translate("LinkConfig", "link.slaves 应为数组"));
        const QJsonArray arr = vSlaves.toArray();
        QSet<QString> setNames;
        for (int i = 0; i < arr.size(); ++i) {
            if (!arr.at(i).isObject()) return fail(QCoreApplication::translate("LinkConfig", "link.slaves[%1] 应为对象").arg(i));
            const QJsonObject so = arr.at(i).toObject();
            SlaveEndpoint ep;
            ep.strName = so.value(QStringLiteral("name")).toString();
            ep.strHost = so.value(QStringLiteral("host")).toString();
            if (ep.strName.isEmpty()) return fail(QCoreApplication::translate("LinkConfig", "link.slaves[%1] 缺 name").arg(i));
            // 20260914 ZJH 名字重复要拦：`executor: "slave:X"` 会指到哪一台完全取决于遍历顺序，
            // 而那正是「同样的方案在两台机上表现不同」这类幽灵故障的来源
            if (setNames.contains(ep.strName)) return fail(QCoreApplication::translate("LinkConfig", "link.slaves 里从机名重复：%1").arg(ep.strName));
            setNames.insert(ep.strName);
            if (ep.strHost.isEmpty()) return fail(QCoreApplication::translate("LinkConfig", "从机 %1 缺 host").arg(ep.strName));
            if (!takePort(so.value(QStringLiteral("port")), QCoreApplication::translate("LinkConfig", "从机 %1").arg(ep.strName), &ep.nPort, pErr)) return false;
            c.vecSlaves.push_back(ep);
        }
    }

    const QJsonValue vPs = o.value(QStringLiteral("partSource"));
    if (!vPs.isUndefined() && !vPs.isNull()) {
        if (!vPs.isObject()) return fail(QCoreApplication::translate("LinkConfig", "link.partSource 应为对象"));
        const QJsonObject po = vPs.toObject();
        const QString strKind = po.value(QStringLiteral("type")).toString(QStringLiteral("none"));
        if (strKind == QStringLiteral("none")) {
            c.partSource.kind = PartSourceKind::None;
        } else if (strKind == QStringLiteral("plc")) {
            c.partSource.kind = PartSourceKind::Plc;
        } else if (strKind == QStringLiteral("counter")) {
            // 20260914 ZJH 认得出名字但明确拒绝。主机自己数的件号断电重启后与 PLC 对不上，
            // 硬触发时还会与从机的触发计数漂移；用户 2026-09-14 选的是寄存器那条路。
            // 报出来好过悄悄回落成另一种行为——那会让方案写的与实际跑的不是一回事
            return fail(QCoreApplication::translate("LinkConfig", "link.partSource.type=counter 尚未实现（用户 2026-09-14 选定 PLC 件号寄存器）"));
        } else {
            return fail(QCoreApplication::translate("LinkConfig", "link.partSource.type 只认 none / plc，当前是「%1」").arg(strKind));
        }
        if (c.partSource.kind == PartSourceKind::Plc) {
            c.partSource.strChannel = po.value(QStringLiteral("channel")).toString();
            if (c.partSource.strChannel.isEmpty()) return fail(QCoreApplication::translate("LinkConfig", "link.partSource 缺 channel"));
            const QJsonValue vAddr = po.value(QStringLiteral("address"));
            if (!vAddr.isDouble()) return fail(QCoreApplication::translate("LinkConfig", "link.partSource 缺 address（或不是数字）"));
            c.partSource.nAddress = vAddr.toInt();
            if (c.partSource.nAddress < 0) return fail(QCoreApplication::translate("LinkConfig", "link.partSource.address 不能为负"));
            const QJsonValue vWords = po.value(QStringLiteral("words"));
            if (!vWords.isUndefined() && !vWords.isNull()) {
                if (!vWords.isDouble()) return fail(QCoreApplication::translate("LinkConfig", "link.partSource.words 应为数字"));
                const int n = vWords.toInt();
                // 20260914 ZJH 只认 1 与 2。别的值夹一夹会让配错的方案读出一个看着合理的数
                if (n != 1 && n != 2) return fail(QCoreApplication::translate("LinkConfig", "link.partSource.words 只认 1（16 位）或 2（32 位），当前 %1").arg(n));
                c.partSource.nWords = n;
            }
            const QJsonValue vOrder = po.value(QStringLiteral("highWordFirst"));
            if (!vOrder.isUndefined() && !vOrder.isNull()) {
                if (!vOrder.isBool()) return fail(QCoreApplication::translate("LinkConfig", "link.partSource.highWordFirst 应为布尔"));
                c.partSource.bHighWordFirst = vOrder.toBool();
            }
            if (!takeIntPositive(po, "pollMs", &c.partSource.nPollMs, pErr)) return false;
            const QJsonValue vIdle = po.value(QStringLiteral("idleValue"));
            if (!vIdle.isUndefined() && !vIdle.isNull()) {
                if (!vIdle.isDouble()) return fail(QCoreApplication::translate("LinkConfig", "link.partSource.idleValue 应为数字"));
                const double d = vIdle.toDouble();
                if (d < 0) return fail(QCoreApplication::translate("LinkConfig", "link.partSource.idleValue 不能为负"));
                c.partSource.nIdleValue = static_cast<quint64>(d);
            }
        }
    }

    if (!takeIntPositive(o, "heartbeatMs", &c.nHeartbeatMs, pErr)) return false;
    if (!takeIntPositive(o, "missesToLose", &c.nMissesToLose, pErr)) return false;
    if (!takeIntPositive(o, "backoffStartMs", &c.nBackoffStartMs, pErr)) return false;
    if (!takeIntPositive(o, "backoffMaxMs", &c.nBackoffMaxMs, pErr)) return false;
    if (!takeIntPositive(o, "timeSyncMs", &c.nTimeSyncMs, pErr)) return false;
    if (!takeIntPositive(o, "uplinkBufferRecords", &c.nUplinkBufferRecords, pErr)) return false;
    if (!takeIntPositive(o, "aggregateWindowMs", &c.nAggregateWindowMs, pErr)) return false;
    if (!takeIntPositive(o, "aggregateMaxPending", &c.nAggregateMaxPending, pErr)) return false;
    if (c.nBackoffMaxMs < c.nBackoffStartMs)
        return fail(QCoreApplication::translate("LinkConfig", "link.backoffMaxMs（%1）小于 backoffStartMs（%2）")
                        .arg(c.nBackoffMaxMs).arg(c.nBackoffStartMs));

    const QJsonValue vMissing = o.value(QStringLiteral("missingIsNg"));
    if (!vMissing.isUndefined() && !vMissing.isNull()) {
        if (!vMissing.isBool()) return fail(QCoreApplication::translate("LinkConfig", "link.missingIsNg 应为布尔"));
        c.missing = vMissing.toBool() ? MissingPolicy::MissingIsNg : MissingPolicy::MissingIsIgnored;
    }

    // 20260914 ZJH HC12：停线闸开关与 PLC 停线输出
    const QJsonValue vStop = o.value(QStringLiteral("stopLineOnError"));
    if (!vStop.isUndefined() && !vStop.isNull()) {
        if (!vStop.isBool()) return fail(QCoreApplication::translate("LinkConfig", "link.stopLineOnError 应为布尔"));
        c.bStopLineOnError = vStop.toBool();
    }
    const QJsonValue vHold = o.value(QStringLiteral("holdOutput"));
    if (!vHold.isUndefined() && !vHold.isNull()) {
        if (!vHold.isObject()) return fail(QCoreApplication::translate("LinkConfig", "link.holdOutput 应为对象"));
        const QJsonObject ho = vHold.toObject();
        c.holdOutput.strChannel = ho.value(QStringLiteral("channel")).toString();
        if (c.holdOutput.strChannel.isEmpty()) return fail(QCoreApplication::translate("LinkConfig", "link.holdOutput 缺 channel"));
        const QJsonValue vAddr = ho.value(QStringLiteral("address"));
        if (!vAddr.isDouble()) return fail(QCoreApplication::translate("LinkConfig", "link.holdOutput 缺 address（或不是数字）"));
        c.holdOutput.nAddress = vAddr.toInt();
        if (c.holdOutput.nAddress < 0) return fail(QCoreApplication::translate("LinkConfig", "link.holdOutput.address 不能为负"));
        // 20260914 ZJH 两个值都是一个 16 位字，越界当场拒——写 65536 进 PLC 会静默截成 0，
        // 那正好是「放行」，与本意相反
        const auto takeWord = [&](const char* szKey, int* pOut) -> bool {
            const QJsonValue v = ho.value(QLatin1String(szKey));
            if (v.isUndefined() || v.isNull()) return true;
            if (!v.isDouble()) return fail(QCoreApplication::translate("LinkConfig", "link.holdOutput.%1 应为数字").arg(QLatin1String(szKey)));
            const int n = v.toInt();
            if (n < 0 || n > 65535)
                return fail(QCoreApplication::translate("LinkConfig", "link.holdOutput.%1 要在 0..65535 之间，当前 %2").arg(QLatin1String(szKey)).arg(n));
            *pOut = n;
            return true;
        };
        if (!takeWord("holdValue", &c.holdOutput.nHoldValue)) return false;
        if (!takeWord("runValue", &c.holdOutput.nRunValue)) return false;
        if (c.holdOutput.nHoldValue == c.holdOutput.nRunValue)
            return fail(QCoreApplication::translate("LinkConfig", "link.holdOutput 的 holdValue 与 runValue 相同（%1），PLC 分不出停与行").arg(c.holdOutput.nHoldValue));
    }

    // 20260914 ZJH 多出来的键一律忽略（滚动升级的前提，与 LinkMessage 同一条规矩）
    *pOut = c;
    return true;
}

QJsonObject LinkConfig::toJson() const {
    QJsonObject o;
    o.insert(QStringLiteral("role"), QString::fromLatin1(linkRoleName(role)));
    if (!strPassword.isEmpty()) o.insert(QStringLiteral("password"), strPassword);
    o.insert(QStringLiteral("listenPort"), static_cast<int>(nListenPort));
    if (!vecSlaves.isEmpty()) {
        QJsonArray arr;
        for (const SlaveEndpoint& ep : vecSlaves) {
            QJsonObject so;
            so.insert(QStringLiteral("name"), ep.strName);
            so.insert(QStringLiteral("host"), ep.strHost);
            so.insert(QStringLiteral("port"), static_cast<int>(ep.nPort));
            arr.push_back(so);
        }
        o.insert(QStringLiteral("slaves"), arr);
    }
    o.insert(QStringLiteral("heartbeatMs"), nHeartbeatMs);
    o.insert(QStringLiteral("missesToLose"), nMissesToLose);
    o.insert(QStringLiteral("backoffStartMs"), nBackoffStartMs);
    o.insert(QStringLiteral("backoffMaxMs"), nBackoffMaxMs);
    o.insert(QStringLiteral("timeSyncMs"), nTimeSyncMs);
    o.insert(QStringLiteral("uplinkBufferRecords"), nUplinkBufferRecords);
    o.insert(QStringLiteral("aggregateWindowMs"), nAggregateWindowMs);
    o.insert(QStringLiteral("aggregateMaxPending"), nAggregateMaxPending);
    o.insert(QStringLiteral("missingIsNg"), missing == MissingPolicy::MissingIsNg);
    o.insert(QStringLiteral("stopLineOnError"), bStopLineOnError);
    if (holdOutput.configured()) {
        QJsonObject ho;
        ho.insert(QStringLiteral("channel"), holdOutput.strChannel);
        ho.insert(QStringLiteral("address"), holdOutput.nAddress);
        ho.insert(QStringLiteral("holdValue"), holdOutput.nHoldValue);
        ho.insert(QStringLiteral("runValue"), holdOutput.nRunValue);
        o.insert(QStringLiteral("holdOutput"), ho);
    }
    if (partSource.kind == PartSourceKind::Plc) {
        QJsonObject po;
        po.insert(QStringLiteral("type"), QStringLiteral("plc"));
        po.insert(QStringLiteral("channel"), partSource.strChannel);
        po.insert(QStringLiteral("address"), partSource.nAddress);
        po.insert(QStringLiteral("words"), partSource.nWords);
        po.insert(QStringLiteral("highWordFirst"), partSource.bHighWordFirst);
        po.insert(QStringLiteral("pollMs"), partSource.nPollMs);
        po.insert(QStringLiteral("idleValue"), static_cast<double>(partSource.nIdleValue));
        o.insert(QStringLiteral("partSource"), po);
    }
    return o;
}

const SlaveEndpoint* LinkConfig::slave(const QString& strName) const {
    for (const SlaveEndpoint& ep : vecSlaves) if (ep.strName == strName) return &ep;
    return nullptr;
}

QString slaveNameOf(const QString& strExecutor) {
    static const QString s_strPrefix = QStringLiteral("slave:");
    if (!strExecutor.startsWith(s_strPrefix)) return QString();
    // 20260914 ZJH 冒号后面什么都没有时返回空，由调用方按「非法执行器」处理。
    // 返回一个空名字去查从机表会查不到，报出来的话是「本机没有从机 ""」——看不懂
    return strExecutor.mid(s_strPrefix.size()).trimmed();
}

bool isMasterOnlyTool(const QString& strToolType) {
    // 20260914 ZJH 三个通信类算子。写死一张表而不是按「名字里带 Plc」猜——
    // 猜法会在将来某个叫 `PlcSimulator` 的算子上误伤，而误伤的表现是「方案推不动」，
    // 没人会想到是名字匹配干的
    // 20261011 ZJH Q2d：「触发工位」也只在主站跑——它触发的是本机工位，从机上跑会去触发从机自己的工位（跨机触发还没有做）
    static const QStringList s_lst = {QStringLiteral("PlcRead"), QStringLiteral("PlcWrite"),
                                      QStringLiteral("SendResult"), QStringLiteral("TriggerStation")};
    return s_lst.contains(strToolType);
}

quint32 flowFingerprint(const QByteArray& flowJson) {
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(flowJson, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return 0;   // 0 = 算不出/未知
    const QJsonObject o = doc.object();

    // 20260914 ZJH 节点按名字排序（理由见头文件）。用 QMap 顺手排——名字在方案里唯一
    // （`Solution::fromJson` 拦重名），所以不会吃掉节点
    QMap<QString, QJsonObject> mapNodes;
    for (const QJsonValue& v : o.value(QStringLiteral("nodes")).toArray()) {
        const QJsonObject n = v.toObject();
        QJsonObject keep;
        keep.insert(QStringLiteral("name"), n.value(QStringLiteral("name")));
        keep.insert(QStringLiteral("type"), n.value(QStringLiteral("type")));
        // 20260914 ZJH 只留 name/type/params。**pos 不进**（画布坐标是纯装饰），
        // extra 也不进（它装的是本版本不认识的键，两端版本不同时必然不一样，
        // 而那件事该由参数指纹去管，不该让流程指纹也跟着响）
        keep.insert(QStringLiteral("params"), n.value(QStringLiteral("params")));
        // 20260927 ZJH ④（用户 09-27「跳过状态必须纳入主从指纹」）：停用状态进指纹——主机停用、从机启用时原先指纹一致，查不出来。
        // **只在停用时写键**，与 Flow::toJson 只在为假时写 "enabled" 同口径（缺键读成真，Flow.cpp 的 toBool(true)）：
        // 全启用的老方案规范串一个字节不变，指纹逐位相同（TestLinkConfig ⑬ 用改前算法独立算出的金值钉住）。
        // 代价：含停用节点的方案指纹会变，主从两端要同版本升级，否则 HC10 / HC12 会判方案不一致而停线
        if (!n.value(QStringLiteral("enabled")).toBool(true)) keep.insert(QStringLiteral("enabled"), false);
        mapNodes.insert(n.value(QStringLiteral("name")).toString(), keep);
    }
    QJsonArray arrNodes;
    for (auto it = mapNodes.constBegin(); it != mapNodes.constEnd(); ++it) arrNodes.push_back(it.value());

    // 20260914 ZJH 边**保持原序**：前驱顺序是有语义的，排序会把真的改动藏起来
    QJsonArray arrEdges;
    for (const QJsonValue& v : o.value(QStringLiteral("edges")).toArray()) {
        const QJsonObject e = v.toObject();
        QJsonObject keep;
        keep.insert(QStringLiteral("from"), e.value(QStringLiteral("from")));
        keep.insert(QStringLiteral("to"), e.value(QStringLiteral("to")));
        // 20261011 ZJH Q2d：默认支进指纹——**只在非空时写键**（与 Flow::toJson 同口径），没有默认支的老方案规范串一个字节不变
        //（⑬ 的金值照旧钉住）。主从一端有默认支、一端没有（或老从机读不懂丢了它）时指纹不同，方案不一致停线闸照常响
        const QString strBranch = e.value(QStringLiteral("branch")).toString();
        if (!strBranch.isEmpty()) keep.insert(QStringLiteral("branch"), strBranch);
        arrEdges.push_back(keep);
    }

    QJsonObject canonical;
    canonical.insert(QStringLiteral("nodes"), arrNodes);
    canonical.insert(QStringLiteral("edges"), arrEdges);
    // 20260914 ZJH QJsonObject 的键本身有序，Compact 又不含空白，所以同一个流程
    // 无论原文怎么排版、键怎么排，到这里都是同一串字节。CRC-32 复用帧格式那一份实现
    const quint32 n = crc32Of(QJsonDocument(canonical).toJson(QJsonDocument::Compact));
    // 20260914 ZJH 0 留给「算不出」。CRC 恰好算成 0 的概率是 2^-32，把它挪到 1 上与
    // 「恰好撞上 1」是同一个量级的事，但**保住了 0 = 未知这条不变量**——比对方靠它决定要不要判
    return n == 0 ? 1u : n;
}

QSet<QString> toolTypesOf(const QByteArray& flowJson) {
    QSet<QString> set;
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(flowJson, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return set;
    for (const QJsonValue& v : doc.object().value(QStringLiteral("nodes")).toArray()) {
        const QString strType = v.toObject().value(QStringLiteral("type")).toString();
        if (!strType.isEmpty()) set.insert(strType);
    }
    return set;
}

bool toolSpecsCompatible(const ToolSpecMap& local, const ToolSpecMap& remote, const QSet<QString>& setTools,
                         QString* pWhy, QStringList* pUnverifiable) {
    if (remote.isEmpty()) return true;   // 20260914 ZJH 老版本从机没报：未知不算错
    QStringList lstTools = setTools.values();
    lstTools.sort();                     // 报文顺序稳定，同一个错每次报出来一个字不差
    QStringList lstProblems;
    for (const QString& strTool : lstTools) {
        const auto itL = local.constFind(strTool);
        if (itL == local.constEnd()) { if (pUnverifiable) *pUnverifiable << strTool; continue; }
        const auto itR = remote.constFind(strTool);
        if (itR == remote.constEnd()) { lstProblems << QCoreApplication::translate("LinkConfig", "算子 %1：从机没有装").arg(strTool); continue; }
        const QMap<QString, QString>& l = itL.value();
        const QMap<QString, QString>& r = itR.value();
        QStringList lstKeys;
        for (auto it = l.constBegin(); it != l.constEnd(); ++it) {
            const auto jt = r.constFind(it.key());
            if (jt == r.constEnd())
                lstKeys << QCoreApplication::translate("LinkConfig", "键 %1 只有主机有").arg(it.key());
            else if (jt.value() != it.value())
                lstKeys << QCoreApplication::translate("LinkConfig", "键 %1 主机 %2、从机 %3").arg(it.key(), it.value(), jt.value());
        }
        for (auto it = r.constBegin(); it != r.constEnd(); ++it)
            if (!l.contains(it.key())) lstKeys << QCoreApplication::translate("LinkConfig", "键 %1 只有从机有").arg(it.key());
        if (!lstKeys.isEmpty()) lstProblems << QCoreApplication::translate("LinkConfig", "算子 %1：%2").arg(strTool, lstKeys.join(QCoreApplication::translate("LinkConfig", "；")));
    }
    if (lstProblems.isEmpty()) return true;
    if (pWhy) *pWhy = lstProblems.join(QCoreApplication::translate("LinkConfig", "。"));
    return false;
}

bool flowAllowedOnSlave(const QString& strStation, const QByteArray& flowJson, QString* pErr) {
    const auto fail = [pErr](const QString& s) { if (pErr) *pErr = s; return false; };
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(flowJson, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return fail(QCoreApplication::translate("LinkConfig", "工位 %1 的流程 JSON 解不开：%2").arg(strStation, err.errorString()));
    const QJsonArray arr = doc.object().value(QStringLiteral("nodes")).toArray();
    for (const QJsonValue& v : arr) {
        const QJsonObject node = v.toObject();
        const QString strType = node.value(QStringLiteral("type")).toString();
        if (!isMasterOnlyTool(strType)) continue;
        // 20260914 ZJH 报文里工位、节点、算子类型三样都要有：现场拿着这句话能直接去方案里找到那一行
        return fail(QCoreApplication::translate("LinkConfig", "工位 %1 的节点「%2」用了算子 %3，而它只许主机用"
                                   "（架构文档 §8.2：PLC 是主机全线唯一出口，从机不碰 PLC）")
                        .arg(strStation, node.value(QStringLiteral("name")).toString(), strType));
    }
    return true;
}

bool isLocalExecutor(const QString& strExecutor) {
    // 20260914 ZJH 空也算本机：`StationDef::strExecutor` 的缺省就是 "local"，
    // 但手写的方案里可能把这个键整个省掉
    return strExecutor.isEmpty() || strExecutor == QStringLiteral("local");
}

}
