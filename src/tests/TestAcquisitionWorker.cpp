#include "CameraPluginHost.h"
#include "CameraSpec.h"
#include "FrameBuilder.h"       // 20260905 ZJH 终审修复波（I3）新用例：buildFrame() 往返
#include "FrameQueue.h"         // 20260905 ZJH 同上：makeFrameQueue() 模拟一帧扇出到两条工位队列
#include "PluginCamera.h"
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QThread>
#include <atomic>
#include <vector>               // 20261013 ZJH Q10a-T5b 占住的多媒体定时器编号
#include <algorithm>            // 20261014 ZJH Q10a 评审 std::max
#include <QMutex>               // 20261014 ZJH Q10a 评审 护时延表
#include "AcquisitionWorker.h"  // 20261014 ZJH Q10a 评审 A-I6 ③ 用例钩子
#include "Clock.h"              // 20261013 ZJH Q10a-T5b nowUs：量回调到达 → 交给处理器
#ifdef _WIN32
#include <windows.h>            // 20261013 ZJH Q10a-T5b LoadLibraryW / GetProcAddress（winmm 的 timeSetEvent）
#endif

using namespace quartz::vision;
using namespace quartz::abi;   // 20260905 ZJH 终审修复波（I3）新用例：FramePtr/TriggerSource，与 TestSolutionAssembler.cpp 同款写法

// 20260904 ZJH 与 TestPluginCamera 同款取表方式；两个用例文件各自持一个宿主没问题，
// 宿主内部对同一个文件有去重，重复 loadAll 只会命中缓存
static const QuartzCameraVTable* fakeVtableAcq() {
    static CameraPluginHost s_host;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras")); s_bLoaded = true; }
    return s_host.vtableOf(QStringLiteral("Fake"));
}

TEST_CASE("采集线程把帧交给处理器，块在处理器返回后仍属于池") {
    CameraSpec spec;
    spec.strName = QStringLiteral("Cam1");
    spec.strBrand = QStringLiteral("Fake");
    spec.nPoolBlocks = 6;
    PluginCamera cam(fakeVtableAcq(), spec);
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));

    std::atomic<int> nSeen{0};
    std::atomic<bool> bOwned{true};
    REQUIRE(cam.startGrab([&cam, &nSeen, &bOwned](const RawFrame& raw) {
        if (!raw.pBlock || !cam.pool()->owns(raw.pBlock->pData)) bOwned.store(false);
        cam.pool()->release(raw.pBlock);        // 用例扮演装配层：拿完即还
        nSeen.fetch_add(1);
    }, &strErr));

    QElapsedTimer timer; timer.start();
    while (timer.elapsed() < 3000 && nSeen.load() < 5) QThread::msleep(10);
    cam.stopGrab();
    CHECK(nSeen.load() >= 5);
    CHECK(bOwned.load());
    cam.close();
}

TEST_CASE("停止取流后处理器不再被调用") {
    CameraSpec spec;
    spec.strName = QStringLiteral("Cam2");
    spec.strBrand = QStringLiteral("Fake");
    spec.nPoolBlocks = 6;
    PluginCamera cam(fakeVtableAcq(), spec);
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));
    std::atomic<int> nSeen{0};
    REQUIRE(cam.startGrab([&cam, &nSeen](const RawFrame& raw) { cam.pool()->release(raw.pBlock); nSeen.fetch_add(1); }, &strErr));
    QElapsedTimer timer; timer.start();
    while (timer.elapsed() < 2000 && nSeen.load() < 2) QThread::msleep(10);
    REQUIRE(nSeen.load() >= 2);
    cam.stopGrab();
    const int nAfterStop = nSeen.load();
    QThread::msleep(300);
    // 20260904 ZJH 停了还在调处理器，就意味着装配层 stopAll 之后工位队列还会进帧，那是关不掉的产线
    CHECK(nSeen.load() == nAfterStop);
    cam.close();
}

