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
#include "Flow.h"
#include "FrameQueue.h"
#include "SimCamera.h"
#include "Solution.h"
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
#include <condition_variable>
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
    std::unique_ptr<IoPluginHost>        pIoHost;   // 20260929 ZJH M9 C6b：IO 卡与光源控制器插件宿主（装配器之前建、之后毁）
    std::unique_ptr<app::SolutionAssembler> pAssembler;
    // 20260913 ZJH **必须声明在 pAssembler 之后**：bindSolution 往 Solution 里装了一个裸捕获
    // 装配器 this 的回调，所以装配器要比方案活得久。成员逆序析构，方案先死，正好
    std::unique_ptr<Solution>               pSolution;
    QString                                 strRecipePath;

    // 20260913 ZJH 结果队列。**不是** unique_ptr：它必须在 HostCore 一造出来就可用，
    // 因为发布回调可能在 Qt 线程刚起来的那一瞬就被调到
    HostResultQueue                         queue{4};
    // 20260913 ZJH poll 的等待点。工位线程入队后敲它，上位机线程在这里睡够超时就醒。
    // 不用忙等：产线上 poll 的调用频率就是节拍频率，忙等会白烧一个核
    std::condition_variable                 cvResult;
    std::mutex                              mtxResult;

    // 20260913 ZJH 线程函数。就绪或失败都通过 prom 交回给 start()；
    // 成功交空串，失败交人读的原因
    void threadMain(QString strRoot, std::promise<QString> prom);

    // ---- 下面三个只许在 Qt 线程上跑，由公开动词经 invokeSync 调进来 ----
    bool openRecipeOnThread(const QString& strPath, QString* pErr);
    bool startAllOnThread(QString* pErr);
    bool triggerOnThread(const QString& strStation, QString* pErr);
    // 20260913 ZJH 定位一个节点。找不到时 pErr 说清是工位不存在还是节点不存在，并列出可选项
    FlowNode* findNodeOnThread(const QString& strStation, const QString& strNode, QString* pErr);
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

        pIoHost = std::make_unique<IoPluginHost>();
        pIoHost->loadAll(Paths::pluginsIo());
        pAssembler = std::make_unique<app::SolutionAssembler>(*pRegistry, pCamHost.get());
        pAssembler->setIoHost(pIoHost.get());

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
        // 20260913 ZJH 队列里每条都钉着一块帧池块，必须在相机与池之前放掉
        queue.clear();
        pSolution.reset();   // 20260913 ZJH 必须先于装配器：它存着裸捕获装配器 this 的回调
        pAssembler.reset();
        pIoHost.reset();   // 20260929 ZJH M9 C6b：装配器（持 IO 设备）先毁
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
        // 20260913 ZJH 失败路径也要停底座。启动序列在 HALCON 那一步失败时，日志已经起来了；
        // 不停的话那条日志线程会一直挂着，而上位机很可能会重试 qz_create（等加密狗、等许可服务）。
        // shutdownFoundation 对没启动过的单例是安全的，所以这里无条件调
        shutdownFoundation();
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
        fn();
        return true;
    }
    return QMetaObject::invokeMethod(m_pImpl->pCtx, fn, Qt::BlockingQueuedConnection);
}


// ---- 线程内动词。只许在 Qt 线程上跑 ----

