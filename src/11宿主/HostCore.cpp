// 20260913 ZJH 宿主核心的实现。启动序列**逐条照抄 HeadlessRunner::run 的既有次序**，
// 不自创——那个次序是想清楚过的（崩溃守卫要最早装、日志要垫底停）。
#include "HostCore.h"

#include "CameraPluginHost.h"
#include "CrashGuard.h"
#include "Foundation.h"
#include "HalconEngine.h"
#include "Logger.h"
#include "Paths.h"
#include "PluginHost.h"
#include "SolutionAssembler.h"
#include "ToolPluginAbi.h"
#include "ToolRegistry.h"
#include "Watchdog.h"

#include <QFileInfo>
#include <QGuiApplication>
#include <QObject>
#include <QThread>
#include <atomic>
#include <chrono>
#include <future>
#include <mutex>
#include <thread>

#include <windows.h>

namespace quartz::host {

using namespace quartz::foundation;
using namespace quartz::vision;

namespace {

// 20260913 ZJH QGuiApplication 要求 argc 是**左值**且活得比它久，argv 同理。
// 放静态区最省心；线程函数的局部变量在 exec() 期间虽然也活着，但一旦将来有人把
// 构造挪进子作用域就会变成悬垂，静态区没有这个隐患
int   s_argc    = 1;
char  s_arg0[]  = "quartz_host";
char* s_argv[]  = {s_arg0, nullptr};

}   // namespace

// 20260913 ZJH 取**本 DLL** 的所在目录。不能用 QCoreApplication::applicationDirPath()——
// 那给的是宿主 EXE 的目录，而上位机的 exe 通常不在 Quartz 的安装目录里。
// GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS 拿本函数的地址反查模块，是「我自己是哪个 DLL」的标准问法
QString HostCore::dllDirectory() {
    HMODULE hMod = nullptr;
    if (!::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS
                                  | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              reinterpret_cast<LPCWSTR>(&HostCore::dllDirectory), &hMod)) {
        return QString();   // 拿不到就交空串，调用方回退到默认
    }
    wchar_t szPath[MAX_PATH] = {0};
    const DWORD nLen = ::GetModuleFileNameW(hMod, szPath, MAX_PATH);
    if (nLen == 0 || nLen >= MAX_PATH) return QString();
    return QFileInfo(QString::fromWCharArray(szPath, static_cast<int>(nLen))).absolutePath();
}

struct HostCore::Impl {
    std::thread                     thread;
    std::atomic<bool>               bRunning{false};

    // 20260913 ZJH invokeSync 的编组落点。线程里建、线程退出前清空；
    // 跨线程读写它必须加锁，否则 stop() 与线程收尾会打架
    QObject*                        pCtx = nullptr;
    std::mutex                      mtxCtx;

    // 20260913 ZJH 内核四件套。全部在 Qt 线程上建、在 Qt 线程上销毁——
    // 它们内部有 QObject 与线程亲和性，跨线程析构是未定义行为
    std::unique_ptr<ToolRegistry>        pRegistry;
    std::unique_ptr<PluginHost>          pPluginHost;
    std::unique_ptr<CameraPluginHost>    pCamHost;
    std::unique_ptr<app::SolutionAssembler> pAssembler;

    // 20260913 ZJH 线程函数。就绪或失败都通过 prom 交回给 start()；
    // 成功交空串，失败交人读的原因
    void threadMain(QString strRoot, std::promise<QString> prom);
};

