// 20260919 ZJH 标准形状建模（用户 09-19 点名看创科，对标它模板设置对话框顶部的「标准形状…」）。
// 这一组用例钉四件事：
//   ① 四种形状各自**真的画出了自己**——用面积区分：同样外接尺寸下 方 > 圆 > 圆环、十字最小。
//      只测"画出来了"的话，一个不管选哪种都画圆的实现照样通过；
//   ② 模型框是图形外接框**再外扩一圈**（形状匹配匹的是梯度，贴边切会切掉半圈边界）；
//   ③ 画布小于图形时自动放大画布，不报错也不把图形截断；
//   ④ 极性反过来（暗图形亮底）也对。
#include <doctest/doctest.h>

#include "StandardShape.h"

#include <HalconCpp.h>
#include <QVariantMap>

using namespace quartz::ui;
using namespace HalconCpp;

namespace {

// 图形的面积 = 与底色不同的那些像素。底色 30、图形 220，阈值取中间
double shapeArea(const HImage& img, bool bLightOnDark) {
    const HRegion reg = bLightOnDark ? img.Threshold(128.0, 255.0) : img.Threshold(0.0, 127.0);
    const HTuple ht = reg.Area();
    return ht.Length() > 0 ? ht[0].D() : 0.0;
}

double v(const QVariantMap& roi, const char* szKey) {
    return roi.value(QString::fromUtf8(szKey)).toDouble();
}

StandardShapeSpec specOf(const char* szKind, double dSize = 120.0) {
    StandardShapeSpec s;
    s.strKind = QString::fromUtf8(szKind);
    s.dSize = dSize;
    return s;
}

}   // namespace

TEST_CASE("StandardShape 09-19: 四种形状各画各的，面积关系对得上") {
    const double dSize = 120.0;
    double arr[4] = {0, 0, 0, 0};
    const char* kinds[4] = {"rect", "circle", "ring", "cross"};
    for (int i = 0; i < 4; ++i) {
        HImage img;
        QVariantMap roi;
        QString strErr;
        REQUIRE_MESSAGE(renderStandardShape(specOf(kinds[i], dSize), 400, 400, &img, &roi, &strErr),
                        strErr.toStdString());
        arr[i] = shapeArea(img, true);
        CHECK(arr[i] > 0.0);
    }
    // 20260919 ZJH 面积关系是**手算的**：边长 120 的方 = 14400；直径 120 的圆 = π·60² ≈ 11310；
    // 内径比 0.5 的圆环 = 圆 × (1 − 0.25) ≈ 8482；臂宽比 0.25 的十字 ≈ 120×30×2 − 30² = 6300。
    // 一个"不管选哪种都画圆"的实现会让这四个数全都相等，这一串比较立刻翻
    CHECK(arr[0] == doctest::Approx(14400.0).epsilon(0.02));   // 方
    CHECK(arr[1] == doctest::Approx(11310.0).epsilon(0.02));   // 圆
    CHECK(arr[0] > arr[1]);                                     // 方 > 圆
    CHECK(arr[1] > arr[2]);                                     // 圆 > 圆环
    CHECK(arr[2] > arr[3]);                                     // 圆环 > 十字

    CHECK(standardShapeKinds().size() == 4);
    CHECK(standardShapeLabel(QStringLiteral("cross")) == QStringLiteral("十字"));
    CHECK(standardShapeLabel(QStringLiteral("没这种")) == QStringLiteral("圆"));   // 认不得的一律当圆
}

TEST_CASE("StandardShape 09-19: 模型框比图形大一圈，且落在画布内") {
    HImage img;
    QVariantMap roi;
    QString strErr;
    REQUIRE(renderStandardShape(specOf("circle", 120.0), 400, 400, &img, &roi, &strErr));

    // 图形是 120 px 的圆摆在 400×400 正中 → 外接框 (140,140)-(259,259)，外扩 5%（6 px）后 (134,134)-(265,265)
    CHECK(v(roi, "r1") == doctest::Approx(133.5).epsilon(0.02));
    CHECK(v(roi, "c1") == doctest::Approx(133.5).epsilon(0.02));
    CHECK(v(roi, "r2") == doctest::Approx(265.5).epsilon(0.02));
    CHECK(v(roi, "c2") == doctest::Approx(265.5).epsilon(0.02));
    // 20260919 ZJH 外扩是**必须**的：贴着图形边缘切会把最有用的那一圈边界梯度切掉一半
    CHECK(v(roi, "r2") - v(roi, "r1") > 120.0);
    // 落在画布内
    CHECK(v(roi, "r1") >= 0.0);
    CHECK(v(roi, "c2") <= static_cast<double>(img.Width().L() - 1));
}

TEST_CASE("StandardShape 09-19: 画布装不下就放大画布，不截断图形") {
    // 要一个 300 px 的圆，却只给 100×100 的画布
    HImage img;
    QVariantMap roi;
    QString strErr;
    REQUIRE_MESSAGE(renderStandardShape(specOf("circle", 300.0), 100, 100, &img, &roi, &strErr),
                    strErr.toStdString());
    // 画布被放大到至少装得下图形加一圈
    CHECK(img.Width().L() >= 300);
    CHECK(img.Height().L() >= 300);
    // 图形没被截断：面积仍是完整的 π·150²
    CHECK(shapeArea(img, true) == doctest::Approx(70686.0).epsilon(0.02));

    // 尺寸太小当场拒绝并说清
    HImage img2;
    QVariantMap roi2;
    CHECK_FALSE(renderStandardShape(specOf("circle", 4.0), 400, 400, &img2, &roi2, &strErr));
    CHECK(strErr.contains(QStringLiteral("太小")));
}

TEST_CASE("StandardShape 09-19: 暗图形亮底也对") {
    StandardShapeSpec sp = specOf("rect", 120.0);
    sp.bLightOnDark = false;
    HImage img;
    QVariantMap roi;
    QString strErr;
    REQUIRE(renderStandardShape(sp, 400, 400, &img, &roi, &strErr));
    // 反过来数：暗的那一块才是图形
    CHECK(shapeArea(img, false) == doctest::Approx(14400.0).epsilon(0.02));
    // 亮的那一块是底，面积 = 整幅 − 图形
    CHECK(shapeArea(img, true) == doctest::Approx(400.0 * 400.0 - 14400.0).epsilon(0.02));
}
