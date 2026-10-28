// 20261021 ZJH 由 scripts/new_tool.ps1 从 00模板 生成（点集拟合 / FitPoints）：算法写进 FitPointsTool::run()，参数写进 FitPointsParams
#pragma once
#include "ITool.h"
#include "FitPointsParams.h"

namespace quartz::tools {

// 20260903 ZJH 空算子模板：不做任何视觉处理，只演示算子的全部义务——静态参数、自描述输出、
// HALCON 调用包 try/catch、绝不抛异常、load(save()) 恒等。S1 的算子复制这三对文件改名即可
class FitPointsTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("FitPoints"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("点集拟合"); }
    QString category() const override { return QStringLiteral("测量"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return FitPointsParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    FitPointsParams m_params;
};

}
