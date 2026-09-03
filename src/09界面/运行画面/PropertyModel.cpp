#include "PropertyModel.h"
#include "ViewGeometry.h"

namespace quartz::ui {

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
