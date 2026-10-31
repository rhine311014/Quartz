// 20261005 ZJH 由 scripts/new_tool.ps1 从 00模板 生成（粗定位 / BvRoughLocate），对位 P1-5a 改写为 BV 粗定位的参数类
#pragma once
#include "BvRoughModel.h"   // 20261005 ZJH 模板数据模型与参数互转（06检测工具/00公共）
#include "BvImageTransferModel.h"  // 20261007 ZJH P2-4b 位置的取图变换参数（06检测工具/00公共；评审 Minor 6：参数头只用 QtCore 那一半）
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QVector>
#include <array>
#include <memory>   // 20261006 ZJH P1-7 品种模板集解析结果共享（每拍临时参数不重复解析）

namespace quartz::tools {

// 20261006 ZJH P1-7 一套模板（模板 0 + 候补 1..4）的配置：顶层一套、「品种模板」里每个品种一套
struct BvTemplateSet {
    std::array<bv::BvRoughTemplate, bv::kBvCandidateCount> arrSlots;   // 20261006 ZJH 五个模板的配置
    std::array<bool, bv::kBvCandidateCount> arrConfigured{};           // 20261006 ZJH 五个是否配置（模板 0 恒真）
};
// 20261006 ZJH P1-7 品种下标（0 起）→ 该品种的模板集
using BvProductSets = QMap<int, BvTemplateSet>;

// 20261005 ZJH BV 粗定位的参数：分两级——
//   · 节点级：输入图键、运行时选第几个候补、候补 1..4 的 JSON、训练计数、单帧查找上限；
//     20261006 ZJH P1-5b 加：候补区间起点 / 终点 / 启用位图（对位引擎每拍临时下发，同一帧上逐个试）与软件 Gamma；
//   · 模板级：一个 101 工具的全部配置（方式、训练图、训练框、参考点、第二点、固定点模式、区域 / 几何训练参数、搜索参数）。
// 模板 0（基准）的模板级参数铺在顶层（界面的建模页、框选编辑器直接认 refImage / modelRoi / searchRoi 这几个键）；
// 候补 1..4 各是 candidates 数组里的一个对象（键与顶层模板级键逐字相同，缺的键取规格缺省，null = 该候补没配置）。
// 全部参数先过 ParamSet::validate（单键钳位、缺键填缺省），再过 bv::templateFromParams（跨键校验）——任何一处不过，整份拒绝、一个字不落地。
// 20261006 ZJH P1-7 按品种切模板（用户 10-06 裁定，D-102）：节点级再加
//   · products（品种模板，JSON 对象文本）：键 = 品种下标（0 起，规范十进制），值 = 该品种的模板 0（键同顶层模板级键）+ candidates（JSON 数组，同候补 1–4）；
//     空 = 不分品种（各品种都用顶层模板，手工搭的位置工位照旧）；一般由 BV 配置导入生成；
//   · product：这一拍用哪个品种（−1 = 顶层；≥0 = 品种模板里这个品种，没有就报未训练），对位引擎每拍临时下发；
//   · productCacheMax：已训练品种的缓存上限（节点里最近最少用的先淘汰）。
// 品种模板的解析结果（每个品种五个模板逐项校验过）随参数对象共享：fromSet 给了 pReuse 且文本与它的相同就直接沿用——
// 对位引擎每拍经临时参数改 product / candStart，applyParams 一拍两次，不能每次把几十个模板重新解析、校验一遍
// 20261007 ZJH P2-4b 节点级再加位置的取图变换：rotation / mirror / bayer / preProcess / morphType / morphStruct / customCoreWidth / customCoreHeight
//（BV CamDisp<k> 与相机 Bayer 排列，一个位置工位里的定位节点由导入写成同一组值）
// 20261007 ZJH P2-4a 模板级再加 toolType（101 / 102 / 103 / 104 / 105 / 302）与 fine（精定位段的 JSON 文本，键表见 BvFineModel.h），
// 两个都随模板走（顶层、候补、品种模板里的每一份都有）；节点级加三个照抄 BV 怪行为的修正开关 fix302Aux2 / fixCheckWindow / fix105AuxAngle
// 20261007 ZJH P2-5a 按品种编辑模板（界面在调机态主界面就地改）：节点级再加
//   · train / editMask（按钮）：属性面板上的「训练」「编辑掩模」，与形状匹配同键，主界面就地训练 / 画掩模的那条链按键名认它们；
//   · showCalipers：叠加里画出随动后的卡尺框（界面本地试跑时临时打开，看卡尺落在哪；产线缺省不画，BV 运行画面也不画训练图元）；
//   · editSlot：顶层这套模板参数（画布上编辑、试跑用的那份）此刻属于品种模板里的哪一份，形如 "品种下标/槽号"——界面的编辑缓冲记账用，运行不看
class BvRoughLocateParams {
public:
    BvRoughLocateParams();                                       // 20261005 ZJH 构造即是一份全缺省、校验过的参数
    static const QVector<abi::ParamSpec>& specs();               // 20261005 ZJH 全部规格（节点级 + 模板级）
    static const QVector<abi::ParamSpec>& templateSpecs();       // 20261005 ZJH 模板级子集（候补 JSON 的每一项按它校验）
    // 20261005 ZJH 校验并落地；失败时本对象一个字不改。20261006 ZJH P1-7 pReuse（可空）= 上一份生效的参数：品种模板文本与它相同就沿用它的解析结果
    bool fromSet(const abi::ParamSet& params, QString* pErr, const BvRoughLocateParams* pReuse = nullptr);
    void toJson(QJsonObject& o) const;                           // 20261005 ZJH 按规格逐键写出（三处天然同步：写的就是校验过的那份）
    void fromJson(const QJsonObject& o);                         // 20261005 ZJH 读回（坏 JSON 保持原值）
    QString imageFrom() const { return m_strImageFrom; }         // 20261005 ZJH 输入图键
    int     candidate() const { return m_nCandidate; }           // 20261005 ZJH 运行时选的候补下标 0..4
    int     trainRequest() const { return m_nTrainRequest; }     // 20261005 ZJH 训练计数（递增 = 全部重训）
    int     timeoutMs() const { return m_nTimeoutMs; }           // 20261005 ZJH 单帧查找上限（毫秒，≤ 3000）
    // 20261006 ZJH P1-5b 候补循环（对位引擎每拍临时下发，BV 04 §4.3 线程层）：起点 −1 = 不走区间（按 candidate 单选）、
    // −2 = 待命（同一位置工位里对位请求的是另一个定位节点，本节点这一拍不搜）、0..4 = 区间起点
    int     candStart() const { return m_nCandStart; }
    int     candEnd() const { return m_nCandEnd; }               // 20261006 ZJH 区间终点（闭区间；小于起点按起点）
    int     candMask() const { return m_nCandMask; }             // 20261006 ZJH 候补启用位图（位 j = 模板 j；模板 0 恒参与，不看位 0）
    double  gamma() const { return m_dGamma; }                   // 20261006 ZJH 软件 Gamma（1 = 不变换；≤0 也按不变换）
    // 20261007 ZJH P2-4b 位置的取图变换（旋转 / 镜像 / Bayer / 形态学，节点级参数 rotation … customCoreHeight）
    const bv::BvImageTransfer& transfer() const { return m_transfer; }
    // 20261005 ZJH 第 j 个模板的配置（j 越界按 0）
    const bv::BvRoughTemplate& slot(int j) const { return m_arrSlots[static_cast<size_t>(j >= 0 && j < bv::kBvCandidateCount ? j : 0)]; }
    // 20261005 ZJH 第 j 个模板是否配置了（模板 0 恒真；候补看 JSON 里是不是对象）
    bool slotConfigured(int j) const { return j >= 0 && j < bv::kBvCandidateCount && m_arrConfigured[static_cast<size_t>(j)]; }
    // ---- 20261006 ZJH P1-7 按品种切模板 ----
    int product() const { return m_nProduct; }                   // 20261006 ZJH 这一拍用哪个品种（−1 = 顶层）
    int productCacheMax() const { return m_nProductCacheMax; }   // 20261006 ZJH 已训练品种的缓存上限
    bool hasProductSets() const { return m_pProducts && !m_pProducts->isEmpty(); }   // 20261006 ZJH 品种模板非空（分品种）
    // 20261006 ZJH 品种 nProduct 的模板集（没有返回空指针）
    const BvTemplateSet* productSet(int nProduct) const;
    const QString& productsText() const { return m_strProductsText; }   // 20261006 ZJH 品种模板原文（已去首尾空白）
    // ---- 20261007 ZJH P2-4a 照抄 BV 怪行为的修正开关（缺省假 = 与 BV 一致）----
    bool fix302Aux2() const { return m_bFix302Aux2; }             // 20261007 ZJH X-72：302 区域 / 无粗定位版也写 aux2
    bool fixCheckWindow() const { return m_bFixCheckWindow; }     // 20261007 ZJH X-70：105 检查窗口按意图推算
    bool fix105AuxAngle() const { return m_bFix105AuxAngle; }     // 20261007 ZJH X-73：105 几何版模式 0 也写辅助角
    // ---- 20261007 ZJH P2-5a 按品种编辑模板 ----
    bool showCalipers() const { return m_bShowCalipers; }         // 20261007 ZJH 叠加里画出随动后的卡尺框（界面试跑时打开，产线缺省不画）
    const QString& editSlot() const { return m_strEditSlot; }     // 20261007 ZJH 画布这套顶层参数当前对应品种模板里的哪一份（界面记的，运行不看）

private:
    QString m_strImageFrom = QStringLiteral("图像源.image");   // 20261005 ZJH 输入图键（缺省接图像源）
    int     m_nCandidate = 0;                                     // 20261005 ZJH 选中的候补
    int     m_nTrainRequest = 0;                                  // 20261005 ZJH 训练计数
    int     m_nTimeoutMs = 2000;                                  // 20261005 ZJH 单帧查找上限
    int     m_nCandStart = -1;                                    // 20261006 ZJH 候补区间起点（−1 不走区间、−2 待命）
    int     m_nCandEnd = -1;                                      // 20261006 ZJH 候补区间终点
    int     m_nCandMask = 31;                                     // 20261006 ZJH 候补启用位图（缺省五个全启用）
    double  m_dGamma = 1.0;                                       // 20261006 ZJH 软件 Gamma（缺省不变换）
    bv::BvImageTransfer m_transfer;                               // 20261007 ZJH P2-4b 位置的取图变换（缺省不变换）
    std::array<bv::BvRoughTemplate, bv::kBvCandidateCount> m_arrSlots;   // 20261005 ZJH 五个模板的配置
    std::array<bool, bv::kBvCandidateCount> m_arrConfigured{};           // 20261005 ZJH 五个模板是否配置
    int     m_nProduct = bv::kBvProductTop;                       // 20261006 ZJH P1-7 这一拍用哪个品种（−1 = 顶层）
    int     m_nProductCacheMax = bv::kBvProductCacheDefault;      // 20261006 ZJH P1-7 已训练品种的缓存上限
    QString m_strProductsText;                                    // 20261006 ZJH P1-7 品种模板原文（判「没变」用）
    std::shared_ptr<const BvProductSets> m_pProducts;             // 20261006 ZJH P1-7 品种模板的解析结果（参数对象之间共享，只读）
    bool    m_bFix302Aux2 = false;                                // 20261007 ZJH P2-4a X-72 修正开关
    bool    m_bFixCheckWindow = false;                            // 20261007 ZJH P2-4a X-70 修正开关
    bool    m_bFix105AuxAngle = false;                            // 20261007 ZJH P2-4a X-73 修正开关
    bool    m_bShowCalipers = false;                              // 20261007 ZJH P2-5a 画卡尺框（缺省不画）
    QString m_strEditSlot;                                        // 20261007 ZJH P2-5a 编辑目标（"品种/槽"，空 = 界面还没选过）
    abi::ParamSet m_setChecked;                                  // 20261005 ZJH 校验过的整份参数（toJson 照它写）
};

}   // namespace quartz::tools
