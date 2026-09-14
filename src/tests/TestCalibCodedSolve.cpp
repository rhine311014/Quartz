// 20260913 ZJH M5-T2 Q5：编码棋盘格 → HALCON 自定义标定物 → 标定，整条链打通的用例。
//
// 这一份要证明的是「检测器找出来的点对，真的能变成一份能用的标定」。链上有三处只要接错
// 就会静默出错、而且事后极难查：
//   ① **全局点表与逐图观测的下标要对上**。HALCON 的自定义标定物是一份全局 3D 点表，
//      每张图的观测靠 Index 引到它上面。各张图看到的格子不一样（板拍不全是常态），
//      下标错位不会报错，只会解出一套荒唐的内参。
//   ② **每张观测必须自带初始位姿**。HALCON 只做优化不做全局搜索，初值给错就收敛到别处。
//   ③ **一张图解不出内参**。焦距与工作距离在数学上分不开——必须明确拒绝，
//      而不是解出一个看着像样的结果。
//
// 只有一张真板实拍图，所以多姿态靠**投影变换**合成。合成图上的码仍是真码、仍要被真解出来，
// 角点也仍由 points_sojka 真找——检测这一环没有作弊。
//
// **但这套合成图证明不了精度，这一点必须说在前面。** 原图本身已经带着镜头畸变，
// 投影变换把畸变也一起扭了，于是五张图之间**不存在一个自洽的相机模型**——
// HALCON 拿一个畸变模型去拟五份互相矛盾的数据，实测重投影 7.86 px（正常应当在 0.1 px 量级）。
// 所以本用例只验**链路与结构**（下标对不对、位姿初值给没给、失败路径清不清楚），
// 精度那一项要等现场给 3 张以上**真实不同姿态**的板图才验得了。
// 这一条写在这里，免得后人把「用例是绿的」读成「标定是准的」。
#include <doctest/doctest.h>
#include "CalibSolver.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QString>
#include <cmath>

using namespace quartz::vision;
using namespace HalconCpp;

namespace {

QString boardImagePath() {
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 6; ++i) {
        const QString strTry = dir.absoluteFilePath(QStringLiteral("tests_data/calib/coded_board_01.png"));
        if (QFileInfo::exists(strTry)) return strTry;
        if (!dir.cdUp()) break;
    }
    return QString();
}

HImage loadBoard() {
    const QString strPath = boardImagePath();
    REQUIRE_MESSAGE(!strPath.isEmpty(), "找不到 tests_data/calib/coded_board_01.png");
    HImage hoImage;
    hoImage.ReadImage(strPath.toUtf8().constData());
    return hoImage;
}

// 20260913 ZJH 用四对角点定一个投影变换，把原图扭成「从另一个位姿看」的样子。
// dTilt 控制倾斜程度：把上边缘往里收、下边缘往外放，就是板绕水平轴转了一下的效果
HImage warpPose(const HImage& hoSrc, double dTiltTop, double dTiltBottom, double dShear) {
    Hlong nW = 0, nH = 0;
    hoSrc.GetImageSize(&nW, &nH);
    const double dW = static_cast<double>(nW), dH = static_cast<double>(nH);
    HTuple htPr, htPc, htQr, htQc, htOne;
    const double arrSrcR[4] = {0.0, 0.0, dH - 1, dH - 1};
    const double arrSrcC[4] = {0.0, dW - 1, dW - 1, 0.0};
    const double arrDstR[4] = {0.0, 0.0, dH - 1, dH - 1};
    const double arrDstC[4] = {dW * dTiltTop, dW * (1.0 - dTiltTop) - 1,
                               dW * (1.0 - dTiltBottom) - 1 + dW * dShear, dW * dTiltBottom + dW * dShear};
    for (int i = 0; i < 4; ++i) {
        htPr.Append(HTuple(arrSrcR[i])); htPc.Append(HTuple(arrSrcC[i]));
        htQr.Append(HTuple(arrDstR[i])); htQc.Append(HTuple(arrDstC[i]));
        htOne.Append(HTuple(1.0));
    }
    HHomMat2D hoMat;
    hoMat.HomVectorToProjHomMat2d(htPr, htPc, htOne, htQr, htQc, htOne, "normalized_dlt");
    return hoSrc.ProjectiveTransImage(hoMat, "bilinear", "false", "false");
}

CalibCodedBoardInput makeInput(const QVector<HImage>& vecImages) {
    CalibCodedBoardInput in;
    in.vecImages = vecImages;
    in.board.dCellPitchMm = 1.0;                 // 用户 09-13 确认这块板是 1 mm
    in.setup.strCameraType = QStringLiteral("area_scan_division");
    in.setup.dFocusMm = 25.0;                    // 1 mm 的格子拍到 52 px，是个放大的近摄镜头
    in.setup.dPixelSizeUm = 3.45;
    in.nRefPoseIndex = 0;
    return in;
}

}   // namespace

