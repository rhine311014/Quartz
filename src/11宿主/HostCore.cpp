// 20260913 ZJH 宿主核心的实现。启动序列**逐条照抄 HeadlessRunner::run 的既有次序**，
// 不自创——那个次序是想清楚过的（崩溃守卫要最早装、日志要垫底停）。
#include "HostCore.h"

#include "CameraPluginHost.h"
#include "CrashGuard.h"
#include "ExceptionText.h"   // 20260929 ZJH 规范审查 P0-6：注入崩溃守卫的异常描述（认得 HALCON）
#include "Foundation.h"
#include "HalconEngine.h"
#include "Logger.h"
#include "Paths.h"
#include "PluginHost.h"
#include "Flow.h"
#include "FrameQueue.h"
#include "SimCamera.h"
#include "Solution.h"
#include "SolutionAssembler.h"
#include "ToolPluginAbi.h"
#include "ToolRegistry.h"
#include "Watchdog.h"

#include <QFile>        // 20260929 ZJH 规范审查 P0-7：encodeName（平台插件路径经 argv 交给 Qt）
#include <QFileInfo>
#include <QGuiApplication>
#include <QObject>
#include <QThread>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <future>
#include <mutex>
#include <string>       // 20260929 ZJH 规范审查 P0-7：argv 存储
#include <thread>
#include <vector>

#include <windows.h>

namespace quartz::host {

using namespace quartz::foundation;  // 20261031 ZJH 引入底座命名空间（日志、路径、崩溃守卫等）
using namespace quartz::vision;      // 20261031 ZJH 引入视觉内核命名空间（方案、工位、流程节点等）

namespace {

// 20260913 ZJH QGuiApplication 要求 argc 是**左值**且活得比它久，argv 同理。
// 放静态区最省心；线程函数的局部变量在 exec() 期间虽然也活着，但一旦将来有人把
// 构造挪进子作用域就会变成悬垂，静态区没有这个隐患
// 20260929 ZJH 规范审查 P0-7：argv 改成可变内容——平台参数（-platform offscreen / -platformpluginpath）经它交给 Qt，
// 不再 qputenv 改宿主进程的环境变量。仍放静态区（理由同上）；重新赋值只发生在下一次启动，
// 那时上一个应用实例必已析构（弃置线程没退出时 qz_create 先拒，见 abandonedStartsAlive）
std::vector<std::string> s_vecArgStore;   // argv 各项的字节
std::vector<char*>       s_vecArgPtrs;    // 指向上面各项的指针数组，以 nullptr 结尾
int                      s_nArgc = 0;     // QGuiApplication 要的左值 argc

// 20260929 ZJH 规范审查 P0-2：启动超时后被弃、还没退出的线程数（进程级）
std::atomic<int> s_nAbandonedAlive{0};

// 20260929 ZJH 规范审查 P0-2：启动等待上限。缺省 30 s；环境变量 QZ_HOST_START_TIMEOUT_MS（毫秒）为正整数时用它
int startTimeoutMs() {
    bool bOk = false;   // 环境变量是不是合法整数
    const int nMs = qEnvironmentVariableIntValue("QZ_HOST_START_TIMEOUT_MS", &bOk);  // 20261031 ZJH 读环境变量的整数值，bOk 记它是不是合法整数
    return (bOk && nMs > 0) ? nMs : 30000;  // 20261031 ZJH 合法且为正就用它，否则缺省 30000 毫秒
}

}   // namespace

// 20260913 ZJH 取**本 DLL** 的所在目录。不能用 QCoreApplication::applicationDirPath()——
// 那给的是宿主 EXE 的目录，而上位机的 exe 通常不在 Quartz 的安装目录里。
// GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS 拿本函数的地址反查模块，是「我自己是哪个 DLL」的标准问法
QString HostCore::dllDirectory() {
    HMODULE hMod = nullptr;  // 20261031 ZJH 本 DLL 的模块句柄
    // 20261031 ZJH 用本函数自身的地址反查所在模块，不增加模块的引用计数
    if (!::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS
                                  | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              reinterpret_cast<LPCWSTR>(&HostCore::dllDirectory), &hMod)) {
        return QString();   // 拿不到就交空串，调用方回退到默认
    }
    wchar_t szPath[MAX_PATH] = {0};  // 20261031 ZJH 接模块路径的宽字符缓冲
    const DWORD nLen = ::GetModuleFileNameW(hMod, szPath, MAX_PATH);  // 20261031 ZJH 取模块文件的完整路径，返回实际字符数
    if (nLen == 0 || nLen >= MAX_PATH) return QString();              // 20261031 ZJH 取不到或路径被截断（过长）：交空串
    // 20261031 ZJH 宽字符路径转成 QString，只留目录部分返回
    return QFileInfo(QString::fromWCharArray(szPath, static_cast<int>(nLen))).absolutePath();
}

// 20261031 ZJH 宿主核心的内部实现体：线程、编组落点、内核各件与结果队列都放在这里（Qt 线程也持一份）
struct HostCore::Impl {
    std::thread                     thread;  // 20261031 ZJH DLL 自己的 Qt 线程（start 时建，stop 时回收）
    std::atomic<bool>               bRunning{false};  // 20261031 ZJH Qt 线程是否已就绪运行
    // 20260929 ZJH 规范审查 P0-2：start() 等超时后置真（在 mtxCtx 里置，与线程发布编组落点互斥）。
    // 线程在几个检查点看它，被弃就拆掉内核、不进事件循环，由线程外层包装停底座并把弃置计数减一
    std::atomic<bool>               bAbandoned{false};

    // 20260913 ZJH invokeSync 的编组落点。线程里建、线程退出前清空；
    // 跨线程读写它必须加锁，否则 stop() 与线程收尾会打架
    QObject*                        pCtx = nullptr;
    std::mutex                      mtxCtx;  // 20261031 ZJH 保护 pCtx 的互斥锁

    // 20260913 ZJH 内核四件套。全部在 Qt 线程上建、在 Qt 线程上销毁——
    // 它们内部有 QObject 与线程亲和性，跨线程析构是未定义行为
    std::unique_ptr<ToolRegistry>        pRegistry;
    std::unique_ptr<PluginHost>          pPluginHost;   // 20261031 ZJH 工具（算子）插件宿主
    std::unique_ptr<CameraPluginHost>    pCamHost;  // 20261031 ZJH 相机插件宿主
    std::unique_ptr<IoPluginHost>        pIoHost;   // 20260929 ZJH M9 C6b：IO 卡与光源控制器插件宿主（装配器之前建、之后毁）
    std::unique_ptr<MotionPluginHost>    pMotionHost;   // 20261014 ZJH Q11b-T1：运动控制器插件宿主（装配器之前建、之后毁）
    std::unique_ptr<app::SolutionAssembler> pAssembler;  // 20261031 ZJH 方案装配器：按方案装配相机与工位，并负责启停
    // 20260913 ZJH **必须声明在 pAssembler 之后**：bindSolution 往 Solution 里装了一个裸捕获
    // 装配器 this 的回调，所以装配器要比方案活得久。成员逆序析构，方案先死，正好
    std::unique_ptr<Solution>               pSolution;
    QString                                 strRecipePath;  // 20261031 ZJH 当前方案文件路径（装配失败时清空）

