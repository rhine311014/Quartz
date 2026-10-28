// 20261021 ZJH Q16c-P3 按标定校正（设计 docs/superpowers/specs/2026-10-21-quartz-q16c-color-image-design.md §3，取舍 C-d / C-e / C-f）。
// 合成：一台带畸变、斜着拍世界平面的相机（标定板模式的内参 + 位姿），按它把世界里的棋盘格渲成原图；
// 校正后在校正图上按像素尺寸与原点换回世界坐标，棋盘格的黑白对得上 = 去畸变、去倾斜都对
#include <doctest/doctest.h>
#include "CalibTable.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "RunContext.h"
#include "ToolRegistry.h"
#include <HalconCpp.h>
#include <QCoreApplication>
#include <cmath>
#include <memory>
#include <random>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;

namespace {

constexpr double kSquareMm = 5.0;   // 20261021 ZJH 棋盘格边长（mm）

// 20261021 ZJH 带畸变（κ −800）、绕 X 轴斜 20° 拍的相机：8 mm 镜头、7.4 µm 像元、640 × 480、世界平面在前方约 300 mm
CalibPlateData tiltedPlate() {
    CalibPlateData plate;
    plate.strCameraType = QStringLiteral("area_scan_division");
    plate.vecCamPar = {0.008, -800.0, 7.4e-6, 7.4e-6, 320.0, 240.0, 640.0, 480.0};
    plate.vecPose = {0.0, 0.0, 0.3, 20.0, 0.0, 0.0, 0.0};
    plate.strPlateDescr = QStringLiteral("synthetic");
    plate.nImageWidth = 640;
    plate.nImageHeight = 480;
    plate.nPoseCount = 12;
    return plate;
}

// 20261021 ZJH 世界 (X, Y) mm 处棋盘格的颜色（白 = 真）
bool whiteAt(double dXMm, double dYMm) {
    const long nx = static_cast<long>(std::floor(dXMm / kSquareMm)), ny = static_cast<long>(std::floor(dYMm / kSquareMm));
    return ((nx + ny) % 2 + 2) % 2 == 0;
}

// 20261021 ZJH 离格线多远（mm）：太近的点不拿来比（插值让边上的像素是灰的）
double edgeDistMm(double dXMm, double dYMm) {
    const double fx = dXMm / kSquareMm - std::floor(dXMm / kSquareMm), fy = dYMm / kSquareMm - std::floor(dYMm / kSquareMm);
    return kSquareMm * std::min({fx, 1.0 - fx, fy, 1.0 - fy});
}

// 20261021 ZJH 按相机把世界棋盘格渲成原图：每个像素投到世界平面看落在哪一格（一次把全部像素交给 HALCON）
HImage renderChecker(const CalibPlateData& plate) {
    const int nW = plate.nImageWidth, nH = plate.nImageHeight;
    std::vector<double> vecR(static_cast<std::size_t>(nW * nH)), vecC(vecR.size());   // 20261021 ZJH 变异后改：逐个 Append 30 万次太慢（4 例 160 s），整块交给 HTuple
    for (int r = 0; r < nH; ++r) {
        for (int c = 0; c < nW; ++c) {
            vecR[static_cast<std::size_t>(r * nW + c)] = static_cast<double>(r);
            vecC[static_cast<std::size_t>(r * nW + c)] = static_cast<double>(c);
        }
    }
    const HTuple htR(vecR.data(), static_cast<Hlong>(vecR.size())), htC(vecC.data(), static_cast<Hlong>(vecC.size()));
    const HCamPar hoCam(calibMakeCamParTuple(plate.strCameraType, plate.vecCamPar));
    const HPose hoPose(calibVecToTuple(plate.vecPose));
    HTuple htX, htY;
    hoCam.ImagePointsToWorldPlane(hoPose, htR, htC, HTuple(0.001), &htX, &htY);   // 20261021 ZJH mm
    std::vector<unsigned char> vecBuf(static_cast<std::size_t>(nW * nH));
    for (int i = 0; i < nW * nH; ++i) vecBuf[static_cast<std::size_t>(i)] = whiteAt(htX[i].D(), htY[i].D()) ? 220 : 30;
    return HImage("byte", nW, nH, vecBuf.data());
}

}   // namespace

