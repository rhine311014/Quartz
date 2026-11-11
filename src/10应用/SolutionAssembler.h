#pragma once
#include "CameraPluginHost.h"   // 20260904 ZJH Task 6：build() 按品牌问宿主要函数表；构造期传入，指针不拥有
#include "CameraSpec.h"         // 20260905 ZJH S2-b：CameraRuntime 按值存一份 spec，供 collectStats/restartCamera 读，需要完整类型
#include "CommPool.h"            // 20260913 ZJH M4-P4：m_commPool 按值持有，需要完整类型
#include "CameraSupervisor.h"   // 20260905 ZJH S2-b Task 2：m_pSupervisor 的完整类型；StateFn 出现在 setCameraLinkCallback 的公开签名里，也需要完整类型
#include "Frame.h"   // 20260903 ZJH Ruling 15：FanoutTarget 直接点名 abi::TriggerSource，不指望靠 RunRecord.h 传递可见
#include "FrameClock.h"        // 20260909 ZJH U1-e A：m_mapClocks 里 unique_ptr 的被指类型，析构点在本头文件的隐式析构里，需要完整类型
#include "FrameArrivalBoard.h"  // 20261014 ZJH Q10c-T2：帧到达通知（m_pArrivals 的被指类型）
#include "ICamera.h"            // 20260904 ZJH Task 6：m_mapCameras/camera() 现在认接口，不再认 SimCamera 具体类型
#include "IRunPersist.h"        // 20260927 ZJH ① 结果落库：落盘出口的纯虚接口（实现在 10应用/存储，宿主不注入）
#include "IoDevice.h"           // 20260929 ZJH M9 C6b：m_mapIo 里 unique_ptr 的被指类型
#include "IoPluginHost.h"       // 20260929 ZJH M9 C6b：setIoHost 的参数
#include "MotionDevice.h"       // 20261014 ZJH Q11b-T2：m_mapMotion 里 unique_ptr 的被指类型
#include "MotionPluginHost.h"   // 20261014 ZJH Q11b-T2：setMotionHost 的参数
#include "TowerLight.h"         // 20260929 ZJH M9 C6b：m_pTower 的被指类型
#include "RunRecord.h"
#include "RuntimeStats.h"       // 20260905 ZJH S2-b：collectStats() 的返回类型
#include "SimCamera.h"
#include "Solution.h"
#include "StationRunner.h"
#include "ToolRegistry.h"
#include <QMap>                 // 20261010 ZJH Q1 装配：m_mapExtraTeardown
#include <QMutex>               // 20260905 ZJH S2-b：m_cameraCtrlMutex/m_statsMutex
#include <QPair>
#include <QString>
#include <QStringList>
#include <QThreadPool>          // 20261013 ZJH Q10a-T2：并行软触发的专用触发线程池（线程常驻）
#include <QVector>
#include <atomic>               // 20261021 ZJH HC13-P2：m_nLifecycleDepth
#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace quartz::app {

// 20260903 ZJH 组合根的 v1（10应用 README 的 CompositionRoot 在主从落地时再拆）：把方案装成「相机 → 工位」对象图。
// 20260929 ZJH 规范审查 P2-a：CompositionRoot 最终没有单独成类——主从落地时拆出的是 LinkAssembler，组合根就是 main.cpp
// （与无头模式 HeadlessRunner），10应用 README 已按现状改写
// 20260904 ZJH Task 6：每个相机名一台相机对象——CameraSpec::isSim() 为真时是 SimCamera（S1 语义一字不改），
// 否则按 spec.strBrand 问 CameraPluginHost 要函数表建 PluginCamera（S2）。每个 executor==local 的工位一个
// StationRunner，相机帧扇出到所有列出它的工位（同一个 FramePtr 进多条队列，帧不可变所以安全）。
// slave:* 工位记日志跳过（S4）
class SolutionAssembler {
public:
    // 20260904 ZJH Task 6：pCamHost 缺省空指针——只测 Sim 路径的既有调用方不用为每处构造都现造一个宿主；
    // build() 遇到非 Sim 相机时才会用到它（找不到就报错失败，见 build() 实现）
    explicit SolutionAssembler(vision::ToolRegistry& registry, const vision::CameraPluginHost* pCamHost = nullptr);
    ~SolutionAssembler();  // 20261031 ZJH 析构：先停全部、关 IO 与运动设备，再按声明逆序拆成员
    SolutionAssembler(const SolutionAssembler&) = delete;  // 20261031 ZJH 不可拷贝：独占相机、工位等对象，好几处回调裸捕获 this
    SolutionAssembler& operator=(const SolutionAssembler&) = delete;  // 20261031 ZJH 不可赋值

