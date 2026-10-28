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
#include <QFile>             // 20261025 ZJH P2-b2：文件快照
#include <QTemporaryDir>      // 20261025 ZJH P2-b2：文件快照的临时目录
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

// ============================================================================
// 20261025 ZJH P2-b2：结构快照步按工位粒度、文件快照、反向命令、对齐
// ============================================================================

namespace {
QStringList stationNames(const Solution& s) {   // 20261025 ZJH 工位名（看顺序）
    QStringList lst;
    for (const StationDef& d : s.stations) lst << d.strName;
    return lst;
}
void writeBytes(const QString& strPath, const QByteArray& ba) {   // 20261025 ZJH 写文件
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(ba);
}
QByteArray readBytes(const QString& strPath) {   // 20261025 ZJH 读文件（没有 = 空）
    QFile f(strPath);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
}   // namespace

TEST_CASE("P2-b2 UndoSession: a structural step only touches its own stations and top-level parts — an unrecorded change on another station and in another part survives; a removed station goes back to its place") {
    Solution sol = twoStations();
    sol.stations << Solution::makeInspectionStation(QStringLiteral("工位3"), {QStringLiteral("C1")});
    UndoSession session(sol);
    bool bStructural = false;
    session.setAfterRestoreFn([&bStructural](bool b, QString*) { bStructural = b; return true; });
    session.setCurrentStationFn([] { return QStringLiteral("工位2"); });   // 20261025 ZJH 编辑器在工位2（结构步也不该认它）
    // 20261025 ZJH 这一步：删掉排第一的工位1
    const QByteArray baBefore = session.stepSnapshot();
    sol.stations.removeAt(0);
    REQUIRE(session.recordStep(QStringLiteral("删除工位「工位1」"), baBefore));
    CHECK(session.stationOf(session.stack()->command(0)).isEmpty());   // 20261025 ZJH 结构动作不认工位
    // 20261025 ZJH 之后没进栈的改动（被认得的方案吞进去了）：工位3 的参数、相机段里多一台
    sol.stations[1].flow.nodes[0].params.set(QStringLiteral("q"), 5);
    sol.cameras.insert(QStringLiteral("C9"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Sim")}});
    session.acknowledge();
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK(bStructural);
    CHECK(stationNames(sol) == (QStringList{QStringLiteral("工位1"), QStringLiteral("工位2"), QStringLiteral("工位3")}));   // 20261025 ZJH 放回原位
    CHECK(sol.stations[2].flow.nodes[0].params.value(QStringLiteral("q")).toInt() == 5);   // 20261025 ZJH 别的工位不动
    CHECK(sol.cameras.contains(QStringLiteral("C9")));                                     // 20261025 ZJH 这一步没碰的顶层段不动
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 1);                  // 20261025 ZJH 放回来的就是删之前那份
    REQUIRE(session.redo(&strWhy));
    CHECK(stationNames(sol) == (QStringList{QStringLiteral("工位2"), QStringLiteral("工位3")}));
    CHECK(sol.stations[1].flow.nodes[0].params.value(QStringLiteral("q")).toInt() == 5);
    // 20261025 ZJH 这一步改的顶层段跟着走（加了相机 C7），别的相机不动
    const QByteArray baBefore2 = session.stepSnapshot();
    sol.cameras.insert(QStringLiteral("C7"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Sim")}});
    sol.stations << Solution::makeInspectionStation(QStringLiteral("工位4"), {QStringLiteral("C7")});
    REQUIRE(session.recordStep(QStringLiteral("加工位「工位4」"), baBefore2));
    REQUIRE(session.undo(&strWhy));
    CHECK_FALSE(sol.cameras.contains(QStringLiteral("C7")));
    CHECK(sol.cameras.contains(QStringLiteral("C9")));
    CHECK(stationNames(sol) == (QStringList{QStringLiteral("工位2"), QStringLiteral("工位3")}));
    REQUIRE(session.redo(&strWhy));
    CHECK(stationNames(sol) == (QStringList{QStringLiteral("工位2"), QStringLiteral("工位3"), QStringLiteral("工位4")}));   // 20261025 ZJH 加的按 to 里的位置插回
    CHECK(sol.cameras.contains(QStringLiteral("C7")));
    // 20261025 ZJH 什么都没变：不压
    CHECK_FALSE(session.recordStep(QStringLiteral("空"), session.stepSnapshot()));
}

TEST_CASE("P2-b2 UndoSession: a step's files go back byte for byte on undo (a file that was not there is removed again) and forward on redo; unchanged files are not kept") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strA = dir.filePath(QStringLiteral("a.recipe.json"));   // 20261025 ZJH 改了
    const QString strB = dir.filePath(QStringLiteral("b.recipe.json"));   // 20261025 ZJH 没变
    const QString strC = dir.filePath(QStringLiteral("c.recipe.json"));   // 20261025 ZJH 原来没有、新建的
    const QString strD = dir.filePath(QStringLiteral("d.recipe.json"));   // 20261025 ZJH 删掉的
    writeBytes(strA, "A1");
    writeBytes(strB, "B");
    writeBytes(strD, "D");
    QVector<FileSnap> vec = UndoSession::captureFiles({strA, strB, strC, strD});
    writeBytes(strA, "A2");
    writeBytes(strC, "C");
    REQUIRE(QFile::remove(strD));
    UndoSession::finishFiles(&vec);
    CHECK(vec.size() == 3);   // 20261025 ZJH b 没变：不记
    Solution sol = twoStations();
    UndoSession session(sol);
    REQUIRE(session.recordStep(QStringLiteral("清配方键"), session.stepSnapshot(), vec));   // 20261025 ZJH 方案没变、文件变了：照样压
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK(strWhy.isEmpty());
    CHECK(readBytes(strA) == "A1");
    CHECK(readBytes(strB) == "B");
    CHECK_FALSE(QFile::exists(strC));
    CHECK(readBytes(strD) == "D");
    REQUIRE(session.redo(&strWhy));
    CHECK(readBytes(strA) == "A2");
    CHECK(readBytes(strC) == "C");
    CHECK_FALSE(QFile::exists(strD));
}

TEST_CASE("P2-b2 UndoSession: an action step runs the host's undo / redo, is not bound to a station, passes warnings on, and a refused undo / redo leaves the stack where it was") {
    Solution sol = twoStations();
    UndoSession session(sol);
    QStringList lstEnsured;   // 20261025 ZJH 会话要求切去的工位（不认工位的步不该要求）
    session.setCurrentStationFn([] { return QStringLiteral("工位1"); });
    session.setEnsureStationFn([&lstEnsured](const QString& st, QString*) { lstEnsured << st; return true; });
    int nUndo = 0, nRedo = 0;
    bool bRefuse = false;
    QString strWarn;
    REQUIRE(session.recordAction(QStringLiteral("工位改名「甲」→「乙」"),
                                 [&](QString* pWhy) {
                                     ++nUndo;
                                     if (bRefuse) { *pWhy = QStringLiteral("不让撤"); return false; }
                                     *pWhy = strWarn;
                                     return true;
                                 },
                                 [&](QString* pWhy) {
                                     ++nRedo;
                                     if (bRefuse) { *pWhy = QStringLiteral("不让重做"); return false; }
                                     return true;
                                 }));
    CHECK(nRedo == 0);   // 20261025 ZJH 推进栈那一下不重做（动作已经做了）
    CHECK(session.stationOf(session.stack()->command(0)).isEmpty());
    QString strWhy;
    bRefuse = true;
    CHECK_FALSE(session.undo(&strWhy));
    CHECK(strWhy == QStringLiteral("不让撤"));
    CHECK(session.stack()->index() == 1);   // 20261025 ZJH 拨回原位
    CHECK(nUndo == 1);
    CHECK(nRedo == 0);                      // 20261025 ZJH 拨回时不调重做
    CHECK(session.canUndo());
    bRefuse = false;
    strWarn = QStringLiteral("有告警");
    REQUIRE(session.undo(&strWhy));
    CHECK(strWhy == QStringLiteral("有告警"));
    CHECK(session.stack()->index() == 0);
    CHECK(nUndo == 2);
    bRefuse = true;
    CHECK_FALSE(session.redo(&strWhy));
    CHECK(strWhy == QStringLiteral("不让重做"));
    CHECK(session.stack()->index() == 0);
    CHECK(nUndo == 2);                      // 20261025 ZJH 拨回时不调撤销
    bRefuse = false;
    REQUIRE(session.redo(&strWhy));
    CHECK(session.stack()->index() == 1);
    CHECK(nRedo == 2);
    CHECK(lstEnsured.isEmpty());
}

TEST_CASE("P2-b2 UndoSession alignTo: brings the solution to a snapshot (parameters and structure), tells the host, does nothing when already equal") {
    Solution sol = twoStations();
    UndoSession session(sol);
    int nAfter = 0;
    bool bStructural = false;
    session.setAfterRestoreFn([&](bool b, QString*) { ++nAfter; bStructural = b; return true; });
    const QByteArray baTarget = session.currentSnapshot();
    QString strWhy;
    REQUIRE(session.alignTo(baTarget, &strWhy));
    CHECK(nAfter == 0);   // 20261025 ZJH 已经一样：不动
    node0(sol, 0).params.set(QStringLiteral("k"), 9);   // 20261025 ZJH 盘上读回的那份不一样（参数）
    REQUIRE(session.alignTo(baTarget, &strWhy));
    CHECK(session.currentSnapshot() == baTarget);
    CHECK(nAfter == 1);
    CHECK_FALSE(bStructural);
    sol.stations << Solution::makeInspectionStation(QStringLiteral("工位3"), {QStringLiteral("C1")});   // 20261025 ZJH 结构也不一样
    node0(sol, 1).params.set(QStringLiteral("k"), 4);
    REQUIRE(session.alignTo(baTarget, &strWhy));
    CHECK(session.currentSnapshot() == baTarget);
    CHECK(nAfter == 2);
    CHECK(bStructural);
}

TEST_CASE("P2-b2 UndoSession: a structural step replaces a station it changed, removes a top-level part it added, puts several removed stations back in order, and brings a removed station's workspace tabs back") {
    Solution sol = twoStations();
    sol.stations << Solution::makeInspectionStation(QStringLiteral("工位3"), {QStringLiteral("C1")});
    node0(sol, 1).extra.insert(QLatin1String(kWsTabsKey), QJsonArray{QStringLiteral("页签X")});   // 20261025 ZJH 工位2 的页签
    UndoSession session(sol);
    QString strWhy;
    // 20261025 ZJH ① 一步删掉工位1、工位2 两个（装配工位连位置工位一起删就是这样）→ 撤回按原序、页签也回来
    const QByteArray baBefore = session.stepSnapshot();
    sol.stations.removeAt(0);
    sol.stations.removeAt(0);
    REQUIRE(session.recordStep(QStringLiteral("删两个"), baBefore));
    REQUIRE(session.undo(&strWhy));
    CHECK(stationNames(sol) == (QStringList{QStringLiteral("工位1"), QStringLiteral("工位2"), QStringLiteral("工位3")}));
    CHECK(node0(sol, 1).extra.value(QLatin1String(kWsTabsKey)).toArray() == QJsonArray{QStringLiteral("页签X")});
    CHECK_FALSE(session.recordStep(QStringLiteral("空"), session.stepSnapshot()));   // 20261025 ZJH 带页签时方案没变：照样不压（改前改后同一种取法）
    // 20261025 ZJH ② 一步里改了工位2 的相机、还加了 link 段 → 撤回：工位2 整站换回、link 段去掉；之后（没进栈）改的工位1 参数不动
    const QByteArray baBefore2 = session.stepSnapshot();
    sol.stations[1].lstCameras = QStringList{QStringLiteral("C9")};
    sol.link = QJsonObject{{QStringLiteral("role"), QStringLiteral("master")}};
    REQUIRE(session.recordStep(QStringLiteral("改相机 + 主从"), baBefore2));
    node0(sol, 0).params.set(QStringLiteral("k"), 7);
    node0(sol, 1).extra.insert(QLatin1String(kWsTabsKey), QJsonArray{QStringLiteral("页签Y")});   // 20261025 ZJH 之后在这一步改过的工位2 上换了页签
    session.acknowledge();
    REQUIRE(session.undo(&strWhy));
    CHECK(sol.stations[1].lstCameras == QStringList{QStringLiteral("C2")});
    CHECK(node0(sol, 1).extra.value(QLatin1String(kWsTabsKey)).toArray() == QJsonArray{QStringLiteral("页签Y")});   // 20261025 ZJH 整站换回去，此刻的页签保留
    CHECK(sol.link.isEmpty());
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 7);
    // 20261025 ZJH ③ 结构步之后推的编辑器命令照常认工位（不认工位的标记只管那一条）
    session.setCurrentStationFn([] { return QStringLiteral("工位1"); });
    REQUIRE(session.redo(&strWhy));
    int n = 0;
    auto* pCmd = new CountCmd(&n);
    session.stack()->push(pCmd);
    CHECK(session.stationOf(pCmd) == QStringLiteral("工位1"));
}

TEST_CASE("P2-b2 UndoSession: a snapshot step that cannot be applied fails without touching its files; a file changed since is skipped with a warning; files written call the host once") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strA = dir.filePath(QStringLiteral("a.recipe.json"));
    const QString strB = dir.filePath(QStringLiteral("b.recipe.json"));
    writeBytes(strA, "A1");
    writeBytes(strB, "B1");
    QVector<FileSnap> vec = UndoSession::captureFiles({strA, strB});
    writeBytes(strA, "A2");
    writeBytes(strB, "B2");
    UndoSession::finishFiles(&vec);
    REQUIRE(vec.size() == 2);
    Solution sol = twoStations();
    UndoSession session(sol);
    int nWritten = 0;   // 20261025 ZJH 写回过几次（宿主重扫方案库）
    session.setFilesWrittenFn([&nWritten] { ++nWritten; });
    QString strWhy;
    // 20261025 ZJH ① 快照读不了（比本程序新的格式）：没做成、栈原位、文件一个字节不动
    REQUIRE(session.recordStep(QStringLiteral("坏快照"), QByteArray("{\"version\":999}"), vec));
    CHECK_FALSE(session.undo(&strWhy));
    CHECK_FALSE(strWhy.isEmpty());
    CHECK(session.lastStepFailed());
    CHECK(session.stack()->index() == 1);
    CHECK(readBytes(strA) == "A2");
    CHECK(readBytes(strB) == "B2");
    CHECK(nWritten == 0);
    // 20261025 ZJH ② 正常的一步：b 在这之后被别处改过 → 撤销跳过它、说一句，a 照写
    session.clear(QString());
    REQUIRE(session.recordStep(QStringLiteral("清配方键"), session.stepSnapshot(), vec));
    writeBytes(strB, "B3");   // 20261025 ZJH 配方管理里改过（重新分号这类）
    REQUIRE(session.undo(&strWhy));
    CHECK_FALSE(session.lastStepFailed());
    CHECK(strWhy.contains(QStringLiteral("b.recipe.json")));
    CHECK(readBytes(strA) == "A1");
    CHECK(readBytes(strB) == "B3");
    CHECK(nWritten == 1);
    // 20261025 ZJH ③ 闸拦下的不算「执行时没做成」
    session.setGateFn([](QString* pWhy) { if (pWhy) *pWhy = QStringLiteral("生产态"); return false; });
    CHECK_FALSE(session.redo(&strWhy));
    CHECK_FALSE(session.lastStepFailed());
}

TEST_CASE("P2-b2 UndoSession: a file that is there but cannot be read is not recorded (never deleted by an undo) and is reported") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strDirLike = dir.filePath(QStringLiteral("是个目录.recipe.json"));   // 20261025 ZJH 在、但读不开（目录）
    REQUIRE(QDir().mkpath(strDirLike));
    const QString strOk = dir.filePath(QStringLiteral("ok.recipe.json"));
    writeBytes(strOk, "1");
    QVector<FileSnap> vec = UndoSession::captureFiles({strDirLike, strOk});
    writeBytes(strOk, "2");
    QStringList lstUnreadable;
    UndoSession::finishFiles(&vec, &lstUnreadable);
    CHECK(lstUnreadable == QStringList{strDirLike});
    REQUIRE(vec.size() == 1);
    CHECK(vec[0].strPath == strOk);
    // 20261025 ZJH 改前读不开、改后读得开（之前被占用）：也不记；改前读得开、改后读不开：也不记
    const QString strFlip = dir.filePath(QStringLiteral("翻转.recipe.json"));
    REQUIRE(QDir().mkpath(strFlip));
    const QString strFlip2 = dir.filePath(QStringLiteral("翻转2.recipe.json"));
    writeBytes(strFlip2, "x");
    QVector<FileSnap> vec2 = UndoSession::captureFiles({strFlip, strFlip2});
    REQUIRE(QDir(strFlip).removeRecursively());
    writeBytes(strFlip, "now a file");
    REQUIRE(QFile::remove(strFlip2));
    REQUIRE(QDir().mkpath(strFlip2));
    QStringList lstUnreadable2;
    UndoSession::finishFiles(&vec2, &lstUnreadable2);
    CHECK(vec2.isEmpty());
    CHECK(lstUnreadable2.size() == 2);
}

