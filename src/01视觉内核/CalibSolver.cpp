#include "CalibSolver.h"
#include "PathExpand.h"
#include "CalibPlateFiles.h"   // 20261108 ZJH T3：板描述文件路径走内置映射（calibResolvePlateDescr）
#include <QHash>
#include <QFileInfo>
#include <QDir>               // 20261107 ZJH T2：Halcon 风格圆点板的 .descr 缓存目录
#include <QFile>              // 20261107 ZJH T2：生成 .descr 先写临时名再改名
#include <QThread>            // 20261107 ZJH T2：缓存临时名带线程号（两条线程同时生成不撞名）
#include <algorithm>
#include <vector>   // 20261107 ZJH 圆心透视校正的点列
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

using namespace HalconCpp;    // 20261031 ZJH 本文件大量用 HALCON 类型，省去命名空间前缀

namespace quartz::vision {
namespace {

constexpr double kMeterPerMm = 0.001;  // 20261031 ZJH 毫米换米的系数
constexpr double kMeterPerUm = 1.0e-6;  // 20261031 ZJH 微米换米的系数
// 20260913 ZJH 标定至少要 3 个姿态。低于这个数，内参与位姿在数学上分不开（同一组观测既可以解释成
// 「镜头畸变大」也可以解释成「板放歪了」），HALCON 未必报错，但解出来的参数没有意义
constexpr int kMinPoses = 3;

// 20260913 ZJH 起始内参：按槽位表逐槽填。**不硬编码任何型号的下标**——
// HALCON 的 gen_cam_par_area_scan_* 只是 HDevelop 的过程（procedures/ 目录里），
// 库里没有对应的算子，C++ 侧只能自己拼；拼错顺序不会报错，只会让标定发散或静默错位，
// 所以这里走 calibCamParSlots() 这份从文档抄来、并有单测对照的表
double slotStartValue(CamParSlot slot, const CalibCameraSetup& setup, int nWidth, int nHeight) {
    switch (slot) {  // 20261031 ZJH 按槽位给起始值
        case CamParSlot::Focus:         return setup.dFocusMm * kMeterPerMm;  // 20261031 ZJH 焦距由毫米换成米
        case CamParSlot::Magnification: return setup.dMagnification;          // 20261031 ZJH 放大倍率无量纲，原样用
        // 20260913 ZJH 畸变系数起始一律 0：HALCON 文档推荐从「无畸变」出发，让优化自己找
        case CamParSlot::Kappa:
        case CamParSlot::K1:  // 20261031 ZJH 多项式径向畸变一阶
        case CamParSlot::K2:  // 20261031 ZJH 多项式径向畸变二阶
        case CamParSlot::K3:  // 20261031 ZJH 多项式径向畸变三阶
        case CamParSlot::P1:  // 20261031 ZJH 切向畸变一
        case CamParSlot::P2:            return 0.0;  // 20261031 ZJH 切向畸变二，以上畸变系数都从 0 起
        // 20260913 ZJH 像面到透镜的距离，起始取焦距（HALCON 文档的推荐）。注意物侧远心 + 倾斜型号
        // 的首参是放大倍率、tuple 里没有 Focus 槽，但这一槽仍要一个长度值——所以 setup 里两个字段都留着
        case CamParSlot::ImagePlaneDist: return setup.dFocusMm * kMeterPerMm;
        case CamParSlot::Tilt:  // 20261031 ZJH 像面倾斜角
        case CamParSlot::Rot:           return 0.0;                          // 起始按「没倾斜」
        case CamParSlot::Sx:    // 20261031 ZJH 像元宽
        case CamParSlot::Sy:            return setup.dPixelSizeUm * kMeterPerUm;  // 20261031 ZJH 像元高，由微米换成米
        // 20260913 ZJH 主点起始取图心。Cx 是**列**、Cy 是**行**——两者写反在方形图上完全看不出来，
        // 而工业相机绝大多数不是方形图，写反了标定会明显变差却不报错
        case CamParSlot::Cx:            return nWidth * 0.5;
        case CamParSlot::Cy:            return nHeight * 0.5;  // 20261031 ZJH 主点行取图高一半
        case CamParSlot::ImageWidth:    return nWidth;         // 20261031 ZJH 图宽
        case CamParSlot::ImageHeight:   return nHeight;        // 20261031 ZJH 图高
    }
    return 0.0;  // 20261031 ZJH 枚举值越界时的兜底
}

// 20260913 ZJH 把 HTuple 的第 i 个元素当 double 取；越界返回 0
double tupleAt(const HTuple& tup, Hlong i) {
    return (i >= 0 && i < tup.Length()) ? tup[i].D() : 0.0;  // 20261031 ZJH 下标在范围内取 double，否则 0
}

// 20260929 ZJH 物方远心（含双侧远心）判定：首个内参槽位是放大倍率。
// 用槽位表判，不按名字里有没有 "telecentric" 猜——像侧远心的名字里也有 telecentric，但它首元是焦距、
// 物方是透视投影。槽位表逐条抄自 26.05 文档，一个事实只有一个来源
bool isObjectSideTelecentric(const QString& strCameraType) {
    const QVector<CamParSlot>& vecSlots = calibCamParSlots(strCameraType);  // 该型号内参 tuple 的数值槽位排布
    return !vecSlots.isEmpty() && vecSlots.front() == CamParSlot::Magnification;  // 空表 = 不认识的型号，按透视算
}

// 20260929 ZJH 板法线与光轴夹角的余弦下限，约 84°。再斜，「哪边朝镜头」就判不稳了——
// 何况参考姿态定义的是生产平面，斜到这个份上本身就不对
constexpr double kMinNormalAlongAxis = 0.1;

// 20260929 ZJH 测量面高度两个输入的合法性。返回空串 = 合法，否则是给现场看的原因
QString checkMeasurePlaneInput(double dPlateThicknessMm, double dPartHeightMm) {
    // 20260929 ZJH NaN / Inf 会一路传进位姿、让所有读数静默变成 NaN，入口就挡
    if (!std::isfinite(dPlateThicknessMm) || !std::isfinite(dPartHeightMm)) {
        return QStringLiteral("板厚与工件高必须是有限数，收到 %1 / %2 mm").arg(dPlateThicknessMm).arg(dPartHeightMm);  // 20261031 ZJH 报出收到的两个值
    }
    // 20260929 ZJH 厚度是实物尺寸，负数只能是填错；工件高是坐标（凹槽底可以低于放置面），不限符号
    if (dPlateThicknessMm < 0.0) {
        return QStringLiteral("板厚不能为负，收到 %1 mm").arg(dPlateThicknessMm);  // 20261031 ZJH 报出收到的板厚
    }
    return QString();  // 合法
}

// 20260929 ZJH 标定表备注里的测量面那一段。两个数都是 0 时返回空串，备注与旧版逐字相同；
// 只要填过任何一个就照记（哪怕两者相等、抬高为 0），事后查「当时按多厚的板算的」有据可依
QString measurePlaneNote(double dPlateThicknessMm, double dPartHeightMm) {
    // 20260929 ZJH 都没填 = 就在板面上量，不加这一段
    if (dPlateThicknessMm == 0.0 && dPartHeightMm == 0.0) return QString();
    return QStringLiteral("；测量面比板面高 %1 mm（工件高 %2 − 板厚 %3），残差在板面上回算")  // 20261031 ZJH 拼出抬高量、工件高与板厚
        .arg(dPartHeightMm - dPlateThicknessMm, 0, 'g', 6)
        .arg(dPartHeightMm, 0, 'g', 6)
        .arg(dPlateThicknessMm, 0, 'g', 6);  // 返回拼好的备注片段
}

// 20260929 ZJH find_calib_object 失败后按板型放宽平滑再试一次。依据是 09-29 用 hrun 做的退化实测：
//   · 矩形点阵（.descr）：强噪声下默认报 #8404，alpha=0.5（文档建议值里平滑最强的一档）能救回；
//   · 六边形点阵（.cpd）：噪声下默认报 #8398，sigma=1.5（同上，建议值上端）能救回；
//   · gap_tolerance=1.5 在 30 级透视形变里一次也没救回（失败都是 #8404 找不到椭圆，不是分组问题），不用；
//   · sigma=2.5 在极低对比下能救回，但超出文档建议值，不用。
// 救回的图能用但偏噪 / 偏暗，记下来提示重拍
struct FindRetry {
    const char* szName = nullptr;  // 通用参数名；空 = 这种板不重试
    double      dValue = 0.0;      // 取值
};

// 20261031 ZJH 按板型给出找板失败后放宽的那个参数
FindRetry findRetryFor(CalibBoardKind eBoard) {
    // 20260929 ZJH 两种板能调的参数不同：文档给矩形板列 alpha / gap_tolerance / max_diam_marks，六边形板只列 sigma。
    // 选错不会报错：把 alpha 传给六边形板 HALCON 静默忽略（09-29 实测），所以必须按板型分
    if (eBoard == CalibBoardKind::RectDots) return {"alpha", 0.5};
    if (eBoard == CalibBoardKind::HexDots) return {"sigma", 1.5};  // 20261031 ZJH 六边形点阵板：放宽 sigma
    return {};  // 认不出板型：不重试
}

// 20260929 ZJH 找一张图上的板：先默认参数，失败再按板型放宽重试一次。
// 返回 true = 找到（pbRetried 标出是不是靠重试）；false = 没找到，pnCode / pstrMsg 带回**默认参数那次**的错误
//（最能代表这张图本身的毛病，重试的错误只是它的变体）
bool findCalibObjectWithRetry(HCalibData& calibData, const HImage& hoImage, int nPose, CalibBoardKind eBoard,
                              bool* pbRetried, int* pnCode, QString* pstrMsg) {
    *pbRetried = false;  // 20261031 ZJH 缺省按没重试
    try {                // 20261031 ZJH 先用默认参数找
        calibData.FindCalibObject(hoImage, 0, 0, nPose, HTuple(), HTuple());  // 20261031 ZJH 默认参数找板
        return true;  // 默认参数就找到了
    } catch (HException& e) {  // 20261031 ZJH 默认参数没找到
        *pnCode = static_cast<int>(e.ErrorCode());                 // 默认那次的错误码
        *pstrMsg = QString::fromUtf8(e.ErrorMessage().Text());     // 与原文
    }
    const FindRetry r = findRetryFor(eBoard);  // 这种板放宽哪个参数
    if (!r.szName) return false;               // 不重试的板型
    try {             // 20261031 ZJH 再放宽参数找一次
        calibData.FindCalibObject(hoImage, 0, 0, nPose, HTuple(r.szName), HTuple(r.dValue));  // 20261031 ZJH 用放宽后的参数找板
        *pbRetried = true;                     // 20261031 ZJH 记下是靠重试找到的
        return true;  // 放宽后找到
    } catch (HException&) {                    // 20261031 ZJH 放宽后也没找到
        return false;  // 放宽了也不行：报默认那次的错
    }
}

// 20260929 ZJH 标定解完、参数却装不进标定表（整幅图映射失败之类）——多半是发散。带上重投影误差并点明：
// 原来只报「整幅图上只有 0 个点映射成功，无法拟一阶近似」，现场看不出是标定本身跑飞了
//（09-29 实测：倾斜物方远心在自相矛盾的合成图上重投影 629 px，报的就是这句）
QString unusableResultError(double dReprojPx, const QString& strWhy) {
    return QStringLiteral("标定解出来的参数用不了（HALCON 重投影 %1 px）：%2——多半是发散：起始焦距 / 像元尺寸"  // 20261031 ZJH 拼出一句含重投影误差与原因的说明，提示多半是发散
                          "（远心为放大倍率）与实际差太多，或姿态太单一、图太少")
        .arg(dReprojPx, 0, 'g', 4).arg(strWhy);  // 返回给现场看的整句
}

// 20261012 ZJH Q6-T5：从标定数据里取板上标记点的真值（板坐标系，单位米）。留出法与单图重投影共用
// 返回: 取到且 x / y 等长非空 true
bool calibObjectMarks(HCalibData& calibData, QVector<double>* pX, QVector<double>* pY) {
    *pX = calibTupleToVec(calibData.GetCalibData(HString("calib_obj"), HTuple(0), HTuple("x")));   // 标记点 x
    *pY = calibTupleToVec(calibData.GetCalibData(HString("calib_obj"), HTuple(0), HTuple("y")));   // 标记点 y
    return !pX->isEmpty() && pY->size() == pX->size();   // 两组都在且一一对应
}

// 20261012 ZJH Q6-T5：重投影的累计量（留出法跨多张累计，单图重投影只累计一张）
struct ReprojAccum {
    double dSumSqPx = 0.0;   // 像素误差平方和
    double dSumSqMm = 0.0;   // 世界误差平方和
    double dMaxPx = 0.0;     // 像素误差最大值
    double dMaxMm = 0.0;     // 世界误差最大值
    int    nPoints = 0;      // 换算成功的点数
};

// 20261012 ZJH Q6-T5：从留出法里**原样搬出**的一段（只把「训练出的标定」换成参数 plate，循环里的 continue 换成 return）。
// 一张已经在 calibData 里找到板的图（序号 nIdx）：内参固定为 plate 那套、只解这一张的位姿，
// 再走生产同一条换算（CalibTable 的 pixelToWorldMm / worldMmToPixel）逐点累计像素与世界误差
void accumulatePoseReprojection(HCalibData& calibData, int nIdx, const CalibPlateData& plate, const HCamPar& hoCamPar,
                                const QVector<double>& vecObjX, const QVector<double>& vecObjY, ReprojAccum* pAcc) {
    HTuple htRow, htCol, htIndex, htPose;  // 20261031 ZJH 这一张的观测行列、标志点序号与位姿
    calibData.GetCalibDataObservPoints(0, 0, nIdx, &htRow, &htCol, &htIndex, &htPose);  // 20261031 ZJH 取这一张的观测点
    const QVector<double> vecRow = calibTupleToVec(htRow);           // 20261031 ZJH 观测行坐标
    const QVector<double> vecCol = calibTupleToVec(htCol);           // 20261031 ZJH 观测列坐标
    const QVector<double> vecIdx = calibTupleToVec(htIndex);         // 20261031 ZJH 观测对应的标志点序号
    const qsizetype nObs = std::min(vecRow.size(), vecCol.size());   // 20260929 ZJH 行列两组取短的那组
    if (nObs < 4) return;   // planar_analytic 至少要 4 个点对

    HTuple htX, htY, htZ, htObsRow, htObsCol;                        // 20261031 ZJH 3D 真值点（米）与对应的观测像素
    QVector<double> vecTrueXm, vecTrueYm;  // 20261031 ZJH 真值 X、Y（米），回算时用
    for (int k = 0; k < nObs; ++k) {       // 20261031 ZJH 逐个观测点配上它的 3D 真值
        const int nMark = (k < vecIdx.size()) ? static_cast<int>(vecIdx[k]) : k;  // 20261031 ZJH 该观测对应的标志点序号，缺了就按顺序
        if (nMark < 0 || nMark >= vecObjX.size()) continue;                       // 20261031 ZJH 序号越界：跳过
        htX.Append(HTuple(vecObjX[nMark]));  // 20261031 ZJH 真值 X（米）
        htY.Append(HTuple(vecObjY[nMark]));  // 20261031 ZJH 真值 Y（米）
        htZ.Append(HTuple(0.0));            // 标定板是平面，Z 恒 0
        htObsRow.Append(HTuple(vecRow[k]));  // 20261031 ZJH 观测行
        htObsCol.Append(HTuple(vecCol[k]));  // 20261031 ZJH 观测列
        vecTrueXm.push_back(vecObjX[nMark]);  // 20261031 ZJH 记下真值 X
        vecTrueYm.push_back(vecObjY[nMark]);  // 20261031 ZJH 记下真值 Y
    }
    if (htX.Length() < 4) return;             // 20261031 ZJH 配上的点不到 4 个：解不出位姿

    // 20260913 ZJH 内参固定、只解这一张的位姿。planar_analytic 是「点共面」该用的那一档；
    // 生产时也正是这个处境——相机内参是标好的，工件位姿每件都不一样、必须现场解
    // 20260929 ZJH 「点共面」那一档按镜头分：物方远心要 telecentric_planar，传 planar_analytic 报 #1307。
    // 远心下这张图位姿的 z 平移解不出、且平面点有两个等价解（文档原话），但两者在 z=0 平面上的
    // 投影完全相同，下面的像素→物理误差不受影响
    double dQuality = 0.0;
    const QByteArray baMethod = CalibSolver::planarPoseMethodFor(plate.strCameraType).toLatin1();  // 按标定的型号选 Method
    const HPose hoPose = hoCamPar.VectorToPose(htX, htY, htZ, htObsRow, htObsCol,                  // 20261031 ZJH 内参固定，由点对解出这一张的位姿
                                               HString(baMethod.constData()), HString("error"), &dQuality);

    // 20260913 ZJH 误差走**生产同一条代码路径**：给定的内参 + 这一张现解的位姿组一个 CalibTable，
    // 再用它的 pixelToWorldMm / worldMmToPixel。另写一套「测试专用」的算法，
    // 测的就不是要交付的那个东西了
    CalibPlateData pd = plate;
    pd.vecPose = calibTupleToVec(hoPose.ConvertToTuple());  // 20261031 ZJH 位姿换成这一张现解的
    CalibTable poseCalib;  // 20261031 ZJH 用于换算的临时标定表
    QString strErr;        // 20261031 ZJH 装表失败的原因，这里不用
    if (!poseCalib.setPlate(pd, &strErr)) return;           // 20261031 ZJH 装不进：这张不累计

    for (int k = 0; k < vecTrueXm.size(); ++k) {            // 20261031 ZJH 逐个配好的点回算
        const double dTrueXMm = vecTrueXm[k] / kMeterPerMm;  // 20261031 ZJH 真值 X 换成毫米
        const double dTrueYMm = vecTrueYm[k] / kMeterPerMm;  // 20261031 ZJH 真值 Y 换成毫米
        const double dObsRow = htObsRow[k].D(), dObsCol = htObsCol[k].D();  // 20261031 ZJH 观测像素坐标
        double dX = 0.0, dY = 0.0, dRow = 0.0, dCol = 0.0;                  // 20261031 ZJH 正向换算的世界坐标与反向换算的像素坐标
        if (!poseCalib.pixelToWorldMm(dObsRow, dObsCol, &dX, &dY)) continue;  // 20261031 ZJH 像素换到世界，失败就跳过
        if (!poseCalib.worldMmToPixel(dTrueXMm, dTrueYMm, &dRow, &dCol)) continue;  // 20261031 ZJH 世界真值换回像素，失败就跳过
        const double dErrMm = std::hypot(dX - dTrueXMm, dY - dTrueYMm);             // 20261031 ZJH 物理误差（mm）
        const double dErrPx = std::hypot(dRow - dObsRow, dCol - dObsCol);           // 20261031 ZJH 像素误差（px）
        pAcc->dSumSqMm += dErrMm * dErrMm;  // 20261031 ZJH 累加物理误差平方
        pAcc->dSumSqPx += dErrPx * dErrPx;  // 20261031 ZJH 累加像素误差平方
        pAcc->dMaxMm = std::max(pAcc->dMaxMm, dErrMm);  // 20261031 ZJH 更新物理误差最大值
        pAcc->dMaxPx = std::max(pAcc->dMaxPx, dErrPx);  // 20261031 ZJH 更新像素误差最大值
        ++pAcc->nPoints;                    // 20261031 ZJH 正反都换算成功的点又多一个
    }
}

// 20261107 ZJH 单板单相机的找板句柄：一个相机、一块板，内参给定、板描述文件给定。
// 解标定（起始内参）、留出法与单图重投影（已解出的内参）、单张找板（起始内参）四处共用这一段，不各写一份
void initPlateCalibData(HCalibData* pData, const HCamPar& hoCamPar, const QString& strDescr) {
    pData->CreateCalibData("calibration_object", 1, 1);                         // 20261107 ZJH 一个相机、一块板
    // 20260913 ZJH CameraType 传空 tuple：内参 tuple 自己第一元就带着型号（现行形式），
    // 两处都给反而会在不一致时报一个含糊的错。HALCON 示例 calibrate_cameras_precision.hdev 也是这么传的
    pData->SetCalibDataCamParam(HTuple(0), HTuple(), hoCamPar);
    pData->SetCalibDataCalibObject(0, HTuple(strDescr.toUtf8().constData()));   // 20261107 ZJH 设板描述文件（全路径，UTF-8）
}

// 20261107 ZJH 图里成格的圆点至少几个才追加「改板型」那句：比 HALCON 最小的 caltab（7×7 = 49）小得多，又比偶然排成格的杂点（实测空白 / 杂物图 0–3 个）大得多
constexpr int kCircleHintMin = 12;

// 20261107 ZJH HALCON 标准板没找到时给现场看的一句：认识的码出中文 + 原码（describeHalconError）；#8404（找标志点的阈值降到下限仍不成）且
// 图里看得出一大簇规则排布的圆点时，追加一句「这多半是没有外框的圆点板，改板型」——用户 11-07 拿 AlignSim 的对称圆点阵列（无外框）按 caltab 找，
// 只得到「对比度太低」，看不出是板型选错了。求解（逐张原因）、单张找板、单图重投影三处共用这一句
QString plateFindFailure(int nCode, const QString& strMsg, const HImage& hoImage) {
    QString strOut = CalibSolver::describeHalconError(nCode, strMsg);   // 20261107 ZJH 中文原因（HALCON #码）
    // 20261107 ZJH #8404 且图里有一大簇成格的圆点：追加改板型的提示
    // 20261108 ZJH T3 改成中性的一句（用户 11-08：Halcon 风格圆点板有外框，原来那句「没有外框的圆点板改成对称 / 非对称圆点」指错了方向）：
    // 是哪一种由向导的认板型说（CalibSolver::recognizeBoard），视觉层这里只说「不是这个 .descr 的板」
    if (nCode == 8404 && CalibGridBoardDetector::largestCircleCluster(hoImage) >= kCircleHintMin) {
        strOut += QCoreApplication::translate("CalibSolver", "。图里有一大簇规则排布的圆点，不是这个 .descr 描述的板：AlignSim 画的板请把板型改成对应的那种");
    }
    return strOut;   // 20261107 ZJH 交回整句
}

// 20261107 ZJH 编码棋盘格一张图的检测结果能不能用：能用交回空串；不能用交回原因——检测器报了错用它的，否则是角点太少。
// 求解（solveCodedBoard 逐张）与单张找板（findCodedBoardOne）共用这一条判据，「采图时说找到、求解时又说没检出」不会发生
QString codedDetectionProblem(const CalibBoardDetection& det) {
    if (det.bOk && det.vecCorners.size() >= 4) return QString();   // 20261107 ZJH 检出且角点够 4 个：能用
    if (!det.strError.isEmpty()) return det.strError;              // 20261107 ZJH 检测器自己说了原因：照用
    // 20260929 ZJH 检测器没报错但角点太少（至少 4 个才解得出这一张的位姿）
    return QCoreApplication::translate("CalibSolver", "只找到 %1 个角点（至少要 4 个）").arg(det.vecCorners.size());
}

// 20261107 ZJH 无码规则板一张图的检测结果能不能用：检出且点数齐（整块板都认出来）才能用。求解（solveGridBoard 逐张）与单张找板（findGridBoardOne）共用
// 20261109 ZJH T4 板不全也能用（用户 11-09 拍的 B）：Halcon 风格圆点板的部分检出（定向三角定了编号、看得见的 ≥ 一半）放行；其余板型照旧要整块
QString gridDetectionProblem(const CalibBoardDetection& det, const CalibGridBoardSpec& spec) {
    const int nExpect = calibGridBoardPointCount(spec);   // 20261107 ZJH 应有的点数
    if (det.bOk && det.vecCorners.size() == nExpect) return QString();   // 20261107 ZJH 能用
    // 20261109 ZJH Halcon 风格圆点板部分检出：标了部分、点数 + 缺数 = 整块、看得见的够一半——能用（求解点表取并集、观测带下标，同 DM 码棋盘格）
    if (det.bOk && det.bPartial && spec.eType == CalibGridBoardType::HalconCircle && det.nMissing > 0
        && det.vecCorners.size() + det.nMissing == nExpect && 2 * det.vecCorners.size() >= nExpect) return QString();   // 20261109 ZJH 能用（部分）
    if (!det.strError.isEmpty()) return det.strError;                    // 20261107 ZJH 检测器自己说了原因：照用
    // 20261107 ZJH 检测器没报错但点数不齐（不该发生，兜底说清）
    return QCoreApplication::translate("CalibSolver", "找到 %1 个点，要 %2 个").arg(det.vecCorners.size()).arg(nExpect);
}

// 20261107 ZJH T2：Halcon 风格圆点板配套的 gen_caltab 调用写法（给现场看）：gen_caltab(列, 行, 圆心距 m, 直径比)
QString genCaltabCall(const CalibGridBoardSpec& spec) {
    return QStringLiteral("gen_caltab(%1, %2, %3, %4)").arg(spec.nCols).arg(spec.nRows)
        .arg(spec.dPitchMm / 1000.0, 0, 'g', 8).arg(spec.dCircleRatio, 0, 'g', 6);   // 20261107 ZJH 同 AlignSim describe 的写法
}

// 20261107 ZJH T2：按 gen_caltab 参数生成 Halcon 风格圆点板的 .descr，缓存在临时目录（quartz_caltab/，同一套参数只生成一次）。
// 先写进带进程号 / 线程号的临时名再改名：两条线程同时要同一个文件时不会读到写了一半的。交回全路径；生成失败交回空并写原因
QString halconCircleDescr(const CalibGridBoardSpec& spec, QString* pErr) {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_caltab");   // 20261107 ZJH 缓存目录
    // 20261107 ZJH 文件名带全部参数（圆心距按纳米、直径比按千分之一取整：同一块板同一个名）
    const QString strName = QStringLiteral("hc_%1x%2_%3nm_r%4.descr").arg(spec.nCols).arg(spec.nRows)
                                .arg(static_cast<qlonglong>(std::llround(spec.dPitchMm * 1.0e6))).arg(static_cast<qlonglong>(std::llround(spec.dCircleRatio * 1000.0)));
    const QString strPath = strDir + QLatin1Char('/') + strName;   // 20261107 ZJH 缓存全路径
    if (QFileInfo::exists(strPath)) return strPath;                // 20261107 ZJH 生成过：直接用
    if (!QDir().mkpath(strDir)) {                                  // 20261107 ZJH 建不了目录
        if (pErr) *pErr = QCoreApplication::translate("CalibSolver", "建不了临时目录 %1").arg(strDir);
        return QString();                                          // 20261107 ZJH 交回：失败
    }
    const QString strTmp = strPath + QStringLiteral(".%1_%2.tmp").arg(QCoreApplication::applicationPid())
                               .arg(reinterpret_cast<quintptr>(QThread::currentThreadId()));   // 20261107 ZJH 本线程的临时名
    const QString strPs = strTmp + QStringLiteral(".ps");                                     // 20261107 ZJH gen_caltab 顺带写的 PostScript（不用，生成完删）
    try {
        GenCaltab(HTuple(static_cast<Hlong>(spec.nCols)), HTuple(static_cast<Hlong>(spec.nRows)), HTuple(spec.dPitchMm / 1000.0), HTuple(spec.dCircleRatio),
                  HTuple(strTmp.toUtf8().constData()), HTuple(strPs.toUtf8().constData()));   // 20261107 ZJH HALCON 生成板描述
    } catch (HException& e) {   // 20261107 ZJH 生成失败（参数越界之类）
        QFile::remove(strTmp);  // 20261107 ZJH 半截的不留
        QFile::remove(strPs);
        if (pErr) *pErr = CalibSolver::describeHalconError(static_cast<int>(e.ErrorCode()), QString::fromUtf8(e.ErrorMessage().Text()));
        return QString();       // 20261107 ZJH 交回：失败
    }
    QFile::remove(strPs);                                         // 20261107 ZJH PostScript 不要
    if (!QFile::rename(strTmp, strPath)) QFile::remove(strTmp);   // 20261107 ZJH 改名失败多半是别的线程先生成了：用它的、删自己的
    if (!QFileInfo::exists(strPath)) {                            // 20261107 ZJH 还是没有：说清
        if (pErr) *pErr = QCoreApplication::translate("CalibSolver", "写不了板描述文件 %1").arg(strPath);
        return QString();                                         // 20261107 ZJH 交回：失败
    }
    return strPath;   // 20261107 ZJH 交回
}

// 20261107 ZJH T2：Halcon 风格圆点板一张图的检测，两条路——
//   ① 按 gen_caltab(列, 行, 圆心距, 直径比) 生成 .descr，用 HALCON find_calib_object 找（起始内参按 setup 与图幅拼，同 findPlateOne）。
//      AlignSim 的画法外框比官方 caltab 薄（0.15 vs 0.25 格距）、三角小，实测照样找得到；标志点按 .descr 的序号（行优先、原点在三角那个角）排；
//   ② 找不到（反色实测 #8431、外框尺寸差太多等）退到 CalibGridBoardDetector（圆点网格，外框与三角当杂物排除 + 定向三角定方向）。
// 哪条路成了写在 strNote 里；两条都不成时 strError 两条原因都说
CalibBoardDetection detectHalconCircle(const CalibGridBoardSpec& spec, const CalibCameraSetup& setup, const HImage& hoImage) {
    CalibBoardDetection out;   // 20261107 ZJH 交回值
    const QString strSpec = calibGridBoardSpecProblem(spec);   // 20261107 ZJH 规格先查
    if (!strSpec.isEmpty()) { out.strError = strSpec; return out; }   // 20261107 ZJH 规格不合法：说清
    if (!hoImage.IsInitialized()) { out.strError = QCoreApplication::translate("CalibSolver", "没有板图"); return out; }   // 20261107 ZJH 没图
    QString strWhyA;   // 20261107 ZJH ① 没成的原因
    const QString strDescr = halconCircleDescr(spec, &strWhyA);   // 20261107 ZJH .descr（缓存）
    if (!strDescr.isEmpty() && !calibCameraTypeValid(setup.strCameraType)) {   // 20261107 ZJH 镜头型号不认识：拼不出起始内参
        strWhyA = QCoreApplication::translate("CalibSolver", "未知镜头型号：%1").arg(setup.strCameraType);
    } else if (!strDescr.isEmpty()) {   // 20261107 ZJH 有 .descr：走 ①
        try {
            Hlong nW = 0, nH = 0;            // 20261107 ZJH 图幅
            hoImage.GetImageSize(&nW, &nH);
            const QVector<double> vecStart = CalibSolver::startCamPar(setup, static_cast<int>(nW), static_cast<int>(nH));   // 20261107 ZJH 起始内参
            HCalibData data;                 // 20261107 ZJH 只为这一张建的标定句柄
            initPlateCalibData(&data, HCamPar(calibMakeCamParTuple(setup.strCameraType, vecStart)), strDescr);   // 20261107 ZJH 同 findPlateOne
            bool bRetried = false;           // 20261107 ZJH 是不是靠放宽平滑才找到
            int nCode = 0;                   // 20261107 ZJH 默认那次的错误码
            QString strMsg;                  // 20261107 ZJH 与原文
            if (findCalibObjectWithRetry(data, hoImage, 0, CalibBoardKind::RectDots, &bRetried, &nCode, &strMsg)) {   // 20261107 ZJH 找到了
                HTuple htRow, htCol, htIndex, htPose;   // 20261107 ZJH 标志点
                data.GetCalibDataObservPoints(0, 0, 0, &htRow, &htCol, &htIndex, &htPose);
                const int nExpect = calibGridBoardPointCount(spec);   // 20261107 ZJH 应有的点数
                if (htRow.Length() == nExpect && htIndex.Length() == nExpect) {   // 20261107 ZJH 点数齐
                    out.vecCorners.resize(nExpect);                               // 20261107 ZJH 按 .descr 序号放（行优先）
                    QVector<bool> vecSeen(nExpect, false);                        // 20261107 ZJH 序号出现过没有
                    bool bIdxOk = true;                                           // 20261107 ZJH 序号都对
                    for (Hlong k = 0; k < htRow.Length() && bIdxOk; ++k) {        // 20261107 ZJH 逐个标志点
                        const int nIdx = static_cast<int>(htIndex[k].L());        // 20261107 ZJH .descr 里的序号：第 nIdx / 列数 行、第 nIdx % 列数 个
                        if (nIdx < 0 || nIdx >= nExpect || vecSeen[nIdx]) { bIdxOk = false; break; }   // 20261107 ZJH 序号不对：当没找到
                        vecSeen[nIdx] = true;                                     // 20261107 ZJH 记下
                        CalibBoardCorner& c = out.vecCorners[nIdx];               // 20261107 ZJH 这个圆
                        c.dRow = htRow[k].D();                                    // 20261107 ZJH 圆心行
                        c.dCol = htCol[k].D();                                    // 20261107 ZJH 圆心列
                        c.nCellX = nIdx % spec.nCols;                             // 20261107 ZJH 板格 X（列号）
                        c.nCellY = nIdx / spec.nCols;                             // 20261107 ZJH 板格 Y（行号）
                        c.dXMm = c.nCellX * spec.dPitchMm;                        // 20261107 ZJH 物理坐标（原点 = 三角旁那个圆，同检测器）
                        c.dYMm = c.nCellY * spec.dPitchMm;
                    }
                    if (bIdxOk) {   // 20261107 ZJH 每个序号各一次：成了
                        // 20261107 ZJH 直径比按标志点轮廓面积量（求解的圆心透视校正用）；轮廓取不到量不了，求解退回手填的
                        QVector<double> vecArea;   // 20261107 ZJH 每个圆的面积（与 vecCorners 同序）
                        try {
                            const HXLDCont hoMarks = data.GetCalibDataObservContours("marks", 0, 0, 0);   // 20261107 ZJH 标志点轮廓（与观测同序）
                            if (hoMarks.CountObj() == nExpect) {
                                vecArea.resize(nExpect);
                                for (Hlong k = 0; k < nExpect; ++k) {   // 20261107 ZJH 逐条轮廓
                                    double dRr = 0.0, dCc = 0.0;        // 20261107 ZJH 重心（不用）
                                    HString strPoint;                   // 20261107 ZJH 点序（不用）
                                    vecArea[static_cast<int>(htIndex[k].L())] = hoMarks.SelectObj(k + 1).AreaCenterXld(&dRr, &dCc, &strPoint);   // 20261107 ZJH 面积
                                }
                            }
                        } catch (HException&) { vecArea.clear(); }   // 20261107 ZJH 轮廓取不到
                        double dSum = 0.0;   // 20261107 ZJH 同行相邻圆心距之和
                        int nPair = 0;       // 20261107 ZJH 对数
                        for (int f = 0; f + 1 < nExpect; ++f) {   // 20261107 ZJH 逐对同行相邻
                            if (out.vecCorners[f].nCellX + 1 >= spec.nCols) continue;   // 20261107 ZJH 行尾
                            dSum += std::hypot(out.vecCorners[f + 1].dCol - out.vecCorners[f].dCol, out.vecCorners[f + 1].dRow - out.vecCorners[f].dRow);
                            ++nPair;
                        }
                        out.dCellPitchPx = nPair > 0 ? dSum / nPair : 0.0;   // 20261107 ZJH 实测格距（px，平均）
                        out.dMarkDiameterRatio = calibGridMeasuredDiameterRatio(spec, out, vecArea);   // 20261107 ZJH 实测直径比（量不了 0）
                        out.nRawCorners = nExpect;   // 20261107 ZJH 诊断：find_calib_object 交回的标志点数
                        out.bOk = true;              // 20261107 ZJH 成功
                        out.strNote = QCoreApplication::translate("CalibSolver", "按 %1 生成的 .descr，HALCON find_calib_object 找到%2")
                                          .arg(genCaltabCall(spec))
                                          .arg(bRetried ? QCoreApplication::translate("CalibSolver", "（放宽平滑才找到：偏噪或偏暗，建议重拍）") : QString());
                        out.strHint = QCoreApplication::translate("CalibSolver", "找到 %1 个圆点（%2 列 × %3 行），实测格距 %4 px；%5")
                                          .arg(nExpect).arg(spec.nCols).arg(spec.nRows).arg(out.dCellPitchPx, 0, 'f', 1).arg(out.strNote);
                        return out;   // 20261107 ZJH 交回：① 成了
                    }
                    out.vecCorners.clear();   // 20261107 ZJH 序号不齐：不留半截
                    strWhyA = QCoreApplication::translate("CalibSolver", "find_calib_object 交回的标志点序号对不上");
                } else {   // 20261107 ZJH 点数不齐
                    strWhyA = QCoreApplication::translate("CalibSolver", "find_calib_object 找到 %1 个标志点，要 %2 个").arg(htRow.Length()).arg(nExpect);
                }
            } else {   // 20261107 ZJH 没找到
                strWhyA = CalibSolver::describeHalconError(nCode, strMsg);   // 20261107 ZJH 中文原因（HALCON #码）
            }
        } catch (HException& e) {   // 20261107 ZJH 建句柄、取观测出错
            strWhyA = CalibSolver::describeHalconError(static_cast<int>(e.ErrorCode()), QString::fromUtf8(e.ErrorMessage().Text()));
        }
    }
    // 20261107 ZJH ② 圆点网格 + 定向三角
    CalibBoardDetection det = CalibGridBoardDetector::detect(hoImage, spec);
    if (det.bOk && det.bPartial) {   // 20261109 ZJH T4 ② 部分收下（板一角出了画面 / 被挡住）：结论在前，① 要整块板才找得到、不报它的原文（那句「对比度太低」误导）
        det.strNote = QCoreApplication::translate("CalibSolver", "板没拍全：用看得见的 %1 / %2 个圆点（按 %3 生成的 .descr 要整块板，HALCON find_calib_object 没找到；改用圆点网格 + 定向三角编号）")
                          .arg(det.vecCorners.size()).arg(calibGridBoardPointCount(spec)).arg(genCaltabCall(spec));
        det.strHint += QCoreApplication::translate("CalibSolver", "；") + det.strNote;   // 20261109 ZJH 诊断里也带上
        return det;   // 20261109 ZJH 交回
    }
    if (det.bOk) {   // 20261107 ZJH ② 成了
        det.strNote = QCoreApplication::translate("CalibSolver", "按 %1 生成的 .descr 没找到（%2；外框可能与官方 caltab 不同）：改用圆点网格 + 定向三角找到")
                          .arg(genCaltabCall(spec), strWhyA);
        det.strHint += QCoreApplication::translate("CalibSolver", "；") + det.strNote;   // 20261107 ZJH 诊断里也带上
        return det;   // 20261107 ZJH 交回
    }
    // 20261109 ZJH T4（用户 11-09：红字第一句是 HALCON 的「对比度太低」，真正原因「找到 97 个、要 98 个」排在最后——误导）：
    // 网格那条路的原因在前（板没拍全 / 三角看不出 / 行列数），HALCON 那句放后面括号里
    det.strError = QCoreApplication::translate("CalibSolver", "%1（按 %2 生成的 .descr 用 HALCON find_calib_object 也没找到：%3）")
                       .arg(det.strError, genCaltabCall(spec), strWhyA);   // 20261107 ZJH 两条路的原因都说
    return det;   // 20261107 ZJH 交回：两条都没成
}

// 20261107 ZJH T2：无码规则板一张图的检测（求解逐张与单张找板共用）：Halcon 风格圆点板走两条路，其余板型直接检测器
CalibBoardDetection detectGridBoardImage(const CalibGridBoardSpec& spec, const CalibCameraSetup& setup, const HImage& hoImage) {
    if (spec.eType == CalibGridBoardType::HalconCircle) return detectHalconCircle(spec, setup, hoImage);   // 20261107 ZJH Halcon 风格圆点板
    return CalibGridBoardDetector::detect(hoImage, spec);   // 20261107 ZJH 棋盘格 / 对称圆点 / 非对称圆点
}

// 20261108 ZJH T3：编码板检测结果 → 单张找板结果（findCodedBoardOne 原来的后半段抽出来，认板型也用）：能不能用的判据同求解（codedDetectionProblem）
CalibBoardFindResult codedFindResult(const CalibBoardDetection& det) {
    CalibBoardFindResult out;                    // 20261107 ZJH 结果，缺省为没找到
    out.strError = codedDetectionProblem(det);   // 20261107 ZJH 能用 = 空串；不能用 = 原因（与求解同一句）
    out.bOk = out.strError.isEmpty();            // 20261107 ZJH 没原因就是能用
    if (!out.bOk) return out;                    // 20261107 ZJH 交回：没找到（不交半截角点）
    out.vecPoints.reserve(det.vecCorners.size());   // 20261107 ZJH 按角点数预留
    for (const CalibBoardCorner& c : det.vecCorners) out.vecPoints.push_back(QPointF(c.dCol, c.dRow));   // 20261107 ZJH 定了身份的角点（x = 列、y = 行）
    out.strNote = det.strNote;   // 20261107 ZJH T2：码坐标口径那一句（含 P 与填的格距不一致）带给向导
    return out;   // 20261107 ZJH 交回：找到，带角点
}

// 20261108 ZJH T3 认板型：DM 码里的 P 是不是 AlignSim 口径的格距——拿「格距 = P」去问口径判定（calibJudgeCodeUnits），
// 判成格坐标（码值差 / 格数 ≈ 1、P ≠ 2）才是；简式码、没有 P、判不出（P2 与真板「码跨 2 格」同形）都交回 0
double codedPitchFromP(const CalibBoardDetection& det) {
    if (det.vecCodes.isEmpty() || !det.vecCodes.first().bUnitFromCode || !det.vecCodes.first().bHasP) return 0.0;   // 20261108 ZJH 没有带单位的 P 字段：没得判
    const double dP = det.vecCodes.first().dCodeP;   // 20261108 ZJH P（同一块板上各码一样）
    if (!(dP > 0.0) || !std::isfinite(dP)) return 0.0;   // 20261108 ZJH P 不是正数：不当格距
    const CalibCodeUnitsJudgement j = calibJudgeCodeUnits(true, static_cast<int>(det.vecCodes.size()), det.dCodeRatio, dP, true, dP);   // 20261108 ZJH 按「格距 = P」判
    return (j.bJudged && j.eUnits == CalibCodeUnits::Cells) ? dP : 0.0;   // 20261108 ZJH 判成格坐标：P 就是格距
}

}   // namespace

// 20261108 ZJH T3 板型的界面名
QString calibBoardTypeName(CalibBoardType eType) {
    bool bGrid = false;                                              // 20261108 ZJH 是不是无码规则板四种之一
    const CalibGridBoardType eGrid = calibGridTypeOf(eType, &bGrid); // 20261108 ZJH 对应的无码规则板板型
    if (bGrid) return calibGridBoardTypeName(eGrid);                 // 20261108 ZJH 四种：与检测器同一句（AlignSim 界面字）
    if (eType == CalibBoardType::DmChessboard) return QCoreApplication::translate("CalibSolver", "DM 码棋盘格");   // 20261108 ZJH DM 码棋盘格
    return QCoreApplication::translate("CalibSolver", "HALCON 官方标定板");   // 20261108 ZJH 官方实物板（AlignSim 里没有）
}

// 20261108 ZJH T3 板型 → 无码规则板的板型
CalibGridBoardType calibGridTypeOf(CalibBoardType eType, bool* pOk) {
    bool bOk = true;                                     // 20261108 ZJH 缺省是四种之一
    CalibGridBoardType e = CalibGridBoardType::CircleSymmetric;   // 20261108 ZJH 交回值（不是四种时交回对称圆点）
    switch (eType) {   // 20261108 ZJH 一一对应
    case CalibBoardType::Chessboard:       e = CalibGridBoardType::Chessboard; break;         // 20261108 ZJH 棋盘格
    case CalibBoardType::CircleSymmetric:  e = CalibGridBoardType::CircleSymmetric; break;    // 20261108 ZJH 对称圆点
    case CalibBoardType::CircleAsymmetric: e = CalibGridBoardType::CircleAsymmetric; break;   // 20261108 ZJH 非对称圆点
    case CalibBoardType::HalconCircle:     e = CalibGridBoardType::HalconCircle; break;       // 20261108 ZJH Halcon 风格圆点板
    case CalibBoardType::DmChessboard:                                                         // 20261108 ZJH DM 码棋盘格：不是
    case CalibBoardType::HalconPlate:      bOk = false; break;                                // 20261108 ZJH 官方板：不是
    }
    if (pOk) *pOk = bOk;   // 20261108 ZJH 写是不是
    return e;              // 20261108 ZJH 交回
}

// 20261108 ZJH T3 无码规则板的板型 → 板型
CalibBoardType calibBoardTypeOf(CalibGridBoardType eType) {
    switch (eType) {   // 20261108 ZJH 一一对应
    case CalibGridBoardType::Chessboard:       return CalibBoardType::Chessboard;         // 20261108 ZJH 棋盘格
    case CalibGridBoardType::CircleSymmetric:  return CalibBoardType::CircleSymmetric;    // 20261108 ZJH 对称圆点
    case CalibGridBoardType::CircleAsymmetric: return CalibBoardType::CircleAsymmetric;   // 20261108 ZJH 非对称圆点
    case CalibGridBoardType::HalconCircle:     return CalibBoardType::HalconCircle;       // 20261108 ZJH Halcon 风格圆点板
    }
    return CalibBoardType::CircleSymmetric;   // 20261108 ZJH 枚举值越界：按对称圆点
}

// 20261031 ZJH HALCON 标定相关错误码转成中文原因与该怎么办，不认识的码返回空串
QString CalibSolver::halconErrorHint(int nCode) {
    // 20260929 ZJH 原因照 HErrorDef.h 的注释意译，动作是给现场的下一步。只收标定链上现场真会碰到的码
    switch (nCode) {
        // 20261031 ZJH 同一定位图案被找到多次
        case 8395: return QStringLiteral("同一个定位图案被找到了多次：画面里可能有两块板，或背景里有像定位图案的东西——一张图只放一块板、清掉背景");
        // 20261031 ZJH 标志点分割失败
        case 8397: return QStringLiteral("标志点分割失败：多半是对比度不够、过曝或离焦——先按采图建议调曝光与对焦");
        // 20261031 ZJH 标志点轮廓提取失败
        case 8398: return QStringLiteral("标志点轮廓提取失败：图可能离焦或噪声太大——重新对焦、降低增益");
        // 20261031 ZJH 没找到定位图案
        case 8399: return QStringLiteral("没找到定位图案（六边形板是带孔的那组标志点，矩形板是带三角的外框）："
                                         "板没拍全、被遮挡，或板描述文件与实物不是同一种板");
        // 20261031 ZJH 定位图案位置对不上
        case 8401: return QStringLiteral("定位图案的位置对不上：板描述文件与手上的板不是同一规格，或玻璃板从背面拍成了镜像");
        // 20261031 ZJH 图里没找到板
        case 8402: return QStringLiteral("图里没找到标定板：板不在画面内、太小，或对比度太低");
        // 20261031 ZJH 找标志点的阈值降到下限
        case 8404: return QStringLiteral("找标志点的阈值已降到下限仍不成：对比度太低或噪声太大——加亮光源 / 加大曝光、降低增益");
        // 20261031 ZJH 板面拟合失败
        case 8417: return QStringLiteral("板面拟合失败：板可能拍得过斜、离焦或被遮挡");
        // 20261031 ZJH 找不到下一个标志点
        case 8418: return QStringLiteral("找不到下一个标志点：板没拍全、有反光，或倾斜过大");
        // 20261031 ZJH 标志点轮廓不是椭圆
        case 8421: return QStringLiteral("有标志点轮廓不是椭圆：反光、污渍或离焦——擦板、调光、对焦");
        // 20261031 ZJH 板描述文件标志点间距不合理
        case 8424: return QStringLiteral("板描述文件里的标志点间距不合理：描述文件可能损坏，或不是 HALCON 生成的");
        // 20261031 ZJH 图像尺寸与相机参数不符
        case 8428: return QStringLiteral("图像尺寸与相机参数不符：这批图里混了不同分辨率的图");
        // 20261031 ZJH 标志点直径定不出
        case 8430: return QStringLiteral("标志点直径定不出来：标志点太小或离焦——把板拉近（官方要求直径 ≥ 20 px）");
        // 20261031 ZJH 板方向定不出
        case 8431: return QStringLiteral("板的方向定不出来：方向标记（矩形板的三角 / 六边形板的带孔点）没拍到");
        // 20261031 ZJH 矩形板没完整落在图内
        case 8432: return QStringLiteral("标定板没有完整落在图内：矩形点阵板必须整块都在画面里");
        // 20261031 ZJH 检出的标志点数目不对
        case 8433: return QStringLiteral("检出的标志点数目不对：部分标志点被遮挡、反光，或出了画面");
        // 20261031 ZJH 标志点缩成一个点
        case 8438: return QStringLiteral("标志点在图上缩成了一个点：板离得太远或标志点太小");
        // 20261031 ZJH 没找到方向标记
        case 8439: return QStringLiteral("没找到方向标记：带三角 / 带孔的那部分没拍到或被遮挡");
        // 20261031 ZJH 标定不收敛
        case 8440: return QStringLiteral("标定没有收敛：起始焦距 / 像元尺寸（远心为放大倍率）与实际差太多，或姿态太单一——先核对镜头与相机参数");
        // 20261031 ZJH 不支持远心镜头
        case 8436: return QStringLiteral("这一步不支持远心镜头");
        // 20261031 ZJH 不支持超远心镜头
        case 8441: return QStringLiteral("这一步不支持超远心镜头");
        // 20261031 ZJH 像元尺寸非正
        case 8444: return QStringLiteral("像元尺寸必须为正：核对相机像元尺寸");
        // 20261031 ZJH 相机参数非法
        case 8447: return QStringLiteral("相机参数非法：核对镜头型号与起始参数");
        // 20261031 ZJH 焦距非正
        case 8448: return QStringLiteral("焦距必须为正：核对起始焦距");
        // 20261031 ZJH 放大倍率非正
        case 8449: return QStringLiteral("放大倍率必须为正：远心镜头要填放大倍率");
        // 20261031 ZJH 像面距非法
        case 8450: return QStringLiteral("像面距非法：倾斜镜头的像面距起始取焦距，核对焦距");
        default:   return QString();  // 不认识的码：交给调用方退回原文
    }
}

// 20261031 ZJH 给现场看的一句 HALCON 错误：认识的码出中文加原码，不认识的出原码加原文
QString CalibSolver::describeHalconError(int nCode, const QString& strHalconMessage) {
    const QString strHint = halconErrorHint(nCode);  // 认识的码给中文
    // 20260929 ZJH 认识：中文在前、原码在后（原码留给查手册 / 报技术支持）；不认识：原码 + HALCON 原文
    if (!strHint.isEmpty()) return QStringLiteral("%1（HALCON #%2）").arg(strHint).arg(nCode);
    return QStringLiteral("HALCON #%1：%2").arg(nCode).arg(strHalconMessage);  // 20261031 ZJH 不认识：原码加 HALCON 原文
}

// 20261031 ZJH 把世界平面沿板法线朝镜头平移 dLiftMm，失败时经 pErr 带回原因
bool CalibSolver::liftPlanePose(const QVector<double>& vecPose, double dLiftMm, const QString& strCameraType,
                                QVector<double>* pOut, QString* pErr) {
    // 20260929 ZJH 统一的失败出口：写原因、返回 false
    auto fail = [pErr](const QString& strWhy) {
        if (pErr) *pErr = strWhy;  // 调用方要才写
        return false;              // 失败
    };
    if (!pOut) return fail(QCoreApplication::translate("CalibSolver", "测量面抬高：内部错误，输出为空"));  // 20261031 ZJH 输出为空：调用方用错了
    // 20261031 ZJH 抬高量不是有限数：拒
    if (!std::isfinite(dLiftMm)) return fail(QCoreApplication::translate("CalibSolver", "测量面抬高必须是有限数，收到 %1 mm").arg(dLiftMm));
    // 20260929 ZJH 位姿固定 7 元（3 平移 + 3 旋转 + 1 表示码），与 CalibTable::setPlate 同一条硬校验
    if (vecPose.size() != 7) return fail(QCoreApplication::translate("CalibSolver", "测量面抬高：位姿必须是 7 元，收到 %1 元").arg(vecPose.size()));
    // 20260929 ZJH 逐元查有限，挡住上游算坏的位姿
    for (double d : vecPose) {
        // 20261031 ZJH 位姿里有 NaN 或无穷：拒
        if (!std::isfinite(d)) return fail(QCoreApplication::translate("CalibSolver", "测量面抬高：位姿含非有限数"));
    }
    // 20260929 ZJH 不抬高就原样交回——不经 HALCON 走一圈，免得表示码之类被规范化成别的写法
    if (dLiftMm == 0.0) { *pOut = vecPose; return true; }

    try {  // 20261031 ZJH HALCON 运算可能抛异常
        const HPose hoPose(calibVecToTuple(vecPose));  // 板面在相机系下的位姿
        // 20260929 ZJH 齐次矩阵 3×4 行优先 12 元：[R00 R01 R02 Tx, R10 R11 R12 Ty, R20 R21 R22 Tz]。
        // 第 3 列是板 z 轴在相机系下的方向（单位向量），第 4 列是板原点在相机系下的位置（米）
        const HTuple htMat = hoPose.PoseToHomMat3d().ConvertToTuple();
        const double dNx = htMat[2].D(), dNy = htMat[6].D(), dNz = htMat[10].D();  // 板 z 轴（= 板面法线）
        const double dTx = htMat[3].D(), dTy = htMat[7].D(), dTz = htMat[11].D();  // 板原点
        // 20260929 ZJH 法线几乎垂直于光轴时，朝向判据 dNz 的符号不可信，明确拒绝而不是猜一个方向
        if (std::fabs(dNz) < kMinNormalAlongAxis) {
            // 20261031 ZJH 报出法线与光轴的夹角
            return fail(QCoreApplication::translate("CalibSolver", "测量面抬高：参考姿态的板面几乎与光轴平行（法线与光轴夹角 %1°），判不出哪边朝镜头")
                            .arg(std::acos(std::fabs(dNz)) * 180.0 / 3.14159265358979323846, 0, 'f', 1));
        }
        // 20260929 ZJH 相机系 +z 从镜头指向景物。板 z 轴与它同向（dNz > 0，HALCON 自家板的情形）时，
        // 朝镜头 = 沿板 z 轴的负方向；反向时（码印法让 z 轴朝外）= 正方向
        const double dAlongZ = (dNz > 0.0 ? -1.0 : 1.0) * dLiftMm * kMeterPerMm;  // 沿板 z 轴挪多少（米）
        // 20260929 ZJH 有投影中心的型号（透视 / 像侧远心 / 超远心）：挪完的平面不许越过投影中心。
        // 投影中心就是相机系原点；板面到它的有向距离 = 法线·原点位置，挪 dAlongZ 后变成 dSigned + dAlongZ
        if (!isObjectSideTelecentric(strCameraType)) {
            const double dSigned = dNx * dTx + dNy * dTy + dNz * dTz;  // 投影中心到板面的有向距离（米）
            const double dSignedLifted = dSigned + dAlongZ;             // 挪完之后的有向距离（米）
            // 20260929 ZJH 变号或归零 = 平面跑到了投影中心的另一侧或正好穿过它
            if (dSigned == 0.0 || dSignedLifted == 0.0 || (dSigned > 0.0) != (dSignedLifted > 0.0)) {
                // 20261031 ZJH 报出抬高量与板面到投影中心的距离
                return fail(QCoreApplication::translate("CalibSolver", "测量面抬高 %1 mm 会越过镜头的投影中心（板面离投影中心只有 %2 mm），"
                                           "请核对板厚与工件高")
                                .arg(dLiftMm).arg(std::fabs(dSigned) / kMeterPerMm, 0, 'f', 1));
            }
        }
        // 20260929 ZJH set_origin_pose 的平移在**板自己的坐标系**里给，单位米；只挪 z = 只沿法线平移，板内坐标不动
        const HPose hoLifted = hoPose.SetOriginPose(0.0, 0.0, dAlongZ);
        *pOut = calibTupleToVec(hoLifted.ConvertToTuple());  // 交回挪好的 7 元位姿
        return true;  // 成功
    } catch (HException& e) {  // 20261031 ZJH HALCON 抛了异常
        // 20261031 ZJH 报出 HALCON 原文
        return fail(QCoreApplication::translate("CalibSolver", "测量面抬高失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
    }
}

// 20261031 ZJH 按型号的槽位表拼出起始内参的数值部分
QVector<double> CalibSolver::startCamPar(const CalibCameraSetup& setup, int nWidth, int nHeight) {
    QVector<double> vec;  // 20261031 ZJH 结果
    const QVector<CamParSlot>& vecSlots = calibCamParSlots(setup.strCameraType);  // 20261031 ZJH 该型号的槽位表
    vec.reserve(vecSlots.size());  // 20261031 ZJH 按槽位数预留容量
    for (CamParSlot slot : vecSlots) vec.push_back(slotStartValue(slot, setup, nWidth, nHeight));  // 20261031 ZJH 逐槽填起始值
    return vec;                    // 20261031 ZJH 返回起始内参
}

// 20261031 ZJH 比例标定：已知长度除以像素长度得 mm 每像素，写进输出标定表
bool CalibSolver::solveScale(double dKnownLengthMm, double dPixelLength, CalibTable* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("CalibSolver", "内部错误：输出为空"); return false; }  // 20261031 ZJH 输出为空：调用方用错了
    if (!std::isfinite(dKnownLengthMm) || dKnownLengthMm <= 0.0) {  // 20261031 ZJH 已知长度不是有限正数
        if (pErr) *pErr = QCoreApplication::translate("CalibSolver", "比例标定：已知长度必须是有限正数");                    // 20261031 ZJH 报出原因
        return false;  // 20261031 ZJH 拒
    }
    // 20260913 ZJH 像素长度也要挡 0：现场量的时候没量到（两条边没找着）就会送一个 0 进来，
    // 除下去得到 inf，再被 setScale 拒绝，报出来的错却是「mm/px 必须是有限正数」——离病因太远
    if (!std::isfinite(dPixelLength) || dPixelLength <= 0.0) {
        // 20261031 ZJH 报出量到的像素长度，提示多半没量着
        if (pErr) *pErr = QCoreApplication::translate("CalibSolver", "比例标定：像素长度必须是有限正数（量到 %1，多半是这一段没量着）")
                              .arg(dPixelLength);
        return false;  // 20261031 ZJH 拒
    }
    // 20261111 ZJH P3：输出表里已有内参层（且去得了畸变）就在去畸变后的像素上建立——像素长度是量出来的（向导里点的两点已按内参去过畸变），运行时先去畸变再套比例
    if (!pOut->setScale(dKnownLengthMm / dPixelLength, pErr, pOut->canUndistort())) return false;  // 20261031 ZJH 装进比例标定，失败时原因已由 setScale 写好
    pOut->setMapNote(QStringLiteral("比例标定：已知 %1 mm 对应 %2 px").arg(dKnownLengthMm).arg(dPixelLength));  // 20261031 ZJH 备注写明已知长度与像素长度
    return true;  // 20261031 ZJH 成功
}

// 20261111 ZJH P1：直接填像素当量（X / Y 分开）：校验与装载都在 CalibTable::setScaleXY，这里只加输出为空的防御与备注
bool CalibSolver::solveScaleXY(double dXMmPerPixel, double dYMmPerPixel, CalibTable* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("CalibSolver", "内部错误：输出为空"); return false; }  // 20261111 ZJH 输出为空：调用方用错了
    // 20261111 ZJH P3：有内参层（且去得了畸变）时，手填的像素当量记为「基于去畸变像素」，运行时先去畸变再套比例
    if (!pOut->setScaleXY(dXMmPerPixel, dYMmPerPixel, pErr, pOut->canUndistort())) return false;  // 20261111 ZJH 装进比例标定，失败时原因（点名 X 或 Y）已由 setScaleXY 写好
    // 20261111 ZJH 备注写明是手填的 X / Y；只进文件与日志，不翻译
    pOut->setMapNote(QStringLiteral("手填像素当量：X %1 mm/px，Y %2 mm/px").arg(dXMmPerPixel).arg(dYMmPerPixel));   // i18n: skip
    return true;  // 20261111 ZJH 成功
}

// 20261031 ZJH 九点（N 点）标定：薄封装，残差由标定表自己算
bool CalibSolver::solveNPoint(const QVector<CalibPointPair>& vecPoints, bool bProjective,
                              CalibTable* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("CalibSolver", "内部错误：输出为空"); return false; }  // 20261031 ZJH 输出为空：调用方用错了
    // 20261111 ZJH P3：有内参层（且去得了畸变）时，点对里的原始像素先按内参去畸变再拟合，映射记「基于去畸变像素 + 当时的内参指纹」
    if (!pOut->setNPoint(vecPoints, bProjective, pErr, pOut->canUndistort())) return false;  // 20261031 ZJH 装进九点标定，失败时原因已写好
    pOut->setMapNote(QStringLiteral("%1 点标定（%2），残差 RMS %3 mm")            // 20261031 ZJH 备注写明点数、仿射或投影、残差
                      .arg(vecPoints.size())
                      .arg(bProjective ? QStringLiteral("投影") : QStringLiteral("仿射"))
                      .arg(pOut->mapResidual().dRmsMm));
    return true;  // 20261031 ZJH 成功
}

