// 20260903 ZJH 入口（10应用 README）：崩溃守卫先装，再校验 abi 指纹，再起日志，再读配置。无头与界面用不同的
// application 类，所以造对象之前先扫一眼 argv 决定造哪个；界面路径在 Task 7 填运行画面窗口（S1-b 落地时的类名
// 已在 U1-a Task 4 改成 RunWindow，见 src/09界面/运行画面/RunWindow.h 类头注释）
#include "AlarmBridge.h"   // 20260905 ZJH S2-b Task 3：看门狗/相机链路告警投递主线程的桥
#include "CameraPluginHost.h"   // 20260904 ZJH Task 6：相机插件宿主，扫 plugins/cameras 目录、按品牌登记函数表
#include "CommandLine.h"
#include "CrashGuard.h"
#include "DisplayThrottle.h"
#include "Foundation.h"
#include "HalconEngine.h"
#include "HeadlessRunner.h"
#include "Logger.h"
#include "Paths.h"
#include "PluginHost.h"
#include "RunWindow.h"
#include "SignalBridge.h"
#include "Solution.h"
#include "SolutionAssembler.h"
#include "Theme.h"   // 20260907 ZJH U1-a Task 4：QApplication 造好后立刻 Theme::instance().applyFromSettings()
#include "ToolPluginAbi.h"
#include "ToolRegistry.h"
#include "Watchdog.h"
#include <QApplication>
#include <QCoreApplication>
#include <QFile>
#include <QMessageBox>
#include <QTextStream>
#include <cstdio>
#include <cstring>

namespace {

// 20260903 ZJH 装着的 quartz_abi.dll 与本 exe 是不是同一套编译环境（终审 I5）。空串 = 合格。
// 指纹只校验插件是不够的：abi 自己被换成旧版或 Release 版时导出符号照样解析得到，结构布局却已经变了，
// 谁都不报错，直接静默 UB。makeFingerprint 是 inline，在本编译单元展开拿到的是 exe 的宏值；
// abiSelfFingerprint 编在 DLL 里，拿到的是那个 .dll 文件的宏值——两边一比就现形
QString abiFingerprintDiff() {
    return quartz::abi::fingerprintDiff(quartz::abi::makeFingerprint("host", quartz::foundation::versionString()),
                                        quartz::abi::abiSelfFingerprint());
}

// 20260903 ZJH 终审 M3：崩溃遗言里的「崩的时候在跑什么」。contextProvider 在崩溃处理器里执行——那时进程状态
// 可能已经损坏、堆锁可能正被别的线程持着——所以处理器里只准读一个早就写好的静态串（QString 的拷贝只是原子加
// 引用计数，不分配内存），绝不能在那里拼字符串或去访问方案对象。这个串由主线程在方案定下来之后、任何工位线程
// 存在之前写一次，之后只读；原来写死的 "gui, empty solution" 是 S0-b2 的遗言文案，正好抹掉最有用的那条信息
QString s_strCrashContext = QStringLiteral("gui, 方案未加载");

}