TEST_CASE("P2-b2 UndoSession: undo / redo pressed again while a step is still running (a nested event loop in an action) is refused, the running one finishes") {
    Solution sol = twoStations();
    UndoSession session(sol);
    QString strInner;   // 20261025 ZJH 里面那一次的结果
    bool bInner = true;
    REQUIRE(session.recordAction(QStringLiteral("里面再按一次"),
                                 [&](QString*) {
                                     bInner = session.undo(&strInner);   // 20261025 ZJH 模拟反向命令里的嵌套事件循环又收到一次 Ctrl+Z
                                     return true;
                                 },
                                 [](QString*) { return true; }));
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK_FALSE(bInner);
    CHECK(strInner.contains(QStringLiteral("还在")));
    CHECK(session.stack()->index() == 0);
}

TEST_CASE("P2-b2b UndoSession alignTo: workspace tabs do not count — a target that differs only in tabs changes nothing and does not mark dirty") {
    Solution sol = twoStations();
    UndoSession session(sol);
    int nAfter = 0;
    session.setAfterRestoreFn([&nAfter](bool, QString*) { ++nAfter; return true; });
    node0(sol, 0).extra.insert(QLatin1String(kWsTabsKey), QJsonArray{QStringLiteral("页签")});   // 20261025 ZJH 带页签
    const QByteArray baTarget = session.stepSnapshot();                                            // 20261025 ZJH 目标带页签
    node0(sol, 0).extra.insert(QLatin1String(kWsTabsKey), QJsonArray{QStringLiteral("别的页签")});   // 20261025 ZJH 此刻页签不同、内容相同
    sol.clearDirty();
    QString strWhy;
    REQUIRE(session.alignTo(baTarget, &strWhy));
    CHECK(nAfter == 0);
    CHECK_FALSE(sol.isDirty());
    CHECK(node0(sol, 0).extra.value(QLatin1String(kWsTabsKey)).toArray() == QJsonArray{QStringLiteral("别的页签")});
}

