// 20261025 ZJH P2-b 方案级撤销栈（设计 docs/superpowers/specs/2026-10-25-quartz-p2b-undo-design.md，摸底 2026-10-25-quartz-p2b-undo-survey.md）。
//
// 为什么非测不可：
//   · 栈跨工位活着：每一步记下是哪个工位推的，撤之前先切回去——记错（新命令落在已出栈命令的旧地址上、继承了它的工位）就会在错的工位上撤；
//   · 栈外的写入（PLC / 远程写参数、换型）不能被撤销悄悄撤掉：认得的方案对不上就清栈、说一句；
//   · 事后登记的快照命令撤销 / 重做后方案要逐字节回到改前 / 改后——而且只撤这一步自己改过的键：之后才同步进方案的编辑器草稿不能被一起撤掉
//     （整份还原会让草稿与方案对不上）；
//   · 还原要保留方案的回调（换型那种整对象赋值丢过 setFlowChanged）、保留此刻的工作区页签（Q17 D-b 页签不进栈）。
#include <doctest/doctest.h>
#include "FlowCanvasModel.h"     // 草稿模型改用会话的栈
#include "Solution.h"
#include "SolutionInterface.h"   // kWsTabsKey
#include "ToolRegistry.h"
#include "UndoSession.h"         // 被测
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QUndoCommand>

using namespace quartz;
using namespace quartz::ui;
using namespace quartz::vision;

namespace {

// 20261025 ZJH 两个检测工位「工位1」「工位2」，各一个图像源节点；工位1 的节点带两个参数
Solution twoStations() {
    Solution s = Solution::makeEmpty(QStringLiteral("产线"));
    s.stations << Solution::makeInspectionStation(QStringLiteral("工位1"), {QStringLiteral("C1")})
               << Solution::makeInspectionStation(QStringLiteral("工位2"), {QStringLiteral("C2")});
    s.stations[0].flow.nodes[0].params.set(QStringLiteral("k"), 1);
    s.stations[0].flow.nodes[0].params.set(QStringLiteral("j"), 10);
    s.clearDirty();
    return s;
}

// 20261025 ZJH 第 nSt 个工位第一个节点（直接改它 = 模拟一次已经写进方案的改参）
FlowNode& node0(Solution& s, int nSt) { return s.stations[nSt].flow.nodes[0]; }

// 20261025 ZJH 方案去掉页签之后的紧凑 JSON（同会话的口径）
QByteArray snap(const UndoSession& session) { return session.currentSnapshot(); }

// 20261025 ZJH 只记次数的命令（模拟编辑器草稿命令：不碰方案）
struct CountCmd : QUndoCommand {
    explicit CountCmd(int* pN, const QString& strText = QStringLiteral("草稿")) : QUndoCommand(strText), m_pN(pN) {}
    void redo() override { ++*m_pN; }
    void undo() override { --*m_pN; }
    int* m_pN;
};

// 20261025 ZJH 固定一个槽位分配的命令：前一条析构后下一条一定落在同一地址（把「地址复用」钉成确定可复现）
struct SlotCmd : QUndoCommand {
    SlotCmd() : QUndoCommand(QStringLiteral("槽位")) {}
    void redo() override {}
    void undo() override {}
    static void* operator new(size_t n) {
        if (!s_bUsed && n <= sizeof(s_buf)) { s_bUsed = true; return s_buf; }   // 20261025 ZJH 槽位空着：用它
        return ::operator new(n);
    }
    static void operator delete(void* p) {
        if (p == s_buf) { s_bUsed = false; return; }   // 20261025 ZJH 还回槽位
        ::operator delete(p);
    }
    alignas(std::max_align_t) static inline unsigned char s_buf[256] = {};
    static inline bool s_bUsed = false;
};

}   // namespace

