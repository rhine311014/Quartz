// 20260927 ZJH ① 结果落库与按条件存图：落盘出口整条链（真写图 + 真写库 + 真清盘，临时根目录）。判据——
//   ① NG 存图、OK 不存（只存 NG 模式）；行里带图路径与「已交写」；图落在 images/<日期>/<工位>/NG/NG_…；
//   ② 来源：模拟相机的图进 images_replay、行里 origin=sim；关掉「模拟也落盘」则一行不写；文件来源 origin=file；
//   ③ 中止只写行、不存图；
//   ④ 在途上限：K=2 时 OK 最多占 1 格、NG 占满 2 格，第三张被拒并在行里记「被拒」；
//   ⑤ 装配前等写图队列清空；
//   ⑥ 闸门关着：行里记「停存」、不交写；
//   ⑦ 数据根独占：同一个根上第二个出口起不来，并说清原因；
//   ⑧ 清盘删了图 → 行里改成「已清理」。
#include "PersistService.h"
#include "PersistPolicy.h"
#include "ResponsiveWait.h"   // 20261029 ZJH 审核 A6-4：装配前的等待走局部循环
#include <doctest/doctest.h>
#include <QCoreApplication>   // 20261029 ZJH 审核 A6-4：转事件循环
#include <QTimer>             // 20261029 ZJH 审核 A6-4：主线程定时器
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QSize>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QThread>
#include <HalconCpp.h>

using namespace quartz::app;
using namespace quartz::vision;

namespace {

bool waitUntil(const std::function<bool()>& pred, int nTimeoutMs) {
    QElapsedTimer t;
    t.start();
    while (!pred() && t.elapsed() < nTimeoutMs) QThread::msleep(5);
    return pred();
}

struct Reader {
    QString strConn;
    QSqlDatabase db;
    explicit Reader(const QString& strPath) {
        static int s_n = 0;
        strConn = QStringLiteral("persist_reader_%1").arg(++s_n);
        db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), strConn);
        db.setDatabaseName(strPath);
        db.open();
    }
    ~Reader() {
        db.close();
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(strConn);
    }
    QVariant scalar(const QString& strSql) {
        QSqlQuery q(db);
        if (!q.exec(strSql) || !q.next()) return QVariant();
        return q.value(0);
    }
};

// 20260927 ZJH 造一条记录：带帧（相机名 + 一张图）与显示包；nW×nH 越大写得越慢（在途上限用例要靠它）
RunRecord makeRec(const QString& strStation, const QString& strCam, quint64 nSeq, bool bOk, int nW = 64, int nH = 48, qint64 nWallMs = 0) {
    RunRecord rec;
    rec.strStation = strStation;
    rec.nRunSeq = nSeq;
    rec.nFrameId = nSeq;
    rec.nPartNo = nSeq + 500;
    rec.bOk = bOk;
    rec.bHasFrame = true;
    rec.nWallMs = nWallMs != 0 ? nWallMs : QDateTime::currentMSecsSinceEpoch();
    auto pF = std::make_shared<quartz::abi::Frame>();
    pF->strCamera = strCam;
    HalconCpp::HImage ho;
    ho.GenImageConst("byte", nW, nH);
    pF->hoImage = ho.AddNoiseWhite(60);
    rec.pFrame = pF;
    auto pPack = std::make_shared<DisplayPack>();
    quartz::abi::CheckItem it;
    it.strNode = QStringLiteral("判定");
    it.strName = QStringLiteral("面积");
    it.dValue = 42.0;
    it.bOk = bOk;
    pPack->items = {it};
    pPack->bOk = bOk;
    rec.pDisplay = pPack;
    return rec;
}

StorageConfig baseCfg() {
    StorageConfig c;
    c.images.mode = ImageSaveMode::NgOnly;
    c.images.strFormatNg = QStringLiteral("bmp");
    c.images.strFormatOk = QStringLiteral("jpeg");
    c.disk.dMaxGB = 0;       // 20260927 ZJH 用例里不按容量删（个别用例自己开）
    c.disk.dMinFreeGB = 0;
    return c;
}

QString dbOf(const QString& strRoot) { return strRoot + QStringLiteral("/data/db/records.sqlite"); }

// 20260927 ZJH 失败时把出口状态整句打出来，一眼看出图是被拒、停存还是写失败
std::string statusText(const PersistStatus& st) {
    return QStringLiteral("active=%1 queued=%2 written=%3 rejected=%4 gated=%5 failed=%6 okGate=%7 ngGate=%8 err=%9 why=%10")
        .arg(st.bActive).arg(st.nImagesQueued).arg(st.nImagesWritten).arg(st.nImagesRejected).arg(st.nImagesGated)
        .arg(st.nImagesFailed).arg(st.bOkGateOpen).arg(st.bNgGateOpen).arg(st.strLastImageError, st.strInactiveWhy).toStdString();
}

}

TEST_CASE("落盘出口 ①: NG 存图、OK 不存；行里带图路径与状态") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    PersistService ps(baseCfg(), true, tmp.path());
    REQUIRE(ps.start());
    ps.beginAssembly(QStringLiteral("方案A"));
    ps.noteStation(QStringLiteral("工位1"), false, {QStringLiteral("Cam1")});
    ps.noteCamera(QStringLiteral("Cam1"), false);
    ps.onRecord(makeRec(QStringLiteral("工位1"), QStringLiteral("Cam1"), 1, false));
    ps.onRecord(makeRec(QStringLiteral("工位1"), QStringLiteral("Cam1"), 2, true));
    REQUIRE(waitUntil([&ps] { return ps.status().nImagesWritten == 1; }, 10000));
    ps.stop();
    const PersistStatus st = ps.status();
    CHECK(st.nRowsSubmitted == 2);
    CHECK(st.nImagesQueued == 1);
    Reader rd(dbOf(tmp.path()));
    const QString strImg = rd.scalar(QStringLiteral("SELECT image FROM runs WHERE run_seq = 1")).toString();
    INFO(strImg.toStdString());
    CHECK(strImg.startsWith(QStringLiteral("images/") + dayString(QDateTime::currentMSecsSinceEpoch()) + QStringLiteral("/工位1/NG/NG_")));
    CHECK(strImg.endsWith(QStringLiteral("_P501_S1.bmp")));
    CHECK(QFileInfo::exists(tmp.path() + QStringLiteral("/data/") + strImg));
    CHECK(rd.scalar(QStringLiteral("SELECT image_state FROM runs WHERE run_seq = 1")).toInt() == static_cast<int>(ImageState::Queued));
    CHECK(rd.scalar(QStringLiteral("SELECT image FROM runs WHERE run_seq = 2")).isNull());   // OK 不存图
    CHECK(rd.scalar(QStringLiteral("SELECT recipe FROM runs WHERE run_seq = 2")).toString() == QStringLiteral("方案A"));
    CHECK(rd.scalar(QStringLiteral("SELECT origin FROM runs WHERE run_seq = 2")).toString() == QStringLiteral("camera"));
}

