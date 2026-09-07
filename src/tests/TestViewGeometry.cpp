// 20260904 ZJH 视图几何：HALCON SetPart 矩形的缩放/平移/适配、屏幕到图像坐标、ROI JSON 与 drawing object 参数互转
// 20260907 ZJH 整数倍吸附改造：缩放/平移/适配改为「档位缩放 + 视野中心」状态（ViewState），set_part 范围由 partOf 派生
#include <doctest/doctest.h>
#include "Theme.h"   // 20260907 ZJH U1-a Task 4：overlayColorName 改按令牌算色，下面的用例改成对令牌比对
#include "ViewGeometry.h"
#include <QSettings>       // 20260907 ZJH T5 终审 m7（D9）：显式钉主题需要调 Theme::apply()，同 TestTheme.cpp 一样要临时换设置作用域
#include <QTemporaryDir>   // 20260907 ZJH 同上
#include <QVariantMap>
#include <cmath>
using namespace quartz::ui;
using namespace quartz::abi;

namespace {
// 20260907 ZJH 终审修复波轮 2（简报项 8）：提为文件级 static，理由同 TestTheme.cpp 顶部同名静态量声明处的
// 注释——局部 QTemporaryDir 在用例函数体结束时就会把目录从磁盘删掉，但下面 QSettings::setPath(IniFormat,
// UserScope,...) 登记的自定义路径是进程级、按 (format,scope) 二元组生效、与 org/app 无关，且 Qt 没有提供
// "取消登记"的 API——文件级 static 让目录活到整个测试进程退出，消掉"全局 path 指向已析构临时目录"的隐患
static QTemporaryDir s_tmpThemeDir;
}   // namespace

TEST_CASE("ViewGeometry: 缩放档位吸附——大于 1 取整数倍、小于 1 取整数分之一，阶梯逐档走") {
    // 20260907 ZJH 整数倍吸附（用户裁定）：屏幕像素与图像像素只能是整数倍或整数分之一，这样每个图像像素在屏幕上
    // 恰好是 n×n 的均匀方块（或每 n 个图像像素取 1 个），不会出现 2.414 倍那种 2 像素/3 像素宽窄不匀的块——
    // 与 HDevelop 在 100%/200% 档位下的像素观感一致。上限 32 倍（再大没有查像素的价值），下限 1/8
    CHECK(snapZoom(2.414) == 2.0);
    CHECK(snapZoom(1.0) == 1.0);
    CHECK(snapZoom(1.99) == 1.0);
    CHECK(snapZoom(2.0) == 2.0);                                   // 恰好整数不能因浮点误差掉档
    CHECK(snapZoom(0.603) == doctest::Approx(0.5));
    CHECK(snapZoom(0.34) == doctest::Approx(1.0 / 3.0));
    CHECK(snapZoom(100.0) == 32.0);
    CHECK(snapZoom(0.01) == doctest::Approx(1.0 / 8.0));
    CHECK(snapZoom(0.0) == 1.0);                                   // 非法输入回到 1:1，不产生 0/无穷
    // 20260907 ZJH 滚轮每格走一档：… 1/3, 1/2, 1, 2, 3 …；到顶/到底原地不动
    CHECK(stepZoom(1.0, true) == 2.0);
    CHECK(stepZoom(2.0, true) == 3.0);
    CHECK(stepZoom(32.0, true) == 32.0);
    CHECK(stepZoom(3.0, false) == 2.0);
    CHECK(stepZoom(1.0, false) == doctest::Approx(0.5));
    CHECK(stepZoom(0.5, false) == doctest::Approx(1.0 / 3.0));
    CHECK(stepZoom(0.5, true) == 1.0);
    CHECK(stepZoom(1.0 / 3.0, true) == doctest::Approx(0.5));
    CHECK(stepZoom(1.0 / 8.0, false) == doctest::Approx(1.0 / 8.0));
    CHECK(stepZoom(2.414, true) == 3.0);                           // 非档位输入先吸附再走
}

