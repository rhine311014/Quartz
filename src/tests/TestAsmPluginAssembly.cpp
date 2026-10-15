// 20261014 ZJH Q11b-T3 运动输出「运动插件」的组合根用例（设计 docs/superpowers/specs/2026-10-14-quartz-q11b-motion-plugins-design.md §4，裁定 Q11b-R4 / R6）：
// 经真插件 DLL（假运动插件）端到端下发、读回（XYθ 包恒等换算、四轴 UVW 走逆解 / 正解）；设备没装配、轴号超出设备轴数点名；
// 两个装配工位抢同一台设备的同一根轴拒、分开的轴照过
#include <doctest/doctest.h>
#include "AsmCreate.h"         // 再建一个装配工位（跨工位独占）
#include "AsmImageRig.h"       // 图像级装配场景（方案、注册表、组合根）
#include "AsmPluginMotion.h"   // 被测：驱动
#include "AsmStageMotion.h"    // 唯一装配口包了平台换算
#include "AlignStage.h"        // 四轴 UVW 正逆解
#include "MotionPluginHost.h"  // 运动插件宿主
#include <QCoreApplication>
#include <QJsonObject>

using namespace quartz::assembly;
using quartz::test::AsmImageRig;

namespace {

// 20261014 ZJH 全文件共用一个运动插件宿主（加载一次）
const quartz::vision::MotionPluginHost& motionHost() {
    static quartz::vision::MotionPluginHost s_host;   // 20261014 ZJH 宿主
    static bool s_bLoaded = false;                    // 20261014 ZJH 加载过没有
    if (!s_bLoaded) {
        s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/motion"));
        s_bLoaded = true;
    }
    return s_host;
}

// 20261014 ZJH 方案加运动设备（名 → 假插件的某台设备）
void addMotionDevice(quartz::vision::Solution* pSol, const QString& strName, const QString& strDevice) {
    QJsonObject devs = pSol->motion.value(QStringLiteral("devices")).toObject();   // 20261014 ZJH 已有的
    devs.insert(strName, QJsonObject{{QStringLiteral("brand"), QStringLiteral("Fake")}, {QStringLiteral("device"), strDevice}});
    pSol->motion.insert(QStringLiteral("devices"), devs);
}

// 20261014 ZJH 四轴 UVW（固定滑块、BV 缺省几何）
quartz::align::StageParam uvw4() {
    quartz::align::StageParam p;
    p.eKind = quartz::align::StageKind::Uvw;
    p.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y1Y2);
    return p;
}