void HostCore::Impl::threadMain(QString strRoot, std::promise<QString> prom) {
    bool bPromSet = false;
    // 20260913 ZJH 只许兑现一次：兑现两次 std::promise 会抛 future_error
    auto settle = [&prom, &bPromSet](const QString& strMsg) {
        if (!bPromSet) { prom.set_value(strMsg); bPromSet = true; }
    };

    try {
        const QString strDllDir = HostCore::dllDirectory();

        // 20260913 ZJH 建 QGuiApplication **之前**必须做完这三件事：
        //   ① 走 offscreen 平台插件——DLL 里没有窗口，但烧叠加图的文字要字体数据库，
        //      而字体数据库要平台插件。缺 qoffscreen.dll 时进程会在构造处**静默挂死**
        //      （无错误、无日志，CLAUDE.md 陷阱 #8），所以部署步骤必须拷它；
        //   ② 平台插件的搜索路径要指到 DLL 自己旁边，否则上位机 exe 在别处时找不到；
        //   ③ 其余 Qt 插件同理。三条都用「用户没设才设」，留出现场覆盖的余地
        if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
        if (!strDllDir.isEmpty()) {
            if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM_PLUGIN_PATH")) {
                qputenv("QT_QPA_PLATFORM_PLUGIN_PATH", (strDllDir + QStringLiteral("/platforms")).toUtf8());
            }
            QCoreApplication::addLibraryPath(strDllDir);
        }

        QGuiApplication app(s_argc, s_argv);

        // 20260913 ZJH root 缺省用 DLL 目录而不是 Paths 自己的默认（那是 applicationDirPath，
        // 在 DLL 场景下指向宿主 EXE）。传了 root 就用传进来的
        Paths::setRoot(strRoot.isEmpty() ? strDllDir : strRoot);

        QString strErr;
        if (!Paths::ensureDir(Paths::logs(), &strErr)) {
            settle(QStringLiteral("建日志目录失败：%1").arg(strErr));
            return;
        }

        CrashGuardConfig crashCfg;
        crashCfg.strCrashDir    = Paths::logs() + QStringLiteral("/crash");
        crashCfg.contextProvider = [] { return QStringLiteral("host"); };
        if (!CrashGuard::install(crashCfg, &strErr)) {
            // 20260913 ZJH 崩溃守卫装不上不致命：它只影响出事后有没有 dump，不影响能不能跑
            QZ_LOGW("Host", QStringLiteral("崩溃守卫未装上：%1").arg(strErr));
        }

        // 20260913 ZJH ABI 指纹对不上就**立刻停**。插件与主程序的结构布局不一致时谁都不报错、
        // 直接静默 UB，比启动失败难查一万倍
        const QString strAbiDiff = abi::fingerprintDiff(abi::makeFingerprint("host", versionString()),
                                                        abi::abiSelfFingerprint());
        if (!strAbiDiff.isEmpty()) {
            settle(QStringLiteral("ABI 指纹不一致：%1").arg(strAbiDiff));
            return;
        }

        LoggerConfig logCfg;
        logCfg.strDir = Paths::logs();
        if (!Logger::instance().start(logCfg, &strErr)) {
            settle(QStringLiteral("日志启动失败：%1").arg(strErr));
            return;
        }
        Watchdog::instance().start(500);

        if (!HalconEngine::init(&strErr)) {
            settle(QStringLiteral("HALCON 初始化失败（检查运行时与许可）：%1").arg(strErr));
            return;
        }

        pRegistry   = std::make_unique<ToolRegistry>();
        pPluginHost = std::make_unique<PluginHost>();
        const int nTools = pPluginHost->loadAll(Paths::pluginsTools(), *pRegistry);

        pCamHost = std::make_unique<CameraPluginHost>();
        const int nCams  = pCamHost->loadAll(Paths::pluginsCameras());

        pAssembler = std::make_unique<app::SolutionAssembler>(*pRegistry, pCamHost.get());

        QZ_LOGI("Host", QStringLiteral("宿主就绪 root=%1 tools=%2 cameras=%3")
                            .arg(Paths::root()).arg(nTools).arg(nCams));

        // 20260913 ZJH 编组落点。它必须活到 exec() 返回之后才清——invokeSync 随时可能来
        QObject ctx;
        {
            std::lock_guard<std::mutex> lock(mtxCtx);
            pCtx = &ctx;
        }
        bRunning.store(true);
        settle(QString());   // 就绪，放 start() 走

        app.exec();

        // 20260913 ZJH 收尾。次序反着来：先摘编组落点（此后 invokeSync 一律返回 false），
        // 再销毁内核四件套——它们都有 QObject，必须死在**建它们的这条线程**上
        bRunning.store(false);
        {
            std::lock_guard<std::mutex> lock(mtxCtx);
            pCtx = nullptr;
        }
        pAssembler.reset();
        pCamHost.reset();
        pPluginHost.reset();
        pRegistry.reset();
    } catch (const std::exception& e) {
        bRunning.store(false);
        settle(QStringLiteral("启动时抛出异常：%1").arg(QString::fromUtf8(e.what())));
    } catch (...) {
        bRunning.store(false);
        settle(QStringLiteral("启动时抛出未知异常"));
    }
}