int main(int argc, char* argv[]) {
    // 20260903 ZJH 只为「造 QCoreApplication 还是 QApplication」这一个决定而扫 argv：这一步必须发生在
    // application 对象存在之前，所以还用不上 QCoreApplication::arguments()。真正的解析在下面用 arguments() 做（终审 M9），
    // 那份才认 Qt 的原生宽字符命令行，中文路径的 --root 不会被本机 ANSI 代码页毁掉
    bool bHeadless = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--headless") == 0) { bHeadless = true; break; }
    }
    if (bHeadless) {
        QCoreApplication app(argc, argv);
        QTextStream out(stdout);
        const quartz::app::CommandLineOptions opt = quartz::app::parseCommandLine(QCoreApplication::arguments());
        if (!opt.bValid) { out << "usage error: " << opt.strError << "\n"; out.flush(); return 1; }
        // 20260905 ZJH S2-b Task 5：追加 opt.nSoakMinutes——聚合初始化按 HeadlessOptions 成员声明顺序位置对应，
        // 新字段加在结构体末尾，这里的实参列表也补在末尾，两边顺序必须一起改，见 HeadlessRunner.h 的字段顺序
        return quartz::app::HeadlessRunner::run({opt.nFrames, opt.dFps, opt.nWidth, opt.nHeight, opt.strRoot, opt.strSolution, opt.nSoakMinutes}, out);
    }
    QApplication app(argc, argv);
    // 20260907 ZJH U1-a Task 4：QApplication 之后、任何窗口之前——包括下面 opt.bValid 失败时弹的第一个
    // QMessageBox::critical。主题只影响 QSS/QPalette，不依赖 Paths/Logger/CrashGuard 任何一步，早到这里
    // 调没有先决条件；缺省 Dark（QSettings 键不存在或值非法时的兜底，Theme::applyFromSettings 内部处理）
    quartz::ui::Theme::instance().applyFromSettings();
    const quartz::app::CommandLineOptions opt = quartz::app::parseCommandLine(QCoreApplication::arguments());
    if (!opt.bValid) { QMessageBox::critical(nullptr, QStringLiteral("Quartz"), QStringLiteral("参数错误：%1").arg(opt.strError)); return 1; }
    using namespace quartz::foundation;
    Paths::setRoot(opt.strRoot);
    QString strErr;
    Paths::ensureDir(Paths::logs(), &strErr);
    // 20260903 ZJH 与无头模式同一顺序：崩溃守卫 → abi 指纹 → 日志 → 看门狗 → HALCON 自检 → 插件
    CrashGuardConfig crashCfg;
    crashCfg.strCrashDir = Paths::logs() + QStringLiteral("/crash");
    crashCfg.contextProvider = [] { return s_strCrashContext; };   // 20260903 ZJH 终审 M3：只读已写好的静态串，见定义处
    CrashGuard::install(crashCfg, &strErr);
    // 20260903 ZJH 紧挨着崩溃守卫之后（终审 I5）：守卫先装好，这一步万一自己崩了也留得下 dump；
    // 而它必须排在日志与 HALCON 之前——abi 都对不上时，后面每一次跨边界调用都是在赌运气
    const QString strAbiDiff = abiFingerprintDiff();
    if (!strAbiDiff.isEmpty()) {
        QMessageBox::critical(nullptr, QStringLiteral("Quartz"), QStringLiteral("abi fingerprint mismatch: %1").arg(strAbiDiff));
        return 5;
    }
    LoggerConfig logCfg;
    logCfg.strDir = Paths::logs();
    Logger::instance().start(logCfg, &strErr);
    Watchdog::instance().start(500);
    if (!quartz::vision::HalconEngine::init(&strErr)) {
        QMessageBox::critical(nullptr, QStringLiteral("Quartz"), QStringLiteral("HALCON 自检失败：%1").arg(strErr));
        shutdownFoundation();
        return 2;
    }
    quartz::vision::ToolRegistry registry;
    quartz::vision::PluginHost host;
    host.loadAll(Paths::pluginsTools(), registry);
    // 20260904 ZJH Task 6：相机插件宿主，扫 plugins/cameras 目录、按品牌登记函数表；每条 record 写一行日志，
    // 加载成功 Info、失败 Warn 带原因——现场部署相机插件出问题时不用现场加断点，日志文件里就能看到是哪个 DLL、
    // 为什么没生效（CameraPluginHost::loadAll 本身的返回值只是个数，看不出具体是谁失败）
    quartz::vision::CameraPluginHost camHost;
    camHost.loadAll(Paths::pluginsCameras());
    for (const quartz::vision::CameraPluginRecord& rec : camHost.records()) {
        if (rec.bLoaded) QZ_LOGI("main", QStringLiteral("相机插件 %1 已加载：品牌=%2 版本=%3").arg(rec.strFile, rec.strBrand, rec.strVersion));
        else             QZ_LOGW("main", QStringLiteral("相机插件 %1 未加载：%2").arg(rec.strFile, rec.strReason));
    }
    // 20260903 ZJH 声明顺序即生命周期契约（终审 I2/I4 + 定向复审）：camHost → 桥、节流器 → 装配器 → 方案 → 窗口；
    // 逆序析构正好反过来——窗口先死，然后是方案（它存着裸捕获装配器 this 的 paramChanged 回调，见 bindSolution），
    // 再是装配器（工位线程在这里停下，顺带析构掉它持有的插件相机对象，那些对象析构时要调 vtable->destroy），
    // 桥垫底（工位线程的发布回调裸捕获桥）。camHost 声明最靠前、析构最靠后（20260904 ZJH Task 6 补：插件相机
    // 析构用到的函数表指针全程有效，纪律与「DLL 绝不 FreeLibrary」一致，即使函数表本身活在 DLL 静态内存里、
    // 理论上不受 camHost 这个 C++ 对象析构影响，也不该把这条声明顺序契约留出一个例外）。装配器的构造只要
    // registry 和 camHost 指针，提前到这里没有别的代价；谁调整这几行都必须保持这个顺序，否则析构期就是 UAF
    // 20260904 ZJH S1-b Task 6 追加：运行画面窗口现在直接持 solution 与 registry 的引用（不再是构造时拷走的
    // QStringList 快照），这份顺序又多了一层理由——solution 声明在 window 之前，析构时 window 先死、solution
    // 后死，window 内部那份 Solution& 全程指向一个活对象，不会悬空；registry 声明得更靠前，同理安全
    // 20260905 ZJH S2-b Task 3 追加：alarmBridge 插进 桥、节流器 与 装配器 之间，同一层——它也被"工位线程之外的
    // 另一条线程"（看门狗巡检线程、CameraSupervisor 的监视线程）裸引用捕获（见下方 setCallback/
    // setCameraLinkCallback 的 lambda），必须比这两条线程活得久。声明在 assembler 之前 ⇒ 逆序析构时 assembler
    // 先死（stopAll() 已经把两条线程都停掉；看门狗巡检线程另有 exec 段的 setCallback(nullptr) 兜底，见那处注释），
    // alarmBridge 后死，回调用到它的时候它必定还活着
    quartz::ui::SignalBridge bridge;
    quartz::ui::DisplayThrottle throttle;   // 20260903 ZJH 桥 → 节流器 → 窗口；与桥同寿命，声明在装配器之前
    quartz::ui::AlarmBridge alarmBridge;    // 20260905 ZJH S2-b Task 3：告警桥，见上方追加注释
    // 20260905 ZJH S2-b Task 3：看门狗回调这里就接上——Watchdog::start() 已经在前面调过（第 84 行），巡检线程
    // 随时可能触发。Alarm 状态额外记一条 QZ_LOGE：巡检线程自己只把 Warn/Alarm 两级写进日志（见
    // Watchdog::checkNow()），这里加的是"界面/运维更容易一眼看到"的第二条日志，与相机断线的日志各自独立
    Watchdog::instance().setCallback(
        [&alarmBridge](const QString& strName, Watchdog::State state, qint64 nSilentMs) {
            if (state == Watchdog::State::Alarm)
                QZ_LOGE("main", QStringLiteral("看门狗 %1 报警（沉默 %2 ms）").arg(strName).arg(nSilentMs));
            alarmBridge.postWatchdog(strName, state, nSilentMs);   // 任意线程可调，桥内部转投主线程
        });
    quartz::app::SolutionAssembler assembler(registry, &camHost);
    // 20260903 ZJH 方案：--solution → recipes/default.json → 内建缺省方案（GUI 要有东西可看，所以不是空方案）
    quartz::vision::Solution solution;
    const QString strSolutionPath = !opt.strSolution.isEmpty() ? opt.strSolution
                                  : (QFile::exists(quartz::vision::Solution::defaultPath()) ? quartz::vision::Solution::defaultPath() : QString());
    if (!strSolutionPath.isEmpty()) {
        if (!solution.load(strSolutionPath, &strErr)) {
            QMessageBox::critical(nullptr, QStringLiteral("Quartz"), QStringLiteral("方案加载失败：%1").arg(strErr));
            shutdownFoundation();
            return 6;
        }
    } else {
        solution = quartz::vision::Solution::makeDefault();
    }
    // 20260903 ZJH 终审 M3：方案定下来了，把崩溃遗言的上下文换成真的方案名与来源；此刻还没有任何工位线程，主线程独写
    s_strCrashContext = QStringLiteral("gui, 方案 %1（%2）")
                            .arg(solution.strName, strSolutionPath.isEmpty() ? QStringLiteral("内建缺省方案") : strSolutionPath);
    quartz::vision::SimCameraConfig camTemplate;
    camTemplate.dFps = 10.0;   // 20260903 ZJH 界面演示用低帧率，肉眼能看见计数在走
    if (!assembler.build(solution, camTemplate, &strErr)) {
        // 20260903 ZJH 终审 I1：装配失败不能只写一行日志就继续。build() 失败时容器已被清空（Ruling 13），窗口会显示
        // 「（空方案）」——用户加载的明明是有工位的方案，看到的却是「没配工位」的字样，唯一线索埋在日志文件里。
        // 与无头模式同一处理：弹框说明原因，退同一个码 4（README 退出码表已写明界面模式弹框报同一条）
        QZ_LOGE("main", QStringLiteral("assemble: %1").arg(strErr));
        QMessageBox::critical(nullptr, QStringLiteral("Quartz"), QStringLiteral("方案装配失败：%1").arg(strErr));
        shutdownFoundation();
        return 4;
    }
    assembler.bindSolution(solution);   // 20260903 ZJH 终审 I4：接上 §5.6 热更新链的中间一跳，S1 的属性表直接可用
    assembler.setPublisher(bridge.publisher());
    // 20260905 ZJH S2-b Task 3：相机链路变化（掉线进入重连/重连恢复）转发给告警桥。装配器只认回调，不认识
    // alarmBridge 是谁——分层要求同下面 window.setRunControl 那三个 lambda 一样的道理（设计 §6.2/§7）：
    // 组合根（这个函数）负责把两层粘起来，两层互相都不认识对方的类型。窗口订阅 alarmBridge 的信号槽接线是 Task 4，
    // 这里只保证告警一路投递到桥、桥稳定发出 Qt 信号
    assembler.setCameraLinkCallback(
        [&alarmBridge](const QString& strCam, quartz::vision::CameraLink state, int nAttempt, int nReconnects, const QString& strDetail) {
            alarmBridge.postCameraLink(strCam, state, nAttempt, nReconnects, strDetail);   // 监视线程调，桥内部转投主线程
        });
    // 20260904 ZJH S1-b Task 6：构造签名是 (Solution&, ToolRegistry&, records)，不传 registry.typeNames() 与
    // assembler.stationNames()——窗口自己持 solution/registry 的引用，工位名从 solution.stations 按
    // strExecutor=="local" 现取；两份原来在这里算好再拷进去的 QStringList 快照就不需要了。
    // 20260907 ZJH U1-a Task 4 附记：records 也不再单独拼一条"算子清单"状态栏文字——旧版整条状态栏字符串
    // 拆成 TopBar/StatusFooter 的独立 chip 之后，插件加载明细汇总成一句"已加载 N 跳过 M"挂在方案 chip 的
    // tooltip 上（RunWindow 构造函数内部算），HALCON/Quartz 版本号与算子类型清单这两项在新五区布局里没有
    // 专门的展示位，随旧状态栏一起从界面上消失（仍能在启动日志里查到），报告"关注点"一节记了这处信息密度取舍
    // 20260904 ZJH 终审 C1：把上面算出来的 strSolutionPath 原样交给窗口当「关窗自动存的目标文件」。
    // 窗口原来无条件存回 Solution::defaultPath()，于是 --solution 打开的方案改了也不落回原文件，
    // 反倒把 default.json 覆盖成另一份配方。这里传的就是 load() 用的那个路径，读写落在同一个文件上；
    // 空串（内建缺省方案）时窗口自己退回 defaultPath()，与原行为一致
    quartz::ui::RunWindow window(solution, registry, host.records(), strSolutionPath);
    QObject::connect(&bridge, &quartz::ui::SignalBridge::recordReady, &throttle, &quartz::ui::DisplayThrottle::onRecord);
    QObject::connect(&throttle, &quartz::ui::DisplayThrottle::flushed, &window, &quartz::ui::RunWindow::onFlushed);
    // 20260905 ZJH S2-b Task 4：统计源与两个告警信号在这里接上——窗口不认识 SolutionAssembler/AlarmBridge 的
    // 具体来处，组合根（这个函数）负责把三层粘起来，同 window.setRunControl 那三个 lambda 一样的分层要求。
    // alarmBridge 声明早于 window（见上方"声明顺序即生命周期契约"注释），两个 connect 放在 window 构造之后、
    // show() 之前没有生命周期风险
    window.setStatsProvider([&assembler] { return assembler.collectStats(); });
    QObject::connect(&alarmBridge, &quartz::ui::AlarmBridge::cameraLinkChanged, &window, &quartz::ui::RunWindow::onCameraLinkChanged);
    QObject::connect(&alarmBridge, &quartz::ui::AlarmBridge::watchdogAlarm, &window, &quartz::ui::RunWindow::onWatchdogAlarm);
    // 20260907 ZJH U1-a Task 4：TopBar「编辑流程」按钮 → RunWindow::editFlowRequested 转发出来——U1-b 的流程
    // 编辑器接进来之前，先接一个只在底栏留句话的占位，不让按钮显得按下去毫无反应（brief Step 1.4 原文）
    QObject::connect(&window, &quartz::ui::RunWindow::editFlowRequested, &window, [&window] {
        window.footerHint(QStringLiteral("编辑器将在下一切片提供"), 3000);
    });
    if (!assembler.startAll(&strErr)) {
        // 20260903 ZJH 终审 I1：相机打不开/取流失败同理——「软件开起来了但一台相机没接，界面不说话」是产线最怕的那种
        QZ_LOGE("main", QStringLiteral("start: %1").arg(strErr));
        QMessageBox::critical(nullptr, QStringLiteral("Quartz"), QStringLiteral("工位或相机启动失败：%1").arg(strErr));
        shutdownFoundation();
        return 4;
    }
    // 20260904 ZJH 缺陷 2：把启停能力交给窗口。这里传的是三个 lambda 而不是 &assembler——分层要求界面层不认识
    // SolutionAssembler/StationRunner（设计 §6.2 / §7），窗口只知道「有三件事可做」，具体是谁在做由组合根决定。
    // 捕获引用是安全的：assembler 声明在 window 之前，析构逆序 ⇒ window 先死，这三个回调全程指向一个活对象
    // （同一条理由已经写在上面那段"声明顺序即生命周期契约"里）。
    // 放在 startAll 成功之后调：setRunControl 内部会现问一次运行态来定按钮字样与状态栏文字，此刻问到的是「运行中」，
    // 界面从第一眼起就和事实一致；放到 startAll 之前的话会先显示「已停止」，要等第一条记录来才纠正过来
    window.setRunControl(
        [&assembler](QString* pErrStart) { return assembler.startAll(pErrStart); },
        // 20260904 ZJH stopAll() 没有失败这一说（挨个停相机与工位，各自内部幂等），恒返回真；签名统一成
        // RunControlFn 是为了让窗口那边两条分支长得一样，不用为「停止不会失败」单开一个类型
        [&assembler](QString*) { assembler.stopAll(); return true; },
        [&assembler] { return assembler.started(); });
    window.show();
    // 20260904 ZJH S1-b Task 6：关窗自动存发生在 window 的 closeEvent 里（设计 §6.5），也就是这次 app.exec()
    // 返回之前——那一刻工位与相机都还在跑，但方案对象（solution）只被主线程读写：StationRunner 只读自己那份
    // 热更新后的快照，不会跟主线程一起碰同一个 Solution 对象，所以在 stopAll() 之前存是安全的。
    // 20260907 ZJH U1-a Task 4 附记：本任务把运行画面的参数页签固定只读、ROI 在图编辑与训练链整体删除后，
    // 运行画面自身已经没有任何路径会再把 solution 改脏（isDirty() 在这条切片里实际上会一直是 false）——
    // 这段保存检查在当前切片形同防御性剩余逻辑，为将来（U1-b 编辑器接回写入路径、或方案支持外部热加载）
    // 预留，不删。stopAll() 仍然紧跟在 app.exec() 之后，先停工位与相机、再停底座这个顺序不变（架构 §9），
    // 关窗保存与停机顺序是两件独立的事，不能因为都在这一段就以为谁依赖谁
    const int nExit = app.exec();
    // 20260904 ZJH 缺陷 2 复核：用户可能已经按过界面上的「停止」，这一句于是成了第二次 stopAll()——安全。
    // stopAll() 幂等：SimCamera::stopGrab 首句 `m_bGrabbing.exchange(false)` 为假直接返回，
    // StationRunner::stop 首句 `m_bRunning.exchange(false)` 为假返回 NotRunning，两者都不会重复 join 已回收的线程。
    // 所以这一句无论如何都要留着：界面没停过时它是唯一的停机点
    assembler.stopAll();      // 20260903 ZJH 先停工位与相机，再停底座
    // 20260905 ZJH S2-b Task 3：清空看门狗回调，抢在 shutdownFoundation()（内部才真正调 Watchdog::instance().stop()
    // 去 join 巡检线程，见 Foundation.cpp「先停看门狗，再停日志」那句注释）之前显式做一次。stopAll() 与
    // shutdownFoundation() 之间巡检线程理论上仍在跑，不清掉的话，回调仍然裸引用着 alarmBridge——虽然眼下这两行
    // 紧挨着、窗口极小，但这份纪律不该依赖"两行离得近"这种脆弱假设，谁在中间插一段耗时逻辑都不该引入悬垂引用
    Watchdog::instance().setCallback(nullptr);
    shutdownFoundation();
    return nExit;
}