TEST_CASE("关闭时 SPSC 里的残留块全部归还，池回到满员") {
    CameraSpec spec;
    spec.strName = QStringLiteral("Cam3");
    spec.strBrand = QStringLiteral("Fake");
    spec.nPoolBlocks = 8;
    PluginCamera cam(fakeVtableAcq(), spec);
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));
    REQUIRE(cam.startGrab(nullptr, &strErr));    // 没有处理器：帧只会堆在 SPSC 里
    QThread::msleep(300);
    cam.stopGrab();
    cam.close();
    // 20260904 ZJH close 必须把残留块还干净，否则第二次 open 会因为池里没有空闲块而一帧都出不来
    const quartz::foundation::BlockPoolStats st = cam.pool() ? cam.pool()->stats() : quartz::foundation::BlockPoolStats{};
    CHECK(st.nUsed == 0);
}

// 20260904 ZJH Task 5 评审 C1 回归用例：处理器吞吐远低于相机帧率（假相机 50 fps=20ms/帧，处理器 500ms/帧）时，
// stopGrab() 必须能干净停下——不加 stopRequested() 守卫的排空循环会一直不返回 exec()，
// WorkerHost::stop() 排队的 onStopping/quit 派发不到，3 秒后被 TerminateThread 强杀。
// 参数推算（控制端裁定）：池 8 块，600ms 预跑让队列堆满（8 块很快占满，之后开始 nPoolStarved），
// 之后 stopGrab() 还要排剩下的约 7 帧 × 500ms ≈ 3.5s > 3000ms 超时——修前必被强杀，耗时 >= 3000ms；
// 修后：当次 handler 调用返回（<=500ms）后循环见 stopRequested() 立即退出，WorkerHost::stop() 走 Clean，
// 剩余帧交给 stopGrab() 第③步排空（不经过慢 handler，纯指针操作，很快）
TEST_CASE("过载时 stopGrab 仍能干净停下") {
    CameraSpec spec;
    spec.strName = QStringLiteral("Cam4");
    spec.strBrand = QStringLiteral("Fake");
    spec.nPoolBlocks = 8;
    PluginCamera cam(fakeVtableAcq(), spec);
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));
    REQUIRE(cam.startGrab([&cam](const RawFrame& raw) {
        QThread::msleep(500);              // 20260904 ZJH 处理器故意远慢于相机产帧节奏，逼队列持续堆积
        cam.pool()->release(raw.pBlock);
    }, &strErr));
    QThread::msleep(600);                  // 20260904 ZJH 让队列先堆起来：8 块池很快占满，之后相机侧持续 nPoolStarved
    QElapsedTimer timer; timer.start();
    cam.stopGrab();
    const qint64 nElapsedMs = timer.elapsed();
    CHECK(nElapsedMs < 2000);              // 20260904 ZJH 修前会撞 3000ms 超时被 Terminated；修后当次 handler 返回就退出，远小于 2000ms
    cam.close();
    const quartz::foundation::BlockPoolStats st = cam.pool()->stats();
    CHECK(st.nUsed == 0);                  // 20260904 ZJH 强杀也好、干净退出也好，stopGrab 第③步/close 兜底都要把残留块还干净
}

// 20260904 ZJH 覆盖加固①（一次性闩锁在 stopGrab 复位）：第一次会话的厂商回调线程装过 CrashGuard/看门狗之后，
// stopGrab 必须把闩锁复位，第二次 startGrab 时假插件新起的产帧线程才能重新装上——这条用例从行为上验证
// 「复位生效」：如果闩锁没复位，第二会话的假插件线程调 onFrame 时 compare_exchange_strong 会因为闩锁已经是
// true 而直接走 beat 分支（不装 CrashGuard），本身不会让这条用例失败，但至少要先确认「第二会话照常出帧」——
// 采集线程/SPSC/池对象都是同一批，重开一次不出帧本身就是更严重的回归
TEST_CASE("停止取流后再次取流，第二会话照常出帧") {
    CameraSpec spec;
    spec.strName = QStringLiteral("Cam5");
    spec.strBrand = QStringLiteral("Fake");
    spec.nPoolBlocks = 6;
    PluginCamera cam(fakeVtableAcq(), spec);
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));

    std::atomic<int> nSeen1{0};
    REQUIRE(cam.startGrab([&cam, &nSeen1](const RawFrame& raw) {
        cam.pool()->release(raw.pBlock);
        nSeen1.fetch_add(1);
    }, &strErr));
    QElapsedTimer timer1; timer1.start();
    while (timer1.elapsed() < 3000 && nSeen1.load() < 2) QThread::msleep(10);
    CHECK(nSeen1.load() >= 2);
    cam.stopGrab();

    std::atomic<int> nSeen2{0};
    REQUIRE(cam.startGrab([&cam, &nSeen2](const RawFrame& raw) {
        cam.pool()->release(raw.pBlock);
        nSeen2.fetch_add(1);
    }, &strErr));
    QElapsedTimer timer2; timer2.start();
    while (timer2.elapsed() < 3000 && nSeen2.load() < 2) QThread::msleep(10);
    CHECK(nSeen2.load() >= 2);
    cam.stopGrab();

    cam.close();
    const quartz::foundation::BlockPoolStats st = cam.pool()->stats();
    CHECK(st.nUsed == 0);
}

