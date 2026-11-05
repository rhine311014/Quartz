// 20260913 ZJH 成像质量闸门（A-46）。这一组用例照的是「削顶与清晰度必须分开出」这个设计选择。
//
// 用例的骨架是**同一张条纹图的四个变体，每个变体只动一个成因**：
//   A 原图      —— 基准读数
//   B = A × 0.5 —— 只变暗，一样清楚：**归一化清晰度必须不变**
//   C = 高斯模糊 —— 只失焦：清晰度掉，削顶不动
//   D = A × 2 后截到 252 —— 只过曝：削顶大涨，**清晰度也掉**
//
// D 那一条是整个节点存在的理由：过曝在清晰度上的表现和失焦**一模一样**，
// 只看清晰度分不清「没对上焦」和「曝光过头」，而现场的处理一个是调焦一个是调光。
// 真实数据佐证：红外同轴光 AA 区 99 张里，削顶占比与 Tenengrad 的相关系数 −0.837。
//
// B 那一条钉的是归一化：断言「清晰度不变」**且**「均值减半」，两条合起来就等价于
// 「原始 Tenengrad 掉到四分之一」——不归一的话阈值会跟着曝光漂，根本没法设。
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
std::unique_ptr<ITool> loadIq(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("ImageQuality"));
}
// 20260913 ZJH 竖条纹：暗 dLo / 亮 dHi 各 nW 列。选条纹不选点阵是因为读数可以手算：
// 梯度只在条纹交界出现，均值恰好是 (dLo+dHi)/2，缩放与截断后的值也都是整数，没有取整噪声
HImage stripes(double dLo, double dHi, int nW) {
    HImage img; img.GenImageConst("byte", 512, 512); img = img.ScaleImage(0.0, dLo);
    HRegion un; un.GenEmptyRegion();
    for (int c = 0; c < 512; c += 2 * nW) {
        HRegion r; r.GenRectangle1(0.0, static_cast<double>(c), 511.0, static_cast<double>(std::min(511, c + nW - 1)));
        un = un.Union2(r);
    }
    return img.PaintRegion(un, dHi, "fill");
}
// 20260913 ZJH 按 dCeil 削顶。不能只靠 scale_image 的 byte 饱和——那个顶在 255，
// 而真机的天花板常常低于 255（本批相机是 252），用例必须照着真机那个数来
HImage clipAt(const HImage& img, double dCeil) {
    HImage ceil; ceil.GenImageConst("byte", img.Width(), img.Height());
    ceil = ceil.ScaleImage(0.0, dCeil);
    return img.MinImage(ceil);
}
double res(ResultTable& t, const char* szKey) {
    const QVariantList l = t.scalar(QStringLiteral("质量.") + QLatin1String(szKey));
    return l.isEmpty() ? std::numeric_limits<double>::quiet_NaN() : l[0].toDouble();
}
// 20260913 ZJH 把一张图跑进节点并返回结果表。ROI 固定罩住整幅（条纹是全图均匀的）
void runOn(ITool* pTool, const HImage& img, ResultTable& tab) {
    tab.setImage("图像源", "image", img);
    RunContext rc; rc.pTable = &tab;
    ToolContext ctx(rc); ctx.strNode = "质量";
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
}
}   // namespace

