// 20261021 ZJH Q16a-P3（设计 R3）：点集拟合——已知圆 / 直线上的点（经结果表喂 rows / cols）拟合回真值；鲁棒法剔离群点；
// 点不够是业务 NG；上游缺字段 / 不等长是接线错误；NaN 点跳过；判定；往返；接斑点的端到端（8 个孔 → 孔位分布圆）
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"   // 20261021 ZJH Q16a 评审 B §2：叠加颜色随判定
#include "JudgeMath.h"   // 20261021 ZJH Q16a 评审 B-I1：改限按键名找参数
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>
#include <limits>
#include <memory>

using namespace quartz::vision;
using namespace quartz::abi;

namespace {
constexpr double kPi = 3.14159265358979323846;

std::unique_ptr<ITool> loadTool(ToolRegistry& registry, const char* szType) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QString::fromLatin1(szType));
}

// 20261021 ZJH 圆上 n 个等分点（行列交替 ±dNoise 的扰动，对称、不偏圆心）
void circlePoints(double dRow, double dCol, double dR, int n, double dNoise, QVariantList* pRows, QVariantList* pCols) {
    for (int i = 0; i < n; ++i) {
        const double a = 2.0 * kPi * i / n;                 // 20261021 ZJH 第 i 个点的角度
        const double e = (i % 2 == 0 ? dNoise : -dNoise);    // 20261021 ZJH 径向扰动（交替）
        *pRows << dRow + (dR + e) * std::sin(a);
        *pCols << dCol + (dR + e) * std::cos(a);
    }
}

// 20261021 ZJH 跑一次：上游「斑点」写 rows / cols，本节点「点集拟合」
ToolStatus runFit(ITool& tool, ResultTable& table, const QVariantList& rows, const QVariantList& cols, QString* pErr = nullptr) {
    table.setScalar(QStringLiteral("斑点"), QStringLiteral("rows"), rows);
    table.setScalar(QStringLiteral("斑点"), QStringLiteral("cols"), cols);
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("点集拟合");
    const ToolStatus st = tool.run(ctx);
    if (pErr) *pErr = ctx.strError;
    return st;
}

double at0(const ResultTable& table, const char* szKey) {
    const QVariantList lst = table.scalar(QString::fromUtf8(szKey));
    return lst.isEmpty() ? std::numeric_limits<double>::quiet_NaN() : lst[0].toDouble();
}
}

TEST_CASE("Q16a-P3 fit points: the plugin loads and declares circle and line outputs named like find-circle and fit-line") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, "FitPoints");
    REQUIRE(pTool);
    CHECK(pTool->displayName() == QStringLiteral("点集拟合"));
    CHECK(pTool->category() == QStringLiteral("测量"));
    QStringList lstNames;
    for (const FieldDesc& fd : pTool->outputFields()) lstNames << fd.strName;
    for (const char* sz : {"row", "col", "radius", "diameter", "row1", "col1", "row2", "col2", "phi", "length", "rms", "maxDist", "count", "inliers", "ok", "items", "overlay"}) {
        INFO(sz);
        CHECK(lstNames.contains(QString::fromLatin1(sz)));
    }
}

