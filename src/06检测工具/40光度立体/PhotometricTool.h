#pragma once
#include "ITool.h"
#include "PhotometricParams.h"
#include <QString>
#include <HalconCpp.h>
namespace quartz::tools {

// 20260923 ZJH **光度立体**（用户 09-22 点名：「现场有高低差，这个算法可以在视野内让成像完全一致进行检测」）。
// 原理、现场接法、HALCON 的硬约束与光向角口径全部写在 PhotometricParams.h 的头注里，不在这里重复。
//
// 产出三张图进结果表，下游把自己的「输入图键」指过来接着用：
//   · `albedo`  反照率——**用户要的那一张**：高低差造成的明暗被抹平，只剩材质本身的反射率；
//   · `height`  高度场——看形貌（压痕、凸点、字符凹凸）；
//   · `nrow`/`ncol` 法线的行/列分量——要自己做角度判定时用。
// 另外把"到底用了几张图"作为读数输出，现场一眼能看出有没有哪个光源没接上。
//
// 无状态：每轮只按参数算一次，不缓存任何东西（与二值化同一口径）
class PhotometricTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("PhotometricStereo"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("光度立体"); }
    // 20260923 ZJH 归「采集」：主产物是**图**、处在链条前端，下游才是定位与测量。
    // 与二值化/预处理/几何校正同一档，理由逐字相同
    QString category() const override { return QStringLiteral("采集"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return PhotometricParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    PhotometricParams m_params;
};

}   // namespace quartz::tools