TEST_CASE("P2-b UndoSession recordApplied: undo / redo bring the solution back byte for byte, hot-update fires, unchanged solution pushes nothing") {
    Solution sol = twoStations();
    QVector<QVariantMap> vecHot;   // 20261025 ZJH 热更新收到的
    sol.setParamsChanged([&vecHot](const QString& strSt, const QString& strNode, const QVariantMap& m) {
        QVariantMap mm = m;
        mm.insert(QStringLiteral("@"), strSt + QLatin1Char('/') + strNode);
        vecHot << mm;
    });
    UndoSession session(sol);
    CHECK_FALSE(session.recordApplied(QStringLiteral("没变")));   // 20261025 ZJH 方案没变：不压
    CHECK(session.stack()->count() == 0);
    const QByteArray baBefore = snap(session);
    node0(sol, 0).params.set(QStringLiteral("k"), 2);              // 20261025 ZJH 右栏面板写了
    const QByteArray baAfter = snap(session);
    REQUIRE(session.recordApplied(QStringLiteral("改 k")));
    CHECK(session.stack()->count() == 1);
    CHECK(session.undoText() == QStringLiteral("改 k"));
    CHECK(vecHot.isEmpty());   // 20261025 ZJH 推进栈那一下不重做（改动已经做了）
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK(strWhy.isEmpty());
    CHECK(snap(session) == baBefore);
    REQUIRE(vecHot.size() == 1);
    CHECK(vecHot[0].value(QStringLiteral("k")).toInt() == 1);
    CHECK(vecHot[0].value(QStringLiteral("@")).toString() == QStringLiteral("工位1/") + node0(sol, 0).strName);
    CHECK_FALSE(vecHot[0].contains(QStringLiteral("j")));   // 20261025 ZJH 只热更新这一步改过的键
    CHECK(sol.isDirty());
    REQUIRE(session.redo(&strWhy));
    CHECK(snap(session) == baAfter);
    REQUIRE(vecHot.size() == 2);
    CHECK(vecHot[1].value(QStringLiteral("k")).toInt() == 2);
    CHECK(session.undo(nullptr));   // 20261025 ZJH 来回再撤一次也成
    CHECK(snap(session) == baBefore);
}

TEST_CASE("P2-b UndoSession: a snapshot step only reverts its own keys — a later synced draft change (params or topology) survives the undo") {
    Solution sol = twoStations();
    UndoSession session(sol);
    bool bStructural = true;   // 20261025 ZJH 还原后宿主收到的
    int nAfter = 0;
    session.setAfterRestoreFn([&](bool b, QString*) { bStructural = b; ++nAfter; return true; });
    node0(sol, 0).params.set(QStringLiteral("k"), 2);
    REQUIRE(session.recordApplied(QStringLiteral("改 k")));
    // 20261025 ZJH 之后编辑器草稿同步进方案：工位2 加了个节点、工位1 的 j 改了（编辑器同步完会认一次）
    FlowNode nExtra = node0(sol, 1);
    nExtra.strName = QStringLiteral("草稿新节点");
    sol.stations[1].flow.nodes << nExtra;
    node0(sol, 0).params.set(QStringLiteral("j"), 11);
    session.acknowledge();
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK(nAfter == 1);
    CHECK_FALSE(bStructural);   // 20261025 ZJH 这一步只改了参数
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 1);    // 20261025 ZJH 撤了自己那个键
    CHECK(node0(sol, 0).params.value(QStringLiteral("j")).toInt() == 11);   // 20261025 ZJH 草稿的改动留着
    CHECK(sol.stations[1].flow.nodes.size() == 2);                          // 20261025 ZJH 草稿加的节点留着
    REQUIRE(session.redo(&strWhy));
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 2);
    CHECK(node0(sol, 0).params.value(QStringLiteral("j")).toInt() == 11);
}

