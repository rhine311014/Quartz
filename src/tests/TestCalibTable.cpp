// 20260913 ZJH M5 P1：标定模型承载（CalibTable / abi::ICalibView 的唯一实现）。
//
// 六组用例，每组照住一个**设计选择**，不是照住一行代码：
//   ① 坐标口径——ICalibView.h 头注定的那条约定（像素侧 (row, col)、世界侧 X∥col / Y∥row）。
//      这条一旦被后人"顺手改正"成 X∥row，所有读数会静默地把长宽调包，而多数测试图是方的、看不出来。
//      所以这里特意用**非方形**的比例与偏移，把两个轴分开钉死。
//   ② N 点仿射——解出来的模型对**没参与解算**的新点也准（这才叫标定，不是插值）。
//   ③ 投影优于仿射的**对照**——合成一组带平面透视的点，投影残差必须显著低于仿射。
//      只报"我的残差是 0.001"证明不了模型有用，必须证明换成弱模型就明显更差。
//   ④ 长度与面积换算——各向异性下长度**依方向而变**、面积按行列式缩放。这是 lengthMmAt 一定要
//      带方向参数的理由；若哪天有人把它简化成"长度 × mmPerPixel"，这一组立刻红。
//   ⑤ 标定板模式（非线性）——正反往返闭合，且**畸变确实生效**：精确映射与一阶近似必须拉得开距离。
//      这一条是整个非线性路径的存在证明；若 pixelToWorldMm 悄悄退化成走仿射矩阵，它会红。
//   ⑥ 文件与错误路径——load(save()) 三种模式逐字段恒等；非法输入一律拒绝且**不留半套模型**。
#include <doctest/doctest.h>
#include "CalibTable.h"
#include "StationRunner.h"   // 20260913 ZJH 工位注入那一组用例：RunContext::pCalib 的生产来源
#include "ToolRegistry.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>
#include <cmath>
#include <limits>

using namespace quartz::vision;

namespace {

constexpr double kPi = 3.14159265358979323846;

// 20260913 ZJH 合成一个已知仿射：世界 = A·像素 + t，口径与 ICalibView 一致（输入 (row, col)、输出 (X, Y)）
struct AffineTruth {
    double dA = 0.0, dB = 0.0, dTx = 0.0;      // X = a·row + b·col + tx
    double dC = 0.0, dD = 0.0, dTy = 0.0;      // Y = c·row + d·col + ty
    void map(double dRow, double dCol, double* pX, double* pY) const {
        *pX = dA * dRow + dB * dCol + dTx;
        *pY = dC * dRow + dD * dCol + dTy;
    }
};

// 20260913 ZJH 比例 s + 旋转 θ 的相似变换。注意 X 跟 col 走、Y 跟 row 走（口径约定）
AffineTruth similarityTruth(double dScale, double dThetaRad, double dTx, double dTy) {
    AffineTruth t;
    t.dA = dScale * std::sin(dThetaRad);       // ∂X/∂row
    t.dB = dScale * std::cos(dThetaRad);       // ∂X/∂col
    t.dTx = dTx;
    t.dC = dScale * std::cos(dThetaRad);       // ∂Y/∂row
    t.dD = -dScale * std::sin(dThetaRad);      // ∂Y/∂col
    t.dTy = dTy;
    return t;
}

// 20260913 ZJH 在一片像素区域上撒 3×3 网格，按真值生成点对
QVector<CalibPointPair> gridPairs(const AffineTruth& truth, double dRow0, double dCol0, double dStep) {
    QVector<CalibPointPair> vec;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            CalibPointPair p;
            p.dRow = dRow0 + i * dStep;
            p.dCol = dCol0 + j * dStep;
            truth.map(p.dRow, p.dCol, &p.dXMm, &p.dYMm);
            vec.push_back(p);
        }
    }
    return vec;
}

// 20260913 ZJH 一份物理上讲得通的针孔 + 除式畸变相机：8 mm 镜头、7.4 µm 像元、652×494、
// 世界平面在光轴前 300 mm。κ 取 −1000 —— 这是 HALCON 标定示例里常见的量级，足以在画面角上产生几个像素的畸变
CalibPlateData syntheticPlate() {
    CalibPlateData plate;
    plate.strCameraType = QStringLiteral("area_scan_division");
    plate.vecCamPar = {0.008, -1000.0, 7.4e-6, 7.4e-6, 326.0, 247.0, 652.0, 494.0};
    plate.vecPose   = {0.0, 0.0, 0.3, 0.0, 0.0, 0.0, 0.0};
    plate.strPlateDescr = QStringLiteral("caltab_650um.descr");
    plate.nImageWidth = 652;
    plate.nImageHeight = 494;
    plate.nPoseCount = 12;
    return plate;
}

QString tempCalibPath() {
    return QDir::tempPath() + QStringLiteral("/quartz_calib_") + QUuid::createUuid().toString(QUuid::Id128)
           + QStringLiteral(".calib.json");
}

}   // namespace

