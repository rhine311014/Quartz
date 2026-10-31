#include "HeadlessRunner.h"

#include "RecipeDoc.h"   // 20260922 ZJH 配方层：三条装载路径共用同一个装载器
#include "NodeRefCheck.h"   // 20260927 ZJH ②：装载后引用体检留痕
#include "CameraPluginHost.h"   // 20260904 ZJH Task 6：相机插件宿主，无头模式也要能跑真机（Task 8）
#include "Audit.h"              // 20261021 ZJH HC13-P1：方案从备份载入记审计
#include "CommandLine.h"        // 20261021 ZJH HC13-P5：resolveLogLevel（日志级别同界面那条路）
#include "Clock.h"
#include "CrashGuard.h"
#include "ExceptionText.h"      // 20260929 ZJH 规范审查 P0-6：注入崩溃守卫的异常描述（认得 HALCON）
#include "Foundation.h"
#include "HalconEngine.h"
#include "Logger.h"
#include "MeanAccumulator.h"    // 20260929 ZJH 规范审查 P0-3：每节点平均耗时
#include "Paths.h"
#include "PluginHost.h"
#include "SoakVerdict.h"        // 20260905 ZJH S2-b Task 5：soak 分支的六条判据纯函数
#include "Solution.h"
#include "LinkAssembler.h"   // 20260914 ZJH HC7：主从接线，与界面那条路同款
#include "AlignAssembler.h"  // 20261006 ZJH BV 对位 P1-4D：对位接线，与界面那条路同款
#include "AlignProductOps.h"  // 20261007 ZJH P2 收口 M2：无头的品种动作同步器
#include "BuiltinTools.h"   // 20261011 ZJH Q2d：内核自带的流程工具（触发工位）
#include "AsmToolRegistry.h"   // 20261010 ZJH Q1 装配：主干内置工步的注册（与界面那条路同款）
#include "AssemblyAssembler.h"  // 20261010 ZJH Q1 装配：装配工位的组合根接线
#include "SolutionAssembler.h"
#include "PersistService.h"   // 20260927 ZJH ① 结果落库与按条件存图：无头与界面同一个出口（产线无人值守跑的就是这一路）
#include "ToolPluginAbi.h"
#include "ToolRegistry.h"
#include "Watchdog.h"
#include <QDir>                 // 20260905 ZJH S2-b Task 5：logs/crash 目录数（判据①）
#include <QFile>
#include <QMutex>
#include <QThread>
#include <atomic>
#include <limits>               // 20260905 ZJH S2-b Task 5：soak 分支不按帧数封顶 Tally，用 numeric_limits::max()
#include <map>
// 20260913 ZJH HC1-T3：内存采样改走底座的 ProcMemory（同一件事不留两份实现）。原来这里直接 #include
// <windows.h>/<psapi.h> 调 GetProcessMemoryInfo，S2-b Task 5 留下的；现在那段搬进
// src/00工程底座/ProcMemory.cpp，本文件连同两个系统头一起去掉，也不再需要 psapi 的链接
#include "ProcMemory.h"
#include "ProcessQos.h"   // 20261014 ZJH Q12a-T3 C1：起来就退出 Windows 节能调度

