#pragma once
#include "DeformableMatchParams.h"
#include "ITool.h"
#include "Overlay.h"   // 20260928 ZJH ⑤b P5b：runCavities 收已画好的叠加
#include <QPointF>     // 20260928 ZJH ⑤b P5b：穴位位置
#include <QVariantList>
#include <QVector>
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
    // 20260928 ZJH ⑤b P5b（R9）：示教了穴位时的输出——穴位跟输入基准走、归位、按穴对齐、有料穴数 / 穴位外两项、穴位叠加。
    // rows … bases = run 按找到的顺序收好的逐个值（一个都没找到时为空）；htHom = 透视 / 描述符档每个 9 个数；ov = 已画好的搜索框与轮廓 / 四角框
    abi::ToolStatus runCavities(abi::ToolContext& ctx, abi::ResultTable& table, const QVector<QPointF>& vecCavRef,
                                const QVariantList& rows, const QVariantList& cols, const QVariantList& angles, const QVariantList& scores,
                                const QVariantList& bases, const HalconCpp::HTuple& htHom, bool bLocal, QVector<abi::OverlayItem> ov) const;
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
    double                       m_dRefRow = 0.0, m_dRefCol = 0.0;     // 20261029 ZJH 模型原点在参考图上的位置（发 base 用）：训练域重心的快照；老元数据没有重心时是框中点
    double                       m_dRoiMidRow = 0.0, m_dRoiMidCol = 0.0;   // 20261029 ZJH 模型框端点中点：.model.json 的 refRow/refCol（模板窗格画框用）
    double                       m_dRefLen1 = 0.0, m_dRefLen2 = 0.0;   // 模型区域半宽/半高：透视四角、叠加框用
    QString                      m_strNoModelReason;
};
}   // namespace quartz::tools