// 20260905 ZJH 终审修复波（I3）：插件相机路径的 buildFrame 往返此前零覆盖——本文件与 TestPluginCamera.cpp
// 现有用例都只验证 RawFrame 本身（SPSC 里的裸块指针），从没有人真正调过 buildFrame() 把插件相机的 RawFrame
// 转成 abi::Frame/HImage 再验证零拷贝、扇出共享同一指针、池块正确归还——这条把 SolutionAssembler::startAll()
// 里真实生产路径的那一串（buildFrame → 推多条工位队列）在插件相机上单独跑一遍
TEST_CASE("插件相机的 RawFrame 经 buildFrame 变成 Frame：零拷贝、扇出共享同一指针、池块正确归还") {
    CameraSpec spec;
    spec.strName = QStringLiteral("Cam1");
    spec.strBrand = QStringLiteral("Fake");
    spec.nPoolBlocks = 6;
    PluginCamera cam(fakeVtableAcq(), spec);
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));

    auto pQueueA = makeFrameQueue();
    auto pQueueB = makeFrameQueue();
    std::atomic<bool> bDone{false};
    std::atomic<bool> bBuildFailed{false};

    // 20260905 ZJH 只收第一帧：exchange 第一次返回旧值 false 走 if 之后的正常处理并把 bDone 置真，
    // 此后每次 exchange 都返回真，直接归还块——不让队列/池状态在断言期间继续被后续帧改变。
    // 断言不放在 handler 里（这条线程是 AcquisitionWorker 工作线程，不是主测试线程）：本文件其它用例
    // 一律靠原子标志把结果带回主线程再断言，这条沿用同一约定
    REQUIRE(cam.startGrab([&](const RawFrame& raw) {
        if (bDone.exchange(true)) {
            if (raw.pBlock) cam.pool()->release(raw.pBlock);
            return;
        }
        QString strBuildErr;
        FramePtr p = buildFrame(raw, cam.pool(), QStringLiteral("Cam1"), TriggerSource::Continuous, &strBuildErr);
        if (!p) { bBuildFailed.store(true); return; }
        pQueueA->push(p);
        pQueueB->push(p);   // 20260905 ZJH 同一个 FramePtr 推两条队列：模拟一台相机扇出给两个工位（Ruling 15 同款道理）
    }, &strErr));

    QElapsedTimer timer; timer.start();
    while (timer.elapsed() < 3000 && !bDone.load()) QThread::msleep(5);
    REQUIRE(bDone.load());
    cam.stopGrab();
    REQUIRE_FALSE(bBuildFailed.load());

    FramePtr pFromA, pFromB;
    REQUIRE(pQueueA->pop(pFromA, 1000));
    REQUIRE(pQueueB->pop(pFromB, 1000));
    REQUIRE(pFromA != nullptr);
    CHECK(pFromA.get() == pFromB.get());   // 20260905 ZJH 同一帧扇出到两条队列，两边必须是同一个对象，不是各自的拷贝

    CHECK(cam.pool()->stats().nUsed >= 1);   // 20260905 ZJH 持帧期间池至少有一块借出中（这一帧引用的那块）

    // 20260905 ZJH 零拷贝断言：hoImage 的外部像素指针必须落在这台相机自己的池范围内——照 FrameBuilder.cpp::
    // buildFrame() 的建图方式取指针（GenImage1Extern 建的是 "byte" 单通道图，GetImagePointer1 原样取回同一个
    // 外部指针，与 SimCamera.cpp 里同款用法一致）
    HalconCpp::HString strType;
    Hlong nW = 0, nH = 0;
    void* pPixelPtr = pFromA->hoImage.GetImagePointer1(&strType, &nW, &nH);
    CHECK(cam.pool()->owns(pPixelPtr));

    // 20260905 ZJH 全部释放后，池必须在 HALCON 的 clearProc 归还下回到 0：两条队列各自的引用与本地两个
    // FramePtr 都要清空，最后一个引用消失时 HImage 析构触发 clearProc → BlockPoolRegistry::release()。
    // 队列本身已经被 pop 空，clear() 是防御性的（万一以后改动上面的 pop 逻辑，别漏这一步）
    pFromA.reset();
    pFromB.reset();
    pQueueA->clear();
    pQueueB->clear();

    QElapsedTimer waitTimer; waitTimer.start();
    quartz::foundation::BlockPoolStats stPool = cam.pool()->stats();
    while (waitTimer.elapsed() < 1000 && stPool.nUsed != 0) {
        QThread::msleep(10);
        stPool = cam.pool()->stats();
    }
    CHECK(stPool.nUsed == 0);

    cam.close();
}

