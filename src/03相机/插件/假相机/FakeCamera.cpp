// 20260904 ZJH 假相机插件（S2 设计 §11）：让相机插件宿主、包装类、采集线程这整条链在没有真相机的
// 机器上也能被自动化用例覆盖。真插件的行为分叉靠人工验收清单逐条对照，见 docs/验收记录-S2a.md
#include "CameraAbi.h"
#include <atomic>
#include <chrono>
#include <condition_variable>   // 20261013 ZJH Q10a-T1：延时产帧线程等「最早一笔到时」或新登记
#include <cstdio>
#include <deque>                // 20261013 ZJH Q10a-T1：登记的到时刻（先登记先到）
#include <cstdlib>   // 20260905 ZJH std::atoi/atof（下面 setFeature 解析 Width/Height/AcquisitionFrameRate 用）；此前一直靠 <string> 传递包含才编得过，显式补上不再赌 STL 实现的间接包含关系
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#ifndef NOMINMAX              // 20261031 ZJH 构建参数里没定义过才在这里定义
#define NOMINMAX              // 20261014 ZJH Q12a-T2：别让 windows.h 的 min / max 宏撞 std::min / std::max
#endif
#ifndef WIN32_LEAN_AND_MEAN   // 20261031 ZJH 同上：没定义过才定义
#define WIN32_LEAN_AND_MEAN   // 20261014 ZJH Q12a-T2：windows.h 只带常用部分（少编译、少宏冲突）
#endif
#include <windows.h>          // 20261014 ZJH Q12a-T2：高精度可等待计时器（SimWaitMode=timer）

namespace {

// 20261031 ZJH 一台假相机实例的全部状态：create 时 new 出来，宿主拿的句柄就是它的地址
struct FakeCam {
    QuartzCameraHostApi api{};  // 20261031 ZJH 宿主回调表（open 时拷一份）
    std::atomic<bool>   bOpen{false};  // 20261031 ZJH 已打开（open 成功之后、close 之前）
    std::atomic<bool>   bGrabbing{false};  // 20261031 ZJH 正在取流：产帧线程据此决定继续还是退出
    std::atomic<bool>   bConnected{false};  // 20261031 ZJH 连着没有：open 置真，「Disconnect」造故障时置假
    std::atomic<bool>   bTriggerMode{false};  // 20261031 ZJH 触发模式：真 = 只由软触发产帧，假 = 定时器按帧率产帧
    std::atomic<unsigned long long> nFrameId{0};  // 20261031 ZJH 已产帧计数：下一帧的帧号是它加 1（帧号从 1 起）
    std::thread         thread;          // 20261031 ZJH 定时器产帧线程（随取流起停）
    int                 nWidth  = 64;    // 20260904 ZJH 取流期间不得改，见 ICamera.h 线程契约（open 时下发、取流期间不变），produceOne 才能安全无锁读
                                          // 20260905 ZJH 终审修复波（M9，复审收窄措辞）：TriggerMode 可在取流中切（宿主用例就这么做），但不得与 softTrigger 并发，否则定时器线程与
                                          // softTrigger 调用线程有双生产者窗口——fakeStartGrab 起的定时器线程按 bTriggerMode 决定
                                          // 要不要自己 produceOne，取流期间才切会让"定时器线程读到旧值继续自动产帧"与"这一刻
                                          // softTrigger 调用线程也在 produceOne"同时发生，两个线程一起摸同一条单生产者 SPSC
    int                 nHeight = 48;    // 20260904 ZJH 同上
    double              dFps    = 50.0;  // 20261031 ZJH 帧率：起取流时换算成定时器间隔
    // 20260929 ZJH M9 C2：时间戳用哪只钟——false = 单调时钟（缺省，原行为）；true = 1970 纪元（system_clock），模拟海康 nHostTimeStamp 那种厂商纪元
    std::atomic<bool>   bEpochClock{false};
    // 20260929 ZJH M9 C3：像素格式（0 = Mono8、1 = Mono16、2 = RGB8 平面；与宽高同一把锁、取流期间不改）与几个只存不用的参数（设备页 / 在线改参用例读写）
    int                 nPixFmt       = 0;
    double              dExposure     = 5000.0;  // 20261031 ZJH 曝光时间（微秒），读回与参数描述用
    double              dGain         = 0.0;     // 20261031 ZJH 增益，只存不用
    int                 nOffsetX      = 0;       // 20261031 ZJH ROI 水平偏移，与宽之和受 4096 约束
    int                 nOffsetY      = 0;       // 20261031 ZJH ROI 垂直偏移，与高之和受 4096 约束
    double              dTriggerDelay = 0.0;     // 20261031 ZJH 触发延时，只存不用
    // 20260929 ZJH M9 C4：记住触发源与边沿（用例读回核对装配层按工位配置下发了什么）；RejectTriggerDelay=1 模拟没有 / 写不进触发延时的机型
    std::string         strTrigSource     = "Line0";
    std::string         strTrigActivation = "RisingEdge";  // 20261031 ZJH 触发边沿，只存给用例读回
    bool                bRejectTriggerDelay = false;       // 20261031 ZJH 真 = 拒写触发延时（模拟没有该节点的机型）
    // 20260929 ZJH M9 C6c：亮度随曝光（ExposureBrightness=1 才生效，缺省照旧出渐变——既有用例的像素断言不受影响）：Mono8 整幅常数 = 50 × 曝光 / 5000，钳到 255。
    // 出帧线程无锁读，所以曝光另存一份原子量
    std::atomic<bool>   bExposureBrightness{false};
    std::atomic<double> dExposureLive{5000.0};  // 20261031 ZJH 曝光的原子副本，写曝光时同步更新
    std::mutex          mutex;                  // 20260904 ZJH 护 api 与三个尺寸字段：产帧线程读，控制线程写
    // 20261013 ZJH Q10a-T1 时间模型（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §4、裁定 Q10a-R5；缺省 0 = 原行为）：
    // SimTriggerCallUs = 软触发调用本身阻塞多久（GigE 软触发一次往返）；SimFrameDelayUs > 0 = 软触发只登记、马上返回，
    // 由延时产帧线程在这么久之后产帧（曝光 + 传输）。触发模式下只有那条线程产帧——单生产者照旧（所以取流时不许改 SimFrameDelayUs）
    std::atomic<long long>  nSimTriggerCallUs{0};
    std::atomic<long long>  nSimFrameDelayUs{0};  // 20261031 ZJH 软触发到出帧的延时（微秒），0 = 软触发当场产帧
    // 20261014 ZJH Q12a-T2（设计 docs/superpowers/specs/2026-10-14-quartz-q12a-latency-design.md §3，裁定 Q12a-R4）：SimWaitMode——
    // false = spin（缺省，原样：大头睡、最后 2 ms 让出式自旋）；true = timer（高精度可等待计时器等、不自旋：换掉触发调用整段与延时产帧离到时 ≤ 2 ms 的末段，真相机等帧时不占主机核）
    std::atomic<bool>       bTimerWait{false};
    std::atomic<bool>       bTimerFallbackLogged{false};   // 20261014 ZJH 计时器建不出来、退回自旋的日志只记一次
    // 20261014 ZJH Q12a 评审 B-I3：SimFailStartGrab=N（> 0）时 startGrab 先等 N ms 再失败（造宿主起取流失败的回滚路；等那一下让宿主的采集线程先进入等门铃）；0 = 不失败
    std::atomic<int>        nFailStartGrabMs{0};
    std::mutex              delayMutex;        // 20261013 ZJH 护 dueQueue
    std::condition_variable delayCv;           // 20261013 ZJH 新登记 / 停取流时叫醒延时产帧线程
    std::deque<long long>   dueQueue;          // 20261013 ZJH 登记的到时刻（单调钟微秒；先登记先到）
    std::thread             delayThread;       // 20261013 ZJH 延时产帧线程（随取流起停）
};

// 20260904 ZJH 全进程一个标志：让用例不必先拿到实例就能让下一次 open 失败
std::atomic<bool> g_bFailNextOpen{false};

// 20261031 ZJH 单调时钟的当前读数（微秒）：帧时间戳与延时登记都用它
long long nowUs() {
    // 20261031 ZJH 稳定时钟读数换算成微秒整数
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

// 20260929 ZJH M9 C2：1970 纪元的微秒数，给「DeviceClock=epoch」用
long long epochUs() {
    // 20261031 ZJH 系统时钟读数换算成微秒整数
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::system_clock::now().time_since_epoch()).count();
}

// 20261014 ZJH Q12a-T2（设计 §3）：高精度可等待计时器等 nUs 微秒，不自旋。每条线程一个计时器（第一次用时建、线程退出时关）；
// 建不出来（系统不支持高精度计时器）或设 / 等失败返回 false，调用方退回自旋。
// 20261014 ZJH Q12a 评审 A-m7 / B-I2：用到它的是「触发调用」整段与「延时产帧」离到时 ≤ 2 ms 的末段；延时产帧离到时还远时照旧条件变量粗等（要能被新登记 / 停取流叫醒）
bool timerWaitUs(long long nUs) {
    // 20261014 ZJH 线程专属的计时器句柄：构造时建、线程退出时析构关掉
    struct TimerHandle {
        HANDLE h = nullptr;   // 20261014 ZJH 计时器（空 = 建不出来）
        // 20261014 ZJH 建高精度计时器（不靠系统计时器分辨率）；失败留空
        TimerHandle() : h(CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS)) {}
        ~TimerHandle() { if (h) CloseHandle(h); }   // 20261014 ZJH 线程退出时关句柄（插件 DLL 从不卸载，不会悬空）
        TimerHandle(const TimerHandle&) = delete;              // 20261014 ZJH 句柄不拷
        TimerHandle& operator=(const TimerHandle&) = delete;   // 20261014 ZJH 句柄不赋值
    };
    thread_local TimerHandle s_timer;   // 20261014 ZJH 本线程的计时器
    if (!s_timer.h) return false;       // 20261014 ZJH 建不出来：退回自旋
    LARGE_INTEGER due;                  // 20261014 ZJH 到时：负数 = 相对时间，单位 100 ns
    due.QuadPart = -nUs * 10;           // 20261031 ZJH 微秒换成 100 ns 单位，取负表示相对时长
    if (!SetWaitableTimerEx(s_timer.h, &due, 0, nullptr, nullptr, nullptr, 0)) return false;   // 20261014 ZJH 设不上：退回自旋
    return WaitForSingleObject(s_timer.h, INFINITE) == WAIT_OBJECT_0;   // 20261014 ZJH 等到点（等的时候不占核）
}

