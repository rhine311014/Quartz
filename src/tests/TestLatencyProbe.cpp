// ============================================================================
// 20261014 ZJH Q12a-T1 延迟探针（设计 docs/superpowers/specs/2026-10-14-quartz-q12a-latency-design.md §1，裁定 Q12a-R1、R2）：
// 开关、按键打点、清零、换表、并发；以及经真链路（两台假相机并行戳一拍）每一段都打上、先后不减。
// ============================================================================
#include "AssemblerPositionPort.h"   // 20261014 ZJH 位置端口（真链路那一条）
#include "CameraPluginHost.h"        // 20261014 ZJH 假相机插件宿主
#include "CaptureBenchRig.h"         // 20261014 ZJH 基准方案构造（与 Q10a / Q12a 基准同一份）
#include "Clock.h"                   // 20261014 ZJH foundation::nowUs
#include "HalconEngine.h"            // 20261014 ZJH 真链路要 HALCON
#include "IoPluginHost.h"            // 20261014 ZJH 基准方案带 IO1（假 IO）
#include "LatencyProbe.h"            // 20261014 ZJH 被测
#include "PluginHost.h"              // 20261014 ZJH 算子插件宿主（「模板」桩）
#include "SolutionAssembler.h"       // 20261014 ZJH 装配器
#include <doctest/doctest.h>
#include <QCoreApplication>          // 20261014 ZJH 插件目录
#include <QStringList>               // 20261014 ZJH 键表
#include <algorithm>                 // 20261014 ZJH std::max
#include <atomic>                    // 20261014 ZJH 并发用例的停止标志
#include <string>                    // 20261014 ZJH 失败信息里的段名（INFO 不收 const char*，见 doctest-info 记忆）
#include <thread>                    // 20261014 ZJH 并发用例
#include <vector>                    // 20261014 ZJH 线程表

using quartz::foundation::LatencyProbe;
using Stage = quartz::foundation::LatencyProbe::Stage;

