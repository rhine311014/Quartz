// 20260903 ZJH 卡尺：合成竖条（列 80..119 亮）→ 沿列方向量宽 40；限值判定；跟基准系平移；量不到边 → NaN 不通过但状态 Ok
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "JudgeMath.h"   // 20261021 ZJH Q16a 评审 B-S1：改限按键名找参数
#include "Overlay.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include <limits>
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
// 20260910 ZJH 修复轮 1：两条竖条（底 30；条 A 列 60..79 灰 220、条 B 列 120..139 灰 90）。
// 沿列方向共四条边 59.5↑ / 79.5↓ / 119.5↑ / 139.5↓，极性交替、配成两对、两对**同宽 20**。
// 用来覆盖「全部边对输出」（count=2、distances 两项）与「两对同宽时 widest 取先出现的那一对」；
// 两条宽度故意取一样，才能确认 widest 挑中头一对是因为并列规则、不是因为它更宽
HImage twoBarImage() {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 30.0);
    HRegion barA; barA.GenRectangle1(0.0, 60.0, 199.0, 79.0);     // 跳变 190：强
    HRegion barB; barB.GenRectangle1(0.0, 120.0, 199.0, 139.0);   // 跳变 60：弱
    return img.PaintRegion(barA, 220.0, "fill").PaintRegion(barB, 90.0, "fill");
}
// 20260910 ZJH 修复轮 1：带「台阶」的亮条 —— 底 30；列 60..79 灰 90（弱上升沿，跳变 60）、列 80..119 灰 220
// （强上升沿，跳变 130），列 119.5 处一条下降沿（跳变 190）。沿量测方向的边序列是 ↑ ↑ ↓，**头两条同极性**。
// measure_pairs 对「连续同极性的一串边」只取其中一条来配对：'all' 取先出现的（59.5 → 配出宽 60），
// '*_strongest' 取幅值最强的（79.5 → 配出宽 40）。同一张图两个 transition 量出两个宽度，
// 才真正把「_strongest 换掉了用哪条边」钉死，而不只是证明「参数被透传了」
HImage steppedBarImage() {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 30.0);
    HRegion step; step.GenRectangle1(0.0, 60.0, 199.0, 79.0);    // 台阶：30 → 90
    HRegion top;  top.GenRectangle1(0.0, 80.0, 199.0, 119.0);    // 顶面：90 → 220
    return img.PaintRegion(step, 90.0, "fill").PaintRegion(top, 220.0, "fill");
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
    // 20260912 ZJH A2-T3：插值缺省由 nearest_neighbor 改成 bilinear（用户 09-12「全做」批准的行为变更）。
    // T2 P1 当初把缺省定在最近邻，理由是「保持老行为」；A2-T1 评测台实测推翻了这个取舍——
    // 量测框带 0.3 rad 旋转时最近邻的平均定位偏差 0.1199 px，双线性 0.0051 px，差约 23 倍，
    // 而位置修正几乎必然带旋转角。耗时不再是阻力：A2-T2 把句柄改成缓存复用 + translate_measure 之后，
    // 双线性单次 7.9 μs，比原先「每帧重建 + 最近邻」的 9.8 μs 还快。判据随之改成新缺省
    REQUIRE(find("interpolation")); CHECK(find("interpolation")->varDefault.toString() == "bilinear");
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
    // 20260910 ZJH 修复轮 1 之二：多边对覆盖。换成两条幅值不同的竖条，量测框（中心列 100、半长 60）罩住两条，
    // 沿列方向能看到四条边、配成两对；threshold 留缺省 20，弱的条 B（跳变 60）也要能被抓到
    table.setImage("图像源", "image", twoBarImage());
    ps.set("transition", "all"); ps.set("pairSelect", "widest"); ps.set("min", 15.0); ps.set("max", 25.0);
    REQUIRE(pTool->applyParams(ps, &strErr)); REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.count")[0].toInt() == 2);                                          // 两条条 = 两对边
    REQUIRE(table.scalar("卡尺.distances").size() == 2);
    CHECK(table.scalar("卡尺.distances")[0].toDouble() == doctest::Approx(20.0).epsilon(0.03));   // HALCON 顺序：沿量测方向，先条 A
    CHECK(table.scalar("卡尺.distances")[1].toDouble() == doctest::Approx(20.0).epsilon(0.03));
    CHECK(table.scalar("卡尺.value")[0].toDouble() == doctest::Approx(20.0).epsilon(0.03));
    CHECK(table.scalar("卡尺.edge1Col")[0].toDouble() == doctest::Approx(59.5).epsilon(0.02));    // 两对同宽 → 「最宽」取先出现的那对
    CHECK(table.scalar("卡尺.ok")[0].toBool());
    // 20260910 ZJH 「首对」与「最宽」在两对同宽时必须落在同一对上（并列取先出现的，实现里用严格大于）。
    // 注意 count/distances 报的是 HALCON 这一次**真正返回了几对**：Select="first" 时 HALCON 只返回一对，
    // 所以这里 count=1 而不是 2——这条是「全部边对输出」的口径本身，写死在用例里免得以后被误改成恒等于总边对数
    ps.set("pairSelect", "first"); REQUIRE(pTool->applyParams(ps, &strErr)); REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.value")[0].toDouble() == doctest::Approx(20.0).epsilon(0.03));
    CHECK(table.scalar("卡尺.edge1Col")[0].toDouble() == doctest::Approx(59.5).epsilon(0.02));
    CHECK(table.scalar("卡尺.count")[0].toInt() == 1);
    CHECK(table.scalar("卡尺.distances").size() == 1);
    // 20260910 ZJH 同一张图上 all_strongest 仍是两对：*_strongest **不是**「只留全局最强的那一对」。
    // 这里四条边极性交替（↑↓↑↓），没有「连续同极性」的一串可筛，于是它跟 all 的结果一模一样。
    // 把这条实测值写死，免得后人照字面理解成「最强档 = 只出一对」而在配方里误用
    ps.set("pairSelect", "widest"); ps.set("transition", "all_strongest");
    REQUIRE(pTool->applyParams(ps, &strErr)); REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.count")[0].toInt() == 2);
    CHECK(table.scalar("卡尺.value")[0].toDouble() == doctest::Approx(20.0).epsilon(0.03));
    // 20260910 ZJH *_strongest 的判别力要用「连续同极性」的图才看得出来：带台阶的亮条给出 ↑(弱) ↑(强) ↓ 三条边，
    // all 取先出现的那条上升沿（59.5）配出宽 60，all_strongest 取更强的那条（79.5）配出宽 40——弱边真的被顶掉了
    table.setImage("图像源", "image", steppedBarImage());
    ps.set("transition", "all"); ps.set("min", 15.0); ps.set("max", 65.0);
    REQUIRE(pTool->applyParams(ps, &strErr)); REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.count")[0].toInt() == 1);
    REQUIRE(table.scalar("卡尺.distances").size() == 1);
    CHECK(table.scalar("卡尺.distances")[0].toDouble() == doctest::Approx(60.0).epsilon(0.03));
    CHECK(table.scalar("卡尺.edge1Col")[0].toDouble() == doctest::Approx(59.5).epsilon(0.02));
    ps.set("transition", "all_strongest"); REQUIRE(pTool->applyParams(ps, &strErr)); REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.count")[0].toInt() == 1);
    REQUIRE(table.scalar("卡尺.distances").size() == 1);
    CHECK(table.scalar("卡尺.distances")[0].toDouble() == doctest::Approx(40.0).epsilon(0.03));
    CHECK(table.scalar("卡尺.edge1Col")[0].toDouble() == doctest::Approx(79.5).epsilon(0.02));   // 弱的 59.5 被强的 79.5 顶掉
    CHECK(table.scalar("卡尺.value")[0].toDouble() == doctest::Approx(40.0).epsilon(0.03));
    // 20260910 ZJH 修复轮 1 之三：单边模式量不到边的报文。均匀图 + pos，报文必须说「量不到边」而不是「量不到边对」——
    // 单边模式下看到「边对」二字，现场第一反应是自己模式配错了，白排查一轮
    HImage flatPos; flatPos.GenImageConst("byte", 200, 200);
    table.setImage("图像源", "image", flatPos);
    ps.set("mode", "pos"); ps.set("transition", "all"); ps.set("edgeSelect", "first"); ps.set("min", -30.0); ps.set("max", 50.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ctx.strError.clear();                                                   // run() 不清 strError，先清干净才能确认报文是这一轮写的
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);                             // 量不到是业务结果，不是故障
    CHECK(std::isnan(table.scalar("卡尺.value")[0].toDouble()));
    CHECK_FALSE(table.scalar("卡尺.ok")[0].toBool());
    CHECK(ctx.strError.contains("量不到边"));
    CHECK_FALSE(ctx.strError.contains("边对"));
    CHECK(checkItemsFromList(table.scalar("卡尺.items"))[0].strName == "边位置");   // 检查项在场性：NG 那一帧也有这一行
    // 20260910 ZJH 修复轮 1 之一：在场性对称——上一轮（边对模式）写过的 edge2* 不能残留到这一轮单边结果里
    CHECK(std::isnan(table.scalar("卡尺.edge1Col")[0].toDouble()));
    CHECK(std::isnan(table.scalar("卡尺.edge2Col")[0].toDouble()));
    CHECK(std::isnan(table.scalar("卡尺.edge2Row")[0].toDouble()));
    CHECK(std::isnan(table.scalar("卡尺.amplitude")[0].toDouble()));
    ps.set("mode", "pairs");                                                // 下面两段（sigma 校验、往返）沿用边对模式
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
// 20260912 ZJH A1-T4（算子级判据）：基准系带**尺度**时，量测框的半长必须跟着一起放大。
// TestBaseTransform.cpp 的 A1 用例只钉了助手本身的取值口径；这一条证明它真的接到了卡尺上，
// 并且**具备分辨力**——刻意把参考图上的量测半长选得只比条宽富余一点点（len1=25 对半宽 20.5），
// 放大 2 倍后条的半宽变成 41，不跟着缩放的 25 就够不着两条边，量不到边对（value=NaN、ok=false）；
// 跟着缩放成 50 才够得着，量出宽 80。
// 当前图不是手工摆的，而是用**同一个基准系矩阵**把参考图整幅仿射变换出来的（AffineTransImage 与
// transformBasePoint 同属像素口径），所以「特征在当前图的哪里」由构造保证，不靠我另算一遍坐标——
// 与 TestBaseTransform.cpp 判据 2 的地面真值手法同源
TEST_CASE("卡尺 A1: 基准系带尺度时量测框半长跟着缩放") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadCaliper(registry);
    REQUIRE(pTool);
    ParamSet ps;
    // 20260912 ZJH len1=25：参考图上条的半宽是 20.5（列 79.5…119.5），余量只有 4.5 px。
    // 放大 2 倍后半宽 41，若半长不跟着变就只剩 25，两条边都在框外
    ps.set("measureRoi", rect2(100, 100, 0.0, 25, 10));
    ps.set("min", 35.0); ps.set("max", 85.0);   // 一个窗口同时容得下 40 与 80，判定不会成为干扰项
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    const HImage imgRef = barImage();
    table.setImage("图像源", "image", imgRef);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "卡尺";
    // ---- 基线：无基准系，量出宽 40 ----
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.value")[0].toDouble() == doctest::Approx(40.0).epsilon(0.03));

    // ---- 放大 2 倍：图与基准系用同一个矩阵，量出宽 80 ----
    HHomMat2D hoScale;
    hoScale.HomMat2dIdentity();
    hoScale = hoScale.HomMat2dScale(2.0, 2.0, 0.0, 0.0);
    // AdaptImageSize="true"：输出图自动放大到能装下整幅变换结果（正尺度绕原点，不会产生负坐标偏移）
    table.setImage("图像源", "image", imgRef.AffineTransImage(hoScale, "bilinear", "true"));
    ctx.hoBase = hoScale;
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.value")[0].toDouble() == doctest::Approx(80.0).epsilon(0.03));
    CHECK(table.scalar("卡尺.ok")[0].toBool());
    // 量测框的两条边线叠加也该落在放大后的边上：edge1Col ≈ 2×79.5 + 0.5 = 159.5（像素口径 p'=M(p+0.5)−0.5）
    CHECK(table.scalar("卡尺.edge1Col")[0].toDouble() == doctest::Approx(159.5).epsilon(0.02));
    CHECK(table.scalar("卡尺.edge2Col")[0].toDouble() == doctest::Approx(239.5).epsilon(0.02));

    // ---- 分辨力自证：把半长硬写成放大前的 25（模拟"不跟着缩放"），同一张图必须量不到边对 ----
    // 这一步证明上面那条断言不是恒真的——若实现根本没缩放半长，跑出来的就是这里的结果
    ps.set("measureRoi", rect2(100, 100, 0.0, 12.5, 5));   // 参考系里减半 ⇒ 放大后正好回到 25/10
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("卡尺.value")[0].toDouble()));
    CHECK_FALSE(table.scalar("卡尺.ok")[0].toBool());
    ctx.hoBase.HomMat2dIdentity();
}

