#pragma once
// ============================================================================
// 20261109 ZJH CPK 统计 P1（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §4、§5）：右栏页签「CPK」的数据层。住在界面线程。
//   · 统计项与规格从方案现读（syncFromSolution：统计项变了的工位重查、只是规格变了当场重算）；
//   · 数据：启动 / 换方案 / 换配方（reload）时按范围从记录库**异步**回填（读库在后台线程，经组合根注入的 CpkFetchFn），
//     之后来一件加一件（接 SignalBridge::recordReady，同 SpcStore：接桥不接节流器，节流器会漏件）；不定时全量重查；
//   · 回填途中来的件先记下，回填回来之后接在库里那一份后面（库那一份只读到发请求那一刻）；
//   · 范围：最近 N 件（缺省 125）/ 今天（本地零点起）。窗口外的件随来随删。
// 中止的、没帧的那一轮不算一件（读库同口径：aborted = 0、has_frame = 1）。不含部件，QCoreApplication 下可测（TestCpk.cpp）
// 20261109 ZJH P2：
//   · 三类统计项一起取值：检查项从显示包的检查项、工具字段与对位结果从这一件随件落盘的数（RecordView::mapVals；库里 runs.vals）；
//   · 补 P1 的交界缺口（回填与来件几百毫秒内丢 / 重一两件）：一件按「墙钟时刻 + 运行序号」认（库里 ts_ms + run_seq = RecordView 的 nWallMs + nRunSeq）。
//     回填回来时窗口 = 库里那一份 ∪ 此刻窗口里库里没有的件（还在写库队列里没落盘的、没落库的——不丢），按时刻排好再按范围删；
//     之后来的件窗口里已有同一件（库里先读到了）就不再加（不重）。换方案 / 配方重查时窗口也不清空，同样按件合并。
//     没有墙钟的件（用例直接造的、老的发布方）认不了，照旧按收到那一刻记、不去重
// ============================================================================
#include "CpkShifts.h"   // 20261109 ZJH P3：班次（范围「本班」）
#include "CpkStats.h"
#include "RecordView.h"

#include <QHash>
#include <QMap>
#include <QObject>
#include <QPair>        // 20261109 ZJH P2：件的身份
#include <QSet>         // 20261109 ZJH P2：窗口里认得出的件
#include <QStringList>
#include <QTimer>
#include <functional>
#include <memory>

namespace quartz::vision {
class Solution;   // 20261109 ZJH 前向声明：方案（只读）
}

namespace quartz::ui {

class BackgroundIo;   // 20261109 ZJH 后台读库线程（模板制作/BackgroundIo.h）

// 20261109 ZJH 页签的统计范围
// 20261109 ZJH P3：加「本班」——此刻这一班开始以来（班次表见 setShifts；跨零点的夜班零点以后照样是同一班；此刻不在任何一班 = 窗口空）
struct CpkRange {
    enum class Kind { LastN, Today, Shift };   // 20261109 ZJH 最近 N 件 / 今天 / 本班
    Kind eKind = Kind::LastN;             // 20261109 ZJH 缺省最近 N 件
    int nLastN = kCpkDefaultLastN;        // 20261109 ZJH N（缺省 125）
    bool operator==(const CpkRange& o) const { return eKind == o.eKind && nLastN == o.nLastN; }   // 20261109 ZJH 逐项比
};

// 20261109 ZJH 页签表的一行
struct CpkRow {
    vision::CpkItem item;        // 20261109 ZJH 统计项（带工位）
    vision::CpkSpec spec;        // 20261109 ZJH 本配方的规格（没填 = 两侧不限）
    CpkResult result;            // 20261109 ZJH 这段数据的能力数字与状态
};

// 20261109 ZJH CPK 数据层
class CpkStore : public QObject {
    Q_OBJECT
public:
    explicit CpkStore(const vision::Solution& sol, QObject* pParent = nullptr);   // 20261109 ZJH 方案按引用读（组合根那一份，比本对象活得久）
    ~CpkStore() override;   // 20261109 ZJH 先停后台线程（收尾不再跑）

