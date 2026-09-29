// 20260904 ZJH 假相机插件（S2 设计 §11）：让相机插件宿主、包装类、采集线程这整条链在没有真相机的
// 机器上也能被自动化用例覆盖。真插件的行为分叉靠人工验收清单逐条对照，见 docs/验收记录-S2a.md
#include "CameraAbi.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>   // 20260905 ZJH std::atoi/atof（下面 setFeature 解析 Width/Height/AcquisitionFrameRate 用）；此前一直靠 <string> 传递包含才编得过，显式补上不再赌 STL 实现的间接包含关系
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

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
    std::mutex          mutex;                  // 20260904 ZJH 护 api 与三个尺寸字段：产帧线程读，控制线程写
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

// 20260904 ZJH 产一帧：取块、填渐变、交出去。池空（acquireBlock 返回 NULL）时直接返回，
// 由宿主自己计丢帧——插件绝不自己分配顶上
void produceOne(FakeCam* p) {
    unsigned long long nBytes = 0;
    unsigned char* pBlock = p->api.acquireBlock ? p->api.acquireBlock(p->api.pUser, &nBytes) : nullptr;
    if (!pBlock) return;
    const unsigned long long nNeed = static_cast<unsigned long long>(p->nWidth) * p->nHeight;
    if (nBytes < nNeed) {                                    // 块不够大：还回去并告警，绝不越界写
        if (p->api.releaseBlock) p->api.releaseBlock(p->api.pUser, pBlock);
        if (p->api.log) p->api.log(p->api.pUser, 2, "block too small");
        return;
    }
    const unsigned long long nId = p->nFrameId.fetch_add(1) + 1;
    for (int r = 0; r < p->nHeight; ++r)                     // 行渐变随帧号平移，肉眼可辨帧序
        std::memset(pBlock + static_cast<size_t>(r) * p->nWidth,
                    static_cast<int>((r + nId) & 0xFF), static_cast<size_t>(p->nWidth));
    QuartzRawFrameC f{};
    f.pData = pBlock; f.nWidth = p->nWidth; f.nHeight = p->nHeight; f.nChannels = 1;
    f.nFrameId = nId; f.nTsUs = p->bEpochClock.load() ? epochUs() : nowUs(); f.nLostPacket = 0;   // 20260929 ZJH M9 C2：可选纪元时间戳
    if (p->api.onFrame) p->api.onFrame(p->api.pUser, &f);
}

const char* fakeBrand(void) { return "Fake"; }

int fakeEnumerate(char* pBuf, int nBufBytes) {
    const char* szLine = "FAKE-0001\tFakeCam\tFake\n";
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
    p->bGrabbing.store(false);
    if (p->thread.joinable()) p->thread.join();       // 20260904 ZJH 必须 join：线程还在跑时销毁实例就是访问已释放对象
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
    if (strName == "TriggerSource" || strName == "TriggerActivation" || strName == "PixelFormat") return 0;
    if (strName == "Width")           { p->nWidth  = std::atoi(szValue); return 0; }
    if (strName == "Height")          { p->nHeight = std::atoi(szValue); return 0; }
    if (strName == "AcquisitionFrameRate") { p->dFps = std::atof(szValue); return 0; }
    if (strName == "DeviceClock")     { p->bEpochClock.store(strValue == "epoch"); return 0; }   // 20260929 ZJH M9 C2：steady / epoch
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
    if (strName == "PixelFormat") { quartzCamCopyStr(pOut, nOutBytes, "Mono8"); return 0; }
    if (strName == "Model")       { quartzCamCopyStr(pOut, nOutBytes, "FakeCam"); return 0; }
    if (strName == "Serial")      { quartzCamCopyStr(pOut, nOutBytes, "FAKE-0001"); return 0; }
    if (strName == "TriggerMode") { quartzCamCopyStr(pOut, nOutBytes, p->bTriggerMode.load() ? "On" : "Off"); return 0; }
    return 3;
}

long long fakePayloadSize(void* h) {
    FakeCam* p = static_cast<FakeCam*>(h);
    if (!p || !p->bOpen.load()) return -1;
    return static_cast<long long>(p->nWidth) * p->nHeight;
}

int fakeStartGrab(void* h, char* pErr, int nErrBytes) {
    FakeCam* p = static_cast<FakeCam*>(h);
    if (!p || !p->bOpen.load()) { quartzCamCopyStr(pErr, nErrBytes, "not open"); return 1; }
    if (p->bGrabbing.load()) return 0;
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
    } catch (...) {
        p->bGrabbing.store(false);
        quartzCamCopyStr(pErr, nErrBytes, "thread start failed");
        return 2;
    }
    return 0;
}

void fakeStopGrab(void* h) {
    FakeCam* p = static_cast<FakeCam*>(h);
    if (!p) return;
    p->bGrabbing.store(false);
    if (p->thread.joinable()) p->thread.join();
}

int fakeSoftTrigger(void* h) {
    FakeCam* p = static_cast<FakeCam*>(h);
    // 20260904 ZJH 真相机在 TriggerMode=Off 时忽略 TriggerSoftware 命令，这里保持一致：否则连续模式下
    // 定时器线程与本次调用线程会同时 produceOne，变成两个生产者同时推 Task 4 的单生产者 SPSC 队列
    if (!p || !p->bGrabbing.load() || !p->bConnected.load() || !p->bTriggerMode.load()) return 0;
    produceOne(p);
    return 1;
}

int fakeIsConnected(void* h) {
    FakeCam* p = static_cast<FakeCam*>(h);
    return (p && p->bConnected.load()) ? 1 : 0;
}

const QuartzCameraVTable g_vtable = {
    static_cast<unsigned int>(sizeof(QuartzCameraVTable)),
    fakeBrand, fakeEnumerate, fakeCreate, fakeDestroy, fakeOpen, fakeClose,
    fakeSetFeature, fakeGetFeature, fakePayloadSize, fakeStartGrab, fakeStopGrab,
    fakeSoftTrigger, fakeIsConnected
};

}  // namespace

extern "C" QUARTZ_CAM_EXPORT unsigned int quartzCameraAbiVersion(void) { return QUARTZ_CAMERA_ABI_VERSION; }
extern "C" QUARTZ_CAM_EXPORT const QuartzCameraVTable* quartzCameraVTable(void) { return &g_vtable; }
