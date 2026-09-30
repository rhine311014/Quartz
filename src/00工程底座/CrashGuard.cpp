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

std::atomic<bool> g_bInstalled{false};
std::atomic<bool> g_bHandling{false};   // 20260902 ZJH 崩溃处理里再崩就直接放行，避免递归
// 20260929 ZJH 规范审查 P0-6：组合根注入的异常描述函数（认得 HALCON）。原子函数指针：崩溃线程无锁读，不涉及分配
std::atomic<CrashGuard::ExceptionDescriber> g_fnDescriber{nullptr};
std::mutex        g_installMutex;   // 20260902 ZJH 只串行化 configure/install 这两个写方；崩溃路径读配置不加锁，靠头文件里的启动契约保证

// 20260902 ZJH 配置故意泄漏（终审 I4）：CrashGuardConfig 里有 QString 与 std::function，都是有析构的。
// 崩溃最可能发生在静态析构期（各家单例正在拆），命名空间静态那时可能已经析构，崩溃线程再读它就是读已析构对象。
// 换成函数内静态指针、永不 delete：进程整个生命周期里它都是有效的，代价是进程退出时少还一小块内存（OS 会收）
CrashGuardConfig& cfg() {
    static CrashGuardConfig* s_pCfg = new CrashGuardConfig;
    return *s_pCfg;
}

QString effectiveCrashDir() {
    return cfg().strCrashDir.isEmpty() ? Paths::logs() + QStringLiteral("/crash") : cfg().strCrashDir;
}

// 20260902 ZJH 每次事件一个时间戳目录（含毫秒），dump 与遗言放一起，事后一眼对得上
QString stampDir() {
    const QString strDir = effectiveCrashDir() + QStringLiteral("/") + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"));
    QDir().mkpath(strDir);
    return strDir;
}

QString writeDumpInto(const QString& strDir, EXCEPTION_POINTERS* pEx, const QString& strTag) {
    const QString strPath = strDir + QStringLiteral("/") + strTag + QStringLiteral(".dmp");
    const std::wstring wstrPath = strPath.toStdWString();
    HANDLE hFile = CreateFileW(wstrPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return QString();
    MINIDUMP_EXCEPTION_INFORMATION mei{};
    mei.ThreadId = GetCurrentThreadId();
    mei.ExceptionPointers = pEx;
    mei.ClientPointers = FALSE;
    // 20260902 ZJH 带间接引用内存与线程信息：能看到崩溃线程栈上指针指向的对象，又不至于把整个堆都写进去
    const MINIDUMP_TYPE type = static_cast<MINIDUMP_TYPE>(MiniDumpWithIndirectlyReferencedMemory | MiniDumpScanMemory | MiniDumpWithThreadInfo);
    const BOOL bOk = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), hFile, type, pEx ? &mei : nullptr, nullptr, nullptr);
    CloseHandle(hFile);
    if (!bOk) DeleteFileW(wstrPath.c_str());   // 20260902 ZJH 写 dump 失败留下的 0 字节文件只会误导事后分析，删掉
    return bOk ? strPath : QString();
}