TEST_CASE("P2-b UndoSession: a write outside the stack clears it before the next undo — refused with the reason, nothing reverted, cleared() said once") {
    Solution sol = twoStations();
    UndoSession session(sol);
    QSignalSpy spyCleared(&session, &UndoSession::cleared);
    node0(sol, 0).params.set(QStringLiteral("k"), 2);
    REQUIRE(session.recordApplied(QStringLiteral("改 k")));
    node0(sol, 0).params.set(QStringLiteral("j"), 99);   // 20261025 ZJH PLC 经开放项写的（不进栈）
    QString strWhy;
    CHECK_FALSE(session.undo(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("撤销记录之外")));
    CHECK(session.stack()->count() == 0);
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 2);    // 20261025 ZJH 没撤
    CHECK(node0(sol, 0).params.value(QStringLiteral("j")).toInt() == 99);   // 20261025 ZJH 别人写的留着
    CHECK(spyCleared.count() == 1);
    // 20261025 ZJH 清过之后从此刻重新认：再改一次能撤
    node0(sol, 0).params.set(QStringLiteral("k"), 3);
    REQUIRE(session.recordApplied(QStringLiteral("改 k")));
    REQUIRE(session.undo(&strWhy));
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 2);
    // 20261025 ZJH checkUntouched 单独问：没动过 = 真、不清
    CHECK(session.checkUntouched());
    CHECK(session.stack()->count() == 1);
    CHECK(spyCleared.count() == 1);
    // 20261025 ZJH 空栈时清栈不说话（没东西可作废）
    session.clear(QString());
    session.clear(QStringLiteral("理由"));
    CHECK(spyCleared.count() == 1);
}

TEST_CASE("P2-b UndoSession: workspace tabs are not on the stack — changing them is not an outside write and an undo keeps the current tabs") {
    Solution sol = twoStations();
    UndoSession session(sol);
    node0(sol, 0).params.set(QStringLiteral("k"), 2);
    REQUIRE(session.recordApplied(QStringLiteral("改 k")));
    node0(sol, 0).extra.insert(QLatin1String(kWsTabsKey), QJsonArray{QStringLiteral("页签A")});   // 20261025 ZJH 之后加了个页签
    CHECK(session.checkUntouched());
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 1);
    CHECK(node0(sol, 0).extra.value(QLatin1String(kWsTabsKey)).toArray() == QJsonArray{QStringLiteral("页签A")});
}

TEST_CASE("P2-b UndoSession: a structural step replaces the whole solution in place — callbacks and current tabs survive, the host is told it was structural") {
    Solution sol = twoStations();
    int nHot = 0;   // 20261025 ZJH 热更新次数（回调还在不在）
    sol.setParamsChanged([&nHot](const QString&, const QString&, const QVariantMap&) { ++nHot; });
    UndoSession session(sol);
    bool bStructural = false;
    session.setAfterRestoreFn([&](bool b, QString*) { bStructural = b; return true; });
    const QByteArray baBefore = snap(session);
    sol.stations << Solution::makeInspectionStation(QStringLiteral("工位3"), {QStringLiteral("C1")});   // 20261025 ZJH 加了工位（b2 起这样登记）
    REQUIRE(session.recordApplied(QStringLiteral("加工位")));
    node0(sol, 0).extra.insert(QLatin1String(kWsTabsKey), QJsonArray{QStringLiteral("页签B")});
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK(bStructural);
    CHECK(sol.stations.size() == 2);
    CHECK(snap(session) == baBefore);
    CHECK(node0(sol, 0).extra.value(QLatin1String(kWsTabsKey)).toArray() == QJsonArray{QStringLiteral("页签B")});
    REQUIRE(session.redo(&strWhy));   // 20261025 ZJH 重做：工位又加回来（目标多一个工位也是结构）
    CHECK(bStructural);
    CHECK(sol.stations.size() == 3);
    REQUIRE(session.undo(&strWhy));
    CHECK(sol.stations.size() == 2);
    // 20261025 ZJH 回调还在：再改一次参数、撤销，热更新照样收到
    node0(sol, 0).params.set(QStringLiteral("k"), 5);
    REQUIRE(session.recordApplied(QStringLiteral("改 k")));
    REQUIRE(session.undo(&strWhy));
    CHECK_FALSE(bStructural);
    CHECK(nHot == 1);
    // 20261025 ZJH 这一步删掉一个参数键：撤销是把键加回来（热更新做得到，只差参数）；重做那一下删键才算结构（热更新删不掉运行器里的键）
    node0(sol, 0).params = abi::ParamSet();
    node0(sol, 0).params.set(QStringLiteral("j"), 10);
    REQUIRE(session.recordApplied(QStringLiteral("删键")));
    REQUIRE(session.undo(&strWhy));
    CHECK_FALSE(bStructural);
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 1);
    REQUIRE(session.redo(&strWhy));
    CHECK(bStructural);
    CHECK_FALSE(node0(sol, 0).params.contains(QStringLiteral("k")));
    // 20261025 ZJH 只改了工位的相机（节点、参数键都没动）也是结构：整份换回去
    sol.stations[1].lstCameras << QStringLiteral("C1");
    REQUIRE(session.recordApplied(QStringLiteral("改相机")));
    REQUIRE(session.undo(&strWhy));
    CHECK(bStructural);
    CHECK(sol.stations[1].lstCameras == QStringList{QStringLiteral("C2")});
    REQUIRE(session.redo(&strWhy));
    CHECK(sol.stations[1].lstCameras == (QStringList{QStringLiteral("C2"), QStringLiteral("C1")}));
}

