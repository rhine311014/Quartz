// 20260913 ZJH M5-T2 Q1：标定质量评估。真图用例（HALCON 自带 calib_distorted + caltab_100mm）。
//
// 这一份守的不是「函数返回了东西」，而是四条**会算错却看不出来**的地方：
//   ① 不确定度与参数**一一对上**。σ 表和参数表是两个等长数组，配错位就是「焦距的 σ 报成了主点的」
//      ——报告看着完整、每一行都是错的。这里拿 MVTec 例程 calibrate_cameras_precision.hdev 里
//      硬编码的下标（除式 [2]=Sx、多项式 [6]=Sx / [9]=Cy）当地面真值，等于让 MVTec 独立验一遍
//      M5-T1 建的那张槽位表。
//   ② **残差与参数不确定度会指向相反的结论**——多项式在重投影上赢一个数量级，焦距的不确定度却大 28 倍。
//      这是「重投影误差不是精度」最直接的证据，也是本模块存在的全部理由。
//      另有一条「姿态越多、不确定度越小」，是取错 σ 列时会先塌的结构性护栏。
//   ③ 覆盖度随姿态数单调上升，且**凸包**而不是外接矩形——外接矩形会把「只沿对角线摆了几张」判成满覆盖。
//   ④ 样本不足时必须给**可执行的建议**且判为不可用。只给一个红灯而不说怎么办，等于没说。
#include <doctest/doctest.h>
#include "CalibSolver.h"
#include "PathExpand.h"
#include <QFileInfo>
#include <QString>
#include <algorithm>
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

CalibSolveReport solve(int nImages, const QString& strType, CalibTable* pOut) {
    CalibPlateInput in;
    in.strPlateDescr = QStringLiteral("${HALCONROOT}/calib/caltab_100mm.descr");
    in.vecImages = loadCalibImages(nImages);
    in.setup.strCameraType = strType;
    in.setup.dFocusMm = 5.0;          // 与 MVTec 例程给这批图的起始值一致
    in.setup.dPixelSizeUm = 9.3;
    return CalibSolver::solvePlate(in, pOut);
}

// 20260913 ZJH 按槽位取一条不确定度。找不到就让用例响亮地失败，而不是悄悄跳过
const CalibParamUncertainty& bySlot(const CalibQualityReport& rep, CamParSlot slot) {
    for (const CalibParamUncertainty& u : rep.vecUncertainty) {
        if (u.slot == slot) return u;
    }
    static const CalibParamUncertainty s_none;
    FAIL("质量报告里没有这个槽位");
    return s_none;
}

}   // namespace

