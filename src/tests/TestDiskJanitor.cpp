// 20260927 ZJH ① 按条件存图的清盘线程（设计修订 v2 R16–R23）。判据——
//   纯函数（不碰磁盘）：
//   ① 保留天数：「留 N 天」= 今天与之前 N-1 天；今天与未来日期永不按天删；时钟暂停时不按天删；配置有误时一张不删；
//   ② 按容量的顺序：回放（除今天）→ 生产 OK（除今天）→ 修剪今天的回放 → 修剪今天的生产 OK → 生产 NG（只删早于最少保留天数的）；
//   ③ 按剩余只删回放与 OK，**绝不删 NG**；停存模式不按容量 / 剩余删；
//   ④ 闸门回差：OK 超 100% 关、≤95% 开；NG 超 105% 关；剩余不足两个都关；
//   真盘（临时目录）：
//   ⑤ 只数、只删自己写的文件（别人的文件原样在）；**不钻联接点**；空的旧目录收掉；回报的路径就是真删掉的那些；
//   ⑥ 60 s 内写的不删；删不掉（被占用）的如实计数、不原地打转；
//   ⑦ 时钟前跳（启动时隔太久 / 运行中墙钟跑过单调时钟）→ 暂停按天删，人工恢复后才删；
//   ⑧ 写图回报记账（路径不对的忽略）；
//   ⑨ 20260927 ZJH 评审 v2（R19）：预估「按这个策略下一轮会删什么」——张数、字节、其中 NG、涉及哪几天。
#include "DiskJanitor.h"
#include "PersistPolicy.h"
#include <doctest/doctest.h>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>
#include <atomic>

using namespace quartz::app;

namespace {

constexpr qint64 kDayMs = 86400000;

JanitorBucket bk(const char* pszTree, const char* pszDay, bool bOk, qint64 nBytes, const char* pszSt = "S1") {
    JanitorBucket b;
    b.strTree = QString::fromLatin1(pszTree);
    b.strDay = QString::fromLatin1(pszDay);
    b.strStationDir = QString::fromLatin1(pszSt);
    b.bOk = bOk;
    b.nBytes = nBytes;
    b.nFiles = 1;
    return b;
}

// 20260927 ZJH 反复问 planNext、每次把被点名的桶拿掉（模拟「执行完了」），按顺序收下所有动作，直到返回 None。
// 用量保持不变（一直超），这样顺序本身就是断言对象
QStringList drain(QVector<JanitorBucket> vec, const QDate& dToday, qint64 nFree, qint64 nUsed, const JanitorPolicy& pol) {
    QStringList lst;
    for (int i = 0; i < 100; ++i) {
        const JanitorAction a = planNext(vec, dToday, nFree, nUsed, pol);
        if (a.kind == JanitorAction::Kind::None) break;
        lst << (a.kind == JanitorAction::Kind::TrimBucket ? QStringLiteral("trim ") : QStringLiteral("del ")) + a.bucket.relDir();
        for (int k = 0; k < vec.size(); ++k) {
            if (vec[k].relDir() == a.bucket.relDir()) { vec.remove(k); break; }
        }
    }
    return lst;
}

// 20260927 ZJH 造一个「本出口写的」文件：写 nBytes 字节，修改时间设成 nMtimeMs（先关再重开设时间，免得关文件时刷掉）
void makeFile(const QString& strPath, qint64 nBytes, qint64 nMtimeMs) {
    REQUIRE(QDir().mkpath(QFileInfo(strPath).absolutePath()));
    {
        QFile f(strPath);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(QByteArray(static_cast<int>(nBytes), 'x'));
    }
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::ReadWrite));
    REQUIRE(f.setFileTime(QDateTime::fromMSecsSinceEpoch(nMtimeMs), QFileDevice::FileModificationTime));
}

}

