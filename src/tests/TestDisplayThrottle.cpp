// 20260903 ZJH 节流器：每工位只留最新一条，计数累加，周期到才刷一次；被替换的记录的帧随之释放
#include <doctest/doctest.h>
#include "DisplayThrottle.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QStringList>   // 20260907 ZJH 终审 F1 用例用它按到达顺序记下收到 flushed 的工位名
using namespace quartz::ui;
using namespace quartz::vision;
namespace {
RecordView makeView(quint64 nSeq, bool bOk, bool bHasFrame = true) {
    RecordView v;
    v.strStation = "工位T"; v.nRunSeq = nSeq; v.bOk = bOk; v.bEngineOk = bHasFrame; v.bHasFrame = bHasFrame; v.nTotalUs = 1000 * static_cast<qint64>(nSeq);
    if (bHasFrame) { auto p = std::make_shared<quartz::abi::Frame>(); p->hoImage.GenImageConst("byte", 8, 8); v.pFrame = p; }
    return v;
}
// 20260907 ZJH 终审 F1 用例专用：makeView 的工位名写死"工位T"，这条用例要两个工位互不干扰，所以另开一个能指定工位名的构造
RecordView makeViewAt(const QString& strStation, quint64 nSeq, bool bOk) {
    RecordView v = makeView(nSeq, bOk);
    v.strStation = strStation;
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

// 20260907 ZJH 终审 F1（鬼影行）：拓扑替换时 main.cpp 会调 dropStation 丢掉这个工位排队待刷的旧记录——
// 它按旧拓扑产生，节点名可能已经不存在，刷出去会让 RailBar 为已删节点新建灰行。这条用例钉两件事：
// ① 被丢的工位不再收到 flushed，同一次 flush 里另一个工位不受影响（只丢一个 slot，不是清全表）；
// ② counters 不清零——产量/OK/NG 是跨拓扑的累计量，清零等于告诉操作员这条线刚开工（T6 已定的取舍）
TEST_CASE("DisplayThrottle: dropStation 只丢该工位的待刷记录，不清计数、不影响别的工位") {
    DisplayThrottle th(100);
    int nFlushes = 0;
    QStringList lstFlushed;                    // 收到 flushed 的工位名，按到达顺序
    StationCounters lastCounters;
    QObject::connect(&th, &DisplayThrottle::flushed, &th, [&](const QString& s, const RecordView&, const StationCounters& c) {
        ++nFlushes; lstFlushed << s; lastCounters = c;
    });
    th.onRecord(makeViewAt("A", 1, true));     // A、B 各投一条，两个工位此刻都是脏的
    th.onRecord(makeViewAt("B", 1, false));
    th.dropStation("A");                       // 模拟 A 的流程被编辑器整段替换
    th.flushNow();
    CHECK(nFlushes == 1);                      // 只刷出一条
    CHECK(lstFlushed.size() == 1);
    CHECK(lstFlushed.at(0) == "B");            // 且是 B——A 的那条已经作废
    th.onRecord(makeViewAt("A", 2, true));     // A 按新拓扑重新出数据
    th.flushNow();
    CHECK(nFlushes == 2);
    CHECK(lstFlushed.at(1) == "A");
    CHECK(lastCounters.nRuns == 2);            // 关键断言：dropStation 没有把 A 的累计产量清成 1
    CHECK(lastCounters.nPass == 2);            // OK 计数同理跨拓扑延续
}
