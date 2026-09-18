#pragma once
#include "EdgeImageParams.h"
#include "ITool.h"
#include <QString>
#include <HalconCpp.h>
namespace quartz::tools {

// 20260918 ZJH P3 边缘图（用户 09-18 对照参考软件 XXVision 的 EdgeExtract）：把灰度图变成边缘图，
// 并把边缘点数/占比当读数交出去。项目此前没有任何节点产出边缘图——详见 EdgeImageParams.h 头注。
// 无状态：每轮按参数算一次
class EdgeImageTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("EdgeImage"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("边缘图"); }
    QString category() const override { return QStringLiteral("采集"); }   // 主产物是一张图，同预处理/几何校正
    const QVector<abi::ParamSpec>& paramSpecs() const override { return EdgeImageParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    EdgeImageParams m_params;
};

}   // namespace quartz::tools
