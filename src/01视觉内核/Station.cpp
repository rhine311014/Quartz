#include "Station.h"
#include "CameraSpec.h"   // 20260929 ZJH M9 C6c：isStructuralFeature / isTriggerFeature（采集步里拒这两类参数）
#include <QJsonArray>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

const char* triggerModeName(TriggerMode mode) {
    switch (mode) {
    case TriggerMode::Continuous: return "Continuous";
    case TriggerMode::Hardware:   return "Hardware";
    case TriggerMode::Software:   return "Software";
    case TriggerMode::Comm:       return "Comm";
    case TriggerMode::Io:         return "Io";   // 20260929 ZJH M9 C6b
    case TriggerMode::HwSync:     return "HardwareSync";   // 20261013 ZJH Q10a-T4
    }
    return "?";
}

abi::TriggerSource triggerSourceOf(TriggerMode mode) {
    switch (mode) {
    case TriggerMode::Continuous: return abi::TriggerSource::Continuous;
    case TriggerMode::Hardware:   return abi::TriggerSource::Hardware;
    case TriggerMode::Software:   return abi::TriggerSource::Software;
    case TriggerMode::Comm:       return abi::TriggerSource::Comm;
    case TriggerMode::Io:         return abi::TriggerSource::Software;   // 20260929 ZJH M9 C6b：相机侧就是软触发（IO 沿换了个人按），不给算子插件接口加新值
    case TriggerMode::HwSync:     return abi::TriggerSource::Hardware;   // 20261013 ZJH Q10a-T4：帧是硬件线触发出来的（同一根线上的相机同一刻曝光）
    }
    return abi::TriggerSource::Continuous;   // 20260903 ZJH 理论到不了：四个 case 已覆盖全部枚举值，纯粹堵 /W4 C4715
}

bool triggerModeFromName(const QString& strName, TriggerMode* pOut) {
    for (TriggerMode m : {TriggerMode::Continuous, TriggerMode::Hardware, TriggerMode::Software, TriggerMode::Comm, TriggerMode::Io, TriggerMode::HwSync}) {
        if (strName == QLatin1String(triggerModeName(m))) { if (pOut) *pOut = m; return true; }
    }
    return false;
}

bool waitsForTrigger(TriggerMode mode) {
    return mode == TriggerMode::Software || mode == TriggerMode::Io || mode == TriggerMode::HwSync;   // 20261013 ZJH Q10a-T4 硬触发同步也等上膛
}

bool isAssemblyStation(const StationDef& def) {
    // 20261010 ZJH Q1：装配段必须是对象（写成别的类型的不算，装配器会拒它并点名）
    return def.extra.value(QLatin1String(kAssemblyKey)).isObject();
}

QString assemblyOwnerOf(const StationDef& def) {
    // 20261023 ZJH P2-a1 位置工位：assemblyOwner（同装配库 kPositionOwnerKey，TestSolutionStations 对账）
    const QString strPos = def.extra.value(QStringLiteral("assemblyOwner")).toString();   // 20261023 ZJH 位置工位的所属
    if (!strPos.isEmpty()) return strPos;   // 20261023 ZJH 是位置工位：交回所属装配工位
    // 20261023 ZJH 记录工位：assemblyRecordOwner（同装配库 kRecordOwnerKey）；都没有交回空
    return def.extra.value(QStringLiteral("assemblyRecordOwner")).toString();   // 20261023 ZJH 记录工位的所属（普通工位为空）
}

