// 20260913 ZJH M5-T2 Q2：留出法校验与实物校验。
//
// 这一份要证明的只有一句话：**重投影误差不是精度**。
//
// 拟合残差是「考卷自己出的」成绩——参数越多它越小，哪怕在过拟合。Q1 已经从参数不确定度那一侧
// 给过一次证据（多项式重投影赢一个数量级、焦距不确定度输 28 倍）。这一份从另一侧给：
// 拿**没参与解算**的姿态去量，看读数偏多少。两条独立的路指向同一个结论，才敢写进验收单。
//
// 三组判据：
//   ① 留出误差 > 拟合残差。这是本文件的核心，也是「残差不是精度」最直接的形式。
//   ② 除式 vs 多项式的**留出**误差对照。残差上多项式必赢，留出上未必——这是过拟合的最终判据。
//   ③ 实物校验的算术与符号：偏差**带符号**（量偏大与量偏小是两种不同的问题），
//      且走精确档（两端各自映到世界），不用局部比例近似——那是循环论证。
#include <doctest/doctest.h>
#include "CalibSolver.h"
#include "PathExpand.h"
#include <QFileInfo>
#include <QString>
#include <cmath>

using namespace quartz::vision;
using namespace HalconCpp;

namespace {

QVector<HImage> loadCalibImages(int nCount) {
    QVector<HImage> vec;
    const QString strDir = quartz::abi::expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/calib"));
    for (int i = 1; i <= nCount; ++i) {
        const QString strPath = strDir + QStringLiteral("/calib_distorted_%1.png").arg(i, 2, 10, QLatin1Char('0'));
        REQUIRE_MESSAGE(QFileInfo::exists(strPath), strPath.toStdString());
        HImage hoImage;
        hoImage.ReadImage(strPath.toUtf8().constData());
        vec.push_back(hoImage);
    }
    return vec;
}

CalibPlateInput makeInput(int nImages, const QString& strType) {
    CalibPlateInput in;
    in.strPlateDescr = QStringLiteral("${HALCONROOT}/calib/caltab_100mm.descr");
    in.vecImages = loadCalibImages(nImages);
    in.setup.strCameraType = strType;
    in.setup.dFocusMm = 5.0;
    in.setup.dPixelSizeUm = 9.3;
    return in;
}

}   // namespace

// ============================================================================
// ① 留出误差 > 拟合残差
// ============================================================================
// 20260913 ZJH 18 张图，前 12 张解标定，后 6 张当从没见过的观测去量。测试图上的板位姿由
// vector_to_pose 现场解（内参固定用训练出来的那套）——生产时本来就只知道内参、不知道工件位姿，
// 所以这个划分与真实使用方式一致。
//
// 判据是「留出 > 拟合」。它**必然**成立，而这正是要点：既然必然，那就说明拟合残差系统性地
// 低估了真实误差，拿它当精度报给客户是不诚实的
TEST_CASE("留出法 ①: 留出误差大于拟合残差——重投影误差不是精度") {
    const CalibHoldoutResult r = CalibSolver::holdoutValidate(
        makeInput(18, QStringLiteral("area_scan_division")), 12);
    REQUIRE_MESSAGE(r.bOk, r.strError.toStdString());
    CHECK(r.nTrainPoses == 12);
    CHECK(r.nTestPoses == 6);
    CHECK(r.nTestPoints > 100);        // caltab_100mm 是 7×7=49 点，6 张应有近 300 个观测

    INFO("拟合残差 ", r.dFitRmsPx, " px；留出 RMS ", r.dHoldoutRmsPx, " px / ", r.dHoldoutRmsMm,
         " mm，最大 ", r.dHoldoutMaxPx, " px / ", r.dHoldoutMaxMm, " mm，共 ", r.nTestPoints, " 个点");
    // 实测（除式、12 训练 / 6 留出、294 个点）：拟合 0.3068 px；留出 0.4129 px / 0.1914 mm，
    // 最大 1.1396 px / 0.5337 mm。留出比拟合大 35%——拟合残差就是这样系统性地低估真实误差的
    CHECK(r.dHoldoutRmsPx > r.dFitRmsPx);
    // 物理误差是正数且有限——这一条挡的是「换算路径整条没跑通却报了个 0」
    CHECK(r.dHoldoutRmsMm > 0.0);
    CHECK(std::isfinite(r.dHoldoutRmsMm));
    CHECK(r.dHoldoutMaxMm >= r.dHoldoutRmsMm);
    CHECK(r.dHoldoutMaxPx >= r.dHoldoutRmsPx);
}

