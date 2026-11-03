// 20260914 ZJH M1-T7c：向导视图的行表——拓扑序、结果按名字合并、没跑到的节点没有结果、成环退回存放顺序、文字口径
#include <doctest/doctest.h>
#include "FlowListRows.h"
#include "SetupSideColumn.h"   // 20261103 ZJH S1a：整页右栏「最近一次」的行（recentRunRows）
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
    r.bEnabled = true;  CHECK(flowRowResultText(r) == "沿用上次");   // 这一轮只跑了别的节点，它上一轮的结论仍作数（④ 起原「未重跑」）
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
    CHECK(nodeStatusText(ToolStatus::Skipped, false, true) == QStringLiteral("沿用上次"));   // 20260927 ZJH ④：原「未重跑」
    // 失败类**绝不**说成 NG
    for (ToolStatus st : {ToolStatus::NotFound, ToolStatus::BadInput, ToolStatus::ConfigError, ToolStatus::Failed, ToolStatus::Aborted}) {
        CHECK(nodeStatusText(st, false, true) != QStringLiteral("NG"));
    }
}

// 20260927 ZJH ④ 条件跳过：三种跳过按引擎给的原因固定三个词；条件节点写放行 / 不放行（带读到的值）/ 落空，中性色，落空才红
TEST_CASE("④ 节点状态文字: 已停用 / 沿用上次 / 不适用；条件节点放行 / 不放行 / 落空") {
    using quartz::abi::ToolStatus;
    using quartz::vision::SkipReason;
    CHECK(nodeStatusText(ToolStatus::Skipped, true, true, SkipReason::Branch) == QStringLiteral("不适用"));
    CHECK(nodeStatusText(ToolStatus::Skipped, true, true, SkipReason::OnlyOther) == QStringLiteral("沿用上次"));
    CHECK(nodeStatusText(ToolStatus::Skipped, true, true, SkipReason::Disabled) == QStringLiteral("已停用"));
    CHECK(nodeStatusText(ToolStatus::Skipped, true, false, SkipReason::None) == QStringLiteral("已停用"));   // 没带原因：按 bEnabled
    // 20260928 ZJH ⑤b R6：逐个检测的源这一件一个都没有——区内节点「没有可测」（MSVC C4062 缺省关，漏分支 0 警告也拦不住，逐值钉住）
    CHECK(nodeStatusText(ToolStatus::Skipped, true, true, SkipReason::NoInstance) == QStringLiteral("没有可测"));
    CHECK(gateStatusText(1, true, QStringLiteral("正面")) == QStringLiteral("放行 · 正面"));
    CHECK(gateStatusText(2, true, QStringLiteral("正面")) == QStringLiteral("不放行 · 正面"));
    CHECK(gateStatusText(2, true, QString()) == QStringLiteral("不放行"));
    CHECK(gateStatusText(2, false, QStringLiteral("侧面")) == QStringLiteral("落空"));
    // 清单行：条件节点跑成了写结论、中性色；落空红；不适用的节点中性色写「不适用」
    FlowListRow r; r.bHasResult = true; r.status = ToolStatus::Ok; r.bOk = true; r.nGate = 2; r.strGateValue = QStringLiteral("反面");
    CHECK(flowRowResultText(r) == QStringLiteral("不放行 · 反面"));
    CHECK(flowRowResultTone(r) == ResultTone::Dim);   // 修复前：Ok 且 bOk → 绿色「OK」
    r.bOk = false;
    CHECK(flowRowResultText(r) == QStringLiteral("落空"));
    CHECK(flowRowResultTone(r) == ResultTone::Ng);
    FlowListRow s; s.bHasResult = true; s.status = ToolStatus::Skipped; s.bOk = true; s.skipReason = SkipReason::Branch;
    CHECK(flowRowResultText(s) == QStringLiteral("不适用"));
    CHECK(flowRowResultTone(s) == ResultTone::Dim);
    CHECK(flowRowTimeText(s) == QStringLiteral("—"));
    // 20260928 ZJH ④ 复查 R1：跳过却被引擎判了不合格（J3 一个判定都没参与 / J1 停用的判定）→ 红，与窄栏、检查项表同一口径
    FlowListRow j3 = s; j3.bOk = false;
    CHECK(flowRowResultTone(j3) == ResultTone::Ng);
    FlowListRow j1 = j3; j1.bEnabled = false; j1.skipReason = SkipReason::Disabled;
    CHECK(flowRowResultTone(j1) == ResultTone::Ng);
    // 单跑时「沿用上次」的节点：ok 是上一轮留在表里的，这一轮没有新结论——照旧中性（不把上游全染红）
    FlowListRow keep = j3; keep.skipReason = SkipReason::OnlyOther;
    CHECK(flowRowResultTone(keep) == ResultTone::Dim);
    // 刚勾掉、简报还是上一轮的 NG（状态 Ok）：照旧中性（没有新结论）
    FlowListRow off; off.bHasResult = true; off.status = ToolStatus::Ok; off.bOk = false; off.bEnabled = false;
    CHECK(flowRowResultTone(off) == ResultTone::Dim);
    // flowListRows 把原因与条件结论从简报抄进行里
    Flow f;
    FlowNode g; g.strName = QStringLiteral("门"); g.strType = QStringLiteral("Condition");
    f.nodes = {g};
    quartz::vision::NodeBrief b; b.strNode = QStringLiteral("门"); b.status = ToolStatus::Ok; b.bOk = true; b.nGate = 1; b.strGateValue = QStringLiteral("1");
    const QVector<FlowListRow> rows = flowListRows(f, {b});
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].nGate == 1);
    CHECK(rows[0].strGateValue == QStringLiteral("1"));
    CHECK(flowRowResultText(rows[0]) == QStringLiteral("放行 · 1"));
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
    {   // 未重跑（沿用上次），修复前：红。20260928 ZJH ④-r：这条写于跳过原因之前，原意是「沿用上次」，把原因补上——
        // 不带原因的跳过且判了不合格现在按引擎判 NG（J1 / J3）处理，引擎给的简报跳过时一律带原因
        FlowListRow r; r.bHasResult = true; r.status = ToolStatus::Skipped; r.bOk = false; r.bEnabled = true;
        r.skipReason = quartz::vision::SkipReason::OnlyOther;
        CHECK(flowRowResultTone(r) == ResultTone::Dim);
    }
    CHECK(tone(true, ToolStatus::Aborted, false, true) == ResultTone::Dim);      // 已停止，修复前：红
    CHECK(tone(false, ToolStatus::Ok, true, true) == ResultTone::Dim);           // 没结果
    CHECK(tone(true, ToolStatus::Failed, false, false) == ResultTone::Dim);      // 停用：不管简报说什么
}

