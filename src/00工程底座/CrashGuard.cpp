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
#include <string>
#include <windows.h>
#include <dbghelp.h>

namespace quartz::foundation {
namespace {

CrashGuardConfig  g_cfg;
std::atomic<bool> g_bInstalled{false};
std::atomic<bool> g_bHandling{false};   // 20260902 ZJH 崩溃处理里再崩就直接放行，避免递归

QString effectiveCrashDir() {
    return g_cfg.strCrashDir.isEmpty() ? Paths::logs() + QStringLiteral("/crash") : g_cfg.strCrashDir;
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
    return bOk ? strPath : QString();
}

QString writeLastWordsInto(const QString& strDir, const QString& strReason) {
    const QString strPath = strDir + QStringLiteral("/lastwords.txt");
    QFile f(strPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return QString();
    QString s;
    s += QStringLiteral("reason: ") + strReason + QStringLiteral("\n");
    s += QStringLiteral("time: ") + QDateTime::currentDateTime().toString(Qt::ISODateWithMs) + QStringLiteral("\n");
    s += QStringLiteral("context: ") + (g_cfg.contextProvider ? g_cfg.contextProvider() : QStringLiteral("(none)")) + QStringLiteral("\n");
    s += QStringLiteral("threads (watchdog):\n");
    const qint64 nNow = nowUs();
    for (const Watchdog::WorkerStatus& w : Watchdog::instance().snapshot()) {
        s += QStringLiteral("  %1 period=%2ms silent=%3ms state=%4\n")
                 .arg(w.strName).arg(w.nPeriodMs).arg((nNow - w.nLastBeatUs) / 1000).arg(QLatin1String(Watchdog::stateName(w.state)));
    }
    s += QStringLiteral("last log lines:\n");
    const QStringList ring = Logger::instance().ringSnapshot();
    const qsizetype nFrom = ring.size() > 200 ? ring.size() - 200 : 0;
    for (qsizetype i = nFrom; i < ring.size(); ++i) s += QStringLiteral("  ") + ring[i] + QStringLiteral("\n");
    f.write(s.toUtf8());
    f.close();
    return strPath;
}

void handleCrash(EXCEPTION_POINTERS* pEx, const QString& strReason) {
    const QString strDir = stampDir();
    writeDumpInto(strDir, pEx, pEx ? QStringLiteral("crash") : QStringLiteral("terminate"));   // dump 先写：遗言用到 Qt 与堆，风险更高
    writeLastWordsInto(strDir, strReason);
}

LONG WINAPI unhandledFilter(EXCEPTION_POINTERS* pEx) {
    if (g_bHandling.exchange(true)) return EXCEPTION_CONTINUE_SEARCH;
    const DWORD dwCode = (pEx && pEx->ExceptionRecord) ? pEx->ExceptionRecord->ExceptionCode : 0;
    handleCrash(pEx, QStringLiteral("unhandled exception 0x%1").arg(static_cast<qulonglong>(dwCode), 8, 16, QLatin1Char('0')));
    return EXCEPTION_EXECUTE_HANDLER;   // 20260902 ZJH 让进程按异常码退出，不弹 WER 对话框
}

[[noreturn]] void terminateHandler() {
    if (!g_bHandling.exchange(true)) handleCrash(nullptr, QStringLiteral("std::terminate"));
    _exit(3);   // 20260902 ZJH 不走 abort()：abort 会再进一次报告流程，且可能弹框
}

}

void CrashGuard::configure(const CrashGuardConfig& cfg) { g_cfg = cfg; }

bool CrashGuard::install(const CrashGuardConfig& cfg, QString* pErr) {
    configure(cfg);
    if (!Paths::ensureDir(effectiveCrashDir(), pErr)) return false;
    // 20260902 ZJH 关掉系统的错误弹框：无人值守的产线机器上一个弹框等于挂死。
    // 20260902 ZJH 控制器裁定补充 SEM_NOOPENFILEERRORBOX：子进程崩溃现场如果连打开文件都失败，
    // 系统一样会弹「找不到文件」对话框卡死子进程，三个标志一起关才是真的无人值守
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    SetUnhandledExceptionFilter(unhandledFilter);
    std::set_terminate(terminateHandler);
    g_bInstalled.store(true);
    return true;
}

bool CrashGuard::isInstalled() { return g_bInstalled.load(); }

QString CrashGuard::crashDir() { return effectiveCrashDir(); }

QString CrashGuard::writeLastWords(const QString& strReason) { return writeLastWordsInto(stampDir(), strReason); }

QString CrashGuard::writeMiniDump(void* pExceptionPointers, const QString& strTag) {
    return writeDumpInto(stampDir(), static_cast<EXCEPTION_POINTERS*>(pExceptionPointers), strTag);
}

}