// 20261031 ZJH 按镜头型号选平面点解位姿的 Method
QString CalibSolver::planarPoseMethodFor(const QString& strCameraType) {
    // 20260929 ZJH 物方远心 → 平面点只能走远心那张表里的 telecentric_planar（最少 3 个点对）；
    // 判定走槽位表（isObjectSideTelecentric），不按名字猜
    if (isObjectSideTelecentric(strCameraType)) {
        return QStringLiteral("telecentric_planar");  // 物方远心：正交投影下的平面位姿
    }
    return QStringLiteral("planar_analytic");  // 透视型（含像侧远心、超远心）与未知型号：沿用原来那一档
}

// 20261031 ZJH 标定板标定：逐张找板、HALCON 标定、可选的测量面抬高，回算残差并取质量评估
CalibSolveReport CalibSolver::solvePlate(const CalibPlateInput& input, CalibTable* pOut) {
    CalibSolveReport report;  // 20261031 ZJH 求解报告，缺省为失败
    if (!pOut) { report.strError = QCoreApplication::translate("CalibSolver", "内部错误：输出为空"); return report; }  // 20261031 ZJH 输出为空：调用方用错了
    if (!calibCameraTypeValid(input.setup.strCameraType)) {  // 20261031 ZJH 镜头型号不认识
        report.strError = QCoreApplication::translate("CalibSolver", "未知镜头型号：%1").arg(input.setup.strCameraType);  // 20261031 ZJH 报出型号
        return report;  // 20261031 ZJH 返回失败
    }
    if (input.vecImages.size() < kMinPoses) {  // 20261031 ZJH 图不够
        report.strError = QCoreApplication::translate("CalibSolver", "标定板标定至少要 %1 张不同姿态的图，收到 %2 张")  // 20261031 ZJH 报出至少要几张
                              .arg(kMinPoses).arg(input.vecImages.size());
        return report;  // 20261031 ZJH 返回失败
    }
    // 20260913 ZJH 板描述文件走与模板/模型同一条路径规矩（相对 recipes/、支持 ${环境变量}）。
    // 存在性在这里就查：HALCON 找不到板文件时报的是一个通用的文件错，看不出是「板」的问题
    // 20261108 ZJH T3：内置板描述文件（${APPDIR}/calib/；老写法 ${HALCONROOT}/calib/<内置名> 映射到内置）走 calibResolvePlateDescr
    const QString strDescr = calibResolvePlateDescr(input.strPlateDescr);
    if (strDescr.isEmpty() || !QFileInfo::exists(strDescr)) {  // 20261031 ZJH 板描述文件为空或不存在
        report.strError = QCoreApplication::translate("CalibSolver", "标定板描述文件不存在：%1").arg(strDescr);  // 20261031 ZJH 报出展开后的路径
        return report;  // 20261031 ZJH 返回失败
    }
    if (input.nRefPoseIndex < 0 || input.nRefPoseIndex >= input.vecImages.size()) {                   // 20261031 ZJH 参考姿态序号越界
        report.strError = QCoreApplication::translate("CalibSolver", "参考姿态序号 %1 超出范围（共 %2 张）")        // 20261031 ZJH 报出序号与张数
                              .arg(input.nRefPoseIndex).arg(input.vecImages.size());
        return report;  // 20261031 ZJH 返回失败
    }
    // 20260929 ZJH 测量面高度的两个数在解标定之前就查：标定一跑几秒到几十秒，别等跑完才说填错了
    const QString strPlaneErr = checkMeasurePlaneInput(input.dPlateThicknessMm, input.dPartHeightMm);
    if (!strPlaneErr.isEmpty()) { report.strError = strPlaneErr; return report; }  // 20261031 ZJH 两个数不合法：报原因

    try {  // 20261031 ZJH HALCON 运算可能抛异常，统一在末尾接住
        int nWidth = 0, nHeight = 0;  // 20261031 ZJH 图幅
        {
            // 20260913 ZJH 图像尺寸从**第一张图**取，不让用户填：填错了会让主点起始值偏到画面外
            const HImage& hoFirst = input.vecImages.front();
            Hlong nW = 0, nH = 0;  // 20261031 ZJH HALCON 给的宽高
            hoFirst.GetImageSize(&nW, &nH);  // 20261031 ZJH 取第一张图的尺寸
            nWidth = static_cast<int>(nW);   // 20261031 ZJH 宽
            nHeight = static_cast<int>(nH);  // 20261031 ZJH 高
        }
        if (nWidth <= 0 || nHeight <= 0) {   // 20261031 ZJH 图幅非法
            report.strError = QCoreApplication::translate("CalibSolver", "第一张标定图尺寸非法");  // 20261031 ZJH 报出原因
            return report;                   // 20261031 ZJH 返回失败
        }

        const QVector<double> vecStart = CalibSolver::startCamPar(input.setup, nWidth, nHeight);  // 20261031 ZJH 按型号拼起始内参
        HCalibData calibData;  // 20261031 ZJH 标定句柄
        // 20261107 ZJH 一个相机一块板、起始内参、板描述文件（与单张找板 findPlateOne 同一段）
        initPlateCalibData(&calibData, HCamPar(calibMakeCamParTuple(input.setup.strCameraType, vecStart)), strDescr);

        // 20260913 ZJH 逐张找板。**一张失败不放弃整批**：现场十几张里有一两张没拍全是常态，
        // 记下序号让向导标红即可。姿态序号沿用图序号（HALCON 允许稀疏），这样报告里的序号与用户看到的图一一对应
        // 20260929 ZJH 失败先按板型放宽平滑重试一次；仍失败则把原因（中文 + 原码）与序号一起记下
        const CalibBoardKind eBoard = calibBoardKindFromDescr(strDescr);  // 决定能放宽哪个参数
        for (int i = 0; i < input.vecImages.size(); ++i) {                // 20261031 ZJH 逐张找板
            bool bRetried = false;  // 是不是靠重试才找到
            int nCode = 0;          // 默认参数那次的错误码
            QString strMsg;         // 与原文
            if (findCalibObjectWithRetry(calibData, input.vecImages[i], i, eBoard, &bRetried, &nCode, &strMsg)) {  // 20261031 ZJH 找到了
                ++report.nUsedPoses;  // 20261031 ZJH 找到板的姿态又多一张
                // 20260929 ZJH 救回来的记一笔：能用，但这张多半偏噪 / 偏暗
                if (bRetried) {
                    report.lstRetriedNotes << QCoreApplication::translate("CalibSolver", "第 %1 张：默认参数没找到板（%2），加大平滑 %3=%4 后找到——"  // 20261031 ZJH 记一句：这张靠放宽参数才找到，建议重拍
                                                             "这张多半偏噪或偏暗，建议按采图建议重拍")
                                                  .arg(i + 1).arg(describeHalconError(nCode, strMsg))
                                                  .arg(QLatin1String(findRetryFor(eBoard).szName))
                                                  .arg(findRetryFor(eBoard).dValue);
                }
            } else {  // 20261031 ZJH 没找到
                report.vecFailedImages.push_back(i);  // 20261031 ZJH 记下失败图号
                // 20261031 ZJH 记下这张的失败原因（中文加原码）
                report.lstFailedReasons << QCoreApplication::translate("CalibSolver", "第 %1 张：%2").arg(i + 1).arg(plateFindFailure(nCode, strMsg, input.vecImages[i]));   // 20261107 ZJH #8404 时可能追加改板型
            }
        }
        if (report.nUsedPoses < kMinPoses) {  // 20261031 ZJH 找到板的图不够
            // 20261031 ZJH 报出找到几张，提示检查板是否拍全、反光、描述文件
            report.strError = QCoreApplication::translate("CalibSolver", "只在 %1 张图里找到标定板（至少要 %2 张）：检查板是否拍全、"
                                             "有无反光、板描述文件是否与实物一致")
                                  .arg(report.nUsedPoses).arg(kMinPoses);
            return report;  // 20261031 ZJH 返回失败
        }
        if (report.vecFailedImages.contains(input.nRefPoseIndex)) {  // 20261031 ZJH 参考姿态那张没找到板
            // 20261031 ZJH 报出是第几张，建议换一张或重拍
            report.strError = QCoreApplication::translate("CalibSolver", "参考姿态那张图（第 %1 张）没找到标定板，"
                                             "换一张作参考或重拍这一张").arg(input.nRefPoseIndex + 1);
            return report;  // 20261031 ZJH 返回失败
        }

        report.dHalconErrorPx = calibData.CalibrateCameras();  // 20261031 ZJH 标定，返回 HALCON 的重投影误差

        const HTuple htCamPar = calibData.GetCalibData(HString("camera"), HTuple(0), HTuple("params"));  // 20261031 ZJH 解出的内参（带型号字符串）
        QString strTypeBack;  // 20261031 ZJH 型号名
        QVector<double> vecCamPar;  // 20261031 ZJH 内参数值部分
        if (!calibSplitCamParTuple(htCamPar, &strTypeBack, &vecCamPar)) {  // 20261031 ZJH 内参格式不认识
            // 20261031 ZJH 报出内参长度
            report.strError = QCoreApplication::translate("CalibSolver", "标定结果的内参格式不认识（长度 %1）").arg(htCamPar.Length());
            return report;          // 20261031 ZJH 返回失败
        }

        // 20260913 ZJH 位姿索引是**两元** [标定物号, 姿态号]，不是一个数。传一个数不会报错，
        // 只会取到别的东西——这是 get_calib_data 最容易用错的一处
        // 20260929 ZJH 更正：原注释写的是 [相机号, 姿态号]；26.05 文档为 [CalibObjIdx, CalibObjPoseIdx]。
        // 单板单相机时两者都是 0、读数不受影响，但以后接多板时照旧注释去填会取错板
        HTuple htPoseIdx(static_cast<Hlong>(0));
        htPoseIdx = htPoseIdx.TupleConcat(HTuple(static_cast<Hlong>(input.nRefPoseIndex)));  // 20261031 ZJH 再接上参考姿态序号
        HTuple htPose = calibData.GetCalibData(HString("calib_obj_pose"), htPoseIdx, HTuple("pose"));  // 20261031 ZJH 取参考姿态下板的位姿

        // 20260913 ZJH 把世界原点从板中心挪到用户指定处。set_origin_pose 的平移单位是**米**
        if (input.dOriginDxMm != 0.0 || input.dOriginDyMm != 0.0) {
            const HPose hoShifted = HPose(htPose).SetOriginPose(input.dOriginDxMm * kMeterPerMm,  // 20261031 ZJH 在板自己的坐标系里平移原点（米）
                                                                input.dOriginDyMm * kMeterPerMm, 0.0);
            htPose = hoShifted.ConvertToTuple();  // 20261031 ZJH 换成挪过原点的位姿
        }

        CalibPlateData plate;                     // 20261031 ZJH 要装进标定表的模型数据
        plate.strCameraType = strTypeBack;        // 20261031 ZJH 型号
        plate.vecCamPar     = vecCamPar;          // 20261031 ZJH 内参
        plate.vecPose       = calibTupleToVec(htPose);  // 20261031 ZJH 参考姿态的位姿（板面）
        plate.strPlateDescr = QFileInfo(strDescr).fileName();  // 20261031 ZJH 只记板描述文件的文件名
        plate.nImageWidth   = nWidth;                   // 20261031 ZJH 图幅宽
        plate.nImageHeight  = nHeight;                  // 20261031 ZJH 图幅高
        plate.nPoseCount    = report.nUsedPoses;        // 20261031 ZJH 参与的姿态数

        QString strErr;  // 20261031 ZJH 错误原因
        // 20260929 ZJH 测量面抬高**先算好、先校验**，再碰 pOut：不合法时 pOut 保持调用前的样子，不留半截状态
        const double dLiftMm = input.dPartHeightMm - input.dPlateThicknessMm;  // 被测面比板面高多少（朝镜头为正）
        QVector<double> vecMeasPose = plate.vecPose;                           // 生产用的世界平面；不抬高时就是板面
        if (!CalibSolver::liftPlanePose(plate.vecPose, dLiftMm, strTypeBack, &vecMeasPose, &strErr)) {  // 20261031 ZJH 抬高失败（输入非法、板面几乎平行光轴、越过投影中心）
            report.strError = strErr;  // 20261031 ZJH 报出原因
            return report;             // 20261031 ZJH 返回失败
        }
        // 20260929 ZJH 残差要在**板面**上回算（只有板面有真值），所以另起一份板面那一层的标定表专门算残差；
        // pOut 最后一次性写入测量面那一层。不抬高时两层相同，多建一份表只是标定期的一点开销
        CalibTable tblSurface;  // 板面那一层的标定，只用于回算残差
        // 20260929 ZJH 板面这一层都装不进 = 解出来的参数本身不对，按发散报
        if (!tblSurface.setPlate(plate, &strErr)) { report.strError = unusableResultError(report.dHalconErrorPx, strErr); return report; }

        // ====================================================================
        // 20260913 ZJH 残差：用**最终落盘的那套模型**回算，不直接抄 calibrate_cameras 的返回值。
        //
        // 两者不是一回事，这一点很要紧：HALCON 返回的是全部姿态、全部观测在优化器内部的平均重投影误差；
        // 而生产时真正被用到的只有「这一套内参 + 参考姿态」这一个组合，还可能被 set_origin_pose 挪过原点。
        // 现场关心的是后者能保证多少 µm，所以这里拿参考姿态的观测点逐点回算：
        //   · 板上标记点的世界坐标（get_calib_data 'calib_obj' 'x'/'y'，单位米）→ 减去原点平移 → mm
        //   · 观测到的像素坐标（get_calib_data_observ_points）
        //   · 正向：像素 → 世界，与板上真值比 → mm 残差
        //   · 反向：世界 → 像素，与观测比 → px 残差
        // HALCON 那个数仍然照实记在 dHalconErrorPx 里，两个都给，谁也不替代谁。
        // ====================================================================
        const HTuple htObjX = calibData.GetCalibData(HString("calib_obj"), HTuple(0), HTuple("x"));
        const HTuple htObjY = calibData.GetCalibData(HString("calib_obj"), HTuple(0), HTuple("y"));  // 20261031 ZJH 标记点板坐标 Y（米）
        HTuple htRow, htCol, htIndex, htObsPose;  // 20261031 ZJH 参考姿态的观测行列、标志点序号与位姿
        calibData.GetCalibDataObservPoints(0, 0, input.nRefPoseIndex, &htRow, &htCol, &htIndex, &htObsPose);  // 20261031 ZJH 取参考姿态的观测点

        CalibResidual res;  // 20261031 ZJH 参考姿态上的回算残差
        double dSumSqMm = 0.0, dSumSqPx = 0.0;  // 20261031 ZJH 物理残差与像素残差的平方和
        const Hlong nObs = std::min<Hlong>(htRow.Length(), htCol.Length());  // 20261031 ZJH 观测点数，行列两组取短的
        for (Hlong k = 0; k < nObs; ++k) {      // 20261031 ZJH 逐个观测点回算
            const Hlong nIdx = (k < htIndex.Length()) ? htIndex[k].L() : k;  // 20261031 ZJH 该观测对应的标志点序号，缺了就按顺序
            if (nIdx < 0 || nIdx >= htObjX.Length() || nIdx >= htObjY.Length()) continue;  // 20261031 ZJH 序号越界：跳过
            // 板坐标（米）→ 世界坐标（mm，已按 set_origin_pose 挪过原点，所以这里同样要减）
            const double dTrueXMm = tupleAt(htObjX, nIdx) / kMeterPerMm - input.dOriginDxMm;
            const double dTrueYMm = tupleAt(htObjY, nIdx) / kMeterPerMm - input.dOriginDyMm;  // 20261031 ZJH 真值 Y（mm），同样扣原点平移
            const double dObsRow = tupleAt(htRow, k);  // 20261031 ZJH 观测行坐标
            const double dObsCol = tupleAt(htCol, k);  // 20261031 ZJH 观测列坐标
            double dX = 0.0, dY = 0.0, dRow = 0.0, dCol = 0.0;  // 20261031 ZJH 正向换算的世界坐标与反向换算的像素坐标
            // 20260929 ZJH 走板面那一层（tblSurface）：标志点在板面上，拿抬高后的平面去比会把视差算成标定误差
            if (!tblSurface.pixelToWorldMm(dObsRow, dObsCol, &dX, &dY)) continue;
            if (!tblSurface.worldMmToPixel(dTrueXMm, dTrueYMm, &dRow, &dCol)) continue;  // 20261031 ZJH 世界真值换回像素，失败就跳过
            const double dErrMm = std::hypot(dX - dTrueXMm, dY - dTrueYMm);              // 20261031 ZJH 物理残差（mm）
            const double dErrPx = std::hypot(dRow - dObsRow, dCol - dObsCol);            // 20261031 ZJH 像素残差（px）
            dSumSqMm += dErrMm * dErrMm;  // 20261031 ZJH 累加物理残差平方
            dSumSqPx += dErrPx * dErrPx;  // 20261031 ZJH 累加像素残差平方
            res.dMaxMm = std::max(res.dMaxMm, dErrMm);  // 20261031 ZJH 更新物理残差最大值
            res.dMaxPx = std::max(res.dMaxPx, dErrPx);  // 20261031 ZJH 更新像素残差最大值
            ++res.nCount;                 // 20261031 ZJH 回算成功的点又多一个
        }
        if (res.nCount > 0) {             // 20261031 ZJH 有点才算均方根
            res.dRmsMm = std::sqrt(dSumSqMm / res.nCount);  // 20261031 ZJH 物理残差均方根
            res.dRmsPx = std::sqrt(dSumSqPx / res.nCount);  // 20261031 ZJH 像素残差均方根
        }

        // 20260929 ZJH 残差算完，才把测量面那一层写进 pOut（setPlate 会清掉残差与备注，所以两者都在它之后补）
        plate.vecPose = vecMeasPose;
        if (!pOut->setPlate(plate, &strErr)) { report.strError = strErr; return report; }  // 20261031 ZJH 装进输出标定表，失败就报原因
        pOut->setIntrinsicsResidual(res);  // 20261031 ZJH 补上残差
        report.residual = res;   // 20261031 ZJH 报告里也带一份

        // 20261031 ZJH 备注写明型号、姿态数、板、HALCON 重投影与回算残差，以及测量面抬高
        pOut->setIntrinsicsNote(QStringLiteral("标定板标定：%1，%2 张姿态，板 %3，HALCON 重投影 %4 px，"
                                     "参考姿态回算 RMS %5 px / %6 mm")
                          .arg(strTypeBack)
                          .arg(report.nUsedPoses)
                          .arg(plate.strPlateDescr)
                          .arg(report.dHalconErrorPx, 0, 'g', 4)
                          .arg(res.dRmsPx, 0, 'g', 4)
                          .arg(res.dRmsMm, 0, 'g', 4)
                      + measurePlaneNote(input.dPlateThicknessMm, input.dPartHeightMm));
        // 20260913 ZJH M5-T2 Q1：顺手取质量评估。**只能在这里取**——内参的标准差与逐姿态观测
        // 只存在于这个标定句柄里，落进 calib.json 的只有最终参数，出了这个作用域就再也算不出来了
        QVector<int> vecUsed;
        vecUsed.reserve(input.vecImages.size());  // 20261031 ZJH 按总张数预留容量
        for (int i = 0; i < input.vecImages.size(); ++i) {  // 20261031 ZJH 逐张挑出参与标定的图号
            if (!report.vecFailedImages.contains(i)) vecUsed.push_back(i);  // 20261031 ZJH 没失败的图就算参与了标定
        }
        // 20260929 ZJH 带上板型与原图：按官方门槛逐图查标志点直径 / 对比度 / 过曝 / 均匀度，张数按板型提示
        CalibQualityOptions qopt;
        qopt.eBoard = calibBoardKindFromDescr(strDescr);  // 20261031 ZJH 板型由板描述文件扩展名判
        qopt.pImages = &input.vecImages;                  // 20261031 ZJH 带上原图，逐图查采图质量
        // 20261031 ZJH 取质量评估报告
        report.quality = calibAssessQuality(calibData, strTypeBack, nWidth, nHeight, vecUsed,
                                            report.dHalconErrorPx, qopt);

        report.bOk = true;  // 20261031 ZJH 标定成功
        return report;      // 20261031 ZJH 返回成功报告
    } catch (HException& e) {  // 20261031 ZJH HALCON 抛了异常
        // 20260929 ZJH 认识的码出中文原因（如 #8440 不收敛），不认识的保留原文
        // 20261031 ZJH 报出失败原因，错误码走中文对照
        report.strError = QCoreApplication::translate("CalibSolver", "标定失败：%1")
                              .arg(describeHalconError(static_cast<int>(e.ErrorCode()), QString::fromUtf8(e.ErrorMessage().Text())));
        return report;  // 20261031 ZJH 返回失败报告
    }
}

