#include "CrashGuard.h"
#include "Clock.h"
#include "Logger.h"
#include "Paths.h"
#include "Watchdog.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <atomic>
#include <cstdlib>
#include <exception>
#include <mutex>
#include <string>
#include <windows.h>
#include <dbghelp.h>

namespace quartz::foundation {
namespace {

std::atomic<bool> g_bInstalled{false};  // 20261031 ZJH 钩子是否已装，装好后配置冻结
std::atomic<bool> g_bHandling{false};   // 20260902 ZJH 崩溃处理里再崩就直接放行，避免递归
// 20260929 ZJH 规范审查 P0-6：组合根注入的异常描述函数（认得 HALCON）。原子函数指针：崩溃线程无锁读，不涉及分配
std::atomic<CrashGuard::ExceptionDescriber> g_fnDescriber{nullptr};
std::mutex        g_installMutex;   // 20260902 ZJH 只串行化 configure/install 这两个写方；崩溃路径读配置不加锁，靠头文件里的启动契约保证

// 20260902 ZJH 配置故意泄漏（终审 I4）：CrashGuardConfig 里有 QString 与 std::function，都是有析构的。
// 崩溃最可能发生在静态析构期（各家单例正在拆），命名空间静态那时可能已经析构，崩溃线程再读它就是读已析构对象。
// 换成函数内静态指针、永不 delete：进程整个生命周期里它都是有效的，代价是进程退出时少还一小块内存（OS 会收）
CrashGuardConfig& cfg() {
    static CrashGuardConfig* s_pCfg = new CrashGuardConfig;  // 20261031 ZJH 首次调用时 new 一份，永不 delete
    return *s_pCfg;  // 20261031 ZJH 返回那份泄漏的配置，静态析构期也还有效
}

// 20261031 ZJH 取崩溃目录（每次事件的时间戳目录建在它下面）
QString effectiveCrashDir() {
    // 20261031 ZJH 配置里没给目录就用日志目录下的 crash 子目录
    return cfg().strCrashDir.isEmpty() ? Paths::logs() + QStringLiteral("/crash") : cfg().strCrashDir;
}

// 20260902 ZJH 每次事件一个时间戳目录（含毫秒），dump 与遗言放一起，事后一眼对得上
QString stampDir() {
    // 20261031 ZJH 崩溃目录下按当前本地时刻（精确到毫秒）起子目录名
    const QString strDir = effectiveCrashDir() + QStringLiteral("/") + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"));
    QDir().mkpath(strDir);  // 20261031 ZJH 建目录，失败不拦：后面写文件失败会返回空路径
    return strDir;          // 20261031 ZJH 返回这次事件的目录
}

// 20261031 ZJH 在指定目录写一份 minidump，返回 dump 路径，失败返回空串
QString writeDumpInto(const QString& strDir, EXCEPTION_POINTERS* pEx, const QString& strTag) {
    const QString strPath = strDir + QStringLiteral("/") + strTag + QStringLiteral(".dmp");  // 20261031 ZJH dump 文件名用调用方给的标签
    const std::wstring wstrPath = strPath.toStdWString();  // 20261031 ZJH Win32 宽字符 API 要 UTF-16 路径
    // 20261031 ZJH 新建或覆盖 dump 文件，独占打开
    HANDLE hFile = CreateFileW(wstrPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return QString();   // 20261031 ZJH 文件建不了：没有 dump
    MINIDUMP_EXCEPTION_INFORMATION mei{};                  // 20261031 ZJH 告诉 dbghelp 是哪条线程、哪次异常
    mei.ThreadId = GetCurrentThreadId();                   // 20261031 ZJH 崩溃的就是当前线程
    mei.ExceptionPointers = pEx;  // 20261031 ZJH 异常现场（terminate 路径为空）
    mei.ClientPointers = FALSE;   // 20261031 ZJH 异常指针就在本进程里，不用跨进程读
    // 20260902 ZJH 带间接引用内存与线程信息：能看到崩溃线程栈上指针指向的对象，又不至于把整个堆都写进去
    const MINIDUMP_TYPE type = static_cast<MINIDUMP_TYPE>(MiniDumpWithIndirectlyReferencedMemory | MiniDumpScanMemory | MiniDumpWithThreadInfo);
    // 20261031 ZJH 写 dump：有异常现场时才带上异常信息
    const BOOL bOk = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), hFile, type, pEx ? &mei : nullptr, nullptr, nullptr);
    CloseHandle(hFile);                        // 20261031 ZJH 成败都先关句柄：独占打开着时下一行删不掉
    if (!bOk) DeleteFileW(wstrPath.c_str());   // 20260902 ZJH 写 dump 失败留下的 0 字节文件只会误导事后分析，删掉
    return bOk ? strPath : QString();          // 20261031 ZJH 成功返回 dump 路径，失败返回空串
}

// 20261031 ZJH 在指定目录写遗言文本：原因、时间、上下文、各线程心跳、最后 200 行日志
QString writeLastWordsInto(const QString& strDir, const QString& strReason) {
    const QString strPath = strDir + QStringLiteral("/lastwords.txt");  // 20261031 ZJH 遗言文件固定叫 lastwords.txt
    QFile f(strPath);  // 20261031 ZJH 遗言文件
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return QString();  // 20261031 ZJH 打不开就放弃，返回空串
    QString s;         // 20261031 ZJH 先拼好全文，最后一次写出
    s += QStringLiteral("reason: ") + strReason + QStringLiteral("\n");     // 20261031 ZJH 崩溃原因
    s += QStringLiteral("time: ") + QDateTime::currentDateTime().toString(Qt::ISODateWithMs) + QStringLiteral("\n");  // 20261031 ZJH 本地时间，精确到毫秒
    // 20261031 ZJH 上下文由组合根提供（当前方案名与版本一类），没配就写 none
    s += QStringLiteral("context: ") + (cfg().contextProvider ? cfg().contextProvider() : QStringLiteral("(none)")) + QStringLiteral("\n");
    s += QStringLiteral("threads (watchdog):\n");  // 20261031 ZJH 下面逐条列看门狗登记的线程
    const qint64 nNow = nowUs();                   // 20261031 ZJH 当前时刻，用来算各线程静默了多久
    QVector<Watchdog::WorkerStatus> vecWorkers;    // 20261031 ZJH 看门狗登记的线程快照
    // 20260902 ZJH 限时 200 ms：崩溃线程若正持有看门狗的锁，普通 snapshot 会把自己锁死，这里宁可少一段信息
    if (Watchdog::instance().trySnapshot(vecWorkers, 200)) {
        // 20261031 ZJH 每条线程写一行：名字、心跳周期、静默时长、状态
        for (const Watchdog::WorkerStatus& w : vecWorkers) {
            // 20261031 ZJH 静默时长 = 现在减去最后一次心跳，换算成毫秒
            s += QStringLiteral("  %1 period=%2ms silent=%3ms state=%4\n")
                     .arg(w.strName).arg(w.nPeriodMs).arg((nNow - w.nLastBeatUs) / 1000).arg(QLatin1String(Watchdog::stateName(w.state)));
        }
    } else {  // 20261031 ZJH 限时内拿不到看门狗的锁
        s += QStringLiteral("  (unavailable: watchdog lock held, maybe by the crashing thread)\n");  // 20261031 ZJH 注明这段缺失的原因
    }
    s += QStringLiteral("last log lines:\n");              // 20261031 ZJH 下面是最后 200 行日志
    QStringList ring;  // 20261031 ZJH 界面环形缓冲里的日志行快照
    if (Logger::instance().tryRingSnapshot(ring, 200)) {   // 20260902 ZJH 同上：写线程在 RingSink::write 里崩时不能再等它的锁
        const qsizetype nFrom = ring.size() > 200 ? ring.size() - 200 : 0;  // 20261031 ZJH 只取最后 200 行
        // 20261031 ZJH 逐行缩进两格写进遗言
        for (qsizetype i = nFrom; i < ring.size(); ++i) s += QStringLiteral("  ") + ring[i] + QStringLiteral("\n");
    } else {  // 20261031 ZJH 限时内拿不到日志的锁
        s += QStringLiteral("  (unavailable: logger lock held, maybe by the crashing thread)\n");  // 20261031 ZJH 注明这段缺失的原因
    }
    f.write(s.toUtf8());  // 20261031 ZJH 按 UTF-8 一次写出
    f.close();            // 20261031 ZJH 关文件落盘
    return strPath;       // 20261031 ZJH 返回遗言文件路径
}

// 20261031 ZJH 崩溃统一处理：新建时间戳目录，先写 dump 再写遗言
void handleCrash(EXCEPTION_POINTERS* pEx, const QString& strReason) {
    const QString strDir = stampDir();  // 20261031 ZJH 本次事件的目录
    writeDumpInto(strDir, pEx, pEx ? QStringLiteral("crash") : QStringLiteral("terminate"));   // 20260902 ZJH dump 先写：遗言用到 Qt 与堆，风险更高
    writeLastWordsInto(strDir, strReason);  // 20261031 ZJH 后写遗言文本
}

// 20261031 ZJH 进程级未处理异常过滤器：写 dump 与遗言后让进程退出
LONG WINAPI unhandledFilter(EXCEPTION_POINTERS* pEx) {
    if (g_bHandling.exchange(true)) return EXCEPTION_CONTINUE_SEARCH;  // 20261031 ZJH 已经在处理一次崩溃（处理里又崩）：直接放行
    // 20261031 ZJH 取异常码，拿不到异常记录时记 0
    const DWORD dwCode = (pEx && pEx->ExceptionRecord) ? pEx->ExceptionRecord->ExceptionCode : 0;
    // 20261031 ZJH 原因写成 8 位十六进制的异常码
    handleCrash(pEx, QStringLiteral("unhandled exception 0x%1").arg(static_cast<qulonglong>(dwCode), 8, 16, QLatin1Char('0')));
    return EXCEPTION_EXECUTE_HANDLER;   // 20260902 ZJH 让进程按异常码退出，不弹 WER 对话框
}

// 20261031 ZJH std::terminate 处理器：附上异常描述写 dump 与遗言，然后直接退出
[[noreturn]] void terminateHandler() {
    // 20260902 ZJH installForCurrentThread() 是无条件装的：进程若从未 install()，就没有崩溃目录也没有配置，
    // 这里直接 abort，行为与「没装过处理器」完全一致。有了这条兜底，线程什么时候装、装在 install 之前还是之后都不影响正确性
    if (!g_bInstalled.load()) std::abort();
    QString strReason = QStringLiteral("std::terminate");  // 20261031 ZJH 缺省原因，下面取得到异常对象再补上描述
    // 20260902 ZJH 工作线程逃逸的异常走到这里时还能取到异常对象：把 what() 附在原因里，
    // 事后一眼看出是哪条业务路径炸的（只有 dump 的话得开调试器才知道）
    try {
        // 20260929 ZJH 规范审查 P0-6：原来只分 std::exception / 其余两支，HALCON 异常只剩「non-std exception」；
        // 改走描述钩子（组合根注入的版本认得 HException，带上错误码与算子名）
        if (std::current_exception()) {
            const QString strWhat = CrashGuard::describeException(std::current_exception());   // 异常的一句话
            // 20261031 ZJH 描述为空时写「non-std exception」
            strReason += QStringLiteral(": ") + (strWhat.isEmpty() ? QStringLiteral("non-std exception") : strWhat);
        }
    } catch (...) {  // 20261031 ZJH 描述过程中又抛了
        // 20260902 ZJH what() 自己抛、或拼字符串时内存不够：原因退回裸 "std::terminate"，
        // 崩溃处理里绝不能再抛出去（那会二次进 terminate）
        strReason = QStringLiteral("std::terminate");
    }
    if (!g_bHandling.exchange(true)) handleCrash(nullptr, strReason);  // 20261031 ZJH 还没在处理崩溃才写，处理中再进来就跳过
    _exit(3);   // 20260902 ZJH 不走 abort()：abort 会再进一次报告流程，且可能弹框
}

}

