// 20260903 ZJH 方案装配器（终审 I4/I6）：§5.6 热更新链的端到端——方案侧 setParam 校验通过 → 装配器把值转给对应
// 工位的运行实例 → 工位下一轮生效；以及一台相机被触发模式不同的工位共用时装配期直接拒绝
#include <doctest/doctest.h>
#include "CameraPluginHost.h"   // 20260905 ZJH 终审修复波（I4）新用例：装配插件相机需要先加载假插件宿主
#include "HalconEngine.h"
#include "Logger.h"         // 20261101 ZJH 热更新日志用例：把日志接到内存里按级别数
#include "PluginCamera.h"   // 20260929 ZJH M9 C4：看相机自己的出帧计数（退预览后到底取没取流）
#include "PluginHost.h"
#include "SolutionAssembler.h"
#include "SolutionInterface.h"   // 20261015 ZJH Q13c-T2：开放标记
#include "StationFrameSource.h"   // 20261111 ZJH imageSourceRoutesOf（多路文件夹用例）
#include <HalconCpp.h>      // 20260929 ZJH M9 C5：给通用 GenICam 相机（文件接口）写一张图
#include <QCoreApplication>
#include <QElapsedTimer>   // 20260929 ZJH M9 C4：等预览帧
#include <QDir>            // 20260929 ZJH ③ 核实：回放目录
#include <QJsonDocument>
#include <QTemporaryDir>   // 20260929 ZJH ③ 核实：回放目录
#include <algorithm>        // 20260929 ZJH ③ 核实：std::max
#include <QMutex>
#include <QPair>            // 20261101 ZJH 日志行：级别 + 整行
#include <QStringList>
#include <QThread>
#include <QUuid>            // 20261101 ZJH 临时日志目录名
#include <QVector>          // 20261101 ZJH 收到的日志行
#include <atomic>   // 20260927 ZJH ① 结果落库：假落盘出口的计数
#include <memory>           // 20261101 ZJH 日志收集器的 shared_ptr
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
        CHECK_FALSE(solution.bindingProblem().isEmpty());   // 20260929 ZJH M9 C4：设备窗口的预检与装配期拒绝同一口径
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
//
// 20260913 ZJH HC1-T4 更新（高并发架构线，U1-c 延后项 M-8 落地）：本用例原来钉的 10 块**就是那个缺陷本身**。
// 旧公式每多一个消费工位只加 2 块（一格 + 一个节流器槽），却漏了最大的一项——**每个消费工位有自己一条
// 独立的帧队列**，满队列就是 队列容量 块。两工位、容量 4 时真实需求是 2×(4+4)+6 = 22 块，旧式给 10 块，
// 采集侧会真的借不到块、真的丢帧。新公式 基数 + (N−1)×(队列容量+4) + 4 ⇒ 4 + 1×8 + 4 = **16**。
// 本用例原本要证的东西一个字没变、而且更强：单消费工位那条用例仍是 8（N=1 逐字退化成旧式，出货方案不受
// 影响），两条的差值 16−8 = 8 = (队列容量 + 4)，正是「每多一个消费工位该补的那一份」，与常数项无关。
// 推导与三档对照见 src/07适配层/README.md 的「M-8 已修」一节与 TestPoolBudget.cpp
TEST_CASE("SolutionAssembler: 插件相机池块数规则——两个工位共用一台相机，每多一个工位补一份(队列容量+4)") {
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
    // 20260913 ZJH HC1-T4：4（显式基数，含第一个消费工位那一份）+ 1×(4+4)（第二个消费工位：自己那条满队列 4
    // + 正在跑 1 + 节流器 1 + 运行画面 1 + 网格一格 1）+ 4（桥在途 4 与编辑器/设置窗口各 1，折进常数项）= 16
    CHECK(pCam->pool()->stats().nTotal == 16);
}


// ================================ 20260909 ZJH U1-e A（设计 §3.4/§3.6）================================
// 用户实测提的问题是「模拟相机为什么会常驻？不应该按照我配置的流程走吗」。以下四条用例钉住新规矩：工位的取图
// 来源以**流程里的图像源节点**为准——文件/文件夹来源的工位一台相机都不建（方案 cameras 段里列了也不建），
// 节拍由工位内部的 FrameClock 给；硬触发与文件来源不兼容，装配期就拒绝；相机来源的工位行为一个字节都不变
#include "PathExpand.h"          // 20260909 ZJH 例图路径写成 ${HALCONEXAMPLES}/...，比对期望宽度时要先展开
#include <HalconCpp.h>
#include <QJsonArray>
#include <QJsonObject>

namespace {

// 20260909 ZJH 文件来源工位：流程里一个图像源节点，source=file 指向 HALCON 自带例图。cameras 段仍写着相机名——
// 这正是要测的场景（老方案原样保留 cameras，改了图像源来源之后就不该再开那台相机）
StationDef makeFileSourceStation(const QString& strStation, const QString& strCamera, TriggerMode mode,
                                 const QString& strImageFile, double dFps) {
    QJsonObject params;
    params.insert(QStringLiteral("source"), QStringLiteral("file"));
    params.insert(QStringLiteral("imageFile"), strImageFile);
    params.insert(QStringLiteral("fps"), dFps);
    QJsonObject node;
    node.insert(QStringLiteral("name"), QStringLiteral("图像源"));
    node.insert(QStringLiteral("type"), QStringLiteral("ImageSource"));
    node.insert(QStringLiteral("params"), params);
    QJsonObject flow;
    flow.insert(QStringLiteral("nodes"), QJsonArray{node});
    flow.insert(QStringLiteral("edges"), QJsonArray{});
    QJsonObject o;
    o.insert(QStringLiteral("name"), strStation);
    o.insert(QStringLiteral("cameras"), QJsonArray{strCamera});
    QJsonObject trig;
    trig.insert(QStringLiteral("mode"), QLatin1String(triggerModeName(mode)));
    trig.insert(QStringLiteral("timeoutMs"), 500);
    o.insert(QStringLiteral("trigger"), trig);
    o.insert(QStringLiteral("flow"), flow);
    StationDef def;
    QString strErr;
    REQUIRE_MESSAGE(def.fromJson(o, &strErr), strErr.toStdString());
    return def;
}

// 20260909 ZJH 与上面的 Collector 分工不同：这条要看**显示帧的像素宽**（证明 displayFrameFor 把节拍帧换成了
// 盘上那张图），所以不能像 Collector 那样 reset 掉 pFrame，只在发布回调里就地把宽度记下来（节拍帧不持池块，
// 显示帧的 HImage 是 HALCON 自有内存，囤着它没有池块账的问题；只留一个 int 更省事，也不会把帧带出工位线程）
struct WidthCollector {
    QMutex           mutex;
    std::vector<int> vecWidths;
    RecordPublisher publisher() {
        return [this](const RunRecord& r) {
            int nW = 0;
            // 20260909 ZJH 修复轮 1（I1）：三种取值各有含义——0 = 记录里根本没有帧（pFrame 空指针），
            // -1 = 有帧但图幅读不出来（未初始化的 HImage，正是 I1 要根除的那种），>0 = 真图的像素宽
            if (r.pFrame) { try { nW = static_cast<int>(r.pFrame->hoImage.Width().L()); } catch (HalconCpp::HException&) { nW = -1; } }
            QMutexLocker l(&mutex);
            vecWidths.push_back(nW);
        };
    }
    size_t count() { QMutexLocker l(&mutex); return vecWidths.size(); }
    int at(size_t i) { QMutexLocker l(&mutex); return vecWidths.at(i); }
};

bool waitWidths(WidthCollector& c, size_t n, int nMaxMs) {
    for (int i = 0; i < nMaxMs / 10; ++i) { if (c.count() >= n) return true; QThread::msleep(10); }
    return c.count() >= n;
}

const QString kFileSourceImage = QStringLiteral("${HALCONEXAMPLES}/images/brake_disk/brake_disk_bike_01.png");

}

