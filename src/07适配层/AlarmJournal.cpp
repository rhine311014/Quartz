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
    // 20261031 ZJH 名字不是「alarms-」开头、「.jsonl」结尾的不是本类的文件
    if (!strName.startsWith(QStringLiteral("alarms-")) || !strName.endsWith(QStringLiteral(".jsonl"))) return QDate();
    return QDate::fromString(strName.mid(7, 10), QStringLiteral("yyyy-MM-dd"));  // 20261031 ZJH 取前缀后面的 10 个字符按年月日解析
}

QString levelKey(AlarmLevel level) { return level == AlarmLevel::Error ? QStringLiteral("error") : QStringLiteral("warn"); }   // 20261021 ZJH 级别 → 键

}   // namespace

// 20261031 ZJH 构造：保留天数至少 1 天，时钟缺省取墙钟
AlarmJournal::AlarmJournal(const QString& strDir, int nRetainDays)
    : m_strDir(strDir), m_nRetainDays(nRetainDays < 1 ? 1 : nRetainDays), m_fnNowMs([] { return QDateTime::currentMSecsSinceEpoch(); }) {}

AlarmJournal::~AlarmJournal() { stop(); }  // 20261031 ZJH 析构：排空写完再停写线程

// 20261031 ZJH 某一时刻的事件该写进哪个文件（按本地日期一天一个）
QString AlarmJournal::fileFor(const QString& strDir, qint64 nEventMs) {
    const QDate dateEvent = QDateTime::fromMSecsSinceEpoch(nEventMs).date();   // 20261021 ZJH 本地日期
    // 20261031 ZJH 拼成目录下按日期命名的 jsonl 文件
    return strDir + QStringLiteral("/alarms-") + dateEvent.toString(QStringLiteral("yyyy-MM-dd")) + QStringLiteral(".jsonl");
}

// 20261031 ZJH 把一条报警事件拼成一行紧凑 JSON（不含换行）
QByteArray AlarmJournal::eventLine(qint64 nEventMs, const QString& strEvent, const AlarmRecord& rec, const QString& strUser) {
    QJsonObject o;                                          // 20261021 ZJH 一行事件
    o.insert(QStringLiteral("ts"), nEventMs);               // 20261021 ZJH 事件时刻
    o.insert(QStringLiteral("ev"), strEvent);               // 20261021 ZJH raise / repeat / ack
    o.insert(QStringLiteral("uid"), rec.strUid);            // 20261021 ZJH 跨重启认同一条
    o.insert(QStringLiteral("at"), rec.nTsMs);              // 20261021 ZJH 报警发生时刻
    o.insert(QStringLiteral("level"), levelKey(rec.level));  // 20261031 ZJH 级别：error 或 warn
    o.insert(QStringLiteral("source"), rec.strSource);       // 20261031 ZJH 来源
    o.insert(QStringLiteral("text"), rec.strText);           // 20261031 ZJH 一句人话
    o.insert(QStringLiteral("repeat"), rec.nRepeat);         // 20261031 ZJH 计次
    o.insert(QStringLiteral("part"), static_cast<qint64>(rec.nPartNo));  // 20261031 ZJH 最近件号
    if (!strUser.isEmpty()) o.insert(QStringLiteral("user"), strUser);   // 20261021 ZJH 确认人
    return QJsonDocument(o).toJson(QJsonDocument::Compact);              // 20261031 ZJH 紧凑格式：一行一个事件
}

// 20261031 ZJH 删超过保留天数的报警文件，并记下今天删过了
void AlarmJournal::pruneOld(const QDate& dateToday) {
    // 20261021 ZJH 删过期文件（按文件名里的日期，不按修改时间：拷过来的旧文件修改时间是今天）
    const QDir dir(m_strDir);
    // 20261031 ZJH 逐个看目录里的报警文件
    for (const QString& strName : dir.entryList({QStringLiteral("alarms-*.jsonl")}, QDir::Files)) {
        const QDate dateFile = dateOfFile(strName);   // 20261021 ZJH 文件名里的日期
        if (dateFile.isValid() && dateFile.daysTo(dateToday) > m_nRetainDays) QFile::remove(dir.filePath(strName));   // 20261021 ZJH 超过保留天数
    }
    m_dateLastPrune = dateToday;   // 20261021 ZJH 今天删过了（record 跨天时再删一次：7×24 不重启也清得掉）
}

