// 20260927 ZJH ① 结果落库：RecordStore（Qt6::Sql + QSQLITE）。判据——
//   ① 插行读得回：列、day（本地日期）、无图写 NULL、检查项 JSON（NaN 写 null、不限的上下限不写）、失败节点 JSON；
//   ② **不 stop 也看得到**：队列一空就提交（停线几小时进程一崩也不丢最后一批）；
//   ③ 图状态回报只改「已交写」的行；清盘回报按实际删掉的路径逐条标「已清理」；
//   ④ 修剪：按保留天数删、「留 N 天」= 今天与之前 N-1 天；日期无效（时钟前跳暂停）时一行不删；
//   ⑤ 新版本写的库本版不写；目录建不出来如实计数、不崩；
//   ⑥ 新库是增量回收 + WAL；停下之后连接一条不留；
//   ⑦ 部署：quartz_tests.exe 旁有 sqldrivers/qsqlite(d).dll（开发机装了 Qt，漏拷也能跑——必须单独钉住）。
#include "RecordStore.h"
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QThread>
#include <algorithm>   // 20261027 ZJH std::min（④ 每条等到的修剪片数）
#include <cmath>
#include <limits>

using namespace quartz::app;

namespace {

bool waitUntil(const std::function<bool()>& pred, int nTimeoutMs) {
    QElapsedTimer t;
    t.start();
    while (!pred() && t.elapsed() < nTimeoutMs) QThread::msleep(5);
    return pred();
}

// 20260927 ZJH 测试线程上的只读连接（WAL 下读不挡写）；每次用完就关，连接名唯一
struct Reader {
    QString strConn;
    QSqlDatabase db;
    explicit Reader(const QString& strPath) {
        static int s_n = 0;
        strConn = QStringLiteral("test_reader_%1").arg(++s_n);
        db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), strConn);
        db.setDatabaseName(strPath);
        db.open();
    }
    ~Reader() {
        db.close();
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(strConn);
    }
    int count(const QString& strWhere = QString()) {
        QSqlQuery q(db);
        if (!q.exec(QStringLiteral("SELECT COUNT(*) FROM runs") + (strWhere.isEmpty() ? QString() : QStringLiteral(" WHERE ") + strWhere))) return -1;
        return q.next() ? q.value(0).toInt() : -1;
    }
    QVariant scalar(const QString& strSql) {
        QSqlQuery q(db);
        if (!q.exec(strSql) || !q.next()) return QVariant();
        return q.value(0);
    }
};

RunRow makeRow(const QString& strStation, quint64 nSeq, bool bOk, qint64 nTsMs) {
    RunRow r;
    r.nTsMs = nTsMs;
    r.strStation = strStation;
    r.strRecipe = QStringLiteral("方案A");
    r.nRunSeq = nSeq;
    r.nFrameId = nSeq + 100;
    r.nPartNo = nSeq + 1000;
    r.bOk = bOk;
    r.bHasFrame = true;
    r.strOrigin = QStringLiteral("camera");
    r.strTrigger = QStringLiteral("continuous");
    r.nTotalUs = 1234;
    return r;
}

qint64 msOf(int y, int m, int d, int hh = 12) {
    return QDateTime(QDate(y, m, d), QTime(hh, 0)).toMSecsSinceEpoch();   // 本地时间
}

// 20261027 ZJH 「今天」钉死在 09-29：用例的行写死在 09-27…09-29，缺省留 30 天，开库即挂一轮修剪（第一次空闲提交完紧接着删过期行）。
// 不钉的话修剪按真实日期算——10-27 起 09-27 的行一提交就被删掉（①② 读不到，只有恰好在「提交」与「删行」之间读才绿，约 1/3 红），
// ⑤b（09-28）、P5d（09-29）随后两天跟着必红。钉住后修剪照常跑、一行不删；④ 自己注入日期，不受影响
RecordStore::Config cfgFor(const QString& strDir) {
    RecordStore::Config cfg;
    cfg.strDbPath = strDir + QStringLiteral("/db/records.sqlite");
    cfg.fnToday = [] { return QDate(2026, 9, 29); };   // 20261027 ZJH 修剪用的「今天」：与行日期同一时段，留 30 天时截止日是 08-31
    return cfg;
}

}

