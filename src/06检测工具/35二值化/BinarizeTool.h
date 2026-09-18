#pragma once
#include "BinarizeParams.h"
#include "ITool.h"
#include <QString>
#include <HalconCpp.h>
namespace quartz::tools {

// 20260918 ZJH P3 二值化（用户 09-18 对照参考软件 XXVision 的 BinaryThreshold + AdaptiveThreshold）。
// 产出一张二值图（前景 255、背景 0）放进结果表，下游把 imageFrom 指过来接着用；
// 顺带把前景面积与占比作为读数输出。四种阈值方式与分工见 BinarizeParams.h 头注。
// 无状态：每轮只按参数算一次，不缓存任何东西
class BinarizeTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Binarize"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("二值化"); }
    // 20260918 ZJH 与预处理/几何校正同归「采集」：主产物是一张图，处在链条前端，不是测量读数
    QString category() const override { return QStringLiteral("采集"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return BinarizeParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    BinarizeParams m_params;
};

}   // namespace quartz::tools
