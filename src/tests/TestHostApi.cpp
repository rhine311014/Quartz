// 20260913 ZJH 宿主接口。测试策略见计划文档「测试策略」一节：
// 本测试进程的 main() 创建了 QCoreApplication，所以**同进程只能测拒绝路径**；
// 正常路径由 quartz_host_probe.exe 子进程覆盖（Task 2 起）
#include <doctest/doctest.h>
#include "quartz_host.h"
#include <QByteArray>
#include <QCoreApplication>
#include <QString>

TEST_CASE("宿主接口：版本号取得到，且缓冲不足时不写一个字节") {
    // 20260913 ZJH cap = 0 探长度：这是本接口所有字符串出参的通用用法
    const int nNeed = qz_version(nullptr, 0);
    REQUIRE(nNeed > 1);

    char small[2] = {'\x7F', '\x7F'};
    CHECK(qz_version(small, 1) == nNeed);   // 仍返回所需长度
    // 20260913 ZJH 关键：缓冲不够时**一个字节都不许写**。截断写入会让上位机拿到半截字符串
    CHECK(small[0] == '\x7F');
    CHECK(small[1] == '\x7F');

    QByteArray buf(nNeed, '\0');
    CHECK(qz_version(buf.data(), nNeed) == nNeed);
    CHECK(qstrlen(buf.constData()) == static_cast<uint>(nNeed - 1));
}

TEST_CASE("宿主接口：本进程已有 Qt 应用实例时，qz_create 明确拒绝而不是硬闯") {
    // 20260913 ZJH 本测试进程的 main() 建了 QCoreApplication，这一条天然覆盖。
    // 硬闯的后果是崩在 Qt 深处，栈完全没有指向性——现场根本查不出是「不能同进程加载」
    REQUIRE(QCoreApplication::instance() != nullptr);

    char err[512] = {0};
    QzInstance* p = qz_create(nullptr, err, sizeof(err));
    CHECK(p == nullptr);
    CHECK(QString::fromUtf8(err).contains(QString::fromUtf8("Qt")));
}
