// 20261011 ZJH Q2a 计算链五步（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §3）的规格用例。
//
// 压舱的几条：
//   ① 五步组合与 Q1 的 computeAssembly 逐位相同（N = 1 / 2 / 4 / 6，目标与对象在不同轴位拍）——拆节点不改结果；
//   ② 像素→世界：对象按自己的拍照轴位换平台，目标再做目标轴修正（目标不随平台）；a0 = 对象拍照轴位（最后一个点的）；
//   ③ 判定：超限判 C（computeAlignOutputs 的显示版平台偏差），精度判 P 与 C 的绝对值；
//   ④ 点名的失败与 computeAssembly 同错误码、同样点名位置。
// 「与 AlignEngine FACO 逐位相同」在 TestAsmVsAlignEngine 里用真引擎经主干比（T3 起）。
#include <doctest/doctest.h>
#include "AsmPipeline.h"     // 被测
#include "AsmTestSupport.h"  // 虚拟场景
#include "AlignOutput.h"     // align::computeAlignOutputs、isAxisMoveOverRun（直接调对位库作对照）
#include "AlignPixelToPlatform.h"
#include <QString>
#include <cmath>    // std::fabs
#include <string>

using namespace quartz::assembly;
using quartz::align::Axis3;
using quartz::test::AsmVirtualScene;

namespace {

// 20261011 ZJH 按场景造计算输入：目标在 axisTar 拍、对象在 axisObj 拍（同 TestAsmCompute 的造法）
AsmComputeIn inputOf(AsmVirtualScene& sc, int nPoints, const Axis3& axisTar, const Axis3& axisObj) {
    AsmComputeIn in;
    in.limit.dMaxX = in.limit.dMaxY = in.limit.dMaxD = 50.0;     // 20261011 ZJH 超限放宽（超限单独测）
    in.limit.dMinX = in.limit.dMinY = in.limit.dMinD = -50.0;
    for (int p = 1; p <= nPoints; ++p) {
        for (bool bTarget : {true, false}) {
            AsmPointIn pt;                                          // 20261011 ZJH 一个点的一侧
            pt.nPoint = p;
            pt.bValid = true;
            pt.axis = bTarget ? axisTar : axisObj;
            double dX = 0, dY = 0, dDeg = 0;
            sc.markPixel(p, p, bTarget, pt.axis, &dX, &dY, &dDeg);
            pt.img.vPos = quartz::align::Vec2{dX, dY};
            pt.img.dAngle = dDeg;
            pt.calib = sc.trueCalib(p, Axis3{});                    // 20261011 ZJH 在轴位 0 标的
            pt.strPosition = (bTarget ? QStringLiteral("目标%1") : QStringLiteral("对象%1")).arg(p);
            (bTarget ? in.vecTargets : in.vecObjects).push_back(pt);
        }
    }
    return in;
}

// 20261011 ZJH 五步组合跑一遍（不带补偿），得四个输出量与超限
AsmErr runSteps(const AsmComputeIn& in, AsmComputeOut* pOut, QString* pWhy) {
    AsmWorldPoints w;
    AsmErr e = asmPixelToWorld(in, &w, pWhy);
    if (e != AsmErr::None) return e;
    AsmCompSettings cs;
    cs.cur = in.offset;
    AsmCompensated c;
    e = asmCompensate(w, cs, &c, pWhy);
    if (e != AsmErr::None) return e;
    AsmSolved s;
    e = asmSolve(w, c, AsmSolveSettings{}, &s, pWhy);
    if (e != AsmErr::None) return e;
    AsmJudgeSettings js;
    js.limit = in.limit;
    AsmJudged j;
    e = asmJudge(w, s, js, &j, pWhy);
    if (e != AsmErr::None) return e;
    quartz::align::AlignOutputs o;
    e = asmMotionOut(w, s, &o, pWhy);
    if (e != AsmErr::None) return e;
    pOut->out = o;
    pOut->bOverrun = j.bOverrun;
    pOut->nBranch = s.nBranch;
    pOut->nPoints = s.nPoints;
    return AsmErr::None;
}

// 20261011 ZJH 两个位姿逐位相同
void checkPoseEq(const quartz::align::Pose& a, const quartz::align::Pose& b) {
    CHECK(a.dX == b.dX);
    CHECK(a.dY == b.dY);
    CHECK(a.dDeg == b.dDeg);
}

}   // namespace

