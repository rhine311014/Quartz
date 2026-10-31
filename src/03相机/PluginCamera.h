#pragma once
// 20260904 ZJH 插件相机包装类（S2 设计 §5.2、S2-a Task 4/5）：一个类服务所有品牌的插件相机（Hik/… 都走这条路，
// 品牌差异全部封在插件 DLL 里）。持有 vtable（插件那侧的函数表，不拥有其生命周期）、插件实例句柄 m_h、
// 块池、QuartzCameraHostApi 实例（四个宿主回调）。厂商 SDK 自己的线程回调进来时只做「反查块 → 组 RawFrame →
// 推 SPSC」三件事，绝不在回调线程里构 HImage/做重活——那会撞 HALCON 全局锁，留给采集线程去做。
// 20260904 ZJH Task 5：startGrab(handler) 在 handler 非空时另起一条 AcquisitionWorker 线程循环
// popRaw + 调 handler（HImage 构造在 handler 里，不在本类里）；handler 为空时不起线程，帧留在 SPSC 里
// 等调用方直接 popRaw（Task 4 的既有用例走这条路）
#include "CameraAbi.h"
#include "CameraSpec.h"
#include "ICamera.h"
#include "LogThrottle.h"        // 20260905 ZJH S2-b 终审修复波（I4）：m_logThrottle 的完整类型，log() 里 Warn/Error 节流用
#include "SpscRingQueue.h"
#include "WorkerHost.h"
#include <QMutex>
#include <QString>
#include <atomic>
#include <functional>   // 20261014 ZJH Q12a 评审 A-m11：用例钩子
#include <memory>