// 20261109 ZJH CPK 统计 P2：这一件随件落盘的数（RunRecord::mapVals，工位线程上抄好）随同一行进库的 vals 列；没有的行写 NULL
TEST_CASE("CPK2 persist: a part's own values (RunRecord::mapVals) land in the vals column of that part's row; a part without values writes NULL") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    PersistService ps(baseCfg(), true, tmp.path());
    REQUIRE(ps.start());
    ps.beginAssembly(QStringLiteral("配方甲"));
    ps.noteStation(QStringLiteral("装配1"), true, {});   // 20261109 ZJH 对位工位按文件来源登记（同 SolutionAssembler：节拍器来源）
    RunRecord rec = makeRec(QStringLiteral("装配1"), QStringLiteral("节拍"), 1, true);
    rec.mapVals = {{QStringLiteral("asm.rck.dx"), 0.002}, {QStringLiteral("asm.res.x"), 0.002}};   // 20261109 ZJH 一次 OK 的复检
    ps.onRecord(rec);
    ps.onRecord(makeRec(QStringLiteral("装配1"), QStringLiteral("节拍"), 2, true));   // 20261109 ZJH 没有随件落盘的数
    REQUIRE(waitUntil([&ps] { return ps.status().nRowsSubmitted == 2; }, 10000));
    ps.stop();
    Reader rd(dbOf(tmp.path()));
    CHECK(rd.scalar(QStringLiteral("SELECT vals FROM runs WHERE run_seq = 1")).toString() == QStringLiteral("{\"asm.rck.dx\":0.002,\"asm.res.x\":0.002}"));
    CHECK(rd.scalar(QStringLiteral("SELECT vals FROM runs WHERE run_seq = 2")).isNull());
    CHECK(rd.scalar(QStringLiteral("SELECT recipe FROM runs WHERE run_seq = 1")).toString() == QStringLiteral("配方甲"));   // 20261109 ZJH recipe 列 = 装配时给的名字（分层方案 = 配方名）
}

// 20261109 ZJH CPK 统计 P3（设计「P3 定」origin）：对位工位（装配节拍来源，帧上的相机名是「装配节拍」、不是任何一台登记过的相机）的行
// 按它拍照位置用的相机定来源——有一台真相机就是 camera（关了「模拟 / 回放也落盘」照样落库），全是模拟相机才是 sim，没有相机（位置全是图片）是 file
TEST_CASE("CPK3 persist origin: an assembly station's rows follow its positions' cameras - any real camera makes them camera rows (stored with replay sources off), all simulated makes sim, none makes file") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    StorageConfig cfg = baseCfg();
    cfg.bIncludeSimulated = false;   // 20261109 ZJH 关「模拟 / 回放也落盘」
    PersistService ps(cfg, true, tmp.path());
    REQUIRE(ps.start());
    ps.beginAssembly(QStringLiteral("配方甲"));
    ps.noteCamera(QStringLiteral("Cam1"), false);   // 20261109 ZJH 真相机
    ps.noteCamera(QStringLiteral("Sim1"), true);    // 20261109 ZJH 模拟相机
    ps.noteStation(QStringLiteral("装配真"), false, {QStringLiteral("Sim1"), QStringLiteral("Cam1")});   // 20261109 ZJH 拍照位置一台模拟一台真
    ps.noteStation(QStringLiteral("装配仿"), false, {QStringLiteral("Sim1")});                           // 20261109 ZJH 拍照位置全是模拟
    ps.noteStation(QStringLiteral("装配图"), true, {});                                                  // 20261109 ZJH 拍照位置全是图片
    ps.onRecord(makeRec(QStringLiteral("装配真"), QStringLiteral("装配节拍"), 1, true));
    ps.onRecord(makeRec(QStringLiteral("装配仿"), QStringLiteral("装配节拍"), 2, true));
    ps.onRecord(makeRec(QStringLiteral("装配图"), QStringLiteral("装配节拍"), 3, true));
    REQUIRE_MESSAGE(waitUntil([&ps] { return ps.status().nRowsSubmitted >= 1; }, 10000), statusText(ps.status()));
    StorageConfig cfgOn = cfg;
    cfgOn.bIncludeSimulated = true;   // 20261109 ZJH 再打开：回放来源的行按 sim / file 记
    ps.applyConfig(cfgOn, true);
    ps.onRecord(makeRec(QStringLiteral("装配仿"), QStringLiteral("装配节拍"), 4, true));
    ps.onRecord(makeRec(QStringLiteral("装配图"), QStringLiteral("装配节拍"), 5, true));
    REQUIRE_MESSAGE(waitUntil([&ps] { return ps.status().nRowsSubmitted == 3; }, 10000), statusText(ps.status()));
    ps.stop();
    Reader rd(dbOf(tmp.path()));
    CHECK(rd.scalar(QStringLiteral("SELECT origin FROM runs WHERE run_seq = 1")).toString() == QStringLiteral("camera"));
    CHECK(rd.scalar(QStringLiteral("SELECT COUNT(*) FROM runs WHERE run_seq IN (2, 3)")).toInt() == 0);   // 20261109 ZJH 关着时回放来源一行不写
    CHECK(rd.scalar(QStringLiteral("SELECT origin FROM runs WHERE run_seq = 4")).toString() == QStringLiteral("sim"));
    CHECK(rd.scalar(QStringLiteral("SELECT origin FROM runs WHERE run_seq = 5")).toString() == QStringLiteral("file"));
}

// 20260929 ZJH 16 位图（先红后绿）：出口在写之前按格式算好相对路径记进库——格式换成 png 必须在算路径之前定，
// 否则库里记 .bmp、盘上是 .png，追溯时点开是空的（修之前更糟：bmp 写 16 位图直接失败）
TEST_CASE("落盘出口 ⑨: 16 位图按 bmp 配置存 NG——库里的路径与盘上的文件都是 .png，读回来仍是 16 位") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    PersistService ps(baseCfg(), true, tmp.path());   // NG 配的是 bmp
    REQUIRE(ps.start());
    ps.beginAssembly(QStringLiteral("方案A"));
    ps.noteStation(QStringLiteral("工位1"), false, {QStringLiteral("Cam1")});
    ps.noteCamera(QStringLiteral("Cam1"), false);
    RunRecord rec = makeRec(QStringLiteral("工位1"), QStringLiteral("Cam1"), 1, false);
    auto pF = std::make_shared<quartz::abi::Frame>(*rec.pFrame);   // 换成一张 16 位图
    HalconCpp::HImage ho16;
    ho16.GenImageConst("uint2", 64, 48);
    pF->hoImage = ho16.ScaleImage(1.0, 1000.0);
    rec.pFrame = pF;
    ps.onRecord(rec);
    REQUIRE_MESSAGE(waitUntil([&ps] { return ps.status().nImagesWritten == 1; }, 10000), statusText(ps.status()));
    ps.stop();
    Reader rd(dbOf(tmp.path()));
    const QString strImg = rd.scalar(QStringLiteral("SELECT image FROM runs WHERE run_seq = 1")).toString();
    INFO(strImg.toStdString());
    CHECK(strImg.endsWith(QStringLiteral("_P501_S1.png")));
    const QString strAbs = tmp.path() + QStringLiteral("/data/") + strImg;
    REQUIRE(QFileInfo::exists(strAbs));
    HalconCpp::HImage back;
    back.ReadImage(strAbs.toStdString().c_str());
    CHECK(QString::fromUtf8(back.GetImageType()[0].S().Text()) == QStringLiteral("uint2"));
}

