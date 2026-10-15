// 20261014 ZJH Q11b-T3 运动插件实轴驱动的规格用例（设计 docs/superpowers/specs/2026-10-14-quartz-q11b-motion-plugins-design.md §4，裁定 Q11b-R4 / R5）。
// 设备用一份进程内可编排的假函数表（不走 DLL）：用例改它的设定造到位时刻、故障、读失败、中止失败、下发被拒，结果确定；
// 计数器核「该不该调插件」。真插件 DLL 的端到端在 TestAsmPluginAssembly.cpp
#include <doctest/doctest.h>
#include "AsmPluginMotion.h"   // 被测：驱动
#include "MotionDevice.h"      // 设备包装
#include <QElapsedTimer>
#include <QThread>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <mutex>
#include <thread>
#include <vector>

using namespace quartz::assembly;
using quartz::vision::MotionDevice;
namespace qal = quartz::align;

namespace {

using Clock = std::chrono::steady_clock;   // 20261014 ZJH 单调时钟

// 20261014 ZJH 可编排的假控制器（6 根轴）。所有设定与计数在锁里改 / 读
struct Scripted {
    std::mutex mutex;                          // 20261014 ZJH 护下面全部
    int nAxes = 6;                             // 20261014 ZJH 轴数
    std::vector<double> vecPos = std::vector<double>(6, 0.0);   // 20261014 ZJH 各轴位置
    std::vector<double> vecTarget = std::vector<double>(6, 0.0);   // 20261014 ZJH 各轴最近一笔的目标
    std::vector<bool> vecInPos = std::vector<bool>(6, true);    // 20261014 ZJH 各轴到位
    Clock::time_point tArrive;                 // 20261014 ZJH 这一笔到位的时刻
    bool bMoving = false;                      // 20261014 ZJH 在走
    int nArriveMs = 20;                        // 20261014 ZJH 收下后多久到位（< 0 = 永远不到）
    int nFaultAfterMs = -1;                    // 20261014 ZJH ≥ 0：收下后这么多 ms 报故障（故障码 77）
    bool bFault = false;                       // 20261014 ZJH 故障中
    bool bReady = true;                        // 20261014 ZJH 就绪
    bool bStatusFails = false;                 // 20261014 ZJH 读状态失败
    int nStatusFailAfter = -1;                 // 20261014 ZJH ≥ 0：第几次读状态起失败
    bool bMoveRefused = false;                 // 20261014 ZJH 下发被拒
    bool bHaltFails = false;                   // 20261014 ZJH 中止失败
    bool bNanPos = false;                      // 20261014 ZJH 读位置交回 NaN
    int nReadyDropAfterMs = -1;                // 20261014 ZJH 评审 A-M9 ≥ 0：收下后这么多 ms 掉就绪（不报故障）
    int nFillCount = -1;                       // 20261014 ZJH 评审 A-I6 ≥ 0：读位置只写前这么多个（漏填）
    int nStatusSleepMs = 0;                    // 20261014 ZJH 评审 A-I3 读状态在插件锁里睡这么久（卡死的 SDK 调用）
    bool bLongName = false;                    // 20261014 ZJH 评审 A-M5 轴名写满整个缓冲、不补 '\0'
    int nCloses = 0;                           // 20261014 ZJH 评审 A-I3 插件 close 调用数
    Clock::time_point tStart;                  // 20261014 ZJH 评审 A-M9 这一笔收下的时刻
    int nMoves = 0, nHalts = 0, nStatus = 0, nReads = 0;   // 20261014 ZJH 调用计数
    std::vector<int> vecLastAxes;              // 20261014 ZJH 最近一次下发的轴号
    std::vector<double> vecLastTargets;        // 20261014 ZJH 最近一次下发的目标
    bool bOpen = false;                        // 20261014 ZJH 开着
};

Scripted* g_pScript = nullptr;   // 20261014 ZJH 当前用例的假控制器（create 交回它；用例里先设好）
std::atomic<int> g_nScDestroys{0};   // 20261014 ZJH 评审 A-I3 插件 destroy 调用数（对象析构后还要核，放全局）

// 20261014 ZJH 锁内：按时间推进（到点到位 / 报故障）
void advance(Scripted* p) {
    if (!p->bMoving) return;
    const auto now = Clock::now();   // 20261014 ZJH 此刻
    // 20261014 ZJH 评审 A-M9 到点掉就绪（还在走、不报故障：模拟掉使能 / 急停只清就绪位）
    if (p->nReadyDropAfterMs >= 0 && now >= p->tStart + std::chrono::milliseconds(p->nReadyDropAfterMs)) p->bReady = false;
    if (p->nFaultAfterMs >= 0 && now >= p->tArrive - std::chrono::milliseconds(p->nArriveMs >= 0 ? p->nArriveMs : 0) + std::chrono::milliseconds(p->nFaultAfterMs)) {
        p->bFault = true;   // 20261014 ZJH 途中故障：停下
        p->bMoving = false;
        return;
    }
    if (p->nArriveMs >= 0 && now >= p->tArrive) {   // 20261014 ZJH 到点：位置 = 目标、到位
        for (int i : p->vecLastAxes) {
            p->vecPos[static_cast<size_t>(i)] = p->vecTarget[static_cast<size_t>(i)];
            p->vecInPos[static_cast<size_t>(i)] = true;
        }
        p->bMoving = false;
    }
}

const char* scBrand() { return "Scripted"; }
int scEnumerate(char* pOut, int nOutBytes) { quartzMotionCopyStr(pOut, nOutBytes, "dev"); return 1; }
void* scCreate() { return g_pScript; }   // 20261014 ZJH 借用用例的对象（destroy 不删）
void scDestroy(void*) { g_nScDestroys.fetch_add(1); }   // 20261014 ZJH 不删（对象是用例的），只计数
int scOpen(void* h, const char*, const QuartzMotionHostApi*, char*, int) { static_cast<Scripted*>(h)->bOpen = true; return 0; }
void scClose(void* h) {
    Scripted* p = static_cast<Scripted*>(h);
    std::lock_guard<std::mutex> lk(p->mutex);   // 20261014 ZJH 真插件的 close 多半也拿内部锁
    ++p->nCloses;
    p->bOpen = false;
}
int scIsConnected(void* h) { return static_cast<Scripted*>(h)->bOpen ? 1 : 0; }
int scAxisCount(void* h) { return static_cast<Scripted*>(h)->nAxes; }
int scAxisName(void* h, int nAxis, char* pOut, int nOutBytes) {
    Scripted* p = static_cast<Scripted*>(h);
    std::lock_guard<std::mutex> lk(p->mutex);
    // 20261014 ZJH 评审 A-M5 写满整个缓冲、不补 '\0'（不守约定的插件）
    if (p->bLongName) {
        std::memset(pOut, 'N', static_cast<size_t>(nOutBytes));
        return 0;
    }
    char sz[16];
    std::snprintf(sz, sizeof(sz), "J%d", nAxis);
    quartzMotionCopyStr(pOut, nOutBytes, sz);
    return 0;
}
int scMoveAbs(void* h, const int* pAxes, const double* pTargets, int nCount, char* pErr, int nErrBytes) {
    Scripted* p = static_cast<Scripted*>(h);
    std::lock_guard<std::mutex> lk(p->mutex);
    ++p->nMoves;
    if (p->bMoveRefused) { quartzMotionCopyStr(pErr, nErrBytes, "scripted refusal"); return 1; }
    p->vecLastAxes.assign(pAxes, pAxes + nCount);
    p->vecLastTargets.assign(pTargets, pTargets + nCount);
    for (int i = 0; i < nCount; ++i) {   // 20261014 ZJH 返回前清到位（约定）
        p->vecTarget[static_cast<size_t>(pAxes[i])] = pTargets[i];
        p->vecInPos[static_cast<size_t>(pAxes[i])] = false;
    }
    p->bMoving = true;
    p->tStart = Clock::now();   // 20261014 ZJH 收下的时刻
    p->tArrive = p->tStart + std::chrono::milliseconds(p->nArriveMs >= 0 ? p->nArriveMs : 0);
    return 0;
}
int scReadPos(void* h, const int* pAxes, double* pOut, int nCount, char*, int) {
    Scripted* p = static_cast<Scripted*>(h);
    std::lock_guard<std::mutex> lk(p->mutex);
    ++p->nReads;
    advance(p);
    for (int i = 0; i < nCount; ++i) {
        if (p->nFillCount >= 0 && i >= p->nFillCount) continue;   // 20261014 ZJH 评审 A-I6 漏填（照返回成功）
        pOut[i] = p->bNanPos ? std::numeric_limits<double>::quiet_NaN() : p->vecPos[static_cast<size_t>(pAxes[i])];
    }
    return 0;
}
int scStatus(void* h, const int* pAxes, int nCount, unsigned int* pFlags, int* pFault, char* pErr, int nErrBytes) {
    Scripted* p = static_cast<Scripted*>(h);
    std::lock_guard<std::mutex> lk(p->mutex);
    ++p->nStatus;
    if (p->nStatusSleepMs > 0) std::this_thread::sleep_for(std::chrono::milliseconds(p->nStatusSleepMs));   // 20261014 ZJH 评审 A-I3 拿着锁卡住
    if (p->bStatusFails || (p->nStatusFailAfter >= 0 && p->nStatus > p->nStatusFailAfter)) { quartzMotionCopyStr(pErr, nErrBytes, "scripted status failure"); return 1; }
    advance(p);
    unsigned int n = 0;
    if (p->bReady && !p->bFault) n |= QUARTZ_MOTION_ST_READY;
    bool bAll = true;
    for (int i = 0; i < nCount; ++i) bAll = bAll && p->vecInPos[static_cast<size_t>(pAxes[i])];
    if (bAll) n |= QUARTZ_MOTION_ST_INPOS;
    if (p->bFault) n |= QUARTZ_MOTION_ST_FAULT;
    if (p->bMoving) n |= QUARTZ_MOTION_ST_MOVING;
    *pFlags = n;
    *pFault = p->bFault ? 77 : 0;
    return 0;
}
int scHalt(void* h, const int*, int, char* pErr, int nErrBytes) {
    Scripted* p = static_cast<Scripted*>(h);
    std::lock_guard<std::mutex> lk(p->mutex);
    ++p->nHalts;
    if (p->bHaltFails) { quartzMotionCopyStr(pErr, nErrBytes, "scripted halt failure"); return 1; }
    p->bMoving = false;   // 20261014 ZJH 停下（到位保持 0）
    return 0;
}
int scResetFault(void* h, const int*, int, char*, int) { static_cast<Scripted*>(h)->bFault = false; return 0; }

const QuartzMotionVTable s_vt = {sizeof(QuartzMotionVTable), &scBrand, &scEnumerate, &scCreate, &scDestroy, &scOpen, &scClose, &scIsConnected,
                                 &scAxisCount, &scAxisName, &scMoveAbs, &scReadPos, &scStatus, &scHalt, &scResetFault};

// 20261014 ZJH 实轴（1–4 根）
qal::AxisVec axes(std::initializer_list<double> lst) {
    qal::AxisVec v;
    v.nCount = static_cast<int>(lst.size());
    int i = 0;
    for (double d : lst) v.arrV[static_cast<std::size_t>(i++)] = d;
    return v;
}

// 20261014 ZJH 一套：假控制器 + 打开的设备（声明顺序 = 设备先析构，假控制器后析构）
struct Rig {
    Scripted sc;
    MotionDevice dev;
    explicit Rig(const QuartzMotionVTable* pVt = &s_vt) : sc(), dev((g_pScript = &sc, pVt), QStringLiteral("M1")) {
        QString strErr;
        REQUIRE_MESSAGE(dev.open(QStringLiteral("dev"), &strErr), strErr.toStdString());
    }
    template <class F> auto with(F fn) { std::lock_guard<std::mutex> lk(sc.mutex); return fn(sc); }   // 20261014 ZJH 锁里读改
};

}   // namespace

