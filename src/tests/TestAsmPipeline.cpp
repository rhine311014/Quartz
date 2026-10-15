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
#include "AsmReplay.h"       // 20261011 ZJH Q4-T4 被测：asmMotionFields（实轴字段）
#include "AsmTestSupport.h"  // 虚拟场景
#include "AlignOutput.h"     // align::computeAlignOutputs、isAxisMoveOverRun（直接调对位库作对照）
#include "AlignPixelToPlatform.h"
#include "AlignAngle.h"          // align::rotateDeg（补偿解析解）
#include "AlignOffset.h"         // align::applyOffsetCompensation、composeOffset（BV 补偿对照）
#include "AlignSpecialOffset.h"  // align::eightShape*（八字对照）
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
        in.plat.eType = quartz::align::PlatformType::X1X2Y;   // 20261011 ZJH 逻辑平台只收 XYD（Q4：UVW 是物理平台，在运动输出层换算）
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

// ============================================================================
// 20261011 ZJH Q2a-T2 补偿变体（设计 §3.2）
// ============================================================================

namespace {

// 20261011 ZJH 把场景前四个点换成 BV 的 4 点编号（Z 字：1 左上、2 右上、3 左下、4 右下）：场景缺省按矩形绕一圈编号，
// BV 的 4v4 补偿用位姿取「(1,2)、(3,4) 中点连线」与「(1,3)、(2,4) 中点连线」的交点，绕圈编号时两条中点重合、求不出
void zOrder4(AsmVirtualScene& sc) {
    std::swap(sc.vecTarget[2], sc.vecTarget[3]);
    std::swap(sc.vecTargetDeg[2], sc.vecTargetDeg[3]);
    std::swap(sc.vecObject0[2], sc.vecObject0[3]);
    std::swap(sc.vecObjectDeg0[2], sc.vecObjectDeg0[3]);
    std::swap(sc.vecCam[2], sc.vecCam[3]);
}

// 20261011 ZJH 按给定目标位置重摆场景（对象 = 目标绕 rc0 转 dDeg 再平移，相机对着各自目标、各歪一点）——同 setupPoints 的造法
void customScene(AsmVirtualScene& sc, const std::vector<quartz::align::Vec2>& vecTargets, double dDx, double dDy, double dDeg) {
    sc.setupPoints(static_cast<int>(vecTargets.size()), dDx, dDy, dDeg);   // 20261011 ZJH 先按缺省摆（相机参数、角度）
    for (std::size_t i = 0; i < vecTargets.size(); ++i) {
        const quartz::align::Vec2 t = vecTargets[i];
        sc.vecTarget[i] = t;
        sc.vecObject0[i] = quartz::align::rotateDeg(t - sc.vRc0, dDeg) + sc.vRc0 + quartz::align::Vec2{dDx, dDy};
        sc.vecCam[i].vCenterWorld = t;
    }
}

// 20261011 ZJH 带补偿设置跑五步，得四个输出量
AsmErr runWith(const AsmComputeIn& in, const AsmCompSettings& cs, quartz::align::AlignOutputs* pOut, QString* pWhy) {
    AsmWorldPoints w;
    AsmErr e = asmPixelToWorld(in, &w, pWhy);
    if (e != AsmErr::None) return e;
    AsmCompensated c;
    e = asmCompensate(w, cs, &c, pWhy);
    if (e != AsmErr::None) return e;
    AsmSolved s;
    e = asmSolve(w, c, AsmSolveSettings{}, &s, pWhy);
    if (e != AsmErr::None) return e;
    return asmMotionOut(w, s, pOut, pWhy);
}

// 20261011 ZJH 平台走到 A 后，对象落点的解析期望（设计 §3.2 推导）：
//   Real_p = Mc + R(−dD)(T_p − Mc) − R(β − dD)·d，Mc = cT − R(β)·d；
//   cT = 目标点质心，β = 目标坐标系角（N = 1 是目标 Mark 角，N ≥ 6 是目标点 1 → 2 的方向角），d = (dx, dy)、dD 是合成后的补偿量
quartz::align::Vec2 expectedReal(const AsmVirtualScene& sc, int nPoints, int nP, const quartz::align::OffsetEntry& off) {
    using quartz::align::Vec2;
    Vec2 cT{0.0, 0.0};
    for (int p = 0; p < nPoints; ++p) cT = cT + sc.vecTarget[static_cast<std::size_t>(p)];
    cT = Vec2{cT.dX / nPoints, cT.dY / nPoints};
    double dBeta = 0.0;   // 20261011 ZJH 目标坐标系角
    if (nPoints == 1) {
        dBeta = sc.vecTargetDeg[0];
    } else {
        const Vec2 v = sc.vecTarget[1] - sc.vecTarget[0];
        dBeta = std::atan2(v.dY, v.dX) * 180.0 / 3.14159265358979323846;
    }
    const Vec2 d{off.dX, off.dY};
    const Vec2 mc = cT - quartz::align::rotateDeg(d, dBeta);
    const Vec2 t = sc.vecTarget[static_cast<std::size_t>(nP - 1)];
    return mc + quartz::align::rotateDeg(t - mc, -off.dD) - quartz::align::rotateDeg(d, dBeta - off.dD);
}

}   // namespace

