// 20261012 ZJH Q8-T5 机台示意视图的纯函数（AsmMachineRows）：视口变换（适配 / 缩放 / 平移 / 互逆）、图例、摘要、悬停、刻度尺。
// 用例名一律 ASCII 前缀（Windows 上 -tc=中文 一例不跑；过滤用 -sf=*TestAsmMachineRows*）
#include <doctest/doctest.h>
#include "AsmMachineRows.h"   // 被测

#include <cmath>

using namespace quartz::ui;
namespace qal = quartz::align;
namespace qa = quartz::assembly;

namespace {

// 20261012 ZJH 两点距离（像素）
double distPx(const QPointF& a, const QPointF& b) { return std::hypot(a.x() - b.x(), a.y() - b.y()); }

}   // namespace

TEST_CASE("Q8-T5 rows fit: box scaled uniformly into the area with 8 percent margins and centered; tight side wins") {
    const AsmMachineViewport vp = asmMachineFit(qal::Vec2{0.0, 0.0}, qal::Vec2{100.0, 50.0}, QRectF(0.0, 0.0, 400.0, 300.0));
    CHECK(std::fabs(vp.dScale - 3.36) < 1e-12);   // 20261012 ZJH min(400 × 0.84 / 100, 300 × 0.84 / 50) = min(3.36, 5.04)
    CHECK(distPx(asmMachineToScreen(vp, qal::Vec2{50.0, 25.0}), QPointF(200.0, 150.0)) < 1e-9);   // 20261012 ZJH 框心落在画区中心
    CHECK(std::fabs(asmMachineToScreen(vp, qal::Vec2{0.0, 0.0}).x() - 32.0) < 1e-9);              // 20261012 ZJH 左边留 8%（400 × 0.08）
    const AsmMachineViewport vpTall = asmMachineFit(qal::Vec2{0.0, 0.0}, qal::Vec2{10.0, 200.0}, QRectF(0.0, 0.0, 400.0, 300.0));
    CHECK(std::fabs(vpTall.dScale - 252.0 / 200.0) < 1e-12);   // 20261012 ZJH 高的那边紧
    const AsmMachineViewport vpShift = asmMachineFit(qal::Vec2{0.0, 0.0}, qal::Vec2{100.0, 50.0}, QRectF(150.0, 20.0, 400.0, 300.0));   // 20261012 ZJH 图例让出左边
    CHECK(std::fabs(vpShift.dScale - 3.36) < 1e-12);
    CHECK(distPx(asmMachineToScreen(vpShift, qal::Vec2{50.0, 25.0}), QPointF(350.0, 170.0)) < 1e-9);   // 20261012 ZJH 框心落在画区中心
}

TEST_CASE("Q8-T5 rows fit: a box narrower than the minimum span grows about its center; degenerate area gives finite numbers; empty scene looks at the origin") {
    const AsmMachineViewport vp = asmMachineFit(qal::Vec2{10.0, 10.0}, qal::Vec2{10.0, 10.0}, QRectF(0.0, 0.0, 400.0, 300.0));
    CHECK(std::fabs(vp.dScale - 252.0 / kAsmMachineMinSpanMm) < 1e-12);   // 20261012 ZJH 扩到 20 mm：min(336 / 20, 252 / 20)
    CHECK(distPx(asmMachineToScreen(vp, qal::Vec2{10.0, 10.0}), QPointF(200.0, 150.0)) < 1e-9);
    const AsmMachineViewport vpZero = asmMachineFit(qal::Vec2{0.0, 0.0}, qal::Vec2{1.0, 1.0}, QRectF(0.0, 0.0, 0.0, -5.0));
    CHECK(std::isfinite(vpZero.dScale));
    CHECK(vpZero.dScale > 0.0);
    const AsmMachineViewport vpEmpty = asmMachineFitScene(qa::AsmMachineScene(), QRectF(0.0, 0.0, 400.0, 300.0));   // 20261012 ZJH 什么都没有：原点 ±50 mm
    CHECK(std::fabs(vpEmpty.dScale - 252.0 / 100.0) < 1e-12);
    CHECK(distPx(asmMachineToScreen(vpEmpty, qal::Vec2{0.0, 0.0}), QPointF(200.0, 150.0)) < 1e-9);
    qa::AsmMachineScene s;   // 20261012 ZJH 有东西：按包围盒（含原点）
    qa::AsmMachineMark m;
    m.vPos = qal::Vec2{100.0, 50.0};
    s.vecMarks.push_back(m);
    const AsmMachineViewport vpScene = asmMachineFitScene(s, QRectF(0.0, 0.0, 400.0, 300.0));
    CHECK(std::fabs(vpScene.dScale - 3.36) < 1e-12);
}

TEST_CASE("Q8-T5 rows zoom: the machine point under the anchor stays put; scale clamped to the limits with the anchor still fixed; bad factor ignored") {
    const AsmMachineViewport vp = asmMachineFit(qal::Vec2{0.0, 0.0}, qal::Vec2{100.0, 50.0}, QRectF(0.0, 0.0, 400.0, 300.0));
    const QPointF ptAnchor(123.0, 77.0);
    const qal::Vec2 vUnder = asmMachineFromScreen(vp, ptAnchor);
    const AsmMachineViewport vp2 = asmMachineZoom(vp, ptAnchor, 1.25, vp.dScale / 20.0, vp.dScale * 200.0);
    CHECK(std::fabs(vp2.dScale - vp.dScale * 1.25) < 1e-12);
    CHECK(distPx(asmMachineToScreen(vp2, vUnder), ptAnchor) < 1e-9);
    const AsmMachineViewport vpMax = asmMachineZoom(vp, ptAnchor, 1e6, vp.dScale / 20.0, vp.dScale * 200.0);   // 20261012 ZJH 夹到上限
    CHECK(std::fabs(vpMax.dScale - vp.dScale * 200.0) < 1e-9);
    CHECK(distPx(asmMachineToScreen(vpMax, vUnder), ptAnchor) < 1e-6);
    const AsmMachineViewport vpMin = asmMachineZoom(vp, ptAnchor, 1e-6, vp.dScale / 20.0, vp.dScale * 200.0);  // 20261012 ZJH 夹到下限
    CHECK(std::fabs(vpMin.dScale - vp.dScale / 20.0) < 1e-12);
    const AsmMachineViewport vpBad = asmMachineZoom(vp, ptAnchor, -2.0, vp.dScale / 20.0, vp.dScale * 200.0);
    CHECK(vpBad.dScale == vp.dScale);
    CHECK(vpBad.dOffX == vp.dOffX);
}

