#pragma once
#include "GeoCalcParams.h"
#include "ITool.h"
namespace quartz::tools {
// 20260905 ZJH 几何运算（T1 设计 §6）：不吃图、不碰 HALCON，只读上游 ResultTable 的几何输出做纯数学计算。
// 头文件不需要 #include <HalconCpp.h>：本类既不持有 Halcon 对象成员，也不在接口里出现 Halcon 类型
// （ITool.h -> ToolContext.h -> RunContext.h 链上已经带进来了，编译不受影响）
class GeoCalcTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("GeoCalc"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("几何运算"); }
    QString category() const override { return QStringLiteral("测量"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return GeoCalcParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    GeoCalcParams m_params;
};
}
