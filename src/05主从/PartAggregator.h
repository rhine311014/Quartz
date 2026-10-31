#pragma once
// 20260913 ZJH HC6-T1：件号汇总（架构文档 §8.6 的 PartAggregator）。
//
// 把「同一个工件在各工位的结果凑齐、出一个全线判定」这件事落下来。主从架构里这是主机的职责，
// 而**单机多工位现在就缺它**：nPartNo 从 Frame 一路传到 RunRecord 就没人管了，
// 每个工位各自发布各自的判定，没有任何地方回答「这一件整体合不合格」——
// 一条三工位的线，现在只能让 PLC 自己去凑三条消息。
//
// 本类**不含一行网络代码**：输入是 RunRecord，输出是全线判定。单机直接用；将来主从，
// 主机把从机上报的 RunRecord 喂进同一个对象即可——这正是架构文档「单机是主从的特例」那句话的落法。
//
// 也是**卷材的前身**：卷材没有「件」只有沿卷长的「段」。聚合键将来从件号推广成段序号时，
// 要改的只是键怎么算，凑齐与超时的逻辑一个字不用动。所以下面把键叫 nPartKey 而不是 nPartNo，
// 且本类**不解释它的含义**。
#include "RunRecord.h"
#include <QHash>
#include <QList>
#include <QSet>
#include <QMutex>
#include <QString>
#include <QStringList>
#include <QtGlobal>
#include <functional>

namespace quartz::link {

// ======================= 用户决策（架构文档 §16 第 4 条，已回填） =======================
// 20260913 ZJH 决策正文（HC6 设计 §2.1，用户 2026-09-13 当面确认「判不合格」）：
// 缺席工位一律**按不合格处理**，即下面的缺省 `MissingIsNg`。
//
// 理由：一个工件某个工位**没有给出结论**，就不能说它是好的。现场会让工位缺席的原因
// （相机没触发到这一件 / 工位太慢超了窗口 / 工位线程挂了 / 工位被停用但方案里还留着 /
// 件号在那一站没对上）里，没有任何一条能证明「这一件在那道工序是好的」。
// 放行等于让一个在该道工序**未经检测**的件流到下一道，而客户拿到手时没人知道它漏检过。
// 检测机的默认立场应当是「没被证明合格 = 不合格」。
//
// 原文三个选项里「**等**」不成立：它等价于无限超时，产线会卡住，所以真正的选择只有后两个。
//
// 代价（写在 HC6 设计 §7 的风险表里）：某工位只是没配好时，会表现为整线大批判 NG，
// 现场容易误以为产品坏了。所以判定里带 `lstMissing` **点名是哪个工位没到**——
// 报文要让人一眼分得清「没检」与「检出不合格」，这两件事绝不能混成同一个红灯。
//
// `MissingIsIgnored` 保留为**配置项**（某工位临时停用但不想改方案），**不是缺省**。
// ========================================================================================
enum class MissingPolicy {
    // 一个工件某个工位**没有给出结论**，就不能说它是好的。检测机的默认立场应当是
    // 「没被证明合格 = 不合格」——放行等于让一个未经检测的件流到下一道
    MissingIsNg,
    // 留给「某工位临时停用但不想改方案」这类现场操作：全线判定只看已到的那些工位
    MissingIsIgnored,
};

// 20261031 ZJH 一件的全线判定，经回调交给下游
struct PartVerdict {
    quint64     nPartKey  = 0;      // 件号；卷材时是段序号。本类不解释它的含义
    bool        bOk       = false;  // 全线判定
    bool        bTimedOut = false;  // 是凑齐出的，还是超时（或被淘汰）出的
    QStringList lstMissing;         // 没到的工位，按配置顺序；凑齐时为空
    QStringList lstNotOk;           // 判不合格的工位
    int         nReported = 0;      // 到了几个工位
    int         nExpected = 0;      // 该到几个
    qint64      nSpanUs   = 0;      // 第一条到出判定的跨度（20261029 ZJH 审核 S4：两端都是主机时钟，不再混从机时钟）
};

// 20261031 ZJH 件号汇总：按件号把各工位的结果凑齐，凑齐或超时时出一个全线判定
class PartAggregator {
public:
    // 20261031 ZJH 汇总参数
    struct Config {
        QStringList   lstStations;                          // 参与汇总的工位，顺序即报告顺序
        int           nTimeoutMs  = 2000;                   // 汇总窗口（架构文档 §8.6 的缺省）
        MissingPolicy missing     = MissingPolicy::MissingIsNg;  // 20261031 ZJH 缺席工位按什么处理，缺省判不合格
        // 20260913 ZJH 待汇总件数上界。一个工位卡死之后它那一路的件永远凑不齐，
        // 无界的话内存就一直涨——与本项目其它每一跳一样，这里也必须有界
        int           nMaxPending = 256;
    };

