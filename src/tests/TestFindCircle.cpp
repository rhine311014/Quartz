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
#include <algorithm>   // 20261012 ZJH Q6-T5：std::clamp
#include <cmath>
#include <vector>      // 20261012 ZJH Q6-T5：合成图的像素缓冲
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
// 20261012 ZJH Q6-T5：解析生成的实心圆——半径随方位角起伏 R(θ) = 40 + A·sin(kθ)，圆心 (100,100)。
// 边是 2 px 宽的线性斜坡（关于 R(θ) 对称），里亮 220 外暗 30。A = 0 就是一个亚像素的正圆
HImage waveDiscImage(double dAmp, int nLobes) {
    constexpr int kW = 200, kH = 200;                     // 图幅
    std::vector<unsigned char> buf(static_cast<size_t>(kW) * kH);   // 行优先的像素缓冲
    for (int r = 0; r < kH; ++r) {
        for (int c = 0; c < kW; ++c) {
            const double dDr = r - 100.0, dDc = c - 100.0;                       // 相对圆心
            const double dRho = std::hypot(dDr, dDc);                            // 到圆心的距离
            const double dEdge = 40.0 + dAmp * std::sin(nLobes * std::atan2(dDr, dDc));   // 这个方位上的边半径
            const double t = std::clamp((dEdge - dRho) / 2.0 + 0.5, 0.0, 1.0);   // 里 1 外 0
            buf[static_cast<size_t>(r) * kW + c] = static_cast<unsigned char>(std::lround(30.0 + 190.0 * t));
        }
    }
    HImage img; img.GenImage1("byte", kW, kH, buf.data());   // 拷贝缓冲
    return img;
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
    const double dRoundness = table.scalar("找圆.roundness")[0].toDouble();   // 20261103 ZJH 先拷出来：INFO 是惰性的，下面同一张表还要重跑（含空图拟合失败），再有断言失败时会回头读重跑后的表（缺键就是空表取 [0]、Debug 断言弹框挂住整个进程）
    INFO("圆度 " << dRoundness << " px");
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
// 20261012 ZJH Q6-T5 精度体检第 3 步（特征鲁棒性）读的就是这个 rms：内点到圆心距离的均方根偏差。
// 正圆 ≈ 0；半径按 6 瓣正弦起伏 A 时，圆拟合（圆心 + 半径）吃不掉 6 次谐波，余下的就是正弦本身，均方根 = A/√2
//（30 个量测、每瓣恰好 5 个，等距采样下正弦平方的均值精确是 1/2）；
// 再在正圆右侧贴一块凸起（半径 40 → 约 51，远超 distanceThreshold 3.5）：那几点是外点，不进 rms——
// 但**圆度仍按全部检出点**（Q6 裁定 R8，口径不变），所以圆度这时必须看得见凸起
TEST_CASE("Q6-T5 FindCircle rms: true circle ~0, 6-lobe sine ~A/sqrt2, outliers excluded, roundness unchanged") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadFindCircle(registry);
    REQUIRE(pTool);
    bool bDeclared = false;
    for (const FieldDesc& f : pTool->outputFields()) {
        if (f.strName == QLatin1String("rms")) { bDeclared = true; CHECK(f.strUnit == QLatin1String("px")); CHECK(f.nType == QMetaType::Double); }
    }
    CHECK(bDeclared);
    ParamSet ps;
    ps.set("circleRoi", QVariantMap{{"row", 100.0}, {"col", 100.0}, {"radius", 42.0}});
    // 切向半宽取下限 1：6 瓣的周期约 42 px 弧长，3 px 宽的量测框几乎不把起伏抹平
    ps.set("measureLength2", 1.0);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "找圆";
    auto scalarOf = [&](const char* szKey) {
        const QVariantList lst = table.scalar(szKey);
        REQUIRE(lst.size() == 1);   // 先判长度再取：Debug 版 Qt 越界会弹模态框把进程挂住
        return lst[0].toDouble();
    };
    auto rmsOf = [&](const HImage& img) {
        table.setImage("图像源", "image", img);
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        return scalarOf("找圆.rms");
    };
    // ① 亚像素正圆
    const double dRound = rmsOf(waveDiscImage(0.0, 6));
    INFO("circle rms " << dRound);
    CHECK(dRound < 0.05);
    // ② 6 瓣正弦 A=1：理论 1/√2 ≈ 0.707
    const double dWave = rmsOf(waveDiscImage(1.0, 6));
    INFO("lobed rms " << dWave);
    // 明确上下界，不用 Approx(...).epsilon：doctest 的容差是 ε×(1+较大值)，值在 0.7 附近时实际放宽到约 ±0.26，
    // 「漏开方给方差」的 0.49 也能混过去（变异实测）。实测 0.701
    CHECK(dWave > 0.60);
    CHECK(dWave < 0.80);
    // ③ 外点：正圆右侧 88–112 行、130–150 列涂亮，边在那一侧（约 ±13°）挪到半径 50 以外
    HImage hoBump = waveDiscImage(0.0, 6);
    HRegion bump; bump.GenRectangle1(88.0, 130.0, 112.0, 150.0);
    hoBump = hoBump.PaintRegion(bump, 220.0, "fill");
    const double dBump = rmsOf(hoBump);
    // 先取到局部变量再 INFO：INFO 惰性求值，-s 时每条断言都会去求它，里面调带 REQUIRE 的函数会在报告器里再触发断言（实测进程崩）
    const double dBumpRoundness = scalarOf("找圆.roundness");
    INFO("bump rms " << dBump << ", roundness " << dBumpRoundness);
    CHECK(dBump < 0.05);                           // 凸起那几点是外点，不进 rms
    CHECK(dBumpRoundness > 5.0);                   // 圆度仍按全部检出点：凸起看得见（口径不变）
    CHECK(scalarOf("找圆.radius") == doctest::Approx(40.0).epsilon(0.02));   // 圆本身没被凸起带偏
}

