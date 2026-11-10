// 20261104 ZJH P5-6（用户 11-04「掩膜功能不好用，搜索 visionpro 的掩膜功能和操作进行修改」）：模板掩模的涂抹账目——
// 照 VisionPro Image Mask Editor 的三色（关注 / 不关注 / 不关注但计分）：同一像素只属于一层、涂完裁到图内、
// 「全部设为当前颜色」、选区复制 / 剪切 / 粘贴
#include <doctest/doctest.h>
#include "MaskPaint.h"   // 被测
#include <HalconCpp.h>

using namespace quartz::ui;

namespace {

// 20261104 ZJH 一个轴对齐矩形区域（含端点）
HalconCpp::HRegion rect(double dR1, double dC1, double dR2, double dC2) {
    HalconCpp::HRegion ho;
    ho.GenRectangle1(dR1, dC1, dR2, dC2);
    return ho;
}

// 20261104 ZJH 两个区域重叠的面积
double overlap(const HalconCpp::HRegion& a, const HalconCpp::HRegion& b) {
    if (!a.IsInitialized() || !b.IsInitialized()) return 0.0;
    return maskRegionArea(a.Union1().Intersection(b.Union1()));
}

constexpr int kW = 200;   // 20261104 ZJH 图宽
constexpr int kH = 100;   // 20261104 ZJH 图高

// 20261104 ZJH HALCON 的 clip_region 把区域裁到进程见过的最大图幅（单跑时还没见过 200 宽的图，会被裁到 128 列）：先造一张这么大的图（真软件里图本来就在）
// 20261106 ZJH 订正：裁剪范围按线程算（本线程第一次碰 HALCON 时抄全局值、之后只随本线程建的图长），不是全进程见过的最大图——这里先建图管用，是因为用例与算子在同一条线程上（见 TestRegionClipThread.cpp）
void seeImageSize() {
    HalconCpp::HImage img;
    img.GenImageConst("byte", kW, kH);
}

}  // namespace

TEST_CASE("P5-6 MaskPaint: painting keeps the two layers exclusive; don't care / score / care move pixels between them") {
    seeImageSize();
    MaskLayers l0;   // 20261104 ZJH 起始：两层都没有
    MaskLayers l1;
    QString strErr;
    // 20261104 ZJH 不关注涂 10×10（含端点 11×11 = 121 像素）
    REQUIRE(paintStroke(l0, rect(10, 10, 20, 20), MaskColor::DontCare, kW, kH, &l1, &strErr));
    CHECK(maskRegionArea(l1.hoMask) == doctest::Approx(121.0));
    CHECK(maskRegionArea(l1.hoClutter) == doctest::Approx(0.0));
    // 20261104 ZJH 不关注但计分盖住它的右半边：那一半从掩模挪进负区域
    MaskLayers l2;
    REQUIRE(paintStroke(l1, rect(10, 16, 20, 30), MaskColor::Score, kW, kH, &l2, &strErr));
    CHECK(maskRegionArea(l2.hoMask) == doctest::Approx(11.0 * 6.0));          // 20261104 ZJH 列 10..15 留在掩模
    CHECK(maskRegionArea(l2.hoClutter) == doctest::Approx(11.0 * 15.0));      // 20261104 ZJH 列 16..30 在负区域
    CHECK(overlap(l2.hoMask, l2.hoClutter) == doctest::Approx(0.0));          // 20261104 ZJH 互斥
    // 20261104 ZJH 关注擦一竖条（列 12..18）：两层都少一块
    MaskLayers l3;
    REQUIRE(paintStroke(l2, rect(0, 12, 99, 18), MaskColor::Care, kW, kH, &l3, &strErr));
    CHECK(maskRegionArea(l3.hoMask) == doctest::Approx(11.0 * 2.0));          // 20261104 ZJH 列 10、11
    CHECK(maskRegionArea(l3.hoClutter) == doctest::Approx(11.0 * 12.0));      // 20261104 ZJH 列 19..30
    // 20261104 ZJH 不关注再盖回负区域的一块：那块离开负区域
    MaskLayers l4;
    REQUIRE(paintStroke(l3, rect(10, 25, 20, 30), MaskColor::DontCare, kW, kH, &l4, &strErr));
    CHECK(overlap(l4.hoMask, l4.hoClutter) == doctest::Approx(0.0));
    CHECK(maskRegionArea(l4.hoClutter) == doctest::Approx(11.0 * 6.0));       // 20261104 ZJH 列 19..24
}

