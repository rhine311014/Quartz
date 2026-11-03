#pragma once
// 20261011 ZJH Q2a-T9 图像级装配场景夹具（原在 TestAsmAssembler.cpp 里，卡槽用例也要用，抽成共享头文件；只改了 Mark 节点按名字取）。
// 整条链和真机一样走图像：虚拟场景按平台位姿画 PNG → 模拟相机文件夹回放 → 位置工位里的 Mark 节点（参考图训练的模板；20261102 ZJH 第 3 刀起是形状匹配）定位 →
// 装配工位主干（触发中枢下发动作）→ 闭环对位驱动仿真平台 → 平台到位后场景重画 → 复检
#include <doctest/doctest.h>
#include "AsmMarkParams.h"        // 20261102 ZJH 第 3 刀：Mark 的形状匹配参数
#include "AsmToolRegistry.h"      // 注册内置工具
#include "AsmTrunk.h"             // 主干生成、位置工位
#include "AssemblyAssembler.h"    // 组合根
#include "PluginHost.h"           // 插件（图像源、粗定位、条件）
#include "SimCamera.h"            // SimCameraConfig
#include "SolutionAssembler.h"    // 装配器
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QMutex>
#include <QTemporaryDir>
#include <QThread>
#include <functional>
#include <memory>
#include <string>

namespace quartz::test {

// 20261010 ZJH 等条件成立
inline bool asmWaitFor(const std::function<bool()>& fn, int nMaxMs) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMaxMs) {
        if (fn()) return true;
        QThread::msleep(10);
    }
    return fn();
}

// 20261010 ZJH 一套图像级装配场景：方案（装配工位 + 位置工位 + 模拟相机）、注册表、组合根
struct AsmImageRig {
    QTemporaryDir tmp;                                   // 20261010 ZJH 一次性根（场景图、引擎变量、标定都在里面）
    QString strRoot;                                     // 20261010 ZJH 配方根
    std::shared_ptr<quartz::assembly::AsmRuntimeDirectory> pDir = std::make_shared<quartz::assembly::AsmRuntimeDirectory>();
    quartz::vision::ToolRegistry registry;               // 20261010 ZJH 插件 + 内置工具
    quartz::vision::Solution sol = quartz::vision::Solution::makeEmpty(QStringLiteral("图像级装配"));
    quartz::assembly::AssemblyDef def;                   // 20261010 ZJH 装配定义
    std::unique_ptr<quartz::app::SolutionAssembler> pSa;  // 20261010 ZJH 装配器（先建后拆：组合根在它之后析构）
    std::unique_ptr<quartz::app::AssemblyAssembler> pAsm;   // 20261010 ZJH 组合根
    const quartz::vision::MotionPluginHost* pMotionHost = nullptr;   // 20261014 ZJH Q11b-T3 运动插件宿主（方案有 motion.devices 时 start 之前设）
    const quartz::vision::IoPluginHost* pIoHost = nullptr;           // 20261018 ZJH Q13e-T4 IO 插件宿主（方案有 io.devices 时 start 之前设）

