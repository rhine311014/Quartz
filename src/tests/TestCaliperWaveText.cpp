// 20261104 ZJH P3c（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P3「卡尺」）：卡尺工具页两处文字的拼法——
// 波形顶上一行标题（找边方法 · 平滑 σ / 信噪比门槛 · 阈值 · 量到的值或原因第一行）、图下读数末尾的两项说明（可选的边几条、位置跟着谁走）
#include <doctest/doctest.h>
#include "CaliperWaveText.h"

#include <QVariantList>

using namespace quartz;
using namespace quartz::ui;

namespace {
// 20261104 ZJH 一份标题输入：阈值档、单边找位、σ 1、阈值 20、信噪比门槛 4，量到 -10.5 px
CaliperTitleIn titleIn() {
    CaliperTitleIn in;   // 20261104 ZJH 输入
    in.strNode = QStringLiteral("卡尺");
    in.params.set(QStringLiteral("method"), QStringLiteral("threshold"));
    in.params.set(QStringLiteral("sigma"), 1.0);
    in.params.set(QStringLiteral("threshold"), 20.0);
    in.params.set(QStringLiteral("minSnr"), 4.0);
    in.params.set(QStringLiteral("mode"), QStringLiteral("pos"));
    in.strValue = QStringLiteral("-10.5");
    in.strUnit = QStringLiteral("px");
    return in;   // 20261104 ZJH 交回
}
// 20261104 ZJH 一个峰（sel = 能选）
QVariant peak(double dT, bool bSel) { return QVariantMap{{QStringLiteral("t"), dT}, {QStringLiteral("r"), 50.0}, {QStringLiteral("sel"), bSel}}; }
}  // namespace

TEST_CASE("P3c wave title: method, smoothing sigma or the signal gate, the threshold (threshold method only) and the measured value with its unit") {
    // 20261104 ZJH ① 阈值档：σ 与阈值都写，量到的值带单位（单边找位叫「边位置」）
    CaliperTitleIn in = titleIn();
    CHECK(caliperWaveTitle(in) == QStringLiteral("卡尺 · 阈值找边 · 平滑 σ=1 · 阈值 20 · 边位置 -10.5 px"));
    // 20261104 ZJH ② 参数一变字就变（σ 1.5、阈值 25.34）
    in.params.set(QStringLiteral("sigma"), 1.5);
    in.params.set(QStringLiteral("threshold"), 25.34);
    CHECK(caliperWaveTitle(in) == QStringLiteral("卡尺 · 阈值找边 · 平滑 σ=1.5 · 阈值 25.34 · 边位置 -10.5 px"));
    // 20261104 ZJH ③ 自动档：只有信噪比门槛，不写 σ 与阈值
    in.params.set(QStringLiteral("method"), QStringLiteral("auto"));
    in.params.set(QStringLiteral("minSnr"), 6.5);
    const QString strAuto = caliperWaveTitle(in);
    CHECK(strAuto == QStringLiteral("卡尺 · 自动找边 · 信噪比门槛 6.5 · 边位置 -10.5 px"));
    CHECK_FALSE(strAuto.contains(QStringLiteral("σ")));
    CHECK_FALSE(strAuto.contains(QStringLiteral("阈值 ")));
    // 20261104 ZJH ④ 边对量宽：量到的是宽度
    in = titleIn();
    in.params.set(QStringLiteral("mode"), QStringLiteral("pairs"));
    in.strValue = QStringLiteral("31.2");
    CHECK(caliperWaveTitle(in) == QStringLiteral("卡尺 · 阈值找边 · 平滑 σ=1 · 阈值 20 · 宽度 31.2 px"));
    // 20261104 ZJH ⑤ 逐个检测：工具名后带第几个（1 起）
    in = titleIn();
    in.nInst = 2;
    CHECK(caliperWaveTitle(in).startsWith(QStringLiteral("卡尺 · #3 · 阈值找边")));
    // 20261104 ZJH ⑥ 没有单位：只写值
    in = titleIn();
    in.strUnit.clear();
    CHECK(caliperWaveTitle(in).endsWith(QStringLiteral("边位置 -10.5")));
}

TEST_CASE("P3c wave title when nothing was measured: the first line of the reason, or just 'not measured'") {
    CaliperTitleIn in = titleIn();
    in.strValue = QStringLiteral("—");   // 20261104 ZJH 没量到（scalarPreview 写「—」）
    in.strWhy = QStringLiteral("量不到边（threshold=255）：框里的边最强 190\n第二行不写");
    CHECK(caliperWaveTitle(in) == QStringLiteral("卡尺 · 阈值找边 · 平滑 σ=1 · 阈值 20 · 量不到边（threshold=255）：框里的边最强 190"));
    in.strValue.clear();   // 20261104 ZJH 还没值（空）同样按没量到
    CHECK(caliperWaveTitle(in).endsWith(QStringLiteral("框里的边最强 190")));
    in.strWhy.clear();     // 20261104 ZJH 没写原因
    CHECK(caliperWaveTitle(in).endsWith(QStringLiteral(" · 没量到")));
}

TEST_CASE("P3c selectable edges: count the peaks marked selectable; no waveform counts as -1") {
    CHECK(caliperSelectableEdges(QVariantMap()) == -1);                                                     // 20261104 ZJH 空
    CHECK(caliperSelectableEdges(QVariantMap{{QStringLiteral("hint"), QStringLiteral("框出图了")}}) == -1);   // 20261104 ZJH 只有一句提示
    CHECK(caliperSelectableEdges(QVariantMap{{QStringLiteral("peaks"), QVariantList()}}) == 0);               // 20261104 ZJH 有波形、一个峰都没有
    const QVariantMap mapWave{{QStringLiteral("peaks"), QVariantList{peak(10.0, true), peak(20.0, false), peak(39.5, true)}}};
    CHECK(caliperSelectableEdges(mapWave) == 2);                                                            // 20261104 ZJH 两个能选
}

TEST_CASE("P3c readout notes: selectable edges then where the position follows, in the title bar's wording") {
    const QVector<WsReadoutNote> vec = caliperReadoutNotes(2, QStringLiteral("轮廓匹配"));
    REQUIRE(vec.size() == 2);
    CHECK(vec[0].strId == QStringLiteral("edges"));
    CHECK(vec[0].strValue == QStringLiteral("2"));
    CHECK(vec[0].strCaption == QStringLiteral("可选的边"));
    CHECK_FALSE(vec[0].strTip.isEmpty());
    CHECK(vec[1].strId == QStringLiteral("follow"));
    CHECK(vec[1].strValue == QStringLiteral("跟随：轮廓匹配"));   // 20261104 ZJH 同标题条「跟随：X」
    CHECK(vec[1].strCaption == QStringLiteral("位置"));
    CHECK(vec[1].strTip.contains(QStringLiteral("轮廓匹配")));
    // 20261104 ZJH 没有波形、不跟随
    const QVector<WsReadoutNote> vec2 = caliperReadoutNotes(-1, QString());
    REQUIRE(vec2.size() == 2);
    CHECK(vec2[0].strValue == QStringLiteral("—"));
    CHECK(vec2[1].strValue == QStringLiteral("不跟随"));
    CHECK_FALSE(vec2[1].strTip.isEmpty());
}