namespace quartz::app {

using namespace quartz::foundation;  // 20261031 ZJH 底座的路径、日志、看门狗等名字直接用
using namespace quartz::vision;      // 20261031 ZJH 内核的方案、工位、记录等名字直接用

namespace {
// 20260903 ZJH 记录汇总：发布回调在工位线程上跑，只做加锁累加；每节点平均耗时用增量均值
// 20260903 ZJH Ruling 14：多个工位各自的发布回调各在自己的工位线程上跑，主线程只按 nPeriodMs 周期醒来看一眼
// nRecords 有没有到 nTarget——轮询醒来之前工位线程可能又发布了好几条，不封顶的话 records 经常比 target 多
// （复现过 9 次跑里 2 次 records=11 target=10）。修法是 Tally 自己在 nTarget 处封顶：add() 里先看是否已到
// nTarget，到了就直接返回、这条记录一次都不算——nRecords 本身、每工位每节点的 avgUs/notOk 聚合，全部只统计
// 「排在前 nTarget 条」的记录，不多不少，所以打印出来的 records=、以及每一条 node 聚合，都是恰好 nTarget 条
// 记录算出来的，不再依赖轮询醒来的时机快慢。但下面打印 station 统计行时用的 runs=/pushed=/popped= 等不是从
// 这里来的，是直接问 StationRunner::stats()/队列自己的统计——工位线程只知道"我自己又跑完一帧"，不知道"全局
// 记录数是否已经达标"，所以主线程判定达标、真正调 stopAll() 让工位停下来之前，工位还会继续跑、继续累加自己的
// runs/pushed/popped，这些数字可能比 target 大，是预期行为，不是 bug（station 输出行边上也有一句同样的话）
struct Tally {
    // 20260903 ZJH nTarget 用构造函数强制"一造出来就定好"：不给默认值再指望调用方另外赋值——那样默认值 0 会让
    // add() 从第一条记录起就直接短路返回，是比忘记设置更隐蔽的坑
    explicit Tally(quint64 nTargetIn) : nTarget(nTargetIn) {}
    QMutex         mutex;  // 20261031 ZJH 保护下面全部计数，发布回调与主线程都要取
    quint64        nRecords = 0;  // 20261031 ZJH 已计入的记录条数，封顶在 nTarget
    const quint64  nTarget;       // 20261031 ZJH 封顶条数，构造时定死
    // 20260929 ZJH 规范审查 P0-3：值由 (次数, 整数增量均值) 改成 MeanAccumulator
    std::map<QString, std::map<QString, foundation::MeanAccumulator>> mapNode;   // 工位 → 节点 → 耗时累加器（us）
    std::map<QString, std::map<QString, quint64>> mapNodeNotOk;                  // 20261031 ZJH 工位到节点到失败件数
    // 20260928 ZJH ④ 条件跳过：每个节点「不适用」（条件没放行）的件数。停用不算——那是配置状态，每件都跳，数它只是噪声
    // 20260928 ZJH ⑤b R6：「没有可测」（逐个检测的源这一件一个都没有）也随件变，一并数；判据与记录库 skips 列共用 skipIsPerPart
    std::map<QString, std::map<QString, quint64>> mapNodeSkipped;
    // 20261031 ZJH 工位线程上调：计一条记录，并按节点累加耗时、失败与跳过件数
    void add(const RunRecord& rec) {
        QMutexLocker locker(&mutex);       // 20261031 ZJH 加锁，多个工位线程可能同时进来
        if (nRecords >= nTarget) return;   // 20260903 ZJH 已封顶：这条记录不计数，避免 records 超过 target
        ++nRecords;                        // 20261031 ZJH 计入一条
        // 20261031 ZJH 逐个节点汇总这一件的报告
        for (const NodeReport& nr : rec.report.nodes) {
            foundation::MeanAccumulator& accUs = mapNode[rec.strStation][nr.strName];   // 先占一格：一直跳过的节点也要有一行
            // 20260928 ZJH ④：跳过的不进平均耗时——它的 0 us 会把均值拉低（抽样 / 分支跳过时尤其明显）
            if (nr.status == abi::ToolStatus::Skipped) {
                if (skipIsPerPart(nr.skipReason)) ++mapNodeSkipped[rec.strStation][nr.strName];   // 20260928 ZJH ⑤b：不适用 + 没有可测
                continue;
            }
            accUs.add(nr.nUs);   // 20260929 ZJH 规范审查 P0-3：原来这里手写整数增量均值
            // 20260923 ZJH **Skipped 不算 notOk**，口径与 buildDisplayPack（DisplayPack.cpp）对齐
            //（那里原话就是 `Ok || Skipped` 算通过）。停用一个节点是**用户的处置，不是故障**。
            // 原来写的是 `!= Ok` 一刀切，后果是：用户方案里那 6 个已停用的节点每帧都被记一次 notOk，
            // 于是这个数字对"有没有节点在真失败"完全失去指示作用——
            // 新加的 check_node_health.ps1 第一次跑就被这 6 个淹了，而真正坏的那个混在里面根本看不出来。
            // 判据噪到没人看，就不是判据了
            if (nr.status != abi::ToolStatus::Ok && nr.status != abi::ToolStatus::Skipped)
                ++mapNodeNotOk[rec.strStation][nr.strName];
        }
    }
};
}

// 20261031 ZJH 无头模式主流程：按 main 的顺序起底座、插件、方案与工位，跑够条数或分钟数后反序停机，返回退出码
int HeadlessRunner::run(const HeadlessOptions& opt, QTextStream& out) {
    Paths::setRoot(opt.strRoot);  // 20261031 ZJH 定运行根目录，空 = exe 所在目录
    QString strErr;               // 20261031 ZJH 各步失败原因共用
    if (!Paths::ensureDir(Paths::logs(), &strErr)) out << "logs dir: " << strErr << "\n";  // 20261031 ZJH 建日志目录，失败只打印不退出
    out << "root=" << Paths::root() << "\n";  // 20261031 ZJH 打出实际用的根目录

    CrashGuardConfig crashCfg;                // 20261031 ZJH 崩溃守卫的配置
    crashCfg.strCrashDir = Paths::logs() + QStringLiteral("/crash");  // 20261031 ZJH 崩溃转储写进 logs 下的 crash 目录
    crashCfg.contextProvider = [] { return QStringLiteral("headless"); };  // 20261031 ZJH 遗言里的上下文：标明是无头模式
    if (!CrashGuard::install(crashCfg, &strErr)) out << "crashguard: " << strErr << "\n";  // 20261031 ZJH 装崩溃守卫，装不上只打印不退出
    CrashGuard::setExceptionDescriber(&describeException);   // 20260929 ZJH 规范审查 P0-6：遗言认得 HALCON 异常（同 main.cpp）
    const QString strAbiDiff = abi::fingerprintDiff(abi::makeFingerprint("host", versionString()), abi::abiSelfFingerprint());  // 20261031 ZJH 本程序与内核的 ABI 指纹差异，空 = 一致
    // 20261031 ZJH 指纹不符：退出码 5
    if (!strAbiDiff.isEmpty()) { out << "abi fingerprint mismatch: " << strAbiDiff << "\n"; out.flush(); return 5; }

    LoggerConfig logCfg;       // 20261031 ZJH 日志配置
    logCfg.strDir = Paths::logs();  // 20261031 ZJH 日志写进 logs 目录
    // 20261021 ZJH HC13-P5（设计 R5-4）：日志级别同界面那条路（命令行 → 环境变量 → Info）
    QString strLogLevelFrom;   // 20261021 ZJH 级别从哪来
    logCfg.minLevel = resolveLogLevel(opt.strLogLevel, qEnvironmentVariable("QUARTZ_LOG_LEVEL"), &strLogLevelFrom);  // 20261031 ZJH 级别按命令行、环境变量、缺省的顺序定
    if (!Logger::instance().start(logCfg, &strErr)) out << "logger: " << strErr << "\n";  // 20261031 ZJH 起日志，起不来只打印
    QZ_LOG(std::max(logCfg.minLevel, LogLevel::Info), "Headless", QStringLiteral("日志级别：%1（来自 %2）").arg(QString::fromLatin1(logLevelName(logCfg.minLevel)).trimmed(), strLogLevelFrom));   // 20261021 ZJH 记一行（按 Info 与所设级别取高：调到 error 也留得下）
    {
        // 20261014 ZJH Q12a-T3 C1（裁定 Q12a-R10）：无头运行没有可见窗口，最容易被系统当成后台进程放进节能调度——起来就退出（同 main.cpp）
        bool bQosWarn = false;   // 20261014 ZJH 这句该不该记告警（Q12a 评审 A-m4）
        const QString strQosLog = applyStartupPowerThrottling(&bQosWarn);   // 20261014 ZJH 按环境变量设、拿一句结论（日志已起来）
        if (bQosWarn) QZ_LOGW("Headless", strQosLog);   // 20261014 ZJH 设不上 / 认不得 / 设成了进节能调度：告警
        else QZ_LOGI("Headless", strQosLog);            // 20261014 ZJH 正常（含系统不支持这一类）：记一笔
    }
    Watchdog::instance().start(500);                    // 20261031 ZJH 起看门狗，500 ms 巡检一次
    // 20260905 ZJH S2-b Task 3：soak 判据要看这一趟跑下来看门狗有没有报过 Alarm。setCallback 的回调在巡检线程上
    // 跑，主线程要在结束段读它打印，两边必须是原子操作而不是普通 int（数据竞争，UB）
    std::atomic<int> nAlarms{0};
    Watchdog::instance().setCallback([&nAlarms](const QString& strName, Watchdog::State state, qint64 nSilentMs) {  // 20261031 ZJH 巡检线程上调，统计报警次数
        if (state == Watchdog::State::Alarm) {  // 20261031 ZJH 只数报警，不数恢复
            ++nAlarms;  // 20261031 ZJH 报警次数累计，结束时打出并进 soak 判据
            QZ_LOGE("Headless", QStringLiteral("看门狗 %1 报警（沉默 %2 ms）").arg(strName).arg(nSilentMs));                 // 20261031 ZJH 留一条错误日志
        }
    });
    QZ_LOGI("Headless", QStringLiteral("start target=%1 fps=%2 %3x%4 solution=%5").arg(opt.nFrames).arg(opt.dFps).arg(opt.nWidth).arg(opt.nHeight).arg(opt.strSolution));  // 20261031 ZJH 记下这次运行的参数

    // 20261031 ZJH HALCON 自检不过：退出码 2
    if (!HalconEngine::init(&strErr)) { out << "halcon init failed: " << strErr << "\n"; out.flush(); shutdownFoundation(); return 2; }
    out << "halcon=" << HalconEngine::versionString() << "\n";  // 20261031 ZJH 打出 HALCON 版本

    ToolRegistry registry;  // 20261031 ZJH 工具类型注册表
    PluginHost host;        // 20261031 ZJH 工具插件宿主
    const int nLoaded = host.loadAll(Paths::pluginsTools(), registry);  // 20261031 ZJH 扫工具插件目录并登记到注册表
    const auto records = host.records();  // 20261031 ZJH 每个插件文件的加载记录
    out << "plugins: loaded=" << nLoaded << " skipped=" << (records.size() - nLoaded) << "\n";  // 20261031 ZJH 加载成功与跳过的个数
    for (const PluginRecord& rec : records) {  // 20261031 ZJH 每个插件打一行：文件、加载没有、名字、版本
        out << "plugin " << rec.strFile << " " << (rec.bLoaded ? "loaded" : "skipped") << " " << rec.strName << " " << rec.strVersion;  // 20261031 ZJH 文件、成败、名字与版本
        if (!rec.strReason.isEmpty()) out << " " << rec.strReason;  // 20261031 ZJH 有跳过原因才接上
        out << "\n";  // 20261031 ZJH 一行结束
    }
    // 20261010 ZJH Q1 装配：主干的五个内置工步进程内注册（ADR 0002，与界面那条路同款）；运行时目录与装配组合根共用一份
    auto pAsmDir = std::make_shared<quartz::assembly::AsmRuntimeDirectory>();
    {
        QString strAsmErr;   // 20261010 ZJH 注册失败的原因（重名：插件里有同名类型）
        if (!quartz::assembly::registerAssemblyTools(registry, pAsmDir, &strAsmErr)) out << "assembly tools: " << strAsmErr << "\n";  // 20261031 ZJH 注册失败只打印，接着跑
    }
    {
        QString strBuiltinErr;   // 20261011 ZJH Q2d：注册失败的原因（插件里有同名类型）
        if (!quartz::vision::registerBuiltinFlowTools(registry, &strBuiltinErr)) out << "builtin tools: " << strBuiltinErr << "\n";  // 20261031 ZJH 注册失败只打印，接着跑
    }
    out << "tools: " << registry.typeNames().join(QLatin1Char(',')) << "\n";  // 20261031 ZJH 打出全部可用的工具类型

    // 20260904 ZJH Task 6：相机插件宿主，扫 plugins/cameras 目录、按品牌登记函数表——无头模式同样要跑真机
    // （Task 8 的验收），不能只有界面那条路径才装得上；每条 record 打一行到 out，现场跑无头脚本时不用去翻
    // 日志文件就能看出哪个品牌没装上，格式与上面工具插件那段对齐
    CameraPluginHost camHost;
    const int nCamLoaded = camHost.loadAll(Paths::pluginsCameras());  // 20261031 ZJH 扫相机插件目录，按品牌登记
    const auto vecCamRecords = camHost.records();                     // 20261031 ZJH 每个相机插件的加载记录
    out << "cameraPlugins: loaded=" << nCamLoaded << " skipped=" << (vecCamRecords.size() - nCamLoaded) << "\n";  // 20261031 ZJH 加载成功与跳过的个数
    for (const CameraPluginRecord& rec : vecCamRecords) {             // 20261031 ZJH 每个相机插件打一行
        out << "cameraPlugin " << rec.strFile << " " << (rec.bLoaded ? "loaded" : "skipped") << " " << rec.strBrand << " " << rec.strVersion;  // 20261031 ZJH 文件、成败、品牌与版本
        if (!rec.strReason.isEmpty()) out << " " << rec.strReason;    // 20261031 ZJH 有跳过原因才接上
        out << "\n";  // 20261031 ZJH 一行结束
    }

    // 20260903 ZJH 声明顺序即生命周期契约（终审 I2/I4 + 定向复审）：camHost → tally → 装配器 → 方案；逆序析构正好反过来——
    // 方案先死（它存着裸捕获装配器 this 的 paramChanged 回调，见 bindSolution），装配器随后（工位线程在这里停下，
    // 顺带析构掉它持有的插件相机对象），tally 垫底（工位线程的发布回调里要取 tally.mutex）。camHost 声明最靠前、
    // 析构最靠后（20260904 ZJH Task 6 补：插件相机析构用到的函数表指针全程有效）。两者（tally/装配器）的构造都
    // 不依赖方案，提前到这里没有代价
    // 20260905 ZJH S2-b Task 5：soak 分支按分钟数跑，不按 nFrames 收敛——沿用 opt.nFrames 封顶的话，跑分钟数
    // 稍长一点（默认 nFrames=50）就会在真正意义上的"soak"才刚开始时被封死，此后 node 级 avgUs/notOk 统计全部
    // 停在最早那 50 条记录上，与 soak 摘要里逐渐增长的 frames= 对不上。soak 模式下给一个不会被真实撞到的上限
    Tally tally(opt.nSoakMinutes > 0 ? std::numeric_limits<quint64>::max() : static_cast<quint64>(opt.nFrames));   // 20260903 ZJH Ruling 14：造出来就把封顶值定死，见 Tally 定义处注释
    // 20260927 ZJH ① 结果落库：落盘出口**声明在装配器之前**（逆序析构：工位先停、出口后死），配置读法与界面一致
    //（config/storage.json；读坏或有警告时清盘只关闸不删）。在装配之前才起——空方案那条提前退出用不着它
    StorageConfig storageCfg;
    bool bStorageTrusted = true;  // 20261031 ZJH 配置可信才放开清盘
    {
        QString strStorageErr;    // 20261031 ZJH 读配置失败的原因
        QStringList lstStorageWarn;  // 20261031 ZJH 读配置的警告
        if (!StorageConfig::load(StorageConfig::defaultFilePath(), &storageCfg, &strStorageErr, &lstStorageWarn)) {  // 20261031 ZJH 读坏了按缺省跑
            out << "storage config broken (defaults, cleanup gated only): " << strStorageErr << "\n";                // 20261031 ZJH 打出原因
            bStorageTrusted = false;  // 20261031 ZJH 不可信：清盘只关闸不删
        }
        for (const QString& strWarn : lstStorageWarn) out << "storage warn: " << strWarn << "\n";                    // 20261031 ZJH 每条警告打一行
        if (!lstStorageWarn.isEmpty()) bStorageTrusted = false;  // 20261031 ZJH 有警告也按不可信处理
    }
    PersistService persist(storageCfg, bStorageTrusted, Paths::root());  // 20261031 ZJH 落盘出口：配置、可信与否、根目录
    // 20260929 ZJH M9 C6b：IO 插件宿主（同相机插件那段，打一行汇总）；声明在装配器之前
    IoPluginHost ioHost;
    const int nIoLoaded = ioHost.loadAll(Paths::pluginsIo());            // 20261031 ZJH 扫 IO 插件目录
    out << "ioPlugins: loaded=" << nIoLoaded << " skipped=" << (ioHost.records().size() - nIoLoaded) << "\n";  // 20261031 ZJH 加载成功与跳过的个数
    // 20261014 ZJH Q11b-T1：运动插件宿主（同 IO 那段，打一行汇总）；声明在装配器之前
    MotionPluginHost motionHost;
    const int nMotionLoaded = motionHost.loadAll(Paths::pluginsMotion());  // 20261031 ZJH 扫运动插件目录
    out << "motionPlugins: loaded=" << nMotionLoaded << " skipped=" << (motionHost.records().size() - nMotionLoaded) << "\n";  // 20261031 ZJH 加载成功与跳过的个数
    SolutionAssembler assembler(registry, &camHost);                       // 20261031 ZJH 方案装配器：工具注册表与相机插件宿主
    assembler.setIoHost(&ioHost);           // 20261031 ZJH IO 设备经 IO 插件宿主建
    assembler.setMotionHost(&motionHost);   // 20261014 ZJH Q11b-T2
    assembler.setPersist(&persist);         // 20261031 ZJH 记录经落盘出口入库与存图
    // 20261010 ZJH Q1 装配：装配工位的组合根接线。声明在装配器之后：返回时它先析构（停轮询、中止动作、摘钩子）
    quartz::app::AssemblyAssembler asmAsm(pAsmDir);
    // 20260903 ZJH 方案来源：--solution → recipes/default.json → 内建空方案
    Solution solution;
    // 20260922 ZJH **配方层**（用户 09-22）：无头是第三条装载路径（GUI 启动、换型、无头），
    // 三条必须用**同一个**装载器。这一条是端到端跑出来才发现的——先只接了换型，
    // `--headless --solution 某配方.recipe.json` 当场装出 stations=0 的空壳，还退出码 0，
    // 也就是说**不做端到端验证的话，这个缺口会一路带到现场**
    QStringList lstRecipeWarn;
    QStringList lstRecovered;   // 20261021 ZJH HC13-P1（设计 R1-4）：方案 / 流程读坏了、退了备份的说明（无头打到标准输出 + 审计）
    const QString strFlowDir = flowDirOf(quartz::foundation::Paths::recipes());  // 20261031 ZJH 方案旁的流程目录
    // 20261031 ZJH 按路径装一份方案，告警、退备份与连线冲突都留痕
    auto loadOne = [&](const QString& strPath) {
        QStringList lstConnConflicts;   // 20261024 ZJH P2-a5：配方里的连线与方案不同、以方案为准的说明
        const bool bOk = loadSolutionFile(strPath, strFlowDir, registry, &solution, &strErr, &lstRecipeWarn, &lstRecovered, &lstConnConflicts);  // 20261031 ZJH 统一装载器：方案、流程目录、注册表，几份说明各收一份
        // 20261024 ZJH P2-a5（评审重要 1）：无头常被拿来做验收与长跑——打出来、记审计（同退备份）
        if (bOk) {
            for (const QString& strNote : lstConnConflicts) {  // 20261031 ZJH 每条连线冲突打一行并记审计
                out << "recipe connection overridden by solution: " << strNote << "\n";   // 20261024 ZJH 标准输出一行
                quartz::foundation::Audit::record(QStringLiteral("配方连线以方案为准"), strPath, strNote);   // 20261024 ZJH 审计
            }
        }
        // 20261021 ZJH 退了备份：照常跑（备份是上一次存成功的那一版），但无头常被拿来做验收与长跑——打出来、记审计
        for (const QString& strRec : lstRecovered) {
            out << "solution recovered from backup: " << strRec << "\n";   // 20261021 ZJH 标准输出一行
            quartz::foundation::Audit::record(QStringLiteral("方案从备份载入"), strPath, strRec);   // 20261021 ZJH 审计
        }
        return bOk;  // 20261031 ZJH 交回装成没有
    };
    if (!opt.strSolution.isEmpty()) {  // 20261031 ZJH 命令行指定了方案文件
        // 20261031 ZJH 装不上：退出码 6
        if (!loadOne(opt.strSolution)) { out << "solution load failed: " << strErr << "\n"; out.flush(); shutdownFoundation(); return 6; }
    } else if (QFile::exists(Solution::defaultPath())) {  // 20261031 ZJH 没指定但有缺省方案
        // 20261031 ZJH 装不上：退出码 6
        if (!loadOne(Solution::defaultPath())) { out << "solution load failed: " << strErr << "\n"; out.flush(); shutdownFoundation(); return 6; }
    } else {  // 20261031 ZJH 都没有：跑内建空方案
        solution = Solution::makeEmpty(QStringLiteral("空方案"));  // 20261031 ZJH 空方案不起工位
    }
    // 20260922 ZJH 告警不拦运行，但要打出来——无头常被拿来做验收，「某节点跑的是缺省参数」
    // 这件事必须出现在验收日志里，不能只在界面上提示
    for (const QString& strWarn : lstRecipeWarn) out << "recipe warn: " << strWarn << "\n";
    // 20260927 ZJH ②：装载后引用体检，不拦开机，只留痕——无头常被拿来做验收，stdout 与日志各一份（同 recipe warn 的先例）
    for (const StationDef& st : solution.stations) {
        for (const QString& strLine : refIssueLogLines(st.strName, st.flow, registry)) {  // 20261031 ZJH 每条引用问题各打一行
            out << "refcheck warn: " << strLine << "\n";  // 20261031 ZJH 标准输出一份
            QZ_LOGW("引用体检", strLine);                     // 20261031 ZJH 日志一份
        }
    }
    out << "solution=" << solution.strName << " stations=" << solution.stations.size() << "\n";  // 20261031 ZJH 方案名与工位数
    for (const StationDef& def : solution.stations) {  // 20261031 ZJH 每个工位打一行
        out << "station " << def.strName << " trigger=" << triggerModeName(def.trigger) << " nodes=" << def.flow.nodes.size() << "\n";  // 20261031 ZJH 工位名、触发方式、节点数
    }
    if (solution.stations.isEmpty()) {   // 20260903 ZJH 空方案：什么都不用起，跑通即成功
        out << "records=0 target=" << opt.nFrames << "\n" << "result=ok\n";  // 20261031 ZJH 零条记录也算成功
        out.flush();                     // 20261031 ZJH 冲出缓冲
        shutdownFoundation();            // 20261031 ZJH 停底座
        return 0;                        // 20261031 ZJH 退出码 0
    }

    SimCameraConfig camTemplate;         // 20261031 ZJH 模拟相机模板，按命令行参数填
    camTemplate.nWidth = opt.nWidth; camTemplate.nHeight = opt.nHeight; camTemplate.dFps = opt.dFps;  // 20261031 ZJH 图宽、图高、帧率
    camTemplate.nPoolBlocks = kDefaultFrameQueueCapacity * 2 + 4;   // 20260903 ZJH 一台相机可能喂多条队列
    // 20260927 ZJH ① 起落盘出口（起不来不拦运行，打一行说清原因）；从这里往下每条退出路径都先停出口再关日志
    if (persist.start()) {
        out << "persist: dataRoot=" << persist.status().strDataRoot << "\n";  // 20261031 ZJH 起来了：打出数据根目录
    } else {  // 20261031 ZJH 没起来
        out << "persist: inactive (" << persist.status().strInactiveWhy << ")\n";  // 20261031 ZJH 打出没起来的原因
    }
    // 20261010 ZJH Q1 装配：虚拟场景在装配器开相机之前画好参考图与首帧
    if (!asmAsm.prepare(solution, &strErr)) { out << "assembly prepare failed: " << strErr << "\n"; out.flush(); persist.stop(); shutdownFoundation(); return 4; }
    // 20261031 ZJH 方案装配失败：停出口、停底座，退出码 4
    if (!assembler.build(solution, camTemplate, &strErr)) { out << "assemble failed: " << strErr << "\n"; out.flush(); persist.stop(); shutdownFoundation(); return 4; }
    // 20260903 ZJH 终审 I4：无头模式没有属性表，这一跳挂上去也不会有人触发；照样调，是为了让两条路径（界面与无头）
    // 的装配步骤逐字一致——以后谁改其中一条，另一条的差异一眼可见，不会出现「只在界面里才接得上的链」
    assembler.bindSolution(solution);
    // 20260914 ZJH HC7：主从接线，与界面那条路**逐字同款**（理由见上一句注释：两条路径的装配步骤
    // 要一致，谁改其中一条另一条的差异才一眼可见）。方案没有 link 段时它什么都不建、直接成功
    LinkAssembler linkAsm;
    // 20261031 ZJH 主从接线失败：退出码 4
    if (!linkAsm.build(solution, assembler, &strErr)) { out << "link failed: " << strErr << "\n"; out.flush(); persist.stop(); shutdownFoundation(); return 4; }
    // 20261006 ZJH BV 对位 P1-4D：对位接线，与界面那条路逐字同款（装配器 build 之后、链路之后；方案没有 align 段时什么都不建）。
    // 声明在装配器与 linkAsm 之后：函数返回时它先析构（停引擎、摘掉挂在装配器上的拆工位钩子）
    // 20261007 ZJH P2 收口 M2（D-213）：PLC 的 FPEP / FPCP 同步定位模板——无头没有界面线程，方案只有这里会写：监听在引擎线程上直接改节点参数
    //（热更新到位置工位）、交回带应用探针的回执，引擎等它应用到节点再回复 PLC。修前无头不接监听，模板不跟着清 / 拷（D-142 订正）。
    // 同步器声明在对位接线**之前**：逆序析构时对位接线先停引擎，之后再没有监听调它；它要的运行数据经指针间接取（构造时对位接线还没建）
    AlignAssembler* pAlignAsm = nullptr;   // 20261007 ZJH 对位接线（下一行之后才有）
    // 20261031 ZJH 品种动作同步器：方案、注册表、装配器，运行数据经指针现取
    AlignProductOpSyncer productOps(solution, registry, assembler, [&pAlignAsm](const QString& strWs) { return pAlignAsm ? pAlignAsm->store(strWs) : nullptr; });
    AlignAssembler alignAsm;               // 20261031 ZJH 对位接线
    pAlignAsm = &alignAsm;                 // 20261007 ZJH 接上
    alignAsm.setProductOpListener([&productOps](const QString& strWs, const quartz::align::AlignProductOpEvent& ev) { productOps.apply(strWs, ev); });   // 20261007 ZJH 引擎线程上同步并交回执
    // 20261031 ZJH 对位接线失败：退出码 4
    if (!alignAsm.build(solution, assembler, &strErr)) { out << "align failed: " << strErr << "\n"; out.flush(); persist.stop(); shutdownFoundation(); return 4; }
    if (alignAsm.isActive()) out << "align: workstations=" << alignAsm.workstationNames().join(QLatin1Char(',')) << "\n";  // 20261031 ZJH 有对位工位才打出工位名
    // 20261006 ZJH 位置工位只许对位引擎驱动（同界面）：主从件号源也驱动它就装配期失败
    for (const QString& strSt : alignAsm.positionStations()) {
        if (linkAsm.drivesStation(strSt)) { alignAsm.discard(); out << "align failed: station " << strSt << " is also driven by the part source\n"; out.flush(); persist.stop(); shutdownFoundation(); return 4; }   // 20261006 ZJH 评审 F2：作废已装好的对位（同界面）
    }
    // 20261010 ZJH Q1 装配：装配工位接线排在对位之后（同界面）
    if (!asmAsm.build(solution, assembler, &strErr)) { out << "assembly failed: " << strErr << "\n"; out.flush(); persist.stop(); shutdownFoundation(); return 4; }
    if (asmAsm.isActive()) out << "assembly: stations=" << asmAsm.stations().join(QLatin1Char(',')) << "\n";  // 20261031 ZJH 有装配工位才打出工位名
    if (linkAsm.isActive()) {  // 20261031 ZJH 有主从链路：记录既汇总也交给链路
        assembler.setPublisher([&tally, &linkAsm](const RunRecord& rec) { tally.add(rec); linkAsm.onRecord(rec); });  // 20261031 ZJH 发布回调在工位线程上跑
    } else {                   // 20261031 ZJH 单机
        assembler.setPublisher([&tally](const RunRecord& rec) { tally.add(rec); });  // 20261031 ZJH 只汇总
    }
    // 20260914 ZJH 链路先起、工位后起：链路起来只是开始连（连不上就退避重试，不阻塞），
    // 而工位一起来就可能出结果——那时链路已经在了，第一条结果就不会白白进失联缓冲
    if (!linkAsm.start(&strErr)) { out << "link start failed: " << strErr << "\n"; out.flush(); persist.stop(); shutdownFoundation(); return 4; }
    // 20261031 ZJH 起工位失败：退出码 4
    if (!assembler.startAll(&strErr)) { out << "start failed: " << strErr << "\n"; out.flush(); persist.stop(); shutdownFoundation(); return 4; }
    // 20261010 ZJH Q1 装配：工位起来之后起 PLC 命令字轮询
    if (!asmAsm.start(&strErr)) { out << "assembly start failed: " << strErr << "\n"; out.flush(); assembler.stopAll(); persist.stop(); shutdownFoundation(); return 4; }
    // 20261006 ZJH BV 对位 P1-4D：引擎最后起（同界面）；起不来整条回滚、退出码 4
    if (!alignAsm.start(&strErr)) {
        out << "align start failed: " << strErr << "\n";  // 20261031 ZJH 打出原因
        out.flush();  // 20261031 ZJH 冲出缓冲
        assembler.stopAll();  // 20261031 ZJH 停已起的工位
        linkAsm.stop();       // 20261031 ZJH 停链路
        persist.stop();       // 20261031 ZJH 停落盘出口
        shutdownFoundation();  // 20261031 ZJH 停底座
        return 4;              // 20261031 ZJH 退出码 4
    }

    // 20260905 ZJH S2-b Task 5：station/node 两行的打印口径两条路径（按帧数收敛 / soak 连跑）完全一样，抽成
    // 一个局部 lambda 共用——避免以后谁改了统计口径，两条路径不小心改出两份不同的答案。裸引用捕获 assembler/
    // tally/out：三者的生命周期都比这个 lambda 的最后一次调用长（lambda 只在 run() 返回之前用到），安全
    auto printStationBlock = [&]() {
        for (const QString& strStation : assembler.stationNames()) {  // 20261031 ZJH 逐个工位打统计
            StationRunner* pRunner = assembler.runner(strStation);    // 20261031 ZJH 工位执行器
            const StationStats st = pRunner->stats();                 // 20261031 ZJH 工位自己的统计
            const QueueStats qs = pRunner->queue().stats();           // 20261031 ZJH 工位队列的统计
            // 20260903 ZJH Ruling 14：下面这些数字直接问 StationRunner::stats()/队列自己的统计，不经过 Tally 的封顶——
            // 主线程判定 records 达标到真正调 stopAll() 让工位停下来之间工位还在跑，runs=/pushed=/popped= 等可能比 target 大，是预期行为
            // 20260903 ZJH pass= 是判定口径（rec.bOk），ok= 是引擎口径
            out << "station " << strStation << " runs=" << st.nRuns << " ok=" << st.nOk << " pass=" << st.nPass << " notOk=" << st.nNotOk << " aborted=" << st.nAborted
                << " timeouts=" << st.nTimeouts << " avgUs=" << st.nAvgUs
                // 20260913 ZJH HC1-T3：均值之外把长尾也打出来。7×24 的「不降速」判据看的是 p99 与 max，
                // 不是 avg——均值对「偶尔一帧 300 ms」几乎无感，而产线节拍是被最慢那一帧决定的
                << " p50Ms=" << QString::number(st.nP50Us / 1000.0, 'f', 1)
                << " p95Ms=" << QString::number(st.nP95Us / 1000.0, 'f', 1)
                << " p99Ms=" << QString::number(st.nP99Us / 1000.0, 'f', 1)
                << " maxMs=" << QString::number(st.nMaxUs / 1000.0, 'f', 1)
                << " pushed=" << qs.nPushed << " popped=" << qs.nPopped
                << " dropped=" << qs.nDropped << " expired=" << qs.nExpired << " peak=" << qs.nPeak << "\n";
            QMutexLocker locker(&tally.mutex);  // 20261031 ZJH 读节点汇总前加锁
            for (const auto& [strNode, accUs] : tally.mapNode[strStation]) {  // 20261031 ZJH 每个节点一行
                // 20260928 ZJH ④：行尾加 skipped=（不适用的件数；⑤b 起连「没有可测」一起数）。scripts/check_node_health.ps1 的正则同步改过，
                // 而且一行都解析不到时判 FAIL（原来会落到 PASS——行格式一变闸门就静默失效）
                out << "node " << strStation << "/" << strNode << " avgUs=" << accUs.mean() << " notOk=" << tally.mapNodeNotOk[strStation][strNode]
                    << " skipped=" << tally.mapNodeSkipped[strStation][strNode] << "\n";
            }
        }
    };

    if (opt.nSoakMinutes > 0) {  // 20261031 ZJH 给了 --soak：按分钟数连跑
        // 20260905 ZJH S2-b Task 5：soak 连跑——不看 nFrames，按分钟数跑到点。主循环每 1 s 醒一次：替 Software
        // 工位戳一次软触发（沿用下面帧循环同款「遍历 stationNames() 找 Software 工位」的做法，只是节拍固定 1 秒），
        // 采一次 collectStats() 把各队列 nLastAgeUs 的最大值滚动进「本窗口最大帧龄」；每凑够 10 s 落一条
        // SoakSample、打一行摘要并立即 flush——长跑要能实时盯着看，不能等进程退出才把缓冲区冲出来
        QVector<SoakSample> vecSamples;
        const qint64 nStartUs = nowUs();                      // 20261031 ZJH 开始时刻（微秒）
        const qint64 nEndUs = nStartUs + static_cast<qint64>(opt.nSoakMinutes) * 60 * 1'000'000LL;  // 20261031 ZJH 到点时刻（微秒）
        qint64 nNextSampleUs = nStartUs + 10 * 1'000'000LL;   // 20260905 ZJH 第一条样本落在 t=10s
        qint64 nWindowMaxAgeUs = 0;                            // 本 10 s 窗口内看到的 nLastAgeUs 滚动最大值
        // 20260913 ZJH HC1-T3：私有提交原来只进打印行、不进 SoakSample；run_bench.ps1 的收敛判据读的就是这一列。
        // 20261021 ZJH HC13-P4（评审 B-m10）：现在也进 SoakSample、判据⑤改看它（见下面采样处），上面「判据一字没改」那句作废
        quint64 nPrivateBytes = 0;
        quint64 nFramesAtWindowStart = 0;                      // 算本窗口 fps 用：本窗口末帧数 - 上一条样本时的帧数
        bool bFirstWindow = true;                              // 第一条样本没有"上一条"可减，fps 打 0 而不是瞎猜
        while (true) {               // 20261031 ZJH 每 1 s 一轮，直到分钟数到点
            linkAsm.tick(nowUs());   // 20260914 ZJH HC7：件号汇总的超时靠这一拍推进（链路自己有线程）
            for (const QString& strStation : assembler.stationNames()) {  // 20261031 ZJH 逐个工位看要不要替它戳软触发
                StationRunner* pRunner = assembler.runner(strStation);    // 20261031 ZJH 工位执行器
                // 20260914 ZJH HC8：件号源在驱动的工位这里就别再触发了——两边同时驱动的话
                // 那一站每轮跑两次，其中一次件号为 0 而汇总对 0 的约定是「未知」，那一条整条被扔掉
                // 20261006 ZJH BV 对位 P1-4D：对位位置工位由对位引擎按 PLC 指令驱动，这里不替它触发（同时驱动会抢等帧位，引擎的请求上不了膛）
                if (pRunner && pRunner->def().trigger == TriggerMode::Software
                    && !linkAsm.drivesStation(strStation) && !alignAsm.usesStation(strStation)) pRunner->softTrigger();
            }
            const RuntimeStats rs = assembler.collectStats();  // 20261031 ZJH 本轮采一次运行统计
            for (const auto& kv : rs.queues) {                 // 20261031 ZJH 各队列的最近帧龄取最大
                if (kv.second.nLastAgeUs > nWindowMaxAgeUs) nWindowMaxAgeUs = kv.second.nLastAgeUs;  // 20261031 ZJH 滚动进本窗口最大帧龄
            }
            const qint64 nNowUs2 = nowUs();                    // 20261031 ZJH 此刻（微秒）
            if (nNowUs2 >= nNextSampleUs) {                    // 20261031 ZJH 到了下一条样本的时刻
                // 20260905 ZJH 帧/丢包/池借不到按相机求和；池峰值取各相机峰值里的最大值（不是求和——峰值是
                // "某一时刻用了多少块"，加起来没有物理意义）；队列丢弃=各工位 nDropped+nExpired 之和，峰值同理取 max
                quint64 nFramesTotal = 0, nLostTotal = 0, nPoolFailedTotal = 0, nPoolUsedTotal = 0;
                quint64 nSpscTotal = 0;   // 20261021 ZJH HC13-P4：采集队列满丢的（判据②的分子）
                int nPoolPeak = 0;        // 20261031 ZJH 各相机池峰值里的最大
                for (const CameraStats& cs : rs.cameras) {  // 20261031 ZJH 逐台相机累加
                    nFramesTotal     += cs.nFrames;         // 20261031 ZJH 收到的帧数
                    nLostTotal       += cs.nLostPacket;     // 20261031 ZJH 丢包数
                    nPoolFailedTotal += cs.pool.nFailed;    // 20261031 ZJH 池借不到的次数
                    nPoolUsedTotal   += static_cast<quint64>(cs.pool.nUsed);  // 20261031 ZJH 此刻在用的池块数
                    nSpscTotal       += cs.nSpscDropped;   // 20261021 ZJH HC13-P4
                    if (cs.pool.nPeakUsed > nPoolPeak) nPoolPeak = cs.pool.nPeakUsed;  // 20261031 ZJH 取最大的池峰值
                }
                // 20260905 ZJH S2-b 终审修复波（I5）：nQueueExpiredTotal 单独存一份「全部工位累计 nExpired」（不含
                // nDropped），供 SoakSample.nQueueExpired（判据④过期帧占比用）；nQueueDroppedTotal 仍是
                // dropped+expired 之和，不受影响，判据③照旧
                quint64 nQueueDroppedTotal = 0, nQueueExpiredTotal = 0, nQueueDepthTotal = 0;
                int nQueuePeak = 0;  // 20261031 ZJH 各工位队列峰值里的最大
                for (const auto& kv : rs.queues) {  // 20261031 ZJH 逐个工位队列累加
                    const QueueStats& qs = kv.second;  // 20261031 ZJH 这条队列的统计
                    nQueueDroppedTotal += qs.nDropped + qs.nExpired;  // 20261031 ZJH 丢弃与过期都算进丢弃
                    nQueueExpiredTotal += qs.nExpired;                // 20261031 ZJH 过期单独再算一份
                    if (qs.nPeak > nQueuePeak) nQueuePeak = qs.nPeak;  // 20261031 ZJH 取最大的队列峰值
                    // 20260905 ZJH 队列没有现成的"当前深度"统计量：BoundedQueue 的恒等式是「推入 = 取出 + 丢弃 +
                    // 过期 + 在队」（见 BoundedQueue.h push/pop 实现注释），反解出在队数；只用于这一行诊断打印，
                    // 不进 SoakSample（判据不需要瞬时深度，只需要累计丢弃）
                    const quint64 nOut = qs.nPopped + qs.nDropped + qs.nExpired;
                    nQueueDepthTotal += (qs.nPushed > nOut) ? (qs.nPushed - nOut) : quint64{0};  // 20261031 ZJH 推入多于出队才有在队数，否则按 0
                }

                SoakSample s;  // 20261031 ZJH 这 10 s 的一条样本
                s.nTsMs           = (nNowUs2 - nStartUs) / 1000;  // 20261031 ZJH 距开始的毫秒数
                s.nFrames          = nFramesTotal;                // 20261031 ZJH 累计帧数
                s.nLostPacket      = nLostTotal;                  // 20261031 ZJH 累计丢包
                s.nPoolFailed      = nPoolFailedTotal;            // 20261031 ZJH 累计池借不到
                s.nPoolPeak        = nPoolPeak;                   // 20261031 ZJH 池峰值
                s.nQueueDropped    = nQueueDroppedTotal;   // 20261031 ZJH 队列丢弃与过期之和
                s.nQueueExpired    = nQueueExpiredTotal;   // 20260905 ZJH S2-b 终审修复波（I5）：判据④过期帧占比用
                s.nQueuePeak       = nQueuePeak;           // 20261031 ZJH 队列峰值
                s.nMaxAgeUs        = nWindowMaxAgeUs;      // 20261031 ZJH 本窗口最大帧龄
                s.nWatchdogAlarms  = nAlarms.load();       // 20261031 ZJH 到此为止的看门狗报警次数
                // 20260913 ZJH HC1-T3：改走底座的 ProcMemory。判泄漏看**私有提交**而不是工作集——工作集
                // 会被系统在内存紧张时回收，长跑时看着像「内存自己回落了」，其实一分一毫都没释放。
                // nRssBytes 仍填工作集（soakVerdict 的六条判据口径不变，不动判据），私有提交只多打一列
                const foundation::ProcMemoryInfo mem = foundation::procMemory();
                s.nRssBytes = mem.nWorkingSetBytes;   // 采不到时 bValid 为假、字段为 0，与原行为一致
                nPrivateBytes = mem.nPrivateBytes;    // 20261031 ZJH 打印用的私有提交字节数
                s.nPrivateBytes = mem.nPrivateBytes;  // 20261021 ZJH HC13-P4（设计 R4-1）：判据⑤改看私有提交（上面 HC1-T3 那句「不动判据」到此作废）
                s.nSpscDropped = nSpscTotal;          // 20261021 ZJH HC13-P4：判据②算上采集队列满丢的
                const QDir crashDir(Paths::logs() + QStringLiteral("/crash"));  // 20261031 ZJH 崩溃转储目录，数子目录个数
                // 20260905 ZJH entryList().size() 在 Qt6 下是 qsizetype（64 位），nCrashDirs 是 int：显式收窄，
                // 否则 /W4 报 C4267——目录数不可能接近 2^31，收窄没有实际风险（同 SoakVerdict.cpp 里 n 的处理手法）
                s.nCrashDirs = static_cast<int>(crashDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot).size());

                // 20260905 ZJH fps = 本窗口帧数增量 / 10s；第一条样本没有前值可减，打 0 避免拿总帧数硬除出虚高的第一行
                const double dFpsWindow = bFirstWindow ? 0.0 : static_cast<double>(nFramesTotal - nFramesAtWindowStart) / 10.0;
                // 20260905 ZJH S2-b 终审修复波（I5）：soak 行追加 expired=<n>——判据④现在也看过期帧占比，长跑时要能
                // 实时盯着这个数走，不能只在跑完之后的六行总表里才第一次看到
                out << "soak t=" << (s.nTsMs / 1000) << " frames=" << s.nFrames << " fps=" << QString::number(dFpsWindow, 'f', 1)
                    << " lost=" << s.nLostPacket << " pool=" << nPoolUsedTotal << "/" << s.nPoolPeak << "/" << s.nPoolFailed
                    << " spsc=" << s.nSpscDropped   // 20261021 ZJH HC13-P4：采集队列满丢的（判据②）
                    << " q=" << nQueueDepthTotal << "/" << s.nQueuePeak << "/" << s.nQueueDropped << " expired=" << s.nQueueExpired
                    << " maxAgeMs=" << (s.nMaxAgeUs / 1000) << " rssMB=" << (s.nRssBytes / 1000000)
                    << " privMB=" << (nPrivateBytes / 1000000)   // 20260913 ZJH HC1-T3：判泄漏看这一列
                    << " wdAlarms=" << s.nWatchdogAlarms << "\n";
                out.flush();   // 20260905 ZJH 每条采样都 flush：长跑要能实时看，不能攒到进程退出才一次性冲出来

                vecSamples.push_back(s);                   // 20261031 ZJH 收下这条样本
                nFramesAtWindowStart = nFramesTotal;       // 20261031 ZJH 下一窗口的起点帧数
                bFirstWindow = false;                      // 20261031 ZJH 之后的样本都有前值可减
                nWindowMaxAgeUs = 0;                       // 滚动窗口：下一个 10 s 重新累计
                nNextSampleUs += 10 * 1'000'000LL;         // 20261031 ZJH 下一条样本的时刻
            }
            if (nNowUs2 > nEndUs) break;   // 20260905 ZJH 放在出样之后判断：分钟数到点的那一刻仍先把最后一条样本落好，不掐头去尾
            QThread::msleep(1000);         // 20261031 ZJH 每轮睡 1 s
        }
        alignAsm.stop(true);   // 20261006 ZJH BV 对位 P1-4D：引擎最先停，写一次「软件退出」（通道此刻还在）
        // 20261019 ZJH Q13f 评审 A-M4 / B-M3：无头主机的 tick 也会对账带起从机——退出时停链路之前同样给在线的从机发 Stop、等应答（同界面）
        linkAsm.sendControlToSlaves(QStringLiteral("Stop"), 300);
        linkAsm.stop();   // 20261031 ZJH 停链路
        assembler.stopAll();  // 20261031 ZJH 停全部工位
        persist.stop();   // 20260927 ZJH ① 工位停了再停出口

        printStationBlock();  // 20261031 ZJH 打出各工位与节点的统计
        const SoakVerdict verdict = soakVerdict(vecSamples, 500000);   // 20260905 ZJH 帧龄上限缺省 500 ms，与 recipes/default.json 的 queue.maxAgeMs 一致
        out << verdict.strSummary << "\n";  // 20261031 ZJH 六条判据的结论摘要
        out << "watchdogAlarms=" << nAlarms.load() << "\n";            // 20261031 ZJH 看门狗报警次数
        out << "log dropped=" << Logger::instance().droppedCount() << "\n";  // 20261031 ZJH 日志因队列满丢掉的条数
        out << "result=" << (verdict.bPass ? "pass" : "fail") << "\n";       // 20261031 ZJH 通过与否
        out.flush();  // 20261031 ZJH 冲出缓冲
        QZ_LOGI("Headless", QStringLiteral("soak done samples=%1 result=%2").arg(vecSamples.size()).arg(verdict.bPass ? QStringLiteral("pass") : QStringLiteral("fail")));  // 20261031 ZJH 日志里记一笔结论
        // 20260905 ZJH 与本函数原有结尾同一纪律（见下方非 soak 路径的同款注释）：退出前先清看门狗回调，抢在
        // shutdownFoundation() 内部真正 stop() 巡检线程之前
        Watchdog::instance().setCallback(nullptr);
        shutdownFoundation();  // 20261031 ZJH 停底座
        return verdict.bPass ? 0 : 7;  // 20261031 ZJH 通过 0，不通过 7
    }