TEST_CASE("清盘 ①: 保留天数——留 N 天、今天与未来不删、暂停与配置有误时不删") {
    const QDate dToday(2026, 10, 10);
    JanitorPolicy pol;
    pol.nOkDays = 7;    // 20260927 ZJH 留 7 天 = 10-04..10-10；10-03 及以前删
    pol.nNgDays = 30;
    pol.bRoll = true;
    const QVector<JanitorBucket> vec = {
        bk("images", "2026-10-03", true, 10),   // OK 第 8 天：删
        bk("images", "2026-10-04", true, 10),   // OK 第 7 天：留
        bk("images", "2026-09-10", false, 10),  // NG 第 31 天：删
        bk("images", "2026-09-11", false, 10),  // NG 第 30 天：留
        bk("images", "2026-10-10", true, 10),   // 今天
        bk("images", "2026-10-20", true, 10),   // 未来（时钟回拨时写出来的）
        bk("images_replay", "2026-09-01", true, 10),   // 回放同样按天删
        // 20260927 ZJH 同一天的生产与回放：回放排前（变异「回放不优先」活下来过——同日的先后之前没钉）
        bk("images", "2026-08-01", true, 10),
        bk("images_replay", "2026-08-01", true, 10),
    };
    const QStringList lst = drain(vec, dToday, -1, 0, pol);
    INFO(lst.join(QStringLiteral(" | ")).toStdString());
    CHECK(lst == QStringList{QStringLiteral("del images_replay/2026-08-01/S1/OK"), QStringLiteral("del images/2026-08-01/S1/OK"),
                             QStringLiteral("del images_replay/2026-09-01/S1/OK"), QStringLiteral("del images/2026-09-10/S1/NG"),
                             QStringLiteral("del images/2026-10-03/S1/OK")});
    // 20260927 ZJH 时钟前跳暂停：一张都不按天删
    JanitorPolicy polPaused = pol;
    polPaused.bRetentionPaused = true;
    CHECK(drain(vec, dToday, -1, 0, polPaused).isEmpty());
    // 20260927 ZJH 配置有误：连保留天数也不删（坏配置退回缺省可能比用户设的激进得多）
    JanitorPolicy polBad = pol;
    polBad.bTrusted = false;
    CHECK(drain(vec, dToday, -1, 1000000, polBad).isEmpty());
}

TEST_CASE("清盘 ②: 按容量的顺序——便宜的先删，NG 只删早于最少保留天数的") {
    const QDate dToday(2026, 10, 10);
    JanitorPolicy pol;
    pol.nMaxBytes = 100;
    pol.nNgKeepMinDays = 7;
    pol.bRoll = true;
    const QVector<JanitorBucket> vec = {
        bk("images", "2026-10-06", false, 10),         // NG 第 5 天（< 7）：永不因容量删
        bk("images", "2026-10-01", false, 10),         // NG 第 10 天：最后才删
        bk("images", "2026-10-07", true, 10),          // 生产 OK 昨天以前
        bk("images_replay", "2026-10-08", false, 10),  // 回放（NG 也算）
        bk("images_replay", "2026-10-10", true, 10),   // 今天的回放：修剪
        bk("images", "2026-10-10", true, 10),          // 今天的生产 OK：修剪
        bk("images", "2026-10-10", false, 10),         // 今天的生产 NG：永不因容量删
    };
    const QStringList lst = drain(vec, dToday, -1, 1000, pol);
    INFO(lst.join(QStringLiteral(" | ")).toStdString());
    CHECK(lst == QStringList{QStringLiteral("del images_replay/2026-10-08/S1/NG"), QStringLiteral("del images/2026-10-07/S1/OK"),
                             QStringLiteral("trim images_replay/2026-10-10/S1/OK"), QStringLiteral("trim images/2026-10-10/S1/OK"),
                             QStringLiteral("del images/2026-10-01/S1/NG")});
    // 20260927 ZJH 删 NG 的那一步带「因容量删了 NG」标记（要报警）
    QVector<JanitorBucket> vecNgOnly = {bk("images", "2026-10-01", false, 10)};
    const JanitorAction a = planNext(vecNgOnly, dToday, -1, 1000, pol);
    CHECK(a.bNgForCapacity);
    // 20260927 ZJH 修剪要腾的量：删到 90%
    QVector<JanitorBucket> vecToday = {bk("images", "2026-10-10", true, 500)};
    const JanitorAction aTrim = planNext(vecToday, dToday, -1, 150, pol);
    CHECK(aTrim.kind == JanitorAction::Kind::TrimBucket);
    CHECK(aTrim.nBytesToFree == 150 - 90);
    // 20260927 ZJH 没超就不删
    CHECK(planNext(vec, dToday, -1, 100, pol).kind == JanitorAction::Kind::None);
}

