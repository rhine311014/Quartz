#include "CameraSpec.h"
#include <QStringList>   // 20260929 ZJH M9 C4：orderedFeatures
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

namespace {

// 20260904 ZJH features 里一个值转成插件下发用的字符串：字符串原样、布尔转 "true"/"false"、数字用
// QString::number(d,'g',15)（整数值给 "8000" 不是 "8000.000000"，也不出 "8e+03"——插件那侧是 atof/atoi，
// 指数写法在部分厂商 SDK 的字符串接口上会被拒，见 brief 用例）。嵌套对象/数组/null 都不是合法特征值，报错并
// 点名到 features.<键名>，比只说「features 有问题」更省一次翻方案文件
bool featureValueToString(const QString& strKey, const QJsonValue& v, QString* pStrOut, QString* pErr) {
    if (v.isString()) { *pStrOut = v.toString(); return true; }                                                    // 20260904 ZJH 字符串原样
    if (v.isBool())   { *pStrOut = v.toBool() ? QStringLiteral("true") : QStringLiteral("false"); return true; }   // 20260904 ZJH 布尔转 true/false 字面量
    if (v.isDouble()) { *pStrOut = QString::number(v.toDouble(), 'g', 15); return true; }                          // 20260904 ZJH 数字：'g' 格式去掉多余零与指数
    if (pErr) *pErr = QCoreApplication::translate("CameraSpec", "features.%1 必须是字符串/数字/布尔").arg(strKey);                              // 20260904 ZJH 其余类型（对象/数组/null）都是坏值
    return false;  // 20261031 ZJH 坏值：交调用方整体拒绝
}

}  // namespace

// 20261031 ZJH 是否走内建模拟相机
bool CameraSpec::isSim() const {
    // 20260904 ZJH 与方案约定一致：cameras.<name> 没写 brand，或写了但等于 "Sim"（忽略大小写）都算内建模拟相机
    return strBrand.isEmpty() || strBrand.compare(QStringLiteral("Sim"), Qt::CaseInsensitive) == 0;
}

// 20261031 ZJH 是否走内置通用 GenICam 相机
bool CameraSpec::isGenICam() const {
    // 20260929 ZJH M9 C5：品牌 GenICam（忽略大小写）= 内置通用 GenICam 相机，走 HALCON 采集接口，不找插件
    return strBrand.compare(QStringLiteral("GenICam"), Qt::CaseInsensitive) == 0;
}