TEST_CASE("写库 ①②: 插行读得回，且不 stop 也看得到（空闲即提交）") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    RecordStore store(cfgFor(tmp.path()));
    REQUIRE(store.start());

    RunRow rOk = makeRow(QStringLiteral("工位1"), 1, true, msOf(2026, 9, 27, 14));
    quartz::abi::CheckItem it1;
    it1.strNode = QStringLiteral("找圆");
    it1.strName = QStringLiteral("直径");
    it1.strSource = QStringLiteral("找圆.diameter");
    it1.dValue = 12.5;
    it1.dMin = 12.0;
    it1.dMax = 13.0;
    it1.strUnit = QStringLiteral("mm");
    it1.bOk = true;
    quartz::abi::CheckItem it2;
    it2.strNode = QStringLiteral("卡尺");
    it2.strName = QStringLiteral("宽度");
    it2.dValue = std::numeric_limits<double>::quiet_NaN();   // 量不到边
    it2.bOk = false;                                          // 上下限不限（±1e9 哨兵）
    rOk.items = {it1, it2};
    rOk.strImage = QStringLiteral("images/2026-09-27/工位1/OK/OK_140000_000_P1001_S1.jpg");
    rOk.imageState = ImageState::Queued;
    RunRow rNg = makeRow(QStringLiteral("工位1"), 2, false, msOf(2026, 9, 27, 14));
    quartz::vision::NodeBrief nb;
    nb.strNode = QStringLiteral("找圆");
    nb.status = quartz::abi::ToolStatus::Failed;
    nb.bOk = false;
    nb.strError = QStringLiteral("没找到圆");
    quartz::vision::NodeBrief nbOk;
    nbOk.strNode = QStringLiteral("图像源");
    nbOk.bOk = true;
    rNg.nodes = {nbOk, nb};
    RunRow rTimeout = makeRow(QStringLiteral("工位2"), 3, false, msOf(2026, 9, 27, 14));
    rTimeout.bHasFrame = false;
    REQUIRE(store.submit(RecordOp::insert(rOk)));
    REQUIRE(store.submit(RecordOp::insert(rNg)));
    REQUIRE(store.submit(RecordOp::insert(rTimeout)));

    // 20260927 ZJH 不 stop：只等写库线程把队列写空——空闲钩子必须已经提交，另一个连接才读得到
    REQUIRE(waitUntil([&store] { return store.stats().sink.nWritten == 3; }, 10000));
    const QString strDb = tmp.path() + QStringLiteral("/db/records.sqlite");
    {
        Reader rd(strDb);
        REQUIRE(waitUntil([&rd] { return rd.count() == 3; }, 5000));
        CHECK(rd.count(QStringLiteral("day = '2026-09-27'")) == 3);
        CHECK(rd.count(QStringLiteral("image IS NULL")) == 2);   // 无图写 NULL，不写空串
        CHECK(rd.scalar(QStringLiteral("SELECT image_state FROM runs WHERE run_seq = 1")).toInt() == 1);
        CHECK(rd.scalar(QStringLiteral("SELECT part_no FROM runs WHERE run_seq = 2")).toLongLong() == 1002);
        CHECK(rd.scalar(QStringLiteral("SELECT has_frame FROM runs WHERE run_seq = 3")).toInt() == 0);
        CHECK(rd.scalar(QStringLiteral("SELECT recipe FROM runs WHERE run_seq = 1")).toString() == QStringLiteral("方案A"));
        // 20260927 ZJH 检查项 JSON：NaN 写 null；不限的上下限不写
        const QJsonArray arr = QJsonDocument::fromJson(rd.scalar(QStringLiteral("SELECT items FROM runs WHERE run_seq = 1")).toString().toUtf8()).array();
        REQUIRE(arr.size() == 2);
        CHECK(arr[0].toObject().value(QStringLiteral("i")).toString() == QStringLiteral("直径"));
        CHECK(arr[0].toObject().value(QStringLiteral("v")).toDouble() == doctest::Approx(12.5));
        CHECK(arr[0].toObject().value(QStringLiteral("lo")).toDouble() == doctest::Approx(12.0));
        CHECK(arr[0].toObject().value(QStringLiteral("u")).toString() == QStringLiteral("mm"));
        CHECK(arr[1].toObject().value(QStringLiteral("v")).isNull());
        CHECK_FALSE(arr[1].toObject().contains(QStringLiteral("lo")));
        CHECK(arr[1].toObject().value(QStringLiteral("ok")).toInt() == 0);
        // 20260927 ZJH 失败节点只收没通过的
        const QJsonArray arrF = QJsonDocument::fromJson(rd.scalar(QStringLiteral("SELECT fails FROM runs WHERE run_seq = 2")).toString().toUtf8()).array();
        REQUIRE(arrF.size() == 1);
        CHECK(arrF[0].toObject().value(QStringLiteral("e")).toString() == QStringLiteral("没找到圆"));
        CHECK(arrF[0].toObject().value(QStringLiteral("st")).toString() == QStringLiteral("Failed"));
        CHECK(rd.scalar(QStringLiteral("SELECT fails FROM runs WHERE run_seq = 1")).isNull());
    }
    store.stop();
    CHECK(store.stats().nCommitLost == 0);
    CHECK(store.stats().nPruned == 0);   // 20261027 ZJH 开库挂的那轮修剪跑过、一行没删（「今天」见 cfgFor）——行凭空消失时这里点名是修剪
}