// 20261013 ZJH Q10a-T1：等够 nUs 微秒——大头 sleep（Windows 计时器粒度 1–15 ms），最后 2 ms 让出 CPU 自旋，免得 1 ms 级的模拟时长被睡成十几毫秒。
// 20261014 ZJH Q12a-T2：SimWaitMode=timer 时用高精度可等待计时器等、不自旋（建不出来退回自旋，日志只记一次）
void preciseWaitUs(FakeCam* p, long long nUs) {
    if (nUs <= 0) return;   // 20261014 ZJH 不用等
    if (p->bTimerWait.load()) {   // 20261014 ZJH timer 模式
        const long long nEndTimer = nowUs() + nUs;   // 20261014 ZJH 到点时刻
        if (timerWaitUs(nUs)) {                      // 20261031 ZJH 高精度计时器等成功才走这里
            // 20261014 ZJH Q12a 评审 B-m6：计时器偶尔早到零点几毫秒——差的那一点让出式补足（极少发生、只补零头，不算自旋等待）
            while (nowUs() < nEndTimer) std::this_thread::yield();
            return;   // 20261014 ZJH 等够了
        }
        // 20261014 ZJH 计时器不可用：记一次日志、本次退回自旋（下面原样）
        if (!p->bTimerFallbackLogged.exchange(true) && p->api.log) p->api.log(p->api.pUser, 2, "high-resolution waitable timer unavailable, SimWaitMode=timer falls back to spin");
    }
    const long long nEnd = nowUs() + nUs;   // 20261013 ZJH 到点时刻
    const long long nCoarse = nUs - 2000;   // 20261013 ZJH 先睡的那一段
    if (nCoarse > 0) std::this_thread::sleep_for(std::chrono::microseconds(nCoarse));  // 20261031 ZJH 要等的超过 2 ms 才先粗睡，余下的交给下面自旋
    while (nowUs() < nEnd) std::this_thread::yield();   // 20261013 ZJH 余下的自旋（睡过头时这里一次也不转）
}

// 20260929 ZJH M9 C3：一帧要多少字节（按当前像素格式；RGB 是三个平面）
unsigned long long frameBytes(const FakeCam* p) {
    // 20261031 ZJH 像素数：先转 64 位再乘，防溢出
    const unsigned long long nPix = static_cast<unsigned long long>(p->nWidth) * static_cast<unsigned long long>(p->nHeight);
    return p->nPixFmt == 1 ? nPix * 2 : (p->nPixFmt == 2 ? nPix * 3 : nPix);  // 20261031 ZJH Mono16 每像素 2 字节，RGB 三平面 3 字节，Mono8 1 字节
}

