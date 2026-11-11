// 20261011 ZJH Q2c-T6：记录库「最近 N 张生产图」的用例。真 RecordStore 造库：新到旧、按工位与配方筛、
// image_state ≠ 1 不要、中止的不要、文件不在跳过且不占名额、只要 NG、库不在说原因、与写库线程同时开着照样读。
#include <doctest/doctest.h>
#include "RecentImages.h"
#include "RecordStore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

using namespace quartz::app;

namespace {
// 20261011 ZJH 一行运行记录（带图）
RunRow recentRow(const QString& strStation, const QString& strRecipe, quint64 nSeq, bool bOk, qint64 nTs, const QString& strImage, ImageState st) {
    RunRow r;
    r.nTsMs = nTs;
    r.strStation = strStation;
    r.strRecipe = strRecipe;
    r.nRunSeq = nSeq;
    r.bOk = bOk;
    r.bHasFrame = true;
    r.strOrigin = QStringLiteral("camera");
    r.strImage = strImage;
    r.imageState = st;
    return r;
}
// 20261011 ZJH 在数据根下放一个文件（模拟存图）
void touchImage(const QString& strRoot, const QString& strRel) {
    const QString strAbs = strRoot + QLatin1Char('/') + strRel;
    QDir().mkpath(QFileInfo(strAbs).absolutePath());
    QFile f(strAbs);
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write("img");
}
qint64 recentTs(int nMin) { return QDateTime(QDate(2026, 10, 11), QTime(8, nMin)).toMSecsSinceEpoch(); }
}   // namespace

TEST_CASE("Q2c-T6 最近生产图：新到旧、按工位与配方筛、只认写成了的、文件不在跳过不占名额、只要 NG") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strRoot = tmp.path();
    const QString strDb = strRoot + QStringLiteral("/db/records.sqlite");
    RecordStore::Config cfg;
    cfg.strDbPath = strDb;
    cfg.nRecordDays = 0;
    RecordStore store(cfg);
    REQUIRE(store.start());
    // 20261011 ZJH 工位1、配方甲：6 张（第 3 张文件被清盘删了、第 5 张写图被拒、第 6 张是中止的那一轮）
    const QStringList lstRel = {QStringLiteral("images/2026-10-11/工位1/OK/OK_080100_000_S1.jpg"), QStringLiteral("images/2026-10-11/工位1/NG/NG_080200_000_S2.bmp"),
                                QStringLiteral("images/2026-10-11/工位1/NG/NG_080300_000_S3.bmp"), QStringLiteral("images/2026-10-11/工位1/OK/OK_080400_000_S4.jpg"),
                                QStringLiteral("images/2026-10-11/工位1/NG/NG_080500_000_S5.bmp"), QStringLiteral("images/2026-10-11/工位1/NG/NG_080600_000_S6.bmp")};
    for (int i = 0; i < lstRel.size(); ++i) {
        const bool bOk = lstRel.at(i).contains(QStringLiteral("/OK/"));
        RunRow r = recentRow(QStringLiteral("工位1"), QStringLiteral("配方甲"), static_cast<quint64>(i + 1), bOk, recentTs(i + 1), lstRel.at(i),
                             i == 4 ? ImageState::Rejected : ImageState::Queued);
        if (i == 5) r.bAborted = true;
        REQUIRE(store.submit(RecordOp::insert(r)));
        if (i != 2) touchImage(strRoot, lstRel.at(i));   // 20261011 ZJH 第 3 张不在盘上
    }
    // 20261011 ZJH 别的工位、别的配方各一张（都不该出现）
    REQUIRE(store.submit(RecordOp::insert(recentRow(QStringLiteral("工位2"), QStringLiteral("配方甲"), 7, false, recentTs(7),
                                                    QStringLiteral("images/2026-10-11/工位2/NG/NG_080700_000_S7.bmp"), ImageState::Queued))));
    touchImage(strRoot, QStringLiteral("images/2026-10-11/工位2/NG/NG_080700_000_S7.bmp"));
    REQUIRE(store.submit(RecordOp::insert(recentRow(QStringLiteral("工位1"), QStringLiteral("配方乙"), 8, false, recentTs(8),
                                                    QStringLiteral("images/2026-10-11/工位1/NG/NG_080800_000_S8.bmp"), ImageState::Queued))));
    touchImage(strRoot, QStringLiteral("images/2026-10-11/工位1/NG/NG_080800_000_S8.bmp"));
    store.stop();   // 20261011 ZJH 排空、提交
    RecordStore writer(cfg);   // 20261011 ZJH 写端重新开着（只读连接照样能读、不抢写锁）
    REQUIRE(writer.start());
    QString strErr;
    const QVector<RecentImage> vec = listRecentImages(strDb, strRoot, QStringLiteral("工位1"), QStringLiteral("配方甲"), 20, false, &strErr);
    INFO(strErr.toStdString());
    REQUIRE(vec.size() == 3);   // 20261011 ZJH 第 1、2、4 张（3 不在盘上、5 被拒、6 中止）
    CHECK(vec[0].strPath.endsWith(QStringLiteral("S4.jpg")));   // 20261011 ZJH 新到旧
    CHECK(vec[1].strPath.endsWith(QStringLiteral("S2.bmp")));
    CHECK(vec[2].strPath.endsWith(QStringLiteral("S1.jpg")));
    CHECK(vec[0].bOk);
    CHECK_FALSE(vec[1].bOk);
    CHECK(vec[0].strOrigin == QStringLiteral("camera"));
    CHECK(QFileInfo(vec[0].strPath).isAbsolute());
    // 20261011 ZJH 名额：只要 2 张就给最新的 2 张
    CHECK(listRecentImages(strDb, strRoot, QStringLiteral("工位1"), QStringLiteral("配方甲"), 2, false, &strErr).size() == 2);
    // 20261011 ZJH 只要 NG：最新的 NG 是第 2 张（3 不在盘上、5 被拒、6 中止）
    const QVector<RecentImage> vecNg = listRecentImages(strDb, strRoot, QStringLiteral("工位1"), QStringLiteral("配方甲"), 1, true, &strErr);
    REQUIRE(vecNg.size() == 1);
    CHECK(vecNg[0].strPath.endsWith(QStringLiteral("S2.bmp")));
    // 20261011 ZJH 不按配方筛：配方乙那张（最新）也进来
    const QVector<RecentImage> vecAll = listRecentImages(strDb, strRoot, QStringLiteral("工位1"), QString(), 20, false, &strErr);
    REQUIRE(vecAll.size() == 4);
    CHECK(vecAll[0].strPath.endsWith(QStringLiteral("S8.bmp")));
    writer.stop();
}

