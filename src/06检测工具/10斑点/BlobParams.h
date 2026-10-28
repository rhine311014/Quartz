#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
// 20260904 ZJH 三形状共用一个结构，但三组中心各存各的、不许共用一对 dRow/dCol。
// 20260904 ZJH 修复轮 1（控制端裁定）：本结构原来让 rect2 与 circle 共用一对 dRow/dCol，
// 理由是「反正每次只用当前形状那组」——但 toJson() 要把三个形状的框都持久化出去（用户切形状再切回来，
// 之前调好的框不能丢），而 dRow/dCol 只有一份，写 roiRect2 和 roiCircle 时都是从同一对字段读出来的，
// 后写的那次必然把先写的那次冲掉。字段不共享之后，fromSet() 才能做到「三组无条件全读」、toJson() 才能
// 三组各写各的，形状之间才真正互不干扰。rect1 用 dR1/dC1/dR2/dC2 表示左上右下，本来就没有这个共享问题
struct ShapeRoi {
    QString strShape = QStringLiteral("rect1");            // rect1 / rect2 / circle
    double  dR1 = 60, dC1 = 60, dR2 = 140, dC2 = 140;      // rect1：左上、右下
    double  dRow2 = 100, dCol2 = 100;                      // rect2 的中心
    double  dPhi = 0, dLen1 = 40, dLen2 = 40;              // rect2：方向角（弧度）与两个半长
    double  dRowC = 100, dColC = 100, dRadius = 40;        // circle 的中心与半径
};
// 20260904 ZJH 斑点参数（T1 设计 §5.1）：阈值分割 + 连通域 + 面积筛选。
// 20260904 ZJH 裁定（任务下发方）：brief 原有 polarity（斑点极性）参数与「run() 不为它写分支」矛盾——
// 显式灰度区间 [grayMin, grayMax] 已经严格强于「极性 + 单阈值」，留一个不参与逻辑的参数只会让现场
// 误以为改极性会变结果。故完全删除 polarity：不进 specs()，不留成员，fromSet/toJson 都不读写它
// 20260910 ZJH T2 P1（设计 §5.3）polarity 在这里回来了，但**理由和当初被删时完全不同**，不是翻案：
// 当初删它是因为固定阈值模式下 [grayMin,grayMax] 已经把「亮斑还是暗斑」表达完了，polarity 无事可做；
// 本次新增的三种分割方式（自动/动态/方差阈值）都不接受灰度区间，只接受 HALCON 的 LightDark 参数——
// binary_threshold / dyn_threshold / var_threshold 靠它决定取「比阈值亮的」还是「比阈值暗的」，
// 没有它这三种模式根本没法表达暗斑。所以 polarity 的显示条件锁死在 segMode ∈ {auto,dyn,var}：
// 固定阈值模式下它照旧不出现、也不参与逻辑，当初那条「不许留无效参数」的裁定一分不差地继续成立
class BlobParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    QString  imageFrom() const { return m_strImageFrom; }
    ShapeRoi roi() const { return m_roi; }
    double   grayMin() const { return m_dGrayMin; }
    double   grayMax() const { return m_dGrayMax; }
    double   areaMin() const { return m_dAreaMin; }
    double   areaMax() const { return m_dAreaMax; }
    int      maxOverlay() const { return m_nMaxOverlay; }
    double   countMin() const { return m_dCountMin; }
    double   countMax() const { return m_dCountMax; }
    double   areaSumMin() const { return m_dAreaSumMin; }
    double   areaSumMax() const { return m_dAreaSumMax; }
    // 20260910 ZJH T2 P1（设计 §5.3）分割方式：fixed 固定阈值 / auto 自动阈值 / dyn 动态阈值 / var 方差阈值
    QString  segMode() const { return m_strSegMode; }
    QString  polarity() const { return m_strPolarity; }              // HALCON LightDark：light / dark
    int      maskSize() const { return m_nMaskSize; }                // dyn 的 mean_image 掩码、var 的 var_threshold 掩码（奇数）
    double   dynOffset() const { return m_dDynOffset; }              // dyn_threshold 的 Offset
    double   varStdDev() const { return m_dVarStdDev; }              // var_threshold 的 StdDevScale
    double   varAbsThreshold() const { return m_dVarAbsThreshold; }  // var_threshold 的 AbsThreshold
    double   openRadius() const { return m_dOpenRadius; }            // opening_circle 半径，0=关
    double   closeRadius() const { return m_dCloseRadius; }          // closing_circle 半径，0=关
    double   circularityMin() const { return m_dCircularityMin; }    // select_shape circularity 下限，0=关
    double   anisometryMax() const { return m_dAnisometryMax; }      // select_shape anisometry 上限，0=关
    double   rectangularityMin() const { return m_dRectangularityMin; }   // select_shape rectangularity 下限，0=关
    // 20260913 ZJH M6c / A-21：分段均值差（segMode=block）。把 ROI 外接框切成格子，
    // 每格均值与**它 8 邻域格子的中位数**比，超差的格子整块标成缺陷
    int      blockRows() const { return m_nBlockRows; }
    int      blockCols() const { return m_nBlockCols; }
    double   blockOffset() const { return m_dBlockOffset; }
    // 20260916 ZJH M6e P3（书 6.2 区域生长 / 6.3 分水岭）：第六、七档分割
    int      growRaster() const { return m_nGrowRaster; }
    double   growTolerance() const { return m_dGrowTolerance; }
    int      growMinSize() const { return m_nGrowMinSize; }
    double   segMargin() const { return m_dSegMargin; }
    int      watershedThresh() const { return m_nWatershedThresh; }
    // 20260913 ZJH M6c / A-23：面积占比（斑点总面积 ÷ ROI 区域的真实面积）与最大斑面积判定。
    // areaMaxLimit 与「筛选」组的 areaMax **不是一回事**：那个筛掉不要的斑，这个判"有没有哪一个特别大"
    double   areaRatioMin() const { return m_dAreaRatioMin; }
    double   areaRatioMax() const { return m_dAreaRatioMax; }
    double   areaMaxLimit() const { return m_dAreaMaxLimit; }
    // 20261021 ZJH Q16a-P1：逐斑列表的次序（none / areaDesc / rowCol / colRow）
    QString  sortBy() const { return m_strSortBy; }
