#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>
#include <QCoreApplication>

// 20260902 ZJH 先起一个不跑事件循环的 QCoreApplication：Paths 要用 applicationDirPath()，
// 后面 S0-b 的 WorkerHost 测试要用信号槽队列投递
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    doctest::Context context(argc, argv);
    return context.run();
}
