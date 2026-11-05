// 20260913 ZJH M6c Task 3：轮廓缺陷（直线 + 圆）。三组用例：
//   ① **稳健拟合的判别力自证**——本节点成败的关键。同一个已知深度的缺口，稳健拟合（tukey）
//      量到真值，非稳健拟合（regression）被缺口拽偏、明显低报。只测"量到了 6.0"说明不了
//      拟合是稳健的：非稳健拟合在小缺口上也接近对，必须把两者摆在一起比才照得出。
//   ② 毛刺与缺口分开报（有符号残差）、完好边零缺陷、一个宽缺口是**一个**缺陷不是几十个、四条判定。
//   ③ 圆模式、跟随基准、参数校验与 JSON 往返。
//
// 符号约定（与算子注释同一套）：**正 = 沿 ROI 长轴方向的左侧**。直线的拟合方向由 HALCON 决定、
// 可能左右颠倒，所以算子拿 ROI 的 phi 去给它定向——于是符号只取决于用户怎么摆 ROI，
// 把 ROI 转 180° 就能翻过来。圆则是「离圆心更远为正」，没有歧义。
#include <doctest/doctest.h>
#include "BaseTransform.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;

namespace {
std::unique_ptr<ITool> loadTool(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("ContourDefect"));
}
HHomMat2D identity() { HHomMat2D m; m.HomMat2dIdentity(); return m; }

// 20260913 ZJH 一条水平的亮暗交界：行 ≥ 200 为亮（220）、行 < 200 为暗（40），
// 所以亚像素边精确落在**行 199.5**。
// dDepth > 0 时在列 [dC1, dC2] 处做一个深 dDepth 的缺陷：
//   bOutward=false → 缺口（亮区往下缩，边落到 199.5+dDepth）
//   bOutward=true  → 毛刺（亮区往上凸，边落到 199.5−dDepth）
// 缺陷深度的真值精确等于 dDepth
HImage edgeWithNotch(double dDepth = 0.0, double dC1 = 180.0, double dC2 = 220.0, bool bOutward = false) {
    HImage img; img.GenImageConst("byte", 400, 400); img = img.ScaleImage(0.0, 40.0);
    HRegion bright; bright.GenRectangle1(200.0, 0.0, 399.0, 399.0);
    if (dDepth > 0.0) {
        HRegion patch;
        if (bOutward) {
            patch.GenRectangle1(200.0 - dDepth, dC1, 199.0, dC2);   // 亮区往上多占 dDepth 行
            bright = bright.Union2(patch);
        } else {
            patch.GenRectangle1(200.0, dC1, 200.0 + dDepth - 1.0, dC2);   // 亮区在这一段往下缩
            bright = bright.Difference(patch);
        }
    }
    return img.PaintRegion(bright, 220.0, "fill");
}
ToolStatus runTool(ITool* pTool, ResultTable& table, const HImage& img, const HHomMat2D& hoBase = identity()) {
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("缺陷");
    ctx.hoBase = hoBase;
    return pTool->run(ctx);
}
double res(const ResultTable& t, const char* szField) {
    const QVariantList lst = t.scalar(QStringLiteral("缺陷.") + QLatin1String(szField));
    return lst.isEmpty() ? std::numeric_limits<double>::quiet_NaN() : lst[0].toDouble();
}
// 直线模式缺省参数：ROI 长轴沿列（phi=0）罩住整条边，容差 1.0 px
ParamSet lineParams() {
    ParamSet ps;
    ps.set("shape", QStringLiteral("line"));
    ps.set("roi", QVariantMap{{"row", 199.5}, {"col", 200.0}, {"phi", 0.0}, {"len1", 190.0}, {"len2", 20.0}});
    ps.set("edgeAlpha", 1.0);
    ps.set("edgeLow", 20.0);
    ps.set("edgeHigh", 40.0);
    ps.set("minContourLength", 10.0);
    ps.set("fitAlgorithm", QStringLiteral("tukey"));
    ps.set("tolerance", 1.0);
    ps.set("gapMax", 2);
    ps.set("minDefectLength", 3.0);
    return ps;
}
}   // namespace

