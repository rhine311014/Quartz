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
    int nLine = 0;  // 20261031 ZJH 线号（0 起）：沿事件是输入号，复位事件是输出号
    int nValue = 0;                              // 沿：新电平（1 = 上升）
};

// 20261031 ZJH 一台假设备的全部状态：create 时 new 出来，宿主拿的句柄就是它的地址
struct FakeIo {
    std::mutex              mutex;               // 护下面全部状态（宿主会从多条线程同时调进来）
    std::condition_variable cv;                  // 叫醒事件线程
    bool                    bOpen = false;       // 20261031 ZJH 已打开（open 成功之后、close 之前）
    bool                    bStop = false;       // 20261031 ZJH 叫事件线程退出循环的标志
    QuartzIoHostApi         api{};               // 宿主回调（open 时拷一份）
    int                     nIn[kInputs] = {};   // 20261031 ZJH 各路输入的当前电平（0 / 1），由同号输出回环得来
    int                     nOut[kOutputs] = {};  // 20261031 ZJH 各路输出的当前电平（0 / 1）
    int                     nLight[kLights] = {};  // 20261031 ZJH 各光源通道的当前亮度（千分比）
    int                     nStrobes[kLights] = {};  // 20261031 ZJH 各光源通道累计的频闪次数（假设备只记次数）
    std::vector<Event>      vecEvents;           // 待办
    std::thread             thread;              // 事件线程
};

// 20260929 ZJH 锁内调用：设输出、回环到同号输入；输入电平真变了才排一个沿（同电平重复写不出沿，同真设备）
void setOutputLocked(FakeIo* p, int nLine, int nValue) {
    p->nOut[nLine] = nValue;  // 20261031 ZJH 先记下这一路输出的新电平
    // 20261031 ZJH 有同号输入、且电平真的变了，才回环并排一个沿
    if (nLine < kInputs && p->nIn[nLine] != nValue) {
        p->nIn[nLine] = nValue;  // 20261031 ZJH 回环：同号输入跟着变成同一电平
        // 20261031 ZJH 排一个立即到点的沿事件，由事件线程去回调宿主
        p->vecEvents.push_back({std::chrono::steady_clock::now(), 0, nLine, nValue});
    }
}

// 20260929 ZJH 事件线程：按到点先后处理待办；回调宿主时放锁（宿主回调里可能再调插件函数，比如读输入）
void eventLoop(FakeIo* p) {
    std::unique_lock<std::mutex> lk(p->mutex);  // 20261031 ZJH 循环里持着锁，只在等条件变量与回调宿主时放开
    // 20261031 ZJH 一直跑到 close 置停止标志为止
    while (!p->bStop) {
        auto itNext = p->vecEvents.end();   // 最早到点的那一项（同时刻按排队先后）
        // 20261031 ZJH 线性扫一遍全部待办，挑到点时刻最早的那一项
        for (auto it = p->vecEvents.begin(); it != p->vecEvents.end(); ++it)
            if (itNext == p->vecEvents.end() || it->due < itNext->due) itNext = it;
        if (itNext == p->vecEvents.end()) { p->cv.wait(lk); continue; }  // 20261031 ZJH 没有待办：睡到有人排事件或叫停
        // 20261031 ZJH 最早那项还没到点：睡到它的时刻，被新事件提前叫醒就回头重挑
        if (itNext->due > std::chrono::steady_clock::now()) { p->cv.wait_until(lk, itNext->due); continue; }
        const Event ev = *itNext;  // 20261031 ZJH 先拷出来再删，删后迭代器就失效了
        p->vecEvents.erase(itNext);  // 20261031 ZJH 从待办里摘掉这一项
        if (ev.nKind == 1) { setOutputLocked(p, ev.nLine, 0); continue; }   // 脉冲到点复位（可能再排一个下降沿）
        const QuartzIoHostApi api = p->api;  // 20261031 ZJH 放锁前拷一份回调表，放锁后不再碰共享状态
        lk.unlock();                 // 20261031 ZJH 回调宿主前放锁：宿主回调里可能再调进插件
        // 20261031 ZJH 宿主登记了沿回调才调：带线号与沿向（1 = 上升沿，0 = 下降沿）
        if (api.onInputEdge) api.onInputEdge(api.pUser, ev.nLine, ev.nValue ? 1 : 0);
        lk.lock();                   // 20261031 ZJH 回调返回后重新持锁，回到循环头挑下一项
    }
}

