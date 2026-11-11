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
#include "AsmSimStage.h"
#include "AlignStage.h"
#include "AsmSlots.h"
#include "CalibTable.h"
#include "CheckItem.h"
#include "ITool.h"
#include "PrecisionCheckJob.h"
#include "PrecisionWiring.h"
#include "ResultTable.h"
#include "StationRunner.h"
#include "ToolContext.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QMutex>
#include <QTemporaryDir>
#include <cmath>
#include <tuple>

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

// 20261012 ZJH Q6 评审 A-I3 / B-I4：残差探针——顶替拟合工具挂进卡槽，出 rms = 0.03；每跑一次记下（节点、看到的拍照阶段）
class RmsProbe : public quartz::abi::ITool {
public:
    struct Hit {
        QString strNode;   // 哪个节点
        int nPhase = -1;   // 看到的拍照阶段（没有 = −1）
    };
    static QMutex& mutex() { static QMutex s_m; return s_m; }
    static QVector<Hit>& hits() { static QVector<Hit> s_vec; return s_vec; }
    static QVector<Hit> snapshot() { QMutexLocker l(&mutex()); return hits(); }
    static void clear() { QMutexLocker l(&mutex()); hits().clear(); }

    QString typeName() const override { return QStringLiteral("Q6RmsProbe"); }
    QString displayName() const override { return QStringLiteral("残差探针"); }
    QString category() const override { return QStringLiteral("检测"); }
    const QVector<quartz::abi::ParamSpec>& paramSpecs() const override {
        static const QVector<quartz::abi::ParamSpec> s_vec = [] {
            quartz::abi::ParamSpec img;
            img.strKey = QStringLiteral("imageFrom");
            img.strLabel = QStringLiteral("输入图");
            img.type = quartz::abi::ParamType::Text;
            img.varDefault = QStringLiteral("图像源.image");
            return QVector<quartz::abi::ParamSpec>{img};
        }();
        return s_vec;
    }
    QVector<quartz::abi::FieldDesc> outputFields() const override {
        quartz::abi::FieldDesc fRms;
        fRms.strName = QStringLiteral("rms");
        fRms.strDisplay = QStringLiteral("拟合残差 RMS");
        fRms.nType = QMetaType::Double;
        quartz::abi::FieldDesc fOk;
        fOk.strName = QLatin1String(quartz::abi::kFieldOk);
        fOk.strDisplay = QStringLiteral("通过");
        fOk.nType = QMetaType::Bool;
        return {fRms, fOk};
    }
    bool applyParams(const quartz::abi::ParamSet& params, QString* pErr) override {
        quartz::abi::ParamSet checked = params;
        return quartz::abi::ParamSet::validate(paramSpecs(), checked, pErr);
    }
    quartz::abi::ToolStatus run(quartz::abi::ToolContext& ctx) override {
        quartz::abi::ResultTable& t = ctx.table();
        const QVariantList lstPhase = t.scalar(quartz::abi::ResultTable::keyOf(quartz::assembly::slotnode::kShotPhase, QStringLiteral("phase")));
        {
            QMutexLocker l(&mutex());
            hits() << Hit{ctx.strNode, lstPhase.isEmpty() ? -1 : lstPhase.first().toInt()};
        }
        t.setScalar(ctx.strNode, QStringLiteral("rms"), {0.03});
        t.setScalar(ctx.strNode, QLatin1String(quartz::abi::kFieldOk), {true});
        return quartz::abi::ToolStatus::Ok;
    }
    void save(QJsonObject&) const override {}
    void load(const QJsonObject&) override {}
};

