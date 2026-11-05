// 20260913 ZJH M6a 几何校正节点。四组用例：
//   ① **圆环展开 + 卡尺量宽**（总体计划 M6a 的验收判据）：合成一个已知壁厚的亮圆环，展开成矩形之后
//      用卡尺沿径向量它，读数必须等于「壁厚 × 径向放大倍数」。这条一次证明三件事——中心对、
//      半径映射对、纵向比例对。
//   ② **摆正**：图整体转过之后，用基准的逆摆回来，特征必须落回参考位置；并用「不接基准」的对照
//      证明这条判据有分辨力。
//   ③ **裁剪缩放**：内容与直接调 HALCON 逐字节相同、图幅正确、跟随基准平移、被推出图外时判业务 NG。
//   ④ 参数校验（内外半径相等、起止角相等、裁剪太小、缩放宽高只填一个）与往返。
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
#include <cstdint>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;

namespace {
constexpr double kPi = 3.14159265358979323846;

std::unique_ptr<ITool> loadTool(ToolRegistry& registry, const QString& strType) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(strType);
}
std::vector<std::uint8_t> pixelsOf(const HImage& img) {
    HString hsType; Hlong nW = 0, nH = 0;
    const void* p = img.GetImagePointer1(&hsType, &nW, &nH);
    const std::size_t n = static_cast<std::size_t>(nW) * static_cast<std::size_t>(nH);
    const std::uint8_t* pu = static_cast<const std::uint8_t*>(p);
    return std::vector<std::uint8_t>(pu, pu + n);
}
HImage runRectify(ITool* pTool, ResultTable& table, const HImage& imgIn, const HHomMat2D& hoBase,
                  ToolStatus* pStatus = nullptr) {
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), imgIn);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("校正");
    ctx.hoBase = hoBase;
    const ToolStatus st = pTool->run(ctx);
    if (pStatus) *pStatus = st;
    else REQUIRE(st == ToolStatus::Ok);
    return table.image(QStringLiteral("校正.image"));
}
HHomMat2D identity() { HHomMat2D m; m.HomMat2dIdentity(); return m; }
// 20260913 ZJH 合成一个亮圆环：暗底 40，内半径 60、外半径 80（壁厚 20），中心在图心
HImage annulus(double dRow = 256.0, double dCol = 256.0, double dInner = 60.0, double dOuter = 80.0) {
    HImage img; img.GenImageConst("byte", 512, 512); img = img.ScaleImage(0.0, 40.0);
    HRegion outer; outer.GenCircle(dRow, dCol, dOuter);
    HRegion inner; inner.GenCircle(dRow, dCol, dInner);
    return img.PaintRegion(outer.Difference(inner), 220.0, "fill");
}
}   // namespace