// 20261031 ZJH 把方案 cameras 段里一台相机的对象解析成强类型规格，失败时点名坏键
bool CameraSpec::fromJson(const QString& strName, const QJsonObject& o, CameraSpec* pOut, QString* pErr) {
    // 20260905 ZJH 终审修复波（M5/⑥）：pOut 为空直接拒绝——不判的话函数末尾 "*pOut = std::move(spec);" 会
    // 解引用空指针，是本函数自己就能挡住的可避免崩溃，不该留给调用方去撞
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("CameraSpec", "pOut 为空"); return false; }
    CameraSpec spec;   // 20260904 ZJH 先在局部装好，全部键都校验通过才整体搬进 *pOut：中途任何一条失败都不留半成品在调用方手里
    spec.strName = strName;   // 20260904 ZJH 相机名不经方案 JSON 传入，直接来自调用方给的键名（Solution::cameras 的 key）

    // 20260904 ZJH brand/serial/triggerLine：给了就必须是字符串，不做静默类型转换——写错类型（比如 brand 写成数字）
    // 现场很难从「装配失败」反查到「JSON 里那个字段类型不对」，宁可在解析这一步就直接点名拒绝
    if (o.contains(QStringLiteral("brand"))) {
        const QJsonValue v = o.value(QStringLiteral("brand"));  // 20261031 ZJH 品牌键的原值
        // 20261031 ZJH 不是字符串就点名拒绝
        if (!v.isString()) { if (pErr) *pErr = QCoreApplication::translate("CameraSpec", "brand 必须是字符串"); return false; }
        spec.strBrand = v.toString();  // 20261031 ZJH 记品牌
    }
    if (o.contains(QStringLiteral("serial"))) {  // 20261031 ZJH 给了序列号
        const QJsonValue v = o.value(QStringLiteral("serial"));  // 20261031 ZJH 序列号键的原值
        // 20261031 ZJH 不是字符串就点名拒绝
        if (!v.isString()) { if (pErr) *pErr = QCoreApplication::translate("CameraSpec", "serial 必须是字符串"); return false; }
        spec.strSerial = v.toString();           // 20261031 ZJH 记序列号
    }
    if (o.contains(QStringLiteral("triggerLine"))) {  // 20261031 ZJH 给了硬触发线
        const QJsonValue v = o.value(QStringLiteral("triggerLine"));  // 20261031 ZJH 触发线键的原值
        // 20261031 ZJH 不是字符串就点名拒绝
        if (!v.isString()) { if (pErr) *pErr = QCoreApplication::translate("CameraSpec", "triggerLine 必须是字符串"); return false; }
        spec.strTriggerLine = v.toString();           // 20261031 ZJH 记触发线
    }
    // 20260929 ZJH M9 C5：通用 GenICam 相机的三个键（采集接口名、设备名、相机类型），同上：给了就必须是字符串，点名拒绝
    const std::pair<const char*, QString*> genicamKeys[] = {
        // 20261031 ZJH 键名与它要写进的字段一一对应
        {"interface", &spec.strInterface}, {"device", &spec.strDevice}, {"cameraType", &spec.strCameraType}};
    for (const auto& kv : genicamKeys) {     // 20261031 ZJH 逐个键处理
        const QString strKey = QLatin1String(kv.first);  // 20261031 ZJH 键名转成 QString
        if (!o.contains(strKey)) continue;   // 缺键：保留结构体缺省（GenICamTL / 空 / default）
        const QJsonValue v = o.value(strKey);            // 20261031 ZJH 这个键的原值
        // 20261031 ZJH 不是字符串就点名拒绝
        if (!v.isString()) { if (pErr) *pErr = QCoreApplication::translate("CameraSpec", "%1 必须是字符串").arg(strKey); return false; }
        *kv.second = v.toString();                       // 20261031 ZJH 写进对应字段
    }

    // 20260904 ZJH poolBlocks：必须在 [1,64]（S2 设计 D-S2-4）。用 toInt(-1) 取值——JSON 类型不是数字时 Qt 静默退回
    // 哨兵 -1，和「给了数字但越界」共用下面这一条边界检查，不用为「类型不对」再单独分支、再想一句错误文案
    if (o.contains(QStringLiteral("poolBlocks"))) {
        const int n = o.value(QStringLiteral("poolBlocks")).toInt(-1);  // 20261031 ZJH 块数，类型不是数字时得哨兵 -1
        if (n < 1 || n > 64) {  // 20261031 ZJH 越界（类型不对也落在这里）
            // 20261031 ZJH 点名坏值
            if (pErr) *pErr = QCoreApplication::translate("CameraSpec", "poolBlocks 必须在 [1,64]，当前 %1").arg(n);
            return false;       // 20261031 ZJH 拒绝整台相机
        }
        spec.nPoolBlocks = n;   // 20261031 ZJH 记方案给的块数
    }

    // 20260904 ZJH expectedFps：可选 double，缺省 0.0。用 toDouble(-1.0) 取值——非数值类型时的哨兵 -1.0 与「给了
    // 数字但是负数」一起落进下面的 d<0 分支，一条检查覆盖两种坏输入，理由同 poolBlocks 那条
    if (o.contains(QStringLiteral("expectedFps"))) {
        const double d = o.value(QStringLiteral("expectedFps")).toDouble(-1.0);  // 20261031 ZJH 期望帧率，非数值时得哨兵 -1
        // 20261031 ZJH 负数或非数值就点名拒绝
        if (d < 0.0) { if (pErr) *pErr = QCoreApplication::translate("CameraSpec", "expectedFps 不能为负或非数值"); return false; }
        spec.dExpectedFps = d;  // 20261031 ZJH 记期望帧率
    }

    // 20260904 ZJH features：给了就必须是 JSON 对象（键→特征名，值→特征值），逐项转字符串塞进 mapFeatures；
    // 单项转换失败时 featureValueToString 已经把 pErr 点名到 features.<键>，这里直接透传返回，不用再包一层
    if (o.contains(QStringLiteral("features"))) {
        const QJsonValue vFeatures = o.value(QStringLiteral("features"));        // 20261031 ZJH 参数段的原值
        // 20261031 ZJH 不是对象就拒绝
        if (!vFeatures.isObject()) { if (pErr) *pErr = QCoreApplication::translate("CameraSpec", "features 必须是对象"); return false; }
        const QJsonObject featObj = vFeatures.toObject();                        // 20261031 ZJH 参数名到参数值
        for (auto it = featObj.constBegin(); it != featObj.constEnd(); ++it) {   // 20260904 ZJH 遍历这台相机的每一条特征
            QString strVal;  // 20261031 ZJH 转好的文本值
            if (!featureValueToString(it.key(), it.value(), &strVal, pErr)) return false;   // 20260904 ZJH 任何一项转换失败就整体拒绝
            spec.mapFeatures.insert(it.key(), strVal);  // 20261031 ZJH 按参数名存进下发表
        }
    }

    // 20261014 ZJH Q10c-T1 paramSets：给了就必须是对象（集名 → 对象（参数 → 值）），值的转换口径同 features，坏值点名到 paramSets.<集>.<参数>
    if (o.contains(QStringLiteral("paramSets"))) {
        const QJsonValue vSets = o.value(QStringLiteral("paramSets"));   // 20261014 ZJH 参数集段
        // 20261031 ZJH 不是对象就拒绝
        if (!vSets.isObject()) { if (pErr) *pErr = QCoreApplication::translate("CameraSpec", "paramSets 必须是对象"); return false; }
        const QJsonObject setsObj = vSets.toObject();                   // 20261014 ZJH 集名 → 集
        for (auto it = setsObj.constBegin(); it != setsObj.constEnd(); ++it) {   // 20261014 ZJH 逐个参数集
            // 20261031 ZJH 某个集不是对象就点名拒绝
            if (!it.value().isObject()) { if (pErr) *pErr = QCoreApplication::translate("CameraSpec", "paramSets.%1 必须是对象").arg(it.key()); return false; }
            const QJsonObject setObj = it.value().toObject();           // 20261014 ZJH 一个集
            QMap<QString, QString> mapSet;                              // 20261014 ZJH 转好的集
            for (auto p = setObj.constBegin(); p != setObj.constEnd(); ++p) {   // 20261014 ZJH 逐个参数
                QString strVal;                                          // 20261014 ZJH 转好的值
                QString strIgnored;                                      // 20261014 ZJH featureValueToString 的文案点名到 features，这里换成 paramSets 的路径
                if (!featureValueToString(p.key(), p.value(), &strVal, &strIgnored)) {  // 20261031 ZJH 转不了文本（对象、数组或 null）
                    // 20261031 ZJH 按 paramSets 的路径点名坏值
                    if (pErr) *pErr = QCoreApplication::translate("CameraSpec", "paramSets.%1.%2 必须是字符串/数字/布尔").arg(it.key(), p.key());
                    return false;                                        // 20261014 ZJH 任何一项转不了就整体拒绝
                }
                mapSet.insert(p.key(), strVal);  // 20261031 ZJH 存进这个集
            }
            spec.mapParamSets.insert(it.key(), mapSet);  // 20261031 ZJH 按集名存
        }
    }

    // 20260904 ZJH 以下六个键是 S1 模拟相机段，读取语义与 SolutionAssembler::build()（10应用/SolutionAssembler.cpp
    // 里读模拟相机段的那几句）逐键对齐：缺键不动缺省值；给了就用 QJsonValue::to*(缺省值) 的 Qt 内建语义——类型不对时静默退回
    // 缺省值，这不是本类新加的校验，是照抄装配层现有的宽松行为，否则 Task 6 切换过去后 S1 现有方案的解析结果会变
    if (o.contains(QStringLiteral("folder"))) spec.strFolder = o.value(QStringLiteral("folder")).toString();
    // 20261031 ZJH 放完是否循环，类型不对时退回真
    if (o.contains(QStringLiteral("loop"))) spec.bLoop = o.value(QStringLiteral("loop")).toBool(true);
    // 20261031 ZJH 产帧帧率，类型不对时保留缺省
    if (o.contains(QStringLiteral("fps"))) spec.dFps = o.value(QStringLiteral("fps")).toDouble(spec.dFps);
    // 20261031 ZJH 合成图宽，类型不对时保留缺省
    if (o.contains(QStringLiteral("width"))) spec.nWidth = o.value(QStringLiteral("width")).toInt(spec.nWidth);
    // 20261031 ZJH 合成图高，类型不对时保留缺省
    if (o.contains(QStringLiteral("height"))) spec.nHeight = o.value(QStringLiteral("height")).toInt(spec.nHeight);
    // 20261031 ZJH 回放起始下标，类型不对时退回 0
    if (o.contains(QStringLiteral("startIndex"))) spec.nStartIndex = o.value(QStringLiteral("startIndex")).toInt(0);

    *pOut = std::move(spec);   // 20260904 ZJH 全部校验通过，一次性把局部结果搬进调用方的输出参数
    return true;               // 20261031 ZJH 解析成功
}

}

