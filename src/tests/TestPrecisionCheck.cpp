// 20261012 ZJH Q6-T1 精度体检核心：九步目录、适用性、阈值、结果与报告（设计 docs/superpowers/specs/2026-10-12-quartz-q6-precision-check-design.md §1–§2）。
//
// 为什么非测不可：
//   · 适用性决定界面上哪几步能点、「一键测纯视觉项」跑哪几步——判错了，要么让人去测一个测不了的步（报一串错），要么漏掉该测的；
//   · 阈值是现场改的，读写错了判定全错；
//   · 报告是 Q6 的验收物（《机器视觉探索》§6.2：报告导出），格式错了交不出去（表格错列、CSV 被逗号切碎）。
#include <doctest/doctest.h>

#include "GoldenSample.h"     // 被测：金样指标、比对、存取
#include "PrecisionCheck.h"   // 被测
#include "PrecisionMath.h"    // 被测：3σ、拟合圆、已知转角求旋转中心、步进线性度

#include <HalconCpp.h>

#include <QDateTime>
#include <QFile>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtMath>     // M_PI
#include <algorithm>  // std::clamp
#include <cmath>
#include <limits>
#include <vector>

using namespace quartz::vision::precision;

namespace {

// 20261012 ZJH 这个工位适用的步号（不适用的那几步原因必须非空）
QVector<int> applicableSteps(const PrecisionContext& ctx, bool* pAllWhyFilled) {
    QVector<int> v;   // 20261012 ZJH 适用的步号
    for (PrecisionStep e : allPrecisionSteps()) {
        QString strWhy;   // 20261012 ZJH 不适用的原因
        if (precisionApplicable(e, ctx, &strWhy)) {
            v << static_cast<int>(e);
        } else if (strWhy.isEmpty()) {
            *pAllWhyFilled = false;   // 20261012 ZJH 不适用却没说为什么
        }
    }
    return v;
}

}   // namespace

TEST_CASE("Q6-T1 九步目录：编号 1–9、层自底向上、名字测法原因非空；走位 / 标定板 / 手工 / 纯视觉标记与《探索》§3、§9.6 一致") {
    const QVector<PrecisionStep> vec = allPrecisionSteps();
    REQUIRE(vec.size() == 9);
    QVector<int> vecMotion, vecPlate, vecManual, vecPure;   // 20261012 ZJH 各类标记落在哪几步
    for (int i = 0; i < vec.size(); ++i) {
        CHECK(static_cast<int>(vec[i]) == i + 1);
        const PrecisionStepInfo info = precisionStepInfo(vec[i]);
        CHECK(info.eStep == vec[i]);
        CHECK_FALSE(info.strName.isEmpty());
        CHECK_FALSE(info.strMethod.isEmpty());
        CHECK_FALSE(info.strCauses.isEmpty());
        if (info.bNeedsMotion) vecMotion << i + 1;
        if (info.bNeedsPlate) vecPlate << i + 1;
        if (info.bManual) vecManual << i + 1;
        if (info.bPureVision) vecPure << i + 1;
    }
    CHECK(vecMotion == QVector<int>{4, 6, 7, 8});   // 20261012 ZJH Q9b-T5 第 6 步：装配位置能走位时九宫格反向验证
    CHECK(vecPlate == QVector<int>{5});
    CHECK(vecManual == QVector<int>{9});
    CHECK(vecPure == QVector<int>{1, 2, 3, 5});
    // 20261012 ZJH 层：1、2 成像；3、4 特征；5、6 标定；7、8 对位；9 贴合（§3 自底向上）
    const PrecisionLayer arrLayer[9] = {PrecisionLayer::Imaging,     PrecisionLayer::Imaging,   PrecisionLayer::Feature,
                                        PrecisionLayer::Feature,     PrecisionLayer::Calibration, PrecisionLayer::Calibration,
                                        PrecisionLayer::Alignment,   PrecisionLayer::Alignment, PrecisionLayer::Placement};
    for (int i = 0; i < 9; ++i) CHECK(precisionStepInfo(vec[i]).eLayer == arrLayer[i]);
    CHECK_FALSE(precisionLayerName(PrecisionLayer::Imaging).isEmpty());
}

