// 20260915 ZJH M3-T5：报警中心——入账/确认/未确认数/最新在前、同源同文未确认去重、环形上限、连续 NG 与良率两条规则、
// 相机断开与看门狗静默入账。规则要钉住的是"报一次"：跌破报一次、回升后再跌破才再报，不能每件都报
#include <doctest/doctest.h>
#include "AlarmCenter.h"
#include <QSignalSpy>
using namespace quartz::ui;

namespace {
RecordView rec(const QString& strStation, bool bOk) { RecordView v; v.strStation = strStation; v.bOk = bOk; return v; }
}

TEST_CASE("AlarmCenter: 入账、确认、未确认数、最新在前") {
    AlarmCenter c(500);
    QSignalSpy spyRaised(&c, &AlarmCenter::raised);
    const quint64 a = c.raise(AlarmLevel::Error, QStringLiteral("相机 Sim1"), QStringLiteral("断开"));
    const quint64 b = c.raise(AlarmLevel::Warn, QStringLiteral("工位 1"), QStringLiteral("良率低"));
    CHECK(a == 1); CHECK(b == 2);
    CHECK(spyRaised.count() == 2);
    CHECK(c.activeCount() == 2);
    REQUIRE(c.records().size() == 2);
    CHECK(c.records()[0].nId == b);   // 最新在前
    CHECK(c.ack(a));
    CHECK_FALSE(c.ack(a));            // 已确认
    CHECK_FALSE(c.ack(999));          // 不存在
    CHECK(c.activeCount() == 1);
    REQUIRE(c.find(a));
    CHECK(c.find(a)->bAcked);
    CHECK(c.ackAll() == 1);
    CHECK(c.activeCount() == 0);
    c.clear();
    CHECK(c.records().isEmpty());
}

TEST_CASE("AlarmCenter: 同源同文未确认不重复；确认之后再来才新增；环形上限最旧先丢") {
    AlarmCenter c(3);
    const quint64 a = c.raise(AlarmLevel::Error, QStringLiteral("相机 Sim1"), QStringLiteral("断开"));
    CHECK(c.raise(AlarmLevel::Error, QStringLiteral("相机 Sim1"), QStringLiteral("断开")) == a);   // 去重命中返回既有 id
    CHECK(c.records().size() == 1);
    c.ack(a);
    const quint64 b = c.raise(AlarmLevel::Error, QStringLiteral("相机 Sim1"), QStringLiteral("断开"));
    CHECK(b != a);
    CHECK(c.records().size() == 2);
    c.raise(AlarmLevel::Warn, QStringLiteral("x"), QStringLiteral("1"));
    c.raise(AlarmLevel::Warn, QStringLiteral("x"), QStringLiteral("2"));
    CHECK(c.records().size() == 3);   // 上限 3：最旧的 a 被丢
    CHECK(c.find(a) == nullptr);
}

TEST_CASE("AlarmCenter: 连续 NG 达到 N 报一次，OK 归零；良率跌破报一次、回升后再跌破才再报") {
    AlarmCenter c;
    AlarmRules rules; rules.nNgStreak = 3; rules.nYieldWindow = 4; rules.dYieldMin = 0.75;
    c.setRules(rules);
    c.onRecord(rec("A", false)); c.onRecord(rec("A", false));
    CHECK(c.records().isEmpty());
    c.onRecord(rec("A", false));   // 第 3 件 NG
    REQUIRE(c.records().size() >= 1);
    CHECK(c.records().first().strText == "连续 NG 3 件");
    // 窗 4 件全 NG：良率 0% < 75% → 良率报警一条（与连续 NG 那条是两条不同的文）
    c.onRecord(rec("A", false));
    CHECK(c.records().size() == 2);
    CHECK(c.records().first().strText.contains("良率"));
    // 再来 NG：连续 NG 已报过且未确认（同文去重），良率已处于低态不再报
    c.onRecord(rec("A", false));
    CHECK(c.records().size() == 2);
    // OK 归零连续计数；良率回升到 ≥75% 需要 3/4 OK
    c.onRecord(rec("A", true)); c.onRecord(rec("A", true)); c.onRecord(rec("A", true));
    CHECK(c.records().size() == 2);
    // 再跌破：窗里 OK,OK,OK,NG = 75% 不低于；OK,OK,NG,NG = 50% 低于 → 再报一次
    c.onRecord(rec("A", false));
    CHECK(c.records().size() == 2);
    c.onRecord(rec("A", false));
    CHECK(c.records().size() == 3);
    // 不同工位各自计数
    c.onRecord(rec("B", false)); c.onRecord(rec("B", false)); c.onRecord(rec("B", false));
    CHECK(c.records().first().strSource == "工位 B");
    // 被停止的那一轮不算
    RecordView aborted = rec("B", false); aborted.bAborted = true;
    const qsizetype nBefore = c.records().size();   // 20260929 ZJH 送入被停止那一轮之前的条数
    c.onRecord(aborted);
    CHECK(c.records().size() == nBefore);
}

