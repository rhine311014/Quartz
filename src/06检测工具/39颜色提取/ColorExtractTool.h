#pragma once
#include "ColorExtractParams.h"
#include "ITool.h"
#include <QString>
#include <HalconCpp.h>
namespace quartz::tools {

// 20260918 ZJH P3 颜色提取（用户 09-18 对照参考软件 XXVision 的 ColorExtract）：本项目的第一个
// 彩色节点。通道提取（R/G/B/H/S/V）与颜色距离两种模式，详见 ColorExtractParams.h 头注。
// 无状态：每轮按参数算一次
class ColorExtractTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("ColorExtract"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("颜色提取"); }
    QString category() const override { return QStringLiteral("采集"); }   // 主产物是一张图，同预处理/几何校正
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ColorExtractParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    ColorExtractParams m_params;
};

}   // namespace quartz::tools
