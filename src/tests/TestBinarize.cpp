// 20260918 ZJH P3 二值化节点（用户 09-18 对照参考软件 XXVision）。用例钉四件事：
//   ① 四种阈值方式各自**真的按自己的定义在分**——合成一张"亮方块 + 暗底"的图，前景面积是算得出来的常数，
//      四种方式都该数出同一个面积（大津法与动态阈值走的是不同代码路径，只有同时钉住才拦得住"某一档没接通"）；
//   ② 产出的确实是一张**二值图**（只有 0 与 255 两个灰度），且与输入同尺寸——下游把 imageFrom 指过来要能直接用；
//   ③ 极性与形态学真的起作用（暗前景数的是另一块面积；开运算能吃掉孤立噪点）；
//   ④ 参数跨键校验（灰度区间上下限写反）与 JSON 往返。
#include <doctest/doctest.h>

#include "CheckItem.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"

#include <QCoreApplication>
#include <QJsonObject>
#include <HalconCpp.h>
#include <cmath>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;

namespace {

std::unique_ptr<ITool> loadBinarize(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("Binarize"));
}

// 20260918 ZJH 合成图：200×200 暗底（灰度 30）+ 中央 60×40 的亮方块（灰度 220）。
// 亮块面积 = 60×40 = 2400，是一个可以手算的常数——四种阈值方式都该数出它
constexpr double kBgGray = 30.0;
constexpr double kFgGray = 220.0;
constexpr Hlong  kW = 200, kH = 200;
constexpr double kFgArea = 60.0 * 40.0;

HImage synthBlock() {
    HImage img;
    img.GenImageConst("byte", kW, kH);
    img = img.ScaleImage(0.0, kBgGray);      // 全图抬到暗底灰度
    HRegion rect;
    rect.GenRectangle1(80.0, 70.0, 119.0, 129.0);   // 行 80..119（40 行）、列 70..129（60 列）
    return img.PaintRegion(rect, kFgGray, HTuple("fill"));
}

// 跑一次并把前景面积取出来；strErr 回传算子写的错误文本
double runArea(ITool* pTool, const ParamSet& ps, const HImage& img, ToolStatus* pStatus = nullptr,
               ResultTable* pTableOut = nullptr) {
    static int s_nSeq = 0;
    ResultTable local;
    ResultTable& table = pTableOut ? *pTableOut : local;
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("二值化");
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    const ToolStatus st = pTool->run(ctx);
    if (pStatus) *pStatus = st;
    ++s_nSeq;
    const QVariantList lst = table.scalar(ResultTable::keyOf(QStringLiteral("二值化"), QStringLiteral("areaFg")));
    return lst.isEmpty() ? std::nan("") : lst.first().toDouble();
}

ParamSet basePs(const QString& strMethod) {
    ParamSet ps;
    ps.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    ps.set(QStringLiteral("method"), strMethod);
    return ps;
}

}   // namespace

TEST_CASE("Binarize 09-18: 四种阈值方式都数出同一块前景（面积是手算常数）") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBinarize(registry);
    REQUIRE(pTool);
    const HImage img = synthBlock();

    // ① 固定阈值：阈值取在两档灰度之间（30 与 220），亮的是前景
    {
        ParamSet ps = basePs(QStringLiteral("fixed"));
        ps.set(QStringLiteral("threshold"), 128.0);
        CHECK(runArea(pTool.get(), ps, img) == doctest::Approx(kFgArea));
    }
    // ② 大津法：直方图是干净的双峰，谷底必然落在两档之间——不给阈值也该数出同一块
    {
        ParamSet ps = basePs(QStringLiteral("otsu"));
        CHECK(runArea(pTool.get(), ps, img) == doctest::Approx(kFgArea));
    }
    // ③ 灰度区间：只要 [150, 255] 这一档
    {
        ParamSet ps = basePs(QStringLiteral("range"));
        ps.set(QStringLiteral("grayMin"), 150.0);
        ps.set(QStringLiteral("grayMax"), 255.0);
        CHECK(runArea(pTool.get(), ps, img) == doctest::Approx(kFgArea));
    }
    // ④ 动态阈值：邻域取得比方块**大**（101），方块自己抬不动局部均值，所以整块都比邻域亮
    // 20260918 ZJH 边界上会有一圈过渡（均值窗跨在边上），所以判"接近"而不是"逐像素相等"：
    // 允许 ±15% 的出入——这一条要证明的是"动态挡确实接通并分出了这块方块"，不是它的边界精度
    {
        ParamSet ps = basePs(QStringLiteral("dynamic"));
        ps.set(QStringLiteral("maskSize"), 101);
        ps.set(QStringLiteral("dynOffset"), 20.0);
        const double dArea = runArea(pTool.get(), ps, img);
        CHECK(dArea > kFgArea * 0.85);
        CHECK(dArea < kFgArea * 1.15);
    }
}

