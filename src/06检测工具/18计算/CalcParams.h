#pragma once
#include "CalcRules.h"   // 20260929 ZJH P5e-1：规则与解析在公共目录（裁定 P5-r）
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {

// 20260929 ZJH P5b（设计 docs/superpowers/specs/2026-09-29-quartz-p5-expression-calc-design.md §3）：计算节点的一条规则。
// P5e-1 起定义在公共目录（calc::CalcRule），规则表编辑器与体检用同一份
using CalcRule = calc::CalcRule;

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

private:
    QString           m_strRules = QStringLiteral("[]");   // 原文（存盘原样写回）
    QVector<CalcRule> m_vecRules;                          // 解析结果
    QString           m_strRulesError;                     // 整段的解析错误
};

}