// ============================================================================
// 20260913 ZJH M6b 自查出来的缺陷 + U-06 调参辅助的算法侧
// ============================================================================

// 20260913 ZJH **单边找位的符号，在带角度的量测框上是反的**。
// 发现经过：写卡尺阵列（M6b / A-15）时推导量测方向，发现单卡尺这里把行分量写成了 `+sin`。
// HALCON rect2 的主轴方向是 (−sinφ, cosφ)（gen_rectangle2 的角点就是这么算的，扫描也从
// t=−Length1 走到 +Length1），所以「框中心→边」在量测方向上的投影应当是
//   (Δcol)·cosφ **−** (Δrow)·sinφ
// 写成 `+sin` 会让**行分量整体反号**。为什么一直没被发现：既有的有符号用例只有一条，
// 用的是 φ=0 的水平框——那时 sinφ=0，行分量根本不参与，两种写法给出完全相同的数。
// 本用例用 φ=90° 的竖直框（行分量是全部），真值 −11.5：
//   横条占行 88…111 ⇒ 亚像素边在 87.5 与 111.5；框心在行 100、量测方向朝**小行号**；
//   扫描先遇到行 111.5 那条边，它在框心**之前** ⇒ t = −(111.5 − 100) = −11.5。
// 错误写法会给 +11.5——符号恰好反过来，绝对值相同，所以只判绝对值的用例也照不出来。
TEST_CASE("卡尺: 单边找位在带角度的框上符号正确（φ=90° 的竖直框，行分量是全部）") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadCaliper(registry);
    REQUIRE(pTool);
    // 横条：行 88…111（厚 24），列满幅
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 30.0);
    HRegion band; band.GenRectangle1(88.0, 0.0, 111.0, 199.0);
    img = img.PaintRegion(band, 220.0, "fill");

    ResultTable table; table.setImage("图像源", "image", img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "卡尺";
    QString strErr;
    ParamSet ps;
    ps.set("measureRoi", rect2(100.0, 100.0, 1.5707963267948966, 40.0, 10.0));   // φ=90°
    ps.set("mode", "pos"); ps.set("edgeSelect", "first");
    ps.set("min", -1e9); ps.set("max", 1e9);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    const double dFirstValue = table.scalar("卡尺.value")[0].toDouble();   // 20261103 ZJH 先拷出来：INFO 是惰性的，下面同一张表还要换边、换图重跑，再有断言失败时会回头读重跑后的表（缺键就是空表取 [0]、Debug 断言弹框挂住整个进程）
    INFO("首边有符号位置 " << dFirstValue << "（真值 −11.5；写成 +sin 会给 +11.5）");
    CHECK(table.scalar("卡尺.value")[0].toDouble() == doctest::Approx(-11.5).epsilon(0.02));
    CHECK(table.scalar("卡尺.edge1Row")[0].toDouble() == doctest::Approx(111.5).epsilon(0.02));

    // 末边在行 87.5，在框心**之后** ⇒ +12.5。首末严格反号还不够（错误写法下也成立），
    // 必须连绝对值一起判，上面那条才是真判据
    ps.set("edgeSelect", "last");
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.value")[0].toDouble() == doctest::Approx(12.5).epsilon(0.02));
    CHECK(table.scalar("卡尺.edge1Row")[0].toDouble() == doctest::Approx(87.5).epsilon(0.02));

    // 20260913 ZJH φ=0 的水平框仍然按老口径给数（回归保护）：竖条的首边在列 79.5 ⇒ −20.5。
    // 这条与既有用例重复是**有意**的——修符号时最容易顺手把 φ=0 那一支也弄反
    table.setImage("图像源", "image", barImage());
    ps.set("measureRoi", rect2(100.0, 100.0, 0.0, 60.0, 10.0));
    ps.set("edgeSelect", "first");
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.value")[0].toDouble() == doctest::Approx(-20.5).epsilon(0.02));
}