// ============================================================================
// ③ 一张图解不出内参
// ============================================================================
// 20260913 ZJH 这一条守的是产品决定：宁可明确拒绝，也不解出一个看着像样的结果。
// 单姿态下焦距与工作距离在数学上分不开——同一组观测既能解释成「镜头长、离得远」
// 也能解释成「镜头短、离得近」，优化器会给出其中随便一个，而现场无从分辨
TEST_CASE("编码板标定 ③: 一张图明确拒绝，并说清为什么") {
    QVector<HImage> vec;
    vec.push_back(loadBoard());
    CalibTable calib;
    const CalibSolveReport rep = CalibSolver::solveCodedBoard(makeInput(vec), &calib);
    CHECK_FALSE(rep.bOk);
    CHECK(rep.strError.contains(QStringLiteral("至少")));
    CHECK(rep.strError.contains(QStringLiteral("焦距")));
    CHECK_FALSE(calib.hasScale());               // 失败时不许留下半套标定
}

// ============================================================================
// ① ② 整条链打通
// ============================================================================
TEST_CASE("编码板标定 ①②: 多姿态合成图上整条链打通") {
    const HImage hoSrc = loadBoard();
    QVector<HImage> vec;
    vec.push_back(hoSrc);
    vec.push_back(warpPose(hoSrc, 0.06, 0.00, 0.00));
    vec.push_back(warpPose(hoSrc, 0.00, 0.06, 0.00));
    vec.push_back(warpPose(hoSrc, 0.04, 0.00, 0.03));
    vec.push_back(warpPose(hoSrc, 0.00, 0.04, -0.03));

    CalibTable calib;
    const CalibSolveReport rep = CalibSolver::solveCodedBoard(makeInput(vec), &calib);
    REQUIRE_MESSAGE(rep.bOk, rep.strError.toStdString());
    INFO("用了 ", rep.nUsedPoses, " 张姿态；HALCON 重投影 ", rep.dHalconErrorPx,
         " px；参考姿态回算 RMS ", rep.residual.dRmsPx, " px / ", rep.residual.dRmsMm, " mm");
    // 20260913 ZJH 刻意**不**对重投影误差设门槛：合成姿态下它没有意义（实测 7.86 px）。
    // 设一个宽松门槛只会让人以为这里在把关精度

    CHECK(rep.nUsedPoses >= 4);
    CHECK(rep.vecBoardDetections.size() == vec.size());
    // 逐图检测结果要如实带出来——现场排障最先看它
    for (int i = 0; i < rep.vecBoardDetections.size(); ++i) {
        if (rep.vecFailedImages.contains(i)) continue;
        CHECK(rep.vecBoardDetections[i].vecCodes.size() >= 2);
        CHECK(rep.vecBoardDetections[i].vecCorners.size() > 50);
    }

    CHECK(calib.mode() == CalibMode::Plate);
    CHECK(calib.nonlinear());
    CHECK(calib.plate().strCameraType == QStringLiteral("area_scan_division"));
    CHECK(calib.plate().strPlateDescr.contains(QStringLiteral("编码棋盘格")));
    REQUIRE(rep.residual.valid());

    // ------------------------------------------------------------------
    // 20260913 ZJH 量一段已知长度：板上相距 10 格的两个角点就是 10.000 mm，
    // 这个真值来自板的制造、不来自标定。
    //
    // **门槛刻意放到 1 mm（10%），而且这不是精度判据。** 理由见文件头：合成姿态下
    // 五张图不自洽，实测量出来 10.567 mm（偏 5.7%），那是测试构造的产物、不是算法的误差。
    // 它在这里的作用是钉住**下标没错位**——全局点表与逐图观测的 Index 一旦错位，
    // 解出的内参会荒唐到量出的数与 10 mm 差着数量级，而不是差 5.7%。
    //
    // 真正的精度判据（偏差 < 50 µm 那一档）要等现场给 3 张以上真实不同姿态的板图，
    // 那时把这里改成 CalibSolver::holdoutValidate 的留出误差才算数
    // ------------------------------------------------------------------
    const CalibBoardDetection& det = rep.vecBoardDetections[0];
    const CalibBoardCorner* pA = nullptr;
    const CalibBoardCorner* pB = nullptr;
    for (const CalibBoardCorner& c : det.vecCorners) {
        for (const CalibBoardCorner& d : det.vecCorners) {
            if (d.nCellY != c.nCellY || d.nCellX != c.nCellX + 10) continue;
            pA = &c; pB = &d; break;
        }
        if (pA) break;
    }
    const bool bFoundPair = (pA != nullptr && pB != nullptr);   // doctest 展不开 && 表达式，先落成一个 bool
    REQUIRE_MESSAGE(bFoundPair, "图上找不到一对相距 10 格的角点");
    const CalibLengthCheck chk = CalibSolver::verifyKnownLength(calib, pA->dRow, pA->dCol,
                                                               pB->dRow, pB->dCol, 10.0);
    REQUIRE_MESSAGE(chk.bOk, chk.strError.toStdString());
    INFO("量 10 格（10.000 mm）实测 ", chk.dMeasuredMm, " mm，偏差 ", chk.dDeviationMm * 1000.0, " µm");
    CHECK(std::fabs(chk.dDeviationMm) < 1.0);   // 见上：结构判据，不是精度判据
}
