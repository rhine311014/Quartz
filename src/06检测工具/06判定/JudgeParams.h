#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QStringList>
#include <QVector>
#include <array>
namespace quartz::tools {
// 20260903 ZJH 判定参数（S1 设计 §3.5，用户决策 3）：useNodes 与固定 4 槽规则，每槽 6 个键 rule{K}Left/Right/Op/Min/Max/Name
// 20260928 ZJH ⑤a P4：每槽加第 7 个键 rule{K}Agg「多值取法」（none 只收单值 / all 每个都在限内 / min 取最小 / max 取最大）
struct JudgeRule {
    QString strLeft, strRight, strOp = QStringLiteral("diff"), strName;
    QString strAgg = QStringLiteral("none");   // 20260928 ZJH ⑤a：左字段有多个值时怎么收成一个数；none = 只收单值（老方案缺键 = 这个）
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
