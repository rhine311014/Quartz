// 20260913 ZJH M6b 找顶点（A-11）。三组用例：
//   ① 轴对齐矩形的左上角：真值精确可算（区域含行 100、亚像素边落在 99.5），
//      顶点必须落在 (99.5, 99.5)、夹角 90°。这一条钉住「两边求交」这条路的**亚像素精度**——
//      两条线各由几十个亚像素边点拟合，交点的精度比任何灰度角点响应高一个量级。
//   ② **有向夹角 0–180° 的判别力**：造一个 120° 的钝角楔形。若按「两条无向直线的夹角」算
//      （那个恒在 [0,90]），120° 会被折成 60°——与一个真正的 60° 锐角**完全无法区分**。
//      用例同时量 120° 的钝角与 60° 的锐角，要求两者读数分得开。这是选有向夹角的全部理由。
//   ③ 跟随基准（旋转，带不接基准的自证）、单边量不到时的降级、参数校验与 JSON 往返。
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
constexpr double kDegToRad = kPi / 180.0;

std::unique_ptr<ITool> loadCornerTool(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("FindCorner"));
}
HHomMat2D identity() { HHomMat2D m; m.HomMat2dIdentity(); return m; }
// 20260913 ZJH 亮矩形（行 100–300、列 100–260）。区域含首尾两行/列，所以亚像素边落在
// 99.5 / 300.5 / 99.5 / 260.5，左上角的真值精确是 (99.5, 99.5)
HImage cornerImage() {
    HImage img; img.GenImageConst("byte", 400, 400); img = img.ScaleImage(0.0, 40.0);
    HRegion r; r.GenRectangle1(100.0, 100.0, 300.0, 260.0);
    return img.PaintRegion(r, 220.0, "fill");
}
// 20260913 ZJH 顶点在 C、两条边各自沿给定方向伸出去的楔形（填充三角形）。
// dDeg 是两条边的**有向夹角**：边 1 沿 +列，边 2 在它逆时针 dDeg 处
HImage wedgeImage(double dCr, double dCc, double dDeg, double dLen = 250.0) {
    HImage img; img.GenImageConst("byte", 400, 400); img = img.ScaleImage(0.0, 40.0);
    const double t = dDeg * kDegToRad;
    HTuple htRows, htCols;
    htRows.Append(dCr);                          htCols.Append(dCc);                          // 顶点
    htRows.Append(dCr);                          htCols.Append(dCc + dLen);                   // 边 1 末端（沿 +列）
    htRows.Append(dCr - dLen * std::sin(t));     htCols.Append(dCc + dLen * std::cos(t));      // 边 2 末端
    HRegion w; w.GenRegionPolygonFilled(htRows, htCols);
    return img.PaintRegion(w, 220.0, "fill");
}
ToolStatus runTool(ITool* pTool, ResultTable& table, const HImage& img, const HHomMat2D& hoBase = identity()) {
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("顶点");
    ctx.hoBase = hoBase;
    return pTool->run(ctx);
}
double res(const ResultTable& t, const char* szField) {
    return t.scalar(QStringLiteral("顶点.") + QLatin1String(szField))[0].toDouble();
}
QVariantMap roiMap(double dRow, double dCol, double dPhi, double dLen1, double dLen2) {
    return QVariantMap{{"row", dRow}, {"col", dCol}, {"phi", dPhi}, {"len1", dLen1}, {"len2", dLen2}};
}
// 矩形左上角用的两个框：A 沿上边（水平）、B 沿左边（竖直），各自摆在顶点的一侧
ParamSet rectCornerParams() {
    ParamSet ps;
    ps.set("roiA", roiMap(99.5, 180.0, 0.0, 60.0, 20.0));
    ps.set("roiB", roiMap(200.0, 99.5, kPi / 2.0, 60.0, 20.0));
    ps.set("measureWidth", 5.0);
    ps.set("numMeasures", 30);
    return ps;
}
}   // namespace

