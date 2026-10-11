// 20260914 ZJH M1-T7c：向导视图上移/下移的边计划——直线段里换位改边、分叉/汇合处拒绝、首尾拒绝
#include <doctest/doctest.h>
#include "FlowReorder.h"
using namespace quartz::ui;
using namespace quartz::vision;

namespace {
Flow chain() {   // X → A → B → Y
    Flow f;
    for (const char* n : {"X", "A", "B", "Y"}) { FlowNode node; node.strName = QString::fromUtf8(n); node.strType = QStringLiteral("T"); f.nodes.push_back(node); }
    f.edges = {{"X", "A"}, {"A", "B"}, {"B", "Y"}};
    return f;
}
bool has(const QVector<FlowEdge>& v, const char* a, const char* b) {
    for (const FlowEdge& e : v) if (e.strFrom == QString::fromUtf8(a) && e.strTo == QString::fromUtf8(b)) return true;
    return false;
}
}   // namespace

TEST_CASE("FlowReorder: 直线段里 B 上移 = X→B→A→Y") {
    ReorderPlan plan;
    QString strErr;
    REQUIRE(planSwapInChain(chain(), QStringLiteral("B"), true, &plan, &strErr));
    CHECK(plan.strOther == "A");
    CHECK(plan.vecRemove.size() == 3);
    CHECK(has(plan.vecRemove, "X", "A")); CHECK(has(plan.vecRemove, "A", "B")); CHECK(has(plan.vecRemove, "B", "Y"));
    REQUIRE(plan.vecAdd.size() == 3);
    CHECK(has(plan.vecAdd, "X", "B")); CHECK(has(plan.vecAdd, "B", "A")); CHECK(has(plan.vecAdd, "A", "Y"));
    // A 下移与 B 上移是同一件事
    ReorderPlan plan2;
    REQUIRE(planSwapInChain(chain(), QStringLiteral("A"), false, &plan2, &strErr));
    CHECK(plan2.strOther == "B");
    CHECK(plan2.vecAdd.size() == 3);
    CHECK(has(plan2.vecAdd, "B", "A"));
}

// 20260927 ZJH ④ 条件跳过：换位牵涉条件节点一律拒绝——条件管的是「连在它后面的」，换位会悄悄改变哪些节点归它管
TEST_CASE("④ FlowReorder: 牵涉条件节点的换位拒绝，并指路到画布改线") {
    Flow f = chain();
    f.node(QStringLiteral("A"))->strType = QStringLiteral("Condition");
    ReorderPlan plan;
    QString strErr;
    CHECK_FALSE(planSwapInChain(f, QStringLiteral("B"), true, &plan, &strErr));    // B 上移越过条件 A
    CHECK(strErr.contains(QStringLiteral("条件")));
    CHECK(strErr.contains(QStringLiteral("画布")));
    strErr.clear();
    CHECK_FALSE(planSwapInChain(f, QStringLiteral("A"), false, &plan, &strErr));   // 条件自己下移
    CHECK(strErr.contains(QStringLiteral("「A」")));
    // 不牵涉条件的换位照常（X、A 之外）
    CHECK(planSwapInChain(chain(), QStringLiteral("B"), true, &plan, &strErr));
}

TEST_CASE("FlowReorder: 首尾与分叉/汇合处拒绝并说明") {
    QString strErr;
    CHECK_FALSE(planSwapInChain(chain(), QStringLiteral("X"), true, nullptr, &strErr));
    CHECK(strErr.contains("第一个"));
    CHECK_FALSE(planSwapInChain(chain(), QStringLiteral("Y"), false, nullptr, &strErr));
    CHECK(strErr.contains("最后一个"));
    CHECK_FALSE(planSwapInChain(chain(), QStringLiteral("没有"), true, nullptr, &strErr));
    // 汇合：Z 也进 B → B 上移没有唯一含义
    Flow f = chain();
    FlowNode z; z.strName = QStringLiteral("Z"); z.strType = QStringLiteral("T"); f.nodes.push_back(z);
    f.edges.push_back({"Z", "B"});
    CHECK_FALSE(planSwapInChain(f, QStringLiteral("B"), true, nullptr, &strErr));
    CHECK(strErr.contains("汇合"));
    // 分叉：A 也出到 Z → B 上移要越过一个分叉的 A，拒绝
    Flow g = chain();
    g.nodes.push_back(z);
    g.edges.push_back({"A", "Z"});
    CHECK_FALSE(planSwapInChain(g, QStringLiteral("B"), true, nullptr, &strErr));
    CHECK(strErr.contains("分叉"));
    // 头尾两个节点的链：A 上移越过 X（X 只有一个后继）成立，结果 A→X
    Flow h;
    for (const char* n : {"X", "A"}) { FlowNode node; node.strName = QString::fromUtf8(n); node.strType = QStringLiteral("T"); h.nodes.push_back(node); }
    h.edges = {{"X", "A"}};
    ReorderPlan plan;
    REQUIRE(planSwapInChain(h, QStringLiteral("A"), true, &plan, &strErr));
    CHECK(plan.vecRemove.size() == 1);
    REQUIRE(plan.vecAdd.size() == 1);
    CHECK(has(plan.vecAdd, "A", "X"));
}