TEST_CASE("P2-b UndoSession: each step remembers its station, undo goes back to it first; a step whose station cannot be reached is refused and stays") {
    Solution sol = twoStations();
    UndoSession session(sol);
    QString strCur = QStringLiteral("工位1");   // 20261025 ZJH 编辑器此刻的工位
    QStringList lstEnsured;                     // 20261025 ZJH 会话要求切去的工位
    bool bEnsureOk = true;
    session.setCurrentStationFn([&strCur] { return strCur; });
    session.setEnsureStationFn([&](const QString& st, QString* pWhy) {
        lstEnsured << st;
        if (!bEnsureOk) { if (pWhy) *pWhy = QStringLiteral("切不过去"); return false; }
        strCur = st;
        return true;
    });
    int n = 0;
    auto* pX = new CountCmd(&n);
    session.stack()->push(pX);
    strCur = QStringLiteral("工位2");
    auto* pY = new CountCmd(&n);
    session.stack()->push(pY);
    CHECK(session.stationOf(pX) == QStringLiteral("工位1"));
    CHECK(session.stationOf(pY) == QStringLiteral("工位2"));
    strCur = QStringLiteral("工位1");   // 20261025 ZJH 用户切回了工位1
    QString strWhy;
    REQUIRE(session.undo(&strWhy));     // 20261025 ZJH 撤 Y：先回工位2
    CHECK(lstEnsured == QStringList{QStringLiteral("工位2")});
    CHECK(n == 1);
    bEnsureOk = false;
    CHECK_FALSE(session.undo(&strWhy));   // 20261025 ZJH 撤 X 要回工位1，回不去：不撤
    CHECK(strWhy == QStringLiteral("切不过去"));
    CHECK(n == 1);
    CHECK(session.stack()->index() == 1);
    bEnsureOk = true;
    // 20261025 ZJH 推一条新的：重做尾巴（Y）出栈，旁表里它那条要清掉；之后再推的命令（可能落在 Y 的旧地址上）认自己的工位
    strCur = QStringLiteral("工位3");
    auto* pZ = new CountCmd(&n);
    session.stack()->push(pZ);
    CHECK(session.taggedCount() == 2);   // 20261025 ZJH X、Z
    strCur = QStringLiteral("工位4");
    auto* pW = new CountCmd(&n);
    session.stack()->push(pW);
    CHECK(session.stationOf(pW) == QStringLiteral("工位4"));
    CHECK(session.taggedCount() == 3);
    session.clear(QString());
    CHECK(session.taggedCount() == 0);
}

