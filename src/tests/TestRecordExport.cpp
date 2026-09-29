// 20260927 ZJH ① 结果落库（修订 v2 R26）：记录库导出 CSV。判据——
//   ① 按日期（本地）闭区间与工位筛；按时刻排；UTF-8 带 BOM；判定 / 图的去向写人话；检查项摊成一格；
//   ② CSV 转义：逗号、引号、换行、首尾空白；
//   ③ 没有库、日期反了：如实报错不崩。
#include "RecordExport.h"
#include "RecordStore.h"
#include "I18n.h"   // 20260930 ZJH P6h：英文界面下导出照旧中文（裁定 P6-g）
#include <doctest/doctest.h>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QSqlDatabase>   // 20260928 ZJH ④：造一个没有 skips 列的老库
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QThread>
#include <limits>   // 20260928 ZJH ⑤b：占位 NaN

using namespace quartz::app;

namespace {
qint64 msOf(int y, int m, int d, int hh, int mm = 0) {
    return QDateTime(QDate(y, m, d), QTime(hh, mm)).toMSecsSinceEpoch();
}
RunRow rowOf(const QString& strStation, quint64 nSeq, bool bOk, qint64 nTs) {
    RunRow r;
    r.nTsMs = nTs;
    r.strStation = strStation;
    r.strRecipe = QStringLiteral("方案A");
    r.nRunSeq = nSeq;
    r.nPartNo = nSeq == 2 ? 0 : 100 + nSeq;
    r.bOk = bOk;
    r.bHasFrame = true;
    r.strOrigin = QStringLiteral("camera");
    r.nTotalUs = 12345;
    return r;
}
}

TEST_CASE("导出 ①: 日期闭区间与工位筛、BOM、人话、检查项摊平") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strDb = tmp.path() + QStringLiteral("/db/records.sqlite");
    {
        RecordStore::Config cfg;
        cfg.strDbPath = strDb;
        cfg.nRecordDays = 0;
        RecordStore store(cfg);
        REQUIRE(store.start());
        RunRow r1 = rowOf(QStringLiteral("工位1"), 1, false, msOf(2026, 9, 26, 9));
        quartz::abi::CheckItem it;
        it.strName = QStringLiteral("直径");
        it.dValue = 12.5;
        it.dMin = 12.0;
        it.dMax = 13.0;
        it.strUnit = QStringLiteral("mm");
        it.bOk = false;
        r1.items = {it};
        r1.strImage = QStringLiteral("images/2026-09-26/工位1/NG/NG_090000_000_P101_S1.bmp");
        r1.imageState = ImageState::Queued;
        REQUIRE(store.submit(RecordOp::insert(r1)));
        REQUIRE(store.submit(RecordOp::insert(rowOf(QStringLiteral("工位1"), 2, true, msOf(2026, 9, 27, 8)))));
        REQUIRE(store.submit(RecordOp::insert(rowOf(QStringLiteral("工位2"), 3, true, msOf(2026, 9, 27, 7)))));
        REQUIRE(store.submit(RecordOp::insert(rowOf(QStringLiteral("工位1"), 4, true, msOf(2026, 9, 28, 8)))));   // 范围外
        store.stop();
    }
    const QString strCsv = tmp.path() + QStringLiteral("/out.csv");
    QString strErr;
    int nRows = 0;
    REQUIRE(exportRecordsCsv(strDb, QDate(2026, 9, 26), QDate(2026, 9, 27), QString(), strCsv, &strErr, &nRows));
    CHECK(nRows == 3);
    QFile f(strCsv);
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QByteArray ba = f.readAll();
    CHECK(ba.startsWith("\xEF\xBB\xBF"));
    const QStringList lst = QString::fromUtf8(ba.mid(3)).split(QStringLiteral("\r\n"), Qt::SkipEmptyParts);
    REQUIRE(lst.size() == 4);
    CHECK(lst[0].startsWith(QStringLiteral("时间,工位,方案,件号")));
    // 20260927 ZJH 按时刻排：9-26 09:00 → 9-27 07:00（工位2）→ 9-27 08:00
    CHECK(lst[1].contains(QStringLiteral("2026-09-26 09:00:00.000,工位1")));
    CHECK(lst[1].contains(QStringLiteral(",NG,")));
    CHECK(lst[1].contains(QStringLiteral("已存")));
    CHECK(lst[1].contains(QStringLiteral("直径=12.5 mm [12~13] NG")));
    CHECK(lst[2].contains(QStringLiteral("工位2")));
    CHECK(lst[3].contains(QStringLiteral(",方案A,,2,OK,")));   // 件号 0 写空
    f.close();   // 20260927 ZJH 先关：导出走 QSaveFile 原子改名，目标文件被别的句柄开着时 Windows 不让换（导出会如实报写失败）
    // 20260927 ZJH 按工位筛
    const bool bSecond = exportRecordsCsv(strDb, QDate(2026, 9, 26), QDate(2026, 9, 28), QStringLiteral("工位2"), strCsv, &strErr, &nRows);
    INFO(strErr.toStdString());
    REQUIRE(bSecond);
    CHECK(nRows == 1);
}