// 20261107 ZJH 单张找圆点板（标定向导采一张就当场找一遍）：句柄与找板都与 solvePlate 同一段，只是图只有这一张、姿态号 0
CalibBoardFindResult CalibSolver::findPlateOne(const QString& strPlateDescr, const CalibCameraSetup& setup, const HImage& hoImage) {
    CalibBoardFindResult out;  // 20261107 ZJH 结果，缺省为没找到
    if (!calibCameraTypeValid(setup.strCameraType)) {   // 20261107 ZJH 镜头型号不认识：拼不出起始内参
        out.strError = QCoreApplication::translate("CalibSolver", "未知镜头型号：%1").arg(setup.strCameraType);  // 20261107 ZJH 报出型号
        return out;   // 20261107 ZJH 交回：型号不认识
    }
    if (strPlateDescr.trimmed().isEmpty()) {            // 20261107 ZJH 没给板描述文件
        out.strError = QCoreApplication::translate("CalibSolver", "没选板描述文件（.descr / .cpd）");  // 20261107 ZJH 报出原因
        return out;   // 20261107 ZJH 交回：没板描述文件
    }
    // 20261107 ZJH 板描述文件走与求解同一条路径规矩（相对 recipes/、支持 ${环境变量}），存在性当场查（同 solvePlate 的理由）
    // 20261108 ZJH T3：内置板描述文件同 solvePlate（calibResolvePlateDescr）
    const QString strDescr = calibResolvePlateDescr(strPlateDescr);
    if (strDescr.isEmpty() || !QFileInfo::exists(strDescr)) {   // 20261107 ZJH 板描述文件为空或不存在
        out.strError = QCoreApplication::translate("CalibSolver", "标定板描述文件不存在：%1").arg(strDescr);  // 20261107 ZJH 报出展开后的路径
        return out;   // 20261107 ZJH 交回：找不到板描述文件
    }
    if (!hoImage.IsInitialized()) {                     // 20261107 ZJH 没图
        out.strError = QCoreApplication::translate("CalibSolver", "没有板图");  // 20261107 ZJH 报出原因
        return out;   // 20261107 ZJH 交回：没图
    }
    try {   // 20261107 ZJH HALCON 运算可能抛异常，统一在末尾接住
        Hlong nW = 0, nH = 0;               // 20261107 ZJH 这张图的宽高
        hoImage.GetImageSize(&nW, &nH);     // 20261107 ZJH 起始主点取图心，要这张图自己的图幅
        if (nW <= 0 || nH <= 0) {           // 20261107 ZJH 图幅非法
            out.strError = QCoreApplication::translate("CalibSolver", "板图尺寸非法");  // 20261107 ZJH 报出原因
            return out;   // 20261107 ZJH 交回：图幅非法
        }
        // 20261107 ZJH 起始内参按型号与这张图拼（同 solvePlate：现场只填型号、焦距、像元尺寸）
        const QVector<double> vecStart = CalibSolver::startCamPar(setup, static_cast<int>(nW), static_cast<int>(nH));
        HCalibData data;   // 20261107 ZJH 只为这一张建的标定句柄
        initPlateCalibData(&data, HCamPar(calibMakeCamParTuple(setup.strCameraType, vecStart)), strDescr);   // 20261107 ZJH 与 solvePlate 同一段
        bool bRetried = false;   // 20261107 ZJH 是不是靠放宽平滑才找到
        int nCode = 0;           // 20261107 ZJH 默认参数那次的 HALCON 错误码
        QString strMsg;          // 20261107 ZJH 与原文
        // 20261107 ZJH 找板：与 solvePlate 逐张找板是同一个函数（先默认参数、失败按板型放宽平滑再试一次）
        if (!findCalibObjectWithRetry(data, hoImage, 0, calibBoardKindFromDescr(strDescr), &bRetried, &nCode, &strMsg)) {
            out.strError = plateFindFailure(nCode, strMsg, hoImage);   // 20261107 ZJH 与求解报告里「第 N 张：」后面那一段同一句（#8404 时可能追加改板型）
            return out;   // 20261107 ZJH 交回：没找到板
        }
        out.bRetried = bRetried;   // 20261107 ZJH 记下是不是靠重试找到的（向导提示重拍）
        HTuple htRow, htCol, htIndex, htPose;   // 20261107 ZJH 这一张的观测行列、标志点序号与位姿
        data.GetCalibDataObservPoints(0, 0, 0, &htRow, &htCol, &htIndex, &htPose);   // 20261107 ZJH 取找到的标志点
        const Hlong nObs = std::min<Hlong>(htRow.Length(), htCol.Length());   // 20261107 ZJH 行列两组取短的
        out.vecPoints.reserve(static_cast<qsizetype>(nObs));                 // 20261107 ZJH 按点数预留
        for (Hlong k = 0; k < nObs; ++k) out.vecPoints.push_back(QPointF(htCol[k].D(), htRow[k].D()));   // 20261107 ZJH x = 列、y = 行
        // 20261107 ZJH 标志点轮廓（画在图上给人看）：取不到不算找板失败——点已经在了，没有轮廓就画点
        try {
            const HXLDCont hoMarks = data.GetCalibDataObservContours("marks", 0, 0, 0);   // 20261107 ZJH 每个标志点一条椭圆轮廓
            const Hlong nCont = hoMarks.CountObj();                                        // 20261107 ZJH 轮廓条数
            for (Hlong i = 1; i <= nCont; ++i) {                                           // 20261107 ZJH HALCON 对象下标从 1 起
                HTuple htCr, htCc;                                                         // 20261107 ZJH 这一条的行列
                hoMarks.SelectObj(i).GetContourXld(&htCr, &htCc);                          // 20261107 ZJH 取第 i 条轮廓的点
                QVector<QPointF> vecC;                                                     // 20261107 ZJH 这一条（x = 列、y = 行）
                const Hlong nPts = std::min<Hlong>(htCr.Length(), htCc.Length());          // 20261107 ZJH 行列两组取短的
                vecC.reserve(static_cast<qsizetype>(nPts));                                // 20261107 ZJH 按点数预留
                for (Hlong k = 0; k < nPts; ++k) vecC.push_back(QPointF(htCc[k].D(), htCr[k].D()));   // 20261107 ZJH 逐点转过来
                out.vecContours.push_back(vecC);                                           // 20261107 ZJH 收下这一条
            }
        } catch (HException&) {
            out.vecContours.clear();   // 20261107 ZJH 轮廓取不全：整个不要（不画半截），界面退回画点
        }
        out.bOk = true;   // 20261107 ZJH 找到板
        return out;       // 20261107 ZJH 交回：找到，带点与轮廓
    } catch (HException& e) {   // 20261107 ZJH HALCON 抛了异常（建句柄、取观测）
        out.vecPoints.clear();     // 20261107 ZJH 半截的点不交出去
        out.vecContours.clear();   // 20261107 ZJH 同上
        out.strError = describeHalconError(static_cast<int>(e.ErrorCode()), QString::fromUtf8(e.ErrorMessage().Text()));   // 20261107 ZJH 认识的码出中文
        return out;   // 20261107 ZJH 交回：没找到
    }
}

