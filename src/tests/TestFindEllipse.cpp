// 20260913 ZJH M6b 找椭圆（A-11）。三组用例：
//   ① 已知长短半轴的合成椭圆，五个输出（心 / 角 / 长半轴 / 短半轴 / 圆度比）逐个对真值；转 30° 再对一遍。
//   ② **圆度比的判别力自证**——这是本节点相对找圆的全部价值所在：同一个节点量一个正圆，
//      圆度比必须回到 1；于是「圆度比下限 0.98」这条判定在椭圆上判 NG、在正圆上判 OK。
//      没有这一组，①里的 0.625 可能只是「长短半轴各自算对了」的副产品，说明不了它能**判**出椭圆度。
//   ③ 跟随基准（平移，带一条不接基准的分辨力自证）、参数校验与 JSON 往返。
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

std::unique_ptr<ITool> loadEllipseTool(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("FindEllipse"));
}
HHomMat2D identity() { HHomMat2D m; m.HomMat2dIdentity(); return m; }
// 20260913 ZJH 亮椭圆（暗底 40、亮 220）。phi 是弧度，与 HALCON 的 gen_ellipse 同一套约定
HRegion ellipseRegion(double dRow, double dCol, double dPhi, double dR1, double dR2) {
    HRegion e; e.GenEllipse(dRow, dCol, dPhi, dR1, dR2);
    return e;
}
HImage ellipseImage(double dRow, double dCol, double dPhi, double dR1, double dR2) {
    HImage img; img.GenImageConst("byte", 400, 400); img = img.ScaleImage(0.0, 40.0);
    return img.PaintRegion(ellipseRegion(dRow, dCol, dPhi, dR1, dR2), 220.0, "fill");
}

// 20260913 ZJH 真值**从栅格化后的区域反推**，不拿 gen_ellipse 的标称参数当真值。
// 实测发现 gen_ellipse 的栅格化在两个轴上并不对称：gen_ellipse(200,200,0,80,50) 的区域
// 占行 150–249（100 行）而占列 120–280（161 列）——列方向对称地各外扩半像素，
// 行方向却少了一行。于是标称中心 (200,200) 在图上的**真实**亚像素中心是 (199.5, 200)，
// 真实半轴是 80.5 × 50.0。拿标称值当真值会让这条用例去指控算子，而错的其实是合成图。
// 反推规则是精确的：区域占 [r1, r2] 行 ⇒ 亮暗交界（亚像素边）落在 r1−0.5 与 r2+0.5，
// 所以中心 =(r1+r2)/2、半轴 =(r2−r1+1)/2。只对轴对齐（phi=0）的椭圆成立，转过之后
// 外接框不再等于半轴，那时改判「与轴对齐时量到的半轴一致」
struct EllipseTruth { double dRow = 0, dCol = 0, dR1 = 0, dR2 = 0; };
EllipseTruth truthOfAxisAligned(const HRegion& reg) {
    HTuple htR1, htC1, htR2, htC2;
    reg.SmallestRectangle1(&htR1, &htC1, &htR2, &htC2);
    EllipseTruth t;
    t.dRow = (htR1[0].D() + htR2[0].D()) * 0.5;
    t.dCol = (htC1[0].D() + htC2[0].D()) * 0.5;
    t.dR1  = (htC2[0].D() - htC1[0].D() + 1.0) * 0.5;   // phi=0 ⇒ 长半轴沿列
    t.dR2  = (htR2[0].D() - htR1[0].D() + 1.0) * 0.5;
    return t;
}
ToolStatus runTool(ITool* pTool, ResultTable& table, const HImage& img, const HHomMat2D& hoBase = identity()) {
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("椭圆");
    ctx.hoBase = hoBase;
    return pTool->run(ctx);
}
double res(const ResultTable& t, const char* szField) {
    return t.scalar(QStringLiteral("椭圆.") + QLatin1String(szField))[0].toDouble();
}
ParamSet baseParams(double dPhi = 0.0, double dR1 = 80.0, double dR2 = 50.0) {
    ParamSet ps;
    ps.set("ellipseRoi", QVariantMap{{"row", 200.0}, {"col", 200.0}, {"phi", dPhi}, {"len1", dR1}, {"len2", dR2}});
    ps.set("measureLength1", 20.0);
    ps.set("measureLength2", 5.0);
    ps.set("numMeasures", 60);
    return ps;
}
}   // namespace

