#pragma once
#include "ContourDefectParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260913 ZJH M6c 轮廓缺陷（A-17）。提亚像素轮廓 → 稳健拟合理想几何 → 有符号残差 → 连续超差并成段。
// 无状态：不像找圆那样缓存 metrology 模型——本节点每轮都要重新提边，没有可复用的句柄
class ContourDefectTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("ContourDefect"); }  // 20261031 ZJH 注册表里的类型名，配方按它找回本算子
    QString typeName() const override { return staticTypeName(); }               // 20261031 ZJH 实例的类型名，与静态名一致
    QString displayName() const override { return QStringLiteral("轮廓缺陷"); }      // 20261031 ZJH 界面上显示的中文名
    QString category() const override { return QStringLiteral("检测"); }           // 20261031 ZJH 算子分类：检测
    // 20261031 ZJH 参数声明表（静态），不跑也能问
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ContourDefectParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;                       // 20261031 ZJH 输出字段声明，实现在 .cpp 里
    // 20261031 ZJH 宿主改参数时调：校验后写进成员，失败原因写回「pErr」
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;  // 20261031 ZJH 每帧执行一次，绝不抛异常
    void save(QJsonObject& o) const override { m_params.toJson(o); }             // 20261031 ZJH 存盘：把当前参数写进配方 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }           // 20261031 ZJH 读盘：从配方 JSON 恢复参数
private:
    ContourDefectParams m_params;  // 20261031 ZJH 当前生效的参数
};
}
