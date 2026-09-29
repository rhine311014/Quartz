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
    // 20260929 ZJH 采图门槛：编码板带回板型、张数按六边形板提示，逐图不量（观测是
    // set_calib_data_observ_points 写的，没有标志点轮廓；量了也会抛，不能让它拖垮整份报告）
    CHECK(rep.quality.bValid);
    CHECK(rep.quality.eBoard == CalibBoardKind::CodedChecker);
    CHECK(rep.quality.nRecommendedPoses == 6);
    CHECK(rep.quality.vecImages.isEmpty());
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

// ============================================================================
// ④ 20260929 ZJH 讲义精读优化 P1 段 1（TDD）：物方远心型号下编码板标定整条链不许挂在「初始位姿」上
// ============================================================================
// vector_to_pose 的方法按相机族分两套（26.05 文档的方法表）：透视用 'planar_analytic' 等，远心用 'telecentric_planar' 等。
// 此前 solveCodedBoard 给每张图算初始位姿时写死 'planar_analytic'——物方远心的 6 个型号（telecentric_* /
// tilt_object_side_telecentric_* / tilt_bilateral_telecentric_*）一律抛 1307「Wrong value of control parameter 7」，
// 整个标定被 catch 判失败。「area_scan_telecentric_division」排在向导下拉框第 3 位，选它就标不出来。
// 本用例钉「不再死在 1307 上」，普通远心还要整条链解通：合成图是透视扭出来的（见文件头），
// 远心模型拟它未必好——精度不在这里判
TEST_CASE("编码板标定 ④: 物方远心型号的初始位姿不再报 1307") {
    const HImage hoSrc = loadBoard();
    QVector<HImage> vec;
    vec.push_back(hoSrc);
    vec.push_back(warpPose(hoSrc, 0.06, 0.00, 0.00));
    vec.push_back(warpPose(hoSrc, 0.00, 0.06, 0.00));
    vec.push_back(warpPose(hoSrc, 0.04, 0.00, 0.03));
    for (const char* szType : {"area_scan_telecentric_division", "area_scan_tilt_object_side_telecentric_division"}) {
        CalibCodedBoardInput in = makeInput(vec);
        in.setup.strCameraType = QString::fromLatin1(szType);
        in.setup.dMagnification = 0.3;           // 1 mm 格子拍到约 52 px、像元 3.45 µm ⇒ 放大倍率约 0.18；给个同量级的起始值
        CalibTable calib;
        const CalibSolveReport rep = CalibSolver::solveCodedBoard(in, &calib);
        INFO(std::string(szType), "：bOk=", rep.bOk, " 错误=", rep.strError.toStdString());
        // 修复前：strError 里是「HALCON error #1307: Wrong value of control parameter 7」（VectorToPose 的 Method）
        CHECK_FALSE(rep.strError.contains(QStringLiteral("1307")));
        CHECK_FALSE(rep.strError.contains(QStringLiteral("control parameter 7")));
        // 20260929 ZJH 普通物方远心要**整条链解通**、型号原样写回标定表。实测重投影 13.5 px、回算 RMS 9.2 px——
        // 合成图是透视形变扭出来的（见文件头），远心模型本就解释不了，所以只验链路不验精度。
        // 倾斜物方远心在这套自相矛盾的数据上发散（实测重投影 629 px），那是数据的事，不是 Method 的事，
        // 故对它只验「不再报 1307」。Method 分档本身的精确验证在 TestCalibSolver ①b（无噪声点，重投影 < 0.01 px）
        if (QLatin1String(szType) == QLatin1String("area_scan_telecentric_division")) {
            CHECK(rep.bOk);
            CHECK(calib.plate().strCameraType == QLatin1String(szType));
        } else {
            // 20260929 ZJH 段 4：倾斜那一型在这套数据上发散（重投影 629 px），报错要点明「发散」并带上重投影，
            // 不能再是原来那句看不出病因的「整幅图上只有 0 个点映射成功」
            CHECK_FALSE(rep.bOk);
            CHECK(rep.strError.contains(QStringLiteral("多半是发散")));
            CHECK(rep.strError.contains(QStringLiteral("重投影")));
            CHECK_FALSE(calib.hasScale());  // 失败不留半套标定
        }
    }
}