TEST_CASE("P2-b3 UndoSession: flush callbacks run before an undo (a pending edit is recorded and is the one undone); action steps with the same key within 1 s merge (undo goes back before the first)") {
    Solution sol = twoStations();
    UndoSession session(sol);
    qint64 nMs = 0;   // 20261025 ZJH 假钟
    session.setClockFn([&nMs] { return nMs; });
    int nValue = 0;   // 20261025 ZJH 「相机里的值」
    const auto fnSet = [&nValue](int nTo) { return [&nValue, nTo](QString*) { nValue = nTo; return true; }; };
    // 20261025 ZJH ① 连着改同一个键：0 → 1（t=0）→ 2（t=500）合成一步；撤销回到 0、重做到 2
    nValue = 1;
    REQUIRE(session.recordAction(QStringLiteral("曝光 1"), fnSet(0), fnSet(1), QStringLiteral("cam/C1/Exposure")));
    nMs = 500;
    nValue = 2;
    REQUIRE(session.recordAction(QStringLiteral("曝光 2"), fnSet(1), fnSet(2), QStringLiteral("cam/C1/Exposure")));
    CHECK(session.stack()->count() == 1);
    CHECK(session.undoText() == QStringLiteral("曝光 2"));
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK(nValue == 0);
    REQUIRE(session.redo(&strWhy));
    CHECK(nValue == 2);
    // 20261025 ZJH ② 隔了 1 s 以上 / 别的键 / 没给键：不合。先压一条「曝光 2b」（撤 / 重做抬过代号，它自成一步），再隔 1.4 s 压同键的「曝光 3」——
    // 同一代号、只因隔得久不合（评审 T1：不先压这一条，撤 / 重做的代号就把时间条件盖住了）
    nMs = 600;
    REQUIRE(session.recordAction(QStringLiteral("曝光 2b"), fnSet(2), fnSet(2), QStringLiteral("cam/C1/Exposure")));
    CHECK(session.stack()->count() == 2);
    nMs = 2000;
    nValue = 3;
    REQUIRE(session.recordAction(QStringLiteral("曝光 3"), fnSet(2), fnSet(3), QStringLiteral("cam/C1/Exposure")));
    CHECK(session.stack()->count() == 3);
    nMs = 2100;   // 20261025 ZJH 同一代号、100 ms 内，只是键不同：不合
    REQUIRE(session.recordAction(QStringLiteral("增益"), [](QString*) { return true; }, [](QString*) { return true; }, QStringLiteral("cam/C1/Gain")));
    nMs = 2200;
    REQUIRE(session.recordAction(QStringLiteral("没键"), [](QString*) { return true; }, [](QString*) { return true; }));
    nMs = 2300;
    REQUIRE(session.recordAction(QStringLiteral("没键 2"), [](QString*) { return true; }, [](QString*) { return true; }));
    CHECK(session.stack()->count() == 6);
    // 20261025 ZJH ③ 撤之前先叫落盘回调：它登记的那一步就是被撤的那一步
    session.clear(QString());
    bool bPending = true;   // 20261025 ZJH 有一笔还在防抖
    session.addFlushFn([&] {
        if (!bPending) return;
        bPending = false;
        nValue = 7;
        session.recordAction(QStringLiteral("防抖中的那笔"), fnSet(3), fnSet(7));
    });
    nValue = 3;
    // 20261025 ZJH 栈是空的也照样先落盘：落下的那一笔就是可撤的那一步
    REQUIRE(session.undo(&strWhy));
    CHECK(session.lastStepText() == QStringLiteral("防抖中的那笔"));   // 20261025 ZJH 评审 2：宿主报的是真正撤的那一步
    CHECK_FALSE(bPending);
    CHECK(nValue == 3);                                   // 20261025 ZJH 撤的是防抖中的那笔（7 → 3）
    CHECK(session.redoText() == QStringLiteral("防抖中的那笔"));
    // 20261025 ZJH 重做方向：落下新的一笔会截掉重做——答「没有可重做的」，新的那笔留在栈顶可撤
    bPending = true;
    REQUIRE_FALSE(session.redo(&strWhy));
    CHECK_FALSE(bPending);
    CHECK(nValue == 7);
    CHECK(session.undoText() == QStringLiteral("防抖中的那笔"));
    CHECK_FALSE(session.stack()->canRedo());
}

