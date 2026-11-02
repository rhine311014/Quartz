// 20261010 ZJH Q1-15 演示方案 recipes/demo_assembly.json（设计 §7）。
//
// 演示方案 = 装配工位「演示装配」+ 两台模拟相机 + 四个位置（相机1：目标点1 + 对象点1；相机2：目标点2 + 对象点2）+ 仿真平台 + 虚拟场景，
// 起始偏差 (0.3 mm, −0.2 mm, 0.8°)、平台走到率 0.95（欠冲，闭环两三轮收敛）、每次运动 300 ms（看得见逐段亮起）。
// 路径一律相对配方根（换机器不用改）：场景图在 demo_assembly/scene/，参考图在 demo_assembly/scene/ref/，打开时由组合根画出来。
//
// 用例：
//   ① 仓库里的文件与生成器一致——文件由本用例写出（设环境变量 QUARTZ_WRITE_DEMO=1 跑本例即重写），参数改了不靠手抄 JSON；
//   ② 仓库里的演示方案能装、主干与生成器一致、一轮全流程在虚拟场景 + 仿真平台上收敛（平台真到位、复检残差 < 0.005 mm / 0.005°）。
#include <doctest/doctest.h>
#include "AsmCalibStore.h"        // 20261011 ZJH Q2a-T5：自动标定只补没有的
#include "AsmMarkParams.h"        // 20261102 ZJH 第 3 刀：Mark 的形状匹配参数
#include "AsmSceneRenderer.h"     // 模板几何（参考图里 Mark 的外框与中心）
#include "AsmToolRegistry.h"      // 注册内置工具
#include "AsmTrunk.h"             // 主干生成、位置工位
#include "AssemblyAssembler.h"    // 组合根
#include "LegacyLocate.h"         // 20261102 ZJH 第 3 刀：老方案的 BV 粗定位换形状匹配
#include "Paths.h"                // 配方根指到临时目录
#include "PluginHost.h"           // 插件（图像源、粗定位、条件）
#include "SimCamera.h"            // SimCameraConfig
#include "SolutionAssembler.h"    // 装配器
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMutex>
#include <QTemporaryDir>
#include <QThread>
#include <cmath>
#include <functional>
#include <memory>
#include <string>

using namespace quartz::assembly;
using quartz::app::AssemblyAssembler;
using quartz::app::SolutionAssembler;
using quartz::vision::Solution;
using quartz::vision::StationDef;

