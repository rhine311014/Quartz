// ============================================================================
// 20261014 ZJH Q12a-T2 延迟基准（设计 docs/superpowers/specs/2026-10-14-quartz-q12a-latency-design.md §2，裁定 Q12a-R3）：
// N 台假相机经真链路（插件 → 块池 → SPSC → 采集线程 → 工位队列 → 位置工位 → 位置端口），每拍用延迟探针把「最后一帧到主机 → 一拍返回」的尾巴拆成段。
// 跳过型：只在 --no-skip 时跑，结论只在 Release 下作数：cmake --build --preset release（全目标），然后
//   build/Release/quartz_tests.exe -tc="Q12a latency bench*" --no-skip
// 环境变量：QZ_BENCH_SHOTS（每行拍数，缺省 40）、QZ_BENCH_FRAME（宽x高，缺省 2448x2048）、QZ_BENCH_DELAY_US（曝光 + 传输，缺省 20000）、
//   QZ_BENCH_CAMS（台数表，缺省 1,4,8,16）、QZ_BENCH_MODES（serial / parallel / sync，缺省 parallel,sync）、QZ_BENCH_WAIT（spin / timer，缺省 timer）。
// 20261014 ZJH Q12a-T3 候选对照：QZ_BENCH_QOS（off / on / system，缺省不动——测试程序入口已退出节能调度，不动即 off）、QZ_BENCH_PCORE（1 = 整个进程只用大核）。
// 门铃方式的开关（QZ_BENCH_DOORBELL）随 C4 定案删了，前后对照数见报告。
// 控制台表头用英文（中文在控制台按 GBK 解码会乱），报告 docs/reference/q12a-latency-bench.md 里写成中文。
// ============================================================================
#include "AssemblerPositionPort.h"   // 20261014 ZJH 位置端口
#include "CameraPluginHost.h"        // 20261014 ZJH 假相机插件宿主
#include "ProcessQos.h"              // 20261014 ZJH Q12a-T3 C1 节能调度的对照开关
#include "CaptureBenchRig.h"         // 20261014 ZJH 基准方案构造与统计（与 Q10a 基准同一份）
#include "Clock.h"                   // 20261014 ZJH foundation::nowUs
#include "HalconEngine.h"            // 20261014 ZJH HALCON 初始化
#include "IoPluginHost.h"            // 20261014 ZJH 假 IO（硬触发同步的假线不经它，但方案带 IO1）
#include "LatencyProbe.h"            // 20261014 ZJH 延迟探针
#include "PluginCamera.h"            // 20261014 ZJH 运行计数（块池借不到、丢帧）
#include "PluginHost.h"              // 20261014 ZJH 算子插件宿主（「模板」桩）
#include "SolutionAssembler.h"       // 20261014 ZJH 装配器
#include <doctest/doctest.h>
#include <QCoreApplication>          // 20261014 ZJH 插件目录
#include <QStringList>               // 20261014 ZJH 环境变量拆分
#include <algorithm>                 // 20261014 ZJH std::max / std::min
#include <array>                     // 20261014 ZJH 段的定长数组
#include <atomic>                    // 20261014 ZJH 停止标志
#include <cstdio>                    // 20261014 ZJH std::printf
#include <cstdlib>                   // 20261014 ZJH Q12a 评审 A-I1 std::abs（自检残差）
#include <cstring>                   // 20261014 ZJH Q12a-T4 std::memcpy / std::memset
#include <limits>                    // 20261014 ZJH std::numeric_limits
#include <malloc.h>                  // 20261014 ZJH Q12a-T4 _aligned_malloc（同块池）
#include <thread>                    // 20261014 ZJH Q12a-T4 16 路同时拷
#include <vector>                    // 20261014 ZJH 样本
#ifndef NOMINMAX
#define NOMINMAX                     // 20261014 ZJH 别让 windows.h 的 min / max 宏撞 std::min / std::max
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN   // 20261014 ZJH Q12a：windows.h 只带常用部分（少编译、少宏冲突）
#endif
#include <windows.h>                 // 20261014 ZJH QueryProcessCycleTime、GetLogicalProcessorInformationEx
#include <psapi.h>                   // 20261014 ZJH GetProcessMemoryInfo（缺页数）

using quartz::foundation::LatencyProbe;
using Stage = quartz::foundation::LatencyProbe::Stage;

