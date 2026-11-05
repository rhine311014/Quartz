#pragma once
#include "ImageTransformParams.h"
#include "ITool.h"
#include <QString>
#include <HalconCpp.h>
namespace quartz::tools {

// 20260918 ZJH P3 图像变换（用户 09-18 对照参考软件 XXVision 的 ImageTransform）：旋转 / 镜像 /
// 缩放 / 四点透视。与 22几何校正 的分工见 ImageTransformParams.h 头注——一句话：
// 这里是**装机时定死**的几何，那里是**跟着零件走**的几何。无状态，每轮按参数算一次
class ImageTransformTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("ImageTransform"); }  // 20261031 ZJH 类型名：注册表与配方都按它认这个算子
    QString typeName() const override { return staticTypeName(); }                // 20261031 ZJH 实例上问类型名，与静态的同一个
    QString displayName() const override { return QStringLiteral("图像变换"); }       // 20261031 ZJH 界面上显示的中文名
    QString category() const override { return QStringLiteral("采集"); }   // 主产物是一张图，同预处理/几何校正
    // 20261031 ZJH 参数规格表（键、类型、范围、缺省），静态声明，不跑也能问
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ImageTransformParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;               // 20261031 ZJH 本算子写进结果表的输出字段声明
    // 20261031 ZJH 收下宿主校验过的参数：直接交给参数类校验并写进成员
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;                 // 20261031 ZJH 每帧变换一次并写结果，不抛异常
    void save(QJsonObject& o) const override { m_params.toJson(o); }     // 20261031 ZJH 把当前参数写进 JSON 对象
    void load(const QJsonObject& o) override { m_params.fromJson(o); }   // 20261031 ZJH 从 JSON 对象读回参数
private:
    ImageTransformParams m_params;  // 20261031 ZJH 当前生效的参数（本算子唯一的状态）
};

}   // namespace quartz::tools