    // 20260913 ZJH 结果队列。**不是** unique_ptr：它必须在 HostCore 一造出来就可用，
    // 因为发布回调可能在 Qt 线程刚起来的那一瞬就被调到
    HostResultQueue                         queue{4};
    // 20260913 ZJH poll 的等待点。工位线程入队后敲它，上位机线程在这里睡够超时就醒。
    // 不用忙等：产线上 poll 的调用频率就是节拍频率，忙等会白烧一个核
    std::condition_variable                 cvResult;
    std::mutex                              mtxResult;  // 20261031 ZJH 与上面的条件变量配合的互斥锁

    // 20260913 ZJH 线程函数。就绪或失败都通过 prom 交回给 start()；
    // 成功交空串，失败交人读的原因
    void threadMain(QString strRoot, std::promise<QString> prom);

    // ---- 下面三个只许在 Qt 线程上跑，由公开动词经 invokeSync 调进来 ----
    bool openRecipeOnThread(const QString& strPath, QString* pErr);
    bool startAllOnThread(QString* pErr);  // 20261031 ZJH （Qt 线程上）启动方案的实际动作
    bool triggerOnThread(const QString& strStation, QString* pErr);  // 20261031 ZJH （Qt 线程上）软触发一个工位的实际动作
    // 20260913 ZJH 定位一个节点。找不到时 pErr 说清是工位不存在还是节点不存在，并列出可选项
    FlowNode* findNodeOnThread(const QString& strStation, const QString& strNode, QString* pErr);
};

// 20261031 ZJH Qt 线程的主函数：建应用实例和整套内核，就绪或失败经 prom 交回 start()，随后跑事件循环，退出后按序收尾
void HostCore::Impl::threadMain(QString strRoot, std::promise<QString> prom) {
    bool bPromSet = false;  // 20261031 ZJH prom 是否已经兑现过
    // 20260913 ZJH 只许兑现一次：兑现两次 std::promise 会抛 future_error
    auto settle = [&prom, &bPromSet](const QString& strMsg) {
        if (!bPromSet) { prom.set_value(strMsg); bPromSet = true; }  // 20261031 ZJH 还没兑现就把结果交给 start()，并记下已兑现
    };

    try {  // 20261031 ZJH 整个启动序列包在 try 里，异常转成启动失败
        const QString strDllDir = HostCore::dllDirectory();  // 20261031 ZJH 本 DLL 所在目录

        // 20260913 ZJH 建 QGuiApplication **之前**必须做完这三件事：
        //   ① 走 offscreen 平台插件——DLL 里没有窗口，但烧叠加图的文字要字体数据库，
        //      而字体数据库要平台插件。缺 qoffscreen.dll 时进程会在构造处**静默挂死**
        //      （无错误、无日志，CLAUDE.md 陷阱 #8），所以部署步骤必须拷它；
        //   ② 平台插件的搜索路径要指到 DLL 自己旁边，否则上位机 exe 在别处时找不到；
        //   ③ 其余 Qt 插件同理。三条都用「用户没设才设」，留出现场覆盖的余地
        // 20260929 ZJH 规范审查 P0-7：①② 原来用 qputenv 写进环境变量——环境变量是**宿主进程级**的，上位机随后起的子进程
        // （它自己若也是 Qt 程序更糟）全被带成 offscreen。改走 QGuiApplication 的命令行参数，只作用于本 DLL 这一个实例；
        // 「用户没设才加」的规矩不变：上位机设了 QT_QPA_PLATFORM / QT_QPA_PLATFORM_PLUGIN_PATH 就不加对应参数，由环境变量生效
        s_vecArgStore.assign({std::string("quartz_host")});   // argv[0]
        // 20261031 ZJH 宿主进程没设平台环境变量：用命令行参数让 Qt 走 offscreen 平台
        if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
            s_vecArgStore.push_back("-platform");             // 20261031 ZJH 参数名：指定平台插件
            s_vecArgStore.push_back("offscreen");             // 20261031 ZJH 参数值：offscreen（无窗口平台）
        }
        // 20261031 ZJH 取得到 DLL 目录才追加插件路径（取不到就沿用 Qt 默认搜索）
        if (!strDllDir.isEmpty()) {
            // 20261031 ZJH 宿主进程没设平台插件路径：用命令行参数指向 DLL 旁的 platforms 目录
            if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM_PLUGIN_PATH")) {
                s_vecArgStore.push_back("-platformpluginpath");  // 20261031 ZJH 参数名：平台插件搜索路径
                // 20260929 ZJH Qt 按本地 8 位编码解 argv，所以用 encodeName（DLL 目录可能带中文）
                s_vecArgStore.push_back(QFile::encodeName(strDllDir + QStringLiteral("/platforms")).toStdString());
            }
            QCoreApplication::addLibraryPath(strDllDir);  // 20261031 ZJH 把 DLL 目录加入 Qt 的库搜索路径（其余 Qt 插件也在这里找）
        }
        s_vecArgPtrs.clear();  // 20261031 ZJH 清空上一次启动留下的指针数组
        for (std::string& strArg : s_vecArgStore) s_vecArgPtrs.push_back(strArg.data());   // 指向静态区里的字节
        s_vecArgPtrs.push_back(nullptr);                                                    // argv 以空指针结尾
        s_nArgc = static_cast<int>(s_vecArgStore.size());  // 20261031 ZJH argc 等于参数个数（不含结尾的空指针）

        QGuiApplication app(s_nArgc, s_vecArgPtrs.data());  // 20261031 ZJH 在本线程建 Qt 应用实例，带上面拼好的参数

        // 20260913 ZJH root 缺省用 DLL 目录而不是 Paths 自己的默认（那是 applicationDirPath，
        // 在 DLL 场景下指向宿主 EXE）。传了 root 就用传进来的
        Paths::setRoot(strRoot.isEmpty() ? strDllDir : strRoot);

        QString strErr;  // 20261031 ZJH 各步骤共用的错误文本
        // 20261031 ZJH 确保日志目录存在，建不出来就以失败结束启动
        if (!Paths::ensureDir(Paths::logs(), &strErr)) {
            settle(QStringLiteral("建日志目录失败：%1").arg(strErr));  // 20261031 ZJH 把失败原因交给 start()
            return;      // 20261031 ZJH 启动失败，线程结束
        }

        CrashGuardConfig crashCfg;  // 20261031 ZJH 崩溃守卫的配置
        crashCfg.strCrashDir    = Paths::logs() + QStringLiteral("/crash");  // 20261031 ZJH 崩溃转储放在日志目录的 crash 子目录
        crashCfg.contextProvider = [] { return QStringLiteral("host"); };    // 20261031 ZJH 出事时附带的上下文标记固定写 host
        // 20261031 ZJH 安装崩溃守卫（出事时写转储文件）
        if (!CrashGuard::install(crashCfg, &strErr)) {
            // 20260913 ZJH 崩溃守卫装不上不致命：它只影响出事后有没有 dump，不影响能不能跑
            QZ_LOGW("Host", QStringLiteral("崩溃守卫未装上：%1").arg(strErr));
        }
        CrashGuard::setExceptionDescriber(&describeException);   // 20260929 ZJH 规范审查 P0-6：遗言认得 HALCON 异常（同 main.cpp）

        // 20260913 ZJH ABI 指纹对不上就**立刻停**。插件与主程序的结构布局不一致时谁都不报错、
        // 直接静默 UB，比启动失败难查一万倍
        const QString strAbiDiff = abi::fingerprintDiff(abi::makeFingerprint("host", versionString()),
                                                        abi::abiSelfFingerprint());
        // 20261031 ZJH 指纹有差异：不再往下建内核
        if (!strAbiDiff.isEmpty()) {
            settle(QStringLiteral("ABI 指纹不一致：%1").arg(strAbiDiff));  // 20261031 ZJH 把差异描述交给 start()
            return;  // 20261031 ZJH 启动失败，线程结束
        }

        LoggerConfig logCfg;  // 20261031 ZJH 日志配置
        logCfg.strDir = Paths::logs();  // 20261031 ZJH 日志写到日志目录
        // 20261031 ZJH 启动日志线程，失败就以失败结束启动
        if (!Logger::instance().start(logCfg, &strErr)) {
            settle(QStringLiteral("日志启动失败：%1").arg(strErr));  // 20261031 ZJH 把失败原因交给 start()
            return;                     // 20261031 ZJH 启动失败，线程结束
        }
        Watchdog::instance().start(500);                      // 20261031 ZJH 启动看门狗，检查周期 500 毫秒