TEST_CASE("成像质量: 变暗不变清晰度 / 模糊只掉清晰度 / 过曝两个都掉——削顶必须单独出") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadIq(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "ImageQuality");
    CHECK(pTool->category() == "检测");
    QString strErr;
    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 20.0}, {"c1", 20.0}, {"r2", 491.0}, {"c2", 491.0}});
    ps.set("highLevel", 250);
    ps.set("lowLevel", 5);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());

    // ---- A 原图：暗 80 / 亮 160，各 8 列 ----
    ResultTable tA; runOn(pTool.get(), stripes(80.0, 160.0, 8), tA);
    const double dSharpA = res(tA, "sharpness"), dMeanA = res(tA, "mean"), dContA = res(tA, "contrast");
    INFO("A 清晰度 " << dSharpA << " 均值 " << dMeanA << " 对比度 " << dContA);
    CHECK(dMeanA == doctest::Approx(120.0).epsilon(0.02));
    CHECK(dSharpA > 0.0);
    CHECK(res(tA, "clipHigh") == doctest::Approx(0.0).scale(1.0));
    CHECK(res(tA, "clipLow") == doctest::Approx(0.0).scale(1.0));

    // ---- B = A × 0.5：只变暗，一样清楚 ----
    ResultTable tB; runOn(pTool.get(), stripes(40.0, 80.0, 8), tB);
    INFO("B 清晰度 " << res(tB, "sharpness") << "（必须≈A 的 " << dSharpA << "）均值 " << res(tB, "mean"));
    // 这两条合起来 = 「原始 Tenengrad 掉到四分之一而归一化读数不变」
    CHECK(res(tB, "mean") == doctest::Approx(dMeanA / 2.0).epsilon(0.02));
    CHECK(res(tB, "sharpness") == doctest::Approx(dSharpA).epsilon(0.05));
    CHECK(res(tB, "contrast") == doctest::Approx(dContA).epsilon(0.05));   // 对比度同样是无量纲的
    CHECK(res(tB, "clipHigh") == doctest::Approx(0.0).scale(1.0));

    // ---- C = A 高斯模糊：只失焦 ----
    ResultTable tC; runOn(pTool.get(), stripes(80.0, 160.0, 8).GaussFilter(9), tC);
    INFO("C 清晰度 " << res(tC, "sharpness") << "（必须明显低于 A 的 " << dSharpA << "）");
    CHECK(res(tC, "sharpness") < dSharpA * 0.5);
    CHECK(res(tC, "clipHigh") == doctest::Approx(0.0).scale(1.0));         // 模糊不产生削顶
    CHECK(res(tC, "mean") == doctest::Approx(dMeanA).epsilon(0.03));       // 模糊也不改均值

    // ---- D = A × 2 截到 252：只过曝 ----
    // 亮条 160×2=320 顶到 252，暗条 80×2=160。削顶占比应当是亮条那一半
    ResultTable tD; runOn(pTool.get(), clipAt(stripes(80.0, 160.0, 8).ScaleImage(2.0, 0.0), 252.0), tD);
    INFO("D 削顶 " << res(tD, "clipHigh") << "%，清晰度 " << res(tD, "sharpness"));
    CHECK(res(tD, "clipHigh") == doctest::Approx(50.0).epsilon(0.05));
    // **这一条是本节点存在的理由**：过曝在清晰度上的表现和失焦一模一样
    CHECK(res(tD, "sharpness") < dSharpA * 0.5);
    CHECK(res(tD, "contrast") < dContA);
}

TEST_CASE("成像质量: 削顶电平是参数——按 255 判会得出「零削顶」的假结论") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadIq(registry);
    REQUIRE(pTool);
    QString strErr;
    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 20.0}, {"c1", 20.0}, {"r2", 491.0}, {"c2", 491.0}});
    ps.set("lowLevel", 5);
    // 天花板 252 的图：这正是真机（红外同轴光那批）的情形
    const HImage imgClipped = clipAt(stripes(80.0, 160.0, 8).ScaleImage(2.0, 0.0), 252.0);

    ps.set("highLevel", 250);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t250; runOn(pTool.get(), imgClipped, t250);
    CHECK(res(t250, "clipHigh") == doctest::Approx(50.0).epsilon(0.05));

    // 按 255 判：一个像素都判不出来，闸门形同虚设。缺省值必须是 250 不是 255
    ps.set("highLevel", 255);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t255; runOn(pTool.get(), imgClipped, t255);
    INFO("按 255 判得到削顶 " << res(t255, "clipHigh") << "%——同一张图，天花板在 252");
    CHECK(res(t255, "clipHigh") == doctest::Approx(0.0).scale(1.0));

    // 压黑同理：整幅 3 的图，按 5 判是满屏压黑，按 2 判是零
    HImage dark; dark.GenImageConst("byte", 512, 512); dark = dark.ScaleImage(0.0, 3.0);
    ps.set("highLevel", 250); ps.set("lowLevel", 5);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tD5; runOn(pTool.get(), dark, tD5);
    CHECK(res(tD5, "clipLow") == doctest::Approx(100.0).epsilon(0.01));
    ps.set("lowLevel", 2);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tD2; runOn(pTool.get(), dark, tD2);
    CHECK(res(tD2, "clipLow") == doctest::Approx(0.0).scale(1.0));
}