TEST_CASE("导出 ②: CSV 转义") {
    CHECK(csvField(QStringLiteral("abc")) == QStringLiteral("abc"));
    CHECK(csvField(QStringLiteral("a,b")) == QStringLiteral("\"a,b\""));
    CHECK(csvField(QStringLiteral("说\"好\"")) == QStringLiteral("\"说\"\"好\"\"\""));
    CHECK(csvField(QStringLiteral("第一行\n第二行")) == QStringLiteral("\"第一行\n第二行\""));
    CHECK(csvField(QStringLiteral(" 前面有空格")) == QStringLiteral("\" 前面有空格\""));
    CHECK(csvField(QString()).isEmpty());
}

TEST_CASE("导出 ③: 没有库、日期反了如实报错") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    QString strErr;
    int nRows = -1;
    CHECK_FALSE(exportRecordsCsv(tmp.path() + QStringLiteral("/none.sqlite"), QDate(2026, 9, 1), QDate(2026, 9, 2), QString(),
                                 tmp.path() + QStringLiteral("/x.csv"), &strErr, &nRows));
    CHECK(strErr.contains(QStringLiteral("还没有记录库")));
    CHECK(nRows == 0);
    CHECK_FALSE(exportRecordsCsv(tmp.path() + QStringLiteral("/none.sqlite"), QDate(2026, 9, 3), QDate(2026, 9, 2), QString(),
                                 tmp.path() + QStringLiteral("/x.csv"), &strErr, &nRows));
}

// 20260928 ZJH ④：导出末尾加「不适用的节点」列（哪一项这一件没检、为什么）；没补过这一列的老库照样能导（缺列按空）
// 20260928 ZJH ⑤b R6：列名改「跳过的节点」（这一列从此还装「没有可测」）
TEST_CASE("④ 导出: 末尾加「跳过的节点」列；老库缺这一列照样导") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strDb = tmp.path() + QStringLiteral("/db/records.sqlite");
    {
        RecordStore::Config cfg;
        cfg.strDbPath = strDb;
        cfg.nRecordDays = 0;
        RecordStore store(cfg);
        REQUIRE(store.start());
        RunRow r = rowOf(QStringLiteral("工位1"), 1, true, msOf(2026, 9, 28, 9));
        quartz::vision::NodeBrief nb;
        nb.strNode = QStringLiteral("乙");
        nb.status = quartz::abi::ToolStatus::Skipped;
        nb.skipReason = quartz::vision::SkipReason::Branch;
        nb.bOk = true;
        nb.strError = QStringLiteral("不适用：条件「反面门」没放行（读到「正面」）");
        r.nodes = {nb};
        REQUIRE(store.submit(RecordOp::insert(r)));
        store.stop();
    }
    const QString strCsv = tmp.path() + QStringLiteral("/out.csv");
    QString strErr;
    int nRows = 0;
    REQUIRE_MESSAGE(exportRecordsCsv(strDb, QDate(2026, 9, 28), QDate(2026, 9, 28), QString(), strCsv, &strErr, &nRows), strErr.toStdString());
    CHECK(nRows == 1);
    QFile f(strCsv);
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QString strText = QString::fromUtf8(f.readAll());
    f.close();
    const QStringList lstLines = strText.split(QStringLiteral("\r\n"), Qt::SkipEmptyParts);
    REQUIRE(lstLines.size() == 2);
    CHECK(lstLines[0].endsWith(QStringLiteral("没通过的节点,跳过的节点")));   // 追加在末尾，老列的位置不动
    CHECK(lstLines[1].contains(QStringLiteral("乙:不适用：条件「反面门」没放行（读到「正面」）")));
    // 老库：没有 skips 列（① 那一版写的、本版写库线程还没开过它）——只读导出不补列，缺列按空，列数不变
    const QString strOld = tmp.path() + QStringLiteral("/old.sqlite");
    {
        const QString strConn = QStringLiteral("test_old_export");
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), strConn);
        db.setDatabaseName(strOld);
        REQUIRE(db.open());
        {
            QSqlQuery q(db);
            REQUIRE(q.exec(QStringLiteral("CREATE TABLE runs(id INTEGER PRIMARY KEY, ts_ms INTEGER NOT NULL, day TEXT NOT NULL, station TEXT NOT NULL, "
                                          "recipe TEXT, run_seq INTEGER, frame_id INTEGER, part_no INTEGER, ok INTEGER NOT NULL, aborted INTEGER NOT NULL, "
                                          "has_frame INTEGER NOT NULL, origin TEXT, trig TEXT, total_us INTEGER, image TEXT, "
                                          "image_state INTEGER NOT NULL DEFAULT 0, items TEXT, fails TEXT)")));
            REQUIRE(q.exec(QStringLiteral("INSERT INTO runs(ts_ms, day, station, ok, aborted, has_frame) VALUES(%1, '2026-09-28', '工位1', 1, 0, 1)")
                               .arg(msOf(2026, 9, 28, 10))));
        }
        db.close();
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(strConn);
    }
    const QString strCsvOld = tmp.path() + QStringLiteral("/old.csv");
    REQUIRE_MESSAGE(exportRecordsCsv(strOld, QDate(2026, 9, 28), QDate(2026, 9, 28), QString(), strCsvOld, &strErr, &nRows), strErr.toStdString());
    CHECK(nRows == 1);
    QFile fo(strCsvOld);
    REQUIRE(fo.open(QIODevice::ReadOnly));
    const QStringList lstOld = QString::fromUtf8(fo.readAll()).split(QStringLiteral("\r\n"), Qt::SkipEmptyParts);
    REQUIRE(lstOld.size() == 2);
    CHECK(lstOld[0].endsWith(QStringLiteral("跳过的节点")));
    CHECK(lstOld[1].count(QLatin1Char(',')) == lstOld[0].count(QLatin1Char(',')));   // 列数与表头一致（缺列按空）
}

