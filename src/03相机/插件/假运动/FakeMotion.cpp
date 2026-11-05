// 20261014 ZJH Q11b-T1 假运动控制器插件（设计 docs/superpowers/specs/2026-10-14-quartz-q11b-motion-plugins-design.md §0 第 3 条）——用例与无硬件演示用。
// 设备 "sim"：4 根轴 X / Y / Z / R；设备 "sim8"：8 根轴 A0..A7（分轴给两个工位的用例）。按 200 单位 / 秒匀速走（至少 5 ms），
// 位置不起线程、每次调进来按时间现算（起点 + (目标 − 起点) × 已走时间 / 总时间）；中止 = 冻在此刻的位置、到位保持 0；
// 目标超出软限位 ±5000 时照收、到点（min(20 ms, 这一笔要走的时长)，与有没有人读状态无关）该轴报故障 42 并停在那一刻；复位故障清故障。
// 纯 C++ 标准库，不链 Qt / HALCON（同相机 / IO 插件约定）。scripts/new_camera.ps1 -Kind Motion 从本文件生成新品牌插件的骨架：
// 下面几个只给用例的宏块（QUARTZ_FAKE_MOTION_TEST_DEVICES / _NO_HALT / _NO_RESET / _SHORT_TABLE）由脚本剥掉，骨架里没有
#include "MotionAbi.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#ifndef QUARTZ_FAKE_MOTION_VERSION  // 20261031 ZJH 编译定义没指定版本号时才用缺省
#define QUARTZ_FAKE_MOTION_VERSION QUARTZ_MOTION_ABI_VERSION   // 20261014 ZJH 核验变体用编译定义改版本号
#endif