HostCore::HostCore() : m_pImpl(std::make_unique<Impl>()) {}

HostCore::~HostCore() { stop(); }

bool HostCore::start(const QString& strRoot, QString* pErr) {
    // 20260913 ZJH 重复 start 一律拒绝：悄悄起第二条线程会让 stop() 只停掉其中一条
    if (m_pImpl->thread.joinable()) {
        if (pErr) *pErr = QStringLiteral("已经启动过了");
        return false;
    }

    std::promise<QString> prom;
    std::future<QString>  fut = prom.get_future();
    m_pImpl->thread = std::thread(&Impl::threadMain, m_pImpl.get(), strRoot, std::move(prom));

    // 20260913 ZJH 上限 30 s：插件加载与 HALCON 自检在冷启动的机器上要十几秒，留一倍余量。
    // 等不到就说清是「卡住」而不是「失败」——两者的现场处置完全不同
    if (fut.wait_for(std::chrono::seconds(30)) != std::future_status::ready) {
        if (pErr) *pErr = QStringLiteral("启动超时（30 秒）：Qt 线程没有就绪，"
                                         "多半是缺 platforms/qoffscreen.dll 导致构造处静默挂死");
        m_pImpl->thread.detach();   // 挂死的线程 join 不回来，只能弃掉
        return false;
    }

    const QString strMsg = fut.get();
    if (!strMsg.isEmpty()) {
        // 20260913 ZJH 启动失败：线程自己会走完 threadMain 返回，这里 join 干净
        if (m_pImpl->thread.joinable()) m_pImpl->thread.join();
        if (pErr) *pErr = strMsg;
        return false;
    }
    return true;
}

void HostCore::stop() {
    if (!m_pImpl->thread.joinable()) return;

    // 20260913 ZJH 让事件循环退出。quit() 必须在 Qt 线程上调，所以走队列投递。
    // 取 pCtx 要加锁——线程可能正好在收尾把它清掉
    {
        std::lock_guard<std::mutex> lock(m_pImpl->mtxCtx);
        if (m_pImpl->pCtx) {
            QMetaObject::invokeMethod(m_pImpl->pCtx, [] { QCoreApplication::quit(); },
                                      Qt::QueuedConnection);
        }
    }
    m_pImpl->thread.join();

    // 20260913 ZJH 底座显式停机必须在**线程 join 之后**：Logger 一停，上面那些收尾日志就没人写了。
    // 顺序由 Foundation.h 的注释钉死，别换
    shutdownFoundation();
}

bool HostCore::isRunning() const { return m_pImpl->bRunning.load(); }

bool HostCore::invokeSync(const std::function<void()>& fn) {
    std::lock_guard<std::mutex> lock(m_pImpl->mtxCtx);
    if (!m_pImpl->pCtx) return false;   // 线程没在跑

    // 20260913 ZJH BlockingQueuedConnection 从**同一条线程**调必死锁。本设计里调用方永远是
    // 上位机线程，走不到这一支；留着是为了将来有人从 Qt 线程内部复用 invokeSync 时不至于挂死
    if (QThread::currentThread() == m_pImpl->pCtx->thread()) {
        fn();
        return true;
    }
    return QMetaObject::invokeMethod(m_pImpl->pCtx, fn, Qt::BlockingQueuedConnection);
}

}   // namespace quartz::host
