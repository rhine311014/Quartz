// 20260914 ZJH M1-T7：画布草稿的撤销/重做命令——每条命令 do/undo 往返后模型 JSON **逐字相等**（含节点下标与边下标），
// 50 步随机编辑全部撤销回到起点、全部重做回到终点，load() 清栈。
// 为什么钉"逐字相等"而不是"集合相等"：Flow::predecessors 按 edges 出现顺序给前驱，双输入算子靠它分 A/B；
// 撤销把边追加到末尾而不是放回原位，A/B 就换了位，看着一切都在、跑出来全是错的
#include <doctest/doctest.h>
#include "FlowCanvasModel.h"
#include "FlowCommands.h"
#include "FlowReorder.h"   // 20260927 ZJH P4-R3：换位计划
#include "PluginHost.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QUndoStack>
using namespace quartz::ui;
using namespace quartz::vision;

namespace {
ToolRegistry& registry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { PluginHost host; host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry); s_bLoaded = true; }
    return s_registry;
}
QByteArray snap(const FlowCanvasModel& m) { return QJsonDocument(m.flow().toJson()).toJson(QJsonDocument::Compact); }
// 三节点一条链 A→B→C，外加 A→C（让 B 的删除/还原牵扯到"边下标不在末尾"）
void buildChain(FlowCanvasModel& m, QString* pA, QString* pB, QString* pC) {
    m.load(Flow{}, registry());
    *pA = m.addNode(QStringLiteral("ImageSource"), QStringLiteral("图像源"), 0, 0);
    *pB = m.addNode(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), 100, 0);
    *pC = m.addNode(QStringLiteral("Judge"), QStringLiteral("判定"), 200, 0);
    QString strErr;
    REQUIRE(m.connect(*pA, *pB, &strErr));
    REQUIRE(m.connect(*pB, *pC, &strErr));
    REQUIRE(m.connect(*pA, *pC, &strErr));
    m.undoStack()->clear();
}
}   // namespace

TEST_CASE("FlowCommands: 加节点 do/undo/redo 往返，重做得到同一个名字") {
    FlowCanvasModel m;
    m.load(Flow{}, registry());
    const QByteArray before = snap(m);
    auto* pCmd = new AddNodeCommand(m, QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), 10, 20);
    m.pushCommand(pCmd);
    CHECK(pCmd->nodeName() == "形状匹配");
    REQUIRE(m.flow().node(QStringLiteral("形状匹配")));
    m.undoStack()->undo();
    CHECK(snap(m) == before);
    m.undoStack()->redo();
    REQUIRE(m.flow().node(QStringLiteral("形状匹配")));
    CHECK(m.flow().node(QStringLiteral("形状匹配"))->dPosX == doctest::Approx(10));
    // 先做后记：画布已经 addNode 过，第一次 redo 不重做（节点数不翻倍）
    const QString strApplied = m.addNode(QStringLiteral("Judge"), QStringLiteral("判定"), 0, 0);
    m.pushCommand(new AddNodeCommand(m, QStringLiteral("Judge"), QStringLiteral("判定"), 0, 0, strApplied));
    CHECK(m.flow().nodes.size() == 2);
    m.undoStack()->undo();
    CHECK(m.flow().nodes.size() == 1);
    m.undoStack()->redo();
    REQUIRE(m.flow().nodes.size() == 2);
    CHECK(m.flow().nodes[1].strName == strApplied);
}

TEST_CASE("FlowCommands: 删中间节点——撤销后节点与三条边都回到原来的下标") {
    FlowCanvasModel m;
    QString a, b, c;
    buildChain(m, &a, &b, &c);
    const QByteArray before = snap(m);
    m.pushCommand(new RemoveNodeCommand(m, b));
    CHECK(m.flow().nodes.size() == 2);
    CHECK(m.flow().edges.size() == 1);   // 只剩 A→C
    m.undoStack()->undo();
    CHECK(snap(m) == before);            // 节点回到下标 1，A→B 回到 0、B→C 回到 1、A→C 仍在 2
    REQUIRE(m.flow().edges.size() == 3);
    CHECK(m.flow().edges[0].strTo == b);
    CHECK(m.flow().edges[1].strFrom == b);
    m.undoStack()->redo();
    CHECK(m.flow().nodes.size() == 2);
    m.undoStack()->undo();
    CHECK(snap(m) == before);
}

