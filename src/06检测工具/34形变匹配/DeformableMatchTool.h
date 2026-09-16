#pragma once
#include "DeformableMatchParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260916 ZJH M6e P5 形变匹配（书 11.4.5–11.4.7）。三种模式、两种 HALCON 句柄（形变模型 / 描述符模型），设计理由见 Params.h 头注。
// 训练/资产链路与 NCC 同一套：递增计数器 + <stem>.dfm|.dsm + <stem>.model.json（模式与参考点快照）+ 先写 .tmp 再改名；
// 第一次 applyParams 不算点击、建模输入改了旧模型作废（有参考图当场重训、没有就 ConfigError）
class DeformableMatchTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("DeformableMatch"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("形变匹配"); }
    QString category() const override { return QStringLiteral("定位"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return DeformableMatchParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    bool train(QString* pErr);
    bool saveAssets(QString* pErr) const;
    bool loadAssets(QString* pErr);
    QString assetStem() const;
    QString modelExt() const;   // .dfm / .dsm 按模式定
    bool isDescriptor() const { return m_params.mode() == QLatin1String("descriptor"); }
    DeformableMatchParams        m_params;
    HalconCpp::HDeformableModel  m_defModel;     // local / planar
    HalconCpp::HDescriptorModel  m_descModel;    // descriptor
    bool                         m_bHasModel = false;
    bool                         m_bParamsEverSet = false;
    QString                      m_strModelMode;                       // 当前这份模型是按哪种模式训的
    double                       m_dRefRow = 0.0, m_dRefCol = 0.0;     // 训练时模型区域中心的快照 = 模型原点在参考图上的位置
    double                       m_dRefLen1 = 0.0, m_dRefLen2 = 0.0;   // 模型区域半宽/半高：透视四角、叠加框用
    QString                      m_strNoModelReason;
};
}   // namespace quartz::tools
