// 20260904 ZJH 视图几何：HALCON SetPart 矩形的缩放/平移/适配、屏幕到图像坐标、ROI JSON 与 drawing object 参数互转
#include <doctest/doctest.h>
#include "Theme.h"   // 20260907 ZJH U1-a Task 4：overlayColorName 改按令牌算色，下面的用例改成对令牌比对
#include "ViewGeometry.h"
#include <QSettings>       // 20260907 ZJH T5 终审 m7（D9）：显式钉主题需要调 Theme::apply()，同 TestTheme.cpp 一样要临时换设置作用域
#include <QTemporaryDir>   // 20260907 ZJH 同上
#include <QVariantMap>
#include <QVector>   // 20260921 ZJH 吸附用例收集块宽
#include <cmath>
#include <limits>   // 20260914 ZJH M0-T5：overlayDrawable 用例要 numeric_limits<double>::infinity()
using namespace quartz::ui;
using namespace quartz::abi;

namespace {
// 20260907 ZJH 终审修复波轮 2（简报项 8）：提为文件级 static，理由同 TestTheme.cpp 顶部同名静态量声明处的
// 注释——局部 QTemporaryDir 在用例函数体结束时就会把目录从磁盘删掉，但下面 QSettings::setPath(IniFormat,
// UserScope,...) 登记的自定义路径是进程级、按 (format,scope) 二元组生效、与 org/app 无关，且 Qt 没有提供
// "取消登记"的 API——文件级 static 让目录活到整个测试进程退出，消掉"全局 path 指向已析构临时目录"的隐患
static QTemporaryDir s_tmpThemeDir;
}   // namespace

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

    // 20260907 ZJH U1-a Task 4：overlayColorName 改按 Theme::instance().tokens() 取色，不再是写死的 HALCON 颜色名。
    // 20260907 ZJH T5 终审 m7（D9）订正：原本这里比对的是"当前令牌"（不管进程此刻全局主题是深是浅都自洽），
    // 钉不住"dark 这一套具体应该是什么颜色"，只能测出"自己与自己一致"。改成显式把主题钉死成 Dark 再对
    // darkTokens() 的具体值比对——不这样做的话，若本进程此刻全局主题恰好是 Light（Theme 单例是全局态，
    // TestTheme.cpp 等用例会切换它），下面三条断言会随执行顺序偶发失败或偶然通过。Theme::apply() 内部会落一次
    // QSettings，同 TestTheme.cpp 的既有教训一样不能碰开发机真实的 Quartz/Quartz 设置——套同一层临时作用域，
    // 用完立刻还原，不依赖 TestTheme.cpp 是否已经在本进程跑过、跑没跑完清理
    QSettings::setDefaultFormat(QSettings::IniFormat);
    REQUIRE(s_tmpThemeDir.isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, s_tmpThemeDir.path());
    Theme::setSettingsScope(QStringLiteral("QuartzTest"), QStringLiteral("ViewGeometryTest"));
    // 20260907 ZJH 终审修复波轮 2（简报项 8）：局部变量 + 用例末尾手动两行还原，中间任何一条 REQUIRE/CHECK
    // 失败（doctest 用异常展开当前用例）都会让下面的手动还原跳过不执行，进程级的 QSettings 默认格式/Theme
    // 作用域从此卡在测试专用值上，后面所有测试都会受污染。改成局部 RAII 守卫：不论函数体正常走完还是异常
    // 提前展开，析构都会跑，两条路径统一，不必再枚举"哪些提前返回点也要记得还原"
    struct SettingsRestore {
        ~SettingsRestore() {
            QSettings::setDefaultFormat(QSettings::NativeFormat);
            Theme::setSettingsScope(QStringLiteral("Quartz"), QStringLiteral("Quartz"));
        }
    } guard;
    Theme::instance().apply(ThemeKind::Dark);
    // 20261028 ZJH P3-f（审核 V3）：叠加改取专用令牌（亮色，两套同值）——不再是判定块的暗色填充色
    CHECK(std::string(overlayColorName(OverlayColor::Ok)) == darkTokens().colorOverlayOk.name().toStdString());
    CHECK(std::string(overlayColorName(OverlayColor::Ng)) == darkTokens().colorOverlayNg.name().toStdString());
    CHECK(std::string(overlayColorName(OverlayColor::Info)) == darkTokens().colorOverlayInfo.name().toStdString());
    CHECK(overlayQColor(OverlayColor::Ng) == darkTokens().colorOverlayNg);
    CHECK(overlayQColor(OverlayColor::Ok) == darkTokens().colorOverlayOk);       // 20261028 ZJH 变异 f1：三种都钉住
    CHECK(overlayQColor(OverlayColor::Info) == darkTokens().colorOverlayInfo);
    CHECK(overlayHaloColor() == QColor(Qt::black));
    CHECK(overlayEditColor() == darkTokens().colorOverlayEdit);
    // 20261028 ZJH P3-f：线宽——NG 比 OK 粗；按缩放比换物理像素（150% 屏上 2 → 3、衬边 4 → 6），最细 1
    CHECK(overlayLineWidth(OverlayColor::Ng) > overlayLineWidth(OverlayColor::Ok));
    CHECK(overlayLineWidth(OverlayColor::Info) == overlayLineWidth(OverlayColor::Ok));
    CHECK(overlayLinePx(2.0, 1.5) == 3);
    CHECK(overlayLinePx(4.0, 1.5) == 6);
    CHECK(overlayLinePx(2.0, 1.0) == 2);
    CHECK(overlayLinePx(0.2, 1.0) == 1);
    CHECK(overlayFontPx(1.5) > overlayFontPx(1.0));
    CHECK(overlayHalconFont(1.0) == QStringLiteral("Microsoft YaHei UI-Normal-13"));   // 20261028 ZJH HALCON set_font：FONTNAME-STYLE-像素
    // 20261028 ZJH P3-z（设计 §6「两个引擎同粗同色」）：HALCON 叠加字的底框色与 GL 的底衬同一个来源——色与 alpha 拼成 '#rrggbbaa'
    const QColor colorBacking = overlayLabelBacking();   // 20261028 ZJH GL 引擎的底衬
    CHECK(colorBacking.rgb() == QColor(Qt::black).rgb());   // 20261028 ZJH 黑底
    CHECK(overlayHalconBoxColor() == (colorBacking.name() + QString::number(colorBacking.alpha(), 16).rightJustified(2, QLatin1Char('0'))).toLatin1());   // 20261028 ZJH 同色同 alpha
    CHECK(overlayHalconBoxColor() == QByteArrayLiteral("#000000e6"));   // 20261028 ZJH 此刻 90% 黑（设计写 78%，对比度用例拦着，见 overlayLabelBacking 的注释）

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

// 20260908 ZJH 用户实测（编辑器拖预览分割条）暴露：控件尺寸变了仍原样沿用旧可视矩形，HALCON set_part 不保宽高比，图被拉伸成椭圆。
// resizeRect：保住「每屏幕像素对应的图像像素数」（缩放级别）与矩形中心，按新控件宽高比重算矩形——既不拉伸也不偷偷跳回 fit
TEST_CASE("ViewGeometry: resizeRect 保缩放与中心、按新宽高比重算，不拉伸") {
    const ViewRect fit = fitRect(640, 480, 800, 400);   // 视图更扁：高顶满，列方向留白，scale = 480/400 = 1.2 图像像素/屏幕像素
    const double dScale = fit.width() / 800.0;
    CHECK(dScale == doctest::Approx(fit.height() / 400.0));   // 适配结果本身两向等比
    const ViewRect r = resizeRect(fit, 800, 400, 800, 800);   // 拉高一倍：宽不变、高翻倍
    CHECK(r.width() == doctest::Approx(fit.width()));
    CHECK(r.height() == doctest::Approx(fit.height() * 2.0));
    CHECK(r.width() / 800.0 == doctest::Approx(dScale));      // 缩放级别不变
    CHECK(r.height() / 800.0 == doctest::Approx(dScale));     // 两向仍等比 → 不拉伸
    CHECK((r.dRow1 + r.dRow2) / 2.0 == doctest::Approx((fit.dRow1 + fit.dRow2) / 2.0));   // 中心不动
    CHECK((r.dCol1 + r.dCol2) / 2.0 == doctest::Approx((fit.dCol1 + fit.dCol2) / 2.0));
    // 任意（缩放过的）矩形同样成立：变窄一半
    ViewRect z; z.dRow1 = 100; z.dCol1 = 200; z.dRow2 = 300; z.dCol2 = 600;   // 200 高 × 400 宽，对应 400×200 视图 → scale 1
    const ViewRect n = resizeRect(z, 400, 200, 200, 200);
    CHECK(n.width() == doctest::Approx(200));
    CHECK(n.height() == doctest::Approx(200));
    CHECK((n.dRow1 + n.dRow2) / 2.0 == doctest::Approx(200));
    CHECK((n.dCol1 + n.dCol2) / 2.0 == doctest::Approx(400));
    // 旧尺寸非法（首次 resize、oldSize 为 -1）：原样返回，交给调用方走 fit
    const ViewRect same = resizeRect(z, -1, -1, 200, 200);
    CHECK(same.dRow1 == z.dRow1); CHECK(same.dCol2 == z.dCol2);
}

