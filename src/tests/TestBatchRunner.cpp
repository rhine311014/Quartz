// 20260915 ZJH M3-T3：图集批跑——逐张读文件成帧跑当前流程、读不了的记失败往下走、汇总的误判按原判定算
#include <doctest/doctest.h>
#include "BatchRunner.h"
#include "CalibTable.h"      // 20260927 ZJH ③ P4：写一份比例标定当本工位标定
#include "FakeTrialComm.h"   // 20260927 ZJH ③ P3：假校验件
#include "PluginHost.h"
#include "ToolRegistry.h"
#include <HalconCpp.h>
#include <QCoreApplication>
#include <QDir>
#include <QTemporaryDir>
#include <QThread>
using namespace quartz::ui;
using namespace quartz::vision;

namespace {
ToolRegistry& reg() { static ToolRegistry s; static bool b = false; if (!b) { PluginHost h; h.loadAll(QCoreApplication::applicationDirPath() + "/plugins/tools", s); b = true; } return s; }
Flow cameraFlow() {
    Flow f;
    FlowNode a; a.strName = "图像源"; a.strType = "ImageSource"; a.params.set("source", "camera");
    FlowNode b; b.strName = "判定"; b.strType = "Judge";
    f.nodes = {a, b};
    FlowEdge e; e.strFrom = "图像源"; e.strTo = "判定"; f.edges = {e};
    return f;
}
void writePng(const QString& strPath) {
    HalconCpp::HImage ho;
    ho.GenImageConst("byte", 64, 48);
    ho.WriteImage("png", 0, strPath.toStdString().c_str());
}
}   // namespace

TEST_CASE("③ P3 BatchRunner: 注入校验件——含发送结果的流程每张都拦下、判 OK，每张新建一份；没注入照旧因「未配置通信」判不合格") {
    // 20260927 ZJH ③ P3：原先批跑从不给 rc.pComm 赋值，方案里有发送结果 / PLC 写的流程每张都判 NG，「按图集」定限全是 NG 样本
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QDir d(tmp.path());
    writePng(d.filePath("a.png"));
    writePng(d.filePath("b.png"));
    ImageSet set;
    QString strErr;
    REQUIRE(scanImageSet(tmp.path(), &set, &strErr));
    Flow f = cameraFlow();
    FlowNode send; send.strName = "发送"; send.strType = "SendResult";
    send.params.set("channel", "plc1"); send.params.set("template", "R");
    f.nodes << send;
    FlowEdge e; e.strFrom = "图像源"; e.strTo = "发送"; f.edges << e;
    BatchRunner runner(reg());
    const QVector<BatchItemResult> resNone = runner.runSync(f, QStringLiteral("工位1"), set.vecEntries);
    REQUIRE(resNone.size() == 2);
    CHECK(resNone[0].bRan);
    CHECK_FALSE(resNone[0].bOk);   // 没注入：发送结果报「未配置通信」，这一张判不合格（与改动前一致）
    int nMade = 0;                 // 造了几份校验件
    runner.setTrialDryRunProvider([&nMade] { ++nMade; return std::make_shared<quartz::test::FakeDryRun>(); });
    const QVector<BatchItemResult> res = runner.runSync(f, QStringLiteral("工位1"), set.vecEntries);
    REQUIRE(res.size() == 2);
    CHECK(res[0].bOk);   // 拦下：节点照常跑完
    CHECK(res[1].bOk);
    CHECK(nMade == 2);   // 每张新建一份（从站的试跑映像不跨张沿用）
}

TEST_CASE("③ P4 BatchRunner: 按工位注入标定——像素转物理不再报「没有标定」；不注入照旧报") {
    // 20260927 ZJH ③ P4：批跑只拿到工位名，标定文件由组合根按当前方案查（与产线 StationRunner 装的同一个）
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QDir d(tmp.path());
    writePng(d.filePath("a.png"));
    ImageSet set;
    QString strErr;
    REQUIRE(scanImageSet(tmp.path(), &set, &strErr));
    const QString strCalib = d.filePath("s1.calib.json");
    CalibTable calib;
    REQUIRE(calib.setScale(0.05, &strErr));
    REQUIRE_MESSAGE(calib.save(strCalib, &strErr), strErr.toStdString());
    Flow f = cameraFlow();
    FlowNode conv; conv.strName = "换算"; conv.strType = "PixelToPhysical"; conv.params.set("nodeA", "图像源");
    f.nodes << conv;
    FlowEdge e; e.strFrom = "图像源"; e.strTo = "换算"; f.edges << e;
    const auto fnConvError = [](const BatchItemResult& r) {   // 「换算」这一张的报错
        for (const NodeBrief& b : r.pDisplay->nodes) {
            if (b.strNode == QStringLiteral("换算")) return b.strError;
        }
        return QStringLiteral("（没有这个节点）");
    };
    BatchRunner runner(reg());
    QVector<BatchItemResult> res = runner.runSync(f, QStringLiteral("工位1"), set.vecEntries);
    REQUIRE(res.size() == 1);
    REQUIRE(res[0].pDisplay);
    CHECK(fnConvError(res[0]).contains(QStringLiteral("没有标定")));   // 不注入：照旧（与改动前一致）
    QStringList lstAsked;   // 组合根被问了哪个工位
    runner.setCalibrationProvider([&lstAsked, strCalib](const QString& strStation) { lstAsked << strStation; return strCalib; });
    res = runner.runSync(f, QStringLiteral("工位1"), set.vecEntries);
    REQUIRE(res.size() == 1);
    REQUIRE(res[0].pDisplay);
    CHECK_FALSE(fnConvError(res[0]).contains(QStringLiteral("没有标定")));   // 拿到了标定（上游缺端点另有报错，那不是这里要管的）
    CHECK(lstAsked == QStringList{QStringLiteral("工位1")});
}