// ============================================================================
// ① 合成椭圆的五个输出
// ============================================================================
TEST_CASE("找椭圆 ①: 已知长短半轴的椭圆，心/角/两轴/圆度比逐个对真值") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadEllipseTool(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "FindEllipse");
    CHECK(pTool->displayName() == "找椭圆");
    CHECK(pTool->category() == "测量");
    QString strErr;
    ResultTable tab;

    // 轴对齐：长半轴 80 沿列、短半轴 50 沿行。真值从栅格化区域反推（见上面 truthOfAxisAligned 的说明）
    REQUIRE_MESSAGE(pTool->applyParams(baseParams(), &strErr), strErr.toStdString());
    const EllipseTruth tr = truthOfAxisAligned(ellipseRegion(200.0, 200.0, 0.0, 80.0, 50.0));
    REQUIRE(runTool(pTool.get(), tab, ellipseImage(200.0, 200.0, 0.0, 80.0, 50.0)) == ToolStatus::Ok);
    INFO("心 (" << res(tab, "row") << ", " << res(tab, "col") << ")，长半轴 " << res(tab, "radius1")
         << "，短半轴 " << res(tab, "radius2") << "，圆度比 " << res(tab, "ratio")
         << "；合成图真值 心 (" << tr.dRow << ", " << tr.dCol << ")，半轴 " << tr.dR1 << " / " << tr.dR2);
    // 亚像素判据：0.1 px 以内。这是「几十个亚像素边点拟合一个五自由度模型」应有的精度量级
    CHECK(std::abs(res(tab, "row") - tr.dRow) < 0.1);
    CHECK(std::abs(res(tab, "col") - tr.dCol) < 0.1);
    CHECK(std::abs(res(tab, "radius1") - tr.dR1) < 0.1);
    CHECK(std::abs(res(tab, "radius2") - tr.dR2) < 0.1);
    CHECK(res(tab, "ratio") == doctest::Approx(tr.dR2 / tr.dR1).epsilon(0.005));
    CHECK(std::abs(res(tab, "angle")) < 1.0);   // 轴对齐 ⇒ 角度≈0

    // 叠加：椭圆折线（96 段 ⇒ 97 个点）+ 量测点折线
    const QVector<OverlayItem> ov = overlaysFromList(tab.scalar("椭圆.overlay"));
    REQUIRE(ov.size() == 2);
    CHECK(ov[0].kind == OverlayKind::Polyline);
    CHECK(ov[0].pts.size() == 97);
    CHECK(ov[1].color == OverlayColor::Info);

    // 转 30°：长短半轴不变，角度跟上
    SUBCASE("转 30° 后角度跟上，两轴不变") {
        const double dPhi = 30.0 * kPi / 180.0;
        REQUIRE(pTool->applyParams(baseParams(dPhi), &strErr));
        REQUIRE(runTool(pTool.get(), tab, ellipseImage(200.0, 200.0, dPhi, 80.0, 50.0)) == ToolStatus::Ok);
        INFO("转 30° 后角度 " << res(tab, "angle") << "，半轴 " << res(tab, "radius1") << " / " << res(tab, "radius2"));
        CHECK(res(tab, "angle") == doctest::Approx(30.0).epsilon(0.02));
        // 转过之后外接框不再等于半轴，反推不出精确真值；改判「与标称值相差不超过一个栅格化半像素」——
        // 旋转是刚体、不改变尺寸，量到的半轴只应当被栅格化本身扰动，不应当被角度带偏
        CHECK(std::abs(res(tab, "radius1") - 80.0) < 0.7);
        CHECK(std::abs(res(tab, "radius2") - 50.0) < 0.7);
    }
}

