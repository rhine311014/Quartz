#pragma once
// 20260913 ZJH HC3-T1：落盘出口的通用件（HC3 设计 §3.1）。一条工作线程 + 一条有界队列 + 一个写函数。
//
// 做成模板是因为落盘出口有**两个**消费者（图像、记录行），传机台出口将来还有第三个，
// 三者只有「写什么」不同，队列、溢出策略、停机语义、统计完全一样。
//
// **与显示出口（HC2 的 DisplayWorker）语义正好相反，这是本类存在的全部理由：**
//   队列满了   —— 显示丢**最旧**；本类**拒绝最新**并如实回报 false。
//                 落盘的每一条都是证据，丢最旧等于把「第一次出问题是什么时候」悄悄抹掉，
//                 而现场最想知道的恰恰是这个。
//   丢弃算不算事故 —— 显示不算（少画一帧没人受损）；本类**算**，要计数、要能报警。
//   停机时在途的 —— 显示**丢掉**（每条都钉着池块且画面已过时）；本类**排空写完**
//                 （与 BoundedQueue::stop() 「pop 取完剩余项」是同一条既有取舍）。
//
// 两条**共同**的铁律（「出口」这个词的含义）：
//   ① **绝不阻塞提交方**。工位线程调 submit() 必须立即返回；磁盘慢、满、掉线都不许沿调用栈
//      传回工位线程——那会让检测节拍被磁盘绑架。所以刻意不用 BoundedQueue 的 Block 策略
//      （那个策略自己的注释也写了只给离线批处理）。
//   ② **失败必须可见**。写失败要计数、要有一句人话，绝不静默。
#include "Clock.h"
#include "CrashGuard.h"   // 20260929 ZJH 规范审查 P0-8：工作线程装崩溃守卫、异常说成人话（认得 HALCON，经组合根注入）
#include "LatencyHistogram.h"
#include "Logger.h"
#include <QMutex>
#include <QString>
#include <QThread>
#include <QWaitCondition>
#include <atomic>
#include <deque>
#include <exception>   // 20260927 ZJH ① P0：callHook 捕获 std::exception
#include <functional>
#include <thread>
#include <utility>

namespace quartz::foundation {

// 20260913 ZJH 满队列的两种处置。落盘用 RejectNewest；别的出口（将来的传机台心跳之类）可选 DropOldest
enum class SinkOverflow { RejectNewest, DropOldest };

template <typename T>
class AsyncSink {
public:
    // 20260913 ZJH 写一条。返回 false 并写 pErr 即失败（磁盘满 / 权限 / 格式不支持）。
    // **在工作线程上调用**，实现方不必自己加锁，但也不该在里面碰界面
    using WriteFn = std::function<bool(const T&, QString*)>;

    struct Config {
        int          nCapacity    = 256;                      // 够吸收几秒的磁盘抖动
        SinkOverflow overflow     = SinkOverflow::RejectNewest;
        int          nDrainMs     = 10000;                    // 停机排空上限，超时放弃并如实计数
        QString      strName      = QStringLiteral("sink");   // 进日志用
        // 20260927 ZJH ① 评审 v2（R12）：预留格，只有 submitReserved() 能用——写库队列里「回报」（图写失败 / 清盘删了）
        // 比「插新行」更要紧：新行被拒只是这一行没落库，回报被拒则让库里一张图的结局永远写错。0 = 不预留（行为与 HC3 相同）
        int          nReserve     = 0;
    };

    struct Stats {
        quint64 nSubmitted = 0;   // 递交过多少条
        quint64 nWritten   = 0;   // 真写成功多少条
        quint64 nRejected  = 0;   // 队列满被拒——**数据没落盘**，要报警
        quint64 nFailed    = 0;   // 写函数返回失败——**数据没落盘**，要报警
        quint64 nDropped   = 0;   // DropOldest 下被挤掉的；RejectNewest 恒为 0
        quint64 nAbandoned = 0;   // 停机排空超时放弃的——**数据没落盘**
        int     nPeakDepth = 0;
        qint64  nP50Us = 0, nP95Us = 0, nP99Us = 0, nMaxUs = 0;   // 单条写耗时
    };

