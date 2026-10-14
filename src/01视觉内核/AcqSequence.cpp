#include "AcqSequence.h"
#include "CameraSpec.h"   // 20261014 ZJH isStructuralFeature / isTriggerFeature：与相机参数在线写入同一口径
#include "IoAbi.h"        // 20261014 ZJH QUARTZ_IO_LIGHT_MAX：亮度上限与 IO 插件同一出处
#include "Solution.h"     // 20261014 ZJH 方案的相机段、IO 段、采集段
#include <QCoreApplication>   // 20261014 ZJH 界面文字的翻译（QCoreApplication::translate）
#include <QJsonArray>
#include <QPair>
#include <climits>   // 20261014 ZJH INT_MIN / INT_MAX：整数属性的范围
#include <cmath>     // 20261014 ZJH std::floor：判整数

namespace quartz::vision {

namespace {

// 20261014 ZJH 动作种类与写法的对照（MERLIC v2 四种 + Quartz 扩展 SetLight）
struct ActionKeyRow {
    AcqActionType eType;   // 种类
    const char*   pszKey;  // 文件里的 Type 写法
};
constexpr ActionKeyRow s_arrActionKeys[] = {
    {AcqActionType::AcquireImage, "AcquireImage"},
    {AcqActionType::SetParameter, "SetParameter"},
    {AcqActionType::Delay, "Delay"},
    {AcqActionType::Barrier, "Barrier"},
    {AcqActionType::SetLight, "SetLight"},
};

constexpr int s_nDelayMaxMs = 10000;   // 20261014 ZJH 延时上限（设计 §2 第 5 类）：再长就是方案写错了，整拍超时也兜不住
constexpr int s_nLightMax = QUARTZ_IO_LIGHT_MAX;   // 20261014 ZJH 亮度上限（IoDevice::setLight 的 0..QUARTZ_IO_LIGHT_MAX）

// 20261014 ZJH 解析失败：写原因、返回假（一行收尾）
bool fail(QString* pErr, const QString& strText) {
    if (pErr) *pErr = strText;   // 20261014 ZJH 调用方要原因才写
    return false;                // 20261014 ZJH 统一返回假
}

// 20261014 ZJH 只许出现这几个键：认不得的键拒并点名（拼错的可选键如 ExcludeFromRolback 若被忽略，会悄悄改变回滚行为）
bool onlyKeys(const QJsonObject& o, const QStringList& lstAllowed, const QString& strPath, QString* pErr) {
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {   // 20261014 ZJH 逐键看
        if (!lstAllowed.contains(it.key())) {                    // 20261014 ZJH 认不得
            return fail(pErr, QCoreApplication::translate("AcqSequence", "%1 里有认不得的键 %2（只认 %3）").arg(strPath, it.key(), lstAllowed.join(QStringLiteral(" / "))));
        }
    }
    return true;   // 20261014 ZJH 全认得
}

// 20261014 ZJH 必填字符串属性
bool takeString(const QJsonObject& o, const QString& strKey, const QString& strPath, QString* pOut, QString* pErr) {
    const QJsonValue v = o.value(strKey);   // 20261014 ZJH 取值（缺键 = undefined，同样不是字符串）
    if (!v.isString()) return fail(pErr, QCoreApplication::translate("AcqSequence", "%1.%2 必须是字符串").arg(strPath, strKey));
    *pOut = v.toString();                   // 20261014 ZJH 收下
    return true;                            // 20261014 ZJH 成功
}

// 20261014 ZJH 必填整数属性：JSON 数字、没有小数、在 int 范围内（范围规则另在校验里点名）
bool takeInt(const QJsonObject& o, const QString& strKey, const QString& strPath, int* pOut, QString* pErr) {
    const QJsonValue v = o.value(strKey);   // 20261014 ZJH 取值
    const double d = v.toDouble();          // 20261014 ZJH 非数字时为 0，下一行先判 isDouble
    if (!v.isDouble() || std::floor(d) != d || d < static_cast<double>(INT_MIN) || d > static_cast<double>(INT_MAX)) {
        return fail(pErr, QCoreApplication::translate("AcqSequence", "%1.%2 必须是整数").arg(strPath, strKey));
    }
    *pOut = static_cast<int>(d);            // 20261014 ZJH 收下
    return true;                            // 20261014 ZJH 成功
}

// 20261014 ZJH 可选布尔属性（缺键保持缺省）
bool takeOptBool(const QJsonObject& o, const QString& strKey, const QString& strPath, bool* pOut, QString* pErr) {
    if (!o.contains(strKey)) return true;   // 20261014 ZJH 没写：用缺省
    const QJsonValue v = o.value(strKey);   // 20261014 ZJH 取值
    if (!v.isBool()) return fail(pErr, QCoreApplication::translate("AcqSequence", "%1.%2 必须是 true / false").arg(strPath, strKey));
    *pOut = v.toBool();                     // 20261014 ZJH 收下
    return true;                            // 20261014 ZJH 成功
}

// 20261014 ZJH 参数值转下发文本：同相机 features 的口径（字符串原样、布尔 true / false、数字 'g' 15 位——1000.0 写 "1000"）
bool paramValueToString(const QJsonValue& v, QString* pOut) {
    if (v.isString()) { *pOut = v.toString(); return true; }                                                    // 20261014 ZJH 字符串原样
    if (v.isBool()) { *pOut = v.toBool() ? QStringLiteral("true") : QStringLiteral("false"); return true; }    // 20261014 ZJH 布尔字面量
    if (v.isDouble()) { *pOut = QString::number(v.toDouble(), 'g', 15); return true; }                         // 20261014 ZJH 数字去多余零与指数
    return false;                                                                                               // 20261014 ZJH 对象 / 数组 / null 不是参数值
}

// 20261014 ZJH 读一个动作（strPath = Lanes[i].Actions[j]）
bool parseAction(const QJsonObject& o, const QString& strPath, AcqAction* pOut, QString* pErr) {
    if (!onlyKeys(o, {QStringLiteral("Type"), QStringLiteral("Attributes")}, strPath, pErr)) return false;   // 20261014 ZJH 动作只有两个键
    QString strType;                                                                                          // 20261014 ZJH 种类写法
    if (!takeString(o, QStringLiteral("Type"), strPath, &strType, pErr)) return false;
    AcqAction act;                                                                                            // 20261014 ZJH 局部装好再整体交回
    bool bKnown = false;                                                                                      // 20261014 ZJH 认不认得
    for (const ActionKeyRow& row : s_arrActionKeys) {                                                         // 20261014 ZJH 查对照表
        if (strType == QLatin1String(row.pszKey)) { act.eType = row.eType; bKnown = true; break; }
    }
    if (!bKnown) {   // 20261014 ZJH 认不得的动作拒（不忽略：忽略一个动作会悄悄改变时序）
        return fail(pErr, QCoreApplication::translate("AcqSequence", "%1.Type 认不得：%2（只认 AcquireImage / SetParameter / Delay / Barrier / SetLight）").arg(strPath, strType));
    }
    const QJsonValue vAttrs = o.value(QStringLiteral("Attributes"));   // 20261014 ZJH 属性（缺了按空对象，必填属性会点名缺失）
    if (!vAttrs.isUndefined() && !vAttrs.isObject()) return fail(pErr, QCoreApplication::translate("AcqSequence", "%1.Attributes 必须是对象").arg(strPath));
    const QJsonObject attrs = vAttrs.toObject();                       // 20261014 ZJH 属性对象
    const QString strAt = strPath + QStringLiteral(".Attributes");     // 20261014 ZJH 属性的路径
    switch (act.eType) {                                               // 20261014 ZJH 按种类读属性
    case AcqActionType::AcquireImage:                                  // 20261014 ZJH 采图：图像名
        if (!onlyKeys(attrs, {QStringLiteral("ImageName")}, strAt, pErr)) return false;
        if (!takeString(attrs, QStringLiteral("ImageName"), strAt, &act.strImage, pErr)) return false;
        break;
    case AcqActionType::SetParameter: {                                // 20261014 ZJH 写参数：名、值、是否排除回滚
        if (!onlyKeys(attrs, {QStringLiteral("ParameterName"), QStringLiteral("ParameterValue"), QStringLiteral("ExcludeFromRollback")}, strAt, pErr)) return false;
        if (!takeString(attrs, QStringLiteral("ParameterName"), strAt, &act.strParam, pErr)) return false;
        act.jvValue = attrs.value(QStringLiteral("ParameterValue"));   // 20261014 ZJH 原样值（写回照原类型）
        if (!paramValueToString(act.jvValue, &act.strValue)) {         // 20261014 ZJH 转不成文本 = 缺了或类型不对
            return fail(pErr, QCoreApplication::translate("AcqSequence", "%1.ParameterValue 必须是字符串 / 数字 / 布尔").arg(strAt));
        }
        if (!takeOptBool(attrs, QStringLiteral("ExcludeFromRollback"), strAt, &act.bNoRollback, pErr)) return false;
        break;
    }
    case AcqActionType::Delay:                                         // 20261014 ZJH 延时：毫秒
        if (!onlyKeys(attrs, {QStringLiteral("Milliseconds")}, strAt, pErr)) return false;
        if (!takeInt(attrs, QStringLiteral("Milliseconds"), strAt, &act.nDelayMs, pErr)) return false;
        break;
    case AcqActionType::Barrier:                                       // 20261014 ZJH 屏障：名字
        if (!onlyKeys(attrs, {QStringLiteral("BarrierName")}, strAt, pErr)) return false;
        if (!takeString(attrs, QStringLiteral("BarrierName"), strAt, &act.strBarrier, pErr)) return false;
        break;
    case AcqActionType::SetLight:                                      // 20261014 ZJH 光源：通道、亮度、是否排除回滚
        if (!onlyKeys(attrs, {QStringLiteral("Channel"), QStringLiteral("Level"), QStringLiteral("ExcludeFromRollback")}, strAt, pErr)) return false;
        if (!takeInt(attrs, QStringLiteral("Channel"), strAt, &act.nChannel, pErr)) return false;
        if (!takeInt(attrs, QStringLiteral("Level"), strAt, &act.nLevel, pErr)) return false;
        if (!takeOptBool(attrs, QStringLiteral("ExcludeFromRollback"), strAt, &act.bNoRollback, pErr)) return false;
        break;
    }
    *pOut = act;   // 20261014 ZJH 全部读通才交回
    return true;   // 20261014 ZJH 成功
}

// 20261014 ZJH 读一条通道（strPath = Lanes[i]）
bool parseLane(const QJsonObject& o, const QString& strPath, AcqLane* pOut, QString* pErr) {
    if (!onlyKeys(o, {QStringLiteral("DeviceType"), QStringLiteral("DeviceId"), QStringLiteral("AlternativeParameterSet"), QStringLiteral("Actions")}, strPath, pErr)) return false;
    AcqLane lane;                                                                       // 20261014 ZJH 局部装好再整体交回
    QString strType;                                                                    // 20261014 ZJH 设备种类写法
    if (!takeString(o, QStringLiteral("DeviceType"), strPath, &strType, pErr)) return false;
    if (strType == QStringLiteral("ImageSource")) {                                     // 20261014 ZJH 相机（MERLIC 唯一的种类）
        lane.eDevice = AcqDeviceType::ImageSource;
    } else if (strType == QStringLiteral("Io")) {                                       // 20261014 ZJH Quartz 扩展：IO / 光源设备
        lane.eDevice = AcqDeviceType::Io;
    } else {                                                                            // 20261014 ZJH 认不得
        return fail(pErr, QCoreApplication::translate("AcqSequence", "%1.DeviceType 认不得：%2（只认 ImageSource / Io）").arg(strPath, strType));
    }
    if (!takeString(o, QStringLiteral("DeviceId"), strPath, &lane.strDevice, pErr)) return false;   // 20261014 ZJH 设备名（空名留给校验点名）
    const QJsonValue vSet = o.value(QStringLiteral("AlternativeParameterSet"));        // 20261014 ZJH 备选参数集
    if (vSet.isString()) {                                                              // 20261014 ZJH 给了集名
        lane.strParamSet = vSet.toString();
    } else if (!vSet.isUndefined() && !vSet.isNull()) {                                 // 20261014 ZJH 缺或 null = 主参数集；其余类型拒
        return fail(pErr, QCoreApplication::translate("AcqSequence", "%1.AlternativeParameterSet 必须是字符串或 null").arg(strPath));
    }
    const QJsonValue vActs = o.value(QStringLiteral("Actions"));                        // 20261014 ZJH 动作数组（必填，可以空——空的留给校验点名）
    if (!vActs.isArray()) return fail(pErr, QCoreApplication::translate("AcqSequence", "%1.Actions 必须是数组").arg(strPath));
    const QJsonArray arr = vActs.toArray();                                             // 20261014 ZJH 动作数组
    for (int j = 0; j < arr.size(); ++j) {                                              // 20261014 ZJH 逐个动作，顺序保持
        const QString strAct = QStringLiteral("%1.Actions[%2]").arg(strPath).arg(j);    // 20261014 ZJH 动作路径（下标从 0 起）
        if (!arr.at(j).isObject()) return fail(pErr, QCoreApplication::translate("AcqSequence", "%1 必须是对象").arg(strAct));
        AcqAction act;                                                                  // 20261014 ZJH 一个动作
        if (!parseAction(arr.at(j).toObject(), strAct, &act, pErr)) return false;
        lane.vecActions << act;
    }
    *pOut = lane;   // 20261014 ZJH 全部读通才交回
    return true;    // 20261014 ZJH 成功
}

}   // namespace

// 20261014 ZJH 通道的称呼：见头文件
QString acqLaneLabel(int nLane, const AcqLane& lane) {
    const QString strDev = lane.strDevice.isEmpty() ? QCoreApplication::translate("AcqSequence", "无设备名") : lane.strDevice;   // 20261014 ZJH 空名也要能认出是哪条
    return QCoreApplication::translate("AcqSequence", "通道 %1（%2）").arg(nLane + 1).arg(strDev);
}

// 20261014 ZJH 动作的称呼：见头文件
QString acqActionLabel(int nLane, const AcqLane& lane, int nAct) {
    return QCoreApplication::translate("AcqSequence", "%1动作 %2（%3）").arg(acqLaneLabel(nLane, lane)).arg(nAct + 1).arg(acqActionTypeKey(lane.vecActions[nAct].eType));
}

namespace {

// 20261014 ZJH 一个参数名能不能在序列里改：结构参数（改了要重建相机）与触发参数（归工位触发配置）不行；能改返回空，不能改返回原因
QString paramForbiddenWhy(const QString& strParam) {
    if (isStructuralFeature(strParam)) {   // 20261014 ZJH 像素格式 / ROI / 合并抽样：池只建一次
        return QCoreApplication::translate("AcqSequence", "%1 是结构参数（像素格式 / ROI / 合并抽样，改了要重建相机），序列里不能改").arg(strParam);
    }
    if (isTriggerFeature(strParam)) {      // 20261014 ZJH 触发参数：归工位触发配置，装配层起流时统一下发
        return QCoreApplication::translate("AcqSequence", "%1 是触发参数（归工位触发配置），序列里不能改").arg(strParam);
    }
    return QString();                      // 20261014 ZJH 可以改
}

}   // namespace

QString acqActionTypeKey(AcqActionType eType) {
    for (const ActionKeyRow& row : s_arrActionKeys) {               // 20261014 ZJH 查对照表
        if (row.eType == eType) return QLatin1String(row.pszKey);   // 20261014 ZJH 找到：返回写法
    }
    return QString();                                               // 20261014 ZJH 表外值（不会出现）
}

bool acqSequenceFromJson(const QString& strName, const QJsonObject& o, AcqSequence* pOut, QString* pErr) {
    if (!pOut) return fail(pErr, QCoreApplication::translate("AcqSequence", "pOut 为空"));   // 20261014 ZJH 防空输出
    AcqSequence seq;                                    // 20261014 ZJH 局部装好再整体交回
    seq.strName = strName;                              // 20261014 ZJH 序列名来自调用方（方案里的键 / 导入的文件名）
    QString strInner;                                   // 20261014 ZJH 内层原因（外面统一加序列名）
    const auto fnFail = [&](const QString& strWhy) {    // 20261014 ZJH 报错带上序列名
        return fail(pErr, QCoreApplication::translate("AcqSequence", "采集序列「%1」：%2").arg(strName, strWhy));
    };
    const QJsonValue vVer = o.value(QStringLiteral("Version"));   // 20261014 ZJH 文件版本（可不写）
    if (!vVer.isUndefined()) {                                    // 20261014 ZJH 写了就要主版本 2
        bool bOk = false;                                         // 20261014 ZJH 主版本读不读得出
        int nMajor = 0;                                           // 20261014 ZJH 主版本
        QString strVer;                                           // 20261014 ZJH 版本文字（报错与写回用）
        if (vVer.isString()) {                                    // 20261014 ZJH MERLIC 写法 "2.0"
            strVer = vVer.toString();
            nMajor = strVer.section(QLatin1Char('.'), 0, 0).toInt(&bOk);
        } else if (vVer.isDouble()) {                             // 20261014 ZJH 手写成数字 2 / 2.0 也认
            strVer = QString::number(vVer.toDouble(), 'f', 1);
            nMajor = static_cast<int>(std::floor(vVer.toDouble()));
            bOk = true;
        }
        if (!bOk || nMajor != 2) {                                // 20261014 ZJH 只认主版本 2（MERLIC 5.x 的版本 1 要先在 MERLIC 里升级）
            return fnFail(QCoreApplication::translate("AcqSequence", "Version %1 不认得：只认主版本 2（MERLIC 26.03 的序列文件；MERLIC 5.x 的版本 1 文件先用 MERLIC 打开升级）")
                              .arg(strVer.isEmpty() ? QStringLiteral("?") : strVer));
        }
        seq.strVersion = strVer;                                  // 20261014 ZJH 原样留（2.1 之类写回不变）
    }
    const QJsonValue vLanes = o.value(QStringLiteral("Lanes"));   // 20261014 ZJH 通道数组（必填）
    if (!vLanes.isArray()) return fnFail(QCoreApplication::translate("AcqSequence", "Lanes 缺失或不是数组"));
    const QJsonArray arr = vLanes.toArray();                      // 20261014 ZJH 通道数组
    for (int i = 0; i < arr.size(); ++i) {                        // 20261014 ZJH 逐条通道，顺序保持
        const QString strLane = QStringLiteral("Lanes[%1]").arg(i);   // 20261014 ZJH 通道路径（下标从 0 起）
        if (!arr.at(i).isObject()) return fnFail(QCoreApplication::translate("AcqSequence", "%1 必须是对象").arg(strLane));
        AcqLane lane;                                             // 20261014 ZJH 一条通道
        if (!parseLane(arr.at(i).toObject(), strLane, &lane, &strInner)) return fnFail(strInner);
        seq.vecLanes << lane;
    }
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {    // 20261014 ZJH 顶层其余键（$schema 等）原样留
        if (it.key() != QStringLiteral("Version") && it.key() != QStringLiteral("Lanes")) seq.extra.insert(it.key(), it.value());
    }
    *pOut = seq;   // 20261014 ZJH 全部读通才交回
    return true;   // 20261014 ZJH 成功
}

QJsonObject acqSequenceToJson(const AcqSequence& seq) {
    QJsonObject o = seq.extra;                                                                    // 20261014 ZJH 先放顶层原样键
    o.insert(QStringLiteral("Version"), seq.strVersion.isEmpty() ? QStringLiteral("2.0") : seq.strVersion);   // 20261014 ZJH 版本
    QJsonArray arrLanes;                                                                          // 20261014 ZJH 通道
    for (const AcqLane& lane : seq.vecLanes) {                                                    // 20261014 ZJH 逐条通道
        QJsonObject l;                                                                            // 20261014 ZJH 一条通道
        const bool bIo = lane.eDevice == AcqDeviceType::Io;                                       // 20261014 ZJH 是不是 IO 通道
        l.insert(QStringLiteral("DeviceType"), bIo ? QStringLiteral("Io") : QStringLiteral("ImageSource"));
        l.insert(QStringLiteral("DeviceId"), lane.strDevice);
        if (!lane.strParamSet.isEmpty()) {                                                        // 20261014 ZJH 有备选参数集：写名字
            l.insert(QStringLiteral("AlternativeParameterSet"), lane.strParamSet);
        } else if (!bIo) {                                                                        // 20261014 ZJH 相机通道照 MERLIC 写 null（主参数集）
            l.insert(QStringLiteral("AlternativeParameterSet"), QJsonValue(QJsonValue::Null));
        }
        QJsonArray arrActs;                                                                       // 20261014 ZJH 动作
        for (const AcqAction& a : lane.vecActions) {                                              // 20261014 ZJH 逐个动作
            QJsonObject at;                                                                       // 20261014 ZJH 属性
            switch (a.eType) {                                                                    // 20261014 ZJH 按种类写属性
            case AcqActionType::AcquireImage:
                at.insert(QStringLiteral("ImageName"), a.strImage);
                break;
            case AcqActionType::SetParameter:
                at.insert(QStringLiteral("ParameterName"), a.strParam);
                // 20261014 ZJH 读进来的照原类型写；代码拼的（QJsonValue 缺省构造是 null，不是 undefined）写文本——读入时 null 已被拒，不会混淆
                at.insert(QStringLiteral("ParameterValue"), (a.jvValue.isUndefined() || a.jvValue.isNull()) ? QJsonValue(a.strValue) : a.jvValue);
                if (a.bNoRollback) at.insert(QStringLiteral("ExcludeFromRollback"), true);   // 20261014 ZJH 可选键只在有时写
                break;
            case AcqActionType::Delay:
                at.insert(QStringLiteral("Milliseconds"), a.nDelayMs);
                break;
            case AcqActionType::Barrier:
                at.insert(QStringLiteral("BarrierName"), a.strBarrier);
                break;
            case AcqActionType::SetLight:
                at.insert(QStringLiteral("Channel"), a.nChannel);
                at.insert(QStringLiteral("Level"), a.nLevel);
                if (a.bNoRollback) at.insert(QStringLiteral("ExcludeFromRollback"), true);   // 20261014 ZJH 同上
                break;
            }
            QJsonObject ja;                                                                       // 20261014 ZJH 一个动作
            ja.insert(QStringLiteral("Type"), acqActionTypeKey(a.eType));
            ja.insert(QStringLiteral("Attributes"), at);
            arrActs.push_back(ja);
        }
        l.insert(QStringLiteral("Actions"), arrActs);
        arrLanes.push_back(l);
    }
    o.insert(QStringLiteral("Lanes"), arrLanes);
    return o;   // 20261014 ZJH 交回
}

AcqCheckContext acqCheckContextOf(const Solution& sol) {
    AcqCheckContext ctx;                                                  // 20261014 ZJH 新上下文
    ctx.lstCameras = sol.cameras.keys();                                  // 20261014 ZJH 相机名（QJsonObject 的键有序）
    for (auto it = sol.cameras.constBegin(); it != sol.cameras.constEnd(); ++it) {   // 20261014 ZJH 逐台相机取参数集
        const QJsonObject sets = it.value().toObject().value(QStringLiteral("paramSets")).toObject();   // 20261014 ZJH 类型不对按没有（装配期 CameraSpec 会点名）
        for (auto s = sets.constBegin(); s != sets.constEnd(); ++s) {    // 20261014 ZJH 逐个参数集
            ctx.mapParamSets[it.key()][s.key()] = s.value().toObject().keys();
        }
    }
    ctx.lstIoDevices = sol.ioDeviceNames();                               // 20261014 ZJH IO 设备名
    return ctx;                                                           // 20261014 ZJH 交回
}

bool acqBarrierDeadlock(const AcqSequence& seq, QString* pWhy) {
    const int nLanes = static_cast<int>(seq.vecLanes.size());              // 20261014 ZJH 通道数
    QVector<QStringList> vecBarriers(nLanes);                              // 20261014 ZJH 每条通道只看屏障名的先后
    for (int i = 0; i < nLanes; ++i) {                                     // 20261014 ZJH 逐条通道抽屏障
        for (const AcqAction& a : seq.vecLanes[i].vecActions) {
            if (a.eType == AcqActionType::Barrier) vecBarriers[i] << a.strBarrier;
        }
    }
    // 20261014 ZJH ① 同名屏障在含它的各通道里出现次数要相同：第 k 次会合配第 k 次，次数不等时多出来的那次永远等不到人
    QMap<QString, QVector<QPair<int, int>>> mapCounts;                     // 20261014 ZJH 屏障名 →（通道下标, 次数）
    for (int i = 0; i < nLanes; ++i) {                                     // 20261014 ZJH 逐条通道数次数
        QMap<QString, int> mapLane;                                        // 20261014 ZJH 本通道各屏障名的次数
        for (const QString& strName : vecBarriers[i]) ++mapLane[strName];
        for (auto it = mapLane.constBegin(); it != mapLane.constEnd(); ++it) mapCounts[it.key()] << qMakePair(i, it.value());
    }
    QStringList lstWhy;                                                    // 20261014 ZJH 原因
    for (auto it = mapCounts.constBegin(); it != mapCounts.constEnd(); ++it) {   // 20261014 ZJH 逐个屏障名比次数
        bool bSame = true;                                                 // 20261014 ZJH 次数是否都相同
        QStringList lstCounts;                                             // 20261014 ZJH 各通道次数（报给人看）
        for (const auto& pr : it.value()) {
            bSame = bSame && pr.second == it.value().front().second;
            lstCounts << QCoreApplication::translate("AcqSequence", "%1 %2 次").arg(acqLaneLabel(pr.first, seq.vecLanes[pr.first])).arg(pr.second);
        }
        if (!bSame) {                                                      // 20261014 ZJH 次数不等
            lstWhy << QCoreApplication::translate("AcqSequence", "屏障「%1」在各通道出现的次数不同（%2）").arg(it.key(), lstCounts.join(QCoreApplication::translate("AcqSequence", "，")));
        }
    }
    if (!lstWhy.isEmpty()) {                                               // 20261014 ZJH 次数不等就是死锁，不必再模拟
        if (pWhy) *pWhy = lstWhy.join(QCoreApplication::translate("AcqSequence", "；"));
        return true;
    }
    // 20261014 ZJH ② 模拟放行：某屏障名在全部还含它的通道里都排在最前，就一起放行；反复放到放不动
    QVector<int> vecPos(nLanes, 0);                                        // 20261014 ZJH 每条通道走到第几个屏障
    bool bProgress = true;                                                 // 20261014 ZJH 上一轮有没有放行
    while (bProgress) {                                                    // 20261014 ZJH 每轮至少放行一个，总轮数不超过屏障总数
        bProgress = false;
        for (int i = 0; i < nLanes && !bProgress; ++i) {                   // 20261014 ZJH 找一个能放的屏障名
            if (vecPos[i] >= vecBarriers[i].size()) continue;              // 20261014 ZJH 这条通道已走完屏障
            const QString strName = vecBarriers[i][vecPos[i]];             // 20261014 ZJH 它排在最前的屏障
            bool bAllFront = true;                                         // 20261014 ZJH 还含它的通道是否都排它在最前
            for (int j = 0; j < nLanes && bAllFront; ++j) {
                if (vecBarriers[j].indexOf(strName, vecPos[j]) >= 0 && vecBarriers[j][vecPos[j]] != strName) bAllFront = false;
            }
            if (!bAllFront) continue;                                      // 20261014 ZJH 有通道还要先过别的屏障
            for (int j = 0; j < nLanes; ++j) {                             // 20261014 ZJH 一起放行
                if (vecPos[j] < vecBarriers[j].size() && vecBarriers[j][vecPos[j]] == strName) ++vecPos[j];
            }
            bProgress = true;
        }
    }
    QStringList lstStuck;                                                  // 20261014 ZJH 卡住的通道
    for (int i = 0; i < nLanes; ++i) {
        if (vecPos[i] < vecBarriers[i].size()) {
            lstStuck << QCoreApplication::translate("AcqSequence", "%1停在屏障「%2」").arg(acqLaneLabel(i, seq.vecLanes[i]), vecBarriers[i][vecPos[i]]);
        }
    }
    if (lstStuck.isEmpty()) return false;                                  // 20261014 ZJH 全部放得开：不死锁
    if (pWhy) *pWhy = lstStuck.join(QCoreApplication::translate("AcqSequence", "；"));   // 20261014 ZJH 点名卡在哪
    return true;                                                           // 20261014 ZJH 死锁
}

QStringList acqSequenceProblems(const AcqSequence& seq, const AcqCheckContext& ctx) {
    QStringList lst;                                                       // 20261014 ZJH 全部问题
    if (seq.vecLanes.isEmpty()) {                                          // 20261014 ZJH 第 1 类：没有通道
        lst << QCoreApplication::translate("AcqSequence", "序列没有通道");
        return lst;                                                        // 20261014 ZJH 没有通道就没有别的可查
    }
    QMap<QString, int> mapDevice;                                          // 20261014 ZJH 「种类|设备名」→ 第一次出现的通道下标（查同一设备两条通道）
    QMap<QString, QPair<int, int>> mapImage;                               // 20261014 ZJH 图像名 → 第一次出现的（通道, 动作）
    for (int i = 0; i < seq.vecLanes.size(); ++i) {                        // 20261014 ZJH 逐条通道
        const AcqLane& lane = seq.vecLanes[i];
        const bool bIo = lane.eDevice == AcqDeviceType::Io;                // 20261014 ZJH 是不是 IO 通道
        const QString strLane = acqLaneLabel(i, lane);                        // 20261014 ZJH 通道称呼
        // 20261014 ZJH 第 1 类：设备
        if (lane.strDevice.isEmpty()) {                                    // 20261014 ZJH 没写设备名
            lst << QCoreApplication::translate("AcqSequence", "%1没有设备名").arg(strLane);
        } else if (!bIo && !ctx.lstCameras.contains(lane.strDevice)) {     // 20261014 ZJH 相机不在方案 cameras 段
            lst << QCoreApplication::translate("AcqSequence", "%1：相机「%2」不在方案里").arg(strLane, lane.strDevice);
        } else if (bIo && !ctx.lstIoDevices.contains(lane.strDevice)) {    // 20261014 ZJH IO 设备不在方案 io.devices
            lst << QCoreApplication::translate("AcqSequence", "%1：IO 设备「%2」不在方案里").arg(strLane, lane.strDevice);
        }
        if (!lane.strDevice.isEmpty()) {                                   // 20261014 ZJH 同一台设备两条通道（每台设备同一时刻只许一条线程戳）
            const QString strKey = QString::number(static_cast<int>(lane.eDevice)) + QLatin1Char('|') + lane.strDevice;   // 20261014 ZJH 相机与 IO 设备各算各的名字空间
            if (mapDevice.contains(strKey)) {
                lst << QCoreApplication::translate("AcqSequence", "%1与通道 %2 是同一台设备「%3」（一台设备只能有一条通道）").arg(strLane).arg(mapDevice.value(strKey) + 1).arg(lane.strDevice);
            } else {
                mapDevice.insert(strKey, i);
            }
        }
        if (lane.vecActions.isEmpty()) {                                   // 20261014 ZJH 通道没有动作
            lst << QCoreApplication::translate("AcqSequence", "%1没有动作").arg(strLane);
        }
        // 20261014 ZJH 第 4 类：参数集（第 3 类的集内参数一并查）
        if (!lane.strParamSet.isEmpty()) {
            if (bIo) {                                                     // 20261014 ZJH IO 设备没有参数集
                lst << QCoreApplication::translate("AcqSequence", "%1：IO 通道不能用参数集「%2」").arg(strLane, lane.strParamSet);
            } else if (!ctx.mapParamSets.value(lane.strDevice).contains(lane.strParamSet)) {   // 20261014 ZJH 这台相机上没有这个集
                lst << QCoreApplication::translate("AcqSequence", "%1：参数集「%2」在相机「%3」上没有").arg(strLane, lane.strParamSet, lane.strDevice);
            } else {                                                       // 20261014 ZJH 集在：集里的参数也不许是结构 / 触发参数
                for (const QString& strParam : ctx.mapParamSets.value(lane.strDevice).value(lane.strParamSet)) {
                    const QString strWhy = paramForbiddenWhy(strParam);
                    if (!strWhy.isEmpty()) lst << QCoreApplication::translate("AcqSequence", "%1：参数集「%2」里的 %3").arg(strLane, lane.strParamSet, strWhy);
                }
            }
        }
        for (int j = 0; j < lane.vecActions.size(); ++j) {                 // 20261014 ZJH 逐个动作
            const AcqAction& a = lane.vecActions[j];
            const QString strAct = acqActionLabel(i, lane, j);                // 20261014 ZJH 动作称呼
            switch (a.eType) {
            case AcqActionType::AcquireImage:                              // 20261014 ZJH 第 2 类：图像名
                if (bIo) {                                                 // 20261014 ZJH IO 通道不能采图
                    lst << QCoreApplication::translate("AcqSequence", "%1：IO 通道不能采图").arg(strAct);
                } else if (a.strImage.isEmpty()) {                         // 20261014 ZJH 空名
                    lst << QCoreApplication::translate("AcqSequence", "%1：图像名为空").arg(strAct);
                } else if (mapImage.contains(a.strImage)) {                // 20261014 ZJH 重名（整条序列里唯一）
                    const QPair<int, int> first = mapImage.value(a.strImage);
                    lst << QCoreApplication::translate("AcqSequence", "%1：图像名「%2」与%3重名").arg(strAct, a.strImage, acqActionLabel(first.first, seq.vecLanes[first.first], first.second));
                } else {
                    mapImage.insert(a.strImage, qMakePair(i, j));
                }
                break;
            case AcqActionType::SetParameter:                              // 20261014 ZJH 第 2 / 3 类：写参数
                if (bIo) {                                                 // 20261014 ZJH IO 通道不能写相机参数
                    lst << QCoreApplication::translate("AcqSequence", "%1：IO 通道不能写相机参数").arg(strAct);
                } else if (a.strParam.isEmpty()) {                         // 20261014 ZJH 空参数名
                    lst << QCoreApplication::translate("AcqSequence", "%1：参数名为空").arg(strAct);
                } else {
                    const QString strWhy = paramForbiddenWhy(a.strParam);  // 20261014 ZJH 结构 / 触发参数
                    if (!strWhy.isEmpty()) lst << QStringLiteral("%1：%2").arg(strAct, strWhy);
                }
                break;
            case AcqActionType::Delay:                                     // 20261014 ZJH 第 5 类：延时范围
                if (a.nDelayMs < 0 || a.nDelayMs > s_nDelayMaxMs) {
                    lst << QCoreApplication::translate("AcqSequence", "%1：延时 %2 ms 不在 0–%3").arg(strAct).arg(a.nDelayMs).arg(s_nDelayMaxMs);
                }
                break;
            case AcqActionType::Barrier:                                   // 20261014 ZJH 屏障名不能空
                if (a.strBarrier.isEmpty()) lst << QCoreApplication::translate("AcqSequence", "%1：屏障名为空").arg(strAct);
                break;
            case AcqActionType::SetLight:                                  // 20261014 ZJH 第 2 / 5 类：光源
                if (!bIo) {                                                // 20261014 ZJH 相机通道不能设光源
                    lst << QCoreApplication::translate("AcqSequence", "%1：相机通道不能设光源（光源放在 Io 通道）").arg(strAct);
                }
                if (a.nChannel < 0) {                                      // 20261014 ZJH 光源通道不能为负（上限由设备运行时判）
                    lst << QCoreApplication::translate("AcqSequence", "%1：光源通道 %2 不能为负").arg(strAct).arg(a.nChannel);
                }
                if (a.nLevel < 0 || a.nLevel > s_nLightMax) {              // 20261014 ZJH 亮度范围
                    lst << QCoreApplication::translate("AcqSequence", "%1：亮度 %2 不在 0–%3").arg(strAct).arg(a.nLevel).arg(s_nLightMax);
                }
                break;
            }
        }
    }
    QString strWhy;                                                        // 20261014 ZJH 第 6 类：屏障死锁
    if (acqBarrierDeadlock(seq, &strWhy)) lst << QCoreApplication::translate("AcqSequence", "屏障会互相等死：%1").arg(strWhy);
    return lst;                                                            // 20261014 ZJH 交回（空 = 可用）
}

QStringList acqSequenceNames(const Solution& sol) {
    return sol.acquisition.value(QStringLiteral("sequences")).toObject().keys();   // 20261014 ZJH QJsonObject 的键天然升序
}

bool acqSequenceOf(const Solution& sol, const QString& strName, AcqSequence* pOut, QString* pErr) {
    const QJsonObject seqs = sol.acquisition.value(QStringLiteral("sequences")).toObject();   // 20261014 ZJH 全部序列
    if (!seqs.contains(strName)) return fail(pErr, QCoreApplication::translate("AcqSequence", "方案里没有采集序列「%1」").arg(strName));
    const QJsonValue v = seqs.value(strName);                                                 // 20261014 ZJH 这一条
    if (!v.isObject()) return fail(pErr, QCoreApplication::translate("AcqSequence", "采集序列「%1」不是对象").arg(strName));
    return acqSequenceFromJson(strName, v.toObject(), pOut, pErr);                            // 20261014 ZJH 读
}

QStringList acqSequenceProblemsIn(const Solution& sol, const QString& strName) {
    AcqSequence seq;                                                  // 20261014 ZJH 读出的序列
    QString strErr;                                                   // 20261014 ZJH 读不出的原因
    if (!acqSequenceOf(sol, strName, &seq, &strErr)) return {strErr};   // 20261014 ZJH 没有 / 读不出：算一条
    return acqSequenceProblems(seq, acqCheckContextOf(sol));          // 20261014 ZJH 带方案上下文校验
}

QStringList acqImageNames(const AcqSequence& seq) {
    QStringList lst;                                                  // 20261014 ZJH 图像名
    for (const AcqLane& lane : seq.vecLanes) {                        // 20261014 ZJH 按通道
        for (const AcqAction& a : lane.vecActions) {                  // 20261014 ZJH 按动作
            if (a.eType == AcqActionType::AcquireImage) lst << a.strImage;
        }
    }
    return lst;                                                       // 20261014 ZJH 交回
}

}   // namespace quartz::vision
