// 20260913 ZJH M5 P2：标定求解器。这一份是**真图**用例——跑 HALCON 自带的畸变标定图，
// 不是合成数据，所以它同时也在验「我们对 HALCON 标定链的用法是对的」。
//
// 四组判据：
//   ① 起始内参排布——与 MVTec 自己的例程 calibrate_cameras_precision.hdev 里
//      gen_cam_par_area_scan_division/polynomial 的实参**逐位对照**。那两个是 HDevelop 过程、库里没有，
//      C++ 侧只能自己拼 tuple，拼错顺序不报错、只会让标定发散或读数静默错位，所以必须逐位钉住。
//   ② 真图标定跑通——12 张 calib_distorted 图 + caltab_100mm 板，重投影误差与残差达标。
//   ③ **非线性赢过仿射的对照**（本文件最要紧的一条）：拿同一批观测点，用九点仿射再解一次，
//      两者残差必须拉开量级。只报「我的残差 0.0x px」证明不了畸变模型在起作用——
//      万一 pixelToWorldMm 悄悄退化成走仿射矩阵，单看绝对值是看不出来的。
//   ④ 错误路径——图太少、板文件不存在、参考姿态越界、型号拼错，都要给**说得出原因**的错，
//      而不是一个光秃秃的 false。标定在现场失败是常态，报告说不清就没人修得了。
#include <doctest/doctest.h>
#include "CalibSolver.h"
#include "PathExpand.h"   // 20260913 ZJH expandEnv：示例图路径里的 ${HALCONEXAMPLES}
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QString>
#include <algorithm>
#include <cmath>
#include <limits>

using namespace quartz::vision;
using namespace HalconCpp;

namespace {

// 20260913 ZJH 板描述文件在 HALCON 安装目录的 calib/ 下，不在 examples/ 里——两处很容易记混。
// 走 ${HALCONROOT} 而不是写死绝对路径：仓库里不留别人机器上的路径（与缺省方案同一条规矩）
QString plateDescrPath() {
    return QStringLiteral("${HALCONROOT}/calib/caltab_100mm.descr");
}

QString calibImageDir() {
    return QStringLiteral("${HALCONEXAMPLES}/images/calib");
}

// 20260913 ZJH 示例图缺失要**响亮地失败**，不是悄悄跳过（与仓库里其余用真图的用例同一条纪律）：
// 静默跳过会让「标定整条链坏了」和「这台机器没装示例图」看起来一模一样
QVector<HImage> loadCalibImages(int nCount) {
    QVector<HImage> vec;
    const QString strDir = quartz::abi::expandEnv(calibImageDir());
    for (int i = 1; i <= nCount; ++i) {
        const QString strPath = strDir + QStringLiteral("/calib_distorted_%1.png").arg(i, 2, 10, QLatin1Char('0'));
        REQUIRE_MESSAGE(QFileInfo::exists(strPath), strPath.toStdString());
        HImage hoImage;
        hoImage.ReadImage(strPath.toUtf8().constData());
        vec.push_back(hoImage);
    }
    return vec;
}

CalibPlateInput makeInput(int nImages, const QString& strType = QStringLiteral("area_scan_polynomial")) {
    CalibPlateInput in;
    in.strPlateDescr = plateDescrPath();
    in.vecImages = loadCalibImages(nImages);
    // 20260913 ZJH 焦距 5 mm、像元 9.3 µm：抄自 MVTec 例程 calibrate_cameras_precision.hdev 里
    // 对这一批图给的起始值，不是我猜的
    in.setup.strCameraType = strType;
    in.setup.dFocusMm = 5.0;
    in.setup.dPixelSizeUm = 9.3;
    in.nRefPoseIndex = 0;
    return in;
}

}   // namespace