// 20261031 ZJH 起写线程：建目录、删过期文件、建后台写入件，目录建不了返回假并写原因
bool AlarmJournal::start(QString* pErr) {
    if (m_pSink) return true;   // 20261021 ZJH 已经起了
    if (!QDir().mkpath(m_strDir)) {  // 20261031 ZJH 建目录，建不了就不落盘
        // 20261031 ZJH 调用方要原因才写，原因按界面语言
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::AlarmJournal", "报警台账目录建不了：%1").arg(m_strDir);
        return false;                // 20261031 ZJH 不落盘，报警照常进内存台账
    }
    pruneOld(QDateTime::fromMSecsSinceEpoch(m_fnNowMs()).date());   // 20261021 ZJH 起来先删一遍过期的
    foundation::AsyncSink<Line>::Config cfg;   // 20261021 ZJH 写线程配置
    cfg.nCapacity = 1024;                       // 20261021 ZJH 报警量小：够吸收一阵磁盘抖动
    cfg.nDrainMs = 3000;                        // 20261021 ZJH 停机最多排 3 s
    cfg.strName = QStringLiteral("alarm-journal");  // 20261031 ZJH 写线程名
    // 20261031 ZJH 建后台写入件：每行追加到它自己那天的文件
    m_pSink = std::make_unique<foundation::AsyncSink<Line>>(cfg, [](const Line& line, QString* pWriteErr) {
        QFile f(line.strFile);   // 20261021 ZJH 追加写（每条开关一次：报警很少，换来断电最多丢正在写的那一行）
        if (!f.open(QIODevice::WriteOnly | QIODevice::Append)) {  // 20261031 ZJH 追加方式打开，打不开就报写失败
            if (pWriteErr) *pWriteErr = f.errorString();          // 20261031 ZJH 交回打不开的原因
            return false;        // 20261031 ZJH 这一行写失败
        }
        const QByteArray ba = line.baLine + '\n';                 // 20261031 ZJH 补上换行
        const bool bOk = f.write(ba) == ba.size() && f.flush();   // 20261031 ZJH 写满且刷盘成功才算写成
        if (!bOk && pWriteErr) *pWriteErr = f.errorString();      // 20261031 ZJH 写失败时交回原因
        return bOk;  // 20261031 ZJH 交回这一行写成没有
    });
    return m_pSink->start();  // 20261031 ZJH 起写线程，交回起成没有
}

// 20261031 ZJH 停写线程：排空写完再停
void AlarmJournal::stop() {
    if (m_pSink) m_pSink->stop();  // 20261031 ZJH 起过才停
}

