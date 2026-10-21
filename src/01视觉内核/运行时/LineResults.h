#pragma once
// 20261015 ZJH Q13d-T2 产线结果汇集器（设计 docs/superpowers/specs/2026-10-15-quartz-q13d-single-job-results-design.md R1、R6、R7）。
// 把工位线程发布的记录归成「作业的结果」：单次运行一单一条（各参与工位的值并成一条），连续运行参与工位每出一条记录就是一条结果。
// 每条结果分一个进程内递增的结果号（从 1 起，0 = 还没有，重启归零），值按「结果区清单」排（全方案本机工位、核对没问题的开放结果）。
// 结果交给收件人（产线控制块的收件箱：共享所有权、这里只弱持有——收件人先没了，晚到的结果直接跳过）；单次运行出了结果另经回调告诉运行时。
// 线程：onRecord 在工位线程上（与界面桥、主从同一条扇出链：不阻塞、不写 PLC）；其余任意线程。一把锁护全部状态，回调与收件人都在锁外调
#include "ExposeTypes.h"   // 20261015 ZJH 开放项与值
#include "RunRecord.h"     // 20261015 ZJH 工位的记录

#include <QHash>
#include <QMutex>
#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>
#include <memory>
#include <vector>

namespace quartz::vision {   // 20261015 ZJH 视觉内核命名空间

class Solution;       // 20261015 ZJH 前置声明：resultLayoutOf 只用引用
class ToolRegistry;   // 20261015 ZJH 前置声明：同上

// 20261015 ZJH 结果状态（MERLIC gMV_ResultState 的取值；2「正在处理」Quartz 交出去的结果里不出现）
enum class LineResultState : quint16 {
    None = 0,         // 20261015 ZJH 没有结果（结果区还没写过）
    Completed = 1,    // 20261015 ZJH 已完成（判定 OK / NG 都算完成）
    Processing = 2,   // 20261015 ZJH 正在处理（保留：照 MERLIC 的取值表，不出现）
    Aborted = 3,      // 20261015 ZJH 已中止（中止命令、工位跑到一半被停）
    Failed = 4,       // 20261015 ZJH 失败（等帧超时、作业超时：有参与工位没出记录）
};
// 20261015 ZJH 结果状态的中文原文（日志用，不翻译）
QString lineResultStateName(LineResultState eState);

// 20261015 ZJH 判定字（Quartz 多给的：PLC 不用另开放判定节点就能分 OK / NG）
namespace linejudge {
inline constexpr quint16 kUnknown = 0;   // 20261015 ZJH 不知道（失败、中止）
inline constexpr quint16 kOk = 1;        // 20261015 ZJH OK
inline constexpr quint16 kNg = 2;        // 20261015 ZJH NG
}   // namespace linejudge

// 20261020 ZJH Q15a（R7，照 MERLIC MEAS_ID / PART_ID）：作业的标签——启动 / 单次运行命令带来的测量号与零件号，原样随这个作业的每条结果走
struct LineJobTag {
    QString strMeasId;   // 20261020 ZJH 测量号（空 = 没带）
    QString strPartId;   // 20261020 ZJH 零件号（空 = 没带）
};

// 20261020 ZJH Q15f-P1（设计 docs/superpowers/specs/2026-10-20-quartz-q15f-save-results-design.md R1，取舍 F-a / F-b / F-l）：一条结果的每件计时
// （照 MERLIC 的 processingTimes：执行起止、采集耗时、处理耗时）。起止是墙钟（UTC 毫秒）；两个耗时按整数微秒存（Q15f 评审 A-M3：
// 合并时整数累加，写 JSON 时才除 1000，不出 90.30000000000001 这种浮点尾巴）。恒有：结束 = 这条结果的出结果墙钟（Timestamp）
struct LineTiming {
    bool   bValid = false;    // 20261020 ZJH 有没有计时（没有帧的超时记录、单次运行一个带帧的工位都没到 = 没有）
    qint64 nStartMs = 0;      // 20261020 ZJH 执行开始：连续运行 = 帧到达那一刻；单次运行 = 作业开始（MERLIC 的口径，取舍 F-l）
    qint64 nEndMs = 0;        // 20261020 ZJH 执行结束 = 出结果那一刻（中止 / 超时补的那一条 = 中止那一刻）
    qint64 nAcqUs = 0;        // 20261020 ZJH 采集耗时（微秒）：执行跨度里不在流程里的时间（连续运行 = 帧到了排队等处理 + 收尾；单次运行另含触发、曝光、传输）
    qint64 nProcUs = 0;       // 20261020 ZJH 处理耗时（微秒）：流程总耗时（单次运行并多个工位 = 求和，取舍 F-b）
};

// 20261020 ZJH Q15f-P1：一条工位记录的计时。nNowMs = 交到汇集器那一刻的墙钟（= 结束）；帧到达 → 跑完的跨度按同一单调钟相减，
// 不可信（帧时刻没有、倒退、比流程耗时还短、超过 1 小时）时按流程耗时算。开始 = 工位线程跑完时盖的墙钟（rec.nWallMs；没有 / 不可信用 nNowMs）− 跨度
// （评审 A-M4：不让发布链的耗时把开始推后）；交到汇集器之前那一段算进采集耗时。没有帧、流程耗时超过 1 小时、开始不是正数 = 没有计时
LineTiming timingOfRecord(const RunRecord& rec, qint64 nNowMs);
// 20261020 ZJH Q15f-P1：单次运行并多个工位的计时：开始取最早、结束取最晚、处理求和、采集 = max(0, 跨度 − 处理)；只有一个有效的原样交回；全无效 = 没有
LineTiming mergeTimings(const QVector<LineTiming>& vecTimings);
// 20261020 ZJH Q15f 评审 B-I1 / B-I2（取舍 F-l）：单次运行的口径——结束拉到出结果那一刻 nResultMs（中止 / 超时补的那条 = 中止那一刻），
// 开始提前到作业开始 nJobStartMs（照 MERLIC：单次运行的执行从作业开始算，采集耗时含触发、曝光、传输）；延长的部分都算进采集耗时。没有计时原样交回
LineTiming singleJobTiming(const LineTiming& merged, qint64 nJobStartMs, qint64 nResultMs);

// 20261015 ZJH 一条结果
struct LineResultRecord {
    quint32         nResultId = 0;                    // 20261015 ZJH 结果号（进程内从 1 起递增）
    quint32         nJobId = 0;                       // 20261015 ZJH 作业号
    qint32          nRecipeNo = 0;                    // 20261015 ZJH 作业开始时的配方号（0 = 不在方案库里 / 不知道）
    LineResultState eState = LineResultState::None;   // 20261015 ZJH 结果状态
    quint16         nJudge = linejudge::kUnknown;     // 20261015 ZJH 判定字
    QString         strStation;                       // 20261015 ZJH 连续运行：出这条的工位；单次运行：空（并了几个工位）
    qint64          nWallMs = 0;                      // 20261015 ZJH 出结果那一刻的墙钟（UTC 毫秒）
    QVector<ExposedValue> vecValues;                  // 20261015 ZJH 按结果区清单的顺序（名字、类型、位号、值、标志；这条没算到的项标志 0）
    QString         strMeasId;                        // 20261020 ZJH Q15a：作业带的测量号（空 = 没带）
    QString         strPartId;                        // 20261020 ZJH Q15a：作业带的零件号
    qint64          nJobStartMs = 0;                 // 20261020 ZJH Q15a：作业开始那一刻的墙钟（UTC 毫秒；作业级：连续运行里每条都是这一段的起点；MERLIC 每次迭代的 EXEC_START / END 与耗时留给 Q15f）
    LineTiming      timing;                          // 20261020 ZJH Q15f-P1：这一件的计时（每次迭代的执行起止与耗时；没有 = bValid 假）
};

// 20261015 ZJH 收件人（产线控制块的收件箱实现它）。deliver 在任意线程上调（工位线程、调 abortSingle 的线程）：必须线程安全、不得阻塞
// 20261015 ZJH Q13d 评审 A-I1：deliver 在汇集器的锁里调（分号与进箱不被插队）——实现里不得回调汇集器、不得拿会反过来等汇集器的锁
class LineResultInbox {
public:
    virtual ~LineResultInbox() = default;                       // 20261015 ZJH 多态析构
    virtual void deliver(const LineResultRecord& rec) = 0;      // 20261015 ZJH 收一条结果
};

// 20261015 ZJH 产线结果汇集器：把工位记录归成作业结果、分结果号、投给收件人
class LineResultHub {
public:
    // 20261015 ZJH 单次运行出了结果（齐了、中止或超时补的那一条）。在工位线程或调 abortSingle 的线程上调：不得阻塞，接收方自己投回界面线程
    using SingleDoneFn = std::function<void(const LineResultRecord& rec)>;