TEST_CASE("落盘出口 ②③: 来源分流（模拟 / 文件）；关掉模拟一行不写；中止只写行") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    StorageConfig cfg = baseCfg();
    cfg.images.mode = ImageSaveMode::All;
    PersistService ps(cfg, true, tmp.path());
    REQUIRE(ps.start());
    ps.beginAssembly(QStringLiteral("方案A"));
    ps.noteStation(QStringLiteral("仿真工位"), false, {QStringLiteral("Sim1")});
    ps.noteCamera(QStringLiteral("Sim1"), true);
    ps.noteStation(QStringLiteral("文件工位"), true, {});
    ps.onRecord(makeRec(QStringLiteral("仿真工位"), QStringLiteral("Sim1"), 1, true));
    ps.onRecord(makeRec(QStringLiteral("文件工位"), QStringLiteral("文件回放"), 2, false));
    RunRecord recAbort = makeRec(QStringLiteral("仿真工位"), QStringLiteral("Sim1"), 3, false);
    recAbort.report.bAborted = true;
    ps.onRecord(recAbort);
    INFO(statusText(ps.status()));
    REQUIRE(waitUntil([&ps] { return ps.status().nImagesWritten == 2; }, 10000));
    // 20260927 ZJH 关掉「模拟也落盘」：这两类工位一行不写、一张不存
    cfg.bIncludeSimulated = false;
    ps.applyConfig(cfg, true);
    ps.onRecord(makeRec(QStringLiteral("仿真工位"), QStringLiteral("Sim1"), 4, false));
    ps.stop();
    CHECK(ps.status().nRowsSubmitted == 3);
    Reader rd(dbOf(tmp.path()));
    CHECK(rd.scalar(QStringLiteral("SELECT origin FROM runs WHERE run_seq = 1")).toString() == QStringLiteral("sim"));
    CHECK(rd.scalar(QStringLiteral("SELECT image FROM runs WHERE run_seq = 1")).toString().startsWith(QStringLiteral("images_replay/")));
    CHECK(rd.scalar(QStringLiteral("SELECT origin FROM runs WHERE run_seq = 2")).toString() == QStringLiteral("file"));
    CHECK(rd.scalar(QStringLiteral("SELECT image FROM runs WHERE run_seq = 2")).toString().startsWith(QStringLiteral("images_replay/")));
    CHECK(rd.scalar(QStringLiteral("SELECT image FROM runs WHERE run_seq = 3")).isNull());   // 中止：只写行
    CHECK(rd.scalar(QStringLiteral("SELECT aborted FROM runs WHERE run_seq = 3")).toInt() == 1);
    CHECK(rd.scalar(QStringLiteral("SELECT COUNT(*) FROM runs WHERE run_seq = 4")).toInt() == 0);
    CHECK_FALSE(QFileInfo::exists(tmp.path() + QStringLiteral("/data/images")));   // 生产子树一张没有
}

TEST_CASE("落盘出口 ④⑤: 在途上限（OK 让一格给 NG）；装配前等写图队列清空") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    StorageConfig cfg = baseCfg();
    cfg.images.mode = ImageSaveMode::All;
    cfg.images.strFormatNg = QStringLiteral("png");   // 20260927 ZJH png 写得慢：几张连着交时前面的一定还在途
    cfg.images.strFormatOk = QStringLiteral("png");
    cfg.nInFlightPerCamera = 2;
    PersistService ps(cfg, true, tmp.path());
    REQUIRE(ps.start());
    ps.beginAssembly(QStringLiteral("方案A"));
    REQUIRE(ps.inFlightReserve() == 2);
    ps.noteStation(QStringLiteral("工位1"), false, {QStringLiteral("Cam1")});
    ps.noteCamera(QStringLiteral("Cam1"), false);
    // 20260927 ZJH K=2：OK 最多占 1 格——第二张 OK 被拒；NG 可以占满 2 格——再来一张 NG 被拒
    ps.onRecord(makeRec(QStringLiteral("工位1"), QStringLiteral("Cam1"), 1, true, 3000, 2000));
    ps.onRecord(makeRec(QStringLiteral("工位1"), QStringLiteral("Cam1"), 2, true, 3000, 2000));
    ps.onRecord(makeRec(QStringLiteral("工位1"), QStringLiteral("Cam1"), 3, false, 3000, 2000));
    ps.onRecord(makeRec(QStringLiteral("工位1"), QStringLiteral("Cam1"), 4, false, 3000, 2000));
    INFO(statusText(ps.status()));
    CHECK(ps.status().nImagesRejected == 2);
    // 20260927 ZJH 装配前等写图队列清空：返回时在途全部还回来
    ps.setQuiesceTimeoutMs(20000);
    ps.beginAssembly(QStringLiteral("方案A"));
    CHECK(ps.status().nImagesWritten == 2);
    CHECK(ps.status().nImageQueueDepth == 0);
    ps.stop();
    Reader rd(dbOf(tmp.path()));
    CHECK(rd.scalar(QStringLiteral("SELECT image_state FROM runs WHERE run_seq = 1")).toInt() == static_cast<int>(ImageState::Queued));
    CHECK(rd.scalar(QStringLiteral("SELECT image_state FROM runs WHERE run_seq = 2")).toInt() == static_cast<int>(ImageState::Rejected));
    CHECK(rd.scalar(QStringLiteral("SELECT image_state FROM runs WHERE run_seq = 3")).toInt() == static_cast<int>(ImageState::Queued));
    CHECK(rd.scalar(QStringLiteral("SELECT image_state FROM runs WHERE run_seq = 4")).toInt() == static_cast<int>(ImageState::Rejected));
}

// 20261029 ZJH 审核 A6-4：装配前等写图队列清空（最长 m_nQuiesceMs，缺省 5 s）原来在界面线程上 msleep 轮询——大图写慢盘时界面「未响应」、
// 20261029 ZJH 排队的 PLC 命令也等着。现在那段纯等待走 ResponsiveWait（开着、在主线程时放临时线程，主线程局部循环里定时器照走）；改登记表的几行留在调用线程
TEST_CASE("Audit A6-4 落盘出口: 装配前等写图队列清空走 ResponsiveWait——等的时候主线程的定时器照常响，等完在途已清、登记表已重置") {
    QTemporaryDir tmp;   // 20261029 ZJH 临时数据根（不碰现场）
    REQUIRE(tmp.isValid());
    StorageConfig cfg = baseCfg();
    cfg.images.mode = ImageSaveMode::All;                // 20261029 ZJH 全存：OK 也交写
    cfg.images.strFormatNg = QStringLiteral("png");      // 20261029 ZJH png 写得慢：交了马上装配时一定还在途
    cfg.images.strFormatOk = QStringLiteral("png");
    cfg.nInFlightPerCamera = 2;                          // 20261029 ZJH 每台相机最多 2 张在途
    PersistService ps(cfg, true, tmp.path());
    REQUIRE(ps.start());
    ps.beginAssembly(QStringLiteral("方案A"));            // 20261029 ZJH 第一次装配（此刻没有在途：不等）
    ps.noteStation(QStringLiteral("工位1"), false, {QStringLiteral("Cam1")});
    ps.noteCamera(QStringLiteral("Cam1"), false);
    ps.onRecord(makeRec(QStringLiteral("工位1"), QStringLiteral("Cam1"), 1, false, 3000, 2000));   // 20261029 ZJH 两张大 NG 图交写（在途）
    ps.onRecord(makeRec(QStringLiteral("工位1"), QStringLiteral("Cam1"), 2, false, 3000, 2000));
    REQUIRE(ps.status().nImagesWritten < 2);             // 20261029 ZJH 前提：还没全写完（装配时有在途要等）
    ps.setQuiesceTimeoutMs(20000);                       // 20261029 ZJH 等得起（慢机器）
    quartz::foundation::ResponsiveWait::setEnabled(true);   // 20261029 ZJH 组合根打开的那种（界面模式）
    bool bReturned = false;          // 20261029 ZJH beginAssembly 回来了没有
    bool bFiredDuringWait = false;   // 20261029 ZJH 定时器在等的时候就响了（主线程没被 msleep 卡住）
    bool bActiveInTimer = false;     // 20261029 ZJH 定时器里看到正处在局部等待里
    QTimer::singleShot(20, [&] {     // 20261029 ZJH 20 ms 后的一个界面定时器
        bFiredDuringWait = !bReturned;
        bActiveInTimer = quartz::foundation::ResponsiveWait::active();
    });
    ps.beginAssembly(QStringLiteral("方案B"));            // 20261029 ZJH 被测：第二次装配要等在途写完
    bReturned = true;
    quartz::foundation::ResponsiveWait::setEnabled(false);   // 20261029 ZJH 关掉，别漏给后面的用例
    QElapsedTimer t;                 // 20261029 ZJH 等定时器（原来的写法下它要到这里才响）
    t.start();
    while (t.elapsed() < 500) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    // 20261029 ZJH 这段测：等的时候主线程照样处理定时器（原来 msleep 轮询：定时器要等 beginAssembly 回来才响）
    CHECK(bFiredDuringWait);
    CHECK(bActiveInTimer);
    // 20261029 ZJH 这段测：等完了才回来——在途的 2 张都写完、队列空（等待挪到临时线程上，语义不变）
    INFO(statusText(ps.status()));
    CHECK(ps.status().nImagesWritten == 2);
    CHECK(ps.status().nImageQueueDepth == 0);
    ps.stop();
}

