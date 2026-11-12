// 20260908 ZJH U1-d：显示包打包从 StationRunner::runOne 抽成公开函数，三道闸门逐条验证
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "DisplayPack.h"
#include "FlowEngine.h"
#include "HalconEngine.h"          // 20261111 ZJH 多路显示帧用例要造真图
#include "StationFrameSource.h"   // 20261111 ZJH routeFrameTag
#include "ResultTable.h"
using namespace quartz::vision;
using namespace quartz::abi;
namespace {
// 20260908 ZJH 造一条状态 Ok 的节点报告：strName 由调用方指定，其余取常见的「跑成功」默认值
NodeReport ok(const QString& n) { NodeReport r; r.strName = n; r.status = ToolStatus::Ok; r.nUs = 5; return r; }
}
TEST_CASE("buildDisplayPack: 全 Ok 无判定节点 → bOk；节点 ok 键假 → 不合格；判定节点 NG → 不合格；中止 → 不合格") {
    ResultTable table;
    table.setScalar(QStringLiteral("A"), QLatin1String(kFieldOk), {true});
    table.setScalar(QStringLiteral("B"), QLatin1String(kFieldOk), {true});
    RunReport rep; rep.nodes = {ok(QStringLiteral("A")), ok(QStringLiteral("B"))}; rep.bOk = true;
    DisplayPack p = buildDisplayPack(rep, table, {});
    CHECK(p.bOk);
    REQUIRE(p.nodes.size() == 2);
    CHECK(p.nodes[0].strNode == QStringLiteral("A")); CHECK(p.nodes[0].bOk); CHECK(p.nodes[0].nUs == 5);
    // 节点写了 ok=false：故障维度
    table.setScalar(QStringLiteral("B"), QLatin1String(kFieldOk), {false});
    CHECK_FALSE(buildDisplayPack(rep, table, {}).bOk);
    // 判定节点 NG：判据维度（B 是判定）
    table.setScalar(QStringLiteral("B"), QLatin1String(kFieldOk), {true});
    table.setScalar(QStringLiteral("A"), QLatin1String(kFieldOk), {true});
    CHECK(buildDisplayPack(rep, table, {QStringLiteral("B")}).bOk);
    table.setScalar(QStringLiteral("B"), QLatin1String(kFieldOk), {false});
    CHECK_FALSE(buildDisplayPack(rep, table, {QStringLiteral("B")}).bOk);
    // 中止
    table.setScalar(QStringLiteral("B"), QLatin1String(kFieldOk), {true});
    rep.bAborted = true;
    CHECK_FALSE(buildDisplayPack(rep, table, {}).bOk);
    // 没写 ok 键的节点按状态算；status 非 Ok 即不合格
    RunReport rep2; NodeReport bad = ok(QStringLiteral("C")); bad.status = ToolStatus::Failed; rep2.nodes = {bad};
    CHECK_FALSE(buildDisplayPack(rep2, table, {}).bOk);
    CHECK_FALSE(buildDisplayPack(rep2, table, {}).nodes[0].bOk);
}

// 20260914 ZJH M0-T2（缺口存档 U-07）：节点的失败原因要送到界面。
// 这条链的前半段本来就通——FlowEngine.cpp 已经把算子的 ctx.strError 存进 NodeReport::strErr——
// 但打包给界面时没抄过去，于是现场看到的永远只有一个红点，没有一句「为什么」。
// 本用例钉住这一跳：**打包必须把 strErr 原样带上**，谁把这一行删了都会在这里失败。
TEST_CASE("buildDisplayPack: 节点失败原因原样送进 NodeBrief") {
    ResultTable table;
    RunReport rep;
    NodeReport bad = ok(QStringLiteral("找圆"));
    bad.status = ToolStatus::Failed;
    bad.strErr = QStringLiteral("HALCON 异常：#3510 圆心落在图像外");
    NodeReport good = ok(QStringLiteral("卡尺"));   // 20260914 ZJH 成功的节点：错误串必须是空的，不许留上一轮的
    rep.nodes = {bad, good};

    const DisplayPack p = buildDisplayPack(rep, table, {});
    REQUIRE(p.nodes.size() == 2);
    CHECK(p.nodes[0].strError == QStringLiteral("HALCON 异常：#3510 圆心落在图像外"));
    CHECK(p.nodes[1].strError.isEmpty());
    // 20260914 ZJH 顺带钉住：错误串与既有的状态/合格位是**各自独立**的三件事，
    // 不能有人把"有错误串"与"status 非 Ok"合并成一个判据——算子完全可以在 Ok 的同时留一句提示
    CHECK(p.nodes[0].status == ToolStatus::Failed);
    CHECK_FALSE(p.nodes[0].bOk);
}

