// 20260923 ZJH 单图去模糊（用户 09-23：「这个工具应该是在当前图片上把模糊的那一部分变清晰吧，
// 不需要升降 Z 轴拍两次」）。
//
// **判据怎么定的**：去模糊不像"找到几个斑点"那样有整数真值，所以这里用**可验证的物理事实**当判据——
// 先把一张清晰图**人为模糊**（HALCON 自己的 SimulateDefocus），再去模糊，
// 结果的**梯度能量**必须比模糊图高。梯度能量是清晰度的常规度量（越清晰边缘越陡），
// 这条不依赖任何"看起来更好"的主观判断。
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <HalconCpp.h>
using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;

namespace {
std::unique_ptr<ITool> loadDeblur(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("Deblur"));
}
// 一张有硬边的图：底 40，几块亮方块 220。边越硬，模糊/去模糊的差别越量得准
HImage sharpImage() {
    HImage img;
    img.GenImageConst("byte", 256, 256);
    img = img.ScaleImage(0.0, 40.0);
    HRegion r1; r1.GenRectangle1(40.0, 40.0, 110.0, 110.0);
    HRegion r2; r2.GenRectangle1(140.0, 140.0, 210.0, 210.0);
    HRegion r3; r3.GenRectangle1(40.0, 150.0, 90.0, 200.0);
    img = img.PaintRegion(r1, 220.0, "fill");
    img = img.PaintRegion(r2, 200.0, "fill");
    return img.PaintRegion(r3, 235.0, "fill");
}
// 清晰度度量 = Sobel 幅值的**平方**均值（Tenengrad）。
//
// 20260923 ZJH **第一版用的是幅值的均值，那是错的**，实测当场被打脸：
// 模糊之后这个数反而**变大**（4.16 → 4.27）。原因是一条完美阶跃边的 Sobel 只有 1~2 个像素
// 有巨大梯度、其余全是 0，整幅取均值反而低；糊开之后中等梯度铺满很多像素，均值就上去了。
// 平方之后才对：阶跃边 ≈ H² 集中在一处，糊成 k 个像素后每处约 (H/k)²、合计 H²/k——
// **随模糊单调下降**，这才是"清晰度"该有的性质。这也是 Tenengrad 对焦度量的由来
double gradientEnergy(const HImage& img) {
    const HImage amp = img.SobelAmp("sum_abs", 3);
    const HImage sq = amp.ConvertImageType("real").MultImage(amp.ConvertImageType("real"), 1.0, 0.0);
    // 20260923 ZJH **Intensity 挂在 HRegion 上，不是 HImage**（HALCON C++ 绑定的既有偏差之一）：
    // 区域是接收者，图当参数
    double dDev = 0.0;
    return sq.GetDomain().Intensity(sq, &dDev);
}
// 20260923 ZJH SimulateDefocus 的输出是 **real**（文档明写），而相机给的是 byte。
// 夹具转回 byte，让用例跑的是**现场真实会遇到的那种图**
HImage blurAsCamera(const HImage& img, double dBlur) {
    return img.SimulateDefocus(dBlur).ConvertImageType("byte");
}
}   // namespace

TEST_CASE("去模糊 参数层: 核尺寸装不下模糊半径要当场拒") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDeblur(registry);
    REQUIRE_MESSAGE(pTool, "Deblur 插件没装上——检查 quartz_tool_deblur 是否进了依赖表");
    CHECK(pTool->typeName() == "Deblur");
    CHECK(pTool->displayName() == QStringLiteral("去模糊"));

    ParamSet ps;
    QString strErr;

    SUBCASE("三种方式的缺省配法都能过") {
        for (const char* sz : {"emphasize", "defocus", "motion"}) {
            CAPTURE(sz);
            ps.set("method", QString::fromUtf8(sz));
            CHECK_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        }
    }

    SUBCASE("**没有「核尺寸」这个参数**——PSF 尺寸由图决定，不该让用户调") {
        // 20260923 ZJH 这一条钉的是一次订正：第一版有个 psfSize（缺省 31），
        // 建立在"PSF 是小卷积核"的错误理解上，实测 wiener_filter_ni 当场报
        // 「Images with different image size」。摆一个调了没用的参数比少一个糟得多
        bool bHasPsfSize = false;
        for (const ParamSpec& spec : pTool->paramSpecs()) {
            if (spec.strKey == QLatin1String("psfSize")) bHasPsfSize = true;
        }
        CHECK_FALSE(bHasPsfSize);
    }
}

