// 20260925 ZJH P1 复查 R3：节点设置窗口「取消」/降权回滚的逐节点快照，以及审计记在谁头上
#include <doctest/doctest.h>
#include "Audit.h"
#include "HalconEngine.h"
#include "ParamSnapshots.h"
#include "PluginHost.h"
#include "ScopedAuditActor.h"
#include "Solution.h"
#include <QCoreApplication>
#include <algorithm>

using namespace quartz::vision;
using quartz::ui::ParamSnapshots;

namespace {
// 20260925 ZJH 与 TestSolution 同一套：从插件目录装真算子，setParam 的校验才是真的
ToolRegistry& snapRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { PluginHost host; host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry); s_bLoaded = true; }
    return s_registry;
}
// 20260925 ZJH 缺省方案的「工位1」里再放一个同类型的节点「模板2」——两个同类节点正是缺陷咬人的场面
Solution twinSolution() {
    Solution s = Solution::makeDefault();
    StationDef* pSt = s.station(QStringLiteral("工位1"));
    REQUIRE(pSt);
    const FlowNode* pTpl = pSt->flow.node(QStringLiteral("模板"));
    REQUIRE(pTpl);
    FlowNode twin = *pTpl;
    twin.strName = QStringLiteral("模板2");
    pSt->flow.nodes << twin;
    return s;
}
const FlowNode* nodeOf(const Solution& s, const char* szNode) {
    return s.station(QStringLiteral("工位1"))->flow.node(QString::fromUtf8(szNode));
}
// 20260925 ZJH **实际在跑的值**：方案里的参数可以是稀疏的，没写的键按规格缺省跑，所以按规格补齐后再读
int delayOf(const Solution& s, const char* szNode) {
    const FlowNode* pNode = nodeOf(s, szNode);
    REQUIRE(pNode);
    quartz::abi::ParamSet params = pNode->params;
    REQUIRE(quartz::abi::ParamSet::validate(snapRegistry().paramSpecs(pNode->strType), params, nullptr));
    return params.value(QStringLiteral("delayMs")).toInt();
}
bool setDelay(Solution& s, const char* szNode, int nMs) {
    QString strErr;
    return s.setParam(QStringLiteral("工位1"), QString::fromUtf8(szNode), QStringLiteral("delayMs"), nMs, snapRegistry(), &strErr);
}
// 20260925 ZJH 取一个与 nAvoid 不同、且在 delayMs 合法范围（上限 1000）里的值
int otherThan(int nAvoid, int nWant) { return nWant == nAvoid ? nWant + 1 : nWant; }
}

TEST_CASE("R3 快照: 换过节点再取消，各退各的——不能把 A 的值写进 B") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    Solution s = twinSolution();
    const int nBaseA = delayOf(s, "模板");
    const int nBaseB = otherThan(nBaseA, 300);
    REQUIRE(setDelay(s, "模板2", nBaseB));   // 两个节点的基线不同，写串了才看得出来

    ParamSnapshots snaps;
    REQUIRE(snaps.take(s, QStringLiteral("工位1"), QStringLiteral("模板")));    // open(A)
    REQUIRE(setDelay(s, "模板", otherThan(nBaseA, 100)));                       // 改 A
    REQUIRE(snaps.take(s, QStringLiteral("工位1"), QStringLiteral("模板2")));   // 节点栏换到 B
    REQUIRE(setDelay(s, "模板2", otherThan(nBaseB, 200)));                      // 改 B

    CHECK(snaps.rollback(s, snapRegistry()) == 2);
    CHECK(delayOf(s, "模板") == nBaseA);    // A 自己的改动退掉了（修复前：一个都没退）
    CHECK(delayOf(s, "模板2") == nBaseB);   // B 回到 B 的基线（修复前：被写成 A 的值）
}

TEST_CASE("R3 快照: 开窗时「没写、按缺省在跑」的键，改了之后取消也要退回缺省") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    Solution s = twinSolution();
    REQUIRE_FALSE(nodeOf(s, "模板")->params.contains(QStringLiteral("delayMs")));   // 前提：缺省方案里这个键没写
    const int nDefault = delayOf(s, "模板");
    ParamSnapshots snaps;
    REQUIRE(snaps.take(s, QStringLiteral("工位1"), QStringLiteral("模板")));
    REQUIRE(setDelay(s, "模板", otherThan(nDefault, 100)));
    // 修复前：快照里没有 delayMs → paramsToRollback 按「新加的键不管」跳过 → 退回 0 个键、值还是改过的
    CHECK(snaps.rollback(s, snapRegistry()) == 1);
    CHECK(delayOf(s, "模板") == nDefault);
}