// 20260904 ZJH 产一帧：取块、填渐变、交出去。池空（acquireBlock 返回 NULL）时直接返回，
// 由宿主自己计丢帧——插件绝不自己分配顶上
void produceOne(FakeCam* p) {
    unsigned long long nBytes = 0;  // 20261031 ZJH 借到的块的真实容量，由宿主填
    // 20261031 ZJH 向宿主借一块池内存装像素，宿主没给回调就当池空
    unsigned char* pBlock = p->api.acquireBlock ? p->api.acquireBlock(p->api.pUser, &nBytes) : nullptr;
    if (!pBlock) return;            // 20261031 ZJH 池空：直接丢这一帧，丢帧由宿主计
    const unsigned long long nNeed = frameBytes(p);           // 20260929 ZJH M9 C3：按像素格式
    if (nBytes < nNeed) {                                    // 块不够大：还回去并告警，绝不越界写
        if (p->api.releaseBlock) p->api.releaseBlock(p->api.pUser, pBlock);  // 20261031 ZJH 把借来的块原样还回去
        if (p->api.log) p->api.log(p->api.pUser, 2, "block too small");      // 20261031 ZJH 按告警级别（2）记一条日志
        return;  // 20261031 ZJH 丢掉这一帧
    }
    const unsigned long long nId = p->nFrameId.fetch_add(1) + 1;             // 20261031 ZJH 本帧帧号，从 1 起递增
    // 20261031 ZJH 一个平面的像素数（也是 Mono8 一帧的字节数）
    const size_t nPix = static_cast<size_t>(p->nWidth) * static_cast<size_t>(p->nHeight);
    if (p->nPixFmt == 1) {                                   // 20260929 ZJH M9 C3：Mono16（12 位数据）：行渐变 ×16
        unsigned short* p16 = reinterpret_cast<unsigned short*>(pBlock);     // 20261031 ZJH 按 16 位像素写这块内存
        // 20261031 ZJH 逐行写：每行一个灰度值，随帧号平移
        for (int r = 0; r < p->nHeight; ++r) {
            // 20261031 ZJH 这一行的灰度：行号加帧号取低 8 位再乘 16，最大 4080，落在 12 位量程内
            const unsigned short v = static_cast<unsigned short>(((r + nId) & 0xFF) * 16);
            // 20261031 ZJH 整行填同一个值
            for (int c = 0; c < p->nWidth; ++c) p16[static_cast<size_t>(r) * p->nWidth + c] = v;
        }
    } else if (p->nPixFmt == 0 && p->bExposureBrightness.load()) {   // 20260929 ZJH M9 C6c：亮度随曝光（曝光阶梯用例）
        const double dLevel = 50.0 * p->dExposureLive.load() / 5000.0;  // 20261031 ZJH 灰度与曝光成正比：曝光 5000 微秒时为 50
        // 20261031 ZJH 四舍五入并钳到 0 到 255
        const int nLevel = dLevel < 0.0 ? 0 : (dLevel > 255.0 ? 255 : static_cast<int>(dLevel + 0.5));
        std::memset(pBlock, nLevel, nPix);                   // 20261031 ZJH 整幅填同一个灰度
    } else {  // 20261031 ZJH 缺省：填行渐变（RGB 时它就是 R 平面）
        for (int r = 0; r < p->nHeight; ++r)                 // 行渐变随帧号平移，肉眼可辨帧序
            std::memset(pBlock + static_cast<size_t>(r) * p->nWidth,
                        static_cast<int>((r + nId) & 0xFF), static_cast<size_t>(p->nWidth));
        if (p->nPixFmt == 2) {                               // 20260929 ZJH M9 C3：RGB 平面：R 就是上面的渐变，G、B 各填常数
            std::memset(pBlock + nPix, 128, nPix);           // 20261031 ZJH G 平面填常数 128
            std::memset(pBlock + 2 * nPix, 200, nPix);       // 20261031 ZJH B 平面填常数 200
        }
    }
    QuartzRawFrameC f{};  // 20261031 ZJH 交给宿主的帧描述，先全部清零
    // 20261031 ZJH 填像素地址、宽高与通道数（RGB 为 3，其余为 1）
    f.pData = pBlock; f.nWidth = p->nWidth; f.nHeight = p->nHeight; f.nChannels = p->nPixFmt == 2 ? 3 : 1;
#ifdef QUARTZ_FAKE_ABI_V10  // 20261031 ZJH 编译条件：按 1.0 口径编的变体（CMake 另编的 Fake10）
    // 20260929 ZJH M9 C3：模拟按 1.0 头编译的插件——它根本不知道帧尾这两个字段；这里故意填垃圾，宿主读了就会把帧当成未知格式
    f.nPixelFormat = 0xDEADBEEFu;
    f.nValidBits   = 0xDEADBEEFu;  // 20261031 ZJH 同上，故意填垃圾
#else  // 20261031 ZJH 正常 1.1 口径：如实填帧尾两字段
    // 20261031 ZJH 内部格式号换成 ABI 的像素格式常量
    f.nPixelFormat = p->nPixFmt == 1 ? QUARTZ_PIX_MONO16 : (p->nPixFmt == 2 ? QUARTZ_PIX_RGB8_PLANAR : QUARTZ_PIX_MONO8);
    f.nValidBits   = p->nPixFmt == 1 ? 12u : 8u;  // 20261031 ZJH Mono16 里装的是 12 位数据，其余为 8 位
#endif
    f.nFrameId = nId; f.nTsUs = p->bEpochClock.load() ? epochUs() : nowUs(); f.nLostPacket = 0;   // 20260929 ZJH M9 C2：可选纪元时间戳
    if (p->api.onFrame) p->api.onFrame(p->api.pUser, &f);  // 20261031 ZJH 宿主登记了帧回调才交出这一帧
}

#ifdef QUARTZ_FAKE_ABI_V10  // 20261031 ZJH 编译条件：1.0 口径变体另起品牌名
const char* fakeBrand(void) { return "Fake10"; }   // 20260929 ZJH M9 C3：1.0 变体另起品牌，与 Fake 同进程共存
#else                       // 20261031 ZJH 正常编法
const char* fakeBrand(void) { return "Fake"; }     // 20261031 ZJH 品牌名，宿主按它登记插件
#endif

// 20261031 ZJH 枚举相机：只有一台，写一行「序列号、型号、品牌」，返回台数。缓冲不足返回负的所需字节数
int fakeEnumerate(char* pBuf, int nBufBytes) {
#ifdef QUARTZ_FAKE_ABI_V10  // 20261031 ZJH 编译条件：1.0 口径变体
    const char* szLine = "FAKE10-0001\tFakeCam10\tFake10\n";   // 20260929 ZJH M9 C3：1.0 变体
#else                       // 20261031 ZJH 正常编法
    const char* szLine = "FAKE-0001\tFakeCam\tFake\n";         // 20261031 ZJH 唯一一台：序列号、型号、品牌，制表符分隔、换行结尾
#endif
    const int nNeed = static_cast<int>(std::strlen(szLine)) + 1;  // 20261031 ZJH 连结尾零一共要多少字节
    if (!pBuf || nBufBytes < nNeed) return -nNeed;                // 20261031 ZJH 没给缓冲或不够大：返回负的所需字节数
    quartzCamCopyStr(pBuf, nBufBytes, szLine);                    // 20261031 ZJH 拷进调用方缓冲
    return 1;  // 20261031 ZJH 台数 1
}

