// 20260930 ZJH P8a（设计 docs/superpowers/specs/2026-09-30-quartz-p8-m6e-design.md 裁定 P8-a … P8-c）：趋势边缘。
// 两层：走势分析是纯函数（00公共/TrendAnalysis.h），直接喂数字验拟合 / 中位数、缺陷段、突变、接缝；
// 节点走真插件，用合成图验「缺口的位置找得准」（计划验收口径：突变位置误差 < 1 px）、圆边的缺口、倾斜不算缺陷、路径跟着基准走
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "JudgeMath.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include "TrendAnalysis.h"
#include <HalconCpp.h>
#include <QCoreApplication>
#include <QJsonObject>
#include <cmath>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace quartz::tools::trend;

namespace {
constexpr double kPi = 3.14159265358979323846;

std::unique_ptr<ITool> loadTrendEdge(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("TrendEdge"));
}
// 20260930 ZJH 跑一次：图放进结果表（图像源.image），节点名「走势」
struct Run {
    ResultTable table;
    RunContext rc;
    ToolContext ctx{rc};
    explicit Run(const HalconCpp::HImage& img) {
        table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
        rc.pTable = &table;
        ctx.strNode = QStringLiteral("走势");
    }
    QVariantList list(const char* szField) const { return table.scalar(QStringLiteral("走势.") + QLatin1String(szField)); }
    QVariant v(const char* szField) const { const QVariantList l = list(szField); return l.isEmpty() ? QVariant() : l.first(); }
};
// 20260930 ZJH 竖直边：列 < nEdgeCol 暗（0）、≥ nEdgeCol 亮（200）；给了缺口就把行 [r0, r1] 的列 [nEdgeCol, nEdgeCol + nDepth) 涂暗（边往右退 nDepth px）
HalconCpp::HImage edgeImage(int nEdgeCol, int nNotchR0 = -1, int nNotchR1 = -1, int nDepth = 0) {
    using namespace HalconCpp;
    HImage img;
    img.GenImageConst("byte", 400, 300);
    HRegion bright;
    bright.GenRectangle1(0.0, static_cast<double>(nEdgeCol), 299.0, 399.0);
    img = bright.PaintRegion(img, 200.0, "fill");
    if (nNotchR0 >= 0) {
        HRegion notch;
        notch.GenRectangle1(static_cast<double>(nNotchR0), static_cast<double>(nEdgeCol), static_cast<double>(nNotchR1), static_cast<double>(nEdgeCol + nDepth - 1));
        img = notch.PaintRegion(img, 0.0, "fill");
    }
    return img;
}
ParamSet lineParams(double dCol) {
    ParamSet ps;
    ps.set("pathKind", QStringLiteral("line"));
    ps.set("lineRow1", 20.0); ps.set("lineCol1", dCol);
    ps.set("lineRow2", 220.0); ps.set("lineCol2", dCol);
    ps.set("count", 201);            // 点距 1 px：第 i 个点在第 20 + i 行
    ps.set("measureLength1", 20.0);
    ps.set("measureLength2", 0.5);
    return ps;
}
}   // namespace

TEST_CASE("P8a 走势分析: 拟合档去掉整体倾斜只抓缺口，中位数档连倾斜一起报；缺口位置、点数、峰值都对") {
    const int n = 101;
    std::vector<double> vecT(n), vecPos(n);
    for (int i = 0; i < n; ++i) {
        vecT[static_cast<std::size_t>(i)] = 2.0 * i;                          // 点距 2 px
        vecPos[static_cast<std::size_t>(i)] = 3.0 + 0.05 * vecT[static_cast<std::size_t>(i)];   // 边整体斜：沿路径 200 px 走偏 10 px
    }
    for (int i = 40; i <= 45; ++i) vecPos[static_cast<std::size_t>(i)] += 4.0;   // 一处 6 个点的鼓包
    const TrendResult fit = analyzeTrend(vecPos, vecT, false, false, RefMode::Fit, 1.0, 2);
    CHECK(fit.nValid == n);
    REQUIRE(fit.vecDefects.size() == 1);
    CHECK(fit.vecDefects[0].nStart == 40);
    CHECK(fit.vecDefects[0].nEnd == 45);
    CHECK(fit.vecDefects[0].nPoints == 6);
    CHECK(fit.vecDefects[0].dPeak == doctest::Approx(4.0).epsilon(0.05));
    CHECK(fit.dMaxDev == doctest::Approx(4.0).epsilon(0.05));
    CHECK(fit.nMaxDevIndex >= 40);
    CHECK(fit.nMaxDevIndex <= 45);
    CHECK(std::abs(fit.vecDev[10]) < 0.05);   // 缺口外：倾斜被拟合吃掉，偏离几乎是 0
    CHECK(fit.dRange == doctest::Approx(3.0 + 0.05 * 200.0 - 3.0).epsilon(0.01));   // 位置极差照原样（含倾斜）
    // 中位数档：边应在固定位置——两头斜出去的部分也算偏离
    const TrendResult med = analyzeTrend(vecPos, vecT, false, false, RefMode::Median, 1.0, 2);
    CHECK(med.vecDefects.size() >= 2);
    CHECK(med.dMaxDev > 4.0);
}