// 20261031 ZJH 仅 Debug 构建编译：供用例人为拖慢启动的钩子
#if defined(_DEBUG)
        // 20260929 ZJH 规范审查 P0-2 的用例钩子（**只在 Debug 构建里**）：QZ_HOST_TEST_START_DELAY_MS 让启动在这里睡一会儿，
        // 模拟「HALCON 授权检查卡在加密狗自锁上」的慢启动（部署红线文档：CodeMeter 自锁时每次访问重计 5 分钟）。
        // 每个进程只睡一次——第二次启动不再慢，用例才测得到「超时之后重试能成功」
        {
            static std::atomic<bool> s_bDelayUsed{false};   // 这个进程里睡过没有
            const int nDelayMs = qEnvironmentVariableIntValue("QZ_HOST_TEST_START_DELAY_MS");   // 没设或非数字为 0
            // 20261031 ZJH 设了延迟毫秒数且本进程还没睡过，就睡一次，模拟慢启动
            if (nDelayMs > 0 && !s_bDelayUsed.exchange(true)) std::this_thread::sleep_for(std::chrono::milliseconds(nDelayMs));
        }
#endif

        // 20261031 ZJH 初始化 HALCON 引擎（含授权检查），失败就以失败结束启动
        if (!HalconEngine::init(&strErr)) {
            settle(QStringLiteral("HALCON 初始化失败（检查运行时与许可）：%1").arg(strErr));  // 20261031 ZJH 把失败原因交给 start()
            return;  // 20261031 ZJH 启动失败，线程结束
        }
        // 20260929 ZJH 规范审查 P0-2 检查点①：HALCON 初始化（授权检查）是最可能慢的一步。start() 已经等超时弃了本线程，
        // 就别再往下建内核——直接返回，应用实例随作用域析构，底座由外层包装停
        if (bAbandoned.load()) {
            QZ_LOGW("Host", QStringLiteral("启动超时已被放弃，本线程收尾退出（HALCON 初始化之后）"));  // 20261031 ZJH 记警告：这次启动已被放弃，本线程收尾
            return;  // 20261031 ZJH 不再建内核，直接退出线程
        }

        pRegistry   = std::make_unique<ToolRegistry>();  // 20261031 ZJH 算子注册表（插件加载的算子都登记在里面）
        pPluginHost = std::make_unique<PluginHost>();    // 20261031 ZJH 建工具插件宿主
        const int nTools = pPluginHost->loadAll(Paths::pluginsTools(), *pRegistry);  // 20261031 ZJH 加载工具插件，返回加载个数（写进启动日志）

        pCamHost = std::make_unique<CameraPluginHost>();  // 20261031 ZJH 建相机插件宿主
        const int nCams  = pCamHost->loadAll(Paths::pluginsCameras());               // 20261031 ZJH 加载相机插件，返回加载个数

        pIoHost = std::make_unique<IoPluginHost>();           // 20261031 ZJH 建 IO 与光源插件宿主
        pIoHost->loadAll(Paths::pluginsIo());                 // 20261031 ZJH 加载 IO 与光源插件
        pMotionHost = std::make_unique<MotionPluginHost>();   // 20261014 ZJH Q11b-T1
        pMotionHost->loadAll(Paths::pluginsMotion());         // 20261031 ZJH 加载运动控制插件
        pAssembler = std::make_unique<app::SolutionAssembler>(*pRegistry, pCamHost.get());  // 20261031 ZJH 建装配器，注入算子注册表和相机插件宿主
        pAssembler->setIoHost(pIoHost.get());           // 20261031 ZJH 注入 IO 插件宿主
        pAssembler->setMotionHost(pMotionHost.get());   // 20261014 ZJH Q11b-T2

        // 20261031 ZJH 记启动就绪日志：根目录、算子个数、相机插件个数
        QZ_LOGI("Host", QStringLiteral("宿主就绪 root=%1 tools=%2 cameras=%3")
                            .arg(Paths::root()).arg(nTools).arg(nCams));

        // 20260913 ZJH 编组落点。它必须活到 exec() 返回之后才清——invokeSync 随时可能来
        QObject ctx;
        bool bAbandonedHere = false;   // 20260929 ZJH 规范审查 P0-2 检查点②：发布落点前一刻是否已被弃
        {
            std::lock_guard<std::mutex> lock(mtxCtx);  // 20261031 ZJH 持锁，与 start() 的置弃置标志互斥
            // 20260929 ZJH 与 start() 的「置弃置标志 + 补发退出」在同一把锁里：要么这里先看到被弃、不发布；
            // 要么先发布了，start() 那边随后看到 pCtx 就补发一个 quit，exec() 立刻返回——不会留下常驻不退的事件循环
            if (bAbandoned.load()) {
                bAbandonedHere = true;  // 20261031 ZJH 已被放弃：不发布编组落点
            } else {                    // 20261031 ZJH 还没被放弃
                pCtx = &ctx;            // 20261031 ZJH 发布编组落点，此后 invokeSync 才投递得过来
            }
        }
        // 20261031 ZJH 已被放弃：拆掉已建好的内核就退出，不进事件循环
        if (bAbandonedHere) {
            QZ_LOGW("Host", QStringLiteral("启动超时已被放弃，本线程收尾退出（内核建好之后）"));  // 20261031 ZJH 记警告：内核建好之后才发现已被放弃
            pSolution.reset();   // 与下面正常收尾同一次序
            pAssembler.reset();  // 20261031 ZJH 先拆装配器
            pCamHost.reset();    // 20261031 ZJH 再拆相机插件宿主
            pPluginHost.reset();  // 20261031 ZJH 再拆工具插件宿主
            pRegistry.reset();    // 20261031 ZJH 最后拆算子注册表
            return;               // 20261031 ZJH 退出线程，底座由外层包装来停
        }
        bRunning.store(true);     // 20261031 ZJH 标记 Qt 线程已就绪运行
        settle(QString());   // 就绪，放 start() 走

        app.exec();          // 20261031 ZJH 进入 Qt 事件循环，直到有人 quit 才返回

        // 20260913 ZJH 收尾。次序反着来：先摘编组落点（此后 invokeSync 一律返回 false），
        // 再销毁内核四件套——它们都有 QObject，必须死在**建它们的这条线程**上
        bRunning.store(false);
        {
            std::lock_guard<std::mutex> lock(mtxCtx);  // 20261031 ZJH 持锁摘落点，免得和 stop() 取 pCtx 打架
            pCtx = nullptr;  // 20261031 ZJH 清空编组落点，此后 invokeSync 一律返回假
        }
        // 20260913 ZJH 队列里每条都钉着一块帧池块，必须在相机与池之前放掉
        queue.clear();
        pSolution.reset();   // 20260913 ZJH 必须先于装配器：它存着裸捕获装配器 this 的回调
        pAssembler.reset();  // 20261031 ZJH 再拆装配器
        pIoHost.reset();   // 20260929 ZJH M9 C6b：装配器（持 IO 设备）先毁
        pMotionHost.reset();   // 20261014 ZJH Q11b-T1：同上（装配器持运动设备，先毁）
        pCamHost.reset();      // 20261031 ZJH 拆相机插件宿主
        pPluginHost.reset();   // 20261031 ZJH 拆工具插件宿主
        pRegistry.reset();     // 20261031 ZJH 最后拆算子注册表
    } catch (const std::exception& e) {  // 20261031 ZJH 标准异常：当作启动失败处理
        bRunning.store(false);  // 20261031 ZJH 线程已不在运行
        settle(QStringLiteral("启动时抛出异常：%1").arg(QString::fromUtf8(e.what())));  // 20261031 ZJH 把异常文本交给 start()（已兑现过则忽略）
    } catch (...) {             // 20261031 ZJH 其他未知异常：同样当作启动失败
        bRunning.store(false);  // 20261031 ZJH 线程已不在运行
        settle(QStringLiteral("启动时抛出未知异常"));  // 20261031 ZJH 把未知异常的提示交给 start()
    }
}