namespace {

// 20261014 ZJH 三个宿主（各用例文件各建一份，同 TestIoAssembly）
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

// 20261014 ZJH 关键链的段：前 8 段是同一台相机的链（Arrived→…→Replied），后 3 段按一拍算（最晚的回复 → 端口凑齐 → 映射完 → 返回）
enum Seg : int {
    kSegHandoff1 = 0,   // 20261014 ZJH Arrived → Drained（插件线程 → 采集线程）
    kSegBuild,          // 20261014 ZJH Drained → Built（建帧）
    kSegHandoff2,       // 20261014 ZJH Built → Popped（采集线程 → 工位线程）
    kSegClaim,          // 20261014 ZJH Popped → Claimed
    kSegPreFlow,        // 20261014 ZJH Claimed → FlowStart（临时参数、结果表准备）
    kSegFlow,           // 20261014 ZJH FlowStart → FlowEnd（跑流程）
    kSegPostFlow,       // 20261014 ZJH FlowEnd → PreReply（显示包、统计、一轮结束钩子）
    kSegReply,          // 20261014 ZJH PreReply → Replied（回复：拷标量、读宽高）
    kSegHandoff3,       // 20261014 ZJH 最晚的 Replied → PortAllIn（工位线程 → 端口线程）
    kSegMap,            // 20261014 ZJH PortAllIn → PortMapped（逐位置映射结果）
    kSegReturn,         // 20261014 ZJH PortMapped → 一拍返回
    kSegCount
};
const char* segName(int n) {
    static const char* s_names[kSegCount] = {"handoff1 plugin->acq", "build frame", "handoff2 acq->station", "claim", "pre-flow", "flow",
                                             "post-flow", "reply", "handoff3 station->port", "map results", "return"};
    return (n >= 0 && n < kSegCount) ? s_names[n] : "?";
}

// 20261014 ZJH 逻辑处理器是不是小核（效率等级低于本机最高的那一档；无混合核时全是 false）
std::vector<bool> smallCoreMap() {
    std::vector<bool> vecSmall;   // 20261014 ZJH 下标 = 逻辑处理器号
    DWORD nLen = 0;               // 20261014 ZJH 缓冲长度
    GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &nLen);
    std::vector<unsigned char> buf(nLen);   // 20261014 ZJH 缓冲
    if (nLen == 0 || !GetLogicalProcessorInformationEx(RelationProcessorCore, reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data()), &nLen)) return vecSmall;
    std::vector<std::pair<int, KAFFINITY>> vecCores;   // 20261014 ZJH （效率等级，处理器掩码）
    int nMaxClass = 0;   // 20261014 ZJH 最高效率等级（大核）
    for (DWORD nOff = 0; nOff < nLen;) {   // 20261014 ZJH 逐条解析
        const auto* pInfo = reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buf.data() + nOff);
        const int nClass = pInfo->Processor.EfficiencyClass;   // 20261014 ZJH 效率等级
        vecCores.push_back({nClass, pInfo->Processor.GroupMask[0].Mask});
        nMaxClass = std::max(nMaxClass, nClass);
        nOff += pInfo->Size;
    }
    vecSmall.assign(64, false);
    for (const auto& core : vecCores) {   // 20261014 ZJH 低于最高档的核上的逻辑处理器都算小核
        for (int i = 0; i < 64; ++i) {
            if ((core.second >> i) & 1) vecSmall[static_cast<std::size_t>(i)] = core.first < nMaxClass;
        }
    }
    return vecSmall;
}

// 20261014 ZJH 整个进程花掉的 CPU 周期
quint64 processCycles() {
    ULONG64 n = 0;   // 20261014 ZJH 周期
    QueryProcessCycleTime(GetCurrentProcess(), &n);
    return n;
}

// 20261014 ZJH Q12a-T3 C2：本机效率等级最高的那组核（大核）的 CPU 集合编号（无混合核时就是全部）
std::vector<ULONG> bigCoreCpuSets() {
    std::vector<ULONG> vecIds;   // 20261014 ZJH 结果
    ULONG nLen = 0;              // 20261014 ZJH 缓冲长度
    GetSystemCpuSetInformation(nullptr, 0, &nLen, GetCurrentProcess(), 0);
    std::vector<unsigned char> buf(nLen);   // 20261014 ZJH 缓冲
    if (nLen == 0 || !GetSystemCpuSetInformation(reinterpret_cast<PSYSTEM_CPU_SET_INFORMATION>(buf.data()), nLen, &nLen, GetCurrentProcess(), 0)) return vecIds;
    std::vector<std::pair<ULONG, int>> vecAll;   // 20261014 ZJH （编号，效率等级）
    int nMaxClass = 0;                           // 20261014 ZJH 最高效率等级
    for (ULONG nOff = 0; nOff < nLen;) {   // 20261014 ZJH 逐条解析
        const auto* pInfo = reinterpret_cast<const SYSTEM_CPU_SET_INFORMATION*>(buf.data() + nOff);
        if (pInfo->Type == CpuSetInformation) {
            vecAll.push_back({pInfo->CpuSet.Id, pInfo->CpuSet.EfficiencyClass});
            nMaxClass = std::max(nMaxClass, static_cast<int>(pInfo->CpuSet.EfficiencyClass));
        }
        nOff += pInfo->Size;
    }
    for (const auto& one : vecAll) {
        if (one.second == nMaxClass) vecIds.push_back(one.first);
    }
    return vecIds;
}

