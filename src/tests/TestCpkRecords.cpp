// 20261109 ZJH CPK 统计 P1（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §4）：从记录库读一个工位的逐件检查项值。
// 真 RecordStore 造库（写库线程写、排空提交），再用只读连接读：写进去的值逐件读得回来（时间升序）、按工位筛、中止 / 没帧的不算、
// 分穴合并、null 跳过、最近 N 件、时间范围、上限截断并标出、库不在不算错、写端开着照样读、取消就交回。
// 用例名以「CPK1 」开头（ASCII，变异脚本按它过滤）
#include <doctest/doctest.h>

#include "CpkRecords.h"   // 被测
#include "RecordStore.h"  // 造库

#include <QDateTime>
#include <QTemporaryDir>
#include <atomic>
#include <cmath>
#include <limits>

using namespace quartz;
using namespace quartz::app;

namespace {

// 20261109 ZJH 一条检查项
abi::CheckItem rec(const QString& strNode, const QString& strName, double dValue, int nInstance = -1, bool bCavity = false) {
    abi::CheckItem c;
    c.strNode = strNode;
    c.strName = strName;
    c.dValue = dValue;
    c.nInstance = nInstance;
    c.bCavity = bCavity;
    c.bOk = true;
    return c;
}

// 20261109 ZJH 一行运行记录
RunRow cpkRow(const QString& strStation, qint64 nTs, const QVector<abi::CheckItem>& vecItems, bool bAborted = false, bool bHasFrame = true) {
    RunRow r;
    r.nTsMs = nTs;
    r.strStation = strStation;
    r.strRecipe = QStringLiteral("配方甲");
    r.bOk = true;
    r.bAborted = bAborted;
    r.bHasFrame = bHasFrame;
    r.strOrigin = QStringLiteral("camera");
    r.items = vecItems;
    return r;
}

// 20261109 ZJH 一条检查项类统计项
vision::CpkItem item(const QString& strId, const QString& strNode, const QString& strKey) {
    vision::CpkItem it;
    it.strId = strId;
    it.strStation = QStringLiteral("S1");
    it.strNode = strNode;
    it.strKey = strKey;
    return it;
}

// 20261109 ZJH 第 n 件的时刻（2026-11-09 08:00 起每件一秒）
qint64 ts(int n) { return QDateTime(QDate(2026, 11, 9), QTime(8, 0)).toMSecsSinceEpoch() + 1000LL * n; }

// 20261109 ZJH 第 n 件的值（逐件不同，读回来能逐件对）
double val(int n) { return 10.0 + 0.01 * n; }

}   // namespace

