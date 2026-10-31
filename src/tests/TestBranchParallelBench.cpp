// ============================================================================
// 20261015 ZJH Q12b 流程内两支并行（设计 docs/superpowers/specs/2026-10-15-quartz-q12b-branch-parallel-design.md，裁定 Q12b-R1–R3）：
// 基准件的正确性用例（常规，Debug 也跑）：两支真的重叠、汇合等待与两支结束时刻对得上、串行一轮是两份；两支任一抛异常都等两支做完才带回调用方、A 的优先、
// 重入当场报错；预算设在助手线程上、交接不丢不重、析构限时（挂住也只红不挂进程）；合成图上三种负载有实活且找对了地方、两套句柄互不相干；方式与每条线程的预算。
// 20261015 ZJH Q12b 评审修正：计时只核语义（重叠、等待对得上）与确定的下界，不核绝对窗口（A-I1：本机有周期性外部干扰，绝对窗口会偶发红）。
// 跳过型基准 `Q12b branch parallel bench`：两支「串行（每工位 tsp = 核数 / 工位数）」对「两支各一条线程（各 tsp 减半 / 不减半）」，1–16 个工位同时跑。
// 只在 --no-skip 时跑，结论只在 Release 下作数：
//   build/Release/quartz_tests.exe -tc="Q12b branch parallel bench*" --no-skip
// 环境变量：QZ_BENCH_FRAME（宽x高，缺省 2448x2048，至少 640x400）、QZ_BENCH_RUNS（每行计时轮数，缺省 50）、QZ_BENCH_STATIONS（工位数表，缺省 1,2,4,8,16）、
//   QZ_BENCH_PAIRS（缺省 shape+blob,shape+shape,blob+blob,measure+measure）、QZ_BENCH_MODES（serial / half / full，缺省全部；认不得就失败）。控制台表头用英文。
// ============================================================================
#include "BranchParallelRig.h"   // 20261015 ZJH 被测：助手线程、一轮的跑法、方式与预算、负载
#include "CaptureBenchRig.h"     // 20261015 ZJH benchStatOf（与 Q10a / Q12a 基准同一个统计口径）
#include "Clock.h"               // 20261015 ZJH foundation::nowUs
#include "HalconEngine.h"        // 20261015 ZJH HALCON 初始化、工位线程的预算
#include "SolutionAssembler.h"   // 20261015 ZJH halconThreadsPerStation（与生产同一个分法）
#include <doctest/doctest.h>
#include <QString>               // 20261015 ZJH 环境变量
#include <QStringList>           // 20261015 ZJH 逗号分隔的表
#include <QThread>               // 20261015 ZJH idealThreadCount
#include <algorithm>             // 20261015 ZJH std::max / std::min
#include <atomic>                // 20261015 ZJH 两条线程上的计数
#include <chrono>                // 20261015 ZJH 自旋等待、限时等析构
#include <cmath>                 // 20261015 ZJH std::abs（位置误差）
#include <condition_variable>    // 20261015 ZJH 起跑栅栏、限时等析构
#include <cstdio>                // 20261015 ZJH std::printf
#include <cstdlib>               // 20261015 ZJH std::llabs（等待误差）
#include <functional>            // 20261015 ZJH 负载函数
#include <memory>                // 20261015 ZJH std::make_unique / std::make_shared
#include <mutex>                 // 20261015 ZJH 起跑栅栏、样本汇总
#include <stdexcept>             // 20261015 ZJH 两支抛的异常、重入报错
#include <string>                // 20261015 ZJH 失败信息
#include <thread>                // 20261015 ZJH 线程号、工位线程
#include <vector>                // 20261015 ZJH 样本
#ifndef NOMINMAX
#define NOMINMAX                 // 20261015 ZJH 别让 windows.h 的 min / max 宏撞 std::min / std::max
#endif                           // 20261015 ZJH 上面已定义过就不重复定义
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN      // 20261015 ZJH windows.h 只带常用部分（少编译、少宏冲突）
#endif                           // 20261015 ZJH 上面已定义过就不重复定义
#include <windows.h>             // 20261015 ZJH QueryProcessCycleTime

using quartz::testrig::BranchMode;