    // 20260927 ZJH ① P0（结果落库）：三个可选钩子，**都在工作线程上调**。写库要在同一条线程上建连接、攒批提交、
    // 关连接（QSqlDatabase 的连接绑定创建它的线程），只靠写函数做不到——写函数只在「来了一条」时才被调：
    //   · 攒着的最后一批要等下一条记录或 stop() 才提交，停线几小时期间进程一崩这批就丢了（摸底核查点名的缺口）；
    //   · 连接必须在线程退出前、在同一条线程上关掉，否则 Qt 报跨线程告警甚至崩溃。
    // 不设钩子就一个都不调，行为与 HC3 逐字相同（存图出口不用它们）
    // 20260927 ZJH 评审（线程线）补两处：① 空闲 / 退出钩子要知道**是不是在停机排空**——排空时不该再做修剪这类可推迟的活，
    // 超时之后连提交都只是尽力而为；② 排空超时放弃的条目要能回报「这条没保住」（写图的在途令牌、库里的图状态都靠它收口），
    // 且回报与析构都在**锁外**做（析构会放池块、调 HALCON，锁着做会把 submit 一起按住）
    struct Hooks {
        std::function<void()>           fnThreadStart;   // 工作线程起来、处理第一条之前
        std::function<void(bool)>       fnIdle;          // 队列排空、且上次空闲以来至少写过一条（攒批的提交点）；退出前也补调一次。参数：是否在停机排空
        std::function<void(bool)>       fnThreadExit;    // 工作线程退出之前（排空完毕或排空超时放弃之后）。参数：是否排空超时
        std::function<void(T&)>         fnAbandon;       // 排空超时放弃的每一条，锁外逐条调，调完才析构
    };

    AsyncSink(const Config& cfg, WriteFn fn) : m_cfg(cfg), m_write(std::move(fn)) {}
    ~AsyncSink() { stop(); }
    AsyncSink(const AsyncSink&) = delete;
    AsyncSink& operator=(const AsyncSink&) = delete;

    // 20260927 ZJH ① P0：start() 之前调；线程起来之后再改是数据竞争（钩子在工作线程上无锁读）
    void setHooks(Hooks hooks) { if (!m_thread.joinable()) m_hooks = std::move(hooks); }

    bool start() {
        if (m_thread.joinable()) return false;   // 已经起过
        if (!m_write) return false;              // 没有写函数就没有意义，别起一条空转线程
        m_bStop.store(false);
        m_thread = std::thread([this] { loop(); });
        return true;
    }

    // 20260913 ZJH 停机：先**排空**再退出（与显示出口相反，理由见类注释）。
    // 超过 nDrainMs 仍没写完就放弃剩下的并计入 nAbandoned——如实记下「这几条没保住」，
    // 比无限等一个掉线的磁盘更可取
    void stop() {
        if (!m_thread.joinable()) return;
        {
            QMutexLocker locker(&m_mutex);
            m_bDraining = true;
            m_nDrainDeadlineUs = nowUs() + static_cast<qint64>(m_cfg.nDrainMs) * 1000;
        }
        m_cond.wakeAll();
        m_thread.join();
        m_bStop.store(true);
    }

    // 20260913 ZJH 任意线程可调，**绝不阻塞**。false = 没收下，调用方自己决定报不报警。
    // 返回 bool 而不是静默吞掉，是本类最要紧的一个接口选择：返回值是调用方唯一能知道
    // 「这条证据没保住」的途径；吞掉的话，现场只会在几个月后调取图像时发现某几天是空的
    bool submit(T item) { return submitImpl(std::move(item), m_cfg.nCapacity); }

    // 20260927 ZJH ① 评审 v2（R12）：与 submit 相同，但容量上限多出 nReserve 格——只给「回报」一类的条目用，
    // 普通条目把队列塞满时它仍有位置。预留格也满了照样拒（绝不阻塞的铁律不变）
    bool submitReserved(T item) { return submitImpl(std::move(item), m_cfg.nCapacity + (m_cfg.nReserve > 0 ? m_cfg.nReserve : 0)); }

