#pragma once
// 20261018 ZJH Q13e-T2 IO 控制线（设计 docs/superpowers/specs/2026-10-18-quartz-q13e-io-control-design.md R2、R3、R7；参考文档 docs/reference/line-io.md）。
// PLC 经几根数字 I/O 线控制整条产线，照 MERLIC 26.03 数字 I/O 插件：单次运行（电平：按住就一单接一单）、准备配方（上升沿，那一拍读号位）；
// Quartz 多给复位、启动 / 停止连续运行（上升沿）。输出 Ready / Error（必配）与 ResultState / OK / Result0…n / 忙 / 运行中（可选）。
// 自己一条线程按周期读电平（可设去抖；不用沿回调——设备的沿处理器只有一个槽）；命令经执行器交出去（组合根投回界面线程给产线运行时），
// 一次只有一条在途。结果来自汇集器的收件箱（工位线程投），产线状态由界面线程推。输出变了才写，写序：结果线 → ResultState / OK → Error →
// 忙 / 运行中 → Ready（PLC 看到 Ready 回 1 时结果一定写好了；这一拍前面有写失败就不把 Ready 拉高）。
// 借一台已开的 IoDevice（组合根保证它比本类活得久）；本类不认识产线运行时
#include "IoDevice.h"      // 20261018 ZJH IO 设备（读输入、写输出）
#include "LineResults.h"   // 20261018 ZJH 结果收件箱、结果记录
#include "LineTypes.h"     // 20261018 ZJH 命令、参数、结果

#include <QElapsedTimer>   // 20261018 ZJH 缺省毫秒时钟（去抖、Ready 拉低期）
#include <QHash>           // 20261018 ZJH 写成了的输出表（线号 → 值）
#include <QMutex>          // 20261018 ZJH 跨线程状态、结果交接箱的锁
#include <QString>         // 20261018 ZJH 失败原因
#include <QVector>         // 20261018 ZJH 号位、结果线

#include <atomic>       // 20261018 ZJH 停止旗与几个跨线程镜像
#include <functional>   // 20261018 ZJH 执行器、失败通知、时钟回调
#include <memory>       // 20261018 ZJH 交接箱与收件箱的共享所有权
#include <thread>       // 20261018 ZJH 轮询线程

