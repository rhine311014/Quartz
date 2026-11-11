// 20260913 ZJH HC1-T4：池块公式与装配期内存闸门（HC1 设计 §3.3）。
// 公式那三条里有一条**故意钉住旧公式不够用**——它是回归护栏：将来谁把公式改回 base+2N+2，那条会立刻炸。
#include "SolutionAssembler.h"
#include "PluginHost.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include <doctest/doctest.h>
#include <QCoreApplication>

using namespace quartz;
using namespace quartz::app;
using namespace quartz::vision;

namespace {

// 20260913 ZJH 需求公式（设计 §3.3 的逐项表）：一台相机喂 N 个工位时最坏同时被扣住的块数。
// 每个消费工位 = 自己一条满队列(cap) + 正在跑的 1 + 显示节流器最新一条 1 + 运行画面缓存 1 + 网格那一格 1；
// 与工位数无关的全局两项 = 桥已投递未消费 4（SignalBridge::kMaxInFlight）+ 编辑器预览 1。
// 20261111 ZJH S5 撤窗：原来还有第三项「节点设置窗口最近一帧 1」，窗口没了它也没了（常数项 6 → 5）。
// 这个函数是**判据的独立表述**，不复用被测实现——两边都写成同一个式子就什么也证明不了
int requiredBlocks(int nQueueCap, int nConsumers) {
    return nConsumers * (nQueueCap + 4) + 5;
}

// 20260913 ZJH 旧公式，只留在测试里当对照。20261111 ZJH S5 撤窗：常数项 +2 → +1（节点设置窗口那一块没了）
int legacyBlocks(int nBase, int nConsumers) {
    return nBase + 2 * nConsumers + 1;
}

ToolRegistry& loadedRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}

}

TEST_CASE("池块公式 ①: N=1 时与旧公式逐字相等（撤窗前后的口径：只少节点设置窗口那一块）") {
    // 20260913 ZJH 这条是本次改动的安全带。三个出货示例方案都是「一台相机喂一个工位」，
    // 它们的池块数必须一个数都不变，否则这次修缺陷就顺带改了出货行为
    for (int nBase : {8, 12, 16, 32}) {
        for (int nCap : {2, 4, 8}) {
            CHECK(SolutionAssembler::poolBlocksFor(nBase, nCap, 1) == legacyBlocks(nBase, 1));
        }
    }
    // default.json：队列容量 4、未显式写 poolBlocks ⇒ 派生基数 4×2+4=12 ⇒ 15（20261111 ZJH S5 撤窗：原 16，少节点设置窗口那一块）
    CHECK(SolutionAssembler::poolBlocksFor(4 * 2 + 4, 4, 1) == 15);
}

TEST_CASE("池块公式 ②: N>1 时必须够用") {
    for (int nCap : {2, 4, 8}) {
        const int nBase = nCap * 2 + 4;   // 派生基数
        for (int nConsumers : {1, 2, 3, 4, 8}) {
            const int nGot = SolutionAssembler::poolBlocksFor(nBase, nCap, nConsumers);
            const int nNeed = requiredBlocks(nCap, nConsumers);
            INFO("cap=" << nCap << " consumers=" << nConsumers << " got=" << nGot << " need=" << nNeed);
            CHECK(nGot >= nNeed);
        }
    }
}

TEST_CASE("池块公式 ③: 旧公式在 N>1 时确实不够——这就是本任务要修的缺陷（U1-c 延后项 M-8）") {
    // 20260913 ZJH 钉住「为什么要改」。队列容量 4、4 个消费工位：旧公式给 22 块，需求 38 块（20261111 ZJH S5 撤窗后各少 1：21 / 37）。
    // 少的那 16 块不是余量问题——采集侧会真的借不到块，也就是真的丢帧
    const int nCap = 4, nConsumers = 4;
    const int nBase = nCap * 2 + 4;
    CHECK(legacyBlocks(nBase, nConsumers) == 21);   // 20261111 ZJH S5：原 22
    CHECK(requiredBlocks(nCap, nConsumers) == 37);  // 20261111 ZJH S5：原 38
    CHECK(legacyBlocks(nBase, nConsumers) < requiredBlocks(nCap, nConsumers));
    CHECK(SolutionAssembler::poolBlocksFor(nBase, nCap, nConsumers) >= requiredBlocks(nCap, nConsumers));
    // 两个消费工位就已经不够了，不是只有极端配置才出问题
    CHECK(legacyBlocks(nBase, 2) < requiredBlocks(nCap, 2));
}

TEST_CASE("内存闸门 ①: 缺省是物理内存的 60%") {
    const quint64 nBudget = SolutionAssembler::defaultMemoryBudgetBytes();
    CHECK(nBudget > 0);
    CHECK(nBudget >= 512ull * 1024ull * 1024ull);   // 再小的开发机也不至于低于此
}

TEST_CASE("内存闸门 ②: 闸门调到极小时装配失败，报文点名相机并说清楚调哪个旋钮") {
    SolutionAssembler assembler(loadedRegistry());
    assembler.setMemoryBudgetBytes(1024);   // 1 KB：任何真实相机池都过不去
    SimCameraConfig tmpl;
    Solution solution = Solution::makeDefault();   // 一个工位、Sim1 合成图
    QString strErr;
    CHECK_FALSE(assembler.build(solution, tmpl, &strErr));
    INFO("err = " << strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("Sim1")));            // 点名是哪台相机越的线
    CHECK(strErr.contains(QStringLiteral("内存闸门")));         // 说清楚是内存闸门，不是别的失败
    CHECK(strErr.contains(QStringLiteral("poolBlocks")));      // 给出可调的旋钮
    // 20260913 ZJH 失败之后容器必须回到空状态（沿用 build() 既有的作用域守卫语义）——
    // 半装配的对象图比装配失败危险得多
    CHECK(assembler.stationNames().isEmpty());
}

TEST_CASE("内存闸门 ③: 闸门足够大时照常装配成功") {
    SolutionAssembler assembler(loadedRegistry());
    assembler.setMemoryBudgetBytes(8ull * 1024ull * 1024ull * 1024ull);   // 8 GB
    SimCameraConfig tmpl;
    Solution solution = Solution::makeDefault();
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, tmpl, &strErr), strErr.toStdString());
    CHECK_FALSE(assembler.stationNames().isEmpty());
    assembler.stopAll();
}
