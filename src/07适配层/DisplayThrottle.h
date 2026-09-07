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
    explicit DisplayThrottle(int nPeriodMs = 100, QObject* pParent = nullptr);
    void setPeriodMs(int nPeriodMs) { m_nPeriodMs = nPeriodMs < 10 ? 10 : nPeriodMs; }
    void flushNow();   // 20260903 ZJH 有脏工位就立刻刷（测试与「冻结解除」用）
    // 20260907 ZJH 终审 F1：拓扑替换那一刻丢掉这个工位排队待刷的旧记录。只清 latest 与脏标记，绝不清
    // counters（产量/OK/NG 是跨拓扑的累计量），也绝不 remove 整个 slot——理由见 .cpp 实现处的长注释
    void dropStation(const QString& strStation);
public slots:
    void onRecord(const quartz::ui::RecordView& view);
signals:
    void flushed(const QString& strStation, const quartz::ui::RecordView& latest, const quartz::ui::StationCounters& counters);
private:
    struct Slot { RecordView latest; StationCounters counters; };
    void flush();
    QMap<QString, Slot> m_mapSlots;
    QSet<QString>       m_setDirty;
    QTimer              m_timer;
    int                 m_nPeriodMs;
};

}