TEST_CASE("SolutionAssembler: 文件来源工位不开相机，节拍由内部节拍器给，显示帧是盘上那张图") {
    REQUIRE(HalconEngine::init(nullptr));
    // 20260909 ZJH 先把例图的真实宽度读出来当期望值：与下面 camTemplate 的 64 宽明显不同，才能证明记录里的
    // 显示帧是盘上那张图而不是任何一种相机/合成帧
    HalconCpp::HImage ref;
    ref.ReadImage(expandEnv(kFileSourceImage).toStdString().c_str());
    const int nRefW = static_cast<int>(ref.Width().L());
    REQUIRE(nRefW > 64);

    SimCameraConfig camTemplate;
    camTemplate.nWidth = 64;
    camTemplate.nHeight = 48;
    camTemplate.dFps = 50.0;

    WidthCollector col;
    SolutionAssembler assembler(templateRegistry());
    Solution solution = Solution::makeEmpty(QStringLiteral("文件来源方案"));
    // 20260909 ZJH cameras 段里**确实**有 Sim1，工位的 cameras 也列着它——旧规矩会照开一台模拟相机，新规矩不开
    QJsonObject camJson;
    camJson.insert(QStringLiteral("brand"), QStringLiteral("Sim"));
    solution.cameras.insert(QStringLiteral("Sim1"), camJson);
    solution.stations.push_back(makeFileSourceStation(QStringLiteral("工位1"), QStringLiteral("Sim1"),
                                                       TriggerMode::Continuous, kFileSourceImage, 20.0));
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    CHECK(assembler.camera(QStringLiteral("Sim1")) == nullptr);   // 核心断言：这台相机压根没被建出来
    CHECK(assembler.stationNames() == QStringList{QStringLiteral("工位1")});

    assembler.setPublisher(col.publisher());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    // 20 fps 下 1.5 秒本该出 30 条，只要 3 条是给慢机器留的余量
    REQUIRE(waitWidths(col, 3, 1500));
    CHECK(col.at(0) == nRefW);   // 显示帧是盘上那张图（displayFrameFor 生效），不是空的节拍帧

    // 20260909 ZJH 统计里要看得见节拍器的出帧数——没有相机的工位，"到底在不在动"只能靠这一栏回答
    const RuntimeStats stats = assembler.collectStats();
    CHECK(stats.cameras.isEmpty());                 // 一台相机都没建，相机统计自然是空的
    REQUIRE(stats.clocks.size() == 1);
    CHECK(stats.clocks[0].first == QStringLiteral("工位1"));
    CHECK(stats.clocks[0].second >= 3);

    assembler.stopAll();
    CHECK_FALSE(assembler.started());
    const size_t nAfterStop = col.count();
    QThread::msleep(200);
    CHECK(col.count() == nAfterStop);   // 停干净了：节拍器不再出帧，工位也不再发记录
}

// 20260909 ZJH 修复轮 1（I1）：文件来源 + 坏路径（图片不存在）。图像源算子报 Failed、结果表里没有 image 键，
// displayFrameFor 拿不到任何可显示的图——此时**绝不能**把 FrameClock 那张只有元数据、hoImage 从未初始化的
// 节拍帧交出去：HalconView 会每帧抛两次 HALCON 异常（读图幅一次、DispObj 一次），后一次抛在 try 块中间，
// 紧跟其后的 FlushBuffer() 整段被跳过，屏幕冻在**上一张好图**上——操作员看着一张过期画面以为还在实时刷新，
// 比黑屏危险得多。修法是交空指针（"这一轮没有图可显示"），本用例钉住它：记录照发、pFrame 为空、进程不崩
TEST_CASE("SolutionAssembler: 文件来源 + 坏路径，记录照发但显示帧为空（不交未初始化的 HImage）") {
    REQUIRE(HalconEngine::init(nullptr));
    SimCameraConfig camTemplate;
    camTemplate.nWidth = 64;
    camTemplate.nHeight = 48;

    WidthCollector col;
    SolutionAssembler assembler(templateRegistry());
    Solution solution = Solution::makeEmpty(QStringLiteral("文件来源坏路径方案"));
    solution.stations.push_back(makeFileSourceStation(
        QStringLiteral("工位1"), QStringLiteral("Sim1"), TriggerMode::Continuous,
        QStringLiteral("${HALCONEXAMPLES}/images/brake_disk/no_such_file_u1e.png"), 20.0));
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    CHECK(assembler.camera(QStringLiteral("Sim1")) == nullptr);
    assembler.setPublisher(col.publisher());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());

    // 读图失败不该让工位停摆：节拍照给、流程照跑、记录照发（每轮都是一条 NG 记录，现场才看得见"在报错"）
    REQUIRE(waitWidths(col, 3, 1500));
    for (size_t i = 0; i < 3; ++i) CHECK(col.at(i) == 0);   // 0 = pFrame 为空；-1 就说明未初始化的 HImage 又漏出去了
    const RuntimeStats stats = assembler.collectStats();
    REQUIRE(stats.clocks.size() == 1);
    CHECK(stats.clocks[0].second >= 3);                      // 节拍器本身照常在出帧，坏的只是那张图

    assembler.stopAll();
    CHECK_FALSE(assembler.started());
    const size_t nAfterStop = col.count();
    QThread::msleep(200);
    CHECK(col.count() == nAfterStop);                        // 停干净
}

TEST_CASE("SolutionAssembler: 文件来源 + 软触发，softTrigger() 恰好出一条记录") {
    REQUIRE(HalconEngine::init(nullptr));
    SimCameraConfig camTemplate;
    camTemplate.nWidth = 64;
    camTemplate.nHeight = 48;

    WidthCollector col;
    SolutionAssembler assembler(templateRegistry());
    Solution solution = Solution::makeEmpty(QStringLiteral("文件来源软触发方案"));
    solution.stations.push_back(makeFileSourceStation(QStringLiteral("工位1"), QStringLiteral("Sim1"),
                                                       TriggerMode::Software, kFileSourceImage, 20.0));
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    CHECK(assembler.camera(QStringLiteral("Sim1")) == nullptr);
    assembler.setPublisher(col.publisher());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());

    QThread::msleep(300);
    CHECK(col.count() == 0);   // 软触发：没人按，节拍器一帧都不出（连续那条线不能顺手也开着）

    StationRunner* pRunner = assembler.runner(QStringLiteral("工位1"));
    REQUIRE(pRunner != nullptr);
    REQUIRE(pRunner->softTrigger());
    REQUIRE(waitWidths(col, 1, 1500));
    QThread::msleep(300);                          // 再等一会儿，确认不会自己多出第二条
    CHECK(col.count() == 1);
    const RuntimeStats stats = assembler.collectStats();
    REQUIRE(stats.clocks.size() == 1);
    CHECK(stats.clocks[0].second == 1);
    assembler.stopAll();
}

TEST_CASE("SolutionAssembler: 文件来源 + 硬触发，build 装配期直接拒绝并说人话") {
    REQUIRE(HalconEngine::init(nullptr));
    SimCameraConfig camTemplate;
    SolutionAssembler assembler(templateRegistry());
    Solution solution = Solution::makeEmpty(QStringLiteral("文件来源硬触发方案"));
    solution.stations.push_back(makeFileSourceStation(QStringLiteral("工位1"), QStringLiteral("Sim1"),
                                                       TriggerMode::Hardware, kFileSourceImage, 20.0));
    QString strErr;
    // 20260909 ZJH 硬触发是"相机上那根线来了信号才出帧"，而文件来源根本没有相机——不拒绝的话工位会安静地
    // 一轮都不跑，现场只能看到"计数永远是 0"，排查方向还会被引到相机接线上去
    CHECK_FALSE(assembler.build(solution, camTemplate, &strErr));
    CHECK(strErr.contains(QStringLiteral("工位1")));
    CHECK(strErr.contains(QStringLiteral("不支持硬触发")));
    CHECK_FALSE(solution.bindingProblem().isEmpty());   // 20260929 ZJH M9 C4：设备窗口的预检与装配期拒绝同一口径
    CHECK(assembler.stationNames().isEmpty());   // Ruling 13 的守卫照常把容器清回空
}

// 20260929 ZJH ③ 复查顺带核实（先红后绿）：HC9 给 buildFrame 加件号参数时，非从机（没装件号盖章）传的是 0，buildFrame 拿参数
// 无条件覆盖——模拟相机按文件夹回放的件号（1 起、一张图一件）就被清成 0，记录里件号全是 0。非从机改传 RawFrame 自带的件号；
// 从机照旧只认发号器（没对齐时 0 = 未知，与 HC9 之前一样）
TEST_CASE("SolutionAssembler ③ 核实: 非从机的文件夹回放相机，记录带回放件号") {
    REQUIRE(HalconEngine::init(nullptr));
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    for (int i = 0; i < 3; ++i) {   // 三张 64x48 的灰图
        HalconCpp::HImage img;
        img.GenImageConst("byte", 64, 48);
        img.WriteImage("png", 0, QDir(tmp.path()).filePath(QStringLiteral("%1.png").arg(i)).toStdString().c_str());
    }
    SimCameraConfig camTemplate;
    camTemplate.dFps = 50.0;
    camTemplate.nPoolBlocks = kDefaultFrameQueueCapacity * 2 + 4;
    camTemplate.strFolder = tmp.path();
    camTemplate.bLoop = false;   // 放完三张就停
    Collector col;
    SolutionAssembler assembler(templateRegistry());
    Solution solution = Solution::makeDefault();   // 工位1 / 相机 Sim1 / Continuous；非从机：不装件号盖章
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    assembler.setPublisher(col.publisher());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    REQUIRE(waitCount(col, 3, 5000));
    assembler.stopAll();
    quint64 nMax = 0;   // 收到的最大件号
    for (size_t i = 0; i < col.count(); ++i) {
        CHECK(col.at(i).nPartNo >= 1);   // 缺陷时全是 0
        nMax = std::max(nMax, col.at(i).nPartNo);
    }
    CHECK(nMax == 3);
}