TEST_CASE("写库 ③: 图状态回报只改「已交写」的行；清盘回报按路径逐条标") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    RecordStore store(cfgFor(tmp.path()));
    REQUIRE(store.start());
    const QString strA = QStringLiteral("images/2026-09-27/工位1/NG/NG_140000_000_S1.bmp");
    const QString strB = QStringLiteral("images/2026-09-27/工位1/NG/NG_140000_001_S2.bmp");
    const QString strC = QStringLiteral("images/2026-09-27/工位1/NG/NG_140000_002_S3.bmp");
    for (int i = 0; i < 3; ++i) {
        RunRow r = makeRow(QStringLiteral("工位1"), static_cast<quint64>(i + 1), false, msOf(2026, 9, 27));
        r.strImage = (i == 0 ? strA : i == 1 ? strB : strC);
        r.imageState = ImageState::Queued;
        REQUIRE(store.submit(RecordOp::insert(r)));
    }
    RunRow rRejected = makeRow(QStringLiteral("工位1"), 4, false, msOf(2026, 9, 27));
    rRejected.strImage = QStringLiteral("images/2026-09-27/工位1/NG/NG_140000_003_S4.bmp");
    rRejected.imageState = ImageState::Rejected;
    REQUIRE(store.submit(RecordOp::insert(rRejected)));
    REQUIRE(store.submit(RecordOp::imageState(strA, ImageState::Failed)));    // 写失败
    REQUIRE(store.submit(RecordOp::purge({strA, strB})));                    // 清盘：A 已失败不该变；B 变已清理
    REQUIRE(store.submit(RecordOp::imageState(rRejected.strImage, ImageState::Failed)));   // 被拒的行不该被改成失败
    store.stop();
    Reader rd(tmp.path() + QStringLiteral("/db/records.sqlite"));
    CHECK(rd.scalar(QStringLiteral("SELECT image_state FROM runs WHERE run_seq = 1")).toInt() == static_cast<int>(ImageState::Failed));
    CHECK(rd.scalar(QStringLiteral("SELECT image_state FROM runs WHERE run_seq = 2")).toInt() == static_cast<int>(ImageState::Purged));
    CHECK(rd.scalar(QStringLiteral("SELECT image_state FROM runs WHERE run_seq = 3")).toInt() == static_cast<int>(ImageState::Queued));
    CHECK(rd.scalar(QStringLiteral("SELECT image_state FROM runs WHERE run_seq = 4")).toInt() == static_cast<int>(ImageState::Rejected));
}

TEST_CASE("写库 ④: 按保留天数修剪；日期无效时一行不删") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    std::atomic<bool> bPaused{true};
    RecordStore::Config cfg = cfgFor(tmp.path());
    cfg.nRecordDays = 3;   // 20260927 ZJH 留 3 天 = 今天（10-10）、10-09、10-08；10-07 及以前删
    cfg.nPruneChunk = 2;   // 分片小一点，照住「一片删满就留着下次接着删」
    cfg.fnToday = [&bPaused] { return bPaused.load() ? QDate() : QDate(2026, 10, 10); };
    const QString strDb = tmp.path() + QStringLiteral("/db/records.sqlite");
    {
        RecordStore store(cfg);
        REQUIRE(store.start());
        const int arrDay[] = {5, 6, 7, 8, 9, 10};
        quint64 nSeq = 0;
        for (int d : arrDay) {
            for (int k = 0; k < 2; ++k) REQUIRE(store.submit(RecordOp::insert(makeRow(QStringLiteral("工位1"), ++nSeq, true, msOf(2026, 10, d)))));
        }
        REQUIRE(waitUntil([&store] { return store.stats().sink.nWritten == 12; }, 10000));
        QThread::msleep(200);
        CHECK(store.stats().nPruned == 0);   // 20260927 ZJH 暂停（日期无效）：一行不删
        store.stop();
    }
    {
        Reader rd(strDb);
        CHECK(rd.count() == 12);
    }
    bPaused = false;
    {
        // 20260927 ZJH 重开库：打开即挂一次修剪；空闲时分片删（每片 2 行，要删 6 行 = 3 片，要多次空闲）
        RecordStore store(cfg);
        REQUIRE(store.start());
        for (int k = 0; k < 6; ++k) {
            REQUIRE(store.submit(RecordOp::insert(makeRow(QStringLiteral("工位1"), 100 + static_cast<quint64>(k), true, msOf(2026, 10, 10)))));
            // 20261027 ZJH 每条之间留空闲、每次空闲删一片：等这条写完、且这次空闲把该删的一片删掉，再投下一条。
            // 原来固定 msleep(30)：负载下写库线程慢半拍，两条并成一批只空闲一次，片数凑不齐就永远停在 2 / 4（加压实测约一半红）
            const quint64 nWrittenWant = static_cast<quint64>(k + 1);                    // 20261027 ZJH 本库实例写到第几条
            const quint64 nPrunedWant = static_cast<quint64>(std::min(6, 2 * (k + 1)));  // 20261027 ZJH 前三次空闲各删一片（2 行），之后没得删
            REQUIRE(waitUntil([&store, nWrittenWant, nPrunedWant] {
                const RecordStore::Stats st = store.stats();
                return st.sink.nWritten == nWrittenWant && st.nPruned == nPrunedWant;
            }, 10000));
        }
        REQUIRE(waitUntil([&store] { return store.stats().nPruned == 6; }, 10000));
        store.stop();
    }
    Reader rd(strDb);
    CHECK(rd.count(QStringLiteral("day < '2026-10-08'")) == 0);
    CHECK(rd.count(QStringLiteral("day >= '2026-10-08'")) == 12);   // 10-08/09/10 原有 6 行 + 新写 6 行
}