#ifdef _WIN32
namespace {
// 20261013 ZJH Q10a-T5b：占满本进程的多媒体定时器名额（timeSetEvent，一个进程最多 16 个，实测）。Qt 6.10 的 PreciseTimer 在 Windows 上靠它
// （qeventdispatcher_win.cpp registerTimer），名额用完就退回普通窗口定时器（最少 10 ms、按系统时钟 15.6 ms 一跳）——
// 16 台相机各开一个 1 ms 精确定时器轮询取帧时，第 16 台起就是这样。析构时还回去
class MmTimerHog {
public:
    MmTimerHog() {
        HMODULE hMod = LoadLibraryW(L"winmm.dll");   // 20261013 ZJH 不链 winmm.lib：运行时取两个函数
        if (!hMod) return;
        m_fnSet = reinterpret_cast<SetFn>(reinterpret_cast<void*>(GetProcAddress(hMod, "timeSetEvent")));
        m_fnKill = reinterpret_cast<KillFn>(reinterpret_cast<void*>(GetProcAddress(hMod, "timeKillEvent")));
        if (!m_fnSet || !m_fnKill) return;
        // 20261013 ZJH 一直开到开不出来为止（1 s 一次、分辨率 100 ms：只占名额，不把系统时钟精度拉高）
        for (int k = 0; k < 64; ++k) {
            const UINT nId = m_fnSet(1000, 100, &MmTimerHog::noop, 0, kPeriodic | kKillSync);
            if (nId == 0) {
                m_bExhausted = true;   // 20261013 ZJH 名额用完了
                break;
            }
            m_vecIds.push_back(nId);
        }
    }
    ~MmTimerHog() {
        for (UINT nId : m_vecIds) m_fnKill(nId);   // 20261013 ZJH 还名额（同步：返回后回调不会再来）
    }
    MmTimerHog(const MmTimerHog&) = delete;
    MmTimerHog& operator=(const MmTimerHog&) = delete;
    bool exhausted() const { return m_bExhausted; }

private:
    using TimeCb = void(CALLBACK*)(UINT, UINT, DWORD_PTR, DWORD_PTR, DWORD_PTR);
    using SetFn = UINT(WINAPI*)(UINT, UINT, TimeCb, DWORD_PTR, UINT);
    using KillFn = UINT(WINAPI*)(UINT);
    static void CALLBACK noop(UINT, UINT, DWORD_PTR, DWORD_PTR, DWORD_PTR) {}
    static constexpr UINT kPeriodic = 0x0001;   // 20261013 ZJH TIME_PERIODIC
    static constexpr UINT kKillSync = 0x0100;   // 20261013 ZJH TIME_KILL_SYNCHRONOUS
    SetFn m_fnSet = nullptr;
    KillFn m_fnKill = nullptr;
    std::vector<UINT> m_vecIds;   // 20261013 ZJH 占住的编号
    bool m_bExhausted = false;
};
}   // namespace
#endif