// ============================================================================
// ① 稳健拟合的判别力自证
// ============================================================================
TEST_CASE("轮廓缺陷 ①: 稳健拟合量到真实缺口深度，非稳健拟合被缺口拽偏而低报") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "ContourDefect");
    CHECK(pTool->displayName() == "轮廓缺陷");
    CHECK(pTool->category() == "检测");
    QString strErr;
    ResultTable tab;

    // 缺口：列 120–280（占整条边的约 2/5）往下 6 px。真值：缺口深度 6.0。
    // 缺口占比故意取大——稳健与非稳健的差别正是随缺口占比放大的，占比太小两者都对，照不出东西
    const HImage img = edgeWithNotch(6.0, 120.0, 280.0, false);

    REQUIRE_MESSAGE(pTool->applyParams(lineParams(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(runTool(pTool.get(), tab, img) == ToolStatus::Ok, QStringLiteral("").toStdString());
    const double dRobust = res(tab, "maxInward");
    INFO("稳健拟合（tukey）量到缺口深度 " << dRobust << "（真值 6.0）");
    CHECK(dRobust == doctest::Approx(6.0).epsilon(0.06));
    CHECK(res(tab, "maxOutward") < 1.5);        // 没有毛刺

    // 同一张图换成非稳健拟合：拟合线被缺口整体拽下去，量到的深度明显小于 6
    ParamSet psPlain = lineParams();
    psPlain.set("fitAlgorithm", QStringLiteral("regression"));
    REQUIRE(pTool->applyParams(psPlain, &strErr));
    REQUIRE(runTool(pTool.get(), tab, img) == ToolStatus::Ok);
    const double dPlain = res(tab, "maxInward");
    INFO("非稳健拟合（regression）量到 " << dPlain << "——被缺口拽偏，应明显小于 " << dRobust);
    CHECK(dPlain < dRobust - 0.5);
}

// ============================================================================
// ② 有符号残差、并段、完好边零缺陷、四条判定
// ============================================================================
TEST_CASE("轮廓缺陷 ②: 毛刺进 maxOutward、缺口进 maxInward，一个宽缺口算一个缺陷") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;
    REQUIRE_MESSAGE(pTool->applyParams(lineParams(), &strErr), strErr.toStdString());

    // 毛刺 4 px（亮区往上凸）：只进 maxOutward
    REQUIRE(runTool(pTool.get(), tab, edgeWithNotch(4.0, 180.0, 220.0, true)) == ToolStatus::Ok);
    INFO("毛刺：outward " << res(tab, "maxOutward") << "，inward " << res(tab, "maxInward"));
    CHECK(res(tab, "maxOutward") == doctest::Approx(4.0).epsilon(0.1));
    CHECK(res(tab, "maxInward") < 1.5);

    // 完好边：零缺陷。没有这一条，上面的读数可能只是把边缘噪声当成了缺陷
    REQUIRE(runTool(pTool.get(), tab, edgeWithNotch(0.0)) == ToolStatus::Ok);
    INFO("完好边检出 " << res(tab, "count") << " 个缺陷（必须为 0），拟合残差 " << res(tab, "fitResidual"));
    CHECK(res(tab, "count") == doctest::Approx(0.0));
    CHECK(tab.scalar("缺陷.ok")[0].toBool());
    CHECK(res(tab, "fitResidual") < 0.5);       // 完好边上只剩亚像素抖动
    CHECK(res(tab, "maxOutward") == doctest::Approx(0.0));   // 没有缺陷时极值是 0 不是 NaN
    CHECK(res(tab, "maxInward") == doctest::Approx(0.0));

    // 一个 40 px 宽的缺口是**一个**缺陷，不是四十个
    REQUIRE(runTool(pTool.get(), tab, edgeWithNotch(5.0, 180.0, 220.0, false)) == ToolStatus::Ok);
    INFO("40 px 宽的缺口：count=" << res(tab, "count") << "，最长缺陷 " << res(tab, "maxLength"));
    CHECK(res(tab, "count") == doctest::Approx(1.0));
    CHECK(res(tab, "maxLength") > 30.0);        // 缺口连同两侧竖壁，弧长应在 40 以上

    // 判定四条：缺口深度上限 3 ⇒ 5 px 的缺口判 NG，且只有那一条不合格
    ParamSet ps = lineParams();
    ps.set("inwardMax", 3.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runTool(pTool.get(), tab, edgeWithNotch(5.0, 180.0, 220.0, false)) == ToolStatus::Ok);
    CHECK_FALSE(tab.scalar("缺陷.ok")[0].toBool());
    const QVector<CheckItem> items = checkItemsFromList(tab.scalar("缺陷.items"));
    REQUIRE(items.size() == 4);
    CHECK(items[0].strName == "毛刺高度");
    CHECK(items[1].strName == "缺口深度");
    CHECK(items[2].strName == "缺陷个数");
    CHECK(items[3].strName == "最长缺陷");
    // 20260930 ZJH P6g 前置修复：非 ASCII 单位按 UTF-8 转（原来 QLatin1String 把「个」转成三个乱码字符）
    CHECK(items[2].strUnit == QStringLiteral("个"));
    CHECK(items[0].strUnit == QStringLiteral("px"));
    CHECK(items[0].bOk);
    CHECK_FALSE(items[1].bOk);
    CHECK(items[2].bOk);
    CHECK(items[3].bOk);
}

// ============================================================================
// ③ 圆模式 / 基准 / 校验 / 往返
// ============================================================================
TEST_CASE("轮廓缺陷 ③: 圆模式 / 跟随基准 / 参数校验 / JSON 往返") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;

    SUBCASE("圆模式：亮圆盘边上啃掉一个半径 8 的缺口，深度真值 8") {
        // 半径 100 的亮圆盘，减去一个圆心落在边界上（200,300）、半径 8 的圆 ⇒
        // 最深处到圆心的距离是 100−8 = 92，缺口深度真值 8.0
        HImage img; img.GenImageConst("byte", 400, 400); img = img.ScaleImage(0.0, 40.0);
        HRegion disc; disc.GenCircle(200.0, 200.0, 100.0);
        HRegion bite; bite.GenCircle(200.0, 300.0, 8.0);
        img = img.PaintRegion(disc.Difference(bite), 220.0, "fill");

        ParamSet ps;
        ps.set("shape", QStringLiteral("circle"));
        ps.set("roi", QVariantMap{{"row", 200.0}, {"col", 200.0}, {"phi", 0.0}, {"len1", 120.0}, {"len2", 120.0}});
        ps.set("edgeAlpha", 1.0); ps.set("edgeLow", 20.0); ps.set("edgeHigh", 40.0);
        ps.set("minContourLength", 20.0);
        ps.set("fitAlgorithm", QStringLiteral("atukey"));
        ps.set("tolerance", 1.5); ps.set("gapMax", 2); ps.set("minDefectLength", 3.0);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        REQUIRE(runTool(pTool.get(), tab, img) == ToolStatus::Ok);
        INFO("圆上缺口深度 " << res(tab, "maxInward") << "（真值 8），个数 " << res(tab, "count"));
        CHECK(res(tab, "count") >= 1.0);
        CHECK(res(tab, "maxInward") == doctest::Approx(8.0).epsilon(0.08));
        // 圆的符号约定是「离圆心更远为正」，内凹的缺口必须进 maxInward 而不是 maxOutward
        CHECK(res(tab, "maxOutward") < 2.0);
    }

    SUBCASE("跟随基准平移：图与基准同挪，缺口深度不变；不接基准则 ROI 罩不住边") {
        REQUIRE(pTool->applyParams(lineParams(), &strErr));
        const HImage img = edgeWithNotch(6.0, 120.0, 280.0, false);
        REQUIRE(runTool(pTool.get(), tab, img) == ToolStatus::Ok);
        const double dRef = res(tab, "maxInward");
        HHomMat2D hoShift; hoShift.HomMat2dIdentity();
        hoShift = hoShift.HomMat2dTranslate(80.0, 0.0);   // HALCON 的 (Tx, Ty) = (行, 列)
        const HImage imgMoved = img.AffineTransImage(hoShift, HString("nearest_neighbor"), HString("false"));
        REQUIRE(runTool(pTool.get(), tab, imgMoved, hoShift) == ToolStatus::Ok);
        INFO("接基准：缺口深度 " << res(tab, "maxInward") << "（参考 " << dRef << "）");
        CHECK(res(tab, "maxInward") == doctest::Approx(dRef).epsilon(0.1));
        // 分辨力自证：不接基准，ROI 还在行 199.5，那里已经全是亮区，提不到边
        REQUIRE(runTool(pTool.get(), tab, imgMoved, identity()) == ToolStatus::Ok);
        INFO("不接基准：count=" << res(tab, "count") << "，inward=" << res(tab, "maxInward"));
        CHECK((res(tab, "count") == doctest::Approx(0.0) || std::isnan(res(tab, "maxInward"))));
    }

    SUBCASE("参数校验：拟合算法名按形状分表，跨用会被拒") {
        {   // 20260913 ZJH HALCON 偏差：稳健算法名三种形状各不相同——
            // 线 tukey/huber、圆 atukey/geotukey、椭圆 ftukey/geotukey。给圆填 tukey 会被 HALCON 拒
            ParamSet ps = lineParams();
            ps.set("shape", QStringLiteral("circle"));
            ps.set("fitAlgorithm", QStringLiteral("tukey"));
            QString e; CHECK_FALSE(pTool->applyParams(ps, &e)); CHECK(e.contains(QStringLiteral("atukey")));
        }
        {   // 20260913 ZJH 容差越界不是「拒绝」而是**静默钳到 varMin**（0.01）——
            // ParamSet::validate 对超出 [varMin, varMax] 的值一律钳到边界。
            // 所以「单键越界就拒绝」那类检查在 fromSet 里永远不可达，只有**跨键**约束才该写在那里
            ParamSet ps = lineParams(); ps.set("tolerance", 0.0);
            REQUIRE(pTool->applyParams(ps, &strErr));
            QJsonObject oClamped; pTool->save(oClamped);
            CHECK(oClamped.value(QStringLiteral("tolerance")).toDouble() == doctest::Approx(0.01));
        }
        {   // canny 的滞后阈值必须高 > 低
            ParamSet ps = lineParams(); ps.set("edgeLow", 50.0); ps.set("edgeHigh", 30.0);
            QString e; CHECK_FALSE(pTool->applyParams(ps, &e)); CHECK(e.contains(QStringLiteral("阈值")));
        }
        // 拒绝之后「一个字都没改」：用真正会被拒的跨键组合（高阈值 ≤ 低阈值）来验
        REQUIRE(pTool->applyParams(lineParams(), &strErr));
        REQUIRE(runTool(pTool.get(), tab, edgeWithNotch(6.0, 120.0, 280.0, false)) == ToolStatus::Ok);
        const double dBefore = res(tab, "maxInward");
        {
            ParamSet ps = lineParams(); ps.set("edgeLow", 60.0); ps.set("edgeHigh", 60.0);
            QString e; CHECK_FALSE(pTool->applyParams(ps, &e));
        }
        REQUIRE(runTool(pTool.get(), tab, edgeWithNotch(6.0, 120.0, 280.0, false)) == ToolStatus::Ok);
        CHECK(res(tab, "maxInward") == doctest::Approx(dBefore));
    }

    SUBCASE("上游缺图判 BadInput；JSON 往返不丢参数") {
        ParamSet ps = lineParams();
        ps.set("tolerance", 2.25);
        ps.set("inwardMax", 3.5);
        ps.set("gapMax", 4);
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable empty;
        RunContext rc; rc.pTable = &empty;
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("缺陷");
        CHECK(pTool->run(ctx) == ToolStatus::BadInput);
        CHECK_FALSE(ctx.strError.isEmpty());
        QJsonObject o; pTool->save(o);
        std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("ContourDefect"));
        REQUIRE(pOther);
        pOther->load(o);
        QJsonObject o2; pOther->save(o2);
        CHECK(o == o2);
        CHECK(o.value(QStringLiteral("tolerance")).toDouble() == doctest::Approx(2.25));
        CHECK(o.value(QStringLiteral("inwardMax")).toDouble() == doctest::Approx(3.5));
        CHECK(o.value(QStringLiteral("gapMax")).toInt() == 4);
    }
}