TEST_CASE("SolutionAssembler: 相机来源工位行为不变（照建相机、照起流、没有节拍器）") {
    REQUIRE(HalconEngine::init(nullptr));
    SimCameraConfig camTemplate;
    camTemplate.nWidth = 64;
    camTemplate.nHeight = 48;
    camTemplate.dFps = 50.0;
    camTemplate.nPoolBlocks = kDefaultFrameQueueCapacity * 2 + 4;

    Collector col;
    SolutionAssembler assembler(templateRegistry());
    Solution solution = Solution::makeDefault();   // 工位1 / 相机 Sim1 / Continuous / 一个模板节点（没有图像源节点）
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    CHECK(assembler.camera(QStringLiteral("Sim1")) != nullptr);   // 相机来源：一如既往地建
    assembler.setPublisher(col.publisher());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    REQUIRE(waitCount(col, 2, 3000));
    CHECK(assembler.collectStats().clocks.isEmpty());   // 相机来源的工位不该有节拍器
    assembler.stopAll();
}

namespace {
// 20260927 ZJH ① 结果落库：假落盘出口——记下装配器对它的每一次调用；onRecord 可以配成抛异常（抛 int，不是 std::exception）
struct FakePersist : quartz::app::IRunPersist {
    QMutex            m;
    QStringList       lstCalls;
    int               nReserve = 3;
    std::atomic<int>  nRecords{0};
    std::atomic<bool> bThrow{false};
    void beginAssembly(const QString& strRecipe) override { QMutexLocker l(&m); lstCalls << QStringLiteral("begin:") + strRecipe; }
    void noteStation(const QString& strStation, bool bFile, const QStringList& lstCams) override {
        QMutexLocker l(&m);
        lstCalls << QStringLiteral("station:%1:file=%2:%3").arg(strStation).arg(bFile ? 1 : 0).arg(lstCams.join(QLatin1Char(',')));
    }
    void noteCamera(const QString& strCam, bool bSim) override {
        QMutexLocker l(&m);
        lstCalls << QStringLiteral("camera:%1:sim=%2").arg(strCam).arg(bSim ? 1 : 0);
    }
    int inFlightReserve() const override { return nReserve; }
    void onRecord(const RunRecord&) override {
        ++nRecords;
        if (bThrow.load()) throw 42;
    }
};
}

// 20260927 ZJH ① 结果落库（设计修订 v2 R6–R10）：装配器与落盘出口的接缝。判据——
//   ① build 开头先叫 beginAssembly（出口借此等写图队列清空），再逐个告诉工位与相机（来源判定靠它们）；
//   ② 每台相机的池块多出恰好 K 块（出口按相机限在途）；
//   ③ 每条记录**先**交出口、再交原回调；出口抛异常（哪怕不是 std::exception）也不吞后面的界面回调
TEST_CASE("SolutionAssembler: 注入落盘出口——装配时告知工位与相机、池块加在途 K、记录先交出口且出口抛异常不吞界面回调") {
    REQUIRE(HalconEngine::init(nullptr));
    SimCameraConfig camTemplate;
    camTemplate.nWidth = 64;
    camTemplate.nHeight = 48;
    camTemplate.dFps = 50.0;
    int nPoolWithout = 0;
    {
        SolutionAssembler plain(templateRegistry());
        Solution solution = Solution::makeDefault();
        QString strErr;
        REQUIRE_MESSAGE(plain.build(solution, camTemplate, &strErr), strErr.toStdString());
        REQUIRE(plain.camera(QStringLiteral("Sim1")));
        nPoolWithout = plain.camera(QStringLiteral("Sim1"))->pool()->stats().nTotal;
    }
    FakePersist persist;
    Collector col;
    std::atomic<int> nUiSeen{0}, nOrderFail{0};
    SolutionAssembler assembler(templateRegistry());
    Solution solution = Solution::makeDefault();   // 工位1 / 相机 Sim1
    assembler.setPersist(&persist);
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    {
        QMutexLocker l(&persist.m);
        INFO(persist.lstCalls.join(QStringLiteral(" | ")).toStdString());
        REQUIRE(persist.lstCalls.size() == 3);
        CHECK(persist.lstCalls[0] == QStringLiteral("begin:") + solution.strName);   // 最先叫：等写图队列清空
        CHECK(persist.lstCalls[1] == QStringLiteral("station:工位1:file=0:Sim1"));
        CHECK(persist.lstCalls[2] == QStringLiteral("camera:Sim1:sim=1"));            // 模拟相机：图进 images_replay
    }
    CHECK(assembler.camera(QStringLiteral("Sim1"))->pool()->stats().nTotal == nPoolWithout + 3);   // 恰好多 K 块
    const RecordPublisher fnUi = col.publisher();
    assembler.setPublisher([&, fnUi](const RunRecord& rec) {
        // 20260927 ZJH 界面回调被调到时，出口必须已经收过这一条
        if (persist.nRecords.load() < ++nUiSeen) ++nOrderFail;
        fnUi(rec);
    });
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    REQUIRE(waitCount(col, 3, 3000));
    persist.bThrow = true;   // 20260927 ZJH 出口开始抛异常：界面回调照样一条不少
    const size_t nAt = col.count();
    REQUIRE(waitCount(col, nAt + 3, 3000));
    assembler.stopAll();
    CHECK(nOrderFail.load() == 0);
    CHECK(persist.nRecords.load() >= static_cast<int>(nAt + 3));
}

// ======================= 20260929 ZJH M9 C4：装配层在线改参与预览（先红后绿） =======================
namespace {
// 20260929 ZJH 一台假相机 Cam1（Gain 方案值 1）喂一个连续工位
Solution fakeCamSolution() {
    Solution solution = Solution::makeEmpty(QStringLiteral("M9 C4"));
    QJsonObject camJson;
    camJson.insert(QStringLiteral("brand"), QStringLiteral("Fake"));
    camJson.insert(QStringLiteral("poolBlocks"), 4);
    QJsonObject feats;
    feats.insert(QStringLiteral("Gain"), QStringLiteral("1"));
    camJson.insert(QStringLiteral("features"), feats);
    solution.cameras.insert(QStringLiteral("Cam1"), camJson);
    solution.stations.push_back(makeStation(QStringLiteral("工位1"), QStringLiteral("Cam1"), TriggerMode::Continuous));
    return solution;
}
CameraPluginHost& camHostC4() {
    static CameraPluginHost s_host;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras")); s_bLoaded = true; }
    return s_host;
}
size_t countOf(Collector& col) { QMutexLocker lock(&col.mutex); return col.vec.size(); }
bool waitAtLeast(const std::atomic<int>& n, int nWant, int nMs) {
    QElapsedTimer t; t.start();
    while (t.elapsed() < nMs) { if (n.load() >= nWant) return true; QThread::msleep(10); }
    return n.load() >= nWant;
}
}

