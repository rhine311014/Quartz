// 20261026 ZJH P2-t3（设计 docs/superpowers/specs/2026-10-26-quartz-p2t-template-params-design.md 裁定 P2t-4）：查找期「自动」按实拍定值——
// 最低分数 = 最弱的真实实例 − 0.05（钳 0.30–0.80；线上或候选找到过的才算真实实例）；角度对称、半宽 = max(10°, 实拍最大角 + 5°)；告警带建议
#include <doctest/doctest.h>
#include "TemplateAuto.h"

#include <QJsonObject>
#include <cmath>

using namespace quartz::ui;

namespace {
BacktestSample autoSample(bool bOld, double dOld, bool bNew, double dNew, double dAngle) {
    BacktestSample s;
    s.bOldRan = true;
    s.bOldFound = bOld;
    s.dOld = dOld;
    s.bNewRan = true;
    s.bNewFound = bNew;
    s.dNew = dNew;
    s.dNewAngleDeg = dAngle;
    return s;
}
BacktestInputs autoInputs(double dTrain) {
    BacktestInputs in;
    in.bHasOnline = true;
    in.dThreshold = 0.5;
    in.train.bRan = true;
    in.train.bFound = true;
    in.train.dScore = dTrain;
    in.train.dAngleDeg = 0.0;
    return in;
}
}   // namespace

TEST_CASE("P2-t3 auto values: the weakest real instance minus 0.05 clamped to 0.30..0.80, false matches on part-less images ignored; angle symmetric with a 5 degree margin, at least 10") {
    BacktestInputs in = autoInputs(0.97);
    in.samples << autoSample(true, 0.9, true, 0.78, 3.2) << autoSample(false, 0.4, true, 0.71, -6.0)   // 20261026 ZJH 候选找到、线上没找到：也是真实实例
               << autoSample(true, 0.6, false, 0.45, NAN)    // 20261026 ZJH 线上找到、候选掉到 0.45：真实实例（要放下来的正是它）
               << autoSample(false, 0.1, false, 0.33, 40.0);  // 20261026 ZJH 都没找到（NG 图里没有件）：0.33 的误匹配不算、40° 也不算
    const TemplateAutoValues av = templateAutoValues(in);
    REQUIRE(av.bScore);
    CHECK(av.dMinScore == doctest::Approx(0.40));   // 20261026 ZJH 0.45 − 0.05
    CHECK(av.strScoreBasis.contains(QStringLiteral("0.45")));
    REQUIRE(av.bAngle);
    CHECK(av.dAngleStart == doctest::Approx(-11.0));   // 20261026 ZJH 最大 |−6| + 5 = 11
    CHECK(av.dAngleExtent == doctest::Approx(22.0));
    CHECK(av.strAngleBasis.contains(QStringLiteral("6.0")));
    // 20261026 ZJH 只有训练图：0.97 − 0.05 封顶 0.80；角度 ±10°
    const TemplateAutoValues one = templateAutoValues(autoInputs(0.97));
    CHECK(one.dMinScore == doctest::Approx(0.80));
    CHECK(one.dAngleStart == doctest::Approx(-10.0));
    CHECK(one.dAngleExtent == doctest::Approx(20.0));
    CHECK(one.strScoreBasis.contains(QStringLiteral("训练图")));
    // 20261026 ZJH 很弱的真实实例托底 0.30
    BacktestInputs weak = autoInputs(0.9);
    weak.samples << autoSample(true, 0.5, true, 0.31, 1.0);
    CHECK(templateAutoValues(weak).dMinScore == doctest::Approx(0.30));
    // 20261026 ZJH 训练图上都找不到：不定
    BacktestInputs bad = autoInputs(0.2);
    bad.train.bFound = false;
    CHECK_FALSE(templateAutoValues(bad).bScore);
    CHECK_FALSE(templateAutoValues(bad).bAngle);
}