TEST_CASE("清盘 ③: 按剩余绝不删 NG；停存模式不按容量 / 剩余删") {
    const QDate dToday(2026, 10, 10);
    JanitorPolicy pol;
    pol.nMinFreeBytes = 1000;
    pol.nNgKeepMinDays = 0;
    pol.bRoll = true;
    const QVector<JanitorBucket> vec = {
        bk("images", "2026-01-01", false, 10),        // 很老的 NG：剩余不足也不删
        bk("images", "2026-10-07", true, 10),
        bk("images_replay", "2026-10-08", true, 10),
        bk("images", "2026-10-10", true, 10),
    };
    const QStringList lst = drain(vec, dToday, 500, 0, pol);
    INFO(lst.join(QStringLiteral(" | ")).toStdString());
    CHECK(lst == QStringList{QStringLiteral("del images_replay/2026-10-08/S1/OK"), QStringLiteral("del images/2026-10-07/S1/OK"),
                             QStringLiteral("trim images/2026-10-10/S1/OK")});
    JanitorPolicy polStop = pol;
    polStop.bRoll = false;
    polStop.nMaxBytes = 5;
    CHECK(drain(vec, dToday, 500, 1000, polStop).isEmpty());
}

TEST_CASE("清盘 ④: 闸门回差") {
    JanitorPolicy pol;
    pol.nMaxBytes = 1000;
    pol.nMinFreeBytes = 100;
    JanitorGates g;
    g = evaluateGates(g, 1001, 1000, pol);   // 超 100%：OK 关，NG 还开（给 NG 留 5%）
    CHECK_FALSE(g.bOkOpen);
    CHECK(g.bNgOpen);
    CHECK(g.strWhy == QStringLiteral("配额满"));
    g = evaluateGates(g, 1051, 1000, pol);   // 超 105%：NG 也关
    CHECK_FALSE(g.bNgOpen);
    g = evaluateGates(g, 990, 1000, pol);    // 回到 99%：NG 重开（≤100%），OK 还关（要 ≤95%）
    CHECK(g.bNgOpen);
    CHECK_FALSE(g.bOkOpen);
    g = evaluateGates(g, 950, 1000, pol);
    CHECK(g.bOkOpen);
    CHECK(g.strWhy.isEmpty());
    g = evaluateGates(g, 10, 99, pol);       // 剩余不足：两个都关
    CHECK_FALSE(g.bOkOpen);
    CHECK_FALSE(g.bNgOpen);
    CHECK(g.strWhy == QStringLiteral("剩余不足"));
    g = evaluateGates(g, 10, 101, pol);      // 刚过阈值不开（要 +5%）
    CHECK_FALSE(g.bOkOpen);
    g = evaluateGates(g, 10, 105, pol);
    CHECK(g.bOkOpen);
    CHECK(g.bNgOpen);
    g = evaluateGates(g, 10, -1, pol);       // 剩余未知不算不足
    CHECK(g.bOkOpen);
}

