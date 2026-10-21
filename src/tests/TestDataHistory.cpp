// 20261021 ZJH Q16a-P4（设计 R4，取舍 A-f / A-g）：数据历史——喂 1…10 的统计、缓冲长度只留最新、NaN / 缺字段不算样本、
// 清空计数变了才清空（改别的参数不清）、良率、判定三项与「攒够才判」、接线错误、往返
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Frame.h"
#include "JudgeMath.h"   // 20261021 ZJH Q16a 评审 B-I1：改限按键名找参数
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <cmath>
#include <limits>
#include <memory>

using namespace quartz::vision;
using namespace quartz::abi;

namespace {
std::unique_ptr<ITool> loadHistory(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("DataHistory"));
}

// 20261021 ZJH 喂一个值跑一次（上游「卡尺.value」）；bPresent 假 = 上游这次没写这个字段
ToolStatus feed(ITool& tool, ResultTable& table, double dValue, bool bPresent = true) {
    table = ResultTable();
    if (bPresent) table.setScalar(QStringLiteral("卡尺"), QStringLiteral("value"), {dValue});
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("数据历史");
    return tool.run(ctx);
}

double at0(const ResultTable& table, const char* szKey) {
    const QVariantList lst = table.scalar(QString::fromUtf8(szKey));
    return lst.isEmpty() ? std::numeric_limits<double>::quiet_NaN() : lst[0].toDouble();
}
}

TEST_CASE("Q16a-P4 data history: statistics over the buffer, a bounded buffer keeps the newest, missing or NaN values are not samples") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadHistory(registry);
    REQUIRE(pTool);
    CHECK(pTool->displayName() == QStringLiteral("数据历史"));
    ParamSet ps;
    ps.set("valueFrom", QStringLiteral("卡尺.value"));
    ps.set("goodMin", 3.0);
    ps.set("goodMax", 8.0);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    for (int i = 1; i <= 10; ++i) REQUIRE(feed(*pTool, table, static_cast<double>(i)) == ToolStatus::Ok);
    CHECK(at0(table, "数据历史.count") == doctest::Approx(10.0));
    CHECK(at0(table, "数据历史.value") == doctest::Approx(10.0));
    CHECK(at0(table, "数据历史.mean") == doctest::Approx(5.5));
    CHECK(at0(table, "数据历史.median") == doctest::Approx(5.5));
    CHECK(at0(table, "数据历史.min") == doctest::Approx(1.0));
    CHECK(at0(table, "数据历史.max") == doctest::Approx(10.0));
    CHECK(at0(table, "数据历史.stddev") == doctest::Approx(std::sqrt(82.5 / 9.0)));   // 20261021 ZJH 样本标准差（n−1）
    CHECK(at0(table, "数据历史.goodRatio") == doctest::Approx(0.6));                 // 20261021 ZJH 3…8 共 6 个
    CHECK(at0(table, "数据历史.badRatio") == doctest::Approx(0.4));
    REQUIRE(table.scalar(QStringLiteral("数据历史.buffer")).size() == 10);
    CHECK(table.scalar(QStringLiteral("数据历史.buffer")).front().toDouble() == doctest::Approx(10.0));   // 20261021 ZJH 最新的在前（评审 B-I7：开放结果只抄前 256 个，给最近的）
    // 20261021 ZJH 上游这次没写 / 写了 NaN：不算样本，value 写 NaN、统计不变、不失败
    REQUIRE(feed(*pTool, table, 0.0, false) == ToolStatus::Ok);
    CHECK(at0(table, "数据历史.count") == doctest::Approx(10.0));
    CHECK(std::isnan(at0(table, "数据历史.value")));
    REQUIRE(feed(*pTool, table, std::numeric_limits<double>::quiet_NaN()) == ToolStatus::Ok);
    CHECK(at0(table, "数据历史.count") == doctest::Approx(10.0));
    // 20261021 ZJH 缓冲改成 4：只留最新的 4 个（7 8 9 10）；再来一个挤掉最旧的
    ps.set("bufferSize", 4);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(feed(*pTool, table, 11.0) == ToolStatus::Ok);
    CHECK(at0(table, "数据历史.count") == doctest::Approx(4.0));
    CHECK(at0(table, "数据历史.min") == doctest::Approx(8.0));
    CHECK(at0(table, "数据历史.median") == doctest::Approx(9.5));   // 20261021 ZJH 8 9 10 11
}

