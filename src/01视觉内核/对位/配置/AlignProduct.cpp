// 20261005 ZJH BetterVision 对位复刻 P1-3（A 阶段）：品种表 products.json 的解析与写出（模型说明见 AlignProduct.h）
#include "AlignProduct.h"
#include "AlignDataFile.h"    // 文件头（version / kind）
#include "AlignJsonUtil.h"    // AlignJsonIn 与定长数组读写
#include <QCoreApplication>   // QCoreApplication::translate：报错原因在产生处翻译
#include <QJsonArray>         // 数组读写
#include <algorithm>          // std::min / std::max：补齐上限
#include <cmath>              // std::floor：整值判断

namespace quartz::align {

namespace {

// 20261005 ZJH 写报错（pErr 可空），统一返回假
bool fail(QString* pErr, const QString& strMsg) {
    if (pErr != nullptr) {   // 20261005 ZJH 调用方要原因才写
        *pErr = strMsg;      // 20261005 ZJH 写入报错原文
    }
    return false;            // 20261005 ZJH 恒返回假
}

constexpr int kMaxDelayMs = 600000;          // 20261005 ZJH 延时上限（ms）：10 分钟，再大必是单位写错
constexpr double kMaxThreshold = 1.0e9;      // 20261005 ZJH 阈值与精度的上限（只为挡住明显配错；现场出现过 200 mm 阈值）
constexpr int kMaxPatNum = 16;               // 20261005 ZJH 模板位置个数上限（= 位置数上限）
constexpr int kMaxCameraIndex = 9;           // 20261005 ZJH 相机号上限（相机数 1..10）
constexpr int kMaxCheckGroups = 4;           // 20261005 ZJH 检查组上限（1 + 扩展数 3）

// 20261005 ZJH 读一张 N 组的补偿表 [[x,y,d] × N]；缺键保留原值，长度不对点名
template <std::size_t N>
bool readOffsetTable(AlignJsonIn& in, const char* szKey, std::array<OffsetEntry, N>* pOut, QString* pErr) {
    QJsonArray arr;                                                   // 20261005 ZJH 数组
    bool bPresent = false;                                            // 20261005 ZJH 文件里写没写
    if (!in.optArray(szKey, &arr, &bPresent, pErr)) return false;     // 20261005 ZJH 类型不对
    if (!bPresent) {                                                  // 20261005 ZJH 缺键：保留缺省（全 0）
        return true;                                                  // 20261005 ZJH 不算错
    }
    const QString strPath = in.pathOf(QString::fromLatin1(szKey));    // 20261005 ZJH 报错路径
    if (arr.size() != static_cast<qsizetype>(N)) {                    // 20261005 ZJH 组数必须恰好 N（25）
        return fail(pErr, QCoreApplication::translate("AlignProduct", "%1 应为 %2 组，当前 %3 组").arg(strPath).arg(N).arg(arr.size()));
    }
    std::array<OffsetEntry, N> tmp{};                                 // 20261005 ZJH 先读进临时表：中途失败时输出不动
    for (int i = 0; i < static_cast<int>(N); ++i) {                   // 20261005 ZJH 逐组读，边界 = N
        if (!alignOffsetFrom(arr.at(i), alignIndexPath(strPath, i), &tmp[static_cast<std::size_t>(i)], pErr)) return false;   // 20261005 ZJH 第 i 组
    }
    *pOut = tmp;   // 20261005 ZJH 输出
    return true;   // 20261005 ZJH 成功
}

// 20261005 ZJH 写一张补偿表
template <std::size_t N>
QJsonArray offsetTableJson(const std::array<OffsetEntry, N>& arrTable) {
    QJsonArray arr;                                // 20261005 ZJH 结果
    for (const OffsetEntry& e : arrTable) {        // 20261005 ZJH 逐组
        arr.append(alignOffsetJson(e));            // 20261005 ZJH [x, y, d]
    }
    return arr;   // 20261005 ZJH 返回
}

// 20261005 ZJH 读 N 个布尔的数组（候补有效位）
template <std::size_t N>
bool readBoolArray(AlignJsonIn& in, const char* szKey, std::array<bool, N>* pOut, QString* pErr) {
    QJsonArray arr;                                                   // 20261005 ZJH 数组
    bool bPresent = false;                                            // 20261005 ZJH 文件里写没写
    if (!in.optArray(szKey, &arr, &bPresent, pErr)) return false;     // 20261005 ZJH 类型不对
    if (!bPresent) {                                                  // 20261005 ZJH 缺键：保留缺省
        return true;                                                  // 20261005 ZJH 不算错
    }
    const QString strPath = in.pathOf(QString::fromLatin1(szKey));    // 20261005 ZJH 报错路径
    if (arr.size() != static_cast<qsizetype>(N)) {                    // 20261005 ZJH 长度必须恰好 N
        return fail(pErr, QCoreApplication::translate("AlignProduct", "%1 应为 %2 个布尔的数组").arg(strPath).arg(N));
    }
    std::array<bool, N> tmp{};                                        // 20261005 ZJH 临时表
    for (int i = 0; i < static_cast<int>(N); ++i) {                   // 20261005 ZJH 逐个，边界 = N
        if (!arr.at(i).isBool()) {                                    // 20261005 ZJH 只认 true / false
            return fail(pErr, QCoreApplication::translate("AlignProduct", "%1 应为布尔（true / false）").arg(alignIndexPath(strPath, i)));
        }
        tmp[static_cast<std::size_t>(i)] = arr.at(i).toBool();       // 20261005 ZJH 第 i 个
    }
    *pOut = tmp;   // 20261005 ZJH 输出
    return true;   // 20261005 ZJH 成功
}

// 20261005 ZJH 写 N 个布尔
template <std::size_t N>
QJsonArray boolArrayJson(const std::array<bool, N>& arrValues) {
    QJsonArray arr;                      // 20261005 ZJH 结果
    for (const bool b : arrValues) {     // 20261005 ZJH 逐个
        arr.append(b);                   // 20261005 ZJH 追加
    }
    return arr;   // 20261005 ZJH 返回
}

// 20261005 ZJH 读 N 个有限数（检查尺寸 6 个）
template <std::size_t N>
bool readDoubleArray(AlignJsonIn& in, const char* szKey, std::array<double, N>* pOut, QString* pErr) {
    return in.optDoubles(szKey, pOut->data(), static_cast<int>(N), pErr);   // 20261005 ZJH 交给读取器（缺键保留原值）
}

// 20261005 ZJH 写 N 个数
template <std::size_t N>
QJsonArray doubleArrayJson(const std::array<double, N>& arrValues) {
    return alignDoublesJson(arrValues.data(), static_cast<int>(N));   // 20261005 ZJH 返回数组
}

// 20261005 ZJH 读一个检查组
bool readCheck(const QJsonObject& o, const QString& strPath, AlignCheckInfo* pOut, QString* pErr) {
    AlignJsonIn in(o, strPath);   // 20261005 ZJH 读取器
    AlignCheckInfo c;             // 20261005 ZJH 从缺省起
    if (!in.optBool("distanceValid", &c.bCheckDistanceValid, pErr)) return false;                          // 20261005 ZJH 搜索距离有效
    if (!in.optInt("mode", &c.nCheckMode, 0, 1, pErr)) return false;                                       // 20261005 ZJH 0 输入 / 1 检查
    if (!in.optBool("targetDisEnable", &c.bCheckTargetDis, pErr)) return false;                            // 20261005 ZJH 目标距离检查
    if (!in.optDoubleRange("targetDisThreshold", &c.dTargetDisThreshold, 0.0, kMaxThreshold, pErr)) return false;   // 20261005 ZJH 阈值非负
    if (!readDoubleArray(in, "targetDis", &c.arrTargetDis, pErr)) return false;                            // 20261005 ZJH 标准尺寸
    if (!readDoubleArray(in, "newTargetDis", &c.arrNewTargetDis, pErr)) return false;                      // 20261005 ZJH 实测尺寸
    if (!in.optBool("objectDisEnable", &c.bCheckObjectDis, pErr)) return false;                            // 20261005 ZJH 对象距离检查
    if (!in.optDoubleRange("objectDisThreshold", &c.dObjectDisThreshold, 0.0, kMaxThreshold, pErr)) return false;   // 20261005 ZJH 阈值非负
    if (!readDoubleArray(in, "objectDis", &c.arrObjectDis, pErr)) return false;                            // 20261005 ZJH 标准尺寸
    if (!readDoubleArray(in, "newObjectDis", &c.arrNewObjectDis, pErr)) return false;                      // 20261005 ZJH 实测尺寸
    if (!in.optBool("targetAngleEnable", &c.bCheckTargetAngle, pErr)) return false;                        // 20261005 ZJH 目标角度检查
    if (!in.optDoubleRange("targetAngleThreshold", &c.dTargetAngleThreshold, 0.0, kMaxThreshold, pErr)) return false;   // 20261005 ZJH 阈值非负
    if (!readDoubleArray(in, "targetAngle", &c.arrTargetAngle, pErr)) return false;                        // 20261005 ZJH 标准角度
    if (!in.optBool("objectAngleEnable", &c.bCheckObjectAngle, pErr)) return false;                        // 20261005 ZJH 对象角度检查
    if (!in.optDoubleRange("objectAngleThreshold", &c.dObjectAngleThreshold, 0.0, kMaxThreshold, pErr)) return false;   // 20261005 ZJH 阈值非负
    if (!readDoubleArray(in, "objectAngle", &c.arrObjectAngle, pErr)) return false;                        // 20261005 ZJH 标准角度
    c.extra = in.extra();   // 20261005 ZJH 未知键
    *pOut = c;              // 20261005 ZJH 输出
    return true;            // 20261005 ZJH 成功
}

// 20261005 ZJH 写一个检查组
QJsonObject checkJson(const AlignCheckInfo& c) {
    QJsonObject o = c.extra;                                                       // 20261005 ZJH 先铺未知键
    o.insert(QStringLiteral("distanceValid"), c.bCheckDistanceValid);              // 20261005 ZJH 搜索距离有效
    o.insert(QStringLiteral("mode"), c.nCheckMode);                                // 20261005 ZJH 检查模式
    o.insert(QStringLiteral("targetDisEnable"), c.bCheckTargetDis);                // 20261005 ZJH 目标距离检查
    o.insert(QStringLiteral("targetDisThreshold"), c.dTargetDisThreshold);         // 20261005 ZJH 阈值
    o.insert(QStringLiteral("targetDis"), doubleArrayJson(c.arrTargetDis));        // 20261005 ZJH 标准尺寸
    o.insert(QStringLiteral("newTargetDis"), doubleArrayJson(c.arrNewTargetDis));  // 20261005 ZJH 实测尺寸
    o.insert(QStringLiteral("objectDisEnable"), c.bCheckObjectDis);                // 20261005 ZJH 对象距离检查
    o.insert(QStringLiteral("objectDisThreshold"), c.dObjectDisThreshold);         // 20261005 ZJH 阈值
    o.insert(QStringLiteral("objectDis"), doubleArrayJson(c.arrObjectDis));        // 20261005 ZJH 标准尺寸
    o.insert(QStringLiteral("newObjectDis"), doubleArrayJson(c.arrNewObjectDis));  // 20261005 ZJH 实测尺寸
    o.insert(QStringLiteral("targetAngleEnable"), c.bCheckTargetAngle);            // 20261005 ZJH 目标角度检查
    o.insert(QStringLiteral("targetAngleThreshold"), c.dTargetAngleThreshold);     // 20261005 ZJH 阈值
    o.insert(QStringLiteral("targetAngle"), doubleArrayJson(c.arrTargetAngle));    // 20261005 ZJH 标准角度
    o.insert(QStringLiteral("objectAngleEnable"), c.bCheckObjectAngle);            // 20261005 ZJH 对象角度检查
    o.insert(QStringLiteral("objectAngleThreshold"), c.dObjectAngleThreshold);     // 20261005 ZJH 阈值
    o.insert(QStringLiteral("objectAngle"), doubleArrayJson(c.arrObjectAngle));    // 20261005 ZJH 标准角度
    return o;   // 20261005 ZJH 返回
}

// 20261005 ZJH 读一个模板槽的曝光
bool readShutter(const QJsonObject& o, const QString& strPath, AlignSearchShutter* pOut, QString* pErr) {
    AlignJsonIn in(o, strPath);   // 20261005 ZJH 读取器
    AlignSearchShutter s;         // 20261005 ZJH 从缺省起
    if (!in.optBool("shutterEnable", &s.bShutterEnable, pErr)) return false;                 // 20261005 ZJH 曝光生效
    if (!in.optBool("gainEnable", &s.bGainEnable, pErr)) return false;                       // 20261005 ZJH 增益生效
    if (!in.optBool("gammaEnable", &s.bGammaEnable, pErr)) return false;                     // 20261005 ZJH Gamma 生效
    if (!in.optDoubleRange("shutter", &s.dShutterMs, 0.0, 1.0e7, pErr)) return false;        // 20261005 ZJH 曝光（ms，非负）
    if (!in.optDouble("gain", &s.dGain, pErr)) return false;                                 // 20261005 ZJH 增益
    if (!in.optDouble("gamma", &s.dGamma, pErr)) return false;                               // 20261005 ZJH Gamma
    s.extra = in.extra();   // 20261005 ZJH 未知键
    *pOut = s;              // 20261005 ZJH 输出
    return true;            // 20261005 ZJH 成功
}

// 20261005 ZJH 写一个模板槽的曝光
QJsonObject shutterJson(const AlignSearchShutter& s) {
    QJsonObject o = s.extra;                                        // 20261005 ZJH 先铺未知键
    o.insert(QStringLiteral("shutterEnable"), s.bShutterEnable);    // 20261005 ZJH 曝光生效
    o.insert(QStringLiteral("gainEnable"), s.bGainEnable);          // 20261005 ZJH 增益生效
    o.insert(QStringLiteral("gammaEnable"), s.bGammaEnable);        // 20261005 ZJH Gamma 生效
    o.insert(QStringLiteral("shutter"), s.dShutterMs);              // 20261005 ZJH 曝光
    o.insert(QStringLiteral("gain"), s.dGain);                      // 20261005 ZJH 增益
    o.insert(QStringLiteral("gamma"), s.dGamma);                    // 20261005 ZJH Gamma
    return o;   // 20261005 ZJH 返回
}

// 20261005 ZJH 读一侧模板设置
bool readTemplateSet(AlignJsonIn& parent, const char* szKey, AlignTemplateSet* pOut, QString* pErr) {
    QJsonObject o;                                                         // 20261005 ZJH 子对象
    if (!parent.optObject(szKey, &o, pErr)) return false;                  // 20261005 ZJH 不是对象
    if (o.isEmpty()) {                                                     // 20261005 ZJH 缺键：保留调用方给的缺省
        return true;                                                       // 20261005 ZJH 不算错
    }
    AlignJsonIn in(o, parent.pathOf(QString::fromLatin1(szKey)));          // 20261005 ZJH 子读取器
    AlignTemplateSet t = *pOut;                                            // 20261005 ZJH 从调用方的缺省起
    if (!in.optInt("patNum", &t.nPatNum, 0, kMaxPatNum, pErr)) return false;               // 20261005 ZJH 模板位置个数
    if (!in.optBool("candidateEnable", &t.bCandidateEnable, pErr)) return false;            // 20261005 ZJH 候补开关
    if (!in.optBool("candidateSync", &t.bCandidateSync, pErr)) return false;               // 20261005 ZJH 成对搜索
    if (!readBoolArray(in, "candidateValid", &t.arrCandidateValid, pErr)) return false;    // 20261005 ZJH 候补有效位
    QJsonArray arrShut;                                                                    // 20261005 ZJH 模板级曝光（按位置）
    bool bPresent = false;                                                                 // 20261005 ZJH 写没写
    if (!in.optArray("shutters", &arrShut, &bPresent, pErr)) return false;                 // 20261005 ZJH 取数组
    if (bPresent) {                                                                        // 20261005 ZJH 写了才替换缺省
        const QString strShutPath = in.pathOf(QStringLiteral("shutters"));                 // 20261005 ZJH 报错路径
        if (arrShut.size() > kMaxPatNum) {                                                 // 20261005 ZJH 位置个数越界
            return fail(pErr, QCoreApplication::translate("AlignProduct", "%1 最多 %2 个位置，当前 %3").arg(strShutPath).arg(kMaxPatNum).arg(arrShut.size()));
        }
        t.vecShutters.clear();                                                             // 20261005 ZJH 清掉缺省
        for (int k = 0; k < arrShut.size(); ++k) {                                         // 20261005 ZJH 逐个位置，边界 = 数组长度
            const QString strPosPath = alignIndexPath(strShutPath, k);                     // 20261005 ZJH 位置路径
            if (!arrShut.at(k).isArray() || arrShut.at(k).toArray().size() != kAlignTemplateSlotCount) {   // 20261005 ZJH 每个位置恰好 5 个槽
                return fail(pErr, QCoreApplication::translate("AlignProduct", "%1 应为 %2 个模板槽的数组").arg(strPosPath).arg(kAlignTemplateSlotCount));
            }
            const QJsonArray arrSlots = arrShut.at(k).toArray();                           // 20261005 ZJH 5 个槽
            std::array<AlignSearchShutter, kAlignTemplateSlotCount> arrSlotShutters{};               // 20261005 ZJH 这一位置的结果
            for (int j = 0; j < kAlignTemplateSlotCount; ++j) {                            // 20261005 ZJH 逐槽，边界 = 5
                const QString strSlotPath = alignIndexPath(strPosPath, j);                 // 20261005 ZJH 槽路径
                QJsonObject oSlot;                                                         // 20261005 ZJH 槽对象
                if (!alignObjectFrom(arrSlots.at(j), strSlotPath, &oSlot, pErr)) return false;   // 20261005 ZJH 必须是对象
                if (!readShutter(oSlot, strSlotPath, &arrSlotShutters[static_cast<std::size_t>(j)], pErr)) return false;   // 20261005 ZJH 读
            }
            t.vecShutters.push_back(arrSlotShutters);                                                // 20261005 ZJH 收下
        }
    }
    t.extra = in.extra();   // 20261005 ZJH 未知键
    *pOut = t;              // 20261005 ZJH 输出
    return true;            // 20261005 ZJH 成功
}

// 20261005 ZJH 写一侧模板设置
QJsonObject templateSetJson(const AlignTemplateSet& t) {
    QJsonObject o = t.extra;                                                     // 20261005 ZJH 先铺未知键
    o.insert(QStringLiteral("patNum"), t.nPatNum);                               // 20261005 ZJH 模板位置个数
    o.insert(QStringLiteral("candidateEnable"), t.bCandidateEnable);             // 20261005 ZJH 候补开关
    o.insert(QStringLiteral("candidateSync"), t.bCandidateSync);                 // 20261005 ZJH 成对搜索
    o.insert(QStringLiteral("candidateValid"), boolArrayJson(t.arrCandidateValid));   // 20261005 ZJH 候补有效位
    QJsonArray arrShut;                                                          // 20261005 ZJH 模板级曝光
    for (const auto& arrSlotShutters : t.vecShutters) {                                    // 20261005 ZJH 逐个位置
        QJsonArray arrSlots;                                                     // 20261005 ZJH 这一位置的 5 个槽
        for (const AlignSearchShutter& s : arrSlotShutters) {                              // 20261005 ZJH 逐槽
            arrSlots.append(shutterJson(s));                                     // 20261005 ZJH 追加
        }
        arrShut.append(arrSlots);                                                // 20261005 ZJH 追加这一位置
    }
    o.insert(QStringLiteral("shutters"), arrShut);                               // 20261005 ZJH 写入
    return o;   // 20261005 ZJH 返回
}

// 20261005 ZJH 可选浮点：写了才设
bool readOptDouble(AlignJsonIn& in, const char* szKey, std::optional<double>* pOut, QString* pErr) {
    if (!in.has(szKey)) {             // 20261005 ZJH 没写：保持「未设」
        return true;                  // 20261005 ZJH 不算错
    }
    double dValue = 0.0;                                     // 20261005 ZJH 读出的值
    if (!in.optDouble(szKey, &dValue, pErr)) return false;   // 20261005 ZJH 类型不对
    *pOut = dValue;                                          // 20261005 ZJH 设上
    return true;                                             // 20261005 ZJH 成功
}

// 20261005 ZJH 可选整数：写了才设
bool readOptInt(AlignJsonIn& in, const char* szKey, int nMin, int nMax, std::optional<int>* pOut, QString* pErr) {
    if (!in.has(szKey)) {             // 20261005 ZJH 没写：保持「未设」
        return true;                  // 20261005 ZJH 不算错
    }
    int nValue = 0;                                                 // 20261005 ZJH 读出的值
    if (!in.optInt(szKey, &nValue, nMin, nMax, pErr)) return false;  // 20261005 ZJH 类型或范围不对
    *pOut = nValue;                                                 // 20261005 ZJH 设上
    return true;                                                    // 20261005 ZJH 成功
}

// 20261005 ZJH 读一台品种级相机
bool readCamera(const QJsonObject& o, const QString& strPath, AlignProductCamera* pOut, QString* pErr) {
    AlignJsonIn in(o, strPath);   // 20261005 ZJH 读取器
    AlignProductCamera c;         // 20261005 ZJH 结果
    if (!in.optInt("cam", &c.nCamIndex, 0, kMaxCameraIndex, pErr)) return false;   // 20261005 ZJH 相机号
    // 20261005 ZJH 曝光、增益是 Camera.xml 的必需键（缺了 BV 不下发这台相机）：这里同样必填，免得悄悄下发一个 0 曝光
    if (!in.has("shutter") || !in.has("gain")) {
        return fail(pErr, QCoreApplication::translate("AlignProduct", "%1 缺 shutter 或 gain（品种级相机参数的必需项）").arg(strPath));
    }
    if (!in.optDoubleRange("shutter", &c.dShutterMs, 0.0, 1.0e7, pErr)) return false;   // 20261005 ZJH 曝光（ms，非负）
    if (!in.optDouble("gain", &c.dGain, pErr)) return false;                             // 20261005 ZJH 增益
    if (in.has("gammaEnable")) {                                                         // 20261005 ZJH 可选：Gamma 开关
        bool bValue = false;                                                             // 20261005 ZJH 读出的值
        if (!in.optBool("gammaEnable", &bValue, pErr)) return false;                     // 20261005 ZJH 类型不对
        c.optGammaEnable = bValue;                                                       // 20261005 ZJH 设上
    }
    if (!readOptDouble(in, "gamma", &c.optGamma, pErr)) return false;                                    // 20261005 ZJH 可选：Gamma
    if (!readOptDouble(in, "calibTargetShutter", &c.optCalibTargetShutterMs, pErr)) return false;        // 20261005 ZJH 可选：关联曝光
    if (!readOptInt(in, "triggerMode", -1, 100, &c.optTriggerMode, pErr)) return false;                  // 20261005 ZJH 可选：触发模式（−1 不触发）
    if (!readOptInt(in, "triggerActivation", 0, 100, &c.optTriggerActivation, pErr)) return false;       // 20261005 ZJH 可选：触发沿
    if (!readOptInt(in, "triggerSource", 0, 100, &c.optTriggerSource, pErr)) return false;               // 20261005 ZJH 可选：触发源
    if (!readOptInt(in, "triggerDelayUs", 0, 100000000, &c.optTriggerDelayUs, pErr)) return false;       // 20261005 ZJH 可选：触发延时
    c.extra = in.extra();   // 20261005 ZJH 未知键
    *pOut = c;              // 20261005 ZJH 输出
    return true;            // 20261005 ZJH 成功
}

// 20261005 ZJH 写一台品种级相机（可选项没设就不写，读回来仍是「未设」）
QJsonObject cameraJson(const AlignProductCamera& c) {
    QJsonObject o = c.extra;                                    // 20261005 ZJH 先铺未知键
    o.insert(QStringLiteral("cam"), c.nCamIndex);               // 20261005 ZJH 相机号
    o.insert(QStringLiteral("shutter"), c.dShutterMs);          // 20261005 ZJH 曝光
    o.insert(QStringLiteral("gain"), c.dGain);                  // 20261005 ZJH 增益
    if (c.optGammaEnable.has_value()) o.insert(QStringLiteral("gammaEnable"), *c.optGammaEnable);                     // 20261005 ZJH Gamma 开关
    if (c.optGamma.has_value()) o.insert(QStringLiteral("gamma"), *c.optGamma);                                       // 20261005 ZJH Gamma
    if (c.optCalibTargetShutterMs.has_value()) o.insert(QStringLiteral("calibTargetShutter"), *c.optCalibTargetShutterMs);   // 20261005 ZJH 关联曝光
    if (c.optTriggerMode.has_value()) o.insert(QStringLiteral("triggerMode"), *c.optTriggerMode);                     // 20261005 ZJH 触发模式
    if (c.optTriggerActivation.has_value()) o.insert(QStringLiteral("triggerActivation"), *c.optTriggerActivation);   // 20261005 ZJH 触发沿
    if (c.optTriggerSource.has_value()) o.insert(QStringLiteral("triggerSource"), *c.optTriggerSource);               // 20261005 ZJH 触发源
    if (c.optTriggerDelayUs.has_value()) o.insert(QStringLiteral("triggerDelayUs"), *c.optTriggerDelayUs);            // 20261005 ZJH 触发延时
    return o;   // 20261005 ZJH 返回
}

// 20261006 ZJH P2-2a：自选点组合框下标的上限（07 §8.6：位置表 2^5−1 项 + 追加 1 项、角度表 2^10−1 项 + 追加 1 项，取 1024 足够；只挡明显配错）
constexpr int kMaxPosSetComboIndex = 1024;

// 20261006 ZJH P2-2a：读自选点设置（缺键保留调用方给的缺省：启用位置 0、1，下标 0，Only* 为真）
bool readPosSet(AlignJsonIn& parent, AlignPosSet* pOut, QString* pErr) {
    QJsonObject o;                                                                       // 20261006 ZJH 子对象
    if (!parent.optObject("posSet", &o, pErr)) return false;                             // 20261006 ZJH 不是对象
    if (o.isEmpty()) {                                                                   // 20261006 ZJH 缺键：保留缺省
        return true;                                                                     // 20261006 ZJH 不算错
    }
    AlignJsonIn in(o, parent.pathOf(QStringLiteral("posSet")));                          // 20261006 ZJH 子读取器
    AlignPosSet s = *pOut;                                                               // 20261006 ZJH 从缺省起
    if (!readBoolArray(in, "enableObject", &s.arrEnableObject, pErr)) return false;      // 20261006 ZJH 对象启用表（10 个）
    if (!readBoolArray(in, "enableTarget", &s.arrEnableTarget, pErr)) return false;      // 20261006 ZJH 目标启用表（10 个）
    if (!in.optInt("objectPos", &s.nObjectPos, -1, kMaxPosSetComboIndex, pErr)) return false;       // 20261006 ZJH 对象位置下标（BV 两框为空时存 −1）
    if (!in.optInt("objectAngle", &s.nObjectAngle, -1, kMaxPosSetComboIndex, pErr)) return false;   // 20261006 ZJH 对象角度下标
    if (!in.optInt("targetPos", &s.nTargetPos, -1, kMaxPosSetComboIndex, pErr)) return false;       // 20261006 ZJH 目标位置下标
    if (!in.optInt("targetAngle", &s.nTargetAngle, -1, kMaxPosSetComboIndex, pErr)) return false;   // 20261006 ZJH 目标角度下标
    if (!in.optBool("onlyUsedObject", &s.bOnlyUsedObject, pErr)) return false;           // 20261006 ZJH 尺寸复核只用对象启用点
    if (!in.optBool("onlyUsedTarget", &s.bOnlyUsedTarget, pErr)) return false;           // 20261006 ZJH 尺寸复核只用目标启用点
    *pOut = s;                                                                           // 20261006 ZJH 输出
    return true;                                                                         // 20261006 ZJH 成功
}

// 20261006 ZJH P2-2a：写自选点设置
QJsonObject posSetJson(const AlignPosSet& s) {
    QJsonObject o;                                                                  // 20261006 ZJH 结果
    o.insert(QStringLiteral("enableObject"), boolArrayJson(s.arrEnableObject));     // 20261006 ZJH 对象启用表
    o.insert(QStringLiteral("enableTarget"), boolArrayJson(s.arrEnableTarget));     // 20261006 ZJH 目标启用表
    o.insert(QStringLiteral("objectPos"), s.nObjectPos);                            // 20261006 ZJH 对象位置下标
    o.insert(QStringLiteral("objectAngle"), s.nObjectAngle);                        // 20261006 ZJH 对象角度下标
    o.insert(QStringLiteral("targetPos"), s.nTargetPos);                            // 20261006 ZJH 目标位置下标
    o.insert(QStringLiteral("targetAngle"), s.nTargetAngle);                        // 20261006 ZJH 目标角度下标
    o.insert(QStringLiteral("onlyUsedObject"), s.bOnlyUsedObject);                  // 20261006 ZJH 尺寸复核只用对象启用点
    o.insert(QStringLiteral("onlyUsedTarget"), s.bOnlyUsedTarget);                  // 20261006 ZJH 尺寸复核只用目标启用点
    return o;                                                                       // 20261006 ZJH 返回
}

// 20261006 ZJH P2-2a：读产品尺寸（对角补偿用；缺键保留缺省 0）
bool readProductSize(AlignJsonIn& parent, ProductSizeInfo* pOut, QString* pErr) {
    QJsonObject o;                                                                        // 20261006 ZJH 子对象
    if (!parent.optObject("productSize", &o, pErr)) return false;                         // 20261006 ZJH 不是对象
    if (o.isEmpty()) {                                                                    // 20261006 ZJH 缺键：保留缺省
        return true;                                                                      // 20261006 ZJH 不算错
    }
    AlignJsonIn in(o, parent.pathOf(QStringLiteral("productSize")));                      // 20261006 ZJH 子读取器
    ProductSizeInfo z = *pOut;                                                            // 20261006 ZJH 从缺省起
    if (!in.optDouble("objectL1", &z.dObjectL1, pErr)) return false;                      // 20261006 ZJH 对象长 L1（mm；≤0 时对角补偿运行期报错，这里不拦：BV 存得下）
    if (!in.optDouble("objectW1", &z.dObjectW1, pErr)) return false;                      // 20261006 ZJH 对象宽 W1
    if (!in.optDouble("targetL2", &z.dTargetL2, pErr)) return false;                      // 20261006 ZJH 目标长 L2
    if (!in.optDouble("targetW2", &z.dTargetW2, pErr)) return false;                      // 20261006 ZJH 目标宽 W2
    if (!in.optBool("offsetXYEnable", &z.bOffsetXYEnable, pErr)) return false;            // 20261006 ZJH 叠加尺寸差平移
    if (!in.optDouble("f1", &z.dF1, pErr)) return false;                                  // 20261006 ZJH X 向边距 F1
    if (!in.optDouble("f2", &z.dF2, pErr)) return false;                                  // 20261006 ZJH Y 向边距 F2
    *pOut = z;                                                                            // 20261006 ZJH 输出
    return true;                                                                          // 20261006 ZJH 成功
}

// 20261006 ZJH P2-2a：写产品尺寸
QJsonObject productSizeJson(const ProductSizeInfo& z) {
    QJsonObject o;                                                       // 20261006 ZJH 结果
    o.insert(QStringLiteral("objectL1"), z.dObjectL1);                   // 20261006 ZJH 对象长
    o.insert(QStringLiteral("objectW1"), z.dObjectW1);                   // 20261006 ZJH 对象宽
    o.insert(QStringLiteral("targetL2"), z.dTargetL2);                   // 20261006 ZJH 目标长
    o.insert(QStringLiteral("targetW2"), z.dTargetW2);                   // 20261006 ZJH 目标宽
    o.insert(QStringLiteral("offsetXYEnable"), z.bOffsetXYEnable);       // 20261006 ZJH 叠加尺寸差平移
    o.insert(QStringLiteral("f1"), z.dF1);                               // 20261006 ZJH X 向边距
    o.insert(QStringLiteral("f2"), z.dF2);                               // 20261006 ZJH Y 向边距
    return o;                                                            // 20261006 ZJH 返回
}

// 20261006 ZJH P2-2a：读八字参数（缺键保留缺省：关、顺八字、0°）
bool readEightShape(AlignJsonIn& parent, EightShapeParam* pOut, QString* pErr) {
    QJsonObject o;                                                                  // 20261006 ZJH 子对象
    if (!parent.optObject("eightShape", &o, pErr)) return false;                    // 20261006 ZJH 不是对象
    if (o.isEmpty()) {                                                              // 20261006 ZJH 缺键：保留缺省
        return true;                                                                // 20261006 ZJH 不算错
    }
    AlignJsonIn in(o, parent.pathOf(QStringLiteral("eightShape")));                 // 20261006 ZJH 子读取器
    EightShapeParam e = *pOut;                                                      // 20261006 ZJH 从缺省起
    if (!in.optBool("enable", &e.bEnable, pErr)) return false;                      // 20261006 ZJH 启用
    if (!in.optInt("mode", &e.nMode, 0, 1, pErr)) return false;                     // 20261006 ZJH 0 顺八字 / 1 逆八字（BV 只判 == 0）
    if (!in.optDouble("angle", &e.dAngleDeg, pErr)) return false;                   // 20261006 ZJH 八字角（度）
    *pOut = e;                                                                      // 20261006 ZJH 输出
    return true;                                                                    // 20261006 ZJH 成功
}

// 20261006 ZJH P2-2a：写八字参数
QJsonObject eightShapeJson(const EightShapeParam& e) {
    QJsonObject o;                                            // 20261006 ZJH 结果
    o.insert(QStringLiteral("enable"), e.bEnable);            // 20261006 ZJH 启用
    o.insert(QStringLiteral("mode"), e.nMode);                // 20261006 ZJH 模式
    o.insert(QStringLiteral("angle"), e.dAngleDeg);           // 20261006 ZJH 角度
    return o;                                                 // 20261006 ZJH 返回
}

// 20261006 ZJH P2-2a：读分区域补偿（缺键保留缺省 0、1、1、10/10、300/300、0）；启用时按 validateRegionOffsetConfig 校验
// （行 × 列 ≤ 25、行列 ≥ 1、起点尺寸有限——BV 只靠界面限制，行或列为 0 时运行期除零，D-113）
bool readRegionOffset(AlignJsonIn& parent, AlignOffsetByArea* pOut, QString* pErr) {
    QJsonObject o;                                                                     // 20261006 ZJH 子对象
    if (!parent.optObject("regionOffset", &o, pErr)) return false;                     // 20261006 ZJH 不是对象
    if (o.isEmpty()) {                                                                 // 20261006 ZJH 缺键：保留缺省
        return true;                                                                   // 20261006 ZJH 不算错
    }
    const QString strPath = parent.pathOf(QStringLiteral("regionOffset"));             // 20261006 ZJH 报错路径
    AlignJsonIn in(o, strPath);                                                        // 20261006 ZJH 子读取器
    AlignOffsetByArea a = *pOut;                                                       // 20261006 ZJH 从缺省起
    if (!in.optBool("enable", &a.bEnable, pErr)) return false;                         // 20261006 ZJH 启用
    if (!in.optInt("rows", &a.nRows, 0, 1000, pErr)) return false;                     // 20261006 ZJH 行数（启用时下面再按 ≤ 25 校）
    if (!in.optInt("cols", &a.nCols, 0, 1000, pErr)) return false;                     // 20261006 ZJH 列数
    if (!in.optDouble("startX", &a.dStartX, pErr)) return false;                       // 20261006 ZJH 区域起点 X（像素）
    if (!in.optDouble("startY", &a.dStartY, pErr)) return false;                       // 20261006 ZJH 区域起点 Y
    if (!in.optDouble("width", &a.dWidth, pErr)) return false;                         // 20261006 ZJH 区域宽
    if (!in.optDouble("height", &a.dHeight, pErr)) return false;                       // 20261006 ZJH 区域高
    if (!in.optInt("searchType", &a.nSearchType, -1000000, 1000000, pErr)) return false;   // 20261006 ZJH 中点来源 0 对象 / 1 目标（其它值 BV 不改号）
    // 20261006 ZJH 启用时配置必须合法（不启用时 BV 不读这些值，存什么都行）
    if (a.bEnable && validateRegionOffsetConfig(a) != AlignStatus::Ok) {
        return fail(pErr, QCoreApplication::translate("AlignProduct", "%1 启用了分区域补偿，但行 %2 × 列 %3 不在 1..25 内（行、列都至少 1）或区域尺寸不是有限数")
                              .arg(strPath).arg(a.nRows).arg(a.nCols));
    }
    *pOut = a;                                                                         // 20261006 ZJH 输出
    return true;                                                                       // 20261006 ZJH 成功
}

// 20261006 ZJH P2-2a：写分区域补偿
QJsonObject regionOffsetJson(const AlignOffsetByArea& a) {
    QJsonObject o;                                                // 20261006 ZJH 结果
    o.insert(QStringLiteral("enable"), a.bEnable);                // 20261006 ZJH 启用
    o.insert(QStringLiteral("rows"), a.nRows);                    // 20261006 ZJH 行数
    o.insert(QStringLiteral("cols"), a.nCols);                    // 20261006 ZJH 列数
    o.insert(QStringLiteral("startX"), a.dStartX);                // 20261006 ZJH 起点 X
    o.insert(QStringLiteral("startY"), a.dStartY);                // 20261006 ZJH 起点 Y
    o.insert(QStringLiteral("width"), a.dWidth);                  // 20261006 ZJH 宽
    o.insert(QStringLiteral("height"), a.dHeight);                // 20261006 ZJH 高
    o.insert(QStringLiteral("searchType"), a.nSearchType);        // 20261006 ZJH 中点来源
    return o;                                                     // 20261006 ZJH 返回
}

// 20261006 ZJH P2-3：虚拟对象偏移表的项数上限 = 位置数上限 ×（1 + 扩展数上限）（BV VirtualObjectMarkPatternNum = N·(1+MaxExt)）
constexpr int kMaxVirtualObjectOffsets = kMaxPatNum * kMaxCheckGroups;

// 20261006 ZJH P2-3：读虚拟对象偏移表 [[x,y,d] × n]（变长，0..64 项；缺键 = 空表，按全 0 用）
bool readVirtualObjectOffsets(AlignJsonIn& in, QVector<OffsetEntry>* pOut, QString* pErr) {
    QJsonArray arr;                                                                     // 20261006 ZJH 数组
    bool bPresent = false;                                                              // 20261006 ZJH 写没写
    if (!in.optArray("virtualObjectOffsets", &arr, &bPresent, pErr)) return false;      // 20261006 ZJH 类型不对
    if (!bPresent) {                                                                    // 20261006 ZJH 缺键：空表
        return true;                                                                    // 20261006 ZJH 不算错
    }
    const QString strPath = in.pathOf(QStringLiteral("virtualObjectOffsets"));          // 20261006 ZJH 报错路径
    // 20261006 ZJH 项数超上限：配错了（位置数 16 × 4 组已是最大形状）
    if (arr.size() > kMaxVirtualObjectOffsets) {
        return fail(pErr, QCoreApplication::translate("AlignProduct", "%1 最多 %2 项，当前 %3 项").arg(strPath).arg(kMaxVirtualObjectOffsets).arg(arr.size()));
    }
    QVector<OffsetEntry> vec;                                                           // 20261006 ZJH 先读进临时表：中途失败时输出不动
    for (int i = 0; i < arr.size(); ++i) {                                              // 20261006 ZJH 逐项，边界 = 数组长度
        OffsetEntry e;                                                                  // 20261006 ZJH 一项
        if (!alignOffsetFrom(arr.at(i), alignIndexPath(strPath, i), &e, pErr)) return false;   // 20261006 ZJH [x, y, d]
        vec.push_back(e);                                                               // 20261006 ZJH 收下
    }
    *pOut = vec;   // 20261006 ZJH 输出
    return true;   // 20261006 ZJH 成功
}

// 20261006 ZJH P2-3：读位置虚拟设置（缺键保留缺省：全关、模式 0）；模式只收 0..3（BV 界面只有四项，其它值各处 switch 落 default 回失败）
bool readPositionVirtual(AlignJsonIn& parent, PositionVirtualInfo* pOut, QString* pErr) {
    QJsonObject o;                                                                      // 20261006 ZJH 子对象
    if (!parent.optObject("positionVirtual", &o, pErr)) return false;                   // 20261006 ZJH 不是对象
    if (o.isEmpty()) {                                                                  // 20261006 ZJH 缺键：保留缺省
        return true;                                                                    // 20261006 ZJH 不算错
    }
    AlignJsonIn in(o, parent.pathOf(QStringLiteral("positionVirtual")));                // 20261006 ZJH 子读取器
    PositionVirtualInfo v = *pOut;                                                      // 20261006 ZJH 从缺省起
    if (!in.optBool("objectEnable", &v.bObjectEnable, pErr)) return false;              // 20261006 ZJH 对象侧开关
    if (!in.optBool("targetEnable", &v.bTargetEnable, pErr)) return false;              // 20261006 ZJH 目标侧开关
    if (!in.optInt("objectMode", &v.nObjectMode, 0, 3, pErr)) return false;             // 20261006 ZJH 对象模式 0..3
    if (!in.optInt("targetMode", &v.nTargetMode, 0, 3, pErr)) return false;             // 20261006 ZJH 目标模式 0..3
    *pOut = v;                                                                          // 20261006 ZJH 输出
    return true;                                                                        // 20261006 ZJH 成功
}

// 20261006 ZJH P2-3：写位置虚拟设置
QJsonObject positionVirtualJson(const PositionVirtualInfo& v) {
    QJsonObject o;                                                  // 20261006 ZJH 结果
    o.insert(QStringLiteral("objectEnable"), v.bObjectEnable);      // 20261006 ZJH 对象侧开关
    o.insert(QStringLiteral("targetEnable"), v.bTargetEnable);      // 20261006 ZJH 目标侧开关
    o.insert(QStringLiteral("objectMode"), v.nObjectMode);          // 20261006 ZJH 对象模式
    o.insert(QStringLiteral("targetMode"), v.nTargetMode);          // 20261006 ZJH 目标模式
    return o;                                                       // 20261006 ZJH 返回
}

// 20261005 ZJH 读一个品种
bool readProduct(const QJsonObject& o, const QString& strPath, AlignProduct* pOut, QString* pErr) {
    AlignJsonIn in(o, strPath);   // 20261005 ZJH 读取器
    AlignProduct p;               // 20261005 ZJH 从结构缺省起
    if (!in.optString("name", &p.strName, pErr)) return false;                                   // 20261005 ZJH 品种名
    double adPrec[3] = {p.precision.dX, p.precision.dY, p.precision.dD};                         // 20261005 ZJH 精度三值
    if (!in.optDoubles("precision", adPrec, 3, pErr)) return false;                              // 20261005 ZJH [x, y, d]
    if (adPrec[0] < 0.0 || adPrec[1] < 0.0 || adPrec[2] < 0.0) {                                 // 20261005 ZJH 精度必须非负（R-38）
        return fail(pErr, QCoreApplication::translate("AlignProduct", "%1 不能为负").arg(in.pathOf(QStringLiteral("precision"))));
    }
    p.precision.dX = adPrec[0];   // 20261005 ZJH X 精度
    p.precision.dY = adPrec[1];   // 20261005 ZJH Y 精度
    p.precision.dD = adPrec[2];   // 20261005 ZJH D 精度
    if (!in.optInt("maxTimes", &p.precision.nMaxTimes, 0, kAlignMaxAlignTimes, pErr)) return false;     // 20261005 ZJH 最多对位次数
    if (!in.optEnum("precisionType", &p.precision.eType, 0, 1, pErr)) return false;                     // 20261005 ZJH 0 产品 / 1 平台
    if (!in.optInt("targetDelayMs", &p.nTargetSearchDelayMs, 0, kMaxDelayMs, pErr)) return false;       // 20261005 ZJH 目标延时
    if (!in.optInt("objectDelayMs", &p.nObjectSearchDelayMs, 0, kMaxDelayMs, pErr)) return false;       // 20261005 ZJH 对象延时
    if (!in.optInt("objectDelay2Ms", &p.nObjectSearchDelay2Ms, 0, kMaxDelayMs, pErr)) return false;     // 20261005 ZJH 对象第二次延时
    if (!in.optBool("objectDelay2Enable", &p.bObjectSearchDelay2Enable, pErr)) return false;            // 20261005 ZJH 第二次延时开关
    if (!in.optBool("offsetReverseX", &p.offsetFlags.bReverseX, pErr)) return false;                   // 20261005 ZJH 补偿 X 取反
    if (!in.optBool("offsetReverseY", &p.offsetFlags.bReverseY, pErr)) return false;                   // 20261005 ZJH 补偿 Y 取反
    if (!in.optBool("offsetReverseD", &p.offsetFlags.bReverseD, pErr)) return false;                   // 20261005 ZJH 补偿 D 取反
    if (!in.optBool("offsetSwapXY", &p.offsetFlags.bSwapXY, pErr)) return false;                       // 20261005 ZJH 补偿 X/Y 对调
    if (!in.optEnum("offsetCoord", &p.eOffsetCoord, 0, 4, pErr)) return false;                         // 20261005 ZJH 补偿坐标系 0..4
    if (!in.optOffset("baseOffset", &p.baseOffset, pErr)) return false;                                // 20261005 ZJH 基础补偿
    if (!readOffsetTable(in, "offsets", &p.arrOffset, pErr)) return false;                             // 20261005 ZJH 补偿表 25 组
    QJsonArray arrTips;                                                                                // 20261005 ZJH 补偿备注
    bool bTips = false;                                                                                // 20261005 ZJH 写没写
    if (!in.optArray("offsetTips", &arrTips, &bTips, pErr)) return false;                              // 20261005 ZJH 取数组
    if (bTips) {                                                                                       // 20261005 ZJH 写了才替换缺省
        const QString strTipPath = in.pathOf(QStringLiteral("offsetTips"));                            // 20261005 ZJH 报错路径
        if (arrTips.size() != kOffsetGroupCount) {                                                     // 20261005 ZJH 恰好 25 条
            return fail(pErr, QCoreApplication::translate("AlignProduct", "%1 应为 %2 组，当前 %3 组").arg(strTipPath).arg(kOffsetGroupCount).arg(arrTips.size()));
        }
        for (int i = 0; i < kOffsetGroupCount; ++i) {                                                  // 20261005 ZJH 逐条，边界 = 25
            if (!arrTips.at(i).isString()) {                                                           // 20261005 ZJH 必须是字符串
                return fail(pErr, QCoreApplication::translate("AlignProduct", "%1 应为字符串").arg(alignIndexPath(strTipPath, i)));
            }
            p.arrOffsetTip[static_cast<std::size_t>(i)] = arrTips.at(i).toString();                    // 20261005 ZJH 第 i 条
        }
    }
    if (!in.optBool("targetOffsetEnable", &p.bTargetOffsetEnable, pErr)) return false;                 // 20261005 ZJH 目标补偿
    if (!in.optBool("targetOffsetToPlc", &p.bTargetOffsetToPlc, pErr)) return false;                   // 20261005 ZJH 目标补偿发 PLC
    if (!in.optVec2("targetOffset", &p.vTargetOffset, pErr)) return false;                             // 20261005 ZJH 目标补偿值
    if (!readOffsetTable(in, "benchOffsets", &p.arrBenchOffset, pErr)) return false;                   // 20261005 ZJH 下料补偿 25 组
    if (!in.optBool("targetFixOffsetEnable", &p.bTargetFixOffsetEnable, pErr)) return false;           // 20261005 ZJH 目标固定补偿
    if (!in.optInt("targetFixOffsetType", &p.nTargetFixOffsetType, 0, 1, pErr)) return false;          // 20261005 ZJH 0 按产品 / 1 按二维码
    if (!readOffsetTable(in, "targetFixOffsets", &p.arrTargetFixOffset, pErr)) return false;           // 20261005 ZJH 目标固定补偿 25 组
    if (!in.optBool("outputReverseX", &p.outputReverse.bReverseX, pErr)) return false;                 // 20261005 ZJH 输出 X 反向
    if (!in.optBool("outputReverseY", &p.outputReverse.bReverseY, pErr)) return false;                 // 20261005 ZJH 输出 Y 反向
    if (!in.optBool("outputReverseD", &p.outputReverse.bReverseD, pErr)) return false;                 // 20261005 ZJH 输出 D 反向
    if (!in.optEnum("mode2v2", &p.solve.e2v2, 0, 8, pErr)) return false;                               // 20261005 ZJH 2v2 方式 0..8
    if (!in.optEnum("mode3v3", &p.solve.e3v3, 0, 3, pErr)) return false;                               // 20261005 ZJH 3v3 方式 0..3
    if (!in.optEnum("mode4v4", &p.solve.e4v4, 0, 12, pErr)) return false;                              // 20261005 ZJH 4v4 方式 0..12
    if (!in.optEnum("mode5v5", &p.solve.e5v5, 0, 5, pErr)) return false;                               // 20261005 ZJH 5v5 方式 0..5
    if (!in.optDoubleRange("weight", &p.solve.dWeight, 0.0, 1.0, pErr)) return false;                  // 20261005 ZJH 权重 [0,1]
    if (!in.optInt("circlePos", &p.solve.nCirclePos, 0, kMaxPatNum - 1, pErr)) return false;           // 20261005 ZJH 圆孔位置
    if (!in.optEnum("moveType", &p.solve.eMove, 0, 6, pErr)) return false;                             // 20261005 ZJH 移动类型 0..6
    if (!in.optEnum("verticalMode", &p.solve.eVertical, 0, 2, pErr)) return false;                     // 20261005 ZJH 垂直模式 0..2
    if (!in.optBool("angleVertical", &p.solve.bAngleVertical, pErr)) return false;                     // 20261005 ZJH 角度垂直开关
    if (!in.optEnum("rigidMethod", &p.solve.eRigid, 0, 1, pErr)) return false;                         // 20261005 ZJH 刚体最小二乘方法
    if (!readPosSet(in, &p.solve.posSet, pErr)) return false;                                          // 20261006 ZJH P2-2a 自选点设置
    if (!in.optBool("fix5v5OffsetCirclePos4", &p.solve.bFix5v5OffsetCirclePos4, pErr)) return false;   // 20261006 ZJH K-12 修正开关：5v5 补偿位姿圆位置 4
    bool bLegacyFix5v5Custom = false;                                                                  // 20261006 ZJH 已删的 K-12 自选点开关（D-112 勘误）：只为兼容旧文件
    if (!in.optBool("fix5v5OffsetCustom", &bLegacyFix5v5Custom, pErr)) return false;                   // 20261006 ZJH 读到即丢（标记已读，不进 extra、写回不再出现）；类型不对照常点名拒读
    if (!in.optInt("positionMode", &p.nPositionMode, 0, 1, pErr)) return false;                        // 20261006 ZJH 对角补偿模式 0 / 1
    if (!readProductSize(in, &p.size, pErr)) return false;                                             // 20261006 ZJH 产品尺寸（对角补偿）
    if (!readEightShape(in, &p.eightShape, pErr)) return false;                                        // 20261006 ZJH 八字
    if (!readRegionOffset(in, &p.regionOffset, pErr)) return false;                                    // 20261006 ZJH 分区域补偿
    if (!in.optBool("virtualObjectEnable", &p.bVirtualObjectEnable, pErr)) return false;               // 20261006 ZJH P2-3 虚拟对象使能
    if (!readVirtualObjectOffsets(in, &p.vecVirtualObjectOffset, pErr)) return false;                  // 20261006 ZJH P2-3 虚拟对象偏移表
    if (!readPositionVirtual(in, &p.positionVirtual, pErr)) return false;                              // 20261006 ZJH P2-3 位置虚拟
    QJsonArray arrChecks;                                                                           // 20261005 ZJH 检查组
    bool bChecks = false;                                                                              // 20261005 ZJH 写没写
    if (!in.optArray("checks", &arrChecks, &bChecks, pErr)) return false;                              // 20261005 ZJH 取数组
    if (bChecks) {                                                                                     // 20261005 ZJH 写了才替换缺省
        const QString strCheckPath = in.pathOf(QStringLiteral("checks"));                              // 20261005 ZJH 报错路径
        if (arrChecks.isEmpty() || arrChecks.size() > kMaxCheckGroups) {                               // 20261005 ZJH 1..4 组（1 + 扩展数）
            return fail(pErr, QCoreApplication::translate("AlignProduct", "%1 应有 1..%2 组，当前 %3 组").arg(strCheckPath).arg(kMaxCheckGroups).arg(arrChecks.size()));
        }
        p.vecChecks.clear();                                                                           // 20261005 ZJH 清掉缺省的一组
        for (int e = 0; e < arrChecks.size(); ++e) {                                                   // 20261005 ZJH 逐组，边界 = 数组长度
            const QString strOne = alignIndexPath(strCheckPath, e);                                    // 20261005 ZJH 组路径
            QJsonObject oCheck;                                                                        // 20261005 ZJH 组对象
            if (!alignObjectFrom(arrChecks.at(e), strOne, &oCheck, pErr)) return false;                // 20261005 ZJH 必须是对象
            AlignCheckInfo c;                                                                          // 20261005 ZJH 一组
            if (!readCheck(oCheck, strOne, &c, pErr)) return false;                                    // 20261005 ZJH 读
            p.vecChecks.push_back(c);                                                                  // 20261005 ZJH 收下
        }
    }
    if (!readTemplateSet(in, "target", &p.target, pErr)) return false;                                 // 20261005 ZJH 目标模板设置
    if (!readTemplateSet(in, "object", &p.object, pErr)) return false;                                 // 20261005 ZJH 对象模板设置
    QJsonArray arrCams;                                                                                // 20261005 ZJH 品种级相机
    if (!in.optArray("cameras", &arrCams, nullptr, pErr)) return false;                                // 20261005 ZJH 取数组（缺 = 没有 Camera.xml）
    QSet<int> setCam;                                                                                  // 20261005 ZJH 相机号查重
    for (int i = 0; i < arrCams.size(); ++i) {                                                         // 20261005 ZJH 逐台，边界 = 数组长度
        const QString strCamPath = alignIndexPath(in.pathOf(QStringLiteral("cameras")), i);            // 20261005 ZJH 路径
        QJsonObject oCam;                                                                              // 20261005 ZJH 元素对象
        if (!alignObjectFrom(arrCams.at(i), strCamPath, &oCam, pErr)) return false;                    // 20261005 ZJH 必须是对象
        AlignProductCamera c;                                                                          // 20261005 ZJH 一台
        if (!readCamera(oCam, strCamPath, &c, pErr)) return false;                                     // 20261005 ZJH 读
        if (setCam.contains(c.nCamIndex)) {                                                            // 20261005 ZJH 同一相机两份参数：下发哪份全看顺序
            return fail(pErr, QCoreApplication::translate("AlignProduct", "%1：相机号 %2 重复").arg(strCamPath).arg(c.nCamIndex));
        }
        setCam.insert(c.nCamIndex);                                                                    // 20261005 ZJH 登记
        p.vecCameras.push_back(c);                                                                     // 20261005 ZJH 收下
    }
    p.extra = in.extra();   // 20261005 ZJH 未知键（P2+ 字段原样保留）
    p.extra.remove(QLatin1String(kAlignLegacyTplNotLoadedKey));   // 20261006 ZJH P1-7 迁移：P1-5b 的「模板没装进位置工位」登记作废，读到即丢（之后存盘不再写）
    *pOut = p;              // 20261005 ZJH 输出
    return true;            // 20261005 ZJH 成功
}

// 20261005 ZJH 写一个品种
QJsonObject productJson(const AlignProduct& p) {
    QJsonObject o = p.extra;                                                                  // 20261005 ZJH 先铺未知键
    o.insert(QStringLiteral("name"), p.strName);                                              // 20261005 ZJH 品种名
    const double adPrec[3] = {p.precision.dX, p.precision.dY, p.precision.dD};                // 20261005 ZJH 精度三值
    o.insert(QStringLiteral("precision"), alignDoublesJson(adPrec, 3));                       // 20261005 ZJH [x, y, d]
    o.insert(QStringLiteral("maxTimes"), p.precision.nMaxTimes);                              // 20261005 ZJH 最多对位次数
    o.insert(QStringLiteral("precisionType"), static_cast<int>(p.precision.eType));           // 20261005 ZJH 精度口径
    o.insert(QStringLiteral("targetDelayMs"), p.nTargetSearchDelayMs);                        // 20261005 ZJH 目标延时
    o.insert(QStringLiteral("objectDelayMs"), p.nObjectSearchDelayMs);                        // 20261005 ZJH 对象延时
    o.insert(QStringLiteral("objectDelay2Ms"), p.nObjectSearchDelay2Ms);                      // 20261005 ZJH 对象第二次延时
    o.insert(QStringLiteral("objectDelay2Enable"), p.bObjectSearchDelay2Enable);              // 20261005 ZJH 第二次延时开关
    o.insert(QStringLiteral("offsetReverseX"), p.offsetFlags.bReverseX);                      // 20261005 ZJH 补偿 X 取反
    o.insert(QStringLiteral("offsetReverseY"), p.offsetFlags.bReverseY);                      // 20261005 ZJH 补偿 Y 取反
    o.insert(QStringLiteral("offsetReverseD"), p.offsetFlags.bReverseD);                      // 20261005 ZJH 补偿 D 取反
    o.insert(QStringLiteral("offsetSwapXY"), p.offsetFlags.bSwapXY);                          // 20261005 ZJH 补偿 X/Y 对调
    o.insert(QStringLiteral("offsetCoord"), static_cast<int>(p.eOffsetCoord));                // 20261005 ZJH 补偿坐标系
    o.insert(QStringLiteral("baseOffset"), alignOffsetJson(p.baseOffset));                    // 20261005 ZJH 基础补偿
    o.insert(QStringLiteral("offsets"), offsetTableJson(p.arrOffset));                        // 20261005 ZJH 补偿表
    QJsonArray arrTips;                                                                       // 20261005 ZJH 补偿备注
    for (const QString& strTip : p.arrOffsetTip) {                                            // 20261005 ZJH 逐条
        arrTips.append(strTip);                                                               // 20261005 ZJH 追加
    }
    o.insert(QStringLiteral("offsetTips"), arrTips);                                          // 20261005 ZJH 写入
    o.insert(QStringLiteral("targetOffsetEnable"), p.bTargetOffsetEnable);                    // 20261005 ZJH 目标补偿
    o.insert(QStringLiteral("targetOffsetToPlc"), p.bTargetOffsetToPlc);                      // 20261005 ZJH 目标补偿发 PLC
    o.insert(QStringLiteral("targetOffset"), alignVec2Json(p.vTargetOffset));                 // 20261005 ZJH 目标补偿值
    o.insert(QStringLiteral("benchOffsets"), offsetTableJson(p.arrBenchOffset));              // 20261005 ZJH 下料补偿
    o.insert(QStringLiteral("targetFixOffsetEnable"), p.bTargetFixOffsetEnable);              // 20261005 ZJH 目标固定补偿
    o.insert(QStringLiteral("targetFixOffsetType"), p.nTargetFixOffsetType);                  // 20261005 ZJH 固定补偿类型
    o.insert(QStringLiteral("targetFixOffsets"), offsetTableJson(p.arrTargetFixOffset));      // 20261005 ZJH 目标固定补偿表
    o.insert(QStringLiteral("outputReverseX"), p.outputReverse.bReverseX);                    // 20261005 ZJH 输出 X 反向
    o.insert(QStringLiteral("outputReverseY"), p.outputReverse.bReverseY);                    // 20261005 ZJH 输出 Y 反向
    o.insert(QStringLiteral("outputReverseD"), p.outputReverse.bReverseD);                    // 20261005 ZJH 输出 D 反向
    o.insert(QStringLiteral("mode2v2"), static_cast<int>(p.solve.e2v2));                      // 20261005 ZJH 2v2 方式
    o.insert(QStringLiteral("mode3v3"), static_cast<int>(p.solve.e3v3));                      // 20261005 ZJH 3v3 方式
    o.insert(QStringLiteral("mode4v4"), static_cast<int>(p.solve.e4v4));                      // 20261005 ZJH 4v4 方式
    o.insert(QStringLiteral("mode5v5"), static_cast<int>(p.solve.e5v5));                      // 20261005 ZJH 5v5 方式
    o.insert(QStringLiteral("weight"), p.solve.dWeight);                                      // 20261005 ZJH 权重
    o.insert(QStringLiteral("circlePos"), p.solve.nCirclePos);                                // 20261005 ZJH 圆孔位置
    o.insert(QStringLiteral("moveType"), static_cast<int>(p.solve.eMove));                    // 20261005 ZJH 移动类型
    o.insert(QStringLiteral("verticalMode"), static_cast<int>(p.solve.eVertical));            // 20261005 ZJH 垂直模式
    o.insert(QStringLiteral("angleVertical"), p.solve.bAngleVertical);                        // 20261005 ZJH 角度垂直开关
    o.insert(QStringLiteral("rigidMethod"), static_cast<int>(p.solve.eRigid));                // 20261005 ZJH 刚体方法
    o.insert(QStringLiteral("posSet"), posSetJson(p.solve.posSet));                           // 20261006 ZJH P2-2a 自选点设置
    o.insert(QStringLiteral("fix5v5OffsetCirclePos4"), p.solve.bFix5v5OffsetCirclePos4);      // 20261006 ZJH K-12 修正开关
    o.insert(QStringLiteral("positionMode"), p.nPositionMode);                                // 20261006 ZJH 对角补偿模式
    o.insert(QStringLiteral("productSize"), productSizeJson(p.size));                         // 20261006 ZJH 产品尺寸
    o.insert(QStringLiteral("eightShape"), eightShapeJson(p.eightShape));                     // 20261006 ZJH 八字
    o.insert(QStringLiteral("regionOffset"), regionOffsetJson(p.regionOffset));               // 20261006 ZJH 分区域补偿
    o.insert(QStringLiteral("virtualObjectEnable"), p.bVirtualObjectEnable);                  // 20261006 ZJH P2-3 虚拟对象使能
    QJsonArray arrVirtual;                                                                    // 20261006 ZJH P2-3 虚拟对象偏移表
    for (const OffsetEntry& e : p.vecVirtualObjectOffset) {                                   // 20261006 ZJH 逐项
        arrVirtual.append(alignOffsetJson(e));                                                // 20261006 ZJH [x, y, d]
    }
    o.insert(QStringLiteral("virtualObjectOffsets"), arrVirtual);                             // 20261006 ZJH 写入（空表写 []）
    o.insert(QStringLiteral("positionVirtual"), positionVirtualJson(p.positionVirtual));      // 20261006 ZJH P2-3 位置虚拟
    QJsonArray arrChecks;                                                                    // 20261005 ZJH 检查组
    for (const AlignCheckInfo& c : p.vecChecks) {                                             // 20261005 ZJH 逐组
        arrChecks.append(checkJson(c));                                                       // 20261005 ZJH 追加
    }
    o.insert(QStringLiteral("checks"), arrChecks);                                            // 20261005 ZJH 写入
    o.insert(QStringLiteral("target"), templateSetJson(p.target));                            // 20261005 ZJH 目标模板设置
    o.insert(QStringLiteral("object"), templateSetJson(p.object));                            // 20261005 ZJH 对象模板设置
    QJsonArray arrCams;                                                                       // 20261005 ZJH 品种级相机
    for (const AlignProductCamera& c : p.vecCameras) {                                        // 20261005 ZJH 逐台
        arrCams.append(cameraJson(c));                                                        // 20261005 ZJH 追加
    }
    o.insert(QStringLiteral("cameras"), arrCams);                                             // 20261005 ZJH 写入（空数组 = 没有 Camera.xml）
    return o;   // 20261005 ZJH 返回
}

// 20261005 ZJH 读一个大品种。nProductCount：品种总数（小品种下标的上界）
bool readFamily(const QJsonObject& o, const QString& strPath, int nProductCount, AlignProductFamily* pOut, QString* pErr) {
    AlignJsonIn in(o, strPath);   // 20261005 ZJH 读取器
    AlignProductFamily f;         // 20261005 ZJH 结果
    if (!in.optString("name", &f.strName, pErr)) return false;            // 20261005 ZJH 大品种名
    QJsonArray arrChildren;                                               // 20261005 ZJH 小品种下标
    if (!in.optArray("children", &arrChildren, nullptr, pErr)) return false;   // 20261005 ZJH 取数组
    for (int j = 0; j < arrChildren.size(); ++j) {                        // 20261005 ZJH 逐个，边界 = 数组长度
        const QString strOne = alignIndexPath(in.pathOf(QStringLiteral("children")), j);   // 20261005 ZJH 路径
        const QJsonValue v = arrChildren.at(j);                           // 20261005 ZJH 元素
        const double dValue = v.toDouble(-1.0);                           // 20261005 ZJH 非数字给 −1（落到下面的越界报错）
        // 20261005 ZJH 必须是 [0, 品种数) 的整数：先判范围再判整值（先转 int 会让超大值溢出）
        if (!v.isDouble() || dValue < 0.0 || dValue >= static_cast<double>(nProductCount) || std::floor(dValue) != dValue) {
            return fail(pErr, QCoreApplication::translate("AlignProduct", "%1 应为 [0, %2) 的品种下标").arg(strOne).arg(nProductCount));
        }
        f.vecChildren.push_back(static_cast<int>(dValue));                // 20261005 ZJH 收下
    }
    QJsonArray arrNames;                                                  // 20261005 ZJH 小品种名
    bool bNames = false;                                                  // 20261005 ZJH 写没写
    if (!in.optArray("childNames", &arrNames, &bNames, pErr)) return false;   // 20261005 ZJH 取数组
    if (bNames && arrNames.size() != f.vecChildren.size()) {              // 20261005 ZJH 名字与下标必须一一对应
        return fail(pErr, QCoreApplication::translate("AlignProduct", "%1 与 children 长度不一致").arg(in.pathOf(QStringLiteral("childNames"))));
    }
    for (int j = 0; j < f.vecChildren.size(); ++j) {                      // 20261005 ZJH 逐个名字，边界 = 小品种数
        f.lstChildNames << (bNames ? arrNames.at(j).toString() : QString());   // 20261005 ZJH 没写名字时给空串
    }
    const int nMaxLast = std::max(0, static_cast<int>(f.vecChildren.size()) - 1);   // 20261005 ZJH 上次小品种的上界
    if (!in.optInt("lastChild", &f.nLastChild, 0, nMaxLast, pErr)) return false;     // 20261005 ZJH 上次用的小品种
    f.extra = in.extra();   // 20261005 ZJH 未知键
    *pOut = f;              // 20261005 ZJH 输出
    return true;            // 20261005 ZJH 成功
}

// 20261005 ZJH 写一个大品种
QJsonObject familyJson(const AlignProductFamily& f) {
    QJsonObject o = f.extra;                                         // 20261005 ZJH 先铺未知键
    o.insert(QStringLiteral("name"), f.strName);                     // 20261005 ZJH 名字
    o.insert(QStringLiteral("lastChild"), f.nLastChild);             // 20261005 ZJH 上次小品种
    QJsonArray arrChildren;                                          // 20261005 ZJH 小品种下标
    for (const int n : f.vecChildren) {                              // 20261005 ZJH 逐个
        arrChildren.append(n);                                       // 20261005 ZJH 追加
    }
    o.insert(QStringLiteral("children"), arrChildren);               // 20261005 ZJH 写入
    o.insert(QStringLiteral("childNames"), QJsonArray::fromStringList(f.lstChildNames));   // 20261005 ZJH 小品种名
    return o;   // 20261005 ZJH 返回
}

}  // namespace

QString alignDefaultProductName() {
    return QStringLiteral("------");   // 20261005 ZJH BV 缺省名（6 个减号），不是界面文字
}

AlignProduct::AlignProduct() {
    arrOffsetTip.fill(alignDefaultProductName());   // 20261005 ZJH 25 条补偿备注都填 "------"（BV 新建品种的 Tip）
}

AlignProduct AlignProduct::makeDefault(int nPositionNum) {
    AlignProduct p;                                           // 20261005 ZJH 结构缺省
    const int nPos = std::max(0, nPositionNum);               // 20261005 ZJH 防御：负数按 0
    p.target.nPatNum = nPos;                                  // 20261005 ZJH 目标模板位置数 = 位置数
    p.object.nPatNum = nPos;                                  // 20261005 ZJH 对象模板位置数 = 位置数
    p.target.vecShutters.resize(nPos);                        // 20261005 ZJH 模板级曝光按位置数建满（每槽缺省值）
    p.object.vecShutters.resize(nPos);                        // 20261005 ZJH 同上
    return p;                                                 // 20261005 ZJH 返回新品种
}

bool AlignProductTable::fromJson(const QJsonObject& o, AlignProductTable* pOut, QString* pErr) {
    if (pOut == nullptr) {   // 20261005 ZJH 防御：调用方写错
        return fail(pErr, QCoreApplication::translate("AlignProduct", "AlignProductTable::fromJson：输出指针为空"));
    }
    AlignJsonIn in(o, QStringLiteral("products.json"));                     // 20261005 ZJH 顶层读取器（路径用文件名，现场一看就知道是哪份）
    if (!alignReadEnvelope(in, kAlignKindProducts, nullptr, pErr)) return false;   // 20261005 ZJH 文件头
    AlignProductTable t;                                                    // 20261005 ZJH 先在局部读
    QJsonArray arrProducts;                                                 // 20261005 ZJH 品种数组
    if (!in.optArray("products", &arrProducts, nullptr, pErr)) return false;   // 20261005 ZJH 取数组
    if (arrProducts.size() > kAlignMaxProducts) {                           // 20261005 ZJH 品种数越界
        return fail(pErr, QCoreApplication::translate("AlignProduct", "products.json 的品种数 %1 超过上限 %2").arg(arrProducts.size()).arg(kAlignMaxProducts));
    }
    for (int i = 0; i < arrProducts.size(); ++i) {                          // 20261005 ZJH 逐个品种，边界 = 数组长度
        // 20261005 ZJH 路径带 BV 编号（品种下标 0 → NNN 001），与 BV 目录对照着查
        const QString strPath = QStringLiteral("products.json.products[%1](%2)").arg(i).arg(alignProductFileStem(i));
        QJsonObject oProd;                                                  // 20261005 ZJH 元素对象
        if (!alignObjectFrom(arrProducts.at(i), strPath, &oProd, pErr)) return false;   // 20261005 ZJH 必须是对象
        AlignProduct p;                                                     // 20261005 ZJH 一个品种
        if (!readProduct(oProd, strPath, &p, pErr)) return false;           // 20261005 ZJH 读
        t.vecProducts.push_back(p);                                         // 20261005 ZJH 收下
    }
    const int nCount = static_cast<int>(t.vecProducts.size());              // 20261005 ZJH 品种数
    if (!in.optInt("currentIndex", &t.nCurrentIndex, 0, std::max(0, nCount - 1), pErr)) return false;   // 20261005 ZJH 当前品种在范围内
    QJsonArray arrFamilies;                                                 // 20261005 ZJH 大品种
    if (!in.optArray("families", &arrFamilies, nullptr, pErr)) return false;   // 20261005 ZJH 取数组
    for (int i = 0; i < arrFamilies.size(); ++i) {                          // 20261005 ZJH 逐个，边界 = 数组长度
        const QString strPath = alignIndexPath(in.pathOf(QStringLiteral("families")), i);   // 20261005 ZJH 路径
        QJsonObject oFam;                                                   // 20261005 ZJH 元素对象
        if (!alignObjectFrom(arrFamilies.at(i), strPath, &oFam, pErr)) return false;   // 20261005 ZJH 必须是对象
        AlignProductFamily f;                                               // 20261005 ZJH 一个大品种
        if (!readFamily(oFam, strPath, nCount, &f, pErr)) return false;     // 20261005 ZJH 读
        t.vecFamilies.push_back(f);                                         // 20261005 ZJH 收下
    }
    t.extra = in.extra();   // 20261005 ZJH 顶层未知键
    t.extra.remove(QLatin1String(kAlignLegacyTplNotLoadedDefaultKey));   // 20261006 ZJH P1-7 迁移：P1-5b 的新品种登记作废，读到即丢
    *pOut = t;              // 20261005 ZJH 全部合法，整体输出
    return true;            // 20261005 ZJH 成功
}

QJsonObject AlignProductTable::toJson() const {
    QJsonObject o = extra;                                       // 20261005 ZJH 先铺未知键
    alignWriteEnvelope(&o, kAlignKindProducts);                  // 20261005 ZJH 文件头
    o.insert(QStringLiteral("currentIndex"), nCurrentIndex);     // 20261005 ZJH 当前品种
    QJsonArray arrProducts;                                      // 20261005 ZJH 品种数组
    for (const AlignProduct& p : vecProducts) {                  // 20261005 ZJH 逐个品种
        arrProducts.append(productJson(p));                      // 20261005 ZJH 追加
    }
    o.insert(QStringLiteral("products"), arrProducts);           // 20261005 ZJH 写入
    QJsonArray arrFamilies;                                      // 20261005 ZJH 大品种
    for (const AlignProductFamily& f : vecFamilies) {            // 20261005 ZJH 逐个
        arrFamilies.append(familyJson(f));                       // 20261005 ZJH 追加
    }
    o.insert(QStringLiteral("families"), arrFamilies);           // 20261005 ZJH 写入
    return o;   // 20261005 ZJH 返回
}

void AlignProductTable::ensureCount(int nCount, int nPositionNum) {
    const int nTarget = std::min(nCount, kAlignMaxProducts);          // 20261005 ZJH 防御：不超过上限
    // 20261006 ZJH P1-7：新品种不再带「模板没装进位置工位」的登记（D-098 撤销）——它没有模板，拍照时定位节点自然报未训练（BV 同样无效）
    while (static_cast<int>(vecProducts.size()) < nTarget) {          // 20261005 ZJH 只补不删（S-CFG-08）：调小不处理
        vecProducts.push_back(AlignProduct::makeDefault(nPositionNum));   // 20261005 ZJH 追加一个缺省品种
    }
}

const AlignProduct* AlignProductTable::product(int nIndex) const {
    if (nIndex < 0 || nIndex >= static_cast<int>(vecProducts.size())) {   // 20261005 ZJH 越界
        return nullptr;                                                   // 20261005 ZJH 返回空
    }
    return &vecProducts.at(nIndex);   // 20261005 ZJH 返回品种
}

}  // namespace quartz::align