// 20261014 ZJH 进程累计缺页数
quint64 pageFaults() {
    PROCESS_MEMORY_COUNTERS pmc{};   // 20261014 ZJH 计数
    pmc.cb = sizeof(pmc);
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) return 0;
    return pmc.PageFaultCount;
}

// 20261014 ZJH 环境变量里的整数表（逗号分隔）；没设用缺省
std::vector<int> intListEnv(const char* szName, const std::vector<int>& vecDefault) {
    if (!qEnvironmentVariableIsSet(szName)) return vecDefault;
    std::vector<int> vec;   // 20261014 ZJH 结果
    for (const QString& s : qEnvironmentVariable(szName).split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        if (s.trimmed().toInt() > 0) vec.push_back(s.trimmed().toInt());
    }
    return vec.empty() ? vecDefault : vec;
}

}   // namespace

TEST_CASE("Q12a latency bench: decompose the tail of N fake cameras through the real chain" * doctest::skip()) {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    const int nShots = qEnvironmentVariableIsSet("QZ_BENCH_SHOTS") ? std::max(1, qEnvironmentVariableIntValue("QZ_BENCH_SHOTS")) : 40;   // 20261014 ZJH 每行拍数
    int nW = 2448;   // 20261014 ZJH 帧宽（缺省 500 万像素）
    int nH = 2048;   // 20261014 ZJH 帧高
    const QStringList lstFrame = qEnvironmentVariable("QZ_BENCH_FRAME").split(QLatin1Char('x'));
    if (lstFrame.size() == 2 && lstFrame.at(0).toInt() > 0 && lstFrame.at(1).toInt() > 0) {
        nW = lstFrame.at(0).toInt();
        nH = lstFrame.at(1).toInt();
    }
    const int nDelayUs = qEnvironmentVariableIsSet("QZ_BENCH_DELAY_US") ? std::max(1, qEnvironmentVariableIntValue("QZ_BENCH_DELAY_US")) : 20000;   // 20261014 ZJH 曝光 + 传输
    const std::vector<int> vecCams = intListEnv("QZ_BENCH_CAMS", {1, 4, 8, 16});   // 20261014 ZJH 台数表
    const QStringList lstModes = qEnvironmentVariableIsSet("QZ_BENCH_MODES") ? qEnvironmentVariable("QZ_BENCH_MODES").split(QLatin1Char(','), Qt::SkipEmptyParts)
                                                                             : QStringList{QStringLiteral("parallel"), QStringLiteral("sync")};   // 20261014 ZJH 触发方式
    const QString strWait = qEnvironmentVariableIsSet("QZ_BENCH_WAIT") ? qEnvironmentVariable("QZ_BENCH_WAIT") : QStringLiteral("timer");   // 20261014 ZJH 假相机等待方式
    const std::vector<bool> vecSmall = smallCoreMap();   // 20261014 ZJH 小核表
    // 20261014 ZJH Q12a-T3 候选对照开关（设计 §4）：收尾（含 REQUIRE 失败退出）一律复原，不把进程留在实验设定上
    // 20261014 ZJH 门铃方式的对照开关（QZ_BENCH_DOORBELL）随 C4 定案删了（裁定 Q12a-R9）：对照数在报告里
    const QString strQos = qEnvironmentVariable("QZ_BENCH_QOS");             // 20261014 ZJH C1 节能调度：off / on / system，空 = 不动
    const bool bBigCores = qEnvironmentVariable("QZ_BENCH_PCORE") == QStringLiteral("1");   // 20261014 ZJH C2 只用大核（实测不做，留作基准实验）
    // 20261014 ZJH Q12a 评审 A-m2：测试程序入口已经退出了节能调度（TestMain）——「不动」就是退出；收尾还原成开始时读到的值（不是一律交回系统）
    quartz::foundation::PowerThrottling eQosOrig = quartz::foundation::PowerThrottling::System;   // 20261014 ZJH 开始时的设定
    const bool bQosReadable = quartz::foundation::processPowerThrottling(&eQosOrig);             // 20261014 ZJH 读得回（较早的系统读不回）
    struct Restore {
        bool bCpuSets = false;   // 20261014 ZJH 设过进程缺省 CPU 集合（与主线程的 CPU 集合）
        bool bQos = false;       // 20261014 ZJH 设过节能调度
        quartz::foundation::PowerThrottling eQosOrig = quartz::foundation::PowerThrottling::System;   // 20261014 ZJH 要还原成的值
        ~Restore() {
            if (bCpuSets) {
                SetProcessDefaultCpuSets(GetCurrentProcess(), nullptr, 0);   // 20261014 ZJH 清掉进程缺省 CPU 集合
                SetThreadSelectedCpuSets(GetCurrentThread(), nullptr, 0);    // 20261014 ZJH Q12a 评审 A-m8：清掉主线程的
            }
            if (bQos) quartz::foundation::setProcessPowerThrottling(eQosOrig);   // 20261014 ZJH 还原成开始时的值（读不回时交回系统）
        }
    } restore;
    restore.eQosOrig = eQosOrig;   // 20261014 ZJH 收尾用
    if (!strQos.isEmpty()) {
        const quartz::foundation::PowerThrottling eQos = strQos == QStringLiteral("off") ? quartz::foundation::PowerThrottling::Off
                                                       : (strQos == QStringLiteral("on") ? quartz::foundation::PowerThrottling::On : quartz::foundation::PowerThrottling::System);
        QString strQosErr;
        REQUIRE_MESSAGE(quartz::foundation::setProcessPowerThrottling(eQos, &strQosErr), strQosErr.toStdString());
        restore.bQos = true;
    }
    if (bBigCores) {
        const std::vector<ULONG> vecIds = bigCoreCpuSets();   // 20261014 ZJH 大核
        REQUIRE(!vecIds.empty());
        REQUIRE(SetProcessDefaultCpuSets(GetCurrentProcess(), vecIds.data(), static_cast<ULONG>(vecIds.size())));   // 20261014 ZJH 此后新建的线程只在大核上跑
        // 20261014 ZJH Q12a 评审 A-m8：进程缺省只管之后新建的线程——端口跑在测试主线程上（早就建好了），它也要单独限
        REQUIRE(SetThreadSelectedCpuSets(GetCurrentThread(), vecIds.data(), static_cast<ULONG>(vecIds.size())));
        restore.bCpuSets = true;
    }
    // 20261014 ZJH 节能调度一栏：设了的说设成什么；没设的说进程现在是什么（测试程序入口缺省退出 = off）
    const char* szQosNow = !bQosReadable ? "unreadable"
                         : (eQosOrig == quartz::foundation::PowerThrottling::Off ? "off" : (eQosOrig == quartz::foundation::PowerThrottling::On ? "on" : "system"));
    const QByteArray baQos = strQos.isEmpty() ? QByteArray(szQosNow) + " (process default)" : strQos.toLatin1();   // 20261014 ZJH 打印用
    std::printf("Q12a latency bench: frame %dx%d, delay %d us, wait %s, qos %s, big cores only %s, %d shots per row\n", nW, nH, nDelayUs,
                strWait.toLatin1().constData(), baQos.constData(), bBigCores ? "yes" : "no", nShots);
    for (int nCams : vecCams) {
        for (const QString& strMode : lstModes) {
            const bool bSync = strMode == QStringLiteral("sync");       // 20261014 ZJH 硬触发同步（假线）
            const bool bSerial = strMode == QStringLiteral("serial");   // 20261014 ZJH 串行戳
            quartz::app::SolutionAssembler assembler(registry(), &camHost());
            assembler.setIoHost(&ioHost());
            const quartz::vision::Solution sol = quartz::testrig::benchSolution(nCams, bSync, nW, nH, nDelayUs, strWait);
            QString strErr;
            REQUIRE_MESSAGE(assembler.build(sol, quartz::vision::SimCameraConfig(), &strErr), strErr.toStdString());
            REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
            if (bSync) {   // 20261014 ZJH 假线：一个脉冲给线上全部假相机各戳一下（同 Q10a 基准）
                assembler.setSyncPulseFn([&assembler, nCams](const QString&, int, int, QString*) {
                    for (int k = 1; k <= nCams; ++k) assembler.camera(QStringLiteral("Cam%1").arg(k))->softTrigger();
                    return true;
                });
            }
            quartz::app::AlignPortOptions opts;   // 20261014 ZJH 端口选项
            opts.bSerialTrigger = bSerial;
            quartz::app::AssemblerPositionPort port(opts);
            port.open(&assembler);
            QVector<quartz::align::PosRequest> vecReq;   // 20261014 ZJH 每台相机一个位置
            QStringList lstKeys;                         // 20261014 ZJH 探针键 = 相机名
            for (int k = 0; k < nCams; ++k) {
                quartz::align::PosRequest req;
                req.nPosition = k;
                req.strStation = QStringLiteral("位置%1").arg(k + 1);
                req.strMarkNode = QStringLiteral("模板");
                vecReq << req;
                lstKeys << QStringLiteral("Cam%1").arg(k + 1);
            }
            struct ProbeOff {
                ~ProbeOff() { LatencyProbe::end(); }   // 20261014 ZJH Q12a 评审 A-m10：REQUIRE 失败提前退出也关探针
            } probeOff;
            LatencyProbe::begin(lstKeys);
            const std::atomic<bool> bStop{false};
            std::vector<qint64> vecShot, vecSlow, vecSkew, vecTail;          // 20261014 ZJH Q10a 那几列（微秒）
            std::array<std::vector<qint64>, kSegCount> arrCrit;               // 20261014 ZJH 关键链各段（微秒）
            std::vector<qint64> vecEarly;                                     // 20261014 ZJH Q12a 评审 A-I1：关键链比最后到主机那一帧早到多少（尾巴 = 11 段之和 − 它）
            std::array<double, kSegCount> arrAllSum{};                        // 20261014 ZJH 全部链各段的总和（只前 8 段）
            int nAllCount = 0;                                                // 20261014 ZJH 全部链的样本数（链数）
            int nBadChains = 0;                                               // 20261014 ZJH Q12a 评审 A-I1：缺点或倒序、不进统计的链
            int nBadShots = 0;                                                // 20261014 ZJH 一条好链都没有、或端口两点缺的拍
            qint64 nMaxResidualUs = 0;                                        // 20261014 ZJH 自检：|尾巴 − (11 段之和 − 早到)| 的最大值（同一只钟，应为 0）
            int nPoints = 0;                                                  // 20261014 ZJH 链上的打点数（Drained..Replied）
            int nSmallPoints = 0;                                             // 20261014 ZJH 其中落在小核的
            int nStationMoves = 0;                                            // 20261014 ZJH 工位线程那几段（Popped..Replied）换核的次数
            quint64 nCycles0 = 0;                                             // 20261014 ZJH 起始进程周期（预热之后）
            quint64 nFaults0 = 0;                                             // 20261014 ZJH 起始缺页数
            for (int s = 0; s < nShots + 3; ++s) {
                if (s == 3) {   // 20261014 ZJH 预热三拍之后才开始计 CPU 与缺页
                    nCycles0 = processCycles();
                    nFaults0 = pageFaults();
                }
                LatencyProbe::clear();
                QVector<quartz::align::PosResult> vecRes;
                const qint64 nT0 = quartz::foundation::nowUs();   // 20261014 ZJH 这一拍开始
                const bool bOk = port.snapAndSearch(vecReq, &vecRes, bStop, 5000, &strErr);
                const qint64 nT1 = quartz::foundation::nowUs();   // 20261014 ZJH 这一拍返回
                REQUIRE_MESSAGE(bOk, strErr.toStdString());
                if (s < 3) continue;   // 20261014 ZJH 前 3 拍预热（线程池建线程、块池第一次借）
                REQUIRE(vecRes.size() == nCams);   // 20261014 ZJH Q12a 评审 A-I1 / B-m8：先判个数再按下标取
                qint64 nSlow = 0;                                          // 20261014 ZJH 最慢出帧
                qint64 nFirst = std::numeric_limits<qint64>::max();        // 20261014 ZJH 最早到主机
                qint64 nLast = 0;                                          // 20261014 ZJH 最晚到主机
                for (int k = 0; k < nCams; ++k) {
                    const quartz::align::PosResult& r = vecRes.at(k);
                    nSlow = std::max(nSlow, r.nFrameTsUs - r.nTrigUs);
                    nFirst = std::min(nFirst, r.nFrameTsUs);
                    nLast = std::max(nLast, r.nFrameTsUs);
                }
                vecShot.push_back(nT1 - nT0);
                vecSlow.push_back(nSlow);
                vecSkew.push_back(nLast - nFirst);
                vecTail.push_back(nT1 - nLast);
                // 20261014 ZJH Q12a 评审 A-I1：关键链 = 最晚回复的那台（它的回复决定端口什么时候凑齐）。原来按「最晚到主机」取，交接 3 却减最晚的回复——
                // 两台常不是同一台，中间那段差额不进任何一行。缺点或倒序的链（扇出、只取帧、多帧采集这些路缺点）计数、不进统计
                constexpr std::size_t kChainPoints = static_cast<std::size_t>(Stage::Replied) + 1;   // 20261014 ZJH 一台的链有几个点（Arrived..Replied）
                std::vector<std::array<LatencyProbe::Point, kChainPoints>> vecChains(static_cast<std::size_t>(nCams));   // 20261014 ZJH 各台的链
                int nCrit = -1;            // 20261014 ZJH 关键链（最晚回复的那台；-1 = 没有好链）
                qint64 nCritReplied = 0;   // 20261014 ZJH 它的回复时刻
                for (int k = 0; k < nCams; ++k) {
                    std::array<LatencyProbe::Point, kChainPoints>& arrP = vecChains[static_cast<std::size_t>(k)];   // 20261014 ZJH 这台的链
                    bool bGood = true;   // 20261014 ZJH 点都在且不减
                    for (std::size_t st = 0; st < kChainPoints; ++st) {
                        arrP[st] = LatencyProbe::point(k, static_cast<Stage>(st));
                        if (arrP[st].nUs <= 0 || (st > 0 && arrP[st].nUs < arrP[st - 1].nUs)) bGood = false;
                    }
                    if (!bGood) {   // 20261014 ZJH 坏链：只计数
                        ++nBadChains;
                        continue;
                    }
                    if (arrP[kChainPoints - 1].nUs > nCritReplied) {   // 20261014 ZJH 更晚的回复
                        nCritReplied = arrP[kChainPoints - 1].nUs;
                        nCrit = k;
                    }
                    for (int g = 0; g <= kSegReply; ++g) {   // 20261014 ZJH 段 g = 点 g → 点 g+1
                        const qint64 nD = arrP[static_cast<std::size_t>(g) + 1].nUs - arrP[static_cast<std::size_t>(g)].nUs;
                        arrAllSum[static_cast<std::size_t>(g)] += static_cast<double>(nD);
                    }
                    ++nAllCount;
                    for (int st = static_cast<int>(Stage::Drained); st <= static_cast<int>(Stage::Replied); ++st) {   // 20261014 ZJH 打点落在哪种核
                        const int nCpu = arrP[static_cast<std::size_t>(st)].nCpu;
                        ++nPoints;
                        if (nCpu >= 0 && static_cast<std::size_t>(nCpu) < vecSmall.size() && vecSmall[static_cast<std::size_t>(nCpu)]) ++nSmallPoints;
                    }
                    for (int st = static_cast<int>(Stage::Claimed); st <= static_cast<int>(Stage::Replied); ++st) {   // 20261014 ZJH 工位线程上相邻两点换了核
                        if (arrP[static_cast<std::size_t>(st)].nCpu != arrP[static_cast<std::size_t>(st) - 1].nCpu) ++nStationMoves;
                    }
                }
                const qint64 nAllIn = LatencyProbe::shotPoint(Stage::PortAllIn).nUs;    // 20261014 ZJH 端口凑齐
                const qint64 nMapped = LatencyProbe::shotPoint(Stage::PortMapped).nUs;  // 20261014 ZJH 映射完
                if (nCrit < 0 || nAllIn < nCritReplied || nMapped < nAllIn || nT1 < nMapped) {   // 20261014 ZJH 没有好链、或端口两点缺 / 倒序：这一拍不进分段
                    ++nBadShots;
                    continue;
                }
                const std::array<LatencyProbe::Point, kChainPoints>& arrC = vecChains[static_cast<std::size_t>(nCrit)];   // 20261014 ZJH 关键链
                for (int g = 0; g <= kSegReply; ++g) {   // 20261014 ZJH 关键链前 8 段
                    arrCrit[static_cast<std::size_t>(g)].push_back(arrC[static_cast<std::size_t>(g) + 1].nUs - arrC[static_cast<std::size_t>(g)].nUs);
                }
                arrCrit[kSegHandoff3].push_back(nAllIn - nCritReplied);   // 20261014 ZJH 关键链的回复 → 端口看到全部
                arrCrit[kSegMap].push_back(nMapped - nAllIn);
                arrCrit[kSegReturn].push_back(nT1 - nMapped);
                const qint64 nEarly = nLast - arrC[0].nUs;   // 20261014 ZJH 关键链的帧比最后到主机那一帧早到多少（≥ 0）
                vecEarly.push_back(nEarly);
                // 20261014 ZJH 自检：尾巴 = 关键链 11 段之和 − 早到（全是同一只钟、Arrived 就是帧时刻，应恰好相等）
                const qint64 nSegSum = nT1 - arrC[0].nUs;   // 20261014 ZJH 11 段首尾相接 = 返回 − 关键链的帧时刻
                nMaxResidualUs = std::max(nMaxResidualUs, std::abs((nT1 - nLast) - (nSegSum - nEarly)));
            }
            const double dCyclesPerShotM = static_cast<double>(processCycles() - nCycles0) / static_cast<double>(nShots) / 1.0e6;   // 20261014 ZJH 每拍进程 CPU 周期（百万）
            const quint64 nFaults = pageFaults() - nFaults0;   // 20261014 ZJH 这一行的缺页数
            LatencyProbe::end();
            quint64 nStarved = 0;   // 20261014 ZJH 块池借不到
            quint64 nDropped = 0;   // 20261014 ZJH SPSC 丢帧
            for (int k = 1; k <= nCams; ++k) {
                quartz::vision::CameraRunCounters rc;
                if (assembler.camera(QStringLiteral("Cam%1").arg(k))->runCounters(&rc)) {
                    nStarved += rc.nPoolStarved;
                    nDropped += rc.nSpscDropped;
                }
            }
            const quartz::testrig::BenchStat sShot = quartz::testrig::benchStatOf(vecShot);
            const quartz::testrig::BenchStat sSlow = quartz::testrig::benchStatOf(vecSlow);
            const quartz::testrig::BenchStat sSkew = quartz::testrig::benchStatOf(vecSkew);
            const quartz::testrig::BenchStat sTail = quartz::testrig::benchStatOf(vecTail);
            std::printf("\n== %d cams, %s: shot %.2f/%.2f ms | slowest frame %.2f/%.2f | skew %.2f/%.2f | tail %.2f/%.2f | starved %llu dropped %llu | "
                        "cpu %.1f Mcycles/shot | page faults %llu | small-core points %.0f%% | station-thread core moves %.2f/chain\n",
                        nCams, strMode.toLatin1().constData(), sShot.dMeanMs, sShot.dP99Ms, sSlow.dMeanMs, sSlow.dP99Ms, sSkew.dMeanMs, sSkew.dP99Ms,
                        sTail.dMeanMs, sTail.dP99Ms, static_cast<unsigned long long>(nStarved), static_cast<unsigned long long>(nDropped), dCyclesPerShotM,
                        static_cast<unsigned long long>(nFaults), nPoints > 0 ? 100.0 * nSmallPoints / nPoints : 0.0,
                        nAllCount > 0 ? static_cast<double>(nStationMoves) / nAllCount : 0.0);
            std::printf("   %-24s | critical mean / p99 ms | all chains mean ms\n", "segment");
            for (int g = 0; g < kSegCount; ++g) {
                const quartz::testrig::BenchStat sSeg = quartz::testrig::benchStatOf(arrCrit[static_cast<std::size_t>(g)]);
                if (g <= kSegReply) {
                    std::printf("   %-24s | %7.3f / %7.3f      | %7.3f\n", segName(g), sSeg.dMeanMs, sSeg.dP99Ms,
                                nAllCount > 0 ? arrAllSum[static_cast<std::size_t>(g)] / nAllCount / 1000.0 : 0.0);
                } else {
                    std::printf("   %-24s | %7.3f / %7.3f      |\n", segName(g), sSeg.dMeanMs, sSeg.dP99Ms);
                }
            }
            // 20261014 ZJH Q12a 评审 A-I1：关键链（最晚回复的那台）的帧比最后到主机的那一帧早到多少——尾巴 = 上面 11 段之和 − 这一行；自检残差应为 0
            const quartz::testrig::BenchStat sEarly = quartz::testrig::benchStatOf(vecEarly);
            std::printf("   %-24s | %7.3f / %7.3f      |   (tail = sum of the 11 segments - this)\n", "critical arrived earlier", sEarly.dMeanMs, sEarly.dP99Ms);
            std::printf("   bad chains %d, bad shots %d, max |tail - (segments - earlier)| %lld us\n", nBadChains, nBadShots, static_cast<long long>(nMaxResidualUs));
            std::fflush(stdout);
            CHECK(nStarved == 0u);   // 20261014 ZJH 满载不许借不到块
            CHECK(nDropped == 0u);
            port.close();
            assembler.setSyncPulseFn({});
            assembler.stopAll();
        }
    }
}

