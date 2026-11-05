#pragma once
#include "Frame.h"
#include <QMutex>
#include <QString>
#include <atomic>
#include <functional>
#include <thread>

namespace quartz::vision {

// 20260909 ZJH U1-e A（设计 §3.3）：工位内部节拍器。文件/文件夹来源的工位不开相机（见 StationFrameSource.h
// 的理由），可工位线程的循环是"等帧 → 跑流程"，没有帧就一轮也不跑——节拍必须有人给。本类就是那个给节拍的人：
// 按 dFps 周期造一个**只有元数据、没有像素**的帧推进工位队列，图像源节点在流程里自己去读盘上的图。
//
// 为什么帧里不带像素（hoImage 空、pKeepAlive 空）：
// ① 池块预算（SolutionAssembler::build 的公式）是按"相机的消费工位数"算的，文件来源工位根本不是任何相机的
//    消费者，它若凭空持一块池块，账就对不上；
// ② 真正的像素由图像源算子按 params.imageFile 读出来写进结果表，工位显示帧再由 displayFrameFor 换成那张图
//    （U1-d 已落地），节拍帧的像素从头到尾没有任何读者，造出来纯属浪费。
//
// 线程契约：start/stop 由控制线程串行调用（同 ICamera 的既有约定）；tick() 可在工位线程上调用（软触发模式下
// StationRunner::setTriggerFn 装的就是它）；framesProduced() 任意线程。stop() 幂等，且必须在 ≤200 ms 内返回——
// 周期睡眠切成 ≤50 ms 的小段就是为这条（fps 低到 0.1 时一个周期是 10 秒，整段睡下去 stop() 要等 10 秒才回）
class FrameClock {
public:
    using PushFn = std::function<void(const abi::FramePtr&)>;  // 20261031 ZJH 推帧回调：把造好的节拍帧送进工位队列

    FrameClock(const QString& strStation, double dFps, abi::TriggerSource source);  // 20261031 ZJH 工位名、节拍帧率、帧上标的触发来源
    ~FrameClock();  // 20261031 ZJH 析构时停线程
    FrameClock(const FrameClock&) = delete;  // 20261031 ZJH 持线程与回调，禁止拷贝
    FrameClock& operator=(const FrameClock&) = delete;  // 20261031 ZJH 同上，禁止拷贝赋值

    // 20260909 ZJH bContinuous=true 起线程按 dFps 周期出帧；false 不起线程，只等 tick()（软触发/通信触发）。
    // 已经 start 过、或 fnPush 为空时返回 false 并给原因——空的推帧函数意味着造出来的帧无处可去，是配置错误不是"没事发生"
    bool start(PushFn fnPush, bool bContinuous, QString* pErr);
    void stop();          // 幂等；连续模式下停线程（join）后才返回
    bool tick();          // 立即出一帧；未 start 返回 false
    quint64 framesProduced() const { return m_nFrames.load(); }  // 20261031 ZJH 累计出了多少帧，任意线程可读
    const QString& station() const { return m_strStation; }      // 20261031 ZJH 所属工位名
    double fps() const { return m_dFps; }                        // 20261031 ZJH 连续模式的节拍帧率
    // 20261010 ZJH Q1 装配工位的节拍：帧标签改「装配节拍」、不打件号（件号要用 PLC 命令带来的那个，帧上有号会把它顶掉）。
    // start 之前调；缺省与原来一样（标签「文件回放」、件号 = 帧号）
    void setAssemblyTick(bool bOn) { m_bAssemblyTick = bOn; }

private:
    void          loop();         // 节拍线程体：周期出帧，异常不外泄
    void          pushOne();      // 造一帧并推给 m_fnPush；异常不外泄
    abi::FramePtr makeFrame();    // 只填元数据，不碰像素与池

    QString              m_strStation;  // 20261031 ZJH 所属工位名，启停日志与报错文字里用
    double               m_dFps;        // 20261031 ZJH 连续模式下每秒出几帧
    abi::TriggerSource   m_source;      // 20261031 ZJH 帧上标的触发来源
    // 20260909 ZJH 护 m_fnPush：tick() 可能在工位线程上跑，stop() 在控制线程上清它，std::function 的读与
    // 拷贝赋值并发就是 UB。两处都是"锁内拷一份出来、锁外再调"——推帧要碰工位队列，绝不在持锁时调用外部代码
    mutable QMutex       m_pushMutex;
    PushFn               m_fnPush;  // 20261031 ZJH 推帧回调，由 m_pushMutex 保护
    std::thread          m_thread;  // 20261031 ZJH 连续模式的节拍线程
    std::atomic<bool>    m_bRunning{false};         // 20261031 ZJH 节拍线程在跑（防重复 start）
    std::atomic<bool>    m_bStop{false};            // 20261031 ZJH 叫停节拍线程的标志
    std::atomic<quint64> m_nFrames{0};              // 20261031 ZJH 累计出帧数，同时用作帧号
    bool                 m_bAssemblyTick = false;   // 20261010 ZJH Q1：装配工位节拍（start 之前设，之后只读）
};

}
