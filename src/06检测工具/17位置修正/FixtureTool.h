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
    static QString staticTypeName() { return QStringLiteral("Fixture"); }  // 20261031 ZJH 类型名（注册表与方案文件里的键），静态版给登记用
    QString typeName() const override { return staticTypeName(); }         // 20261031 ZJH 类型名，与静态版相同
    QString displayName() const override { return QStringLiteral("位置修正"); }  // 20261031 ZJH 界面上显示的名字
    // 20260913 ZJH 类别取「定位」：与形状匹配、拟合直线同类——它们的共同点是**产出位置信息供别人用**，
    // 而不是自己出一个测量读数
    QString category() const override { return QStringLiteral("定位"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return FixtureParams::specs(); }  // 20261031 ZJH 参数规格表（界面按它渲染属性）
    QVector<abi::FieldDesc> outputFields() const override;  // 20261031 ZJH 声明本节点输出的结果字段
    // 20261031 ZJH 装参数：交给参数类校验，拒绝时一个字都不改
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;    // 20261031 ZJH 跑一帧：读上游位姿、建基准、判偏移与旋转
    void save(QJsonObject& o) const override { m_params.toJson(o); }  // 20261031 ZJH 参数存进方案文件
    void load(const QJsonObject& o) override { m_params.fromJson(o); }  // 20261031 ZJH 从方案文件读回参数
private:
    FixtureParams m_params;  // 20261031 ZJH 当前生效的参数
};

}   // namespace quartz::tools
