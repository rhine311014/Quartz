// 20260904 ZJH 视图几何：HALCON SetPart 矩形的缩放/平移/适配、屏幕到图像坐标、ROI JSON 与 drawing object 参数互转
#include <doctest/doctest.h>
#include "Theme.h"   // 20260907 ZJH U1-a Task 4：overlayColorName 改按令牌算色，下面的用例改成对令牌比对
#include "ViewGeometry.h"
#include <QVariantMap>
#include <cmath>
using namespace quartz::ui;
using namespace quartz::abi;

TEST_CASE("ViewGeometry: 适配、缩放、平移都夹在图像范围内") {
    // 20260904 ZJH 适配：宽高比不同时按较小的缩放比来，短边留白居中；SetPart 的矩形允许超出图像，HALCON 自己填背景
    // 20260904 ZJH 自检修正：以下两组期望值按 pillarbox/letterbox 的物理定义重新核算过——视图比图像更「扁」（更宽）时，
    // 图像的高先顶满视图高度（行方向不留白、贴边），列方向反而超出图像两侧留白（4:3 的片子放进 16:9 银幕，是画面左右留黑边，
    // 不是上下留黑边）；原始期望值把留白方向写反了，会让 fitRect 在真正变宽的窗口里把图缩成一条窄带，是看得出来的界面错误
    const ViewRect fit = fitRect(640, 480, 800, 400);   // 视图更扁：以高为准，列方向留白
    CHECK(fit.dRow1 == doctest::Approx(0.0));
    CHECK(fit.dRow2 == doctest::Approx(479.0));
    CHECK((fit.dCol1 + fit.dCol2) / 2.0 == doctest::Approx(319.5));           // 居中
    CHECK(fit.dCol2 - fit.dCol1 == doctest::Approx(479.0 * 800.0 / 400.0));   // 视图宽高比
    const ViewRect fit2 = fitRect(640, 480, 400, 800);   // 视图更瘦：以宽为准，行方向留白
    CHECK(fit2.dCol1 == doctest::Approx(0.0));
    CHECK(fit2.dCol2 == doctest::Approx(639.0));
    CHECK((fit2.dRow1 + fit2.dRow2) / 2.0 == doctest::Approx(239.5));

    // 20260904 ZJH 缩放：锚点（鼠标下那个图像点）在缩放前后落在同一处，这是「以鼠标为中心缩放」的定义
    const ViewRect base{0.0, 0.0, 479.0, 639.0};
    const ViewRect zoomed = zoomRect(base, 0.5, 100.0, 200.0, 640, 480);      // 0.5 = 放大一倍（矩形变小）
    CHECK(zoomed.dRow2 - zoomed.dRow1 == doctest::Approx(479.0 * 0.5));
    CHECK(zoomed.dCol2 - zoomed.dCol1 == doctest::Approx(639.0 * 0.5));
    const double dAnchorFracRow = (100.0 - base.dRow1) / (base.dRow2 - base.dRow1);
    const double dAnchorFracRow2 = (100.0 - zoomed.dRow1) / (zoomed.dRow2 - zoomed.dRow1);
    CHECK(dAnchorFracRow2 == doctest::Approx(dAnchorFracRow));

    // 20260904 ZJH 缩放上限：不许把矩形缩到 1 像素以下（再缩就只剩噪点，鼠标也无法退出来）
    ViewRect tiny = base;
    for (int i = 0; i < 40; ++i) tiny = zoomRect(tiny, 0.5, 240.0, 320.0, 640, 480);
    CHECK(tiny.dRow2 - tiny.dRow1 >= 1.0);
    CHECK(tiny.dCol2 - tiny.dCol1 >= 1.0);
    // 20260904 ZJH 缩放下限：最多缩到图像的 8 倍外框，再缩没有意义
    ViewRect huge = base;
    for (int i = 0; i < 40; ++i) huge = zoomRect(huge, 2.0, 240.0, 320.0, 640, 480);
    CHECK(huge.dRow2 - huge.dRow1 <= 480.0 * 8.0 + 1.0);

    // 20260904 ZJH 平移：整体挪动，尺寸不变；挪到离图像太远时被拉回来（图像至少留一半在视野里）
    const ViewRect moved = panRect(base, 30.0, -20.0, 640, 480);
    CHECK(moved.dRow2 - moved.dRow1 == doctest::Approx(base.dRow2 - base.dRow1));
    CHECK(moved.dRow1 == doctest::Approx(30.0));
    CHECK(moved.dCol1 == doctest::Approx(-20.0));
    const ViewRect far = panRect(base, 100000.0, 0.0, 640, 480);
    CHECK(far.dRow1 < 480.0);   // 没被推到图像外面去
}