TEST_CASE("Binarize 09-18: 产出的是真二值图（只有 0 与 255）且与输入同尺寸") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBinarize(registry);
    REQUIRE(pTool);
    ParamSet ps = basePs(QStringLiteral("fixed"));
    ps.set(QStringLiteral("threshold"), 128.0);
    ResultTable table;
    ToolStatus st = ToolStatus::Failed;
    runArea(pTool.get(), ps, synthBlock(), &st, &table);
    REQUIRE(st == ToolStatus::Ok);

    const QString strKey = ResultTable::keyOf(QStringLiteral("二值化"), QStringLiteral("image"));
    REQUIRE(table.hasImage(strKey));
    const HImage imgBin = table.image(strKey);
    CHECK(imgBin.Width().L() == kW);      // 下游的 ROI 是按输入图幅画的，输出图幅必须一致
    CHECK(imgBin.Height().L() == kH);
    // 20260918 ZJH 真二值：最小灰度 0、最大灰度 255，中间一个值都没有。用直方图核对
    // ——只判 min/max 的话，一张 0/128/255 三档的图也能蒙混过关
    HTuple htMin, htMax, htRange;
    imgBin.MinMaxGray(imgBin, 0, &htMin, &htMax, &htRange);
    CHECK(htMin[0].D() == doctest::Approx(0.0));
    CHECK(htMax[0].D() == doctest::Approx(255.0));
    HTuple htRel;
    const HTuple htAbs = imgBin.GrayHisto(HRegion(0.0, 0.0, static_cast<double>(kH - 1), static_cast<double>(kW - 1)), &htRel);
    double dOther = 0.0;
    for (Hlong i = 1; i < 255; ++i) dOther += htAbs[i].D();
    CHECK(dOther == doctest::Approx(0.0));   // 0 与 255 之外一个像素都没有

    // 占比读数 = 前景面积 ÷ 图幅
    const QVariantList lstRatio = table.scalar(ResultTable::keyOf(QStringLiteral("二值化"), QStringLiteral("areaRatio")));
    REQUIRE_FALSE(lstRatio.isEmpty());
    CHECK(lstRatio.first().toDouble() == doctest::Approx(kFgArea / (static_cast<double>(kW) * kH)));
}

TEST_CASE("Binarize 09-18: 极性与形态学真的起作用") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBinarize(registry);
    REQUIRE(pTool);
    const HImage img = synthBlock();

    // 暗前景：数的是**底**那一块（总面积 − 亮块）
    ParamSet psDark = basePs(QStringLiteral("fixed"));
    psDark.set(QStringLiteral("threshold"), 128.0);
    psDark.set(QStringLiteral("polarity"), QStringLiteral("dark"));
    CHECK(runArea(pTool.get(), psDark, img) == doctest::Approx(static_cast<double>(kW) * kH - kFgArea));

    // 20260918 ZJH 开运算吃掉孤立噪点：在暗底上点一个半径 2 的亮点，开运算半径 4 之后它该消失，
    // 而 60×40 的方块纹丝不动（它比核大得多）
    HRegion dot;
    dot.GenCircle(20.0, 20.0, 2.0);
    const HImage imgNoisy = img.PaintRegion(dot, kFgGray, HTuple("fill"));
    ParamSet psNoOpen = basePs(QStringLiteral("fixed"));
    psNoOpen.set(QStringLiteral("threshold"), 128.0);
    const double dWithDot = runArea(pTool.get(), psNoOpen, imgNoisy);
    CHECK(dWithDot > kFgArea);            // 噪点确实被算进去了
    ParamSet psOpen = psNoOpen;
    psOpen.set(QStringLiteral("openRadius"), 4.0);
    const double dOpened = runArea(pTool.get(), psOpen, imgNoisy);
    // 20260918 ZJH 不判"恰好等于 2400"：开运算会把方块的**四个直角削圆**——半径 4 的圆塞不进 90° 的角，
    // 每个角损失约 (1 − π/4)·r² ≈ 3.4 px，四个角合计约 14 px（实测掉 12）。这是形态学的题中之义，不是缺陷。
    // 该钉的两件事是：孤立噪点被吃干净（掉的量远不止噪点那十来个像素才叫"没吃干净"），方块主体基本完好
    CHECK(dOpened < dWithDot);                 // 噪点没了
    CHECK(dOpened < kFgArea);                  // 同时四角被削圆
    CHECK(dOpened > kFgArea * 0.99);           // 但方块主体纹丝不动（掉的只是四个角）
}

TEST_CASE("Binarize 09-18: 灰度区间上下限写反当场拒绝；JSON 往返；没有输入图报人话") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBinarize(registry);
    REQUIRE(pTool);

    // 20260918 ZJH 上下限写反 = 前景恒为空 = "跑得通但永远判 NG"，是最难查的一类静默错，必须当场拒绝
    ParamSet psBad = basePs(QStringLiteral("range"));
    psBad.set(QStringLiteral("grayMin"), 200.0);
    psBad.set(QStringLiteral("grayMax"), 100.0);
    QString strErr;
    CHECK_FALSE(pTool->applyParams(psBad, &strErr));
    CHECK(strErr.contains(QStringLiteral("下限")));

    // 没有输入图：报出键名，别让人猜
    ParamSet psOk = basePs(QStringLiteral("fixed"));
    REQUIRE(pTool->applyParams(psOk, &strErr));
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("二值化");
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    CHECK(ctx.strError.contains(QStringLiteral("图像源.image")));

    // JSON 往返：存出来再读回去，参数逐项相同
    ParamSet psFull = basePs(QStringLiteral("dynamic"));
    psFull.set(QStringLiteral("maskSize"), 21);
    psFull.set(QStringLiteral("dynOffset"), 7.5);
    psFull.set(QStringLiteral("closeRadius"), 3.0);
    psFull.set(QStringLiteral("ratioMax"), 0.4);
    REQUIRE(pTool->applyParams(psFull, &strErr));
    QJsonObject o;
    pTool->save(o);
    CHECK(o.value(QStringLiteral("method")).toString() == QStringLiteral("dynamic"));
    CHECK(o.value(QStringLiteral("maskSize")).toInt() == 21);
    CHECK(o.value(QStringLiteral("dynOffset")).toDouble() == doctest::Approx(7.5));
    CHECK(o.value(QStringLiteral("ratioMax")).toDouble() == doctest::Approx(0.4));
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("Binarize"));
    REQUIRE(pOther);
    pOther->load(o);
    QJsonObject o2;
    pOther->save(o2);
    CHECK(o2 == o);
}