namespace quartz::vision {   // 20261018 ZJH 视觉内核命名空间

// 20261018 ZJH 各信号接在哪根线上（线号从 0 起；-1 = 不接）
struct LineIoMap {
    // ---- 输入 ----
    int          nStartSingleJob = -1;    // 20261018 ZJH 单次运行（电平：为 1 且 Ready 就来一单）
    int          nPrepareRecipe = -1;     // 20261018 ZJH 准备配方（上升沿：那一拍读号位）
    QVector<int> vecRecipeBits;           // 20261018 ZJH 配方号位（Bit0 在前、最多 8 位；号 = 位值）
    int          nReset = -1;             // 20261018 ZJH 复位（上升沿，Quartz 多给的）
    int          nStartContinuous = -1;   // 20261018 ZJH 启动连续运行（上升沿，Quartz 多给的）
    int          nStop = -1;              // 20261018 ZJH 停止（上升沿，Quartz 多给的）
    // ---- 输出 ----
    int          nReady = -1;             // 20261018 ZJH Ready（必配）
    int          nError = -1;             // 20261018 ZJH Error（必配）
    int          nResultState = -1;       // 20261018 ZJH ResultState：最近一条结果已完成
    int          nOk = -1;                // 20261018 ZJH OK：最近一条结果已完成且判定 OK（Quartz 多给的）
    QVector<int> vecResults;              // 20261018 ZJH Result0…n：第 n 根 = 结果区清单里 BOOL 第 n 位
    int          nBusy = -1;              // 20261018 ZJH 忙：有命令在途或在拉低期（Quartz 多给的）
    int          nRunning = -1;           // 20261018 ZJH 运行中：连续运行或单次运行中（Quartz 多给的）
};

// 20261018 ZJH 时间参数
struct LineIoOptions {
    int nPollMs = 10;       // 20261018 ZJH 读输入的周期（钳到 [2, 1000]）
    int nDebounceMs = 0;    // 20261018 ZJH 输入稳定多久才算（钳到 [0, 1000]；0 = 读到就算）
    int nReadyLowMs = 50;   // 20261018 ZJH 受理一条命令之后 Ready 至少拉低多久（钳到 [0, 5000]）
};

// 20261018 ZJH 产线此刻的状态（界面线程在运行时 stateChanged 时推进来）
struct LineIoStatus {
    bool bReady = false;         // 20261018 ZJH 运行时的就绪位（就绪、不忙、没被接管）
    bool bError = false;         // 20261018 ZJH 出错态
    bool bRunning = false;       // 20261018 ZJH 连续运行或单次运行中
    bool bSingle = false;        // 20261018 ZJH 单次运行中（进单次运行那一拍清 ResultState / OK：这一单还在处理）
    bool bClearResults = true;   // 20261018 ZJH 接管、停机、未装配、启动中：结果线、ResultState、OK 清零（缺省 = 清：没推过状态时不留结果）
    quint32 nJobId = 0;          // 20261018 ZJH Q13e 评审 A-M5：运行中的作业号（没有 = 0）——单次运行里作业号变了也算新的一单
};

// 20261018 ZJH Q13e 评审 B-I6：产线此刻的事实 → 控制线要的状态（纯函数：服务推状态时调，用例逐个状态核）。
// eState 产线状态；nStatusBits 运行时的状态位（就绪位已含「不忙、没接管」）；bTakenOver 界面接管着；nJobId 运行中的作业号
LineIoStatus lineIoStatusOf(LineState eState, quint16 nStatusBits, bool bTakenOver, quint32 nJobId);

// 20261018 ZJH IO 控制线本体：轮询线程读输入 → 按优先级出最多一条命令 → 按写序写输出（详见文件头）
class LineIoControl {
public:
    using DoneFn = std::function<void(const LineResult& res)>;   // 20261018 ZJH 命令完成（任意线程调）
    // 20261018 ZJH 执行器：把命令交给产线运行时（组合根投回界面线程，来源 IO），完成时调 fnDone
    using ExecuteFn = std::function<void(LineCommand eCmd, const LineArgs& args, DoneFn fnDone)>;
    // 20261018 ZJH 一条 IO 命令没做成（本地拒的、运行时拒的、做了没成的）：命令与原因。在轮询线程上调——接收方自己投回界面线程
    using FailedFn = std::function<void(LineCommand eCmd, const QString& strWhy)>;
    using NowFn = std::function<qint64()>;   // 20261018 ZJH 毫秒时钟（只给用例换成手拨的）

    // 20261018 ZJH pDevice 借用（已开、比本类活得久）；opt 按注释里的范围钳
    LineIoControl(IoDevice* pDevice, const LineIoMap& map, const LineIoOptions& opt, ExecuteFn fnExecute);
    ~LineIoControl();   // 20261018 ZJH 停（同 stop）
    LineIoControl(const LineIoControl&) = delete;              // 20261018 ZJH 禁拷贝：持着轮询线程、借着设备
    LineIoControl& operator=(const LineIoControl&) = delete;   // 20261018 ZJH 禁拷贝赋值（同上）

    void setFailedFn(FailedFn fn);       // 20261018 ZJH start 之前设
    void setNowFnForTest(NowFn fn);      // 20261018 ZJH 只给用例：换毫秒时钟（start / pollOnce 之前设）
    LineIoStatus statusForTest() const;  // 20261018 ZJH Q13e 变异 S21：只给用例——此刻推来的产线状态（核服务推的换算与作业号）
    // 20261018 ZJH 结果收件箱（组合根挂到汇集器上；共享所有权：本类先没了，晚到的结果只进箱子）
    std::shared_ptr<LineResultInbox> resultInbox() const;

    bool start(QString* pErr);   // 20261018 ZJH 起轮询线程（已起返回假）；状态回到「刚起来」（第一拍定基准、输出全写一遍）
    void stop();                 // 20261018 ZJH 停并等线程退出（幂等），然后全部输出写 0
    void pollOnce();             // 20261018 ZJH 走一拍（轮询线程调；用例在不起线程时同步调）

    void setStatus(const LineIoStatus& st);   // 20261018 ZJH 任意线程：产线此刻的状态