TEST_CASE("Q6-T1 适用性：装配有运动有标定 1/2/3/4/6/7/8/9；运动无 1/2/3/6/9；没标定再去掉 4/6/7/8；纯检测板标定 1/2/3/5/6、九点标定 1/2/3/6、没标定 1/2/3；不收请求的工位要现拍的步都不适用；原因一律非空") {
    bool bWhy = true;   // 20261012 ZJH 不适用的步都说了原因
    PrecisionContext asmFull;
    asmFull.eKind = PrecisionStationKind::Assembly;
    asmFull.bHasMotion = true;
    asmFull.bHasCalib = true;
    CHECK(applicableSteps(asmFull, &bWhy) == QVector<int>{1, 2, 3, 4, 6, 7, 8, 9});   // 20261012 ZJH 5：九点标定不用板（Q6-R3）
    // 20261012 ZJH 装配工位即使被标成板标定（组合根算错了），第 5 步也不适用，原因点明九点标定（Q6-R3）
    PrecisionContext asmPlate = asmFull;
    asmPlate.bPlateCalib = true;
    QString strWhy5;
    CHECK_FALSE(precisionApplicable(PrecisionStep::Intrinsics, asmPlate, &strWhy5));
    CHECK(strWhy5.contains(QStringLiteral("九点")));
    PrecisionContext asmNoMotion = asmFull;
    asmNoMotion.bHasMotion = false;
    CHECK(applicableSteps(asmNoMotion, &bWhy) == QVector<int>{1, 2, 3, 6, 9});
    PrecisionContext asmNoCalib = asmFull;
    asmNoCalib.bHasCalib = false;
    CHECK(applicableSteps(asmNoCalib, &bWhy) == QVector<int>{1, 2, 3, 9});   // 20261012 ZJH 走位三步要把像素换成物理坐标
    PrecisionContext inspPlate;
    inspPlate.eKind = PrecisionStationKind::Inspection;
    inspPlate.bHasCalib = true;
    inspPlate.bPlateCalib = true;
    CHECK(applicableSteps(inspPlate, &bWhy) == QVector<int>{1, 2, 3, 5, 6});
    PrecisionContext inspNine = inspPlate;
    inspNine.bPlateCalib = false;
    CHECK(applicableSteps(inspNine, &bWhy) == QVector<int>{1, 2, 3, 6});
    PrecisionContext inspNone;
    inspNone.eKind = PrecisionStationKind::Inspection;
    CHECK(applicableSteps(inspNone, &bWhy) == QVector<int>{1, 2, 3});
    PrecisionContext inspContinuous = inspPlate;   // 20261012 ZJH 连续触发：不收单次请求，要现拍的 1/2/3/5 都不适用
    inspContinuous.bRequestable = false;
    inspContinuous.strTriggerWhy = QStringLiteral("连续触发的工位不收单次请求");
    CHECK(applicableSteps(inspContinuous, &bWhy) == QVector<int>{6});
    QString strWhy;
    CHECK_FALSE(precisionApplicable(PrecisionStep::Ods, inspContinuous, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("连续触发")));   // 20261012 ZJH 原因带上触发方式的说法
    PrecisionContext asmNotRequestable = asmFull;
    asmNotRequestable.bRequestable = false;
    CHECK(applicableSteps(asmNotRequestable, &bWhy) == QVector<int>{6, 9});   // 20261012 ZJH 走位三步也要现拍
    CHECK(bWhy);
}

TEST_CASE("Q6-T1 阈值：缺省值照《探索》§3；JSON 往返不丢；缺键、非数、非正取缺省；文件不存在读成缺省、存了能读回") {
    const PrecisionThresholds def;
    CHECK(def.dOdsPeakChangePct == doctest::Approx(2.0));
    CHECK(def.dOdsGrayDropDn == doctest::Approx(3.0));
    CHECK(def.dRepeat3SigmaPx == doctest::Approx(0.05));
    CHECK(def.dFitRmsPx == doctest::Approx(0.1));
    CHECK(def.dSettleJumpUm == doctest::Approx(3.0));
    CHECK(def.dReprojRmsPx == doctest::Approx(0.08));
    CHECK(def.dHandEyeUm == doctest::Approx(10.0));
    CHECK(def.dEccentricityUm == doctest::Approx(5.0));
    CHECK(def.dLinearityPct == doctest::Approx(2.0));
    CHECK(def.dDeadZoneUm == doctest::Approx(1.0));
    CHECK(def.dPlacementJumpUm == doctest::Approx(8.0));
    PrecisionThresholds t;   // 20261012 ZJH 现场改过的一套
    t.dRepeat3SigmaPx = 0.08;
    t.dEccentricityUm = 7.5;
    t.dDeadZoneUm = 2.0;
    const PrecisionThresholds back = PrecisionThresholds::fromJson(t.toJson());
    CHECK(back.dRepeat3SigmaPx == doctest::Approx(0.08));
    CHECK(back.dEccentricityUm == doctest::Approx(7.5));
    CHECK(back.dDeadZoneUm == doctest::Approx(2.0));
    CHECK(back.dFitRmsPx == doctest::Approx(0.1));
    QJsonObject o = t.toJson();
    o.remove(QStringLiteral("fitRmsPx"));                        // 20261012 ZJH 缺键
    o.insert(QStringLiteral("handEyeUm"), QStringLiteral("abc"));   // 20261012 ZJH 非数
    o.insert(QStringLiteral("linearityPct"), -1.0);              // 20261012 ZJH 非正
    const PrecisionThresholds bad = PrecisionThresholds::fromJson(o);
    CHECK(bad.dFitRmsPx == doctest::Approx(0.1));
    CHECK(bad.dHandEyeUm == doctest::Approx(10.0));
    CHECK(bad.dLinearityPct == doctest::Approx(2.0));
    CHECK(bad.dRepeat3SigmaPx == doctest::Approx(0.08));          // 20261012 ZJH 好的键照收
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strFile = dir.path() + QStringLiteral("/precision.json");
    PrecisionThresholds loaded;
    QString strErr;
    REQUIRE(loadPrecisionThresholds(strFile, &loaded, &strErr));   // 20261012 ZJH 文件不存在：缺省、照样返回真
    CHECK(loaded.dRepeat3SigmaPx == doctest::Approx(0.05));
    REQUIRE_MESSAGE(savePrecisionThresholds(strFile, t, &strErr), strErr.toStdString());
    REQUIRE(loadPrecisionThresholds(strFile, &loaded, &strErr));
    CHECK(loaded.dEccentricityUm == doctest::Approx(7.5));
}

