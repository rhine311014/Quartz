#include "CalibSolver.h"
#include "PathExpand.h"
#include <QHash>
#include <QFileInfo>
#include <algorithm>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

using namespace HalconCpp;

namespace quartz::vision {
namespace {

constexpr double kMeterPerMm = 0.001;
constexpr double kMeterPerUm = 1.0e-6;
// 20260913 ZJH 标定至少要 3 个姿态。低于这个数，内参与位姿在数学上分不开（同一组观测既可以解释成
// 「镜头畸变大」也可以解释成「板放歪了」），HALCON 未必报错，但解出来的参数没有意义
constexpr int kMinPoses = 3;

// 20260913 ZJH 起始内参：按槽位表逐槽填。**不硬编码任何型号的下标**——
// HALCON 的 gen_cam_par_area_scan_* 只是 HDevelop 的过程（procedures/ 目录里），
// 库里没有对应的算子，C++ 侧只能自己拼；拼错顺序不会报错，只会让标定发散或静默错位，
// 所以这里走 calibCamParSlots() 这份从文档抄来、并有单测对照的表
double slotStartValue(CamParSlot slot, const CalibCameraSetup& setup, int nWidth, int nHeight) {
    switch (slot) {
        case CamParSlot::Focus:         return setup.dFocusMm * kMeterPerMm;
        case CamParSlot::Magnification: return setup.dMagnification;
        // 20260913 ZJH 畸变系数起始一律 0：HALCON 文档推荐从「无畸变」出发，让优化自己找
        case CamParSlot::Kappa:
        case CamParSlot::K1:
        case CamParSlot::K2:
        case CamParSlot::K3:
        case CamParSlot::P1:
        case CamParSlot::P2:            return 0.0;
        // 20260913 ZJH 像面到透镜的距离，起始取焦距（HALCON 文档的推荐）。注意物侧远心 + 倾斜型号
        // 的首参是放大倍率、tuple 里没有 Focus 槽，但这一槽仍要一个长度值——所以 setup 里两个字段都留着
        case CamParSlot::ImagePlaneDist: return setup.dFocusMm * kMeterPerMm;
        case CamParSlot::Tilt:
        case CamParSlot::Rot:           return 0.0;                          // 起始按「没倾斜」
        case CamParSlot::Sx:
        case CamParSlot::Sy:            return setup.dPixelSizeUm * kMeterPerUm;
        // 20260913 ZJH 主点起始取图心。Cx 是**列**、Cy 是**行**——两者写反在方形图上完全看不出来，
        // 而工业相机绝大多数不是方形图，写反了标定会明显变差却不报错
        case CamParSlot::Cx:            return nWidth * 0.5;
        case CamParSlot::Cy:            return nHeight * 0.5;
        case CamParSlot::ImageWidth:    return nWidth;
        case CamParSlot::ImageHeight:   return nHeight;
    }
    return 0.0;
}

// 20260913 ZJH 把 HTuple 的第 i 个元素当 double 取；越界返回 0
double tupleAt(const HTuple& tup, Hlong i) {
    return (i >= 0 && i < tup.Length()) ? tup[i].D() : 0.0;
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
        return QStringLiteral("板厚与工件高必须是有限数，收到 %1 / %2 mm").arg(dPlateThicknessMm).arg(dPartHeightMm);
    }
    // 20260929 ZJH 厚度是实物尺寸，负数只能是填错；工件高是坐标（凹槽底可以低于放置面），不限符号
    if (dPlateThicknessMm < 0.0) {
        return QStringLiteral("板厚不能为负，收到 %1 mm").arg(dPlateThicknessMm);
    }
    return QString();  // 合法
}

// 20260929 ZJH 标定表备注里的测量面那一段。两个数都是 0 时返回空串，备注与旧版逐字相同；
// 只要填过任何一个就照记（哪怕两者相等、抬高为 0），事后查「当时按多厚的板算的」有据可依
QString measurePlaneNote(double dPlateThicknessMm, double dPartHeightMm) {
    // 20260929 ZJH 都没填 = 就在板面上量，不加这一段
    if (dPlateThicknessMm == 0.0 && dPartHeightMm == 0.0) return QString();
    return QStringLiteral("；测量面比板面高 %1 mm（工件高 %2 − 板厚 %3），残差在板面上回算")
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

FindRetry findRetryFor(CalibBoardKind eBoard) {
    // 20260929 ZJH 两种板能调的参数不同：文档给矩形板列 alpha / gap_tolerance / max_diam_marks，六边形板只列 sigma。
    // 选错不会报错：把 alpha 传给六边形板 HALCON 静默忽略（09-29 实测），所以必须按板型分
    if (eBoard == CalibBoardKind::RectDots) return {"alpha", 0.5};
    if (eBoard == CalibBoardKind::HexDots) return {"sigma", 1.5};
    return {};  // 认不出板型：不重试
}

// 20260929 ZJH 找一张图上的板：先默认参数，失败再按板型放宽重试一次。
// 返回 true = 找到（pbRetried 标出是不是靠重试）；false = 没找到，pnCode / pstrMsg 带回**默认参数那次**的错误
//（最能代表这张图本身的毛病，重试的错误只是它的变体）
bool findCalibObjectWithRetry(HCalibData& calibData, const HImage& hoImage, int nPose, CalibBoardKind eBoard,
                              bool* pbRetried, int* pnCode, QString* pstrMsg) {
    *pbRetried = false;
    try {
        calibData.FindCalibObject(hoImage, 0, 0, nPose, HTuple(), HTuple());
        return true;  // 默认参数就找到了
    } catch (HException& e) {
        *pnCode = static_cast<int>(e.ErrorCode());                 // 默认那次的错误码
        *pstrMsg = QString::fromUtf8(e.ErrorMessage().Text());     // 与原文
    }
    const FindRetry r = findRetryFor(eBoard);  // 这种板放宽哪个参数
    if (!r.szName) return false;               // 不重试的板型
    try {
        calibData.FindCalibObject(hoImage, 0, 0, nPose, HTuple(r.szName), HTuple(r.dValue));
        *pbRetried = true;
        return true;  // 放宽后找到
    } catch (HException&) {
        return false;  // 放宽了也不行：报默认那次的错
    }
}

// 20260929 ZJH 标定解完、参数却装不进标定表（整幅图映射失败之类）——多半是发散。带上重投影误差并点明：
// 原来只报「整幅图上只有 0 个点映射成功，无法拟一阶近似」，现场看不出是标定本身跑飞了
//（09-29 实测：倾斜物方远心在自相矛盾的合成图上重投影 629 px，报的就是这句）
QString unusableResultError(double dReprojPx, const QString& strWhy) {
    return QStringLiteral("标定解出来的参数用不了（HALCON 重投影 %1 px）：%2——多半是发散：起始焦距 / 像元尺寸"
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
    HTuple htRow, htCol, htIndex, htPose;
    calibData.GetCalibDataObservPoints(0, 0, nIdx, &htRow, &htCol, &htIndex, &htPose);
    const QVector<double> vecRow = calibTupleToVec(htRow);
    const QVector<double> vecCol = calibTupleToVec(htCol);
    const QVector<double> vecIdx = calibTupleToVec(htIndex);
    const qsizetype nObs = std::min(vecRow.size(), vecCol.size());   // 20260929 ZJH 行列两组取短的那组
    if (nObs < 4) return;   // planar_analytic 至少要 4 个点对

    HTuple htX, htY, htZ, htObsRow, htObsCol;
    QVector<double> vecTrueXm, vecTrueYm;
    for (int k = 0; k < nObs; ++k) {
        const int nMark = (k < vecIdx.size()) ? static_cast<int>(vecIdx[k]) : k;
        if (nMark < 0 || nMark >= vecObjX.size()) continue;
        htX.Append(HTuple(vecObjX[nMark]));
        htY.Append(HTuple(vecObjY[nMark]));
        htZ.Append(HTuple(0.0));            // 标定板是平面，Z 恒 0
        htObsRow.Append(HTuple(vecRow[k]));
        htObsCol.Append(HTuple(vecCol[k]));
        vecTrueXm.push_back(vecObjX[nMark]);
        vecTrueYm.push_back(vecObjY[nMark]);
    }
    if (htX.Length() < 4) return;

    // 20260913 ZJH 内参固定、只解这一张的位姿。planar_analytic 是「点共面」该用的那一档；
    // 生产时也正是这个处境——相机内参是标好的，工件位姿每件都不一样、必须现场解
    // 20260929 ZJH 「点共面」那一档按镜头分：物方远心要 telecentric_planar，传 planar_analytic 报 #1307。
    // 远心下这张图位姿的 z 平移解不出、且平面点有两个等价解（文档原话），但两者在 z=0 平面上的
    // 投影完全相同，下面的像素→物理误差不受影响
    double dQuality = 0.0;
    const QByteArray baMethod = CalibSolver::planarPoseMethodFor(plate.strCameraType).toLatin1();  // 按标定的型号选 Method
    const HPose hoPose = hoCamPar.VectorToPose(htX, htY, htZ, htObsRow, htObsCol,
                                               HString(baMethod.constData()), HString("error"), &dQuality);

    // 20260913 ZJH 误差走**生产同一条代码路径**：给定的内参 + 这一张现解的位姿组一个 CalibTable，
    // 再用它的 pixelToWorldMm / worldMmToPixel。另写一套「测试专用」的算法，
    // 测的就不是要交付的那个东西了
    CalibPlateData pd = plate;
    pd.vecPose = calibTupleToVec(hoPose.ConvertToTuple());
    CalibTable poseCalib;
    QString strErr;
    if (!poseCalib.setPlate(pd, &strErr)) return;

    for (int k = 0; k < vecTrueXm.size(); ++k) {
        const double dTrueXMm = vecTrueXm[k] / kMeterPerMm;
        const double dTrueYMm = vecTrueYm[k] / kMeterPerMm;
        const double dObsRow = htObsRow[k].D(), dObsCol = htObsCol[k].D();
        double dX = 0.0, dY = 0.0, dRow = 0.0, dCol = 0.0;
        if (!poseCalib.pixelToWorldMm(dObsRow, dObsCol, &dX, &dY)) continue;
        if (!poseCalib.worldMmToPixel(dTrueXMm, dTrueYMm, &dRow, &dCol)) continue;
        const double dErrMm = std::hypot(dX - dTrueXMm, dY - dTrueYMm);
        const double dErrPx = std::hypot(dRow - dObsRow, dCol - dObsCol);
        pAcc->dSumSqMm += dErrMm * dErrMm;
        pAcc->dSumSqPx += dErrPx * dErrPx;
        pAcc->dMaxMm = std::max(pAcc->dMaxMm, dErrMm);
        pAcc->dMaxPx = std::max(pAcc->dMaxPx, dErrPx);
        ++pAcc->nPoints;
    }
}

}   // namespace

QString CalibSolver::halconErrorHint(int nCode) {
    // 20260929 ZJH 原因照 HErrorDef.h 的注释意译，动作是给现场的下一步。只收标定链上现场真会碰到的码
    switch (nCode) {
        case 8395: return QStringLiteral("同一个定位图案被找到了多次：画面里可能有两块板，或背景里有像定位图案的东西——一张图只放一块板、清掉背景");
        case 8397: return QStringLiteral("标志点分割失败：多半是对比度不够、过曝或离焦——先按采图建议调曝光与对焦");
        case 8398: return QStringLiteral("标志点轮廓提取失败：图可能离焦或噪声太大——重新对焦、降低增益");
        case 8399: return QStringLiteral("没找到定位图案（六边形板是带孔的那组标志点，矩形板是带三角的外框）："
                                         "板没拍全、被遮挡，或板描述文件与实物不是同一种板");
        case 8401: return QStringLiteral("定位图案的位置对不上：板描述文件与手上的板不是同一规格，或玻璃板从背面拍成了镜像");
        case 8402: return QStringLiteral("图里没找到标定板：板不在画面内、太小，或对比度太低");
        case 8404: return QStringLiteral("找标志点的阈值已降到下限仍不成：对比度太低或噪声太大——加亮光源 / 加大曝光、降低增益");
        case 8417: return QStringLiteral("板面拟合失败：板可能拍得过斜、离焦或被遮挡");
        case 8418: return QStringLiteral("找不到下一个标志点：板没拍全、有反光，或倾斜过大");
        case 8421: return QStringLiteral("有标志点轮廓不是椭圆：反光、污渍或离焦——擦板、调光、对焦");
        case 8424: return QStringLiteral("板描述文件里的标志点间距不合理：描述文件可能损坏，或不是 HALCON 生成的");
        case 8428: return QStringLiteral("图像尺寸与相机参数不符：这批图里混了不同分辨率的图");
        case 8430: return QStringLiteral("标志点直径定不出来：标志点太小或离焦——把板拉近（官方要求直径 ≥ 20 px）");
        case 8431: return QStringLiteral("板的方向定不出来：方向标记（矩形板的三角 / 六边形板的带孔点）没拍到");
        case 8432: return QStringLiteral("标定板没有完整落在图内：矩形点阵板必须整块都在画面里");
        case 8433: return QStringLiteral("检出的标志点数目不对：部分标志点被遮挡、反光，或出了画面");
        case 8438: return QStringLiteral("标志点在图上缩成了一个点：板离得太远或标志点太小");
        case 8439: return QStringLiteral("没找到方向标记：带三角 / 带孔的那部分没拍到或被遮挡");
        case 8440: return QStringLiteral("标定没有收敛：起始焦距 / 像元尺寸（远心为放大倍率）与实际差太多，或姿态太单一——先核对镜头与相机参数");
        case 8436: return QStringLiteral("这一步不支持远心镜头");
        case 8441: return QStringLiteral("这一步不支持超远心镜头");
        case 8444: return QStringLiteral("像元尺寸必须为正：核对相机像元尺寸");
        case 8447: return QStringLiteral("相机参数非法：核对镜头型号与起始参数");
        case 8448: return QStringLiteral("焦距必须为正：核对起始焦距");
        case 8449: return QStringLiteral("放大倍率必须为正：远心镜头要填放大倍率");
        case 8450: return QStringLiteral("像面距非法：倾斜镜头的像面距起始取焦距，核对焦距");
        default:   return QString();  // 不认识的码：交给调用方退回原文
    }
}

QString CalibSolver::describeHalconError(int nCode, const QString& strHalconMessage) {
    const QString strHint = halconErrorHint(nCode);  // 认识的码给中文
    // 20260929 ZJH 认识：中文在前、原码在后（原码留给查手册 / 报技术支持）；不认识：原码 + HALCON 原文
    if (!strHint.isEmpty()) return QStringLiteral("%1（HALCON #%2）").arg(strHint).arg(nCode);
    return QStringLiteral("HALCON #%1：%2").arg(nCode).arg(strHalconMessage);
}

bool CalibSolver::liftPlanePose(const QVector<double>& vecPose, double dLiftMm, const QString& strCameraType,
                                QVector<double>* pOut, QString* pErr) {
    // 20260929 ZJH 统一的失败出口：写原因、返回 false
    auto fail = [pErr](const QString& strWhy) {
        if (pErr) *pErr = strWhy;  // 调用方要才写
        return false;              // 失败
    };
    if (!pOut) return fail(QCoreApplication::translate("CalibSolver", "测量面抬高：内部错误，输出为空"));
    if (!std::isfinite(dLiftMm)) return fail(QCoreApplication::translate("CalibSolver", "测量面抬高必须是有限数，收到 %1 mm").arg(dLiftMm));
    // 20260929 ZJH 位姿固定 7 元（3 平移 + 3 旋转 + 1 表示码），与 CalibTable::setPlate 同一条硬校验
    if (vecPose.size() != 7) return fail(QCoreApplication::translate("CalibSolver", "测量面抬高：位姿必须是 7 元，收到 %1 元").arg(vecPose.size()));
    // 20260929 ZJH 逐元查有限，挡住上游算坏的位姿
    for (double d : vecPose) {
        if (!std::isfinite(d)) return fail(QCoreApplication::translate("CalibSolver", "测量面抬高：位姿含非有限数"));
    }
    // 20260929 ZJH 不抬高就原样交回——不经 HALCON 走一圈，免得表示码之类被规范化成别的写法
    if (dLiftMm == 0.0) { *pOut = vecPose; return true; }

    try {
        const HPose hoPose(calibVecToTuple(vecPose));  // 板面在相机系下的位姿
        // 20260929 ZJH 齐次矩阵 3×4 行优先 12 元：[R00 R01 R02 Tx, R10 R11 R12 Ty, R20 R21 R22 Tz]。
        // 第 3 列是板 z 轴在相机系下的方向（单位向量），第 4 列是板原点在相机系下的位置（米）
        const HTuple htMat = hoPose.PoseToHomMat3d().ConvertToTuple();
        const double dNx = htMat[2].D(), dNy = htMat[6].D(), dNz = htMat[10].D();  // 板 z 轴（= 板面法线）
        const double dTx = htMat[3].D(), dTy = htMat[7].D(), dTz = htMat[11].D();  // 板原点
        // 20260929 ZJH 法线几乎垂直于光轴时，朝向判据 dNz 的符号不可信，明确拒绝而不是猜一个方向
        if (std::fabs(dNz) < kMinNormalAlongAxis) {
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
                return fail(QCoreApplication::translate("CalibSolver", "测量面抬高 %1 mm 会越过镜头的投影中心（板面离投影中心只有 %2 mm），"
                                           "请核对板厚与工件高")
                                .arg(dLiftMm).arg(std::fabs(dSigned) / kMeterPerMm, 0, 'f', 1));
            }
        }
        // 20260929 ZJH set_origin_pose 的平移在**板自己的坐标系**里给，单位米；只挪 z = 只沿法线平移，板内坐标不动
        const HPose hoLifted = hoPose.SetOriginPose(0.0, 0.0, dAlongZ);
        *pOut = calibTupleToVec(hoLifted.ConvertToTuple());  // 交回挪好的 7 元位姿
        return true;  // 成功
    } catch (HException& e) {
        return fail(QCoreApplication::translate("CalibSolver", "测量面抬高失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
    }
}

QVector<double> CalibSolver::startCamPar(const CalibCameraSetup& setup, int nWidth, int nHeight) {
    QVector<double> vec;
    const QVector<CamParSlot>& vecSlots = calibCamParSlots(setup.strCameraType);
    vec.reserve(vecSlots.size());
    for (CamParSlot slot : vecSlots) vec.push_back(slotStartValue(slot, setup, nWidth, nHeight));
    return vec;
}

bool CalibSolver::solveScale(double dKnownLengthMm, double dPixelLength, CalibTable* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("CalibSolver", "内部错误：输出为空"); return false; }
    if (!std::isfinite(dKnownLengthMm) || dKnownLengthMm <= 0.0) {
        if (pErr) *pErr = QCoreApplication::translate("CalibSolver", "比例标定：已知长度必须是有限正数");
        return false;
    }
    // 20260913 ZJH 像素长度也要挡 0：现场量的时候没量到（两条边没找着）就会送一个 0 进来，
    // 除下去得到 inf，再被 setScale 拒绝，报出来的错却是「mm/px 必须是有限正数」——离病因太远
    if (!std::isfinite(dPixelLength) || dPixelLength <= 0.0) {
        if (pErr) *pErr = QCoreApplication::translate("CalibSolver", "比例标定：像素长度必须是有限正数（量到 %1，多半是这一段没量着）")
                              .arg(dPixelLength);
        return false;
    }
    if (!pOut->setScale(dKnownLengthMm / dPixelLength, pErr)) return false;
    pOut->setNote(QStringLiteral("比例标定：已知 %1 mm 对应 %2 px").arg(dKnownLengthMm).arg(dPixelLength));
    return true;
}

bool CalibSolver::solveNPoint(const QVector<CalibPointPair>& vecPoints, bool bProjective,
                              CalibTable* pOut, QString* pErr) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("CalibSolver", "内部错误：输出为空"); return false; }
    if (!pOut->setNPoint(vecPoints, bProjective, pErr)) return false;
    pOut->setNote(QStringLiteral("%1 点标定（%2），残差 RMS %3 mm")
                      .arg(vecPoints.size())
                      .arg(bProjective ? QStringLiteral("投影") : QStringLiteral("仿射"))
                      .arg(pOut->residual().dRmsMm));
    return true;
}