// 20261014 ZJH Q12a-T4「零拷贝」结项的数据（设计 §5，裁定 Q12a-R7）：帧到主机之后一次都不拷（摸底 A），剩下的只有厂商插件在 SDK 回调里把 SDK 缓冲拷进池块那一次
// （海康插件 HikCamera 的取帧回调里那一次 memcpy；在帧时刻之前，算在「出帧时延」里、不在尾巴里）。量一帧 5 MP（5,013,504 B，与池块同大）拷贝的耗时：一路单拷，与 16 路同时拷（一拍 16 台同时到）。
// 源与目的都先整块触碰过（池块 init 时整块写 0，SDK 缓冲常驻）。跳过型：--no-skip 才跑，Release 下作数
TEST_CASE("Q12a memcpy bench: one 5 MP frame copy, alone and 16 at once" * doctest::skip()) {
    constexpr std::size_t kBytes = 5013504;   // 20261014 ZJH 5 MP Mono8 池块大小（2448×2048 向上取整到 64 字节）
    constexpr int kThreads = 16;              // 20261014 ZJH 16 台同时到
    constexpr int kCopies = 100;              // 20261014 ZJH 每路拷多少次
    std::vector<unsigned char*> vecSrc(kThreads), vecDst(kThreads);   // 20261014 ZJH 每路一对缓冲
    for (int i = 0; i < kThreads; ++i) {   // 20261014 ZJH 64 字节对齐（同块池），先整块触碰
        vecSrc[static_cast<std::size_t>(i)] = static_cast<unsigned char*>(_aligned_malloc(kBytes, 64));
        vecDst[static_cast<std::size_t>(i)] = static_cast<unsigned char*>(_aligned_malloc(kBytes, 64));
        REQUIRE(vecSrc[static_cast<std::size_t>(i)] != nullptr);
        REQUIRE(vecDst[static_cast<std::size_t>(i)] != nullptr);
        std::memset(vecSrc[static_cast<std::size_t>(i)], i + 1, kBytes);
        std::memset(vecDst[static_cast<std::size_t>(i)], 0, kBytes);
    }
    // 20261014 ZJH 一路：kCopies 次各计时
    std::vector<qint64> vecOne;   // 20261014 ZJH 微秒
    for (int k = 0; k < kCopies; ++k) {
        const qint64 nT0 = quartz::foundation::nowUs();
        std::memcpy(vecDst[0], vecSrc[0], kBytes);
        vecOne.push_back(quartz::foundation::nowUs() - nT0);
    }
    // 20261014 ZJH 16 路同时：每一轮 16 条线程在同一刻开拷（自旋栅栏），各计各的
    std::vector<std::vector<qint64>> vecMany(kThreads);   // 20261014 ZJH 每路的样本
    for (int k = 0; k < kCopies; ++k) {
        std::atomic<int> nReady{0};      // 20261014 ZJH 到栅栏的线程数
        std::atomic<bool> bGo{false};    // 20261014 ZJH 放行
        std::vector<std::thread> vecThreads;
        for (int i = 0; i < kThreads; ++i) {
            vecThreads.emplace_back([&, i] {
                nReady.fetch_add(1);
                while (!bGo.load()) std::this_thread::yield();   // 20261014 ZJH 等放行
                const qint64 nT0 = quartz::foundation::nowUs();
                std::memcpy(vecDst[static_cast<std::size_t>(i)], vecSrc[static_cast<std::size_t>(i)], kBytes);
                vecMany[static_cast<std::size_t>(i)].push_back(quartz::foundation::nowUs() - nT0);
            });
        }
        while (nReady.load() < kThreads) std::this_thread::yield();   // 20261014 ZJH 都到栅栏了
        bGo.store(true);
        for (std::thread& t : vecThreads) t.join();
    }
    std::vector<qint64> vecAll;   // 20261014 ZJH 16 路合在一起
    for (const auto& v : vecMany) vecAll.insert(vecAll.end(), v.begin(), v.end());
    const quartz::testrig::BenchStat sOne = quartz::testrig::benchStatOf(vecOne);
    const quartz::testrig::BenchStat sAll = quartz::testrig::benchStatOf(vecAll);
    const double dGbOne = static_cast<double>(kBytes) / (sOne.dMeanMs * 1.0e6);                 // 20261014 ZJH 一路带宽 GB/s（字节 / 微秒 / 1000）
    const double dGbAll = static_cast<double>(kBytes) * kThreads / (sAll.dMeanMs * 1.0e6);      // 20261014 ZJH 16 路合计（按每路均值同时进行近似）
    std::printf("Q12a memcpy bench: %zu bytes\n  alone       : %.3f / %.3f ms (mean / p99), %.1f GB/s\n  16 at once  : %.3f / %.3f ms per copy, about %.1f GB/s together\n",
                kBytes, sOne.dMeanMs, sOne.dP99Ms, dGbOne, sAll.dMeanMs, sAll.dP99Ms, dGbAll);
    std::fflush(stdout);
    for (int i = 0; i < kThreads; ++i) {   // 20261014 ZJH 还内存
        _aligned_free(vecSrc[static_cast<std::size_t>(i)]);
        _aligned_free(vecDst[static_cast<std::size_t>(i)]);
    }
    CHECK(sOne.dMeanMs > 0.0);
}

