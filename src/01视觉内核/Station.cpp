#include "Station.h"
#include "CameraSpec.h"   // 20260929 ZJH M9 C6c：isStructuralFeature / isTriggerFeature（采集步里拒这两类参数）
#include <QJsonArray>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

// 20261031 ZJH 触发模式 → 方案 JSON 里的名字
const char* triggerModeName(TriggerMode mode) {
    switch (mode) {  // 20261031 ZJH 逐个枚举值给固定名字
    case TriggerMode::Continuous: return "Continuous";  // 20261031 ZJH 连续采集
    case TriggerMode::Hardware:   return "Hardware";    // 20261031 ZJH 硬触发
    case TriggerMode::Software:   return "Software";    // 20261031 ZJH 软触发
    case TriggerMode::Comm:       return "Comm";        // 20261031 ZJH 通信触发
    case TriggerMode::Io:         return "Io";   // 20260929 ZJH M9 C6b
    case TriggerMode::HwSync:     return "HardwareSync";   // 20261013 ZJH Q10a-T4
    }
    return "?";  // 20261031 ZJH 不认识的值，理论到不了
}

// 20261031 ZJH 工位触发模式 → 帧上的触发来源标签
abi::TriggerSource triggerSourceOf(TriggerMode mode) {
    switch (mode) {  // 20261031 ZJH 显式逐个映射，不靠两个枚举的数值凑巧对上
    case TriggerMode::Continuous: return abi::TriggerSource::Continuous;  // 20261031 ZJH 连续采集
    case TriggerMode::Hardware:   return abi::TriggerSource::Hardware;    // 20261031 ZJH 硬触发
    case TriggerMode::Software:   return abi::TriggerSource::Software;    // 20261031 ZJH 软触发
    case TriggerMode::Comm:       return abi::TriggerSource::Comm;       // 20261031 ZJH 通信触发
    case TriggerMode::Io:         return abi::TriggerSource::Software;   // 20260929 ZJH M9 C6b：相机侧就是软触发（IO 沿换了个人按），不给算子插件接口加新值
    case TriggerMode::HwSync:     return abi::TriggerSource::Hardware;   // 20261013 ZJH Q10a-T4：帧是硬件线触发出来的（同一根线上的相机同一刻曝光）
    }
    return abi::TriggerSource::Continuous;   // 20260903 ZJH 理论到不了：四个 case 已覆盖全部枚举值，纯粹堵 /W4 C4715
}

// 20261031 ZJH 方案 JSON 里的名字 → 触发模式
bool triggerModeFromName(const QString& strName, TriggerMode* pOut) {
    for (TriggerMode m : {TriggerMode::Continuous, TriggerMode::Hardware, TriggerMode::Software, TriggerMode::Comm, TriggerMode::Io, TriggerMode::HwSync}) {  // 20261031 ZJH 把每个枚举值的名字都比一遍
        if (strName == QLatin1String(triggerModeName(m))) { if (pOut) *pOut = m; return true; }  // 20261031 ZJH 名字对上：写出参并返回真
    }
    return false;  // 20261031 ZJH 一个都对不上：未知模式
}

// 20261031 ZJH 要不要等外部「按一下」才出帧（软触发、IO、硬触发同步）
bool waitsForTrigger(TriggerMode mode) {
    return mode == TriggerMode::Software || mode == TriggerMode::Io || mode == TriggerMode::HwSync;   // 20261013 ZJH Q10a-T4 硬触发同步也等上膛
}

// 20261031 ZJH extra 里有 assembly 对象段即装配工位
bool isAssemblyStation(const StationDef& def) {
    // 20261010 ZJH Q1：装配段必须是对象（写成别的类型的不算，装配器会拒它并点名）
    return def.extra.value(QLatin1String(kAssemblyKey)).isObject();
}