bool HostCore::Impl::openRecipeOnThread(const QString& strPath, QString* pErr) {
    if (!pAssembler) {
        *pErr = QStringLiteral("宿主未就绪");
        return false;
    }

    // 20260913 ZJH 换型：先停下来。build() 开局就会清空全部容器，工位线程还在跑的时候被抽掉
    // 底下的对象图必崩，所以停在前面，不能指望 build() 自己处理
    if (pAssembler->started()) pAssembler->stopAll();

    auto pNew = std::make_unique<Solution>();
    if (!pNew->load(strPath, pErr)) {
        // 20260913 ZJH **装载失败：旧方案原封不动**。这一步只碰文件，没动过装配器，
        // 所以「换型时新文件是坏的」不该把正在跑的产线搞没
        return false;
    }

    SimCameraConfig camTemplate;
    // 20260913 ZJH 池块数与无头一致：一台相机可能喂多条队列
    camTemplate.nPoolBlocks = kDefaultFrameQueueCapacity * 2 + 4;

    if (!pAssembler->build(*pNew, camTemplate, pErr)) {
        // 20260913 ZJH **装配失败：旧方案已经没了**。build() 开局就清空了容器，旧工位与旧相机
        // 此刻已被拆掉，装配器是空的。这时候如果还报告「旧方案仍在」，上位机会以为
        // start() 能把产线拉起来，而实际上一个工位都没有——那种谎比失败本身更难查。
        // 老老实实清干净，此后 recipePath() 交空串
        pSolution.reset();
        strRecipePath.clear();
        return false;
    }

    pAssembler->bindSolution(*pNew);
    // 20260913 ZJH 换型后旧结果一律作废：它们量的是上一个型号的零件，
    // 还留在队列里等着被 poll 出去是错的。顺带把旧帧池块放掉
    queue.clear();
    // 20260913 ZJH 发布回调**在工位线程上执行**。这里只做入队——绝不烧图、绝不拷像素，
    // 那些会拖慢工位线程，而产线节拍就是被它决定的。烧图留到上位机真的来要图的时候（Task 5）
    pAssembler->setPublisher([this](const vision::RunRecord& rec) {
        queue.push(rec);
        {
            std::lock_guard<std::mutex> lock(mtxResult);
        }
        cvResult.notify_all();
    });
    // 20260913 ZJH 旧 Solution 在这一行被析构，而装配器还活着——次序正是 bindSolution 要求的
    pSolution     = std::move(pNew);
    strRecipePath = strPath;
    return true;
}

bool HostCore::Impl::startAllOnThread(QString* pErr) {
    if (!pAssembler) {
        *pErr = QStringLiteral("宿主未就绪");
        return false;
    }
    if (!pSolution) {
        *pErr = QStringLiteral("尚未打开方案：请先调 qz_open_recipe");
        return false;
    }
    if (pAssembler->started()) return true;   // 20260913 ZJH 幂等：重复 start 不算错
    return pAssembler->startAll(pErr);
}

// ---- 公开动词。每个都自己编组 ----

bool HostCore::openRecipe(const QString& strPath, QString* pErr) {
    QString strErr;
    bool    bOk = false;
    if (!invokeSync([&] { bOk = m_pImpl->openRecipeOnThread(strPath, &strErr); })) {
        if (pErr) *pErr = QStringLiteral("宿主未启动");
        return false;
    }
    if (!bOk && pErr) *pErr = strErr;
    return bOk;
}

QString HostCore::recipePath() {
    QString str;
    invokeSync([&] { str = m_pImpl->strRecipePath; });
    return str;
}

QStringList HostCore::stationNames() {
    QStringList list;
    invokeSync([&] {
        if (m_pImpl->pAssembler) list = m_pImpl->pAssembler->stationNames();
    });
    return list;
}

bool HostCore::startAll(QString* pErr) {
    QString strErr;
    bool    bOk = false;
    if (!invokeSync([&] { bOk = m_pImpl->startAllOnThread(&strErr); })) {
        if (pErr) *pErr = QStringLiteral("宿主未启动");
        return false;
    }
    if (!bOk && pErr) *pErr = strErr;
    return bOk;
}

void HostCore::stopAll() {
    invokeSync([&] {
        if (m_pImpl->pAssembler && m_pImpl->pAssembler->started()) m_pImpl->pAssembler->stopAll();
    });
}

bool HostCore::isStarted() {
    bool bStarted = false;
    invokeSync([&] { bStarted = m_pImpl->pAssembler && m_pImpl->pAssembler->started(); });
    return bStarted;
}