namespace quartz::vision {

class AcquisitionWorker;   // 20261013 ZJH Q10a-T5b 门铃（m_pAcqWorker）只存指针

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
// TriggerMode 切换、startGrab/stopGrab 并发（Task 5 评审 I2 补充这最后一条：即便 m_bGrabbing 已经改成只在
// vtable->startGrab 真正成功之后才置真，softTrigger 内部「查 m_bGrabbing → 调 vtable->softTrigger」这两步
// 不是原子的，若与 stopGrab 交叠，仍可能在 stopGrab 已经把 m_bGrabbing 置假、但 vtable->stopGrab 还没调用
// 完成的窄窗口里，softTrigger 一侧已经读到旧值 true 并正在调 vtable->softTrigger——两个线程同时摸同一个
// 插件句柄 m_h，C-ABI 没有承诺这种交叠是安全的）。原因：宿主的 SPSC 是单生产者队列，softTrigger 触发时插件
// 通常会在调用它的那条线程上同步产一帧（假插件 fakeSoftTrigger 就是这么做的），这条调用线程会与 SDK 自己的
// 回调/产帧线程同时往 SPSC push；两个线程同时 push 会互相覆盖写指针指向的同一个槽位，被覆盖那份 RawFrame
// 里的块永远不会被归还——是块泄漏，不只是丢帧（CameraAbi.h::QuartzCameraHostApi 注释同一份道理）。
// 四个静态转发函数（sAcquireBlock 等）在厂商 SDK 自己的线程上跑——那不是 WorkerHost 线程，没人替它装
// CrashGuard，见 onFrame() 实现里的注释
class PluginCamera : public ICamera {
public:
    PluginCamera(const QuartzCameraVTable* pVt, const CameraSpec& spec);  // 20261031 ZJH 构造：记下函数表与规格，并建插件实例（池等 open 时再建）
    ~PluginCamera() override;  // 20261031 ZJH 析构：先关相机，再销毁插件实例
    // 20260904 ZJH 显式删除拷贝（Task 4 评审 M8）：m_hostApi.pUser 在 open() 里被设成 this 并整份拷给插件，
    // 一旦拷贝出第二个 PluginCamera 对象，插件那份 pUser 仍指向原对象——原对象析构后插件回调再进来就是悬垂指针。
    // 不显式删也会被编译器隐式删（QMutex 成员不可拷贝），但写明比等编译器报一条不知所云的错误更直接
    PluginCamera(const PluginCamera&) = delete;
    PluginCamera& operator=(const PluginCamera&) = delete;  // 20261031 ZJH 禁止拷贝赋值，理由同上
    QString brand() const override;  // 20261031 ZJH 插件自报的品牌名
    QVector<CameraInfo> enumerate() override;               // 20261031 ZJH 经插件枚举这一品牌的相机
    bool open(const QString& strSerial, QString* pErr) override;  // 20261031 ZJH 打开相机：下发参数、建池，失败不留半开状态
    void close() override;           // 20261031 ZJH 停取流并让插件关相机，插件实例保留到析构
    bool setFeature(const QString& strName, const QVariant& v, QString* pErr) override;  // 20261031 ZJH 值转成文本后下发给插件
    bool getFeature(const QString& strName, QVariant* pOut, QString* pErr) override;     // 20261031 ZJH 从插件读回文本值
    bool startGrab(FrameHandler handler, QString* pErr) override;    // handler 非空才起 AcquisitionWorker；为空时帧留在 SPSC 里等 popRaw
    void stopGrab() override;  // 20261031 ZJH 停取流，剩在 SPSC 里的帧归还池
    bool softTrigger() override;  // 20261031 ZJH 转发给插件，只在取流期间有效
    std::shared_ptr<foundation::ByteBlockPool> pool() const override;  // 20261031 ZJH 块池，首次 open 成功后才有
    bool featureInfo(const QString& strName, FeatureInfo* pOut, QString* pErr) const override;   // 20260929 ZJH M9 C3
    void rememberFeature(const QString& strName, const QString& strValue) override;              // 20260929 ZJH M9 C4
    PluginCameraStats stats() const;     // 20261031 ZJH 运行计数快照
    bool runCounters(CameraRunCounters* pOut) const override;   // 20260929 ZJH M9 C5：同 stats() 的一组原子量，走接口给装配层
    bool isConnected() const override;   // 20260929 ZJH M9 C5：上提成 ICamera 的虚函数，行为不变（问插件句柄）
    // 20260904 ZJH 单消费者约束（Task 4 评审 M1）：AcquisitionWorker 运行期间只有它可以调 popRaw；
    // 控制线程只能在 stopGrab/close 把两条线程（厂商回调线程、采集线程）都 join 之后才可以调——此时
    // 采集线程已经不存在，控制线程是唯一消费者，不违反 SpscRingQueue「单生产者单消费者」的契约。
    // TestPluginCamera 里那些直接 popRaw 的用例都是在 startGrab(nullptr)（不起采集线程）时调的，符合本约束
    bool popRaw(RawFrame* pOut);
    // 20261014 ZJH Q12a 评审 A-m11 用例口子：onFrame 拿到门铃之后、敲之前调一次（空 = 不调）。用来造「回调拿着门铃时停取流」的交错；
    // 只在没有插件回调时设 / 清（同 AcquisitionWorker::setDrainedHookForTest）；生产代码不设
    static void setRingHookForTest(std::function<void()> fn);

private:
    // 20260904 ZJH C-ABI 只认裸函数指针，不认成员函数指针；四个静态转发函数把 pUser（=this）转回来后
    // 各自调同名的私有成员函数，真正的逻辑都写在成员函数里，静态函数只做「转发」这一件事
    static unsigned char* sAcquireBlock(void* pUser, unsigned long long* pnBytes);
    static void           sReleaseBlock(void* pUser, unsigned char* pBlock);  // 20261031 ZJH 静态转发：还块
    static void           sOnFrame(void* pUser, const QuartzRawFrameC* pFrame);  // 20261031 ZJH 静态转发：交帧
    static void           sLog(void* pUser, int nLevel, const char* szMsg);      // 20261031 ZJH 静态转发：插件日志

