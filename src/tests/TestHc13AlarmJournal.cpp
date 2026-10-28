// 20261021 ZJH HC13-P5（设计 docs/superpowers/specs/2026-10-21-quartz-hc13-audit-hardening-design.md R5-5）：报警台账落盘、开机恢复未确认的、确认记审计。
// QCoreApplication 下可跑（台账与写线程都只依赖 QtCore）
#include <doctest/doctest.h>

#include "AlarmCenter.h"
#include "AlarmJournal.h"
#include "Audit.h"
#include "Logger.h"

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QTemporaryDir>
#include <QUuid>

using quartz::ui::AlarmCenter;
using quartz::ui::AlarmJournal;
using quartz::ui::AlarmLevel;
using quartz::ui::AlarmRecord;

namespace {

// 20261021 ZJH 读一个文件的全部行（去掉空行）
QStringList fileLines(const QString& strPath) {
    QStringList lst;
    QFile f(strPath);
    if (!f.open(QIODevice::ReadOnly)) return lst;
    while (!f.atEnd()) {
        const QString s = QString::fromUtf8(f.readLine()).trimmed();
        if (!s.isEmpty()) lst << s;
    }
    return lst;
}

// 20261021 ZJH 把日志接到内存里收审计行（同 TestTemplateAccess 的写法）
struct JournalAuditCapture {
    struct MemorySink : quartz::foundation::ILogSink {
        void write(const quartz::foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
        QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }
        mutable QMutex mutex;
        QStringList lines;
    };
    JournalAuditCapture() : strDir(QDir::tempPath() + QStringLiteral("/quartz_hc13_alarm_log_") + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);
        quartz::foundation::Logger::instance().resetForTests();
        pMem = std::make_shared<MemorySink>();
        quartz::foundation::Logger::instance().addSink(pMem);
        quartz::foundation::LoggerConfig c;
        c.strDir = strDir;   // 20261021 ZJH 写临时目录（不碰真 audit.log）
        REQUIRE(quartz::foundation::Logger::instance().start(c));
    }
    ~JournalAuditCapture() {
        quartz::foundation::Logger::instance().resetForTests();
        QDir(strDir).removeRecursively();
    }
    QStringList auditLines(const QString& strKey) {
        REQUIRE(quartz::foundation::Logger::instance().flush());
        QStringList lst;
        for (const QString& s : pMem->snapshot()) {
            if (s.contains(QStringLiteral("audit")) && s.contains(strKey)) lst << s;
        }
        return lst;
    }
    QString strDir;
    std::shared_ptr<MemorySink> pMem;
};

}   // namespace

TEST_CASE("HC13-alarm-journal-roundtrip: raises and acks go to a per-day file; only unacked ones come back") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const qint64 nNow = QDateTime::currentMSecsSinceEpoch();   // 20261021 ZJH 固定一个「现在」
    AlarmCenter center;                                         // 20261021 ZJH 台账
    AlarmJournal journal(dir.path());                           // 20261021 ZJH 落盘
    journal.setClockForTest([nNow] { return nNow; });
    REQUIRE(journal.start(nullptr));
    center.setJournal([&journal](const QString& strEv, const AlarmRecord& rec) { journal.record(strEv, rec); });
    const quint64 nA = center.raise(AlarmLevel::Error, QStringLiteral("相机 Cam1"), QStringLiteral("链路断开"));
    center.raise(AlarmLevel::Warn, QStringLiteral("工位 工位1"), QStringLiteral("最近 50 件良率 80%"));
    REQUIRE(center.ack(nA));                                    // 20261021 ZJH 确认第一条
    journal.stop();                                             // 20261021 ZJH 排空写完
    const QStringList lstLines = fileLines(AlarmJournal::fileFor(dir.path(), nNow));
    CHECK(lstLines.size() == 3);                                // 20261021 ZJH 两条新增 + 一条确认
    const QVector<AlarmRecord> vec = AlarmJournal::loadUnacked(dir.path(), 2, nNow);
    REQUIRE(vec.size() == 1);                                   // 20261021 ZJH 只有没确认的那条回来
    CHECK(vec[0].strSource == QStringLiteral("工位 工位1"));
    CHECK(vec[0].level == AlarmLevel::Warn);
    CHECK_FALSE(vec[0].strUid.isEmpty());
    CHECK_FALSE(vec[0].bAcked);
}

TEST_CASE("HC13-alarm-journal-repeat-throttle: a flapping alarm writes a repeat line at most every 10 s") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    qint64 nNow = QDateTime::currentMSecsSinceEpoch();          // 20261021 ZJH 可推进的时钟
    AlarmJournal journal(dir.path());
    journal.setClockForTest([&nNow] { return nNow; });
    REQUIRE(journal.start(nullptr));
    AlarmRecord rec;                                            // 20261021 ZJH 一条
    rec.strUid = QStringLiteral("s-1");
    rec.strSource = QStringLiteral("相机 Cam1");
    rec.strText = QStringLiteral("链路断开");
    journal.record(QStringLiteral("raise"), rec);
    rec.nRepeat = 2;
    journal.record(QStringLiteral("repeat"), rec);              // 20261021 ZJH 第一条计次：记
    nNow += 5000;
    rec.nRepeat = 3;
    journal.record(QStringLiteral("repeat"), rec);              // 20261021 ZJH 5 s 后：不记
    nNow += 6000;
    rec.nRepeat = 4;
    journal.record(QStringLiteral("repeat"), rec);              // 20261021 ZJH 11 s 后：记
    journal.stop();
    const QStringList lst = fileLines(AlarmJournal::fileFor(dir.path(), nNow));
    CHECK(lst.size() == 3);
    const QVector<AlarmRecord> vec = AlarmJournal::loadUnacked(dir.path(), 2, nNow);
    REQUIRE(vec.size() == 1);
    CHECK(vec[0].nRepeat == 4);                                 // 20261021 ZJH 回放到最后一次记下的计次
}

