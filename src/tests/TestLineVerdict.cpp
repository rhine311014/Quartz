// 20261026 ZJH P2-e1 单机整线判定（LineVerdictHub，设计 docs/superpowers/specs/2026-10-26-quartz-p2e-production-design.md 裁定 P2e-1..5）：
// 按件号 / 按计数对齐（混着来改按计数、在等的换键）、全齐判、NG 点名、超时缺席判 NG、晚到丢弃、非参与工位不收、单工位不判、重开清零；参与工位怎么挑、时限多长；整线条那句话
#include <doctest/doctest.h>

#include "LineVerdict.h"
#include "LineVerdictText.h"
#include "Solution.h"

#include <QJsonObject>
#include <atomic>   // 20261026 ZJH 并发用例
#include <thread>   // 20261026 ZJH 同上
#include <vector>

using namespace quartz::vision;

namespace {

// 20261026 ZJH 造一条记录
RunRecord rec(const QString& strStation, quint64 nPartNo, bool bOk) {
    RunRecord r;              // 20261026 ZJH 记录
    r.strStation = strStation;
    r.nPartNo = nPartNo;
    r.bOk = bOk;
    return r;                 // 20261026 ZJH 交回
}

// 20261026 ZJH 收下来的结论
struct Got {
    std::vector<LineVerdict> vec;   // 20261026 ZJH 结论
    quint64 nPass = 0;              // 20261026 ZJH 最后一次交来的累计通过
    quint64 nTotal = 0;             // 20261026 ZJH 最后一次交来的累计总数
    LineVerdictHub::VerdictFn fn() {
        return [this](const LineVerdict& v, quint64 nP, quint64 nT) {
            vec.push_back(v);   // 20261026 ZJH 收下
            nPass = nP;
            nTotal = nT;
        };
    }
};

}   // namespace

TEST_CASE("P2-e1 line verdict: by part number all OK is OK; a part still incomplete past the timeout is NG naming who is missing and its late record is dropped") {
    LineVerdictHub hub;
    Got got;
    hub.setVerdictFn(got.fn());
    hub.reset({QStringLiteral("A"), QStringLiteral("B")}, 5000000);   // 20261026 ZJH 两个参与工位、时限 5 s
    REQUIRE(hub.active());
    // 20261026 ZJH 按件号：A、B 都 OK
    hub.onRecord(rec(QStringLiteral("A"), 5, true), 1000);
    CHECK(got.vec.empty());   // 20261026 ZJH 还没齐
    hub.onRecord(rec(QStringLiteral("B"), 5, true), 2000);
    REQUIRE(got.vec.size() == 1);
    CHECK(got.vec[0].bOk);
    CHECK(got.vec[0].nPartNo == 5);
    CHECK_FALSE(got.vec[0].bByCount);
    CHECK(got.nPass == 1);
    CHECK(got.nTotal == 1);
    // 20261026 ZJH 第 7 件只来了 A：没到时限不判，过了时限 NG、点名缺 B；B 晚到的丢掉（不再判一次）
    hub.onRecord(rec(QStringLiteral("A"), 7, true), 10000);
    hub.tick(10000 + 5000000);   // 20261026 ZJH 刚好到时限：不判（要超过）
    CHECK(got.vec.size() == 1);
    hub.tick(10000 + 5000001);
    REQUIRE(got.vec.size() == 2);
    CHECK_FALSE(got.vec[1].bOk);
    CHECK(got.vec[1].nPartNo == 7);
    CHECK(got.vec[1].lstMissing == QStringList{QStringLiteral("B")});
    CHECK(got.vec[1].lstNotOk.isEmpty());
    CHECK(hub.pendingCount() == 0);
    hub.onRecord(rec(QStringLiteral("B"), 7, true), 20000000);
    CHECK(got.vec.size() == 2);
    CHECK(hub.pendingCount() == 0);
    // 20261026 ZJH 件号 8：A NG、B OK——点名 A
    hub.onRecord(rec(QStringLiteral("B"), 8, true), 21000000);
    hub.onRecord(rec(QStringLiteral("A"), 8, false), 21000001);
    REQUIRE(got.vec.size() == 3);
    CHECK(got.vec[2].lstNotOk == QStringList{QStringLiteral("A")});
    CHECK(got.vec[2].lstMissing.isEmpty());
    CHECK(hub.passCount() == 1);
    CHECK(hub.totalCount() == 3);
    CHECK(got.nTotal == 3);
}

