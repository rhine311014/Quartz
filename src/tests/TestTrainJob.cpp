// 20261027 ZJH A4-a4a / a4b（设计 docs/superpowers/specs/2026-10-27-quartz-a4-train-deploy-design.md）：训练作业——状态机全表、作业记录往返、
// 姊妹作业目录读回（状态 / 评估 / 推荐线）、进度一句（排队 / 训练中 / 心跳停 / 训完 / 失败）、交付包轻量核对；
// 执行器用假命令行走完本机一单、训练失败、放弃（写 stop）、训练机（共享目录）一单与断开、重启后收尾
#include <doctest/doctest.h>
#include "FakeSisterCli.h"   // 20261027 ZJH 假的姊妹项目命令行（与界面场景共用）
#include "TrainJob.h"
#include "TrainRunner.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <functional>

using namespace quartz::ui;
using quartz::test::FakeSisterCli;
using quartz::test::writeJson;
using quartz::test::writePackage;

namespace {

// 20261027 ZJH 等后台读回来（排在事件循环里）
void pumpUntil(const std::function<bool()>& fnDone, int nMaxMs = 5000) {
    QElapsedTimer t;
    t.start();
    while (!fnDone() && t.elapsed() < nMaxMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(5);
    }
}


// 20261027 ZJH 一单送本机训练的请求
// 20261027 ZJH 往样本库的 OK/ 里放一张图（拷进工程用）
void putSample(const QString& strDir) {
    QDir().mkpath(strDir);
    QFile f(strDir + QStringLiteral("/a.png"));
    if (f.open(QIODevice::WriteOnly)) f.write("png");
}

TrainRunner::Request localRequest(const QString& strRoot) {
    TrainRunner::Request r;
    r.strStation = QStringLiteral("工位1");
    r.strNode = QStringLiteral("异常");
    r.strRecipe = QStringLiteral("φ8");
    r.strToolType = QStringLiteral("DlAnomaly");
    r.eWhere = TrainWhere::Local;
    r.strSampleOkDir = strRoot + QStringLiteral("/samples/OK");
    r.strSampleDir = strRoot + QStringLiteral("/samples");
    r.strWorkRoot = strRoot + QStringLiteral("/projects");
    r.strPackageRoot = strRoot + QStringLiteral("/packages");
    r.nOk = 25;
    r.nNg = 3;
    putSample(r.strSampleOkDir);
    return r;
}

}   // namespace

TEST_CASE("A4-a4a train job state machine: submitted -> running -> done -> deployed; failed / abandoned from the live states; terminal states never move") {
    using S = TrainJobState;
    const QVector<S> all{S::Submitted, S::Running, S::Done, S::Failed, S::Abandoned, S::Deployed};
    const QSet<QPair<int, int>> allowed{{0, 1}, {0, 3}, {0, 4}, {1, 2}, {1, 3}, {1, 4}, {2, 5}, {2, 4}};
    for (int i = 0; i < all.size(); ++i) {
        for (int j = 0; j < all.size(); ++j) {
            INFO(trainJobStateKey(all[i]).toStdString() << " -> " << trainJobStateKey(all[j]).toStdString());
            CHECK(trainJobTransitionAllowed(all[i], all[j]) == allowed.contains({i, j}));
        }
        bool bOk = false;
        CHECK(trainJobStateFromKey(trainJobStateKey(all[i]), &bOk) == all[i]);
        CHECK(bOk);
    }
    bool bOk = true;
    trainJobStateFromKey(QStringLiteral("queued"), &bOk);
    CHECK_FALSE(bOk);
    CHECK(trainJobActive(S::Submitted));
    CHECK(trainJobActive(S::Running));
    CHECK_FALSE(trainJobActive(S::Done));
}

