#include "LinkConfig.h"
#include <QJsonArray>
#include <QSet>

namespace quartz::link {

namespace {

// 20260914 ZJH 取一个正整数配置项。缺就用缺省、类型不对或非正就报错——
// 「心跳周期 0」「缓冲 -1」这种值静默放过去的话，故障要到现场才显形
bool takeIntPositive(const QJsonObject& o, const char* szKey, int* pOut, QString* pErr) {
    const QJsonValue v = o.value(QLatin1String(szKey));
    if (v.isUndefined() || v.isNull()) return true;
    if (!v.isDouble()) { if (pErr) *pErr = QStringLiteral("link.%1 应为数字").arg(QLatin1String(szKey)); return false; }
    const int n = v.toInt();
    if (n <= 0) { if (pErr) *pErr = QStringLiteral("link.%1 必须为正数，当前 %2").arg(QLatin1String(szKey)).arg(n); return false; }
    *pOut = n;
    return true;
}

// 20260914 ZJH strWhere 收 QString 而不是 const char*：调用方传进来的是**从机名**，
// 而从机名会是中文。走 QLatin1String 的话每个字节被当成一个 Latin-1 字符，
// 报出来的是一串乱码——现场照着那句话根本找不到是哪一台。用例里钉住了这一条
bool takePort(const QJsonValue& v, const QString& strWhere, quint16* pOut, QString* pErr) {
    if (v.isUndefined() || v.isNull()) return true;          // 用缺省 7300
    if (!v.isDouble()) { if (pErr) *pErr = QStringLiteral("%1 的端口应为数字").arg(strWhere); return false; }
    const int n = v.toInt();
    if (n < 1 || n > 65535) { if (pErr) *pErr = QStringLiteral("%1 的端口越界：%2（应在 1..65535）").arg(strWhere).arg(n); return false; }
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
    if (!pOut) return fail(QStringLiteral("输出指针为空"));
    LinkConfig c;
    // 20260914 ZJH 空段 = 单机。既有方案一个字不改就走这条路
    if (o.isEmpty()) { *pOut = c; return true; }

    const QJsonValue vRole = o.value(QStringLiteral("role"));
    if (!vRole.isUndefined() && !vRole.isNull()) {
        if (!vRole.isString()) return fail(QStringLiteral("link.role 应为字符串"));
        const QString strRole = vRole.toString();
        if (strRole == QStringLiteral("standalone")) c.role = LinkRole::Standalone;
        else if (strRole == QStringLiteral("master")) c.role = LinkRole::Master;
        else if (strRole == QStringLiteral("slave")) c.role = LinkRole::Slave;
        // 20260914 ZJH 不认识的 role **报错而不是回落**，理由见头文件那段注释
        else return fail(QStringLiteral("link.role 只认 standalone / master / slave，当前是「%1」").arg(strRole));
    }

    const QJsonValue vPw = o.value(QStringLiteral("password"));
    if (!vPw.isUndefined() && !vPw.isNull()) {
        if (!vPw.isString()) return fail(QStringLiteral("link.password 应为字符串"));
        c.strPassword = vPw.toString();
    }

    if (!takePort(o.value(QStringLiteral("listenPort")), QStringLiteral("link.listenPort"), &c.nListenPort, pErr)) return false;

    const QJsonValue vSlaves = o.value(QStringLiteral("slaves"));
    if (!vSlaves.isUndefined() && !vSlaves.isNull()) {
        if (!vSlaves.isArray()) return fail(QStringLiteral("link.slaves 应为数组"));
        const QJsonArray arr = vSlaves.toArray();
        QSet<QString> setNames;
        for (int i = 0; i < arr.size(); ++i) {
            if (!arr.at(i).isObject()) return fail(QStringLiteral("link.slaves[%1] 应为对象").arg(i));
            const QJsonObject so = arr.at(i).toObject();
            SlaveEndpoint ep;
            ep.strName = so.value(QStringLiteral("name")).toString();
            ep.strHost = so.value(QStringLiteral("host")).toString();
            if (ep.strName.isEmpty()) return fail(QStringLiteral("link.slaves[%1] 缺 name").arg(i));
            // 20260914 ZJH 名字重复要拦：`executor: "slave:X"` 会指到哪一台完全取决于遍历顺序，
            // 而那正是「同样的方案在两台机上表现不同」这类幽灵故障的来源
            if (setNames.contains(ep.strName)) return fail(QStringLiteral("link.slaves 里从机名重复：%1").arg(ep.strName));
            setNames.insert(ep.strName);
            if (ep.strHost.isEmpty()) return fail(QStringLiteral("从机 %1 缺 host").arg(ep.strName));
            if (!takePort(so.value(QStringLiteral("port")), QStringLiteral("从机 %1").arg(ep.strName), &ep.nPort, pErr)) return false;
            c.vecSlaves.push_back(ep);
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
        return fail(QStringLiteral("link.backoffMaxMs（%1）小于 backoffStartMs（%2）")
                        .arg(c.nBackoffMaxMs).arg(c.nBackoffStartMs));

    const QJsonValue vMissing = o.value(QStringLiteral("missingIsNg"));
    if (!vMissing.isUndefined() && !vMissing.isNull()) {
        if (!vMissing.isBool()) return fail(QStringLiteral("link.missingIsNg 应为布尔"));
        c.missing = vMissing.toBool() ? MissingPolicy::MissingIsNg : MissingPolicy::MissingIsIgnored;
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

bool isLocalExecutor(const QString& strExecutor) {
    // 20260914 ZJH 空也算本机：`StationDef::strExecutor` 的缺省就是 "local"，
    // 但手写的方案里可能把这个键整个省掉
    return strExecutor.isEmpty() || strExecutor == QStringLiteral("local");
}

}