TEST_CASE("FlowCommands: 连线与断线——断掉下标 0 的边，撤销后它还在下标 0") {
    FlowCanvasModel m;
    QString a, b, c;
    buildChain(m, &a, &b, &c);
    const QByteArray before = snap(m);
    m.pushCommand(new DisconnectCommand(m, a, b));
    REQUIRE(m.flow().edges.size() == 2);
    CHECK(m.flow().edges[0].strFrom == b);
    m.undoStack()->undo();
    CHECK(snap(m) == before);
    // 连线：正常用法与先做后记
    m.pushCommand(new DisconnectCommand(m, a, c));
    m.pushCommand(new ConnectCommand(m, a, c));
    CHECK(m.flow().edges.size() == 3);
    m.undoStack()->undo();
    CHECK(m.flow().edges.size() == 2);
    m.undoStack()->undo();
    CHECK(snap(m) == before);
    QString strErr;
    REQUIRE(m.connect(c, a, &strErr) == false);   // 成环被拒：模型一字未改
    CHECK(snap(m) == before);
}

// 20260927 ZJH P4-R2：换位用的原位换边——新边落在旧边的下标上（不追加到末尾），撤销原样回来
TEST_CASE("P4-R2: ReplaceEdgeCommand 原位换边，撤销 / 重做往返") {
    FlowCanvasModel m;
    QString a, b, c;
    buildChain(m, &a, &b, &c);   // 边：a→b、b→c、a→c
    const QByteArray before = snap(m);
    m.pushCommand(new ReplaceEdgeCommand(m, FlowEdge{b, c}, FlowEdge{c, b}));
    REQUIRE(m.flow().edges.size() == 3);
    CHECK(m.flow().edges[1].strFrom == c);   // 还在下标 1
    CHECK(m.flow().edges[1].strTo == b);
    CHECK(m.flow().edges[2].strFrom == a);   // 后面的边没被挤动
    m.undoStack()->undo();
    CHECK(snap(m) == before);
    m.undoStack()->redo();
    CHECK(m.flow().edges[1].strFrom == c);
}

// 20260927 ZJH P4-R3：手写 / 外部导入的配方可能带重复边（fromJson / validate 都不去重）。换位计划里两条 图像源→卡尺 对应两条
// 图像源→形状匹配：第二对的新边已经有了——旧边照删、新边不重复放（原先判作废，多出一根线，还成了卡尺的首前驱，位姿基准跟错）
TEST_CASE("P4-R3: ReplaceEdgeCommand 遇到配方里的重复边——旧边照删、新边不重复放") {
    FlowCanvasModel m;
    Flow f;
    FlowNode src; src.strName = QStringLiteral("图像源"); src.strType = QStringLiteral("ImageSource");
    FlowNode cal; cal.strName = QStringLiteral("卡尺"); cal.strType = QStringLiteral("Caliper");
    FlowNode loc; loc.strName = QStringLiteral("形状匹配"); loc.strType = QStringLiteral("ShapeMatch");
    f.nodes << src << cal << loc;
    f.edges << FlowEdge{src.strName, cal.strName} << FlowEdge{src.strName, cal.strName} << FlowEdge{cal.strName, loc.strName};
    m.load(f, registry());
    ReorderPlan plan;
    REQUIRE(planSwapInChain(m.flow(), loc.strName, true, &plan, nullptr));
    REQUIRE(plan.vecRemove.size() == plan.vecAdd.size());
    // 与 FlowCanvas::reorderInChain 同样执行：一个宏里逐对原位替换
    m.undoStack()->beginMacro(QStringLiteral("上移"));
    for (qsizetype i = 0; i < plan.vecRemove.size(); ++i) m.pushCommand(new ReplaceEdgeCommand(m, plan.vecRemove[i], plan.vecAdd[i]));
    m.undoStack()->endMacro();
    CHECK(m.edgeIndex(src.strName, cal.strName) < 0);   // 两条旧边都没了
    CHECK(m.flow().edges.size() == 2);                  // 图像源→形状匹配、形状匹配→卡尺
    CHECK(m.flow().predecessors(cal.strName) == QStringList{loc.strName});
    m.undoStack()->undo();
    CHECK(m.edgeIndex(src.strName, cal.strName) >= 0);   // 撤销放回（重复的两条只回得来一条：restoreEdge 拒收重复，既有行为）
    CHECK(m.edgeIndex(loc.strName, cal.strName) < 0);
    CHECK(m.edgeIndex(cal.strName, loc.strName) >= 0);
}

