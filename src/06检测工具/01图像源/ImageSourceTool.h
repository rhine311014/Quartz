#pragma once
#include "ITool.h"
#include "ImageSourceParams.h"
namespace quartz::tools {
// 20260903 ZJH 图像源（S1 设计 §3.1）：每条流程的头节点，把帧交进结果表 image，后面的算子都从它取图
class ImageSourceTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("ImageSource"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("图像源"); }
    QString category() const override { return QStringLiteral("采集"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ImageSourceParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    ImageSourceParams m_params;
};
}