TEST_CASE("Q2a-T2 N = 2…5 的补偿与 BV applyOffsetCompensation 逐位相同（含方向开关；Mark / 平台 / 混合坐标系）") {
    for (int n : {2, 3, 4, 5}) {
        for (auto eCoord : {quartz::align::OffsetCoordType::MarkCoord, quartz::align::OffsetCoordType::PlatformCoord,
                            quartz::align::OffsetCoordType::MarkPlatformCoord}) {
            INFO("N = ", n, "，坐标系 ", static_cast<int>(eCoord));
            AsmVirtualScene sc;
            sc.setupPoints(n, 0.2, -0.1, 0.4);
            if (n == 4) zOrder4(sc);   // 20261011 ZJH BV 4 点口径：1 左上、2 右上、3 左下、4 右下（场景缺省是绕一圈编号）
            if (n == 5) {
                // 20261011 ZJH BV 5 点口径（缺省方式 0）：1 号是中间的圆，其余四角按 Z 字
                customScene(sc, {{0, 0}, {-30, -20}, {30, -20}, {-30, 20}, {30, 20}}, 0.2, -0.1, 0.4);
            }
            const AsmComputeIn in = inputOf(sc, n, Axis3{}, Axis3{0.1, 0.2, -0.1});
            AsmWorldPoints w;
            QString strWhy;
            REQUIRE(asmPixelToWorld(in, &w, &strWhy) == AsmErr::None);
            AsmCompSettings cs;
            cs.cur = quartz::align::OffsetEntry{0.03, -0.02, 0.15};
            cs.base = quartz::align::OffsetEntry{0.01, 0.005, -0.05};
            cs.flags.bReverseY = true;
            cs.flags.bSwapXY = true;
            cs.eCoord = eCoord;
            AsmCompensated c;
            REQUIRE_MESSAGE(asmCompensate(w, cs, &c, &strWhy) == AsmErr::None, strWhy.toStdString());
            quartz::align::OffsetCompensationParam ocp;   // 20261011 ZJH 直接调 BV 函数作对照
            ocp.cur = cs.cur;
            ocp.base = cs.base;
            ocp.flags = cs.flags;
            ocp.eCoord = eCoord;
            std::vector<quartz::align::CoordPos> ref;
            REQUIRE(quartz::align::applyOffsetCompensation(w.vecObj, quartz::align::AlignLayout{n, false}, quartz::align::AlignSolveParam{}, ocp, &ref,
                                                           nullptr) == quartz::align::AlignStatus::Ok);
            REQUIRE(c.vecObj.size() == ref.size());
            for (std::size_t i = 0; i < ref.size(); ++i) {
                CHECK(c.vecObj[i].vPos.dX == ref[i].vPos.dX);
                CHECK(c.vecObj[i].vPos.dY == ref[i].vPos.dY);
                CHECK(c.vecObj[i].dAngle == ref[i].dAngle);
            }
        }
    }
}

