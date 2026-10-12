// 20261012 ZJH Q6-T7 精度体检的组合根接线，接图像级装配场景（虚拟场景按平台位姿出图 → 模拟相机 → 位置工位定位 → 仿真平台）真走一遍：
//   · 工位清单：装配工位按位置列对象，位置工位不单列成检测工位；适用性按运行时标定与运动判；
//   · 借中枢：借出期间动作回忙并点名「精度体检」，还了恢复；
//   · 第 2 / 4 / 7 / 8 步经真位置端口、真仿真平台：场景是按真几何自动标定的，所以偏心、线性误差都该接近 0——
//     这是转角正负号、平台增量 → 轴位、像素 → 平台三套约定对得上的端到端证据（任何一处符号反了，读数是毫米级）；
//   · 走位步结束平台回到起始轴位、中枢不忙；
//   · 重装（拆工位）时体检先停：作业线程收尾、走回起点、还中枢，装配组合根不用等满 3 秒
#include <doctest/doctest.h>
#include "AsmImageRig.h"
#include "AsmRuntime.h"
#include "PrecisionCheckJob.h"
#include "PrecisionWiring.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTemporaryDir>
#include <cmath>

using namespace quartz::ui;
using namespace quartz::vision::precision;

namespace {

// 20261012 ZJH 在工位表里找装配工位「装配1」里名字含 strPos 的对象
const PrecisionTarget* findTarget(const QVector<PrecisionStationEntry>& vec, const QString& strPos) {
    for (const PrecisionStationEntry& e : vec) {
        if (e.strName != QStringLiteral("装配1")) continue;
        for (const PrecisionTarget& t : e.vecTargets) {
            if (t.strLabel.startsWith(strPos)) return &t;
        }
    }
    return nullptr;
}

// 20261012 ZJH 当前轴位
quartz::align::Axis3 axisNow(quartz::test::AsmImageRig& rig) {
    quartz::align::Axis3 a;
    std::shared_ptr<quartz::assembly::AsmRuntime> pRt = rig.pAsm->runtime(QStringLiteral("装配1"));
    REQUIRE(pRt);
    REQUIRE(pRt->motion());
    QString strErr;
    REQUIRE(pRt->motion()->currentAxis(&a, &strErr));
    return a;
}

}   // namespace

