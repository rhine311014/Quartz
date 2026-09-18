#pragma once
#include "ImageMathParams.h"
#include "ITool.h"
#include <QString>
#include <HalconCpp.h>
namespace quartz::tools {

// 20260918 ZJH P3 图像运算（用户 09-18 对照参考软件 XXVision 的 ImageArithmetic）：两张图之间的
// 像素级运算。本项目此前没有任何节点能把两张图放在一起算——五种运算与各自的现场用途见 ImageMathParams.h。
// 无状态：每轮按参数算一次
class ImageMathTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("ImageMath"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("图像运算"); }
    QString category() const override { return QStringLiteral("采集"); }   // 主产物是一张图，同预处理/几何校正
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ImageMathParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    ImageMathParams m_params;
};

}   // namespace quartz::tools
