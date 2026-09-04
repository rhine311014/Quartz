// 20260904 ZJH 假相机插件（S2 设计 §11）：让相机插件宿主、包装类、采集线程这整条链在没有真相机的
// 机器上也能被自动化用例覆盖。真插件的行为分叉靠人工验收清单逐条对照，见 docs/验收记录-S2.md
#include "CameraAbi.h"
#include <atomic>
#include <chrono>
#include <cstdio>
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
    int                 nWidth  = 64;
    int                 nHeight = 48;
    double              dFps    = 50.0;
    std::mutex          mutex;                  // 20260904 ZJH 护 api 与三个尺寸字段：产帧线程读，控制线程写
};

// 20260904 ZJH 全进程一个标志：让用例不必先拿到实例就能让下一次 open 失败
std::atomic<bool> g_bFailNextOpen{false};

long long nowUs() {
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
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
    f.nFrameId = nId; f.nTsUs = nowUs(); f.nLostPacket = 0;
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

void* fakeCreate(void) { return new FakeCam(); }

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
    p->thread = std::thread([p, nIntervalMs] {
        while (p->bGrabbing.load()) {
            // 20260904 ZJH 触发模式下定时器不产帧，只有 softTrigger 产；掉线状态下也不产
            if (!p->bTriggerMode.load() && p->bConnected.load()) produceOne(p);
            std::this_thread::sleep_for(std::chrono::milliseconds(nIntervalMs));
        }
    });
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
    if (!p || !p->bGrabbing.load() || !p->bConnected.load()) return 0;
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
