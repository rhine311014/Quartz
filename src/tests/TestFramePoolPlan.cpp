// 20260913 ZJH HC4-T1：帧持有者账。五组判据各照住一件事——
//   ① **与 HC1 的账逐字一致**（既有场景取值一个不变，出货方案的池块数不许因为改账而变）；
//   ② **清单完备性**：各项之和恒等于合计，且项数随开关增减——漏登记一项会被这条抓到；
//   ③ 无头部署时界面那几项**消失**（它们根本不存在，凭空算进去是白占内存）；
//   ④ 启用落盘出口后合计增加**恰好 容量+1**——那正是 HC3 开的那个洞的大小；
//      20260927 ZJH ① 结果落库：出口改成按相机限在途 K（令牌含正在写的那一条），订正为「恰好 K」；
//   ⑤ 配不够时 ok() 为假且报告里说得出差多少。
#include "FramePoolPlan.h"
#include <doctest/doctest.h>

using namespace quartz::vision;

namespace {

int sumOf(const FramePoolPlan& plan) {
    int n = 0;
    for (const FrameHolder& h : plan.vecHolders) n += h.nBlocks;
    return n;
}

}

TEST_CASE("帧账 ①: 既有场景与 HC1 的账逐字一致") {
    // 20260913 ZJH HC1 验收记录 §5：default.json（1 台相机、1 个工位、队列容量 4）
    // 最坏持有 = 队列 4 + 正在跑 1 + 桥在途 4 + 节流器 1 + 运行画面 1 + 网格 1 + 编辑器 1 + 设置窗口 1 = 14
    // 20261111 ZJH S5 评审 I1：节点设置窗口撤了，但这 1 块没有空出来——判定步骤页（JudgeStepPage::showRecord 的 m_pLastFrame + 视图）一直攥着一帧，
    // 原来记在窗口名下的那一项改名「判定页的图」，合计仍是 14
    FramePoolInputs in;
    in.nQueueCapacity = 4;
    in.nConsumers = 1;
    in.bGuiHolders = true;
    const FramePoolPlan plan = planFramePool(in, 16);
    INFO(plan.report().toStdString());
    CHECK(plan.nRequired == 14);
    // 20261111 ZJH S5 评审 I1：清单里有「判定页的图」且计 1 块（它是真持帧方，不是窗口的遗留）；已撤的「节点设置窗口」项不再出现
    int nJudgePage = 0;   // 20261111 ZJH 判定页那一项的块数
    for (const FrameHolder& h : plan.vecHolders) {
        if (h.strName.contains(QStringLiteral("判定页"))) nJudgePage += h.nBlocks;   // 20261111 ZJH 累计名字里带「判定页」的项
        CHECK_FALSE(h.strName.contains(QStringLiteral("节点设置窗口")));            // 20261111 ZJH 窗口早没了，账里不许再有它的名字
    }
    CHECK(nJudgePage == 1);   // 20261111 ZJH 恰好 1 块
    CHECK(plan.nProvisioned == 16);
    CHECK(plan.ok());

    // HC1 的三档对照（队列容量 4、派生基数）：N=2 需求 22、N=4 需求 38
    in.nConsumers = 2;
    CHECK(planFramePool(in, 24).nRequired == 22);
    in.nConsumers = 4;
    CHECK(planFramePool(in, 40).nRequired == 38);
}

TEST_CASE("帧账 ②: 清单完备性——各项之和恒等于合计，项数随开关增减") {
    FramePoolInputs in;
    in.nQueueCapacity = 4;
    in.nConsumers = 2;

    const FramePoolPlan base = planFramePool(in, 100);
    CHECK(sumOf(base) == base.nRequired);      // 合计不是另算的，就是各项之和
    CHECK_FALSE(base.vecHolders.isEmpty());
    // 每一项都要有名字——报告是给现场看的，"未命名的 3 块"毫无用处
    for (const FrameHolder& h : base.vecHolders) {
        CHECK_FALSE(h.strName.isEmpty());
        CHECK(h.nBlocks > 0);
    }

    // 20260913 ZJH 开一个开关就必须多出项：这条抓的是「加了持帧方却忘了登记」
    in.bDisplayOutlet = true;
    const FramePoolPlan withDisplay = planFramePool(in, 100);
    CHECK(sumOf(withDisplay) == withDisplay.nRequired);
    CHECK(withDisplay.vecHolders.size() > base.vecHolders.size());
    CHECK(withDisplay.nRequired > base.nRequired);

    in.nPersistInFlight = 8;
    const FramePoolPlan withBoth = planFramePool(in, 100);
    CHECK(sumOf(withBoth) == withBoth.nRequired);
    CHECK(withBoth.vecHolders.size() > withDisplay.vecHolders.size());
}

TEST_CASE("帧账 ③: 无头部署时界面那几项消失") {
    // 20260913 ZJH 无头进程里根本没有节流器/运行画面/网格/编辑器/设置窗口，
    // 把它们算进去等于白占内存——HC1 的四档压测就是这个场景，池峰值只有 1 块
    FramePoolInputs in;
    in.nQueueCapacity = 4;
    in.nConsumers = 1;

    in.bGuiHolders = true;
    const int nWithGui = planFramePool(in, 0).nRequired;
    in.bGuiHolders = false;
    const FramePoolPlan headless = planFramePool(in, 0);
    INFO(headless.report().toStdString());
    CHECK(headless.nRequired < nWithGui);
    // 无头只剩「队列 + 正在跑」：4 + 1 = 5
    CHECK(headless.nRequired == 5);
    CHECK(sumOf(headless) == headless.nRequired);
}