TEST_CASE("写库 ⑤: 新版本的库不写；目录建不出来如实计数、不崩") {
    SUBCASE("新版本") {
        QTemporaryDir tmp;
        REQUIRE(tmp.isValid());
        const QString strDb = tmp.path() + QStringLiteral("/db/records.sqlite");
        REQUIRE(QDir().mkpath(tmp.path() + QStringLiteral("/db")));
        {
            Reader rd(strDb);
            QSqlQuery q(rd.db);
            REQUIRE(q.exec(QStringLiteral("CREATE TABLE meta(key TEXT PRIMARY KEY, value TEXT)")));
            REQUIRE(q.exec(QStringLiteral("INSERT INTO meta VALUES('schema', '99')")));
        }
        RecordStore store(cfgFor(tmp.path()));
        REQUIRE(store.start());
        store.submit(RecordOp::insert(makeRow(QStringLiteral("工位1"), 1, true, msOf(2026, 9, 27))));
        store.stop();
        const RecordStore::Stats st = store.stats();
        CHECK(st.sink.nWritten == 0);
        CHECK(st.sink.nFailed == 1);
        CHECK(st.strLastError.contains(QStringLiteral("新版本")));
    }
    SUBCASE("建不出目录") {
        RecordStore::Config cfg;
        cfg.strDbPath = QStringLiteral("Z:/definitely/not/here/db/records.sqlite");
        RecordStore store(cfg);
        REQUIRE(store.start());
        for (int i = 0; i < 5; ++i) store.submit(RecordOp::insert(makeRow(QStringLiteral("工位1"), static_cast<quint64>(i), true, msOf(2026, 9, 27))));
        store.stop();
        const RecordStore::Stats st = store.stats();
        CHECK(st.sink.nFailed == 5);
        CHECK_FALSE(st.bOpen);
        CHECK(st.nOpenFailures == 1);   // 20260927 ZJH 节流：10 s 内不重试打开，5 条只试了启动那一次
    }
}

TEST_CASE("写库 ⑥: 新库是增量回收 + WAL；停下之后连接一条不留") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const qsizetype nConnBefore = QSqlDatabase::connectionNames().size();   // 20260929 ZJH 起库前的连接数
    {
        RecordStore store(cfgFor(tmp.path()));
        REQUIRE(store.start());
        REQUIRE(store.submit(RecordOp::insert(makeRow(QStringLiteral("工位1"), 1, true, msOf(2026, 9, 27)))));
        REQUIRE(waitUntil([&store] { return store.stats().bOpen && store.stats().sink.nWritten == 1; }, 10000));
        CHECK(store.stats().nDbBytes > 0);
        store.stop();
        CHECK_FALSE(store.stats().bOpen);
    }
    CHECK(QSqlDatabase::connectionNames().size() == nConnBefore);   // 写库线程上建的连接在线程上关掉了
    Reader rd(tmp.path() + QStringLiteral("/db/records.sqlite"));
    CHECK(rd.scalar(QStringLiteral("PRAGMA auto_vacuum")).toInt() == 2);   // 增量回收：auto_vacuum 是第一句才设得进去
    CHECK(rd.scalar(QStringLiteral("PRAGMA journal_mode")).toString().toLower() == QStringLiteral("wal"));
}