    void setLayout(const QVector<ExposeItem>& vecLayout);   // 20261015 ZJH 换结果区清单（装配完、开放标记改了之后；下一条结果起按它排）
    QVector<ExposeItem> layout() const;                     // 20261015 ZJH 此刻的结果区清单
    // 20261015 ZJH Q13d-T6：清单换了之后调（锁外、在调 setLayout 的线程上；产线控制服务据此核预留够不够）。空 = 不调
    void setLayoutListener(std::function<void()> fn);
    // 20261020 ZJH Q15g-P1（设计 2026-10-20-quartz-q15g-opcua-design R1）：再挂一个清单监听（与上面那个并存；通讯宿主用），返回令牌；
    // 摘用 removeLayoutListener。调用时机同上（锁外、调 setLayout 的线程上）：监听里不得阻塞，可以回头调 layout()
    int  addLayoutListener(std::function<void()> fn);
    void removeLayoutListener(int nToken);
    int  layoutListenerCount() const;   // 20261020 ZJH Q15g 评审 A-I6：挂着几个（不含 setLayoutListener 那个）
    void addInbox(const std::shared_ptr<LineResultInbox>& pInbox);   // 20261015 ZJH 加一个收件人（弱持有；同一个加两次只记一次）
    void setSingleDone(SingleDoneFn fn);                    // 20261015 ZJH 单次运行的完成回调