TEST_CASE("M9 C4 装配层在线改参：即时参数直写并记进运行副本（断线重连不回退）；结构参数、触发键、没有的相机都拒绝并说明") {
    REQUIRE(HalconEngine::init(nullptr));
    REQUIRE(camHostC4().brands().contains(QStringLiteral("Fake")));
    SolutionAssembler assembler(templateRegistry(), &camHostC4());
    Solution solution = fakeCamSolution();
    SimCameraConfig camTemplate;
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.setCameraFeature(QStringLiteral("Cam1"), QStringLiteral("Gain"), QStringLiteral("7"), &strErr), strErr.toStdString());
    QVariant v;
    REQUIRE_MESSAGE(assembler.cameraFeature(QStringLiteral("Cam1"), QStringLiteral("Gain"), &v, &strErr), strErr.toStdString());
    CHECK(v.toDouble() == doctest::Approx(7.0));
    REQUIRE_MESSAGE(assembler.restartCamera(QStringLiteral("Cam1"), &strErr), strErr.toStdString());   // 断线重连：close → open 照副本重放
    REQUIRE(assembler.cameraFeature(QStringLiteral("Cam1"), QStringLiteral("Gain"), &v, &strErr));
    CHECK(v.toDouble() == doctest::Approx(7.0));                                                         // 不回退成方案里的 1
    FeatureInfo fi;
    REQUIRE_MESSAGE(assembler.cameraFeatureInfo(QStringLiteral("Cam1"), QStringLiteral("ExposureTime"), &fi, &strErr), strErr.toStdString());
    CHECK(fi.strType == QStringLiteral("float"));
    strErr.clear();
    CHECK_FALSE(assembler.setCameraFeature(QStringLiteral("Cam1"), QStringLiteral("Width"), QStringLiteral("128"), &strErr));
    CHECK(strErr.contains(QStringLiteral("结构参数")));
    strErr.clear();
    CHECK_FALSE(assembler.setCameraFeature(QStringLiteral("Cam1"), QStringLiteral("TriggerMode"), QStringLiteral("On"), &strErr));
    CHECK(strErr.contains(QStringLiteral("触发")));
    strErr.clear();
    CHECK_FALSE(assembler.setCameraFeature(QStringLiteral("NoCam"), QStringLiteral("Gain"), QStringLiteral("1"), &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK(SolutionAssembler::isStructuralFeature(QStringLiteral("PixelFormat")));
    CHECK_FALSE(SolutionAssembler::isStructuralFeature(QStringLiteral("ExposureTime")));
    CHECK(SolutionAssembler::isTriggerFeature(QStringLiteral("TriggerSource")));
    assembler.stopAll();
}

TEST_CASE("M9 C4 装配层预览：预览时检测停、断线重连仍接预览；退预览时产线在跑才接回检测，停着就留停着") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(templateRegistry(), &camHostC4());
    Solution solution = fakeCamSolution();
    SimCameraConfig camTemplate;
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    Collector col;
    assembler.setPublisher(col.publisher());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    REQUIRE(waitCount(col, 2, 3000));                                           // 检测在出记录
    std::atomic<int> nPreview{0};
    const SolutionAssembler::PreviewFrameFn fn = [&nPreview](const quartz::abi::FramePtr& p) { if (p) ++nPreview; };
    REQUIRE_MESSAGE(assembler.beginPreview(QStringLiteral("Cam1"), fn, &strErr), strErr.toStdString());
    CHECK(assembler.isPreviewing(QStringLiteral("Cam1")));
    REQUIRE(waitAtLeast(nPreview, 3, 3000));                                    // 预览在出帧
    QThread::msleep(150);                                                       // 让在途的检测记录走完
    const size_t nRecPaused = countOf(col);
    QThread::msleep(300);
    CHECK(countOf(col) <= nRecPaused + 1);                                      // 检测停了（容一条在途）
    REQUIRE_MESSAGE(assembler.restartCamera(QStringLiteral("Cam1"), &strErr), strErr.toStdString());   // 断线重连
    const int nAfterRestart = nPreview.load();
    CHECK(waitAtLeast(nPreview, nAfterRestart + 3, 3000));                      // 重连后仍接预览
    CHECK(countOf(col) <= nRecPaused + 1);                                      // 没被换回检测
    REQUIRE_MESSAGE(assembler.endPreview(QStringLiteral("Cam1"), &strErr), strErr.toStdString());
    CHECK_FALSE(assembler.isPreviewing(QStringLiteral("Cam1")));
    CHECK(waitCount(col, nRecPaused + 3, 3000));                                // 产线在跑：接回检测
    assembler.stopAll();
    // 产线停着时进出预览：退出后相机留停着，既不预览也不检测
    REQUIRE_MESSAGE(assembler.beginPreview(QStringLiteral("Cam1"), fn, &strErr), strErr.toStdString());
    const int nBefore = nPreview.load();
    REQUIRE(waitAtLeast(nPreview, nBefore + 3, 3000));
    REQUIRE_MESSAGE(assembler.endPreview(QStringLiteral("Cam1"), &strErr), strErr.toStdString());
    QThread::msleep(100);
    const int nStopped = nPreview.load();
    const size_t nRecStopped = countOf(col);
    QThread::msleep(300);
    CHECK(nPreview.load() <= nStopped + 1);
    CHECK(countOf(col) == nRecStopped);
    auto* pPc = dynamic_cast<PluginCamera*>(assembler.camera(QStringLiteral("Cam1")));
    REQUIRE(pPc != nullptr);
    const quint64 nCamFrames = pPc->stats().nFrames;
    QThread::msleep(300);
    CHECK(pPc->stats().nFrames <= nCamFrames + 1);                              // 相机本身也没被拉起来取流（工位停着不出记录，光看记录照不出来）
    // 预览中途开产线：预览照旧、检测不接；退预览时产线在跑才接回检测。预览中停机：预览随之结束
    REQUIRE_MESSAGE(assembler.beginPreview(QStringLiteral("Cam1"), fn, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    const int nAtStart = nPreview.load();
    CHECK(waitAtLeast(nPreview, nAtStart + 3, 3000));
    QThread::msleep(150);
    const size_t nRecLine = countOf(col);
    QThread::msleep(300);
    CHECK(countOf(col) <= nRecLine + 1);
    REQUIRE_MESSAGE(assembler.endPreview(QStringLiteral("Cam1"), &strErr), strErr.toStdString());
    CHECK(waitCount(col, nRecLine + 3, 3000));
    REQUIRE_MESSAGE(assembler.beginPreview(QStringLiteral("Cam1"), fn, &strErr), strErr.toStdString());
    assembler.stopAll();
    CHECK_FALSE(assembler.isPreviewing(QStringLiteral("Cam1")));
    CHECK(assembler.endPreview(QStringLiteral("Cam1"), &strErr));               // 已随停机结束：空操作
}

// 20260929 ZJH M9 C4（C4a-2 补）：启动时按工位配置下发边沿与延时；相机写不进延时只告警、照样启动
TEST_CASE("M9 C4 起流按工位配置下发硬触发边沿与触发延时；相机写不进延时时照样启动") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(templateRegistry(), &camHostC4());
    Solution solution = fakeCamSolution();
    StationDef& def = solution.stations[0];
    def.trigger = TriggerMode::Hardware;
    def.strTriggerActivation = QStringLiteral("FallingEdge");
    def.nTriggerDelayUs = 250;
    SimCameraConfig camTemplate;
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    QVariant v;
    REQUIRE(assembler.cameraFeature(QStringLiteral("Cam1"), QStringLiteral("TriggerActivation"), &v, &strErr));
    CHECK(v.toString() == QStringLiteral("FallingEdge"));
    REQUIRE(assembler.cameraFeature(QStringLiteral("Cam1"), QStringLiteral("TriggerDelay"), &v, &strErr));
    CHECK(v.toDouble() == doctest::Approx(250.0));
    assembler.stopAll();
    // 不支持触发延时的机型：写不进只告警，起流照样成功
    SolutionAssembler assembler2(templateRegistry(), &camHostC4());
    Solution solution2 = fakeCamSolution();
    QJsonObject cam = solution2.cameras.value(QStringLiteral("Cam1")).toObject();
    QJsonObject feats = cam.value(QStringLiteral("features")).toObject();
    feats.insert(QStringLiteral("RejectTriggerDelay"), QStringLiteral("1"));
    cam.insert(QStringLiteral("features"), feats);
    solution2.cameras.insert(QStringLiteral("Cam1"), cam);
    solution2.stations[0].trigger = TriggerMode::Software;
    solution2.stations[0].nTriggerDelayUs = 100;
    REQUIRE_MESSAGE(assembler2.build(solution2, camTemplate, &strErr), strErr.toStdString());
    CHECK_MESSAGE(assembler2.startAll(&strErr), strErr.toStdString());
    assembler2.stopAll();
}

TEST_CASE("M9 C4b 同一台相机不许两处同时预览：第二次进预览拒绝并说明，第一处照常收帧") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(templateRegistry(), &camHostC4());
    Solution solution = fakeCamSolution();
    SimCameraConfig camTemplate;
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    std::atomic<int> nFirst{0}, nSecond{0};
    REQUIRE_MESSAGE(assembler.beginPreview(QStringLiteral("Cam1"), [&nFirst](const quartz::abi::FramePtr& p) { if (p) ++nFirst; }, &strErr), strErr.toStdString());
    strErr.clear();
    CHECK_FALSE(assembler.beginPreview(QStringLiteral("Cam1"), [&nSecond](const quartz::abi::FramePtr& p) { if (p) ++nSecond; }, &strErr));
    CHECK(strErr.contains(QStringLiteral("已在预览")));
    const int nAt = nFirst.load();
    CHECK(waitAtLeast(nFirst, nAt + 3, 3000));   // 第一处没被顶掉
    CHECK(nSecond.load() == 0);
    REQUIRE(assembler.endPreview(QStringLiteral("Cam1"), &strErr));
    assembler.stopAll();
}