// 20260930 ZJH 用户 09-30 实测：「一直运行图像会变小」——5472 宽的图从 608 px 缩到 304 px（= 1/9 档 → 1/18 档）。
// 根因在控件 resize：运行时顶栏提示忽长忽短，中央列宽度跟着来回变，每变窄一点倍率就掉一档、变宽又回不去（棘轮）。
// 这里按真实的三种缩放比把宽度来回拉 24 次（高不变），每一步都必须还在开头那一档上，视野中心也不许跑
TEST_CASE("视图几何 09-30: 窗口宽度来回变，缩放档位不许一档一档往下掉") {
    for (const double dDpr : {1.5, 1.0, 1.25}) {
        INFO("dpr = " << dDpr);
        const auto dev = [dDpr](int n) { return qRound(n * dDpr); };   // 物理像素，同 HalconView::deviceExtent
        const int nH = 495;    // 调机态中央上半图像区的逻辑高（用户截图量得）
        int nW = 1130;         // 起始逻辑宽
        // 起点与 HalconView::fitToWindow 一致：按逻辑尺寸适配，再按物理尺寸吸附到档位
        ViewRect part = snapRect(fitRect(5472, 3648, nW, nH), dev(nW), dev(nH));
        const ViewRect start = part;                                     // 起点：宽度回到 1130 时必须精确回到这里
        const double dZoom0 = zoomOf(part, dev(nW));                    // 开头那一档
        const double dCenterRow0 = (part.dRow1 + part.dRow2) / 2.0;     // 开头的视野中心
        const double dCenterCol0 = (part.dCol1 + part.dCol2) / 2.0;
        const int arrW[] = {1120, 1130, 1131, 1132, 1125, 1140, 1116, 1130};   // 变窄 / 变宽 / 奇偶交替都要有，最后回到 1130
        for (int nRound = 0; nRound < 3; ++nRound) {
            for (const int nNewW : arrW) {
                part = resizeSnapped(part, nW, nH, nNewW, nH, dDpr);
                nW = nNewW;
                INFO("round " << nRound << " width " << nW);
                REQUIRE(zoomOf(part, dev(nW)) == doctest::Approx(dZoom0));   // 每一步都还在原档位
                // 中心只允许差「视图正中取整」那一点：不超过一个屏幕像素（换成图像像素）再加一个图像像素的含端点口径差
                CHECK(std::abs((part.dRow1 + part.dRow2) / 2.0 - dCenterRow0) <= 1.0 / dZoom0 + 1.0);
                CHECK(std::abs((part.dCol1 + part.dCol2) / 2.0 - dCenterCol0) <= 1.0 / dZoom0 + 1.0);
            }
            // 每一轮都以 1130 收尾：矩形必须精确回到起点——误差不许在轮与轮之间累积
            CHECK(part.dCol1 == doctest::Approx(start.dCol1));
            CHECK(part.dCol2 == doctest::Approx(start.dCol2));
            CHECK(part.dRow1 == doctest::Approx(start.dRow1));
            CHECK(part.dRow2 == doctest::Approx(start.dRow2));
        }
    }
    // 旧尺寸非法（首次 resize 的 oldSize 为 -1）：不崩，按新尺寸给出一个有效矩形
    const ViewRect fit = snapRect(fitRect(640, 480, 800, 400), 800, 400);
    const ViewRect first = resizeSnapped(fit, -1, -1, 800, 400, 1.0);
    CHECK(first.width() > 0.0);
    CHECK(first.height() > 0.0);
}

// 20260914 ZJH M0-T5（叠加防护）：图元坐标里混进 NaN/Inf 时，两个视图都必须在画之前把它挡掉。
//
// 为什么值得单独设一道闸：算子把「量不出来」写成 NaN 是本项目既定约定（abi::CheckItem::dValue 的缺值就是
// NaN，CheckItemRows 里专门有一支处理它）。同一个拟合失败的算子顺手把 NaN 写进叠加坐标是完全够得着的事。
// 而 HalconView 那一侧的后果**不是「这个图元没画出来」**：DispCircle/DispPolygon 收到 NaN 会抛 HALCON 异常，
// 异常从 drawOverlays 一路抛到 redraw() 的 try 里，紧跟在后面的 FlushBuffer() 被整段跳过——屏幕就冻在
// **上一张好图**上。操作员盯着一张早已过期的画面以为还在实时刷新，比这一帧少画一个圆危险得多。
// 这条推演不是凭空编的：displayFrameFor（DisplayPack.cpp）末尾那段注释为同一个机理写过一模一样的分析（那次是未初始化的 HImage）。
// 另外 static_cast<Hlong>(NaN) 与 std::llround(NaN) 在 C++ 里都是未定义行为，Text 那一支直接踩这个。
TEST_CASE("overlayDrawable: 非有限坐标的图元一律不画，有限的照画不误") {
    auto pt = [](double dX, double dY) { return QPointF(dX, dY); };
    const double dNan = std::nan("");
    const double dInf = std::numeric_limits<double>::infinity();

    SUBCASE("Polyline / Rect：任何一个顶点不是有限数，整条就不画") {
        OverlayItem good;
        good.kind = OverlayKind::Polyline;
        good.pts = {pt(10, 20), pt(30, 40)};
        CHECK(overlayDrawable(good));

        OverlayItem bad = good;
        bad.pts[1].setY(dNan);            // 只坏了第二个点的行坐标
        CHECK_FALSE(overlayDrawable(bad));

        OverlayItem badInf = good;
        badInf.pts[0].setX(dInf);
        CHECK_FALSE(overlayDrawable(badInf));

        // Rect 走同一条判据（它也是拿 pts 当顶点画闭合多边形的）
        OverlayItem rect;
        rect.kind = OverlayKind::Rect;
        rect.pts = {pt(0, 0), pt(10, 0), pt(10, 10), pt(0, 10)};
        CHECK(overlayDrawable(rect));
        rect.pts[2].setX(-dInf);
        CHECK_FALSE(overlayDrawable(rect));
    }

    SUBCASE("Polyline / Rect：dRow/dCol/dRadius 是垃圾也不影响——它们根本不参与这两种图元") {
        // 20260914 ZJH 这一条守的是「别把闸门开得比需要的宽」。OverlayItem 是几种图元共用的一个大结构，
        // 未用到的字段留着默认值或残值很正常；若图省事一律「所有 double 字段都必须有限」，就会把画得出来的
        // 好图元一起挡掉——那是把一个显示缺陷换成另一个显示缺陷
        OverlayItem item;
        item.kind = OverlayKind::Polyline;
        item.pts = {pt(1, 2), pt(3, 4)};
        item.dRow = dNan; item.dCol = dNan; item.dRadius = dNan;
        CHECK(overlayDrawable(item));
    }

    SUBCASE("Circle：圆心与半径都要有限，半径还必须非负") {
        OverlayItem c;
        c.kind = OverlayKind::Circle;
        c.dRow = 100; c.dCol = 200; c.dRadius = 50;
        CHECK(overlayDrawable(c));

        OverlayItem c1 = c; c1.dRow = dNan;    CHECK_FALSE(overlayDrawable(c1));
        OverlayItem c2 = c; c2.dCol = dInf;    CHECK_FALSE(overlayDrawable(c2));
        OverlayItem c3 = c; c3.dRadius = dNan; CHECK_FALSE(overlayDrawable(c3));
        // 20260914 ZJH 负半径与 NaN 同源（拟合失败算出来的垃圾数），后果也同类：HALCON 的 DispCircle
        // 对它没有良定义。零半径保留——那是「一个点」，是有意义的退化圆，算子确实会画
        OverlayItem c4 = c; c4.dRadius = -1.0; CHECK_FALSE(overlayDrawable(c4));
        OverlayItem c5 = c; c5.dRadius = 0.0;  CHECK(overlayDrawable(c5));
    }

    SUBCASE("Text：锚点两种来源（pts[0] 或 dRow/dCol）各自检查自己那一份") {
        // 20260913 ZJH GlImageView 明文兼容两种写法：pts 非空取 pts[0]，pts 空则取 dRow/dCol。
        // 判据必须跟着分岔，否则「用 dRow/dCol 写锚点」的算子会因为 pts 为空而被误判
        OverlayItem tPts;
        tPts.kind = OverlayKind::Text;
        tPts.strText = QStringLiteral("直径 12.5");
        tPts.pts = {pt(10, 20)};
        tPts.dRow = dNan; tPts.dCol = dNan;        // 用不到的那一份是垃圾，不该影响判断
        CHECK(overlayDrawable(tPts));
        tPts.pts[0].setX(dNan);
        CHECK_FALSE(overlayDrawable(tPts));

        OverlayItem tField;
        tField.kind = OverlayKind::Text;
        tField.strText = QStringLiteral("直径 12.5");
        tField.dRow = 10; tField.dCol = 20;        // pts 为空，锚点走字段
        CHECK(overlayDrawable(tField));
        tField.dRow = dInf;
        CHECK_FALSE(overlayDrawable(tField));
    }

    SUBCASE("空点集不算「不可画」——那是另一条早退，由各视图自己按图元种类处理") {
        // 20260914 ZJH 本函数只回答「这些数能不能安全地交给绘图 API」，不回答「这个图元有没有意义」。
        // 点数够不够（折线要 2 个、矩形要 4 个）各视图早就各自判过了，重复判一遍只会让两处口径有机会分叉
        OverlayItem empty;
        empty.kind = OverlayKind::Polyline;
        CHECK(overlayDrawable(empty));
    }
}

