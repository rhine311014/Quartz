#include "Station.h"
#include <QJsonArray>

namespace quartz::vision {

const char* triggerModeName(TriggerMode mode) {
    switch (mode) {
    case TriggerMode::Continuous: return "Continuous";
    case TriggerMode::Hardware:   return "Hardware";
    case TriggerMode::Software:   return "Software";
    case TriggerMode::Comm:       return "Comm";
    }
    return "?";
}

bool triggerModeFromName(const QString& strName, TriggerMode* pOut) {
    for (TriggerMode m : {TriggerMode::Continuous, TriggerMode::Hardware, TriggerMode::Software, TriggerMode::Comm}) {
        if (strName == QLatin1String(triggerModeName(m))) { if (pOut) *pOut = m; return true; }
    }
    return false;
}

bool StationDef::fromJson(const QJsonObject& o, QString* pErr) {
    static const QStringList s_lstKnown = {QStringLiteral("name"), QStringLiteral("executor"), QStringLiteral("cameras"), QStringLiteral("trigger"),
                                           QStringLiteral("queue"), QStringLiteral("calibration"), QStringLiteral("flow")};
    strName = o.value(QStringLiteral("name")).toString();
    if (strName.isEmpty()) { if (pErr) *pErr = QStringLiteral("工位缺 name"); return false; }
    strExecutor = o.value(QStringLiteral("executor")).toString(QStringLiteral("local"));
    lstCameras.clear();
    for (const QJsonValue& v : o.value(QStringLiteral("cameras")).toArray()) lstCameras << v.toString();
    const QJsonObject trig = o.value(QStringLiteral("trigger")).toObject();
    const QString strMode = trig.value(QStringLiteral("mode")).toString(QStringLiteral("Continuous"));
    if (!triggerModeFromName(strMode, &trigger)) { if (pErr) *pErr = QStringLiteral("工位 %1：未知触发模式 %2").arg(strName, strMode); return false; }
    nTriggerTimeoutMs = trig.value(QStringLiteral("timeoutMs")).toInt(500);
    const QJsonObject q = o.value(QStringLiteral("queue")).toObject();
    nQueueCapacity = q.value(QStringLiteral("capacity")).toInt(kDefaultFrameQueueCapacity);
    nQueueMaxAgeMs = static_cast<qint64>(q.value(QStringLiteral("maxAgeMs")).toDouble(static_cast<double>(kDefaultFrameMaxAgeMs)));
    const QString strPolicy = q.value(QStringLiteral("policy")).toString(QStringLiteral("DropOldest"));
    if (strPolicy != QStringLiteral("DropOldest")) { if (pErr) *pErr = QStringLiteral("工位 %1：v1 队列策略只支持 DropOldest").arg(strName); return false; }
    if (nQueueCapacity < 1 || nQueueMaxAgeMs < 0) { if (pErr) *pErr = QStringLiteral("工位 %1：队列容量或帧龄非法").arg(strName); return false; }
    strCalibration = o.value(QStringLiteral("calibration")).toString();
    QString strFlowErr;
    if (!flow.fromJson(o.value(QStringLiteral("flow")).toObject(), &strFlowErr)) { if (pErr) *pErr = QStringLiteral("工位 %1 流程：%2").arg(strName, strFlowErr); return false; }
    extra = QJsonObject();
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) if (!s_lstKnown.contains(it.key())) extra.insert(it.key(), it.value());
    return true;
}

QJsonObject StationDef::toJson() const {
    QJsonObject o = extra;
    o.insert(QStringLiteral("name"), strName);
    o.insert(QStringLiteral("executor"), strExecutor);
    QJsonArray arrCams;
    for (const QString& s : lstCameras) arrCams.push_back(s);
    o.insert(QStringLiteral("cameras"), arrCams);
    QJsonObject trig;
    trig.insert(QStringLiteral("mode"), QLatin1String(triggerModeName(trigger)));
    trig.insert(QStringLiteral("timeoutMs"), nTriggerTimeoutMs);
    o.insert(QStringLiteral("trigger"), trig);
    QJsonObject q;
    q.insert(QStringLiteral("capacity"), nQueueCapacity);
    q.insert(QStringLiteral("policy"), QStringLiteral("DropOldest"));
    q.insert(QStringLiteral("maxAgeMs"), static_cast<double>(nQueueMaxAgeMs));
    o.insert(QStringLiteral("queue"), q);
    o.insert(QStringLiteral("calibration"), strCalibration);
    o.insert(QStringLiteral("flow"), flow.toJson());
    return o;
}

}
