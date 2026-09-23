// 20260923 ZJH 光度立体（用户 09-22：「现场有高低差，这个算法可以在视野内让成像完全一致进行检测」）。
//
// **覆盖策略**：算子本身属 HALCON 3D Metrology 模块，不在 Foundation 授权里。
// 这份用例分成两层：
//   · **参数层**（拆键、跨键校验、往返）——纯逻辑，任何机器上都必跑，是本文件的主体；
//   · **算子层**——真调 HALCON，**硬判必须 Ok**。
//
// 20260923 ZJH 算子层的判据改过一次，理由记在这里：第一版写的是「成功**或**许可错误都算过」
// （担心没有 3D Metrology 授权的机器上会红）。结果它把一个真 bug 放了过去——
// 参数里的 `frankot_chellappa` 根本不在 HALCON 的合法取值表里，算子每次都失败，用例照样绿。
// **判据宽到能容下缺陷，就不是判据了。** 本机实测两个算子都跑得通，遂改成硬判。
// 若将来换到没有该模块授权的机器上，正确做法是把这两条标 skip，**不是**把判据放宽回去。
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <QVariantMap>
#include <HalconCpp.h>
using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;

namespace {
std::unique_ptr<ITool> loadPhotometric(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("PhotometricStereo"));
}
// 20260923 ZJH 造一张"被某个方向的光照着的球面"：亮度 = 光向与法线的点积（朗伯），
// 正是光度立体假定的成像模型。四个方向各造一张，理论上能反解回法线。
// 用 GenImageConst + 逐像素算太慢，改用 HALCON 的梯度图案近似——
// 对本用例够用：我们验的是"链路通不通、输出是不是那几张图"，不是反解精度
HImage litSphere(double dTiltDeg) {
    // 一个左右/上下线性渐变的组合，方向由 tilt 决定——够模拟"换个方向打光，明暗就换一边"
    const double dRad = dTiltDeg * 3.14159265358979323846 / 180.0;
    HImage img;
    img.GenImageConst("byte", 128, 128);
    // ramp1 沿列、ramp2 沿行，按 tilt 加权合成
    HImage col = HImage("byte", 128, 128);
    col.GenImageSurfaceFirstOrder("byte", std::cos(dRad) * 1.2, -std::sin(dRad) * 1.2,
                                  128.0, 64.0, 64.0, 128, 128);
    return col;
}
}   // namespace

TEST_CASE("光度立体 参数层: 逗号分隔的图键与光向角，跨键个数必须一致") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadPhotometric(registry);
    REQUIRE_MESSAGE(pTool, "PhotometricStereo 插件没装上——检查 quartz_tool_photometric 是否进了依赖表");
    CHECK(pTool->typeName() == "PhotometricStereo");
    CHECK(pTool->displayName() == QStringLiteral("光度立体"));

    ParamSet ps;
    QString strErr;

    SUBCASE("四个光向的正常配法：过") {
        ps.set("imageFrom", QStringLiteral("光1.image,光2.image,光3.image,光4.image"));
        ps.set("slants", QStringLiteral("45,45,45,45"));
        ps.set("tilts", QStringLiteral("0,90,180,270"));
        CHECK_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    }

    SUBCASE("**少于 3 张一律拒**——方程组根本解不出来") {
        ps.set("imageFrom", QStringLiteral("光1.image,光2.image"));
        ps.set("slants", QStringLiteral("45,45"));
        ps.set("tilts", QStringLiteral("0,90"));
        CHECK_FALSE(pTool->applyParams(ps, &strErr));
        CHECK(strErr.contains(QStringLiteral("至少要 3 张")));
    }

    SUBCASE("**图数与角度数对不上要当场说清楚**，不能等到运行期才炸") {
        ps.set("imageFrom", QStringLiteral("光1.image,光2.image,光3.image,光4.image"));
        ps.set("slants", QStringLiteral("45,45,45"));       // 少一个
        ps.set("tilts", QStringLiteral("0,90,180,270"));
        CHECK_FALSE(pTool->applyParams(ps, &strErr));
        CHECK(strErr.contains(QStringLiteral("一样多")));
    }

    SUBCASE("角度里混进非数字：整体拒，不做「能解析几个算几个」") {
        // 打字错 45→4o 不该默默变成"3 个光源里只有 2 个有效"——
        // 光度立体对光向数量与顺序极敏感，少一个方向可能就让方程组奇异
        ps.set("imageFrom", QStringLiteral("光1.image,光2.image,光3.image"));
        ps.set("slants", QStringLiteral("45,4o,45"));
        ps.set("tilts", QStringLiteral("0,120,240"));
        CHECK_FALSE(pTool->applyParams(ps, &strErr));
        CHECK(strErr.contains(QStringLiteral("不是一个角度数值")));
    }

    SUBCASE("尾逗号与空格不该算成一个空图键") {
        ps.set("imageFrom", QStringLiteral(" 光1.image , 光2.image , 光3.image , "));
        ps.set("slants", QStringLiteral("45,45,45"));
        ps.set("tilts", QStringLiteral("0,120,240"));
        CHECK_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    }

    SUBCASE("免标定档：不看角度，个数对不上也放行") {
        // 刚打开这个开关时那两个角度框根本不该管他，被一句「角度个数对不上」拦住很莫名
        ps.set("imageFrom", QStringLiteral("光1.image,光2.image,光3.image"));
        ps.set("slants", QStringLiteral("45"));
        ps.set("tilts", QStringLiteral("0"));
        ps.set("uncalibrated", true);
        CHECK_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    }
}