// ============================================================================
// ① 不确定度与参数一一对上
// ============================================================================
TEST_CASE("标定质量 ①: 不确定度按槽位对齐，下标与 MVTec 例程一致") {
    CalibTable calib;
    const CalibSolveReport rep = solve(12, QStringLiteral("area_scan_division"), &calib);
    REQUIRE_MESSAGE(rep.bOk, rep.strError.toStdString());
    const CalibQualityReport& q = rep.quality;
    REQUIRE_MESSAGE(q.bValid, q.strError.toStdString());

    // 除式 8 个数值参数，顺序 Focus Kappa Sx Sy Cx Cy W H
    REQUIRE(q.vecUncertainty.size() == 8);
    CHECK(q.vecUncertainty[0].slot == CamParSlot::Focus);
    CHECK(q.vecUncertainty[2].slot == CamParSlot::Sx);     // MVTec 例程取 DeviationsDiv[2] 当 Sx
    CHECK(q.vecUncertainty[5].slot == CamParSlot::Cy);     // 例程取 DeviationsDiv[5] 当 Cy
    CHECK(q.vecUncertainty[0].strName == "焦距");

    // 参与优化的参数 σ > 0；图宽图高是常量，σ 恒 0 且标为未估计
    CHECK(bySlot(q, CamParSlot::Focus).bEstimated);
    CHECK(bySlot(q, CamParSlot::Focus).dSigma > 0.0);
    CHECK_FALSE(bySlot(q, CamParSlot::ImageWidth).bEstimated);
    CHECK(bySlot(q, CamParSlot::ImageWidth).dSigma == 0.0);
    // 20260913 ZJH 文档里 Sy 标 * = 固定不参与估计。这一条同时也在查「σ 表没有整体错位」——
    // 若错位一格，Sy 会拿到 Sx 的非零 σ
    CHECK_FALSE(bySlot(q, CamParSlot::Sy).bEstimated);

    // 焦距是个物理长度：正的、量级在毫米到几十毫米之间（取错列会拿到像元尺寸 1e-6 或主点 300 那种数）
    const double dFocus = bySlot(q, CamParSlot::Focus).dValue;
    const double dRel = bySlot(q, CamParSlot::Focus).dRelative;
    INFO("焦距 ", dFocus, " m ± ", bySlot(q, CamParSlot::Focus).dSigma, "，相对 ", dRel * 100.0, "%");
    CHECK(dFocus > 1e-3);
    CHECK(dFocus < 1e-1);
    CHECK(std::isfinite(dRel));
    CHECK(dRel > 0.0);
    // 20260913 ZJH 这里**刻意不设一个"够小"的门槛**。实测除式模型在这批强畸变图上把焦距解到
    // 19.96 mm（起始值 5 mm）、相对不确定度 11.3%——这正是质量报告该暴露出来的东西，
    // 不是用例该掩盖的东西。「够不够小」由下一条与多项式的对照来判，那才有意义
    CHECK(dRel < 1.0);
}

// 20260913 ZJH 多项式的槽位更多、顺序也不同，单独照一遍。MVTec 例程取 DeviationsPoly[6]=Sx、[9]=Cy
TEST_CASE("标定质量 ①: 多项式型号的槽位顺序同样对得上") {
    CalibTable calib;
    const CalibSolveReport rep = solve(12, QStringLiteral("area_scan_polynomial"), &calib);
    REQUIRE_MESSAGE(rep.bOk, rep.strError.toStdString());
    const CalibQualityReport& q = rep.quality;
    REQUIRE_MESSAGE(q.bValid, q.strError.toStdString());
    REQUIRE(q.vecUncertainty.size() == 12);
    CHECK(q.vecUncertainty[0].slot == CamParSlot::Focus);
    CHECK(q.vecUncertainty[1].slot == CamParSlot::K1);
    CHECK(q.vecUncertainty[6].slot == CamParSlot::Sx);     // 例程 DeviationsPoly[6]
    CHECK(q.vecUncertainty[9].slot == CamParSlot::Cy);     // 例程 DeviationsPoly[9]
    CHECK(bySlot(q, CamParSlot::K1).bEstimated);

    // ========================================================================
    // 20260913 ZJH **本文件最有价值的一条，而且结论与直觉相反。**
    //
    // 同一批 12 张图、同一套观测：
    //   除式   重投影 0.307  px，焦距相对不确定度 **11.3%**
    //   多项式 重投影 0.0398 px，焦距相对不确定度 **312%**
    //
    // 多项式在**残差**上赢了一个数量级，在**参数可信度**上却输了 28 倍。原因是它多出
    // K1/K2/K3/P1/P2 五个自由度，而这几个与焦距强相关——12 个姿态撑不起这么多自由度，
    // 优化器可以「把焦距挪一大截、再用畸变系数补回来」，两种解在图上几乎一样好。
    // **低残差 + 高参数不确定度 = 过拟合的教科书特征。**
    //
    // 这就是「重投影误差不是精度」最直接的证据，也是本模块存在的全部理由：
    // 只看残差的人会选多项式并以为自己拿到了 0.04 px 的标定，实际焦距根本没解出来。
    // 判据按**实测事实**写（多项式的不确定度显著更大），而不是按「模型越强越好」的想当然写
    // ========================================================================
    CalibTable cDiv;
    const CalibSolveReport rDiv = solve(12, QStringLiteral("area_scan_division"), &cDiv);
    REQUIRE_MESSAGE(rDiv.bOk, rDiv.strError.toStdString());
    const double dRelPoly = bySlot(q, CamParSlot::Focus).dRelative;
    const double dRelDiv = bySlot(rDiv.quality, CamParSlot::Focus).dRelative;
    INFO("重投影：多项式 ", rep.dHalconErrorPx, " px vs 除式 ", rDiv.dHalconErrorPx,
         " px；焦距相对不确定度：多项式 ", dRelPoly * 100.0, "% vs 除式 ", dRelDiv * 100.0, "%");
    CHECK(rep.dHalconErrorPx < rDiv.dHalconErrorPx);          // 残差上多项式赢
    CHECK(dRelPoly > dRelDiv * 3.0);                          // 参数可信度上多项式大输
    // 两条合起来才是完整的陈述：**残差与参数不确定度会指向相反的结论**
}