    // 20261031 ZJH 按方案装配：开相机、建工位、接扇出与触发、建通道池，失败整体回滚
    bool build(const vision::Solution& solution, const vision::SimCameraConfig& camTemplate, QString* pErr);
    // 20260903 ZJH 终审 I4：§5.6 热更新链的中间一跳。方案侧 setParam 校验修正过之后要有人把值转给对应工位的运行实例，
    // 否则「属性表改值 → 下一轮生效」这条链在装配层断掉，界面只能自己去持 StationRunner*，绕过分层。
    // build() 成功之后调一次。生命周期只有一个方向的要求（定向复审）：本类**不保存** Solution 引用，只把一个
    // 裸捕获 this 的回调装进 solution，所以**装配器必须比 solution 活得久**——声明顺序上装配器排在方案之前
    void bindSolution(vision::Solution& solution);
    bool startAll(QString* pErr);   // 20260903 ZJH 先起工位再起相机取流：帧不会丢进没人消费的队列
    void stopAll();                 // 20260903 ZJH 先停相机（源）再停工位
    // 20261015 ZJH Q13a-T2 产线停机（MERLIC Halted：资源释放、可安全断电）：停 + 把装配容器整个拆掉——相机、IO、运动设备、通道关掉，
    // 回到「从未 build 过」。之后只有重新 build（复位）能回来。调用方先让对位 / 主从放手（见 LineSteps 的 lineRelease）
    void releaseAll();
    // 20260904 ZJH 缺陷 2：界面的「启动/停止」按钮要按当前状态决定按下去做哪件事、按钮上写什么字，得有人能答
    // 「现在跑没跑」。返回的就是 startAll/stopAll 各自维护的那个标志，不另开一套状态。只在控制线程（界面主线程）
    // 读写：startAll/stopAll 本来就要求串行调用（见 ICamera.h 的线程契约），这里不额外加同步
    bool started() const { return m_bStarted; }
    // 20260927 ZJH ③ P2（试跑真发）：**每一次真的启动**（没在运行时的 startAll）之前先调它。组合根挂「试跑真发复位」：
    // 开机、运行画面启动、换型启动、应用到运行、标定重装、从机收推送流程……全都经 startAll，挂在这一处一次盖住，
    // 不必逐个启动回调去挂（评审指出逐个挂漏了应用到运行与标定重装两条路：试跑自有池会与产线池对同一台 PLC 各连一条，
    // 串口主站则被试跑池占着 COM 口、产线那条一直重连）。已在运行时 startAll 直接返回，不调
    void setBeforeStartHook(std::function<void()> fn) { m_fnBeforeStart = std::move(fn); }
    // 20260927 ZJH ① 结果落库：包一层——每条记录先交落盘出口（setPersist 注入了的话，try/catch(...) 兜住），再交这里给的回调
    void setPublisher(vision::RecordPublisher fn);
    // 20261015 ZJH Q13d-T4：开放标记改了（方案回调热换完运行器清单之后）再调这一个——组合根重算结果区清单。界面线程上调；空 = 不调
    void setExposesListener(std::function<void()> fn) { m_fnExposesListener = std::move(fn); }
    // 20260927 ZJH ① 结果落库（设计 §1、修订 v2 R6–R10）：落盘出口由组合根注入（不拥有，必须比装配器活得久）。
    // 注入之后：build() 开头等它把写图队列清空、逐个工位与新建的相机告诉它（来源判定）、每台相机多配它要的在途块数，
    // setPublisher 包一层先交它。GUI 与无头都注入；宿主 DLL 不注入 ⇒ 不落盘，也就不背 Qt6Sql。build() 之前调
    void setPersist(IRunPersist* pPersist) { m_pPersist = pPersist; }
    // 20261109 ZJH CPK 统计 P3（设计「P3 定」origin）：组合根补登一个工位的落盘来源（覆盖 build() 里登的）——对位工位（装配节拍来源）build() 只能先登成文件来源，
    // AssemblyAssembler 认得装配定义，按拍照位置用的相机补登（真相机 = camera 行）。没注入出口时什么都不做
    void notePersistStation(const QString& strStation, bool bFileSource, const QStringList& lstCameras) {
        if (m_pPersist) m_pPersist->noteStation(strStation, bFileSource, lstCameras);   // 20261109 ZJH 转给出口（它按工位名覆盖）
    }
    // 20260929 ZJH M9 C6b（设计 §1「C6 细化」）：IO 与光源设备。IO 插件宿主由组合根注入（不拥有，可空；方案 io 段有设备时 build() 问它要函数表）。
    // build() 按方案 io 段建好设备（先于工位）：IO 触发的工位接到输入沿、结果信号的工位每条记录打 OK / NG 脉冲、配了塔灯就随起停与报警点灯
    void setIoHost(const vision::IoPluginHost* pHost) { m_pIoHost = pHost; }
    vision::IoDevice*   ioDevice(const QString& strName);   // 装配好的 IO 设备（设备窗口 IO 页、用例）；没有返回空
    // 20261014 ZJH Q11b-T2（设计 docs/superpowers/specs/2026-10-14-quartz-q11b-motion-plugins-design.md §3）：运动控制器。插件宿主由组合根注入（不拥有，可空）；
    // build() 按方案 motion 段开设备（先于工位；没有宿主 / 品牌 / 打不开 → 装配失败并点名）。装配工位的运动输出「运动插件」按名字借用设备
    void setMotionHost(const vision::MotionPluginHost* pHost) { m_pMotionHost = pHost; }
    vision::MotionDevice* motionDevice(const QString& strName);   // 20261014 ZJH 装配好的运动设备（装配工位、设备窗口运动页、用例）；没有返回空
    // 20261014 ZJH Q11b 评审 A-S2（裁定 Q11b-R10）：手动停止锁存（按设备名）。置位期间这台设备的下发一律拒（装配工位、精度体检回起点、点动、PLC 重发），
    // 设备窗口「解除停止」才清；跨重装保留（重装后同名设备照样锁着）。只在控制线程读写
    void setMotionHeld(const QString& strName, bool bHeld);
    bool isMotionHeld(const QString& strName) const { return m_setMotionHeld.contains(strName); }  // 20261031 ZJH 这台设备此刻是否被手动停止锁住
    vision::TowerLight* towerLight() { return m_pTower.get(); }  // 20261031 ZJH 装配好的塔灯（没配为空）
    void setTowerAlarm(const QString& strSource, bool bOn);    // 组合根转来的报警（报警中心有未确认的）；没配塔灯什么都不做
    // 20260913 ZJH M4-P4：本方案的通道池（`RunContext::pComm` 的生产来源）。build() 按 Solution::comm
    // 段建好，每个本地工位在 build() 里拿到它的指针；startAll/stopAll 按「通道先起、后停」的顺序管它。
    // 界面（设备页）也从这里取通道名与链路状态
    comm::CommPool&       commPool() { return m_commPool; }
    const comm::CommPool& commPool() const { return m_commPool; }  // 20261031 ZJH 只读版本
    // 20260914 ZJH HC7：从机握手时要在 HelloAck 里回报**本机已加载的算子类型名**，
    // 主机推方案前逐节点比对（架构文档 §8.4）。注册表是这份清单的唯一出处
    const vision::ToolRegistry& registry() const { return m_registry; }

    // 20260914 ZJH HC9：给相机帧盖件号。一次相机触发 = 一件，所以戳在**帧**上——
    // 一台相机喂多个工位时那几个工位本来就该拿同一个号。返回 0 表示「未知」（与不接这个
    // 回调时完全一样）。在**相机回调线程**上被调，实现方必须线程安全。
    // 装配层自己不知道件号从哪来（硬触发从机靠主机对齐，单机靠 PLC），所以做成注入
    using PartStampFn = std::function<quint64(const QString& strCamera)>;
    void setPartStamp(PartStampFn fn) { m_partStamp = std::move(fn); }  // 20261031 ZJH 组合根注入，build 之前调
    QStringList stationNames() const;                    // 20261031 ZJH 本地工位名清单
    vision::StationRunner* runner(const QString& strStation);               // 20261031 ZJH 按名取工位运行器（没有返回空）
    vision::ICamera* camera(const QString& strCamera);   // 20260904 ZJH Task 6：返回类型从 SimCamera* 放宽成 ICamera*——要具体类型的调用方自己 dynamic_cast
    static int halconThreadsPerStation(int nStations, int nReserved = 0);   // 20260903 ZJH 核数 / 工位数，最小 1（spec §9 预算）。20261015 ZJH Q12b 评审 A：实现取的是逻辑处理器数（QThread::idealThreadCount），不是物理核数
    // 20261029 ZJH 审核 A6-3 / A2-18：nReserved = 先扣掉的非工位 HALCON 线程预留（常驻试跑线程各自设的 tsp_thread_num 之和）；扣完再按工位数分，最小 1。
    // 20261029 ZJH 不扣的话工位分满全部逻辑处理器、再加试跑线程的预留就超核数，后设的线程 tsp_thread_num 静默落空（读回 -1，按全局 thread_num 跑）
    // 20261029 ZJH 组合根告诉装配器要扣多少（常驻试跑线程数 × 每条的预算，见 main.cpp）；缺省 0 = 不扣（无头、用例）
    void setHalconReservedThreads(int nReserved) { m_nHalconReserved = nReserved < 0 ? 0 : nReserved; }
    int  halconReservedThreads() const { return m_nHalconReserved; }   // 20261029 ZJH 此刻的预留
    int  lastHalconThreads() const { return m_nLastHalconThreads; }    // 20261029 ZJH 上一次 build 给每条本地工位线程的预算（0 = 还没 build 过；诊断与用例用）
    // 20260904 ZJH Task 6：触发模式 → 有序（特征名,值）序列，纯函数，是 TestTriggerWiring 的被测对象——独立于
    // build()/startAll() 之外单测，不用真造一台相机就能验证四种模式各自的下发内容与先后顺序
    // 20260929 ZJH M9 C4：加边沿与延时（缺省 = 上升沿、不延时，老调用方逐字不变）。延时 > 0 时在触发源之后追加 TriggerDelay
    static QVector<QPair<QString, QString>> triggerFeatureSequence(vision::TriggerMode mode, const QString& strTriggerLine,
                                                                   const QString& strActivation = QStringLiteral("RisingEdge"), int nDelayUs = 0);