TEST_CASE("Q6-T1 报告：Markdown 有工位、时刻、操作人、每条结果一行（竖线转义）与原始数据附录；CSV 带 BOM 与表头、逗号引号换行转义；文件名去掉非法字符") {
    PrecisionSession s;
    s.strStation = QStringLiteral("装配1");
    s.strOperator = QStringLiteral("张工");
    s.tsStart = QDateTime(QDate(2026, 10, 12), QTime(6, 15, 0));
    PrecisionResult r1;   // 20261012 ZJH 通过
    r1.eStep = PrecisionStep::StaticRepeat;
    r1.strTarget = QStringLiteral("装配1·目标1");
    r1.eStatus = PrecisionStatus::Pass;
    r1.dValue = 0.031;
    r1.dLimit = 0.05;
    r1.strUnit = QStringLiteral("px");
    r1.strDetail = QStringLiteral("x 3σ 0.031 | y 3σ 0.024");   // 20261012 ZJH 带竖线：表格里要转义
    r1.lstData << QStringLiteral("x: 100.01, 100.02, 99.99");
    PrecisionResult r2;   // 20261012 ZJH 超差，说明里有逗号与引号
    r2.eStep = PrecisionStep::FeatureFit;
    r2.strTarget = QStringLiteral("装配1·目标1");
    r2.eStatus = PrecisionStatus::Fail;
    r2.dValue = 0.142;
    r2.dLimit = 0.1;
    r2.strUnit = QStringLiteral("px");
    r2.strDetail = QStringLiteral("最大的是「拟合直线,左」，\"卡尺核\"偏小\n换行");
    PrecisionResult r3;   // 20261012 ZJH 不适用：没有测值
    r3.eStep = PrecisionStep::Intrinsics;
    r3.strTarget = QStringLiteral("装配1");
    r3.eStatus = PrecisionStatus::NotApplicable;
    r3.dValue = std::numeric_limits<double>::quiet_NaN();
    r3.strDetail = QStringLiteral("要标定板：装配用九点标定，不用板");
    s.vecResults << r1 << r2 << r3;
    const QString strMd = precisionReportMarkdown(s);
    CHECK(strMd.contains(QStringLiteral("装配1")));
    CHECK(strMd.contains(QStringLiteral("张工")));
    CHECK(strMd.contains(QStringLiteral("2026-10-12 06:15:00")));
    CHECK(strMd.contains(QStringLiteral("x 3σ 0.031 \\| y 3σ 0.024")));   // 20261012 ZJH 竖线转义，不把表格切成多列
    CHECK(strMd.contains(QStringLiteral("100.01, 100.02")));                // 20261012 ZJH 原始数据附录
    CHECK(strMd.contains(precisionStatusText(PrecisionStatus::Fail)));
    CHECK(strMd.contains(precisionStatusText(PrecisionStatus::NotApplicable)));
    const qsizetype nTableRows = strMd.count(QStringLiteral("\n| ")) - 1;   // 20261012 ZJH 表头一行（分隔行以「|-」开头，不算）
    CHECK(nTableRows == 3);
    const QString strCsv = precisionReportCsv(s);
    REQUIRE_FALSE(strCsv.isEmpty());
    CHECK(strCsv.at(0) == QChar(0xFEFF));   // 20261012 ZJH BOM：Excel 认 UTF-8
    const QStringList lstLines = strCsv.mid(1).split(QStringLiteral("\r\n"), Qt::SkipEmptyParts);
    REQUIRE(lstLines.size() >= 1);
    CHECK(lstLines.first().startsWith(QStringLiteral("步,")));
    CHECK(strCsv.contains(QStringLiteral("\"最大的是「拟合直线,左」，\"\"卡尺核\"\"偏小\n换行\"")));   // 20261012 ZJH 逗号引号换行都包进引号、引号双写
    CHECK(precisionReportBaseName(QStringLiteral("装配1/A:B"), s.tsStart) == QStringLiteral("装配1_A_B_20261012_061500"));
}