// ============================================================================
// ② 圆度比的判别力 —— 本节点相对找圆的全部价值
// ============================================================================
// 20260913 ZJH 现场的真问题是「尺寸还在公差里，但零件不圆了」（冲压回弹、注塑收缩、镜片装夹变形）。
// 用找圆量直径判不出来——椭圆的直径沿不同方向各不相同，量到哪个全看扇区怎么落。
// 这一组用同一个节点、同一组参数量两个零件：长短半轴 80/76（椭圆度 5%）与正圆 78，
// 两者的**平均直径几乎一样**（156 vs 156），只有圆度比分得开（0.95 vs 1.00）。
// 判定给「圆度比下限 0.98」，椭圆判 NG、正圆判 OK。
TEST_CASE("找椭圆 ②: 圆度比判得出 5% 的椭圆度，而平均直径分不出") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadEllipseTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;

    ParamSet ps = baseParams(0.0, 78.0, 78.0);   // 期望圆：两个半轴都给 78，两种零件共用同一组参数
    ps.set("ratioMin", 0.98);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());

    // 零件 A：长短半轴 80 / 76（椭圆度 5%）
    REQUIRE(runTool(pTool.get(), tab, ellipseImage(200.0, 200.0, 0.0, 80.0, 76.0)) == ToolStatus::Ok);
    const double dRatioOval = res(tab, "ratio");
    const double dMeanDiaOval = res(tab, "radius1") + res(tab, "radius2");   // 长短直径的平均 = r1+r2
    INFO("椭圆件：圆度比 " << dRatioOval << "，平均直径 " << dMeanDiaOval);
    CHECK(dRatioOval == doctest::Approx(76.0 / 80.0).epsilon(0.02));
    CHECK_FALSE(tab.scalar("椭圆.ok")[0].toBool());
    const QVector<CheckItem> itOval = checkItemsFromList(tab.scalar("椭圆.items"));
    REQUIRE(itOval.size() == 3);
    CHECK(itOval[2].strName == "圆度比");
    CHECK_FALSE(itOval[2].bOk);

    // 零件 B：正圆 78
    REQUIRE(runTool(pTool.get(), tab, ellipseImage(200.0, 200.0, 0.0, 78.0, 78.0)) == ToolStatus::Ok);
    const double dRatioRound = res(tab, "ratio");
    const double dMeanDiaRound = res(tab, "radius1") + res(tab, "radius2");
    INFO("正圆件：圆度比 " << dRatioRound << "，平均直径 " << dMeanDiaRound);
    CHECK(dRatioRound == doctest::Approx(1.0).epsilon(0.01));
    CHECK(tab.scalar("椭圆.ok")[0].toBool());

    // **判据的要害**：平均直径几乎分不开，圆度比差了 0.04 以上
    INFO("平均直径差 " << std::abs(dMeanDiaOval - dMeanDiaRound) << " px，圆度比差 " << (dRatioRound - dRatioOval));
    CHECK(std::abs(dMeanDiaOval - dMeanDiaRound) < 1.0);
    CHECK(dRatioRound - dRatioOval > 0.03);
}

