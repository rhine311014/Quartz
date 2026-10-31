#pragma once
#include "ConditionParams.h"
#include "ITool.h"
namespace quartz::tools {
// 20260927 ZJH ④ 条件跳过（用户 09-27「没走到的分支 = 中性跳过、不算 NG」，不引入表达式）：「条件」门控节点。
// 本算子只做一件事：看一个上游字段（第几个值），按五种结构化写法之一写出 branch（放行 / 不放行）。
// **谁跑谁不跑由引擎定**（FlowEngine：它后面那一支在不放行时整支记「不适用」）——算子看不见流程结构，也不该看见。
// 不写 ok：它不是检查项，正常跑完不影响工位判定；「落空」（同源的几个条件都没放行）由引擎在它身上补 ok=false
class ConditionTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Condition"); }  // 20261031 ZJH 类型名：注册表与配方存盘都按它认
    QString typeName() const override { return staticTypeName(); }           // 20261031 ZJH 实例上取类型名，与静态的同值
    QString displayName() const override { return QStringLiteral("条件"); }    // 20261031 ZJH 界面上显示的名字
    QString category() const override { return QStringLiteral("逻辑"); }       // 20261031 ZJH 分类串，左栏分组由工具目录另定
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ConditionParams::specs(); }  // 20261031 ZJH 参数规格表，界面按它生成编辑控件
    QVector<abi::FieldDesc> outputFields() const override;                   // 20261031 ZJH 声明输出字段：放行、读到的值
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }  // 20261031 ZJH 装参数：校验钳位后写进成员
    abi::ToolStatus run(abi::ToolContext& ctx) override;                     // 20261031 ZJH 每帧运行：读条件源，写出放行与否
    void save(QJsonObject& o) const override { m_params.toJson(o); }         // 20261031 ZJH 存盘：参数写成 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }       // 20261031 ZJH 读盘：从 JSON 恢复参数，坏值钳回
private:
    ConditionParams m_params;  // 20261031 ZJH 本节点当前生效的参数
};
}