TEST_CASE("Q2a-T1 五步组合与 computeAssembly 逐位相同：N = 1 / 2 / 4 / 6，目标与对象在不同轴位拍") {
    for (int n : {1, 2, 4, 6}) {
        INFO("N = ", n);
        AsmVirtualScene sc;
        sc.setupPoints(n, 0.3, -0.2, 0.8);
        const AsmComputeIn in = inputOf(sc, n, Axis3{1.0, -0.5, 0.0}, Axis3{0.2, 0.1, 0.3});
        AsmComputeOut ref;   // 20261011 ZJH Q1 的整块实现
        QString strWhy;
        REQUIRE_MESSAGE(computeAssembly(in, &ref, &strWhy) == AsmErr::None, strWhy.toStdString());
        AsmComputeOut got;   // 20261011 ZJH 五步组合
        REQUIRE_MESSAGE(runSteps(in, &got, &strWhy) == AsmErr::None, strWhy.toStdString());
        checkPoseEq(got.out.poseProduct, ref.out.poseProduct);
        checkPoseEq(got.out.posePlatformDisplay, ref.out.posePlatformDisplay);
        checkPoseEq(got.out.posePlatformMotion, ref.out.posePlatformMotion);
        CHECK(got.out.axisAbsolute.dX == ref.out.axisAbsolute.dX);
        CHECK(got.out.axisAbsolute.dY == ref.out.axisAbsolute.dY);
        CHECK(got.out.axisAbsolute.dD == ref.out.axisAbsolute.dD);
        CHECK(got.bOverrun == ref.bOverrun);
        CHECK(got.nBranch == ref.nBranch);
        CHECK(got.nPoints == ref.nPoints);
    }
    // 20261011 ZJH 带补偿偏置（N = 2 / 4：BV 补偿口径）
    for (int n : {2, 4}) {
        INFO("带补偿 N = ", n);
        AsmVirtualScene sc;
        sc.setupPoints(n, -0.1, 0.2, -0.5);
        AsmComputeIn in = inputOf(sc, n, Axis3{}, Axis3{0.3, -0.2, 0.1});
        in.offset = quartz::align::OffsetEntry{0.02, -0.03, 0.1};
        AsmComputeOut ref, got;
        QString strWhy;
        REQUIRE_MESSAGE(computeAssembly(in, &ref, &strWhy) == AsmErr::None, strWhy.toStdString());
        REQUIRE_MESSAGE(runSteps(in, &got, &strWhy) == AsmErr::None, strWhy.toStdString());
        checkPoseEq(got.out.poseProduct, ref.out.poseProduct);
        CHECK(got.out.axisAbsolute.dX == ref.out.axisAbsolute.dX);
        CHECK(got.out.axisAbsolute.dY == ref.out.axisAbsolute.dY);
        CHECK(got.out.axisAbsolute.dD == ref.out.axisAbsolute.dD);
    }
}

TEST_CASE("Q2a-T1 像素→世界：对象按自己的拍照轴位换平台，目标做目标轴修正；a0 = 对象拍照轴位") {
    AsmVirtualScene sc;
    sc.setupPoints(2, -0.15, 0.25, -0.4);
    const Axis3 axisTar{1.0, -0.5, 0.0};
    const Axis3 axisObj{0.2, 0.1, 0.3};
    const AsmComputeIn in = inputOf(sc, 2, axisTar, axisObj);
    AsmWorldPoints w;
    QString strWhy;
    REQUIRE_MESSAGE(asmPixelToWorld(in, &w, &strWhy) == AsmErr::None, strWhy.toStdString());
    REQUIRE(w.vecObj.size() == 2);
    REQUIRE(w.vecTar.size() == 2);
    CHECK(w.vecPoints == QVector<int>{1, 2});
    // 20261011 ZJH 对象：直接调对位库对照
    for (int i = 0; i < 2; ++i) {
        quartz::align::CoordPos po;
        REQUIRE(quartz::align::imageToPlatform(in.vecObjects[i].calib, in.plat, quartz::align::CalibMarkPatternMode::Traditional,
                                               in.vecObjects[i].img, in.vecObjects[i].axis, &po) == quartz::align::AlignStatus::Ok);
        CHECK(w.vecObj[static_cast<std::size_t>(i)].vPos.dX == po.vPos.dX);
        CHECK(w.vecObj[static_cast<std::size_t>(i)].vPos.dY == po.vPos.dY);
        CHECK(w.vecObj[static_cast<std::size_t>(i)].dAngle == po.dAngle);
    }
    // 20261011 ZJH a0：对象拍照轴位
    CHECK(w.a0.dX == axisObj.dX);
    CHECK(w.a0.dY == axisObj.dY);
    CHECK(w.a0.dD == axisObj.dD);
    // 20261011 ZJH 目标修正过：与「不修正」的结果不同（平台在拍目标与拍对象之间动过）
    quartz::align::CoordPos ptRaw;
    REQUIRE(quartz::align::imageToPlatform(in.vecTargets[0].calib, in.plat, quartz::align::CalibMarkPatternMode::Traditional,
                                           in.vecTargets[0].img, in.vecTargets[0].axis, &ptRaw) == quartz::align::AlignStatus::Ok);
    CHECK((w.vecTar[0].vPos.dX != ptRaw.vPos.dX || w.vecTar[0].vPos.dY != ptRaw.vPos.dY));
}

