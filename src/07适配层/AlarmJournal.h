#pragma once
// 20261021 ZJH HC13-P5（设计 docs/superpowers/specs/2026-10-21-quartz-hc13-audit-hardening-design.md R5-5）：报警台账落盘。
// 原来台账只在内存里（AlarmCenter.h 头注自述「SQLite 报警历史本轮没做」），重启就没了——7×24 产线第二天问「夜里报过什么、谁确认的」，
// 只能去日志里翻 Warn 行，确认根本没留痕。现在每条新增 / 计次（每条最多 10 s 记一次，防洪）/ 确认追加一行 JSON 到
// <logs>/alarms/alarms-<yyyy-MM-dd>.jsonl（按事件发生的本地日期分文件，保留 nRetainDays 天）；开机读最近两天的文件，
// 把**未确认**的报警恢复进台账（同一条：确认时按它原来的身份号写确认事件）。
// 写盘在一条后台线程上（AsyncSink：满了拒最新、计数，绝不阻塞报警的调用方）。只依赖 QtCore，QCoreApplication 下可测
#include "AlarmCenter.h"
#include "AsyncSink.h"

#include <QByteArray>
#include <QDate>
#include <QHash>
#include <QMutex>
#include <QString>
#include <QVector>
#include <functional>
#include <memory>

namespace quartz::ui {

// 20261031 ZJH 报警台账落盘：按天的 JSON 行文件，后台线程写，开机可恢复未确认的报警
class AlarmJournal {
public:
    // 20261021 ZJH strDir = 文件目录（组合根给 <logs>/alarms）；nRetainDays = 文件留几天（缺省 90）
    explicit AlarmJournal(const QString& strDir, int nRetainDays = 90);
    ~AlarmJournal();  // 20261031 ZJH 析构：排空写完再停写线程
    AlarmJournal(const AlarmJournal&) = delete;  // 20261031 ZJH 持有写线程，禁止拷贝
    AlarmJournal& operator=(const AlarmJournal&) = delete;  // 20261031 ZJH 禁止拷贝赋值

    // 20261021 ZJH 建目录、删过期文件、起写线程。失败（目录建不了）返回假并写原因——报警照常进内存台账，只是不落盘
    bool start(QString* pErr);
    void stop();   // 20261021 ZJH 排空写完再停（最多 3 s）

    // 20261021 ZJH 记一条事件（AlarmCenter 的日志出口调；绝不阻塞）。strEvent = "raise" / "repeat" / "ack"；strUser 只在 ack 时有意义。
    // repeat 同一条每 10 s 最多记一次（相机掉线每秒来一条「断开」，台账里计次，文件里不刷屏）
    void record(const QString& strEvent, const AlarmRecord& rec, const QString& strUser = QString());

    // 20261021 ZJH 读 strDir 里最近 nDays 天（含今天，按 nNowMs 的本地日期）的文件，回放事件，交回**仍未确认**的报警（按发生时刻先后）。
    // 坏行跳过（断电留下的半行）。纯读，不需要 start
    static QVector<AlarmRecord> loadUnacked(const QString& strDir, int nDays, qint64 nNowMs);

    // 20261021 ZJH 一行事件的 JSON（用例与回放共用口径）
    static QByteArray eventLine(qint64 nEventMs, const QString& strEvent, const AlarmRecord& rec, const QString& strUser);
    // 20261021 ZJH 某一天的文件路径
    static QString fileFor(const QString& strDir, qint64 nEventMs);

    quint64 lostCount() const;   // 20261021 ZJH 没落盘的条数（队列满被拒 + 写失败）
    void setClockForTest(std::function<qint64()> fnNowMs) { m_fnNowMs = std::move(fnNowMs); }   // 20261021 ZJH 用例注入时钟（计次节流、文件日期）

private:
    void pruneOld(const QDate& dateToday);   // 20261021 ZJH 删超过保留天数的文件（开机一次、之后每跨一天一次）
    QDate m_dateLastPrune;                    // 20261021 ZJH 上一次删过期文件是哪一天（只在调 record 的那条线程上读写：主线程）
    // 20261031 ZJH 交给写线程的一行：写到哪个文件、写什么
    struct Line {
        QString    strFile;    // 20261021 ZJH 写进哪个文件
        QByteArray baLine;     // 20261021 ZJH 一行（不含换行）
    };
    QString                                  m_strDir;         // 20261021 ZJH 目录
    int                                      m_nRetainDays;    // 20261021 ZJH 留几天
    std::unique_ptr<foundation::AsyncSink<Line>> m_pSink;      // 20261021 ZJH 写线程
    QMutex                                   m_mutex;          // 20261021 ZJH 护 m_mapLastRepeatMs
    QHash<QString, qint64>                   m_mapLastRepeatMs;   // 20261021 ZJH 身份号 → 上一次记计次的时刻（节流）
    std::function<qint64()>                  m_fnNowMs;        // 20261021 ZJH 时钟（缺省墙钟）
};

}