// 20260928 ZJH ⑤b P3e（设计修订 v2 R12）：逐个检测在卡片 / 清单上的几句话——卡片与清单共用
TEST_CASE("⑤b P3e 文字：耗时带个数「6 个 · 72.0 ms」、NG 带第一个不合格「NG（#3）」、源徽标「逐个 ×6」、区外框标题") {
    CHECK(nodeTimeText(72000, 6) == QStringLiteral("6 个 · 72.0 ms"));
    CHECK(nodeTimeText(72000, -1) == QStringLiteral("72.0 ms"));   // 不是逐个的：与原来一样
    CHECK(nodeTimeText(1500, 0) == QStringLiteral("0 个 · 1.5 ms"));
    CHECK(ngWithInstance(QStringLiteral("NG"), 2) == QStringLiteral("NG（#3）"));
    CHECK(ngWithInstance(QStringLiteral("NG"), -1) == QStringLiteral("NG"));
    CHECK(instanceSourceBadge(6) == QStringLiteral("逐个 ×6"));
    CHECK(instanceSourceBadge(-1) == QStringLiteral("逐个"));   // 还没跑：个数不知道
    CHECK(instanceFrameTitle(QStringLiteral("形状匹配"), 6, true) == QStringLiteral("逐个检测：形状匹配（最多 6 个）"));
    CHECK(instanceFrameTitle(QStringLiteral("形状匹配"), 0, true) == QStringLiteral("逐个检测：形状匹配（找全部）"));
    CHECK(instanceFrameTitle(QStringLiteral("形状匹配"), 6, false) == QStringLiteral("逐个检测：形状匹配（最多 6 个）——没生效，见节点体检"));
}

