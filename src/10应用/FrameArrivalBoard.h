#pragma once
// ============================================================================
// 20261014 ZJH Q10c-T2 帧到达通知（裁定 Q10c-R8）：每台相机最近一帧到主机的时刻 + 条件变量。
// 相机采集线程在扇出之后 note()（装配器的取帧回调按值捕获 shared_ptr，不捕获装配器）；采集序列的执行器 waitSince() 等
// 「帧时刻 ≥ 戳前时刻」的一帧——陈帧（上一拍晚到的）时刻早于戳前时刻，不算。不复制帧、不改工位队列。
// 帧时刻是 abi::Frame::nTsUs（主机单调时钟，到主机的那一刻），与戳前时刻（foundation::nowUs）同源。
// ============================================================================
#include <QHash>
#include <QString>
#include <QtGlobal>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>

namespace quartz::app {

class FrameArrivalBoard {
public:
    // 20261014 ZJH 一台相机来了一帧（相机采集线程上调；只往大里记，乱序晚到的旧时刻不往回拨）
    void note(const QString& strCamera, qint64 nTsUs) {
        {
            std::lock_guard<std::mutex> lk(m_mutex);          // 20261014 ZJH 进锁
            qint64& nLast = m_mapLast[strCamera];             // 20261014 ZJH 这台相机最近的帧时刻（没有 = 0）
            nLast = std::max(nLast, nTsUs);                   // 20261014 ZJH 只往大里记
        }
        m_cond.notify_all();                                  // 20261014 ZJH 叫醒等这台（或别台）的
    }

    // 20261014 ZJH 等这台相机一帧「帧时刻 ≥ nSinceUs」：到了返回真并写 *pnTsUs；nTimeoutMs 到了或 *pStop 为真返回假。
    // 50 ms 一片地等，片间看停止标志（S-RT-02）
    bool waitSince(const QString& strCamera, qint64 nSinceUs, int nTimeoutMs, const std::atomic<bool>* pStop, qint64* pnTsUs) {
        const auto tpUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(std::max(0, nTimeoutMs));   // 20261014 ZJH 截止
        std::unique_lock<std::mutex> lk(m_mutex);             // 20261014 ZJH 进锁
        while (true) {
            const qint64 nLast = m_mapLast.value(strCamera, 0);   // 20261014 ZJH 最近一帧
            if (nLast >= nSinceUs && nLast > 0) {             // 20261014 ZJH 到了（0 = 从没来过帧）
                if (pnTsUs) *pnTsUs = nLast;
                return true;
            }
            if (pStop && pStop->load()) return false;         // 20261014 ZJH 被停
            const auto tpNow = std::chrono::steady_clock::now();   // 20261014 ZJH 此刻
            if (tpNow >= tpUntil) return false;               // 20261014 ZJH 超时
            m_cond.wait_for(lk, std::min<std::chrono::steady_clock::duration>(tpUntil - tpNow, std::chrono::milliseconds(50)));   // 20261014 ZJH 一片
        }
    }

    // 20261014 ZJH 这台相机最近一帧的时刻（没有 = 0）
    qint64 lastUs(const QString& strCamera) const {
        std::lock_guard<std::mutex> lk(m_mutex);              // 20261014 ZJH 进锁
        return m_mapLast.value(strCamera, 0);
    }

private:
    mutable std::mutex      m_mutex;     // 护 m_mapLast
    std::condition_variable m_cond;      // 有帧来就叫
    QHash<QString, qint64>  m_mapLast;   // 相机 → 最近一帧时刻
};

}   // namespace quartz::app