TEST_CASE("清盘 ⑤: 真盘——只删自己的文件、不钻联接点、空旧目录收掉、回报的就是真删的") {
    QTemporaryDir tmpRoot, tmpOutside;
    REQUIRE(tmpRoot.isValid());
    REQUIRE(tmpOutside.isValid());
    const QString r = tmpRoot.path();
    const qint64 nNow = QDateTime(QDate(2026, 10, 10), QTime(12, 0)).toMSecsSinceEpoch();
    const qint64 nOld = nNow - 3600000;
    makeFile(r + QStringLiteral("/images/2026-09-01/工位1/OK/OK_100000_000_S1.jpg"), 100, nOld);   // 过期 OK：删
    makeFile(r + QStringLiteral("/images/2026-09-01/工位1/OK/OK_100000_001_P5_S2.jpg"), 100, nOld);
    makeFile(r + QStringLiteral("/images/2026-09-01/工位1/OK/index.json"), 7, nOld);                 // 别人的：不删
    makeFile(r + QStringLiteral("/images/2026-09-01/工位1/NG/NG_100000_002_S3.bmp"), 100, nOld);   // NG 30 天内：留
    makeFile(r + QStringLiteral("/images/2026-10-10/工位1/OK/OK_110000_000_S9.jpg"), 100, nOld);   // 今天：留
    makeFile(r + QStringLiteral("/images/2026-08-01/工位2/OK/OK_100000_000_S1.jpg"), 100, nOld);   // 更老的 OK：删，目录收掉
    makeFile(r + QStringLiteral("/images/2026-09-01/我的资料.txt"), 5, nOld);                          // 日期目录下的杂物：不碰
    // 20260927 ZJH 联接点：images/2026-07-01/Jct → 外面的目录，里面放一个名字完全合规的文件——清盘绝不能删到它
    makeFile(tmpOutside.path() + QStringLiteral("/OK/OK_100000_000_S1.jpg"), 100, nOld);
    REQUIRE(QDir().mkpath(r + QStringLiteral("/images/2026-07-01")));
    const int nMk = QProcess::execute(QStringLiteral("cmd"), {QStringLiteral("/c"), QStringLiteral("mklink"), QStringLiteral("/J"),
                                                             QDir::toNativeSeparators(r + QStringLiteral("/images/2026-07-01/Jct")),
                                                             QDir::toNativeSeparators(tmpOutside.path())});
    const bool bJunction = nMk == 0 && QFileInfo(r + QStringLiteral("/images/2026-07-01/Jct")).isJunction();
    if (!bJunction) MESSAGE("本机建不出联接点（mklink /J 失败），联接点那一半跳过");

    QStringList lstPurged;
    DiskJanitor::Config cfg;
    cfg.strDataRoot = r;
    cfg.fnNowMs = [nNow] { return nNow; };
    cfg.fnFreeBytes = [] { return qint64(1) << 40; };
    cfg.fnTotalBytes = [] { return qint64(1) << 41; };
    cfg.fnPurged = [&lstPurged](const QStringList& lst) { lstPurged << lst; };
    DiskJanitor jan(cfg);
    JanitorPolicy pol;
    pol.nOkDays = 7;
    pol.nNgDays = 60;
    jan.setPolicy(pol);
    jan.scanNow();
    // 20260927 ZJH 账只算自己的文件：5 个合规文件（联接点里的不算）× 100
    CHECK(jan.status().nUsedBytes == 500);
    jan.runOnce();
    lstPurged.sort();
    CHECK(lstPurged == QStringList{QStringLiteral("images/2026-08-01/工位2/OK/OK_100000_000_S1.jpg"),
                                   QStringLiteral("images/2026-09-01/工位1/OK/OK_100000_000_S1.jpg"),
                                   QStringLiteral("images/2026-09-01/工位1/OK/OK_100000_001_P5_S2.jpg")});
    CHECK(QFileInfo::exists(r + QStringLiteral("/images/2026-09-01/工位1/OK/index.json")));
    CHECK(QFileInfo::exists(r + QStringLiteral("/images/2026-09-01/工位1/NG/NG_100000_002_S3.bmp")));
    CHECK(QFileInfo::exists(r + QStringLiteral("/images/2026-10-10/工位1/OK/OK_110000_000_S9.jpg")));
    CHECK(QFileInfo::exists(r + QStringLiteral("/images/2026-09-01/我的资料.txt")));
    CHECK_FALSE(QFileInfo::exists(r + QStringLiteral("/images/2026-08-01")));   // 空的旧目录逐级收掉
    CHECK(QFileInfo::exists(r + QStringLiteral("/images/2026-09-01/工位1/OK")));  // 还有 index.json，不收
    CHECK(QFileInfo::exists(tmpOutside.path() + QStringLiteral("/OK/OK_100000_000_S1.jpg")));   // 联接点那头一个不少
    CHECK(jan.status().nUsedBytes == 200);
    CHECK(jan.status().nDeletedFiles == 3);
    if (bJunction) QDir().rmdir(r + QStringLiteral("/images/2026-07-01/Jct"));   // 20260927 ZJH 先拆联接点，免得临时目录清理时钻过去
}