TEST_CASE("P5-6 MaskPaint: a stroke over the image edge is clipped to the image (training rejects a mask outside the reference image)") {
    seeImageSize();
    MaskLayers l0;
    MaskLayers l1;
    QString strErr;
    // 20261104 ZJH 画笔贴边：一半在图外
    REQUIRE(paintStroke(l0, rect(-30, -30, 9, 9), MaskColor::DontCare, kW, kH, &l1, &strErr));
    CHECK(maskRegionArea(l1.hoMask) == doctest::Approx(100.0));   // 20261104 ZJH 只剩图里的 10×10
    HalconCpp::HTuple htR1, htC1, htR2, htC2;
    l1.hoMask.SmallestRectangle1(&htR1, &htC1, &htR2, &htC2);
    CHECK(htR1.I() >= 0);
    CHECK(htC1.I() >= 0);
    // 20261104 ZJH 出右下边：进程见过更大的图时 HALCON 不替我们裁（真软件里见过 20 MP 的图，这张才 200×100）
    {
        HalconCpp::HImage imgBig;
        imgBig.GenImageConst("byte", 400, 300);   // 20261104 ZJH 进程见过的最大图幅撑到 400×300
        MaskLayers lEdge;
        REQUIRE(paintStroke(l0, rect(95, 195, 120, 230), MaskColor::DontCare, kW, kH, &lEdge, &strErr));
        CHECK(maskRegionArea(lEdge.hoMask) == doctest::Approx(25.0));   // 20261104 ZJH 只剩图里的 5×5
    }
    // 20261104 ZJH 原来盘上那份出界的：涂一笔顺手收回图内
    MaskLayers lOld;
    lOld.hoMask = rect(90, 190, 140, 260);   // 20261104 ZJH 一半在右下角外
    MaskLayers l2;
    REQUIRE(paintStroke(lOld, rect(0, 0, 1, 1), MaskColor::Score, kW, kH, &l2, &strErr));
    l2.hoMask.SmallestRectangle1(&htR1, &htC1, &htR2, &htC2);
    CHECK(htR2.I() <= kH - 1);
    CHECK(htC2.I() <= kW - 1);
    // 20261104 ZJH 没有图幅：不涂、说原因、输出不动
    MaskLayers lKeep = l2;
    CHECK_FALSE(paintStroke(l2, rect(0, 0, 5, 5), MaskColor::DontCare, 0, 0, &lKeep, &strErr));
    CHECK_FALSE(strErr.isEmpty());
}

TEST_CASE("P5-6 MaskPaint: sameMaskLayers compares both layers pixel by pixel; an uninitialized layer equals an empty one") {
    seeImageSize();
    MaskLayers a;
    a.hoMask = rect(0, 0, 9, 9);
    MaskLayers b;
    b.hoMask = rect(0, 0, 4, 9).Union2(rect(5, 0, 9, 9));   // 20261104 ZJH 两块拼成同一片
    CHECK(sameMaskLayers(a, b));
    HalconCpp::HRegion hoEmpty;
    hoEmpty.GenEmptyRegion();
    b.hoClutter = hoEmpty;                                  // 20261104 ZJH 空区域 = 没有这一层
    CHECK(sameMaskLayers(a, b));
    b.hoClutter = rect(20, 20, 20, 20);                     // 20261104 ZJH 多一个像素
    CHECK_FALSE(sameMaskLayers(a, b));
    CHECK(sameMaskLayers(MaskLayers(), MaskLayers()));
}