TEST_CASE("Q2a-T1 判定：超限判 C（有符号、严格不等）；对齐时精度内") {
    AsmVirtualScene sc;
    sc.setupPoints(2, 0.3, -0.2, 0.8);
    AsmComputeIn in = inputOf(sc, 2, Axis3{}, Axis3{});
    AsmWorldPoints w;
    AsmCompensated c;
    AsmSolved s;
    QString strWhy;
    REQUIRE(asmPixelToWorld(in, &w, &strWhy) == AsmErr::None);
    AsmCompSettings cs;
    REQUIRE(asmCompensate(w, cs, &c, &strWhy) == AsmErr::None);
    REQUIRE(asmSolve(w, c, AsmSolveSettings{}, &s, &strWhy) == AsmErr::None);
    // 20261011 ZJH ① 超限：上限设得比 C 小
    AsmJudgeSettings js;
    js.limit.dMaxX = js.limit.dMaxY = js.limit.dMaxD = 50.0;
    js.limit.dMinX = js.limit.dMinY = js.limit.dMinD = -50.0;
    AsmJudged j;
    REQUIRE(asmJudge(w, s, js, &j, &strWhy) == AsmErr::None);
    CHECK_FALSE(j.bOverrun);
    CHECK_FALSE(j.bPrecOk);   // 20261011 ZJH 放偏 0.3 mm：不在精度内
    quartz::align::OutputContext ctx;
    ctx.plat = w.plat;
    ctx.axisBase = w.a0;
    quartz::align::AlignOutputs ref;
    REQUIRE(quartz::align::computeAlignOutputs(s.poseProduct, s.posePlatform, ctx, &ref) == quartz::align::AlignStatus::Ok);
    checkPoseEq(j.out.posePlatformDisplay, ref.posePlatformDisplay);
    js.limit.dMaxX = std::fabs(ref.posePlatformDisplay.dX) * 0.5;   // 20261011 ZJH 上限压到 C 一半
    js.limit.dMinX = -js.limit.dMaxX;
    REQUIRE(asmJudge(w, s, js, &j, &strWhy) == AsmErr::None);
    CHECK(j.bOverrun);
    // 20261011 ZJH ② 已对齐（对象就在目标上）：精度内
    AsmVirtualScene sc0;
    sc0.setupPoints(2, 0.0, 0.0, 0.0);
    AsmComputeIn in0 = inputOf(sc0, 2, Axis3{}, Axis3{});
    REQUIRE(asmPixelToWorld(in0, &w, &strWhy) == AsmErr::None);
    REQUIRE(asmCompensate(w, cs, &c, &strWhy) == AsmErr::None);
    REQUIRE(asmSolve(w, c, AsmSolveSettings{}, &s, &strWhy) == AsmErr::None);
    AsmJudgeSettings js0;
    js0.limit.dMaxX = js0.limit.dMaxY = js0.limit.dMaxD = 50.0;
    js0.limit.dMinX = js0.limit.dMinY = js0.limit.dMinD = -50.0;
    js0.prec.dX = js0.prec.dY = js0.prec.dD = 0.005;
    REQUIRE(asmJudge(w, s, js0, &j, &strWhy) == AsmErr::None);
    CHECK(j.bPrecOk);
}

TEST_CASE("Q2a-T1 点名的失败与 computeAssembly 同码：点数 / 点号对不上、没标定、没定位、平台不是 XYD") {
    AsmVirtualScene sc;
    sc.setupPoints(2, 0.1, 0.1, 0.1);
    const AsmComputeIn base = inputOf(sc, 2, Axis3{}, Axis3{});
    struct Case {
        const char* szName;
        AsmComputeIn in;
        AsmErr eWant;
        QString strMention;   // 20261011 ZJH 原因里要点到的位置名（空 = 不查）
    };
    QVector<Case> vec;
    {
        AsmComputeIn in = base;
        in.vecTargets.removeLast();
        vec.push_back(Case{"点数对不上", in, AsmErr::MissingMarks, QString()});
    }
    {
        AsmComputeIn in = base;
        in.vecObjects[1].nPoint = 7;
        vec.push_back(Case{"点号对不上", in, AsmErr::Config, QString()});
    }
    {
        AsmComputeIn in = base;
        in.vecObjects[1].calib.bValid = false;
        vec.push_back(Case{"没标定", in, AsmErr::NoCalib, QStringLiteral("对象2")});
    }
    {
        AsmComputeIn in = base;
        in.vecTargets[0].bValid = false;
        vec.push_back(Case{"没定位", in, AsmErr::MissingMarks, QStringLiteral("目标1")});
    }
    {
        AsmComputeIn in = base;
        in.plat.eType = quartz::align::PlatformType::X1X2Y;   // 20261011 ZJH UVW 构型（Q4 才做）
        vec.push_back(Case{"平台不是 XYD", in, AsmErr::Config, QString()});
    }
    for (const Case& c : vec) {
        INFO(c.szName);
        AsmComputeOut ref;
        QString strRef, strGot;
        const AsmErr eRef = computeAssembly(c.in, &ref, &strRef);
        AsmWorldPoints w;
        const AsmErr eGot = asmPixelToWorld(c.in, &w, &strGot);
        CHECK(eRef == c.eWant);
        CHECK(eGot == c.eWant);
        if (!c.strMention.isEmpty()) CHECK(strGot.contains(c.strMention));
    }
}
