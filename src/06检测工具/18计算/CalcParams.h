#pragma once
#include "Expr.h"
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {

// 20260929 ZJH P5b（设计 docs/superpowers/specs/2026-09-29-quartz-p5-expression-calc-design.md §3）：计算节点的一条规则
struct CalcRule {
    QString          strName;           // 规则名（检查项名；非空、节点内不重复）
    QString          strExpr;           // 表达式原文
    expr::ProgramPtr pProg;             // 编译好的表达式（应用参数时编译，运行时只求值；编译不过时为空、strError 说明）
    double           dMin = -1e9;       // 下限（缺省不限，同 CheckItem 口径）
    double           dMax = 1e9;        // 上限
    bool             bWarn = false;     // 级别：true = Warn（越限只提示、不进 ok）；false = NG（缺省）
    QString          strUnit;           // 单位（显示用）
    QString          strError;          // 这条写错了的原因（JSON 字段不对、表达式语法错带行列）；空 = 这条能跑
};

// 20260929 ZJH 计算节点的参数：只有一个 rules（Text 存 JSON 数组）。
// **应用参数不因规则内容拒绝**（同条件节点的口径：拒绝会让整个工位起不来）——写错的规则记下原因，运行期这一条报配置错，
// 编辑期体检与规则表编辑器当场指出来（裁定 P5-j）
class CalcParams {
public:
    static constexpr int kValueSlots = 8;   // value1 … value8 固定输出槽（裁定 P5-f）
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    const QVector<CalcRule>& rules() const { return m_vecRules; }
    const QString& rulesError() const { return m_strRulesError; }   // 整段写错（不是 JSON 数组）的原因；空 = 整段能解析
    // 20260929 ZJH 解析规则 JSON：每条都进 *pRules（写错的那条带 strError）；整段不是 JSON 数组时返回假、*pErr 说明
    static bool parseRules(const QString& strJson, QVector<CalcRule>* pRules, QString* pErr);

private:
    QString           m_strRules = QStringLiteral("[]");   // 原文（存盘原样写回）
    QVector<CalcRule> m_vecRules;                          // 解析结果
    QString           m_strRulesError;                     // 整段的解析错误
};

}
