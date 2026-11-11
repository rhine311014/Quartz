// 20261026 ZJH P2-t2（设计 docs/superpowers/specs/2026-10-26-quartz-p2t-template-params-design.md §1 t2）：模板页效果条的内容——
// 结论用评估自己的判断与判定线（评审 I4：最低分数与相似度取大的那个）；没实例另说（I5）；蓝带 = 查找范围（angle_end = start + extent），
// 没有角度窗不画；刻度盖住蓝带与针、至少 ±10° 至多 ±180°；信息行版本 / 点数 / 金字塔 / 评估耗时
#include <doctest/doctest.h>
#include "TemplateEffect.h"

#include <QJsonObject>
#include <cmath>
#include <limits>

using namespace quartz::ui;

namespace {
// 20261026 ZJH 跑成了的评估（门限 dT、分数 dScore、找到按评估自己判）
EvalOutcome ranEval(double dScore, double dT, double dAngle, int nCount, qint64 nUs) {
    EvalOutcome o;
    o.bRan = true;
    o.dScore = dScore;
    o.dThreshold = dT;
    o.bFound = dScore >= dT;
    o.dAngleDeg = dAngle;
    o.nCount = nCount;
    o.nUs = nUs;
    return o;
}
}   // namespace

TEST_CASE("P2-t2 template effect: found and not found follow the evaluation and its threshold, the band is the search window and the scale covers band and needle") {
    const QJsonObject json{{QStringLiteral("pointsBottom"), 830}, {QStringLiteral("pointsTop"), 15}, {QStringLiteral("numLevels"), 5}};
    const TemplateEffect e = templateEffectOf(ranEval(0.83, 0.7, 3.5, 1, 12300), 0.5, -10.0, 20.0, 3, json);
    CHECK(e.bShown);
    CHECK(e.bFound);
    CHECK(e.bHasAngle);
    CHECK(e.bHasBand);
    CHECK(e.dMinScore == doctest::Approx(0.7));   // 20261026 ZJH 评估时的门限（不是后备的 0.5）
    CHECK(e.dAngleDeg == doctest::Approx(3.5));
    CHECK(e.dBandLowDeg == doctest::Approx(-10.0));
    CHECK(e.dBandHighDeg == doctest::Approx(10.0));
    CHECK(e.dScaleHalfDeg == doctest::Approx(12.0));   // 20261026 ZJH 10 × 1.2
    CHECK(e.strVerdict.startsWith(QStringLiteral("找到")));
    CHECK(e.strVerdict.contains(QStringLiteral("0.83")));
    CHECK(e.strVerdict.contains(QStringLiteral("0.70")));
    CHECK(e.strInfo.contains(QStringLiteral("v3")));
    CHECK(e.strInfo.contains(QStringLiteral("830")));
    CHECK(e.strInfo.contains(QStringLiteral("15")));
    CHECK(e.strInfo.contains(QStringLiteral("5")));
    CHECK(e.strInfo.contains(QStringLiteral("12.3")));
    // 20261026 ZJH 刻度上的位置：−半宽 0、0° 居中、+半宽 1、超出钳边
    CHECK(effectAngleFrac(e, -12.0) == doctest::Approx(0.0));
    CHECK(effectAngleFrac(e, 0.0) == doctest::Approx(0.5));
    CHECK(effectAngleFrac(e, 12.0) == doctest::Approx(1.0));
    CHECK(effectAngleFrac(e, 90.0) == doctest::Approx(1.0));
    CHECK(effectAngleFrac(e, -90.0) == doctest::Approx(0.0));
    // 20261026 ZJH 原缺省只查正方向（0 起、范围 5）：蓝带 0..5，刻度至少 ±10°
    const TemplateEffect e5 = templateEffectOf(ranEval(0.83, 0.7, 3.5, 1, 0), 0.5, 0.0, 5.0, 3, json);
    CHECK(e5.dBandLowDeg == doctest::Approx(0.0));
    CHECK(e5.dBandHighDeg == doctest::Approx(5.0));
    CHECK(e5.dScaleHalfDeg == doctest::Approx(10.0));
    CHECK_FALSE(e5.strInfo.contains(QStringLiteral("ms")));   // 20261026 ZJH 没有耗时不写
    // 20261026 ZJH 针在 40° 时刻度跟着放宽（48°）；整圈的窗封顶 180°
    CHECK(templateEffectOf(ranEval(0.83, 0.7, 40.0, 1, 0), 0.5, 0.0, 5.0, 3, json).dScaleHalfDeg == doctest::Approx(48.0));
    CHECK(templateEffectOf(ranEval(0.83, 0.7, 0.0, 1, 0), 0.5, -180.0, 360.0, 3, json).dScaleHalfDeg == doctest::Approx(180.0));
    // 20261026 ZJH 分数恰在判定线上算找到（评估自己判的）；低一点算没找到、没有针、结论写最高分
    CHECK(templateEffectOf(ranEval(0.7, 0.7, 0.0, 1, 0), 0.5, 0.0, 5.0, 3, json).bFound);
    const TemplateEffect eNg = templateEffectOf(ranEval(0.41, 0.7, 2.0, 1, 0), 0.5, 0.0, 5.0, 3, json);
    CHECK_FALSE(eNg.bFound);
    CHECK_FALSE(eNg.bHasAngle);
    CHECK(eNg.strVerdict.startsWith(QStringLiteral("没找到")));
    CHECK(eNg.strVerdict.contains(QStringLiteral("0.41")));
    // 20261026 ZJH 评审 I5：一个实例都没有：不写「最高 0.00」
    const TemplateEffect eNone = templateEffectOf(ranEval(0.0, 0.7, std::numeric_limits<double>::quiet_NaN(), 0, 0), 0.5, 0.0, 5.0, 3, json);
    CHECK(eNone.strVerdict.startsWith(QStringLiteral("没找到")));
    CHECK_FALSE(eNone.strVerdict.contains(QStringLiteral("0.00")));
}

