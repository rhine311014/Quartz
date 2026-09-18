// 20260918 ZJH P3 图像运算（用户 09-18 对照参考软件 XXVision）。用例钉五件事：
//   ① 五种运算各自**真的按自己的定义在算**——用两张灰度已知的常数图，每种运算的结果灰度都是手算出来的；
//   ② 相乘那一档的 1/255：拿二值图当掩模时，掩模内的灰度要**保持原值**，不是饱和成全白；
//   ③ 尺寸不同时**拒绝**而不是悄悄缩放，且报出的话里两边图幅都在；
//   ④ 两张图指向同一个键时当场拒绝（结果恒定 = 静默错）；缺图 B 报的是 ConfigError 不是"没输入"；
//   ⑤ 判定按结果均值走，JSON 往返。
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

std::unique_ptr<ITool> loadImageMath(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("ImageMath"));
}

// 20260918 ZJH 常数图：整幅同一个灰度。结果均值就等于"那一步算术的答案"，可以逐条手算核对
HImage constImage(double dGray, Hlong nW = 100, Hlong nH = 80) {
    HImage img;
    img.GenImageConst("byte", nW, nH);
    return img.ScaleImage(0.0, dGray);
}

// 跑一次，返回结果图的均值；两张图分别挂在「甲.image」「乙.image」上
double runMean(ITool* pTool, const QString& strOp, const HImage& imgA, const HImage& imgB,
               ToolStatus* pStatus = nullptr, QString* pErrOut = nullptr,
               double dWa = 0.5, double dWb = 0.5, double dOff = 0.0) {
    ResultTable table;
    table.setImage(QStringLiteral("甲"), QStringLiteral("image"), imgA);
    table.setImage(QStringLiteral("乙"), QStringLiteral("image"), imgB);
    ParamSet ps;
    ps.set(QStringLiteral("imageFrom"), QStringLiteral("甲.image"));
    ps.set(QStringLiteral("imageFromB"), QStringLiteral("乙.image"));
    ps.set(QStringLiteral("op"), strOp);
    ps.set(QStringLiteral("weightA"), dWa);
    ps.set(QStringLiteral("weightB"), dWb);
    ps.set(QStringLiteral("offset"), dOff);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("图像运算");
    const ToolStatus st = pTool->run(ctx);
    if (pStatus) *pStatus = st;
    if (pErrOut) *pErrOut = ctx.strError;
    const QVariantList lst = table.scalar(ResultTable::keyOf(QStringLiteral("图像运算"), QStringLiteral("mean")));
    return lst.isEmpty() ? -1.0 : lst.first().toDouble();
}

}   // namespace

TEST_CASE("ImageMath 09-18: 五种运算的结果都对得上手算") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadImageMath(registry);
    REQUIRE(pTool);
    const HImage imgA = constImage(180.0);      // A 亮
    const HImage imgB = constImage(60.0);       // B 暗

    // 绝对值差：|180 − 60| = 120，**谁减谁都一样**——这正是它比 sub 稳的地方
    CHECK(runMean(pTool.get(), QStringLiteral("absdiff"), imgA, imgB) == doctest::Approx(120.0));
    CHECK(runMean(pTool.get(), QStringLiteral("absdiff"), imgB, imgA) == doctest::Approx(120.0));

    // 相减：A−B = 120；反过来 B−A 在 byte 图上被截到 0——"只要 A 比 B 亮的部分"就是这个语义
    CHECK(runMean(pTool.get(), QStringLiteral("sub"), imgA, imgB) == doctest::Approx(120.0));
    CHECK(runMean(pTool.get(), QStringLiteral("sub"), imgB, imgA) == doctest::Approx(0.0));

    // 相加：180 + 60 = 240，没到 255，不饱和
    CHECK(runMean(pTool.get(), QStringLiteral("add"), imgA, imgB) == doctest::Approx(240.0));

    // 加权融合：180×0.5 + 60×0.5 = 120；换权重与偏移之后 180×1.0 + 60×0.0 + 10 = 190
    CHECK(runMean(pTool.get(), QStringLiteral("weighted"), imgA, imgB) == doctest::Approx(120.0));
    CHECK(runMean(pTool.get(), QStringLiteral("weighted"), imgA, imgB, nullptr, nullptr, 1.0, 0.0, 10.0)
          == doctest::Approx(190.0));
}

TEST_CASE("ImageMath 09-18: 相乘当掩模用——掩模内保持原灰度，不是饱和成全白") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadImageMath(registry);
    REQUIRE(pTool);

    // 20260918 ZJH 这一条钉的是 MultImage 的 1/255：掩模是 0/255 的二值图，
    // 乘完之后掩模内该**还是 180**。少了这个 1/255，180×255 会溢出饱和成 255（全白），
    // 灰度信息全丢——那样"按区域裁灰度"这个用法就废了
    const HImage imgA = constImage(180.0);
    const HImage imgMaskAll = constImage(255.0);
    CHECK(runMean(pTool.get(), QStringLiteral("mult"), imgA, imgMaskAll) == doctest::Approx(180.0));

    // 掩模全 0：结果全黑
    CHECK(runMean(pTool.get(), QStringLiteral("mult"), imgA, constImage(0.0)) == doctest::Approx(0.0));

    // 半幅掩模：左半 255、右半 0。结果均值 = 180 × 半幅占比 = 90
    HImage imgMaskHalf = constImage(0.0);
    HRegion regLeft;
    regLeft.GenRectangle1(0.0, 0.0, 79.0, 49.0);          // 行 0..79、列 0..49（整幅 100×80 的左半）
    imgMaskHalf = imgMaskHalf.PaintRegion(regLeft, 255.0, HTuple("fill"));
    CHECK(runMean(pTool.get(), QStringLiteral("mult"), imgA, imgMaskHalf) == doctest::Approx(90.0));
}

