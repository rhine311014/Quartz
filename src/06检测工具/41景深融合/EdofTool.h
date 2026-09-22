#pragma once
#include "EdofParams.h"
#include "ITool.h"
#include <QString>
#include <HalconCpp.h>
namespace quartz::tools {

// 20260923 ZJH **景深融合 / EDOF**（用户 09-22 点名）。原理、与光度立体的分工、
// HALCON 的硬约束全部写在 EdofParams.h 的头注里，不在这里重复。
//
// 产出三张图进结果表：
//   · `fused`      合成清晰图——**用户要的那一张**，下游检测节点的「输入图键」指到它；
//   · `depth`      深度图（像素值 = 最清晰那一层的层号，byte）；
//   · `confidence` 置信度——哪些地方"根本没有一层清晰"（纯平面、过曝区）一眼可见。
//
// 无状态：每轮只按参数算一次，不缓存任何东西
class EdofTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("DepthOfFieldFusion"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("景深融合"); }
    // 20260923 ZJH 归「采集」：主产物是**图**、处在链条前端。与光度立体/二值化/预处理同一档
    QString category() const override { return QStringLiteral("采集"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return EdofParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    EdofParams m_params;
};

}   // namespace quartz::tools