TEST_CASE("P2-t2 template effect: not evaluated draws nothing, a failed run says why, no angle window draws no band, an unregistered model says so, a missing angle draws no needle, the score is clamped") {
    EvalOutcome none;
    const TemplateEffect e0 = templateEffectOf(none, 0.5, 0.0, 5.0, 0, QJsonObject());
    CHECK_FALSE(e0.bShown);
    CHECK(e0.strInfo.contains(QStringLiteral("未登记")));
    EvalOutcome bad;
    bad.strError = QStringLiteral("尚未训练");
    const TemplateEffect e1 = templateEffectOf(bad, 0.5, 0.0, 5.0, 2, QJsonObject());
    CHECK(e1.bShown);
    CHECK_FALSE(e1.bRan);
    CHECK(e1.strVerdict.contains(QStringLiteral("尚未训练")));
    // 20261102 ZJH 没有角度窗：不画蓝带
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    CHECK_FALSE(templateEffectOf(ranEval(0.9, 0.5, 1.0, 1, 0), 0.5, dNaN, dNaN, 2, QJsonObject()).bHasBand);
    // 20261026 ZJH 角度缺省 NaN（工具没给）：没有针
    const TemplateEffect e2 = templateEffectOf(ranEval(0.9, 0.5, dNaN, 1, 0), 0.5, 0.0, 5.0, 2, QJsonObject());
    CHECK(e2.bFound);
    CHECK_FALSE(e2.bHasAngle);
    CHECK_FALSE(e2.strInfo.contains(QStringLiteral("点")));   // 20261026 ZJH 摘要没有点数不写
    // 20261026 ZJH 分数超出 0..1 钳进条里；评估没带门限用后备
    EvalOutcome hi = ranEval(1.7, 0.0, 0.0, 1, 0);
    hi.bFound = true;
    const TemplateEffect e3 = templateEffectOf(hi, 0.6, 0.0, 5.0, 2, QJsonObject());
    CHECK(e3.dScore == doctest::Approx(1.0));
    CHECK(e3.dMinScore == doctest::Approx(0.6));
}

// 20261102 ZJH 第 1 刀 A5（docs/界面与原型操作对照-2026-11-02.md）：查找范围外的件——线上那一次没找到、全角度再找一次找到了且落在蓝带外：
// 结论点名「转了多少度、不在查找范围几度到几度」，针画在这一件的角度上并标「在范围外」，刻度放宽盖住它
TEST_CASE("Cut 1 A5 template effect: a part found only by the full-angle retry and outside the band is named with its angle and the search window") {
    EvalOutcome o = ranEval(0.0, 0.7, std::numeric_limits<double>::quiet_NaN(), 0, 0);   // 20261102 ZJH 线上那一次：一个像样的都没有
    o.bWideRan = true;          // 20261102 ZJH 全角度那一次跑成了
    o.bWideFound = true;        // 20261102 ZJH 而且找到了
    o.dWideAngleDeg = -13.2;    // 20261102 ZJH 这件转了 −13.2°
    const TemplateEffect e = templateEffectOf(o, 0.5, 0.0, 5.0, 2, QJsonObject());
    CHECK_FALSE(e.bFound);                                         // 20261102 ZJH 仍是没找到（产线那一下确实找不到）
    CHECK(e.bHasAngle);                                            // 20261102 ZJH 有针
    CHECK(e.bAngleOutside);                                        // 20261102 ZJH 针在蓝带外
    CHECK(e.dAngleDeg == doctest::Approx(-13.2));                  // 20261102 ZJH 针在这一件的角度上
    CHECK(e.dScaleHalfDeg >= 13.2);                                // 20261102 ZJH 刻度盖住针
    CHECK(e.strVerdict.startsWith(QStringLiteral("没找到")));
    CHECK(e.strVerdict.contains(QStringLiteral("-13.2")));          // 20261102 ZJH 点名转了多少
    CHECK(e.strVerdict.contains(QStringLiteral("0.0")));            // 20261102 ZJH 范围下沿
    CHECK(e.strVerdict.contains(QStringLiteral("5.0")));            // 20261102 ZJH 范围上沿
    CHECK(e.strVerdict.contains(QStringLiteral("不在查找范围")));
}