TEST_CASE("Q2a-T2 N = 1 / 6 带补偿（Mark 坐标系）：按 A 摆平台后，对象落在解析位置（< 1e-9 mm），N = 1 的角度 = 目标角 − dD") {
    for (int n : {1, 6}) {
        INFO("N = ", n);
        AsmVirtualScene sc;
        sc.setupPoints(n, 0.3, -0.2, 0.8);
        const AsmComputeIn in = inputOf(sc, n, Axis3{}, Axis3{});
        AsmCompSettings cs;
        cs.cur = quartz::align::OffsetEntry{0.05, -0.03, 0.2};
        quartz::align::AlignOutputs o;
        QString strWhy;
        REQUIRE_MESSAGE(runWith(in, cs, &o, &strWhy) == AsmErr::None, strWhy.toStdString());
        for (int p = 1; p <= n; ++p) {
            INFO("点 ", p);
            const quartz::align::Vec2 got = sc.objectWorld(p, o.axisAbsolute);
            const quartz::align::Vec2 want = expectedReal(sc, n, p, cs.cur);
            CHECK(std::fabs(got.dX - want.dX) < 1e-9);
            CHECK(std::fabs(got.dY - want.dY) < 1e-9);
        }
        if (n == 1) CHECK(std::fabs(sc.objectDeg(1, o.axisAbsolute) - (sc.vecTargetDeg[0] - cs.cur.dD)) < 1e-9);
    }
}

TEST_CASE("Q2a-T2 N = 1 平台坐标系：对象绕平台原点转 dD、再平移 (dx, dy)，角度加 dD（不清 0）") {
    AsmVirtualScene sc;
    sc.setupPoints(1, 0.3, -0.2, 0.8);
    const AsmComputeIn in = inputOf(sc, 1, Axis3{}, Axis3{});
    AsmWorldPoints w;
    QString strWhy;
    REQUIRE(asmPixelToWorld(in, &w, &strWhy) == AsmErr::None);
    AsmCompSettings cs;
    cs.cur = quartz::align::OffsetEntry{0.05, -0.03, 0.2};
    cs.eCoord = quartz::align::OffsetCoordType::PlatformCoord;
    AsmCompensated c;
    REQUIRE_MESSAGE(asmCompensate(w, cs, &c, &strWhy) == AsmErr::None, strWhy.toStdString());
    const quartz::align::Vec2 want = quartz::align::rotateDeg(w.vecObj[0].vPos, cs.cur.dD) + quartz::align::Vec2{cs.cur.dX, cs.cur.dY};
    CHECK(std::fabs(c.vecObj[0].vPos.dX - want.dX) < 1e-12);
    CHECK(std::fabs(c.vecObj[0].vPos.dY - want.dY) < 1e-12);
    CHECK(std::fabs(c.vecObj[0].dAngle - (w.vecObj[0].dAngle + cs.cur.dD)) < 1e-12);
}

TEST_CASE("Q2a-T2 合成：当前组 + 基础补偿，方向开关照 BV composeOffset（先取反、后对调）；used = 合成后的量") {
    AsmVirtualScene sc;
    sc.setupPoints(1, 0.3, -0.2, 0.8);
    const AsmComputeIn in = inputOf(sc, 1, Axis3{}, Axis3{});
    AsmWorldPoints w;
    QString strWhy;
    REQUIRE(asmPixelToWorld(in, &w, &strWhy) == AsmErr::None);
    AsmCompSettings cs;
    cs.cur = quartz::align::OffsetEntry{0.01, 0.0, 0.0};
    cs.base = quartz::align::OffsetEntry{0.1, 0.2, 0.3};
    cs.flags.bReverseY = true;
    cs.flags.bSwapXY = true;
    AsmCompensated c;
    REQUIRE(asmCompensate(w, cs, &c, &strWhy) == AsmErr::None);
    const quartz::align::OffsetEntry ref = quartz::align::composeOffset(cs.cur, cs.base, quartz::align::OffsetEntry{}, false, cs.flags);
    CHECK(c.used.dX == ref.dX);
    CHECK(c.used.dY == ref.dY);
    CHECK(c.used.dD == ref.dD);
    CHECK(ref.dX == doctest::Approx(-0.2));   // 20261011 ZJH BV 注释里的例子：(−0.2, 0.11, 0.3)
    CHECK(ref.dY == doctest::Approx(0.11));
}

