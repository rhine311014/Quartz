// 20260915 ZJH M5-T2：标定向导的非界面部分——三种模式各走一遍（"一次性驱动走通三种模式"的验收）、错误要说清、文件名约定
#include <doctest/doctest.h>
#include "CalibWizardLogic.h"
#include "PathExpand.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QTemporaryDir>
using namespace quartz::ui;
using namespace quartz::vision;
using namespace HalconCpp;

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