TEST_CASE("A4-a4a train job record: round trip with evaluation, store lists newest first, latest per node, job ids do not collide, broken records are skipped") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    TrainJobStore store(tmp.path() + QStringLiteral("/jobs"));
    TrainJobRecord a;
    a.strId = store.newJobId(1000);
    a.strStation = QStringLiteral("工位1");
    a.strNode = QStringLiteral("异常");
    a.strRecipe = QStringLiteral("φ8");
    a.strToolType = QStringLiteral("DlAnomaly");
    a.eWhere = TrainWhere::Shared;
    a.eState = TrainJobState::Done;
    a.eval.bHas = true;
    a.eval.nMiss = 1;
    a.eval.nOverkill = 2;
    a.eval.bHasThreshold = true;
    a.eval.dThreshold = 0.35;
    a.nCreatedMs = 1000;
    QString strErr;
    REQUIRE(store.save(a, &strErr));
    TrainJobRecord back;
    REQUIRE(store.load(a.strId, &back, &strErr));
    CHECK(back.strRecipe == a.strRecipe);
    CHECK(back.eWhere == TrainWhere::Shared);
    CHECK(back.eState == TrainJobState::Done);
    CHECK(back.eval.nOverkill == 2);
    CHECK(back.eval.dThreshold == doctest::Approx(0.35).epsilon(1e-12));
    // 20261027 ZJH 同一秒的第二单不撞
    const QString strId2 = store.newJobId(1000);
    CHECK(strId2 != a.strId);
    CHECK(strId2.endsWith(QStringLiteral("-2")));
    TrainJobRecord b = a;
    b.strId = strId2;
    b.nCreatedMs = 2000;
    b.eState = TrainJobState::Running;
    REQUIRE(store.save(b, &strErr));
    TrainJobRecord c = a;
    c.strId = store.newJobId(3000);
    c.strNode = QStringLiteral("分类");
    c.nCreatedMs = 3000;
    REQUIRE(store.save(c, &strErr));
    writeJson(store.dir() + QStringLiteral("/broken.json"), QJsonObject{{QStringLiteral("id"), QStringLiteral("x")}});   // 20261027 ZJH 缺工位 / 节点
    const QVector<TrainJobRecord> lst = store.list();
    REQUIRE(lst.size() == 3);
    CHECK(lst[0].strId == c.strId);
    CHECK(lst[1].strId == b.strId);
    TrainJobRecord latest;
    REQUIRE(store.latestFor(QStringLiteral("工位1"), QStringLiteral("异常"), &latest));
    CHECK(latest.strId == b.strId);
    CHECK_FALSE(store.latestFor(QStringLiteral("工位2"), QStringLiteral("异常"), &latest));
}

TEST_CASE("A4-a4a sister job dir read-back: status fields, unreadable or broken status, newest evaluation report, threshold from best.anomaly.json") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strJob = tmp.path() + QStringLiteral("/训练/20261027-080000");
    CHECK_FALSE(readSisterStatus(strJob).bReadable);   // 20261027 ZJH 还没建
    writeJson(strJob + QStringLiteral("/status.json"),
              QJsonObject{{QStringLiteral("state"), QStringLiteral("running")}, {QStringLiteral("epoch_current"), 3}, {QStringLiteral("epoch_total"), 12},
                          {QStringLiteral("heartbeat_ms"), 5000.0}, {QStringLiteral("message"), QStringLiteral("ok")}});
    SisterStatus st = readSisterStatus(strJob);
    REQUIRE(st.bReadable);
    CHECK(st.strState == QStringLiteral("running"));
    CHECK(st.nEpoch == 3);
    CHECK(st.nEpochTotal == 12);
    CHECK(st.nHeartbeatMs == 5000);
    {
        QFile f(strJob + QStringLiteral("/status.json"));
        REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("{ half");
    }
    CHECK_FALSE(readSisterStatus(strJob).bReadable);
    CHECK_FALSE(readSisterEval(strJob).bHas);   // 20261027 ZJH 没评估
    // 20261027 ZJH 两次评估：取 when_ms 新的；分类报告（没有 anomaly 段）不算
    writeJson(strJob + QStringLiteral("/评估/a/report.json"),
              QJsonObject{{QStringLiteral("when_ms"), 100.0}, {QStringLiteral("anomaly"), QJsonObject{{QStringLiteral("escape"), 9}, {QStringLiteral("overkill"), 9}}}});
    writeJson(strJob + QStringLiteral("/评估/b/report.json"),
              QJsonObject{{QStringLiteral("when_ms"), 200.0},
                          {QStringLiteral("anomaly"), QJsonObject{{QStringLiteral("escape"), 1}, {QStringLiteral("overkill"), 2}, {QStringLiteral("auc"), 0.9},
                                                                  {QStringLiteral("has_threshold"), true}, {QStringLiteral("threshold"), 0.5}}}});
    writeJson(strJob + QStringLiteral("/评估/c/report.json"), QJsonObject{{QStringLiteral("when_ms"), 300.0}, {QStringLiteral("classification"), QJsonObject()}});
    TrainEval e = readSisterEval(strJob);
    REQUIRE(e.bHas);
    CHECK(e.nMiss == 1);
    CHECK(e.nOverkill == 2);
    CHECK(e.dAuc == doctest::Approx(0.9));
    CHECK(e.dThreshold == doctest::Approx(0.5));
    // 20261027 ZJH 训完算的推荐线为准
    writeJson(strJob + QStringLiteral("/ckpt/best.anomaly.json"), QJsonObject{{QStringLiteral("threshold"), 0.42}});
    e = readSisterEval(strJob);
    CHECK(e.bHasThreshold);
    CHECK(e.dThreshold == doctest::Approx(0.42));
}

