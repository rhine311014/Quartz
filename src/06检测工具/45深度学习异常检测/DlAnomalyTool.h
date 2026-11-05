#pragma once
#include "ITool.h"
#include "DlAnomalyParams.h"

namespace quartz::tools {

// 20260930 ZJH P7c 深度学习异常检测（设计 docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md）：
// 只用良品训练的模型给一个异常分数，分数 ≤ 阈值合格；超线的像素圈出来画在图上（不参与判定）。
// 模型由节点自己持有（裁定 P7-a）、首次运行时载（裁定 P7-e）
class DlAnomalyTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("DlAnomaly"); }      // 20261031 ZJH 类型名：注册表与配方存盘都按它认
    QString typeName() const override { return staticTypeName(); }               // 20261031 ZJH 实例上取类型名，与静态的同值
    QString displayName() const override { return QStringLiteral("AI 缺陷检测"); }   // 20261027 ZJH A1：原「深度学习异常检测」
    QString category() const override { return QStringLiteral("AI"); }              // 20261027 ZJH A1：原「检测」
    const QVector<abi::ParamSpec>& paramSpecs() const override { return DlAnomalyParams::specs(); }  // 20261031 ZJH 参数规格表，界面按它生成编辑控件
    QVector<abi::FieldDesc> outputFields() const override;                       // 20261031 ZJH 声明输出字段
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }  // 20261031 ZJH 装参数（改参不载模型）
    abi::ToolStatus run(abi::ToolContext& ctx) override;  // 20261031 ZJH 每帧运行：推理出异常分数，对判定线判
    void save(QJsonObject& o) const override { m_params.toJson(o); }             // 20261031 ZJH 存盘：参数写成 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }           // 20261031 ZJH 读盘：从 JSON 恢复参数
private:
    DlAnomalyParams m_params;    // 参数
    dl::DlSession   m_session;   // 清单与模型（改参不载，首次运行时载）
};

}   // namespace quartz::tools