TEST_CASE("落盘出口 ⑥: 闸门关着——行里记「停存」，不交写") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    // 20260927 ZJH 先铺一张 2 KB 的旧 NG 图，配额设 1 KB、停存模式：清盘一轮下来两个闸门都关
    const QString strOld = tmp.path() + QStringLiteral("/data/images/2026-01-01/工位1/NG/NG_100000_000_S1.bmp");
    REQUIRE(QDir().mkpath(QFileInfo(strOld).absolutePath()));
    {
        QFile f(strOld);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(QByteArray(2048, 'x'));
    }
    StorageConfig cfg = baseCfg();
    cfg.disk.dMaxGB = 1.0 / (1024.0 * 1024.0);   // 1 KB
    cfg.disk.whenFull = DiskFullAction::Stop;
    cfg.disk.nOkDays = 0;
    cfg.disk.nNgDays = 0;
    PersistService ps(cfg, true, tmp.path());
    REQUIRE(ps.start());
    REQUIRE(waitUntil([&ps] { return !ps.status().bNgGateOpen; }, 10000));
    ps.beginAssembly(QStringLiteral("方案A"));
    ps.noteStation(QStringLiteral("工位1"), false, {QStringLiteral("Cam1")});
    ps.onRecord(makeRec(QStringLiteral("工位1"), QStringLiteral("Cam1"), 1, false));
    ps.stop();
    const PersistStatus st = ps.status();
    CHECK(st.nImagesGated == 1);
    CHECK(st.nImagesQueued == 0);
    CHECK(st.strGateWhy == QStringLiteral("配额满"));
    Reader rd(dbOf(tmp.path()));
    CHECK(rd.scalar(QStringLiteral("SELECT image_state FROM runs WHERE run_seq = 1")).toInt() == static_cast<int>(ImageState::Gated));
    CHECK(QFileInfo::exists(strOld));   // 停存模式不删
}

TEST_CASE("落盘出口 ⑦: 同一个数据根上第二个出口起不来，并说清原因") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    PersistService ps1(baseCfg(), true, tmp.path());
    REQUIRE(ps1.start());
    PersistService ps2(baseCfg(), true, tmp.path());
    CHECK_FALSE(ps2.start());
    CHECK_FALSE(ps2.status().bActive);
    CHECK(ps2.status().strInactiveWhy.contains(QStringLiteral("占用")));
    // 20260927 ZJH 不工作的出口收到记录什么也不做、不崩
    ps2.onRecord(makeRec(QStringLiteral("工位1"), QStringLiteral("Cam1"), 1, false));
    ps1.stop();
    CHECK(ps2.start());   // 前一个放了锁，后一个就起得来
    ps2.stop();
    // 20260927 ZJH 网络路径与盘根：起不来，原因写清楚
    StorageConfig cfgNet = baseCfg();
    cfgNet.strDataRoot = QStringLiteral("//server/share/quartz");
    PersistService ps3(cfgNet, true, tmp.path());
    CHECK_FALSE(ps3.start());
    CHECK(ps3.status().strInactiveWhy.contains(QStringLiteral("网络")));
}

TEST_CASE("落盘出口 ⑧: 清盘删了图，行里改成「已清理」") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    StorageConfig cfg = baseCfg();
    cfg.disk.nNgDays = 30;
    cfg.nRecordDays = 0;   // 20260927 ZJH 库行一直留：这条 40 天前的行若按缺省 30 天修剪，会先于清盘被删掉，就看不到「已清理」了
    PersistService ps(cfg, true, tmp.path());
    REQUIRE(ps.start());
    ps.beginAssembly(QStringLiteral("方案A"));
    ps.noteStation(QStringLiteral("工位1"), false, {QStringLiteral("Cam1")});
    // 20260927 ZJH 一条 40 天前的 NG：图写进 40 天前的日期目录
    const qint64 nOld = QDateTime::currentMSecsSinceEpoch() - 40LL * 86400000;
    ps.onRecord(makeRec(QStringLiteral("工位1"), QStringLiteral("Cam1"), 1, false, 64, 48, nOld));
    REQUIRE(waitUntil([&ps] { return ps.status().nImagesWritten == 1; }, 10000));
    const QString strDb = dbOf(tmp.path());
    QString strImg;
    {
        Reader rd(strDb);
        REQUIRE(waitUntil([&rd] { return !rd.scalar(QStringLiteral("SELECT image FROM runs WHERE run_seq = 1")).isNull(); }, 5000));
        strImg = rd.scalar(QStringLiteral("SELECT image FROM runs WHERE run_seq = 1")).toString();
    }
    // 20260927 ZJH 刚写的文件受「60 s 内不删」保护：把修改时间拨回去，再改一次配置叫醒清盘
    {
        QFile f(tmp.path() + QStringLiteral("/data/") + strImg);
        REQUIRE(f.open(QIODevice::ReadWrite));
        REQUIRE(f.setFileTime(QDateTime::fromMSecsSinceEpoch(nOld), QFileDevice::FileModificationTime));
    }
    ps.applyConfig(cfg, true);
    REQUIRE(waitUntil([&] { return !QFileInfo::exists(tmp.path() + QStringLiteral("/data/") + strImg); }, 10000));
    REQUIRE(waitUntil([&] {
        Reader rd(strDb);
        return rd.scalar(QStringLiteral("SELECT image_state FROM runs WHERE run_seq = 1")).toInt() == static_cast<int>(ImageState::Purged);
    }, 10000));
    ps.stop();
    CHECK(ps.status().nDeletedFiles == 1);
}