// 20261031 ZJH 记一条事件：跨天先删过期文件，计次按身份号节流，再交写线程（不阻塞）
void AlarmJournal::record(const QString& strEvent, const AlarmRecord& rec, const QString& strUser) {
    if (!m_pSink) return;   // 20261021 ZJH 没起（目录建不了）：只在内存里
    const qint64 nNow = m_fnNowMs();   // 20261021 ZJH 事件时刻
    // 20261021 ZJH 评审 A-N7：跨天了就再删一遍过期文件（原来只在开机删：7×24 不重启就从不清理）
    const QDate dateNow = QDateTime::fromMSecsSinceEpoch(nNow).date();
    if (dateNow != m_dateLastPrune) pruneOld(dateNow);  // 20261031 ZJH 今天还没删过就删一遍
    if (strEvent == QStringLiteral("repeat")) {         // 20261031 ZJH 计次事件：同一条 10 秒内只记一次
        QMutexLocker lock(&m_mutex);   // 20261021 ZJH 计次节流
        const auto it = m_mapLastRepeatMs.constFind(rec.strUid);  // 20261031 ZJH 这一条上次记计次的时刻
        if (it != m_mapLastRepeatMs.constEnd() && nNow - it.value() < kRepeatEveryMs) return;   // 20261021 ZJH 10 s 内记过了
        // 20261021 ZJH 评审 A-N7：节流表只在确认时删条目——被环形丢掉、永远没人确认的会一直留着。超过 4096 条整表清（最坏多记几行计次）
        if (m_mapLastRepeatMs.size() > kMaxThrottleEntries) m_mapLastRepeatMs.clear();
        m_mapLastRepeatMs.insert(rec.strUid, nNow);  // 20261031 ZJH 记下这次的时刻
    } else if (strEvent == QStringLiteral("ack")) {  // 20261031 ZJH 确认事件：节流表里删掉这一条
        QMutexLocker lock(&m_mutex);            // 20261031 ZJH 持锁改节流表
        m_mapLastRepeatMs.remove(rec.strUid);   // 20261021 ZJH 确认了：节流表里不留
    }
    m_pSink->submit(Line{fileFor(m_strDir, nNow), eventLine(nNow, strEvent, rec, strUser)});   // 20261021 ZJH 满了被拒：计进 lostCount
}

// 20261031 ZJH 没落盘的条数：队列满被拒、写失败、停机时没排完
quint64 AlarmJournal::lostCount() const {
    if (!m_pSink) return 0;  // 20261031 ZJH 没起写线程：不计
    const auto st = m_pSink->stats();  // 20261031 ZJH 写线程的统计
    return st.nRejected + st.nFailed + st.nAbandoned;  // 20261031 ZJH 三类都算没落盘
}