    // 20260903 ZJH 软触发工位没有别人戳它，无头模式按帧率替它戳；其它模式等记录累计到目标
    const qint64 nDeadlineUs = nowUs() + static_cast<qint64>(opt.nFrames / opt.dFps * 1000.0 + 5000.0) * 1000;
    // 20261031 ZJH 软触发周期（毫秒），最少 1
    const int nPeriodMs = static_cast<int>(1000.0 / opt.dFps + 0.5) < 1 ? 1 : static_cast<int>(1000.0 / opt.dFps + 0.5);
    bool bTimeout = false;  // 20261031 ZJH 有没有等超时
    while (true) {          // 20261031 ZJH 每轮戳一次软触发，直到条数够或超时
        { QMutexLocker locker(&tally.mutex); if (tally.nRecords >= tally.nTarget) break; }  // 20261031 ZJH 条数够了就收
        if (nowUs() > nDeadlineUs) { bTimeout = true; break; }  // 20261031 ZJH 超时也收，退出码 3
        linkAsm.tick(nowUs());   // 20260914 ZJH HC7：同上，两条无头路径都要喂这一拍
        for (const QString& strStation : assembler.stationNames()) {                        // 20261031 ZJH 逐个工位看要不要替它戳软触发
            StationRunner* pRunner = assembler.runner(strStation);  // 20261031 ZJH 工位执行器
            // 20260914 ZJH HC8：件号源在驱动的工位这里就别再触发了——两边同时驱动的话
            // 那一站每轮跑两次，其中一次件号为 0 而汇总对 0 的约定是「未知」，那一条整条被扔掉
            // 20261006 ZJH BV 对位 P1-4D：对位位置工位同理（由对位引擎驱动）
            if (pRunner && pRunner->def().trigger == TriggerMode::Software
                && !linkAsm.drivesStation(strStation) && !alignAsm.usesStation(strStation)) pRunner->softTrigger();
        }
        QThread::msleep(static_cast<unsigned long>(nPeriodMs));  // 20261031 ZJH 按帧率周期睡
    }
    alignAsm.stop(true);   // 20261006 ZJH BV 对位 P1-4D：引擎最先停，写一次「软件退出」（通道此刻还在）
    linkAsm.sendControlToSlaves(QStringLiteral("Stop"), 300);   // 20261019 ZJH Q13f 评审 A-M4 / B-M3：停链路之前给在线的从机发 Stop（同上）
    linkAsm.stop();   // 20261031 ZJH 停链路
    assembler.stopAll();   // 20261031 ZJH 停全部工位
    persist.stop();   // 20260927 ZJH ① 工位停了再停出口

