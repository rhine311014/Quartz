#pragma once
#include "CalibTable.h"
#include <QString>
#include <QStringList>
#include <QVector>
#include <HalconCpp.h>

namespace quartz::vision {

// ============================================================================
// 20260913 ZJH M5-T2 Q1 标定质量评估（设计规格
// docs/superpowers/specs/2026-09-13-quartz-m5-t2-calib-quality-design.md）。
//
// **它回答的是「这套标定能保证多少微米、我凭什么信它」，不是「拟合得多好」。**
//
// M5-T1 只能给一个重投影误差。那个数有三处不够：
//   ① 它是**拟合残差**，不是精度。参数多了残差自然小——多项式永远比除式好看，哪怕在过拟合。
//      拿残差当精度，等于拿「考卷是自己出的」当成绩。
//   ② 它不说**是哪里**不确定。焦距估得准不准、主点跑没跑偏、畸变系数是真解出来的还是噪声，
//      三者对读数的影响完全不同。
//   ③ 它不告诉人**怎么改进**。标定不好时现场要的是「再拍几张、把板斜过来」这种可执行的话。
//
// 于是本文件给三样东西，都从观测数据直接算得出，不需要额外硬件：
//   · 每个内参的标准差（HALCON 的 params_deviations），按槽位表配上人看得懂的名字；
//   · 观测的**覆盖度**与**姿态多样性**——标定失败最常见的两个原因都不是算法问题，是图没拍够样；
//   · 一句人话的结论 + 具体到动作的改进建议。
//
// 留出法校验（把一部分姿态留着当"没见过的观测"去量）在 CalibSolver 里，那是 Q2。
// ============================================================================

// 20260913 ZJH 一个内参的不确定度。报**相对**不确定度而不是裸 σ：焦距的 σ 是 1e-6 m 量级、
// 主点的 σ 是 0.1 px 量级，两个裸数并排放着没人读得懂，除以各自的量值才可比
struct CalibParamUncertainty {
    CamParSlot slot = CamParSlot::Focus;  // 20261031 ZJH 是哪一个内参槽位
    QString    strName;        // 「焦距」「主点列 Cx」这类中文名，界面直接显示
    double     dValue = 0.0;   // 估计值（HALCON 原始单位：长度是米、角度是度、主点是像素）
    double     dSigma = 0.0;   // 标准差，同单位
    // 20260913 ZJH σ/|值|。值接近 0 的参数（畸变系数起始就是 0，解出来也可能很小）没有相对量可言，
    // 此时置 NaN 而不是除出一个巨大的数——那种数会让界面上一片红，掩盖真正有问题的参数
    double     dRelative = 0.0;
    bool       bEstimated = true;   // 文档里标 * 的固定参数（多数型号的 Sy）不参与估计，σ 恒 0
};

// 20260913 ZJH 观测的分布情况。两个数各自对应一种典型的坏样本
struct CalibCoverage {
    // 20260913 ZJH 全部姿态的标记点在图像平面上的并集，取凸包面积 / 图面积。
    // 「怕拍不全总把板摆正中」的后果是边缘畸变**根本没有观测**，外插出去的读数没有依据
    double dHullRatio = 0.0;
    int    nCornerQuadrantsHit = 0;   // 四个边角区各有没有点（0–4）。中间铺满而四角全空是最典型的坏样本
    int    nTotalPoints = 0;          // 20261031 ZJH 全部姿态的标记点总数
    int    nPoseCount = 0;            // 20261031 ZJH 参与标定的姿态数
    // 20260913 ZJH 各姿态的板法向与光轴夹角（度）。看**分布**不看均值：
    // 全部 < 5° 就是「所有姿态都摆正了」，那时焦距与工作距离在数学上分不开
    //（同一组观测既能解释成"镜头长、离得远"也能解释成"镜头短、离得近"），焦距的 σ 会大得离谱
    double dTiltMinDeg = 0.0;
    double dTiltMaxDeg = 0.0;         // 20261031 ZJH 板面倾角的最大值（度）
    double dTiltSpreadDeg = 0.0;      // max − min，就是「姿态多样性」这一项的判据
};

// ============================================================================
// 20260929 ZJH 讲义精读 P1 段 3：官方采图门槛。
// 门槛逐字取自 26.05 文档 toc_calibration「How to take a set of suitable images?」；
// **量法**取自 MVTec 例程 examples/hdevelop/Calibration/Multi-View/check_calib_image_quality.hdev
//（例程自述与 HDevelop 标定助手同源）。文档的措辞全是 should、「针对基本单目装置的指导值」，
// 只有标志点直径一条写了 essential——而 MVTec 自己的经典例图 calib_distorted 标志点只有 14 px、
// 照样标到 0.04 px。所以这些门槛**只出建议、不进 bUsable**：它们管的是「图拍得合不合规范」，
// bUsable 管的是「这套数能不能用」，两件事分开
// ============================================================================

// 20260929 ZJH 板的类别，决定官方建议的张数
enum class CalibBoardKind {
    Unknown,        // 调用方没说：张数按通用 6 张的下限提示
    HexDots,        // .cpd 六边形点阵：文档「至少 6 张，其中至少 4 张倾斜」
    RectDots,       // .descr 矩形点阵：文档「至少 15 张」
    CodedChecker,   // Quartz 编码棋盘格：码自识别、可以拍不全、点多，参照六边形板
    GridBoard,      // 20261107 ZJH 无码规则板（棋盘格 / 对称圆点 / 非对称圆点）：整块板要在图内、点数几十个，参照矩形点阵板
};

// 20260929 ZJH 由板描述文件扩展名判板型（.cpd → 六边形，.descr → 矩形，其余 Unknown）
CalibBoardKind calibBoardKindFromDescr(const QString& strPlateDescr);
// 20260929 ZJH 按板型的官方建议张数（六边形 / 编码 / 未知 6 张，矩形 15 张）
int calibRecommendedPoseCount(CalibBoardKind eBoard);

// 20260929 ZJH 位姿的 Slant（绕相机 x 轴，前后倾）与 Pan（绕相机 y 轴，左右倾），单位度、取绝对值。
// 与官方例程 evaluate_caltab_sequence_tilt 同一取法：先统一成 'Rp+T','gba','point' 表示，
// 取第 4、5 元，大于 180° 的折回 360 − x。返回 false = 位姿非法
bool calibSlantPanDeg(const HalconCpp::HPose& hoPose, double* pSlantDeg, double* pPanDeg);

// 20260929 ZJH 单张图的采图质量。只对 HALCON 自家板量——编码板走 set_calib_data_observ_points，
// 文档写明这种观测「no contour-based results can be returned」，没有标志点轮廓可量
struct CalibImageQuality {
    int    nPoseIndex = -1;          // 姿态号（= 输入图的下标）
    int    nMarks = 0;               // 检出的标志点个数
    double dMarkDiameterPx = 0.0;    // 标志点平均直径（Feret 最大径，px）；文档 ≥ 20 px
    bool   bGrayMeasured = false;    // 灰度三项量没量：文档的数字都注明 regarding byte images，非 8 位图不量
    double dContrast = 0.0;          // 各标志点跨边缘带内灰度跨度（两端各去 3%）的均值；文档 ≥ 100
    double dLightMax = 0.0;          // 各标志点亮侧灰度（带内 3% 稳健最大值）里最亮的那个；文档 ≤ 240
    double dLightRange = 0.0;        // 各标志点亮侧灰度的稳健极差（3%–97% 分位）；文档 ≤ 45
    int    nOverexposedMarks = 0;    // 亮侧 > 240 的标志点个数
};

// 20260929 ZJH 评估的可选输入。缺省 = 旧行为（不做逐图检查、张数按通用下限提示），旧调用点不必改
struct CalibQualityOptions {
    CalibBoardKind                    eBoard = CalibBoardKind::Unknown;  // 20261031 ZJH 板型，决定官方建议张数
    const QVector<HalconCpp::HImage>* pImages = nullptr;   // 下标 = 姿态号；为空则不做逐图检查
};

// 20260913 ZJH 总评。bUsable 是给界面一个红/绿灯，lstAdvice 才是现场真正要看的东西
struct CalibQualityReport {
    bool                          bValid = false;          // 20261031 ZJH 报告是否有效（读句柄成功）
    QString                       strError;                // 20261031 ZJH 无效时的原因
    double                        dReprojectionPx = 0.0;   // HALCON 的重投影误差，照实带着
    QVector<CalibParamUncertainty> vecUncertainty;         // 20261031 ZJH 各内参的不确定度
    CalibCoverage                 coverage;                // 20261031 ZJH 观测覆盖度与姿态多样性
    bool                          bUsable = false;         // 20261031 ZJH 这套标定能不能用（界面的红绿灯）
    QString                       strVerdict;              // 一句人话
    QStringList                   lstAdvice;               // 具体到动作的改进建议，可能为空
    // 20260929 ZJH 官方采图门槛那一组（只进 lstAdvice，不进 bUsable，理由见上）
    CalibBoardKind                eBoard = CalibBoardKind::Unknown;
    int                           nRecommendedPoses = 6;   // 按板型的官方建议张数
    int                           nSlantOkPoses = 0;       // Slant 落在 29–46° 的姿态数（官方例程：这一段得分 > 0.9）
    int                           nPanOkPoses = 0;         // Pan 落在 29–46° 的姿态数
    QVector<CalibImageQuality>    vecImages;               // 逐图采图质量；编码板或没给图时为空
};

// 20260913 ZJH 从一次已完成的标定里把质量报告读出来。要传 HCalibData 而不是 CalibTable——
// 不确定度与逐姿态观测只在标定句柄里有，落进 calib.json 的只是最终参数。
// 所以本函数只在**刚解完**的那一刻能调，由 CalibSolver 在 solvePlate 末尾顺手取。
// 重投影误差单独当参数传进来而不在这里查：它是 calibrate_cameras 的**返回值**，调用方本来就拿在手上，
// 再去句柄里翻一遍只是多一处会写错的地方
// 20260929 ZJH opt 带板型与原图时，额外按官方门槛逐图查标志点直径 / 对比度 / 过曝 / 均匀度，并按板型提示张数
CalibQualityReport calibAssessQuality(const HalconCpp::HCalibData& calibData,
                                      const QString& strCameraType,
                                      int nImageWidth, int nImageHeight,
                                      const QVector<int>& vecPoseIndices,
                                      double dReprojectionPx,
                                      const CalibQualityOptions& opt = CalibQualityOptions());

// 20260913 ZJH 槽位 → 中文名。界面与报告共用一份，不各写各的
QString calibSlotName(CamParSlot slot);

// 20260929 ZJH 标定图的存储格式检查：文档原文「Calibration images should be saved in an uncompressed format.
// Compression artifacts … when using JPG format … need to be avoided」。求解器只见解码后的像素、不知道文件格式，
// 所以这一条只能在有文件路径的地方（向导）查。返回空 = 没有有损格式；否则一条列出是第几张的建议
QString calibLossyImageAdvice(const QStringList& lstPaths);

}   // namespace quartz::vision