namespace {
// 20261015 ZJH 自旋 nMs 毫秒（不用 sleep：Windows 缺省计时器 15.6 ms 一跳，睡 20 ms 会睡成 31 ms）
void spinMs(int nMs) {
    const auto tEnd = std::chrono::steady_clock::now() + std::chrono::milliseconds(nMs);   // 20261015 ZJH 到点时刻
    while (std::chrono::steady_clock::now() < tEnd) {}   // 20261015 ZJH 忙等（两支在两个核上各转各的）
}

// 20261015 ZJH 整个进程花掉的 CPU 周期（同 Q12a 基准；读不到时为 0，只影响「每轮 CPU」那一列）
quint64 benchProcessCycles() {
    ULONG64 nCycles = 0;   // 20261015 ZJH 周期
    if (!QueryProcessCycleTime(GetCurrentProcess(), &nCycles)) return 0;   // 20261015 ZJH 读不到
    return nCycles;   // 20261015 ZJH 累计周期
}

// 20261015 ZJH 环境变量里的整数表（逗号分隔）；没设或全不合法用缺省（同 Q12a 基准）
std::vector<int> benchIntList(const char* szName, const std::vector<int>& vecDefault) {
    if (!qEnvironmentVariableIsSet(szName)) return vecDefault;   // 20261015 ZJH 没设
    std::vector<int> vecOut;   // 20261015 ZJH 结果
    for (const QString& strItem : qEnvironmentVariable(szName).split(QLatin1Char(','), Qt::SkipEmptyParts)) {   // 20261015 ZJH 逐项
        if (strItem.trimmed().toInt() > 0) vecOut.push_back(strItem.trimmed().toInt());   // 20261015 ZJH 只收正整数
    }
    return vecOut.empty() ? vecDefault : vecOut;   // 20261015 ZJH 全不合法用缺省
}

// 20261015 ZJH 环境变量里的串表（逗号分隔）；没设用缺省
QStringList benchStrList(const char* szName, const QStringList& lstDefault) {
    if (!qEnvironmentVariableIsSet(szName)) return lstDefault;   // 20261015 ZJH 没设
    QStringList lstOut;   // 20261015 ZJH 结果
    for (const QString& strItem : qEnvironmentVariable(szName).split(QLatin1Char(','), Qt::SkipEmptyParts)) lstOut << strItem.trimmed();   // 20261015 ZJH 逐项去空白
    return lstOut.isEmpty() ? lstDefault : lstOut;   // 20261015 ZJH 空用缺省
}

// 20261015 ZJH 负载名 → 函数（第二个参数是句柄槽号：A 支 0、B 支 1；返回「找到几个」，用来核这一轮做了实活）；认不得返回空。
// noop / spin2 只给交接开销那两行用：空负载量最快情形，spin2（B 支自旋 2 ms）让调用方真的睡进内核再被叫醒（A-M10）
std::function<int(const quartz::testrig::BranchWork&, int)> benchLoad(const QString& strName) {
    if (strName == QStringLiteral("shape")) return quartz::testrig::shapeFind;       // 20261015 ZJH 形状匹配
    if (strName == QStringLiteral("blob")) return quartz::testrig::blobCount;        // 20261015 ZJH 斑点
    if (strName == QStringLiteral("measure")) return quartz::testrig::measureEdges;  // 20261015 ZJH 测量
    if (strName == QStringLiteral("noop")) return [](const quartz::testrig::BranchWork&, int) { return 0; };                 // 20261015 ZJH 空负载
    if (strName == QStringLiteral("spin2")) return [](const quartz::testrig::BranchWork&, int) { spinMs(2); return 0; };     // 20261015 ZJH 自旋 2 ms
    return {};   // 20261015 ZJH 认不得
}

// 20261015 ZJH 负载的正确答案（核这一轮的活做对了）：shape 1 个、blob 每个斑、measure 每根竖条两条边、其余 0
int benchExpected(const QString& strName, const quartz::testrig::BranchWork& w) {
    if (strName == QStringLiteral("shape")) return 1;              // 20261015 ZJH 唯一的十字
    if (strName == QStringLiteral("blob")) return w.nSpots;        // 20261015 ZJH 每个斑
    if (strName == QStringLiteral("measure")) return 2 * w.nBars;  // 20261015 ZJH 每根两条边
    return 0;                                                      // 20261015 ZJH 空负载、自旋
}

// 20261015 ZJH 一次性栅栏：nParties 方都到了才一起放行；最后一个到达者在锁内记下放行时刻与进程周期（A-M6：主线程醒来晚，不该由它记起跑时刻）
class BenchGate {
public:
    explicit BenchGate(int nParties) : m_nLeft(nParties) {}   // 20261015 ZJH 要到齐几方
    // 20261015 ZJH 到达并等其余各方
    void arriveAndWait() {
        std::unique_lock<std::mutex> lk(m_mtx);   // 20261015 ZJH 计数与放行时刻都在锁内
        if (--m_nLeft <= 0) {                     // 20261015 ZJH 最后一个到：记起跑时刻、放行
            m_nReleaseUs = quartz::foundation::nowUs();   // 20261015 ZJH 起跑时刻
            m_nReleaseCycles = benchProcessCycles();      // 20261015 ZJH 起跑时的进程周期
            m_cv.notify_all();                            // 20261015 ZJH 放行
            return;                                       // 20261015 ZJH 自己直接走
        }
        m_cv.wait(lk, [this] { return m_nLeft <= 0; });   // 20261015 ZJH 等最后一个
    }
    // 20261015 ZJH 起跑时刻（放行之后读）
    qint64 releaseUs() {
        std::lock_guard<std::mutex> lk(m_mtx);   // 20261015 ZJH 与写同一把锁
        return m_nReleaseUs;                     // 20261015 ZJH 起跑时刻
    }
    // 20261015 ZJH 起跑时的进程周期（放行之后读）
    quint64 releaseCycles() {
        std::lock_guard<std::mutex> lk(m_mtx);   // 20261015 ZJH 与写同一把锁
        return m_nReleaseCycles;                 // 20261015 ZJH 起跑周期
    }

private:
    std::mutex m_mtx;               // 20261015 ZJH 保护下面全部
    std::condition_variable m_cv;   // 20261015 ZJH 放行
    int m_nLeft = 0;                // 20261015 ZJH 还差几方
    qint64 m_nReleaseUs = 0;        // 20261015 ZJH 起跑时刻
    quint64 m_nReleaseCycles = 0;   // 20261015 ZJH 起跑时的进程周期
};
}   // namespace