// 20260928 ZJH ⑤b R13：逐个检测的检查项带序号前缀——变长「#3 」、穴位「1 号穴 」；引擎补的占位项带原因；「没有可测」进「跳过的节点」
TEST_CASE("⑤b 导出: 检查项前缀 #k / k 号穴、占位项带原因；跳过的节点连「没有可测」") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strDb = tmp.path() + QStringLiteral("/db/records.sqlite");
    {
        RecordStore::Config cfg;
        cfg.strDbPath = strDb;
        cfg.nRecordDays = 0;
        RecordStore store(cfg);
        REQUIRE(store.start());
        RunRow r = rowOf(QStringLiteral("工位1"), 1, false, msOf(2026, 9, 28, 20));
        quartz::abi::CheckItem itPlain;            // 不是逐个的：不加前缀
        itPlain.strName = QStringLiteral("直径");
        itPlain.dValue = 12.5;
        itPlain.bOk = true;
        quartz::abi::CheckItem itInst = itPlain;   // 变长逐个的第 3 个
        itInst.strName = QStringLiteral("宽度");
        itInst.nInstance = 2;
        quartz::abi::CheckItem itHole = itInst;    // 穴位的第 1 个、没跑成补的占位
        itHole.nInstance = 0;
        itHole.bCavity = true;
        itHole.dValue = std::numeric_limits<double>::quiet_NaN();
        itHole.bOk = false;
        itHole.strNote = QStringLiteral("超时（工位截止时间已过）");
        r.items = {itPlain, itInst, itHole};
        quartz::vision::NodeBrief nb;
        nb.strNode = QStringLiteral("卡尺");
        nb.status = quartz::abi::ToolStatus::Skipped;
        nb.skipReason = quartz::vision::SkipReason::NoInstance;
        nb.bOk = true;
        nb.strError = QStringLiteral("没有可测：「形状匹配」一个都没找到");
        r.nodes = {nb};
        REQUIRE(store.submit(RecordOp::insert(r)));
        store.stop();
    }
    const QString strCsv = tmp.path() + QStringLiteral("/out.csv");
    QString strErr;
    int nRows = 0;
    REQUIRE_MESSAGE(exportRecordsCsv(strDb, QDate(2026, 9, 28), QDate(2026, 9, 28), QString(), strCsv, &strErr, &nRows), strErr.toStdString());
    CHECK(nRows == 1);
    QFile f(strCsv);
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QStringList lstLines = QString::fromUtf8(f.readAll()).split(QStringLiteral("\r\n"), Qt::SkipEmptyParts);
    f.close();
    REQUIRE(lstLines.size() == 2);
    // 检查项一格：不是逐个的照旧、逐个的带前缀、占位项在判定后面带原因（整格钉死，前缀位置与分隔都在里头）
    CHECK(lstLines[1].contains(QStringLiteral(",直径=12.5 OK; #3 宽度=12.5 OK; 1 号穴 宽度=— NG · 超时（工位截止时间已过）,")));
    CHECK(lstLines[1].endsWith(QStringLiteral(",卡尺:没有可测：「形状匹配」一个都没找到")));   // 跳过的节点（末列）
    // 20260930 ZJH P6h（裁定 P6-g）：导出不随界面语言——英文界面下再导一次，穴位前缀照旧「1 号穴」（界面上是 cavity 1）
    REQUIRE_MESSAGE(quartz::ui::i18n::install(QStringLiteral("en"), &strErr), strErr.toStdString());
    CHECK(quartz::abi::instanceTagText(0, true) == QStringLiteral("cavity 1"));   // 界面那份确实换了语言（译文装上了）
    const QString strCsvEn = tmp.path() + QStringLiteral("/out_en.csv");
    const bool bExported = exportRecordsCsv(strDb, QDate(2026, 9, 28), QDate(2026, 9, 28), QString(), strCsvEn, &strErr, &nRows);
    quartz::ui::i18n::reset();   // 先卸掉再断言：译文是进程级的，断言失败也不能漏到后面的用例里
    REQUIRE_MESSAGE(bExported, strErr.toStdString());
    QFile fEn(strCsvEn);
    REQUIRE(fEn.open(QIODevice::ReadOnly));
    const QString strEn = QString::fromUtf8(fEn.readAll());
    CHECK(strEn.contains(QStringLiteral("; 1 号穴 宽度=— NG")));
}

