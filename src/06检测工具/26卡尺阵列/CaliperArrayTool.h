#pragma once
#include "CaliperArrayParams.h"
#include "CaliperPath.h"   // 20260930 ZJH P8a：路径几何与句柄缓存搬进公共头，与趋势边缘共用
#include "ITool.h"
#include <QString>
#include <HalconCpp.h>
#include <vector>
namespace quartz::tools {

// 20260913 ZJH M6b 卡尺阵列（A-15）。沿一条线或一段圆弧均匀布 N 个卡尺，每个垂直于路径量一次，
// 再把 N 个读数做统计。与单卡尺的分工见 CaliperArrayParams.h 的头注。
class CaliperArrayTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("CaliperArray"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("卡尺阵列"); }
    QString category() const override { return QStringLiteral("测量"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return CaliperArrayParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    CaliperArrayParams m_params;
    // 20260913 ZJH 量测句柄缓存（动机、缓存键两半、线程性见 00公共/CaliperPath.h 的 CaliperMeasureCache；20260930 ZJH P8a 搬过去与趋势边缘共用）
    CaliperMeasureCache m_cache;
};

}   // namespace quartz::tools