// 20261031 ZJH 只记配置、不装钩子，装好钩子之后再调会被忽略
void CrashGuard::configure(const CrashGuardConfig& cfgNew) {
    std::lock_guard<std::mutex> lock(g_installMutex);  // 20261031 ZJH 与 install 串行
    if (g_bInstalled.load()) {   // 20260902 ZJH 装好钩子后配置冻结：崩溃线程无锁读配置，此后再改就是数据竞争
        QZ_LOGW("CrashGuard", QStringLiteral("configure() after install() ignored"));  // 20261031 ZJH 记一条警告，配置不改
        return;                  // 20261031 ZJH 已冻结，直接返回
    }
    cfg() = cfgNew;              // 20261031 ZJH 记下新配置
}

// 20261031 ZJH 记配置、建崩溃目录、关系统错误弹框、装两个钩子，已装过直接返回真
bool CrashGuard::install(const CrashGuardConfig& cfgNew, QString* pErr) {
    std::lock_guard<std::mutex> lock(g_installMutex);  // 20261031 ZJH 与 configure 串行
    if (g_bInstalled.load()) return true;   // 20260902 ZJH 幂等：钩子只装一次，重复调用直接成功
    cfg() = cfgNew;   // 20260902 ZJH 不经 configure()：std::mutex 不可重入，这里已经持有 g_installMutex
    if (!Paths::ensureDir(effectiveCrashDir(), pErr)) return false;  // 20261031 ZJH 崩溃目录建不了就失败，pErr 写原因
    // 20260902 ZJH 关掉系统的错误弹框：无人值守的产线机器上一个弹框等于挂死。
    // 20260902 ZJH 控制器裁定补充 SEM_NOOPENFILEERRORBOX：子进程崩溃现场如果连打开文件都失败，
    // 系统一样会弹「找不到文件」对话框卡死子进程，三个标志一起关才是真的无人值守
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);  // 20261031 ZJH 清掉两个标志：abort 不弹消息框、不走系统错误报告
    SetUnhandledExceptionFilter(unhandledFilter);   // 20260902 ZJH 进程级：装一次全进程有效
    // 20260902 ZJH 只对「当前这条线程」有效（MSVC 的 set_terminate 是每线程的），别的线程各自调 installForCurrentThread()
    std::set_terminate(terminateHandler);
    g_bInstalled.store(true);                       // 20261031 ZJH 标记已装，此后配置冻结
    return true;  // 20261031 ZJH 装好了
}

