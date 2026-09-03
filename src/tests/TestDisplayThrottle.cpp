// 20260903 ZJH 节流器：每工位只留最新一条，计数累加，周期到才刷一次；被替换的记录的帧随之释放
#include <doctest/doctest.h>
#include "DisplayThrottle.h"
#include <QCoreApplication>
#include <QElapsedTimer>
using namespace quartz::ui;
using namespace quartz::vision;
namespace {
RecordView makeView(quint64 nSeq, bool bOk, bool bHasFrame = true) {
    RecordView v;
    v.strStation = "工位T"; v.nRunSeq = nSeq; v.bOk = bOk; v.bEngineOk = bHasFrame; v.bHasFrame = bHasFrame; v.nTotalUs = 1000 * static_cast<qint64>(nSeq);
    if (bHasFrame) { auto p = std::make_shared<quartz::abi::Frame>(); p->hoImage.GenImageConst("byte", 8, 8); v.pFrame = p; }
    return v;
}
}
TEST_CASE("DisplayThrottle: 周期内多条只刷一次且计数齐全，旧记录的帧被释放，flushNow 立即刷") {
    DisplayThrottle th(100);
    int nFlushes = 0;
    QString strLastStation;
    RecordView lastView;
    StationCounters lastCounters;
    QObject::connect(&th, &DisplayThrottle::flushed, &th, [&](const QString& s, const RecordView& v, const StationCounters& c) { ++nFlushes; strLastStation = s; lastView = v; lastCounters = c; });
    RecordView v1 = makeView(1, true);
    const quartz::abi::FramePtr pFirst = v1.pFrame;
    th.onRecord(v1);
    v1.pFrame.reset();                         // 20260903 ZJH 放掉测试自己那份：下面只看 pFirst 与节流器两处引用
    th.onRecord(makeView(2, false));
    th.onRecord(makeView(3, true));
    th.onRecord(makeView(4, false, false));   // 超时记录：无帧
    th.onRecord(makeView(5, true));
    CHECK(pFirst.use_count() == 1);            // 20260903 ZJH 第 1 条已被替换，节流器不再持它的帧
    CHECK(nFlushes == 0);                      // 周期没到不刷
    QElapsedTimer timer; timer.start();
    while (nFlushes < 1 && timer.elapsed() < 1000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    CHECK(nFlushes == 1);
    CHECK(strLastStation == "工位T");
    CHECK(lastView.nRunSeq == 5);
    CHECK(lastCounters.nRuns == 5);
    CHECK(lastCounters.nPass == 3);
    CHECK(lastCounters.nNotOk == 1);
    CHECK(lastCounters.nTimeouts == 1);
    CHECK(lastCounters.nLastUs == 5000);
    th.onRecord(makeView(6, true));
    th.flushNow();
    CHECK(nFlushes == 2);
    CHECK(lastCounters.nRuns == 6);
    th.flushNow();                             // 没有新记录：不刷
    CHECK(nFlushes == 2);
}