// ============================================================================
// ② 姿态越多，焦距的不确定度越小
// ============================================================================
// 20260913 ZJH 这是「多拍几张真的有用」的直接证据，也是本模块存在的理由。
// 它同时是一条结构性回归护栏：若 params_deviations 取错了列（比如取到某个恒定的常量列），
// 这条单调性会先塌——而单看一次标定的绝对数字是看不出取错列的。
TEST_CASE("标定质量 ②: 姿态越多，焦距不确定度越小") {
    CalibTable c1, c2, c3;
    const CalibSolveReport r1 = solve(4, QStringLiteral("area_scan_division"), &c1);
    const CalibSolveReport r2 = solve(12, QStringLiteral("area_scan_division"), &c2);
    const CalibSolveReport r3 = solve(24, QStringLiteral("area_scan_division"), &c3);
    REQUIRE_MESSAGE(r1.bOk, r1.strError.toStdString());
    REQUIRE_MESSAGE(r2.bOk, r2.strError.toStdString());
    REQUIRE_MESSAGE(r3.bOk, r3.strError.toStdString());
    const double d1 = bySlot(r1.quality, CamParSlot::Focus).dRelative;
    const double d2 = bySlot(r2.quality, CamParSlot::Focus).dRelative;
    const double d3 = bySlot(r3.quality, CamParSlot::Focus).dRelative;
    INFO("焦距相对不确定度：4 张 ", d1 * 100.0, "%，12 张 ", d2 * 100.0, "%，24 张 ", d3 * 100.0, "%");
    CHECK(d2 < d1);
    CHECK(d3 < d2);
}

// ============================================================================
// ③ 覆盖度
// ============================================================================
// 20260913 ZJH 覆盖度必须随姿态数上升（每多一张板，图上就多一片有观测的区域）。
// 用凸包而不是外接矩形：外接矩形会把「只沿对角线摆了几张」判成满覆盖，而那条对角线两侧一个观测都没有
TEST_CASE("标定质量 ③: 覆盖度随姿态数上升，倾角跨度有实际分布") {
    CalibTable c1, c2;
    const CalibSolveReport r1 = solve(4, QStringLiteral("area_scan_division"), &c1);
    const CalibSolveReport r2 = solve(24, QStringLiteral("area_scan_division"), &c2);
    REQUIRE_MESSAGE(r1.bOk, r1.strError.toStdString());
    REQUIRE_MESSAGE(r2.bOk, r2.strError.toStdString());
    const CalibCoverage& a = r1.quality.coverage;
    const CalibCoverage& b = r2.quality.coverage;
    INFO("4 张：覆盖 ", a.dHullRatio * 100.0, "%，角 ", a.nCornerQuadrantsHit, " 个，倾角跨度 ",
         a.dTiltSpreadDeg, "°；24 张：覆盖 ", b.dHullRatio * 100.0, "%，角 ", b.nCornerQuadrantsHit,
         " 个，倾角跨度 ", b.dTiltSpreadDeg, "°");
    CHECK(a.nPoseCount == 4);
    CHECK(b.nPoseCount == 24);
    CHECK(b.nTotalPoints > a.nTotalPoints);
    CHECK(b.dHullRatio > a.dHullRatio);
    CHECK(b.nCornerQuadrantsHit >= a.nCornerQuadrantsHit);
    // 覆盖率是个比例，必须落在 (0, 1]；算成像素数或忘了除图面积都会破这一条
    CHECK(a.dHullRatio > 0.0);
    CHECK(b.dHullRatio <= 1.0);
    // 倾角是实打实的角度：非负、且这批图确实有姿态变化（跨度不为 0）
    CHECK(b.dTiltMinDeg >= 0.0);
    CHECK(b.dTiltMaxDeg > b.dTiltMinDeg);
    CHECK(b.dTiltSpreadDeg == doctest::Approx(b.dTiltMaxDeg - b.dTiltMinDeg));
}

