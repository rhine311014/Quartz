#pragma once
#include "ImageQualityParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260913 ZJH 成像质量闸门（A-25）。ROI 内量四个读数并各自判一条：
// 削顶占比 / 压黑占比 / 清晰度（对亮度归一）/ 对比度。
//
// **它只判不改图**。改图是 21预处理 的事，而且削顶的像素回不来——让闸门顺手「修一修」
// 只会把真问题（曝光过头）盖住，下游还以为自己量的是真数据。
//
// 放在流程最前面（图像源之后、定位之前）：一帧废图上做的定位与测量全都没有意义，
// 越早拦住，现场越容易把原因对上号。
class ImageQualityTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("ImageQuality"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("成像质量"); }
    QString category() const override { return QStringLiteral("检测"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ImageQualityParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    ImageQualityParams m_params;
};
}   // namespace quartz::tools