namespace quartz::vision {
// 20260929 ZJH M9 C4（裁定 M9-g）：下发顺序见头文件。偏移归零只在方案里有 ROI 键时插——没配 ROI 的方案一个多余的写都不发
QVector<QPair<QString, QString>> CameraSpec::orderedFeatures() const {
    static const QStringList s_lstRoi = {QStringLiteral("Width"), QStringLiteral("Height"), QStringLiteral("OffsetX"), QStringLiteral("OffsetY")};   // 宽、高、再偏移
    const QString strPix = QStringLiteral("PixelFormat");  // 20261031 ZJH 像素格式的参数名
    QVector<QPair<QString, QString>> vec;   // 下发序列
    if (mapFeatures.contains(strPix)) vec << qMakePair(strPix, mapFeatures.value(strPix));   // 像素格式最先：它决定负载与宽高的步长
    bool bRoi = false;   // 方案里有没有 ROI 键
    for (const QString& strKey : s_lstRoi) bRoi = bRoi || mapFeatures.contains(strKey);      // 20261031 ZJH 四个 ROI 键有一个就算有
    if (bRoi) {          // 先把偏移归零：相机上一回的大偏移会让「放大宽高」那一步撞上宽 + 偏移 ≤ 最大宽
        // 20261031 ZJH 偏移 X、Y 先写 0
        vec << qMakePair(QStringLiteral("OffsetX"), QStringLiteral("0")) << qMakePair(QStringLiteral("OffsetY"), QStringLiteral("0"));
    }
    for (const QString& strKey : s_lstRoi) {  // 20261031 ZJH 再按宽、高、偏移 X、偏移 Y 的顺序写
        if (mapFeatures.contains(strKey)) vec << qMakePair(strKey, mapFeatures.value(strKey));  // 20261031 ZJH 方案给了这个键才写
    }
    for (auto it = mapFeatures.constBegin(); it != mapFeatures.constEnd(); ++it) {   // 其余按字母序（QMap 本身有序，可复现）
        if (it.key() == strPix || s_lstRoi.contains(it.key())) continue;             // 20261031 ZJH 前面已排过的跳过
        vec << qMakePair(it.key(), it.value());  // 20261031 ZJH 其余参数按字母序追加
    }
    return vec;  // 20261031 ZJH 交出下发序列
}
}

namespace quartz::vision {
// 20260929 ZJH M9 C4b：见头文件（原 SolutionAssembler::isStructuralFeature / isTriggerFeature，原样搬来）
bool isStructuralFeature(const QString& strKey) {
    // 20261031 ZJH 改负载大小或成像区域的参数名
    static const QStringList s_lst = {QStringLiteral("PixelFormat"), QStringLiteral("Width"), QStringLiteral("Height"),
                                      QStringLiteral("OffsetX"), QStringLiteral("OffsetY"),
                                      QStringLiteral("BinningHorizontal"), QStringLiteral("BinningVertical"),
                                      QStringLiteral("DecimationHorizontal"), QStringLiteral("DecimationVertical")};
    return s_lst.contains(strKey);  // 20261031 ZJH 在表里即结构参数
}

// 20261031 ZJH 是否触发参数（归工位触发配置，起流时统一下发）
bool isTriggerFeature(const QString& strKey) {
    // 20261031 ZJH 四个触发参数名之一即是
    return strKey == QStringLiteral("TriggerMode") || strKey == QStringLiteral("TriggerSource") || strKey == QStringLiteral("TriggerActivation") ||
           strKey == QStringLiteral("TriggerDelay");
}
}