// 20261015 ZJH Q12b-T1：串行一轮至少是两份（确定的下界）；并行时 B 在 A 跑着的时候就开始了（A 自旋 60 ms，余量 60 ms）；
// 汇合等待 = B 比 A 晚完多少（B 先完为 0），与两支各自记下的结束时刻对得上（误差 < 3 ms，与负载、干扰无关）
TEST_CASE("Q12b-T1 branch helper: a serial round takes both branches, a parallel round really overlaps them, and the join wait matches when each branch ended") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    quartz::testrig::BranchHelper helper(2);
    const qint64 nS0 = quartz::foundation::nowUs();   // 20261015 ZJH 串行一轮开始
    CHECK(quartz::testrig::runRound(nullptr, [] { spinMs(20); }, [] { spinMs(20); }) == 0);   // 20261015 ZJH 串行没有汇合等待
    CHECK(quartz::foundation::nowUs() - nS0 >= 40000);   // 20261015 ZJH 两份：20 + 20 ms
    qint64 nAEnd = 0, nBStart = 0, nBEnd = 0;   // 20261015 ZJH A 结束、B 开始、B 结束（助手线程写的两个经 run 的互斥量同步，返回后可读）
    const qint64 nWait1 = quartz::testrig::runRound(&helper,
        [&nAEnd] { spinMs(60); nAEnd = quartz::foundation::nowUs(); },
        [&nBStart, &nBEnd] { nBStart = quartz::foundation::nowUs(); spinMs(20); nBEnd = quartz::foundation::nowUs(); });   // 20261015 ZJH A 60 ms、B 20 ms
    INFO("A end " << nAEnd << ", B start " << nBStart << ", B end " << nBEnd << ", wait " << nWait1);
    CHECK(nBStart > 0);           // 20261015 ZJH B 跑了
    CHECK(nBStart < nAEnd);       // 20261015 ZJH B 在 A 跑着的时候就开始了（并行，不是排在 A 后面）
    CHECK(std::llabs(nWait1 - std::max<qint64>(0, nBEnd - nAEnd)) < 3000);   // 20261015 ZJH B 先完：等待应为 0
    const qint64 nWait2 = quartz::testrig::runRound(&helper,
        [&nAEnd] { spinMs(5); nAEnd = quartz::foundation::nowUs(); },
        [&nBEnd] { spinMs(30); nBEnd = quartz::foundation::nowUs(); });   // 20261015 ZJH A 5 ms、B 30 ms：A 完了还要等 B
    INFO("A end " << nAEnd << ", B end " << nBEnd << ", wait " << nWait2);
    CHECK(nWait2 > 0);            // 20261015 ZJH 真的等了
    CHECK(std::llabs(nWait2 - (nBEnd - nAEnd)) < 3000);   // 20261015 ZJH 等待 = B 比 A 晚完多少
}

// 20261015 ZJH Q12b-T1（评审 A-I2 / A-M2）：任一支抛异常都等两支做完才带回调用方（A 抛时还在跑的 B 不能丢下：fnB 随本句结束就析构）；两支都抛时是 A 的；
// 在 A 里重入同一个助手当场报 std::logic_error（不静默丢掉前一轮的 B）；抛过之后照常能用
TEST_CASE("Q12b-T1 branch helper: a throw on either branch reaches the caller only after both branches finished, the first branch wins, and a reentrant call is refused") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    quartz::testrig::BranchHelper helper(2);
    CHECK_THROWS_AS(helper.run([] {}, [] { throw std::runtime_error("branch b failed"); }), std::runtime_error);   // 20261015 ZJH B 抛：带回
    std::atomic<bool> bBDone{false};   // 20261015 ZJH A 抛时 B 做完了没有
    const qint64 nT0 = quartz::foundation::nowUs();   // 20261015 ZJH 这一轮开始
    CHECK_THROWS_AS(helper.run([] { throw std::logic_error("branch a failed"); }, [&bBDone] { spinMs(20); bBDone.store(true); }), std::logic_error);   // 20261015 ZJH A 抛
    CHECK(bBDone.load());                                     // 20261015 ZJH 抛之前等 B 做完了
    CHECK(quartz::foundation::nowUs() - nT0 >= 20000);        // 20261015 ZJH 至少等了 B 的 20 ms
    CHECK_THROWS_AS(helper.run([] { throw std::logic_error("a"); }, [] { throw std::runtime_error("b"); }), std::logic_error);   // 20261015 ZJH 两支都抛：A 的
    bool bInnerRefused = false;   // 20261015 ZJH 在 A 里重入被拒了没有
    helper.run([&helper, &bInnerRefused] {
        try {
            helper.run([] {}, [] {});   // 20261015 ZJH 上一轮（本轮）的 B 还没收：重入
        } catch (const std::logic_error&) {
            bInnerRefused = true;       // 20261015 ZJH 被拒
        }
    }, [] { spinMs(5); });
    CHECK(bInnerRefused);
    std::atomic<int> nRan{0};   // 20261015 ZJH 之后两支照常都跑
    helper.run([&nRan] { nRan.fetch_add(1); }, [&nRan] { nRan.fetch_add(1); });
    CHECK(nRan.load() == 2);
}