// 20260929 ZJH 公共检查：打开了没有、号在不在范围里；不过就写原因返回非 0
int checkLocked(const FakeIo* p, int nIndex, int nCount, const char* szWhat, char* pErr, int nErrBytes) {
    if (!p->bOpen) { quartzIoCopyStr(pErr, nErrBytes, "not open"); return 1; }  // 20261031 ZJH 设备没打开：返回 1
    // 20261031 ZJH 号越界：错误文字报出合法范围，返回 2
    if (nIndex < 0 || nIndex >= nCount) {
        char sz[96];  // 20261031 ZJH 拼错误文字用的缓冲
        std::snprintf(sz, sizeof(sz), "%s %d out of range 0..%d", szWhat, nIndex, nCount - 1);  // 20261031 ZJH 例如「input line 9 out of range 0..7」
        quartzIoCopyStr(pErr, nErrBytes, sz);  // 20261031 ZJH 截断拷进调用方的错误缓冲
        return 2;     // 20261031 ZJH 2 = 号越界
    }
    return 0;         // 20261031 ZJH 检查通过
}

// 20261031 ZJH 品牌名：宿主按它登记插件，同品牌只认先登记的那个
const char* fakeBrand() { return "Fake"; }

// 20261031 ZJH 枚举设备：假插件只有一台「sim」，返回设备个数
int fakeEnumerate(char* pOut, int nOutBytes) {
    quartzIoCopyStr(pOut, nOutBytes, "sim");  // 20261031 ZJH 唯一的设备名，截断拷进调用方的缓冲
    return 1;  // 20261031 ZJH 设备个数 1
}

// 20261031 ZJH 新建一台设备实例，返回的指针就是宿主拿着的句柄
void* fakeCreate() { return new FakeIo(); }

// 20261031 ZJH 关设备：叫停并等事件线程退出，再清掉没到点的待办。没开过或已关过就什么都不做
void fakeClose(void* h) {
    FakeIo* p = static_cast<FakeIo*>(h);  // 20261031 ZJH 句柄还原成设备实例
    if (!p) return;                       // 20261031 ZJH 空句柄直接忽略
    std::thread t;                        // 20261031 ZJH 用来把线程对象从锁内接出来，放锁后再 join
    {
        std::lock_guard<std::mutex> lk(p->mutex);  // 20261031 ZJH 锁内改状态，事件线程醒来就能看到
        if (!p->bOpen) return;                     // 20261031 ZJH 没打开（或已关过）就不用再关
        p->bOpen = false;  // 20261031 ZJH 先标成断开，之后的调用一律报「not open」
        p->bStop = true;   // 20261031 ZJH 叫事件线程退出循环
        t = std::move(p->thread);                  // 20261031 ZJH 接走线程对象：持锁 join 会死锁（线程要拿锁才能退）
    }
    p->cv.notify_all();           // 20261031 ZJH 叫醒正在睡的事件线程，让它看到停止标志
    if (t.joinable()) t.join();   // 等事件线程退出：close 返回之后不会再有回调（IoDevice 依赖这一点）
    std::lock_guard<std::mutex> lk(p->mutex);  // 20261031 ZJH 线程已退出，再持锁清待办
    p->vecEvents.clear();         // 没到点的脉冲复位、没发的沿都作废
}

// 20261031 ZJH 销毁实例：先按 close 收尾，再释放内存
void fakeDestroy(void* h) {
    FakeIo* p = static_cast<FakeIo*>(h);  // 20261031 ZJH 句柄还原成设备实例
    if (!p) return;                       // 20261031 ZJH 空句柄直接忽略
    fakeClose(h);  // 20261031 ZJH 还开着就先关，保证事件线程已退出
    delete p;      // 20261031 ZJH 释放 create 时 new 出来的实例
}