TEST_CASE("A4-a4a training progress line: unreadable, queued, running by epochs, stalled heartbeat, finished, failed with reason, stopped") {
    SisterStatus st;
    TrainProgressView v = trainProgressOf(st, 0);
    CHECK(v.nPercent == -1);
    CHECK(v.strText.contains(QStringLiteral("读不到")));
    st.bReadable = true;
    st.strState = QStringLiteral("queued");
    v = trainProgressOf(st, 0);
    CHECK(v.strText.contains(QStringLiteral("排队")));
    CHECK_FALSE(v.bFinished);
    st.strState = QStringLiteral("running");
    st.nEpoch = 7;
    st.nEpochTotal = 20;
    st.nHeartbeatMs = 100000;
    v = trainProgressOf(st, 100000 + 59000);
    CHECK(v.nPercent == 35);
    CHECK(v.strText.contains(QStringLiteral("35%")));
    CHECK_FALSE(v.bStalled);
    v = trainProgressOf(st, 100000 + 61000);
    CHECK(v.bStalled);
    CHECK(v.strText.contains(QStringLiteral("61")));
    st.strState = QStringLiteral("finished");
    v = trainProgressOf(st, 0);
    CHECK(v.bFinished);
    CHECK(v.nPercent == 100);
    st.strState = QStringLiteral("failed");
    st.strMessage = QStringLiteral("显存不够");
    v = trainProgressOf(st, 0);
    CHECK(v.bFailed);
    CHECK(v.strText.contains(QStringLiteral("显存不够")));
    st.strState = QStringLiteral("stopped");
    v = trainProgressOf(st, 0);
    CHECK(v.bFailed);
    CHECK(v.strText.contains(QStringLiteral("停")));
}

TEST_CASE("A4-a4a delivery package peek: no manifest, unknown version, kind not matching the tool, missing weights, a good one gives its name") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strPkg = tmp.path() + QStringLiteral("/pkg_a");
    QString strName, strWhy;
    CHECK_FALSE(peekPackageFor(strPkg, QStringLiteral("DlAnomaly"), &strName, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("manifest")));
    writePackage(strPkg, QStringLiteral("classify"));
    CHECK_FALSE(peekPackageFor(strPkg, QStringLiteral("DlAnomaly"), &strName, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("classify")));
    CHECK(peekPackageFor(strPkg, QStringLiteral("DlClassify"), &strName, &strWhy));
    CHECK(strName == QStringLiteral("pkg_a"));
    QFile::remove(strPkg + QStringLiteral("/model.hdl"));
    CHECK_FALSE(peekPackageFor(strPkg, QStringLiteral("DlClassify"), &strName, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("权重")));
    writeJson(strPkg + QStringLiteral("/manifest.json"), QJsonObject{{QStringLiteral("qdl_version"), QStringLiteral("2")}, {QStringLiteral("kind"), QStringLiteral("classify")}});
    CHECK_FALSE(peekPackageFor(strPkg, QStringLiteral("DlClassify"), &strName, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("版本")));
    // 20261027 ZJH 评审 I3：ONNX 包、没写类别名、输入尺寸 / 值域不对都拒（同 readManifest）
    writePackage(strPkg, QStringLiteral("classify"));
    const auto fnWith = [&](const QString& strKey, const QJsonValue& v) {
        QFile f(strPkg + QStringLiteral("/manifest.json"));
        REQUIRE(f.open(QIODevice::ReadOnly));
        QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        f.close();
        o.insert(strKey, v);
        writeJson(strPkg + QStringLiteral("/manifest.json"), o);
    };
    REQUIRE(peekPackageFor(strPkg + QStringLiteral("/"), QStringLiteral("DlClassify"), &strName, &strWhy));
    CHECK(strName == QStringLiteral("pkg_a"));   // 20261027 ZJH 结尾带斜杠照样取到目录名
    fnWith(QStringLiteral("format"), QStringLiteral("onnx"));
    CHECK_FALSE(peekPackageFor(strPkg, QStringLiteral("DlClassify"), &strName, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("onnx")));
    fnWith(QStringLiteral("format"), QStringLiteral("hdl"));
    fnWith(QStringLiteral("class_names"), QJsonArray());
    CHECK_FALSE(peekPackageFor(strPkg, QStringLiteral("DlClassify"), &strName, &strWhy));
    fnWith(QStringLiteral("class_names"), QJsonArray{QStringLiteral("a")});
    fnWith(QStringLiteral("input_channels"), 2);
    CHECK_FALSE(peekPackageFor(strPkg, QStringLiteral("DlClassify"), &strName, &strWhy));
    fnWith(QStringLiteral("input_channels"), 1);
    fnWith(QStringLiteral("range_max"), 0.0);
    CHECK_FALSE(peekPackageFor(strPkg, QStringLiteral("DlClassify"), &strName, &strWhy));
    fnWith(QStringLiteral("range_max"), 255.0);
    CHECK(peekPackageFor(strPkg, QStringLiteral("DlClassify"), &strName, &strWhy));
    CHECK(dlKindOfTool(QStringLiteral("DlSegment")) == QStringLiteral("segment"));
    CHECK(sisterTaskOfTool(QStringLiteral("DlAnomaly")) == QStringLiteral("anomaly_detection"));
}