    // 20260913 ZJH HC1-T4（HC1 设计 §3.3）：池块数公式，抽成纯函数以便脱开真相机单测。
    // nBase = 方案显式写的 poolBlocks，或派生值 nQueueCap×2+4；nConsumers = 真正消费这台相机的工位数
    // （文件/文件夹来源的工位不算，见 build() 里 frameSourceOf 那一段）。
    //
    // 修的是 U1-c 终审记下的延后项 M-8：一台相机喂 N 个工位时，**每个工位有自己一条满队列**，
    // 而旧公式 nBase + 2×N + 2 只按一条队列算。最坏持有逐项——
    //   每个消费工位：队列容量 + 正在跑的 1 + 显示节流器最新一条 1 + 运行画面缓存 1 + 网格那一格 1
    //   与工位数无关：桥已投递未消费 4（SignalBridge::kMaxInFlight）+ 编辑器预览 1
    //   （20261111 ZJH S5 撤窗：原来还有「节点设置窗口 1」，窗口没了，常数项 6 → 5、下面公式的 +4 → +3）
    // 即需求 = N × (队列容量 + 4) + 5。N=4、容量 4 时需求 37 块（撤窗前 38），旧公式只给 22 块（撤窗前同），差的不是余量，
    // 是采集侧真的借不到块、真的丢帧。
    //
    // 写成 nBase + (N-1)×(cap+4) + 3 而不是直接 N×(cap+4)+5，是为了让 N=1 **逐字**退化成旧式
    // nBase+2×1+1（20261111 ZJH S5 撤窗前是 +2）：三个出货示例方案都是一相机一工位，它们的池块数除了撤窗少的那一块，
    // 不因为这次修缺陷而变
    // 20260927 ZJH ① 结果落库：第四个参数是落盘出口要的本相机在途块数 K（缺省 0 ⇒ 出货方案的池块数逐字不变）
    static int poolBlocksFor(int nBase, int nQueueCap, int nConsumers, int nPersistInFlight = 0);

    // 20260913 ZJH HC1-T4：装配期内存闸门。缺省 = 物理内存的 60%，可用环境变量 QUARTZ_MEM_BUDGET_MB
    // 覆盖（压测与 CI 用）。build() 每开完一台相机就累加它的池字节数立即比对——插件相机的块大小要
    // open() 之后才问得出来，逐台检查把超额控制在**一台相机**之内，不会为了做检查反而先把内存吃光。
    // 超限当场失败、作用域守卫回滚，报文点名相机并说清楚该调哪个旋钮：
    // 在装配期说「装不下」，远好过在凌晨三点被系统杀掉进程
    void           setMemoryBudgetBytes(quint64 nBytes) { m_nMemoryBudgetBytes = nBytes; }
    quint64        memoryBudgetBytes() const { return m_nMemoryBudgetBytes; }  // 20261031 ZJH 当前内存闸门上限（字节）
    static quint64 defaultMemoryBudgetBytes();  // 20261031 ZJH 缺省上限：环境变量优先，否则物理内存的 60%

    // 20260913 ZJH HC4-T1：帧持有者账的三个开关（HC4 设计 §2）。装配层自己不知道界面在不在跑、
    // 出口有没有接，得由组合根告诉它。缺省值刻意是「界面在跑、两条出口都没启用」——
    // 那正是 HC1 既有的记账口径，出货方案的池块数与判定一个都不变。
    // 接出口的人（M3-T1 存图、界面线接显示出口）负责在 build() 之前把对应的开关打开，
    // 否则账里少一大块，池会被出口悄悄吃干净
    // 20260927 ZJH ① 结果落库：原来的 setPersistCapacity（生产代码从没调过）去掉——落盘出口的份额改由 setPersist 注入的
    // IRunPersist::inFlightReserve() 给，按相机算（帧账里一行「落盘出口在途（本相机上限）」）
    void setGuiHolders(bool bOn) { m_bGuiHolders = bOn; }
    void setDisplayOutlet(bool bOn) { m_bDisplayOutlet = bOn; }  // 20261031 ZJH 显示出口开了，帧账多算显示那几块

    // 20260905 ZJH S2-b：相机级启停，startAll/stopAll 与监视器的重连共用；四个函数都在 m_cameraCtrlMutex 内执行整段，
    // 保证 ICamera 契约要求的「控制调用串行」在主线程与监视线程之间也成立
    bool startCamera(const QString& strCamera, QString* pErr);    // 触发序列下发 + startGrab（扇出 lambda 同 startAll）
    void stopCamera(const QString& strCamera);                    // stopGrab
    bool restartCamera(const QString& strCamera, QString* pErr);  // stopGrab → close → open(serial) → startCamera
    vision::RuntimeStats collectStats();                          // 任意线程可调（各统计源自带锁/原子）；本头文件里其它 vision 类型都显式加 vision:: 前缀（无 using namespace），这里跟随同一惯例
    void setCameraState(const QString& strCamera, const QString& strState, int nAttempt, int nReconnects);   // 监视器写
    // 20260905 ZJH S2-b Task 2：CameraSupervisor 的状态回调经本类转一手（先 setCameraState 落盘，再转发这里）；
    // Task 3 的 AlarmBridge 靠它把 Reconnecting/Connected 变化接到告警面板。
    // 20260905 ZJH 评审修复轮 1（I3）：可以在任意时刻设置——不再要求"控制线程在装配阶段调用、不与监视线程
    // 并发"这条口头约定（那条约定本身没有任何机制保证：监视线程随时可能已经在跑，调用方却还没来得及设置）。
    // 内部与 attachSupervisor() 里的转发点共用 m_statsMutex 加锁，见 .cpp 两处实现
    void setCameraLinkCallback(vision::CameraSupervisor::StateFn fn);