TEST_CASE("HC13-alarm-journal-retention: files older than the retention window are removed at start; torn lines are skipped") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const qint64 nNow = QDateTime::currentMSecsSinceEpoch();
    const QString strOld = dir.path() + QStringLiteral("/alarms-") + QDate::currentDate().addDays(-100).toString(QStringLiteral("yyyy-MM-dd")) + QStringLiteral(".jsonl");
    { QFile f(strOld); REQUIRE(f.open(QIODevice::WriteOnly)); f.write("{}\n"); }
    const QString strToday = AlarmJournal::fileFor(dir.path(), nNow);   // 20261021 ZJH 今天的文件：一条好行 + 半行
    {
        AlarmRecord rec;
        rec.strUid = QStringLiteral("s-9");
        rec.nTsMs = nNow;
        rec.strSource = QStringLiteral("工位 工位2");
        rec.strText = QStringLiteral("连续 NG 3 件");
        QFile f(strToday);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(AlarmJournal::eventLine(nNow, QStringLiteral("raise"), rec, QString()) + '\n');
        f.write("{\"ts\":1,\"ev\":\"ack\",\"uid\":\"s-9\"");   // 20261021 ZJH 断电留下的半行（没有收尾）
    }
    AlarmJournal journal(dir.path(), 90);
    journal.setClockForTest([nNow] { return nNow; });
    REQUIRE(journal.start(nullptr));
    journal.stop();
    CHECK_FALSE(QFile::exists(strOld));                         // 20261021 ZJH 100 天前的删了
    CHECK(QFile::exists(strToday));                             // 20261021 ZJH 今天的留着
    const QVector<AlarmRecord> vec = AlarmJournal::loadUnacked(dir.path(), 2, nNow);
    REQUIRE(vec.size() == 1);                                   // 20261021 ZJH 半行的确认没算数：这条仍未确认
    CHECK(vec[0].strText == QStringLiteral("连续 NG 3 件"));
}

TEST_CASE("HC13-alarm-restore-unacked: restored alarms keep their identity, de-duplicate new raises and ack under the old uid") {
    AlarmRecord old;                                            // 20261021 ZJH 上一次运行留下的未确认报警
    old.strUid = QStringLiteral("old-7");
    old.nTsMs = QDateTime::currentMSecsSinceEpoch() - 60'000;
    old.level = AlarmLevel::Error;
    old.strSource = QStringLiteral("相机 Cam1");
    old.strText = QStringLiteral("链路断开");
    old.nRepeat = 5;
    AlarmCenter center;
    QStringList lstEvents;                                      // 20261021 ZJH 交给日志出口的事件
    center.setJournal([&lstEvents](const QString& strEv, const AlarmRecord& rec) { lstEvents << strEv + QLatin1Char(':') + rec.strUid; });
    CHECK(center.restore({old}) == 1);
    CHECK(lstEvents.isEmpty());                                 // 20261021 ZJH 恢复的不再写一遍
    REQUIRE(center.records().size() == 1);
    CHECK(center.activeCount() == 1);
    center.raise(AlarmLevel::Error, QStringLiteral("相机 Cam1"), QStringLiteral("链路断开"));   // 20261021 ZJH 又断了：同源同文去重
    REQUIRE(center.records().size() == 1);
    CHECK(center.records().first().nRepeat == 6);
    CHECK(lstEvents.contains(QStringLiteral("repeat:old-7")));  // 20261021 ZJH 计次按原身份号记
    CHECK(center.ack(center.records().first().nId));
    CHECK(lstEvents.contains(QStringLiteral("ack:old-7")));     // 20261021 ZJH 确认按原身份号记（下次开机不再恢复它）
}

TEST_CASE("HC13-alarm-ack-audited: acknowledging an alarm leaves an audit line with who, which source and what") {
    JournalAuditCapture cap;                                    // 20261021 ZJH 收审计
    quartz::foundation::Audit::setUser(QStringLiteral("engineer"));
    AlarmCenter center;
    const quint64 nId = center.raise(AlarmLevel::Error, QStringLiteral("工位 工位1"), QStringLiteral("漏检：帧在队列里被丢弃"));
    center.raise(AlarmLevel::Warn, QStringLiteral("SPC 工位1/找圆/直径"), QStringLiteral("触发规则 1"));
    REQUIRE(center.ack(nId));
    CHECK(center.ackAll() == 1);                                // 20261021 ZJH 剩下那条
    const QStringList lst = cap.auditLines(QStringLiteral("确认报警"));
    quartz::foundation::Audit::setUser(QString());
    REQUIRE(lst.size() == 2);                                   // 20261021 ZJH 两条确认各一行
    CHECK(lst[0].contains(QStringLiteral("engineer")));
    CHECK(lst[0].contains(QStringLiteral("工位 工位1")));
    CHECK(lst[1].contains(QStringLiteral("SPC 工位1/找圆/直径")));
}