TEST_CASE("Q16a-P3 fit points: points on a known circle fit back, robust methods drop outliers, NaN points are skipped") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, "FitPoints");
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("pointsFrom", QStringLiteral("斑点"));
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    {   // 20261021 ZJH 12 个点、±0.08 的交替扰动：圆心半径误差 < 0.05 px
        QVariantList rows, cols;
        circlePoints(100.0, 120.0, 40.0, 12, 0.08, &rows, &cols);
        ResultTable table;
        REQUIRE(runFit(*pTool, table, rows, cols) == ToolStatus::Ok);
        CHECK(std::abs(at0(table, "点集拟合.row") - 100.0) < 0.05);
        CHECK(std::abs(at0(table, "点集拟合.col") - 120.0) < 0.05);
        CHECK(std::abs(at0(table, "点集拟合.radius") - 40.0) < 0.05);
        CHECK(at0(table, "点集拟合.diameter") == doctest::Approx(2.0 * at0(table, "点集拟合.radius")));
        CHECK(at0(table, "点集拟合.rms") == doctest::Approx(0.08).epsilon(0.05));   // 20261021 ZJH 去均值后的均方根 = 扰动幅度
        CHECK(at0(table, "点集拟合.count") == doctest::Approx(12.0));
        CHECK(at0(table, "点集拟合.inliers") == doctest::Approx(12.0));
        CHECK(table.scalar("点集拟合.ok")[0].toBool());
        CHECK(std::isnan(at0(table, "点集拟合.row1")));   // 20261021 ZJH 另一种形状的字段写 NaN
    }
    {   // 20261021 ZJH 两个离群点（半径 55）：几何法被拉偏，几何·Tukey 剔掉、半径回到 40 ± 0.2
        QVariantList rows, cols;
        circlePoints(100.0, 120.0, 40.0, 12, 0.0, &rows, &cols);
        rows << 100.0 + 55.0 * std::sin(0.3) << 100.0 + 55.0 * std::sin(2.0);
        cols << 120.0 + 55.0 * std::cos(0.3) << 120.0 + 55.0 * std::cos(2.0);
        ResultTable tGeo;
        REQUIRE(runFit(*pTool, tGeo, rows, cols) == ToolStatus::Ok);
        CHECK(std::abs(at0(tGeo, "点集拟合.radius") - 40.0) > 0.5);   // 20261021 ZJH 离群点确实有影响（用例本身有分辨力）
        ps.set("circleMethod", QStringLiteral("geotukey"));
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable tTukey;
        QString strWhyTukey;
        REQUIRE_MESSAGE(runFit(*pTool, tTukey, rows, cols, &strWhyTukey) == ToolStatus::Ok, strWhyTukey.toStdString());
        CHECK(std::abs(at0(tTukey, "点集拟合.radius") - 40.0) < 0.2);
        // 20261021 ZJH 评审 A-A4 / B-I2：残差只算内点——离群点不进 rms（几何法全是内点、rms 被拉大）；最大残差照算全部点
        CHECK(at0(tTukey, "点集拟合.inliers") == doctest::Approx(12.0));
        CHECK(at0(tTukey, "点集拟合.rms") < 0.05);
        CHECK(at0(tTukey, "点集拟合.maxDist") > 10.0);
        CHECK(at0(tGeo, "点集拟合.rms") > 1.0);
        ps.set("circleMethod", QStringLiteral("geometric"));
        REQUIRE(pTool->applyParams(ps, &strErr));
    }
    {   // 20261021 ZJH NaN 的点（上游这一个没量到）跳过
        QVariantList rows, cols;
        circlePoints(100.0, 120.0, 40.0, 12, 0.0, &rows, &cols);
        rows << std::numeric_limits<double>::quiet_NaN() << 7.0;
        cols << 5.0 << std::numeric_limits<double>::infinity();   // 20261021 ZJH NaN / Inf 都跳过（评审 A-A7）
        ResultTable table;
        REQUIRE(runFit(*pTool, table, rows, cols) == ToolStatus::Ok);
        CHECK(at0(table, "点集拟合.count") == doctest::Approx(12.0));
        CHECK(std::abs(at0(table, "点集拟合.radius") - 40.0) < 0.01);
    }
}