// ============================================================================
// 20261012 ZJH Q6-T2 金样与计算
// ============================================================================

namespace {

// 20261012 ZJH 200 × 200 竖边：左 60、右 200，边在第 100 列，斜坡宽 dRamp 列（越宽越「软」）；dOffset 整体加减灰度
HalconCpp::HImage edgeImage(double dRamp, double dOffset = 0.0) {
    constexpr int nW = 200, nH = 200;
    std::vector<unsigned char> vecBuf(static_cast<std::size_t>(nW) * nH);
    for (int c = 0; c < nW; ++c) {
        const double dT = std::clamp((c - 100.0) / dRamp + 0.5, 0.0, 1.0);   // 20261012 ZJH 0 → 1 的斜坡
        const double dV = std::clamp(60.0 + 140.0 * dT + dOffset, 0.0, 255.0);
        for (int r = 0; r < nH; ++r) vecBuf[static_cast<std::size_t>(r) * nW + c] = static_cast<unsigned char>(std::lround(dV));
    }
    return HalconCpp::HImage("byte", nW, nH, vecBuf.data());
}

}   // namespace

TEST_CASE("Q6-T2 金样指标：边变软梯度峰值降、边宽涨；整体变暗灰度均值降；ROI 只量框里；彩图按亮度量；ROI 在图外报原因") {
    GoldenMetrics mSharp, mSoft, mDark, mRoi;
    QString strWhy;
    REQUIRE_MESSAGE(measureGolden(edgeImage(2.0), GoldenRoi(), &mSharp, &strWhy), strWhy.toStdString());
    REQUIRE(measureGolden(edgeImage(8.0), GoldenRoi(), &mSoft, &strWhy));
    REQUIRE(measureGolden(edgeImage(2.0, -10.0), GoldenRoi(), &mDark, &strWhy));
    CHECK(mSharp.nWidth == 200);
    CHECK(mSharp.nHeight == 200);
    CHECK(mSharp.dContrast == doctest::Approx(140.0).epsilon(0.02));
    CHECK(mSoft.dGradPeak < 0.5 * mSharp.dGradPeak);        // 20261012 ZJH 斜坡宽 4 倍：峰值明显降
    CHECK(mSoft.dEdgeWidthPx > 2.0 * mSharp.dEdgeWidthPx);  // 20261012 ZJH 边宽明显涨
    CHECK(mSoft.dEdgeWidthPx == doctest::Approx(0.8 * 8.0).epsilon(0.1));   // 20261012 ZJH 10–90% 宽 ≈ 0.8 × 斜坡宽
    CHECK(mSharp.dMeanGray - mDark.dMeanGray == doctest::Approx(10.0).epsilon(0.05));
    // 20261012 ZJH ROI 只框左边平场：没有边，梯度峰值 ≈ 0、均值 60
    GoldenRoi roiFlat;
    roiFlat.dRow1 = 20.0;
    roiFlat.dCol1 = 10.0;
    roiFlat.dRow2 = 180.0;
    roiFlat.dCol2 = 60.0;
    REQUIRE(measureGolden(edgeImage(2.0), roiFlat, &mRoi, &strWhy));
    CHECK(mRoi.dMeanGray == doctest::Approx(60.0).epsilon(0.01));
    CHECK(mRoi.dGradPeak < 1.0);
    // 20261012 ZJH 彩图：三通道一样 → 亮度与单通道一致
    const HalconCpp::HImage hoGray = edgeImage(2.0);
    const HalconCpp::HImage hoRgb = hoGray.Compose3(hoGray, hoGray);
    GoldenMetrics mRgb;
    REQUIRE(measureGolden(hoRgb, GoldenRoi(), &mRgb, &strWhy));
    CHECK(mRgb.dMeanGray == doctest::Approx(mSharp.dMeanGray).epsilon(0.01));
    // 20261012 ZJH ROI 在图外
    GoldenRoi roiOut;
    roiOut.dRow1 = 500.0;
    roiOut.dCol1 = 500.0;
    roiOut.dRow2 = 600.0;
    roiOut.dCol2 = 600.0;
    GoldenMetrics mOut;
    CHECK_FALSE(measureGolden(hoGray, roiOut, &mOut, &strWhy));
    CHECK_FALSE(strWhy.isEmpty());
}

