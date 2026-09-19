// 20260919 ZJH P3「自动建议」（用户 09-19「研究下大厂的做法」，对标 MERLIC 的 easyTouch）。
// 这一组用例照的设计选择：
//   ① **两个极性都试**——现场既有亮件暗底也有暗件亮底。只试一种的话有一半的图会得到一个罩住**背景**的
//      建议，而那正是"错的建议比没有建议更糟"的情形：用户以为软件已经替他找对了，直接按下一步，
//      到产线上才发现模型是背景。所以两种底色各来一条用例，缺一不可；
//   ② 猜不出来时必须**明说猜不出来**（bValid=false），不返回一个凑合的框；
//   ③ 大图走缩图提速，但结果必须是**原图**坐标——放回去时除错了比例，框会落在图的左上角一小块，
//      而且看着还挺像回事。
#include <doctest/doctest.h>

#include "ModelSuggest.h"

#include <HalconCpp.h>
#include <QVariantMap>
#include <cmath>

using namespace quartz::ui;
using namespace HalconCpp;

namespace {

// 20260919 ZJH 合成图：整幅一个底色，中间一个已知位置的方块。
// 方块的外接框是**手算出来的常数**，建议框该落在它附近（含 5% 外扩）
HImage blockOn(Hlong nW, Hlong nH, double dBg, double dFg,
               double dR1, double dC1, double dR2, double dC2) {
    HImage img;
    img.GenImageConst("byte", nW, nH);
    img = img.ScaleImage(0.0, dBg);
    HRegion rect;
    rect.GenRectangle1(dR1, dC1, dR2, dC2);
    return img.PaintRegion(rect, dFg, HTuple("fill"));
}

double v(const QVariantMap& roi, const char* szKey) {
    return roi.value(QString::fromUtf8(szKey)).toDouble();
}

// 建议框有没有大致罩住那个方块：四条边各自在容差之内
void checkCovers(const RoiSuggestion& s, double dR1, double dC1, double dR2, double dC2, double dTol) {
    REQUIRE(s.bValid);
    CHECK(std::abs(v(s.roi, "r1") - dR1) < dTol);
    CHECK(std::abs(v(s.roi, "c1") - dC1) < dTol);
    CHECK(std::abs(v(s.roi, "r2") - dR2) < dTol);
    CHECK(std::abs(v(s.roi, "c2") - dC2) < dTol);
}

}   // namespace

TEST_CASE("ModelSuggest 09-19: 暗底亮件——猜中方块并外扩一圈") {
    // 400×300，方块行 80..179（高 100）、列 100..249（宽 150），占比 12.5%
    const HImage img = blockOn(400, 300, 30.0, 220.0, 80.0, 100.0, 179.0, 249.0);
    const RoiSuggestion s = suggestModelRoi(img);
    REQUIRE_MESSAGE(s.bValid, s.strWhy.toStdString());
    // 20260919 ZJH 外扩 5%：高 100 → 上下各 5，宽 150 → 左右各 7.5。
    // 容差给 6 px——这条用例要证明的是"框住了那个方块"，不是外接框的像素精度
    checkCovers(s, 75.0, 92.5, 184.0, 256.5, 6.0);
    // 外扩是**必须**的：形状匹配匹的是梯度，贴着前景边缘切会把最有用的那一圈切掉一半
    CHECK(v(s.roi, "r1") < 80.0);
    CHECK(v(s.roi, "c1") < 100.0);
    CHECK(v(s.roi, "r2") > 179.0);
    CHECK(v(s.roi, "c2") > 249.0);
    // 占比读数要对得上（界面拿它显示「框住了约 x%」）
    CHECK(s.dCoverage > 0.1);
    CHECK(s.dCoverage < 0.25);
    CHECK(s.strWhy.contains(QStringLiteral("较亮")));
}

TEST_CASE("ModelSuggest 09-19: 亮底暗件——反过来也猜得中（两个极性都试了）") {
    // 20260919 ZJH 这条与上一条是**一对**，缺了它就只证明了"亮件能猜中"。
    // 只试一种极性的实现会在这里给出一个罩住整个背景的框，或者干脆 bValid=false
    const HImage img = blockOn(400, 300, 220.0, 30.0, 80.0, 100.0, 179.0, 249.0);
    const RoiSuggestion s = suggestModelRoi(img);
    REQUIRE_MESSAGE(s.bValid, s.strWhy.toStdString());
    checkCovers(s, 75.0, 92.5, 184.0, 256.5, 6.0);
    CHECK(s.strWhy.contains(QStringLiteral("较暗")));
}

TEST_CASE("ModelSuggest 09-19: 大图走缩图提速，但框是按原图坐标给的") {
    // 2048×1536，缩放比 512/2048 = 0.25。方块行 400..799、列 600..1199
    const HImage img = blockOn(2048, 1536, 30.0, 220.0, 400.0, 600.0, 799.0, 1199.0);
    const RoiSuggestion s = suggestModelRoi(img);
    REQUIRE_MESSAGE(s.bValid, s.strWhy.toStdString());
    // 20260919 ZJH 放回原图坐标是这条的要害：除错了比例，框会落在左上角一小块（行列都只有原来的 1/4），
    // 而且看着还挺像回事——这种错在界面上不容易一眼看穿，必须用例来钉。
    // 外扩后应为 行 380..819、列 570..1229；缩图往返有取整损失，容差给 24 px（约缩图上的 6 px）
    checkCovers(s, 380.0, 570.0, 819.0, 1229.0, 24.0);
    // 框必须落在**原图**图幅内
    CHECK(v(s.roi, "r2") <= 1535.0);
    CHECK(v(s.roi, "c2") <= 2047.0);
    CHECK(v(s.roi, "r1") >= 0.0);
    CHECK(v(s.roi, "c1") >= 0.0);
}

TEST_CASE("ModelSuggest 09-19: 猜不出来就明说，不给凑合的框") {
    // ① 整幅一个灰度：没有任何可分的东西
    {
        HImage flat;
        flat.GenImageConst("byte", 400, 300);
        flat = flat.ScaleImage(0.0, 128.0);
        const RoiSuggestion s = suggestModelRoi(flat);
        CHECK_FALSE(s.bValid);
        CHECK(s.roi.isEmpty());                     // 不给凑合的框
        CHECK_FALSE(s.strWhy.isEmpty());            // 但要说清为什么
    }
    // ② 前景占了 95%：不是"一个零件"该有的样子（多半是分错了极性，或者画面里根本没有件）
    {
        const HImage huge = blockOn(400, 300, 30.0, 220.0, 5.0, 5.0, 294.0, 394.0);
        const RoiSuggestion s = suggestModelRoi(huge);
        CHECK_FALSE(s.bValid);
        CHECK(s.strWhy.contains(QStringLiteral("手动")));   // 告诉用户该怎么办，不是只说失败
    }
    // ③ 图太小：连通域与开运算在这个尺度上都没有意义
    {
        const HImage tiny = blockOn(20, 20, 30.0, 220.0, 5.0, 5.0, 12.0, 12.0);
        const RoiSuggestion s = suggestModelRoi(tiny);
        CHECK_FALSE(s.bValid);
        CHECK(s.strWhy.contains(QStringLiteral("太小")));
    }
    // ④ 根本没有图（未初始化的句柄）：不能抛，也不能崩
    {
        const RoiSuggestion s = suggestModelRoi(HImage());
        CHECK_FALSE(s.bValid);
        CHECK(s.strWhy.contains(QStringLiteral("工作图")));
    }
}