TEST_CASE("FlowCommands: 改名往返——边的端点跟着改回来；先做后记同样成立") {
    FlowCanvasModel m;
    QString a, b, c;
    buildChain(m, &a, &b, &c);
    const QByteArray before = snap(m);
    m.pushCommand(new RenameNodeCommand(m, b, QStringLiteral("匹配2")));
    CHECK(m.flow().node(QStringLiteral("匹配2")));
    CHECK(m.flow().edges[0].strTo == "匹配2");
    m.undoStack()->undo();
    CHECK(snap(m) == before);
    QString strErr;
    REQUIRE(m.renameNode(b, QStringLiteral("匹配3"), &strErr));
    m.pushCommand(new RenameNodeCommand(m, b, QStringLiteral("匹配3"), true));
    CHECK(m.flow().node(QStringLiteral("匹配3")));
    m.undoStack()->undo();
    CHECK(snap(m) == before);
}

TEST_CASE("FlowCommands: 粘贴参数往返——撤销整份赋回，新带进来的键也被清掉") {
    FlowCanvasModel m;
    QString a, b, c;
    buildChain(m, &a, &b, &c);
    const QByteArray before = snap(m);
    quartz::abi::ParamSet ps;
    ps.set(QStringLiteral("minScore"), 0.77);
    ps.set(QStringLiteral("brandNewKey"), 42);
    m.pushCommand(new SetParamsCommand(m, b, ps));
    CHECK(m.flow().node(b)->params.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.77));
    CHECK(m.flow().node(b)->params.contains(QStringLiteral("brandNewKey")));
    m.undoStack()->undo();
    CHECK_FALSE(m.flow().node(b)->params.contains(QStringLiteral("brandNewKey")));
    CHECK(snap(m) == before);
    m.undoStack()->redo();
    CHECK(m.flow().node(b)->params.contains(QStringLiteral("brandNewKey")));
}

TEST_CASE("FlowCommands: 移动与自动布局往返") {
    FlowCanvasModel m;
    QString a, b, c;
    buildChain(m, &a, &b, &c);
    const QByteArray before = snap(m);
    m.pushCommand(new MoveNodeCommand(m, b, 100, 0, 300, 50));
    CHECK(m.flow().node(b)->dPosX == doctest::Approx(300));
    m.undoStack()->undo();
    CHECK(snap(m) == before);
    m.pushCommand(new AutoLayoutCommand(m));
    CHECK(snap(m) != before);   // 三个节点本来摆在一条线上，自动布局会分层
    m.undoStack()->undo();
    CHECK(snap(m) == before);
    // 先做后记的移动：画布拖完再记
    m.moveNode(b, 500, 500);
    const QByteArray moved = snap(m);
    m.pushCommand(new MoveNodeCommand(m, b, 100, 0, 500, 500, true));
    CHECK(snap(m) == moved);
    m.undoStack()->undo();
    CHECK(snap(m) == before);
    m.undoStack()->redo();
    CHECK(snap(m) == moved);
}