TEST_CASE("ViewGeometry: 适配吸附到整数倍并居中，set_part 范围按视图像素精确整除") {
    // 20260907 ZJH 本机实例：640×512 的图放进 1584×1236 物理像素的 HALCON 窗口，原始适配比例 2.414 → 吸附到 2
    const ViewState fit = fitState(640, 512, 1584, 1236);
    CHECK(fit.dZoom == 2.0);
    CHECK(fit.dCenterRow == doctest::Approx(255.5));   // 像素中心坐标系下的图像中心
    CHECK(fit.dCenterCol == doctest::Approx(319.5));
    // 20260907 ZJH set_part 语义：范围宽 = col2 - col1 + 1（HALCON 像素 k 占 [k-0.5, k+0.5]），HALCON 的缩放倍率 =
    // 窗口宽 / 范围宽，所以范围宽必须恰好是 1584/2 = 792，行方向 1236/2 = 618；四周留白由范围越出图像来实现
    const ViewRect part = partOf(fit, 1584, 1236);
    CHECK(part.dCol2 - part.dCol1 + 1.0 == doctest::Approx(792.0));
    CHECK(part.dRow2 - part.dRow1 + 1.0 == doctest::Approx(618.0));
    CHECK((part.dCol1 + part.dCol2) / 2.0 == doctest::Approx(319.5));   // 居中
    CHECK(part.dCol1 == doctest::Approx(-76.0));                        // 319.5 - 396 + 0.5
    CHECK(part.dRow1 == doctest::Approx(-53.0));                        // 255.5 - 309 + 0.5
    // 20260907 ZJH 大图缩小：2448×2048 的相机图在同一窗口里原始比例 0.603 → 1/2，每 2 个图像像素取 1 个
    const ViewState small = fitState(2448, 2048, 1584, 1236);
    CHECK(small.dZoom == doctest::Approx(0.5));
    const ViewRect p2 = partOf(small, 1584, 1236);
    CHECK(p2.dCol2 - p2.dCol1 + 1.0 == doctest::Approx(3168.0));
    // 20260907 ZJH 视图尺寸不能被倍率整除时也精确（set_part 接受实数）：1583×1235 在 2 倍下范围宽 791.5
    const ViewRect p3 = partOf(fitState(640, 512, 1583, 1235), 1583, 1235);
    CHECK(p3.dCol2 - p3.dCol1 + 1.0 == doctest::Approx(791.5));
    CHECK(p3.dRow2 - p3.dRow1 + 1.0 == doctest::Approx(617.5));
    // 20260907 ZJH 非法输入（图幅/视图为 0）：回到 1:1、中心 0，不能产生 NaN
    const ViewState bad = fitState(0, 512, 1584, 1236);
    CHECK(bad.dZoom == 1.0);
    CHECK(bad.dCenterRow == 0.0);
    CHECK(partOf(fitState(640, 512, 0, 0), 0, 0).dCol2 == doctest::Approx(partOf(fitState(640, 512, 0, 0), 0, 0).dCol1 - 1.0));
}