TEST_CASE("AlarmCenter: 相机断开入账、重连不入账；看门狗静默入账、恢复不入账；SPC 违规入账") {
    AlarmCenter c;
    c.onCameraLink(QStringLiteral("Sim1"), false, 2, 0, QStringLiteral("超时"));
    REQUIRE(c.records().size() == 1);
    CHECK(c.records()[0].strSource == "相机 Sim1");
    CHECK(c.records()[0].strText.contains("超时"));
    CHECK(c.records()[0].level == AlarmLevel::Error);
    c.onCameraLink(QStringLiteral("Sim1"), true, 3, 1, QString());
    CHECK(c.records().size() == 1);
    c.onWatchdog(QStringLiteral("grab"), 0, 0);
    CHECK(c.records().size() == 1);
    c.onWatchdog(QStringLiteral("grab"), 1, 3200);
    CHECK(c.records().size() == 2);
    CHECK(c.records()[0].strText.contains("3200"));
    c.onSpcViolation(QStringLiteral("工位1"), QStringLiteral("找圆"), QStringLiteral("直径"), 2, 77);
    CHECK(c.records().size() == 3);
    CHECK(c.records()[0].strSource == "SPC 工位1/找圆/直径");
    CHECK(c.records()[0].level == AlarmLevel::Warn);
    CHECK(c.records()[0].nPartNo == 77);
    CHECK(c.records()[0].nRepeat == 1);
    // 20260915 ZJH 真机 12 工位复现的报警洪水：同一项同一规则每件都来，不许每件一条——计次并记最近件号；换一条规则才是新条目
    int nChanged = 0;
    QObject::connect(&c, &AlarmCenter::changed, [&] { ++nChanged; });
    c.onSpcViolation(QStringLiteral("工位1"), QStringLiteral("找圆"), QStringLiteral("直径"), 2, 78);
    c.onSpcViolation(QStringLiteral("工位1"), QStringLiteral("找圆"), QStringLiteral("直径"), 2, 79);
    CHECK(c.records().size() == 3);
    CHECK(c.records()[0].nRepeat == 3);
    CHECK(c.records()[0].nPartNo == 79);
    CHECK(nChanged == 2);   // 计次也算变化（面板要显示 ×3），但不发 raised
    c.onSpcViolation(QStringLiteral("工位1"), QStringLiteral("找圆"), QStringLiteral("直径"), 5, 80);
    CHECK(c.records().size() == 4);
    CHECK(c.records()[0].strText == "触发规则 5");
    // 20260928 ZJH ⑤b P7（R13）：分穴的序列来源带穴位号，同一规则各穴各记一条（不与不分穴的那条合并）
    c.onSpcViolation(QStringLiteral("工位1"), QStringLiteral("找圆"), QStringLiteral("直径"), 5, 81, 2);
    CHECK(c.records().size() == 5);
    CHECK(c.records()[0].strSource == "SPC 工位1/找圆/直径/3 号穴");
    CHECK(c.records()[0].strText == "触发规则 5");
}