TEST_CASE("Q16a-P4 data history: the reset counter clears once, other edits keep the buffer, judging waits for enough samples") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadHistory(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("valueFrom", QStringLiteral("卡尺.value"));
    ps.set("minSamples", 3);
    ps.set("meanMax", 5.0);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    REQUIRE(feed(*pTool, table, 9.0) == ToolStatus::Ok);
    CHECK(table.scalar(QStringLiteral("数据历史.ok"))[0].toBool());   // 20261021 ZJH 一个样本：不到 3 个不判
    REQUIRE(feed(*pTool, table, 9.0) == ToolStatus::Ok);
    REQUIRE(feed(*pTool, table, 9.0) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar(QStringLiteral("数据历史.ok"))[0].toBool());   // 20261021 ZJH 攒够 3 个：均值 9 > 5
    const QVector<CheckItem> items = checkItemsFromList(table.scalar(QStringLiteral("数据历史.items")));
    REQUIRE(items.size() == 3);
    CHECK(items[0].strName == QStringLiteral("均值"));
    CHECK_FALSE(items[0].bOk);
    CHECK(items[1].bOk);
    CHECK(items[2].bOk);
    // 20261021 ZJH 改别的参数（均值上限）：缓冲不清
    ps.set("meanMax", 10.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(feed(*pTool, table, 9.0) == ToolStatus::Ok);
    CHECK(at0(table, "数据历史.count") == doctest::Approx(4.0));
    CHECK(table.scalar(QStringLiteral("数据历史.ok"))[0].toBool());
    // 20261021 ZJH 清空计数变了：清空一次；同一个数再设一遍不清
    ps.set("resetRequest", 1);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(feed(*pTool, table, 2.0) == ToolStatus::Ok);
    CHECK(at0(table, "数据历史.count") == doctest::Approx(1.0));
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(feed(*pTool, table, 2.0) == ToolStatus::Ok);
    CHECK(at0(table, "数据历史.count") == doctest::Approx(2.0));
    // 20261021 ZJH 标准差上限与良率下限
    ps.set("stddevMax", 0.5);
    ps.set("goodMin", 0.0);
    ps.set("goodMax", 2.5);
    ps.set("goodRatioMin", 0.9);
    ps.set("minSamples", 1);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(feed(*pTool, table, 4.0) == ToolStatus::Ok);   // 20261021 ZJH 2 2 4：σ ≈ 1.15、良率 2/3
    const QVector<CheckItem> items2 = checkItemsFromList(table.scalar(QStringLiteral("数据历史.items")));
    REQUIRE(items2.size() == 3);
    CHECK_FALSE(items2[1].bOk);
    CHECK_FALSE(items2[2].bOk);
}

TEST_CASE("Q16a-P4 data history: a malformed or multi-valued reference is a wiring error, params round-trip") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadHistory(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("valueFrom", QStringLiteral("卡尺"));   // 20261021 ZJH 没有「.字段」
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    CHECK(feed(*pTool, table, 1.0) == ToolStatus::BadInput);
    ps.set("valueFrom", QStringLiteral("卡尺.distances"));   // 20261021 ZJH 多值字段
    REQUIRE(pTool->applyParams(ps, &strErr));
    table = ResultTable();
    table.setScalar(QStringLiteral("卡尺"), QStringLiteral("distances"), {1.0, 2.0});
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("数据历史");
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    CHECK(ctx.strError.contains(QStringLiteral("2")));
    // 20261021 ZJH 往返
    ps.set("valueFrom", QStringLiteral("卡尺.value"));
    ps.set("bufferSize", 50);
    ps.set("goodRatioMin", 0.95);
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o;
    pTool->save(o);
    CHECK(o.value(QStringLiteral("valueFrom")).toString() == QStringLiteral("卡尺.value"));
    CHECK(o.value(QStringLiteral("bufferSize")).toInt() == 50);
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("DataHistory"));
    pOther->load(o);
    QJsonObject o2;
    pOther->save(o2);
    CHECK(o2 == o);
}

