// 20260903 ZJH 方案装配器（终审 I4/I6）：§5.6 热更新链的端到端——方案侧 setParam 校验通过 → 装配器把值转给对应
// 工位的运行实例 → 工位下一轮生效；以及一台相机被触发模式不同的工位共用时装配期直接拒绝
#include <doctest/doctest.h>
#include "CameraPluginHost.h"   // 20260905 ZJH 终审修复波（I4）新用例：装配插件相机需要先加载假插件宿主
#include "HalconEngine.h"
#include "PluginHost.h"
#include "SolutionAssembler.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QMutex>
#include <QStringList>
#include <QThread>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;
using quartz::app::SolutionAssembler;

namespace {

// 20260903 ZJH 与 TestStationRunner.cpp 同款的助手。各测试 .cpp 的匿名命名空间互不可见（内部链接），
// 只能各留一份；模板算子是真 DLL，注册表按进程只加载一次
ToolRegistry& templateRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}

// 20260903 ZJH 一个最小工位：一台相机、一个模板节点。JSON 走一遍 fromJson 是为了让队列/触发的默认值与真方案一致
StationDef makeStation(const QString& strStation, const QString& strCamera, TriggerMode mode) {
    StationDef def;
    QString strErr;
    REQUIRE(def.fromJson(QJsonDocument::fromJson(R"({
        "name": "工位", "cameras": ["Cam"],
        "trigger": {"mode": "Continuous", "timeoutMs": 200},
        "queue": {"capacity": 4, "policy": "DropOldest", "maxAgeMs": 500},
        "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}
    })").object(), &strErr));
    def.strName = strStation;
    def.lstCameras = QStringList{strCamera};
    def.trigger = mode;
    return def;
}

// 20260903 ZJH 发布回调在工位线程上跑，读写都走锁；不提供 last()（停机时在途那条会被协作中止，见终审 M9）
struct Collector {
    QMutex mutex;
    std::vector<RunRecord> vec;
    RecordPublisher publisher() {
        return [this](const RunRecord& r) {
            RunRecord copy = r;
            copy.pFrame.reset();   // 20260903 ZJH 记录持帧：测试囤记录会把相机池占空，存之前放掉帧，显示包留着
            QMutexLocker l(&mutex);
            vec.push_back(std::move(copy));
        };
    }
    size_t count() { QMutexLocker l(&mutex); return vec.size(); }
    RunRecord at(size_t i) { QMutexLocker l(&mutex); return vec.at(i); }
};

// 20260903 ZJH 上限轮询而不是固定 sleep：慢机器上多等一会儿，快机器上不白等
bool waitCount(Collector& c, size_t n, int nMaxMs) {
    for (int i = 0; i < nMaxMs / 10; ++i) { if (c.count() >= n) return true; QThread::msleep(10); }
    return c.count() >= n;
}

}