// ============================================================================
// 20261111 ZJH 多路存图（多相机 / 多图像源工位每一拍的帧是「主帧 + 同组帧」）：每一路都存，文件名按路在工位里的固定位置加 _C<序号+1>；
// 数据库不改（runs.image 仍只记主路路径）。判据——
//   ① 主帧 + 2 个同组帧（图幅各异）：落盘 3 个文件、后缀对、各文件图幅对应各自那一路；runs 仍一行、image 是主路路径；
//   ② 抽样（每 N 件存一件）：各路同存同不存，抽样计数每件只前进一次；
//   ③ 某一路缺席时不存它、其余路后缀不变；某一路令牌被占满时只丢这一路（主路与库行不受影响）；
//   ④ 路标签工位（"@route/…"，文件来源）与真相机工位（相机名）两种同组帧都存。
// ============================================================================
namespace {

// 20261111 ZJH 一个同组帧的造法：标签（相机名或路标签）与图幅
struct PeerSpec {
    QString strTag;   // 20261111 ZJH 同组帧的 strCamera
    int     nW = 80;  // 20261111 ZJH 图宽
    int     nH = 60;  // 20261111 ZJH 图高
};

// 20261111 ZJH 造一条多路记录：主帧标签 strMainTag、主帧 64×48；同组帧各按自己的图幅与标签挂进 vecPeers
RunRecord makeMultiRec(const QString& strStation, const QString& strMainTag, quint64 nSeq, bool bOk, const QVector<PeerSpec>& vecPeers) {
    RunRecord rec = makeRec(strStation, strMainTag, nSeq, bOk);   // 20261111 ZJH 主帧沿用 makeRec 的造法
    auto pMain = std::make_shared<quartz::abi::Frame>(*rec.pFrame);   // 20261111 ZJH 主帧外壳：要往里挂同组帧
    for (const PeerSpec& spec : vecPeers) {   // 20261111 ZJH 逐个造同组帧
        auto pPeer = std::make_shared<quartz::abi::Frame>();   // 20261111 ZJH 一个同组帧
        pPeer->strCamera = spec.strTag;   // 20261111 ZJH 标签
        HalconCpp::HImage ho;   // 20261111 ZJH 它的图
        ho.GenImageConst("byte", spec.nW, spec.nH);
        pPeer->hoImage = ho.AddNoiseWhite(60);   // 20261111 ZJH 带噪声，写出来的文件不是空的
        pMain->vecPeers.push_back(pPeer);   // 20261111 ZJH 挂进主帧的同组帧
    }
    rec.pFrame = pMain;   // 20261111 ZJH 换成带同组帧的主帧
    return rec;
}

// 20261111 ZJH 今天这个工位的 NG 目录（树 = images 或 images_replay）
QString ngDirOf(const QString& strRoot, const char* pszTree, const QString& strStation) {
    return strRoot + QStringLiteral("/data/") + QLatin1String(pszTree) + QLatin1Char('/') + dayString(QDateTime::currentMSecsSinceEpoch())
           + QLatin1Char('/') + stationDirName(strStation) + QStringLiteral("/NG");   // 20261111 ZJH 拼出目录
}

// 20261111 ZJH NG 目录里按名字过滤出的文件名，排序
QStringList ngFiles(const QString& strRoot, const char* pszTree, const QString& strStation, const QString& strFilter) {
    QStringList lst = QDir(ngDirOf(strRoot, pszTree, strStation)).entryList({strFilter}, QDir::Files);   // 20261111 ZJH 按过滤串列文件
    lst.sort();   // 20261111 ZJH 排序后好比较
    return lst;   // 20261111 ZJH 文件名表
}

// 20261111 ZJH NG 目录里第一个匹配过滤串的文件的图幅，没有或读不出为 0×0
QSize firstImageSize(const QString& strRoot, const char* pszTree, const QString& strStation, const QString& strFilter) {
    const QStringList lst = ngFiles(strRoot, pszTree, strStation, strFilter);   // 20261111 ZJH 匹配的文件
    if (lst.isEmpty()) return QSize(0, 0);   // 20261111 ZJH 没有这个文件
    HalconCpp::HImage img;   // 20261111 ZJH 读回来的图
    img.ReadImage((ngDirOf(strRoot, pszTree, strStation) + QLatin1Char('/') + lst.first()).toStdString().c_str());
    Hlong nW = 0, nH = 0;   // 20261111 ZJH 图幅
    img.GetImageSize(&nW, &nH);
    return QSize(static_cast<int>(nW), static_cast<int>(nH));   // 20261111 ZJH 交回
}

}

TEST_CASE("PersistService multi-route: main frame plus two peers (different sizes) writes three files with route suffixes, one runs row recording only the main path") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    PersistService ps(baseCfg(), true, tmp.path());   // 20261111 ZJH 只存 NG，bmp
    REQUIRE(ps.start());
    ps.beginAssembly(QStringLiteral("方案A"));
    ps.noteStation(QStringLiteral("工位1"), false, {QStringLiteral("Cam1"), QStringLiteral("Cam2"), QStringLiteral("Cam3")});   // 20261111 ZJH 三相机工位
    for (const char* psz : {"Cam1", "Cam2", "Cam3"}) ps.noteCamera(QString::fromLatin1(psz), false);   // 20261111 ZJH 都是真相机
    ps.onRecord(makeMultiRec(QStringLiteral("工位1"), QStringLiteral("Cam1"), 1, false,
                             {PeerSpec{QStringLiteral("Cam2"), 80, 60}, PeerSpec{QStringLiteral("Cam3"), 96, 72}}));
    REQUIRE_MESSAGE(waitUntil([&ps] { return ps.status().nImagesWritten == 3; }, 10000), statusText(ps.status()));
    ps.stop();
    const QString strSt = QStringLiteral("工位1");   // 20261111 ZJH 工位名
    // 20261111 ZJH 三个文件：主路无后缀、_C2、_C3
    CHECK(ngFiles(tmp.path(), kImageTreeProd, strSt, QStringLiteral("*")).size() == 3);
    const QStringList lstMain = ngFiles(tmp.path(), kImageTreeProd, strSt, QStringLiteral("*_S1.bmp"));
    REQUIRE(lstMain.size() == 1);
    REQUIRE(ngFiles(tmp.path(), kImageTreeProd, strSt, QStringLiteral("*_S1_C2.bmp")).size() == 1);
    REQUIRE(ngFiles(tmp.path(), kImageTreeProd, strSt, QStringLiteral("*_S1_C3.bmp")).size() == 1);
    // 20261111 ZJH 各文件的图幅是各自那一路的
    CHECK(firstImageSize(tmp.path(), kImageTreeProd, strSt, QStringLiteral("*_S1.bmp")) == QSize(64, 48));
    CHECK(firstImageSize(tmp.path(), kImageTreeProd, strSt, QStringLiteral("*_S1_C2.bmp")) == QSize(80, 60));
    CHECK(firstImageSize(tmp.path(), kImageTreeProd, strSt, QStringLiteral("*_S1_C3.bmp")) == QSize(96, 72));
    // 20261111 ZJH 库里仍一行，image 是主路路径（不带后缀）
    Reader rd(dbOf(tmp.path()));
    CHECK(rd.scalar(QStringLiteral("SELECT COUNT(*) FROM runs")).toInt() == 1);
    const QString strImg = rd.scalar(QStringLiteral("SELECT image FROM runs WHERE run_seq = 1")).toString();
    INFO(strImg.toStdString());
    CHECK(strImg.endsWith(QStringLiteral("/") + lstMain.first()));
    CHECK_FALSE(strImg.contains(QStringLiteral("_C")));
    CHECK(rd.scalar(QStringLiteral("SELECT image_state FROM runs WHERE run_seq = 1")).toInt() == static_cast<int>(ImageState::Queued));
    // 20261111 ZJH 状态里按文件计数：入队 3、没有被拒
    CHECK(ps.status().nImagesQueued == 3);
    CHECK(ps.status().nImagesRejected == 0);
}