TEST_CASE("P8a 走势分析: 圆弧拟合一阶谐波——圆心偏了不算缺陷；中位数档把偏心当偏离") {
    const int n = 360;
    std::vector<double> vecT(n), vecPos(n);
    for (int i = 0; i < n; ++i) {
        vecT[static_cast<std::size_t>(i)] = i * 2.0 * kPi / n;
        vecPos[static_cast<std::size_t>(i)] = 1.5 * std::cos(vecT[static_cast<std::size_t>(i)] - 0.7);   // 圆心偏 1.5 px：边位置按正弦起伏
    }
    const TrendResult fit = analyzeTrend(vecPos, vecT, true, true, RefMode::Fit, 0.5, 2);
    CHECK(fit.vecDefects.empty());
    CHECK(fit.dMaxDev < 0.01);
    const TrendResult med = analyzeTrend(vecPos, vecT, true, true, RefMode::Median, 0.5, 2);
    CHECK_FALSE(med.vecDefects.empty());
    CHECK(med.dMaxDev == doctest::Approx(1.5).epsilon(0.02));
}

TEST_CASE("P8a 走势分析: 没量到的点不打断缺陷段也不算进去；突变跨过没量到的点照算；整圈接缝两头连成一段；单点噪声按最短点数滤掉") {
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    // 缺陷段中间有一个没量到的点
    std::vector<double> vecT(60), vecPos(60, 0.0);
    for (int i = 0; i < 60; ++i) vecT[static_cast<std::size_t>(i)] = i;
    for (int i = 20; i <= 25; ++i) vecPos[static_cast<std::size_t>(i)] = 5.0;
    vecPos[22] = dNaN;
    TrendResult r = analyzeTrend(vecPos, vecT, false, false, RefMode::Median, 1.0, 2);
    CHECK(r.nValid == 59);
    REQUIRE(r.vecDefects.size() == 1);
    CHECK(r.vecDefects[0].nStart == 20);
    CHECK(r.vecDefects[0].nEnd == 25);
    CHECK(r.vecDefects[0].nPoints == 5);
    CHECK(std::isnan(r.vecDev[22]));
    // 突变：台阶 3 px 在第 30 点；把第 30 点抹掉，台阶落到第 31 点（跨过没量到的点照算）
    std::vector<double> vecStep(60, 0.0);
    for (int i = 30; i < 60; ++i) vecStep[static_cast<std::size_t>(i)] = 3.0;
    r = analyzeTrend(vecStep, vecT, false, false, RefMode::Median, 10.0, 2);
    CHECK(r.dMaxJump == doctest::Approx(3.0));
    CHECK(r.nJumpIndex == 30);
    vecStep[30] = dNaN;
    r = analyzeTrend(vecStep, vecT, false, false, RefMode::Median, 10.0, 2);
    CHECK(r.dMaxJump == doctest::Approx(3.0));
    CHECK(r.nJumpIndex == 31);
    // 整圈：末尾两个点与开头两个点连着偏——闭合时是一段（跨接缝），不闭合时是两段
    std::vector<double> vecRing(40, 0.0), vecAng(40);
    for (int i = 0; i < 40; ++i) vecAng[static_cast<std::size_t>(i)] = i * 2.0 * kPi / 40;
    for (int i : {38, 39, 0, 1}) vecRing[static_cast<std::size_t>(i)] = 4.0;
    r = analyzeTrend(vecRing, vecAng, true, true, RefMode::Median, 1.0, 2);
    REQUIRE(r.vecDefects.size() == 1);
    CHECK(r.vecDefects[0].nStart == 38);
    CHECK(r.vecDefects[0].nEnd == 1);
    CHECK(r.vecDefects[0].nPoints == 4);
    r = analyzeTrend(vecRing, vecAng, true, false, RefMode::Median, 1.0, 2);
    CHECK(r.vecDefects.size() == 2);
    // 整圈时最后一个点与第一个点也相邻：缓坡 0 → 0.39 的接缝处有一跳
    std::vector<double> vecRamp(40);
    for (int i = 0; i < 40; ++i) vecRamp[static_cast<std::size_t>(i)] = 0.01 * i;
    r = analyzeTrend(vecRamp, vecAng, true, true, RefMode::Median, 10.0, 2);
    CHECK(r.dMaxJump == doctest::Approx(0.39));
    CHECK(r.nJumpIndex == 0);
    r = analyzeTrend(vecRamp, vecAng, true, false, RefMode::Median, 10.0, 2);
    CHECK(r.dMaxJump == doctest::Approx(0.01));
    // 单点尖刺：最短点数 2 时不算缺陷，1 时算
    std::vector<double> vecSpike(60, 0.0);
    vecSpike[10] = 5.0;
    CHECK(analyzeTrend(vecSpike, vecT, false, false, RefMode::Median, 1.0, 2).vecDefects.empty());
    CHECK(analyzeTrend(vecSpike, vecT, false, false, RefMode::Median, 1.0, 1).vecDefects.size() == 1);
    // 一处也没量到：统计全 NaN、没有缺陷
    std::vector<double> vecNone(10, dNaN), vecT10(10, 0.0);
    r = analyzeTrend(vecNone, vecT10, false, false, RefMode::Fit, 1.0, 2);
    CHECK(r.nValid == 0);
    CHECK(std::isnan(r.dMaxDev));
    CHECK(r.vecDefects.empty());
}

