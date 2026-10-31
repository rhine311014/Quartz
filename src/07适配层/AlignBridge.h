#pragma once
// ============================================================================
// 20261006 ZJH BetterVision 对位复刻 P1-6b：对位引擎状态 → 主线程的桥（计划 P1-6 第 3 条「AlignBridge，post* 投递主线程」）。
//
// 引擎的状态监听（align::AlignEngineStatusListener）在**引擎线程**上调（每条指令处理完、通信状态变化时；start / stop 时
// 在控制线程上各调一次），而界面对象只能在主线程碰。本类照 AlarmBridge / LinkBridge 的样板：postStatus 从任意线程调，
// 内部 QMetaObject::invokeMethod(Qt::QueuedConnection) 投递到主线程再发信号。与那两个桥有两处不同：
//   ① 合并投递：同一个工位在主线程来不及处理期间到的多份状态只留最新一份，一批只投递一次——引擎闭环里几毫秒一条，
//      主线程被导入 / 重装阻塞几秒时不攒几千个事件。被合并掉的「这条指令改了运行数据」用一个粘住的标志带过去，不丢。
//   ② 主线程缓存：每个工位最近一份状态留在主线程（只在主线程读写，不加锁）。组合根的 fnStatus 只读它与几个原子量，
//      界面每 500 ms / 1 s 取一次也不碰引擎的状态锁（计划 P1-6b「fnStatus 要便宜」）。
// 引擎改了运行数据（FOFS 改补偿、FSPC 切品种、FSSV 存品种、FCLB / FCCI 出标定，或当前品种号变了）时发 runtimeDataChanged：
// 组合根据此让开着的对位窗口只刷新品种页与标定页（不重建结构页、不冲掉攒着的结构改动），界面绝不在引擎线程上被碰。
// 线程：postStatus 任意线程；其余（find / workstations / retain / 信号）只在主线程。
// 生命周期：本对象必须比挂着监听的引擎活得久（组合根里声明在 AlignAssembler 之前）；投递出去还没执行的事件随本对象析构作废
//（Qt 按接收者清事件队列）。
// ============================================================================
#include "AlignEngineTypes.h"   // align::AlignEngineStatus：引擎状态快照（01 视觉内核，07 可以依赖 01）

#include <QDateTime>   // 最近一条指令的完成时刻
#include <QHash>       // 工位名 → 状态
#include <QObject>     // 信号
#include <QString>     // 工位名
#include <QStringList>  // 工位名表
#include <memory>      // 20261007 ZJH P2 收口 M2：品种动作回执
#include <mutex>       // 合并区的锁（只护几次哈希表操作）

namespace quartz::ui {

// 20261006 ZJH 一个 BV 工位最近一次的引擎状态（主线程缓存里的一项）
struct AlignBridgeEntry {
    align::AlignEngineStatus status;   // 20261006 ZJH 最近一份快照（引擎原样给的）
    QDateTime dtLastCommand;           // 20261006 ZJH 最近一条指令处理完的时刻（桥看到指令计数变化那一刻记；无效 = 开机后还没有）
    quint64 nSeq = 0;                  // 20261006 ZJH 主线程收到过几批（诊断与用例：0 = 从没收到）
};

class AlignBridge : public QObject {
    Q_OBJECT
public:
    explicit AlignBridge(QObject* pParent = nullptr);   // 20261006 ZJH 建在主线程（投递目标 = 本对象所在线程）
    ~AlignBridge() override;                             // 20261006 ZJH 缺省析构（没投出去的事件由 Qt 清掉）

    // 20261006 ZJH 任意线程（引擎的状态监听里调）：值拷贝 + 合并 + 需要时投递一次。只在一把短锁里做几次哈希表操作，不阻塞引擎
    void postStatus(const align::AlignEngineStatus& status);
    // 20261007 ZJH P2-5b 任意线程（引擎的 FCPI 监听里调，S-CMD-17 / UI-14）：投递到主线程发 displaySwitchRequested。每条都投、不合并——
    // 「同值不重复切」由界面判（AlignDisplaySwitch），引擎每条 FCPI 都发
    void postDisplaySwitch(const QString& strWorkstation, int nIndex);
    // 20261007 ZJH P2-5b 任意线程（引擎的 FPEP / FPCP 监听里调）：投递到主线程发 productOpRequested。按到达顺序逐条投递（清空 / 复制的先后有意义）。
    // nOp 是 align::AlignProductOp 的整数值（信号只带内建类型，不必注册元类型）
    void postProductOp(const QString& strWorkstation, int nOp, int nSrc, int nDst);
    // 20261007 ZJH P2 收口 M2：带回执的那一版（引擎监听里调）——回执按票号存进本对象，信号带票号；主线程处理完用 takeProductOpReceipt 取出并 complete。
    // 没人处理（主线程卡住 / 本对象先析构）时引擎按上限超时回失败
    void postProductOp(const QString& strWorkstation, const align::AlignProductOpEvent& ev);
    // 20261007 ZJH P2 收口 M2：主线程按票号取走回执（取过、票号 0 或不认识交回空指针）
    std::shared_ptr<align::AlignProductOpReceipt> takeProductOpReceipt(quint64 nTicket);

