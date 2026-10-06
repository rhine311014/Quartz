// 20261005 ZJH BetterVision 对位复刻 P1-3（A 阶段）：对位 JSON 读写助手的实现（约定见 AlignJsonUtil.h）
#include "AlignJsonUtil.h"
#include <QCoreApplication>   // QCoreApplication::translate：报错原因在产生处翻译（01 是 ERROR_DIRS）
#include <cmath>              // std::isfinite / std::floor：有限数与整值判断

namespace quartz::align {

namespace {

// 20261005 ZJH 写报错（pErr 可空），统一返回假，调用处一行 return fail(...)
bool fail(QString* pErr, const QString& strMsg) {
    if (pErr != nullptr) {      // 20261005 ZJH 调用方要原因才写
        *pErr = strMsg;         // 20261005 ZJH 写入报错原文
    }
    return false;               // 20261005 ZJH 恒返回假
}

// 20261005 ZJH 一个数字 JSON 值 → 有限 double；不是数字或非有限返回假并点名
bool finiteNumber(const QJsonValue& v, const QString& strPath, double* pdOut, QString* pErr) {
    if (!v.isDouble()) {   // 20261005 ZJH Qt 6 的整数与浮点都算 Double 类型
        return fail(pErr, QCoreApplication::translate("AlignJson", "%1 应为数字").arg(strPath));
    }
    const double dValue = v.toDouble();   // 20261005 ZJH 取值
    if (!std::isfinite(dValue)) {         // 20261005 ZJH NaN / Inf 写不回 JSON，一律拒绝
        return fail(pErr, QCoreApplication::translate("AlignJson", "%1 不是有限数").arg(strPath));
    }
    *pdOut = dValue;   // 20261005 ZJH 输出
    return true;       // 20261005 ZJH 成功
}

}  // namespace

// ---------------------------------------------------------------------------
// 20261005 ZJH AlignJsonIn
// ---------------------------------------------------------------------------

AlignJsonIn::AlignJsonIn(const QJsonObject& o, const QString& strPath)
    : m_obj(o)              // 20261005 ZJH 被读的对象（隐式共享，不拷数据）
    , m_strPath(strPath) {  // 20261005 ZJH 报错前缀
}

QString AlignJsonIn::pathOf(const QString& strKey) const {
    // 20261005 ZJH 根对象没有前缀时直接用键名，否则「前缀.键」
    return m_strPath.isEmpty() ? strKey : (m_strPath + QLatin1Char('.') + strKey);
}

QJsonValue AlignJsonIn::take(const char* szKey) {
    const QString strKey = QString::fromLatin1(szKey);   // 20261005 ZJH 键名一律 ASCII
    m_setRead.insert(strKey);                            // 20261005 ZJH 登记为已读（缺失的键也登记：不影响 extra）
    return m_obj.value(strKey);                          // 20261005 ZJH 缺失返回 Undefined
}

bool AlignJsonIn::has(const char* szKey) {
    const QJsonValue v = take(szKey);              // 20261005 ZJH 取值并登记
    return !v.isUndefined() && !v.isNull();        // 20261005 ZJH 有值且不是 null
}

bool AlignJsonIn::optInt(const char* szKey, int* pnOut, int nMin, int nMax, QString* pErr) {
    const QJsonValue v = take(szKey);                                     // 20261005 ZJH 取值
    if (v.isUndefined() || v.isNull()) {                                  // 20261005 ZJH 缺键：保留缺省
        return true;                                                      // 20261005 ZJH 不算错
    }
    const QString strPath = pathOf(QString::fromLatin1(szKey));           // 20261005 ZJH 报错用的完整路径
    double dValue = 0.0;                                                  // 20261005 ZJH 先按浮点取
    if (!finiteNumber(v, strPath, &dValue, pErr)) {                       // 20261005 ZJH 不是数字 / 非有限
        return false;                                                     // 20261005 ZJH 报错已写
    }
    if (std::floor(dValue) != dValue) {                                   // 20261005 ZJH 带小数的不是整数（1.5 不悄悄截成 1）
        return fail(pErr, QCoreApplication::translate("AlignJson", "%1 应为整数").arg(strPath));
    }
    // 20261005 ZJH 范围在 double 上判（先转 int 再判会让超大值溢出成看似合理的数）
    if (dValue < static_cast<double>(nMin) || dValue > static_cast<double>(nMax)) {
        return fail(pErr, QCoreApplication::translate("AlignJson", "%1 超出范围 [%2, %3]：%4")
                              .arg(strPath).arg(nMin).arg(nMax).arg(dValue));
    }
    *pnOut = static_cast<int>(dValue);   // 20261005 ZJH 范围已核，安全转换
    return true;                         // 20261005 ZJH 成功
}

bool AlignJsonIn::optDouble(const char* szKey, double* pdOut, QString* pErr) {
    const QJsonValue v = take(szKey);                                     // 20261005 ZJH 取值
    if (v.isUndefined() || v.isNull()) {                                  // 20261005 ZJH 缺键：保留缺省
        return true;                                                      // 20261005 ZJH 不算错
    }
    double dValue = 0.0;                                                  // 20261005 ZJH 读出的值
    if (!finiteNumber(v, pathOf(QString::fromLatin1(szKey)), &dValue, pErr)) {   // 20261005 ZJH 不是有限数字
        return false;                                                     // 20261005 ZJH 报错已写
    }
    *pdOut = dValue;   // 20261005 ZJH 输出
    return true;       // 20261005 ZJH 成功
}

bool AlignJsonIn::optDoubleRange(const char* szKey, double* pdOut, double dMin, double dMax, QString* pErr) {
    double dValue = *pdOut;                              // 20261005 ZJH 缺键时保留原值
    if (!optDouble(szKey, &dValue, pErr)) {              // 20261005 ZJH 类型不对
        return false;                                    // 20261005 ZJH 报错已写
    }
    if (dValue < dMin || dValue > dMax) {                // 20261005 ZJH 越界（缺键时 dValue 是原值，原值总在范围内）
        return fail(pErr, QCoreApplication::translate("AlignJson", "%1 超出范围 [%2, %3]：%4")
                              .arg(pathOf(QString::fromLatin1(szKey))).arg(dMin).arg(dMax).arg(dValue));
    }
    *pdOut = dValue;   // 20261005 ZJH 输出
    return true;       // 20261005 ZJH 成功
}

bool AlignJsonIn::optBool(const char* szKey, bool* pbOut, QString* pErr) {
    const QJsonValue v = take(szKey);                    // 20261005 ZJH 取值
    if (v.isUndefined() || v.isNull()) {                 // 20261005 ZJH 缺键：保留缺省
        return true;                                     // 20261005 ZJH 不算错
    }
    if (!v.isBool()) {                                   // 20261005 ZJH 只认 true / false
        return fail(pErr, QCoreApplication::translate("AlignJson", "%1 应为布尔（true / false）").arg(pathOf(QString::fromLatin1(szKey))));
    }
    *pbOut = v.toBool();   // 20261005 ZJH 输出
    return true;           // 20261005 ZJH 成功
}

bool AlignJsonIn::optString(const char* szKey, QString* pstrOut, QString* pErr) {
    const QJsonValue v = take(szKey);                    // 20261005 ZJH 取值
    if (v.isUndefined() || v.isNull()) {                 // 20261005 ZJH 缺键：保留缺省
        return true;                                     // 20261005 ZJH 不算错
    }
    if (!v.isString()) {                                 // 20261005 ZJH 类型不对
        return fail(pErr, QCoreApplication::translate("AlignJson", "%1 应为字符串").arg(pathOf(QString::fromLatin1(szKey))));
    }
    *pstrOut = v.toString();   // 20261005 ZJH 输出
    return true;               // 20261005 ZJH 成功
}

bool AlignJsonIn::optObject(const char* szKey, QJsonObject* poOut, QString* pErr) {
    const QJsonValue v = take(szKey);                    // 20261005 ZJH 取值
    if (v.isUndefined() || v.isNull()) {                 // 20261005 ZJH 缺键：给空对象，子读取器全部走缺省
        *poOut = QJsonObject();                          // 20261005 ZJH 空对象
        return true;                                     // 20261005 ZJH 不算错
    }
    if (!v.isObject()) {                                 // 20261005 ZJH 类型不对
        return fail(pErr, QCoreApplication::translate("AlignJson", "%1 应为对象").arg(pathOf(QString::fromLatin1(szKey))));
    }
    *poOut = v.toObject();   // 20261005 ZJH 输出
    return true;             // 20261005 ZJH 成功
}

bool AlignJsonIn::optArray(const char* szKey, QJsonArray* paOut, bool* pbPresent, QString* pErr) {
    const QJsonValue v = take(szKey);                    // 20261005 ZJH 取值
    if (v.isUndefined() || v.isNull()) {                 // 20261005 ZJH 缺键：空数组
        *paOut = QJsonArray();                           // 20261005 ZJH 空数组
        if (pbPresent != nullptr) {                      // 20261005 ZJH 调用方关心「有没有写」
            *pbPresent = false;                          // 20261005 ZJH 没写
        }
        return true;                                     // 20261005 ZJH 不算错
    }
    if (!v.isArray()) {                                  // 20261005 ZJH 类型不对
        return fail(pErr, QCoreApplication::translate("AlignJson", "%1 应为数组").arg(pathOf(QString::fromLatin1(szKey))));
    }
    *paOut = v.toArray();                                // 20261005 ZJH 输出
    if (pbPresent != nullptr) {                          // 20261005 ZJH 调用方关心「有没有写」
        *pbPresent = true;                               // 20261005 ZJH 写了
    }
    return true;                                         // 20261005 ZJH 成功
}

bool AlignJsonIn::optDoubles(const char* szKey, double* pdOut, int nCount, QString* pErr) {
    const QJsonValue v = take(szKey);                    // 20261005 ZJH 取值
    if (v.isUndefined() || v.isNull()) {                 // 20261005 ZJH 缺键：保留缺省
        return true;                                     // 20261005 ZJH 不算错
    }
    return alignDoublesFrom(v, pathOf(QString::fromLatin1(szKey)), pdOut, nCount, pErr);   // 20261005 ZJH 交给单值读取
}

bool AlignJsonIn::optVec2(const char* szKey, Vec2* pOut, QString* pErr) {
    const QJsonValue v = take(szKey);                    // 20261005 ZJH 取值
    if (v.isUndefined() || v.isNull()) {                 // 20261005 ZJH 缺键：保留缺省
        return true;                                     // 20261005 ZJH 不算错
    }
    return alignVec2From(v, pathOf(QString::fromLatin1(szKey)), pOut, pErr);   // 20261005 ZJH 交给单值读取
}

bool AlignJsonIn::optAxis3(const char* szKey, Axis3* pOut, QString* pErr) {
    double ad[3] = {pOut->dX, pOut->dY, pOut->dD};                       // 20261005 ZJH 缺键时保留原值
    if (!optDoubles(szKey, ad, 3, pErr)) {                               // 20261005 ZJH 读 [x, y, d]
        return false;                                                    // 20261005 ZJH 报错已写
    }
    *pOut = Axis3{ad[0], ad[1], ad[2]};   // 20261005 ZJH 输出
    return true;                          // 20261005 ZJH 成功
}

bool AlignJsonIn::optOffset(const char* szKey, OffsetEntry* pOut, QString* pErr) {
    double ad[3] = {pOut->dX, pOut->dY, pOut->dD};                       // 20261005 ZJH 缺键时保留原值
    if (!optDoubles(szKey, ad, 3, pErr)) {                               // 20261005 ZJH 读 [x, y, d]
        return false;                                                    // 20261005 ZJH 报错已写
    }
    *pOut = OffsetEntry{ad[0], ad[1], ad[2]};   // 20261005 ZJH 输出
    return true;                                // 20261005 ZJH 成功
}

QJsonObject AlignJsonIn::extra() const {
    QJsonObject o;                                               // 20261005 ZJH 收集结果
    for (auto it = m_obj.constBegin(); it != m_obj.constEnd(); ++it) {   // 20261005 ZJH 逐键看
        if (!m_setRead.contains(it.key())) {                     // 20261005 ZJH 没被任何 opt* 读过的就是未知键
            o.insert(it.key(), it.value());                      // 20261005 ZJH 原样收下
        }
    }
    return o;   // 20261005 ZJH 返回未知键
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 单值读取
// ---------------------------------------------------------------------------

QString alignIndexPath(const QString& strBase, int nIndex) {
    return QStringLiteral("%1[%2]").arg(strBase).arg(nIndex);   // 20261005 ZJH 返回 base[i]
}

bool alignDoublesFrom(const QJsonValue& v, const QString& strPath, double* pdOut, int nCount, QString* pErr) {
    if (!v.isArray() || v.toArray().size() != nCount) {   // 20261005 ZJH 必须是长度恰好 nCount 的数组
        return fail(pErr, QCoreApplication::translate("AlignJson", "%1 应为 %2 个数的数组").arg(strPath).arg(nCount));
    }
    const QJsonArray arr = v.toArray();                     // 20261005 ZJH 数组本体
    double adTmp[16] = {};                                  // 20261005 ZJH 先读进临时区：中途失败时输出不动（本库最长 15 个）
    if (nCount > 16) {                                      // 20261005 ZJH 防御：超过临时区容量是调用方写错
        return fail(pErr, QCoreApplication::translate("AlignJson", "%1 应为 %2 个数的数组").arg(strPath).arg(nCount));
    }
    for (int i = 0; i < nCount; ++i) {                      // 20261005 ZJH 逐元素读，边界 = 数组长度
        if (!finiteNumber(arr.at(i), alignIndexPath(strPath, i), &adTmp[i], pErr)) {   // 20261005 ZJH 元素不是有限数
            return false;                                   // 20261005 ZJH 报错已写（点到第几个元素）
        }
    }
    for (int i = 0; i < nCount; ++i) {   // 20261005 ZJH 全部合法再一次写出
        pdOut[i] = adTmp[i];             // 20261005 ZJH 写第 i 个
    }
    return true;   // 20261005 ZJH 成功
}

bool alignVec2From(const QJsonValue& v, const QString& strPath, Vec2* pOut, QString* pErr) {
    double ad[2] = {0.0, 0.0};                              // 20261005 ZJH [x, y]
    if (!alignDoublesFrom(v, strPath, ad, 2, pErr)) {       // 20261005 ZJH 形状不对
        return false;                                       // 20261005 ZJH 报错已写
    }
    *pOut = Vec2{ad[0], ad[1]};   // 20261005 ZJH 输出
    return true;                  // 20261005 ZJH 成功
}

bool alignOffsetFrom(const QJsonValue& v, const QString& strPath, OffsetEntry* pOut, QString* pErr) {
    double ad[3] = {0.0, 0.0, 0.0};                         // 20261005 ZJH [x, y, d]
    if (!alignDoublesFrom(v, strPath, ad, 3, pErr)) {       // 20261005 ZJH 形状不对
        return false;                                       // 20261005 ZJH 报错已写
    }
    *pOut = OffsetEntry{ad[0], ad[1], ad[2]};   // 20261005 ZJH 输出
    return true;                                // 20261005 ZJH 成功
}

bool alignObjectFrom(const QJsonValue& v, const QString& strPath, QJsonObject* pOut, QString* pErr) {
    if (!v.isObject()) {   // 20261005 ZJH 数组元素必须是对象
        return fail(pErr, QCoreApplication::translate("AlignJson", "%1 应为对象").arg(strPath));
    }
    *pOut = v.toObject();   // 20261005 ZJH 输出
    return true;            // 20261005 ZJH 成功
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 写出
// ---------------------------------------------------------------------------

QJsonArray alignDoublesJson(const double* pdValues, int nCount) {
    QJsonArray arr;                       // 20261005 ZJH 结果
    for (int i = 0; i < nCount; ++i) {    // 20261005 ZJH 逐个追加，边界 = nCount
        arr.append(pdValues[i]);          // 20261005 ZJH 原样写（Qt 用最短可往返格式，读回逐位相同）
    }
    return arr;   // 20261005 ZJH 返回数组
}

QJsonArray alignVec2Json(const Vec2& v) {
    return QJsonArray{v.dX, v.dY};   // 20261005 ZJH [x, y]
}

QJsonArray alignAxis3Json(const Axis3& a) {
    return QJsonArray{a.dX, a.dY, a.dD};   // 20261005 ZJH [x, y, d]
}

QJsonArray alignOffsetJson(const OffsetEntry& e) {
    return QJsonArray{e.dX, e.dY, e.dD};   // 20261005 ZJH [x, y, d]
}

QString alignFirstNonFinite(const QJsonValue& v, const QString& strPath) {
    if (v.isDouble()) {                                    // 20261005 ZJH 数字：看是否有限
        return std::isfinite(v.toDouble()) ? QString() : strPath;   // 20261005 ZJH 非有限返回路径
    }
    if (v.isArray()) {                                     // 20261005 ZJH 数组：逐元素递归
        const QJsonArray arr = v.toArray();                // 20261005 ZJH 数组本体
        for (int i = 0; i < arr.size(); ++i) {             // 20261005 ZJH 边界 = 数组长度
            const QString strHit = alignFirstNonFinite(arr.at(i), alignIndexPath(strPath, i));   // 20261005 ZJH 递归
            if (!strHit.isEmpty()) {                       // 20261005 ZJH 找到了
                return strHit;                             // 20261005 ZJH 返回第一处
            }
        }
        return QString();                                  // 20261005 ZJH 数组里没有
    }
    if (v.isObject()) {                                    // 20261005 ZJH 对象：逐键递归
        const QJsonObject o = v.toObject();                // 20261005 ZJH 对象本体
        for (auto it = o.constBegin(); it != o.constEnd(); ++it) {   // 20261005 ZJH 逐键
            const QString strSub = strPath.isEmpty() ? it.key() : (strPath + QLatin1Char('.') + it.key());   // 20261005 ZJH 子路径
            const QString strHit = alignFirstNonFinite(it.value(), strSub);   // 20261005 ZJH 递归
            if (!strHit.isEmpty()) {                       // 20261005 ZJH 找到了
                return strHit;                             // 20261005 ZJH 返回第一处
            }
        }
    }
    return QString();   // 20261005 ZJH 标量（串、布尔、null）不会是非有限数
}

}  // namespace quartz::align
