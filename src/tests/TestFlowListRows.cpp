// 20260914 ZJH M1-T7c：向导视图的行表——拓扑序、结果按名字合并、没跑到的节点没有结果、成环退回存放顺序、文字口径
#include <doctest/doctest.h>
#include "FlowListRows.h"
#include "SetupSideColumn.h"   // 20261103 ZJH S1a：整页右栏「最近一次」的行（recentRunRows）

#include <QPair>       // 20261104 ZJH S2：边表（起点, 终点）
#include <algorithm>   // 20261104 ZJH S2：std::max（最深缩进）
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

// ============================================================================
// 20261104 ZJH S2（设计 2026-11-03-quartz-field-layout-design §4 P1「左栏」，原型 flowList）：流程清单的行——类别、缩进、「并列」、上方那一行说法
// ============================================================================
namespace {
// 20261104 ZJH 按「名字:类型」与边表搭一份流程（存放顺序故意与拓扑序不同，看得出行表按拓扑排）
Flow s2Flow(const QStringList& lstNodes, const QVector<QPair<QString, QString>>& vecEdges) {
    Flow f;   // 20261104 ZJH 交回的流程
    for (const QString& s : lstNodes) {   // 20261104 ZJH 逐个节点
        FlowNode n;                                                // 20261104 ZJH 一个节点
        n.strName = s.section(QLatin1Char(':'), 0, 0);             // 20261104 ZJH 冒号前是名字
        n.strType = s.section(QLatin1Char(':'), 1, 1);             // 20261104 ZJH 冒号后是类型
        f.nodes.push_back(n);                                      // 20261104 ZJH 收下
    }
    for (const auto& e : vecEdges) f.edges.push_back({e.first, e.second});   // 20261104 ZJH 逐条连线
    return f;   // 20261104 ZJH 交回
}
// 20261104 ZJH 行表里按名字取一行（没有 = 空行，名字为空）
FlowListRow s2Row(const QVector<FlowListRow>& rows, const QString& strName) {
    for (const FlowListRow& r : rows) {   // 20261104 ZJH 逐行找
        if (r.strName == strName) return r;   // 20261104 ZJH 找到
    }
    return FlowListRow{};   // 20261104 ZJH 没有
}
// 20261104 ZJH 行表的名字顺序（看拓扑序）
QStringList s2Names(const QVector<FlowListRow>& rows) {
    QStringList lst;   // 20261104 ZJH 名字
    for (const FlowListRow& r : rows) lst << r.strName;   // 20261104 ZJH 逐行收
    return lst;   // 20261104 ZJH 交回
}
}   // namespace

TEST_CASE("S2 flow list rows: a single chain has no indent, no branch tag and no link line; the category comes from the tool catalog") {
    // 20261104 ZJH 图像源 → 轮廓匹配 → 卡尺 → 判定（存放顺序倒着放）
    const Flow f = s2Flow({QStringLiteral("判:Judge"), QStringLiteral("尺:Caliper"), QStringLiteral("配:ShapeMatch"), QStringLiteral("源:ImageSource")},
                          {{QStringLiteral("源"), QStringLiteral("配")}, {QStringLiteral("配"), QStringLiteral("尺")}, {QStringLiteral("尺"), QStringLiteral("判")}});
    const QVector<FlowListRow> rows = flowListRows(f, {});
    REQUIRE(rows.size() == 4);
    CHECK(s2Names(rows) == QStringList({QStringLiteral("源"), QStringLiteral("配"), QStringLiteral("尺"), QStringLiteral("判")}));   // 20261104 ZJH 拓扑序
    for (const FlowListRow& r : rows) {   // 20261104 ZJH 单链：一行都不缩进、不标并列、上方没有说法
        CHECK(r.nIndent == 0);
        CHECK_FALSE(r.bBranch);
        CHECK_FALSE(r.bMerge);
        CHECK(r.strLink.isEmpty());
    }
    CHECK(rows[0].strCategory == QStringLiteral("采集"));   // 20261104 ZJH 类别取 ToolCatalog::categoryName
    CHECK(rows[1].strCategory == QStringLiteral("匹配"));
    CHECK(rows[2].strCategory == QStringLiteral("测量"));
    CHECK(rows[3].strCategory == QStringLiteral("判定"));
    CHECK(rows[0].lstParents.isEmpty());                                   // 20261104 ZJH 第一个工具没有上游
    CHECK(rows[2].lstParents == QStringList({QStringLiteral("配")}));       // 20261104 ZJH 卡尺接在轮廓匹配后面
    // 20261104 ZJH 目录里没有的类型：类别退回「其它」（与工具库同一口径）
    const QVector<FlowListRow> rowsOther = flowListRows(s2Flow({QStringLiteral("X:NoSuchTool")}, {}), {});
    REQUIRE(rowsOther.size() == 1);
    CHECK(rowsOther[0].strCategory == QStringLiteral("其它"));
}