    // 20260929 ZJH M9 C4（裁定 M9-f）：在线改一台相机的**即时参数**（曝光、增益、触发延时等不改负载大小的）。相机控制锁内直写，
    // 成功后同步进运行期配置副本（本类的 CameraRuntime::spec 与相机自己的 spec）——断线重连照副本重放，不会回退成方案原值。
    // **结构参数**（像素格式、ROI、合并 / 抽样）拒绝：要存方案后重建相机对象（池只建一次）；**触发三键**拒绝：归工位触发配置管
    bool setCameraFeature(const QString& strCamera, const QString& strKey, const QString& strValue, QString* pErr);
    bool cameraFeature(const QString& strCamera, const QString& strKey, QVariant* pOut, QString* pErr);                // 控制锁内读
    bool cameraFeatureInfo(const QString& strCamera, const QString& strKey, vision::FeatureInfo* pOut, QString* pErr);  // 控制锁内读描述
    static bool isStructuralFeature(const QString& strKey);   // 改负载大小的参数
    static bool isTriggerFeature(const QString& strKey);      // TriggerMode / TriggerSource / TriggerActivation
    // 20260929 ZJH M9 C4：预览一台相机（设备页与运行画面的预览共用）。控制锁内：停检测取流 → TriggerMode=Off → 按预览回调取流，
    // 并记下「这台在预览」——断线重连（restartCamera）时照样接预览，不再被换回检测回调（原来预览会无声中断）；
    // endPreview：停预览取流，**产线在跑才**按工位触发接回检测，停着就留停着（原来退预览总会把相机拉起来、帧推进没人消费的队列）。
    // 帧由本类建好（带池保活）再交给回调，回调在相机采集线程上跑
    using PreviewFrameFn = std::function<void(const abi::FramePtr&)>;
    bool beginPreview(const QString& strCamera, PreviewFrameFn fnFrame, QString* pErr);  // 20261031 ZJH 起预览：停检测取流，按预览回调取流
    bool endPreview(const QString& strCamera, QString* pErr);  // 20261031 ZJH 退预览：产线在跑才接回检测
    bool isPreviewing(const QString& strCamera);               // 20261031 ZJH 这台相机是否在预览（死等控制锁）