TEST_CASE("Q6-T7 wiring on the image-level assembly rig: stations, context, borrow, steps 2/4/7/8 end to end") {
    quartz::test::AsmImageRig rig(2);
    rig.start();
    QTemporaryDir dirReports;
    quartz::app::PrecisionWiring wiring(*rig.pSa, rig.pAsm.get(), rig.sol, rig.strRoot, dirReports.path());
    // ---- 工位清单 ----
    const QVector<PrecisionStationEntry> vecSt = wiring.stations();
    int nAsm = 0, nInsp = 0;
    for (const PrecisionStationEntry& e : vecSt) {
        if (e.eKind == PrecisionStationKind::Assembly) ++nAsm;
        else ++nInsp;
    }
    CHECK(nAsm == 1);
    CHECK(nInsp == 0);   // 位置工位不单列
    const PrecisionTarget* pT = findTarget(vecSt, QStringLiteral("对象1"));
    REQUIRE(pT != nullptr);
    CHECK(pT->isAssembly());
    CHECK_FALSE(pT->strPosStation.isEmpty());
    // ---- 适用性 ----
    const PrecisionContext ctx = wiring.contextOf(*pT);
    CHECK(ctx.eKind == PrecisionStationKind::Assembly);
    CHECK(ctx.bHasMotion);
    CHECK(ctx.bHasCalib);       // 场景按真几何自动标定
    CHECK(ctx.bRequestable);
    CHECK(precisionApplicable(PrecisionStep::RotationCenter, ctx, nullptr));
    wiring.prepare();
    PrecisionHooks h = wiring.jobHooks();
    // ---- 借中枢：动作回忙并点名 ----
    QString strWhy;
    REQUIRE_MESSAGE(h.fnBorrow(QStringLiteral("装配1"), &strWhy), strWhy.toStdString());
    quartz::assembly::AsmTriggerHub* pHub = rig.pAsm->hub(QStringLiteral("装配1"));
    REQUIRE(pHub != nullptr);
    quint64 nReq = 0;
    quartz::assembly::AsmErr eErr = quartz::assembly::AsmErr::None;
    QString strMsg;
    CHECK_FALSE(pHub->fire(quartz::assembly::AsmRequest{quartz::assembly::AsmAction::Target, quartz::assembly::AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    CHECK(eErr == quartz::assembly::AsmErr::Busy);
    CHECK(strMsg.contains(QStringLiteral("精度体检")));
    h.fnGiveBack(QStringLiteral("装配1"));
    CHECK_FALSE(pHub->busy());
    // ---- 各步 ----
    const quartz::align::Axis3 axis0 = axisNow(rig);
    PrecisionRunner runner(h, PrecisionThresholds());
    std::atomic_bool bAbort{false};
    PrecisionParams p;
    p.nRepeat = 5;            // 2：仿真图确定，5 次够看口径
    p.nSettleMs = 0;          // 4：仿真平台没有抖
    p.dTurnDeg = 1.0;         // 7：粗定位模板按 0° 训练，转角取小
    p.nShotsPerAngle = 1;
    p.dStepUm = 100.0;        // 8：0.02 mm/px 的场景里 20 µm 只有 1 px，取大步看口径
    p.nSteps = 3;
    const PrecisionResult r2 = runner.run(PrecisionStep::StaticRepeat, *pT, p, bAbort);
    INFO("step2 " << r2.dValue << " " << r2.strDetail.toStdString());
    CHECK(r2.eStatus == PrecisionStatus::Pass);
    const PrecisionResult r4 = runner.run(PrecisionStep::MotionSettle, *pT, p, bAbort);
    INFO("step4 " << r4.dValue << " " << r4.strDetail.toStdString());
    REQUIRE(r4.eStatus != PrecisionStatus::Error);
    CHECK(r4.dValue < 3.0);
    // 20261012 ZJH 第 7 步：仿真的粗定位模板按 0° 训练，Mark 转 1° 后定位偏约 0.03 px，被「除以转角」放大到几十 µm
    //（实测 0.5° / 1° / 2° / 3° / 4° 读到 67.6 / 49.7 / 26.2 / 7.0 / 20.2 µm，没有固定偏移）——缺省阈值下会报「测不准」。
    // 这里只核约定：阈值放宽到 200 µm 让它给出读数，读数远小于符号反了时的毫米级
    PrecisionThresholds thrLoose;
    thrLoose.dEccentricityUm = 200.0;
    PrecisionRunner runnerLoose(h, thrLoose);
    const PrecisionResult r7 = runnerLoose.run(PrecisionStep::RotationCenter, *pT, p, bAbort);
    INFO("step7 " << r7.dValue << " " << r7.strDetail.toStdString());
    REQUIRE(r7.eStatus != PrecisionStatus::Error);
    // 20261012 ZJH 符号约定对得上：偏心是噪声 / 转角的量级（几十 µm 以内）；任何一处符号反了是毫米级
    CHECK(r7.dValue < 100.0);
    const PrecisionResult r8 = runner.run(PrecisionStep::StepLinearity, *pT, p, bAbort);
    INFO("step8 " << r8.dValue << " " << r8.strDetail.toStdString());
    REQUIRE(r8.eStatus != PrecisionStatus::Error);
    CHECK(r8.dValue < 10.0);   // 线性误差：方向反了是 200%
    // ---- 走位步结束：平台回起点、中枢不忙 ----
    const quartz::align::Axis3 axis1 = axisNow(rig);
    CHECK(axis1.dX == doctest::Approx(axis0.dX).epsilon(1e-9));
    CHECK(axis1.dY == doctest::Approx(axis0.dY).epsilon(1e-9));
    CHECK(axis1.dD == doctest::Approx(axis0.dD).epsilon(1e-9));
    CHECK_FALSE(pHub->busy());
    // ---- 第 6 步：自动标定没存逐点残差 → 说清楚 ----
    const PrecisionResult r6 = runner.run(PrecisionStep::HandEye, *pT, p, bAbort);
    CHECK(r6.eStatus == PrecisionStatus::Error);
    CHECK(r6.strDetail.contains(QStringLiteral("残差")));
}

TEST_CASE("Q6-T7 wiring: a rebuild stops a running check first (back to start, hub returned, no 3 s wait)") {
    quartz::test::AsmImageRig rig(2, false, 0, 40);   // 仿真平台每次运动 40 ms（造「体检在走位」）
    rig.start();
    QTemporaryDir dirReports;
    quartz::app::PrecisionWiring wiring(*rig.pSa, rig.pAsm.get(), rig.sol, rig.strRoot, dirReports.path());
    PrecisionCheckJob job;
    wiring.setStopper([&job] { job.abort(); job.waitIdle(); });
    const QVector<PrecisionStationEntry> vecSt = wiring.stations();
    const PrecisionTarget* pT = findTarget(vecSt, QStringLiteral("对象1"));
    REQUIRE(pT != nullptr);
    const quartz::align::Axis3 axis0 = axisNow(rig);
    // 20261012 ZJH 拆工位之后组合根查不到运行时了：先把它攥住（共享指针，运动输出跟着活）
    std::shared_ptr<quartz::assembly::AsmRuntime> pRt = rig.pAsm->runtime(QStringLiteral("装配1"));
    REQUIRE(pRt);
    wiring.prepare();
    PrecisionTask task;
    task.eStep = PrecisionStep::StepLinearity;
    task.target = *pT;
    task.params.dStepUm = 100.0;
    task.params.nSteps = 50;   // 走很多步：拆工位时一定还在走
    bool bDone = false;
    bool bAborted = false;
    PrecisionResult got;
    QString strErr;
    REQUIRE(job.start(wiring.jobHooks(), PrecisionThresholds(), {task}, [&](int, const PrecisionResult& r) { got = r; }, nullptr,
                      [&](bool b) { bDone = true; bAborted = b; }, &strErr));
    // 等它走起来
    REQUIRE(quartz::test::asmWaitFor([&] { return rig.pAsm->hub(QStringLiteral("装配1"))->busy(); }, 5000));
    QThread::msleep(200);
    QElapsedTimer t;
    t.start();
    rig.pSa->stopAll();   // 拆工位：体检先停（钩子键排在装配组合根之前）
    const qint64 nMs = t.elapsed();
    INFO("stopAll took " << nMs << " ms");
    CHECK(nMs < 2500);    // 不用等满装配组合根的 3 秒
    QElapsedTimer w;
    w.start();
    while (!bDone && w.elapsed() < 5000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    REQUIRE(bDone);
    CHECK(bAborted);
    CHECK(got.eStatus == PrecisionStatus::Error);
    quartz::align::Axis3 axis1;   // 仿真平台回到了起点
    REQUIRE(pRt->motion());
    REQUIRE(pRt->motion()->currentAxis(&axis1, &strErr));
    CHECK(axis1.dX == doctest::Approx(axis0.dX).epsilon(1e-9));
    CHECK(axis1.dY == doctest::Approx(axis0.dY).epsilon(1e-9));
}

// 20261012 ZJH Q6-T7 工位清单只读方案：IO 触发的检测工位带「要停线」提醒、软触发的不带；连续触发的照列但不收单次请求（说原因）
TEST_CASE("Q6-T7 wiring stations: IO-triggered inspection station carries the stop-the-line note") {
    quartz::vision::ToolRegistry registry;
    quartz::app::SolutionAssembler sa(registry);   // 不装：工位清单与适用性只读方案
    quartz::vision::Solution sol = quartz::vision::Solution::makeEmpty(QStringLiteral("precision-io"));
    for (auto [szName, eTrig] : {std::pair<const char*, quartz::vision::TriggerMode>{"IoSt", quartz::vision::TriggerMode::Io},
                                 {"SoftSt", quartz::vision::TriggerMode::Software},
                                 {"ContSt", quartz::vision::TriggerMode::Continuous}}) {
        quartz::vision::StationDef st;
        st.strName = QString::fromLatin1(szName);
        st.strExecutor = QStringLiteral("local");
        st.trigger = eTrig;
        sol.stations.push_back(st);
    }
    QTemporaryDir dir;
    quartz::app::PrecisionWiring wiring(sa, nullptr, sol, dir.path(), dir.path());
    const QVector<PrecisionStationEntry> vec = wiring.stations();
    REQUIRE(vec.size() == 3);
    QHash<QString, QString> mapNote;
    for (const PrecisionStationEntry& e : vec) {
        CHECK(e.eKind == PrecisionStationKind::Inspection);
        mapNote.insert(e.strName, e.strNote);
    }
    CHECK(mapNote.value(QStringLiteral("IoSt")).contains(QStringLiteral("停线")));
    CHECK(mapNote.value(QStringLiteral("SoftSt")).isEmpty());
    // 连续触发：照列，但不收单次请求（说原因）；软触发工位没装起来：说没在运行
    PrecisionTarget tCont;
    tCont.strStation = QStringLiteral("ContSt");
    const PrecisionContext cCont = wiring.contextOf(tCont);
    CHECK_FALSE(cCont.bRequestable);
    CHECK_FALSE(cCont.strTriggerWhy.isEmpty());
    PrecisionTarget tSoft;
    tSoft.strStation = QStringLiteral("SoftSt");
    const PrecisionContext cSoft = wiring.contextOf(tSoft);
    CHECK_FALSE(cSoft.bRequestable);
    CHECK(cSoft.strTriggerWhy.contains(QStringLiteral("没在运行")));
    // 资产目录：<配方根>/<资产前缀>/<工位>
    CHECK(wiring.assetsDirOf(QStringLiteral("IoSt")).endsWith(QStringLiteral("/IoSt")));
}