TEST_CASE("Q16c-P3 rectify map: plate calibration rectifies a distorted tilted checkerboard so squares land on the world grid; cached per image size; other modes refuse") {
    CalibTable calib;
    QString strErr;
    REQUIRE_MESSAGE(calib.setPlate(tiltedPlate(), &strErr), strErr.toStdString());
    const HImage img = renderChecker(tiltedPlate());
    RectifyMap m;
    REQUIRE_MESSAGE(calib.rectifyMap(640, 480, &m, &strErr), strErr.toStdString());
    CHECK(m.nWidth > 100);
    CHECK(m.nHeight > 100);
    CHECK(m.dPixelMm > 0.1);   // 20261021 ZJH 300 mm / 8 mm × 7.4 µm ≈ 0.28 mm / px（斜着拍稍大）
    CHECK(m.dPixelMm < 0.5);
    const HImage rect = img.MapImage(m.hoMap);
    CHECK(rect.Width().L() == m.nWidth);
    CHECK(rect.Height().L() == m.nHeight);
    // 20261021 ZJH 抽查校正图上的点：换回世界坐标看棋盘格颜色对不对（离格线 1 mm 以内的不比；原图视野外的黑边不比）
    std::mt19937 rng(11);
    std::uniform_int_distribution<int> dr(0, m.nHeight - 1), dc(0, m.nWidth - 1);
    int nCompared = 0, nMatched = 0;
    for (int k = 0; k < 4000 && nCompared < 600; ++k) {
        const int r = dr(rng), c = dc(rng);
        const double dX = (c - m.dOriginCol) * m.dPixelMm, dY = (r - m.dOriginRow) * m.dPixelMm;   // 20261021 ZJH 列 = X、行 = Y
        if (edgeDistMm(dX, dY) < 1.0) continue;
        const double dGray = rect.GetGrayval(r, c)[0].D();
        if (dGray < 10.0) continue;   // 20261021 ZJH 原图视野外（映射填 0）
        ++nCompared;
        if ((dGray > 125.0) == whiteAt(dX, dY)) ++nMatched;
    }
    INFO("compared " << nCompared << " matched " << nMatched);
    REQUIRE(nCompared > 300);
    CHECK(nMatched >= nCompared * 98 / 100);
    // 20261021 ZJH 缓存：同图幅再要一次，结果一样
    RectifyMap m2;
    REQUIRE(calib.rectifyMap(640, 480, &m2, &strErr));
    CHECK(m2.nWidth == m.nWidth);
    CHECK(m2.dPixelMm == doctest::Approx(m.dPixelMm));
    // 20261021 ZJH 比例模式没有内参与位姿：不出，说原因
    CalibTable scale;
    REQUIRE(scale.setScale(0.05, &strErr));
    CHECK_FALSE(scale.rectifyMap(640, 480, &m2, &strErr));
    CHECK(strErr.contains(QStringLiteral("内参")));
    CHECK_FALSE(CalibTable().rectifyMap(640, 480, &m2, &strErr));
}