TEST_CASE("P8a 趋势边缘: 插件加载、参数与输出字段自描述、改限键、跨键校验、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTrendEdge(registry);
    REQUIRE(pTool);
    CHECK(pTool->displayName() == QStringLiteral("趋势边缘"));
    CHECK(pTool->category() == QStringLiteral("检测"));
    const QVector<ParamSpec>& specs = pTool->paramSpecs();
    CHECK(quartz::ui::limitKeysFor(specs, QStringLiteral("deviation")).strMaxKey == QStringLiteral("deviationMax"));
    CHECK(quartz::ui::limitKeysFor(specs, QStringLiteral("jump")).strMaxKey == QStringLiteral("jumpMax"));
    CHECK(quartz::ui::limitKeysFor(specs, QStringLiteral("defectCount")).strMaxKey == QStringLiteral("defectCountMax"));
    CHECK(quartz::ui::limitKeysFor(specs, QStringLiteral("count")).strMinKey == QStringLiteral("countMin"));
    QString strErr;
    ParamSet bad = lineParams(200.0);
    bad.set("measureLength1", 15.0);
    bad.set("sigma", 10.0);   // > 0.5 × 搜索半长 15（σ 上限 10：填大了先被钳到 10）
    CHECK_FALSE(pTool->applyParams(bad, &strErr));
    CHECK(strErr.contains(QStringLiteral("sigma")));
    bad = lineParams(200.0);
    bad.set("lineRow2", 20.0);   // 两端点重合
    CHECK_FALSE(pTool->applyParams(bad, &strErr));
    CHECK(strErr.contains(QStringLiteral("重合")));
    ParamSet ps = lineParams(200.0);
    ps.set("reference", QStringLiteral("median"));
    ps.set("deviationTol", 1.5);
    ps.set("defectCountMax", 2);
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o;
    pTool->save(o);
    CHECK(o.value("reference").toString() == QStringLiteral("median"));
    CHECK(o.value("count").toInt() == 201);
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("TrendEdge"));
    REQUIRE(pOther);
    pOther->load(o);
    QJsonObject o2;
    pOther->save(o2);
    CHECK(o2 == o);
}

