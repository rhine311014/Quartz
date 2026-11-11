// 20260915 ZJH M5-T2：标定向导的非界面部分——三种模式各走一遍（"一次性驱动走通三种模式"的验收）、错误要说清、文件名约定
#include <doctest/doctest.h>
#include "CalibWizardLogic.h"
#include "PathExpand.h"
#include "Solution.h"     // 20261107 ZJH calibgrab：相机候选按方案算
#include "AsmCreate.h"    // 20261107 ZJH calibgrab：建一个对位（装配）工位（createAssemblyStation / defaultAssemblyDef）
#include "AsmTrunk.h"     // 20261107 ZJH calibgrab：位置工位名（positionStationName）
#include "CalibBoardSynth.h"   // 20261107 ZJH boards：合成的对称圆点 / 棋盘格板图（已知真值）
#include "CalibPlateFiles.h"   // 20261108 ZJH T3：内置板描述文件（22 个、写法映射、一句人话）
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRectF>          // 20261109 ZJH T4：遮挡块（像素矩形）
#include <QTemporaryDir>
#include <cmath>           // 20261109 ZJH T4：std::hypot
using namespace quartz::ui;
using namespace quartz::vision;
using namespace HalconCpp;

TEST_CASE("CalibWizardLogic: 文件名与像素距离") {
    CHECK(calibFileFor(QStringLiteral("工位1")) == "工位1.calib.json");
    CHECK(calibFileFor(QStringLiteral("a/b")) == "a_b.calib.json");
    CHECK(pixelDistance(0, 0, 3, 4) == doctest::Approx(5.0));
    CHECK(calibWizardModeName(CalibWizardMode::Plate) == "标定板");
}

// 20261111 ZJH P4（每台相机各自一份标定）：文件名约定——主相机沿用老名字（老方案 / 改名 / 撤销备份都不用变），其余相机 <工位>.<相机>.calib.json
TEST_CASE("CalibWizardLogic P4: 每台相机各自一份标定文件——主相机（空）= 老文件名，其余 = <工位>.<相机>.calib.json，路径分隔符换下划线，不同相机不同文件") {
    CHECK(calibFileFor(QStringLiteral("工位1"), QString()) == calibFileFor(QStringLiteral("工位1")));   // 主相机：与老接口逐字相同
    CHECK(calibFileFor(QStringLiteral("工位1"), QStringLiteral("  ")) == QStringLiteral("工位1.calib.json"));   // 只有空白也算主相机
    CHECK(calibFileFor(QStringLiteral("工位1"), QStringLiteral("CamB")) == QStringLiteral("工位1.CamB.calib.json"));
    CHECK(calibFileFor(QStringLiteral("a/b"), QStringLiteral("c\\d")) == QStringLiteral("a_b.c_d.calib.json"));   // 两边的分隔符都换
    CHECK(calibFileFor(QStringLiteral("工位1"), QStringLiteral("CamB")) != calibFileFor(QStringLiteral("工位1"), QStringLiteral("CamC")));   // 不同相机不同文件
    CHECK(calibFileFor(QStringLiteral("工位1"), QStringLiteral("CamB")) != calibFileFor(QStringLiteral("工位1")));                           // 且不撞主相机那份
}

// 20261111 ZJH P4 评审 m4：相机名里 Windows 文件名不许的字符一律换成下划线（冒号在 NTFS 上会写进备用数据流）
TEST_CASE("CalibWizardLogic P4 评审 m4: 相机名里的 < > : \" / \\ | ? * 都换成下划线，写不出备用数据流") {
    CHECK(calibFileFor(QStringLiteral("站"), QStringLiteral("a:b*c?d\"e<f>g|h")) == QStringLiteral("站.a_b_c_d_e_f_g_h.calib.json"));
    CHECK_FALSE(calibFileFor(QStringLiteral("站"), QStringLiteral("cam:1")).contains(QLatin1Char(':')));
}

// 20261111 ZJH P4：向导底图——从调机图这一帧（带同组其它相机的帧）里挑这台相机的；对不上退回原帧并置 *pbFallback
TEST_CASE("CalibWizardLogic P4: 向导底图按相机挑——主帧就是它用主帧、同组里挑它、没有它的图退回原帧并说明、来源不明的单帧照用但提示、没帧 / 没指定原样") {
    const auto fnFrame = [](const QString& strCam) {
        auto p = std::make_shared<quartz::abi::Frame>();
        p->strCamera = strCam;
        return std::const_pointer_cast<const quartz::abi::Frame>(p);
    };
    bool bFb = true;
    // 20261111 ZJH 没帧 / 没指定相机：原样、不算回退
    CHECK(calibFrameOfCamera(quartz::abi::FramePtr(), QStringLiteral("CamB"), &bFb) == nullptr);
    CHECK_FALSE(bFb);
    const quartz::abi::FramePtr pA = fnFrame(QStringLiteral("CamA"));
    CHECK(calibFrameOfCamera(pA, QString(), &bFb) == pA);
    CHECK_FALSE(bFb);
    // 20261111 ZJH 主帧就是它
    CHECK(calibFrameOfCamera(pA, QStringLiteral("CamA"), &bFb) == pA);
    CHECK_FALSE(bFb);
    // 20261111 ZJH 同组里挑它
    auto pMain = std::make_shared<quartz::abi::Frame>();
    pMain->strCamera = QStringLiteral("CamA");
    const quartz::abi::FramePtr pPeerB = fnFrame(QStringLiteral("CamB"));
    pMain->vecPeers.push_back(pPeerB);
    const quartz::abi::FramePtr pGroup = pMain;
    CHECK(calibFrameOfCamera(pGroup, QStringLiteral("CamB"), &bFb) == pPeerB);
    CHECK_FALSE(bFb);
    // 20261111 ZJH 这一轮没有 CamC 的图：退回原帧、置回退标志
    CHECK(calibFrameOfCamera(pGroup, QStringLiteral("CamC"), &bFb) == pGroup);
    CHECK(bFb);
    // 20261111 ZJH 评审 I4：来源不明的单帧（盘上的图，没有相机名）：照用（不拦），但置回退标志——向导里要明说底图不是这台相机的
    const quartz::abi::FramePtr pDisk = fnFrame(QString());
    CHECK(calibFrameOfCamera(pDisk, QStringLiteral("CamB"), &bFb) == pDisk);
    CHECK(bFb);
}

// 20261111 ZJH 评审 I4 / T7：板模式第 ④ 步实物校验校的是**刚解出的内参层**。已有映射层时，合成后的运行时标定可能 hasScale 为假
// （映射基于旧内参去畸变、内参已换），拿它校会报「没有标定」；只含内参层的表（向导的 tblFocus）一定校得了
TEST_CASE("CalibWizardLogic 评审 T7: 实物校验——合成后的运行时标定因映射过期不可用时，只含内参层的表仍校得了（向导板模式据此校内参层）") {
    CalibPlateData plate;
    plate.strCameraType = QStringLiteral("area_scan_division");
    plate.vecCamPar = {0.008, -1000.0, 7.4e-6, 7.4e-6, 326.0, 247.0, 652.0, 494.0};
    plate.vecPose = {0.0, 0.0, 0.3, 0.0, 0.0, 0.0, 0.0};
    plate.nImageWidth = 652; plate.nImageHeight = 494; plate.nPoseCount = 9;
    CalibTable t;
    QString strErr;
    REQUIRE(t.setPlate(plate, &strErr));
    REQUIRE_MESSAGE(t.setScaleXY(0.2775, 0.2775, &strErr, true), strErr.toStdString());   // 映射基于去畸变像素
    CalibPlateData plate2 = plate;
    plate2.vecCamPar[1] = -1500.0;                                                          // 新板标定把内参换了 → 旧映射过期
    REQUIRE(t.setPlate(plate2, &strErr));
    REQUIRE(t.mappingStale());
    REQUIRE_FALSE(t.hasScale());
    const CalibLengthCheck cFull = CalibSolver::verifyKnownLength(t, 100.0, 100.0, 100.0, 300.0, 55.0);
    CHECK_FALSE(cFull.bOk);   // 校合成表：没有标定（就是评审说的症状）
    CalibTable tblFocus;      // 向导的做法：只取内参层
    REQUIRE(tblFocus.replaceLayerFrom(CalibLayer::Intrinsics, t, nullptr));
    CHECK(tblFocus.hasScale());
    const CalibLengthCheck cFocus = CalibSolver::verifyKnownLength(tblFocus, 100.0, 100.0, 100.0, 300.0, 55.0);
    CHECK_MESSAGE(cFocus.bOk, cFocus.strError.toStdString());
    CHECK(cFocus.dMeasuredMm > 0.0);
}

TEST_CASE("CalibWizardLogic: 比例模式——已知 10 mm 占 100 px → 0.1 mm/px；输入不合法要说清") {
    CalibWizardInput in;
    in.mode = CalibWizardMode::Scale;
    in.dKnownLengthMm = 10.0;
    in.dPixelLength = 100.0;
    CalibTable table;
    const CalibWizardOutcome out = solveWizard(in, &table);
    REQUIRE(out.bOk);
    CHECK(table.mode() == CalibMode::Scale);
    CHECK(table.mmPerPixel() == doctest::Approx(0.1));
    CHECK(out.lstSummary.size() >= 2);
    CHECK(out.lstSummary[1].contains("0.1"));
    in.dPixelLength = 0.0;
    const CalibWizardOutcome bad = solveWizard(in, &table);
    CHECK_FALSE(bad.bOk);
    CHECK(bad.strError.contains("像素长度"));
}

// 20261111 ZJH P1：比例标定「直接填像素当量」——X / Y 分开填，不用已知长度与像素长度
TEST_CASE("CalibWizardLogic: P1 手填像素当量——X / Y 分开；X = Y 与量长度得到的同一个模型；输入不合法要点名是哪一个") {
    CalibWizardInput in;
    in.mode = CalibWizardMode::Scale;
    in.bScaleDirect = true;           // 直接填：已知长度 / 像素长度这两项不看（缺省 0 也不报错）
    in.dPixelEqXMm = 0.05;
    in.dPixelEqYMm = 0.02;
    CalibTable table;
    const CalibWizardOutcome out = solveWizard(in, &table);
    REQUIRE_MESSAGE(out.bOk, out.strError.toStdString());
    CHECK(table.mode() == CalibMode::Scale);
    CHECK(table.scaleX() == 0.05);
    CHECK(table.scaleY() == 0.02);
    REQUIRE(out.lstSummary.size() >= 2);
    CHECK(out.lstSummary[1].contains(QStringLiteral("0.05")));      // 比例那一行把 X、Y 都写出来
    CHECK(out.lstSummary[1].contains(QStringLiteral("0.02")));
    double dX = 0.0, dY = 0.0;
    REQUIRE(table.pixelToWorldMm(200.0, 100.0, &dX, &dY));
    CHECK(dX == doctest::Approx(5.0));
    CHECK(dY == doctest::Approx(4.0));
    // X = Y：与「已知 10 mm 占 100 px」量出来的 0.1 mm/px 是同一个模型
    CalibWizardInput same;
    same.mode = CalibWizardMode::Scale;
    same.bScaleDirect = true;
    same.dPixelEqXMm = 0.1;
    same.dPixelEqYMm = 0.1;
    CalibTable tSame;
    REQUIRE(solveWizard(same, &tSame).bOk);
    CalibWizardInput measured;
    measured.mode = CalibWizardMode::Scale;
    measured.dKnownLengthMm = 10.0;
    measured.dPixelLength = 100.0;
    CalibTable tMeasured;
    REQUIRE(solveWizard(measured, &tMeasured).bOk);
    CHECK(tSame.scaleX() == tMeasured.scaleX());
    CHECK(tSame.scaleY() == tMeasured.scaleY());
    CHECK(tSame.mmPerPixel() == tMeasured.mmPerPixel());
    // 不合法：点名是 X 还是 Y
    CalibWizardInput bad = in;
    bad.dPixelEqXMm = 0.0;
    const CalibWizardOutcome badX = solveWizard(bad, &table);
    CHECK_FALSE(badX.bOk);
    CHECK(badX.strError.contains(QStringLiteral("X")));
    bad = in;
    bad.dPixelEqYMm = -1.0;
    const CalibWizardOutcome badY = solveWizard(bad, &table);
    CHECK_FALSE(badY.bOk);
    CHECK(badY.strError.contains(QStringLiteral("Y")));
    bad = in;
    bad.dPixelEqYMm = std::nan("");
    CHECK_FALSE(solveWizard(bad, &table).bOk);
}