    // 20260927 ZJH ① 评审 v2：submit / submitReserved 的共同实现，nLimit 是这一次允许的队列上限
    bool submitImpl(T item, int nLimit) {
        QMutexLocker locker(&m_mutex);
        ++m_stats.nSubmitted;
        if (m_bStop.load() || m_bDraining) { ++m_stats.nRejected; return false; }   // 停机之后不再收新活
        if (static_cast<int>(m_deque.size()) >= nLimit) {
            if (m_cfg.overflow == SinkOverflow::RejectNewest) {
                ++m_stats.nRejected;
                return false;
            }
            m_deque.pop_front();       // DropOldest
            ++m_stats.nDropped;
        }
        m_deque.push_back(std::move(item));
        const int nDepth = static_cast<int>(m_deque.size());
        if (nDepth > m_stats.nPeakDepth) m_stats.nPeakDepth = nDepth;
        locker.unlock();
        m_cond.wakeOne();              // 锁外唤醒，与 BoundedQueue 同一惯例
        return true;
    }

    Stats stats() const {
        QMutexLocker locker(&m_mutex);
        Stats out = m_stats;
        // 20260913 ZJH 分位数在这里现算而不是每条算，与 StationRunner::stats()/DisplayWorker::stats()
        // 同一条理由（HC1-T3）：record 是 O(1)，quantile 要扫 1728 个桶，而这个函数约 1 Hz 才被问一次
        out.nP50Us = m_latency.quantile(0.50);
        out.nP95Us = m_latency.quantile(0.95);
        out.nP99Us = m_latency.quantile(0.99);
        out.nMaxUs = m_latency.max();
        return out;
    }

    int depth() const { QMutexLocker locker(&m_mutex); return static_cast<int>(m_deque.size()); }

private:
    // 20260927 ZJH ① P0：钩子抛异常不许带走工作线程——异常逃出 std::thread 的入口函数就是 std::terminate，
    // 整个进程跟着没了（产线上一句 SQL 的毛病不该拖垮检测）。吞掉并记一行，与写失败同样「可见」
    template <typename Fn, typename... Args>
    void callHook(const Fn& fn, const char* pszWhich, Args&&... args) {
        if (!fn) return;
        try { fn(std::forward<Args>(args)...); }
        catch (...) {
            // 20260929 ZJH 规范审查 P0-6/P0-8：原来分 std::exception / 其余两支，HALCON 异常只剩「抛异常」没下文；改走描述钩子
            QZ_LOGE("AsyncSink", QStringLiteral("%1 钩子 %2 抛异常：%3")
                                     .arg(m_cfg.strName, QString::fromLatin1(pszWhich),
                                          CrashGuard::describeException(std::current_exception())));
        }
    }

