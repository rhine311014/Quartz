#pragma once
// 20261026 ZJH 界面子进程（--asm-ui-child / --toolflow-ui-child / --uidesign-ui-child；20261102 ZJH BV 模板条那一路 --ui-child 与对位界面那一路 --align-ui-child 随 BV 删除）两头共用的结论行、收尾与等待。
// 结论行协议：子进程最后打一行「PASS <场景>」或「FAIL <场景>」（uiChildPrintVerdict），父进程认它（uiChildEndsWithVerdict）——产出与解析都在本文件。
// 子进程一侧：打完结论行用 uiChildFinish / uiChildExit 直接终止本进程，不走 std::_Exit。
//   std::_Exit → ExitProcess 先杀掉其余线程，再在加载器锁里跑各 DLL 的静态与 thread_local 析构（Qt 的 qassert.cpp 注释也写明 _Exit 照样跑 DLL 析构）。
//   10-26 实抓：Qt 的精确定时器在 WINMM 线程上 postEvent、拿着主线程投递队列的 QMutex 时被杀，随后 Qt6Cored 里 thread_local 的
//   QAnimationTimer / QUnifiedTimer 析构去拿同一把锁；Qt 6 在 Windows 上的 QMutex 是 WaitOnAddress 实现、不记持有者，
//   于是永远等下去（场景已打出 PASS，父进程 120 s 后报 -102）。TerminateProcess 不跑任何 DLL / thread_local 析构，这一类卡死整个绕开。
// 父进程一侧：runUiChildProcess 分两段等——先等输出以结论行收尾（上限 nRunMs），再等进程退干净（上限 nGraceMs）；
//   第二段超时返回 -104 并标 <exit-timeout>，不再和「场景里卡住」（-102）混成一种

#include <QByteArray>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <cstdio>    // 20261026 ZJH std::printf / std::fflush
#include <cstdlib>   // 20261026 ZJH std::_Exit（非 Windows 的退路）
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX     // 20261026 ZJH 别让 windows.h 的 min / max 宏撞 std::min / std::max
#endif
#include <windows.h>   // 20261026 ZJH TerminateProcess / GetCurrentProcess
#endif