// ============================================================================
// 20261111 ZJH P2：两层共存——向导求解只换自己那一层（pOut 里已有的另一层原样保留）
// ============================================================================
namespace {
// 20261111 ZJH 一份「已有标定」：内参层（合成的除式畸变相机）+ 映射层（比例 X 0.05 / Y 0.02）
CalibTable existingBothLayers() {
    CalibPlateData plate;
    plate.strCameraType = QStringLiteral("area_scan_division");
    plate.vecCamPar = {0.008, -1000.0, 7.4e-6, 7.4e-6, 326.0, 247.0, 652.0, 494.0};
    plate.vecPose   = {0.0, 0.0, 0.3, 0.0, 0.0, 0.0, 0.0};
    plate.nImageWidth = 652;
    plate.nImageHeight = 494;
    plate.nPoseCount = 7;
    CalibTable t;
    QString strErr;
    REQUIRE_MESSAGE(t.setPlate(plate, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(t.setScaleXY(0.05, 0.02, &strErr), strErr.toStdString());
    return t;
}
}   // namespace

TEST_CASE("CalibWizardLogic: P2 做比例 / 九点只换映射层、内参层原样；做标定板只换内参层、映射层原样") {
    const CalibTable base = existingBothLayers();
    {   // ---- 手填像素当量：映射层换成新的 X / Y，内参层不动 ----
        CalibTable t = base;
        CalibWizardInput in;
        in.mode = CalibWizardMode::Scale;
        in.bScaleDirect = true;
        in.dPixelEqXMm = 0.03; in.dPixelEqYMm = 0.04;
        REQUIRE(solveWizard(in, &t).bOk);
        CHECK(t.hasIntrinsics());
        CHECK(t.plate().vecCamPar == base.plate().vecCamPar);
        CHECK(t.plate().nPoseCount == 7);
        CHECK(t.mappingMode() == CalibMode::Scale);
        CHECK(t.scaleX() == 0.03);
        CHECK(t.scaleY() == 0.04);
    }
    {   // ---- 量已知长度（比例）----
        CalibTable t = base;
        CalibWizardInput in;
        in.mode = CalibWizardMode::Scale;
        in.dKnownLengthMm = 10.0; in.dPixelLength = 100.0;
        REQUIRE(solveWizard(in, &t).bOk);
        CHECK(t.hasIntrinsics());
        CHECK(t.plate().vecCamPar == base.plate().vecCamPar);
        CHECK(t.scaleX() == 0.1);
        CHECK(t.scaleY() == 0.1);
    }
    {   // ---- 九点 ----
        CalibTable t = base;
        CalibWizardInput in;
        in.mode = CalibWizardMode::NPoint;
        for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) {
            CalibPointPair p;
            p.dRow = 100.0 + r * 120.0; p.dCol = 150.0 + c * 120.0;
            p.dXMm = p.dCol * 0.02; p.dYMm = p.dRow * 0.02;
            in.vecPoints.push_back(p);
        }
        REQUIRE(solveWizard(in, &t).bOk);
        CHECK(t.hasIntrinsics());
        CHECK(t.plate().vecCamPar == base.plate().vecCamPar);
        CHECK(t.mappingMode() == CalibMode::NPoint);
        CHECK(t.points().size() == 9);
    }
    {   // ---- 求解失败：两层都原样（不留半套）----
        CalibTable t = base;
        CalibWizardInput in;
        in.mode = CalibWizardMode::Scale;
        in.bScaleDirect = true;
        in.dPixelEqXMm = 0.0; in.dPixelEqYMm = 0.04;
        CHECK_FALSE(solveWizard(in, &t).bOk);
        CHECK(t.hasIntrinsics());
        CHECK(t.scaleX() == 0.05);
        CHECK(t.scaleY() == 0.02);
    }
    {   // ---- 标定板（HALCON 自带的 calib_distorted 图）：换内参层，映射层原样 ----
        const QString strDir = quartz::abi::expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/calib"));
        CalibWizardInput in;
        in.mode = CalibWizardMode::Plate;
        in.strPlateDescr = QStringLiteral("${HALCONROOT}/calib/caltab_100mm.descr");
        for (int i = 1; i <= 4; ++i) {
            const QString strPath = strDir + QStringLiteral("/calib_distorted_%1.png").arg(i, 2, 10, QLatin1Char('0'));
            REQUIRE_MESSAGE(QFileInfo::exists(strPath), strPath.toStdString());
            in.lstImagePaths << strPath;
        }
        in.setup.strCameraType = QStringLiteral("area_scan_polynomial");
        in.setup.dFocusMm = 5.0;
        in.setup.dPixelSizeUm = 9.3;
        CalibTable t;
        QString strErr;
        REQUIRE(t.setScaleXY(0.05, 0.02, &strErr));      // 只有映射层的已有标定（基于原始像素）
        const CalibWizardOutcome out = solveWizard(in, &t);
        REQUIRE_MESSAGE(out.bOk, out.strError.toStdString());
        CHECK(t.hasIntrinsics());
        CHECK(t.plate().strCameraType == QStringLiteral("area_scan_polynomial"));
        CHECK(t.intrinsicsResidual().valid());           // 板标定的重投影残差归内参层
        REQUIRE(!out.lstSummary.isEmpty());
        CHECK(out.lstSummary.at(0).contains(QStringLiteral("plate")));   // 摘要说的是刚解的内参层（主层是映射层，但摘要不能说成比例）
        CHECK(t.hasMapping());                           // 映射层还在
        CHECK(t.scaleX() == 0.05);
        CHECK(t.scaleY() == 0.02);
    }
}

// 20261111 ZJH P3：已有内参层时，向导做比例 / 九点自动在「去畸变后的像素」上建立映射（记基于去畸变像素 + 内参指纹）；
// 再做标定板换了内参，原来那份映射就过期，摘要里明说要重做
TEST_CASE("CalibWizardLogic: P3 有内参层时做比例 / 九点叠用内参去畸变；换了内参映射过期并在摘要与层说明里明说") {
    CalibTable base = existingBothLayers();
    base.clearMapping();                                   // 已有标定：只有内参层（κ = −1000）
    REQUIRE(base.hasIntrinsics());
    CalibTable truth = base;                               // 地面真值：板标定的精确映射
    {   // ---- 手填像素当量 ----
        CalibTable t = base;
        CalibWizardInput in;
        in.mode = CalibWizardMode::Scale;
        in.bScaleDirect = true;
        in.dPixelEqXMm = 0.2775; in.dPixelEqYMm = 0.2775;
        REQUIRE(solveWizard(in, &t).bOk);
        CHECK(t.mappingBasis() == CalibMapBasis::Undistorted);
        CHECK(t.mappingIntrinsicsFp() == base.intrinsicsFingerprint());
        CHECK(t.hasScale());
        CHECK(t.nonlinear());                              // 叠用：含畸变校正
    }
    {   // ---- 量已知长度（比例）：同样叠用 ----
        CalibTable t = base;
        CalibWizardInput in;
        in.mode = CalibWizardMode::Scale;
        in.dKnownLengthMm = 27.75; in.dPixelLength = 100.0;
        REQUIRE(solveWizard(in, &t).bOk);
        CHECK(t.mappingBasis() == CalibMapBasis::Undistorted);
    }
    CalibTable t = base;
    {   // ---- 九点：点对的像素是原始像素，世界坐标由板标定真值给 ----
        CalibWizardInput in;
        in.mode = CalibWizardMode::NPoint;
        for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) {
            CalibPointPair p;
            p.dRow = 40.0 + r * 207.0; p.dCol = 50.0 + c * 276.0;
            REQUIRE(truth.pixelToWorldMm(p.dRow, p.dCol, &p.dXMm, &p.dYMm));
            in.vecPoints.push_back(p);
        }
        const CalibWizardOutcome out = solveWizard(in, &t);
        REQUIRE_MESSAGE(out.bOk, out.strError.toStdString());
        CHECK(t.mappingBasis() == CalibMapBasis::Undistorted);
        CHECK(t.mapResidual().dRmsMm < 1e-6);              // 叠用：残差只剩数值噪声
        double dX = 0.0, dY = 0.0, dTx = 0.0, dTy = 0.0;
        REQUIRE(t.pixelToWorldMm(5.0, 640.0, &dX, &dY));    // 画面角上（离标定点远、畸变大）
        REQUIRE(truth.pixelToWorldMm(5.0, 640.0, &dTx, &dTy));
        CHECK(std::hypot(dX - dTx, dY - dTy) < 1e-4);
        // 层说明：映射层写明基于去畸变像素、与内参叠用
        const QStringList lstLayers = calibLayerLines(t);
        REQUIRE(lstLayers.size() == 2);
        CHECK(lstLayers.at(1).contains(QStringLiteral("基于去畸变像素")));
        CHECK(lstLayers.at(1).contains(QStringLiteral("叠用")));
        // 摘要里两层都有时补每层一行
        bool bHasLayerBlock = false;
        for (const QString& s : out.lstSummary) if (s.contains(QStringLiteral("两层共存"))) bHasLayerBlock = true;
        CHECK(bHasLayerBlock);
        // 实物校验（向导第 ④ 步）：量一段已知长度，走的是叠用后的点级映射——与真值一致
        double dX1 = 0.0, dY1 = 0.0, dX2 = 0.0, dY2 = 0.0;
        REQUIRE(truth.pixelToWorldMm(10.0, 10.0, &dX1, &dY1));
        REQUIRE(truth.pixelToWorldMm(10.0, 600.0, &dX2, &dY2));
        const double dNominal = std::hypot(dX2 - dX1, dY2 - dY1);
        const CalibLengthCheck chk = CalibSolver::verifyKnownLength(t, 10.0, 10.0, 10.0, 600.0, dNominal);
        REQUIRE(chk.bOk);
        CHECK(std::fabs(chk.dDeviationMm) < 1e-4);
    }
    {   // ---- 再做标定板（换内参）：映射过期，摘要 / 层说明 / 方案文案都明说「内参变了，映射要重做」----
        const QString strDir = quartz::abi::expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/calib"));
        CalibWizardInput in;
        in.mode = CalibWizardMode::Plate;
        in.strPlateDescr = QStringLiteral("${HALCONROOT}/calib/caltab_100mm.descr");
        for (int i = 1; i <= 4; ++i) {
            const QString strPath = strDir + QStringLiteral("/calib_distorted_%1.png").arg(i, 2, 10, QLatin1Char('0'));
            REQUIRE_MESSAGE(QFileInfo::exists(strPath), strPath.toStdString());
            in.lstImagePaths << strPath;
        }
        in.setup.strCameraType = QStringLiteral("area_scan_polynomial");
        in.setup.dFocusMm = 5.0;
        in.setup.dPixelSizeUm = 9.3;
        CalibTable tBefore = t;
        const QString strPlan = calibPlanText(tBefore, CalibWizardMode::Plate);
        CHECK(strPlan.contains(QStringLiteral("内参一换它就要重做")));   // 做之前就提醒
        const CalibWizardOutcome out = solveWizard(in, &t);
        REQUIRE_MESSAGE(out.bOk, out.strError.toStdString());
        CHECK(t.mappingStale());
        CHECK_FALSE(t.hasScale());
        bool bHasWarn = false;
        for (const QString& s : out.lstSummary) if (s.contains(QStringLiteral("内参变了，映射要重做"))) bHasWarn = true;
        CHECK(bHasWarn);
        CHECK(calibLayerLines(t).at(1).contains(QStringLiteral("内参变了，映射要重做")));
    }
}