TEST_CASE("Q16a review data history: the reset counter clears only when it grows, a temporary smaller buffer loses nothing, odd medians, one sample is not judged for sigma") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadHistory(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("valueFrom", QStringLiteral("卡尺.value"));
    ps.set("resetRequest", 5);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));   // 20261021 ZJH 装配：只记计数、不清
    ResultTable table;
    for (int i = 1; i <= 5; ++i) REQUIRE(feed(*pTool, table, static_cast<double>(i)) == ToolStatus::Ok);
    CHECK(at0(table, "数据历史.median") == doctest::Approx(3.0));   // 20261021 ZJH 奇数个：正中那个
    // 20261021 ZJH 评审 A-A2：临时参数 6（清一次）→ 跑 → 恢复 5（回落，不清）——恢复后刚进的样本还在
    ps.set("resetRequest", 6);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(feed(*pTool, table, 9.0) == ToolStatus::Ok);
    ps.set("resetRequest", 5);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(feed(*pTool, table, 9.0) == ToolStatus::Ok);
    CHECK(at0(table, "数据历史.count") == doctest::Approx(2.0));
    // 20261021 ZJH 临时把缓冲改成 1 再改回 100：样本还在（不在参数里截）
    ps.set("bufferSize", 2);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ps.set("bufferSize", 100);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(feed(*pTool, table, 9.0) == ToolStatus::Ok);
    CHECK(at0(table, "数据历史.count") == doctest::Approx(3.0));
    // 20261021 ZJH 评审 B-M6：设了标准差上限、只有 1 个样本——不判（判过、备注写原因），不在开机第一帧就报警
    ps.set("resetRequest", 7);
    ps.set("stddevMax", 0.1);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(feed(*pTool, table, 4.0) == ToolStatus::Ok);
    CHECK(at0(table, "数据历史.count") == doctest::Approx(1.0));
    const QVector<CheckItem> items = checkItemsFromList(table.scalar(QStringLiteral("数据历史.items")));
    REQUIRE(items.size() == 3);
    CHECK(items[1].bOk);
    CHECK_FALSE(items[1].strNote.isEmpty());
    CHECK(table.scalar(QStringLiteral("数据历史.ok"))[0].toBool());
    REQUIRE(feed(*pTool, table, 5.0) == ToolStatus::Ok);   // 20261021 ZJH 两个样本：4、5 的 σ ≈ 0.71 > 0.1，判不过
    CHECK_FALSE(table.scalar(QStringLiteral("数据历史.ok"))[0].toBool());
    // 20261021 ZJH 评审 A-A7：Inf 不算样本（不然整窗均值成 Inf）
    REQUIRE(feed(*pTool, table, std::numeric_limits<double>::infinity()) == ToolStatus::Ok);
    CHECK(at0(table, "数据历史.count") == doctest::Approx(2.0));
    // 20261021 ZJH 评审 A-A8：门槛比缓冲还长（10 > 3）——按缓冲长度判，不是永远不判
    ps.set("resetRequest", 8);
    ps.set("bufferSize", 3);
    ps.set("minSamples", 10);
    ps.set("meanMax", 1.0);
    ps.set("stddevMax", 1e9);
    REQUIRE(pTool->applyParams(ps, &strErr));
    for (int i = 0; i < 3; ++i) REQUIRE(feed(*pTool, table, 9.0) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar(QStringLiteral("数据历史.ok"))[0].toBool());   // 20261021 ZJH 攒满 3 个就判：均值 9 > 1
    // 20261021 ZJH 评审 B-I1：「改限」按来源字段 + Min / Max 找到判定键
    CHECK(quartz::ui::limitKeysFor(pTool->paramSpecs(), QStringLiteral("stddev")).strMaxKey == QStringLiteral("stddevMax"));
    CHECK(quartz::ui::limitKeysFor(pTool->paramSpecs(), QStringLiteral("mean")).strMinKey == QStringLiteral("meanMin"));
    CHECK(quartz::ui::limitKeysFor(pTool->paramSpecs(), QStringLiteral("goodRatio")).strMinKey == QStringLiteral("goodRatioMin"));
}