    // ---- 以下只在主线程 ----
    // 20261006 ZJH 某工位的缓存（没收到过返回空指针）。指针在回到事件循环之前有效（下一批到达或 retain 会改表）
    const AlignBridgeEntry* find(const QString& strWorkstation) const;
    QStringList workstations() const;                     // 20261006 ZJH 缓存里有哪些工位（按名排序）
    // 20261006 ZJH 只留这些工位的缓存（重装后删掉的工位不再显示旧状态）。评审 m10：合并区里还没 drain 的、指令计数也一并清掉——
    // 停旧引擎时报的最后一份状态在 retain 之后才 drain，不清就让删掉的工位复活。前提：停引擎是同步的（stop 收完线程才返回），
    // 被删工位的最后一次 postStatus 一定发生在重装调 retain 之前
    void retain(const QStringList& lstWorkstations);
    // 20261006 ZJH 这条指令会不会改本工位的运行数据（品种表 / 补偿 / 当前品种 / 标定）：FOFS、FSPC、FSSV、FCLB、FCCI
    static bool isDataCommand(const QString& strCmd);

signals:
    // 20261006 ZJH 主线程：这个工位有新状态了（每批每工位一次；组合根 / 用例看，界面是定时轮询 fnStatus 的）
    void statusUpdated(const QString& strWorkstation);
    // 20261006 ZJH 主线程：引擎改了这个工位的运行数据（见类头）。开着的对位窗口据此刷新品种页与标定页
    void runtimeDataChanged(const QString& strWorkstation);
    // 20261007 ZJH P2-5b 主线程：PLC 的 FCPI 要切显示工位（nIndex = P1 原值：0 全部，k 第 k 个工位）
    void displaySwitchRequested(const QString& strWorkstation, int nIndex);
    // 20261007 ZJH P2-5b 主线程：PLC 的 FPEP / FPCP 清空 / 复制了品种，定位模板要跟着（nOp = AlignProductOp 整数值）。
    // 20261007 ZJH P2 收口 M2：nTicket = 回执票号（0 = 没有回执），槽处理完用 takeProductOpReceipt(nTicket) 取回执并 complete
    void productOpRequested(const QString& strWorkstation, int nOp, int nSrc, int nDst, quint64 nTicket);

private:
    // 20261006 ZJH 合并区里一个工位攒着的东西
    struct Pending {
        align::AlignEngineStatus status;   // 20261006 ZJH 最新一份（旧的被覆盖）
        bool bNewCommand = false;          // 20261006 ZJH 这一批里处理完过新指令（粘住：被覆盖的那几份里有过也算）
        bool bDataChanged = false;         // 20261006 ZJH 这一批里有改运行数据的指令（粘住，同上）
        QDateTime dtCommand;               // 20261006 ZJH 最近一条新指令被桥看到的时刻
    };

    void drain();   // 20261006 ZJH 主线程：把合并区整个换出来，并进缓存并发信号

    mutable std::mutex m_mutexPending;              // 20261006 ZJH 护下面三项（引擎线程与主线程都碰）
    QHash<QString, Pending> m_mapPending;           // 20261006 ZJH 合并区：工位名 → 攒着的状态
    QHash<QString, quint64> m_mapSeenCount;         // 20261006 ZJH 每个工位上一次看到的指令计数（判「有没有处理完新指令」）
    bool m_bDrainQueued = false;                    // 20261006 ZJH 已经投递过一次 drain、还没执行（再来的只并进合并区）
    QHash<QString, AlignBridgeEntry> m_mapLatest;   // 20261006 ZJH 主线程缓存：工位名 → 最近状态（只在主线程读写，不加锁）
    // 20261007 ZJH P2 收口 M2：品种动作回执（票号 → 回执；引擎线程存、主线程取，护在 m_mutexPending 下）
    QHash<quint64, std::shared_ptr<align::AlignProductOpReceipt>> m_mapReceipts;
    quint64 m_nTicketSeq = 0;                       // 20261007 ZJH 票号（单调递增，m_mutexPending 下）
};

}  // namespace quartz::ui
