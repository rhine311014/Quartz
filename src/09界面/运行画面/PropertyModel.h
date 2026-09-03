#pragma once
#include "ParamSpec.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include <QString>
#include <QVariant>
#include <QVector>

namespace quartz::ui {

// 20260904 ZJH 属性表的一行：算子的静态规格 + 这个节点当前的值。界面照它渲染，不写死任何算子的对话框（设计 §6.1）
struct PropertyRow {
    QString          strKey, strLabel, strGroup, strTip, strSuffix;
    abi::ParamTier   tier = abi::ParamTier::Field;
    abi::ParamType   type = abi::ParamType::Double;
    QVariant         varValue, varMin, varMax, varDefault;
    int              nDecimals = 2;
    QStringList      lstEnumText;
    QVariantList     lstEnumValue;
    QString          strDependKey;
    QVariantList     lstShowWhen;
    bool             bOddOnly = false;
    QString          strRoiShape;   // 20260904 ZJH 仅 Roi 类型有效：rect1 / rect2 / circle
};

// 20260904 ZJH 属性表模型（不含任何 QWidget，方便离屏测）：一个节点的行集合、可见性规则、提交通路。
// 提交只走 Solution::setParam——校验修正回显、置脏、发 paramChanged 都在那里，装配器再转给工位（设计 §6.2）
class PropertyModel {
public:
    void setNode(const vision::Solution& solution, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode);
    QVector<PropertyRow> rows() const { return m_vecRows; }
    QString station() const { return m_strStation; }
    QString node() const { return m_strNode; }
    QVariant value(const QString& strKey) const;
    // 20260904 ZJH 依赖键控制显示：没写依赖键就一直显示；依赖键不在本节点里也显示（宁可多显示，别把参数藏没了）
    bool isVisible(const PropertyRow& row) const;
    // 20260904 ZJH 提交：成功时把钳制后的值回写进本模型（界面据此刷新编辑器），失败时模型与方案都不动
    bool commit(vision::Solution& solution, const vision::ToolRegistry& registry, const QString& strKey, const QVariant& value, QString* pErr, QStringList* pCorrections);

private:
    void reload(const vision::Solution& solution, const vision::ToolRegistry& registry);
    QString              m_strStation, m_strNode;
    QVector<PropertyRow> m_vecRows;
};

}
