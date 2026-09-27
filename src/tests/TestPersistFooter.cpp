// 20260927 ZJH ① 结果落库与按条件存图（修订 v2 R25）：底栏「存图」格与报警记账。判据——
//   ① 格子按优先级说最要紧的那件事：关着 / 没起来 / 库打不开 / NG 也停存（红）> OK 停存 / 暂停清理 / 被拒 / 写失败（琥珀）> 正常；
//   ② 正常时一句话里有存图条件与数据盘剩余；悬停明细里有数据根、占用、今天的数、被拒与写失败的原因；
//   ③ 报警：状态类只在「好 → 坏」那一下报；计数类多了才报、同一类 10 分钟内只报一次；文案不带计数（台账才去重得了）；
//   ④ 字节写法。
#include "PersistFooter.h"
#include <doctest/doctest.h>

using namespace quartz::ui;
using quartz::vision::PersistStatus;

namespace {
PersistStatus okStatus() {
    PersistStatus st;
    st.bActive = true;
    st.bEnabled = true;
    st.strDataRoot = QStringLiteral("D:/QuartzData");
    st.strImageMode = QStringLiteral("只存 NG");
    st.bRecords = true;
    st.bDbOpen = true;
    st.nFreeBytes = 612LL * 1024 * 1024 * 1024;
    st.nUsedBytes = 3LL * 1024 * 1024 * 1024;
    st.strToday = QStringLiteral("2026-09-27");
    st.nTodayRows = 1200;
    st.nTodayImages = 37;
    return st;
}
}

TEST_CASE("存图格 ①②: 按优先级说最要紧的那件事") {
    PersistStatus st = okStatus();
    PersistChip c = persistChipOf(st);
    CHECK(c.nTone == 1);
    CHECK(c.strText == QStringLiteral("存图 只存 NG · 余 612 GB"));
    CHECK(c.strTip.contains(QStringLiteral("D:/QuartzData")));
    CHECK(c.strTip.contains(QStringLiteral("1200 行记录、37 张图")));

    st.nImagesRejected = 30;
    st.nImagesGated = 7;
    c = persistChipOf(st);
    CHECK(c.nTone == 2);
    CHECK(c.strText == QStringLiteral("存图被拒 37"));
    CHECK(c.strTip.contains(QStringLiteral("被拒 30 张")));

    st.bOkGateOpen = false;
    st.strGateWhy = QStringLiteral("配额满");
    c = persistChipOf(st);
    CHECK(c.nTone == 2);
    CHECK(c.strText == QStringLiteral("OK 图已停：配额满"));

    st.bNgGateOpen = false;
    c = persistChipOf(st);
    CHECK(c.nTone == 3);
    CHECK(c.strText == QStringLiteral("存图已停：配额满"));

    st.bDbOpen = false;
    c = persistChipOf(st);
    CHECK(c.nTone == 3);
    CHECK(c.strText == QStringLiteral("写库失败"));

    PersistStatus stOff = okStatus();
    stOff.bActive = false;
    stOff.strInactiveWhy = QStringLiteral("数据根目录 D:/QuartzData 已被另一个进程占用");
    c = persistChipOf(stOff);
    CHECK(c.nTone == 3);
    CHECK(c.strText == QStringLiteral("不落盘"));
    CHECK(c.strTip.contains(QStringLiteral("占用")));

    stOff.bEnabled = false;
    c = persistChipOf(stOff);
    CHECK(c.nTone == 1);
    CHECK(c.strText == QStringLiteral("存图 关"));

    PersistStatus stPaused = okStatus();
    stPaused.bRetentionPaused = true;
    stPaused.strRetentionPauseWhy = QStringLiteral("系统日期 2027-01-01 比上次见到的 2026-09-27 晚 96 天");
    c = persistChipOf(stPaused);
    CHECK(c.strText == QStringLiteral("清理已暂停"));
    CHECK(c.strTip.contains(QStringLiteral("2027-01-01")));
}

TEST_CASE("存图格 ③: 报警只在段开始时报，计数类 10 分钟一次，文案不带计数") {
    PersistAlarmState state;
    PersistStatus st = okStatus();
    CHECK(trackPersistAlarms(st, 0, &state).isEmpty());   // 头一秒只记基线
    st.nImagesRejected = 5;
    QVector<PersistAlarm> v = trackPersistAlarms(st, 1000, &state);
    REQUIRE(v.size() == 1);
    CHECK_FALSE(v[0].bError);
    CHECK(v[0].strSource == QStringLiteral("存图"));
    CHECK_FALSE(v[0].strText.contains(QStringLiteral("5")));   // 不带计数
    st.nImagesRejected = 9;
    CHECK(trackPersistAlarms(st, 2000, &state).isEmpty());          // 10 分钟内不再报
    st.nImagesRejected = 12;
    CHECK(trackPersistAlarms(st, 1000 + 600000, &state).size() == 1);   // 过了 10 分钟又多了：再报

    // 20260927 ZJH 闸门：开 → 关那一下报一次，一直关着不再报；OK 先关报 Warn，NG 也关报 Error
    st.bOkGateOpen = false;
    st.strGateWhy = QStringLiteral("配额满");
    v = trackPersistAlarms(st, 700000, &state);
    REQUIRE(v.size() == 1);
    CHECK_FALSE(v[0].bError);
    CHECK(trackPersistAlarms(st, 701000, &state).isEmpty());
    st.bNgGateOpen = false;
    v = trackPersistAlarms(st, 702000, &state);
    REQUIRE(v.size() == 1);
    CHECK(v[0].bError);
    CHECK(v[0].strText.contains(QStringLiteral("NG")));

    // 20260927 ZJH 库打不开：好 → 坏报一次
    st.bDbOpen = false;
    v = trackPersistAlarms(st, 703000, &state);
    REQUIRE(v.size() == 1);
    CHECK(v[0].strSource == QStringLiteral("写库"));
    CHECK(trackPersistAlarms(st, 704000, &state).isEmpty());

    // 20260927 ZJH 开机就没起来：头一秒当场报
    PersistAlarmState state2;
    PersistStatus stDown = okStatus();
    stDown.bActive = false;
    stDown.strInactiveWhy = QStringLiteral("数据根目录不能是盘根");
    v = trackPersistAlarms(stDown, 0, &state2);
    REQUIRE(v.size() == 1);
    CHECK(v[0].bError);
    CHECK(v[0].strText.contains(QStringLiteral("盘根")));
}

TEST_CASE("存图格 ④: 字节写法") {
    CHECK(storageBytesText(-1) == QStringLiteral("—"));
    CHECK(storageBytesText(850LL * 1024 * 1024) == QStringLiteral("850 MB"));
    CHECK(storageBytesText(90112) == QStringLiteral("88 KB"));                                   // 20260927 ZJH 新装的记录库：不许写成「0 MB」
    CHECK(storageBytesText(0) == QStringLiteral("0 KB"));
    CHECK(storageBytesText(5LL * 1024 * 1024 + 300LL * 1024) == QStringLiteral("5.3 MB"));      // 10 MB 以下带一位小数
    CHECK(storageBytesText(3LL * 1024 * 1024 * 1024 + 400LL * 1024 * 1024) == QStringLiteral("3.4 GB"));
    CHECK(storageBytesText(612LL * 1024 * 1024 * 1024) == QStringLiteral("612 GB"));
    CHECK(storageBytesText(1229LL * 1024 * 1024 * 1024) == QStringLiteral("1.2 TB"));
}
