// 20260908 ZJH U1-d：本地执行器——文件来源整条跑通/无帧可跑；相机来源无帧报错不执行；stopAfter；文件夹逐张前进（实例缓存）；
// 改参数不重建（下标延续）、改拓扑重建；源图回填；异步 start/finished
#include <doctest/doctest.h>
#include "LocalFlowRunner.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "PathExpand.h"
#include <QCoreApplication>
#include <QElapsedTimer>
using namespace quartz;
using namespace quartz::ui;
using namespace quartz::vision;
namespace {
ToolRegistry& reg() { static ToolRegistry s; static bool b = false; if (!b) { PluginHost h; h.loadAll(QCoreApplication::applicationDirPath() + "/plugins/tools", s); b = true; } return s; }
Flow makeFlow(const QString& strSource, const QString& strPath) {
    Flow f;
    FlowNode a; a.strName = "图像源"; a.strType = "ImageSource";
    a.params.set("source", strSource); a.params.set("imageFile", strPath);
    FlowNode b; b.strName = "判定"; b.strType = "Judge";
    f.nodes = {a, b};
    FlowEdge e; e.strFrom = "图像源"; e.strTo = "判定"; f.edges = {e};
    return f;
}
const QString kImg = "${HALCONEXAMPLES}/images/brake_disk/brake_disk_bike_01.png";
const QString kDir = "${HALCONEXAMPLES}/images/brake_disk";
}
TEST_CASE("LocalFlowRunner: 文件来源无帧可跑，源图回填，stopAfter，相机来源无帧报错") {
    LocalFlowRunner r(reg());
    LocalRunRequest q; q.flow = makeFlow("file", kImg); q.strStation = "工位1";
    LocalRunResult res = r.runSync(q);
    REQUIRE(res.bOk);
    CHECK(res.report.nodes.size() == 2);
    REQUIRE(res.view.pFrame);
    CHECK(res.view.pFrame->hoImage.Width() > 64);           // 源图回填：算子看到的文件图
    REQUIRE(res.view.pDisplay);
    CHECK(res.view.pDisplay->nodes.size() == 2);
    CHECK(res.view.bHasFrame);
    q.strStopAfter = "图像源";
    res = r.runSync(q);
    REQUIRE(res.bOk);
    CHECK(res.report.nodes.size() == 1);
    CHECK(res.view.pDisplay->nodes.size() == 1);
    LocalRunRequest cam; cam.flow = makeFlow("camera", ""); cam.strStation = "工位1";
    res = r.runSync(cam);
    CHECK_FALSE(res.bOk);
    CHECK(res.strError.contains("相机来源"));
    CHECK(LocalFlowRunner::cameraSourceNodeWithoutFrame(cam.flow, false) == "图像源");
    CHECK(LocalFlowRunner::cameraSourceNodeWithoutFrame(cam.flow, true).isEmpty());
    CHECK(LocalFlowRunner::cameraSourceNodeWithoutFrame(q.flow, false).isEmpty());
    // 20260909 ZJH 修复轮1 C1 回归：相机来源+带帧——源图回填必须继承 pFrame 的元数据与 pKeepAlive（而不是
    // 默认构造一个空 Frame），否则相机帧像素背后的池块引用丢了，池释放后 view.pFrame->hoImage 就是悬空内存
    auto pCamFrame = std::make_shared<abi::Frame>();
    pCamFrame->nPartNo = 7;
    pCamFrame->pKeepAlive = std::make_shared<int>(42);   // 哨兵对象：只用来验证 pKeepAlive 被原样带过去（同一控制块）
    pCamFrame->hoImage.ReadImage(abi::expandEnv(kImg).toStdString().c_str());   // 给个真实可用的像素，跑 ImageSourceTool 不会因空图炸
    LocalRunRequest camWithFrame; camWithFrame.flow = makeFlow("camera", ""); camWithFrame.strStation = "工位1"; camWithFrame.pFrame = pCamFrame;
    LocalRunResult resCam = r.runSync(camWithFrame);
    REQUIRE(resCam.bOk);
    REQUIRE(resCam.view.pFrame);
    CHECK(resCam.view.pFrame->nPartNo == 7);
    CHECK(resCam.view.pFrame->pKeepAlive == pCamFrame->pKeepAlive);
}
TEST_CASE("LocalFlowRunner: 文件夹来源连续 runSync 逐张前进；改参数保留实例；改拓扑重建") {
    LocalFlowRunner r(reg());
    LocalRunRequest q; q.flow = makeFlow("folder", kDir); q.strStation = "工位1";
    LocalRunResult a = r.runSync(q); REQUIRE(a.bOk);
    LocalRunResult b = r.runSync(q); REQUIRE(b.bOk);
    // 同一实例：ImageSource 的 sourceFile 输出经结果表进不了 RecordView，改用运行序号与文件名断言：
    // 两次结果的 pFrame 不是同一张（文件夹逐张前进，第 1、2 张内容不同）
    CHECK(a.view.nRunSeq != b.view.nRunSeq);
    CHECK(a.strSourceFile.contains("01"));
    CHECK(b.strSourceFile.contains("02"));
    CHECK(LocalFlowRunner::topologyKey(q.flow) == LocalFlowRunner::topologyKey(q.flow));
    Flow f2 = q.flow; f2.node("判定")->params.set("dummy", 1);   // 参数变、拓扑不变
    CHECK(LocalFlowRunner::topologyKey(f2) == LocalFlowRunner::topologyKey(q.flow));
    Flow f3 = q.flow; f3.edges.clear();                          // 拓扑变
    CHECK(LocalFlowRunner::topologyKey(f3) != LocalFlowRunner::topologyKey(q.flow));
    // 20260909 ZJH 修复轮1 I1 回归：边集合相同、数组顺序不同——topologyKey 必须不同。Flow::predecessors() 按
    // flow.edges 出现的原始顺序返回前驱，FlowEngine::run 用 predecessors().first() 取基准坐标系，边序变了
    // 就必须重建 FlowInstance；对边排序会把这种顺序差异抹平，误判成"拓扑没变，只 applyParams"
    FlowNode na; na.strName = "A"; na.strType = "ImageSource";
    FlowNode nb; nb.strName = "B"; nb.strType = "ImageSource";
    FlowNode nc; nc.strName = "C"; nc.strType = "Judge";
    FlowEdge eA; eA.strFrom = "A"; eA.strTo = "C";
    FlowEdge eB; eB.strFrom = "B"; eB.strTo = "C";
    Flow fOrderA; fOrderA.nodes = {na, nb, nc}; fOrderA.edges = {eA, eB};
    Flow fOrderB; fOrderB.nodes = {na, nb, nc}; fOrderB.edges = {eB, eA};   // 同一边集合，数组顺序相反
    CHECK(LocalFlowRunner::topologyKey(fOrderA) != LocalFlowRunner::topologyKey(fOrderB));
}
TEST_CASE("LocalFlowRunner: start 异步完成并在主线程发 finished") {
    LocalFlowRunner r(reg());
    LocalRunRequest q; q.flow = makeFlow("file", kImg); q.strStation = "工位1";
    bool bDone = false; LocalRunResult got;
    QObject::connect(&r, &LocalFlowRunner::finished, [&](const LocalRunResult& res) { bDone = true; got = res; });
    r.start(q);
    CHECK(r.busy());
    QElapsedTimer t; t.start();
    while (!bDone && t.elapsed() < 10000) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    REQUIRE(bDone);
    CHECK(got.bOk);
    CHECK_FALSE(r.busy());
}