QString writeLastWordsInto(const QString& strDir, const QString& strReason) {
    const QString strPath = strDir + QStringLiteral("/lastwords.txt");
    QFile f(strPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return QString();
    QString s;
    s += QStringLiteral("reason: ") + strReason + QStringLiteral("\n");
    s += QStringLiteral("time: ") + QDateTime::currentDateTime().toString(Qt::ISODateWithMs) + QStringLiteral("\n");
    s += QStringLiteral("context: ") + (cfg().contextProvider ? cfg().contextProvider() : QStringLiteral("(none)")) + QStringLiteral("\n");
    s += QStringLiteral("threads (watchdog):\n");
    const qint64 nNow = nowUs();
    QVector<Watchdog::WorkerStatus> vecWorkers;
    // 20260902 ZJH 限时 200 ms：崩溃线程若正持有看门狗的锁，普通 snapshot 会把自己锁死，这里宁可少一段信息
    if (Watchdog::instance().trySnapshot(vecWorkers, 200)) {
        for (const Watchdog::WorkerStatus& w : vecWorkers) {
            s += QStringLiteral("  %1 period=%2ms silent=%3ms state=%4\n")
                     .arg(w.strName).arg(w.nPeriodMs).arg((nNow - w.nLastBeatUs) / 1000).arg(QLatin1String(Watchdog::stateName(w.state)));
        }
    } else {
        s += QStringLiteral("  (unavailable: watchdog lock held, maybe by the crashing thread)\n");
    }
    s += QStringLiteral("last log lines:\n");
    QStringList ring;
    if (Logger::instance().tryRingSnapshot(ring, 200)) {   // 20260902 ZJH 同上：写线程在 RingSink::write 里崩时不能再等它的锁
        const qsizetype nFrom = ring.size() > 200 ? ring.size() - 200 : 0;
        for (qsizetype i = nFrom; i < ring.size(); ++i) s += QStringLiteral("  ") + ring[i] + QStringLiteral("\n");
    } else {
        s += QStringLiteral("  (unavailable: logger lock held, maybe by the crashing thread)\n");
    }
    f.write(s.toUtf8());
    f.close();
    return strPath;
}

void handleCrash(EXCEPTION_POINTERS* pEx, const QString& strReason) {
    const QString strDir = stampDir();
    writeDumpInto(strDir, pEx, pEx ? QStringLiteral("crash") : QStringLiteral("terminate"));   // 20260902 ZJH dump 先写：遗言用到 Qt 与堆，风险更高
    writeLastWordsInto(strDir, strReason);
}

LONG WINAPI unhandledFilter(EXCEPTION_POINTERS* pEx) {
    if (g_bHandling.exchange(true)) return EXCEPTION_CONTINUE_SEARCH;
    const DWORD dwCode = (pEx && pEx->ExceptionRecord) ? pEx->ExceptionRecord->ExceptionCode : 0;
    handleCrash(pEx, QStringLiteral("unhandled exception 0x%1").arg(static_cast<qulonglong>(dwCode), 8, 16, QLatin1Char('0')));
    return EXCEPTION_EXECUTE_HANDLER;   // 20260902 ZJH 让进程按异常码退出，不弹 WER 对话框
}

[[noreturn]] void terminateHandler() {
    // 20260902 ZJH installForCurrentThread() 是无条件装的：进程若从未 install()，就没有崩溃目录也没有配置，
    // 这里直接 abort，行为与「没装过处理器」完全一致。有了这条兜底，线程什么时候装、装在 install 之前还是之后都不影响正确性
    if (!g_bInstalled.load()) std::abort();
    QString strReason = QStringLiteral("std::terminate");
    // 20260902 ZJH 工作线程逃逸的异常走到这里时还能取到异常对象：把 what() 附在原因里，
    // 事后一眼看出是哪条业务路径炸的（只有 dump 的话得开调试器才知道）
    try {
        // 20260929 ZJH 规范审查 P0-6：原来只分 std::exception / 其余两支，HALCON 异常只剩「non-std exception」；
        // 改走描述钩子（组合根注入的版本认得 HException，带上错误码与算子名）
        if (std::current_exception()) {
            const QString strWhat = CrashGuard::describeException(std::current_exception());   // 异常的一句话
            strReason += QStringLiteral(": ") + (strWhat.isEmpty() ? QStringLiteral("non-std exception") : strWhat);
        }
    } catch (...) {
        // 20260902 ZJH what() 自己抛、或拼字符串时内存不够：原因退回裸 "std::terminate"，
        // 崩溃处理里绝不能再抛出去（那会二次进 terminate）
        strReason = QStringLiteral("std::terminate");
    }
    if (!g_bHandling.exchange(true)) handleCrash(nullptr, strReason);
    _exit(3);   // 20260902 ZJH 不走 abort()：abort 会再进一次报告流程，且可能弹框
}

}