bool HostCore::Impl::triggerOnThread(const QString& strStation, QString* pErr) {
    if (!pAssembler) {
        *pErr = QStringLiteral("宿主未就绪");
        return false;
    }
    if (!pAssembler->started()) {
        *pErr = QStringLiteral("尚未启动：请先调 qz_start");
        return false;
    }
    StationRunner* pRunner = pAssembler->runner(strStation);
    if (!pRunner) {
        // 20260913 ZJH 把可用工位一并列出来。只说「找不到」的话，现场分不清是名字打错了
        // 还是这个工位根本没装配上（比如它是 slave: 执行器）
        *pErr = QStringLiteral("没有工位「%1」；可用工位：%2")
                    .arg(strStation, pAssembler->stationNames().join(QStringLiteral("、")));
        return false;
    }
    if (!pRunner->softTrigger()) {
        *pErr = QStringLiteral("工位「%1」软触发被拒：触发模式不是 Software，或该工位已停")
                    .arg(strStation);
        return false;
    }
    return true;
}

bool HostCore::trigger(const QString& strStation, QString* pErr) {
    QString strErr;
    bool    bOk = false;
    if (!invokeSync([&] { bOk = m_pImpl->triggerOnThread(strStation, &strErr); })) {
        if (pErr) *pErr = QStringLiteral("宿主未启动");
        return false;
    }
    if (!bOk && pErr) *pErr = strErr;
    return bOk;
}

HostResultQueue& HostCore::queue() { return m_pImpl->queue; }

bool HostCore::pollResult(HostResultQueue::Entry* pOut, int nTimeoutMs) {
    // 20260913 ZJH 先看一眼再睡：队里已经有货时不该白等一次唤醒
    if (m_pImpl->queue.popFront(pOut)) return true;
    if (nTimeoutMs <= 0) return false;

    // 20260913 ZJH 按**绝对期限**循环等，不是 wait_for 等一次就算数——
    // 条件变量可以虚假唤醒，等一次就返回会让 poll 提前交白卷，
    // 上位机看到的是「明明触发了却没结果」
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(nTimeoutMs);
    while (true) {
        {
            std::unique_lock<std::mutex> lock(m_pImpl->mtxResult);
            if (m_pImpl->cvResult.wait_until(lock, deadline) == std::cv_status::timeout) {
                lock.unlock();
                return m_pImpl->queue.popFront(pOut);   // 超时前最后再看一眼
            }
        }
        if (m_pImpl->queue.popFront(pOut)) return true;
    }
}

FlowNode* HostCore::Impl::findNodeOnThread(const QString& strStation, const QString& strNode,
                                           QString* pErr) {
    if (!pSolution) {
        *pErr = QStringLiteral("尚未打开方案");
        return nullptr;
    }
    StationDef* pStation = pSolution->station(strStation);
    if (!pStation) {
        QStringList names;
        for (const StationDef& def : pSolution->stations) names << def.strName;
        *pErr = QStringLiteral("没有工位「%1」；可用工位：%2")
                    .arg(strStation, names.join(QStringLiteral("、")));
        return nullptr;
    }
    for (FlowNode& node : pStation->flow.nodes) {
        if (node.strName == strNode) return &node;
    }
    QStringList names;
    for (const FlowNode& node : pStation->flow.nodes) names << node.strName;
    // 20260913 ZJH 把可选项列出来。只说「没有这个节点」的话，现场分不清是名字打错了
    // 还是这一版方案里本来就没有它
    *pErr = QStringLiteral("工位「%1」里没有节点「%2」；可用节点：%3")
                .arg(strStation, strNode, names.join(QStringLiteral("、")));
    return nullptr;
}