TEST_CASE("S2 flow list rows: one parent with two children indents the second child, tags it and says which tool it runs alongside") {
    // 20261104 ZJH 源 → A、源 → B（A、B 都接在源后面）
    const Flow f = s2Flow({QStringLiteral("B:Blob"), QStringLiteral("A:Caliper"), QStringLiteral("源:ImageSource")},
                          {{QStringLiteral("源"), QStringLiteral("A")}, {QStringLiteral("源"), QStringLiteral("B")}});
    const QVector<FlowListRow> rows = flowListRows(f, {});
    REQUIRE(rows.size() == 3);
    CHECK(s2Names(rows) == QStringList({QStringLiteral("源"), QStringLiteral("A"), QStringLiteral("B")}));
    const FlowListRow a = s2Row(rows, QStringLiteral("A"));   // 20261104 ZJH 第一个孩子：接着上一行，不缩进
    CHECK(a.nIndent == 0);
    CHECK_FALSE(a.bBranch);
    CHECK(a.strLink.isEmpty());
    const FlowListRow b = s2Row(rows, QStringLiteral("B"));   // 20261104 ZJH 第二个孩子：父节点不是上一行
    CHECK(b.bBranch);
    CHECK(b.nIndent == 1);
    CHECK(b.strSibling == QStringLiteral("A"));
    CHECK(b.strLink == QStringLiteral("和「A」并列，都接在「源」后面"));   // 20261104 ZJH 原型 flink 的说法
    // 20261104 ZJH 三个孩子：第三个说的是离它最近的那个兄弟
    const Flow f3 = s2Flow({QStringLiteral("C:Blob"), QStringLiteral("B:Blob"), QStringLiteral("A:Caliper"), QStringLiteral("源:ImageSource")},
                           {{QStringLiteral("源"), QStringLiteral("A")}, {QStringLiteral("源"), QStringLiteral("B")}, {QStringLiteral("源"), QStringLiteral("C")}});
    const FlowListRow c = s2Row(flowListRows(f3, {}), QStringLiteral("C"));
    CHECK(c.bBranch);
    CHECK(c.nIndent == 1);
    CHECK(c.strLink == QStringLiteral("和「B」并列，都接在「源」后面"));
}