// 20261107 ZJH 单张找编码板：检测器与「能不能用」的判据都与 solveCodedBoard 逐张检测同一段
CalibBoardFindResult CalibSolver::findCodedBoardOne(const CalibCodedBoardSpec& spec, const HImage& hoImage) {
    CalibBoardFindResult out;   // 20261107 ZJH 结果，缺省为没找到
    if (!hoImage.IsInitialized()) {   // 20261107 ZJH 没图
        out.strError = QCoreApplication::translate("CalibSolver", "没有板图");  // 20261107 ZJH 报出原因
        return out;   // 20261107 ZJH 交回：没图
    }
    // 20261107 ZJH 检测这一张（检测器自己接 HALCON 异常、查格距）；能不能用与结果拼法抽成 codedFindResult（20261108 ZJH T3 认板型共用）
    return codedFindResult(CalibCodedBoardDetector::detect(hoImage, spec));
}

// ============================================================================
// 20260913 ZJH M5-T2 Q2 校验
// ============================================================================

// 20261031 ZJH 实物校验：已知长度两端的像素坐标映到世界求距离，与标称比偏差
CalibLengthCheck CalibSolver::verifyKnownLength(const abi::ICalibView& calib,
                                                double dRow1, double dCol1, double dRow2, double dCol2,
                                                double dNominalMm) {
    CalibLengthCheck out;  // 20261031 ZJH 校验结果
    out.dNominalMm = dNominalMm;  // 20261031 ZJH 标称长度照实带上
    if (!calib.hasScale()) { out.strError = QCoreApplication::translate("CalibSolver", "没有标定"); return out; }  // 20261031 ZJH 没有标定：校验不了
    if (!std::isfinite(dNominalMm) || dNominalMm <= 0.0) {  // 20261031 ZJH 标称长度不是有限正数
        out.strError = QCoreApplication::translate("CalibSolver", "标称长度必须是有限正数，收到 %1").arg(dNominalMm);        // 20261031 ZJH 报出收到的值
        return out;  // 20261031 ZJH 返回失败
    }
    double dX1 = 0.0, dY1 = 0.0, dX2 = 0.0, dY2 = 0.0;  // 20261031 ZJH 两端点的世界坐标
    // 20260913 ZJH 精确档：两端各自映到世界再求距离。用局部比例近似去校验标定是循环论证
    //（近似本身就带着这套标定的误差，量出来当然「准」）
    if (!calib.pixelToWorldMm(dRow1, dCol1, &dX1, &dY1) || !calib.pixelToWorldMm(dRow2, dCol2, &dX2, &dY2)) {
        out.strError = QCoreApplication::translate("CalibSolver", "这两个像素点映不到世界平面");  // 20261031 ZJH 两端点任一映射失败
        return out;  // 20261031 ZJH 返回失败
    }
    out.dMeasuredMm = std::hypot(dX2 - dX1, dY2 - dY1);  // 20261031 ZJH 实测长度
    // 20260913 ZJH 偏差**带符号**：量偏大与量偏小是两种不同的问题（前者多半是比例偏大或板放低了，
    // 后者反之），取绝对值会把这条线索抹掉
    out.dDeviationMm = out.dMeasuredMm - dNominalMm;
    out.dRelative = out.dDeviationMm / dNominalMm;  // 20261031 ZJH 相对偏差
    out.bOk = true;  // 20261031 ZJH 校验成功
    return out;      // 20261031 ZJH 返回结果
}