    // 20261010 ZJH 评审 I1 / I3：nSimDelayMs = 仿真平台每次运动的耗时（造「动作进行中」用）
    // 20261011 ZJH Q4-T5 stage = 物理平台（UVW / θXY）：定义里带上、逻辑轴向 +1（组合根据此包平台换算、仿真平台存实轴、场景按正解画）
    // 20261013 ZJH Q9c-T5 bPick：加料盘相机（对着 (100, 50)）与一颗两个顶面 Mark 的料、两个料位置、开拾取段（拾取求解的参数在 start 之前改 sol）
    explicit AsmImageRig(int nPoints, bool bPlc = false, quint16 nPlcPort = 0, int nSimDelayMs = 0,
                         const quartz::align::StageParam& stage = quartz::align::StageParam{}, bool bPick = false) {
        using namespace quartz::assembly;
        REQUIRE(tmp.isValid());
        strRoot = tmp.path() + QStringLiteral("/recipes");
        quartz::vision::PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
        QString strErr;
        REQUIRE(registerAssemblyTools(registry, pDir, &strErr));
        // 20261010 ZJH 场景：点 p 的目标在矩形四角，相机 p 对着它（640 × 480、0.02 mm/px、各装歪一点）
        static const double s_arr[4][2] = {{-30, -20}, {30, -20}, {30, 20}, {-30, 20}};
        QJsonArray arrCam, arrPt;
        for (int p = 1; p <= nPoints; ++p) {
            const QString strCam = QStringLiteral("相机%1").arg(p);
            arrCam.append(QJsonObject{{QStringLiteral("name"), strCam}, {QStringLiteral("folder"), strRoot + QStringLiteral("/scene/") + strCam},
                                      {QStringLiteral("width"), 640}, {QStringLiteral("height"), 480}, {QStringLiteral("scale"), 0.02},
                                      {QStringLiteral("rotDeg"), 0.3 * p - 0.5}, {QStringLiteral("centerX"), s_arr[p - 1][0]}, {QStringLiteral("centerY"), s_arr[p - 1][1]}});
            arrPt.append(QJsonObject{{QStringLiteral("point"), p}, {QStringLiteral("camera"), strCam}, {QStringLiteral("x"), s_arr[p - 1][0]}, {QStringLiteral("y"), s_arr[p - 1][1]}});
            sol.cameras.insert(strCam, QJsonObject{{QStringLiteral("folder"), strRoot + QStringLiteral("/scene/") + strCam}, {QStringLiteral("loop"), true}});
            for (bool bTarget : {true, false}) {
                AsmPosition pos;
                pos.strName = (bTarget ? QStringLiteral("目标%1") : QStringLiteral("对象%1")).arg(p);
                pos.strCamera = strCam;
                pos.eRole = bTarget ? AsmRole::Target : AsmRole::Object;
                pos.nPoint = p;
                def.vecPositions.push_back(pos);
            }
        }
        QJsonObject scene{{QStringLiteral("cameras"), arrCam}, {QStringLiteral("points"), arrPt},
                          {QStringLiteral("partError"), QJsonObject{{QStringLiteral("x"), 0.2}, {QStringLiteral("y"), -0.15}, {QStringLiteral("d"), 0.5}}},
                          {QStringLiteral("refDir"), QStringLiteral("scene/ref")}, {QStringLiteral("autoCalib"), true}};
        if (bPick) {
            // 20261013 ZJH Q9c-T5 料盘相机：12.8 × 9.6 mm 视野对着 (100, 50)，装歪 0.4°；料的两个顶面 Mark 在料坐标 (−32.5, −18.5)、(−24.5, −18.5)，
            // 底面 Mark 就是点 1 的目标点 (−30, −20)（料坐标 = 放好时的世界坐标）；起始位姿：顶面中心落在 (100, 50)、转 3°
            const QString strTray = QStringLiteral("料盘相机");
            QJsonArray arrCam2 = scene.value(QStringLiteral("cameras")).toArray();
            arrCam2.append(QJsonObject{{QStringLiteral("name"), strTray}, {QStringLiteral("folder"), strRoot + QStringLiteral("/scene/") + strTray},
                                       {QStringLiteral("width"), 640}, {QStringLiteral("height"), 480}, {QStringLiteral("scale"), 0.02},
                                       {QStringLiteral("rotDeg"), 0.4}, {QStringLiteral("centerX"), 100.0}, {QStringLiteral("centerY"), 50.0}});
            scene.insert(QStringLiteral("cameras"), arrCam2);
            scene.insert(QStringLiteral("trayParts"),
                         QJsonObject{{QStringLiteral("camera"), strTray}, {QStringLiteral("x"), 100.0}, {QStringLiteral("y"), 50.0}, {QStringLiteral("deg"), 3.0},
                                     {QStringLiteral("markPx"), 60.0},
                                     {QStringLiteral("marks"), QJsonArray{QJsonObject{{QStringLiteral("x"), -32.5}, {QStringLiteral("y"), -18.5}},
                                                                          QJsonObject{{QStringLiteral("x"), -24.5}, {QStringLiteral("y"), -18.5}}}}});
            sol.cameras.insert(strTray, QJsonObject{{QStringLiteral("folder"), strRoot + QStringLiteral("/scene/") + strTray}, {QStringLiteral("loop"), true}});
            for (int k = 1; k <= 2; ++k) {
                AsmPosition pos;   // 20261013 ZJH 料 Mark k
                pos.strName = QStringLiteral("料%1").arg(k);
                pos.strCamera = strTray;
                pos.eRole = AsmRole::Part;
                pos.nPoint = k;
                def.vecPositions.push_back(pos);
            }
            def.sections.bPick = true;
        }
        def.stage = stage;                                                                                     // 20261011 ZJH Q4-T5 物理平台
        if (stage.eKind != quartz::align::StageKind::Xyd) def.platform.sign = quartz::align::AxisSign{1, 1, 1};   // 20261011 ZJH 逻辑轴向 +1
        def.motion.eKind = AsmMotionKind::Sim;
        def.motion.sim.scene = scene;
        def.motion.sim.nDelayMs = nSimDelayMs;                                   // 20261010 ZJH 评审 I1 / I3：运动耗时
        def.lstProducts = {QStringLiteral("品种1"), QStringLiteral("品种2")};   // 20261010 ZJH 评审 I2：两个品种（换品种的用例）
        if (bPlc) {
            def.plc.bEnabled = true;
            def.plc.strChannel = QStringLiteral("PLC1");
            def.plc.nBase = 100;
            def.plc.nPollMs = 5;
            sol.comm = QJsonObject{{QStringLiteral("channels"), QJsonArray{QJsonObject{
                {QStringLiteral("name"), QStringLiteral("PLC1")},
                {QStringLiteral("kind"), QStringLiteral("master")},
                {QStringLiteral("transport"), QJsonObject{{QStringLiteral("type"), QStringLiteral("tcpClient")}, {QStringLiteral("host"), QStringLiteral("127.0.0.1")},
                                                          {QStringLiteral("port"), static_cast<int>(nPlcPort)}, {QStringLiteral("connectTimeoutMs"), 1000}}},
                {QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), QStringLiteral("modbusTcp")}, {QStringLiteral("unitId"), 1}}},
                {QStringLiteral("requestTimeoutMs"), 800}, {QStringLiteral("reconnectIntervalMs"), 200}}}}};
        }
        // 20261010 ZJH 装配工位 + 位置工位（主干、位置工位都由生成器出）
        quartz::vision::StationDef st;
        st.strName = QStringLiteral("装配1");
        st.trigger = quartz::vision::TriggerMode::Software;
        storeAssemblyDef(&st, AssemblyDef());
        sol.stations.push_back(st);
        AsmTableChange chg;
        REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), def, &chg, &strErr), strErr.toStdString());
        REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &def, &strErr));
        // 20261010 ZJH 先把场景读出来，按参考图的几何给每个位置工位的 Mark 节点配模板（20261102 ZJH 第 3 刀：BV 区域模板换成形状匹配）
        AsmSceneRenderer sc;
        REQUIRE_MESSAGE(AsmSceneRenderer::fromJson(scene, strRoot, def.platform.sign, &sc, &strErr), strErr.toStdString());
        // 20261102 ZJH 第 3 刀：参考图先写出来——形状匹配在装参数时就训练，参考图不在就装不起来（BV 那份到跑时才训，没暴露）。
        // 仿真运动时组合根 prepare 会按同样的几何再写一遍；改成 PLC / 插件 / 机械手运动的用例没有这一步，靠这里
        REQUIRE_MESSAGE(sc.writeReferences(&strErr), strErr.toStdString());
        for (const AsmPosition& pos : def.vecPositions) {
            const bool bTarget = pos.eRole == AsmRole::Target;
            const bool bPart = pos.eRole == AsmRole::Part;   // 20261013 ZJH Q9c-T5 料按料盘的参考图配模板
            const QRectF r = bPart ? sc.trayMarkRect(pos.nPoint) : sc.markRect(pos.nPoint, bTarget);
            const quartz::align::Vec2 c = bPart ? sc.trayMarkCenterPx(pos.nPoint) : sc.markCenterPx(pos.nPoint, bTarget);
            const QString strRef = bPart ? sc.trayRefImagePath(pos.nPoint) : sc.refImagePath(pos.nPoint, bTarget);   // 20261102 ZJH 参考图
            quartz::vision::StationDef* pPos = sol.station(pos.strStation);
            REQUIRE(pPos != nullptr);
            quartz::vision::FlowNode* pMark = pPos->flow.node(pos.strMarkNode);   // 20261011 ZJH 按名字取（卡槽挂进来之后下标不一定是 1）
            REQUIRE(pMark != nullptr);
            REQUIRE(pMark->strType == QStringLiteral("ShapeMatch"));   // 20261102 ZJH 生成器出的就是形状匹配
            pMark->params = asmMarkShapeParams(strRef, r, c);   // 20261102 ZJH 报出的 row / col 是 Mark 中心
        }
    }

    // 20261010 ZJH 装起来、跑起来
    void start() {
        pSa = std::make_unique<quartz::app::SolutionAssembler>(registry);
        if (pMotionHost) pSa->setMotionHost(pMotionHost);   // 20261014 ZJH Q11b-T3 运动设备按品牌问它要函数表
        if (pIoHost) pSa->setIoHost(pIoHost);               // 20261018 ZJH Q13e-T4 IO 设备按品牌问它要函数表
        pAsm = std::make_unique<quartz::app::AssemblyAssembler>(pDir);
        pAsm->setDataRoot(strRoot);
        QString strErr;
        REQUIRE_MESSAGE(pAsm->prepare(sol, &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(pSa->build(sol, quartz::vision::SimCameraConfig(), &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(pAsm->build(sol, *pSa, &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(pSa->startAll(&strErr), strErr.toStdString());
        REQUIRE_MESSAGE(pAsm->start(&strErr), strErr.toStdString());
    }

    ~AsmImageRig() {
        if (pAsm) pAsm->beforeTeardown();
        if (pSa) pSa->stopAll();
        pAsm.reset();
        pSa.reset();
    }

    // 20261010 ZJH 发一个动作并等完成
    quartz::assembly::AsmCompletion fire(quartz::assembly::AsmAction eAction, int nMaxMs = 60000) {
        using namespace quartz::assembly;
        AsmTriggerHub* pHub = pAsm->hub(QStringLiteral("装配1"));
        REQUIRE(pHub != nullptr);
        QMutex m;
        bool bDone = false;
        AsmCompletion got;
        const int nId = pHub->addListener([&](const AsmCompletion& c) { QMutexLocker l(&m); got = c; bDone = true; });
        quint64 nReq = 0;
        AsmErr eErr = AsmErr::None;
        QString strMsg;
        REQUIRE_MESSAGE(pHub->fire(AsmRequest{eAction, AsmSource::Manual, -1, 7}, &nReq, &eErr, &strMsg), strMsg.toStdString());
        REQUIRE(asmWaitFor([&] { QMutexLocker l(&m); return bDone; }, nMaxMs));
        pHub->removeListener(nId);
        QMutexLocker l(&m);
        return got;
    }
};

}   // namespace quartz::test
