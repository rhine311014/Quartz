// 20260913 ZJH M6b 找矩形（A-11）。三组用例：
//   ① 已知边长的合成矩形，心 / 角 / 两条边长逐个对真值；转 20° 再对一遍（边长必须纹丝不动——
//      刚体旋转不改变尺寸，这一条同时证明角度与边长没有互相串味）。
//   ② **与「四条边各自拟合直线」的分野**：把矩形的一条边磨掉一个角（切掉一块），
//      整体拟合出来的矩形仍然是矩形（对边平行是约束），量到的边长只被轻微拉动；
//      这正是选整体拟合的理由——要的是「这个零件的边长」，不是四条独立直线拼出来的四边形。
//      同时用角度判定（参考角 = ROI 角度 + 容差）证明它对倾斜有分辨力。
//   ③ 跟随基准（平移 + 旋转，各带不接基准的自证）、参数校验与 JSON 往返。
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
constexpr double kPi = 3.14159265358979323846;

std::unique_ptr<ITool> loadRectTool(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("FindRect"));
}
HHomMat2D identity() { HHomMat2D m; m.HomMat2dIdentity(); return m; }
// 20260913 ZJH 亮矩形（暗底 40、亮 220）。半边长 80×50 ⇒ 边长 160×100
HImage rectImage(double dRow, double dCol, double dPhi, double dHalf1 = 80.0, double dHalf2 = 50.0) {
    HImage img; img.GenImageConst("byte", 400, 400); img = img.ScaleImage(0.0, 40.0);
    HRegion r; r.GenRectangle2(dRow, dCol, dPhi, dHalf1, dHalf2);
    return img.PaintRegion(r, 220.0, "fill");
}
ToolStatus runTool(ITool* pTool, ResultTable& table, const HImage& img, const HHomMat2D& hoBase = identity()) {
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("矩形");
    ctx.hoBase = hoBase;
    return pTool->run(ctx);
}
double res(const ResultTable& t, const char* szField) {
    return t.scalar(QStringLiteral("矩形.") + QLatin1String(szField))[0].toDouble();
}
ParamSet baseParams(double dPhi = 0.0, double dHalf1 = 80.0, double dHalf2 = 50.0) {
    ParamSet ps;
    ps.set("rectRoi", QVariantMap{{"row", 200.0}, {"col", 200.0}, {"phi", dPhi}, {"len1", dHalf1}, {"len2", dHalf2}});
    ps.set("measureLength1", 20.0);
    ps.set("measureLength2", 5.0);
    ps.set("numMeasures", 40);
    return ps;
}
}   // namespace

// ============================================================================
// ① 合成矩形的四个输出
// ============================================================================
// 20260913 ZJH gen_rectangle2(200, 200, 0, 80, 50) 的亚像素边落在半像素上，
// 所以边长真值精确是 160（沿 phi）与 100（垂直）。输出的是**整条边长**而不是半边长——
// 图纸上标的是边长，让用户在判定里填半边长等于逼他每次心算除以 2
TEST_CASE("找矩形 ①: 已知边长的矩形，心/角/两条边长逐个对真值") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadRectTool(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "FindRect");
    CHECK(pTool->displayName() == "找矩形");
    CHECK(pTool->category() == "测量");
    QString strErr;
    ResultTable tab;

    REQUIRE_MESSAGE(pTool->applyParams(baseParams(), &strErr), strErr.toStdString());
    REQUIRE(runTool(pTool.get(), tab, rectImage(200.0, 200.0, 0.0)) == ToolStatus::Ok);
    INFO("心 (" << res(tab, "row") << ", " << res(tab, "col") << ")，角度 " << res(tab, "angle")
         << "，边长 " << res(tab, "length1") << " × " << res(tab, "length2"));
    CHECK(res(tab, "row") == doctest::Approx(200.0).epsilon(0.002));
    CHECK(res(tab, "col") == doctest::Approx(200.0).epsilon(0.002));
    CHECK(res(tab, "length1") == doctest::Approx(160.0).epsilon(0.01));
    CHECK(res(tab, "length2") == doctest::Approx(100.0).epsilon(0.01));
    CHECK(std::abs(res(tab, "angle")) < 0.5);

    // 三条判定项齐备
    const QVector<CheckItem> items = checkItemsFromList(tab.scalar("矩形.items"));
    REQUIRE(items.size() == 3);
    CHECK(items[0].strName == "边长1");
    CHECK(items[1].strName == "边长2");
    CHECK(items[2].strName == "角度");
    CHECK(tab.scalar("矩形.ok")[0].toBool());
    // 叠加：拟合矩形（Rect）+ 量测点折线
    const QVector<OverlayItem> ov = overlaysFromList(tab.scalar("矩形.overlay"));
    REQUIRE(ov.size() == 2);
    CHECK(ov[0].kind == OverlayKind::Rect);

    SUBCASE("转 20°：角度跟上，两条边长纹丝不动") {
        const double dPhi = 20.0 * kPi / 180.0;
        REQUIRE(pTool->applyParams(baseParams(dPhi), &strErr));
        REQUIRE(runTool(pTool.get(), tab, rectImage(200.0, 200.0, dPhi)) == ToolStatus::Ok);
        INFO("转 20° 后角度 " << res(tab, "angle") << "，边长 " << res(tab, "length1") << " × " << res(tab, "length2"));
        CHECK(res(tab, "angle") == doctest::Approx(20.0).epsilon(0.02));
        // 刚体旋转不改变尺寸：容差与轴对齐时同级，这一条同时挡住「角度与边长互相串味」
        CHECK(res(tab, "length1") == doctest::Approx(160.0).epsilon(0.01));
        CHECK(res(tab, "length2") == doctest::Approx(100.0).epsilon(0.01));
    }
}