// 20260929 ZJH P5d（表达式判定 裁定 P5-n）：提示项的判定写「提示」（不是 OK 也不是 NG），算不出的说明照旧跟在后面
TEST_CASE("P5d 导出: 提示项判定写「提示」，说明照旧跟在后面") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strDb = tmp.path() + QStringLiteral("/db/records.sqlite");
    {
        RecordStore::Config cfg;
        cfg.strDbPath = strDb;
        cfg.nRecordDays = 0;
        RecordStore store(cfg);
        REQUIRE(store.start());
        RunRow r = rowOf(QStringLiteral("工位1"), 1, true, msOf(2026, 9, 29, 20));
        quartz::abi::CheckItem itOk;
        itOk.strName = QStringLiteral("间距");
        itOk.dValue = 3.0;
        itOk.bOk = true;
        quartz::abi::CheckItem itWarn = itOk;      // 越限的提示
        itWarn.strName = QStringLiteral("偏移");
        itWarn.dValue = 0.8;
        itWarn.dMax = 0.5;
        itWarn.bWarn = true;
        quartz::abi::CheckItem itNaN = itOk;       // 算不出的提示
        itNaN.strName = QStringLiteral("算不出");
        itNaN.dValue = std::numeric_limits<double>::quiet_NaN();
        itNaN.bWarn = true;
        itNaN.strNote = QStringLiteral("除数为 0");
        quartz::abi::CheckItem itBoth = itWarn;    // 不合格又标了提示（计算节点不会这样写）：NG 压过提示
        itBoth.strName = QStringLiteral("两者");
        itBoth.bOk = false;
        r.items = {itOk, itWarn, itNaN, itBoth};
        REQUIRE(store.submit(RecordOp::insert(r)));
        store.stop();
    }
    const QString strCsv = tmp.path() + QStringLiteral("/out.csv");
    QString strErr;
    int nRows = 0;
    REQUIRE_MESSAGE(exportRecordsCsv(strDb, QDate(2026, 9, 29), QDate(2026, 9, 29), QString(), strCsv, &strErr, &nRows), strErr.toStdString());
    CHECK(nRows == 1);
    QFile f(strCsv);
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QStringList lstLines = QString::fromUtf8(f.readAll()).split(QStringLiteral("\r\n"), Qt::SkipEmptyParts);
    f.close();
    REQUIRE(lstLines.size() == 2);
    CHECK(lstLines[1].contains(QStringLiteral(",间距=3 OK; 偏移=0.8 [~0.5] 提示; 算不出=— 提示 · 除数为 0; 两者=0.8 [~0.5] NG,")));
}