    void setFetchFn(CpkFetchFn fn);              // 20261109 ZJH 接上读库函数（接上即按范围重查一遍；空 = 只收运行时的件）
    void setRange(const CpkRange& range);        // 20261109 ZJH 换范围：窗口外的当场删、按新范围重查
    CpkRange range() const { return m_range; }   // 20261109 ZJH 此刻的范围
    void reload();                               // 20261109 ZJH 全部重查（启动 / 换方案 / 换配方）：按方案重建工位表、逐工位回填（P2：窗口不清空，回来时按件合并）
    void syncFromSolution();                     // 20261109 ZJH 方案里的统计项 / 规格改了（设置页、撤销）：统计项变了的工位重查，规格变了当场发 changed
    QVector<CpkRow> rows() const;                // 20261109 ZJH 现算的表（按工位先后、工位内按统计项先后）
    int stationCount() const { return static_cast<int>(m_lstOrder.size()); }   // 20261109 ZJH 有统计项的工位数（多于一个时页签加工位列）
    QVector<CpkSeenItem> seenItems(const QString& strStation) const { return m_mapSeen.value(strStation); }   // 20261109 ZJH 这个工位见过的检查项（库里 + 运行时）
    bool loading() const;                        // 20261109 ZJH 有工位在回填
    bool truncated() const;                      // 20261109 ZJH 有工位的回填被截断（超过上限）
    QString lastError() const;                   // 20261109 ZJH 回填出错的原因（第一个出错工位的；没有 = 空）
    bool idle() const;                           // 20261109 ZJH 后台没有活、没有排着的 changed（用例等它）
    QVector<double> valuesOf(const QString& strStation, const QString& strId) const;   // 20261109 ZJH 用例：某条统计项窗口里的值（先后）
    int partCount(const QString& strStation) const;   // 20261109 ZJH 用例：窗口里有几件
    QVector<quint64> partRunSeqs(const QString& strStation) const;   // 20261109 ZJH P2 用例：窗口里各件的运行序号（先后；核交界不丢不重）
    void setClockFn(std::function<qint64()> fn) { m_fnClock = std::move(fn); }   // 20261109 ZJH 墙钟毫秒（用例钉「今天」与件的时刻；缺省系统时钟）
    // ---- 20261109 ZJH CPK 统计 P3 ----
    const CpkFetchFn& fetchFn() const { return m_fnFetch; }   // 20261109 ZJH 读库函数（统计页查历史用同一个；空 = 库没开）
    void setShifts(const CpkShiftTable& shifts);              // 20261109 ZJH 换班次表（系统页改了）：范围是「本班」时按新表删窗口外的、重查
    const CpkShiftTable& shifts() const { return m_shifts; }  // 20261109 ZJH 此刻的班次表
    int currentShift() const;                                 // 20261109 ZJH 此刻（数据层的钟）属于哪一班（-1 = 不在任何一班）

public slots:
    void onRecord(const quartz::ui::RecordView& view);   // 20261109 ZJH 来一件：有统计项的工位加一件、记见过的检查项

signals:
    void changed();   // 20261109 ZJH 表该重画了（来件合并成约 200 ms 一次；改规格、回填回来当场发）

private:
    // 20261109 ZJH 一条统计项窗口里的值
    struct Series {
        QVector<double> vecValues;   // 20261109 ZJH 值（件的先后，件内按出现先后）
        QVector<quint64> vecPart;    // 20261109 ZJH 与值平行：属于第几件（站内单调序号）
    };
    // 20261109 ZJH P2：一件的身份（墙钟时刻 + 运行序号；库里 ts_ms + run_seq）
    using PartKey = QPair<qint64, quint64>;
    // 20261109 ZJH 一件（按统计项 id 收值：统计项在回填途中改了也对得上）
    struct LivePart {
        qint64 nTsMs = 0;                              // 20261109 ZJH 时刻
        quint64 nRunSeq = 0;                           // 20261109 ZJH P2：运行序号
        bool bKeyed = false;                           // 20261109 ZJH P2：认得出是哪一件（库里的、带墙钟的来件）——认得出才去重
        QHash<QString, QVector<double>> mapValues;     // 20261109 ZJH 统计项 id → 这一件里的值
    };
    // 20261109 ZJH P2：窗口里一件的身份（与值分开存：值按统计项成串，算能力时不必逐件拼）
    struct PartMeta {
        qint64 nTsMs = 0;       // 20261109 ZJH 时刻
        quint64 nRunSeq = 0;    // 20261109 ZJH 运行序号
        bool bKeyed = false;    // 20261109 ZJH 认得出
    };
    // 20261109 ZJH 一个工位
    struct StationData {
        QVector<vision::CpkItem> vecItems;    // 20261109 ZJH 这个工位的统计项
        QHash<QString, Series> mapSeries;     // 20261109 ZJH 统计项 id → 窗口里的值
        QVector<PartMeta> vecParts;           // 20261109 ZJH 窗口里各件的身份（第 k 个 = 第 nFirstPart + k 件）（P2：原来只记时刻）
        QSet<PartKey> setKeys;                // 20261109 ZJH P2：窗口里认得出的件（来件去重）
        quint64 nFirstPart = 0;               // 20261109 ZJH 窗口里第一件的序号
        quint64 nGen = 0;                     // 20261109 ZJH 回填代号（回来的结果代号对不上 = 作废）
        bool bLoading = false;                // 20261109 ZJH 正在回填
        bool bTruncated = false;              // 20261109 ZJH 上一次回填被截断
        QString strError;                     // 20261109 ZJH 上一次回填出错的原因
    };
    void syncStations(bool bRefetchAll);          // 20261109 ZJH P2：按方案重建工位表（syncFromSolution / reload 共用；bRefetchAll = 每个工位都重查一次）
    void issueFetch(const QString& strStation);   // 20261109 ZJH 给一个工位排一次回填（没有读库函数 = 什么都不排）
    void onFetched(const QString& strStation, quint64 nGen, const QVector<vision::CpkItem>& vecReqItems, const CpkFetchResult& res);   // 20261109 ZJH 回填回来（界面线程）
    void appendPart(StationData& d, const LivePart& part, bool bTrim);   // 20261109 ZJH 加一件（bTrim = 加完按范围删窗口外的）
    void trim(StationData& d) const;               // 20261109 ZJH 按范围删窗口外的件
    static QVector<LivePart> partsOf(const StationData& d);   // 20261109 ZJH P2：把窗口拆回逐件（回填合并用）
    static LivePart toLive(const QVector<vision::CpkItem>& vecItems, const QVector<QVector<double>>& vecValues, qint64 nTsMs);   // 20261109 ZJH 平行表换成按 id 收
    qint64 nowMs() const;                          // 20261109 ZJH 墙钟毫秒（假钟 / 系统钟）
    qint64 todayStartMs() const;                   // 20261109 ZJH 今天本地零点的墙钟毫秒
    qint64 windowStartMs() const;                  // 20261109 ZJH P3：按时刻的范围（今天 / 本班）窗口从哪一刻起（本班但不在班内 = 此刻之后：窗口空）
    void scheduleChanged();                        // 20261109 ZJH 排一次 changed（合并）