// ============================================================================
// ① 圆环展开 + 卡尺量宽（计划的验收判据）
// ============================================================================
// 20260913 ZJH 几何是算好的、不是试出来的：圆环壁厚 20 px（半径 60→80），展开带取 40→100（跨度 60），
// 输出高 120 ⇒ 径向放大 120/60 = **2 倍**，所以环在展开图里应当是一条 **40 px** 宽的横带，
// 其中心落在半径 70 对应的行 = (70−40)/60×120 = 60。
// 卡尺沿**纵向**扫（phi=90°，此时量测方向沿行）量这条带的宽度，读数就该是 40。
// 这一条同时钉住三件事：圆心对、半径到行的映射对、纵向比例对——任何一个错了读数都不会是 40。
TEST_CASE("几何校正 ①: 圆环展开后卡尺量出的壁厚 = 壁厚 × 径向放大倍数") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pRectify = loadTool(registry, QStringLiteral("Rectify"));
    std::unique_ptr<ITool> pCaliper = loadTool(registry, QStringLiteral("Caliper"));
    REQUIRE(pRectify); REQUIRE(pCaliper);
    CHECK(pRectify->typeName() == "Rectify");
    CHECK(pRectify->category() == "采集");
    QString strErr;

    ParamSet ps;
    ps.set("mode", QStringLiteral("polar"));
    ps.set("centerRow", 256.0); ps.set("centerCol", 256.0);
    ps.set("radiusStart", 40.0); ps.set("radiusEnd", 100.0);
    ps.set("angleStart", 0.0); ps.set("angleEnd", 360.0);
    ps.set("outWidth", 720); ps.set("outHeight", 120);
    REQUIRE_MESSAGE(pRectify->applyParams(ps, &strErr), strErr.toStdString());

    ResultTable tab;
    const HImage imgPolar = runRectify(pRectify.get(), tab, annulus(), identity());
    CHECK(tab.scalar("校正.outWidth")[0].toLongLong() == 720);
    CHECK(tab.scalar("校正.outHeight")[0].toLongLong() == 120);
    // 叠加画出展开带的内外两圈，供现场核对「展开的是哪一圈」
    const QVector<OverlayItem> ov = overlaysFromList(tab.scalar("校正.overlay"));
    REQUIRE(ov.size() == 2);
    CHECK(ov[0].kind == OverlayKind::Circle);
    CHECK(ov[0].dRadius == doctest::Approx(40.0));
    CHECK(ov[1].dRadius == doctest::Approx(100.0));

    // 卡尺沿纵向量这条带：phi=90° 时量测方向沿行；中心 (60, 360) 正是带的中心
    {
        ParamSet pc;
        pc.set("measureRoi", QVariantMap{{"row", 60.0}, {"col", 360.0}, {"phi", kPi / 2.0}, {"len1", 50.0}, {"len2", 10.0}});
        pc.set("min", 35.0); pc.set("max", 45.0);
        REQUIRE_MESSAGE(pCaliper->applyParams(pc, &strErr), strErr.toStdString());
        RunContext rc; rc.pTable = &tab;
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("卡尺");
        tab.setImage(QStringLiteral("展开"), QStringLiteral("image"), imgPolar);
        pc.set("imageFrom", QStringLiteral("展开.image"));
        REQUIRE(pCaliper->applyParams(pc, &strErr));
        REQUIRE(pCaliper->run(ctx) == ToolStatus::Ok);
        INFO("展开图上量到壁厚 " << tab.scalar("卡尺.value")[0].toDouble() << " px（应为 20×2 = 40）");
        CHECK(tab.scalar("卡尺.value")[0].toDouble() == doctest::Approx(40.0).epsilon(0.05));
        CHECK(tab.scalar("卡尺.ok")[0].toBool());
    }

    // 20260913 ZJH 分辨力自证：把径向放大倍数改成 1（输出高 60 = 跨度 60），同一条环量出来必须是 20。
    // 没有这一条，上面那个 40 可能只是巧合——比如实现压根没按半径映射，而是把整幅图缩成了 720×120
    {
        ps.set("outHeight", 60);
        REQUIRE(pRectify->applyParams(ps, &strErr));
        const HImage img1x = runRectify(pRectify.get(), tab, annulus(), identity());
        tab.setImage(QStringLiteral("展开"), QStringLiteral("image"), img1x);
        ParamSet pc;
        pc.set("imageFrom", QStringLiteral("展开.image"));
        pc.set("measureRoi", QVariantMap{{"row", 30.0}, {"col", 360.0}, {"phi", kPi / 2.0}, {"len1", 25.0}, {"len2", 10.0}});
        pc.set("min", 15.0); pc.set("max", 25.0);
        REQUIRE(pCaliper->applyParams(pc, &strErr));
        RunContext rc; rc.pTable = &tab;
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("卡尺");
        REQUIRE(pCaliper->run(ctx) == ToolStatus::Ok);
        INFO("放大 1 倍时量到 " << tab.scalar("卡尺.value")[0].toDouble() << " px（应为 20）");
        CHECK(tab.scalar("卡尺.value")[0].toDouble() == doctest::Approx(20.0).epsilon(0.06));
    }

    // 20260913 ZJH 圆心跟随基准：把基准设成平移 (+30, −20)，同时把环也挪到那里，
    // 展开结果应当与不平移时一致（环仍是同一条带）——证明中心真的过了基准系
    {
        ps.set("outHeight", 120);
        REQUIRE(pRectify->applyParams(ps, &strErr));
        const std::vector<std::uint8_t> vecRef = pixelsOf(runRectify(pRectify.get(), tab, annulus(), identity()));
        HHomMat2D hoShift; hoShift.HomMat2dIdentity();
        hoShift = hoShift.HomMat2dTranslate(30.0, -20.0);
        const std::vector<std::uint8_t> vecMoved = pixelsOf(runRectify(pRectify.get(), tab, annulus(286.0, 236.0), hoShift));
        CHECK(vecMoved == vecRef);
    }
}