TEST_CASE("P2-e1 line verdict: without part numbers the n-th record of each station is one part and an NG station is named") {
    LineVerdictHub hub;
    Got got;
    hub.setVerdictFn(got.fn());
    hub.reset({QStringLiteral("A"), QStringLiteral("B")}, 5000000);
    // 20261026 ZJH A 来两条（OK、NG）、B 来两条（OK、OK）——第 1 件 OK、第 2 件 NG 点名 A
    hub.onRecord(rec(QStringLiteral("A"), 0, true), 3000);
    hub.onRecord(rec(QStringLiteral("A"), 0, false), 4000);
    CHECK(got.vec.empty());
    hub.onRecord(rec(QStringLiteral("B"), 0, true), 5000);
    REQUIRE(got.vec.size() == 1);
    CHECK(got.vec[0].bOk);
    CHECK(got.vec[0].bByCount);
    CHECK(got.vec[0].nCount == 1);
    hub.onRecord(rec(QStringLiteral("B"), 0, true), 6000);
    REQUIRE(got.vec.size() == 2);
    CHECK_FALSE(got.vec[1].bOk);
    CHECK(got.vec[1].bByCount);
    CHECK(got.vec[1].nCount == 2);
    CHECK(got.vec[1].lstNotOk == QStringList{QStringLiteral("A")});
    CHECK(got.vec[1].lstMissing.isEmpty());
    CHECK(got.nPass == 1);
    CHECK(got.nTotal == 2);
    // 20261026 ZJH 按计数也会超时：第 3 件只来 A，时限按 A 那条到的时刻算
    hub.onRecord(rec(QStringLiteral("A"), 0, true), 7000);
    hub.tick(7000 + 5000001);
    REQUIRE(got.vec.size() == 3);
    CHECK(got.vec[2].nCount == 3);
    CHECK(got.vec[2].lstMissing == QStringList{QStringLiteral("B")});
}