TEST_CASE("清盘 ⑥: 60 s 内写的不删；删不掉的如实计数、不原地打转") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString r = tmp.path();
    const qint64 nNow = QDateTime(QDate(2026, 10, 10), QTime(12, 0)).toMSecsSinceEpoch();
    // 20260927 ZJH 今天的 OK：三张旧的、一张刚写的；配额 150 → 要修剪到 135（腾 365）：
    // 三张旧的删完（300）还差 65——不护新文件的话第四张也会被删（变异「新文件也删」活下来过：原先配额 250 时腾够 275 就停，碰不到第四张）
    makeFile(r + QStringLiteral("/images/2026-10-10/S1/OK/OK_080000_000_S1.jpg"), 100, nNow - 3600000);
    makeFile(r + QStringLiteral("/images/2026-10-10/S1/OK/OK_090000_000_S2.jpg"), 100, nNow - 3000000);
    makeFile(r + QStringLiteral("/images/2026-10-10/S1/OK/OK_100000_000_S3.jpg"), 100, nNow - 2400000);
    makeFile(r + QStringLiteral("/images/2026-10-10/S1/OK/OK_115959_000_S4.jpg"), 100, nNow - 10000);   // 10 s 前：保护
    // 20260927 ZJH 一个被占用的老 OK（打开着、不许共享删除）：删不掉
    const QString strLocked = r + QStringLiteral("/images/2026-10-01/S1/OK/OK_080000_000_S1.jpg");
    makeFile(strLocked, 100, nNow - 9 * kDayMs);
    QFile fLock(strLocked);
    REQUIRE(fLock.open(QIODevice::ReadOnly));
    DiskJanitor::Config cfg;
    cfg.strDataRoot = r;
    cfg.fnNowMs = [nNow] { return nNow; };
    cfg.fnFreeBytes = [] { return qint64(1) << 40; };
    cfg.fnTotalBytes = [] { return qint64(1) << 41; };
    DiskJanitor jan(cfg);
    JanitorPolicy pol;
    pol.nMaxBytes = 150;
    jan.setPolicy(pol);
    jan.runOnce();   // 20260927 ZJH 必须返回（删不掉的桶本轮跳过，不原地打转）
    const DiskJanitor::Status st = jan.status();
    CHECK(st.nStuckFiles >= 1);
    CHECK(QFileInfo::exists(strLocked));
    // 20260927 ZJH 今天的 OK 从最旧的删：三张旧的都删掉；刚写的那张保住（哪怕还没腾够）
    CHECK_FALSE(QFileInfo::exists(r + QStringLiteral("/images/2026-10-10/S1/OK/OK_080000_000_S1.jpg")));
    CHECK_FALSE(QFileInfo::exists(r + QStringLiteral("/images/2026-10-10/S1/OK/OK_090000_000_S2.jpg")));
    CHECK_FALSE(QFileInfo::exists(r + QStringLiteral("/images/2026-10-10/S1/OK/OK_100000_000_S3.jpg")));
    CHECK(QFileInfo::exists(r + QStringLiteral("/images/2026-10-10/S1/OK/OK_115959_000_S4.jpg")));
    // 20260927 ZJH 删完仍超（锁着的 100 + 刚写的 100 = 200 > 150）：宁可两个闸门都关，也不删正在写的新文件
    CHECK_FALSE(st.gates.bOkOpen);
    CHECK_FALSE(st.gates.bNgOpen);
    fLock.close();
}

