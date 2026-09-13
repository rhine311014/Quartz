#pragma once
#include "ITool.h"
#include "PixelToPhysicalParams.h"

namespace quartz::tools {

// 20260913 ZJH M5-T3 像素转物理（A-19）。把上游的像素读数按工位标定换算成 µm / mm，并按物理单位判上下限。
// 参数与五种换算形状的取舍见 PixelToPhysicalParams.h 的头注；精确档与近似档的数学见 .cpp 顶部。
// 无状态：不吃图、不缓存任何句柄，每轮只读上游标量 + 问一次 RunContext::pCalib
class PixelToPhysicalTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("PixelToPhysical"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("像素转物理"); }
    // 20260913 ZJH 类别取「测量」：它产出的是一个带单位的读数、带上下限判定，与卡尺/找圆同类。
    // 归「输出」不合适——输出类是把结果送出去（PLC、存图），本节点是自己出一个测量值
    QString category() const override { return QStringLiteral("测量"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return PixelToPhysicalParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    PixelToPhysicalParams m_params;
};

}   // namespace quartz::tools
