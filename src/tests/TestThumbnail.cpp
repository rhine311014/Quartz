// 20260915 ZJH M3-T4：HImage → QImage 缩略图——长边缩到上限且保宽高比、小图不放大、三通道走 RGB888、非 byte 先转、坏输入不抛
#include <doctest/doctest.h>
#include "Thumbnail.h"
#include <HalconCpp.h>
using namespace quartz::ui;

TEST_CASE("Thumbnail: 灰度按长边缩、保宽高比；小图不放大；未初始化返回空") {
    HalconCpp::HImage ho;
    ho.GenImageConst("byte", 640, 480);
    const QImage img = thumbnailOf(ho, 160);
    REQUIRE_FALSE(img.isNull());
    CHECK(img.width() == 160);
    CHECK(img.height() == 120);
    CHECK(img.format() == QImage::Format_Grayscale8);
    HalconCpp::HImage hoSmall;
    hoSmall.GenImageConst("byte", 64, 48);
    const QImage small = thumbnailOf(hoSmall, 160);
    CHECK(small.width() == 64);   // 不放大
    CHECK(small.height() == 48);
    CHECK(thumbnailOf(HalconCpp::HImage(), 160).isNull());
    CHECK(thumbnailOf(ho, 0).isNull());
}

TEST_CASE("Thumbnail: 三通道走 RGB888 且像素值对得上；uint2 先转 byte") {
    HalconCpp::HImage r, g, b;
    r.GenImageConst("byte", 32, 16); g.GenImageConst("byte", 32, 16); b.GenImageConst("byte", 32, 16);
    // 三通道各填一个常数：R=200 G=100 B=50，缩略图上任一像素都该是这组值
    r = r.PaintRegion(r.GetDomain(), 200.0, "fill");
    g = g.PaintRegion(g.GetDomain(), 100.0, "fill");
    b = b.PaintRegion(b.GetDomain(), 50.0, "fill");
    const HalconCpp::HImage rgb = r.Compose3(g, b);
    const QImage img = thumbnailOf(rgb, 16);
    REQUIRE_FALSE(img.isNull());
    CHECK(img.format() == QImage::Format_RGB888);
    CHECK(img.width() == 16);
    CHECK(img.height() == 8);
    const QColor c = img.pixelColor(3, 3);
    CHECK(c.red() == 200); CHECK(c.green() == 100); CHECK(c.blue() == 50);
    HalconCpp::HImage u16;
    u16.GenImageConst("uint2", 40, 20);
    const QImage img16 = thumbnailOf(u16, 20);
    REQUIRE_FALSE(img16.isNull());
    CHECK(img16.format() == QImage::Format_Grayscale8);
    CHECK(img16.width() == 20);
}