TEST_CASE("Q16a-P3 fit points: a line through scrambled points ends at the two extreme points with the fit-line angle convention") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, "FitPoints");
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("pointsFrom", QStringLiteral("斑点"));
    ps.set("shape", QStringLiteral("line"));
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    // 20261021 ZJH 行 = 50 + 0.5 × 列，列 10…110 每 20 一个、次序打乱
    const QVariantList cols{70.0, 10.0, 110.0, 30.0, 90.0, 50.0};
    QVariantList rows;
    for (const QVariant& c : cols) rows << 50.0 + 0.5 * c.toDouble();
    ResultTable table;
    REQUIRE(runFit(*pTool, table, rows, cols) == ToolStatus::Ok);
    CHECK(at0(table, "点集拟合.col1") == doctest::Approx(10.0).epsilon(1e-6));
    CHECK(at0(table, "点集拟合.row1") == doctest::Approx(55.0).epsilon(1e-6));
    CHECK(at0(table, "点集拟合.col2") == doctest::Approx(110.0).epsilon(1e-6));
    CHECK(at0(table, "点集拟合.row2") == doctest::Approx(105.0).epsilon(1e-6));
    CHECK(at0(table, "点集拟合.phi") == doctest::Approx(-26.565).epsilon(1e-3));   // 20261021 ZJH 行向下为正：往右下走是负角
    CHECK(at0(table, "点集拟合.length") == doctest::Approx(std::hypot(50.0, 100.0)).epsilon(1e-6));
    CHECK(at0(table, "点集拟合.rms") < 1e-6);
    CHECK(std::isnan(at0(table, "点集拟合.radius")));
    CHECK(checkItemsFromList(table.scalar("点集拟合.items")).size() == 2);   // 20261021 ZJH 直线：点数、残差 RMS（没有半径）
}

TEST_CASE("Q16a-P3 fit points: too few points is a business NG, missing or uneven upstream lists are wiring errors, limits judge, params round-trip") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, "FitPoints");
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("pointsFrom", QStringLiteral("斑点"));
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    {   // 20261021 ZJH 圆只有 2 个点：状态 Ok、不通过、「点数」那条不过、原因写明
        ResultTable table;
        QString strWhy;
        REQUIRE(runFit(*pTool, table, {10.0, 20.0}, {10.0, 20.0}, &strWhy) == ToolStatus::Ok);
        CHECK_FALSE(table.scalar("点集拟合.ok")[0].toBool());
        CHECK(strWhy.contains(QStringLiteral("点不够")));
        const QVector<CheckItem> items = checkItemsFromList(table.scalar("点集拟合.items"));
        REQUIRE(items.size() == 3);   // 20261021 ZJH 圆：点数、直径、残差 RMS
        CHECK_FALSE(items[0].bOk);
        CHECK(std::isnan(at0(table, "点集拟合.radius")));
    }
    {   // 20261021 ZJH 上游没有这个节点 / 不等长：接线错误
        ResultTable table;
        RunContext rc;
        rc.pTable = &table;
        ToolContext ctx(rc);
        ctx.strNode = QStringLiteral("点集拟合");
        CHECK(pTool->run(ctx) == ToolStatus::BadInput);
        CHECK(ctx.strError.contains(QStringLiteral("斑点.rows")));
        ResultTable t2;
        CHECK(runFit(*pTool, t2, {1.0, 2.0, 3.0}, {1.0, 2.0}) == ToolStatus::BadInput);
        ResultTable t3;
        CHECK(runFit(*pTool, t3, {1.0, QStringLiteral("x"), 3.0}, {1.0, 2.0, 3.0}) == ToolStatus::BadInput);   // 20261021 ZJH 字符串不当成 0
    }
    {   // 20261021 ZJH 判定：直径下限 82 判不过（评审 B-M7：判直径，同找圆）；点数范围 12–12 判过
        ps.set("diameterMin", 82.0);
        ps.set("countMin", 12.0);
        ps.set("countMax", 12.0);
        REQUIRE(pTool->applyParams(ps, &strErr));
        QVariantList rows, cols;
        circlePoints(100.0, 120.0, 40.0, 12, 0.0, &rows, &cols);
        ResultTable table;
        REQUIRE(runFit(*pTool, table, rows, cols) == ToolStatus::Ok);
        const QVector<CheckItem> items = checkItemsFromList(table.scalar("点集拟合.items"));
        REQUIRE(items.size() == 3);
        CHECK(items[0].bOk);
        CHECK_FALSE(items[1].bOk);
        CHECK(items[2].bOk);
        CHECK_FALSE(table.scalar("点集拟合.ok")[0].toBool());
    }
    {   // 20261021 ZJH 往返
        ps.set("shape", QStringLiteral("line"));
        ps.set("lineMethod", QStringLiteral("tukey"));
        REQUIRE(pTool->applyParams(ps, &strErr));
        QJsonObject o;
        pTool->save(o);
        CHECK(o.value(QStringLiteral("shape")).toString() == QStringLiteral("line"));
        CHECK(o.value(QStringLiteral("lineMethod")).toString() == QStringLiteral("tukey"));
        std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("FitPoints"));
        pOther->load(o);
        QJsonObject o2;
        pOther->save(o2);
        CHECK(o2 == o);
    }
}