HostCore::HostCore() : m_pImpl(std::make_shared<Impl>()) {}   // 20260929 ZJH 规范审查 P0-2：shared（线程也持一份）

int HostCore::abandonedStartsAlive() { return s_nAbandonedAlive.load(); }  // 20261031 ZJH 返回被放弃且尚未退出的线程数

HostCore::~HostCore() { stop(); }  // 20261031 ZJH 析构时同步停线程，保证 DLL 卸载前线程已退出

// 20261031 ZJH 启动：起 Qt 线程并等它就绪。成功返回真，失败（含超时）返回假，原因写进 pErr
bool HostCore::start(const QString& strRoot, QString* pErr) {
    // 20260913 ZJH 重复 start 一律拒绝：悄悄起第二条线程会让 stop() 只停掉其中一条
    if (m_pImpl->thread.joinable()) {
        if (pErr) *pErr = QStringLiteral("已经启动过了");  // 20261031 ZJH 写出原因：已经启动过
        return false;  // 20261031 ZJH 拒绝重复启动，返回假
    }

    std::promise<QString> prom;  // 20261031 ZJH 线程向本函数回报结果的承诺
    std::future<QString>  fut = prom.get_future();  // 20261031 ZJH 与承诺配对的期物，下面等它
    // 20260929 ZJH 规范审查 P0-2：线程**共同持有** Impl（原来传的是裸指针 m_pImpl.get()）。启动超时被弃时本对象随即析构，
    // Impl 由线程这一份撑到线程退出——慢线程醒来写的是活着的对象，不再是已释放的内存。
    // 被弃的线程由这层包装收尾：停底座（日志 / 看门狗），再把弃置计数减一——计数归零，qz_create 才放下一次启动进来
    m_pImpl->thread = std::thread([pImpl = m_pImpl, strRoot, prom = std::move(prom)]() mutable {
        pImpl->threadMain(strRoot, std::move(prom));  // 20261031 ZJH 跑线程主函数，就绪或失败时经 prom 回报
        // 20261031 ZJH 线程主函数返回后，若这次启动已被放弃，由这里收尾
        if (pImpl->bAbandoned.load()) {
            shutdownFoundation();                  // 应用实例已随 threadMain 返回析构，这里停底座
            s_nAbandonedAlive.fetch_sub(1);        // 最后一步：此后下一次启动才安全
        }
    });

    // 20260913 ZJH 上限 30 s：插件加载与 HALCON 自检在冷启动的机器上要十几秒，留一倍余量。
    // 等不到就说清是「卡住」而不是「失败」——两者的现场处置完全不同
    // 20260929 ZJH 规范审查 P0-2：上限可由环境变量 QZ_HOST_START_TIMEOUT_MS（毫秒，正整数）改——现场慢机器可放宽，用例可收紧
    const int nTimeoutMs = startTimeoutMs();   // 本次启动的等待上限
    // 20261031 ZJH 等线程回报，超过上限还没等到就算启动超时
    if (fut.wait_for(std::chrono::milliseconds(nTimeoutMs)) != std::future_status::ready) {
        // 20261031 ZJH 写出超时原因，带上等了多少毫秒
        if (pErr) *pErr = QStringLiteral("启动超时（%1 毫秒）：Qt 线程没有就绪，"
                                         "多半是缺 platforms/qoffscreen.dll 导致构造处静默挂死，或 HALCON 授权检查卡住")
                              .arg(nTimeoutMs);
        // 20260929 ZJH 规范审查 P0-2：原来直接 detach 就返回——线程若只是慢，醒来写已释放的 Impl，再起一套常驻不退的事件循环。
        // 现在：先记一个弃置（先于置标志，保证线程那边的减一一定在加一之后），再在 mtxCtx 里置弃置标志；
        // 线程若已发布了编组落点（正好在超时那一刻就绪），同一把锁里补发 quit，让它的 exec() 立刻返回、照常收尾
        s_nAbandonedAlive.fetch_add(1);
        {
            std::lock_guard<std::mutex> lock(m_pImpl->mtxCtx);  // 20261031 ZJH 持锁，与线程发布编组落点互斥
            m_pImpl->bAbandoned.store(true);                    // 20261031 ZJH 置放弃标志，线程在检查点看到会自行收尾
            // 20261031 ZJH 线程已发布落点：补投一个退出请求，让事件循环立刻返回
            if (m_pImpl->pCtx) {
                // 20261031 ZJH 向 Qt 线程投递排队的退出请求
                QMetaObject::invokeMethod(m_pImpl->pCtx, [] { QCoreApplication::quit(); }, Qt::QueuedConnection);
            }
        }
        m_pImpl->thread.detach();   // 挂死的线程 join 不回来，只能弃掉；慢线程则自己收尾（见线程包装）
        return false;               // 20261031 ZJH 启动失败（超时），返回假
    }

    const QString strMsg = fut.get();  // 20261031 ZJH 取出线程回报的结果
    // 20261031 ZJH 非空串表示线程启动失败，内容就是原因
    if (!strMsg.isEmpty()) {
        // 20260913 ZJH 启动失败：线程自己会走完 threadMain 返回，这里 join 干净
        if (m_pImpl->thread.joinable()) m_pImpl->thread.join();
        // 20260913 ZJH 失败路径也要停底座。启动序列在 HALCON 那一步失败时，日志已经起来了；
        // 不停的话那条日志线程会一直挂着，而上位机很可能会重试 qz_create（等加密狗、等许可服务）。
        // shutdownFoundation 对没启动过的单例是安全的，所以这里无条件调
        shutdownFoundation();
        if (pErr) *pErr = strMsg;  // 20261031 ZJH 把线程回报的失败原因交给调用方
        return false;              // 20261031 ZJH 启动失败，返回假
    }
    return true;                   // 20261031 ZJH 启动成功，返回真
}