    bool    linkOk() const { return m_bLinkOk.load(); }              // 20261018 ZJH 最近一拍读写成没成
    QString linkError() const;                                       // 20261018 ZJH 最近一次读写失败的原文
    bool    commandInFlight() const { return m_bInFlightA.load(); }  // 20261018 ZJH 有命令交出去了、还没回
    bool    errorLatched() const { return m_bLatchedA.load(); }      // 20261018 ZJH 上一条 IO 命令没做成（Error 线锁存着）
    const LineIoMap&     map() const { return m_map; }               // 20261018 ZJH 线号表
    const LineIoOptions& options() const { return m_opt; }           // 20261018 ZJH 钳过的时间参数

private:
    class Inbox;   // 20261018 ZJH 结果收件箱的实现（cpp 里：只留最近一条）
    // 20261018 ZJH 一根输入：线号、原始电平与它从什么时候起没变过、去抖后的电平、上一次处理过的电平（判上升沿）
    struct InputLine {
        int    nLine = -1;          // 20261018 ZJH 线号（-1 = 不接）
        bool   bRaw = false;        // 20261018 ZJH 最近一次读到的
        qint64 nRawSince = 0;       // 20261018 ZJH 原始电平从这一刻起没变过（毫秒）
        bool   bLevel = false;      // 20261018 ZJH 去抖后的电平
        bool   bProcessed = false;  // 20261018 ZJH 上一次空闲时处理过的电平（上升沿 = 它为 0、此刻为 1）
    };
    // 20261018 ZJH 执行器回调与轮询线程之间的交接箱（共享所有权：本类先没了，晚到的回调只写进箱子）
    struct ResultBox {
        QMutex     mutex;           // 20261018 ZJH 锁
        quint64    nWantId = 0;     // 20261018 ZJH 在等哪一条（序号）
        bool       bReady = false;  // 20261018 ZJH 结果到了
        LineResult result;          // 20261018 ZJH 结果
    };

    void   resetState();                            // 20261018 ZJH 回到「刚起来」（构造与 start 里调；线程没起时独占）
    qint64 now() const;                             // 20261018 ZJH 此刻（毫秒；用例可换）
    bool   readInputs(qint64 nNow);                 // 20261018 ZJH 读全部接了的输入并去抖；有一根读不到返回假（这一拍的电平都不动）
    // 20261018 ZJH 在途命令回了：清在途、成了清锁存、没成置锁存并报（Q13e 评审 B-I2：停止 / 启动连续「已在目标状态」算成）
    void   collectDone();
    void   decide(const LineIoStatus& st, qint64 nNow);   // 20261018 ZJH 空闲、读成了的一拍：按优先级出最多一条命令
    void   submit(LineCommand eCmd, const LineArgs& args, qint64 nNow);   // 20261018 ZJH 交给执行器（在途、开拉低期）
    void   refuseLocal(LineCommand eCmd, const QString& strWhy, qint64 nNow);   // 20261018 ZJH 本地拒（不交出去）：开拉低期、置锁存并报
    int    lowWindowMs() const;                     // 20261018 ZJH Q13e 评审 A-I4 / A-I5：拉低期 = max(readyLowMs + debounceMs, pollMs)
    bool   inLowWindow(qint64 nNow) const;          // 20261018 ZJH 还在受理之后的拉低期里
    bool   readStale(qint64 nNow) const;            // 20261018 ZJH Q13e 评审 B-M6：输入连续读不到超过 max(100 ms, 3 拍)
    // 20261018 ZJH Ready 此刻该不该为 1（不看写失败）：就绪、不在途、过了拉低期、定过基准（A-I3）、输入没有久读不到（B-M6）
    bool   readyNow(const LineIoStatus& st, qint64 nNow) const;
    // 20261018 ZJH 一条结果 → 结果线、ResultState、OK；bResultLinesOnly = 只刷结果线（Q13e 评审 A-M5：单次运行处理中才到的旧作业记录）
    void   applyRecord(const LineResultRecord& rec, bool bResultLinesOnly);
    void   clearResults();                          // 20261018 ZJH 结果线、ResultState、OK 清零
    void   writeOutputs(const LineIoStatus& st, qint64 nNow, bool bReadOk);   // 20261018 ZJH 按写序写变了的输出
    bool   put(int nLine, bool bOn, QString* pErr);  // 20261018 ZJH 写一根（变了才写；失败把它记成「不知道」，下一拍必写）
    void   setLink(bool bOk, const QString& strMsg);  // 20261018 ZJH 记通断（失败限频写日志）
    int    recipeNo() const;                        // 20261018 ZJH 号位此刻的值（Bit0 最低）