// ============================================================================
// ① 轴对齐矩形的左上角：亚像素真值
// ============================================================================
TEST_CASE("找顶点 ①: 矩形左上角落在 (99.5, 99.5)，夹角 90°") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadCornerTool(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "FindCorner");
    CHECK(pTool->displayName() == "找顶点");
    CHECK(pTool->category() == "测量");
    QString strErr;
    ResultTable tab;
    REQUIRE_MESSAGE(pTool->applyParams(rectCornerParams(), &strErr), strErr.toStdString());
    REQUIRE(runTool(pTool.get(), tab, cornerImage()) == ToolStatus::Ok);

    INFO("顶点 (" << res(tab, "row") << ", " << res(tab, "col") << ")，夹角 " << res(tab, "angle")
         << "，两边角度 " << res(tab, "angle1") << " / " << res(tab, "angle2"));
    // 亚像素：两条线各由 30 个边点拟合，交点应当落在真值 0.1 px 以内
    CHECK(std::abs(res(tab, "row") - 99.5) < 0.1);
    CHECK(std::abs(res(tab, "col") - 99.5) < 0.1);
    CHECK(res(tab, "angle") == doctest::Approx(90.0).epsilon(0.003));
    CHECK(std::abs(res(tab, "angle1")) < 0.3);                 // 上边水平 ⇒ 0°
    CHECK(std::abs(std::abs(res(tab, "angle2")) - 90.0) < 0.3); // 左边竖直 ⇒ ±90°（无向直线，两者等价）

    // 叠加：两条拟合线段 + 顶点十字（两条）+ 两个搜索框
    const QVector<OverlayItem> ov = overlaysFromList(tab.scalar("顶点.overlay"));
    CHECK(ov.size() == 6);
    CHECK(ov[ov.size() - 1].kind == OverlayKind::Rect);
    CHECK(ov[ov.size() - 2].kind == OverlayKind::Rect);

    SUBCASE("夹角容差判定：90° 的直角过，参考角改成 80° 则不过") {
        ParamSet ps = rectCornerParams();
        ps.set("angleRef", 90.0); ps.set("angleTol", 0.5);
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(runTool(pTool.get(), tab, cornerImage()) == ToolStatus::Ok);
        CHECK(tab.scalar("顶点.ok")[0].toBool());
        const QVector<CheckItem> items = checkItemsFromList(tab.scalar("顶点.items"));
        REQUIRE(items.size() == 1);
        CHECK(items[0].strName == "夹角");
        // 检查项填的是**角差**（偏离参考角多少度），不是绝对夹角
        CHECK(items[0].dValue < 0.5);
        CHECK(items[0].dMin == doctest::Approx(0.0));

        ps.set("angleRef", 80.0);
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(runTool(pTool.get(), tab, cornerImage()) == ToolStatus::Ok);
        CHECK_FALSE(tab.scalar("顶点.ok")[0].toBool());
        CHECK(checkItemsFromList(tab.scalar("顶点.items"))[0].dValue == doctest::Approx(10.0).epsilon(0.01));
    }
}

// ============================================================================
// ② 有向夹角 0–180°：钝角与锐角必须分得开
// ============================================================================
// 20260913 ZJH 这一条专照「夹角该怎么定义」。若按两条**无向直线**的夹角算（那个恒在 [0,90]），
// 120° 的钝角会被折成 60°，与一个真正的 60° 锐角读数完全相同——顶点判定就废了：
// 一个被压扁的角和一个被撑开的角会判成同一个结果。本节点取的是**从顶点出发的两条射线**
// 的夹角（每条边取离顶点远的那个端点），值域 0–180，两者分得开。
TEST_CASE("找顶点 ②: 120° 钝角与 60° 锐角分得开（无向直线夹角会把它们折成同一个数）") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadCornerTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;

    // 顶点在 (250, 100)：边 1 沿 +列（phi=0），边 2 在它逆时针 dDeg 处（phi = dDeg）
    auto measureWedge = [&](double dDeg) {
        const double dCr = 250.0, dCc = 100.0;
        const double t = dDeg * kDegToRad;
        ParamSet ps;
        // 两个框各摆在离顶点 80 px 处、贴着各自那条边
        ps.set("roiA", roiMap(dCr, dCc + 80.0, 0.0, 45.0, 18.0));
        ps.set("roiB", roiMap(dCr - 80.0 * std::sin(t), dCc + 80.0 * std::cos(t), t, 45.0, 18.0));
        ps.set("measureWidth", 4.0);
        ps.set("numMeasures", 30);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        REQUIRE(runTool(pTool.get(), tab, wedgeImage(dCr, dCc, dDeg)) == ToolStatus::Ok);
        return res(tab, "angle");
    };

    const double dObtuse = measureWedge(120.0);
    INFO("120° 楔形量到 " << dObtuse);
    CHECK(dObtuse == doctest::Approx(120.0).epsilon(0.02));
    const double dAcute = measureWedge(60.0);
    INFO("60° 楔形量到 " << dAcute);
    CHECK(dAcute == doctest::Approx(60.0).epsilon(0.02));
    // **判据的要害**：两者相差约 60°。按无向直线夹角算的话两个读数会几乎相等
    INFO("钝角与锐角读数相差 " << std::abs(dObtuse - dAcute) << "°");
    CHECK(std::abs(dObtuse - dAcute) > 50.0);
}