// 20260927 ZJH ④：跳过原因原样进简报（界面按它措辞）。buildDisplayPack 原先用位置初始化，尾部新字段漏传照样编得过、
// 只会静默停在 None——本用例钉住「按字段名赋值」这一跳
TEST_CASE("④ buildDisplayPack: 跳过原因原样送进简报；普通停用算通过，停用的判定（引擎写了 ok=false）判不合格") {
    ResultTable table;
    RunReport rep;
    NodeReport off = ok(QStringLiteral("卡尺")); off.status = ToolStatus::Skipped; off.nUs = 0; off.skipReason = SkipReason::Disabled;
    NodeReport other = ok(QStringLiteral("找圆")); other.status = ToolStatus::Skipped; other.nUs = 0; other.skipReason = SkipReason::OnlyOther;
    NodeReport ran = ok(QStringLiteral("匹配"));
    rep.nodes = {off, other, ran};
    const DisplayPack p = buildDisplayPack(rep, table, {});
    REQUIRE(p.nodes.size() == 3);
    CHECK(p.nodes[0].skipReason == SkipReason::Disabled);
    CHECK(p.nodes[1].skipReason == SkipReason::OnlyOther);
    CHECK(p.nodes[2].skipReason == SkipReason::None);
    CHECK(p.nodes[0].bOk);   // 普通停用：用户的处置，算通过（09-18 口径不变）
    CHECK(p.bOk);

    // J1：停用的判定——引擎在跳过出口写了 判定.ok=false，显示包照常读表，判不合格（口径只在引擎一处定）
    RunReport rep2;
    NodeReport judgeOff = ok(QStringLiteral("判定")); judgeOff.status = ToolStatus::Skipped; judgeOff.skipReason = SkipReason::Disabled;
    judgeOff.strErr = QStringLiteral("判定已停用——停用判定时工位每件判不合格");
    rep2.nodes = {ran, judgeOff};
    table.setScalar(QStringLiteral("判定"), QLatin1String(kFieldOk), {false});
    const DisplayPack p2 = buildDisplayPack(rep2, table, {QStringLiteral("判定")});
    CHECK_FALSE(p2.bOk);
    REQUIRE(p2.nodes.size() == 2);
    CHECK_FALSE(p2.nodes[1].bOk);
    CHECK(p2.nodes[1].strError.contains(QStringLiteral("判定已停用")));
}

// 20261111 ZJH 多图像源（文件 / 文件夹）工位的显示帧：路按流程顺序给（lstRoutes），不是按节点名排序
namespace {
// 20261111 ZJH 造一张 nW × nH 的灰度图（图幅各路不同，用例靠图幅认「这是哪一路的图」）
HalconCpp::HImage makeRouteImage(int nW, int nH) {
    HalconCpp::HImage img;                                   // 20261111 ZJH 新图
    img.GenImageConst("byte", nW, nH);                       // 20261111 ZJH 常量灰度图
    return img;                                              // 20261111 ZJH 交回
}
// 20261111 ZJH 往结果表里写一路图像源的输出：来源文件名 + 图（模拟 ImageSource 读盘成功）
void putRoute(ResultTable& table, const QString& strNode, int nW, int nH) {
    table.setScalar(strNode, QStringLiteral("sourceFile"), {QStringLiteral("x.png")});   // 20261111 ZJH 来源文件非空 = 文件来源
    table.setImage(strNode, QStringLiteral("image"), makeRouteImage(nW, nH));            // 20261111 ZJH 这一路读到的图
}
// 20261111 ZJH 一帧图的宽（读不出为 -1）
int widthOf(const FramePtr& p) { return p ? static_cast<int>(p->hoImage.Width().L()) : -1; }
}

