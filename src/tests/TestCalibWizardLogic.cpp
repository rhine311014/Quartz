// 20260915 ZJH M5-T2：标定向导的非界面部分——三种模式各走一遍（"一次性驱动走通三种模式"的验收）、错误要说清、文件名约定
#include <doctest/doctest.h>
#include "CalibWizardLogic.h"
#include "PathExpand.h"
#include <QFileInfo>
using namespace quartz::ui;
using namespace quartz::vision;

TEST_CASE("CalibWizardLogic: 文件名与像素距离") {
    CHECK(calibFileFor(QStringLiteral("工位1")) == "工位1.calib.json");
    CHECK(calibFileFor(QStringLiteral("a/b")) == "a_b.calib.json");
    CHECK(pixelDistance(0, 0, 3, 4) == doctest::Approx(5.0));
    CHECK(calibWizardModeName(CalibWizardMode::Plate) == "标定板");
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
