#pragma once
// ============================================================================
// 20261109 ZJH CPK 统计 P3（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §5「班次」「P3 定」）：班次与统计时间段的**纯函数**。
//   · 班次：一到三班，各有名字与起止时刻（当天第几分钟），止 ≤ 起 = 跨零点到次日（夜班 20:00–08:00）。机台级配置，存在 AppSettings（stats/shifts），
//     不进方案 / 配方；缺省两班：白班 08:00–20:00、夜班 20:00–08:00；
//   · 某时刻属于哪班（cpkShiftAt）：按本地时刻的「当天第几分钟」认，[起, 止) 左闭右开；跨零点那一班零点以后的部分属于前一天开的那一班（班日 = 这一班开始那天）；
//   · 某班某日的起止时刻段（cpkShiftSpan）、此刻这一班（cpkCurrentShift）；
//   · 统计页的筛选 → 读库请求（cpkStatsQueryOf：时间段换成起止时刻、带配方 / 工位；班次筛选读回来后按件的时刻留，cpkPartsInShift）。
// 本文件不碰部件、不碰数据库、不读设置；用例 TestCpk.cpp（「CPK3 」开头）
// ============================================================================
#include "CpkStats.h"   // 20261109 ZJH 读库请求与一件（CpkFetchRequest / CpkPart）

#include <QDate>
#include <QString>
#include <QVector>