TEST_CASE("A4-a4b train runner, local: init / train / evaluate / deploy in order, progress while training, production start blocked until done, evaluation and package recorded") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    TrainRunner runner(tmp.path() + QStringLiteral("/jobs"));
    QString strWhy;
    const TrainRunner::Request req = localRequest(tmp.path());
    CHECK_FALSE(runner.submit(req, &strWhy));   // 20261027 ZJH 没配姊妹项目
    CHECK(strWhy.contains(QStringLiteral("姊妹项目")));
    auto pCli = std::make_shared<FakeSisterCli>();
    pCli->bHoldTrain = true;
    runner.setCli(pCli);
    TrainRunner::Request reqCls = req;
    reqCls.strToolType = QStringLiteral("DlClassify");
    CHECK_FALSE(runner.submit(reqCls, &strWhy));   // 20261027 ZJH 分类要先标注
    CHECK(strWhy.contains(QStringLiteral("标注")));
    CHECK_FALSE(runner.blocksProduction(&strWhy));
    REQUIRE_MESSAGE(runner.submit(req, &strWhy), strWhy.toStdString());
    CHECK(runner.busy());
    CHECK_FALSE(runner.submit(req, &strWhy));   // 20261027 ZJH 一次一单
    CHECK(strWhy.contains(QStringLiteral("一次只训一单")));
    CHECK(strWhy.contains(QStringLiteral("工位1/异常")));
    CHECK(runner.blocksProduction(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("本机正在训练 工位1/异常")));
    CHECK(strWhy.contains(QStringLiteral("改送训练机")));
    pumpUntil([&] { return pCli->lstCalls.size() >= 2; });
    REQUIRE(pCli->lstCalls.size() == 2);
    CHECK(pCli->lstCalls[0].value(0) == QStringLiteral("--init-project"));
    // 20261027 ZJH 评审 C1：图先拷进工程的 images/（姊妹项目记的是绝对路径，训练机上要看得到）
    CHECK(pCli->lstCalls[0].value(1) == pCli->lstCalls[0].value(2) + QStringLiteral("/images"));
    CHECK(QFile::exists(pCli->lstCalls[0].value(2) + QStringLiteral("/images/OK/a.png")));
    CHECK(pCli->lstCalls[0].contains(QStringLiteral("anomaly_detection")));
    CHECK(pCli->lstCalls[1].value(0) == QStringLiteral("--train-new"));
    CHECK(pCli->lstCalls[1].value(1) == pCli->lstCalls[0].value(2));   // 20261027 ZJH 训的是刚起的工程
    TrainJobRecord rec;
    REQUIRE(runner.currentFor(req.strStation, req.strNode, &rec));
    CHECK(rec.eState == TrainJobState::Running);
    CHECK(rec.strJobDir == pCli->strJobDir);
    // 20261027 ZJH 训练中：读进度
    writeJson(pCli->strJobDir + QStringLiteral("/status.json"),
              QJsonObject{{QStringLiteral("state"), QStringLiteral("running")}, {QStringLiteral("epoch_current"), 5}, {QStringLiteral("epoch_total"), 10}});
    runner.pollNow();
    pumpUntil([&] { return runner.pollIdle(); });
    CHECK(runner.progressPercent() == 50);
    CHECK(runner.progressText().contains(QStringLiteral("50%")));
    // 20261027 ZJH 训完：评估、打包、完成
    pCli->releaseTrain();
    pumpUntil([&] { return !runner.busy(); });
    REQUIRE(pCli->lstCalls.size() == 4);
    CHECK(pCli->lstCalls[2].value(0) == QStringLiteral("--evaluate"));
    CHECK(pCli->lstCalls[3].value(0) == QStringLiteral("--deploy"));
    CHECK(pCli->lstCalls[3].value(2) == req.strPackageRoot);
    REQUIRE(runner.currentFor(req.strStation, req.strNode, &rec));
    CHECK(rec.eState == TrainJobState::Done);
    CHECK(rec.eval.nMiss == 1);
    CHECK(rec.eval.nOverkill == 2);
    CHECK(rec.eval.dThreshold == doctest::Approx(0.35));   // 20261027 ZJH best.anomaly.json 为准
    CHECK(rec.eval.nOkImages == 20);   // 20261027 ZJH 评审 I7：评估里几张 OK / NG
    CHECK(rec.eval.nNgImages == 0);
    CHECK(peekPackageFor(rec.strPackageDir, QStringLiteral("DlAnomaly"), nullptr, &strWhy));
    CHECK(rec.nOk == 25);
    CHECK_FALSE(runner.blocksProduction(&strWhy));
    // 20261027 ZJH 记录在盘上：部署后转「部署」，再部署一次拒
    TrainJobRecord disk;
    REQUIRE(runner.store().load(rec.strId, &disk, &strWhy));
    CHECK(disk.eState == TrainJobState::Done);
    REQUIRE(runner.markDeployed(rec.strId, QStringLiteral("assets/工位1/models/异常/p1"), &strWhy));
    REQUIRE(runner.store().load(rec.strId, &disk, &strWhy));
    CHECK(disk.eState == TrainJobState::Deployed);
    CHECK(disk.strDeployedRel == QStringLiteral("assets/工位1/models/异常/p1"));
    CHECK(disk.strPackageRoot == req.strPackageRoot);
    // 20261027 ZJH 评审 I8：再部署（撤销部署之后）照样能记，只更新去处
    REQUIRE(runner.markDeployed(rec.strId, QStringLiteral("assets/工位1/models/异常/p1-2"), &strWhy));
    REQUIRE(runner.store().load(rec.strId, &disk, &strWhy));
    CHECK(disk.strDeployedRel == QStringLiteral("assets/工位1/models/异常/p1-2"));
}

