// 20261109 ZJH CPK 统计 P3：班次与统计时间段的纯函数（见头文件）
#include "CpkShifts.h"

#include <QCoreApplication>   // 20261109 ZJH 缺省班名与原因的翻译
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTime>
#include <array>

namespace quartz::ui {

namespace {
// 20261109 ZJH 「HH:mm」→ 当天第几分钟；认不出交回 -1
int minuteOf(const QString& strText) {
    const QTime t = QTime::fromString(strText, QStringLiteral("HH:mm"));   // 20261109 ZJH 严格两位时:两位分
    return t.isValid() ? t.hour() * 60 + t.minute() : -1;                  // 20261109 ZJH 交回分钟数 / 认不出
}
// 20261109 ZJH 某日某分钟的墙钟毫秒（本地钟）
qint64 msAt(const QDate& day, int nMinute) {
    return QDateTime(day, QTime(nMinute / 60, nMinute % 60)).toMSecsSinceEpoch();   // 20261109 ZJH 本地时刻
}
// 20261109 ZJH 这一刻的本地日期与当天第几分钟
void localMinute(qint64 nMs, QDate* pDay, int* pMinute) {
    const QDateTime dt = QDateTime::fromMSecsSinceEpoch(nMs);   // 20261109 ZJH 本地时刻
    *pDay = dt.date();                                          // 20261109 ZJH 日期
    *pMinute = dt.time().hour() * 60 + dt.time().minute();      // 20261109 ZJH 第几分钟（秒不看：[起, 止) 都在整分钟上）
}
// 20261109 ZJH 一班盖住当天的哪几分钟（跨零点的盖住 [起, 1440) 与 [0, 止)）——查重叠用
void markMinutes(const CpkShift& s, int nIdx, std::array<int, kCpkMinutesPerDay>* pCover, int* pClash) {
    auto fnMark = [&](int nFrom, int nTo) {   // 20261109 ZJH 标 [nFrom, nTo)
        for (int m = nFrom; m < nTo; ++m) {   // 20261109 ZJH 逐分钟
            if ((*pCover)[m] >= 0 && *pClash < 0) *pClash = (*pCover)[m];   // 20261109 ZJH 已被别的班占：记下撞的是哪一班
            (*pCover)[m] = nIdx;              // 20261109 ZJH 占上
        }
    };
    if (!s.crossesMidnight()) fnMark(s.nStartMin, s.nEndMin);   // 20261109 ZJH 当天之内
    else {                                                       // 20261109 ZJH 跨零点：两段
        fnMark(s.nStartMin, kCpkMinutesPerDay);                  // 20261109 ZJH 起到零点
        fnMark(0, s.nEndMin);                                    // 20261109 ZJH 零点到止
    }
}
}   // namespace

// 20261109 ZJH 缺省两班
CpkShiftTable cpkDefaultShifts() {
    return {CpkShift{QCoreApplication::translate("quartz::ui::CpkShifts", "白班"), 8 * 60, 20 * 60},    // 20261109 ZJH 08:00–20:00
            CpkShift{QCoreApplication::translate("quartz::ui::CpkShifts", "夜班"), 20 * 60, 8 * 60}};   // 20261109 ZJH 20:00–次日 08:00
}

// 20261109 ZJH 班次表合不合法
bool cpkShiftsValid(const CpkShiftTable& shifts, QString* pWhy) {
    auto fnFail = [pWhy](const QString& strWhy) {   // 20261109 ZJH 说原因、交回假
        if (pWhy) *pWhy = strWhy;                   // 20261109 ZJH 原因
        return false;                               // 20261109 ZJH 不合法
    };
    if (shifts.isEmpty()) return fnFail(QCoreApplication::translate("quartz::ui::CpkShifts", "至少要有一班"));   // 20261109 ZJH 一班都没有
    if (shifts.size() > kCpkMaxShifts) return fnFail(QCoreApplication::translate("quartz::ui::CpkShifts", "最多 %1 班").arg(kCpkMaxShifts));   // 20261109 ZJH 多了
    QStringList lstNames;   // 20261109 ZJH 见过的名字（查重名）
    for (int i = 0; i < shifts.size(); ++i) {   // 20261109 ZJH 逐班
        const CpkShift& s = shifts.at(i);       // 20261109 ZJH 这一班
        const QString strName = s.strName.trimmed();   // 20261109 ZJH 名字（去掉两头空白）
        if (strName.isEmpty()) return fnFail(QCoreApplication::translate("quartz::ui::CpkShifts", "第 %1 班没有名字").arg(i + 1));   // 20261109 ZJH 没名字
        if (lstNames.contains(strName)) return fnFail(QCoreApplication::translate("quartz::ui::CpkShifts", "有两班都叫「%1」").arg(strName));   // 20261109 ZJH 重名
        lstNames << strName;   // 20261109 ZJH 记下
        const bool bRange = s.nStartMin >= 0 && s.nStartMin < kCpkMinutesPerDay && s.nEndMin >= 0 && s.nEndMin < kCpkMinutesPerDay;   // 20261109 ZJH 起止在一天之内
        if (!bRange) return fnFail(QCoreApplication::translate("quartz::ui::CpkShifts", "「%1」的起止不在 00:00–23:59 之内").arg(strName));   // 20261109 ZJH 越界
        if (s.nStartMin == s.nEndMin) return fnFail(QCoreApplication::translate("quartz::ui::CpkShifts", "「%1」的起止相同").arg(strName));   // 20261109 ZJH 0 分钟 / 整天都不算一班
    }
    std::array<int, kCpkMinutesPerDay> arrCover;   // 20261109 ZJH 每分钟被哪一班占（-1 = 空档）
    arrCover.fill(-1);                              // 20261109 ZJH 先全是空档
    for (int i = 0; i < shifts.size(); ++i) {       // 20261109 ZJH 逐班占
        int nClash = -1;                            // 20261109 ZJH 撞上的那一班
        markMinutes(shifts.at(i), i, &arrCover, &nClash);   // 20261109 ZJH 标这一班
        if (nClash >= 0) {                          // 20261109 ZJH 重叠
            return fnFail(QCoreApplication::translate("quartz::ui::CpkShifts", "「%1」与「%2」时间重叠").arg(shifts.at(nClash).strName.trimmed(), shifts.at(i).strName.trimmed()));
        }
    }
    return true;   // 20261109 ZJH 合法（空档可以有）
}

// 20261109 ZJH 当天第几分钟 → 「HH:mm」
QString cpkMinuteText(int nMinute) {
    return QStringLiteral("%1:%2").arg(nMinute / 60, 2, 10, QLatin1Char('0')).arg(nMinute % 60, 2, 10, QLatin1Char('0'));   // 20261109 ZJH 补零两位
}

// 20261109 ZJH 存盘
QString cpkShiftsToJson(const CpkShiftTable& shifts) {
    QJsonArray arr;   // 20261109 ZJH 逐班
    for (const CpkShift& s : shifts) {   // 20261109 ZJH 一班一个对象
        arr.append(QJsonObject{{QStringLiteral("name"), s.strName}, {QStringLiteral("start"), cpkMinuteText(s.nStartMin)}, {QStringLiteral("end"), cpkMinuteText(s.nEndMin)}});
    }
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));   // 20261109 ZJH 紧凑 JSON
}