TEST_CASE("P2-b UndoSession: a redo tail dropped without a signal (an obsolete push) does not hand its station to a new command at the same address") {
    Solution sol = twoStations();
    UndoSession session(sol);
    QString strCur = QStringLiteral("工位A");
    session.setCurrentStationFn([&strCur] { return strCur; });
    session.setEnsureStationFn([&strCur](const QString& st, QString*) { strCur = st; return true; });
    int n = 0;
    session.stack()->push(new CountCmd(&n));
    strCur = QStringLiteral("工位B");
    auto* pY = new SlotCmd();
    const void* pYAddr = pY;
    session.stack()->push(pY);
    CHECK(session.stationOf(pY) == QStringLiteral("工位B"));
    QString strWhy;
    REQUIRE(session.undo(&strWhy));   // 20261025 ZJH Y 退到重做区
    auto* pNop = new QUndoCommand();  // 20261025 ZJH 编辑器 dropRedoTail 那一手：推一条作废命令，栈删掉 Y、不发信号
    pNop->setObsolete(true);
    session.stack()->push(pNop);
    CHECK(session.stack()->count() == 1);
    strCur = QStringLiteral("工位C");
    auto* pW = new SlotCmd();         // 20261025 ZJH 落在 Y 的旧地址上
    REQUIRE(static_cast<const void*>(pW) == pYAddr);
    session.stack()->push(pW);
    CHECK(session.stationOf(pW) == QStringLiteral("工位C"));   // 20261025 ZJH 认自己推的那一刻的工位，不继承 Y 的
    CHECK(session.taggedCount() == 2);
    // 20261025 ZJH 编辑器自己直接撤一条（失败的宏撤回）：栈顶回到老命令，老命令的工位不被改成此刻的
    strCur = QStringLiteral("工位D");
    session.stack()->undo();
    CHECK(session.stationOf(session.stack()->command(0)) == QStringLiteral("工位A"));
}

TEST_CASE("P2-b UndoSession: a clear requested while the step's command runs waits until the step is done; a clear while switching station refuses the step") {
    Solution sol = twoStations();
    UndoSession session(sol);
    QSignalSpy spyCleared(&session, &UndoSession::cleared);
    // 20261025 ZJH ① 还原后宿主重铺时丢了草稿、要清栈（在 QUndoStack::undo 执行那一条命令的途中）：这一步照做完，之后清、原因当告警
    bool bClearInRestore = true;
    session.setAfterRestoreFn([&](bool, QString*) {
        if (bClearInRestore) session.clear(QStringLiteral("重铺丢了草稿"));
        return true;
    });
    node0(sol, 0).params.set(QStringLiteral("k"), 2);
    REQUIRE(session.recordApplied(QStringLiteral("改 k")));
    node0(sol, 0).params.set(QStringLiteral("j"), 20);
    REQUIRE(session.recordApplied(QStringLiteral("改 j")));
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK(strWhy == QStringLiteral("重铺丢了草稿"));
    CHECK(node0(sol, 0).params.value(QStringLiteral("j")).toInt() == 10);   // 20261025 ZJH 这一步做完了
    CHECK(session.stack()->count() == 0);                                     // 20261025 ZJH 之后清了
    CHECK(spyCleared.count() == 1);
    CHECK(session.checkUntouched());                                          // 20261025 ZJH 从此刻重新认
    // 20261025 ZJH 外层的忙标志没被清栈写坏：之后推的命令照常记工位
    bClearInRestore = false;
    QString strCur = QStringLiteral("工位2");
    session.setCurrentStationFn([&strCur] { return strCur; });
    int n = 0;
    auto* pCmd = new CountCmd(&n);
    session.stack()->push(pCmd);
    CHECK(session.stationOf(pCmd) == QStringLiteral("工位2"));
    // 20261025 ZJH ② 切工位途中栈被清（用户在「丢弃 / 应用 / 取消」里选了丢弃那边的草稿）：不撤、说清栈的原因
    strCur = QStringLiteral("工位1");
    session.setEnsureStationFn([&session](const QString&, QString*) {
        session.clear(QStringLiteral("切工位丢了草稿"));
        return true;
    });
    CHECK_FALSE(session.undo(&strWhy));
    CHECK(strWhy == QStringLiteral("切工位丢了草稿"));
    CHECK(n == 1);   // 20261025 ZJH 那条命令没被撤（它已经随栈清掉了）
    CHECK(session.stack()->count() == 0);
}