TEST_CASE("CalibWizardLogic: P2 已有标定的层说明与「这次会替换哪层、保留哪层」那一句") {
    const CalibTable both = existingBothLayers();
    const QStringList lstBoth = calibLayerLines(both);
    REQUIRE(lstBoth.size() == 2);
    CHECK(lstBoth.at(0).contains(QStringLiteral("内参层")));
    CHECK(lstBoth.at(0).contains(QStringLiteral("area_scan_division")));
    CHECK(lstBoth.at(0).contains(QStringLiteral("7")));               // 7 张姿态
    CHECK(lstBoth.at(1).contains(QStringLiteral("映射层")));
    CHECK(lstBoth.at(1).contains(QStringLiteral("0.05")));
    CHECK(lstBoth.at(1).contains(QStringLiteral("0.02")));
    CHECK(lstBoth.at(1).contains(QStringLiteral("没有和内参叠用")));  // 映射是基于原始像素做的（P2 阶段 setScaleXY 缺省）
    const QStringList lstNone = calibLayerLines(CalibTable());
    REQUIRE(lstNone.size() == 2);
    CHECK(lstNone.at(0).contains(QStringLiteral("无")));
    CHECK(lstNone.at(1).contains(QStringLiteral("无")));

    // 这次选什么，替换什么、保留什么
    const QString strScale = calibPlanText(both, CalibWizardMode::Scale);
    CHECK(strScale.contains(QStringLiteral("替换映射层")));
    CHECK(strScale.contains(QStringLiteral("保留内参层")));
    const QString strNPoint = calibPlanText(both, CalibWizardMode::NPoint);
    CHECK(strNPoint.contains(QStringLiteral("替换映射层")));
    CHECK(strNPoint.contains(QStringLiteral("保留内参层")));
    for (CalibWizardMode m : {CalibWizardMode::Plate, CalibWizardMode::CodedBoard, CalibWizardMode::GridBoard}) {
        const QString strBoard = calibPlanText(both, m);
        CHECK(strBoard.contains(QStringLiteral("替换内参层")));
        CHECK(strBoard.contains(QStringLiteral("保留映射层")));
    }
    // 只有映射层、选比例：没有内参层可保留，只说替换映射层
    CalibTable mapOnly;
    QString strErr;
    REQUIRE(mapOnly.setScale(0.01, &strErr));
    const QString strMapOnly = calibPlanText(mapOnly, CalibWizardMode::Scale);
    CHECK(strMapOnly.contains(QStringLiteral("替换映射层")));
    CHECK_FALSE(strMapOnly.contains(QStringLiteral("保留内参层")));
    // 什么都没有：新建
    CHECK(calibPlanText(CalibTable(), CalibWizardMode::NPoint).contains(QStringLiteral("新建")));
}

TEST_CASE("CalibWizardLogic: 九点模式——合成仿射点对解出比例；点数不够要说清") {
    CalibWizardInput in;
    in.mode = CalibWizardMode::NPoint;
    // 世界 = 0.02 mm/px 的纯缩放 + 平移：X ∥ col，Y ∥ row（ICalibView 的口径）
    for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) {
        CalibPointPair p;
        p.dRow = 100.0 + r * 200.0; p.dCol = 150.0 + c * 200.0;
        p.dXMm = p.dCol * 0.02 + 5.0; p.dYMm = p.dRow * 0.02 - 3.0;
        in.vecPoints.push_back(p);
    }
    CalibTable table;
    const CalibWizardOutcome out = solveWizard(in, &table);
    REQUIRE(out.bOk);
    CHECK(table.mode() == CalibMode::NPoint);
    CHECK(table.mmPerPixel() == doctest::Approx(0.02).epsilon(1e-6));
    CHECK(table.residual().valid());
    CHECK(table.residual().dRmsPx < 1e-6);
    double dX = 0, dY = 0;
    REQUIRE(table.pixelToWorldMm(300.0, 350.0, &dX, &dY));
    CHECK(dX == doctest::Approx(350.0 * 0.02 + 5.0));
    CHECK(dY == doctest::Approx(300.0 * 0.02 - 3.0));
    CalibWizardInput few = in;
    few.vecPoints.resize(2);
    CHECK_FALSE(solveWizard(few, &table).bOk);
    CHECK(solveWizard(few, &table).strError.contains("至少要 3 对"));
    few.bProjective = true;
    few.vecPoints = in.vecPoints; few.vecPoints.resize(3);
    CHECK(solveWizard(few, &table).strError.contains("至少要 4 对"));
}

TEST_CASE("CalibWizardLogic: 标定板模式——HALCON 自带的 calib_distorted 图 4 张跑通；缺图/缺板要说清") {
    const QString strDir = quartz::abi::expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/calib"));
    CalibWizardInput in;
    in.mode = CalibWizardMode::Plate;
    in.strPlateDescr = QStringLiteral("${HALCONROOT}/calib/caltab_100mm.descr");
    for (int i = 1; i <= 4; ++i) {
        const QString strPath = strDir + QStringLiteral("/calib_distorted_%1.png").arg(i, 2, 10, QLatin1Char('0'));
        REQUIRE_MESSAGE(QFileInfo::exists(strPath), strPath.toStdString());   // 示例图缺失要响亮地失败（同 TestCalibSolver 的纪律）
        in.lstImagePaths << strPath;
    }
    in.setup.strCameraType = QStringLiteral("area_scan_polynomial");
    in.setup.dFocusMm = 5.0;        // 抄自 MVTec 例程 calibrate_cameras_precision.hdev 的起始值（同 TestCalibSolver）
    in.setup.dPixelSizeUm = 9.3;
    CalibTable table;
    const CalibWizardOutcome out = solveWizard(in, &table);
    REQUIRE_MESSAGE(out.bOk, out.strError.toStdString());
    CHECK(table.mode() == CalibMode::Plate);
    CHECK(out.report.nUsedPoses >= 3);
    CHECK(table.nonlinear());
    CHECK(table.mmPerPixel() > 0.0);
    bool bHasQuality = false;
    for (const QString& s : out.lstSummary) if (s.startsWith(QStringLiteral("检出标定板"))) bHasQuality = true;
    CHECK(bHasQuality);
    CalibWizardInput missing = in;
    missing.lstImagePaths[1] = strDir + QStringLiteral("/no_such_image.png");
    const CalibWizardOutcome bad = solveWizard(missing, &table);
    CHECK_FALSE(bad.bOk);
    CHECK(bad.strError.contains("no_such_image"));
    CalibWizardInput noDescr = in;
    noDescr.strPlateDescr = QStringLiteral("${HALCONROOT}/calib/no_such_plate.descr");
    CHECK(solveWizard(noDescr, &table).strError.contains("不存在"));
    CalibWizardInput two = in;
    two.lstImagePaths.resize(2);
    CHECK(solveWizard(two, &table).strError.contains("至少要 3 张"));
}

// ============================================================================
// 20260929 ZJH 讲义精读 P1 段 5：编码棋盘格模式、测量面高度、失败原因与有损格式提示接进向导
// ============================================================================
namespace {
// 20260929 ZJH 编码板实拍图（与 TestCalibCodedSolve 同一张），从 exe 目录往上找 tests_data
QString codedBoardImagePath() {
    QDir dir(QCoreApplication::applicationDirPath());
    // 20260929 ZJH 最多往上找 6 层
    for (int i = 0; i < 6; ++i) {
        const QString strTry = dir.absoluteFilePath(QStringLiteral("tests_data/calib/coded_board_01.png"));
        if (QFileInfo::exists(strTry)) return strTry;
        if (!dir.cdUp()) break;
    }
    return QString();  // 没找到
}

// 20260929 ZJH 四角点投影变换出「另一个位姿」（与 TestCalibCodedSolve 的 warpPose 同一做法）
HImage warpView(const HImage& hoSrc, double dTiltTop, double dTiltBottom, double dShear) {
    Hlong nW = 0, nH = 0;
    hoSrc.GetImageSize(&nW, &nH);
    const double dW = static_cast<double>(nW), dH = static_cast<double>(nH);
    const double arrSrcR[4] = {0.0, 0.0, dH - 1, dH - 1};
    const double arrSrcC[4] = {0.0, dW - 1, dW - 1, 0.0};
    const double arrDstC[4] = {dW * dTiltTop, dW * (1.0 - dTiltTop) - 1,
                               dW * (1.0 - dTiltBottom) - 1 + dW * dShear, dW * dTiltBottom + dW * dShear};
    HTuple htPr, htPc, htQr, htQc, htOne;
    // 20260929 ZJH 四个角点逐个装进对应表
    for (int i = 0; i < 4; ++i) {
        htPr.Append(HTuple(arrSrcR[i])); htPc.Append(HTuple(arrSrcC[i]));
        htQr.Append(HTuple(arrSrcR[i])); htQc.Append(HTuple(arrDstC[i]));
        htOne.Append(HTuple(1.0));
    }
    HHomMat2D hoMat;
    hoMat.HomVectorToProjHomMat2d(htPr, htPc, htOne, htQr, htQc, htOne, "normalized_dlt");
    return hoSrc.ProjectiveTransImage(hoMat, "bilinear", "false", "false");
}
}   // namespace

TEST_CASE("CalibWizardLogic: 编码棋盘格模式——合成多姿态图走通向导；格距不合法要说清；板厚工件高接得进去") {
    const QString strSrc = codedBoardImagePath();
    REQUIRE_MESSAGE(!strSrc.isEmpty(), "找不到 tests_data/calib/coded_board_01.png");
    HImage hoSrc;
    hoSrc.ReadImage(strSrc.toUtf8().constData());
    // 20260929 ZJH 五个合成姿态写成文件——向导吃的是路径
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const HImage arrViews[5] = {hoSrc, warpView(hoSrc, 0.06, 0.00, 0.00), warpView(hoSrc, 0.00, 0.06, 0.00),
                                warpView(hoSrc, 0.04, 0.00, 0.03), warpView(hoSrc, 0.00, 0.04, -0.03)};
    CalibWizardInput in;
    in.mode = CalibWizardMode::CodedBoard;
    // 20260929 ZJH 逐张写 PNG（无损）
    for (int i = 0; i < 5; ++i) {
        const QString strPath = tmp.filePath(QStringLiteral("view_%1.png").arg(i));
        arrViews[i].WriteImage("png", 0, strPath.toUtf8().constData());
        in.lstImagePaths << strPath;
    }
    in.dCellPitchMm = 1.0;                                   // 这块板是 1 mm（用户 09-13 确认）
    in.setup.strCameraType = QStringLiteral("area_scan_division");
    in.setup.dFocusMm = 25.0;                                // 与 TestCalibCodedSolve 同一组起始值
    in.setup.dPixelSizeUm = 3.45;
    in.dPlateThicknessMm = 1.0;                              // 板厚 1 mm、工件高 4 mm ⇒ 被测面比板面高 3 mm
    in.dPartHeightMm = 4.0;
    CalibTable table;
    const CalibWizardOutcome out = solveWizard(in, &table);
    REQUIRE_MESSAGE(out.bOk, out.strError.toStdString());
    CHECK(calibWizardModeName(CalibWizardMode::CodedBoard) == "编码棋盘格");
    CHECK(table.mode() == CalibMode::Plate);
    CHECK(table.plate().strPlateDescr.contains(QStringLiteral("编码棋盘格")));
    CHECK(table.note().contains(QStringLiteral("测量面比板面高 3 mm")));   // 板厚 / 工件高真的传到了求解器
    CHECK(out.report.quality.eBoard == CalibBoardKind::CodedChecker);
    bool bHasDetect = false;  // 摘要里有没有「检出标定板」那行（说明求解报告接上了）
    for (const QString& s : out.lstSummary) if (s.startsWith(QStringLiteral("检出标定板"))) bHasDetect = true;
    CHECK(bHasDetect);

    // 20260929 ZJH 格距 0 与图太少都要说清
    CalibWizardInput badPitch = in;
    badPitch.dCellPitchMm = 0.0;
    CHECK(solveWizard(badPitch, &table).strError.contains(QStringLiteral("格距")));
    CalibWizardInput two = in;
    two.lstImagePaths.resize(2);
    CHECK(solveWizard(two, &table).strError.contains(QStringLiteral("至少要 3 张")));
}