// 20261014 ZJH 只装配不启动：成功返回空串，失败返回原因（装配器注入运动插件宿主）
QString assembleOnly(AsmImageRig& rig, const quartz::vision::Solution& sol) {
    quartz::app::SolutionAssembler sa(rig.registry);
    sa.setMotionHost(&motionHost());
    quartz::app::AssemblyAssembler asmAsm(rig.pDir);
    asmAsm.setDataRoot(rig.strRoot);
    QString strErr;
    REQUIRE_MESSAGE(asmAsm.prepare(sol, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(sa.build(sol, quartz::vision::SimCameraConfig(), &strErr), strErr.toStdString());
    const bool bOk = asmAsm.build(sol, sa, &strErr);   // 20261014 ZJH 被测
    if (bOk) asmAsm.beforeTeardown();
    sa.stopAll();
    return bOk ? QString() : strErr;
}

// 20261014 ZJH 装配工位改成运动插件（设备、轴映射、轮询周期）
void usePlugin(quartz::vision::Solution* pSol, const QString& strStation, const QString& strDevice, const QVector<int>& vecMap = {}) {
    AssemblyDef d;
    QString strErr;
    REQUIRE(assemblyDefOf(*pSol->station(strStation), &d, &strErr));
    d.motion.eKind = AsmMotionKind::Plugin;
    d.motion.strDevice = strDevice;
    d.motion.vecAxisMap = vecMap;
    d.motion.nPollMs = 2;
    storeAssemblyDef(pSol->station(strStation), d);
}

}   // namespace

TEST_CASE("Q11b-T3 plugin motion end to end through the fake plugin DLL on XYtheta: the stage motion wraps the drive, the move arrives and reads back; the drive reports the plugin brand and that it halts") {
    AsmImageRig rig(1);
    addMotionDevice(&rig.sol, QStringLiteral("M1"), QStringLiteral("sim"));
    usePlugin(&rig.sol, QStringLiteral("装配1"), QStringLiteral("M1"));
    rig.pMotionHost = &motionHost();
    rig.start();
    const std::shared_ptr<AsmRuntime> pRt = rig.pAsm->runtime(QStringLiteral("装配1"));
    REQUIRE(pRt != nullptr);
    IAsmMotion* pMotion = pRt->motion();
    REQUIRE(pMotion != nullptr);
    CHECK(dynamic_cast<AsmStageMotion*>(pMotion) != nullptr);              // 20261014 ZJH XYθ 也包一层恒等换算
    CHECK(pMotion->driveInfo().strKind.contains(QStringLiteral("Fake")));
    CHECK(pMotion->driveInfo().bStopHalts);
    bool bTimeout = false;
    QString strErr;
    REQUIRE_MESSAGE(pMotion->moveAbsolute(quartz::align::Axis3{1.25, -2.5, 0.375}, 5000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    quartz::align::Axis3 cur;
    REQUIRE_MESSAGE(pMotion->currentAxis(&cur, &strErr), strErr.toStdString());
    CHECK(cur.dX == 1.25);
    CHECK(cur.dY == -2.5);
    CHECK(cur.dD == 0.375);
    quartz::vision::MotionDevice* pDev = rig.pSa->motionDevice(QStringLiteral("M1"));   // 20261014 ZJH 设备上第 4 根轴（R）没动
    REQUIRE(pDev != nullptr);
    QVector<double> vecR;
    REQUIRE(pDev->readPos({3}, &vecR, &strErr));
    CHECK(vecR.value(0) == 0.0);
}

TEST_CASE("Q11b-T3 plugin motion end to end on a four-axis UVW stage: the virtual pose is inverted onto the four device axes and read back through the forward solution") {
    AsmImageRig rig(1, false, 0, 0, uvw4());
    addMotionDevice(&rig.sol, QStringLiteral("M1"), QStringLiteral("sim"));
    usePlugin(&rig.sol, QStringLiteral("装配1"), QStringLiteral("M1"));
    rig.pMotionHost = &motionHost();
    rig.start();
    const std::shared_ptr<AsmRuntime> pRt = rig.pAsm->runtime(QStringLiteral("装配1"));
    REQUIRE(pRt != nullptr);
    IAsmMotion* pMotion = pRt->motion();
    REQUIRE(pMotion != nullptr);
    const quartz::align::Axis3 want{0.3, -0.2, 0.15};                     // 20261014 ZJH 虚拟位姿
    bool bTimeout = false;
    QString strErr;
    REQUIRE_MESSAGE(pMotion->moveAbsolute(want, 5000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    quartz::align::AxisVec ik;                                             // 20261014 ZJH 设备上应该是逆解
    REQUIRE(quartz::align::stageInverse(uvw4(), quartz::align::Pose{want.dX, want.dY, want.dD}, &ik) == quartz::align::AlignStatus::Ok);
    quartz::vision::MotionDevice* pDev = rig.pSa->motionDevice(QStringLiteral("M1"));
    REQUIRE(pDev != nullptr);
    QVector<double> vecPos;
    REQUIRE(pDev->readPos({0, 1, 2, 3}, &vecPos, &strErr));
    REQUIRE(vecPos.size() == 4);
    for (int k = 0; k < 4; ++k) CHECK(vecPos.at(k) == doctest::Approx(ik.arrV[static_cast<std::size_t>(k)]).epsilon(1e-9).scale(1.0));
    quartz::align::Axis3 cur;
    REQUIRE_MESSAGE(pMotion->currentAxis(&cur, &strErr), strErr.toStdString());
    CHECK(cur.dX == doctest::Approx(want.dX).epsilon(1e-9).scale(1.0));
    CHECK(cur.dY == doctest::Approx(want.dY).epsilon(1e-9).scale(1.0));
    CHECK(cur.dD == doctest::Approx(want.dD).epsilon(1e-9).scale(1.0));
}

TEST_CASE("Q11b-T3 a plugin motion output whose device is not in the solution or whose axis is beyond the device fails assembly by name") {
    AsmImageRig rig(1);
    quartz::vision::Solution sol = rig.sol;
    addMotionDevice(&sol, QStringLiteral("M1"), QStringLiteral("sim"));
    usePlugin(&sol, QStringLiteral("装配1"), QStringLiteral("M9"));        // 20261014 ZJH 方案里没有 M9
    QString strWhy = assembleOnly(rig, sol);
    INFO("原因：", strWhy.toStdString());
    CHECK(strWhy.contains(QStringLiteral("装配1")));
    CHECK(strWhy.contains(QStringLiteral("M9")));
    usePlugin(&sol, QStringLiteral("装配1"), QStringLiteral("M1"), {0, 1, 7});   // 20261014 ZJH sim 只有 4 根轴
    strWhy = assembleOnly(rig, sol);
    INFO("原因：", strWhy.toStdString());
    CHECK(strWhy.contains(QStringLiteral("轴 7")));
    CHECK(strWhy.contains(QStringLiteral("4 根轴")));
    CHECK(strWhy.contains(QStringLiteral("motion.axisMap")));
    usePlugin(&sol, QStringLiteral("装配1"), QStringLiteral("M1"), {0, 1, 4});   // 20261014 ZJH 评审 B-M1 边界：sim 的轴号到 3，4 就超了
    strWhy = assembleOnly(rig, sol);
    INFO("原因：", strWhy.toStdString());
    CHECK(strWhy.contains(QStringLiteral("轴 4")));
    usePlugin(&sol, QStringLiteral("装配1"), QStringLiteral("M1"), {3, 1, 0});   // 20261014 ZJH 轴号在范围里（含最大的 3）：照过
    CHECK(assembleOnly(rig, sol).isEmpty());
}

TEST_CASE("Q11b-T3 two assembly stations on the same device axis fail assembly naming the device, the axis and both stations; disjoint axes of one device pass") {
    AsmImageRig rig(1);
    REQUIRE_FALSE(rig.def.vecPositions.isEmpty());
    quartz::vision::Solution sol = rig.sol;
    addMotionDevice(&sol, QStringLiteral("M8"), QStringLiteral("sim8"));
    usePlugin(&sol, QStringLiteral("装配1"), QStringLiteral("M8"));        // 20261014 ZJH 装配1 用 0 / 1 / 2
    AssemblyDef d2 = defaultAssemblyDef({rig.def.vecPositions.at(0).strCamera}, {});
    d2.motion.eKind = AsmMotionKind::Plugin;
    d2.motion.strDevice = QStringLiteral("M8");
    d2.motion.vecAxisMap = {5, 2, 6};                                      // 20261014 ZJH 轴 2 与装配1 撞了
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(createAssemblyStation(&sol, QStringLiteral("装配2"), d2, &chg, &strErr), strErr.toStdString());
    QString strWhy = assembleOnly(rig, sol);
    INFO("原因：", strWhy.toStdString());
    CHECK(strWhy.contains(QStringLiteral("M8")));
    CHECK(strWhy.contains(QStringLiteral("轴 2")));
    CHECK(strWhy.contains(QStringLiteral("装配1")));
    CHECK(strWhy.contains(QStringLiteral("装配2")));
    usePlugin(&sol, QStringLiteral("装配2"), QStringLiteral("M8"), {3, 4, 5});   // 20261014 ZJH 分开的轴
    strWhy = assembleOnly(rig, sol);
    INFO("原因：", strWhy.toStdString());
    CHECK(strWhy.isEmpty());
}
