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
    QString strLeft, strRight, strOp = QStringLiteral("diff"), strName;  // 20261031 ZJH 左右字段（节点.字段）、运算（缺省差值）与显示名
    QString strAgg = QStringLiteral("none");   // 20260928 ZJH ⑤a：左字段有多个值时怎么收成一个数；none = 只收单值（老方案缺键 = 这个）
    double  dMin = -1e9, dMax = 1e9;           // 20261031 ZJH 上下限，缺省 ∓1e9 即不判
    bool empty() const { return strLeft.isEmpty() && strRight.isEmpty(); }  // 20261031 ZJH 左右字段都没填 = 这一槽没用
};
// 20261031 ZJH 判定的参数：参与 AND 的节点列表，加固定 4 槽比较规则
class JudgeParams {
public:
    static constexpr int kRules = 4;  // 20261031 ZJH 规则槽数，固定 4 个
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表：属性表的行、量程与缺省，全进程一份
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 校验后写进成员，被拒时成员一个不改
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 全部参数按键名写进 JSON，存配方用
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从配方 JSON 读回（走同一条校验）
    const QStringList& useNodes() const { return m_lstUseNodes; }  // 20261031 ZJH 参与 AND 的节点名，空 = 全部上游
    const std::array<JudgeRule, kRules>& rules() const { return m_rules; }  // 20261031 ZJH 4 槽规则
private:
    // 20261031 ZJH 规则槽的键名：rule 加槽号（从 1 起）加后缀，如 rule1Left
    static QString key(int nRule, const char* szSuffix) { return QStringLiteral("rule%1%2").arg(nRule + 1).arg(QLatin1String(szSuffix)); }
    QStringList                   m_lstUseNodes;  // 20261031 ZJH 参与节点名列表
    std::array<JudgeRule, kRules> m_rules;        // 20261031 ZJH 4 槽规则
};
}
