// 20261010 ZJH Q1-10 与 AlignEngine FACO 逐位比对（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §1 验收 2、裁定 Q1-e）。
//
// 做法：真 AlignEngine（AlignEngineRig + VirtualXydPlatform）跑 FTGT → 平台动一下 → FOBJ → FACO，拿它的四个输出量 P / C / O / A；
// 把它这一次实际用的像点与拍照轴位（FOBJ 之后的状态快照）、同一份真标定喂给装配，四个量逐位相同（==，不放容差）。
// 20261011 ZJH Q2a-T3（Q1 Minor M7）：改成**经主干「计算」动作**跑——像点与轴位放进引擎变量、真标定进标定库，跑计算段五个工步，
// 从结果表取 A（运动输出）、P / C（超限与精度判定）、O（运动输出），并补比 C.dY（Q1 漏了）。
// N = 2、4（不分离、缺省求解方式、补偿号 1 = 零补偿）。N = 1 按设计不同（BV 的 1v1 不用 Mark 角度，装配用），不在这里比。
#include <doctest/doctest.h>
#include "AlignEngineSimSupport.h"   // VirtualXydPlatform
#include "AlignEngineTestSupport.h"  // AlignEngineRig
#include "AsmTestSupport.h"          // 20261011 ZJH 主干、运行时、注册表的头（经主干跑）
#include <QTemporaryDir>
#include <string>
#include <vector>

using namespace quartz::align;
using quartz::test::AlignEngineRig;
using quartz::test::PlcReply;
using quartz::test::VirtualXydPlatform;

namespace {

// 20261011 ZJH 经主干「计算」动作跑的小台架：一个装配工位（N 点，点 k 的目标 / 对象都用相机 k），运行时、参数镜像、主干实例齐全，不要端口与平台
struct TrunkComputeRig {
    QTemporaryDir tmp;                                                                            // 引擎变量与标定的临时根
    std::shared_ptr<quartz::assembly::AsmRuntimeDirectory> pDir = std::make_shared<quartz::assembly::AsmRuntimeDirectory>();
    quartz::vision::ToolRegistry registry;                                                        // 插件（条件门）+ 装配内置工具
    std::shared_ptr<quartz::assembly::AsmRuntime> pRt;                                            // 运行时
    quartz::vision::FlowInstance inst;                                                            // 主干实例

    TrunkComputeRig(int nN, const PlatformParam& plat) {
        quartz::assembly::AssemblyDef def;   // 20261011 ZJH 定义：N 点、平台照 BV 工位、超限放宽
        def.platform = plat;
        def.limits = AxisMoveLimit{50.0, 50.0, 50.0, -50.0, -50.0, -50.0};
        for (int k = 1; k <= nN; ++k) {
            for (bool bTarget : {true, false}) {
                quartz::assembly::AsmPosition pos;
                pos.strName = (bTarget ? QStringLiteral("目标%1") : QStringLiteral("对象%1")).arg(k);
                pos.strCamera = QStringLiteral("相机%1").arg(k);
                pos.eRole = bTarget ? quartz::assembly::AsmRole::Target : quartz::assembly::AsmRole::Object;
                pos.nPoint = k;
                pos.strStation = QStringLiteral("装配1·") + pos.strName;
                def.vecPositions.push_back(pos);
            }
        }
        pRt = std::make_shared<quartz::assembly::AsmRuntime>(QStringLiteral("装配1"), def, tmp.path() + QStringLiteral("/装配1"));
        QStringList lstWarn;
        pRt->open(&lstWarn);
        pDir->add(pRt);
        quartz::vision::PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
        QString strErr;
        REQUIRE_MESSAGE(quartz::assembly::registerAssemblyTools(registry, pDir, &strErr), strErr.toStdString());
        const quartz::vision::Flow trunkFlow = quartz::assembly::generateTrunk(def, nullptr);
        for (const quartz::vision::FlowNode& node : trunkFlow.nodes) pRt->setNodeParams(node.strName, node.params);   // 20261011 ZJH 参数镜像
        REQUIRE_MESSAGE(quartz::vision::FlowEngine::instantiate(trunkFlow, registry, inst, &strErr), strErr.toStdString());
    }