// ============================================================================
// ① 坐标口径
// ============================================================================
// 20260913 ZJH 这一组是全文件的地基。约定是「像素 (row, col) → 世界 (X, Y)，且 X 平行于 col、Y 平行于 row」，
// 于是 scale 模式的矩阵必然是 [0 s 0; s 0 0]（行列式为负）。故意用 row 与 col 不相等的点来查——
// 若哪天有人把两轴换回去，用 (100,100) 这种对称点是查不出来的。
TEST_CASE("标定承载 ①: scale 模式的坐标口径与正反往返") {
    CalibTable calib;
    CHECK_FALSE(calib.hasScale());
    CHECK(calib.mode() == CalibMode::None);

    QString strErr;
    REQUIRE(calib.setScale(0.05, &strErr));
    CHECK(calib.hasScale());
    CHECK(calib.mode() == CalibMode::Scale);
    CHECK_FALSE(calib.nonlinear());                       // 比例模型就是矩阵本身，不是近似
    CHECK(calib.mmPerPixel() == doctest::Approx(0.05));

    // X 跟着 col 走、Y 跟着 row 走：(row=200, col=100) → (X=5, Y=10)，两个数不相等才查得出调包
    double dX = 0.0, dY = 0.0;
    REQUIRE(calib.pixelToWorldMm(200.0, 100.0, &dX, &dY));
    CHECK(dX == doctest::Approx(100.0 * 0.05));
    CHECK(dY == doctest::Approx(200.0 * 0.05));

    double dRow = 0.0, dCol = 0.0;
    REQUIRE(calib.worldMmToPixel(dX, dY, &dRow, &dCol));
    CHECK(dRow == doctest::Approx(200.0).epsilon(1e-12));
    CHECK(dCol == doctest::Approx(100.0).epsilon(1e-12));

    // worldFromPixel() 交出的矩阵必须与点级映射同一个答案（同一模型的两个取数口，不许分家）
    double dMy = 0.0;
    const double dMx = calib.worldFromPixel().AffineTransPoint2d(200.0, 100.0, &dMy);
    CHECK(dMx == doctest::Approx(dX));
    CHECK(dMy == doctest::Approx(dY));
}

// 20260913 ZJH 没有标定时的行为：不是「随便返回点什么」，而是一套确定的契约——
// hasScale 假、换算全部失败并写 NaN、worldFromPixel 仍然给一个**能用**的单位阵（不是无效句柄）。
// 最后一条尤其要紧：默认构造的 HHomMat2D 是无效句柄，交出去让调用方一用就炸，且现场分不清是"没标定"还是"坏了"
TEST_CASE("标定承载 ①: 无标定时的契约（换算失败写 NaN，矩阵仍可用）") {
    const CalibTable calib;
    CHECK_FALSE(calib.hasScale());
    CHECK(calib.mmPerPixel() == 0.0);
    CHECK_FALSE(calib.nonlinear());

    double dX = 1.0, dY = 2.0;
    CHECK_FALSE(calib.pixelToWorldMm(10.0, 20.0, &dX, &dY));
    CHECK(std::isnan(dX));
    CHECK(std::isnan(dY));
    double dRow = 1.0, dCol = 2.0;
    CHECK_FALSE(calib.worldMmToPixel(1.0, 2.0, &dRow, &dCol));
    CHECK(std::isnan(dRow));
    CHECK(std::isnan(dCol));
    CHECK(std::isnan(calib.lengthMmAt(10.0, 20.0, 100.0, 0.0)));
    CHECK(std::isnan(calib.areaMm2At(10.0, 20.0, 100.0)));

    // 单位阵能直接用而不抛：这一句就是"不是无效句柄"的判据
    double dMy = 0.0;
    const double dMx = calib.worldFromPixel().AffineTransPoint2d(7.0, 9.0, &dMy);
    CHECK(dMx == doctest::Approx(7.0));
    CHECK(dMy == doctest::Approx(9.0));
}

// ============================================================================
// ② N 点仿射
// ============================================================================
// 20260913 ZJH 判据是「对**没参与解算**的新点也准」。用解算点本身去验只能证明拟合器没写反，
// 证明不了这套参数能外推——而现场恰恰是拿标定点之外的位置在量。
TEST_CASE("标定承载 ②: 九点仿射对未参与解算的新点仍精确") {
    const AffineTruth truth = similarityTruth(0.05, 20.0 * kPi / 180.0, 10.0, -20.0);
    const QVector<CalibPointPair> vecPts = gridPairs(truth, 50.0, 80.0, 120.0);
    REQUIRE(vecPts.size() == 9);

    CalibTable calib;
    QString strErr;
    REQUIRE_MESSAGE(calib.setNPoint(vecPts, false, &strErr), strErr.toStdString());
    CHECK(calib.mode() == CalibMode::NPoint);
    CHECK_FALSE(calib.projective());
    CHECK_FALSE(calib.nonlinear());                       // 仿射模型下矩阵就是模型本身

    // 标称比例 = √|雅可比行列式|，相似变换下正好等于 s，与旋转角无关
    CHECK(calib.mmPerPixel() == doctest::Approx(0.05).epsilon(1e-9));

    // 新点：刻意落在网格**之外**（网格是 row 50..290 / col 80..320）
    for (const QPair<double, double>& pt : QVector<QPair<double, double>>{{17.0, 400.0}, {333.0, 44.0}}) {
        double dTruthX = 0.0, dTruthY = 0.0;
        truth.map(pt.first, pt.second, &dTruthX, &dTruthY);
        double dX = 0.0, dY = 0.0;
        REQUIRE(calib.pixelToWorldMm(pt.first, pt.second, &dX, &dY));
        CHECK(dX == doctest::Approx(dTruthX).epsilon(1e-9));
        CHECK(dY == doctest::Approx(dTruthY).epsilon(1e-9));
        // 反向也要闭合，否则 worldMmToPixel 用错了逆矩阵而正向看不出来
        double dRow = 0.0, dCol = 0.0;
        REQUIRE(calib.worldMmToPixel(dTruthX, dTruthY, &dRow, &dCol));
        CHECK(dRow == doctest::Approx(pt.first).epsilon(1e-9));
        CHECK(dCol == doctest::Approx(pt.second).epsilon(1e-9));
    }

    // 真值本来就是仿射，残差应当是数值噪声级别
    REQUIRE(calib.residual().valid());
    CHECK(calib.residual().nCount == 9);
    CHECK(calib.residual().dRmsMm < 1e-9);
    CHECK(calib.residual().dRmsPx < 1e-9);
}