TEST_CASE("CalibWizardLogic: 标定板模式——没检出的图带原因；JPG 给出无压缩格式的建议") {
    // 20260929 ZJH 纯函数：扩展名判有损，不分大小写，列出是第几张
    CHECK(calibLossyImageAdvice({QStringLiteral("a.png"), QStringLiteral("b.tif")}).isEmpty());
    const QString strAdv = calibLossyImageAdvice({QStringLiteral("a.png"), QStringLiteral("B.JPG"), QStringLiteral("c.jpeg")});
    CHECK(strAdv.contains(QStringLiteral("第 2、3 张")));
    CHECK(strAdv.contains(QStringLiteral("无压缩")));

    // 20260929 ZJH 走一遍向导：第 3 张存成 JPG、第 5 张是一张空图
    const QString strDir = quartz::abi::expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/calib"));
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    CalibWizardInput in;
    in.mode = CalibWizardMode::Plate;
    in.strPlateDescr = QStringLiteral("${HALCONROOT}/calib/caltab_100mm.descr");
    // 20260929 ZJH 前 4 张用例图（第 3 张转存 JPG）
    for (int i = 1; i <= 4; ++i) {
        const QString strPath = strDir + QStringLiteral("/calib_distorted_%1.png").arg(i, 2, 10, QLatin1Char('0'));
        REQUIRE_MESSAGE(QFileInfo::exists(strPath), strPath.toStdString());
        if (i == 3) {
            HImage ho;
            ho.ReadImage(strPath.toUtf8().constData());
            const QString strJpg = tmp.filePath(QStringLiteral("calib_03.jpg"));
            ho.WriteImage("jpeg", 0, strJpg.toUtf8().constData());
            in.lstImagePaths << strJpg;
        } else {
            in.lstImagePaths << strPath;
        }
    }
    {
        // 20260929 ZJH 第 5 张：用例图压成恒 128 的空图
        HImage ho;
        ho.ReadImage((strDir + QStringLiteral("/calib_distorted_05.png")).toUtf8().constData());
        const QString strBlank = tmp.filePath(QStringLiteral("blank.png"));
        ho.ScaleImage(0.0, 128.0).WriteImage("png", 0, strBlank.toUtf8().constData());
        in.lstImagePaths << strBlank;
    }
    in.setup.strCameraType = QStringLiteral("area_scan_polynomial");
    in.setup.dFocusMm = 5.0;
    in.setup.dPixelSizeUm = 9.3;
    CalibTable table;
    const CalibWizardOutcome out = solveWizard(in, &table);
    REQUIRE_MESSAGE(out.bOk, out.strError.toStdString());
    const QString strAll = out.lstSummary.join(QLatin1Char('\n'));  // 整段摘要
    INFO(strAll.toStdString());
    CHECK(strAll.contains(QStringLiteral("没检出标定板的图（第几张）：5")));
    CHECK(strAll.contains(QStringLiteral("  原因：第 5 张：")));
    CHECK(strAll.contains(QStringLiteral("HALCON #")));
    CHECK(strAll.contains(QStringLiteral("第 3 张是 JPG")));
}

// ============================================================================
// 20261107 ZJH calibgrab（用户 11-07「这个内参标定不能直接相机采图做标定」）：单张找板、标定图文件夹与命名、能从哪几台相机采
// ============================================================================
namespace {
// 20261107 ZJH HALCON 例图里的第 n 张畸变板图（同上面标定板模式那几条用例）
QString distortedBoardPath(int n) {
    return quartz::abi::expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/calib/calib_distorted_%1.png").arg(n, 2, 10, QLatin1Char('0')));
}
// 20261107 ZJH 例图配的镜头起始参数（抄自 MVTec 例程 calibrate_cameras_precision.hdev，同 TestCalibSolver）
CalibCameraSetup distortedSetup() {
    CalibCameraSetup setup;
    setup.strCameraType = QStringLiteral("area_scan_polynomial");
    setup.dFocusMm = 5.0;
    setup.dPixelSizeUm = 9.3;
    return setup;
}
// 20261107 ZJH 在目录里放一个空文件（只占名字）
void touchFile(const QString& strPath) {
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.close();
}
}   // namespace

TEST_CASE("CalibWizardLogic: calibgrab 单张找板——例图找到 49 个标志点与轮廓，空白图找不到并给与求解同一句原因；向导按模式分派；编码板同样") {
    const QString strDescr = QStringLiteral("${HALCONROOT}/calib/caltab_100mm.descr");
    REQUIRE_MESSAGE(QFileInfo::exists(distortedBoardPath(1)), distortedBoardPath(1).toStdString());
    HImage hoBoard;
    hoBoard.ReadImage(distortedBoardPath(1).toUtf8().constData());
    Hlong nW = 0, nH = 0;
    hoBoard.GetImageSize(&nW, &nH);
    // 20261107 ZJH ① 圆点板：找到，49 个标志点（caltab_100mm 是 7×7）都在图内，每个点一条椭圆轮廓
    const CalibBoardFindResult r = CalibSolver::findPlateOne(strDescr, distortedSetup(), hoBoard);
    REQUIRE_MESSAGE(r.bOk, r.strError.toStdString());
    CHECK(r.strError.isEmpty());
    CHECK(r.vecPoints.size() == 49);
    CHECK(r.vecContours.size() == 49);
    bool bInside = !r.vecPoints.isEmpty();   // 20261107 ZJH 点都落在图内（x = 列、y = 行）
    for (const QPointF& p : r.vecPoints) if (p.x() < 0 || p.y() < 0 || p.x() >= nW || p.y() >= nH) bInside = false;
    CHECK(bInside);
    bool bContourPts = !r.vecContours.isEmpty();   // 20261107 ZJH 每条轮廓都有点
    for (const QVector<QPointF>& c : r.vecContours) if (c.size() < 4) bContourPts = false;
    CHECK(bContourPts);
    // 20261107 ZJH ② 空白图：找不到，原因带 HALCON 原码；没有点与轮廓
    const HImage hoBlank = hoBoard.ScaleImage(0.0, 128.0);
    const CalibBoardFindResult rBlank = CalibSolver::findPlateOne(strDescr, distortedSetup(), hoBlank);
    CHECK_FALSE(rBlank.bOk);
    CHECK(rBlank.strError.contains(QStringLiteral("HALCON #")));
    CHECK(rBlank.vecPoints.isEmpty());
    CHECK(rBlank.vecContours.isEmpty());
    // 20261107 ZJH ③ 与求解同一段找板：4 张例图 + 这张空白图求解，报告里第 5 张的原因与单张找板逐字相同
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strBlankPath = tmp.filePath(QStringLiteral("blank.png"));
    hoBlank.WriteImage("png", 0, strBlankPath.toUtf8().constData());
    CalibWizardInput in;
    in.mode = CalibWizardMode::Plate;
    in.strPlateDescr = strDescr;
    for (int i = 1; i <= 4; ++i) in.lstImagePaths << distortedBoardPath(i);
    in.lstImagePaths << strBlankPath;
    in.setup = distortedSetup();
    CalibTable table;
    const CalibWizardOutcome out = solveWizard(in, &table);
    REQUIRE_MESSAGE(out.bOk, out.strError.toStdString());
    REQUIRE(out.report.lstFailedReasons.size() == 1);
    CHECK(out.report.lstFailedReasons.first() == QStringLiteral("第 5 张：") + rBlank.strError);
    // 20261107 ZJH ④ 板描述文件不在 / 没图：说清
    CHECK(CalibSolver::findPlateOne(QStringLiteral("${HALCONROOT}/calib/no_such_plate.descr"), distortedSetup(), hoBoard).strError.contains(QStringLiteral("不存在")));
    CHECK_FALSE(CalibSolver::findPlateOne(strDescr, distortedSetup(), HImage()).bOk);
    // 20261107 ZJH ⑤ 向导按模式分派：标定板模式与直接调 findPlateOne 同一结果；比例模式不找板
    const CalibBoardFindResult rWiz = calibFindBoardOne(in, hoBoard);
    CHECK(rWiz.bOk);
    CHECK(rWiz.vecPoints.size() == 49);
    CalibWizardInput scale = in;
    scale.mode = CalibWizardMode::Scale;
    CHECK_FALSE(calibFindBoardOne(scale, hoBoard).bOk);
    CHECK_FALSE(calibFindBoardOne(scale, hoBoard).strError.isEmpty());
    // 20261107 ZJH ⑥ 一句话与图元：找到 = 绿字写点数 + 49 条轮廓；没找到 = 一行红字写原因
    CHECK(calibFindNote(r, CalibWizardMode::Plate).contains(QStringLiteral("49")));
    CHECK(calibFindNote(rBlank, CalibWizardMode::Plate).contains(rBlank.strError));
    const QVector<quartz::abi::OverlayItem> vecOk = calibFindOverlays(r, CalibWizardMode::Plate, static_cast<int>(nW));
    int nPoly = 0, nOkText = 0;   // 20261107 ZJH 轮廓条数、绿字条数
    for (const quartz::abi::OverlayItem& it : vecOk) {
        if (it.kind == quartz::abi::OverlayKind::Polyline && it.color == quartz::abi::OverlayColor::Ok) ++nPoly;
        if (it.kind == quartz::abi::OverlayKind::Text && it.color == quartz::abi::OverlayColor::Ok && it.strText.contains(QStringLiteral("49"))) ++nOkText;
    }
    CHECK(nPoly == 49);
    CHECK(nOkText == 1);
    const QVector<quartz::abi::OverlayItem> vecNg = calibFindOverlays(rBlank, CalibWizardMode::Plate, static_cast<int>(nW));
    REQUIRE(vecNg.size() == 1);
    CHECK(vecNg.first().kind == quartz::abi::OverlayKind::Text);
    CHECK(vecNg.first().color == quartz::abi::OverlayColor::Ng);
    CHECK(vecNg.first().strText.contains(rBlank.strError));

    // 20261107 ZJH ⑦ 编码棋盘格：实拍图找到（角点够 4 个，画成小圆），空白图找不到并给原因；向导分派走格距
    const QString strCoded = codedBoardImagePath();
    REQUIRE_MESSAGE(!strCoded.isEmpty(), "找不到 tests_data/calib/coded_board_01.png");
    HImage hoCoded;
    hoCoded.ReadImage(strCoded.toUtf8().constData());
    CalibCodedBoardSpec spec;
    spec.dCellPitchMm = 1.0;
    const CalibBoardFindResult rc = CalibSolver::findCodedBoardOne(spec, hoCoded);
    REQUIRE_MESSAGE(rc.bOk, rc.strError.toStdString());
    CHECK(rc.vecPoints.size() >= 4);
    CHECK(rc.vecContours.isEmpty());
    const CalibBoardFindResult rcBlank = CalibSolver::findCodedBoardOne(spec, hoCoded.ScaleImage(0.0, 128.0));
    CHECK_FALSE(rcBlank.bOk);
    CHECK_FALSE(rcBlank.strError.isEmpty());
    CHECK(rcBlank.vecPoints.isEmpty());
    CalibWizardInput coded;
    coded.mode = CalibWizardMode::CodedBoard;
    coded.dCellPitchMm = 1.0;
    CHECK(calibFindBoardOne(coded, hoCoded).vecPoints.size() == rc.vecPoints.size());
    int nCircles = 0;   // 20261107 ZJH 编码板没有轮廓：每个角点一个小圆
    for (const quartz::abi::OverlayItem& it : calibFindOverlays(rc, CalibWizardMode::CodedBoard, 1000)) {
        if (it.kind == quartz::abi::OverlayKind::Circle) ++nCircles;
    }
    CHECK(nCircles == rc.vecPoints.size());
    CHECK(calibFindNote(rc, CalibWizardMode::CodedBoard).contains(QString::number(rc.vecPoints.size())));
}

