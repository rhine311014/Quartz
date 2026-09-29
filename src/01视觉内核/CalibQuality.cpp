#include "CalibQuality.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

using namespace HalconCpp;

namespace quartz::vision {
namespace {

const double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kPi = 3.14159265358979323846;
constexpr double kRadToDeg = 180.0 / kPi;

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
constexpr double kReprojBadPx    = 0.50;
// 20260913 ZJH 覆盖度：观测点凸包占图面积不足三成，等于画面大部分区域没有任何观测，
// 那里的畸变是**外插**出来的，不是标出来的
constexpr double kHullUsable = 0.30;
// 20260913 ZJH 姿态多样性：全部姿态的倾角落在 10° 以内，焦距与工作距离在数学上就分不开。
// 这是标定最经典的坑，且症状不是报错而是焦距的 σ 大得离谱
constexpr double kTiltSpreadUsableDeg = 10.0;
// 20260913 ZJH 焦距（或放大倍率）的相对不确定度上界。它直接乘进每一个读数里，
// 1% 就意味着 100 µm 的尺寸有 1 µm 的系统性不确定
constexpr double kFocusRelUsable = 0.01;
constexpr int    kPoseCountUsable = 6;

// 20260913 ZJH 一个姿态的板法向与光轴的夹角（度）。
// 位姿给的是「板坐标系在相机坐标系下」的变换，板平面的法向就是板系的 +Z；
// 变换到相机系要**只取旋转**，所以拿原点与 (0,0,1) 两个点各变换一次再相减——直接变换方向向量会把平移也带进去
bool tiltAngleDeg(const HPose& hoPose, double* pDeg) {
    try {
        const HHomMat3D hoMat = hoPose.PoseToHomMat3d();
        double dY0 = 0.0, dZ0 = 0.0, dY1 = 0.0, dZ1 = 0.0;
        const double dX0 = hoMat.AffineTransPoint3d(0.0, 0.0, 0.0, &dY0, &dZ0);
        const double dX1 = hoMat.AffineTransPoint3d(0.0, 0.0, 1.0, &dY1, &dZ1);
        const double dNx = dX1 - dX0, dNy = dY1 - dY0, dNz = dZ1 - dZ0;
        const double dLen = std::sqrt(dNx * dNx + dNy * dNy + dNz * dNz);
        if (!(dLen > 1e-12)) return false;
        // 20260913 ZJH 取 |nz|：板正面朝向相机还是背面朝向，倾斜程度是一样的，不该因为法向翻了个面就报 180°
        const double dCos = std::min(1.0, std::fabs(dNz) / dLen);
        *pDeg = std::acos(dCos) * kRadToDeg;
        return true;
    } catch (HException&) {
        return false;
    }
}

}   // namespace

QString calibSlotName(CamParSlot slot) {
    switch (slot) {
        case CamParSlot::Focus:          return QCoreApplication::translate("CalibQuality", "焦距");
        case CamParSlot::Magnification:  return QCoreApplication::translate("CalibQuality", "放大倍率");
        case CamParSlot::Kappa:          return QCoreApplication::translate("CalibQuality", "畸变系数 κ");
        case CamParSlot::K1:             return QCoreApplication::translate("CalibQuality", "径向畸变 K1");
        case CamParSlot::K2:             return QCoreApplication::translate("CalibQuality", "径向畸变 K2");
        case CamParSlot::K3:             return QCoreApplication::translate("CalibQuality", "径向畸变 K3");
        case CamParSlot::P1:             return QCoreApplication::translate("CalibQuality", "切向畸变 P1");
        case CamParSlot::P2:             return QCoreApplication::translate("CalibQuality", "切向畸变 P2");
        case CamParSlot::ImagePlaneDist: return QCoreApplication::translate("CalibQuality", "像面距");
        case CamParSlot::Tilt:           return QCoreApplication::translate("CalibQuality", "像面倾角");
        case CamParSlot::Rot:            return QCoreApplication::translate("CalibQuality", "像面旋转角");
        case CamParSlot::Sx:             return QCoreApplication::translate("CalibQuality", "像元宽 Sx");
        case CamParSlot::Sy:             return QCoreApplication::translate("CalibQuality", "像元高 Sy");
        case CamParSlot::Cx:             return QCoreApplication::translate("CalibQuality", "主点列 Cx");
        case CamParSlot::Cy:             return QCoreApplication::translate("CalibQuality", "主点行 Cy");
        case CamParSlot::ImageWidth:     return QCoreApplication::translate("CalibQuality", "图宽");
        case CamParSlot::ImageHeight:    return QCoreApplication::translate("CalibQuality", "图高");
    }
    return QCoreApplication::translate("CalibQuality", "未知参数");
}

CalibQualityReport calibAssessQuality(const HCalibData& calibData, const QString& strCameraType,
                                      int nImageWidth, int nImageHeight,
                                      const QVector<int>& vecPoseIndices, double dReprojectionPx) {
    CalibQualityReport rep;
    rep.dReprojectionPx = dReprojectionPx;
    const QVector<CamParSlot>& vecSlots = calibCamParSlots(strCameraType);
    if (vecSlots.isEmpty()) {
        rep.strError = QCoreApplication::translate("CalibQuality", "未知镜头型号：%1").arg(strCameraType);
        return rep;
    }
    if (nImageWidth <= 0 || nImageHeight <= 0) {
        rep.strError = QCoreApplication::translate("CalibQuality", "图像尺寸非法 %1×%2").arg(nImageWidth).arg(nImageHeight);
        return rep;
    }
    if (vecPoseIndices.isEmpty()) {
        rep.strError = QCoreApplication::translate("CalibQuality", "没有可评估的姿态");
        return rep;
    }

    try {
        // ---- ① 参数不确定度 ----
        const HTuple htParams = calibData.GetCalibData(HString("camera"), HTuple(0), HTuple("params"));
        const HTuple htDev = calibData.GetCalibData(HString("camera"), HTuple(0), HTuple("params_deviations"));
        QString strTypeBack;
        QVector<double> vecValues;
        if (!calibSplitCamParTuple(htParams, &strTypeBack, &vecValues)) {
            rep.strError = QCoreApplication::translate("CalibQuality", "内参格式不认识（长度 %1）").arg(htParams.Length());
            return rep;
        }
        const QVector<double> vecSigma = calibTupleToVec(htDev);
        // 20260913 ZJH **实测得到、文档没写的一条**：params_deviations 比 params 短 2 项——
        // HALCON 不给末尾的 ImageWidth / ImageHeight 出标准差（它们是常量，不是被估计出来的）。
        // 实测除式 8 个参数给 6 个 σ、多项式 12 个给 10 个，正好差末尾那两项；
        // 而所有 14 种型号的槽位表都以 ImageWidth, ImageHeight 收尾，所以按**前缀对齐**是安全的。
        // 这里把「短 2 项」与「等长」两种都接受、其余长度一律报错：长度对不上时**绝不按短的那个截断**——
        // 截断会让后面每个 σ 都配错参数名，报告看着完整、每一行都是错的
        const int nSlots = vecSlots.size();
        const bool bTrimmed = (vecSigma.size() == nSlots - 2);
        const bool bFull = (vecSigma.size() == nSlots);
        if (vecValues.size() != nSlots || (!bTrimmed && !bFull)) {
            rep.strError = QCoreApplication::translate("CalibQuality", "型号 %1 应有 %2 个内参，实得数值 %3 个、标准差 %4 个"
                                          "（标准差应为 %2 或 %5 个）")
                               .arg(strCameraType).arg(nSlots)
                               .arg(vecValues.size()).arg(vecSigma.size()).arg(nSlots - 2);
            return rep;
        }
        for (int i = 0; i < nSlots; ++i) {
            CalibParamUncertainty u;
            u.slot = vecSlots[i];
            u.strName = calibSlotName(u.slot);
            u.dValue = vecValues[i];
            // 20260913 ZJH 越过 σ 表末尾的槽位（图宽图高）取 0：它们本来就不是估计量
            u.dSigma = (i < vecSigma.size()) ? vecSigma[i] : 0.0;
            // 20260913 ZJH σ 为 0 = 这个参数没参与优化（文档里标 * 的固定项 Sy，以及图宽图高这种常量）
            u.bEstimated = (u.dSigma > 0.0);
            u.dRelative = (std::fabs(u.dValue) > kRelativeDenomEps && u.bEstimated)
                              ? u.dSigma / std::fabs(u.dValue) : kNaN;
            rep.vecUncertainty.push_back(u);
        }

        // ---- ② 覆盖度与姿态多样性 ----
        HTuple htAllRow, htAllCol;
        double dTiltMin = 1e9, dTiltMax = -1e9;
        int nTiltCount = 0;
        const double dCornerH = nImageHeight * kCornerBoxRatio;
        const double dCornerW = nImageWidth * kCornerBoxRatio;
        bool arrCorner[4] = {false, false, false, false};   // 左上、右上、左下、右下
        for (int nIdx : vecPoseIndices) {
            HTuple htRow, htCol, htIndex, htPose;
            calibData.GetCalibDataObservPoints(0, 0, nIdx, &htRow, &htCol, &htIndex, &htPose);
            const QVector<double> vecRow = calibTupleToVec(htRow);
            const QVector<double> vecCol = calibTupleToVec(htCol);
            const int nCount = std::min(vecRow.size(), vecCol.size());
            for (int k = 0; k < nCount; ++k) {
                const double dR = vecRow[k], dC = vecCol[k];
                htAllRow.Append(HTuple(static_cast<Hlong>(std::lround(dR))));
                htAllCol.Append(HTuple(static_cast<Hlong>(std::lround(dC))));
                const bool bTop = dR < dCornerH, bBottom = dR > nImageHeight - dCornerH;
                const bool bLeft = dC < dCornerW, bRight = dC > nImageWidth - dCornerW;
                if (bTop && bLeft) arrCorner[0] = true;
                if (bTop && bRight) arrCorner[1] = true;
                if (bBottom && bLeft) arrCorner[2] = true;
                if (bBottom && bRight) arrCorner[3] = true;
            }
            rep.coverage.nTotalPoints += nCount;
            // 20260913 ZJH 倾角用观测自带的位姿（find_calib_object 给的那个）而不是标定后精化的位姿：
            // 这里要的只是「姿态摆得散不散」，两者差别远小于这个判据的分辨率，而这一路只要一次调用
            double dDeg = 0.0;
            if (tiltAngleDeg(HPose(htPose), &dDeg)) {
                dTiltMin = std::min(dTiltMin, dDeg);
                dTiltMax = std::max(dTiltMax, dDeg);
                ++nTiltCount;
            }
        }
        rep.coverage.nPoseCount = vecPoseIndices.size();
        for (bool b : arrCorner) {
            if (b) ++rep.coverage.nCornerQuadrantsHit;
        }
        if (nTiltCount > 0) {
            rep.coverage.dTiltMinDeg = dTiltMin;
            rep.coverage.dTiltMaxDeg = dTiltMax;
            rep.coverage.dTiltSpreadDeg = dTiltMax - dTiltMin;
        }
        if (htAllRow.Length() >= 3) {
            // 20260913 ZJH 凸包而不是外接矩形：外接矩形会把「只沿对角线摆了几张」判成满覆盖，
            // 而那条对角线两侧的大片区域其实一个观测都没有
            HRegion hoPts;
            hoPts.GenRegionPoints(htAllRow, htAllCol);
            const HRegion hoHull = hoPts.ShapeTrans(HString("convex"));
            const double dArea = static_cast<double>(hoHull.Area()[0].D());
            rep.coverage.dHullRatio = dArea / (static_cast<double>(nImageWidth) * nImageHeight);
        }

        // ---- ③ 结论与建议 ----
        // 20260913 ZJH 建议按「最该先做的排前面」给，不是按检查顺序给：现场只会照着第一条动手
        double dFocusRel = kNaN;
        for (const CalibParamUncertainty& u : rep.vecUncertainty) {
            if (u.slot == CamParSlot::Focus || u.slot == CamParSlot::Magnification) { dFocusRel = u.dRelative; break; }
        }
        if (rep.dReprojectionPx > kReprojBadPx) {
            rep.lstAdvice << QCoreApplication::translate("CalibQuality", "重投影误差 %1 px 远超经验值 0.1 px：先确认板描述文件与手上这块板"
                                            "确实是同一规格，再看图是否清晰、有无反光")
                                 .arg(rep.dReprojectionPx, 0, 'g', 3);
        }
        if (rep.coverage.dTiltSpreadDeg < kTiltSpreadUsableDeg) {
            rep.lstAdvice << QCoreApplication::translate("CalibQuality", "所有姿态的倾角都挤在 %1° 以内：把板明显斜过来（前后左右各倾 20–30°）"
                                            "再补拍几张，否则焦距与工作距离在数学上分不开")
                                 .arg(rep.coverage.dTiltSpreadDeg, 0, 'g', 3);
        }
        if (rep.coverage.dHullRatio < kHullUsable || rep.coverage.nCornerQuadrantsHit < 3) {
            rep.lstAdvice << QCoreApplication::translate("CalibQuality", "观测只盖住画面的 %1%%、四个角覆盖到 %2 个：把板挪到画面四角与边缘"
                                            "各拍一张，边缘的畸变现在是外插出来的，没有观测支撑")
                                 .arg(rep.coverage.dHullRatio * 100.0, 0, 'f', 1)
                                 .arg(rep.coverage.nCornerQuadrantsHit);
        }
        if (std::isfinite(dFocusRel) && dFocusRel > kFocusRelUsable) {
            rep.lstAdvice << QCoreApplication::translate("CalibQuality", "焦距/放大倍率的相对不确定度 %1%%：它直接乘进每一个读数，"
                                            "增加姿态数与倾角差异是唯一有效的办法")
                                 .arg(dFocusRel * 100.0, 0, 'f', 2);
        }
        if (rep.coverage.nPoseCount < kPoseCountUsable) {
            rep.lstAdvice << QCoreApplication::translate("CalibQuality", "只有 %1 个姿态：建议拍到 10–15 张")
                                 .arg(rep.coverage.nPoseCount);
        }

        rep.bUsable = rep.dReprojectionPx <= kReprojUsablePx
                      && rep.coverage.dHullRatio >= kHullUsable
                      && rep.coverage.nCornerQuadrantsHit >= 3
                      && rep.coverage.dTiltSpreadDeg >= kTiltSpreadUsableDeg
                      && rep.coverage.nPoseCount >= kPoseCountUsable
                      && (!std::isfinite(dFocusRel) || dFocusRel <= kFocusRelUsable);
        // 20260913 ZJH 结论里**必须带上重投影误差这个数**：现场会把它抄进验收单，
        // 只给「可用/不可用」没法留档
        rep.strVerdict = rep.bUsable
            ? QCoreApplication::translate("CalibQuality", "标定可用：重投影 %1 px，%2 个姿态，覆盖 %3%%，倾角跨度 %4°")
                  .arg(rep.dReprojectionPx, 0, 'g', 3).arg(rep.coverage.nPoseCount)
                  .arg(rep.coverage.dHullRatio * 100.0, 0, 'f', 1)
                  .arg(rep.coverage.dTiltSpreadDeg, 0, 'g', 3)
            : QCoreApplication::translate("CalibQuality", "标定不达标：重投影 %1 px，%2 个姿态，覆盖 %3%%，倾角跨度 %4°；见下方 %5 条建议")
                  .arg(rep.dReprojectionPx, 0, 'g', 3).arg(rep.coverage.nPoseCount)
                  .arg(rep.coverage.dHullRatio * 100.0, 0, 'f', 1)
                  .arg(rep.coverage.dTiltSpreadDeg, 0, 'g', 3)
                  .arg(rep.lstAdvice.size());
        rep.bValid = true;
        return rep;
    } catch (HException& e) {
        rep.strError = QCoreApplication::translate("CalibQuality", "质量评估失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return rep;
    }
}

}   // namespace quartz::vision