TEST_CASE("SolutionAssembler: 热更新链端到端下一轮生效；共用相机触发模式冲突装配期拒绝") {
    REQUIRE(HalconEngine::init(nullptr));
    SimCameraConfig camTemplate;
    camTemplate.nWidth = 64;
    camTemplate.nHeight = 48;
    camTemplate.dFps = 50.0;
    camTemplate.nPoolBlocks = kDefaultFrameQueueCapacity * 2 + 4;   // 一台相机可能喂多条队列

    SUBCASE("方案 setParam 经装配器转发到工位，下一轮生效") {
        // 20260903 ZJH 声明顺序是契约的一部分（终审 I2/I4）：col 在 assembler 之前——工位线程可能正在调发布回调，
        // 逆序析构保证「工位先停、col 后死」；solution 在 assembler 之后——bindSolution 的回调裸捕获装配器，
        // 装配器必须比方案活得久
        Collector col;
        SolutionAssembler assembler(templateRegistry());
        Solution solution = Solution::makeDefault();   // 工位1 / 相机 Sim1 / Continuous / 一个模板节点
        QString strErr;
        REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
        assembler.bindSolution(solution);              // 终审 I4：接上链条中间那一跳
        assembler.setPublisher(col.publisher());
        REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
        REQUIRE(waitCount(col, 2, 3000));              // 先确认链路本身在跑（此时 delayMs 还是缺省 0）

        const size_t nAtChange = col.count();
        QStringList fixes;
        REQUIRE_MESSAGE(solution.setParam(QStringLiteral("工位1"), QStringLiteral("模板"), QStringLiteral("delayMs"),
                                          30, templateRegistry(), &strErr, &fixes), strErr.toStdString());
        CHECK(fixes.isEmpty());                        // 30 在 [0,1000] 内，没有修正可回显
        CHECK(solution.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("模板"))->params.value(QStringLiteral("delayMs")).toInt() == 30);
        CHECK(solution.isDirty());
        // 20260903 ZJH 等到改值之后至少再来 3 条，然后读第 nAtChange+1 条（不是最后一条）：
        // 下标 nAtChange 那条可能是 setParam 之前就已经开跑、在途的一轮，拿不到新值；nAtChange+1 那一轮开跑前
        // 必定先做过 applyPendingParams，新值一定生效。而它后面还有记录，所以它绝不会是 stopAll() 协作中止掉的那条
        REQUIRE(waitCount(col, nAtChange + 3, 3000));
        const RunRecord rec = col.at(nAtChange + 1);
        CHECK(rec.strStation == "工位1");
        CHECK(rec.bHasFrame);
        CHECK(rec.source == TriggerSource::Continuous);
        REQUIRE(rec.report.nodes.size() == 1);
        CHECK(rec.report.nodes[0].status == ToolStatus::Ok);
        CHECK(rec.report.nodes[0].nUs >= 30000);       // 热更新真的传到工位线程并生效了
        assembler.stopAll();
    }

    SUBCASE("同一台相机被触发模式不同的工位共用：build 拒绝并点名相机与两个工位") {
        // 20260903 ZJH 终审 I6：Cam1 被连续工位与软触发工位同时列出。相机的 TriggerMode 只有一份，软触发工位会把它
        // 切成 On，连续工位从此一帧都收不到——不检出来的话 startAll() 返回 true、进程照跑、那个工位的计数永远是 0
        SolutionAssembler assembler(templateRegistry());
        Solution solution = Solution::makeEmpty(QStringLiteral("冲突方案"));
        solution.stations.push_back(makeStation(QStringLiteral("连续工位"), QStringLiteral("Cam1"), TriggerMode::Continuous));
        solution.stations.push_back(makeStation(QStringLiteral("软触发工位"), QStringLiteral("Cam1"), TriggerMode::Software));
        QString strErr;
        CHECK_FALSE(assembler.build(solution, camTemplate, &strErr));
        CHECK(strErr.contains("Cam1"));                // 点名相机
        CHECK(strErr.contains("连续工位"));
        CHECK(strErr.contains("软触发工位"));
        CHECK(strErr.contains("Continuous"));          // 模式名而不是枚举整数，现场看得懂
        CHECK(strErr.contains("Software"));
        CHECK(assembler.stationNames().isEmpty());     // Ruling 13 的守卫照常把三个容器清回空
    }
}

// 20260905 ZJH 终审修复波（I4）：插件相机路径的池块数规则改成与 Sim 分支同一条——(bExplicit ? spec.nPoolBlocks
// : 派生值) + nConsumers，不再用 std::max。这条用 Fake 品牌相机（走插件分支）验证：方案显式给 poolBlocks=4，
// 一个消费工位，在当时 +nConsumers 规则下最终池块数应为 4+1=5——旧写法 std::max(4, 派生值+1) 在派生值+1 恰好
// <=4 时才会得到 4（不是 5），本用例的队列容量走 makeStation() 的缺省 4（派生值=4*2+4=12，+1=13），旧写法会
// 得到 max(4,13)=13，与规则的 5 明显不同，能把这条改动的行为差异测出来
// 20260907 ZJH U1-c Task 4：加数由 +nConsumers 改为 +2×nConsumers+1——网格每工位一格各持一帧 + 节流器每
// 工位一槽 + 编辑器预览一帧（设计 §2.3），无头路径同一规则，多留几块无害。本用例仍是 1 个消费工位，断言改为
// 4 + 2×1 + 1 = 7
// 20260909 ZJH U1-d Task 6：常数项 +1 → +2（第四个持帧方：节点设置窗口可见时钉住的同工位最近一帧，
// 设计 §5.3）。本用例断言随之改为 4 + 2×1 + 2 = 8
TEST_CASE("SolutionAssembler: 插件相机池块数规则与 Sim 分支统一（Fake 品牌，显式 poolBlocks + 一个消费工位）") {
    REQUIRE(HalconEngine::init(nullptr));

    // 20260905 ZJH 与 TestPluginCamera.cpp::fakeVtable()/TestCameraPluginHost.cpp 同款取表方式：
    // 宿主内部对同一文件有去重，这里另起一个局部宿主不会导致重复注册
    CameraPluginHost host;
    REQUIRE(host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras")) >= 1);
    REQUIRE(host.brands().contains(QStringLiteral("Fake")));

    SolutionAssembler assembler(templateRegistry(), &host);
    Solution solution = Solution::makeEmpty(QStringLiteral("插件相机池块数方案"));
    QJsonObject camJson;
    camJson.insert(QStringLiteral("brand"), QStringLiteral("Fake"));
    camJson.insert(QStringLiteral("poolBlocks"), 4);
    solution.cameras.insert(QStringLiteral("Cam1"), camJson);
    solution.stations.push_back(makeStation(QStringLiteral("工位1"), QStringLiteral("Cam1"), TriggerMode::Continuous));

    SimCameraConfig camTemplate;   // 20260905 ZJH 这条相机走插件分支，camTemplate 用不到，给默认值只是满足 build() 的签名
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());

    ICamera* pCam = assembler.camera(QStringLiteral("Cam1"));
    REQUIRE(pCam != nullptr);
    REQUIRE(pCam->pool() != nullptr);   // 20260905 ZJH open() 已在 build() 内部成功执行，池此刻已经建好
    CHECK(pCam->pool()->stats().nTotal == 8);   // 20260909 ZJH U1-d Task 6：4（显式）+ 2×1（格+节流器）+ 2（编辑器预览 + 节点设置窗口）
}