TEST_CASE("CalibWizardLogic: calibgrab 标定图文件夹按工位分开、与标定文件同目录；采来的文件名带序号与时刻、绝不覆盖") {
    CHECK(calibImageDirFor(QStringLiteral("对位1")) == QStringLiteral("对位1.calibimages"));
    CHECK(calibImageDirFor(QStringLiteral("a/b\\c")) == QStringLiteral("a_b_c.calibimages"));   // 20261107 ZJH 斜杠换下划线（同 calibFileFor）
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QDateTime dt(QDate(2026, 11, 7), QTime(20, 1, 2, 3));
    // 20261107 ZJH 空文件夹：第 1 张
    const QString str1 = nextCalibImageName(tmp.path(), dt);
    CHECK(str1 == QStringLiteral("calib_001_20261107-200102-003.png"));
    touchFile(tmp.filePath(str1));
    // 20261107 ZJH 同一时刻再采：序号往上加，不覆盖第 1 张
    const QString str2 = nextCalibImageName(tmp.path(), dt);
    CHECK(str2 == QStringLiteral("calib_002_20261107-200102-003.png"));
    // 20261107 ZJH 删过号（只剩 7 号）：接着最大号往下排，不回头复用；别的文件不算
    QFile::remove(tmp.filePath(str1));
    touchFile(tmp.filePath(QStringLiteral("calib_007_20261101-080000-000.png")));
    touchFile(tmp.filePath(QStringLiteral("other.png")));
    touchFile(tmp.filePath(QStringLiteral("calib_x.png")));
    CHECK(nextCalibImageName(tmp.path(), dt.addSecs(1)) == QStringLiteral("calib_008_20261107-200103-003.png"));
    // 20261107 ZJH 文件夹还没建：第 1 张
    CHECK(nextCalibImageName(tmp.filePath(QStringLiteral("not_yet")), dt) == QStringLiteral("calib_001_20261107-200102-003.png"));
}

TEST_CASE("CalibWizardLogic: calibgrab 相机候选——普通工位是自己的相机（去空去重保序）、读图片文件的工位没有；对位工位是位置表用到的相机，各配用它的位置工位") {
    Solution sol = Solution::makeEmpty(QStringLiteral("采图用例"));
    sol.cameras.insert(QStringLiteral("相机1"), QJsonObject());
    sol.cameras.insert(QStringLiteral("相机2"), QJsonObject());
    sol.cameras.insert(QStringLiteral("相机3"), QJsonObject());
    // 20261107 ZJH 普通工位：相机表里有空名、有重名
    StationDef st;
    st.strName = QStringLiteral("工位1");
    st.lstCameras = QStringList{QStringLiteral("相机3"), QString(), QStringLiteral("相机1"), QStringLiteral("相机3")};
    sol.stations << st;
    const QVector<CalibGrabSource> vecSt = calibGrabSources(sol, QStringLiteral("工位1"));
    REQUIRE(vecSt.size() == 2);
    CHECK(vecSt[0] == CalibGrabSource{QStringLiteral("相机3"), QStringLiteral("工位1")});
    CHECK(vecSt[1] == CalibGrabSource{QStringLiteral("相机1"), QStringLiteral("工位1")});
    // 20261107 ZJH 图像源读图片文件的工位：不开相机，没有候选
    StationDef stFile = st;
    stFile.strName = QStringLiteral("工位2");
    FlowNode src;
    src.strName = QStringLiteral("图像源");
    src.strType = QStringLiteral("ImageSource");
    src.params.set(QStringLiteral("source"), QStringLiteral("file"));
    stFile.flow.nodes << src;
    sol.stations << stFile;
    CHECK(calibGrabSources(sol, QStringLiteral("工位2")).isEmpty());
    // 20261107 ZJH 对位工位：目标1 在相机1、对象1 在相机2
    quartz::assembly::AssemblyDef def = quartz::assembly::defaultAssemblyDef({QStringLiteral("相机1"), QStringLiteral("相机2")}, {});
    REQUIRE(def.vecPositions.size() >= 2);
    def.vecPositions[1].strCamera = QStringLiteral("相机2");
    // 20261107 ZJH 同新建方案框：每台相机补一个标定点——同一台相机挂两个位置，候选只列一次
    CHECK(quartz::assembly::addMissingCalibPoints(&def) == 2);
    quartz::assembly::AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(quartz::assembly::createAssemblyStation(&sol, QStringLiteral("对位1"), def, &chg, &strErr), strErr.toStdString());
    const QVector<CalibGrabSource> vecAsm = calibGrabSources(sol, QStringLiteral("对位1"));
    REQUIRE(vecAsm.size() == 2);
    CHECK(vecAsm[0] == CalibGrabSource{QStringLiteral("相机1"), quartz::assembly::positionStationName(QStringLiteral("对位1"), def.vecPositions[0].strName)});
    CHECK(vecAsm[1] == CalibGrabSource{QStringLiteral("相机2"), quartz::assembly::positionStationName(QStringLiteral("对位1"), def.vecPositions[1].strName)});
    // 20261107 ZJH 对象1 的位置工位改读图片文件夹：它不再替相机2 取图（宿主取不到相机帧），相机2 改由它的标定点位置工位取
    REQUIRE(def.vecPositions.size() == 4);
    StationDef* pObj = sol.station(quartz::assembly::positionStationName(QStringLiteral("对位1"), def.vecPositions[1].strName));
    REQUIRE(pObj != nullptr);
    bool bSrcSet = false;   // 20261107 ZJH 位置工位的图像源改成了文件夹
    for (FlowNode& n : pObj->flow.nodes) {
        if (n.strType != QStringLiteral("ImageSource")) continue;
        n.params.set(QStringLiteral("source"), QStringLiteral("folder"));
        bSrcSet = true;
        break;
    }
    REQUIRE(bSrcSet);
    const QVector<CalibGrabSource> vecAsmDisk = calibGrabSources(sol, QStringLiteral("对位1"));
    REQUIRE(vecAsmDisk.size() == 2);
    CHECK(vecAsmDisk[0] == vecAsm[0]);
    CHECK(vecAsmDisk[1] == CalibGrabSource{QStringLiteral("相机2"), quartz::assembly::positionStationName(QStringLiteral("对位1"), def.vecPositions[3].strName)});
    // 20261107 ZJH 不在方案里的工位：空
    CHECK(calibGrabSources(sol, QStringLiteral("没有这个")).isEmpty());
}

// ============================================================================
// 20261107 ZJH boards（用户 11-07「要支持 AlignSim 所有的标定板」）：板型下拉 → 模式、无码规则板单张找板 / 一句话 / 求解入口
// ============================================================================
namespace {
// 20261107 ZJH 合成一张 AlignSim 缺省板（10 × 7）：800×600、8 mm，板中心离镜头 16 cm，姿态 (α, β, γ)
HImage synthBoardImage(quartz::vision::CalibGridBoardType e, double dAlpha, double dBeta, double dGamma) {
    quartz::test::SynthCamera cam;   // 20261107 ZJH 缺省相机（800×600、8 mm、5 µm）
    cam.dKappa = -2000.0;            // 20261107 ZJH 轻度桶形
    quartz::test::SynthPose pose;    // 20261107 ZJH 位姿
    pose.dTz = 0.16; pose.dAlpha = dAlpha; pose.dBeta = dBeta; pose.dGamma = dGamma;
    CalibGridBoardSpec spec;         // 20261107 ZJH 缺省规格（10 × 7、直径比 0.5）
    spec.eType = e;
    spec.dPitchMm = 3.0;
    quartz::test::SynthScene scene;  // 20261107 ZJH 轻噪声
    scene.dNoiseSigma = 1.0;
    return quartz::test::renderSynthBoard(spec, cam, pose, scene, nullptr);
}
}   // namespace