TEST_CASE("A4-a4b train runner, local: a failing training reports the sister's reason; a bad package fails the job; abandon writes stop and keeps blocking until the process exits") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    TrainRunner runner(tmp.path() + QStringLiteral("/jobs"));
    auto pCli = std::make_shared<FakeSisterCli>();
    runner.setCli(pCli);
    QString strWhy;
    const TrainRunner::Request req = localRequest(tmp.path());
    // 20261027 ZJH 训练失败：原因取 status.json 的 message
    pCli->nTrainRc = 5;
    pCli->strTrainMessage = QStringLiteral("显存不够");
    REQUIRE(runner.submit(req, &strWhy));
    pumpUntil([&] { return !runner.busy(); });
    TrainJobRecord rec;
    REQUIRE(runner.currentFor(req.strStation, req.strNode, &rec));
    CHECK(rec.eState == TrainJobState::Failed);
    CHECK(rec.strMessage.contains(QStringLiteral("显存不够")));
    // 20261027 ZJH 打出来的包种类不对：失败
    pCli->nTrainRc = 0;
    pCli->strDeployKind = QStringLiteral("classify");
    REQUIRE(runner.submit(req, &strWhy));
    pumpUntil([&] { return !runner.busy(); });
    REQUIRE(runner.currentFor(req.strStation, req.strNode, &rec));
    CHECK(rec.eState == TrainJobState::Failed);
    CHECK(rec.strMessage.contains(QStringLiteral("交付包")));
    // 20261027 ZJH 放弃：训练扣着，作业目录已知 → 写 stop；进程没退之前照样拦启动，退了放开
    pCli->bHoldTrain = true;
    pCli->strDeployKind = QStringLiteral("anomaly");
    REQUIRE(runner.submit(req, &strWhy));
    pumpUntil([&] { return pCli->running() && !pCli->strJobDir.isEmpty() && pCli->lstCalls.last().value(0) == QStringLiteral("--train-new"); });
    REQUIRE(runner.currentFor(req.strStation, req.strNode, &rec));
    CHECK_FALSE(runner.abandon(QStringLiteral("20000101-000000"), &strWhy));   // 20261027 ZJH 评审 C2：不是这单的号不动它
    CHECK(runner.busy());
    REQUIRE(runner.abandon(rec.strId, &strWhy));
    CHECK(QFile::exists(pCli->strJobDir + QStringLiteral("/stop")));
    CHECK_FALSE(runner.busy());
    REQUIRE(runner.currentFor(req.strStation, req.strNode, &rec));
    CHECK(rec.eState == TrainJobState::Abandoned);
    CHECK(runner.blocksProduction(&strWhy));   // 20261027 ZJH 姊妹进程还没退
    const int nCalls = static_cast<int>(pCli->lstCalls.size());
    pCli->releaseTrain();
    pumpUntil([&] { return !pCli->running(); });
    QCoreApplication::processEvents();
    CHECK_FALSE(runner.blocksProduction(&strWhy));
    CHECK(pCli->lstCalls.size() == nCalls);   // 20261027 ZJH 放弃了的那单不再往下评估 / 打包
    REQUIRE(runner.currentFor(req.strStation, req.strNode, &rec));
    CHECK(rec.eState == TrainJobState::Abandoned);
    CHECK_FALSE(runner.abandon(rec.strId, &strWhy));   // 20261027 ZJH 没有可放弃的了
    // 20261027 ZJH 评审 I4：评估中放弃——评估不看 stop，当场杀；不再打包
    pCli->bHoldTrain = false;
    pCli->bHoldEvaluate = true;
    REQUIRE(runner.submit(req, &strWhy));
    pumpUntil([&] { return pCli->running() && pCli->lstCalls.last().value(0) == QStringLiteral("--evaluate"); });
    REQUIRE(pCli->lstCalls.last().value(0) == QStringLiteral("--evaluate"));
    REQUIRE(runner.currentFor(req.strStation, req.strNode, &rec));
    const int nCallsEval = static_cast<int>(pCli->lstCalls.size());
    REQUIRE(runner.abandon(rec.strId, &strWhy));
    pumpUntil([&] { return !pCli->running(); });
    QCoreApplication::processEvents();
    CHECK_FALSE(pCli->running());
    CHECK(pCli->lstCalls.size() == nCallsEval);
    CHECK_FALSE(runner.blocksProduction(&strWhy));
    // 20261027 ZJH 评审 I4：写了 stop 还不退：到点杀（压到 50 ms）
    pCli->bHoldEvaluate = false;
    pCli->bHoldTrain = true;
    runner.setAbandonKillMs(50);
    REQUIRE(runner.submit(req, &strWhy));
    pumpUntil([&] { return pCli->running() && pCli->lstCalls.last().value(0) == QStringLiteral("--train-new"); });
    REQUIRE(runner.currentFor(req.strStation, req.strNode, &rec));
    REQUIRE(runner.abandon(rec.strId, &strWhy));
    CHECK(pCli->running());
    pumpUntil([&] { return !pCli->running(); }, 3000);
    CHECK_FALSE(pCli->running());
}