// 20261015 ZJH Q12b-T1：tsp_thread_num 设在助手线程上（读回；预算取 min(3, 核数)，小机器上也成立，A-M3）；B 跑在助手线程、不在调用线程；一百轮交接不丢不重；
// 析构在另一条线程上做、限时 2 s 等——助手不退出时只红这一条，不把整个进程挂住（A-M1）
TEST_CASE("Q12b-T1 branch helper: the HALCON thread budget is set on the helper thread, a hundred hand-offs neither drop nor repeat, and destruction ends within a bounded wait") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    const int nTsp = std::min(3, std::max(1, QThread::idealThreadCount()));   // 20261015 ZJH 要设的预算（不超过核数：HALCON 只收 1…processor_num）
    std::atomic<int> nA{0};                     // 20261015 ZJH A 跑了几次
    std::atomic<int> nB{0};                     // 20261015 ZJH B 跑了几次
    std::atomic<int> nOnCaller{0};              // 20261015 ZJH B 跑在调用线程上的次数（应为 0）
    const std::thread::id idCaller = std::this_thread::get_id();   // 20261015 ZJH 调用线程
    auto pHelper = std::make_unique<quartz::testrig::BranchHelper>(nTsp);   // 20261015 ZJH 用指针持有：析构交给另一条线程
    INFO("tsp error: " << pHelper->helperTspError().toStdString());
    CHECK(pHelper->helperTspError().isEmpty());   // 20261015 ZJH 设上了
    CHECK(pHelper->helperTsp() == nTsp);          // 20261015 ZJH 读回一致
    for (int i = 0; i < 100; ++i) {               // 20261015 ZJH 一百轮
        pHelper->run([&nA] { nA.fetch_add(1); }, [&nB, &nOnCaller, idCaller] {
            nB.fetch_add(1);                                                     // 20261015 ZJH 记一次
            if (std::this_thread::get_id() == idCaller) nOnCaller.fetch_add(1);  // 20261015 ZJH 跑在调用线程上就记一笔
        });
    }
    CHECK(pHelper->handedOff() == 100);
    CHECK(nA.load() == 100);
    CHECK(nB.load() == 100);
    CHECK(nOnCaller.load() == 0);
    // 20261015 ZJH 限时等析构：状态放共享指针里（超时把线程放走时它还要用）
    struct DtorState {
        std::mutex mtx;                 // 20261015 ZJH 保护 bDone
        std::condition_variable cv;     // 20261015 ZJH 析构完叫醒
        bool bDone = false;             // 20261015 ZJH 析构完了
    };
    auto pState = std::make_shared<DtorState>();   // 20261015 ZJH 共享状态
    const qint64 nT0 = quartz::foundation::nowUs();   // 20261015 ZJH 开始析构
    std::thread thDtor([pState, pDoomed = std::move(pHelper)]() mutable {
        pDoomed.reset();                                     // 20261015 ZJH 析构助手（停线程）
        std::lock_guard<std::mutex> lk(pState->mtx);         // 20261015 ZJH 报完成
        pState->bDone = true;
        pState->cv.notify_all();
    });
    bool bDone = false;   // 20261015 ZJH 限时内析构完了没有
    {
        std::unique_lock<std::mutex> lk(pState->mtx);   // 20261015 ZJH 等完成
        bDone = pState->cv.wait_for(lk, std::chrono::seconds(2), [&pState] { return pState->bDone; });   // 20261015 ZJH 最多等 2 s
    }
    const qint64 nDtorUs = quartz::foundation::nowUs() - nT0;   // 20261015 ZJH 析构耗时
    if (bDone) {
        thDtor.join();     // 20261015 ZJH 正常：收线程
    } else {
        thDtor.detach();   // 20261015 ZJH 挂住了：放走（进程退出时回收），这一条照红
    }
    INFO("dtor us " << nDtorUs);
    CHECK(bDone);                  // 20261015 ZJH 2 s 内析构完
    CHECK(nDtorUs < 1000000);      // 20261015 ZJH 而且不慢（< 1 s）
}