// 20260914 ZJH M1-T6：ROI 形状表加 ellipse / annulus。键序必须与 HALCON 的 drawing object / GenEllipse 参数序
// 一致——这张表只靠**顺序**与 HalconView 那边的参数名 tuple 对应，错一位就是把长轴写进 phi
TEST_CASE("ViewGeometry: ellipse 与 annulus 的 ROI 键序与往返") {
    QVector<double> params;
    QString strErr;
    REQUIRE(roiToDrawingParams("ellipse", QVariantMap{{"row", 100.0}, {"col", 200.0}, {"phi", 0.3}, {"ra", 40.0}, {"rb", 20.0}}, &params, &strErr));
    REQUIRE(params.size() == 5);
    CHECK(params[2] == doctest::Approx(0.3));    // phi 在第 3 位
    CHECK(params[3] == doctest::Approx(40.0));   // ra 在第 4 位
    const QVariantMap backE = drawingParamsToRoi("ellipse", params);
    CHECK(backE.value("ra").toDouble() == doctest::Approx(40.0));
    CHECK(backE.value("rb").toDouble() == doctest::Approx(20.0));
    CHECK(backE.size() == 5);

    REQUIRE(roiToDrawingParams("annulus", QVariantMap{{"row", 50.0}, {"col", 60.0}, {"rIn", 10.0}, {"rOut", 30.0}}, &params, &strErr));
    REQUIRE(params.size() == 4);
    CHECK(params[2] == doctest::Approx(10.0));   // rIn 在前
    const QVariantMap backA = drawingParamsToRoi("annulus", params);
    CHECK(backA.value("rIn").toDouble() == doctest::Approx(10.0));
    CHECK(backA.value("rOut").toDouble() == doctest::Approx(30.0));
    // 缺键要点名
    CHECK_FALSE(roiToDrawingParams("annulus", QVariantMap{{"row", 50.0}}, &params, &strErr));
    CHECK(strErr.contains("rIn"));
}

TEST_CASE("ViewGeometry: 环的内径不小于外径时换算返回空表——按取消处理，不写进方案") {
    // 20260914 ZJH 两圆各自可拖，用户完全可能把内圆拖得比外圆还大。那不是一个环；HalconView 对空表的
    // 既定口径是"当取消处理，绝不把空表当成一次有效编辑发出去"，这里沿用同一条路
    CHECK(drawingParamsToRoi("annulus", QVector<double>{50.0, 60.0, 30.0, 10.0}).isEmpty());
    CHECK(drawingParamsToRoi("annulus", QVector<double>{50.0, 60.0, 30.0, 30.0}).isEmpty());
    CHECK_FALSE(drawingParamsToRoi("annulus", QVector<double>{50.0, 60.0, 10.0, 30.0}).isEmpty());
}

// 20260914 ZJH M1-T6：ROI 摘要文案的唯一出处搬到 ViewGeometry 后，设定页与「区域」页共用；新形状要有字
TEST_CASE("ViewGeometry: roiSummaryText 五种形状各有一行字，多边形只报顶点数，未知形状空串") {
    CHECK(roiSummaryText("rect1", QVariantMap{{"r1", 1.0}, {"c1", 2.0}, {"r2", 3.0}, {"c2", 4.0}}) == QStringLiteral("r1,c1,r2,c2 = 1,2,3,4"));
    CHECK(roiSummaryText("circle", QVariantMap{{"row", 10.0}, {"col", 20.0}, {"radius", 5.0}}) == QStringLiteral("row,col,radius = 10,20,5"));
    CHECK(roiSummaryText("ellipse", QVariantMap{{"row", 1.0}, {"col", 2.0}, {"phi", 0.5}, {"ra", 40.0}, {"rb", 20.0}}).contains("ra,rb"));
    CHECK(roiSummaryText("annulus", QVariantMap{{"row", 1.0}, {"col", 2.0}, {"rIn", 10.0}, {"rOut", 30.0}}).endsWith("= 1,2,10,30"));
    CHECK(roiSummaryText("polygon", regularPolygonRoi(5, 50.0, 50.0, 10.0)) == QStringLiteral("5 个顶点"));
    CHECK(roiSummaryText("nope", QVariantMap{}).isEmpty());
    // 缺键不崩，只是那一位空着
    CHECK(roiSummaryText("circle", QVariantMap{{"row", 10.0}}) == QStringLiteral("row,col,radius = 10,,"));
}

// ===========================================================================
// 20260921 ZJH 整数倍缩放吸附（用户 09-21「要安排上」；想法来自 claude/zen-kowalevski-feae77，
// 那条分支是 09-07 的 ViewGeometry 整体重设计、删掉了 main 后来新增的 imageToWidget，无法直接合并，
// 故按当前 ViewRect 模型重写并在此重新钉住行为）。
//
// 要解决的观感问题：最近邻显示下连续倍率让像素块宽窄不匀。640 宽的图进 1584 宽的窗口是 2.414 倍，
// 于是有的图像像素占 2 个屏幕像素、有的占 3 个，排成条纹。
// ===========================================================================
TEST_CASE("视图几何 09-21: snapZoom 把连续倍率吸到 …1/n, 1, n… 档位上") {
    // ≥1 向下取整
    CHECK(snapZoom(2.414) == doctest::Approx(2.0));
    CHECK(snapZoom(1.0) == doctest::Approx(1.0));
    CHECK(snapZoom(2.999999999) == doctest::Approx(3.0));   // 容差：浮点误差不该被 floor 砍掉一档
    CHECK(snapZoom(31.7) == doctest::Approx(31.0));
    // <1 取 1/n，n = ceil(1/z)：**向更小的档走**，保证原本放得下的仍然放得下
    CHECK(snapZoom(0.5) == doctest::Approx(0.5));
    CHECK(snapZoom(0.603) == doctest::Approx(1.0 / 2.0));
    CHECK(snapZoom(0.108) == doctest::Approx(1.0 / 10.0));   // 20 MP 图进 592 px 预览窗的真实场景
    // 夹持
    CHECK(snapZoom(1000.0) == doctest::Approx(32.0));
    CHECK(snapZoom(1.0 / 500.0) == doctest::Approx(1.0 / 64.0));
    // 坏输入一律回 1:1（!(x>0) 的写法要连 NaN 一起拦住）
    CHECK(snapZoom(0.0) == doctest::Approx(1.0));
    CHECK(snapZoom(-3.0) == doctest::Approx(1.0));
    CHECK(snapZoom(std::numeric_limits<double>::quiet_NaN()) == doctest::Approx(1.0));
}