QString CalibSolver::planarPoseMethodFor(const QString& strCameraType) {
    // 20260929 ZJH 物方远心 → 平面点只能走远心那张表里的 telecentric_planar（最少 3 个点对）；
    // 判定走槽位表（isObjectSideTelecentric），不按名字猜
    if (isObjectSideTelecentric(strCameraType)) {
        return QStringLiteral("telecentric_planar");  // 物方远心：正交投影下的平面位姿
    }
    return QStringLiteral("planar_analytic");  // 透视型（含像侧远心、超远心）与未知型号：沿用原来那一档
}

CalibSolveReport CalibSolver::solvePlate(const CalibPlateInput& input, CalibTable* pOut) {
    CalibSolveReport report;
    if (!pOut) { report.strError = QCoreApplication::translate("CalibSolver", "内部错误：输出为空"); return report; }
    if (!calibCameraTypeValid(input.setup.strCameraType)) {
        report.strError = QCoreApplication::translate("CalibSolver", "未知镜头型号：%1").arg(input.setup.strCameraType);
        return report;
    }
    if (input.vecImages.size() < kMinPoses) {
        report.strError = QCoreApplication::translate("CalibSolver", "标定板标定至少要 %1 张不同姿态的图，收到 %2 张")
                              .arg(kMinPoses).arg(input.vecImages.size());
        return report;
    }
    // 20260913 ZJH 板描述文件走与模板/模型同一条路径规矩（相对 recipes/、支持 ${环境变量}）。
    // 存在性在这里就查：HALCON 找不到板文件时报的是一个通用的文件错，看不出是「板」的问题
    const QString strDescr = abi::resolveRecipePath(input.strPlateDescr);
    if (strDescr.isEmpty() || !QFileInfo::exists(strDescr)) {
        report.strError = QCoreApplication::translate("CalibSolver", "标定板描述文件不存在：%1").arg(strDescr);
        return report;
    }
    if (input.nRefPoseIndex < 0 || input.nRefPoseIndex >= input.vecImages.size()) {
        report.strError = QCoreApplication::translate("CalibSolver", "参考姿态序号 %1 超出范围（共 %2 张）")
                              .arg(input.nRefPoseIndex).arg(input.vecImages.size());
        return report;
    }
    // 20260929 ZJH 测量面高度的两个数在解标定之前就查：标定一跑几秒到几十秒，别等跑完才说填错了
    const QString strPlaneErr = checkMeasurePlaneInput(input.dPlateThicknessMm, input.dPartHeightMm);
    if (!strPlaneErr.isEmpty()) { report.strError = strPlaneErr; return report; }

    try {
        int nWidth = 0, nHeight = 0;
        {
            // 20260913 ZJH 图像尺寸从**第一张图**取，不让用户填：填错了会让主点起始值偏到画面外
            const HImage& hoFirst = input.vecImages.front();
            Hlong nW = 0, nH = 0;
            hoFirst.GetImageSize(&nW, &nH);
            nWidth = static_cast<int>(nW);
            nHeight = static_cast<int>(nH);
        }
        if (nWidth <= 0 || nHeight <= 0) {
            report.strError = QCoreApplication::translate("CalibSolver", "第一张标定图尺寸非法");
            return report;
        }

        const QVector<double> vecStart = CalibSolver::startCamPar(input.setup, nWidth, nHeight);
        HCalibData calibData;
        calibData.CreateCalibData("calibration_object", 1, 1);
        // 20260913 ZJH CameraType 传空 tuple：内参 tuple 自己第一元就带着型号（现行形式），
        // 两处都给反而会在不一致时报一个含糊的错。HALCON 示例 calibrate_cameras_precision.hdev 也是这么传的
        calibData.SetCalibDataCamParam(HTuple(0), HTuple(),
                                       HCamPar(calibMakeCamParTuple(input.setup.strCameraType, vecStart)));
        calibData.SetCalibDataCalibObject(0, HTuple(strDescr.toUtf8().constData()));

        // 20260913 ZJH 逐张找板。**一张失败不放弃整批**：现场十几张里有一两张没拍全是常态，
        // 记下序号让向导标红即可。姿态序号沿用图序号（HALCON 允许稀疏），这样报告里的序号与用户看到的图一一对应
        // 20260929 ZJH 失败先按板型放宽平滑重试一次；仍失败则把原因（中文 + 原码）与序号一起记下
        const CalibBoardKind eBoard = calibBoardKindFromDescr(strDescr);  // 决定能放宽哪个参数
        for (int i = 0; i < input.vecImages.size(); ++i) {
            bool bRetried = false;  // 是不是靠重试才找到
            int nCode = 0;          // 默认参数那次的错误码
            QString strMsg;         // 与原文
            if (findCalibObjectWithRetry(calibData, input.vecImages[i], i, eBoard, &bRetried, &nCode, &strMsg)) {
                ++report.nUsedPoses;
                // 20260929 ZJH 救回来的记一笔：能用，但这张多半偏噪 / 偏暗
                if (bRetried) {
                    report.lstRetriedNotes << QCoreApplication::translate("CalibSolver", "第 %1 张：默认参数没找到板（%2），加大平滑 %3=%4 后找到——"
                                                             "这张多半偏噪或偏暗，建议按采图建议重拍")
                                                  .arg(i + 1).arg(describeHalconError(nCode, strMsg))
                                                  .arg(QLatin1String(findRetryFor(eBoard).szName))
                                                  .arg(findRetryFor(eBoard).dValue);
                }
            } else {
                report.vecFailedImages.push_back(i);
                report.lstFailedReasons << QCoreApplication::translate("CalibSolver", "第 %1 张：%2").arg(i + 1).arg(describeHalconError(nCode, strMsg));
            }
        }
        if (report.nUsedPoses < kMinPoses) {
            report.strError = QCoreApplication::translate("CalibSolver", "只在 %1 张图里找到标定板（至少要 %2 张）：检查板是否拍全、"
                                             "有无反光、板描述文件是否与实物一致")
                                  .arg(report.nUsedPoses).arg(kMinPoses);
            return report;
        }
        if (report.vecFailedImages.contains(input.nRefPoseIndex)) {
            report.strError = QCoreApplication::translate("CalibSolver", "参考姿态那张图（第 %1 张）没找到标定板，"
                                             "换一张作参考或重拍这一张").arg(input.nRefPoseIndex + 1);
            return report;
        }

        report.dHalconErrorPx = calibData.CalibrateCameras();

        const HTuple htCamPar = calibData.GetCalibData(HString("camera"), HTuple(0), HTuple("params"));
        QString strTypeBack;
        QVector<double> vecCamPar;
        if (!calibSplitCamParTuple(htCamPar, &strTypeBack, &vecCamPar)) {
            report.strError = QCoreApplication::translate("CalibSolver", "标定结果的内参格式不认识（长度 %1）").arg(htCamPar.Length());
            return report;
        }

        // 20260913 ZJH 位姿索引是**两元** [标定物号, 姿态号]，不是一个数。传一个数不会报错，
        // 只会取到别的东西——这是 get_calib_data 最容易用错的一处
        // 20260929 ZJH 更正：原注释写的是 [相机号, 姿态号]；26.05 文档为 [CalibObjIdx, CalibObjPoseIdx]。
        // 单板单相机时两者都是 0、读数不受影响，但以后接多板时照旧注释去填会取错板
        HTuple htPoseIdx(static_cast<Hlong>(0));
        htPoseIdx = htPoseIdx.TupleConcat(HTuple(static_cast<Hlong>(input.nRefPoseIndex)));
        HTuple htPose = calibData.GetCalibData(HString("calib_obj_pose"), htPoseIdx, HTuple("pose"));

        // 20260913 ZJH 把世界原点从板中心挪到用户指定处。set_origin_pose 的平移单位是**米**
        if (input.dOriginDxMm != 0.0 || input.dOriginDyMm != 0.0) {
            const HPose hoShifted = HPose(htPose).SetOriginPose(input.dOriginDxMm * kMeterPerMm,
                                                                input.dOriginDyMm * kMeterPerMm, 0.0);
            htPose = hoShifted.ConvertToTuple();
        }

        CalibPlateData plate;
        plate.strCameraType = strTypeBack;
        plate.vecCamPar     = vecCamPar;
        plate.vecPose       = calibTupleToVec(htPose);
        plate.strPlateDescr = QFileInfo(strDescr).fileName();
        plate.nImageWidth   = nWidth;
        plate.nImageHeight  = nHeight;
        plate.nPoseCount    = report.nUsedPoses;

        QString strErr;
        // 20260929 ZJH 测量面抬高**先算好、先校验**，再碰 pOut：不合法时 pOut 保持调用前的样子，不留半截状态
        const double dLiftMm = input.dPartHeightMm - input.dPlateThicknessMm;  // 被测面比板面高多少（朝镜头为正）
        QVector<double> vecMeasPose = plate.vecPose;                           // 生产用的世界平面；不抬高时就是板面
        if (!CalibSolver::liftPlanePose(plate.vecPose, dLiftMm, strTypeBack, &vecMeasPose, &strErr)) {
            report.strError = strErr;
            return report;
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
        const HTuple htObjY = calibData.GetCalibData(HString("calib_obj"), HTuple(0), HTuple("y"));
        HTuple htRow, htCol, htIndex, htObsPose;
        calibData.GetCalibDataObservPoints(0, 0, input.nRefPoseIndex, &htRow, &htCol, &htIndex, &htObsPose);

        CalibResidual res;
        double dSumSqMm = 0.0, dSumSqPx = 0.0;
        const Hlong nObs = std::min<Hlong>(htRow.Length(), htCol.Length());
        for (Hlong k = 0; k < nObs; ++k) {
            const Hlong nIdx = (k < htIndex.Length()) ? htIndex[k].L() : k;
            if (nIdx < 0 || nIdx >= htObjX.Length() || nIdx >= htObjY.Length()) continue;
            // 板坐标（米）→ 世界坐标（mm，已按 set_origin_pose 挪过原点，所以这里同样要减）
            const double dTrueXMm = tupleAt(htObjX, nIdx) / kMeterPerMm - input.dOriginDxMm;
            const double dTrueYMm = tupleAt(htObjY, nIdx) / kMeterPerMm - input.dOriginDyMm;
            const double dObsRow = tupleAt(htRow, k);
            const double dObsCol = tupleAt(htCol, k);
            double dX = 0.0, dY = 0.0, dRow = 0.0, dCol = 0.0;
            // 20260929 ZJH 走板面那一层（tblSurface）：标志点在板面上，拿抬高后的平面去比会把视差算成标定误差
            if (!tblSurface.pixelToWorldMm(dObsRow, dObsCol, &dX, &dY)) continue;
            if (!tblSurface.worldMmToPixel(dTrueXMm, dTrueYMm, &dRow, &dCol)) continue;
            const double dErrMm = std::hypot(dX - dTrueXMm, dY - dTrueYMm);
            const double dErrPx = std::hypot(dRow - dObsRow, dCol - dObsCol);
            dSumSqMm += dErrMm * dErrMm;
            dSumSqPx += dErrPx * dErrPx;
            res.dMaxMm = std::max(res.dMaxMm, dErrMm);
            res.dMaxPx = std::max(res.dMaxPx, dErrPx);
            ++res.nCount;
        }
        if (res.nCount > 0) {
            res.dRmsMm = std::sqrt(dSumSqMm / res.nCount);
            res.dRmsPx = std::sqrt(dSumSqPx / res.nCount);
        }

        // 20260929 ZJH 残差算完，才把测量面那一层写进 pOut（setPlate 会清掉残差与备注，所以两者都在它之后补）
        plate.vecPose = vecMeasPose;
        if (!pOut->setPlate(plate, &strErr)) { report.strError = strErr; return report; }
        pOut->setResidual(res);
        report.residual = res;

        pOut->setNote(QStringLiteral("标定板标定：%1，%2 张姿态，板 %3，HALCON 重投影 %4 px，"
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
        vecUsed.reserve(input.vecImages.size());
        for (int i = 0; i < input.vecImages.size(); ++i) {
            if (!report.vecFailedImages.contains(i)) vecUsed.push_back(i);
        }
        // 20260929 ZJH 带上板型与原图：按官方门槛逐图查标志点直径 / 对比度 / 过曝 / 均匀度，张数按板型提示
        CalibQualityOptions qopt;
        qopt.eBoard = calibBoardKindFromDescr(strDescr);
        qopt.pImages = &input.vecImages;
        report.quality = calibAssessQuality(calibData, strTypeBack, nWidth, nHeight, vecUsed,
                                            report.dHalconErrorPx, qopt);

        report.bOk = true;
        return report;
    } catch (HException& e) {
        // 20260929 ZJH 认识的码出中文原因（如 #8440 不收敛），不认识的保留原文
        report.strError = QCoreApplication::translate("CalibSolver", "标定失败：%1")
                              .arg(describeHalconError(static_cast<int>(e.ErrorCode()), QString::fromUtf8(e.ErrorMessage().Text())));
        return report;
    }
}


// ============================================================================
// 20260913 ZJH M5-T2 Q2 校验
// ============================================================================

CalibLengthCheck CalibSolver::verifyKnownLength(const abi::ICalibView& calib,
                                                double dRow1, double dCol1, double dRow2, double dCol2,
                                                double dNominalMm) {
    CalibLengthCheck out;
    out.dNominalMm = dNominalMm;
    if (!calib.hasScale()) { out.strError = QCoreApplication::translate("CalibSolver", "没有标定"); return out; }
    if (!std::isfinite(dNominalMm) || dNominalMm <= 0.0) {
        out.strError = QCoreApplication::translate("CalibSolver", "标称长度必须是有限正数，收到 %1").arg(dNominalMm);
        return out;
    }
    double dX1 = 0.0, dY1 = 0.0, dX2 = 0.0, dY2 = 0.0;
    // 20260913 ZJH 精确档：两端各自映到世界再求距离。用局部比例近似去校验标定是循环论证
    //（近似本身就带着这套标定的误差，量出来当然「准」）
    if (!calib.pixelToWorldMm(dRow1, dCol1, &dX1, &dY1) || !calib.pixelToWorldMm(dRow2, dCol2, &dX2, &dY2)) {
        out.strError = QCoreApplication::translate("CalibSolver", "这两个像素点映不到世界平面");
        return out;
    }
    out.dMeasuredMm = std::hypot(dX2 - dX1, dY2 - dY1);
    // 20260913 ZJH 偏差**带符号**：量偏大与量偏小是两种不同的问题（前者多半是比例偏大或板放低了，
    // 后者反之），取绝对值会把这条线索抹掉
    out.dDeviationMm = out.dMeasuredMm - dNominalMm;
    out.dRelative = out.dDeviationMm / dNominalMm;
    out.bOk = true;
    return out;
}

CalibHoldoutResult CalibSolver::holdoutValidate(const CalibPlateInput& input, int nTrainPoses) {
    CalibHoldoutResult out;
    const qsizetype nTotal = input.vecImages.size();   // 20260929 ZJH 全部标定图张数；与容器同型不收窄
    // 20260913 ZJH 训练集本身要够解得动（kMinPoses），留出集至少要留 1 张，否则这个校验没有意义
    if (nTrainPoses < kMinPoses || nTrainPoses >= nTotal) {
        out.strError = QCoreApplication::translate("CalibSolver", "留出法：训练张数要在 %1 到 %2 之间，收到 %3")
                           .arg(kMinPoses).arg(nTotal - 1).arg(nTrainPoses);
        return out;
    }

    // ---- 1) 只用训练集解标定 ----
    CalibPlateInput trainInput = input;
    trainInput.vecImages = input.vecImages.mid(0, nTrainPoses);
    trainInput.nRefPoseIndex = 0;
    CalibTable trained;
    const CalibSolveReport rTrain = CalibSolver::solvePlate(trainInput, &trained);
    if (!rTrain.bOk) { out.strError = QCoreApplication::translate("CalibSolver", "训练集标定失败：%1").arg(rTrain.strError); return out; }
    out.nTrainPoses = rTrain.nUsedPoses;
    out.dFitRmsPx = rTrain.dHalconErrorPx;

    try {
        const QString strDescr = abi::resolveRecipePath(input.strPlateDescr);
        const HCamPar hoCamPar(calibMakeCamParTuple(trained.plate().strCameraType, trained.plate().vecCamPar));

        // ---- 2) 在留出集上找板。**内参固定用训练出来的那套**，只解位姿 ----
        // 另建一个 HCalibData 只为借它的 find_calib_object 与板模型；位姿**不**由它算——
        // 那会连内参一起再优化一遍，就不是「留出」了。位姿由下面的 vector_to_pose 在内参固定的前提下单独解
        HCalibData testData;
        testData.CreateCalibData("calibration_object", 1, 1);
        testData.SetCalibDataCamParam(HTuple(0), HTuple(), hoCamPar);
        testData.SetCalibDataCalibObject(0, HTuple(strDescr.toUtf8().constData()));
        QVector<int> vecTestPoses;
        // 20260929 ZJH 找板规则与训练集一致（含同一次放宽重试）：否则训练那边能救回的图，到留出这边被悄悄丢掉
        const CalibBoardKind eBoard = calibBoardKindFromDescr(strDescr);
        for (int i = nTrainPoses; i < nTotal; ++i) {
            bool bRetried = false;  // 留出这边不单独报重试，只管找没找到
            int nCode = 0;
            QString strMsg;
            // 20260929 ZJH 这一张没检出就跳过，不让一张坏图废掉整个校验
            if (findCalibObjectWithRetry(testData, input.vecImages[i], i, eBoard, &bRetried, &nCode, &strMsg)) {
                vecTestPoses.push_back(i);
            }
        }
        if (vecTestPoses.isEmpty()) {
            out.strError = QCoreApplication::translate("CalibSolver", "留出集里一张也没找到标定板");
            return out;
        }
        out.nTestPoses = static_cast<int>(vecTestPoses.size());   // 20260929 ZJH 结果字段是 int；留出集几张到几十张

        // 板上标记点的真值（板坐标系，单位米）
        QVector<double> vecObjX, vecObjY;
        if (!calibObjectMarks(testData, &vecObjX, &vecObjY)) {   // 20261012 ZJH Q6-T5：与单图重投影共用
            out.strError = QCoreApplication::translate("CalibSolver", "取不到标定板的标记点真值");
            return out;
        }

        // 20261012 ZJH Q6-T5：逐张换算抽成 accumulatePoseReprojection（单图重投影也用它）；
        // 同样的点、同样的累计顺序、最大值同样从 0 起，结果与抽出前逐位相同
        ReprojAccum acc;
        for (int nIdx : vecTestPoses) {
            accumulatePoseReprojection(testData, nIdx, trained.plate(), hoCamPar, vecObjX, vecObjY, &acc);
        }
        out.nTestPoints = acc.nPoints;      // 换算成功的点数
        out.dHoldoutMaxMm = acc.dMaxMm;     // 世界误差最大值
        out.dHoldoutMaxPx = acc.dMaxPx;     // 像素误差最大值
        if (out.nTestPoints < 1) {
            out.strError = QCoreApplication::translate("CalibSolver", "留出集上一个点也没能换算，给不出精度");
            return out;
        }
        out.dHoldoutRmsMm = std::sqrt(acc.dSumSqMm / out.nTestPoints);
        out.dHoldoutRmsPx = std::sqrt(acc.dSumSqPx / out.nTestPoints);
        out.bOk = true;
        return out;
    } catch (HException& e) {
        // 20260929 ZJH 同上，错误码走中文对照
        out.strError = QCoreApplication::translate("CalibSolver", "留出法校验失败：%1")
                           .arg(describeHalconError(static_cast<int>(e.ErrorCode()), QString::fromUtf8(e.ErrorMessage().Text())));
        return out;
    }
}

// 20261012 ZJH Q6-T5 精度体检第 5 步：单张板图按已有内参算重投影。换算与留出法同一段（accumulatePoseReprojection）
CalibPlateReprojection CalibSolver::plateReprojection(const CalibPlateData& plate, const QString& strPlateDescr,
                                                      const HImage& hoImage) {
    CalibPlateReprojection out;
    // 20261012 ZJH 没有板标定的内参就无从比起（比例 / 九点标定的工位第 5 步本不适用，走到这里是调用方没拦）
    if (plate.vecCamPar.isEmpty() || !calibCameraTypeValid(plate.strCameraType)) {
        out.strError = QCoreApplication::translate("CalibSolver", "这个工位没有标定板标定的内参，算不了重投影");
        return out;   // 返回失败：没内参
    }
    // 20261012 ZJH 标定只记了板描述文件的文件名，找板要全路径，必须由调用方给
    if (strPlateDescr.trimmed().isEmpty()) {
        out.strError = QCoreApplication::translate("CalibSolver", "没选板描述文件（.descr / .cpd）");
        return out;   // 返回失败：没板描述文件
    }
    if (!hoImage.IsInitialized()) {
        out.strError = QCoreApplication::translate("CalibSolver", "没有板图");
        return out;   // 返回失败：没图
    }
    try {
        // 20261012 ZJH 内参是按标定时的图幅解的：图幅不同（换了相机、开了 ROI、改了分箱）时主点与畸变全对不上，
        // 算出来的「重投影」没有意义，直接说清楚
        const Hlong nWidth = hoImage.Width(), nHeight = hoImage.Height();   // 这张图的宽高
        if (plate.nImageWidth > 0 && plate.nImageHeight > 0 && (nWidth != plate.nImageWidth || nHeight != plate.nImageHeight)) {
            out.strError = QCoreApplication::translate("CalibSolver", "图幅变了：标定时 %1×%2，这张 %3×%4——换过相机或改过 ROI / 分箱就要重标")
                               .arg(plate.nImageWidth).arg(plate.nImageHeight).arg(nWidth).arg(nHeight);
            return out;   // 返回失败：图幅不同
        }
        const QString strDescr = abi::resolveRecipePath(strPlateDescr.trimmed());   // 展开 ${HALCONROOT} 之类
        const HCamPar hoCamPar(calibMakeCamParTuple(plate.strCameraType, plate.vecCamPar));
        // 另建一个 HCalibData 只为借它的 find_calib_object 与板模型（同留出法）；位姿由 accumulatePoseReprojection 在内参固定下单独解
        HCalibData data;
        data.CreateCalibData("calibration_object", 1, 1);
        data.SetCalibDataCamParam(HTuple(0), HTuple(), hoCamPar);
        data.SetCalibDataCalibObject(0, HTuple(strDescr.toUtf8().constData()));
        bool bRetried = false;   // 单图不单独报重试，只管找没找到
        int nCode = 0;           // 默认参数那次的 HALCON 错误码
        QString strMsg;          // 与原文
        if (!findCalibObjectWithRetry(data, hoImage, 0, calibBoardKindFromDescr(strDescr), &bRetried, &nCode, &strMsg)) {
            out.strError = QCoreApplication::translate("CalibSolver", "这张图里没找到标定板：%1").arg(describeHalconError(nCode, strMsg));
            return out;   // 返回失败：没找到板
        }
        QVector<double> vecObjX, vecObjY;   // 板上标记点的真值（板坐标系，米）
        if (!calibObjectMarks(data, &vecObjX, &vecObjY)) {
            out.strError = QCoreApplication::translate("CalibSolver", "取不到标定板的标记点真值");
            return out;   // 返回失败：板模型异常
        }
        ReprojAccum acc;
        accumulatePoseReprojection(data, 0, plate, hoCamPar, vecObjX, vecObjY, &acc);
        if (acc.nPoints < 1) {
            out.strError = QCoreApplication::translate("CalibSolver", "板上一个点也没能换算，给不出重投影");
            return out;   // 返回失败：一个点都没换算成
        }
        out.nPoints = acc.nPoints;
        out.dRmsPx = std::sqrt(acc.dSumSqPx / acc.nPoints);
        out.dMaxPx = acc.dMaxPx;
        out.dRmsMm = std::sqrt(acc.dSumSqMm / acc.nPoints);
        out.dMaxMm = acc.dMaxMm;
        out.bOk = true;
        return out;   // 返回成功：带 RMS
    } catch (HException& e) {
        out.strError = QCoreApplication::translate("CalibSolver", "单图重投影失败：%1")
                           .arg(describeHalconError(static_cast<int>(e.ErrorCode()), QString::fromUtf8(e.ErrorMessage().Text())));
        return out;   // 返回失败：HALCON 异常（错误码走中文对照）
    }
}


// ============================================================================
// 20260913 ZJH M5-T2 Q5 编码棋盘格标定
// ============================================================================

CalibSolveReport CalibSolver::solveCodedBoard(const CalibCodedBoardInput& input, CalibTable* pOut) {
    CalibSolveReport report;
    if (!pOut) { report.strError = QCoreApplication::translate("CalibSolver", "内部错误：输出为空"); return report; }
    if (!calibCameraTypeValid(input.setup.strCameraType)) {
        report.strError = QCoreApplication::translate("CalibSolver", "未知镜头型号：%1").arg(input.setup.strCameraType);
        return report;
    }
    if (input.vecImages.size() < kMinPoses) {
        report.strError = QCoreApplication::translate("CalibSolver", "编码棋盘格标定至少要 %1 张**不同姿态**的图，收到 %2 张。"
                                         "一张图解不出内参——焦距与工作距离在数学上分不开")
                              .arg(kMinPoses).arg(input.vecImages.size());
        return report;
    }
    if (input.nRefPoseIndex < 0 || input.nRefPoseIndex >= input.vecImages.size()) {
        report.strError = QCoreApplication::translate("CalibSolver", "参考姿态序号 %1 超出范围（共 %2 张）")
                              .arg(input.nRefPoseIndex).arg(input.vecImages.size());
        return report;
    }
    // 20260929 ZJH 测量面高度的两个数在找板、解标定之前就查（同 solvePlate）
    const QString strPlaneErr = checkMeasurePlaneInput(input.dPlateThicknessMm, input.dPartHeightMm);
    if (!strPlaneErr.isEmpty()) { report.strError = strPlaneErr; return report; }

    try {
        int nWidth = 0, nHeight = 0;
        {
            Hlong nW = 0, nH = 0;
            input.vecImages.front().GetImageSize(&nW, &nH);
            nWidth = static_cast<int>(nW);
            nHeight = static_cast<int>(nH);
        }
        if (nWidth <= 0 || nHeight <= 0) {
            report.strError = QCoreApplication::translate("CalibSolver", "第一张图尺寸非法");
            return report;
        }

        // ---- 1) 逐图检测 ----
        report.vecBoardDetections.reserve(input.vecImages.size());
        for (int i = 0; i < input.vecImages.size(); ++i) {
            CalibBoardDetection det = CalibCodedBoardDetector::detect(input.vecImages[i], input.board);
            if (!det.bOk || det.vecCorners.size() < 4) {
                report.vecFailedImages.push_back(i);
                // 20260929 ZJH 原因与序号一一对应（同圆点板那条路）：检测器报了错就用它的，否则是角点太少
                report.lstFailedReasons << QCoreApplication::translate("CalibSolver", "第 %1 张：%2").arg(i + 1)
                                               .arg(!det.strError.isEmpty() ? det.strError
                                                                            : QCoreApplication::translate("CalibSolver", "只找到 %1 个角点（至少要 4 个）").arg(det.vecCorners.size()));
            }
            report.vecBoardDetections.push_back(det);
        }
        QVector<int> vecUsed;
        for (int i = 0; i < input.vecImages.size(); ++i) {
            if (!report.vecFailedImages.contains(i)) vecUsed.push_back(i);
        }
        report.nUsedPoses = static_cast<int>(vecUsed.size());   // 20260929 ZJH 报告字段是 int；标定图几十张
        if (report.nUsedPoses < kMinPoses) {
            QString strWhy;
            for (int i : report.vecFailedImages) {
                if (!strWhy.isEmpty()) strWhy += QCoreApplication::translate("CalibSolver", "；");
                strWhy += QCoreApplication::translate("CalibSolver", "第 %1 张：%2").arg(i + 1)
                              .arg(report.vecBoardDetections[i].strError.isEmpty()
                                       ? QCoreApplication::translate("CalibSolver", "角点太少") : report.vecBoardDetections[i].strError);
            }
            report.strError = QCoreApplication::translate("CalibSolver", "只有 %1 张图检出可用（至少要 %2 张）。%3")
                                  .arg(report.nUsedPoses).arg(kMinPoses).arg(strWhy);
            return report;
        }
        if (report.vecFailedImages.contains(input.nRefPoseIndex)) {
            report.strError = QCoreApplication::translate("CalibSolver", "参考姿态那张图（第 %1 张）没检出板，换一张作参考")
                                  .arg(input.nRefPoseIndex + 1);
            return report;
        }

        // ---- 2) 汇总标定物的 3D 点表 ----
        // 20260913 ZJH HALCON 的自定义标定物是**一份全局点表**，每张图的观测靠下标引到它上面。
        // 各张图看到的格子不一样（板拍不全很正常），所以这里取全部图所见格子的**并集**，
        // 每个格子在表里只出现一次。原点平移在这里一次性扣掉，之后所有图共享同一个世界原点
        QHash<qint64, int> mapCellToIdx;
        QVector<double> vecObjX, vecObjY;
        auto cellKey = [](int x, int y) {
            return (static_cast<qint64>(x) << 32) ^ static_cast<quint32>(y);
        };
        for (int i : vecUsed) {
            for (const CalibBoardCorner& c : report.vecBoardDetections[i].vecCorners) {
                const qint64 nKey = cellKey(c.nCellX, c.nCellY);
                if (mapCellToIdx.contains(nKey)) continue;
                mapCellToIdx.insert(nKey, static_cast<int>(vecObjX.size()));   // 20260929 ZJH 表值是 int 下标；板上格点数百到数千
                vecObjX.push_back((c.dXMm - input.dOriginDxMm) * kMeterPerMm);
                vecObjY.push_back((c.dYMm - input.dOriginDyMm) * kMeterPerMm);
            }
        }
        if (vecObjX.size() < 4) {
            report.strError = QCoreApplication::translate("CalibSolver", "全部图加起来只看到 %1 个格点，太少").arg(vecObjX.size());
            return report;
        }
        HTuple htObj;
        for (double d : vecObjX) htObj.Append(HTuple(d));
        for (double d : vecObjY) htObj.Append(HTuple(d));
        for (int k = 0; k < vecObjX.size(); ++k) htObj.Append(HTuple(0.0));   // Z 恒 0：板是平面

        // ---- 3) 装模型：起始内参 + 自定义标定物 + 逐图观测 ----
        const QVector<double> vecStart = CalibSolver::startCamPar(input.setup, nWidth, nHeight);
        const HCamPar hoStartCam(calibMakeCamParTuple(input.setup.strCameraType, vecStart));
        HCalibData calibData;
        calibData.CreateCalibData("calibration_object", 1, 1);
        calibData.SetCalibDataCamParam(HTuple(0), HTuple(), hoStartCam);
        calibData.SetCalibDataCalibObject(0, htObj);

        for (int i : vecUsed) {
            const QVector<CalibBoardCorner>& vecC = report.vecBoardDetections[i].vecCorners;
            HTuple htRow, htCol, htIdx, htX, htY, htZ;
            for (const CalibBoardCorner& c : vecC) {
                const int nIdx = mapCellToIdx.value(cellKey(c.nCellX, c.nCellY), -1);
                if (nIdx < 0) continue;
                htRow.Append(HTuple(c.dRow));
                htCol.Append(HTuple(c.dCol));
                htIdx.Append(HTuple(static_cast<Hlong>(nIdx)));
                htX.Append(HTuple((c.dXMm - input.dOriginDxMm) * kMeterPerMm));
                htY.Append(HTuple((c.dYMm - input.dOriginDyMm) * kMeterPerMm));
                htZ.Append(HTuple(0.0));
            }
            if (htRow.Length() < 4) { continue; }
            // 20260913 ZJH HALCON 要求每张观测**自带一个初始位姿**（它只做优化，不做全局搜索）。
            // 用起始内参 + 这张图的点对现解一个：planar_analytic 是「点共面」该用的那一档。
            // 起始内参不准没关系——位姿初值只要落在收敛域里就行，calibrate_cameras 会把两者一起精化
            // 20260929 ZJH 物方远心型号改走 telecentric_planar（见 planarPoseMethodFor）；
            // 之前一律传 planar_analytic，远心镜头用编码板一标就报 #1307，根本走不到 calibrate_cameras
            double dQuality = 0.0;
            const QByteArray baMethod = CalibSolver::planarPoseMethodFor(input.setup.strCameraType).toLatin1();  // 按所选镜头型号选 Method
            const HPose hoPose = hoStartCam.VectorToPose(htX, htY, htZ, htRow, htCol,
                                                         HString(baMethod.constData()), HString("error"), &dQuality);
            calibData.SetCalibDataObservPoints(0, 0, i, htRow, htCol, htIdx, hoPose.ConvertToTuple());
        }

        // ---- 4) 标定 ----
        report.dHalconErrorPx = calibData.CalibrateCameras();

        const HTuple htCamPar = calibData.GetCalibData(HString("camera"), HTuple(0), HTuple("params"));
        QString strTypeBack;
        QVector<double> vecCamPar;
        if (!calibSplitCamParTuple(htCamPar, &strTypeBack, &vecCamPar)) {
            report.strError = QCoreApplication::translate("CalibSolver", "标定结果的内参格式不认识（长度 %1）").arg(htCamPar.Length());
            return report;
        }
        HTuple htPoseIdx(static_cast<Hlong>(0));
        htPoseIdx = htPoseIdx.TupleConcat(HTuple(static_cast<Hlong>(input.nRefPoseIndex)));
        const HTuple htPose = calibData.GetCalibData(HString("calib_obj_pose"), htPoseIdx, HTuple("pose"));

        CalibPlateData plate;
        plate.strCameraType = strTypeBack;
        plate.vecCamPar     = vecCamPar;
        plate.vecPose       = calibTupleToVec(htPose);
        plate.strPlateDescr = QStringLiteral("DataMatrix 编码棋盘格，格距 %1 mm").arg(input.board.dCellPitchMm);
        plate.nImageWidth   = nWidth;
        plate.nImageHeight  = nHeight;
        plate.nPoseCount    = report.nUsedPoses;
        QString strErr;
        // 20260929 ZJH 测量面抬高先算、先校验，再碰 pOut（同 solvePlate）。编码板的 z 轴朝向由码的印法决定，
        // liftPlanePose 按位姿自己判「哪边朝镜头」，这里不必知道
        const double dLiftMm = input.dPartHeightMm - input.dPlateThicknessMm;  // 被测面比板面高多少（朝镜头为正）
        QVector<double> vecMeasPose = plate.vecPose;                           // 生产用的世界平面；不抬高时就是板面
        if (!CalibSolver::liftPlanePose(plate.vecPose, dLiftMm, strTypeBack, &vecMeasPose, &strErr)) {
            report.strError = strErr;
            return report;
        }
        CalibTable tblSurface;  // 板面那一层的标定，只用于回算残差（角点在板面上，只有那里有真值）
        // 20260929 ZJH 板面这一层都装不进 = 解出来的参数本身不对，按发散报（同 solvePlate）
        if (!tblSurface.setPlate(plate, &strErr)) { report.strError = unusableResultError(report.dHalconErrorPx, strErr); return report; }

        // ---- 5) 残差与质量评估，与圆点板那条路**同一套** ----
        CalibResidual res;
        double dSumSqMm = 0.0, dSumSqPx = 0.0;
        for (const CalibBoardCorner& c : report.vecBoardDetections[input.nRefPoseIndex].vecCorners) {
            const double dTrueXMm = c.dXMm - input.dOriginDxMm;
            const double dTrueYMm = c.dYMm - input.dOriginDyMm;
            double dX = 0.0, dY = 0.0, dRow = 0.0, dCol = 0.0;
            // 20260929 ZJH 走板面那一层（tblSurface），理由同 solvePlate
            if (!tblSurface.pixelToWorldMm(c.dRow, c.dCol, &dX, &dY)) continue;
            if (!tblSurface.worldMmToPixel(dTrueXMm, dTrueYMm, &dRow, &dCol)) continue;
            const double dErrMm = std::hypot(dX - dTrueXMm, dY - dTrueYMm);
            const double dErrPx = std::hypot(dRow - c.dRow, dCol - c.dCol);
            dSumSqMm += dErrMm * dErrMm;
            dSumSqPx += dErrPx * dErrPx;
            res.dMaxMm = std::max(res.dMaxMm, dErrMm);
            res.dMaxPx = std::max(res.dMaxPx, dErrPx);
            ++res.nCount;
        }
        if (res.nCount > 0) {
            res.dRmsMm = std::sqrt(dSumSqMm / res.nCount);
            res.dRmsPx = std::sqrt(dSumSqPx / res.nCount);
        }
        // 20260929 ZJH 残差算完才写 pOut，写入测量面那一层；setPlate 会清残差与备注，所以两者都在它之后补
        plate.vecPose = vecMeasPose;
        if (!pOut->setPlate(plate, &strErr)) { report.strError = strErr; return report; }
        pOut->setResidual(res);
        report.residual = res;
        // 20260929 ZJH 编码板只带板型（张数按六边形板提示）；不给原图——观测是 set_calib_data_observ_points
        // 写进去的，没有标志点轮廓可量
        CalibQualityOptions qopt;
        qopt.eBoard = CalibBoardKind::CodedChecker;
        report.quality = calibAssessQuality(calibData, strTypeBack, nWidth, nHeight, vecUsed,
                                            report.dHalconErrorPx, qopt);
        pOut->setNote(QStringLiteral("编码棋盘格标定：%1，%2 张姿态，格距 %3 mm，"
                                     "HALCON 重投影 %4 px，参考姿态回算 RMS %5 px / %6 mm")
                          .arg(strTypeBack).arg(report.nUsedPoses).arg(input.board.dCellPitchMm)
                          .arg(report.dHalconErrorPx, 0, 'g', 4)
                          .arg(res.dRmsPx, 0, 'g', 4).arg(res.dRmsMm, 0, 'g', 4)
                      + measurePlaneNote(input.dPlateThicknessMm, input.dPartHeightMm));
        report.bOk = true;
        return report;
    } catch (HException& e) {
        // 20260929 ZJH 同上，错误码走中文对照
        report.strError = QCoreApplication::translate("CalibSolver", "编码棋盘格标定失败：%1")
                              .arg(describeHalconError(static_cast<int>(e.ErrorCode()), QString::fromUtf8(e.ErrorMessage().Text())));
        return report;
    }
}

}   // namespace quartz::vision