HostCore::ParamRc HostCore::paramGet(const QString& strStation, const QString& strNode,
                                     const QString& strKey, QString* pOut, QString* pErr) {
    ParamRc rc = ParamRc::Failed;
    QString strErr;
    QString strVal;
    if (!invokeSync([&] {
            FlowNode* pNode = m_pImpl->findNodeOnThread(strStation, strNode, &strErr);
            if (!pNode) { rc = ParamRc::NotFound; return; }
            if (!pNode->params.contains(strKey)) {
                // 20260913 ZJH 键不在参数集里时再问一次规格表：方案 JSON 常常只写了改过的那几个键，
                // 没写的那些用的是规格缺省值，此时「取得到」才是对的行为
                const auto specs = m_pImpl->pRegistry
                                       ? m_pImpl->pRegistry->paramSpecs(pNode->strType)
                                       : QVector<abi::ParamSpec>{};
                for (const abi::ParamSpec& sp : specs) {
                    if (sp.strKey == strKey) {
                        strVal = sp.varDefault.toString();
                        rc     = ParamRc::Ok;
                        return;
                    }
                }
                QStringList keys;
                for (const abi::ParamSpec& sp : specs) keys << sp.strKey;
                strErr = QStringLiteral("节点「%1」（类型 %2）没有参数「%3」；可用参数：%4")
                             .arg(strNode, pNode->strType, strKey, keys.join(QStringLiteral("、")));
                rc     = ParamRc::NotFound;
                return;
            }
            strVal = pNode->params.value(strKey).toString();
            rc     = ParamRc::Ok;
        })) {
        if (pErr) *pErr = QStringLiteral("宿主未启动");
        return ParamRc::Failed;
    }
    if (rc == ParamRc::Ok && pOut) *pOut = strVal;
    if (rc != ParamRc::Ok && pErr) *pErr = strErr;
    return rc;
}

HostCore::ParamRc HostCore::paramSet(const QString& strStation, const QString& strNode,
                                     const QString& strKey, const QString& strValue,
                                     QString* pErr) {
    ParamRc rc = ParamRc::Failed;
    QString strErr;
    if (!invokeSync([&] {
            FlowNode* pNode = m_pImpl->findNodeOnThread(strStation, strNode, &strErr);
            if (!pNode) { rc = ParamRc::NotFound; return; }
            // 20260913 ZJH 键必须在**规格表**里。不查这一步的话，写错的键会被当成新参数存进去，
            // 算子根本不读它，而上位机看到的是「设置成功了但没生效」——最难查的那种
            const auto specs = m_pImpl->pRegistry ? m_pImpl->pRegistry->paramSpecs(pNode->strType)
                                                  : QVector<abi::ParamSpec>{};
            bool bKnown = false;
            for (const abi::ParamSpec& sp : specs) {
                if (sp.strKey == strKey) { bKnown = true; break; }
            }
            if (!bKnown) {
                QStringList keys;
                for (const abi::ParamSpec& sp : specs) keys << sp.strKey;
                strErr = QStringLiteral("节点「%1」（类型 %2）没有参数「%3」；可用参数：%4")
                             .arg(strNode, pNode->strType, strKey, keys.join(QStringLiteral("、")));
                rc     = ParamRc::NotFound;
                return;
            }
            // 20260913 ZJH 值一律以**字符串**交给内核，由 ParamSet::validate 按 ParamSpec 的类型
            // 转换与钳制。**绝不在这里自己按类型分支去转**——那等于把内核的校验逻辑抄一遍，
            // 两份迟早不一致，而不一致的表现是「界面改得动、接口改不动」这类灵异现象
            QStringList corrections;
            if (!m_pImpl->pSolution->setParam(strStation, strNode, strKey, QVariant(strValue),
                                              *m_pImpl->pRegistry, &strErr, &corrections)) {
                rc = ParamRc::Failed;
                return;
            }
            if (!corrections.isEmpty()) {
                QZ_LOGI("Host", QStringLiteral("改参被修正：%1").arg(corrections.join(QStringLiteral("; "))));
            }
            rc = ParamRc::Ok;
        })) {
        if (pErr) *pErr = QStringLiteral("宿主未启动");
        return ParamRc::Failed;
    }
    if (rc != ParamRc::Ok && pErr) *pErr = strErr;
    return rc;
}
}   // namespace quartz::host