TEST_CASE("视图几何 09-21: 缩小封底必须放得下本项目的大图") {
    // 20260921 ZJH 这条是**移植时改掉原分支一个常量的凭据**：原分支封底 1/8。
    // 本项目的 20 MP 图（5472×3648）进节点设置窗 592 px 宽的预览，需要 1/10；
    // 按 1/8 封底算出来的视野只有 4736 px 宽，图根本放不下。封底放宽到 1/64 之后才够用。
    const double dNeed = 592.0 / 5472.0;                 // ≈ 0.108
    const double dSnapped = snapZoom(dNeed);
    INFO("需要 " << dNeed << "，吸附到 " << dSnapped);
    CHECK(dSnapped <= dNeed);                            // 吸附只能往小走，不能反而放不下
    CHECK(5472.0 * dSnapped <= 592.0);                   // 吸附后整幅图仍落在视图宽度内
}

TEST_CASE("视图几何 09-21: stepZoom 滚轮一格走一档，到顶到底原地不动") {
    CHECK(stepZoom(2.0, true) == doctest::Approx(3.0));
    CHECK(stepZoom(2.0, false) == doctest::Approx(1.0));
    CHECK(stepZoom(1.0, false) == doctest::Approx(0.5));   // 1 再缩就是 1/2
    CHECK(stepZoom(0.5, true) == doctest::Approx(1.0));    // 1/2 放大回 1
    CHECK(stepZoom(1.0 / 3.0, true) == doctest::Approx(1.0 / 2.0));
    CHECK(stepZoom(1.0 / 3.0, false) == doctest::Approx(1.0 / 4.0));
    // 非档位输入也要走对（先吸附再走档）
    CHECK(stepZoom(2.414, true) == doctest::Approx(3.0));
    // 到顶到底
    CHECK(stepZoom(32.0, true) == doctest::Approx(32.0));
    CHECK(stepZoom(1.0 / 64.0, false) == doctest::Approx(1.0 / 64.0));
}

TEST_CASE("视图几何 09-21: zoomOf 按含端点口径算像素数（width() + 1）") {
    // 20260921 ZJH 这条钉的是移植时最容易写错的一处：set_part 的四个数是**含端点**的像素坐标，
    // col1=0、col2=639 覆盖的是 640 个像素而不是 639 个。ViewRect::width() 返回的是跨度，
    // 直接拿它当像素数，倍率会永远差一点点（640/639 = 1.0016），吸附就再也对不准。
    ViewRect part;
    part.dCol1 = 0.0; part.dCol2 = 639.0;
    part.dRow1 = 0.0; part.dRow2 = 479.0;
    CHECK(zoomOf(part, 640) == doctest::Approx(1.0));    // 640 个像素铺进 640 px 宽 = 正好 1:1
    CHECK(zoomOf(part, 1280) == doctest::Approx(2.0));
    CHECK(zoomOf(part, 320) == doctest::Approx(0.5));
}

TEST_CASE("视图几何 09-21: 吸附后每个图像像素占的屏幕像素块宽度完全一致（本特性的要害）") {
    // 20260921 ZJH **这条是整个特性的判据**，也是它的回归闸。
    //
    // 第一版我写错了量法：去量"相邻像素中心在屏幕上的连续间距"。那个量在任何线性映射下都恒定，
    // 恒等式当判据，测不出东西。真正的不匀发生在**取整到屏幕像素**那一刻：
    // 倍率 2.414 时，像素边界落在 0, 2.414, 4.83, 7.24 … 取整成 0, 2, 5, 7 → 块宽 2,3,2,3 交替，
    // 屏幕上就是条纹。吸附 + 边界对齐之后，边界必须**落在整数屏幕像素上**，块宽才处处相等。
    //
    // 口径按 HALCON 的 set_part：四个数是含端点的像素坐标，视野像素数 = width() + 1，
    // 倍率 = 视图宽 / 视野像素数；像素 k 的左边界在屏幕上位于 (k - dCol1) * 倍率。
    const int nViewW = 1584, nViewH = 1236;
    const int nImgW = 640, nImgH = 512;

    const ViewRect raw = fitRect(nImgW, nImgH, nViewW, nViewH);
    const double dZoomRaw = zoomOf(raw, nViewW);
    const ViewRect snapped = snapRect(raw, nViewW, nViewH);
    const double dZoom = zoomOf(snapped, nViewW);
    INFO("连续倍率 = " << dZoomRaw << "，吸附后 = " << dZoom);
    CHECK(dZoomRaw != doctest::Approx(std::floor(dZoomRaw)));   // 前提：老路确实给了个非整数倍
    CHECK(dZoom == doctest::Approx(2.0));

    const auto blockWidths = [](const ViewRect& p, int nW, int nCount) {
        const double dZ = zoomOf(p, nW);
        QVector<long long> vec;
        for (int k = 0; k < nCount; ++k) {
            const long long nL = llround((k     - p.dCol1) * dZ);
            const long long nR = llround((k + 1 - p.dCol1) * dZ);
            vec.push_back(nR - nL);
        }
        return vec;
    };

    // ① 吸附后：块宽处处相等，且正好等于倍率
    const QVector<long long> vecSnap = blockWidths(snapped, nViewW, 60);
    for (int k = 1; k < vecSnap.size(); ++k) {
        INFO("吸附后第 " << k << " 块宽 = " << vecSnap[k] << "，首块 = " << vecSnap[0]);
        CHECK(vecSnap[k] == vecSnap[0]);
    }
    CHECK(vecSnap[0] == static_cast<long long>(dZoom));

    // ② 对照：不吸附（连续倍率 2.415）时块宽必然摇摆——这条证明上面那个判据**测得出东西**，
    // 不是个恒真式。少了它，哪天有人把吸附整个去掉，① 仍可能因为巧合而通过
    const QVector<long long> vecRaw = blockWidths(raw, nViewW, 60);
    bool bRawVaries = false;
    for (int k = 1; k < vecRaw.size(); ++k) if (vecRaw[k] != vecRaw[0]) { bRawVaries = true; break; }
    INFO("未吸附时首块宽 = " << vecRaw[0] << "，是否出现过不同宽度 = " << bRawVaries);
    CHECK(bRawVaries);

    // ③ 奇数档也要成立（第一版对齐的是范围起点而不是像素边界，倍率 3 时边界落在半个屏幕像素上，
    //    取整摇摆、块又不匀。这一条专门钉那个坑）
    for (double dZ : {1.0, 2.0, 3.0, 5.0, 7.0}) {
        const ViewRect p = rectAtZoom(dZ, 255.5, 319.5, nViewW, nViewH);
        const QVector<long long> vec = blockWidths(p, nViewW, 40);
        for (int k = 1; k < vec.size(); ++k) {
            INFO("倍率 " << dZ << " 第 " << k << " 块宽 = " << vec[k] << "，首块 = " << vec[0]);
            CHECK(vec[k] == vec[0]);
        }
        CHECK(vec[0] == static_cast<long long>(dZ));
    }
}

TEST_CASE("视图几何 09-21: 记一笔——imageToWidget 与 set_part 的口径差一个像素") {
    // 20260921 ZJH 这条**不是在断言谁对**，是把一个查出来的既有不一致钉在案上，免得它悄悄变。
    //
    // imageToWidget 按**跨度**做线性映射（dCol1 → x=0、dCol2 → x=视图宽），每像素步长 = 视图宽 / width()；
    // 而 HALCON 的 set_part 是**含端点**的，视野像素数 = width() + 1，每像素 = 视图宽 / (width()+1)。
    // 两者差一个像素：640 px 宽的图在 1280 px 窗口里，前者算出 2.0031 后者算出 2.0000。
    // 后果是叠加图元相对底图会**渐进偏移**（640 个像素累计约 1.6 个屏幕像素），高倍率下看得出来。
    //
    // 没有当场改，因为改哪一边取决于 HALCON set_part 的实际渲染口径（要实机验），
    // 而且 imageToWidget / widgetToImage 是 GlImageView 与 TestTileGrid 的往返用例钉着的，
    // 动它要连那一批一起重验——属于另一件事。
    ViewRect p;
    p.dCol1 = 0.0; p.dCol2 = 639.0; p.dRow1 = 0.0; p.dRow2 = 479.0;
    double dX0 = 0.0, dX1 = 0.0, dY = 0.0;
    imageToWidget(p, 1280, 960, 0.0, 0.0, &dX0, &dY);
    imageToWidget(p, 1280, 960, 0.0, 1.0, &dX1, &dY);
    const double dStepWidget = dX1 - dX0;
    const double dStepPart = zoomOf(p, 1280);
    INFO("imageToWidget 步长 = " << dStepWidget << "，set_part 口径 = " << dStepPart);
    CHECK(dStepPart == doctest::Approx(2.0));                    // 含端点：1280 / 640
    CHECK(dStepWidget == doctest::Approx(1280.0 / 639.0));       // 跨度：1280 / 639
    CHECK(dStepWidget != doctest::Approx(dStepPart));            // 两者确实不同——这就是要记的那一笔
}