    // 20261015 ZJH 开一个单次作业：参与的工位（各要一条记录）、作业号、配方号。之前的作业（连续的或没出结果的单次）作废
    void beginSingle(quint32 nJobId, qint32 nRecipeNo, const QStringList& lstParticipants, const LineJobTag& tag = LineJobTag());   // 20261020 ZJH Q15a：带作业标签
    // 20261015 ZJH 开一个连续作业：参与工位每出一条记录就是一条结果
    void beginContinuous(quint32 nJobId, qint32 nRecipeNo, const QStringList& lstParticipants, const LineJobTag& tag = LineJobTag());   // 20261020 ZJH Q15a：带作业标签
    // 20261015 ZJH 结束当前作业（不出结果：单次没齐就结束 = 作废，调用方要出结果先调 abortSingle）
    void endJob();
    // 20261015 ZJH 单次作业还没齐：按已到的工位并一条（没到的工位算 eState），出结果、调完成回调；返回真。没有在等的单次返回假
    bool abortSingle(LineResultState eState);
    // 20261015 ZJH 工位线程：一条记录（不是参与工位、没有作业、单次里这个工位已到过：不管）
    void onRecord(const RunRecord& rec);

    quint32 lastResultId() const;    // 20261015 ZJH 最近一条结果的号（0 = 还没有）
    quint32 runningJobId() const;    // 20261015 ZJH 此刻的作业号（没有作业 = 0）
    LineJobTag runningJobTag() const;   // 20261020 ZJH Q15a：此刻作业的标签（没有作业 = 空；通讯插件的 JobStarted 事件带它）
    bool    singlePending() const;   // 20261015 ZJH 有单次作业在等记录
    // 20261015 ZJH Q13d 评审 A-M1：最近一单单次运行出的结果（号与状态；还没有 = 0 / None）。abortSingle 返回假（这一单刚好已经并好）时，
    // 运行时按它收尾与审计——不再把「已完成」写成「失败 / 已中止」
    LineResultState lastSingle(quint32* pResultId) const;

private:
    enum class JobKind { None, Single, Continuous };   // 20261015 ZJH 当前作业的种类
    // 20261015 ZJH 单次作业里一个工位交来的那一条
    struct Arrived {
        LineResultState eState = LineResultState::Completed;   // 20261015 ZJH 这一条的状态
        bool            bOk = false;                          // 20261015 ZJH 工位判定
        QVector<ExposedValue> vecValues;                      // 20261015 ZJH 记录里的开放结果值
        LineTiming      timing;                               // 20261020 ZJH Q15f-P1：这个工位这一件的计时（并的时候合起来）
        bool            bMissed = false;                      // 20261021 ZJH HC13-P3：这一条是漏检记录（硬触发丢帧）——并出来的判定按 NG
    };
    // 20261015 ZJH 按清单排值（调用方持锁）：mapStations = 工位 → 它交来的值；不在里面的工位的项标志 0
    QVector<ExposedValue> arrangeLocked(const QHash<QString, QVector<ExposedValue>>& mapStations) const;
    // 20261015 ZJH 并单次作业（调用方持锁）：缺席的工位按 eMissing 算
    // 20261020 ZJH Q15f 评审 A-M1 / A-M2：nNowMs = 调用方在锁里取的墙钟（出结果那一刻；号序即时序）
    LineResultRecord mergeSingleLocked(LineResultState eMissing, qint64 nNowMs);
    void deliverLocked(const LineResultRecord& rec);      // 20261015 ZJH Q13d 评审 A-I1：持锁投收件箱（分号与进箱同一把锁）
    void notifySingleDone(const LineResultRecord& rec);   // 20261015 ZJH 锁外调单次完成回调