// 20261109 ZJH 读盘
CpkShiftTable cpkShiftsFromJson(const QString& strJson, bool* pOk) {
    if (pOk) *pOk = true;                                     // 20261109 ZJH 先按读成
    if (strJson.trimmed().isEmpty()) return cpkDefaultShifts();   // 20261109 ZJH 没设过：缺省两班（不算坏）
    const QJsonDocument doc = QJsonDocument::fromJson(strJson.toUtf8());   // 20261109 ZJH 解析
    CpkShiftTable shifts;                                     // 20261109 ZJH 读出的表
    bool bGood = doc.isArray();                               // 20261109 ZJH 是数组才读
    for (const QJsonValue& v : doc.array()) {                 // 20261109 ZJH 逐班
        const QJsonObject o = v.toObject();                   // 20261109 ZJH 这一班
        const int nStart = minuteOf(o.value(QStringLiteral("start")).toString());   // 20261109 ZJH 起
        const int nEnd = minuteOf(o.value(QStringLiteral("end")).toString());       // 20261109 ZJH 止
        if (nStart < 0 || nEnd < 0) bGood = false;            // 20261109 ZJH 时刻认不出
        shifts.push_back(CpkShift{o.value(QStringLiteral("name")).toString(), nStart, nEnd});   // 20261109 ZJH 收下（再整体校验）
    }
    if (bGood && cpkShiftsValid(shifts, nullptr)) return shifts;   // 20261109 ZJH 合法：用它
    if (pOk) *pOk = false;                                    // 20261109 ZJH 坏了：调用方可以提示
    return cpkDefaultShifts();                                // 20261109 ZJH 回缺省两班（不让统计页因为设置坏了没法用）
}

