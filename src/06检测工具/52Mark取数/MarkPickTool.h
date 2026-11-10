#pragma once
#include "ITool.h"
#include "MarkPickParams.h"
namespace quartz::tools {
// 20261109 ZJH 对位 Mark 取数（设计 docs/superpowers/specs/2026-11-09-quartz-mark-tool-chain-design.md §3）：位置工位里 Mark 后面挂一串工具，
// 由它「选数据」——点取哪个工具的哪个点、角度取哪个工具的哪个角度（或两点连线），统一换成对位口径再出：
// x = 列、y = 行、angle = 度，屏幕顺时针为正（θ = −φ_HALCON）。对位端口看到位置工位里有它就读它（没有照旧读 Mark）。
// 同 VisionMaster 对位模块的输入订阅（按点 / 按坐标、角度单独订阅或两点连线）。不吃图、不碰 HALCON
class MarkPickTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("MarkPick"); }    // 20261109 ZJH 类型名，登记工厂与方案里都认它
    QString typeName() const override { return staticTypeName(); }           // 20261109 ZJH 实例的类型名，与静态版相同
    QString displayName() const override { return QStringLiteral("Mark 取数"); }   // 20261109 ZJH 界面上显示的名字
    QString category() const override { return QStringLiteral("定位"); }       // 20261109 ZJH 分类串，左栏分组另由工具目录决定
    const QVector<abi::ParamSpec>& paramSpecs() const override { return MarkPickParams::specs(); }   // 20261109 ZJH 参数规格表
    QVector<abi::FieldDesc> outputFields() const override;                     // 20261109 ZJH 声明输出：x / y / 行列 / 角度 / 找到 / 通过 / 叠加
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }   // 20261109 ZJH 校验并写进成员
    abi::ToolStatus run(abi::ToolContext& ctx) override;                       // 20261109 ZJH 每帧执行：按引用取点与角度
    void save(QJsonObject& o) const override { m_params.toJson(o); }           // 20261109 ZJH 参数存进 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }         // 20261109 ZJH 从 JSON 恢复参数
private:
    MarkPickParams m_params;  // 20261109 ZJH 本节点的参数
};
}
