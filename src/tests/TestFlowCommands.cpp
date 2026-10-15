// 20260914 ZJH M1-T7：画布草稿的撤销/重做命令——每条命令 do/undo 往返后模型 JSON **逐字相等**（含节点下标与边下标），
// 50 步随机编辑全部撤销回到起点、全部重做回到终点，load() 清栈。
// 为什么钉"逐字相等"而不是"集合相等"：Flow::predecessors 按 edges 出现顺序给前驱，双输入算子靠它分 A/B；
// 撤销把边追加到末尾而不是放回原位，A/B 就换了位，看着一切都在、跑出来全是错的
#include <doctest/doctest.h>
#include "FlowCanvasModel.h"
#include "FlowCommands.h"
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

// 20260927 ZJH P4-R4：宏里的子命令作废了不会被移出宏，宏撤销照样倒序调它的 undo——作废的那一次 undo 必须什么都不动
//（原先拿 -1 下标把旧边追加到边表末尾，改掉汇合节点的首前驱）
TEST_CASE("P4-R4: ReplaceEdgeCommand 在宏里作废——撤销时一条边都不动") {
    FlowCanvasModel m;
    QString a, b, c;
    buildChain(m, &a, &b, &c);   // 边：a→b、b→c、a→c
    // push 时就作废的子命令 Qt 当场删掉、不进宏；要在**之后的重做**里作废才留在宏里——照这个时序造
    m.undoStack()->beginMacro(QStringLiteral("换位"));
    m.pushCommand(new ReplaceEdgeCommand(m, FlowEdge{b, c}, FlowEdge{c, b}));   // 第一次：正常换
    m.undoStack()->endMacro();
    m.undoStack()->undo();                 // 换回 b→c
    REQUIRE(m.disconnect(b, c));           // 栈外把旧边删掉（模拟下一次重做时旧边不在）
    m.undoStack()->redo();                 // 子命令找不到 b→c：作废，但仍在宏里
    const QByteArray afterRedo = snap(m);
    m.undoStack()->undo();                 // 宏撤销照样倒序调子命令的 undo
    CHECK(snap(m) == afterRedo);           // 一条边都没动（原先拿 -1 下标把 b→c 追加到末尾）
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

// 20261015 ZJH Q13c-T3：直写方案的开放命令（读写经宿主的函数，这里用假的）——重做写进、撤销写回；之后被别处改过的撤销不动（后写者胜）；
// 写回被拒留原样并说原因；重做被拒什么都不写、撤销无可还原
TEST_CASE("Q13c-T3 LiveExposesCommand: redo writes and undo restores; a later edit elsewhere wins; a refused write-back or redo changes nothing and says why") {
    QVector<ExposeItem> vecStore;   // 20261015 ZJH 「方案里」那个节点的一组
    bool bRefuse = false;           // 20261015 ZJH 写函数此刻拒不拒
    auto fnRead = [&vecStore]() { return vecStore; };
    auto fnWrite = [&vecStore, &bRefuse](const QVector<ExposeItem>& vec, QString* pErr) {
        if (bRefuse) {   // 20261015 ZJH 拒：一个字不写
            if (pErr) *pErr = QStringLiteral("撞名");
            return false;
        }
        vecStore = vec;
        return true;
    };
    ExposeItem a;   // 20261015 ZJH 要开放的一项
    a.eKind = ExposeKind::Result;
    a.strRef = QStringLiteral("ok");
    a.strName = QStringLiteral("找到");
    a.eType = ExposeType::Bool;
    QUndoStack stack;
    stack.push(new LiveExposesCommand(QStringLiteral("开放结果「找到」"), {a}, fnRead, fnWrite));
    const auto* pCmd = static_cast<const LiveExposesCommand*>(stack.command(0));
    REQUIRE(vecStore.size() == 1);
    CHECK(pCmd->refusedReason().isEmpty());
    CHECK(stack.undoText() == QStringLiteral("开放结果「找到」"));
    stack.undo();                        // 20261015 ZJH 撤销：写回空组
    CHECK(vecStore.isEmpty());
    CHECK(pCmd->undoRefusedReason().isEmpty());
    stack.redo();
    REQUIRE(vecStore.size() == 1);
    ExposeItem b = a;                    // 20261015 ZJH 之后在别处改了名
    b.strName = QStringLiteral("找到2");
    vecStore = {b};
    stack.undo();                        // 20261015 ZJH 后写者胜：不动
    REQUIRE(vecStore.size() == 1);
    CHECK(vecStore[0].strName == QStringLiteral("找到2"));
    CHECK_FALSE(pCmd->undoRefusedReason().isEmpty());
    vecStore.clear();
    stack.redo();                        // 20261015 ZJH 再重做：以此刻（空组）为「写之前」
    REQUIRE(vecStore.size() == 1);
    bRefuse = true;                      // 20261015 ZJH 写回被拒：留原样、说原因
    stack.undo();
    CHECK(vecStore.size() == 1);
    CHECK(pCmd->undoRefusedReason() == QStringLiteral("撞名"));
    vecStore.clear();
    stack.redo();                        // 20261015 ZJH 重做被拒：什么都不写
    CHECK(vecStore.isEmpty());
    CHECK(pCmd->refusedReason() == QStringLiteral("撞名"));
    bRefuse = false;
    stack.undo();                        // 20261015 ZJH 无可还原
    CHECK(vecStore.isEmpty());
}

// 20261015 ZJH Q13c-T3：写之前不是空组时撤销写回的是那一组（重做重拍「写之前」）；数写函数调了几次——被拒的重做之后的撤销、后写者胜的撤销都不写
TEST_CASE("Q13c-T3 LiveExposesCommand keeps the items that were there before and does not write when there is nothing to restore") {
    ExposeItem x;   // 20261015 ZJH 节点上本来就有的一项
    x.eKind = ExposeKind::Param;
    x.strRef = QStringLiteral("gain");
    x.strName = QStringLiteral("增益");
    x.eType = ExposeType::Real;
    ExposeItem a;   // 20261015 ZJH 要加的一项
    a.eKind = ExposeKind::Result;
    a.strRef = QStringLiteral("ok");
    a.strName = QStringLiteral("找到");
    a.eType = ExposeType::Bool;
    QVector<ExposeItem> vecStore{x};   // 20261015 ZJH 「方案里」那个节点的一组
    bool bRefuse = false;              // 20261015 ZJH 写函数此刻拒不拒
    int nWrites = 0;                   // 20261015 ZJH 写函数被调了几次（拒的也算）
    auto fnRead = [&vecStore]() { return vecStore; };
    auto fnWrite = [&vecStore, &bRefuse, &nWrites](const QVector<ExposeItem>& vec, QString* pErr) {
        ++nWrites;
        if (bRefuse) {
            if (pErr) *pErr = QStringLiteral("撞位");
            return false;
        }
        vecStore = vec;
        return true;
    };
    QUndoStack stack;
    stack.push(new LiveExposesCommand(QStringLiteral("开放结果「找到」"), {x, a}, fnRead, fnWrite));
    REQUIRE(vecStore.size() == 2);
    stack.undo();                              // 20261015 ZJH 写回原来的一组（不是空组）
    REQUIRE(vecStore.size() == 1);
    CHECK(vecStore[0].strName == QStringLiteral("增益"));
    x.strName = QStringLiteral("增益改");      // 20261015 ZJH 撤销之后别处改了它
    vecStore = {x};
    stack.redo();                              // 20261015 ZJH 重做重拍「写之前」= 改过的那一组
    stack.undo();
    REQUIRE(vecStore.size() == 1);
    CHECK(vecStore[0].strName == QStringLiteral("增益改"));
    const int nBefore = nWrites;
    bRefuse = true;
    stack.redo();                              // 20261015 ZJH 被拒：调了一次写，什么都没写
    CHECK(nWrites == nBefore + 1);
    bRefuse = false;
    stack.undo();                              // 20261015 ZJH 被拒的重做之后：无可还原，不调写
    CHECK(nWrites == nBefore + 1);
    stack.redo();                              // 20261015 ZJH 写成
    vecStore = {a};                            // 20261015 ZJH 之后被别处改过
    const int nBefore2 = nWrites;
    stack.undo();                              // 20261015 ZJH 后写者胜：不调写
    CHECK(nWrites == nBefore2);
}

// 20261015 ZJH Q13c 评审 V24 / V25 / V27：重做写成之后上一次的拒绝原因清掉；撤销写回成了清掉上一次没写回的原因；写函数拒了却没给原因 = 缺省原因（不当成功）
TEST_CASE("Q13c review LiveExposesCommand: reasons are cleared once things succeed, and a refusal without a reason still counts as refused") {
    QVector<ExposeItem> vecStore;   // 20261015 ZJH 「方案里」那个节点的一组
    bool bRefuse = false;           // 20261015 ZJH 写函数此刻拒不拒
    bool bSilent = false;           // 20261015 ZJH 拒的时候给不给原因
    auto fnRead = [&vecStore]() { return vecStore; };
    auto fnWrite = [&vecStore, &bRefuse, &bSilent](const QVector<ExposeItem>& vec, QString* pErr) {
        if (bRefuse) {
            if (pErr && !bSilent) *pErr = QStringLiteral("撞名");
            return false;
        }
        vecStore = vec;
        return true;
    };
    ExposeItem a;
    a.eKind = ExposeKind::Result;
    a.strRef = QStringLiteral("ok");
    a.strName = QStringLiteral("找到");
    a.eType = ExposeType::Bool;
    QUndoStack stack;
    bRefuse = true;
    bSilent = true;
    stack.push(new LiveExposesCommand(QStringLiteral("开放"), {a}, fnRead, fnWrite));   // 20261015 ZJH 拒了且没给原因
    const auto* pCmd = static_cast<const LiveExposesCommand*>(stack.command(0));
    CHECK_FALSE(pCmd->refusedReason().isEmpty());                                         // 20261015 ZJH 缺省原因
    stack.undo();
    CHECK_FALSE(pCmd->undoRefusedReason().isEmpty());                                     // 20261015 ZJH 没写成：没有可撤回的（B-M4）
    bRefuse = false;
    stack.redo();                                                                         // 20261015 ZJH 这回写成
    CHECK(pCmd->refusedReason().isEmpty());
    REQUIRE(vecStore.size() == 1);
    stack.undo();                                                                         // 20261015 ZJH 写回成了
    CHECK(pCmd->undoRefusedReason().isEmpty());
    CHECK(vecStore.isEmpty());
}