// 20260913 ZJH U-06 调参辅助的**算法侧**：卡尺输出灰度剖面与边候选列表。
// 设置窗口那个可拖阈值线的曲线控件（ProfileChart）属界面线，这里只保证数据齐备且口径说得清。
TEST_CASE("卡尺: 幅值曲线与边候选列表（U-06 调参辅助的算法侧）") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadCaliper(registry);
    REQUIRE(pTool);
    ResultTable table; table.setImage("图像源", "image", barImage());
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "卡尺";
    QString strErr;
    ParamSet ps;
    ps.set("measureRoi", rect2(100.0, 100.0, 0.0, 60.0, 10.0));
    ps.set("mode", "pairs"); ps.set("min", 35.0); ps.set("max", 45.0);

    // 缺省**不出**剖面：它每帧几百个数，产线上没人看，白占显示包与结果表
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.profile").isEmpty());
    CHECK(table.scalar("卡尺.edgePos").isEmpty());

    // 打开之后：剖面长度约等于 2×len1（沿量测方向每单位长度一个采样），且首尾在暗底、中段在亮条上
    ps.set("outputProfile", true);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    const QVariantList lstProfile = table.scalar("卡尺.profile");
    INFO("剖面长度 " << lstProfile.size() << "（量测半长 60 ⇒ 约 120）");
    // 20260913 ZJH 长度判据必须用 REQUIRE 不能用 CHECK：下面几行要按下标取值，
    // 而 Debug 版 Qt 的 QList::first()/last()/operator[] 在空表上是 Q_ASSERT。
    // CHECK 不中断，于是空表会一路走到 first() 触发断言——**在 Windows Debug 版上那是一个模态对话框**，
    // 整个测试进程就吊在那儿不动了（本任务实测：进程挂了十几分钟、没有任何输出，
    // 看上去像死循环，其实是在等一个没人点的弹窗）。凡是"先判长度再按下标取"的地方一律用 REQUIRE
    REQUIRE(lstProfile.size() >= 100);
    REQUIRE(lstProfile.size() <= 140);
    CHECK(lstProfile.first().toDouble() == doctest::Approx(30.0).epsilon(0.2));    // 左端暗底
    CHECK(lstProfile.last().toDouble() == doctest::Approx(30.0).epsilon(0.2));     // 右端暗底
    CHECK(lstProfile[lstProfile.size() / 2].toDouble() == doctest::Approx(220.0).epsilon(0.2));   // 中段亮条

    // 边候选：竖条两条边 ⇒ 两个候选，位置按**剖面下标**给（x 轴与 profile 同一套坐标，
    // 界面才能把阈值线与候选点画在同一张图上），幅值一正一负
    const QVariantList lstPos = table.scalar("卡尺.edgePos");
    const QVariantList lstAmp = table.scalar("卡尺.edgeAmp");
    REQUIRE(lstPos.size() == 2);
    REQUIRE(lstAmp.size() == 2);
    INFO("候选下标 " << lstPos[0].toDouble() << " / " << lstPos[1].toDouble()
         << "，幅值 " << lstAmp[0].toDouble() << " / " << lstAmp[1].toDouble());
    // 边在列 79.5 与 119.5，框心列 100、半长 60 ⇒ 剖面下标约 (79.5−40)=39.5 与 (119.5−40)=79.5
    CHECK(lstPos[0].toDouble() == doctest::Approx(39.5).epsilon(0.05));
    CHECK(lstPos[1].toDouble() == doctest::Approx(79.5).epsilon(0.05));
    CHECK(lstAmp[0].toDouble() > 100.0);    // 暗→亮，正
    CHECK(lstAmp[1].toDouble() < -100.0);   // 亮→暗，负
    // 候选列表是**按阈值前的全部边**给的，与 threshold 无关——界面拖阈值线时靠它即时重画，
    // 不必每拖一次就重跑一遍算子。这一条用「把阈值提到 200、候选仍是 2 个」来钉死
    ps.set("threshold", 200.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("卡尺.edgePos").size() == 2);
    CHECK(table.scalar("卡尺.profile").size() == lstProfile.size());

    // 往返：新键落盘
    QJsonObject o; pTool->save(o);
    CHECK(o.value("outputProfile").toBool());
}