TEST_CASE("displayFrameFor routes: main frame follows flow order not name order; the others hang on vecPeers with their own tags; a missing first route is replaced by the next; all missing gives null; empty route list keeps the old behaviour") {
    REQUIRE(HalconEngine::init(nullptr));
    // 20261111 ZJH 节拍帧：只带元数据、没有像素（文件来源的真实情况）
    auto pTick = std::make_shared<Frame>();
    pTick->nFrameId = 7;
    pTick->nPartNo = 9;
    pTick->strCamera = QStringLiteral("节拍");
    const QStringList lstRoutes{QStringLiteral("Z源"), QStringLiteral("A源")};   // 20261111 ZJH 流程顺序：Z 在前，名字排序是 A 在前
    SUBCASE("both routes have images: main = first route in flow order") {
        ResultTable table;
        putRoute(table, QStringLiteral("Z源"), 64, 48);
        putRoute(table, QStringLiteral("A源"), 96, 72);
        const FramePtr p = displayFrameFor(table, {QStringLiteral("A源"), QStringLiteral("Z源")}, pTick, lstRoutes);   // 20261111 ZJH 老参数故意按名字排序给
        REQUIRE(p);
        CHECK(widthOf(p) == 64);                                         // 20261111 ZJH 主帧 = Z 源（流程第一路）的图
        CHECK(p->strCamera == routeFrameTag(QStringLiteral("Z源")));      // 20261111 ZJH 帧标签是那一路的
        CHECK(p->nFrameId == 7);                                         // 20261111 ZJH 元数据从节拍帧继承
        CHECK(p->nPartNo == 9);
        REQUIRE(p->vecPeers.size() == 1);
        CHECK(widthOf(p->vecPeers.at(0)) == 96);                         // 20261111 ZJH 第二路挂在同组帧里
        CHECK(p->vecPeers.at(0)->strCamera == routeFrameTag(QStringLiteral("A源")));
        CHECK(p->vecPeers.at(0)->vecPeers.empty());                      // 20261111 ZJH 外壳不带同组帧（不套娃）
        CHECK(p->vecPeers.at(0)->nFrameId == 7);                         // 20261111 ZJH 外壳同样继承元数据
    }
    SUBCASE("first route missing: the second route takes the main frame and its tag") {
        ResultTable table;
        putRoute(table, QStringLiteral("A源"), 96, 72);   // 20261111 ZJH Z 源读图失败（表里没有它的输出）
        const FramePtr p = displayFrameFor(table, {QStringLiteral("A源")}, pTick, lstRoutes);
        REQUIRE(p);
        CHECK(widthOf(p) == 96);
        CHECK(p->strCamera == routeFrameTag(QStringLiteral("A源")));
        CHECK(p->vecPeers.empty());
    }
    SUBCASE("second route missing: main is the first, no peers") {
        ResultTable table;
        putRoute(table, QStringLiteral("Z源"), 64, 48);
        const FramePtr p = displayFrameFor(table, {QStringLiteral("Z源")}, pTick, lstRoutes);
        REQUIRE(p);
        CHECK(widthOf(p) == 64);
        CHECK(p->strCamera == routeFrameTag(QStringLiteral("Z源")));
        CHECK(p->vecPeers.empty());
    }
    SUBCASE("a route whose sourceFile is empty counts as missing (camera-style output)") {
        ResultTable table;
        putRoute(table, QStringLiteral("Z源"), 64, 48);
        table.setScalar(QStringLiteral("Z源"), QStringLiteral("sourceFile"), {QString()});   // 20261111 ZJH 来源文件空串
        putRoute(table, QStringLiteral("A源"), 96, 72);
        const FramePtr p = displayFrameFor(table, {}, pTick, lstRoutes);
        REQUIRE(p);
        CHECK(widthOf(p) == 96);
    }
    SUBCASE("no route has an image: null") {
        ResultTable table;
        CHECK_FALSE(displayFrameFor(table, {}, pTick, lstRoutes));
    }
    SUBCASE("empty route list: old behaviour, first image source in the given order, no tag change, no peers") {
        ResultTable table;
        putRoute(table, QStringLiteral("Z源"), 64, 48);
        putRoute(table, QStringLiteral("A源"), 96, 72);
        const FramePtr p = displayFrameFor(table, {QStringLiteral("A源"), QStringLiteral("Z源")}, pTick);
        REQUIRE(p);
        CHECK(widthOf(p) == 96);                          // 20261111 ZJH 老行为：按调用方给的顺序第一个交图的
        CHECK(p->strCamera == QStringLiteral("节拍"));    // 20261111 ZJH 标签不动
        CHECK(p->vecPeers.empty());
    }
    SUBCASE("a single-entry route list behaves as the old path") {
        ResultTable table;
        putRoute(table, QStringLiteral("Z源"), 64, 48);
        const FramePtr p = displayFrameFor(table, {QStringLiteral("Z源")}, pTick, QStringList{QStringLiteral("Z源")});
        REQUIRE(p);
        CHECK(p->strCamera == QStringLiteral("节拍"));    // 20261111 ZJH 路数不足 2：不打标签
    }
}