TEST_CASE("M9 C5 装配层按品牌建通用 GenICam 相机（文件接口，不要插件宿主）：工位跑出记录、统计有帧数与型号、落盘算回放、重启照常") {
    REQUIRE(HalconEngine::init(nullptr));
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strImg = tmp.filePath(QStringLiteral("a.png"));
    {
        HalconCpp::HImage img;
        img.GenImageConst("byte", 64, 48);
        img.WriteImage("png", 0, strImg.toUtf8().constData());
    }
    Solution solution = Solution::makeEmpty(QStringLiteral("M9 C5"));
    QJsonObject camJson;
    camJson.insert(QStringLiteral("brand"), QStringLiteral("GenICam"));
    camJson.insert(QStringLiteral("interface"), QStringLiteral("File"));
    camJson.insert(QStringLiteral("cameraType"), strImg);
    camJson.insert(QStringLiteral("fps"), 50);
    solution.cameras.insert(QStringLiteral("G1"), camJson);
    solution.stations.push_back(makeStation(QStringLiteral("工位1"), QStringLiteral("G1"), TriggerMode::Continuous));
    FakePersist persist;   // 回调写入目标声明在装配器之前：装配器先死，回调不会写进已析构的对象
    Collector col;
    SolutionAssembler assembler(templateRegistry());   // 不给插件宿主：GenICam 是内置相机，不找插件
    assembler.setPersist(&persist);
    SimCameraConfig camTemplate;
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    {
        QMutexLocker l(&persist.m);
        CHECK(persist.lstCalls.contains(QStringLiteral("camera:G1:sim=1")));   // 文件接口读的是盘上的图：落盘算回放
    }
    assembler.setPublisher(col.publisher());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 5000 && countOf(col) < 3) QThread::msleep(10);
    CHECK(countOf(col) >= 3);
    const RuntimeStats st = assembler.collectStats();
    const auto it = std::find_if(st.cameras.begin(), st.cameras.end(), [](const CameraStats& cs) { return cs.strName == QStringLiteral("G1"); });
    REQUIRE(it != st.cameras.end());
    CHECK(it->nFrames >= 3u);
    CHECK(it->strBrand == QStringLiteral("GenICam"));
    CHECK(it->strModel == QStringLiteral("File"));
    const size_t nBefore = countOf(col);
    REQUIRE_MESSAGE(assembler.restartCamera(QStringLiteral("G1"), &strErr), strErr.toStdString());   // 监视器重连走的就是它：close → open → 起流
    t.restart();
    while (t.elapsed() < 5000 && countOf(col) < nBefore + 3) QThread::msleep(10);
    CHECK(countOf(col) >= nBefore + 3);
    assembler.stopAll();
}

// 20261015 ZJH Q13c-T2（设计 R7）：组合根同款接法——bindSolution 之后改开放标记，运行器的抄值清单热换、下一轮记录里带值（不重装工位）
TEST_CASE("Q13c-T2 SolutionAssembler: changing expose marks after bindSolution swaps the runner's list and the next records carry the values") {
    REQUIRE(HalconEngine::init(nullptr));
    SimCameraConfig camTemplate;
    camTemplate.nWidth = 64;
    camTemplate.nHeight = 48;
    camTemplate.dFps = 50.0;
    camTemplate.nPoolBlocks = kDefaultFrameQueueCapacity * 2 + 4;
    Collector col;                                  // 20261015 ZJH 声明顺序同上一条用例：col 先于装配器，方案后于装配器
    SolutionAssembler assembler(templateRegistry());
    Solution solution = Solution::makeDefault();    // 20261015 ZJH 工位1 / Sim1 / Continuous / 模板
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    assembler.bindSolution(solution);
    assembler.setPublisher(col.publisher());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    REQUIRE(waitCount(col, 2, 3000));
    CHECK(col.at(0).vecExposed.isEmpty());          // 20261015 ZJH 还没开放：记录里没有
    ExposeItem itWidth;                             // 20261015 ZJH 开放模板算子的 width
    itWidth.eKind = ExposeKind::Result;
    itWidth.strRef = QStringLiteral("width");
    itWidth.strName = QStringLiteral("宽度");
    itWidth.eType = ExposeType::DInt;
    const size_t nAtChange = col.count();
    StationRunner* pRunnerBefore = assembler.runner(QStringLiteral("工位1"));   // 20261015 ZJH Q13c 评审 B-I5：改之前先取，改完比是不是同一个（热换不重装）
    REQUIRE_MESSAGE(solution.setNodeExposes(QStringLiteral("工位1"), QStringLiteral("模板"), {itWidth}, &templateRegistry(), &strErr), strErr.toStdString());
    StationRunner* pRunner = assembler.runner(QStringLiteral("工位1"));
    REQUIRE(pRunner);
    CHECK(pRunner == pRunnerBefore);
    REQUIRE(pRunner->exposedResults().size() == 1);   // 20261015 ZJH 热换到了运行器（同一个运行器，没重装）
    REQUIRE(waitCount(col, nAtChange + 3, 3000));
    const RunRecord rec = col.at(nAtChange + 1);      // 20261015 ZJH 改后第二条：开跑前清单一定已换
    REQUIRE(rec.vecExposed.size() == 1);
    CHECK(rec.vecExposed[0].strName == QStringLiteral("宽度"));
    CHECK(rec.vecExposed[0].value.toInt() == 64);
    assembler.stopAll();
}

// 20261109 ZJH CPK 统计 P2（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §4「P2 定」）：工具字段只存被选进统计项的——
// 没选时记录里没有；bindSolution 之后加一条工具字段统计项，同一个运行器（不重装）的选中组热换、下一件起记录带这个数；
// 换成另一个字段：下一件起只带新的；在方案副本上改统计项不动运行器
TEST_CASE("CPK2 SolutionAssembler: only selected tool fields are stored per part; changing the selection after bindSolution swaps the runner's snapshot without a rebuild and the next part has it") {
    REQUIRE(HalconEngine::init(nullptr));
    SimCameraConfig camTemplate;
    camTemplate.nWidth = 64;
    camTemplate.nHeight = 48;
    camTemplate.dFps = 50.0;
    camTemplate.nPoolBlocks = kDefaultFrameQueueCapacity * 2 + 4;
    Collector col;                                  // 20261109 ZJH 声明顺序同上一条用例：col 先于装配器，方案后于装配器
    SolutionAssembler assembler(templateRegistry());
    Solution solution = Solution::makeDefault();    // 20261109 ZJH 工位1 / Sim1 / Continuous / 模板（输出 width = 64、elapsedUs）
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    assembler.bindSolution(solution);
    assembler.setPublisher(col.publisher());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    REQUIRE(waitCount(col, 2, 3000));
    CHECK(col.at(0).mapVals.isEmpty());             // 20261109 ZJH 没选：记录里一个都没有（库不膨胀）
    StationRunner* pRunnerBefore = assembler.runner(QStringLiteral("工位1"));
    REQUIRE(pRunnerBefore);
    CHECK(pRunnerBefore->selectedRecordValues().isEmpty());
    CHECK(pRunnerBefore->fixedRecordValues().isEmpty());   // 20261109 ZJH 检测工位没有固定组（对位工位才有）
    // 20261109 ZJH ① 选 模板 · width
    CpkItem itWidth;
    itWidth.strId = QStringLiteral("cW");
    itWidth.eKind = CpkKind::ToolField;
    itWidth.strNode = QStringLiteral("模板");
    itWidth.strKey = QStringLiteral("width");
    size_t nAtChange = col.count();
    REQUIRE_MESSAGE(setCpkItems(solution, QStringLiteral("工位1"), {itWidth}, &strErr), strErr.toStdString());
    StationRunner* pRunner = assembler.runner(QStringLiteral("工位1"));
    CHECK(pRunner == pRunnerBefore);                // 20261109 ZJH 同一个运行器（没重装）
    REQUIRE(pRunner->selectedRecordValues().size() == 1);
    CHECK(pRunner->selectedRecordValues().at(0).strKey == QStringLiteral("模板.width"));
    // 20261109 ZJH 按此刻的工位定义新建的运行器（重装 / 换型时）构造时就带着选中组，不靠谁记得注入
    {
        const StationRunner fresh(*solution.station(QStringLiteral("工位1")), templateRegistry());
        REQUIRE(fresh.selectedRecordValues().size() == 1);
        CHECK(fresh.selectedRecordValues().at(0) == (RecordValueSpec{QStringLiteral("模板.width"), QStringLiteral("模板"), QStringLiteral("width"), false}));
    }
    REQUIRE(waitCount(col, nAtChange + 3, 3000));
    RunRecord rec = col.at(nAtChange + 1);          // 20261109 ZJH 改后第二条：开跑前快照一定已换
    REQUIRE(rec.mapVals.size() == 1);
    CHECK(rec.mapVals.value(QStringLiteral("模板.width")) == 64.0);
    // 20261109 ZJH ② 方案副本上改统计项：副本发的通知装配器不认，运行器不动
    Solution copy = solution;
    CpkItem itElapsed = itWidth;
    itElapsed.strId = QStringLiteral("cE");
    itElapsed.strKey = QStringLiteral("elapsedUs");
    REQUIRE(setCpkItems(copy, QStringLiteral("工位1"), {itElapsed}, &strErr));
    REQUIRE(pRunner->selectedRecordValues().size() == 1);
    CHECK(pRunner->selectedRecordValues().at(0).strKey == QStringLiteral("模板.width"));
    // 20261109 ZJH ③ 换成 elapsedUs：下一件起只带新的
    nAtChange = col.count();
    REQUIRE(setCpkItems(solution, QStringLiteral("工位1"), {itElapsed}, &strErr));
    CHECK(assembler.runner(QStringLiteral("工位1")) == pRunnerBefore);
    REQUIRE(waitCount(col, nAtChange + 3, 3000));
    rec = col.at(nAtChange + 1);
    CHECK(rec.mapVals.contains(QStringLiteral("模板.elapsedUs")));
    CHECK_FALSE(rec.mapVals.contains(QStringLiteral("模板.width")));
    // 20261109 ZJH ④ 删光：下一件起又一个都没有
    nAtChange = col.count();
    REQUIRE(setCpkItems(solution, QStringLiteral("工位1"), {}, &strErr));
    CHECK(pRunner->selectedRecordValues().isEmpty());
    REQUIRE(waitCount(col, nAtChange + 3, 3000));
    CHECK(col.at(nAtChange + 1).mapVals.isEmpty());
    assembler.stopAll();
}