TEST_CASE("R3 快照: 同一节点再取一次不覆盖基线——中途的改动不能变成「开窗时的样子」") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    Solution s = twinSolution();
    const int nBase = delayOf(s, "模板");
    ParamSnapshots snaps;
    REQUIRE(snaps.take(s, QStringLiteral("工位1"), QStringLiteral("模板")));
    REQUIRE(setDelay(s, "模板", otherThan(nBase, 100)));
    // 从 B 切回 A、或者同一节点从编辑器再「检视」一次，都会再 take
    REQUIRE(snaps.take(s, QStringLiteral("工位1"), QStringLiteral("模板")));
    CHECK(snaps.count() == 1);
    CHECK(snaps.rollback(s, snapRegistry()) == 1);
    CHECK(delayOf(s, "模板") == nBase);
}

TEST_CASE("R3 快照: 没改过就什么都不写——取消不能变成一整轮参数下发") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    Solution s = twinSolution();
    ParamSnapshots snaps;
    REQUIRE(snaps.take(s, QStringLiteral("工位1"), QStringLiteral("模板")));
    CHECK(snaps.rollback(s, snapRegistry()) == 0);   // 两边都按缺省补齐 → 全等 → 一个键都不写
    CHECK_FALSE(s.isDirty());
}

TEST_CASE("R3 快照: 开窗时带着「本配方尚未设定」的节点，取消后标记要回来") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    Solution s = twinSolution();
    s.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("模板"))->extra.insert(QStringLiteral("recipeUnset"), true);
    const int nBase = delayOf(s, "模板");
    ParamSnapshots snaps;
    REQUIRE(snaps.take(s, QStringLiteral("工位1"), QStringLiteral("模板")));
    REQUIRE(setDelay(s, "模板", otherThan(nBase, 100)));
    REQUIRE_FALSE(nodeOf(s, "模板")->extra.contains(QStringLiteral("recipeUnset")));   // 改参数撤掉了标记（A3c）
    CHECK(snaps.rollback(s, snapRegistry()) == 1);
    // 修复前：标记没了，存盘时缺省值会被当成这份配方的设定写进去
    CHECK(nodeOf(s, "模板")->extra.value(QStringLiteral("recipeUnset")).toBool());
}

TEST_CASE("R3 快照: 节点没了或换了算子类型——跳过，不凭空加回、不把旧键写进新类型") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    Solution s = twinSolution();
    ParamSnapshots snaps;
    CHECK_FALSE(snaps.take(s, QStringLiteral("工位1"), QStringLiteral("没有这个节点")));   // 不在方案里：不记
    CHECK(snaps.isEmpty());
    REQUIRE(snaps.take(s, QStringLiteral("工位1"), QStringLiteral("模板")));
    REQUIRE(snaps.take(s, QStringLiteral("工位1"), QStringLiteral("模板2")));
    REQUIRE(setDelay(s, "模板", 7));
    REQUIRE(setDelay(s, "模板2", 8));
    StationDef* pSt = s.station(QStringLiteral("工位1"));
    // 编辑器把「模板」换成了别的算子（同名）；「模板2」被删掉
    for (FlowNode& n : pSt->flow.nodes) {
        if (n.strName == QStringLiteral("模板")) n.strType = QStringLiteral("ImageSource");
    }
    pSt->flow.nodes.erase(std::remove_if(pSt->flow.nodes.begin(), pSt->flow.nodes.end(),
                                         [](const FlowNode& n) { return n.strName == QStringLiteral("模板2"); }),
                          pSt->flow.nodes.end());
    CHECK(snaps.rollback(s, snapRegistry()) == 0);
    CHECK(pSt->flow.node(QStringLiteral("模板2")) == nullptr);                                  // 没被凭空加回来
    CHECK(nodeOf(s, "模板")->params.value(QStringLiteral("delayMs")).toInt() == 7);            // 类型变了的不动
}

TEST_CASE("R3 审计: 守卫内记在指定名字头上，出作用域换回原来那个") {
    using quartz::foundation::Audit;
    const QString strBefore = Audit::user();
    Audit::setUser(QStringLiteral("操作员"));
    {
        quartz::ui::ScopedAuditActor actor(QStringLiteral("系统（降权回滚）"));
        CHECK(Audit::user() == QStringLiteral("系统（降权回滚）"));
    }
    CHECK(Audit::user() == QStringLiteral("操作员"));
    Audit::setUser(strBefore);   // 别把进程级状态留给后面的用例
}