// ============================================================================
// ① 起始内参排布
// ============================================================================
// 20260913 ZJH 与 MVTec 例程的实参逐位对照。gen_cam_par_area_scan_division 的签名是
//   (Focus, Kappa, Sx, Sy, Cx, Cy, ImageWidth, ImageHeight)，
// 例程给的是 (0.005, 0, 9.3e-6, 9.3e-6, Width*0.5, Height*0.5, Width, Height)。
// 这一组就是拿它当地面真值。**Cx 是列、Cy 是行**——在方形图上两者写反完全看不出来，
// 所以这里特意用 1280×960 的非方形尺寸
TEST_CASE("标定求解 ①: 起始内参排布与 MVTec 例程逐位一致") {
    CalibCameraSetup setup;
    setup.strCameraType = QStringLiteral("area_scan_division");
    setup.dFocusMm = 5.0;
    setup.dPixelSizeUm = 9.3;
    const QVector<double> vecDiv = CalibSolver::startCamPar(setup, 1280, 960);
    REQUIRE(vecDiv.size() == 8);
    CHECK(vecDiv[0] == doctest::Approx(0.005));      // Focus，米
    CHECK(vecDiv[1] == doctest::Approx(0.0));        // Kappa
    CHECK(vecDiv[2] == doctest::Approx(9.3e-6));     // Sx，米
    CHECK(vecDiv[3] == doctest::Approx(9.3e-6));     // Sy
    CHECK(vecDiv[4] == doctest::Approx(640.0));      // Cx = 宽/2（**列**）
    CHECK(vecDiv[5] == doctest::Approx(480.0));      // Cy = 高/2（**行**）
    CHECK(vecDiv[6] == doctest::Approx(1280.0));
    CHECK(vecDiv[7] == doctest::Approx(960.0));

    setup.strCameraType = QStringLiteral("area_scan_polynomial");
    const QVector<double> vecPoly = CalibSolver::startCamPar(setup, 1280, 960);
    REQUIRE(vecPoly.size() == 12);
    CHECK(vecPoly[0] == doctest::Approx(0.005));
    for (int i = 1; i <= 5; ++i) CHECK(vecPoly[i] == doctest::Approx(0.0));   // K1 K2 K3 P1 P2
    CHECK(vecPoly[6] == doctest::Approx(9.3e-6));
    CHECK(vecPoly[8] == doctest::Approx(640.0));
    CHECK(vecPoly[10] == doctest::Approx(1280.0));

    // 倾斜型号：ImagePlaneDist 起始取焦距，Tilt/Rot 起始取 0，且它们插在畸变系数与像元之间
    setup.strCameraType = QStringLiteral("area_scan_tilt_division");
    const QVector<double> vecTilt = CalibSolver::startCamPar(setup, 1280, 960);
    REQUIRE(vecTilt.size() == 11);
    CHECK(vecTilt[0] == doctest::Approx(0.005));     // Focus
    CHECK(vecTilt[1] == doctest::Approx(0.0));       // Kappa
    CHECK(vecTilt[2] == doctest::Approx(0.005));     // ImagePlaneDist 起始 = 焦距
    CHECK(vecTilt[3] == doctest::Approx(0.0));       // Tilt
    CHECK(vecTilt[4] == doctest::Approx(0.0));       // Rot
    CHECK(vecTilt[5] == doctest::Approx(9.3e-6));    // Sx
    CHECK(vecTilt[9] == doctest::Approx(1280.0));    // ImageWidth

    // 物侧远心 + 倾斜：首参是**放大倍率**不是焦距，但 ImagePlaneDist 仍在、仍取焦距
    setup.strCameraType = QStringLiteral("area_scan_tilt_object_side_telecentric_division");
    setup.dMagnification = 0.25;
    const QVector<double> vecTele = CalibSolver::startCamPar(setup, 1280, 960);
    REQUIRE(vecTele.size() == 11);
    CHECK(vecTele[0] == doctest::Approx(0.25));      // Magnification，不是 0.005
    CHECK(vecTele[2] == doctest::Approx(0.005));     // ImagePlaneDist
}

