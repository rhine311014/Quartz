#pragma once
#include "CaliperArrayParams.h"
#include "CaliperPath.h"   // 20260930 ZJH P8a：路径几何与句柄缓存搬进公共头，与趋势边缘共用
#include "ITool.h"
#include <QString>
#include <HalconCpp.h>
#include <vector>
namespace quartz::tools {

// 20260913 ZJH M6b 卡尺阵列（A-15）。沿一条线或一段圆弧均匀布 N 个卡尺，每个垂直于路径量一次，
// 再把 N 个读数做统计。与单卡尺的分工见 CaliperArrayParams.h 的头注。
class CaliperArrayTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("CaliperArray"); }  // 20261031 ZJH 类型名：方案文件与插件登记都按它认这个算子
    QString typeName() const override { return staticTypeName(); }              // 20261031 ZJH 接口要的类型名，与静态版同一个串
    QString displayName() const override { return QStringLiteral("卡尺阵列"); }     // 20261031 ZJH 界面上显示的中文名
    QString category() const override { return QStringLiteral("测量"); }          // 20261031 ZJH 算子分类：测量
    // 20261031 ZJH 参数规格表（静态声明，不跑也能问），属性面板按它渲染
    const QVector<abi::ParamSpec>& paramSpecs() const override { return CaliperArrayParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;                      // 20261031 ZJH 声明的输出字段：逐点读数、统计量等
    // 20261031 ZJH 收参数：交给参数类校验并写进成员，失败时 pErr 带原因、成员不动
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;                        // 20261031 ZJH 跑一轮：布卡尺、逐个量、统计并判定，绝不抛异常
    void save(QJsonObject& o) const override { m_params.toJson(o); }            // 20261031 ZJH 存盘：参数写进方案 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }          // 20261031 ZJH 读盘：从方案 JSON 恢复参数
private:
    CaliperArrayParams m_params;  // 20261031 ZJH 本节点的全部参数
    // 20260913 ZJH 量测句柄缓存（动机、缓存键两半、线程性见 00公共/CaliperPath.h 的 CaliperMeasureCache；20260930 ZJH P8a 搬过去与趋势边缘共用）
    CaliperMeasureCache m_cache;
};

}   // namespace quartz::tools