// 20260904 ZJH C++ 异常不许穿过 extern "C" 边界：new 失败抛的 std::bad_alloc 若原样穿透，宿主（可能是
// 另一个编译器/运行时）收到的是未定义行为而不是「创建失败」。接住后转成 C-ABI 惯用的空指针失败语义——
// 海康等真插件（Task 7）照此纪律处理；本文件里只有这里和 fakeStartGrab 真的分配/起线程，其余函数不用包
void* fakeCreate(void) {
    try {  // 20261031 ZJH new 失败会抛异常，在这里接住
        return new FakeCam();  // 20261031 ZJH 新建实例，返回的指针就是句柄
    } catch (...) {            // 20261031 ZJH 分配失败（任何异常）
        return nullptr;        // 20261031 ZJH 按 C-ABI 惯例返回空指针表示创建失败
    }
}

void fakeClose(void* h);  // 20261031 ZJH 前置声明：fakeDestroy 要调它，定义在后面

// 20261031 ZJH 销毁实例：先按 close 停线程收尾，再释放内存
void fakeDestroy(void* h) {
    if (!h) return;       // 20261031 ZJH 空句柄直接忽略
    fakeClose(h);         // 20261031 ZJH 停掉产帧线程，保证没人再碰这个实例
    delete static_cast<FakeCam*>(h);  // 20261031 ZJH 释放 create 时 new 出来的实例
}

// 20261031 ZJH 打开相机：不看序列号，登记宿主回调表并置连着。「FailNext」置过就让这一次失败
int fakeOpen(void* h, const char* szSerial, const QuartzCameraHostApi* pApi, char* pErr, int nErrBytes) {
    (void)szSerial;  // 20261031 ZJH 假相机只有一台，序列号不用
    FakeCam* p = static_cast<FakeCam*>(h);  // 20261031 ZJH 句柄还原成实例
    // 20261031 ZJH 空句柄或没给回调表：返回 1
    if (!p || !pApi) { quartzCamCopyStr(pErr, nErrBytes, "null handle or api"); return 1; }
    // 20261031 ZJH 用例要求下一次 open 失败：取走这个标志（只失败一次），返回 2
    if (g_bFailNextOpen.exchange(false)) { quartzCamCopyStr(pErr, nErrBytes, "FailNext requested"); return 2; }
    { std::lock_guard<std::mutex> lock(p->mutex); p->api = *pApi; }  // 20261031 ZJH 持锁拷一份宿主回调表
    p->bOpen.store(true);  // 20261031 ZJH 标成已打开
    p->bConnected.store(true);  // 20261031 ZJH 打开即算连着
    return 0;                   // 20261031 ZJH 打开成功
}

// 20261031 ZJH 关相机：叫停并等两条产帧线程退出，再标成未打开、断开
void fakeClose(void* h) {
    FakeCam* p = static_cast<FakeCam*>(h);  // 20261031 ZJH 句柄还原成实例
    if (!p) return;  // 20261031 ZJH 空句柄直接忽略
    // 20261014 ZJH Q10a 评审 A-M8：置停与通知在延时线程的锁里——它「看完在取流、还没进等待」的那一下不会漏掉这次通知
    { std::lock_guard<std::mutex> lkDelay(p->delayMutex); p->bGrabbing.store(false); }
    p->delayCv.notify_all();                          // 20261013 ZJH Q10a-T1：叫醒延时产帧线程退出
    if (p->thread.joinable()) p->thread.join();       // 20260904 ZJH 必须 join：线程还在跑时销毁实例就是访问已释放对象
    if (p->delayThread.joinable()) p->delayThread.join();   // 20261013 ZJH 同上（没停取流就关的路径）
    p->bOpen.store(false);  // 20261031 ZJH 标成未打开
    p->bConnected.store(false);                       // 20261031 ZJH 标成断开
}

