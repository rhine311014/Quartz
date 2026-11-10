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