TEST_CASE("P2-b3 UndoSession: an undo / redo in between breaks merging — the same key within 1 s after a redo, or after an undo exposed the step before, is a new step (snapshot and action steps)") {
    Solution sol = twoStations();
    UndoSession session(sol);
    qint64 nMs = 0;   // 20261025 ZJH 假钟：全程都在 1 s 内
    session.setClockFn([&nMs] { return nMs; });
    QString strWhy;
    // 20261025 ZJH ① 快照步：k 1 → 2，撤、重做，再改 k=3——是新的一步；撤它回到 2（不是回到 1）
    node0(sol, 0).params.set(QStringLiteral("k"), 2);
    REQUIRE(session.recordApplied(QStringLiteral("改 k=2"), QStringLiteral("工位1/n/k")));
    nMs = 100;
    REQUIRE(session.undo(&strWhy));
    REQUIRE(session.redo(&strWhy));
    nMs = 200;
    node0(sol, 0).params.set(QStringLiteral("k"), 3);
    REQUIRE(session.recordApplied(QStringLiteral("改 k=3"), QStringLiteral("工位1/n/k")));
    CHECK(session.stack()->count() == 2);
    REQUIRE(session.undo(&strWhy));
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 2);
    // 20261025 ZJH ② 撤掉一步后露出来的前一步也不合：改 k=3 已撤，再改 k=4——新的一步，栈里是「k=2」「k=4」
    nMs = 300;
    node0(sol, 0).params.set(QStringLiteral("k"), 4);
    REQUIRE(session.recordApplied(QStringLiteral("改 k=4"), QStringLiteral("工位1/n/k")));
    CHECK(session.stack()->count() == 2);
    REQUIRE(session.undo(&strWhy));
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 2);
    // 20261025 ZJH ③ 反向命令同样：值 0 → 1，撤、重做，再改到 2——新的一步；撤它回到 1
    session.clear(QString());
    int nValue = 1;   // 20261025 ZJH 「相机里的值」
    const auto fnSet = [&nValue](int nTo) { return [&nValue, nTo](QString*) { nValue = nTo; return true; }; };
    REQUIRE(session.recordAction(QStringLiteral("值 1"), fnSet(0), fnSet(1), QStringLiteral("cam/C1/v")));
    nMs = 400;
    REQUIRE(session.undo(&strWhy));
    REQUIRE(session.redo(&strWhy));
    nMs = 500;
    nValue = 2;
    REQUIRE(session.recordAction(QStringLiteral("值 2"), fnSet(1), fnSet(2), QStringLiteral("cam/C1/v")));
    CHECK(session.stack()->count() == 2);
    REQUIRE(session.undo(&strWhy));
    CHECK(nValue == 1);
}

