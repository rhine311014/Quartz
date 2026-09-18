#pragma once
#include "ImageTransformParams.h"
#include "ITool.h"
#include <QString>
#include <HalconCpp.h>
namespace quartz::tools {

// 20260918 ZJH P3 图像变换（用户 09-18 对照参考软件 XXVision 的 ImageTransform）：旋转 / 镜像 /
// 缩放 / 四点透视。与 22几何校正 的分工见 ImageTransformParams.h 头注——一句话：
// 这里是**装机时定死**的几何，那里是**跟着零件走**的几何。无状态，每轮按参数算一次
class ImageTransformTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("ImageTransform"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("图像变换"); }
    QString category() const override { return QStringLiteral("采集"); }   // 主产物是一张图，同预处理/几何校正
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ImageTransformParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    ImageTransformParams m_params;
};

}   // namespace quartz::tools
