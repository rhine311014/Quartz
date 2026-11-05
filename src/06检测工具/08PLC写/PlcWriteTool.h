#pragma once
// 20260913 ZJH M4-P5 Task16：PLC 写算子。按输出分配表把结果字段打包写进 PLC 寄存器。
// 这是「视觉算出来的数进 PLC」那条链的终点
#include "ITool.h"
#include "PlcWriteParams.h"
namespace quartz::tools {
// 20261031 ZJH PLC 写节点：按输出分配表取结果字段，全部打包好后一次写进 PLC 寄存器
class PlcWriteTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("PlcWrite"); }  // 20261031 ZJH 类型名，登记工厂与配方里都认它
    QString typeName() const override { return staticTypeName(); }          // 20261031 ZJH 实例的类型名，与静态版相同
    QString displayName() const override { return QStringLiteral("PLC写"); }  // 20261031 ZJH 界面上显示的名字
    QString category() const override { return QStringLiteral("通信"); }       // 20261031 ZJH 分类串，左栏分组另由工具目录决定
    const QVector<abi::ParamSpec>& paramSpecs() const override { return PlcWriteParams::specs(); }  // 20261031 ZJH 参数规格表，属性面板按它渲染
    QVector<abi::FieldDesc> outputFields() const override;                   // 20261031 ZJH 声明输出字段：写入字数
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }  // 20261031 ZJH 宿主已按规格钳好参数，这里只取值写进成员
    abi::ToolStatus run(abi::ToolContext& ctx) override;                     // 20261031 ZJH 每帧执行：解析分配表、编码、写 PLC
    void save(QJsonObject& o) const override { m_params.toJson(o); }         // 20261031 ZJH 参数存进配方 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }       // 20261031 ZJH 从配方 JSON 恢复参数
private:
    PlcWriteParams m_params;  // 20261031 ZJH 本节点的参数
};
}