TEST_CASE("Q16a-P3 fit points: blob centers of eight holes fit the pitch circle") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pBlob = loadTool(registry, "Blob");
    std::unique_ptr<ITool> pFit = registry.create(QStringLiteral("FitPoints"));
    REQUIRE(pBlob);
    REQUIRE(pFit);
    // 20261021 ZJH 亮底上 8 个暗孔（半径 5），均布在圆心 (100, 100)、半径 50 的圆上
    HalconCpp::HImage img;
    img.GenImageConst("byte", 200, 200);
    img = img.ScaleImage(0.0, 200.0);
    HalconCpp::HRegion holes;
    holes.GenEmptyRegion();
    for (int i = 0; i < 8; ++i) {
        HalconCpp::HRegion h;
        h.GenCircle(100.0 + 50.0 * std::sin(2.0 * kPi * i / 8), 100.0 + 50.0 * std::cos(2.0 * kPi * i / 8), 5.0);
        holes = holes.Union2(h);
    }
    ResultTable table;
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img.PaintRegion(holes, 20.0, "fill"));
    ParamSet psBlob;
    psBlob.set("shape", QStringLiteral("rect1"));
    psBlob.set("roiRect1", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 199.0}, {"c2", 199.0}});
    psBlob.set("grayMin", 0.0);
    psBlob.set("grayMax", 128.0);
    QString strErr;
    REQUIRE(pBlob->applyParams(psBlob, &strErr));
    RunContext rc;
    rc.pTable = &table;
    ToolContext cBlob(rc);
    cBlob.strNode = QStringLiteral("斑点");
    REQUIRE(pBlob->run(cBlob) == ToolStatus::Ok);
    REQUIRE(table.scalar(QStringLiteral("斑点.rows")).size() == 8);
    ParamSet psFit;
    psFit.set("pointsFrom", QStringLiteral("斑点"));
    psFit.set("countMin", 8.0);
    REQUIRE(pFit->applyParams(psFit, &strErr));
    ToolContext cFit(rc);
    cFit.strNode = QStringLiteral("点集拟合");
    REQUIRE(pFit->run(cFit) == ToolStatus::Ok);
    // 20261021 ZJH 容差 0.5 px：gen_circle 画的离散孔，斑点中心整体偏约 0.25 px（像素量化，八个孔同向），精度另由上面的合成点用例钉住
    CHECK(std::abs(at0(table, "点集拟合.radius") - 50.0) < 0.5);
    CHECK(std::abs(at0(table, "点集拟合.row") - 100.0) < 0.5);
    CHECK(std::abs(at0(table, "点集拟合.col") - 100.0) < 0.5);
    CHECK(table.scalar(QStringLiteral("点集拟合.ok"))[0].toBool());
}

