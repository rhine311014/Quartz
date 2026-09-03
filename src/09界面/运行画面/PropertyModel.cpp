#include "PropertyModel.h"
#include "ViewGeometry.h"

namespace quartz::ui {

bool sameAsRowValue(const PropertyRow& row, const QVariant& value) {
    const QVariant& varCur = row.varValue;
    if (!varCur.isValid()) return false;   // 20260904 ZJH 这一行还没有值：谈不上"没变"，照常提交
    switch (row.type) {
    case abi::ParamType::Bool:   return value.toBool() == varCur.toBool();
    case abi::ParamType::Int:    return value.toLongLong() == varCur.toLongLong();
    // 20260904 ZJH Double 用精确相等：两边都是 QDoubleSpinBox 这一次与上一次产出的同一个 double，中间没有
    // 累加运算，不存在需要容差的浮点误差。存量值精度高于规格 nDecimals 时（spin box 按 decimals() 取整）
    // 两边确实不等、仍会提交一次——那是终审 I5 记的潜伏项，出货五个算子的缺省值精度都不超过各自 nDecimals；
    // 不为一个当前不可达的场景引入"看着相等就算相等"的模糊判据
    case abi::ParamType::Double: return value.toDouble() == varCur.toDouble();
    case abi::ParamType::Text:   return value.toString() == varCur.toString();
    case abi::ParamType::Enum:   return value == varCur;   // 枚举值原样存原样比，不做数值归一化
    case abi::ParamType::Roi:    return value.toMap() == varCur.toMap();
    case abi::ParamType::Button: return false;             // Button 从不提交值，走不到这里
    }
    return false;   // 20260904 ZJH switch 已覆盖全部枚举值；兜底选"不相等"= 照常提交，宁可多提交也不吞掉真编辑
}

void PropertyModel::setNode(const vision::Solution& solution, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode) {
    m_strStation = strStation;
    m_strNode = strNode;
    reload(solution, registry);
}

void PropertyModel::reload(const vision::Solution& solution, const vision::ToolRegistry& registry) {
    m_vecRows.clear();
    const vision::StationDef* pStation = solution.station(m_strStation);
    if (!pStation) return;
    const vision::FlowNode* pNode = pStation->flow.node(m_strNode);
    if (!pNode) return;
    // 20260904 ZJH 值取「节点里存的」，缺键退回规格的缺省：方案文件只写改过的键是允许的（未知键保留、缺键用缺省）
    for (const abi::ParamSpec& spec : registry.paramSpecs(pNode->strType)) {
        PropertyRow row;
        row.strKey = spec.strKey; row.strLabel = spec.strLabel; row.strGroup = spec.strGroup; row.strTip = spec.strTip; row.strSuffix = spec.strSuffix;
        row.tier = spec.tier; row.type = spec.type;
        row.varMin = spec.varMin; row.varMax = spec.varMax; row.varDefault = spec.varDefault;
        row.nDecimals = spec.nDecimals; row.lstEnumText = spec.lstEnumText; row.lstEnumValue = spec.lstEnumValue;
        row.strDependKey = spec.strDependKey; row.lstShowWhen = spec.lstShowWhen; row.bOddOnly = spec.bOddOnly;
        row.varValue = pNode->params.contains(spec.strKey) ? pNode->params.value(spec.strKey) : spec.varDefault;
        if (spec.type == abi::ParamType::Roi) row.strRoiShape = roiShapeOf(spec);
        m_vecRows.push_back(row);
    }
}

QVariant PropertyModel::value(const QString& strKey) const {
    for (const PropertyRow& r : m_vecRows) if (r.strKey == strKey) return r.varValue;
    return QVariant();
}

bool PropertyModel::isVisible(const PropertyRow& row) const {
    if (row.strDependKey.isEmpty()) return true;
    bool bDependExists = false;
    QVariant varDepend;
    for (const PropertyRow& r : m_vecRows) if (r.strKey == row.strDependKey) { bDependExists = true; varDepend = r.varValue; break; }
    if (!bDependExists) return true;   // 20260904 ZJH 依赖键不在本节点：显示，别把参数藏没了
    if (row.lstShowWhen.isEmpty()) return true;
    for (const QVariant& v : row.lstShowWhen) if (v == varDepend) return true;
    return false;
}

bool PropertyModel::commit(vision::Solution& solution, const vision::ToolRegistry& registry, const QString& strKey, const QVariant& value, QString* pErr, QStringList* pCorrections) {
    if (pCorrections) pCorrections->clear();
    // 20260904 ZJH 唯一通路（设计 §6.2）：校验、修正、置脏、通知工位全在 Solution::setParam 里，界面不自己算
    if (!solution.setParam(m_strStation, m_strNode, strKey, value, registry, pErr, pCorrections)) return false;
    // 20260904 ZJH 回读方案里落下的值而不是把入参写回去：钳制/偶数加一之后的值以方案为准，编辑器要显示真正生效的那个
    if (const vision::StationDef* pStation = solution.station(m_strStation)) {
        if (const vision::FlowNode* pNode = pStation->flow.node(m_strNode)) {
            for (PropertyRow& r : m_vecRows) if (r.strKey == strKey && pNode->params.contains(strKey)) r.varValue = pNode->params.value(strKey);
        }
    }
    return true;
}

}
