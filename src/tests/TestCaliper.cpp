// 20260903 ZJH 卡尺：合成竖条（列 80..119 亮）→ 沿列方向量宽 40；限值判定；跟基准系平移；量不到边 → NaN 不通过但状态 Ok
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
std::unique_ptr<ITool> loadCaliper(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("Caliper"));
}
HImage barImage(double dColShift = 0.0) {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 30.0);
    HRegion bar; bar.GenRectangle1(0.0, 80.0 + dColShift, 199.0, 119.0 + dColShift);
    return img.PaintRegion(bar, 220.0, "fill");
}
QVariantMap rect2(double row, double col, double phi, double len1, double len2) { return {{"row", row}, {"col", col}, {"phi", phi}, {"len1", len1}, {"len2", len2}}; }
}
TEST_CASE("卡尺: 量宽 40、限值判定、随基准系平移、量不到边 NaN、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadCaliper(registry);
    REQUIRE(pTool);
    CHECK(pTool->category() == "测量");
    ParamSet ps;
    ps.set("measureRoi", rect2(100, 100, 0.0, 60, 10));
    ps.set("min", 35.0); ps.set("max", 45.0);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    table.setImage("图像源", "image", barImage());
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "卡尺";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.value")[0].toDouble() == doctest::Approx(40.0).epsilon(0.03));
    CHECK(table.scalar("卡尺.edge1Col")[0].toDouble() == doctest::Approx(79.5).epsilon(0.02));
    CHECK(table.scalar("卡尺.edge2Col")[0].toDouble() == doctest::Approx(119.5).epsilon(0.02));
    CHECK(table.scalar("卡尺.ok")[0].toBool());
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("卡尺.items"));
    REQUIRE(items.size() == 1);
    CHECK(items[0].strName == "宽度"); CHECK(items[0].strUnit == "px"); CHECK(items[0].bOk);
    const QVector<OverlayItem> ov = overlaysFromList(table.scalar("卡尺.overlay"));
    CHECK(ov.size() == 3);                                                 // 量测矩形 + 两条边
    CHECK(ov[0].kind == OverlayKind::Rect);
    // 20260903 ZJH 上限收紧到 38：不通过但状态 Ok
    ps.set("max", 38.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar("卡尺.ok")[0].toBool());
    ps.set("max", 45.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    // 20260903 ZJH 基准系平移 (0, +30)：条也右移 30，ROI 跟着走仍量到 40
    table.setImage("图像源", "image", barImage(30.0));
    ctx.hoBase.HomMat2dIdentity();
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(0.0, 30.0);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.value")[0].toDouble() == doctest::Approx(40.0).epsilon(0.03));
    CHECK(table.scalar("卡尺.edge1Col")[0].toDouble() == doctest::Approx(109.5).epsilon(0.02));
    // 20260903 ZJH 均匀图：量不到边 → value NaN、ok=false、状态 Ok（业务结果不是故障）
    HImage flat; flat.GenImageConst("byte", 200, 200);
    table.setImage("图像源", "image", flat);
    ctx.hoBase.HomMat2dIdentity();
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("卡尺.value")[0].toDouble()));
    CHECK_FALSE(table.scalar("卡尺.ok")[0].toBool());
    CHECK(checkItemsFromList(table.scalar("卡尺.items")).size() == 1);
    // 20260904 ZJH 终审 I2：基准系把量测框整个推出图外（这里平移 +400 列，中心到 (100,500)，图只有 200 宽）。
    // 零件缺失/来料偏位/定位跑飞都是**业务情形**，不是设备故障：必须 value=NaN、ok=false、状态仍 Ok，
    // 报文说人话而不是 HALCON 的 #3022，并且照常把量测框画出来——现场要看得见框飞到哪去了。
    // 旧实现在这里撞 HALCON 异常，被 catch 记成 Failed（故障色 + notOk 统计串味）
    table.setImage("图像源", "image", barImage());
    ctx.hoBase.HomMat2dIdentity();
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(0.0, 400.0);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("卡尺.value")[0].toDouble()));
    CHECK_FALSE(table.scalar("卡尺.ok")[0].toBool());
    CHECK(ctx.strError.contains("超出图像"));
    CHECK_FALSE(ctx.strError.contains("3022"));                            // 现场看到的不该是 HALCON 错误码
    const QVector<OverlayItem> ovOut = overlaysFromList(table.scalar("卡尺.overlay"));
    REQUIRE(ovOut.size() == 1);                                            // 只剩量测框，没有边线
    CHECK(ovOut[0].kind == OverlayKind::Rect);
    CHECK(checkItemsFromList(table.scalar("卡尺.items")).size() == 1);      // 检查项在场性一致：NG 那一帧也有「宽度」这一行
    ctx.hoBase.HomMat2dIdentity();
    // 20260903 ZJH 没有输入图：BadInput
    ResultTable empty; rc.pTable = &empty;
    ToolContext ctx2(rc); ctx2.strNode = "卡尺";
    CHECK(pTool->run(ctx2) == ToolStatus::BadInput);
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("Caliper");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}
// 20260910 ZJH T2 P1 Task 3：单边模式（measure_pos）、插值、*_strongest 边极性、全部边对输出、sigma 上界校验。
// 判据全部落在真实 HALCON 行为上：合成竖条（列 80..119 亮）沿列方向量测，第一条边落在 79.5、末条落在 119.5，
// 量测框中心在列 100，所以单边模式的「有符号位置」分别是 −20.5 / +19.5；边对模式仍是宽 40，两套口径互相印证
TEST_CASE("卡尺 P1: 单边模式位置、插值、最强边对、全部边对输出、sigma 校验、往返") {
    ToolRegistry registry; std::unique_ptr<ITool> pTool = loadCaliper(registry); REQUIRE(pTool);
    // 20260910 ZJH 参数表：新键在表内且缺省正确——界面完全按 paramSpecs 渲染，缺省错了现场第一次打开就跑偏
    const QVector<ParamSpec>& specs = pTool->paramSpecs();
    auto find = [&](const char* k) { for (const ParamSpec& s : specs) if (s.strKey == QLatin1String(k)) return &s; return static_cast<const ParamSpec*>(nullptr); };
    REQUIRE(find("mode")); CHECK(find("mode")->varDefault.toString() == "pairs");
    REQUIRE(find("interpolation")); CHECK(find("interpolation")->varDefault.toString() == "nearest_neighbor");
    REQUIRE(find("edgeSelect")); CHECK(find("edgeSelect")->strDependKey == "mode");
    // 20260910 ZJH lstShowWhen 的实际类型是 QVariantList（见 abi/ParamSpec.h），不是 QStringList
    CHECK(find("edgeSelect")->lstShowWhen == QVariantList{QStringLiteral("pos")});
    REQUIRE(find("pairSelect")); CHECK(find("pairSelect")->lstShowWhen == QVariantList{QStringLiteral("pairs")});
    REQUIRE(find("transition")); CHECK(find("transition")->lstEnumValue.contains(QVariant(QStringLiteral("positive_strongest"))));
    ParamSet ps; ps.set("measureRoi", rect2(100, 100, 0.0, 60, 10)); ps.set("min", -30.0); ps.set("max", 50.0);
    QString strErr;
    ResultTable table; table.setImage("图像源", "image", barImage());
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "卡尺";
    // 20260910 ZJH 单边取首边：边在列 79.5，相对框中心（列 100）沿量测方向的有符号位置是 −20.5
    ps.set("mode", "pos"); ps.set("edgeSelect", "first");
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.value")[0].toDouble() == doctest::Approx(-20.5).epsilon(0.02));
    CHECK(table.scalar("卡尺.edge1Col")[0].toDouble() == doctest::Approx(79.5).epsilon(0.02));
    CHECK(table.scalar("卡尺.amplitude")[0].toDouble() > 100.0);
    CHECK(table.scalar("卡尺.ok")[0].toBool());
    REQUIRE(checkItemsFromList(table.scalar("卡尺.items")).size() == 1);
    CHECK(checkItemsFromList(table.scalar("卡尺.items"))[0].strName == "边位置");   // 单边模式量的不是宽度
    CHECK(overlaysFromList(table.scalar("卡尺.overlay")).size() == 2);              // 量测框 + 一条边线
    // 20260910 ZJH 取末边：列 119.5 → +19.5
    ps.set("edgeSelect", "last"); REQUIRE(pTool->applyParams(ps, &strErr)); REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.value")[0].toDouble() == doctest::Approx(19.5).epsilon(0.02));
    // 20260910 ZJH 取最强 + 只要亮→暗那一极性：候选只剩列 119.5 这一条，所以仍是 +19.5
    ps.set("edgeSelect", "strongest"); ps.set("transition", "negative"); REQUIRE(pTool->applyParams(ps, &strErr)); REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.value")[0].toDouble() == doctest::Approx(19.5).epsilon(0.02));
    // 20260910 ZJH 单边 + *_strongest：measure_pos 不认这三个取值，必须在 applyParams 就挡掉而不是等 HALCON 抛异常
    ps.set("transition", "positive_strongest");
    CHECK_FALSE(pTool->applyParams(ps, &strErr)); CHECK(strErr.contains("strongest"));
    // 20260910 ZJH 边对模式 + all_strongest：一条竖条只有一对边，宽 40；count/distances 是本波新增的「全部边对」输出
    ps.set("mode", "pairs"); ps.set("transition", "all_strongest"); ps.set("min", 35.0); ps.set("max", 45.0);
    REQUIRE(pTool->applyParams(ps, &strErr)); REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.value")[0].toDouble() == doctest::Approx(40.0).epsilon(0.03));
    CHECK(table.scalar("卡尺.count")[0].toInt() == 1);
    REQUIRE(table.scalar("卡尺.distances").size() == 1);
    CHECK(table.scalar("卡尺.distances")[0].toDouble() == doctest::Approx(40.0).epsilon(0.03));
    // 20260910 ZJH 换双线性插值：亚像素结果仍是 40（插值只影响取样，不该改变量到的宽度量级）
    ps.set("interpolation", "bilinear"); REQUIRE(pTool->applyParams(ps, &strErr)); REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.value")[0].toDouble() == doctest::Approx(40.0).epsilon(0.03));
    // 20260910 ZJH sigma 上界校验：HALCON gen_measure_rectangle2 要求 Sigma ≤ 0.5×Length1，超了一条边都量不到。
    // 注意 sigma 的 varMin/varMax 是 [0.4, 10]，ParamSet::validate 会先把越界值钳进区间，所以不能拿 40 去试
    // （40 会被钳成 10，而 10 ≤ 0.5×60 反倒合法）；用「半长 12 + sigma 8」这组区间内的合法数来触发跨键校验
    ps.set("measureRoi", rect2(100, 100, 0.0, 12, 10)); ps.set("sigma", 8.0);
    CHECK_FALSE(pTool->applyParams(ps, &strErr)); CHECK(strErr.contains("sigma"));
    ps.set("measureRoi", rect2(100, 100, 0.0, 60, 10)); ps.set("sigma", 1.0);
    // 20260910 ZJH 往返：三个新键都要进 JSON，load(save()) 后逐字节相等
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o; pTool->save(o); CHECK(o.value("mode").toString() == "pairs"); CHECK(o.value("interpolation").toString() == "bilinear");
    std::unique_ptr<ITool> pOther = registry.create("Caliper"); pOther->load(o); QJsonObject o2; pOther->save(o2); CHECK(o2 == o);
}
