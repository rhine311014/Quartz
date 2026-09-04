#pragma once
// 20260904 ZJH 插件相机包装类（S2 设计 §3、S2-a Task 4）：一个类服务所有品牌的插件相机（Hik/… 都走这条路，
// 品牌差异全部封在插件 DLL 里）。持有 vtable（插件那侧的函数表，不拥有其生命周期）、插件实例句柄 m_h、
// 块池、QuartzCameraHostApi 实例（四个宿主回调）。厂商 SDK 自己的线程回调进来时只做「反查块 → 组 RawFrame →
// 推 SPSC」三件事，绝不在回调线程里构 HImage/做重活——那会撞 HALCON 全局锁，留给 Task 5 的采集线程去做。
// 本任务不起采集线程：startGrab(handler) 只存 handler 并调 vtable->startGrab，帧留在 SPSC 里等 popRaw 取；
// Task 5 会另起一条线程循环 popRaw + buildFrame + 调 handler
#include "CameraAbi.h"
#include "CameraSpec.h"
#include "ICamera.h"
#include "SpscRingQueue.h"
#include <QMutex>
#include <QString>
#include <atomic>
#include <memory>

namespace quartz::vision {

// 20260904 ZJH 全部用原子量单独存（见 .cpp），stats() 只是把五个原子量各 load 一次拼成快照——
// 快照不是同一瞬间的（两个字段之间可能被别的线程改了），但对「丢帧计数以后会不会继续涨」这类监控用途足够，
// 犯不着为了绝对一致性引入一把锁把回调线程也卷进来
struct PluginCameraStats {
    quint64 nFrames = 0;          // 厂商回调交出来的帧数
    quint64 nLostPacket = 0;      // 累计丢包
    quint64 nPoolStarved = 0;     // acquireBlock 返回空的次数，等于采集侧丢帧
    quint64 nSpscDropped = 0;     // SPSC 满而丢弃
    qint64  nLastFrameUs = 0;     // 最近一帧的主机时刻，S2-b 的掉线判据要用
};

// 20260904 ZJH 线程契约同 ICamera.h 顶部那条通用约定：open/close/setFeature/getFeature/startGrab/stopGrab
// 由调用方的控制线程串行调用；softTrigger 可在任意线程调用。四个静态转发函数（sAcquireBlock 等）在厂商 SDK
// 自己的线程上跑——那不是 WorkerHost 线程，没人替它装 CrashGuard，见 onFrame() 实现里的注释
class PluginCamera : public ICamera {
public:
    PluginCamera(const QuartzCameraVTable* pVt, const CameraSpec& spec);
    ~PluginCamera() override;
    QString brand() const override;
    QVector<CameraInfo> enumerate() override;
    bool open(const QString& strSerial, QString* pErr) override;
    void close() override;
    bool setFeature(const QString& strName, const QVariant& v, QString* pErr) override;
    bool getFeature(const QString& strName, QVariant* pOut, QString* pErr) override;
    bool startGrab(FrameHandler handler, QString* pErr) override;    // Task 5 之前只把帧推进 SPSC
    void stopGrab() override;
    bool softTrigger() override;
    std::shared_ptr<foundation::ByteBlockPool> pool() const override;
    PluginCameraStats stats() const;
    bool isConnected() const;
    bool popRaw(RawFrame* pOut);                                     // Task 5 的采集线程用；测试也直接用它

private:
    // 20260904 ZJH C-ABI 只认裸函数指针，不认成员函数指针；四个静态转发函数把 pUser（=this）转回来后
    // 各自调同名的私有成员函数，真正的逻辑都写在成员函数里，静态函数只做「转发」这一件事
    static unsigned char* sAcquireBlock(void* pUser, unsigned long long* pnBytes);
    static void           sReleaseBlock(void* pUser, unsigned char* pBlock);
    static void           sOnFrame(void* pUser, const QuartzRawFrameC* pFrame);
    static void           sLog(void* pUser, int nLevel, const char* szMsg);

    unsigned char* acquireBlock(unsigned long long* pnBytes);
    void           releaseBlock(unsigned char* pBlock);
    void           onFrame(const QuartzRawFrameC* pFrame);
    void           log(int nLevel, const char* szMsg);

    // 20260904 ZJH setFeature() 与 open() 步骤③都要把一条特征下发给插件，区别只是 setFeature() 多一步
    // QVariant→QString 的转换；转换完之后走的是同一条路，抽出来避免两处各写一遍 vtable->setFeature 的调用样板
    bool applyFeatureString(const QString& strName, const QString& strValue, QString* pErr);
    QString logTag() const { return QStringLiteral("Cam:") + m_spec.strName; }         // 20260904 ZJH 日志与看门狗共用的前缀，两处分开是因为看门狗的 worker 名习惯全小写（WorkerHost 的既有命名风格）
    QString watchdogName() const { return QStringLiteral("cam:") + m_spec.strName; }
    int     watchdogPeriodMs() const;   // 20260904 ZJH 定义见 .cpp：S2-b 会再调，这里先按保守值给

    const QuartzCameraVTable*                  m_pVt;        // 20260904 ZJH 插件那侧的函数表，不拥有它的生命周期（CameraPluginHost 常驻持有，绝不 FreeLibrary）
    CameraSpec                                  m_spec;
    void*                                       m_h = nullptr;         // 插件实例句柄，来自 m_pVt->create()
    QuartzCameraHostApi                         m_hostApi{};           // 20260904 ZJH open() 时填好交给插件；插件在 open() 内部会把它整份拷走，之后我们这份不再被插件读
    std::shared_ptr<foundation::ByteBlockPool>  m_pPool;               // 20260904 ZJH 首次 open() 成功才创建；一旦创建，close() 也不清空——帧可能持着池活得比相机久（Frame::pKeepAlive 同款道理）
    foundation::SpscRingQueue<RawFrame>         m_spsc;                // 容量在构造时按 spec.nPoolBlocks 定，见 .cpp 的 spscCapacityFor
    std::atomic<bool>                           m_bOpen{false};
    std::atomic<bool>                           m_bGrabbing{false};
    std::atomic<bool>                           m_bTriggerMode{false};   // 20260904 ZJH 跟随最近一次 TriggerMode 特征值；当前 softTrigger() 不靠它判断（直接问插件），留给以后需要「不问插件就知道当前触发模式」的调用方用
    std::atomic<bool>                           m_bCbThreadReady{false}; // 20260904 ZJH 回调线程第一次进 onFrame 的门闩，见 onFrame() 实现注释
    std::atomic<quint64>                        m_nFrames{0};
    std::atomic<quint64>                        m_nLostPacket{0};
    std::atomic<quint64>                        m_nPoolStarved{0};
    std::atomic<quint64>                        m_nSpscDropped{0};
    std::atomic<qint64>                         m_nLastFrameUs{0};
    FrameHandler                                m_handler;             // 20260904 ZJH 本任务只存不用；Task 5 的采集线程起来后会消费它
    mutable QMutex                              m_mutex;               // 20260904 ZJH 只护 m_handler：startGrab/stopGrab 在控制线程写，Task 5 的采集线程将来读，二者不在同一线程
};

}