// 20261109 ZJH 「白班 08:00–20:00」
QString cpkShiftText(const CpkShift& s) {
    return QStringLiteral("%1 %2–%3").arg(s.strName, cpkMinuteText(s.nStartMin), cpkMinuteText(s.nEndMin));   // 20261109 ZJH 名字 + 起止
}

// 20261109 ZJH 整张表一句话
QString cpkShiftsText(const CpkShiftTable& shifts) {
    QStringList lst;   // 20261109 ZJH 逐班
    for (const CpkShift& s : shifts) lst << cpkShiftText(s);   // 20261109 ZJH 一班一段
    return lst.join(QStringLiteral("；"));                     // 20261109 ZJH 分号隔开（审计摘要用，同审计值照旧中文）  i18n: skip
}

// 20261109 ZJH 某时刻属于哪一班
int cpkShiftAt(const CpkShiftTable& shifts, qint64 nMs, QDate* pShiftDay) {
    QDate day;          // 20261109 ZJH 本地日期
    int nMinute = 0;    // 20261109 ZJH 当天第几分钟
    localMinute(nMs, &day, &nMinute);   // 20261109 ZJH 拆开
    for (int i = 0; i < shifts.size(); ++i) {   // 20261109 ZJH 逐班看
        const CpkShift& s = shifts.at(i);       // 20261109 ZJH 这一班
        if (!s.crossesMidnight()) {             // 20261109 ZJH 当天之内：[起, 止)
            if (nMinute >= s.nStartMin && nMinute < s.nEndMin) {
                if (pShiftDay) *pShiftDay = day;   // 20261109 ZJH 班日 = 当天
                return i;                          // 20261109 ZJH 是这一班
            }
            continue;
        }
        if (nMinute >= s.nStartMin) {           // 20261109 ZJH 跨零点、零点前那一半
            if (pShiftDay) *pShiftDay = day;    // 20261109 ZJH 班日 = 当天
            return i;
        }
        if (nMinute < s.nEndMin) {              // 20261109 ZJH 跨零点、零点后那一半
            if (pShiftDay) *pShiftDay = day.addDays(-1);   // 20261109 ZJH 班日 = 前一天（这一班是昨晚开的）
            return i;
        }
    }
    return -1;   // 20261109 ZJH 不在任何一班（空档）
}

// 20261109 ZJH 某班某个班日的 [起, 止)
CpkSpan cpkShiftSpan(const CpkShift& s, const QDate& shiftDay) {
    CpkSpan sp;                                                         // 20261109 ZJH 结果
    sp.nFromMs = msAt(shiftDay, s.nStartMin);                           // 20261109 ZJH 起：班日的起
    sp.nToMs = msAt(s.crossesMidnight() ? shiftDay.addDays(1) : shiftDay, s.nEndMin);   // 20261109 ZJH 止：跨零点的在次日
    return sp;                                                          // 20261109 ZJH 交回
}

// 20261109 ZJH 此刻这一班
CpkSpan cpkCurrentShift(const CpkShiftTable& shifts, qint64 nNowMs, int* pShift) {
    QDate day;                                         // 20261109 ZJH 班日
    const int nIdx = cpkShiftAt(shifts, nNowMs, &day);  // 20261109 ZJH 哪一班
    if (pShift) *pShift = nIdx;                        // 20261109 ZJH 交出下标
    if (nIdx < 0) return CpkSpan();                    // 20261109 ZJH 空档：空段
    return cpkShiftSpan(shifts.at(nIdx), day);         // 20261109 ZJH 这一班这个班日的段
}