// 20261031 ZJH 留出法校验：前 nTrainPoses 张解标定，其余当没见过的观测去量误差
CalibHoldoutResult CalibSolver::holdoutValidate(const CalibPlateInput& input, int nTrainPoses) {
    CalibHoldoutResult out;  // 20261031 ZJH 校验结果
    const qsizetype nTotal = input.vecImages.size();   // 20260929 ZJH 全部标定图张数；与容器同型不收窄
    // 20260913 ZJH 训练集本身要够解得动（kMinPoses），留出集至少要留 1 张，否则这个校验没有意义
    if (nTrainPoses < kMinPoses || nTrainPoses >= nTotal) {
        out.strError = QCoreApplication::translate("CalibSolver", "留出法：训练张数要在 %1 到 %2 之间，收到 %3")  // 20261031 ZJH 训练张数不合法
                           .arg(kMinPoses).arg(nTotal - 1).arg(nTrainPoses);
        return out;  // 20261031 ZJH 返回失败
    }

    // ---- 1) 只用训练集解标定 ----
    CalibPlateInput trainInput = input;  // 20261031 ZJH 训练集输入：复制一份，下面只留前几张图
    trainInput.vecImages = input.vecImages.mid(0, nTrainPoses);  // 20261031 ZJH 只取前 nTrainPoses 张
    trainInput.nRefPoseIndex = 0;        // 20261031 ZJH 训练集里以第 0 张为参考姿态
    CalibTable trained;                  // 20261031 ZJH 训练出的标定
    const CalibSolveReport rTrain = CalibSolver::solvePlate(trainInput, &trained);  // 20261031 ZJH 只用训练集解标定
    if (!rTrain.bOk) { out.strError = QCoreApplication::translate("CalibSolver", "训练集标定失败：%1").arg(rTrain.strError); return out; }  // 20261031 ZJH 训练集都解不出：校验不了
    out.nTrainPoses = rTrain.nUsedPoses;  // 20261031 ZJH 训练集实际用上的张数
    out.dFitRmsPx = rTrain.dHalconErrorPx;  // 20261031 ZJH 训练集上 HALCON 给的拟合残差

    try {  // 20261031 ZJH HALCON 运算可能抛异常
        const QString strDescr = calibResolvePlateDescr(input.strPlateDescr);  // 20261031 ZJH 板描述文件展开成全路径（20261108 ZJH T3 内置映射同 solvePlate）
        const HCamPar hoCamPar(calibMakeCamParTuple(trained.plate().strCameraType, trained.plate().vecCamPar));  // 20261031 ZJH 训练出来的内参

        // ---- 2) 在留出集上找板。**内参固定用训练出来的那套**，只解位姿 ----
        // 另建一个 HCalibData 只为借它的 find_calib_object 与板模型；位姿**不**由它算——
        // 那会连内参一起再优化一遍，就不是「留出」了。位姿由下面的 vector_to_pose 在内参固定的前提下单独解
        HCalibData testData;
        initPlateCalibData(&testData, hoCamPar, strDescr);  // 20261107 ZJH 一个相机一块板，内参固定用训练出来的那套
        QVector<int> vecTestPoses;  // 20261031 ZJH 找到板的留出图序号
        // 20260929 ZJH 找板规则与训练集一致（含同一次放宽重试）：否则训练那边能救回的图，到留出这边被悄悄丢掉
        const CalibBoardKind eBoard = calibBoardKindFromDescr(strDescr);
        for (int i = nTrainPoses; i < nTotal; ++i) {  // 20261031 ZJH 逐张留出图找板
            bool bRetried = false;  // 留出这边不单独报重试，只管找没找到
            int nCode = 0;          // 20261031 ZJH 找板失败时的 HALCON 错误码
            QString strMsg;         // 20261031 ZJH 与原文
            // 20260929 ZJH 这一张没检出就跳过，不让一张坏图废掉整个校验
            if (findCalibObjectWithRetry(testData, input.vecImages[i], i, eBoard, &bRetried, &nCode, &strMsg)) {
                vecTestPoses.push_back(i);  // 20261031 ZJH 找到板：收进留出集
            }
        }
        if (vecTestPoses.isEmpty()) {       // 20261031 ZJH 留出集一张都没找到板
            out.strError = QCoreApplication::translate("CalibSolver", "留出集里一张也没找到标定板");  // 20261031 ZJH 报出原因
            return out;                     // 20261031 ZJH 返回失败
        }
        out.nTestPoses = static_cast<int>(vecTestPoses.size());   // 20260929 ZJH 结果字段是 int；留出集几张到几十张

        // 板上标记点的真值（板坐标系，单位米）
        QVector<double> vecObjX, vecObjY;
        if (!calibObjectMarks(testData, &vecObjX, &vecObjY)) {   // 20261012 ZJH Q6-T5：与单图重投影共用
            out.strError = QCoreApplication::translate("CalibSolver", "取不到标定板的标记点真值");  // 20261031 ZJH 取不到真值
            return out;  // 20261031 ZJH 返回失败
        }

        // 20261012 ZJH Q6-T5：逐张换算抽成 accumulatePoseReprojection（单图重投影也用它）；
        // 同样的点、同样的累计顺序、最大值同样从 0 起，结果与抽出前逐位相同
        ReprojAccum acc;
        for (int nIdx : vecTestPoses) {     // 20261031 ZJH 逐张留出图解位姿并累计误差
            accumulatePoseReprojection(testData, nIdx, trained.plate(), hoCamPar, vecObjX, vecObjY, &acc);  // 20261031 ZJH 内参固定，现解位姿再回算
        }
        out.nTestPoints = acc.nPoints;      // 换算成功的点数
        out.dHoldoutMaxMm = acc.dMaxMm;     // 世界误差最大值
        out.dHoldoutMaxPx = acc.dMaxPx;     // 像素误差最大值
        if (out.nTestPoints < 1) {          // 20261031 ZJH 一个点都没换算成
            out.strError = QCoreApplication::translate("CalibSolver", "留出集上一个点也没能换算，给不出精度");  // 20261031 ZJH 报出原因
            return out;                     // 20261031 ZJH 返回失败
        }
        out.dHoldoutRmsMm = std::sqrt(acc.dSumSqMm / out.nTestPoints);                        // 20261031 ZJH 留出集世界误差均方根
        out.dHoldoutRmsPx = std::sqrt(acc.dSumSqPx / out.nTestPoints);                        // 20261031 ZJH 留出集像素误差均方根
        out.bOk = true;  // 20261031 ZJH 校验成功
        return out;      // 20261031 ZJH 返回结果
    } catch (HException& e) {  // 20261031 ZJH HALCON 抛了异常
        // 20260929 ZJH 同上，错误码走中文对照
        // 20261031 ZJH 报出失败原因，错误码走中文对照
        out.strError = QCoreApplication::translate("CalibSolver", "留出法校验失败：%1")
                           .arg(describeHalconError(static_cast<int>(e.ErrorCode()), QString::fromUtf8(e.ErrorMessage().Text())));
        return out;  // 20261031 ZJH 返回失败
    }
}