TEST_CASE("ImageMath 09-18: 尺寸不同拒绝算而不是悄悄缩放，话里两边图幅都在") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadImageMath(registry);
    REQUIRE(pTool);

    ToolStatus st = ToolStatus::Ok;
    QString strErr;
    runMean(pTool.get(), QStringLiteral("absdiff"), constImage(180.0, 100, 80),
            constImage(60.0, 120, 80), &st, &strErr);
    CHECK(st == ToolStatus::BadInput);
    // 20260918 ZJH 两边图幅都要出现在错误里：只说"尺寸不同"的话，用户还得自己去两个节点里翻
    CHECK(strErr.contains(QStringLiteral("100")));
    CHECK(strErr.contains(QStringLiteral("120")));
}

TEST_CASE("ImageMath 09-18: 配置错与缺图分别报；判定按结果均值；JSON 往返") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadImageMath(registry);
    REQUIRE(pTool);
    QString strErr;

    // 两张图指向同一个键 → 结果恒定 → 当场拒绝（这是参数校验，连跑都不该跑）
    ParamSet psSame;
    psSame.set(QStringLiteral("imageFrom"), QStringLiteral("甲.image"));
    psSame.set(QStringLiteral("imageFromB"), QStringLiteral("甲.image"));
    CHECK_FALSE(pTool->applyParams(psSame, &strErr));
    CHECK(strErr.contains(QStringLiteral("同一个键")));

    // 图 B 没填 → ConfigError（是"没配"，不是"上游没给"），这两者用户的处置动作不同
    ParamSet psNoB;
    psNoB.set(QStringLiteral("imageFrom"), QStringLiteral("甲.image"));
    psNoB.set(QStringLiteral("imageFromB"), QString());
    REQUIRE(pTool->applyParams(psNoB, &strErr));
    {
        ResultTable table;
        table.setImage(QStringLiteral("甲"), QStringLiteral("image"), constImage(100.0));
        RunContext rc;
        rc.pTable = &table;
        ToolContext ctx(rc);
        ctx.strNode = QStringLiteral("图像运算");
        CHECK(pTool->run(ctx) == ToolStatus::ConfigError);
        CHECK(ctx.strError.contains(QStringLiteral("图像 B")));
    }
    // 图 B 配了但上游没产出 → BadInput，且话里点名那个键
    ParamSet psMissing;
    psMissing.set(QStringLiteral("imageFrom"), QStringLiteral("甲.image"));
    psMissing.set(QStringLiteral("imageFromB"), QStringLiteral("丙.image"));
    REQUIRE(pTool->applyParams(psMissing, &strErr));
    {
        ResultTable table;
        table.setImage(QStringLiteral("甲"), QStringLiteral("image"), constImage(100.0));
        RunContext rc;
        rc.pTable = &table;
        ToolContext ctx(rc);
        ctx.strNode = QStringLiteral("图像运算");
        CHECK(pTool->run(ctx) == ToolStatus::BadInput);
        CHECK(ctx.strError.contains(QStringLiteral("丙.image")));
    }

    // 判定：绝对值差 120，上限卡 50 该判 NG、卡 200 该判 OK
    for (const auto& pr : {std::make_pair(50.0, false), std::make_pair(200.0, true)}) {
        ResultTable table;
        table.setImage(QStringLiteral("甲"), QStringLiteral("image"), constImage(180.0));
        table.setImage(QStringLiteral("乙"), QStringLiteral("image"), constImage(60.0));
        ParamSet ps;
        ps.set(QStringLiteral("imageFrom"), QStringLiteral("甲.image"));
        ps.set(QStringLiteral("imageFromB"), QStringLiteral("乙.image"));
        ps.set(QStringLiteral("op"), QStringLiteral("absdiff"));
        ps.set(QStringLiteral("meanMax"), pr.first);
        REQUIRE(pTool->applyParams(ps, &strErr));
        RunContext rc;
        rc.pTable = &table;
        ToolContext ctx(rc);
        ctx.strNode = QStringLiteral("图像运算");
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        const QVariantList lstOk = table.scalar(ResultTable::keyOf(QStringLiteral("图像运算"), QLatin1String(kFieldOk)));
        REQUIRE_FALSE(lstOk.isEmpty());
        CHECK(lstOk.first().toBool() == pr.second);
    }

    // JSON 往返
    ParamSet psFull;
    psFull.set(QStringLiteral("imageFrom"), QStringLiteral("甲.image"));
    psFull.set(QStringLiteral("imageFromB"), QStringLiteral("乙.image"));
    psFull.set(QStringLiteral("op"), QStringLiteral("weighted"));
    psFull.set(QStringLiteral("weightA"), 0.7);
    psFull.set(QStringLiteral("weightB"), 0.3);
    psFull.set(QStringLiteral("offset"), 5.0);
    REQUIRE(pTool->applyParams(psFull, &strErr));
    QJsonObject o;
    pTool->save(o);
    CHECK(o.value(QStringLiteral("op")).toString() == QStringLiteral("weighted"));
    CHECK(o.value(QStringLiteral("weightA")).toDouble() == doctest::Approx(0.7));
    CHECK(o.value(QStringLiteral("imageFromB")).toString() == QStringLiteral("乙.image"));
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("ImageMath"));
    REQUIRE(pOther);
    pOther->load(o);
    QJsonObject o2;
    pOther->save(o2);
    CHECK(o2 == o);
}