// ============================================================================
// ② 摆正
// ============================================================================
// 20260913 ZJH 判据用**找圆量圆心**而不是逐像素比：整幅重采样必然引入插值差异，逐像素比会因为
// 亚像素级的灰度差而失败，而我们真正关心的是「特征有没有回到参考位置」。
// 先在参考图上量到圆心，把图转一个已知角度，用同一个矩阵当基准做摆正，再量一次圆心——必须落回原处。
// 对照组是「不接基准」（单位阵）：那时圆心显然还在转过去的地方，两者相差一个量级
TEST_CASE("几何校正 ②: 摆正把转过的零件搬回参考位姿") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pRectify = loadTool(registry, QStringLiteral("Rectify"));
    std::unique_ptr<ITool> pCircle = loadTool(registry, QStringLiteral("FindCircle"));
    REQUIRE(pRectify); REQUIRE(pCircle);
    QString strErr;

    // 参考图：一个偏心的实心圆盘（偏心才看得出旋转）
    HImage imgRef; imgRef.GenImageConst("byte", 512, 512); imgRef = imgRef.ScaleImage(0.0, 40.0);
    { HRegion disc; disc.GenCircle(160.0, 256.0, 35.0); imgRef = imgRef.PaintRegion(disc, 220.0, "fill"); }

    ParamSet pc;
    pc.set("circleRoi", QVariantMap{{"row", 160.0}, {"col", 256.0}, {"radius", 35.0}});
    pc.set("numMeasures", 40);
    pc.set("diameterMin", -1e9); pc.set("diameterMax", 1e9);
    pc.set("imageFrom", QStringLiteral("校正.image"));
    REQUIRE_MESSAGE(pCircle->applyParams(pc, &strErr), strErr.toStdString());

    ParamSet ps;
    ps.set("mode", QStringLiteral("align"));
    REQUIRE(pRectify->applyParams(ps, &strErr));
    ResultTable tab;

    auto circleCenterAfterRectify = [&](const HImage& img, const HHomMat2D& hoBase) {
        runRectify(pRectify.get(), tab, img, hoBase);
        RunContext rc; rc.pTable = &tab;
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("找圆");
        REQUIRE(pCircle->run(ctx) == ToolStatus::Ok);
        return QPointF(tab.scalar("找圆.col")[0].toDouble(), tab.scalar("找圆.row")[0].toDouble());
    };

    // 参考图 + 单位基准：摆正是恒等变换，圆心就在 (160, 256)
    const QPointF ptRef = circleCenterAfterRectify(imgRef, identity());
    CHECK(ptRef.y() == doctest::Approx(160.0).epsilon(0.01));
    CHECK(ptRef.x() == doctest::Approx(256.0).epsilon(0.01));

    // 当前图 = 参考图绕图心转 25°；基准就是这个矩阵（它把参考图坐标映到当前图坐标）
    const double dRot = 25.0 * kPi / 180.0;
    HHomMat2D hoRot; hoRot.HomMat2dIdentity();
    hoRot = hoRot.HomMat2dRotate(dRot, 256.0, 256.0);
    const HImage imgCur = imgRef.AffineTransImage(hoRot, HString("bilinear"), HString("false"));

    // 接基准摆正：圆心必须回到参考位置
    const QPointF ptAligned = circleCenterAfterRectify(imgCur, hoRot);
    const double dDevAligned = std::hypot(ptAligned.y() - ptRef.y(), ptAligned.x() - ptRef.x());
    INFO("摆正后圆心 (" << ptAligned.y() << ", " << ptAligned.x() << ")，参考 ("
         << ptRef.y() << ", " << ptRef.x() << ")，偏差 " << dDevAligned << " px");
    CHECK(dDevAligned < 1.0);

    // 分辨力自证：不接基准，圆心还在转过去的地方，与参考位置相差一个量级
    // （找圆的搜索窗口罩不住时会拟合失败给 NaN，那同样算「没摆正」）
    {
        runRectify(pRectify.get(), tab, imgCur, identity());
        RunContext rc; rc.pTable = &tab;
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("找圆");
        REQUIRE(pCircle->run(ctx) == ToolStatus::Ok);
        const double dRow = tab.scalar("找圆.row")[0].toDouble();
        const double dCol = tab.scalar("找圆.col")[0].toDouble();
        const double dDevNone = std::isnan(dRow) ? 1e9 : std::hypot(dRow - ptRef.y(), dCol - ptRef.x());
        INFO("不接基准时偏差 " << dDevNone << " px");
        CHECK(dDevNone > 10.0);
        CHECK(dDevNone > dDevAligned * 10.0);
    }
    // 摆正**保持图幅不变**：这是这个模式的定义性约定（输出坐标系 = 参考坐标系），改了下游全要偏
    CHECK(tab.scalar("校正.outWidth")[0].toLongLong() == 512);
    CHECK(tab.scalar("校正.outHeight")[0].toLongLong() == 512);
}