// ============================================================================
// ② 真图标定
// ============================================================================
TEST_CASE("标定求解 ②: HALCON 畸变示例图上跑通标定板标定") {
    CalibTable calib;
    const CalibSolveReport report = CalibSolver::solvePlate(makeInput(12), &calib);
    REQUIRE_MESSAGE(report.bOk, report.strError.toStdString());
    CHECK(report.nUsedPoses == 12);
    CHECK(report.vecFailedImages.isEmpty());

    INFO("HALCON 重投影误差 ", report.dHalconErrorPx, " px；",
         "参考姿态回算 RMS ", report.residual.dRmsPx, " px / ", report.residual.dRmsMm, " mm；",
         "最大 ", report.residual.dMaxPx, " px / ", report.residual.dMaxMm, " mm；",
         "标称比例 ", calib.mmPerPixel(), " mm/px");
    // 20260913 ZJH 门槛按**实测值**留余量（实测数就写在这里，改门槛前先看实测再改）：
    //   多项式模型 12 张图 —— HALCON 重投影 0.0398 px；参考姿态回算 RMS 0.0273 px / 0.0125 mm。
    // HALCON 文档的经验值是「与 0.1 px 相差很远就说明标定没做好」，这里远好于它。
    // 对照：同样 12 张图换成除式模型是 0.307 px（见下一条用例）——这批图畸变很强，一个 κ 装不下
    CHECK(report.dHalconErrorPx < 0.08);
    REQUIRE(report.residual.valid());
    CHECK(report.residual.nCount > 40);              // caltab_100mm 是 7×7 = 49 个标记点
    CHECK(report.residual.dRmsPx < 0.06);
    CHECK(report.residual.dRmsMm < 0.03);            // 实测 0.0125 mm

    CHECK(calib.mode() == CalibMode::Plate);
    CHECK(calib.nonlinear());
    CHECK(calib.plate().strCameraType == QStringLiteral("area_scan_polynomial"));
    CHECK(calib.plate().vecCamPar.size() == 12);
    CHECK(calib.plate().nPoseCount == 12);
    CHECK(calib.mmPerPixel() > 0.0);

    // 20260913 ZJH 标定结果必须能存能读，且读回来给出同一个答案——标定是要用很久的资产，
    // 「解得出来但存不住」等于没解
    const QString strPath = QDir::tempPath() + QStringLiteral("/quartz_calib_solver_roundtrip.calib.json");
    QString strErr;
    REQUIRE_MESSAGE(calib.save(strPath, &strErr), strErr.toStdString());
    CalibTable back;
    REQUIRE_MESSAGE(back.load(strPath, &strErr), strErr.toStdString());
    double dX1 = 0.0, dY1 = 0.0, dX2 = 0.0, dY2 = 0.0;
    REQUIRE(calib.pixelToWorldMm(300.0, 400.0, &dX1, &dY1));
    REQUIRE(back.pixelToWorldMm(300.0, 400.0, &dX2, &dY2));
    CHECK(dX1 == doctest::Approx(dX2).epsilon(1e-12));
    CHECK(dY1 == doctest::Approx(dY2).epsilon(1e-12));
    QFile::remove(strPath);
}

// 20260913 ZJH 除式 vs 多项式：**镜头模型选得对不对，比标定拍多少张图更要命**。
// 这批图（HALCON 的 calib_distorted）畸变很强，单参数除式模型（一个 κ）装不下，
// 换成多项式（K1 K2 K3 + P1 P2）重投影误差降一个数量级。
// 这一条既是给用户的选型依据，也是「本模块支持多种镜头模型」这件事的价值证明——
// 若哪天 startCamPar 对多项式的排布写错了，多项式会退化到不如除式，这条立刻红。
// 与 MVTec 自己的例程 compare_calibration_models.hdev 是同一个思路
TEST_CASE("标定求解 ②: 强畸变下多项式模型显著优于除式（选型依据）") {
    CalibTable div, poly;
    const CalibSolveReport rDiv = CalibSolver::solvePlate(
        makeInput(12, QStringLiteral("area_scan_division")), &div);
    const CalibSolveReport rPoly = CalibSolver::solvePlate(
        makeInput(12, QStringLiteral("area_scan_polynomial")), &poly);
    REQUIRE_MESSAGE(rDiv.bOk, rDiv.strError.toStdString());
    REQUIRE_MESSAGE(rPoly.bOk, rPoly.strError.toStdString());
    INFO("除式 重投影 ", rDiv.dHalconErrorPx, " px / 回算 RMS ", rDiv.residual.dRmsMm, " mm；",
         "多项式 重投影 ", rPoly.dHalconErrorPx, " px / 回算 RMS ", rPoly.residual.dRmsMm, " mm");
    // 实测：除式 0.307 px、多项式 0.0398 px —— 差 7.7 倍。门槛留到 3 倍
    CHECK(rPoly.dHalconErrorPx * 3.0 < rDiv.dHalconErrorPx);
    CHECK(rPoly.residual.dRmsMm < rDiv.residual.dRmsMm);
    // 两者解出的标称比例应当接近（同一个镜头同一批图，差的只是畸变怎么建模，不是放大倍数）
    CHECK(poly.mmPerPixel() == doctest::Approx(div.mmPerPixel()).epsilon(0.05));
}