TEST_CASE("P5-6 MaskPaint: fill all (VisionPro Erase All) paints the whole image in the current color; care clears both layers") {
    seeImageSize();
    MaskLayers l0;
    l0.hoMask = rect(0, 0, 9, 9);
    l0.hoClutter = rect(50, 50, 59, 59);
    MaskLayers l1;
    QString strErr;
    REQUIRE(paintAll(l0, MaskColor::Score, kW, kH, &l1, &strErr));
    CHECK(maskRegionArea(l1.hoClutter) == doctest::Approx(static_cast<double>(kW * kH)));
    CHECK(maskRegionArea(l1.hoMask) == doctest::Approx(0.0));
    MaskLayers l2;
    REQUIRE(paintAll(l1, MaskColor::Care, kW, kH, &l2, &strErr));
    CHECK(maskRegionArea(l2.hoMask) == doctest::Approx(0.0));
    CHECK(maskRegionArea(l2.hoClutter) == doctest::Approx(0.0));
}

TEST_CASE("P5-6 MaskPaint: copy a selection and paste it elsewhere; the pasted block repaints what it covers, cut = copy then care") {
    seeImageSize();
    MaskLayers l0;
    l0.hoMask = rect(10, 10, 14, 14);      // 20261104 ZJH 5×5 不关注
    l0.hoClutter = rect(10, 15, 14, 19);   // 20261104 ZJH 紧挨着 5×5 不关注但计分
    MaskClip clip;
    QString strErr;
    REQUIRE(copyMaskRect(l0, 10, 10, 19, 19, kW, kH, &clip, &strErr));   // 20261104 ZJH 选区 10×10
    CHECK(clip.bValid);
    CHECK(clip.dHeight == doctest::Approx(10.0));
    CHECK(clip.dWidth == doctest::Approx(10.0));
    CHECK(maskRegionArea(clip.hoMask) == doctest::Approx(25.0));
    CHECK(maskRegionArea(clip.hoClutter) == doctest::Approx(25.0));
    // 20261104 ZJH 落点上原来有一块负区域：粘过去之后块里按块重涂（块里没涂的位置变成关注）
    MaskLayers lTarget = l0;
    lTarget.hoClutter = lTarget.hoClutter.Union2(rect(60, 60, 69, 69));
    MaskLayers l1;
    REQUIRE(pasteMaskClip(lTarget, clip, 60, 60, kW, kH, &l1, &strErr));
    CHECK(overlap(l1.hoMask, rect(60, 60, 64, 64)) == doctest::Approx(25.0));      // 20261104 ZJH 块里的不关注落到了这里
    CHECK(overlap(l1.hoClutter, rect(60, 65, 64, 69)) == doctest::Approx(25.0));   // 20261104 ZJH 块里的不关注但计分
    CHECK(overlap(l1.hoClutter, rect(65, 60, 69, 69)) == doctest::Approx(0.0));    // 20261104 ZJH 块里没涂的那半：原来的负区域被擦掉
    CHECK(overlap(l1.hoMask, l1.hoClutter) == doctest::Approx(0.0));
    CHECK(maskRegionArea(l1.hoMask) == doctest::Approx(50.0));                     // 20261104 ZJH 原来那块还在
    // 20261104 ZJH 贴到图边外一半：裁到图内
    MaskLayers l2;
    REQUIRE(pasteMaskClip(l0, clip, kH - 3, kW - 3, kW, kH, &l2, &strErr));
    HalconCpp::HTuple htR1, htC1, htR2, htC2;
    l2.hoMask.SmallestRectangle1(&htR1, &htC1, &htR2, &htC2);
    CHECK(htR2.I() <= kH - 1);
    CHECK(htC2.I() <= kW - 1);
    // 20261104 ZJH 选区太小 / 没复制过：拒，说原因
    MaskClip bad;
    CHECK_FALSE(copyMaskRect(l0, 5, 5, 5.4, 5.4, kW, kH, &bad, &strErr));
    CHECK_FALSE(pasteMaskClip(l0, MaskClip(), 0, 0, kW, kH, &l2, &strErr));
    CHECK_FALSE(strErr.isEmpty());
}