// 20261031 ZJH 位置工位 / 记录工位所属的装配工位名，普通工位返回空
QString assemblyOwnerOf(const StationDef& def) {
    // 20261023 ZJH P2-a1 位置工位：assemblyOwner（同装配库 kPositionOwnerKey，TestSolutionStations 对账）
    const QString strPos = def.extra.value(QStringLiteral("assemblyOwner")).toString();   // 20261023 ZJH 位置工位的所属
    if (!strPos.isEmpty()) return strPos;   // 20261023 ZJH 是位置工位：交回所属装配工位
    // 20261023 ZJH 记录工位：assemblyRecordOwner（同装配库 kRecordOwnerKey）；都没有交回空
    return def.extra.value(QStringLiteral("assemblyRecordOwner")).toString();   // 20261023 ZJH 记录工位的所属（普通工位为空）
}

// 20261111 ZJH P4：相机名规整成标定键（空 / 主相机 = 空串）
QString StationDef::calibKeyOf(const QString& strCamera) const {
    const QString strCam = strCamera.trimmed();   // 20261111 ZJH 去首尾空白
    if (strCam.isEmpty() || strCam == lstCameras.value(0)) return QString();   // 20261111 ZJH 空 / 就是第一台：主相机那一份
    return strCam;   // 20261111 ZJH 其余原名
}

// 20261111 ZJH P4：这台相机的标定文件
QString StationDef::calibrationOf(const QString& strCamera) const {
    const QString strKey = calibKeyOf(strCamera);   // 20261111 ZJH 规整
    return strKey.isEmpty() ? strCalibration : mapCameraCalibrations.value(strKey);   // 20261111 ZJH 主相机 = strCalibration
}

// 20261111 ZJH P4：写这台相机的标定文件（空路径 = 删掉这一份）
void StationDef::setCalibrationOf(const QString& strCamera, const QString& strPath) {
    const QString strKey = calibKeyOf(strCamera);   // 20261111 ZJH 规整
    if (strKey.isEmpty()) { strCalibration = strPath; return; }   // 20261111 ZJH 主相机：写老键
    if (strPath.isEmpty()) mapCameraCalibrations.remove(strKey); else mapCameraCalibrations.insert(strKey, strPath);   // 20261111 ZJH 其余：写 / 删表项
}

// 20261111 ZJH P4 评审 S1：改相机表，标定按名字重新对齐（规则见头文件）
void StationDef::setCameras(const QStringList& lstNew) {
    const QString strOldFirst = lstCameras.value(0);   // 20261111 ZJH 旧的第一台（strCalibration 现在属于它）
    QMap<QString, QString> mapAll = mapCameraCalibrations;   // 20261111 ZJH 相机名 → 标定文件（含主相机那一份）
    const bool bOwnerless = strOldFirst.isEmpty();           // 20261111 ZJH 原来没有相机（读盘工位）：strCalibration 无主，谁当第一台谁接
    if (!bOwnerless && !strCalibration.isEmpty()) mapAll.insert(strOldFirst, strCalibration);   // 20261111 ZJH 旧第一台的标定按名字记下
    lstCameras = lstNew;                               // 20261111 ZJH 换上新相机表
    const QString strNewFirst = lstNew.value(0);       // 20261111 ZJH 新的第一台
    if (!bOwnerless) strCalibration.clear();           // 20261111 ZJH 先清空，下面按新第一台重填
    mapCameraCalibrations = mapAll;                    // 20261111 ZJH 其余按名字留着（被移走的相机也留）
    if (!strNewFirst.isEmpty() && mapAll.contains(strNewFirst)) {   // 20261111 ZJH 新第一台自己有标定：提升成主相机那一份
        strCalibration = mapAll.value(strNewFirst);
        mapCameraCalibrations.remove(strNewFirst);
    }
}

