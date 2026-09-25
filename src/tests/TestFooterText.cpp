// 20260925 ZJH A8：底栏新增几格的文字（已运行 / 内存 / 停用 N）
#include <doctest/doctest.h>

#include "FooterText.h"

using namespace quartz::ui;

TEST_CASE("A8 底栏: 已运行越久越粗，宽度始终有限") {
    CHECK(uptimeText(0) == QStringLiteral("已运行 0秒"));
    CHECK(uptimeText(45) == QStringLiteral("已运行 45秒"));
    CHECK(uptimeText(12 * 60 + 5) == QStringLiteral("已运行 12分"));
    CHECK(uptimeText(2 * 3600 + 5 * 60) == QStringLiteral("已运行 2时05分"));
    CHECK(uptimeText(3 * 86400 + 4 * 3600 + 59 * 60) == QStringLiteral("已运行 3天04时"));
    CHECK(uptimeText(-5) == QStringLiteral("已运行 0秒"));   // 异常输入不写负数
}

TEST_CASE("A8 底栏: 内存按 1024 进位，取不到写「—」") {
    CHECK(memoryText(0) == QStringLiteral("内存 —"));
    CHECK(memoryText(850ULL * 1024 * 1024) == QStringLiteral("内存 850 MB"));
    CHECK(memoryText(1270ULL * 1024 * 1024) == QStringLiteral("内存 1.24 GB"));   // 1270 MiB = 1.24 GiB
}

TEST_CASE("A8 底栏: 停用 N——没有停用的就藏起来") {
    CHECK(disabledChipText(0).isEmpty());
    CHECK(disabledChipText(-1).isEmpty());
    CHECK(disabledChipText(7) == QStringLiteral("停用 7"));
}
