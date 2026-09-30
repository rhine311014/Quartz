// 20260929 ZJH M9 C6a（设计 §1「C6 细化」）：假 IO / 光源插件——用例与无硬件演示用。
// 一台设备，名 "sim"：8 路输入、8 路输出、4 路光源。**输出回环到同号输入**（写输出 k = 外面把输入 k 拉到同一电平），
// 电平一变就在插件自己的事件线程上回调输入沿（真设备的沿也来自驱动线程，IoAbi.h 约定不许在宿主调进来的函数里同步回调）；
// 脉冲 = 置位，到点由事件线程复位（复位又回环出一个下降沿）。纯 C++ 标准库，不链 Qt / HALCON（同相机插件约定）
#include "IoAbi.h"

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

namespace {

constexpr int kInputs = 8;    // 输入路数
constexpr int kOutputs = 8;   // 输出路数
constexpr int kLights = 4;    // 光源通道数

// 20260929 ZJH 事件线程的待办：到点回调一个输入沿，或到点把脉冲的输出复位
struct Event {
    std::chrono::steady_clock::time_point due;   // 到点时刻
    int nKind = 0;                               // 0 = 回调输入沿，1 = 脉冲复位
    int nLine = 0;
    int nValue = 0;                              // 沿：新电平（1 = 上升）
};

struct FakeIo {
    std::mutex              mutex;               // 护下面全部状态（宿主会从多条线程同时调进来）
    std::condition_variable cv;                  // 叫醒事件线程
    bool                    bOpen = false;
    bool                    bStop = false;
    QuartzIoHostApi         api{};               // 宿主回调（open 时拷一份）
    int                     nIn[kInputs] = {};
    int                     nOut[kOutputs] = {};
    int                     nLight[kLights] = {};
    int                     nStrobes[kLights] = {};
    std::vector<Event>      vecEvents;           // 待办
    std::thread             thread;              // 事件线程
};

// 20260929 ZJH 锁内调用：设输出、回环到同号输入；输入电平真变了才排一个沿（同电平重复写不出沿，同真设备）
void setOutputLocked(FakeIo* p, int nLine, int nValue) {
    p->nOut[nLine] = nValue;
    if (nLine < kInputs && p->nIn[nLine] != nValue) {
        p->nIn[nLine] = nValue;
        p->vecEvents.push_back({std::chrono::steady_clock::now(), 0, nLine, nValue});
    }
}

// 20260929 ZJH 事件线程：按到点先后处理待办；回调宿主时放锁（宿主回调里可能再调插件函数，比如读输入）
void eventLoop(FakeIo* p) {
    std::unique_lock<std::mutex> lk(p->mutex);
    while (!p->bStop) {
        auto itNext = p->vecEvents.end();   // 最早到点的那一项（同时刻按排队先后）
        for (auto it = p->vecEvents.begin(); it != p->vecEvents.end(); ++it)
            if (itNext == p->vecEvents.end() || it->due < itNext->due) itNext = it;
        if (itNext == p->vecEvents.end()) { p->cv.wait(lk); continue; }
        if (itNext->due > std::chrono::steady_clock::now()) { p->cv.wait_until(lk, itNext->due); continue; }
        const Event ev = *itNext;
        p->vecEvents.erase(itNext);
        if (ev.nKind == 1) { setOutputLocked(p, ev.nLine, 0); continue; }   // 脉冲到点复位（可能再排一个下降沿）
        const QuartzIoHostApi api = p->api;
        lk.unlock();
        if (api.onInputEdge) api.onInputEdge(api.pUser, ev.nLine, ev.nValue ? 1 : 0);
        lk.lock();
    }
}

// 20260929 ZJH 公共检查：打开了没有、号在不在范围里；不过就写原因返回非 0
int checkLocked(const FakeIo* p, int nIndex, int nCount, const char* szWhat, char* pErr, int nErrBytes) {
    if (!p->bOpen) { quartzIoCopyStr(pErr, nErrBytes, "not open"); return 1; }
    if (nIndex < 0 || nIndex >= nCount) {
        char sz[96];
        std::snprintf(sz, sizeof(sz), "%s %d out of range 0..%d", szWhat, nIndex, nCount - 1);
        quartzIoCopyStr(pErr, nErrBytes, sz);
        return 2;
    }
    return 0;
}

const char* fakeBrand() { return "Fake"; }

int fakeEnumerate(char* pOut, int nOutBytes) {
    quartzIoCopyStr(pOut, nOutBytes, "sim");
    return 1;
}

void* fakeCreate() { return new FakeIo(); }

void fakeClose(void* h) {
    FakeIo* p = static_cast<FakeIo*>(h);
    if (!p) return;
    std::thread t;
    {
        std::lock_guard<std::mutex> lk(p->mutex);
        if (!p->bOpen) return;
        p->bOpen = false;
        p->bStop = true;
        t = std::move(p->thread);
    }
    p->cv.notify_all();
    if (t.joinable()) t.join();   // 等事件线程退出：close 返回之后不会再有回调（IoDevice 依赖这一点）
    std::lock_guard<std::mutex> lk(p->mutex);
    p->vecEvents.clear();         // 没到点的脉冲复位、没发的沿都作废
}

void fakeDestroy(void* h) {
    FakeIo* p = static_cast<FakeIo*>(h);
    if (!p) return;
    fakeClose(h);
    delete p;
}

int fakeOpen(void* h, const char* szDevice, const QuartzIoHostApi* pApi, char* pErr, int nErrBytes) {
    FakeIo* p = static_cast<FakeIo*>(h);
    if (!p) { quartzIoCopyStr(pErr, nErrBytes, "null handle"); return 1; }
    if (szDevice && *szDevice && std::strcmp(szDevice, "sim") != 0) {
        char sz[160];
        std::snprintf(sz, sizeof(sz), "no such device: %s (fake IO only has \"sim\")", szDevice);
        quartzIoCopyStr(pErr, nErrBytes, sz);
        return 2;
    }
    std::lock_guard<std::mutex> lk(p->mutex);
    if (p->bOpen) return 0;
    p->api = pApi ? *pApi : QuartzIoHostApi{};
    std::memset(p->nIn, 0, sizeof(p->nIn));        // 新接上的设备：全部从零开始
    std::memset(p->nOut, 0, sizeof(p->nOut));
    std::memset(p->nLight, 0, sizeof(p->nLight));
    std::memset(p->nStrobes, 0, sizeof(p->nStrobes));
    p->vecEvents.clear();
    p->bStop = false;
    try {
        p->thread = std::thread(eventLoop, p);     // 线程先等锁，等本函数放锁才开始跑
    } catch (...) {                                // C++ 异常不许穿出 extern "C" 边界
        quartzIoCopyStr(pErr, nErrBytes, "thread start failed");
        return 3;
    }
    p->bOpen = true;
    return 0;
}

int fakeIsConnected(void* h) {
    FakeIo* p = static_cast<FakeIo*>(h);
    if (!p) return 0;
    std::lock_guard<std::mutex> lk(p->mutex);
    return p->bOpen ? 1 : 0;
}

int fakeInputCount(void*) { return kInputs; }
int fakeOutputCount(void*) { return kOutputs; }
int fakeLightCount(void*) { return kLights; }

int fakeReadInput(void* h, int nLine, int* pValue, char* pErr, int nErrBytes) {
    FakeIo* p = static_cast<FakeIo*>(h);
    if (!p || !pValue) { quartzIoCopyStr(pErr, nErrBytes, "null argument"); return 1; }
    std::lock_guard<std::mutex> lk(p->mutex);
    if (const int nRc = checkLocked(p, nLine, kInputs, "input line", pErr, nErrBytes)) return nRc;
    *pValue = p->nIn[nLine];
    return 0;
}

int fakeWriteOutput(void* h, int nLine, int nValue, char* pErr, int nErrBytes) {
    FakeIo* p = static_cast<FakeIo*>(h);
    if (!p) { quartzIoCopyStr(pErr, nErrBytes, "null handle"); return 1; }
    {
        std::lock_guard<std::mutex> lk(p->mutex);
        if (const int nRc = checkLocked(p, nLine, kOutputs, "output line", pErr, nErrBytes)) return nRc;
        setOutputLocked(p, nLine, nValue ? 1 : 0);
    }
    p->cv.notify_all();
    return 0;
}

int fakeReadOutput(void* h, int nLine, int* pValue, char* pErr, int nErrBytes) {
    FakeIo* p = static_cast<FakeIo*>(h);
    if (!p || !pValue) { quartzIoCopyStr(pErr, nErrBytes, "null argument"); return 1; }
    std::lock_guard<std::mutex> lk(p->mutex);
    if (const int nRc = checkLocked(p, nLine, kOutputs, "output line", pErr, nErrBytes)) return nRc;
    *pValue = p->nOut[nLine];
    return 0;
}

int fakePulseOutput(void* h, int nLine, int nWidthMs, char* pErr, int nErrBytes) {
    FakeIo* p = static_cast<FakeIo*>(h);
    if (!p) { quartzIoCopyStr(pErr, nErrBytes, "null handle"); return 1; }
    {
        std::lock_guard<std::mutex> lk(p->mutex);
        if (const int nRc = checkLocked(p, nLine, kOutputs, "output line", pErr, nErrBytes)) return nRc;
        if (nWidthMs <= 0) { quartzIoCopyStr(pErr, nErrBytes, "pulse width must be > 0 ms"); return 3; }
        setOutputLocked(p, nLine, 1);
        p->vecEvents.push_back({std::chrono::steady_clock::now() + std::chrono::milliseconds(nWidthMs), 1, nLine, 0});
    }
    p->cv.notify_all();
    return 0;
}

int fakeSetLight(void* h, int nChannel, int nLevel, char* pErr, int nErrBytes) {
    FakeIo* p = static_cast<FakeIo*>(h);
    if (!p) { quartzIoCopyStr(pErr, nErrBytes, "null handle"); return 1; }
    std::lock_guard<std::mutex> lk(p->mutex);
    if (const int nRc = checkLocked(p, nChannel, kLights, "light channel", pErr, nErrBytes)) return nRc;
    if (nLevel < 0 || nLevel > QUARTZ_IO_LIGHT_MAX) {
        char sz[96];
        std::snprintf(sz, sizeof(sz), "light level %d out of range 0..%d", nLevel, QUARTZ_IO_LIGHT_MAX);
        quartzIoCopyStr(pErr, nErrBytes, sz);
        return 3;
    }
    p->nLight[nChannel] = nLevel;
    return 0;
}

int fakeGetLight(void* h, int nChannel, int* pLevel, char* pErr, int nErrBytes) {
    FakeIo* p = static_cast<FakeIo*>(h);
    if (!p || !pLevel) { quartzIoCopyStr(pErr, nErrBytes, "null argument"); return 1; }
    std::lock_guard<std::mutex> lk(p->mutex);
    if (const int nRc = checkLocked(p, nChannel, kLights, "light channel", pErr, nErrBytes)) return nRc;
    *pLevel = p->nLight[nChannel];
    return 0;
}

int fakeStrobe(void* h, int nChannel, int nWidthUs, char* pErr, int nErrBytes) {
    FakeIo* p = static_cast<FakeIo*>(h);
    if (!p) { quartzIoCopyStr(pErr, nErrBytes, "null handle"); return 1; }
    std::lock_guard<std::mutex> lk(p->mutex);
    if (const int nRc = checkLocked(p, nChannel, kLights, "light channel", pErr, nErrBytes)) return nRc;
    if (nWidthUs <= 0) { quartzIoCopyStr(pErr, nErrBytes, "strobe width must be > 0 us"); return 3; }
    ++p->nStrobes[nChannel];   // 假设备只记次数
    return 0;
}

// 20260929 ZJH 函数表：成员顺序必须与 IoAbi.h 的 QuartzIoVTable 一一对应
const QuartzIoVTable s_vt = {
    static_cast<unsigned int>(sizeof(QuartzIoVTable)),
    fakeBrand, fakeEnumerate, fakeCreate, fakeDestroy, fakeOpen, fakeClose, fakeIsConnected,
    fakeInputCount, fakeOutputCount, fakeReadInput, fakeWriteOutput, fakeReadOutput, fakePulseOutput,
    fakeLightCount, fakeSetLight, fakeGetLight, fakeStrobe,
};

}  // namespace

// 20260929 ZJH 宿主核验用的变体（CMake 里同一份源码多编几个）：可以报别的版本号，看宿主拒不拒
#ifndef QUARTZ_FAKE_IO_VERSION
#define QUARTZ_FAKE_IO_VERSION QUARTZ_IO_ABI_VERSION
#endif
extern "C" QUARTZ_IO_EXPORT unsigned int quartzIoAbiVersion(void) { return QUARTZ_FAKE_IO_VERSION; }
extern "C" QUARTZ_IO_EXPORT const QuartzIoVTable* quartzIoVTable(void) { return &s_vt; }