TEST_CASE("CalibWizardLogic: boards 板型下拉映射到模式；无码规则板单张找板走 findGridBoardOne、一句话说圆点 / 角点；求解入口查张数与规格并跑通") {
    // 20261107 ZJH ① 板型 → 模式 / 无码规则板板型
    CHECK(calibModeForBoard(CalibBoardChoice::HalconPlate) == CalibWizardMode::Plate);
    CHECK(calibModeForBoard(CalibBoardChoice::DmChessboard) == CalibWizardMode::CodedBoard);
    CHECK(calibModeForBoard(CalibBoardChoice::Chessboard) == CalibWizardMode::GridBoard);
    CHECK(calibModeForBoard(CalibBoardChoice::CircleSymmetric) == CalibWizardMode::GridBoard);
    CHECK(calibModeForBoard(CalibBoardChoice::CircleAsymmetric) == CalibWizardMode::GridBoard);
    CHECK(calibGridTypeForBoard(CalibBoardChoice::Chessboard) == CalibGridBoardType::Chessboard);
    CHECK(calibGridTypeForBoard(CalibBoardChoice::CircleSymmetric) == CalibGridBoardType::CircleSymmetric);
    CHECK(calibGridTypeForBoard(CalibBoardChoice::CircleAsymmetric) == CalibGridBoardType::CircleAsymmetric);
    CHECK(calibWizardModeName(CalibWizardMode::GridBoard) == QStringLiteral("无码规则板"));
    // 20261107 ZJH 缺省规格对上 AlignSim 缺省（10 × 7、直径比 0.5）
    CalibWizardInput in;
    CHECK(in.gridBoard.nCols == 10);
    CHECK(in.gridBoard.nRows == 7);
    CHECK(in.gridBoard.dCircleRatio == doctest::Approx(0.5));
    // 20261107 ZJH ② 单张找板分派：与直接调 findGridBoardOne 同一结果；一句话说「找到 70 个圆点」，图上 70 个小圆 + 一行绿字
    in.mode = CalibWizardMode::GridBoard;
    in.gridBoard.dPitchMm = 3.0;
    const HImage ho = synthBoardImage(CalibGridBoardType::CircleSymmetric, 5.0, -5.0, 3.0);
    const CalibBoardFindResult r = calibFindBoardOne(in, ho);
    REQUIRE_MESSAGE(r.bOk, r.strError.toStdString());
    CHECK(r.vecPoints.size() == 70);
    CHECK(r.vecPoints == CalibSolver::findGridBoardOne(in.gridBoard, ho).vecPoints);
    CHECK(calibFindNote(r, CalibWizardMode::GridBoard, CalibGridBoardType::CircleSymmetric).contains(QStringLiteral("找到 70 个圆点")));
    int nCircles = 0, nOkText = 0;   // 20261107 ZJH 小圆数、写着 70 的绿字数
    for (const quartz::abi::OverlayItem& it : calibFindOverlays(r, CalibWizardMode::GridBoard, 800, CalibGridBoardType::CircleSymmetric)) {
        if (it.kind == quartz::abi::OverlayKind::Circle) ++nCircles;
        if (it.kind == quartz::abi::OverlayKind::Text && it.color == quartz::abi::OverlayColor::Ok && it.strText.contains(QStringLiteral("70"))) ++nOkText;
    }
    CHECK(nCircles == 70);
    CHECK(nOkText == 1);
    // 20261107 ZJH 棋盘格：说角点（内角点 9 × 6 = 54）
    CalibWizardInput chess = in;
    chess.gridBoard.eType = CalibGridBoardType::Chessboard;
    const CalibBoardFindResult rc = calibFindBoardOne(chess, synthBoardImage(CalibGridBoardType::Chessboard, 5.0, -5.0, 3.0));
    REQUIRE_MESSAGE(rc.bOk, rc.strError.toStdString());
    CHECK(calibFindNote(rc, CalibWizardMode::GridBoard, CalibGridBoardType::Chessboard).contains(QStringLiteral("找到 54 个角点")));
    // 20261107 ZJH 空白图：没找到，原因与检测器同一句
    const CalibBoardFindResult rBlank = calibFindBoardOne(in, ho.ScaleImage(0.0, 128.0));
    CHECK_FALSE(rBlank.bOk);
    CHECK(calibFindNote(rBlank, CalibWizardMode::GridBoard).contains(rBlank.strError));
    // 20261107 ZJH ③ 求解入口：不足 3 张、规格不合法要说清；3 张合成图跑通、摘要说检出 3 张
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const double arrPose[3][3] = {{5.0, -5.0, 3.0}, {28.0, 0.0, -4.0}, {0.0, 28.0, 8.0}};   // 20261107 ZJH 三个姿态
    for (int i = 0; i < 3; ++i) {
        const QString strPath = tmp.filePath(QStringLiteral("grid_%1.png").arg(i));
        synthBoardImage(CalibGridBoardType::CircleSymmetric, arrPose[i][0], arrPose[i][1], arrPose[i][2]).WriteImage("png", 0, strPath.toUtf8().constData());
        in.lstImagePaths << strPath;
    }
    in.setup.strCameraType = QStringLiteral("area_scan_division");
    in.setup.dFocusMm = 8.0;
    in.setup.dPixelSizeUm = 5.0;
    CalibWizardInput few = in;
    few.lstImagePaths.resize(2);
    CalibTable table;
    CHECK(solveWizard(few, &table).strError.contains(QStringLiteral("至少要 3 张")));
    CalibWizardInput bad = in;
    bad.gridBoard.dPitchMm = 0.0;
    CHECK(solveWizard(bad, &table).strError.contains(QStringLiteral("格距")));
    const CalibWizardOutcome out = solveWizard(in, &table);
    REQUIRE_MESSAGE(out.bOk, out.strError.toStdString());
    CHECK(out.report.nUsedPoses == 3);
    CHECK(out.lstSummary.join(QLatin1Char('|')).contains(QStringLiteral("检出标定板：3 张")));
    CHECK(table.plate().strPlateDescr.contains(QStringLiteral("对称圆点 10×7，圆心距 3 mm")));   // 20261107 ZJH 规格原样交到求解器
}

// 20261107 ZJH T2：Halcon 风格圆点板接上（归无码规则板模式、板型 HalconCircle）；单张找板把镜头起始参数带给 find_calib_object、一句话补上走了哪条路；
// DM 码棋盘格的一句话补上码坐标口径
TEST_CASE("CalibWizardLogic: boards T2 Halcon 风格圆点板归无码规则板、单张找板带镜头参数走 find_calib_object 并说一句；DM 码棋盘格一句话带码坐标口径") {
    CHECK(calibModeForBoard(CalibBoardChoice::HalconCircle) == CalibWizardMode::GridBoard);
    CHECK(calibGridTypeForBoard(CalibBoardChoice::HalconCircle) == CalibGridBoardType::HalconCircle);
    // 20261107 ZJH 单张找板：AlignSim 画法的 Halcon 风格圆点板，镜头参数与合成相机标称一致
    CalibWizardInput in;
    in.mode = CalibWizardMode::GridBoard;
    in.gridBoard.eType = CalibGridBoardType::HalconCircle;
    in.gridBoard.dPitchMm = 3.0;
    in.setup.strCameraType = QStringLiteral("area_scan_division");
    in.setup.dFocusMm = 8.0;
    in.setup.dPixelSizeUm = 5.0;
    const HImage ho = synthBoardImage(CalibGridBoardType::HalconCircle, 5.0, -5.0, 3.0);
    const CalibBoardFindResult r = calibFindBoardOne(in, ho);
    REQUIRE_MESSAGE(r.bOk, r.strError.toStdString());
    CHECK(r.vecPoints.size() == 70);
    CHECK(r.strNote.contains(QStringLiteral("find_calib_object")));
    CHECK(r.vecPoints == CalibSolver::findGridBoardOne(in.gridBoard, ho, in.setup).vecPoints);   // 20261107 ZJH 与直接调同一结果（镜头参数带过去了）
    const QString strNote = calibFindNote(r, CalibWizardMode::GridBoard, CalibGridBoardType::HalconCircle);   // 20261107 ZJH 缩略图悬停那一句
    CHECK(strNote.contains(QStringLiteral("找到 70 个圆点")));
    CHECK(strNote.contains(QStringLiteral("find_calib_object 找到")));
    // 20261107 ZJH 镜头型号不认识：find_calib_object 那条拼不出起始内参，退到圆点网格 + 定向三角照样找到，一句话说的是后一条
    CalibWizardInput badCam = in;
    badCam.setup.strCameraType = QStringLiteral("no_such_camera");
    const CalibBoardFindResult rb = calibFindBoardOne(badCam, ho);
    REQUIRE_MESSAGE(rb.bOk, rb.strError.toStdString());
    CHECK(rb.strNote.contains(QStringLiteral("定向三角")));
    CHECK(rb.strNote.contains(QStringLiteral("未知镜头型号")));   // 20261107 ZJH 退下来的原因说清（不是 HALCON 拼内参时报的一串错）
    CHECK(rb.vecPoints.size() == 70);
    // 20261107 ZJH DM 码棋盘格（AlignSim 口径，格距 2.5）：一句话说找到几个角点并补上「按格坐标读」
    quartz::test::SynthDmBoard dm;
    quartz::test::SynthCamera cam;   // 20261107 ZJH 1280×960、12 mm、4.8 µm（模块约 5 px）
    cam.dFocusM = 0.012; cam.dSx = cam.dSy = 4.8e-6; cam.dCx = 640.0; cam.dCy = 480.0; cam.nWidth = 1280; cam.nHeight = 960;
    quartz::test::SynthPose pose;
    pose.dTz = 0.11; pose.dAlpha = 6.0; pose.dBeta = -4.0;
    CalibWizardInput dmIn;
    dmIn.mode = CalibWizardMode::CodedBoard;
    dmIn.dCellPitchMm = 2.5;
    const CalibBoardFindResult rd = calibFindBoardOne(dmIn, quartz::test::renderSynthDmBoard(dm, cam, pose, quartz::test::SynthScene(), nullptr));
    REQUIRE_MESSAGE(rd.bOk, rd.strError.toStdString());
    const QString strDm = calibFindNote(rd, CalibWizardMode::CodedBoard);
    CHECK(strDm.contains(QStringLiteral("个角点")));
    CHECK(strDm.contains(QStringLiteral("格坐标")));
}

// ============================================================================
// 20261108 ZJH T3 板描述文件内置（用户 11-08 21:10「这个描述文件你怎么还在加载 halcon 文件夹下面的，应该是软件内置」）：
// HALCON 官方标定板的 22 个 .descr / .cpd 随软件发（resources/calib/ → 构建拷到 exe 旁 calib/），写法 ${APPDIR}/calib/<名>；
// 老写法 ${HALCONROOT}/calib/<内置名>、标定文件里只记的文件名映射到内置；HALCON 安装目录不在也照样找板
// ============================================================================
TEST_CASE("CalibWizardLogic: T3 内置板描述文件——构建产物 calib/ 里 22 个都在、与仓库里的逐字节相同；一句人话从文件内容读；${APPDIR} 展开成程序目录") {
    const QStringList& lst = calibBuiltinPlateNames();
    REQUIRE(lst.size() == 22);
    CHECK(lst.filter(QStringLiteral(".descr")).size() == 10);
    CHECK(lst.filter(QStringLiteral(".cpd")).size() == 12);
    const QString strDir = calibBuiltinPlateDir();
    CHECK(strDir == QCoreApplication::applicationDirPath() + QStringLiteral("/calib"));
    // 20261108 ZJH 仓库里的 resources/calib（从程序目录往上找仓库根）
    QString strRepo;
    {
        QDir dir(QCoreApplication::applicationDirPath());
        for (int i = 0; i < 6 && strRepo.isEmpty(); ++i) {
            if (QFileInfo::exists(dir.absoluteFilePath(QStringLiteral("resources/calib/caltab_100mm.descr")))) strRepo = dir.absoluteFilePath(QStringLiteral("resources/calib"));
            if (!dir.cdUp()) break;
        }
    }
    REQUIRE_MESSAGE(!strRepo.isEmpty(), "resources/calib not found above the exe");
    for (const QString& strName : lst) {
        QFile fBuilt(strDir + QLatin1Char('/') + strName);
        QFile fRepo(strRepo + QLatin1Char('/') + strName);
        INFO(strName.toStdString());
        REQUIRE(fBuilt.open(QIODevice::ReadOnly));
        REQUIRE(fRepo.open(QIODevice::ReadOnly));
        CHECK(fBuilt.readAll() == fRepo.readAll());   // 20261108 ZJH 拷过去的就是仓库里那份
    }
    CHECK(QDir(strRepo).entryList(QDir::Files).size() == 22);   // 20261108 ZJH 仓库里没有多出来的（表与目录一一对应）
    // 20261108 ZJH 一句人话：caltab 读 r / c / 圆心距 / 板尺寸；cpd 多读极性
    CHECK(calibPlateDescrSummary(strDir + QStringLiteral("/caltab_100mm.descr")) == QStringLiteral("7×7 圆点、圆心距 12.5 mm、板 100×100 mm、黑点白底"));
    CHECK(calibPlateDescrSummary(strDir + QStringLiteral("/calplate_20mm.cpd")) == QStringLiteral("六边形排布 31×27 圆点、圆心距 0.6452 mm、板 21.29×16.14 mm、白点黑底（light_on_dark）"));
    CHECK(calibPlateDescrSummary(strDir + QStringLiteral("/calplate_20mm_dark_on_light.cpd")).endsWith(QStringLiteral("黑点白底（dark_on_light）")));
    CHECK(calibPlateDescrSummary(strDir + QStringLiteral("/no_such.descr")).isEmpty());
    for (const QString& strName : lst) CHECK_MESSAGE(!calibPlateDescrSummary(strDir + QLatin1Char('/') + strName).isEmpty(), strName.toStdString());   // 20261108 ZJH 22 个都读得出
    // 20261108 ZJH ${APPDIR} = 程序目录（不看同名环境变量）
    const QByteArray baOld = qgetenv("APPDIR");
    qputenv("APPDIR", QByteArrayLiteral("C:/somewhere/else"));
    const QString strExpanded = quartz::abi::expandEnv(QStringLiteral("${APPDIR}/calib/x.descr"));
    if (baOld.isEmpty()) qunsetenv("APPDIR"); else qputenv("APPDIR", baOld);   // 20261108 ZJH 先恢复再断言
    CHECK(strExpanded == QCoreApplication::applicationDirPath() + QStringLiteral("/calib/x.descr"));
    CHECK(calibDefaultPlateRef() == QStringLiteral("${APPDIR}/calib/caltab_100mm.descr"));
}