// 20261031 ZJH 给当前线程装 terminate 处理器
void CrashGuard::installForCurrentThread() {
    // 20260902 ZJH 无条件装、幂等：装两次和装一次没区别，所以不用查也不用记「这条线程装过没有」。
    // 也不查 isInstalled()：线程可能比 install() 先起来，那时查到 false 就永远装不上了；
    // 未 install 的情况由 terminateHandler 开头的 abort 兜底
    std::set_terminate(terminateHandler);
}

bool CrashGuard::isInstalled() { return g_bInstalled.load(); }  // 20261031 ZJH 钩子是否已装

// 20261031 ZJH 注入异常描述函数，传空指针退回缺省描述
void CrashGuard::setExceptionDescriber(ExceptionDescriber fn) {
    g_fnDescriber.store(fn);   // 20260929 ZJH 规范审查 P0-6：nullptr = 退回只认 std::exception 的缺省描述
}

// 20261031 ZJH 把异常对象描述成一句话，绝不抛出
QString CrashGuard::describeException(const std::exception_ptr& p) noexcept {
    // 20260929 ZJH 规范审查 P0-6：先交给注入的描述函数；没注入就只认 std::exception。整个函数绝不抛（崩溃处理器在调）
    try {
        if (!p) return QString();                                           // 没有异常对象
        if (const ExceptionDescriber fn = g_fnDescriber.load()) return fn(p);   // 组合根注入的版本（认得 HALCON）
        // 20261031 ZJH 没注入描述函数：重抛一次，按类型接住
        try {
            std::rethrow_exception(p);                                       // 缺省：只分拣 std::exception
        } catch (const std::exception& ex) {  // 20261031 ZJH 标准异常：取 what()
            return QString::fromUtf8(ex.what());  // 20261031 ZJH what() 按 UTF-8 转成 QString
        } catch (...) {  // 20261031 ZJH 非标准异常（没注入描述函数时 HALCON 异常也落这里）
            return QStringLiteral("non-std exception");  // 20261031 ZJH 说不出是什么，只写一句类型未知
        }
    } catch (...) {         // 20261031 ZJH 外层兜底：描述过程中出的任何异常
        return QString();   // 连拼字符串都失败：交空串，调用方有兜底措辞
    }
}

QString CrashGuard::crashDir() { return effectiveCrashDir(); }  // 20261031 ZJH 实际用的崩溃目录

// 20261031 ZJH 新建时间戳目录写遗言，返回遗言文件路径，失败返回空串
QString CrashGuard::writeLastWords(const QString& strReason) { return writeLastWordsInto(stampDir(), strReason); }

// 20261031 ZJH 新建时间戳目录写 dump，返回 dump 路径，失败返回空串
QString CrashGuard::writeMiniDump(void* pExceptionPointers, const QString& strTag) {
    // 20261031 ZJH 头文件不引 windows.h，参数用无类型指针传进来，这里转回异常指针类型
    return writeDumpInto(stampDir(), static_cast<EXCEPTION_POINTERS*>(pExceptionPointers), strTag);
}

}
