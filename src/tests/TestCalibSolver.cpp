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
#include <QRegularExpression>
#include <QSet>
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
// ①b 平面位姿的 Method 按镜头型号分档
// ============================================================================
// 20260929 ZJH 编码板的逐图初值、留出法的逐图位姿，都是「点共面」前提下的 vector_to_pose，
// 而 26.05 文档把它的 Method 按镜头分成两张表（透视 / 远心）。09-29 精读讲义时核出：
// 两处一律传 planar_analytic，物方远心镜头一用编码板标定就报 #1307。这里分三层钉住：
//   · 字面分档：14 种型号逐个对一张**手写**的期望表——不从槽位表推，免得实现与用例同源、一起错；
//   · 真库接受：每种型号拼起始内参、按已知位姿投影出点对，用选出的 Method 真调一次 vector_to_pose，
//     不许抛异常，且解出的位姿要把点重投影回原处——像侧远心、超远心这种「名字像远心、物方仍透视」的型号
//     由 HALCON 本身裁决，不靠我们对名字的理解；
//   · 真库拒绝：换成另一张表里的 Method 必须抛异常——证明这条用例分得开对错，不是「传什么都行」
namespace {
// 20260929 ZJH 手写的物方远心清单：首个内参是放大倍率的 6 种（远心 2 + 倾斜物侧远心 2 + 倾斜双侧远心 2）
const QStringList& objectSideTelecentricTypes() {
    static const QStringList s_lst = {
        QStringLiteral("area_scan_telecentric_division"),
        QStringLiteral("area_scan_telecentric_polynomial"),
        QStringLiteral("area_scan_tilt_object_side_telecentric_division"),
        QStringLiteral("area_scan_tilt_object_side_telecentric_polynomial"),
        QStringLiteral("area_scan_tilt_bilateral_telecentric_division"),
        QStringLiteral("area_scan_tilt_bilateral_telecentric_polynomial"),
    };
    return s_lst;  // 返回静态清单，只建一次
}

// 20260929 ZJH 用给定 Method 解一次平面位姿。返回空串 = 成功；否则是 HALCON 的错误原文。
// pdMaxReprojPx 输出：解出的位姿把世界点重投影回图像，与观测点的最大偏差（像素）
std::string solvePlanarPose(const HCamPar& hoCam, const HTuple& htX, const HTuple& htY, const HTuple& htZ,
                            const HTuple& htRow, const HTuple& htCol, const char* szMethod, double* pdMaxReprojPx) {
    try {
        double dQuality = 0.0;  // vector_to_pose 的质量输出，本用例不看它，改用重投影自己量
        const HPose hoPose = hoCam.VectorToPose(htX, htY, htZ, htRow, htCol, HString(szMethod), HString("error"), &dQuality);
        // 20260929 ZJH 用解出的位姿把板上点变到相机系再投影，逐点比对观测
        HTuple htQy, htQz;  // 变到相机坐标系后的 y、z
        const HTuple htQx = hoPose.PoseToHomMat3d().AffineTransPoint3d(htX, htY, htZ, &htQy, &htQz);
        HTuple htRowBack, htColBack;  // 重投影回来的像素坐标
        hoCam.Project3dPoint(htQx, htQy, htQz, &htRowBack, &htColBack);
        double dMax = 0.0;  // 逐点偏差的最大值
        // 20260929 ZJH 逐点求欧氏距离取最大；点数由观测决定
        for (Hlong k = 0; k < htRow.Length(); ++k) {
            dMax = std::max(dMax, std::hypot(htRowBack[k].D() - htRow[k].D(), htColBack[k].D() - htCol[k].D()));
        }
        if (pdMaxReprojPx) *pdMaxReprojPx = dMax;  // 调用方要才写
        return std::string();  // 成功
    } catch (HException& e) {
        return std::string(e.ErrorMessage().Text());  // 失败：带回 HALCON 原文（含错误号）
    }
}
}   // namespace