TEST_CASE("CPK1 fetchCpkRecords: the values written are read back part by part, oldest first; station filter, aborted / frameless skipped, cavities merged, null skipped") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strDb = tmp.path() + QStringLiteral("/db/records.sqlite");
    RecordStore::Config cfg;
    cfg.strDbPath = strDb;
    cfg.nRecordDays = 0;   // 20261109 ZJH 不修剪（时刻是写死的日期）
    RecordStore store(cfg);
    REQUIRE(store.start());
    const double dNan = std::numeric_limits<double>::quiet_NaN();
    // 20261109 ZJH S1 写 10 件：找圆·直径（单个）、卡尺·宽度（两个穴，第 4 件的第二穴量不到 = NaN → 库里 null）
    for (int n = 0; n < 10; ++n) {
        const QVector<abi::CheckItem> vec{rec(QStringLiteral("找圆"), QStringLiteral("直径"), val(n)),
                                          rec(QStringLiteral("卡尺"), QStringLiteral("宽度"), 2.0 + n, 0, true),
                                          rec(QStringLiteral("卡尺"), QStringLiteral("宽度"), n == 4 ? dNan : 3.0 + n, 1, true)};
        REQUIRE(store.submit(RecordOp::insert(cpkRow(QStringLiteral("S1"), ts(n), vec))));
    }
    REQUIRE(store.submit(RecordOp::insert(cpkRow(QStringLiteral("S1"), ts(20), {rec(QStringLiteral("找圆"), QStringLiteral("直径"), 99.0)}, true))));          // 20261109 ZJH 中止
    REQUIRE(store.submit(RecordOp::insert(cpkRow(QStringLiteral("S1"), ts(21), {rec(QStringLiteral("找圆"), QStringLiteral("直径"), 98.0)}, false, false))));   // 20261109 ZJH 没帧
    REQUIRE(store.submit(RecordOp::insert(cpkRow(QStringLiteral("S2"), ts(22), {rec(QStringLiteral("找圆"), QStringLiteral("直径"), 97.0)}))));                // 20261109 ZJH 别的工位
    REQUIRE(store.submit(RecordOp::insert(cpkRow(QStringLiteral("S1"), ts(23), {}))));   // 20261109 ZJH 没有检查项的一件（items 列 NULL）：照样算一件
    store.stop();   // 20261109 ZJH 排空、提交
    RecordStore writer(cfg);   // 20261109 ZJH 写端重新开着（只读连接照样读、不抢写锁）
    REQUIRE(writer.start());

    ui::CpkFetchRequest req;
    req.strStation = QStringLiteral("S1");
    req.vecItems = {item(QStringLiteral("cA"), QStringLiteral("找圆"), QStringLiteral("直径")), item(QStringLiteral("cB"), QStringLiteral("卡尺"), QStringLiteral("宽度"))};
    const std::atomic_bool bNoCancel{false};
    const ui::CpkFetchResult res = fetchCpkRecords(strDb, req, bNoCancel);
    INFO(res.strError.toStdString());
    REQUIRE(res.bOk);
    CHECK_FALSE(res.bTruncated);
    REQUIRE(res.vecParts.size() == 11);   // 20261109 ZJH 10 件 + 没有检查项的那一件（中止、没帧、别的工位不算）
    for (int n = 0; n < 10; ++n) {   // 20261109 ZJH 逐件对：时刻、直径、宽度两个穴（第 4 件只剩第一穴）
        const ui::CpkPart& p = res.vecParts.at(n);
        CHECK(p.nTsMs == ts(n));
        REQUIRE(p.vecValues.size() == 2);
        CHECK(p.vecValues.at(0) == QVector<double>{val(n)});
        CHECK(p.vecValues.at(1) == (n == 4 ? QVector<double>{2.0 + n} : QVector<double>{2.0 + n, 3.0 + n}));
    }
    CHECK(res.vecParts.at(10).nTsMs == ts(23));
    CHECK(res.vecParts.at(10).vecValues == QVector<QVector<double>>(2));
    REQUIRE(res.vecSeen.size() == 2);   // 20261109 ZJH 见过的检查项：找圆·直径、卡尺·宽度
    CHECK(res.vecSeen.at(1).strItem == QStringLiteral("宽度"));

    SUBCASE("last N parts: the newest N, still oldest first") {
        ui::CpkFetchRequest r2 = req;
        r2.nLastN = 3;
        const ui::CpkFetchResult res2 = fetchCpkRecords(strDb, r2, bNoCancel);
        REQUIRE(res2.bOk);
        CHECK_FALSE(res2.bTruncated);   // 20261109 ZJH 最近 N 件本来就只要 N 件：不算截断
        REQUIRE(res2.vecParts.size() == 3);
        CHECK(res2.vecParts.at(0).nTsMs == ts(8));
        CHECK(res2.vecParts.at(1).nTsMs == ts(9));
        CHECK(res2.vecParts.at(2).nTsMs == ts(23));
    }
    SUBCASE("time range: from and to are inclusive") {
        ui::CpkFetchRequest r3 = req;
        r3.nFromMs = ts(2);
        r3.nToMs = ts(5);
        const ui::CpkFetchResult res3 = fetchCpkRecords(strDb, r3, bNoCancel);
        REQUIRE(res3.bOk);
        REQUIRE(res3.vecParts.size() == 4);
        CHECK(res3.vecParts.first().nTsMs == ts(2));
        CHECK(res3.vecParts.last().nTsMs == ts(5));
        CHECK(res3.vecParts.at(2).vecValues.at(1) == QVector<double>{6.0});   // 20261109 ZJH 第 4 件：null 跳过
    }
    SUBCASE("over the cap: the newest are kept and the result says it was truncated") {
        ui::CpkFetchRequest r4 = req;
        r4.nMaxRows = 4;
        const ui::CpkFetchResult res4 = fetchCpkRecords(strDb, r4, bNoCancel);
        REQUIRE(res4.bOk);
        CHECK(res4.bTruncated);
        REQUIRE(res4.vecParts.size() == 4);
        CHECK(res4.vecParts.first().nTsMs == ts(7));
        CHECK(res4.vecParts.last().nTsMs == ts(23));
        ui::CpkFetchRequest r5 = req;   // 20261109 ZJH 最近 N 件超过上限：也按上限截断并标出
        r5.nMaxRows = 4;
        r5.nLastN = 6;
        const ui::CpkFetchResult res5 = fetchCpkRecords(strDb, r5, bNoCancel);
        CHECK(res5.bTruncated);
        CHECK(res5.vecParts.size() == 4);
        ui::CpkFetchRequest r6 = req;   // 20261109 ZJH 正好等于上限：不截断
        r6.nMaxRows = 11;
        CHECK_FALSE(fetchCpkRecords(strDb, r6, bNoCancel).bTruncated);
    }
    SUBCASE("cancelled: nothing half-read is handed back") {
        const std::atomic_bool bCancel{true};
        const ui::CpkFetchResult res7 = fetchCpkRecords(strDb, req, bCancel);
        CHECK_FALSE(res7.bOk);
        CHECK(res7.vecParts.isEmpty());
    }
    writer.stop();
}

TEST_CASE("CPK1 fetchCpkRecords: no database file yet is an empty success; no path is an error") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    ui::CpkFetchRequest req;
    req.strStation = QStringLiteral("S1");
    const std::atomic_bool bNoCancel{false};
    const ui::CpkFetchResult res = fetchCpkRecords(tmp.path() + QStringLiteral("/db/records.sqlite"), req, bNoCancel);
    CHECK(res.bOk);
    CHECK(res.vecParts.isEmpty());
    const ui::CpkFetchResult resNoPath = fetchCpkRecords(QString(), req, bNoCancel);
    CHECK_FALSE(resNoPath.bOk);
    CHECK_FALSE(resNoPath.strError.isEmpty());
}
