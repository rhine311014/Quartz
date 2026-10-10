// 20261010 ZJH Q1-10 与 AlignEngine FACO 逐位比对（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §1 验收 2、裁定 Q1-e）。
//
// 做法：真 AlignEngine（AlignEngineRig + VirtualXydPlatform）跑 FTGT → 平台动一下 → FOBJ → FACO，拿它的四个输出量 P / C / O / A；
// 把它这一次实际用的像点与拍照轴位（FOBJ 之后的状态快照）、同一份真标定喂给装配的 computeAssembly，四个量逐位相同（==，不放容差）。
// N = 2、4（不分离、缺省求解方式、补偿号 1 = 零补偿）。N = 1 按设计不同（BV 的 1v1 不用 Mark 角度，装配用），不在这里比。
#include <doctest/doctest.h>
#include "AlignEngineSimSupport.h"   // VirtualXydPlatform
#include "AlignEngineTestSupport.h"  // AlignEngineRig
#include "AsmCompute.h"              // 被测：装配计算核心
#include <string>
#include <vector>

using namespace quartz::align;
using quartz::test::AlignEngineRig;
using quartz::test::PlcReply;
using quartz::test::VirtualXydPlatform;

namespace {

// 20261010 ZJH N 个目标 Mark 放在椭圆上（与对位引擎 P2 用例的布景同法），对象 = 目标转 dDeg 再平移；每个目标一台相机
void setupMarksN(VirtualXydPlatform& sim, int nN, double dDx, double dDy, double dDeg) {
    if (nN == 2) {
        sim.setupDefault(dDx, dDy, dDeg, 0.03);   // 20261010 ZJH 两点用缺省布景（带 0.03 px 噪声：比的是同一组输入，噪声不影响逐位相同）
        return;
    }
    sim.vecTarget.clear();
    for (int k = 0; k < nN; ++k) {
        const double dA = (2.0 * 3.14159265358979323846 * k) / nN + 0.2 * k;   // 20261010 ZJH 极角
        sim.vecTarget.push_back(Vec2{60.0 * std::cos(dA), 45.0 * std::sin(dA)});
    }
    sim.vecObject0.clear();
    for (const Vec2& t : sim.vecTarget) sim.vecObject0.push_back(VirtualXydPlatform::rotate(t, dDeg) + Vec2{dDx, dDy});
    sim.vRotCenter0 = Vec2{3.0, -4.0};   // 20261010 ZJH 旋转中心不在产品中心
    sim.vecCam.clear();
    for (int k = 0; k < nN; ++k) {
        VirtualXydPlatform::Camera c;
        c.vCenterWorld = sim.vecTarget[static_cast<std::size_t>(k)];
        c.dRotDeg = 0.3 * static_cast<double>(k % 3) - 0.4;
        c.dScale = 0.01 + 0.0002 * static_cast<double>(k);
        sim.vecCam.push_back(c);
    }
    sim.dNoisePx = 0.02;
}

}   // namespace

TEST_CASE("Q1-10 与 AlignEngine FACO 逐位相同：N = 2 / 4，平台在拍目标与拍对象之间动过（P / C / O / A 四个量 ==）") {
    for (int nN : {2, 4}) {
        INFO("N = ", nN);
        VirtualXydPlatform sim;
        setupMarksN(sim, nN, 0.8, -0.6, 1.2);
        AlignEngineRig rig(nN, false);
        // 20261010 ZJH 真值标定（基准轴位 0）写进品种 0
        REQUIRE(rig.prepareStore());
        AlignCalibRecord rec = AlignCalibRecord::makeDefault(rig.ws.storeShape());
        for (int k = 0; k < nN; ++k) rec.vecSlots[static_cast<std::size_t>(k)].info = sim.trueCalib(k, Axis3());
        QString strErr;
        REQUIRE(rig.store->saveCalib(0, rec, &strErr));
        sim.attach(rig.io, rig.port);
        sim.publishAxes(rig.io);
        REQUIRE_MESSAGE(rig.start(&strErr), strErr.toStdString());
        REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261010 ZJH FTGT（平台在 0）
        sim.setAxes(Axis3{0.5, -0.3, 0.2});         // 20261010 ZJH 拍完目标平台动了一下
        sim.publishAxes(rig.io);
        REQUIRE(rig.runCommand(25, {5}).nR == 0);   // 20261010 ZJH FOBJ
        const auto snap = rig.status();              // 20261010 ZJH 这一次实际用的像点与轴位
        const PlcReply r = rig.runCommand(30, {1});  // 20261010 ZJH FACO（补偿号 1 = 零补偿）
        REQUIRE(r.bDone);
        INFO(rig.status().strLastError.toStdString());
        REQUIRE(r.nR == 0);
        const auto after = rig.status();
        REQUIRE(after.bHasOutputs);
        const AlignOutputs& bv = after.lastOutputs;   // 20261010 ZJH 对位引擎的四个量
        // 20261010 ZJH 装配侧：同一组输入
        quartz::assembly::AsmComputeIn in;
        in.plat = rig.ws.platform;
        REQUIRE(snap.vecTarget.size() == nN);
        REQUIRE(snap.vecObject.size() == nN);
        for (int k = 0; k < nN; ++k) {
            for (bool bTarget : {true, false}) {
                const auto& slot = bTarget ? snap.vecTarget.at(k) : snap.vecObject.at(k);
                REQUIRE(slot.bValid);
                quartz::assembly::AsmPointIn pt;
                pt.nPoint = k + 1;
                pt.bValid = true;
                pt.img.vPos = Vec2{slot.dX, slot.dY};
                pt.img.dAngle = slot.dAngle;
                pt.axis = slot.axis;
                pt.calib = sim.trueCalib(k, Axis3());
                pt.strPosition = QStringLiteral("S%1").arg(k + 1);
                (bTarget ? in.vecTargets : in.vecObjects).push_back(pt);
            }
        }
        quartz::assembly::AsmComputeOut out;
        QString strWhy;
        REQUIRE_MESSAGE(quartz::assembly::computeAssembly(in, &out, &strWhy) == quartz::assembly::AsmErr::None, strWhy.toStdString());
        const AlignOutputs& asmOut = out.out;   // 20261010 ZJH 装配的四个量
        CHECK(asmOut.axisAbsolute.dX == bv.axisAbsolute.dX);
        CHECK(asmOut.axisAbsolute.dY == bv.axisAbsolute.dY);
        CHECK(asmOut.axisAbsolute.dD == bv.axisAbsolute.dD);
        CHECK(asmOut.poseProduct.dX == bv.poseProduct.dX);
        CHECK(asmOut.poseProduct.dY == bv.poseProduct.dY);
        CHECK(asmOut.poseProduct.dDeg == bv.poseProduct.dDeg);
        CHECK(asmOut.posePlatformDisplay.dX == bv.posePlatformDisplay.dX);
        CHECK(asmOut.posePlatformDisplay.dDeg == bv.posePlatformDisplay.dDeg);
        CHECK(asmOut.posePlatformMotion.dX == bv.posePlatformMotion.dX);
        CHECK(asmOut.posePlatformMotion.dY == bv.posePlatformMotion.dY);
        CHECK(asmOut.posePlatformMotion.dDeg == bv.posePlatformMotion.dDeg);
        MESSAGE("N=", nN, " A=(", bv.axisAbsolute.dX, ", ", bv.axisAbsolute.dY, ", ", bv.axisAbsolute.dD, ")");
    }
}