TEST_CASE("P8a 趋势边缘: 直边上的缺口——缺陷段落在缺口的行上、突变位置误差 < 1 px；没缺口合格") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTrendEdge(registry);
    REQUIRE(pTool);
    QString strErr;
    REQUIRE(pTool->applyParams(lineParams(200.0), &strErr));
    {
        Run r(edgeImage(200));   // 没缺口
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        CHECK(r.v("ok").toBool());
        CHECK(r.v("count").toInt() == 201);
        CHECK(r.v("defectCount").toInt() == 0);
        CHECK(r.v("deviation").toDouble() < 0.2);
    }
    // 行 100 … 109 的边往右退 4 px（第 80 … 89 点）
    Run r(edgeImage(200, 100, 109, 4));
    REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
    CHECK_FALSE(r.v("ok").toBool());
    REQUIRE(r.v("defectCount").toInt() == 1);
    const int nStart = r.list("defectStarts")[0].toInt(), nEnd = r.list("defectEnds")[0].toInt();
    CHECK(std::abs((20 + nStart) - 100) <= 1);   // 缺陷段的起止行与缺口差不到 1 px
    CHECK(std::abs((20 + nEnd) - 109) <= 1);
    CHECK(r.list("defectPeaks")[0].toDouble() == doctest::Approx(4.0).epsilon(0.1));
    CHECK(r.v("jump").toDouble() == doctest::Approx(4.0).epsilon(0.1));
    // 突变位置：最大突变落在缺口的上沿或下沿（行 100 或 110），误差 < 1 px
    const QVariantList lstRows = r.list("rows");
    const QVariantList lstPos = r.list("positions");
    int nJumpAt = -1;
    double dBest = -1.0;
    for (int i = 1; i < lstPos.size(); ++i) {
        const double d = std::abs(lstPos[i].toDouble() - lstPos[i - 1].toDouble());
        if (d > dBest) { dBest = d; nJumpAt = i; }
    }
    REQUIRE(nJumpAt > 0);
    const double dJumpRow = lstRows[nJumpAt].toDouble();
    CHECK((std::abs(dJumpRow - 100.0) < 1.0 || std::abs(dJumpRow - 110.0) < 1.0));
    const QVector<CheckItem> items = checkItemsFromList(r.list("items"));
    REQUIRE(items.size() == 4);
    CHECK(items[2].strName == QStringLiteral("缺陷段数"));
    CHECK_FALSE(items[2].bOk);
    bool bNg = false;
    for (const OverlayItem& it : overlaysFromList(r.list("overlay"))) bNg = bNg || (it.kind == OverlayKind::Polyline && it.color == OverlayColor::Ng);
    CHECK(bNg);   // 缺陷段画成 NG 色
    // 偏离列表：缺口处约 +4，缺口外约 0
    const QVariantList lstDev = r.list("deviations");
    REQUIRE(lstDev.size() == 201);
    CHECK(lstDev[85].toDouble() == doctest::Approx(4.0).epsilon(0.1));
    CHECK(std::abs(lstDev[20].toDouble()) < 0.2);
    // 判定四条各自起作用（缺陷段数放宽到 2，只看另外三条）
    const auto okWith = [&](const char* szKey, const QVariant& v) {
        ParamSet p = lineParams(200.0);
        p.set("defectCountMax", 2);
        p.set(szKey, v);
        REQUIRE(pTool->applyParams(p, &strErr));
        Run rr(edgeImage(200, 100, 109, 4));
        REQUIRE(pTool->run(rr.ctx) == ToolStatus::Ok);
        return rr.v("ok").toBool();
    };
    CHECK_FALSE(okWith("deviationMax", 3.0));   // 最大偏离约 4
    CHECK(okWith("deviationMax", 5.0));
    CHECK_FALSE(okWith("jumpMax", 3.0));        // 最大突变约 4
    CHECK(okWith("jumpMax", 5.0));
    CHECK(okWith("countMin", 201));              // 201 个点都量到
    CHECK_FALSE(okWith("countMin", 202));
    // 路径一头探出画面：探出去的点跳过（不报故障），其余照量
    {
        ParamSet p = lineParams(200.0);
        p.set("lineRow1", -30.0);   // 第 0 … 29 点在图外
        p.set("count", 251);
        REQUIRE(pTool->applyParams(p, &strErr));
        Run rr(edgeImage(200));
        REQUIRE(pTool->run(rr.ctx) == ToolStatus::Ok);
        CHECK(rr.v("count").toInt() == 221);
        CHECK(std::isnan(rr.list("positions")[0].toDouble()));
    }
    // 允许两段缺陷：合格
    ParamSet ps = lineParams(200.0);
    ps.set("defectCountMax", 2);
    REQUIRE(pTool->applyParams(ps, &strErr));
    Run r2(edgeImage(200, 100, 109, 4));
    REQUIRE(pTool->run(r2.ctx) == ToolStatus::Ok);
    CHECK(r2.v("ok").toBool());
}

