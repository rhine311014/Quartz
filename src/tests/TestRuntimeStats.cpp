#include "SolutionAssembler.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include "PluginHost.h"
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QThread>

using namespace quartz;
using namespace quartz::app;
using namespace quartz::vision;

// 20260905 ZJH 与 TestSolutionAssembler 同款装配：合成图 Sim 相机、一个 Continuous 工位、模板算子
static Solution makeSimSolution() {
    // 20260905 ZJH makeDefault = 工位「工位1」+ 相机 Sim1（合成图）+ Continuous + 一个模板节点（见 Solution::makeDefault 的声明注释），不依赖 HALCONEXAMPLES；
    // 模板算子来自 plugins/tools，所以用例开头要 loadAll
    return Solution::makeDefault();
}

TEST_CASE("collectStats 汇聚相机、队列、工位与看门狗") {
    ToolRegistry registry;
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    SolutionAssembler assembler(registry);
    SimCameraConfig tmpl;
    QString strErr;
    Solution solution = makeSimSolution();
    REQUIRE_MESSAGE(assembler.build(solution, tmpl, &strErr), strErr.toStdString());
    REQUIRE(assembler.startAll(&strErr));
    QThread::msleep(400);
    const RuntimeStats st = assembler.collectStats();
    assembler.stopAll();

    REQUIRE(st.cameras.size() == 1);
    CHECK(st.cameras[0].strBrand == QStringLiteral("Sim"));
    CHECK(st.cameras[0].strState == QStringLiteral("Connected"));
    CHECK(st.cameras[0].nFrames >= 1u);
    CHECK(st.cameras[0].pool.nTotal > 0);
    REQUIRE(st.queues.size() == st.stations.size());
    CHECK(st.stations.size() >= 1);
    CHECK(st.cameraStations.value(st.cameras[0].strName).size() >= 1);
    CHECK(st.nCollectedUs > 0);
    // 20260905 ZJH 看门狗快照里至少有工位线程一条（WorkerHost 自动登记）
    bool bFound = false;
    for (const auto& w : st.workers) if (w.strName.contains(QStringLiteral("工位")) || w.nPeriodMs > 0) bFound = true;
    CHECK(bFound);
}

TEST_CASE("fps 滑窗：两次采样间隔内按帧数差算") {
    ToolRegistry registry;
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    SolutionAssembler assembler(registry);
    SimCameraConfig tmpl; tmpl.dFps = 20.0;
    QString strErr;
    Solution solution = makeSimSolution();
    REQUIRE(assembler.build(solution, tmpl, &strErr));
    REQUIRE(assembler.startAll(&strErr));
    (void)assembler.collectStats();          // 第一次采样只登记基准
    QThread::msleep(1000);
    const RuntimeStats st = assembler.collectStats();
    assembler.stopAll();
    // 20260905 ZJH 20 fps 的 Sim 相机一秒约 20 帧；允许 ±50% 的时序余量，只证明滑窗在算而不是常 0
    CHECK(st.cameras[0].dFps > 8.0);
    CHECK(st.cameras[0].dFps < 40.0);
}

TEST_CASE("startCamera/stopCamera 可单独对一台相机反复调用") {
    ToolRegistry registry;
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    SolutionAssembler assembler(registry);
    SimCameraConfig tmpl;
    QString strErr;
    Solution solution = makeSimSolution();
    REQUIRE(assembler.build(solution, tmpl, &strErr));
    REQUIRE(assembler.startAll(&strErr));
    const QString strCam = assembler.collectStats().cameras[0].strName;
    assembler.stopCamera(strCam);
    const quint64 nBefore = assembler.collectStats().cameras[0].nFrames;
    QThread::msleep(300);
    CHECK(assembler.collectStats().cameras[0].nFrames == nBefore);   // 停了就不涨
    REQUIRE(assembler.startCamera(strCam, &strErr));
    QThread::msleep(300);
    CHECK(assembler.collectStats().cameras[0].nFrames > nBefore);    // 重启后继续涨
    assembler.stopAll();
}