    // ---------------- 20261005 ZJH BV 对位 P1-4A：对位引擎用的三样（尾部追加） ----------------
    // 控制锁的缺省等待：引擎线程上的调用不能被重连（restartCamera 持锁可达数秒）无限期卡住（S-RT-02：所有等待都有上限）
    static constexpr int kAlignLockWaitMs = 1000;
    // 20261005 ZJH 临时改一台相机的即时参数（按候补模板切曝光 / 增益）：控制锁内直写，**不** rememberFeature、**不**进运行期副本——
    // 断线重连照方案值（或 setCameraFeature 改过的值）重放，不会把最后一次候补的曝光粘成「相机参数」（BV 的五个 SwitchTo*SearchShutter
    // 也只写相机、不改相机参数）。触发键与结构键一律拒（同 setCameraFeature）。控制锁 nLockWaitMs 内拿不到就失败并说明。任意线程可调
    // 20261006 ZJH P1-4D：多一个可选出参 pbLockBusy——失败是因为控制锁没拿到时置真（其余失败置假）。
    // 组合根的位置端口按 ≤50 ms 一片反复试、片间看停止标志（S-RT-02），要分得清「锁忙再试」与「别的原因、试也白试」
    bool setCameraFeatureTransient(const QString& strCamera, const QString& strKey, const QString& strValue, QString* pErr,
                                   int nLockWaitMs = kAlignLockWaitMs, bool* pbLockBusy = nullptr);
    // 20261005 ZJH 控制锁内给一台相机发一次软触发：与断线重连、预览切换、起停串行（ICamera 契约：softTrigger 不得与 stopGrab / close 交叠）。
    // 共用相机「戳一次、几个工位共享同一帧」：先对各工位 requestRun(bFire=false) 上膛，再按相机调这里一次。
    // 拒：控制锁 nLockWaitMs 内拿不到、相机不存在、正在预览（检测取流已摘下）、相机的消费工位不是软触发 / IO 触发、相机拒绝触发。
    // 约定：被对位引擎这样触发的相机，引擎是它唯一的触发者（插件相机「只许一条触发线程」）——别再给这些工位接 IO 沿或界面单次触发
    // 20261006 ZJH P1-4D：pbLockBusy 同 setCameraFeatureTransient
    bool triggerCamera(const QString& strCamera, int nLockWaitMs, QString* pErr, bool* pbLockBusy = nullptr);
    // 20261013 ZJH Q10a-T2 一台相机这一拍触发的结果
    struct CameraFireResult {
        QString strCamera;       // 相机名（与请求名单同序）
        bool    bOk = false;     // 戳出去了
        qint64  nTrigUs = 0;     // 戳之前那一刻（主机单调时钟，foundation::nowUs；没戳 = 0）
        QString strErr;          // 没戳出去的原因（已翻译）
    };
    // 20261013 ZJH Q10a-T2（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §1、裁定 Q10a-R1）：一拍多台相机一起戳——
    // 控制锁拿一次，锁里逐台做 triggerCamera 的预检，通过的交给专用触发线程池同时戳（全部就位再一起放行），全部回来才放锁；只有一台时在调用线程戳。
    // 返回假 = nLockWaitMs 内拿不到锁（*pbLockBusy 置真、*pOut 不动、一台都没戳）；返回真时 *pOut 与 lstCameras 同序逐台给结果（名单去重是调用方的事）。
    // 约定同 triggerCamera：这些相机的唯一触发者是调用方（每台相机同一时刻只有一条线程在戳）
    bool triggerCameras(const QStringList& lstCameras, int nLockWaitMs, QVector<CameraFireResult>* pOut, bool* pbLockBusy = nullptr);
    // 20261013 ZJH Q10a-T4（设计 §2、裁定 Q10a-R2 / R3）：在硬触发同步的输出线上打一个脉冲（接在这根线上的相机同一刻曝光）。缺省调方案里那台 IO 设备的
    // pulseOutput（不阻塞；IO 设备自身线程安全，不进相机控制锁）；用例用 setSyncPulseFn 换成「给接在这根线上的假相机各戳一下」（一根假线）。失败返回假并写 *pErr
    bool pulseSyncLine(const QString& strDevice, int nLine, int nPulseMs, QString* pErr);
    using SyncPulseFn = std::function<bool(const QString& strDevice, int nLine, int nPulseMs, QString* pErr)>;  // 20261031 ZJH 打同步脉冲的函数形状（用例可换成假线）
    void setSyncPulseFn(SyncPulseFn fn) { m_fnSyncPulse = std::move(fn); }   // 20261013 ZJH 空 = 用 IO 设备（缺省）
    // 20261014 ZJH Q10a 评审 A-S1：同一根同步线两个脉冲之间至少要有的低电平时间（微秒）——线还是高电平时再置位没有新上升沿，相机不出帧
    static constexpr qint64 kSyncLowGapUs = 1000;
    // 20261014 ZJH Q10a 评审 A-S1：pulseSyncLine 的带「还要等多久」版本。这根线上一个脉冲还没回到低电平（上次起点 + 脉宽 + 低电平间隔）就不打、
    // 返回假并写 *pnWaitUs（> 0：调用方等够再来）；打出去了写 *pnPulseUs = 打之前那一刻（主机单调时钟）。pulseSyncLine 走的也是这里
    bool pulseSyncLineTimed(const QString& strDevice, int nLine, int nPulseMs, QString* pErr, qint64* pnWaitUs, qint64* pnPulseUs);
    // 20261014 ZJH Q10a 评审 A-I3：这根同步线上一次脉冲的起点（没打过 = 0）——位置端口上膛之前等线上相机把那一个脉冲的帧交完
    qint64 syncLineLastPulseUs(const QString& strDevice, int nLine) const;
    // 20261014 ZJH Q10c-T2（设计 docs/superpowers/specs/2026-10-14-quartz-q10c-acq-sequence-design.md §4、裁定 Q10c-R8）：等这台相机一帧「帧时刻 ≥ nSinceUs」到主机
    //（采集序列的执行器戳完一张后等它；陈帧时刻早于戳前时刻，不算）。帧时刻 = abi::Frame::nTsUs（主机单调时钟），在扇出给工位之后记。
    // 到了返回真并写 *pnTsUs；nTimeoutMs 到了或 *pStop 为真返回假。任意线程可调，不进控制锁；重装配不清（相机名同则时刻只往大里记）
    bool waitCameraFrameSince(const QString& strCamera, qint64 nSinceUs, int nTimeoutMs, const std::atomic<bool>* pStop, qint64* pnTsUs) {
        return m_pArrivals->waitSince(strCamera, nSinceUs, nTimeoutMs, pStop, pnTsUs);  // 20261031 ZJH 交给帧到达板去等
    }
    // 20261014 ZJH Q10c-T2：这台相机最近一帧到主机的时刻（没来过 = 0）
    qint64 cameraLastFrameUs(const QString& strCamera) const { return m_pArrivals->lastUs(strCamera); }
    // 20261014 ZJH Q10a 评审 A-I2：硬触发同步的一拍——控制锁拿一次（与重连、预览切换、起停串行，同 triggerCameras），锁里逐台预检线上这一拍要用的相机
    // （在、不在预览、有消费工位、工位是硬触发同步），有通过的才在锁里打脉冲。返回假 = nLockWaitMs 内拿不到锁（*pbLockBusy 置真、一台都没动）；
    // 返回真时 *pOut 与 lstCameras 同序：预检没过的 bOk 假带原因；线还没复位时通过的也是 bOk 假、*pnWaitUs > 0（调用方等够再来）；
    // 打出去了通过的 bOk 真、nTrigUs = 打之前那一刻
    bool fireSyncLine(const QString& strDevice, int nLine, int nPulseMs, const QStringList& lstCameras, int nLockWaitMs,
                      QVector<CameraFireResult>* pOut, qint64* pnWaitUs, bool* pbLockBusy = nullptr);
    // 20261006 ZJH P1-4D：带时限的控制锁内读参（位置端口记曝光 / 增益基准用；cameraFeature 是死等锁的版本，引擎线程上不能用）。
    // nLockWaitMs 内拿不到锁返回假并置 *pbLockBusy；其余同 cameraFeature
    bool cameraFeatureTimed(const QString& strCamera, const QString& strKey, QVariant* pOut, QString* pErr, int nLockWaitMs,
                            bool* pbLockBusy = nullptr);
    // 20261006 ZJH P1-4D：带时限地问「这台相机在不在预览」（isPreviewing 死等锁，引擎线程上不能用）。
    // 返回假 = nLockWaitMs 内没拿到锁（*pbPreviewing 不动）；返回真时 *pbPreviewing 是答案
    bool isPreviewingTimed(const QString& strCamera, int nLockWaitMs, bool* pbPreviewing);
    // 20261010 ZJH Q1 装配：拆工位之前的钩子（按键区分，同键覆盖、空函数 = 摘掉），按键序调。stopAll() 与 build() 开头调
    //（build 在「已在运行」早退之后、清容器之前）。组合根挂「装配工位 / 位置端口中止全部挂起请求、放掉手里的 StationRunner*」——
    // 每次重装都会整批换掉工位对象，拿着旧指针就是悬空。在调用 stopAll / build 的线程上调；钩子里不得再调 stopAll / build（重入会被跳过并记错误）。
    // 钩子捕获的对象若先于本装配器析构（析构会调 stopAll），必须先挂空函数摘掉。
    // 20261102 ZJH 第 3 刀 P3：原来另有一个给 BV 对位引擎的单独钩子（setBeforeTeardownHook），随 BV 删了
    void setExtraTeardownHook(const QString& strKey, std::function<void()> fn) {
        if (fn) m_mapExtraTeardown.insert(strKey, std::move(fn));  // 20261031 ZJH 有函数就按键挂上（同键覆盖）
        else m_mapExtraTeardown.remove(strKey);                    // 20261031 ZJH 空函数就摘掉
    }
    // 20261011 ZJH Q2a-T3 额外的改参监听（按键区分，同键覆盖、空函数 = 摘掉）：bindSolution 接的方案改参回调把值转给工位之后，
    // 再按键序通知它们（逐键改与批量改都转成「一组键值」）。在改参的线程（界面 / 控制线程）上同步调，不许阻塞。
    // 装配组合根用它把装配工位主干节点的改动同步进运行时的参数镜像；捕获的对象先于本装配器析构时必须先摘掉
    using ParamListenerFn = std::function<void(const QString& strStation, const QString& strNode, const QVariantMap& values)>;
    // 20261031 ZJH 按键挂上或摘掉一个改参监听
    void setExtraParamListener(const QString& strKey, ParamListenerFn fn) {
        if (fn) m_mapParamListeners.insert(strKey, std::move(fn));  // 20261031 ZJH 有函数就按键挂上（同键覆盖）
        else m_mapParamListeners.remove(strKey);                    // 20261031 ZJH 空函数就摘掉
    }
    // 20261006 ZJH BV 对位评审 F2：装配代次（尾部追加）。每次 build() 开头（拆工位钩子之后、清容器之前）加一，成败都加——
    // 上一代的工位、相机、通道对象此刻起都可能已被析构。借用它们的组合根部件在自己 build 时记下代次，启动前核对，不一致就拒绝
    //（例：重装时装配器 build 成功、后面的主从接线失败，对位接线没跟着重建，手里的通道指针已悬空）。控制线程读
    quint64 buildGeneration() const { return m_nBuildGeneration; }

private:
    // 20261011 ZJH Q2d：给工位 pCaller 造一个通信访问（存进 m_vecStationComm，交回裸指针给 setCommAccess）
    abi::ICommAccess* makeStationComm(const vision::StationRunner* pCaller);
    // 20260903 ZJH Ruling 13：build() 开局清空、失败回滚清空共用一份实现，避免每处失败分支各写一遍三行 clear()；
    // 见 SolutionAssembler.cpp 里 build() 的作用域守卫注释
    void resetContainers();
    // 20260905 ZJH 折叠 S2-b Task 1 评审 minor ③：startCameraLocked() 与 restartCamera() 里各有一句一字不差的
    // 「相机 %1 不存在」，两处各写一遍以后改文案容易漏改一处，抽出来共用同一份
    static QString cameraNotFound(const QString& strCamera);
    // 20260905 ZJH S2-b：startCamera/stopCamera/startAll/stopAll/restartCamera 的无锁实现——调用方必须已持有
    // m_cameraCtrlMutex；拆出来是为了让 restartCamera 内部调 startCameraLocked、startAll 循环内部逐台调
    // startCameraLocked 时不必（也不能）再对同一把非递归锁加第二次，见五个公开函数各自的实现注释
    bool startCameraLocked(const QString& strCamera, QString* pErr);
    bool startPreviewLocked(const QString& strCamera, QString* pErr);   // 20260929 ZJH M9 C4：按 m_mapPreview 里的回调起预览取流（TriggerMode=Off）
    void stopCameraLocked(const QString& strCamera);                    // 20261031 ZJH 停一台相机的取流（调用方已持控制锁）
    void stopAllLocked();   // 只停相机（相机控制段）；工位停止不在这把锁的保护范围内，见 stopAll() 实现注释
    // 20261021 ZJH HC13-P2（设计 R2-2 / R2-4）：stopAll 里的纯等待段——停节拍器、停监视器、停相机（各台并行）、工位全部先喊停再逐个 join。
    // 只做等待、不改任何容器的结构，所以可以经 ResponsiveWait 放到临时线程上跑（界面线程在局部循环里等）；监视器对象的销毁留给调用线程
    void stopSourcesAndStations();
    // 20261021 ZJH HC13-P2（设计 R2-5）：生命周期动作（build / stopAll / releaseAll）进行中的层数。局部循环里有人来要统计时
    // （运行画面的统计定时器），collectStats 回上一份快照、不碰正在停 / 正在开的对象。原子：collectStats 任意线程可调
    struct LifecycleScope {
        explicit LifecycleScope(SolutionAssembler* p) : pSa(p) { ++pSa->m_nLifecycleDepth; }  // 20261031 ZJH 进入生命周期动作，层数加一
        ~LifecycleScope() { --pSa->m_nLifecycleDepth; }  // 20261031 ZJH 离开时层数减一
        SolutionAssembler* pSa;  // 20261031 ZJH 被计层的装配器
    };
    // 20261021 ZJH HC13-P2（设计 R2-5）：这一调是不是从「本装配器正在等」的局部循环里重入进来的（排队的命令、定时器）。
    // 是 = build / startAll 拒、stopAll / releaseAll 什么都不做（外层那一次正在停）——不让容器在临时线程遍历它的时候被拆
    bool reenteredDuringWait() const;
    std::atomic<int>     m_nLifecycleDepth{0};  // 20261031 ZJH 生命周期动作的嵌套层数
    vision::RuntimeStats m_lastStats;        // 20261021 ZJH 上一份统计（生命周期动作中回它）
    QMutex               m_lastStatsMutex;   // 20261021 ZJH 护 m_lastStats
    // 20261013 ZJH Q10a-T2：triggerCamera / triggerCameras 共用的预检（调用方已持控制锁）：相机在、不在预览、有消费工位、是等触发的模式。
    // 通过返回相机指针；不通过返回空并写 *pErr（已翻译）
    vision::ICamera* triggerableLocked(const QString& strCamera, QString* pErr);
    // 20261014 ZJH Q10a 评审 A-I2：两种预检共用的前半段（调用方已持控制锁）：相机在、不在预览、有消费工位；通过时交回相机与它的触发模式
    vision::ICamera* usableLocked(const QString& strCamera, vision::TriggerMode* pMode, QString* pErr);
    // 20261014 ZJH Q10a 评审 A-I2：硬触发同步相机的预检（调用方已持控制锁）：usableLocked + 工位是硬触发同步
    vision::ICamera* syncableLocked(const QString& strCamera, QString* pErr);
    // 20260905 ZJH S2-b Task 2：startAll() 成功之后调用一次，建 CameraSupervisor 并把每台相机 add() 进去、
    // 接上状态回调，再 start() 巡检线程。私有——外部不需要单独调它，生命周期完全由 startAll()/stopAll() 管理，
    // 见 .cpp 实现与 stopAll() 里"先停监视器"那段的死锁审计注释
    void attachSupervisor();
    // 20260929 ZJH M9 C6b：IO。buildIoDevices 按方案 io 段开设备、建塔灯（build() 里先于工位）；closeIoDevices 摘处理器并关设备
    // （关会等插件回调线程退出——析构与重装配都要先于清工位调它）；onIoEdge 在插件线程上把沿转成等它的工位的软触发；
    // wrapPublisher 给一个工位包发布回调：先落盘、再打结果脉冲、最后交原回调
    bool buildIoDevices(const vision::Solution& solution, QString* pErr);
    void closeIoDevices();  // 20261031 ZJH 摘掉沿处理器并关全部 IO 设备
    // 20261014 ZJH Q11b-T2：运动设备。buildMotionDevices 按方案 motion 段开设备（build() 里先于工位）；closeMotionDevices 关设备（插件 close 先中止全部轴）
    bool buildMotionDevices(const vision::Solution& solution, QString* pErr);
    void closeMotionDevices();  // 20261031 ZJH 关全部运动设备
    void onIoEdge(const QString& strDevice, int nLine, bool bRising);  // 20261031 ZJH IO 输入沿回调：转成等这一路沿的工位的软触发
    vision::RecordPublisher wrapPublisher(const vision::StationDef& def, vision::RecordPublisher fn);  // 20261031 ZJH 给一个工位包发布回调
    // 20260929 ZJH M9 C6c：多帧采集的一步——相机控制锁里改参（不记进副本：断线重连照方案值重放，不留最后一步的值）、设光源。在工位线程上调
    bool applyCaptureStep(const QString& strCamera, const vision::CaptureStep& step, QString* pErr);
    // 20260903 ZJH Ruling 15：扇出目标带上这一站自己的触发源标签，build() 时按 def().trigger 算好存进来，
    // startAll() 的逐帧回调里只读不算——RunRecord.source 要如实反映"这帧是怎么触发出来的"（S1 界面要显示），
    // 不能不看工位配的什么触发模式，一律写死 Continuous
    // 20260904 ZJH Task 6：多存一份 strTriggerLine（这台相机的硬触发线，CameraSpec::strTriggerLine）——它是相机级
    // 属性，跟着扇出条目走最省事，startAll() 组 triggerFeatureSequence 时直接从这里取，不用另开一张
    // 「相机名 → 触发线」的表；同一台相机的多个扇出条目里这个值必然相同（都来自同一次 CameraSpec::fromJson）
    struct FanoutTarget {
        vision::StationRunner* pRunner;  // 20261031 ZJH 消费这台相机的工位
        abi::TriggerSource     source;   // 20261031 ZJH 这个工位的触发源标签
        QString                strTriggerLine;  // 20261031 ZJH 这台相机的硬触发线
    };
    // 20260929 ZJH M9 C4：例外——spec.mapFeatures 会被在线改参（setCameraFeature，相机控制锁内）写；collectStats 只读 spec 的品牌 / 序列号，
    // 与 mapFeatures 是不同成员，不冲突。下面原注释对 spec 的其余字段仍成立
    // 20260905 ZJH S2-b：每台相机的运行期状态（装配器私有）。spec/bIsSim 只在 build() 写一次、此后终身只读——
    // 本类既有的只读函数（stationNames()/camera() 等）从不为 m_mapCameras/m_mapFanout 的结构加锁，沿用的是
    // 「build() 与其它调用不并发（控制线程串行）」这条既定假设；spec/bIsSim 同样不需要额外加锁就能读。
    // strState/nAttempt/nReconnects/vecFpsWindow 会被监视器（S2-b Task 2 的 CameraSupervisor 线程）与
    // collectStats() 并发读写，受 m_statsMutex 保护，见 collectStats()/setCameraState() 实现
    struct CameraRuntime {
        vision::CameraSpec spec;  // 20261031 ZJH 方案里这台相机的配置（运行期副本）
        bool                bIsSim = false;  // 20261031 ZJH 是不是模拟相机
        // 20260905 ZJH 折叠 S2-b Task 1 评审 minor ②：build() 里 open() 成功后问一次 getFeature("Model") 填这里
        // （失败留空，QString 默认就是空），collectStats() 的插件分支拿它填 CameraStats::strModel；
        // Sim 分支不用这个字段，collectStats() 对 Sim 仍然硬编码 "SimCamera"（与 bIsSim 一样，只在 build() 写一次、此后终身只读）
        QString             strModel;
        QString             strState = QStringLiteral("Connected");  // 20261031 ZJH 链路状态（监视器写）
        int                 nAttempt = 0, nReconnects = 0;           // 20261031 ZJH 本轮重连第几次、累计重连次数
        QVector<QPair<qint64, quint64>> vecFpsWindow;   // (采样时刻us, 当时累计帧数)；collectStats() 用它算 dFps，只保留最近 10 秒
    };
    PartStampFn                                                  m_partStamp;       // 20261031 ZJH 盖件号回调（组合根注入，可空）
    // 20261014 ZJH Q10c-T2：帧到达通知。取帧回调按值捕获这份 shared_ptr（不捕获 this），装配器析构后在途的回调照样摸得到它
    std::shared_ptr<FrameArrivalBoard>                           m_pArrivals = std::make_shared<FrameArrivalBoard>();
    std::function<void()>                                        m_fnBeforeStart;   // 20260927 ZJH ③ P2：真启动之前的钩子（试跑真发复位）
    std::function<void()>                                        m_fnExposesListener;   // 20261015 ZJH Q13d-T4：开放标记改了之后（重算结果区清单）
    vision::ToolRegistry&                                        m_registry;            // 20261031 ZJH 工具注册表（引用，组合根持有）
    // 20260913 ZJH M4-P4：通道池。**声明在工位容器之前**——成员按声明逆序析构，于是工位先死、池后死。
    // 顺序反了的话，一个还在收尾的工位线程可能拿着已析构的 ICommAccess* 去读写（与 m_mapClocks
    // 那条「节拍器裸捕获工位队列」是同一类生命周期约束）
    comm::CommPool                                               m_commPool;
    // 20261011 ZJH Q2d：注入工位的通信访问（每个工位一个：要知道调用方是谁，触发时带上它这一轮的件号）——读写发照转通道池，
    // 另加「触发工位」（按名字现查本机工位运行器、softTrigger）。**紧跟通道池、在工位容器之前**：成员逆序析构 ⇒ 工位先死、它们随后、
    // 池最后（它们引用池）；resetContainers 里也排在工位之后清
    std::vector<std::unique_ptr<abi::ICommAccess>>               m_vecStationComm;
    const vision::CameraPluginHost*                               m_pCamHost;   // 20260904 ZJH Task 6：不拥有，可空；build() 遇到非 Sim 相机时问它要函数表
    const vision::IoPluginHost*                                   m_pIoHost = nullptr;   // 20260929 ZJH M9 C6b：不拥有，可空
    const vision::MotionPluginHost*                               m_pMotionHost = nullptr;   // 20261014 ZJH Q11b-T2：不拥有，可空
    // 20261014 ZJH Q11b-T2：运动设备。装配工位的运动输出借用它（组合根在本装配器清容器之前先拆，见 runBeforeTeardownHook）
    std::map<QString, std::unique_ptr<vision::MotionDevice>>      m_mapMotion;
    QSet<QString>                                                m_setMotionHeld;   // 20261014 ZJH Q11b 评审 A-S2 被手动停止锁住的运动设备名（跨重装保留；只在控制线程读写）
    // 20260929 ZJH M9 C6b：IO 设备与塔灯。**声明在工位容器之前**：工位的发布包装裸捕获设备指针、塔灯引用设备，成员逆序析构 ⇒ 工位先死、
    // 塔灯随后、设备最后。另一个方向（设备的沿回调摸工位）不靠声明顺序：析构与重装配都先关设备（关会等插件回调线程退出），见 closeIoDevices
    std::map<QString, std::unique_ptr<vision::IoDevice>>          m_mapIo;
    std::unique_ptr<vision::TowerLight>                           m_pTower;  // 20261031 ZJH 塔灯（没配为空）
    std::map<QString, std::unique_ptr<vision::ICamera>>          m_mapCameras;  // 20261031 ZJH 相机名到相机对象
    // 20260909 ZJH U1-e A（设计 §3.4）：工位名 → 该工位的内部节拍器。只有**文件/文件夹来源**的工位有一份
    // （相机来源的工位不建，见 build() 里 frameSourceOf 那一段）。
    // 20260909 ZJH 修复轮 1（M1）：**安全性由显式停止保证，不是由声明顺序保证**——~SolutionAssembler 先调
    // stopAll()、build() 开局与失败回滚走 resetContainers()，两条路径都在碰任何容器之前把全部节拍器 stop()
    // 干净（stop() 会 join 节拍线程），此后不可能再有任何一次推帧。声明顺序只额外保住**另一个方向**的那一半：
    // 软触发工位的 StationRunner::setTriggerFn 里裸捕获了本表某个节拍器的裸指针，工位析构时若节拍器已经先死，
    // 那个闭包持有的就是野指针（虽然析构中的工位不会再调它，但让被引用方比引用方活得久是更稳的形状）。
    // 因此本表排在 m_vecRunners **之前**：成员按声明逆序析构，排在前面的后死 ⇒ 工位先死、节拍器后死。
    // 反过来的方向（节拍器推帧函数裸捕获工位队列）不靠声明顺序，只靠上面那两条显式 stop——把它写成"靠顺序"
    // 是反的：真要靠顺序，就该让节拍器先死，与本行的排法正好相反
    std::map<QString, std::unique_ptr<vision::FrameClock>>       m_mapClocks;
    std::vector<std::unique_ptr<vision::StationRunner>>          m_vecRunners;   // 20261031 ZJH 本地工位运行器
    std::map<QString, std::vector<FanoutTarget>>                  m_mapFanout;   // 相机名 → 消费它的工位（各自带触发源标签与触发线）
    // 20260929 ZJH M9 C6b：（IO 设备, 输入线）→ 等这一路沿的工位（各自认上升还是下降沿）。build() 写、之后只读（沿回调在插件线程上读）
    struct IoTrigger { vision::StationRunner* pRunner; bool bRising; };
    std::map<QPair<QString, int>, std::vector<IoTrigger>>        m_mapIoTriggers;    // 20261031 ZJH （设备, 输入线）到等这一路沿的工位
    QSet<QString>                                                m_setTowerAlarms;   // 组合根转来的报警来源（重建塔灯时重新点上）；只在控制线程读写
    std::map<QString, CameraRuntime>                              m_mapRuntime;   // 相机名 → 运行期状态；build() 时与 m_mapCameras 同步填入
    QMutex                                                        m_cameraCtrlMutex;   // 20260905 ZJH 护相机控制段：startCamera/stopCamera/restartCamera/startAll/stopAll，见各自实现注释
    // 20261013 ZJH Q10a-T2：并行软触发的专用线程池（线程常驻、不过期；最多 32 条）。只在 triggerCameras 里用，且那里等全部任务回来才返回——
    // 任务不会活过调用，所以生命周期不需要另外管（析构时池自己等空闲线程退出）
    QThreadPool                                                   m_triggerPool;
    SyncPulseFn                                                   m_fnSyncPulse;   // 20261013 ZJH Q10a-T4 打同步脉冲的替身（用例的假线；空 = IO 设备）
    // 20261014 ZJH Q10a 评审 A-S1 / A-I3：每根同步线（设备, 线号）上一次脉冲的起点与「回到低电平、可以再打」的时刻（m_syncLineMutex 护）
    struct SyncLineState {
        qint64 nLastPulseUs = 0;   // 上一次脉冲的起点（0 = 没打过）
        qint64 nFreeAtUs = 0;      // 这一刻之后才能再打（起点 + 脉宽 + 低电平间隔）
    };
    mutable QMutex                                                m_syncLineMutex;  // 20261031 ZJH 护下面的同步线状态表
    QMap<QPair<QString, int>, SyncLineState>                      m_mapSyncLine;    // 20261031 ZJH （设备, 线号）到这根线的脉冲状态
    // 20260929 ZJH M9 C4：正在预览的相机 → 预览回调（受 m_cameraCtrlMutex 保护）。重连时照它接预览；停机 / 重装配清空（预览随之结束）
    std::map<QString, PreviewFrameFn>                             m_mapPreview;
    QMutex                                                        m_statsMutex;        // 20260905 ZJH 护 CameraRuntime 的状态字段与 fps 滑窗；与相机控制锁分开，统计读不该被重连卡住
    bool                                                         m_bStarted = false;   // 20261031 ZJH startAll 成功后为真，stopAll 后为假
    // 20260913 ZJH HC1-T4：装配期内存闸门的当前上限，见 setMemoryBudgetBytes/defaultMemoryBudgetBytes
    quint64                                                      m_nMemoryBudgetBytes = defaultMemoryBudgetBytes();
    // 20260913 ZJH HC4-T1：帧持有者账的开关，见上面三个 setter。缺省 = HC1 既有的记账口径
    bool                                                         m_bGuiHolders = true;
    bool                                                         m_bDisplayOutlet = false;  // 20261031 ZJH 显示出口开没开，缺省没开
    IRunPersist*                                                 m_pPersist = nullptr;   // 20260927 ZJH ① 结果落库：不拥有，见 setPersist
    // 20260905 ZJH S2-b Task 2：相机掉线监视器。每次 startAll() 成功都在 attachSupervisor() 里新建一个
    // （WorkerHost 宿主一次性，见 CameraSupervisor 内部对 WorkerHost 的既有约定），stopAll() 先停它、再重置指针，
    // 见 stopAll() 实现里的死锁审计注释——那段注释是本任务最容易踩的坑，务必先读
    std::unique_ptr<vision::CameraSupervisor>                    m_pSupervisor;
    vision::CameraSupervisor::StateFn                            m_fnCameraLink;   // 外部（Task 3 AlarmBridge）转发目标，见 setCameraLinkCallback()
    // 20261005 ZJH 拆工位前的钩子与它的重入闸（都只在控制线程读写，同 m_fnBeforeStart）
    void runBeforeTeardownHook();                    // 20261005 ZJH 调钩子：没挂就什么都不做；钩子里重入 stopAll / build 时跳过
    QMap<QString, std::function<void()>>                         m_mapExtraTeardown;   // 20261010 ZJH Q1 装配：按键挂的拆工位钩子（只在控制线程读写）
    QMap<QString, ParamListenerFn>                               m_mapParamListeners;  // 20261011 ZJH Q2a-T3：按键挂的改参监听（只在控制线程读写）
    bool                                                         m_bInTeardownHook = false;  // 20261031 ZJH 正在调拆工位钩子（重入闸）
    quint64                                                      m_nBuildGeneration = 0;   // 20261006 ZJH BV 对位评审 F2：装配代次（build 开头加一，只在控制线程读写）
    int                                                          m_nHalconReserved = 0;    // 20261029 ZJH 审核 A6-3：非工位 HALCON 线程预留（组合根设；只在控制线程读写）
    int                                                          m_nLastHalconThreads = 0;  // 20261029 ZJH 审核 A6-3：上一次 build 给每条工位线程的预算
};

}
