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

}   // namespace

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
        for (int i = 0; i < input.vecImages.size(); ++i) {
            try {
                calibData.FindCalibObject(input.vecImages[i], 0, 0, i, HTuple(), HTuple());
                ++report.nUsedPoses;
            } catch (HException&) {
                report.vecFailedImages.push_back(i);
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

        // 20260913 ZJH 位姿索引是**两元** [相机号, 姿态号]，不是一个数。传一个数不会报错，
        // 只会取到别的东西——这是 get_calib_data 最容易用错的一处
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
        if (!pOut->setPlate(plate, &strErr)) { report.strError = strErr; return report; }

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
            if (!pOut->pixelToWorldMm(dObsRow, dObsCol, &dX, &dY)) continue;
            if (!pOut->worldMmToPixel(dTrueXMm, dTrueYMm, &dRow, &dCol)) continue;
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
        pOut->setResidual(res);
        report.residual = res;

        pOut->setNote(QStringLiteral("标定板标定：%1，%2 张姿态，板 %3，HALCON 重投影 %4 px，"
                                     "参考姿态回算 RMS %5 px / %6 mm")
                          .arg(strTypeBack)
                          .arg(report.nUsedPoses)
                          .arg(plate.strPlateDescr)
                          .arg(report.dHalconErrorPx, 0, 'g', 4)
                          .arg(res.dRmsPx, 0, 'g', 4)
                          .arg(res.dRmsMm, 0, 'g', 4));
        // 20260913 ZJH M5-T2 Q1：顺手取质量评估。**只能在这里取**——内参的标准差与逐姿态观测
        // 只存在于这个标定句柄里，落进 calib.json 的只有最终参数，出了这个作用域就再也算不出来了
        QVector<int> vecUsed;
        vecUsed.reserve(input.vecImages.size());
        for (int i = 0; i < input.vecImages.size(); ++i) {
            if (!report.vecFailedImages.contains(i)) vecUsed.push_back(i);
        }
        report.quality = calibAssessQuality(calibData, strTypeBack, nWidth, nHeight, vecUsed,
                                            report.dHalconErrorPx);

        report.bOk = true;
        return report;
    } catch (HException& e) {
        report.strError = QCoreApplication::translate("CalibSolver", "标定失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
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
    const int nTotal = input.vecImages.size();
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
        for (int i = nTrainPoses; i < nTotal; ++i) {
            try {
                testData.FindCalibObject(input.vecImages[i], 0, 0, i, HTuple(), HTuple());
                vecTestPoses.push_back(i);
            } catch (HException&) { /* 这一张没检出就跳过，不让一张坏图废掉整个校验 */ }
        }
        if (vecTestPoses.isEmpty()) {
            out.strError = QCoreApplication::translate("CalibSolver", "留出集里一张也没找到标定板");
            return out;
        }
        out.nTestPoses = vecTestPoses.size();

        // 板上标记点的真值（板坐标系，单位米）
        const QVector<double> vecObjX =
            calibTupleToVec(testData.GetCalibData(HString("calib_obj"), HTuple(0), HTuple("x")));
        const QVector<double> vecObjY =
            calibTupleToVec(testData.GetCalibData(HString("calib_obj"), HTuple(0), HTuple("y")));
        if (vecObjX.isEmpty() || vecObjY.size() != vecObjX.size()) {
            out.strError = QCoreApplication::translate("CalibSolver", "取不到标定板的标记点真值");
            return out;
        }

        double dSumSqPx = 0.0, dSumSqMm = 0.0;
        for (int nIdx : vecTestPoses) {
            HTuple htRow, htCol, htIndex, htPose;
            testData.GetCalibDataObservPoints(0, 0, nIdx, &htRow, &htCol, &htIndex, &htPose);
            const QVector<double> vecRow = calibTupleToVec(htRow);
            const QVector<double> vecCol = calibTupleToVec(htCol);
            const QVector<double> vecIdx = calibTupleToVec(htIndex);
            const int nObs = std::min(vecRow.size(), vecCol.size());
            if (nObs < 4) continue;   // planar_analytic 至少要 4 个点对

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
            if (htX.Length() < 4) continue;

            // 20260913 ZJH 内参固定、只解这一张的位姿。planar_analytic 是「点共面」该用的那一档；
            // 生产时也正是这个处境——相机内参是标好的，工件位姿每件都不一样、必须现场解
            double dQuality = 0.0;
            const HPose hoPose = hoCamPar.VectorToPose(htX, htY, htZ, htObsRow, htObsCol,
                                                       HString("planar_analytic"), HString("error"), &dQuality);

            // 20260913 ZJH 误差走**生产同一条代码路径**：训练出的内参 + 这一张现解的位姿组一个 CalibTable，
            // 再用它的 pixelToWorldMm / worldMmToPixel。另写一套「测试专用」的算法，
            // 测的就不是要交付的那个东西了
            CalibPlateData pd = trained.plate();
            pd.vecPose = calibTupleToVec(hoPose.ConvertToTuple());
            CalibTable poseCalib;
            QString strErr;
            if (!poseCalib.setPlate(pd, &strErr)) continue;

            for (int k = 0; k < vecTrueXm.size(); ++k) {
                const double dTrueXMm = vecTrueXm[k] / kMeterPerMm;
                const double dTrueYMm = vecTrueYm[k] / kMeterPerMm;
                const double dObsRow = htObsRow[k].D(), dObsCol = htObsCol[k].D();
                double dX = 0.0, dY = 0.0, dRow = 0.0, dCol = 0.0;
                if (!poseCalib.pixelToWorldMm(dObsRow, dObsCol, &dX, &dY)) continue;
                if (!poseCalib.worldMmToPixel(dTrueXMm, dTrueYMm, &dRow, &dCol)) continue;
                const double dErrMm = std::hypot(dX - dTrueXMm, dY - dTrueYMm);
                const double dErrPx = std::hypot(dRow - dObsRow, dCol - dObsCol);
                dSumSqMm += dErrMm * dErrMm;
                dSumSqPx += dErrPx * dErrPx;
                out.dHoldoutMaxMm = std::max(out.dHoldoutMaxMm, dErrMm);
                out.dHoldoutMaxPx = std::max(out.dHoldoutMaxPx, dErrPx);
                ++out.nTestPoints;
            }
        }
        if (out.nTestPoints < 1) {
            out.strError = QCoreApplication::translate("CalibSolver", "留出集上一个点也没能换算，给不出精度");
            return out;
        }
        out.dHoldoutRmsMm = std::sqrt(dSumSqMm / out.nTestPoints);
        out.dHoldoutRmsPx = std::sqrt(dSumSqPx / out.nTestPoints);
        out.bOk = true;
        return out;
    } catch (HException& e) {
        out.strError = QCoreApplication::translate("CalibSolver", "留出法校验失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return out;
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
            if (!det.bOk || det.vecCorners.size() < 4) report.vecFailedImages.push_back(i);
            report.vecBoardDetections.push_back(det);
        }
        QVector<int> vecUsed;
        for (int i = 0; i < input.vecImages.size(); ++i) {
            if (!report.vecFailedImages.contains(i)) vecUsed.push_back(i);
        }
        report.nUsedPoses = vecUsed.size();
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
                mapCellToIdx.insert(nKey, vecObjX.size());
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
            double dQuality = 0.0;
            const HPose hoPose = hoStartCam.VectorToPose(htX, htY, htZ, htRow, htCol,
                                                         HString("planar_analytic"), HString("error"), &dQuality);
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
        if (!pOut->setPlate(plate, &strErr)) { report.strError = strErr; return report; }

        // ---- 5) 残差与质量评估，与圆点板那条路**同一套** ----
        CalibResidual res;
        double dSumSqMm = 0.0, dSumSqPx = 0.0;
        for (const CalibBoardCorner& c : report.vecBoardDetections[input.nRefPoseIndex].vecCorners) {
            const double dTrueXMm = c.dXMm - input.dOriginDxMm;
            const double dTrueYMm = c.dYMm - input.dOriginDyMm;
            double dX = 0.0, dY = 0.0, dRow = 0.0, dCol = 0.0;
            if (!pOut->pixelToWorldMm(c.dRow, c.dCol, &dX, &dY)) continue;
            if (!pOut->worldMmToPixel(dTrueXMm, dTrueYMm, &dRow, &dCol)) continue;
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
        pOut->setResidual(res);
        report.residual = res;
        report.quality = calibAssessQuality(calibData, strTypeBack, nWidth, nHeight, vecUsed,
                                            report.dHalconErrorPx);
        pOut->setNote(QStringLiteral("编码棋盘格标定：%1，%2 张姿态，格距 %3 mm，"
                                     "HALCON 重投影 %4 px，参考姿态回算 RMS %5 px / %6 mm")
                          .arg(strTypeBack).arg(report.nUsedPoses).arg(input.board.dCellPitchMm)
                          .arg(report.dHalconErrorPx, 0, 'g', 4)
                          .arg(res.dRmsPx, 0, 'g', 4).arg(res.dRmsMm, 0, 'g', 4));
        report.bOk = true;
        return report;
    } catch (HException& e) {
        report.strError = QCoreApplication::translate("CalibSolver", "编码棋盘格标定失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return report;
    }
}

}   // namespace quartz::vision