TEST_CASE("Q6-T2 与金样比：同一张通过；边变软（峰值降）超差并点名散焦；变暗 10 DN 超差并点名光源；变亮不算衰减；图幅不同直接不通过") {
    GoldenMetrics mGold, mSoft, mDark, mBright;
    QString strWhy;
    REQUIRE(measureGolden(edgeImage(2.0), GoldenRoi(), &mGold, &strWhy));
    REQUIRE(measureGolden(edgeImage(3.0), GoldenRoi(), &mSoft, &strWhy));
    REQUIRE(measureGolden(edgeImage(2.0, -10.0), GoldenRoi(), &mDark, &strWhy));
    REQUIRE(measureGolden(edgeImage(2.0, 10.0), GoldenRoi(), &mBright, &strWhy));
    const PrecisionThresholds t;
    const GoldenVerdict vSame = compareGolden(mGold, mGold, t);
    CHECK(vSame.bPass);
    CHECK(vSame.dPeakChangePct == doctest::Approx(0.0));
    const GoldenVerdict vSoft = compareGolden(mSoft, mGold, t);
    CHECK_FALSE(vSoft.bPass);
    CHECK(vSoft.dPeakChangePct < -2.0);
    CHECK(vSoft.strDetail.contains(QStringLiteral("散焦")));
    const GoldenVerdict vDark = compareGolden(mDark, mGold, t);
    CHECK_FALSE(vDark.bPass);
    CHECK(vDark.dGrayDropDn == doctest::Approx(10.0).epsilon(0.05));
    CHECK(vDark.strDetail.contains(QStringLiteral("光源")));
    // 20261012 ZJH 边变硬（金样斜坡 3、现在 2）：峰值升也算变（曝光 / 增益被改），点名
    const GoldenVerdict vSharp = compareGolden(mGold, mSoft, t);
    CHECK_FALSE(vSharp.bPass);
    CHECK(vSharp.dPeakChangePct > 2.0);
    CHECK(vSharp.strDetail.contains(QStringLiteral("变硬")));
    const GoldenVerdict vBright = compareGolden(mBright, mGold, t);
    CHECK(vBright.dGrayDropDn < 0.0);
    CHECK(vBright.bPass);   // 20261012 ZJH 变亮不是衰减（峰值不变）
    GoldenMetrics mSmall = mGold;
    mSmall.nWidth = 100;
    const GoldenVerdict vSize = compareGolden(mSmall, mGold, t);
    CHECK_FALSE(vSize.bPass);
    CHECK(vSize.strDetail.contains(QStringLiteral("图幅")));
}

TEST_CASE("Q6-T2 金样存取：没有时读不到并说原因；存了能读回指标、区域、时刻、操作人，金样图也在") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strDir = dir.path() + QStringLiteral("/golden/工位1");
    GoldenRecord rec;
    QString strErr;
    CHECK_FALSE(hasGolden(strDir));
    CHECK_FALSE(loadGolden(strDir, &rec, &strErr));
    CHECK(strErr.contains(QStringLiteral("金样")));
    REQUIRE(measureGolden(edgeImage(2.0), GoldenRoi(), &rec.metrics, &strErr));
    rec.roi.dRow1 = 1.0;
    rec.roi.dCol1 = 2.0;
    rec.roi.dRow2 = 150.0;
    rec.roi.dCol2 = 160.0;
    rec.tsWhen = QDateTime(QDate(2026, 10, 12), QTime(6, 40, 0));
    rec.strOperator = QStringLiteral("张工");
    REQUIRE_MESSAGE(saveGolden(strDir, rec, edgeImage(2.0), &strErr), strErr.toStdString());
    CHECK(hasGolden(strDir));
    CHECK(QFile::exists(strDir + QStringLiteral("/golden.png")));
    GoldenRecord back;
    REQUIRE_MESSAGE(loadGolden(strDir, &back, &strErr), strErr.toStdString());
    CHECK(back.metrics.dGradPeak == doctest::Approx(rec.metrics.dGradPeak));
    CHECK(back.metrics.nWidth == 200);
    CHECK(back.roi.dCol2 == doctest::Approx(160.0));
    CHECK(back.tsWhen == rec.tsWhen);
    CHECK(back.strOperator == QStringLiteral("张工"));
}