// 20261031 ZJH 按名字写一个参数（值是文本）：0 = 成功，1 = 参数为空，3 = 没有这个参数或值不合法
int fakeSetFeature(void* h, const char* szName, const char* szValue, char* pErr, int nErrBytes) {
    FakeCam* p = static_cast<FakeCam*>(h);  // 20261031 ZJH 句柄还原成实例
    // 20261031 ZJH 空句柄、空名或空值：返回 1
    if (!p || !szName || !szValue) { quartzCamCopyStr(pErr, nErrBytes, "null arg"); return 1; }
    const std::string strName(szName), strValue(szValue);  // 20261031 ZJH 转成字符串，方便下面逐个比对名字与值
    std::lock_guard<std::mutex> lock(p->mutex);            // 20261031 ZJH 整个写参数过程持锁（与 open、读参数描述互斥）
    if (strName == "FailNext")        { g_bFailNextOpen.store(strValue == "1"); return 0; }  // 20261031 ZJH 造故障：值为 1 让下一次 open 失败，其余值撤销
    if (strName == "Disconnect")      { p->bConnected.store(strValue != "1"); return 0; }    // 20261031 ZJH 造故障：值为 1 模拟掉线，其余值恢复连着
    if (strName == "Reconnect")       { p->bConnected.store(true); return 0; }               // 20261031 ZJH 模拟重新连上（值不看）
    if (strName == "TriggerMode")     { p->bTriggerMode.store(strValue == "On"); return 0; }  // 20261031 ZJH On = 触发模式，其余值 = 连续模式
    if (strName == "TriggerSource")      { p->strTrigSource = strValue; return 0; }       // 20260929 ZJH M9 C4：记下来给用例读回
    if (strName == "TriggerActivation")  { p->strTrigActivation = strValue; return 0; }   // 20261031 ZJH 触发边沿：原样记下给用例读回
    if (strName == "RejectTriggerDelay") { p->bRejectTriggerDelay = strValue == "1"; return 0; }  // 20261031 ZJH 值为 1 时之后拒写触发延时
    if (strName == "PixelFormat") {   // 20260929 ZJH M9 C3：Mono8 / Mono16 / RGB8；1.0 变体只认 Mono8（它的帧表达不了别的格式）
#ifdef QUARTZ_FAKE_ABI_V10            // 20261031 ZJH 1.0 变体：写什么都回成功，格式始终是 Mono8
        return 0;                     // 20261031 ZJH 不改格式
#else  // 20261031 ZJH 正常编法：只认三种格式名
        if (strValue == "Mono8")  { p->nPixFmt = 0; return 0; }  // 20261031 ZJH 8 位单通道
        if (strValue == "Mono16") { p->nPixFmt = 1; return 0; }  // 20261031 ZJH 16 位单通道（装 12 位数据）
        if (strValue == "RGB8")   { p->nPixFmt = 2; return 0; }  // 20261031 ZJH 8 位三通道平面
        quartzCamCopyStr(pErr, nErrBytes, "unsupported PixelFormat");  // 20261031 ZJH 其它格式名：报不支持
        return 3;  // 20261031 ZJH 3 = 值不合法
#endif
    }
    if (strName == "ExposureTime")    { p->dExposure = std::atof(szValue); p->dExposureLive.store(p->dExposure); return 0; }   // 20260929 ZJH M9 C3：只存；C6c：亮度随曝光时出帧读它
    if (strName == "ExposureBrightness") { p->bExposureBrightness.store(strValue == "1"); return 0; }   // 20260929 ZJH M9 C6c
    if (strName == "Gain")            { p->dGain = std::atof(szValue); return 0; }                      // 20261031 ZJH 增益：只存，供读回
    if (strName == "OffsetX") { const int v = std::atoi(szValue); if (v + p->nWidth > 4096) { quartzCamCopyStr(pErr, nErrBytes, "OffsetX + Width > 4096"); return 3; } p->nOffsetX = v; return 0; }   // 20260929 ZJH M9 C4：ROI 约束
    // 20261031 ZJH 垂直偏移：与高之和超过 4096 就拒绝，返回 3
    if (strName == "OffsetY") { const int v = std::atoi(szValue); if (v + p->nHeight > 4096) { quartzCamCopyStr(pErr, nErrBytes, "OffsetY + Height > 4096"); return 3; } p->nOffsetY = v; return 0; }
    // 20261031 ZJH 触发延时：模拟不支持的机型时拒写，否则只存
    if (strName == "TriggerDelay")    {
        if (p->bRejectTriggerDelay) { quartzCamCopyStr(pErr, nErrBytes, "TriggerDelay not writable"); return 3; }   // 20260929 ZJH M9 C4：模拟没有这个节点的机型
        p->dTriggerDelay = std::atof(szValue);  // 20261031 ZJH 文本解析成数值存下
        return 0;  // 20261031 ZJH 写成功
    }
    // 20260929 ZJH M9 C4：ROI 约束与真相机（GenICam）一致——宽 + 偏移 ≤ 4096、高 + 偏移 ≤ 4096，越界的写拒绝（rc 3），
    // 用例据此验「先缩后移」的下发顺序：先写大偏移、宽还是缺省值时就会撞上
    if (strName == "Width")  { const int v = std::atoi(szValue); if (v + p->nOffsetX > 4096) { quartzCamCopyStr(pErr, nErrBytes, "Width + OffsetX > 4096"); return 3; } p->nWidth  = v; return 0; }
    // 20261031 ZJH 高：与垂直偏移之和超过 4096 就拒绝，返回 3
    if (strName == "Height") { const int v = std::atoi(szValue); if (v + p->nOffsetY > 4096) { quartzCamCopyStr(pErr, nErrBytes, "Height + OffsetY > 4096"); return 3; } p->nHeight = v; return 0; }
    if (strName == "AcquisitionFrameRate") { p->dFps = std::atof(szValue); return 0; }           // 20261031 ZJH 帧率：下次起取流时换算成定时器间隔
    if (strName == "DeviceClock")     { p->bEpochClock.store(strValue == "epoch"); return 0; }   // 20260929 ZJH M9 C2：steady / epoch
    // 20261013 ZJH Q10a-T1 时间模型：触发调用耗时随时可改；延时产帧取流时不许改（同一时刻会有两个生产者）
    if (strName == "SimTriggerCallUs") { const long long v = std::atoll(szValue); p->nSimTriggerCallUs.store(v < 0 ? 0 : v); return 0; }
    // 20261031 ZJH 软触发到出帧的延时：取流中不许改，负值按 0 存
    if (strName == "SimFrameDelayUs") {
        // 20261031 ZJH 正在取流：拒绝并返回 3（延时产帧线程起不起只在开始取流时定）
        if (p->bGrabbing.load()) { quartzCamCopyStr(pErr, nErrBytes, "SimFrameDelayUs not writable while grabbing"); return 3; }
        const long long v = std::atoll(szValue);  // 20261031 ZJH 文本解析成微秒数
        p->nSimFrameDelayUs.store(v < 0 ? 0 : v);  // 20261031 ZJH 负值按 0 存（0 = 软触发当场产帧）
        return 0;  // 20261031 ZJH 写成功
    }
    // 20261014 ZJH Q12a-T2：等待方式随时可改（每次等都现读）；只认 spin / timer
    if (strName == "SimWaitMode") {
        if (strValue == "spin")  { p->bTimerWait.store(false); return 0; }  // 20261031 ZJH spin：大头睡、末段让出式自旋
        if (strValue == "timer") { p->bTimerWait.store(true);  return 0; }  // 20261031 ZJH timer：高精度可等待计时器，不自旋
        quartzCamCopyStr(pErr, nErrBytes, "SimWaitMode must be spin or timer");  // 20261031 ZJH 其它值：报只认这两种
        return 3;  // 20261031 ZJH 3 = 值不合法
    }
    // 20261014 ZJH Q12a 评审 B-I3：起取流失败开关（N > 0 = 之后的 startGrab 先等 N ms 再失败，0 = 恢复）
    if (strName == "SimFailStartGrab") { const int v = std::atoi(szValue); p->nFailStartGrabMs.store(v < 0 ? 0 : v); return 0; }
    quartzCamCopyStr(pErr, nErrBytes, "unknown feature");  // 20261031 ZJH 上面都没对上：报没有这个参数
    return 3;  // 20261031 ZJH 3 = 没有这个参数
}

