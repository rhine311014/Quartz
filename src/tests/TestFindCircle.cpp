// 20260903 ZJH 找圆：合成实心圆半径 40 → 直径 80；限值；随基准系平移；空图不通过
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>
using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;
namespace {
std::unique_ptr<ITool> loadFindCircle(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("FindCircle"));
}
HImage discImage(double dRow, double dCol) {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 30.0);
    HRegion disc; disc.GenCircle(dRow, dCol, 40.0);
    return img.PaintRegion(disc, 220.0, "fill");
}
}
TEST_CASE("找圆: 直径 80、限值判定、随基准系平移、空图不通过、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadFindCircle(registry);
    REQUIRE(pTool);
    CHECK(pTool->category() == "测量");
    ParamSet ps;
    ps.set("circleRoi", QVariantMap{{"row", 100.0}, {"col", 100.0}, {"radius", 42.0}});
    ps.set("diameterMin", 75.0); ps.set("diameterMax", 85.0);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    table.setImage("图像源", "image", discImage(100.0, 100.0));
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "找圆";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("找圆.diameter")[0].toDouble() == doctest::Approx(80.0).epsilon(0.03));
    CHECK(table.scalar("找圆.row")[0].toDouble() == doctest::Approx(100.0).epsilon(0.01));
    CHECK(table.scalar("找圆.col")[0].toDouble() == doctest::Approx(100.0).epsilon(0.01));
    CHECK(table.scalar("找圆.ok")[0].toBool());
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("找圆.items"));
    // 20260913 ZJH M6b / A-18：多了「圆度」一行，恒定挂出来（不判时上限显示"不限"）
    REQUIRE(items.size() == 2);
    CHECK(items[0].strName == "直径"); CHECK(items[0].bOk);
    CHECK(items[1].strName == "圆度");
    CHECK(items[1].bOk);                                       // 缺省不判 ⇒ 恒放行
    CHECK(CheckItem::unlimited(items[1].dMax));
    INFO("圆度 " << table.scalar("找圆.roundness")[0].toDouble() << " px");
    CHECK(table.scalar("找圆.roundness")[0].toDouble() < 1.5);   // 合成的正圆，只剩栅格化与亚像素抖动
    const QVector<OverlayItem> ov = overlaysFromList(table.scalar("找圆.overlay"));
    REQUIRE(ov.size() >= 2);                                               // 拟合圆 + 量测点折线
    CHECK(ov[0].kind == OverlayKind::Circle);
    CHECK(ov[0].dRadius == doctest::Approx(40.0).epsilon(0.03));
    ps.set("diameterMax", 78.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar("找圆.ok")[0].toBool());
    ps.set("diameterMax", 85.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    // 20260903 ZJH 基准系平移 (+20, +15)：圆也移过去，ROI 跟着走
    table.setImage("图像源", "image", discImage(120.0, 115.0));
    ctx.hoBase.HomMat2dIdentity();
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(20.0, 15.0);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("找圆.row")[0].toDouble() == doctest::Approx(120.0).epsilon(0.01));
    CHECK(table.scalar("找圆.diameter")[0].toDouble() == doctest::Approx(80.0).epsilon(0.03));
    // 20260903 ZJH 空图：拟合失败 → NaN、不通过、状态 Ok
    HImage flat; flat.GenImageConst("byte", 200, 200);
    table.setImage("图像源", "image", flat);
    ctx.hoBase.HomMat2dIdentity();
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("找圆.diameter")[0].toDouble()));
    CHECK_FALSE(table.scalar("找圆.ok")[0].toBool());
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("FindCircle");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}
// 20260910 ZJH T2 P1 Task4：sigma/distanceThreshold/randSeed 缺省值、applyParams 生效、
// sigma>0.5×measureLength1 校验拒绝、固定 randSeed 两次 run() 逐位可复现、JSON 往返
TEST_CASE("找圆 P1: sigma/distanceThreshold/randSeed 缺省与生效、sigma 校验、同 seed 逐位可复现、往返") {
    ToolRegistry registry; std::unique_ptr<ITool> pTool = loadFindCircle(registry); REQUIRE(pTool);
    const QVector<ParamSpec>& specs = pTool->paramSpecs();
    auto find = [&](const char* k) { for (const ParamSpec& s : specs) if (s.strKey == QLatin1String(k)) return &s; return static_cast<const ParamSpec*>(nullptr); };
    REQUIRE(find("sigma")); CHECK(find("sigma")->varDefault.toDouble() == doctest::Approx(1.0));
    REQUIRE(find("distanceThreshold")); CHECK(find("distanceThreshold")->varDefault.toDouble() == doctest::Approx(3.5));
    REQUIRE(find("randSeed")); CHECK(find("randSeed")->varDefault.toInt() == 42);
    ParamSet ps;
    // 20260910 ZJH ROI/半径与本文件第一条用例同一取值（row=100,col=100,radius=42 配 discImage(100,100)）：
    // 已验证过能稳定拟合出圆；measureLength1 不显式设置，走 specs() 缺省 20.0，与下面 sigma 校验用例的
    // "半长 20" 对上
    ps.set("circleRoi", QVariantMap{{"row", 100.0}, {"col", 100.0}, {"radius", 42.0}});
    ps.set("sigma", 2.0); ps.set("distanceThreshold", 2.0); ps.set("randSeed", 7);
    QString strErr; REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table; table.setImage("图像源", "image", discImage(100.0, 100.0));
    RunContext rc; rc.pTable = &table; ToolContext ctx(rc); ctx.strNode = "找圆";
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    const double dR1 = table.scalar("找圆.row")[0].toDouble(), dC1 = table.scalar("找圆.col")[0].toDouble();
    REQUIRE(!std::isnan(dR1));   // 20260910 ZJH 复现性断言的前提是真拟合成功：NaN==NaN 恒假，拟合失败会把"没拟合到"误判成"不可复现"
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("找圆.row")[0].toDouble() == dR1); CHECK(table.scalar("找圆.col")[0].toDouble() == dC1);   // 固定 seed：逐位一致
    // 20260910 ZJH sigma 必须落在 spec 范围 [0.4,20] 内才有意义：超出范围的值会先被 ParamSet::validate
    // 的通用 Double 钳制夹回 varMax=20（钳制不算拒绝），再落进这里的半长校验——用 40 会先被钳成 20，
    // 校验用的其实是钳完的 20 而不是字面的 40，测不出「输入的 sigma 本身超半长」这条真实路径；
    // 15 在范围内不会被钳，且 15 > 0.5×20=10，干净触发半长校验
    ps.set("sigma", 15.0);
    CHECK_FALSE(pTool->applyParams(ps, &strErr)); CHECK(strErr.contains("sigma"));
    ps.set("sigma", 2.0); REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o; pTool->save(o); CHECK(o.value("randSeed").toInt() == 7); CHECK(o.value("distanceThreshold").toDouble() == doctest::Approx(2.0));
    std::unique_ptr<ITool> pOther = registry.create("FindCircle"); pOther->load(o); QJsonObject o2; pOther->save(o2); CHECK(o2 == o);
}