namespace {
// 20261021 ZJH Q16a-P2：一排 5 根亮条（底 30、条 220），中心相距 18，条宽 8 / 10 / 12 / 10 / 8（评审 B-I6：宽度各不相同，均值 9.6 / 最宽 12 / 首对 8 分得开）。
// 间隙 = 18 −（相邻两宽之和）/ 2 = 9、7、7、9。bHorizontal 真 = 横条沿行排（配 φ = 90° 的量测框，节距全靠行分量）
HImage rowImage(bool bHorizontal = false) {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 30.0);
    const double aW[] = {8.0, 10.0, 12.0, 10.0, 8.0};
    HRegion all; all.GenEmptyRegion();
    for (int k = 0; k < 5; ++k) {
        const double c = 64.0 + 18.0 * k;                         // 20261021 ZJH 第 k 根的中心
        const double a = c - aW[k] / 2.0, b = c + aW[k] / 2.0 - 1.0;   // 20261021 ZJH 占的像素
        HRegion bar;
        if (bHorizontal) bar.GenRectangle1(a, 0.0, b, 199.0);
        else bar.GenRectangle1(0.0, a, 199.0, b);
        all = all.Union2(bar);
    }
    return img.PaintRegion(all, 220.0, "fill");
}
// 20261021 ZJH Q16a-P2：跑一帧，交回检查项
QVector<CheckItem> runRow(ITool& tool, ResultTable& table, const HImage& img) {
    table.setImage("图像源", "image", img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "卡尺";
    REQUIRE(tool.run(ctx) == ToolStatus::Ok);
    return checkItemsFromList(table.scalar("卡尺.items"));
}
double first(const ResultTable& table, const char* szKey) {
    const QVariantList lst = table.scalar(QString::fromUtf8(szKey));
    return lst.isEmpty() ? std::numeric_limits<double>::quiet_NaN() : lst[0].toDouble();
}
}

