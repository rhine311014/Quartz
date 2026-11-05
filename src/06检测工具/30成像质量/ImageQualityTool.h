#pragma once
#include "ImageQualityParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260913 ZJH 成像质量闸门（A-46）。ROI 内量四个读数并各自判一条：
// 削顶占比 / 压黑占比 / 清晰度（对亮度归一）/ 对比度。
//
// **它只判不改图**。改图是 21预处理 的事，而且削顶的像素回不来——让闸门顺手「修一修」
// 只会把真问题（曝光过头）盖住，下游还以为自己量的是真数据。
//
// 放在流程最前面（图像源之后、定位之前）：一帧废图上做的定位与测量全都没有意义，
// 越早拦住，现场越容易把原因对上号。
class ImageQualityTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("ImageQuality"); }  // 20261031 ZJH 注册表里的类型名，配方按它找回本算子
    QString typeName() const override { return staticTypeName(); }              // 20261031 ZJH 实例的类型名，与静态名一致
    QString displayName() const override { return QStringLiteral("成像质量"); }     // 20261031 ZJH 界面上显示的中文名
    QString category() const override { return QStringLiteral("检测"); }          // 20261031 ZJH 算子分类：检测
    // 20261031 ZJH 参数声明表（静态），不跑也能问
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ImageQualityParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;                      // 20261031 ZJH 输出字段声明
    // 20261031 ZJH 宿主改参数时调：校验后写进成员，失败原因写回「pErr」
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;                        // 20261031 ZJH 每帧执行：量四个读数并各判一条，绝不抛异常
    void save(QJsonObject& o) const override { m_params.toJson(o); }            // 20261031 ZJH 存盘：把当前参数写进配方 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }          // 20261031 ZJH 读盘：从配方 JSON 恢复参数
private:
    ImageQualityParams m_params;  // 20261031 ZJH 当前生效的参数
};
}   // namespace quartz::tools
