// 20260915 ZJH M5-T2：标定向导的非界面部分——三种模式各走一遍（"一次性驱动走通三种模式"的验收）、错误要说清、文件名约定
#include <doctest/doctest.h>
#include "CalibWizardLogic.h"
#include "PathExpand.h"
#include "Solution.h"     // 20261107 ZJH calibgrab：相机候选按方案算
#include "AsmCreate.h"    // 20261107 ZJH calibgrab：建一个对位（装配）工位（createAssemblyStation / defaultAssemblyDef）
#include "AsmTrunk.h"     // 20261107 ZJH calibgrab：位置工位名（positionStationName）
#include "CalibBoardSynth.h"   // 20261107 ZJH boards：合成的对称圆点 / 棋盘格板图（已知真值）
#include <QCoreApplication>
#include <QDir>
#include <QFile>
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
