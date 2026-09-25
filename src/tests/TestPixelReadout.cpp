// 20260925 ZJH B1：像素读数文字
#include <doctest/doctest.h>

#include "PixelReadout.h"

using namespace quartz::ui;

TEST_CASE("B1 像素读数: 灰度 / RGB / 浮点 / 图外 / 没有底图") {
    CHECK(pixelReadoutText(0, 0, true, 1, 2, {5}).isEmpty());   // 没有底图：什么都不写
    CHECK(pixelReadoutText(1920, 1080, false, 0, 0, {}) == QStringLiteral("底图 1920×1080"));
    // x 是列、y 是行（与 HALCON / 阿丘一致）
    CHECK(pixelReadoutText(1920, 1080, true, 52, 166, {165}) == QStringLiteral("底图 1920×1080 · x 166 y 52 · 灰度 165"));
    CHECK(pixelReadoutText(640, 480, true, 1, 2, {12, 34, 56}) == QStringLiteral("底图 640×480 · x 2 y 1 · RGB 12,34,56"));
    CHECK(pixelReadoutText(640, 480, true, 1, 2, {0.123456}) == QStringLiteral("底图 640×480 · x 2 y 1 · 灰度 0.12346"));
    CHECK(pixelReadoutText(640, 480, true, 1, 2, {}) == QStringLiteral("底图 640×480 · x 2 y 1"));   // 取不到值：坐标照报
}