    // 20261031 ZJH 汇总的累计计数，排查用
    struct Stats {
        quint64 nParts     = 0;   // 见过多少个不同的件
        quint64 nComplete  = 0;   // 凑齐出的判定
        quint64 nTimedOut  = 0;   // 超时出的判定
        quint64 nLate      = 0;   // 判定发出之后才到的记录——迟到率高说明窗口配短了
        quint64 nEvicted   = 0;   // 因为待汇总表满而被提前结算的件
        quint64 nNoPartNo  = 0;   // 件号为 0（未知）的记录，不进汇总
        int     nPeakPending = 0;  // 20261031 ZJH 待汇总件数出现过的最大值
    };

    using VerdictFn = std::function<void(const PartVerdict&)>;  // 20261031 ZJH 判定回调的类型，在锁外被调

    explicit PartAggregator(const Config& cfg);                 // 20261031 ZJH cfg 是汇总参数，不合理的值在构造时夹回

    // 20260913 ZJH 喂一条工位记录。**任意线程可调**（各工位线程都会调）。
    // 凑齐时就地出判定（在调用线程上回调）
    // 20261029 ZJH 审核 S4：nArrivedUs = 这条记录交进汇总的时刻，**必须与 tick() 用同一个时钟**（主机的 foundation::nowUs()）。
    // 超时、跨度、淘汰最旧都按它算，不看 rec.nDoneTsUs——远程记录的 nDoneTsUs 是从机自己的单调时钟，
    // 两台机开机时刻不同，差值可以是任意数：原来拿它当第一条到达时刻，从机开机晚则下一拍就超时判 NG，开机早则永不超时
    void submit(const vision::RunRecord& rec, qint64 nArrivedUs);   // 20261029 ZJH 审核 S4：到达时刻由调用方按主机时钟给

    // 20260913 ZJH 推进时钟，出超时判定。由调用方按节拍调（无头循环 / 界面定时器 / 将来的主机主循环）。
    // **本类不自己起线程**：再起一条就多一处生命周期与停机顺序要管，而调用方本来就有节拍；
    // 把时间作为入参还顺带让超时行为**完全可测**——用例不必真睡两秒
    void tick(qint64 nNowUs);

    void  setVerdictSink(VerdictFn fn);  // 20261031 ZJH 记下判定回调，任意线程可调
    Stats stats() const;                 // 20261031 ZJH 计数的快照，加锁读
    int   pendingCount() const;          // 20261031 ZJH 当前还在等齐的件数

private:
    // 20261031 ZJH 一件还在等齐时的状态
    struct Pending {
        qint64                  nFirstUs = 0;      // 第一条到的时刻，超时与跨度都从它算（20261029 ZJH 审核 S4：主机时钟上的到达时刻，与 tick 同一个时钟）
        QHash<QString, bool>    mapOk;             // 工位 → 它的判定
    };
    // 20260913 ZJH 出判定并把这一件从待汇总表里摘掉。调用方必须已持锁；回调在**锁外**发
    // （回调里可能回头调 submit，持锁发就是自锁）
    PartVerdict settleLocked(quint64 nPartKey, Pending& p, bool bTimedOut, qint64 nNowUs);
    // 20260913 ZJH 把刚结算的件号记进定长环，供认「迟到」用。调用方必须已持锁
    void        noteSettledLocked(quint64 nPartKey);

    Config             m_cfg;  // 20261031 ZJH 汇总参数，构造时已夹过一次
    mutable QMutex     m_mutex;  // 20261031 ZJH 护下面全部状态，const 查询也要加锁所以是 mutable
    QHash<quint64, Pending> m_mapPending;  // 20261031 ZJH 件号到它的等齐状态
    Stats              m_stats;            // 20261031 ZJH 累计计数
    VerdictFn          m_sink;             // 20261031 ZJH 判定回调
    // 20260913 ZJH 「刚结算过」的定长环：认迟到只需要最近这些件。记住全部历史件号会无界增长，
    // 而那正是本类到处都在避免的事。环长 = 待汇总上界的两倍，理由见 .cpp 的 noteSettledLocked
    QSet<quint64>      m_setRecentlySettled;
    QList<quint64>     m_vecSettledOrder;  // 20261031 ZJH 刚结算件号的先后次序，环满时从最旧的删
};

}
