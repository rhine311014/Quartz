#pragma once
#include "ScratchLinesParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260916 ZJH M6e P2 划痕：lines_gauss 提亚像素脊线 → 按长度筛 → 条数/最长/总长/最宽四条判定。设计理由见 Params.h 头注
class ScratchLinesTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("ScratchLines"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("划痕"); }
    QString category() const override { return QStringLiteral("检测"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ScratchLinesParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    ScratchLinesParams m_params;
};
}   // namespace quartz::tools
