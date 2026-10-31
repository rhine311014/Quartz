// 20261005 ZJH 由 scripts/new_tool.ps1 从 00模板 生成（粗定位 / BvRoughLocate），对位 P1-5a 改写为 BV 粗定位节点
#pragma once
#include "BvFineStage.h"          // 20261007 ZJH P2-4a 精定位段（粗定位候选之后的卡尺找线 / 找圆）
#include "BvRoughLocateParams.h"
#include "ITool.h"
#include "Overlay.h"
#include <HalconCpp.h>   // 20261005 ZJH 插件私有头：HNCCModel / HShapeModel 成员（不进任何公共头）
#include <QHash>
#include <QPointF>
#include <QString>
#include <QVector>
#include <array>
#include <memory>      // 20261007 ZJH P2-4a 105 检查模板的训练状态挂在主模板上（shared_ptr）

namespace quartz::tools {

// 20261005 ZJH 一个模板（候补槽）训练后的全部状态。模型**不落盘**：加载与训练输入变化时由训练图重训（差异登记表 D-071）
struct BvSlotState {
    bool                   bConfigured = false;   // 20261005 ZJH 这个候补配置了没有（模板 0 恒真）
    bool                   bTrained = false;      // 20261005 ZJH 训练成功
    QString                strDigest;             // 20261005 ZJH 训练输入摘要：与新参数的摘要相同就不重训（候补切换 O(1) 的来由）
    QString                strNoModelReason;      // 20261005 ZJH 没训成的原因（报错时附在「Err:-12…」之后）
    bv::BvRoughMode        mode = bv::BvRoughMode::Region;   // 20261005 ZJH 训练时的方式
    HalconCpp::HNCCModel   hoNcc;                 // 20261005 ZJH 区域模型（HALCON 句柄引用计数，拷贝共享）
    HalconCpp::HShapeModel hoShape;               // 20261005 ZJH 几何模型
    double                 dCogRow = 0.0;         // 20261005 ZJH 训练域重心行（HALCON 匹配返回的就是它的位置）
    double                 dCogCol = 0.0;         // 20261005 ZJH 训练域重心列
    double                 dTrainSharp = 1.0;     // 20261005 ZJH 训练清晰度（算不出记 1，同 BV）
    QString                strGrayType;           // 20261005 ZJH 训练灰度图的像素类型（查找图必须同型）
    qint64                 nTrainSeq = 0;         // 20261005 ZJH 训练序号（诊断输出 trainSeq：同一份模型不变）
    // 20261007 ZJH P2-4a 105 检查工具的模型（同一张训练图另训；检查关着或方式「无」时为空，训不成时 bTrained 为假并带原因）
    std::shared_ptr<const BvSlotState> pCheck;
};

// 20261006 ZJH P1-7 一个品种的已训练状态（懒训练：这个品种的某个模板第一次被要用时才训练，按训练输入摘要判断要不要重训）
struct BvProductCache {
    std::array<BvSlotState, bv::kBvCandidateCount> arrSlots;   // 20261006 ZJH 五个模板的状态（摘要空 = 还没算过）
    quint64 nLastUse = 0;                                      // 20261006 ZJH 最近一次被用的时刻（单调计数，LRU 淘汰用）
};

// 20261005 ZJH BetterVision「101 基础粗定位工具」复刻（规格 06-搜索工具.md §2.3、10 章 S-TL）：
// 区域（HNCCModel）/ 几何（HShapeModel，近似）/ 固定点 三选一 + 第二参考点 + 候补模板 0..4（全部预训，按下标切换）。
// 输出键（对位端口按名取，P1-5b）：x（=列）、y（=行）、angle（度，BV 正向 = −φ_HALCON）、score、aux0x、aux0y、aux0angle（恒 0）、
// candidate、err（BV 错误号）、errText（「Err:%d」+ 说明）、found；多结果的列表；base（参考图 → 当前图的刚体，像素口径）。
// 20261006 ZJH P1-5b：候补循环在节点里做（BV 04 §4.3 线程层）——参数 candStart / candEnd / candMask 给出区间与启用表时，
// 在同一帧上按模板号逐个试、首个成功即停，candidate 输出成功的模板号（全失败时 = 区间起点，04 §4.4）；candStart = −2 待命不搜；
// 软件 Gamma（参数 gamma）在彩色转灰之前对整幅图查表
// 20261007 ZJH P2-4b 位置的取图变换（BV CamDisp<k>，节点级参数 rotation / mirror / bayer / preProcess / morphType / morphStruct / customCore*）：
// 输入图先走 Gamma → Bayer → 旋转 → 镜像 → 形态学（顺序照 BV 源码，差异登记表 R-117），候补循环在变换后的图上找；输出坐标与 base 都在变换后的图上，
// imageWidth / imageHeight = 变换后的图幅；叠加回映到相机原图坐标（训练图 refImage 本身就是变换后的图，BV Model.bmp 口径，不再变换）
// 20261007 ZJH P2-4a 粗定位 + 卡尺精定位（BV 102 / 103 / 104 / 105 / 302，06 §3.1–3.5）：模板的 toolType 不是 101 时，粗定位每个候选之后
// 跑一段精定位（BvFineStage），主点 / 角度 / 分数换成精定位的结果，辅助点 aux0..aux3 照 06 §8 写出（aux1x … aux3angle、auxMask = 实际写了哪几个）。
// 任一候选精定位失败 → 整次失败（S-TL-12）；103 开灰度检测时只取第 1 个候选；105 的检查模板在同一张训练图上另训一个模型
// 20261006 ZJH P1-7 按品种切模板（用户 10-06 裁定，D-102）：参数 products 给了各品种的模板集时，product ≥ 0 用该品种的那一套
// （没有就报未训练 −12 / −2 / −22），product = −1 或 products 为空用顶层那一套。品种的模板**懒训练**：某个模板第一次在某一帧里要用时
// 才训练（计入这一帧的单帧上限），之后留在缓存里，按训练输入摘要判断要不要重训（参数改了只让变了的模板失效；与已训好的模型摘要相同就
// 共用那份模型、不另训）；缓存最多留 productCacheMax 个品种，最近最少用的先淘汰。输出 product = 这一拍用的模板集（−1 = 顶层）
// 20261007 ZJH P2-5a 评审 M1：分品种的节点里顶层那一套同样懒训练（它只是调机态画布的编辑缓冲，产线按品种取模板不用它）——
// applyParams 只记「待训练」，画布试跑（product = −1）第一次用到时才训（topSlot）；不分品种的节点照旧在 applyParams 里训好
class BvRoughLocateTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("BvRoughLocate"); }   // 20261005 ZJH 进方案与参数签名，定了不改
    QString typeName() const override { return staticTypeName(); }                // 20261031 ZJH 实例上取类型名，与静态的同值
    // 20261005 ZJH 显示名带「BV」：复刻件，与 Quartz 自己的轮廓 / 灰度匹配区分开（脚手架按「粗定位」起的目录名 48粗定位，见 ToolCatalog 登记处注释）
    QString displayName() const override { return QStringLiteral("BV 粗定位"); }
    QString category() const override { return QStringLiteral("定位"); }            // 20261031 ZJH 分类串，左栏分组由工具目录另定
    const QVector<abi::ParamSpec>& paramSpecs() const override { return BvRoughLocateParams::specs(); }  // 20261031 ZJH 参数规格表，界面按它生成编辑控件
    QVector<abi::FieldDesc> outputFields() const override;                        // 20261031 ZJH 声明输出字段
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;        // 20261031 ZJH 装参数：只重训训练输入变了的模板
    abi::ToolStatus run(abi::ToolContext& ctx) override;  // 20261031 ZJH 每帧运行：按候补逐个找，写出结果
    void save(QJsonObject& o) const override { m_params.toJson(o); }              // 20261031 ZJH 存盘：参数写成 JSON
    // 20261006 ZJH P1-7 读回参数时品种缓存一并作废（品种模板可能整份换了；下次用到时按需重训）
    void load(const QJsonObject& o) override {
        m_params.fromJson(o);        // 20261005 ZJH 读回参数
        m_mapProductCache.clear();   // 20261006 ZJH 品种缓存作废
    }