TEST_CASE("FlowCommands: 50 步混合编辑全部撤销回到起点、全部重做回到终点，load 清栈") {
    FlowCanvasModel m;
    QString a, b, c;
    buildChain(m, &a, &b, &c);
    const QByteArray start = snap(m);
    QStringList lstAdded;
    for (int i = 0; i < 50; ++i) {
        switch (i % 5) {
        case 0: { auto* p = new AddNodeCommand(m, QStringLiteral("ShapeMatch"), QStringLiteral("匹配"), i * 10.0, 0); m.pushCommand(p); lstAdded << p->nodeName(); break; }
        case 1: m.pushCommand(new MoveNodeCommand(m, lstAdded.last(), 0, 0, i * 3.0, i * 2.0)); break;
        case 2: m.pushCommand(new ConnectCommand(m, a, lstAdded.last())); break;
        case 3: m.pushCommand(new RenameNodeCommand(m, lstAdded.last(), lstAdded.last() + QStringLiteral("x"))); lstAdded.last() += QStringLiteral("x"); break;
        case 4: m.pushCommand(new RemoveNodeCommand(m, lstAdded.last())); break;
        }
    }
    CHECK(m.undoStack()->count() == 50);
    const QByteArray end = snap(m);
    while (m.undoStack()->canUndo()) m.undoStack()->undo();
    CHECK(snap(m) == start);
    while (m.undoStack()->canRedo()) m.undoStack()->redo();
    CHECK(snap(m) == end);
    m.load(Flow{}, registry());
    CHECK_FALSE(m.undoStack()->canUndo());
    CHECK(m.undoStack()->count() == 0);
}

TEST_CASE("FlowCommands: 模型的原位还原接口——重名拒绝、越界追加") {
    FlowCanvasModel m;
    QString a, b, c;
    buildChain(m, &a, &b, &c);
    FlowNode dup; dup.strName = a; dup.strType = QStringLiteral("Judge");
    CHECK_FALSE(m.restoreNode(dup, 0, {}));   // 名字已存在：拒绝，不产生两个同名节点
    CHECK(m.flow().nodes.size() == 3);
    FlowNode extra; extra.strName = QStringLiteral("尾巴"); extra.strType = QStringLiteral("Judge");
    CHECK(m.restoreNode(extra, 99, {}));      // 下标越界：追加到末尾
    CHECK(m.flow().nodes.last().strName == "尾巴");
    CHECK_FALSE(m.restoreEdge(FlowEdge{a, b}, 0));   // 已存在的边不重复放
    CHECK(m.flow().edges.size() == 3);
    CHECK(m.restoreEdge(FlowEdge{c, QStringLiteral("尾巴")}, 99));
    CHECK(m.flow().edges.last().strTo == "尾巴");
}

// 20260918 ZJH 用户 09-18 节点勾选：停用命令的 do/undo/redo 往返。与本文件其余用例同一判据——
// 模型 JSON **逐字相等**（enabled 键的有无也在里面），不是"看起来差不多"
TEST_CASE("FlowCommands 09-18: 停用/启用节点 do/undo/redo 往返，节点没了则命令作废") {
    FlowCanvasModel m;
    QString strA, strB, strC;
    buildChain(m, &strA, &strB, &strC);
    const QByteArray before = snap(m);

    m.pushCommand(new SetNodeEnabledCommand(m, strB, false));
    REQUIRE(m.flow().node(strB));
    CHECK_FALSE(m.flow().node(strB)->bEnabled);
    CHECK(snap(m) != before);                       // 停用确实进了 JSON（enabled: false）

    m.undoStack()->undo();
    CHECK(snap(m) == before);                       // 逐字回到起点：enabled 键被清掉，不是留着一个 true
    CHECK(m.flow().node(strB)->bEnabled);

    m.undoStack()->redo();
    CHECK_FALSE(m.flow().node(strB)->bEnabled);

    // 节点已经不在了：命令作废（setObsolete），不留一条永远失败的记录。
    // 20260918 ZJH 断言方式有讲究：**不能**在 push 之后再碰那个指针——QUndoStack::push 发现命令在 redo()
    // 里把自己置成 obsolete 就会当场 delete 它（Qt 5.9 起的行为），读它是 use-after-free（本用例第一版就这么崩的）。
    // 改判"栈里有没有多出一条命令"：作废的命令不会进栈，计数不变
    // 20260918 ZJH 这里**不能**先 undo 再 push：QUndoStack::push 会先把当前位置之后的命令（上一步 undo 让出来的
    // 那一条）整段丢掉，count 于是从 1 掉到 0，与"作废的命令没进栈"混在一起分不清。停在栈顶再 push，
    // count 不变才唯一对应"这条命令没被收进去"
    REQUIRE(m.removeNode(strB));
    const int nBeforeCount = m.undoStack()->count();
    m.pushCommand(new SetNodeEnabledCommand(m, strB, false));
    CHECK(m.undoStack()->count() == nBeforeCount);   // 没进栈：撤销历史里不会留一条点不动的死记录
}

