// 20261110 ZJH P3 一键进 CPK 的纯逻辑（见头文件）
#include "CpkQuickAdd.h"

#include "CalcRules.h"    // 20261111 ZJH calc::parseRules：计算节点的限在 rules 原文里，按槽号取对应那一条
#include "CheckItem.h"    // abi::kFieldOk
#include "JudgeMath.h"    // limitKeysOf：判定上下限存在哪两个键
#include "Solution.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QMetaType>
#include <cmath>

namespace quartz::ui {

namespace {

// 20261111 ZJH 计算节点的 valueK 槽 ↔ rules 里第 K 条规则（引擎按规则序写 value1..8）：取那一条的 min / max。
// 口径同别的节点（cpkNodeLimits）：哨兵（|v| ≥ 1e9）或非有限数 = 这一边不限；两边都不限交回假。字段不是 valueK、没有第 K 条规则也交回假。
// 写反（下限大于上限）的限照实交出，由 addToolFieldToCpk 的 spec.valid() 挡掉
bool calcSlotLimits(const vision::FlowNode& node, const QString& strField, double* pLsl, double* pUsl) {
    if (!strField.startsWith(QLatin1String("value"))) return false;   // 20261111 ZJH 只有 value1..8 槽对应规则（values 是多值、不在候选里）
    bool bNum = false;                                                 // 20261111 ZJH 槽号转没转成数
    const int nSlot = strField.mid(5).toInt(&bNum);                    // 20261111 ZJH 槽号（1 起）
    if (!bNum || nSlot < 1) return false;                              // 20261111 ZJH 不是槽
    QVector<calc::CalcRule> vecRules;                                  // 20261111 ZJH 解析出的规则（写错的那条也在表里，限仍可读）
    QString strErr;                                                    // 20261111 ZJH 整段写坏的原因（这里不用：写坏 = 没有规则）
    if (!calc::parseRules(node.params.value(QStringLiteral("rules")).toString(), &vecRules, &strErr)) return false;   // 20261111 ZJH 整段不是 JSON 数组：没有限
    if (nSlot > vecRules.size()) return false;                         // 20261111 ZJH 没有第 K 条规则：没有限
    const calc::CalcRule& rule = vecRules.at(nSlot - 1);               // 20261111 ZJH 对应的那一条
    bool bLsl = false, bUsl = false;                                   // 20261111 ZJH 两边各有没有
    // 20261111 ZJH 一边有限：有限数且不到哨兵
    auto fnLimited = [](double d) { return std::isfinite(d) && std::fabs(d) < vision::kCpkUnlimited; };
    double dLsl = -vision::kCpkUnlimited, dUsl = vision::kCpkUnlimited;   // 20261111 ZJH 先当不限
    if (fnLimited(rule.dMin)) { dLsl = rule.dMin; bLsl = true; }       // 20261111 ZJH 下限
    if (fnLimited(rule.dMax)) { dUsl = rule.dMax; bUsl = true; }       // 20261111 ZJH 上限
    if (pLsl) *pLsl = dLsl;   // 20261111 ZJH 交出下限
    if (pUsl) *pUsl = dUsl;   // 20261111 ZJH 交出上限
    return bLsl || bUsl;      // 20261111 ZJH 至少一边有限
}

}   // namespace

// 20261110 ZJH 单值的数、不是 ok / err
bool cpkFieldEligible(const abi::FieldDesc& fd) {
    const bool bNumber = fd.nType == QMetaType::Double || fd.nType == QMetaType::Float || fd.nType == QMetaType::Int || fd.nType == QMetaType::UInt
                         || fd.nType == QMetaType::LongLong || fd.nType == QMetaType::ULongLong || fd.nType == QMetaType::Short || fd.nType == QMetaType::UShort;   // 20261110 ZJH 是数
    if (!bNumber || fd.bMultiRow || fd.nElemType != 0) return false;   // 20261110 ZJH 不是单值的数：随件落盘只认单值
    if (fd.strName == QLatin1String(abi::kFieldOk) || fd.strName == QLatin1String("err")) return false;   // 20261110 ZJH 判定 / 错误码不是测量值
    return true;   // 20261110 ZJH 能加
}

// 20261110 ZJH 状态：先核工位 / 节点 / 字段，再看统计项里有没有
CpkQuickState cpkQuickState(const vision::Solution& sol, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode, const QString& strField) {
    const vision::StationDef* pSt = sol.station(strStation);   // 20261110 ZJH 工位
    if (!pSt) return CpkQuickState::Unavailable;               // 20261110 ZJH 工位不在
    const vision::FlowNode* pNode = pSt->flow.node(strNode);   // 20261110 ZJH 节点
    if (!pNode) return CpkQuickState::Unavailable;             // 20261110 ZJH 节点不在方案里
    bool bEligible = false;   // 20261110 ZJH 这个字段在不在、能不能加
    for (const abi::FieldDesc& fd : registry.outputFields(pNode->strType)) {   // 20261110 ZJH 它声明的输出
        if (fd.strName == strField) { bEligible = cpkFieldEligible(fd); break; }   // 20261110 ZJH 找到：看能不能加
    }
    if (!bEligible) return CpkQuickState::Unavailable;   // 20261110 ZJH 字段不在 / 不是单值数
    for (const vision::CpkItem& it : vision::cpkItemsOf(*pSt)) {   // 20261110 ZJH 本工位已有的统计项
        if (it.eKind == vision::CpkKind::ToolField && it.strNode == strNode && it.strKey == strField) return CpkQuickState::Added;   // 20261110 ZJH 已经加过
    }
    return CpkQuickState::CanAdd;   // 20261110 ZJH 能加
}

// 20261110 ZJH 节点自己的判定上下限
bool cpkNodeLimits(const vision::FlowNode& node, const vision::ToolRegistry& registry, const QString& strField, double* pLsl, double* pUsl) {
    if (pLsl) *pLsl = -vision::kCpkUnlimited;   // 20261110 ZJH 先当不限
    if (pUsl) *pUsl = vision::kCpkUnlimited;    // 20261110 ZJH 先当不限
    const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(node.strType);   // 20261110 ZJH 这个算子的参数规格
    const LimitKeys keys = limitKeysOf(node.strType, vecSpecs, node.strName + QLatin1Char('.') + strField, strField);   // 20261110 ZJH 上下限的键
    if (keys.isRule()) return calcSlotLimits(node, strField, pLsl, pUsl);   // 20261111 ZJH 计算节点：限在 rules 原文里，按 valueK 槽取第 K 条规则的 min / max
    if (!keys.found()) return false;   // 20261110 ZJH 没有限值参数：不取
    // 20261110 ZJH 读一个键的有效值（写了取写的，没写取规格缺省）；哨兵（|v| ≥ 1e9）或不是数 = 不限
    auto fnRead = [&](const QString& strKey, double* pOut, bool* pHas) {
        if (strKey.isEmpty()) return;   // 20261110 ZJH 这一边没有键
        QVariant v = node.params.value(strKey);   // 20261110 ZJH 节点上写的
        if (!node.params.contains(strKey)) {      // 20261110 ZJH 没写：取规格缺省
            for (const abi::ParamSpec& s : vecSpecs) {   // 20261110 ZJH 逐条找键
                if (s.strKey == strKey) { v = s.varDefault; break; }   // 20261110 ZJH 找到：取缺省
            }
        }
        bool bNum = false;                    // 20261110 ZJH 转没转成数
        const double d = v.toDouble(&bNum);   // 20261110 ZJH 值
        if (!bNum || !std::isfinite(d) || std::fabs(d) >= vision::kCpkUnlimited) return;   // 20261110 ZJH 不限
        *pOut = d;      // 20261110 ZJH 这一边的限
        *pHas = true;   // 20261110 ZJH 有限
    };
    double dLsl = -vision::kCpkUnlimited, dUsl = vision::kCpkUnlimited;   // 20261110 ZJH 结果
    bool bLsl = false, bUsl = false;        // 20261110 ZJH 两边各有没有
    fnRead(keys.strMinKey, &dLsl, &bLsl);   // 20261110 ZJH 下限
    fnRead(keys.strMaxKey, &dUsl, &bUsl);   // 20261110 ZJH 上限
    if (pLsl) *pLsl = dLsl;   // 20261110 ZJH 交出下限
    if (pUsl) *pUsl = dUsl;   // 20261110 ZJH 交出上限
    return bLsl || bUsl;      // 20261110 ZJH 至少一边有限
}

// 20261110 ZJH 加进统计项（+ 规格）
bool addToolFieldToCpk(vision::Solution& sol, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode, const QString& strField,
                       const QString& strDisplay, bool* pAdded, QString* pWhy) {
    if (pAdded) *pAdded = false;   // 20261110 ZJH 先当没加
    const CpkQuickState eState = cpkQuickState(sol, registry, strStation, strNode, strField);   // 20261110 ZJH 状态
    if (eState == CpkQuickState::Unavailable) {   // 20261110 ZJH 加不了
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::CpkQuickAdd", "「%1.%2」不是能统计的数值输出").arg(strNode, strField);   // 20261110 ZJH 说原因
        return false;   // 20261110 ZJH 失败
    }
    if (eState == CpkQuickState::Added) return true;   // 20261110 ZJH 已经在：不重复加，不算失败
    const vision::StationDef* pSt = sol.station(strStation);   // 20261110 ZJH 工位（状态已核过在）
    const vision::FlowNode* pNode = pSt->flow.node(strNode);   // 20261110 ZJH 节点
    vision::CpkItem item;                               // 20261110 ZJH 新统计项（同 CpkSettingsPanel::addCandidate 的工具字段）
    item.strId = vision::newCpkItemId(sol);             // 20261110 ZJH 新 id
    item.strStation = strStation;                       // 20261110 ZJH 工位
    item.eKind = vision::CpkKind::ToolField;            // 20261110 ZJH 工具字段
    item.strNode = strNode;                             // 20261110 ZJH 节点
    item.strKey = strField;                             // 20261110 ZJH 字段名
    item.strName = strDisplay;                          // 20261110 ZJH 显示名（空 = 按「节点 · 字段名」拼）
    for (const abi::FieldDesc& fd : registry.outputFields(pNode->strType)) {   // 20261110 ZJH 单位取字段声明的
        if (fd.strName == strField) { item.strUnit = fd.strUnit; break; }      // 20261110 ZJH 找到：记单位
    }
    item.nSinceMs = QDateTime::currentMSecsSinceEpoch();   // 20261110 ZJH 只存选进来之后的件
    // 20261110 ZJH 节点有判定限先取好（写统计项之后 pNode 指针可能随方案重排失效）
    double dLsl = 0.0, dUsl = 0.0;   // 20261110 ZJH 节点的限
    const bool bLimits = cpkNodeLimits(*pNode, registry, strField, &dLsl, &dUsl);   // 20261110 ZJH 有没有限
    QVector<vision::CpkItem> vecItems = vision::cpkItemsOf(*pSt);   // 20261110 ZJH 此刻的统计项
    vecItems.push_back(item);                                       // 20261110 ZJH 接在末尾
    if (!vision::setCpkItems(sol, strStation, vecItems, pWhy)) return false;   // 20261110 ZJH 写统计项（失败原因交回）
    if (bLimits) {   // 20261110 ZJH 带过去当本配方的规格（门槛缺省）；没有限就不写规格
        vision::CpkSpecMap specs = vision::cpkSpecsOf(sol);   // 20261110 ZJH 本配方此刻的规格表
        vision::CpkSpec spec;                                 // 20261110 ZJH 新规格（缺省不限、门槛 1.33）
        spec.dLsl = dLsl;                                     // 20261110 ZJH 下限
        spec.dUsl = dUsl;                                     // 20261110 ZJH 上限
        if (spec.valid()) {   // 20261110 ZJH 两边都填时下限要小于上限；写反了的限不带过去（用户在 CPK 页自己填）
            specs.insert(item.strId, spec);        // 20261110 ZJH 放进表
            vision::setCpkSpecs(sol, specs);       // 20261110 ZJH 写回、置脏
        }
    }
    if (pAdded) *pAdded = true;   // 20261110 ZJH 这一次真加了
    return true;                  // 20261110 ZJH 成功
}

}   // namespace quartz::ui