TEST_CASE("Q2a-T2 目标补偿：目标整体平移 vTarget——按 A 摆平台后对象落在「目标 + vTarget」") {
    AsmVirtualScene sc;
    sc.setupPoints(2, 0.3, -0.2, 0.8);
    const AsmComputeIn in = inputOf(sc, 2, Axis3{}, Axis3{});
    AsmCompSettings cs;
    cs.bTargetComp = true;
    cs.vTarget = quartz::align::Vec2{0.04, -0.06};
    quartz::align::AlignOutputs o;
    QString strWhy;
    REQUIRE_MESSAGE(runWith(in, cs, &o, &strWhy) == AsmErr::None, strWhy.toStdString());
    for (int p = 1; p <= 2; ++p) {
        const quartz::align::Vec2 got = sc.objectWorld(p, o.axisAbsolute);
        const quartz::align::Vec2 want = sc.vecTarget[static_cast<std::size_t>(p - 1)] + cs.vTarget;
        CHECK(std::fabs(got.dX - want.dX) < 1e-9);
        CHECK(std::fabs(got.dY - want.dY) < 1e-9);
    }
}

TEST_CASE("Q2a-T2 八字：N = 2 与 BV 两个函数逐位相同；N ≠ 2 开着报配置错") {
    AsmVirtualScene sc;
    sc.setupPoints(2, 0.3, -0.2, 0.8);
    const AsmComputeIn in = inputOf(sc, 2, Axis3{}, Axis3{});
    AsmWorldPoints w;
    QString strWhy;
    REQUIRE(asmPixelToWorld(in, &w, &strWhy) == AsmErr::None);
    AsmCompSettings cs;
    cs.eight.bEnable = true;
    cs.eight.nMode = 0;
    cs.eight.dAngleDeg = 30.0;
    AsmCompensated c;
    REQUIRE_MESSAGE(asmCompensate(w, cs, &c, &strWhy) == AsmErr::None, strWhy.toStdString());
    const quartz::align::AlignLayout layout{2, false};
    double dT = 0.0, dO = 0.0, dDy = 0.0;
    REQUIRE(quartz::align::eightShapeMarkDistance(w.vecTar, layout, &dT) == quartz::align::AlignStatus::Ok);
    REQUIRE(quartz::align::eightShapeMarkDistance(w.vecObj, layout, &dO) == quartz::align::AlignStatus::Ok);
    REQUIRE(quartz::align::eightShapeDeltaY(dT, dO, cs.eight, &dDy) == quartz::align::AlignStatus::Ok);
    std::vector<quartz::align::CoordPos> ref;
    REQUIRE(quartz::align::applyEightShape(w.vecObj, layout, quartz::align::AlignSolveParam{}, dDy, &ref) == quartz::align::AlignStatus::Ok);
    REQUIRE(c.vecObj.size() == ref.size());
    for (std::size_t i = 0; i < ref.size(); ++i) {
        CHECK(c.vecObj[i].vPos.dX == ref[i].vPos.dX);
        CHECK(c.vecObj[i].vPos.dY == ref[i].vPos.dY);
    }
    AsmVirtualScene sc4;
    sc4.setupPoints(4, 0.3, -0.2, 0.8);
    const AsmComputeIn in4 = inputOf(sc4, 4, Axis3{}, Axis3{});
    REQUIRE(asmPixelToWorld(in4, &w, &strWhy) == AsmErr::None);
    CHECK(asmCompensate(w, cs, &c, &strWhy) == AsmErr::Config);
    CHECK(strWhy.contains(QStringLiteral("八字")));
}

