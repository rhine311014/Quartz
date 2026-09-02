#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>
#include "CrashGuard.h"
#include <QCoreApplication>
#include <QString>
#include <cstring>
#include <exception>

// 20260902 ZJH 崩溃守卫的集成测试：父进程用 --crash-child <目录> <av|terminate> 起一个自己，
// 让它真的崩，再检查目录里有没有 dmp 与遗言。要在 doctest 之前拦下，且不进 doctest
static int runCrashChild(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    quartz::foundation::CrashGuardConfig cfg;
    cfg.strCrashDir = QString::fromLocal8Bit(argv[2]);
    cfg.contextProvider = [] { return QStringLiteral("recipe=demo v1"); };
    if (!quartz::foundation::CrashGuard::install(cfg)) return 98;
    if (std::strcmp(argv[3], "av") == 0) {
        volatile int* pNull = nullptr;
        *pNull = 1;                        // 访问违例
    } else {
        std::terminate();
    }
    return 99;   // 不该到这里
}

// 20260902 ZJH 先起一个不跑事件循环的 QCoreApplication：Paths 要用 applicationDirPath()，
// WorkerHost 测试要用信号槽队列投递
int main(int argc, char** argv) {
    if (argc >= 4 && std::strcmp(argv[1], "--crash-child") == 0) return runCrashChild(argc, argv);
    QCoreApplication app(argc, argv);
    doctest::Context context(argc, argv);
    return context.run();
}
