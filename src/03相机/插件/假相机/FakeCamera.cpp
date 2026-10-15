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
#ifndef NOMINMAX
#define NOMINMAX              // 20261014 ZJH Q12a-T2：别让 windows.h 的 min / max 宏撞 std::min / std::max
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN   // 20261014 ZJH Q12a-T2：windows.h 只带常用部分（少编译、少宏冲突）
#endif
#include <windows.h>          // 20261014 ZJH Q12a-T2：高精度可等待计时器（SimWaitMode=timer）

namespace {

struct FakeCam {
    QuartzCameraHostApi api{};
    std::atomic<bool>   bOpen{false};
    std::atomic<bool>   bGrabbing{false};
    std::atomic<bool>   bConnected{false};
    std::atomic<bool>   bTriggerMode{false};
    std::atomic<unsigned long long> nFrameId{0};
    std::thread         thread;
    int                 nWidth  = 64;    // 20260904 ZJH 取流期间不得改，见 ICamera.h 线程契约（open 时下发、取流期间不变），produceOne 才能安全无锁读
                                          // 20260905 ZJH 终审修复波（M9，复审收窄措辞）：TriggerMode 可在取流中切（宿主用例就这么做），但不得与 softTrigger 并发，否则定时器线程与
                                          // softTrigger 调用线程有双生产者窗口——fakeStartGrab 起的定时器线程按 bTriggerMode 决定
                                          // 要不要自己 produceOne，取流期间才切会让"定时器线程读到旧值继续自动产帧"与"这一刻
                                          // softTrigger 调用线程也在 produceOne"同时发生，两个线程一起摸同一条单生产者 SPSC
    int                 nHeight = 48;    // 20260904 ZJH 同上
    double              dFps    = 50.0;
    // 20260929 ZJH M9 C2：时间戳用哪只钟——false = 单调时钟（缺省，原行为）；true = 1970 纪元（system_clock），模拟海康 nHostTimeStamp 那种厂商纪元
    std::atomic<bool>   bEpochClock{false};
    // 20260929 ZJH M9 C3：像素格式（0 = Mono8、1 = Mono16、2 = RGB8 平面；与宽高同一把锁、取流期间不改）与几个只存不用的参数（设备页 / 在线改参用例读写）
    int                 nPixFmt       = 0;
    double              dExposure     = 5000.0;
    double              dGain         = 0.0;
    int                 nOffsetX      = 0;
    int                 nOffsetY      = 0;
    double              dTriggerDelay = 0.0;
    // 20260929 ZJH M9 C4：记住触发源与边沿（用例读回核对装配层按工位配置下发了什么）；RejectTriggerDelay=1 模拟没有 / 写不进触发延时的机型
    std::string         strTrigSource     = "Line0";
    std::string         strTrigActivation = "RisingEdge";
    bool                bRejectTriggerDelay = false;
    // 20260929 ZJH M9 C6c：亮度随曝光（ExposureBrightness=1 才生效，缺省照旧出渐变——既有用例的像素断言不受影响）：Mono8 整幅常数 = 50 × 曝光 / 5000，钳到 255。
    // 出帧线程无锁读，所以曝光另存一份原子量
    std::atomic<bool>   bExposureBrightness{false};
    std::atomic<double> dExposureLive{5000.0};
    std::mutex          mutex;                  // 20260904 ZJH 护 api 与三个尺寸字段：产帧线程读，控制线程写
    // 20261013 ZJH Q10a-T1 时间模型（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §4、裁定 Q10a-R5；缺省 0 = 原行为）：
    // SimTriggerCallUs = 软触发调用本身阻塞多久（GigE 软触发一次往返）；SimFrameDelayUs > 0 = 软触发只登记、马上返回，
    // 由延时产帧线程在这么久之后产帧（曝光 + 传输）。触发模式下只有那条线程产帧——单生产者照旧（所以取流时不许改 SimFrameDelayUs）
    std::atomic<long long>  nSimTriggerCallUs{0};
    std::atomic<long long>  nSimFrameDelayUs{0};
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

long long nowUs() {
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

// 20260929 ZJH M9 C2：1970 纪元的微秒数，给「DeviceClock=epoch」用
long long epochUs() {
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
    due.QuadPart = -nUs * 10;
    if (!SetWaitableTimerEx(s_timer.h, &due, 0, nullptr, nullptr, nullptr, 0)) return false;   // 20261014 ZJH 设不上：退回自旋
    return WaitForSingleObject(s_timer.h, INFINITE) == WAIT_OBJECT_0;   // 20261014 ZJH 等到点（等的时候不占核）
}

// 20261013 ZJH Q10a-T1：等够 nUs 微秒——大头 sleep（Windows 计时器粒度 1–15 ms），最后 2 ms 让出 CPU 自旋，免得 1 ms 级的模拟时长被睡成十几毫秒。
// 20261014 ZJH Q12a-T2：SimWaitMode=timer 时用高精度可等待计时器等、不自旋（建不出来退回自旋，日志只记一次）
void preciseWaitUs(FakeCam* p, long long nUs) {
    if (nUs <= 0) return;   // 20261014 ZJH 不用等
    if (p->bTimerWait.load()) {   // 20261014 ZJH timer 模式
        const long long nEndTimer = nowUs() + nUs;   // 20261014 ZJH 到点时刻
        if (timerWaitUs(nUs)) {
            // 20261014 ZJH Q12a 评审 B-m6：计时器偶尔早到零点几毫秒——差的那一点让出式补足（极少发生、只补零头，不算自旋等待）
            while (nowUs() < nEndTimer) std::this_thread::yield();
            return;   // 20261014 ZJH 等够了
        }
        // 20261014 ZJH 计时器不可用：记一次日志、本次退回自旋（下面原样）
        if (!p->bTimerFallbackLogged.exchange(true) && p->api.log) p->api.log(p->api.pUser, 2, "high-resolution waitable timer unavailable, SimWaitMode=timer falls back to spin");
    }
    const long long nEnd = nowUs() + nUs;   // 20261013 ZJH 到点时刻
    const long long nCoarse = nUs - 2000;   // 20261013 ZJH 先睡的那一段
    if (nCoarse > 0) std::this_thread::sleep_for(std::chrono::microseconds(nCoarse));
    while (nowUs() < nEnd) std::this_thread::yield();   // 20261013 ZJH 余下的自旋（睡过头时这里一次也不转）
}

// 20260929 ZJH M9 C3：一帧要多少字节（按当前像素格式；RGB 是三个平面）
unsigned long long frameBytes(const FakeCam* p) {
    const unsigned long long nPix = static_cast<unsigned long long>(p->nWidth) * static_cast<unsigned long long>(p->nHeight);
    return p->nPixFmt == 1 ? nPix * 2 : (p->nPixFmt == 2 ? nPix * 3 : nPix);
}

// 20260904 ZJH 产一帧：取块、填渐变、交出去。池空（acquireBlock 返回 NULL）时直接返回，
// 由宿主自己计丢帧——插件绝不自己分配顶上
void produceOne(FakeCam* p) {
    unsigned long long nBytes = 0;
    unsigned char* pBlock = p->api.acquireBlock ? p->api.acquireBlock(p->api.pUser, &nBytes) : nullptr;
    if (!pBlock) return;
    const unsigned long long nNeed = frameBytes(p);           // 20260929 ZJH M9 C3：按像素格式
    if (nBytes < nNeed) {                                    // 块不够大：还回去并告警，绝不越界写
        if (p->api.releaseBlock) p->api.releaseBlock(p->api.pUser, pBlock);
        if (p->api.log) p->api.log(p->api.pUser, 2, "block too small");
        return;
    }
    const unsigned long long nId = p->nFrameId.fetch_add(1) + 1;
    const size_t nPix = static_cast<size_t>(p->nWidth) * static_cast<size_t>(p->nHeight);
    if (p->nPixFmt == 1) {                                   // 20260929 ZJH M9 C3：Mono16（12 位数据）：行渐变 ×16
        unsigned short* p16 = reinterpret_cast<unsigned short*>(pBlock);
        for (int r = 0; r < p->nHeight; ++r) {
            const unsigned short v = static_cast<unsigned short>(((r + nId) & 0xFF) * 16);
            for (int c = 0; c < p->nWidth; ++c) p16[static_cast<size_t>(r) * p->nWidth + c] = v;
        }
    } else if (p->nPixFmt == 0 && p->bExposureBrightness.load()) {   // 20260929 ZJH M9 C6c：亮度随曝光（曝光阶梯用例）
        const double dLevel = 50.0 * p->dExposureLive.load() / 5000.0;
        const int nLevel = dLevel < 0.0 ? 0 : (dLevel > 255.0 ? 255 : static_cast<int>(dLevel + 0.5));
        std::memset(pBlock, nLevel, nPix);
    } else {
        for (int r = 0; r < p->nHeight; ++r)                 // 行渐变随帧号平移，肉眼可辨帧序
            std::memset(pBlock + static_cast<size_t>(r) * p->nWidth,
                        static_cast<int>((r + nId) & 0xFF), static_cast<size_t>(p->nWidth));
        if (p->nPixFmt == 2) {                               // 20260929 ZJH M9 C3：RGB 平面：R 就是上面的渐变，G、B 各填常数
            std::memset(pBlock + nPix, 128, nPix);
            std::memset(pBlock + 2 * nPix, 200, nPix);
        }
    }
    QuartzRawFrameC f{};
    f.pData = pBlock; f.nWidth = p->nWidth; f.nHeight = p->nHeight; f.nChannels = p->nPixFmt == 2 ? 3 : 1;
#ifdef QUARTZ_FAKE_ABI_V10
    // 20260929 ZJH M9 C3：模拟按 1.0 头编译的插件——它根本不知道帧尾这两个字段；这里故意填垃圾，宿主读了就会把帧当成未知格式
    f.nPixelFormat = 0xDEADBEEFu;
    f.nValidBits   = 0xDEADBEEFu;
#else
    f.nPixelFormat = p->nPixFmt == 1 ? QUARTZ_PIX_MONO16 : (p->nPixFmt == 2 ? QUARTZ_PIX_RGB8_PLANAR : QUARTZ_PIX_MONO8);
    f.nValidBits   = p->nPixFmt == 1 ? 12u : 8u;
#endif
    f.nFrameId = nId; f.nTsUs = p->bEpochClock.load() ? epochUs() : nowUs(); f.nLostPacket = 0;   // 20260929 ZJH M9 C2：可选纪元时间戳
    if (p->api.onFrame) p->api.onFrame(p->api.pUser, &f);
}

#ifdef QUARTZ_FAKE_ABI_V10
const char* fakeBrand(void) { return "Fake10"; }   // 20260929 ZJH M9 C3：1.0 变体另起品牌，与 Fake 同进程共存
#else
const char* fakeBrand(void) { return "Fake"; }
#endif

int fakeEnumerate(char* pBuf, int nBufBytes) {
#ifdef QUARTZ_FAKE_ABI_V10
    const char* szLine = "FAKE10-0001\tFakeCam10\tFake10\n";   // 20260929 ZJH M9 C3：1.0 变体
#else
    const char* szLine = "FAKE-0001\tFakeCam\tFake\n";
#endif
    const int nNeed = static_cast<int>(std::strlen(szLine)) + 1;
    if (!pBuf || nBufBytes < nNeed) return -nNeed;
    quartzCamCopyStr(pBuf, nBufBytes, szLine);
    return 1;
}

// 20260904 ZJH C++ 异常不许穿过 extern "C" 边界：new 失败抛的 std::bad_alloc 若原样穿透，宿主（可能是
// 另一个编译器/运行时）收到的是未定义行为而不是「创建失败」。接住后转成 C-ABI 惯用的空指针失败语义——
// 海康等真插件（Task 7）照此纪律处理；本文件里只有这里和 fakeStartGrab 真的分配/起线程，其余函数不用包
void* fakeCreate(void) {
    try {
        return new FakeCam();
    } catch (...) {
        return nullptr;
    }
}

void fakeClose(void* h);

void fakeDestroy(void* h) {
    if (!h) return;
    fakeClose(h);
    delete static_cast<FakeCam*>(h);
}

int fakeOpen(void* h, const char* szSerial, const QuartzCameraHostApi* pApi, char* pErr, int nErrBytes) {
    (void)szSerial;
    FakeCam* p = static_cast<FakeCam*>(h);
    if (!p || !pApi) { quartzCamCopyStr(pErr, nErrBytes, "null handle or api"); return 1; }
    if (g_bFailNextOpen.exchange(false)) { quartzCamCopyStr(pErr, nErrBytes, "FailNext requested"); return 2; }
    { std::lock_guard<std::mutex> lock(p->mutex); p->api = *pApi; }
    p->bOpen.store(true);
    p->bConnected.store(true);
    return 0;
}

void fakeClose(void* h) {
    FakeCam* p = static_cast<FakeCam*>(h);
    if (!p) return;
    // 20261014 ZJH Q10a 评审 A-M8：置停与通知在延时线程的锁里——它「看完在取流、还没进等待」的那一下不会漏掉这次通知
    { std::lock_guard<std::mutex> lkDelay(p->delayMutex); p->bGrabbing.store(false); }
    p->delayCv.notify_all();                          // 20261013 ZJH Q10a-T1：叫醒延时产帧线程退出
    if (p->thread.joinable()) p->thread.join();       // 20260904 ZJH 必须 join：线程还在跑时销毁实例就是访问已释放对象
    if (p->delayThread.joinable()) p->delayThread.join();   // 20261013 ZJH 同上（没停取流就关的路径）
    p->bOpen.store(false);
    p->bConnected.store(false);
}

int fakeSetFeature(void* h, const char* szName, const char* szValue, char* pErr, int nErrBytes) {
    FakeCam* p = static_cast<FakeCam*>(h);
    if (!p || !szName || !szValue) { quartzCamCopyStr(pErr, nErrBytes, "null arg"); return 1; }
    const std::string strName(szName), strValue(szValue);
    std::lock_guard<std::mutex> lock(p->mutex);
    if (strName == "FailNext")        { g_bFailNextOpen.store(strValue == "1"); return 0; }
    if (strName == "Disconnect")      { p->bConnected.store(strValue != "1"); return 0; }
    if (strName == "Reconnect")       { p->bConnected.store(true); return 0; }
    if (strName == "TriggerMode")     { p->bTriggerMode.store(strValue == "On"); return 0; }
    if (strName == "TriggerSource")      { p->strTrigSource = strValue; return 0; }       // 20260929 ZJH M9 C4：记下来给用例读回
    if (strName == "TriggerActivation")  { p->strTrigActivation = strValue; return 0; }
    if (strName == "RejectTriggerDelay") { p->bRejectTriggerDelay = strValue == "1"; return 0; }
    if (strName == "PixelFormat") {   // 20260929 ZJH M9 C3：Mono8 / Mono16 / RGB8；1.0 变体只认 Mono8（它的帧表达不了别的格式）
#ifdef QUARTZ_FAKE_ABI_V10
        return 0;
#else
        if (strValue == "Mono8")  { p->nPixFmt = 0; return 0; }
        if (strValue == "Mono16") { p->nPixFmt = 1; return 0; }
        if (strValue == "RGB8")   { p->nPixFmt = 2; return 0; }
        quartzCamCopyStr(pErr, nErrBytes, "unsupported PixelFormat");
        return 3;
#endif
    }
    if (strName == "ExposureTime")    { p->dExposure = std::atof(szValue); p->dExposureLive.store(p->dExposure); return 0; }   // 20260929 ZJH M9 C3：只存；C6c：亮度随曝光时出帧读它
    if (strName == "ExposureBrightness") { p->bExposureBrightness.store(strValue == "1"); return 0; }   // 20260929 ZJH M9 C6c
    if (strName == "Gain")            { p->dGain = std::atof(szValue); return 0; }
    if (strName == "OffsetX") { const int v = std::atoi(szValue); if (v + p->nWidth > 4096) { quartzCamCopyStr(pErr, nErrBytes, "OffsetX + Width > 4096"); return 3; } p->nOffsetX = v; return 0; }   // 20260929 ZJH M9 C4：ROI 约束
    if (strName == "OffsetY") { const int v = std::atoi(szValue); if (v + p->nHeight > 4096) { quartzCamCopyStr(pErr, nErrBytes, "OffsetY + Height > 4096"); return 3; } p->nOffsetY = v; return 0; }
    if (strName == "TriggerDelay")    {
        if (p->bRejectTriggerDelay) { quartzCamCopyStr(pErr, nErrBytes, "TriggerDelay not writable"); return 3; }   // 20260929 ZJH M9 C4：模拟没有这个节点的机型
        p->dTriggerDelay = std::atof(szValue);
        return 0;
    }
    // 20260929 ZJH M9 C4：ROI 约束与真相机（GenICam）一致——宽 + 偏移 ≤ 4096、高 + 偏移 ≤ 4096，越界的写拒绝（rc 3），
    // 用例据此验「先缩后移」的下发顺序：先写大偏移、宽还是缺省值时就会撞上
    if (strName == "Width")  { const int v = std::atoi(szValue); if (v + p->nOffsetX > 4096) { quartzCamCopyStr(pErr, nErrBytes, "Width + OffsetX > 4096"); return 3; } p->nWidth  = v; return 0; }
    if (strName == "Height") { const int v = std::atoi(szValue); if (v + p->nOffsetY > 4096) { quartzCamCopyStr(pErr, nErrBytes, "Height + OffsetY > 4096"); return 3; } p->nHeight = v; return 0; }
    if (strName == "AcquisitionFrameRate") { p->dFps = std::atof(szValue); return 0; }
    if (strName == "DeviceClock")     { p->bEpochClock.store(strValue == "epoch"); return 0; }   // 20260929 ZJH M9 C2：steady / epoch
    // 20261013 ZJH Q10a-T1 时间模型：触发调用耗时随时可改；延时产帧取流时不许改（同一时刻会有两个生产者）
    if (strName == "SimTriggerCallUs") { const long long v = std::atoll(szValue); p->nSimTriggerCallUs.store(v < 0 ? 0 : v); return 0; }
    if (strName == "SimFrameDelayUs") {
        if (p->bGrabbing.load()) { quartzCamCopyStr(pErr, nErrBytes, "SimFrameDelayUs not writable while grabbing"); return 3; }
        const long long v = std::atoll(szValue);
        p->nSimFrameDelayUs.store(v < 0 ? 0 : v);
        return 0;
    }
    // 20261014 ZJH Q12a-T2：等待方式随时可改（每次等都现读）；只认 spin / timer
    if (strName == "SimWaitMode") {
        if (strValue == "spin")  { p->bTimerWait.store(false); return 0; }
        if (strValue == "timer") { p->bTimerWait.store(true);  return 0; }
        quartzCamCopyStr(pErr, nErrBytes, "SimWaitMode must be spin or timer");
        return 3;
    }
    // 20261014 ZJH Q12a 评审 B-I3：起取流失败开关（N > 0 = 之后的 startGrab 先等 N ms 再失败，0 = 恢复）
    if (strName == "SimFailStartGrab") { const int v = std::atoi(szValue); p->nFailStartGrabMs.store(v < 0 ? 0 : v); return 0; }
    quartzCamCopyStr(pErr, nErrBytes, "unknown feature");
    return 3;
}

int fakeGetFeature(void* h, const char* szName, char* pOut, int nOutBytes) {
    FakeCam* p = static_cast<FakeCam*>(h);
    if (!p || !szName) return 1;
    const std::string strName(szName);
    char szBuf[64];
    if (strName == "Width")       { std::snprintf(szBuf, sizeof(szBuf), "%d", p->nWidth);  quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    if (strName == "Height")      { std::snprintf(szBuf, sizeof(szBuf), "%d", p->nHeight); quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    // 20260905 ZJH S2-b 终审修复波（I3 配套）：TestCameraSupervisor.cpp 的整链集成用例新增"重连后 feature 被重放"
    // 断言，需要能回读 AcquisitionFrameRate 才能验证断开期间的扰动值被重连覆盖回方案值。"%g" 而不是 "%f"：
    // dFps 存的是 fakeSetFeature 用 atof() 解析出的 double，"%f" 默认 6 位小数会印成 "30.000000"，测试要按
    // 方案原文精确比对 "30"；"%g" 对整数值的 double 只印必要位数
    if (strName == "AcquisitionFrameRate") { std::snprintf(szBuf, sizeof(szBuf), "%g", p->dFps); quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    if (strName == "PixelFormat") { quartzCamCopyStr(pOut, nOutBytes, p->nPixFmt == 1 ? "Mono16" : (p->nPixFmt == 2 ? "RGB8" : "Mono8")); return 0; }   // 20260929 ZJH M9 C3
    if (strName == "ExposureTime") { std::snprintf(szBuf, sizeof(szBuf), "%g", p->dExposure); quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    if (strName == "Gain")         { std::snprintf(szBuf, sizeof(szBuf), "%g", p->dGain); quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    if (strName == "OffsetX")      { std::snprintf(szBuf, sizeof(szBuf), "%d", p->nOffsetX); quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    if (strName == "OffsetY")      { std::snprintf(szBuf, sizeof(szBuf), "%d", p->nOffsetY); quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    if (strName == "TriggerDelay") { std::snprintf(szBuf, sizeof(szBuf), "%g", p->dTriggerDelay); quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    if (strName == "TriggerSource")     { quartzCamCopyStr(pOut, nOutBytes, p->strTrigSource.c_str()); return 0; }       // 20260929 ZJH M9 C4
    if (strName == "TriggerActivation") { quartzCamCopyStr(pOut, nOutBytes, p->strTrigActivation.c_str()); return 0; }
    if (strName == "Model")       { quartzCamCopyStr(pOut, nOutBytes, "FakeCam"); return 0; }
    if (strName == "Serial")      { quartzCamCopyStr(pOut, nOutBytes, "FAKE-0001"); return 0; }
    if (strName == "TriggerMode") { quartzCamCopyStr(pOut, nOutBytes, p->bTriggerMode.load() ? "On" : "Off"); return 0; }
    // 20261013 ZJH Q10a-T1 时间模型读回
    if (strName == "SimTriggerCallUs") { std::snprintf(szBuf, sizeof(szBuf), "%lld", p->nSimTriggerCallUs.load()); quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    if (strName == "SimFrameDelayUs")  { std::snprintf(szBuf, sizeof(szBuf), "%lld", p->nSimFrameDelayUs.load()); quartzCamCopyStr(pOut, nOutBytes, szBuf); return 0; }
    if (strName == "SimWaitMode")      { quartzCamCopyStr(pOut, nOutBytes, p->bTimerWait.load() ? "timer" : "spin"); return 0; }   // 20261014 ZJH Q12a-T2
    return 3;
}

long long fakePayloadSize(void* h) {
    FakeCam* p = static_cast<FakeCam*>(h);
    if (!p || !p->bOpen.load()) return -1;
    return static_cast<long long>(frameBytes(p));   // 20260929 ZJH M9 C3：按像素格式（1.1 起 payloadSize = 宿主块要装下的字节数）
}

int fakeStartGrab(void* h, char* pErr, int nErrBytes) {
    FakeCam* p = static_cast<FakeCam*>(h);
    if (!p || !p->bOpen.load()) { quartzCamCopyStr(pErr, nErrBytes, "not open"); return 1; }
    if (p->bGrabbing.load()) return 0;
    // 20261014 ZJH Q12a 评审 B-I3：SimFailStartGrab=N 时等 N ms 再模拟起取流失败（宿主那条回滚路：摘门铃、叫醒并停采集线程、排空 SPSC）
    if (const int nFailMs = p->nFailStartGrabMs.load(); nFailMs > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(nFailMs));   // 20261014 ZJH 让宿主的采集线程先进入等门铃
        quartzCamCopyStr(pErr, nErrBytes, "simulated startGrab failure");
        return 4;   // 20261014 ZJH 失败码（任意非 0）
    }
    p->bGrabbing.store(true);
    const int nIntervalMs = p->dFps > 0.0 ? static_cast<int>(1000.0 / p->dFps) : 20;
    // 20260904 ZJH C++ 异常不许穿过 extern "C" 边界：std::thread 构造在系统线程句柄耗尽等极端场景可能抛
    // std::system_error。接住后把 bGrabbing 复位（不留「已声明在抓但线程没起来」的半开语义），转成错误码回传
    try {
        p->thread = std::thread([p, nIntervalMs] {
            while (p->bGrabbing.load()) {
                // 20260904 ZJH 触发模式下定时器不产帧，只有 softTrigger 产；掉线状态下也不产
                if (!p->bTriggerMode.load() && p->bConnected.load()) produceOne(p);
                std::this_thread::sleep_for(std::chrono::milliseconds(nIntervalMs));
            }
        });
        // 20261013 ZJH Q10a-T1：延时产帧线程——只在配了 SimFrameDelayUs 时起（取流期间它不变）。到时就产一帧（掉线 / 退出触发模式时这一笔作废，
        // 同 softTrigger 的条件）；停取流时没到时的一律作废
        if (p->nSimFrameDelayUs.load() > 0) {
            p->delayThread = std::thread([p] {
                std::unique_lock<std::mutex> lk(p->delayMutex);
                while (p->bGrabbing.load()) {
                    if (p->dueQueue.empty()) {   // 20261013 ZJH 没有登记：等新登记或停取流
                        p->delayCv.wait_for(lk, std::chrono::milliseconds(50));
                        continue;
                    }
                    const long long nWaitUs = p->dueQueue.front() - nowUs();   // 20261013 ZJH 离最早一笔到时还有多久
                    if (nWaitUs > 2000) {   // 20261013 ZJH 远：睡到差 1.5 ms（计时器粒度），醒来再看
                        p->delayCv.wait_for(lk, std::chrono::microseconds(nWaitUs - 1500));
                        continue;
                    }
                    p->dueQueue.pop_front();   // 20261013 ZJH 近：取走这一笔，锁外等够、产帧
                    lk.unlock();
                    if (nWaitUs > 0) preciseWaitUs(p, nWaitUs);   // 20261014 ZJH Q12a-T2：按 SimWaitMode 等
                    if (p->bGrabbing.load() && p->bConnected.load() && p->bTriggerMode.load()) produceOne(p);
                    lk.lock();
                }
                p->dueQueue.clear();   // 20261013 ZJH 停取流：没产的作废
            });
        }
    } catch (...) {
        p->bGrabbing.store(false);
        if (p->thread.joinable()) p->thread.join();   // 20261013 ZJH 延时线程起不来时，定时器线程已经起了：收掉再报
        quartzCamCopyStr(pErr, nErrBytes, "thread start failed");
        return 2;
    }
    return 0;
}

void fakeStopGrab(void* h) {
    FakeCam* p = static_cast<FakeCam*>(h);
    if (!p) return;
    { std::lock_guard<std::mutex> lkDelay(p->delayMutex); p->bGrabbing.store(false); }   // 20261014 ZJH Q10a 评审 A-M8：同 fakeClose
    p->delayCv.notify_all();   // 20261013 ZJH Q10a-T1：叫醒延时产帧线程退出
    if (p->thread.joinable()) p->thread.join();
    if (p->delayThread.joinable()) p->delayThread.join();
    std::lock_guard<std::mutex> lk(p->delayMutex);
    p->dueQueue.clear();       // 20261013 ZJH 停取流之后才登记进来的（与停取流擦肩的软触发）也作废
}

int fakeSoftTrigger(void* h) {
    FakeCam* p = static_cast<FakeCam*>(h);
    // 20260904 ZJH 真相机在 TriggerMode=Off 时忽略 TriggerSoftware 命令，这里保持一致：否则连续模式下
    // 定时器线程与本次调用线程会同时 produceOne，变成两个生产者同时推 Task 4 的单生产者 SPSC 队列
    if (!p || !p->bGrabbing.load() || !p->bConnected.load() || !p->bTriggerMode.load()) return 0;
    // 20261013 ZJH Q10a-T1：触发调用本身的耗时（GigE 软触发一次往返）
    const long long nCallUs = p->nSimTriggerCallUs.load();
    if (nCallUs > 0) preciseWaitUs(p, nCallUs);   // 20261014 ZJH Q12a-T2：按 SimWaitMode 等
    // 20261013 ZJH Q10a-T1：延时产帧——只登记、马上返回（真相机的软触发也是发完命令就回），帧由延时产帧线程产
    const long long nDelayUs = p->nSimFrameDelayUs.load();
    if (nDelayUs > 0) {
        {
            std::lock_guard<std::mutex> lk(p->delayMutex);
            p->dueQueue.push_back(nowUs() + nDelayUs);
        }
        p->delayCv.notify_one();
        return 1;
    }
    produceOne(p);
    return 1;
}

int fakeIsConnected(void* h) {
    FakeCam* p = static_cast<FakeCam*>(h);
    return (p && p->bConnected.load()) ? 1 : 0;
}

#ifndef QUARTZ_FAKE_ABI_V10
// 20260929 ZJH M9 C3：参数描述（「键=值\n」多行，格式见 CameraAbi.h）；1.0 变体没有这个函数
int fakeGetFeatureInfo(void* h, const char* szName, char* pOut, int nOutBytes) {
    FakeCam* p = static_cast<FakeCam*>(h);
    if (!p || !szName || !p->bOpen.load()) return 1;
    const std::string strName(szName);
    char szBuf[256];
    std::lock_guard<std::mutex> lock(p->mutex);
    if (strName == "Width" || strName == "Height") {
        std::snprintf(szBuf, sizeof(szBuf), "type=int\nvalue=%d\nmin=16\nmax=4096\ninc=16\naccess=rw\n",
                      strName == "Width" ? p->nWidth : p->nHeight);
    } else if (strName == "PixelFormat") {
        std::snprintf(szBuf, sizeof(szBuf), "type=enum\nvalue=%s\nentries=Mono8,Mono16,RGB8\naccess=rw\n",
                      p->nPixFmt == 1 ? "Mono16" : (p->nPixFmt == 2 ? "RGB8" : "Mono8"));
    } else if (strName == "ExposureTime") {
        std::snprintf(szBuf, sizeof(szBuf), "type=float\nvalue=%g\nmin=20\nmax=1000000\naccess=rw\n", p->dExposure);
    } else if (strName == "Gain") {
        std::snprintf(szBuf, sizeof(szBuf), "type=float\nvalue=%g\nmin=0\nmax=20\naccess=rw\n", p->dGain);
    } else if (strName == "TriggerMode") {
        std::snprintf(szBuf, sizeof(szBuf), "type=enum\nvalue=%s\nentries=Off,On\naccess=rw\n", p->bTriggerMode.load() ? "On" : "Off");
    } else if (strName == "SimTriggerCallUs" || strName == "SimFrameDelayUs") {
        // 20261014 ZJH Q10a 评审 A-M16：时间模型两个参数也给描述（取流中改 SimFrameDelayUs 由 setFeature 拒）
        std::snprintf(szBuf, sizeof(szBuf), "type=int\nvalue=%lld\nmin=0\nmax=10000000\naccess=rw\n",
                      strName == "SimTriggerCallUs" ? p->nSimTriggerCallUs.load() : p->nSimFrameDelayUs.load());
    } else if (strName == "SimWaitMode") {
        // 20261014 ZJH Q12a-T2：等待方式（spin / timer）
        std::snprintf(szBuf, sizeof(szBuf), "type=enum\nvalue=%s\nentries=spin,timer\naccess=rw\n", p->bTimerWait.load() ? "timer" : "spin");
    } else {
        return 3;   // 没有这个参数
    }
    const int nNeed = static_cast<int>(std::strlen(szBuf)) + 1;
    if (!pOut || nOutBytes < nNeed) return -nNeed;   // 缓冲不足：报需要的字节数
    quartzCamCopyStr(pOut, nOutBytes, szBuf);
    return 0;
}
#endif

const QuartzCameraVTable g_vtable = {
#ifdef QUARTZ_FAKE_ABI_V10
    static_cast<unsigned int>(QUARTZ_CAMERA_VTABLE_SIZE_V10),   // 20260929 ZJH M9 C3：1.0 变体按 1.0 大小上报（尾部 getFeatureInfo 留空）
#else
    static_cast<unsigned int>(sizeof(QuartzCameraVTable)),
#endif
    fakeBrand, fakeEnumerate, fakeCreate, fakeDestroy, fakeOpen, fakeClose,
    fakeSetFeature, fakeGetFeature, fakePayloadSize, fakeStartGrab, fakeStopGrab,
    fakeSoftTrigger, fakeIsConnected
#ifndef QUARTZ_FAKE_ABI_V10
    , fakeGetFeatureInfo   // 20260929 ZJH M9 C3：1.1
#endif
};

}  // namespace

#ifdef QUARTZ_FAKE_ABI_V10
extern "C" QUARTZ_CAM_EXPORT unsigned int quartzCameraAbiVersion(void) { return (1u << 16) | 0u; }   // 20260929 ZJH M9 C3：冒充 1.0 插件
#else
extern "C" QUARTZ_CAM_EXPORT unsigned int quartzCameraAbiVersion(void) { return QUARTZ_CAMERA_ABI_VERSION; }
#endif
extern "C" QUARTZ_CAM_EXPORT const QuartzCameraVTable* quartzCameraVTable(void) { return &g_vtable; }