TEST_CASE("清盘 ⑦: 时钟前跳暂停按天删，人工恢复后才删") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString r = tmp.path();
    std::atomic<qint64> nNow{QDateTime(QDate(2026, 10, 10), QTime(12, 0)).toMSecsSinceEpoch()};
    std::atomic<qint64> nSteady{1000000};
    makeFile(r + QStringLiteral("/images/2026-09-01/S1/OK/OK_080000_000_S1.jpg"), 100, nNow.load() - 40 * kDayMs);
    SUBCASE("启动时离上次见到的日期太久") {
        REQUIRE(QDir().mkpath(r + QStringLiteral("/db")));
        QFile f(r + QStringLiteral("/db/janitor_state.json"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("{\"lastSeenDay\":\"2026-09-01\"}");
        f.close();
        DiskJanitor::Config cfg;
        cfg.strDataRoot = r;
        cfg.fnNowMs = [&nNow] { return nNow.load(); };
        cfg.fnSteadyMs = [&nSteady] { return nSteady.load(); };
        cfg.fnFreeBytes = [] { return qint64(1) << 40; };
        DiskJanitor jan(cfg);
        JanitorPolicy pol;
        pol.nOkDays = 7;
        jan.setPolicy(pol);
        jan.runOnce();
        CHECK(jan.status().bRetentionPaused);
        CHECK(jan.status().strPauseWhy.contains(QStringLiteral("2026-09-01")));
        CHECK_FALSE(jan.retentionToday().isValid());   // 写库修剪也跟着停
        CHECK(QFileInfo::exists(r + QStringLiteral("/images/2026-09-01/S1/OK/OK_080000_000_S1.jpg")));
        jan.resumeRetention();
        CHECK(jan.retentionToday() == QDate(2026, 10, 10));
        jan.runOnce();
        CHECK_FALSE(QFileInfo::exists(r + QStringLiteral("/images/2026-09-01/S1/OK/OK_080000_000_S1.jpg")));
        // 20260927 ZJH 恢复时把今天记进状态文件——下次启动不会再按「隔太久」暂停
        QFile fs(r + QStringLiteral("/db/janitor_state.json"));
        REQUIRE(fs.open(QIODevice::ReadOnly));
        CHECK(fs.readAll().contains("2026-10-10"));
    }
    SUBCASE("运行中墙钟比单调时钟多走了几天") {
        DiskJanitor::Config cfg;
        cfg.strDataRoot = r;
        cfg.fnNowMs = [&nNow] { return nNow.load(); };
        cfg.fnSteadyMs = [&nSteady] { return nSteady.load(); };
        cfg.fnFreeBytes = [] { return qint64(1) << 40; };
        DiskJanitor jan(cfg);
        JanitorPolicy pol;
        pol.nOkDays = 60;   // 20260927 ZJH 先让它什么都不删
        jan.setPolicy(pol);
        jan.runOnce();
        CHECK_FALSE(jan.status().bRetentionPaused);
        nNow += 3 * kDayMs;      // 墙钟跳 3 天
        nSteady += 60000;        // 单调时钟只走 1 分钟
        pol.nOkDays = 7;
        jan.setPolicy(pol);
        jan.runOnce();
        CHECK(jan.status().bRetentionPaused);
        CHECK(QFileInfo::exists(r + QStringLiteral("/images/2026-09-01/S1/OK/OK_080000_000_S1.jpg")));
    }
}

TEST_CASE("清盘 ⑧: 写图回报记账，路径不对的忽略") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    DiskJanitor::Config cfg;
    cfg.strDataRoot = tmp.path();
    cfg.fnFreeBytes = [] { return qint64(1) << 40; };
    DiskJanitor jan(cfg);
    jan.scanNow();
    jan.noteWritten(QStringLiteral("images/2026-10-10/S1/NG/NG_080000_000_S1.bmp"), 300);
    jan.noteWritten(QStringLiteral("images_replay/2026-10-10/S1/OK/OK_080000_000_S2.jpg"), 50);
    jan.noteWritten(QStringLiteral("logs/quartz.log"), 999);                         // 不是图：忽略
    jan.noteWritten(QStringLiteral("images/20261010/S1/NG/NG_080000_000_S1.bmp"), 999);   // 日期目录不对：忽略
    const DiskJanitor::Status st = jan.status();
    CHECK(st.nUsedBytes == 350);
    CHECK(st.nReplayBytes == 50);
}

TEST_CASE("清盘 ⑨: 预估按新策略下一轮会删什么") {
    const QDate dToday(2026, 10, 10);
    auto mk = [](const char* pszTree, const char* pszDay, bool bOk, qint64 nBytes, int nFiles) {
        JanitorBucket b = bk(pszTree, pszDay, bOk, nBytes);
        b.nFiles = nFiles;
        return b;
    };
    const QVector<JanitorBucket> vec = {
        mk("images", "2026-10-01", true, 1000, 10),
        mk("images", "2026-10-01", false, 500, 5),
        mk("images_replay", "2026-10-09", true, 200, 2),
        mk("images", "2026-10-10", true, 400, 4),
    };
    JanitorPolicy pol;
    pol.nOkDays = 7;
    pol.nNgDays = 30;
    CleanupPreview pv = simulateCleanup(vec, dToday, -1, pol);
    CHECK(pv.nFiles == 10);
    CHECK(pv.nBytes == 1000);
    CHECK(pv.nNgFiles == 0);
    CHECK(pv.lstDays == QStringList{QStringLiteral("2026-10-01")});
    pol.nNgDays = 5;   // 20260927 ZJH 缩短 NG 保留：那 5 张 NG 也在预估里
    pv = simulateCleanup(vec, dToday, -1, pol);
    CHECK(pv.nFiles == 15);
    CHECK(pv.nNgFiles == 5);
    // 20260927 ZJH 按容量：上限 1500、总 2100 → 腾到 1350（要腾 750）：先回放 200，再旧 OK 1000——够了就停，不碰今天
    JanitorPolicy polCap;
    polCap.nMaxBytes = 1500;
    polCap.nNgKeepMinDays = 7;
    pv = simulateCleanup(vec, dToday, -1, polCap);
    INFO(pv.lstDays.join(QStringLiteral(",")).toStdString());
    CHECK(pv.nBytes == 1200);
    CHECK(pv.nFiles == 12);
    CHECK(pv.nNgFiles == 0);
    CHECK(pv.lstDays == QStringList{QStringLiteral("2026-10-01"), QStringLiteral("2026-10-09")});
}

