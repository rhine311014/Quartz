// 20260915 ZJH M8-T3 第二刀（U-15）：多工位分页的纯逻辑。9 格一页；0 个工位也是一页；越界页夹住；每页的工位按原顺序切片
#include <doctest/doctest.h>

#include "StationPager.h"

using namespace quartz::ui;

TEST_CASE("StationPager: 页数——9 个以内一页，第 10 个起翻页，0 个也算一页") {
    CHECK(pageCountFor(0) == 1);
    CHECK(pageCountFor(1) == 1);
    CHECK(pageCountFor(9) == 1);
    CHECK(pageCountFor(10) == 2);
    CHECK(pageCountFor(18) == 2);
    CHECK(pageCountFor(19) == 3);
    CHECK(pageOfIndex(0) == 0);
    CHECK(pageOfIndex(8) == 0);
    CHECK(pageOfIndex(9) == 1);
    CHECK(pageOfIndex(17) == 1);
    CHECK(pageOfIndex(18) == 2);
    CHECK(pageOfIndex(-3) == 0);
}

TEST_CASE("StationPager: 页号夹进合法范围") {
    CHECK(clampPage(-1, 12) == 0);
    CHECK(clampPage(0, 12) == 0);
    CHECK(clampPage(1, 12) == 1);
    CHECK(clampPage(5, 12) == 1);
    CHECK(clampPage(3, 0) == 0);
}

TEST_CASE("StationPager: 每页的工位按原顺序切片，最后一页只有剩下的，越界页为空") {
    QStringList lst;
    for (int i = 1; i <= 12; ++i) lst << QStringLiteral("工位%1").arg(i);
    const QStringList p0 = stationsOnPage(lst, 0);
    const QStringList p1 = stationsOnPage(lst, 1);
    REQUIRE(p0.size() == 9);
    CHECK(p0.first() == QStringLiteral("工位1"));
    CHECK(p0.last() == QStringLiteral("工位9"));
    REQUIRE(p1.size() == 3);
    CHECK(p1.first() == QStringLiteral("工位10"));
    CHECK(p1.last() == QStringLiteral("工位12"));
    CHECK(stationsOnPage(lst, 2).isEmpty());
    CHECK(stationsOnPage(lst, -1).isEmpty());
    CHECK(stationsOnPage(QStringList(), 0).isEmpty());
}

TEST_CASE("StationPager: 页标签从 1 起显示") {
    CHECK(pageLabel(0, 2) == QStringLiteral("第 1 / 2 页"));
    CHECK(pageLabel(1, 2) == QStringLiteral("第 2 / 2 页"));
    CHECK(pageLabel(0, 0) == QStringLiteral("第 1 / 1 页"));   // 0 页数按 1 显示，不出现「第 1 / 0 页」
}