namespace quartz::ui {

constexpr int kCpkMaxShifts = 3;              // 20261109 ZJH 最多三班（设计 §1：两班可改，最多三班）
constexpr int kCpkMinutesPerDay = 24 * 60;    // 20261109 ZJH 一天多少分钟（班次起止按「当天第几分钟」存）

// 20261109 ZJH 一班
struct CpkShift {
    QString strName;     // 20261109 ZJH 名字（白班 / 夜班 / 中班……，界面与统计页下拉里显示）
    int nStartMin = 0;   // 20261109 ZJH 起：当天第几分钟（0–1439，含）
    int nEndMin = 0;     // 20261109 ZJH 止：当天第几分钟（0–1439，不含）；止 ≤ 起 = 跨零点到次日
    bool crossesMidnight() const { return nEndMin <= nStartMin; }   // 20261109 ZJH 跨零点（夜班）
    bool operator==(const CpkShift& o) const { return strName == o.strName && nStartMin == o.nStartMin && nEndMin == o.nEndMin; }   // 20261109 ZJH 逐项比
};
using CpkShiftTable = QVector<CpkShift>;   // 20261109 ZJH 一张班次表（先后 = 下拉里的先后）

CpkShiftTable cpkDefaultShifts();   // 20261109 ZJH 缺省两班：白班 08:00–20:00、夜班 20:00–08:00
// 20261109 ZJH 班次表合不合法：一到三班、名字不空不重、起止在 0–1439、起 ≠ 止（一班不能是整天也不能是 0 分钟）、两班不重叠（中间可以有空档）。
// 不合法交回假、*pWhy 写人话原因（点名哪一班）
bool cpkShiftsValid(const CpkShiftTable& shifts, QString* pWhy);
QString cpkShiftsToJson(const CpkShiftTable& shifts);   // 20261109 ZJH 存盘：[{name, start:"HH:mm", end:"HH:mm"}]（紧凑 JSON）
// 20261109 ZJH 读盘：空串 = 没设过 → 缺省两班（*pOk 真）；坏 JSON / 不合法 → 缺省两班（*pOk 假：调用方可以提示「班次设置读坏了」）
CpkShiftTable cpkShiftsFromJson(const QString& strJson, bool* pOk = nullptr);
QString cpkMinuteText(int nMinute);                  // 20261109 ZJH 当天第几分钟 → 「HH:mm」
QString cpkShiftText(const CpkShift& s);             // 20261109 ZJH 「白班 08:00–20:00」
QString cpkShiftsText(const CpkShiftTable& shifts);  // 20261109 ZJH 整张表一句话（审计「从 A 到 B」用）：「白班 08:00–20:00；夜班 20:00–08:00」

// 20261109 ZJH 一段时刻 [起, 止)（墙钟毫秒）
struct CpkSpan {
    qint64 nFromMs = 0;   // 20261109 ZJH 起（含）
    qint64 nToMs = 0;     // 20261109 ZJH 止（不含）
    bool isEmpty() const { return nToMs <= nFromMs; }   // 20261109 ZJH 空段（不在任何一班时交回它）
    bool contains(qint64 nMs) const { return nMs >= nFromMs && nMs < nToMs; }   // 20261109 ZJH 这一刻在不在段里
};

// 20261109 ZJH 某时刻属于哪一班（下标；-1 = 不在任何一班：班次之间留了空档）。pShiftDay 收「班日」= 这一班开始的那一天（夜班零点以后算前一天的夜班）
int cpkShiftAt(const CpkShiftTable& shifts, qint64 nMs, QDate* pShiftDay = nullptr);
CpkSpan cpkShiftSpan(const CpkShift& s, const QDate& shiftDay);   // 20261109 ZJH 某班某个班日的 [起, 止)（跨零点的止在次日）
// 20261109 ZJH 此刻这一班的 [起, 止)；不在任何一班交回空段、*pShift = -1
CpkSpan cpkCurrentShift(const CpkShiftTable& shifts, qint64 nNowMs, int* pShift = nullptr);

// ---- 20261109 ZJH 统计页的筛选 → 读库请求 ----
// 20261109 ZJH 时间段（统计页左栏第一项）
enum class CpkPeriod { Today, Shift, Yesterday, Last7Days, Custom };

// 20261109 ZJH 统计页左栏的筛选
struct CpkStatsFilter {
    CpkPeriod ePeriod = CpkPeriod::Today;   // 20261109 ZJH 时间段（缺省今天）
    qint64 nCustomFromMs = 0;               // 20261109 ZJH 自定义：起（含，墙钟毫秒）
    qint64 nCustomToMs = 0;                 // 20261109 ZJH 自定义：止（含）
    int nShift = -1;                        // 20261109 ZJH 班次：-1 = 全部；≥ 0 = 只要这一班的件（时间段为「本班」时不看它，按此刻那一班）
    QString strRecipe;                      // 20261109 ZJH 配方：空 = 全部（库里 recipe 列 = 配方名，见设计 §4「P2 定」）
    QString strStation;                     // 20261109 ZJH 工位
};

// 20261109 ZJH 一次查询：读库请求 + 读回来之后要做的筛选
struct CpkStatsQuery {
    bool bValid = false;      // 20261109 ZJH 能不能查（没选工位、自定义起比止晚、本班但此刻不在班内……为假）
    QString strWhy;           // 20261109 ZJH 不能查的原因（人话）
    CpkFetchRequest req;      // 20261109 ZJH 读库请求：工位、起止（都含）、配方、上限 20 万；统计项由页面按工位填
    int nShift = -1;          // 20261109 ZJH 读回来之后只留这一班的件（-1 = 不筛）
    CpkSpan span;             // 20261109 ZJH 这一段 [起, 止)（说明行用：req 的止是含的，这里是不含的）
};

// 20261109 ZJH 筛选 → 查询（nNowMs = 此刻；今天 / 本班 / 近 7 天的止都是此刻）。时间段：
//   今天 = [今天零点, 此刻]；本班 = [此刻这一班的起, 此刻]（只留这一班的件）；昨天 = [昨天零点, 今天零点)；近 7 天 = [6 天前零点, 此刻]；自定义 = [起, 止]
CpkStatsQuery cpkStatsQueryOf(const CpkStatsFilter& f, const CpkShiftTable& shifts, qint64 nNowMs);
// 20261109 ZJH 只留某一班的件（nShift < 0 原样交回）：按件的时刻认班（cpkShiftAt），跨零点的夜班两半都算
QVector<CpkPart> cpkPartsInShift(const QVector<CpkPart>& vecParts, const CpkShiftTable& shifts, int nShift);

}   // namespace quartz::ui