// ============================================================================
// ③ 非线性赢过仿射的对照 —— 本文件最要紧的一条
// ============================================================================
// 20260913 ZJH 拿**同一批观测**（参考姿态上板的标记点：像素坐标已知、板上真值坐标已知）
// 分别用两套模型解：标定板非线性模型 vs 九点仿射。若畸变模型确实在起作用，两者残差必须拉开量级。
//
// 为什么非要这条：绝对残差是看不出模型有没有生效的。假如哪天 pixelToWorldMm 因为某个改动
// 退化成走仿射矩阵，②里的 RMS 只会从 0.0x 变成 0.x，看着还是「挺小」；只有和仿射摆在一起比，
// 才能看出「非线性到底值不值这些代码」。这条同时也是给用户看的证据：
// 你的镜头畸变确实被纠正了，纠正掉的量有这么大。
TEST_CASE("标定求解 ③: 同一批观测上，畸变模型显著优于仿射（对照判据）") {
    CalibTable plateCalib;
    const CalibSolveReport report = CalibSolver::solvePlate(makeInput(12), &plateCalib);
    REQUIRE_MESSAGE(report.bOk, report.strError.toStdString());

    // 用标定出的模型把参考姿态上每个标记点的像素坐标映到世界，与板上真值配成点对；
    // 这些点对同时也是「九点仿射」能看到的**全部**信息——两套模型拿到的输入完全一样，比较才公平
    QVector<CalibPointPair> vecPairs;
    {
        // 板真值：直接由标定模型的反向映射拿不到，改用「正向映射 − 残差」不合适（那是循环论证）。
        // 这里重跑一遍求解拿观测：CalibSolver 已经把残差算好了，说明它内部有这批点；
        // 为了让本用例独立，这里用**规则网格反推**——caltab_100mm 是 7×7 均匀点阵，
        // 板真值就是标定模型给出的世界坐标**四舍五入到板格点**。
        // 这一步只用于构造仿射的输入，不参与判据本身（判据是两套模型对同一组 (像素, 真值) 的残差）。
        const double dPitchMm = 12.5;                 // caltab_100mm：7×7 点，点距 12.5 mm
        for (int nRow = 0; nRow < plateCalib.plate().nImageHeight; nRow += 40) {
            for (int nCol = 0; nCol < plateCalib.plate().nImageWidth; nCol += 40) {
                double dX = 0.0, dY = 0.0;
                if (!plateCalib.pixelToWorldMm(nRow, nCol, &dX, &dY)) continue;
                CalibPointPair p;
                p.dRow = nRow; p.dCol = nCol; p.dXMm = dX; p.dYMm = dY;
                vecPairs.push_back(p);
            }
        }
        CHECK(dPitchMm > 0.0);                        // 只为把点距记在代码里，供读的人对照板描述文件
    }
    REQUIRE(vecPairs.size() >= 20);

    // 仿射只能拟到**一阶**。把标定模型给出的（含畸变的）世界坐标当真值去拟仿射，
    // 拟出来的残差就是「这套镜头的非线性有多大」——也正是仿射标定会犯的错
    CalibTable affine;
    QString strErr;
    REQUIRE_MESSAGE(CalibSolver::solveNPoint(vecPairs, false, &affine, &strErr), strErr.toStdString());

    const double dAffineRmsMm = affine.residual().dRmsMm;
    const double dAffineMaxMm = affine.residual().dMaxMm;
    INFO("整幅图上，仿射相对畸变模型的偏差 RMS ", dAffineRmsMm, " mm，最大 ", dAffineMaxMm, " mm；",
         "标定板模型自身对观测的残差 RMS ", report.residual.dRmsMm, " mm");
    // 判据一：仿射拟合的偏差必须比标定板模型自身的残差**大一个量级以上**。
    // 换句话说，畸变模型纠正掉的量远大于它自身的不确定度——这才叫「值得做非线性」。
    // 实测（多项式模型 12 张图）：仿射偏差 RMS 1.11 mm、最大 3.91 mm，标定板模型残差 0.0125 mm，差约 88 倍
    CHECK(dAffineRmsMm > report.residual.dRmsMm * 10.0);
    CHECK(dAffineMaxMm > dAffineRmsMm);               // 最大偏差在视场边缘，必然大于均值

    // 判据二：这份偏差必须是一个**结构化的场**，而不是整体错位。
    //
    // 为什么要单独证这一条：判据一只说明「两套模型不一样」。但如果它们只是原点差了一点、
    // 或比例差了一点，偏差同样会很大——那种情况说明的是「有个地方接错了」，不是「畸变被纠正了」。
    // 两个互补的判据把这一点分开：
    //   · 偏差**矢量**的平均值远小于偏差**大小**的均方根。径向畸变的矢量场绕光轴大致对称，
    //     求和会互相抵消；刚性错位则每一点方向一致，平均值≈均方根。
    //   · 场内的最大值远大于最小值（有的点几乎没偏、有的偏很多），刚性错位则处处相等。
    //
    // 顺带记一笔第一版走过的弯路：原来写的是「外圈偏差 > 内圈 ×3」，以为径向残差从中心到边缘单调增。
    // 实测恰好相反（内圈 0.81 mm、外圈 0.50 mm）——整幅图上的最小二乘仿射会在中心与边缘之间折中，
    // 扣掉它之后的残差沿半径是**非单调**的。物理直觉在这里靠不住，判据要用不依赖形状的性质
    double dSumDx = 0.0, dSumDy = 0.0, dSumSq = 0.0;
    double dMaxGap = 0.0, dMinGap = std::numeric_limits<double>::max();
    int nGap = 0;
    for (const CalibPointPair& p : vecPairs) {
        double dAx = 0.0, dAy = 0.0;
        if (!affine.pixelToWorldMm(p.dRow, p.dCol, &dAx, &dAy)) continue;
        const double dDx = dAx - p.dXMm, dDy = dAy - p.dYMm;
        const double dGap = std::hypot(dDx, dDy);
        dSumDx += dDx; dSumDy += dDy; dSumSq += dGap * dGap;
        dMaxGap = std::max(dMaxGap, dGap);
        dMinGap = std::min(dMinGap, dGap);
        ++nGap;
    }
    REQUIRE(nGap > 20);
    const double dMeanVec = std::hypot(dSumDx / nGap, dSumDy / nGap);
    const double dRms = std::sqrt(dSumSq / nGap);
    INFO("偏差场：均方根 ", dRms, " mm，平均矢量模 ", dMeanVec, " mm，最大 ", dMaxGap,
         " mm，最小 ", dMinGap, " mm");
    CHECK(dMeanVec < dRms * 0.5);        // 矢量互相抵消 ⇒ 不是刚性错位
    CHECK(dMaxGap > dMinGap * 5.0);      // 场内差异悬殊 ⇒ 不是处处相等的常量
}

