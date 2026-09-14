// 20260913 ZJH 烧叠加图的纯逻辑。源文件直接编进测试目标（照 SolutionAssembler.cpp 的既有做法），
// 不经过 DLL——这一层只吃「一块紧凑像素 + 一串图元」，不需要 Qt 应用实例就能测形状。
// **文字不在这里测**：drawText 要字体数据库、要 QGuiApplication，而本测试进程只有 QCoreApplication；
// 文字由探针子进程覆盖（它内部的 DLL 自带 QGuiApplication 与 offscreen 插件）。
#include <doctest/doctest.h>
#include "OverlayPainter.h"
#include <vector>

TEST_CASE("烧叠加图：画过的地方变了，没画的地方逐字节未变") {
    // 20260913 ZJH 造一张 64×64 全黑灰度底图
    std::vector<unsigned char> pixels(64 * 64, 0);
    quartz::host::BaseImage    base;
    base.pData     = pixels.data();
    base.nWidth    = 64;
    base.nHeight   = 64;
    base.nChannels = 1;
    base.nStride   = 64;

    quartz::abi::OverlayItem circle;
    circle.kind    = quartz::abi::OverlayKind::Circle;
    circle.color   = quartz::abi::OverlayColor::Ok;
    circle.dRow    = 32;
    circle.dCol    = 32;
    circle.dRadius = 20;

    const QImage img = quartz::host::bakeOverlay(base, {circle});
    REQUIRE(img.width() == 64);
    REQUIRE(img.height() == 64);
    REQUIRE(img.format() == QImage::Format_RGB888);

    // 20260913 ZJH 圆周上（行 32、列 12 附近）应当被画到
    bool bTouched = false;
    for (int c = 10; c <= 14 && !bTouched; ++c) {
        if (img.pixel(c, 32) != qRgb(0, 0, 0)) bTouched = true;
    }
    CHECK(bTouched);

    // 20260913 ZJH 远离圆周的角落必须**逐字节未变**。只断言「画了东西」照不出画错位置——
    // 一个画在错误坐标上的圆同样能让上面那条过
    CHECK(img.pixel(1, 1) == qRgb(0, 0, 0));
    CHECK(img.pixel(62, 62) == qRgb(0, 0, 0));
    CHECK(img.pixel(32, 32) == qRgb(0, 0, 0));   // 圆心不该被填充（只描边）
}

TEST_CASE("烧叠加图：行列不许写反") {
    // 20260913 ZJH 图元坐标是 col = x、row = y。把行列写反在正方形上完全看不出来，
    // 所以这里用**长方形底图加一条只沿某一行的水平线**：写反的话线会落到图外或另一处。
    // 底图 40 宽 × 20 高，线画在 row = 5，从 col 0 到 col 39
    std::vector<unsigned char> pixels(40 * 20, 0);
    quartz::host::BaseImage    base;
    base.pData     = pixels.data();
    base.nWidth    = 40;
    base.nHeight   = 20;
    base.nChannels = 1;
    base.nStride   = 40;

    quartz::abi::OverlayItem line;
    line.kind  = quartz::abi::OverlayKind::Polyline;
    line.color = quartz::abi::OverlayColor::Ng;
    line.pts   = {QPointF(0, 5), QPointF(39, 5)};   // 已是 (x, y)

    const QImage img = quartz::host::bakeOverlay(base, {line});
    REQUIRE(img.width() == 40);
    REQUIRE(img.height() == 20);
    // 20260913 ZJH 第 5 行靠右端被画到（若把 x/y 弄反，x=39 会越出高度 20，右端必然是黑的）
    CHECK(img.pixel(35, 5) != qRgb(0, 0, 0));
    // 20260913 ZJH 第 15 行一个点都不许被碰
    CHECK(img.pixel(35, 15) == qRgb(0, 0, 0));
}

TEST_CASE("烧叠加图：三种语义色互不相同") {
    std::vector<unsigned char> pixels(32 * 32, 0);
    quartz::host::BaseImage    base;
    base.pData     = pixels.data();
    base.nWidth    = 32;
    base.nHeight   = 32;
    base.nChannels = 1;
    base.nStride   = 32;

    auto lineOf = [](quartz::abi::OverlayColor c) {
        quartz::abi::OverlayItem it;
        it.kind  = quartz::abi::OverlayKind::Polyline;
        it.color = c;
        it.pts   = {QPointF(0, 16), QPointF(31, 16)};
        return it;
    };
    const QRgb ok =
        quartz::host::bakeOverlay(base, {lineOf(quartz::abi::OverlayColor::Ok)}).pixel(16, 16);
    const QRgb ng =
        quartz::host::bakeOverlay(base, {lineOf(quartz::abi::OverlayColor::Ng)}).pixel(16, 16);
    const QRgb info =
        quartz::host::bakeOverlay(base, {lineOf(quartz::abi::OverlayColor::Info)}).pixel(16, 16);
    CHECK(ok != ng);
    CHECK(ok != info);
    CHECK(ng != info);
}

TEST_CASE("烧叠加图：彩色底图原样铺，没有叠加时逐像素等于底图") {
    // 20260913 ZJH 三通道底图铺成 RGB 时最容易犯的错是「只拷第一个通道」或「通道拧了」。
    // 用三个分量各不相同的底图照它——三个都一样的话拧了也看不出来
    std::vector<unsigned char> pixels(4 * 2 * 3);
    for (int r = 0; r < 2; ++r) {
        for (int c = 0; c < 4; ++c) {
            unsigned char* p = pixels.data() + (r * 4 + c) * 3;
            p[0] = static_cast<unsigned char>(10 + c);    // R
            p[1] = static_cast<unsigned char>(100 + c);   // G
            p[2] = static_cast<unsigned char>(200 + c);   // B
        }
    }
    quartz::host::BaseImage base;
    base.pData     = pixels.data();
    base.nWidth    = 4;
    base.nHeight   = 2;
    base.nChannels = 3;
    base.nStride   = 12;

    const QImage img = quartz::host::bakeOverlay(base, {});
    REQUIRE(img.width() == 4);
    REQUIRE(img.height() == 2);
    for (int r = 0; r < 2; ++r) {
        for (int c = 0; c < 4; ++c) {
            CHECK(img.pixel(c, r) == qRgb(10 + c, 100 + c, 200 + c));
        }
    }
}