TEST_CASE("成像质量: ROI 生效、判定四条、在场性、随基准系、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadIq(registry);
    REQUIRE(pTool);
    QString strErr;
    // 左半 256 列是条纹，右半是纯色——同一张图，两个 ROI 的清晰度必须天差地别
    HImage img; img.GenImageConst("byte", 512, 512); img = img.ScaleImage(0.0, 120.0);
    HRegion un; un.GenEmptyRegion();
    for (int c = 0; c < 256; c += 16) {
        HRegion r; r.GenRectangle1(0.0, static_cast<double>(c), 511.0, static_cast<double>(c + 7));
        un = un.Union2(r);
    }
    img = img.PaintRegion(un, 200.0, "fill");

    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 20.0}, {"c1", 20.0}, {"r2", 491.0}, {"c2", 230.0}});   // 条纹侧
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tS; runOn(pTool.get(), img, tS);
    const double dSharpStripe = res(tS, "sharpness");

    ps.set("roiRect1", QVariantMap{{"r1", 20.0}, {"c1", 280.0}, {"r2", 491.0}, {"c2", 491.0}});   // 纯色侧
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tF; runOn(pTool.get(), img, tF);
    INFO("条纹侧清晰度 " << dSharpStripe << "，纯色侧 " << res(tF, "sharpness"));
    CHECK(res(tF, "sharpness") == doctest::Approx(0.0).scale(1.0));
    CHECK(dSharpStripe > 1.0);
    CHECK(res(tF, "contrast") == doctest::Approx(0.0).scale(1.0));

    // ---- 判定四条：检查项恒定四行，行序与名字稳定 ----
    ps.set("roiRect1", QVariantMap{{"r1", 20.0}, {"c1", 20.0}, {"r2", 491.0}, {"c2", 230.0}});
    ps.set("clipHighMax", 1.0); ps.set("clipLowMax", 1.0);
    ps.set("sharpnessMin", 1.0); ps.set("contrastMin", 0.1);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tJ; runOn(pTool.get(), img, tJ);
    const QVector<CheckItem> items = checkItemsFromList(tJ.scalar("质量.items"));
    REQUIRE(items.size() == 4);
    CHECK(items[0].strName == QStringLiteral("削顶占比"));
    CHECK(items[1].strName == QStringLiteral("压黑占比"));
    CHECK(items[2].strName == QStringLiteral("清晰度"));
    CHECK(items[3].strName == QStringLiteral("对比度"));
    CHECK(tJ.scalar("质量.ok")[0].toBool());
    // 把清晰度下限提到读数之上 → 判 NG，且只有清晰度那一条红
    ps.set("sharpnessMin", dSharpStripe * 10.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tN; runOn(pTool.get(), img, tN);
    const QVector<CheckItem> bad = checkItemsFromList(tN.scalar("质量.items"));
    REQUIRE(bad.size() == 4);
    CHECK_FALSE(tN.scalar("质量.ok")[0].toBool());
    CHECK(bad[0].bOk); CHECK(bad[1].bOk); CHECK_FALSE(bad[2].bOk); CHECK(bad[3].bOk);

    // ---- 在场性：ROI 出图，四个读数全 NaN、判 NG，绝不留上一帧 ----
    ps.set("sharpnessMin", 1.0);
    ps.set("roiRect1", QVariantMap{{"r1", 900.0}, {"c1", 900.0}, {"r2", 1000.0}, {"c2", 1000.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tO; runOn(pTool.get(), img, tO);
    CHECK(std::isnan(res(tO, "sharpness")));
    CHECK(std::isnan(res(tO, "clipHigh")));
    CHECK(std::isnan(res(tO, "mean")));
    CHECK_FALSE(tO.scalar("质量.ok")[0].toBool());

    // ---- 随基准系：整幅平移 100/100，ROI 跟着走，读数不变 ----
    ps.set("roiRect1", QVariantMap{{"r1", 20.0}, {"c1", 20.0}, {"r2", 400.0}, {"c2", 230.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable tR; runOn(pTool.get(), img, tR);
    const double dRef = res(tR, "sharpness");
    {
        HHomMat2D hoM; hoM.HomMat2dIdentity(); hoM = hoM.HomMat2dTranslate(60.0, 60.0);
        HImage moved = img.AffineTransImage(hoM, HString("bilinear"), HString("false"));
        ResultTable t2; t2.setImage("图像源", "image", moved);
        RunContext rc; rc.pTable = &t2;
        ToolContext ctx(rc); ctx.strNode = "质量";
        ctx.hoBase = hoM;   // 20260913 ZJH 上游定位节点发布的基准；ROI 跟着它走
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        INFO("接基准后清晰度 " << t2.scalar("质量.sharpness")[0].toDouble() << "（参考 " << dRef << "）");
        CHECK(t2.scalar("质量.sharpness")[0].toDouble() == doctest::Approx(dRef).epsilon(0.15));
    }

    // ---- 无输入图 BadInput ----
    {
        ResultTable t3; RunContext rc; rc.pTable = &t3;
        ToolContext ctx(rc); ctx.strNode = "质量";
        CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    }

    // ---- JSON 往返 ----
    QJsonObject o; pTool->save(o);
    CHECK(o.value("highLevel").toInt() == 250);
    CHECK(o.value("lowLevel").toInt() == 5);
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("ImageQuality"));
    REQUIRE(pOther);
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}

// 20261029 ZJH 全仓审核 A5 第 7 条（先红后绿）：削顶 / 压黑电平按 0–255 定（highLevel 上限钉在 255），原先对 16 位图照样
// threshold(highLevel, 255)——12 位相机满幅 4095 的削顶像素一个都数不进来，过曝图判合格，闸门静默放行。
// 帧不带有效位深（FrameBuilder：Mono10 / 12 / 16 都装进低位对齐的 uint2），按 65535 满量程换算对 Mono10/12 照样失效，
// 所以裁定为拒绝非 8 位图（ConfigError），报文说清去预处理第⑥段按相机量程转 8 位
TEST_CASE("成像质量 A5-7: 16 位图（相机 Mono10/12）拒绝——不许把 12 位满幅过曝图判成零削顶合格") {
    ToolRegistry registry;                                                     // 20261029 ZJH 本用例独占的注册表
    std::unique_ptr<ITool> pTool = loadIq(registry);                           // 20261029 ZJH 被测实例
    REQUIRE(pTool);
    QString strErr;                                                            // 20261029 ZJH applyParams 的拒绝原因
    ParamSet ps;                                                               // 20261029 ZJH 与「削顶电平是参数」那条同一组参数
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 20.0}, {"c1", 20.0}, {"r2", 491.0}, {"c2", 491.0}});
    ps.set("highLevel", 250); ps.set("lowLevel", 5);
    ps.set("clipHighMax", 1.0);                                                // 20261029 ZJH 削顶超 1% 判不合格
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    // 20261029 ZJH 8 位版：一半像素削在 252（前提：8 位下闸门照常拦住，修前修后都成立）
    const HImage img8 = clipAt(stripes(80.0, 160.0, 8).ScaleImage(2.0, 0.0), 252.0);
    ResultTable t8; runOn(pTool.get(), img8, t8);                              // 20261029 ZJH 8 位照常量
    CHECK(res(t8, "clipHigh") == doctest::Approx(50.0).epsilon(0.05));
    CHECK_FALSE(t8.scalar("质量.ok")[0].toBool());                             // 20261029 ZJH 过曝判 NG
    // 20261029 ZJH 12 位版：同一张图 ×16（252 → 4032，接近 12 位满幅 4095）装进 uint2——相机 Mono12 送来的样子
    const HImage img16 = img8.ConvertImageType("uint2").ScaleImage(16.0, 0.0);
    ResultTable t16;                                                           // 20261029 ZJH 自建上下文：要读 ctx.strError
    t16.setImage("图像源", "image", img16);
    RunContext rc; rc.pTable = &t16;
    ToolContext ctx(rc); ctx.strNode = "质量";
    const ToolStatus st = pTool->run(ctx);                                     // 20261029 ZJH 跑一帧
    INFO("16 位图：状态 " << static_cast<int>(st) << "，削顶 " << res(t16, "clipHigh") << "%，通过 "
         << (t16.scalar("质量.ok").isEmpty() ? -1 : static_cast<int>(t16.scalar("质量.ok")[0].toBool())) << "，报文 " << ctx.strError.toStdString());
    // 20261029 ZJH 关键判据：拒绝（配置问题），不出读数、不通过——修前是 Ok、削顶 0%、判合格
    CHECK(st == ToolStatus::ConfigError);
    CHECK(ctx.strError.contains(QStringLiteral("8 位")));                      // 20261029 ZJH 说清只收 8 位
    CHECK(ctx.strError.contains(QStringLiteral("uint2")));                     // 20261029 ZJH 点名这张是什么类型
    CHECK(std::isnan(res(t16, "clipHigh")));                                   // 20261029 ZJH 读数留开头清好的 NaN
    CHECK_FALSE(t16.scalar("质量.ok")[0].toBool());                            // 20261029 ZJH 不通过
}

// 20261029 ZJH 审核 P3b2（P3b1 报的相邻问题；主控裁定口径）：多通道 8 位彩图。修前 intensity / min_max_gray / sobel 之后的 intensity
// 都只看第 1 通道，threshold 也只数第 1 通道——蓝通道满屏削顶读出「零削顶、亮度 = 红通道」，过曝的彩图判合格。裁定（不拒收：
// 现场彩色相机直连本节点时升级后不至于整站停判）：削顶按「像素任一通道 ≥ highLevel」计、压黑按「像素所有通道 ≤ lowLevel」计
//（两者都 = 各通道逐像素取最大合成一张再阈值）；亮度 / 标准差 / 对比度 / 清晰度按 Rgb1ToGray 的亮度灰度图算。非 8 位照旧拒收（A5-7）
TEST_CASE("成像质量 P3b2: 彩图削顶按任一通道、压黑按所有通道，亮度 / 对比度 / 清晰度按灰度图——蓝通道满屏削顶判出 100%") {
    ToolRegistry registry;                                                     // 20261029 ZJH 本用例独占的注册表
    std::unique_ptr<ITool> pTool = loadIq(registry);                           // 20261029 ZJH 被测实例
    REQUIRE(pTool);
    QString strErr;                                                            // 20261029 ZJH applyParams 的拒绝原因
    ParamSet ps;                                                               // 20261029 ZJH 整幅 ROI、削顶 250 起、压黑 5 以下、超 1% 不合格
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 20.0}, {"c1", 20.0}, {"r2", 491.0}, {"c2", 491.0}});
    ps.set("highLevel", 250); ps.set("lowLevel", 5);
    ps.set("clipHighMax", 1.0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    // 20261029 ZJH 跑一张图（自建上下文：要读状态与报文）
    auto fnRun = [&pTool](const HImage& img, ResultTable* pTable) {
        pTable->setImage("图像源", "image", img);                              // 20261029 ZJH 输入图
        RunContext rc; rc.pTable = pTable;
        ToolContext ctx(rc); ctx.strNode = "质量";
        const ToolStatus st = pTool->run(ctx);                                 // 20261029 ZJH 跑一帧
        INFO(ctx.strError.toStdString());                                      // 20261029 ZJH 失败时带上报文
        CHECK(st == ToolStatus::Ok);                                           // 20261029 ZJH 彩图照常出数（不拒收）
    };
    // ---- ① 三通道：R、G 是条纹（有反差、没削顶），B 满屏 255 ----
    const HImage imgR = stripes(40.0, 80.0, 8);                                // 20261029 ZJH 红：暗 40 / 亮 80
    const HImage imgG = stripes(100.0, 140.0, 8);                              // 20261029 ZJH 绿：暗 100 / 亮 140
    HImage imgB; imgB.GenImageConst("byte", 512, 512); imgB = imgB.ScaleImage(0.0, 255.0);   // 20261029 ZJH 蓝：满屏 255
    const HImage imgRgb = imgR.Compose3(imgG, imgB);                           // 20261029 ZJH 合成三通道
    ResultTable tRgb; fnRun(imgRgb, &tRgb);                                    // 20261029 ZJH 彩图：被测
    ResultTable tGray; fnRun(imgRgb.Rgb1ToGray(), &tGray);                     // 20261029 ZJH 同图的亮度灰度版：亮度 / 对比度 / 清晰度的期望值
    INFO("彩图：削顶 " << res(tRgb, "clipHigh") << "%，亮度 " << res(tRgb, "mean") << "（灰度版 " << res(tGray, "mean") << "），清晰度 "
         << res(tRgb, "sharpness") << "（灰度版 " << res(tGray, "sharpness") << "），对比度 " << res(tRgb, "contrast") << "（灰度版 " << res(tGray, "contrast") << "）");
    CHECK(res(tRgb, "clipHigh") == doctest::Approx(100.0).epsilon(0.001));    // 20261029 ZJH 每个像素的蓝通道都顶在 255：削顶 100%（修前 0%）
    CHECK_FALSE(tRgb.scalar("质量.ok")[0].toBool());                           // 20261029 ZJH 过曝判 NG（修前判合格）
    CHECK(res(tRgb, "clipLow") == doctest::Approx(0.0).scale(1.0));           // 20261029 ZJH 没有压黑
    CHECK(res(tRgb, "mean") == doctest::Approx(res(tGray, "mean")).epsilon(1e-9));             // 20261029 ZJH 亮度 = 灰度版（修前 = 红通道）
    CHECK(res(tRgb, "deviation") == doctest::Approx(res(tGray, "deviation")).epsilon(1e-9));   // 20261029 ZJH 标准差 = 灰度版
    CHECK(res(tRgb, "sharpness") == doctest::Approx(res(tGray, "sharpness")).epsilon(1e-9));   // 20261029 ZJH 清晰度 = 灰度版
    CHECK(res(tRgb, "contrast") == doctest::Approx(res(tGray, "contrast")).epsilon(1e-9));     // 20261029 ZJH 对比度 = 灰度版
    CHECK(res(tGray, "sharpness") > 0.0);                                      // 20261029 ZJH 前提：灰度版有条纹（清晰度非零）
    // ---- ② 压黑按「所有通道 ≤ lowLevel」：左半三通道都是 3，右半只有红是 3（绿 / 蓝 100）——只有左半算压黑 ----
    HImage imgDark; imgDark.GenImageConst("byte", 512, 512); imgDark = imgDark.ScaleImage(0.0, 3.0);   // 20261029 ZJH 整幅 3
    HRegion hoRight; hoRight.GenRectangle1(0.0, 256.0, 511.0, 511.0);         // 20261029 ZJH 右半
    const HImage imgGB = imgDark.PaintRegion(hoRight, 100.0, "fill");         // 20261029 ZJH 绿 / 蓝：左 3、右 100
    ResultTable tLow; fnRun(imgDark.Compose3(imgGB, imgGB), &tLow);           // 20261029 ZJH 红整幅 3
    INFO("压黑 " << res(tLow, "clipLow") << "%，削顶 " << res(tLow, "clipHigh") << "%");
    CHECK(res(tLow, "clipLow") == doctest::Approx(50.0).epsilon(0.001));      // 20261029 ZJH ROI 左右各 236 列：只有左半算（修前按红通道是 100%）
    CHECK(res(tLow, "clipHigh") == doctest::Approx(0.0).scale(1.0));          // 20261029 ZJH 没有削顶
}
