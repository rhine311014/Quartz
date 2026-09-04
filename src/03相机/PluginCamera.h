#pragma once
// 20260904 ZJH 插件相机包装类（S2 设计 §3、S2-a Task 4/5）：一个类服务所有品牌的插件相机（Hik/… 都走这条路，
// 品牌差异全部封在插件 DLL 里）。持有 vtable（插件那侧的函数表，不拥有其生命周期）、插件实例句柄 m_h、
// 块池、QuartzCameraHostApi 实例（四个宿主回调）。厂商 SDK 自己的线程回调进来时只做「反查块 → 组 RawFrame →
// 推 SPSC」三件事，绝不在回调线程里构 HImage/做重活——那会撞 HALCON 全局锁，留给采集线程去做。
// 20260904 ZJH Task 5：startGrab(handler) 在 handler 非空时另起一条 AcquisitionWorker 线程循环
// popRaw + 调 handler（HImage 构造在 handler 里，不在本类里）；handler 为空时不起线程，帧留在 SPSC 里
// 等调用方直接 popRaw（Task 4 的既有用例走这条路）
#include "CameraAbi.h"
#include "CameraSpec.h"
#include "ICamera.h"
#include "SpscRingQueue.h"
#include "WorkerHost.h"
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

// 20260904 ZJH 线程契约同 ICamera.h 顶部那条通用约定，但 softTrigger 这一条在本类里比通用约定更窄
// （Task 4 评审 I2）：open/close/setFeature/getFeature/startGrab/stopGrab 仍由调用方的控制线程串行调用；
// softTrigger **不再**是「可在任意线程调用」——只许在控制线程或唯一的一条工位线程上调用，且不得与
// TriggerMode 切换并发。原因：宿主的 SPSC 是单生产者队列，softTrigger 触发时插件通常会在调用它的那条
// 线程上同步产一帧（假插件 fakeSoftTrigger 就是这么做的），这条调用线程会与 SDK 自己的回调/产帧线程
// 同时往 SPSC push；两个线程同时 push 会互相覆盖写指针指向的同一个槽位，被覆盖那份 RawFrame 里的块
// 永远不会被归还——是块泄漏，不只是丢帧（CameraAbi.h::QuartzCameraHostApi 注释同一份道理）。
// 四个静态转发函数（sAcquireBlock 等）在厂商 SDK 自己的线程上跑——那不是 WorkerHost 线程，没人替它装
// CrashGuard，见 onFrame() 实现里的注释
class PluginCamera : public ICamera {
public:
    PluginCamera(const QuartzCameraVTable* pVt, const CameraSpec& spec);
    ~PluginCamera() override;
    // 20260904 ZJH 显式删除拷贝（Task 4 评审 M8）：m_hostApi.pUser 在 open() 里被设成 this 并整份拷给插件，
    // 一旦拷贝出第二个 PluginCamera 对象，插件那份 pUser 仍指向原对象——原对象析构后插件回调再进来就是悬垂指针。
    // 不显式删也会被编译器隐式删（QMutex 成员不可拷贝），但写明比等编译器报一条不知所云的错误更直接
    PluginCamera(const PluginCamera&) = delete;
    PluginCamera& operator=(const PluginCamera&) = delete;
    QString brand() const override;
    QVector<CameraInfo> enumerate() override;
    bool open(const QString& strSerial, QString* pErr) override;
    void close() override;
    bool setFeature(const QString& strName, const QVariant& v, QString* pErr) override;
    bool getFeature(const QString& strName, QVariant* pOut, QString* pErr) override;
    bool startGrab(FrameHandler handler, QString* pErr) override;    // handler 非空才起 AcquisitionWorker；为空时帧留在 SPSC 里等 popRaw
    void stopGrab() override;
    bool softTrigger() override;
    std::shared_ptr<foundation::ByteBlockPool> pool() const override;
    PluginCameraStats stats() const;
    bool isConnected() const;
    // 20260904 ZJH 单消费者约束（Task 4 评审 M1）：AcquisitionWorker 运行期间只有它可以调 popRaw；
    // 控制线程只能在 stopGrab/close 把两条线程（厂商回调线程、采集线程）都 join 之后才可以调——此时
    // 采集线程已经不存在，控制线程是唯一消费者，不违反 SpscRingQueue「单生产者单消费者」的契约。
    // TestPluginCamera 里那些直接 popRaw 的用例都是在 startGrab(nullptr)（不起采集线程）时调的，符合本约束
    bool popRaw(RawFrame* pOut);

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
    // 20260904 ZJH 现在只是 m_strWatchdogName 的访问器（Task 4 评审 M4）：原先每次调用都拼一次 QString，
    // onFrame() 里首帧 register 之后每帧都要 beat 一次，等于每帧一次堆分配——SDK 回调线程要求微秒级返回，
    // 这个分配是无谓的抖动。真正的值改成在构造函数里算一次、缓存进 m_strWatchdogName，onFrame() 直接用那个
    // 成员（不经过这个函数），这里保留给 stopGrab/close 等非热路径调用，语义不变、代价从「拼接」降到「返回引用/拷贝」
    QString watchdogName() const { return m_strWatchdogName; }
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
    QString                                      m_strWatchdogName;     // 20260904 ZJH 构造函数里算一次并缓存（Task 4 评审 M4），onFrame() 每帧直接用这个成员，见 watchdogName() 注释
    FrameHandler                                 m_handler;             // 20260904 ZJH 控制线程侧的记录：startGrab 存、stopGrab 清，不被任何线程读——真正消费帧的是 AcquisitionWorker 自己持有的独立拷贝（构造时整份转交，见 AcquisitionWorker.h 类注释）。留着这份只为了与 Task 4 的既有结构保持一致、方便调试时在控制线程侧看到「当前是否登记了处理器」
    std::unique_ptr<foundation::WorkerHost>      m_pHost;               // 20260904 ZJH 采集线程宿主：startGrab 里 handler 非空才建，stopGrab 里停并清空；宿主一次性，每次 startGrab 都新建（与 SimCamera 同款约定）
    // 20260904 ZJH 护 m_handler 与 m_pHost：按 ICamera.h 的线程契约，open/close/startGrab/stopGrab 只由控制线程
    // 串行调用，AcquisitionWorker 也不回读这两个成员，理论上眼下没有第二个线程会碰它们。仍然上锁是延续 Task 4
    // 定下的纪律（同 SimCamera 的 m_pHost 处理）：startGrab/stopGrab 里涉及它们的读写全部限定在极小的临界区，
    // 锁内只做「查/改指针」，锁外才调可能阻塞的 WorkerHost::stop()（等采集线程收尾，最长 3 秒）——绝不持锁跨越
    // 一次阻塞调用，这样哪怕将来真的多出一个读者，也不会因为这把锁踩中死锁
    mutable QMutex                               m_mutex;
};

}