    IoDevice*     m_pDevice;                  // 20261018 ZJH IO 设备（借用）
    LineIoMap     m_map;                      // 20261018 ZJH 线号表
    LineIoOptions m_opt;                      // 20261018 ZJH 钳过的时间参数
    ExecuteFn     m_fnExecute;                // 20261018 ZJH 执行器
    FailedFn      m_fnFailed;                 // 20261018 ZJH 命令没做成的通知
    NowFn         m_fnNow;                    // 20261018 ZJH 用例换的时钟（空 = 用 m_clock）
    QElapsedTimer m_clock;                    // 20261018 ZJH 缺省时钟（构造时起）
    // ---- 轮询线程独占（线程停了以后 stop 独占）----
    InputLine          m_inSingle;            // 20261018 ZJH 单次运行
    InputLine          m_inPrepare;           // 20261018 ZJH 准备配方
    InputLine          m_inReset;             // 20261018 ZJH 复位
    InputLine          m_inStartCont;         // 20261018 ZJH 启动连续运行
    InputLine          m_inStop;              // 20261018 ZJH 停止
    QVector<InputLine> m_vecBits;             // 20261018 ZJH 配方号位
    bool               m_bBaselined = false;  // 20261018 ZJH 第一次读成了没有（那一拍定基准：已经是 1 的不算）
    bool               m_bSingleBlocked = false;   // 20261018 ZJH 单次运行起来时就是 1：等它回 0 才认
    bool               m_bInFlight = false;   // 20261018 ZJH 有命令在途
    LineCommand        m_eInFlight = LineCommand::None;   // 20261018 ZJH 在途的是哪一条
    quint64            m_nSeq = 0;            // 20261018 ZJH 命令序号
    qint64             m_nAcceptedAt = -1;    // 20261018 ZJH 最近一次受理的时刻（-1 = 还没有）
    bool               m_bLatched = false;    // 20261018 ZJH 上一条 IO 命令没做成（Error 线锁存）
    bool               m_bResultState = false;   // 20261018 ZJH ResultState 该写的值
    bool               m_bOkOut = false;      // 20261018 ZJH OK 该写的值
    QVector<bool>      m_vecResultOut;        // 20261018 ZJH Result0…n 该写的值
    bool               m_bLastSingle = false;  // 20261018 ZJH 上一拍是不是单次运行中（判「进单次运行」）
    quint32            m_nLastJobId = 0;      // 20261018 ZJH Q13e 评审 A-M5：上一拍的作业号（单次运行里变了 = 新的一单）
    qint64             m_nReadFailSince = -1;  // 20261018 ZJH Q13e 评审 B-M6：从哪一刻起连续读不到输入（-1 = 读得到）
    quint64            m_nInboxSeen = 0;      // 20261018 ZJH 收件箱里处理过的那一条的序号
    QHash<int, bool>   m_hashWritten;         // 20261018 ZJH 写成了的输出（线号 → 值；不在 = 不知道，下一拍必写）
    bool               m_bReadyOnWire = false;   // 20261018 ZJH 线上的 Ready 此刻是 1（上一拍写成了 1）
    int                m_nLinkFailLogged = 0;  // 20261018 ZJH 连续失败已记的日志条数（限频）
    std::shared_ptr<ResultBox> m_pBox = std::make_shared<ResultBox>();   // 20261018 ZJH 结果交接箱
    std::shared_ptr<Inbox>     m_pInbox;      // 20261018 ZJH 结果收件箱（汇集器弱持有它）
    // ---- 跨线程 ----
    mutable QMutex     m_mutex;               // 20261018 ZJH 护 m_status、m_strLinkErr
    LineIoStatus       m_status;              // 20261018 ZJH 界面线程推的产线状态
    QString            m_strLinkErr;          // 20261018 ZJH 最近一次读写失败原文
    std::atomic<bool>  m_bLinkOk{false};      // 20261018 ZJH 最近一拍读写成没成
    std::atomic<bool>  m_bInFlightA{false};   // 20261018 ZJH m_bInFlight 的跨线程镜像（诊断、用例）
    std::atomic<bool>  m_bLatchedA{false};    // 20261018 ZJH m_bLatched 的跨线程镜像
    std::atomic<bool>  m_bStarted{false};     // 20261018 ZJH 起过（stop 才写全 0）
    std::thread        m_thread;              // 20261018 ZJH 轮询线程
    std::atomic<bool>  m_bStop{false};        // 20261018 ZJH 停止旗
};

}   // namespace quartz::vision