// 20261102 ZJH 第 1 刀 A5：全角度那一次还没回来写「正在再找」；回来了没找到 / 找到却在蓝带里（越界不是原因）都照旧说，不画越界针
TEST_CASE("Cut 1 A5 template effect: a pending retry says so, a retry that also misses or lands inside the band keeps the plain verdict") {
    EvalOutcome pend = ranEval(0.0, 0.7, std::numeric_limits<double>::quiet_NaN(), 0, 0);
    pend.bWidePending = true;   // 20261102 ZJH 全角度那一次在跑
    const TemplateEffect ePend = templateEffectOf(pend, 0.5, 0.0, 5.0, 2, QJsonObject());
    CHECK(ePend.strVerdict.contains(QStringLiteral("没有像它的东西")));
    CHECK(ePend.strVerdict.contains(QStringLiteral("正在全角度再找一次")));
    CHECK_FALSE(ePend.bAngleOutside);
    EvalOutcome miss = ranEval(0.31, 0.7, std::numeric_limits<double>::quiet_NaN(), 1, 0);
    miss.bWideRan = true;       // 20261102 ZJH 全角度也没找到
    miss.bWideFound = false;
    const TemplateEffect eMiss = templateEffectOf(miss, 0.5, 0.0, 5.0, 2, QJsonObject());
    CHECK(eMiss.strVerdict.contains(QStringLiteral("最高 0.31")));
    CHECK_FALSE(eMiss.strVerdict.contains(QStringLiteral("正在")));
    CHECK_FALSE(eMiss.bHasAngle);
    CHECK_FALSE(eMiss.bAngleOutside);
    EvalOutcome inside = ranEval(0.31, 0.7, std::numeric_limits<double>::quiet_NaN(), 1, 0);
    inside.bWideRan = true;     // 20261102 ZJH 全角度找到了，但角度就在蓝带里：越界不是原因
    inside.bWideFound = true;
    inside.dWideAngleDeg = 2.0;
    const TemplateEffect eIn = templateEffectOf(inside, 0.5, 0.0, 5.0, 2, QJsonObject());
    CHECK(eIn.strVerdict.contains(QStringLiteral("最高 0.31")));
    CHECK_FALSE(eIn.strVerdict.contains(QStringLiteral("不在查找范围")));
    CHECK_FALSE(eIn.bAngleOutside);
    // 20261102 ZJH 线上那一次找到了：全角度的字段即使有也不理
    EvalOutcome found = ranEval(0.9, 0.7, 3.0, 1, 0);
    found.bWideRan = true;
    found.bWideFound = true;
    found.dWideAngleDeg = -40.0;
    const TemplateEffect eFound = templateEffectOf(found, 0.5, 0.0, 5.0, 2, QJsonObject());
    CHECK(eFound.bFound);
    CHECK_FALSE(eFound.bAngleOutside);
    CHECK(eFound.dAngleDeg == doctest::Approx(3.0));
}

// 20261111 ZJH S3 修（评审 S7③）：灰度 / 形变匹配的训练摘要是「参考点」方言（refRow / refCol / refLen1 / refLen2，后两个是半宽 / 半高）——信息行补「模型区 W×H · 参考点」；
// 形状匹配的摘要（点数 / 层数）没有这几个键，信息行不多出这一项
TEST_CASE("S3-fix template effect info line: gray / deform summaries show the model area size and the reference point, shape summaries do not") {
    const QJsonObject jsonRef{{QStringLiteral("refRow"), 120.5}, {QStringLiteral("refCol"), 200.5}, {QStringLiteral("refLen1"), 30.0}, {QStringLiteral("refLen2"), 15.0}};
    const TemplateEffect e = templateEffectOf(ranEval(0.83, 0.7, 0.0, 1, 0), 0.5, 0.0, 5.0, 2, jsonRef);
    CHECK(e.strInfo.contains(QStringLiteral("模型区 60×30 px")));   // 20261111 ZJH 宽 = 2 × refLen1，高 = 2 × refLen2
    CHECK(e.strInfo.contains(QStringLiteral("参考点 (120.5, 200.5)")));   // 20261111 ZJH 一位小数
    const QJsonObject jsonShape{{QStringLiteral("pointsBottom"), 830}, {QStringLiteral("pointsTop"), 15}, {QStringLiteral("numLevels"), 5}};
    CHECK_FALSE(templateEffectOf(ranEval(0.83, 0.7, 0.0, 1, 0), 0.5, 0.0, 5.0, 2, jsonShape).strInfo.contains(QStringLiteral("模型区")));
    const QJsonObject jsonHalf{{QStringLiteral("refRow"), 1.0}, {QStringLiteral("refCol"), 2.0}};   // 20261111 ZJH 键不齐（缺半宽 / 半高）：不写
    CHECK_FALSE(templateEffectOf(ranEval(0.83, 0.7, 0.0, 1, 0), 0.5, 0.0, 5.0, 2, jsonHalf).strInfo.contains(QStringLiteral("模型区")));
}