// 20261012 ZJH Q6-T5 精度体检第 5 步：单张板图按已有内参算重投影。换算与留出法同一段（accumulatePoseReprojection）
CalibPlateReprojection CalibSolver::plateReprojection(const CalibPlateData& plate, const QString& strPlateDescr,
                                                      const HImage& hoImage) {
    CalibPlateReprojection out;  // 20261031 ZJH 结果，缺省为失败
    // 20261012 ZJH 没有板标定的内参就无从比起（比例 / 九点标定的工位第 5 步本不适用，走到这里是调用方没拦）
    if (plate.vecCamPar.isEmpty() || !calibCameraTypeValid(plate.strCameraType)) {
        out.strError = QCoreApplication::translate("CalibSolver", "这个工位没有标定板标定的内参，算不了重投影");  // 20261031 ZJH 报出原因
        return out;   // 返回失败：没内参
    }
    // 20261012 ZJH 标定只记了板描述文件的文件名，找板要全路径，必须由调用方给
    if (strPlateDescr.trimmed().isEmpty()) {
        out.strError = QCoreApplication::translate("CalibSolver", "没选板描述文件（.descr / .cpd）");  // 20261031 ZJH 报出原因
        return out;   // 返回失败：没板描述文件
    }
    if (!hoImage.IsInitialized()) {  // 20261031 ZJH 图未初始化
        out.strError = QCoreApplication::translate("CalibSolver", "没有板图");  // 20261031 ZJH 报出原因
        return out;   // 返回失败：没图
    }
    try {             // 20261031 ZJH HALCON 运算可能抛异常
        // 20261012 ZJH 内参是按标定时的图幅解的：图幅不同（换了相机、开了 ROI、改了分箱）时主点与畸变全对不上，
        // 算出来的「重投影」没有意义，直接说清楚
        const Hlong nWidth = hoImage.Width(), nHeight = hoImage.Height();   // 这张图的宽高
        // 20261031 ZJH 有记录标定时图幅且与这张不同：内参对不上
        if (plate.nImageWidth > 0 && plate.nImageHeight > 0 && (nWidth != plate.nImageWidth || nHeight != plate.nImageHeight)) {
            // 20261031 ZJH 报出两次的图幅，提示重标
            out.strError = QCoreApplication::translate("CalibSolver", "图幅变了：标定时 %1×%2，这张 %3×%4——换过相机或改过 ROI / 分箱就要重标")
                               .arg(plate.nImageWidth).arg(plate.nImageHeight).arg(nWidth).arg(nHeight);
            return out;   // 返回失败：图幅不同
        }
        const QString strDescr = calibResolvePlateDescr(strPlateDescr);   // 展开 ${HALCONROOT} 之类（20261108 ZJH T3 内置映射同 solvePlate）
        const HCamPar hoCamPar(calibMakeCamParTuple(plate.strCameraType, plate.vecCamPar));  // 20261031 ZJH 已有的内参
        // 另建一个 HCalibData 只为借它的 find_calib_object 与板模型（同留出法）；位姿由 accumulatePoseReprojection 在内参固定下单独解
        HCalibData data;
        initPlateCalibData(&data, hoCamPar, strDescr);  // 20261107 ZJH 一个相机一块板，内参固定用已有的那套
        bool bRetried = false;   // 单图不单独报重试，只管找没找到
        int nCode = 0;           // 默认参数那次的 HALCON 错误码
        QString strMsg;          // 与原文
        // 20261031 ZJH 找板，找不到就报原因
        if (!findCalibObjectWithRetry(data, hoImage, 0, calibBoardKindFromDescr(strDescr), &bRetried, &nCode, &strMsg)) {
            out.strError = QCoreApplication::translate("CalibSolver", "这张图里没找到标定板：%1").arg(plateFindFailure(nCode, strMsg, hoImage));  // 20261031 ZJH 报出找不到板的原因（20261107 ZJH #8404 时可能追加改板型）
            return out;   // 返回失败：没找到板
        }
        QVector<double> vecObjX, vecObjY;   // 板上标记点的真值（板坐标系，米）
        if (!calibObjectMarks(data, &vecObjX, &vecObjY)) {  // 20261031 ZJH 板模型取不出标记点
            out.strError = QCoreApplication::translate("CalibSolver", "取不到标定板的标记点真值");  // 20261031 ZJH 报出原因
            return out;   // 返回失败：板模型异常
        }
        ReprojAccum acc;  // 20261031 ZJH 误差累计器
        accumulatePoseReprojection(data, 0, plate, hoCamPar, vecObjX, vecObjY, &acc);  // 20261031 ZJH 内参固定，现解这一张的位姿再回算
        if (acc.nPoints < 1) {  // 20261031 ZJH 一个点都没换算成
            out.strError = QCoreApplication::translate("CalibSolver", "板上一个点也没能换算，给不出重投影");  // 20261031 ZJH 报出原因
            return out;   // 返回失败：一个点都没换算成
        }
        out.nPoints = acc.nPoints;  // 20261031 ZJH 参与换算的点数
        out.dRmsPx = std::sqrt(acc.dSumSqPx / acc.nPoints);  // 20261031 ZJH 像素重投影均方根
        out.dMaxPx = acc.dMaxPx;    // 20261031 ZJH 像素重投影最大值
        out.dRmsMm = std::sqrt(acc.dSumSqMm / acc.nPoints);  // 20261031 ZJH 世界误差均方根
        out.dMaxMm = acc.dMaxMm;    // 20261031 ZJH 世界误差最大值
        out.bOk = true;             // 20261031 ZJH 换算成功
        return out;   // 返回成功：带 RMS
    } catch (HException& e) {       // 20261031 ZJH HALCON 抛了异常
        // 20261031 ZJH 报出失败原因，错误码走中文对照
        out.strError = QCoreApplication::translate("CalibSolver", "单图重投影失败：%1")
                           .arg(describeHalconError(static_cast<int>(e.ErrorCode()), QString::fromUtf8(e.ErrorMessage().Text())));
        return out;   // 返回失败：HALCON 异常（错误码走中文对照）
    }
}


// ============================================================================
// 20260913 ZJH M5-T2 Q5 编码棋盘格标定
// ============================================================================