TEST_CASE("P2-b UndoSession: at the 200-step limit the oldest step drops out and its station entry with it") {
    Solution sol = twoStations();
    UndoSession session(sol);
    int nSeq = 0;
    session.setCurrentStationFn([&nSeq] { return QStringLiteral("工位%1").arg(nSeq); });
    int n = 0;
    for (nSeq = 0; nSeq < 205; ++nSeq) session.stack()->push(new CountCmd(&n));
    CHECK(session.stack()->count() == 200);
    CHECK(session.taggedCount() == 200);
    CHECK(session.stationOf(session.stack()->command(0)) == QStringLiteral("工位5"));     // 20261025 ZJH 最老的 5 条挤掉了
    CHECK(session.stationOf(session.stack()->command(199)) == QStringLiteral("工位204"));
}

TEST_CASE("P2-b UndoSession: a params step skips nodes / stations no longer in the solution and falls back to per-key callbacks") {
    Solution sol = twoStations();
    QStringList lstHot;   // 20261025 ZJH 逐键回调收到的「节点/键=值」
    sol.setParamChanged([&lstHot](const QString&, const QString& strNode, const QString& strKey, const QVariant& v) {
        lstHot << strNode + QLatin1Char('/') + strKey + QLatin1Char('=') + v.toString();
    });
    node0(sol, 1).params.set(QStringLiteral("m"), 1);   // 20261025 ZJH 工位2 的键先有旧值（新加的键撤回去 = 删键，那算结构）
    UndoSession session(sol);
    bool bStructural = true;
    session.setAfterRestoreFn([&bStructural](bool b, QString*) { bStructural = b; return true; });
    node0(sol, 0).params.set(QStringLiteral("k"), 2);
    node0(sol, 1).params.set(QStringLiteral("m"), 3);
    REQUIRE(session.recordApplied(QStringLiteral("两处改参")));
    // 20261025 ZJH 之后（草稿同步进来）工位2 整个删了
    const QString strNode0 = node0(sol, 0).strName;
    sol.stations.removeAt(1);
    session.acknowledge();
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK_FALSE(bStructural);
    CHECK(sol.stations.size() == 1);   // 20261025 ZJH 删了的工位不回来
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 1);
    CHECK(lstHot == QStringList{strNode0 + QStringLiteral("/k=1")});   // 20261025 ZJH 批量回调没接：逐键回调
    // 20261025 ZJH 节点删了（工位还在）同样跳过
    REQUIRE(session.redo(&strWhy));
    sol.stations[0].flow.nodes.clear();
    session.acknowledge();
    REQUIRE(session.undo(&strWhy));
    CHECK(sol.stations[0].flow.nodes.isEmpty());
}

TEST_CASE("P2-b UndoSession: the gate refuses with its reason and nothing moves; no step to undo / redo is refused too") {
    Solution sol = twoStations();
    UndoSession session(sol);
    QString strWhy;
    CHECK_FALSE(session.undo(&strWhy));
    CHECK(strWhy == QStringLiteral("没有可撤销的操作"));
    CHECK_FALSE(session.redo(&strWhy));
    CHECK(strWhy == QStringLiteral("没有可重做的操作"));
    bool bOpen = false;
    int nSettle = 0;   // 20261025 ZJH 撤前后各叫一次编辑器把同步做掉
    session.setGateFn([&bOpen](QString* pWhy) { if (!bOpen && pWhy) *pWhy = QStringLiteral("生产态"); return bOpen; });
    session.setSettleFn([&nSettle] { ++nSettle; });
    node0(sol, 0).params.set(QStringLiteral("k"), 2);
    REQUIRE(session.recordApplied(QStringLiteral("改 k")));
    CHECK_FALSE(session.undo(&strWhy));
    CHECK(strWhy == QStringLiteral("生产态"));
    CHECK(nSettle == 0);
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 2);
    CHECK(session.stack()->index() == 1);
    bOpen = true;
    REQUIRE(session.undo(&strWhy));
    CHECK(nSettle == 2);
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 1);
}

