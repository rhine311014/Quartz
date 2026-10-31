// 20261025 ZJH P2-b3b 通讯插件实例的撤 / 重做（设计 docs/superpowers/specs/2026-10-25-quartz-p2b-undo-design.md「b3 细则」）。
//
// 为什么非测不可：
//   · 通讯实例在整机文件里、不在方案里——方案快照盖不住，撤 / 重做全靠这几条反向动作；改错了 PLC / MES 连到的就是错的地址；
//   · 删了再加回来必须是原编号、原配置、原来的开机启动（日志、审计、外部系统认编号），原来在跑的要再起；
//   · 别处（导入配置、另一处界面）改过之后再撤，不能把别人的改动悄悄盖掉——核对宿主此刻是不是这一步该在的样子，不是就拒。
#include <doctest/doctest.h>
#include "CommUndo.h"   // 被测

#include <QJsonObject>
#include <QMap>

using namespace quartz::ui;

namespace {

// 20261025 ZJH 假宿主：编号 → 实例；起过几次
struct FakeComm {
    QMap<int, CommUiInstance> map;
    int nStarts = 0;          // 20261025 ZJH fnStart 叫过几次
    bool bStartFails = false;  // 20261025 ZJH 起不来
    bool bRestoreFails = false;   // 20261025 ZJH 加回被宿主拒（重名之类）
};

CommHooks hooksOf(FakeComm* p) {
    CommHooks h;
    h.fnInstances = [p] { return QVector<CommUiInstance>(p->map.cbegin(), p->map.cend()); };
    h.fnUpdate = [p](const CommUiInstance& inst, QString* pErr) {   // 20261025 ZJH 只换配置项（开机启动、运行态留着，同真钩子）
        if (!p->map.contains(inst.nId)) {
            if (pErr) *pErr = QStringLiteral("no such");
            return false;
        }
        CommUiInstance& c = p->map[inst.nId];
        c.strName = inst.strName;
        c.nAccess = inst.nAccess;
        c.strLogLevel = inst.strLogLevel;
        c.objParams = inst.objParams;
        return true;
    };
    h.fnRemove = [p](int nId, QString*) { return p->map.remove(nId) > 0; };
    h.fnRestore = [p](const CommUiInstance& inst, QString* pErr) {   // 20261025 ZJH 原编号加回、停着
        if (p->bRestoreFails) {
            if (pErr) *pErr = QStringLiteral("name taken");
            return false;
        }
        if (p->map.contains(inst.nId)) {
            if (pErr) *pErr = QStringLiteral("taken");
            return false;
        }
        CommUiInstance c = inst;
        c.eState = CommUiState::Stopped;
        p->map.insert(inst.nId, c);
        return true;
    };
    h.fnStart = [p](int nId, QString* pErr) {
        ++p->nStarts;
        if (p->bStartFails) {
            if (pErr) *pErr = QStringLiteral("peer down");
            return false;
        }
        p->map[nId].eState = CommUiState::Running;
        p->map[nId].bEnabled = true;
        return true;
    };
    return h;
}

CommUiInstance mqtt(int nId, const QString& strName, int nPort) {
    CommUiInstance i;
    i.nId = nId;
    i.strPlugin = QStringLiteral("mqtt");
    i.strName = strName;
    i.objParams = QJsonObject{{QStringLiteral("port"), nPort}};
    return i;
}

}   // namespace

TEST_CASE("P2-b3b commUpdateStep: undo puts the old config back, redo the new one; a change made elsewhere since is refused and left alone") {
    FakeComm fake;
    const CommHooks hooks = hooksOf(&fake);
    const CommUiInstance before = mqtt(1, QStringLiteral("产线"), 1883);
    CommUiInstance after = mqtt(1, QStringLiteral("产线 MQTT"), 2000);
    after.bEnabled = true;   // 20261025 ZJH 开机启动不算配置（比较不看）
    fake.map.insert(1, after);
    const CommUndoStep s = commUpdateStep(hooks, before, after);
    CHECK(s.strText.contains(QStringLiteral("产线 MQTT")));
    QString strWhy;
    REQUIRE(s.fnUndo(&strWhy));
    CHECK(fake.map[1].strName == QStringLiteral("产线"));
    CHECK(fake.map[1].objParams.value(QStringLiteral("port")).toInt() == 1883);
    CHECK(fake.map[1].bEnabled);   // 20261025 ZJH 开机启动没动
    REQUIRE(s.fnRedo(&strWhy));
    CHECK(fake.map[1].objParams.value(QStringLiteral("port")).toInt() == 2000);
    // 20261025 ZJH 别处又改了端口：撤销拒、说是哪个实例，宿主不动
    fake.map[1].objParams[QStringLiteral("port")] = 2100;
    CHECK_FALSE(s.fnUndo(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("产线")));
    CHECK(fake.map[1].objParams.value(QStringLiteral("port")).toInt() == 2100);
    // 20261025 ZJH 被删了：同样拒
    fake.map.remove(1);
    CHECK_FALSE(s.fnUndo(&strWhy));
    CHECK(fake.map.isEmpty());
    // 20261025 ZJH 同编号换成了别的插件：不认
    CommUiInstance other = after;
    other.strPlugin = QStringLiteral("tcp");
    fake.map.insert(1, other);
    CHECK_FALSE(s.fnUndo(&strWhy));
}