TEST_CASE("S2 flow list rows: nested branches indent one more level; a branch row with no earlier sibling only says what it follows") {
    // 20261104 ZJH 源 → A、源 → B；B → B1、B → B2（第二级分支）
    const Flow f = s2Flow({QStringLiteral("B2:Blob"), QStringLiteral("B1:Blob"), QStringLiteral("B:Caliper"), QStringLiteral("A:Caliper"), QStringLiteral("源:ImageSource")},
                          {{QStringLiteral("源"), QStringLiteral("A")}, {QStringLiteral("源"), QStringLiteral("B")},
                           {QStringLiteral("B"), QStringLiteral("B1")}, {QStringLiteral("B"), QStringLiteral("B2")}});
    const QVector<FlowListRow> rows = flowListRows(f, {});
    REQUIRE(rows.size() == 5);
    CHECK(s2Names(rows) == QStringList({QStringLiteral("源"), QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("B1"), QStringLiteral("B2")}));
    CHECK(s2Row(rows, QStringLiteral("B")).nIndent == 1);                           // 20261104 ZJH 第一级分支
    const FlowListRow b1 = s2Row(rows, QStringLiteral("B1"));                       // 20261104 ZJH 接着 B 往下：跟 B 同一级、不另标
    CHECK(b1.nIndent == 1);
    CHECK_FALSE(b1.bBranch);
    CHECK(b1.strLink.isEmpty());
    const FlowListRow b2 = s2Row(rows, QStringLiteral("B2"));                       // 20261104 ZJH 第二级分支：再缩一级
    CHECK(b2.bBranch);
    CHECK(b2.nIndent == 2);
    CHECK(b2.strLink == QStringLiteral("和「B1」并列，都接在「B」后面"));
    // 20261104 ZJH 源 → A → C、源 → B：拓扑序 源、A、B、C——C 的父节点 A 不是上一行（B），但 A 没有排在前面的别的孩子
    const Flow g = s2Flow({QStringLiteral("C:Blob"), QStringLiteral("B:Blob"), QStringLiteral("A:Caliper"), QStringLiteral("源:ImageSource")},
                          {{QStringLiteral("源"), QStringLiteral("A")}, {QStringLiteral("A"), QStringLiteral("C")}, {QStringLiteral("源"), QStringLiteral("B")}});
    const QVector<FlowListRow> rowsG = flowListRows(g, {});
    CHECK(s2Names(rowsG) == QStringList({QStringLiteral("源"), QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")}));
    const FlowListRow c = s2Row(rowsG, QStringLiteral("C"));
    CHECK(c.bBranch);
    CHECK(c.nIndent == 1);
    CHECK(c.strSibling.isEmpty());
    CHECK(c.strLink == QStringLiteral("接在「A」后面"));   // 20261104 ZJH 不硬说「和 B 并列」（B 不接在 A 后面）
    // 20261104 ZJH 一级套一级套五层：缩进封顶 kFlowListMaxIndent，窄栏里名字还有地方
    QStringList lstNodes{QStringLiteral("R:ImageSource")};   // 20261104 ZJH 根
    QVector<QPair<QString, QString>> vecEdges;                // 20261104 ZJH 边
    QString strParent = QStringLiteral("R");                  // 20261104 ZJH 当前这一层的父
    for (int i = 0; i < 5; ++i) {                             // 20261104 ZJH 每层两个孩子 Lk0、Lk1，下一层接在 Lk1 后面
        const QString strA = QStringLiteral("L%1a").arg(i);   // 20261104 ZJH 先排的孩子
        const QString strB = QStringLiteral("L%1b").arg(i);   // 20261104 ZJH 后排的孩子（分支）
        lstNodes << strA + QStringLiteral(":Blob") << strB + QStringLiteral(":Blob");
        vecEdges.push_back({strParent, strA});
        vecEdges.push_back({strParent, strB});
        strParent = strB;                                     // 20261104 ZJH 下一层接在分支上
    }
    int nMaxIndent = 0;   // 20261104 ZJH 最深的缩进
    for (const FlowListRow& r : flowListRows(s2Flow(lstNodes, vecEdges), {})) nMaxIndent = std::max(nMaxIndent, r.nIndent);
    CHECK(nMaxIndent == kFlowListMaxIndent);
}

TEST_CASE("S2 flow list rows: a merge node (two parents) goes back to the outer level and names every parent; a cycle falls back to storage order without links") {
    const QVector<FlowListRow> rows = flowListRows(diamond(), {});   // 20261104 ZJH S → A、S → B、A → J、B → J
    REQUIRE(rows.size() == 4);
    const FlowListRow b = s2Row(rows, QStringLiteral("B"));
    CHECK(b.bBranch);
    CHECK(b.nIndent == 1);
    CHECK(b.strLink == QStringLiteral("和「A」并列，都接在「S」后面"));
    const FlowListRow j = s2Row(rows, QStringLiteral("J"));   // 20261104 ZJH 合流：两个父
    CHECK(j.bMerge);
    CHECK_FALSE(j.bBranch);
    CHECK(j.nIndent == 0);                                     // 20261104 ZJH 回到外面那一级（两个父里浅的那个）
    CHECK(j.lstParents == QStringList({QStringLiteral("A"), QStringLiteral("B")}));   // 20261104 ZJH 按清单顺序
    CHECK(j.strLink == QStringLiteral("汇合：接在「A」、「B」后面"));
    // 20261104 ZJH 成环（P ⇄ Q，外加 Q 自己连自己）：退回存放顺序，不崩、不说「接在谁后面」（父不在前面，说不清）
    Flow cyc = s2Flow({QStringLiteral("P:Blob"), QStringLiteral("Q:Blob")},
                      {{QStringLiteral("P"), QStringLiteral("Q")}, {QStringLiteral("Q"), QStringLiteral("P")}, {QStringLiteral("Q"), QStringLiteral("Q")}});
    const QVector<FlowListRow> rowsCyc = flowListRows(cyc, {});
    REQUIRE(rowsCyc.size() == 2);
    CHECK(s2Names(rowsCyc) == QStringList({QStringLiteral("P"), QStringLiteral("Q")}));
    for (const FlowListRow& r : rowsCyc) {
        CHECK(r.nIndent == 0);
        CHECK_FALSE(r.bBranch);
        CHECK_FALSE(r.bMerge);
        CHECK(r.strLink.isEmpty());
    }
    // 20261104 ZJH 连线指向不存在的节点：照旧不算父
    Flow dangling = s2Flow({QStringLiteral("A:Blob")}, {{QStringLiteral("无"), QStringLiteral("A")}});
    const QVector<FlowListRow> rowsDangling = flowListRows(dangling, {});
    REQUIRE(rowsDangling.size() == 1);
    CHECK(rowsDangling[0].lstParents.isEmpty());
    CHECK(rowsDangling[0].strLink.isEmpty());
}

TEST_CASE("S2 flow list rows: the one-line result adds the first line of the reason to rows that need attention") {
    FlowListRow r;                                          // 20261104 ZJH 一行
    CHECK(flowRowLineText(r) == QStringLiteral("—"));       // 20261104 ZJH 没跑到
    r.bHasResult = true;
    r.bOk = true;
    CHECK(flowRowLineText(r) == QStringLiteral("OK"));      // 20261104 ZJH 合格：就是结果词
    r.bOk = false;
    r.status = quartz::abi::ToolStatus::NotFound;
    r.strError = QStringLiteral("没找到边\n第二行不上屏");
    CHECK(flowRowLineText(r) == QStringLiteral("未找到 · 没找到边"));   // 20261104 ZJH 要人管：补上原因第一行
    r.status = quartz::abi::ToolStatus::Timeout;
    CHECK(flowRowLineText(r) == QStringLiteral("超时"));    // 20261104 ZJH 琥珀档不补（同「最近一次」口径）
    r.status = quartz::abi::ToolStatus::Ok;
    r.strError.clear();
    CHECK(flowRowLineText(r) == QStringLiteral("NG"));      // 20261104 ZJH 超差没有原因：只写 NG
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

// 20261104 ZJH P1 变异 M7（`!bHaveRun || nRan == 0` 去掉后半没被发现）：跑过了（bHaveRun 真），但这一轮一个工具都没跑到——
// 简报全对不上流程里的工具（改名 / 换工位后的旧简报）或一份都没有。工位判定照样写「还没跑」，不能因为「没有没过的」就写 OK
TEST_CASE("S1a recent runs: a run that reached no tool (briefs match no tool, or none at all) still says 还没跑 on the station row, never OK") {
    NodeBrief ghost;                                   // 20261104 ZJH 一条对不上任何工具的简报
    ghost.strNode = QStringLiteral("不在流程里");     // 20261104 ZJH 流程里没有这个名字
    ghost.bOk = true;                                  // 20261104 ZJH 合格（若被认进来就会凑成 OK）
    ghost.nUs = 1000;                                  // 20261104 ZJH 1 ms
    for (const QVector<NodeBrief>& vecBriefs : {QVector<NodeBrief>{ghost}, QVector<NodeBrief>{}}) {   // 20261104 ZJH 对不上 / 一份都没有
        const QVector<RecentRunRow> rows = recentRunRows(diamond(), vecBriefs, true);   // 20261104 ZJH 跑过了
        REQUIRE(rows.size() == 5);                     // 20261104 ZJH 4 个工具 + 工位判定
        for (int i = 0; i < 4; ++i) CHECK(rows[i].strResult == QStringLiteral("—"));   // 20261104 ZJH 各工具都没跑到
        CHECK(rows[4].bStation);
        CHECK(rows[4].strResult == QStringLiteral("还没跑"));   // 20261104 ZJH 不是「OK」
        CHECK(rows[4].tone == ResultTone::Dim);                // 20261104 ZJH 次要色（不是绿）
        CHECK(rows[4].strTime == QStringLiteral("—"));         // 20261104 ZJH 没有合计
    }
}
