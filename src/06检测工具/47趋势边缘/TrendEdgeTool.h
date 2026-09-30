#pragma once
#include "ITool.h"
#include "TrendEdgeParams.h"

namespace quartz::tools {

// 20260930 ZJH P8a 趋势边缘（A-16，设计 docs/superpowers/specs/2026-09-30-quartz-p8-m6e-design.md）：沿一条线或一段圆弧逐点找边，
// 看边位置的走势——哪一段偏离基准（缺口 / 毛刺 / 崩边）、哪里突然跳了。与卡尺阵列的分工：卡尺阵列 = 各处尺寸匀不匀，本节点 = 一条边哪里坏了（裁定 P8-a）；
// 两者的路径几何与量测共用 00公共/CaliperPath.h，走势分析在 00公共/TrendAnalysis.h
class TrendEdgeTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("TrendEdge"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("趋势边缘"); }
    QString category() const override { return QStringLiteral("检测"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return TrendEdgeParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    TrendEdgeParams     m_params;   // 参数
    CaliperMeasureCache m_cache;    // 量测句柄缓存（动机见 CaliperPath.h）
};

}   // namespace quartz::tools
