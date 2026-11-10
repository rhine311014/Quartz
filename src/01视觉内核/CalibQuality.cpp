#include "CalibQuality.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

using namespace HalconCpp;    // 20261031 ZJH 本文件大量用 HALCON 类型，省去命名空间前缀

namespace quartz::vision {
namespace {

const double kNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 算不出相对量时的占位值
constexpr double kPi = 3.14159265358979323846;                 // 20261031 ZJH 圆周率
constexpr double kRadToDeg = 180.0 / kPi;                      // 20261031 ZJH 弧度换角度的系数

// 20260913 ZJH 相对不确定度的分母下限。畸变系数起始就是 0、解出来也可能极小，
// 除下去会得到一个巨大的百分比，界面上一片红反而掩盖了真正有问题的参数——这种情况直接不报相对量
constexpr double kRelativeDenomEps = 1e-12;

// 20260913 ZJH 四角判定用的角区大小（占图宽/高的比例）。取 30% 而不是 25%：
// 标定板本身有物理尺寸，摆到角上时中心点仍在离边缘一段距离处，25% 会把「已经尽力摆到角上」的样本判成没覆盖
constexpr double kCornerBoxRatio = 0.30;

// ---- 门槛。每一条都写清「越界意味着什么」，改数值前先读理由 ----
// 20260913 ZJH HALCON 文档的经验值：重投影误差与 0.1 px 相差很远就说明标定没做好。
// 这里取 0.15 作「可用」上界（留一点余量给成像条件一般的现场），0.5 作「明显不对」的下界
constexpr double kReprojUsablePx = 0.15;
constexpr double kReprojBadPx    = 0.50;  // 20261031 ZJH 重投影误差「明显不对」的下界（px）
// 20260913 ZJH 覆盖度：观测点凸包占图面积不足三成，等于画面大部分区域没有任何观测，
// 那里的畸变是**外插**出来的，不是标出来的
constexpr double kHullUsable = 0.30;
// 20260913 ZJH 姿态多样性：全部姿态的倾角落在 10° 以内，焦距与工作距离在数学上就分不开。
// 这是标定最经典的坑，且症状不是报错而是焦距的 σ 大得离谱
constexpr double kTiltSpreadUsableDeg = 10.0;
// 20260913 ZJH 焦距（或放大倍率）的相对不确定度上界。它直接乘进每一个读数里，
// 1% 就意味着 100 µm 的尺寸有 1 µm 的系统性不确定
constexpr double kFocusRelUsable = 0.01;
constexpr int    kPoseCountUsable = 6;       // 20261031 ZJH 判可用所需的最少姿态数

// ---- 20260929 ZJH 官方采图门槛（26.05 toc_calibration 原文；只出建议，不进 bUsable）----
constexpr double kMarkDiameterMinPx = 20.0;  // 「at least 20 pixels in each image … essential」
constexpr double kContrastMin       = 100.0;  // 「at least 100 gray values (regarding byte images)」
constexpr double kLightMaxGray      = 240.0;  // 「do not exceed 240 … especially not in the neighborhood of the marks」
constexpr double kLightRangeMax     = 45.0;  // 「range of gray values of the light parts … should not exceed 45」
// 20260929 ZJH 倾角推荐段：文档写 30–45°；官方例程的计分在 29–46° 内 > 0.9，这里用例程的边界
constexpr double kTiltRecMinDeg     = 29.0;
constexpr double kTiltRecMaxDeg     = 46.0;  // 20261031 ZJH 倾角推荐段上界（度）
constexpr int    kTiltedPerAxis     = 4;     // 例程：Slant、Pan 各取最好的 4 张计分；文档：六边形板至少 4 张倾斜
constexpr int    kRecPosesHex       = 6;     // 文档：六边形点阵至少 6 张
constexpr int    kRecPosesRect      = 15;    // 文档：矩形点阵至少 15 张
// ---- 20260929 ZJH 量法参数，取自例程 check_calib_image_quality.hdev ----
constexpr double kMarkBandRadius    = 5.5;   // 标志点轮廓膨胀 5.5 px，成一条跨边缘的带，带内同时有亮侧与暗侧
constexpr double kGrayRobustPercent = 3.0;   // min_max_gray 两端各去 3%，挡住个别热点 / 坏点
constexpr int    kMinMarksForStats  = 4;     // 例程：少于 4 个标志点不评
// 20260929 ZJH 过曝标志点占比达到 2% 才提示——本项目取值：单个点压线（例图里见过 241）不值得打扰现场
constexpr double kOverexposedMarkFraction = 0.02;

// 20260929 ZJH 升序后按比例取分位（线性插值）。空表返回 0
double percentileOf(QVector<double> vec, double dFraction) {
    if (vec.isEmpty()) return 0.0;  // 没数据
    std::sort(vec.begin(), vec.end());  // 20261031 ZJH 排序后才能按位置取分位
    const double dPos = std::clamp(dFraction, 0.0, 1.0) * (vec.size() - 1);  // 分位在有序表里的位置
    const int nLo = static_cast<int>(std::floor(dPos));                      // 20261031 ZJH 分位位置的下邻下标
    const int nHi = std::min(nLo + 1, static_cast<int>(vec.size()) - 1);     // 20261031 ZJH 分位位置的上邻下标，不越过末尾
    return vec[nLo] + (vec[nHi] - vec[nLo]) * (dPos - nLo);  // 两邻值之间线性插值
}

// 20260929 ZJH 姿态号列表 → 「1、3、5」（给人看的从 1 数）
QString joinImageNumbers(const QVector<int>& vecPose) {
    QStringList lst;  // 20261031 ZJH 序号文字列表
    // 20260929 ZJH 逐个转成从 1 起的序号
    for (int n : vecPose) lst << QString::number(n + 1);
    return lst.join(QStringLiteral("、"));  // 20261031 ZJH 用顿号连起来
}

// 20260929 ZJH 量一张图的采图质量（量法同官方例程）。返回 false = 这张没法量（标志点太少 / 没有轮廓）
bool measureImageQuality(const HCalibData& calibData, int nPose, const HImage& hoImage, CalibImageQuality* pOut) {
    pOut->nPoseIndex = nPose;                 // 20261031 ZJH 记下姿态号
    // 20260929 ZJH 标志点轮廓只在 find_calib_object 的观测里有
    const HXLDCont hoMarks = calibData.GetCalibDataObservContours("marks", 0, 0, nPose);
    const Hlong nMarks = hoMarks.CountObj();  // 检出的标志点个数
    if (nMarks < kMinMarksForStats) return false;  // 太少不评（例程同）
    pOut->nMarks = static_cast<int>(nMarks);       // 20261031 ZJH 记下标志点个数

    // ---- 直径：填充后的 Feret 最大径取均值（例程 evaluate_caltab_image_marks_diameter）----
    const HRegion hoFilled = hoMarks.GenRegionContourXld("filled");
    HTuple htR1, htC1, htR2, htC2, htDiam;  // 每个标志点的最远两点及其距离
    hoFilled.DiameterRegion(&htR1, &htC1, &htR2, &htC2, &htDiam);  // 20261031 ZJH 量每个标志点的最大直径
    const QVector<double> vecDiam = calibTupleToVec(htDiam);       // 20261031 ZJH 直径列表
    double dSum = 0.0;  // 直径之和
    // 20260929 ZJH 累加求均值
    for (double d : vecDiam) dSum += d;
    pOut->dMarkDiameterPx = vecDiam.isEmpty() ? 0.0 : dSum / vecDiam.size();  // 20261031 ZJH 直径均值，没有点时为 0

    // ---- 灰度三项：只量 8 位图（文档门槛都注明 regarding byte images）----
    HImage hoGray = hoImage;  // 单通道灰度图
    const Hlong nChannels = hoImage.CountChannels()[0].L();  // 通道数
    // 20260929 ZJH 三通道按例程转灰度；其余多通道取第 1 通道（与 find_calib_object 看到的一致）
    if (nChannels == 3) {
        hoGray = hoImage.Rgb1ToGray();                       // 20261031 ZJH 彩色图转灰度
    } else if (nChannels > 1) {  // 20261031 ZJH 其余多通道
        hoGray = hoImage.AccessChannel(1);                   // 20261031 ZJH 取第 1 通道
    }
    // 20260929 ZJH 非 8 位图：直径照报，灰度三项不量
    if (QString::fromUtf8(hoGray.GetImageType()[0].S().Text()) != QLatin1String("byte")) return true;

    // 20260929 ZJH 轮廓线 → 膨胀 5.5 px 成跨边缘的带：带内的稳健极差 = 这个点的对比度，稳健最大值 = 它亮侧的灰度
    //（例程 evaluate_caltab_image_contrast_homogeneity）
    const HRegion hoBand = hoMarks.GenRegionContourXld("margin").DilationCircle(kMarkBandRadius);
    HTuple htMin, htMax, htRange;  // 每个标志点带内的稳健最小 / 最大 / 跨度
    hoBand.MinMaxGray(hoGray, HTuple(kGrayRobustPercent), &htMin, &htMax, &htRange);  // 20261031 ZJH 带内灰度两端各去 3% 求稳健最小、最大与跨度
    const QVector<double> vecMax = calibTupleToVec(htMax);    // 20261031 ZJH 各点亮侧灰度
    const QVector<double> vecRange = calibTupleToVec(htRange);                        // 20261031 ZJH 各点对比度
    if (vecMax.isEmpty() || vecRange.isEmpty()) return true;  // 取不到灰度就只报直径
    double dRangeSum = 0.0;  // 各点对比度之和
    // 20260929 ZJH 对比度取均值（例程同）
    for (double d : vecRange) dRangeSum += d;
    pOut->dContrast = dRangeSum / vecRange.size();  // 20261031 ZJH 对比度均值
    pOut->dLightMax = *std::max_element(vecMax.begin(), vecMax.end());  // 20261031 ZJH 最亮的那个点的亮侧灰度
    // 20260929 ZJH 均匀度用 3%–97% 分位的极差而不是裸 max−min：四百个点取极值，点越多极差越大，
    // 与「板面打光匀不匀」无关；两端各去 3% 与上面 min_max_gray 的稳健口径一致
    pOut->dLightRange = percentileOf(vecMax, 0.97) - percentileOf(vecMax, 0.03);
    // 20260929 ZJH 逐点数亮侧超 240 的
    for (double d : vecMax) {
        if (d > kLightMaxGray) ++pOut->nOverexposedMarks;  // 20261031 ZJH 亮侧超门槛就算一个过曝点
    }
    pOut->bGrayMeasured = true;  // 20261031 ZJH 灰度三项量过了
    return true;  // 量完
}

// 20260913 ZJH 一个姿态的板法向与光轴的夹角（度）。
// 位姿给的是「板坐标系在相机坐标系下」的变换，板平面的法向就是板系的 +Z；
// 变换到相机系要**只取旋转**，所以拿原点与 (0,0,1) 两个点各变换一次再相减——直接变换方向向量会把平移也带进去
bool tiltAngleDeg(const HPose& hoPose, double* pDeg) {
    try {  // 20261031 ZJH HALCON 运算可能抛异常
        const HHomMat3D hoMat = hoPose.PoseToHomMat3d();  // 20261031 ZJH 位姿转成三维齐次变换矩阵
        double dY0 = 0.0, dZ0 = 0.0, dY1 = 0.0, dZ1 = 0.0;  // 20261031 ZJH 两个变换后点的 Y、Z 分量
        const double dX0 = hoMat.AffineTransPoint3d(0.0, 0.0, 0.0, &dY0, &dZ0);  // 20261031 ZJH 板原点变换到相机系
        const double dX1 = hoMat.AffineTransPoint3d(0.0, 0.0, 1.0, &dY1, &dZ1);  // 20261031 ZJH 板系 +Z 上一点变换到相机系
        const double dNx = dX1 - dX0, dNy = dY1 - dY0, dNz = dZ1 - dZ0;          // 20261031 ZJH 两点相减得板法向在相机系里的方向
        const double dLen = std::sqrt(dNx * dNx + dNy * dNy + dNz * dNz);        // 20261031 ZJH 法向长度
        if (!(dLen > 1e-12)) return false;  // 20261031 ZJH 法向退化：算不出夹角
        // 20260913 ZJH 取 |nz|：板正面朝向相机还是背面朝向，倾斜程度是一样的，不该因为法向翻了个面就报 180°
        const double dCos = std::min(1.0, std::fabs(dNz) / dLen);
        *pDeg = std::acos(dCos) * kRadToDeg;  // 20261031 ZJH 夹角换成度
        return true;  // 20261031 ZJH 算出来了
    } catch (HException&) {                   // 20261031 ZJH HALCON 抛异常
        return false;  // 20261031 ZJH 按失败处理
    }
}

}   // namespace

// 20261031 ZJH 内参槽位的中文名，界面与报告共用
QString calibSlotName(CamParSlot slot) {
    switch (slot) {  // 20261031 ZJH 按槽位分派
        case CamParSlot::Focus:          return QCoreApplication::translate("CalibQuality", "焦距");  // 20261031 ZJH 投影型号的首参
        case CamParSlot::Magnification:  return QCoreApplication::translate("CalibQuality", "放大倍率");  // 20261031 ZJH 远心型号的首参
        case CamParSlot::Kappa:          return QCoreApplication::translate("CalibQuality", "畸变系数 κ");  // 20261031 ZJH 除式畸变
        case CamParSlot::K1:             return QCoreApplication::translate("CalibQuality", "径向畸变 K1");  // 20261031 ZJH 多项式径向畸变一阶
        case CamParSlot::K2:             return QCoreApplication::translate("CalibQuality", "径向畸变 K2");  // 20261031 ZJH 多项式径向畸变二阶
        case CamParSlot::K3:             return QCoreApplication::translate("CalibQuality", "径向畸变 K3");  // 20261031 ZJH 多项式径向畸变三阶
        case CamParSlot::P1:             return QCoreApplication::translate("CalibQuality", "切向畸变 P1");  // 20261031 ZJH 切向畸变一
        case CamParSlot::P2:             return QCoreApplication::translate("CalibQuality", "切向畸变 P2");  // 20261031 ZJH 切向畸变二
        case CamParSlot::ImagePlaneDist: return QCoreApplication::translate("CalibQuality", "像面距");      // 20261031 ZJH 倾斜型号的像面到透镜距离
        case CamParSlot::Tilt:           return QCoreApplication::translate("CalibQuality", "像面倾角");     // 20261031 ZJH 像面倾斜
        case CamParSlot::Rot:            return QCoreApplication::translate("CalibQuality", "像面旋转角");    // 20261031 ZJH 像面旋转
        case CamParSlot::Sx:             return QCoreApplication::translate("CalibQuality", "像元宽 Sx");   // 20261031 ZJH 像元宽
        case CamParSlot::Sy:             return QCoreApplication::translate("CalibQuality", "像元高 Sy");   // 20261031 ZJH 像元高
        case CamParSlot::Cx:             return QCoreApplication::translate("CalibQuality", "主点列 Cx");   // 20261031 ZJH 主点列
        case CamParSlot::Cy:             return QCoreApplication::translate("CalibQuality", "主点行 Cy");   // 20261031 ZJH 主点行
        case CamParSlot::ImageWidth:     return QCoreApplication::translate("CalibQuality", "图宽");       // 20261031 ZJH 图宽
        case CamParSlot::ImageHeight:    return QCoreApplication::translate("CalibQuality", "图高");       // 20261031 ZJH 图高
    }
    return QCoreApplication::translate("CalibQuality", "未知参数");  // 20261031 ZJH 枚举值越界时的兜底
}

// 20261031 ZJH 查标定图的存储格式，有有损压缩格式时给一条列出图号的建议，全无损返回空串
QString calibLossyImageAdvice(const QStringList& lstPaths) {
    // 20260929 ZJH 常见的有损格式：JPEG 各种扩展名、JPEG 2000、WebP（后两者也可无损，但现场存出来的多半是有损档）
    static const QStringList s_lstLossy = {QStringLiteral(".jpg"), QStringLiteral(".jpeg"), QStringLiteral(".jpe"),
                                           QStringLiteral(".jfif"), QStringLiteral(".jp2"), QStringLiteral(".webp")};
    QVector<int> vecLossy;  // 有损格式的图序号（0 基）
    // 20260929 ZJH 逐个看扩展名（不分大小写）
    for (int i = 0; i < lstPaths.size(); ++i) {
        const QString strLower = lstPaths[i].trimmed().toLower();  // 20261031 ZJH 小写后的路径
        for (const QString& strExt : s_lstLossy) {                 // 20261031 ZJH 逐个比对有损扩展名
            if (strLower.endsWith(strExt)) { vecLossy << i; break; }  // 20261031 ZJH 命中就记下图号，不再比
        }
    }
    if (vecLossy.isEmpty()) return QString();  // 全是无损格式
    return QStringLiteral("第 %1 张是 JPG 这类有损压缩格式：官方要求标定图存无压缩格式（PNG / TIFF / BMP），"  // 20261031 ZJH 建议重拍成无损格式，并列出是第几张
                          "压缩伪影会直接挪动标志点边缘——相机端改存无损格式后重拍")
        .arg(joinImageNumbers(vecLossy));
}

// 20261031 ZJH 由板描述文件扩展名判板型
CalibBoardKind calibBoardKindFromDescr(const QString& strPlateDescr) {
    const QString strLower = strPlateDescr.trimmed().toLower();  // 扩展名不分大小写
    // 20260929 ZJH .cpd = 六边形点阵（create_caltab 生成）；.descr = 矩形点阵（gen_caltab 生成）
    if (strLower.endsWith(QLatin1String(".cpd"))) return CalibBoardKind::HexDots;
    if (strLower.endsWith(QLatin1String(".descr"))) return CalibBoardKind::RectDots;  // 20261031 ZJH 矩形点阵板
    return CalibBoardKind::Unknown;  // 认不出：按通用下限
}

// 20261031 ZJH 按板型给官方建议的张数
int calibRecommendedPoseCount(CalibBoardKind eBoard) {
    // 20260929 ZJH 只有矩形点阵要 15 张（标志点只有几十个，每张贡献的观测少）；其余按 6 张
    // 20261107 ZJH 无码规则板同理（整块板要在图内、点数几十个）：也按 15 张
    return (eBoard == CalibBoardKind::RectDots || eBoard == CalibBoardKind::GridBoard) ? kRecPosesRect : kRecPosesHex;
}

// 20261031 ZJH 位姿的前后倾（Slant）与左右倾（Pan）角度，单位度、取绝对值，位姿非法返回假
bool calibSlantPanDeg(const HPose& hoPose, double* pSlantDeg, double* pPanDeg) {
    try {  // 20261031 ZJH 位姿转换可能抛异常
        // 20260929 ZJH 统一成 gba 表示再取角：别的表示码下第 4、5 元不是「绕 x、绕 y」
        const HTuple htPose = hoPose.ConvertPoseType("Rp+T", "gba", "point").ConvertToTuple();
        if (htPose.Length() < 7) return false;  // 不是 7 元位姿
        // 20260929 ZJH 例程取法：0–360° 里大于 180 的折回 360 − x，再取绝对值
        auto fold = [](double dDeg) { return std::fabs(dDeg > 180.0 ? 360.0 - dDeg : dDeg); };
        if (pSlantDeg) *pSlantDeg = fold(htPose[3].D());  // 绕相机 x 轴：前后倾
        if (pPanDeg) *pPanDeg = fold(htPose[4].D());      // 绕相机 y 轴：左右倾
        return true;   // 20261031 ZJH 算出来了
    } catch (HException&) {  // 20261031 ZJH HALCON 抛异常
        return false;  // 位姿非法
    }
}

// 20261031 ZJH 从刚解完的标定句柄里读出质量报告：参数不确定度、覆盖度、姿态多样性、逐图采图质量与建议
CalibQualityReport calibAssessQuality(const HCalibData& calibData, const QString& strCameraType,
                                      int nImageWidth, int nImageHeight,
                                      const QVector<int>& vecPoseIndices, double dReprojectionPx,
                                      const CalibQualityOptions& opt) {
    CalibQualityReport rep;  // 20261031 ZJH 报告，缺省为无效
    rep.dReprojectionPx = dReprojectionPx;  // 20261031 ZJH 重投影误差照实带上
    rep.eBoard = opt.eBoard;                                        // 20260929 ZJH 板型照实带回，界面要按它说话
    rep.nRecommendedPoses = calibRecommendedPoseCount(opt.eBoard);  // 按板型的官方建议张数
    const QVector<CamParSlot>& vecSlots = calibCamParSlots(strCameraType);  // 20261031 ZJH 该型号的内参槽位表
    if (vecSlots.isEmpty()) {  // 20261031 ZJH 型号不认识
        // 20261031 ZJH 报出型号名
        rep.strError = QCoreApplication::translate("CalibQuality", "未知镜头型号：%1").arg(strCameraType);
        return rep;            // 20261031 ZJH 返回无效报告
    }
    if (nImageWidth <= 0 || nImageHeight <= 0) {  // 20261031 ZJH 图幅非法
        // 20261031 ZJH 报出收到的图幅
        rep.strError = QCoreApplication::translate("CalibQuality", "图像尺寸非法 %1×%2").arg(nImageWidth).arg(nImageHeight);
        return rep;  // 20261031 ZJH 返回无效报告
    }
    if (vecPoseIndices.isEmpty()) {  // 20261031 ZJH 没有姿态
        rep.strError = QCoreApplication::translate("CalibQuality", "没有可评估的姿态");  // 20261031 ZJH 报出原因
        return rep;                  // 20261031 ZJH 返回无效报告
    }

    try {  // 20261031 ZJH HALCON 运算可能抛异常，统一在末尾接住
        // ---- ① 参数不确定度 ----
        const HTuple htParams = calibData.GetCalibData(HString("camera"), HTuple(0), HTuple("params"));
        const HTuple htDev = calibData.GetCalibData(HString("camera"), HTuple(0), HTuple("params_deviations"));  // 20261031 ZJH 各内参的标准差
        QString strTypeBack;  // 20261031 ZJH 句柄里读回的型号名
        QVector<double> vecValues;  // 20261031 ZJH 内参数值部分
        if (!calibSplitCamParTuple(htParams, &strTypeBack, &vecValues)) {  // 20261031 ZJH 拆不开：内参格式不对
            // 20261031 ZJH 报出内参长度
            rep.strError = QCoreApplication::translate("CalibQuality", "内参格式不认识（长度 %1）").arg(htParams.Length());
            return rep;             // 20261031 ZJH 返回无效报告
        }
        const QVector<double> vecSigma = calibTupleToVec(htDev);  // 20261031 ZJH 标准差数组
        // 20260913 ZJH **实测得到、文档没写的一条**：params_deviations 比 params 短 2 项——
        // HALCON 不给末尾的 ImageWidth / ImageHeight 出标准差（它们是常量，不是被估计出来的）。
        // 实测除式 8 个参数给 6 个 σ、多项式 12 个给 10 个，正好差末尾那两项；
        // 而所有 14 种型号的槽位表都以 ImageWidth, ImageHeight 收尾，所以按**前缀对齐**是安全的。
        // 这里把「短 2 项」与「等长」两种都接受、其余长度一律报错：长度对不上时**绝不按短的那个截断**——
        // 截断会让后面每个 σ 都配错参数名，报告看着完整、每一行都是错的
        const qsizetype nSlots = vecSlots.size();   // 20260929 ZJH 该型号内参的槽位数；与容器同型不收窄
        const bool bTrimmed = (vecSigma.size() == nSlots - 2);  // 20261031 ZJH 标准差少了末尾图宽图高两项
        const bool bFull = (vecSigma.size() == nSlots);         // 20261031 ZJH 标准差与内参等长
        if (vecValues.size() != nSlots || (!bTrimmed && !bFull)) {  // 20261031 ZJH 内参长度不对，或标准差长度两种都不是
            // 20261031 ZJH 报出型号应有的内参个数与实得的数值、标准差个数
            rep.strError = QCoreApplication::translate("CalibQuality", "型号 %1 应有 %2 个内参，实得数值 %3 个、标准差 %4 个"
                                          "（标准差应为 %2 或 %5 个）")
                               .arg(strCameraType).arg(nSlots)
                               .arg(vecValues.size()).arg(vecSigma.size()).arg(nSlots - 2);
            return rep;  // 20261031 ZJH 返回无效报告
        }
        for (int i = 0; i < nSlots; ++i) {  // 20261031 ZJH 逐个槽位配上名字、值与标准差
            CalibParamUncertainty u;        // 20261031 ZJH 一个参数的不确定度
            u.slot = vecSlots[i];           // 20261031 ZJH 槽位
            u.strName = calibSlotName(u.slot);  // 20261031 ZJH 中文名
            u.dValue = vecValues[i];            // 20261031 ZJH 估计值
            // 20260913 ZJH 越过 σ 表末尾的槽位（图宽图高）取 0：它们本来就不是估计量
            u.dSigma = (i < vecSigma.size()) ? vecSigma[i] : 0.0;
            // 20260913 ZJH σ 为 0 = 这个参数没参与优化（文档里标 * 的固定项 Sy，以及图宽图高这种常量）
            u.bEstimated = (u.dSigma > 0.0);
            // 20261031 ZJH 相对不确定度：值不接近 0 且参与了估计才算，否则置 NaN
            u.dRelative = (std::fabs(u.dValue) > kRelativeDenomEps && u.bEstimated)
                              ? u.dSigma / std::fabs(u.dValue) : kNaN;
            rep.vecUncertainty.push_back(u);  // 20261031 ZJH 收进报告
        }

        // ---- ② 覆盖度与姿态多样性 ----
        HTuple htAllRow, htAllCol;  // 20261031 ZJH 全部姿态观测点的行列坐标（取整），求凸包用
        double dTiltMin = 1e9, dTiltMax = -1e9;  // 20261031 ZJH 倾角的最小值与最大值
        int nTiltCount = 0;                      // 20261031 ZJH 算得出倾角的姿态数
        const double dCornerH = nImageHeight * kCornerBoxRatio;  // 20261031 ZJH 角区高度
        const double dCornerW = nImageWidth * kCornerBoxRatio;   // 20261031 ZJH 角区宽度
        bool arrCorner[4] = {false, false, false, false};   // 左上、右上、左下、右下
        for (int nIdx : vecPoseIndices) {                   // 20261031 ZJH 逐个参与标定的姿态
            HTuple htRow, htCol, htIndex, htPose;           // 20261031 ZJH 这个姿态的观测行列、标志点序号与位姿
            calibData.GetCalibDataObservPoints(0, 0, nIdx, &htRow, &htCol, &htIndex, &htPose);  // 20261031 ZJH 取这个姿态的观测点与初始位姿
            const QVector<double> vecRow = calibTupleToVec(htRow);             // 20261031 ZJH 观测行坐标
            const QVector<double> vecCol = calibTupleToVec(htCol);             // 20261031 ZJH 观测列坐标
            const qsizetype nCount = std::min(vecRow.size(), vecCol.size());   // 20260929 ZJH 行列两组取短的那组
            for (qsizetype k = 0; k < nCount; ++k) {  // 20261031 ZJH 逐个观测点
                const double dR = vecRow[k], dC = vecCol[k];                   // 20261031 ZJH 当前点的行列
                htAllRow.Append(HTuple(static_cast<Hlong>(std::lround(dR))));  // 20261031 ZJH 行取整收进全部点
                htAllCol.Append(HTuple(static_cast<Hlong>(std::lround(dC))));  // 20261031 ZJH 列取整收进全部点
                const bool bTop = dR < dCornerH, bBottom = dR > nImageHeight - dCornerH;  // 20261031 ZJH 是否落在上方或下方角区
                const bool bLeft = dC < dCornerW, bRight = dC > nImageWidth - dCornerW;   // 20261031 ZJH 是否落在左侧或右侧角区
                if (bTop && bLeft) arrCorner[0] = true;                        // 20261031 ZJH 左上角有点
                if (bTop && bRight) arrCorner[1] = true;                       // 20261031 ZJH 右上角有点
                if (bBottom && bLeft) arrCorner[2] = true;                     // 20261031 ZJH 左下角有点
                if (bBottom && bRight) arrCorner[3] = true;                    // 20261031 ZJH 右下角有点
            }
            rep.coverage.nTotalPoints += static_cast<int>(nCount);   // 20260929 ZJH 报告字段是 int；每张板几十到几百个点
            // 20260913 ZJH 倾角用观测自带的位姿（find_calib_object 给的那个）而不是标定后精化的位姿：
            // 这里要的只是「姿态摆得散不散」，两者差别远小于这个判据的分辨率，而这一路只要一次调用
            double dDeg = 0.0;  // 20261031 ZJH 这个姿态的倾角（度）
            if (tiltAngleDeg(HPose(htPose), &dDeg)) {  // 20261031 ZJH 算得出倾角才计入
                dTiltMin = std::min(dTiltMin, dDeg);   // 20261031 ZJH 更新最小倾角
                dTiltMax = std::max(dTiltMax, dDeg);   // 20261031 ZJH 更新最大倾角
                ++nTiltCount;                 // 20261031 ZJH 算得出倾角的姿态又多一个
            }
            // 20260929 ZJH 官方例程把倾斜拆成 Slant（绕 x）与 Pan（绕 y）分开计分——「往不同方向倾」落到数上就是这个
            double dSlant = 0.0, dPan = 0.0;  // 这张的前后倾 / 左右倾（度）
            if (calibSlantPanDeg(HPose(htPose), &dSlant, &dPan)) {  // 20261031 ZJH 算得出前后倾与左右倾才计分
                if (dSlant >= kTiltRecMinDeg && dSlant <= kTiltRecMaxDeg) ++rep.nSlantOkPoses;  // 前后倾落在推荐段
                if (dPan >= kTiltRecMinDeg && dPan <= kTiltRecMaxDeg) ++rep.nPanOkPoses;        // 左右倾落在推荐段
            }
        }
        rep.coverage.nPoseCount = static_cast<int>(vecPoseIndices.size());   // 20260929 ZJH 报告字段是 int；位姿数几十张
        for (bool b : arrCorner) {  // 20261031 ZJH 数有几个角区有点
            if (b) ++rep.coverage.nCornerQuadrantsHit;                       // 20261031 ZJH 有点就加一
        }
        if (nTiltCount > 0) {       // 20261031 ZJH 至少有一个倾角才填
            rep.coverage.dTiltMinDeg = dTiltMin;  // 20261031 ZJH 最小倾角
            rep.coverage.dTiltMaxDeg = dTiltMax;  // 20261031 ZJH 最大倾角
            rep.coverage.dTiltSpreadDeg = dTiltMax - dTiltMin;  // 20261031 ZJH 倾角跨度，姿态多样性的判据
        }
        if (htAllRow.Length() >= 3) {             // 20261031 ZJH 至少 3 个点才围得出面积
            // 20260913 ZJH 凸包而不是外接矩形：外接矩形会把「只沿对角线摆了几张」判成满覆盖，
            // 而那条对角线两侧的大片区域其实一个观测都没有
            HRegion hoPts;
            hoPts.GenRegionPoints(htAllRow, htAllCol);  // 20261031 ZJH 全部观测点生成点区域
            const HRegion hoHull = hoPts.ShapeTrans(HString("convex"));  // 20261031 ZJH 取凸包
            const double dArea = static_cast<double>(hoHull.Area()[0].D());  // 20261031 ZJH 凸包面积（像素）
            rep.coverage.dHullRatio = dArea / (static_cast<double>(nImageWidth) * nImageHeight);  // 20261031 ZJH 凸包占图面积的比例
        }

        // ---- ②b 20260929 ZJH 逐图采图质量（官方门槛，只出建议）----
        if (opt.pImages) {  // 20261031 ZJH 给了原图才做逐图检查
            // 20260929 ZJH 参与标定的姿态逐张量；图下标越界（调用方给错）就跳过这一张
            for (int nIdx : vecPoseIndices) {
                if (nIdx < 0 || nIdx >= opt.pImages->size()) continue;  // 20261031 ZJH 图下标越界：跳过
                CalibImageQuality q;  // 这张的量值
                try {                 // 20261031 ZJH 量一张图可能抛异常
                    if (measureImageQuality(calibData, nIdx, (*opt.pImages)[nIdx], &q)) rep.vecImages.push_back(q);  // 20261031 ZJH 量得出来才收进报告
                } catch (HException&) {  // 20261031 ZJH 取不到标志点轮廓
                    // 20260929 ZJH 取不到标志点轮廓（观测是 set_calib_data_observ_points 写进去的）：这张不评，
                    // 不让整份报告跟着失败——采图检查是锦上添花，不能反过来挡住标定结果
                }
            }
        }

        // ---- ③ 结论与建议 ----
        // 20260913 ZJH 建议按「最该先做的排前面」给，不是按检查顺序给：现场只会照着第一条动手
        double dFocusRel = kNaN;  // 20261031 ZJH 焦距或放大倍率的相对不确定度
        for (const CalibParamUncertainty& u : rep.vecUncertainty) {  // 20261031 ZJH 找焦距或放大倍率那一项
            if (u.slot == CamParSlot::Focus || u.slot == CamParSlot::Magnification) { dFocusRel = u.dRelative; break; }  // 20261031 ZJH 找到就记下并停
        }
        if (rep.dReprojectionPx > kReprojBadPx) {                    // 20261031 ZJH 重投影误差明显不对
            // 20261031 ZJH 建议先核对板描述文件与板规格，再看清晰度与反光
            rep.lstAdvice << QCoreApplication::translate("CalibQuality", "重投影误差 %1 px 远超经验值 0.1 px：先确认板描述文件与手上这块板"
                                            "确实是同一规格，再看图是否清晰、有无反光")
                                 .arg(rep.dReprojectionPx, 0, 'g', 3);
        }
        // 20260929 ZJH 倾斜两条合并着说：跨度太小（会进 bUsable 的那条）优先；否则再看官方的「两个方向各 4 张」。
        // 倾角推荐值由 20–30° 改为文档原文的 30–45°
        const bool bTiltAxisShort = rep.nSlantOkPoses < kTiltedPerAxis || rep.nPanOkPoses < kTiltedPerAxis;  // 20261031 ZJH 前后倾或左右倾的合格张数不够 4 张
        if (rep.coverage.dTiltSpreadDeg < kTiltSpreadUsableDeg) {  // 20261031 ZJH 倾角跨度太小
            // 20261031 ZJH 建议把板明显斜过来补拍
            rep.lstAdvice << QCoreApplication::translate("CalibQuality", "所有姿态的倾角都挤在 %1° 以内：把板明显斜过来（前后、左右各倾 30–45°，"
                                            "两个方向各至少 4 张）再补拍，否则焦距与工作距离在数学上分不开")
                                 .arg(rep.coverage.dTiltSpreadDeg, 0, 'g', 3);
        } else if (bTiltAxisShort) {  // 20261031 ZJH 跨度够但某个方向的倾斜张数不够
            // 20261031 ZJH 报出两个方向各几张，建议补拍斜着的
            rep.lstAdvice << QCoreApplication::translate("CalibQuality", "前后倾（绕水平轴）落在 30–45° 的姿态 %1 张、左右倾（绕竖直轴）%2 张，"
                                            "官方建议两个方向各至少 4 张：补拍几张明显斜过来的；"
                                            "景深不够斜不到这么多时，至少斜到装置允许的最大角")
                                 .arg(rep.nSlantOkPoses).arg(rep.nPanOkPoses);
        }
        if (rep.coverage.dHullRatio < kHullUsable || rep.coverage.nCornerQuadrantsHit < 3) {  // 20261031 ZJH 覆盖不足或角区覆盖少于 3 个
            // 20261029 ZJH 全仓审核 A2-16：百分号只写一个——arg / translate 都不处理 %%，原来界面上显示「35.0%%」（本文件另三处同改）
            rep.lstAdvice << QCoreApplication::translate("CalibQuality", "观测只盖住画面的 %1%、四个角覆盖到 %2 个：把板挪到画面四角与边缘"
                                            "各拍一张，边缘的畸变现在是外插出来的，没有观测支撑")
                                 .arg(rep.coverage.dHullRatio * 100.0, 0, 'f', 1)
                                 .arg(rep.coverage.nCornerQuadrantsHit);
        }
        if (std::isfinite(dFocusRel) && dFocusRel > kFocusRelUsable) {  // 20261031 ZJH 焦距相对不确定度超上界
            // 20261029 ZJH 全仓审核 A2-16：百分号只写一个（同上）
            rep.lstAdvice << QCoreApplication::translate("CalibQuality", "焦距/放大倍率的相对不确定度 %1%：它直接乘进每一个读数，"
                                            "增加姿态数与倾角差异是唯一有效的办法")
                                 .arg(dFocusRel * 100.0, 0, 'f', 2);
        }
        // 20260929 ZJH 张数按板型说官方数字（原来一律「建议拍到 10–15 张」）；门槛 kPoseCountUsable 仍只管 bUsable
        if (rep.coverage.nPoseCount < rep.nRecommendedPoses) {  // 20261031 ZJH 姿态数不到建议张数
            QString strBoard;  // 板型那半句
            switch (rep.eBoard) {  // 20261031 ZJH 按板型说官方张数
                // 20261031 ZJH 矩形点阵板
                case CalibBoardKind::RectDots:     strBoard = QStringLiteral("矩形点阵板（.descr）官方建议至少 15 张"); break;
                // 20261031 ZJH 六边形点阵板
                case CalibBoardKind::HexDots:      strBoard = QStringLiteral("六边形点阵板（.cpd）官方建议至少 6 张、其中至少 4 张倾斜"); break;
                // 20261031 ZJH 编码棋盘格
                case CalibBoardKind::CodedChecker: strBoard = QStringLiteral("编码棋盘格参照六边形板：至少 6 张、其中至少 4 张倾斜"); break;
                // 20261107 ZJH 无码规则板（棋盘格 / 圆点阵列）
                case CalibBoardKind::GridBoard:    strBoard = QStringLiteral("棋盘格 / 圆点阵列参照矩形点阵板：至少 15 张，整块板都要在图内"); break;
                // 20261031 ZJH 没说板型
                case CalibBoardKind::Unknown:      strBoard = QStringLiteral("官方建议六边形点阵板至少 6 张、矩形点阵板至少 15 张"); break;
            }
            rep.lstAdvice << QCoreApplication::translate("CalibQuality", "只有 %1 个姿态：%2").arg(rep.coverage.nPoseCount).arg(strBoard);  // 20261031 ZJH 报出姿态数与板型建议
        }

        // 20260929 ZJH 逐图那几项：同一种毛病合成一条、列出是第几张，现场照着编号补拍
        QVector<int> vecSmall, vecLowContrast, vecOver, vecUneven, vecNonByte;  // 各毛病涉及的姿态号
        double dDiamLo = std::numeric_limits<double>::max(), dDiamHi = 0.0;   // 偏小的那几张的直径范围
        double dContrastLo = std::numeric_limits<double>::max();              // 最低对比度
        double dRangeHi = 0.0;                                                // 最大亮度跨度
        int    nOverMax = 0;                                                  // 单张最多的过曝点数
        // 20260929 ZJH 逐张归类
        for (const CalibImageQuality& q : rep.vecImages) {                    // 20261031 ZJH 每张对照门槛，把姿态号记进对应毛病的表
            if (q.dMarkDiameterPx < kMarkDiameterMinPx) {                     // 20261031 ZJH 标志点偏小
                vecSmall << q.nPoseIndex;  // 20261031 ZJH 记下图号
                dDiamLo = std::min(dDiamLo, q.dMarkDiameterPx);               // 20261031 ZJH 更新最小直径
                dDiamHi = std::max(dDiamHi, q.dMarkDiameterPx);               // 20261031 ZJH 更新最大直径
            }
            // 20260929 ZJH 非 8 位图灰度没量，单独提一句，不参与下面三项
            if (!q.bGrayMeasured) { vecNonByte << q.nPoseIndex; continue; }
            if (q.dContrast < kContrastMin) {  // 20261031 ZJH 对比度不够
                vecLowContrast << q.nPoseIndex;  // 20261031 ZJH 记下图号
                dContrastLo = std::min(dContrastLo, q.dContrast);  // 20261031 ZJH 更新最低对比度
            }
            // 20260929 ZJH 过曝点占到 2% 才算这张过曝（单个点压线不打扰现场）
            if (q.nOverexposedMarks > 0 && q.nOverexposedMarks >= kOverexposedMarkFraction * q.nMarks) {
                vecOver << q.nPoseIndex;  // 20261031 ZJH 记下图号
                nOverMax = std::max(nOverMax, q.nOverexposedMarks);  // 20261031 ZJH 更新单张最多过曝点数
            }
            if (q.dLightRange > kLightRangeMax) {                    // 20261031 ZJH 亮度不均
                vecUneven << q.nPoseIndex;  // 20261031 ZJH 记下图号
                dRangeHi = std::max(dRangeHi, q.dLightRange);        // 20261031 ZJH 更新最大亮度跨度
            }
        }
        if (!vecSmall.isEmpty()) {  // 20261031 ZJH 有标志点偏小的图
            // 20260929 ZJH 只有一张时报一个数，多张报范围
            const QString strDiam = (vecSmall.size() == 1 || dDiamHi - dDiamLo < 0.05)
                ? QStringLiteral("%1").arg(dDiamLo, 0, 'f', 1)
                : QStringLiteral("%1–%2").arg(dDiamLo, 0, 'f', 1).arg(dDiamHi, 0, 'f', 1);
            // 20261031 ZJH 报出图号与直径，建议拉近板、换大点的板或提高分辨率
            rep.lstAdvice << QCoreApplication::translate("CalibQuality", "第 %1 张：标志点平均直径 %2 px，官方要求每张 ≥ 20 px（文档称这一条是标定成功的必要条件）："
                                            "把板拉近、换标志点更大的板，或提高分辨率")
                                 .arg(joinImageNumbers(vecSmall), strDiam);
        }
        if (!vecOver.isEmpty()) {  // 20261031 ZJH 有过曝的图
            // 20261031 ZJH 报出图号与过曝点数，建议降低曝光或避开反光
            rep.lstAdvice << QCoreApplication::translate("CalibQuality", "第 %1 张：标志点周围过曝（亮侧灰度 > 240，单张最多 %2 个点）：降低曝光或光源亮度、避开反光——"
                                            "文档要求板面亮处不超过 240，标志点附近尤其不能")
                                 .arg(joinImageNumbers(vecOver)).arg(nOverMax);
        }
        if (!vecLowContrast.isEmpty()) {  // 20261031 ZJH 有对比度不够的图
            // 20261031 ZJH 报出图号与最低对比度，建议加亮光源
            rep.lstAdvice << QCoreApplication::translate("CalibQuality", "第 %1 张：标志点对比度最低只有 %2 灰度（官方建议 ≥ 100）：加亮光源或加大曝光 / 增益；"
                                            "文档明确不要靠事后预处理去拉对比度")
                                 .arg(joinImageNumbers(vecLowContrast)).arg(dContrastLo, 0, 'f', 0);
        }
        if (!vecUneven.isEmpty()) {  // 20261031 ZJH 有亮度不均的图
            // 20261031 ZJH 报出图号与最大跨度，建议把打光做匀
            rep.lstAdvice << QCoreApplication::translate("CalibQuality", "第 %1 张：板面亮度不均（各标志点亮侧灰度跨度最大 %2，官方经验值 ≤ 45）：把打光做匀、避开反光")
                                 .arg(joinImageNumbers(vecUneven)).arg(dRangeHi, 0, 'f', 0);
        }
        if (!vecNonByte.isEmpty()) {  // 20261031 ZJH 有非 8 位图
            // 20261031 ZJH 报出哪几张没量灰度三项
            rep.lstAdvice << QCoreApplication::translate("CalibQuality", "第 %1 张不是 8 位图：对比度、过曝、均匀度没有查（官方门槛按 8 位图给出）")
                                 .arg(joinImageNumbers(vecNonByte));
        }

        // 20261031 ZJH 可用的条件：重投影、覆盖、角区、倾角跨度、姿态数、焦距不确定度全部达标
        rep.bUsable = rep.dReprojectionPx <= kReprojUsablePx
                      && rep.coverage.dHullRatio >= kHullUsable
                      && rep.coverage.nCornerQuadrantsHit >= 3
                      && rep.coverage.dTiltSpreadDeg >= kTiltSpreadUsableDeg
                      && rep.coverage.nPoseCount >= kPoseCountUsable
                      && (!std::isfinite(dFocusRel) || dFocusRel <= kFocusRelUsable);
        // 20260913 ZJH 结论里**必须带上重投影误差这个数**：现场会把它抄进验收单，
        // 只给「可用/不可用」没法留档
        // 20260929 ZJH 可用但仍有采图建议时在结论里点一句：采图门槛不进 bUsable，别让绿灯把建议藏起来
        // 20261029 ZJH 全仓审核 A2-16：两句结论里的覆盖率百分号只写一个（同上）
        rep.strVerdict = rep.bUsable  // 20261031 ZJH 按是否可用给出一句结论
            ? QCoreApplication::translate("CalibQuality", "标定可用：重投影 %1 px，%2 个姿态，覆盖 %3%，倾角跨度 %4°")
                  .arg(rep.dReprojectionPx, 0, 'g', 3).arg(rep.coverage.nPoseCount)
                  .arg(rep.coverage.dHullRatio * 100.0, 0, 'f', 1)
                  .arg(rep.coverage.dTiltSpreadDeg, 0, 'g', 3)
              + (rep.lstAdvice.isEmpty() ? QString()
                                         : QCoreApplication::translate("CalibQuality", "；另有 %1 条采图建议，见下方").arg(rep.lstAdvice.size()))
            : QCoreApplication::translate("CalibQuality", "标定不达标：重投影 %1 px，%2 个姿态，覆盖 %3%，倾角跨度 %4°；见下方 %5 条建议")
                  .arg(rep.dReprojectionPx, 0, 'g', 3).arg(rep.coverage.nPoseCount)
                  .arg(rep.coverage.dHullRatio * 100.0, 0, 'f', 1)
                  .arg(rep.coverage.dTiltSpreadDeg, 0, 'g', 3)
                  .arg(rep.lstAdvice.size());
        rep.bValid = true;  // 20261031 ZJH 报告有效
        return rep;         // 20261031 ZJH 返回报告
    } catch (HException& e) {  // 20261031 ZJH HALCON 抛了异常
        // 20261031 ZJH 报出 HALCON 原文
        rep.strError = QCoreApplication::translate("CalibQuality", "质量评估失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return rep;         // 20261031 ZJH 返回无效报告
    }
}

}   // namespace quartz::vision