TEST_CASE("Q16a review fit points: a two-point line passes by default, residual limits judge, degenerate sets are business NG, limit keys follow the source fields") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, "FitPoints");
    REQUIRE(pTool);
    QString strErr;
    {   // 20261021 ZJH 评审 B-I4：直线 2 个点、缺省参数——拟合、判过；内点不到 3 个，rms 不算（NaN、备注写原因）
        ParamSet ps;
        ps.set("pointsFrom", QStringLiteral("斑点"));
        ps.set("shape", QStringLiteral("line"));
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable table;
        REQUIRE(runFit(*pTool, table, {10.0, 20.0}, {10.0, 30.0}) == ToolStatus::Ok);
        CHECK(table.scalar("点集拟合.ok")[0].toBool());
        CHECK(std::isnan(at0(table, "点集拟合.rms")));
        const QVector<CheckItem> items = checkItemsFromList(table.scalar("点集拟合.items"));
        REQUIRE(items.size() == 2);
        CHECK(items[1].bOk);
        CHECK_FALSE(items[1].strNote.isEmpty());
        // 20261021 ZJH 点全重合：业务 NG（不让 HALCON 抛成设备故障）
        ResultTable t2;
        QString strWhy;
        REQUIRE(runFit(*pTool, t2, {5.0, 5.0, 5.0}, {7.0, 7.0, 7.0}, &strWhy) == ToolStatus::Ok);
        CHECK_FALSE(t2.scalar("点集拟合.ok")[0].toBool());
        CHECK(strWhy.contains(QStringLiteral("重合")));
    }
    {   // 20261021 ZJH 共线的点拟合圆：业务 NG、写原因
        ParamSet ps;
        ps.set("pointsFrom", QStringLiteral("斑点"));
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable table;
        QString strWhy;
        REQUIRE(runFit(*pTool, table, {10.0, 20.0, 30.0, 40.0}, {10.0, 20.0, 30.0, 40.0}, &strWhy) == ToolStatus::Ok);
        CHECK_FALSE(table.scalar("点集拟合.ok")[0].toBool());
        CHECK(strWhy.contains(QStringLiteral("直线")));
        CHECK(std::isnan(at0(table, "点集拟合.radius")));
    }
    {   // 20261021 ZJH 残差上限：±0.08 扰动的 rms ≈ 0.08，上限 0.05 判不过、0.1 判过
        ParamSet ps;
        ps.set("pointsFrom", QStringLiteral("斑点"));
        ps.set("rmsMax", 0.05);
        REQUIRE(pTool->applyParams(ps, &strErr));
        QVariantList rows, cols;
        circlePoints(100.0, 120.0, 40.0, 12, 0.08, &rows, &cols);
        ResultTable table;
        REQUIRE(runFit(*pTool, table, rows, cols) == ToolStatus::Ok);
        CHECK_FALSE(table.scalar("点集拟合.ok")[0].toBool());
        CHECK_FALSE(checkItemsFromList(table.scalar("点集拟合.items"))[2].bOk);
        ps.set("rmsMax", 0.1);
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable t2;
        REQUIRE(runFit(*pTool, t2, rows, cols) == ToolStatus::Ok);
        CHECK(t2.scalar("点集拟合.ok")[0].toBool());
    }
    {   // 20261021 ZJH 判的是直径不是半径：直径范围 79–81 判过（半径 40 落不进这个范围）
        ParamSet ps;
        ps.set("pointsFrom", QStringLiteral("斑点"));
        ps.set("diameterMin", 79.0);
        ps.set("diameterMax", 81.0);
        REQUIRE(pTool->applyParams(ps, &strErr));
        QVariantList rows, cols;
        circlePoints(100.0, 120.0, 40.0, 12, 0.0, &rows, &cols);
        ResultTable table;
        REQUIRE(runFit(*pTool, table, rows, cols) == ToolStatus::Ok);
        CHECK(table.scalar("点集拟合.ok")[0].toBool());
    }
    // 20261021 ZJH 评审 B-I1：「改限」按来源字段 + Min / Max 找到这几个判定键
    CHECK(quartz::ui::limitKeysFor(pTool->paramSpecs(), QStringLiteral("rms")).strMaxKey == QStringLiteral("rmsMax"));
    CHECK(quartz::ui::limitKeysFor(pTool->paramSpecs(), QStringLiteral("diameter")).strMinKey == QStringLiteral("diameterMin"));
    CHECK(quartz::ui::limitKeysFor(pTool->paramSpecs(), QStringLiteral("count")).strMaxKey == QStringLiteral("countMax"));
}