TEST_CASE("P2-e1 line verdict: once a participant's record has no part number the run aligns by count (records seen before count too; parts waiting by number are re-keyed, merged and judged when complete), sticky until reset") {
    LineVerdictHub hub;
    Got got;
    hub.setVerdictFn(got.fn());
    hub.reset({QStringLiteral("A"), QStringLiteral("B")}, 5000000);
    // 20261026 ZJH A 带件号（仿真相机）、B 不带（真相机）：A 的件号 11（OK）、12（NG）在等
    hub.onRecord(rec(QStringLiteral("A"), 11, true), 1000);
    hub.onRecord(rec(QStringLiteral("A"), 12, false), 2000);
    CHECK(hub.pendingCount() == 2);
    // 20261026 ZJH B 头一条不带号：改按计数——A 的两条是第 1、2 条，B 这条是第 1 条 → 第 1 件齐了、OK
    hub.onRecord(rec(QStringLiteral("B"), 0, true), 3000);
    REQUIRE(got.vec.size() == 1);
    CHECK(got.vec[0].bOk);
    CHECK(got.vec[0].bByCount);
    CHECK(got.vec[0].nCount == 1);
    CHECK(hub.pendingCount() == 1);   // 20261026 ZJH 第 2 件（A 的 NG）还在等 B
    hub.onRecord(rec(QStringLiteral("B"), 0, true), 4000);
    REQUIRE(got.vec.size() == 2);
    CHECK_FALSE(got.vec[1].bOk);
    CHECK(got.vec[1].nCount == 2);
    CHECK(got.vec[1].lstNotOk == QStringList{QStringLiteral("A")});
    // 20261026 ZJH 粘住：A 后面带号的也按计数（第 3 条）
    hub.onRecord(rec(QStringLiteral("A"), 13, true), 5000);
    hub.onRecord(rec(QStringLiteral("B"), 0, true), 6000);
    REQUIRE(got.vec.size() == 3);
    CHECK(got.vec[2].bByCount);
    CHECK(got.vec[2].nCount == 3);
    CHECK(got.vec[2].bOk);
    // 20261026 ZJH 换键时就凑齐的：A 号 1、B 号 2 各在等（号对不上），A 来一条不带号的 → 两条都是各自第 1 条，合成第 1 件当场判
    hub.reset({QStringLiteral("A"), QStringLiteral("B")}, 5000000);
    got.vec.clear();
    hub.onRecord(rec(QStringLiteral("A"), 1, true), 10000);
    hub.onRecord(rec(QStringLiteral("B"), 2, false), 11000);
    CHECK(got.vec.empty());
    hub.onRecord(rec(QStringLiteral("A"), 0, true), 12000);
    REQUIRE(got.vec.size() == 1);
    CHECK(got.vec[0].nCount == 1);
    CHECK(got.vec[0].lstNotOk == QStringList{QStringLiteral("B")});
    CHECK(hub.pendingCount() == 1);   // 20261026 ZJH A 这条是第 2 条，等 B
    // 20261026 ZJH 合并后的件按更早那条算时限：第 2 件从 12000 起等
    hub.tick(12000 + 5000001);
    REQUIRE(got.vec.size() == 2);
    CHECK(got.vec[1].nCount == 2);
    CHECK(got.vec[1].lstMissing == QStringList{QStringLiteral("B")});
    // 20261026 ZJH reset 之后重新按件号
    hub.reset({QStringLiteral("A"), QStringLiteral("B")}, 5000000);
    got.vec.clear();
    hub.onRecord(rec(QStringLiteral("A"), 3, true), 0);
    hub.onRecord(rec(QStringLiteral("B"), 3, true), 0);
    REQUIRE(got.vec.size() == 1);
    CHECK_FALSE(got.vec[0].bByCount);
    CHECK(got.vec[0].nPartNo == 3);
}

