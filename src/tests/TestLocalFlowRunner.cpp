// 20260908 ZJH U1-d：本地执行器——文件来源整条跑通/无帧可跑；相机来源无帧报错不执行；stopAfter；文件夹逐张前进（实例缓存）；
// 改参数不重建（下标延续）、改拓扑重建；源图回填；异步 start/finished
#include <doctest/doctest.h>
#include "CalibTable.h"      // 20260927 ZJH ③ P4：写一份比例标定当本工位标定
#include "FakeTrialComm.h"   // 20260927 ZJH ③：假校验件（与 TestTrialComm 共用）
#include "PerInstanceFakes.h"   // 20260928 ZJH ⑤b P4：逐个检测的假源 / 假量测（与 TestPerInstanceEngine 共用）
#include "LocalFlowRunner.h"
#include "CavityTeach.h"      // 20260928 ZJH ⑤b P6b：穴位示教两条路（临时流程 / 真流程反投影）端到端
#include "NodeErrors.h"       // 20260929 ZJH 一个根因一行红：显示包 → 带原因的节点表（与运行画面、历史回看同一出处）
#include <HalconCpp.h>
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "PathExpand.h"
#include "Clock.h"        // 20261101 ZJH P1-1 后续：foundation::nowUs（帧的采集时刻口径）
#include "SetupImage.h"   // 20261101 ZJH P1-1 后续：调机当前图（新旧比较）
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QDateTime>        // 20260927 ZJH ③ P4：推后标定文件的修改时间
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <HalconCpp.h>      // 20260928 ZJH HALCON 优化段 3：读 tsp_thread_num
#include <thread>           // 20260928 ZJH HALCON 优化段 3：另起一条从没设过预算的线程作对照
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
// 20261101 ZJH P1-1 后续（主控 11-01）：文件来源试跑现读的那张图要盖上采集时刻（主机单调时钟 nowUs，同 Frame.h 的口径）——
// 原来没帧时是 0、带着旧预览帧时继承旧时刻，「调机当前图」比新旧时会输给一张更旧的运行格子帧；相机来源照旧继承相机帧的时刻
TEST_CASE("P1-1 LocalFlowRunner: a file source trial stamps its display frame with the host clock, so the setup image picks it over an older run grid frame; a camera frame keeps its own time") {
    LocalFlowRunner r(reg());                                   // 20261101 ZJH 执行器
    auto pRunFrame = std::make_shared<abi::Frame>();            // 20261101 ZJH 运行格子里那一帧（比试跑早）
    pRunFrame->hoImage.ReadImage(abi::expandEnv(kImg).toStdString().c_str());   // 20261101 ZJH 有像素
    pRunFrame->nTsUs = foundation::nowUs();                     // 20261101 ZJH 采集时刻：此刻
    LocalRunRequest q;                                          // 20261101 ZJH 文件来源、没有外部帧
    q.flow = makeFlow("file", kImg);
    q.strStation = "工位1";
    LocalRunResult res = r.runSync(q);
    REQUIRE(res.bOk);
    REQUIRE(res.view.pFrame);
    CHECK(res.view.pFrame->nTsUs > pRunFrame->nTsUs);          // 20261101 ZJH 试跑那张比运行格子的新
    StationDef def;                                             // 20261101 ZJH 同一个工位
    def.strName = "工位1";
    def.flow = q.flow;
    const SetupImage si = setupImageOf(def, "工位1", res.view.pFrame, pRunFrame);   // 20261101 ZJH 编辑器预览帧 = 试跑那张
    CHECK(si.eOrigin == SetupImageOrigin::Editor);
    CHECK(si.pFrame == res.view.pFrame);
    // 20261101 ZJH 带着一张旧预览帧再试跑（文件来源只拿它当节拍）：显示帧照样是这一刻读的，时刻也是这一刻
    auto pOldPreview = std::make_shared<abi::Frame>(*res.view.pFrame);   // 20261101 ZJH 上一次的预览帧
    pOldPreview->nTsUs = 5;                                              // 20261101 ZJH 很旧
    q.pFrame = pOldPreview;
    const qint64 nBefore = foundation::nowUs();                          // 20261101 ZJH 试跑之前
    res = r.runSync(q);
    REQUIRE(res.bOk);
    REQUIRE(res.view.pFrame);
    CHECK(res.view.pFrame->nTsUs >= nBefore);
    // 20261101 ZJH 相机来源带帧：像素是那一帧的，时刻也照它
    auto pCam = std::make_shared<abi::Frame>(*pRunFrame);      // 20261101 ZJH 相机帧
    pCam->nTsUs = 12345;                                       // 20261101 ZJH 相机给的时刻
    LocalRunRequest qc;                                        // 20261101 ZJH 相机来源
    qc.flow = makeFlow("camera", "");
    qc.strStation = "工位1";
    qc.pFrame = pCam;
    const LocalRunResult resCam = r.runSync(qc);
    REQUIRE(resCam.bOk);
    REQUIRE(resCam.view.pFrame);
    CHECK(resCam.view.pFrame->nTsUs == 12345);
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

// 20260918 ZJH 用户 09-18「单个节点运行」（参考 XXVision 卡片上的 ▶）：只跑点名的那一个，上游读上一轮的结果表。
// 用真算子链 图像源 → 预处理 → 下游(预处理)：单跑「下游」时它的 imageFrom 指着「预处理.image」，
// 那张图只可能来自上一轮——这一条正是"上游用缓存"能不能成立的判据
namespace {
Flow chain3() {
    Flow f;
    FlowNode src; src.strName = "图像源"; src.strType = "ImageSource";
    src.params.set("source", "file"); src.params.set("imageFile", kImg);
    FlowNode mid; mid.strName = "预处理"; mid.strType = "Preprocess";
    mid.params.set("imageFrom", "图像源.image");
    FlowNode last; last.strName = "下游"; last.strType = "Preprocess";
    last.params.set("imageFrom", "预处理.image");
    f.nodes = {src, mid, last};
    f.edges = {{"图像源", "预处理"}, {"预处理", "下游"}};
    return f;
}
// 报告里某个节点的状态；没这个节点返回 Skipped 以外的哨兵（用 Aborted 表示"压根不在报告里"，用例据此区分）
abi::ToolStatus statusOf(const LocalRunResult& res, const QString& strNode) {
    for (const vision::NodeReport& nr : res.report.nodes) if (nr.strName == strNode) return nr.status;
    return abi::ToolStatus::Aborted;
}
}   // namespace

TEST_CASE("LocalFlowRunner 09-18: 单个节点运行——只跑那一个，上游用上一轮结果；上游没跑过则退回整条") {
    LocalFlowRunner r(reg());
    LocalRunRequest q; q.flow = chain3(); q.strStation = "工位1";

    // ① 还没跑过就点单跑：上游没有任何结果，必须退化成"运行到此"（跑完整条到那个节点），不能硬着头皮单跑
    q.strOnly = "下游";
    LocalRunResult first = r.runSync(q);
    REQUIRE_MESSAGE(first.bOk, first.strError.toStdString());
    CHECK(first.strRanOnly.isEmpty());                       // 退化了：如实报空，调用方据此措辞
    CHECK(statusOf(first, "图像源") == abi::ToolStatus::Ok);   // 整条都跑了
    CHECK(statusOf(first, "预处理") == abi::ToolStatus::Ok);

    // ② 再点一次单跑：这次上游有结果了，只跑「下游」，另外两个记 Skipped
    LocalRunResult only = r.runSync(q);
    REQUIRE_MESSAGE(only.bOk, only.strError.toStdString());
    CHECK(only.strRanOnly == "下游");
    CHECK(statusOf(only, "下游") == abi::ToolStatus::Ok);       // 它真跑了
    CHECK(statusOf(only, "图像源") == abi::ToolStatus::Skipped);  // 上游没重跑
    CHECK(statusOf(only, "预处理") == abi::ToolStatus::Skipped);
    // 单跑出来的结果是真结果，不是空壳：下游这一轮确实产出了自己的图
    CHECK(only.scalars.contains("下游.mean"));

    // ③ 改拓扑（加一个节点）再单跑：上一轮那张表描述的是另一份流程，必须整份丢掉、退回整条
    FlowNode extra; extra.strName = "旁支"; extra.strType = "Preprocess";
    extra.params.set("imageFrom", "图像源.image");
    q.flow.nodes.push_back(extra);
    q.flow.edges.push_back({"图像源", "旁支"});
    LocalRunResult afterEdit = r.runSync(q);
    REQUIRE_MESSAGE(afterEdit.bOk, afterEdit.strError.toStdString());
    CHECK(afterEdit.strRanOnly.isEmpty());
    CHECK(statusOf(afterEdit, "图像源") == abi::ToolStatus::Ok);

    // ④ 拓扑稳定之后再单跑：又能只跑那一个了
    LocalRunResult onlyAgain = r.runSync(q);
    CHECK(onlyAgain.strRanOnly == "下游");
    CHECK(statusOf(onlyAgain, "图像源") == abi::ToolStatus::Skipped);

    // ⑤ 不点名（strOnly 空）：老行为一字不变，整条跑
    q.strOnly.clear();
    LocalRunResult whole = r.runSync(q);
    REQUIRE(whole.bOk);
    CHECK(whole.strRanOnly.isEmpty());
    CHECK(statusOf(whole, "图像源") == abi::ToolStatus::Ok);
    CHECK(statusOf(whole, "预处理") == abi::ToolStatus::Ok);
}

// 20260918 ZJH 用户 09-18 节点勾选：停用的节点在本地试跑里同样跳过，且**出图的那个会把上游的图转发下去**——
// 这条在执行器这一层再钉一次（引擎那侧已有用例）：现场就是在编辑器里勾掉预处理然后点试跑的
TEST_CASE("LocalFlowRunner 09-18: 勾掉中间那个出图节点，下游照常跑") {
    LocalFlowRunner r(reg());
    LocalRunRequest q; q.flow = chain3(); q.strStation = "工位1";
    q.flow.node("预处理")->bEnabled = false;
    LocalRunResult res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    CHECK(statusOf(res, "预处理") == abi::ToolStatus::Skipped);
    CHECK(statusOf(res, "下游") == abi::ToolStatus::Ok);       // 读到了转发过来的图
    REQUIRE(res.view.pDisplay);
    CHECK(res.view.pDisplay->bOk);                            // 停用不拉低整体判定

    // 20260918 ZJH 接着单跑「下游」：它的前驱「预处理」是**停用**的（所以不在"上一轮跑过"的名单里），
    // 但上一轮引擎已经把图转发进了它的 image 键、留在缓存表里——单跑照样读得到，不该退化成整条重跑。
    // 这正是"勾掉预处理 → 调下游参数"这条最常见路径的手感：不加这条规则，两个功能凑在一起反而更慢
    q.strOnly = "下游";
    LocalRunResult onlyAfterDisable = r.runSync(q);
    REQUIRE_MESSAGE(onlyAfterDisable.bOk, onlyAfterDisable.strError.toStdString());
    CHECK(onlyAfterDisable.strRanOnly == "下游");
    CHECK(statusOf(onlyAfterDisable, "图像源") == abi::ToolStatus::Skipped);
    CHECK(statusOf(onlyAfterDisable, "下游") == abi::ToolStatus::Ok);
}

// 20260927 ZJH ④ P0（评审推断、先红后绿）：拓扑键不含停用状态，缓存命中时只 applyParams——实例快照里的 bEnabled
// 原先不跟着勾选走，画布上勾掉一个节点再试跑，引擎读到的还是旧值，照跑不误（J1「停用判定判 NG」在试跑里也就看不见）
TEST_CASE("④ LocalFlowRunner: 实例缓存命中时，勾选 / 取消停用照样生效") {
    LocalFlowRunner r(reg());
    LocalRunRequest q; q.flow = chain3(); q.strStation = "工位1";
    LocalRunResult first = r.runSync(q);                              // 第一轮建实例：三个都启用
    REQUIRE_MESSAGE(first.bOk, first.strError.toStdString());
    CHECK(statusOf(first, "预处理") == abi::ToolStatus::Ok);
    q.flow.node("预处理")->bEnabled = false;                          // 拓扑不变（缓存命中），只勾掉中间那个
    LocalRunResult second = r.runSync(q);
    REQUIRE_MESSAGE(second.bOk, second.strError.toStdString());
    CHECK(statusOf(second, "预处理") == abi::ToolStatus::Skipped);    // 缺陷时这里还是 Ok
    q.flow.node("预处理")->bEnabled = true;                           // 再勾回来
    LocalRunResult third = r.runSync(q);
    REQUIRE_MESSAGE(third.bOk, third.strError.toStdString());
    CHECK(statusOf(third, "预处理") == abi::ToolStatus::Ok);
}

// 20260927 ZJH ④ 条件跳过：单跑时上一轮「不适用」的前驱算就绪（同停用），不必退化成整条重跑；
// 目标自己上一轮不适用也允许单跑——引擎照上一轮结论记「不适用、换一张图再调」，算子不被调
TEST_CASE("④ LocalFlowRunner: 不适用的前驱算就绪；目标不适用照样单跑并提示换图") {
    LocalFlowRunner r(reg());
    LocalRunRequest q; q.strStation = "工位1";
    Flow f;
    FlowNode src; src.strName = "图像源"; src.strType = "ImageSource";
    src.params.set("source", "file"); src.params.set("imageFile", kImg);
    FlowNode gate; gate.strName = "门"; gate.strType = "Condition";   // 永远不放行（文件名对不上），勾了落空也算合格
    gate.params.set("op", "equals"); gate.params.set("source", "图像源.sourceFile"); gate.params.set("value", "不可能的文件名");
    gate.params.set("allowNone", true);
    FlowNode branch; branch.strName = "分支"; branch.strType = "Preprocess"; branch.params.set("imageFrom", "图像源.image");
    FlowNode join; join.strName = "汇合"; join.strType = "Preprocess"; join.params.set("imageFrom", "图像源.image");
    f.nodes = {src, gate, branch, join};
    f.edges = {{"图像源", "门"}, {"门", "分支"}, {"分支", "汇合"}, {"图像源", "汇合"}};
    q.flow = f;
    LocalRunResult full = r.runSync(q);
    REQUIRE_MESSAGE(full.bOk, full.strError.toStdString());
    CHECK(statusOf(full, "分支") == abi::ToolStatus::Skipped);
    CHECK(statusOf(full, "汇合") == abi::ToolStatus::Ok);
    // 单跑汇合：前驱「分支」上一轮不适用（不在「跑过」名单里），照样就绪——真单跑，不退化成整条
    q.strOnly = "汇合";
    LocalRunResult onlyJoin = r.runSync(q);
    REQUIRE_MESSAGE(onlyJoin.bOk, onlyJoin.strError.toStdString());
    CHECK(onlyJoin.strRanOnly == "汇合");
    CHECK(statusOf(onlyJoin, "汇合") == abi::ToolStatus::Ok);
    // 单跑分支（它自己上一轮不适用）：允许单跑，记不适用并提示换图
    q.strOnly = "分支";
    LocalRunResult onlyBranch = r.runSync(q);
    REQUIRE_MESSAGE(onlyBranch.bOk, onlyBranch.strError.toStdString());
    CHECK(onlyBranch.strRanOnly == "分支");
    CHECK(statusOf(onlyBranch, "分支") == abi::ToolStatus::Skipped);
    bool bHint = false;
    for (const vision::NodeReport& nr : onlyBranch.report.nodes) {
        if (nr.strName == "分支") bHint = nr.strErr.contains(QStringLiteral("换一张"));
    }
    CHECK(bHint);
}

// 20260925 ZJH B5：结果带回各节点写出的图（句柄），供预览切「输入 / 输出」。三件事：
// ① 整条跑完，链上每个出图节点的图都在；② 「运行到此」没跑到的节点不收；
// ③ 单跑模式下表是上一轮留下的——这一轮失败的节点，表里还躺着它上一轮的旧图，那张**不能**收
TEST_CASE("LocalFlowRunner B5: 结果带回各节点的输出图，没跑到与跑失败的不收") {
    LocalFlowRunner r(reg());
    LocalRunRequest q; q.flow = chain3(); q.strStation = "工位1";
    LocalRunResult res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    CHECK(res.images.contains("图像源.image"));
    CHECK(res.images.contains("预处理.image"));
    REQUIRE(res.images.contains("下游.image"));
    REQUIRE(res.view.pFrame);
    CHECK(res.images.value("下游.image").Width() == res.view.pFrame->hoImage.Width());   // 同一条链，图幅不变

    q.strStopAfter = "预处理";   // 运行到此：下游这一轮没跑
    res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    CHECK(res.images.contains("预处理.image"));
    CHECK_FALSE(res.images.contains("下游.image"));

    q.strStopAfter.clear();      // 先整条跑一遍，让缓存表里有「下游.image」
    res = r.runSync(q);
    REQUIRE(res.images.contains("下游.image"));
    q.flow.node("下游")->params.set("imageFrom", "不存在.image");   // 再让下游读一个不存在的键 → 这一轮失败
    q.strOnly = "下游";
    res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    CHECK(statusOf(res, "下游") == abi::ToolStatus::BadInput);
    CHECK_FALSE(res.images.contains("下游.image"));   // 表里那张是上一轮的旧图
    CHECK(res.images.contains("预处理.image"));         // 上游这一轮没跑（Skipped），它留在表里的图就是下游读的那张，照收
}

// 20260925 ZJH P3 复查 R10：单跑时表是上一轮留下的——单跑中间那个节点，它**下游**这一轮根本没跑（不在报告里），
// 表里躺着的是上一轮按旧上游算出来的图。原先缺席按 Skipped 算、照收，切到下游点「输出」看到的是旧结论
TEST_CASE("P3 复查 R10: 单跑中间节点，下游没跑到的旧图不收") {
    LocalFlowRunner r(reg());
    LocalRunRequest q; q.flow = chain3(); q.strStation = "工位1";
    LocalRunResult res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    REQUIRE(res.images.contains("下游.image"));
    q.strOnly = "预处理";   // 单跑中间那个
    res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    REQUIRE(res.strRanOnly == "预处理");
    CHECK(res.images.contains("预处理.image"));       // 这一轮跑的
    CHECK(res.images.contains("图像源.image"));       // 上游（报告里是 Skipped），它的图就是预处理这一轮读的那张
    CHECK_FALSE(res.images.contains("下游.image"));   // 下游这一轮没跑，表里那张是旧的
}

TEST_CASE("③ LocalFlowRunner: 注入试跑通信——发送结果拦下并记在节点名下、状态 Ok；PLC 读失败并说清楚；没注入照旧报「未配置通信」") {
    // 20260927 ZJH ③：原先试跑从不给 rc.pComm 赋值，方案配了通信也报「本方案未配置通信」、整条判 NG、报文看不到
    LocalFlowRunner r(reg());
    Flow f = makeFlow("file", kImg);   // 图像源 → 判定
    FlowNode send; send.strName = "发送"; send.strType = "SendResult";
    send.params.set("channel", "plc1"); send.params.set("template", "R,{station}");
    FlowNode read; read.strName = "读"; read.strType = "PlcRead";
    read.params.set("channel", "plc1"); read.params.set("address", 20);
    f.nodes << send << read;
    FlowEdge e1; e1.strFrom = "图像源"; e1.strTo = "发送";
    FlowEdge e2; e2.strFrom = "图像源"; e2.strTo = "读";
    f.edges << e1 << e2;
    const auto fnStatusOf = [](const LocalRunResult& res, const QString& strNode) -> const vision::NodeReport* {
        for (const vision::NodeReport& nr : res.report.nodes) {
            if (nr.strName == strNode) return &nr;
        }
        return nullptr;
    };
    LocalRunRequest q; q.flow = f; q.strStation = "工位1";
    // 没注入通信安排：与改动前逐字一致（单测 / 旧路径）
    LocalRunResult res0 = r.runSync(q);
    REQUIRE_MESSAGE(res0.bOk, res0.strError.toStdString());
    REQUIRE(fnStatusOf(res0, "发送"));
    CHECK(fnStatusOf(res0, "发送")->status == abi::ToolStatus::Failed);
    CHECK(fnStatusOf(res0, "发送")->strErr.contains("未配置通信"));
    CHECK(res0.outputs.isEmpty());
    // 注入拦截模式
    q.comm.pDryRun = std::make_shared<test::FakeDryRun>();
    LocalRunResult res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    REQUIRE(fnStatusOf(res, "发送"));
    CHECK(fnStatusOf(res, "发送")->status == abi::ToolStatus::Ok);                 // 拦下：节点照常跑完
    REQUIRE(fnStatusOf(res, "读"));
    CHECK(fnStatusOf(res, "读")->status == abi::ToolStatus::Failed);               // 不给占位值：失败并说清楚
    CHECK(fnStatusOf(res, "读")->strErr.contains("试跑不读 PLC"));
    REQUIRE(res.outputs.size() == 2);
    const TrialOutput* pSend = nullptr;   // 发送那一条
    for (const TrialOutput& out : res.outputs) {
        if (out.strNode == "发送") pSend = &out;
    }
    REQUIRE(pSend != nullptr);                                    // 节点名由引擎的节点开始回调标上
    CHECK(pSend->kind == TrialOutput::Kind::SendBytes);
    CHECK(pSend->bytes.startsWith(QByteArray("<R,")));            // 假外壳 + 模板展开后的载荷
    CHECK(QString::fromUtf8(pSend->bytes).contains("工位1"));     // {station} 展开成了工位名
    CHECK_FALSE(pSend->bLive);
}

TEST_CASE("③ P4 LocalFlowRunner: 注入本工位标定——像素转物理拿到 mm/px；重新标定后下一轮拿到新值；没标定 / 文件缺失照产线报「没有标定」") {
    // 20260927 ZJH ③ P4：原先试跑从不注入 rc.pCalib，工位明明标定过，像素转物理在试跑里也必报「本工位没有标定」
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strCalib = QDir(tmp.path()).filePath("s1.calib.json");
    vision::CalibTable calib;   // 一份比例标定：0.05 mm/px
    QString strErr;
    REQUIRE(calib.setScale(0.05, &strErr));
    REQUIRE_MESSAGE(calib.save(strCalib, &strErr), strErr.toStdString());
    LocalFlowRunner r(reg());
    Flow f = makeFlow("file", kImg);   // 图像源 → 判定
    FlowNode conv; conv.strName = "换算"; conv.strType = "PixelToPhysical";
    conv.params.set("nodeA", "图像源");   // 上游读不到端点也没关系：mm/px 在读上游之前就写进结果表
    f.nodes << conv;
    FlowEdge e; e.strFrom = "图像源"; e.strTo = "换算"; f.edges << e;
    const auto fnReportOf = [](const LocalRunResult& res) -> const vision::NodeReport* {
        for (const vision::NodeReport& nr : res.report.nodes) {
            if (nr.strName == "换算") return &nr;
        }
        return nullptr;
    };
    LocalRunRequest q; q.flow = f; q.strStation = "工位1";
    // 没带标定：与产线同口径（ConfigError「本工位没有标定」），绝不退化成 1 mm/px
    LocalRunResult res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    REQUIRE(fnReportOf(res));
    CHECK(fnReportOf(res)->status == abi::ToolStatus::ConfigError);
    CHECK(fnReportOf(res)->strErr.contains("没有标定"));
    // 带上本工位标定：节点拿到 0.05
    q.strCalibration = strCalib;
    res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    REQUIRE(res.scalars.contains("换算.mmPerPixel"));
    REQUIRE_FALSE(res.scalars.value("换算.mmPerPixel").isEmpty());
    CHECK(res.scalars.value("换算.mmPerPixel").first().toDouble() == doctest::Approx(0.05));
    // 重新标定（同一个路径改写）：下一轮必须拿到新值——只按路径缓存会一直用旧的。显式把修改时间推后，免得文件系统的时间精度吃掉差别
    REQUIRE(calib.setScale(0.1, &strErr));
    REQUIRE_MESSAGE(calib.save(strCalib, &strErr), strErr.toStdString());
    {
        QFile file(strCalib);
        REQUIRE(file.open(QIODevice::ReadWrite));
        REQUIRE(file.setFileTime(QDateTime::currentDateTime().addSecs(60), QFileDevice::FileModificationTime));
    }
    res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    REQUIRE_FALSE(res.scalars.value("换算.mmPerPixel").isEmpty());
    CHECK(res.scalars.value("换算.mmPerPixel").first().toDouble() == doctest::Approx(0.1));
    // 文件缺失：装不上就不注入，照产线报「没有标定」
    q.strCalibration = QDir(tmp.path()).filePath("missing.calib.json");
    res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    REQUIRE(fnReportOf(res));
    CHECK(fnReportOf(res)->status == abi::ToolStatus::ConfigError);
    CHECK(fnReportOf(res)->strErr.contains("没有标定"));
}

// 20260929 ZJH ③ 修复（P4-3，先红后绿）：单跑复用上一轮那张表原来只认拓扑——编辑器 / 节点设置窗口的执行器建一次用到底，
// 换到同拓扑的另一个工位（跨工位复制粘贴）、重新标定、换了工作图之后点单跑，读的还是上一轮那张表：
// 别的工位 / 旧标定 / 旧图的上游结果，结果看着「跑通了」
TEST_CASE("③ P4-3 LocalFlowRunner: 单跑复用上一轮的表还要同一工位、同一份标定、同一张输入帧") {
    LocalFlowRunner r(reg());
    LocalRunRequest q; q.flow = chain3(); q.strStation = QStringLiteral("工位1");
    REQUIRE(r.runSync(q).bOk);   // 工位1 整条跑一遍，表里有上游结果
    q.strOnly = QStringLiteral("下游");
    // ① 换到同拓扑的另一个工位：不能拿工位1 的表单跑
    q.strStation = QStringLiteral("工位2");
    LocalRunResult res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    CHECK(res.strRanOnly.isEmpty());                              // 缺陷时这里是「下游」
    CHECK(statusOf(res, "图像源") == abi::ToolStatus::Ok);
    res = r.runSync(q);                                           // 工位2 自己跑过一轮：又能单跑
    CHECK(res.strRanOnly == QStringLiteral("下游"));
    // ② 标定：带上一份 → 退回；没变 → 单跑；同一路径改写（修改时间变了）→ 退回
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strCalib = QDir(tmp.path()).filePath("s2.calib.json");
    vision::CalibTable calib;
    QString strErr;
    REQUIRE(calib.setScale(0.05, &strErr));
    REQUIRE_MESSAGE(calib.save(strCalib, &strErr), strErr.toStdString());
    q.strCalibration = strCalib;
    res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    CHECK(res.strRanOnly.isEmpty());                              // 上一轮没带标定
    res = r.runSync(q);
    CHECK(res.strRanOnly == QStringLiteral("下游"));               // 标定没变
    REQUIRE(calib.setScale(0.1, &strErr));
    REQUIRE_MESSAGE(calib.save(strCalib, &strErr), strErr.toStdString());
    {
        QFile file(strCalib);
        REQUIRE(file.open(QIODevice::ReadWrite));
        REQUIRE(file.setFileTime(QDateTime::currentDateTime().addSecs(60), QFileDevice::FileModificationTime));
    }
    res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    CHECK(res.strRanOnly.isEmpty());                              // 重新标定过
    res = r.runSync(q);
    CHECK(res.strRanOnly == QStringLiteral("下游"));
    // ③ 输入帧：换一帧（相机名 / 帧号 / 时间戳 / 件号任一不同）→ 退回；结果里带回的那份拷贝（编辑器预览冻在它上面，下一轮拿它当输入）→ 照样单跑
    auto pFrameA = std::make_shared<abi::Frame>();
    pFrameA->nFrameId = 1;
    q.pFrame = pFrameA;
    res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    CHECK(res.strRanOnly.isEmpty());                              // 上一轮没有帧
    REQUIRE(res.view.pFrame);
    q.pFrame = res.view.pFrame;
    res = r.runSync(q);
    CHECK(res.strRanOnly == QStringLiteral("下游"));
    // 四个字段逐个换：每换一个都退回（上一轮的表属于换之前那一帧）
    auto pFrameB = std::make_shared<abi::Frame>(*pFrameA);
    pFrameB->nFrameId = 2;                                        // 只差帧号
    q.pFrame = pFrameB;
    res = r.runSync(q);
    CHECK(res.strRanOnly.isEmpty());
    auto pFrameC = std::make_shared<abi::Frame>(*pFrameB);
    pFrameC->nPartNo = 9;                                         // 只差件号
    q.pFrame = pFrameC;
    res = r.runSync(q);
    CHECK(res.strRanOnly.isEmpty());
    auto pFrameD = std::make_shared<abi::Frame>(*pFrameC);
    pFrameD->strCamera = QStringLiteral("相机2");                  // 只差相机名
    q.pFrame = pFrameD;
    res = r.runSync(q);
    CHECK(res.strRanOnly.isEmpty());
    auto pFrameE = std::make_shared<abi::Frame>(*pFrameD);
    pFrameE->nTsUs = 5;                                           // 只差时间戳
    q.pFrame = pFrameE;
    res = r.runSync(q);
    CHECK(res.strRanOnly.isEmpty());
    // 没有帧与全零元数据同身份（文件来源不给帧、结果里给的是空白帧）
    q.pFrame.reset();
    res = r.runSync(q);
    CHECK(res.strRanOnly.isEmpty());                              // 上一轮是 E
    q.pFrame = std::make_shared<abi::Frame>();
    res = r.runSync(q);
    CHECK(res.strRanOnly == QStringLiteral("下游"));
}

// 20260928 ZJH ⑤b P4（R14）：执行器把「只跑第几个」交给引擎（单跑才生效、结果按引擎真做的说），并按个收区内节点的图（逐个的图不写回主表）
TEST_CASE("⑤b P4 LocalFlowRunner: 按个收区内节点的图；单跑时只跑第 k 个、只收它的图；整条跑不看只跑第几个") {
    ToolRegistry registry;   // 只登记两个假算子：假源顶替 NccMatch、假量测顶替 Caliper（区按类型名认）
    QString strErr;
    REQUIRE_MESSAGE(registry.registerTool(QStringLiteral("NccMatch"), [] { return std::unique_ptr<abi::ITool>(new quartz::tests::PiFakeSource); }, &strErr),
                    strErr.toStdString());
    REQUIRE_MESSAGE(registry.registerTool(QStringLiteral("Caliper"), [] { return std::unique_ptr<abi::ITool>(new quartz::tests::PiFakeMeasure); }, &strErr),
                    strErr.toStdString());
    Flow f;
    FlowNode src; src.strName = QStringLiteral("源"); src.strType = QStringLiteral("NccMatch"); src.params.set(QStringLiteral("perInstance"), true);
    FlowNode cal; cal.strName = QStringLiteral("卡尺"); cal.strType = QStringLiteral("Caliper");
    f.nodes = {src, cal};
    FlowEdge e; e.strFrom = QStringLiteral("源"); e.strTo = QStringLiteral("卡尺"); f.edges = {e};
    const auto grayOf = [](const HalconCpp::HImage& img) { return img.GetGrayval(0, 0).I(); };   // 假量测的小图：灰度 = 第几个（1 起）
    LocalFlowRunner r(registry);
    LocalRunRequest q; q.flow = f; q.strStation = QStringLiteral("工位1");
    q.nOnlyInstance = 1;   // 整条跑：不看它
    LocalRunResult res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    CHECK(res.report.nOnlyInstance == -1);
    REQUIRE(res.instImages.size() == 3);
    for (int k = 0; k < 3; ++k) {
        REQUIRE(res.instImages[k].contains(QStringLiteral("卡尺.img")));
        CHECK(grayOf(res.instImages[k].value(QStringLiteral("卡尺.img"))) == k + 1);
    }
    CHECK_FALSE(res.images.contains(QStringLiteral("卡尺.img")));   // 主表里没有逐个的图
    // 20260928 ZJH ⑤b P6：试跑记下各节点看到的输入基准（穴位示教的反投影要它）；区内逐个跑的个不记
    CHECK(res.report.inputBases.contains(QStringLiteral("源")));
    CHECK_FALSE(res.report.inputBases.contains(QStringLiteral("卡尺")));
    // 单跑卡尺、只跑第 3 个：引擎真这么跑了，只收到第 3 个的图
    q.strOnly = QStringLiteral("卡尺");
    q.nOnlyInstance = 2;
    res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    CHECK(res.strRanOnly == QStringLiteral("卡尺"));
    CHECK(res.report.nOnlyInstance == 2);
    REQUIRE(res.instImages.size() == 3);
    CHECK(res.instImages[0].isEmpty());
    CHECK(res.instImages[1].isEmpty());
    REQUIRE(res.instImages[2].contains(QStringLiteral("卡尺.img")));
    CHECK(grayOf(res.instImages[2].value(QStringLiteral("卡尺.img"))) == 3);
}

// 20260928 ZJH ⑤b P6b（R11）：穴位示教两条路真跑一遍（执行器 + 真灰度匹配）——
//   ① 「在参考图上示教」的临时流程：来源帧 = 参考图、没有上游，找到的就是参考系坐标（记下的输入基准是单位阵）；
//   ② 「在当前工作图上示教」的真流程：上游定位把料盘挪了 (12, 30)，本节点看到的输入基准就是这个平移，找到的位置按 inv(它) 换回参考系；
//   ③ 写回之后在另一张挪过的图上核对：三个穴都有料、没有穴位外
namespace {
// 20260928 ZJH 料盘图：左边一个 L 形定位标（只此一个，定位不会认错），右边一行三个件（与 TestNccMatch 的合成件同款），件距 240；整体平移 (dRow, dCol)
// 20260929 ZJH nParts：从左往右只放前几个件（缺料 / 空盘用；缺省满盘 3 个）
HalconCpp::HImage trayImage(double dRow, double dCol, int nParts = 3) {
    HalconCpp::HImage img;
    img.GenImageConst("byte", 1100, 300);
    img = img.ScaleImage(0.0, 90.0);
    HalconCpp::HRegion lv; lv.GenRectangle1(60.0 + dRow, 20.0 + dCol, 200.0 + dRow, 40.0 + dCol);    // L 的竖
    HalconCpp::HRegion lh; lh.GenRectangle1(180.0 + dRow, 20.0 + dCol, 200.0 + dRow, 120.0 + dCol);   // L 的横
    img = img.PaintRegion(lv, 220.0, "fill");
    img = img.PaintRegion(lh, 220.0, "fill");
    for (int k = 0; k < nParts; ++k) {
        const double r = dRow, c = dCol + 200.0 + 240.0 * k;   // 第 k 个件的偏移
        HalconCpp::HRegion rect; rect.GenRectangle1(90.0 + r, 80.0 + c, 150.0 + r, 160.0 + c);
        HalconCpp::HRegion bar;  bar.GenRectangle1(112.0 + r, 95.0 + c, 118.0 + r, 145.0 + c);
        HalconCpp::HRegion dot;  dot.GenCircle(75.0 + r, 150.0 + c, 8.0);
        img = img.PaintRegion(rect, 200.0, "fill");
        img = img.PaintRegion(bar, 50.0, "fill");
        img = img.PaintRegion(dot, 30.0, "fill");
    }
    return img.GaussFilter(3);
}
QVariantMap roiBox(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }
abi::FramePtr frameWith(const HalconCpp::HImage& img) { auto p = std::make_shared<abi::Frame>(); p->hoImage = img; return p; }
}   // namespace

TEST_CASE("⑤b P6b LocalFlowRunner: 穴位示教——参考图临时流程找到的就是参考系；真流程按输入基准反投影回参考系；写回后核对") {
    ToolRegistry& registry = reg();
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strRef = dir.path() + QStringLiteral("/ref.png");
    trayImage(0.0, 0.0).WriteImage("png", 0, strRef.toStdString().c_str());
    // 20260928 ZJH 真流程：源（相机）→ 定位（灰度匹配 L 形标，只找 1 个：出 base）→ 找件（灰度匹配件，modelFile 空 = 只在内存里训）
    Flow flow;
    FlowNode src; src.strName = QStringLiteral("源"); src.strType = QStringLiteral("ImageSource");
    src.params.set("source", QStringLiteral("camera"));
    FlowNode loc; loc.strName = QStringLiteral("定位"); loc.strType = QStringLiteral("NccMatch");
    loc.params.set("refImage", strRef);
    loc.params.set("modelRoi", roiBox(50.0, 10.0, 210.0, 130.0));   // 只框 L 形标
    loc.params.set("numMatches", 1);
    loc.params.set("imageFrom", QStringLiteral("源.image"));
    FlowNode me; me.strName = QStringLiteral("找件"); me.strType = QStringLiteral("NccMatch");
    me.params.set("refImage", strRef);
    me.params.set("modelRoi", roiBox(60.0, 260.0, 170.0, 380.0));   // 框第 0 个件：模型中心 (115, 320)
    me.params.set("numMatches", 1);
    me.params.set("imageFrom", QStringLiteral("源.image"));
    flow.nodes = {src, loc, me};
    FlowEdge e1; e1.strFrom = QStringLiteral("源"); e1.strTo = QStringLiteral("定位");
    FlowEdge e2; e2.strFrom = QStringLiteral("定位"); e2.strTo = QStringLiteral("找件");
    flow.edges = {e1, e2};
    const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(QStringLiteral("NccMatch"));
    const auto foundOf = [](const LocalRunResult& res) {
        return foundPositions(res.scalars.value(QStringLiteral("找件.rows")), res.scalars.value(QStringLiteral("找件.cols")));
    };
    LocalFlowRunner r(registry);

    // ① 参考图上：临时流程（来源 → 找件副本），没有上游
    LocalRunRequest qRef;
    qRef.flow = cavityTeachFlow(flow, QStringLiteral("找件"), vecSpecs);
    qRef.strStation = QStringLiteral("工位1");
    qRef.pFrame = frameWith(trayImage(0.0, 0.0));
    LocalRunResult res = r.runSync(qRef);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    REQUIRE(res.report.inputBases.contains(QStringLiteral("找件")));
    const QVariantList lstIdentity{1.0, 0.0, 0.0, 0.0, 1.0, 0.0};
    const QVariantList lstBaseRef = res.report.inputBases.value(QStringLiteral("找件"));
    REQUIRE(lstBaseRef.size() == 6);
    for (int i = 0; i < 6; ++i) CHECK(lstBaseRef[i].toDouble() == doctest::Approx(lstIdentity[i].toDouble()));   // 没有上游：单位阵
    QVector<CavityPt> vecRef = numberCavities(toReference(foundOf(res), lstBaseRef), CavityOrder::RowMajor, CavityCorner::TopLeft, 50.0);
    REQUIRE(vecRef.size() == 3);   // 整盘三个都找出来（查找个数放开了；L 形标不像件）
    for (int k = 0; k < 3; ++k) {
        CHECK(vecRef[k].dRow == doctest::Approx(115.0).epsilon(0.005));
        CHECK(vecRef[k].dCol == doctest::Approx(320.0 + 240.0 * k).epsilon(0.005));
    }

    // ② 当前工作图上：料盘整体挪了 (12, 30)；真流程跑到找件（上游定位照跑），按找件看到的输入基准反投影
    LocalRunRequest qWork;
    qWork.flow = flow;
    FlowNode* pMine = qWork.flow.node(QStringLiteral("找件"));
    REQUIRE(pMine != nullptr);
    prepareTeachParams(&pMine->params, vecSpecs);
    qWork.strStation = QStringLiteral("工位1");
    qWork.strStopAfter = QStringLiteral("找件");
    qWork.pFrame = frameWith(trayImage(12.0, 30.0));
    res = r.runSync(qWork);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    const QVector<CavityPt> vecImg = foundOf(res);
    REQUIRE(vecImg.size() == 3);
    const QVariantList lstBase = res.report.inputBases.value(QStringLiteral("找件"));
    REQUIRE(lstBase.size() == 6);
    CHECK(lstBase[2].toDouble() == doctest::Approx(12.0).epsilon(0.02));   // 行平移
    CHECK(lstBase[5].toDouble() == doctest::Approx(30.0).epsilon(0.02));   // 列平移
    const QVector<CavityPt> vecWork = numberCavities(toReference(vecImg, lstBase), CavityOrder::RowMajor, CavityCorner::TopLeft, 50.0);
    REQUIRE(vecWork.size() == 3);
    for (int k = 0; k < 3; ++k) {
        CHECK(vecWork[k].dRow == doctest::Approx(115.0).epsilon(0.005));              // 换回参考系：与参考图上示教的一致
        CHECK(vecWork[k].dCol == doctest::Approx(320.0 + 240.0 * k).epsilon(0.005));
    }
    CHECK(std::abs(vecImg[0].dCol - vecWork[0].dCol) > 20.0);   // 不反投影就差着这 30 px

    // ③ 写回（穴位 + 指纹 + 查找个数）后，在另一张挪过的图上核对：三个穴都有料、没有穴位外
    Flow flowTaught = flow;
    FlowNode* pTaught = flowTaught.node(QStringLiteral("找件"));
    REQUIRE(pTaught != nullptr);
    for (const QPair<QString, QVariant>& kv : cavityWritePlan(vecWork, QStringLiteral("fp"), vecSpecs)) pTaught->params.set(kv.first, kv.second);
    CHECK(pTaught->params.value(QStringLiteral("numMatches")).toInt() == 4);   // 穴位数 + 1
    LocalRunRequest qVerify;
    qVerify.flow = flowTaught;
    qVerify.strStation = QStringLiteral("工位1");
    qVerify.strStopAfter = QStringLiteral("找件");
    qVerify.pFrame = frameWith(trayImage(-8.0, 20.0));
    res = r.runSync(qVerify);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    CHECK(cavityVerifyOf(res.scalars, QStringLiteral("找件")) == QStringLiteral("3 个穴 3 个有料，0 个穴位外"));
}

// 20260929 ZJH 一个根因一行红（⑤b 验收改进项；验收记录 §6「空图：检查项表恰 1 行红」当时字面没达到）：走与运行画面同一条链——
// 执行器跑流程 → 显示包 → nodeErrorsOf → checkTableRows（检查项表与历史回看的唯一出行入口）。现场同验收：定位找到 L 形标、找件是灰度匹配·穴位模式。
// 满盘 0 行红；缺 3 号 1 行红（有料穴数，不提「未找到」）；空盘原先三行红（分数缺值、有料穴数 0、「找件：未找到——失败」），
// 现在恰好一行：有料穴数带着「未找到」，分数收进这一行。判定照旧：满盘合格，缺料 / 空盘不合格（只改显示）
TEST_CASE("一个根因一行红 LocalFlowRunner: 满盘 0 行红、缺一穴 1 行红、空盘恰好 1 行红（有料穴数带着「未找到」）；判定照旧") {
    ToolRegistry& registry = reg();
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strRef = dir.path() + QStringLiteral("/ref.png");
    trayImage(0.0, 0.0).WriteImage("png", 0, strRef.toStdString().c_str());
    // 20260929 ZJH 源 → 定位（只找 L 形标，出 base）→ 找件（穴位模式：三个穴 = 参考图上三个件的位置）→ 判定（缺省：各节点 ok 相与，不出检查项）
    Flow flow;
    FlowNode src; src.strName = QStringLiteral("源"); src.strType = QStringLiteral("ImageSource");
    src.params.set("source", QStringLiteral("camera"));
    FlowNode loc; loc.strName = QStringLiteral("定位"); loc.strType = QStringLiteral("NccMatch");
    loc.params.set("refImage", strRef);
    loc.params.set("modelRoi", roiBox(50.0, 10.0, 210.0, 130.0));   // 只框 L 形标
    loc.params.set("numMatches", 1);
    loc.params.set("imageFrom", QStringLiteral("源.image"));
    FlowNode me; me.strName = QStringLiteral("找件"); me.strType = QStringLiteral("NccMatch");
    me.params.set("refImage", strRef);
    me.params.set("modelRoi", roiBox(60.0, 260.0, 170.0, 380.0));   // 框第 0 个件：模型中心 (115, 320)
    me.params.set("numMatches", 4);                                  // 穴位数 + 1（同示教写回）
    me.params.set("cavities", QStringLiteral(R"js([{"r":115,"c":320},{"r":115,"c":560},{"r":115,"c":800}])js"));   // 参考系：件距 240
    me.params.set("imageFrom", QStringLiteral("源.image"));
    FlowNode jd; jd.strName = QStringLiteral("判定"); jd.strType = QStringLiteral("Judge");
    flow.nodes = {src, loc, me, jd};
    FlowEdge e1; e1.strFrom = QStringLiteral("源"); e1.strTo = QStringLiteral("定位");
    FlowEdge e2; e2.strFrom = QStringLiteral("定位"); e2.strTo = QStringLiteral("找件");
    FlowEdge e3; e3.strFrom = QStringLiteral("找件"); e3.strTo = QStringLiteral("判定");
    flow.edges = {e1, e2, e3};
    LocalFlowRunner r(registry);
    // 20260929 ZJH 跑一张挪过 (-8, 20)、放了 nParts 个件的料盘；按运行画面的出行规则出表，返回不合格的行与工位结论
    const auto runTray = [&](int nParts, QVector<CheckItemRow>* pRed) {
        LocalRunRequest q;
        q.flow = flow;
        q.strStation = QStringLiteral("工位1");
        q.pFrame = frameWith(trayImage(-8.0, 20.0, nParts));
        const LocalRunResult res = r.runSync(q);
        REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
        REQUIRE(res.view.pDisplay);
        pRed->clear();
        for (const CheckItemRow& row : checkTableRows(res.view.pDisplay->items, nodeErrorsOf(res.view.pDisplay.get()), QString())) {
            if (row.state != CheckRowState::Ok) pRed->push_back(row);   // 红底 = NG / 缺值 / 失败
        }
        return res.view.bOk;
    };
    QVector<CheckItemRow> vecRed;
    // 满盘：三穴都有料——一行红都没有，判定合格
    CHECK(runTray(3, &vecRed));
    CHECK(vecRed.isEmpty());
    // 缺 3 号：一行红（有料穴数），与「未找到」无关
    CHECK_FALSE(runTray(2, &vecRed));
    REQUIRE(vecRed.size() == 1);
    CHECK(vecRed[0].strName.startsWith(QStringLiteral("有料穴数")));
    CHECK_FALSE(vecRed[0].strName.contains(QStringLiteral("未找到")));
    // 空盘：恰好一行红——有料穴数带着「未找到」；分数（缺值）收进这一行，节点原因不另起「失败」行
    CHECK_FALSE(runTray(0, &vecRed));
    REQUIRE(vecRed.size() == 1);
    CHECK(vecRed[0].strName.startsWith(QStringLiteral("有料穴数")));
    CHECK(vecRed[0].strName.contains(QStringLiteral("未找到")));
    CHECK(vecRed[0].strVerdict != QStringLiteral("失败"));
    CHECK(vecRed[0].strTip.contains(QStringLiteral("同一原因收进本行：分数")));
}

// 20260929 ZJH ③ 修复（SEND-PARTNO，先红后绿）：试跑用的是预览帧，件号是别人的（文件回放工位带着最后一个回放计数）——
// 真发时发送结果的 {partNo} 展开出去就是冒名的产线件号。真发这一轮引擎看到的帧件号清零；只拦截时照旧（给人看这一帧产线会发什么）
TEST_CASE("③ 修复 LocalFlowRunner: 真发时 {partNo} 不带预览帧的件号；只拦截时照旧；显示帧不动") {
    Flow f = makeFlow("file", kImg);
    FlowNode s; s.strName = QStringLiteral("发"); s.strType = "SendResult";
    s.params.set("channel", "plc1"); s.params.set("template", "N{partNo}");
    f.nodes << s;
    FlowEdge e; e.strFrom = QStringLiteral("图像源"); e.strTo = QStringLiteral("发");
    f.edges << e;
    auto pFrame = std::make_shared<abi::Frame>();
    pFrame->nPartNo = 7;   // 预览帧带着的件号
    LocalRunRequest q; q.flow = f; q.strStation = QStringLiteral("工位1"); q.pFrame = pFrame;
    q.comm.pDryRun = std::make_shared<test::FakeDryRun>();
    q.comm.pGate = std::make_shared<TrialLiveGate>();
    q.comm.fnAudit = [](const QString&, const QString&, const QString&, const QString&) {};
    LocalFlowRunner r(reg());
    // 只拦截：给人看的是这一帧产线会发的内容
    LocalRunResult res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    REQUIRE(res.outputs.size() == 1);
    CHECK(res.outputs.first().bytes.startsWith(QByteArray("<N7")));
    // 真发：件号清零
    auto pLive = std::make_shared<test::FakeLive>();
    q.comm.pLive = pLive;
    res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    REQUIRE(pLive->lstCalls.size() == 1);
    CHECK(pLive->lstCalls.first().startsWith(QStringLiteral("send plc1 N0")));   // 缺陷时是 N7
    REQUIRE(res.view.pFrame);
    CHECK(res.view.pFrame->nPartNo == 7);   // 显示帧照旧（单跑表身份也按请求帧）
}

// 20260929 ZJH ③ 修复（TRIAL-LIVE-01 / 02）：可真发范围由执行器按**请求**定（退化之前）——
//   只运行 X（不管退化成运行到此还是整条）只真发 X；运行到 X 时拓扑序顺带跑到的并行支路只拦截
TEST_CASE("③ 修复 LocalFlowRunner: 真发范围按请求定——只运行本节点退化了也只真发它；运行到此时并行支路的发送只拦截") {
    // 图像源 → 前发（发送）→ 甲（发送）；图像源 → 乙（发送）。同层按名字排，「乙」排在「前发」前面：运行到「甲」时乙也会跑
    Flow f = makeFlow("file", kImg);
    FlowNode p; p.strName = QStringLiteral("前发"); p.strType = "SendResult";
    p.params.set("channel", "plc1"); p.params.set("template", "P");
    FlowNode a; a.strName = QStringLiteral("甲"); a.strType = "SendResult";
    a.params.set("channel", "plc1"); a.params.set("template", "A");
    FlowNode b; b.strName = QStringLiteral("乙"); b.strType = "SendResult";
    b.params.set("channel", "plc1"); b.params.set("template", "B");
    f.nodes << p << a << b;
    FlowEdge e0; e0.strFrom = QStringLiteral("图像源"); e0.strTo = QStringLiteral("前发");
    FlowEdge e1; e1.strFrom = QStringLiteral("前发"); e1.strTo = QStringLiteral("甲");
    FlowEdge e2; e2.strFrom = QStringLiteral("图像源"); e2.strTo = QStringLiteral("乙");
    f.edges << e0 << e1 << e2;
    const auto fnOutOf = [](const LocalRunResult& res, const QString& strNode) -> const TrialOutput* {
        for (const TrialOutput& out : res.outputs) {
            if (out.strNode == strNode) return &out;
        }
        return nullptr;
    };
    const auto fnReq = [&f](const QString& strStopAfter, const QString& strOnly, const std::shared_ptr<test::FakeLive>& pLive) {
        LocalRunRequest q; q.flow = f; q.strStation = QStringLiteral("工位1");
        q.strStopAfter = strStopAfter; q.strOnly = strOnly;
        q.comm.pDryRun = std::make_shared<test::FakeDryRun>();
        q.comm.pLive = pLive;
        q.comm.pGate = std::make_shared<TrialLiveGate>();
        q.comm.fnAudit = [](const QString&, const QString&, const QString&, const QString&) {};
        return q;
    };
    SUBCASE("运行到「甲」：上游前发真发；乙也跑了，但它的发送只拦截") {
        LocalFlowRunner r(reg());
        auto pLive = std::make_shared<test::FakeLive>();
        const LocalRunResult res = r.runSync(fnReq(QStringLiteral("甲"), QString(), pLive));
        REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
        REQUIRE(fnOutOf(res, QStringLiteral("甲")));
        REQUIRE(fnOutOf(res, QStringLiteral("乙")));
        CHECK(fnOutOf(res, QStringLiteral("甲"))->bLive);
        CHECK_FALSE(fnOutOf(res, QStringLiteral("乙"))->bLive);
        CHECK(fnOutOf(res, QStringLiteral("乙"))->strNote.contains(QStringLiteral("不在这次点的范围里")));
        REQUIRE(fnOutOf(res, QStringLiteral("前发")));
        CHECK(fnOutOf(res, QStringLiteral("前发"))->bLive);   // 上游：真发
        REQUIRE(pLive->lstCalls.size() == 2);   // 前发、甲两条上了真通道（载荷后面带结束符）
        CHECK(pLive->lstCalls.at(0).startsWith(QStringLiteral("send plc1 P")));
        CHECK(pLive->lstCalls.at(1).startsWith(QStringLiteral("send plc1 A")));
    }
    SUBCASE("只运行「甲」、上一轮没跑过（退化成整条）：也只真发甲，上游前发与支路乙都只拦截") {
        LocalFlowRunner r(reg());
        auto pLive = std::make_shared<test::FakeLive>();
        const LocalRunResult res = r.runSync(fnReq(QString(), QStringLiteral("甲"), pLive));   // 老编辑器的叫法：不带截止节点
        REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
        CHECK(res.strRanOnly.isEmpty());   // 真退化了
        REQUIRE(fnOutOf(res, QStringLiteral("乙")));
        CHECK_FALSE(fnOutOf(res, QStringLiteral("乙"))->bLive);
        REQUIRE(fnOutOf(res, QStringLiteral("前发")));
        CHECK_FALSE(fnOutOf(res, QStringLiteral("前发"))->bLive);   // 只运行本节点：上游也只拦截
        REQUIRE(pLive->lstCalls.size() == 1); CHECK(pLive->lstCalls.first().startsWith(QStringLiteral("send plc1 A")));   // 只有甲的那一条上了真通道（载荷后面带结束符）
    }
}

// ============================================================================
// 20261102 ZJH 钉图 P1（用户 11-02「一运行图像就变了，模板之所以叫模板就是在固定的一张图上做所有工具」）：
// 请求带 bPinFrame 时文件 / 文件夹来源的图像源吃钉住的帧——文件夹不前进、不从盘上读；「转灰度」照参数在流程里做；多个文件来源各钉各的
// ============================================================================
namespace {
// 20261102 ZJH 一张 64×48 的灰度图（像素全是 nGray）
HalconCpp::HImage pinGray(int nGray) {
    HalconCpp::HImage img;                                   // 20261102 ZJH 新图
    img.GenImageConst("byte", 64, 48);                       // 20261102 ZJH 全 0
    return img.ScaleImage(0.0, static_cast<double>(nGray));  // 20261102 ZJH 全换成 nGray
}
// 20261102 ZJH 图左上角那个像素的灰度（第一个通道）
int pinPixel(const HalconCpp::HImage& img) {
    return static_cast<int>(img.GetGrayval(0, 0)[0].D());    // 20261102 ZJH 读 (0,0)
}
// 20261102 ZJH 帧：像素 = img，其余元数据缺省（同编辑器从盘上读的调机图）
abi::FramePtr pinFrame(const HalconCpp::HImage& img) {
    auto p = std::make_shared<abi::Frame>();   // 20261102 ZJH 新帧
    p->hoImage = img;                          // 20261102 ZJH 像素
    return p;                                  // 20261102 ZJH 交回
}
// 20261102 ZJH 一个 3 张图的文件夹：p_01.png（灰 40）、p_02.png（灰 80）、p_03.png（灰 120）
QString pinFolder(const QString& strRoot) {
    const QString strDir = strRoot + QStringLiteral("/pin");   // 20261102 ZJH 目录
    QDir().mkpath(strDir);                                     // 20261102 ZJH 建出来
    // 20261102 ZJH 三张灰度各不相同的图
    for (int i = 1; i <= 3; ++i) pinGray(40 * i).WriteImage("png", 0, (strDir + QStringLiteral("/p_0%1.png").arg(i)).toStdString().c_str());
    return strDir;                                             // 20261102 ZJH 交回
}
// 20261102 ZJH 结果里某节点写出的图（没有 = 未初始化）
HalconCpp::HImage pinOut(const LocalRunResult& res, const QString& strNode) {
    return res.images.value(strNode + QStringLiteral(".image"));   // 20261102 ZJH 按「节点.image」取
}
}   // namespace

TEST_CASE("pin P1 LocalFlowRunner: with bPinFrame a folder source eats the pinned frame on every run instead of stepping through the folder; without it the folder still steps") {
    QTemporaryDir tmp;                                    // 20261102 ZJH 临时目录
    REQUIRE(tmp.isValid());
    const QString strDir = pinFolder(tmp.path());         // 20261102 ZJH 3 张图
    LocalFlowRunner r(reg());                             // 20261102 ZJH 执行器
    LocalRunRequest q;                                    // 20261102 ZJH 文件夹来源
    q.flow = makeFlow(QStringLiteral("folder"), strDir);
    q.strStation = QStringLiteral("工位1");
    q.pFrame = pinFrame(pinGray(200));                    // 20261102 ZJH 钉住的那张（灰 200：与文件夹里三张都不同）
    q.bPinFrame = true;                                   // 20261102 ZJH 钉图
    q.strPinSourceFile = strDir + QStringLiteral("/p_02.png");   // 20261102 ZJH 编辑器说这张调机图来自哪个文件
    // 20261102 ZJH 连跑三次：输出图与来源每次都一样（钉住的那张），文件夹不前进
    for (int i = 0; i < 3; ++i) {
        const LocalRunResult res = r.runSync(q);
        REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
        const HalconCpp::HImage img = pinOut(res, QStringLiteral("图像源"));   // 20261102 ZJH 图像源这一轮写出的图
        REQUIRE(img.IsInitialized());
        CHECK(pinPixel(img) == 200);                                          // 20261102 ZJH 是钉住的那张
        CHECK(res.strSourceFile == q.strPinSourceFile);                       // 20261102 ZJH 来源照编辑器给的
    }
    // 20261102 ZJH 不钉：照旧从盘上读、逐张前进（第一张 40 → 第二张 80）
    q.bPinFrame = false;
    q.pFrame.reset();
    const LocalRunResult a = r.runSync(q);
    const LocalRunResult b = r.runSync(q);
    REQUIRE(a.bOk);
    REQUIRE(b.bOk);
    CHECK(pinPixel(pinOut(a, QStringLiteral("图像源"))) == 40);
    CHECK(pinPixel(pinOut(b, QStringLiteral("图像源"))) == 80);
    CHECK(a.strSourceFile.contains(QStringLiteral("p_01")));
    CHECK(b.strSourceFile.contains(QStringLiteral("p_02")));
}

TEST_CASE("pin P1 LocalFlowRunner: the pinned frame is the raw image and toGray runs in the flow (color in, gray out when on, three channels when off); the pinned frame's identity lets run-only-this-node take the fast path") {
    QTemporaryDir tmp;                                    // 20261102 ZJH 临时目录
    REQUIRE(tmp.isValid());
    const QString strDir = pinFolder(tmp.path());         // 20261102 ZJH 文件夹（钉图时不该读它）
    LocalFlowRunner r(reg());                             // 20261102 ZJH 执行器
    LocalRunRequest q;                                    // 20261102 ZJH 文件夹来源，转灰度开
    q.flow = makeFlow(QStringLiteral("folder"), strDir);
    q.flow.node(QStringLiteral("图像源"))->params.set(QStringLiteral("toGray"), true);
    q.strStation = QStringLiteral("工位1");
    q.pFrame = pinFrame(pinGray(30).Compose3(pinGray(60), pinGray(90)));   // 20261102 ZJH 钉一张三通道彩图
    q.bPinFrame = true;
    LocalRunResult res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    CHECK(pinOut(res, QStringLiteral("图像源")).CountChannels().L() == 1);   // 20261102 ZJH 转灰度开：单通道
    // 20261102 ZJH 改「转灰度」为假再跑：三通道（钉的是原图，用户改转灰度照样生效）
    q.flow.node(QStringLiteral("图像源"))->params.set(QStringLiteral("toGray"), false);
    res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    CHECK(pinOut(res, QStringLiteral("图像源")).CountChannels().L() == 3);
    // 20261102 ZJH 只运行「判定」：同一张钉住的帧身份不变，上游用上一轮的结果（快路径），不退化
    q.strOnly = QStringLiteral("判定");
    q.strStopAfter = QStringLiteral("判定");
    res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    CHECK(res.strRanOnly == QStringLiteral("判定"));
    // 20261102 ZJH 交回的显示帧拿来当下一轮输入（编辑器老路径）照样认得：身份没被盖时刻改掉
    CHECK(res.view.pFrame->nTsUs == q.pFrame->nTsUs);
}

TEST_CASE("pin P1 LocalFlowRunner: two file source image nodes are pinned each to its own frame; one not in the map eats the main pinned frame; a camera source keeps eating the main frame") {
    QTemporaryDir tmp;                                    // 20261102 ZJH 临时目录
    REQUIRE(tmp.isValid());
    const QString strDir = pinFolder(tmp.path());         // 20261102 ZJH 盘上的图（钉图时不该读）
    Flow f;                                               // 20261102 ZJH 甲（文件）、乙（文件夹）、丙（相机）三个图像源 → 判定
    FlowNode a; a.strName = QStringLiteral("甲"); a.strType = QStringLiteral("ImageSource");
    a.params.set(QStringLiteral("source"), QStringLiteral("file")); a.params.set(QStringLiteral("imageFile"), strDir + QStringLiteral("/p_01.png"));
    FlowNode b; b.strName = QStringLiteral("乙"); b.strType = QStringLiteral("ImageSource");
    b.params.set(QStringLiteral("source"), QStringLiteral("folder")); b.params.set(QStringLiteral("imageFile"), strDir);
    FlowNode c; c.strName = QStringLiteral("丙"); c.strType = QStringLiteral("ImageSource");   // 20261102 ZJH 相机来源（缺键）
    FlowNode j; j.strName = QStringLiteral("判定"); j.strType = QStringLiteral("Judge");
    f.nodes = {a, b, c, j};
    f.edges = {{QStringLiteral("甲"), QStringLiteral("判定")}, {QStringLiteral("乙"), QStringLiteral("判定")}, {QStringLiteral("丙"), QStringLiteral("判定")}};
    LocalFlowRunner r(reg());                             // 20261102 ZJH 执行器
    LocalRunRequest q;
    q.flow = f;
    q.strStation = QStringLiteral("工位1");
    q.pFrame = pinFrame(pinGray(200));                    // 20261102 ZJH 主钉帧
    q.bPinFrame = true;
    q.mapPinFrames.insert(QStringLiteral("乙"), pinFrame(pinGray(150)));   // 20261102 ZJH 乙钉自己的
    for (int i = 0; i < 2; ++i) {                         // 20261102 ZJH 跑两次：都不变
        const LocalRunResult res = r.runSync(q);
        REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
        CHECK(pinPixel(pinOut(res, QStringLiteral("甲"))) == 200);   // 20261102 ZJH 不在表里：吃主钉帧
        CHECK(pinPixel(pinOut(res, QStringLiteral("乙"))) == 150);   // 20261102 ZJH 吃自己那张
        CHECK(pinPixel(pinOut(res, QStringLiteral("丙"))) == 200);   // 20261102 ZJH 相机来源：主帧
    }
}

// 20261111 ZJH 多相机：主钉帧带第一路相机名（无同组帧）时，第 2 路相机来源（camera=CamB）报「没有相机 CamB 的图」、不吃主帧；主钉帧来源不明（无相机名）时老行为不变（吃主帧）
TEST_CASE("pin multi-camera: a main pinned frame tagged with the first camera makes a CamB camera source fail instead of eating it; an untagged main frame is still eaten") {
    Flow f;                                               // 20261111 ZJH 图像源（相机来源、camera 空 = 主帧）+ 图像源 2（相机来源、camera=CamB）
    FlowNode a; a.strName = QStringLiteral("图像源"); a.strType = QStringLiteral("ImageSource");
    FlowNode b; b.strName = QStringLiteral("图像源 2"); b.strType = QStringLiteral("ImageSource");
    b.params.set(QStringLiteral("camera"), QStringLiteral("CamB"));
    f.nodes = {a, b};
    LocalFlowRunner r(reg());                             // 20261111 ZJH 执行器
    LocalRunRequest q;
    q.flow = f;
    q.strStation = QStringLiteral("工位1");
    q.bPinFrame = true;
    // 20261111 ZJH 主钉帧带第一路相机名 CamA、没有同组帧：第 2 路报缺 CamB 的图
    auto pTagged = std::make_shared<abi::Frame>();
    pTagged->hoImage = pinGray(200);
    pTagged->strCamera = QStringLiteral("CamA");
    q.pFrame = pTagged;
    LocalRunResult res = r.runSync(q);
    CHECK(pinPixel(pinOut(res, QStringLiteral("图像源"))) == 200);            // 20261111 ZJH 第一路照吃主钉帧
    CHECK_FALSE(pinOut(res, QStringLiteral("图像源 2")).IsInitialized());      // 20261111 ZJH 第 2 路没出图（不是主帧那张）
    bool bFailed = false;                                                     // 20261111 ZJH 第 2 路失败且原因点名 CamB
    for (const NodeReport& nr : res.report.nodes) {
        if (nr.strName == QStringLiteral("图像源 2")) bFailed = nr.status != abi::ToolStatus::Ok && nr.strErr.contains(QStringLiteral("CamB"));
    }
    CHECK(bFailed);
    // 20261111 ZJH 主钉帧来源不明（无相机名）：单相机 / 老配方口径，第 2 路照吃主帧
    q.pFrame = pinFrame(pinGray(200));
    res = r.runSync(q);
    CHECK(pinPixel(pinOut(res, QStringLiteral("图像源 2"))) == 200);
}

// 20261111 ZJH 相机路各自的调机图：第 2 路起的相机来源在钉图表里有自己那张时，吃自己的（不吃主钉帧、也不去同组里挑）；表里没有就保持老行为（按相机名在主钉帧的同组帧里挑）
TEST_CASE("pin camera route: a camera source with its own frame in the pin map eats it instead of the main frame's peer; one without an entry keeps the old behavior") {
    Flow f;                                               // 20261111 ZJH 图像源（camera 空 = 主帧）+ 图像源 2（CamB）+ 图像源 3（CamC）
    FlowNode a; a.strName = QStringLiteral("图像源"); a.strType = QStringLiteral("ImageSource");
    FlowNode b; b.strName = QStringLiteral("图像源 2"); b.strType = QStringLiteral("ImageSource");
    b.params.set(QStringLiteral("camera"), QStringLiteral("CamB"));
    FlowNode c; c.strName = QStringLiteral("图像源 3"); c.strType = QStringLiteral("ImageSource");
    c.params.set(QStringLiteral("camera"), QStringLiteral("CamC"));
    f.nodes = {a, b, c};
    LocalFlowRunner r(reg());                             // 20261111 ZJH 执行器
    LocalRunRequest q;
    q.flow = f;
    q.strStation = QStringLiteral("工位1");
    q.bPinFrame = true;
    // 20261111 ZJH 主钉帧 CamA 灰 200，同组挂 CamB 灰 100（与「自己钉的 CamB 灰 77」像素可区分）
    auto pMain = std::make_shared<abi::Frame>();
    pMain->hoImage = pinGray(200);
    pMain->strCamera = QStringLiteral("CamA");
    auto pPeerB = std::make_shared<abi::Frame>();
    pPeerB->hoImage = pinGray(100);
    pPeerB->strCamera = QStringLiteral("CamB");
    pMain->vecPeers.push_back(pPeerB);
    q.pFrame = pMain;
    // 20261111 ZJH ① 表里没有：照旧——第 2 路在同组里挑 CamB（100）；第 3 路同组里没有 CamC：不出图、原因点名 CamC
    LocalRunResult res = r.runSync(q);
    CHECK(pinPixel(pinOut(res, QStringLiteral("图像源"))) == 200);
    CHECK(pinPixel(pinOut(res, QStringLiteral("图像源 2"))) == 100);
    CHECK_FALSE(pinOut(res, QStringLiteral("图像源 3")).IsInitialized());
    // 20261111 ZJH ② 第 2 路在表里有自己那张（CamB 灰 77）：吃自己的，而不是同组里的 100；第 3 路依旧报缺 CamC
    auto pOwn = std::make_shared<abi::Frame>();
    pOwn->hoImage = pinGray(77);
    pOwn->strCamera = QStringLiteral("CamB");
    q.mapPinFrames.insert(QStringLiteral("图像源 2"), pOwn);
    res = r.runSync(q);
    CHECK(pinPixel(pinOut(res, QStringLiteral("图像源"))) == 200);                  // 20261111 ZJH 第一路不受影响
    CHECK(pinPixel(pinOut(res, QStringLiteral("图像源 2"))) == 77);                 // 20261111 ZJH 吃自己那张
    CHECK_FALSE(pinOut(res, QStringLiteral("图像源 3")).IsInitialized());           // 20261111 ZJH 没有自己那张的照旧
    // 20261111 ZJH ③ 自己那张本身没像素（占位帧）：当没有，照旧在主帧同组里挑（100）
    q.mapPinFrames.insert(QStringLiteral("图像源 2"), std::make_shared<abi::Frame>());
    res = r.runSync(q);
    CHECK(pinPixel(pinOut(res, QStringLiteral("图像源 2"))) == 100);
}

// 20261111 ZJH 相机路挂上同组帧不许弄丢「来源不明的单帧」口径：主钉帧是盘上读出的老资产（无相机名、无同组帧）时，没有自己那张的相机来源照旧吃主帧
// （frameOfCamera 对来源不明的单帧放行，但主帧一挂上同组帧就不再是单帧了——第一路读 CamB 的老配方会静默变成「没有相机 CamB 的图」）
TEST_CASE("pin camera route: attaching a route's own frame to an unnamed main frame keeps the other camera sources eating the main frame as before") {
    Flow f;                                               // 20261111 ZJH 图像源（camera=CamB，第一路）+ 图像源 2（camera=CamA，有自己那张）
    FlowNode a; a.strName = QStringLiteral("图像源"); a.strType = QStringLiteral("ImageSource");
    a.params.set(QStringLiteral("camera"), QStringLiteral("CamB"));
    FlowNode b; b.strName = QStringLiteral("图像源 2"); b.strType = QStringLiteral("ImageSource");
    b.params.set(QStringLiteral("camera"), QStringLiteral("CamA"));
    f.nodes = {a, b};
    LocalFlowRunner r(reg());                             // 20261111 ZJH 执行器
    LocalRunRequest q;
    q.flow = f;
    q.strStation = QStringLiteral("工位1");
    q.bPinFrame = true;
    q.pFrame = pinFrame(pinGray(100));                    // 20261111 ZJH 主钉帧：来源不明（无相机名、无同组帧），像素 100
    auto pOwn = std::make_shared<abi::Frame>();           // 20261111 ZJH 第 2 路自己那张：CamA 灰 250
    pOwn->hoImage = pinGray(250);
    pOwn->strCamera = QStringLiteral("CamA");
    q.mapPinFrames.insert(QStringLiteral("图像源 2"), pOwn);
    const LocalRunResult res = r.runSync(q);
    CHECK(pinPixel(pinOut(res, QStringLiteral("图像源"))) == 100);      // 20261111 ZJH 第一路读 CamB、主帧来源不明：照旧吃主帧
    CHECK(pinPixel(pinOut(res, QStringLiteral("图像源 2"))) == 250);    // 20261111 ZJH 第 2 路吃自己那张
}

// 20261112 ZJH 评审 B3：「来源不明的主帧挂上同组帧后清相机名」只许清第一路。三相机、第一路读 CamB、主钉帧是盘上读出的无名老资产、第 2 路有自己那张、第 3 路（CamC）没钉到图：
// 第 3 路不许被清成吃主帧（静默拿到 CamB 的像素冒充 CamC），要报「没有相机 CamC 的图」
TEST_CASE("pin camera route B3: only the first source clears its camera to eat an unnamed main frame; a third camera source without its own frame fails by name instead of eating it") {
    Flow f;                                               // 20261112 ZJH 图像源（第一路，CamB）+ 图像源 2（CamA，有自己那张）+ 图像源 3（CamC，没钉到）
    FlowNode a; a.strName = QStringLiteral("图像源"); a.strType = QStringLiteral("ImageSource");
    a.params.set(QStringLiteral("camera"), QStringLiteral("CamB"));
    FlowNode b; b.strName = QStringLiteral("图像源 2"); b.strType = QStringLiteral("ImageSource");
    b.params.set(QStringLiteral("camera"), QStringLiteral("CamA"));
    FlowNode c; c.strName = QStringLiteral("图像源 3"); c.strType = QStringLiteral("ImageSource");
    c.params.set(QStringLiteral("camera"), QStringLiteral("CamC"));
    f.nodes = {a, b, c};
    LocalFlowRunner r(reg());                             // 20261112 ZJH 执行器
    LocalRunRequest q;
    q.flow = f;
    q.strStation = QStringLiteral("工位1");
    q.bPinFrame = true;
    q.pFrame = pinFrame(pinGray(100));                    // 20261112 ZJH 主钉帧：来源不明（无相机名、无同组帧），像素 100
    auto pOwn = std::make_shared<abi::Frame>();           // 20261112 ZJH 第 2 路自己那张：CamA 灰 250
    pOwn->hoImage = pinGray(250);
    pOwn->strCamera = QStringLiteral("CamA");
    q.mapPinFrames.insert(QStringLiteral("图像源 2"), pOwn);
    const LocalRunResult res = r.runSync(q);
    CHECK(pinPixel(pinOut(res, QStringLiteral("图像源"))) == 100);      // 20261112 ZJH 第一路照旧吃主帧
    CHECK(pinPixel(pinOut(res, QStringLiteral("图像源 2"))) == 250);    // 20261112 ZJH 第 2 路吃自己那张
    CHECK_FALSE(pinOut(res, QStringLiteral("图像源 3")).IsInitialized());   // 20261112 ZJH 第 3 路没出图（不是主帧那张）
    bool bFailed = false;                                                 // 20261112 ZJH 第 3 路失败且原因点名 CamC
    for (const NodeReport& nr : res.report.nodes) {
        if (nr.strName == QStringLiteral("图像源 3")) bFailed = nr.status != abi::ToolStatus::Ok && nr.strErr.contains(QStringLiteral("CamC"));
    }
    CHECK(bFailed);
}

// 20261110 ZJH 多相机：第二个起的文件夹来源图像源路径无效（没钉到自己的图）时，不许静默吃第一路的主钉帧——节点自己读盘、明确报错
TEST_CASE("pin multi-source: a second folder source with an invalid path fails with its own error instead of eating the first source's pinned frame") {
    QTemporaryDir tmp;                                    // 20261110 ZJH 临时目录
    REQUIRE(tmp.isValid());
    QDir().mkpath(tmp.path() + QStringLiteral("/empty"));   // 20261110 ZJH 一个存在但没有图的文件夹
    Flow f;                                               // 20261110 ZJH 图像源（相机来源缺键，吃主钉帧）+ 图像源 2（文件夹，路径无效）
    FlowNode a; a.strName = QStringLiteral("图像源"); a.strType = QStringLiteral("ImageSource");
    FlowNode b; b.strName = QStringLiteral("图像源 2"); b.strType = QStringLiteral("ImageSource");
    b.params.set(QStringLiteral("source"), QStringLiteral("folder"));
    f.nodes = {a, b};
    LocalFlowRunner r(reg());                             // 20261110 ZJH 执行器
    LocalRunRequest q;
    q.flow = f;
    q.strStation = QStringLiteral("工位1");
    q.pFrame = pinFrame(pinGray(200));                    // 20261110 ZJH 主钉帧（第一路的图）
    q.bPinFrame = true;
    // 20261110 ZJH 两种无效：目录不存在、目录里没有图
    const QStringList lstBad{tmp.path() + QStringLiteral("/no_such_dir"), tmp.path() + QStringLiteral("/empty")};
    for (const QString& strBad : lstBad) {
        q.flow.node(QStringLiteral("图像源 2"))->params.set(QStringLiteral("imageFile"), strBad);
        const LocalRunResult res = r.runSync(q);
        CHECK(pinPixel(pinOut(res, QStringLiteral("图像源"))) == 200);       // 20261110 ZJH 第一路照旧吃主钉帧
        CHECK_FALSE(pinOut(res, QStringLiteral("图像源 2")).IsInitialized());   // 20261110 ZJH 第二路没有出图（不是主帧那张）
        bool bFailed = false;                                               // 20261110 ZJH 图像源 2 在报告里是失败且带原因
        for (const NodeReport& nr : res.report.nodes) {
            if (nr.strName == QStringLiteral("图像源 2")) bFailed = nr.status == abi::ToolStatus::Failed && !nr.strErr.isEmpty();
        }
        CHECK(bFailed);
    }
}

// 20261111 ZJH 多图像源调机图第 2 件：第一路钉不到图（没有主钉帧）时，别的路照样各吃各钉的那张，不整体退回读盘；第一路自己读盘、自己报错
TEST_CASE("pin multi-source: with no main pinned frame the other file sources still eat their own pinned frames, and the first source reads and fails by itself") {
    QTemporaryDir tmp;                                    // 20261111 ZJH 临时目录
    REQUIRE(tmp.isValid());
    const QString strDir = pinFolder(tmp.path());         // 20261111 ZJH 盘上 3 张图（灰 40 / 80 / 120）：乙吃钉住的，不该去读它们
    Flow f;                                               // 20261111 ZJH 甲（文件夹，路径无效）、乙（文件夹，有图）
    FlowNode a; a.strName = QStringLiteral("甲"); a.strType = QStringLiteral("ImageSource");
    a.params.set(QStringLiteral("source"), QStringLiteral("folder")); a.params.set(QStringLiteral("imageFile"), tmp.path() + QStringLiteral("/no_such_dir"));
    FlowNode b; b.strName = QStringLiteral("乙"); b.strType = QStringLiteral("ImageSource");
    b.params.set(QStringLiteral("source"), QStringLiteral("folder")); b.params.set(QStringLiteral("imageFile"), strDir);
    f.nodes = {a, b};
    LocalFlowRunner r(reg());                             // 20261111 ZJH 执行器
    LocalRunRequest q;
    q.flow = f;
    q.strStation = QStringLiteral("工位1");
    q.bPinFrame = true;                                   // 20261111 ZJH 钉图，但第一路没有主钉帧（pFrame 空）
    q.mapPinFrames.insert(QStringLiteral("乙"), pinFrame(pinGray(150)));   // 20261111 ZJH 乙钉自己的
    for (int i = 0; i < 3; ++i) {                         // 20261111 ZJH 连跑三次：乙每次都是钉住的 150（原来整体退回读盘：40 / 80 / 120）
        const LocalRunResult res = r.runSync(q);
        CHECK(pinPixel(pinOut(res, QStringLiteral("乙"))) == 150);              // 20261111 ZJH 乙吃自己钉的那张
        CHECK_FALSE(pinOut(res, QStringLiteral("甲")).IsInitialized());         // 20261111 ZJH 甲没出图
        bool bFailed = false;                                                  // 20261111 ZJH 甲在报告里是失败且带原因
        for (const NodeReport& nr : res.report.nodes) {
            if (nr.strName == QStringLiteral("甲")) bFailed = nr.status == abi::ToolStatus::Failed && !nr.strErr.isEmpty();
        }
        CHECK(bFailed);
    }
}

// 20260928 ZJH HALCON 优化段 3（docs/跨线协调-HALCON线程预算.md 方案 B）：试跑 / 批量跑图的工作线程此前没设 HALCON 线程预算、
// 吃全局 16 个，与产线工位线程抢核。照两件事：① 工作线程起跑后 tsp_thread_num 就是预算值（不必等第一次试跑）；
// ② 预算是**线程专属**的——另起一条从没设过的线程，读到的仍是 HALCON 的「未设置」-1，不会被工作线程的设置串过去。
// 不去读测试主线程：别的用例（TestSimCamera「HalconEngine: 初始化一次」）会在主线程上 setThreadNum，值取决于用例顺序
TEST_CASE("本地执行器: 工作线程带 HALCON 线程预算（tsp_thread_num），且只作用于工作线程") {
    ToolRegistry registry;   // 空注册表即可：只看线程设置，不跑流程
    LocalFlowRunner runner(registry);
    CHECK(runner.workerHalconThreads() == LocalFlowRunner::kHalconThreadBudget);
    CHECK(LocalFlowRunner::kHalconThreadBudget == 2);
    Hlong nOther = 0;        // 对照线程读到的 tsp_thread_num
    std::thread thOther([&nOther] { nOther = HalconCpp::HSystem::GetSystem("tsp_thread_num")[0].L(); });
    thOther.join();
    CHECK(nOther == -1);     // HALCON 文档：从没为某线程设过线程数时，get_system 对 'tsp_thread_num' 返回 -1
}

// 20261111 ZJH P4（多路检测工位每台相机各自一份标定）：试跑按「节点 → 来源相机」取标定，口径与产线 StationRunner 同一份（CalibSet）
TEST_CASE("P4 LocalFlowRunner: 多相机试跑——每一路用自己相机的标定、没标定的那一路报「这一路（相机 X）没有标定」且不借用别的路、重标某一台的文件下一轮就跟上；单相机请求（旧调用方）行为不变") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strCalA = QDir(tmp.path()).filePath("a.calib.json");   // CamA（主相机）0.05 mm/px
    const QString strCalB = QDir(tmp.path()).filePath("b.calib.json");   // CamB 0.1 mm/px
    vision::CalibTable tabA, tabB;
    QString strErr;
    REQUIRE(tabA.setScale(0.05, &strErr));
    REQUIRE(tabB.setScale(0.1, &strErr));
    REQUIRE_MESSAGE(tabA.save(strCalA, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(tabB.save(strCalB, &strErr), strErr.toStdString());
    // 20261111 ZJH 两台相机各一个图像源、各接一个像素转物理
    Flow f;
    for (const char* szCam : {"CamA", "CamB"}) {
        FlowNode src; src.strName = QStringLiteral("图像") + QString::fromLatin1(szCam); src.strType = "ImageSource";
        src.params.set("source", "camera"); src.params.set("camera", QString::fromLatin1(szCam));
        FlowNode conv; conv.strName = QStringLiteral("换算") + QString::fromLatin1(szCam); conv.strType = "PixelToPhysical";
        conv.params.set("nodeA", src.strName);
        f.nodes << src << conv;
        FlowEdge e; e.strFrom = src.strName; e.strTo = conv.strName; f.edges << e;
    }
    // 20261111 ZJH 一组两帧：主帧 CamA + 同组 CamB
    auto pMainFrame = std::make_shared<abi::Frame>();
    pMainFrame->strCamera = QStringLiteral("CamA");
    pMainFrame->hoImage.ReadImage(abi::expandEnv(kImg).toStdString().c_str());
    auto pPeerFrame = std::make_shared<abi::Frame>();
    pPeerFrame->strCamera = QStringLiteral("CamB");
    pPeerFrame->hoImage.ReadImage(abi::expandEnv(kImg).toStdString().c_str());
    pMainFrame->vecPeers.push_back(pPeerFrame);
    const auto fnStatus = [](const LocalRunResult& res, const char* szNode) {
        for (const vision::NodeReport& nr : res.report.nodes) if (nr.strName == QString::fromUtf8(szNode)) return nr;
        return vision::NodeReport();
    };
    const auto fnMm = [](const LocalRunResult& res, const char* szKey) {
        const QVariantList lst = res.scalars.value(QString::fromUtf8(szKey));
        return lst.isEmpty() ? std::numeric_limits<double>::quiet_NaN() : lst.first().toDouble();
    };
    LocalFlowRunner r(reg());
    LocalRunRequest q; q.flow = f; q.strStation = QStringLiteral("工位1"); q.pFrame = pMainFrame;
    q.strCalibration = strCalA;                                 // 主相机
    q.mapCameraCalibrations.insert(QStringLiteral("CamB"), strCalB);   // 其余相机
    q.strPrimaryCamera = QStringLiteral("CamA");
    q.nCameras = 2;
    LocalRunResult res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    CHECK(fnMm(res, "换算CamA.mmPerPixel") == doctest::Approx(0.05));   // 各用各的
    CHECK(fnMm(res, "换算CamB.mmPerPixel") == doctest::Approx(0.1));
    // 20261111 ZJH CamB 没有标定：这一路报错点名相机、不借用 CamA 的 0.05；CamA 不受影响
    q.mapCameraCalibrations.clear();
    res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    CHECK(fnMm(res, "换算CamA.mmPerPixel") == doctest::Approx(0.05));
    CHECK(fnStatus(res, "换算CamB").status == abi::ToolStatus::ConfigError);
    CHECK(fnStatus(res, "换算CamB").strErr.contains(QStringLiteral("这一路（相机 CamB）没有标定")));
    CHECK(std::isnan(fnMm(res, "换算CamB.mmPerPixel")));
    // 20261111 ZJH 重标 CamB（同一路径改写、修改时间推后）：下一轮用新值——缓存按文件而不是按「有没有」
    q.mapCameraCalibrations.insert(QStringLiteral("CamB"), strCalB);
    REQUIRE(tabB.setScale(0.2, &strErr));
    REQUIRE_MESSAGE(tabB.save(strCalB, &strErr), strErr.toStdString());
    {
        QFile file(strCalB);
        REQUIRE(file.open(QIODevice::ReadWrite));
        REQUIRE(file.setFileTime(QDateTime::currentDateTime().addSecs(60), QFileDevice::FileModificationTime));
    }
    res = r.runSync(q);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    CHECK(fnMm(res, "换算CamB.mmPerPixel") == doctest::Approx(0.2));
    CHECK(fnMm(res, "换算CamA.mmPerPixel") == doctest::Approx(0.05));
    // 20261111 ZJH 旧调用方（没给相机表 / 相机数）：只有主相机那一份，两台相机的节点都用它——与 P4 之前逐位相同
    LocalRunRequest old; old.flow = f; old.strStation = QStringLiteral("工位1"); old.pFrame = pMainFrame; old.strCalibration = strCalA;
    res = r.runSync(old);
    REQUIRE_MESSAGE(res.bOk, res.strError.toStdString());
    CHECK(fnMm(res, "换算CamA.mmPerPixel") == doctest::Approx(0.05));
    CHECK(fnMm(res, "换算CamB.mmPerPixel") == doctest::Approx(0.05));
}

// 20261111 ZJH P4：applyStationCalibration 把工位的全部相机标定抄进请求（所有开试跑的地方走它）
TEST_CASE("P4 applyStationCalibration: 主相机 / 其余相机的标定文件、主相机名与相机数都抄进试跑请求") {
    vision::StationDef def;
    def.strName = QStringLiteral("工位1");
    def.lstCameras = {QStringLiteral("CamA"), QStringLiteral("CamB"), QStringLiteral("CamC")};
    def.strCalibration = QStringLiteral("a.calib.json");
    def.mapCameraCalibrations.insert(QStringLiteral("CamC"), QStringLiteral("c.calib.json"));
    LocalRunRequest q;
    applyStationCalibration(&q, def);
    CHECK(q.strCalibration == QStringLiteral("a.calib.json"));
    CHECK(q.mapCameraCalibrations == def.mapCameraCalibrations);
    CHECK(q.strPrimaryCamera == QStringLiteral("CamA"));
    CHECK(q.nCameras == 3);
}