    mutable QMutex             m_mutex;                    // 20261015 ZJH 护下面全部
    QVector<ExposeItem>        m_vecLayout;                // 20261015 ZJH 结果区清单
    std::vector<std::weak_ptr<LineResultInbox>> m_vecInboxes;   // 20261015 ZJH 收件人（弱持有）
    SingleDoneFn               m_fnSingleDone;             // 20261015 ZJH 单次完成回调
    std::function<void()>      m_fnLayoutListener;         // 20261015 ZJH Q13d-T6：清单换了的监听
    std::vector<std::pair<int, std::function<void()>>> m_vecLayoutListeners;   // 20261020 ZJH Q15g-P1：其余监听（令牌, 回调）
    int                        m_nNextLayoutToken = 1;     // 20261020 ZJH Q15g-P1：下一个令牌
    JobKind                    m_eKind = JobKind::None;    // 20261015 ZJH 当前作业种类
    quint32                    m_nJobId = 0;               // 20261015 ZJH 当前作业号
    qint32                     m_nRecipeNo = 0;            // 20261015 ZJH 当前作业的配方号
    QStringList                m_lstParticipants;          // 20261015 ZJH 参与工位
    LineJobTag                 m_tag;                      // 20261020 ZJH Q15a：当前作业的标签
    qint64                     m_nJobStartMs = 0;         // 20261020 ZJH Q15a：当前作业开始的墙钟
    QHash<QString, Arrived>    m_mapArrived;               // 20261015 ZJH 单次作业里已到的工位
    quint32                    m_nLastResultId = 0;        // 20261015 ZJH 最近一条结果的号
    quint32                    m_nLastSingleId = 0;        // 20261015 ZJH Q13d 评审 A-M1：最近一单单次结果的号
    LineResultState            m_eLastSingle = LineResultState::None;   // 20261015 ZJH Q13d 评审 A-M1：它的状态
};

// 20261015 ZJH 结果区清单（R7）：全方案本机工位的开放结果，去掉核对有问题的（撞名、撞位、引用不在、类型对不上……手改文件、删节点再撤销留下的）。
// pDropped 非空时收被去掉的项与原因（「名字：原因」，组合根报警）
QVector<ExposeItem> resultLayoutOf(const Solution& sol, const ToolRegistry& registry, QStringList* pDropped);

}   // namespace quartz::vision