// 20261014 ZJH Q12a 评审 B-I1：探针关着时每次打点花多少。设计 §7 原写「探针关着时 AsmBench ② 开销差 ≤ 1 µs」——② 只走 FlowEngine::run、根本不经过打点，量不到；
// 改量打点本身：一拍 16 台约 180 次打点（每台链路 9 个点 + 端口 2 个）。关着时每次只是一次跨 DLL 调用加一次 relaxed 原子读。跳过型，Release 下作数
TEST_CASE("Q12a probe-off cost bench: nanoseconds per mark while the probe is off, and while it is on" * doctest::skip()) {
    const QString strKey = QStringLiteral("Cam1");   // 20261014 ZJH 在表里的键（开着时真写槽）
    constexpr int kCalls = 10000000;                  // 20261014 ZJH 每种调这么多次
    struct ProbeOff {
        ~ProbeOff() { LatencyProbe::end(); }   // 20261014 ZJH 收尾关探针
    } probeOff;
    LatencyProbe::begin({strKey});
    LatencyProbe::end();   // 20261014 ZJH 关着（表留着）
    const qint64 nOffT0 = quartz::foundation::nowUs();
    for (int i = 0; i < kCalls; ++i) LatencyProbe::mark(strKey, Stage::Popped);   // 20261014 ZJH 关着打（跨 DLL 调用，编译器省不掉）
    const qint64 nOffUs = quartz::foundation::nowUs() - nOffT0;
    LatencyProbe::begin({strKey});   // 20261014 ZJH 开着
    const qint64 nOnT0 = quartz::foundation::nowUs();
    for (int i = 0; i < kCalls; ++i) LatencyProbe::mark(strKey, Stage::Popped);   // 20261014 ZJH 开着打（查键、取钟、取处理器号、写两个原子量）
    const qint64 nOnUs = quartz::foundation::nowUs() - nOnT0;
    std::printf("Q12a probe-off cost bench: off %.2f ns per mark, on %.2f ns per mark (%d calls each)\n",
                static_cast<double>(nOffUs) * 1000.0 / kCalls, static_cast<double>(nOnUs) * 1000.0 / kCalls, kCalls);
    std::fflush(stdout);
    CHECK(nOffUs > 0);
}