TEST_CASE("PersistService multi-route: sampling decides once per part - all routes of a sampled part are saved together, the counter advances once per part") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    StorageConfig cfg = baseCfg();
    cfg.images.mode = ImageSaveMode::Sample;   // 20261111 ZJH 抽样
    cfg.images.nSampleEvery = 2;               // 20261111 ZJH 每 2 件存 1 件：第 1、3 件
    cfg.images.bSampleKeepNg = false;          // 20261111 ZJH NG 也按抽样
    cfg.nInFlightPerCamera = 8;                // 20261111 ZJH 在途上限放宽：连着交几件时主路不被令牌拦（令牌用例单独测）
    PersistService ps(cfg, true, tmp.path());
    REQUIRE(ps.start());
    ps.beginAssembly(QStringLiteral("方案A"));
    ps.noteStation(QStringLiteral("工位1"), false, {QStringLiteral("Cam1"), QStringLiteral("Cam2"), QStringLiteral("Cam3")});
    for (const char* psz : {"Cam1", "Cam2", "Cam3"}) ps.noteCamera(QString::fromLatin1(psz), false);
    for (quint64 nSeq = 1; nSeq <= 4; ++nSeq) {   // 20261111 ZJH 四件，每件三路
        ps.onRecord(makeMultiRec(QStringLiteral("工位1"), QStringLiteral("Cam1"), nSeq, false, {PeerSpec{QStringLiteral("Cam2")}, PeerSpec{QStringLiteral("Cam3")}}));
    }
    REQUIRE_MESSAGE(waitUntil([&ps] { return ps.status().nImagesWritten == 6; }, 10000), statusText(ps.status()));   // 20261111 ZJH 2 件 × 3 路
    ps.stop();
    const QString strSt = QStringLiteral("工位1");   // 20261111 ZJH 工位名
    CHECK(ngFiles(tmp.path(), kImageTreeProd, strSt, QStringLiteral("*")).size() == 6);
    for (const char* pszSeq : {"1", "3"}) {   // 20261111 ZJH 被抽中的两件三路都在
        const QString strSeq = QString::fromLatin1(pszSeq);   // 20261111 ZJH 轮次号
        CHECK(ngFiles(tmp.path(), kImageTreeProd, strSt, QStringLiteral("*_S") + strSeq + QStringLiteral(".bmp")).size() == 1);
        CHECK(ngFiles(tmp.path(), kImageTreeProd, strSt, QStringLiteral("*_S") + strSeq + QStringLiteral("_C2.bmp")).size() == 1);
        CHECK(ngFiles(tmp.path(), kImageTreeProd, strSt, QStringLiteral("*_S") + strSeq + QStringLiteral("_C3.bmp")).size() == 1);
    }
    for (const char* pszSeq : {"2", "4"}) {   // 20261111 ZJH 没抽中的两件一路都没有
        CHECK(ngFiles(tmp.path(), kImageTreeProd, strSt, QStringLiteral("*_S") + QString::fromLatin1(pszSeq) + QStringLiteral("*")).isEmpty());
    }
}

TEST_CASE("PersistService multi-route: an absent route is not saved and the other routes keep their suffixes; the suffix follows the route's fixed slot") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    StorageConfig cfg = baseCfg();
    cfg.nInFlightPerCamera = 8;   // 20261111 ZJH 在途上限放宽：连着交三件时主路不被令牌拦（令牌用例单独测）
    PersistService ps(cfg, true, tmp.path());
    REQUIRE(ps.start());
    ps.beginAssembly(QStringLiteral("方案A"));
    const QStringList lstRoutes = {QStringLiteral("@route/甲"), QStringLiteral("@route/乙"), QStringLiteral("@route/丙")};   // 20261111 ZJH 三路，流程顺序
    ps.noteStation(QStringLiteral("文件多源"), true, {});
    ps.noteStationRoutes(QStringLiteral("文件多源"), lstRoutes);   // 20261111 ZJH 登记路表：后缀序号按它定
    // 20261111 ZJH 第 1 件：乙缺席——主帧甲 + 同组帧丙
    ps.onRecord(makeMultiRec(QStringLiteral("文件多源"), lstRoutes[0], 1, false, {PeerSpec{lstRoutes[2], 96, 72}}));
    // 20261111 ZJH 第 2 件：三路齐
    ps.onRecord(makeMultiRec(QStringLiteral("文件多源"), lstRoutes[0], 2, false, {PeerSpec{lstRoutes[1], 80, 60}, PeerSpec{lstRoutes[2], 96, 72}}));
    // 20261111 ZJH 第 3 件：甲缺席，主帧顶上乙（displayFrameFor 的做法）+ 同组帧丙——乙仍按自己的固定位置 _C2
    ps.onRecord(makeMultiRec(QStringLiteral("文件多源"), lstRoutes[1], 3, false, {PeerSpec{lstRoutes[2], 96, 72}}));
    REQUIRE_MESSAGE(waitUntil([&ps] { return ps.status().nImagesWritten == 2 + 3 + 2; }, 10000), statusText(ps.status()));
    ps.stop();
    const QString strSt = QStringLiteral("文件多源");   // 20261111 ZJH 工位名
    // 20261111 ZJH 第 1 件：主路 + _C3，没有 _C2
    CHECK(ngFiles(tmp.path(), kImageTreeReplay, strSt, QStringLiteral("*_S1.bmp")).size() == 1);
    CHECK(ngFiles(tmp.path(), kImageTreeReplay, strSt, QStringLiteral("*_S1_C2.bmp")).isEmpty());
    CHECK(firstImageSize(tmp.path(), kImageTreeReplay, strSt, QStringLiteral("*_S1_C3.bmp")) == QSize(96, 72));
    // 20261111 ZJH 第 2 件：三路齐，丙的后缀与上一件一致
    CHECK(firstImageSize(tmp.path(), kImageTreeReplay, strSt, QStringLiteral("*_S2_C2.bmp")) == QSize(80, 60));
    CHECK(firstImageSize(tmp.path(), kImageTreeReplay, strSt, QStringLiteral("*_S2_C3.bmp")) == QSize(96, 72));
    // 20261111 ZJH 第 3 件：甲缺席，乙当主帧、文件名带 _C2（按固定位置，不是下标），丙 _C3；没有无后缀的文件
    CHECK(ngFiles(tmp.path(), kImageTreeReplay, strSt, QStringLiteral("*_S3.bmp")).isEmpty());
    CHECK(ngFiles(tmp.path(), kImageTreeReplay, strSt, QStringLiteral("*_S3_C2.bmp")).size() == 1);
    CHECK(ngFiles(tmp.path(), kImageTreeReplay, strSt, QStringLiteral("*_S3_C3.bmp")).size() == 1);
    // 20261111 ZJH 库里每件一行，第 3 件的 image 记的是它的主帧（乙）那个带 _C2 的文件
    Reader rd(dbOf(tmp.path()));
    CHECK(rd.scalar(QStringLiteral("SELECT COUNT(*) FROM runs")).toInt() == 3);
    CHECK(rd.scalar(QStringLiteral("SELECT image FROM runs WHERE run_seq = 3")).toString().endsWith(QStringLiteral("_S3_C2.bmp")));
}

TEST_CASE("PersistService multi-route: when one route's in-flight token is exhausted only that route is dropped; the main route, other routes and the runs row are unaffected") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    StorageConfig cfg = baseCfg();
    cfg.images.strFormatNg = QStringLiteral("png");   // 20261111 ZJH png 写得慢
    cfg.nInFlightPerCamera = 1;                        // 20261111 ZJH 每键只许 1 张在途
    PersistService ps(cfg, true, tmp.path());
    REQUIRE(ps.start());
    ps.beginAssembly(QStringLiteral("方案A"));
    ps.noteStation(QStringLiteral("工位A"), false, {QStringLiteral("CamA1"), QStringLiteral("CamA2"), QStringLiteral("Cam3")});
    ps.noteStation(QStringLiteral("工位B"), false, {QStringLiteral("CamB1"), QStringLiteral("CamB2"), QStringLiteral("Cam3")});   // 20261111 ZJH 与工位 A 共用第三台相机：令牌键同一个
    for (const char* psz : {"CamA1", "CamA2", "Cam3", "CamB1", "CamB2"}) ps.noteCamera(QString::fromLatin1(psz), false);
    // 20261111 ZJH 工位 A 的这一件：Cam3 那一路是张大图（写得久，占着 Cam3 的唯一一格）
    ps.onRecord(makeMultiRec(QStringLiteral("工位A"), QStringLiteral("CamA1"), 1, false, {PeerSpec{QStringLiteral("CamA2")}, PeerSpec{QStringLiteral("Cam3"), 4000, 3000}}));
    REQUIRE(ps.status().nImagesWritten < 3);   // 20261111 ZJH 前提：大图还在写
    // 20261111 ZJH 工位 B 紧接着来一件：Cam3 那一路取不到令牌；主路与第二路用的是自己的键
    ps.onRecord(makeMultiRec(QStringLiteral("工位B"), QStringLiteral("CamB1"), 2, false, {PeerSpec{QStringLiteral("CamB2")}, PeerSpec{QStringLiteral("Cam3")}}));
    INFO(statusText(ps.status()));
    CHECK(ps.status().nImagesRejected == 1);   // 20261111 ZJH 只丢这一路，计入现有被拒统计
    REQUIRE(waitUntil([&ps] { return ps.status().nImagesWritten == 3 + 2; }, 20000));
    ps.stop();
    CHECK(ngFiles(tmp.path(), kImageTreeProd, QStringLiteral("工位B"), QStringLiteral("*_S2.png")).size() == 1);      // 20261111 ZJH 主路在
    CHECK(ngFiles(tmp.path(), kImageTreeProd, QStringLiteral("工位B"), QStringLiteral("*_S2_C2.png")).size() == 1);   // 20261111 ZJH 第二路在
    CHECK(ngFiles(tmp.path(), kImageTreeProd, QStringLiteral("工位B"), QStringLiteral("*_S2_C3.png")).isEmpty());     // 20261111 ZJH 被丢的那一路没有
    CHECK(ngFiles(tmp.path(), kImageTreeProd, QStringLiteral("工位A"), QStringLiteral("*_C3.png")).size() == 1);      // 20261111 ZJH 工位 A 的大图写成了
    Reader rd(dbOf(tmp.path()));
    CHECK(rd.scalar(QStringLiteral("SELECT image_state FROM runs WHERE run_seq = 2")).toInt() == static_cast<int>(ImageState::Queued));   // 20261111 ZJH 库行不受影响
    CHECK(rd.scalar(QStringLiteral("SELECT COUNT(*) FROM runs")).toInt() == 2);
}