// ============================================================================
// ③ 裁剪缩放
// ============================================================================
TEST_CASE("几何校正 ③: 裁剪内容与 HALCON 逐字节相同、图幅正确、跟随基准、推出图外判业务 NG") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("Rectify"));
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;
    const HImage img = annulus();

    // 不缩放：内容与直接 CropRectangle1 逐字节相同，图幅 = 框的尺寸
    {
        ParamSet ps;
        ps.set("mode", QStringLiteral("crop"));
        ps.set("cropRoi", QVariantMap{{"r1", 100.0}, {"c1", 120.0}, {"r2", 300.0}, {"c2", 380.0}});
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        const HImage imgOut = runRectify(pTool.get(), tab, img, identity());
        CHECK(pixelsOf(imgOut) == pixelsOf(img.CropRectangle1(HTuple(100.0), HTuple(120.0), HTuple(300.0), HTuple(380.0))));
        CHECK(tab.scalar("校正.outWidth")[0].toLongLong() == imgOut.Width());
        CHECK(tab.scalar("校正.outHeight")[0].toLongLong() == imgOut.Height());
        // 叠加画的是**实际裁到**的框
        const QVector<OverlayItem> ov = overlaysFromList(tab.scalar("校正.overlay"));
        REQUIRE(ov.size() == 1);
        CHECK(ov[0].kind == OverlayKind::Rect);
    }
    // 缩放到指定尺寸
    {
        ParamSet ps;
        ps.set("mode", QStringLiteral("crop"));
        ps.set("cropRoi", QVariantMap{{"r1", 100.0}, {"c1", 120.0}, {"r2", 300.0}, {"c2", 380.0}});
        ps.set("cropOutWidth", 128); ps.set("cropOutHeight", 96);
        REQUIRE(pTool->applyParams(ps, &strErr));
        const HImage imgOut = runRectify(pTool.get(), tab, img, identity());
        CHECK(imgOut.Width() == 128);
        CHECK(imgOut.Height() == 96);
        CHECK(tab.scalar("校正.outWidth")[0].toLongLong() == 128);
    }
    // 跟随基准平移：框跟着走，切到的内容与「直接在平移后的位置切」相同
    {
        ParamSet ps;
        ps.set("mode", QStringLiteral("crop"));
        ps.set("cropRoi", QVariantMap{{"r1", 100.0}, {"c1", 120.0}, {"r2", 300.0}, {"c2", 380.0}});
        REQUIRE(pTool->applyParams(ps, &strErr));
        HHomMat2D hoShift; hoShift.HomMat2dIdentity();
        hoShift = hoShift.HomMat2dTranslate(50.0, 40.0);
        const HImage imgOut = runRectify(pTool.get(), tab, img, hoShift);
        CHECK(pixelsOf(imgOut) == pixelsOf(img.CropRectangle1(HTuple(150.0), HTuple(160.0), HTuple(350.0), HTuple(420.0))));
    }
    // 被基准整个推出图外：业务 NG（状态仍 Ok，不是设备故障），且不出图
    {
        ParamSet ps;
        ps.set("mode", QStringLiteral("crop"));
        ps.set("cropRoi", QVariantMap{{"r1", 100.0}, {"c1", 120.0}, {"r2", 300.0}, {"c2", 380.0}});
        REQUIRE(pTool->applyParams(ps, &strErr));
        HHomMat2D hoFar; hoFar.HomMat2dIdentity();
        hoFar = hoFar.HomMat2dTranslate(9000.0, 9000.0);
        tab.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
        RunContext rc; rc.pTable = &tab;
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("校正2");
        ctx.hoBase = hoFar;
        CHECK(pTool->run(ctx) == ToolStatus::Ok);
        CHECK_FALSE(tab.scalar("校正2.ok")[0].toBool());
        CHECK(ctx.strError.contains(QStringLiteral("推出图像")));
        CHECK_FALSE(tab.hasImage(QStringLiteral("校正2.image")));
    }
}