TEST_CASE("P2-e1 line verdict: records of non-participants are ignored, one participant judges nothing, the same station twice in a part counts once, reset clears counts and pending parts") {
    LineVerdictHub hub;
    Got got;
    hub.setVerdictFn(got.fn());
    hub.reset({QStringLiteral("A")}, 5000000);   // 20261026 ZJH 单工位：不判
    CHECK_FALSE(hub.active());
    hub.onRecord(rec(QStringLiteral("A"), 1, true), 0);
    CHECK(got.vec.empty());
    hub.reset({QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")}, 5000000);
    hub.onRecord(rec(QStringLiteral("X"), 1, true), 0);   // 20261026 ZJH 不是参与工位
    CHECK(hub.pendingCount() == 0);
    hub.onRecord(rec(QStringLiteral("A"), 1, true), 0);
    hub.onRecord(rec(QStringLiteral("A"), 1, false), 0);   // 20261026 ZJH 同一件同一工位第二条：认第一条
    hub.onRecord(rec(QStringLiteral("B"), 1, true), 0);
    CHECK(got.vec.empty());   // 20261026 ZJH 还缺 C
    hub.onRecord(rec(QStringLiteral("C"), 1, true), 0);
    REQUIRE(got.vec.size() == 1);
    CHECK(got.vec[0].bOk);   // 20261026 ZJH A 认的是第一条（OK）
    // 20261026 ZJH 计数从头算：reset 前 A 来过不带号的一条，reset 后 A、B、C 各一条是第 1 件
    hub.onRecord(rec(QStringLiteral("A"), 0, true), 0);
    hub.reset({QStringLiteral("A"), QStringLiteral("B")}, 5000000);
    CHECK(hub.pendingCount() == 0);
    CHECK(hub.totalCount() == 0);
    hub.onRecord(rec(QStringLiteral("A"), 0, true), 0);
    hub.onRecord(rec(QStringLiteral("B"), 0, true), 0);
    REQUIRE(got.vec.size() == 2);
    CHECK(got.vec[1].nCount == 1);
    // 20261026 ZJH 某工位一直不出记录：在等的攒到 256 件，再来一件时最早那件当场判 NG（点名缺 B），不攒内存
    hub.reset({QStringLiteral("A"), QStringLiteral("B")}, 5000000);
    got.vec.clear();
    for (quint64 i = 1; i <= 256; ++i) hub.onRecord(rec(QStringLiteral("A"), i, true), 0);
    CHECK(got.vec.empty());
    CHECK(hub.pendingCount() == 256);
    hub.onRecord(rec(QStringLiteral("A"), 257, true), 0);
    REQUIRE(got.vec.size() == 1);
    CHECK(got.vec[0].nPartNo == 1);
    CHECK(got.vec[0].lstMissing == QStringList{QStringLiteral("B")});
    CHECK(hub.pendingCount() == 256);
}

TEST_CASE("P2-e1 line verdict stations and timeout: local triggered inspection and assembly stations in solution order (hardware, IO, sync triggers too); slave-run, continuous and assembly-generated position / record stations are not counted; the timeout is max(5 s, twice the longest trigger timeout) unless the solution sets lineVerdictTimeoutMs") {
    Solution sol = Solution::makeEmpty(QStringLiteral("线"));   // 20261026 ZJH 空方案
    StationDef a = Solution::makeInspectionStation(QStringLiteral("A"), {QStringLiteral("C1")});
    a.trigger = TriggerMode::Software;   // 20261026 ZJH 新建的缺省连续采集：改成软触发才算
    a.nTriggerTimeoutMs = 4000;
    StationDef live = Solution::makeInspectionStation(QStringLiteral("看图"), {QStringLiteral("C5")});   // 20261026 ZJH 连续采集：不算
    StationDef slave = Solution::makeInspectionStation(QStringLiteral("从机工位"), {QStringLiteral("C2")});
    slave.strExecutor = QStringLiteral("slave:s1");   // 20261026 ZJH 从机执行
    StationDef pos = Solution::makeInspectionStation(QStringLiteral("装配1·目标1"), {QStringLiteral("C3")});
    pos.extra.insert(QStringLiteral("assemblyOwner"), QStringLiteral("装配1"));   // 20261026 ZJH 装配生成的位置工位
    StationDef b = Solution::makeInspectionStation(QStringLiteral("B"), {QStringLiteral("C4")});
    b.trigger = TriggerMode::Hardware;   // 20261026 ZJH 硬触发：算
    b.nTriggerTimeoutMs = 1000;
    StationDef asmSt = Solution::makeInspectionStation(QStringLiteral("装配1"), {});   // 20261026 ZJH 装配工位（软触发：节拍由触发中枢发）：算
    asmSt.trigger = TriggerMode::Software;
    asmSt.extra.insert(QLatin1String(kAssemblyKey), QJsonObject());
    StationDef recSt = Solution::makeInspectionStation(QStringLiteral("装配1·目标1·记录"), {QStringLiteral("C3")});   // 20261026 ZJH 记录工位：不算
    recSt.trigger = TriggerMode::Software;
    recSt.extra.insert(QStringLiteral("assemblyRecordOwner"), QStringLiteral("装配1"));
    StationDef io = Solution::makeInspectionStation(QStringLiteral("IO"), {QStringLiteral("C6")});   // 20261026 ZJH IO 触发：算
    io.trigger = TriggerMode::Io;
    StationDef sync = Solution::makeInspectionStation(QStringLiteral("同步"), {QStringLiteral("C7")});   // 20261026 ZJH 硬触发同步：算
    sync.trigger = TriggerMode::HwSync;
    pos.trigger = TriggerMode::Software;   // 20261026 ZJH 位置工位本来就是软触发：照样不算
    sol.stations << a << slave << live << pos << b << asmSt << recSt << io << sync;
    const QStringList lst = lineVerdictStations(sol);
    CHECK(lst == (QStringList{QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("装配1"), QStringLiteral("IO"), QStringLiteral("同步")}));
    CHECK(lineVerdictTimeoutUs(sol, lst) == 8000000);   // 20261026 ZJH 2 × 4000 ms
    CHECK(lineVerdictTimeoutUs(sol, {QStringLiteral("B")}) == 5000000);   // 20261026 ZJH 托底 5 s
    // 20261026 ZJH 评审 I5：方案写了时限（工位之间输送比 5 s 久）：用它
    sol.extra.insert(QLatin1String(kLineVerdictTimeoutKey), 12000);
    CHECK(lineVerdictTimeoutUs(sol, lst) == 12000000);
    sol.extra.insert(QLatin1String(kLineVerdictTimeoutKey), 0);   // 20261026 ZJH 0 = 没写：照算
    CHECK(lineVerdictTimeoutUs(sol, lst) == 8000000);
}

TEST_CASE("P2-e1 line verdict bar text: OK by part number, NG naming NG and missing stations by count, with the line pass / total") {
    LineVerdict ok;   // 20261026 ZJH 按件号 OK
    ok.bOk = true;
    ok.nPartNo = 42;
    const QString strOk = quartz::ui::lineVerdictBarText(ok, 40, 42);
    CHECK(strOk.contains(QStringLiteral("42")));
    CHECK(strOk.contains(QStringLiteral("OK")));
    CHECK(strOk.contains(QStringLiteral("按件号")));
    CHECK(strOk.contains(QStringLiteral("40")));
    LineVerdict ng;   // 20261026 ZJH 按计数 NG：B NG、缺 C
    ng.bByCount = true;
    ng.nCount = 17;
    ng.lstNotOk = {QStringLiteral("B")};
    ng.lstMissing = {QStringLiteral("C")};
    const QString strNg = quartz::ui::lineVerdictBarText(ng, 15, 17);
    CHECK(strNg.contains(QStringLiteral("NG")));
    CHECK(strNg.contains(QStringLiteral("第 17 件")));
    CHECK(strNg.contains(QStringLiteral("按计数")));
    CHECK(strNg.contains(QStringLiteral("B")));
    CHECK(strNg.contains(QStringLiteral("缺")));
    CHECK(strNg.contains(QStringLiteral("C")));
}

// 20261026 ZJH 评审补：换键合并时等的时间从更早的那条算；一样早的按序号排（交出去的先后可复现）
TEST_CASE("P2-e1 line verdict re-key: a merged part waits from its earliest record and equal times are ordered by index") {
    LineVerdictHub hub;
    Got got;
    hub.setVerdictFn(got.fn());
    hub.reset({QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C"), QStringLiteral("D")}, 5000000);   // 20261026 ZJH 四个参与工位
    hub.onRecord(rec(QStringLiteral("A"), 1, true), 1000);   // 20261026 ZJH A 号 1（第 1 条）
    hub.onRecord(rec(QStringLiteral("B"), 2, true), 2000);   // 20261026 ZJH B 号 2（第 1 条）
    hub.onRecord(rec(QStringLiteral("C"), 0, true), 3000);   // 20261026 ZJH C 不带号：改按计数，三条都是第 1 条 → 第 1 件 {A, B, C} 从 1000 起等
    CHECK(got.vec.empty());
    CHECK(hub.pendingCount() == 1);
    hub.tick(1000 + 5000001);   // 20261026 ZJH 从最早那条（1000）算已经超时
    REQUIRE(got.vec.size() == 1);
    CHECK(got.vec[0].nCount == 1);
    CHECK(got.vec[0].lstMissing == QStringList{QStringLiteral("D")});
    // 20261026 ZJH 一样早：A 同一时刻带号 1、2 两条（第 1、2 条），B 不带号 → 第 1、2 件都从 1000 起等，到点按序号先后判
    hub.reset({QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")}, 5000000);
    got.vec.clear();
    hub.onRecord(rec(QStringLiteral("A"), 2, true), 1000);
    hub.onRecord(rec(QStringLiteral("A"), 1, false), 1000);
    hub.onRecord(rec(QStringLiteral("B"), 0, true), 1500);
    hub.tick(1000 + 5000001);
    REQUIRE(got.vec.size() == 2);
    CHECK(got.vec[0].nCount == 1);
    CHECK(got.vec[1].nCount == 2);
    CHECK(got.vec[1].lstNotOk == QStringList{QStringLiteral("A")});   // 20261026 ZJH 第 2 条是 NG 的那条
}

// 20261026 ZJH 评审 I4：号复用（交过这一件的工位又来同一个号）当新的一件；没交过的工位晚到丢掉、计数；同件重复计数
TEST_CASE("P2-e1 line verdict: a station that already gave a judged part number starting it again is a new part (reused numbers), a late record from a station that did not is dropped and counted, a duplicate in a pending part is counted") {
    LineVerdictHub hub;
    Got got;
    hub.setVerdictFn(got.fn());
    hub.reset({QStringLiteral("A"), QStringLiteral("B")}, 5000000);
    hub.onRecord(rec(QStringLiteral("A"), 5, true), 0);
    hub.onRecord(rec(QStringLiteral("B"), 5, true), 0);
    REQUIRE(got.vec.size() == 1);
    // 20261026 ZJH 托盘位循环：号 5 又来了一轮——新的一件
    hub.onRecord(rec(QStringLiteral("A"), 5, false), 10);
    CHECK(hub.pendingCount() == 1);
    hub.onRecord(rec(QStringLiteral("B"), 5, true), 20);
    REQUIRE(got.vec.size() == 2);
    CHECK(got.vec[1].lstNotOk == QStringList{QStringLiteral("A")});
    CHECK(hub.lateCount() == 0);
    // 20261026 ZJH 号 6 只来了 A、超时判 NG；B 晚到：丢、计一条
    hub.onRecord(rec(QStringLiteral("A"), 6, true), 100);
    hub.tick(100 + 5000001);
    REQUIRE(got.vec.size() == 3);
    hub.onRecord(rec(QStringLiteral("B"), 6, true), 6000000);
    CHECK(hub.pendingCount() == 0);
    CHECK(hub.lateCount() == 1);
    // 20261026 ZJH 号 7：A 在等时又来一条——认第一条、计一条重复
    hub.onRecord(rec(QStringLiteral("A"), 7, true), 7000000);
    hub.onRecord(rec(QStringLiteral("A"), 7, false), 7000001);
    CHECK(hub.duplicateCount() == 1);
    CHECK(hub.pendingCount() == 1);
    // 20261026 ZJH 清零：计数归零
    hub.reset({QStringLiteral("A"), QStringLiteral("B")}, 5000000);
    CHECK(hub.lateCount() == 0);
    CHECK(hub.duplicateCount() == 0);
}

// 20261026 ZJH 评审：记住的已判键只留最近 512 个——更早的那件晚到的记录当新的一件
TEST_CASE("P2-e1 line verdict: judged keys are remembered for the last 512 parts only") {
    LineVerdictHub hub;
    Got got;
    hub.setVerdictFn(got.fn());
    hub.reset({QStringLiteral("A"), QStringLiteral("B")}, 5000000);
    hub.onRecord(rec(QStringLiteral("A"), 1, true), 0);   // 20261026 ZJH 号 1 只来 A，超时判掉
    hub.tick(5000001);
    REQUIRE(got.vec.size() == 1);
    for (quint64 i = 2; i <= 512; ++i) {   // 20261026 ZJH 再判 511 件：号 1 还记着（一共 512 个）
        hub.onRecord(rec(QStringLiteral("A"), i, true), 6000000);
        hub.onRecord(rec(QStringLiteral("B"), i, true), 6000000);
    }
    hub.onRecord(rec(QStringLiteral("B"), 1, true), 6000001);   // 20261026 ZJH 号 1 的 B 晚到：还记着，丢
    CHECK(hub.pendingCount() == 0);
    CHECK(hub.lateCount() == 1);
    hub.onRecord(rec(QStringLiteral("A"), 513, true), 6000002);   // 20261026 ZJH 再判一件：号 1 被挤出去
    hub.onRecord(rec(QStringLiteral("B"), 513, true), 6000002);
    hub.onRecord(rec(QStringLiteral("B"), 1, true), 6000003);   // 20261026 ZJH 号 1 的 B 再来：不认得了，当新的一件
    CHECK(hub.pendingCount() == 1);
    CHECK(hub.lateCount() == 1);
}

// 20261026 ZJH 评审 I2 / I6：清零交段号与参与工位（锁外调）、结论带段号；停线时在等的作废、不判、累计留着
TEST_CASE("P2-e1 line verdict: reset reports the participants and a new generation outside the lock and verdicts carry it; stopping drops pending parts without judging them and keeps the totals") {
    LineVerdictHub hub;
    Got got;
    hub.setVerdictFn(got.fn());
    QStringList lstGot;      // 20261026 ZJH 换段回调交来的参与工位
    quint64 nGenGot = 0;     // 20261026 ZJH 交来的段号
    hub.setResetFn([&](const QStringList& lst, quint64 nGen) {
        lstGot = lst;
        nGenGot = nGen;
        CHECK(hub.generation() == nGen);   // 20261026 ZJH 锁外调：这里再取锁不死锁
    });
    hub.reset({QStringLiteral("A"), QStringLiteral("B")}, 5000000);
    CHECK(lstGot == (QStringList{QStringLiteral("A"), QStringLiteral("B")}));
    const quint64 nGen1 = nGenGot;
    hub.reset({QStringLiteral("A"), QStringLiteral("B")}, 5000000);
    CHECK(nGenGot == nGen1 + 1);   // 20261026 ZJH 每段加一
    hub.onRecord(rec(QStringLiteral("A"), 1, true), 0);
    hub.onRecord(rec(QStringLiteral("B"), 1, true), 0);
    REQUIRE(got.vec.size() == 1);
    CHECK(got.vec[0].nGeneration == nGenGot);
    // 20261026 ZJH 停线：半截的件不判，定时器之后也不判
    hub.onRecord(rec(QStringLiteral("A"), 2, true), 10);
    hub.stopped();
    CHECK(hub.pendingCount() == 0);
    hub.tick(10 + 5000001);
    CHECK(got.vec.size() == 1);
    CHECK(hub.totalCount() == 1);   // 20261026 ZJH 累计留着
}

// 20261026 ZJH 评审：工位线程并发交记录 + 定时器推：每件判一次、累计对得上
TEST_CASE("P2-e1 line verdict concurrency: four station threads and a ticking thread judge every part exactly once") {
    LineVerdictHub hub;
    std::atomic<int> nGot{0};   // 20261026 ZJH 收到的结论条数
    hub.setVerdictFn([&nGot](const LineVerdict&, quint64, quint64) { nGot.fetch_add(1); });
    const QStringList lstSt{QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C"), QStringLiteral("D")};
    hub.reset(lstSt, 60000000);   // 20261026 ZJH 时限 60 s：并发期间不超时
    constexpr quint64 kParts = 200;   // 20261026 ZJH 每个工位交 200 件（不到在等上限 256：线程快慢差得再多也不触发上限强判）
    std::vector<std::thread> vecTh;   // 20261026 ZJH 工位线程
    for (const QString& strSt : lstSt) {
        vecTh.emplace_back([&hub, strSt] {
            for (quint64 i = 1; i <= kParts; ++i) hub.onRecord(rec(strSt, i, true), 0);
        });
    }
    std::atomic<bool> bStop{false};   // 20261026 ZJH 定时器线程收手
    std::thread thTick([&hub, &bStop] {
        while (!bStop.load()) hub.tick(1000);   // 20261026 ZJH 不到时限：什么都不判，只是抢锁
    });
    for (std::thread& th : vecTh) th.join();
    bStop.store(true);
    thTick.join();
    CHECK(nGot.load() == static_cast<int>(kParts));
    CHECK(hub.totalCount() == kParts);
    CHECK(hub.passCount() == kParts);
    CHECK(hub.pendingCount() == 0);
}