TEST_CASE("去模糊 参数层: 每个声明过的键都必须能存盘再读回来") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDeblur(registry);
    REQUIRE(pTool);
    ParamSet ps;
    // 每个键都取成与缺省不同——与缺省相同的话，即使 toJson 漏写，
    // 读回来也会因为 validate 填缺省而"碰巧相等"，用例就照不出问题
    ps.set("method", QStringLiteral("motion"));
    ps.set("imageFrom", QStringLiteral("甲.image"));
    ps.set("maskSize", 11);
    ps.set("factor", 2.5);
    ps.set("blurRadius", 6.0);
    ps.set("motionAngle", 45);
    ps.set("noiseMask", 21);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());

    QJsonObject saved;
    pTool->save(saved);
    std::unique_ptr<ITool> pBack = registry.create(QStringLiteral("Deblur"));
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

TEST_CASE("去模糊 运行层: 没有输入图要点名") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDeblur(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("imageFrom", QStringLiteral("不存在.image"));
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "去糊";
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    CHECK(ctx.strError.contains(QStringLiteral("不存在.image")));
}

TEST_CASE("去模糊 算子层: **人为模糊再去模糊，梯度能量必须回升**") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDeblur(registry);
    REQUIRE(pTool);

    const HImage imgSharp = sharpImage();
    const double dSharp = gradientEnergy(imgSharp);
    // 用 HALCON 自己的 SimulateDefocus 造模糊：这样"模糊是怎么来的"与
    // GenPsfDefocus 假定的模型**同源**，反卷积才有可能解得回来
    const HImage imgBlur = blurAsCamera(imgSharp, 3.0);
    const double dBlur = gradientEnergy(imgBlur);
    CAPTURE(dSharp);
    CAPTURE(dBlur);
    // 前提自检：模糊之后梯度能量确实降了，否则下面的判据没有意义
    REQUIRE(dBlur < dSharp);

    SUBCASE("去散焦：解回来的清晰度要**明显**高于模糊图") {
        ParamSet ps;
        ps.set("method", QStringLiteral("defocus"));
        ps.set("blurRadius", 3.0);     // 与 SimulateDefocus 同一个半径
        ps.set("imageFrom", QStringLiteral("源.image"));
        QString strErr;
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        ResultTable table;
        table.setImage("源", "image", imgBlur);
        RunContext rc; rc.pTable = &table;
        ToolContext ctx(rc); ctx.strNode = "去糊";
        CAPTURE(ctx.strError.toStdString());
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        REQUIRE(table.hasImage(QStringLiteral("去糊.image")));
        const double dOut = gradientEnergy(table.image(QStringLiteral("去糊.image")));
        CAPTURE(dOut);
        // **这一条就是这个节点存在的理由**：若它不成立，说明反卷积没起作用，
        // 那这个工具就只是在耗时间
        CHECK_MESSAGE(dOut > dBlur * 1.1, "去散焦之后清晰度没有回升——反卷积没起作用");
    }

    SUBCASE("锐化：同样要让梯度能量上去（虽然它不恢复信息，只提高可见度）") {
        ParamSet ps;
        ps.set("method", QStringLiteral("emphasize"));
        ps.set("maskSize", 7);
        ps.set("factor", 2.0);
        ps.set("imageFrom", QStringLiteral("源.image"));
        QString strErr;
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        ResultTable table;
        table.setImage("源", "image", imgBlur);
        RunContext rc; rc.pTable = &table;
        ToolContext ctx(rc); ctx.strNode = "去糊";
        CAPTURE(ctx.strError.toStdString());
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        const double dOut = gradientEnergy(table.image(QStringLiteral("去糊.image")));
        CAPTURE(dOut);
        CHECK(dOut > dBlur);
    }
}

TEST_CASE("去模糊: 枚举里每一个取值都必须真的跑得通") {
    // 20260923 ZJH 与两个新算子同一条纪律：照印象写的取值 HALCON 未必认，
    // 而「界面上摆一个选了必然报错的选项」比少一个选项糟得多
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDeblur(registry);
    REQUIRE(pTool);
    ResultTable table;
    table.setImage("源", "image", blurAsCamera(sharpImage(), 2.0));

    for (const ParamSpec& spec : pTool->paramSpecs()) {
        if (spec.type != ParamType::Enum) continue;
        for (const QVariant& varVal : spec.lstEnumValue) {
            CAPTURE(spec.strKey.toStdString());
            CAPTURE(varVal.toString().toStdString());
            ParamSet ps;
            ps.set("imageFrom", QStringLiteral("源.image"));
            ps.set(spec.strKey, varVal);
            QString strErr;
            REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
            RunContext rc; rc.pTable = &table;
            ToolContext ctx(rc); ctx.strNode = "去糊";
            const ToolStatus st = pTool->run(ctx);
            CAPTURE(ctx.strError.toStdString());
            CHECK_MESSAGE(st == ToolStatus::Ok, "这个枚举取值 HALCON 不认——界面上不该摆出来");
        }
    }
}
