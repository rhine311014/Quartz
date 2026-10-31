#pragma once
#include "ITool.h"
#include "DlClassifyParams.h"

namespace quartz::tools {

// 20260930 ZJH P7b 深度学习分类（设计 docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md）：
// 用姊妹项目导出的分类交付包判「这是哪一类」，类别在合格类别里且置信度够就合格。
// 模型由节点自己持有（裁定 P7-a）、首次运行时载（裁定 P7-e），在工位线程上同步推理
class DlClassifyTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("DlClassify"); }   // 20261031 ZJH 类型名：注册表与配方存盘都按它认
    QString typeName() const override { return staticTypeName(); }             // 20261031 ZJH 实例上取类型名，与静态的同值
    QString displayName() const override { return QStringLiteral("AI 分类"); }   // 20261027 ZJH A1：原「深度学习分类」
    QString category() const override { return QStringLiteral("AI"); }          // 20261027 ZJH A1：原「检测」
    const QVector<abi::ParamSpec>& paramSpecs() const override { return DlClassifyParams::specs(); }  // 20261031 ZJH 参数规格表，界面按它生成编辑控件
    QVector<abi::FieldDesc> outputFields() const override;                      // 20261031 ZJH 声明输出字段
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }  // 20261031 ZJH 装参数（改参不载模型）
    abi::ToolStatus run(abi::ToolContext& ctx) override;                        // 20261031 ZJH 每帧运行：推理，判类别与置信度
    void save(QJsonObject& o) const override { m_params.toJson(o); }            // 20261031 ZJH 存盘：参数写成 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }          // 20261031 ZJH 读盘：从 JSON 恢复参数
private:
    DlClassifyParams m_params;   // 参数
    dl::DlSession    m_session;  // 清单与模型（改参不载，首次运行时载）
};

}   // namespace quartz::tools