TEST_CASE("Q16c-P3 rectify tool: geometry correction in calib mode outputs the rectified image and the pixel size; without plate calibration it fails and says why") {
    PluginHost host;
    ToolRegistry registry;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("Rectify"));
    REQUIRE(pTool);
    ParamSet ps;
    ps.set(QStringLiteral("mode"), QStringLiteral("calib"));
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    CalibTable calib;
    REQUIRE(calib.setPlate(tiltedPlate(), &strErr));
    const HImage img = renderChecker(tiltedPlate());
    ResultTable table;
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc;
    rc.pTable = &table;
    rc.pCalib = &calib;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("校正");
    REQUIRE_MESSAGE(pTool->run(ctx) == ToolStatus::Ok, ctx.strError.toStdString());
    RectifyMap m;
    REQUIRE(calib.rectifyMap(640, 480, &m, &strErr));
    CHECK(table.scalar(QStringLiteral("校正.outWidth"))[0].toLongLong() == m.nWidth);
    CHECK(table.scalar(QStringLiteral("校正.pixelSize"))[0].toDouble() == doctest::Approx(m.dPixelMm));
    REQUIRE(table.hasImage(QStringLiteral("校正.image")));
    // 20261021 ZJH 评审 B-6：世界原点在校正图里的位置，叠加在原图上画 X / Y 两根轴
    CHECK(table.scalar(QStringLiteral("校正.originRow"))[0].toDouble() == doctest::Approx(m.dOriginRow));
    CHECK(table.scalar(QStringLiteral("校正.originCol"))[0].toDouble() == doctest::Approx(m.dOriginCol));
    {
        QStringList lstText;   // 20261021 ZJH 叠加里的文字
        for (const QVariant& v : table.scalar(QStringLiteral("校正.overlay"))) lstText << v.toMap().value(QStringLiteral("text")).toString();
        CHECK(lstText.contains(QStringLiteral("X")));
        CHECK(lstText.contains(QStringLiteral("Y")));
    }
    // 20261021 ZJH 评审 A-4：图幅与标定时不同（上游裁切过）→ 配置错、说图幅
    {
        ResultTable tCrop;
        tCrop.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img.CropRectangle1(0, 0, 239, 319));
        RunContext rcCrop;
        rcCrop.pTable = &tCrop;
        rcCrop.pCalib = &calib;
        ToolContext ctxCrop(rcCrop);
        ctxCrop.strNode = QStringLiteral("校正");
        CHECK(pTool->run(ctxCrop) == ToolStatus::ConfigError);
        CHECK(ctxCrop.strError.contains(QStringLiteral("图幅")));
    }
    // 20261021 ZJH 比例标定：失败（配错了，不是业务 NG），说要标定板
    CalibTable scale;
    REQUIRE(scale.setScale(0.05, &strErr));
    RunContext rc2;
    rc2.pTable = &table;
    rc2.pCalib = &scale;
    ToolContext ctx2(rc2);
    ctx2.strNode = QStringLiteral("校正");
    CHECK(pTool->run(ctx2) == ToolStatus::ConfigError);   // 20261021 ZJH 评审 A-11 / B-2：标定不合用是配置问题（同 05像素转物理）
    CHECK(ctx2.strError.contains(QStringLiteral("标定板")));
    CHECK(std::isnan(table.scalar(QStringLiteral("校正.pixelSize"))[0].toDouble()));   // 20261021 ZJH 预清
    // 20261021 ZJH 别的模式 pixelSize 是 NaN
    ps.set(QStringLiteral("mode"), QStringLiteral("crop"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t3;
    t3.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc3;
    rc3.pTable = &t3;
    ToolContext ctx3(rc3);
    ctx3.strNode = QStringLiteral("校正");
    REQUIRE(pTool->run(ctx3) == ToolStatus::Ok);
    CHECK(std::isnan(t3.scalar(QStringLiteral("校正.pixelSize"))[0].toDouble()));
}

namespace {

// 20261021 ZJH 校正图上抽查棋盘格：返回（比了几个点, 对上几个）
std::pair<int, int> checkerMatch(const CalibPlateData& plate, const RectifyMap& m) {
    const HImage rect = renderChecker(plate).MapImage(m.hoMap);
    std::mt19937 rng(7);
    std::uniform_int_distribution<int> dr(0, m.nHeight - 1), dc(0, m.nWidth - 1);
    int nCompared = 0, nMatched = 0;
    for (int k = 0; k < 6000 && nCompared < 600; ++k) {
        const int r = dr(rng), c = dc(rng);
        const double dX = (c - m.dOriginCol) * m.dPixelMm, dY = (r - m.dOriginRow) * m.dPixelMm;
        if (edgeDistMm(dX, dY) < 1.0) continue;
        const double dGray = rect.GetGrayval(r, c)[0].D();
        if (dGray < 10.0) continue;
        ++nCompared;
        if ((dGray > 125.0) == whiteAt(dX, dY)) ++nMatched;
    }
    return {nCompared, nMatched};
}

// 20261021 ZJH 原图四条边上的点（每边 9 个）换到校正图里都落在画幅内：画幅没把视野切掉
bool edgesInside(const CalibTable& calib, const CalibPlateData& plate, const RectifyMap& m) {
    const double dW1 = plate.nImageWidth - 1.0, dH1 = plate.nImageHeight - 1.0;
    for (int i = 0; i <= 8; ++i) {
        const double t = i / 8.0;
        for (const auto& rc : {std::pair<double, double>{0.0, t * dW1}, {dH1, t * dW1}, {t * dH1, 0.0}, {t * dH1, dW1}}) {
            double dX = 0.0, dY = 0.0;
            if (!calib.pixelToWorldMm(rc.first, rc.second, &dX, &dY)) return false;
            const double c = dX / m.dPixelMm + m.dOriginCol, r = dY / m.dPixelMm + m.dOriginRow;
            if (c < -1.0 || c > m.nWidth || r < -1.0 || r > m.nHeight) return false;
        }
    }
    return true;
}

}   // namespace

TEST_CASE("Q16c-P3 rectify map: in-plane rotation with translation, pincushion distortion keeps the edges, a steep tilt is capped by total pixels, the image size must match the calibration") {
    QString strErr;
    // 20261021 ZJH 评审 B-10：世界坐标轴面内转 30°、原点偏开光轴，再斜 15° / 5°
    CalibPlateData rot = tiltedPlate();
    rot.vecPose = {0.012, -0.008, 0.3, 15.0, 5.0, 30.0, 0.0};
    CalibTable calibRot;
    REQUIRE_MESSAGE(calibRot.setPlate(rot, &strErr), strErr.toStdString());
    RectifyMap mRot;
    REQUIRE_MESSAGE(calibRot.rectifyMap(640, 480, &mRot, &strErr), strErr.toStdString());
    const auto [nCmpRot, nMatchRot] = checkerMatch(rot, mRot);
    INFO("rot compared " << nCmpRot << " matched " << nMatchRot);
    REQUIRE(nCmpRot > 300);
    CHECK(nMatchRot >= nCmpRot * 98 / 100);
    CHECK(edgesInside(calibRot, rot, mRot));
    // 20261021 ZJH 评审 A-5：枕形畸变（κ > 0）四边中段往外鼓——画幅只看四角会切掉，按四条边采样不切
    CalibPlateData pin = tiltedPlate();
    pin.vecCamPar[1] = 4000.0;   // 20261021 ZJH 角上缩约 3.5%、边中段约 1.3%：边中段比四角外接框鼓出约 5 px
    pin.vecPose = {0.0, 0.0, 0.3, 0.0, 0.0, 0.0, 0.0};   // 20261021 ZJH 正拍：畸变是唯一往外鼓的因素
    CalibTable calibPin;
    REQUIRE_MESSAGE(calibPin.setPlate(pin, &strErr), strErr.toStdString());
    RectifyMap mPin;
    REQUIRE_MESSAGE(calibPin.rectifyMap(640, 480, &mPin, &strErr), strErr.toStdString());
    CHECK(edgesInside(calibPin, pin, mPin));
    const auto [nCmpPin, nMatchPin] = checkerMatch(pin, mPin);
    REQUIRE(nCmpPin > 300);
    CHECK(nMatchPin >= nCmpPin * 98 / 100);
    // 20261021 ZJH 评审 A-3：斜得很厉害时画幅按总像素封顶在原图的 1.5 倍以内（映射每像素约 12 字节）
    CalibPlateData steep = tiltedPlate();
    steep.vecPose = {0.0, 0.0, 0.3, 55.0, 0.0, 0.0, 0.0};
    CalibTable calibSteep;
    REQUIRE_MESSAGE(calibSteep.setPlate(steep, &strErr), strErr.toStdString());
    RectifyMap mSteep;
    REQUIRE_MESSAGE(calibSteep.rectifyMap(640, 480, &mSteep, &strErr), strErr.toStdString());
    INFO("steep " << mSteep.nWidth << " x " << mSteep.nHeight << " px " << mSteep.dPixelMm);
    CHECK(static_cast<double>(mSteep.nWidth) * mSteep.nHeight <= 1.5 * 640 * 480 * 1.02);
    CHECK(static_cast<double>(mSteep.nWidth) * mSteep.nHeight > 0.5 * 640 * 480);   // 20261021 ZJH 没缩过头
    CHECK(edgesInside(calibSteep, steep, mSteep));
    // 20261021 ZJH 评审 A-4：图幅与标定时不同就拒、说图幅
    CHECK_FALSE(calibRot.rectifyMap(320, 240, &mRot, &strErr));
    CHECK(strErr.contains(QStringLiteral("图幅")));
}

TEST_CASE("Q16c-P3 rectify map cache: a new plate calibration replaces the cached map, copies of the table keep their own map") {
    QString strErr;
    CalibTable calib;
    REQUIRE(calib.setPlate(tiltedPlate(), &strErr));
    RectifyMap m1;
    REQUIRE(calib.rectifyMap(640, 480, &m1, &strErr));
    const CalibTable copy = calib;   // 20261021 ZJH 拷贝（工位与试跑各持一份）
    // 20261021 ZJH 评审 B-9：换一份标定（离得更远 → 像素尺寸变大）后再要，必须是新的映射，不是缓存里旧的
    CalibPlateData farther = tiltedPlate();
    farther.vecPose = {0.0, 0.0, 0.45, 20.0, 0.0, 0.0, 0.0};
    REQUIRE(calib.setPlate(farther, &strErr));
    RectifyMap m2;
    REQUIRE(calib.rectifyMap(640, 480, &m2, &strErr));
    CHECK(m2.dPixelMm > m1.dPixelMm * 1.3);
    const auto [nCmp, nMatch] = checkerMatch(farther, m2);
    REQUIRE(nCmp > 300);
    CHECK(nMatch >= nCmp * 98 / 100);
    // 20261021 ZJH 拷贝出去的那份还是旧标定的映射
    RectifyMap mCopy;
    REQUIRE(copy.rectifyMap(640, 480, &mCopy, &strErr));
    CHECK(mCopy.dPixelMm == doctest::Approx(m1.dPixelMm));
    CHECK(mCopy.nWidth == m1.nWidth);
    // 20261021 ZJH 清掉标定：不出
    calib.clear();
    CHECK_FALSE(calib.rectifyMap(640, 480, &m2, &strErr));
}