TEST_CASE("P2-b3 UndoSession: a write outside the stack is caught before the pending edits are flushed (the stack is cleared, the pending edit starts the new stack, this undo is refused); a nested undo while flushing is refused") {
    Solution sol = twoStations();
    UndoSession session(sol);
    QString strWhy;
    node0(sol, 0).params.set(QStringLiteral("k"), 2);
    REQUIRE(session.recordApplied(QStringLiteral("改 k")));
    node0(sol, 0).params.set(QStringLiteral("j"), 99);   // 20261025 ZJH 栈外写入（PLC / 远程写参数）
    bool bPending = true;   // 20261025 ZJH 设备窗口有一笔还在防抖
    int nValue = 1;
    session.addFlushFn([&] {
        if (!bPending) return;
        bPending = false;
        nValue = 2;
        session.recordAction(QStringLiteral("防抖中的那笔"), [&nValue](QString*) { nValue = 1; return true; }, [&nValue](QString*) { nValue = 2; return true; });
    });
    QSignalSpy spyCleared(&session, &UndoSession::cleared);
    // 20261025 ZJH 先落盘再核的话，落下的那笔会把 j=99 一起认下来、栈不清，之后撤「改 k」……这里要的是：清栈、照样落盘、这一次不撤
    CHECK_FALSE(session.undo(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("撤销记录之外")));
    CHECK(spyCleared.count() == 1);
    CHECK_FALSE(bPending);
    CHECK(session.stack()->count() == 1);
    CHECK(session.undoText() == QStringLiteral("防抖中的那笔"));
    CHECK(node0(sol, 0).params.value(QStringLiteral("j")).toInt() == 99);   // 20261025 ZJH 栈外写入还在
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 2);
    REQUIRE(session.undo(&strWhy));   // 20261025 ZJH 再按一次：撤的是落盘的那笔
    CHECK(session.lastStepText() == QStringLiteral("防抖中的那笔"));
    CHECK(nValue == 1);
    // 20261025 ZJH 落盘回调里（工位表重装的嵌套事件循环）又按了撤销：拒，不重入
    bool bNested = false;
    QString strNested;
    session.addFlushFn([&] {
        if (bNested) return;
        bNested = true;
        CHECK_FALSE(session.undo(&strNested));
    });
    session.redo(&strWhy);
    CHECK(bNested);
    CHECK(strNested.contains(QStringLiteral("还在")));
    CHECK(nValue == 2);   // 20261025 ZJH 外层的重做照常做了
}

