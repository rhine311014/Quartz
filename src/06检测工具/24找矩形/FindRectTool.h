#pragma once
#include "FindRectParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260913 ZJH M6b 找矩形（A-11）。metrology 骨架与找圆/找椭圆逐句同构，
// 换成 add_metrology_object_rectangle2_measure
class FindRectTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("FindRect"); }  // 20261031 ZJH 类型名：方案文件与插件登记都按它认这个算子
    QString typeName() const override { return staticTypeName(); }          // 20261031 ZJH 接口要的类型名，与静态版同一个串
    QString displayName() const override { return QStringLiteral("找矩形"); }  // 20261031 ZJH 界面上显示的中文名
    QString category() const override { return QStringLiteral("测量"); }      // 20261031 ZJH 算子分类：测量
    // 20261031 ZJH 参数规格表（静态声明，不跑也能问），属性面板按它渲染
    const QVector<abi::ParamSpec>& paramSpecs() const override { return FindRectParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;                  // 20261031 ZJH 声明的输出字段：中心、角度、两条边长等
    // 20261031 ZJH 收参数：交给参数类校验并写进成员，失败时 pErr 带原因、成员不动
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;                    // 20261031 ZJH 跑一轮：量矩形并判定，绝不抛异常
    void save(QJsonObject& o) const override { m_params.toJson(o); }        // 20261031 ZJH 存盘：参数写进方案 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }      // 20261031 ZJH 读盘：从方案 JSON 恢复参数
private:
    FindRectParams             m_params;  // 20261031 ZJH 本节点的全部参数
    HalconCpp::HMetrologyModel m_model;   // 20261031 ZJH 缓存的测量模型，图幅不变就一直复用
    bool                       m_bModelReady = false;  // 20261031 ZJH 模型已建好（HALCON 出异常后置假，下一轮重建）
    Hlong                      m_nModelWidth = 0, m_nModelHeight = 0;  // 20261031 ZJH 模型建时的图幅，变了就重建
};
}