    unsigned char* acquireBlock(unsigned long long* pnBytes);                    // 20261031 ZJH 从池里借一块，容量经 pnBytes 交回
    void           releaseBlock(unsigned char* pBlock);  // 20261031 ZJH 把插件没用上的块还回池
    void           onFrame(const QuartzRawFrameC* pFrame);                       // 20261031 ZJH 组 RawFrame 推进 SPSC，再敲门叫醒采集线程
    void           log(int nLevel, const char* szMsg);   // 20261031 ZJH 插件日志转进 Logger（告警与错误节流）

    // 20260904 ZJH setFeature() 与 open() 步骤③都要把一条特征下发给插件，区别只是 setFeature() 多一步
    // QVariant→QString 的转换；转换完之后走的是同一条路，抽出来避免两处各写一遍 vtable->setFeature 的调用样板
    bool applyFeatureString(const QString& strName, const QString& strValue, QString* pErr);
    QString logTag() const { return QStringLiteral("Cam:") + m_spec.strName; }         // 20260904 ZJH 日志与看门狗共用的前缀，两处分开是因为看门狗的 worker 名习惯全小写（WorkerHost 的既有命名风格）
    // 20260904 ZJH 现在只是 m_strWatchdogName 的访问器（Task 4 评审 M4）：原先每次调用都拼一次 QString，
    // onFrame() 里首帧 register 之后每帧都要 beat 一次，等于每帧一次堆分配——SDK 回调线程要求微秒级返回，
    // 这个分配是无谓的抖动。真正的值改成在构造函数里算一次、缓存进 m_strWatchdogName，onFrame() 直接用那个
    // 成员（不经过这个函数），这里保留给 stopGrab/close 等非热路径调用，语义不变、代价从「拼接」降到「返回引用/拷贝」
    QString watchdogName() const { return m_strWatchdogName; }
    // 20260905 ZJH 终审修复波（I2）：周期公式已按 S2 设计 §5.4 定案，定义见 .cpp——这里只算 Watchdog 登记用的
    // 周期数；真正的"掉线判据"（连续模式下无帧超过 3 倍周期算掉线）仍是 S2-b 的 CameraSupervisor 要实现的事，
    // 本类只负责让连续模式下的心跳周期符合 §5.4 定下的公式
    int     watchdogPeriodMs() const;
    // 20260904 ZJH 把 SPSC 里当前的帧全部弹出归还池（Task 5 评审 I3）：三处共用——stopGrab 正常路径、
    // startGrab 里 vtable->startGrab 失败的回滚、close() 的兜底。原来是三份几乎一样的 while 循环，
    // 抽出来一处改全改，不会漏改其中一份
    void drainSpscToPool();