// ============================================================================
// ④ 椭圆模式
// ============================================================================
// 20260913 ZJH M6c Task 4：椭圆。椭圆没有闭式最近点（点到椭圆要解四次方程），
// 改用 gen_ellipse_contour_xld 生成稠密理想轮廓 + distance_pc 求距离。
// 两条判据，第二条才是这一支的要害：
//   · 已知深度的缺口必须量到真值（与直线/圆同一条）；
//   · **符号确实另判对了**——distance_pc 给的是**无符号**距离，符号靠椭圆的归一化式
//     (u/r1)²+(v/r2)² 另判。这一步写反的话，内凹的缺口会跑进 maxOutward，
//     而绝对值仍然是对的，只判深度的用例照不出来。
TEST_CASE("轮廓缺陷 ④: 椭圆模式，缺口深度可算且符号判对") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;

    // 长短半轴 120/80 的亮椭圆，在长轴右端（200,320）啃掉一个半径 6 的圆 ⇒
    // 最深处离理想椭圆 6 px，缺口深度真值 6.0
    HImage img; img.GenImageConst("byte", 400, 400); img = img.ScaleImage(0.0, 40.0);
    HRegion ell; ell.GenEllipse(200.0, 200.0, 0.0, 120.0, 80.0);
    HRegion bite; bite.GenCircle(200.0, 320.0, 6.0);
    img = img.PaintRegion(ell.Difference(bite), 220.0, "fill");

    ParamSet ps;
    ps.set("shape", QStringLiteral("ellipse"));
    ps.set("roi", QVariantMap{{"row", 200.0}, {"col", 200.0}, {"phi", 0.0}, {"len1", 140.0}, {"len2", 100.0}});
    ps.set("edgeAlpha", 1.0); ps.set("edgeLow", 20.0); ps.set("edgeHigh", 40.0);
    ps.set("minContourLength", 20.0);
    ps.set("fitAlgorithm", QStringLiteral("ftukey"));
    ps.set("tolerance", 1.5); ps.set("gapMax", 2); ps.set("minDefectLength", 3.0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(runTool(pTool.get(), tab, img) == ToolStatus::Ok);
    INFO("椭圆缺口深度 " << res(tab, "maxInward") << "（真值 6），毛刺 " << res(tab, "maxOutward")
         << "，个数 " << res(tab, "count") << "，拟合残差 " << res(tab, "fitResidual"));
    CHECK(res(tab, "count") >= 1.0);
    CHECK(res(tab, "maxInward") == doctest::Approx(6.0).epsilon(0.1));
    // **符号判对了**：内凹的缺口必须进 maxInward。这一步写反的话它会跑进 maxOutward
    CHECK(res(tab, "maxOutward") < 2.0);
    // 完好的椭圆上零缺陷——没有这一条，上面的读数可能只是把采样误差当成了缺陷
    HImage imgOk; imgOk.GenImageConst("byte", 400, 400); imgOk = imgOk.ScaleImage(0.0, 40.0);
    imgOk = imgOk.PaintRegion(ell, 220.0, "fill");
    REQUIRE(runTool(pTool.get(), tab, imgOk) == ToolStatus::Ok);
    INFO("完好椭圆检出 " << res(tab, "count") << " 个（必须为 0），拟合残差 " << res(tab, "fitResidual"));
    CHECK(res(tab, "count") == doctest::Approx(0.0));
    CHECK(res(tab, "fitResidual") < 0.8);

    // 拟合算法按形状分表：给椭圆填圆的 atukey 会被拒，错误文案要列出椭圆的可选值
    ps.set("fitAlgorithm", QStringLiteral("atukey"));
    QString strBad;
    CHECK_FALSE(pTool->applyParams(ps, &strBad));
    CHECK(strBad.contains(QStringLiteral("ftukey")));
}