TEST_CASE("Q16a review data history: a text upstream is a wiring error that also clears the statistics; the same frame re-run is counted once") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadHistory(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("valueFrom", QStringLiteral("卡尺.value"));
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    REQUIRE(feed(*pTool, table, 3.0) == ToolStatus::Ok);
    // 20261021 ZJH 评审 A-A6：上游是文字 → BadInput，且这一轮的统计清空（不留上一轮的均值）
    table.setScalar(QStringLiteral("卡尺"), QStringLiteral("value"), {QStringLiteral("abc")});
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("数据历史");
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    CHECK(std::isnan(at0(table, "数据历史.mean")));
    CHECK(table.scalar(QStringLiteral("数据历史.buffer")).isEmpty());
    // 20261021 ZJH 评审 A-A9：同一帧（帧号 + 时刻相同）重跑只算一次；换一帧再算
    auto pFrame = std::make_shared<Frame>();
    pFrame->nFrameId = 42;
    pFrame->nTsUs = 1000;
    ResultTable t2;
    t2.setScalar(QStringLiteral("卡尺"), QStringLiteral("value"), {7.0});
    RunContext rc2;
    rc2.pTable = &t2;
    rc2.frame = pFrame;
    ToolContext c2(rc2);
    c2.strNode = QStringLiteral("数据历史");
    REQUIRE(pTool->run(c2) == ToolStatus::Ok);
    REQUIRE(pTool->run(c2) == ToolStatus::Ok);
    CHECK(at0(t2, "数据历史.count") == doctest::Approx(2.0));   // 20261021 ZJH 3 与 7（重跑的那次没进）
    auto pNext = std::make_shared<Frame>();
    pNext->nFrameId = 43;
    pNext->nTsUs = 2000;
    rc2.frame = pNext;
    REQUIRE(pTool->run(c2) == ToolStatus::Ok);
    CHECK(at0(t2, "数据历史.count") == doctest::Approx(3.0));
}

TEST_CASE("Q16a 评审 B §2 data history: the output buffer is capped at 5000 with the newest first while statistics use the whole window") {
    // 20261021 ZJH 评审 A-A3 / B-I7 修正新增的封顶没有用例：缓冲长度 5003、喂 1…5003，统计按 5003 个，输出缓冲只给最新的 5000 个
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadHistory(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("valueFrom", QStringLiteral("卡尺.value"));
    ps.set("bufferSize", 5003);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable table;
    for (int i = 1; i <= 5003; ++i) REQUIRE(feed(*pTool, table, static_cast<double>(i)) == ToolStatus::Ok);
    CHECK(at0(table, "数据历史.count") == doctest::Approx(5003.0));
    CHECK(at0(table, "数据历史.mean") == doctest::Approx(2502.0));
    const QVariantList lstBuf = table.scalar(QStringLiteral("数据历史.buffer"));
    REQUIRE(lstBuf.size() == 5000);
    CHECK(lstBuf.first().toDouble() == doctest::Approx(5003.0));   // 20261021 ZJH 最新的在前
    CHECK(lstBuf.last().toDouble() == doctest::Approx(4.0));       // 20261021 ZJH 最老的 3 个不出
}
