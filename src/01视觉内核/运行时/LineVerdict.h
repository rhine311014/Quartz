#pragma once
// 20261026 ZJH P2-e1 单机整线判定（设计 docs/superpowers/specs/2026-10-26-quartz-p2e-production-design.md 裁定 P2e-1..8）：
// 一件流过所有参与工位都 OK 才 OK。参与工位（检测工位 + 装配工位；位置 / 记录工位不单算；连续采集的不算）各来一条记录 = 一件：
// 记录带件号（≠ 0）按件号对齐，不带按「这个工位自开线以来第几条」对齐（交出去的结论标明按什么对的）。一段里只要有一条参与工位的记录
// 不带件号，这一段（到下次 reset）就全按计数——仿真相机带号、真相机不带的混搭，按件号永远凑不齐；在等的按件号的件换成计数键；全齐了判，
// 最早那件等了超过时限还没齐 → NG、点名缺哪几个（同主从的 PartAggregator 缺席判 NG）。已判过的那一件：没交过它的工位晚到的记录丢掉（计数），
// 交过它的工位又来同一个号 = 号复用（PLC 托盘位循环）：当新的一件。
// 线程：onRecord 在工位线程上（记录扇出链：不阻塞）；tick / reset / stopped 任意线程。一把锁护全部状态，回调在锁外调。
// 时刻由调用方给（主机单调时钟微秒）：用例不睡
#include "RunRecord.h"   // 20261026 ZJH 工位的记录

#include <QHash>
#include <QMutex>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>
#include <deque>
#include <functional>
#include <utility>