// ============================================================================
// ③ 基准、降级、参数校验、往返
// ============================================================================
TEST_CASE("找顶点 ③: 跟随基准 / 单边量不到时降级 / 参数校验 / JSON 往返") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadCornerTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;

    // 20260913 ZJH 写这条时先用「只转 15°」做对照，结果**不接基准也量对了**（偏差 0.23 px）。
    // 查清了，不是算子漏跟基准，而是这条对照本身没有分辨力：
    // **两线求交对「在边的哪一段上量」不敏感**——只要两个框各自还罩在各自那条边上，
    // 拟合出的是同一条无限长直线，交点当然还是同一个点。转 15° 时框恰好仍罩得住转过去的边，
    // 所以对照组也对。这是本节点的一条真实性质（值得记下来：示教时框摆在边的哪一段无所谓，
    // 罩得住就行），但拿它当对照就是自欺。
    // 改法：基准里加一段平移，把边挪出框的覆盖范围，对照组这才真的量不到
    SUBCASE("跟随基准（转 15° + 平移）：顶点跟着走；不接基准则整个量不到") {
        REQUIRE(pTool->applyParams(rectCornerParams(), &strErr));
        const double dRot = 15.0 * kDegToRad;
        HHomMat2D hoBase; hoBase.HomMat2dIdentity();
        hoBase = hoBase.HomMat2dRotate(dRot, 200.0, 200.0);
        hoBase = hoBase.HomMat2dTranslate(50.0, 30.0);   // HALCON 的 (Tx, Ty) = (行, 列)
        const HImage imgMoved = cornerImage().AffineTransImage(hoBase, HString("bilinear"), HString("false"));
        // 真值：参考图里的顶点 (99.5, 99.5) 过同一个矩阵
        //（affine_trans_image 与 transformBasePoint 同属像素口径，不需要 ±0.5 换算）
        const BasePoint ptTruth = transformBasePoint(hoBase, 99.5, 99.5);

        REQUIRE(runTool(pTool.get(), tab, imgMoved, hoBase) == ToolStatus::Ok);
        const double dDev = std::hypot(res(tab, "row") - ptTruth.dRow, res(tab, "col") - ptTruth.dCol);
        INFO("接基准：顶点 (" << res(tab, "row") << ", " << res(tab, "col") << ")，真值 ("
             << ptTruth.dRow << ", " << ptTruth.dCol << ")，偏差 " << dDev << " px");
        CHECK(dDev < 0.5);
        CHECK(res(tab, "angle") == doctest::Approx(90.0).epsilon(0.005));

        // 分辨力自证：不接基准，两个框还在原处，零件已经转走又挪走 ⇒ 框里全是背景，一条边都拟合不出
        REQUIRE(runTool(pTool.get(), tab, imgMoved, identity()) == ToolStatus::Ok);
        INFO("不接基准时顶点 (" << res(tab, "row") << ", " << res(tab, "col") << ")，应为 NaN");
        CHECK(std::isnan(res(tab, "row")));
        CHECK(std::isnan(res(tab, "angle")));
    }

    SUBCASE("一条边量不到：不是故障，顶点给 NaN 但另一条边的角度仍然留着") {
        ParamSet ps = rectCornerParams();
        // 把边 2 的框挪到纯背景上（右下角外侧），那里一条边都没有
        ps.set("roiB", roiMap(370.0, 370.0, kPi / 2.0, 20.0, 15.0));
        REQUIRE(pTool->applyParams(ps, &strErr));
        RunContext rc; rc.pTable = &tab;
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("顶点");
        tab.setImage(QStringLiteral("图像源"), QStringLiteral("image"), cornerImage());
        CHECK(pTool->run(ctx) == ToolStatus::Ok);   // 业务 NG，不是 Failed
        CHECK_FALSE(ctx.strError.isEmpty());
        CHECK(std::isnan(res(tab, "row")));
        CHECK(std::isnan(res(tab, "angle")));
        CHECK_FALSE(tab.scalar("顶点.ok")[0].toBool());
        // 边 1 仍然量到了：现场靠这个判断是哪一侧丢了
        CHECK_FALSE(std::isnan(res(tab, "angle1")));
        CHECK(std::isnan(res(tab, "angle2")));
    }

    SUBCASE("参数校验：越界一律拒绝，拒绝时一个字都没改") {
        REQUIRE(pTool->applyParams(rectCornerParams(), &strErr));
        REQUIRE(runTool(pTool.get(), tab, cornerImage()) == ToolStatus::Ok);
        const double dBefore = res(tab, "angle");

        {   // sigma > 0.5×ROI 短轴（注意是短轴不是长轴：metrology 线对象的 MeasureLength1 是垂直搜索半长）
            ParamSet ps = rectCornerParams();
            ps.set("roiA", roiMap(99.5, 180.0, 0.0, 60.0, 4.0));
            ps.set("sigma", 6.0);
            QString e; CHECK_FALSE(pTool->applyParams(ps, &e)); CHECK(e.contains(QStringLiteral("sigma")));
        }
        {   // 20260913 ZJH 两个框摆平行：平行的边没有交点，本节点每帧都会给 NaN。
            // 这几乎必然是把两个框摆到了同一条边上——在参数层直接说破，比让现场对着满屏 NaN 猜要好
            ParamSet ps = rectCornerParams();
            ps.set("roiB", roiMap(300.5, 180.0, 0.0, 60.0, 20.0));   // 也是水平，与边 1 平行
            QString e; CHECK_FALSE(pTool->applyParams(ps, &e)); CHECK(e.contains(QStringLiteral("平行")));
        }
        {   // 半长非正
            ParamSet ps = rectCornerParams();
            ps.set("roiA", roiMap(99.5, 180.0, 0.0, 60.0, 0.0));
            QString e; CHECK_FALSE(pTool->applyParams(ps, &e));
        }
        REQUIRE(runTool(pTool.get(), tab, cornerImage()) == ToolStatus::Ok);
        CHECK(res(tab, "angle") == doctest::Approx(dBefore));
    }

    SUBCASE("上游缺图判 BadInput；JSON 往返不丢参数") {
        ParamSet ps = rectCornerParams();
        ps.set("angleRef", 120.0);
        ps.set("angleTol", 3.5);
        ps.set("numMeasures", 25);
        REQUIRE(pTool->applyParams(ps, &strErr));

        ResultTable empty;
        RunContext rc; rc.pTable = &empty;
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("顶点");
        CHECK(pTool->run(ctx) == ToolStatus::BadInput);

        QJsonObject o; pTool->save(o);
        std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("FindCorner"));
        REQUIRE(pOther);
        pOther->load(o);
        QJsonObject o2; pOther->save(o2);
        CHECK(o == o2);
        CHECK(o.value(QStringLiteral("angleRef")).toDouble() == doctest::Approx(120.0));
        CHECK(o.value(QStringLiteral("angleTol")).toDouble() == doctest::Approx(3.5));
        CHECK(o.value(QStringLiteral("roiA")).toObject().value(QStringLiteral("len1")).toDouble() == doctest::Approx(60.0));
    }
}