namespace {
constexpr int kStages = static_cast<int>(Stage::Count);   // 20261014 ZJH 段数

// 20261014 ZJH 逻辑处理器数（处理器号要落在 [0, 它)）
int cpuCount() { return static_cast<int>(std::thread::hardware_concurrency()); }

// 20261014 ZJH 段名（失败信息用）
std::string stageName(int nStage) {
    static const char* s_names[] = {"Arrived", "Drained", "Built", "Popped", "Claimed", "FlowStart", "FlowEnd", "PreReply", "Replied", "PortAllIn", "PortMapped"};
    return (nStage >= 0 && nStage < kStages) ? std::string(s_names[nStage]) : std::string("?");
}

// 20261014 ZJH Q12a 评审 A-m10：作用域守卫——用例 REQUIRE 失败提前退出时也把探针关掉
struct ProbeOff {
    ~ProbeOff() { LatencyProbe::end(); }
};

// 20261014 ZJH 真链路那一条用的三个宿主（各用例文件各建一份，同 TestIoAssembly）
quartz::vision::IoPluginHost& ioHost() {
    static quartz::vision::IoPluginHost s_host;   // 20261014 ZJH 假 IO
    static bool s_bLoaded = false;
    if (!s_bLoaded) { s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/io")); s_bLoaded = true; }
    return s_host;
}
quartz::vision::CameraPluginHost& camHost() {
    static quartz::vision::CameraPluginHost s_host;   // 20261014 ZJH 假相机
    static bool s_bLoaded = false;
    if (!s_bLoaded) { s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras")); s_bLoaded = true; }
    return s_host;
}
quartz::vision::ToolRegistry& registry() {
    static quartz::vision::ToolRegistry s_registry;   // 20261014 ZJH 「模板」桩
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        quartz::vision::PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}
}   // namespace

TEST_CASE("Q12a-T1 latency probe: marks while off are ignored and begin starts from a zeroed table") {
    const ProbeOff probeOff;   // 20261014 ZJH Q12a 评审 A-m10：中途失败退出也关探针（不让后面的用例跟着打点）
    LatencyProbe::begin({QStringLiteral("A")});   // 20261014 ZJH 有一份表
    LatencyProbe::end();                          // 20261014 ZJH 关
    CHECK_FALSE(LatencyProbe::on());
    LatencyProbe::mark(QStringLiteral("A"), Stage::Drained);   // 20261014 ZJH 关着打：不记
    LatencyProbe::markShot(Stage::PortAllIn);
    CHECK(LatencyProbe::point(0, Stage::Drained).nUs == 0);
    CHECK(LatencyProbe::point(0, Stage::Drained).nCpu == -1);
    CHECK(LatencyProbe::shotPoint(Stage::PortAllIn).nUs == 0);
    // 20261014 ZJH 打开：上一份表里打过的点不带过来（新表清零）
    LatencyProbe::begin({QStringLiteral("A")});
    LatencyProbe::mark(QStringLiteral("A"), Stage::Drained);
    LatencyProbe::begin({QStringLiteral("A")});
    CHECK(LatencyProbe::on());
    CHECK(LatencyProbe::point(0, Stage::Drained).nUs == 0);
    LatencyProbe::end();
}

TEST_CASE("Q12a-T1 latency probe: marks a known key with the clock and the logical processor, ignores unknown keys and out-of-range stages") {
    const ProbeOff probeOff;   // 20261014 ZJH Q12a 评审 A-m10：中途失败退出也关探针（不让后面的用例跟着打点）
    LatencyProbe::begin({QStringLiteral("A"), QStringLiteral("B")});
    const qint64 nBefore = quartz::foundation::nowUs();   // 20261014 ZJH 打点前
    LatencyProbe::mark(QStringLiteral("A"), Stage::Arrived);
    LatencyProbe::mark(QStringLiteral("C"), Stage::Arrived);    // 20261014 ZJH 不在表里：忽略
    LatencyProbe::mark(QStringLiteral("B"), Stage::Count);      // 20261014 ZJH 段越界：忽略
    LatencyProbe::mark(QStringLiteral("B"), static_cast<Stage>(-1));
    const qint64 nAfter = quartz::foundation::nowUs();    // 20261014 ZJH 打点后
    const LatencyProbe::Point pA = LatencyProbe::point(0, Stage::Arrived);
    CHECK(pA.nUs >= nBefore);   // 20261014 ZJH 同一只钟
    CHECK(pA.nUs <= nAfter);
    CHECK(pA.nCpu >= 0);        // 20261014 ZJH 逻辑处理器号
    CHECK(pA.nCpu < cpuCount());
    CHECK(LatencyProbe::point(1, Stage::Arrived).nUs == 0);   // 20261014 ZJH B 没打
    CHECK(LatencyProbe::point(0, Stage::Drained).nUs == 0);   // 20261014 ZJH 别的段没打
    for (int s = 0; s < kStages; ++s) {
        INFO(stageName(s));
        CHECK(LatencyProbe::point(1, static_cast<Stage>(s)).nUs == 0);   // 20261014 ZJH 越界的段没写到 B 的任何一段
    }
    CHECK(LatencyProbe::point(2, Stage::Arrived).nUs == 0);    // 20261014 ZJH 下标越界 = 空点
    CHECK(LatencyProbe::point(-1, Stage::Arrived).nUs == 0);
    CHECK(LatencyProbe::point(0, Stage::Count).nUs == 0);      // 20261014 ZJH 段越界 = 空点
    CHECK(LatencyProbe::keys() == QStringList{QStringLiteral("A"), QStringLiteral("B")});
    // 20261014 ZJH 同一点后打的覆盖先打的
    LatencyProbe::mark(QStringLiteral("A"), Stage::Arrived);
    CHECK(LatencyProbe::point(0, Stage::Arrived).nUs >= pA.nUs);
    LatencyProbe::markAt(QStringLiteral("B"), Stage::Built, 12345);   // 20261014 ZJH 调用方给的时刻原样记
    CHECK(LatencyProbe::point(1, Stage::Built).nUs == 12345);
    CHECK(LatencyProbe::point(1, Stage::Built).nCpu >= 0);
    LatencyProbe::markAt(QStringLiteral("C"), Stage::Built, 1);        // 20261014 ZJH 不在表里：忽略
    LatencyProbe::markShot(Stage::PortMapped);   // 20261014 ZJH 不分相机的点
    CHECK(LatencyProbe::shotPoint(Stage::PortMapped).nUs >= nBefore);
    CHECK(LatencyProbe::shotPoint(Stage::PortMapped).nCpu >= 0);
    CHECK(LatencyProbe::shotPoint(Stage::PortAllIn).nUs == 0);
    LatencyProbe::end();
}

TEST_CASE("Q12a-T1 latency probe: clear zeroes every point, shot points included, and keeps the table and the switch") {
    const ProbeOff probeOff;   // 20261014 ZJH Q12a 评审 A-m10：中途失败退出也关探针（不让后面的用例跟着打点）
    LatencyProbe::begin({QStringLiteral("A"), QStringLiteral("B")});
    for (int s = 0; s < kStages; ++s) {   // 20261014 ZJH 两个键每一段都打
        LatencyProbe::mark(QStringLiteral("A"), static_cast<Stage>(s));
        LatencyProbe::mark(QStringLiteral("B"), static_cast<Stage>(s));
        LatencyProbe::markShot(static_cast<Stage>(s));
    }
    REQUIRE(LatencyProbe::point(1, Stage::Replied).nUs > 0);   // 20261014 ZJH 打上了
    LatencyProbe::clear();
    CHECK(LatencyProbe::on());   // 20261014 ZJH 开关不动
    CHECK(LatencyProbe::keys().size() == 2);   // 20261014 ZJH 键表不动
    for (int s = 0; s < kStages; ++s) {
        INFO(stageName(s));
        CHECK(LatencyProbe::point(0, static_cast<Stage>(s)).nUs == 0);
        CHECK(LatencyProbe::point(1, static_cast<Stage>(s)).nCpu == -1);
        CHECK(LatencyProbe::shotPoint(static_cast<Stage>(s)).nUs == 0);
    }
    // 20261014 ZJH Q12a 评审 B 变异 15：关着时 clear 照样清（读的就是这一份表；基准在 end 之后、重开之前也会清）
    LatencyProbe::mark(QStringLiteral("A"), Stage::Arrived);
    LatencyProbe::end();
    REQUIRE(LatencyProbe::point(0, Stage::Arrived).nUs > 0);   // 20261014 ZJH 关之前打上的还在
    LatencyProbe::clear();
    CHECK(LatencyProbe::point(0, Stage::Arrived).nUs == 0);
    LatencyProbe::end();
}

TEST_CASE("Q12a-T1 latency probe: begin swaps in a new table; duplicate keys collapse and keys past the limit are dropped") {
    const ProbeOff probeOff;   // 20261014 ZJH Q12a 评审 A-m10：中途失败退出也关探针（不让后面的用例跟着打点）
    LatencyProbe::begin({QStringLiteral("A")});
    LatencyProbe::mark(QStringLiteral("A"), Stage::Built);
    LatencyProbe::begin({QStringLiteral("B"), QStringLiteral("A"), QStringLiteral("A")});   // 20261014 ZJH 换表：顺序按给的、去重
    CHECK(LatencyProbe::keys() == QStringList{QStringLiteral("B"), QStringLiteral("A")});
    CHECK(LatencyProbe::point(1, Stage::Built).nUs == 0);   // 20261014 ZJH 旧表打的点不串到新表
    LatencyProbe::mark(QStringLiteral("A"), Stage::Built);
    CHECK(LatencyProbe::point(1, Stage::Built).nUs > 0);    // 20261014 ZJH A 现在是第 1 个
    CHECK(LatencyProbe::point(0, Stage::Built).nUs == 0);
    QStringList lstMany;   // 20261014 ZJH 超上限
    for (int k = 0; k < LatencyProbe::kMaxKeys + 6; ++k) lstMany << QStringLiteral("K%1").arg(k);
    LatencyProbe::begin(lstMany);
    REQUIRE(LatencyProbe::keys().size() == LatencyProbe::kMaxKeys);   // 20261014 ZJH 先判长度再取值（空表取 last 在 Debug 下是断言中止）
    CHECK(LatencyProbe::keys().last() == QStringLiteral("K%1").arg(LatencyProbe::kMaxKeys - 1));
    LatencyProbe::mark(QStringLiteral("K%1").arg(LatencyProbe::kMaxKeys), Stage::Built);   // 20261014 ZJH 被丢掉的键：忽略
    for (int k = 0; k < LatencyProbe::kMaxKeys; ++k) CHECK(LatencyProbe::point(k, Stage::Built).nUs == 0);
    LatencyProbe::end();
}

TEST_CASE("Q12a-T1 latency probe: concurrent marks, clears and table swaps neither crash nor tear") {
    const ProbeOff probeOff;   // 20261014 ZJH Q12a 评审 A-m10：中途失败退出也关探针（不让后面的用例跟着打点）
    QStringList lstKeys;   // 20261014 ZJH 16 个键
    for (int k = 0; k < 16; ++k) lstKeys << QStringLiteral("K%1").arg(k);
    LatencyProbe::begin(lstKeys);
    std::atomic<bool> bGo{true};       // 20261014 ZJH 打点线程跑着
    std::vector<std::thread> vecThreads;   // 20261014 ZJH 8 条打点线程，各打自己的键（键 0–7）
    for (int k = 0; k < 8; ++k) {
        vecThreads.emplace_back([&bGo, &lstKeys, k] {
            const QString strKey = lstKeys.at(k);   // 20261014 ZJH 自己的键（拷一份：线程里不碰共享 QStringList 的写）
            while (bGo.load()) {
                for (int s = 0; s < kStages; ++s) LatencyProbe::mark(strKey, static_cast<Stage>(s));
                LatencyProbe::markShot(Stage::PortAllIn);
            }
        });
    }
    // 20261014 ZJH 同时反复清零、换表、开关（旧表不释放，打点线程拿着旧指针也不会读到已释放的内存）
    for (int i = 0; i < 300; ++i) {
        LatencyProbe::clear();
        LatencyProbe::begin(lstKeys);
        if (i % 50 == 0) LatencyProbe::end();
    }
    LatencyProbe::begin(lstKeys);   // 20261014 ZJH 最后一份表、开着
    bGo.store(false);
    for (std::thread& t : vecThreads) t.join();
    LatencyProbe::clear();
    // 20261014 ZJH 收尾一轮（没有并发了）：键 0–7 各段按打点先后不减，处理器号都在范围里；键 8–15 一直没打
    for (int k = 0; k < 8; ++k) {
        for (int s = 0; s < kStages; ++s) LatencyProbe::mark(lstKeys.at(k), static_cast<Stage>(s));
    }
    for (int k = 0; k < 16; ++k) {
        qint64 nPrev = 0;   // 20261014 ZJH 上一段的时刻
        for (int s = 0; s < kStages; ++s) {
            INFO("key " << k << " stage " << stageName(s));
            const LatencyProbe::Point p = LatencyProbe::point(k, static_cast<Stage>(s));
            if (k < 8) {
                CHECK(p.nUs >= nPrev);   // 20261014 ZJH 不减
                CHECK(p.nUs > 0);
                CHECK(p.nCpu >= 0);
                CHECK(p.nCpu < cpuCount());
                nPrev = p.nUs;
            } else {
                CHECK(p.nUs == 0);       // 20261014 ZJH 没人打过
            }
        }
    }
    LatencyProbe::end();
}

TEST_CASE("Q12a-T1 latency probe through the real chain: two fake cameras, one parallel shot, every stage present, in order and in its place") {
    const ProbeOff probeOff;   // 20261014 ZJH Q12a 评审 A-m10：中途失败退出也关探针（不让后面的用例跟着打点）
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    quartz::app::SolutionAssembler assembler(registry(), &camHost());   // 20261014 ZJH 装配器
    assembler.setIoHost(&ioHost());
    // 20261014 ZJH 两台假相机、2 ms 出帧；Q12a 评审 B-I5：「模板」桩每轮睡 3 ms（这 3 ms 只能落在「流程」段）
    const quartz::vision::Solution sol = quartz::testrig::benchSolution(2, false, 640, 512, 2000, QString(), 3);
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(sol, quartz::vision::SimCameraConfig(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    quartz::app::AssemblerPositionPort port;   // 20261014 ZJH 缺省选项 = 并行戳
    port.open(&assembler);
    QVector<quartz::align::PosRequest> vecReq;   // 20261014 ZJH 两个位置
    for (int k = 0; k < 2; ++k) {
        quartz::align::PosRequest req;
        req.nPosition = k;
        req.strStation = QStringLiteral("位置%1").arg(k + 1);
        req.strMarkNode = QStringLiteral("模板");
        vecReq << req;
    }
    const std::atomic<bool> bStop{false};
    QVector<quartz::align::PosResult> vecRes;
    REQUIRE_MESSAGE(port.snapAndSearch(vecReq, &vecRes, bStop, 3000, &strErr), strErr.toStdString());   // 20261014 ZJH 预热一拍（不开探针）
    LatencyProbe::begin({QStringLiteral("Cam1"), QStringLiteral("Cam2")});
    vecRes.clear();
    const qint64 nT0 = quartz::foundation::nowUs();   // 20261014 ZJH 这一拍开始
    REQUIRE_MESSAGE(port.snapAndSearch(vecReq, &vecRes, bStop, 3000, &strErr), strErr.toStdString());
    const qint64 nT1 = quartz::foundation::nowUs();   // 20261014 ZJH 这一拍返回
    LatencyProbe::end();
    REQUIRE(vecRes.size() == 2);   // 20261014 ZJH 先判个数再按下标取
    qint64 nLastReplied = 0;   // 20261014 ZJH 最晚的回复
    for (int k = 0; k < 2; ++k) {
        qint64 nPrev = nT0;   // 20261014 ZJH 每一段不早于前一段，第一段不早于这一拍开始
        for (int s = 0; s <= static_cast<int>(Stage::Replied); ++s) {
            INFO("camera " << k + 1 << " stage " << stageName(s));
            const LatencyProbe::Point p = LatencyProbe::point(k, static_cast<Stage>(s));
            CHECK(p.nUs >= nPrev);   // 20261014 ZJH 有值且不减
            CHECK(p.nCpu >= 0);
            nPrev = std::max(nPrev, p.nUs);
        }
        // 20261014 ZJH 帧时刻就是 Arrived 那一刻（同一只钟、同一处取值）
        CHECK(LatencyProbe::point(k, Stage::Arrived).nUs == vecRes.at(k).nFrameTsUs);
        nLastReplied = std::max(nLastReplied, LatencyProbe::point(k, Stage::Replied).nUs);
    }
    const LatencyProbe::Point pAll = LatencyProbe::shotPoint(Stage::PortAllIn);   // 20261014 ZJH 端口凑齐
    const LatencyProbe::Point pMapped = LatencyProbe::shotPoint(Stage::PortMapped);   // 20261014 ZJH 映射完
    CHECK(pAll.nUs >= nLastReplied);
    CHECK(pMapped.nUs >= pAll.nUs);
    CHECK(pMapped.nUs <= nT1);
    // 20261014 ZJH Q12a 评审 B-I5：各段归属——桩的 3 ms 落在「流程」段；工位上别的段都短（打点挪到流程前后错的一边就照得出）
    for (int k = 0; k < 2; ++k) {
        INFO("camera " << k + 1);
        const auto fnUs = [k](Stage eStage) { return LatencyProbe::point(k, eStage).nUs; };   // 20261014 ZJH 这台的某一点
        CHECK(fnUs(Stage::FlowEnd) - fnUs(Stage::FlowStart) >= 3000);   // 20261014 ZJH 流程段含桩的 3 ms
        CHECK(fnUs(Stage::Built) - fnUs(Stage::Drained) < 2000);        // 20261014 ZJH 建帧
        CHECK(fnUs(Stage::Claimed) - fnUs(Stage::Popped) < 2000);       // 20261014 ZJH 认领
        CHECK(fnUs(Stage::FlowStart) - fnUs(Stage::Claimed) < 2000);    // 20261014 ZJH 流程前
        CHECK(fnUs(Stage::PreReply) - fnUs(Stage::FlowEnd) < 2000);     // 20261014 ZJH 流程后
        CHECK(fnUs(Stage::Replied) - fnUs(Stage::PreReply) < 2000);     // 20261014 ZJH 回复
    }
    port.close();
    assembler.stopAll();
}

namespace {
// 20261014 ZJH Q12a-T3 C4：16 台假相机（640×512、出帧 2 ms、计时器等待）并行戳 nShots 拍，交接 1（帧到主机 → 采集线程取出）全部链的中位数（微秒）。
// 20261014 ZJH Q12a 评审 B-m6：原来用均值——机器忙时几次几毫秒的抢占就能把均值推过门槛；中位数不怕个别抢占
double handoff1MedianUs(int nShots) {
    const ProbeOff probeOff;   // 20261014 ZJH Q12a 评审 A-m10：中途失败退出也关探针（不让后面的用例跟着打点）
    quartz::app::SolutionAssembler assembler(registry(), &camHost());
    assembler.setIoHost(&ioHost());
    const quartz::vision::Solution sol = quartz::testrig::benchSolution(16, false, 640, 512, 2000, QStringLiteral("timer"));
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(sol, quartz::vision::SimCameraConfig(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    quartz::app::AssemblerPositionPort port;   // 20261014 ZJH 缺省 = 并行戳
    port.open(&assembler);
    QVector<quartz::align::PosRequest> vecReq;   // 20261014 ZJH 16 个位置
    QStringList lstKeys;                         // 20261014 ZJH 探针键
    for (int k = 0; k < 16; ++k) {
        quartz::align::PosRequest req;
        req.nPosition = k;
        req.strStation = QStringLiteral("位置%1").arg(k + 1);
        req.strMarkNode = QStringLiteral("模板");
        vecReq << req;
        lstKeys << QStringLiteral("Cam%1").arg(k + 1);
    }
    const std::atomic<bool> bStop{false};
    LatencyProbe::begin(lstKeys);
    std::vector<qint64> vecUs;   // 20261014 ZJH 交接 1 样本
    for (int s = 0; s < nShots + 2; ++s) {   // 20261014 ZJH 前 2 拍预热不计
        LatencyProbe::clear();
        QVector<quartz::align::PosResult> vecRes;
        REQUIRE_MESSAGE(port.snapAndSearch(vecReq, &vecRes, bStop, 5000, &strErr), strErr.toStdString());
        if (s < 2) continue;
        for (int k = 0; k < 16; ++k) {
            const qint64 nArrived = LatencyProbe::point(k, Stage::Arrived).nUs;   // 20261014 ZJH 帧到主机
            const qint64 nDrained = LatencyProbe::point(k, Stage::Drained).nUs;   // 20261014 ZJH 采集线程取出
            REQUIRE(nArrived > 0);
            REQUIRE(nDrained >= nArrived);
            vecUs.push_back(nDrained - nArrived);
        }
    }
    LatencyProbe::end();
    port.close();
    assembler.stopAll();
    if (vecUs.empty()) return 0.0;   // 20261014 ZJH 没有样本
    std::sort(vecUs.begin(), vecUs.end());   // 20261014 ZJH 排序取中位
    return static_cast<double>(vecUs[vecUs.size() / 2]);   // 20261014 ZJH 中位数
}
}   // namespace

// 20261014 ZJH Q12a-T3 C4（设计 §4、裁定 Q12a-R9；基准 docs/reference/q12a-latency-bench.md）：16 台同时出帧时，原来的 Qt 排队事件门铃（窗口消息）这一跳
// 均值 0.8–2.3 ms、是尾巴的大头；内核事件门铃 13–40 µs。对照期间（开关还在时）同一进程实测 Debug 下：Qt 794 µs、内核事件 40 µs。开关定案后已删，
// 这里守绝对门槛：16 台交接 1 中位数 < 300 µs（退回窗口消息一类的慢机制会红；Q12a 评审 B-m6 起用中位数）
TEST_CASE("Q12a-T3 event doorbell: with 16 cameras at once the plugin-to-acquisition handoff stays well under a third of a millisecond") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    const double dUs = handoff1MedianUs(20);   // 20261014 ZJH 交接 1 全部链的中位数
    INFO("handoff1 median us " << dUs);
    CHECK(dUs > 0.0);      // 20261014 ZJH 量到了
    CHECK(dUs < 300.0);    // 20261014 ZJH 远低于原来窗口消息门铃的 0.8–2.3 ms
}
