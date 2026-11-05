#pragma once
#include "ITool.h"
#include "JudgeParams.h"
namespace quartz::tools {
// 20260903 ZJH 判定（S1 设计 §3.5）：不读图；工位 ok = 参与节点 ok 的 AND 且各规则 ok；items 只含规则项（上游检查项由工位线程按节点打包）
class JudgeTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Judge"); }  // 20261031 ZJH 类型名：配方与注册表按它认，不能改
    QString typeName() const override { return staticTypeName(); }       // 20261031 ZJH 本实例的类型名，同上
    QString displayName() const override { return QStringLiteral("判定"); }  // 20261031 ZJH 界面显示名
    QString category() const override { return QStringLiteral("判定"); }     // 20261031 ZJH 分类串（界面左栏分组另按工具目录定）
    // 20261031 ZJH 参数规格表：界面按它渲染属性表
    const QVector<abi::ParamSpec>& paramSpecs() const override { return JudgeParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;                 // 20261031 ZJH 声明本节点写进结果表的输出字段
    // 20261031 ZJH 应用一组参数：校验通过才写进成员，被拒时原因写进 pErr、成员不变
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;                   // 20261031 ZJH 跑一帧：汇总上游 ok、算规则、写判定
    void save(QJsonObject& o) const override { m_params.toJson(o); }       // 20261031 ZJH 参数存进配方 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }     // 20261031 ZJH 从配方 JSON 读回参数
private:
    JudgeParams m_params;  // 20261031 ZJH 当前生效的参数
};
}