TEST_CASE("CalibWizardLogic: T3 老写法映射到内置——${HALCONROOT}/calib/<内置名>、只记文件名、别的机器上 HALCON 目录的绝对路径都用内置的；不是内置名的照原路径") {
    const QString strBuilt = calibBuiltinPlateDir() + QStringLiteral("/caltab_100mm.descr");
    CHECK(calibBuiltinPlateNameOf(QStringLiteral("${HALCONROOT}/calib/caltab_100mm.descr")) == QStringLiteral("caltab_100mm.descr"));
    CHECK(calibBuiltinPlateNameOf(QStringLiteral("${HALCONROOT}\\calib\\CALTAB_100MM.descr")) == QStringLiteral("caltab_100mm.descr"));   // 20261108 ZJH 反斜杠、大小写
    CHECK(calibBuiltinPlateNameOf(QStringLiteral("${APPDIR}/calib/calplate_5mm.cpd")) == QStringLiteral("calplate_5mm.cpd"));
    CHECK(calibBuiltinPlateNameOf(QStringLiteral("caltab_30mm.descr")) == QStringLiteral("caltab_30mm.descr"));
    CHECK(calibBuiltinPlateNameOf(QStringLiteral("${HALCONROOT}/calib/no_such_plate.descr")).isEmpty());
    CHECK(calibBuiltinPlateNameOf(QStringLiteral("D:/plates/caltab_100mm.descr")).isEmpty());   // 20261108 ZJH 别的目录：写法不算内置（解析时文件不在才按名字退到内置）
    CHECK(calibNormalizePlateRef(QStringLiteral("${HALCONROOT}/calib/caltab_100mm.descr")) == QStringLiteral("${APPDIR}/calib/caltab_100mm.descr"));
    CHECK(calibNormalizePlateRef(QStringLiteral(" D:/plates/my.descr ")) == QStringLiteral("D:/plates/my.descr"));
    // 20261108 ZJH 解析成全路径：老写法、新写法、只有文件名 → 内置文件
    CHECK(calibResolvePlateDescr(QStringLiteral("${HALCONROOT}/calib/caltab_100mm.descr")) == strBuilt);
    CHECK(calibResolvePlateDescr(calibDefaultPlateRef()) == strBuilt);
    CHECK(calibResolvePlateDescr(QStringLiteral("caltab_100mm.descr")) == strBuilt);
    CHECK(calibResolvePlateDescr(QStringLiteral("Z:/no_such_machine/halcon/calib/caltab_100mm.descr")) == strBuilt);   // 20261108 ZJH 别的机器的绝对路径、文件不在：按名字用内置
    CHECK(calibResolvePlateDescr(QString()).isEmpty());
    // 20261108 ZJH 不是内置名：照原路径（不存在时报的就是展开后的原路径）
    CHECK(calibResolvePlateDescr(QStringLiteral("${HALCONROOT}/calib/no_such_plate.descr")) == quartz::abi::expandEnv(QStringLiteral("${HALCONROOT}/calib/no_such_plate.descr")));
    // 20261108 ZJH 存在的自定义文件（同名、别的目录）：照用，不抢
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strMine = tmp.filePath(QStringLiteral("caltab_100mm.descr"));
    REQUIRE(QFile::copy(strBuilt, strMine));
    CHECK(calibResolvePlateDescr(strMine) == strMine);
}

// 20261111 ZJH P2：打开两层共存的新格式（version 2）标定时还原向导——映射层存在向导停在它的模式（比例 / 九点），内参层存在板型照它记的还原
TEST_CASE("CalibWizardLogic: P2 calibRecordedSetup 认新格式——有映射层停在比例 / 九点，板型照内参层还原；只有内参层停在板模式；什么都没有不还原") {
    QJsonObject oIntr;   // 内参块（只放还原板型用得到的 plateDescr）
    oIntr.insert(QStringLiteral("plateDescr"), QStringLiteral("caltab_100mm.descr"));
    QJsonObject oScale;  // 映射块：比例
    oScale.insert(QStringLiteral("mode"), QStringLiteral("scale"));
    QJsonObject oNPoint; // 映射块：九点
    oNPoint.insert(QStringLiteral("mode"), QStringLiteral("nPoint"));
    {   // 两层都有，映射是比例：向导停在比例，板型照官方板
        QJsonObject o;
        o.insert(QStringLiteral("version"), 2);
        o.insert(QStringLiteral("intrinsics"), oIntr);
        o.insert(QStringLiteral("mapping"), oScale);
        const CalibRecordedSetup r = calibRecordedSetup(o);
        CHECK(r.bValid);
        CHECK(r.mode == CalibWizardMode::Scale);
        CHECK(r.bBoardKnown);
        CHECK(r.eBoard == CalibBoardChoice::HalconPlate);
        CHECK(r.strPlateRef == calibNormalizePlateRef(QStringLiteral("caltab_100mm.descr")));
    }
    {   // 两层都有，映射是九点
        QJsonObject o;
        o.insert(QStringLiteral("version"), 2);
        o.insert(QStringLiteral("intrinsics"), oIntr);
        o.insert(QStringLiteral("mapping"), oNPoint);
        CHECK(calibRecordedSetup(o).mode == CalibWizardMode::NPoint);
    }
    {   // 只有内参层：板模式，无码规则板按记的那句细分
        QJsonObject oGrid;
        oGrid.insert(QStringLiteral("plateDescr"), QStringLiteral("对称圆点 10×7，圆心距 1 mm"));
        QJsonObject o;
        o.insert(QStringLiteral("version"), 2);
        o.insert(QStringLiteral("intrinsics"), oGrid);
        const CalibRecordedSetup r = calibRecordedSetup(o);
        CHECK(r.bValid);
        CHECK(r.mode == CalibWizardMode::GridBoard);
        CHECK(r.eBoard == CalibBoardChoice::CircleSymmetric);
        CHECK(r.nCols == 10);
        CHECK(r.nRows == 7);
    }
    {   // 只有映射层：停在它的模式，板型不认
        QJsonObject o;
        o.insert(QStringLiteral("version"), 2);
        o.insert(QStringLiteral("mapping"), oNPoint);
        const CalibRecordedSetup r = calibRecordedSetup(o);
        CHECK(r.bValid);
        CHECK(r.mode == CalibWizardMode::NPoint);
        CHECK_FALSE(r.bBoardKnown);
    }
    {   // 一层都没有（空标定）：不还原
        QJsonObject o;
        o.insert(QStringLiteral("version"), 2);
        CHECK_FALSE(calibRecordedSetup(o).bValid);
    }
}

TEST_CASE("CalibWizardLogic: T3 HALCON 安装目录不在（HALCONROOT 指向不存在的目录）——缺省板与老写法照样找板、求解") {
    REQUIRE_MESSAGE(QFileInfo::exists(distortedBoardPath(1)), distortedBoardPath(1).toStdString());
    QVector<HImage> vecImg;   // 20261108 ZJH 先读图（HALCON 已初始化、许可已过，再改环境变量）
    for (int i = 1; i <= 4; ++i) {
        HImage ho;
        ho.ReadImage(distortedBoardPath(i).toUtf8().constData());
        vecImg << ho;
    }
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    QStringList lstPaths;     // 20261108 ZJH 求解用的四张（写进临时目录）
    for (int i = 0; i < 4; ++i) {
        const QString strPath = tmp.filePath(QStringLiteral("b%1.png").arg(i));
        vecImg[i].WriteImage("png", 0, strPath.toUtf8().constData());
        lstPaths << strPath;
    }
    const QByteArray baOld = qgetenv("HALCONROOT");   // 20261108 ZJH 用完恢复
    qputenv("HALCONROOT", QByteArrayLiteral("Z:/no_such_halcon_install"));
    const bool bOldThere = QFileInfo::exists(quartz::abi::expandEnv(QStringLiteral("${HALCONROOT}/calib/caltab_100mm.descr")));   // 20261108 ZJH 前提：HALCON 目录里的确实没有
    QStringList lstFind;      // 20261108 ZJH 两种写法单张找板的结果（恢复环境变量之后再断言）
    for (const QString& strRef : {calibDefaultPlateRef(), QStringLiteral("${HALCONROOT}/calib/caltab_100mm.descr")}) {
        CalibWizardInput in;                       // 20261108 ZJH 向导的标定板模式
        in.mode = CalibWizardMode::Plate;
        in.strPlateDescr = strRef;
        in.setup = distortedSetup();
        const CalibBoardFindResult r = calibFindBoardOne(in, vecImg[0]);   // 20261108 ZJH 单张找板
        lstFind << QStringLiteral("%1|%2|%3").arg(r.bOk ? 1 : 0).arg(r.vecPoints.size()).arg(r.strError);
    }
    // 20261108 ZJH 求解（solveWizard 查板描述文件在不在、solvePlate 找板）同样走内置
    CalibWizardInput in;
    in.mode = CalibWizardMode::Plate;
    in.strPlateDescr = QStringLiteral("${HALCONROOT}/calib/caltab_100mm.descr");
    in.setup = distortedSetup();
    in.lstImagePaths = lstPaths;
    CalibTable table;
    const CalibWizardOutcome out = solveWizard(in, &table);
    if (baOld.isEmpty()) qunsetenv("HALCONROOT"); else qputenv("HALCONROOT", baOld);   // 20261108 ZJH 恢复（先恢复再断言，失败也不留坏环境）
    CHECK_FALSE(bOldThere);
    for (const QString& s : lstFind) CHECK_MESSAGE(s.startsWith(QStringLiteral("1|49|")), s.toStdString());   // 20261108 ZJH 两种写法都找到 49 点
    INFO(out.strError.toStdString());
    CHECK(out.bOk);
    CHECK(table.plate().strPlateDescr == QStringLiteral("caltab_100mm.descr"));   // 20261108 ZJH 标定文件照旧只记文件名
}

// ============================================================================
// 20261108 ZJH T3 打开已有标定按标定文件还原（用户 11-08 21:13：新缺省改成棋盘格，老的 plate 标定打开仍要是官方板）；认板型提示
// ============================================================================
namespace {
// 20261108 ZJH 一份 plate 模式的标定 JSON（只要 mode 与 plateDescr）
QJsonObject platedJson(const QString& strDescr) {
    QJsonObject p;
    p.insert(QStringLiteral("plateDescr"), strDescr);
    QJsonObject o;
    o.insert(QStringLiteral("mode"), calibModeToString(CalibMode::Plate));
    o.insert(QStringLiteral("plate"), p);
    return o;
}
}   // namespace

