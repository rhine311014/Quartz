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

TEST_CASE("A8 顶栏相机 chip: 按全部相机汇总——有一台离线就是红的") {
    QMap<QString, QString> mapOffline;
    // 全在线：闲话（刚恢复的那句 / 文件回放 / 空占位）
    CameraChip c = cameraChipOf(mapOffline, QStringLiteral("相机 B 已恢复"));
    CHECK(c.bOk);
    CHECK(c.strText == QStringLiteral("相机 B 已恢复"));
    // 修复前的事故：A 离线时 B 恢复，chip 被刷成绿色「相机 B 已恢复」
    mapOffline.insert(QStringLiteral("A"), QStringLiteral("相机 A 离线（重连中，第 3 次）"));
    c = cameraChipOf(mapOffline, QStringLiteral("相机 B 已恢复"));
    CHECK_FALSE(c.bOk);
    CHECK(c.strText == QStringLiteral("相机 A 离线（重连中，第 3 次）"));
    // 修复前的另一处：切到相机来源的工位时写「相机 —」（空串）把离线盖掉
    CHECK_FALSE(cameraChipOf(mapOffline, QString()).bOk);
    // 多台：报台数 + 前两台名字
    mapOffline.insert(QStringLiteral("B"), QStringLiteral("相机 B 离线（重连中，第 1 次）"));
    mapOffline.insert(QStringLiteral("C"), QStringLiteral("相机 C 离线（重连中，第 1 次）"));
    c = cameraChipOf(mapOffline, QString());
    CHECK_FALSE(c.bOk);
    CHECK(c.strText == QStringLiteral("3 台相机离线：A、B 等"));
}

TEST_CASE("A8 底栏: 停用 N——没有停用的就藏起来") {
    CHECK(disabledChipText(0).isEmpty());
    CHECK(disabledChipText(-1).isEmpty());
    CHECK(disabledChipText(7) == QStringLiteral("停用 7"));
}