TEST_CASE("A4-a4b train runner, shared folder: only the project is created here, the job is followed once the training machine starts it, evaluated and packed here when finished; an unreachable share says disconnected") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    TrainRunner runner(tmp.path() + QStringLiteral("/jobs"));
    auto pCli = std::make_shared<FakeSisterCli>();
    runner.setCli(pCli);
    QString strWhy;
    TrainRunner::Request req = localRequest(tmp.path());
    req.eWhere = TrainWhere::Shared;
    req.strWorkRoot = tmp.path() + QStringLiteral("/share");
    REQUIRE(runner.submit(req, &strWhy));
    pumpUntil([&] { return !pCli->running() && pCli->lstCalls.size() == 1; });
    QCoreApplication::processEvents();
    CHECK(pCli->lstCalls.size() == 1);   // 20261027 ZJH 本机只起工程
    CHECK_FALSE(runner.blocksProduction(&strWhy));   // 20261027 ZJH 训练机那种不拦本机生产
    TrainJobRecord rec;
    REQUIRE(runner.currentFor(req.strStation, req.strNode, &rec));
    CHECK(rec.eState == TrainJobState::Submitted);
    CHECK(rec.strProjectDir.startsWith(req.strWorkRoot));
    CHECK(runner.progressText().contains(QStringLiteral("训练机")));
    runner.pollNow();
    pumpUntil([&] { return runner.pollIdle(); });
    REQUIRE(runner.currentFor(req.strStation, req.strNode, &rec));
    CHECK(rec.eState == TrainJobState::Submitted);   // 20261027 ZJH 训练机还没拉起
    // 20261027 ZJH 训练机拉起：作业出现在工程的「训练」目录里
    const QString strJob = rec.strProjectDir + QStringLiteral("/训练/20261027-090000");
    writeJson(strJob + QStringLiteral("/status.json"),
              QJsonObject{{QStringLiteral("state"), QStringLiteral("running")}, {QStringLiteral("epoch_current"), 2}, {QStringLiteral("epoch_total"), 8}});
    runner.pollNow();
    pumpUntil([&] { return runner.pollIdle(); });
    REQUIRE(runner.currentFor(req.strStation, req.strNode, &rec));
    CHECK(rec.eState == TrainJobState::Running);
    CHECK(rec.strJobDir == QDir::cleanPath(strJob));
    CHECK(runner.progressPercent() == 25);
    // 20261027 ZJH 训完：本机评估、打包
    writeJson(strJob + QStringLiteral("/status.json"), QJsonObject{{QStringLiteral("state"), QStringLiteral("finished")}});
    runner.pollNow();
    pumpUntil([&] { return !runner.busy(); });
    REQUIRE(runner.currentFor(req.strStation, req.strNode, &rec));
    CHECK(rec.eState == TrainJobState::Done);
    CHECK(pCli->lstCalls.size() == 3);
    CHECK(pCli->lstCalls[1].value(0) == QStringLiteral("--evaluate"));
    // 20261027 ZJH 再投一单，投完把共享目录拿掉：说训练机断开、作业还在（先等拷完图、起完工程）
    REQUIRE(runner.submit(req, &strWhy));
    pumpUntil([&] { return runner.progressText().contains(QStringLiteral("已投到训练机")); });
    REQUIRE(runner.currentFor(req.strStation, req.strNode, &rec));
    REQUIRE(QDir(rec.strProjectDir).removeRecursively());
    runner.pollNow();
    pumpUntil([&] { return runner.pollIdle(); });
    CHECK(runner.progressText().contains(QStringLiteral("训练机断开")));
    CHECK(runner.busy());
    // 20261027 ZJH 共享根本身不可达（建不了目录：拿一个文件当上一级）：投了，后台建目录失败、作业转失败、说训练机断开
    REQUIRE(runner.abandon(rec.strId, &strWhy));
    {
        QFile fBlock(tmp.path() + QStringLiteral("/blocker"));
        REQUIRE(fBlock.open(QIODevice::WriteOnly));
    }
    TrainRunner::Request reqBad = req;
    reqBad.strWorkRoot = tmp.path() + QStringLiteral("/blocker/share");
    REQUIRE(runner.submit(reqBad, &strWhy));
    pumpUntil([&] { return !runner.busy(); });
    REQUIRE(runner.currentFor(req.strStation, req.strNode, &rec));
    CHECK(rec.eState == TrainJobState::Failed);
    CHECK(rec.strMessage.contains(QStringLiteral("训练机断开")));
}