TEST_CASE("PersistService multi-route: both peer kinds are saved - route-tag frames of a file station and camera-name frames of a real-camera station") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    PersistService ps(baseCfg(), true, tmp.path());
    REQUIRE(ps.start());
    ps.beginAssembly(QStringLiteral("方案A"));
    const QStringList lstRoutes = {QStringLiteral("@route/甲"), QStringLiteral("@route/乙")};   // 20261111 ZJH 文件多源工位的两路
    ps.noteStation(QStringLiteral("文件多源"), true, {});
    ps.noteStationRoutes(QStringLiteral("文件多源"), lstRoutes);
    ps.noteStation(QStringLiteral("双相机"), false, {QStringLiteral("CamX"), QStringLiteral("CamY")});   // 20261111 ZJH 真相机双机工位
    ps.noteCamera(QStringLiteral("CamX"), false);
    ps.noteCamera(QStringLiteral("CamY"), false);
    ps.onRecord(makeMultiRec(QStringLiteral("文件多源"), lstRoutes[0], 1, false, {PeerSpec{lstRoutes[1], 80, 60}}));
    ps.onRecord(makeMultiRec(QStringLiteral("双相机"), QStringLiteral("CamX"), 2, false, {PeerSpec{QStringLiteral("CamY"), 80, 60}}));
    REQUIRE_MESSAGE(waitUntil([&ps] { return ps.status().nImagesWritten == 4; }, 10000), statusText(ps.status()));
    ps.stop();
    CHECK(ngFiles(tmp.path(), kImageTreeReplay, QStringLiteral("文件多源"), QStringLiteral("*_S1_C2.bmp")).size() == 1);   // 20261111 ZJH 路标签那一路进回放树
    CHECK(ngFiles(tmp.path(), kImageTreeProd, QStringLiteral("双相机"), QStringLiteral("*_S2_C2.bmp")).size() == 1);      // 20261111 ZJH 相机名那一路进生产树
    CHECK(ngFiles(tmp.path(), kImageTreeReplay, QStringLiteral("文件多源"), QStringLiteral("*_S1.bmp")).size() == 1);     // 20261111 ZJH 两个工位的主路也都在
    CHECK(ngFiles(tmp.path(), kImageTreeProd, QStringLiteral("双相机"), QStringLiteral("*_S2.bmp")).size() == 1);
}

// 20261111 ZJH 评审轻微 3：方案相机表里有空串时，位置表要去空名（与 stationTriggerCameras 同口径），否则后缀跳号：{"", CamA, CamB} 里 CamB 应是 _C2 而不是 _C3
TEST_CASE("PersistService multi-route: an empty camera name in the station's camera table is dropped, so the second camera is still _C2") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    PersistService ps(baseCfg(), true, tmp.path());
    REQUIRE(ps.start());
    ps.beginAssembly(QStringLiteral("方案A"));
    ps.noteStation(QStringLiteral("工位1"), false, {QString(), QStringLiteral("CamA"), QStringLiteral("CamB")});   // 20261111 ZJH 相机表里混进一个空名
    for (const char* psz : {"CamA", "CamB"}) ps.noteCamera(QString::fromLatin1(psz), false);
    ps.onRecord(makeMultiRec(QStringLiteral("工位1"), QStringLiteral("CamA"), 1, false, {PeerSpec{QStringLiteral("CamB"), 80, 60}}));
    REQUIRE_MESSAGE(waitUntil([&ps] { return ps.status().nImagesWritten == 2; }, 10000), statusText(ps.status()));
    ps.stop();
    const QString strSt = QStringLiteral("工位1");
    CHECK(ngFiles(tmp.path(), kImageTreeProd, strSt, QStringLiteral("*_S1_C2.bmp")).size() == 1);   // 20261111 ZJH 第二台是 _C2
    CHECK(ngFiles(tmp.path(), kImageTreeProd, strSt, QStringLiteral("*_S1_C3.bmp")).isEmpty());     // 20261111 ZJH 没有跳号的 _C3
}

// 20261111 ZJH 混合工位（相机来源 + 启用着的读盘图像源）的存图：主帧与相机同组帧照相机工位存进生产树；读盘路同组帧（路标签）照纯读盘工位的做法存进 images_replay 子树，
// 文件名带该路在「相机表 + 读盘路」登记表里的固定位置 _C<n>；受「回放来源也落盘」开关约束（关掉就不存、主帧照存）；runs 一行 origin=camera、image=主相机图路径。判据——
//   ① 两台相机 + 一路读盘：生产树 2 个文件（主路、_C2）、回放树 1 个文件（_C3），图幅各对应各自那一路；runs 一行 origin=camera、image 是生产树的主路路径；
//   ② 关掉「回放来源也落盘」：读盘路不存、相机两路照存，库行照写；
//   ③ 主帧这一拍不存（OK 图在只存 NG 模式下）：读盘路同样不存（同一件同存同不存）；
//   ④ 单相机 + 一路读盘：读盘路的后缀是 _C2（按登记表位置，不是同组帧下标）。
TEST_CASE("PersistService mixed station: camera frames go to the production tree, the disk route peer goes to images_replay with its fixed _C<n>; the runs row stays a camera row with the main camera image") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    PersistService ps(baseCfg(), true, tmp.path());   // 20261111 ZJH 只存 NG，bmp；回放来源也落盘（缺省开）
    REQUIRE(ps.start());
    ps.beginAssembly(QStringLiteral("方案A"));
    const QStringList lstSlots = {QStringLiteral("CamA"), QStringLiteral("CamB"), QStringLiteral("@route/盘源")};   // 20261111 ZJH 相机表 + 读盘路标签
    ps.noteStation(QStringLiteral("混合"), false, {QStringLiteral("CamA"), QStringLiteral("CamB")});   // 20261111 ZJH 相机来源工位
    ps.noteStationRoutes(QStringLiteral("混合"), lstSlots);   // 20261111 ZJH 与装配器同一个登记方式：相机表 + 读盘路标签
    for (const char* psz : {"CamA", "CamB"}) ps.noteCamera(QString::fromLatin1(psz), false);   // 20261111 ZJH 都是真相机
    ps.onRecord(makeMultiRec(QStringLiteral("混合"), QStringLiteral("CamA"), 1, false,
                             {PeerSpec{QStringLiteral("CamB"), 80, 60}, PeerSpec{lstSlots.at(2), 96, 72}}));
    REQUIRE_MESSAGE(waitUntil([&ps] { return ps.status().nImagesWritten == 3; }, 10000), statusText(ps.status()));
    ps.stop();
    const QString strSt = QStringLiteral("混合");   // 20261111 ZJH 工位名
    // 20261111 ZJH 生产树：只有两台相机的图（主路无后缀、_C2）
    CHECK(ngFiles(tmp.path(), kImageTreeProd, strSt, QStringLiteral("*")).size() == 2);
    CHECK(firstImageSize(tmp.path(), kImageTreeProd, strSt, QStringLiteral("*_S1.bmp")) == QSize(64, 48));      // 20261111 ZJH 主相机图
    CHECK(firstImageSize(tmp.path(), kImageTreeProd, strSt, QStringLiteral("*_S1_C2.bmp")) == QSize(80, 60));   // 20261111 ZJH 第二台相机图
    // 20261111 ZJH 回放树：读盘路那一张，后缀按它在登记表里的位置（第 3 个 → _C3）
    CHECK(ngFiles(tmp.path(), kImageTreeReplay, strSt, QStringLiteral("*")).size() == 1);
    CHECK(firstImageSize(tmp.path(), kImageTreeReplay, strSt, QStringLiteral("*_S1_C3.bmp")) == QSize(96, 72));
    // 20261111 ZJH 库里仍一行：来源 camera，image 是生产树主相机图路径（不带 _C、不在回放树）
    Reader rd(dbOf(tmp.path()));
    CHECK(rd.scalar(QStringLiteral("SELECT COUNT(*) FROM runs")).toInt() == 1);
    CHECK(rd.scalar(QStringLiteral("SELECT origin FROM runs WHERE run_seq = 1")).toString() == QStringLiteral("camera"));
    const QString strImg = rd.scalar(QStringLiteral("SELECT image FROM runs WHERE run_seq = 1")).toString();
    INFO(strImg.toStdString());
    CHECK(strImg.startsWith(QLatin1String(kImageTreeProd) + QLatin1Char('/')));
    CHECK_FALSE(strImg.contains(QStringLiteral("_C")));
    CHECK(ps.status().nImagesQueued == 3);   // 20261111 ZJH 入队三张、没有被拒
    CHECK(ps.status().nImagesRejected == 0);
}