// 20261015 ZJH Q13c 评审 V54：远程工位上原有的开放项（手改文件）只删不加——方案放行、回调到装配器、本机没有它的运行器：不崩、什么都不做
TEST_CASE("Q13c review SolutionAssembler: removing expose marks on a remote station reaches the assembler without a runner and does nothing") {
    REQUIRE(HalconEngine::init(nullptr));
    SimCameraConfig camTemplate;
    camTemplate.nWidth = 64;
    camTemplate.nHeight = 48;
    camTemplate.nPoolBlocks = kDefaultFrameQueueCapacity * 2 + 4;
    SolutionAssembler assembler(templateRegistry());
    Solution solution = Solution::makeDefault();
    StationDef remote = makeStation(QStringLiteral("远程工位"), QStringLiteral("Cam9"), TriggerMode::Continuous);
    remote.strExecutor = QStringLiteral("slave:从机A");
    ExposeItem it;
    it.eKind = ExposeKind::Result;
    it.strRef = QStringLiteral("width");
    it.strName = QStringLiteral("远程宽度");
    it.eType = ExposeType::DInt;
    writeNodeExposes(remote.flow.nodes[0], {it});   // 20261015 ZJH 手改文件留下的
    solution.stations.push_back(remote);
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    assembler.bindSolution(solution);
    CHECK(assembler.runner(QStringLiteral("远程工位")) == nullptr);
    CHECK_MESSAGE(solution.setNodeExposes(QStringLiteral("远程工位"), QStringLiteral("模板"), {}, &templateRegistry(), &strErr), strErr.toStdString());
    CHECK(readNodeExposes(*solution.station(QStringLiteral("远程工位"))->flow.node(QStringLiteral("模板"))).isEmpty());
}

// 20261029 ZJH 审核 A6-3 / A2-18：HALCON 线程预算——工位原来按「逻辑处理器数 ÷ 工位数」分满，常驻试跑线程（各设 2）再加上去总和必超核数，
// 20261029 ZJH 后设的线程 tsp_thread_num 静默落空。现在先扣组合根告诉的非工位预留再分：工位预算之和 + 预留 ≤ 逻辑处理器数（扣完不够 1 的按 1）
TEST_CASE("Audit A6-3 SolutionAssembler: the per-station HALCON budget leaves the reserved non-station threads out, and build uses it") {
    REQUIRE(HalconEngine::init(nullptr));
    const int nCores = std::max(1, QThread::idealThreadCount());   // 20261029 ZJH 逻辑处理器数（与实现同一个来源）
    const int nReserve = 6;                                        // 20261029 ZJH 用例给的预留：三个常驻试跑执行器各 2
    // 20261029 ZJH 这段测：纯函数——扣完预留再分，最小 1；不给预留时与原来一样
    CHECK(SolutionAssembler::halconThreadsPerStation(1, 0) == nCores);                                // 20261029 ZJH 不扣：分满
    CHECK(SolutionAssembler::halconThreadsPerStation(1, nReserve) == std::max(1, nCores - nReserve));   // 20261029 ZJH 一个工位：扣完全给它
    CHECK(SolutionAssembler::halconThreadsPerStation(4, nReserve) == std::max(1, (nCores - nReserve) / 4));   // 20261029 ZJH 四个工位平分
    if (nCores >= nReserve + 4) {   // 20261029 ZJH 核够多时：四个工位的预算之和 + 预留不超核数
        CHECK(4 * SolutionAssembler::halconThreadsPerStation(4, nReserve) + nReserve <= nCores);
    }
    CHECK(SolutionAssembler::halconThreadsPerStation(1, nCores + 10) == 1);   // 20261029 ZJH 扣完不够：至少 1
    // 20261029 ZJH 这段测：build 用组合根设的预留（一个本地工位 → 预算 = 核数 − 预留，至少 1）
    SimCameraConfig camTemplate;   // 20261029 ZJH 模拟相机模板（小图）
    camTemplate.nWidth = 64;
    camTemplate.nHeight = 48;
    SolutionAssembler assembler(templateRegistry());
    assembler.setHalconReservedThreads(nReserve);                  // 20261029 ZJH 组合根告诉的预留
    CHECK(assembler.halconReservedThreads() == nReserve);
    Solution solution = Solution::makeDefault();                   // 20261029 ZJH 工位1 / 相机 Sim1：一个本地工位
    QString strErr;                                                // 20261029 ZJH 装配失败原因
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    CHECK(assembler.lastHalconThreads() == std::max(1, nCores - nReserve));   // 20261029 ZJH 工位线程拿到的是扣完的（原来是全部核数）
    assembler.stopAll();
}

namespace {
// 20261101 ZJH 把日志接到内存里按级别收（同 TestAlignImport 的 AuditCapture 做法；结束时复位日志单例并删目录）
struct AssemblerLogCapture {
    struct MemorySink : quartz::foundation::ILogSink {   // 20261101 ZJH 写线程送来的行连同级别收进列表
        void write(const quartz::foundation::LogEntry& e, const QString& strLine) override {
            QMutexLocker l(&mutex);                      // 20261101 ZJH 与快照互斥
            lines.append({e.level, strLine});            // 20261101 ZJH 记级别与整行
        }
        mutable QMutex mutex;                                                   // 20261101 ZJH 护 lines
        QVector<QPair<quartz::foundation::LogLevel, QString>> lines;            // 20261101 ZJH 收到的行
    };
    AssemblerLogCapture() : strDir(QDir::tempPath() + QStringLiteral("/quartz_asm_hotupdate_log_") + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);                                        // 20261101 ZJH 日志目录（临时，不碰真日志）
        quartz::foundation::Logger::instance().resetForTests();       // 20261101 ZJH 从干净的单例起
        pMem = std::make_shared<MemorySink>();                        // 20261101 ZJH 收集器
        quartz::foundation::Logger::instance().addSink(pMem);         // 20261101 ZJH 接上（启动前）
        quartz::foundation::LoggerConfig c;                           // 20261101 ZJH 配置
        c.strDir = strDir;                                            // 20261101 ZJH 写临时目录
        c.minLevel = quartz::foundation::LogLevel::Debug;             // 20261101 ZJH 调试级也收：看降级之后还留不留一句
        REQUIRE(quartz::foundation::Logger::instance().start(c));     // 20261101 ZJH 启动
    }
    ~AssemblerLogCapture() {
        quartz::foundation::Logger::instance().resetForTests();       // 20261101 ZJH 复位
        QDir(strDir).removeRecursively();                             // 20261101 ZJH 删目录
    }
    // 20261101 ZJH 某级别、提到 strWhat 的行数（先等写线程排空）
    int count(quartz::foundation::LogLevel level, const QString& strWhat) {
        REQUIRE(quartz::foundation::Logger::instance().flush());      // 20261101 ZJH 等写线程排空
        QMutexLocker l(&pMem->mutex);                                 // 20261101 ZJH 与写线程互斥
        int n = 0;                                                    // 20261101 ZJH 计数
        for (const auto& pr : pMem->lines) n += (pr.first == level && pr.second.contains(strWhat)) ? 1 : 0;   // 20261101 ZJH 级别对、文字对才算
        return n;                                                     // 20261101 ZJH 交回
    }
    QString strDir;                       // 20261101 ZJH 日志目录
    std::shared_ptr<MemorySink> pMem;     // 20261101 ZJH 收集器
};
}   // namespace

