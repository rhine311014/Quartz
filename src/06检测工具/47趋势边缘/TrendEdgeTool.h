#pragma once
#include "ITool.h"
#include "TrendEdgeParams.h"

namespace quartz::tools {

// 20260930 ZJH P8a 趋势边缘（A-16，设计 docs/superpowers/specs/2026-09-30-quartz-p8-m6e-design.md）：沿一条线或一段圆弧逐点找边，
// 看边位置的走势——哪一段偏离基准（缺口 / 毛刺 / 崩边）、哪里突然跳了。与卡尺阵列的分工：卡尺阵列 = 各处尺寸匀不匀，本节点 = 一条边哪里坏了（裁定 P8-a）；
// 两者的路径几何与量测共用 00公共/CaliperPath.h，走势分析在 00公共/TrendAnalysis.h
class TrendEdgeTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("TrendEdge"); }  // 20261031 ZJH 类型名：注册表与配方存盘都按它认
    QString typeName() const override { return staticTypeName(); }           // 20261031 ZJH 实例上取类型名，与静态的同值
    QString displayName() const override { return QStringLiteral("趋势边缘"); }  // 20261031 ZJH 界面上显示的名字
    QString category() const override { return QStringLiteral("检测"); }       // 20261031 ZJH 分类串，左栏分组由工具目录另定
    const QVector<abi::ParamSpec>& paramSpecs() const override { return TrendEdgeParams::specs(); }  // 20261031 ZJH 参数规格表，界面按它生成编辑控件
    QVector<abi::FieldDesc> outputFields() const override;                   // 20261031 ZJH 声明输出字段
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }  // 20261031 ZJH 装参数：校验钳位后写进成员
    abi::ToolStatus run(abi::ToolContext& ctx) override;                     // 20261031 ZJH 每帧运行：逐点找边、分析走势并判定
    void save(QJsonObject& o) const override { m_params.toJson(o); }         // 20261031 ZJH 存盘：参数写成 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }       // 20261031 ZJH 读盘：从 JSON 恢复参数
private:
    TrendEdgeParams     m_params;   // 参数
    CaliperMeasureCache m_cache;    // 量测句柄缓存（动机见 CaliperPath.h）
};

}   // namespace quartz::tools