// ============================================================================
// ② 除式 vs 多项式的留出误差对照 —— 过拟合的最终判据
// ============================================================================
// 20260913 ZJH Q1 已经证明多项式在**残差**上赢一个数量级、在**参数不确定度**上输 28 倍。
// 那两个指标一个偏乐观、一个偏悲观，都不是「实际量起来差多少」。留出误差是。
// 这一条把三个数摆在一起，让「该选哪个模型」这件事有一个能写进文档的答案
TEST_CASE("留出法 ②: 除式与多项式的留出误差对照（选型的最终判据）") {
    const CalibHoldoutResult rDiv = CalibSolver::holdoutValidate(
        makeInput(18, QStringLiteral("area_scan_division")), 12);
    const CalibHoldoutResult rPoly = CalibSolver::holdoutValidate(
        makeInput(18, QStringLiteral("area_scan_polynomial")), 12);
    REQUIRE_MESSAGE(rDiv.bOk, rDiv.strError.toStdString());
    REQUIRE_MESSAGE(rPoly.bOk, rPoly.strError.toStdString());

    INFO("除式  ：拟合 ", rDiv.dFitRmsPx, " px → 留出 ", rDiv.dHoldoutRmsPx, " px / ",
         rDiv.dHoldoutRmsMm, " mm");
    INFO("多项式：拟合 ", rPoly.dFitRmsPx, " px → 留出 ", rPoly.dHoldoutRmsPx, " px / ",
         rPoly.dHoldoutRmsMm, " mm");
    // 两个模型各自都必须满足「留出 > 拟合」
    CHECK(rDiv.dHoldoutRmsPx > rDiv.dFitRmsPx);
    CHECK(rPoly.dHoldoutRmsPx > rPoly.dFitRmsPx);
    // 多项式在拟合上必赢（Q1 已实测 0.0398 vs 0.307 px），这里再确认一次，
    // 好让下面那条「留出上谁赢」的比较有对照意义
    CHECK(rPoly.dFitRmsPx < rDiv.dFitRmsPx);
    // ========================================================================
    // 20260913 ZJH **这就是选型问题的答案，也解开了 Q1 留下的那个悬念。**
    //
    // 实测（18 张图，12 训练 / 6 留出）：
    //   除式  ：拟合 0.3068  px → 留出 0.4129  px / 0.1914   mm
    //   多项式：拟合 0.0133  px → 留出 0.0165  px / 0.00762  mm  ← 好 25 倍
    //
    // Q1 量到多项式的**焦距**相对不确定度高达 312%（除式只有 11.3%），看着像过拟合；
    // 但留出误差说多项式在**实际量测**上好 25 倍。两者不矛盾：焦距这个**单个参数**确实没被
    // 单独约束住，可它与畸变系数强相关——「像素→世界」这个组合被约束得很好。
    // **单个参数的不确定度大 ≠ 预测不准。**
    //
    // 结论：选模型看**留出误差**。拟合残差偏乐观、单参数不确定度偏悲观，两个都会把选型带偏。
    // 门槛取 3 倍，实测 25 倍
    // ========================================================================
    CHECK(rPoly.dHoldoutRmsMm * 3.0 < rDiv.dHoldoutRmsMm);
    CHECK(std::isfinite(rPoly.dHoldoutRmsMm));
}

// 20260913 ZJH 训练集越大，留出误差应当越小（更多观测把内参约束得更紧）。
// 这条是结构性护栏：若留出集其实混进了训练图（划分写错），误差会与训练量脱钩
TEST_CASE("留出法 ②: 训练张数越多，留出误差越小") {
    const CalibHoldoutResult rFew = CalibSolver::holdoutValidate(
        makeInput(18, QStringLiteral("area_scan_division")), 4);
    const CalibHoldoutResult rMany = CalibSolver::holdoutValidate(
        makeInput(18, QStringLiteral("area_scan_division")), 14);
    REQUIRE_MESSAGE(rFew.bOk, rFew.strError.toStdString());
    REQUIRE_MESSAGE(rMany.bOk, rMany.strError.toStdString());
    INFO("训练 4 张 → 留出 ", rFew.dHoldoutRmsMm, " mm；训练 14 张 → 留出 ", rMany.dHoldoutRmsMm, " mm");
    // 实测 0.1899 mm → 0.1340 mm
    CHECK(rMany.dHoldoutRmsMm < rFew.dHoldoutRmsMm);
}