TEST_CASE("P2-b UndoSession: the same key within 1 s merges into one step, a merge back to the start drops the step, other keys or later pushes do not merge") {
    Solution sol = twoStations();
    UndoSession session(sol);
    qint64 nMs = 0;   // 20261025 ZJH 假钟
    session.setClockFn([&nMs] { return nMs; });
    const QByteArray baStart = snap(session);
    node0(sol, 0).params.set(QStringLiteral("k"), 2);
    REQUIRE(session.recordApplied(QStringLiteral("改 k=2"), QStringLiteral("工位1/n/k")));
    nMs = 600;
    node0(sol, 0).params.set(QStringLiteral("k"), 3);
    REQUIRE(session.recordApplied(QStringLiteral("改 k=3"), QStringLiteral("工位1/n/k")));
    CHECK(session.stack()->count() == 1);   // 20261025 ZJH 合成一条
    CHECK(session.undoText() == QStringLiteral("改 k=3"));
    nMs = 1200;   // 20261025 ZJH 距上一次 600 ms：还在拖，继续合
    node0(sol, 0).params.set(QStringLiteral("k"), 4);
    REQUIRE(session.recordApplied(QStringLiteral("改 k=4"), QStringLiteral("工位1/n/k")));
    CHECK(session.stack()->count() == 1);
    nMs = 2300;   // 20261025 ZJH 停手 1.1 s：新的一步
    node0(sol, 0).params.set(QStringLiteral("k"), 5);
    REQUIRE(session.recordApplied(QStringLiteral("改 k=5"), QStringLiteral("工位1/n/k")));
    CHECK(session.stack()->count() == 2);
    nMs = 2400;   // 20261025 ZJH 别的键：不合
    node0(sol, 0).params.set(QStringLiteral("j"), 20);
    REQUIRE(session.recordApplied(QStringLiteral("改 j"), QStringLiteral("工位1/n/j")));
    CHECK(session.stack()->count() == 3);
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    REQUIRE(session.undo(&strWhy));
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 4);
    REQUIRE(session.undo(&strWhy));
    CHECK(snap(session) == baStart);   // 20261025 ZJH 合过的那一步一下回到最初
    // 20261025 ZJH 改回去了：合完改前 = 改后，这一步没了
    session.clear(QString());
    nMs = 10000;
    node0(sol, 0).params.set(QStringLiteral("k"), 7);
    REQUIRE(session.recordApplied(QStringLiteral("改 k=7"), QStringLiteral("工位1/n/k")));
    nMs = 10300;
    node0(sol, 0).params.set(QStringLiteral("k"), 1);
    REQUIRE(session.recordApplied(QStringLiteral("改 k=1"), QStringLiteral("工位1/n/k")));
    CHECK(session.stack()->count() == 0);
    CHECK_FALSE(session.canUndo());
    // 20261025 ZJH 没给合并键：不合
    nMs = 20000;
    node0(sol, 0).params.set(QStringLiteral("k"), 8);
    REQUIRE(session.recordApplied(QStringLiteral("a")));
    nMs = 20100;
    node0(sol, 0).params.set(QStringLiteral("k"), 9);
    REQUIRE(session.recordApplied(QStringLiteral("b")));
    CHECK(session.stack()->count() == 2);
}

TEST_CASE("P2-b FlowCanvasModel on the session stack: commands land there, load() keeps them, detaching goes back to its own stack") {
    Solution sol = twoStations();
    UndoSession session(sol);
    ToolRegistry registry;
    FlowCanvasModel model;
    model.load(Flow{}, registry);
    CHECK(model.usesOwnUndoStack());
    model.setUndoStack(session.stack());
    CHECK_FALSE(model.usesOwnUndoStack());
    int n = 0;
    model.pushCommand(new CountCmd(&n));
    CHECK(session.stack()->count() == 1);
    CHECK(model.undoStack() == session.stack());
    model.load(Flow{}, registry);   // 20261025 ZJH 换工位重载草稿：会话的栈不清
    CHECK(session.stack()->count() == 1);
    model.setUndoStack(nullptr);
    CHECK(model.usesOwnUndoStack());
    model.pushCommand(new CountCmd(&n));
    CHECK(model.undoStack()->count() == 1);
    model.load(Flow{}, registry);   // 20261025 ZJH 自己那份照旧整栈作废
    CHECK(model.undoStack()->count() == 0);
    CHECK(session.stack()->count() == 1);
}

