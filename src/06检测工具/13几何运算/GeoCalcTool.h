#pragma once
#include "GeoCalcParams.h"
#include "ITool.h"
namespace quartz::tools {
// 20260905 ZJH 几何运算（T1 设计 §6）：不吃图、不碰 HALCON，只读上游 ResultTable 的几何输出做纯数学计算。
// 头文件不需要 #include <HalconCpp.h>：本类既不持有 Halcon 对象成员，也不在接口里出现 Halcon 类型
// （ITool.h -> ToolContext.h -> RunContext.h 链上已经带进来了，编译不受影响）
class GeoCalcTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("GeoCalc"); }  // 20261031 ZJH 类型名，登记工厂与配方里都认它
    QString typeName() const override { return staticTypeName(); }         // 20261031 ZJH 实例的类型名，与静态版相同
    QString displayName() const override { return QStringLiteral("几何运算"); }  // 20261031 ZJH 界面上显示的名字
    QString category() const override { return QStringLiteral("测量"); }       // 20261031 ZJH 分类串，左栏分组另由工具目录决定
    const QVector<abi::ParamSpec>& paramSpecs() const override { return GeoCalcParams::specs(); }  // 20261031 ZJH 参数规格表，属性面板按它渲染
    QVector<abi::FieldDesc> outputFields() const override;                   // 20261031 ZJH 声明输出字段：度量值、结果点、构造线与判定
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }  // 20261031 ZJH 校验参数并写进成员，校验不过返回假
    abi::ToolStatus run(abi::ToolContext& ctx) override;                     // 20261031 ZJH 每帧执行：读两个上游元素，按度量种类计算并判定
    void save(QJsonObject& o) const override { m_params.toJson(o); }         // 20261031 ZJH 参数存进配方 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }       // 20261031 ZJH 从配方 JSON 恢复参数
private:
    GeoCalcParams m_params;  // 20261031 ZJH 本节点的参数
};
}