TEST_CASE("Q16a-P2 caliper: row spacing gives gap widths and center distances, the all mode averages the widths, and pitch limits judge only when set") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadCaliper(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("measureRoi", rect2(100, 100, 0.0, 80, 10));
    ps.set("pairSelect", QStringLiteral("all"));
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    int nOverlayAll = 0;   // 20261021 ZJH 「全部」档的叠加条数（下面和「最宽」比）
    {   // 20261021 ZJH 全部：5 对、量测值 = 平均宽 9.6；间隙 9 7 7 9；中心距 4 个都是 18；没设节距范围 → 只有「宽度」一条
        ResultTable table;
        const QVector<CheckItem> items = runRow(*pTool, table, rowImage());
        CHECK(table.scalar("卡尺.count")[0].toInt() == 5);
        CHECK(first(table, "卡尺.value") == doctest::Approx(9.6).epsilon(0.01));
        const QVariantList gaps = table.scalar("卡尺.gaps"), pitches = table.scalar("卡尺.pitches");
        REQUIRE(gaps.size() == 4);
        REQUIRE(pitches.size() == 4);
        const double aGap[] = {9.0, 7.0, 7.0, 9.0};
        for (int i = 0; i < 4; ++i) {
            CHECK(gaps[i].toDouble() == doctest::Approx(aGap[i]).epsilon(0.02));
            CHECK(pitches[i].toDouble() == doctest::Approx(18.0).epsilon(0.01));
        }
        CHECK(first(table, "卡尺.pitchMean") == doctest::Approx(18.0).epsilon(0.01));
        CHECK(first(table, "卡尺.pitchMin") == doctest::Approx(18.0).epsilon(0.01));
        CHECK(first(table, "卡尺.pitchMax") == doctest::Approx(18.0).epsilon(0.01));
        CHECK(items.size() == 1);
        CHECK(table.scalar("卡尺.ok")[0].toBool());
        nOverlayAll = static_cast<int>(table.scalar("卡尺.overlay").size());
    }
    {   // 20261021 ZJH 最宽：量测值 = 12（语义不变），照样出行间距；叠加只画选中那一对（「全部」多画其余 4 对 = 多 8 条边）
        ps.set("pairSelect", QStringLiteral("widest"));
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable table;
        runRow(*pTool, table, rowImage());
        CHECK(first(table, "卡尺.value") == doctest::Approx(12.0).epsilon(0.01));
        CHECK(table.scalar("卡尺.pitches").size() == 4);
        CHECK(nOverlayAll - static_cast<int>(table.scalar("卡尺.overlay").size()) == 8);
    }
    {   // 20261021 ZJH 设了节距范围：追加两条，在范围内判过；上限压到 17 判不过、落在「最大节距」那条
        ps.set("pairSelect", QStringLiteral("all"));
        ps.set("pitchMinMin", 17.5); ps.set("pitchMaxMax", 18.5);
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable table;
        QVector<CheckItem> items = runRow(*pTool, table, rowImage());
        REQUIRE(items.size() == 3);
        CHECK(items[1].strName == QStringLiteral("最小节距"));
        CHECK(items[2].strName == QStringLiteral("最大节距"));
        CHECK(table.scalar("卡尺.ok")[0].toBool());
        ps.set("pitchMaxMax", 17.0);
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable table2;
        items = runRow(*pTool, table2, rowImage());
        REQUIRE(items.size() == 3);
        CHECK(items[1].bOk);
        CHECK_FALSE(items[2].bOk);
        CHECK_FALSE(table2.scalar("卡尺.ok")[0].toBool());
        // 20261021 ZJH 第二帧量不到边：行间距清空（不留上一帧的节距）
        HImage blank; blank.GenImageConst("byte", 200, 200); blank = blank.ScaleImage(0.0, 30.0);
        runRow(*pTool, table2, blank);
        CHECK(table2.scalar("卡尺.gaps").isEmpty());
        CHECK(table2.scalar("卡尺.pitches").isEmpty());
        CHECK(std::isnan(first(table2, "卡尺.pitchMean")));
    }
    {   // 20261021 ZJH 首对：只有一对 → 没有节距。节距两个参数在这一档藏着，藏着就不判（Q16a 评审 A-A12 / B-M3，取舍 A-c 改）：
        //   在「全部」档设了范围再切「首对」，也只有「宽度」一条、照样判过（原先每帧 NG、参数却看不见）
        ps.set("pairSelect", QStringLiteral("first"));
        ps.set("pitchMinMin", 15.0); ps.set("pitchMaxMax", 1e9);
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable table;
        const QVector<CheckItem> items = runRow(*pTool, table, rowImage());
        CHECK(table.scalar("卡尺.count")[0].toInt() == 1);
        CHECK(first(table, "卡尺.value") == doctest::Approx(8.0).epsilon(0.01));
        CHECK(table.scalar("卡尺.gaps").isEmpty());
        CHECK(std::isnan(first(table, "卡尺.pitchMean")));
        CHECK(items.size() == 1);
        CHECK(table.scalar("卡尺.ok")[0].toBool());
    }
    {   // 20261021 ZJH 最宽、量测框里只有一对（框只罩第 1 根）：没有节距——设了下限的那一条判不过、写「不足两对」；
        //   没设上限的那一条判过、写「未判」（评审 B-M5：原先「红值 + 通过」没有说明）
        ParamSet ps1 = ps;
        ps1.set("pairSelect", QStringLiteral("widest"));
        ps1.set("measureRoi", rect2(100, 64, 0.0, 7, 10));
        ps1.set("pitchMinMin", 15.0); ps1.set("pitchMaxMax", 1e9);
        REQUIRE(pTool->applyParams(ps1, &strErr));
        ResultTable table;
        const QVector<CheckItem> items = runRow(*pTool, table, rowImage());
        CHECK(table.scalar("卡尺.count")[0].toInt() == 1);
        REQUIRE(items.size() == 3);
        CHECK_FALSE(items[1].bOk);
        CHECK(items[1].strNote.contains(QStringLiteral("不足两对")));
        CHECK(items[2].bOk);
        CHECK(items[2].strNote.contains(QStringLiteral("未判")));
        CHECK_FALSE(table.scalar("卡尺.ok")[0].toBool());
        REQUIRE(pTool->applyParams(ps, &strErr));   // 20261021 ZJH 回到上面那套参数，下一段接着用
    }
    {   // 20261021 ZJH 单边模式：没有节距项（设了范围也不出）
        ps.set("mode", QStringLiteral("pos"));
        ps.set("pitchMinMin", 15.0);
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable table;
        CHECK(runRow(*pTool, table, rowImage()).size() == 1);
        CHECK(table.scalar("卡尺.pitches").isEmpty());
    }
    {   // 20261021 ZJH 往返：两个新键落盘、老配方缺键回落「不判」
        QJsonObject o; pTool->save(o);
        CHECK(o.value("pitchMinMin").toDouble() == doctest::Approx(15.0));
        o.remove("pitchMinMin"); o.remove("pitchMaxMax");
        std::unique_ptr<ITool> pOld = registry.create("Caliper");
        pOld->load(o);
        QJsonObject o2; pOld->save(o2);
        CHECK(o2.value("pitchMinMin").toDouble() == doctest::Approx(-1e9));
        CHECK(o2.value("pitchMaxMax").toDouble() == doctest::Approx(1e9));
    }
    // 20261021 ZJH 评审 B-S1：判定页 / 运行画面的「改限」按「来源字段 + Min / Max」找键——找到的是节距键，不是宽度的裸 min / max
    CHECK(quartz::ui::limitKeysFor(pTool->paramSpecs(), QStringLiteral("pitchMin")).strMinKey == QStringLiteral("pitchMinMin"));
    CHECK(quartz::ui::limitKeysFor(pTool->paramSpecs(), QStringLiteral("pitchMax")).strMaxKey == QStringLiteral("pitchMaxMax"));
    CHECK(quartz::ui::limitKeysFor(pTool->paramSpecs(), QStringLiteral("pitchMin")).strMaxKey.isEmpty());
}

TEST_CASE("Q16a-P2 caliper: row spacing on a box rotated by 90 degrees keeps positive center distances (the row component carries the projection)") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadCaliper(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("measureRoi", rect2(100, 100, 1.5707963267948966, 80, 10));   // 20261021 ZJH φ = 90°：量测方向沿行
    ps.set("pairSelect", QStringLiteral("all"));
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    runRow(*pTool, table, rowImage(true));
    CHECK(table.scalar("卡尺.count")[0].toInt() == 5);
    CHECK(first(table, "卡尺.value") == doctest::Approx(9.6).epsilon(0.01));
    const QVariantList pitches = table.scalar("卡尺.pitches");
    REQUIRE(pitches.size() == 4);
    for (const QVariant& p : pitches) CHECK(p.toDouble() == doctest::Approx(18.0).epsilon(0.01));   // 20261021 ZJH 正的 18：投影公式的行分量与符号都对
}

TEST_CASE("Q16a review caliper: uneven spacing gives different min and max pitch") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadCaliper(registry);
    REQUIRE(pTool);
    // 20261021 ZJH 三根宽 10 的竖条，中心 60 / 78 / 100 → 中心距 18、22
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 30.0);
    HRegion all; all.GenEmptyRegion();
    for (double c : {60.0, 78.0, 100.0}) {
        HRegion bar; bar.GenRectangle1(0.0, c - 5.0, 199.0, c + 4.0);
        all = all.Union2(bar);
    }
    ParamSet ps;
    ps.set("measureRoi", rect2(100, 100, 0.0, 80, 10));
    ps.set("pairSelect", QStringLiteral("all"));
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    runRow(*pTool, table, img.PaintRegion(all, 220.0, "fill"));
    CHECK(first(table, "卡尺.pitchMin") == doctest::Approx(18.0).epsilon(0.01));
    CHECK(first(table, "卡尺.pitchMax") == doctest::Approx(22.0).epsilon(0.01));
    CHECK(first(table, "卡尺.pitchMean") == doctest::Approx(20.0).epsilon(0.01));
}