TEST_CASE("Q2a-T2 对角补偿（类型 3 / 4）只收 N = 2：N = 1 / 6 报配置错") {
    for (int n : {1, 6}) {
        INFO("N = ", n);
        AsmVirtualScene sc;
        sc.setupPoints(n, 0.3, -0.2, 0.8);
        const AsmComputeIn in = inputOf(sc, n, Axis3{}, Axis3{});
        AsmWorldPoints w;
        QString strWhy;
        REQUIRE(asmPixelToWorld(in, &w, &strWhy) == AsmErr::None);
        AsmCompSettings cs;
        cs.cur = quartz::align::OffsetEntry{0.01, 0.0, 0.0};
        cs.eCoord = quartz::align::OffsetCoordType::MarkCoordDiagonal;
        AsmCompensated c;
        CHECK(asmCompensate(w, cs, &c, &strWhy) == AsmErr::Config);
    }
}

// ============================================================================
// 20261011 ZJH Q4-T4 实轴输出（设计 docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md §2.3）
// ============================================================================

TEST_CASE("Q4-T4 实轴输出：XYθ 实轴 = A、增量 = A − a0；UVW 实轴 = IK(A)、增量 = IK(A) − IK(a0)（BV 增量例）；转不到判 NG（超限）并点名") {
    // 20261011 ZJH XYθ：实轴就是虚拟轴
    AsmStageOut x;
    QString strWhy;
    REQUIRE(asmStageOut(quartz::align::StageParam{}, Axis3{1.0, 2.0, 0.5}, Axis3{0.5, 1.0, 0.2}, &x, &strWhy) == AsmErr::None);
    REQUIRE(x.target.nCount == 3);
    CHECK(x.target.arrV[0] == 1.0);
    CHECK(x.target.arrV[2] == 0.5);
    CHECK(x.inc.arrV[1] == doctest::Approx(1.0));
    CHECK(x.inc.arrV[2] == doctest::Approx(0.3));
    // 20261011 ZJH UVW X1X2Y 固定滑块：A = (1.2, −0.7, 0.3)、a0 = A − (0.1, 0.05, 0.2) → BV 的测试向量与增量例
    quartz::align::StageParam uvw;
    uvw.eKind = quartz::align::StageKind::Uvw;
    uvw.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y);
    AsmStageOut u;
    REQUIRE(asmStageOut(uvw, Axis3{1.2, -0.7, 0.3}, Axis3{1.1, -0.75, 0.1}, &u, &strWhy) == AsmErr::None);
    REQUIRE(u.target.nCount == 3);
    CHECK(u.target.arrV[0] == doctest::Approx(0.898806).epsilon(1e-6));
    CHECK(u.target.arrV[1] == doctest::Approx(1.495714).epsilon(1e-6));
    CHECK(u.target.arrV[2] == doctest::Approx(1.005663).epsilon(1e-6));
    CHECK(u.inc.arrV[0] == doctest::Approx(-0.100504).epsilon(1e-5));
    CHECK(u.inc.arrV[1] == doctest::Approx(0.297436).epsilon(1e-5));
    CHECK(u.inc.arrV[2] == doctest::Approx(0.154156).epsilon(1e-5));
    // 20261011 ZJH 字段：轴数、轴名、实轴目标与增量（在线、胶囊、重放同一套）
    AsmWorldPoints w;   // 20261011 ZJH 只用到 a0 与平台（D 轴单位）
    w.a0 = Axis3{1.1, -0.75, 0.1};
    quartz::align::AlignOutputs o;
    o.axisAbsolute = Axis3{1.2, -0.7, 0.3};
    const AsmFields f = asmMotionFields(w, o, u);
    CHECK(f.value(QStringLiteral("stageAxisCount")).value(0).toInt() == 3);
    CHECK(f.value(QStringLiteral("stageAxes")).value(0).toString() == QStringLiteral("X1,X2,Y"));
    CHECK(f.value(QStringLiteral("stageAxis2")).value(0).toDouble() == doctest::Approx(1.495714).epsilon(1e-6));
    CHECK(f.value(QStringLiteral("stageInc3")).value(0).toDouble() == doctest::Approx(0.154156).epsilon(1e-5));
    CHECK_FALSE(f.contains(QStringLiteral("stageAxis4")));   // 20261011 ZJH 三轴不写第 4 根
    CHECK(f.value(QStringLiteral("axisX")).value(0).toDouble() == 1.2);   // 20261011 ZJH 虚拟 A 照旧
    // 20261011 ZJH 转角超出允许（缺省 ±10°）：判 NG（超限，裁定 Q4-R5）、点名
    AsmStageOut bad;
    CHECK(asmStageOut(uvw, Axis3{0.0, 0.0, 12.0}, Axis3{0.0, 0.0, 0.0}, &bad, &strWhy) == AsmErr::OverRun);
    CHECK(strWhy.contains(QStringLiteral("允许")));
}