// 20261031 ZJH 回放最近几天的报警文件，交回仍未确认的报警（按发生时刻先后）
QVector<AlarmRecord> AlarmJournal::loadUnacked(const QString& strDir, int nDays, qint64 nNowMs) {
    const QDate dateToday = QDateTime::fromMSecsSinceEpoch(nNowMs).date();   // 20261021 ZJH 今天
    QMap<QDate, QString> mapFiles;   // 20261021 ZJH 日期 → 文件（按日期先后回放）
    const QDir dir(strDir);          // 20261031 ZJH 报警文件目录
    // 20261031 ZJH 挑出最近 nDays 天（含今天）的文件
    for (const QString& strName : dir.entryList({QStringLiteral("alarms-*.jsonl")}, QDir::Files)) {
        const QDate dateFile = dateOfFile(strName);   // 20261021 ZJH 文件名里的日期
        // 20261031 ZJH 日期有效、不晚于今天且在 nDays 天以内才回放
        if (dateFile.isValid() && dateFile.daysTo(dateToday) >= 0 && dateFile.daysTo(dateToday) < nDays) mapFiles.insert(dateFile, dir.filePath(strName));
    }
    QHash<QString, AlarmRecord> mapByUid;   // 20261021 ZJH 身份号 → 回放到此刻的样子
    QStringList lstOrder;                   // 20261021 ZJH 第一次出现的先后
    // 20261031 ZJH 按日期先后逐个文件回放
    for (const QString& strFile : mapFiles) {
        QFile f(strFile);                   // 20261031 ZJH 这一天的文件
        if (!f.open(QIODevice::ReadOnly)) continue;   // 20261021 ZJH 读不了：跳过这一天
        // 20261031 ZJH 逐行读
        while (!f.atEnd()) {
            const QByteArray ba = f.readLine().trimmed();  // 20261031 ZJH 读一行，去掉首尾空白与换行
            if (ba.isEmpty()) continue;                    // 20261031 ZJH 空行跳过
            const QJsonDocument doc = QJsonDocument::fromJson(ba);  // 20261031 ZJH 解析这一行 JSON
            if (!doc.isObject()) continue;   // 20261021 ZJH 坏行（断电留下的半行）：跳过
            const QJsonObject o = doc.object();                     // 20261031 ZJH 这一行的事件对象
            const QString strUid = o.value(QStringLiteral("uid")).toString();  // 20261031 ZJH 身份号
            if (strUid.isEmpty()) continue;  // 20261031 ZJH 没身份号的认不出是哪条：跳过
            const QString strEv = o.value(QStringLiteral("ev")).toString();    // 20261031 ZJH 事件种类
            if (strEv == QStringLiteral("raise")) {  // 20261031 ZJH 新增事件：建一条
                AlarmRecord rec;   // 20261021 ZJH 新的一条
                rec.strUid = strUid;                 // 20261031 ZJH 身份号
                rec.nTsMs = o.value(QStringLiteral("at")).toVariant().toLongLong();  // 20261031 ZJH 报警发生时刻
                // 20261031 ZJH 级别：error 是错误，别的按警告
                rec.level = o.value(QStringLiteral("level")).toString() == QStringLiteral("error") ? AlarmLevel::Error : AlarmLevel::Warn;
                rec.strSource = o.value(QStringLiteral("source")).toString();        // 20261031 ZJH 来源
                rec.strText = o.value(QStringLiteral("text")).toString();            // 20261031 ZJH 一句人话
                rec.nRepeat = std::max(1, o.value(QStringLiteral("repeat")).toInt(1));  // 20261031 ZJH 计次至少 1
                // 20261031 ZJH 最近件号
                rec.nPartNo = static_cast<quint64>(o.value(QStringLiteral("part")).toVariant().toLongLong());
                if (!mapByUid.contains(strUid)) lstOrder << strUid;                     // 20261031 ZJH 第一次见到这条才记先后
                mapByUid.insert(strUid, rec);         // 20261031 ZJH 按身份号存（再见到新增就覆盖）
            } else if (strEv == QStringLiteral("repeat")) {  // 20261031 ZJH 计次事件：并进已有那条
                const auto it = mapByUid.find(strUid);  // 20261031 ZJH 找这条
                if (it == mapByUid.end()) continue;   // 20261021 ZJH 新增那一行在更早的文件里（超出回读天数）：不恢复
                // 20261031 ZJH 计次取大的
                it->nRepeat = std::max(it->nRepeat, o.value(QStringLiteral("repeat")).toInt(it->nRepeat));
                // 20261031 ZJH 这次计次带的件号
                const quint64 nPart = static_cast<quint64>(o.value(QStringLiteral("part")).toVariant().toLongLong());
                if (nPart != 0) it->nPartNo = nPart;  // 20261031 ZJH 带了件号才换成最新的
            } else if (strEv == QStringLiteral("ack")) {  // 20261031 ZJH 确认事件：标为已确认
                const auto it = mapByUid.find(strUid);  // 20261031 ZJH 找这条
                // 20261031 ZJH 找到就标确认，确认时刻取事件时刻
                if (it != mapByUid.end()) { it->bAcked = true; it->nAckTsMs = o.value(QStringLiteral("ts")).toVariant().toLongLong(); }
            }
        }
    }
    QVector<AlarmRecord> vec;   // 20261021 ZJH 仍未确认的，按第一次出现的先后
    // 20261031 ZJH 按第一次出现的先后，收仍未确认的
    for (const QString& strUid : lstOrder) {
        const AlarmRecord& rec = mapByUid[strUid];  // 20261031 ZJH 回放到最后的样子
        if (!rec.bAcked) vec.push_back(rec);        // 20261031 ZJH 还没确认才交回
    }
    // 20261031 ZJH 按报警发生时刻稳定排序
    std::stable_sort(vec.begin(), vec.end(), [](const AlarmRecord& a, const AlarmRecord& b) { return a.nTsMs < b.nTsMs; });
    return vec;  // 20261031 ZJH 交回仍未确认的报警
}

}