// ============================================================================
// 20261103 ZJH 用户 11-03「这个曲线图不友好…还有找不到边的情况」：卡尺「自动」找边（多尺度 + 信噪比，照用户 DEMO）与新波形
// ============================================================================
namespace {
// 20261103 ZJH 跑一帧卡尺：ps 套进去、图放进「图像源.image」，交回状态，错误写 *pErr
ToolStatus runCaliperOnce(ITool& tool, const ParamSet& ps, const HImage& img, ResultTable* pTable, QString* pErr, const HHomMat2D* pBase = nullptr) {
    QString strErr;
    REQUIRE_MESSAGE(tool.applyParams(ps, &strErr), strErr.toStdString());
    pTable->setImage("图像源", "image", img);
    RunContext rc; rc.pTable = pTable;
    ToolContext ctx(rc); ctx.strNode = "cal";
    if (pBase) ctx.hoBase = *pBase;   // 20261103 ZJH 给了基准就用它
    const ToolStatus st = tool.run(ctx);
    if (pErr) *pErr = ctx.strError;
    return st;
}
}   // namespace

TEST_CASE("11-03 caliper auto: single edge nearest the box centre, the polarity filter, first and last; values are the signed position like the threshold mode") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadCaliper(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("measureRoi", rect2(100, 100, 0.0, 60, 10));   // 20261103 ZJH 框跨列 40..160：79.5 ↑、119.5 ↓
    ps.set("method", "auto");
    ps.set("mode", "pos");
    ps.set("edgeSelect", "center");   // 20261103 ZJH 离框中心（列 100）最近：119.5（19.5）比 79.5（20.5）近
    ResultTable table;
    QString strErr;
    CHECK(runCaliperOnce(*pTool, ps, barImage(), &table, &strErr) == ToolStatus::Ok);
    CHECK(table.scalar("cal.ok").value(0).toBool());
    CHECK(std::abs(table.scalar("cal.value").value(0).toDouble() - 19.5) < 0.2);
    CHECK(std::abs(table.scalar("cal.edge1Col").value(0).toDouble() - 119.5) < 0.2);
    CHECK(table.scalar("cal.amplitude").value(0).toDouble() < -100.0);   // 20261103 ZJH 亮→暗、台阶约 190（估计值）
    ps.set("transition", "positive");   // 20261103 ZJH 只要暗→亮
    CHECK(runCaliperOnce(*pTool, ps, barImage(), &table, &strErr) == ToolStatus::Ok);
    CHECK(std::abs(table.scalar("cal.value").value(0).toDouble() + 20.5) < 0.2);
    ps.set("transition", "all");
    ps.set("edgeSelect", "first");
    CHECK(runCaliperOnce(*pTool, ps, barImage(), &table, &strErr) == ToolStatus::Ok);
    CHECK(std::abs(table.scalar("cal.edge1Col").value(0).toDouble() - 79.5) < 0.2);
    ps.set("edgeSelect", "last");
    CHECK(runCaliperOnce(*pTool, ps, barImage(), &table, &strErr) == ToolStatus::Ok);
    CHECK(std::abs(table.scalar("cal.edge1Col").value(0).toDouble() - 119.5) < 0.2);
    // 20261103 ZJH 均匀图：没有清楚的边——业务 NG、状态 Ok、报文以「量不到边」开头、说清是信噪比不够
    HImage flat; flat.GenImageConst("byte", 200, 200); flat = flat.ScaleImage(0.0, 100.0);
    CHECK(runCaliperOnce(*pTool, ps, flat, &table, &strErr) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("cal.value").value(0).toDouble()));
    CHECK_FALSE(table.scalar("cal.ok").value(0).toBool());
    CHECK(strErr.startsWith(QStringLiteral("量不到边")));
    CHECK(strErr.contains(QStringLiteral("信噪比")));
}

TEST_CASE("11-03 caliper auto: pairs give the width like measure_pairs; a box holding one edge says it found only one and which polarity; the threshold mode now says the same") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadCaliper(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("measureRoi", rect2(100, 100, 0.0, 60, 10));
    ps.set("method", "auto");   // 20261103 ZJH 缺省边对
    ResultTable table;
    QString strErr;
    CHECK(runCaliperOnce(*pTool, ps, barImage(), &table, &strErr) == ToolStatus::Ok);
    CHECK(table.scalar("cal.ok").value(0).toBool());
    CHECK(std::abs(table.scalar("cal.value").value(0).toDouble() - 40.0) < 0.2);   // 20261103 ZJH 同 measure_pairs 的 40
    CHECK(table.scalar("cal.count").value(0).toInt() == 1);
    // 20261103 ZJH 两条竖条：两对、同宽 20（全部边对与 widest 并列取先出现的）
    CHECK(runCaliperOnce(*pTool, ps, twoBarImage(), &table, &strErr) == ToolStatus::Ok);
    CHECK(table.scalar("cal.count").value(0).toInt() == 2);
    CHECK(std::abs(table.scalar("cal.value").value(0).toDouble() - 20.0) < 0.2);
    // 20261103 ZJH 框只罩住一条边（列 45..95：79.5 ↑）：凑不成对——说只找到 1 条、暗→亮 1 条
    ps.set("measureRoi", rect2(100, 70, 0.0, 25, 10));
    CHECK(runCaliperOnce(*pTool, ps, barImage(), &table, &strErr) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("cal.value").value(0).toDouble()));
    CHECK(strErr.startsWith(QStringLiteral("量不到边对")));
    CHECK(strErr.contains(QStringLiteral("只找到 1 条边")));
    CHECK(strErr.contains(QStringLiteral("暗→亮 1 条")));
    // 20261103 ZJH 阈值档同一个框：报文前半照旧（量不到边对（threshold=20）），后面接为什么
    ps.set("method", "threshold");
    CHECK(runCaliperOnce(*pTool, ps, barImage(), &table, &strErr) == ToolStatus::Ok);
    CHECK(strErr.startsWith(QStringLiteral("量不到边对（threshold=20）")));
    CHECK(strErr.contains(QStringLiteral("过阈值的边只有 1 条")));
}