// 20261111 ZJH 多路存图 步 1：同组帧文件带 _C<n> 后缀，清盘一视同仁——算进容量账、按天数清掉、回报里带它们
TEST_CASE("DiskJanitor multi-route: files with a _C<n> route suffix are counted in the usage and purged by age like the main file") {
    QTemporaryDir tmp;   // 20261111 ZJH 临时数据根
    REQUIRE(tmp.isValid());
    const QString r = tmp.path();   // 20261111 ZJH 根路径
    const qint64 nNow = QDateTime(QDate(2026, 10, 10), QTime(12, 0)).toMSecsSinceEpoch();   // 20261111 ZJH 钉住的「现在」
    const qint64 nOld = nNow - 3600000;   // 20261111 ZJH 一小时前：过了 60 s 保护期
    // 20261111 ZJH 过期那天的一件三路：主路 + _C2 + _C3
    makeFile(r + QStringLiteral("/images/2026-09-01/工位1/OK/OK_100000_000_S1.jpg"), 100, nOld);
    makeFile(r + QStringLiteral("/images/2026-09-01/工位1/OK/OK_100000_000_S1_C2.jpg"), 100, nOld);
    makeFile(r + QStringLiteral("/images/2026-09-01/工位1/OK/OK_100000_000_S1_C3.jpg"), 100, nOld);
    // 20261111 ZJH 今天的一件两路：留
    makeFile(r + QStringLiteral("/images/2026-10-10/工位1/OK/OK_110000_000_S9.jpg"), 100, nOld);
    makeFile(r + QStringLiteral("/images/2026-10-10/工位1/OK/OK_110000_000_S9_C2.jpg"), 100, nOld);
    makeFile(r + QStringLiteral("/images/2026-10-10/工位1/OK/OK_110000_000_S9_X2.jpg"), 7, nOld);   // 20261111 ZJH 后缀不是 _C：别人的，不算不删
    QStringList lstPurged;   // 20261111 ZJH 清盘回报的被删文件
    DiskJanitor::Config cfg;   // 20261111 ZJH 清盘配置
    cfg.strDataRoot = r;
    cfg.fnNowMs = [nNow] { return nNow; };
    cfg.fnFreeBytes = [] { return qint64(1) << 40; };
    cfg.fnTotalBytes = [] { return qint64(1) << 41; };
    cfg.fnPurged = [&lstPurged](const QStringList& lst) { lstPurged << lst; };
    DiskJanitor jan(cfg);   // 20261111 ZJH 被测清盘
    JanitorPolicy pol;      // 20261111 ZJH 策略：OK 留 7 天
    pol.nOkDays = 7;
    pol.nNgDays = 60;
    jan.setPolicy(pol);
    jan.scanNow();
    CHECK(jan.status().nUsedBytes == 500);   // 20261111 ZJH 容量统计：5 个合规文件（含 _C2 / _C3）× 100，_X2 那个不算
    jan.runOnce();
    lstPurged.sort();
    CHECK(lstPurged == QStringList{QStringLiteral("images/2026-09-01/工位1/OK/OK_100000_000_S1.jpg"),
                                   QStringLiteral("images/2026-09-01/工位1/OK/OK_100000_000_S1_C2.jpg"),
                                   QStringLiteral("images/2026-09-01/工位1/OK/OK_100000_000_S1_C3.jpg")});   // 20261111 ZJH 一件三路一起清
    CHECK_FALSE(QFileInfo::exists(r + QStringLiteral("/images/2026-09-01")));   // 20261111 ZJH 空的旧日期目录收掉
    CHECK(QFileInfo::exists(r + QStringLiteral("/images/2026-10-10/工位1/OK/OK_110000_000_S9_C2.jpg")));   // 20261111 ZJH 今天的同组帧留着
    CHECK(QFileInfo::exists(r + QStringLiteral("/images/2026-10-10/工位1/OK/OK_110000_000_S9_X2.jpg")));   // 20261111 ZJH 别人的文件不碰
    CHECK(jan.status().nUsedBytes == 200);   // 20261111 ZJH 删完剩今天两路
    // 20261111 ZJH 按容量修剪：今天的 OK 从最旧删起，主路与它的同组帧按文件名相邻、一起进账
    pol.nMaxBytes = 100;   // 20261111 ZJH 容量只许 100 字节：修剪要把今天的两路腾掉（保护期已过）
    jan.setPolicy(pol);
    jan.runOnce();
    CHECK(jan.status().nUsedBytes <= 100);
}