TEST_CASE("P8a 趋势边缘: 圆边的缺口按角度落对位置；倾斜的直边拟合档不报、中位数档报；路径跟着基准走") {
    using namespace HalconCpp;
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTrendEdge(registry);
    REQUIRE(pTool);
    QString strErr;
    // 亮圆盘半径 80，圆心 (200, 200)；顶上（90°）咬掉一块：行 118 … 126、列 195 … 205 涂暗
    HImage disk;
    disk.GenImageConst("byte", 400, 400);
    HRegion circle;
    circle.GenCircle(200.0, 203.0, 80.0);   // 圆盘比路径圆心（200, 200）偏 3 px：边位置按正弦起伏 ±3
    disk = circle.PaintRegion(disk, 200.0, "fill");
    HRegion bite;
    bite.GenRectangle1(118.0, 195.0, 126.0, 205.0);
    disk = bite.PaintRegion(disk, 0.0, "fill");
    ParamSet ps;
    ps.set("pathKind", QStringLiteral("arc"));
    ps.set("arcRow", 200.0); ps.set("arcCol", 200.0); ps.set("arcRadius", 80.0);
    ps.set("arcAngleStart", 0.0); ps.set("arcAngleEnd", 360.0);
    ps.set("count", 360);              // 1° 一个点
    ps.set("measureLength1", 15.0);
    ps.set("measureLength2", 0.5);
    ps.set("transition", QStringLiteral("negative"));   // 从圆内往外：亮→暗
    REQUIRE(pTool->applyParams(ps, &strErr));
    {
        Run r(disk);
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        CHECK(r.v("count").toInt() == 360);
        REQUIRE(r.v("defectCount").toInt() == 1);
        const int nStart = r.list("defectStarts")[0].toInt(), nEnd = r.list("defectEnds")[0].toInt();
        CHECK(nStart >= 84);   // 缺口约在 90° ± 4°
        CHECK(nStart <= 88);
        CHECK(nEnd >= 92);
        CHECK(nEnd <= 96);
        CHECK(r.list("defectPeaks")[0].toDouble() < -4.0);   // 边往圆心退：往量测方向（向外）的反方向
        CHECK(r.v("range").toDouble() > 5.0);                 // 偏心确实让位置起伏了
    }
    // 中位数档：偏心的起伏也算偏离，缺陷不止一段
    {
        ParamSet p = ps;
        p.set("reference", QStringLiteral("median"));
        REQUIRE(pTool->applyParams(p, &strErr));
        Run r(disk);
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        CHECK(r.v("defectCount").toInt() >= 2);
    }
    // 缺口正好跨过 0°（圆盘右侧）：整圈首尾相接，算一段（起点下标比终点大）
    {
        HImage disk0;
        disk0.GenImageConst("byte", 400, 400);
        disk0 = circle.PaintRegion(disk0, 200.0, "fill");
        HRegion bite0;
        bite0.GenRectangle1(195.0, 277.0, 205.0, 285.0);
        disk0 = bite0.PaintRegion(disk0, 0.0, "fill");
        REQUIRE(pTool->applyParams(ps, &strErr));
        Run r(disk0);
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        REQUIRE(r.v("defectCount").toInt() == 1);
        CHECK(r.list("defectStarts")[0].toInt() >= 350);
        CHECK(r.list("defectEnds")[0].toInt() <= 10);
    }
    // 倾斜直边：列 = 188 + 0.1 × 行（沿路径 200 行走偏 20 px）
    HImage tilted;
    tilted.GenImageConst("byte", 400, 300);
    HRegion right;
    right.GenRegionPolygonFilled(HTuple(0.0).Append(299.0).Append(299.0).Append(0.0), HTuple(188.0).Append(217.9).Append(399.0).Append(399.0));
    tilted = right.PaintRegion(tilted, 200.0, "fill");
    REQUIRE(pTool->applyParams(lineParams(200.0), &strErr));
    {
        Run r(tilted);
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        CHECK(r.v("range").toDouble() > 15.0);        // 位置确实跨了 20 px
        CHECK(r.v("defectCount").toInt() == 0);       // 拟合档：整体倾斜不算缺陷
        CHECK(r.v("ok").toBool());
    }
    ParamSet psMed = lineParams(200.0);
    psMed.set("reference", QStringLiteral("median"));
    REQUIRE(pTool->applyParams(psMed, &strErr));
    {
        Run r(tilted);
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        CHECK(r.v("defectCount").toInt() >= 1);       // 中位数档：斜出去的两头都算偏离
        CHECK_FALSE(r.v("ok").toBool());
    }
    // 路径跟着基准走：基准平移 (0, 30) → 路径挪到第 230 列，搜索 ±20 罩不到第 200 列的边
    REQUIRE(pTool->applyParams(lineParams(200.0), &strErr));
    Run r(edgeImage(200));
    r.ctx.hoBase = r.ctx.hoBase.HomMat2dTranslate(HTuple(0.0), HTuple(30.0));
    REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
    CHECK(r.v("count").toInt() == 0);
    CHECK_FALSE(r.v("ok").toBool());
    CHECK(r.ctx.strError.contains(QStringLiteral("没找到边")));
}
