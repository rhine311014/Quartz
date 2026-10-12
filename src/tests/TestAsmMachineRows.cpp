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
    // 20261012 ZJH Q9a 评审 B-M4：UVW 平台上的机械手圆环是机台设置里旁边那台的示意，不叫「工作范围」（那是下发会被拦的范围）
    CHECK(rows[7].strText == QStringLiteral("旁边的机械手（示意）"));
    CHECK(asmMachineSummary(s) == QStringLiteral("视野 3 · Mark 3 · 基线 1 · 外形 1 条 · 旁边的机械手"));
    s.eStage = qal::StageKind::Robot;   // 20261012 ZJH 机械手平台：圆环就是平台的工作范围
    rows = asmMachineLegend(s);
    CHECK(rows[7].strText == QStringLiteral("机械手工作范围"));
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

// 20261012 ZJH Q8 评审 B 次要 4：补上能让变异活下来的几处——X 向最小跨度（高窄画区里的窄框，X 扩完是紧的那边）、
// 图例只列有的那一类（只有对象 Mark / 只有目标那份视野）、旋转中心两句、三种运控平台的字、刻度尺跨到上一个数量级
TEST_CASE("Q8R-B rows fit: a box narrower than the minimum span in X is widened even when Y is also narrow (tall area)") {
    // 20261012 ZJH 框 0 × 10 mm、画区 100 × 400：两边都扩到 20 mm，X 紧——min(84 / 20, 336 / 20) = 4.2
    const AsmMachineViewport vp = asmMachineFit(qal::Vec2{5.0, 0.0}, qal::Vec2{5.0, 10.0}, QRectF(0.0, 0.0, 100.0, 400.0));
    CHECK(std::fabs(vp.dScale - 4.2) < 1e-12);
    CHECK(distPx(asmMachineToScreen(vp, qal::Vec2{5.0, 5.0}), QPointF(50.0, 200.0)) < 1e-9);   // 20261012 ZJH 框心落在画区中心
}

TEST_CASE("Q8R-B rows legend: only the kinds present are listed (object marks only, target field of view only); rotation center text says whether a last-shot center is drawn; each stage kind has its own text") {
    qa::AsmMachineScene s;
    qa::AsmMachineMark mO;
    mO.eRole = qa::AsmRole::Object;
    s.vecMarks = {mO};
    qa::AsmMachineFov fTar;
    fTar.eRole = qa::AsmRole::Target;
    s.vecFov = {fTar};
    QVector<AsmMachineItem> vecItems;   // 20261012 ZJH 图例里的类
    for (const AsmMachineLegendRow& r : asmMachineLegend(s)) vecItems << r.eItem;
    CHECK(vecItems == QVector<AsmMachineItem>{AsmMachineItem::FovTarget, AsmMachineItem::ObjectMark, AsmMachineItem::RotCenter});
    CHECK(asmMachineLegend(s).last().strText == QStringLiteral("旋转中心（零位）"));   // 20261012 ZJH 没有最近拍照的旋转中心
    s.bHasRotNow = true;
    CHECK(asmMachineLegend(s).last().strText == QStringLiteral("旋转中心（零位 / 最近拍照时）"));
    s.bHasRotNow = false;
    s.vecAxes.push_back(qa::AsmMachineAxis());
    // 20261012 ZJH 三种运控平台各是各的字
    s.eStage = qal::StageKind::Xyd;
    CHECK(asmMachineLegend(s).last().strText == QStringLiteral("运控平台 XYθ（零位）"));
    s.eStage = qal::StageKind::Dxy;
    CHECK(asmMachineLegend(s).last().strText == QStringLiteral("运控平台 θXY（零位）"));
    s.eStage = qal::StageKind::Uvw;
    CHECK(asmMachineLegend(s).last().strText == QStringLiteral("运控平台 UVW（连接点，零位）"));
}

TEST_CASE("Q8R-B rows scale bar: the pick may come from the next order of magnitude (9.9 mm -> 10 mm)") {
    CHECK(asmMachineScaleBarMm(1.0, 9.9) == 10.0);    // 20261012 ZJH 9.9 → 10（上一个数量级的 1 × 10¹，比 5 近）
    CHECK(asmMachineScaleBarMm(10.0, 9.9) == 1.0);    // 20261012 ZJH 0.99 mm → 1
}

// 20261012 ZJH Q8 评审 B 次要 9：取消跟随的预填值 = 目标 Mark 质心（对象不算）按 3 位小数取整；没有目标 Mark 时是原点
//（界面场景里两个目标 Mark 的 X 恰好对称、质心 X 是 0，取不取整看不出来——在这里用多位小数的质心直接核）
TEST_CASE("Q8R-B rows unfollow anchor: target centroid rounded to the 3 shown decimals; origin without target marks") {
    qa::AsmMachineScene s;
    qa::AsmMachineMark mT1;
    mT1.eRole = qa::AsmRole::Target;
    mT1.vPos = qal::Vec2{1.23456, 2.34567};
    qa::AsmMachineMark mT2 = mT1;
    mT2.vPos = qal::Vec2{3.0, 4.0};
    qa::AsmMachineMark mO;
    mO.eRole = qa::AsmRole::Object;
    mO.vPos = qal::Vec2{100.0, 100.0};
    s.vecMarks = {mT1, mT2, mO};
    const qal::Vec2 v = asmMachineUnfollowAnchor(s);   // 20261012 ZJH 质心 (2.11728, 3.172835) → (2.117, 3.173)
    CHECK(v.dX == 2.117);
    CHECK(v.dY == 3.173);
    s.vecMarks = {mO};   // 20261012 ZJH 只有对象 Mark：原点
    const qal::Vec2 vNone = asmMachineUnfollowAnchor(s);
    CHECK(vNone.dX == 0.0);
    CHECK(vNone.dY == 0.0);
}

// 20261012 ZJH Q9a-T1 图例：机械手平台那一行
TEST_CASE("Q9a-T1 rows legend: a robot stage has its own stage text naming X / Y / Rz") {
    qa::AsmMachineScene s;
    s.vecAxes.push_back(qa::AsmMachineAxis());
    s.eStage = qal::StageKind::Robot;
    CHECK(asmMachineLegend(s).last().strText == QStringLiteral("运控平台 机械手 X / Y / Rz（零位）"));
}