// 20260927 ZJH P4-R4：换位牵扯到的连线有重复的（手写 / 外部导入的配方才会有）——拒绝并点名，让用户先删掉多余的一根。
// 原位换边遇到重复边怎么做都不对（判作废留旧边、只删不换则撤销回不全），不在换位里硬撑
TEST_CASE("P4-R4: 换位牵扯到重复连线时拒绝并点名") {
    Flow f = chain();   // X → A → B → Y
    f.edges.push_back({"X", "A"});   // X → A 两根
    QString strErr;
    CHECK_FALSE(planSwapInChain(f, QStringLiteral("B"), true, nullptr, &strErr));
    CHECK(strErr.contains(QStringLiteral("重复")));
    CHECK(strErr.contains(QStringLiteral("「X」→「A」")));
    Flow g = chain();
    g.edges.push_back({"B", "Y"});   // B → Y 两根：出边一侧同样拒绝
    CHECK_FALSE(planSwapInChain(g, QStringLiteral("A"), false, nullptr, &strErr));
    CHECK(strErr.contains(QStringLiteral("「B」→「Y」")));
    // 不牵扯重复边的换位照常：Y 之后还连着别处的重复边不影响
    Flow h = chain();
    FlowNode z; z.strName = QStringLiteral("Z"); z.strType = QStringLiteral("T");
    h.nodes.push_back(z);
    h.edges.push_back({"Y", "Z"});
    h.edges.push_back({"Y", "Z"});
    CHECK(planSwapInChain(h, QStringLiteral("B"), true, nullptr, &strErr));
}

TEST_CASE("Q2d 评审 B-C1：换位越过条件的默认支后继——旧边、新边都带默认支（原来裸边重建，默认支静默变成条件支）") {
    Flow f;   // 20261011 ZJH 门 →(默认) A → B → Y
    for (const char* n : {"门", "A", "B", "Y"}) {
        FlowNode node;
        node.strName = QString::fromUtf8(n);
        node.strType = QStringLiteral("T");
        f.nodes.push_back(node);
    }
    f.nodes[0].strType = QStringLiteral("Condition");
    f.edges = {FlowEdge{QStringLiteral("门"), QStringLiteral("A"), QString::fromLatin1(kBranchElse)}, FlowEdge{QStringLiteral("A"), QStringLiteral("B")},
               FlowEdge{QStringLiteral("B"), QStringLiteral("Y")}};
    for (const bool bUp : {false, true}) {   // 20261011 ZJH A 下移、B 上移是同一次换位
        ReorderPlan plan;
        QString strErr;
        REQUIRE_MESSAGE(planSwapInChain(f, bUp ? QStringLiteral("B") : QStringLiteral("A"), bUp, &plan, &strErr), strErr.toStdString());
        bool bOldElse = false;   // 20261011 ZJH 要删的 门 → A 带着默认支（撤销放回的是它）
        bool bNewElse = false;   // 20261011 ZJH 新加的 门 → B 继承默认支
        for (const FlowEdge& e : plan.vecRemove) {
            if (e.strFrom == QStringLiteral("门") && e.strTo == QStringLiteral("A")) bOldElse = e.isElse();
        }
        for (const FlowEdge& e : plan.vecAdd) {
            if (e.strFrom == QStringLiteral("门") && e.strTo == QStringLiteral("B")) bNewElse = e.isElse();
            if (e.strFrom != QStringLiteral("门")) CHECK_FALSE(e.isElse());   // 20261011 ZJH 别的边不带
        }
        CHECK(bOldElse);
        CHECK(bNewElse);
    }
}
