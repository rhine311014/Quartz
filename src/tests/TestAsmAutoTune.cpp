// 20261012 ZJH Q5-T7 装配向导「一键调优」的核心（设计 docs/superpowers/specs/2026-10-12-quartz-q5-easytouch-design.md §4、裁定 Q5-R8）。
//
// 为什么非测不可：
//   · 一键调优直接改方案里的工具参数：调错工位（别的装配工位的、停用的）、没图也去调，都会把现场调好的值改坏；
//   · 写参走 Solution::setParams（整批校验、审计、热更新）——绕开它写进去的值工位那边整份拒收、界面看不出来；
//   · 汇总要点名没图的工位，否则用户以为全调过了。
#include <doctest/doctest.h>

#include "AsmAutoTune.h"   // 被测
#include "AsmCreate.h"     // createAssemblyStation / defaultAssemblyDef
#include "AsmTrunk.h"      // positionStationName
#include "AssemblyDef.h"
#include "PluginHost.h"    // 装真插件（写参校验按插件规格）
#include "Solution.h"
#include "ToolRegistry.h"

#include <HalconCpp.h>
#include <QCoreApplication>
#include <QJsonObject>
#include <algorithm>
#include <cmath>
#include <vector>

using namespace quartz::assembly;
using quartz::vision::FlowNode;
using quartz::vision::Solution;

namespace {

// 20261012 ZJH 200 × 200：亮底 220、暗条 [80, 120]（40），2 px 斜坡
HalconCpp::HImage barImage() {
    constexpr int nW = 200, nH = 200;
    auto fnStep = [](double dX, double dX0) { return std::clamp((dX - dX0) / 2.0 + 0.5, 0.0, 1.0); };
    std::vector<unsigned char> vecBuf(static_cast<std::size_t>(nW) * nH);
    for (int c = 0; c < nW; ++c) {
        const double dV = 220.0 - 180.0 * (fnStep(c, 80.0) - fnStep(c, 120.0));
        for (int r = 0; r < nH; ++r) vecBuf[static_cast<std::size_t>(r) * nW + c] = static_cast<unsigned char>(std::lround(dV));
    }
    return HalconCpp::HImage("byte", nW, nH, vecBuf.data());
}

// 20261012 ZJH 一把横跨暗条的卡尺（边对、阈值 dThr）
FlowNode caliper(const QString& strName, double dThr, bool bEnabled) {
    FlowNode n;
    n.strName = strName;
    n.strType = QStringLiteral("Caliper");
    n.bEnabled = bEnabled;
    n.params.set(QStringLiteral("mode"), QStringLiteral("pairs"));
    n.params.set(QStringLiteral("measureRoi"), QVariantMap{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 100.0}, {QStringLiteral("phi"), 0.0},
                                                          {QStringLiteral("len1"), 30.0}, {QStringLiteral("len2"), 5.0}});
    n.params.set(QStringLiteral("threshold"), dThr);
    return n;
}

}   // namespace

TEST_CASE("Q5-T7 一键调优核心：装配工位名下启用的卡尺按各工位最近一帧调——偏高的阈值调下来写进方案、没图的工位跳过并点名、停用的不动、再调一次已合适不写；不是装配工位什么都不列") {
    quartz::vision::ToolRegistry registry;
    quartz::vision::PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    REQUIRE(registry.has(QStringLiteral("Caliper")));
    Solution sol = Solution::makeEmpty(QStringLiteral("调优用例"));
    sol.cameras.insert(QStringLiteral("相机1"), QJsonObject());
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(createAssemblyStation(&sol, QStringLiteral("装配1"), defaultAssemblyDef({QStringLiteral("相机1")}, {}), &chg, &strErr), strErr.toStdString());
    const QString strT = positionStationName(QStringLiteral("装配1"), QStringLiteral("目标1"));
    const QString strO = positionStationName(QStringLiteral("装配1"), QStringLiteral("对象1"));
    REQUIRE(sol.station(strT) != nullptr);
    REQUIRE(sol.station(strO) != nullptr);
    // 20261012 ZJH 目标1：一把启用、一把停用；对象1：一把启用
    sol.station(strT)->flow.nodes << caliper(QStringLiteral("卡尺1"), 250.0, true) << caliper(QStringLiteral("卡尺2"), 250.0, false);
    sol.station(strO)->flow.nodes << caliper(QStringLiteral("卡尺3"), 250.0, true);
    // 20261012 ZJH ① 列出能调的：按位置表顺序、停用的不算；位置工位自己不是装配工位
    const QVector<AsmTuneTarget> vecT = asmTuneTargets(sol, QStringLiteral("装配1"));
    REQUIRE(vecT.size() == 2);
    CHECK(vecT[0].strStation == strT);
    CHECK(vecT[0].strNode == QStringLiteral("卡尺1"));
    CHECK(vecT[1].strStation == strO);
    CHECK(vecT[1].strNode == QStringLiteral("卡尺3"));
    CHECK(asmTuneTargets(sol, strT).isEmpty());
    CHECK(asmTuneTargets(sol, QStringLiteral("没有这个工位")).isEmpty());
    // 20261012 ZJH ② 目标1 有图、对象1 没图
    const HalconCpp::HImage img = barImage();
    int nAsked = 0;   // 20261012 ZJH 取帧次数（每个工位只取一次）
    auto fnImage = [&](const QString& strSt) {
        ++nAsked;
        return strSt == strT ? img : HalconCpp::HImage();
    };
    const AsmAutoTuneReport r = asmAutoTune(&sol, registry, QStringLiteral("装配1"), fnImage);
    CHECK(nAsked == 2);
    CHECK(r.nTuned == 1);
    CHECK(r.nSkipped == 1);
    CHECK(r.nFailed == 0);
    const double dThr = sol.station(strT)->flow.node(QStringLiteral("卡尺1"))->params.value(QStringLiteral("threshold")).toDouble();
    CHECK(dThr < 250.0);
    CHECK(dThr >= 1.0);
    CHECK(sol.station(strT)->flow.node(QStringLiteral("卡尺2"))->params.value(QStringLiteral("threshold")).toDouble() == doctest::Approx(250.0));   // 20261012 ZJH 停用的不动
    CHECK(sol.station(strO)->flow.node(QStringLiteral("卡尺3"))->params.value(QStringLiteral("threshold")).toDouble() == doctest::Approx(250.0));   // 20261012 ZJH 没图的不动
    const QString strLines = r.lstLines.join(QLatin1Char('\n'));
    INFO(strLines.toStdString());
    CHECK(strLines.contains(QStringLiteral("卡尺1")));
    CHECK(strLines.contains(QStringLiteral("阈值")));
    CHECK(strLines.contains(strO));
    CHECK(strLines.contains(QStringLiteral("先拍一次")));
    CHECK(asmAutoTuneSummary(r).contains(QStringLiteral("调了 1 个")));
    CHECK(asmAutoTuneSummary(r).contains(QStringLiteral("没图跳过 1 个")));
    // 20261012 ZJH ③ 再调一次：已是合适的值，不写
    const AsmAutoTuneReport r2 = asmAutoTune(&sol, registry, QStringLiteral("装配1"), fnImage);
    CHECK(r2.nTuned == 0);
    CHECK(r2.nUnchanged == 1);
    CHECK(sol.station(strT)->flow.node(QStringLiteral("卡尺1"))->params.value(QStringLiteral("threshold")).toDouble() == doctest::Approx(dThr));
}