// ============================================================================
// 20261012 ZJH Q4 整分支评审修正（A-3 / A-5 / B-11）
// ============================================================================

TEST_CASE("Q4R-A5 实轴输出的报错：拍照时位姿转不到说「拍照时」不说「目标」；转角显示 4 位小数；读回余量内的拍照位姿照算增量") {
    quartz::align::StageParam uvw;
    uvw.eKind = quartz::align::StageKind::Uvw;
    uvw.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y);
    AsmStageOut st;
    QString strWhy;
    // 20261012 ZJH 起点 10.5° 超出允许 10°（读回余量 0.01° 之外）
    CHECK(asmStageOut(uvw, Axis3{0.0, 0.0, 5.0}, Axis3{0.0, 0.0, 10.5}, &st, &strWhy) == AsmErr::OverRun);
    INFO(strWhy.toStdString());
    CHECK(strWhy.contains(QStringLiteral("拍照时")));
    CHECK_FALSE(strWhy.contains(QStringLiteral("目标转角")));
    // 20261012 ZJH 目标 10.0004°：显示 4 位小数（不会出现「10.000° 超出 ±10.000°」）
    CHECK(asmStageOut(uvw, Axis3{0.0, 0.0, 10.0004}, Axis3{0.0, 0.0, 5.0}, &st, &strWhy) == AsmErr::OverRun);
    CHECK(strWhy.contains(QStringLiteral("10.0004")));
    // 20261012 ZJH 起点 10.005°（读回余量内：平台在边上、正解读回来略超）：照算增量
    REQUIRE_MESSAGE(asmStageOut(uvw, Axis3{0.0, 0.0, 9.0}, Axis3{0.0, 0.0, 10.005}, &st, &strWhy) == AsmErr::None, strWhy.toStdString());
    CHECK(st.inc.nCount == 3);
}

TEST_CASE("Q4R-B11 闭环回复的轴位：收敛时最后算出的 A 刚越过允许转角 → 退回最后一次下发的目标（实轴 = 它的逆解）；没收敛、没下发过照旧不写实轴；XYθ 原样") {
    quartz::align::StageParam uvw;
    uvw.eKind = quartz::align::StageKind::Uvw;
    uvw.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y);
    const Axis3 last{0.1, 0.2, 10.002};   // 20261012 ZJH 收敛那一轮算出的 A（比当前多出精度内的 0.004°）
    const Axis3 sent{0.1, 0.2, 9.998};    // 20261012 ZJH 最后一次下发的目标（平台就在这里）
    AsmLoopReplyAxes r = asmLoopReplyAxes(uvw, last, true, true, sent);
    REQUIRE(r.bHasStage);
    CHECK(r.bFellBack);
    CHECK(r.axis.dD == sent.dD);
    quartz::align::AxisVec ik;
    REQUIRE(quartz::align::stageInverse(uvw, quartz::align::Pose{sent.dX, sent.dY, sent.dD}, &ik) == quartz::align::AlignStatus::Ok);
    REQUIRE(r.stage.target.nCount == 3);
    for (int i = 0; i < 3; ++i) CHECK(r.stage.target.arrV[static_cast<std::size_t>(i)] == ik.arrV[static_cast<std::size_t>(i)]);
    r = asmLoopReplyAxes(uvw, last, false, true, sent);   // 20261012 ZJH 没收敛：照旧（转不到不写实轴）
    CHECK_FALSE(r.bHasStage);
    CHECK_FALSE(r.bFellBack);
    CHECK(r.axis.dD == last.dD);
    r = asmLoopReplyAxes(uvw, last, true, false, sent);   // 20261012 ZJH 没下发过：没有可退的
    CHECK_FALSE(r.bHasStage);
    r = asmLoopReplyAxes(uvw, Axis3{0.1, 0.2, 3.0}, true, true, sent);   // 20261012 ZJH 转得到：照旧取 A
    REQUIRE(r.bHasStage);
    CHECK_FALSE(r.bFellBack);
    CHECK(r.axis.dD == 3.0);
    r = asmLoopReplyAxes(quartz::align::StageParam{}, last, true, true, sent);   // 20261012 ZJH XYθ：原样
    REQUIRE(r.bHasStage);
    CHECK_FALSE(r.bFellBack);
    CHECK(r.stage.target.arrV[2] == last.dD);
}