TEST_CASE("A4-a4b train runner restart: a local job left running is marked interrupted, a shared job is followed again") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strJobs = tmp.path() + QStringLiteral("/jobs");
    {
        TrainJobStore store(strJobs);
        TrainJobRecord a;
        a.strId = QStringLiteral("20261027-070000");
        a.strStation = QStringLiteral("工位1");
        a.strNode = QStringLiteral("异常");
        a.eWhere = TrainWhere::Local;
        a.eState = TrainJobState::Running;
        a.strToolType = QStringLiteral("DlAnomaly");
        a.strRecipe = QStringLiteral("φ8");
        a.nCreatedMs = 1;
        REQUIRE(store.save(a, nullptr));
        TrainJobRecord b = a;
        b.strId = QStringLiteral("20261027-070001");
        b.strNode = QStringLiteral("异常2");
        b.eWhere = TrainWhere::Shared;
        b.eState = TrainJobState::Submitted;
        b.strProjectDir = tmp.path() + QStringLiteral("/share/p");
        b.nCreatedMs = 2;
        REQUIRE(store.save(b, nullptr));
    }
    TrainRunner runner(strJobs, tmp.path() + QStringLiteral("/packages"));
    TrainJobRecord rec;
    REQUIRE(runner.store().load(QStringLiteral("20261027-070000"), &rec, nullptr));
    CHECK(rec.eState == TrainJobState::Failed);
    CHECK(rec.strMessage.contains(QStringLiteral("中断")));
    CHECK(runner.busy());   // 20261027 ZJH 训练机那单接着盯
    REQUIRE(runner.currentFor(QStringLiteral("工位1"), QStringLiteral("异常2"), &rec));
    CHECK(rec.eState == TrainJobState::Submitted);
    QString strWhy;
    CHECK_FALSE(runner.blocksProduction(&strWhy));
    // 20261027 ZJH 评审 C3：接着盯的那单训完——评估、打包到构造给的包根（记录里没有包根），完成
    auto pCli = std::make_shared<FakeSisterCli>();
    runner.setCli(pCli);
    writeJson(tmp.path() + QStringLiteral("/share/p/训练/20261027-071000/status.json"), QJsonObject{{QStringLiteral("state"), QStringLiteral("finished")}});
    for (int i = 0; i < 3 && runner.busy(); ++i) {   // 20261027 ZJH 第一次读认出作业、第二次读到训完
        runner.pollNow();
        pumpUntil([&] { return runner.pollIdle() && !pCli->running(); });
    }
    pumpUntil([&] { return !runner.busy(); });
    REQUIRE(runner.currentFor(QStringLiteral("工位1"), QStringLiteral("异常2"), &rec));
    CHECK(rec.eState == TrainJobState::Done);
    CHECK(rec.strPackageDir.startsWith(tmp.path() + QStringLiteral("/packages")));
}

