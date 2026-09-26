#pragma once
#include "DeblurParams.h"
#include "ITool.h"
#include <QString>
#include <HalconCpp.h>
namespace quartz::tools {

// 20260923 ZJH **单图去模糊**（用户 09-23 点名）。原理、三种方式的分工、以及
// 「为什么它救不了高低差造成的模糊」全部写在 DeblurParams.h 的头注里，不在这里重复。
//
// 产出一张图 `image` 进结果表，下游把自己的「输入图键」指过来接着用——
// 与二值化/预处理同一个形态：主产物是图，处在链条前端。
//
// 无状态：每轮只按参数算一次，不缓存任何东西
class DeblurTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Deblur"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("去模糊"); }
    QString category() const override { return QStringLiteral("采集"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return DeblurParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    DeblurParams m_params;
};

}   // namespace quartz::tools