TEST_CASE("光度立体 参数层: 每个声明过的键都必须能存盘再读回来") {
    // 20260923 ZJH 与 TestFitLine 那条同一个理由：09-22 给拟合直线加 outputProfile 时
    // 只改了 specs 与 fromSet、漏了 toJson，界面上勾得上、存盘再开就没了。
    // 遍历 paramSpecs() 而不是写死键名，将来加键自动覆盖
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadPhotometric(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("imageFrom", QStringLiteral("a.image,b.image,c.image"));
    ps.set("slants", QStringLiteral("30,40,50"));
    ps.set("tilts", QStringLiteral("10,130,250"));
    ps.set("uncalibrated", true);
    ps.set("resultType", QStringLiteral("albedo"));
    // 20260923 ZJH 用 **rft_cyclic**（合法取值之一）而不是缺省的 poisson：
    // 往返用例的每个键都要取成**与缺省不同**的值，否则即使 toJson 漏写，
    // 读回来也会因为 validate 填缺省而"碰巧相等"，用例就照不出问题。
    // （这里原本写的是 frankot_chellappa——那是个根本不合法的值，已随枚举一并订正）
    ps.set("reconMethod", QStringLiteral("rft_cyclic"));
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());

    QJsonObject saved;
    pTool->save(saved);
    std::unique_ptr<ITool> pBack = registry.create(QStringLiteral("PhotometricStereo"));
    REQUIRE(pBack);
    pBack->load(saved);
    QJsonObject again;
    pBack->save(again);

    for (const ParamSpec& spec : pTool->paramSpecs()) {
        if (spec.type == ParamType::Button) continue;
        CAPTURE(spec.strKey.toStdString());
        CHECK_MESSAGE(saved.contains(spec.strKey), "这个键声明过却没被 toJson 写出去：存盘再打开就会丢");
        CHECK(saved.value(spec.strKey) == again.value(spec.strKey));
    }
}

TEST_CASE("光度立体 运行层: 缺图与图幅不一致要点名说清楚") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadPhotometric(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("imageFrom", QStringLiteral("光1.image,光2.image,光3.image"));
    ps.set("slants", QStringLiteral("45,45,45"));
    ps.set("tilts", QStringLiteral("0,120,240"));
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));

    SUBCASE("少接一路光源：**点名是哪一个**，不要笼统说输入图不全") {
        ResultTable table;
        table.setImage("光1", "image", litSphere(0));
        table.setImage("光2", "image", litSphere(120));
        // 光3 没接
        RunContext rc; rc.pTable = &table;
        ToolContext ctx(rc); ctx.strNode = "立体";
        CHECK(pTool->run(ctx) == ToolStatus::BadInput);
        CHECK(ctx.strError.contains(QStringLiteral("光3.image")));
    }

    SUBCASE("图幅不一致：说清楚是第几张、两边各多大") {
        ResultTable table;
        table.setImage("光1", "image", litSphere(0));
        table.setImage("光2", "image", litSphere(120));
        HImage small; small.GenImageConst("byte", 64, 64);
        table.setImage("光3", "image", small);
        RunContext rc; rc.pTable = &table;
        ToolContext ctx(rc); ctx.strNode = "立体";
        CHECK(pTool->run(ctx) == ToolStatus::BadInput);
        CHECK(ctx.strError.contains(QStringLiteral("第 3 张")));
        CHECK(ctx.strError.contains(QStringLiteral("不一致")));
    }
}