TEST_CASE("A4-a4b train runner restart: a local sister process still training after a crash keeps blocking production until it finishes; abandon is per job across nodes") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strJobs = tmp.path() + QStringLiteral("/jobs");
    const QString strJobDir = tmp.path() + QStringLiteral("/projects/p/训练/20261027-080000");
    {
        TrainJobStore store(strJobs);
        TrainJobRecord a;
        a.strId = QStringLiteral("20261027-080000");
        a.strStation = QStringLiteral("工位1");
        a.strNode = QStringLiteral("异常");
        a.strRecipe = QStringLiteral("φ8");
        a.strToolType = QStringLiteral("DlAnomaly");
        a.eWhere = TrainWhere::Local;
        a.eState = TrainJobState::Running;
        a.strProjectDir = tmp.path() + QStringLiteral("/projects/p");
        a.strJobDir = strJobDir;
        a.nCreatedMs = 2;
        REQUIRE(store.save(a, nullptr));
        TrainJobRecord d = a;   // 20261027 ZJH 别的节点训好待部署的一单
        d.strId = QStringLiteral("20261027-060000");
        d.strNode = QStringLiteral("异常B");
        d.eState = TrainJobState::Done;
        d.nCreatedMs = 1;
        REQUIRE(store.save(d, nullptr));
    }
    // 20261027 ZJH 评审 I5：Quartz 崩了、姊妹进程还在训（心跳新鲜）
    writeJson(strJobDir + QStringLiteral("/status.json"),
              QJsonObject{{QStringLiteral("state"), QStringLiteral("running")}, {QStringLiteral("heartbeat_ms"), static_cast<double>(QDateTime::currentMSecsSinceEpoch())}});
    TrainRunner runner(strJobs, tmp.path() + QStringLiteral("/packages"));
    QString strWhy;
    CHECK(runner.busy());
    CHECK(runner.blocksProduction(&strWhy));
    // 20261027 ZJH 评审 C2：放弃别的节点那单（训好待部署，只在盘上）——不碰在盯的这单
    REQUIRE(runner.abandon(QStringLiteral("20261027-060000"), &strWhy));
    TrainJobRecord rec;
    REQUIRE(runner.store().load(QStringLiteral("20261027-060000"), &rec, nullptr));
    CHECK(rec.eState == TrainJobState::Abandoned);
    CHECK(runner.busy());
    // 20261027 ZJH 孤儿进程训完：评估、打包、完成，闸开
    auto pCli = std::make_shared<FakeSisterCli>();
    runner.setCli(pCli);
    writeJson(strJobDir + QStringLiteral("/status.json"), QJsonObject{{QStringLiteral("state"), QStringLiteral("finished")}});
    runner.pollNow();
    pumpUntil([&] { return !runner.busy(); });
    REQUIRE(runner.currentFor(QStringLiteral("工位1"), QStringLiteral("异常"), &rec));
    CHECK(rec.eState == TrainJobState::Done);
    CHECK_FALSE(runner.blocksProduction(&strWhy));
    // 20261027 ZJH 心跳早停了的本机单：重启时判中断
    {
        TrainJobStore store(strJobs);
        TrainJobRecord z = rec;
        z.strId = QStringLiteral("20261027-090000");
        z.eState = TrainJobState::Running;
        z.nCreatedMs = 9;
        REQUIRE(store.save(z, nullptr));
        writeJson(strJobDir + QStringLiteral("/status.json"),
                  QJsonObject{{QStringLiteral("state"), QStringLiteral("running")}, {QStringLiteral("heartbeat_ms"), static_cast<double>(QDateTime::currentMSecsSinceEpoch() - 600000)}});
    }
    TrainRunner runner2(strJobs);
    CHECK_FALSE(runner2.busy());
    REQUIRE(runner2.store().load(QStringLiteral("20261027-090000"), &rec, nullptr));
    CHECK(rec.eState == TrainJobState::Failed);
}

TEST_CASE("A4-a4b train runner, label project: classify / segment only create a sister project from the whole sample library (task by tool), no job record, production not blocked") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    TrainRunner runner(tmp.path() + QStringLiteral("/jobs"));
    auto pCli = std::make_shared<FakeSisterCli>();
    runner.setCli(pCli);
    QString strWhy;
    TrainRunner::Request req = localRequest(tmp.path());
    req.strToolType = QStringLiteral("DlSegment");
    REQUIRE(runner.startLabelProject(req, &strWhy));
    CHECK(runner.labelBusy());
    CHECK_FALSE(runner.startLabelProject(req, &strWhy));   // 20261027 ZJH 一次一单
    CHECK_FALSE(runner.blocksProduction(&strWhy));
    pumpUntil([&] { return !runner.labelBusy(); });
    REQUIRE(pCli->lstCalls.size() == 1);
    CHECK(pCli->lstCalls[0].value(0) == QStringLiteral("--init-project"));
    CHECK(pCli->lstCalls[0].value(1) == pCli->lstCalls[0].value(2) + QStringLiteral("/images"));   // 20261027 ZJH 评审 C1：OK/、NG/ 都拷进工程
    CHECK(QFile::exists(pCli->lstCalls[0].value(2) + QStringLiteral("/images/OK/a.png")));
    CHECK(pCli->lstCalls[0].contains(QStringLiteral("semantic_segmentation")));
    CHECK(runner.labelMessage().contains(QStringLiteral("标注工程建好了")));
    CHECK(runner.labelKey() == QStringLiteral("工位1/异常"));
    CHECK(runner.store().list().isEmpty());   // 20261027 ZJH 不进作业记录
    req.strToolType = QStringLiteral("Blob");
    CHECK_FALSE(runner.startLabelProject(req, &strWhy));
}