    const vision::Solution& m_sol;                 // 20261109 ZJH 方案（只读）
    CpkFetchFn m_fnFetch;                          // 20261109 ZJH 读库函数（空 = 不读库）
    CpkRange m_range;                              // 20261109 ZJH 统计范围
    QMap<QString, StationData> m_mapStations;      // 20261109 ZJH 工位名 → 数据（只收有统计项的工位）
    QStringList m_lstOrder;                        // 20261109 ZJH 有统计项的工位（方案里的先后）
    QHash<QString, QVector<CpkSeenItem>> m_mapSeen;   // 20261109 ZJH 工位 → 见过的检查项（不论有没有统计项都记：设置页添加时的候选）
    vision::CpkSpecMap m_specs;                    // 20261109 ZJH 此刻的规格表（比较「规格变没变」）
    std::function<qint64()> m_fnClock;             // 20261109 ZJH 假钟（空 = 系统钟）
    CpkShiftTable m_shifts = cpkDefaultShifts();   // 20261109 ZJH P3：班次表（组合根按系统页的设置给；缺省两班）
    QTimer m_changedTimer;                         // 20261109 ZJH 合并来件的 changed（单发 200 ms）
    std::unique_ptr<BackgroundIo> m_pIo;           // 20261109 ZJH 后台读库线程（最后声明 = 最先析构：收尾不再碰上面的成员）
};

}   // namespace quartz::ui
