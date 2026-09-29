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

// 20260929 ZJH 16 位显示：单值文字公开给 GL 引擎的读数用——两个引擎报的数字写法必须一样。
// 16 位的数要原样整写（不能是 40508.0 或 4.0508e+04），int2 的负数带负号，real 的小数照 5 位有效数字
TEST_CASE("16 位显示 像素读数: 单值文字——整数不带小数（含 16 位与负数），浮点 5 位有效数字") {
    CHECK(pixelValueText(165.0) == QStringLiteral("165"));
    CHECK(pixelValueText(40508.0) == QStringLiteral("40508"));     // uint2 的数
    CHECK(pixelValueText(65535.0) == QStringLiteral("65535"));     // uint2 上限
    CHECK(pixelValueText(-980.0) == QStringLiteral("-980"));       // int2 负数
    CHECK(pixelValueText(264.5) == QStringLiteral("264.5"));       // real 小数
    CHECK(pixelValueText(0.123456) == QStringLiteral("0.12346"));  // 5 位有效数字
}

// 20260925 ZJH B5：前缀跟着预览切的那张图走（底图 / 输入 / 输出），缺省仍是「底图」
TEST_CASE("B5 像素读数: 前缀可换") {
    CHECK(pixelReadoutText(640, 480, false, 0, 0, {}, QStringLiteral("输出")) == QStringLiteral("输出 640×480"));
    CHECK(pixelReadoutText(640, 480, true, 1, 2, {7}, QStringLiteral("输入")) == QStringLiteral("输入 640×480 · x 2 y 1 · 灰度 7"));
    CHECK(pixelReadoutText(640, 480, false, 0, 0, {}).startsWith(QStringLiteral("底图 ")));
}