TEST_CASE("P2-b3b commAddStep: undo removes the added instance, redo puts it back with the same number and config; a taken number is refused") {
    FakeComm fake;
    const CommHooks hooks = hooksOf(&fake);
    const CommUiInstance added = mqtt(3, QStringLiteral("mqtt 3"), 1883);
    fake.map.insert(3, added);
    const CommUndoStep s = commAddStep(hooks, added);
    QString strWhy;
    REQUIRE(s.fnUndo(&strWhy));
    CHECK_FALSE(fake.map.contains(3));
    REQUIRE(s.fnRedo(&strWhy));
    REQUIRE(fake.map.contains(3));
    CHECK(commSameConfig(fake.map[3], added));
    CHECK(fake.map[3].eState == CommUiState::Stopped);
    CHECK(fake.nStarts == 0);   // 20261025 ZJH 加的时候停着：不起
    // 20261025 ZJH 撤之后别处用了 3 号：重做拒（说编号和占着的是谁），占着的不动
    REQUIRE(s.fnUndo(&strWhy));
    fake.map.insert(3, mqtt(3, QStringLiteral("别人的"), 9000));
    CHECK_FALSE(s.fnRedo(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("编号 3")));   // 20261025 ZJH 评审 7：只查「3」会被「mqtt 3」满足
    CHECK(strWhy.contains(QStringLiteral("别人的")));
    CHECK(fake.map[3].strName == QStringLiteral("别人的"));
    // 20261025 ZJH 加上之后被改过名：撤销（删）拒——不删一个已经不是它的实例
    fake.map[3] = added;
    fake.map[3].strName = QStringLiteral("改过名");
    CHECK_FALSE(s.fnUndo(&strWhy));
    CHECK(fake.map.contains(3));
}

TEST_CASE("P2-b3b commRemoveStep: undo puts the instance back with its boot flag and starts it if it was running (a failed start is a warning); redo removes it again") {
    FakeComm fake;
    const CommHooks hooks = hooksOf(&fake);
    CommUiInstance removed = mqtt(2, QStringLiteral("MES"), 502);
    removed.bEnabled = true;
    removed.eState = CommUiState::Running;
    const CommUndoStep s = commRemoveStep(hooks, removed);   // 20261025 ZJH 已经删了：宿主里没有
    QString strWhy;
    REQUIRE(s.fnUndo(&strWhy));
    CHECK(strWhy.isEmpty());
    REQUIRE(fake.map.contains(2));
    CHECK(fake.map[2].bEnabled);
    CHECK(fake.map[2].eState == CommUiState::Running);
    CHECK(fake.nStarts == 1);
    REQUIRE(s.fnRedo(&strWhy));
    CHECK_FALSE(fake.map.contains(2));
    // 20261025 ZJH 起不来：配置照样回来，交回真、告警说起不来
    fake.bStartFails = true;
    REQUIRE(s.fnUndo(&strWhy));
    CHECK(fake.map.contains(2));
    CHECK(strWhy.contains(QStringLiteral("peer down")));
    // 20261025 ZJH 变异 C16：宿主拒了加回（重名）——没做成、原因照交，也不去起
    fake.map.clear();
    fake.bStartFails = false;
    fake.nStarts = 0;
    fake.bRestoreFails = true;
    CHECK_FALSE(s.fnUndo(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("name taken")));
    CHECK(fake.map.isEmpty());
    CHECK(fake.nStarts == 0);
    fake.bRestoreFails = false;
    // 20261025 ZJH 原来停着的：加回来不起
    fake.map.clear();
    fake.nStarts = 0;
    CommUiInstance stopped = mqtt(4, QStringLiteral("备用"), 1);
    const CommUndoStep s2 = commRemoveStep(hooks, stopped);
    REQUIRE(s2.fnUndo(&strWhy));
    CHECK(fake.nStarts == 0);
    // 20261025 ZJH 没接钩子：做不了、说原因
    CommHooks none;
    const CommUndoStep s3 = commRemoveStep(none, stopped);
    CHECK_FALSE(s3.fnUndo(&strWhy));
    CHECK_FALSE(strWhy.isEmpty());
}