TEST_CASE("11-03 caliper waveform: one map per trial run — strip, projection, filtered and gate of equal length, a selectable peak at the edge carrying its lock values, the measured edge; off in production") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadCaliper(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("measureRoi", rect2(100, 100, 0.0, 60, 10));
    ps.set("method", "auto");
    ps.set("mode", "pos");
    ps.set("edgeSelect", "center");
    ResultTable table;
    QString strErr;
    CHECK(runCaliperOnce(*pTool, ps, barImage(), &table, &strErr) == ToolStatus::Ok);
    CHECK(table.scalar("cal.wave").isEmpty());   // 20261103 ZJH 产线上（没开幅值曲线）不写
    ps.set("outputProfile", true);
    CHECK(runCaliperOnce(*pTool, ps, barImage(), &table, &strErr) == ToolStatus::Ok);
    const QVariantList lstWave = table.scalar("cal.wave");
    REQUIRE(lstWave.size() == 1);
    const QVariantMap w = lstWave.first().toMap();
    CHECK(w.value("method").toString() == QStringLiteral("auto"));
    const int nCols = w.value("cols").toInt();
    CHECK(nCols == w.value("proj").toList().size());
    CHECK(nCols == w.value("filt").toList().size());
    CHECK(nCols == w.value("env").toList().size());
    CHECK(w.value("rows").toInt() == 21);   // 20261103 ZJH 2 × 半宽 10 + 1
    CHECK(QByteArray::fromBase64(w.value("strip64").toString().toLatin1()).size() == 21 * nCols);
    CHECK(w.value("clickable").toBool());
    CHECK(w.value("reliable").toBool());
    const QVariantList lstEdges = w.value("edges").toList();
    REQUIRE(lstEdges.size() == 1);
    CHECK(std::abs(lstEdges.first().toDouble() - 79.5) < 0.2);   // 20261103 ZJH 线上位置：119.5 − 40
    bool bFound = false;   // 20261103 ZJH 边上有一个可选的峰、带着锁定要写的值
    for (const QVariant& v : w.value("peaks").toList()) {
        const QVariantMap pk = v.toMap();
        if (std::abs(pk.value("t").toDouble() - 79.5) > 1.0) continue;
        bFound = pk.value("sel").toBool() && pk.value("ls").toDouble() > 0.0 && pk.value("lc").toDouble() > 0.0 && pk.value("lm").toDouble() >= 4.0;
    }
    CHECK(bFound);
    // 20261103 ZJH 阈值档：门槛是一条直线（= 阈值），峰的幅值口径同 HALCON
    ps.set("method", "threshold");
    CHECK(runCaliperOnce(*pTool, ps, barImage(), &table, &strErr) == ToolStatus::Ok);
    const QVariantMap wt = table.scalar("cal.wave").value(0).toMap();
    CHECK(wt.value("method").toString() == QStringLiteral("threshold"));
    CHECK(wt.value("env").toList().value(0).toDouble() == doctest::Approx(20.0));
    CHECK(wt.value("edges").toList().size() == 1);
}

TEST_CASE("11-03 caliper auto lock: locked to the rising edge it measures that one; when the part lacks it the caliper says the locked edge is gone instead of measuring the other") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadCaliper(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("measureRoi", rect2(100, 100, 0.0, 60, 10));
    ps.set("method", "auto");
    ps.set("mode", "pos");
    ps.set("edgeSelect", "position");   // 20261103 ZJH 锁定列 79.5 那条暗→亮（参考图上的点；基准是单位阵）
    ps.set("lockRow", 100.0);
    ps.set("lockCol", 79.5);
    ps.set("lockPolarity", 1);
    ps.set("lockSigma", 1.0);
    ps.set("lockContrast", 70.0);
    ps.set("lockTol", 15.0);
    ResultTable table;
    QString strErr;
    CHECK(runCaliperOnce(*pTool, ps, barImage(), &table, &strErr) == ToolStatus::Ok);
    CHECK(table.scalar("cal.ok").value(0).toBool());
    CHECK(std::abs(table.scalar("cal.edge1Col").value(0).toDouble() - 79.5) < 0.2);
    // 20261103 ZJH 评审：挪框（中心右移 10 列）——锁的是参考图上的点，照样量那一条
    ps.set("measureRoi", rect2(100, 110, 0.0, 60, 10));
    CHECK(runCaliperOnce(*pTool, ps, barImage(), &table, &strErr) == ToolStatus::Ok);
    CHECK(table.scalar("cal.ok").value(0).toBool());
    CHECK(std::abs(table.scalar("cal.edge1Col").value(0).toDouble() - 79.5) < 0.2);
    // 20261103 ZJH 框挪开到够不着它（列 130..190）：说「不在框里了」，不量别的
    ps.set("measureRoi", rect2(100, 160, 0.0, 30, 10));
    CHECK(runCaliperOnce(*pTool, ps, barImage(), &table, &strErr) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("cal.value").value(0).toDouble()));
    CHECK(strErr.contains(QStringLiteral("不在框里了")));
    ps.set("measureRoi", rect2(100, 100, 0.0, 60, 10));
    // 20261103 ZJH 换一件：只有右边那条亮→暗（左边整片亮）——暗→亮那条没了
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 30.0);
    HRegion half; half.GenRectangle1(0.0, 0.0, 199.0, 119.0);
    img = img.PaintRegion(half, 220.0, "fill");
    CHECK(runCaliperOnce(*pTool, ps, img, &table, &strErr) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("cal.value").value(0).toDouble()));
    CHECK(strErr.contains(QStringLiteral("不见了")));
}

