// 20260913 ZJH M4-P1 Task3：收发流水。三条判据各照住一个设计选择——
// ① 环满丢最旧而不是丢最新（现场排障看的永远是「最近发生了什么」，丢最新等于永远看不到刚出的错）；
// ② 计数器统计的是全部记录、不受环容量影响（「今天错了多少次」与「流水里还留着哪几条」是两件事）；
// ③ clear() 只清流水不清计数器（界面上的「清空流水」按钮不该顺手把统计也抹了）
#include <doctest/doctest.h>
#include "CommMonitor.h"

using namespace quartz::comm;

namespace {

CommExchangeLog mk(int nSeq, bool bOk) {
    CommExchangeLog e;
    e.strChannel = QStringLiteral("plc1");
    e.bTx        = (nSeq % 2 == 0);
    e.data       = QByteArray::number(nSeq);
    e.nElapsedUs = nSeq;
    e.bOk        = bOk;
    if (!bOk) e.strErr = QStringLiteral("boom");
    return e;
}

}   // namespace

TEST_CASE("收发流水：环满丢最旧，快照按时间正序") {
    CommMonitor mon(4);
    for (int i = 0; i < 6; ++i) mon.record(mk(i, true));

    const QVector<CommExchangeLog> snap = mon.snapshot();
    REQUIRE(snap.size() == 4);
    // 20260913 ZJH 留下的必须是最近四条 2,3,4,5。若实现写成「满了就不再收」，这里会是 0,1,2,3
    CHECK(snap[0].data == QByteArrayLiteral("2"));
    CHECK(snap[1].data == QByteArrayLiteral("3"));
    CHECK(snap[2].data == QByteArrayLiteral("4"));
    CHECK(snap[3].data == QByteArrayLiteral("5"));

    // 20260913 ZJH 计数器统计全部六条，不受容量 4 影响
    CHECK(mon.totalCount() == 6);
    CHECK(mon.errorCount() == 0);
    CHECK(mon.capacity() == 4);
}

TEST_CASE("收发流水：环没满时也按正序，且不返回空槽") {
    CommMonitor mon(8);
    mon.record(mk(0, true));
    mon.record(mk(1, true));
    const QVector<CommExchangeLog> snap = mon.snapshot();
    // 20260913 ZJH 只放了两条就必须只返回两条。预分配到容量的实现最容易在这里漏出 6 个空槽
    REQUIRE(snap.size() == 2);
    CHECK(snap[0].data == QByteArrayLiteral("0"));
    CHECK(snap[1].data == QByteArrayLiteral("1"));
}

TEST_CASE("收发流水：错误单独计数，时间戳自动补且单调不减") {
    CommMonitor mon(8);
    mon.record(mk(0, true));
    mon.record(mk(1, false));
    mon.record(mk(2, false));
    CHECK(mon.totalCount() == 3);
    CHECK(mon.errorCount() == 2);

    const QVector<CommExchangeLog> snap = mon.snapshot();
    REQUIRE(snap.size() == 3);
    for (const CommExchangeLog& e : snap) {
        CHECK(e.nTsUs > 0);          // 20260913 ZJH mk() 不填时间戳，record() 必须补上
    }
    for (int i = 1; i < snap.size(); ++i) {
        CHECK(snap[i].nTsUs >= snap[i - 1].nTsUs);
    }
    // 20260913 ZJH 错误条目的原因要原样留着，界面直接显示它
    CHECK(snap[1].strErr == QStringLiteral("boom"));
    CHECK(snap[0].strErr.isEmpty());
}

TEST_CASE("收发流水：调用方给了时间戳就不覆盖") {
    CommMonitor mon(4);
    CommExchangeLog e = mk(0, true);
    e.nTsUs = 123456;
    mon.record(e);
    REQUIRE(mon.snapshot().size() == 1);
    CHECK(mon.snapshot()[0].nTsUs == 123456);
}

TEST_CASE("收发流水：clear 只清流水，不清计数器") {
    CommMonitor mon(4);
    mon.record(mk(0, true));
    mon.record(mk(1, false));
    mon.clear();
    CHECK(mon.snapshot().isEmpty());
    // 20260913 ZJH 累计量留着：界面的「清空流水」是清显示，不是把今天的统计抹掉
    CHECK(mon.totalCount() == 2);
    CHECK(mon.errorCount() == 1);

    // 20260913 ZJH 清完还能继续用，环指针没被清坏
    mon.record(mk(9, true));
    REQUIRE(mon.snapshot().size() == 1);
    CHECK(mon.snapshot()[0].data == QByteArrayLiteral("9"));
    CHECK(mon.totalCount() == 3);
}

TEST_CASE("收发流水：容量传非正值不崩") {
    CommMonitor mon(0);
    CHECK(mon.capacity() == 1);
    mon.record(mk(0, true));
    mon.record(mk(1, true));
    REQUIRE(mon.snapshot().size() == 1);
    CHECK(mon.snapshot()[0].data == QByteArrayLiteral("1"));   // 容量 1，只留最新那条
    CHECK(mon.totalCount() == 2);
}