// ============================================================================
// ② 角度判定的分辨力 + 整体拟合对局部缺损的鲁棒
// ============================================================================
TEST_CASE("找矩形 ②: 角度容差判得出 3° 的倾斜；缺一个角仍量得出边长") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadRectTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;

    // 角度判定：参考角就是 ROI 的角度（示教时摆正它即可，不另设参数）。容差 1°。
    ParamSet ps = baseParams();
    ps.set("angleTol", 1.0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    // 摆正的零件：过
    REQUIRE(runTool(pTool.get(), tab, rectImage(200.0, 200.0, 0.0)) == ToolStatus::Ok);
    CHECK(tab.scalar("矩形.ok")[0].toBool());
    // 歪了 3° 的零件：同一组参数判 NG，且检查项填的是**角差**（偏离参考角多少度）而不是绝对角度
    REQUIRE(runTool(pTool.get(), tab, rectImage(200.0, 200.0, 3.0 * kPi / 180.0)) == ToolStatus::Ok);
    INFO("歪 3° 时量到角度 " << res(tab, "angle"));
    CHECK(res(tab, "angle") == doctest::Approx(3.0).epsilon(0.05));
    CHECK_FALSE(tab.scalar("矩形.ok")[0].toBool());
    const QVector<CheckItem> items = checkItemsFromList(tab.scalar("矩形.items"));
    REQUIRE(items.size() == 3);
    CHECK(items[2].dValue == doctest::Approx(3.0).epsilon(0.05));   // 角差，不是绝对角度
    CHECK(items[2].dMin == doctest::Approx(0.0));
    CHECK(items[2].dMax == doctest::Approx(1.0));

    // 20260913 ZJH 缺一个角：把右上角切掉一块 30×30。整体拟合把「是个矩形」当约束，
    // 缺损只是少了几个内点，边长几乎不动；若换成「四条边各自拟合直线再求交」，
    // 被切的那两条边会各自被缺口拉偏，拼出来的四边形连矩形都不是。
    // 这一条是选整体拟合的理由，也是本节点与拟合直线的分野
    SUBCASE("缺一个角，边长几乎不动") {
        ParamSet psPlain = baseParams();
        REQUIRE(pTool->applyParams(psPlain, &strErr));
        REQUIRE(runTool(pTool.get(), tab, rectImage(200.0, 200.0, 0.0)) == ToolStatus::Ok);
        const double dL1 = res(tab, "length1"), dL2 = res(tab, "length2");

        HImage img; img.GenImageConst("byte", 400, 400); img = img.ScaleImage(0.0, 40.0);
        HRegion r; r.GenRectangle2(200.0, 200.0, 0.0, 80.0, 50.0);
        HRegion notch; notch.GenRectangle1(150.0, 250.0, 180.0, 280.0);   // 右上角切掉 30×30
        img = img.PaintRegion(r.Difference(notch), 220.0, "fill");
        REQUIRE(runTool(pTool.get(), tab, img) == ToolStatus::Ok);
        INFO("缺角后边长 " << res(tab, "length1") << " × " << res(tab, "length2")
             << "（完好时 " << dL1 << " × " << dL2 << "）");
        CHECK(res(tab, "length1") == doctest::Approx(dL1).epsilon(0.02));
        CHECK(res(tab, "length2") == doctest::Approx(dL2).epsilon(0.02));
    }
}

