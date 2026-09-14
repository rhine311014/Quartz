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
#include "LatencyHistogram.h"
#include "Logger.h"
#include <QMutex>
#include <QString>
#include <QThread>
#include <QWaitCondition>
#include <atomic>
#include <deque>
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

    AsyncSink(const Config& cfg, WriteFn fn) : m_cfg(cfg), m_write(std::move(fn)) {}
    ~AsyncSink() { stop(); }
    AsyncSink(const AsyncSink&) = delete;
    AsyncSink& operator=(const AsyncSink&) = delete;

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
    bool submit(T item) {
        QMutexLocker locker(&m_mutex);
        ++m_stats.nSubmitted;
        if (m_bStop.load() || m_bDraining) { ++m_stats.nRejected; return false; }   // 停机之后不再收新活
        if (static_cast<int>(m_deque.size()) >= m_cfg.nCapacity) {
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
    void loop() {
        while (true) {
            T item;
            {
                QMutexLocker locker(&m_mutex);
                while (m_deque.empty() && !m_bDraining) m_cond.wait(&m_mutex);
                if (m_deque.empty()) return;              // 排空完毕，收工
                if (m_bDraining && nowUs() > m_nDrainDeadlineUs) {
                    // 20260913 ZJH 排空超时：剩下的如实计入 nAbandoned 再退出，不假装写成功
                    m_stats.nAbandoned += static_cast<quint64>(m_deque.size());
                    QZ_LOGW("AsyncSink", QStringLiteral("%1 停机排空超时，放弃 %2 条未落盘")
                                             .arg(m_cfg.strName).arg(m_deque.size()));
                    m_deque.clear();
                    return;
                }
                item = std::move(m_deque.front());
                m_deque.pop_front();
            }
            // 20260913 ZJH 写盘在**锁外**：它可能很慢（甚至几秒），锁着写会把 submit 一起按住，
            // 那就违背了「绝不阻塞提交方」这条铁律
            QString strErr;
            const qint64 t0 = nowUs();
            const bool bOk = m_write(item, &strErr);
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
        }
    }

    Config                 m_cfg;
    WriteFn                m_write;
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