// 20261013 ZJH Q10a-T5b（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §4、裁定 Q10a-R9）：采集线程按门铃取帧——
// 插件回调推完 SPSC 就叫醒它，不靠定时器轮询。原来是 1 ms 精确定时器轮询：本进程的多媒体定时器名额用完（16 台相机就用完）后退回 10–15.6 ms 一跳，
// 帧在 SPSC 里平均多躺 5–8 ms（满载基准 16 台的「尾巴」就是它）。量「回调到达 → 交给处理器」的均值
TEST_CASE("Q10a-T5b acquisition thread hands a frame on within a couple of ms even when the process's multimedia timers are used up") {
#ifdef _WIN32
    MmTimerHog hog;
    // 20261013 ZJH 名额确实占满了（不然测不出退化）；20261014 ZJH Q10a 评审 A-I6：别的系统名额不是 16 时只提示、照跑（不当成前提把用例弄红）
    if (!hog.exhausted()) MESSAGE("multimedia timer slots were not exhausted on this system: the degraded path is not exercised");
#endif
    CameraSpec spec;
    spec.strName = QStringLiteral("Cam1");
    spec.strBrand = QStringLiteral("Fake");
    spec.nPoolBlocks = 6;
    PluginCamera cam(fakeVtableAcq(), spec);
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));
    REQUIRE(cam.setFeature(QStringLiteral("TriggerMode"), QStringLiteral("On"), &strErr));   // 20261013 ZJH 戳一下出一帧（假插件在调用线程上同步产帧）
    std::atomic<int> nSeen{0};
    std::atomic<qint64> nSumUs{0};   // 20261013 ZJH 回调到达 → 交给处理器，累计
    std::atomic<qint64> nMaxUs{0};
    REQUIRE(cam.startGrab([&](const RawFrame& raw) {
        const qint64 nUs = quartz::foundation::nowUs() - raw.nTsUs;   // 20261013 ZJH raw.nTsUs = 回调到达主机那一刻
        nSumUs.fetch_add(nUs);
        if (nUs > nMaxUs.load()) nMaxUs.store(nUs);   // 20261013 ZJH 只有采集线程写
        cam.pool()->release(raw.pBlock);
        nSeen.fetch_add(1);
    }, &strErr));
    constexpr int kFrames = 30;
    for (int k = 0; k < kFrames; ++k) {
        QThread::msleep(1 + k % 4);   // 20261013 ZJH 错开定时器的相位
        const int nBefore = nSeen.load();
        REQUIRE(cam.softTrigger());
        QElapsedTimer t;
        t.start();
        while (nSeen.load() == nBefore && t.elapsed() < 2000) QThread::msleep(1);
        REQUIRE(nSeen.load() > nBefore);
    }
    cam.stopGrab();
    cam.close();
    const double dMeanMs = static_cast<double>(nSumUs.load()) / nSeen.load() / 1000.0;
    INFO("mean ms = " << dMeanMs << ", max ms = " << nMaxUs.load() / 1000.0);
    CHECK(dMeanMs < 2.0);
}

// 20261014 ZJH Q10a 评审 A-I6 ③：连发——插件不等上一帧被取走就接着推（产帧在调用线程上同步做），门铃不能漏：每一帧都要很快交到处理器。
// 排空要是「取完才清门铃标志」，取空之后、清标志之前推进来的那一帧没人敲门，只能等 50 ms 兜底定时器（这里数「慢于 30 ms」的帧）
TEST_CASE("Q10a review acquisition doorbell under a burst: no frame waits for the fallback timer") {
    CameraSpec spec;
    spec.strName = QStringLiteral("Cam1");
    spec.strBrand = QStringLiteral("Fake");
    spec.nPoolBlocks = 64;
    PluginCamera cam(fakeVtableAcq(), spec);
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));
    REQUIRE(cam.setFeature(QStringLiteral("TriggerMode"), QStringLiteral("On"), &strErr));
    std::atomic<int> nSeen{0};
    std::atomic<int> nSlow{0};          // 20261014 ZJH 回调到达 → 交给处理器慢于 30 ms 的帧数
    std::atomic<qint64> nMaxUs{0};
    REQUIRE(cam.startGrab([&](const RawFrame& raw) {
        const qint64 nUs = quartz::foundation::nowUs() - raw.nTsUs;
        if (nUs > 30000) nSlow.fetch_add(1);
        if (nUs > nMaxUs.load()) nMaxUs.store(nUs);
        cam.pool()->release(raw.pBlock);
        nSeen.fetch_add(1);
    }, &strErr));
    constexpr int kFrames = 400;
    int nSent = 0;
    for (int k = 0; k < kFrames; ++k) {
        if (cam.softTrigger()) ++nSent;   // 20261014 ZJH 不等：一口气推
        if (k % 8 == 7) QThread::yieldCurrentThread();   // 20261014 ZJH 偶尔让一下，让采集线程在取的中途被推（打中窗口）
    }
    // 20261014 ZJH 期望按相机实际交出的帧数比（块池满时多出的触发不出帧，戳成功不等于有帧）
    const int nFrames = static_cast<int>(cam.stats().nFrames);
    QElapsedTimer t;
    t.start();
    while (nSeen.load() < nFrames && t.elapsed() < 5000) QThread::msleep(2);
    cam.stopGrab();
    cam.close();
    INFO("sent " << nSent << ", frames " << nFrames << ", seen " << nSeen.load() << ", slow " << nSlow.load() << ", max ms " << nMaxUs.load() / 1000.0);
    CHECK(nFrames >= 64);   // 20261014 ZJH 至少一池的帧（连发真的发生了）
    CHECK(nSeen.load() == nFrames);
    CHECK(nSlow.load() == 0);
}