// 20260913 ZJH 划分参数的错误路径：训练张数不能少到解不动，也不能把图全吃光（那就没有留出集了）
TEST_CASE("留出法 ②: 划分参数非法时给得出原因") {
    const CalibPlateInput in = makeInput(6, QStringLiteral("area_scan_division"));
    CalibHoldoutResult r1 = CalibSolver::holdoutValidate(in, 2);   // 少于 kMinPoses
    CHECK_FALSE(r1.bOk);
    CHECK(r1.strError.contains(QStringLiteral("训练张数")));
    CalibHoldoutResult r2 = CalibSolver::holdoutValidate(in, 6);   // 一张都没留
    CHECK_FALSE(r2.bOk);
    CHECK(r2.strError.contains(QStringLiteral("训练张数")));
}

// ============================================================================
// ③ 实物校验
// ============================================================================
// 20260913 ZJH 这是现场验收签字用的那个数：拿一件已知尺寸的标准件量一下，报偏差多少。
// 先用比例标定把算术与**符号**钉死（合成数据，真值精确已知），再用真标定做一次往返自洽
TEST_CASE("实物校验 ③: 偏差带符号，且走精确档") {
    CalibTable calib;
    QString strErr;
    REQUIRE(calib.setScale(0.05, &strErr));        // 0.05 mm/px

    // 水平 200 px = 10 mm。标称也给 10 mm，偏差应当是 0
    CalibLengthCheck c1 = CalibSolver::verifyKnownLength(calib, 100.0, 100.0, 100.0, 300.0, 10.0);
    REQUIRE_MESSAGE(c1.bOk, c1.strError.toStdString());
    CHECK(c1.dMeasuredMm == doctest::Approx(10.0).epsilon(1e-9));
    CHECK(c1.dDeviationMm == doctest::Approx(0.0).epsilon(1e-9));

    // 20260913 ZJH 符号：标称 9.9 而实测 10.0 ⇒ 量**偏大**，偏差为正。
    // 取绝对值会把「偏大」与「偏小」这条线索抹掉，而它们指向完全不同的病因
    CalibLengthCheck c2 = CalibSolver::verifyKnownLength(calib, 100.0, 100.0, 100.0, 300.0, 9.9);
    REQUIRE(c2.bOk);
    CHECK(c2.dDeviationMm > 0.0);
    CHECK(c2.dDeviationMm == doctest::Approx(0.1).epsilon(1e-9));
    CHECK(c2.dRelative == doctest::Approx(0.1 / 9.9).epsilon(1e-9));

    CalibLengthCheck c3 = CalibSolver::verifyKnownLength(calib, 100.0, 100.0, 100.0, 300.0, 10.1);
    REQUIRE(c3.bOk);
    CHECK(c3.dDeviationMm < 0.0);                  // 量偏小

    // 错误路径
    const CalibTable empty;
    CHECK_FALSE(CalibSolver::verifyKnownLength(empty, 0, 0, 0, 100, 10.0).bOk);
    CHECK_FALSE(CalibSolver::verifyKnownLength(calib, 0, 0, 0, 100, 0.0).bOk);
    CHECK_FALSE(CalibSolver::verifyKnownLength(calib, 0, 0, 0, 100, -1.0).bOk);
}

// 20260913 ZJH 真标定上的往返自洽：取世界平面上两个相距 10 mm 的点，反投影成像素，
// 再拿这两个像素点去校验 10 mm。**这条走的是畸变模型的正反两条路**，
// 若哪一条与另一条不自洽（例如反投影漏了畸变），偏差会立刻显出来
TEST_CASE("实物校验 ③: 带畸变的真标定上正反自洽") {
    CalibTable calib;
    const CalibSolveReport rep = CalibSolver::solvePlate(
        makeInput(12, QStringLiteral("area_scan_polynomial")), &calib);
    REQUIRE_MESSAGE(rep.bOk, rep.strError.toStdString());

    double dRow1 = 0.0, dCol1 = 0.0, dRow2 = 0.0, dCol2 = 0.0;
    REQUIRE(calib.worldMmToPixel(-5.0, 0.0, &dRow1, &dCol1));
    REQUIRE(calib.worldMmToPixel(5.0, 0.0, &dRow2, &dCol2));
    const CalibLengthCheck c = CalibSolver::verifyKnownLength(calib, dRow1, dCol1, dRow2, dCol2, 10.0);
    REQUIRE_MESSAGE(c.bOk, c.strError.toStdString());
    INFO("像素 (", dRow1, ",", dCol1, ") → (", dRow2, ",", dCol2, ")；实测 ", c.dMeasuredMm,
         " mm，偏差 ", c.dDeviationMm * 1000.0, " µm");
    // 正反两条路自洽到亚微米：这两个像素点本来就是由 10 mm 反投影来的。实测偏差 7.8e-5 µm
    CHECK(std::fabs(c.dDeviationMm) < 1e-3);
}

