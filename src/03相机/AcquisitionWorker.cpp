#include "AcquisitionWorker.h"
#include "PluginCamera.h"
#include <QTimer>
#include <utility>

namespace quartz::vision {

AcquisitionWorker::AcquisitionWorker(PluginCamera* pOwner, const QString& strName, ICamera::FrameHandler handler)
    : WorkerBase(strName)
    , m_pOwner(pOwner)
    , m_handler(std::move(handler))
{
}

void AcquisitionWorker::onStarted() {
    // 20260904 ZJH QTimer 必须在这里 new，它才归工作线程（SimCamera::SimWorker 同款约定，见该类注释）
    m_pTimer = new QTimer(this);
    m_pTimer->setTimerType(Qt::PreciseTimer);
    connect(m_pTimer, &QTimer::timeout, this, [this] {
        beat();   // 20260904 ZJH 先喂狗：哪怕这一轮 SPSC 是空的，也证明这条线程本身还活着，不能等排到帧才 beat
        RawFrame raw;
        // 20260904 ZJH 一次性排空而不是每个定时器周期只处理一帧：1ms 定时器周期是“多久检查一次有没有新帧”的
        // 轮询间隔，不是帧率上限——如果只处理一帧就等下一轮 timeout，相当于把帧率钳死在 1000 fps，
        // 攒了几帧就应该一次性都交出去
        while (m_pOwner->popRaw(&raw)) {
            if (m_handler) {
                // 20260904 ZJH 块所有权交给处理器：从这一刻起这个块归处理器处置（转交 HImage 保活或用完释放），
                // 本线程不再碰这块内存。处理器内部若抛异常，WorkerHost 工作线程顶层已有 try/CrashGuard 兜底
                // （见 WorkerHost.h::HostThread 注释），这里不必再包一层——但块的归还责任从抛出那一刻起就在
                // 处理器那一侧了，本类管不到
                m_handler(raw);
            } else {
                // 20260904 ZJH handler 为空：没有下游能接这一帧，直接归还池，不能只 pop 不还——否则这个块
                // 永远漏在外面，是池泄漏而不是丢帧统计能覆盖的路径。当前 PluginCamera::startGrab 只在
                // handler 非空时才会构造本类，这个分支是防御性兜底（万一以后有调用方直接构造本类并传空 handler）
                if (raw.pBlock && m_pOwner->pool()) m_pOwner->pool()->release(raw.pBlock);
            }
        }
    });
    m_pTimer->start(1);
}

void AcquisitionWorker::onStopping() {
    if (m_pTimer) m_pTimer->stop();   // 20260904 ZJH 停表：返回后不会再有新的 timeout 事件排进这条线程的队列
}

}
