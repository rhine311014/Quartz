#include "PreviewBridge.h"

#include <QMutexLocker>

namespace quartz::ui {

void PreviewBridge::postFrame(const abi::FramePtr& pFrame) {
    {
        QMutexLocker lock(&m_mutex);
        // 20260914 ZJH 覆盖式写入。被覆盖的那一份**在这里就析构了**（赋值先释放旧值），帧池块当场归还——
        // 这正是本类存在的理由：自由出图时相机按帧率一直产，攒起来会把定长的池吃光
        m_pLatest = pFrame;
    }
    // 20260914 ZJH 信号在锁**外**发。发信号会同步执行直连的槽（本类的用法是队列连接，但不能假定
    // 调用方一定这么连），持锁进用户代码是死锁的经典配方——而这把锁 takeLatest 也要拿
    emit framePosted();
}

abi::FramePtr PreviewBridge::takeLatest() {
    QMutexLocker lock(&m_mutex);
    // 20260914 ZJH 取走并清空：std::move 之后 m_pLatest 变空，下一次没有新帧时调用方拿到空指针，
    // 据此什么都不做。不清的话界面会把同一帧反复画，看上去像相机卡住了
    abi::FramePtr pOut = std::move(m_pLatest);
    m_pLatest.reset();   // 20260914 ZJH move 之后的状态标准只保证"有效但未指定"，显式 reset 不留含糊
    return pOut;
}

void PreviewBridge::clear() {
    QMutexLocker lock(&m_mutex);
    m_pLatest.reset();
}

}