TEST_CASE("光度立体 算子层: 真跑一遍，硬判必须 Ok") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadPhotometric(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("imageFrom", QStringLiteral("光1.image,光2.image,光3.image,光4.image"));
    ps.set("slants", QStringLiteral("45,45,45,45"));
    ps.set("tilts", QStringLiteral("0,90,180,270"));
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));

    ResultTable table;
    table.setImage("光1", "image", litSphere(0));
    table.setImage("光2", "image", litSphere(90));
    table.setImage("光3", "image", litSphere(180));
    table.setImage("光4", "image", litSphere(270));
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "立体";
    const ToolStatus st = pTool->run(ctx);

    // 20260923 ZJH **硬判必须跑通**，不再写成"成功或许可错误都算过"。
    // 第一版就是那么写的，结果把一个真 bug 放了过去——参数里的 frankot_chellappa 根本不在
    // HALCON 的合法取值表里（只有 poisson / fft_cyclic / rft_cyclic），算子每次都失败，
    // 而用例照样绿。**判据宽到能容下缺陷，就不是判据了。**
    // 本机实测两个算子都跑得通（3D Metrology 有授权）；若换到没授权的机器上这条会红，
    // 那时的正确做法是把它标 skip，而不是把判据放宽回去
    CAPTURE(ctx.strError.toStdString());
    REQUIRE(st == ToolStatus::Ok);
    CHECK(table.hasImage(QStringLiteral("立体.albedo")));   // 用户要的那一张
    CHECK(table.hasImage(QStringLiteral("立体.height")));
    CHECK(table.scalar("立体.usedImages")[0].toInt() == 4);
    CHECK(table.scalar("立体.ok")[0].toBool());
}

// 20260923 ZJH **每个枚举取值都要能真跑**。由来：reconMethod 的第一版里有个
// frankot_chellappa，是我照印象写的，HALCON 根本不认（文档 List of values 只有三项）。
// 界面上摆一个选了必然报错的选项，比少一个选项糟得多——用户会以为是自己的图有问题。
// 这条把两个枚举的**每一个取值**都真跑一遍，将来再加取值也自动被覆盖
TEST_CASE("光度立体: 枚举里每一个取值都必须真的跑得通") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadPhotometric(registry);
    REQUIRE(pTool);
    ResultTable table;
    table.setImage("光1", "image", litSphere(0));
    table.setImage("光2", "image", litSphere(90));
    table.setImage("光3", "image", litSphere(180));
    table.setImage("光4", "image", litSphere(270));

    for (const ParamSpec& spec : pTool->paramSpecs()) {
        if (spec.type != ParamType::Enum) continue;
        for (const QVariant& varVal : spec.lstEnumValue) {
            CAPTURE(spec.strKey.toStdString());
            CAPTURE(varVal.toString().toStdString());
            ParamSet ps;
            ps.set("imageFrom", QStringLiteral("光1.image,光2.image,光3.image,光4.image"));
            ps.set("slants", QStringLiteral("45,45,45,45"));
            ps.set("tilts", QStringLiteral("0,90,180,270"));
            ps.set(spec.strKey, varVal);
            QString strErr;
            REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
            RunContext rc; rc.pTable = &table;
            ToolContext ctx(rc); ctx.strNode = "立体";
            const ToolStatus st2 = pTool->run(ctx);
            CAPTURE(ctx.strError.toStdString());
            CHECK_MESSAGE(st2 == ToolStatus::Ok, "这个枚举取值 HALCON 不认——界面上不该摆出来");
        }
    }
}