// 20261031 ZJH 打开设备：只认「sim」或空名。拷宿主回调、状态清零、起事件线程。已开着再开直接当成功
int fakeOpen(void* h, const char* szDevice, const QuartzIoHostApi* pApi, char* pErr, int nErrBytes) {
    FakeIo* p = static_cast<FakeIo*>(h);  // 20261031 ZJH 句柄还原成设备实例
    if (!p) { quartzIoCopyStr(pErr, nErrBytes, "null handle"); return 1; }  // 20261031 ZJH 空句柄：返回 1
    // 20261031 ZJH 给了设备名但不是「sim」：报没有这台设备，返回 2
    if (szDevice && *szDevice && std::strcmp(szDevice, "sim") != 0) {
        char sz[160];                     // 20261031 ZJH 拼错误文字用的缓冲
        std::snprintf(sz, sizeof(sz), "no such device: %s (fake IO only has \"sim\")", szDevice);  // 20261031 ZJH 错误文字里带上调用方给的设备名
        quartzIoCopyStr(pErr, nErrBytes, sz);  // 20261031 ZJH 截断拷进调用方的错误缓冲
        return 2;  // 20261031 ZJH 2 = 设备名不认识
    }
    std::lock_guard<std::mutex> lk(p->mutex);      // 20261031 ZJH 以下改状态都在锁内做
    if (p->bOpen) return 0;                        // 20261031 ZJH 已经开着：重复打开当成功
    p->api = pApi ? *pApi : QuartzIoHostApi{};     // 20261031 ZJH 拷一份宿主回调，没给就全空，事件线程便不回调输入沿
    std::memset(p->nIn, 0, sizeof(p->nIn));        // 新接上的设备：全部从零开始
    std::memset(p->nOut, 0, sizeof(p->nOut));      // 20261031 ZJH 输出全部复位成 0
    std::memset(p->nLight, 0, sizeof(p->nLight));  // 20261031 ZJH 光源全部熄灭
    std::memset(p->nStrobes, 0, sizeof(p->nStrobes));  // 20261031 ZJH 频闪计数清零
    p->vecEvents.clear();  // 20261031 ZJH 清掉上次残留的待办
    p->bStop = false;      // 20261031 ZJH 清停止标志，新线程才会进循环
    // 20261031 ZJH 起线程可能抛异常，接住后按失败返回
    try {
        p->thread = std::thread(eventLoop, p);     // 线程先等锁，等本函数放锁才开始跑
    } catch (...) {                                // C++ 异常不许穿出 extern "C" 边界
        quartzIoCopyStr(pErr, nErrBytes, "thread start failed");  // 20261031 ZJH 报起事件线程失败
        return 3;  // 20261031 ZJH 3 = 起线程失败，设备保持未打开
    }
    p->bOpen = true;  // 20261031 ZJH 全部就绪才标成已打开
    return 0;         // 20261031 ZJH 打开成功
}

// 20261031 ZJH 连着没有：假设备打开即算连着，返回 1 / 0
int fakeIsConnected(void* h) {
    FakeIo* p = static_cast<FakeIo*>(h);  // 20261031 ZJH 句柄还原成设备实例
    if (!p) return 0;                     // 20261031 ZJH 空句柄当没连着
    std::lock_guard<std::mutex> lk(p->mutex);  // 20261031 ZJH 持锁读打开标志
    return p->bOpen ? 1 : 0;                   // 20261031 ZJH 打开着就算连着
}

int fakeInputCount(void*) { return kInputs; }  // 20261031 ZJH 输入路数，固定 8 路
int fakeOutputCount(void*) { return kOutputs; }  // 20261031 ZJH 输出路数，固定 8 路
int fakeLightCount(void*) { return kLights; }    // 20261031 ZJH 光源通道数，固定 4 路

// 20261031 ZJH 读一路输入的当前电平（0 / 1）
int fakeReadInput(void* h, int nLine, int* pValue, char* pErr, int nErrBytes) {
    FakeIo* p = static_cast<FakeIo*>(h);         // 20261031 ZJH 句柄还原成设备实例
    if (!p || !pValue) { quartzIoCopyStr(pErr, nErrBytes, "null argument"); return 1; }  // 20261031 ZJH 空句柄或没给结果指针：返回 1
    std::lock_guard<std::mutex> lk(p->mutex);    // 20261031 ZJH 持锁读，宿主会从多条线程同时调进来
    // 20261031 ZJH 没打开或线号越界：原样返回检查给出的错误码
    if (const int nRc = checkLocked(p, nLine, kInputs, "input line", pErr, nErrBytes)) return nRc;
    *pValue = p->nIn[nLine];                     // 20261031 ZJH 交出这一路输入的电平
    return 0;  // 20261031 ZJH 读成功
}