TEST_CASE("写库 ⑦: 部署——测试程序旁有 sqldrivers 下的 SQLite 驱动") {
    // 20260927 ZJH 开发机装了 Qt，驱动能从 Qt 安装目录加载，漏拷也照样跑——现场机器上没有 Qt，漏拷的表现是
    // 运行时「QSQLITE driver not loaded」。这里直接看 POST_BUILD 有没有把它拷到程序旁
    const QString strDir = QCoreApplication::applicationDirPath() + QStringLiteral("/sqldrivers");
#ifdef QT_DEBUG
    CHECK(QFileInfo::exists(strDir + QStringLiteral("/qsqlited.dll")));
#else
    CHECK(QFileInfo::exists(strDir + QStringLiteral("/qsqlite.dll")));
#endif
    CHECK(QSqlDatabase::isDriverAvailable(QStringLiteral("QSQLITE")));
}

// 20260928 ZJH ④ 条件跳过（用户 09-27「跳过状态必须纳入审计」）：不适用的节点逐件留痕（skips 列，JSON：节点 + 原因）。
// 这一列是幂等补的可空列、不升 schema（Ruling ④-h）：老库（① 那一版写的、没有这一列）开库时补上，版本号不动，再开一次不报重复列
TEST_CASE("④ 写库: 不适用的节点逐件留痕；老库开库时幂等补列、不升 schema") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strDb = tmp.path() + QStringLiteral("/db/records.sqlite");
    QDir().mkpath(tmp.path() + QStringLiteral("/db"));
    {   // 按 ① 的建表语句造一个老库（没有 skips 列），里面已有一行
        Reader old(strDb);
        QSqlQuery q(old.db);
        REQUIRE(q.exec(QStringLiteral("CREATE TABLE meta(key TEXT PRIMARY KEY, value TEXT)")));
        REQUIRE(q.exec(QStringLiteral("INSERT INTO meta(key, value) VALUES('schema', '1')")));
        REQUIRE(q.exec(QStringLiteral("CREATE TABLE runs(id INTEGER PRIMARY KEY, ts_ms INTEGER NOT NULL, day TEXT NOT NULL, station TEXT NOT NULL, "
                                      "recipe TEXT, run_seq INTEGER, frame_id INTEGER, part_no INTEGER, ok INTEGER NOT NULL, aborted INTEGER NOT NULL, "
                                      "has_frame INTEGER NOT NULL, origin TEXT, trig TEXT, total_us INTEGER, image TEXT, "
                                      "image_state INTEGER NOT NULL DEFAULT 0, items TEXT, fails TEXT)")));
        REQUIRE(q.exec(QStringLiteral("INSERT INTO runs(ts_ms, day, station, ok, aborted, has_frame) VALUES(1, '2026-09-27', '工位1', 1, 0, 1)")));
    }
    for (int nRound = 0; nRound < 2; ++nRound) {   // 开两次：第二次看到列已在，不能再 ALTER（重复列会让库再也打不开）
        RecordStore::Config cfg = cfgFor(tmp.path());
        cfg.nRecordDays = 0;
        RecordStore store(cfg);
        REQUIRE_MESSAGE(store.start(), store.stats().strLastError.toStdString());
        RunRow r = makeRow(QStringLiteral("工位1"), 10 + nRound, true, msOf(2026, 9, 28, 9));
        quartz::vision::NodeBrief nbBranch;
        nbBranch.strNode = QStringLiteral("乙");
        nbBranch.status = quartz::abi::ToolStatus::Skipped;
        nbBranch.skipReason = quartz::vision::SkipReason::Branch;
        nbBranch.bOk = true;
        nbBranch.strError = QStringLiteral("不适用：条件「反面门」没放行（读到「正面」）");
        quartz::vision::NodeBrief nbOff = nbBranch;   // 停用的不记（配置状态，审计里有）
        nbOff.strNode = QStringLiteral("丙");
        nbOff.skipReason = quartz::vision::SkipReason::Disabled;
        quartz::vision::NodeBrief nbRan;
        nbRan.strNode = QStringLiteral("甲");
        nbRan.bOk = true;
        r.nodes = {nbRan, nbBranch, nbOff};
        REQUIRE(store.submit(RecordOp::insert(r)));
        REQUIRE(waitUntil([&store] { return store.stats().sink.nWritten == 1; }, 10000));
        store.stop();
    }
    Reader rd(strDb);
    CHECK(rd.count() == 3);   // 老行 + 两轮各一行
    // 20261109 ZJH CPK 统计 P2：skips 这一列照旧不单独升版本；P2 加 vals 列升到 schema 2——老库开库就到本版（同一份老库，版本号只能是本版）
    CHECK(rd.scalar(QStringLiteral("SELECT value FROM meta WHERE key = 'schema'")).toString() == QString::number(RecordStore::kSchemaVersion));
    CHECK(RecordStore::kSchemaVersion == 2);
    CHECK(rd.scalar(QStringLiteral("SELECT skips FROM runs WHERE run_seq IS NULL")).isNull());   // 老行：空
    const QJsonArray arr = QJsonDocument::fromJson(rd.scalar(QStringLiteral("SELECT skips FROM runs WHERE run_seq = 10")).toString().toUtf8()).array();
    REQUIRE(arr.size() == 1);   // 只记不适用的，停用的不记
    CHECK(arr[0].toObject().value(QStringLiteral("n")).toString() == QStringLiteral("乙"));
    CHECK(arr[0].toObject().value(QStringLiteral("e")).toString().contains(QStringLiteral("读到「正面」")));
}

