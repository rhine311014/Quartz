#pragma once
#include "RecordView.h"
#include <QMap>
#include <QObject>
#include <QSet>
#include <QString>
#include <QTimer>

namespace quartz::ui {

// 20260903 ZJH 节流器（S1 设计 §5.3 / S0-b3 终审 M10）：桥每条记录都到，界面不能每条都画。每工位只留最新一条记录
// （旧的随之释放帧，池块不被显示占住），计数在内存里累加，周期到把「最新记录 + 计数快照」刷给界面一次。
// 住在主线程，槽由桥的信号直连调用
class DisplayThrottle : public QObject {
    Q_OBJECT
public:
    explicit DisplayThrottle(int nPeriodMs = 100, QObject* pParent = nullptr);  // 20261031 ZJH nPeriodMs 是刷新周期，最少 10 毫秒
    void setPeriodMs(int nPeriodMs) { m_nPeriodMs = nPeriodMs < 10 ? 10 : nPeriodMs; }  // 20261031 ZJH 改刷新周期，最少 10 毫秒
    void flushNow();   // 20260903 ZJH 有脏工位就立刻刷（测试与「冻结解除」用）
    // 20260907 ZJH 终审 F1：拓扑替换那一刻丢掉这个工位排队待刷的旧记录。只清 latest 与脏标记，绝不清
    // counters（产量/OK/NG 是跨拓扑的累计量），也绝不 remove 整个 slot——理由见 .cpp 实现处的长注释
    void dropStation(const QString& strStation);
public slots:
    void onRecord(const quartz::ui::RecordView& view);  // 20261031 ZJH 收桥的每一条记录（直连调用）
signals:
    // 20261031 ZJH 周期到时发：某工位的最新一条记录与累计计数快照
    void flushed(const QString& strStation, const quartz::ui::RecordView& latest, const quartz::ui::StationCounters& counters);
private:
    struct Slot { RecordView latest; StationCounters counters; };  // 20261031 ZJH 每工位一格：最新一条记录加累计计数
    void flush();  // 20261031 ZJH 定时器到点时刷脏工位
    QMap<QString, Slot> m_mapSlots;  // 20261031 ZJH 工位名到格子
    QSet<QString>       m_setDirty;  // 20261031 ZJH 上次刷新以来有新记录的工位
    QTimer              m_timer;     // 20261031 ZJH 单次刷新定时器
    int                 m_nPeriodMs;  // 20261031 ZJH 刷新周期（毫秒）
};

}
