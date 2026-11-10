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
    static QString staticTypeName() { return QStringLiteral("DeformableMatch"); }  // 20261031 ZJH 类型名：注册表与配方都按它认这个算子
    QString typeName() const override { return staticTypeName(); }                 // 20261031 ZJH 实例上问类型名，与静态的同一个
    QString displayName() const override { return QStringLiteral("形变匹配"); }        // 20261031 ZJH 界面上显示的中文名
    QString category() const override { return QStringLiteral("定位"); }             // 20261031 ZJH 算子分类（中文串）
    // 20261031 ZJH 参数规格表（键、类型、范围、缺省），静态声明，不跑也能问
    const QVector<abi::ParamSpec>& paramSpecs() const override { return DeformableMatchParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;  // 20261031 ZJH 本算子写进结果表的输出字段声明
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;         // 20261031 ZJH 收下宿主校验过的参数，按需装载或重训模型
    abi::ToolStatus run(abi::ToolContext& ctx) override;    // 20261031 ZJH 每帧查找一次并写结果，不抛异常
    void save(QJsonObject& o) const override { m_params.toJson(o); }               // 20261031 ZJH 把当前参数写进 JSON 对象
    void load(const QJsonObject& o) override { m_params.fromJson(o); }             // 20261031 ZJH 从 JSON 对象读回参数
private:
    // 20260928 ZJH ⑤b P5b（R9）：示教了穴位时的输出——穴位跟输入基准走、归位、按穴对齐、有料穴数 / 穴位外两项、穴位叠加。
    // rows … bases = run 按找到的顺序收好的逐个值（一个都没找到时为空）；htHom = 透视 / 描述符档每个 9 个数；ov = 已画好的搜索框与轮廓 / 四角框
    abi::ToolStatus runCavities(abi::ToolContext& ctx, abi::ResultTable& table, const QVector<QPointF>& vecCavRef,
                                const QVariantList& rows, const QVariantList& cols, const QVariantList& angles, const QVariantList& scores,
                                const QVariantList& bases, const HalconCpp::HTuple& htHom, bool bLocal, QVector<abi::OverlayItem> ov) const;
    bool train(QString* pErr);  // 20261031 ZJH 用参考图按当前模式训练并存盘，失败带回原因
    bool saveAssets(QString* pErr) const;  // 20261031 ZJH 模型与元数据写盘（先写临时文件再改名）
    bool loadAssets(QString* pErr);        // 20261031 ZJH 从盘上装载模型与元数据，模式不符就拒绝
    QString assetStem() const;  // 20261031 ZJH 模型文件路径去掉扩展名的基名，空串表示不存盘
    QString modelExt() const;   // .dfm / .dsm 按模式定
    // 20261031 ZJH 当前是不是描述符模式：决定用哪个 HALCON 句柄、哪个文件后缀
    bool isDescriptor() const { return m_params.mode() == QLatin1String("descriptor"); }
    DeformableMatchParams        m_params;       // 20261031 ZJH 当前生效的参数
    HalconCpp::HDeformableModel  m_defModel;     // local / planar
    HalconCpp::HDescriptorModel  m_descModel;    // descriptor
    bool                         m_bHasModel = false;                  // 20261031 ZJH 内存里有没有可用的模型
    bool                         m_bParamsEverSet = false;             // 20261031 ZJH 是否已收过参数（第一次不算点了训练）
    QString                      m_strModelMode;                       // 当前这份模型是按哪种模式训的
    double                       m_dRefRow = 0.0, m_dRefCol = 0.0;     // 20261029 ZJH 模型原点在参考图上的位置（发 base 用）：训练域重心的快照；老元数据没有重心时是框中点
    double                       m_dRoiMidRow = 0.0, m_dRoiMidCol = 0.0;   // 20261029 ZJH 模型框端点中点：.model.json 的 refRow/refCol（模板窗格画框用）
    double                       m_dRefLen1 = 0.0, m_dRefLen2 = 0.0;   // 模型区域半宽/半高：透视四角、叠加框用
    double                       m_dRefPhi = 0.0;   // 20261109 ZJH R1：模型框在参考图里的转角（弧度；0 = 轴向框）——四角按它转，.model.json 的 refPhi
    QString                      m_strNoModelReason;                   // 20261031 ZJH 没有模型时 run 报的原因（空串用通用文案）
};
}   // namespace quartz::tools