// 20261012 ZJH 对象 1 上的一个影响回复卡槽（探针）
quartz::assembly::AsmSlot probeSlot(const QString& strName, int nStage) {
    quartz::assembly::AsmSlot s;
    s.strName = strName;
    s.nStage = nStage;
    s.strPosition = QStringLiteral("对象1");
    s.strToolType = QStringLiteral("Q6RmsProbe");
    s.eMode = quartz::assembly::AsmSlotMode::Affect;
    return s;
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

TEST_CASE("Q6-T7 wiring on the image-level assembly rig: stations, context, borrow, steps 2/4/6/7/8 end to end") {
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
    CHECK(ctx.bMarkMoves);             // 20261012 ZJH 评审 B-S1：对象位置、相机固定——Mark 随平台走
    CHECK_FALSE(ctx.bCalibResidual);   // 20261012 ZJH 评审 A-M7：场景的自动标定没存逐点残差
    const PrecisionTarget* pTgt = findTarget(vecSt, QStringLiteral("目标1"));
    REQUIRE(pTgt != nullptr);
    const PrecisionContext ctxTgt = wiring.contextOf(*pTgt);
    CHECK_FALSE(ctxTgt.bMarkMoves);    // 20261012 ZJH 目标 Mark 不随平台：走位三步不适用、点名改选对象位置
    QString strWhyTgt;
    CHECK_FALSE(precisionApplicable(PrecisionStep::StepLinearity, ctxTgt, &strWhyTgt));
    CHECK(strWhyTgt.contains(QStringLiteral("对象位置")));
    CHECK(precisionApplicable(PrecisionStep::StaticRepeat, ctxTgt, nullptr));   // 不走位的照样能测
    wiring.prepare();
    PrecisionHooks h = wiring.jobHooks();
    CHECK_FALSE(h.fnContext);   // 20261012 ZJH 评审 B-M13：作业钩子不带读方案的钩子（只在界面线程调）
    CHECK_FALSE(h.fnResidualKeys);
    CHECK_FALSE(h.fnGoldenDir);
    h.fnContext = [&wiring](const PrecisionTarget& tt) { return wiring.contextOf(tt); };   // 本用例同步跑在界面线程上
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
    // ---- 第 6 步（20261012 ZJH Q9b-T5）：对象位置能走位——九宫格反向验证，步长按标定附带的图幅自动取；
    // 场景的标定按真几何，跟着平台走的 Mark 在平台坐标里几乎不动 ----
    const PrecisionResult r6 = runner.run(PrecisionStep::HandEye, *pT, p, bAbort);
    INFO("step6 " << r6.dValue << " " << r6.strDetail.toStdString());
    REQUIRE(r6.eStatus != PrecisionStatus::Error);
    CHECK(r6.dValue < 10.0);
    CHECK(r6.strDetail.contains(QStringLiteral("视野")));
    const quartz::align::Axis3 axis2 = axisNow(rig);   // 20261012 ZJH 走完回起点
    CHECK(axis2.dX == doctest::Approx(axis0.dX).epsilon(1e-9));
    CHECK(axis2.dY == doctest::Approx(axis0.dY).epsilon(1e-9));
    CHECK_FALSE(pHub->busy());
    // 20261012 ZJH 目标位置 Mark 不随平台：照旧读残差——自动标定没存逐点残差 → 不适用并说清楚（评审 A-M7：开跑前就判）
    const PrecisionResult r6t = runner.run(PrecisionStep::HandEye, *pTgt, p, bAbort);
    CHECK(r6t.eStatus == PrecisionStatus::NotApplicable);
    CHECK(r6t.strDetail.contains(QStringLiteral("残差")));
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
    // 20261012 ZJH 评审 B-T4：重装之后再跑一次——prepare 复位「正在拆」、重拍快照（同界面上换方案后再进体检页）
    REQUIRE_MESSAGE(rig.pAsm->prepare(rig.sol, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(rig.pSa->build(rig.sol, quartz::vision::SimCameraConfig(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(rig.pAsm->build(rig.sol, *rig.pSa, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(rig.pSa->startAll(&strErr), strErr.toStdString());
    REQUIRE_MESSAGE(rig.pAsm->start(&strErr), strErr.toStdString());
    wiring.prepare();
    PrecisionRunner runnerAgain(wiring.jobHooks(), PrecisionThresholds());
    std::atomic_bool bAbortAgain{false};
    PrecisionParams pAgain;
    pAgain.nRepeat = 3;
    const PrecisionResult rAgain = runnerAgain.run(PrecisionStep::StaticRepeat, *pT, pAgain, bAbortAgain);
    INFO("after rebuild: " << rAgain.strDetail.toStdString());
    CHECK(rAgain.eStatus == PrecisionStatus::Pass);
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
    CHECK(mapNote.value(QStringLiteral("SoftSt")).contains(QStringLiteral("软触发")));   // 20261012 ZJH 评审 B-M11：软触发也会和生产触发抢
    CHECK(mapNote.value(QStringLiteral("ContSt")).isEmpty());                          // 连续触发不收单次请求：不提醒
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

// 20261012 ZJH Q6 评审 A-I3 / B-I4：装配位置的第 3 步经位置端口拍——卡槽里的拟合工具按自己的阶段过门（来料预检按拍对象、贴后质检按复检），
// 残差经端口带回；拍 Mark 的几步按标定走位拍、卡槽一个都不跑；诊断拍照不进位置工位的统计；整步借中枢、还中枢
TEST_CASE("Q6R-A wiring step 3 on an assembly position: shot phase per slot stage, residuals back through the port") {
    RmsProbe::clear();
    quartz::test::AsmImageRig rig(1);
    QString strErr;
    REQUIRE(rig.registry.registerTool(QStringLiteral("Q6RmsProbe"), [] { return std::unique_ptr<quartz::abi::ITool>(new RmsProbe); }, &strErr));
    quartz::assembly::AsmSlotChange chg;
    REQUIRE_MESSAGE(quartz::assembly::applySlotTable(&rig.sol, QStringLiteral("装配1"),
                                                     {probeSlot(QStringLiteral("来料拟合"), 1), probeSlot(QStringLiteral("质检拟合"), 4)}, &chg, &strErr),
                    strErr.toStdString());
    REQUIRE(quartz::assembly::assemblyDefOf(*rig.sol.station(QStringLiteral("装配1")), &rig.def, &strErr));
    rig.start();
    QTemporaryDir dirReports;
    quartz::app::PrecisionWiring wiring(*rig.pSa, rig.pAsm.get(), rig.sol, rig.strRoot, dirReports.path());
    const QVector<PrecisionStationEntry> vecSt = wiring.stations();
    const PrecisionTarget* pT = findTarget(vecSt, QStringLiteral("对象1"));
    REQUIRE(pT != nullptr);
    wiring.prepare();
    PrecisionHooks h = wiring.jobHooks();
    quartz::vision::StationRunner* pPosRunner = rig.pSa->runner(pT->strPosStation);
    REQUIRE(pPosRunner != nullptr);
    const quint64 nRuns0 = pPosRunner->stats().nRuns;
    // ---- 一次调用：来料预检的那一拍按拍对象、贴后质检的那一拍按复检；两个残差都带回来 ----
    QVariantMap map;
    REQUIRE_MESSAGE(h.fnSnapDiagRun(*pT, {QStringLiteral("来料拟合"), QStringLiteral("质检拟合")}, &map, &strErr), strErr.toStdString());
    CHECK(map.value(QStringLiteral("来料拟合.rms")).toDouble() == doctest::Approx(0.03));
    CHECK(map.value(QStringLiteral("质检拟合.rms")).toDouble() == doctest::Approx(0.03));
    const QVector<RmsProbe::Hit> vecHits = RmsProbe::snapshot();
    REQUIRE(vecHits.size() == 2);   // 各跑一次：门关着的那一拍不跑
    for (const RmsProbe::Hit& hit : vecHits) {
        INFO(hit.strNode.toStdString() << " phase " << hit.nPhase);
        if (hit.strNode == QStringLiteral("来料拟合")) CHECK(hit.nPhase == static_cast<int>(quartz::assembly::AsmShot::Object));
        else CHECK(hit.nPhase == static_cast<int>(quartz::assembly::AsmShot::Recheck));
    }
    CHECK(pPosRunner->stats().nRuns == nRuns0);   // 诊断：位置工位不计数
    // ---- 拍 Mark（第 2 / 4 / 7 / 8 步）：按标定走位拍，卡槽一个都不跑 ----
    RmsProbe::clear();
    PrecisionMarkShot shot;
    REQUIRE_MESSAGE(h.fnSnapMark(*pT, &shot, &strErr), strErr.toStdString());
    CHECK(RmsProbe::snapshot().isEmpty());
    // ---- 第 3 步整步（残差键换成探针的：接线只认拟合直线 / 找圆）----
    h.fnResidualKeys = [](const QString&) { return QStringList{QStringLiteral("来料拟合.rms"), QStringLiteral("质检拟合.rms")}; };
    PrecisionRunner runner(h, PrecisionThresholds());
    std::atomic_bool bAbort{false};
    const PrecisionResult r3 = runner.run(PrecisionStep::FeatureFit, *pT, PrecisionParams(), bAbort);
    INFO(r3.strDetail.toStdString());
    CHECK(r3.eStatus == PrecisionStatus::Pass);
    CHECK(r3.dValue == doctest::Approx(0.03));
    CHECK(r3.lstData.size() == 2);   // 两个残差都出了数（直接诊断运行位置工位时贴后质检那个被门挡掉、只剩「没出数」）
    for (const QString& strLine : r3.lstData) CHECK_FALSE(strLine.contains(QStringLiteral("没出数")));
    CHECK_FALSE(rig.pAsm->hub(QStringLiteral("装配1"))->busy());   // 借了又还
    CHECK(pPosRunner->stats().nRuns == nRuns0);
}

// 20261013 ZJH Q9c-T6 裁定 Q9c-R12 / R17：料位置能挂来料预检卡槽；第 3 步的诊断拍对料按「拾取」下发拍照阶段（生产里料只在拾取段拍），料不随平台
TEST_CASE("Q9c-T6 wiring step 3 on a part position: the incoming slot sees the pick shot phase; the part does not ride the platform") {
    RmsProbe::clear();
    quartz::test::AsmImageRig rig(1, false, 0, 0, quartz::align::StageParam{}, true);
    QString strErr;
    REQUIRE(rig.registry.registerTool(QStringLiteral("Q6RmsProbe"), [] { return std::unique_ptr<quartz::abi::ITool>(new RmsProbe); }, &strErr));
    quartz::assembly::AsmSlot slot = probeSlot(QStringLiteral("料拟合"), 1);
    slot.strPosition = QStringLiteral("料1");
    quartz::assembly::AsmSlotChange chg;
    REQUIRE_MESSAGE(quartz::assembly::applySlotTable(&rig.sol, QStringLiteral("装配1"), {slot}, &chg, &strErr), strErr.toStdString());
    REQUIRE(quartz::assembly::assemblyDefOf(*rig.sol.station(QStringLiteral("装配1")), &rig.def, &strErr));
    rig.start();
    QTemporaryDir dirReports;
    quartz::app::PrecisionWiring wiring(*rig.pSa, rig.pAsm.get(), rig.sol, rig.strRoot, dirReports.path());
    const QVector<PrecisionStationEntry> vecSt = wiring.stations();
    const PrecisionTarget* pT = findTarget(vecSt, QStringLiteral("料1"));
    REQUIRE(pT != nullptr);
    CHECK_FALSE(wiring.contextOf(*pT).bMarkMoves);   // 20261013 ZJH 料在世界里固定
    wiring.prepare();
    PrecisionHooks h = wiring.jobHooks();
    QVariantMap map;
    REQUIRE_MESSAGE(h.fnSnapDiagRun(*pT, {QStringLiteral("料拟合")}, &map, &strErr), strErr.toStdString());
    const QVector<RmsProbe::Hit> vecHits = RmsProbe::snapshot();
    REQUIRE(vecHits.size() == 1);
    CHECK(vecHits.at(0).nPhase == static_cast<int>(quartz::assembly::AsmShot::Pick));
    CHECK(map.value(QStringLiteral("料拟合.rms")).toDouble() == doctest::Approx(0.03));
}

// 20261012 ZJH Q6 评审 A-I2 / A-M7：残差键只读拟合直线 / 找圆的 rms（卡尺阵列、停用的不读）；检测工位的适用性——
// 比例标定没有残差、编码棋盘格不是 HALCON 板、HALCON 板照常；标定文件读不出来的不冒充「没存残差」（留给第 6 步报读失败）
TEST_CASE("Q6R-A wiring residual keys and inspection calibration context") {
    quartz::vision::ToolRegistry registry;
    quartz::app::SolutionAssembler sa(registry);   // 不装：残差键与适用性只读方案
    quartz::vision::Solution sol = quartz::vision::Solution::makeEmpty(QStringLiteral("precision-keys"));
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    QString strErr;
    // ---- 四份标定：比例、编码棋盘格、HALCON 板、不存在 ----
    quartz::vision::CalibPlateData plate;
    plate.strCameraType = QStringLiteral("area_scan_division");
    plate.vecCamPar = {0.008, -1000.0, 7.4e-6, 7.4e-6, 326.0, 247.0, 652.0, 494.0};
    plate.vecPose = {0.0, 0.0, 0.3, 0.0, 0.0, 0.0, 0.0};
    plate.nImageWidth = 652;
    plate.nImageHeight = 494;
    plate.nPoseCount = 12;
    quartz::vision::CalibResidual res;
    res.nCount = 12;
    res.dRmsMm = 0.002;
    res.dMaxMm = 0.004;
    const QString strScale = dir.filePath(QStringLiteral("scale.calib.json"));
    const QString strCoded = dir.filePath(QStringLiteral("coded.calib.json"));
    const QString strHalcon = dir.filePath(QStringLiteral("halcon.calib.json"));
    const QString strBoth = dir.filePath(QStringLiteral("both.calib.json"));   // 20261111 ZJH 两层共存：内参层（带残差）+ 映射层（比例，没有残差）
    {
        quartz::vision::CalibTable tab;
        REQUIRE(tab.setScale(0.01, &strErr));
        REQUIRE(tab.save(strScale, &strErr));
    }
    {
        quartz::vision::CalibTable tab;
        plate.strPlateDescr = QStringLiteral("DataMatrix 编码棋盘格，格距 2 mm");
        REQUIRE_MESSAGE(tab.setPlate(plate, &strErr), strErr.toStdString());
        tab.setIntrinsicsResidual(res);
        REQUIRE(tab.save(strCoded, &strErr));
    }
    {
        quartz::vision::CalibTable tab;
        plate.strPlateDescr = QStringLiteral("caltab_650um.descr");
        REQUIRE(tab.setPlate(plate, &strErr));
        tab.setIntrinsicsResidual(res);
        REQUIRE(tab.save(strHalcon, &strErr));
    }
    {
        quartz::vision::CalibTable tab;
        plate.strPlateDescr = QStringLiteral("caltab_650um.descr");
        REQUIRE(tab.setPlate(plate, &strErr));
        tab.setIntrinsicsResidual(res);
        REQUIRE(tab.setScaleXY(0.05, 0.02, &strErr));
        REQUIRE(tab.save(strBoth, &strErr));
    }
    const QStringList lstNames = {QStringLiteral("Scale"), QStringLiteral("Coded"), QStringLiteral("Halcon"), QStringLiteral("Missing"), QStringLiteral("Both")};
    const QStringList lstFiles = {strScale, strCoded, strHalcon, dir.filePath(QStringLiteral("no_such.calib.json")), strBoth};
    for (int i = 0; i < lstNames.size(); ++i) {
        quartz::vision::StationDef st;
        st.strName = lstNames.at(i);
        st.strExecutor = QStringLiteral("local");
        st.trigger = quartz::vision::TriggerMode::Software;
        st.strCalibration = lstFiles.at(i);
        if (i == 0) {   // 第一个工位的流程：拟合直线、找圆、卡尺阵列、停用的拟合直线
            for (auto [szName, szType, bOn] : {std::tuple<const char*, const char*, bool>{"L1", "FitLine", true}, {"C1", "FindCircle", true},
                                               {"K1", "CaliperArray", true}, {"L2", "FitLine", false}}) {
                quartz::vision::FlowNode n;
                n.strName = QString::fromLatin1(szName);
                n.strType = QString::fromLatin1(szType);
                n.bEnabled = bOn;
                st.flow.nodes.push_back(n);
            }
        }
        sol.stations.push_back(st);
    }
    quartz::app::PrecisionWiring wiring(sa, nullptr, sol, dir.path(), dir.path());
    CHECK(wiring.residualKeysOf(QStringLiteral("Scale")) == QStringList{QStringLiteral("L1.rms"), QStringLiteral("C1.rms")});
    const auto ctxOf = [&wiring](const QString& s) {
        PrecisionTarget t;
        t.strStation = s;
        return wiring.contextOf(t);
    };
    const PrecisionContext cScale = ctxOf(QStringLiteral("Scale"));
    CHECK(cScale.bHasCalib);
    CHECK_FALSE(cScale.bPlateCalib);
    CHECK_FALSE(cScale.bCalibResidual);   // 比例标定只有一个比例
    QString strWhy;
    CHECK_FALSE(precisionApplicable(PrecisionStep::HandEye, cScale, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("残差")));
    // 20261012 ZJH 这几个工位没装起来（不收单次请求）：第 5 步要拍新帧，判适用性时把「收请求」放开、只看标定那几条
    PrecisionContext cCoded = ctxOf(QStringLiteral("Coded"));
    CHECK(cCoded.bPlateCalib);
    CHECK_FALSE(cCoded.bPlateHalcon);     // 编码棋盘格
    CHECK(cCoded.bCalibResidual);
    cCoded.bRequestable = true;
    CHECK_FALSE(precisionApplicable(PrecisionStep::Intrinsics, cCoded, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("编码棋盘格")));
    PrecisionContext cHalcon = ctxOf(QStringLiteral("Halcon"));
    CHECK(cHalcon.bPlateCalib);
    CHECK(cHalcon.bPlateHalcon);
    CHECK(cHalcon.bCalibResidual);
    cHalcon.bRequestable = true;
    CHECK(precisionApplicable(PrecisionStep::Intrinsics, cHalcon, nullptr));
    const PrecisionContext cMissing = ctxOf(QStringLiteral("Missing"));
    CHECK(cMissing.bHasCalib);
    CHECK_FALSE(cMissing.bPlateCalib);
    CHECK(cMissing.bCalibResidual);       // 读不出来：不冒充「没存残差」
    // 20261111 ZJH 两层共存：有内参层就是板标定方式（不论还有映射层），残差看内参层的（映射层是比例、没有残差也不能说成没存）
    {   // 20261111 ZJH 评审 I2 / T6：页面适用性与作业线程取数共用 precisionResidualOf——两层都有（内参 + 比例）取内参层的残差、来源写 plate
        quartz::vision::CalibTable bothTab;
        REQUIRE(bothTab.load(strBoth, &strErr));
        QString strSrc;
        const quartz::vision::CalibResidual& rr = quartz::app::precisionResidualOf(bothTab, &strSrc);
        CHECK(rr.valid());
        CHECK(rr.nCount == 12);
        CHECK(rr.dRmsMm == doctest::Approx(0.002).epsilon(1e-9));
        CHECK(strSrc == QStringLiteral("plate"));
        quartz::vision::CalibTable mapOnly;
        QVector<quartz::vision::CalibPointPair> vecP = {{0, 0, 0, 0}, {0, 100, 1, 0}, {100, 0, 0, 1}, {100, 100, 1, 1}};
        REQUIRE(mapOnly.setNPoint(vecP, false, &strErr));
        CHECK(quartz::app::precisionResidualOf(mapOnly, &strSrc).valid());   // 只有映射层：取九点自己的残差
        CHECK(strSrc == QStringLiteral("nPoint"));
    }
    const PrecisionContext cBoth = ctxOf(QStringLiteral("Both"));
    CHECK(cBoth.bHasCalib);
    CHECK(cBoth.bPlateCalib);
    CHECK(cBoth.bPlateHalcon);
    CHECK(cBoth.bCalibResidual);
}

// 20261012 ZJH Q6 评审 B-S2：走位前核装配工位的单次移动防撞限位（缺省 ±5 mm / ±5°）——超了一下都不走、平台不动、中枢还了；
// 走位钩子自己也拒超限的那一下（回起点那一下照走）
TEST_CASE("Q6R-B wiring: moves beyond the anti-collision limits are refused before anything moves") {
    quartz::test::AsmImageRig rig(2);
    rig.start();
    QTemporaryDir dirReports;
    quartz::app::PrecisionWiring wiring(*rig.pSa, rig.pAsm.get(), rig.sol, rig.strRoot, dirReports.path());
    const QVector<PrecisionStationEntry> vecSt = wiring.stations();   // 存住：对象指针指进这张表
    const PrecisionTarget* pT = findTarget(vecSt, QStringLiteral("对象1"));
    REQUIRE(pT != nullptr);
    wiring.prepare();
    PrecisionHooks h = wiring.jobHooks();
    const quartz::align::Axis3 axis0 = axisNow(rig);
    PrecisionRunner runner(h, PrecisionThresholds());
    std::atomic_bool bAbort{false};
    PrecisionParams p;
    p.dStepUm = 1000.0;   // 1 mm × 10 步 = 10 mm，超 ±5 mm
    p.nSteps = 10;
    const PrecisionResult r8 = runner.run(PrecisionStep::StepLinearity, *pT, p, bAbort);
    INFO(r8.strDetail.toStdString());
    CHECK(r8.eStatus == PrecisionStatus::Error);
    CHECK(r8.strDetail.contains(QStringLiteral("限位")));
    CHECK(r8.strDetail.contains(QStringLiteral("步长或步数")));
    const quartz::align::Axis3 axis1 = axisNow(rig);
    CHECK(axis1.dX == doctest::Approx(axis0.dX).epsilon(1e-12));
    CHECK(axis1.dY == doctest::Approx(axis0.dY).epsilon(1e-12));
    CHECK_FALSE(rig.pAsm->hub(QStringLiteral("装配1"))->busy());
    // 走位钩子自己也拒；回起点那一下照走
    QString strErr;
    CHECK_FALSE(h.fnMovePlatform(QStringLiteral("装配1"), axis0, 6.0, 0.0, 0.0, &strErr));
    CHECK(strErr.contains(QStringLiteral("限位")));
    CHECK(h.fnMovePlatform(QStringLiteral("装配1"), axis0, 0.0, 0.0, 0.0, &strErr));
}

// 20261012 ZJH Q6 评审 B-T4：物理平台（UVW 四轴）——第 7 / 8 步经平台换算照样读出近 0（约定对得上）；
// 转角超出平台允许的（这里限 2°、要转 3°）在动之前就拒、点名平台转不到
TEST_CASE("Q6R-B wiring on a UVW stage: steps 7 and 8 read small; a turn beyond the stage's reach is refused before moving") {
    quartz::align::StageParam stage;
    stage.eKind = quartz::align::StageKind::Uvw;
    stage.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y1Y2);
    stage.uvw.dMaxDeg = 2.0;
    quartz::test::AsmImageRig rig(2, false, 0, 0, stage);
    rig.start();
    QTemporaryDir dirReports;
    quartz::app::PrecisionWiring wiring(*rig.pSa, rig.pAsm.get(), rig.sol, rig.strRoot, dirReports.path());
    const QVector<PrecisionStationEntry> vecSt = wiring.stations();   // 存住：对象指针指进这张表
    const PrecisionTarget* pT = findTarget(vecSt, QStringLiteral("对象1"));
    REQUIRE(pT != nullptr);
    wiring.prepare();
    PrecisionHooks h = wiring.jobHooks();
    std::atomic_bool bAbort{false};
    PrecisionParams p;
    p.dTurnDeg = 1.0;
    p.nShotsPerAngle = 1;
    p.dStepUm = 100.0;
    p.nSteps = 3;
    PrecisionThresholds thrLoose;   // 同 XYD 端到端：只核约定（符号反了是毫米级）
    thrLoose.dEccentricityUm = 200.0;
    PrecisionRunner runner(h, thrLoose);
    const PrecisionResult r8 = runner.run(PrecisionStep::StepLinearity, *pT, p, bAbort);
    INFO("step8 " << r8.dValue << " " << r8.strDetail.toStdString());
    REQUIRE(r8.eStatus != PrecisionStatus::Error);
    CHECK(r8.dValue < 10.0);
    const PrecisionResult r7 = runner.run(PrecisionStep::RotationCenter, *pT, p, bAbort);
    INFO("step7 " << r7.dValue << " " << r7.strDetail.toStdString());
    REQUIRE(r7.eStatus != PrecisionStatus::Error);
    CHECK(r7.dValue < 100.0);
    // 转 3°：平台只许 ±2°——动之前就拒
    const quartz::align::Axis3 axis0 = axisNow(rig);
    p.dTurnDeg = 3.0;
    const PrecisionResult rFar = runner.run(PrecisionStep::RotationCenter, *pT, p, bAbort);
    INFO("far " << rFar.strDetail.toStdString());
    CHECK(rFar.eStatus == PrecisionStatus::Error);
    CHECK(rFar.strDetail.contains(QStringLiteral("转角调小")));
    const quartz::align::Axis3 axis1 = axisNow(rig);
    CHECK(axis1.dD == doctest::Approx(axis0.dD).epsilon(1e-12));
    // ---- 20261012 ZJH 读轴位失败（四轴读数矛盾）：拍 Mark 照样给像素，平台坐标不给、说原因（第 2 步只要像素）----
    std::shared_ptr<quartz::assembly::AsmSimStage> pSim = rig.pAsm->simStage(QStringLiteral("装配1"));
    REQUIRE(pSim != nullptr);
    const quartz::align::AxisVec axesOk = pSim->axes();
    REQUIRE(axesOk.nCount == 4);
    quartz::align::AxisVec axesBad = axesOk;
    axesBad.arrV[3] += 1.0;   // 第 4 根比其余三根推出的多 1 mm：四轴矛盾（门限 0.05 mm）；直接摆、不重画场景
    pSim->setAxes(axesBad);
    PrecisionMarkShot shot;
    QString strShotErr;
    const bool bShot = h.fnSnapMark(*pT, &shot, &strShotErr);
    pSim->setAxes(axesOk);   // 先摆回来再判（判失败也不留下坏读数）
    REQUIRE_MESSAGE(bShot, strShotErr.toStdString());
    CHECK_FALSE(shot.bPlat);
    CHECK(shot.strPlatWhy.contains(QStringLiteral("读当前轴位失败")));
}

// 20261012 ZJH Q6 评审 B-M1 / B-M11 / B-T4：装配段读不出来的装配工位及其名下工位都不列成检测工位；
// 软触发工位与共用相机的工位带停线提醒（20261102 ZJH 决定 U2 删 BV：「对位引擎独占的工位」那一支随 setEngineOwnedStations 删除）
TEST_CASE("Q6R-B wiring stations: broken assembly stations not listed; soft-trigger and shared-camera notes") {
    quartz::vision::ToolRegistry registry;
    quartz::app::SolutionAssembler sa(registry);
    quartz::vision::Solution sol = quartz::vision::Solution::makeEmpty(QStringLiteral("precision-stations"));
    const auto fnSt = [](const QString& strName, quartz::vision::TriggerMode eTrig, const QString& strCam) {
        quartz::vision::StationDef st;
        st.strName = strName;
        st.strExecutor = QStringLiteral("local");
        st.trigger = eTrig;
        if (!strCam.isEmpty()) st.lstCameras << strCam;
        return st;
    };
    quartz::vision::StationDef stBroken = fnSt(QStringLiteral("AsmBroken"), quartz::vision::TriggerMode::Software, QString());
    stBroken.extra.insert(QStringLiteral("assembly"), QJsonObject{{QStringLiteral("limits"), QJsonObject{{QStringLiteral("maxX"), QStringLiteral("bad")}}}});
    sol.stations.push_back(stBroken);
    sol.stations.push_back(fnSt(QStringLiteral("AsmBroken·P1"), quartz::vision::TriggerMode::Software, QStringLiteral("CamB")));
    sol.stations.push_back(fnSt(QStringLiteral("Soft1"), quartz::vision::TriggerMode::Software, QStringLiteral("CamA")));
    sol.stations.push_back(fnSt(QStringLiteral("Soft2"), quartz::vision::TriggerMode::Software, QStringLiteral("CamA")));
    QTemporaryDir dir;
    quartz::app::PrecisionWiring wiring(sa, nullptr, sol, dir.path(), dir.path());
    QStringList lstNames;
    QHash<QString, QString> mapNote;
    for (const PrecisionStationEntry& e : wiring.stations()) {
        lstNames << e.strName;
        mapNote.insert(e.strName, e.strNote);
    }
    CHECK(lstNames == QStringList{QStringLiteral("Soft1"), QStringLiteral("Soft2")});
    CHECK(mapNote.value(QStringLiteral("Soft1")).contains(QStringLiteral("软触发")));
    CHECK(mapNote.value(QStringLiteral("Soft1")).contains(QStringLiteral("Soft2")));   // 共用相机 CamA
    CHECK(mapNote.value(QStringLiteral("Soft2")).contains(QStringLiteral("Soft1")));
}

// ============================================================================
// 20261012 ZJH Q9b-T5 标定点位置（设计 docs/superpowers/specs/2026-10-12-quartz-q9b-handeye-design.md §1.1、§1.4）
// ============================================================================

namespace {

// 20261012 ZJH 往图像级场景里加一个标定点（相机 strCamera；Mark 节点抄位置 strLike 的粗定位模板——拍的是同一颗跟着平台走的 Mark）；start 之前调
void addCalibPoint(quartz::test::AsmImageRig& rig, const QString& strName, const QString& strCamera, const QString& strLike) {
    using namespace quartz::assembly;
    AssemblyDef d = rig.def;   // 20261012 ZJH 改一份再整表套用
    AsmPosition c;
    c.strName = strName;
    c.strCamera = strCamera;
    c.eRole = AsmRole::Calib;
    c.nPoint = 0;
    d.vecPositions.push_back(c);
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(applyPositionTable(&rig.sol, QStringLiteral("装配1"), d, &chg, &strErr), strErr.toStdString());
    REQUIRE(assemblyDefOf(*rig.sol.station(QStringLiteral("装配1")), &rig.def, &strErr));
    const AsmPosition* pLike = nullptr;   // 20261012 ZJH 抄谁的模板
    const AsmPosition* pNew = nullptr;    // 20261012 ZJH 新加的标定点
    for (const AsmPosition& p : rig.def.vecPositions) {
        if (p.strName == strLike) pLike = &p;
        if (p.strName == strName) pNew = &p;
    }
    REQUIRE(pLike != nullptr);
    REQUIRE(pNew != nullptr);
    quartz::vision::FlowNode* pLikeMark = rig.sol.station(pLike->strStation)->flow.node(pLike->strMarkNode);
    quartz::vision::FlowNode* pNewMark = rig.sol.station(pNew->strStation)->flow.node(pNew->strMarkNode);
    REQUIRE(pLikeMark != nullptr);
    REQUIRE(pNewMark != nullptr);
    pNewMark->params = pLikeMark->params;
}

}   // namespace

TEST_CASE("Q9b-T5 wiring: a calib point position rides the platform and uses its camera's production calibration (object) for context, residual, field of view and platform coordinates; step 6 walks on it") {
    quartz::test::AsmImageRig rig(2);
    addCalibPoint(rig, QStringLiteral("标定1"), QStringLiteral("相机1"), QStringLiteral("对象1"));
    rig.start();
    // 20261012 ZJH 相机1 的对象那份带上残差；目标那份作废——按用途取错了（标定点当成目标）就看得出来
    std::shared_ptr<quartz::assembly::AsmRuntime> pRt = rig.pAsm->runtime(QStringLiteral("装配1"));
    REQUIRE(pRt);
    quartz::align::CalibInfo obj;
    REQUIRE(pRt->calib().calibFor(QStringLiteral("相机1"), quartz::assembly::AsmRole::Object, &obj));
    quartz::assembly::AsmCalibExtra ex;
    pRt->calib().extraFor(QStringLiteral("相机1"), quartz::assembly::AsmRole::Object, &ex);
    ex.vecResidual = {0.001, 0.002, 0.003};
    ex.dMaxResidual = 0.003;
    pRt->calib().setCalibFor(QStringLiteral("相机1"), quartz::assembly::AsmRole::Object, obj, ex);
    pRt->calib().setCalibFor(QStringLiteral("相机1"), quartz::assembly::AsmRole::Target, quartz::align::CalibInfo());
    QTemporaryDir dirReports;
    quartz::app::PrecisionWiring wiring(*rig.pSa, rig.pAsm.get(), rig.sol, rig.strRoot, dirReports.path());
    const QVector<PrecisionStationEntry> vecSt = wiring.stations();
    const PrecisionTarget* pCal = findTarget(vecSt, QStringLiteral("标定1"));
    REQUIRE(pCal != nullptr);
    // ---- 适用性：Mark 跟着平台走、有标定（对象那份）、有残差 ----
    const PrecisionContext ctx = wiring.contextOf(*pCal);
    CHECK(ctx.bMarkMoves);
    CHECK(ctx.bHasCalib);
    CHECK(ctx.bCalibResidual);
    CHECK(precisionApplicable(PrecisionStep::StepLinearity, ctx, nullptr));
    wiring.prepare();
    PrecisionHooks h = wiring.jobHooks();
    h.fnContext = [&wiring](const PrecisionTarget& tt) { return wiring.contextOf(tt); };   // 本用例同步跑在界面线程上
    // ---- 残差：对象那份（来源点名「相机1/object」）----
    PrecisionCalibResidual res;
    QString strWhy;
    REQUIRE_MESSAGE(h.fnCalibResidual(*pCal, &res, &strWhy), strWhy.toStdString());
    CHECK(res.dMaxUm == doctest::Approx(3.0));
    CHECK(res.strSource.contains(QStringLiteral("相机1/object")));
    // ---- 视野：标定附带的图幅 × 分辨率（640 × 480、0.02 mm/px）----
    PrecisionFov fov;
    REQUIRE_MESSAGE(h.fnFieldOfView(*pCal, &fov, &strWhy), strWhy.toStdString());
    CHECK(fov.nImageW == 640);
    CHECK(fov.nImageH == 480);
    CHECK(fov.dMmPerPx == doctest::Approx(0.02).epsilon(1e-6));
    double dSx = 0.0, dSy = 0.0;   // 20261012 ZJH 视野取不到时的退路：标定走位步长（缺省 0.2 mm）
    REQUIRE(h.fnCalibStep(QStringLiteral("装配1"), &dSx, &dSy));
    CHECK(dSx == doctest::Approx(0.2));
    CHECK(dSy == doctest::Approx(0.2));
    // ---- 拍一张：给得出平台坐标（按对象那份换算）----
    PrecisionMarkShot shot;
    REQUIRE_MESSAGE(h.fnSnapMark(*pCal, &shot, &strWhy), strWhy.toStdString());
    CHECK(shot.bPlat);
    // ---- 第 6 步在标定点上走位 ----
    const quartz::align::Axis3 axis0 = axisNow(rig);
    PrecisionRunner runner(h, PrecisionThresholds());
    std::atomic_bool bAbort{false};
    PrecisionParams p;
    p.nHandEyeShots = 1;
    const PrecisionResult r6 = runner.run(PrecisionStep::HandEye, *pCal, p, bAbort);
    INFO("step6 " << r6.dValue << " " << r6.strDetail.toStdString());
    REQUIRE(r6.eStatus != PrecisionStatus::Error);
    CHECK(r6.dValue < 10.0);
    const quartz::align::Axis3 axis1 = axisNow(rig);
    CHECK(axis1.dX == doctest::Approx(axis0.dX).epsilon(1e-9));
    CHECK(axis1.dY == doctest::Approx(axis0.dY).epsilon(1e-9));
}

// 20261014 ZJH Q10b-T6（裁定 Q10b-R10）：随动相机的位置——标定按安装方式取（组合根自动标定写的随动那份算「有标定」）；
// 走位几步不适用（Mark 不随平台在图里走）；固定相机的对象位置照旧
TEST_CASE("Q10b-T6 precision context on a follow camera: the follow calibration counts, marks do not move with the platform; a fixed camera's object position is unchanged") {
    quartz::test::AsmImageRig rig(2);
    quartz::assembly::AssemblyDef d;
    REQUIRE(quartz::assembly::assemblyDefOf(*rig.sol.station(QStringLiteral("装配1")), &d, nullptr));
    for (quartz::assembly::AsmPosition& p : d.vecPositions) {
        if (p.strCamera == QStringLiteral("相机1")) p.eMount = quartz::assembly::AsmMount::Follow;
    }
    quartz::assembly::storeAssemblyDef(rig.sol.station(QStringLiteral("装配1")), d);
    rig.start();
    QTemporaryDir dirReports;
    quartz::app::PrecisionWiring wiring(*rig.pSa, rig.pAsm.get(), rig.sol, rig.strRoot, dirReports.path());
    const QVector<PrecisionStationEntry> vecSt = wiring.stations();
    const PrecisionTarget* pT1 = findTarget(vecSt, QStringLiteral("对象1"));
    const PrecisionTarget* pT2 = findTarget(vecSt, QStringLiteral("对象2"));
    REQUIRE(pT1 != nullptr);
    REQUIRE(pT2 != nullptr);
    const PrecisionContext c1 = wiring.contextOf(*pT1);
    CHECK(c1.bHasCalib);          // 20261014 ZJH 随动那份（按安装方式取）
    CHECK_FALSE(c1.bMarkMoves);   // 20261014 ZJH 相机跟着走：对象在图里不随平台走
    const PrecisionContext c2 = wiring.contextOf(*pT2);
    CHECK(c2.bHasCalib);
    CHECK(c2.bMarkMoves);
    // 20261014 ZJH 作业钩子也按安装方式取标定：视野有、残差说「没存残差」（不是「没标定」）
    wiring.prepare();
    PrecisionHooks h = wiring.jobHooks();
    QString strWhy;
    PrecisionFov fov;
    CHECK_MESSAGE(h.fnFieldOfView(*pT1, &fov, &strWhy), strWhy.toStdString());
    PrecisionCalibResidual res;
    CHECK_FALSE(h.fnCalibResidual(*pT1, &res, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("残差")));
    // 20261014 ZJH 平台走开一段再拍对象1：随 XY 换出的平台坐标 = 场景里对象相对此刻旋转中心（按固定换会差出这一段平移）
    const quartz::align::Axis3 a0 = axisNow(rig);
    REQUIRE_MESSAGE(h.fnMovePlatform(QStringLiteral("装配1"), a0, 0.6, -0.4, 0.0, &strWhy), strWhy.toStdString());
    PrecisionMarkShot shot;
    REQUIRE_MESSAGE(h.fnSnapMark(*pT1, &shot, &strWhy), strWhy.toStdString());
    REQUIRE_MESSAGE(shot.bPlat, shot.strPlatWhy.toStdString());
    const quartz::align::Axis3 a = axisNow(rig);
    const auto pScene = rig.pAsm->scene(QStringLiteral("装配1"));
    REQUIRE(pScene != nullptr);
    const quartz::align::Vec2 vObj = pScene->objectWorld(1, a);   // 20261014 ZJH 对象此刻的世界位置
    CHECK(std::abs(shot.dPlatX - (vObj.dX - d.platform.sign.nX * a.dX)) < 0.005);
    CHECK(std::abs(shot.dPlatY - (vObj.dY - d.platform.sign.nY * a.dY)) < 0.005);
    CHECK(h.fnMovePlatform(QStringLiteral("装配1"), a0, 0.0, 0.0, 0.0, &strWhy));   // 20261014 ZJH 回起点
}
