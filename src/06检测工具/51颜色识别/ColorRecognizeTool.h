// 20261021 ZJH Q16c-P1（设计 R1，取舍 C-a / C-b / C-c）：颜色识别——按教过的颜色类（YUV 的 U / V 两维高斯）判框里每一格的颜色（MERLIC Recognize Color）
#pragma once
#include "ITool.h"
#include "ColorRecognizeParams.h"

namespace quartz::tools {

// 20261021 ZJH 无状态：模型就在参数里（classes），applyParams 与 run 由引擎串行调用（同其它算子）
class ColorRecognizeTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("ColorRecognize"); }  // 20261031 ZJH 类型名：注册表与配方存盘都按它认
    QString typeName() const override { return staticTypeName(); }                // 20261031 ZJH 实例上取类型名，与静态的同值
    QString displayName() const override { return QStringLiteral("颜色识别"); }       // 20261031 ZJH 界面上显示的名字
    QString category() const override { return QStringLiteral("检测"); }            // 20261031 ZJH 分类串，左栏分组由工具目录另定
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ColorRecognizeParams::specs(); }  // 20261031 ZJH 参数规格表，界面按它生成编辑控件
    QVector<abi::FieldDesc> outputFields() const override;                        // 20261031 ZJH 声明输出字段
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }  // 20261031 ZJH 装参数：校验后写进成员（含颜色类）
    abi::ToolStatus run(abi::ToolContext& ctx) override;  // 20261031 ZJH 每帧运行：逐格判颜色并比期望
    void save(QJsonObject& o) const override { m_params.toJson(o); }              // 20261031 ZJH 存盘：参数写成 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }            // 20261031 ZJH 读盘：从 JSON 恢复参数
private:
    ColorRecognizeParams m_params;  // 20261031 ZJH 本节点当前生效的参数（颜色模型也在里面）
};

}