// 20261014 ZJH Q10a 评审 A-I6 ③：门铃的核心不变式——排空开头先清标志，所以「刚取空、这次排空还没返回」时推进来的帧会再敲一次门、马上被取走。
// 末尾才清就漏：那一帧没人敲门，要等 50 ms 兜底定时器。用钩子在「刚取空」这一刻推一帧（重复 10 次，量它交到处理器的时延）
TEST_CASE("Q10a review acquisition doorbell: a frame pushed right after a drain emptied the queue is picked up at once") {
    CameraSpec spec;
    spec.strName = QStringLiteral("Cam1");
    spec.strBrand = QStringLiteral("Fake");
    spec.nPoolBlocks = 8;
    PluginCamera cam(fakeVtableAcq(), spec);
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));
    REQUIRE(cam.setFeature(QStringLiteral("TriggerMode"), QStringLiteral("On"), &strErr));
    std::atomic<bool> bPushOnce{false};   // 20261014 ZJH 下一次「刚取空」时推一帧
    std::atomic<int> nHookPushes{0};
    AcquisitionWorker::setDrainedHookForTest([&] {
        if (bPushOnce.exchange(false)) {
            cam.softTrigger();   // 20261014 ZJH 采集线程上推一帧（假插件同步产帧 → 回调 → 推 SPSC → 敲门）
            nHookPushes.fetch_add(1);
        }
    });
    std::atomic<int> nSeen{0};
    QMutex mtx;
    std::vector<qint64> vecUs;   // 20261014 ZJH 每帧：回调到达 → 交给处理器
    REQUIRE(cam.startGrab([&](const RawFrame& raw) {
        const qint64 nUs = quartz::foundation::nowUs() - raw.nTsUs;
        { QMutexLocker lk(&mtx); vecUs.push_back(nUs); }
        cam.pool()->release(raw.pBlock);
        nSeen.fetch_add(1);
    }, &strErr));
    for (int k = 0; k < 10; ++k) {
        QThread::msleep(5 + k % 3);   // 20261014 ZJH 错开兜底定时器的相位
        const int nBefore = nSeen.load();
        bPushOnce.store(true);
        REQUIRE(cam.softTrigger());   // 20261014 ZJH 第一帧：敲门 → 排空取走它 → 刚取空时钩子推第二帧
        QElapsedTimer t;
        t.start();
        while (nSeen.load() < nBefore + 2 && t.elapsed() < 2000) QThread::msleep(1);
        REQUIRE(nSeen.load() >= nBefore + 2);
    }
    cam.stopGrab();
    AcquisitionWorker::setDrainedHookForTest({});   // 20261014 ZJH 采集线程停了才清
    cam.close();
    CHECK(nHookPushes.load() == 10);
    qint64 nMax = 0;
    { QMutexLocker lk(&mtx); for (qint64 n : vecUs) nMax = std::max(nMax, n); }
    INFO("max ms = " << nMax / 1000.0);
    CHECK(nMax < 8000);   // 20261014 ZJH 漏敲门的帧要等兜底定时器（0–50 ms），10 次里至少一次远超 8 ms
}