TEST_CASE("BatchRunner: 同步批跑——两张好图跑通，坏文件记失败往下走，汇总按原判定算误判") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QDir d(tmp.path());
    writePng(d.filePath("OK_a.png"));
    writePng(d.filePath("NG_b.png"));
    ImageSet set;
    QString strErr;
    REQUIRE(scanImageSet(tmp.path(), &set, &strErr));
    ImageSetEntry bad; bad.strPath = d.filePath("missing.png"); bad.strName = "missing.png"; bad.nHint = -1;
    QVector<ImageSetEntry> vec = set.vecEntries;
    vec.push_back(bad);
    BatchRunner runner(reg());
    const QVector<BatchItemResult> res = runner.runSync(cameraFlow(), QStringLiteral("工位1"), vec);
    REQUIRE(res.size() == 3);
    CHECK(res[0].bRan); CHECK(res[0].bOk);        // 只有图像源 + 判定：跑通即 OK
    CHECK(res[0].pDisplay);
    CHECK(res[1].bRan); CHECK(res[1].bOk);
    CHECK_FALSE(res[2].bRan);
    CHECK(res[2].strError.contains("读图失败"));
    const BatchSummary s = batchSummaryOf(res);
    CHECK(s.nTotal == 3); CHECK(s.nRan == 2); CHECK(s.nOk == 2); CHECK(s.nNg == 0); CHECK(s.nFailed == 1);
    CHECK(s.nHinted == 2);
    CHECK(s.nMismatch == 1);   // NG_b 原判定 NG，现判定 OK → 误判
    // 帧：文件图自有内存，件号从条目带
    ImageSetEntry e = set.vecEntries[0]; e.nPartNo = 42;
    const quartz::abi::FramePtr pFrame = BatchRunner::frameFromFile(e, &strErr);
    REQUIRE(pFrame);
    CHECK(pFrame->nPartNo == 42);
    CHECK(pFrame->hoImage.Width() == 64);
    CHECK_FALSE(BatchRunner::frameFromFile(bad, &strErr));
}

TEST_CASE("BatchRunner: 异步 start——进度、逐张、完成三条信号在事件循环里到齐；忙时拒绝") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QDir d(tmp.path());
    writePng(d.filePath("a.png"));
    writePng(d.filePath("b.png"));
    ImageSet set;
    QString strErr;
    REQUIRE(scanImageSet(tmp.path(), &set, &strErr));
    BatchRunner runner(reg());
    int nItems = 0, nProgress = 0;
    bool bFinished = false, bCancelled = true;
    QVector<BatchItemResult> vecFinal;
    QObject::connect(&runner, &BatchRunner::itemDone, [&](int, const BatchItemResult&) { ++nItems; });
    QObject::connect(&runner, &BatchRunner::progress, [&](int, int) { ++nProgress; });
    QObject::connect(&runner, &BatchRunner::finished, [&](const QVector<BatchItemResult>& v, bool bC) { bFinished = true; bCancelled = bC; vecFinal = v; });
    REQUIRE(runner.start(cameraFlow(), QStringLiteral("工位1"), set.vecEntries));
    CHECK(runner.busy());
    CHECK_FALSE(runner.start(cameraFlow(), QStringLiteral("工位1"), set.vecEntries));   // 忙时拒绝
    for (int i = 0; i < 400 && !bFinished; ++i) { QCoreApplication::processEvents(QEventLoop::AllEvents, 50); QThread::msleep(10); }
    REQUIRE(bFinished);
    CHECK_FALSE(bCancelled);
    CHECK(nItems == 2);
    CHECK(nProgress >= 3);   // 0/2、1/2、2/2
    CHECK(vecFinal.size() == 2);
    CHECK_FALSE(runner.busy());
}

