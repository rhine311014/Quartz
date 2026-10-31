#pragma once
#include "ITool.h"
#include "PixelToPhysicalParams.h"

namespace quartz::tools {

// 20260913 ZJH M5-T3 像素转物理（A-19）。把上游的像素读数按工位标定换算成 µm / mm，并按物理单位判上下限。
// 参数与五种换算形状的取舍见 PixelToPhysicalParams.h 的头注；精确档与近似档的数学见 .cpp 顶部。
// 无状态：不吃图、不缓存任何句柄，每轮只读上游标量 + 问一次 RunContext::pCalib
class PixelToPhysicalTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("PixelToPhysical"); }  // 20261031 ZJH 类型名：配方与注册表按它认，不能改
    QString typeName() const override { return staticTypeName(); }                 // 20261031 ZJH 本实例的类型名，同上
    QString displayName() const override { return QStringLiteral("像素转物理"); }       // 20261031 ZJH 界面显示名
    // 20260913 ZJH 类别取「测量」：它产出的是一个带单位的读数、带上下限判定，与卡尺/找圆同类。
    // 归「输出」不合适——输出类是把结果送出去（PLC、存图），本节点是自己出一个测量值
    QString category() const override { return QStringLiteral("测量"); }
    // 20261031 ZJH 参数规格表：界面按它渲染属性表
    const QVector<abi::ParamSpec>& paramSpecs() const override { return PixelToPhysicalParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;  // 20261031 ZJH 声明本节点写进结果表的输出字段
    // 20261031 ZJH 应用一组参数：校验通过才算接受，被拒时原因写进 pErr
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;    // 20261031 ZJH 跑一帧：读上游像素读数、按工位标定换算、判上下限
    void save(QJsonObject& o) const override { m_params.toJson(o); }  // 20261031 ZJH 参数存进配方 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }  // 20261031 ZJH 从配方 JSON 读回参数
private:
    PixelToPhysicalParams m_params;  // 20261031 ZJH 当前生效的参数（本节点唯一的状态）
};

}   // namespace quartz::tools