TEST_CASE("视图几何 09-21: rectAtZoom 给出的矩形交给 set_part 后倍率是精确整数倍") {
    // 20260921 ZJH HALCON 按 (col2-col1+1) 算视野像素数，所以必须 (width()+1) * zoom == 视图宽，
    // 差半个像素都会让块边界落在半个屏幕像素上、取整后又不匀了
    for (double dZoom : {1.0, 2.0, 3.0, 8.0, 0.5, 1.0 / 3.0, 1.0 / 10.0}) {
        const ViewRect p = rectAtZoom(dZoom, 255.5, 319.5, 1584, 1236);
        INFO("倍率 " << dZoom << " → 宽 " << (p.width() + 1.0));
        CHECK((p.width() + 1.0) * dZoom == doctest::Approx(1584.0).epsilon(1e-9));
        CHECK((p.height() + 1.0) * dZoom == doctest::Approx(1236.0).epsilon(1e-9));
        CHECK(zoomOf(p, 1584) == doctest::Approx(dZoom).epsilon(1e-9));
    }
}

TEST_CASE("视图几何 09-21: 吸附保住视野中心，偏移不超过一个屏幕像素") {
    // 20260921 ZJH 起点要对齐到格子，所以中心会被挪一点点——但**只能挪不到一格**，
    // 一格 = 1/倍率 个图像像素 = 恰好一个屏幕像素。挪多了用户会看见画面跳
    const int nViewW = 1584, nViewH = 1236;
    const ViewRect raw = fitRect(640, 512, nViewW, nViewH);
    const ViewRect snapped = snapRect(raw, nViewW, nViewH);
    const double dZoom = zoomOf(snapped, nViewW);
    const double dCenColRaw = (raw.dCol1 + raw.dCol2) / 2.0;
    const double dCenColNew = (snapped.dCol1 + snapped.dCol2) / 2.0;
    INFO("中心列 " << dCenColRaw << " → " << dCenColNew << "，一格 = " << (1.0 / dZoom));
    CHECK(std::abs(dCenColNew - dCenColRaw) <= 1.0 / dZoom + 1e-9);
}

TEST_CASE("视图几何 09-21: 坏输入不崩、原样返回") {
    ViewRect p;
    p.dCol1 = 0.0; p.dCol2 = 639.0; p.dRow1 = 0.0; p.dRow2 = 479.0;
    // 视图尺寸非法：原样返回，交给调用方走 fitToWindow（与 resizeRect 的既有约定一致）
    const ViewRect q = snapRect(p, 0, 0);
    CHECK(q.dCol1 == doctest::Approx(p.dCol1));
    CHECK(q.dCol2 == doctest::Approx(p.dCol2));
    // rectAtZoom 的倍率非法：返回全零矩形，不产生 inf/NaN 往下游传
    const ViewRect r = rectAtZoom(0.0, 100.0, 100.0, 1584, 1236);
    CHECK(std::isfinite(r.dCol1));
    CHECK(std::isfinite(r.dCol2));
    CHECK(zoomOf(p, -5) == doctest::Approx(1.0));
}

// 20260930 ZJH 方案 G（像猫头鹰那样框选）：按下 ROI 按钮后直接在图上拖出新框。拖的方向随意（从右下往左上拖也得是同一个框），
// 手滑点一下（拖不出 2 像素）不算画成
// 20261104 ZJH P5-6 评审 6：拖椭圆——ra 是长半轴（HALCON Radius1 约定）；竖着拖得长的长轴转到竖直（φ = π/2），横着的照旧 φ = 0
TEST_CASE("P5-6 ViewGeometry: a tall ellipse drag keeps the long half axis first and turns it upright; a wide one stays at phi 0") {
    const QVariantMap eTall = roiFromDrag(QStringLiteral("ellipse"), 100.0, 100.0, 160.0, 130.0);
    CHECK(eTall.value(QStringLiteral("ra")).toDouble() == doctest::Approx(60.0));
    CHECK(eTall.value(QStringLiteral("rb")).toDouble() == doctest::Approx(30.0));
    CHECK(eTall.value(QStringLiteral("phi")).toDouble() == doctest::Approx(1.5707963267948966));
    const QVariantMap eWide = roiFromDrag(QStringLiteral("ellipse"), 100.0, 100.0, 130.0, 160.0);
    CHECK(eWide.value(QStringLiteral("ra")).toDouble() == doctest::Approx(60.0));
    CHECK(eWide.value(QStringLiteral("rb")).toDouble() == doctest::Approx(30.0));
    CHECK(eWide.value(QStringLiteral("phi")).toDouble() == doctest::Approx(0.0));
}

TEST_CASE("视图几何 09-30: 拖拽画框——两点换成各形状的 ROI，方向随意，太小算没画成") {
    // 矩形：两点围成的轴向矩形，反着拖结果一样
    const QVariantMap r1 = roiFromDrag(QStringLiteral("rect1"), 50.0, 40.0, 150.0, 240.0);
    REQUIRE_FALSE(r1.isEmpty());
    CHECK(r1.value(QStringLiteral("r1")).toDouble() == doctest::Approx(50.0));
    CHECK(r1.value(QStringLiteral("c1")).toDouble() == doctest::Approx(40.0));
    CHECK(r1.value(QStringLiteral("r2")).toDouble() == doctest::Approx(150.0));
    CHECK(r1.value(QStringLiteral("c2")).toDouble() == doctest::Approx(240.0));
    CHECK(roiFromDrag(QStringLiteral("rect1"), 150.0, 240.0, 50.0, 40.0) == r1);
    // 旋转矩形：同一个框、角度 0，半长是两边的一半（len1 沿列、len2 沿行）
    const QVariantMap r2 = roiFromDrag(QStringLiteral("rect2"), 50.0, 40.0, 150.0, 240.0);
    REQUIRE_FALSE(r2.isEmpty());
    CHECK(r2.value(QStringLiteral("row")).toDouble() == doctest::Approx(100.0));
    CHECK(r2.value(QStringLiteral("col")).toDouble() == doctest::Approx(140.0));
    CHECK(r2.value(QStringLiteral("phi")).toDouble() == doctest::Approx(0.0));
    CHECK(r2.value(QStringLiteral("len1")).toDouble() == doctest::Approx(100.0));
    CHECK(r2.value(QStringLiteral("len2")).toDouble() == doctest::Approx(50.0));
    // 圆：按下点是圆心，距离是半径（3-4-5）
    const QVariantMap c = roiFromDrag(QStringLiteral("circle"), 100.0, 100.0, 130.0, 140.0);
    REQUIRE_FALSE(c.isEmpty());
    CHECK(c.value(QStringLiteral("row")).toDouble() == doctest::Approx(100.0));
    CHECK(c.value(QStringLiteral("col")).toDouble() == doctest::Approx(100.0));
    CHECK(c.value(QStringLiteral("radius")).toDouble() == doctest::Approx(50.0));
    // 椭圆：两向偏移是两个半轴；圆环：外径同圆、内径一半——两者都得能被既有的 drawing object 换算吃下
    QVector<double> vecParams;
    CHECK(roiToDrawingParams(QStringLiteral("ellipse"), roiFromDrag(QStringLiteral("ellipse"), 100.0, 100.0, 130.0, 160.0), &vecParams, nullptr));
    const QVariantMap a = roiFromDrag(QStringLiteral("annulus"), 100.0, 100.0, 130.0, 140.0);
    CHECK(a.value(QStringLiteral("rOut")).toDouble() == doctest::Approx(50.0));
    CHECK(a.value(QStringLiteral("rIn")).toDouble() == doctest::Approx(25.0));
    // 太小 / 不支持拖画：空表
    CHECK(roiFromDrag(QStringLiteral("rect1"), 50.0, 40.0, 51.0, 240.0).isEmpty());   // 高不足 2 像素
    CHECK(roiFromDrag(QStringLiteral("circle"), 100.0, 100.0, 100.5, 101.0).isEmpty());
    CHECK(roiFromDrag(QStringLiteral("polygon"), 0.0, 0.0, 100.0, 100.0).isEmpty());
}

