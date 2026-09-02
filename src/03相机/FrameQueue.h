#pragma once
#include "BoundedQueue.h"
#include "Clock.h"
#include "Frame.h"
#include <memory>

namespace quartz::vision {

// ======================= 用户决策（设计文档 §16 第 2 条） =======================
// 20260903 ZJH 帧队列默认容量与帧龄上限。下面两个数是占位值，请用户在此写 5 到 10 行说明为何取这两个数：
// 容量太小连续触发会丢帧，太大则一帧从采到判的延迟变长；帧龄上限决定「拍完多久还算新鲜」，
// 超过就直接清掉不再检。方案文件里每个工位可覆盖（spec §5.6 的 queue 段）。
inline constexpr int    kDefaultFrameQueueCapacity = 4;
inline constexpr qint64 kDefaultFrameMaxAgeMs      = 500;
// ==============================================================================

// 20260903 ZJH 每工位一条有界帧队列（spec §2 原则 2）：满了丢最旧，帧有年龄上限，六个数在界面可见
using FrameQueue = foundation::BoundedQueue<abi::FramePtr>;

inline std::unique_ptr<FrameQueue> makeFrameQueue(int nCapacity = kDefaultFrameQueueCapacity, qint64 nMaxAgeMs = kDefaultFrameMaxAgeMs) {
    return std::make_unique<FrameQueue>(nCapacity, foundation::DropPolicy::DropOldest, nMaxAgeMs * 1000,
                                        [](const abi::FramePtr& p) { return foundation::nowUs() - p->nTsUs; });
}

}
