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
    static QString staticTypeName() { return QStringLiteral("NccMatch"); }  // 20261031 ZJH 类型名：注册表与配方都按它认这个算子
    QString typeName() const override { return staticTypeName(); }          // 20261031 ZJH 实例上问类型名，与静态的同一个
    QString displayName() const override { return QStringLiteral("灰度匹配"); }  // 20261031 ZJH 界面上显示的中文名
    QString category() const override { return QStringLiteral("定位"); }       // 20261031 ZJH 算子分类（中文串）
    // 20261031 ZJH 参数规格表（键、类型、范围、缺省），静态声明，不跑也能问
    const QVector<abi::ParamSpec>& paramSpecs() const override { return NccMatchParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;                   // 20261031 ZJH 本算子写进结果表的输出字段声明
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;   // 20261031 ZJH 收下宿主校验过的参数，按需装载或重训模型
    abi::ToolStatus run(abi::ToolContext& ctx) override;                     // 20261031 ZJH 每帧查找一次并写结果，不抛异常
    void save(QJsonObject& o) const override { m_params.toJson(o); }         // 20261031 ZJH 把当前参数写进 JSON 对象
    void load(const QJsonObject& o) override { m_params.fromJson(o); }       // 20261031 ZJH 从 JSON 对象读回参数
private:
    // 20260928 ZJH ⑤b P5b（R9）：示教了穴位时的输出——穴位跟输入基准走、找到的个归位、列表按穴对齐、有料穴数 / 穴位外两项、穴位叠加。
    // run 找完之后转进来；vecCavRef = 示教的穴位（参考系，x = 列、y = 行）
    abi::ToolStatus runCavities(abi::ToolContext& ctx, abi::ResultTable& table, const QVector<QPointF>& vecCavRef,
                                const HalconCpp::HTuple& htRow, const HalconCpp::HTuple& htCol, const HalconCpp::HTuple& htAngle,
                                const HalconCpp::HTuple& htScore);
    bool train(QString* pErr);  // 20261031 ZJH 用参考图训练模型并存盘，失败时带回原因
    bool saveAssets(QString* pErr) const;  // 20261031 ZJH 模型与元数据写盘（先写临时文件再改名）
    bool loadAssets(QString* pErr);        // 20261031 ZJH 从盘上装载模型与元数据
    QString assetStem() const;             // 20261031 ZJH 模型文件路径去掉扩展名的基名，空串表示不存盘
    NccMatchParams          m_params;      // 20261031 ZJH 当前生效的参数
    HalconCpp::HNCCModel    m_model;       // 20261031 ZJH HALCON 灰度相关（NCC）模型句柄
    bool                    m_bHasModel = false;                // 20261031 ZJH 内存里有没有可用的模型
    bool                    m_bParamsEverSet = false;           // 20261031 ZJH 是否已收过参数（第一次不算点了训练）
    double                  m_dRefRow = 0.0, m_dRefCol = 0.0;   // 20261029 ZJH 模型原点（发 base 用）：训练域重心的快照；老元数据没有重心时是框中点
    double                  m_dRoiMidRow = 0.0, m_dRoiMidCol = 0.0;   // 20261029 ZJH 模型框端点中点：.model.json 的 refRow/refCol（模板窗格画框用）
    double                  m_dRefLen1 = 0.0, m_dRefLen2 = 0.0;  // 模型区域半宽/半高，画叠加框用
    double                  m_dRefPhi = 0.0;   // 20261109 ZJH R1：模型框在参考图里的转角（弧度；0 = 轴向框）——叠加框按「找到的角 + 它」画，.model.json 的 refPhi
    QString                 m_strLoadedFrom;                     // 装载只试一次：失败了每帧重试既慢又刷屏
    QString                 m_strNoModelReason;                  // 20261031 ZJH 没有模型时 run 报的原因（空串用通用文案）
};
}   // namespace quartz::tools