TEST_CASE("P2-b UndoSession: same-key steps do not merge across an editor sync in between; a restore warning comes back once and is not carried to the next step") {
    Solution sol = twoStations();
    UndoSession session(sol);
    qint64 nMs = 0;   // 20261025 ZJH 假钟
    session.setClockFn([&nMs] { return nMs; });
    node0(sol, 0).params.set(QStringLiteral("k"), 2);
    REQUIRE(session.recordApplied(QStringLiteral("改 k=2"), QStringLiteral("K")));
    node0(sol, 0).params.set(QStringLiteral("j"), 11);   // 20261025 ZJH 中间编辑器草稿同步进来（同步完认一次）
    session.acknowledge();
    nMs = 300;
    node0(sol, 0).params.set(QStringLiteral("k"), 3);
    REQUIRE(session.recordApplied(QStringLiteral("改 k=3"), QStringLiteral("K")));
    CHECK(session.stack()->count() == 2);   // 20261025 ZJH 隔着一次同步：不合
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 2);
    REQUIRE(session.undo(&strWhy));
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 1);
    CHECK(node0(sol, 0).params.value(QStringLiteral("j")).toInt() == 11);
    // 20261025 ZJH 还原后宿主重装没成：撤成了（交回真），原因交出来；下一步没告警就是空
    bool bFail = true;
    session.setAfterRestoreFn([&bFail](bool, QString* pWhy) {
        if (!bFail) return true;
        if (pWhy) *pWhy = QStringLiteral("重装没成");
        return false;
    });
    REQUIRE(session.redo(&strWhy));
    CHECK(strWhy == QStringLiteral("重装没成"));
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 2);
    bFail = false;
    REQUIRE(session.redo(&strWhy));
    CHECK(strWhy.isEmpty());
}

TEST_CASE("P2-b UndoSession: node extra keys changed by the step (the recipe-unset mark) follow it; extra keys changed later stay") {
    Solution sol = twoStations();
    node0(sol, 0).extra.insert(QStringLiteral("recipeUnset"), true);   // 20261025 ZJH 本配方尚未设定这个节点
    node0(sol, 0).extra.insert(QStringLiteral("note"), QStringLiteral("原"));   // 20261025 ZJH 这一步之前就有、这一步没碰
    UndoSession session(sol);
    node0(sol, 0).params.set(QStringLiteral("k"), 2);                    // 20261025 ZJH 改了参数：标记随之去掉
    node0(sol, 0).extra.remove(QStringLiteral("recipeUnset"));
    REQUIRE(session.recordApplied(QStringLiteral("改 k")));
    node0(sol, 0).extra.insert(QStringLiteral("note"), QStringLiteral("草稿"));   // 20261025 ZJH 之后同步进来的
    session.acknowledge();
    bool bStructural = true;
    session.setAfterRestoreFn([&bStructural](bool b, QString*) { bStructural = b; return true; });
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK_FALSE(bStructural);
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 1);
    CHECK(node0(sol, 0).extra.value(QStringLiteral("recipeUnset")).toBool());
    CHECK(node0(sol, 0).extra.value(QStringLiteral("note")).toString() == QStringLiteral("草稿"));
    REQUIRE(session.redo(&strWhy));
    CHECK_FALSE(node0(sol, 0).extra.contains(QStringLiteral("recipeUnset")));
    CHECK(node0(sol, 0).extra.value(QStringLiteral("note")).toString() == QStringLiteral("草稿"));
}