// 20261031 ZJH 同步停止：让事件循环退出并等线程真正结束，可重复调用
void HostCore::stop() {
    if (!m_pImpl->thread.joinable()) return;  // 20261031 ZJH 线程没起或已回收：什么都不用做

    // 20260913 ZJH 让事件循环退出。quit() 必须在 Qt 线程上调，所以走队列投递。
    // 取 pCtx 要加锁——线程可能正好在收尾把它清掉
    {
        std::lock_guard<std::mutex> lock(m_pImpl->mtxCtx);  // 20261031 ZJH 持锁取 pCtx，免得线程正好在清它
        // 20261031 ZJH 落点还在（线程没收尾）：投递退出请求
        if (m_pImpl->pCtx) {
            // 20261031 ZJH 向 Qt 线程投递排队的退出请求（quit 必须在 Qt 线程上调）
            QMetaObject::invokeMethod(m_pImpl->pCtx, [] { QCoreApplication::quit(); },
                                      Qt::QueuedConnection);
        }
    }
    m_pImpl->thread.join();  // 20261031 ZJH 等线程退出再往下走

    // 20260913 ZJH 底座显式停机必须在**线程 join 之后**：Logger 一停，上面那些收尾日志就没人写了。
    // 顺序由 Foundation.h 的注释钉死，别换
    shutdownFoundation();
}

bool HostCore::isRunning() const { return m_pImpl->bRunning.load(); }  // 20261031 ZJH 返回 Qt 线程是否已就绪运行

// 20261031 ZJH 把 fn 编组到 Qt 线程上执行并等它做完。线程没在跑返回假（fn 没被执行）
bool HostCore::invokeSync(const std::function<void()>& fn) {
    // 20260913 ZJH **锁要一直持到阻塞调用结束，别"优化"成先取指针再放锁**。
    // pCtx 指的是 Qt 线程栈上那个 QObject，它随 exec() 返回而消失；
    // 放了锁再去 invokeMethod 的话，正好赶上 stop() 的那一次就是对已析构对象发信号。
    // 代价是所有动词彼此串行——这是有意接受的：接口本来就要求同一个实例不要并发调用，
    // 而每次调用只是一次跨线程往返，量级是微秒
    std::lock_guard<std::mutex> lock(m_pImpl->mtxCtx);
    if (!m_pImpl->pCtx) return false;   // 线程没在跑

    // 20260913 ZJH BlockingQueuedConnection 从**同一条线程**调必死锁。本设计里调用方永远是
    // 上位机线程，走不到这一支；留着是为了将来有人从 Qt 线程内部复用 invokeSync 时不至于挂死
    if (QThread::currentThread() == m_pImpl->pCtx->thread()) {
        fn();  // 20261031 ZJH 已经在 Qt 线程上：直接调用，不再编组
        return true;  // 20261031 ZJH fn 已执行，返回真
    }
    return QMetaObject::invokeMethod(m_pImpl->pCtx, fn, Qt::BlockingQueuedConnection);  // 20261031 ZJH 阻塞式投递到 Qt 线程：等 fn 在那边跑完才返回
}


// ---- 线程内动词。只许在 Qt 线程上跑 ----

// 20261031 ZJH （Qt 线程上）开方案或换型：先停旧方案，再装载新文件、装配并绑定。装载失败旧方案原封不动，装配失败旧方案已被拆掉
bool HostCore::Impl::openRecipeOnThread(const QString& strPath, QString* pErr) {
    // 20261031 ZJH 装配器还没建好（线程没就绪）
    if (!pAssembler) {
        *pErr = QStringLiteral("宿主未就绪");  // 20261031 ZJH 写出原因：宿主未就绪
        return false;                     // 20261031 ZJH 返回假
    }

    // 20260913 ZJH 换型：先停下来。build() 开局就会清空全部容器，工位线程还在跑的时候被抽掉
    // 底下的对象图必崩，所以停在前面，不能指望 build() 自己处理
    if (pAssembler->started()) pAssembler->stopAll();

    auto pNew = std::make_unique<Solution>();  // 20261031 ZJH 新建一个空方案对象，下面从文件装载
    // 20261031 ZJH 装载方案文件，文件不存在或内容非法则失败
    if (!pNew->load(strPath, pErr)) {
        // 20260913 ZJH **装载失败：旧方案原封不动**。这一步只碰文件，没动过装配器，
        // 所以「换型时新文件是坏的」不该把正在跑的产线搞没
        return false;
    }

    SimCameraConfig camTemplate;  // 20261031 ZJH 装配用的相机配置模板（下一行设池块数）
    // 20260913 ZJH 池块数与无头一致：一台相机可能喂多条队列
    camTemplate.nPoolBlocks = kDefaultFrameQueueCapacity * 2 + 4;

    // 20261031 ZJH 按新方案装配相机与工位（会先清掉旧装配）
    if (!pAssembler->build(*pNew, camTemplate, pErr)) {
        // 20260913 ZJH **装配失败：旧方案已经没了**。build() 开局就清空了容器，旧工位与旧相机
        // 此刻已被拆掉，装配器是空的。这时候如果还报告「旧方案仍在」，上位机会以为
        // start() 能把产线拉起来，而实际上一个工位都没有——那种谎比失败本身更难查。
        // 老老实实清干净，此后 recipePath() 交空串
        pSolution.reset();
        strRecipePath.clear();  // 20261031 ZJH 清空记录的方案路径，此后视为没有方案
        return false;           // 20261031 ZJH 装配失败，返回假
    }

    pAssembler->bindSolution(*pNew);  // 20261031 ZJH 把方案与装配器绑定，之后改参能传到运行中的工位
    // 20260913 ZJH 换型后旧结果一律作废：它们量的是上一个型号的零件，
    // 还留在队列里等着被 poll 出去是错的。顺带把旧帧池块放掉
    queue.clear();
    // 20260913 ZJH 发布回调**在工位线程上执行**。这里只做入队——绝不烧图、绝不拷像素，
    // 那些会拖慢工位线程，而产线节拍就是被它决定的。烧图留到上位机真的来要图的时候（Task 5）
    pAssembler->setPublisher([this](const vision::RunRecord& rec) {
        queue.push(rec);  // 20261031 ZJH 结果入队（只入队，不烧图）
        {
            std::lock_guard<std::mutex> lock(mtxResult);  // 20261031 ZJH 短暂持锁（空作用域），与等待方互斥后再通知
        }
        cvResult.notify_all();  // 20261031 ZJH 唤醒所有在 poll 里等结果的线程
    });
    // 20260913 ZJH 旧 Solution 在这一行被析构，而装配器还活着——次序正是 bindSolution 要求的
    pSolution     = std::move(pNew);
    strRecipePath = strPath;  // 20261031 ZJH 记下当前方案文件路径
    return true;              // 20261031 ZJH 开方案成功，返回真
}

