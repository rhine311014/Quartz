// 20260904 ZJH 视图几何：HALCON SetPart 矩形的缩放/平移/适配、屏幕到图像坐标、ROI JSON 与 drawing object 参数互转
#include <doctest/doctest.h>
#include "Theme.h"   // 20260907 ZJH U1-a Task 4：overlayColorName 改按令牌算色，下面的用例改成对令牌比对
#include "ViewGeometry.h"
#include <QSettings>       // 20260907 ZJH T5 终审 m7（D9）：显式钉主题需要调 Theme::apply()，同 TestTheme.cpp 一样要临时换设置作用域
#include <QTemporaryDir>   // 20260907 ZJH 同上
#include <QVariantMap>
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
    CHECK(std::string(overlayColorName(OverlayColor::Ok)) == darkTokens().colorOk.name().toStdString());
    CHECK(std::string(overlayColorName(OverlayColor::Ng)) == darkTokens().colorNg.name().toStdString());
    CHECK(std::string(overlayColorName(OverlayColor::Info)) == darkTokens().colorAccent.name().toStdString());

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

// 20260914 ZJH M0-T5（叠加防护）：图元坐标里混进 NaN/Inf 时，两个视图都必须在画之前把它挡掉。
//
// 为什么值得单独设一道闸：算子把「量不出来」写成 NaN 是本项目既定约定（abi::CheckItem::dValue 的缺值就是
// NaN，CheckItemRows 里专门有一支处理它）。同一个拟合失败的算子顺手把 NaN 写进叠加坐标是完全够得着的事。
// 而 HalconView 那一侧的后果**不是「这个图元没画出来」**：DispCircle/DispPolygon 收到 NaN 会抛 HALCON 异常，
// 异常从 drawOverlays 一路抛到 redraw() 的 try 里，紧跟在后面的 FlushBuffer() 被整段跳过——屏幕就冻在
// **上一张好图**上。操作员盯着一张早已过期的画面以为还在实时刷新，比这一帧少画一个圆危险得多。
// 这条推演不是凭空编的：DisplayPack.cpp:60-68 为同一个机理写过一模一样的分析（那次是未初始化的 HImage）。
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