TEST_CASE("A3 BatchRunner: the item hook sees each run's images and input bases (sync and async), unreadable files are not hooked; stop-after runs only up to that node") {
    // 20261027 ZJH A3（评审 I3 / I6）：样本库挑图靠逐张回调当场裁图（批跑器不留帧），每张只跑到 AI 工具
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QDir d(tmp.path());
    writePng(d.filePath("a.png"));
    writePng(d.filePath("b.png"));
    ImageSet set;
    QString strErr;
    REQUIRE(scanImageSet(tmp.path(), &set, &strErr));
    QVector<ImageSetEntry> vec = set.vecEntries;
    ImageSetEntry bad; bad.strPath = d.filePath("missing.png"); bad.strName = "missing.png";
    vec.insert(1, bad);   // 20261027 ZJH 中间夹一张读不了的
    BatchRunner runner(reg());
    QStringList lstHooked;     // 回调到的文件名
    QStringList lstNodesRan;   // 最后一张报告里的节点
    bool bImage = false, bBase = false;
    runner.setItemHook([&](int, const ImageSetEntry& e, const LocalRunResult& r) {
        lstHooked << e.strName;
        bImage = r.images.contains(QStringLiteral("图像源.image"));
        bBase = r.report.inputBases.contains(QStringLiteral("图像源"));
        lstNodesRan.clear();
        for (const NodeReport& n : r.report.nodes) lstNodesRan << n.strName;
    });
    QVector<BatchItemResult> res = runner.runSync(cameraFlow(), QStringLiteral("工位1"), vec);
    REQUIRE(res.size() == 3);
    CHECK(lstHooked == QStringList{set.vecEntries[0].strName, set.vecEntries[1].strName});
    CHECK(bImage);
    CHECK(bBase);
    CHECK(lstNodesRan.contains(QStringLiteral("判定")));   // 20261027 ZJH 缺省整条跑
    // 20261027 ZJH 只跑到图像源：判定不在报告里
    runner.setStopAfter(QStringLiteral("图像源"));
    lstHooked.clear();
    res = runner.runSync(cameraFlow(), QStringLiteral("工位1"), vec);
    CHECK(lstHooked.size() == 2);
    CHECK(lstNodesRan == QStringList{QStringLiteral("图像源")});
    // 20261027 ZJH 异步同样回调（主线程，在 itemDone 之前）
    lstHooked.clear();
    int nItemsAtHook = -1;   // 20261027 ZJH 第一次回调时 itemDone 发过几次
    int nItems = 0;
    bool bFinished = false;
    QObject::connect(&runner, &BatchRunner::itemDone, [&](int, const BatchItemResult&) { ++nItems; });
    QObject::connect(&runner, &BatchRunner::finished, [&](const QVector<BatchItemResult>&, bool) { bFinished = true; });
    runner.setItemHook([&](int, const ImageSetEntry& e, const LocalRunResult&) {
        if (nItemsAtHook < 0) nItemsAtHook = nItems;
        lstHooked << e.strName;
    });
    REQUIRE(runner.start(cameraFlow(), QStringLiteral("工位1"), vec));
    for (int i = 0; i < 400 && !bFinished; ++i) { QCoreApplication::processEvents(QEventLoop::AllEvents, 50); QThread::msleep(10); }
    REQUIRE(bFinished);
    CHECK(lstHooked.size() == 2);
    CHECK(nItemsAtHook == 0);
    CHECK(nItems == 3);
    // 20261027 ZJH A3 评审二：图像源指名相机（多相机工位）时，读进来的帧要记成那台，不然一张都认不出
    Flow fCam = cameraFlow();
    fCam.nodes[0].params.set("camera", "CamB");
    BatchRunner runner2(reg());
    QVector<BatchItemResult> resCam = runner2.runSync(fCam, QStringLiteral("工位1"), set.vecEntries);
    REQUIRE(resCam.size() == 2);
    CHECK_FALSE(resCam[0].bOk);   // 20261027 ZJH 帧记成「图集」：图像源要 CamB，认不出
    runner2.setFrameCamera(QStringLiteral("CamB"));
    resCam = runner2.runSync(fCam, QStringLiteral("工位1"), set.vecEntries);
    REQUIRE(resCam.size() == 2);
    CHECK(resCam[0].bOk);
    CHECK(BatchRunner::frameFromFile(set.vecEntries[0], &strErr, QStringLiteral("CamB"))->strCamera == QStringLiteral("CamB"));
}