TEST_CASE("Q11b-T3 plugin motion: a move goes to the mapped device axes, waits for in-position and reads back the targets through the map") {
    Rig r;
    AsmPluginMotion drive(&r.dev, {4, 0, 2}, 1);                           // 20261014 ZJH 实轴 1 / 2 / 3 → 设备轴 4 / 0 / 2
    CHECK(drive.axisCount() == 3);
    bool bTimeout = true;
    QString strErr;
    REQUIRE_MESSAGE(drive.moveAxes(axes({1.5, -2.0, 0.25}), 2000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    CHECK_FALSE(bTimeout);
    r.with([](Scripted& s) {
        CHECK(s.nMoves == 1);
        CHECK(s.vecLastAxes == std::vector<int>{4, 0, 2});
        CHECK(s.vecLastTargets == std::vector<double>{1.5, -2.0, 0.25});
        CHECK(s.nHalts == 0);
        return 0;
    });
    qal::AxisVec cur;
    REQUIRE_MESSAGE(drive.readAxes(&cur, &strErr), strErr.toStdString());
    CHECK(cur.nCount == 3);
    CHECK(cur.arrV[0] == 1.5);
    CHECK(cur.arrV[1] == -2.0);
    CHECK(cur.arrV[2] == 0.25);
    const AsmDriveInfo info = drive.driveInfo();
    CHECK(info.strKind.contains(QStringLiteral("Scripted")));
    CHECK(info.bStopHalts);
}

TEST_CASE("Q11b-T3 plugin motion: a fault, not ready or an unreadable status before the move refuses without sending; a refused move is said and a halt is sent once anyway, not counted against stopping") {
    Rig r;
    AsmPluginMotion drive(&r.dev, {0, 1, 2}, 1);
    bool bTimeout = false;
    QString strErr;
    r.with([](Scripted& s) { s.bFault = true; return 0; });
    CHECK_FALSE(drive.moveAxes(axes({1, 2, 3}), 500, nullptr, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("77")));
    CHECK(strErr.contains(QStringLiteral("没下发")));
    r.with([](Scripted& s) { s.bFault = false; s.bReady = false; return 0; });
    CHECK_FALSE(drive.moveAxes(axes({1, 2, 3}), 500, nullptr, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("没就绪")));
    r.with([](Scripted& s) { s.bReady = true; s.bStatusFails = true; return 0; });
    CHECK_FALSE(drive.moveAxes(axes({1, 2, 3}), 500, nullptr, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("scripted status failure")));
    r.with([](Scripted& s) { CHECK(s.nMoves == 0); s.bStatusFails = false; s.bMoveRefused = true; return 0; });
    CHECK_FALSE(drive.moveAxes(axes({1, 2, 3}), 500, nullptr, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("scripted refusal")));
    CHECK(strErr.contains(QStringLiteral("M1")));
    CHECK(strErr.contains(QStringLiteral("已补发中止")));                 // 20261014 ZJH 评审 A-I1：拿不准有没有送到，补发一次中止
    r.with([](Scripted& s) { CHECK(s.nMoves == 1); CHECK(s.nHalts == 1); s.bHaltFails = true; return 0; });
    CHECK_FALSE(drive.moveAxes(axes({1, 2, 3}), 500, nullptr, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("补发中止也失败")));
    CHECK(strErr.contains(QStringLiteral("scripted halt failure")));
    CHECK(drive.driveInfo().bStopHalts);                                   // 20261014 ZJH 补发中止的结果不计入「停不住」
    CHECK_FALSE(bTimeout);
}

TEST_CASE("Q11b-T3 plugin motion: a fault while moving halts and names the fault code; an unreadable status while waiting halts and says so") {
    Rig r;
    AsmPluginMotion drive(&r.dev, {0, 1, 2}, 1);
    r.with([](Scripted& s) { s.nArriveMs = 500; s.nFaultAfterMs = 30; return 0; });
    bool bTimeout = false;
    QString strErr;
    CHECK_FALSE(drive.moveAxes(axes({1, 2, 3}), 2000, nullptr, &bTimeout, &strErr));
    CHECK_FALSE(bTimeout);
    CHECK(strErr.contains(QStringLiteral("77")));
    CHECK(strErr.contains(QStringLiteral("已中止")));
    r.with([](Scripted& s) { CHECK(s.nHalts == 1); s.bFault = false; s.nFaultAfterMs = -1; s.nStatusFailAfter = s.nStatus + 2; return 0; });
    CHECK_FALSE(drive.moveAxes(axes({1, 2, 3}), 2000, nullptr, &bTimeout, &strErr));   // 20261014 ZJH 下发前那次读成、之后读不到
    CHECK(strErr.contains(QStringLiteral("scripted status failure")));
    CHECK(strErr.contains(QStringLiteral("已中止")));
    r.with([](Scripted& s) { CHECK(s.nHalts == 2); return 0; });
}

TEST_CASE("Q11b-T3 plugin motion: stop while moving halts; a failed halt is said and the drive reports it cannot halt until a move arrives") {
    Rig r;
    AsmPluginMotion drive(&r.dev, {0, 1, 2}, 1);
    r.with([](Scripted& s) { s.nArriveMs = 2000; return 0; });
    std::atomic_bool bStop{false};
    std::thread th([&bStop] { QThread::msleep(60); bStop.store(true); });
    bool bTimeout = false;
    QString strErr;
    CHECK_FALSE(drive.moveAxes(axes({1, 2, 3}), 5000, &bStop, &bTimeout, &strErr));
    th.join();
    CHECK_FALSE(bTimeout);
    CHECK(strErr.contains(QStringLiteral("已中止运动设备")));
    CHECK(drive.driveInfo().bStopHalts);
    r.with([](Scripted& s) { CHECK(s.nHalts == 1); s.bHaltFails = true; return 0; });
    bStop = false;
    std::thread th2([&bStop] { QThread::msleep(60); bStop.store(true); });
    CHECK_FALSE(drive.moveAxes(axes({4, 5, 6}), 5000, &bStop, &bTimeout, &strErr));
    th2.join();
    CHECK(strErr.contains(QStringLiteral("中止失败")));
    CHECK(strErr.contains(QStringLiteral("可能还在走")));
    CHECK_FALSE(drive.driveInfo().bStopHalts);                             // 20261014 ZJH 停不住：如实报
    r.with([](Scripted& s) { s.bHaltFails = false; s.nArriveMs = 10; return 0; });
    bStop = false;
    REQUIRE_MESSAGE(drive.moveAxes(axes({7, 8, 9}), 2000, &bStop, &bTimeout, &strErr), strErr.toStdString());
    CHECK(drive.driveInfo().bStopHalts);                                   // 20261014 ZJH 走到位一笔：恢复
}

TEST_CASE("Q11b-T3 plugin motion: never arriving times out, halts and says the timeout; already stopped calls nothing; a wrong axis count or a non-finite target calls nothing") {
    Rig r;
    AsmPluginMotion drive(&r.dev, {0, 1, 2}, 1);
    r.with([](Scripted& s) { s.nArriveMs = -1; return 0; });
    bool bTimeout = false;
    QString strErr;
    QElapsedTimer t;
    t.start();
    CHECK_FALSE(drive.moveAxes(axes({1, 2, 3}), 120, nullptr, &bTimeout, &strErr));
    CHECK(bTimeout);
    CHECK(t.elapsed() >= 110);
    CHECK(strErr.contains(QStringLiteral("超时")));
    CHECK(strErr.contains(QStringLiteral("已中止")));
    const int nStatus0 = r.with([](Scripted& s) { CHECK(s.nHalts == 1); return s.nStatus; });
    std::atomic_bool bStop{true};
    CHECK_FALSE(drive.moveAxes(axes({1, 2, 3}), 500, &bStop, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("中止")));
    CHECK_FALSE(drive.moveAxes(axes({1, 2}), 500, nullptr, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("轴数不对")));
    CHECK_FALSE(drive.moveAxes(axes({1, std::nan(""), 3}), 500, nullptr, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("第 2 根")));
    r.with([nStatus0](Scripted& s) { CHECK(s.nStatus == nStatus0); CHECK(s.nMoves == 1); return 0; });   // 20261014 ZJH 这三次都没调插件
}

TEST_CASE("Q11b-T3 plugin motion: with a 1000 ms poll period a stop is seen within a slice") {
    Rig r;
    AsmPluginMotion drive(&r.dev, {0, 1, 2}, 1000);
    r.with([](Scripted& s) { s.nArriveMs = -1; return 0; });
    std::atomic_bool bStop{false};
    std::thread th([&bStop] { QThread::msleep(100); bStop.store(true); });
    bool bTimeout = false;
    QString strErr;
    QElapsedTimer t;
    t.start();
    CHECK_FALSE(drive.moveAxes(axes({1, 2, 3}), 10000, &bStop, &bTimeout, &strErr));
    const qint64 nMs = t.elapsed();
    th.join();
    CHECK(nMs < 300);                                                      // 20261014 ZJH 整段睡要 ≥ 1000 ms；评审 B 变异 #4：一片 ≤ 50 ms，100 ms 置停止旗后很快就醒
    CHECK(strErr.contains(QStringLiteral("中止")));
}

TEST_CASE("Q11b-T3 plugin motion: a non-finite position read back is refused naming the device axis and the stage axis; no device or no halt in the plugin is reported honestly") {
    Rig r;
    AsmPluginMotion drive(&r.dev, {3, 5}, 1);
    r.with([](Scripted& s) { s.bNanPos = true; return 0; });
    qal::AxisVec cur;
    QString strErr;
    CHECK_FALSE(drive.readAxes(&cur, &strErr));
    CHECK(strErr.contains(QStringLiteral("轴 3")));
    CHECK(strErr.contains(QStringLiteral("第 1 根")));
    AsmPluginMotion bare(nullptr, {0, 1, 2}, 1);
    bool bTimeout = false;
    CHECK_FALSE(bare.moveAxes(axes({1, 2, 3}), 500, nullptr, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("没有接运动设备")));
    CHECK_FALSE(bare.readAxes(&cur, &strErr));
    CHECK_FALSE(bare.driveInfo().bStopHalts);
    QuartzMotionVTable vtNoHalt = s_vt;                                    // 20261014 ZJH 插件没有中止
    vtNoHalt.halt = nullptr;
    Rig r2(&vtNoHalt);
    AsmPluginMotion noHalt(&r2.dev, {0, 1, 2}, 1);
    CHECK_FALSE(noHalt.driveInfo().bStopHalts);
}

// 20261014 ZJH Q11b 评审 B-I1：中止失败在超时、途中故障、途中读不出三条路上都如实说；自述跟着走，下一次中止成功（没走到位）也恢复
TEST_CASE("Q11b review B-I1 plugin motion: a failed halt is said on the timeout, fault and unreadable-status paths; the drive reports it cannot halt and recovers after the next successful halt") {
    Rig r;
    AsmPluginMotion drive(&r.dev, {0, 1, 2}, 1);
    bool bTimeout = false;
    QString strErr;
    r.with([](Scripted& s) { s.nArriveMs = -1; s.bHaltFails = true; return 0; });
    CHECK_FALSE(drive.moveAxes(axes({1, 2, 3}), 60, nullptr, &bTimeout, &strErr));   // 20261014 ZJH 超时，中止失败
    CHECK(bTimeout);
    CHECK(strErr.contains(QStringLiteral("超时")));
    CHECK(strErr.contains(QStringLiteral("中止也失败")));
    CHECK(strErr.contains(QStringLiteral("scripted halt failure")));
    CHECK(strErr.contains(QStringLiteral("可能还在走")));
    CHECK_FALSE(drive.driveInfo().bStopHalts);
    r.with([](Scripted& s) { s.bHaltFails = false; return 0; });
    CHECK_FALSE(drive.moveAxes(axes({1, 2, 3}), 60, nullptr, &bTimeout, &strErr));   // 20261014 ZJH 再超时，中止成了
    CHECK(strErr.contains(QStringLiteral("已中止")));
    CHECK_FALSE(strErr.contains(QStringLiteral("中止也失败")));
    CHECK(drive.driveInfo().bStopHalts);                                   // 20261014 ZJH 中止成功：恢复（没走到位也恢复）
    r.with([](Scripted& s) { s.nArriveMs = 500; s.nFaultAfterMs = 20; s.bHaltFails = true; return 0; });
    CHECK_FALSE(drive.moveAxes(axes({1, 2, 3}), 2000, nullptr, &bTimeout, &strErr));   // 20261014 ZJH 途中故障，中止失败
    CHECK_FALSE(bTimeout);
    CHECK(strErr.contains(QStringLiteral("77")));
    CHECK(strErr.contains(QStringLiteral("中止也失败")));
    CHECK_FALSE(drive.driveInfo().bStopHalts);
    r.with([](Scripted& s) { s.bFault = false; s.nFaultAfterMs = -1; s.nStatusFailAfter = s.nStatus + 2; return 0; });
    CHECK_FALSE(drive.moveAxes(axes({1, 2, 3}), 2000, nullptr, &bTimeout, &strErr));   // 20261014 ZJH 途中读不出，中止失败
    CHECK(strErr.contains(QStringLiteral("scripted status failure")));
    CHECK(strErr.contains(QStringLiteral("中止也失败")));
}

// 20261014 ZJH Q11b 评审 A-M9：走的途中掉了就绪（没报故障）——当场中止并说清，不等满到位超时
TEST_CASE("Q11b review A-M9 plugin motion: READY dropping while moving without a fault bit halts at once and says so instead of waiting out the timeout") {
    Rig r;
    AsmPluginMotion drive(&r.dev, {0, 1, 2}, 1);
    r.with([](Scripted& s) { s.nArriveMs = 2000; s.nReadyDropAfterMs = 20; return 0; });
    bool bTimeout = false;
    QString strErr;
    QElapsedTimer t;
    t.start();
    CHECK_FALSE(drive.moveAxes(axes({1, 2, 3}), 5000, nullptr, &bTimeout, &strErr));
    CHECK(t.elapsed() < 1000);
    CHECK_FALSE(bTimeout);
    CHECK(strErr.contains(QStringLiteral("掉了就绪")));
    CHECK(strErr.contains(QStringLiteral("已中止")));
    r.with([](Scripted& s) { CHECK(s.nHalts == 1); return 0; });
}

// 20261014 ZJH Q11b 评审 A-S2：设备被设备窗口「停止」锁住——下发前就拒（不碰插件）；走的途中被锁当场收手、中止；设备包装自己也拒下发
TEST_CASE("Q11b review A-S2 plugin motion: a device held by the device window refuses before touching the plugin; a hold set while moving ends the wait at once; the device itself refuses moveAbs while held") {
    Rig r;
    AsmPluginMotion drive(&r.dev, {0, 1, 2}, 1);
    r.dev.setHeld(true);
    bool bTimeout = false;
    QString strErr;
    CHECK_FALSE(drive.moveAxes(axes({1, 2, 3}), 500, nullptr, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("解除停止")));
    CHECK(strErr.contains(QStringLiteral("M1")));
    r.with([](Scripted& s) { CHECK(s.nStatus == 0); CHECK(s.nMoves == 0); return 0; });   // 20261014 ZJH 没碰插件
    CHECK_FALSE(r.dev.moveAbs({0}, {1.0}, &strErr));                       // 20261014 ZJH 设备包装自己也拒
    CHECK(strErr.contains(QStringLiteral("解除停止")));
    r.with([](Scripted& s) { CHECK(s.nMoves == 0); return 0; });
    QVector<double> vecPos;
    CHECK(r.dev.readPos({0}, &vecPos, &strErr));                           // 20261014 ZJH 读照常
    r.dev.setHeld(false);
    r.with([](Scripted& s) { s.nArriveMs = 3000; return 0; });
    std::thread th([&r] { QThread::msleep(60); r.dev.setHeld(true); });     // 20261014 ZJH 走的途中被锁
    QElapsedTimer t;
    t.start();
    CHECK_FALSE(drive.moveAxes(axes({1, 2, 3}), 10000, nullptr, &bTimeout, &strErr));
    th.join();
    CHECK(t.elapsed() < 1500);
    CHECK(strErr.contains(QStringLiteral("锁住了")));
    CHECK(strErr.contains(QStringLiteral("已中止")));
    r.with([](Scripted& s) { CHECK(s.nMoves == 1); CHECK(s.nHalts == 1); return 0; });
}

// 20261014 ZJH Q11b 评审 A-M6：轴映射项数为 0 或超过 4（AxisVec 放不下）——下发、读轴都拒，不调插件
TEST_CASE("Q11b review A-M6 plugin motion: an axis map that is empty or longer than four refuses moving and reading without calling the plugin") {
    Rig r;
    AsmPluginMotion five(&r.dev, {0, 1, 2, 3, 4}, 1);
    CHECK_FALSE(five.mapOk());
    bool bTimeout = false;
    QString strErr;
    CHECK_FALSE(five.moveAxes(axes({1, 2, 3, 4}), 500, nullptr, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("5 项")));
    qal::AxisVec cur;
    CHECK_FALSE(five.readAxes(&cur, &strErr));
    CHECK(strErr.contains(QStringLiteral("5 项")));
    AsmPluginMotion none(&r.dev, {}, 1);
    CHECK_FALSE(none.mapOk());
    CHECK_FALSE(none.readAxes(&cur, &strErr));
    CHECK(strErr.contains(QStringLiteral("0 项")));
    r.with([](Scripted& s) { CHECK(s.nStatus == 0); CHECK(s.nMoves == 0); CHECK(s.nReads == 0); return 0; });
    AsmPluginMotion four(&r.dev, {0, 1, 2, 3}, 1);
    CHECK(four.mapOk());
}

// 20261014 ZJH Q11b 评审 A-I6 / A-M5：插件漏填的位置交回 NaN、驱动拒（点名设备轴与实轴）；轴名写满缓冲不补 '\0' 时按缓冲上界取
TEST_CASE("Q11b review A-I6 / A-M5 motion device: a position the plugin did not fill comes back as NaN and the drive refuses it; a name filling the whole buffer without a terminator is read up to the buffer size") {
    Rig r;
    AsmPluginMotion drive(&r.dev, {0, 1, 2}, 1);
    r.with([](Scripted& s) { s.nFillCount = 1; return 0; });                // 20261014 ZJH 只写第 1 个
    QVector<double> vec;
    QString strErr;
    REQUIRE(r.dev.readPos({0, 1, 2}, &vec, &strErr));
    REQUIRE(vec.size() == 3);
    CHECK(vec.at(0) == 0.0);
    CHECK(std::isnan(vec.at(1)));
    CHECK(std::isnan(vec.at(2)));
    qal::AxisVec cur;
    CHECK_FALSE(drive.readAxes(&cur, &strErr));
    CHECK(strErr.contains(QStringLiteral("轴 1")));
    CHECK(strErr.contains(QStringLiteral("第 2 根")));
    r.with([](Scripted& s) { s.nFillCount = -1; s.bLongName = true; return 0; });
    const QString strName = r.dev.axisName(0);
    CHECK(strName == QString(128, QLatin1Char('N')));                      // 20261014 ZJH 正好缓冲那么长，不多读
}

// 20261014 ZJH Q11b 评审 A-I3：关设备等在途调用；卡住超过上限就中毒——不再调插件、不调插件的 close 与 destroy（插件锁还被占着，调了就挂死）
TEST_CASE("Q11b review A-I3 motion device: close waits for in-flight plugin calls; a call stuck past the wait poisons the device: no more plugin calls, no plugin close or destroy") {
    const int nDestroy0 = g_nScDestroys.load();
    {
        Rig r;                                                             // 20261014 ZJH 正常关：插件 close 一次、析构时 destroy 一次
        r.dev.close();
        CHECK_FALSE(r.dev.isPoisoned());
        r.with([](Scripted& s) { CHECK(s.nCloses == 1); return 0; });
        QString strErr;
        CHECK_FALSE(r.dev.readPos({0}, nullptr, &strErr));
        CHECK(strErr.contains(QStringLiteral("没打开")));
    }
    CHECK(g_nScDestroys.load() == nDestroy0 + 1);
    {
        Rig r;
        r.with([](Scripted& s) { s.nStatusSleepMs = 1500; return 0; });   // 20261014 ZJH 别的线程拿着插件锁卡 1.5 s
        std::thread th([&r] {
            unsigned int nFlags = 0;
            int nFault = 0;
            QString strIgnored;
            r.dev.status({0}, &nFlags, &nFault, &strIgnored);
        });
        QThread::msleep(100);                                              // 20261014 ZJH 让它进到插件里
        r.dev.setCloseWaitMs(200);
        QElapsedTimer t;
        t.start();
        r.dev.close();
        CHECK(t.elapsed() < 1000);                                         // 20261014 ZJH 没陪它等 1.5 s
        CHECK(r.dev.isPoisoned());
        QString strErr;
        QElapsedTimer t2;
        t2.start();
        CHECK_FALSE(r.dev.readPos({0}, nullptr, &strErr));                 // 20261014 ZJH 不再调插件（调了会卡在插件锁上）
        CHECK(t2.elapsed() < 200);
        CHECK(strErr.contains(QStringLiteral("已停用")));
        CHECK_FALSE(r.dev.open(QStringLiteral("dev"), &strErr));
        CHECK(strErr.contains(QStringLiteral("已停用")));
        th.join();                                                         // 20261014 ZJH 卡着的那条返回（对象此刻还活着）
        r.with([](Scripted& s) { CHECK(s.nCloses == 0); return 0; });       // 20261014 ZJH 插件 close 没调
    }
    CHECK(g_nScDestroys.load() == nDestroy0 + 1);                          // 20261014 ZJH 中毒的那台：destroy 也没调
}

// 20261014 ZJH Q11b 评审 B 变异 #3：轮询周期 1000 ms、到位超时 100 ms——等待不越过截止，按时报超时（不睡满一个周期）
TEST_CASE("Q11b review B plugin motion: with a 1000 ms poll period a 100 ms timeout still fires on time") {
    Rig r;
    AsmPluginMotion drive(&r.dev, {0, 1, 2}, 1000);
    r.with([](Scripted& s) { s.nArriveMs = -1; return 0; });
    bool bTimeout = false;
    QString strErr;
    QElapsedTimer t;
    t.start();
    CHECK_FALSE(drive.moveAxes(axes({1, 2, 3}), 100, nullptr, &bTimeout, &strErr));
    const qint64 nMs = t.elapsed();
    CHECK(bTimeout);
    CHECK(nMs >= 90);
    CHECK(nMs < 500);                                                      // 20261014 ZJH 睡满一个周期要 ≥ 1000 ms
}