TEST_CASE("P2-t3 template warnings: single image, fewer pyramid levels than auto, a high contrast with few points, positive-only angle window") {
    const QVariantMap roi{{QStringLiteral("r1"), 0.0}, {QStringLiteral("c1"), 0.0}, {QStringLiteral("r2"), 699.0}, {QStringLiteral("c2"), 899.0}};   // 20261026 ZJH 短边 700 → 自动 5 层
    CHECK(autoPyramidLevels(roi) == 5);
    CHECK(autoPyramidLevels(QVariantMap{{QStringLiteral("r1"), 0.0}, {QStringLiteral("c1"), 0.0}, {QStringLiteral("r2"), 20.0}, {QStringLiteral("c2"), 20.0}}) == 3);
    const QVariantMap model{{QStringLiteral("modelRoi"), roi}, {QStringLiteral("numLevels"), 2}, {QStringLiteral("contrast"), 60}};
    const QVariantMap live{{QStringLiteral("angleStart"), 0.0}, {QStringLiteral("angleExtent"), 5.0}};
    const QJsonObject json{{QStringLiteral("pointsBottom"), 42}};
    const QStringList lst = templateWarnings(QStringLiteral("ShapeMatch"), model, live, json, 0);
    CHECK(lst.size() == 4);
    CHECK(lst.join(QLatin1Char('|')).contains(QStringLiteral("只有训练图")));
    CHECK(lst.join(QLatin1Char('|')).contains(QStringLiteral("2 层")));
    CHECK(lst.join(QLatin1Char('|')).contains(QStringLiteral("42")));
    CHECK(lst.join(QLatin1Char('|')).contains(QStringLiteral("0.0°～5.0°")));
    // 20261026 ZJH 都好：有生产图、层数自动、对比度自动、角度对称
    const QVariantMap good{{QStringLiteral("modelRoi"), roi}, {QStringLiteral("numLevels"), 0}, {QStringLiteral("contrast"), 0}};
    const QVariantMap liveGood{{QStringLiteral("angleStart"), -10.0}, {QStringLiteral("angleExtent"), 20.0}};
    CHECK(templateWarnings(QStringLiteral("ShapeMatch"), good, liveGood, json, 12).isEmpty());
    CHECK(templateWarnings(QStringLiteral("NccMatch"), model, live, json, 0).isEmpty());   // 20261026 ZJH 只按形状匹配说
}

// 20261026 ZJH P2-t3 评审 I7 / 边界：候选一个实例都没有的样本不拽低最低分数；实拍 178° 封顶整圈；训练图上的角也算；标志映射；告警的点数边界
TEST_CASE("P2-t3 auto values: a sample where the candidate has no instance does not drag the minimum down; the window caps at a full turn; the training image angle counts; flag mapping; warning edges") {
    BacktestInputs in = autoInputs(0.9);
    in.samples << autoSample(true, 0.7, false, 0.0, NAN);   // 20261026 ZJH 线上找到、候选一个实例都没有（分数 0）
    CHECK(templateAutoValues(in).dMinScore == doctest::Approx(0.80));   // 20261026 ZJH 只按训练图 0.9 − 0.05 → 封顶 0.80（不是托底 0.30）
    BacktestInputs wide = autoInputs(0.9);
    wide.samples << autoSample(true, 0.9, true, 0.88, 178.0);
    const TemplateAutoValues avWide = templateAutoValues(wide);
    CHECK(avWide.dAngleStart == doctest::Approx(-180.0));
    CHECK(avWide.dAngleExtent == doctest::Approx(360.0));
    BacktestInputs tilt = autoInputs(0.9);
    tilt.train.dAngleDeg = 7.0;   // 20261026 ZJH 训练图上的件就斜着 7°
    CHECK(templateAutoValues(tilt).dAngleExtent == doctest::Approx(24.0));   // 20261026 ZJH 半宽 7 + 5 = 12
    CHECK(tplAutoFlagOf(QStringLiteral("minScore")) == QLatin1String(kTplAutoScore));
    CHECK(tplAutoFlagOf(QStringLiteral("angleStart")) == QLatin1String(kTplAutoAngle));
    CHECK(tplAutoFlagOf(QStringLiteral("angleExtent")) == QLatin1String(kTplAutoAngle));
    CHECK(tplAutoFlagOf(QStringLiteral("scoreMin")).isEmpty());
    // 20261026 ZJH 点数 99 报、100 不报（对比度手填）
    const QVariantMap model{{QStringLiteral("contrast"), 30}};
    CHECK(templateWarnings(QStringLiteral("ShapeMatch"), model, QVariantMap(), QJsonObject{{QStringLiteral("pointsBottom"), 99}}, 5).size() == 1);
    CHECK(templateWarnings(QStringLiteral("ShapeMatch"), model, QVariantMap(), QJsonObject{{QStringLiteral("pointsBottom"), 100}}, 5).isEmpty());
}