namespace {

using Clock = std::chrono::steady_clock;   // 20261014 ZJH 单调时钟

constexpr double kSpeed = 200.0;        // 20261014 ZJH 速度（单位 / 秒）
constexpr double kMinMoveS = 0.005;     // 20261014 ZJH 一笔至少走 5 ms（到位不会在 moveAbs 返回的同一刻出现）
constexpr double kSoftLimit = 5000.0;   // 20261014 ZJH 软限位（绝对值超出就故障）
constexpr double kFaultAfterS = 0.020;  // 20261014 ZJH 超限的一笔收下后多久报故障（这一笔更短时按它走完的时刻报）
constexpr int kFaultCode = 42;          // 20261014 ZJH 超限的故障码

// 20261014 ZJH 一根轴的状态
struct Axis {
    double dPos = 0.0;           // 20261014 ZJH 此刻位置（停着时就是它；走着时按时间现算后写回）
    double dStart = 0.0;         // 20261014 ZJH 这一笔的起点
    double dTarget = 0.0;        // 20261014 ZJH 这一笔的目标
    Clock::time_point t0;        // 20261014 ZJH 这一笔收下的时刻
    double dDurS = 0.0;          // 20261014 ZJH 这一笔要走多久（秒）
    bool bMoving = false;        // 20261014 ZJH 在走（本句柄下发的、还没走完 / 没被中止）
    bool bInPos = true;          // 20261014 ZJH 走到了最近一笔的目标（上电停在原地 = 到位）
    bool bFaultPending = false;  // 20261014 ZJH 这一笔超限、到点要报故障
    bool bFault = false;         // 20261014 ZJH 故障中
    int nFaultCode = 0;          // 20261014 ZJH 故障码
};

// 20261014 ZJH 一台假控制器
struct FakeMotion {
    std::mutex          mutex;         // 20261014 ZJH 护下面全部状态（宿主会从多条线程同时调进来）
    bool                bOpen = false;  // 20261014 ZJH 开着没有
    QuartzMotionHostApi api{};         // 20261014 ZJH 宿主回调（open 时拷一份）
    std::vector<Axis>   vecAxes;       // 20261014 ZJH 各轴（open 时按设备建）
    std::vector<std::string> vecNames;  // 20261014 ZJH 轴名
#ifdef QUARTZ_FAKE_MOTION_TEST_DEVICES     // 20261031 ZJH 编译条件：带用例设备的演示插件（骨架里剥掉）
    bool                bBroken = false;   // 20261014 ZJH Q11b 评审 B-I5 用例设备 broken：读位置 / 读状态必失败（核「读不出」那条路）
#endif
};

// 20261014 ZJH 锁内：按此刻时间推进一根轴（走着的算位置、到点报故障或置到位）
void updateLocked(Axis* a, Clock::time_point now) {
    if (!a->bMoving) return;   // 20261014 ZJH 停着：不变
    const double dElapsed = std::chrono::duration<double>(now - a->t0).count();   // 20261014 ZJH 已走了多久
    // 20261014 ZJH Q11b 评审 A-M7：超限的一笔在 min(20 ms, 这一笔时长) 报故障——短行程（10 ms 就走完）也照报，不看有没有人在中间读过
    const double dFaultAtS = std::min(kFaultAfterS, a->dDurS);   // 20261014 ZJH 报故障的时刻
    // 20261014 ZJH 超限的一笔到点：报故障、停在那一刻（先于到位判：走完那一刻也算故障）
    if (a->bFaultPending && dElapsed >= dFaultAtS) {
        const double dFrac = dFaultAtS / a->dDurS;   // 20261014 ZJH 报故障那一刻走了几成（≤ 1）
        a->dPos = a->dStart + (a->dTarget - a->dStart) * dFrac;   // 20261014 ZJH 停在那一刻的位置
        a->bMoving = false;          // 20261014 ZJH 不走了
        a->bFaultPending = false;    // 20261014 ZJH 已报
        a->bFault = true;            // 20261014 ZJH 故障中
        a->nFaultCode = kFaultCode;  // 20261014 ZJH 故障码
        return;                      // 20261031 ZJH 故障已报，这一笔到此为止
    }
    // 20261014 ZJH 走到了：位置 = 目标、置到位
    if (dElapsed >= a->dDurS) {
        a->dPos = a->dTarget;   // 20261014 ZJH 正好在目标上
        a->bMoving = false;     // 20261014 ZJH 停了
        a->bInPos = true;       // 20261014 ZJH 到位
        return;                 // 20261031 ZJH 已走完，不必再算半路位置
    }
    a->dPos = a->dStart + (a->dTarget - a->dStart) * (dElapsed / a->dDurS);   // 20261014 ZJH 走在半路
}

// 20261014 ZJH 锁内公共检查：打开了没有、轴号在不在范围里；不过就写原因返回非 0
int checkAxesLocked(const FakeMotion* p, const int* pAxes, int nCount, char* pErr, int nErrBytes) {
    if (!p->bOpen) { quartzMotionCopyStr(pErr, nErrBytes, "not open"); return 1; }        // 20261014 ZJH 没打开
    if (!pAxes || nCount <= 0) { quartzMotionCopyStr(pErr, nErrBytes, "no axes"); return 2; }   // 20261014 ZJH 没给轴号
    for (int i = 0; i < nCount; ++i) {   // 20261014 ZJH 逐个核
        // 20261014 ZJH 越界：说清范围
        if (pAxes[i] < 0 || pAxes[i] >= static_cast<int>(p->vecAxes.size())) {
            char sz[96];   // 20261014 ZJH 原因
            // 20261031 ZJH 原因里写出越界的轴号与合法范围
            std::snprintf(sz, sizeof(sz), "axis %d out of range 0..%d", pAxes[i], static_cast<int>(p->vecAxes.size()) - 1);
            quartzMotionCopyStr(pErr, nErrBytes, sz);   // 20261014 ZJH 交回原因
            return 3;      // 20261031 ZJH 3 = 轴号越界
        }
    }
    return 0;   // 20261014 ZJH 合格
}

#ifdef QUARTZ_FAKE_MOTION_NO_RESET                  // 20261031 ZJH 编译条件：没有复位故障的核验变体
const char* fakeBrand() { return "FakeNoReset"; }   // 20261014 ZJH Q11b 评审核验变体：没有复位故障的插件（品牌另起，不与 Fake 撞）
#else  // 20261031 ZJH 正常编法
const char* fakeBrand() { return "Fake"; }   // 20261014 ZJH 品牌
#endif

// 20261031 ZJH 枚举设备：设备名按换行分隔写进输出缓冲，返回台数
int fakeEnumerate(char* pOut, int nOutBytes) {
#ifdef QUARTZ_FAKE_MOTION_TEST_DEVICES  // 20261031 ZJH 编译条件：带用例设备「broken」
    quartzMotionCopyStr(pOut, nOutBytes, "sim\nsim8\nbroken");   // 20261014 ZJH 两台演示设备 + 一台用例设备
    return 3;  // 20261031 ZJH 3 台
#else          // 20261031 ZJH 没有用例设备时：只有两台演示设备
    quartzMotionCopyStr(pOut, nOutBytes, "sim\nsim8");   // 20261014 ZJH 两台设备
    return 2;  // 20261031 ZJH 2 台
#endif
}

void* fakeCreate() { return new FakeMotion(); }   // 20261014 ZJH 句柄

// 20261031 ZJH 关设备：先把本句柄下发过、还在走的轴冻在此刻位置，再标成关了
void fakeClose(void* h) {
    FakeMotion* p = static_cast<FakeMotion*>(h);   // 20261014 ZJH 这台
    if (!p) return;                                // 20261014 ZJH 空句柄：什么都不做
    std::lock_guard<std::mutex> lk(p->mutex);      // 20261014 ZJH 锁
    const Clock::time_point now = Clock::now();    // 20261014 ZJH 此刻
    // 20261014 ZJH 先中止本句柄下发过、还在走的轴（约定：Q11b 评审 A-M8 不碰没下发过的轴——假控制器的轴都只归这个句柄）
    for (Axis& a : p->vecAxes) {
        updateLocked(&a, now);   // 20261014 ZJH 推进到此刻
        if (a.bMoving) {         // 20261014 ZJH 还在走的：冻住
            a.bMoving = false;   // 20261031 ZJH 停在推进后的位置，到位保持 0
            a.bFaultPending = false;  // 20261031 ZJH 没到点的超限故障也不再报
        }
    }
    p->bOpen = false;   // 20261014 ZJH 关了
}

// 20261031 ZJH 销毁实例：先关，再释放内存
void fakeDestroy(void* h) {
    FakeMotion* p = static_cast<FakeMotion*>(h);   // 20261014 ZJH 这台
    if (!p) return;   // 20261014 ZJH 空句柄
    fakeClose(h);     // 20261014 ZJH 先关
    delete p;         // 20261014 ZJH 再删
}

// 20261031 ZJH 打开设备：按设备名建轴（空名当「sim」），拷宿主回调，各轴上电在 0、到位。设备名不认识返回 2
int fakeOpen(void* h, const char* szDevice, const QuartzMotionHostApi* pApi, char* pErr, int nErrBytes) {
    FakeMotion* p = static_cast<FakeMotion*>(h);   // 20261014 ZJH 这台
    if (!p) { quartzMotionCopyStr(pErr, nErrBytes, "null handle"); return 1; }   // 20261014 ZJH 空句柄
    const char* szDev = (szDevice && *szDevice) ? szDevice : "sim";   // 20261014 ZJH 空 = sim
    std::vector<std::string> vecNames;   // 20261014 ZJH 这台设备的轴名
#ifdef QUARTZ_FAKE_MOTION_TEST_DEVICES   // 20261031 ZJH 编译条件：带用例设备
    bool bBroken = false;   // 20261014 ZJH 是不是用例设备 broken
#endif
    // 20261031 ZJH 按设备名定轴：「sim」4 轴、「sim8」8 轴，其余报没有这台
    if (std::strcmp(szDev, "sim") == 0) {
        vecNames = {"X", "Y", "Z", "R"};   // 20261014 ZJH 4 轴
    } else if (std::strcmp(szDev, "sim8") == 0) {  // 20261031 ZJH 设备「sim8」：轴名 A0 到 A7
        for (int i = 0; i < 8; ++i) vecNames.push_back("A" + std::to_string(i));   // 20261014 ZJH 8 轴
#ifdef QUARTZ_FAKE_MOTION_TEST_DEVICES     // 20261031 ZJH 编译条件：带用例设备时多认一台「broken」
    } else if (std::strcmp(szDev, "broken") == 0) {  // 20261031 ZJH 用例设备「broken」
        vecNames = {"B0", "B1"};   // 20261014 ZJH 用例设备：2 轴，读位置 / 读状态必失败
        bBroken = true;            // 20261031 ZJH 标成读必失败的用例设备
#endif
    } else {            // 20261031 ZJH 别的设备名：没有这台
        char sz[160];   // 20261014 ZJH 原因
        std::snprintf(sz, sizeof(sz), "no such device '%s' (have: sim, sim8)", szDev);  // 20261031 ZJH 原因里写出给的设备名与有哪几台
        quartzMotionCopyStr(pErr, nErrBytes, sz);   // 20261014 ZJH 交回原因
        return 2;       // 20261031 ZJH 2 = 没有这台设备
    }
    {
        std::lock_guard<std::mutex> lk(p->mutex);                  // 20261014 ZJH 锁
        if (pApi) p->api = *pApi;                                  // 20261014 ZJH 拷宿主回调
        p->vecNames = vecNames;                                    // 20261014 ZJH 轴名
        p->vecAxes.assign(vecNames.size(), Axis{});                // 20261014 ZJH 上电：都在 0、到位
#ifdef QUARTZ_FAKE_MOTION_TEST_DEVICES  // 20261031 ZJH 编译条件：带用例设备
        p->bBroken = bBroken;                                      // 20261014 ZJH 用例设备
#endif
        p->bOpen = true;                                           // 20261014 ZJH 开了
    }
    if (p->api.log) p->api.log(p->api.pUser, 1, "fake motion opened");   // 20261014 ZJH 打一行日志（锁外调宿主）
    return 0;  // 20261031 ZJH 打开成功
}

// 20261031 ZJH 连着没有：假控制器打开即连着，返回 1 / 0
int fakeIsConnected(void* h) {
    FakeMotion* p = static_cast<FakeMotion*>(h);   // 20261014 ZJH 这台
    if (!p) return 0;                              // 20261014 ZJH 空句柄 = 没连着
    std::lock_guard<std::mutex> lk(p->mutex);      // 20261014 ZJH 锁
    return p->bOpen ? 1 : 0;   // 20261014 ZJH 开着就连着
}

// 20261031 ZJH 轴数：打开之后才有效，没打开报 0
int fakeAxisCount(void* h) {
    FakeMotion* p = static_cast<FakeMotion*>(h);   // 20261014 ZJH 这台
    if (!p) return 0;                              // 20261014 ZJH 空句柄 = 0 根
    std::lock_guard<std::mutex> lk(p->mutex);      // 20261014 ZJH 锁
    return p->bOpen ? static_cast<int>(p->vecAxes.size()) : 0;   // 20261014 ZJH 打开之后才有效
}

// 20261031 ZJH 取一根轴的轴名（界面与报错用）：1 = 空句柄，2 = 没打开或轴号越界
int fakeAxisName(void* h, int nAxis, char* pOut, int nOutBytes) {
    FakeMotion* p = static_cast<FakeMotion*>(h);   // 20261014 ZJH 这台
    if (!p) return 1;                              // 20261014 ZJH 空句柄
    std::lock_guard<std::mutex> lk(p->mutex);      // 20261014 ZJH 锁
    if (!p->bOpen || nAxis < 0 || nAxis >= static_cast<int>(p->vecNames.size())) return 2;   // 20261014 ZJH 没打开 / 越界
    quartzMotionCopyStr(pOut, nOutBytes, p->vecNames[static_cast<size_t>(nAxis)].c_str());  // 20261014 ZJH 拷轴名（总带 '\0'）
    return 0;  // 20261031 ZJH 取到了
}

// 20261031 ZJH 绝对定位：不阻塞，收下就返回 0。几根轴全收或全拒，有轴故障或目标不是有限数就整笔拒
int fakeMoveAbs(void* h, const int* pAxes, const double* pTargets, int nCount, char* pErr, int nErrBytes) {
    FakeMotion* p = static_cast<FakeMotion*>(h);   // 20261014 ZJH 这台
    if (!p) { quartzMotionCopyStr(pErr, nErrBytes, "null handle"); return 1; }   // 20261014 ZJH 空句柄
    std::lock_guard<std::mutex> lk(p->mutex);      // 20261014 ZJH 锁
    if (const int nRc = checkAxesLocked(p, pAxes, nCount, pErr, nErrBytes)) return nRc;   // 20261014 ZJH 没打开 / 轴号不对
    if (!pTargets) { quartzMotionCopyStr(pErr, nErrBytes, "no targets"); return 4; }   // 20261014 ZJH 没给目标
    const Clock::time_point now = Clock::now();   // 20261014 ZJH 此刻
    // 20261014 ZJH 先推进、再查：有一根故障或目标不是有限数，整笔拒（一根都不动——约定「全收或全拒」）
    for (int i = 0; i < nCount; ++i) {
        Axis& a = p->vecAxes[static_cast<size_t>(pAxes[i])];   // 20261014 ZJH 这根轴
        updateLocked(&a, now);                                 // 20261014 ZJH 推进到此刻
        // 20261014 ZJH 故障中：拒、点名轴与故障码
        if (a.bFault) {
            char sz[96];   // 20261014 ZJH 原因
            // 20261031 ZJH 原因里点名轴号与故障码
            std::snprintf(sz, sizeof(sz), "axis %d faulted (code %d)", pAxes[i], a.nFaultCode);
            quartzMotionCopyStr(pErr, nErrBytes, sz);   // 20261014 ZJH 交回原因
            return 5;      // 20261031 ZJH 5 = 有轴在故障中，整笔拒
        }
        // 20261014 ZJH 非有限目标：拒
        if (!std::isfinite(pTargets[i])) {
            quartzMotionCopyStr(pErr, nErrBytes, "target not finite");  // 20261031 ZJH 报目标不是有限数
            return 6;  // 20261031 ZJH 6 = 目标是 NaN 或无穷，整笔拒
        }
    }
    // 20261014 ZJH 收下：起点 = 此刻位置（走的途中改目标也从这里起）、到位清 0（约定：返回前清）
    for (int i = 0; i < nCount; ++i) {
        Axis& a = p->vecAxes[static_cast<size_t>(pAxes[i])];   // 20261014 ZJH 这根轴
        a.dStart = a.dPos;                                      // 20261014 ZJH 起点
        a.dTarget = pTargets[i];                                // 20261014 ZJH 目标
        a.t0 = now;                                             // 20261014 ZJH 收下的时刻
        a.dDurS = std::max(std::fabs(a.dTarget - a.dStart) / kSpeed, kMinMoveS);   // 20261014 ZJH 要走多久（至少 5 ms）
        a.bMoving = true;                                       // 20261014 ZJH 在走
        a.bInPos = false;                                       // 20261014 ZJH 到位清 0
        a.bFaultPending = std::fabs(a.dTarget) > kSoftLimit;    // 20261014 ZJH 超软限位：到点报故障
    }
    return 0;   // 20261014 ZJH 收下了
}

// 20261031 ZJH 读几根轴的此刻位置：成功时写满 nCount 个
int fakeReadPos(void* h, const int* pAxes, double* pOut, int nCount, char* pErr, int nErrBytes) {
    FakeMotion* p = static_cast<FakeMotion*>(h);   // 20261014 ZJH 这台
    if (!p) { quartzMotionCopyStr(pErr, nErrBytes, "null handle"); return 1; }   // 20261014 ZJH 空句柄
    std::lock_guard<std::mutex> lk(p->mutex);      // 20261014 ZJH 锁
    if (const int nRc = checkAxesLocked(p, pAxes, nCount, pErr, nErrBytes)) return nRc;   // 20261014 ZJH 没打开 / 轴号不对
    if (!pOut) { quartzMotionCopyStr(pErr, nErrBytes, "no output"); return 4; }   // 20261014 ZJH 没地方写
#ifdef QUARTZ_FAKE_MOTION_TEST_DEVICES            // 20261031 ZJH 编译条件：带用例设备
    if (p->bBroken) { quartzMotionCopyStr(pErr, nErrBytes, "read failure (test device 'broken')"); return 7; }   // 20261014 ZJH 用例设备：读必失败
#endif
    const Clock::time_point now = Clock::now();   // 20261014 ZJH 此刻
    // 20261014 ZJH 推进后取位置（写满 nCount 个，约定）
    for (int i = 0; i < nCount; ++i) {
        Axis& a = p->vecAxes[static_cast<size_t>(pAxes[i])];   // 20261014 ZJH 这根轴
        updateLocked(&a, now);                                 // 20261014 ZJH 推进到此刻
        pOut[i] = a.dPos;                                      // 20261014 ZJH 交回位置
    }
    return 0;  // 20261031 ZJH 读成功
}

// 20261031 ZJH 读几根轴合起来的状态：就绪、到位、故障、运动中四个位，外加第一根故障轴的故障码
int fakeStatus(void* h, const int* pAxes, int nCount, unsigned int* pFlags, int* pFaultCode, char* pErr, int nErrBytes) {
    FakeMotion* p = static_cast<FakeMotion*>(h);   // 20261014 ZJH 这台
    if (!p) { quartzMotionCopyStr(pErr, nErrBytes, "null handle"); return 1; }   // 20261014 ZJH 空句柄
    std::lock_guard<std::mutex> lk(p->mutex);      // 20261014 ZJH 锁
    if (const int nRc = checkAxesLocked(p, pAxes, nCount, pErr, nErrBytes)) return nRc;   // 20261014 ZJH 没打开 / 轴号不对
#ifdef QUARTZ_FAKE_MOTION_TEST_DEVICES             // 20261031 ZJH 编译条件：带用例设备
    if (p->bBroken) { quartzMotionCopyStr(pErr, nErrBytes, "read failure (test device 'broken')"); return 7; }   // 20261014 ZJH 用例设备：读必失败
#endif
    const Clock::time_point now = Clock::now();   // 20261014 ZJH 此刻
    bool bAllReady = true;    // 20261014 ZJH 都就绪（走的途中也就绪：能收新目标）
    bool bAllInPos = true;    // 20261014 ZJH 都到位
    bool bAnyFault = false;   // 20261014 ZJH 任一故障
    bool bAnyMoving = false;  // 20261014 ZJH 任一在动
    int nCode = 0;            // 20261014 ZJH 第一根故障轴的故障码
    // 20261014 ZJH 推进后合起来
    for (int i = 0; i < nCount; ++i) {
        Axis& a = p->vecAxes[static_cast<size_t>(pAxes[i])];   // 20261014 ZJH 这根轴
        updateLocked(&a, now);                                 // 20261014 ZJH 推进到此刻
        // 20261014 ZJH 故障轴：不就绪、记第一根的故障码
        if (a.bFault) {
            bAllReady = false;  // 20261031 ZJH 故障轴不能收指令，整组不就绪
            if (!bAnyFault) nCode = a.nFaultCode;  // 20261031 ZJH 只记第一根故障轴的码
            bAnyFault = true;                      // 20261031 ZJH 整组算故障
        }
        if (!a.bInPos) bAllInPos = false;     // 20261014 ZJH 有一根没到
        if (a.bMoving) bAnyMoving = true;     // 20261014 ZJH 有一根在走
    }
    unsigned int nFlags = 0;   // 20261014 ZJH 状态位
    if (bAllReady) nFlags |= QUARTZ_MOTION_ST_READY;     // 20261014 ZJH 就绪
    if (bAllInPos) nFlags |= QUARTZ_MOTION_ST_INPOS;     // 20261014 ZJH 到位
    if (bAnyFault) nFlags |= QUARTZ_MOTION_ST_FAULT;     // 20261014 ZJH 故障
    if (bAnyMoving) nFlags |= QUARTZ_MOTION_ST_MOVING;   // 20261014 ZJH 运动中
    if (pFlags) *pFlags = nFlags;            // 20261014 ZJH 交回状态位
    if (pFaultCode) *pFaultCode = nCode;     // 20261014 ZJH 交回故障码
    return 0;  // 20261031 ZJH 读成功
}

// 20261031 ZJH 中止几根轴：在走的冻在此刻位置、不续走、到位保持 0，停着的不变。之后新的下发照收
int fakeHalt(void* h, const int* pAxes, int nCount, char* pErr, int nErrBytes) {
    FakeMotion* p = static_cast<FakeMotion*>(h);   // 20261014 ZJH 这台
    if (!p) { quartzMotionCopyStr(pErr, nErrBytes, "null handle"); return 1; }   // 20261014 ZJH 空句柄
    std::lock_guard<std::mutex> lk(p->mutex);      // 20261014 ZJH 锁
    if (const int nRc = checkAxesLocked(p, pAxes, nCount, pErr, nErrBytes)) return nRc;   // 20261014 ZJH 没打开 / 轴号不对
    const Clock::time_point now = Clock::now();   // 20261014 ZJH 此刻
    // 20261014 ZJH 推进到此刻、冻住（到位保持 0：被中止的那一笔没走到；之后照收新指令，没有锁存）
    for (int i = 0; i < nCount; ++i) {
        Axis& a = p->vecAxes[static_cast<size_t>(pAxes[i])];   // 20261014 ZJH 这根轴
        updateLocked(&a, now);                                 // 20261014 ZJH 推进到此刻
        // 20261014 ZJH 在走的：停下、不报待报的故障
        if (a.bMoving) {
            a.bMoving = false;  // 20261031 ZJH 停在推进后的位置
            a.bFaultPending = false;  // 20261031 ZJH 没到点的超限故障作废
        }
    }
    return 0;  // 20261031 ZJH 中止完成
}

// 20261031 ZJH 复位几根轴的故障：只清故障标志与码，位置不动、不算到位
int fakeResetFault(void* h, const int* pAxes, int nCount, char* pErr, int nErrBytes) {
    FakeMotion* p = static_cast<FakeMotion*>(h);   // 20261014 ZJH 这台
    if (!p) { quartzMotionCopyStr(pErr, nErrBytes, "null handle"); return 1; }   // 20261014 ZJH 空句柄
    std::lock_guard<std::mutex> lk(p->mutex);      // 20261014 ZJH 锁
    if (const int nRc = checkAxesLocked(p, pAxes, nCount, pErr, nErrBytes)) return nRc;   // 20261014 ZJH 没打开 / 轴号不对
    // 20261014 ZJH 清故障（位置不动、不算到位）
    for (int i = 0; i < nCount; ++i) {
        Axis& a = p->vecAxes[static_cast<size_t>(pAxes[i])];   // 20261014 ZJH 这根轴
        a.bFault = false;       // 20261014 ZJH 不故障了
        a.nFaultCode = 0;       // 20261014 ZJH 码清零
    }
    return 0;                   // 20261031 ZJH 复位完成
}

// 20261014 ZJH 函数表（全部填上；只给用例的核验变体在这里摘掉某一项）
QuartzMotionVTable makeVTable() {
    // 20261031 ZJH 按表定义的顺序把函数全部填上
    QuartzMotionVTable t = {
        // 20261031 ZJH 首项是表大小（本头的完整大小），其后是 1.0 起就有的各函数
        sizeof(QuartzMotionVTable), &fakeBrand, &fakeEnumerate, &fakeCreate, &fakeDestroy, &fakeOpen, &fakeClose, &fakeIsConnected,
        &fakeAxisCount, &fakeAxisName, &fakeMoveAbs, &fakeReadPos, &fakeStatus, &fakeHalt, &fakeResetFault,
    };
#ifdef QUARTZ_FAKE_MOTION_NO_HALT  // 20261031 ZJH 编译条件：没有中止的核验变体
    t.halt = nullptr;         // 20261014 ZJH Q11b 评审 A-I4 核验变体：没有中止（宿主该拒、点名缺 halt）
#endif
#ifdef QUARTZ_FAKE_MOTION_NO_RESET  // 20261031 ZJH 编译条件：没有复位故障的核验变体
    t.resetFault = nullptr;   // 20261014 ZJH Q11b 评审核验变体：没有复位故障（可空，宿主照收）
#endif
#ifdef QUARTZ_FAKE_MOTION_SHORT_TABLE  // 20261031 ZJH 编译条件：函数表过短的核验变体
    t.nStructSize = static_cast<unsigned int>(QUARTZ_MOTION_VTABLE_SIZE_V10 - sizeof(void*));   // 20261014 ZJH Q11b 变异 H03 核验变体：函数表比 1.0 还短（宿主该拒）
#endif
    return t;   // 20261014 ZJH 交回
}

const QuartzMotionVTable s_vtable = makeVTable();   // 20261014 ZJH 进程内常驻的函数表

}  // namespace

// 20261031 ZJH 导出：ABI 版本号，宿主比对主次版本决定加不加载
extern "C" QUARTZ_MOTION_EXPORT unsigned int quartzMotionAbiVersion(void) {
    return QUARTZ_FAKE_MOTION_VERSION;   // 20261014 ZJH 核验变体用编译定义改它
}

// 20261031 ZJH 导出：函数表地址，宿主经它调全部功能
extern "C" QUARTZ_MOTION_EXPORT const QuartzMotionVTable* quartzMotionVTable(void) {
    return &s_vtable;   // 20261014 ZJH 函数表
}