// 20261031 ZJH 从方案 JSON 读一个工位定义，非法值拒收并写原因（不钳位）
bool StationDef::fromJson(const QJsonObject& o, QString* pErr) {
    static const QStringList s_lstKnown = {QStringLiteral("name"), QStringLiteral("executor"), QStringLiteral("cameras"), QStringLiteral("trigger"),  // 20261031 ZJH 本函数认识的顶层键，其余原样进 extra
                                           QStringLiteral("queue"), QStringLiteral("calibration"), QStringLiteral("flow"), QStringLiteral("heartbeatMs"),
                                           QStringLiteral("budgetMs"), QStringLiteral("outputs"),   // 20260929 ZJH M9 C6b：outputs 认识了，不再躺进 extra
                                           QStringLiteral("capture"),   // 20260929 ZJH M9 C6c：capture 认识了，不再躺进 extra
                                           QStringLiteral("cameraCalibrations")};   // 20261111 ZJH P4：其余相机各自的标定文件
    strName = o.value(QStringLiteral("name")).toString();                // 20261031 ZJH 工位名
    if (strName.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位缺 name"); return false; }  // 20261031 ZJH 缺名字：拒收
    strExecutor = o.value(QStringLiteral("executor")).toString(QStringLiteral("local"));  // 20261031 ZJH 执行器，缺键当本机
    lstCameras.clear();  // 20261031 ZJH 先清空相机表再读
    for (const QJsonValue& v : o.value(QStringLiteral("cameras")).toArray()) lstCameras << v.toString();            // 20261031 ZJH 逐个读相机名
    const QJsonObject trig = o.value(QStringLiteral("trigger")).toObject();               // 20261031 ZJH 触发段
    const QString strMode = trig.value(QStringLiteral("mode")).toString(QStringLiteral("Continuous"));              // 20261031 ZJH 触发模式名，缺键当连续采集
    // 20261031 ZJH 触发模式名认不出：拒收并点名
    if (!triggerModeFromName(strMode, &trigger)) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：未知触发模式 %2").arg(strName, strMode); return false; }
    nTriggerTimeoutMs = trig.value(QStringLiteral("timeoutMs")).toInt(500);               // 20261031 ZJH 等帧超时，缺键 500 ms
    // 20261029 ZJH 审核 A2-9：等帧超时 < 1 拒绝并点名（与界面入口 Solution::setStationTrigger 同口径），不钳位——
    // 0 / 负数时截止就是当下或已过，软触发每件一次 pop(50) 落空就判超时（无帧 NG）
    if (nTriggerTimeoutMs < 1) {   // 20261029 ZJH 手改或导入写成 0 / 负数
        if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：触发超时 trigger.timeoutMs 至少 1 ms（当前 %2）").arg(strName).arg(nTriggerTimeoutMs);   // 20261029 ZJH 点名工位与键
        return false;   // 20261029 ZJH 拒收这个工位
    }   // 20261029 ZJH 等帧超时校验到此
    // 20260929 ZJH M9 C4：硬触发边沿与触发延时（缺键 = 上升沿、不延时：老方案语义不变）。非法值拒绝而不是钳位——
    // 边沿写错了，现场表现是「硬触发时有时无」，悄悄改成上升沿只会把配置错误变成一桩查不出来的悬案
    strTriggerActivation = trig.value(QStringLiteral("activation")).toString(QStringLiteral("RisingEdge"));
    if (strTriggerActivation != QStringLiteral("RisingEdge") && strTriggerActivation != QStringLiteral("FallingEdge")) {  // 20261031 ZJH 边沿只认上升沿与下降沿
        if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：触发边沿只认 RisingEdge / FallingEdge（当前 %2）").arg(strName, strTriggerActivation);  // 20261031 ZJH 点名工位与写错的值
        return false;  // 20261031 ZJH 拒收
    }
    nTriggerDelayUs = trig.value(QStringLiteral("delayUs")).toInt(0);  // 20261031 ZJH 触发延时微秒，缺键不延时
    // 20261031 ZJH 延时为负：拒收
    if (nTriggerDelayUs < 0) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：触发延时不得为负（当前 %2 µs）").arg(strName).arg(nTriggerDelayUs); return false; }
    // 20260929 ZJH M9 C6b：IO 触发（只在 Io 模式读；模式切走后这几个键没有意义，不认也不存）。非法值拒绝、不钳位（理由同边沿）
    strIoDevice.clear();
    nIoLine = 0;  // 20261031 ZJH 先复位成缺省，别的模式不留旧值
    strIoEdge = QStringLiteral("RisingEdge");  // 20261031 ZJH 缺省上升沿
    if (trigger == TriggerMode::Io) {          // 20261031 ZJH 只在 IO 触发模式下读 IO 键
        strIoDevice = trig.value(QStringLiteral("ioDevice")).toString();  // 20261031 ZJH IO 设备名
        // 20261031 ZJH 没指明 IO 设备：拒收
        if (strIoDevice.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：IO 触发要指明 IO 设备（trigger.ioDevice）").arg(strName); return false; }
        nIoLine = trig.value(QStringLiteral("ioLine")).toInt(0);          // 20261031 ZJH 输入线号，缺键 0
        // 20261031 ZJH 线号为负：拒收
        if (nIoLine < 0) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：IO 输入线号不得为负（当前 %2）").arg(strName).arg(nIoLine); return false; }
        strIoEdge = trig.value(QStringLiteral("ioEdge")).toString(QStringLiteral("RisingEdge"));  // 20261031 ZJH 输入沿，缺键上升沿
        if (strIoEdge != QStringLiteral("RisingEdge") && strIoEdge != QStringLiteral("FallingEdge")) {  // 20261031 ZJH 输入沿只认上升沿与下降沿
            if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：IO 触发沿只认 RisingEdge / FallingEdge（当前 %2）").arg(strName, strIoEdge);  // 20261031 ZJH 点名工位与写错的值
            return false;  // 20261031 ZJH 拒收
        }
    }
    // 20261013 ZJH Q10a-T4 硬触发同步（只在 HardwareSync 模式读）：设备必填、线号 ≥ 0、脉宽 1–1000 ms；非法值拒绝不钳位（理由同边沿）
    strSyncDevice.clear();
    nSyncLine = 0;  // 20261031 ZJH 先复位成缺省
    nSyncPulseMs = 5;  // 20261031 ZJH 脉宽缺省 5 ms
    if (trigger == TriggerMode::HwSync) {  // 20261031 ZJH 只在硬触发同步模式下读同步键
        strSyncDevice = trig.value(QStringLiteral("syncDevice")).toString();  // 20261031 ZJH 同步输出用的 IO 设备
        // 20261031 ZJH 没指明设备：拒收
        if (strSyncDevice.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：硬触发同步要指明 IO 设备（trigger.syncDevice）").arg(strName); return false; }
        nSyncLine = trig.value(QStringLiteral("syncLine")).toInt(0);          // 20261031 ZJH 输出线号，缺键 0
        // 20261031 ZJH 线号为负：拒收
        if (nSyncLine < 0) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：同步输出线号不得为负（当前 %2）").arg(strName).arg(nSyncLine); return false; }
        nSyncPulseMs = trig.value(QStringLiteral("syncPulseMs")).toInt(5);    // 20261031 ZJH 脉宽，缺键 5 ms
        if (nSyncPulseMs < 1 || nSyncPulseMs > 1000) {                        // 20261031 ZJH 脉宽超出 1–1000 ms
            if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：同步脉宽要在 1–1000 ms（当前 %2）").arg(strName).arg(nSyncPulseMs);  // 20261031 ZJH 点名工位与当前脉宽
            return false;  // 20261031 ZJH 拒收
        }
    }
    // 20260929 ZJH M9 C6b：结果信号（outputs 段；没有这个段 = 不出结果信号）
    strOutputDevice.clear();
    nOkLine = -1;  // 20261031 ZJH 先复位：OK 线不接
    nNgLine = -1;  // 20261031 ZJH NG 线不接
    nOutputPulseMs = 50;  // 20261031 ZJH 脉宽缺省 50 ms
    if (o.contains(QStringLiteral("outputs"))) {  // 20261031 ZJH 有 outputs 段才读结果信号
        const QJsonObject outs = o.value(QStringLiteral("outputs")).toObject();  // 20261031 ZJH 结果信号段
        strOutputDevice = outs.value(QStringLiteral("device")).toString();       // 20261031 ZJH IO 设备名
        nOkLine = outs.value(QStringLiteral("okLine")).toInt(-1);                // 20261031 ZJH OK 线号，缺键不接
        nNgLine = outs.value(QStringLiteral("ngLine")).toInt(-1);                // 20261031 ZJH NG 线号，缺键不接
        nOutputPulseMs = outs.value(QStringLiteral("pulseMs")).toInt(50);        // 20261031 ZJH 脉宽，缺键 50 ms
        // 20261031 ZJH 有结果信号段却没指明设备：拒收
        if (strOutputDevice.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：结果信号要指明 IO 设备（outputs.device）").arg(strName); return false; }
        // 20261031 ZJH 线号只认 -1 或不小于 0
        if (nOkLine < -1 || nNgLine < -1) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：结果信号线号只认 -1（不接）或 ≥ 0").arg(strName); return false; }
        // 20261031 ZJH OK 与 NG 两路一路都没接：拒收
        if (nOkLine < 0 && nNgLine < 0) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：结果信号至少要接 OK 或 NG 一路").arg(strName); return false; }
        // 20261031 ZJH 脉宽不大于 0：拒收
        if (nOutputPulseMs <= 0) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：结果脉冲宽度要大于 0 ms（当前 %2）").arg(strName).arg(nOutputPulseMs); return false; }
    }
    // 20260929 ZJH M9 C6c：多帧采集（capture.steps；没有这个段 = 普通单帧）。与触发模式、相机共用的交叉约束在绑定校验与装配期查
    vecCaptureSteps.clear();
    if (o.contains(QStringLiteral("capture"))) {  // 20261031 ZJH 有 capture 段才读多帧采集
        // 20261031 ZJH 取 capture.steps 数组
        const QJsonArray arrSteps = o.value(QStringLiteral("capture")).toObject().value(QStringLiteral("steps")).toArray();
        // 20261031 ZJH 有段却一步都没有：拒收
        if (arrSteps.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：多帧采集至少要一步（capture.steps）").arg(strName); return false; }
        // 20261031 ZJH 逐步读：每步一组相机参数与光源亮度
        for (int i = 0; i < arrSteps.size(); ++i) {
            const QJsonObject s = arrSteps.at(i).toObject();  // 20261031 ZJH 这一步的 JSON 对象
            CaptureStep step;  // 20261031 ZJH 解析出的这一步
            const QJsonObject feats = s.value(QStringLiteral("features")).toObject();  // 20261031 ZJH 这一步的相机参数
            // 20261031 ZJH 逐个相机参数核对后收下
            for (auto it = feats.constBegin(); it != feats.constEnd(); ++it) {
                // 结构参数改负载（池只建一次）、触发参数归工位触发配置：都不能逐帧切
                if (isStructuralFeature(it.key()) || isTriggerFeature(it.key())) {
                    // 20261031 ZJH 点名哪一步的哪个参数不能逐帧切
                    if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：多帧采集第 %2 步的相机参数 %3 不能逐帧切换（结构 / 触发参数）").arg(strName).arg(i + 1).arg(it.key());
                    return false;  // 20261031 ZJH 拒收
                }
                step.mapFeatures.insert(it.key(), it.value().toVariant().toString());  // 20261031 ZJH 参数值一律存成文本
            }
            const QJsonObject lights = s.value(QStringLiteral("lights")).toObject();   // 20261031 ZJH 这一步的光源亮度
            // 20261031 ZJH 逐个光源键解析「设备:通道」并核亮度
            for (auto it = lights.constBegin(); it != lights.constEnd(); ++it) {
                const qsizetype nColon = it.key().lastIndexOf(QLatin1Char(':'));   // 「设备:通道」（20260930 ZJH 合 main：与 QString 下标同型）
                bool bOk = false;  // 20261031 ZJH 通道号能不能转成整数
                const int nChannel = nColon > 0 ? it.key().mid(nColon + 1).toInt(&bOk) : -1;  // 20261031 ZJH 冒号后面是通道号，没有冒号记 -1
                if (nColon <= 0 || !bOk || nChannel < 0) {  // 20261031 ZJH 没有设备名、通道不是非负整数：键写错了
                    // 20261031 ZJH 点名哪一步的哪个光源键写错
                    if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：多帧采集第 %2 步的光源键 %3 要写成「设备:通道」").arg(strName).arg(i + 1).arg(it.key());
                    return false;  // 20261031 ZJH 拒收
                }
                const int nLevel = it.value().toInt(-1);  // 20261031 ZJH 亮度，缺值或不是整数记 -1
                if (nLevel < 0 || nLevel > 1000) {        // 20261031 ZJH 亮度超出 0–1000
                    // 20261031 ZJH 点名哪一步的哪路光源亮度越界
                    if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：多帧采集第 %2 步的光源 %3 亮度 %4 超出 0–1000").arg(strName).arg(i + 1).arg(it.key()).arg(nLevel);
                    return false;  // 20261031 ZJH 拒收
                }
                step.mapLights.insert(it.key(), nLevel);  // 20261031 ZJH 收下这路光源
            }
            vecCaptureSteps << step;                      // 20261031 ZJH 收下这一步
        }
    }
    // 20260903 ZJH 终审 I5：心跳周期是可选键，方案里没写就用结构体默认值（2000 ms），不改变已有方案文件的语义。
    // 下界 100 ms 是硬拒绝而不是钳位：喂狗间隔等于一轮流程耗时，比 100 ms 还短的期望周期在真实工位上一定是配错了，
    // 悄悄改成一个用户没写的数字，只会让「工位一直红着」变成一桩查不出来的悬案
    nHeartbeatMs = o.value(QStringLiteral("heartbeatMs")).toInt(nHeartbeatMs);
    // 20261031 ZJH 心跳周期小于 100 ms：拒收并说明原因
    if (nHeartbeatMs < 100) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：heartbeatMs 不得小于 100（当前 %2），喂狗间隔等于一轮流程耗时，周期比节拍短会持续误报").arg(strName).arg(nHeartbeatMs); return false; }
    nBudgetMs = o.value(QStringLiteral("budgetMs")).toInt(0);  // 20261031 ZJH 节拍预算，缺键 0 = 不限
    // 20261031 ZJH 预算为负：拒收
    if (nBudgetMs < 0) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：budgetMs 不得为负（当前 %2）").arg(strName).arg(nBudgetMs); return false; }
    const QJsonObject q = o.value(QStringLiteral("queue")).toObject();  // 20261031 ZJH 帧队列段
    nQueueCapacity = q.value(QStringLiteral("capacity")).toInt(kDefaultFrameQueueCapacity);  // 20261031 ZJH 队列容量，缺键用缺省容量
    // 20261031 ZJH 帧最大存放时长（毫秒），JSON 数字按浮点读再转整数
    nQueueMaxAgeMs = static_cast<qint64>(q.value(QStringLiteral("maxAgeMs")).toDouble(static_cast<double>(kDefaultFrameMaxAgeMs)));
    const QString strPolicy = q.value(QStringLiteral("policy")).toString(QStringLiteral("DropOldest"));  // 20261031 ZJH 丢帧策略，缺键当丢最旧
    // 20261031 ZJH v1 只支持丢最旧，其余拒收
    if (strPolicy != QStringLiteral("DropOldest")) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：v1 队列策略只支持 DropOldest").arg(strName); return false; }
    // 20261031 ZJH 容量小于 1 或帧龄为负：拒收
    if (nQueueCapacity < 1 || nQueueMaxAgeMs < 0) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1：队列容量或帧龄非法").arg(strName); return false; }
    strCalibration = o.value(QStringLiteral("calibration")).toString();  // 20261031 ZJH 引用的标定名（20261111 ZJH P4：主相机那一份）
    // 20261111 ZJH P4：其余相机各自的标定文件；键是相机名、值是路径，空路径与主相机键（规整后落在 strCalibration）不收
    mapCameraCalibrations.clear();
    const QJsonObject oCamCal = o.value(QStringLiteral("cameraCalibrations")).toObject();
    for (auto it = oCamCal.constBegin(); it != oCamCal.constEnd(); ++it) {
        const QString strPath = it.value().toString();   // 20261111 ZJH 这台相机的标定文件
        if (!strPath.isEmpty() && !calibKeyOf(it.key()).isEmpty()) mapCameraCalibrations.insert(it.key(), strPath);   // 20261111 ZJH 非主相机才收
    }
    QString strFlowErr;  // 20261031 ZJH 流程解析的错误原因
    // 20261031 ZJH 解析流程，失败时把流程的原因带上工位名
    if (!flow.fromJson(o.value(QStringLiteral("flow")).toObject(), &strFlowErr)) { if (pErr) *pErr = QCoreApplication::translate("Station", "工位 %1 流程：%2").arg(strName, strFlowErr); return false; }
    extra = QJsonObject();  // 20261031 ZJH 先清空 extra 再收集
    // 20261031 ZJH 不认识的顶层键原样收进 extra，存盘写回
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) if (!s_lstKnown.contains(it.key())) extra.insert(it.key(), it.value());
    return true;            // 20261031 ZJH 全部合法
}

// 20261031 ZJH 工位定义写回方案 JSON：先铺 extra 再写已知键
QJsonObject StationDef::toJson() const {
    QJsonObject o = extra;  // 20261031 ZJH 以未知键为底，已知键覆盖在上面
    o.insert(QStringLiteral("name"), strName);  // 20261031 ZJH 工位名
    o.insert(QStringLiteral("executor"), strExecutor);  // 20261031 ZJH 执行器
    QJsonArray arrCams;     // 20261031 ZJH 相机名数组
    for (const QString& s : lstCameras) arrCams.push_back(s);  // 20261031 ZJH 逐个压入相机名
    o.insert(QStringLiteral("cameras"), arrCams);              // 20261031 ZJH 写相机表
    QJsonObject trig;       // 20261031 ZJH 触发段
    trig.insert(QStringLiteral("mode"), QLatin1String(triggerModeName(trigger)));  // 20261031 ZJH 触发模式名
    trig.insert(QStringLiteral("timeoutMs"), nTriggerTimeoutMs);                   // 20261031 ZJH 等帧超时
    // 20260929 ZJH M9 C4：边沿与延时只在不是缺省值时写出——老方案存盘后逐字不变（方案比对、主从流程指纹都不会因此多出差异）
    if (strTriggerActivation != QStringLiteral("RisingEdge")) trig.insert(QStringLiteral("activation"), strTriggerActivation);
    if (nTriggerDelayUs != 0) trig.insert(QStringLiteral("delayUs"), nTriggerDelayUs);  // 20261031 ZJH 延时不是 0 才写
    // 20260929 ZJH M9 C6b：IO 触发的三个键只在 Io 模式写出（别的模式存盘逐字不变）
    if (trigger == TriggerMode::Io) {
        trig.insert(QStringLiteral("ioDevice"), strIoDevice);  // 20261031 ZJH IO 设备名
        trig.insert(QStringLiteral("ioLine"), nIoLine);        // 20261031 ZJH 输入线号
        trig.insert(QStringLiteral("ioEdge"), strIoEdge);      // 20261031 ZJH 输入沿
    }
    // 20261013 ZJH Q10a-T4 硬触发同步的三个键只在这个模式写出（别的模式存盘逐字不变）
    if (trigger == TriggerMode::HwSync) {
        trig.insert(QStringLiteral("syncDevice"), strSyncDevice);  // 20261031 ZJH 同步输出设备
        trig.insert(QStringLiteral("syncLine"), nSyncLine);        // 20261031 ZJH 输出线号
        trig.insert(QStringLiteral("syncPulseMs"), nSyncPulseMs);  // 20261031 ZJH 脉宽
    }
    o.insert(QStringLiteral("trigger"), trig);               // 20261031 ZJH 写触发段
    o.insert(QStringLiteral("heartbeatMs"), nHeartbeatMs);   // 20260903 ZJH 终审 I5：始终写出，往返恒等；读回时缺键才用默认值
    o.insert(QStringLiteral("budgetMs"), nBudgetMs);         // 20260903 ZJH 始终写出，往返恒等；读回时缺键才用默认值 0（不限）
    QJsonObject q;  // 20261031 ZJH 队列段
    q.insert(QStringLiteral("capacity"), nQueueCapacity);    // 20261031 ZJH 容量
    q.insert(QStringLiteral("policy"), QStringLiteral("DropOldest"));  // 20261031 ZJH 策略固定写丢最旧
    q.insert(QStringLiteral("maxAgeMs"), static_cast<double>(nQueueMaxAgeMs));  // 20261031 ZJH 帧龄按浮点写，与读时一致
    o.insert(QStringLiteral("queue"), q);                    // 20261031 ZJH 写队列段
    o.insert(QStringLiteral("calibration"), strCalibration);                    // 20261031 ZJH 标定名
    // 20261111 ZJH P4：其余相机的标定文件只在有时写出（老方案 / 单相机工位存盘逐字节不变）；先清掉 extra 里可能带来的同名旧值
    o.remove(QStringLiteral("cameraCalibrations"));
    if (!mapCameraCalibrations.isEmpty()) {
        QJsonObject oCams;   // 20261111 ZJH 相机 → 路径
        for (auto it = mapCameraCalibrations.constBegin(); it != mapCameraCalibrations.constEnd(); ++it) oCams.insert(it.key(), it.value());
        o.insert(QStringLiteral("cameraCalibrations"), oCams);
    }
    // 20260929 ZJH M9 C6b：结果信号只在配了设备时写出
    if (!strOutputDevice.isEmpty()) {
        QJsonObject outs;  // 20261031 ZJH 结果信号段
        outs.insert(QStringLiteral("device"), strOutputDevice);  // 20261031 ZJH IO 设备名
        outs.insert(QStringLiteral("okLine"), nOkLine);          // 20261031 ZJH OK 线号
        outs.insert(QStringLiteral("ngLine"), nNgLine);          // 20261031 ZJH NG 线号
        outs.insert(QStringLiteral("pulseMs"), nOutputPulseMs);  // 20261031 ZJH 脉宽
        o.insert(QStringLiteral("outputs"), outs);               // 20261031 ZJH 写结果信号段
    }
    // 20260929 ZJH M9 C6c：多帧采集只在配了时写出；相机参数存文本（同 cameras.features 的口径）
    if (!vecCaptureSteps.isEmpty()) {
        QJsonArray arrSteps;  // 20261031 ZJH 步骤数组
        // 20261031 ZJH 逐步写出
        for (const CaptureStep& step : vecCaptureSteps) {
            QJsonObject s, feats, lights;  // 20261031 ZJH 这一步、它的相机参数、它的光源
            // 20261031 ZJH 相机参数逐个写出
            for (auto it = step.mapFeatures.constBegin(); it != step.mapFeatures.constEnd(); ++it) feats.insert(it.key(), it.value());
            // 20261031 ZJH 光源亮度逐个写出
            for (auto it = step.mapLights.constBegin(); it != step.mapLights.constEnd(); ++it) lights.insert(it.key(), it.value());
            if (!feats.isEmpty()) s.insert(QStringLiteral("features"), feats);  // 20261031 ZJH 有参数才写这个键
            if (!lights.isEmpty()) s.insert(QStringLiteral("lights"), lights);  // 20261031 ZJH 有光源才写这个键
            arrSteps.push_back(s);  // 20261031 ZJH 压入这一步
        }
        QJsonObject cap;            // 20261031 ZJH capture 段
        cap.insert(QStringLiteral("steps"), arrSteps);  // 20261031 ZJH 写步骤数组
        o.insert(QStringLiteral("capture"), cap);       // 20261031 ZJH 写 capture 段
    }
    o.insert(QStringLiteral("flow"), flow.toJson());    // 20261031 ZJH 流程
    return o;  // 20261031 ZJH 返回整份工位 JSON
}

}