// ============================================================================
// ④ 参数校验与往返
// ============================================================================
TEST_CASE("几何校正 ④: 参数校验（内外半径/起止角/裁剪尺寸/缩放成对）、无输入图 BadInput、往返") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("Rectify"));
    REQUIRE(pTool);
    QString strErr;

    // 内外半径相等：HALCON 会出一张空图而不报错，属于「没报错但结果不对」，必须在参数层拦
    {
        ParamSet ps;
        ps.set("mode", QStringLiteral("polar"));
        ps.set("radiusStart", 50.0); ps.set("radiusEnd", 50.0);
        CHECK_FALSE(pTool->applyParams(ps, &strErr));
        CHECK(strErr.contains(QStringLiteral("内外半径")));
        ps.set("radiusEnd", 90.0);
        CHECK(pTool->applyParams(ps, &strErr));   // 改回合法立刻能过（拒绝 = 一个字都没改）
    }
    // 起止角相等
    {
        ParamSet ps;
        ps.set("mode", QStringLiteral("polar"));
        ps.set("angleStart", 30.0); ps.set("angleEnd", 30.0);
        CHECK_FALSE(pTool->applyParams(ps, &strErr));
        CHECK(strErr.contains(QStringLiteral("终止角")));
    }
    // 裁剪区域太小
    {
        ParamSet ps;
        ps.set("mode", QStringLiteral("crop"));
        ps.set("cropRoi", QVariantMap{{"r1", 10.0}, {"c1", 10.0}, {"r2", 10.5}, {"c2", 80.0}});
        CHECK_FALSE(pTool->applyParams(ps, &strErr));
        CHECK(strErr.contains(QStringLiteral("太小")));
    }
    // 缩放宽高必须成对：只填一个是「以为设了其实没生效」的典型
    {
        ParamSet ps;
        ps.set("mode", QStringLiteral("crop"));
        ps.set("cropRoi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 100.0}, {"c2", 100.0}});
        ps.set("cropOutWidth", 64);
        CHECK_FALSE(pTool->applyParams(ps, &strErr));
        CHECK(strErr.contains(QStringLiteral("一起")));
        ps.set("cropOutHeight", 64);
        CHECK(pTool->applyParams(ps, &strErr));
    }
    // 无输入图：BadInput 且点名缺哪个键
    {
        ParamSet ps;
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable empty;
        RunContext rc; rc.pTable = &empty;
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("校正");
        CHECK(pTool->run(ctx) == ToolStatus::BadInput);
        CHECK(ctx.strError.contains(QStringLiteral("图像源.image")));
    }
    // 往返逐位一致
    {
        ParamSet ps;
        ps.set("mode", QStringLiteral("polar"));
        ps.set("centerRow", 111.5); ps.set("centerCol", 222.25);
        ps.set("radiusStart", 12.0); ps.set("radiusEnd", 88.0);
        ps.set("angleStart", -90.0); ps.set("angleEnd", 90.0);
        ps.set("outWidth", 480); ps.set("outHeight", 200);
        ps.set("interpolation", QStringLiteral("bicubic"));
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        QJsonObject o; pTool->save(o);
        CHECK(o.value("mode").toString() == "polar");
        CHECK(o.value("centerCol").toDouble() == doctest::Approx(222.25));
        CHECK(o.value("interpolation").toString() == "bicubic");
        std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("Rectify"));
        pOther->load(o);
        QJsonObject o2; pOther->save(o2);
        CHECK(o2 == o);
    }
}