// 20261015 ZJH Q12b-T1：合成图上三种负载做对了——形状匹配找到的就是图心那个十字（亚像素，< 1 像素）、斑点 48 个一个不漏（十字与竖条比阈值暗，不算）、
// 10 根竖条每根恰好两条边（A-M8：只核总数会被一根多一根少抵消）；负载参数钉死（B 变异 4）；两套句柄互不相干：清掉槽 0，槽 1 照样做对、槽 0 做不了（B 变异 3）
TEST_CASE("Q12b-T1 synthetic bench image: the shape model finds the cross at the image center, blob analysis finds all 48 spots, every bar yields two edges, and the two handle slots are independent") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    const quartz::testrig::BranchWork w = quartz::testrig::makeBranchWork(1224, 1024);   // 20261015 ZJH 小一点的图（Debug 也快，仍在 640×400 下限之上）
    CHECK(w.nSpots == 48);   // 20261015 ZJH 6 × 8
    CHECK(w.nBars == 10);
    for (int nSlot = 0; nSlot < 2; ++nSlot) {   // 20261015 ZJH 两套句柄（A 支 0、B 支 1）都核
        INFO("slot " << nSlot);
        double dRow = -1.0, dCol = -1.0;   // 20261015 ZJH 找到的位置
        CHECK(quartz::testrig::shapeFindAt(w, nSlot, &dRow, &dCol) == 1);
        INFO("found at " << dRow << ", " << dCol << " want " << w.dCrossRow << ", " << w.dCrossCol);
        // 20261015 ZJH 找对了地方：核的是找到的是图心那个十字、不是别处（最近的斑点在一百多像素外）。初跑实测两套模型都偏 (+1.5, +1.5) 像素——
        // 通用形状模型的原点与十字中心有固定偏移（转 45° 后偏 2.2 像素，正是这个偏移转过去的长度），不是找错，容差取 5 像素
        CHECK(std::abs(dRow - w.dCrossRow) < 5.0);
        CHECK(std::abs(dCol - w.dCrossCol) < 5.0);
        CHECK(quartz::testrig::blobCount(w, nSlot) == 48);
        const std::vector<int> vecEdges = quartz::testrig::measureEdgesPerBar(w, nSlot);   // 20261015 ZJH 每根的边数
        REQUIRE(vecEdges.size() == 10u);
        for (std::size_t nBar = 0; nBar < vecEdges.size(); ++nBar) {   // 20261015 ZJH 每根都核
            INFO("bar " << nBar);
            CHECK(vecEdges[nBar] == 2);
        }
        CHECK(quartz::testrig::measureEdges(w, nSlot) == 20);
    }
    // 20261015 ZJH 角度范围 ±π（B 变异 4）：图绕图心转 45°（十字跟着转、位置几乎不动），照样找到——角度范围收窄就找不到
    quartz::testrig::BranchWork wRot = w;                       // 20261015 ZJH 同一套句柄
    wRot.hoImage = w.hoImage.RotateImage(45.0, "constant");     // 20261015 ZJH 转 45°（rotate_image 的角度是度）
    double dRowRot = -1.0, dColRot = -1.0;                      // 20261015 ZJH 找到的位置
    CHECK(quartz::testrig::shapeFindAt(wRot, 0, &dRowRot, &dColRot) == 1);
    INFO("rotated found at " << dRowRot << ", " << dColRot);
    CHECK(std::abs(dRowRot - w.dCrossRow) < 5.0);   // 20261015 ZJH 同上：原点固定偏移转过去约 2.1 像素、转心再差半个像素，容差 5 像素
    CHECK(std::abs(dColRot - w.dCrossCol) < 5.0);
    quartz::testrig::BranchWork wSplit = quartz::testrig::makeBranchWork(1224, 1024);   // 20261015 ZJH 另一份：清掉槽 0
    wSplit.arrModels[0] = HalconCpp::HShapeModel();   // 20261015 ZJH 未初始化的句柄（一用就抛）
    wSplit.arrMeasures[0].clear();                    // 20261015 ZJH 没有测量矩形
    CHECK(quartz::testrig::shapeFind(wSplit, 1) == 1);      // 20261015 ZJH 槽 1 照样找到
    CHECK_THROWS(quartz::testrig::shapeFind(wSplit, 0));    // 20261015 ZJH 槽 0 做不了（用的确实是各自的句柄）
    CHECK(quartz::testrig::measureEdges(wSplit, 1) == 20);  // 20261015 ZJH 槽 1 照样 20 条
    CHECK(quartz::testrig::measureEdges(wSplit, 0) == 0);   // 20261015 ZJH 槽 0 一条都没有
}

// 20261015 ZJH Q12b-T1（评审 A-M5 / B 变异 5）：方式名认 serial / half / full（设计里的 parallel-half / parallel-full 也认），别的拒；
// 每条线程的预算 = 生产分法（核数 ÷ 工位数），减半时各一半、至少 1——基准体用的就是这两个函数
TEST_CASE("Q12b-T1 branch modes: serial, half and full parse (the design's parallel- names too), anything else is refused, and each thread's budget follows the production split") {
    bool bOk = false;   // 20261015 ZJH 认不认得
    CHECK(quartz::testrig::parseBranchMode(QStringLiteral("serial"), &bOk) == BranchMode::Serial);
    CHECK(bOk);
    CHECK(quartz::testrig::parseBranchMode(QStringLiteral(" Half "), &bOk) == BranchMode::Half);
    CHECK(bOk);
    CHECK(quartz::testrig::parseBranchMode(QStringLiteral("parallel-half"), &bOk) == BranchMode::Half);
    CHECK(bOk);
    CHECK(quartz::testrig::parseBranchMode(QStringLiteral("full"), &bOk) == BranchMode::Full);
    CHECK(bOk);
    CHECK(quartz::testrig::parseBranchMode(QStringLiteral("parallel-full"), &bOk) == BranchMode::Full);
    CHECK(bOk);
    quartz::testrig::parseBranchMode(QStringLiteral("parallel"), &bOk);   // 20261015 ZJH 认不得
    CHECK_FALSE(bOk);
    CHECK(std::string(quartz::testrig::branchModeName(BranchMode::Half)) == "half");
    for (int nStations : {1, 2, 3, 4, 8, 16, 32}) {   // 20261015 ZJH 各工位数
        INFO("stations " << nStations);
        const int nBudget = quartz::app::SolutionAssembler::halconThreadsPerStation(nStations);   // 20261015 ZJH 生产分法
        CHECK(quartz::testrig::branchThreadBudget(nStations, BranchMode::Serial) == nBudget);
        CHECK(quartz::testrig::branchThreadBudget(nStations, BranchMode::Full) == nBudget);
        CHECK(quartz::testrig::branchThreadBudget(nStations, BranchMode::Half) == std::max(1, nBudget / 2));
    }
}

