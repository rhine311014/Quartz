// 20261109 ZJH CPK 统计 P1：能力计算与取值的纯函数（见头文件）
#include "CpkStats.h"
#include "SpcMath.h"   // 20261109 ZJH 复用 SPC 的限线与能力计算（σ 口径、单边规格都在那里）

#include <QCoreApplication>   // 20261109 ZJH 状态文字的翻译
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>

namespace quartz::ui {

// 20261109 ZJH 一段值 + 规格 → 能力数字与状态（判定先后见 CpkStatus）
CpkResult computeCpk(const QVector<double>& vecValues, const vision::CpkSpec& spec) {
    CpkResult r;                       // 20261109 ZJH 结果
    QVector<double> vecFinite;         // 20261109 ZJH 有限值（NaN / 无穷不参与）
    vecFinite.reserve(vecValues.size());   // 20261109 ZJH 预留
    for (double d : vecValues) {       // 20261109 ZJH 逐个
        if (std::isfinite(d)) vecFinite.push_back(d);   // 20261109 ZJH 有限才收
    }
    r.n = static_cast<int>(vecFinite.size());   // 20261109 ZJH 个数
    if (r.n == 0) return r;            // 20261109 ZJH 没有数据：状态 NoData
    r.dMin = *std::min_element(vecFinite.cbegin(), vecFinite.cend());   // 20261109 ZJH 最小
    r.dMax = *std::max_element(vecFinite.cbegin(), vecFinite.cend());   // 20261109 ZJH 最大
    // 20261109 ZJH 中心取这段的均值：computeLimits 的中心线就是全部点的算术平均（不冻结基线、不用别的中心）
    const SpcLimits lim = computeLimits(vecFinite);
    // 20261109 ZJH 规格交给 SpcMath：不限的一侧传哨兵；规格无效（LSL ≥ USL）时两侧都按不限传——不算出一个骗人的负 Cp
    const bool bSpecOk = spec.hasAny() && spec.valid();   // 20261109 ZJH 有规格且有效
    const SpcCapability cap = computeCapability(vecFinite, lim, bSpecOk ? spec.dLsl : -vision::kCpkUnlimited,
                                                bSpecOk ? spec.dUsl : vision::kCpkUnlimited);
    // 20261109 ZJH 均值：n = 1 时 computeLimits 不出（少于 2 点）——自己就是均值
    r.dMean = lim.bValid ? lim.dCenter : vecFinite.front();
    r.dSigmaWithin = lim.bValid ? lim.dSigmaWithin : 0.0;   // 20261109 ZJH 组内 σ（MR̄/d₂）
    r.dSigmaOverall = cap.dSigmaOverall;                    // 20261109 ZJH 整体 σ（n−1；n < 2 时 computeCapability 给 0）
    r.bHasCp = cap.bHasCp;   r.dCp = cap.dCp;     // 20261109 ZJH Cp
    r.bHasCpk = cap.bHasCpk; r.dCpk = cap.dCpk;   // 20261109 ZJH Cpk（中心 = lim.dCenter = 这段均值）
    r.bHasPp = cap.bHasPp;   r.dPp = cap.dPp;     // 20261109 ZJH Pp
    r.bHasPpk = cap.bHasPpk; r.dPpk = cap.dPpk;   // 20261109 ZJH Ppk（中心 = 这段均值，同上）
    r.bOneSided = cap.bOneSided;                  // 20261109 ZJH 单边
    // 20261109 ZJH 超规格个数：有效规格才数（等于限值不算超）
    if (bSpecOk) {
        for (double d : vecFinite) {   // 20261109 ZJH 逐个
            if ((spec.hasUsl() && d > spec.dUsl) || (spec.hasLsl() && d < spec.dLsl)) ++r.nOutOfSpec;   // 20261109 ZJH 越过任一侧
        }
    }
    // 20261109 ZJH 状态：先看规格，再看样本数，最后比门槛
    if (!spec.hasAny()) r.eStatus = CpkStatus::NoSpec;               // 20261109 ZJH 两侧都没填：只出 n / 均值 / σ
    else if (!spec.valid()) r.eStatus = CpkStatus::BadSpec;          // 20261109 ZJH LSL ≥ USL：提示规格无效
    else if (r.n < kCpkMinSamples) r.eStatus = CpkStatus::FewSamples;   // 20261109 ZJH 样本少：数字照出、不标红
    else if (r.bHasCpk) r.eStatus = r.dCpk < spec.dTarget ? CpkStatus::BelowTarget : CpkStatus::Ok;   // 20261109 ZJH 比门槛
    else r.eStatus = r.nOutOfSpec > 0 ? CpkStatus::BelowTarget : CpkStatus::Ok;   // 20261109 ZJH σ = 0：全在规格内达标，有超的不达标
    return r;   // 20261109 ZJH 交回
}

// 20261109 ZJH 状态的界面文字
QString cpkStatusText(CpkStatus eStatus) {
    switch (eStatus) {   // 20261109 ZJH 按状态
    case CpkStatus::NoData:      return QCoreApplication::translate("quartz::ui::CpkStats", "没有数据");   // 20261109 ZJH 这段时间里一个值都没有
    case CpkStatus::NoSpec:      return QCoreApplication::translate("quartz::ui::CpkStats", "未填规格");   // 20261109 ZJH 配方里没填 USL / LSL
    case CpkStatus::BadSpec:     return QCoreApplication::translate("quartz::ui::CpkStats", "规格无效");   // 20261109 ZJH LSL ≥ USL
    case CpkStatus::FewSamples:  return QCoreApplication::translate("quartz::ui::CpkStats", "样本少");     // 20261109 ZJH 不到 30 个值
    case CpkStatus::BelowTarget: return QCoreApplication::translate("quartz::ui::CpkStats", "低于门槛");   // 20261109 ZJH Cpk 小于门槛
    case CpkStatus::Ok:          return QCoreApplication::translate("quartz::ui::CpkStats", "达标");       // 20261109 ZJH 达标
    }
    return QString();   // 20261109 ZJH 枚举外的值（不会发生）
}

// 20261109 ZJH 把没见过的并进来（保持先后）
void cpkMergeSeen(QVector<CpkSeenItem>* pInto, const QVector<CpkSeenItem>& vecFrom) {
    if (!pInto) return;                       // 20261109 ZJH 没给：不做
    for (const CpkSeenItem& s : vecFrom) {    // 20261109 ZJH 逐个
        if (!pInto->contains(s)) pInto->push_back(s);   // 20261109 ZJH 没有才并（节点 + 名认同一项）
    }
}

namespace {
// 20261109 ZJH P2：一个值从哪来——检查项（items：按节点 + 名认）/ 随件落盘的数（vals：按键认）
enum class ValueSrc { CheckItem, Vals };

// 20261109 ZJH 一个值按统计项分发：第 i 条统计项对上就收进 (*pOut)[i]；pSeen 非空时顺带记见过的检查项。
// P2 认三种：检查项类 ← 检查项（节点 + 名都对上）；工具字段类 ← 随件落盘的数（键 = 节点.字段）；对位类 ← 随件落盘的数（键 = asm.*）。
// eSrc = Vals 时 strItem 是存盘键、strNode 不用
void dispatchValue(ValueSrc eSrc, const QString& strNode, const QString& strItem, double dValue, bool bHasValue, const QString& strUnit,
                   const QVector<vision::CpkItem>& vecItems, QVector<QVector<double>>* pOut, QVector<CpkSeenItem>* pSeen) {
    if (pSeen && eSrc == ValueSrc::CheckItem) {   // 20261109 ZJH 要记见过的（只记检查项：工具字段与对位键的候选另有来处）
        const CpkSeenItem s{strNode, strItem, strUnit, vision::CpkKind::CheckItem, QString()};   // 20261109 ZJH 这一项
        if (!pSeen->contains(s)) pSeen->push_back(s);     // 20261109 ZJH 没记过才记
    }
    if (!bHasValue) return;   // 20261109 ZJH 没有值（库里 null、运行时 NaN）：跳过
    for (int i = 0; i < vecItems.size(); ++i) {   // 20261109 ZJH 逐条统计项比
        const vision::CpkItem& it = vecItems.at(i);   // 20261109 ZJH 这一条
        bool bMatch = false;   // 20261109 ZJH 这个值是不是这一条的
        switch (it.eKind) {    // 20261109 ZJH 按统计项的种类认来源
        case vision::CpkKind::CheckItem:   // 20261109 ZJH 检查项：items 里节点 + 名都对上
            bMatch = eSrc == ValueSrc::CheckItem && it.strNode == strNode && it.strKey == strItem;
            break;
        case vision::CpkKind::ToolField:   // 20261109 ZJH 工具字段：vals 里键 = 节点.字段
            bMatch = eSrc == ValueSrc::Vals && vision::cpkFieldValueKey(it.strNode, it.strKey) == strItem;
            break;
        case vision::CpkKind::Assembly:    // 20261109 ZJH 对位结果：vals 里键 = asm.*（节点不看）
            bMatch = eSrc == ValueSrc::Vals && it.strKey == strItem;
            break;
        }
        if (bMatch) (*pOut)[i].push_back(dValue);   // 20261109 ZJH 对上：收进这一条
    }
}
}   // namespace

// 20261109 ZJH 一件的 items JSON → 各统计项的值
QVector<QVector<double>> cpkValuesOfItemsJson(const QString& strItemsJson, const QVector<vision::CpkItem>& vecItems, QVector<CpkSeenItem>* pSeen) {
    QVector<QVector<double>> out(vecItems.size());   // 20261109 ZJH 与统计项平行
    if (strItemsJson.isEmpty()) return out;          // 20261109 ZJH 这一件没有检查项（库里 NULL）
    const QJsonDocument doc = QJsonDocument::fromJson(strItemsJson.toUtf8());   // 20261109 ZJH 解析
    if (!doc.isArray()) return out;                  // 20261109 ZJH 坏了：全空
    for (const QJsonValue& v : doc.array()) {        // 20261109 ZJH 逐个检查项（写库时的先后）
        const QJsonObject o = v.toObject();          // 20261109 ZJH 这一项
        const QJsonValue vValue = o.value(QStringLiteral("v"));   // 20261109 ZJH 值：NaN 写库时是 null
        dispatchValue(ValueSrc::CheckItem, o.value(QStringLiteral("n")).toString(), o.value(QStringLiteral("i")).toString(),
                      vValue.toDouble(), vValue.isDouble(), o.value(QStringLiteral("u")).toString(), vecItems, &out, pSeen);   // 20261109 ZJH 只有是数才有值
    }
    return out;   // 20261109 ZJH 交回
}

// 20261109 ZJH 运行时的检查项 → 各统计项的值
QVector<QVector<double>> cpkValuesOfCheckItems(const QVector<abi::CheckItem>& vecChecks, const QVector<vision::CpkItem>& vecItems, QVector<CpkSeenItem>* pSeen) {
    QVector<QVector<double>> out(vecItems.size());   // 20261109 ZJH 与统计项平行
    for (const abi::CheckItem& c : vecChecks) {      // 20261109 ZJH 逐个检查项（引擎给的先后 = 写库的先后）
        // 20261109 ZJH 值不是有限数 = 没有值（写库时 numOrNull 把它写成 null，两路同口径）
        dispatchValue(ValueSrc::CheckItem, c.strNode, c.strName, c.dValue, std::isfinite(c.dValue), c.strUnit, vecItems, &out, pSeen);
    }
    return out;   // 20261109 ZJH 交回
}

// 20261109 ZJH P2：一件的 vals JSON → 工具字段 / 对位类统计项的值
QVector<QVector<double>> cpkValuesOfValsJson(const QString& strValsJson, const QVector<vision::CpkItem>& vecItems) {
    QVector<QVector<double>> out(vecItems.size());   // 20261109 ZJH 与统计项平行
    if (strValsJson.isEmpty()) return out;           // 20261109 ZJH 这一件没有随件落盘的数（库里 NULL：检测工位没选工具字段、老行）
    const QJsonDocument doc = QJsonDocument::fromJson(strValsJson.toUtf8());   // 20261109 ZJH 解析
    if (!doc.isObject()) return out;                 // 20261109 ZJH 坏了：全空
    const QJsonObject o = doc.object();              // 20261109 ZJH {键: 值}
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {   // 20261109 ZJH 逐个键（一个键一个值：对上的统计项各收一个）
        dispatchValue(ValueSrc::Vals, QString(), it.key(), it.value().toDouble(), it.value().isDouble(), QString(), vecItems, &out, nullptr);   // 20261109 ZJH null 跳过
    }
    return out;   // 20261109 ZJH 交回
}

// 20261109 ZJH P2：运行时的随件落盘的数 → 工具字段 / 对位类统计项的值
QVector<QVector<double>> cpkValuesOfVals(const QMap<QString, double>& mapVals, const QVector<vision::CpkItem>& vecItems) {
    QVector<QVector<double>> out(vecItems.size());   // 20261109 ZJH 与统计项平行
    for (auto it = mapVals.cbegin(); it != mapVals.cend(); ++it) {   // 20261109 ZJH 逐个键
        // 20261109 ZJH 值不是有限数 = 没有值（写库时写成 null，两路同口径）
        dispatchValue(ValueSrc::Vals, QString(), it.key(), it.value(), std::isfinite(it.value()), QString(), vecItems, &out, nullptr);
    }
    return out;   // 20261109 ZJH 交回
}

namespace {
// 20261109 ZJH P2：两份平行表合起来（种类不同，同一条统计项只会从一路拿到值；保险起见按先后接上）
QVector<QVector<double>> mergeParallel(QVector<QVector<double>> a, const QVector<QVector<double>>& b) {
    for (int i = 0; i < a.size() && i < b.size(); ++i) a[i] += b.at(i);   // 20261109 ZJH 逐条接上
    return a;   // 20261109 ZJH 交回
}
}   // namespace

// 20261109 ZJH P2：一行库记录（items + vals）
QVector<QVector<double>> cpkValuesOfRow(const QString& strItemsJson, const QString& strValsJson, const QVector<vision::CpkItem>& vecItems, QVector<CpkSeenItem>* pSeen) {
    return mergeParallel(cpkValuesOfItemsJson(strItemsJson, vecItems, pSeen), cpkValuesOfValsJson(strValsJson, vecItems));   // 20261109 ZJH 两路合起来
}

// 20261109 ZJH P2：运行时的一件（检查项 + 随件落盘的数）
QVector<QVector<double>> cpkValuesOfRecord(const QVector<abi::CheckItem>& vecChecks, const QMap<QString, double>& mapVals, const QVector<vision::CpkItem>& vecItems,
                                           QVector<CpkSeenItem>* pSeen) {
    return mergeParallel(cpkValuesOfCheckItems(vecChecks, vecItems, pSeen), cpkValuesOfVals(mapVals, vecItems));   // 20261109 ZJH 两路合起来
}

}   // namespace quartz::ui