TEST_CASE("Q6-T2 计算：3σ 用样本 σ；步进线性度与死区（2.5% 当量误差、1.5 µm 反向间隙）与走法检查") {
    CHECK(sigma3({1.0, 2.0, 3.0, 4.0, 5.0}) == doctest::Approx(3.0 * std::sqrt(2.5)));
    CHECK(std::isnan(sigma3({1.0})));
    QString strWhy;
    // 20261012 ZJH 步进：去 5 步、回 5 步，20 µm 一步；实测当量 1.025、回程落后 1.5 µm
    const QVector<double> vecCmd{0.0, 20.0, 40.0, 60.0, 80.0, 100.0, 80.0, 60.0, 40.0, 20.0, 0.0};
    QVector<double> vecMeas;
    for (int i = 0; i < vecCmd.size(); ++i) vecMeas << 1.025 * vecCmd[i] + (i > 5 ? 1.5 : 0.0);
    StepLinearity s;
    REQUIRE_MESSAGE(stepLinearity(vecCmd, vecMeas, &s, &strWhy), strWhy.toStdString());
    CHECK(s.nReversal == 5);
    CHECK(s.dGainForward == doctest::Approx(1.025));
    CHECK(s.dGainBackward == doctest::Approx(1.025));
    CHECK(s.dLinearityPct == doctest::Approx(2.5));
    CHECK(s.dDeadZone == doctest::Approx(1.5));
    // 20261012 ZJH 去程当量 1.000、回程 1.020，折返落后 1.5 µm：死区按折返处两线之差算（换成起点算是 0.5）
    QVector<double> vecAsym;
    for (int i = 0; i < vecCmd.size(); ++i) vecAsym << (i > 5 ? 1.02 * vecCmd[i] - 0.5 : vecCmd[i]);
    REQUIRE(stepLinearity(vecCmd, vecAsym, &s, &strWhy));
    CHECK(s.dGainForward == doctest::Approx(1.0));
    CHECK(s.dGainBackward == doctest::Approx(1.02));
    CHECK(s.dLinearityPct == doctest::Approx(2.0));
    CHECK(s.dDeadZone == doctest::Approx(1.5));
    REQUIRE(stepLinearity(vecCmd, vecCmd, &s, &strWhy));   // 20261012 ZJH 理想：0 与 0
    CHECK(s.dLinearityPct == doctest::Approx(0.0));
    CHECK(s.dDeadZone == doctest::Approx(0.0));
    CHECK_FALSE(stepLinearity({0.0, 20.0, 40.0, 60.0, 80.0}, {0.0, 20.0, 40.0, 60.0, 80.0}, &s, &strWhy));   // 20261012 ZJH 不折返
    CHECK_FALSE(stepLinearity({0.0, 20.0, 0.0, 20.0, 0.0}, {0.0, 20.0, 0.0, 20.0, 0.0}, &s, &strWhy));     // 20261012 ZJH 来回折
    CHECK(strWhy.contains(QStringLiteral("走法")));
    CHECK_FALSE(stepLinearity({0.0, 20.0, 40.0, 20.0}, {0.0, 20.0, 40.0, 20.0}, &s, &strWhy));             // 20261012 ZJH 点太少
    CHECK_FALSE(stepLinearity(vecCmd, vecCmd.mid(0, 5), &s, &strWhy));                                      // 20261012 ZJH 点数不一样
}

// 20261012 ZJH 评审 A-M10：符号一致地用反时，±θ 解出的是同一个错中心（约 2P0 − C），正反互核差为 0、照不出——
// 兜住它的是 Mark 转出视野报错、或读数到毫米级（这里核的就是「离真中心很远」）
TEST_CASE("Q6-T2 已知转角求旋转中心：正反两个转角都解回真中心；转角太小报原因；转角符号用反了解出来离真中心很远（毫米级读数兜住）") {
    const QPointF ptCenter(12.5, -3.25);   // 20261012 ZJH 真旋转中心（mm）
    const QPointF p0(40.0, 7.0);           // 20261012 ZJH 转之前的 Mark
    auto fnTurn = [&](double dTheta) {     // 20261012 ZJH 绕真中心转 dTheta
        const double c = std::cos(dTheta), s = std::sin(dTheta);
        const double dx = p0.x() - ptCenter.x(), dy = p0.y() - ptCenter.y();
        return QPointF(ptCenter.x() + c * dx - s * dy, ptCenter.y() + s * dx + c * dy);
    };
    QPointF ptOut;
    QString strWhy;
    for (double dDeg : {2.0, -2.0, 10.0}) {
        const double dTheta = dDeg * M_PI / 180.0;
        REQUIRE(rotationCenterFromTurn(p0, fnTurn(dTheta), dTheta, &ptOut, &strWhy));
        CHECK(ptOut.x() == doctest::Approx(ptCenter.x()).epsilon(1e-9));
        CHECK(ptOut.y() == doctest::Approx(ptCenter.y()).epsilon(1e-9));
    }
    CHECK_FALSE(rotationCenterFromTurn(p0, p0, 0.0, &ptOut, &strWhy));
    CHECK_FALSE(strWhy.isEmpty());
    const double dTheta = 2.0 * M_PI / 180.0;
    REQUIRE(rotationCenterFromTurn(p0, fnTurn(dTheta), -dTheta, &ptOut, &strWhy));   // 20261012 ZJH 符号用反
    CHECK(std::hypot(ptOut.x() - ptCenter.x(), ptOut.y() - ptCenter.y()) > 10.0);
}