void CrashGuard::configure(const CrashGuardConfig& cfgNew) {
    std::lock_guard<std::mutex> lock(g_installMutex);
    if (g_bInstalled.load()) {   // 20260902 ZJH 装好钩子后配置冻结：崩溃线程无锁读配置，此后再改就是数据竞争
        QZ_LOGW("CrashGuard", QStringLiteral("configure() after install() ignored"));
        return;
    }
    cfg() = cfgNew;
}

bool CrashGuard::install(const CrashGuardConfig& cfgNew, QString* pErr) {
    std::lock_guard<std::mutex> lock(g_installMutex);
    if (g_bInstalled.load()) return true;   // 20260902 ZJH 幂等：钩子只装一次，重复调用直接成功
    cfg() = cfgNew;   // 20260902 ZJH 不经 configure()：std::mutex 不可重入，这里已经持有 g_installMutex
    if (!Paths::ensureDir(effectiveCrashDir(), pErr)) return false;
    // 20260902 ZJH 关掉系统的错误弹框：无人值守的产线机器上一个弹框等于挂死。
    // 20260902 ZJH 控制器裁定补充 SEM_NOOPENFILEERRORBOX：子进程崩溃现场如果连打开文件都失败，
    // 系统一样会弹「找不到文件」对话框卡死子进程，三个标志一起关才是真的无人值守
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    SetUnhandledExceptionFilter(unhandledFilter);   // 20260902 ZJH 进程级：装一次全进程有效
    // 20260902 ZJH 只对「当前这条线程」有效（MSVC 的 set_terminate 是每线程的），别的线程各自调 installForCurrentThread()
    std::set_terminate(terminateHandler);
    g_bInstalled.store(true);
    return true;
}

void CrashGuard::installForCurrentThread() {
    // 20260902 ZJH 无条件装、幂等：装两次和装一次没区别，所以不用查也不用记「这条线程装过没有」。
    // 也不查 isInstalled()：线程可能比 install() 先起来，那时查到 false 就永远装不上了；
    // 未 install 的情况由 terminateHandler 开头的 abort 兜底
    std::set_terminate(terminateHandler);
}

bool CrashGuard::isInstalled() { return g_bInstalled.load(); }

void CrashGuard::setExceptionDescriber(ExceptionDescriber fn) {
    g_fnDescriber.store(fn);   // 20260929 ZJH 规范审查 P0-6：nullptr = 退回只认 std::exception 的缺省描述
}

QString CrashGuard::describeException(const std::exception_ptr& p) noexcept {
    // 20260929 ZJH 规范审查 P0-6：先交给注入的描述函数；没注入就只认 std::exception。整个函数绝不抛（崩溃处理器在调）
    try {
        if (!p) return QString();                                           // 没有异常对象
        if (const ExceptionDescriber fn = g_fnDescriber.load()) return fn(p);   // 组合根注入的版本（认得 HALCON）
        try {
            std::rethrow_exception(p);                                       // 缺省：只分拣 std::exception
        } catch (const std::exception& ex) {
            return QString::fromUtf8(ex.what());
        } catch (...) {
            return QStringLiteral("non-std exception");
        }
    } catch (...) {
        return QString();   // 连拼字符串都失败：交空串，调用方有兜底措辞
    }
}

QString CrashGuard::crashDir() { return effectiveCrashDir(); }

QString CrashGuard::writeLastWords(const QString& strReason) { return writeLastWordsInto(stampDir(), strReason); }

QString CrashGuard::writeMiniDump(void* pExceptionPointers, const QString& strTag) {
    return writeDumpInto(stampDir(), static_cast<EXCEPTION_POINTERS*>(pExceptionPointers), strTag);
}

}