// 20261111 ZJH 混合工位的读盘路同组帧存进 images_replay 子树、文件名带 _C<n>：清盘对回放子树下的 _C<n> 文件同样算进容量账、按天数清掉、回报里带它们，今天的与别人的文件不碰
TEST_CASE("DiskJanitor mixed station: _C<n> files under the images_replay tree are counted and purged like the main file there; the production tree's camera frames of the same part are handled independently") {
    QTemporaryDir tmp;   // 20261111 ZJH 临时数据根
    REQUIRE(tmp.isValid());
    const QString r = tmp.path();   // 20261111 ZJH 根路径
    const qint64 nNow = QDateTime(QDate(2026, 10, 10), QTime(12, 0)).toMSecsSinceEpoch();   // 20261111 ZJH 钉住的「现在」
    const qint64 nOld = nNow - 3600000;   // 20261111 ZJH 一小时前：过了 60 s 保护期
    // 20261111 ZJH 过期那天的一件：生产树两台相机（主路、_C2），回放树读盘路（_C3；混合工位里主路在生产树，回放树里只有读盘路这一张）
    makeFile(r + QStringLiteral("/images/2026-09-01/混合/NG/NG_100000_000_S1.bmp"), 100, nOld);
    makeFile(r + QStringLiteral("/images/2026-09-01/混合/NG/NG_100000_000_S1_C2.bmp"), 100, nOld);
    makeFile(r + QStringLiteral("/images_replay/2026-09-01/混合/NG/NG_100000_000_S1_C3.bmp"), 100, nOld);
    makeFile(r + QStringLiteral("/images_replay/2026-09-01/混合/OK/OK_100000_000_S2_C3.jpg"), 100, nOld);   // 20261111 ZJH OK 件的读盘路
    // 20261111 ZJH 今天的读盘路：留
    makeFile(r + QStringLiteral("/images_replay/2026-10-10/混合/OK/OK_110000_000_S9_C3.jpg"), 100, nOld);
    QStringList lstPurged;   // 20261111 ZJH 清盘回报的被删文件
    DiskJanitor::Config cfg;   // 20261111 ZJH 清盘配置
    cfg.strDataRoot = r;
    cfg.fnNowMs = [nNow] { return nNow; };
    cfg.fnFreeBytes = [] { return qint64(1) << 40; };
    cfg.fnTotalBytes = [] { return qint64(1) << 41; };
    cfg.fnPurged = [&lstPurged](const QStringList& lst) { lstPurged << lst; };
    DiskJanitor jan(cfg);   // 20261111 ZJH 被测清盘
    JanitorPolicy pol;      // 20261111 ZJH 策略：OK 留 7 天、NG 留 30 天
    pol.nOkDays = 7;
    pol.nNgDays = 30;
    jan.setPolicy(pol);
    jan.scanNow();
    CHECK(jan.status().nUsedBytes == 500);   // 20261111 ZJH 容量统计：两棵树下 5 个合规文件（含回放树下的 _C3）× 100
    jan.runOnce();
    lstPurged.sort();
    CHECK(lstPurged == QStringList{QStringLiteral("images/2026-09-01/混合/NG/NG_100000_000_S1.bmp"),
                                   QStringLiteral("images/2026-09-01/混合/NG/NG_100000_000_S1_C2.bmp"),
                                   QStringLiteral("images_replay/2026-09-01/混合/NG/NG_100000_000_S1_C3.bmp"),
                                   QStringLiteral("images_replay/2026-09-01/混合/OK/OK_100000_000_S2_C3.jpg")});   // 20261111 ZJH 过期的四个一起清（回放树下的 _C3 认得）
    CHECK(QFileInfo::exists(r + QStringLiteral("/images_replay/2026-10-10/混合/OK/OK_110000_000_S9_C3.jpg")));   // 20261111 ZJH 今天的读盘路留着
    CHECK(jan.status().nUsedBytes == 100);   // 20261111 ZJH 删完只剩今天那一个
}