namespace quartz::test {

constexpr int kUiChildRunMs = 120000;        // 20261026 ZJH 第一段：子进程从起来到以结论行收尾的上限（同原来整段 2 分钟）
constexpr int kUiChildExitGraceMs = 10000;   // 20261026 ZJH 第二段：结论行打出之后等进程退干净的上限（正常几十毫秒）
constexpr int kUiChildStartMs = 10000;       // 20261026 ZJH 等子进程起来的上限
constexpr int kUiChildKillWaitMs = 5000;     // 20261026 ZJH 杀掉之后等它真没了的上限
constexpr int kUiChildNoRoot = -100;         // 20261026 ZJH 返回码：临时根目录建不出
constexpr int kUiChildNoStart = -101;        // 20261026 ZJH 返回码：子进程起不来
constexpr int kUiChildRunTimeout = -102;     // 20261026 ZJH 返回码：场景里卡住（没以结论行收尾），输出末尾加 <timeout>
constexpr int kUiChildCrashed = -103;        // 20261026 ZJH 返回码：子进程崩了，输出末尾加 <crash exitCode=0x…>
constexpr int kUiChildExitTimeout = -104;    // 20261026 ZJH 返回码：结论行打出了、进程退不出去，输出末尾加 <exit-timeout>

// 20261026 ZJH 子进程收尾：冲掉标准输出与错误（已写出的在管道里，进程没了父进程照样读得到），然后直接终止本进程。
// 参数 nRc：交给父进程的退出码（场景的失败数 / 90 段的入口错误码）。不返回
[[noreturn]] inline void uiChildExit(int nRc) {
    std::fflush(stdout);   // 20261026 ZJH 结论行先落进管道
    std::fflush(stderr);   // 20261026 ZJH CRT 断言之类写在标准错误里的也一起
#ifdef _WIN32
    // 20261026 ZJH 终止本进程：内核直接收掉全部线程，不跑 DLL_PROCESS_DETACH、静态析构与 thread_local 析构（卡死就出在那一段）
    TerminateProcess(GetCurrentProcess(), static_cast<UINT>(nRc));
#endif
    std::_Exit(nRc);   // 20261026 ZJH 非 Windows（或 TerminateProcess 没生效）的退路
}

// 20261026 ZJH 打结论行：nRc == 0 打「PASS <场景>」、否则「FAIL <场景>」，并冲进管道（父进程据此起算第二段）
inline void uiChildPrintVerdict(int nRc, const char* szScenario) {
    std::printf("%s %s\n", nRc == 0 ? "PASS" : "FAIL", szScenario);   // 20261026 ZJH 与 uiChildEndsWithVerdict 认的格式是同一个
    std::fflush(stdout);
}

// 20261026 ZJH 子进程入口的统一结尾：打结论行、直接终止本进程。不返回
[[noreturn]] inline void uiChildFinish(int nRc, const char* szScenario) {
    uiChildPrintVerdict(nRc, szScenario);   // 20261026 ZJH 结论行
    uiChildExit(nRc);                       // 20261026 ZJH 收尾
}

// 20261026 ZJH 输出是否以结论行收尾：最后一整行（以换行结束；\r\n 或 \n）恰好是「PASS <场景>」或「FAIL <场景>」。
// 只认最后一行：结论之后又有输出就不算（expect 失败文案恰好等于场景名时，只要宽限内还有下一行输出，父进程就会作废重来）；
// 「PASS inspectorpick」不算 inspector 的结论
inline bool uiChildEndsWithVerdict(const QByteArray& baOut, const QByteArray& baScenario) {
    if (!baOut.endsWith('\n')) return false;   // 20261026 ZJH 最后一行还没写完
    qsizetype nEnd = baOut.size() - 1;         // 20261026 ZJH 最后一行的末尾（不含换行）
    if (nEnd > 0 && baOut.at(nEnd - 1) == '\r') --nEnd;   // 20261026 ZJH 管道里是 \r\n（CRT 文本模式）
    const qsizetype nStart = baOut.lastIndexOf('\n', nEnd - 1) + 1;   // 20261026 ZJH 最后一行的开头（前面没有换行 = 从 0 起）
    const QByteArray baLast = baOut.mid(nStart, nEnd - nStart);       // 20261026 ZJH 最后一行
    return baLast == QByteArray("PASS ") + baScenario || baLast == QByteArray("FAIL ") + baScenario;   // 20261026 ZJH 两种结论都算
}

// 20261026 ZJH 父进程：用自己这个 exe 带 <strFlag> <场景> <临时根> 起子进程跑一个场景，分两段等。
// 返回：子进程退出码，或上面 kUiChild* 那几个负码（-100 … -104）。pOut 收子进程的全部输出（标准输出与错误合并），超时 / 崩了在末尾加标记；
// -100 / -101 时 pOut 不动
inline int runUiChildProcess(const QString& strFlag, const QString& strScenario, QString* pOut, int nRunMs = kUiChildRunMs,
                             int nGraceMs = kUiChildExitGraceMs) {
    QTemporaryDir root;                               // 20261026 ZJH 子进程的根目录（用完即删）
    if (!root.isValid()) return kUiChildNoRoot;       // 20261026 ZJH 建不出来
    QProcess proc;                                    // 20261026 ZJH 子进程
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();                 // 20261026 ZJH 继承环境
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));         // 20261026 ZJH 不开真窗口
    env.insert(QStringLiteral("QT_QPA_FONTDIR"), QStringLiteral("C:/Windows/Fonts"));   // 20261026 ZJH offscreen 要它才有中文字形
    proc.setProcessEnvironment(env);                       // 20261026 ZJH 交给子进程
    proc.setProcessChannelMode(QProcess::MergedChannels);  // 20261026 ZJH 标准输出与错误合并
    // 20261026 ZJH 用自己这个 exe：TestMain 见到 strFlag 就进对应的子进程入口，不进 doctest
    proc.start(QCoreApplication::applicationFilePath(), {strFlag, strScenario, root.path()});
    if (!proc.waitForStarted(kUiChildStartMs)) return kUiChildNoStart;   // 20261026 ZJH 起不来
    const QByteArray baScenario = strScenario.toLocal8Bit();   // 20261026 ZJH 结论行里的场景名（子进程照 argv 原样打）
    QByteArray baOut;                                          // 20261026 ZJH 攒着的输出
    QElapsedTimer tRun;                                        // 20261026 ZJH 从起来算的时刻
    tRun.start();                                              // 20261026 ZJH 开始计时
    qint64 nVerdictAtMs = -1;                                  // 20261026 ZJH 输出以结论行收尾的那一刻（-1 = 此刻不是）
    // 20261026 ZJH 每 100 ms 收一次输出、看一眼两段的上限；子进程退了（不在跑了）就出循环
    //（先判 state：waitForFinished 对已结束的进程直接返回 false，单靠它会把「刚退」当成「还在跑」）
    while (proc.state() != QProcess::NotRunning && !proc.waitForFinished(100)) {
        baOut += proc.readAll();   // 20261026 ZJH 收这一段
        // 20261026 ZJH 此刻输出是否以结论行收尾：是且刚变成是 → 起算第二段；不是（结论之后又有输出）→ 作废重来
        if (!uiChildEndsWithVerdict(baOut, baScenario)) nVerdictAtMs = -1;
        else if (nVerdictAtMs < 0) nVerdictAtMs = tRun.elapsed();
        const bool bExitStuck = nVerdictAtMs >= 0 && tRun.elapsed() - nVerdictAtMs > nGraceMs;   // 20261026 ZJH 打完结论退不出去
        const bool bRunStuck = nVerdictAtMs < 0 && tRun.elapsed() > nRunMs;                       // 20261026 ZJH 场景里卡住
        // 20261026 ZJH 任一段超时：杀掉、收尾输出、按是哪一段交回
        if (bExitStuck || bRunStuck) {
            proc.kill();                                  // 20261026 ZJH 强杀
            proc.waitForFinished(kUiChildKillWaitMs);     // 20261026 ZJH 等它真没了
            baOut += proc.readAll();                      // 20261026 ZJH 管道里剩下的
            *pOut = QString::fromLocal8Bit(baOut) + (bExitStuck ? QStringLiteral("\n<exit-timeout>") : QStringLiteral("\n<timeout>"));   // 20261026 ZJH 输出 + 是哪一段
            return bExitStuck ? kUiChildExitTimeout : kUiChildRunTimeout;   // 20261026 ZJH -104 / -102
        }
    }
    baOut += proc.readAll();                      // 20261026 ZJH 退出之后管道里剩下的
    *pOut = QString::fromLocal8Bit(baOut);        // 20261026 ZJH 交出全部输出
    // 20261026 ZJH 崩了：把子进程的原始退出码（0xC0000005 之类）记在输出末尾，再交 -103
    if (proc.exitStatus() != QProcess::NormalExit) {
        *pOut += QStringLiteral("\n<crash exitCode=0x%1>").arg(static_cast<quint32>(proc.exitCode()), 8, 16, QLatin1Char('0'));
        return kUiChildCrashed;
    }
    return proc.exitCode();                       // 20261026 ZJH 子进程的退出码
}

}   // namespace quartz::test