// 20260928 ZJH ⑤b R13 逐个检测：检查项 JSON 每条加 k（1 起）/ cv（穴位）/ nt（原因）/ r / c（这一个的位置，一位小数）——只在有值时写，
// 不是逐个的项逐字同今天；R6：skips 列连「没有可测」一并记（与无头统计同一判据 skipIsPerPart），沿用上次不记
TEST_CASE("⑤b 写库: 逐个的检查项带 k / cv / nt / r / c，不是逐个的项不多键；skips 连「没有可测」一并记") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    RecordStore store(cfgFor(tmp.path()));
    REQUIRE(store.start());
    RunRow r = makeRow(QStringLiteral("工位1"), 1, false, msOf(2026, 9, 28, 20));
    quartz::abi::CheckItem itPlain;            // 不是逐个的：与今天逐字相同
    itPlain.strNode = QStringLiteral("找圆");
    itPlain.strName = QStringLiteral("直径");
    itPlain.dValue = 12.5;
    itPlain.bOk = true;
    quartz::abi::CheckItem itInst = itPlain;   // 变长逐个的第 3 个（0 起为 2）
    itInst.strNode = QStringLiteral("卡尺");
    itInst.strName = QStringLiteral("宽度");
    itInst.nInstance = 2;
    itInst.dInstRow = 123.456;
    itInst.dInstCol = 78.04;
    quartz::abi::CheckItem itHole = itInst;    // 穴位模式的第 1 个、没跑成补的占位：没有位置
    itHole.nInstance = 0;
    itHole.bCavity = true;
    itHole.dValue = std::numeric_limits<double>::quiet_NaN();
    itHole.bOk = false;
    itHole.strNote = QStringLiteral("超时（工位截止时间已过）");
    itHole.dInstRow = std::numeric_limits<double>::quiet_NaN();
    itHole.dInstCol = std::numeric_limits<double>::quiet_NaN();
    r.items = {itPlain, itInst, itHole};
    quartz::vision::NodeBrief nbNone;          // 没有可测：随件变，记
    nbNone.strNode = QStringLiteral("卡尺");
    nbNone.status = quartz::abi::ToolStatus::Skipped;
    nbNone.skipReason = quartz::vision::SkipReason::NoInstance;
    nbNone.bOk = true;
    nbNone.strError = QStringLiteral("没有可测：「形状匹配」一个都没找到");
    quartz::vision::NodeBrief nbOnly = nbNone;  // 沿用上次：单跑的操作状态，不记
    nbOnly.strNode = QStringLiteral("判定");
    nbOnly.skipReason = quartz::vision::SkipReason::OnlyOther;
    r.nodes = {nbNone, nbOnly};
    REQUIRE(store.submit(RecordOp::insert(r)));
    REQUIRE(waitUntil([&store] { return store.stats().sink.nWritten == 1; }, 10000));
    store.stop();
    Reader rd(tmp.path() + QStringLiteral("/db/records.sqlite"));
    const QJsonArray arr = QJsonDocument::fromJson(rd.scalar(QStringLiteral("SELECT items FROM runs WHERE run_seq = 1")).toString().toUtf8()).array();
    REQUIRE(arr.size() == 3);
    const QJsonObject o0 = arr[0].toObject();
    for (const char* sz : {"k", "cv", "nt", "r", "c"}) CHECK_FALSE(o0.contains(QLatin1String(sz)));   // 不是逐个的：一个新键都没有
    const QJsonObject o1 = arr[1].toObject();
    CHECK(o1.value(QStringLiteral("k")).toInt() == 3);                           // 1 起
    CHECK_FALSE(o1.contains(QStringLiteral("cv")));
    CHECK_FALSE(o1.contains(QStringLiteral("nt")));
    CHECK(o1.value(QStringLiteral("r")).toDouble() == doctest::Approx(123.5));   // 一位小数
    CHECK(o1.value(QStringLiteral("c")).toDouble() == doctest::Approx(78.0));
    const QJsonObject o2 = arr[2].toObject();
    CHECK(o2.value(QStringLiteral("k")).toInt() == 1);                           // 第 0 个也写（k = 1），不能当成「没有」
    CHECK(o2.value(QStringLiteral("cv")).toInt() == 1);
    CHECK(o2.value(QStringLiteral("nt")).toString() == QStringLiteral("超时（工位截止时间已过）"));
    CHECK(o2.value(QStringLiteral("v")).isNull());
    CHECK_FALSE(o2.contains(QStringLiteral("r")));                               // 没有位置：不写
    CHECK_FALSE(o2.contains(QStringLiteral("c")));
    const QJsonArray arrS = QJsonDocument::fromJson(rd.scalar(QStringLiteral("SELECT skips FROM runs WHERE run_seq = 1")).toString().toUtf8()).array();
    REQUIRE(arrS.size() == 1);   // 没有可测记，沿用上次不记
    CHECK(arrS[0].toObject().value(QStringLiteral("n")).toString() == QStringLiteral("卡尺"));
    CHECK(arrS[0].toObject().value(QStringLiteral("e")).toString() == QStringLiteral("没有可测：「形状匹配」一个都没找到"));
}