// 20260916 ZJH M6e P3（书 10.3.2 轮廓的连接）。场景是两截**平行但错开 6 px** 的边，中间隔 41 px 的缺口：
//   端点相邻接法（间距放到 60）：只看端点距离，41 < 60 就把两截接成一条——接出来的「边」中间有个 6 px 的台阶，
//                                拟合直线只能贴住一截，另一截整段 6 px 偏差，残差与缺陷段都出来了；
//   共线接法（同样间距 60）：还要求横向错位 ≤ 3 px，6 px 的错开被拒——只拟合最长那一截，残差≈0、缺陷 0 个。
// 第一版用「同一条边中间缺一段」造场景，canny 会把缺口两侧的转角连着描成一条 L 形轮廓，两种接法根本没事可做，
// 残差都是转角尾巴贡献的 4 px——所以改成错开的两截，并把 ROI 压成 12 px 高、缺陷最短段设成 10，转角尾巴（≤6 px）
// 既进不了拟合残差的大头，也凑不成一段缺陷。这一条钉住的是「同一个间距参数，两种接法的行为差在横向错位上」
TEST_CASE("轮廓缺陷: 共线连接拒绝错开的两截，端点相邻连接会把它们硬接成带台阶的一条（书 10.3.2）") {
    ToolRegistry registry; std::unique_ptr<ITool> pTool = loadTool(registry); REQUIRE(pTool);
    // 两条 10 行高的亮条：左条顶边在行 205.5（行 206..215，列 0..199），右条顶边在行 199.5（行 200..209，列 241..399）。
    // 拟合只拿最长的一条轮廓：左条更长（框内 190 px）且它的转角尾巴只有 1 px（205.5 → 框底 206.5），是干净的一条；
    // 右条短（150 px）、尾巴 7 px。第二版把长条放在上面，尾巴 6 px 进了最长轮廓，共线接法的残差被尾巴抬到 0.98
    HImage img; img.GenImageConst("byte", 400, 400); img = img.ScaleImage(0.0, 40.0);
    HRegion l; l.GenRectangle1(206.0, 0.0, 215.0, 199.0);
    HRegion r; r.GenRectangle1(200.0, 241.0, 209.0, 399.0);
    img = img.PaintRegion(l.Union2(r), 220.0, "fill");
    QString strErr;
    ParamSet ps = lineParams();
    // ROI 只罩顶边附近 12 px（行 193.5–205.5+），两条底边（209.5 / 215.5）在框外；转角尾巴最多 6 px
    ps.set("roi", QVariantMap{{"row", 200.5}, {"col", 200.0}, {"phi", 0.0}, {"len1", 190.0}, {"len2", 6.0}});
    ps.set("tolerance", 1.0); ps.set("minDefectLength", 10.0);
    ps.set("joinGap", 60.0);
    ps.set("joinMode", QStringLiteral("adjacent"));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable tA; REQUIRE(runTool(pTool.get(), tA, img) == ToolStatus::Ok);
    const double dResA = res(tA, "fitResidual"), dCntA = res(tA, "count");
    ps.set("joinMode", QStringLiteral("collinear"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tC; REQUIRE(runTool(pTool.get(), tC, img) == ToolStatus::Ok);
    const double dResC = res(tC, "fitResidual"), dCntC = res(tC, "count");
    INFO("端点相邻：残差 " << dResA << "，缺陷 " << dCntA << " 个；共线：残差 " << dResC << "，缺陷 " << dCntC << " 个");
    CHECK(dResC < 0.8);
    CHECK(dCntC == doctest::Approx(0.0));
    CHECK(dResA > dResC * 3.0);
    CHECK(dCntA >= 1.0);
    // JSON 往返
    QJsonObject o; pTool->save(o);
    CHECK(o.value("joinMode").toString() == QStringLiteral("collinear"));
    CHECK(o.value("joinGap").toDouble() == doctest::Approx(60.0));
}

// ============================================================================
// 20260929 ZJH 讲义精读 P2：edges_sub_pix 单帧上限（set_operator_timeout）
// ============================================================================
// 超时是业务 NG（Ok + 不合格 + 原因写进 strError，与「区域中心出图」「提不到够长的轮廓」同一种早退），
// 不是 Failed。另钉一条「不漏」：节点跑完之后，同一线程直接调 edges_sub_pix 不能再撞 #9400——
// 卡尺、找圆在同一工位线程上也调它，守卫不清就会让它们莫名超时
TEST_CASE("轮廓缺陷 讲义精读 P2: 提边超时判业务 NG 并写明原因，守卫不漏给同线程后面的 edges_sub_pix") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    // 20260929 ZJH 2000×2000 噪声大图：canny 在上面提出成片的边，远超 1 ms
    HImage img;
    img.GenImageConst("byte", 2000, 2000);
    img = img.ScaleImage(0.0, 128.0);
    HSystem::SetSystem(HTuple("seed_rand"), HTuple(static_cast<Hlong>(7)));   // 固定种子，可复现
    img = img.AddNoiseWhite(60.0);
    ParamSet ps = lineParams();
    ps.set("roi", QVariantMap{{"row", 1000.0}, {"col", 1000.0}, {"phi", 0.0}, {"len1", 990.0}, {"len2", 990.0}});
    ps.set("timeoutMs", 1);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable table;
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("缺陷");
    ctx.hoBase = identity();
    CHECK(pTool->run(ctx) == ToolStatus::Ok);                  // 业务 NG，不是 Failed
    INFO("超时那一轮的原因：", ctx.strError.toStdString());
    CHECK(ctx.strError.contains(QStringLiteral("超时")));
    const QVariantList lstOk = table.scalar(QStringLiteral("缺陷.ok"));
    REQUIRE(lstOk.size() == 1);
    CHECK_FALSE(lstOk[0].toBool());

    // 20260929 ZJH 不漏：节点跑完，同一线程直接调 edges_sub_pix（同样的大图）不再撞上限
    bool bThrew = false;   // 直接调那次有没有抛
    // 20260929 ZJH 规范审查 P1-1：阈值包成 HTuple、滤波器名包成 HString，走 (HString, double, HTuple, HTuple) 重载——
    // 裸 double 会落到 (const char*, double, Hlong, Hlong) 被截断成整数（本文件「提边阈值小数」那条用例的缺陷同款）
    try { (void)img.EdgesSubPix(HString("canny"), 1.0, HTuple(20.0), HTuple(40.0)); } catch (HException&) { bThrew = true; }
    CHECK_FALSE(bThrew);

    // 20260929 ZJH 对照：0 = 自动（10 秒兜底）时不会因超时早退（噪声图上别的原因判 NG 不要紧）
    ps.set("timeoutMs", 0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table2;
    table2.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc2; rc2.pTable = &table2;
    ToolContext ctx2(rc2); ctx2.strNode = QStringLiteral("缺陷");
    ctx2.hoBase = identity();
    CHECK(pTool->run(ctx2) == ToolStatus::Ok);
    CHECK_FALSE(ctx2.strError.contains(QStringLiteral("超时")));
}

// ============================================================================
// 20260929 ZJH 规范审查 P0-4：提边阈值是实数（edges_sub_pix 的 Low/High 收 integer 或 real，界面按一位小数填），
// 可节点里 EdgesSubPix("canny", double, double, double) 落到了 HImage 的 (const char*, double, Hlong, Hlong) 重载——
// 标准转换胜过用户定义转换（HTuple），小数被静默截掉；Qt 头又全局关了 C4244，编译零告警，界面填 20.5 实际按 20 执行
// ============================================================================
TEST_CASE("轮廓缺陷 规范审查 P0-4: 提边阈值带小数时按小数用，不许被截成整数") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    HRegion roi;
    roi.GenRectangle2(199.5, 200.0, 0.0, 190.0, 20.0);   // 与 lineParams 的 roi 相同
    // 20260929 ZJH 找一张边缘强度峰值 A 离整数够远的图：只有这样才挑得出 A < H < ⌊A⌋+1 的一位小数高阈值 H——
    // 按小数用一个起点都没有，截成整数 ⌊A⌋ 就有起点。峰值随对比度变，按亮区灰度一档档试
    HImage img;            // 选中的图
    double dPeak = 0.0;    // 边缘强度峰值（能提到边的最高高阈值）
    double dHigh = 0.0;    // 夹在峰值与下一个整数之间的一位小数高阈值
    bool bFound = false;   // 找到合用的图没有
    for (double dBright = 220.0; dBright >= 100.0 && !bFound; dBright -= 7.0) {
        HImage cand;
        cand.GenImageConst("byte", 400, 400);
        cand = cand.ScaleImage(0.0, 40.0);
        HRegion bright;
        bright.GenRectangle1(200.0, 0.0, 399.0, 399.0);
        cand = cand.PaintRegion(bright, dBright, "fill");
        const HImage candRoi = cand.ReduceDomain(roi);
        // 20260929 ZJH 阈值一律包成 HTuple：这是正确语义（实数阈值），也是修复后节点应有的行为。滤波器名也要显式写 HString——
        // 收 HTuple 阈值的那个重载第一参是 const HString&，传 "canny" 字面量会与 (const char*, …, Hlong, Hlong) 撞 C2666。
        // 低阈值 1.5：有起点就沿整条边延伸成长轮廓，避开 ROI 端部滤波边界效应造成的「只提出一小截」
        auto hasEdge = [&](double dH) {
            return candRoi.EdgesSubPix(HString("canny"), 1.0, HTuple(1.5), HTuple(dH)).CountObj() > 0;
        };
        if (!hasEdge(1.5) || hasEdge(255.0)) continue;   // 峰值不在可调范围内：换一档
        double dLo = 1.5, dHi = 255.0;                   // 二分：dLo 始终提得到、dHi 始终提不到
        for (int i = 0; i < 40; ++i) {
            const double dMid = (dLo + dHi) / 2.0;
            (hasEdge(dMid) ? dLo : dHi) = dMid;
        }
        const double dFrac = dLo - std::floor(dLo);      // 峰值的小数部分
        if (dFrac < 0.1 || dFrac > 0.8) continue;        // 太贴整数，一位小数夹不进去
        dPeak = dLo;
        dHigh = std::ceil((dPeak + 0.02) * 10.0) / 10.0;  // 峰值之上最近的一位小数
        img = cand;
        bFound = std::floor(dHigh) == std::floor(dPeak);  // 还在同一个整数格里才合用
    }
    REQUIRE_MESSAGE(bFound, "找不到峰值离整数够远的图");
    INFO("峰值 ", dPeak, "，高阈值 ", dHigh);
    // 20260929 ZJH 用例前提：按小数用提不到边，截成整数就提得到——两者不同，用例才有判别力
    const HImage imgRoi = img.ReduceDomain(roi);
    REQUIRE(imgRoi.EdgesSubPix(HString("canny"), 1.0, HTuple(1.5), HTuple(dHigh)).CountObj() == 0);
    REQUIRE(imgRoi.EdgesSubPix("canny", 1.0, static_cast<Hlong>(1.5), static_cast<Hlong>(dHigh)).CountObj() > 0);

    ParamSet ps = lineParams();
    ps.set("edgeLow", 1.5);
    ps.set("edgeHigh", dHigh);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable table;
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("缺陷");
    ctx.hoBase = identity();
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    INFO("节点原因：", ctx.strError.toStdString());
    CHECK(ctx.strError.contains(QStringLiteral("提不到够长的轮廓")));   // 按小数用：一个起点都没有
}
