#pragma once
#include "ContourDefectParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260913 ZJH M6c 轮廓缺陷（A-17）。提亚像素轮廓 → 稳健拟合理想几何 → 有符号残差 → 连续超差并成段。
// 无状态：不像找圆那样缓存 metrology 模型——本节点每轮都要重新提边，没有可复用的句柄
class ContourDefectTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("ContourDefect"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("轮廓缺陷"); }
    QString category() const override { return QStringLiteral("检测"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ContourDefectParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    ContourDefectParams m_params;
};
}