// 20260929 ZJH P5d（表达式判定 裁定 P5-n）：提示项每条加 w=1——只在提示时写，合格 / 不合格的项逐字同今天（加法式改动，老库不升 schema）
TEST_CASE("P5d 写库: 提示项带 w=1 且 ok 仍是 1，合格的项不多键") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    RecordStore store(cfgFor(tmp.path()));
    REQUIRE(store.start());
    RunRow r = makeRow(QStringLiteral("工位1"), 1, true, msOf(2026, 9, 29, 20));
    quartz::abi::CheckItem itOk;
    itOk.strNode = QStringLiteral("计算");
    itOk.strName = QStringLiteral("间距");
    itOk.dValue = 3.0;
    itOk.bOk = true;
    quartz::abi::CheckItem itWarn = itOk;   // 提示级越限：仍合格、标提示
    itWarn.strName = QStringLiteral("偏移");
    itWarn.dValue = 0.8;
    itWarn.dMax = 0.5;
    itWarn.bWarn = true;
    r.items = {itOk, itWarn};
    REQUIRE(store.submit(RecordOp::insert(r)));
    REQUIRE(waitUntil([&store] { return store.stats().sink.nWritten == 1; }, 10000));
    store.stop();
    Reader rd(tmp.path() + QStringLiteral("/db/records.sqlite"));
    const QJsonArray arr = QJsonDocument::fromJson(rd.scalar(QStringLiteral("SELECT items FROM runs WHERE run_seq = 1")).toString().toUtf8()).array();
    REQUIRE(arr.size() == 2);
    CHECK_FALSE(arr[0].toObject().contains(QStringLiteral("w")));
    CHECK(arr[1].toObject().value(QStringLiteral("w")).toInt() == 1);
    CHECK(arr[1].toObject().value(QStringLiteral("ok")).toInt() == 1);   // 提示不改合格
}