namespace {
// 20260926 ZJH D1-A2：假方案——一张键值表，写入带一条跨键约束（lower ≤ upper），模拟 Solution::setParam 的整份校验拒绝
struct FakeLive {
    QHash<QString, QVariant> map;
    QVariant read(const QString& k) const { return map.value(k); }
    bool write(const QString& k, const QVariant& v, QString* pErr) {
        QHash<QString, QVariant> next = map;
        next.insert(k, v);
        if (next.contains(QStringLiteral("lower")) && next.contains(QStringLiteral("upper")) &&
            next.value(QStringLiteral("lower")).toDouble() > next.value(QStringLiteral("upper")).toDouble()) {
            if (pErr) *pErr = QStringLiteral("下限大于上限");
            return false;
        }
        map = next;
        return true;
    }
};
}

// 20260926 ZJH D1-A2：粘贴参数到已应用节点——逐键直写方案，被跨键约束拒的键等别的写完再试；撤销只还原仍是粘贴值的键
TEST_CASE("D1-A2: LiveParamsCommand 分轮写；撤销只还原仍是粘贴值的键；原先没有的键不动") {
    FakeLive live;
    live.map.insert(QStringLiteral("lower"), 1.0);
    live.map.insert(QStringLiteral("upper"), 5.0);
    quartz::abi::ParamSet paste;
    paste.set(QStringLiteral("lower"), 8.0);    // 先试 lower=8 > 旧 upper=5 → 第一轮被拒
    paste.set(QStringLiteral("upper"), 10.0);   // upper 写成后 lower 第二轮就过了
    paste.set(QStringLiteral("gain"), 2.0);     // 方案里原先没有的键
    LiveParamsCommand cmd(QStringLiteral("卡尺"), paste,
                          [&live](const QString& k) { return live.read(k); },
                          [&live](const QString& k, const QVariant& v, QString* pErr) { return live.write(k, v, pErr); });
    cmd.redo();
    CHECK(cmd.failedLines().isEmpty());
    CHECK(cmd.writtenKeys().size() == 3);
    CHECK(live.map.value(QStringLiteral("lower")).toDouble() == doctest::Approx(8.0));
    CHECK(live.map.value(QStringLiteral("upper")).toDouble() == doctest::Approx(10.0));
    // 之后面板把 upper 改成 12（后写者）
    live.map.insert(QStringLiteral("upper"), 12.0);
    cmd.undo();
    CHECK(live.map.value(QStringLiteral("lower")).toDouble() == doctest::Approx(1.0));    // 仍是粘贴值：还原
    CHECK(live.map.value(QStringLiteral("upper")).toDouble() == doctest::Approx(12.0));   // 被面板改过：不动
    CHECK(live.map.value(QStringLiteral("gain")).toDouble() == doctest::Approx(2.0));     // 原先没有：无从删，不动
    cmd.redo();   // 重做：以此刻为准再写一遍
    CHECK(live.map.value(QStringLiteral("upper")).toDouble() == doctest::Approx(10.0));
    cmd.undo();   // 这一次 upper 仍是粘贴值（12 是上一轮的「之前」已被重拍成 12）
    CHECK(live.map.value(QStringLiteral("upper")).toDouble() == doctest::Approx(12.0));
    CHECK(live.map.value(QStringLiteral("lower")).toDouble() == doctest::Approx(1.0));
}