    const QuartzCameraVTable*                  m_pVt;        // 20260904 ZJH 插件那侧的函数表，不拥有它的生命周期（CameraPluginHost 常驻持有，绝不 FreeLibrary）
    CameraSpec                                  m_spec;                // 20261031 ZJH 相机规格：方案里这台相机的配置副本
    void*                                       m_h = nullptr;         // 插件实例句柄，来自 m_pVt->create()
    QuartzCameraHostApi                         m_hostApi{};           // 20260904 ZJH open() 时填好交给插件；插件在 open() 内部会把它整份拷走，之后我们这份不再被插件读
    std::shared_ptr<foundation::ByteBlockPool>  m_pPool;               // 20260904 ZJH 首次 open() 成功才创建；一旦创建，close() 也不清空——帧可能持着池活得比相机久（Frame::pKeepAlive 同款道理）
    foundation::SpscRingQueue<RawFrame>         m_spsc;                // 容量在构造时按 spec.nPoolBlocks 定，见 .cpp 的 spscCapacityFor
    std::atomic<bool>                           m_bOpen{false};        // 20261031 ZJH 是否已成功打开
    // 20260929 ZJH M9 C3（裁定 M9-b）：插件按 1.1 头编译（函数表 ≥ 1.1 大小）——帧结构带像素格式两字段、函数表有 getFeatureInfo。
    // 1.0 插件的帧只按 Mono8 读，绝不碰它帧结构的尾部（那里是插件栈上的填充字节）
    bool                                        m_bV11 = false;
    std::atomic<bool>                           m_bGrabbing{false};      // 20260904 ZJH 只在 vtable->startGrab 真正返回 0 之后才置真（Task 5 评审 I2）；softTrigger() 就靠它判断「现在允许触发」
    std::atomic<bool>                           m_bStarting{false};      // 20260904 ZJH startGrab() 的防重入哨兵（Task 5 评审 I2），与 m_bGrabbing 分开：函数一进来就置真、任何 return 路径都清回假，只圈住「正在执行 startGrab 这个函数」的窗口，见 startGrab() 实现注释
    std::atomic<bool>                           m_bTriggerMode{false};   // 20260904 ZJH 跟随最近一次 TriggerMode 特征值；当前 softTrigger() 不靠它判断（直接问插件），留给以后需要「不问插件就知道当前触发模式」的调用方用
    // 20260905 ZJH 终审修复波（I2）：原来的单一门闩 m_bCbThreadReady 拆成两个——CrashGuard 装没装、看门狗
    // 登没登记，是两件不同的事，不该共用一次性判断。CrashGuard 只认"这是不是这条回调线程第一次进 onFrame"，
    // 与触发模式无关，任何一条厂商回调线程都要装；看门狗登记只在连续模式下才做（S2 设计 §5.4：硬触发/软
    // 触发下没有帧是正常工况，登记了会被巡检线程按"太久没心跳"误判 Warn/Alarm），且触发模式切换时要能重新
    // 判断（见 applyFeatureString 里 TriggerMode 分支），拆开后两件事各自独立复位，互不牵连
    std::atomic<bool>                           m_bCbGuardInstalled{false};      // 回调线程第一次进 onFrame 时装 CrashGuard 的门闩，见 onFrame() 实现注释
    std::atomic<bool>                           m_bCbWatchdogRegistered{false};  // 看门狗是否已登记（仅连续模式登记），见 onFrame()/applyFeatureString() 实现注释
    std::atomic<quint64>                        m_nFrames{0};                    // 20261031 ZJH 交出来的帧数
    std::atomic<quint64>                        m_nLostPacket{0};                // 20261031 ZJH 累计丢包
    std::atomic<quint64>                        m_nPoolStarved{0};               // 20261031 ZJH 借不到块而丢的帧数
    std::atomic<quint64>                        m_nSpscDropped{0};               // 20261031 ZJH SPSC 满而丢的帧数
    std::atomic<qint64>                         m_nLastFrameUs{0};           // 20261031 ZJH 最近一帧的主机时刻，0 = 还没出过帧
    std::atomic<int>                            m_nWatchdogPeriodMs{3000};   // 20260929 ZJH M9 C4：startGrab 时按 m_spec 算好，采集回调只读它（不碰 m_spec）
    QString                                      m_strWatchdogName;     // 20260904 ZJH 构造函数里算一次并缓存（Task 4 评审 M4），onFrame() 每帧直接用这个成员，见 watchdogName() 注释
    std::unique_ptr<foundation::WorkerHost>      m_pHost;               // 20260904 ZJH 采集线程宿主：startGrab 里 handler 非空才建，stopGrab 里停并清空；宿主一次性，每次 startGrab 都新建（与 SimCamera 同款约定）
    // 20261013 ZJH Q10a-T5b 门铃：本次会话的采集线程对象（归 m_pHost；没起采集线程 = 空），onFrame 推完 SPSC 敲它（AcquisitionWorker::ring）。
    // 只在 vtable->startGrab 之前登记、vtable->stopGrab 返回之后（插件不再回调）注销，所以敲门期间它与它的线程一定活着。
    // 20261014 ZJH Q12a 评审 A-m11：「插件不再回调」挡不住在调用方线程上同步产帧的插件（softTrigger 与 stopGrab 交错）——
    // onFrame 读到门铃之后、敲之前，采集线程可能已停、对象已析构。所以注销改成 unregisterDoorbell()：摘下来之后等在途的敲门（m_nRingInFlight）走完。
    // 这几处原子操作一律用缺省的顺序一致（读门铃与在途计数、摘门铃与等在途是 Dekker 式的两两交叉，获取 / 释放不够）
    std::atomic<AcquisitionWorker*>              m_pAcqWorker{nullptr};
    std::atomic<int>                             m_nRingInFlight{0};   // 20261014 ZJH Q12a 评审 A-m11：onFrame 里拿着门铃、还没敲完的回调数
    // 20261014 ZJH Q12a 评审 A-m5 / B-m2：延迟探针的键（= 相机名）构造时缓存一份——onFrame 在回调线程上用，不读 m_spec（m_spec 只在控制线程读写）
    QString                                      m_strProbeKey;
    // 20261014 ZJH Q12a 评审 A-m11：摘门铃（换成空）并等在途的敲门走完，交回摘下来的那个（空 = 没登记过）。控制线程调；之后可以安全地叫醒并停采集线程
    AcquisitionWorker* unregisterDoorbell();
    // 20260904 ZJH 只护 m_pHost（Task 5 评审 M6 删了原来同护的 m_handler：那份拷贝只存不读，是无谓的复制——
    // 真正消费帧的是 AcquisitionWorker 构造时拿到的独立副本）。按 ICamera.h 的线程契约，open/close/
    // startGrab/stopGrab 只由控制线程串行调用，理论上眼下没有第二个线程会碰 m_pHost。仍然上锁是延续 Task 4
    // 定下的纪律（同 SimCamera 的 m_pHost 处理）：startGrab/stopGrab 里涉及它的读写全部限定在极小的临界区，
    // 锁内只做「查/改指针」，锁外才调可能阻塞的 WorkerHost::stop()（等采集线程收尾，最长 3 秒）——绝不持锁跨越
    // 一次阻塞调用，这样哪怕将来真的多出一个读者，也不会因为这把锁踩中死锁
    mutable QMutex                               m_mutex;
    // 20260905 ZJH S2-b 终审修复波（I4，设计 §8-3）：log() 里 Warn/Error 两级的实例级节流——插件掉线/超时期间
    // 厂商回调可能连续密集地报同一句告警，不节流会把 Logger 队列刷满，真正新出现的问题反而被 droppedCount
    // 吞掉。窗口 1'000'000us=1s：比 LogThrottle.h 默认的 5s 窗口更短，相机告警比判定算子的 NG 状态更需要
    // 及时看到"最新一条"，1s 足够压掉高频重复又不会让人等太久看到下一条。
    // 20260906 ZJH 修复轮 2（I2）：上一条注释里「只被厂商回调这一条线程驱动」不成立——回调线程与控制线程
    // （stopGrab 超时告警）都会来，故加锁。反例：hikStopGrab()（控制线程，PluginCamera::stopGrab() 里调）
    // 等 nInCallback 归零最长等 2000ms，超时会在控制线程打一条 level 3 Error（HikCamera.cpp 的 hikStopGrab 末尾）；这个
    // 等待窗口期间，厂商回调线程仍可能正卡在 hikImageCallback 里打一条 level 2 Warn（HikCamera.cpp 里块长不符那一支）——
    // 两条线程可能同时调本类 log()，从而并发调 m_logThrottle.shouldLog()，其内部 QHash 的插入/查找不是
    // 线程安全操作，无锁并发是数据竞争（UB，可能崩溃或表结构损坏）。m_logMutex 只护 shouldLog() 这一次
    // QHash 操作，真正的 QZ_LOGW/E 调用留在锁外——Logger 自己的队列已经是线程安全的，没必要、也不应该在
    // 持锁时调用它，避免把日志子系统可能的阻塞行为引入这把本该是纯内存操作的窄锁
    LogThrottle                                  m_logThrottle{1'000'000};
    QMutex                                        m_logMutex;   // 护 m_logThrottle，见上面注释
};

}