namespace {

// 20261107 ZJH 自定义标定物求解的输入（编码板与无码规则板共用）：逐图检测已经做完、结果在报告的 vecBoardDetections / vecFailedImages / lstFailedReasons 里
struct CustomBoardSolveArgs {
    int              nImages = 0;          // 20261107 ZJH 输入图张数（vecBoardDetections 与它等长）
    CalibCameraSetup setup;                // 20261107 ZJH 相机与镜头的起始参数
    int    nRefPoseIndex = 0;              // 20261107 ZJH 哪一张当世界平面
    double dOriginDxMm = 0.0;              // 20261107 ZJH 世界原点相对板原点 X（mm）
    double dOriginDyMm = 0.0;              // 20261107 ZJH 世界原点相对板原点 Y（mm）
    double dPlateThicknessMm = 0.0;        // 20261107 ZJH 板厚（mm）
    double dPartHeightMm = 0.0;            // 20261107 ZJH 工件被测面高度（mm）
    QString        strPlateDescr;          // 20261107 ZJH 记进标定文件的板描述（只作记录）
    CalibBoardKind eKind = CalibBoardKind::Unknown;   // 20261107 ZJH 质量评估按哪种板说建议张数
    double dCircleRadiusMm = 0.0;          // 20261107 ZJH 圆点板的圆半径（mm）：> 0 = 标定一次后做圆心透视偏差校正再标一次；角点类板为 0
};

// 20261107 ZJH 自定义标定物求解：从 solveCodedBoard 原样抽出的 2)–5) 段（只把 input.* 换成参数、report 换成 pReport），编码板与无码规则板共用。
// 汇总全部能用图的点表 → 起始内参 + 自定义标定物 + 逐图观测（各带 vector_to_pose 初值）→ calibrate_cameras → 测量面抬高 → 参考姿态回算残差 → 写表 → 质量评估。
// 返回: 成功 true（pReport 的 nUsedPoses / dHalconErrorPx / residual / quality 已填，pOut 已装好、备注由调用方写）；失败 false（pReport->strError 已写）
bool solveCustomBoard(const CustomBoardSolveArgs& a, int nWidth, int nHeight, CalibSolveReport* pReport, CalibTable* pOut) {
    QVector<int> vecUsed;  // 20261031 ZJH 参与标定的图号
    for (int i = 0; i < a.nImages; ++i) {      // 20261031 ZJH 逐张挑出参与标定的图号
        if (!pReport->vecFailedImages.contains(i)) vecUsed.push_back(i);  // 20261031 ZJH 没失败的图参与标定
    }
    pReport->nUsedPoses = static_cast<int>(vecUsed.size());   // 20260929 ZJH 报告字段是 int；标定图几十张
    if (pReport->nUsedPoses < kMinPoses) {                    // 20261031 ZJH 可用的图不够
        QString strWhy;  // 20261031 ZJH 拼出每张失败图的原因
        for (int i : pReport->vecFailedImages) {              // 20261031 ZJH 逐张失败图
            if (!strWhy.isEmpty()) strWhy += QCoreApplication::translate("CalibSolver", "；");  // 20261031 ZJH 多条之间用分号隔开
            strWhy += QCoreApplication::translate("CalibSolver", "第 %1 张：%2").arg(i + 1)       // 20261031 ZJH 第几张及其原因，没有原因就说角点太少
                          .arg(pReport->vecBoardDetections[i].strError.isEmpty()
                                   ? QCoreApplication::translate("CalibSolver", "角点太少") : pReport->vecBoardDetections[i].strError);
        }
        pReport->strError = QCoreApplication::translate("CalibSolver", "只有 %1 张图检出可用（至少要 %2 张）。%3")  // 20261031 ZJH 报出可用张数与各张原因
                              .arg(pReport->nUsedPoses).arg(kMinPoses).arg(strWhy);
        return false;  // 20261031 ZJH 返回失败
    }
    if (pReport->vecFailedImages.contains(a.nRefPoseIndex)) {  // 20261031 ZJH 参考姿态那张没检出
        pReport->strError = QCoreApplication::translate("CalibSolver", "参考姿态那张图（第 %1 张）没检出板，换一张作参考")  // 20261031 ZJH 报出是第几张，建议换一张作参考
                              .arg(a.nRefPoseIndex + 1);
        return false;  // 20261031 ZJH 返回失败
    }

    // ---- 2) 汇总标定物的 3D 点表 ----
    // 20260913 ZJH HALCON 的自定义标定物是**一份全局点表**，每张图的观测靠下标引到它上面。
    // 各张图看到的格子不一样（板拍不全很正常），所以这里取全部图所见格子的**并集**，
    // 每个格子在表里只出现一次。原点平移在这里一次性扣掉，之后所有图共享同一个世界原点
    QHash<qint64, int> mapCellToIdx;  // 20261031 ZJH 格坐标到点表下标的映射，去重用
    QVector<double> vecObjX, vecObjY;  // 20261031 ZJH 点表的 X、Y（米）
    auto cellKey = [](int x, int y) {  // 20261031 ZJH 格坐标拼成整数键
        return (static_cast<qint64>(x) << 32) ^ static_cast<quint32>(y);  // 20261031 ZJH X 放高 32 位、Y 放低 32 位
    };
    for (int i : vecUsed) {            // 20261031 ZJH 逐张参与的图
        for (const CalibBoardCorner& c : pReport->vecBoardDetections[i].vecCorners) {  // 20261031 ZJH 逐个角点
            const qint64 nKey = cellKey(c.nCellX, c.nCellY);               // 20261031 ZJH 格坐标键
            if (mapCellToIdx.contains(nKey)) continue;                     // 20261031 ZJH 这个格点已在表里：跳过
            mapCellToIdx.insert(nKey, static_cast<int>(vecObjX.size()));   // 20260929 ZJH 表值是 int 下标；板上格点数百到数千
            vecObjX.push_back((c.dXMm - a.dOriginDxMm) * kMeterPerMm);  // 20261031 ZJH X 扣原点平移后换成米
            vecObjY.push_back((c.dYMm - a.dOriginDyMm) * kMeterPerMm);  // 20261031 ZJH Y 扣原点平移后换成米
        }
    }
    if (vecObjX.size() < 4) {  // 20261031 ZJH 格点太少：标不了
        pReport->strError = QCoreApplication::translate("CalibSolver", "全部图加起来只看到 %1 个格点，太少").arg(vecObjX.size());  // 20261031 ZJH 报出格点数
        return false;         // 20261031 ZJH 返回失败
    }
    HTuple htObj;              // 20261031 ZJH HALCON 的点表：先全部 X，再全部 Y，再全部 Z
    for (double d : vecObjX) htObj.Append(HTuple(d));                     // 20261031 ZJH 全部 X
    for (double d : vecObjY) htObj.Append(HTuple(d));                     // 20261031 ZJH 全部 Y
    for (int k = 0; k < vecObjX.size(); ++k) htObj.Append(HTuple(0.0));   // Z 恒 0：板是平面

    // ---- 3) 装模型：起始内参 + 自定义标定物 + 逐图观测 ----
    const QVector<double> vecStart = CalibSolver::startCamPar(a.setup, nWidth, nHeight);  // 20261031 ZJH 按型号拼起始内参
    const HCamPar hoStartCam(calibMakeCamParTuple(a.setup.strCameraType, vecStart));      // 20261031 ZJH 起始内参
    HCalibData calibData;  // 20261031 ZJH 标定句柄
    calibData.CreateCalibData("calibration_object", 1, 1);  // 20261031 ZJH 一个相机、一块板
    calibData.SetCalibDataCamParam(HTuple(0), HTuple(), hoStartCam);  // 20261031 ZJH 设起始内参
    calibData.SetCalibDataCalibObject(0, htObj);                      // 20261031 ZJH 设自定义标定物的点表

    for (int i : vecUsed) {  // 20261031 ZJH 逐张装观测
        const QVector<CalibBoardCorner>& vecC = pReport->vecBoardDetections[i].vecCorners;  // 20261031 ZJH 这张的角点
        HTuple htRow, htCol, htIdx, htX, htY, htZ;  // 20261031 ZJH 观测行列、点表下标、对应的 3D 点
        for (const CalibBoardCorner& c : vecC) {    // 20261031 ZJH 逐个角点
            const int nIdx = mapCellToIdx.value(cellKey(c.nCellX, c.nCellY), -1);         // 20261031 ZJH 查它在点表里的下标
            if (nIdx < 0) continue;                 // 20261031 ZJH 不在表里：跳过
            htRow.Append(HTuple(c.dRow));           // 20261031 ZJH 观测行
            htCol.Append(HTuple(c.dCol));           // 20261031 ZJH 观测列
            htIdx.Append(HTuple(static_cast<Hlong>(nIdx)));  // 20261031 ZJH 点表下标
            htX.Append(HTuple((c.dXMm - a.dOriginDxMm) * kMeterPerMm));  // 20261031 ZJH 3D 点 X（米）
            htY.Append(HTuple((c.dYMm - a.dOriginDyMm) * kMeterPerMm));  // 20261031 ZJH 3D 点 Y（米）
            htZ.Append(HTuple(0.0));  // 20261031 ZJH 3D 点 Z，板是平面恒 0
        }
        if (htRow.Length() < 4) { continue; }  // 20261031 ZJH 不到 4 个点解不出位姿：这张不装
        // 20260913 ZJH HALCON 要求每张观测**自带一个初始位姿**（它只做优化，不做全局搜索）。
        // 用起始内参 + 这张图的点对现解一个：planar_analytic 是「点共面」该用的那一档。
        // 起始内参不准没关系——位姿初值只要落在收敛域里就行，calibrate_cameras 会把两者一起精化
        // 20260929 ZJH 物方远心型号改走 telecentric_planar（见 planarPoseMethodFor）；
        // 之前一律传 planar_analytic，远心镜头用编码板一标就报 #1307，根本走不到 calibrate_cameras
        double dQuality = 0.0;  // 20261031 ZJH 位姿解算的质量值，这里不用
        const QByteArray baMethod = CalibSolver::planarPoseMethodFor(a.setup.strCameraType).toLatin1();  // 按所选镜头型号选 Method
        // 20261031 ZJH 用起始内参与这张的点对解出初始位姿
        const HPose hoPose = hoStartCam.VectorToPose(htX, htY, htZ, htRow, htCol,
                                                     HString(baMethod.constData()), HString("error"), &dQuality);
        calibData.SetCalibDataObservPoints(0, 0, i, htRow, htCol, htIdx, hoPose.ConvertToTuple());           // 20261031 ZJH 装进这张的观测与初始位姿
    }

    // ---- 4) 标定 ----
    pReport->dHalconErrorPx = calibData.CalibrateCameras();  // 20261031 ZJH 标定，返回 HALCON 的重投影误差

    // ---- 4b) 圆点板：圆心透视偏差校正后再标一次 ----
    // 20261107 ZJH 斜着拍的圆成像是椭圆，椭圆的重心（检测量到的）并不是圆心的投影——偏差随圆的大小平方、倾角增大，方向系统性地朝一边，
    // 会被标定吸进焦距与畸变里。合成图实测：4 mm 广角、直径比 0.7（近处直径约 40 px）、10 姿态，不校正焦距偏 −0.041%、κ 偏 +0.13%，
    // 校正后 +0.003% / +0.05%；12 mm 镜头、直径 25 px 时偏差只有约 0.02 px，校正前后读数几乎不变（不校正也不会坏，校正只在偏差大时起作用）。
    // HALCON 自家圆点板用标志点轮廓建模、天然不吃这个偏差，自定义标定物只吃点，所以这里补上标准做法：用第一次解出的内参与各张位姿，
    // 把每个圆的边界（64 点）投到图上求多边形重心，与圆心投影之差就是偏差；观测减掉偏差、位姿取第一次的解当初值，再标一次
    if (a.dCircleRadiusMm > 0.0) {
        constexpr int kRimPts = 64;   // 20261107 ZJH 圆周取几点（多边形重心与真椭圆重心之差远小于 0.001 px）
        const HCamPar hoCam1(calibData.GetCalibData(HString("camera"), HTuple(0), HTuple("params")));   // 20261107 ZJH 第一次解出的内参
        const double dR = a.dCircleRadiusMm * kMeterPerMm;   // 20261107 ZJH 圆半径（米）
        // 20261107 ZJH 先把各张位姿都取出来：一换观测，标定句柄就回到「没优化」，再取别的位姿报 #8451
        QHash<int, HTuple> mapPose;   // 20261107 ZJH 图号 → 第一次解出的位姿
        for (int i : vecUsed) {       // 20261107 ZJH 逐张参与的图
            if (pReport->vecBoardDetections[i].vecCorners.size() < 4) continue;   // 20261107 ZJH 没装观测的图：没有位姿
            HTuple htPoseIdx(static_cast<Hlong>(0));   // 20261107 ZJH 位姿索引 [标定物号, 姿态号]
            htPoseIdx = htPoseIdx.TupleConcat(HTuple(static_cast<Hlong>(i)));
            mapPose.insert(i, calibData.GetCalibData(HString("calib_obj_pose"), htPoseIdx, HTuple("pose")));   // 20261107 ZJH 记下
        }
        for (int i : vecUsed) {   // 20261107 ZJH 逐张参与的图
            QVector<CalibBoardCorner>& vecC = pReport->vecBoardDetections[i].vecCorners;   // 20261107 ZJH 这张的圆心（就地改成校正后的）
            if (!mapPose.contains(i)) continue;   // 20261107 ZJH 没装观测的图（不到 4 点）：不管
            const HTuple htPose = mapPose.value(i);   // 20261107 ZJH 第一次解出的这张位姿
            std::vector<double> vecX, vecY, vecZ;   // 20261107 ZJH 每个圆：圆心 + 圆周 kRimPts 点（板系，米）
            vecX.reserve(static_cast<size_t>(vecC.size()) * (kRimPts + 1));   // 20261107 ZJH 预留
            vecY.reserve(vecX.capacity()); vecZ.reserve(vecX.capacity());
            for (const CalibBoardCorner& c : vecC) {   // 20261107 ZJH 逐个圆
                const double dX0 = (c.dXMm - a.dOriginDxMm) * kMeterPerMm, dY0 = (c.dYMm - a.dOriginDyMm) * kMeterPerMm;   // 20261107 ZJH 圆心（与点表同一原点）
                vecX.push_back(dX0); vecY.push_back(dY0); vecZ.push_back(0.0);   // 20261107 ZJH 圆心
                for (int k = 0; k < kRimPts; ++k) {   // 20261107 ZJH 圆周
                    const double t = 2.0 * 3.14159265358979323846 * k / kRimPts;   // 20261107 ZJH 角度
                    vecX.push_back(dX0 + dR * std::cos(t)); vecY.push_back(dY0 + dR * std::sin(t)); vecZ.push_back(0.0);   // 20261107 ZJH 圆周点
                }
            }
            HTuple htQy, htQz, htRows, htCols;   // 20261107 ZJH 相机系 y、z 与投影像素
            const HTuple htQx = HPose(htPose).PoseToHomMat3d().AffineTransPoint3d(
                HTuple(vecX.data(), static_cast<Hlong>(vecX.size())), HTuple(vecY.data(), static_cast<Hlong>(vecY.size())),
                HTuple(vecZ.data(), static_cast<Hlong>(vecZ.size())), &htQy, &htQz);   // 20261107 ZJH 板系 → 相机系
            hoCam1.Project3dPoint(htQx, htQy, htQz, &htRows, &htCols);              // 20261107 ZJH 投到图上（含畸变）
            HTuple htRow, htCol, htIdx;   // 20261107 ZJH 校正后的观测
            for (int n = 0; n < vecC.size(); ++n) {   // 20261107 ZJH 逐个圆
                const Hlong nBase = static_cast<Hlong>(n) * (kRimPts + 1);   // 20261107 ZJH 这个圆在投影结果里的起点
                double dA = 0.0, dCx = 0.0, dCy = 0.0;   // 20261107 ZJH 多边形有向面积的 2 倍、重心累加
                for (int k = 0; k < kRimPts; ++k) {      // 20261107 ZJH 鞋带公式
                    const double x0 = htCols[nBase + 1 + k].D(), y0 = htRows[nBase + 1 + k].D();   // 20261107 ZJH 这一点
                    const double x1 = htCols[nBase + 1 + (k + 1) % kRimPts].D(), y1 = htRows[nBase + 1 + (k + 1) % kRimPts].D();   // 20261107 ZJH 下一点
                    const double dCross = x0 * y1 - x1 * y0;   // 20261107 ZJH 叉积
                    dA += dCross; dCx += (x0 + x1) * dCross; dCy += (y0 + y1) * dCross;   // 20261107 ZJH 累加
                }
                if (std::fabs(dA) < 1e-12) continue;   // 20261107 ZJH 退化：不校正这个圆
                const double dDeltaCol = dCx / (3.0 * dA) - htCols[nBase].D();   // 20261107 ZJH 椭圆重心 − 圆心投影（列）
                const double dDeltaRow = dCy / (3.0 * dA) - htRows[nBase].D();   // 20261107 ZJH 同上（行）
                CalibBoardCorner& c = vecC[n];                                   // 20261107 ZJH 这个圆
                c.dCol -= dDeltaCol;                                             // 20261107 ZJH 观测减掉偏差 ≈ 圆心的投影
                c.dRow -= dDeltaRow;
                const int nIdx = mapCellToIdx.value(cellKey(c.nCellX, c.nCellY), -1);   // 20261107 ZJH 点表下标（与第一次装观测同一张表）
                if (nIdx < 0) continue;                                          // 20261107 ZJH 不在表里：跳过
                htRow.Append(HTuple(c.dRow)); htCol.Append(HTuple(c.dCol)); htIdx.Append(HTuple(static_cast<Hlong>(nIdx)));   // 20261107 ZJH 收下
            }
            calibData.SetCalibDataObservPoints(0, 0, i, htRow, htCol, htIdx, htPose);   // 20261107 ZJH 换上校正后的观测，位姿初值用第一次的解
        }
        pReport->dHalconErrorPx = calibData.CalibrateCameras();   // 20261107 ZJH 再标一次（报告的重投影误差按校正后的）
    }

    const HTuple htCamPar = calibData.GetCalibData(HString("camera"), HTuple(0), HTuple("params"));  // 20261031 ZJH 解出的内参（带型号字符串）
    QString strTypeBack;  // 20261031 ZJH 型号名
    QVector<double> vecCamPar;  // 20261031 ZJH 内参数值部分
    if (!calibSplitCamParTuple(htCamPar, &strTypeBack, &vecCamPar)) {  // 20261031 ZJH 内参格式不认识
        pReport->strError = QCoreApplication::translate("CalibSolver", "标定结果的内参格式不认识（长度 %1）").arg(htCamPar.Length());  // 20261031 ZJH 报出内参长度
        return false;          // 20261031 ZJH 返回失败
    }
    HTuple htPoseIdx(static_cast<Hlong>(0));  // 20261031 ZJH 标定物序号 0
    htPoseIdx = htPoseIdx.TupleConcat(HTuple(static_cast<Hlong>(a.nRefPoseIndex)));  // 20261031 ZJH 再接上参考姿态序号
    const HTuple htPose = calibData.GetCalibData(HString("calib_obj_pose"), htPoseIdx, HTuple("pose"));  // 20261031 ZJH 取参考姿态下板的位姿

    CalibPlateData plate;  // 20261031 ZJH 要装进标定表的模型数据
    plate.strCameraType = strTypeBack;  // 20261031 ZJH 型号
    plate.vecCamPar     = vecCamPar;    // 20261031 ZJH 内参
    plate.vecPose       = calibTupleToVec(htPose);  // 20261031 ZJH 参考姿态的位姿（板面）
    plate.strPlateDescr = a.strPlateDescr;          // 20261031 ZJH 记一句板的描述（20261107 ZJH 由调用方给：编码板 / 无码规则板各写各的）
    plate.nImageWidth   = nWidth;                   // 20261031 ZJH 图幅宽
    plate.nImageHeight  = nHeight;                  // 20261031 ZJH 图幅高
    plate.nPoseCount    = pReport->nUsedPoses;        // 20261031 ZJH 参与的姿态数
    QString strErr;  // 20261031 ZJH 错误原因
    // 20260929 ZJH 测量面抬高先算、先校验，再碰 pOut（同 solvePlate）。编码板的 z 轴朝向由码的印法决定，
    // liftPlanePose 按位姿自己判「哪边朝镜头」，这里不必知道
    const double dLiftMm = a.dPartHeightMm - a.dPlateThicknessMm;  // 被测面比板面高多少（朝镜头为正）
    QVector<double> vecMeasPose = plate.vecPose;                           // 生产用的世界平面；不抬高时就是板面
    if (!CalibSolver::liftPlanePose(plate.vecPose, dLiftMm, strTypeBack, &vecMeasPose, &strErr)) {  // 20261031 ZJH 抬高失败（输入非法、板面几乎平行光轴、越过投影中心）
        pReport->strError = strErr;  // 20261031 ZJH 报出原因
        return false;             // 20261031 ZJH 返回失败
    }
    CalibTable tblSurface;  // 板面那一层的标定，只用于回算残差（角点在板面上，只有那里有真值）
    // 20260929 ZJH 板面这一层都装不进 = 解出来的参数本身不对，按发散报（同 solvePlate）
    if (!tblSurface.setPlate(plate, &strErr)) { pReport->strError = unusableResultError(pReport->dHalconErrorPx, strErr); return false; }

    // ---- 5) 残差与质量评估，与圆点板那条路**同一套** ----
    CalibResidual res;
    double dSumSqMm = 0.0, dSumSqPx = 0.0;  // 20261031 ZJH 物理残差与像素残差的平方和
    for (const CalibBoardCorner& c : pReport->vecBoardDetections[a.nRefPoseIndex].vecCorners) {  // 20261031 ZJH 逐个参考姿态上的角点回算
        const double dTrueXMm = c.dXMm - a.dOriginDxMm;  // 20261031 ZJH 世界真值 X（mm），扣原点平移
        const double dTrueYMm = c.dYMm - a.dOriginDyMm;  // 20261031 ZJH 世界真值 Y（mm）
        double dX = 0.0, dY = 0.0, dRow = 0.0, dCol = 0.0;   // 20261031 ZJH 正向换算的世界坐标与反向换算的像素坐标
        // 20260929 ZJH 走板面那一层（tblSurface），理由同 solvePlate
        if (!tblSurface.pixelToWorldMm(c.dRow, c.dCol, &dX, &dY)) continue;
        if (!tblSurface.worldMmToPixel(dTrueXMm, dTrueYMm, &dRow, &dCol)) continue;  // 20261031 ZJH 世界真值换回像素，失败就跳过
        const double dErrMm = std::hypot(dX - dTrueXMm, dY - dTrueYMm);              // 20261031 ZJH 物理残差（mm）
        const double dErrPx = std::hypot(dRow - c.dRow, dCol - c.dCol);              // 20261031 ZJH 像素残差（px）
        dSumSqMm += dErrMm * dErrMm;  // 20261031 ZJH 累加物理残差平方
        dSumSqPx += dErrPx * dErrPx;  // 20261031 ZJH 累加像素残差平方
        res.dMaxMm = std::max(res.dMaxMm, dErrMm);  // 20261031 ZJH 更新物理残差最大值
        res.dMaxPx = std::max(res.dMaxPx, dErrPx);  // 20261031 ZJH 更新像素残差最大值
        ++res.nCount;                 // 20261031 ZJH 回算成功的点又多一个
    }
    if (res.nCount > 0) {             // 20261031 ZJH 有点才算均方根
        res.dRmsMm = std::sqrt(dSumSqMm / res.nCount);  // 20261031 ZJH 物理残差均方根
        res.dRmsPx = std::sqrt(dSumSqPx / res.nCount);  // 20261031 ZJH 像素残差均方根
    }
    // 20260929 ZJH 残差算完才写 pOut，写入测量面那一层；setPlate 会清残差与备注，所以两者都在它之后补
    plate.vecPose = vecMeasPose;
    if (!pOut->setPlate(plate, &strErr)) { pReport->strError = strErr; return false; }  // 20261031 ZJH 装进输出标定表，失败就报原因
    pOut->setIntrinsicsResidual(res);  // 20261031 ZJH 补上残差
    pReport->residual = res;   // 20261031 ZJH 报告里也带一份
    // 20260929 ZJH 编码板只带板型（张数按六边形板提示）；不给原图——观测是 set_calib_data_observ_points
    // 写进去的，没有标志点轮廓可量
    CalibQualityOptions qopt;
    qopt.eBoard = a.eKind;  // 20261031 ZJH 编码棋盘格，张数按六边形板提示（20261107 ZJH 由调用方给：无码规则板按 GridBoard）
    pReport->quality = calibAssessQuality(calibData, strTypeBack, nWidth, nHeight, vecUsed,  // 20261031 ZJH 取质量评估报告
                                        pReport->dHalconErrorPx, qopt);
    return true;   // 20261107 ZJH 求解成功（备注由调用方按板型写）
}

}   // namespace

// 20261031 ZJH 编码棋盘格标定：逐图检测角点，汇总成自定义标定物，再走 HALCON 标定与残差、质量评估
CalibSolveReport CalibSolver::solveCodedBoard(const CalibCodedBoardInput& input, CalibTable* pOut) {
    CalibSolveReport report;  // 20261031 ZJH 求解报告，缺省为失败
    if (!pOut) { report.strError = QCoreApplication::translate("CalibSolver", "内部错误：输出为空"); return report; }  // 20261031 ZJH 输出为空：调用方用错了
    if (!calibCameraTypeValid(input.setup.strCameraType)) {  // 20261031 ZJH 镜头型号不认识
        report.strError = QCoreApplication::translate("CalibSolver", "未知镜头型号：%1").arg(input.setup.strCameraType);  // 20261031 ZJH 报出型号
        return report;  // 20261031 ZJH 返回失败
    }
    if (input.vecImages.size() < kMinPoses) {  // 20261031 ZJH 图不够
        // 20261031 ZJH 报出至少要几张，说明一张图解不出内参
        report.strError = QCoreApplication::translate("CalibSolver", "编码棋盘格标定至少要 %1 张**不同姿态**的图，收到 %2 张。"
                                         "一张图解不出内参——焦距与工作距离在数学上分不开")
                              .arg(kMinPoses).arg(input.vecImages.size());
        return report;  // 20261031 ZJH 返回失败
    }
    if (input.nRefPoseIndex < 0 || input.nRefPoseIndex >= input.vecImages.size()) {  // 20261031 ZJH 参考姿态序号越界
        report.strError = QCoreApplication::translate("CalibSolver", "参考姿态序号 %1 超出范围（共 %2 张）")  // 20261031 ZJH 报出序号与张数
                              .arg(input.nRefPoseIndex).arg(input.vecImages.size());
        return report;  // 20261031 ZJH 返回失败
    }
    // 20260929 ZJH 测量面高度的两个数在找板、解标定之前就查（同 solvePlate）
    const QString strPlaneErr = checkMeasurePlaneInput(input.dPlateThicknessMm, input.dPartHeightMm);
    if (!strPlaneErr.isEmpty()) { report.strError = strPlaneErr; return report; }  // 20261031 ZJH 两个数不合法：报原因

    try {  // 20261031 ZJH HALCON 运算可能抛异常，统一在末尾接住
        int nWidth = 0, nHeight = 0;  // 20261031 ZJH 图幅（以第一张为准）
        {
            Hlong nW = 0, nH = 0;     // 20261031 ZJH HALCON 给的宽高
            input.vecImages.front().GetImageSize(&nW, &nH);  // 20261031 ZJH 取第一张图的尺寸
            nWidth = static_cast<int>(nW);                   // 20261031 ZJH 宽
            nHeight = static_cast<int>(nH);                  // 20261031 ZJH 高
        }
        if (nWidth <= 0 || nHeight <= 0) {                   // 20261031 ZJH 图幅非法
            report.strError = QCoreApplication::translate("CalibSolver", "第一张图尺寸非法");  // 20261031 ZJH 报出原因
            return report;  // 20261031 ZJH 返回失败
        }

        // ---- 1) 逐图检测 ----
        report.vecBoardDetections.reserve(input.vecImages.size());
        for (int i = 0; i < input.vecImages.size(); ++i) {  // 20261031 ZJH 逐张检测
            CalibBoardDetection det = CalibCodedBoardDetector::detect(input.vecImages[i], input.board);  // 20261031 ZJH 检测这一张
            const QString strProblem = codedDetectionProblem(det);   // 20261107 ZJH 能不能用（与单张找板同一条判据）
            if (!strProblem.isEmpty()) {                    // 20261031 ZJH 检测失败或角点不到 4 个：这张不用
                report.vecFailedImages.push_back(i);        // 20261031 ZJH 记下失败图号
                // 20260929 ZJH 原因与序号一一对应（同圆点板那条路）：检测器报了错就用它的，否则是角点太少
                report.lstFailedReasons << QCoreApplication::translate("CalibSolver", "第 %1 张：%2").arg(i + 1).arg(strProblem);
            }
            report.vecBoardDetections.push_back(det);  // 20261031 ZJH 检测结果都留着，排障用
        }
        // ---- 2)–5) 汇总点表、装模型、标定、残差与质量：与无码规则板同一段（solveCustomBoard）----
        CustomBoardSolveArgs a;                          // 20261107 ZJH 共用段的输入
        a.nImages = static_cast<int>(input.vecImages.size());   // 20261107 ZJH 张数
        a.setup = input.setup;                           // 20261107 ZJH 起始内参
        a.nRefPoseIndex = input.nRefPoseIndex;           // 20261107 ZJH 参考姿态
        a.dOriginDxMm = input.dOriginDxMm;               // 20261107 ZJH 原点平移 X
        a.dOriginDyMm = input.dOriginDyMm;               // 20261107 ZJH 原点平移 Y
        a.dPlateThicknessMm = input.dPlateThicknessMm;   // 20261107 ZJH 板厚
        a.dPartHeightMm = input.dPartHeightMm;           // 20261107 ZJH 工件高
        a.strPlateDescr = QStringLiteral("DataMatrix 编码棋盘格，格距 %1 mm").arg(input.board.dCellPitchMm);  // 20261031 ZJH 记一句板的描述
        a.eKind = CalibBoardKind::CodedChecker;          // 20261031 ZJH 编码棋盘格，张数按六边形板提示
        if (!solveCustomBoard(a, nWidth, nHeight, &report, pOut)) return report;   // 20261107 ZJH 失败：原因已写好
        const CalibResidual& res = report.residual;      // 20261107 ZJH 备注里用的残差
        const QString strTypeBack = pOut->plate().strCameraType;   // 20261107 ZJH 解出的型号
        pOut->setIntrinsicsNote(QStringLiteral("编码棋盘格标定：%1，%2 张姿态，格距 %3 mm，"  // 20261031 ZJH 备注写明型号、姿态数、格距、HALCON 重投影与回算残差，以及测量面抬高
                                     "HALCON 重投影 %4 px，参考姿态回算 RMS %5 px / %6 mm")
                          .arg(strTypeBack).arg(report.nUsedPoses).arg(input.board.dCellPitchMm)
                          .arg(report.dHalconErrorPx, 0, 'g', 4)
                          .arg(res.dRmsPx, 0, 'g', 4).arg(res.dRmsMm, 0, 'g', 4)
                      + measurePlaneNote(input.dPlateThicknessMm, input.dPartHeightMm));
        report.bOk = true;  // 20261031 ZJH 标定成功
        return report;      // 20261031 ZJH 返回成功报告
    } catch (HException& e) {  // 20261031 ZJH HALCON 抛了异常
        // 20260929 ZJH 同上，错误码走中文对照
        report.strError = QCoreApplication::translate("CalibSolver", "编码棋盘格标定失败：%1")
                              .arg(describeHalconError(static_cast<int>(e.ErrorCode()), QString::fromUtf8(e.ErrorMessage().Text())));
        return report;  // 20261031 ZJH 返回失败报告
    }
}