// 20260926 ZJH D1-R1：值本来就是这个的键不写（否则审计一串「从 X 改成 X」、提示里的项数偏大）
TEST_CASE("D1-R1: LiveParamsCommand 值没变的键不写") {
    FakeLive live;
    live.map.insert(QStringLiteral("lower"), 1.0);
    live.map.insert(QStringLiteral("upper"), 5.0);
    int nWrites = 0;
    quartz::abi::ParamSet paste;
    paste.set(QStringLiteral("lower"), 1.0);    // 一样
    paste.set(QStringLiteral("upper"), 10.0);   // 不一样
    LiveParamsCommand cmd(QStringLiteral("卡尺"), paste,
                          [&live](const QString& k) { return live.read(k); },
                          [&live, &nWrites](const QString& k, const QVariant& v, QString* pErr) { ++nWrites; return live.write(k, v, pErr); });
    cmd.redo();
    CHECK(cmd.writtenKeys() == QStringList{QStringLiteral("upper")});
    CHECK(nWrites == 1);
}

// 20260926 ZJH D1-A2：约束始终满足不了的键如实报被拒，其余照写
TEST_CASE("D1-A2: LiveParamsCommand 写不进的键报被拒，其余照写") {
    FakeLive live;
    live.map.insert(QStringLiteral("lower"), 1.0);
    live.map.insert(QStringLiteral("upper"), 5.0);
    quartz::abi::ParamSet paste;
    paste.set(QStringLiteral("lower"), 9.0);   // 没有新 upper 配合：永远 > 5
    paste.set(QStringLiteral("gain"), 2.0);
    LiveParamsCommand cmd(QStringLiteral("卡尺"), paste,
                          [&live](const QString& k) { return live.read(k); },
                          [&live](const QString& k, const QVariant& v, QString* pErr) { return live.write(k, v, pErr); });
    cmd.redo();
    CHECK(cmd.writtenKeys() == QStringList{QStringLiteral("gain")});
    REQUIRE(cmd.failedLines().size() == 1);
    CHECK(cmd.failedLines().first().contains(QStringLiteral("下限大于上限")));
    CHECK(live.map.value(QStringLiteral("lower")).toDouble() == doctest::Approx(1.0));
}

// 20260927 ZJH D1-R5：重做 = 再粘一次，要过同一道核验。撤销后目标的上游在面板里被改掉（直写方案、重做栈不清），
// 重做不能把按原上游调的数值写进去；上游改回来之后再重做照常写
TEST_CASE("D1-R5: LiveParamsCommand 重做先核，不过就一个键都不写") {
    FakeLive live;
    live.map.insert(QStringLiteral("gain"), 1.0);
    quartz::abi::ParamSet paste;
    paste.set(QStringLiteral("gain"), 2.0);
    QString strGuard;   // 核验此刻的结论：空串 = 能粘
    LiveParamsCommand cmd(QStringLiteral("卡尺"), paste,
                          [&live](const QString& k) { return live.read(k); },
                          [&live](const QString& k, const QVariant& v, QString* pErr) { return live.write(k, v, pErr); });
    cmd.setGuard([&strGuard]() { return strGuard; });
    cmd.redo();
    CHECK(cmd.refusedReason().isEmpty());
    CHECK(live.map.value(QStringLiteral("gain")).toDouble() == doctest::Approx(2.0));
    cmd.undo();
    CHECK(live.map.value(QStringLiteral("gain")).toDouble() == doctest::Approx(1.0));
    strGuard = QStringLiteral("上游不同");   // 撤销之后面板把上游改了
    cmd.redo();
    CHECK(cmd.refusedReason() == QStringLiteral("上游不同"));
    CHECK(cmd.writtenKeys().isEmpty());
    CHECK(live.map.value(QStringLiteral("gain")).toDouble() == doctest::Approx(1.0));   // 没写
    live.map.insert(QStringLiteral("gain"), 3.0);   // 之后别处又改了一次
    cmd.undo();                                      // 被拦的那次重做无可还原：不能把 3 改回 1
    CHECK(live.map.value(QStringLiteral("gain")).toDouble() == doctest::Approx(3.0));
    strGuard.clear();                                // 上游改回来了
    cmd.redo();
    CHECK(cmd.refusedReason().isEmpty());
    CHECK(live.map.value(QStringLiteral("gain")).toDouble() == doctest::Approx(2.0));
}