// ============================================================================
// ③ 基准、参数校验、往返
// ============================================================================
TEST_CASE("找矩形 ③: 跟随基准 / 参数校验 / JSON 往返") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadRectTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;

    SUBCASE("跟随基准旋转：整图转 25°，接基准仍读出 160×100 与 25°；不接基准则垮") {
        REQUIRE(pTool->applyParams(baseParams(), &strErr));
        const double dRot = 25.0 * kPi / 180.0;
        HHomMat2D hoRot; hoRot.HomMat2dIdentity();
        hoRot = hoRot.HomMat2dRotate(dRot, 200.0, 200.0);
        const HImage imgRot = rectImage(200.0, 200.0, 0.0).AffineTransImage(hoRot, HString("bilinear"), HString("false"));

        REQUIRE(runTool(pTool.get(), tab, imgRot, hoRot) == ToolStatus::Ok);
        INFO("接基准：角度 " << res(tab, "angle") << "，边长 " << res(tab, "length1") << " × " << res(tab, "length2"));
        CHECK(res(tab, "angle") == doctest::Approx(25.0).epsilon(0.02));
        CHECK(res(tab, "length1") == doctest::Approx(160.0).epsilon(0.02));
        CHECK(res(tab, "length2") == doctest::Approx(100.0).epsilon(0.02));

        // 分辨力自证：不接基准，期望矩形还是轴对齐的，扇区横跨真实边 ⇒ 拟合要么失败、要么明显偏
        REQUIRE(runTool(pTool.get(), tab, imgRot, identity()) == ToolStatus::Ok);
        const double dAngleNoBase = res(tab, "angle");
        const double dDev = std::isnan(dAngleNoBase) ? 1e9 : std::abs(dAngleNoBase - 25.0);
        INFO("不接基准时角度偏差 " << dDev << "°（NaN 记作 1e9）");
        CHECK(dDev > 2.0);
    }

    SUBCASE("参数校验：越界一律拒绝，拒绝时一个字都没改") {
        REQUIRE(pTool->applyParams(baseParams(), &strErr));
        REQUIRE(runTool(pTool.get(), tab, rectImage(200.0, 200.0, 0.0)) == ToolStatus::Ok);
        const double dBefore = res(tab, "length1");

        {   // sigma > 0.5×量测半长
            ParamSet ps = baseParams(); ps.set("measureLength1", 10.0); ps.set("sigma", 6.0);
            QString e; CHECK_FALSE(pTool->applyParams(ps, &e)); CHECK(e.contains(QStringLiteral("sigma")));
        }
        {   // 20260913 ZJH 量测半长超过较短边的一半：扇区会扫到**对面**那条边，HALCON 不报错、
            // 只是把对边的点当成本边的内点，拟合出来的矩形莫名歪掉。最难从结果上看出来的一个坑
            ParamSet ps = baseParams(0.0, 80.0, 15.0); ps.set("measureLength1", 20.0);
            QString e; CHECK_FALSE(pTool->applyParams(ps, &e)); CHECK(e.contains(QStringLiteral("对面")));
        }
        {   // 半边长非正
            ParamSet ps = baseParams(0.0, 0.0, 50.0);
            QString e; CHECK_FALSE(pTool->applyParams(ps, &e)); CHECK(e.contains(QStringLiteral("为正")));
        }
        REQUIRE(runTool(pTool.get(), tab, rectImage(200.0, 200.0, 0.0)) == ToolStatus::Ok);
        CHECK(res(tab, "length1") == doctest::Approx(dBefore));
    }

    SUBCASE("上游缺图判 BadInput；JSON 往返不丢参数") {
        ParamSet ps = baseParams(0.2, 66.5, 33.25);
        ps.set("numMeasures", 44);
        ps.set("angleTol", 2.5);
        REQUIRE(pTool->applyParams(ps, &strErr));

        ResultTable empty;
        RunContext rc; rc.pTable = &empty;
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("矩形");
        CHECK(pTool->run(ctx) == ToolStatus::BadInput);

        QJsonObject o; pTool->save(o);
        std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("FindRect"));
        REQUIRE(pOther);
        pOther->load(o);
        QJsonObject o2; pOther->save(o2);
        CHECK(o == o2);
        CHECK(o.value(QStringLiteral("angleTol")).toDouble() == doctest::Approx(2.5));
        CHECK(o.value(QStringLiteral("rectRoi")).toObject().value(QStringLiteral("len2")).toDouble() == doctest::Approx(33.25));
    }
}