// 20260907 ZJH U1-c Task 4：新增用例——两个工位共用同一台插件相机时，加数按「消费工位数」走，不是常量。
// 只用上面单消费工位的用例测不出这条关键行为（1 个工位时 2×1+1=3 与随便哪个常量都可能撞上，压不住「乘 2」
// 这条本质）；这里 2 个工位共用 Cam1、同样显式 poolBlocks=4，加数应为 2×2+1=5，最终 4+5=9，
// 断言若仍算成「+nConsumers」的 4+2=6 或算成上一条用例误改出来的常量就会在这里失败
// 20260909 ZJH U1-d Task 6：常数项 +1 → +2（节点设置窗口那一块），加数变成 2×2+2=6、最终 4+6=10。
// 「乘 2」这条本质仍被本用例压住：两条用例的差值（10−8=2）只可能来自 2×ΔnConsumers，与常数项无关
TEST_CASE("SolutionAssembler: 插件相机池块数规则——两个工位共用一台相机按 2×消费工位数+2 累加") {
    REQUIRE(HalconEngine::init(nullptr));

    // 20260907 ZJH 与上一条用例同款取表方式：宿主内部对同一文件有去重，这里另起一个局部宿主不会导致重复注册
    CameraPluginHost host;
    REQUIRE(host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras")) >= 1);
    REQUIRE(host.brands().contains(QStringLiteral("Fake")));

    SolutionAssembler assembler(templateRegistry(), &host);
    Solution solution = Solution::makeEmpty(QStringLiteral("插件相机池块数方案-两工位共用"));
    QJsonObject camJson;
    camJson.insert(QStringLiteral("brand"), QStringLiteral("Fake"));
    camJson.insert(QStringLiteral("poolBlocks"), 4);
    solution.cameras.insert(QStringLiteral("Cam1"), camJson);
    // 20260907 ZJH 两个工位共用同一个相机名 Cam1，照 makeStation() 的构造方式各起一个；触发模式都用 Continuous
    // 避免撞上「触发模式冲突」那条独立的装配期拒绝规则（§I6，与本用例要测的池块加数规则无关）
    solution.stations.push_back(makeStation(QStringLiteral("工位1"), QStringLiteral("Cam1"), TriggerMode::Continuous));
    solution.stations.push_back(makeStation(QStringLiteral("工位2"), QStringLiteral("Cam1"), TriggerMode::Continuous));

    SimCameraConfig camTemplate;   // 20260907 ZJH 这条相机走插件分支，camTemplate 用不到，给默认值只是满足 build() 的签名
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());

    ICamera* pCam = assembler.camera(QStringLiteral("Cam1"));
    REQUIRE(pCam != nullptr);
    REQUIRE(pCam->pool() != nullptr);   // 20260907 ZJH open() 已在 build() 内部成功执行，池此刻已经建好
    CHECK(pCam->pool()->stats().nTotal == 10);   // 20260909 ZJH U1-d Task 6：4（显式）+ 2×2（两工位各占格+节流器）+ 2（编辑器预览 + 节点设置窗口）
}
