#pragma once
#include "NccMatchParams.h"
#include "ITool.h"
#include <QPointF>   // 20260928 ZJH ⑤b P5b：穴位位置
#include <QVector>
#include <HalconCpp.h>
namespace quartz::tools {
// 20260916 ZJH M6e P4 灰度相关匹配（书 11.1.2 / 11.4.2，缺口存档 A-07）。设计理由见 Params.h 头注。
// 与形状匹配同一条契约：run() 发布 base = 参考图坐标 → 当前图坐标的刚体变换（VectorAngleToRigid），
// 参考点是**建这份模型时**训练域重心的快照（m_dRefRow/Col；20261029 起，老 .model.json 没有 cogRow/cogCol 时是框中点），
// 随模型同生同死——参数随时可能被改成另一个区域，模型还是老的，现算就是「旧模型 + 新原点」的静默平移
class NccMatchTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("NccMatch"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("灰度匹配"); }
    QString category() const override { return QStringLiteral("定位"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return NccMatchParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    // 20260928 ZJH ⑤b P5b（R9）：示教了穴位时的输出——穴位跟输入基准走、找到的个归位、列表按穴对齐、有料穴数 / 穴位外两项、穴位叠加。
    // run 找完之后转进来；vecCavRef = 示教的穴位（参考系，x = 列、y = 行）
    abi::ToolStatus runCavities(abi::ToolContext& ctx, abi::ResultTable& table, const QVector<QPointF>& vecCavRef,
                                const HalconCpp::HTuple& htRow, const HalconCpp::HTuple& htCol, const HalconCpp::HTuple& htAngle,
                                const HalconCpp::HTuple& htScore);
    bool train(QString* pErr);
    bool saveAssets(QString* pErr) const;
    bool loadAssets(QString* pErr);
    QString assetStem() const;
    NccMatchParams          m_params;
    HalconCpp::HNCCModel    m_model;
    bool                    m_bHasModel = false;
    bool                    m_bParamsEverSet = false;
    double                  m_dRefRow = 0.0, m_dRefCol = 0.0;   // 20261029 ZJH 模型原点（发 base 用）：训练域重心的快照；老元数据没有重心时是框中点
    double                  m_dRoiMidRow = 0.0, m_dRoiMidCol = 0.0;   // 20261029 ZJH 模型框端点中点：.model.json 的 refRow/refCol（模板窗格画框用）
    double                  m_dRefLen1 = 0.0, m_dRefLen2 = 0.0; // 模型区域半宽/半高，画叠加框用
    QString                 m_strLoadedFrom;                     // 装载只试一次：失败了每帧重试既慢又刷屏
    QString                 m_strNoModelReason;
};
}   // namespace quartz::tools