// 20261029 ZJH 全仓审核 A5「违反模块规定」第 1 条（README 新增算子清单第 12 条，先红后绿）：每轮开头先把声明的输出清成缺省。
// 裁剪框被基准推出图外时返回 Ok 但不写 image，开头原先也不清——单跑沿用上一轮的结果表时，下游拿到的是上一帧的裁剪图，
// 还当它是这一帧的。③ 那条用例换了个节点名（「校正2」）才躲开这一点；这里照「单跑沿用旧表」：同一个节点名先成功裁一轮，
// 再让框被推出图外，断言输出图已不在表里
TEST_CASE("几何校正 A5-规定1: 裁剪框被推出图外的那一轮不留上一轮的输出图（单跑沿用旧表）") {
    ToolRegistry registry;                                                     // 20261029 ZJH 本用例独占的注册表
    std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("Rectify"));   // 20261029 ZJH 被测实例
    REQUIRE(pTool);
    QString strErr;                                                            // 20261029 ZJH applyParams 的拒绝原因
    ParamSet ps;                                                               // 20261029 ZJH 与 ③ 同一个裁剪框
    ps.set("mode", QStringLiteral("crop"));
    ps.set("cropRoi", QVariantMap{{"r1", 100.0}, {"c1", 120.0}, {"r2", 300.0}, {"c2", 380.0}});
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable tab;                                                           // 20261029 ZJH 两轮共用一张表
    const HImage img = annulus();                                              // 20261029 ZJH 输入图
    // 20261029 ZJH 第一轮：正常裁出一张图（前提）
    runRectify(pTool.get(), tab, img, identity());
    REQUIRE(tab.hasImage(QStringLiteral("校正.image")));
    // 20261029 ZJH 第二轮：基准把框推出图外（同一个节点名、同一张表）
    HHomMat2D hoFar; hoFar.HomMat2dIdentity();                                 // 20261029 ZJH 远远推出去的基准
    hoFar = hoFar.HomMat2dTranslate(9000.0, 9000.0);
    tab.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc; rc.pTable = &tab;                                           // 20261029 ZJH 运行上下文
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("校正");                 // 20261029 ZJH 与第一轮同一个节点名
    ctx.hoBase = hoFar;
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);                                // 20261029 ZJH 业务 NG，状态仍 Ok
    REQUIRE(ctx.strError.contains(QStringLiteral("推出图像")));               // 20261029 ZJH 走的是推出图外那条路
    // 20261029 ZJH 关键判据：上一轮的输出图不许留在表里（修前还在，下游拿它当这一帧的图）
    CHECK_FALSE(tab.hasImage(QStringLiteral("校正.image")));
    CHECK(tab.scalar("校正.outWidth")[0].toLongLong() == 0);                   // 20261029 ZJH 图幅也回到缺省
    CHECK_FALSE(tab.scalar("校正.ok")[0].toBool());                            // 20261029 ZJH 不通过
    // 20261029 ZJH 别的节点的键不受影响：输入图还在（只清自己的输出）
    CHECK(tab.hasImage(QStringLiteral("图像源.image")));
}