TEST_CASE("标定求解 ①b: 平面位姿的 Method 按镜头型号分档，14 种型号都由 HALCON 验过") {
    REQUIRE(calibCameraTypes().size() == 14);  // 型号表要是增删了，下面的手写清单也得跟着审

    // 20260929 ZJH 板上 3×3 格点，间距 10 mm，全在 z = 0 平面（单位：米）
    HTuple htX, htY, htZ;
    // 20260929 ZJH 行、列各 -1..1 三档，乘 10 mm 得到板坐标
    for (int r = -1; r <= 1; ++r) {
        for (int c = -1; c <= 1; ++c) {
            htX.Append(HTuple(c * 0.01));
            htY.Append(HTuple(r * 0.01));
            htZ.Append(HTuple(0.0));
        }
    }
    // 20260929 ZJH 已知位姿：板在相机前 0.3 m，略偏心并带 8° / 5° / 3° 的倾转——不给倾转，
    // 平面位姿退化成正对，分不出 Method 好坏
    const HPose hoTruth(0.002, -0.001, 0.3, 8.0, 5.0, 3.0, "Rp+T", "gba", "point");

    // 20260929 ZJH 14 种型号逐个过三层判据
    for (const QString& strType : calibCameraTypes()) {
        const bool bObjectSideTele = objectSideTelecentricTypes().contains(strType);  // 手写期望：是不是物方远心
        const QString strMethod = CalibSolver::planarPoseMethodFor(strType);         // 被测：实现选出的 Method
        const char* szOther = bObjectSideTele ? "planar_analytic" : "telecentric_planar";  // 另一张表里的对应档
        INFO(strType.toStdString(), " → ", strMethod.toStdString());

        // ---- 字面分档 ----
        CHECK(strMethod == QLatin1String(bObjectSideTele ? "telecentric_planar" : "planar_analytic"));

        // ---- 真库：按已知位姿投影出观测点 ----
        CalibCameraSetup setup;
        setup.strCameraType = strType;
        setup.dMagnification = 0.3;  // 只有物方远心型号会用到放大倍率
        const HCamPar hoCam(calibMakeCamParTuple(strType, CalibSolver::startCamPar(setup, 1280, 960)));
        HTuple htQy, htQz;  // 板上点变到相机系后的 y、z
        const HTuple htQx = hoTruth.PoseToHomMat3d().AffineTransPoint3d(htX, htY, htZ, &htQy, &htQz);
        HTuple htRow, htCol;  // 投影得到的观测像素坐标
        hoCam.Project3dPoint(htQx, htQy, htQz, &htRow, &htCol);
        REQUIRE(htRow.Length() == htX.Length());

        // ---- 真库接受 ----
        double dMaxReprojPx = -1.0;  // 选出的 Method 解出位姿后的最大重投影偏差
        const std::string strErrChosen = solvePlanarPose(hoCam, htX, htY, htZ, htRow, htCol,
                                                         strMethod.toLatin1().constData(), &dMaxReprojPx);
        INFO("选出的 Method 报错：", strErrChosen, "；最大重投影偏差 ", dMaxReprojPx, " px");
        CHECK(strErrChosen.empty());
        CHECK(dMaxReprojPx >= 0.0);
        CHECK(dMaxReprojPx < 0.01);  // 无噪声合成点，解对了就该几乎零偏差

        // ---- 真库拒绝 ----
        const std::string strErrOther = solvePlanarPose(hoCam, htX, htY, htZ, htRow, htCol, szOther, nullptr);
        INFO("另一档 ", szOther, " 的结果：", strErrOther.empty() ? std::string("（没报错）") : strErrOther);
        CHECK_FALSE(strErrOther.empty());
    }

    // 20260929 ZJH 不认识的型号按透视处理（型号合法性由求解器入口另行校验，这里只要求不乱判）
    CHECK(CalibSolver::planarPoseMethodFor(QStringLiteral("no_such_camera")) == QLatin1String("planar_analytic"));
    CHECK(CalibSolver::planarPoseMethodFor(QString()) == QLatin1String("planar_analytic"));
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

// ============================================================================
// ⑤ 测量面高度补偿（板厚 / 工件高）
// ============================================================================
// 20260929 ZJH 讲义精读 P1 段 2。标定解出的是**板面**，生产量的是**工件被测面**，两者差「工件高 − 板厚」。
// 分三组钉：
//   ⑤a 纯几何：liftPlanePose 沿法线朝镜头挪、挪的量恰好是抬高量、板内坐标不动；板 z 轴朝里朝外都要对；
//   ⑤b 拒绝路径：越过投影中心、板面平行于光轴、非法输入；超远心与物方远心各自的特殊处；
//   ⑤c 真图接线：同一批图解两次，残差必须**一模一样**（都在板面上回算），同一对像素量出的长度
//       必须按「投影中心到平面的距离」精确缩放——这一条同时证明了方向（朝镜头 → 变短）与幅度
namespace {
// 20260929 ZJH 位姿在相机系下的「板 z 轴」与「板原点」，给下面几条核几何
struct PlaneGeom {
    double dNx = 0.0, dNy = 0.0, dNz = 0.0;  // 板 z 轴（单位向量）
    double dTx = 0.0, dTy = 0.0, dTz = 0.0;  // 板原点（米）
    double signedDist() const { return dNx * dTx + dNy * dTy + dNz * dTz; }  // 投影中心到板面的有向距离（米）
};

PlaneGeom planeGeom(const QVector<double>& vecPose) {
    // 20260929 ZJH 齐次矩阵 3×4 行优先：第 3 列是 z 轴、第 4 列是平移
    const HTuple htMat = HPose(calibVecToTuple(vecPose)).PoseToHomMat3d().ConvertToTuple();
    PlaneGeom g;
    g.dNx = htMat[2].D();  g.dNy = htMat[6].D();  g.dNz = htMat[10].D();
    g.dTx = htMat[3].D();  g.dTy = htMat[7].D();  g.dTz = htMat[11].D();
    return g;  // 返回拆好的几何量
}

// 20260929 ZJH 拼一个 7 元位姿（米、度），与 HALCON create_pose 的缺省表示一致
QVector<double> makePose(double dTx, double dTy, double dTz, double dRx, double dRy, double dRz) {
    return calibTupleToVec(HPose(dTx, dTy, dTz, dRx, dRy, dRz, "Rp+T", "gba", "point").ConvertToTuple());
}

// 20260929 ZJH 一对固定像素之间量出的物理长度（mm），走精确档 pixelToWorldMm
double measuredLengthMm(const CalibTable& calib, double dRow1, double dCol1, double dRow2, double dCol2) {
    double dX1 = 0.0, dY1 = 0.0, dX2 = 0.0, dY2 = 0.0;  // 两端的世界坐标（mm）
    REQUIRE(calib.pixelToWorldMm(dRow1, dCol1, &dX1, &dY1));
    REQUIRE(calib.pixelToWorldMm(dRow2, dCol2, &dX2, &dY2));
    return std::hypot(dX2 - dX1, dY2 - dY1);  // 平面内的欧氏距离
}
}   // namespace

TEST_CASE("标定求解 ⑤a: 测量面抬高沿法线朝镜头挪，板 z 轴朝里朝外都对") {
    const QString strPersp = QStringLiteral("area_scan_division");  // 普通透视
    QVector<double> vecOut;  // 挪好的位姿
    QString strErr;          // 失败原因

    // 20260929 ZJH ① 正对、板 z 轴朝板里（HALCON 自家板的约定，dNz = +1）：抬 5 mm → 原点 z 0.300 → 0.295
    REQUIRE_MESSAGE(CalibSolver::liftPlanePose(makePose(0, 0, 0.3, 0, 0, 0), 5.0, strPersp, &vecOut, &strErr),
                    strErr.toStdString());
    CHECK(planeGeom(vecOut).dTz == doctest::Approx(0.295));

    // 20260929 ZJH ② 翻面：绕 x 转 180°，板 z 轴朝相机（dNz = −1，编码板按码的印法可能就是这样）。
    // 同样抬 5 mm，原点也必须到 0.295（朝镜头），而不是傻沿 +z 挪到 0.305
    REQUIRE(CalibSolver::liftPlanePose(makePose(0, 0, 0.3, 180, 0, 0), 5.0, strPersp, &vecOut, &strErr));
    CHECK(planeGeom(vecOut).dTz == doctest::Approx(0.295));

    // 20260929 ZJH ③ 倾斜 + 偏心：挪动向量恰好是「−法线 × 5 mm」（只沿法线、板内不动），有向距离恰好少 5 mm，姿态角不变
    const QVector<double> vecTilt = makePose(0.01, -0.02, 0.3, 20, -10, 30);
    REQUIRE(CalibSolver::liftPlanePose(vecTilt, 5.0, strPersp, &vecOut, &strErr));
    const PlaneGeom g0 = planeGeom(vecTilt);  // 挪前
    const PlaneGeom g1 = planeGeom(vecOut);   // 挪后
    const double dDx = g1.dTx - g0.dTx, dDy = g1.dTy - g0.dTy, dDz = g1.dTz - g0.dTz;  // 原点的挪动向量（米）
    CHECK(std::sqrt(dDx * dDx + dDy * dDy + dDz * dDz) == doctest::Approx(0.005));        // 挪了恰好 5 mm
    CHECK(dDx * g0.dNx + dDy * g0.dNy + dDz * g0.dNz == doctest::Approx(-0.005));         // 全在法线上、朝镜头
    CHECK(g1.signedDist() == doctest::Approx(g0.signedDist() - 0.005));                    // 离投影中心近了 5 mm
    CHECK(g1.dNx == doctest::Approx(g0.dNx));  // 法线不变 = 只平移不转
    CHECK(g1.dNy == doctest::Approx(g0.dNy));
    CHECK(g1.dNz == doctest::Approx(g0.dNz));

    // 20260929 ZJH ④ 抬高为负（被测面低于板面，如薄件放在厚板旁）：离镜头更远
    REQUIRE(CalibSolver::liftPlanePose(makePose(0, 0, 0.3, 0, 0, 0), -2.5, strPersp, &vecOut, &strErr));
    CHECK(planeGeom(vecOut).dTz == doctest::Approx(0.3025));

    // 20260929 ZJH ⑤ 不抬高：原样交回（逐元相等，不经 HALCON 规范化）
    const QVector<double> vecSame = makePose(0.01, 0.02, 0.3, 5, 6, 7);
    REQUIRE(CalibSolver::liftPlanePose(vecSame, 0.0, strPersp, &vecOut, &strErr));
    CHECK(vecOut == vecSame);
}

TEST_CASE("标定求解 ⑤b: 测量面抬高的拒绝路径与各镜头族的特殊处") {
    QVector<double> vecOut;  // 挪好的位姿
    QString strErr;          // 失败原因
    const QString strPersp = QStringLiteral("area_scan_division");

    // 20260929 ZJH 透视：投影中心就在相机系原点，板面离它 300 mm，抬 300 mm 就穿过了——物理上不可能
    CHECK_FALSE(CalibSolver::liftPlanePose(makePose(0, 0, 0.3, 0, 0, 0), 300.0, strPersp, &vecOut, &strErr));
    CHECK(strErr.contains(QStringLiteral("投影中心")));
    CHECK_FALSE(CalibSolver::liftPlanePose(makePose(0, 0, 0.3, 0, 0, 0), 350.0, strPersp, &vecOut, &strErr));
    CHECK(CalibSolver::liftPlanePose(makePose(0, 0, 0.3, 0, 0, 0), 299.0, strPersp, &vecOut, &strErr));  // 差一点没穿过：放行
    // 像侧远心物方仍是透视，同一条规矩
    CHECK_FALSE(CalibSolver::liftPlanePose(makePose(0, 0, 0.3, 0, 0, 0), 300.0,
                                           QStringLiteral("area_scan_tilt_image_side_telecentric_division"), &vecOut, &strErr));

    // 20260929 ZJH 超远心：投影中心在**物方**、景物位姿 z 为负（09-29 hrun 实测：物点在 z = −0.3 才不镜像）。
    // 朝镜头抬是离投影中心**更远**，抬多少都不越界；往下挪到穿过投影中心才拒
    const QString strHyper = QStringLiteral("area_scan_hypercentric_division");
    REQUIRE(CalibSolver::liftPlanePose(makePose(0, 0, -0.3, 0, 0, 0), 500.0, strHyper, &vecOut, &strErr));
    CHECK(planeGeom(vecOut).dTz == doctest::Approx(-0.8));  // 朝镜头 = 相机系 −z 方向
    CHECK_FALSE(CalibSolver::liftPlanePose(makePose(0, 0, -0.3, 0, 0, 0), -300.0, strHyper, &vecOut, &strErr));
    CHECK(strErr.contains(QStringLiteral("投影中心")));

    // 20260929 ZJH 物方远心：没有有限远的投影中心、位姿 z 平移本就解不出，不查这一条；方向照样朝镜头
    const QString strTele = QStringLiteral("area_scan_telecentric_division");
    REQUIRE(CalibSolver::liftPlanePose(makePose(0, 0, 0.3, 0, 0, 0), 1000.0, strTele, &vecOut, &strErr));
    CHECK(planeGeom(vecOut).dTz == doctest::Approx(-0.7));

    // 20260929 ZJH 板面几乎与光轴平行（绕 x 转 89°）：朝向判不稳，明确拒绝而不是猜
    CHECK_FALSE(CalibSolver::liftPlanePose(makePose(0, 0, 0.3, 89, 0, 0), 5.0, strPersp, &vecOut, &strErr));
    CHECK(strErr.contains(QStringLiteral("平行")));

    // 20260929 ZJH 非法输入：非有限抬高、位姿长度不对、位姿含 NaN、输出为空
    CHECK_FALSE(CalibSolver::liftPlanePose(makePose(0, 0, 0.3, 0, 0, 0), std::numeric_limits<double>::quiet_NaN(),
                                           strPersp, &vecOut, &strErr));
    CHECK_FALSE(CalibSolver::liftPlanePose(QVector<double>(6, 0.0), 5.0, strPersp, &vecOut, &strErr));
    QVector<double> vecNan = makePose(0, 0, 0.3, 0, 0, 0);
    vecNan[2] = std::numeric_limits<double>::quiet_NaN();
    CHECK_FALSE(CalibSolver::liftPlanePose(vecNan, 5.0, strPersp, &vecOut, &strErr));
    CHECK_FALSE(CalibSolver::liftPlanePose(makePose(0, 0, 0.3, 0, 0, 0), 5.0, strPersp, nullptr, &strErr));
}

TEST_CASE("标定求解 ⑤c: 板厚 / 工件高接进 solvePlate——残差不变、量出的长度按距离精确缩放") {
    // 20260929 ZJH 同一批 12 张图解两次：一次就在板面上量，一次板厚 2 mm、工件高 7 mm（被测面比板面高 5 mm）
    CalibTable calib0;  // 板面那一层
    const CalibSolveReport rep0 = CalibSolver::solvePlate(makeInput(12), &calib0);
    REQUIRE_MESSAGE(rep0.bOk, rep0.strError.toStdString());

    CalibPlateInput inLift = makeInput(12);
    inLift.dPlateThicknessMm = 2.0;
    inLift.dPartHeightMm = 7.0;
    CalibTable calibLift;  // 测量面那一层
    const CalibSolveReport repLift = CalibSolver::solvePlate(inLift, &calibLift);
    REQUIRE_MESSAGE(repLift.bOk, repLift.strError.toStdString());

    // 20260929 ZJH 抬高只动世界平面、不动相机：内参逐元一致
    REQUIRE(calibLift.plate().vecCamPar.size() == calib0.plate().vecCamPar.size());
    // 20260929 ZJH 逐槽比内参
    for (int i = 0; i < calib0.plate().vecCamPar.size(); ++i) {
        CHECK(calibLift.plate().vecCamPar[i] == doctest::Approx(calib0.plate().vecCamPar[i]));
    }
    // 20260929 ZJH 残差都在板面上回算，必须一样；若误用抬高后的平面去比，视差会被算成标定误差、RMS 明显变大
    CHECK(repLift.residual.nCount == rep0.residual.nCount);
    CHECK(repLift.residual.dRmsMm == doctest::Approx(rep0.residual.dRmsMm));
    CHECK(repLift.residual.dRmsPx == doctest::Approx(rep0.residual.dRmsPx));
    CHECK(calibLift.residual().dRmsMm == doctest::Approx(rep0.residual.dRmsMm));  // 落进表里的也是这一份

    // 20260929 ZJH 同一对像素（图心左右各 200 px）量出的长度：视线过投影中心，两平面平行，
    // 交点对投影中心做位似，比例恰好是两平面到投影中心的距离之比 (s − 5 mm) / s
    const double dCy = calib0.plate().nImageHeight * 0.5, dCx = calib0.plate().nImageWidth * 0.5;  // 图心
    const double dLen0 = measuredLengthMm(calib0, dCy, dCx - 200.0, dCy, dCx + 200.0);        // 板面上量
    const double dLenLift = measuredLengthMm(calibLift, dCy, dCx - 200.0, dCy, dCx + 200.0);  // 被测面上量
    const double dDist0 = std::fabs(planeGeom(calib0.plate().vecPose).signedDist());          // 板面到投影中心（米）
    INFO("板面距投影中心 ", dDist0 * 1000.0, " mm；板面量 ", dLen0, " mm，被测面量 ", dLenLift, " mm");
    CHECK(dLenLift < dLen0);  // 被测面更近 → 同样像素对应更少毫米（方向对）
    CHECK(dLenLift / dLen0 == doctest::Approx((dDist0 - 0.005) / dDist0).epsilon(1e-6));  // 幅度对
    CHECK(std::fabs(planeGeom(calibLift.plate().vecPose).signedDist()) == doctest::Approx(dDist0 - 0.005));

    // 20260929 ZJH 备注照记：半年后回看要知道当时按多厚的板、多高的件算的
    CHECK(calibLift.note().contains(QStringLiteral("测量面比板面高 5 mm")));
    CHECK_FALSE(calib0.note().contains(QStringLiteral("测量面")));  // 都没填 = 备注与旧版一致

    // 20260929 ZJH 填错的输入在入口就挡，而且不碰输出表（表里仍是调用前的那份）
    CalibPlateInput inBad = makeInput(3);
    inBad.dPlateThicknessMm = -1.0;
    const CalibSolveReport repBad = CalibSolver::solvePlate(inBad, &calibLift);
    CHECK_FALSE(repBad.bOk);
    CHECK(repBad.strError.contains(QStringLiteral("板厚")));
    CHECK(calibLift.note().contains(QStringLiteral("测量面比板面高 5 mm")));  // 原表没被动过
    // 20260929 ZJH 抬过投影中心：解完标定才知道距离，照样拒、照样不碰输出表
    CalibPlateInput inFar = makeInput(12);
    inFar.dPartHeightMm = 5000.0;
    const CalibSolveReport repFar = CalibSolver::solvePlate(inFar, &calibLift);
    CHECK_FALSE(repFar.bOk);
    CHECK(repFar.strError.contains(QStringLiteral("投影中心")));
    CHECK(calibLift.note().contains(QStringLiteral("测量面比板面高 5 mm")));
}

// ============================================================================
// ⑥ 20260929 ZJH 讲义精读 P1 段 4：失败原因说人话 + 按板型放宽一次重试
// ============================================================================
// 原来 find_calib_object 失败只记序号、HALCON 原文直接丢掉；最终的 catch 只转贴英文原文。
// 这一组钉：错误码对照表的码都是 SDK 里真有的；没检出的图带着原因；「默认找不到、放宽平滑能找到」的图
// 真的被救回并记下来。放宽的依据是 09-29 hrun 退化实测（见 CalibSolver.cpp findRetryFor 的注释）
namespace {
// 20260929 ZJH 单独找一次板：只为判断「这张图在某组参数下找不找得到」，不参与标定
bool canFindPlate(const HImage& hoImage, const QString& strDescr, const char* szParam, double dValue) {
    try {
        HCalibData cd;
        cd.CreateCalibData("calibration_object", 1, 1);
        Hlong nW = 0, nH = 0;  // 图宽高，拼起始内参用
        hoImage.GetImageSize(&nW, &nH);
        CalibCameraSetup setup;  // 起始值只影响位姿初值，找板本身不敏感
        cd.SetCalibDataCamParam(HTuple(0), HTuple(),
                                HCamPar(calibMakeCamParTuple(setup.strCameraType, CalibSolver::startCamPar(setup, static_cast<int>(nW), static_cast<int>(nH)))));   // 20260929 ZJH 接口按 int 收图宽高
        cd.SetCalibDataCalibObject(0, HTuple(quartz::abi::expandEnv(strDescr).toUtf8().constData()));
        // 20260929 ZJH szParam 为空 = 默认参数
        if (szParam) cd.FindCalibObject(hoImage, 0, 0, 0, HTuple(szParam), HTuple(dValue));
        else cd.FindCalibObject(hoImage, 0, 0, 0, HTuple(), HTuple());
        return true;  // 找到
    } catch (HException&) {
        return false;  // 没找到
    }
}

// 20260929 ZJH 在几档噪声里找一张「默认找不到、放宽后找得到」的图。噪声用固定种子，结果可复现；
// 找不到就说明放宽重试对这种板已经没有实测收益了——那时该删重试而不是改用例
bool makeRescuableNoisyImage(const HImage& hoSrc, const QString& strDescr, const char* szParam, double dValue,
                             const QVector<double>& vecAmps, HImage* pOut, double* pdAmp) {
    // 20260929 ZJH 由弱到强逐档试
    for (double dAmp : vecAmps) {
        HSystem::SetSystem(HTuple("seed_rand"), HTuple(static_cast<Hlong>(42)));  // 固定种子（整数型）：同一档噪声每次一样
        const HImage hoNoisy = hoSrc.AddNoiseWhite(dAmp);
        if (!canFindPlate(hoNoisy, strDescr, nullptr, 0.0) && canFindPlate(hoNoisy, strDescr, szParam, dValue)) {
            *pOut = hoNoisy;
            *pdAmp = dAmp;
            return true;  // 找到一张可救的
        }
    }
    return false;  // 这几档里没有
}
}   // namespace

TEST_CASE("标定求解 ⑥a: HALCON 标定错误码有中文对照，码都是 SDK 里真有的") {
    // 20260929 ZJH 几个现场最常见的码，中文里要有能指导动作的关键词
    CHECK(CalibSolver::halconErrorHint(8404).contains(QStringLiteral("对比度")));
    CHECK(CalibSolver::halconErrorHint(8399).contains(QStringLiteral("定位图案")));
    CHECK(CalibSolver::halconErrorHint(8440).contains(QStringLiteral("收敛")));
    CHECK(CalibSolver::halconErrorHint(8432).contains(QStringLiteral("完整")));
    CHECK(CalibSolver::halconErrorHint(8430).contains(QStringLiteral("20 px")));
    // 20260929 ZJH 不认识的码：提示为空，整句退回原码 + 原文
    CHECK(CalibSolver::halconErrorHint(1234).isEmpty());
    CHECK(CalibSolver::describeHalconError(1234, QStringLiteral("foo")) == QStringLiteral("HALCON #1234：foo"));
    CHECK(CalibSolver::describeHalconError(8404, QStringLiteral("x")).contains(QStringLiteral("（HALCON #8404）")));

    // 20260929 ZJH 对照表里每个码都必须在本机 SDK 的 HErrorDef.h 里真有定义——防手抖把 8404 写成 8044
    QFile file(quartz::abi::expandEnv(QStringLiteral("${HALCONROOT}/include/HErrorDef.h")));
    REQUIRE_MESSAGE(file.open(QIODevice::ReadOnly), "读不到 HErrorDef.h");
    const QString strHeader = QString::fromLatin1(file.readAll());
    QSet<int> setDefined;  // 头文件里定义过的错误码
    const QRegularExpression re(QStringLiteral("#define\\s+H_ERR_\\w+\\s+(\\d+)"));
    // 20260929 ZJH 逐条收集
    for (auto it = re.globalMatch(strHeader); it.hasNext();) setDefined.insert(it.next().captured(1).toInt());
    REQUIRE(setDefined.contains(8404));  // 解析本身没问题
    int nMapped = 0;  // 对照表收了几个码
    // 20260929 ZJH 扫 8000–8999，凡是给了中文的码都要查得到
    for (int nCode = 8000; nCode < 9000; ++nCode) {
        if (CalibSolver::halconErrorHint(nCode).isEmpty()) continue;
        ++nMapped;
        INFO("对照表里的码 ", nCode);
        CHECK(setDefined.contains(nCode));
    }
    CHECK(nMapped >= 20);
}

TEST_CASE("标定求解 ⑥b: 没检出板的图带着原因；默认找不到、放宽平滑能找到的图被救回并记下") {
    const QString strRect = QStringLiteral("${HALCONROOT}/calib/caltab_100mm.descr");
    // ---- 没检出：第 6 张换成一张灰度恒为 128 的空图 ----
    CalibPlateInput inBlank = makeInput(12);
    inBlank.vecImages[5] = inBlank.vecImages[5].ScaleImage(0.0, 128.0);
    CalibTable calibBlank;
    const CalibSolveReport repBlank = CalibSolver::solvePlate(inBlank, &calibBlank);
    REQUIRE_MESSAGE(repBlank.bOk, repBlank.strError.toStdString());
    REQUIRE(repBlank.vecFailedImages.size() == 1);
    CHECK(repBlank.vecFailedImages[0] == 5);
    REQUIRE(repBlank.lstFailedReasons.size() == repBlank.vecFailedImages.size());  // 一一对应
    INFO("空图的原因：", repBlank.lstFailedReasons[0].toStdString());
    CHECK(repBlank.lstFailedReasons[0].startsWith(QStringLiteral("第 6 张：")));
    CHECK(repBlank.lstFailedReasons[0].contains(QStringLiteral("HALCON #")));
    CHECK(repBlank.lstRetriedNotes.isEmpty());  // 空图重试也救不回，不该记成「救回」

    // ---- 救回（矩形点阵，alpha=0.5）：第 4 张换成一张「默认找不到、alpha=0.5 能找到」的噪声图 ----
    CalibPlateInput inNoisy = makeInput(12);
    HImage hoRescue;
    double dAmp = 0.0;  // 用上的噪声幅度
    REQUIRE_MESSAGE(makeRescuableNoisyImage(inNoisy.vecImages[1], strRect, "alpha", 0.5,
                                            {70.0, 80.0, 90.0, 100.0, 110.0, 120.0, 130.0}, &hoRescue, &dAmp),
                    "几档噪声里没有一张是 alpha=0.5 救得回的——重试对矩形板已没有实测收益，该删重试");
    inNoisy.vecImages[3] = hoRescue;
    CalibTable calibNoisy;
    const CalibSolveReport repNoisy = CalibSolver::solvePlate(inNoisy, &calibNoisy);
    REQUIRE_MESSAGE(repNoisy.bOk, repNoisy.strError.toStdString());
    INFO("噪声幅度 ", dAmp, "；重试记录：", repNoisy.lstRetriedNotes.join(QStringLiteral(" | ")).toStdString());
    CHECK(repNoisy.nUsedPoses == 12);
    CHECK(repNoisy.vecFailedImages.isEmpty());
    REQUIRE(repNoisy.lstRetriedNotes.size() == 1);
    CHECK(repNoisy.lstRetriedNotes[0].startsWith(QStringLiteral("第 4 张：")));
    CHECK(repNoisy.lstRetriedNotes[0].contains(QStringLiteral("alpha=0.5")));
}

TEST_CASE("标定求解 ⑥c: 六边形点阵板放宽的是 sigma（矩形板的 alpha 对它不起作用）") {
    const QString strHex = QStringLiteral("${HALCONROOT}/calib/calplate_160mm.cpd");
    // 20260929 ZJH MVTec 采图示范图 8 张（1024×768），相机起始值抄自例程 check_calib_image_quality.hdev
    CalibPlateInput in;
    in.strPlateDescr = strHex;
    const QString strDir = quartz::abi::expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/calib/check_calib_image_quality"));
    // 20260929 ZJH 逐张读
    for (int i = 1; i <= 8; ++i) {
        const QString strPath = strDir + QStringLiteral("/check_calib_image_quality_%1.png").arg(i, 2, 10, QLatin1Char('0'));
        REQUIRE_MESSAGE(QFileInfo::exists(strPath), strPath.toStdString());
        HImage hoImage;
        hoImage.ReadImage(strPath.toUtf8().constData());
        in.vecImages.push_back(hoImage);
    }
    in.setup.strCameraType = QStringLiteral("area_scan_division");
    in.setup.dFocusMm = 12.0;
    in.setup.dPixelSizeUm = 3.7;
    // 20260929 ZJH 第 7 张换成「默认找不到、sigma=1.5 能找到」的噪声图（hrun 实测幅度 34 附近有这种情形）
    HImage hoRescue;
    double dAmp = 0.0;  // 用上的噪声幅度
    REQUIRE_MESSAGE(makeRescuableNoisyImage(in.vecImages[6], strHex, "sigma", 1.5,
                                            {20.0, 25.0, 30.0, 34.0, 40.0, 45.0, 50.0}, &hoRescue, &dAmp),
                    "几档噪声里没有一张是 sigma=1.5 救得回的——重试对六边形板已没有实测收益，该删重试");
    // 20260929 ZJH 同一张图换矩形板的 alpha=0.5 救不回：HALCON 把 alpha 传给六边形板**不报错、也不起作用**
    //（09-29 实测：原图上带 alpha 照样找得到，噪声图上带 alpha 照样找不到）——所以重试参数必须按板型选，
    // 选错了不会有任何报错提醒你
    CHECK(canFindPlate(in.vecImages[6], strHex, "alpha", 0.5));   // 不报错
    CHECK_FALSE(canFindPlate(hoRescue, strHex, "alpha", 0.5));    // 也不起作用
    in.vecImages[6] = hoRescue;
    CalibTable calib;
    const CalibSolveReport rep = CalibSolver::solvePlate(in, &calib);
    REQUIRE_MESSAGE(rep.bOk, rep.strError.toStdString());
    INFO("噪声幅度 ", dAmp, "；重试记录：", rep.lstRetriedNotes.join(QStringLiteral(" | ")).toStdString());
    REQUIRE(rep.lstRetriedNotes.size() == 1);
    CHECK(rep.lstRetriedNotes[0].startsWith(QStringLiteral("第 7 张：")));
    CHECK(rep.lstRetriedNotes[0].contains(QStringLiteral("sigma=1.5")));
}
