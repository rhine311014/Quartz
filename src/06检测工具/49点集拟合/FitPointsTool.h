// 20261021 ZJH 由 scripts/new_tool.ps1 从 00模板 生成（点集拟合 / FitPoints）：算法写进 FitPointsTool::run()，参数写进 FitPointsParams
#pragma once
#include "ITool.h"
#include "FitPointsParams.h"

namespace quartz::tools {

// 20260903 ZJH 空算子模板：不做任何视觉处理，只演示算子的全部义务——静态参数、自描述输出、
// HALCON 调用包 try/catch、绝不抛异常、load(save()) 恒等。S1 的算子复制这三对文件改名即可
class FitPointsTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("FitPoints"); }  // 20261031 ZJH 类型名：注册表与配方存盘都按它认
    QString typeName() const override { return staticTypeName(); }           // 20261031 ZJH 实例上取类型名，与静态的同值
    QString displayName() const override { return QStringLiteral("点集拟合"); }  // 20261031 ZJH 界面上显示的名字
    QString category() const override { return QStringLiteral("测量"); }       // 20261031 ZJH 分类串，左栏分组由工具目录另定
    const QVector<abi::ParamSpec>& paramSpecs() const override { return FitPointsParams::specs(); }  // 20261031 ZJH 参数规格表，界面按它生成编辑控件
    QVector<abi::FieldDesc> outputFields() const override;                   // 20261031 ZJH 声明输出字段
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;   // 20261031 ZJH 装参数：校验钳位后写进成员
    abi::ToolStatus run(abi::ToolContext& ctx) override;                     // 20261031 ZJH 每帧运行：读上游点列表，拟合并判定
    void save(QJsonObject& o) const override { m_params.toJson(o); }         // 20261031 ZJH 存盘：参数写成 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }       // 20261031 ZJH 读盘：从 JSON 恢复参数
private:
    FitPointsParams m_params;  // 20261031 ZJH 本节点当前生效的参数
};

}