TEST_CASE("P2-b3b UndoSession recordNeutralAction: a write outside the stack clears it before the step that does not touch the solution is pushed (it does not swallow the write); otherwise it is pushed as usual") {
    Solution sol = twoStations();
    UndoSession session(sol);
    QString strWhy;
    node0(sol, 0).params.set(QStringLiteral("k"), 2);
    REQUIRE(session.recordApplied(QStringLiteral("改 k")));
    // 20261025 ZJH 没有栈外写入：照常推，前一步还在
    REQUIRE(session.recordNeutralAction(QStringLiteral("改通讯"), [](QString*) { return true; }, [](QString*) { return true; }));
    CHECK(session.stack()->count() == 2);
    // 20261025 ZJH 栈外写入（PLC 写参数）之后再推：先清栈（说原因），这一条成了新栈的第一步；栈外写入照旧在方案里、之后的撤销不会把它当成认得的撤掉
    node0(sol, 0).params.set(QStringLiteral("j"), 99);
    QSignalSpy spyCleared(&session, &UndoSession::cleared);
    REQUIRE(session.recordNeutralAction(QStringLiteral("再改通讯"), [](QString*) { return true; }, [](QString*) { return true; }));
    CHECK(spyCleared.count() == 1);
    CHECK(session.stack()->count() == 1);
    CHECK(session.undoText() == QStringLiteral("再改通讯"));
    REQUIRE(session.undo(&strWhy));
    CHECK(node0(sol, 0).params.value(QStringLiteral("j")).toInt() == 99);
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 2);
}