TEST_CASE("P2-b3b commSameConfig compares plugin, name, access, log level and params only; commFindInstance finds by number") {
    CommUiInstance a = mqtt(1, QStringLiteral("x"), 1);
    CommUiInstance b = a;
    b.eState = CommUiState::Running;
    b.bEnabled = true;
    b.nQueued = 5;
    CHECK(commSameConfig(a, b));   // 20261025 ZJH 运行态、开机启动不比
    b.strLogLevel = QStringLiteral("debug");
    CHECK_FALSE(commSameConfig(a, b));
    b = a;
    b.nAccess = kCommUiControl;
    CHECK_FALSE(commSameConfig(a, b));
    b = a;
    b.strPlugin = QStringLiteral("tcp");
    CHECK_FALSE(commSameConfig(a, b));
    FakeComm fake;
    fake.map.insert(7, mqtt(7, QStringLiteral("七"), 7));
    CommUiInstance found;
    CHECK(commFindInstance(hooksOf(&fake), 7, &found));
    CHECK(found.strName == QStringLiteral("七"));
    CHECK_FALSE(commFindInstance(hooksOf(&fake), 8, &found));
    CHECK_FALSE(commFindInstance(CommHooks{}, 7, &found));
}

// 20261025 ZJH 评审 1：宿主存的是收拾过的（缺的键补缺省）——改前是读盘原样时，撤完再重做、再撤都要过得去
TEST_CASE("P2-b3b comm steps follow what the host settled on: a host that fills a missing key still lets undo, redo and undo again through (update, remove, add)") {
    FakeComm fake;
    CommHooks hooks = hooksOf(&fake);
    const auto fnTidy = [&fake](int nId) {   // 20261025 ZJH 假宿主的收拾：缺 qos 补 1
        if (fake.map.contains(nId) && !fake.map[nId].objParams.contains(QStringLiteral("qos"))) fake.map[nId].objParams[QStringLiteral("qos")] = 1;
    };
    const CommHooks plain = hooks;
    hooks.fnUpdate = [plain, fnTidy](const CommUiInstance& inst, QString* pErr) {
        const bool bOk = plain.fnUpdate(inst, pErr);
        fnTidy(inst.nId);
        return bOk;
    };
    hooks.fnRestore = [plain, fnTidy](const CommUiInstance& inst, QString* pErr) {
        const bool bOk = plain.fnRestore(inst, pErr);
        fnTidy(inst.nId);
        return bOk;
    };
    // 20261025 ZJH 改：改前读盘原样没有 qos，改后宿主收拾过（有 qos）
    const CommUiInstance before = mqtt(1, QStringLiteral("a"), 1883);
    CommUiInstance after = before;
    after.objParams[QStringLiteral("port")] = 2000;
    after.objParams[QStringLiteral("qos")] = 1;
    fake.map.insert(1, after);
    const CommUndoStep s = commUpdateStep(hooks, before, after);
    QString strWhy;
    REQUIRE(s.fnUndo(&strWhy));
    CHECK(fake.map[1].objParams.value(QStringLiteral("port")).toInt() == 1883);
    REQUIRE(s.fnRedo(&strWhy));   // 20261025 ZJH 宿主此刻是收拾过的改前（多了 qos）：照样认得
    CHECK(fake.map[1].objParams.value(QStringLiteral("port")).toInt() == 2000);
    REQUIRE(s.fnUndo(&strWhy));
    CHECK(fake.map[1].objParams.value(QStringLiteral("port")).toInt() == 1883);
    // 20261025 ZJH 删：删之前读盘原样没有 qos，加回来宿主补上——再重做（删）照样认得
    fake.map.clear();
    const CommUndoStep r = commRemoveStep(hooks, mqtt(2, QStringLiteral("b"), 1));
    REQUIRE(r.fnUndo(&strWhy));
    CHECK(fake.map[2].objParams.contains(QStringLiteral("qos")));
    REQUIRE(r.fnRedo(&strWhy));
    CHECK_FALSE(fake.map.contains(2));
    // 20261025 ZJH 加：重做加回时宿主补上，再撤（删）照样认得
    const CommUndoStep a = commAddStep(hooks, mqtt(3, QStringLiteral("c"), 1));
    REQUIRE(a.fnRedo(&strWhy));
    REQUIRE(a.fnUndo(&strWhy));
    CHECK_FALSE(fake.map.contains(3));
}

// 20261025 ZJH 评审 6：含控制的实例撤销删除后又起来——告警说外部系统又能控制产线
TEST_CASE("P2-b3b undoing the removal of a running instance with control access warns that the outside system has control again") {
    FakeComm fake;
    const CommHooks hooks = hooksOf(&fake);
    CommUiInstance removed = mqtt(5, QStringLiteral("MES 控制"), 1);
    removed.nAccess = kCommUiMonitor | kCommUiControl;
    removed.eState = CommUiState::Running;
    QString strWhy;
    REQUIRE(commRemoveStep(hooks, removed).fnUndo(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("控制")));
    removed.nId = 6;
    removed.nAccess = kCommUiMonitor;   // 20261025 ZJH 只监视：不说
    strWhy.clear();
    REQUIRE(commRemoveStep(hooks, removed).fnUndo(&strWhy));
    CHECK(strWhy.isEmpty());
}