TEST_CASE("Q16a mutation fit points: rms removes the mean residual like find-circle (algebraic fit on alternating radii 10 / 14 gives exactly 2)") {
    // 20261021 ZJH 变异 F14 存活补的：对称噪声下残差均值本来就是 0，去不去均值看不出来。这里 8 个点半径 14 / 10 交替（对称、圆心不偏），
    // 代数拟合的半径偏离 12（按 r² 求均），残差均值不为 0——去均值后正好是 ±2（rms = 2），不去均值会多出均值的平方
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, "FitPoints");
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("pointsFrom", QStringLiteral("斑点"));
    ps.set("circleMethod", QStringLiteral("algebraic"));
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    QVariantList rows, cols;
    circlePoints(100.0, 120.0, 12.0, 8, 2.0, &rows, &cols);   // 20261021 ZJH 偶数点半径 14、奇数点半径 10
    ResultTable table;
    REQUIRE(runFit(*pTool, table, rows, cols) == ToolStatus::Ok);
    const double dR = at0(table, "点集拟合.radius");
    INFO("radius " << dR << " rms " << at0(table, "点集拟合.rms"));
    CHECK(std::abs(dR - 12.0) > 0.05);                           // 20261021 ZJH 代数拟合不落在 12：残差均值确实不为 0（前提）
    CHECK(at0(table, "点集拟合.rms") == doctest::Approx(2.0).epsilon(1e-6));
    CHECK(at0(table, "点集拟合.row") == doctest::Approx(100.0).epsilon(1e-9));
}