TEST_CASE("P2-b4a UndoSession: a step in progress is closed before the outside-write check (its writes are its own) and is the one undone; flushPending closes it too") {
    Solution sol = twoStations();
    UndoSession session(sol);
    QString strWhy;
    bool bOpen = false;     // 20261025 ZJH 编辑器的框选会话开着
    QByteArray baBefore;    // 20261025 ZJH 会话开始时的方案
    const auto fnOpen = [&] {
        bOpen = true;
        baBefore = session.stepSnapshot();
    };
    session.addStepCloser([&] {   // 20261025 ZJH 收：登记成一步
        if (!bOpen) return;
        bOpen = false;
        session.recordStep(QStringLiteral("框"), baBefore);
    });
    fnOpen();
    node0(sol, 0).params.set(QStringLiteral("k"), 5);   // 20261025 ZJH 会话里松手就写进方案，还没登记
    REQUIRE(session.undo(&strWhy));                       // 20261025 ZJH 先收（不当成栈外写入清栈）、再撤的就是它
    CHECK_FALSE(bOpen);
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 1);
    CHECK(session.redoText() == QStringLiteral("框"));
    REQUIRE(session.redo(&strWhy));
    fnOpen();
    node0(sol, 0).params.set(QStringLiteral("j"), 30);
    session.flushPending();   // 20261025 ZJH 底栏「撤销这一步」核对栈顶之前：也收
    CHECK_FALSE(bOpen);
    CHECK(session.stack()->count() == 2);
    CHECK(session.undoText() == QStringLiteral("框"));
}

TEST_CASE("P2-b4a UndoSession: a snapshot step with files writes the files before the params (the hot update that starts a retrain sees the restored file); an unreadable one writes nothing") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strRef = dir.filePath(QStringLiteral("n.ref.png"));
    writeBytes(strRef, "OLD");
    Solution sol = twoStations();
    QByteArray baSeen;   // 20261025 ZJH 热更新那一刻盘上的字节
    sol.setParamsChanged([&](const QString&, const QString&, const QVariantMap&) { baSeen = readBytes(strRef); });
    UndoSession session(sol);
    const QByteArray baBefore = session.stepSnapshot();
    QVector<FileSnap> vec = UndoSession::captureFiles({strRef});
    writeBytes(strRef, "NEW");                                   // 20261025 ZJH 训练：参考图原地覆盖
    node0(sol, 0).params.set(QStringLiteral("k"), 2);             // 20261025 ZJH 训练计数（用已有的键：新加的键撤销时按结构还原、不走热更新）
    UndoSession::finishFiles(&vec);
    REQUIRE(session.recordStep(QStringLiteral("训练"), baBefore, vec));
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK(baSeen == "OLD");   // 20261025 ZJH 热更新时文件已经写回
    CHECK(readBytes(strRef) == "OLD");
    REQUIRE(session.redo(&strWhy));
    CHECK(baSeen == "NEW");
    CHECK(readBytes(strRef) == "NEW");
    // 20261025 ZJH 读不了的一步（快照格式比本程序新）：先核、读不了就一个文件都不写
    QVector<FileSnap> vec2 = UndoSession::captureFiles({strRef});
    writeBytes(strRef, "NEWER");
    UndoSession::finishFiles(&vec2);
    REQUIRE(session.recordStep(QStringLiteral("坏快照"), QByteArray("{\"version\":999}"), vec2));
    CHECK_FALSE(session.undo(&strWhy));
    CHECK(readBytes(strRef) == "NEWER");
}

// 20261025 ZJH P2-b4a 评审 5：大文件的字节不留在内存——落临时目录（同内容一份），撤 / 重做照样按字节写回；评审 3 / 9：写回后删派生缓存、模板资产不叫宿主重扫
TEST_CASE("P2-b4a UndoSession: large file bytes are kept in a temp dir (same content stored once) and still come back byte for byte; drop-after-write caches are removed; template assets do not call the host's rescan") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strRef = dir.filePath(QStringLiteral("big.ref.png"));
    const QString strCache = dir.filePath(QStringLiteral("big.ref.model.json"));
    QByteArray baOld(400 * 1024, 'a');   // 20261025 ZJH 过门槛（256 KB）
    QByteArray baNew(400 * 1024, 'b');
    writeBytes(strRef, baOld);
    Solution sol = twoStations();
    UndoSession session(sol);
    int nRescans = 0;
    session.setFilesWrittenFn([&nRescans] { ++nRescans; });
    const QByteArray baBefore = session.stepSnapshot();
    QVector<FileSnap> vec = UndoSession::captureFiles({strRef});
    writeBytes(strRef, baNew);
    UndoSession::finishFiles(&vec);
    REQUIRE(vec.size() == 1);
    CHECK(vec[0].baBefore.isEmpty());   // 20261025 ZJH 不在内存里
    CHECK(vec[0].baAfter.isEmpty());
    CHECK_FALSE(vec[0].strBeforeBlob.isEmpty());
    CHECK(vec[0].strBeforeBlob != vec[0].strAfterBlob);
    vec[0].bRecipeFile = false;
    vec[0].lstDropAfterWrite << strCache;
    REQUIRE(session.recordStep(QStringLiteral("训练"), baBefore, vec));
    writeBytes(strCache, "stale");
    QString strWhy;
    REQUIRE(session.undo(&strWhy));
    CHECK(readBytes(strRef) == baOld);
    CHECK_FALSE(QFile::exists(strCache));
    CHECK(nRescans == 0);
    REQUIRE(session.redo(&strWhy));
    CHECK(readBytes(strRef) == baNew);
    // 20261025 ZJH 同内容只存一份：再抓一次同样的改后，文件名一样
    QVector<FileSnap> vec2 = UndoSession::captureFiles({strRef});
    writeBytes(strRef, baOld);
    UndoSession::finishFiles(&vec2);
    REQUIRE(vec2.size() == 1);
    CHECK(vec2[0].strBeforeBlob == vec[0].strAfterBlob);
    CHECK(vec2[0].strAfterBlob == vec[0].strBeforeBlob);
}

