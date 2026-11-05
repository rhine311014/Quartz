#pragma once
#include "CalcParams.h"
#include "ITool.h"
namespace quartz::tools {
// 20260929 ZJH P5b（设计 docs/superpowers/specs/2026-09-29-quartz-p5-expression-calc-design.md §3）：「计算」节点——
// 按规则算表达式（引用上游 {节点.字段}）、判上下限；输出 ok（NG 级规则全合格）、items（每条一个检查项）、values（按规则序）、value1 … value8（固定槽）。
// 引用落在分支没走到的节点上 → 那条不适用（不出检查项、不判 NG）；规则写错 / 类型不对 → 配置错；除以 0、缺值等 → 这条判 NG 并说清
class CalcTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Calc"); }  // 20261031 ZJH 类型名（注册表与方案文件里的键），静态版给登记用
    QString typeName() const override { return staticTypeName(); }      // 20261031 ZJH 类型名，与静态版相同
    QString displayName() const override { return QStringLiteral("计算"); }  // 20261031 ZJH 界面上显示的名字
    QString category() const override { return QStringLiteral("判定"); }     // 20261031 ZJH 工具箱里归在「判定」类
    const QVector<abi::ParamSpec>& paramSpecs() const override { return CalcParams::specs(); }  // 20261031 ZJH 参数规格表（只有规则一项）
    QVector<abi::FieldDesc> outputFields() const override;                 // 20261031 ZJH 声明本节点输出的结果字段
    // 20261031 ZJH 装参数：交给参数类解析规则，规则写错不拒绝
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;                   // 20261031 ZJH 跑一帧：逐条求值、判上下限、写检查项
    void save(QJsonObject& o) const override { m_params.toJson(o); }       // 20261031 ZJH 参数存进方案文件
    void load(const QJsonObject& o) override { m_params.fromJson(o); }     // 20261031 ZJH 从方案文件读回参数

private:
    CalcParams m_params;  // 20261031 ZJH 当前生效的参数（规则原文与解析结果）
};
}