// 20260930 ZJH 方案 G：数值框（猫头鹰右下角「Rectangle（矩形） X Y W H」那块）。给人看的数与 ROI 之间来回换，换回来必须一模一样
TEST_CASE("视图几何 09-30: 数值框——各形状的 X/Y/宽/高… 与 ROI 往返不走样，坏值不写") {
    // 矩形：X=列、Y=行、宽、高
    QVariantMap r1{{QStringLiteral("r1"), 50.0}, {QStringLiteral("c1"), 40.0}, {QStringLiteral("r2"), 150.0}, {QStringLiteral("c2"), 240.0}};
    const QVector<RoiField> f1 = roiFields(QStringLiteral("rect1"), r1);
    REQUIRE(f1.size() == 4);
    CHECK(f1[0].dValue == doctest::Approx(40.0));    // X
    CHECK(f1[1].dValue == doctest::Approx(50.0));    // Y
    CHECK(f1[2].dValue == doctest::Approx(200.0));   // 宽
    CHECK(f1[3].dValue == doctest::Approx(100.0));   // 高
    CHECK(roiFromFields(QStringLiteral("rect1"), {40.0, 50.0, 200.0, 100.0}) == r1);
    // 旋转矩形：角度按度显示，长 / 宽是两倍半长
    QVariantMap r2{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 140.0}, {QStringLiteral("phi"), 0.5},
                   {QStringLiteral("len1"), 100.0}, {QStringLiteral("len2"), 50.0}};
    const QVector<RoiField> f2 = roiFields(QStringLiteral("rect2"), r2);
    REQUIRE(f2.size() == 5);
    CHECK(f2[2].dValue == doctest::Approx(0.5 * 180.0 / 3.14159265358979323846));
    CHECK(f2[3].dValue == doctest::Approx(200.0));
    CHECK(f2[4].dValue == doctest::Approx(100.0));
    QVector<double> vec2;
    for (const RoiField& f : f2) vec2.push_back(f.dValue);
    const QVariantMap back2 = roiFromFields(QStringLiteral("rect2"), vec2);
    for (const QString& strKey : r2.keys()) {
        INFO("rect2 key " << strKey.toStdString());
        CHECK(back2.value(strKey).toDouble() == doctest::Approx(r2.value(strKey).toDouble()));
    }
    // 圆 / 椭圆 / 圆环：各自往返
    const QVariantMap cir{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 120.0}, {QStringLiteral("radius"), 40.0}};
    REQUIRE(roiFields(QStringLiteral("circle"), cir).size() == 3);
    CHECK(roiFromFields(QStringLiteral("circle"), {120.0, 100.0, 40.0}) == cir);
    const QVariantMap ann{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 120.0}, {QStringLiteral("rIn"), 20.0}, {QStringLiteral("rOut"), 40.0}};
    REQUIRE(roiFields(QStringLiteral("annulus"), ann).size() == 4);
    CHECK(roiFromFields(QStringLiteral("annulus"), {120.0, 100.0, 20.0, 40.0}) == ann);
    REQUIRE(roiFields(QStringLiteral("ellipse"), {{QStringLiteral("row"), 1.0}, {QStringLiteral("col"), 2.0}, {QStringLiteral("phi"), 0.0},
                                                  {QStringLiteral("ra"), 30.0}, {QStringLiteral("rb"), 10.0}}).size() == 5);
    // 坏值：宽高 / 半径不为正、内径不小于外径、个数不对、不支持的形状——一律空表（调用方不写进参数）
    CHECK(roiFromFields(QStringLiteral("rect1"), {40.0, 50.0, 0.0, 100.0}).isEmpty());
    CHECK(roiFromFields(QStringLiteral("circle"), {120.0, 100.0, -1.0}).isEmpty());
    CHECK(roiFromFields(QStringLiteral("annulus"), {120.0, 100.0, 40.0, 40.0}).isEmpty());
    CHECK(roiFromFields(QStringLiteral("rect1"), {40.0, 50.0, 200.0}).isEmpty());
    CHECK(roiFields(QStringLiteral("polygon"), {}).isEmpty());
}

