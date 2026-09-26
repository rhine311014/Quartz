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

TEST_CASE("B3 通信: 全通次要色常驻；一路断点名并报断了多久；多路报路数；没有通道就藏") {
    CHECK(commChipOf({}, {}, 0).nTone == 0);   // 方案里没有通信
    QVector<CommLinkInfo> links{{QStringLiteral("PLC1"), 2, 0}, {QStringLiteral("扫码"), 2, 0}};
    CommChip c = commChipOf(links, {}, 0);
    CHECK(c.nTone == 1);
    CHECK(c.strText == QStringLiteral("通信 2/2"));
    // PLC1 断了 3 分 12 秒、重连到第 4 次
    links[0].nState = 0;
    links[0].nRetry = 4;
    QHash<QString, qint64> mapDown{{QStringLiteral("PLC1"), 1000}};
    c = commChipOf(links, mapDown, 1000 + 192000);
    CHECK(c.nTone == 2);
    CHECK(c.strText == QStringLiteral("PLC1 断开 03:12"));
    CHECK(c.strTip.contains(QStringLiteral("重连第 4 次")));
    // 从站（连接中）也算没通：从站断了原先完全没有迹象
    links[1].nState = 1;
    c = commChipOf(links, mapDown, 1000 + 192000);
    CHECK(c.strText == QStringLiteral("2 路通信断开：PLC1、扫码"));
    CHECK(downDurationText(3723000) == QStringLiteral("1:02:03"));
    CHECK(downDurationText(-5) == QStringLiteral("00:00"));
}

TEST_CASE("B3 通信记账: 断满 10 秒报一次、不重复报；通上后再断再报；闪断不报；换方案删掉的通道清干净") {
    QHash<QString, qint64> mapDown;
    QSet<QString> setAlarmed;
    const qint64 k = 10000;
    QVector<CommLinkInfo> links{{QStringLiteral("PLC1"), 2, 0}};
    CHECK(trackCommLinks(links, 0, k, &mapDown, &setAlarmed).isEmpty());   // 通着
    // 闪断 3 秒又回来：不报
    links[0].nState = 0;
    CHECK(trackCommLinks(links, 1000, k, &mapDown, &setAlarmed).isEmpty());
    CHECK(mapDown.value(QStringLiteral("PLC1")) == 1000);   // 记下第一次看到断开的时刻
    CHECK(trackCommLinks(links, 4000, k, &mapDown, &setAlarmed).isEmpty());
    links[0].nState = 2;
    CHECK(trackCommLinks(links, 5000, k, &mapDown, &setAlarmed).isEmpty());
    CHECK(mapDown.isEmpty());
    // 真断了：满 10 秒那一刻报一次，之后每秒都不再报（否则台账每秒一条）
    links[0].nState = 1;   // 连接中也算没通
    CHECK(trackCommLinks(links, 6000, k, &mapDown, &setAlarmed).isEmpty());
    CHECK(trackCommLinks(links, 15999, k, &mapDown, &setAlarmed).isEmpty());
    CHECK(trackCommLinks(links, 16000, k, &mapDown, &setAlarmed) == QStringList{QStringLiteral("PLC1")});
    CHECK(trackCommLinks(links, 17000, k, &mapDown, &setAlarmed).isEmpty());
    CHECK(trackCommLinks(links, 99000, k, &mapDown, &setAlarmed).isEmpty());
    // 通上后再断：重新计时、满 10 秒再报一次
    links[0].nState = 2;
    CHECK(trackCommLinks(links, 100000, k, &mapDown, &setAlarmed).isEmpty());
    CHECK(setAlarmed.isEmpty());
    links[0].nState = 0;
    CHECK(trackCommLinks(links, 101000, k, &mapDown, &setAlarmed).isEmpty());
    CHECK(trackCommLinks(links, 111000, k, &mapDown, &setAlarmed) == QStringList{QStringLiteral("PLC1")});
    // 换方案后这个通道没了：两张表都清掉
    CHECK(trackCommLinks({}, 112000, k, &mapDown, &setAlarmed).isEmpty());
    CHECK(mapDown.isEmpty());
    CHECK(setAlarmed.isEmpty());
}

TEST_CASE("A8 底栏: 停用 N——没有停用的就藏起来") {
    CHECK(disabledChipText(0).isEmpty());
    CHECK(disabledChipText(-1).isEmpty());
    CHECK(disabledChipText(7) == QStringLiteral("停用 7"));
}

// 20260925 ZJH P3 复查 R9：停线 / 没自动启动时通道本来就没开——原先照样记账、红字「断开」、10 秒后报一条通信错误（误报）。
// 没在跑时这一格说「已停」，中性色；方案里没有通道照旧藏起来
TEST_CASE("P3 复查 R9: 工位没在跑，通信那一格写已停、不当断开") {
    const QVector<CommLinkInfo> vecLinks{{QStringLiteral("PLC1"), 0, 0}, {QStringLiteral("MES"), 0, 0}};
    const CommChip chip = commChipIdle(vecLinks);
    CHECK(chip.strText == QStringLiteral("通信 已停"));
    CHECK(chip.nTone == 1);                                   // 次要色，不是红
    CHECK(chip.strTip.contains(QStringLiteral("PLC1")));
    CHECK(commChipIdle({}).strText.isEmpty());                // 没有通道：藏起来
}