namespace {

const QString kDemoStation = QStringLiteral("演示装配");   // 20261010 ZJH 装配工位名（引擎变量与标定落在 assembly/演示装配/，不与现场的「装配1」共用）
const QString kDemoDir = QStringLiteral("demo_assembly");   // 20261010 ZJH 演示的图放在配方根下的这个目录
const QString kDemoFile = QStringLiteral("demo_assembly.json");   // 20261010 ZJH 方案文件名

// 20261010 ZJH 仓库里的演示方案路径
QString repoDemoPath() { return QStringLiteral(QUARTZ_REPO_RECIPES) + QLatin1Char('/') + kDemoFile; }

// 20261010 ZJH 生成演示方案（仓库里的文件就是它写出来的）
// 20261102 ZJH 第 3 刀：bLegacyBv = 按第 3 刀之前的存法出 BV 区域模板（类型 BvRoughLocate、小数角点的框、自定参考点 = Mark 中心），给换算验收用
bool buildDemoSolution(Solution* pOut, QString* pErr, bool bLegacyBv = false) {
    Solution sol = Solution::makeEmpty(QStringLiteral("装配演示"));   // 20261010 ZJH 方案
    static const double s_arr[2][2] = {{-30.0, -20.0}, {30.0, -20.0}};   // 20261010 ZJH 两个目标点（世界 mm）：相机 p 对着点 p
    QJsonArray arrCam;    // 20261010 ZJH 场景里的相机
    QJsonArray arrPt;     // 20261010 ZJH 场景里的点
    AssemblyDef def;      // 20261010 ZJH 装配定义
    for (int p = 1; p <= 2; ++p) {
        const QString strCam = QStringLiteral("相机%1").arg(p);                      // 20261010 ZJH 相机名
        const QString strFolder = kDemoDir + QStringLiteral("/scene/") + strCam;     // 20261010 ZJH 这台相机的图（相对配方根）
        arrCam.append(QJsonObject{{QStringLiteral("name"), strCam}, {QStringLiteral("folder"), strFolder},
                                  {QStringLiteral("width"), 640}, {QStringLiteral("height"), 480}, {QStringLiteral("scale"), 0.02},
                                  {QStringLiteral("rotDeg"), 0.3 * p - 0.5}, {QStringLiteral("centerX"), s_arr[p - 1][0]}, {QStringLiteral("centerY"), s_arr[p - 1][1]}});
        arrPt.append(QJsonObject{{QStringLiteral("point"), p}, {QStringLiteral("camera"), strCam}, {QStringLiteral("x"), s_arr[p - 1][0]}, {QStringLiteral("y"), s_arr[p - 1][1]}});
        sol.cameras.insert(strCam, QJsonObject{{QStringLiteral("folder"), strFolder}, {QStringLiteral("loop"), true}});   // 20261010 ZJH 模拟相机：文件夹回放
        // 20261010 ZJH 一台相机管两个位置：目标 p、对象 p
        for (bool bTarget : {true, false}) {
            AsmPosition pos;
            pos.strName = (bTarget ? QStringLiteral("目标%1") : QStringLiteral("对象%1")).arg(p);
            pos.strCamera = strCam;
            pos.eRole = bTarget ? AsmRole::Target : AsmRole::Object;
            pos.nPoint = p;
            def.vecPositions.push_back(pos);
        }
    }
    // 20261010 ZJH 虚拟场景：起始偏差 (0.3, −0.2, 0.8°)；参考图目录；按场景真几何写标定（演示不做标定）
    const QJsonObject scene{{QStringLiteral("cameras"), arrCam}, {QStringLiteral("points"), arrPt},
                            {QStringLiteral("partError"), QJsonObject{{QStringLiteral("x"), 0.3}, {QStringLiteral("y"), -0.2}, {QStringLiteral("d"), 0.8}}},
                            {QStringLiteral("refDir"), kDemoDir + QStringLiteral("/scene/ref")}, {QStringLiteral("autoCalib"), true}};
    def.motion.eKind = AsmMotionKind::Sim;    // 20261010 ZJH 仿真平台
    def.motion.sim.dGain = 0.95;              // 20261010 ZJH 欠冲：每次只走九成五，闭环两三轮收敛
    def.motion.sim.nDelayMs = 300;            // 20261010 ZJH 每次运动 300 ms：阶段板上看得见闭环在走
    def.motion.sim.scene = scene;
    // 20261010 ZJH 装配工位（主干、位置工位都由生成器出）
    StationDef st;
    st.strName = kDemoStation;
    st.trigger = quartz::vision::TriggerMode::Software;
    storeAssemblyDef(&st, AssemblyDef());
    sol.stations.push_back(st);
    AsmTableChange chg;
    if (!applyPositionTable(&sol, kDemoStation, def, &chg, pErr)) return false;
    if (!assemblyDefOf(*sol.station(kDemoStation), &def, pErr)) return false;
    // 20261010 ZJH 位置工位的 Mark 节点：按参考图的几何配模板（参考图路径写相对配方根；20261102 ZJH 第 3 刀起是形状匹配）
    AsmSceneRenderer sc;
    if (!AsmSceneRenderer::fromJson(scene, QDir::tempPath(), def.platform.sign, &sc, pErr)) return false;   // 20261010 ZJH 根只影响绝对路径，几何与它无关
    for (const AsmPosition& pos : def.vecPositions) {
        const bool bTarget = pos.eRole == AsmRole::Target;
        const QRectF r = sc.markRect(pos.nPoint, bTarget);                    // 20261010 ZJH 模板框
        const quartz::align::Vec2 c = sc.markCenterPx(pos.nPoint, bTarget);   // 20261010 ZJH 模板点（Mark 中心）
        StationDef* pPos = sol.station(pos.strStation);
        if (!pPos || pPos->flow.nodes.size() < 2) {
            if (pErr) *pErr = QStringLiteral("位置工位 %1 没生成出来").arg(pos.strStation);
            return false;
        }
        pPos->flow.nodes[1].params = quartz::test::asmMarkShapeParams(sc.refImageRel(pos.nPoint, bTarget), r, c);   // 20261102 ZJH 报出的 row / col 是 Mark 中心
        if (bLegacyBv) {   // 20261102 ZJH 老存法：照 BvRoughModel.h templateToParams 的键写字面（工具第 3 刀删了）
            quartz::abi::ParamSet bv;
            bv.set(QStringLiteral("mode"), QStringLiteral("region"));
            bv.set(QStringLiteral("refImage"), sc.refImageRel(pos.nPoint, bTarget));
            bv.set(QStringLiteral("modelRoi"), QVariantMap{{QStringLiteral("r1"), r.y()}, {QStringLiteral("c1"), r.x()},
                                                           {QStringLiteral("r2"), r.y() + r.height()}, {QStringLiteral("c2"), r.x() + r.width()}});   // 20261102 ZJH 小数角点
            bv.set(QStringLiteral("modelPointMode"), QStringLiteral("custom"));
            bv.set(QStringLiteral("modelPointX"), c.dX);   // 20261102 ZJH 参考点 = Mark 中心
            bv.set(QStringLiteral("modelPointY"), c.dY);
            bv.set(QStringLiteral("acceptScore"), 0.6);
            pPos->flow.nodes[1].strType = QStringLiteral("BvRoughLocate");
            pPos->flow.nodes[1].params = bv;
        }
    }
    *pOut = sol;
    return true;
}

// 20261010 ZJH 方案存成紧凑字节（比对口径）
QByteArray solBytes(const Solution& sol) { return QJsonDocument(sol.toJson()).toJson(QJsonDocument::Compact); }

// 20261010 ZJH 等条件成立
bool waitFor(const std::function<bool()>& fn, int nMaxMs) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMaxMs) {
        if (fn()) return true;
        QThread::msleep(10);
    }
    return fn();
}