    void loop() {
        // 20260929 ZJH 规范审查 P0-8：MSVC 的 set_terminate 按线程生效——本线程（存图、写库都走它）原来没装，
        // 这里出事时既没有 dump 也没有遗言。底座自己的日志 / 看门狗 / WorkerHost 线程都在入口装了，这里补上
        CrashGuard::installForCurrentThread();
        callHook(m_hooks.fnThreadStart, "threadStart");
        bool bWroteSinceIdle = false;   // 20260927 ZJH ① P0：上次空闲钩子以来写过没有——没写过就不必再叫一次提交
        bool bDrainingSeen = false;     // 20260927 ZJH 评审：最近一次看到的「是否在排空」（锁内抄出来，锁外交给钩子）
        bool bOverdue = false;          // 20260927 ZJH 评审：是否排空超时放弃过
        while (true) {
            T item;
            {
                QMutexLocker locker(&m_mutex);
                bDrainingSeen = m_bDraining;
                if (m_deque.empty() && bWroteSinceIdle && m_hooks.fnIdle) {
                    // 20260927 ZJH ① P0：队列刚排空——这是攒批的提交点。钩子在**锁外**调（它可能要几毫秒提交事务，
                    // 锁着调会把 submit 一起按住，违背「绝不阻塞提交方」）；调完回到循环顶重新看队列，
                    // 钩子期间新来的条目照常处理
                    locker.unlock();
                    callHook(m_hooks.fnIdle, "idle", bDrainingSeen);
                    bWroteSinceIdle = false;
                    continue;
                }
                while (m_deque.empty() && !m_bDraining) m_cond.wait(&m_mutex);
                bDrainingSeen = m_bDraining;
                if (m_deque.empty()) break;               // 排空完毕，收工
                if (m_bDraining && nowUs() > m_nDrainDeadlineUs) {
                    // 20260913 ZJH 排空超时：剩下的如实计入 nAbandoned 再退出，不假装写成功
                    m_stats.nAbandoned += static_cast<quint64>(m_deque.size());
                    QZ_LOGW("AsyncSink", QStringLiteral("%1 停机排空超时，放弃 %2 条未落盘")
                                             .arg(m_cfg.strName).arg(m_deque.size()));
                    // 20260927 ZJH 评审：先整队挪出锁外，再逐条回报、析构——析构会放池块、调 HALCON，
                    // 回报要进写库队列，这些都不该在本锁里做
                    std::deque<T> dqAbandoned;
                    dqAbandoned.swap(m_deque);
                    locker.unlock();
                    for (T& one : dqAbandoned) callHook(m_hooks.fnAbandon, "abandon", one);
                    bOverdue = true;
                    break;   // dqAbandoned 在这里出作用域析构（锁外）
                }
                item = std::move(m_deque.front());
                m_deque.pop_front();
            }
            // 20260913 ZJH 写盘在**锁外**：它可能很慢（甚至几秒），锁着写会把 submit 一起按住，
            // 那就违背了「绝不阻塞提交方」这条铁律
            QString strErr;
            const qint64 t0 = nowUs();
            bool bOk = false;   // 这一条写成了没有
            // 20260929 ZJH 规范审查 P0-8：写函数原来直接调、不包 try（同一文件的钩子却包了）——存图时 HALCON 写文件出错、
            // 写库时驱动抛异常，都会逃出线程入口，std::terminate 把整个进程带走。与钩子同一规矩：接住，按写失败计数，接着写下一条
            try {
                bOk = m_write(item, &strErr);
            } catch (...) {
                strErr = QStringLiteral("写函数抛异常：%1").arg(CrashGuard::describeException(std::current_exception()));
                bOk = false;
            }
            const qint64 nUs = nowUs() - t0;
            {
                QMutexLocker locker(&m_mutex);
                m_latency.record(nUs);
                if (bOk) {
                    ++m_stats.nWritten;
                } else {
                    // 20260913 ZJH 一条写失败**不中断**后面的条目——一张图存不下，不该让这一整班的图都丢了
                    ++m_stats.nFailed;
                    QZ_LOGW("AsyncSink", QStringLiteral("%1 写失败：%2").arg(m_cfg.strName, strErr));
                }
            }
            bWroteSinceIdle = true;   // 20260927 ZJH ① P0：成败都算「写过」——失败的那条也可能在攒着的事务里留了半截，要一并收口
        }
        // 20260927 ZJH ① P0：退出前补一次空闲（排空的最后一批要提交），再叫退出钩子（写库在这里关连接）
        if (bWroteSinceIdle) callHook(m_hooks.fnIdle, "idle", bDrainingSeen);
        callHook(m_hooks.fnThreadExit, "threadExit", bOverdue);
    }

    Config                 m_cfg;
    WriteFn                m_write;
    Hooks                  m_hooks;                 // 20260927 ZJH ① P0：start() 之前设好，之后只在工作线程上读
    std::thread            m_thread;
    mutable QMutex         m_mutex;
    QWaitCondition         m_cond;
    std::deque<T>          m_deque;
    Stats                  m_stats;
    LatencyHistogram       m_latency;
    std::atomic<bool>      m_bStop{false};
    bool                   m_bDraining = false;     // 受 m_mutex 保护
    qint64                 m_nDrainDeadlineUs = 0;  // 受 m_mutex 保护
};

}