// 20261012 ZJH Q6 评审 B-S1 / A-M7：目标位置（Mark 不随平台）走位三步不适用；编码棋盘格第 5 步不适用；标定没存残差第 6 步不适用。原因都点到
TEST_CASE("Q6R-A applicability: Mark not moving with stage, coded board, no calib residual") {
    PrecisionContext asmTarget;
    asmTarget.eKind = PrecisionStationKind::Assembly;
    asmTarget.bHasMotion = true;
    asmTarget.bHasCalib = true;
    asmTarget.bMarkMoves = false;   // 目标位置
    bool bWhy = true;
    CHECK(applicableSteps(asmTarget, &bWhy) == QVector<int>{1, 2, 3, 6, 9});
    QString strWhy;
    CHECK_FALSE(precisionApplicable(PrecisionStep::RotationCenter, asmTarget, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("对象位置")));
    PrecisionContext inspCoded;
    inspCoded.eKind = PrecisionStationKind::Inspection;
    inspCoded.bHasCalib = true;
    inspCoded.bPlateCalib = true;
    inspCoded.bPlateHalcon = false;   // 编码棋盘格
    CHECK(applicableSteps(inspCoded, &bWhy) == QVector<int>{1, 2, 3, 6});
    CHECK_FALSE(precisionApplicable(PrecisionStep::Intrinsics, inspCoded, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("编码棋盘格")));
    PrecisionContext inspScale;
    inspScale.eKind = PrecisionStationKind::Inspection;
    inspScale.bHasCalib = true;
    inspScale.bCalibResidual = false;   // 比例标定
    CHECK(applicableSteps(inspScale, &bWhy) == QVector<int>{1, 2, 3});
    CHECK_FALSE(precisionApplicable(PrecisionStep::HandEye, inspScale, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("残差")));
    CHECK(bWhy);
    CHECK(precisionStatusText(PrecisionStatus::Manual).contains(QStringLiteral("待")));   // 评审 A-M8：还没录
}

// 20261012 ZJH Q6 评审 A-M4 / A-M5：图幅不同是「不可比」不是超差；两条判据各自的结论；光源变暗（对比度同比例降、边宽不变）点名照明、不点散焦
TEST_CASE("Q6R-A golden: not comparable on size change, per-criterion verdicts, dimming blamed on lighting not focus") {
    GoldenMetrics mGold, mDim, mSoft;
    QString strWhy;
    REQUIRE(measureGolden(edgeImage(2.0), GoldenRoi(), &mGold, &strWhy));
    REQUIRE(measureGolden(edgeImage(2.0).ScaleImage(0.96, 0.0), GoldenRoi(), &mDim, &strWhy));   // 整体乘 0.96：对比度降 4%
    REQUIRE(measureGolden(edgeImage(3.0), GoldenRoi(), &mSoft, &strWhy));
    const PrecisionThresholds t;
    const GoldenVerdict vDim = compareGolden(mDim, mGold, t);
    INFO(vDim.strDetail.toStdString());
    CHECK_FALSE(vDim.bPeakOk);
    CHECK(vDim.strDetail.contains(QStringLiteral("对比度下降")));
    CHECK_FALSE(vDim.strDetail.contains(QStringLiteral("散焦")));
    const GoldenVerdict vSoft = compareGolden(mSoft, mGold, t);
    CHECK(vSoft.strDetail.contains(QStringLiteral("散焦")));   // 边真变宽了：还是点散焦
    CHECK(vSoft.bComparable);
    GoldenMetrics mDark;
    REQUIRE(measureGolden(edgeImage(2.0, -10.0), GoldenRoi(), &mDark, &strWhy));
    const GoldenVerdict vDark = compareGolden(mDark, mGold, t);   // 整体平移 −10 DN：梯度不变、灰度衰减 10
    CHECK(vDark.bPeakOk);
    CHECK_FALSE(vDark.bGrayOk);
    GoldenMetrics mSmall = mGold;
    mSmall.nWidth = 100;
    const GoldenVerdict vSize = compareGolden(mSmall, mGold, t);
    CHECK_FALSE(vSize.bComparable);
    CHECK_FALSE(vSize.bPass);
}

