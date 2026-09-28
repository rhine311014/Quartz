#pragma once
// 20260927 ZJH ① 结果落库与按条件存图（设计修订 v2 R25）：运行画面底栏「存图」格的文字、色调与报警记账。
// 为什么要常驻底栏：报警面板缺省不上屏、新报警只在底栏闪 5 秒（去重命中的连这 5 秒都没有）——「存图已停：配额满」
// 若只进报警台账，可能一整天没人看见，而那一整天的 NG 图一张都没存。照通信格的做法：格子常驻、计数在格子里，
// 报警只在「段」开始时报一次（学 trackCommLinks），文案固定不带计数（同源同文台账才去重得了）。
// 纯函数，TestPersistFooter.cpp 在测试进程里直接跑
#include "PersistStatus.h"
#include <QString>
#include <QVector>
#include <QtGlobal>

namespace quartz::ui {

struct PersistChip {
    QString strText;     // 空 = 藏起来
    int     nTone = 0;   // 0 不显示 / 1 正常（次要色）/ 2 要注意（琥珀）/ 3 出事了（红）
    QString strTip;      // 多行明细
};
// 20260927 ZJH 优先级：不落盘 / 库打不开 / NG 也停存（红）> OK 停存 / 暂停按天清理 / 被拒 / 写失败 / 写库丢过（琥珀）> 正常
PersistChip persistChipOf(const vision::PersistStatus& st);

struct PersistAlarm {
    bool    bError = false;   // 真 = Error；假 = Warn
    QString strSource;        // 「存图」/「写库」/「清盘」
    QString strText;          // 固定文案（不带计数）
};
// 20260927 ZJH 报警记账：上一秒看到的计数与状态、各类计数报警上次报的时刻（单调时钟毫秒）
struct PersistAlarmState {
    bool    bInit = false;
    quint64 nRejected = 0;
    quint64 nFailed = 0;
    quint64 nRowsBad = 0;
    quint64 nNgDeleted = 0;
    quint64 nStuck = 0;
    bool    bActive = true;
    bool    bOkGate = true;
    bool    bNgGate = true;
    bool    bPaused = false;
    bool    bDbOpen = true;
    qint64  nLastRejectMs = -1;
    qint64  nLastFailMs = -1;
    qint64  nLastRowsMs = -1;
    qint64  nLastNgDeletedMs = -1;
    qint64  nLastStuckMs = -1;
};
// 20260927 ZJH 每秒调一次，返回这一秒该报的：
//   计数类（被拒 / 写失败 / 写库丢行 / 按容量删了 NG / 删不掉）：比上一秒多了、且同一类 10 分钟内没报过才报——张数在格子里；
//   状态类（闸门关 / 暂停按天清理 / 不落盘 / 库打不开）：在「好 → 坏」那一下报一次
QVector<PersistAlarm> trackPersistAlarms(const vision::PersistStatus& st, qint64 nNowMs, PersistAlarmState* pState);

// 20260927 ZJH 「612 GB」「3.4 GB」「850 MB」「1.2 TB」；负数（未知）写「—」
QString storageBytesText(qint64 nBytes);

}
