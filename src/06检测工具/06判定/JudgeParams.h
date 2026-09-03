#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QStringList>
#include <QVector>
#include <array>
namespace quartz::tools {
// 20260903 ZJH 判定参数（S1 设计 §3.5，用户决策 3）：useNodes 与固定 4 槽规则，每槽 6 个键 rule{K}Left/Right/Op/Min/Max/Name
struct JudgeRule {
    QString strLeft, strRight, strOp = QStringLiteral("diff"), strName;
    double  dMin = -1e9, dMax = 1e9;
    bool empty() const { return strLeft.isEmpty() && strRight.isEmpty(); }
};
class JudgeParams {
public:
    static constexpr int kRules = 4;
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    const QStringList& useNodes() const { return m_lstUseNodes; }
    const std::array<JudgeRule, kRules>& rules() const { return m_rules; }
private:
    static QString key(int nRule, const char* szSuffix) { return QStringLiteral("rule%1%2").arg(nRule + 1).arg(QLatin1String(szSuffix)); }
    QStringList                   m_lstUseNodes;
    std::array<JudgeRule, kRules> m_rules;
};
}