// 20261012 ZJH Q6 评审 B-M3：报告每行带测量时刻与测量人；表头的时间写最早到最晚、测量人按结果列出、导出人另写；CSV 末列测量人
TEST_CASE("Q6R-B report rows carry time and measurer; header gives the time range, measurers and exporter") {
    PrecisionSession s;
    s.strStation = QStringLiteral("装配1");
    s.strOperator = QStringLiteral("导出者");
    s.tsStart = QDateTime(QDate(2026, 10, 12), QTime(6, 15, 0));
    s.tsEnd = QDateTime(QDate(2026, 10, 12), QTime(6, 40, 0));
    PrecisionResult r1;
    r1.eStep = PrecisionStep::StaticRepeat;
    r1.strTarget = QStringLiteral("装配1·目标1");
    r1.eStatus = PrecisionStatus::Pass;
    r1.dValue = 0.03;
    r1.dLimit = 0.05;
    r1.strUnit = QStringLiteral("px");
    r1.tsWhen = QDateTime(QDate(2026, 10, 12), QTime(6, 20, 0));
    r1.strOperator = QStringLiteral("张工");
    PrecisionResult r2 = r1;
    r2.eStep = PrecisionStep::FeatureFit;
    r2.tsWhen = s.tsEnd;
    r2.strOperator = QStringLiteral("李工");
    s.vecResults << r1 << r2;
    const QString strMd = precisionReportMarkdown(s);
    INFO(strMd.toStdString());
    CHECK(strMd.contains(QStringLiteral("2026-10-12 06:15:00 ～ 2026-10-12 06:40:00")));
    CHECK(strMd.contains(QStringLiteral("张工、李工")));
    CHECK(strMd.contains(QStringLiteral("导出者")));
    CHECK(strMd.contains(QStringLiteral("| 2026-10-12 06:20:00 | 张工 |")));
    const QString strCsv = precisionReportCsv(s);
    CHECK(strCsv.contains(QStringLiteral(",测量人\r\n")));
    CHECK(strCsv.contains(QStringLiteral(",2026-10-12 06:20:00,张工\r\n")));
}

// ============================================================================
// 20261012 ZJH Q9b-T5 第 6 步手眼反向验证（设计 docs/superpowers/specs/2026-10-12-quartz-q9b-handeye-design.md §1.4、裁定 Q9b-R7 / R11）
// ============================================================================

TEST_CASE("Q9b-T5 第 6 步走不走位：装配、有运动输出、有标定、Mark 跟着平台走、收单次请求五样都要；走位时不要求标定存了残差，不走位照旧要") {
    PrecisionContext c;
    c.eKind = PrecisionStationKind::Assembly;
    c.bHasMotion = true;
    c.bHasCalib = true;
    c.bMarkMoves = true;
    c.bRequestable = true;
    CHECK(precisionHandEyeWalks(c));
    PrecisionContext d = c;   // 20261012 ZJH 逐条去掉一样
    d.eKind = PrecisionStationKind::Inspection;
    CHECK_FALSE(precisionHandEyeWalks(d));
    d = c;
    d.bHasMotion = false;
    CHECK_FALSE(precisionHandEyeWalks(d));
    d = c;
    d.bHasCalib = false;
    CHECK_FALSE(precisionHandEyeWalks(d));
    d = c;
    d.bMarkMoves = false;
    CHECK_FALSE(precisionHandEyeWalks(d));
    d = c;
    d.bRequestable = false;
    CHECK_FALSE(precisionHandEyeWalks(d));
    // 20261012 ZJH 标定没存残差（Q1 旧装配标定）：能走位就照样适用；不能走位（Mark 不随平台）照旧说残差
    QString strWhy;
    c.bCalibResidual = false;
    CHECK(precisionApplicable(PrecisionStep::HandEye, c, &strWhy));
    d = c;
    d.bMarkMoves = false;
    CHECK_FALSE(precisionApplicable(PrecisionStep::HandEye, d, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("残差")));
    // 20261012 ZJH 测法写两种：装配走位、检测读残差
    const PrecisionStepInfo info = precisionStepInfo(PrecisionStep::HandEye);
    CHECK(info.strMethod.contains(QStringLiteral("九宫格")));
    CHECK(info.strMethod.contains(QStringLiteral("残差")));
}

TEST_CASE("Q9b 评审 A-M4 第 6 步的估计不确定度：两次平均之差 √2·σ/√n（σ = 0.01 mm、2 张 → 10 µm；8 张 → 5 µm）；每点 1 张估不出（−1）") {
    CHECK(precisionWalkUncertaintyUm(0.01, 2) == doctest::Approx(10.0).epsilon(1e-12));
    CHECK(precisionWalkUncertaintyUm(0.01, 8) == doctest::Approx(5.0).epsilon(1e-12));
    CHECK(precisionWalkUncertaintyUm(0.01, 1) < 0.0);
    CHECK(precisionWalkUncertaintyUm(0.0, 3) == 0.0);
}
