// 20261005 ZJH BetterVision 对位复刻 P1-3（A 阶段）：SearchData 文件 search/NNN.json 的解析与写出（模型说明见 AlignSearchData.h）
#include "AlignSearchData.h"
#include "AlignJsonUtil.h"    // AlignJsonIn 与定长数组读写
#include <QCoreApplication>   // QCoreApplication::translate：报错原因在产生处翻译
#include <QJsonArray>         // 数组读写
#include <algorithm>          // std::max：缺省形状

namespace quartz::align {

namespace {

// 20261005 ZJH 写报错（pErr 可空），统一返回假
bool fail(QString* pErr, const QString& strMsg) {
    if (pErr != nullptr) {   // 20261005 ZJH 调用方要原因才写
        *pErr = strMsg;      // 20261005 ZJH 写入报错原文
    }
    return false;            // 20261005 ZJH 恒返回假
}

constexpr int kMaxSlots = 16;      // 20261005 ZJH 每侧槽数上限（= 位置数上限）
constexpr int kMaxCandidate = 4;   // 20261005 ZJH 模板号上限：0 = 基准 M0，1..4 = 候补 M1..M4

// 20261005 ZJH 读一个结果槽
bool readSlot(const QJsonObject& o, const QString& strPath, AlignSearchSlot* pOut, QString* pErr) {
    AlignJsonIn in(o, strPath);   // 20261005 ZJH 读取器
    AlignSearchSlot s;            // 20261005 ZJH 从缺省起（无效）
    if (!in.optBool("valid", &s.bValid, pErr)) return false;                          // 20261005 ZJH Valid
    if (!in.optVec2("pos", &s.coord.vPos, pErr)) return false;                        // 20261005 ZJH 主点 ImageX/Y
    if (!in.optDouble("angle", &s.coord.dAngle, pErr)) return false;                  // 20261005 ZJH 主点角度 ImageD
    QJsonArray arrAux;                                                                // 20261005 ZJH 辅助点
    bool bAux = false;                                                                // 20261005 ZJH 写没写
    if (!in.optArray("aux", &arrAux, &bAux, pErr)) return false;                      // 20261005 ZJH 取数组
    if (bAux) {                                                                       // 20261005 ZJH 写了才读
        const QString strAuxPath = in.pathOf(QStringLiteral("aux"));                  // 20261005 ZJH 报错路径
        if (arrAux.size() != kAuxPointCount) {                                        // 20261005 ZJH 恰好 4 个
            // 20261031 ZJH 辅助点个数不对：报出路径、应有个数与实际个数
            return fail(pErr, QCoreApplication::translate("AlignSearch", "%1 应为 %2 个辅助点，当前 %3 个").arg(strAuxPath).arg(kAuxPointCount).arg(arrAux.size()));
        }
        for (int a = 0; a < kAuxPointCount; ++a) {                                    // 20261005 ZJH 逐个辅助点，边界 = 4
            double ad[3] = {0.0, 0.0, 0.0};                                           // 20261005 ZJH [x, y, 角度]
            if (!alignDoublesFrom(arrAux.at(a), alignIndexPath(strAuxPath, a), ad, 3, pErr)) return false;   // 20261005 ZJH 读
            s.coord.arrAux[static_cast<std::size_t>(a)] = Vec2{ad[0], ad[1]};         // 20261005 ZJH 辅助点坐标
            s.coord.arrAuxAngle[static_cast<std::size_t>(a)] = ad[2];                 // 20261005 ZJH 辅助点角度
        }
    }
    if (!in.optAxis3("axis", &s.axisPlatform, pErr)) return false;                    // 20261005 ZJH 平台轴位
    if (!in.optVec2("camAxis", &s.vCamAxis, pErr)) return false;                      // 20261005 ZJH 相机轴位
    if (!in.optVec2("camAxisPlatform", &s.vCamAxisPlatform, pErr)) return false;      // 20261005 ZJH 相机所在轴位
    if (!in.optInt("candidate", &s.nCandidate, 0, kMaxCandidate, pErr)) return false;   // 20261005 ZJH 成功模板号 0..4
    s.extra = in.extra();   // 20261005 ZJH 未知键
    *pOut = s;              // 20261005 ZJH 输出
    return true;            // 20261005 ZJH 成功
}

// 20261005 ZJH 写一个结果槽
QJsonObject slotJson(const AlignSearchSlot& s) {
    QJsonObject o = s.extra;                                                 // 20261005 ZJH 先铺未知键
    o.insert(QStringLiteral("valid"), s.bValid);                             // 20261005 ZJH Valid
    o.insert(QStringLiteral("pos"), alignVec2Json(s.coord.vPos));            // 20261005 ZJH 主点
    o.insert(QStringLiteral("angle"), s.coord.dAngle);                       // 20261005 ZJH 主点角度
    QJsonArray arrAux;                                                       // 20261005 ZJH 辅助点
    for (int a = 0; a < kAuxPointCount; ++a) {                               // 20261005 ZJH 逐个，边界 = 4
        const Vec2& v = s.coord.arrAux[static_cast<std::size_t>(a)];         // 20261005 ZJH 坐标
        arrAux.append(QJsonArray{v.dX, v.dY, s.coord.arrAuxAngle[static_cast<std::size_t>(a)]});   // 20261005 ZJH [x, y, 角度]
    }
    o.insert(QStringLiteral("aux"), arrAux);                                 // 20261005 ZJH 写入
    o.insert(QStringLiteral("axis"), alignAxis3Json(s.axisPlatform));        // 20261005 ZJH 平台轴位
    o.insert(QStringLiteral("camAxis"), alignVec2Json(s.vCamAxis));          // 20261005 ZJH 相机轴位
    o.insert(QStringLiteral("camAxisPlatform"), alignVec2Json(s.vCamAxisPlatform));   // 20261005 ZJH 相机所在轴位
    o.insert(QStringLiteral("candidate"), s.nCandidate);                     // 20261005 ZJH 成功模板号
    return o;   // 20261005 ZJH 返回
}

// 20261005 ZJH 读一侧的槽数组
bool readSide(AlignJsonIn& in, const char* szKey, QVector<AlignSearchSlot>* pOut, QString* pErr) {
    QJsonArray arr;                                                     // 20261005 ZJH 槽数组
    if (!in.optArray(szKey, &arr, nullptr, pErr)) return false;         // 20261005 ZJH 取数组
    const QString strPath = in.pathOf(QString::fromLatin1(szKey));      // 20261005 ZJH 报错路径
    if (arr.size() > kMaxSlots) {                                       // 20261005 ZJH 越界
        // 20261031 ZJH 槽数超上限，报出路径与实际个数
        return fail(pErr, QCoreApplication::translate("AlignSearch", "%1 最多 %2 个槽，当前 %3 个").arg(strPath).arg(kMaxSlots).arg(arr.size()));
    }
    QVector<AlignSearchSlot> vec;                                       // 20261005 ZJH 临时结果
    for (int i = 0; i < arr.size(); ++i) {                              // 20261005 ZJH 逐槽，边界 = 数组长度
        const QString strOne = alignIndexPath(strPath, i);              // 20261005 ZJH 槽路径
        QJsonObject oSlot;                                              // 20261005 ZJH 元素对象
        if (!alignObjectFrom(arr.at(i), strOne, &oSlot, pErr)) return false;   // 20261005 ZJH 必须是对象
        AlignSearchSlot s;                                              // 20261005 ZJH 一个槽
        if (!readSlot(oSlot, strOne, &s, pErr)) return false;           // 20261005 ZJH 读
        vec.push_back(s);                                               // 20261005 ZJH 收下
    }
    *pOut = vec;   // 20261005 ZJH 输出
    return true;   // 20261005 ZJH 成功
}

// 20261005 ZJH 写一侧的槽数组
QJsonArray sideJson(const QVector<AlignSearchSlot>& vec) {
    QJsonArray arr;                               // 20261005 ZJH 结果
    for (const AlignSearchSlot& s : vec) {        // 20261005 ZJH 逐槽
        arr.append(slotJson(s));                  // 20261005 ZJH 追加
    }
    return arr;   // 20261005 ZJH 返回
}

constexpr int kMaxExGroups = 4;            // 20261006 ZJH 扩展槽组数上限（1 + 扩展数 3）
constexpr int kMaxMultiTargetGroups = 8;   // 20261006 ZJH 多目标槽组数上限（BV MUTITARGETMAXNUM）

// 20261006 ZJH P2-2a：读扩展槽数组 "ex": [{ "target": [...], "object": [...] }, ...]
bool readExGroups(AlignJsonIn& in, QVector<AlignSearchExSlots>* pOut, QString* pErr) {
    QJsonArray arr;                                                     // 20261006 ZJH 组数组（缺键 = 空数组 = 没有扩展槽）
    if (!in.optArray("ex", &arr, nullptr, pErr)) return false;          // 20261006 ZJH 取数组
    const QString strPath = in.pathOf(QStringLiteral("ex"));            // 20261006 ZJH 报错路径
    if (arr.size() > kMaxExGroups) {                                    // 20261006 ZJH 组数越界
        // 20261031 ZJH 扩展组数超上限，报出路径与实际组数
        return fail(pErr, QCoreApplication::translate("AlignSearch", "%1 最多 %2 组，当前 %3 组").arg(strPath).arg(kMaxExGroups).arg(arr.size()));
    }
    QVector<AlignSearchExSlots> vec;                                    // 20261006 ZJH 临时结果（中途失败输出不动）
    for (int e = 0; e < arr.size(); ++e) {                              // 20261006 ZJH 逐组，边界 = 数组长度
        const QString strOne = alignIndexPath(strPath, e);              // 20261006 ZJH 组路径
        QJsonObject oGroup;                                             // 20261006 ZJH 组对象
        if (!alignObjectFrom(arr.at(e), strOne, &oGroup, pErr)) return false;   // 20261006 ZJH 必须是对象
        AlignJsonIn inGroup(oGroup, strOne);                            // 20261006 ZJH 组读取器
        AlignSearchExSlots g;                                           // 20261006 ZJH 一组
        if (!readSide(inGroup, "target", &g.vecTarget, pErr)) return false;   // 20261006 ZJH 目标槽
        if (!readSide(inGroup, "object", &g.vecObject, pErr)) return false;   // 20261006 ZJH 对象槽
        vec.push_back(g);                                               // 20261006 ZJH 收下
    }
    *pOut = vec;   // 20261006 ZJH 输出
    return true;   // 20261006 ZJH 成功
}

// 20261006 ZJH P2-2a：读多目标槽数组 "multiTarget": [{ "ok": bool, "target": [...] }, ...]
bool readMultiTargetGroups(AlignJsonIn& in, QVector<AlignSearchMultiTarget>* pOut, QString* pErr) {
    QJsonArray arr;                                                          // 20261006 ZJH 组数组（缺键 = 空数组 = 没有多目标槽）
    if (!in.optArray("multiTarget", &arr, nullptr, pErr)) return false;      // 20261006 ZJH 取数组
    const QString strPath = in.pathOf(QStringLiteral("multiTarget"));        // 20261006 ZJH 报错路径
    if (arr.size() > kMaxMultiTargetGroups) {                                // 20261006 ZJH 组数越界
        // 20261031 ZJH 多目标组数超上限，报出路径与实际组数
        return fail(pErr, QCoreApplication::translate("AlignSearch", "%1 最多 %2 组，当前 %3 组").arg(strPath).arg(kMaxMultiTargetGroups).arg(arr.size()));
    }
    QVector<AlignSearchMultiTarget> vec;                                     // 20261006 ZJH 临时结果
    for (int k = 0; k < arr.size(); ++k) {                                   // 20261006 ZJH 逐组，边界 = 数组长度
        const QString strOne = alignIndexPath(strPath, k);                   // 20261006 ZJH 组路径
        QJsonObject oGroup;                                                  // 20261006 ZJH 组对象
        if (!alignObjectFrom(arr.at(k), strOne, &oGroup, pErr)) return false;   // 20261006 ZJH 必须是对象
        AlignJsonIn inGroup(oGroup, strOne);                                 // 20261006 ZJH 组读取器
        AlignSearchMultiTarget g;                                            // 20261006 ZJH 一组
        if (!inGroup.optBool("ok", &g.bOk, pErr)) return false;              // 20261006 ZJH TargetResultOK
        if (!readSide(inGroup, "target", &g.vecTarget, pErr)) return false;  // 20261006 ZJH 目标槽
        vec.push_back(g);                                                    // 20261006 ZJH 收下
    }
    *pOut = vec;   // 20261006 ZJH 输出
    return true;   // 20261006 ZJH 成功
}

}  // namespace

// 20261031 ZJH 按工位形状造一份缺省搜索数据：两侧各 N 个空槽
AlignSearchData AlignSearchData::makeDefault(const AlignStoreShape& shape) {
    AlignSearchData d;                                      // 20261005 ZJH 结果
    d.vecTarget.resize(std::max(0, shape.nPositionNum));    // 20261005 ZJH 目标 N 个空槽
    d.vecObject.resize(std::max(0, shape.nPositionNum));    // 20261005 ZJH 对象 N 个空槽
    return d;                                               // 20261005 ZJH 返回
}

// 20261031 ZJH 从搜索数据文件的 JSON 读出各槽，任一项不合法就返回假，输出不动
bool AlignSearchData::fromJson(const QJsonObject& o, AlignSearchData* pOut, QString* pErr) {
    if (pOut == nullptr) {   // 20261005 ZJH 防御：调用方写错
        return fail(pErr, QCoreApplication::translate("AlignSearch", "AlignSearchData::fromJson：输出指针为空"));  // 20261031 ZJH 输出指针为空时直接报错
    }
    AlignJsonIn in(o, QStringLiteral("search"));                                    // 20261005 ZJH 顶层读取器
    if (!alignReadEnvelope(in, kAlignKindSearch, nullptr, pErr)) return false;      // 20261005 ZJH 文件头
    AlignSearchData d;                                                              // 20261005 ZJH 先在局部读
    if (!readSide(in, "target", &d.vecTarget, pErr)) return false;                  // 20261005 ZJH 目标槽
    if (!readSide(in, "object", &d.vecObject, pErr)) return false;                  // 20261005 ZJH 对象槽
    if (!readExGroups(in, &d.vecEx, pErr)) return false;                            // 20261006 ZJH P2-2a 扩展槽
    if (!readMultiTargetGroups(in, &d.vecMultiTarget, pErr)) return false;          // 20261006 ZJH P2-2a 多目标槽
    d.extra = in.extra();   // 20261005 ZJH 顶层未知键
    *pOut = d;              // 20261005 ZJH 全部合法，整体输出
    return true;            // 20261005 ZJH 成功
}

// 20261031 ZJH 把搜索数据写成 JSON，读时保留的未知键原样带回
QJsonObject AlignSearchData::toJson() const {
    QJsonObject o = extra;                                       // 20261005 ZJH 先铺未知键
    alignWriteEnvelope(&o, kAlignKindSearch);                    // 20261005 ZJH 文件头
    o.insert(QStringLiteral("target"), sideJson(vecTarget));     // 20261005 ZJH 目标槽
    o.insert(QStringLiteral("object"), sideJson(vecObject));     // 20261005 ZJH 对象槽
    // 20261006 ZJH P2-2a 扩展槽：没有就不写（P2-2a 以前的文件存一次逐字不变）
    if (!vecEx.isEmpty()) {
        QJsonArray arrEx;                                                    // 20261006 ZJH 组数组
        for (const AlignSearchExSlots& g : vecEx) {                          // 20261006 ZJH 逐组
            QJsonObject oGroup;                                              // 20261006 ZJH 一组
            oGroup.insert(QStringLiteral("target"), sideJson(g.vecTarget));  // 20261006 ZJH 目标槽
            oGroup.insert(QStringLiteral("object"), sideJson(g.vecObject));  // 20261006 ZJH 对象槽
            arrEx.append(oGroup);                                            // 20261006 ZJH 追加
        }
        o.insert(QStringLiteral("ex"), arrEx);                               // 20261006 ZJH 写入
    }
    // 20261006 ZJH P2-2a 多目标槽：没有就不写
    if (!vecMultiTarget.isEmpty()) {
        QJsonArray arrMt;                                                    // 20261006 ZJH 组数组
        for (const AlignSearchMultiTarget& g : vecMultiTarget) {             // 20261006 ZJH 逐组
            QJsonObject oGroup;                                              // 20261006 ZJH 一组
            oGroup.insert(QStringLiteral("ok"), g.bOk);                      // 20261006 ZJH TargetResultOK
            oGroup.insert(QStringLiteral("target"), sideJson(g.vecTarget));  // 20261006 ZJH 目标槽
            arrMt.append(oGroup);                                            // 20261006 ZJH 追加
        }
        o.insert(QStringLiteral("multiTarget"), arrMt);                      // 20261006 ZJH 写入
    }
    return o;   // 20261005 ZJH 返回
}

// 20261031 ZJH 核对两侧、扩展组与多目标组的槽数是否都等于工位位置数
bool AlignSearchData::matchesShape(const AlignStoreShape& shape, QString* pErr) const {
    if (vecTarget.size() != shape.nPositionNum || vecObject.size() != shape.nPositionNum) {   // 20261005 ZJH 两侧各 N 个
        return fail(pErr, QCoreApplication::translate("AlignSearch", "SearchData 目标 %1 槽、对象 %2 槽，工位位置数是 %3")  // 20261031 ZJH 主目标或主对象槽数不对
                              .arg(vecTarget.size()).arg(vecObject.size()).arg(shape.nPositionNum));
    }
    // 20261006 ZJH P2-2a：扩展槽每组两侧各 N 个
    for (int e = 0; e < vecEx.size(); ++e) {
        // 20261031 ZJH 第 e 组扩展槽任一侧槽数不对
        if (vecEx[e].vecTarget.size() != shape.nPositionNum || vecEx[e].vecObject.size() != shape.nPositionNum) {
            return fail(pErr, QCoreApplication::translate("AlignSearch", "SearchData 扩展槽 %1 目标 %2 槽、对象 %3 槽，工位位置数是 %4")  // 20261031 ZJH 报出是第几组扩展槽
                                  .arg(e).arg(vecEx[e].vecTarget.size()).arg(vecEx[e].vecObject.size()).arg(shape.nPositionNum));
        }
    }
    // 20261006 ZJH P2-2a：多目标槽每组 N 个
    for (int k = 0; k < vecMultiTarget.size(); ++k) {
        if (vecMultiTarget[k].vecTarget.size() != shape.nPositionNum) {  // 20261031 ZJH 第 k 组多目标槽数不对
            return fail(pErr, QCoreApplication::translate("AlignSearch", "SearchData 多目标槽 %1 有 %2 个目标槽，工位位置数是 %3")  // 20261031 ZJH 报出是第几组多目标槽
                                  .arg(k).arg(vecMultiTarget[k].vecTarget.size()).arg(shape.nPositionNum));
        }
    }
    return true;   // 20261005 ZJH 形状一致
}

}  // namespace quartz::align
