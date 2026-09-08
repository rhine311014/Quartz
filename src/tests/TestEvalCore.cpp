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
              "synthetic": {"count": 3, "seed": 7, "seedRounds": 3, "rotDeg": [-30, 30], "scale": [0.9, 1.1], "shiftPx": [-5, 5], "occlusion": [0, 0.2], "brightness": [-10, 10], "noiseSigma": [0, 4]},
              "clutterCircles": [[700.5, 548.6, 21.6]],
              "gates": {"detectRateMin": 0.8, "falsePosRateMax": 0.1, "posErr3SigmaMax": 1.5, "angleErr3SigmaMax": 2.0},
              "compareToClassic": false }],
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
    // 20260908 ZJH SM 后续波 W1-1/W1-2：三个新键。逐用例 gates 与全局 gates 键名一模一样、整段生效；
    // compareToClassic 退出「通用不劣于经典」的比较；seedRounds 把同一份合成谱按 nSeed+r 多采几轮
    CHECK(c.synth.nSeedRounds == 3);
    REQUIRE(c.gates.bSet);
    CHECK(c.gates.dDetectRateMin == doctest::Approx(0.8));
    CHECK(c.gates.dFalsePosRateMax == doctest::Approx(0.1));
    CHECK(c.gates.dPosErr3SigmaMax == doctest::Approx(1.5));
    CHECK(c.gates.dAngleErr3SigmaMax == doctest::Approx(2.0));
    CHECK_FALSE(c.bCompareToClassic);
    // 20260908 ZJH 用例级 gates **不**改写全局：覆盖只发生在 EvalRunner 判定的那一刻（用例有就用用例的），
    // 配置对象里两份门槛各自原样保留——否则同一份 cfg 跑第二个用例时会拿到被上一个用例污染过的全局门槛
    CHECK(cfg.gates.dPosErr3SigmaMax == 0.3);
    QJsonObject bad = QJsonDocument::fromJson(kJson).object(); bad.insert("engines", QJsonArray{"halcon"});
    CHECK_FALSE(EvalConfig::parse(bad, "C:/base", &cfg, &strErr)); CHECK(strErr.contains("engines"));
    QJsonObject noRoi = QJsonDocument::fromJson(kJson).object();
    QJsonArray cases = noRoi.value("cases").toArray(); QJsonObject c0 = cases[0].toObject(); c0.remove("modelRoi"); cases[0] = c0; noRoi.insert("cases", cases);
    CHECK_FALSE(EvalConfig::parse(noRoi, "C:/base", &cfg, &strErr)); CHECK(strErr.contains("modelRoi"));
    // 20260908 ZJH SM 后续波 W1-1/W1-2：三个新键都不写时的缺省——gates 未设（判定时落回全局）、参与「不劣于
    // 经典」的比较、只采一轮。缺省值错了会静默改变所有老配置的行为，必须钉住
    QJsonObject dflt = QJsonDocument::fromJson(kJson).object();
    QJsonArray casesD = dflt.value("cases").toArray(); QJsonObject cD = casesD[0].toObject();
    cD.remove("gates"); cD.remove("compareToClassic");
    QJsonObject sD = cD.value("synthetic").toObject(); sD.remove("seedRounds"); cD.insert("synthetic", sD);
    casesD[0] = cD; dflt.insert("cases", casesD);
    EvalConfig cfgD;
    REQUIRE_MESSAGE(EvalConfig::parse(dflt, "C:/base", &cfgD, &strErr), strErr.toStdString());
    CHECK_FALSE(cfgD.vecCases[0].gates.bSet);
    CHECK(cfgD.vecCases[0].bCompareToClassic);
    CHECK(cfgD.vecCases[0].synth.nSeedRounds == 1);
    // 20260908 ZJH SM 后续波 W1-2：seedRounds 越界（这里 21，上限 20）必须**报错**而不是静默钳到 20——钳了用户
    // 看不出自己写错，报告上的样本量与配置对不上，回头复盘是个查不明白的坑；文案要点名 seedRounds 这个键
    QJsonObject badRounds = QJsonDocument::fromJson(kJson).object();
    QJsonArray casesB = badRounds.value("cases").toArray(); QJsonObject cB = casesB[0].toObject();
    QJsonObject sB = cB.value("synthetic").toObject(); sB.insert("seedRounds", 21); cB.insert("synthetic", sB);
    casesB[0] = cB; badRounds.insert("cases", casesB);
    EvalConfig cfgB;
    CHECK_FALSE(EvalConfig::parse(badRounds, "C:/base", &cfgB, &strErr));
    CHECK(strErr.contains("seedRounds"));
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
// 20260908 ZJH SM 后续波 W1-2：多种子多轮。判据全是解析的——「第 r 轮 = 用种子 nSeed+r 单独跑一轮」这条等式
// 可以直接用同一个函数造出右边来逐位比对（同一个 mt19937 序列、同一串 uniform_real_distribution 调用，必须逐位相等，
// 所以这里用 == 而不是 Approx）。这同时钉住了两件事：多轮真的换了种子（不是把同一批样本抄三份），
// 以及 seedRounds==1 与本波之前的行为逐字节一致（老配置、老结论不受影响）
TEST_CASE("合成样本多轮: 轮数×每轮数=总数、nIndex 跨轮全局递增、第 r 轮 == 用 nSeed+r 单独跑一轮") {
    SynthSpec s; s.nCount = 2; s.nSeed = 11; s.dRotMin = -45; s.dRotMax = 45;
    s.dScaleMin = 0.8; s.dScaleMax = 1.2; s.dShiftMin = -30; s.dShiftMax = 30;
    s.nSeedRounds = 3;
    const QVector<SynthSample> r3 = generateSamples(s, 100.0, 110.0);
    REQUIRE(r3.size() == 6);   // 3 轮 × 每轮 2 个
    for (int i = 0; i < 6; ++i) CHECK(r3[i].nIndex == i);   // 全局递增、跨轮不重号
    CHECK(r3[0].nRound == 0); CHECK(r3[1].nRound == 0);
    CHECK(r3[2].nRound == 1); CHECK(r3[3].nRound == 1);
    CHECK(r3[4].nRound == 2); CHECK(r3[5].nRound == 2);
    CHECK(r3[0].dRotDeg != r3[2].dRotDeg);   // 前两轮的第一个样本必须不同：种子不同，样本才真的变多了
    // 第 0 轮 == seedRounds=1（种子就是 nSeed）：老配置逐字节不变
    SynthSpec s1 = s; s1.nSeedRounds = 1;
    const QVector<SynthSample> r1 = generateSamples(s1, 100.0, 110.0);
    REQUIRE(r1.size() == 2);
    CHECK(r1[0].dRotDeg == r3[0].dRotDeg);
    CHECK(r1[1].dShiftCol == r3[1].dShiftCol);
    CHECK(r1[1].dScale == r3[1].dScale);
    // 第 1 轮 == 用 nSeed+1 单独跑一轮
    SynthSpec sNext = s1; sNext.nSeed = s.nSeed + 1;
    const QVector<SynthSample> rNext = generateSamples(sNext, 100.0, 110.0);
    REQUIRE(rNext.size() == 2);
    CHECK(rNext[0].dRotDeg == r3[2].dRotDeg);
    CHECK(rNext[1].dShiftRow == r3[3].dShiftRow);
    // 20260908 ZJH 轮数非法（0/负数）时按 1 轮兜底而不是返回空：SynthSpec 可以被测试/调用方直接构造，
    // 绕过 EvalConfig::parse 的 1–20 校验；返回空会让调用方看到「合成谱像是没配」，比兜底难查得多
    SynthSpec sZero = s1; sZero.nSeedRounds = 0;
    CHECK(generateSamples(sZero, 100.0, 110.0).size() == 2);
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
    // 20260908 ZJH SM 后续波 W1-4：再补一列 error（查找是否报错，0/1），22 个字段 = 21 个逗号
    CHECK(csvLine(rows[0]).count(',') == 21);
    // 20260908 ZJH 终审 M2：errScale 非零的一行——row() 造出的行 dScaleRow/dTruthScale 都是 1（errScale 恒 0，
    // 钉不住这一列真的被写出来），单独把 dScaleRow 改成 1.1，断言最后一个字段就是 |1.1 − 1.0| = 0.1
    EvalRow rScale = rows[0];
    rScale.dScaleRow = 1.1; rScale.dTruthScale = 1.0;
    CHECK(rScale.errScale() == doctest::Approx(0.1));
    const QStringList lstF = csvLine(rScale).split(QLatin1Char(','));
    REQUIRE(lstF.size() == 22);
    // 20260908 ZJH SM 后续波 W1-4：error 列挤到了末尾，errScale 退到倒数第二个字段
    CHECK(lstF.at(lstF.size() - 2).toDouble() == doctest::Approx(0.1));
    CHECK(csvHeader().split(QLatin1Char(',')).size() == 22);   // 表头与数据行列数必须一致，否则表格软件读进来会错位
    CHECK(csvHeader().endsWith(QLatin1String("error")));
    CHECK(summaryMarkdown({s}, {}).contains("generic"));
    // 20260908 ZJH SM 后续波 W1-4：查找出错的行不进耗时统计。给一行 dTimeMs=999 且 bError=true——999 比在场
    // 任何一个耗时都大得多，只要它混进去，mean 与 P95 必然都会变；两个数一动不动，才证明这一行真的被剔干净了。
    // 检出率的分母**不**跟着剔：出错仍然是「这个正样本没找到」，nPositives 从 4 涨到 5、nFound 仍是 3
    QVector<EvalRow> rowsErr = rows;
    EvalRow rErr = row("synthetic", false, 0, 0, 0, 999);
    rErr.bError = true;
    rowsErr << rErr;
    const EvalSummary sErr = summarize("a", "generic", rowsErr);
    CHECK(sErr.nErrors == 1);
    CHECK(sErr.nPositives == 5); CHECK(sErr.nFound == 3);
    CHECK(sErr.dDetectRate == doctest::Approx(0.6));
    CHECK(sErr.dTimeMean == doctest::Approx(110.0 / 6.0));   // 与不含出错行时一模一样：999 没进 mean
    CHECK(sErr.dTimeP95 == doctest::Approx(40.0));           // 也没进 P95（否则最近秩会指到 999）
    CHECK(csvLine(rErr).endsWith(QLatin1String(",1")));      // error 列 = 1
    CHECK(csvLine(rows[0]).endsWith(QLatin1String(",0")));   // 正常行 = 0
    CHECK(summaryMarkdown({sErr}, {}).contains(QStringLiteral("出错")));   // 汇总表要能看见剔了几行
}