TEST_CASE("Q8-T5 rows pan and inverse: pan shifts by the screen delta; to-screen and from-screen are inverse") {
    AsmMachineViewport vp;
    vp.dScale = 2.5;
    vp.dOffX = 10.0;
    vp.dOffY = -4.0;
    const qal::Vec2 v{12.25, -7.5};
    const QPointF pt = asmMachineToScreen(vp, v);
    CHECK(distPx(pt, QPointF(12.25 * 2.5 + 10.0, -7.5 * 2.5 - 4.0)) < 1e-12);   // 20261012 ZJH Y 同向，不翻转
    const qal::Vec2 vBack = asmMachineFromScreen(vp, pt);
    CHECK(std::hypot(vBack.dX - v.dX, vBack.dY - v.dY) < 1e-12);
    const AsmMachineViewport vpPan = asmMachinePan(vp, QPointF(30.0, -12.0));
    CHECK(distPx(asmMachineToScreen(vpPan, v), pt + QPointF(30.0, -12.0)) < 1e-12);
    CHECK(vpPan.dScale == vp.dScale);
}

TEST_CASE("Q8-T5 rows legend and summary: only the kinds present are listed (rotation center always); counts in the summary") {
    qa::AsmMachineScene s;
    QVector<AsmMachineLegendRow> rows = asmMachineLegend(s);
    REQUIRE(rows.size() == 1);   // 20261012 ZJH 空示意：只有旋转中心
    CHECK(rows[0].eItem == AsmMachineItem::RotCenter);
    CHECK(asmMachineSummary(s) == QStringLiteral("视野 0 · Mark 0 · 基线 0"));
    qa::AsmMachineFov fObj;
    fObj.eRole = qa::AsmRole::Object;
    qa::AsmMachineFov fTar;
    fTar.eRole = qa::AsmRole::Target;
    s.vecFov = {fObj, fObj, fTar};
    qa::AsmMachineMark mT;
    mT.eRole = qa::AsmRole::Target;
    qa::AsmMachineMark mO;
    mO.eRole = qa::AsmRole::Object;
    s.vecMarks = {mT, mT, mO};
    s.vecBaselines.push_back(qa::AsmMachineBaseline());
    s.vecAxes.push_back(qa::AsmMachineAxis());
    s.eStage = qal::StageKind::Uvw;
    s.bRobot = true;
    s.vecOutline = {QVector<qal::Vec2>{qal::Vec2{}, qal::Vec2{1.0, 0.0}}};
    s.bHasRotNow = true;
    rows = asmMachineLegend(s);
    QVector<AsmMachineItem> vecItems;
    for (const AsmMachineLegendRow& r : rows) vecItems << r.eItem;
    CHECK(vecItems == QVector<AsmMachineItem>{AsmMachineItem::Fov, AsmMachineItem::FovTarget, AsmMachineItem::TargetMark, AsmMachineItem::ObjectMark,
                                               AsmMachineItem::Baseline, AsmMachineItem::RotCenter, AsmMachineItem::StageAxis, AsmMachineItem::Robot,
                                               AsmMachineItem::Outline});
    CHECK(rows[5].strText.contains(QStringLiteral("最近拍照")));
    CHECK(rows[6].strText.contains(QStringLiteral("UVW")));
    CHECK(asmMachineSummary(s) == QStringLiteral("视野 3 · Mark 3 · 基线 1 · 外形 1 条 · 机械手范围"));
}

TEST_CASE("Q8-T5 rows hover and scale bar: hover shows machine mm with 3 decimals; scale bar picks the nearest 1 / 2 / 5 x 10^n; bad input gives 0") {
    CHECK(asmMachineHoverText(qal::Vec2{12.3456, -3.21}) == QStringLiteral("X 12.346  Y -3.210 mm"));
    CHECK(asmMachineScaleBarMm(3.36, 100.0) == 20.0);    // 20261012 ZJH 29.8 mm → 20
    CHECK(asmMachineScaleBarMm(1.0, 100.0) == 100.0);    // 20261012 ZJH 正好
    CHECK(asmMachineScaleBarMm(1.0, 400.0) == 500.0);    // 20261012 ZJH 400 → 500（比 200 近）
    CHECK(std::fabs(asmMachineScaleBarMm(500.0, 100.0) - 0.2) < 1e-15);   // 20261012 ZJH 0.2 mm
    CHECK(asmMachineScaleBarMm(0.0, 100.0) == 0.0);
    CHECK(asmMachineScaleBarMm(3.0, -1.0) == 0.0);
    CHECK(asmMachineScaleBarText(20.0) == QStringLiteral("20 mm"));
    CHECK(asmMachineScaleBarText(0.5) == QStringLiteral("0.5 mm"));
    CHECK(asmMachineScaleBarText(2000.0) == QStringLiteral("2000 mm"));
}