// 20261012 ZJH Q7-T2 EWMA 偏置（补偿第⑥步，设计 docs/superpowers/specs/2026-10-12-quartz-q7-recheck-ewma-design.md）：目标整体做「−B」——
// 按 A 摆平台后对象落在「绕目标质心转 −B_θ、再平移 −B_xy」的目标上，角度落在「目标角 − B_θ」；开关关着 B 不是零也逐位不变；
// 补偿工步的输出带这一次加上的 B
TEST_CASE("Q7-T2 bias step: the object lands at the target moved by -B (turn about the target centroid, then shift); off is bit-identical") {
    using quartz::align::Vec2;
    const quartz::align::Pose b{0.05, -0.03, 0.2};   // 20261012 ZJH B（实际 − 理想的估计）
    for (int nPoints : {1, 2, 4}) {
        INFO("N = " << nPoints);
        AsmVirtualScene sc;
        sc.setupPoints(nPoints, 0.3, -0.2, 0.8);
        const AsmComputeIn in = inputOf(sc, nPoints, Axis3{}, Axis3{});
        QString strWhy;
        quartz::align::AlignOutputs o0;   // 20261012 ZJH 不补偿
        REQUIRE_MESSAGE(runWith(in, AsmCompSettings{}, &o0, &strWhy) == AsmErr::None, strWhy.toStdString());
        // ---- 20261012 ZJH Q7 评审 A-M5：computeAssembly 这条入口也交出原始产品偏差（与分步求解同一个数）、扣的 B 为零 ----
        AsmComputeOut co;
        REQUIRE(computeAssembly(in, &co, &strWhy) == AsmErr::None);
        AsmWorldPoints w0;
        AsmCompensated c0;
        AsmSolved s0;
        REQUIRE(asmPixelToWorld(in, &w0, &strWhy) == AsmErr::None);
        AsmCompSettings cs0;
        cs0.cur = in.offset;
        REQUIRE(asmCompensate(w0, cs0, &c0, &strWhy) == AsmErr::None);
        REQUIRE(asmSolve(w0, c0, AsmSolveSettings{}, &s0, &strWhy) == AsmErr::None);
        CHECK(co.poseProductRaw.dX == s0.poseProduct.dX);
        CHECK(co.poseProductRaw.dY == s0.poseProduct.dY);
        CHECK(co.poseProductRaw.dDeg == s0.poseProduct.dDeg);
        CHECK(std::hypot(co.poseProductRaw.dX, co.poseProductRaw.dY) > 0.1);   // 20261012 ZJH 不是零（场景偏 0.3 / −0.2）
        CHECK(co.poseBiasUsed.dX == 0.0);
        // ---- 关着：B 不是零也逐位不变 ----
        AsmCompSettings off;
        off.bBias = false;
        off.poseBias = b;
        quartz::align::AlignOutputs oOff;
        REQUIRE(runWith(in, off, &oOff, &strWhy) == AsmErr::None);
        CHECK(oOff.axisAbsolute.dX == o0.axisAbsolute.dX);
        CHECK(oOff.axisAbsolute.dY == o0.axisAbsolute.dY);
        CHECK(oOff.axisAbsolute.dD == o0.axisAbsolute.dD);
        // ---- 开着：落点 = 目标绕质心转 −B_θ、再平移 −B_xy；角度 = 目标角 − B_θ ----
        AsmCompSettings on;
        on.bBias = true;
        on.poseBias = b;
        quartz::align::AlignOutputs o;
        REQUIRE_MESSAGE(runWith(in, on, &o, &strWhy) == AsmErr::None, strWhy.toStdString());
        Vec2 cT{0.0, 0.0};   // 20261012 ZJH 目标点质心
        for (int p = 0; p < nPoints; ++p) cT = cT + sc.vecTarget[static_cast<std::size_t>(p)];
        cT = Vec2{cT.dX / nPoints, cT.dY / nPoints};
        for (int p = 1; p <= nPoints; ++p) {
            const Vec2 got = sc.objectWorld(p, o.axisAbsolute);
            const Vec2 want = quartz::align::rotateShiftDeg(sc.vecTarget[static_cast<std::size_t>(p - 1)], -b.dDeg, Vec2{-b.dX, -b.dY}, cT);
            CHECK(std::fabs(got.dX - want.dX) < 1e-9);
            CHECK(std::fabs(got.dY - want.dY) < 1e-9);
            CHECK(std::fabs(sc.objectDeg(p, o.axisAbsolute) - (sc.vecTargetDeg[static_cast<std::size_t>(p - 1)] - b.dDeg)) < 1e-9);
        }
        // ---- 补偿工步的输出：这一次加上的 B（关着是零）----
        AsmWorldPoints w;
        REQUIRE(asmPixelToWorld(in, &w, &strWhy) == AsmErr::None);
        AsmCompensated cOn, cOff;
        REQUIRE(asmCompensate(w, on, &cOn, &strWhy) == AsmErr::None);
        REQUIRE(asmCompensate(w, off, &cOff, &strWhy) == AsmErr::None);
        CHECK(cOn.poseBiasUsed.dX == b.dX);
        CHECK(cOn.poseBiasUsed.dDeg == b.dDeg);
        CHECK(cOff.poseBiasUsed.dX == 0.0);
        // 20261012 ZJH 目标的辅助点与它们的角度跟着主点一起做「−B」（绕同一个目标质心）。装配的缺省求解不走辅助点分支，
        // 落点核不出来，在补偿工步这一层直接核（变异 V5 曾因此存活）
        REQUIRE(cOn.vecTar.size() == cOff.vecTar.size());
        Vec2 cOffT{0.0, 0.0};   // 20261012 ZJH 第⑥步之前的目标质心
        for (const quartz::align::CoordPos& tp : cOff.vecTar) cOffT = cOffT + tp.vPos;
        cOffT = Vec2{cOffT.dX / static_cast<double>(cOff.vecTar.size()), cOffT.dY / static_cast<double>(cOff.vecTar.size())};
        for (std::size_t p = 0; p < cOn.vecTar.size(); ++p) {
            for (std::size_t k = 0; k < cOn.vecTar[p].arrAux.size(); ++k) {
                const Vec2 want = quartz::align::rotateShiftDeg(cOff.vecTar[p].arrAux[k], -b.dDeg, Vec2{-b.dX, -b.dY}, cOffT);
                CHECK(std::fabs(cOn.vecTar[p].arrAux[k].dX - want.dX) < 1e-12);
                CHECK(std::fabs(cOn.vecTar[p].arrAux[k].dY - want.dY) < 1e-12);
                CHECK(std::fabs(cOn.vecTar[p].arrAuxAngle[k] - (cOff.vecTar[p].arrAuxAngle[k] - b.dDeg)) < 1e-12);
            }
        }
        const AsmFields f = asmCompFields(w, cOn, 0);
        REQUIRE(f.contains(QStringLiteral("biasX")));
        CHECK(f.value(QStringLiteral("biasX")).value(0).toDouble() == b.dX);
        CHECK(f.value(QStringLiteral("biasD")).value(0).toDouble() == b.dDeg);
    }
}