    quint64 nRecords = 0;  // 20261031 ZJH 实际计入的记录条数
    { QMutexLocker locker(&tally.mutex); nRecords = tally.nRecords; }     // 20261031 ZJH 加锁读
    out << "records=" << nRecords << " target=" << opt.nFrames << "\n";   // 20260903 ZJH Ruling 14：Tally::add() 在 nTarget 处封顶过，这行绝不会比 target 大
    printStationBlock();   // 20260905 ZJH S2-b Task 5：station/node 两行的打印逻辑挪进了共用 lambda，见其定义处注释
    out << "watchdogAlarms=" << nAlarms.load() << "\n";   // 20260905 ZJH S2-b Task 3：soak 判据，见 run() 顶部 nAlarms 注释
    {
        // 20260927 ZJH ① 落盘小结：无头常被拿来做验收，存了几行、几张图、有没有被拒 / 失败要进 stdout
        const PersistStatus ps = persist.status();
        // 20261031 ZJH 存了几行、写了几张图、被拒与失败、丢了几行
        out << "persist rows=" << ps.nRowsSubmitted << " images=" << ps.nImagesWritten << " rejected=" << (ps.nImagesRejected + ps.nImagesGated)
            << " failed=" << ps.nImagesFailed << " rowsLost=" << (ps.nRowsFailed + ps.nRowsCommitLost + ps.nRowsRejected) << "\n";
    }
    out << "log dropped=" << Logger::instance().droppedCount() << "\n";  // 20261031 ZJH 日志因队列满丢掉的条数
    out << "result=" << (bTimeout ? "timeout" : "ok") << "\n";           // 20261031 ZJH 结论：超时或成功
    out.flush();  // 20261031 ZJH 冲出缓冲
    QZ_LOGI("Headless", QStringLiteral("done records=%1 result=%2").arg(nRecords).arg(bTimeout ? QStringLiteral("timeout") : QStringLiteral("ok")));  // 20261031 ZJH 日志里记一笔结论
    // 20260905 ZJH S2-b Task 3：与 main.cpp 同一纪律（见其退出段注释）——退出前先清回调，抢在 shutdownFoundation()
    // 内部真正 stop() 巡检线程之前，不依赖"这几行离得近"这种脆弱假设
    Watchdog::instance().setCallback(nullptr);
    shutdownFoundation();  // 20261031 ZJH 停底座
    return bTimeout ? 3 : 0;  // 20261031 ZJH 超时 3，否则 0
}

}