// 20261107 ZJH 单张找无码规则板：检测器与「能不能用」的判据都与 solveGridBoard 逐张检测同一段
CalibBoardFindResult CalibSolver::findGridBoardOne(const CalibGridBoardSpec& spec, const HImage& hoImage, const CalibCameraSetup& setup) {
    CalibBoardFindResult out;   // 20261107 ZJH 结果，缺省为没找到
    if (!hoImage.IsInitialized()) {   // 20261107 ZJH 没图
        out.strError = QCoreApplication::translate("CalibSolver", "没有板图");  // 20261107 ZJH 报出原因
        return out;   // 20261107 ZJH 交回：没图
    }
    const CalibBoardDetection det = detectGridBoardImage(spec, setup, hoImage);   // 20261107 ZJH 检测这一张（T2：Halcon 风格圆点板两条路；检测器自己接 HALCON 异常、查规格）
    out.strError = gridDetectionProblem(det, spec);   // 20261107 ZJH 能用 = 空串；不能用 = 原因（与求解同一句）
    out.bOk = out.strError.isEmpty();                 // 20261107 ZJH 没原因就是能用
    if (!out.bOk) {                                   // 20261107 ZJH 交回：没找到（不交半截点）
        out.vecCluster = det.vecCluster;              // 20261109 ZJH T4 最大那片格（向导用警示色画，看得出缺在哪一角）
        return out;                                   // 20261109 ZJH 交回：没找到
    }
    out.vecPoints.reserve(det.vecCorners.size());     // 20261107 ZJH 按点数预留
    for (const CalibBoardCorner& c : det.vecCorners) out.vecPoints.push_back(QPointF(c.dCol, c.dRow));   // 20261107 ZJH 排好行列的特征点（x = 列、y = 行）
    out.strNote = det.strNote;                        // 20261107 ZJH T2：Halcon 风格圆点板走了哪条路
    out.bPartial = det.bPartial;                      // 20261109 ZJH T4 部分找到（只 Halcon 风格圆点板放行到这里）
    out.nMissing = det.nMissing;                      // 20261109 ZJH 缺几个
    Hlong nW = 0, nH = 0;                             // 20261109 ZJH 图幅（缺位只留落在图内的，给向导画红叉）
    try { hoImage.GetImageSize(&nW, &nH); } catch (HException&) {}   // 20261109 ZJH 读不了：一个缺位也不留
    for (const CalibBoardCorner& c : det.vecMissing) {   // 20261109 ZJH 逐个缺位
        if (std::isfinite(c.dCol) && std::isfinite(c.dRow) && c.dCol >= 0.0 && c.dRow >= 0.0 && c.dCol <= nW - 1.0 && c.dRow <= nH - 1.0) out.vecMissing.push_back(QPointF(c.dCol, c.dRow));
    }
    return out;   // 20261107 ZJH 交回：找到
}

// 20261108 ZJH T3 认板型：便宜的判据看图上是什么 → 按优先序排候选 → 逐个真找一遍，找到才算（见头文件）
CalibBoardRecognition CalibSolver::recognizeBoard(const HImage& hoImage, CalibBoardType eCurrent, const CalibGridBoardSpec& gridBase,
                                                  double dCodedPitchMm, const CalibCameraSetup& setup) {
    CalibBoardRecognition out;                  // 20261108 ZJH 交回值，缺省没认出
    if (!hoImage.IsInitialized()) return out;   // 20261108 ZJH 没图
    // 20261108 ZJH 一个候选：板型 + 列数 + 行数 + 反色（DM 码棋盘格不用后三项）
    struct Candidate { CalibBoardType eType; int nCols; int nRows; bool bInvert; };
    QVector<Candidate> vecCand;                 // 20261108 ZJH 按优先序
    // 20261108 ZJH ① 圆点：数行列（黑点 / 白点 × 三种分割，同检测器）
    const CalibGridSurvey circ = CalibGridBoardDetector::surveyCircles(hoImage);
    const bool bGridDots = circ.bShape && circ.eType == CalibGridBoardType::CircleSymmetric;   // 20261108 ZJH 圆点方格网
    if (bGridDots) {
        // 20261108 ZJH 有定向三角 → Halcon 风格圆点板在前：它带方向（转 180° 也认得出原点），对称圆点检测器在它上面也找得到 70 点，所以要排前面；
        // 列行按三角定的板口径（gen_caltab 的 XNum × YNum）
        if (circ.bTriangle) vecCand.push_back(Candidate{CalibBoardType::HalconCircle, circ.nTriCols, circ.nTriRows, circ.bInvert});
        vecCand.push_back(Candidate{CalibBoardType::CircleSymmetric, circ.nCols, circ.nRows, circ.bInvert});   // 20261108 ZJH 没三角（或三角那条没找到）：对称圆点
    } else {
        // 20261108 ZJH ② 不是圆点方格网：棋盘格（深色方格在图上分得开时会被当成交错的「圆点」，所以排在非对称圆点前面）
        const CalibGridSurvey chess = CalibGridBoardDetector::surveyChess(hoImage);
        if (chess.bShape) vecCand.push_back(Candidate{CalibBoardType::Chessboard, chess.nCols, chess.nRows, chess.bInvert});
        if (circ.bShape) {   // 20261108 ZJH 圆点交错：非对称圆点
            vecCand.push_back(Candidate{CalibBoardType::CircleAsymmetric, circ.nCols, circ.nRows, circ.bInvert});
        } else if (circ.nCluster < kCircleHintMin) {   // 20261108 ZJH 图里没有一大簇成格的圆点：最后试 DM 码棋盘格（解码最贵，放最后、有圆点簇就不试）
            vecCand.push_back(Candidate{CalibBoardType::DmChessboard, 0, 0, false});
        }
    }
    // 20261108 ZJH ③ 逐个候选真找一遍
    for (const Candidate& c : vecCand) {
        if (c.eType == eCurrent) {             // 20261108 ZJH 优先序里先轮到当前板型：图上就是这种板（行列数 / 反色填错才没找到），不推荐换
            out.bLooksLikeCurrent = true;      // 20261108 ZJH 记下（向导照原来的原因说）
            return out;                        // 20261108 ZJH 交回：不认别的
        }
        if (c.eType == CalibBoardType::DmChessboard) {   // 20261108 ZJH DM 码棋盘格：码解得出就是它
            CalibCodedBoardSpec spec;                    // 20261108 ZJH 编码板规格
            spec.dCellPitchMm = dCodedPitchMm > 0.0 ? dCodedPitchMm : 1.0;   // 20261108 ZJH 先按当前格距
            CalibBoardDetection det = CalibCodedBoardDetector::detect(hoImage, spec);   // 20261108 ZJH 检测（含解码）
            if (det.vecCodes.isEmpty()) continue;        // 20261108 ZJH 一个码都没解出：不是 DM 码棋盘格
            double dPitch = codedPitchFromP(det);        // 20261108 ZJH 码里的 P 是不是格距（AlignSim 口径）
            if (dPitch <= 0.0 && !codedDetectionProblem(det).isEmpty() && det.dMeasuredPitchMm > 0.0) dPitch = det.dMeasuredPitchMm;   // 20261108 ZJH 格距填错被自检拦下：用量出来的
            if (dPitch > 0.0 && std::fabs(dPitch - spec.dCellPitchMm) > 1e-9) {   // 20261108 ZJH 格距要换：按新格距再找一遍（结果与向导之后按新格距找的同一次）
                spec.dCellPitchMm = dPitch;                                       // 20261108 ZJH 换格距
                det = CalibCodedBoardDetector::detect(hoImage, spec);            // 20261108 ZJH 再找
            } else {
                dPitch = 0.0;                                                     // 20261108 ZJH 不换：不填
            }
            const CalibBoardFindResult r = codedFindResult(det);   // 20261108 ZJH 能不能用（同求解）
            if (!r.bOk) continue;                                  // 20261108 ZJH 码解得出但用不了：不算认出
            out.bOk = true;                                        // 20261108 ZJH 认出
            out.eType = CalibBoardType::DmChessboard;              // 20261108 ZJH DM 码棋盘格
            out.dCodedPitchMm = dPitch;                            // 20261108 ZJH 填的格距（0 = 不换）
            out.find = r;                                          // 20261108 ZJH 找那一次的结果
            return out;                                            // 20261108 ZJH 交回
        }
        CalibGridBoardSpec spec = gridBase;              // 20261108 ZJH 格距、直径比沿用当前的
        spec.eType = calibGridTypeOf(c.eType);           // 20261108 ZJH 认出的板型
        spec.nCols = c.nCols;                            // 20261108 ZJH 数出来的列数
        spec.nRows = c.nRows;                            // 20261108 ZJH 行数
        spec.bInvert = c.bInvert;                        // 20261108 ZJH 判出来的反色
        if (!calibGridBoardSpecProblem(spec).isEmpty()) continue;   // 20261108 ZJH 规格不合法（行列超界、格距不是正数）：这种不试
        const CalibBoardFindResult r = findGridBoardOne(spec, hoImage, setup);   // 20261108 ZJH 按它找（同向导单张找板 / 求解）
        if (!r.bOk) continue;                            // 20261108 ZJH 没找到：试下一种
        out.bOk = true;                                  // 20261108 ZJH 认出
        out.eType = c.eType;                             // 20261108 ZJH 板型
        out.grid = spec;                                 // 20261108 ZJH 规格
        out.find = r;                                    // 20261108 ZJH 找那一次的结果
        return out;                                      // 20261108 ZJH 交回
    }
    return out;   // 20261108 ZJH 交回：认不出
}

// 20261107 ZJH 无码规则板标定：逐图检测 → 自定义标定物共用段（与编码板同一条）→ 备注
CalibSolveReport CalibSolver::solveGridBoard(const CalibGridBoardInput& input, CalibTable* pOut) {
    CalibSolveReport report;  // 20261107 ZJH 求解报告，缺省为失败
    if (!pOut) { report.strError = QCoreApplication::translate("CalibSolver", "内部错误：输出为空"); return report; }  // 20261107 ZJH 输出为空：调用方用错了
    if (!calibCameraTypeValid(input.setup.strCameraType)) {  // 20261107 ZJH 镜头型号不认识
        report.strError = QCoreApplication::translate("CalibSolver", "未知镜头型号：%1").arg(input.setup.strCameraType);  // 20261107 ZJH 报出型号
        return report;  // 20261107 ZJH 返回失败
    }
    if (input.vecImages.size() < kMinPoses) {  // 20261107 ZJH 图不够
        report.strError = QCoreApplication::translate("CalibSolver", "标定板标定至少要 %1 张不同姿态的图，收到 %2 张")  // 20261107 ZJH 报出至少要几张
                              .arg(kMinPoses).arg(input.vecImages.size());
        return report;  // 20261107 ZJH 返回失败
    }
    const QString strSpec = calibGridBoardSpecProblem(input.board);   // 20261107 ZJH 板规格（行列数、格距、直径比）先查：检测前就说清
    if (!strSpec.isEmpty()) { report.strError = strSpec; return report; }   // 20261107 ZJH 规格不合法
    if (input.nRefPoseIndex < 0 || input.nRefPoseIndex >= input.vecImages.size()) {  // 20261107 ZJH 参考姿态序号越界
        report.strError = QCoreApplication::translate("CalibSolver", "参考姿态序号 %1 超出范围（共 %2 张）")  // 20261107 ZJH 报出序号与张数
                              .arg(input.nRefPoseIndex).arg(input.vecImages.size());
        return report;  // 20261107 ZJH 返回失败
    }
    const QString strPlaneErr = checkMeasurePlaneInput(input.dPlateThicknessMm, input.dPartHeightMm);   // 20261107 ZJH 测量面两个数先查（同 solvePlate）
    if (!strPlaneErr.isEmpty()) { report.strError = strPlaneErr; return report; }  // 20261107 ZJH 不合法：报原因

    try {  // 20261107 ZJH HALCON 运算可能抛异常，统一在末尾接住
        Hlong nW = 0, nH = 0;   // 20261107 ZJH 图幅（以第一张为准）
        input.vecImages.front().GetImageSize(&nW, &nH);   // 20261107 ZJH 取第一张图的尺寸
        if (nW <= 0 || nH <= 0) {   // 20261107 ZJH 图幅非法
            report.strError = QCoreApplication::translate("CalibSolver", "第一张图尺寸非法");  // 20261107 ZJH 报出原因
            return report;  // 20261107 ZJH 返回失败
        }
        // ---- 1) 逐图检测（与单张找板 findGridBoardOne 同一个检测器、同一条判据）----
        report.vecBoardDetections.reserve(input.vecImages.size());   // 20261107 ZJH 预留
        for (int i = 0; i < input.vecImages.size(); ++i) {   // 20261107 ZJH 逐张
            const CalibBoardDetection det = detectGridBoardImage(input.board, input.setup, input.vecImages[i]);   // 20261107 ZJH 检测这一张（T2：Halcon 风格圆点板两条路）
            const QString strProblem = gridDetectionProblem(det, input.board);   // 20261107 ZJH 能不能用
            if (!strProblem.isEmpty()) {                     // 20261107 ZJH 不能用：记下序号与原因
                report.vecFailedImages.push_back(i);         // 20261107 ZJH 失败图号
                report.lstFailedReasons << QCoreApplication::translate("CalibSolver", "第 %1 张：%2").arg(i + 1).arg(strProblem);   // 20261107 ZJH 与编码板同一种说法
            }
            report.vecBoardDetections.push_back(det);        // 20261107 ZJH 检测结果都留着，排障用
        }
        // ---- 2)–5) 与编码板同一段 ----
        CustomBoardSolveArgs a;                          // 20261107 ZJH 共用段的输入
        a.nImages = static_cast<int>(input.vecImages.size());   // 20261107 ZJH 张数
        a.setup = input.setup;                           // 20261107 ZJH 起始内参
        a.nRefPoseIndex = input.nRefPoseIndex;           // 20261107 ZJH 参考姿态
        a.dOriginDxMm = input.dOriginDxMm;               // 20261107 ZJH 原点平移 X（相对左上第一个特征点）
        a.dOriginDyMm = input.dOriginDyMm;               // 20261107 ZJH 原点平移 Y
        a.dPlateThicknessMm = input.dPlateThicknessMm;   // 20261107 ZJH 板厚
        a.dPartHeightMm = input.dPartHeightMm;           // 20261107 ZJH 工件高
        a.strPlateDescr = calibGridBoardDescription(input.board);   // 20261107 ZJH 「对称圆点 10×7，圆心距 1 mm」
        a.eKind = CalibBoardKind::GridBoard;             // 20261107 ZJH 整块板要在图内：张数参照矩形点阵板
        // 20261107 ZJH 圆点板：圆心透视偏差校正用的圆半径——直径比取各张实测的中位数（不信手填的，手填只作检测参考），量不出才用手填的
        if (input.board.eType != CalibGridBoardType::Chessboard) {
            std::vector<double> vecRatio;   // 20261107 ZJH 能用的图上实测的直径比
            for (int i = 0; i < report.vecBoardDetections.size(); ++i) {   // 20261107 ZJH 逐张
                const double d = report.vecBoardDetections[i].dMarkDiameterRatio;   // 20261107 ZJH 这张实测的
                if (!report.vecFailedImages.contains(i) && d > 0.05 && d < 0.95) vecRatio.push_back(d);   // 20261107 ZJH 能用且量得像样
            }
            double dRatio = input.board.dCircleRatio;   // 20261107 ZJH 缺省：手填的
            if (!vecRatio.empty()) {                    // 20261107 ZJH 有实测：取中位数
                std::nth_element(vecRatio.begin(), vecRatio.begin() + static_cast<std::ptrdiff_t>(vecRatio.size() / 2), vecRatio.end());
                dRatio = vecRatio[vecRatio.size() / 2];
            }
            a.dCircleRadiusMm = 0.5 * dRatio * input.board.dPitchMm;   // 20261107 ZJH 半径 = 直径比 × 格距 / 2
        }
        if (!solveCustomBoard(a, static_cast<int>(nW), static_cast<int>(nH), &report, pOut)) return report;   // 20261107 ZJH 失败：原因已写好
        // 20261107 ZJH 备注写明板、型号、姿态数、HALCON 重投影与回算残差，以及测量面抬高（同编码板）
        pOut->setIntrinsicsNote(QStringLiteral("标定板标定（%1）：%2，%3 张姿态，HALCON 重投影 %4 px，参考姿态回算 RMS %5 px / %6 mm")
                          .arg(a.strPlateDescr, pOut->plate().strCameraType).arg(report.nUsedPoses)
                          .arg(report.dHalconErrorPx, 0, 'g', 4)
                          .arg(report.residual.dRmsPx, 0, 'g', 4).arg(report.residual.dRmsMm, 0, 'g', 4)
                      + measurePlaneNote(input.dPlateThicknessMm, input.dPartHeightMm));
        report.bOk = true;  // 20261107 ZJH 标定成功
        return report;      // 20261107 ZJH 返回成功报告
    } catch (HException& e) {  // 20261107 ZJH HALCON 抛了异常
        report.strError = QCoreApplication::translate("CalibSolver", "标定板标定失败：%1")   // 20261107 ZJH 报出失败原因，错误码走中文对照
                              .arg(describeHalconError(static_cast<int>(e.ErrorCode()), QString::fromUtf8(e.ErrorMessage().Text())));
        return report;  // 20261107 ZJH 返回失败报告
    }
}

}   // namespace quartz::vision
