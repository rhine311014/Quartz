// 20260907 ZJH SM Task 10：评测纯逻辑。判据全是解析值：真值 = 原点 + 平移；汇总的 mean/3σ/检出率用手算的固定行集核对
#include <doctest/doctest.h>
#include "EvalConfig.h"
#include "EvalReport.h"
#include "EvalSynth.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QUuid>
#include <HalconCpp.h>
#include <cmath>
using namespace quartz::app::eval;
using namespace HalconCpp;
namespace {
const char* kJson = R"({
  "imageRoot": "imgs", "outputDir": "out", "engines": ["classic", "generic"],
  "cases": [{ "name": "a", "ref": "a/ref.png", "modelRoi": [10, 20, 110, 220], "params": {"minScore": 0.6},
              "natural": ["a/img-*.png"], "negatives": ["b/*.png"],
              "synthetic": {"count": 3, "seed": 7, "rotDeg": [-30, 30], "scale": [0.9, 1.1], "shiftPx": [-5, 5], "occlusion": [0, 0.2], "brightness": [-10, 10], "noiseSigma": [0, 4]},
              "clutterCircles": [[700.5, 548.6, 21.6]] }],
  "gates": {"detectRateMin": 0.99, "falsePosRateMax": 0.0, "posErr3SigmaMax": 0.3, "angleErr3SigmaMax": 0.3}
})";
EvalRow row(const char* szKind, bool bFound, double dErrRow, double dErrCol, double dErrAngle, double dMs) {
    EvalRow r; r.strKind = szKind; r.bFound = bFound; r.dTruthRow = 100; r.dTruthCol = 100; r.dTruthAngle = 10; r.dTruthScale = 1;
    r.dRow = 100 + dErrRow; r.dCol = 100 + dErrCol; r.dAngle = 10 + dErrAngle; r.dScaleRow = 1; r.dTimeMs = dMs; return r;
}
}
TEST_CASE("评测配置: JSON 解析字段齐全、相对路径按配置目录、非法引擎与缺 ROI 报错、通配展开按名排序") {
    EvalConfig cfg; QString strErr;
    REQUIRE_MESSAGE(EvalConfig::parse(QJsonDocument::fromJson(kJson).object(), "C:/base", &cfg, &strErr), strErr.toStdString());
    CHECK(cfg.strImageRoot == "C:/base/imgs");
    CHECK(cfg.strOutputDir == "C:/base/out");
    CHECK(cfg.lstEngines == QStringList{"classic", "generic"});
    REQUIRE(cfg.vecCases.size() == 1);
    const EvalCase& c = cfg.vecCases[0];
    CHECK(c.strName == "a"); CHECK(c.dR1 == 10); CHECK(c.dC2 == 220);
    CHECK(c.params.value("minScore").toDouble() == 0.6);
    CHECK(c.synth.nCount == 3); CHECK(c.synth.nSeed == 7); CHECK(c.synth.dRotMin == -30); CHECK(c.synth.dNoiseMax == 4);
    REQUIRE(c.vecClutterCircles.size() == 1); CHECK(c.vecClutterCircles[0][2] == doctest::Approx(21.6));
    CHECK(cfg.gates.bSet); CHECK(cfg.gates.dPosErr3SigmaMax == 0.3);
    QJsonObject bad = QJsonDocument::fromJson(kJson).object(); bad.insert("engines", QJsonArray{"halcon"});
    CHECK_FALSE(EvalConfig::parse(bad, "C:/base", &cfg, &strErr)); CHECK(strErr.contains("engines"));
    QJsonObject noRoi = QJsonDocument::fromJson(kJson).object();
    QJsonArray cases = noRoi.value("cases").toArray(); QJsonObject c0 = cases[0].toObject(); c0.remove("modelRoi"); cases[0] = c0; noRoi.insert("cases", cases);
    CHECK_FALSE(EvalConfig::parse(noRoi, "C:/base", &cfg, &strErr)); CHECK(strErr.contains("modelRoi"));
    const QString strDir = QDir::tempPath() + "/quartz_eval_glob_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(strDir + "/a");
    for (const char* sz : {"img-3.png", "img-1.png", "img-2.png", "other.png"}) { QFile f(strDir + "/a/" + sz); f.open(QIODevice::WriteOnly); f.write("x"); }
    CHECK(EvalConfig::expandGlobs(strDir, {"a/img-*.png"}) == QStringList{"a/img-1.png", "a/img-2.png", "a/img-3.png"});
    QDir(strDir).removeRecursively();
}
TEST_CASE("合成样本: 同种子同果、范围内、真值 = 原点 + 平移（解析）、变换矩阵把原点映到真值") {
    SynthSpec s; s.nCount = 20; s.nSeed = 11; s.dRotMin = -45; s.dRotMax = 45; s.dScaleMin = 0.8; s.dScaleMax = 1.2; s.dShiftMin = -30; s.dShiftMax = 30;
    const QVector<SynthSample> a = generateSamples(s, 100.0, 110.0), b = generateSamples(s, 100.0, 110.0);
    REQUIRE(a.size() == 20);
    for (int i = 0; i < 20; ++i) {
        CHECK(a[i].dRotDeg == b[i].dRotDeg); CHECK(a[i].dShiftRow == b[i].dShiftRow);
        CHECK(a[i].dRotDeg >= -45); CHECK(a[i].dRotDeg <= 45); CHECK(a[i].dScale >= 0.8); CHECK(a[i].dScale <= 1.2);
        CHECK(a[i].dTruthRow == doctest::Approx(100.0 + a[i].dShiftRow).epsilon(1e-12));
        CHECK(a[i].dTruthCol == doctest::Approx(110.0 + a[i].dShiftCol).epsilon(1e-12));
        double dC = 0; const double dR = a[i].mat.AffineTransPoint2d(100.0, 110.0, &dC);
        CHECK(dR == doctest::Approx(a[i].dTruthRow).epsilon(1e-9)); CHECK(dC == doctest::Approx(a[i].dTruthCol).epsilon(1e-9));
    }
    HImage img; img.GenImageConst("byte", 300, 200);
    EvalCase c; c.dR1 = 50; c.dC1 = 50; c.dR2 = 150; c.dC2 = 250;
    SynthSample smp = a[0]; smp.dOcclusion = 0.3; smp.dBright = 20; smp.dNoise = 5;
    const HImage out = applySample(img, smp, c);
    CHECK(out.Width().L() == 300); CHECK(out.Height().L() == 200);   // 尺寸不变（AdaptImageSize=false）
}
TEST_CASE("汇总: 固定行集的检出率/误检率/误差 mean/3σ/max/P95 精确；门槛判定") {
    QVector<EvalRow> rows;
    rows << row("synthetic", true, 0.3, 0.4, 0.1, 10) << row("synthetic", true, 0.0, 0.0, -0.3, 30) << row("synthetic", false, 0, 0, 0, 20)
         << row("natural", true, 0, 0, 0, 40) << row("negative", true, 0, 0, 0, 5) << row("negative", false, 0, 0, 0, 5);
    const EvalSummary s = summarize("a", "generic", rows);
    CHECK(s.nPositives == 4); CHECK(s.nFound == 3); CHECK(s.dDetectRate == doctest::Approx(0.75));
    CHECK(s.nNegatives == 2); CHECK(s.nFalsePos == 1); CHECK(s.dFalsePosRate == doctest::Approx(0.5));
    // 位置误差只看 synthetic 且 found：0.5 与 0.0 → mean 0.25，总体 σ 0.25 → 3σ 0.75，max 0.5
    CHECK(s.dPosMean == doctest::Approx(0.25)); CHECK(s.dPos3Sigma == doctest::Approx(0.75)); CHECK(s.dPosMax == doctest::Approx(0.5));
    CHECK(s.dAngMean == doctest::Approx(0.2)); CHECK(s.dAngMax == doctest::Approx(0.3));
    CHECK(s.dTimeMean == doctest::Approx(110.0 / 6.0));
    CHECK(s.dTimeP95 == doctest::Approx(40.0));   // 6 个样本最近秩 ceil(0.95×6)=6 → 第 6 大 = 40
    EvalGates g; g.bSet = true; g.dDetectRateMin = 0.99; g.dFalsePosRateMax = 0.0; g.dPosErr3SigmaMax = 0.3; g.dAngleErr3SigmaMax = 5;
    QStringList lstFail;
    CHECK_FALSE(gatePass(s, g, &lstFail));
    CHECK(lstFail.size() == 3);   // 检出率、误检率、位置 3σ
    g.bSet = false; CHECK(gatePass(s, g, &lstFail));
    // 20260908 ZJH 终审 M2：CSV 补了 errScale 列，21 个字段 = 20 个逗号（原 20 字段 19 逗号）
    CHECK(csvLine(rows[0]).count(',') == 20);
    // 20260908 ZJH 终审 M2：errScale 非零的一行——row() 造出的行 dScaleRow/dTruthScale 都是 1（errScale 恒 0，
    // 钉不住这一列真的被写出来），单独把 dScaleRow 改成 1.1，断言最后一个字段就是 |1.1 − 1.0| = 0.1
    EvalRow rScale = rows[0];
    rScale.dScaleRow = 1.1; rScale.dTruthScale = 1.0;
    CHECK(rScale.errScale() == doctest::Approx(0.1));
    const QStringList lstF = csvLine(rScale).split(QLatin1Char(','));
    REQUIRE(lstF.size() == 21);
    CHECK(lstF.last().toDouble() == doctest::Approx(0.1));
    CHECK(csvHeader().split(QLatin1Char(',')).size() == 21);   // 表头与数据行列数必须一致，否则表格软件读进来会错位
    CHECK(csvHeader().endsWith(QLatin1String("errScale")));
    CHECK(summaryMarkdown({s}, {}).contains("generic"));
}