TEST_CASE("帧账 ④: 启用落盘出口后合计增加恰好 在途上限 K") {
    // 20260913 ZJH 这一条钉的正是 HC3 开的那个洞：ImageWriter 队列里每条都持着 FramePtr，
    // 容量 16 在 29 MP 下就是 440 MiB——与一台 29 MP 相机整个池一样大
    FramePoolInputs in;
    in.nQueueCapacity = 4;
    in.nConsumers = 1;
    const int nBefore = planFramePool(in, 0).nRequired;

    in.nPersistInFlight = 16;
    const FramePoolPlan after = planFramePool(in, 0);
    INFO(after.report().toStdString());
    // 20260927 ZJH 原判据「队列 16 + 正在写的那一条」：出口改成按相机限在途，令牌数本身就含正在写的那一条
    CHECK(after.nRequired == nBefore + 16);
    CHECK(after.report().contains(QStringLiteral("落盘出口在途")));

    // 容量 0 = 未启用，一块都不该算
    in.nPersistInFlight = 0;
    CHECK(planFramePool(in, 0).nRequired == nBefore);
}

TEST_CASE("帧账 ⑤: 配不够时 ok() 为假，报告说得出差多少") {
    FramePoolInputs in;
    in.nQueueCapacity = 4;
    in.nConsumers = 1;
    in.nPersistInFlight = 64;             // 故意配一个吃不消的出口

    const FramePoolPlan plan = planFramePool(in, 16);
    INFO(plan.report().toStdString());
    CHECK_FALSE(plan.ok());                   // 硬需求都不够：出口在途 64 就已经超了
    CHECK(plan.nRequiredHard > plan.nProvisioned);
    // 报告要能让现场直接看出缺口，而不是自己去减
    CHECK(plan.report().contains(QString::number(plan.nRequired)));
    CHECK(plan.report().contains(QString::number(plan.nProvisioned)));
    // 逐项都在报告里，现场才知道是谁占的
    for (const FrameHolder& h : plan.vecHolders) CHECK(plan.report().contains(h.strName));
}

TEST_CASE("帧账 ⑥: 硬需求与软预留分开——用户显式配小池不该被一票否决") {
    // 20260913 ZJH 这一条是把闸门接进装配层时暴露出来的：我原先把「界面那几个持帧方」也当成硬需求，
    // 结果两条既有用例（显式 poolBlocks=4）当场被拒——而它们本来跑了好几周。
    // HC1 定的「按三方都开着的最坏情形预留」是**预留**不是需求：无头跑一个界面持帧方都没有，
    // 而用户显式把池配小（现场刻意压内存）是他有权做的决定。所以：
    //   硬需求不够 → 拒绝（采集侧一定饿死）；软预留不够 → 只警告（能跑，开界面才可能丢帧）
    FramePoolInputs in;
    in.nQueueCapacity = 4;
    in.nConsumers = 1;
    in.bGuiHolders = true;

    const FramePoolPlan tight = planFramePool(in, 8);   // 既有用例那种「显式 poolBlocks=4 → 实配 8」
    INFO(tight.report().toStdString());
    CHECK(tight.nRequiredHard == 5);          // 队列 4 + 正在跑 1
    CHECK(tight.ok());                        // 硬需求够 ⇒ 不该被拒
    CHECK_FALSE(tight.okWithGuiReserve());    // 但界面预留不够，要警告
    CHECK(tight.report().contains(QStringLiteral("开界面可能丢帧")));

    // 出口一开，队列本身就成了硬需求——这正是要拦住的那种配置
    in.nPersistInFlight = 16;
    const FramePoolPlan withOutlet = planFramePool(in, 8);
    INFO(withOutlet.report().toStdString());
    CHECK(withOutlet.nRequiredHard == 5 + 16);   // 20260927 ZJH 原为 5 + 16 + 1（队列 + 正在写），在途 K 已含正在写的
    CHECK_FALSE(withOutlet.ok());             // 硬需求不够 ⇒ 装配期必须拒绝
    CHECK(withOutlet.report().contains(QStringLiteral("硬需求就差")));
}

TEST_CASE("M9 C6c 帧账：多帧采集收齐前在手的帧是硬需求，合计与硬需求都加 N−1 之和") {
    FramePoolInputs in;
    in.nQueueCapacity = 4;
    in.nConsumers = 1;
    const FramePoolPlan before = planFramePool(in, 0);
    in.nCaptureHold = 2;   // 一个 3 步采集工位
    const FramePoolPlan after = planFramePool(in, 0);
    INFO(after.report().toStdString());
    CHECK(after.nRequired == before.nRequired + 2);
    CHECK(after.nRequiredHard == before.nRequiredHard + 2);
    CHECK(after.report().contains(QStringLiteral("多帧采集")));
    CHECK(sumOf(after) == after.nRequired);
}
