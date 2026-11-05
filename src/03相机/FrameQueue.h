#pragma once
#include "BoundedQueue.h"
#include "Clock.h"
#include "Frame.h"
#include <memory>

namespace quartz::vision {

// ======================= 用户决策（设计文档 §16 第 2 条，已回填） =======================
// 20260905 ZJH 决策正文（S2 设计 §1 D-S2-4，用户 2026-09-04 当面确认）：容量 4、帧龄上限 500 ms 这一档是
// 在 12 MP 真机（MV-CU120-10GM，单帧 11.65 MB）背景下选定的——本队列存的是 FramePtr（一个共享指针），真正
// 占像素内存的是相机侧的块池（默认 8 块，CameraSpec::nPoolBlocks），池 8 块 × 11.65 MB ≈ 93 MB；队列容量 4
// 只是指针，不占像素内存，每相机这点内存在现场工控机上可以接受；4 帧的深度够吸收一次垃圾回收/操作系统调度
// 级别的卡顿（几十到二百毫秒量级）而不必
// 立刻丢最新帧，容量再大只会让「一帧从采到判」的排队延迟变长，对连续/软触发工位没有好处。帧龄上限 500 ms
// 的含义是「拍完超过这个岁数的帧，操作员看到时对应工件早已流走，检不检都没有意义」，所以队列策略选
// DropOldest：宁可直接清掉旧帧，也不要让画面滞后于产线真实进度。方案文件里每个工位可在 queue 段覆盖这两个
// 缺省值（spec §5.6）。
inline constexpr int    kDefaultFrameQueueCapacity = 4;
inline constexpr qint64 kDefaultFrameMaxAgeMs      = 500;  // 20261031 ZJH 缺省帧龄上限（毫秒）：拍完超过这个岁数的帧直接丢
// ========================================================================================

// 20260903 ZJH 每工位一条有界帧队列（spec §2 原则 2）：满了丢最旧，帧有年龄上限，六个数在界面可见
using FrameQueue = foundation::BoundedQueue<abi::FramePtr>;

// 20261031 ZJH 建一条工位帧队列：满了丢最旧，超龄的帧也丢
inline std::unique_ptr<FrameQueue> makeFrameQueue(int nCapacity = kDefaultFrameQueueCapacity, qint64 nMaxAgeMs = kDefaultFrameMaxAgeMs) {
    // 20261031 ZJH 帧龄上限换成微秒交给队列，帧龄 = 当前主机时刻减去出帧时刻
    return std::make_unique<FrameQueue>(nCapacity, foundation::DropPolicy::DropOldest, nMaxAgeMs * 1000,
                                        [](const abi::FramePtr& p) { return foundation::nowUs() - p->nTsUs; });
}

}
