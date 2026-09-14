// 20260914 ZJH M1-T4（输出页）：Solution::setNodeExtra——往某个节点的 extra 里写一个键（输出页用它存
// extra["outputs"]）。
//
// 守三件事：① 写进去的东西经 toJson/fromJson 往返不丢（FlowNode::extra 对未知键是"原样保留"，但那是
// 读写两侧各自的行为，合起来能不能往返得钉一次）；② 写了要置脏——不置脏的话关窗自动存那一步会跳过，
// 用户勾了半天下次开机全没了；③ 工位/节点不存在要拒绝而不是静默新建（拼错名字不该凭空多出一个节点）。
#include <doctest/doctest.h>

#include "Solution.h"

#include <QJsonArray>

using namespace quartz;
using namespace quartz::vision;

TEST_CASE("Solution::setNodeExtra: 写入、置脏、往返不丢") {
    Solution sol = Solution::makeDefault();   // 一个工位「工位1」、一个模板节点「模板」
    sol.clearDirty();
    REQUIRE_FALSE(sol.isDirty());

    QString strErr;
    const QJsonArray arr{QStringLiteral("diameter"), QStringLiteral("ok")};
    REQUIRE(sol.setNodeExtra(QStringLiteral("工位1"), QStringLiteral("模板"), QStringLiteral("outputs"), arr, &strErr));
    CHECK(strErr.isEmpty());
    // 20260914 ZJH ② 置脏：不置脏的话关窗自动存会跳过，勾了半天下次开机全没了
    CHECK(sol.isDirty());

    // 20260914 ZJH ① 往返：toJson → fromJson 之后还在
    Solution back;
    REQUIRE(back.fromJson(sol.toJson(), &strErr));
    const StationDef* pDef = back.station(QStringLiteral("工位1"));
    REQUIRE(pDef);
    const FlowNode* pNode = pDef->flow.node(QStringLiteral("模板"));
    REQUIRE(pNode);
    const QJsonArray got = pNode->extra.value(QStringLiteral("outputs")).toArray();
    REQUIRE(got.size() == 2);
    CHECK(got.at(0).toString() == QStringLiteral("diameter"));
    CHECK(got.at(1).toString() == QStringLiteral("ok"));

    // 覆盖写：再写一次换成一个字段，读回来是新的那份不是并集
    REQUIRE(sol.setNodeExtra(QStringLiteral("工位1"), QStringLiteral("模板"), QStringLiteral("outputs"), QJsonArray{QStringLiteral("ok")}, &strErr));
    CHECK(sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("模板"))->extra.value(QStringLiteral("outputs")).toArray().size() == 1);
}

TEST_CASE("Solution::setNodeExtra: 工位或节点不存在要拒绝，不凭空新建") {
    Solution sol = Solution::makeDefault();
    sol.clearDirty();
    QString strErr;
    // 20260914 ZJH ③ 拼错名字不该凭空多出一个节点；也不该置脏（什么都没改）
    CHECK_FALSE(sol.setNodeExtra(QStringLiteral("工位9"), QStringLiteral("模板"), QStringLiteral("outputs"), QJsonArray{}, &strErr));
    CHECK(strErr.contains(QStringLiteral("工位")));
    CHECK_FALSE(sol.setNodeExtra(QStringLiteral("工位1"), QStringLiteral("没有这个节点"), QStringLiteral("outputs"), QJsonArray{}, &strErr));
    CHECK(strErr.contains(QStringLiteral("节点")));
    CHECK_FALSE(sol.isDirty());
    CHECK(sol.station(QStringLiteral("工位1"))->flow.nodes.size() == 1);   // 还是那一个节点
}