TEST_CASE("P2-b4c UndoSession amendTop: a late tail of the top step is merged into it (undo goes back past both halves, redo brings both, nothing counts as an outside write); not merged once another step was pushed, the step sits in the redo slot, the stack was cleared or the top is a reverse action") {
    Solution sol = twoStations();
    UndoSession session(sol);
    QString strWhy;
    const QByteArray ba0 = snap(session);
    node0(sol, 0).params.set(QStringLiteral("k"), 5);   // 20261025 ZJH 前半截（缓冲）
    REQUIRE(session.recordApplied(QStringLiteral("改 k")));
    const int nIdx = session.stack()->index();
    const int nGen = session.clearGeneration();
    node0(sol, 0).params.set(QStringLiteral("j"), 70);  // 20261025 ZJH 后半截（推迟的写回）
    REQUIRE(session.amendTop(nIdx, nGen));
    CHECK(session.stack()->count() == 1);
    CHECK(session.checkUntouched());                     // 20261025 ZJH 认下来了：不是栈外写入
    REQUIRE(session.undo(&strWhy));
    CHECK(snap(session) == ba0);                         // 20261025 ZJH 两半一起撤
    REQUIRE(session.redo(&strWhy));
    CHECK(node0(sol, 0).params.value(QStringLiteral("k")).toInt() == 5);
    CHECK(node0(sol, 0).params.value(QStringLiteral("j")).toInt() == 70);
    // 20261025 ZJH 那一步在重做位（撤掉了）：并不进去
    REQUIRE(session.undo(&strWhy));
    node0(sol, 0).params.set(QStringLiteral("j"), 71);
    CHECK_FALSE(session.amendTop(nIdx, nGen));
    node0(sol, 0).params.set(QStringLiteral("j"), 10);
    REQUIRE(session.redo(&strWhy));
    // 20261025 ZJH 之后又登记了一步：并不进去
    node0(sol, 0).params.set(QStringLiteral("k"), 6);
    REQUIRE(session.recordApplied(QStringLiteral("改 k 2")));
    node0(sol, 0).params.set(QStringLiteral("j"), 72);
    CHECK_FALSE(session.amendTop(nIdx, nGen));
    CHECK(session.amendTop(session.stack()->index(), nGen));   // 20261025 ZJH 并进新的栈顶（同一次清栈之内）
    // 20261025 ZJH 栈顶是反向命令：并不进去
    session.recordAction(QStringLiteral("反向"), [](QString*) { return true; }, [](QString*) { return true; });
    node0(sol, 0).params.set(QStringLiteral("j"), 73);
    CHECK_FALSE(session.amendTop(session.stack()->index(), nGen));
    // 20261025 ZJH 清过栈：并不进去
    session.clear(QString());
    node0(sol, 0).params.set(QStringLiteral("k"), 9);
    REQUIRE(session.recordApplied(QStringLiteral("改 k 3")));
    node0(sol, 0).params.set(QStringLiteral("j"), 74);
    CHECK_FALSE(session.amendTop(session.stack()->index(), nGen));
    CHECK(session.amendTop(session.stack()->index(), session.clearGeneration()));
    // 20261025 ZJH 带页签的那种步（recordStep）：改后按同一种取法换（方案里有工作区页签：两种取法不同）
    REQUIRE(sol.setNodeWsTabs(sol.stations[1].strName, sol.stations[1].flow.nodes[0].strName, {QStringLiteral("k")}, {}, nullptr));
    session.acknowledge();   // 20261025 ZJH 页签不进栈、也不算栈外写入（认得的方案本来就去掉页签）
    const QByteArray baS = session.stepSnapshot();
    node0(sol, 1).params.set(QStringLiteral("k"), 3);
    REQUIRE(session.recordStep(QStringLiteral("结构步"), baS));
    node0(sol, 1).params.set(QStringLiteral("k"), 4);
    REQUIRE(session.amendTop(session.stack()->index(), session.clearGeneration()));
    const auto* pTop = dynamic_cast<const SnapshotCommand*>(session.stack()->command(session.stack()->index() - 1));
    REQUIRE(pTop);
    CHECK(pTop->withTabs());
    CHECK(pTop->after() == session.stepSnapshot());
    CHECK(session.stepSnapshot() != session.currentSnapshot());   // 20261025 ZJH 两种取法真的不同（不然上面那条核不出取法）
}