TEST_CASE("⑤b P3e 清单行：个数与第一个不合格原样来自简报；耗时列带个数、结果列 NG 带序号") {
    Flow f;
    FlowNode n;
    n.strName = QStringLiteral("卡尺");
    n.strType = QStringLiteral("Caliper");
    f.nodes.push_back(n);
    NodeBrief b;
    b.strNode = QStringLiteral("卡尺");
    b.status = quartz::abi::ToolStatus::Ok;
    b.bOk = false;
    b.nUs = 72000;
    b.nInstances = 6;
    b.nFirstNg = 2;
    const QVector<FlowListRow> rows = flowListRows(f, {b});
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].nInstances == 6);
    CHECK(rows[0].nFirstNg == 2);
    CHECK(flowRowTimeText(rows[0]) == QStringLiteral("6 个 · 72.0 ms"));
    CHECK(flowRowResultText(rows[0]) == QStringLiteral("NG（#3）"));
    FlowListRow plain = rows[0];
    plain.nInstances = -1;
    plain.nFirstNg = -1;
    CHECK(flowRowTimeText(plain) == QStringLiteral("72.0 ms"));
    CHECK(flowRowResultText(plain) == QStringLiteral("NG"));
    FlowListRow failed = rows[0];
    failed.status = quartz::abi::ToolStatus::Failed;
    CHECK(flowRowResultText(failed) == QStringLiteral("失败"));   // 只有「量出来超差」的 NG 才带序号
}

// 20260928 ZJH ⑤b P5a（R9）：固定穴位模式写「NG（3 号穴）」；清单行照抄简报的穴位标记
TEST_CASE("⑤b P5a 清单: 穴位模式写「NG（3 号穴）」") {
    CHECK(ngWithInstance(QStringLiteral("NG"), 2, true) == QStringLiteral("NG（3 号穴）"));
    CHECK(ngWithInstance(QStringLiteral("NG"), 2) == QStringLiteral("NG（#3）"));   // 缺省变长，与 P3e 逐字相同
    quartz::vision::Flow f;
    quartz::vision::FlowNode n;
    n.strName = QStringLiteral("卡尺");
    n.strType = QStringLiteral("Caliper");
    f.nodes << n;
    quartz::vision::NodeBrief b;
    b.strNode = QStringLiteral("卡尺");
    b.status = quartz::abi::ToolStatus::Ok;
    b.bOk = false;
    b.nInstances = 3;
    b.nFirstNg = 2;
    b.bCavity = true;
    const QVector<FlowListRow> rows = flowListRows(f, {b});
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].bCavity);
    CHECK(flowRowResultText(rows[0]) == QStringLiteral("NG（3 号穴）"));
}