bool StationDef::fromJson(const QJsonObject& o, QString* pErr) {
    static const QStringList s_lstKnown = {QStringLiteral("name"), QStringLiteral("executor"), QStringLiteral("cameras"), QStringLiteral("trigger"),
                                           QStringLiteral("queue"), QStringLiteral("calibration"), QStringLiteral("flow"), QStringLiteral("heartbeatMs"),
                                           QStringLiteral("budgetMs"), QStringLiteral("outputs"),   // 20260929 ZJH M9 C6b：outputs 认识了，不再躺进 extra
                                           QStringLiteral("capture")};   // 20260929 ZJH M9 C6c：capture 认识了，不再躺进 extra
    strName = o.value(QStringLiteral("name")).toString();
    if (strName.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位缺 name"); return false; }
    strExecutor = o.value(QStringLiteral("executor")).toString(QStringLiteral("local"));
    lstCameras.clear();
    for (const QJsonValue& v : o.value(QStringLiteral("cameras")).toArray()) lstCameras << v.toString();
    const QJsonObject trig = o.value(QStringLiteral("trigger")).toObject();
    const QString strMode = trig.value(QStringLiteral("mode")).toString(QStringLiteral("Continuous"));
    if (!triggerModeFromName(strMode, &trigger)) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：未知触发模式 %2").arg(strName, strMode); return false; }
    nTriggerTimeoutMs = trig.value(QStringLiteral("timeoutMs")).toInt(500);
    // 20261029 ZJH 审核 A2-9：等帧超时 < 1 拒绝并点名（与界面入口 Solution::setStationTrigger 同口径），不钳位——
    // 0 / 负数时截止就是当下或已过，软触发每件一次 pop(50) 落空就判超时（无帧 NG）
    if (nTriggerTimeoutMs < 1) {   // 20261029 ZJH 手改或导入写成 0 / 负数
        if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：触发超时 trigger.timeoutMs 至少 1 ms（当前 %2）").arg(strName).arg(nTriggerTimeoutMs);   // 20261029 ZJH 点名工位与键
        return false;   // 20261029 ZJH 拒收这个工位
    }   // 20261029 ZJH 等帧超时校验到此
    // 20260929 ZJH M9 C4：硬触发边沿与触发延时（缺键 = 上升沿、不延时：老方案语义不变）。非法值拒绝而不是钳位——
    // 边沿写错了，现场表现是「硬触发时有时无」，悄悄改成上升沿只会把配置错误变成一桩查不出来的悬案
    strTriggerActivation = trig.value(QStringLiteral("activation")).toString(QStringLiteral("RisingEdge"));
    if (strTriggerActivation != QStringLiteral("RisingEdge") && strTriggerActivation != QStringLiteral("FallingEdge")) {
        if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：触发边沿只认 RisingEdge / FallingEdge（当前 %2）").arg(strName, strTriggerActivation);
        return false;
    }
    nTriggerDelayUs = trig.value(QStringLiteral("delayUs")).toInt(0);
    if (nTriggerDelayUs < 0) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：触发延时不得为负（当前 %2 µs）").arg(strName).arg(nTriggerDelayUs); return false; }
    // 20260929 ZJH M9 C6b：IO 触发（只在 Io 模式读；模式切走后这几个键没有意义，不认也不存）。非法值拒绝、不钳位（理由同边沿）
    strIoDevice.clear();
    nIoLine = 0;
    strIoEdge = QStringLiteral("RisingEdge");
    if (trigger == TriggerMode::Io) {
        strIoDevice = trig.value(QStringLiteral("ioDevice")).toString();
        if (strIoDevice.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：IO 触发要指明 IO 设备（trigger.ioDevice）").arg(strName); return false; }
        nIoLine = trig.value(QStringLiteral("ioLine")).toInt(0);
        if (nIoLine < 0) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：IO 输入线号不得为负（当前 %2）").arg(strName).arg(nIoLine); return false; }
        strIoEdge = trig.value(QStringLiteral("ioEdge")).toString(QStringLiteral("RisingEdge"));
        if (strIoEdge != QStringLiteral("RisingEdge") && strIoEdge != QStringLiteral("FallingEdge")) {
            if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：IO 触发沿只认 RisingEdge / FallingEdge（当前 %2）").arg(strName, strIoEdge);
            return false;
        }
    }
    // 20261013 ZJH Q10a-T4 硬触发同步（只在 HardwareSync 模式读）：设备必填、线号 ≥ 0、脉宽 1–1000 ms；非法值拒绝不钳位（理由同边沿）
    strSyncDevice.clear();
    nSyncLine = 0;
    nSyncPulseMs = 5;
    if (trigger == TriggerMode::HwSync) {
        strSyncDevice = trig.value(QStringLiteral("syncDevice")).toString();
        if (strSyncDevice.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：硬触发同步要指明 IO 设备（trigger.syncDevice）").arg(strName); return false; }
        nSyncLine = trig.value(QStringLiteral("syncLine")).toInt(0);
        if (nSyncLine < 0) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：同步输出线号不得为负（当前 %2）").arg(strName).arg(nSyncLine); return false; }
        nSyncPulseMs = trig.value(QStringLiteral("syncPulseMs")).toInt(5);
        if (nSyncPulseMs < 1 || nSyncPulseMs > 1000) {
            if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：同步脉宽要在 1–1000 ms（当前 %2）").arg(strName).arg(nSyncPulseMs);
            return false;
        }
    }
    // 20260929 ZJH M9 C6b：结果信号（outputs 段；没有这个段 = 不出结果信号）
    strOutputDevice.clear();
    nOkLine = -1;
    nNgLine = -1;
    nOutputPulseMs = 50;
    if (o.contains(QStringLiteral("outputs"))) {
        const QJsonObject outs = o.value(QStringLiteral("outputs")).toObject();
        strOutputDevice = outs.value(QStringLiteral("device")).toString();
        nOkLine = outs.value(QStringLiteral("okLine")).toInt(-1);
        nNgLine = outs.value(QStringLiteral("ngLine")).toInt(-1);
        nOutputPulseMs = outs.value(QStringLiteral("pulseMs")).toInt(50);
        if (strOutputDevice.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：结果信号要指明 IO 设备（outputs.device）").arg(strName); return false; }
        if (nOkLine < -1 || nNgLine < -1) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：结果信号线号只认 -1（不接）或 ≥ 0").arg(strName); return false; }
        if (nOkLine < 0 && nNgLine < 0) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：结果信号至少要接 OK 或 NG 一路").arg(strName); return false; }
        if (nOutputPulseMs <= 0) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：结果脉冲宽度要大于 0 ms（当前 %2）").arg(strName).arg(nOutputPulseMs); return false; }
    }
    // 20260929 ZJH M9 C6c：多帧采集（capture.steps；没有这个段 = 普通单帧）。与触发模式、相机共用的交叉约束在绑定校验与装配期查
    vecCaptureSteps.clear();
    if (o.contains(QStringLiteral("capture"))) {
        const QJsonArray arrSteps = o.value(QStringLiteral("capture")).toObject().value(QStringLiteral("steps")).toArray();
        if (arrSteps.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：多帧采集至少要一步（capture.steps）").arg(strName); return false; }
        for (int i = 0; i < arrSteps.size(); ++i) {
            const QJsonObject s = arrSteps.at(i).toObject();
            CaptureStep step;
            const QJsonObject feats = s.value(QStringLiteral("features")).toObject();
            for (auto it = feats.constBegin(); it != feats.constEnd(); ++it) {
                // 结构参数改负载（池只建一次）、触发参数归工位触发配置：都不能逐帧切
                if (isStructuralFeature(it.key()) || isTriggerFeature(it.key())) {
                    if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：多帧采集第 %2 步的相机参数 %3 不能逐帧切换（结构 / 触发参数）").arg(strName).arg(i + 1).arg(it.key());
                    return false;
                }
                step.mapFeatures.insert(it.key(), it.value().toVariant().toString());
            }
            const QJsonObject lights = s.value(QStringLiteral("lights")).toObject();
            for (auto it = lights.constBegin(); it != lights.constEnd(); ++it) {
                const qsizetype nColon = it.key().lastIndexOf(QLatin1Char(':'));   // 「设备:通道」（20260930 ZJH 合 main：与 QString 下标同型）
                bool bOk = false;
                const int nChannel = nColon > 0 ? it.key().mid(nColon + 1).toInt(&bOk) : -1;
                if (nColon <= 0 || !bOk || nChannel < 0) {
                    if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：多帧采集第 %2 步的光源键 %3 要写成「设备:通道」").arg(strName).arg(i + 1).arg(it.key());
                    return false;
                }
                const int nLevel = it.value().toInt(-1);
                if (nLevel < 0 || nLevel > 1000) {
                    if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：多帧采集第 %2 步的光源 %3 亮度 %4 超出 0–1000").arg(strName).arg(i + 1).arg(it.key()).arg(nLevel);
                    return false;
                }
                step.mapLights.insert(it.key(), nLevel);
            }
            vecCaptureSteps << step;
        }
    }
    // 20260903 ZJH 终审 I5：心跳周期是可选键，方案里没写就用结构体默认值（2000 ms），不改变已有方案文件的语义。
    // 下界 100 ms 是硬拒绝而不是钳位：喂狗间隔等于一轮流程耗时，比 100 ms 还短的期望周期在真实工位上一定是配错了，
    // 悄悄改成一个用户没写的数字，只会让「工位一直红着」变成一桩查不出来的悬案
    nHeartbeatMs = o.value(QStringLiteral("heartbeatMs")).toInt(nHeartbeatMs);
    if (nHeartbeatMs < 100) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：heartbeatMs 不得小于 100（当前 %2），喂狗间隔等于一轮流程耗时，周期比节拍短会持续误报").arg(strName).arg(nHeartbeatMs); return false; }
    nBudgetMs = o.value(QStringLiteral("budgetMs")).toInt(0);
    if (nBudgetMs < 0) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：budgetMs 不得为负（当前 %2）").arg(strName).arg(nBudgetMs); return false; }
    const QJsonObject q = o.value(QStringLiteral("queue")).toObject();
    nQueueCapacity = q.value(QStringLiteral("capacity")).toInt(kDefaultFrameQueueCapacity);
    nQueueMaxAgeMs = static_cast<qint64>(q.value(QStringLiteral("maxAgeMs")).toDouble(static_cast<double>(kDefaultFrameMaxAgeMs)));
    const QString strPolicy = q.value(QStringLiteral("policy")).toString(QStringLiteral("DropOldest"));
    if (strPolicy != QStringLiteral("DropOldest")) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：v1 队列策略只支持 DropOldest").arg(strName); return false; }
    if (nQueueCapacity < 1 || nQueueMaxAgeMs < 0) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：队列容量或帧龄非法").arg(strName); return false; }
    strCalibration = o.value(QStringLiteral("calibration")).toString();
    QString strFlowErr;
    if (!flow.fromJson(o.value(QStringLiteral("flow")).toObject(), &strFlowErr)) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1 流程：%2").arg(strName, strFlowErr); return false; }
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
    // 20260929 ZJH M9 C6b：IO 触发的三个键只在 Io 模式写出（别的模式存盘逐字不变）
    if (trigger == TriggerMode::Io) {
        trig.insert(QStringLiteral("ioDevice"), strIoDevice);
        trig.insert(QStringLiteral("ioLine"), nIoLine);
        trig.insert(QStringLiteral("ioEdge"), strIoEdge);
    }
    // 20261013 ZJH Q10a-T4 硬触发同步的三个键只在这个模式写出（别的模式存盘逐字不变）
    if (trigger == TriggerMode::HwSync) {
        trig.insert(QStringLiteral("syncDevice"), strSyncDevice);
        trig.insert(QStringLiteral("syncLine"), nSyncLine);
        trig.insert(QStringLiteral("syncPulseMs"), nSyncPulseMs);
    }
    o.insert(QStringLiteral("trigger"), trig);
    o.insert(QStringLiteral("heartbeatMs"), nHeartbeatMs);   // 20260903 ZJH 终审 I5：始终写出，往返恒等；读回时缺键才用默认值
    o.insert(QStringLiteral("budgetMs"), nBudgetMs);         // 20260903 ZJH 始终写出，往返恒等；读回时缺键才用默认值 0（不限）
    QJsonObject q;
    q.insert(QStringLiteral("capacity"), nQueueCapacity);
    q.insert(QStringLiteral("policy"), QStringLiteral("DropOldest"));
    q.insert(QStringLiteral("maxAgeMs"), static_cast<double>(nQueueMaxAgeMs));
    o.insert(QStringLiteral("queue"), q);
    o.insert(QStringLiteral("calibration"), strCalibration);
    // 20260929 ZJH M9 C6b：结果信号只在配了设备时写出
    if (!strOutputDevice.isEmpty()) {
        QJsonObject outs;
        outs.insert(QStringLiteral("device"), strOutputDevice);
        outs.insert(QStringLiteral("okLine"), nOkLine);
        outs.insert(QStringLiteral("ngLine"), nNgLine);
        outs.insert(QStringLiteral("pulseMs"), nOutputPulseMs);
        o.insert(QStringLiteral("outputs"), outs);
    }
    // 20260929 ZJH M9 C6c：多帧采集只在配了时写出；相机参数存文本（同 cameras.features 的口径）
    if (!vecCaptureSteps.isEmpty()) {
        QJsonArray arrSteps;
        for (const CaptureStep& step : vecCaptureSteps) {
            QJsonObject s, feats, lights;
            for (auto it = step.mapFeatures.constBegin(); it != step.mapFeatures.constEnd(); ++it) feats.insert(it.key(), it.value());
            for (auto it = step.mapLights.constBegin(); it != step.mapLights.constEnd(); ++it) lights.insert(it.key(), it.value());
            if (!feats.isEmpty()) s.insert(QStringLiteral("features"), feats);
            if (!lights.isEmpty()) s.insert(QStringLiteral("lights"), lights);
            arrSteps.push_back(s);
        }
        QJsonObject cap;
        cap.insert(QStringLiteral("steps"), arrSteps);
        o.insert(QStringLiteral("capture"), cap);
    }
    o.insert(QStringLiteral("flow"), flow.toJson());
    return o;
}

}