// 20261029 ZJH 全仓审核 A5「违反模块规定」第 1 条（README 新增算子清单第 12 条，先红后绿）：每轮开头先把声明的输出清成缺省。
// 找圆开头原先只清了 diameter / roundness / rms，row / col / radius 没清——BadInput（没输入图）与 HALCON 异常两条早退路径会留下
// 上一轮的圆心 / 半径，单跑沿用上一轮的结果表时，下游位置修正、几何运算读到的是上一轮的圆。用例照「单跑沿用旧表」：
// 同一张表先成功跑一轮，再让它早退（输入图键指向没有的图 ⇒ BadInput），断言输出已不是上一轮的值
TEST_CASE("找圆 A5-规定1: 早退路径不留上一轮的圆心 / 半径（单跑沿用旧表）") {
    ToolRegistry registry;                                                     // 20261029 ZJH 本用例独占的注册表
    std::unique_ptr<ITool> pTool = loadFindCircle(registry);                   // 20261029 ZJH 被测实例
    REQUIRE(pTool);
    ParamSet ps;                                                               // 20261029 ZJH 与第一条用例同一个圆
    ps.set("circleRoi", QVariantMap{{"row", 100.0}, {"col", 100.0}, {"radius", 42.0}});
    QString strErr;                                                            // 20261029 ZJH applyParams 的拒绝原因
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;                                                         // 20261029 ZJH 两轮共用一张表（单跑沿用旧表）
    table.setImage("图像源", "image", discImage(100.0, 100.0));
    RunContext rc; rc.pTable = &table;                                         // 20261029 ZJH 运行上下文
    ToolContext ctx(rc); ctx.strNode = "找圆";                                 // 20261029 ZJH 节点名
    // 20261029 ZJH 第一轮成功：圆心、半径都是有限值（前提）
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    REQUIRE(std::isfinite(table.scalar("找圆.row")[0].toDouble()));
    REQUIRE(std::isfinite(table.scalar("找圆.radius")[0].toDouble()));
    // 20261029 ZJH 第二轮早退：输入图键改成一张没有的图 ⇒ BadInput
    ps.set("imageFrom", QStringLiteral("没有.image"));                         // 20261029 ZJH 表里没有这个键
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::BadInput);
    // 20261029 ZJH 关键判据：声明的输出全是缺省（NaN），不是上一轮的圆
    for (const char* szKey : {"row", "col", "radius", "diameter", "roundness", "rms"}) {
        const std::string strKey(szKey);                                       // 20261029 ZJH doctest 把 const char* 打成地址，转 string 再报
        CAPTURE(strKey);
        const QVariantList lst = table.scalar(QStringLiteral("找圆.") + QLatin1String(szKey));   // 20261029 ZJH 这一项
        REQUIRE(lst.size() == 1);                                              // 20261029 ZJH 标量单值
        CHECK(std::isnan(lst[0].toDouble()));                                  // 20261029 ZJH 没量到
    }
    CHECK_FALSE(table.scalar("找圆.ok")[0].toBool());                          // 20261029 ZJH 不通过
}