// 20261010 ZJH 配方根指到临时目录、结束复原（REQUIRE 失败也复原）
struct DemoRootGuard {
    explicit DemoRootGuard(const QString& strRoot) { quartz::foundation::Paths::setRoot(strRoot); }
    ~DemoRootGuard() { quartz::foundation::Paths::setRoot(QString()); }
};

// 20261102 ZJH 第 3 刀：装起演示方案跑一轮全流程并验收（平台真到位、复检残差 < 0.005 mm / 0.005°）；配方根由调用方指好
void runDemoFullAndCheck(const Solution& sol, const char* szWhat) {
    QString strErr;
    // 20261010 ZJH 注册表：插件 + 内置工具
    auto pDir = std::make_shared<AsmRuntimeDirectory>();
    quartz::vision::ToolRegistry registry;
    quartz::vision::PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    REQUIRE(registerAssemblyTools(registry, pDir, &strErr));
    // 20261010 ZJH 装、起（与组合根 assembleAndStart 同一顺序：准备 → 装配器 → 装配组合根 → 起工位 → 起轮询）
    auto pSa = std::make_unique<SolutionAssembler>(registry);
    auto pAsm = std::make_unique<AssemblyAssembler>(pDir);
    REQUIRE_MESSAGE(pAsm->prepare(sol, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(pSa->build(sol, quartz::vision::SimCameraConfig(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(pAsm->build(sol, *pSa, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(pSa->startAll(&strErr), strErr.toStdString());
    REQUIRE_MESSAGE(pAsm->start(&strErr), strErr.toStdString());
    // 20261010 ZJH 全流程一轮
    AsmTriggerHub* pHub = pAsm->hub(kDemoStation);
    REQUIRE(pHub != nullptr);
    QMutex m;
    bool bDone = false;
    AsmCompletion got;
    const int nId = pHub->addListener([&](const AsmCompletion& c) { QMutexLocker l(&m); got = c; bDone = true; });
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    REQUIRE_MESSAGE(pHub->fire(AsmRequest{AsmAction::Full, AsmSource::Manual, -1, 1}, &nReq, &eErr, &strMsg), strMsg.toStdString());
    REQUIRE(waitFor([&] { QMutexLocker l(&m); return bDone; }, 60000));
    pHub->removeListener(nId);
    AsmCompletion c;
    {
        QMutexLocker l(&m);
        c = got;
    }
    INFO("错误：", c.strErr.toStdString(), " 码 ", static_cast<int>(c.eErr));
    CHECK(c.outcome == quartz::vision::RunOutcome::Done);
    CHECK(c.bOk);
    CHECK(c.nLoops >= 2);   // 20261010 ZJH 走到率 0.95：第一次下发后还差 5%，至少再下发一次
    CHECK(c.nLoops <= 4);
    const auto pStage = pAsm->simStage(kDemoStation);
    const auto pScene = pAsm->scene(kDemoStation);
    REQUIRE(pStage != nullptr);
    REQUIRE(pScene != nullptr);
    double dDeg = 0.0;
    const double dMm = pScene->residualMm(pStage->axis(), &dDeg);
    MESSAGE(std::string(szWhat), " loops=", c.nLoops, " 真实残差 ", dMm, " mm / ", dDeg, "°；复检 (", c.poseDev.dX, ", ", c.poseDev.dY, ", ", c.poseDev.dDeg, ")");
    CHECK(dMm < 0.005);
    CHECK(dDeg < 0.005);
    CHECK(std::fabs(c.poseDev.dX) < 0.005);
    CHECK(std::fabs(c.poseDev.dY) < 0.005);
    CHECK(std::fabs(c.poseDev.dDeg) < 0.005);
    // 20261010 ZJH 收尾（同组合根的拆工位顺序）
    pAsm->beforeTeardown();
    pSa->stopAll();
}

}   // namespace

TEST_CASE("Q1-15 演示方案：仓库里的 demo_assembly.json 与生成器一致（设 QUARTZ_WRITE_DEMO=1 跑本例即重写文件）") {
    Solution gen;
    QString strErr;
    REQUIRE_MESSAGE(buildDemoSolution(&gen, &strErr), strErr.toStdString());
    // 20261010 ZJH 要重写：按生成器写出（缩进格式，便于审阅）
    if (qEnvironmentVariableIsSet("QUARTZ_WRITE_DEMO")) {
        QFile f(repoDemoPath());
        REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(QJsonDocument(gen.toJson()).toJson(QJsonDocument::Indented));
        f.close();
        MESSAGE("已重写 ", repoDemoPath().toStdString());
    }
    Solution onDisk;
    REQUIRE_MESSAGE(onDisk.load(repoDemoPath(), &strErr), strErr.toStdString());
    CHECK(solBytes(onDisk) == solBytes(gen));
    // 20261010 ZJH 结构：一个装配工位 + 四个位置工位，主干与生成器一致
    const StationDef* pAsm = onDisk.station(kDemoStation);
    REQUIRE(pAsm != nullptr);
    AssemblyDef def;
    REQUIRE(assemblyDefOf(*pAsm, &def, &strErr));
    CHECK(def.vecPositions.size() == 4);
    CHECK(trunkMatches(pAsm->flow, def, &strErr));
    for (const AsmPosition& pos : def.vecPositions) CHECK(onDisk.station(pos.strStation) != nullptr);
}

TEST_CASE("Q1-15 演示方案：能装、一轮全流程在虚拟场景 + 仿真平台上收敛（平台真到位、复检残差 < 0.005 mm / 0.005°）") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    DemoRootGuard guard(tmp.path());   // 20261010 ZJH 配方根 = 临时目录/recipes（场景图、参考图、引擎变量都写在这里，不碰现场）
    REQUIRE(QDir().mkpath(quartz::foundation::Paths::recipes()));
    Solution sol;
    QString strErr;
    REQUIRE_MESSAGE(sol.load(repoDemoPath(), &strErr), strErr.toStdString());
    runDemoFullAndCheck(sol, "演示全流程");   // 20261102 ZJH 第 3 刀：运行与验收抽成函数（换算验收共用）
}

// 20261102 ZJH 第 3 刀 P1 验收（D1）：第 3 刀之前存的 BV 区域模板（小数角点的框、自定参考点）打开时换成形状匹配，
// 不用重新框选就能训、一轮全流程照样收敛到 0.005 mm——钉住换算的参考点（角点取整 + 原点偏移）与 HALCON 的训练域重心对得上
TEST_CASE("K3 old BV demo: converted to shape match on load, it trains from the carried box and converges within 0.005 mm") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    DemoRootGuard guard(tmp.path());   // 20261102 ZJH 配方根 = 临时目录/recipes
    REQUIRE(QDir().mkpath(quartz::foundation::Paths::recipes()));
    Solution sol;
    QString strErr;
    REQUIRE_MESSAGE(buildDemoSolution(&sol, &strErr, true), strErr.toStdString());
    QStringList lstWarn;
    CHECK(quartz::vision::upgradeLegacyLocateNodes(&sol, &lstWarn) == 4);   // 20261102 ZJH 两台相机 × 目标 / 对象
    REQUIRE_FALSE(lstWarn.isEmpty());
    for (const StationDef& st : sol.stations) {
        for (const quartz::vision::FlowNode& n : st.flow.nodes) CHECK(n.strType != QStringLiteral("BvRoughLocate"));
    }
    runDemoFullAndCheck(sol, "BV 换算后全流程");
}

TEST_CASE("Q2a-T5 演示方案：自动标定只补没有的「相机/用途」——现场标过的（数据目录里已有）不覆盖") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    DemoRootGuard guard(tmp.path());   // 20261011 ZJH 配方根 = 临时目录/recipes
    REQUIRE(QDir().mkpath(quartz::foundation::Paths::recipes()));
    Solution sol;
    QString strErr;
    REQUIRE_MESSAGE(sol.load(repoDemoPath(), &strErr), strErr.toStdString());
    const QString strCalib = quartz::foundation::Paths::recipes() + QStringLiteral("/assembly/") + kDemoStation + QStringLiteral("/calib.json");
    // 20261011 ZJH 现场用「标定」动作标过相机1 的对象（B 取一个一眼认得出的值）
    {
        AsmCalibStore pre(strCalib);
        QString strWarn;
        REQUIRE(pre.load(&strWarn));
        quartz::align::CalibInfo mine;   // 20261011 ZJH 现场那份
        mine.h.arrH = {0.01, 0.0, 0.0, 0.0, 0.01, 0.0, 0.0, 0.0, 1.0};
        mine.vBenchPlatform = quartz::align::Vec2{12.345, -6.789};
        mine.bValid = true;
        pre.setCalibFor(QStringLiteral("相机1"), AsmRole::Object, mine);
        REQUIRE_MESSAGE(pre.save(&strErr), strErr.toStdString());
    }
    auto pDir = std::make_shared<AsmRuntimeDirectory>();
    AssemblyAssembler asmAsm(pDir);
    REQUIRE_MESSAGE(asmAsm.prepare(sol, &strErr), strErr.toStdString());
    AsmCalibStore after(strCalib);
    QString strWarn;
    REQUIRE(after.load(&strWarn));
    quartz::align::CalibInfo got;
    REQUIRE(after.calibFor(QStringLiteral("相机1"), AsmRole::Object, &got));
    CHECK(got.vBenchPlatform.dX == 12.345);   // 20261011 ZJH 现场的不覆盖
    REQUIRE(after.calibFor(QStringLiteral("相机1"), AsmRole::Target, &got));   // 20261011 ZJH 没有的按真几何补上
    CHECK(got.bValid);
    REQUIRE(after.calibFor(QStringLiteral("相机2"), AsmRole::Object, &got));
    CHECK(got.bValid);
}
