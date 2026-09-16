#pragma once
#include "SurfaceTextureParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260916 ZJH M6e P1 表面纹理：六档背景抑制出增强图 + 共生矩阵四特征各判一条。设计理由见 Params.h 头注。
// 归在「采集」类（与预处理、几何校正同列）：它的主产物是**一张图**，下游斑点/浓淡把 imageFrom 指过来即可。
class SurfaceTextureTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("SurfaceTexture"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("表面纹理"); }
    QString category() const override { return QStringLiteral("采集"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return SurfaceTextureParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    SurfaceTextureParams m_params;
};
}   // namespace quartz::tools
