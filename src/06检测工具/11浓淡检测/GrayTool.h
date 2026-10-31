#pragma once
#include "GrayParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260905 ZJH 浓淡检测（T1 设计 §5.1）：ROI 内灰度统计，五个统计量全出，statistic 选中的那个同时写进 value
class GrayTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Gray"); }  // 20261031 ZJH 类型名，登记工厂与配方里都认它
    QString typeName() const override { return staticTypeName(); }      // 20261031 ZJH 实例的类型名，与静态版相同
    QString displayName() const override { return QStringLiteral("浓淡检测"); }  // 20261031 ZJH 界面上显示的名字
    QString category() const override { return QStringLiteral("检测"); }       // 20261031 ZJH 分类串，左栏分组另由工具目录决定
    const QVector<abi::ParamSpec>& paramSpecs() const override { return GrayParams::specs(); }  // 20261031 ZJH 参数规格表，属性面板按它渲染
    QVector<abi::FieldDesc> outputFields() const override;                   // 20261031 ZJH 声明输出字段：五个统计量、value、熵、直方图与判定
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }  // 20261031 ZJH 校验参数并写进成员，校验不过返回假
    abi::ToolStatus run(abi::ToolContext& ctx) override;                     // 20261031 ZJH 每帧执行：ROI 内统计灰度并判 value
    void save(QJsonObject& o) const override { m_params.toJson(o); }         // 20261031 ZJH 参数存进配方 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }       // 20261031 ZJH 从配方 JSON 恢复参数
private:
    GrayParams m_params;  // 20261031 ZJH 本节点的参数
};
}