// 20261101 ZJH 用户 11-01 现场日志：产线停着时每改一次编辑器里新加的节点的参数，就刷一条
// 20261101 ZJH 「[Assembler] 工位1/卡尺/xxx 热更新失败：节点不存在：卡尺」WARN——运行器还是装配那一刻的流程，后加的节点它当然没有，
// 20261101 ZJH 参数已存进方案、下次起线重装就生效，不是故障。改成：没在跑、且运行器里没有这个节点 → 不报 WARN（降成调试级）；真在跑却找不到 → 照旧 WARN
TEST_CASE("20261101 SolutionAssembler: 停线时改编辑器后加节点的参数不报「热更新失败」WARN；在跑时找不到节点照旧 WARN") {
    REQUIRE(HalconEngine::init(nullptr));
    AssemblerLogCapture logs;                                      // 20261101 ZJH 先接日志（析构时复位单例）
    SimCameraConfig camTemplate;                                   // 20261101 ZJH 模拟相机模板（小图）
    camTemplate.nWidth = 64;
    camTemplate.nHeight = 48;
    camTemplate.dFps = 50.0;
    camTemplate.nPoolBlocks = kDefaultFrameQueueCapacity * 2 + 4;
    SolutionAssembler assembler(templateRegistry());               // 20261101 ZJH 装配器先于方案（bindSolution 回调裸捕获它）
    Solution solution = Solution::makeDefault();                   // 20261101 ZJH 工位1 / Sim1 / 一个模板节点
    QString strErr;                                                // 20261101 ZJH 失败原因
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    assembler.bindSolution(solution);                              // 20261101 ZJH 接上热更新链
    FlowNode nodeNew;                                              // 20261101 ZJH 编辑器在装配之后加的节点
    nodeNew.strName = QStringLiteral("卡尺");
    nodeNew.strType = QStringLiteral("Template");
    solution.stations[0].flow.nodes.push_back(nodeNew);            // 20261101 ZJH 进方案，运行器里没有
    const QString kHot = QStringLiteral("热更新失败");              // 20261101 ZJH 日志关键字
    REQUIRE(assembler.runner(QStringLiteral("工位1")));             // 20261101 ZJH 本机有运行器
    REQUIRE_FALSE(assembler.runner(QStringLiteral("工位1"))->isRunning());   // 20261101 ZJH 停着

    // 20261101 ZJH 停线：方案照收，不报 WARN
    REQUIRE_MESSAGE(solution.setParam(QStringLiteral("工位1"), QStringLiteral("卡尺"), QStringLiteral("delayMs"), 30, templateRegistry(), &strErr),
                    strErr.toStdString());
    CHECK(solution.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("卡尺"))->params.value(QStringLiteral("delayMs")).toInt() == 30);   // 20261101 ZJH 存进方案了
    CHECK(logs.count(quartz::foundation::LogLevel::Warn, kHot) == 0);   // 20261101 ZJH 关键判据：不刷 WARN
    // 20261101 ZJH 批量写同理
    REQUIRE_MESSAGE(solution.setParams(QStringLiteral("工位1"), QStringLiteral("卡尺"), QVariantMap{{QStringLiteral("delayMs"), 20}}, templateRegistry(), &strErr),
                    strErr.toStdString());
    CHECK(logs.count(quartz::foundation::LogLevel::Warn, kHot) == 0);   // 20261101 ZJH 批量写也不刷 WARN

    // 20261101 ZJH 在跑：找不到节点是真异常，照旧 WARN
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    REQUIRE(assembler.runner(QStringLiteral("工位1"))->isRunning());   // 20261101 ZJH 在跑
    REQUIRE_MESSAGE(solution.setParam(QStringLiteral("工位1"), QStringLiteral("卡尺"), QStringLiteral("delayMs"), 40, templateRegistry(), &strErr),
                    strErr.toStdString());
    CHECK(logs.count(quartz::foundation::LogLevel::Warn, kHot) == 1);   // 20261101 ZJH 照旧报
    assembler.stopAll();                                           // 20261101 ZJH 停线
}

// 20261111 ZJH 多图像源（文件夹）工位：每一路各占显示帧的一份——主帧 = 流程顺序第一路的图，其余路挂在 vecPeers，图幅各自对应那一路。
// 节点名故意取成「名字排序」与「流程顺序」相反（Zsrc 在前、Asrc 在后），钉住「第一路按流程顺序认」而不是按运行器 std::map 的名字序
namespace {
// 20261111 ZJH 一条记录里显示帧的概况：主帧标签 / 宽、同组帧各自的标签 / 宽
struct RouteShot {
    QString                   strMainTag;     // 20261111 ZJH 主帧标签
    int                       nMainW = 0;     // 20261111 ZJH 主帧图宽（0 = 没有帧）
    QVector<QPair<QString, int>> vecPeers;    // 20261111 ZJH 同组帧：标签 + 图宽
};
// 20261111 ZJH 就地把显示帧概况记下（不囤帧，不占池块）
struct RouteCollector {
    QMutex            mutex;
    QVector<RouteShot> vecShots;
    RecordPublisher publisher() {
        return [this](const RunRecord& r) {
            RouteShot shot;   // 20261111 ZJH 这一条的概况
            if (r.pFrame) {   // 20261111 ZJH 有显示帧：读主帧与各路同组帧
                shot.strMainTag = r.pFrame->strCamera;   // 20261111 ZJH 主帧标签
                try { shot.nMainW = static_cast<int>(r.pFrame->hoImage.Width().L()); } catch (HalconCpp::HException&) { shot.nMainW = -1; }
                for (const FramePtr& pPeer : r.pFrame->vecPeers) {   // 20261111 ZJH 逐路同组帧
                    int nW = 0;   // 20261111 ZJH 这一路的图宽
                    try { if (pPeer) nW = static_cast<int>(pPeer->hoImage.Width().L()); } catch (HalconCpp::HException&) { nW = -1; }
                    shot.vecPeers.push_back({pPeer ? pPeer->strCamera : QString(), nW});
                }
            }
            QMutexLocker l(&mutex);
            vecShots.push_back(shot);
        };
    }
    int count() { QMutexLocker l(&mutex); return static_cast<int>(vecShots.size()); }
    RouteShot at(int i) { QMutexLocker l(&mutex); return vecShots.at(i); }
};

// 20261111 ZJH 在临时目录里现造一个只有一张 nW × nH 灰度 png 的文件夹，交回文件夹路径
QString makeRouteFolder(QTemporaryDir& tmp, const QString& strSub, int nW, int nH) {
    const QString strDir = tmp.path() + QLatin1Char('/') + strSub;   // 20261111 ZJH 子目录
    QDir().mkpath(strDir);                                           // 20261111 ZJH 建出来
    HalconCpp::HImage img;                                           // 20261111 ZJH 要写的图
    img.GenImageConst("byte", nW, nH);                               // 20261111 ZJH 常量灰度
    img.WriteImage("png", 0, (strDir + QStringLiteral("/a.png")).toStdString().c_str());   // 20261111 ZJH 落盘
    return strDir;
}
}

TEST_CASE("SolutionAssembler: two folder sources give one display frame per route (main = first route in flow order, others in vecPeers, each with its own width and tag)") {
    REQUIRE(HalconEngine::init(nullptr));
    QTemporaryDir tmp;                  // 20261111 ZJH 临时 root：两个文件夹都建在里面，用完自动删
    REQUIRE(tmp.isValid());
    const QString strDirZ = makeRouteFolder(tmp, QStringLiteral("z"), 64, 48);   // 20261111 ZJH Zsrc 的文件夹：64 × 48
    const QString strDirA = makeRouteFolder(tmp, QStringLiteral("a"), 96, 72);   // 20261111 ZJH Asrc 的文件夹：96 × 72
    auto fnNode = [](const char* szName, const QString& strDir) {   // 20261111 ZJH 一个文件夹图像源节点
        QJsonObject params;
        params.insert(QStringLiteral("source"), QStringLiteral("folder"));
        params.insert(QStringLiteral("imageFile"), strDir);
        params.insert(QStringLiteral("fps"), 20.0);
        QJsonObject node;
        node.insert(QStringLiteral("name"), QString::fromUtf8(szName));
        node.insert(QStringLiteral("type"), QStringLiteral("ImageSource"));
        node.insert(QStringLiteral("params"), params);
        return node;
    };
    QJsonObject flow;
    flow.insert(QStringLiteral("nodes"), QJsonArray{fnNode("Zsrc", strDirZ), fnNode("Asrc", strDirA)});   // 20261111 ZJH 流程顺序：Z 在前
    flow.insert(QStringLiteral("edges"), QJsonArray{});
    QJsonObject o;
    o.insert(QStringLiteral("name"), QStringLiteral("双路"));
    o.insert(QStringLiteral("flow"), flow);
    StationDef def;
    QString strErr;
    REQUIRE_MESSAGE(def.fromJson(o, &strErr), strErr.toStdString());
    REQUIRE(imageSourceRoutesOf(def) == QStringList{QStringLiteral("Zsrc"), QStringLiteral("Asrc")});   // 20261111 ZJH 夹具自检

    SimCameraConfig camTemplate;
    camTemplate.nWidth = 32;
    camTemplate.nHeight = 24;
    RouteCollector col;
    SolutionAssembler assembler(templateRegistry());
    Solution solution = Solution::makeEmpty(QStringLiteral("双路方案"));
    solution.stations.push_back(def);
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    assembler.setPublisher(col.publisher());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    for (int i = 0; i < 150 && col.count() < 3; ++i) QThread::msleep(10);   // 20261111 ZJH 最多等 1.5 秒凑 3 条
    assembler.stopAll();
    REQUIRE(col.count() >= 3);
    for (int i = 0; i < 3; ++i) {   // 20261111 ZJH 前 3 条都一样
        const RouteShot shot = col.at(i);   // 20261111 ZJH 这一条的概况
        CHECK(shot.strMainTag == QStringLiteral("@route/Zsrc"));   // 20261111 ZJH 主帧是流程第一路（不是名字排序的 Asrc）
        CHECK(shot.nMainW == 64);                                   // 20261111 ZJH 主帧图幅 = Zsrc 那个文件夹的图
        REQUIRE(shot.vecPeers.size() == 1);
        CHECK(shot.vecPeers.at(0).first == QStringLiteral("@route/Asrc"));
        CHECK(shot.vecPeers.at(0).second == 96);                    // 20261111 ZJH 同组帧图幅 = Asrc 的图
    }
}