private:
    // 20261005 ZJH 一个结果（BV 的 CSearchResult 子集）
    struct Hit {
        double dX = 0.0;          // 20261005 ZJH 主点 x（列）
        double dY = 0.0;          // 20261005 ZJH 主点 y（行）
        double dAngle = 0.0;      // 20261005 ZJH 角度（度，BV 正向）
        double dScore = 0.0;      // 20261005 ZJH 分数
        // 20261007 ZJH P2-4a 辅助点 0..3（101 只有 aux0 = 第二点，开关关着时为 0，同 BV）与辅助角；auxMask = 实际写了哪几个
        std::array<QPointF, 4> arrAux{};
        std::array<double, 4>  arrAuxAngle{};   // 20261007 ZJH P2-4a 辅助角 0..3（度）
        int    nAuxMask = 0;   // 20261007 ZJH P2-4a 实际写了哪几个辅助点（位 k = aux k）
        double dRoughAngle = 0.0;  // 20261007 ZJH P2-4a 粗定位角（精定位会改写 dAngle；base 仍按粗定位的刚体建）
        double dCogX = 0.0;       // 20261005 ZJH HALCON 返回的训练域重心位置 x（建 base 用）；20261029 ZJH 已换算成像素口径的物理位置（cogPixelOf）
        double dCogY = 0.0;       // 20261005 ZJH 同上 y
        double dScale = 1.0;      // 20261005 ZJH 几何方式的缩放（区域 / 固定点恒 1）
        QVector<QPointF> vecBox;  // 20261005 ZJH 匹配框四角（当前图坐标，叠加与清晰度复核用）
        QVector<abi::OverlayItem> ovFine;   // 20261007 ZJH P2-4a 精定位段的叠加（拟合线 / 圆、拟合点、灰度框、检查窗口）
    };
    // 20261006 ZJH P1-5b 一个模板在这一帧上找一遍的结局（候补循环逐个尝试，首个成功即停）
    struct Attempt {
        int                       nSlot = 0;                            // 20261006 ZJH 模板号 j
        bool                      bOk = false;                          // 20261006 ZJH 找到了（vecHits 非空）
        int                       nErr = 0;                             // 20261006 ZJH 失败时的 BV 错误号
        QString                   strWhy;                               // 20261006 ZJH 失败原因（附在「Err:%d」后）
        abi::ToolStatus           status = abi::ToolStatus::Ok;         // 20261006 ZJH 失败时节点该报的状态（业务失败 Ok、未训练 ConfigError…）
        QVector<Hit>              vecHits;                              // 20261006 ZJH 成功时的结果（已排序、复核、第二点随动）
        QVector<abi::OverlayItem> ovSearch;                             // 20261006 ZJH 搜索框叠加（找不到也画）
        int                       nToolType = bv::kBvToolType101;       // 20261007 ZJH P2-4a 这个模板的工具类型（错误文本按它选表）
        QVector<abi::OverlayItem> ovFail;                               // 20261007 ZJH P2-4a 精定位失败时的叠加（拟合点、失败的灰度框 / 检查窗口）
    };
    // 20261006 ZJH P1-5b 用模板 j 在 hoInput（已做过软件 Gamma）上找一遍：原 run 的 ③–⑨ 步原样搬进来。
    // nBudgetMs = 这一帧剩下的查找时间（候补循环共用一个单帧上限，急停 3 s 内停下的保证不因候补数变差）。
    // 20261006 ZJH P1-7 配置与训练状态由调用方给（顶层或某个品种的那一套）
    Attempt searchSlot(int j, const bv::BvRoughTemplate& cfg, const BvSlotState& slot, const HalconCpp::HImage& hoInput, abi::ToolContext& ctx,
                       int nBudgetMs) const;
    // 20261007 ZJH P2-4a 105 检查工具（ExeRoughToolCheck）：按推算窗口用检查模型找一遍，只看找没找到。失败交回 BV 错误号
    // （几何 −41 / −42、区域 −51 / −52、方式「无」0）与状态（20261007 ZJH P2-4a 评审 m3：检查模型没训成 ConfigError；检查搜索的状态原样透传——
    // 没找到是业务失败 Ok，急停 Aborted、HALCON 抛错 Failed、输入不对 BadInput 照传）；叠加窗口与匹配框
    bool runCheck105(const bv::BvRoughTemplate& cfg, const BvSlotState& slot, const BvRoughPose& pose, const HalconCpp::HImage& hoInput,
                     abi::ToolContext& ctx, int nBudgetMs, QVector<abi::OverlayItem>* pOv, int* pnErr, QString* pWhy, abi::ToolStatus* pStatus) const;
    // 20261006 ZJH P1-7 品种 nProduct 的模板 j 的训练状态：缓存里摘要相同就直接用；否则（第一次 / 参数改了）就地训练并记进缓存——
    // 与已训好的某个模型（顶层或别的品种）摘要相同时共用它、不另训；训练失败也记下（同一份输入不反复重试，点「训练」才重来）。
    // 新品种进缓存前先按 productCacheMax 淘汰最久没用的。返回拷贝（HALCON 句柄引用计数，拷贝便宜；缓存表之后可能重排）
    BvSlotState productSlot(int nProduct, int j, const BvTemplateSet& set);
    // 20261007 ZJH P2-5a 评审 M1：顶层模板 j 的训练状态。分品种的节点里顶层是懒训练的（applyParams 只记「待训练」）——待训练的这时才训
    //（与已训好的某个模型摘要相同就共用），训成 / 训失败都记下；不分品种的节点 applyParams 已训好，原样交回
    BvSlotState topSlot(int j);
    // 20261006 ZJH P1-7 品种 nProduct 的模板 j 在缓存里已有、且摘要与当前配置相同的状态（不训练；没有返回空）
    const BvSlotState* cachedProductSlot(int nProduct, int j, const BvTemplateSet& set) const;
    // 20261006 ZJH P1-7 顶层与各品种缓存里摘要为 strDigest 且训练成功的模型（没有返回空）
    const BvSlotState* findTrained(const QString& strDigest) const;
    // 20261006 ZJH P1-7 淘汰到最多剩 nKeep 个品种（最近最少用的先走）
    void evictProducts(int nKeep);
    // 20261006 ZJH P1-7 新参数生效前：品种模板里没了的品种整个丢掉，摘要变了的模板复位成「没算过」（下次用到时重训，先放掉旧模型的内存）
    void pruneProductCache(const BvRoughLocateParams& next);
    // 20261007 ZJH P2-5a 复审 Minor 5（D-210）：分品种的节点点了「训练」——只把 editSlot 记的那一份「算过而没训成」的缓存复位（下次用到时重试），
    // 训好的模型与别的品种一概不动
    void retryFailedEditSlot(const BvRoughLocateParams& next);
    // 20261005 ZJH 训练一个模板；失败返回假并说明原因（pOut 只在成功时有效）
    bool trainSlot(const bv::BvRoughTemplate& cfg, BvSlotState* pOut, QString* pErr) const;
    // 20261005 ZJH 训练输入摘要（只含会改变模型的字段；参考点、第二点、搜索参数都不在里面——改它们不用重训）
    static QString digestOf(const bv::BvRoughTemplate& cfg);
    // 20261005 ZJH 训练框四角（训练图坐标；区域取轴对齐框、几何取仿射框，固定点为空）
    static QVector<QPointF> trainBoxOf(const bv::BvRoughTemplate& cfg);

    BvRoughLocateParams                         m_params;               // 20261005 ZJH 当前生效的参数
    std::array<BvSlotState, bv::kBvCandidateCount> m_arrSlots;           // 20261005 ZJH 五个模板的训练状态
    bool                                        m_bParamsEverSet = false;   // 20261005 ZJH 第一次 applyParams 不算一次「点击训练」
    qint64                                      m_nTrainSerial = 0;     // 20261005 ZJH 本实例累计训练次数（分配训练序号）
    QHash<int, BvProductCache>                  m_mapProductCache;      // 20261006 ZJH P1-7 品种下标 → 已训练状态（最多 productCacheMax 个）
    quint64                                     m_nUseTick = 0;         // 20261006 ZJH P1-7 LRU 的单调计数
};

}   // namespace quartz::tools