TEST_CASE("ViewGeometry: 屏幕坐标转图像坐标、语义色、ROI 与 drawing object 参数互转") {
    const ViewRect part{0.0, 0.0, 479.0, 639.0};
    double dRow = 0, dCol = 0;
    widgetToImage(part, 640, 480, 0, 0, &dRow, &dCol);
    CHECK(dRow == doctest::Approx(0.0));
    CHECK(dCol == doctest::Approx(0.0));
    widgetToImage(part, 640, 480, 320, 240, &dRow, &dCol);
    CHECK(dRow == doctest::Approx(479.0 * 240.0 / 480.0));
    CHECK(dCol == doctest::Approx(639.0 * 320.0 / 640.0));
    // 20260904 ZJH 视图被拉伸时按各自方向的比例换算，不假设等比
    widgetToImage(part, 1280, 240, 640, 120, &dRow, &dCol);
    CHECK(dCol == doctest::Approx(639.0 * 0.5));
    CHECK(dRow == doctest::Approx(479.0 * 0.5));

    // 20260907 ZJH U1-a Task 4：overlayColorName 改按 Theme::instance().tokens() 取色，不再是写死的 HALCON
    // 颜色名——用例改成直接对当前令牌比对，而不是断言某个具体十六进制值：这样无论本进程此刻的全局主题是
    // 深是浅（doctest 同进程跑多个用例，Theme 单例是全局态，TestTheme.cpp 的用例会切换它），本用例验证的
    // 真实不变量「overlayColorName 与 tokens() 同源」都成立，不会因为用例执行顺序不同而偶发失败
    const ThemeTokens& t = Theme::instance().tokens();
    CHECK(std::string(overlayColorName(OverlayColor::Ok)) == t.colorOk.name().toStdString());
    CHECK(std::string(overlayColorName(OverlayColor::Ng)) == t.colorNg.name().toStdString());
    CHECK(std::string(overlayColorName(OverlayColor::Info)) == t.colorAccent.name().toStdString());

    ParamSpec spec;
    spec.type = ParamType::Roi;
    spec.lstEnumText = {QStringLiteral("rect2")};
    CHECK(roiShapeOf(spec) == "rect2");
    ParamSpec noShape;
    noShape.type = ParamType::Roi;
    CHECK(roiShapeOf(noShape) == "rect1");   // 20260904 ZJH 没写形状按最常见的 rect1 兜底，不让界面崩

    // 20260904 ZJH rect1：JSON 四个角 ↔ HALCON create_drawing_object_rectangle1(row1,col1,row2,col2)
    QVector<double> params;
    QString strErr;
    REQUIRE(roiToDrawingParams("rect1", QVariantMap{{"r1", 10.0}, {"c1", 20.0}, {"r2", 110.0}, {"c2", 220.0}}, &params, &strErr));
    REQUIRE(params.size() == 4);
    CHECK(params[0] == doctest::Approx(10.0));
    CHECK(params[3] == doctest::Approx(220.0));
    const QVariantMap back = drawingParamsToRoi("rect1", params);
    CHECK(back.value("r2").toDouble() == doctest::Approx(110.0));
    CHECK(back.size() == 4);

    // 20260904 ZJH rect2：row,col,phi,len1,len2（phi 弧度，HALCON 原样）
    REQUIRE(roiToDrawingParams("rect2", QVariantMap{{"row", 100.0}, {"col", 200.0}, {"phi", 0.5}, {"len1", 40.0}, {"len2", 8.0}}, &params, &strErr));
    REQUIRE(params.size() == 5);
    CHECK(params[2] == doctest::Approx(0.5));
    CHECK(drawingParamsToRoi("rect2", params).value("len2").toDouble() == doctest::Approx(8.0));

    // 20260904 ZJH circle：row,col,radius
    REQUIRE(roiToDrawingParams("circle", QVariantMap{{"row", 50.0}, {"col", 60.0}, {"radius", 30.0}}, &params, &strErr));
    REQUIRE(params.size() == 3);
    CHECK(drawingParamsToRoi("circle", params).value("radius").toDouble() == doctest::Approx(30.0));

    // 20260904 ZJH 缺键按 0 补齐但要报出来：方案里手写坏了的 ROI 不能静默变成一个畸形框
    CHECK_FALSE(roiToDrawingParams("circle", QVariantMap{{"row", 50.0}}, &params, &strErr));
    CHECK(strErr.contains("radius"));
    CHECK_FALSE(roiToDrawingParams("nope", QVariantMap{}, &params, &strErr));
    CHECK(strErr.contains("nope"));
    CHECK(drawingParamsToRoi("rect1", QVector<double>{1.0}).isEmpty());   // 参数不够：返回空表，调用方保留原值
}