TEST_CASE("Q2c-T6 最近生产图：库不在说原因、要 0 张给空") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    QString strErr;
    CHECK(listRecentImages(tmp.path() + QStringLiteral("/没有.sqlite"), tmp.path(), QStringLiteral("工位1"), QString(), 20, false, &strErr).isEmpty());
    CHECK_FALSE(strErr.isEmpty());
    CHECK(listRecentImages(tmp.path() + QStringLiteral("/没有.sqlite"), tmp.path(), QStringLiteral("工位1"), QString(), 0, false, nullptr).isEmpty());
}

// 20261111 ZJH 评审 G1：runs.image 指到同组帧文件（第一路缺席时会这样）时，最近图像不交出它——回测样本只要每件一张主帧
TEST_CASE("RecentImages: a record whose image is a peer frame (_C<n>) is skipped") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strRoot = tmp.path();
    const QString strDb = strRoot + QStringLiteral("/db/records.sqlite");
    RecordStore::Config cfg;
    cfg.strDbPath = strDb;
    cfg.nRecordDays = 0;
    RecordStore store(cfg);
    REQUIRE(store.start());
    const QString strMain = QStringLiteral("images/2026-10-11/工位1/NG/NG_080100_000_S1.bmp");     // 20261111 ZJH 主路图
    const QString strPeer = QStringLiteral("images/2026-10-11/工位1/NG/NG_080200_000_S2_C2.bmp");   // 20261111 ZJH 同组帧（更新）
    REQUIRE(store.submit(RecordOp::insert(recentRow(QStringLiteral("工位1"), QStringLiteral("配方甲"), 1, false, recentTs(1), strMain, ImageState::Queued))));
    REQUIRE(store.submit(RecordOp::insert(recentRow(QStringLiteral("工位1"), QStringLiteral("配方甲"), 2, false, recentTs(2), strPeer, ImageState::Queued))));
    touchImage(strRoot, strMain);
    touchImage(strRoot, strPeer);
    store.stop();
    QString strErr;
    const QVector<RecentImage> vec = listRecentImages(strDb, strRoot, QStringLiteral("工位1"), QStringLiteral("配方甲"), 20, false, &strErr);
    INFO(strErr.toStdString());
    REQUIRE(vec.size() == 1);   // 20261111 ZJH 同组帧那条被跳过
    CHECK(vec[0].strPath.endsWith(QStringLiteral("S1.bmp")));
}