    // 20261011 ZJH 跑一轮「计算」动作，交回结果表
    quartz::abi::ResultTable compute(quint64 nSeq) {
        quartz::abi::ParamSet ps;
        ps.set(QStringLiteral("action"), static_cast<int>(quartz::assembly::AsmAction::Compute));
        ps.set(QStringLiteral("source"), 1);
        QString strErr;
        REQUIRE_MESSAGE(quartz::vision::FlowEngine::applyParams(inst, quartz::assembly::trunk::kAction, ps, &strErr), strErr.toStdString());
        quartz::abi::ResultTable t;
        quartz::abi::RunContext rc;
        rc.pTable = &t;
        rc.strStation = QStringLiteral("装配1");
        rc.nRunSeq = nSeq;
        auto pRtCopy = pRt;
        const quartz::vision::RunReport rep = quartz::vision::FlowEngine::run(inst, rc, QString(), QString(), [pRtCopy, nSeq](const QString& strNode) {
            pRtCopy->noteNodeStart(nSeq, strNode);   // 20261011 ZJH 扮演运行器「节点开始」钩子（生产轮次）
        });
        quartz::vision::RunRecord rec;
        rec.strStation = rc.strStation;
        rec.nRunSeq = nSeq;
        rec.report = rep;
        rec.bOk = rep.bOk;
        pRt->finishRun(rec);
        return t;
    }
};

// 20261011 ZJH 结果表里一个数
double num(const quartz::abi::ResultTable& t, const char* szKey) {
    return t.scalar(QString::fromUtf8(szKey)).value(0).toDouble();
}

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
        // 20261011 ZJH 装配侧：同一组像点与轴位进引擎变量、同一份真标定进标定库，经主干「计算」动作跑
        REQUIRE(snap.vecTarget.size() == nN);
        REQUIRE(snap.vecObject.size() == nN);
        TrunkComputeRig asmRig(nN, rig.ws.platform);
        asmRig.pRt->vars().update([&](quartz::assembly::AsmVarsData& d) {
            for (int k = 0; k < nN; ++k) {
                for (bool bTarget : {true, false}) {
                    const auto& slot = bTarget ? snap.vecTarget.at(k) : snap.vecObject.at(k);
                    quartz::assembly::AsmMark m;   // 20261011 ZJH 这一点这一侧
                    m.bValid = slot.bValid;
                    m.dX = slot.dX;
                    m.dY = slot.dY;
                    m.dAngle = slot.dAngle;
                    m.axis = slot.axis;
                    (bTarget ? d.mapTargets : d.mapObjects).insert(k + 1, m);
                }
            }
        });
        for (const quartz::assembly::AsmPosition& pos : asmRig.pRt->def().vecPositions) {
            asmRig.pRt->calib().setCalibFor(pos.strCamera, pos.eRole, sim.trueCalib(pos.nPoint - 1, Axis3()));   // 20261011 ZJH 点 k 用相机 k 的真标定
        }
        const quartz::abi::ResultTable t = asmRig.compute(1);
        INFO("像素转世界：", t.scalar(QStringLiteral("像素转世界.ok")).value(0).toBool());
        REQUIRE(t.scalar(QStringLiteral("运动输出.ok")).value(0).toBool());
        CHECK(num(t, "运动输出.axisX") == bv.axisAbsolute.dX);
        CHECK(num(t, "运动输出.axisY") == bv.axisAbsolute.dY);
        CHECK(num(t, "运动输出.axisD") == bv.axisAbsolute.dD);
        CHECK(num(t, "超限与精度判定.dX") == bv.poseProduct.dX);
        CHECK(num(t, "超限与精度判定.dY") == bv.poseProduct.dY);
        CHECK(num(t, "超限与精度判定.dD") == bv.poseProduct.dDeg);
        CHECK(num(t, "超限与精度判定.cX") == bv.posePlatformDisplay.dX);
        CHECK(num(t, "超限与精度判定.cY") == bv.posePlatformDisplay.dY);   // 20261011 ZJH Q1 漏比的那一项
        CHECK(num(t, "超限与精度判定.cD") == bv.posePlatformDisplay.dDeg);
        CHECK(num(t, "运动输出.moveX") == bv.posePlatformMotion.dX);
        CHECK(num(t, "运动输出.moveY") == bv.posePlatformMotion.dY);
        CHECK(num(t, "运动输出.moveD") == bv.posePlatformMotion.dDeg);
        MESSAGE("N=", nN, " A=(", bv.axisAbsolute.dX, ", ", bv.axisAbsolute.dY, ", ", bv.axisAbsolute.dD, ")");
    }
}