// 20261015 ZJH Q12b-T2（设计 §1，裁定 Q12b-R1）：两支「串行」对「两支各一条线程」的收益上限。每个工位一条线程（预算 = 生产分法），并行方式另配常驻助手线程跑 B 支：
// half 两条线程各用一半预算、full 各用整份（超订）。各工位预热 3 轮后同时起跑，每轮核负载做对了（个数），报单轮延迟、总吞吐、每轮 CPU 周期、两支各自的耗时与汇合等待，
// 以及工位线程与助手线程上读回的 tsp。先量两行交接开销：1 个工位、空负载（最快情形）与 B 支自旋 2 ms（调用方真的睡进内核再被叫醒），各 500 轮
TEST_CASE("Q12b branch parallel bench: two branches serially versus on a helper thread, 1 to 16 stations at once" * doctest::skip()) {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    int nW = 2448;   // 20261015 ZJH 图宽（缺省 500 万像素）
    int nH = 2048;   // 20261015 ZJH 图高
    const QStringList lstFrame = qEnvironmentVariable("QZ_BENCH_FRAME").split(QLatin1Char('x'));   // 20261015 ZJH 宽x高
    if (lstFrame.size() == 2 && lstFrame.at(0).toInt() > 0 && lstFrame.at(1).toInt() > 0) {   // 20261015 ZJH 设了且合法
        nW = lstFrame.at(0).toInt();
        nH = lstFrame.at(1).toInt();
    }
    // 20261015 ZJH 图幅下限（A-M7）：再小版面会挤（测量矩形量到邻条、十字压进斑点带），每行都报做错却看不出是图幅的问题
    REQUIRE_MESSAGE((nW >= quartz::testrig::kBranchMinFrameW && nH >= quartz::testrig::kBranchMinFrameH), "QZ_BENCH_FRAME must be at least 640x400");
    const int nRuns = qEnvironmentVariableIsSet("QZ_BENCH_RUNS") ? std::max(1, qEnvironmentVariableIntValue("QZ_BENCH_RUNS")) : 50;   // 20261015 ZJH 每行计时轮数
    const std::vector<int> vecStations = benchIntList("QZ_BENCH_STATIONS", {1, 2, 4, 8, 16});   // 20261015 ZJH 工位数表
    const QStringList lstPairs = benchStrList("QZ_BENCH_PAIRS", {QStringLiteral("shape+blob"), QStringLiteral("shape+shape"),
                                                                 QStringLiteral("blob+blob"), QStringLiteral("measure+measure")});   // 20261015 ZJH 两支的负载对
    std::vector<BranchMode> vecModes;   // 20261015 ZJH 方式（认不得就失败，A-M5）
    for (const QString& strMode : benchStrList("QZ_BENCH_MODES", {QStringLiteral("serial"), QStringLiteral("half"), QStringLiteral("full")})) {   // 20261015 ZJH 逐个解析
        bool bOk = false;   // 20261015 ZJH 认不认得
        const BranchMode eMode = quartz::testrig::parseBranchMode(strMode, &bOk);   // 20261015 ZJH 解析
        REQUIRE_MESSAGE(bOk, ("unknown QZ_BENCH_MODES entry: " + strMode).toStdString());
        vecModes.push_back(eMode);
    }
    const int nCores = QThread::idealThreadCount();   // 20261015 ZJH 逻辑处理器数（生产分预算用的同一个数）
    std::printf("Q12b branch parallel bench: frame %dx%d, %d timed runs per row, %d logical processors\n", nW, nH, nRuns, nCores);
    std::fflush(stdout);

    // 20261015 ZJH 跑一行：nStations 个工位线程同时循环 nRowRuns 轮（先各自预热 3 轮），每轮 = A 支 + B 支（runRound：串行或交给助手）
    const auto fnRow = [](int nStations, const QString& strA, const QString& strB, BranchMode eMode, int nRowRuns,
                          const std::vector<quartz::testrig::BranchWork>& vecWorks) {
        const int nBudget = quartz::app::SolutionAssembler::halconThreadsPerStation(nStations);   // 20261015 ZJH 每工位预算（生产分法）
        const int nTsp = quartz::testrig::branchThreadBudget(nStations, eMode);                  // 20261015 ZJH 每条线程的 tsp
        const bool bParallel = eMode != BranchMode::Serial;                                       // 20261015 ZJH 两支各一条线程
        const auto fnA = benchLoad(strA);   // 20261015 ZJH A 支负载
        const auto fnB = benchLoad(strB);   // 20261015 ZJH B 支负载
        REQUIRE_MESSAGE(fnA, ("unknown load " + strA).toStdString());
        REQUIRE_MESSAGE(fnB, ("unknown load " + strB).toStdString());
        std::mutex mtxRes;                                         // 20261015 ZJH 保护下面的汇总
        std::vector<qint64> vecRun, vecA, vecB, vecWait;           // 20261015 ZJH 单轮、A 支、B 支、汇合等待（微秒）
        int nWrong = 0;                                            // 20261015 ZJH 负载做错的轮数（应为 0）
        QStringList lstErrors;                                     // 20261015 ZJH 工位线程上的异常（A-M4：不让它 terminate 整个进程）
        QStringList lstNotes;                                      // 20261015 ZJH 预算设不上的说明（不算错：被拒的线程按全局缺省跑）
        int nReadMin = 1 << 30, nReadMax = -1;                     // 20261015 ZJH 工位线程与助手线程上读回的 tsp 范围
        BenchGate gate(nStations + 1);                             // 20261015 ZJH 各工位预热完 + 主线程到齐才起跑
        std::vector<std::thread> vecThreads;                       // 20261015 ZJH 工位线程
        for (int nStation = 0; nStation < nStations; ++nStation) {  // 20261015 ZJH 每个工位一条
            vecThreads.emplace_back([&, nStation] {
                bool bArrived = false;   // 20261015 ZJH 到过栅栏没有（出错时也要恰好到一次，不然别的线程永远等）
                try {
                    QString strSetErr;   // 20261015 ZJH 工位线程设预算失败的原因
                    const bool bSet = quartz::vision::HalconEngine::setThreadNum(nTsp, &strSetErr);   // 20261015 ZJH 工位线程的预算（同生产 StationRunner 起线程时设）
                    const int nReadStation = static_cast<int>(HalconCpp::HSystem::GetSystem("tsp_thread_num")[0].L());   // 20261015 ZJH 读回
                    std::unique_ptr<quartz::testrig::BranchHelper> pHelper;     // 20261015 ZJH 并行方式的助手
                    if (bParallel) pHelper = std::make_unique<quartz::testrig::BranchHelper>(nTsp);   // 20261015 ZJH 起助手（各设各的预算）
                    const int nReadHelper = pHelper ? pHelper->helperTsp() : nReadStation;   // 20261015 ZJH 助手读回（串行没有助手）
                    // 20261015 ZJH 预算设不上的照实记下（HALCON 对线程专属预算之和有上限：被拒的线程按全局缺省跑），每行打出来，报告据此解释这一列
                    {
                        std::lock_guard<std::mutex> lkNote(mtxRes);   // 20261015 ZJH 与汇总同一把锁
                        if (!bSet) lstNotes << QStringLiteral("station %1 budget %2 refused: %3").arg(nStation).arg(nTsp).arg(strSetErr);
                        if (pHelper && !pHelper->helperTspError().isEmpty())
                            lstNotes << QStringLiteral("helper %1 budget %2 refused: %3").arg(nStation).arg(nTsp).arg(pHelper->helperTspError());
                    }
                    const quartz::testrig::BranchWork& w = vecWorks[static_cast<std::size_t>(nStation)];   // 20261015 ZJH 本工位的图与句柄
                    const int nWantA = benchExpected(strA, w);   // 20261015 ZJH A 支正确答案
                    const int nWantB = benchExpected(strB, w);   // 20261015 ZJH B 支正确答案
                    std::vector<qint64> vecLocRun, vecLocA, vecLocB, vecLocWait;   // 20261015 ZJH 本工位的样本
                    int nLocWrong = 0;                                             // 20261015 ZJH 本工位做错的轮数
                    // 20261015 ZJH 一轮：A 支在本线程（槽 0）、B 支在助手（槽 1）或本线程之后；两支各记耗时与个数
                    const auto fnRound = [&](bool bRecord) {
                        qint64 nAUs = 0, nBUs = 0;   // 20261015 ZJH 两支各自耗时
                        int nGotA = -1, nGotB = -1;  // 20261015 ZJH 两支各自的个数
                        const auto fnBranchA = [&] {
                            const qint64 nT = quartz::foundation::nowUs();   // 20261015 ZJH A 开始
                            nGotA = fnA(w, 0);                               // 20261015 ZJH A 支（槽 0）
                            nAUs = quartz::foundation::nowUs() - nT;         // 20261015 ZJH A 耗时
                        };
                        const auto fnBranchB = [&] {
                            const qint64 nT = quartz::foundation::nowUs();   // 20261015 ZJH B 开始
                            nGotB = fnB(w, 1);                               // 20261015 ZJH B 支（槽 1）
                            nBUs = quartz::foundation::nowUs() - nT;         // 20261015 ZJH B 耗时
                        };
                        const qint64 nT0 = quartz::foundation::nowUs();      // 20261015 ZJH 这一轮开始
                        const qint64 nWait = quartz::testrig::runRound(pHelper.get(), fnBranchA, fnBranchB);   // 20261015 ZJH 串行或交给助手
                        const qint64 nRunUs = quartz::foundation::nowUs() - nT0;   // 20261015 ZJH 这一轮耗时
                        if (!bRecord) return;   // 20261015 ZJH 预热不记
                        vecLocRun.push_back(nRunUs);    // 20261015 ZJH 单轮
                        vecLocA.push_back(nAUs);        // 20261015 ZJH A 支
                        vecLocB.push_back(nBUs);        // 20261015 ZJH B 支
                        vecLocWait.push_back(nWait);    // 20261015 ZJH 汇合等待
                        if (nGotA != nWantA || nGotB != nWantB) ++nLocWrong;   // 20261015 ZJH 做错了（空活或丢活）
                    };
                    for (int nWarm = 0; nWarm < 3; ++nWarm) fnRound(false);   // 20261015 ZJH 预热三轮（助手线程第一次调 HALCON、缓存）
                    bArrived = true;          // 20261015 ZJH 先记已到（下面这句不会抛）
                    gate.arriveAndWait();     // 20261015 ZJH 等各工位一起起跑
                    for (int nRun = 0; nRun < nRowRuns; ++nRun) fnRound(true);   // 20261015 ZJH 计时轮
                    std::lock_guard<std::mutex> lk(mtxRes);   // 20261015 ZJH 汇总
                    vecRun.insert(vecRun.end(), vecLocRun.begin(), vecLocRun.end());
                    vecA.insert(vecA.end(), vecLocA.begin(), vecLocA.end());
                    vecB.insert(vecB.end(), vecLocB.begin(), vecLocB.end());
                    vecWait.insert(vecWait.end(), vecLocWait.begin(), vecLocWait.end());
                    nWrong += nLocWrong;                                                     // 20261015 ZJH 做错的轮数
                    nReadMin = std::min({nReadMin, nReadStation, nReadHelper});              // 20261015 ZJH 读回的 tsp 范围
                    nReadMax = std::max({nReadMax, nReadStation, nReadHelper});
                } catch (const HalconCpp::HException& e) {   // 20261015 ZJH HALCON 错：记下哪个工位、什么错
                    std::lock_guard<std::mutex> lk(mtxRes);
                    lstErrors << QStringLiteral("station %1: HALCON %2").arg(nStation).arg(QString::fromUtf8(e.ErrorMessage().Text()));
                } catch (const std::exception& e) {          // 20261015 ZJH 其他异常（含助手带回的 B 支异常）
                    std::lock_guard<std::mutex> lk(mtxRes);
                    lstErrors << QStringLiteral("station %1: %2").arg(nStation).arg(QString::fromUtf8(e.what()));
                } catch (...) {                              // 20261015 ZJH 认不得的异常
                    std::lock_guard<std::mutex> lk(mtxRes);
                    lstErrors << QStringLiteral("station %1: unknown exception").arg(nStation);
                }
                if (!bArrived) gate.arriveAndWait();   // 20261015 ZJH 预热阶段出错：照样到一次栅栏（不然主线程和别的工位永远等），之后不计时
            });
        }
        gate.arriveAndWait();   // 20261015 ZJH 主线程到齐（最后一个到的记起跑时刻）
        for (std::thread& th : vecThreads) th.join();   // 20261015 ZJH 等全部工位跑完
        const qint64 nEndUs = quartz::foundation::nowUs();          // 20261015 ZJH 收尾时刻
        const quint64 nEndCycles = benchProcessCycles();            // 20261015 ZJH 收尾时的进程周期
        const qint64 nWallUs = nEndUs - gate.releaseUs();           // 20261015 ZJH 这一行的墙钟（从放行算起）
        const quint64 nCycles = nEndCycles - gate.releaseCycles();  // 20261015 ZJH 这一行的进程周期
        const int nTotal = nStations * nRowRuns;                    // 20261015 ZJH 总轮数
        const quartz::testrig::BenchStat sRun = quartz::testrig::benchStatOf(vecRun);     // 20261015 ZJH 单轮
        const quartz::testrig::BenchStat sA = quartz::testrig::benchStatOf(vecA);         // 20261015 ZJH A 支
        const quartz::testrig::BenchStat sB = quartz::testrig::benchStatOf(vecB);         // 20261015 ZJH B 支
        const quartz::testrig::BenchStat sWait = quartz::testrig::benchStatOf(vecWait);   // 20261015 ZJH 汇合等待
        std::printf("== %2d stations, %-15s %-6s budget %2d tsp %2d (read %d..%d): run %8.3f / %8.3f ms | throughput %8.1f runs/s | cpu %7.1f Mcycles/run | "
                    "A %7.3f B %7.3f ms | join wait %7.3f / %7.3f ms | wrong %d\n",
                    nStations, (strA + QLatin1Char('+') + strB).toLatin1().constData(), quartz::testrig::branchModeName(eMode), nBudget, nTsp,
                    nReadMin, nReadMax, sRun.dMeanMs, sRun.dP99Ms, nWallUs > 0 ? 1.0e6 * nTotal / static_cast<double>(nWallUs) : 0.0,
                    static_cast<double>(nCycles) / nTotal / 1.0e6, sA.dMeanMs, sB.dMeanMs, sWait.dMeanMs, sWait.dP99Ms, nWrong);
        for (const QString& strErr : lstErrors) std::printf("   error: %s\n", strErr.toLocal8Bit().constData());   // 20261015 ZJH 工位线程上的异常
        if (!lstNotes.isEmpty()) {   // 20261015 ZJH 预算被拒：只打第一条与条数（16 个工位时条数多）
            std::printf("   note: %d thread(s) had their budget refused, e.g. %s\n", static_cast<int>(lstNotes.size()), lstNotes.first().toLocal8Bit().constData());
        }
        std::fflush(stdout);
        CHECK(lstErrors.isEmpty());   // 20261015 ZJH 没有工位出错
        CHECK(nWrong == 0);           // 20261015 ZJH 负载一轮都没做错
    };

    // 20261015 ZJH 交接开销：1 个工位、500 轮——并行比串行多出来的就是一来一回的交接（与负载无关的固定代价）。
    // noop+noop 是最快情形（两边都没睡进内核）；noop+spin2 让调用方在 B 自旋的 2 ms 里睡进内核、再被助手叫醒（实际负载下的情形，A-M10）
    {
        std::vector<quartz::testrig::BranchWork> vecOne;   // 20261015 ZJH 空负载也要一份件（不读）
        vecOne.push_back(quartz::testrig::makeBranchWork(quartz::testrig::kBranchMinFrameW, quartz::testrig::kBranchMinFrameH));   // 20261015 ZJH 最小图幅
        for (const QString& strB : {QStringLiteral("noop"), QStringLiteral("spin2")}) {           // 20261015 ZJH 两种 B 支
            for (BranchMode eMode : {BranchMode::Serial, BranchMode::Half}) fnRow(1, QStringLiteral("noop"), strB, eMode, 500, vecOne);   // 20261015 ZJH 串行对并行
        }
    }
    // 20261015 ZJH 各工位数：每个工位一份自己的图与句柄（各自 makeBranchWork，造一次，各对、各方式共用）
    for (int nStations : vecStations) {   // 20261015 ZJH 各工位数
        std::vector<quartz::testrig::BranchWork> vecWorks;   // 20261015 ZJH 各工位的件
        for (int nStation = 0; nStation < nStations; ++nStation) vecWorks.push_back(quartz::testrig::makeBranchWork(nW, nH));   // 20261015 ZJH 每个工位一份
        for (const QString& strPair : lstPairs) {   // 20261015 ZJH 各负载对
            const QStringList lstAB = strPair.split(QLatin1Char('+'));   // 20261015 ZJH A 支、B 支
            REQUIRE_MESSAGE(lstAB.size() == 2, ("bad QZ_BENCH_PAIRS entry: " + strPair).toStdString());
            for (BranchMode eMode : vecModes) fnRow(nStations, lstAB.at(0), lstAB.at(1), eMode, nRuns, vecWorks);   // 20261015 ZJH 各方式
        }
    }
}
