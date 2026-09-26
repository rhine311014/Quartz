// 20260914 ZJH M1-T7c：向导视图的行表——拓扑序、结果按名字合并、没跑到的节点没有结果、成环退回存放顺序、文字口径
#include <doctest/doctest.h>
#include "FlowListRows.h"
using namespace quartz::ui;
using namespace quartz::vision;

namespace {
Flow diamond() {   // S → A, S → B, A → J, B → J；存放顺序故意乱
    Flow f;
    for (const char* n : {"J", "B", "S", "A"}) { FlowNode node; node.strName = QString::fromUtf8(n); node.strType = QStringLiteral("Judge"); f.nodes.push_back(node); }
    f.edges = {{"S", "A"}, {"S", "B"}, {"A", "J"}, {"B", "J"}};
    return f;
}
}   // namespace

TEST_CASE("FlowListRows: 按拓扑序编号，同层按名字；结果按名字合并，没跑到的没有结果") {
    QVector<NodeBrief> briefs;
    NodeBrief a; a.strNode = QStringLiteral("A"); a.bOk = true; a.nUs = 1234; briefs.push_back(a);
    NodeBrief b; b.strNode = QStringLiteral("B"); b.bOk = false; b.nUs = 250; b.strError = QStringLiteral("没找到"); briefs.push_back(b);
    const QVector<FlowListRow> rows = flowListRows(diamond(), briefs);
    REQUIRE(rows.size() == 4);
    CHECK(rows[0].strName == "S"); CHECK(rows[0].nIndex == 1);
    CHECK(rows[1].strName == "A"); CHECK(rows[2].strName == "B");   // 同层按名字
    CHECK(rows[3].strName == "J"); CHECK(rows[3].nIndex == 4);
    CHECK_FALSE(rows[0].bHasResult);
    CHECK(rows[1].bHasResult); CHECK(rows[1].bOk); CHECK(rows[1].nUs == 1234);
    CHECK(rows[2].bHasResult); CHECK_FALSE(rows[2].bOk); CHECK(rows[2].strError == "没找到");
    CHECK(flowRowResultText(rows[0]) == "—");
    CHECK(flowRowResultText(rows[1]) == "OK");
    CHECK(flowRowResultText(rows[2]) == "NG");
    CHECK(flowRowTimeText(rows[0]) == "—");
    CHECK(flowRowTimeText(rows[1]) == "1.2 ms");
    CHECK(flowRowTimeText(rows[2]) == "0.3 ms");   // 250 µs 四舍五入到一位小数
    // 20260925 ZJH A6：没跑的（Skipped）不写「0.0 ms」，与卡片、节点设置胶囊同一口径
    {
        FlowListRow rSkip = rows[1];
        rSkip.status = quartz::abi::ToolStatus::Skipped;
        rSkip.nUs = 0;
        CHECK(flowRowTimeText(rSkip) == "—");
    }
}

TEST_CASE("FlowListRows: 非 Ok 状态给中文；成环退回存放顺序；空流程空表") {
    FlowListRow r; r.bHasResult = true;
    r.status = quartz::abi::ToolStatus::Timeout; CHECK(flowRowResultText(r) == "超时");
    r.status = quartz::abi::ToolStatus::Aborted; CHECK(flowRowResultText(r) == "已停止");
    r.status = quartz::abi::ToolStatus::Failed;  CHECK(flowRowResultText(r) == "失败");
    // 20260918 ZJH 用户 09-18 节点勾选：「已停用」与「已停止」必须是两句话——前者是用户勾掉的，后者是运行被中止的
    r.status = quartz::abi::ToolStatus::Skipped;
    r.bEnabled = false; CHECK(flowRowResultText(r) == "已停用");   // 勾掉的
    r.bEnabled = true;  CHECK(flowRowResultText(r) == "未重跑");   // 这一轮只跑了别的节点，它上一轮的结论仍作数
    Flow cyc;
    for (const char* n : {"P", "Q"}) { FlowNode node; node.strName = QString::fromUtf8(n); node.strType = QStringLiteral("T"); cyc.nodes.push_back(node); }
    cyc.edges = {{"P", "Q"}, {"Q", "P"}};
    const QVector<FlowListRow> rows = flowListRows(cyc, {});
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].strName == "P");   // 存放顺序
    CHECK(flowListRows(Flow{}, {}).isEmpty());
}

