#pragma once
#include "ITool.h"
#include "TemplateParams.h"

namespace quartz::tools {

// 20260903 ZJH 空算子模板：不做任何视觉处理，只演示算子的全部义务——静态参数、自描述输出、
// HALCON 调用包 try/catch、绝不抛异常、load(save()) 恒等。S1 的算子复制这三对文件改名即可
class TemplateTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Template"); }  // 20261031 ZJH 类型名：注册表与方案文件都认它，不能改
    QString typeName() const override { return staticTypeName(); }          // 20261031 ZJH 实例的类型名，同上
    QString displayName() const override { return QStringLiteral("模板算子"); }  // 20261031 ZJH 界面显示名
    QString category() const override { return QStringLiteral("输出"); }       // 20261031 ZJH 分类串（左栏分组由工具目录定，不看它）
    // 20261031 ZJH 参数规格交给界面渲染
    const QVector<abi::ParamSpec>& paramSpecs() const override { return TemplateParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;                   // 20261031 ZJH 自描述的输出字段
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;   // 20261031 ZJH 应用参数，失败时写原因
    abi::ToolStatus run(abi::ToolContext& ctx) override;                     // 20261031 ZJH 跑一帧
    void save(QJsonObject& o) const override { m_params.toJson(o); }         // 20261031 ZJH 存盘：参数写进 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }       // 20261031 ZJH 加载：从 JSON 读回参数
private:
    TemplateParams m_params;  // 20261031 ZJH 本算子的参数
};

}