TEST_CASE("Q16a 评审 B §2 fit points: min points is honored, the diameter upper limit judges, robust line fit drops an outlier, huber pulls less than geometric, the fit overlay color follows ok") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, "FitPoints");
    REQUIRE(pTool);
    QString strErr;
    auto fnColors = [](const ResultTable& t, int* pOk, int* pNg) {   // 20261021 ZJH 叠加里拟合几何（非信息色）的绿 / 红条数
        *pOk = 0;
        *pNg = 0;
        for (const QVariant& v : t.scalar(QStringLiteral("点集拟合.overlay"))) {
            const int nColor = v.toMap().value(QStringLiteral("color")).toInt();
            if (nColor == static_cast<int>(OverlayColor::Ok)) ++*pOk;
            if (nColor == static_cast<int>(OverlayColor::Ng)) ++*pNg;
        }
    };
    {   // 20261021 ZJH ① 最少点数 5、只给 4 个圆上的点：点不够（业务 NG、说至少 5 个）；缺省 2（圆按 3 兜底）时 4 个点够
        ParamSet ps;
        ps.set("pointsFrom", QStringLiteral("斑点"));
        ps.set("minPoints", 5);
        REQUIRE(pTool->applyParams(ps, &strErr));
        QVariantList rows, cols;
        circlePoints(100.0, 120.0, 40.0, 4, 0.0, &rows, &cols);
        ResultTable table;
        QString strWhy;
        REQUIRE(runFit(*pTool, table, rows, cols, &strWhy) == ToolStatus::Ok);
        CHECK_FALSE(table.scalar("点集拟合.ok")[0].toBool());
        CHECK(strWhy.contains(QStringLiteral("至少 5")));
        ps.set("minPoints", 2);
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable table2;
        REQUIRE(runFit(*pTool, table2, rows, cols) == ToolStatus::Ok);
        CHECK(table2.scalar("点集拟合.ok")[0].toBool());
    }
    {   // 20261021 ZJH ② 直径上限 70（真直径 80）：判不过；拟合几何画红。放到 90 判过、画绿
        ParamSet ps;
        ps.set("pointsFrom", QStringLiteral("斑点"));
        ps.set("diameterMax", 70.0);
        REQUIRE(pTool->applyParams(ps, &strErr));
        QVariantList rows, cols;
        circlePoints(100.0, 120.0, 40.0, 12, 0.05, &rows, &cols);
        ResultTable table;
        REQUIRE(runFit(*pTool, table, rows, cols) == ToolStatus::Ok);
        CHECK_FALSE(table.scalar("点集拟合.ok")[0].toBool());
        int nOk = 0, nNg = 0;
        fnColors(table, &nOk, &nNg);
        CHECK(nNg >= 1);
        CHECK(nOk == 0);
        ps.set("diameterMax", 90.0);
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable table2;
        REQUIRE(runFit(*pTool, table2, rows, cols) == ToolStatus::Ok);
        CHECK(table2.scalar("点集拟合.ok")[0].toBool());
        fnColors(table2, &nOk, &nNg);
        CHECK(nOk >= 1);
        CHECK(nNg == 0);
    }
    {   // 20261021 ZJH ③ 直线 row = 50 + 0.5·col（11 个点）中间一个离群 +30：最小二乘被拉偏约 2.7 px，Tukey 剔掉、端点回到真线 0.3 px 内
        QVariantList rows, cols;
        for (int i = 0; i <= 10; ++i) {
            const double c = 10.0 * i;
            rows << 50.0 + 0.5 * c + (i == 5 ? 30.0 : (i % 2 == 0 ? 0.05 : -0.05));
            cols << c;
        }
        ParamSet ps;
        ps.set("pointsFrom", QStringLiteral("斑点"));
        ps.set("shape", QStringLiteral("line"));
        ps.set("lineMethod", QStringLiteral("tukey"));
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable table;
        REQUIRE(runFit(*pTool, table, rows, cols) == ToolStatus::Ok);
        const double dRow1 = at0(table, "点集拟合.row1"), dCol1 = at0(table, "点集拟合.col1");
        const double dRow2 = at0(table, "点集拟合.row2"), dCol2 = at0(table, "点集拟合.col2");
        INFO("tukey " << dRow1 << "," << dCol1 << " - " << dRow2 << "," << dCol2);
        CHECK(std::abs(dRow1 - (50.0 + 0.5 * dCol1)) < 0.3);
        CHECK(std::abs(dRow2 - (50.0 + 0.5 * dCol2)) < 0.3);
        CHECK(at0(table, "点集拟合.phi") == doctest::Approx(-26.565).epsilon(0.01));   // 20261021 ZJH atan2(−0.5, 1)
        CHECK(at0(table, "点集拟合.inliers") < 11.0);   // 20261021 ZJH 离群点不算内点（正负交替的合成噪声让 MAD 退化，内点个数本身不钉）
        ps.set("lineMethod", QStringLiteral("regression"));
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable table2;
        REQUIRE(runFit(*pTool, table2, rows, cols) == ToolStatus::Ok);
        const double dRow1R = at0(table2, "点集拟合.row1"), dCol1R = at0(table2, "点集拟合.col1");
        CHECK(std::abs(dRow1R - (50.0 + 0.5 * dCol1R)) > 1.0);   // 20261021 ZJH 用例有效：最小二乘确实被拉偏
    }
    {   // 20261021 ZJH ④ 圆上两个离群点（半径 55）：几何·Huber 比几何法离真半径近
        QVariantList rows, cols;
        circlePoints(100.0, 120.0, 40.0, 16, 0.05, &rows, &cols);
        rows[3] = 100.0 + 55.0 * std::sin(2.0 * kPi * 3 / 16);
        cols[3] = 120.0 + 55.0 * std::cos(2.0 * kPi * 3 / 16);
        rows[4] = 100.0 + 55.0 * std::sin(2.0 * kPi * 4 / 16);
        cols[4] = 120.0 + 55.0 * std::cos(2.0 * kPi * 4 / 16);
        double dErr[2] = {0.0, 0.0};
        int k = 0;
        for (const char* szMethod : {"geometric", "geohuber"}) {
            ParamSet ps;
            ps.set("pointsFrom", QStringLiteral("斑点"));
            ps.set("circleMethod", QString::fromLatin1(szMethod));
            REQUIRE(pTool->applyParams(ps, &strErr));
            ResultTable table;
            REQUIRE(runFit(*pTool, table, rows, cols) == ToolStatus::Ok);
            dErr[k++] = std::abs(at0(table, "点集拟合.radius") - 40.0);
        }
        INFO("geometric err " << dErr[0] << " geohuber err " << dErr[1]);
        CHECK(dErr[1] < dErr[0] * 0.5);
    }
}