namespace quartz::vision {

class Solution;   // 20261026 ZJH 前置声明：参与工位从方案里挑

// 20261026 ZJH 一件的整线结论
struct LineVerdict {
    QString strKey;          // 20261026 ZJH 这一件的键（"P42" 按件号 / "C17" 按计数）
    quint64 nPartNo = 0;     // 20261026 ZJH 按件号时的件号
    quint64 nCount = 0;      // 20261026 ZJH 按计数时的第几件（1 起）
    bool bByCount = false;   // 20261026 ZJH 按计数对齐的（现场要知道：某工位漏一件后整体错位）
    bool bOk = false;        // 20261026 ZJH 全线 OK
    QStringList lstNotOk;    // 20261026 ZJH 判 NG 的工位（按参与工位的顺序）
    QStringList lstMissing;  // 20261026 ZJH 到时限还没来的工位
    quint64 nGeneration = 0;  // 20261026 ZJH 评审 I2：第几段（reset 一次加一）——界面丢掉上一段还排在路上的结论
};

// 20261026 ZJH 单机整线判定的汇集器
class LineVerdictHub {
public:
    using VerdictFn = std::function<void(const LineVerdict& v, quint64 nPass, quint64 nTotal)>;   // 20261026 ZJH 一件判完（交整线累计通过 / 总数）
    using ResetFn = std::function<void(const QStringList& lstStations, quint64 nGeneration)>;      // 20261026 ZJH 评审 I2：换了一段（参与工位、第几段）
    // 20261026 ZJH 换一组参与工位（装配 / 开线 / 单次运行时）：清掉在等的、计数与累计从头算、段号加一；回调在锁外交（界面据此重摆整线条）。
    // nTimeoutUs = 最早那件最多等多久
    void reset(const QStringList& lstStations, qint64 nTimeoutUs);
    // 20261026 ZJH 评审 I6：停线——在等的件作废、不判（停线之后定时器不再把半截的件判成 NG）；累计与已判的留着
    void stopped();
    QStringList stations() const;   // 20261026 ZJH 此刻的参与工位
    bool active() const;            // 20261026 ZJH 两个及以上参与工位才判（单工位的判定就是它自己）
    quint64 generation() const;     // 20261026 ZJH 此刻第几段
    void setVerdictFn(VerdictFn fn);   // 20261026 ZJH 收件回调（锁内拷、锁外调；任意线程上调到）
    void setResetFn(ResetFn fn);       // 20261026 ZJH 换段回调（同上）
    // 20261026 ZJH 交一条记录（工位线程）：不是参与工位的、诊断 / 只取帧的（不发布，到不了这里）不收
    void onRecord(const RunRecord& rec, qint64 nNowUs);
    // 20261026 ZJH 到点看一眼：最早那件超过时限还没齐的判 NG（界面 1 s 定时器推）
    void tick(qint64 nNowUs);
    quint64 passCount() const;       // 20261026 ZJH 整线通过的件数
    quint64 totalCount() const;      // 20261026 ZJH 整线判过的件数
    int pendingCount() const;        // 20261026 ZJH 在等的件数（用例看）
    quint64 lateCount() const;       // 20261026 ZJH 评审 I4：判过之后晚到、丢掉的记录条数（本段）
    quint64 duplicateCount() const;  // 20261026 ZJH 评审 I4：同一件同一工位第二条、丢掉的条数（本段）

private:
    // 20261026 ZJH 一件在等
    struct Pending {
        QString strKey;            // 20261026 ZJH 键
        quint64 nPartNo = 0;       // 20261026 ZJH 件号（按件号时）
        quint64 nCount = 0;        // 20261026 ZJH 第几件（按计数时）
        bool bByCount = false;     // 20261026 ZJH 按计数
        qint64 nFirstUs = 0;       // 20261026 ZJH 第一条记录到的时刻
        QHash<QString, bool> mapOk;   // 20261026 ZJH 已来的工位 → 判定
        QHash<QString, quint64> mapIdx;   // 20261026 ZJH 已来的工位 → 那条是它自开线以来第几条（改按计数时按它换键）
    };
    LineVerdict finishLocked(const Pending& p);   // 20261026 ZJH 判这一件（锁内；累计、记下已判）
    // 20261026 ZJH 本段改按计数（锁内）：按件号在等的件按各工位那条的序号换键、合并；换完就齐了的判掉放进 pOut
    void switchToCountLocked(QVector<LineVerdict>* pOut);
    mutable QMutex m_mutex;                 // 20261026 ZJH 护下面全部
    QStringList m_lstStations;              // 20261026 ZJH 参与工位（顺序 = 方案里的顺序）
    qint64 m_nTimeoutUs = 0;                // 20261026 ZJH 最早那件最多等多久
    quint64 m_nGeneration = 0;              // 20261026 ZJH 第几段
    QHash<QString, quint64> m_mapCount;     // 20261026 ZJH 工位 → 自开线以来来了几条（带不带件号都数：改按计数时前面的照样对得上）
    bool m_bByCount = false;                // 20261026 ZJH 本段按计数对齐：一旦有参与工位的记录不带件号就改、粘住到 reset（混着对不上：带号的永远等不到不带号的）
    std::deque<Pending> m_deqPending;       // 20261026 ZJH 在等的件（先来的在前）
    // 20261026 ZJH 判过的键 → （交过记录的工位, 第几次判这个键）：没交过的工位晚到 = 丢；交过的又来 = 号复用、当新的一件
    QHash<QString, std::pair<QSet<QString>, quint64>> m_mapClosed;
    std::deque<std::pair<QString, quint64>> m_deqClosed;   // 20261026 ZJH 判过的先后（键, 第几次）：只留最近 kMaxClosed 个，淘汰时核对是不是同一次
    quint64 m_nCloseSerial = 0;             // 20261026 ZJH 判键的流水号（同一个键复用后再判一次，淘汰旧那次时不误删新那次）
    VerdictFn m_fnVerdict;                  // 20261026 ZJH 收件回调
    ResetFn m_fnReset;                      // 20261026 ZJH 换段回调
    quint64 m_nPass = 0;                    // 20261026 ZJH 整线通过
    quint64 m_nTotal = 0;                   // 20261026 ZJH 整线判过
    quint64 m_nLate = 0;                    // 20261026 ZJH 晚到丢掉的（本段）
    quint64 m_nDuplicate = 0;               // 20261026 ZJH 同件重复丢掉的（本段）
    // 20261026 ZJH 在等的上限：再开一件时超了，最早那件当场判 NG（某工位一直不出记录时不攒内存）。改按计数那一下换键可能一时超过（不当场判，下一件开时收回）
    static constexpr int kMaxPending = 256;
    static constexpr int kMaxClosed = 512;  // 20261026 ZJH 记住的已判键个数
};

// 20261026 ZJH 方案里本机的参与工位（检测工位 + 装配工位；装配生成的位置 / 记录工位不算；从机执行的不算；连续采集的不算——
// 它的一条记录是一帧不是一件，新建的检测工位缺省连续采集、现场改成软 / 硬触发后才进整线判定）——方案顺序
QStringList lineVerdictStations(const Solution& sol);
// 20261026 ZJH 时限的口径：方案 extra 里写了 lineVerdictTimeoutMs（> 0）就用它（工位之间输送比 5 s 久的产线）；
// 没写 = max(kLineVerdictMinTimeoutMs, 参与工位里最长的等帧超时 × kLineVerdictTimeoutFactor)
inline constexpr qint64 kLineVerdictMinTimeoutMs = 5000;   // 20261026 ZJH 托底 5 s
inline constexpr qint64 kLineVerdictTimeoutFactor = 2;     // 20261026 ZJH 等帧超时的两倍
inline constexpr const char* kLineVerdictTimeoutKey = "lineVerdictTimeoutMs";   // 20261026 ZJH 方案 extra 里的键
// 20261026 ZJH 最早那件最多等多久（微秒）
qint64 lineVerdictTimeoutUs(const Solution& sol, const QStringList& lstStations);

}   // namespace quartz::vision