// 20261031 ZJH （Qt 线程上）启动方案。已在运行视为成功，没建好装配器或没打开方案则失败
bool HostCore::Impl::startAllOnThread(QString* pErr) {
    // 20261031 ZJH 装配器还没建好
    if (!pAssembler) {
        *pErr = QStringLiteral("宿主未就绪");  // 20261031 ZJH 写出原因：宿主未就绪
        return false;                     // 20261031 ZJH 返回假
    }
    // 20261031 ZJH 还没打开方案
    if (!pSolution) {
        *pErr = QStringLiteral("尚未打开方案：请先调 qz_open_recipe");  // 20261031 ZJH 写出原因：先调 qz_open_recipe
        return false;  // 20261031 ZJH 返回假
    }
    if (pAssembler->started()) return true;   // 20260913 ZJH 幂等：重复 start 不算错
    return pAssembler->startAll(pErr);        // 20261031 ZJH 交给装配器启动，成败即返回值
}

// ---- 公开动词。每个都自己编组 ----

// 20261031 ZJH 开方案或换型，编组到 Qt 线程执行。成功返回真，失败原因写进 pErr
bool HostCore::openRecipe(const QString& strPath, QString* pErr) {
    QString strErr;  // 20261031 ZJH Qt 线程上产生的错误文本
    bool    bOk = false;  // 20261031 ZJH Qt 线程上执行的成败
    // 20261031 ZJH 编组到 Qt 线程开方案，编组本身失败说明线程没在跑
    if (!invokeSync([&] { bOk = m_pImpl->openRecipeOnThread(strPath, &strErr); })) {
        if (pErr) *pErr = QStringLiteral("宿主未启动");  // 20261031 ZJH 写出原因：宿主未启动
        return false;     // 20261031 ZJH 返回假
    }
    if (!bOk && pErr) *pErr = strErr;               // 20261031 ZJH 执行失败且调用方要原因时带回去
    return bOk;           // 20261031 ZJH 返回开方案的成败
}

// 20261031 ZJH 当前方案文件路径，编组到 Qt 线程读，线程没起时返回空串
QString HostCore::recipePath() {
    QString str;  // 20261031 ZJH 读到的路径，缺省为空
    invokeSync([&] { str = m_pImpl->strRecipePath; });  // 20261031 ZJH 在 Qt 线程上读路径
    return str;   // 20261031 ZJH 返回方案路径
}

// 20261031 ZJH 已装配的工位名列表，线程没起或还没装配时为空
QStringList HostCore::stationNames() {
    QStringList list;  // 20261031 ZJH 结果列表，缺省为空
    invokeSync([&] {   // 20261031 ZJH 编组到 Qt 线程读取
        if (m_pImpl->pAssembler) list = m_pImpl->pAssembler->stationNames();  // 20261031 ZJH 装配器已建好才取工位名
    });
    return list;       // 20261031 ZJH 返回工位名列表
}

// 20261031 ZJH 启动方案，编组到 Qt 线程执行。成败返回，失败原因写进 pErr
bool HostCore::startAll(QString* pErr) {
    QString strErr;  // 20261031 ZJH Qt 线程上产生的错误文本
    bool    bOk = false;  // 20261031 ZJH Qt 线程上执行的成败
    // 20261031 ZJH 编组到 Qt 线程启动，编组本身失败说明线程没在跑
    if (!invokeSync([&] { bOk = m_pImpl->startAllOnThread(&strErr); })) {
        if (pErr) *pErr = QStringLiteral("宿主未启动");  // 20261031 ZJH 写出原因：宿主未启动
        return false;     // 20261031 ZJH 返回假
    }
    if (!bOk && pErr) *pErr = strErr;               // 20261031 ZJH 执行失败且调用方要原因时带回去
    return bOk;           // 20261031 ZJH 返回启动的成败
}

// 20261031 ZJH 停止方案运行，编组到 Qt 线程执行，没在运行就什么都不做
void HostCore::stopAll() {
    // 20261031 ZJH 编组到 Qt 线程执行停止
    invokeSync([&] {
        // 20261031 ZJH 装配器存在且已启动才停
        if (m_pImpl->pAssembler && m_pImpl->pAssembler->started()) m_pImpl->pAssembler->stopAll();
    });
}

// 20261031 ZJH 方案是否在运行（qz_running 报的就是它），线程没起时为假
bool HostCore::isStarted() {
    bool bStarted = false;  // 20261031 ZJH 运行状态，缺省为假
    // 20261031 ZJH 编组到 Qt 线程读装配器的启动状态
    invokeSync([&] { bStarted = m_pImpl->pAssembler && m_pImpl->pAssembler->started(); });
    return bStarted;        // 20261031 ZJH 返回是否在运行
}