// 20261109 ZJH 筛选 → 查询
CpkStatsQuery cpkStatsQueryOf(const CpkStatsFilter& f, const CpkShiftTable& shifts, qint64 nNowMs) {
    CpkStatsQuery q;                                   // 20261109 ZJH 结果（缺省不能查）
    q.req.strStation = f.strStation;                   // 20261109 ZJH 工位
    q.req.strRecipe = f.strRecipe;                     // 20261109 ZJH 配方（空 = 全部）
    q.req.nLastN = 0;                                  // 20261109 ZJH 按时刻段，不按件数
    q.req.nMaxRows = kCpkMaxRows;                      // 20261109 ZJH 上限 20 万（超了截断并明说）
    q.nShift = f.nShift;                               // 20261109 ZJH 班次筛（本班时下面改）
    if (f.strStation.isEmpty()) {                      // 20261109 ZJH 没选工位
        q.strWhy = QCoreApplication::translate("quartz::ui::CpkShifts", "先在左边选一个工位");
        return q;
    }
    if (f.nShift < -1 || f.nShift >= shifts.size()) {  // 20261109 ZJH 没有这一班（班次表刚改过）
        q.strWhy = QCoreApplication::translate("quartz::ui::CpkShifts", "没有这一班：班次在系统设置「常规」里改过了，重选一下");
        return q;
    }
    const QDate today = QDateTime::fromMSecsSinceEpoch(nNowMs).date();   // 20261109 ZJH 今天（本地）
    const qint64 nTodayMs = today.startOfDay().toMSecsSinceEpoch();      // 20261109 ZJH 今天零点
    switch (f.ePeriod) {                               // 20261109 ZJH 按时间段
    case CpkPeriod::Today:                             // 20261109 ZJH 今天零点到此刻
        q.span = CpkSpan{nTodayMs, nNowMs + 1};
        break;
    case CpkPeriod::Shift: {                           // 20261109 ZJH 此刻这一班开始到此刻，只留这一班
        int nCur = -1;                                 // 20261109 ZJH 此刻那一班
        const CpkSpan cur = cpkCurrentShift(shifts, nNowMs, &nCur);   // 20261109 ZJH 算
        if (nCur < 0) {                                // 20261109 ZJH 此刻在空档里
            q.strWhy = QCoreApplication::translate("quartz::ui::CpkShifts", "此刻不在任何一班（班次在系统设置「常规」里设）：换一个时间段");
            return q;
        }
        q.span = CpkSpan{cur.nFromMs, nNowMs + 1};     // 20261109 ZJH 班头到此刻
        q.nShift = nCur;                               // 20261109 ZJH 只留这一班
        break;
    }
    case CpkPeriod::Yesterday:                         // 20261109 ZJH 昨天一整天
        q.span = CpkSpan{today.addDays(-1).startOfDay().toMSecsSinceEpoch(), nTodayMs};
        break;
    case CpkPeriod::Last7Days:                         // 20261109 ZJH 6 天前零点到此刻（连今天共 7 天）
        q.span = CpkSpan{today.addDays(-6).startOfDay().toMSecsSinceEpoch(), nNowMs + 1};
        break;
    case CpkPeriod::Custom:                            // 20261109 ZJH 自定义：两端都含
        if (f.nCustomFromMs <= 0 || f.nCustomToMs <= 0 || f.nCustomFromMs > f.nCustomToMs) {   // 20261109 ZJH 没填 / 起比止晚
            q.strWhy = QCoreApplication::translate("quartz::ui::CpkShifts", "自定义的起要早于止");
            return q;
        }
        q.span = CpkSpan{f.nCustomFromMs, f.nCustomToMs + 1};
        break;
    }
    q.req.nFromMs = q.span.nFromMs;                    // 20261109 ZJH 读库：起（含）
    q.req.nToMs = q.span.nToMs - 1;                    // 20261109 ZJH 读库：止（含）= 段的止前一毫秒
    q.bValid = true;                                   // 20261109 ZJH 能查
    return q;                                          // 20261109 ZJH 交回
}

// 20261109 ZJH 只留某一班的件
QVector<CpkPart> cpkPartsInShift(const QVector<CpkPart>& vecParts, const CpkShiftTable& shifts, int nShift) {
    if (nShift < 0) return vecParts;   // 20261109 ZJH 不筛
    QVector<CpkPart> vec;              // 20261109 ZJH 结果
    for (const CpkPart& p : vecParts) {   // 20261109 ZJH 逐件（先后不变）
        if (cpkShiftAt(shifts, p.nTsMs) == nShift) vec.push_back(p);   // 20261109 ZJH 这一件的时刻在这一班
    }
    return vec;   // 20261109 ZJH 交回
}

}   // namespace quartz::ui
