#pragma once
#include "FitLineParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260905 ZJH 拟合直线（T1 设计 §5.3）：metrology 直线量测，模型缓存写法与找圆逐字一致（按图幅重建、每轮清空对象）
class FitLineTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("FitLine"); }  // 20261031 ZJH 类型名，登记工厂与配方里都认它
    QString typeName() const override { return staticTypeName(); }         // 20261031 ZJH 实例的类型名，与静态版相同
    QString displayName() const override { return QStringLiteral("拟合直线"); }  // 20261031 ZJH 界面上显示的名字
    QString category() const override { return QStringLiteral("测量"); }       // 20261031 ZJH 分类串，左栏分组另由工具目录决定
    const QVector<abi::ParamSpec>& paramSpecs() const override { return FitLineParams::specs(); }  // 20261031 ZJH 参数规格表，属性面板按它渲染
    QVector<abi::FieldDesc> outputFields() const override;                   // 20261031 ZJH 声明输出字段：端点、角度、长度、直线度、残差与幅值曲线
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }  // 20261031 ZJH 校验参数并写进成员，校验不过返回假
    abi::ToolStatus run(abi::ToolContext& ctx) override;                     // 20261031 ZJH 每帧执行：沿线量边、拟合直线并判角度与直线度
    void save(QJsonObject& o) const override { m_params.toJson(o); }         // 20261031 ZJH 参数存进配方 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }       // 20261031 ZJH 从配方 JSON 恢复参数
private:
    FitLineParams                 m_params;  // 20261031 ZJH 本节点的参数
    HalconCpp::HMetrologyModel    m_model;   // 20261031 ZJH 缓存的 metrology 模型，图幅变了才重建
    bool                          m_bModelReady = false;  // 20261031 ZJH 模型是否已建好可用
    Hlong                         m_nModelWidth = 0, m_nModelHeight = 0;  // 20261031 ZJH 建模时的图幅，用来判断要不要重建
};
}