// 20260925 ZJH A5c：**卡片与清单说同一句话**。原先卡片把 status 非 Ok 一律画成红色「NG」，同屏清单写「配置错」——
// 「NG」是量出来超差，「配置错」是根本没量，处置完全不同；两处对不上，排障时先得怀疑哪个是对的
TEST_CASE("A5c 节点状态文字: 每一档逐字钉住，卡片与清单共用") {
    using quartz::abi::ToolStatus;
    CHECK(nodeStatusText(ToolStatus::Ok, true, true) == QStringLiteral("OK"));
    CHECK(nodeStatusText(ToolStatus::Ok, false, true) == QStringLiteral("NG"));          // 只有这一档才叫 NG
    CHECK(nodeStatusText(ToolStatus::NotFound, false, true) == QStringLiteral("未找到"));
    CHECK(nodeStatusText(ToolStatus::BadInput, false, true) == QStringLiteral("输入错"));
    CHECK(nodeStatusText(ToolStatus::ConfigError, false, true) == QStringLiteral("配置错"));
    CHECK(nodeStatusText(ToolStatus::Failed, false, true) == QStringLiteral("失败"));
    CHECK(nodeStatusText(ToolStatus::Timeout, false, true) == QStringLiteral("超时"));
    CHECK(nodeStatusText(ToolStatus::Aborted, false, true) == QStringLiteral("已停止"));
    CHECK(nodeStatusText(ToolStatus::Skipped, false, false) == QStringLiteral("已停用"));
    CHECK(nodeStatusText(ToolStatus::Skipped, false, true) == QStringLiteral("未重跑"));
    // 失败类**绝不**说成 NG
    for (ToolStatus st : {ToolStatus::NotFound, ToolStatus::BadInput, ToolStatus::ConfigError, ToolStatus::Failed, ToolStatus::Aborted}) {
        CHECK(nodeStatusText(st, false, true) != QStringLiteral("NG"));
    }
}

// 20260925 ZJH P1 复查 R5：结果列色档。原先「不是 OK 就红」，未重跑/已停止也是红字，真 NG 那一行淹在里面
TEST_CASE("R5 结果列色档: 只有超差与没量出来是红，超时琥珀，没轮到/被叫停/停用是次要色") {
    using quartz::abi::ToolStatus;
    auto tone = [](bool bHas, ToolStatus st, bool bOk, bool bEnabled) {
        FlowListRow r;
        r.bHasResult = bHas;
        r.status = st;
        r.bOk = bOk;
        r.bEnabled = bEnabled;
        return flowRowResultTone(r);
    };
    CHECK(tone(true, ToolStatus::Ok, true, true) == ResultTone::Ok);
    CHECK(tone(true, ToolStatus::Ok, false, true) == ResultTone::Ng);            // 量出来超差
    CHECK(tone(true, ToolStatus::NotFound, false, true) == ResultTone::Ng);      // 没量出来：同样要人管
    CHECK(tone(true, ToolStatus::BadInput, false, true) == ResultTone::Ng);
    CHECK(tone(true, ToolStatus::ConfigError, false, true) == ResultTone::Ng);
    CHECK(tone(true, ToolStatus::Failed, false, true) == ResultTone::Ng);
    CHECK(tone(true, ToolStatus::Timeout, false, true) == ResultTone::Warn);     // 修复前：红
    CHECK(tone(true, ToolStatus::Skipped, false, true) == ResultTone::Dim);      // 未重跑，修复前：红
    CHECK(tone(true, ToolStatus::Aborted, false, true) == ResultTone::Dim);      // 已停止，修复前：红
    CHECK(tone(false, ToolStatus::Ok, true, true) == ResultTone::Dim);           // 没结果
    CHECK(tone(true, ToolStatus::Failed, false, false) == ResultTone::Dim);      // 停用：不管简报说什么
}