// 20261111 ZJH 混合工位（相机来源 + 启用着的读盘图像源）的显示帧：lstDiskPeers = diskRoutesOfCameraStation。
// 主帧仍是相机的（像素与相机同组帧都保留），读盘路的图各出一个外壳挂进同组帧；绝不走「换像素」的老分支
TEST_CASE("displayFrameFor disk peers: the main frame keeps the camera pixels and camera peers, disk routes hang on vecPeers with route tags; a route without an image is not hung; an empty list keeps the old behaviour") {
    REQUIRE(HalconEngine::init(nullptr));
    // 20261111 ZJH 两台相机的组帧：主帧 Cam1（宽 200）、同组 Cam2（宽 220）
    auto pCam2 = std::make_shared<Frame>();
    pCam2->strCamera = QStringLiteral("Cam2");
    pCam2->hoImage = makeRouteImage(220, 180);
    auto pCam1 = std::make_shared<Frame>();
    pCam1->nFrameId = 5;
    pCam1->nPartNo = 3;
    pCam1->strCamera = QStringLiteral("Cam1");
    pCam1->hoImage = makeRouteImage(200, 150);
    pCam1->vecPeers.push_back(pCam2);
    const QStringList lstDisk{QStringLiteral("Z盘"), QStringLiteral("A盘")};   // 20261111 ZJH 读盘路：流程顺序 Z 在前
    SUBCASE("two cameras + two disk routes with images: camera pixels and peers kept, shells appended in route order") {
        ResultTable table;
        putRoute(table, QStringLiteral("Z盘"), 64, 48);
        putRoute(table, QStringLiteral("A盘"), 96, 72);
        const FramePtr p = displayFrameFor(table, {QStringLiteral("A盘"), QStringLiteral("Z盘")}, pCam1, {}, lstDisk);   // 20261111 ZJH 老参数按名字排序给，必须不被采用
        REQUIRE(p);
        CHECK(widthOf(p) == 200);                                     // 20261111 ZJH 主帧像素仍是相机的
        CHECK(p->strCamera == QStringLiteral("Cam1"));                // 20261111 ZJH 主帧标签不变
        CHECK(p->nFrameId == 5);
        CHECK(p->nPartNo == 3);
        REQUIRE(p->vecPeers.size() == 3);                             // 20261111 ZJH 相机同组帧 1 + 读盘外壳 2
        CHECK(p->vecPeers.at(0)->strCamera == QStringLiteral("Cam2"));   // 20261111 ZJH 相机同组帧保留在前
        CHECK(widthOf(p->vecPeers.at(0)) == 220);
        CHECK(p->vecPeers.at(1)->strCamera == routeFrameTag(QStringLiteral("Z盘")));   // 20261111 ZJH 读盘外壳按路序挂在后面
        CHECK(widthOf(p->vecPeers.at(1)) == 64);
        CHECK(p->vecPeers.at(2)->strCamera == routeFrameTag(QStringLiteral("A盘")));
        CHECK(widthOf(p->vecPeers.at(2)) == 96);
        CHECK(p->vecPeers.at(1)->vecPeers.empty());                   // 20261111 ZJH 外壳不套娃
        CHECK(p->vecPeers.at(1)->nFrameId == 5);                      // 20261111 ZJH 外壳继承元数据
        CHECK(widthOf(pCam1) == 200);                                 // 20261111 ZJH 工位线程交来的原帧不被改
        CHECK(pCam1->vecPeers.size() == 1);
    }
    SUBCASE("a disk route without an image this round is not hung") {
        ResultTable table;
        putRoute(table, QStringLiteral("A盘"), 96, 72);   // 20261111 ZJH Z 盘这一轮没读到图
        const FramePtr p = displayFrameFor(table, {}, pCam1, {}, lstDisk);
        REQUIRE(p);
        REQUIRE(p->vecPeers.size() == 2);
        CHECK(p->vecPeers.at(1)->strCamera == routeFrameTag(QStringLiteral("A盘")));
    }
    SUBCASE("no disk route has an image: the camera frame as it is, no extra peers") {
        ResultTable table;
        const FramePtr p = displayFrameFor(table, {}, pCam1, {}, lstDisk);
        REQUIRE(p);
        CHECK(widthOf(p) == 200);
        CHECK(p->vecPeers.size() == 1);
    }
    SUBCASE("a route whose sourceFile is empty counts as missing") {
        ResultTable table;
        putRoute(table, QStringLiteral("Z盘"), 64, 48);
        table.setScalar(QStringLiteral("Z盘"), QStringLiteral("sourceFile"), {QString()});   // 20261111 ZJH 来源文件空串
        const FramePtr p = displayFrameFor(table, {}, pCam1, {}, lstDisk);
        REQUIRE(p);
        CHECK(p->vecPeers.size() == 1);
    }
    SUBCASE("a single-camera frame gets the disk route as its only peer, pixels untouched even when the old list names the disk source") {
        ResultTable table;
        putRoute(table, QStringLiteral("Z盘"), 64, 48);
        auto pSingle = std::make_shared<Frame>();
        pSingle->strCamera = QStringLiteral("Cam1");
        pSingle->hoImage = makeRouteImage(200, 150);
        const FramePtr p = displayFrameFor(table, {QStringLiteral("Z盘")}, pSingle, {}, QStringList{QStringLiteral("Z盘")});
        REQUIRE(p);
        CHECK(widthOf(p) == 200);                                     // 20261111 ZJH 不再被读盘图顶掉
        REQUIRE(p->vecPeers.size() == 1);
        CHECK(widthOf(p->vecPeers.at(0)) == 64);
        CHECK(p->vecPeers.at(0)->strCamera == routeFrameTag(QStringLiteral("Z盘")));
    }
    SUBCASE("empty disk list: same as before, the camera frame is returned as it is") {
        ResultTable table;
        putRoute(table, QStringLiteral("Z盘"), 64, 48);
        const FramePtr p = displayFrameFor(table, {}, pCam1);
        CHECK(p == pCam1);                                            // 20261111 ZJH 相机来源且图像源没交文件图：原帧原样返回
        CHECK(p->vecPeers.size() == 1);
    }
    // 20261112 ZJH 评审 B6：读盘外壳不继承相机帧的保活——读盘图的像素归 HALCON 自己管，存图的令牌键是「工位|路标签」、不受相机在途令牌约束；
    // 继承了就会在盘慢时多钉相机池块。相机同组帧与主帧外壳的保活照旧
    SUBCASE("disk route shells do not inherit the camera frame's keep-alive; the main shell and the camera peers keep theirs") {
        auto pPoolMain = std::make_shared<int>(1);                    // 20261112 ZJH 假的「相机池」保活（主帧）
        auto pPoolPeer = std::make_shared<int>(2);                    // 20261112 ZJH 假的「相机池」保活（同组 Cam2）
        pCam1->pKeepAlive = pPoolMain;                                // 20261112 ZJH 主帧带保活
        pCam2->pKeepAlive = pPoolPeer;                                // 20261112 ZJH 同组帧带保活
        ResultTable table;
        putRoute(table, QStringLiteral("Z盘"), 64, 48);
        putRoute(table, QStringLiteral("A盘"), 96, 72);
        const FramePtr p = displayFrameFor(table, {}, pCam1, {}, lstDisk);
        REQUIRE(p);
        REQUIRE(p->vecPeers.size() == 3);                             // 20261112 ZJH 相机同组帧 1 + 读盘外壳 2
        CHECK(p->pKeepAlive == pPoolMain);                            // 20261112 ZJH 主帧外壳的保活还在（像素是相机池里的）
        CHECK(p->vecPeers.at(0)->pKeepAlive == pPoolPeer);            // 20261112 ZJH 相机同组帧的保活还在
        CHECK_FALSE(p->vecPeers.at(1)->pKeepAlive);                   // 20261112 ZJH 读盘外壳不钉相机池块
        CHECK_FALSE(p->vecPeers.at(2)->pKeepAlive);
        CHECK(pPoolMain.use_count() == 3);                            // 20261112 ZJH 本地一份 + pCam1 一份 + 主帧外壳一份；读盘外壳没有再多拿一份
        CHECK(widthOf(p->vecPeers.at(1)) == 64);                      // 20261112 ZJH 外壳的像素仍在（HALCON 自己引用计数）
    }
}