// 20261031 ZJH 写一路输出：非 0 一律当 1，回环到同号输入，电平变了就叫醒事件线程发沿
int fakeWriteOutput(void* h, int nLine, int nValue, char* pErr, int nErrBytes) {
    FakeIo* p = static_cast<FakeIo*>(h);  // 20261031 ZJH 句柄还原成设备实例
    if (!p) { quartzIoCopyStr(pErr, nErrBytes, "null handle"); return 1; }  // 20261031 ZJH 空句柄：返回 1
    {
        std::lock_guard<std::mutex> lk(p->mutex);  // 20261031 ZJH 锁只包住改状态，放锁后再叫醒线程
        // 20261031 ZJH 没打开或线号越界：原样返回检查给出的错误码
        if (const int nRc = checkLocked(p, nLine, kOutputs, "output line", pErr, nErrBytes)) return nRc;
        setOutputLocked(p, nLine, nValue ? 1 : 0);  // 20261031 ZJH 电平归一成 0 / 1 再写，回环与排沿在里面做
    }
    p->cv.notify_all();  // 20261031 ZJH 叫醒事件线程，处理可能新排的沿
    return 0;            // 20261031 ZJH 写成功
}

// 20261031 ZJH 读一路输出的当前电平（界面显示与用例核对用）
int fakeReadOutput(void* h, int nLine, int* pValue, char* pErr, int nErrBytes) {
    FakeIo* p = static_cast<FakeIo*>(h);  // 20261031 ZJH 句柄还原成设备实例
    if (!p || !pValue) { quartzIoCopyStr(pErr, nErrBytes, "null argument"); return 1; }  // 20261031 ZJH 空句柄或没给结果指针：返回 1
    std::lock_guard<std::mutex> lk(p->mutex);  // 20261031 ZJH 持锁读
    // 20261031 ZJH 没打开或线号越界：原样返回检查给出的错误码
    if (const int nRc = checkLocked(p, nLine, kOutputs, "output line", pErr, nErrBytes)) return nRc;
    *pValue = p->nOut[nLine];                  // 20261031 ZJH 交出这一路输出的电平
    return 0;  // 20261031 ZJH 读成功
}

// 20261031 ZJH 打一个输出脉冲：立即置位，排一个脉宽毫秒后的复位待办，调用方不用等
int fakePulseOutput(void* h, int nLine, int nWidthMs, char* pErr, int nErrBytes) {
    FakeIo* p = static_cast<FakeIo*>(h);  // 20261031 ZJH 句柄还原成设备实例
    if (!p) { quartzIoCopyStr(pErr, nErrBytes, "null handle"); return 1; }  // 20261031 ZJH 空句柄：返回 1
    {
        std::lock_guard<std::mutex> lk(p->mutex);  // 20261031 ZJH 锁只包住改状态，放锁后再叫醒线程
        // 20261031 ZJH 没打开或线号越界：原样返回检查给出的错误码
        if (const int nRc = checkLocked(p, nLine, kOutputs, "output line", pErr, nErrBytes)) return nRc;
        // 20261031 ZJH 脉宽必须为正：否则报错返回 3
        if (nWidthMs <= 0) { quartzIoCopyStr(pErr, nErrBytes, "pulse width must be > 0 ms"); return 3; }
        setOutputLocked(p, nLine, 1);              // 20261031 ZJH 先置位（回环出一个上升沿）
        // 20261031 ZJH 排复位待办：到点由事件线程把这一路输出拉回 0（又回环出下降沿）
        p->vecEvents.push_back({std::chrono::steady_clock::now() + std::chrono::milliseconds(nWidthMs), 1, nLine, 0});
    }
    p->cv.notify_all();  // 20261031 ZJH 叫醒事件线程，按新待办重算该睡到何时
    return 0;            // 20261031 ZJH 脉冲已发出，复位稍后自动做
}

// 20261031 ZJH 设一路光源亮度：千分比，范围 0 到「QUARTZ_IO_LIGHT_MAX」，越界返回 3
int fakeSetLight(void* h, int nChannel, int nLevel, char* pErr, int nErrBytes) {
    FakeIo* p = static_cast<FakeIo*>(h);  // 20261031 ZJH 句柄还原成设备实例
    if (!p) { quartzIoCopyStr(pErr, nErrBytes, "null handle"); return 1; }  // 20261031 ZJH 空句柄：返回 1
    std::lock_guard<std::mutex> lk(p->mutex);  // 20261031 ZJH 持锁改亮度
    // 20261031 ZJH 没打开或通道号越界：原样返回检查给出的错误码
    if (const int nRc = checkLocked(p, nChannel, kLights, "light channel", pErr, nErrBytes)) return nRc;
    // 20261031 ZJH 亮度越界：错误文字报出合法量程，返回 3
    if (nLevel < 0 || nLevel > QUARTZ_IO_LIGHT_MAX) {
        char sz[96];  // 20261031 ZJH 拼错误文字用的缓冲
        // 20261031 ZJH 错误文字带上给的亮度与量程上限
        std::snprintf(sz, sizeof(sz), "light level %d out of range 0..%d", nLevel, QUARTZ_IO_LIGHT_MAX);
        quartzIoCopyStr(pErr, nErrBytes, sz);  // 20261031 ZJH 截断拷进调用方的错误缓冲
        return 3;     // 20261031 ZJH 3 = 参数值不合法
    }
    p->nLight[nChannel] = nLevel;              // 20261031 ZJH 假设备只记下亮度，没有真实输出
    return 0;         // 20261031 ZJH 设置成功
}

