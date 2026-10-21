// 20261021 ZJH HC13-P5：报警台账落盘（见 AlarmJournal.h 头注）
#include "AlarmJournal.h"

#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <algorithm>

namespace quartz::ui {

namespace {

constexpr qint64 kRepeatEveryMs = 10'000;   // 20261021 ZJH 同一条计次最多每 10 s 记一次
constexpr qsizetype kMaxThrottleEntries = 4096;   // 20261021 ZJH 计次节流表的上限（超了整表清）

// 20261021 ZJH 文件名里的日期 → 日期（不是本类的文件返回无效日期）
QDate dateOfFile(const QString& strName) {
    if (!strName.startsWith(QStringLiteral("alarms-")) || !strName.endsWith(QStringLiteral(".jsonl"))) return QDate();
    return QDate::fromString(strName.mid(7, 10), QStringLiteral("yyyy-MM-dd"));
}

QString levelKey(AlarmLevel level) { return level == AlarmLevel::Error ? QStringLiteral("error") : QStringLiteral("warn"); }   // 20261021 ZJH 级别 → 键

}   // namespace

AlarmJournal::AlarmJournal(const QString& strDir, int nRetainDays)
    : m_strDir(strDir), m_nRetainDays(nRetainDays < 1 ? 1 : nRetainDays), m_fnNowMs([] { return QDateTime::currentMSecsSinceEpoch(); }) {}

AlarmJournal::~AlarmJournal() { stop(); }

QString AlarmJournal::fileFor(const QString& strDir, qint64 nEventMs) {
    const QDate dateEvent = QDateTime::fromMSecsSinceEpoch(nEventMs).date();   // 20261021 ZJH 本地日期
    return strDir + QStringLiteral("/alarms-") + dateEvent.toString(QStringLiteral("yyyy-MM-dd")) + QStringLiteral(".jsonl");
}

QByteArray AlarmJournal::eventLine(qint64 nEventMs, const QString& strEvent, const AlarmRecord& rec, const QString& strUser) {
    QJsonObject o;                                          // 20261021 ZJH 一行事件
    o.insert(QStringLiteral("ts"), nEventMs);               // 20261021 ZJH 事件时刻
    o.insert(QStringLiteral("ev"), strEvent);               // 20261021 ZJH raise / repeat / ack
    o.insert(QStringLiteral("uid"), rec.strUid);            // 20261021 ZJH 跨重启认同一条
    o.insert(QStringLiteral("at"), rec.nTsMs);              // 20261021 ZJH 报警发生时刻
    o.insert(QStringLiteral("level"), levelKey(rec.level));
    o.insert(QStringLiteral("source"), rec.strSource);
    o.insert(QStringLiteral("text"), rec.strText);
    o.insert(QStringLiteral("repeat"), rec.nRepeat);
    o.insert(QStringLiteral("part"), static_cast<qint64>(rec.nPartNo));
    if (!strUser.isEmpty()) o.insert(QStringLiteral("user"), strUser);   // 20261021 ZJH 确认人
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

void AlarmJournal::pruneOld(const QDate& dateToday) {
    // 20261021 ZJH 删过期文件（按文件名里的日期，不按修改时间：拷过来的旧文件修改时间是今天）
    const QDir dir(m_strDir);
    for (const QString& strName : dir.entryList({QStringLiteral("alarms-*.jsonl")}, QDir::Files)) {
        const QDate dateFile = dateOfFile(strName);   // 20261021 ZJH 文件名里的日期
        if (dateFile.isValid() && dateFile.daysTo(dateToday) > m_nRetainDays) QFile::remove(dir.filePath(strName));   // 20261021 ZJH 超过保留天数
    }
    m_dateLastPrune = dateToday;   // 20261021 ZJH 今天删过了（record 跨天时再删一次：7×24 不重启也清得掉）
}

bool AlarmJournal::start(QString* pErr) {
    if (m_pSink) return true;   // 20261021 ZJH 已经起了
    if (!QDir().mkpath(m_strDir)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::AlarmJournal", "报警台账目录建不了：%1").arg(m_strDir);
        return false;
    }
    pruneOld(QDateTime::fromMSecsSinceEpoch(m_fnNowMs()).date());   // 20261021 ZJH 起来先删一遍过期的
    foundation::AsyncSink<Line>::Config cfg;   // 20261021 ZJH 写线程配置
    cfg.nCapacity = 1024;                       // 20261021 ZJH 报警量小：够吸收一阵磁盘抖动
    cfg.nDrainMs = 3000;                        // 20261021 ZJH 停机最多排 3 s
    cfg.strName = QStringLiteral("alarm-journal");
    m_pSink = std::make_unique<foundation::AsyncSink<Line>>(cfg, [](const Line& line, QString* pWriteErr) {
        QFile f(line.strFile);   // 20261021 ZJH 追加写（每条开关一次：报警很少，换来断电最多丢正在写的那一行）
        if (!f.open(QIODevice::WriteOnly | QIODevice::Append)) {
            if (pWriteErr) *pWriteErr = f.errorString();
            return false;
        }
        const QByteArray ba = line.baLine + '\n';
        const bool bOk = f.write(ba) == ba.size() && f.flush();
        if (!bOk && pWriteErr) *pWriteErr = f.errorString();
        return bOk;
    });
    return m_pSink->start();
}

void AlarmJournal::stop() {
    if (m_pSink) m_pSink->stop();
}

void AlarmJournal::record(const QString& strEvent, const AlarmRecord& rec, const QString& strUser) {
    if (!m_pSink) return;   // 20261021 ZJH 没起（目录建不了）：只在内存里
    const qint64 nNow = m_fnNowMs();   // 20261021 ZJH 事件时刻
    // 20261021 ZJH 评审 A-N7：跨天了就再删一遍过期文件（原来只在开机删：7×24 不重启就从不清理）
    const QDate dateNow = QDateTime::fromMSecsSinceEpoch(nNow).date();
    if (dateNow != m_dateLastPrune) pruneOld(dateNow);
    if (strEvent == QStringLiteral("repeat")) {
        QMutexLocker lock(&m_mutex);   // 20261021 ZJH 计次节流
        const auto it = m_mapLastRepeatMs.constFind(rec.strUid);
        if (it != m_mapLastRepeatMs.constEnd() && nNow - it.value() < kRepeatEveryMs) return;   // 20261021 ZJH 10 s 内记过了
        // 20261021 ZJH 评审 A-N7：节流表只在确认时删条目——被环形丢掉、永远没人确认的会一直留着。超过 4096 条整表清（最坏多记几行计次）
        if (m_mapLastRepeatMs.size() > kMaxThrottleEntries) m_mapLastRepeatMs.clear();
        m_mapLastRepeatMs.insert(rec.strUid, nNow);
    } else if (strEvent == QStringLiteral("ack")) {
        QMutexLocker lock(&m_mutex);
        m_mapLastRepeatMs.remove(rec.strUid);   // 20261021 ZJH 确认了：节流表里不留
    }
    m_pSink->submit(Line{fileFor(m_strDir, nNow), eventLine(nNow, strEvent, rec, strUser)});   // 20261021 ZJH 满了被拒：计进 lostCount
}

quint64 AlarmJournal::lostCount() const {
    if (!m_pSink) return 0;
    const auto st = m_pSink->stats();
    return st.nRejected + st.nFailed + st.nAbandoned;
}

QVector<AlarmRecord> AlarmJournal::loadUnacked(const QString& strDir, int nDays, qint64 nNowMs) {
    const QDate dateToday = QDateTime::fromMSecsSinceEpoch(nNowMs).date();   // 20261021 ZJH 今天
    QMap<QDate, QString> mapFiles;   // 20261021 ZJH 日期 → 文件（按日期先后回放）
    const QDir dir(strDir);
    for (const QString& strName : dir.entryList({QStringLiteral("alarms-*.jsonl")}, QDir::Files)) {
        const QDate dateFile = dateOfFile(strName);   // 20261021 ZJH 文件名里的日期
        if (dateFile.isValid() && dateFile.daysTo(dateToday) >= 0 && dateFile.daysTo(dateToday) < nDays) mapFiles.insert(dateFile, dir.filePath(strName));
    }
    QHash<QString, AlarmRecord> mapByUid;   // 20261021 ZJH 身份号 → 回放到此刻的样子
    QStringList lstOrder;                   // 20261021 ZJH 第一次出现的先后
    for (const QString& strFile : mapFiles) {
        QFile f(strFile);
        if (!f.open(QIODevice::ReadOnly)) continue;   // 20261021 ZJH 读不了：跳过这一天
        while (!f.atEnd()) {
            const QByteArray ba = f.readLine().trimmed();
            if (ba.isEmpty()) continue;
            const QJsonDocument doc = QJsonDocument::fromJson(ba);
            if (!doc.isObject()) continue;   // 20261021 ZJH 坏行（断电留下的半行）：跳过
            const QJsonObject o = doc.object();
            const QString strUid = o.value(QStringLiteral("uid")).toString();
            if (strUid.isEmpty()) continue;
            const QString strEv = o.value(QStringLiteral("ev")).toString();
            if (strEv == QStringLiteral("raise")) {
                AlarmRecord rec;   // 20261021 ZJH 新的一条
                rec.strUid = strUid;
                rec.nTsMs = o.value(QStringLiteral("at")).toVariant().toLongLong();
                rec.level = o.value(QStringLiteral("level")).toString() == QStringLiteral("error") ? AlarmLevel::Error : AlarmLevel::Warn;
                rec.strSource = o.value(QStringLiteral("source")).toString();
                rec.strText = o.value(QStringLiteral("text")).toString();
                rec.nRepeat = std::max(1, o.value(QStringLiteral("repeat")).toInt(1));
                rec.nPartNo = static_cast<quint64>(o.value(QStringLiteral("part")).toVariant().toLongLong());
                if (!mapByUid.contains(strUid)) lstOrder << strUid;
                mapByUid.insert(strUid, rec);
            } else if (strEv == QStringLiteral("repeat")) {
                const auto it = mapByUid.find(strUid);
                if (it == mapByUid.end()) continue;   // 20261021 ZJH 新增那一行在更早的文件里（超出回读天数）：不恢复
                it->nRepeat = std::max(it->nRepeat, o.value(QStringLiteral("repeat")).toInt(it->nRepeat));
                const quint64 nPart = static_cast<quint64>(o.value(QStringLiteral("part")).toVariant().toLongLong());
                if (nPart != 0) it->nPartNo = nPart;
            } else if (strEv == QStringLiteral("ack")) {
                const auto it = mapByUid.find(strUid);
                if (it != mapByUid.end()) { it->bAcked = true; it->nAckTsMs = o.value(QStringLiteral("ts")).toVariant().toLongLong(); }
            }
        }
    }
    QVector<AlarmRecord> vec;   // 20261021 ZJH 仍未确认的，按第一次出现的先后
    for (const QString& strUid : lstOrder) {
        const AlarmRecord& rec = mapByUid[strUid];
        if (!rec.bAcked) vec.push_back(rec);
    }
    std::stable_sort(vec.begin(), vec.end(), [](const AlarmRecord& a, const AlarmRecord& b) { return a.nTsMs < b.nTsMs; });
    return vec;
}

}
