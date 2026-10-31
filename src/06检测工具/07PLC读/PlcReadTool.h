#pragma once
// 20260913 ZJH M4-P5 Task15：PLC 读算子。把 PLC 寄存器读成结果字段，供下游判定与显示用。
// 不读图——通信类算子对帧没有依赖，工位没有相机也能跑
#include "ITool.h"
#include "PlcReadParams.h"
namespace quartz::tools {
// 20261031 ZJH PLC 读算子：按参数从通道读一段寄存器，解成数写进结果表
class PlcReadTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("PlcRead"); }  // 20261031 ZJH 类型名：配方与注册表按它认，不能改
    QString typeName() const override { return staticTypeName(); }         // 20261031 ZJH 本实例的类型名，同上
    QString displayName() const override { return QStringLiteral("PLC读"); }  // 20261031 ZJH 界面显示名
    QString category() const override { return QStringLiteral("通信"); }       // 20261031 ZJH 分类串（界面左栏分组另按工具目录定）
    // 20261031 ZJH 参数规格表：界面按它渲染属性表
    const QVector<abi::ParamSpec>& paramSpecs() const override { return PlcReadParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;                   // 20261031 ZJH 声明本节点写进结果表的输出字段
    // 20261031 ZJH 应用一组参数：宿主已按规格校验过，这里只取值，恒返回真
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;                     // 20261031 ZJH 跑一帧：读寄存器、解码、写结果表
    void save(QJsonObject& o) const override { m_params.toJson(o); }         // 20261031 ZJH 参数存进配方 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }       // 20261031 ZJH 从配方 JSON 读回参数
private:
    PlcReadParams m_params;  // 20261031 ZJH 当前生效的参数
};
}