TEST_CASE("11-03 caliper auto review: a vertical box (phi = 90 degrees) measures along -row with the right sign; auto pairs give gaps and pitches; the threshold mode picks nearest the centre or the lock numerically") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadCaliper(registry);
    REQUIRE(pTool);
    ResultTable table;
    QString strErr;
    // 20261103 ZJH 横条（行 80..119 亮）+ 竖直框：主轴 (−sinφ, cosφ) = (−1, 0)，从行 160 往上量到行 40——119.5 是暗→亮（t = 40.5）、79.5 是亮→暗（t = 80.5）
    HImage imgH; imgH.GenImageConst("byte", 200, 200); imgH = imgH.ScaleImage(0.0, 30.0);
    HRegion barH; barH.GenRectangle1(80.0, 0.0, 119.0, 199.0);
    imgH = imgH.PaintRegion(barH, 220.0, "fill");
    ParamSet ps;
    ps.set("measureRoi", rect2(100, 100, M_PI / 2.0, 60, 10));
    ps.set("method", "auto");
    ps.set("mode", "pos");
    ps.set("edgeSelect", "center");   // 20261103 ZJH 离框中心最近：t = 40.5（19.5）比 80.5（20.5）近
    CHECK(runCaliperOnce(*pTool, ps, imgH, &table, &strErr) == ToolStatus::Ok);
    CHECK(std::abs(table.scalar("cal.value").value(0).toDouble() + 19.5) < 0.2);   // 20261103 ZJH 有符号位置 = t − len1
    CHECK(std::abs(table.scalar("cal.edge1Row").value(0).toDouble() - 119.5) < 0.2);
    CHECK(std::abs(table.scalar("cal.edge1Col").value(0).toDouble() - 100.0) < 0.2);
    CHECK(table.scalar("cal.amplitude").value(0).toDouble() > 0.0);   // 20261103 ZJH 沿量测方向暗→亮
    // 20261103 ZJH 自动档边对：两条竖条 → 两对同宽 20、间隙 40（79.5 → 119.5）、中心距 60
    ParamSet pp;
    pp.set("measureRoi", rect2(100, 100, 0.0, 60, 10));
    pp.set("method", "auto");
    CHECK(runCaliperOnce(*pTool, pp, twoBarImage(), &table, &strErr) == ToolStatus::Ok);
    CHECK(table.scalar("cal.count").value(0).toInt() == 2);
    REQUIRE(table.scalar("cal.gaps").size() == 1);
    CHECK(std::abs(table.scalar("cal.gaps").value(0).toDouble() - 40.0) < 0.3);
    REQUIRE(table.scalar("cal.pitches").size() == 1);
    CHECK(std::abs(table.scalar("cal.pitches").value(0).toDouble() - 60.0) < 0.3);
    // 20261103 ZJH 阈值档的两档新取边：离框中心最近（119.5）、指定位置（锁 79.5 那条）
    ParamSet pt;
    pt.set("measureRoi", rect2(100, 100, 0.0, 60, 10));
    pt.set("mode", "pos");
    pt.set("edgeSelect", "center");
    CHECK(runCaliperOnce(*pTool, pt, barImage(), &table, &strErr) == ToolStatus::Ok);
    CHECK(std::abs(table.scalar("cal.edge1Col").value(0).toDouble() - 119.5) < 0.2);
    pt.set("edgeSelect", "position");
    pt.set("lockRow", 100.0);
    pt.set("lockCol", 79.5);
    pt.set("lockPolarity", 1);
    CHECK(runCaliperOnce(*pTool, pt, barImage(), &table, &strErr) == ToolStatus::Ok);
    CHECK(std::abs(table.scalar("cal.edge1Col").value(0).toDouble() - 79.5) < 0.2);
}

TEST_CASE("11-03 caliper auto review: the lock follows the base frame (the part moved 30 columns); a texture boundary with no brightness step is found through the texture channel") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadCaliper(registry);
    REQUIRE(pTool);
    ResultTable table;
    QString strErr;
    // 20261103 ZJH 锁定参考图上列 79.5 那条暗→亮；这一件整体右移 30 列、基准平移 (0, 30)：量到的是 109.5，不是参考图坐标原样的 79.5
    ParamSet ps;
    ps.set("measureRoi", rect2(100, 100, 0.0, 60, 10));
    ps.set("method", "auto");
    ps.set("mode", "pos");
    ps.set("edgeSelect", "position");
    ps.set("lockRow", 100.0);
    ps.set("lockCol", 79.5);
    ps.set("lockPolarity", 1);
    ps.set("lockSigma", 1.0);
    ps.set("lockContrast", 70.0);
    ps.set("lockTol", 15.0);
    HHomMat2D base;
    base.HomMat2dIdentity();
    base = base.HomMat2dTranslate(0.0, 30.0);
    CHECK(runCaliperOnce(*pTool, ps, barImage(30.0), &table, &strErr, &base) == ToolStatus::Ok);
    CHECK(table.scalar("cal.ok").value(0).toBool());
    CHECK(std::abs(table.scalar("cal.edge1Col").value(0).toDouble() - 109.5) < 0.2);
    // 20261103 ZJH 纹理分界：左边一像素一格的棋盘（60 / 200，均值 130）、右边平的 130——亮度没有台阶，只有粗糙 → 光滑；框半宽 5（会自动加宽到 15）
    HImage tex; tex.GenImageConst("byte", 200, 200);
    {
        std::vector<Hlong> vecR, vecC;    // 20261103 ZJH 坐标
        std::vector<double> vecV;         // 20261103 ZJH 灰度
        for (Hlong r = 0; r < 200; ++r) {
            for (Hlong c = 0; c < 200; ++c) {
                vecR.push_back(r); vecC.push_back(c);
                vecV.push_back(c < 100 ? (((r + c) % 2) == 0 ? 60.0 : 200.0) : 130.0);
            }
        }
        tex.SetGrayval(HTuple(vecR.data(), static_cast<Hlong>(vecR.size())), HTuple(vecC.data(), static_cast<Hlong>(vecC.size())),
                       HTuple(vecV.data(), static_cast<Hlong>(vecV.size())));
    }
    ParamSet pt;
    pt.set("measureRoi", rect2(100, 100, 0.0, 40, 5));
    pt.set("method", "auto");
    pt.set("mode", "pos");
    pt.set("edgeSelect", "center");
    pt.set("outputProfile", true);
    CHECK(runCaliperOnce(*pTool, pt, tex, &table, &strErr) == ToolStatus::Ok);
    CHECK_MESSAGE(table.scalar("cal.ok").value(0).toBool(), strErr.toStdString());
    CHECK(std::abs(table.scalar("cal.edge1Col").value(0).toDouble() - 99.5) < 2.0);
    const QVariantMap w = table.scalar("cal.wave").value(0).toMap();
    CHECK(w.value("channel").toInt() == 1);   // 20261103 ZJH 纹理通道
    CHECK(w.value("rows").toInt() == 31);     // 20261103 ZJH 加宽到半宽 15（2 × 15 + 1 条）
    // 20261103 ZJH 区域图方向（同 DEMO）：沿量测方向从左往右看，左手边（φ=0 时是图像上方）画在上面——上暗下亮的图，区域图第 0 行暗、最后一行亮
    HImage half; half.GenImageConst("byte", 200, 200); half = half.ScaleImage(0.0, 50.0);
    HRegion lower; lower.GenRectangle1(100.0, 0.0, 199.0, 199.0);
    half = half.PaintRegion(lower, 200.0, "fill");
    ParamSet pw;
    pw.set("measureRoi", rect2(100, 100, 0.0, 40, 10));
    pw.set("method", "auto");
    pw.set("mode", "pos");
    pw.set("outputProfile", true);
    runCaliperOnce(*pTool, pw, half, &table, &strErr);
    const QVariantMap wh = table.scalar("cal.wave").value(0).toMap();
    const QByteArray baStrip = QByteArray::fromBase64(wh.value("strip64").toString().toLatin1());
    const int nCols = wh.value("cols").toInt();
    REQUIRE(baStrip.size() == wh.value("rows").toInt() * nCols);
    CHECK(static_cast<unsigned char>(baStrip.at(nCols / 2)) < 128);                    // 20261103 ZJH 第 0 行（行 90）暗
    CHECK(static_cast<unsigned char>(baStrip.at(baStrip.size() - nCols / 2)) > 128);    // 20261103 ZJH 最后一行（行 110）亮
}