// ============================================================================
// ③ 投影优于仿射的对照
// ============================================================================
// 20260913 ZJH 这一条是**存在证明**，不是精度报告。合成一组带平面透视的点（相机没正对工件），
// 两种模型各解一遍：投影残差必须比仿射低两个数量级以上。若哪天投影分支被短路成仿射，这一条立刻红。
TEST_CASE("标定承载 ③: 带透视的点上，投影模型显著优于仿射（对照判据）") {
    // 世界 = (A·像素 + t) / w，w = 1 + p·row + q·col。p、q 就是透视项
    const double dP = 4.0e-4, dQ = -2.5e-4;
    const AffineTruth lin = similarityTruth(0.05, 12.0 * kPi / 180.0, 3.0, -7.0);
    QVector<CalibPointPair> vecPts;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            CalibPointPair p;
            p.dRow = 40.0 + i * 180.0;
            p.dCol = 60.0 + j * 200.0;
            double dLx = 0.0, dLy = 0.0;
            lin.map(p.dRow, p.dCol, &dLx, &dLy);
            const double dW = 1.0 + dP * p.dRow + dQ * p.dCol;
            REQUIRE(std::fabs(dW) > 1e-6);
            p.dXMm = dLx / dW;
            p.dYMm = dLy / dW;
            vecPts.push_back(p);
        }
    }

    CalibTable affine, proj;
    QString strErr;
    REQUIRE_MESSAGE(affine.setNPoint(vecPts, false, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(proj.setNPoint(vecPts, true, &strErr), strErr.toStdString());
    CHECK(proj.projective());
    CHECK(proj.nonlinear());                              // 投影下 worldFromPixel() 只是一阶近似，要说清楚

    const double dAffineRms = affine.residual().dRmsMm;
    const double dProjRms = proj.residual().dRmsMm;
    INFO("仿射残差 ", dAffineRms, " mm，投影残差 ", dProjRms, " mm");
    CHECK(dProjRms < 1e-9);                               // 真值就是投影，投影模型应当拟到数值噪声
    CHECK(dAffineRms > 1e-3);                             // 仿射装不下透视项，必须明显吃亏
    CHECK(dProjRms * 1.0e2 < dAffineRms);                 // 两者至少差两个数量级

    // 投影模式的正反往返也要闭合（逆变换是**把点对反过来再拟一次**解出来的，不是求逆矩阵，必须单独查）
    double dX = 0.0, dY = 0.0, dRow = 0.0, dCol = 0.0;
    REQUIRE(proj.pixelToWorldMm(250.0, 300.0, &dX, &dY));
    REQUIRE(proj.worldMmToPixel(dX, dY, &dRow, &dCol));
    CHECK(dRow == doctest::Approx(250.0).epsilon(1e-7));
    CHECK(dCol == doctest::Approx(300.0).epsilon(1e-7));
}

// ============================================================================
// ④ 长度与面积换算
// ============================================================================
// 20260913 ZJH 各向异性（sx ≠ sy）下，同一段像素长度换算成 mm **依方向而变**——这正是 lengthMmAt
// 必须带方向参数的理由。若有人把它简化成「长度 × mmPerPixel」，横竖两个方向会得到同一个数，这一组红。
TEST_CASE("标定承载 ④: 各向异性下长度依方向而变、面积按行列式缩放") {
    const double dSx = 0.05, dSy = 0.02;                  // X（沿 col）粗、Y（沿 row）细，差 2.5 倍
    AffineTruth truth;
    truth.dA = 0.0;  truth.dB = dSx; truth.dTx = 0.0;     // X = sx·col
    truth.dC = dSy;  truth.dD = 0.0; truth.dTy = 0.0;     // Y = sy·row
    CalibTable calib;
    QString strErr;
    REQUIRE_MESSAGE(calib.setNPoint(gridPairs(truth, 30.0, 40.0, 150.0), false, &strErr), strErr.toStdString());

    const double dLenPx = 200.0;
    // 方向 0 rad = 沿 +col（方向向量 (−sin, cos) = (0, 1)）→ 按 sx 换算
    CHECK(calib.lengthMmAt(200.0, 300.0, dLenPx, 0.0) == doctest::Approx(dLenPx * dSx).epsilon(1e-9));
    // 方向 π/2 = 沿 −row → 按 sy 换算
    CHECK(calib.lengthMmAt(200.0, 300.0, dLenPx, kPi / 2.0) == doctest::Approx(dLenPx * dSy).epsilon(1e-9));
    // 45° 上两者混合，必然落在两个极值之间（不等于任何一个，才说明它真的按方向在算）
    const double dDiag = calib.lengthMmAt(200.0, 300.0, dLenPx, kPi / 4.0);
    CHECK(dDiag > dLenPx * dSy);
    CHECK(dDiag < dLenPx * dSx);

    // 面积按 |雅可比行列式| = sx·sy 缩放；标称比例是它的平方根（几何平均），不是 sx 也不是 sy
    CHECK(calib.areaMm2At(200.0, 300.0, 1000.0) == doctest::Approx(1000.0 * dSx * dSy).epsilon(1e-9));
    CHECK(calib.mmPerPixel() == doctest::Approx(std::sqrt(dSx * dSy)).epsilon(1e-9));
}

// ============================================================================
// ⑤ 标定板模式（非线性）
// ============================================================================
// 20260913 ZJH 两条判据：正反往返闭合（走的是 image_points_to_world_plane 与 位姿+project_3d_point
// 两条**完全不同**的 HALCON 路径，闭合才说明两边的坐标系与单位都对齐了），
// 以及**畸变确实生效**——精确映射与一阶近似在画面角上必须拉开可测的距离。
// 后一条是整个非线性路径的存在证明：若 pixelToWorldMm 悄悄退化成走仿射矩阵，两者会完全相等，这一条红。
TEST_CASE("标定承载 ⑤: 标定板模式的往返闭合，且非线性确实生效") {
    CalibTable calib;
    QString strErr;
    REQUIRE_MESSAGE(calib.setPlate(syntheticPlate(), &strErr), strErr.toStdString());
    CHECK(calib.mode() == CalibMode::Plate);
    CHECK(calib.nonlinear());
    CHECK(calib.mmPerPixel() > 0.0);

    // 主点附近映到世界原点附近（位姿的平移是 (0, 0, 0.3) m，光轴正对世界原点）
    double dX0 = 0.0, dY0 = 0.0;
    REQUIRE(calib.pixelToWorldMm(247.0, 326.0, &dX0, &dY0));
    CHECK(std::fabs(dX0) < 1e-6);
    CHECK(std::fabs(dY0) < 1e-6);

    // 往返：画面四处取点，像素 → 世界 → 像素必须回到原处
    const QVector<QPair<double, double>> vecProbe = {{20.0, 30.0}, {470.0, 620.0}, {247.0, 326.0}, {100.0, 550.0}};
    for (const QPair<double, double>& pt : vecProbe) {
        double dX = 0.0, dY = 0.0, dRow = 0.0, dCol = 0.0;
        REQUIRE(calib.pixelToWorldMm(pt.first, pt.second, &dX, &dY));
        REQUIRE(calib.worldMmToPixel(dX, dY, &dRow, &dCol));
        CHECK(dRow == doctest::Approx(pt.first).epsilon(1e-6));
        CHECK(dCol == doctest::Approx(pt.second).epsilon(1e-6));
    }

    // 非线性存在证明：画面角上，精确映射与 worldFromPixel() 的一阶近似必须差出可测的量
    double dExactX = 0.0, dExactY = 0.0;
    REQUIRE(calib.pixelToWorldMm(10.0, 10.0, &dExactX, &dExactY));
    double dApproxY = 0.0;
    const double dApproxX = calib.worldFromPixel().AffineTransPoint2d(10.0, 10.0, &dApproxY);
    const double dGapMm = std::hypot(dExactX - dApproxX, dExactY - dApproxY);
    INFO("画面角上 精确 vs 一阶近似 相差 ", dGapMm, " mm");
    CHECK(dGapMm > 0.05);                                 // κ=−1000 在 652×494 上足以产生 0.05 mm 以上的差
    // 而在锚点（图像中心）附近两者应当几乎重合——差异确实来自畸变，不是矩阵拟错了
    double dCenterX = 0.0, dCenterY = 0.0;
    REQUIRE(calib.pixelToWorldMm(246.5, 325.5, &dCenterX, &dCenterY));
    double dCApproxY = 0.0;
    const double dCApproxX = calib.worldFromPixel().AffineTransPoint2d(246.5, 325.5, &dCApproxY);
    CHECK(std::hypot(dCenterX - dCApproxX, dCenterY - dCApproxY) < dGapMm * 0.5);
}

// ============================================================================
// ⑥ 文件与错误路径
// ============================================================================
// 20260913 ZJH load(save()) 逐字段恒等，三种模式各走一轮。派生矩阵一律不入文件、读回来现算，
// 所以这一条同时也在查「现算的结果与存盘那一刻一致」。
TEST_CASE("标定承载 ⑥: 三种模式 load(save()) 恒等") {
    const AffineTruth truth = similarityTruth(0.04, -33.0 * kPi / 180.0, -5.0, 12.0);
    QVector<CalibTable> vecCases;
    QString strErr;
    {
        CalibTable c;
        REQUIRE(c.setScale(0.0123, &strErr));
        c.setMapNote(QStringLiteral("比例标定：拿 10 mm 量块量出 813 px"));   // 20261111 ZJH 逐层接口（旧的主层 setNote 已删）
        vecCases.push_back(c);
    }
    {
        CalibTable c;
        REQUIRE_MESSAGE(c.setNPoint(gridPairs(truth, 25.0, 35.0, 140.0), false, &strErr), strErr.toStdString());
        vecCases.push_back(c);
    }
    {
        CalibTable c;
        REQUIRE_MESSAGE(c.setPlate(syntheticPlate(), &strErr), strErr.toStdString());
        CalibResidual r;
        r.nCount = 12; r.dRmsPx = 0.031; r.dMaxPx = 0.078; r.dRmsMm = 0.0009; r.dMaxMm = 0.0021;
        c.setIntrinsicsResidual(r);                                 // 板标定的重投影残差由求解器补，这里模拟它
        vecCases.push_back(c);
    }

    for (const CalibTable& src : vecCases) {
        const QString strPath = tempCalibPath();
        REQUIRE_MESSAGE(src.save(strPath, &strErr), strErr.toStdString());
        CalibTable dst;
        REQUIRE_MESSAGE(dst.load(strPath, &strErr), strErr.toStdString());
        CHECK(dst.mode() == src.mode());
        CHECK(dst.note() == src.note());
        CHECK(dst.projective() == src.projective());
        CHECK(dst.mmPerPixel() == doctest::Approx(src.mmPerPixel()).epsilon(1e-12));
        CHECK(dst.points().size() == src.points().size());
        CHECK(dst.plate().strCameraType == src.plate().strCameraType);
        CHECK(dst.plate().vecCamPar == src.plate().vecCamPar);
        CHECK(dst.plate().vecPose == src.plate().vecPose);
        CHECK(dst.plate().nPoseCount == src.plate().nPoseCount);
        CHECK(dst.residual().nCount == src.residual().nCount);
        CHECK(dst.residual().dRmsPx == doctest::Approx(src.residual().dRmsPx));
        CHECK(dst.residual().dRmsMm == doctest::Approx(src.residual().dRmsMm));
        // 20260913 ZJH 最有力的一条：读回来的模型对同一个点给出**逐位相同**的答案。
        // 只比字段相等的话，派生矩阵重算时的任何差错都查不出来
        double dX1 = 0.0, dY1 = 0.0, dX2 = 0.0, dY2 = 0.0;
        REQUIRE(src.pixelToWorldMm(123.0, 234.0, &dX1, &dY1));
        REQUIRE(dst.pixelToWorldMm(123.0, 234.0, &dX2, &dY2));
        CHECK(dX1 == doctest::Approx(dX2).epsilon(1e-12));
        CHECK(dY1 == doctest::Approx(dY2).epsilon(1e-12));
        // 20261111 ZJH P4 裁定：按内容写最低版本——单层、比例 X = Y、基于原始像素的标定写 version 1（已发布的 1.0.0 也读得了）：
        // 只写**当前那一层**（顶层 mode + 对应块），另一种块不许写（写了会让人以为它也生效）
        QFile f(strPath);
        REQUIRE(f.open(QIODevice::ReadOnly));
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        f.close();
        CHECK(o.value(QStringLiteral("unit")).toString() == QStringLiteral("mm"));
        CHECK(o.value(QStringLiteral("version")).toInt() == 1);
        CHECK(o.value(QStringLiteral("mode")).toString() == calibModeToString(src.mode()));
        int nBlocks = 0;
        for (const QString& strKey : {QStringLiteral("scale"), QStringLiteral("nPoint"), QStringLiteral("plate")}) if (o.contains(strKey)) ++nBlocks;
        CHECK(nBlocks == 1);
        CHECK_FALSE(o.contains(QStringLiteral("intrinsics")));
        CHECK_FALSE(o.contains(QStringLiteral("mapping")));
        QFile::remove(strPath);
    }
}

// 20260913 ZJH 非法输入必须**拒绝**并且原状态不变。后半句同样要紧：装载失败后留下半套模型，
// 现场会拿着一个「看起来有标定」的工位量出错值，比直接报错危险得多。
TEST_CASE("标定承载 ⑥: 非法输入一律拒绝，且不留半套模型") {
    CalibTable calib;
    QString strErr;
    REQUIRE(calib.setScale(0.05, &strErr));               // 先装一份好的，后面每次失败都要回到它

    auto stillGood = [&calib]() {
        double dX = 0.0, dY = 0.0;
        return calib.mode() == CalibMode::Scale && calib.mmPerPixel() == doctest::Approx(0.05)
               && calib.pixelToWorldMm(100.0, 200.0, &dX, &dY) && dX == doctest::Approx(10.0);
    };

    CHECK_FALSE(calib.setScale(0.0, &strErr));            // 比例为 0：所有读数会变成 0，是最难查的错值
    CHECK(stillGood());
    CHECK_FALSE(calib.setScale(-1.0, &strErr));
    CHECK(stillGood());
    CHECK_FALSE(calib.setScale(std::nan(""), &strErr));
    CHECK(stillGood());

    const AffineTruth truth = similarityTruth(0.05, 0.0, 0.0, 0.0);
    QVector<CalibPointPair> vecTwo = gridPairs(truth, 0.0, 0.0, 100.0);
    vecTwo.resize(2);
    CHECK_FALSE(calib.setNPoint(vecTwo, false, &strErr));  // 仿射要 3 点
    CHECK(stillGood());
    QVector<CalibPointPair> vecThree = gridPairs(truth, 0.0, 0.0, 100.0);
    vecThree.resize(3);
    CHECK_FALSE(calib.setNPoint(vecThree, true, &strErr));  // 投影要 4 点
    CHECK(stillGood());

    QVector<CalibPointPair> vecNaN = gridPairs(truth, 0.0, 0.0, 100.0);
    vecNaN[4].dXMm = std::nan("");
    CHECK_FALSE(calib.setNPoint(vecNaN, false, &strErr));
    CHECK(stillGood());

    // 20260913 ZJH 共线点：数学上无解（雅可比退化）。这一条挡的是现场最常犯的错——
    // 沿一条直线走位采九点，看着采了九个，实际只约束住一个方向
    QVector<CalibPointPair> vecLine;
    for (int i = 0; i < 5; ++i) {
        CalibPointPair p;
        p.dRow = 100.0;                                    // 全在同一行上
        p.dCol = 50.0 * i;
        truth.map(p.dRow, p.dCol, &p.dXMm, &p.dYMm);
        vecLine.push_back(p);
    }
    CHECK_FALSE(calib.setNPoint(vecLine, false, &strErr));
    CHECK(stillGood());

    CalibPlateData bad = syntheticPlate();
    // 20260913 ZJH 这个名字**不存在**——真正的物侧远心 + 倾斜叫 area_scan_tilt_object_side_telecentric_division。
    // 拼错型号必须当场拒绝：HALCON 那边对未知型号的反应不见得是干脆的报错
    bad.strCameraType = QStringLiteral("area_scan_telecentric_tilt_division");
    CHECK_FALSE(calib.setPlate(bad, &strErr));
    CHECK(stillGood());
    // 20260913 ZJH 长度不符是本模块最危险的一类错：多一个数或少一个数，后面每个参数都错位一格，
    // 于是 Cx 的位置上读到的是 Tilt，程序照跑、读数静默地错。槽位表就是为挡它而存在的
    bad = syntheticPlate();
    bad.vecCamPar.push_back(0.0);
    CHECK_FALSE(calib.setPlate(bad, &strErr));
    CHECK(stillGood());
    // 20260913 ZJH 型号换成参数更多的那一种、数值却没跟着换：同样必须被长度校验挡住
    bad = syntheticPlate();
    bad.strCameraType = QStringLiteral("area_scan_tilt_object_side_telecentric_division");
    CHECK_FALSE(calib.setPlate(bad, &strErr));
    CHECK(stillGood());
    bad = syntheticPlate();
    bad.vecPose.resize(6);                                 // 位姿必须 7 元
    CHECK_FALSE(calib.setPlate(bad, &strErr));
    CHECK(stillGood());
    bad = syntheticPlate();
    bad.vecCamPar.clear();
    CHECK_FALSE(calib.setPlate(bad, &strErr));
    CHECK(stillGood());
    bad = syntheticPlate();
    bad.nImageWidth = 0;
    CHECK_FALSE(calib.setPlate(bad, &strErr));
    CHECK(stillGood());

    // 文件层：版本不认识、模式不认识，都必须响亮地拒绝而不是读进认得的那部分
    // （20261111 ZJH 两层共存后认 1 与 2，所以「比本程序新」从 2 改成 3）
    QJsonObject oBadVer;
    oBadVer.insert(QStringLiteral("version"), 3);
    oBadVer.insert(QStringLiteral("mode"), QStringLiteral("scale"));
    CHECK_FALSE(calib.fromJson(oBadVer, &strErr));
    CHECK(stillGood());
    QJsonObject oBadMode;
    oBadMode.insert(QStringLiteral("version"), 1);
    oBadMode.insert(QStringLiteral("mode"), QStringLiteral("chessboard"));
    CHECK_FALSE(calib.fromJson(oBadMode, &strErr));
    CHECK(stillGood());
    CHECK_FALSE(calib.load(QDir::tempPath() + QStringLiteral("/quartz_no_such_calib_file.json"), &strErr));
    CHECK(stillGood());
}

// 20260913 ZJH 镜头型号槽位表。这一组守的是「表本身没抄错」：14 种面阵型号一个不少，
// 每种的参数**个数**与文档一致，且三处最容易记错的地方（远心首参是放大倍率、物侧远心+倾斜确实存在、
// 像侧远心没有 ImagePlaneDist）各有一条直接判据。
// 参照 HALCON 26.05 doc/html/reference/operators/toc_calibration.html 的 Camera Parameters 一节
TEST_CASE("标定承载 ⑥: 镜头型号槽位表与文档一致") {
    CHECK(calibCameraTypes().size() == 14);
    for (const QString& strType : calibCameraTypes()) {
        CHECK(calibCameraTypeValid(strType));
        CHECK_FALSE(calibCamParSlots(strType).isEmpty());
    }
    CHECK_FALSE(calibCameraTypeValid(QStringLiteral("line_scan_division")));   // 线扫不在本阶段
    CHECK(calibCamParSlots(QStringLiteral("no_such_type")).isEmpty());

    // 参数个数：除式 8、多项式 12、倾斜多 3（ImagePlaneDist/Tilt/Rot）、像侧远心只多 2（无 ImagePlaneDist）
    CHECK(calibCamParSlots(QStringLiteral("area_scan_division")).size() == 8);
    CHECK(calibCamParSlots(QStringLiteral("area_scan_polynomial")).size() == 12);
    CHECK(calibCamParSlots(QStringLiteral("area_scan_tilt_division")).size() == 11);
    CHECK(calibCamParSlots(QStringLiteral("area_scan_tilt_polynomial")).size() == 15);
    CHECK(calibCamParSlots(QStringLiteral("area_scan_tilt_image_side_telecentric_division")).size() == 10);
    CHECK(calibCamParSlots(QStringLiteral("area_scan_tilt_object_side_telecentric_division")).size() == 11);

    // ① 物侧远心的首参是**放大倍率**不是焦距（量纲都不同，填错了标定必然发散）
    CHECK(calibCamParSlots(QStringLiteral("area_scan_telecentric_division")).first() == CamParSlot::Magnification);
    CHECK(calibCamParSlots(QStringLiteral("area_scan_division")).first() == CamParSlot::Focus);
    // ② 远心与倾斜**可以组合**——半导体最常用的那一档，别按「二选一」设计
    CHECK(calibCameraTypeValid(QStringLiteral("area_scan_tilt_object_side_telecentric_polynomial")));
    // ③ 像侧远心 + 倾斜没有 ImagePlaneDist，物侧远心 + 倾斜有
    CHECK_FALSE(calibCamParSlots(QStringLiteral("area_scan_tilt_image_side_telecentric_division"))
                    .contains(CamParSlot::ImagePlaneDist));
    CHECK(calibCamParSlots(QStringLiteral("area_scan_tilt_object_side_telecentric_division"))
              .contains(CamParSlot::ImagePlaneDist));

    // 拼给 HALCON 的完整 tuple：第一元是型号字符串，其后是数值，长度 = 槽位数 + 1
    const QVector<double> vecPar = {0.008, -1000.0, 7.4e-6, 7.4e-6, 326.0, 247.0, 652.0, 494.0};
    const HalconCpp::HTuple tup = calibMakeCamParTuple(QStringLiteral("area_scan_division"), vecPar);
    REQUIRE(tup.Length() == 9);
    QString strBack;
    QVector<double> vecBack;
    REQUIRE(calibSplitCamParTuple(tup, &strBack, &vecBack));
    CHECK(strBack == QStringLiteral("area_scan_division"));
    CHECK(vecBack == vecPar);
    // 老式（不带型号）的 tuple 必须被识别为「拆不出型号」而不是猜一个——猜错会让所有换算静默错位
    QString strDummy;
    CHECK_FALSE(calibSplitCamParTuple(calibVecToTuple(vecPar), &strDummy, &vecBack));
}

// 20260913 ZJH 工位注入：`RunContext::pCalib` 的**生产来源**就是这一处。没有它，标定做得再准也到不了算子手里。
// 三条判据：工位定义指了标定文件就加载得到、指了一个坏路径不让整站起不来（只是没有标定）、
// 不指就是没有。第二条尤其要紧——整条产线不该因为一个工位的标定文件坏了就起不来
TEST_CASE("标定承载 ⑥: 工位按定义加载标定（RunContext::pCalib 的生产来源）") {
    const QString strPath = tempCalibPath();
    CalibTable src;
    QString strErr;
    REQUIRE(src.setScale(0.0075, &strErr));
    REQUIRE_MESSAGE(src.save(strPath, &strErr), strErr.toStdString());

    ToolRegistry registry;
    StationDef def;
    def.strName = QStringLiteral("站1");

    SUBCASE("指了标定文件 → 加载得到，且数值与存进去的一致") {
        def.strCalibration = strPath;
        StationRunner runner(def, registry);
        const quartz::abi::ICalibView* pCalib = runner.calibration();
        REQUIRE(pCalib != nullptr);
        CHECK(pCalib->hasScale());
        CHECK(pCalib->mmPerPixel() == doctest::Approx(0.0075));
        double dX = 0.0, dY = 0.0;
        REQUIRE(pCalib->pixelToWorldMm(0.0, 100.0, &dX, &dY));
        CHECK(dX == doctest::Approx(0.75));
    }
    SUBCASE("路径坏了 → 没有标定，但工位本身照样建得出来") {
        def.strCalibration = QDir::tempPath() + QStringLiteral("/quartz_no_such.calib.json");
        StationRunner runner(def, registry);
        CHECK(runner.calibration() == nullptr);
        CHECK(runner.def().strName == QStringLiteral("站1"));
    }
    SUBCASE("没指 → 没有标定") {
        StationRunner runner(def, registry);
        CHECK(runner.calibration() == nullptr);
    }
    QFile::remove(strPath);
}

// 20260913 ZJH 单位：ABI 与文件一律 mm，µm 只在最外层出现。往返必须精确
TEST_CASE("标定承载 ⑥: mm 与 µm 换算") {
    CHECK(CalibTable::unitValid(QStringLiteral("mm")));
    CHECK(CalibTable::unitValid(QStringLiteral("um")));
    CHECK_FALSE(CalibTable::unitValid(QStringLiteral("inch")));
    CHECK(CalibTable::mmToUnit(0.25, QStringLiteral("um")) == doctest::Approx(250.0));
    CHECK(CalibTable::mmToUnit(0.25, QStringLiteral("mm")) == doctest::Approx(0.25));
    CHECK(CalibTable::unitToMm(250.0, QStringLiteral("um")) == doctest::Approx(0.25));
    // 未知单位一律当 mm 处理（不抛、不返回 NaN）：单位是参数校验该挡的事，换算函数只做换算
    CHECK(CalibTable::mmToUnit(0.25, QStringLiteral("inch")) == doctest::Approx(0.25));
}

// ============================================================================
// ⑦ 20261111 P1：比例标定 X / Y 分开（手填像素当量）
// ============================================================================
// 20261111 ZJH 判据三条：① X ≠ Y 时各轴各乘各的、长度按方向、面积乘 sx·sy；② X = Y 时与 setScale(d) **逐位相同**
//（模型、点级映射、长度、面积、标称比例、worldFromPixel、存盘文件）；③ 非法输入拒绝且不留半套模型
TEST_CASE("标定承载 ⑦ P1: X / Y 分开的比例标定——各轴各乘各的，长度依方向、面积乘 sx·sy") {
    CalibTable calib;
    QString strErr;
    REQUIRE_MESSAGE(calib.setScaleXY(0.05, 0.02, &strErr), strErr.toStdString());
    CHECK(calib.hasScale());
    CHECK(calib.mode() == CalibMode::Scale);
    CHECK_FALSE(calib.nonlinear());                       // 比例模型就是矩阵本身
    CHECK(calib.scaleX() == 0.05);
    CHECK(calib.scaleY() == 0.02);
    // 标称比例：X ≠ Y 时取几何平均（与九点各向异性下「√|雅可比行列式|」同一口径）
    CHECK(calib.mmPerPixel() == doctest::Approx(std::sqrt(0.05 * 0.02)).epsilon(1e-12));

    // X 跟 col、Y 跟 row：(row=200, col=100) → (X=100·0.05, Y=200·0.02)
    double dX = 0.0, dY = 0.0;
    REQUIRE(calib.pixelToWorldMm(200.0, 100.0, &dX, &dY));
    CHECK(dX == doctest::Approx(100.0 * 0.05).epsilon(1e-12));
    CHECK(dY == doctest::Approx(200.0 * 0.02).epsilon(1e-12));
    double dRow = 0.0, dCol = 0.0;
    REQUIRE(calib.worldMmToPixel(dX, dY, &dRow, &dCol));   // 反向闭合：逆矩阵也要各轴各除各的
    CHECK(dRow == doctest::Approx(200.0).epsilon(1e-12));
    CHECK(dCol == doctest::Approx(100.0).epsilon(1e-12));
    // worldFromPixel 与点级映射同一个答案
    double dMy = 0.0;
    const double dMx = calib.worldFromPixel().AffineTransPoint2d(200.0, 100.0, &dMy);
    CHECK(dMx == doctest::Approx(dX).epsilon(1e-12));
    CHECK(dMy == doctest::Approx(dY).epsilon(1e-12));

    // 长度依方向：0 rad 沿 +col → sx；π/2 沿 −row → sy；任意角 θ：L·√((sx·cosθ)² + (sy·sinθ)²)
    const double dLen = 200.0;
    CHECK(calib.lengthMmAt(200.0, 300.0, dLen, 0.0) == doctest::Approx(dLen * 0.05).epsilon(1e-9));
    CHECK(calib.lengthMmAt(200.0, 300.0, dLen, kPi / 2.0) == doctest::Approx(dLen * 0.02).epsilon(1e-9));
    const double dTheta = 30.0 * kPi / 180.0;
    const double dExpect = dLen * std::sqrt(std::pow(0.05 * std::cos(dTheta), 2) + std::pow(0.02 * std::sin(dTheta), 2));
    CHECK(calib.lengthMmAt(200.0, 300.0, dLen, dTheta) == doctest::Approx(dExpect).epsilon(1e-9));
    // 面积 = 像素面积 × sx·sy
    CHECK(calib.areaMm2At(200.0, 300.0, 1000.0) == doctest::Approx(1000.0 * 0.05 * 0.02).epsilon(1e-9));

    // 存盘读回：两个比例都回来，且点级映射逐位相同
    const QString strPath = tempCalibPath();
    REQUIRE_MESSAGE(calib.save(strPath, &strErr), strErr.toStdString());
    CalibTable back;
    REQUIRE_MESSAGE(back.load(strPath, &strErr), strErr.toStdString());
    QFile::remove(strPath);
    CHECK(back.scaleX() == 0.05);
    CHECK(back.scaleY() == 0.02);
    double dBx = 0.0, dBy = 0.0;
    REQUIRE(back.pixelToWorldMm(200.0, 100.0, &dBx, &dBy));
    CHECK(dBx == dX);
    CHECK(dBy == dY);
    // 不是比例模式时两个 getter 给 0
    CalibTable plate;
    REQUIRE(plate.setPlate(syntheticPlate(), &strErr));
    CHECK(plate.scaleX() == 0.0);
    CHECK(plate.scaleY() == 0.0);
}

// 20261111 ZJH X = Y 必须与改之前（单个标量）逐位相同：这条是「老用户的结果不许变」的钉子
TEST_CASE("标定承载 ⑦ P1: X = Y 时与单标量比例标定逐位相同") {
    const double dS = 0.0123;
    CalibTable one, two;
    QString strErr;
    REQUIRE(one.setScale(dS, &strErr));
    REQUIRE(two.setScaleXY(dS, dS, &strErr));
    CHECK(one.mmPerPixel() == dS);                        // 标称比例就是 s 本身，不是 √(s·s) 的舍入
    CHECK(two.mmPerPixel() == one.mmPerPixel());
    // 点级映射：X = s·col、Y = s·row 精确到位（HALCON 仿射 0·row + s·col + 0）
    for (const QPair<double, double>& pt : QVector<QPair<double, double>>{{200.0, 100.0}, {7.5, 1234.25}, {0.0, 0.0}}) {
        double dX1 = 0.0, dY1 = 0.0, dX2 = 0.0, dY2 = 0.0;
        REQUIRE(one.pixelToWorldMm(pt.first, pt.second, &dX1, &dY1));
        REQUIRE(two.pixelToWorldMm(pt.first, pt.second, &dX2, &dY2));
        CHECK(dX1 == dS * pt.second);
        CHECK(dY1 == dS * pt.first);
        CHECK(dX2 == dX1);
        CHECK(dY2 == dY1);
        double dR1 = 0.0, dC1 = 0.0, dR2 = 0.0, dC2 = 0.0;
        REQUIRE(one.worldMmToPixel(dX1, dY1, &dR1, &dC1));
        REQUIRE(two.worldMmToPixel(dX1, dY1, &dR2, &dC2));
        CHECK(dR2 == dR1);
        CHECK(dC2 == dC1);
        CHECK(two.lengthMmAt(pt.first, pt.second, 150.0, 0.7) == one.lengthMmAt(pt.first, pt.second, 150.0, 0.7));
        CHECK(two.areaMm2At(pt.first, pt.second, 321.0) == one.areaMm2At(pt.first, pt.second, 321.0));
    }
    // 矩阵逐元相同
    const HalconCpp::HTuple tupA = one.worldFromPixel().ConvertToTuple();
    const HalconCpp::HTuple tupB = two.worldFromPixel().ConvertToTuple();
    REQUIRE(tupA.Length() == tupB.Length());
    for (int i = 0; i < static_cast<int>(tupA.Length()); ++i) CHECK(tupA[i].D() == tupB[i].D());
    // 存盘文件逐字节相同（X = Y 不能因为多了一个键而变样）
    // 20261111 ZJH 评审 m1：「做的时间」精确到秒、两张表各取一次，跨整秒会不等——比较时把两边映射块的 time 键拿掉（时间不是模型的一部分）
    QJsonObject oOne = one.toJson(), oTwo = two.toJson();
    for (QJsonObject* po : {&oOne, &oTwo}) { QJsonObject m = po->value(QStringLiteral("mapping")).toObject(); m.remove(QStringLiteral("time")); po->insert(QStringLiteral("mapping"), m); }
    CHECK(oOne == oTwo);
}

TEST_CASE("标定承载 ⑦ P1: X / Y 比例必须都是有限正数，拒绝时不留半套模型") {
    CalibTable calib;
    QString strErr;
    REQUIRE(calib.setScaleXY(0.05, 0.02, &strErr));
    auto stillGood = [&calib]() {
        double dX = 0.0, dY = 0.0;
        return calib.scaleX() == 0.05 && calib.scaleY() == 0.02 && calib.pixelToWorldMm(100.0, 200.0, &dX, &dY)
               && dX == doctest::Approx(10.0) && dY == doctest::Approx(2.0);
    };
    CHECK_FALSE(calib.setScaleXY(0.0, 0.02, &strErr));
    CHECK(stillGood());
    CHECK_FALSE(calib.setScaleXY(0.05, -0.02, &strErr));
    CHECK(stillGood());
    CHECK_FALSE(calib.setScaleXY(std::nan(""), 0.02, &strErr));
    CHECK(stillGood());
    CHECK_FALSE(calib.setScaleXY(0.05, std::numeric_limits<double>::infinity(), &strErr));
    CHECK(stillGood());
}