// 20261111 ZJH 混合工位（相机来源 + 启用着的读盘图像源）：主帧仍是相机帧（图幅 = 模拟相机的），读盘路的图挂在同组帧里（带路标签、图幅 = 盘上图的）。
// 老行为是读盘图把主帧像素顶掉——相机格从此看不到实时画面。节点名取「相机源 / 盘源」，两种图幅（相机 64、读盘 96）靠宽认路
TEST_CASE("SolutionAssembler: a mixed station (camera source + folder source) keeps the camera frame as the main frame and hangs the folder image in vecPeers with a route tag") {
    REQUIRE(HalconEngine::init(nullptr));
    QTemporaryDir tmp;                  // 20261111 ZJH 临时 root：文件夹建在里面，用完自动删
    REQUIRE(tmp.isValid());
    const QString strDisk = makeRouteFolder(tmp, QStringLiteral("disk"), 96, 72);   // 20261111 ZJH 读盘文件夹：96 × 72
    QJsonObject paramsCam;
    paramsCam.insert(QStringLiteral("source"), QStringLiteral("camera"));   // 20261111 ZJH 第一路：相机来源（决定工位是相机工位）
    QJsonObject nodeCam;
    nodeCam.insert(QStringLiteral("name"), QStringLiteral("相机源"));
    nodeCam.insert(QStringLiteral("type"), QStringLiteral("ImageSource"));
    nodeCam.insert(QStringLiteral("params"), paramsCam);
    QJsonObject paramsDisk;
    paramsDisk.insert(QStringLiteral("source"), QStringLiteral("folder"));
    paramsDisk.insert(QStringLiteral("imageFile"), strDisk);
    QJsonObject nodeDisk;
    nodeDisk.insert(QStringLiteral("name"), QStringLiteral("盘源"));
    nodeDisk.insert(QStringLiteral("type"), QStringLiteral("ImageSource"));
    nodeDisk.insert(QStringLiteral("params"), paramsDisk);
    QJsonObject flow;
    flow.insert(QStringLiteral("nodes"), QJsonArray{nodeCam, nodeDisk});
    flow.insert(QStringLiteral("edges"), QJsonArray{});
    QJsonObject o;
    o.insert(QStringLiteral("name"), QStringLiteral("混合"));
    o.insert(QStringLiteral("cameras"), QJsonArray{QStringLiteral("Sim1")});
    o.insert(QStringLiteral("flow"), flow);
    StationDef def;
    QString strErr;
    REQUIRE_MESSAGE(def.fromJson(o, &strErr), strErr.toStdString());
    REQUIRE(diskRoutesOfCameraStation(def) == QStringList{QStringLiteral("盘源")});   // 20261111 ZJH 夹具自检：是混合工位
    REQUIRE(frameSourceOf(def).kind == FrameSourceKind::Camera);

    SimCameraConfig camTemplate;
    camTemplate.nWidth = 64;
    camTemplate.nHeight = 48;
    camTemplate.dFps = 50.0;
    camTemplate.nPoolBlocks = kDefaultFrameQueueCapacity * 2 + 4;
    RouteCollector col;
    SolutionAssembler assembler(templateRegistry());
    Solution solution = Solution::makeEmpty(QStringLiteral("混合方案"));
    QJsonObject camJson;
    camJson.insert(QStringLiteral("brand"), QStringLiteral("Sim"));
    solution.cameras.insert(QStringLiteral("Sim1"), camJson);
    solution.stations.push_back(def);
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    assembler.setPublisher(col.publisher());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    for (int i = 0; i < 300 && col.count() < 3; ++i) QThread::msleep(10);   // 20261111 ZJH 最多等 3 秒凑 3 条
    assembler.stopAll();
    REQUIRE(col.count() >= 3);
    for (int i = 0; i < 3; ++i) {   // 20261111 ZJH 前 3 条都一样
        const RouteShot shot = col.at(i);
        CHECK(shot.nMainW == 64);                                   // 20261111 ZJH 主帧像素 = 模拟相机的图幅，不是盘上的
        CHECK(shot.strMainTag == QStringLiteral("Sim1"));           // 20261111 ZJH 主帧标签仍是相机名
        REQUIRE(shot.vecPeers.size() == 1);                         // 20261111 ZJH 同组帧里只有读盘外壳
        CHECK(shot.vecPeers.at(0).first == QStringLiteral("@route/盘源"));
        CHECK(shot.vecPeers.at(0).second == 96);                    // 20261111 ZJH 读盘外壳的图幅 = 盘上图
    }
}

// 20261111 ZJH 混合工位登记给落盘出口的路表：「相机表 + 读盘路帧标签」（后缀序号按它在表里的固定位置给）；纯相机工位不登记（出口用 noteStation 给的相机表）
namespace {
// 20261111 ZJH 只记 noteStationRoutes 的假出口：工位名 → 登记的路表
struct RoutePersist : quartz::app::IRunPersist {
    QMutex                       m;
    QHash<QString, QStringList>  mapRoutes;   // 20261111 ZJH 工位 → 路表
    void beginAssembly(const QString&) override {}
    void noteStation(const QString&, bool, const QStringList&) override {}
    void noteCamera(const QString&, bool) override {}
    int inFlightReserve() const override { return 3; }
    void onRecord(const RunRecord&) override {}
    void noteStationRoutes(const QString& strStation, const QStringList& lstTags) override {
        QMutexLocker l(&m);
        mapRoutes.insert(strStation, lstTags);
    }
};
}

TEST_CASE("SolutionAssembler: a mixed station tells the persist exit camera table + disk route tags as its route table; a pure camera station registers none") {
    REQUIRE(HalconEngine::init(nullptr));
    auto fnMake = [](const char* szJson) {
        StationDef def;
        QString strErr;
        REQUIRE_MESSAGE(def.fromJson(QJsonDocument::fromJson(szJson).object(), &strErr), strErr.toStdString());
        return def;
    };
    SimCameraConfig camTemplate;
    camTemplate.nWidth = 64;
    camTemplate.nHeight = 48;
    camTemplate.dFps = 50.0;
    camTemplate.nPoolBlocks = kDefaultFrameQueueCapacity * 2 + 4;
    RoutePersist persist;   // 20261111 ZJH 声明在装配器之前：装配器先死
    SolutionAssembler assembler(templateRegistry());
    Solution solution = Solution::makeEmpty(QStringLiteral("混合方案"));
    QJsonObject camJson;
    camJson.insert(QStringLiteral("brand"), QStringLiteral("Sim"));
    solution.cameras.insert(QStringLiteral("Sim1"), camJson);
    solution.cameras.insert(QStringLiteral("Sim2"), camJson);
    solution.stations.push_back(fnMake(R"({"name": "混合", "cameras": ["Sim1"], "flow": {"nodes": [
        {"name": "相机源", "type": "ImageSource", "params": {"source": "camera"}},
        {"name": "盘源A", "type": "ImageSource", "params": {"source": "folder", "imageFile": "x"}},
        {"name": "盘源B", "type": "ImageSource", "params": {"source": "file", "imageFile": "y.png"}}], "edges": []}})"));
    solution.stations.push_back(fnMake(R"({"name": "纯相机", "cameras": ["Sim2"], "flow": {"nodes": [
        {"name": "相机源", "type": "ImageSource", "params": {"source": "camera"}}], "edges": []}})"));
    assembler.setPersist(&persist);
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    QMutexLocker l(&persist.m);
    REQUIRE(persist.mapRoutes.contains(QStringLiteral("混合")));
    CHECK(persist.mapRoutes.value(QStringLiteral("混合")) == (QStringList{QStringLiteral("Sim1"), routeFrameTag(QStringLiteral("盘源A")), routeFrameTag(QStringLiteral("盘源B"))}));
    CHECK_FALSE(persist.mapRoutes.contains(QStringLiteral("纯相机")));
}