// 20261109 ZJH CPK 统计 P2（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §4「P2 定」）：库升 schema 2——runs 加 vals 列（随件落盘的数，JSON 对象 {键: 值}，NaN 写 null）。
// schema 1 的老库（有老行）开库：补列、版本号改成 2、老行照读（vals 为空）；新行带 vals；没有随件落盘的数的行写 NULL；再开一次不再 ALTER
TEST_CASE("CPK2 schema 2: an old schema-1 database is upgraded on open (vals column added, old rows untouched), new rows carry vals with NaN as null") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strDb = tmp.path() + QStringLiteral("/db/records.sqlite");
    QDir().mkpath(tmp.path() + QStringLiteral("/db"));
    {   // 20261109 ZJH 按 schema 1（带 skips 列、没有 vals 列）造一个老库，里面已有一行
        Reader old(strDb);
        QSqlQuery q(old.db);
        REQUIRE(q.exec(QStringLiteral("CREATE TABLE meta(key TEXT PRIMARY KEY, value TEXT)")));
        REQUIRE(q.exec(QStringLiteral("INSERT INTO meta(key, value) VALUES('schema', '1')")));
        REQUIRE(q.exec(QStringLiteral("CREATE TABLE runs(id INTEGER PRIMARY KEY, ts_ms INTEGER NOT NULL, day TEXT NOT NULL, station TEXT NOT NULL, "
                                      "recipe TEXT, run_seq INTEGER, frame_id INTEGER, part_no INTEGER, ok INTEGER NOT NULL, aborted INTEGER NOT NULL, "
                                      "has_frame INTEGER NOT NULL, origin TEXT, trig TEXT, total_us INTEGER, image TEXT, "
                                      "image_state INTEGER NOT NULL DEFAULT 0, items TEXT, fails TEXT, skips TEXT)")));
        REQUIRE(q.exec(QStringLiteral("INSERT INTO runs(ts_ms, day, station, run_seq, ok, aborted, has_frame, items) "
                                      "VALUES(1, '2026-09-27', '工位1', 7, 1, 0, 1, '[{\"n\":\"甲\",\"i\":\"宽\",\"v\":1.5,\"ok\":1}]')")));
    }
    const double dNan = std::numeric_limits<double>::quiet_NaN();
    for (int nRound = 0; nRound < 2; ++nRound) {   // 20261109 ZJH 开两次：第二次看到列已在，不能再 ALTER（重复列会让库再也打不开）
        RecordStore::Config cfg = cfgFor(tmp.path());
        cfg.nRecordDays = 0;
        RecordStore store(cfg);
        REQUIRE_MESSAGE(store.start(), store.stats().strLastError.toStdString());
        RunRow r = makeRow(QStringLiteral("工位1"), 10 + nRound, true, msOf(2026, 9, 28, 9));
        if (nRound == 0) r.mapVals = {{QStringLiteral("asm.dx"), 0.012}, {QStringLiteral("卡尺.width"), dNan}};   // 20261109 ZJH 第一轮带两个数（一个量不到）
        REQUIRE(store.submit(RecordOp::insert(r)));
        REQUIRE_MESSAGE(waitUntil([&store] { return store.stats().sink.nWritten == 1; }, 10000), store.stats().strLastError.toStdString());
        store.stop();
        CHECK(store.stats().sink.nFailed == 0);
    }
    Reader rd(strDb);
    CHECK(rd.count() == 3);   // 20261109 ZJH 老行 + 两轮各一行
    CHECK(rd.scalar(QStringLiteral("SELECT value FROM meta WHERE key = 'schema'")).toString() == QStringLiteral("2"));   // 20261109 ZJH 升到 2
    CHECK(rd.scalar(QStringLiteral("SELECT vals FROM runs WHERE run_seq = 7")).isNull());   // 20261109 ZJH 老行：新列为空
    CHECK(rd.scalar(QStringLiteral("SELECT items FROM runs WHERE run_seq = 7")).toString().contains(QStringLiteral("\"v\":1.5")));   // 20261109 ZJH 老行照读
    const QJsonObject o = QJsonDocument::fromJson(rd.scalar(QStringLiteral("SELECT vals FROM runs WHERE run_seq = 10")).toString().toUtf8()).object();
    REQUIRE(o.size() == 2);
    CHECK(o.value(QStringLiteral("asm.dx")).toDouble() == doctest::Approx(0.012).epsilon(1e-12));   // 20261109 ZJH 数照写
    CHECK(o.value(QStringLiteral("卡尺.width")).isNull());                    // 20261109 ZJH NaN 写 null
    CHECK(rd.scalar(QStringLiteral("SELECT vals FROM runs WHERE run_seq = 11")).isNull());   // 20261109 ZJH 没有随件落盘的数：NULL（不写 {}）
    // 20261109 ZJH 新库直接是 2、建表后也有这一列
    QTemporaryDir tmp2;
    REQUIRE(tmp2.isValid());
    {
        RecordStore store(cfgFor(tmp2.path()));
        REQUIRE(store.start());
        RunRow r = makeRow(QStringLiteral("工位1"), 1, true, msOf(2026, 9, 28, 9));
        r.mapVals = {{QStringLiteral("asm.rck.dx"), -0.003}};
        REQUIRE(store.submit(RecordOp::insert(r)));
        REQUIRE(waitUntil([&store] { return store.stats().sink.nWritten == 1; }, 10000));
        store.stop();
    }
    Reader rd2(tmp2.path() + QStringLiteral("/db/records.sqlite"));
    CHECK(rd2.scalar(QStringLiteral("SELECT value FROM meta WHERE key = 'schema'")).toString() == QStringLiteral("2"));
    CHECK(rd2.scalar(QStringLiteral("SELECT vals FROM runs WHERE run_seq = 1")).toString() == QStringLiteral("{\"asm.rck.dx\":-0.003}"));
}