// 20261031 ZJH （Qt 线程上）软触发一个工位。装配器未就绪、方案未启动、工位不存在或触发被拒都返回假并写原因
bool HostCore::Impl::triggerOnThread(const QString& strStation, QString* pErr) {
    // 20261031 ZJH 装配器还没建好
    if (!pAssembler) {
        *pErr = QStringLiteral("宿主未就绪");  // 20261031 ZJH 写出原因：宿主未就绪
        return false;                     // 20261031 ZJH 返回假
    }
    // 20261031 ZJH 方案还没启动
    if (!pAssembler->started()) {
        *pErr = QStringLiteral("尚未启动：请先调 qz_start");  // 20261031 ZJH 写出原因：先调 qz_start
        return false;  // 20261031 ZJH 返回假
    }
    StationRunner* pRunner = pAssembler->runner(strStation);  // 20261031 ZJH 按工位名找它的运行器
    // 20261031 ZJH 没有这个工位：写出原因并列出可用工位名
    if (!pRunner) {
        // 20260913 ZJH 把可用工位一并列出来。只说「找不到」的话，现场分不清是名字打错了
        // 还是这个工位根本没装配上（比如它是 slave: 执行器）
        *pErr = QStringLiteral("没有工位「%1」；可用工位：%2")
                    .arg(strStation, pAssembler->stationNames().join(QStringLiteral("、")));
        return false;  // 20261031 ZJH 返回假
    }
    // 20261031 ZJH 软触发被拒：工位不是软触发模式，或者已经停了
    if (!pRunner->softTrigger()) {
        // 20261031 ZJH 写出软触发被拒的原因
        *pErr = QStringLiteral("工位「%1」软触发被拒：触发模式不是 Software，或该工位已停")
                    .arg(strStation);
        return false;  // 20261031 ZJH 返回假
    }
    return true;       // 20261031 ZJH 软触发已送出，返回真
}

// 20261031 ZJH 软触发指定工位，编组到 Qt 线程执行。成败返回，失败原因写进 pErr
bool HostCore::trigger(const QString& strStation, QString* pErr) {
    QString strErr;  // 20261031 ZJH Qt 线程上产生的错误文本
    bool    bOk = false;  // 20261031 ZJH Qt 线程上执行的成败
    // 20261031 ZJH 编组到 Qt 线程触发，编组本身失败说明线程没在跑
    if (!invokeSync([&] { bOk = m_pImpl->triggerOnThread(strStation, &strErr); })) {
        if (pErr) *pErr = QStringLiteral("宿主未启动");  // 20261031 ZJH 写出原因：宿主未启动
        return false;     // 20261031 ZJH 返回假
    }
    if (!bOk && pErr) *pErr = strErr;               // 20261031 ZJH 执行失败且调用方要原因时带回去
    return bOk;           // 20261031 ZJH 返回触发的成败
}

HostResultQueue& HostCore::queue() { return m_pImpl->queue; }  // 20261031 ZJH 返回结果队列的引用（队列自带锁，不用编组）

// 20261031 ZJH 取一条结果，最多等 nTimeoutMs 毫秒。取到返回真，超时返回假。不经编组，不会阻塞 Qt 线程
bool HostCore::pollResult(HostResultQueue::Entry* pOut, int nTimeoutMs) {
    // 20260913 ZJH 先看一眼再睡：队里已经有货时不该白等一次唤醒
    if (m_pImpl->queue.popFront(pOut)) return true;
    if (nTimeoutMs <= 0) return false;  // 20261031 ZJH 不愿等（超时不大于 0）：队里没有就直接返回假

    // 20260913 ZJH 按**绝对期限**循环等，不是 wait_for 等一次就算数——
    // 条件变量可以虚假唤醒，等一次就返回会让 poll 提前交白卷，
    // 上位机看到的是「明明触发了却没结果」
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(nTimeoutMs);
    // 20261031 ZJH 循环等待，直到取到结果或到期限
    while (true) {
        {
            std::unique_lock<std::mutex> lock(m_pImpl->mtxResult);  // 20261031 ZJH 拿结果锁，配合条件变量等待
            // 20261031 ZJH 等通知直到期限，返回超时说明到期了
            if (m_pImpl->cvResult.wait_until(lock, deadline) == std::cv_status::timeout) {
                lock.unlock();  // 20261031 ZJH 先放锁，免得持锁去取队列
                return m_pImpl->queue.popFront(pOut);   // 超时前最后再看一眼
            }
        }
        if (m_pImpl->queue.popFront(pOut)) return true;  // 20261031 ZJH 被唤醒后再看队列：有货就返回，没有（虚假唤醒）继续等
    }
}

// 20261031 ZJH （Qt 线程上）按工位名与节点名找流程节点。找不到返回空指针并写原因（列出可选项）
FlowNode* HostCore::Impl::findNodeOnThread(const QString& strStation, const QString& strNode,
                                           QString* pErr) {
    // 20261031 ZJH 还没打开方案
    if (!pSolution) {
        *pErr = QStringLiteral("尚未打开方案");  // 20261031 ZJH 写出原因：尚未打开方案
        return nullptr;                    // 20261031 ZJH 返回空指针
    }
    StationDef* pStation = pSolution->station(strStation);  // 20261031 ZJH 按名字找工位
    // 20261031 ZJH 工位不存在：写出原因并列出可用工位名
    if (!pStation) {
        QStringList names;  // 20261031 ZJH 收集全部工位名
        for (const StationDef& def : pSolution->stations) names << def.strName;  // 20261031 ZJH 逐个工位收集名字
        // 20261031 ZJH 写出原因：没有该工位，附可用工位
        *pErr = QStringLiteral("没有工位「%1」；可用工位：%2")
                    .arg(strStation, names.join(QStringLiteral("、")));
        return nullptr;  // 20261031 ZJH 返回空指针
    }
    // 20261031 ZJH 在该工位的流程里按名字找节点
    for (FlowNode& node : pStation->flow.nodes) {
        if (node.strName == strNode) return &node;  // 20261031 ZJH 名字匹配：返回这个节点
    }
    QStringList names;  // 20261031 ZJH 没找到：下面收集可用节点名
    for (const FlowNode& node : pStation->flow.nodes) names << node.strName;  // 20261031 ZJH 逐个节点收集名字
    // 20260913 ZJH 把可选项列出来。只说「没有这个节点」的话，现场分不清是名字打错了
    // 还是这一版方案里本来就没有它
    *pErr = QStringLiteral("工位「%1」里没有节点「%2」；可用节点：%3")
                .arg(strStation, strNode, names.join(QStringLiteral("、")));
    return nullptr;  // 20261031 ZJH 返回空指针（调用方据 pErr 报错）
}