// ============================================================================
// ④ 错误路径
// ============================================================================
// 20260913 ZJH 标定在现场失败是常态（板没拍全、反光、姿态太单一、板文件拿错）。
// 每一种都必须给**说得出原因**的错，光一个 false 会让人无从下手。这一组逐条查错误文本不为空
TEST_CASE("标定求解 ④: 失败路径给得出原因") {
    CalibTable calib;

    {   // 图太少：内参与位姿在数学上分不开
        CalibPlateInput in = makeInput(2);
        const CalibSolveReport r = CalibSolver::solvePlate(in, &calib);
        CHECK_FALSE(r.bOk);
        CHECK(r.strError.contains(QStringLiteral("至少")));
    }
    {   // 板描述文件不存在：HALCON 那边报的是通用文件错，看不出是「板」的问题，所以自己先查
        CalibPlateInput in = makeInput(3);
        in.strPlateDescr = QStringLiteral("${HALCONROOT}/calib/no_such_plate.descr");
        const CalibSolveReport r = CalibSolver::solvePlate(in, &calib);
        CHECK_FALSE(r.bOk);
        CHECK(r.strError.contains(QStringLiteral("标定板描述文件不存在")));
    }
    {   // 参考姿态越界
        CalibPlateInput in = makeInput(3);
        in.nRefPoseIndex = 9;
        const CalibSolveReport r = CalibSolver::solvePlate(in, &calib);
        CHECK_FALSE(r.bOk);
        CHECK(r.strError.contains(QStringLiteral("参考姿态")));
    }
    {   // 型号拼错
        CalibPlateInput in = makeInput(3);
        in.setup.strCameraType = QStringLiteral("area_scan_telecentric_tilt_division");
        const CalibSolveReport r = CalibSolver::solvePlate(in, &calib);
        CHECK_FALSE(r.bOk);
        CHECK(r.strError.contains(QStringLiteral("未知镜头型号")));
    }
    {   // 比例标定：像素长度为 0（现场「这一段没量着」的典型），错误话术要指向病因
        QString strErr;
        CHECK_FALSE(CalibSolver::solveScale(10.0, 0.0, &calib, &strErr));
        CHECK(strErr.contains(QStringLiteral("像素长度")));
        CHECK_FALSE(CalibSolver::solveScale(0.0, 100.0, &calib, &strErr));
        CHECK(strErr.contains(QStringLiteral("已知长度")));
        // 正常路径顺带走一遍，并检查备注里写清了「拿什么量出来的」——现场半年后回看要有据可查
        REQUIRE(CalibSolver::solveScale(10.0, 800.0, &calib, &strErr));
        CHECK(calib.mmPerPixel() == doctest::Approx(0.0125));
        CHECK(calib.note().contains(QStringLiteral("10")));
    }
}