// ============================================================================
// ⑤ 20260929 ZJH 讲义精读优化 P1 段 2：编码板那条路的测量面高度补偿
// ============================================================================
// 与 TestCalibSolver ⑤c 同一套判据，单独再钉一遍编码板，原因有二：
//   · 两条路各有一段「残差 + 写表」代码，接线错了互不牵连；
//   · 编码板的 x/y 方向由板上印的码决定，**z 轴可能朝相机**（HALCON 自家板一律朝板里）。
//     liftPlanePose 按位姿自己判朝向，这里用真标定验它在另一种约定下也朝镜头挪。
// 合成图不自洽不影响本条：比的是**同一套内参**下两个平行平面的量值之比，与标定准不准无关
TEST_CASE("编码板标定 ⑤: 板厚 / 工件高——残差不变、量出的长度按距离精确缩放") {
    const HImage hoSrc = loadBoard();
    QVector<HImage> vec;
    vec.push_back(hoSrc);
    vec.push_back(warpPose(hoSrc, 0.06, 0.00, 0.00));
    vec.push_back(warpPose(hoSrc, 0.00, 0.06, 0.00));
    vec.push_back(warpPose(hoSrc, 0.04, 0.00, 0.03));
    vec.push_back(warpPose(hoSrc, 0.00, 0.04, -0.03));

    CalibTable calib0;  // 板面那一层
    const CalibSolveReport rep0 = CalibSolver::solveCodedBoard(makeInput(vec), &calib0);
    REQUIRE_MESSAGE(rep0.bOk, rep0.strError.toStdString());

    CalibCodedBoardInput inLift = makeInput(vec);
    inLift.dPlateThicknessMm = 1.0;  // 板厚 1 mm
    inLift.dPartHeightMm = 4.0;      // 工件被测面高 4 mm ⇒ 比板面高 3 mm
    CalibTable calibLift;  // 测量面那一层
    const CalibSolveReport repLift = CalibSolver::solveCodedBoard(inLift, &calibLift);
    REQUIRE_MESSAGE(repLift.bOk, repLift.strError.toStdString());

    // 20260929 ZJH 残差都在板面上回算，必须一样
    CHECK(repLift.residual.nCount == rep0.residual.nCount);
    CHECK(repLift.residual.dRmsMm == doctest::Approx(rep0.residual.dRmsMm));
    CHECK(repLift.residual.dRmsPx == doctest::Approx(rep0.residual.dRmsPx));

    // 20260929 ZJH 两层平面各自到投影中心的有向距离：板 z 轴在相机系下的方向 · 板原点
    auto signedDistM = [](const QVector<double>& vecPose, double* pdNz) {
        const HTuple htMat = HPose(calibVecToTuple(vecPose)).PoseToHomMat3d().ConvertToTuple();  // 3×4 行优先
        if (pdNz) *pdNz = htMat[10].D();  // 板 z 轴的相机系 z 分量：正 = 朝板里，负 = 朝相机
        return htMat[2].D() * htMat[3].D() + htMat[6].D() * htMat[7].D() + htMat[10].D() * htMat[11].D();
    };
    double dNz = 0.0;  // 编码板 z 轴朝向，留给 INFO 记一笔
    const double dDist0 = std::fabs(signedDistM(calib0.plate().vecPose, &dNz));  // 板面到投影中心（米）
    const double dDistLift = std::fabs(signedDistM(calibLift.plate().vecPose, nullptr));

    // 20260929 ZJH 同一对像素量出的长度按距离之比缩放（视线过投影中心、两平面平行 ⇒ 位似）
    const double dCy = calib0.plate().nImageHeight * 0.5, dCx = calib0.plate().nImageWidth * 0.5;  // 图心
    double dX1 = 0.0, dY1 = 0.0, dX2 = 0.0, dY2 = 0.0;
    REQUIRE(calib0.pixelToWorldMm(dCy, dCx - 150.0, &dX1, &dY1));
    REQUIRE(calib0.pixelToWorldMm(dCy, dCx + 150.0, &dX2, &dY2));
    const double dLen0 = std::hypot(dX2 - dX1, dY2 - dY1);  // 板面上量（mm）
    REQUIRE(calibLift.pixelToWorldMm(dCy, dCx - 150.0, &dX1, &dY1));
    REQUIRE(calibLift.pixelToWorldMm(dCy, dCx + 150.0, &dX2, &dY2));
    const double dLenLift = std::hypot(dX2 - dX1, dY2 - dY1);  // 被测面上量（mm）
    INFO("编码板 z 轴相机系分量 ", dNz, "（负 = 朝相机）；板面距投影中心 ", dDist0 * 1000.0, " mm；",
         "板面量 ", dLen0, " mm，被测面量 ", dLenLift, " mm");
    CHECK(dDistLift == doctest::Approx(dDist0 - 0.003));  // 朝镜头近了 3 mm
    CHECK(dLenLift < dLen0);                                // 方向对
    CHECK(dLenLift / dLen0 == doctest::Approx((dDist0 - 0.003) / dDist0).epsilon(1e-6));  // 幅度对
    CHECK(calibLift.note().contains(QStringLiteral("测量面比板面高 3 mm")));
}