// ============================================================================
// ③ 基准、参数校验、往返
// ============================================================================
TEST_CASE("找椭圆 ③: 跟随基准 / 参数校验 / JSON 往返") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadEllipseTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;

    SUBCASE("跟随基准平移：图与基准同时挪，读数不变；不接基准则拟合失败") {
        REQUIRE(pTool->applyParams(baseParams(), &strErr));
        REQUIRE(runTool(pTool.get(), tab, ellipseImage(200.0, 200.0, 0.0, 80.0, 50.0)) == ToolStatus::Ok);
        const double dR1Ref = res(tab, "radius1");

        HHomMat2D hoShift; hoShift.HomMat2dIdentity();
        hoShift = hoShift.HomMat2dTranslate(70.0, -60.0);
        const HImage imgMoved = ellipseImage(270.0, 140.0, 0.0, 80.0, 50.0);
        const EllipseTruth trMoved = truthOfAxisAligned(ellipseRegion(270.0, 140.0, 0.0, 80.0, 50.0));
        REQUIRE(runTool(pTool.get(), tab, imgMoved, hoShift) == ToolStatus::Ok);
        INFO("接基准后心 (" << res(tab, "row") << ", " << res(tab, "col") << ")，真值 ("
             << trMoved.dRow << ", " << trMoved.dCol << ")");
        CHECK(std::abs(res(tab, "row") - trMoved.dRow) < 0.1);
        CHECK(std::abs(res(tab, "col") - trMoved.dCol) < 0.1);
        CHECK(res(tab, "radius1") == doctest::Approx(dR1Ref).epsilon(0.01));

        // 20260913 ZJH 分辨力自证：同一张挪过的图不接基准。期望椭圆还在 (200,200)，
        // 扇区落在背景上 ⇒ 拟合失败给 NaN（或大幅偏离）。没有这一条，上面那个「心落在 (270,140)」
        // 也可能只是因为算子压根没用期望位置、而是全图找了一遍
        REQUIRE(runTool(pTool.get(), tab, imgMoved, identity()) == ToolStatus::Ok);
        const double dRowNoBase = res(tab, "row");
        const double dDev = std::isnan(dRowNoBase) ? 1e9
                               : std::hypot(dRowNoBase - trMoved.dRow, res(tab, "col") - trMoved.dCol);
        INFO("不接基准时心偏差 " << dDev << " px（NaN 记作 1e9）");
        CHECK(dDev > 5.0);
    }

    SUBCASE("参数校验：越界一律拒绝，拒绝时一个字都没改") {
        REQUIRE(pTool->applyParams(baseParams(), &strErr));
        REQUIRE(runTool(pTool.get(), tab, ellipseImage(200.0, 200.0, 0.0, 80.0, 50.0)) == ToolStatus::Ok);
        const double dBefore = res(tab, "radius1");

        {   // sigma > 0.5×量测半长
            ParamSet ps = baseParams(); ps.set("measureLength1", 10.0); ps.set("sigma", 6.0);
            QString e; CHECK_FALSE(pTool->applyParams(ps, &e)); CHECK(e.contains(QStringLiteral("sigma")));
        }
        {   // 长半轴 < 短半轴：HALCON 不报错但拟合角度会差 90°，必须在参数层拦
            ParamSet ps = baseParams(0.0, 50.0, 80.0);
            QString e; CHECK_FALSE(pTool->applyParams(ps, &e)); CHECK(e.contains(QStringLiteral("90")));
        }
        {   // 半轴非正
            ParamSet ps = baseParams(0.0, 80.0, 0.0);
            QString e; CHECK_FALSE(pTool->applyParams(ps, &e)); CHECK(e.contains(QStringLiteral("为正")));
        }
        REQUIRE(runTool(pTool.get(), tab, ellipseImage(200.0, 200.0, 0.0, 80.0, 50.0)) == ToolStatus::Ok);
        CHECK(res(tab, "radius1") == doctest::Approx(dBefore));
    }

    SUBCASE("上游缺图判 BadInput；JSON 往返不丢参数") {
        ParamSet ps = baseParams(0.3, 77.5, 44.25);
        ps.set("numMeasures", 55);
        ps.set("interpolation", QStringLiteral("bicubic"));
        ps.set("ratioMin", 0.9);
        REQUIRE(pTool->applyParams(ps, &strErr));

        ResultTable empty;
        RunContext rc; rc.pTable = &empty;
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("椭圆");
        CHECK(pTool->run(ctx) == ToolStatus::BadInput);
        CHECK_FALSE(ctx.strError.isEmpty());

        QJsonObject o; pTool->save(o);
        std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("FindEllipse"));
        REQUIRE(pOther);
        pOther->load(o);
        QJsonObject o2; pOther->save(o2);
        CHECK(o == o2);
        CHECK(o.value(QStringLiteral("numMeasures")).toInt() == 55);
        CHECK(o.value(QStringLiteral("ratioMin")).toDouble() == doctest::Approx(0.9));
        CHECK(o.value(QStringLiteral("ellipseRoi")).toObject().value(QStringLiteral("len1")).toDouble() == doctest::Approx(77.5));
    }
}