// ============================================================================
// 20261012 ZJH Q6-T5 精度体检第 5 步（畸变与内参）：单张板图按**已有内参**现解位姿再回算
// ============================================================================
// 内参没变时它落在噪声水平；镜头被碰过、调过焦、换过时畸变对不上，读数成倍变大。
// 用多项式型号：它在这组 HALCON 自带图上的留出误差约 0.017 px（见上面 ② 的实测），单张也应在 0.05 px 以内
TEST_CASE("Q6-T5 plate reprojection: unchanged intrinsics at noise level, zeroed distortion blows up, errors explained") {
    const CalibPlateInput all = makeInput(18, QStringLiteral("area_scan_polynomial"));
    CalibPlateInput train = all;
    train.vecImages = all.vecImages.mid(0, 12);
    CalibTable calib;
    const CalibSolveReport rep = CalibSolver::solvePlate(train, &calib);
    REQUIRE_MESSAGE(rep.bOk, rep.strError.toStdString());
    const CalibPlateData plate = calib.plate();
    const QString strDescr = QStringLiteral("${HALCONROOT}/calib/caltab_100mm.descr");
    // ① 没参与解算的第 15 张，内参照用
    const CalibPlateReprojection r = CalibSolver::plateReprojection(plate, strDescr, all.vecImages[14]);
    REQUIRE_MESSAGE(r.bOk, r.strError.toStdString());
    INFO("reprojection ", r.dRmsPx, " px (max ", r.dMaxPx, "), ", r.dRmsMm, " mm, ", r.nPoints, " points");
    CHECK(r.nPoints == 49);          // caltab_100mm 是 7×7 个标记点
    CHECK(r.dRmsPx < 0.05);
    CHECK(r.dMaxPx >= r.dRmsPx);
    CHECK(r.dRmsMm > 0.0);
    CHECK(std::isfinite(r.dRmsMm));
    // ② 「镜头换了」：畸变系数清零（多项式型号数值部分第 1–5 位是 K1 K2 K3 P1 P2）
    CalibPlateData bad = plate;
    REQUIRE(bad.vecCamPar.size() >= 6);
    for (int i = 1; i <= 5; ++i) bad.vecCamPar[i] = 0.0;
    const CalibPlateReprojection rBad = CalibSolver::plateReprojection(bad, strDescr, all.vecImages[14]);
    REQUIRE_MESSAGE(rBad.bOk, rBad.strError.toStdString());
    INFO("zeroed distortion ", rBad.dRmsPx, " px");
    // 实测（第 15 张）：内参照用 0.0154 px（最大 0.032）；畸变清零 0.152 px，约 10 倍——位姿吸收掉了一部分，
    // 所以判据取「明显变大」的 5 倍，外加越过体检门槛
    CHECK(rBad.dRmsPx > 5.0 * r.dRmsPx);
    CHECK(rBad.dRmsPx > 0.08);       // 越过体检门槛（缺省 0.08 px）
    // ③ 错误路径：每条都说得出原因
    const CalibPlateData none;       // 没有板标定的内参
    const CalibPlateReprojection rNone = CalibSolver::plateReprojection(none, strDescr, all.vecImages[14]);
    CHECK_FALSE(rNone.bOk);
    CHECK(rNone.strError.contains(QStringLiteral("没有标定板标定的内参")));
    const CalibPlateReprojection rNoDescr = CalibSolver::plateReprojection(plate, QString(), all.vecImages[14]);
    CHECK_FALSE(rNoDescr.bOk);
    CHECK(rNoDescr.strError.contains(QStringLiteral("板描述文件")));
    HImage small; small.GenImageConst("byte", 100, 100);
    const CalibPlateReprojection rSmall = CalibSolver::plateReprojection(plate, strDescr, small);
    CHECK_FALSE(rSmall.bOk);
    CHECK(rSmall.strError.contains(QStringLiteral("图幅")));
    HImage flat; flat.GenImageConst("byte", plate.nImageWidth, plate.nImageHeight);
    const CalibPlateReprojection rFlat = CalibSolver::plateReprojection(plate, strDescr, flat);
    CHECK_FALSE(rFlat.bOk);
    CHECK(rFlat.strError.contains(QStringLiteral("没找到标定板")));
}