// 20261111 ZJH 用户 11-11「模板页图放大后不能拖动图像」：手柄挂着时按下点相对图形的三态（外接框外扩余量之内 = 里面）。
// 各形状在边界内外各取点；缺键 / 坏值 / 不认识的形状 / 余量非法 = 说不清
TEST_CASE("RoiHitAtShapes: inside, outside and unknown around each ROI shape's bounding box plus the handle margin") {
    const double dM = 5.0;   // 20261111 ZJH 余量 5 个图像像素
    // 20261111 ZJH rect1：两角 (100,100)-(300,400)；两角写反也一样
    const QVariantMap r1{{QStringLiteral("r1"), 100.0}, {QStringLiteral("c1"), 100.0}, {QStringLiteral("r2"), 300.0}, {QStringLiteral("c2"), 400.0}};
    CHECK(roiHitAt(QStringLiteral("rect1"), r1, 200.0, 250.0, dM) == RoiHit::Inside);    // 20261111 ZJH 框里
    CHECK(roiHitAt(QStringLiteral("rect1"), r1, 304.0, 404.0, dM) == RoiHit::Inside);    // 20261111 ZJH 右下角外 4（余量里：手柄）
    CHECK(roiHitAt(QStringLiteral("rect1"), r1, 305.0, 405.0, dM) == RoiHit::Inside);    // 20261111 ZJH 正好在余量边上：算里面
    CHECK(roiHitAt(QStringLiteral("rect1"), r1, 306.0, 200.0, dM) == RoiHit::Outside);   // 20261111 ZJH 下边外 6
    CHECK(roiHitAt(QStringLiteral("rect1"), r1, 200.0, 94.0, dM) == RoiHit::Outside);    // 20261111 ZJH 左边外 6
    const QVariantMap r1Swap{{QStringLiteral("r1"), 300.0}, {QStringLiteral("c1"), 400.0}, {QStringLiteral("r2"), 100.0}, {QStringLiteral("c2"), 100.0}};
    CHECK(roiHitAt(QStringLiteral("rect1"), r1Swap, 200.0, 250.0, dM) == RoiHit::Inside);   // 20261111 ZJH 两角写反
    CHECK(roiHitAt(QStringLiteral("rect1"), r1Swap, 200.0, 410.0, dM) == RoiHit::Outside);
    // 20261111 ZJH rect2：中心 (200,200)、半长 30 / 40、转角 0.7（20261111 ZJH 评审 M1：改按框自己的方向上的半长判，不再用半对角线外接圆）
    const QVariantMap r2{{QStringLiteral("row"), 200.0}, {QStringLiteral("col"), 200.0}, {QStringLiteral("phi"), 0.7}, {QStringLiteral("len1"), 30.0}, {QStringLiteral("len2"), 40.0}};
    CHECK(roiHitAt(QStringLiteral("rect2"), r2, 254.0, 200.0, dM) == RoiHit::Inside);    // 20261111 ZJH 沿 len1 方向 34.8（≤ 30 + 5）、沿 len2 方向 41.3（≤ 40 + 5）
    CHECK(roiHitAt(QStringLiteral("rect2"), r2, 256.0, 200.0, dM) == RoiHit::Outside);   // 20261111 ZJH 沿 len1 方向 36.1（> 35）
    // 20261111 ZJH 评审 M1：rect2 按框自己的方向判（模型框就是 rect2，框 300×200 时上下的空白不能算「里面」）。
    // 约定同 HALCON gen_rectangle2：phi 是 len1 相对水平轴逆时针的弧度，图像行向下 → len1 方向 (行, 列) = (−sinφ, cosφ)，len2 方向 = (−cosφ, −sinφ)
    const auto fnRect2 = [](double dPhi, double dLen1, double dLen2) {   // 20261111 ZJH 中心 (200,300) 的 rect2 表
        return QVariantMap{{QStringLiteral("row"), 200.0}, {QStringLiteral("col"), 300.0}, {QStringLiteral("phi"), dPhi}, {QStringLiteral("len1"), dLen1}, {QStringLiteral("len2"), dLen2}};
    };
    const auto fnLocal = [](double dPhi, double dD1, double dD2) {   // 20261111 ZJH 框局部坐标 (沿 len1, 沿 len2) → 图像点 (行, 列)，中心 (200,300)
        return QPointF(200.0 - dD1 * std::sin(dPhi) - dD2 * std::cos(dPhi), 300.0 + dD1 * std::cos(dPhi) - dD2 * std::sin(dPhi));
    };
    const double dPi = 3.14159265358979323846;   // 20261111 ZJH 圆周率
    {
        const QVariantMap b0 = fnRect2(0.0, 150.0, 100.0);   // 20261111 ZJH 转角 0：len1 沿列（宽 300）、len2 沿行（高 200）——模型框的样子
        CHECK(roiHitAt(QStringLiteral("rect2"), b0, 200.0, 300.0, dM) == RoiHit::Inside);        // 20261111 ZJH 中心
        CHECK(roiHitAt(QStringLiteral("rect2"), b0, 80.0, 300.0, dM) == RoiHit::Outside);        // 20261111 ZJH 正上方 len2 + 20（老口径半对角线 180 会判里面：这就是死区）
        CHECK(roiHitAt(QStringLiteral("rect2"), b0, 320.0, 300.0, dM) == RoiHit::Outside);       // 20261111 ZJH 正下方 len2 + 20
        CHECK(roiHitAt(QStringLiteral("rect2"), b0, 97.0, 300.0, dM) == RoiHit::Inside);         // 20261111 ZJH 正上方 len2 + 3（余量里：手柄）
        CHECK(roiHitAt(QStringLiteral("rect2"), b0, 200.0, 453.0, dM) == RoiHit::Inside);        // 20261111 ZJH 右边 len1 + 3（余量里）
        CHECK(roiHitAt(QStringLiteral("rect2"), b0, 200.0, 470.0, dM) == RoiHit::Outside);       // 20261111 ZJH 右边 len1 + 20（老口径方形 180 会判里面）
        CHECK(roiHitAt(QStringLiteral("rect2"), b0, 80.0, 300.0 + 150.0, dM) == RoiHit::Outside);   // 20261111 ZJH 右上角的正上方 20：外
        CHECK(roiHitAt(QStringLiteral("rect2"), fnRect2(0.0, -150.0, -100.0), 80.0, 300.0, dM) == RoiHit::Outside);   // 20261111 ZJH 半长为负：按绝对值，同正的
        CHECK(roiHitAt(QStringLiteral("rect2"), fnRect2(0.0, -150.0, -100.0), 97.0, 300.0, dM) == RoiHit::Inside);
        const QVariantMap b90 = fnRect2(dPi / 2.0, 150.0, 100.0);   // 20261111 ZJH 转角 π/2：len1 沿行（高 300）、len2 沿列（宽 200）——长短轴互换
        CHECK(roiHitAt(QStringLiteral("rect2"), b90, 200.0 + 153.0, 300.0, dM) == RoiHit::Inside);    // 20261111 ZJH 正下方 len1 + 3
        CHECK(roiHitAt(QStringLiteral("rect2"), b90, 200.0 + 170.0, 300.0, dM) == RoiHit::Outside);   // 20261111 ZJH 正下方 len1 + 20
        CHECK(roiHitAt(QStringLiteral("rect2"), b90, 200.0, 300.0 + 103.0, dM) == RoiHit::Inside);    // 20261111 ZJH 右边 len2 + 3
        CHECK(roiHitAt(QStringLiteral("rect2"), b90, 200.0, 300.0 + 120.0, dM) == RoiHit::Outside);   // 20261111 ZJH 右边 len2 + 20
        const QVariantMap b45 = fnRect2(dPi / 4.0, 150.0, 100.0);   // 20261111 ZJH 转角 π/4：框斜着
        const QPointF ptEnd1 = fnLocal(dPi / 4.0, 145.0, 0.0);      // 20261111 ZJH 沿长轴、端点内侧 5
        CHECK(roiHitAt(QStringLiteral("rect2"), b45, ptEnd1.x(), ptEnd1.y(), dM) == RoiHit::Inside);
        const QPointF ptEnd2 = fnLocal(dPi / 4.0, 170.0, 0.0);      // 20261111 ZJH 沿长轴、端点外 20
        CHECK(roiHitAt(QStringLiteral("rect2"), b45, ptEnd2.x(), ptEnd2.y(), dM) == RoiHit::Outside);
        const QPointF ptCorner = fnLocal(dPi / 4.0, 170.0, 120.0);  // 20261111 ZJH 角外 (20, 20)
        CHECK(roiHitAt(QStringLiteral("rect2"), b45, ptCorner.x(), ptCorner.y(), dM) == RoiHit::Outside);
        const QPointF ptSide = fnLocal(dPi / 4.0, 0.0, 125.0);      // 20261111 ZJH 沿短轴、边外 25（老口径的方形外接框里）
        CHECK(roiHitAt(QStringLiteral("rect2"), b45, ptSide.x(), ptSide.y(), dM) == RoiHit::Outside);
        const QPointF ptSideIn = fnLocal(dPi / 4.0, 0.0, 103.0);    // 20261111 ZJH 沿短轴、边外 3（余量里）
        CHECK(roiHitAt(QStringLiteral("rect2"), b45, ptSideIn.x(), ptSideIn.y(), dM) == RoiHit::Inside);
        const QVariantMap bNeg = fnRect2(-dPi / 6.0, 150.0, 100.0);   // 20261111 ZJH 转角 −π/6（顺时针 30°）
        const QPointF ptN1 = fnLocal(-dPi / 6.0, 153.0, 0.0);         // 20261111 ZJH 沿长轴端点外 3
        CHECK(roiHitAt(QStringLiteral("rect2"), bNeg, ptN1.x(), ptN1.y(), dM) == RoiHit::Inside);
        const QPointF ptN2 = fnLocal(-dPi / 6.0, 170.0, 0.0);         // 20261111 ZJH 沿长轴端点外 20
        CHECK(roiHitAt(QStringLiteral("rect2"), bNeg, ptN2.x(), ptN2.y(), dM) == RoiHit::Outside);
        const QPointF ptN3 = fnLocal(-dPi / 6.0, 0.0, 120.0);         // 20261111 ZJH 沿短轴边外 20
        CHECK(roiHitAt(QStringLiteral("rect2"), bNeg, ptN3.x(), ptN3.y(), dM) == RoiHit::Outside);
        const QPointF ptN4 = fnLocal(-dPi / 6.0, 100.0, 90.0);        // 20261111 ZJH 框里偏角的一点
        CHECK(roiHitAt(QStringLiteral("rect2"), bNeg, ptN4.x(), ptN4.y(), dM) == RoiHit::Inside);
        // 20261111 ZJH 绝对点钉死转角约定（不经 fnLocal）：phi = π/2 时 len1 沿「行」；phi = 0 时 len1 沿「列」。转角 30°（逆时针）：len1 方向 = (−0.5, 0.866)，
        // 所以沿 len1 走 150 到 (200 − 75, 300 + 129.9)；再沿同方向走 20 = (−10, +17.3) 外面
        CHECK(roiHitAt(QStringLiteral("rect2"), fnRect2(dPi / 6.0, 150.0, 100.0), 125.0, 429.9, dM) == RoiHit::Inside);
        CHECK(roiHitAt(QStringLiteral("rect2"), fnRect2(dPi / 6.0, 150.0, 100.0), 115.0, 447.2, dM) == RoiHit::Outside);
        CHECK(roiHitAt(QStringLiteral("rect2"), fnRect2(dPi / 6.0, 150.0, 100.0), 330.0, 300.0, dM) == RoiHit::Outside);   // 20261111 ZJH 正下方 130：沿 len2 方向 112.6 > 100 + 5
        CHECK(roiHitAt(QStringLiteral("rect2"), fnRect2(dPi / 6.0, 150.0, 100.0), 300.0, 300.0, dM) == RoiHit::Inside);    // 20261111 ZJH 正下方 100：沿 len2 方向 86.6、沿 len1 方向 50：框里
        // 20261111 ZJH 非有限的半长：说不清
        CHECK(roiHitAt(QStringLiteral("rect2"), fnRect2(0.0, std::numeric_limits<double>::quiet_NaN(), 100.0), 200.0, 300.0, dM) == RoiHit::Unknown);
    }
    // 20261111 ZJH circle：中心 (100,120)、半径 40
    const QVariantMap cir{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 120.0}, {QStringLiteral("radius"), 40.0}};
    CHECK(roiHitAt(QStringLiteral("circle"), cir, 100.0, 164.0, dM) == RoiHit::Inside);
    CHECK(roiHitAt(QStringLiteral("circle"), cir, 100.0, 166.0, dM) == RoiHit::Outside);
    CHECK(roiHitAt(QStringLiteral("circle"), cir, 54.0, 120.0, dM) == RoiHit::Outside);
    // 20261111 ZJH ellipse：按转过之后的外接框（20261111 ZJH 评审 M1：原来用长半轴的正方形，细长椭圆两侧的空白被判成里面）。
    // phi = 0：ra 沿列、rb 沿行（rb 比 ra 大也不假定 ra ≥ rb）
    const QVariantMap ell{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 100.0}, {QStringLiteral("phi"), 0.0}, {QStringLiteral("ra"), 10.0}, {QStringLiteral("rb"), 30.0}};
    CHECK(roiHitAt(QStringLiteral("ellipse"), ell, 134.0, 100.0, dM) == RoiHit::Inside);    // 20261111 ZJH 沿行 rb + 4
    CHECK(roiHitAt(QStringLiteral("ellipse"), ell, 136.0, 100.0, dM) == RoiHit::Outside);   // 20261111 ZJH 沿行 rb + 6
    CHECK(roiHitAt(QStringLiteral("ellipse"), ell, 100.0, 114.0, dM) == RoiHit::Inside);    // 20261111 ZJH 沿列 ra + 4
    CHECK(roiHitAt(QStringLiteral("ellipse"), ell, 100.0, 134.0, dM) == RoiHit::Outside);   // 20261111 ZJH 沿列 ra + 24（老口径方形 30 会判里面）
    // 20261111 ZJH 评审 M1：长条椭圆 ra = 60、rb = 20，各转角（同 gen_ellipse：phi 是 ra 轴逆时针的弧度，ra 轴方向 (行, 列) = (−sinφ, cosφ)）
    const auto fnEll = [](double dPhi) {   // 20261111 ZJH 中心 (100,100) 的椭圆表
        return QVariantMap{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 100.0}, {QStringLiteral("phi"), dPhi}, {QStringLiteral("ra"), 60.0}, {QStringLiteral("rb"), 20.0}};
    };
    CHECK(roiHitAt(QStringLiteral("ellipse"), fnEll(0.0), 140.0, 100.0, dM) == RoiHit::Outside);        // 20261111 ZJH 转角 0：正下方 rb + 20（老口径方形 60 判里面）
    CHECK(roiHitAt(QStringLiteral("ellipse"), fnEll(0.0), 123.0, 100.0, dM) == RoiHit::Inside);         // 20261111 ZJH 正下方 rb + 3
    CHECK(roiHitAt(QStringLiteral("ellipse"), fnEll(0.0), 100.0, 163.0, dM) == RoiHit::Inside);         // 20261111 ZJH 沿列 ra + 3
    CHECK(roiHitAt(QStringLiteral("ellipse"), fnEll(3.14159265358979323846 / 2.0), 100.0, 140.0, dM) == RoiHit::Outside);   // 20261111 ZJH 转角 π/2：ra 沿行，正右方 rb + 20
    CHECK(roiHitAt(QStringLiteral("ellipse"), fnEll(3.14159265358979323846 / 2.0), 163.0, 100.0, dM) == RoiHit::Inside);    // 20261111 ZJH 正下方 ra + 3
    CHECK(roiHitAt(QStringLiteral("ellipse"), fnEll(3.14159265358979323846 / 4.0), 100.0 + 44.72 + 3.0, 100.0, dM) == RoiHit::Inside);    // 20261111 ZJH 转角 π/4：外接框半高 = 半宽 = 44.72
    CHECK(roiHitAt(QStringLiteral("ellipse"), fnEll(3.14159265358979323846 / 4.0), 100.0 + 44.72 + 10.0, 100.0, dM) == RoiHit::Outside);   // 20261111 ZJH 外接框外 10（老口径方形 60 + 5 判里面）
    CHECK(roiHitAt(QStringLiteral("ellipse"), fnEll(3.14159265358979323846 / 4.0), 100.0, 100.0 - 44.72 - 10.0, dM) == RoiHit::Outside);   // 20261111 ZJH 左边外接框外 10
    CHECK(roiHitAt(QStringLiteral("ellipse"), fnEll(-3.14159265358979323846 / 6.0), 100.0, 100.0 + 53.9, dM) == RoiHit::Inside);   // 20261111 ZJH 转角 −π/6：半宽 = sqrt((60cos)² + (20sin)²) = 52.9，+ 余量 5 内
    CHECK(roiHitAt(QStringLiteral("ellipse"), fnEll(-3.14159265358979323846 / 6.0), 100.0, 100.0 + 60.0, dM) == RoiHit::Outside);  // 20261111 ZJH 外接框外 7（老口径 65 判里面）
    CHECK(roiHitAt(QStringLiteral("ellipse"), fnEll(-3.14159265358979323846 / 6.0), 100.0 + 41.0, 100.0, dM) == RoiHit::Outside);  // 20261111 ZJH 半高 = sqrt((60·0.5)² + (20·0.866)²) = 34.6，+ 余量 5 之外
    // 20261111 ZJH annulus：外圆为准；内圆被拖得比外圆大时取大的
    const QVariantMap ann{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 100.0}, {QStringLiteral("rIn"), 20.0}, {QStringLiteral("rOut"), 40.0}};
    CHECK(roiHitAt(QStringLiteral("annulus"), ann, 100.0, 100.0, dM) == RoiHit::Inside);   // 20261111 ZJH 圆心（内圆里也算里面：内圆手柄在那儿）
    CHECK(roiHitAt(QStringLiteral("annulus"), ann, 144.0, 100.0, dM) == RoiHit::Inside);
    CHECK(roiHitAt(QStringLiteral("annulus"), ann, 146.0, 100.0, dM) == RoiHit::Outside);
    const QVariantMap annBig{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 100.0}, {QStringLiteral("rIn"), 60.0}, {QStringLiteral("rOut"), 40.0}};
    CHECK(roiHitAt(QStringLiteral("annulus"), annBig, 164.0, 100.0, dM) == RoiHit::Inside);   // 20261111 ZJH 内圆拖大了：按内圆
    // 20261111 ZJH polygon：顶点外接框
    const QVariantMap poly{{QStringLiteral("rows"), QVariantList{10.0, 50.0, 30.0}}, {QStringLiteral("cols"), QVariantList{20.0, 20.0, 80.0}}};
    CHECK(roiHitAt(QStringLiteral("polygon"), poly, 30.0, 50.0, dM) == RoiHit::Inside);
    CHECK(roiHitAt(QStringLiteral("polygon"), poly, 54.0, 84.0, dM) == RoiHit::Inside);
    CHECK(roiHitAt(QStringLiteral("polygon"), poly, 56.0, 50.0, dM) == RoiHit::Outside);
    CHECK(roiHitAt(QStringLiteral("polygon"), poly, 30.0, 14.0, dM) == RoiHit::Outside);
    // 20261111 ZJH 说不清：缺键、坏值、行列个数对不上、没顶点、不认识的形状、按下点或余量非法
    const double dNan = std::numeric_limits<double>::quiet_NaN();   // 20261111 ZJH 非数
    CHECK(roiHitAt(QStringLiteral("rect1"), QVariantMap{{QStringLiteral("r1"), 1.0}}, 0.0, 0.0, dM) == RoiHit::Unknown);
    CHECK(roiHitAt(QStringLiteral("circle"), QVariantMap{{QStringLiteral("row"), 1.0}, {QStringLiteral("col"), 1.0}}, 500.0, 500.0, dM) == RoiHit::Unknown);
    CHECK(roiHitAt(QStringLiteral("circle"), QVariantMap{{QStringLiteral("row"), dNan}, {QStringLiteral("col"), 1.0}, {QStringLiteral("radius"), 3.0}}, 500.0, 500.0, dM) == RoiHit::Unknown);
    CHECK(roiHitAt(QStringLiteral("rect1"), QVariantMap{{QStringLiteral("r1"), QStringLiteral("x")}, {QStringLiteral("c1"), 0.0}, {QStringLiteral("r2"), 9.0}, {QStringLiteral("c2"), 9.0}}, 500.0, 500.0, dM) == RoiHit::Unknown);
    CHECK(roiHitAt(QStringLiteral("polygon"), QVariantMap{{QStringLiteral("rows"), QVariantList{1.0, 2.0}}, {QStringLiteral("cols"), QVariantList{1.0}}}, 500.0, 500.0, dM) == RoiHit::Unknown);
    CHECK(roiHitAt(QStringLiteral("polygon"), QVariantMap{}, 500.0, 500.0, dM) == RoiHit::Unknown);
    CHECK(roiHitAt(QStringLiteral("freehand"), r1, 500.0, 500.0, dM) == RoiHit::Unknown);
    CHECK(roiHitAt(QStringLiteral("rect1"), r1, dNan, 500.0, dM) == RoiHit::Unknown);
    CHECK(roiHitAt(QStringLiteral("rect1"), r1, 500.0, 500.0, -1.0) == RoiHit::Unknown);
    CHECK(roiHitAt(QStringLiteral("rect1"), r1, 500.0, 500.0, dNan) == RoiHit::Unknown);
}