// ============================================================================
// ④ 结论与建议
// ============================================================================
// 20260913 ZJH 样本不足时只给一个红灯等于没说。这一条守「必须给得出可执行的下一步」，
// 且结论里要带上重投影误差那个数——现场会把它抄进验收单
TEST_CASE("标定质量 ④: 样本不足时判不可用并给出可执行建议") {
    CalibTable c1;
    const CalibSolveReport r1 = solve(4, QStringLiteral("area_scan_division"), &c1);
    REQUIRE_MESSAGE(r1.bOk, r1.strError.toStdString());
    const CalibQualityReport& q = r1.quality;
    INFO("结论：", q.strVerdict.toStdString(), "；建议 ", q.lstAdvice.size(), " 条");
    CHECK_FALSE(q.bUsable);                       // 4 个姿态低于 6 的门槛
    CHECK_FALSE(q.lstAdvice.isEmpty());
    // 建议里必须出现「姿态」这一条（4 张肯定不够）
    bool bMentionsPose = false;
    for (const QString& s : q.lstAdvice) {
        if (s.contains(QStringLiteral("姿态"))) { bMentionsPose = true; break; }
    }
    CHECK(bMentionsPose);
    // 结论里带着重投影误差的数字，不是光一个「不达标」
    CHECK(q.strVerdict.contains(QStringLiteral("重投影")));
    CHECK(q.strVerdict.contains(QStringLiteral("不达标")));
}

// 20260913 ZJH 错误路径：型号拼错、图像尺寸非法、没有姿态，都要给得出原因而不是崩或者返回一份空报告。
// 直接调评估函数（不经求解器），因为求解器会先一步把这些挡掉——本函数自己也必须挡得住
TEST_CASE("标定质量 ④: 非法输入给得出原因") {
    CalibTable calib;
    const CalibSolveReport rep = solve(4, QStringLiteral("area_scan_division"), &calib);
    REQUIRE(rep.bOk);
    // 借一份真的标定句柄不容易，这里只查参数校验那几条——它们在碰句柄之前就返回
    HCalibData dummy;
    dummy.CreateCalibData("calibration_object", 1, 1);
    const QVector<int> vecOne{0};
    CalibQualityReport q1 = calibAssessQuality(dummy, QStringLiteral("no_such_type"), 640, 480, vecOne, 0.05);
    CHECK_FALSE(q1.bValid);
    CHECK(q1.strError.contains(QStringLiteral("未知镜头型号")));
    CalibQualityReport q2 = calibAssessQuality(dummy, QStringLiteral("area_scan_division"), 0, 480, vecOne, 0.05);
    CHECK_FALSE(q2.bValid);
    CHECK(q2.strError.contains(QStringLiteral("图像尺寸")));
    CalibQualityReport q3 = calibAssessQuality(dummy, QStringLiteral("area_scan_division"), 640, 480, {}, 0.05);
    CHECK_FALSE(q3.bValid);
    CHECK(q3.strError.contains(QStringLiteral("姿态")));
}