// 20261103 ZJH S1a（设计 2026-11-03-quartz-field-layout-design §4 P1「右栏」）：整页右栏「最近一次」——全站每个工具一行（拓扑序，同流程清单），
// 字逐字沿用清单口径；要人管的行补上原因第一行；最后一行工位判定（有没过的 = NG · N 个工具没过，否则 OK；没跑 = 还没跑），耗时是合计
TEST_CASE("S1a recent runs: one row per tool in topological order plus a station verdict row") {
    QVector<NodeBrief> briefs;   // 20261103 ZJH S 没跑到、A 合格 1.2 ms、B 没找到（原因两行）0.25 ms、J 超时
    NodeBrief a; a.strNode = QStringLiteral("A"); a.bOk = true; a.nUs = 1234; briefs.push_back(a);
    NodeBrief b; b.strNode = QStringLiteral("B"); b.bOk = false; b.nUs = 250; b.status = quartz::abi::ToolStatus::NotFound;
    b.strError = QStringLiteral("没找到边\n第二行不上屏"); briefs.push_back(b);
    NodeBrief j; j.strNode = QStringLiteral("J"); j.bOk = false; j.nUs = 2000; j.status = quartz::abi::ToolStatus::Timeout; briefs.push_back(j);
    const QVector<RecentRunRow> rows = recentRunRows(diamond(), briefs, true);
    REQUIRE(rows.size() == 5);   // 20261103 ZJH 4 个工具 + 1 行工位判定
    CHECK(rows[0].strNode == "S"); CHECK(rows[1].strNode == "A"); CHECK(rows[2].strNode == "B"); CHECK(rows[3].strNode == "J");   // 20261103 ZJH 拓扑序、同层按名字
    CHECK(rows[0].strName == "S");                                   // 20261103 ZJH 第一列写工具名
    CHECK(rows[0].strResult == "—"); CHECK(rows[0].strTime == "—"); CHECK(rows[0].tone == ResultTone::Dim);   // 20261103 ZJH 没跑到
    CHECK(rows[1].strResult == "OK"); CHECK(rows[1].strTime == "1.2 ms"); CHECK(rows[1].tone == ResultTone::Ok);
    CHECK(rows[2].strResult == "未找到 · 没找到边"); CHECK(rows[2].strTime == "0.3 ms"); CHECK(rows[2].tone == ResultTone::Ng);   // 20261103 ZJH 原因只取第一行
    CHECK(rows[3].strResult == "超时"); CHECK(rows[3].tone == ResultTone::Warn);
    for (int i = 0; i < 4; ++i) CHECK_FALSE(rows[i].bStation);       // 20261103 ZJH 工具行
    const RecentRunRow& st = rows[4];                                // 20261103 ZJH 工位判定
    CHECK(st.bStation); CHECK(st.strNode.isEmpty()); CHECK(st.strName == "工位判定");
    CHECK(st.strResult == "NG · 2 个工具没过"); CHECK(st.tone == ResultTone::Ng);   // 20261103 ZJH 没找到 + 超时
    CHECK(st.strTime == "3.5 ms");                                   // 20261103 ZJH 合计 1234 + 250 + 2000 µs
}

TEST_CASE("S1a recent runs: all passed is OK, never run is 还没跑, skipped tools add no time") {
    QVector<NodeBrief> briefs;   // 20261103 ZJH 都合格；B 这一轮沿用上次（单跑了别的）
    for (const char* n : {"S", "A", "J"}) { NodeBrief x; x.strNode = QString::fromUtf8(n); x.bOk = true; x.nUs = 1000; briefs.push_back(x); }
    NodeBrief b; b.strNode = QStringLiteral("B"); b.bOk = true; b.nUs = 5000; b.status = quartz::abi::ToolStatus::Skipped;
    b.skipReason = SkipReason::OnlyOther; briefs.push_back(b);
    const QVector<RecentRunRow> rows = recentRunRows(diamond(), briefs, true);
    REQUIRE(rows.size() == 5);
    CHECK(rows[2].strResult == "沿用上次"); CHECK(rows[2].strTime == "—"); CHECK(rows[2].tone == ResultTone::Dim);
    CHECK(rows[4].strResult == "OK"); CHECK(rows[4].tone == ResultTone::Ok);
    CHECK(rows[4].strTime == "3.0 ms");                              // 20261103 ZJH 跳过的那 5 ms 不算
    // 20261103 ZJH 还没跑过：简报一概不看（各行「—」）、工位判定「还没跑」
    const QVector<RecentRunRow> rowsIdle = recentRunRows(diamond(), briefs, false);
    REQUIRE(rowsIdle.size() == 5);
    CHECK(rowsIdle[1].strResult == "—");
    CHECK(rowsIdle[4].strResult == "还没跑"); CHECK(rowsIdle[4].tone == ResultTone::Dim); CHECK(rowsIdle[4].strTime == "—");
    // 20261103 ZJH 空流程：只剩工位判定一行
    const QVector<RecentRunRow> rowsEmpty = recentRunRows(Flow{}, {}, false);
    REQUIRE(rowsEmpty.size() == 1);
    CHECK(rowsEmpty[0].bStation);
}