// 20261031 ZJH 按名字读一个参数，值以文本写进输出缓冲：0 = 成功，1 = 参数为空，3 = 没有这个参数
int fakeGetFeature(void* h, const char* szName, char* pOut, int nOutBytes) {
    FakeCam* p = static_cast<FakeCam*>(h);  // 20261031 ZJH 句柄还原成实例
    if (!p || !szName) return 1;            // 20261031 ZJH 空句柄或空名：返回 1
    const std::string strName(szName);      // 20261031 ZJH 转成字符串方便比对
    char szBuf[64];  // 20261031 ZJH 数值格式化成文本用的缓冲
    // 20261031 ZJH 宽：整数印成十进制文本
    if (strName == "Width")       { std::snprintf(szBuf, sizeof(szBuf), "%d", p->nWidth);  quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    // 20261031 ZJH 高：同上
    if (strName == "Height")      { std::snprintf(szBuf, sizeof(szBuf), "%d", p->nHeight); quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    // 20260905 ZJH S2-b 终审修复波（I3 配套）：TestCameraSupervisor.cpp 的整链集成用例新增"重连后 feature 被重放"
    // 断言，需要能回读 AcquisitionFrameRate 才能验证断开期间的扰动值被重连覆盖回方案值。"%g" 而不是 "%f"：
    // dFps 存的是 fakeSetFeature 用 atof() 解析出的 double，"%f" 默认 6 位小数会印成 "30.000000"，测试要按
    // 方案原文精确比对 "30"；"%g" 对整数值的 double 只印必要位数
    if (strName == "AcquisitionFrameRate") { std::snprintf(szBuf, sizeof(szBuf), "%g", p->dFps); quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    if (strName == "PixelFormat") { quartzCamCopyStr(pOut, nOutBytes, p->nPixFmt == 1 ? "Mono16" : (p->nPixFmt == 2 ? "RGB8" : "Mono8")); return 0; }   // 20260929 ZJH M9 C3
    // 20261031 ZJH 曝光：按「%g」印，整数值不带多余小数
    if (strName == "ExposureTime") { std::snprintf(szBuf, sizeof(szBuf), "%g", p->dExposure); quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    // 20261031 ZJH 增益：同上按「%g」印
    if (strName == "Gain")         { std::snprintf(szBuf, sizeof(szBuf), "%g", p->dGain); quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    // 20261031 ZJH 水平偏移：整数印成十进制文本
    if (strName == "OffsetX")      { std::snprintf(szBuf, sizeof(szBuf), "%d", p->nOffsetX); quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    // 20261031 ZJH 垂直偏移：同上
    if (strName == "OffsetY")      { std::snprintf(szBuf, sizeof(szBuf), "%d", p->nOffsetY); quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    // 20261031 ZJH 触发延时：按「%g」印
    if (strName == "TriggerDelay") { std::snprintf(szBuf, sizeof(szBuf), "%g", p->dTriggerDelay); quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    if (strName == "TriggerSource")     { quartzCamCopyStr(pOut, nOutBytes, p->strTrigSource.c_str()); return 0; }       // 20260929 ZJH M9 C4
    // 20261031 ZJH 触发边沿：原样交回记下的值
    if (strName == "TriggerActivation") { quartzCamCopyStr(pOut, nOutBytes, p->strTrigActivation.c_str()); return 0; }
    if (strName == "Model")       { quartzCamCopyStr(pOut, nOutBytes, "FakeCam"); return 0; }  // 20261031 ZJH 型号固定
    if (strName == "Serial")      { quartzCamCopyStr(pOut, nOutBytes, "FAKE-0001"); return 0; }  // 20261031 ZJH 序列号固定，与枚举出的一致
    // 20261031 ZJH 触发模式：On / Off
    if (strName == "TriggerMode") { quartzCamCopyStr(pOut, nOutBytes, p->bTriggerMode.load() ? "On" : "Off"); return 0; }
    // 20261013 ZJH Q10a-T1 时间模型读回
    if (strName == "SimTriggerCallUs") { std::snprintf(szBuf, sizeof(szBuf), "%lld", p->nSimTriggerCallUs.load()); quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    // 20261031 ZJH 软触发到出帧的延时（微秒）
    if (strName == "SimFrameDelayUs")  { std::snprintf(szBuf, sizeof(szBuf), "%lld", p->nSimFrameDelayUs.load()); quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    if (strName == "SimWaitMode")      { quartzCamCopyStr(pOut, nOutBytes, p->bTimerWait.load() ? "timer" : "spin"); return 0; }   // 20261014 ZJH Q12a-T2
    return 3;  // 20261031 ZJH 没有这个参数
}

// 20261031 ZJH 一帧要多少字节（宿主按它备块）：未打开返回 -1
long long fakePayloadSize(void* h) {
    FakeCam* p = static_cast<FakeCam*>(h);          // 20261031 ZJH 句柄还原成实例
    if (!p || !p->bOpen.load()) return -1;          // 20261031 ZJH 空句柄或未打开：按约定返回 -1
    return static_cast<long long>(frameBytes(p));   // 20260929 ZJH M9 C3：按像素格式（1.1 起 payloadSize = 宿主块要装下的字节数）
}

// 20261031 ZJH 开始取流：起定时器产帧线程，配了延时产帧再起延时线程。已在取流直接当成功
int fakeStartGrab(void* h, char* pErr, int nErrBytes) {
    FakeCam* p = static_cast<FakeCam*>(h);  // 20261031 ZJH 句柄还原成实例
    // 20261031 ZJH 空句柄或未打开：返回 1
    if (!p || !p->bOpen.load()) { quartzCamCopyStr(pErr, nErrBytes, "not open"); return 1; }
    if (p->bGrabbing.load()) return 0;      // 20261031 ZJH 已经在取流：重复调当成功
    // 20261014 ZJH Q12a 评审 B-I3：SimFailStartGrab=N 时等 N ms 再模拟起取流失败（宿主那条回滚路：摘门铃、叫醒并停采集线程、排空 SPSC）
    if (const int nFailMs = p->nFailStartGrabMs.load(); nFailMs > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(nFailMs));   // 20261014 ZJH 让宿主的采集线程先进入等门铃
        quartzCamCopyStr(pErr, nErrBytes, "simulated startGrab failure");  // 20261031 ZJH 报模拟的起取流失败
        return 4;   // 20261014 ZJH 失败码（任意非 0）
    }
    p->bGrabbing.store(true);  // 20261031 ZJH 先置取流标志，线程一起来就进循环
    const int nIntervalMs = p->dFps > 0.0 ? static_cast<int>(1000.0 / p->dFps) : 20;  // 20261031 ZJH 定时器间隔：按帧率换算，帧率不为正时取 20 ms
    // 20260904 ZJH C++ 异常不许穿过 extern "C" 边界：std::thread 构造在系统线程句柄耗尽等极端场景可能抛
    // std::system_error。接住后把 bGrabbing 复位（不留「已声明在抓但线程没起来」的半开语义），转成错误码回传
    try {
        // 20261031 ZJH 定时器产帧线程：取流期间每隔一个间隔看一次要不要产帧
        p->thread = std::thread([p, nIntervalMs] {
            // 20261031 ZJH 停取流或关相机时退出
            while (p->bGrabbing.load()) {
                // 20260904 ZJH 触发模式下定时器不产帧，只有 softTrigger 产；掉线状态下也不产
                if (!p->bTriggerMode.load() && p->bConnected.load()) produceOne(p);
                std::this_thread::sleep_for(std::chrono::milliseconds(nIntervalMs));  // 20261031 ZJH 睡一个间隔再看，产帧耗时不扣
            }
        });
        // 20261013 ZJH Q10a-T1：延时产帧线程——只在配了 SimFrameDelayUs 时起（取流期间它不变）。到时就产一帧（掉线 / 退出触发模式时这一笔作废，
        // 同 softTrigger 的条件）；停取流时没到时的一律作废
        if (p->nSimFrameDelayUs.load() > 0) {
            // 20261031 ZJH 延时产帧线程：按登记的到时刻逐笔产帧
            p->delayThread = std::thread([p] {
                std::unique_lock<std::mutex> lk(p->delayMutex);  // 20261031 ZJH 持登记队列的锁，等条件变量时与锁外等够、产帧时放开
                // 20261031 ZJH 取流期间循环处理登记，停取流就退出
                while (p->bGrabbing.load()) {
                    if (p->dueQueue.empty()) {   // 20261013 ZJH 没有登记：等新登记或停取流
                        p->delayCv.wait_for(lk, std::chrono::milliseconds(50));  // 20261031 ZJH 被新登记或停取流叫醒，最迟 50 ms 也醒一次
                        continue;
                    }
                    const long long nWaitUs = p->dueQueue.front() - nowUs();   // 20261013 ZJH 离最早一笔到时还有多久
                    if (nWaitUs > 2000) {   // 20261013 ZJH 远：睡到差 1.5 ms（计时器粒度），醒来再看
                        p->delayCv.wait_for(lk, std::chrono::microseconds(nWaitUs - 1500));  // 20261031 ZJH 睡到离到时还差 1.5 ms，期间可被叫醒
                        continue;
                    }
                    p->dueQueue.pop_front();   // 20261013 ZJH 近：取走这一笔，锁外等够、产帧
                    lk.unlock();               // 20261031 ZJH 放锁：等够与产帧期间软触发还能登记
                    if (nWaitUs > 0) preciseWaitUs(p, nWaitUs);   // 20261014 ZJH Q12a-T2：按 SimWaitMode 等
                    // 20261031 ZJH 仍在取流、连着、且还是触发模式才产帧，否则这一笔作废
                    if (p->bGrabbing.load() && p->bConnected.load() && p->bTriggerMode.load()) produceOne(p);
                    lk.lock();         // 20261031 ZJH 重新持锁，回头看下一笔
                }
                p->dueQueue.clear();   // 20261013 ZJH 停取流：没产的作废
            });
        }
    } catch (...) {                    // 20261031 ZJH 起线程失败（如系统线程资源耗尽）
        p->bGrabbing.store(false);                    // 20261031 ZJH 复位取流标志，已起的定时器线程会随之退出
        if (p->thread.joinable()) p->thread.join();   // 20261013 ZJH 延时线程起不来时，定时器线程已经起了：收掉再报
        quartzCamCopyStr(pErr, nErrBytes, "thread start failed");  // 20261031 ZJH 报起线程失败
        return 2;  // 20261031 ZJH 2 = 起线程失败，相机保持未取流
    }
    return 0;      // 20261031 ZJH 取流已开始
}

// 20261031 ZJH 停止取流：叫停并等两条产帧线程退出，作废没到时的登记
void fakeStopGrab(void* h) {
    FakeCam* p = static_cast<FakeCam*>(h);  // 20261031 ZJH 句柄还原成实例
    if (!p) return;            // 20261031 ZJH 空句柄直接忽略
    { std::lock_guard<std::mutex> lkDelay(p->delayMutex); p->bGrabbing.store(false); }   // 20261014 ZJH Q10a 评审 A-M8：同 fakeClose
    p->delayCv.notify_all();   // 20261013 ZJH Q10a-T1：叫醒延时产帧线程退出
    if (p->thread.joinable()) p->thread.join();  // 20261031 ZJH 等定时器产帧线程退出
    if (p->delayThread.joinable()) p->delayThread.join();  // 20261031 ZJH 等延时产帧线程退出
    std::lock_guard<std::mutex> lk(p->delayMutex);         // 20261031 ZJH 线程都退了，持锁清登记队列
    p->dueQueue.clear();       // 20261013 ZJH 停取流之后才登记进来的（与停取流擦肩的软触发）也作废
}

// 20261031 ZJH 软触发一次：1 = 已受理，0 = 不在触发模式取流（或已掉线）而被忽略
int fakeSoftTrigger(void* h) {
    FakeCam* p = static_cast<FakeCam*>(h);  // 20261031 ZJH 句柄还原成实例
    // 20260904 ZJH 真相机在 TriggerMode=Off 时忽略 TriggerSoftware 命令，这里保持一致：否则连续模式下
    // 定时器线程与本次调用线程会同时 produceOne，变成两个生产者同时推 Task 4 的单生产者 SPSC 队列
    if (!p || !p->bGrabbing.load() || !p->bConnected.load() || !p->bTriggerMode.load()) return 0;
    // 20261013 ZJH Q10a-T1：触发调用本身的耗时（GigE 软触发一次往返）
    const long long nCallUs = p->nSimTriggerCallUs.load();
    if (nCallUs > 0) preciseWaitUs(p, nCallUs);   // 20261014 ZJH Q12a-T2：按 SimWaitMode 等
    // 20261013 ZJH Q10a-T1：延时产帧——只登记、马上返回（真相机的软触发也是发完命令就回），帧由延时产帧线程产
    const long long nDelayUs = p->nSimFrameDelayUs.load();
    // 20261031 ZJH 配了延时产帧：登记到时刻、叫醒延时线程，马上返回
    if (nDelayUs > 0) {
        {
            std::lock_guard<std::mutex> lk(p->delayMutex);  // 20261031 ZJH 持登记队列的锁
            p->dueQueue.push_back(nowUs() + nDelayUs);      // 20261031 ZJH 登记这一笔的到时刻（单调钟微秒）
        }
        p->delayCv.notify_one();  // 20261031 ZJH 叫醒延时产帧线程
        return 1;                 // 20261031 ZJH 已受理，帧稍后由延时线程产
    }
    produceOne(p);                // 20261031 ZJH 没配延时：在调用线程上当场产一帧
    return 1;                     // 20261031 ZJH 已受理
}

// 20261031 ZJH 连着没有：1 = 连着，「Disconnect」造故障后为 0
int fakeIsConnected(void* h) {
    FakeCam* p = static_cast<FakeCam*>(h);  // 20261031 ZJH 句柄还原成实例
    return (p && p->bConnected.load()) ? 1 : 0;  // 20261031 ZJH 空句柄当没连着
}

#ifndef QUARTZ_FAKE_ABI_V10                      // 20261031 ZJH 编译条件：不是 1.0 变体
// 20260929 ZJH M9 C3：参数描述（「键=值\n」多行，格式见 CameraAbi.h）；1.0 变体没有这个函数
int fakeGetFeatureInfo(void* h, const char* szName, char* pOut, int nOutBytes) {
    FakeCam* p = static_cast<FakeCam*>(h);       // 20261031 ZJH 句柄还原成实例
    if (!p || !szName || !p->bOpen.load()) return 1;  // 20261031 ZJH 空参数或未打开：按约定返回 1
    const std::string strName(szName);                // 20261031 ZJH 转成字符串方便比对
    char szBuf[256];  // 20261031 ZJH 拼描述文本用的缓冲
    std::lock_guard<std::mutex> lock(p->mutex);       // 20261031 ZJH 持锁读，与写参数互斥
    // 20261031 ZJH 宽高：整数，16 到 4096、步长 16，可读写
    if (strName == "Width" || strName == "Height") {
        // 20261031 ZJH 按模板写出描述，当前值取宽或高
        std::snprintf(szBuf, sizeof(szBuf), "type=int\nvalue=%d\nmin=16\nmax=4096\ninc=16\naccess=rw\n",
                      strName == "Width" ? p->nWidth : p->nHeight);
    } else if (strName == "PixelFormat") {  // 20261031 ZJH 像素格式：三个枚举项
        // 20261031 ZJH 按模板写出描述，当前值按内部格式号换成格式名
        std::snprintf(szBuf, sizeof(szBuf), "type=enum\nvalue=%s\nentries=Mono8,Mono16,RGB8\naccess=rw\n",
                      p->nPixFmt == 1 ? "Mono16" : (p->nPixFmt == 2 ? "RGB8" : "Mono8"));
    } else if (strName == "ExposureTime") {  // 20261031 ZJH 曝光：浮点，20 到 1000000 微秒
        // 20261031 ZJH 按模板写出描述，带当前曝光
        std::snprintf(szBuf, sizeof(szBuf), "type=float\nvalue=%g\nmin=20\nmax=1000000\naccess=rw\n", p->dExposure);
    } else if (strName == "Gain") {  // 20261031 ZJH 增益：浮点，0 到 20
        // 20261031 ZJH 按模板写出描述，带当前增益
        std::snprintf(szBuf, sizeof(szBuf), "type=float\nvalue=%g\nmin=0\nmax=20\naccess=rw\n", p->dGain);
    } else if (strName == "TriggerMode") {  // 20261031 ZJH 触发模式：Off / On 两项
        // 20261031 ZJH 按模板写出描述，带当前模式
        std::snprintf(szBuf, sizeof(szBuf), "type=enum\nvalue=%s\nentries=Off,On\naccess=rw\n", p->bTriggerMode.load() ? "On" : "Off");
    } else if (strName == "SimTriggerCallUs" || strName == "SimFrameDelayUs") {  // 20261031 ZJH 时间模型两个参数：整数微秒，0 到 10000000
        // 20261014 ZJH Q10a 评审 A-M16：时间模型两个参数也给描述（取流中改 SimFrameDelayUs 由 setFeature 拒）
        std::snprintf(szBuf, sizeof(szBuf), "type=int\nvalue=%lld\nmin=0\nmax=10000000\naccess=rw\n",
                      strName == "SimTriggerCallUs" ? p->nSimTriggerCallUs.load() : p->nSimFrameDelayUs.load());
    } else if (strName == "SimWaitMode") {  // 20261031 ZJH 等待方式：spin / timer 两项
        // 20261014 ZJH Q12a-T2：等待方式（spin / timer）
        std::snprintf(szBuf, sizeof(szBuf), "type=enum\nvalue=%s\nentries=spin,timer\naccess=rw\n", p->bTimerWait.load() ? "timer" : "spin");
    } else {        // 20261031 ZJH 其余参数没有描述
        return 3;   // 没有这个参数
    }
    const int nNeed = static_cast<int>(std::strlen(szBuf)) + 1;  // 20261031 ZJH 连结尾零一共要多少字节
    if (!pOut || nOutBytes < nNeed) return -nNeed;   // 缓冲不足：报需要的字节数
    quartzCamCopyStr(pOut, nOutBytes, szBuf);        // 20261031 ZJH 拷进调用方缓冲
    return 0;  // 20261031 ZJH 成功
}
#endif

// 20261031 ZJH 函数表：成员顺序必须与「QuartzCameraVTable」一一对应
const QuartzCameraVTable g_vtable = {
#ifdef QUARTZ_FAKE_ABI_V10  // 20261031 ZJH 编译条件：1.0 变体
    static_cast<unsigned int>(QUARTZ_CAMERA_VTABLE_SIZE_V10),   // 20260929 ZJH M9 C3：1.0 变体按 1.0 大小上报（尾部 getFeatureInfo 留空）
#else                       // 20261031 ZJH 正常编法
    static_cast<unsigned int>(sizeof(QuartzCameraVTable)),      // 20261031 ZJH 首成员：本头的完整表大小（含 1.1 的尾部函数）
#endif
    fakeBrand, fakeEnumerate, fakeCreate, fakeDestroy, fakeOpen, fakeClose,  // 20261031 ZJH 以下 13 个是 1.0 起就有的函数，顺序同表定义
    fakeSetFeature, fakeGetFeature, fakePayloadSize, fakeStartGrab, fakeStopGrab,
    fakeSoftTrigger, fakeIsConnected
#ifndef QUARTZ_FAKE_ABI_V10  // 20261031 ZJH 非 1.0 变体才在表尾挂上 1.1 的函数
    , fakeGetFeatureInfo   // 20260929 ZJH M9 C3：1.1
#endif
};

}  // namespace

#ifdef QUARTZ_FAKE_ABI_V10  // 20261031 ZJH 1.0 变体：导出的版本号冒充 1.0
extern "C" QUARTZ_CAM_EXPORT unsigned int quartzCameraAbiVersion(void) { return (1u << 16) | 0u; }   // 20260929 ZJH M9 C3：冒充 1.0 插件
#else                       // 20261031 ZJH 正常编法
// 20261031 ZJH 导出：ABI 版本号（同宿主头文件），宿主比对主次版本决定加不加载
extern "C" QUARTZ_CAM_EXPORT unsigned int quartzCameraAbiVersion(void) { return QUARTZ_CAMERA_ABI_VERSION; }
#endif
// 20261031 ZJH 导出：函数表地址，宿主经它调全部功能
extern "C" QUARTZ_CAM_EXPORT const QuartzCameraVTable* quartzCameraVTable(void) { return &g_vtable; }