TEST_CASE("PersistService mixed station: with replay sources switched off the disk route is not saved but both camera frames and the row are; an OK part that the policy does not save leaves the disk route unsaved too; a single-camera station numbers its disk route _C2") {
    SUBCASE("replay sources off: disk route dropped, camera frames and the runs row kept") {
        QTemporaryDir tmp;
        REQUIRE(tmp.isValid());
        StorageConfig cfg = baseCfg();
        cfg.bIncludeSimulated = false;   // 20261111 ZJH 回放来源也落盘：关
        PersistService ps(cfg, true, tmp.path());
        REQUIRE(ps.start());
        ps.beginAssembly(QStringLiteral("方案A"));
        const QStringList lstSlots = {QStringLiteral("CamA"), QStringLiteral("CamB"), QStringLiteral("@route/盘源")};
        ps.noteStation(QStringLiteral("混合"), false, {QStringLiteral("CamA"), QStringLiteral("CamB")});
        ps.noteStationRoutes(QStringLiteral("混合"), lstSlots);
        for (const char* psz : {"CamA", "CamB"}) ps.noteCamera(QString::fromLatin1(psz), false);
        ps.onRecord(makeMultiRec(QStringLiteral("混合"), QStringLiteral("CamA"), 1, false,
                                 {PeerSpec{QStringLiteral("CamB"), 80, 60}, PeerSpec{lstSlots.at(2), 96, 72}}));
        REQUIRE_MESSAGE(waitUntil([&ps] { return ps.status().nImagesWritten == 2; }, 10000), statusText(ps.status()));
        QThread::msleep(100);   // 20261111 ZJH 再留一会儿：若读盘路被误写，这里它已经落盘了
        ps.stop();
        CHECK(ngFiles(tmp.path(), kImageTreeProd, QStringLiteral("混合"), QStringLiteral("*")).size() == 2);      // 20261111 ZJH 相机两路照存
        CHECK(ngFiles(tmp.path(), kImageTreeReplay, QStringLiteral("混合"), QStringLiteral("*")).isEmpty());     // 20261111 ZJH 读盘路没存
        CHECK(ps.status().nImagesQueued == 2);
        Reader rd(dbOf(tmp.path()));
        CHECK(rd.scalar(QStringLiteral("SELECT COUNT(*) FROM runs")).toInt() == 1);   // 20261111 ZJH 库行照写（主帧是真相机，不是回放来源）
        CHECK(rd.scalar(QStringLiteral("SELECT origin FROM runs WHERE run_seq = 1")).toString() == QStringLiteral("camera"));
    }
    SUBCASE("an OK part under the NG-only policy: nothing of this part is saved, the disk route included") {
        QTemporaryDir tmp;
        REQUIRE(tmp.isValid());
        PersistService ps(baseCfg(), true, tmp.path());   // 20261111 ZJH 只存 NG
        REQUIRE(ps.start());
        ps.beginAssembly(QStringLiteral("方案A"));
        ps.noteStation(QStringLiteral("混合"), false, {QStringLiteral("CamA")});
        ps.noteStationRoutes(QStringLiteral("混合"), {QStringLiteral("CamA"), QStringLiteral("@route/盘源")});
        ps.noteCamera(QStringLiteral("CamA"), false);
        ps.onRecord(makeMultiRec(QStringLiteral("混合"), QStringLiteral("CamA"), 1, true, {PeerSpec{QStringLiteral("@route/盘源"), 96, 72}}));   // 20261111 ZJH OK 件
        QThread::msleep(300);   // 20261111 ZJH 没有「写成」可等：留足时间让误写落盘
        ps.stop();
        CHECK(ps.status().nImagesQueued == 0);
        CHECK(ps.status().nImagesWritten == 0);
        Reader rd(dbOf(tmp.path()));
        CHECK(rd.scalar(QStringLiteral("SELECT COUNT(*) FROM runs")).toInt() == 1);   // 20261111 ZJH 库行照写
    }
    SUBCASE("single camera + one disk route: the disk route is _C2 in the replay tree, the camera frame has no suffix in the production tree") {
        QTemporaryDir tmp;
        REQUIRE(tmp.isValid());
        PersistService ps(baseCfg(), true, tmp.path());
        REQUIRE(ps.start());
        ps.beginAssembly(QStringLiteral("方案A"));
        ps.noteStation(QStringLiteral("混合"), false, {QStringLiteral("CamA")});
        ps.noteStationRoutes(QStringLiteral("混合"), {QStringLiteral("CamA"), QStringLiteral("@route/盘源")});
        ps.noteCamera(QStringLiteral("CamA"), false);
        ps.onRecord(makeMultiRec(QStringLiteral("混合"), QStringLiteral("CamA"), 1, false, {PeerSpec{QStringLiteral("@route/盘源"), 96, 72}}));
        REQUIRE_MESSAGE(waitUntil([&ps] { return ps.status().nImagesWritten == 2; }, 10000), statusText(ps.status()));
        ps.stop();
        CHECK(firstImageSize(tmp.path(), kImageTreeProd, QStringLiteral("混合"), QStringLiteral("*_S1.bmp")) == QSize(64, 48));
        CHECK(ngFiles(tmp.path(), kImageTreeProd, QStringLiteral("混合"), QStringLiteral("*_C*")).isEmpty());
        CHECK(firstImageSize(tmp.path(), kImageTreeReplay, QStringLiteral("混合"), QStringLiteral("*_S1_C2.bmp")) == QSize(96, 72));
    }
}
