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

abi::TriggerSource triggerSourceOf(TriggerMode mode) {
    switch (mode) {
    case TriggerMode::Continuous: return abi::TriggerSource::Continuous;
    case TriggerMode::Hardware:   return abi::TriggerSource::Hardware;
    case TriggerMode::Software:   return abi::TriggerSource::Software;
    case TriggerMode::Comm:       return abi::TriggerSource::Comm;
    }
    return abi::TriggerSource::Continuous;   // 20260903 ZJH 理论到不了：四个 case 已覆盖全部枚举值，纯粹堵 /W4 C4715
}

bool triggerModeFromName(const QString& strName, TriggerMode* pOut) {
    for (TriggerMode m : {TriggerMode::Continuous, TriggerMode::Hardware, TriggerMode::Software, TriggerMode::Comm}) {
        if (strName == QLatin1String(triggerModeName(m))) { if (pOut) *pOut = m; return true; }
    }
    return false;
}

bool StationDef::fromJson(const QJsonObject& o, QString* pErr) {
    static const QStringList s_lstKnown = {QStringLiteral("name"), QStringLiteral("executor"), QStringLiteral("cameras"), QStringLiteral("trigger"),
                                           QStringLiteral("queue"), QStringLiteral("calibration"), QStringLiteral("flow"), QStringLiteral("heartbeatMs"),
                                           QStringLiteral("budgetMs")};
    strName = o.value(QStringLiteral("name")).toString();
    if (strName.isEmpty()) { if (pErr) *pErr = QStringLiteral("工位缺 name"); return false; }
    strExecutor = o.value(QStringLiteral("executor")).toString(QStringLiteral("local"));
    lstCameras.clear();
    for (const QJsonValue& v : o.value(QStringLiteral("cameras")).toArray()) lstCameras << v.toString();
    const QJsonObject trig = o.value(QStringLiteral("trigger")).toObject();
    const QString strMode = trig.value(QStringLiteral("mode")).toString(QStringLiteral("Continuous"));
    if (!triggerModeFromName(strMode, &trigger)) { if (pErr) *pErr = QStringLiteral("工位 %1：未知触发模式 %2").arg(strName, strMode); return false; }
    nTriggerTimeoutMs = trig.value(QStringLiteral("timeoutMs")).toInt(500);
    // 20260929 ZJH M9 C4：硬触发边沿与触发延时（缺键 = 上升沿、不延时：老方案语义不变）。非法值拒绝而不是钳位——
    // 边沿写错了，现场表现是「硬触发时有时无」，悄悄改成上升沿只会把配置错误变成一桩查不出来的悬案
    strTriggerActivation = trig.value(QStringLiteral("activation")).toString(QStringLiteral("RisingEdge"));
    if (strTriggerActivation != QStringLiteral("RisingEdge") && strTriggerActivation != QStringLiteral("FallingEdge")) {
        if (pErr) *pErr = QStringLiteral("工位 %1：触发边沿只认 RisingEdge / FallingEdge（当前 %2）").arg(strName, strTriggerActivation);
        return false;
    }
    nTriggerDelayUs = trig.value(QStringLiteral("delayUs")).toInt(0);
    if (nTriggerDelayUs < 0) { if (pErr) *pErr = QStringLiteral("工位 %1：触发延时不得为负（当前 %2 µs）").arg(strName).arg(nTriggerDelayUs); return false; }
    // 20260903 ZJH 终审 I5：心跳周期是可选键，方案里没写就用结构体默认值（2000 ms），不改变已有方案文件的语义。
    // 下界 100 ms 是硬拒绝而不是钳位：喂狗间隔等于一轮流程耗时，比 100 ms 还短的期望周期在真实工位上一定是配错了，
    // 悄悄改成一个用户没写的数字，只会让「工位一直红着」变成一桩查不出来的悬案
    nHeartbeatMs = o.value(QStringLiteral("heartbeatMs")).toInt(nHeartbeatMs);
    if (nHeartbeatMs < 100) { if (pErr) *pErr = QStringLiteral("工位 %1：heartbeatMs 不得小于 100（当前 %2），喂狗间隔等于一轮流程耗时，周期比节拍短会持续误报").arg(strName).arg(nHeartbeatMs); return false; }
    nBudgetMs = o.value(QStringLiteral("budgetMs")).toInt(0);
    if (nBudgetMs < 0) { if (pErr) *pErr = QStringLiteral("工位 %1：budgetMs 不得为负（当前 %2）").arg(strName).arg(nBudgetMs); return false; }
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
    // 20260929 ZJH M9 C4：边沿与延时只在不是缺省值时写出——老方案存盘后逐字不变（方案比对、主从流程指纹都不会因此多出差异）
    if (strTriggerActivation != QStringLiteral("RisingEdge")) trig.insert(QStringLiteral("activation"), strTriggerActivation);
    if (nTriggerDelayUs != 0) trig.insert(QStringLiteral("delayUs"), nTriggerDelayUs);
    o.insert(QStringLiteral("trigger"), trig);
    o.insert(QStringLiteral("heartbeatMs"), nHeartbeatMs);   // 20260903 ZJH 终审 I5：始终写出，往返恒等；读回时缺键才用默认值
    o.insert(QStringLiteral("budgetMs"), nBudgetMs);         // 20260903 ZJH 始终写出，往返恒等；读回时缺键才用默认值 0（不限）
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