// 20261031 ZJH 读一个参数的当前值（字符串）。返回成功、找不到或失败三种结果，原因写进 pErr
HostCore::ParamRc HostCore::paramGet(const QString& strStation, const QString& strNode,
                                     const QString& strKey, QString* pOut, QString* pErr) {
    ParamRc rc = ParamRc::Failed;  // 20261031 ZJH 结果码，缺省为失败
    QString strErr;                // 20261031 ZJH Qt 线程上产生的错误文本
    QString strVal;                // 20261031 ZJH 读到的参数值
    // 20261031 ZJH 编组到 Qt 线程读参数，编组本身失败说明宿主没起
    if (!invokeSync([&] {
            FlowNode* pNode = m_pImpl->findNodeOnThread(strStation, strNode, &strErr);  // 20261031 ZJH 按工位名与节点名找流程节点
            if (!pNode) { rc = ParamRc::NotFound; return; }  // 20261031 ZJH 节点没找到：结果码置为找不到并结束
            // 20261031 ZJH 参数集里没有这个键：再查规格表，规格里有就取缺省值
            if (!pNode->params.contains(strKey)) {
                // 20260913 ZJH 键不在参数集里时再问一次规格表：方案 JSON 常常只写了改过的那几个键，
                // 没写的那些用的是规格缺省值，此时「取得到」才是对的行为
                const auto specs = m_pImpl->pRegistry
                                       ? m_pImpl->pRegistry->paramSpecs(pNode->strType)
                                       : QVector<abi::ParamSpec>{};
                // 20261031 ZJH 在规格表里按键名找
                for (const abi::ParamSpec& sp : specs) {
                    // 20261031 ZJH 找到同名规格
                    if (sp.strKey == strKey) {
                        strVal = sp.varDefault.toString();  // 20261031 ZJH 取规格的缺省值转成字符串
                        rc     = ParamRc::Ok;               // 20261031 ZJH 结果码：成功
                        return;  // 20261031 ZJH 取到了，结束这次编组
                    }
                }
                QStringList keys;  // 20261031 ZJH 规格里也没有：收集可用键名
                for (const abi::ParamSpec& sp : specs) keys << sp.strKey;  // 20261031 ZJH 逐个收集规格键名
                // 20261031 ZJH 写出原因：节点没有这个参数，附可用参数
                strErr = QStringLiteral("节点「%1」（类型 %2）没有参数「%3」；可用参数：%4")
                             .arg(strNode, pNode->strType, strKey, keys.join(QStringLiteral("、")));
                rc     = ParamRc::NotFound;  // 20261031 ZJH 结果码：找不到
                return;                      // 20261031 ZJH 结束这次编组
            }
            strVal = pNode->params.value(strKey).toString();  // 20261031 ZJH 参数集里有这个键：取它当前的值
            rc     = ParamRc::Ok;            // 20261031 ZJH 结果码：成功
        })) {
        if (pErr) *pErr = QStringLiteral("宿主未启动");            // 20261031 ZJH 编组失败：原因是宿主未启动
        return ParamRc::Failed;              // 20261031 ZJH 返回失败
    }
    if (rc == ParamRc::Ok && pOut) *pOut = strVal;            // 20261031 ZJH 成功且调用方要值时写出参数值
    if (rc != ParamRc::Ok && pErr) *pErr = strErr;            // 20261031 ZJH 没成功且调用方要原因时写出原因
    return rc;  // 20261031 ZJH 返回结果码
}

// 20261031 ZJH 改一个参数的值（字符串交内核校验并钳制）。返回成功、找不到或失败，原因写进 pErr
HostCore::ParamRc HostCore::paramSet(const QString& strStation, const QString& strNode,
                                     const QString& strKey, const QString& strValue,
                                     QString* pErr) {
    ParamRc rc = ParamRc::Failed;  // 20261031 ZJH 结果码，缺省为失败
    QString strErr;                // 20261031 ZJH Qt 线程上产生的错误文本
    // 20261031 ZJH 编组到 Qt 线程改参，编组本身失败说明宿主没起
    if (!invokeSync([&] {
            FlowNode* pNode = m_pImpl->findNodeOnThread(strStation, strNode, &strErr);  // 20261031 ZJH 按工位名与节点名找流程节点
            if (!pNode) { rc = ParamRc::NotFound; return; }  // 20261031 ZJH 节点没找到：结果码置为找不到并结束
            // 20260913 ZJH 键必须在**规格表**里。不查这一步的话，写错的键会被当成新参数存进去，
            // 算子根本不读它，而上位机看到的是「设置成功了但没生效」——最难查的那种
            const auto specs = m_pImpl->pRegistry ? m_pImpl->pRegistry->paramSpecs(pNode->strType)
                                                  : QVector<abi::ParamSpec>{};
            bool bKnown = false;  // 20261031 ZJH 这个键是否在规格表里
            // 20261031 ZJH 在规格表里按键名找
            for (const abi::ParamSpec& sp : specs) {
                if (sp.strKey == strKey) { bKnown = true; break; }  // 20261031 ZJH 找到就标记已知并停止查找
            }
            // 20261031 ZJH 规格里没有这个键：拒绝写入，报找不到
            if (!bKnown) {
                QStringList keys;  // 20261031 ZJH 收集规格里的可用键名
                for (const abi::ParamSpec& sp : specs) keys << sp.strKey;  // 20261031 ZJH 逐个收集规格键名
                // 20261031 ZJH 写出原因：节点没有这个参数，附可用参数
                strErr = QStringLiteral("节点「%1」（类型 %2）没有参数「%3」；可用参数：%4")
                             .arg(strNode, pNode->strType, strKey, keys.join(QStringLiteral("、")));
                rc     = ParamRc::NotFound;  // 20261031 ZJH 结果码：找不到
                return;                      // 20261031 ZJH 结束这次编组
            }
            // 20260913 ZJH 值一律以**字符串**交给内核，由 ParamSet::validate 按 ParamSpec 的类型
            // 转换与钳制。**绝不在这里自己按类型分支去转**——那等于把内核的校验逻辑抄一遍，
            // 两份迟早不一致，而不一致的表现是「界面改得动、接口改不动」这类灵异现象
            QStringList corrections;
            // 20261031 ZJH 交给方案改参，由内核按规格校验并钳制。不合法时失败，原因写进 strErr，钳制修正记进 corrections
            if (!m_pImpl->pSolution->setParam(strStation, strNode, strKey, QVariant(strValue),
                                              *m_pImpl->pRegistry, &strErr, &corrections)) {
                rc = ParamRc::Failed;  // 20261031 ZJH 结果码：值不合法等原因导致失败
                return;                // 20261031 ZJH 结束这次编组
            }
            // 20261031 ZJH 值被钳制修正过：记一条日志
            if (!corrections.isEmpty()) {
                // 20261031 ZJH 把修正的内容写进日志
                QZ_LOGI("Host", QStringLiteral("改参被修正：%1").arg(corrections.join(QStringLiteral("; "))));
            }
            rc = ParamRc::Ok;  // 20261031 ZJH 结果码：成功
        })) {
        if (pErr) *pErr = QStringLiteral("宿主未启动");  // 20261031 ZJH 编组失败：原因是宿主未启动
        return ParamRc::Failed;                     // 20261031 ZJH 返回失败
    }
    if (rc != ParamRc::Ok && pErr) *pErr = strErr;  // 20261031 ZJH 没成功且调用方要原因时写出原因
    return rc;  // 20261031 ZJH 返回结果码
}
}   // namespace quartz::host