// 20261031 ZJH 读一路光源的当前亮度（千分比）
int fakeGetLight(void* h, int nChannel, int* pLevel, char* pErr, int nErrBytes) {
    FakeIo* p = static_cast<FakeIo*>(h);  // 20261031 ZJH 句柄还原成设备实例
    if (!p || !pLevel) { quartzIoCopyStr(pErr, nErrBytes, "null argument"); return 1; }  // 20261031 ZJH 空句柄或没给结果指针：返回 1
    std::lock_guard<std::mutex> lk(p->mutex);  // 20261031 ZJH 持锁读
    // 20261031 ZJH 没打开或通道号越界：原样返回检查给出的错误码
    if (const int nRc = checkLocked(p, nChannel, kLights, "light channel", pErr, nErrBytes)) return nRc;
    *pLevel = p->nLight[nChannel];             // 20261031 ZJH 交出这一通道的亮度
    return 0;  // 20261031 ZJH 读成功
}

// 20261031 ZJH 频闪一次：真设备按当前亮度亮脉宽微秒，假设备只累计次数
int fakeStrobe(void* h, int nChannel, int nWidthUs, char* pErr, int nErrBytes) {
    FakeIo* p = static_cast<FakeIo*>(h);  // 20261031 ZJH 句柄还原成设备实例
    if (!p) { quartzIoCopyStr(pErr, nErrBytes, "null handle"); return 1; }  // 20261031 ZJH 空句柄：返回 1
    std::lock_guard<std::mutex> lk(p->mutex);  // 20261031 ZJH 持锁改计数
    // 20261031 ZJH 没打开或通道号越界：原样返回检查给出的错误码
    if (const int nRc = checkLocked(p, nChannel, kLights, "light channel", pErr, nErrBytes)) return nRc;
    // 20261031 ZJH 脉宽必须为正：否则报错返回 3
    if (nWidthUs <= 0) { quartzIoCopyStr(pErr, nErrBytes, "strobe width must be > 0 us"); return 3; }
    ++p->nStrobes[nChannel];   // 假设备只记次数
    return 0;                  // 20261031 ZJH 频闪已记下
}

// 20260929 ZJH 函数表：成员顺序必须与 IoAbi.h 的 QuartzIoVTable 一一对应
const QuartzIoVTable s_vt = {
    static_cast<unsigned int>(sizeof(QuartzIoVTable)),  // 20261031 ZJH 首成员：插件编译时的表大小，宿主据此判断哪些函数指针可用
    fakeBrand, fakeEnumerate, fakeCreate, fakeDestroy, fakeOpen, fakeClose, fakeIsConnected,
    fakeInputCount, fakeOutputCount, fakeReadInput, fakeWriteOutput, fakeReadOutput, fakePulseOutput,
    fakeLightCount, fakeSetLight, fakeGetLight, fakeStrobe,
};

}  // namespace

// 20260929 ZJH 宿主核验用的变体（CMake 里同一份源码多编几个）：可以报别的版本号，看宿主拒不拒
#ifndef QUARTZ_FAKE_IO_VERSION
#define QUARTZ_FAKE_IO_VERSION QUARTZ_IO_ABI_VERSION  // 20261031 ZJH 正常编法：报与宿主相同的 ABI 版本号
#endif
// 20261031 ZJH 导出：本插件的 ABI 版本号，宿主比对主次版本决定加不加载
extern "C" QUARTZ_IO_EXPORT unsigned int quartzIoAbiVersion(void) { return QUARTZ_FAKE_IO_VERSION; }
// 20261031 ZJH 导出：函数表地址，宿主经它调全部功能
extern "C" QUARTZ_IO_EXPORT const QuartzIoVTable* quartzIoVTable(void) { return &s_vt; }
