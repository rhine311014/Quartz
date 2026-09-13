#pragma once
#include "FixtureParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {

// 20260913 ZJH M2-T1 位置修正（A-06 / 基恩士 K8）。把「参考图上的某个位姿」与「当前图上量到的同一个位姿」
// 配成一对，算出基准坐标系发进结果表；下游八个带 ROI 的算子经 abi::BaseTransform 消费它，ROI 就跟着来料走。
// 参数与三种来源的取舍见 FixtureParams.h 的头注，坐标口径与数学落法见 FixtureTool.cpp 顶部。
// 无状态：不吃图、不缓存任何句柄，每轮只读上游标量算一个矩阵
class FixtureTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Fixture"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("位置修正"); }
    // 20260913 ZJH 类别取「定位」：与形状匹配、拟合直线同类——它们的共同点是**产出位置信息供别人用**，
    // 而不是自己出一个测量读数
    QString category() const override { return QStringLiteral("定位"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return FixtureParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    FixtureParams m_params;
};

}   // namespace quartz::tools