private:
    QString  m_strImageFrom = QStringLiteral("图像源.image");
    ShapeRoi m_roi;
    double   m_dGrayMin = 0.0, m_dGrayMax = 128.0;
    double   m_dAreaMin = 20.0, m_dAreaMax = 1e9;
    int      m_nMaxOverlay = 50;
    double   m_dCountMin = -1e9, m_dCountMax = 1e9;
    double   m_dAreaSumMin = -1e9, m_dAreaSumMax = 1e9;
    // 20260910 ZJH T2 P1 新增成员的缺省值必须与 specs() 里的 varDefault 逐个对上：老配方缺这些键时
    // fromJson → ParamSet::validate 会用 varDefault 填，两处不一致就会出现「JSON 里没写、内存里却不是缺省」的鬼
    QString  m_strSegMode = QStringLiteral("fixed");     // 缺省固定阈值 = 本任务之前的老行为
    QString  m_strPolarity = QStringLiteral("light");
    int      m_nMaskSize = 15;
    double   m_dDynOffset = 15.0;
    double   m_dVarStdDev = 2.0, m_dVarAbsThreshold = 15.0;
    double   m_dOpenRadius = 0.0, m_dCloseRadius = 0.0;                        // 0 = 不做形态学，老行为
    double   m_dCircularityMin = 0.0, m_dAnisometryMax = 0.0, m_dRectangularityMin = 0.0;   // 0 = 该条筛选关闭
    // 20260913 ZJH M6c / A-21：分段均值差的三个键。缺省 16×16 格、灰度差 15
    int      m_nBlockRows = 16, m_nBlockCols = 16;
    double   m_dBlockOffset = 15.0;
    // 20260916 ZJH M6e P3：区域生长（regiongrowing 的光栅 / 容差 / 最小像素数）、分水岭（合并阈值）、
    // 两档共用的「与全区均值最小差」——生长与分水岭给出的都是「一片片均匀区」，哪些算斑靠它按极性挑
    int      m_nGrowRaster = 1;
    double   m_dGrowTolerance = 6.0;
    int      m_nGrowMinSize = 100;
    double   m_dSegMargin = 20.0;
    int      m_nWatershedThresh = 30;
    // 20260913 ZJH M6c / A-23：哨兵纪律——varDefault 是 ∓1e9 时 varMin/varMax 必须原样等于它
    double   m_dAreaRatioMin = -1e9, m_dAreaRatioMax = 1e9;
    double   m_dAreaMaxLimit = 1e9;
    QString  m_strSortBy = QStringLiteral("none");   // 20261021 ZJH Q16a-P1：与 specs() 缺省一致（连通域原序 = 老行为）
};
}
