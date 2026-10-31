#pragma once
#include "FindCircleParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260903 ZJH 找圆（S1 设计 §3.4）：metrology 模型缓存在算子里（图幅变了才重建），每轮清掉对象、按基准系变换后的圆心重新加一个
class FindCircleTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("FindCircle"); }  // 20261031 ZJH 类型名：配方与注册表按它认，不能改
    QString typeName() const override { return staticTypeName(); }            // 20261031 ZJH 本实例的类型名，同上
    QString displayName() const override { return QStringLiteral("找圆"); }     // 20261031 ZJH 界面显示名
    QString category() const override { return QStringLiteral("测量"); }        // 20261031 ZJH 分类串（界面左栏分组另按工具目录定）
    // 20261031 ZJH 参数规格表：界面按它渲染属性表
    const QVector<abi::ParamSpec>& paramSpecs() const override { return FindCircleParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;                    // 20261031 ZJH 声明本节点写进结果表的输出字段
    // 20261031 ZJH 应用一组参数：校验通过才写进成员，被拒时原因写进 pErr、成员不变
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;                      // 20261031 ZJH 跑一帧：拟合圆、判直径与圆度、写结果表与叠加
    void save(QJsonObject& o) const override { m_params.toJson(o); }          // 20261031 ZJH 参数存进配方 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }        // 20261031 ZJH 从配方 JSON 读回参数
private:
    FindCircleParams              m_params;  // 20261031 ZJH 当前生效的参数
    HalconCpp::HMetrologyModel    m_model;   // 20261031 ZJH 缓存的 metrology 模型句柄
    bool                          m_bModelReady = false;  // 20261031 ZJH 模型是否已建好、可以复用
    Hlong                         m_nModelWidth = 0, m_nModelHeight = 0;  // 20261031 ZJH 建模型时的图幅，图幅变了就重建
};
}