TEST_CASE("ViewGeometry: 滚轮缩放锚点不动、平移夹在图像内、范围起点对齐屏幕像素") {
    const int nW = 1584, nH = 1236;
    const ViewState fit = fitState(640, 512, nW, nH);
    // 20260907 ZJH 缩放锚点：光标下的图像点在缩放前后仍在光标下——允许的误差是半个屏幕像素（范围起点要对齐到
    // 1/zoom 的整数格，最多挪半格），这是"块边界对齐屏幕像素"与"锚点绝对不动"之间必须做的取舍
    double dRow0 = 0.0, dCol0 = 0.0;
    viewToImage(fit, nW, nH, 300.0, 200.0, &dRow0, &dCol0);
    const ViewState in = zoomState(fit, true, 300.0, 200.0, nW, nH, 640, 512);
    CHECK(in.dZoom == 3.0);
    double dRow1 = 0.0, dCol1 = 0.0;
    viewToImage(in, nW, nH, 300.0, 200.0, &dRow1, &dCol1);
    CHECK(std::abs(dRow1 - dRow0) <= 0.5 / 3.0 + 1e-9);
    CHECK(std::abs(dCol1 - dCol0) <= 0.5 / 3.0 + 1e-9);
    // 20260907 ZJH 到顶/到底：连滚 60 格停在 32 倍与 1/8，不会越界也不会翻转
    ViewState top = fit;
    for (int i = 0; i < 60; ++i) top = zoomState(top, true, 300.0, 200.0, nW, nH, 640, 512);
    CHECK(top.dZoom == 32.0);
    ViewState bottom = fit;
    for (int i = 0; i < 60; ++i) bottom = zoomState(bottom, false, 300.0, 200.0, nW, nH, 640, 512);
    CHECK(bottom.dZoom == doctest::Approx(1.0 / 8.0));
    // 20260907 ZJH 平移：内容跟着鼠标走（向右拖 2 个屏幕像素，2 倍下视野中心向左挪 1 个图像像素）
    const ViewState moved = panState(fit, 2.0, 0.0, 640, 512);
    CHECK(moved.dCenterCol == doctest::Approx(fit.dCenterCol - 1.0));
    CHECK(moved.dCenterRow == doctest::Approx(fit.dCenterRow));
    CHECK(moved.dZoom == fit.dZoom);
    // 20260907 ZJH 甩远被拉回：中心夹在图像像素中心范围 [0, W-1]×[0, H-1] 内，图像至少一半还在视野里
    const ViewState far = panState(fit, -1.0e6, -1.0e6, 640, 512);
    CHECK(far.dCenterCol == doctest::Approx(639.0));
    CHECK(far.dCenterRow == doctest::Approx(511.0));
    CHECK(panState(fit, 1.0e6, 1.0e6, 640, 512).dCenterCol == doctest::Approx(0.0));
    // 20260907 ZJH 对齐：中心带任意小数时，范围起点 (col1 - 0.5) 仍是 1/zoom 的整数倍——像素块边界落在整数屏幕像素上，
    // 这是"块大小均匀"在平移之后依然成立的前提
    ViewState odd = fit;
    odd.dCenterCol += 0.37;
    odd.dCenterRow -= 0.21;
    const ViewRect po = partOf(odd, nW, nH);
    CHECK(std::abs(std::round((po.dCol1 - 0.5) * 2.0) - (po.dCol1 - 0.5) * 2.0) < 1e-9);
    CHECK(std::abs(std::round((po.dRow1 - 0.5) * 2.0) - (po.dRow1 - 0.5) * 2.0) < 1e-9);
    CHECK(po.dCol2 - po.dCol1 + 1.0 == doctest::Approx(792.0));   // 对齐不改变范围尺寸
    // 20260907 ZJH viewToImage 与 partOf 同源：屏幕 (0,0) 落在范围起点，屏幕右下角落在范围终点
    double dRow = 0.0, dCol = 0.0;
    viewToImage(odd, nW, nH, 0.0, 0.0, &dRow, &dCol);
    CHECK(dCol == doctest::Approx(po.dCol1 - 0.5));
    CHECK(dRow == doctest::Approx(po.dRow1 - 0.5));
    viewToImage(odd, nW, nH, static_cast<double>(nW), static_cast<double>(nH), &dRow, &dCol);
    CHECK(dCol == doctest::Approx(po.dCol2 + 0.5));
    CHECK(dRow == doctest::Approx(po.dRow2 + 0.5));
    // 20260907 ZJH 缩小档位下同样对齐：1/2 时范围起点（连续坐标 = dCol1 - 0.5）与 0.5 的差是 2 的整数倍，即
    // dCol1 = 1 + 2k——每个屏幕像素恰好盖住 2 个整像素，像素边界 (k+0.5) 落在屏幕像素边界上
    ViewState half = fitState(2448, 2048, nW, nH);
    half.dCenterCol += 0.7;
    const ViewRect ph = partOf(half, nW, nH);
    CHECK(std::abs(std::round((ph.dCol1 - 1.0) / 2.0) - (ph.dCol1 - 1.0) / 2.0) < 1e-9);
}

TEST_CASE("ViewGeometry: 语义色、ROI 与 drawing object 参数互转") {
    // 20260907 ZJH 整数倍吸附改造：原本这里的 widgetToImage（按可视矩形线性映射屏幕坐标）已随 fitRect/zoomRect/
    // panRect 一起删除，屏幕→图像坐标换算改由 viewToImage 承担，用例并入上一个 TEST_CASE（与 partOf 同源核对）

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