TEST_CASE("CalibWizardLogic: T3 calibRecordedSetup——官方板 / DM / 四种无码规则板（含反色、「对称」不误认「非对称」）/ 比例 / 九点按记的还原；认不出不还原板型") {
    CalibRecordedSetup r = calibRecordedSetup(platedJson(QStringLiteral("caltab_100mm.descr")));
    CHECK((r.bValid && r.mode == CalibWizardMode::Plate && r.bBoardKnown && r.eBoard == CalibBoardChoice::HalconPlate));
    CHECK(r.strPlateRef == QStringLiteral("${APPDIR}/calib/caltab_100mm.descr"));   // 20261108 ZJH 内置的规整成新写法
    r = calibRecordedSetup(platedJson(QStringLiteral("my_plate.cpd")));
    CHECK((r.eBoard == CalibBoardChoice::HalconPlate && r.strPlateRef == QStringLiteral("my_plate.cpd")));
    r = calibRecordedSetup(platedJson(QStringLiteral("DataMatrix 编码棋盘格，格距 2.5 mm")));
    CHECK((r.bBoardKnown && r.eBoard == CalibBoardChoice::DmChessboard && r.mode == CalibWizardMode::CodedBoard));
    CHECK(r.dPitchMm == doctest::Approx(2.5));
    // 20261108 ZJH 无码规则板：记的就是 calibGridBoardDescription 那句
    for (CalibGridBoardType e : {CalibGridBoardType::Chessboard, CalibGridBoardType::CircleSymmetric, CalibGridBoardType::CircleAsymmetric, CalibGridBoardType::HalconCircle}) {
        CalibGridBoardSpec spec;
        spec.eType = e;
        spec.nCols = 12;
        spec.nRows = 9;
        spec.dPitchMm = 1.5;
        spec.bInvert = (e == CalibGridBoardType::CircleAsymmetric);
        r = calibRecordedSetup(platedJson(calibGridBoardDescription(spec)));
        INFO(calibGridBoardDescription(spec).toStdString());
        CHECK((r.bBoardKnown && r.mode == CalibWizardMode::GridBoard));
        CHECK(r.eBoard == calibBoardTypeOf(e));
        CHECK((r.nCols == 12 && r.nRows == 9));
        CHECK(r.dPitchMm == doctest::Approx(1.5));
        CHECK(r.bInvert == spec.bInvert);
    }
    // 20261108 ZJH 比例 / 九点：只还原模式
    QJsonObject oScale;
    oScale.insert(QStringLiteral("mode"), calibModeToString(CalibMode::Scale));
    r = calibRecordedSetup(oScale);
    CHECK((r.bValid && r.mode == CalibWizardMode::Scale && !r.bBoardKnown));
    QJsonObject oN;
    oN.insert(QStringLiteral("mode"), calibModeToString(CalibMode::NPoint));
    CHECK(calibRecordedSetup(oN).mode == CalibWizardMode::NPoint);
    // 20261108 ZJH 板模式但板描述认不出：模式还原、板型不还原；认不出的模式整个不还原
    r = calibRecordedSetup(platedJson(QStringLiteral("some board")));
    CHECK((r.bValid && r.mode == CalibWizardMode::Plate && !r.bBoardKnown));
    CHECK_FALSE(calibRecordedSetup(QJsonObject()).bValid);
}

TEST_CASE("CalibWizardLogic: T3 认板型提示——已改好（无码规则板说列行、DM 填了格距换说法）/ 不是同一块板？；认出的板一句话带列 × 行与反色；下拉与 AlignSim 同序") {
    CalibBoardRecognition rec;
    rec.bOk = true;
    rec.eType = CalibBoardChoice::HalconCircle;
    rec.grid.eType = CalibGridBoardType::HalconCircle;
    rec.grid.nCols = 10;
    rec.grid.nRows = 7;
    CHECK(calibRecognizedBoardText(rec) == QStringLiteral("Halcon 风格圆点板 10×7"));
    CHECK(calibRecognizeHint(CalibBoardChoice::HalconPlate, rec, true)
          == QStringLiteral("按『HALCON 官方标定板』没找到；这张认出是『Halcon 风格圆点板 10×7』，已改好板型与列数行数——格距请照板上标称填"));
    CHECK(calibRecognizeHint(CalibBoardChoice::CircleSymmetric, rec, false)
          == QStringLiteral("按『对称圆点』没找到；这张像是『Halcon 风格圆点板 10×7』，跟前面几张不是同一块板？"));
    rec.grid.bInvert = true;
    CHECK(calibRecognizedBoardText(rec) == QStringLiteral("Halcon 风格圆点板 10×7（反色）"));
    CalibBoardRecognition dm;
    dm.bOk = true;
    dm.eType = CalibBoardChoice::DmChessboard;
    dm.dCodedPitchMm = 2.5;
    CHECK(calibRecognizedBoardText(dm) == QStringLiteral("DM 码棋盘格"));
    CHECK(calibRecognizeHint(CalibBoardChoice::Chessboard, dm, true) == QStringLiteral("按『棋盘格』没找到；这张认出是『DM 码棋盘格』，已改好板型，格距按码里写的填成 2.5 mm"));
    dm.dCodedPitchMm = 0.0;
    CHECK(calibRecognizeHint(CalibBoardChoice::Chessboard, dm, true) == QStringLiteral("按『棋盘格』没找到；这张认出是『DM 码棋盘格』，已改好板型——格距请照板上标称填"));
    // 20261108 ZJH 板型与 AlignSim「图案」同序同名（前五项）、官方板在最后
    const CalibBoardChoice arr[] = {CalibBoardChoice::Chessboard, CalibBoardChoice::CircleSymmetric, CalibBoardChoice::CircleAsymmetric, CalibBoardChoice::HalconCircle,
                                    CalibBoardChoice::DmChessboard, CalibBoardChoice::HalconPlate};
    const QStringList lstNames = {QStringLiteral("棋盘格"), QStringLiteral("对称圆点"), QStringLiteral("非对称圆点"), QStringLiteral("Halcon 风格圆点板"),
                                  QStringLiteral("DM 码棋盘格"), QStringLiteral("HALCON 官方标定板")};
    for (int i = 0; i < 6; ++i) {
        CHECK(static_cast<int>(arr[i]) == i);
        CHECK(calibBoardTypeName(arr[i]) == lstNames[i]);
    }
}

// 20261109 ZJH T4（用户 11-09「倾斜后都找不到」）：找板结果画在图上——没找到时用警示色（Ng）画出找到的那片格（一眼看出缺在哪一角）；
// Halcon 风格圆点板部分找到时，找到的照旧绿、缺的格位落在图内的画红叉
TEST_CASE("CalibWizardLogic: T4 图上画出已经找到的圆——没找到用警示色画最大那片格，部分找到缺的格位画红叉") {
    using quartz::abi::OverlayColor;
    using quartz::abi::OverlayItem;
    using quartz::abi::OverlayKind;
    // 20261109 ZJH ① 没找到、带回最大那片格 3 个点：3 个警示色小圆 + 一行红字
    CalibBoardFindResult ng;
    ng.strError = QStringLiteral("板没拍全：找到 3 个排成格的圆点，要 4 个");
    ng.vecCluster = {QPointF(100, 50), QPointF(130, 50), QPointF(100, 80)};
    int nNgCircles = 0, nNgText = 0, nOther = 0;   // 20261109 ZJH 警示色小圆、红字、别的
    for (const OverlayItem& it : calibFindOverlays(ng, CalibWizardMode::GridBoard, 800, CalibGridBoardType::HalconCircle)) {
        if (it.kind == OverlayKind::Circle && it.color == OverlayColor::Ng) {
            ++nNgCircles;
            CHECK(ng.vecCluster.contains(QPointF(it.dCol, it.dRow)));   // 20261109 ZJH 圆心就是找到的点（x = 列、y = 行）
        } else if (it.kind == OverlayKind::Text && it.color == OverlayColor::Ng && it.strText.contains(ng.strError)) {
            ++nNgText;
        } else {
            ++nOther;
        }
    }
    CHECK(nNgCircles == 3);
    CHECK(nNgText == 1);
    CHECK(nOther == 0);
    // 20261109 ZJH ② 部分找到：2 个点绿圈、1 个缺位红叉（两笔折线，交点在缺位上）、一行绿字带「板没拍全」
    CalibBoardFindResult part;
    part.bOk = true;
    part.bPartial = true;
    part.nMissing = 1;
    part.vecPoints = {QPointF(100, 50), QPointF(130, 50)};
    part.vecMissing = {QPointF(160, 50)};
    part.strNote = QStringLiteral("板没拍全：用看得见的 2 / 3 个圆点");
    int nOkCircles = 0, nNgLines = 0, nOkText = 0;   // 20261109 ZJH 绿圈、红叉的笔数、绿字
    for (const OverlayItem& it : calibFindOverlays(part, CalibWizardMode::GridBoard, 800, CalibGridBoardType::HalconCircle)) {
        if (it.kind == OverlayKind::Circle && it.color == OverlayColor::Ok) ++nOkCircles;
        if (it.kind == OverlayKind::Polyline && it.color == OverlayColor::Ng) {
            ++nNgLines;
            REQUIRE(it.pts.size() == 2);
            const QPointF mid = (it.pts[0] + it.pts[1]) / 2.0;   // 20261109 ZJH 一笔的中点 = 叉的中心
            CHECK(std::hypot(mid.x() - 160.0, mid.y() - 50.0) < 1e-9);
        }
        if (it.kind == OverlayKind::Text && it.color == OverlayColor::Ok && it.strText.contains(QStringLiteral("板没拍全"))) ++nOkText;
    }
    CHECK(nOkCircles == 2);
    CHECK(nNgLines == 2);
    CHECK(nOkText == 1);
    // 20261109 ZJH ③ 真找一张：Halcon 风格 10 × 7、右下角那个圆连同到图右下角盖深 → 部分找到，69 个绿圈 + 缺的那一个在图内画红叉
    quartz::test::SynthCamera cam;   // 20261109 ZJH 同 synthBoardImage
    cam.dKappa = -2000.0;
    quartz::test::SynthPose pose;
    pose.dTz = 0.16; pose.dAlpha = 5.0; pose.dBeta = -5.0; pose.dGamma = 3.0;
    CalibWizardInput in;
    in.mode = CalibWizardMode::GridBoard;
    in.gridBoard.eType = CalibGridBoardType::HalconCircle;
    in.gridBoard.dPitchMm = 3.0;
    in.setup.strCameraType = QStringLiteral("area_scan_division");
    in.setup.dFocusMm = 8.0;
    in.setup.dPixelSizeUm = 5.0;
    const QVector<QPointF> vecTruth = quartz::test::synthTruthPoints(in.gridBoard, cam, pose);
    REQUIRE(vecTruth.size() == 70);
    const double dP = std::hypot(vecTruth[69].x() - vecTruth[68].x(), vecTruth[69].y() - vecTruth[68].y());   // 20261109 ZJH 那一角的圆心距
    quartz::test::SynthScene scene;
    scene.dNoiseSigma = 1.0;
    scene.vecDarkBlocks = {QRectF(QPointF(vecTruth[69].x() - 0.4 * dP, vecTruth[69].y() - 0.4 * dP), QPointF(cam.nWidth, cam.nHeight))};
    const CalibBoardFindResult r = calibFindBoardOne(in, quartz::test::renderSynthBoard(in.gridBoard, cam, pose, scene, nullptr));
    INFO(r.strError.toStdString(), " | ", r.strNote.toStdString());
    REQUIRE(r.bOk);
    CHECK(r.bPartial);
    CHECK(r.vecPoints.size() == 69);
    REQUIRE(r.vecMissing.size() == 1);
    CHECK(std::hypot(r.vecMissing[0].x() - vecTruth[69].x(), r.vecMissing[0].y() - vecTruth[69].y()) < 1.0);
    CHECK(calibFindNote(r, CalibWizardMode::GridBoard, CalibGridBoardType::HalconCircle).contains(QStringLiteral("板没拍全：用看得见的 69 / 70 个圆点")));
    nOkCircles = 0;
    nNgLines = 0;
    for (const OverlayItem& it : calibFindOverlays(r, CalibWizardMode::GridBoard, cam.nWidth, CalibGridBoardType::HalconCircle)) {
        if (it.kind == OverlayKind::Circle && it.color == OverlayColor::Ok) ++nOkCircles;
        if (it.kind == OverlayKind::Polyline && it.color == OverlayColor::Ng) ++nNgLines;
    }
    CHECK(nOkCircles == 69);
    CHECK(nNgLines == 2);
}
