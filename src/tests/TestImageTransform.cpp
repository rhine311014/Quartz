// 20260918 ZJH P3 图像变换（用户 09-18 对照参考软件 XXVision）。用例钉五件事：
//   ① 旋转 180° 把像素**精确**搬到对角位置——这一条与旋转方向的正负号约定无关（转半圈两个方向一样），
//      所以它钉的是"绕的是图像中心、角度单位是度"，是最不容易写错又最容易看出错的一条；
//   ② 旋转 90° 之后再转回 −90° 回到原位（可逆），且 90° 确实把东西挪走了（不是什么都没干）；
//   ③ 镜像是**重排像素**不是重采样：位置按公式翻，灰度一个值都不变；
//   ④ 缩放真的改了图幅，且 outWidth/outHeight 读数与实际图幅一致（下游按这个配 ROI）；
//   ⑤ 四点透视把一个梯形**铺满**输出图——这是"拉正"这个功能的全部意义，也是唯一能证明
//      源点/目标点没写反的判据（写反了图会被拉到画面外，只剩一片黑，而且不报任何错）。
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

std::unique_ptr<ITool> loadTransform(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("ImageTransform"));
}

constexpr double kFg = 200.0;

// 20260918 ZJH 在黑底上放一个**位置不对称**的亮块：对称的图形转了也看不出来
HImage blockImage(Hlong nW, Hlong nH, double dR1, double dC1, double dR2, double dC2) {
    HImage img;
    img.GenImageConst("byte", nW, nH);
    img = img.ScaleImage(0.0, 0.0);
    HRegion rect;
    rect.GenRectangle1(dR1, dC1, dR2, dC2);
    return img.PaintRegion(rect, kFg, HTuple("fill"));
}

struct Out {
    HImage img;
    double dRow = 0.0, dCol = 0.0;   // 亮块重心
    qlonglong nW = 0, nH = 0;
    ToolStatus st = ToolStatus::Failed;
    QString strErr;
};

Out runTransform(ITool* pTool, const ParamSet& ps, const HImage& imgIn) {
    Out o;
    ResultTable table;
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), imgIn);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("图像变换");
    o.st = pTool->run(ctx);
    o.strErr = ctx.strError;
    if (o.st != ToolStatus::Ok) return o;
    const QString strKey = ResultTable::keyOf(QStringLiteral("图像变换"), QStringLiteral("image"));
    REQUIRE(table.hasImage(strKey));
    o.img = table.image(strKey);
    const QVariantList lstW = table.scalar(ResultTable::keyOf(QStringLiteral("图像变换"), QStringLiteral("outWidth")));
    const QVariantList lstH = table.scalar(ResultTable::keyOf(QStringLiteral("图像变换"), QStringLiteral("outHeight")));
    REQUIRE_FALSE(lstW.isEmpty());
    REQUIRE_FALSE(lstH.isEmpty());
    o.nW = lstW.first().toLongLong();
    o.nH = lstH.first().toLongLong();
    // 亮块重心：阈值取在 0 与 200 之间
    const HRegion reg = o.img.Threshold(100.0, 255.0);
    if (reg.Area()[0].L() > 0) reg.AreaCenter(&o.dRow, &o.dCol);
    return o;
}

ParamSet basePs(const QString& strMode) {
    ParamSet ps;
    ps.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    ps.set(QStringLiteral("mode"), strMode);
    // 20260918 ZJH 一律用最近邻：本组用例判的是**位置**，双线性会在边界插出中间灰度，
    // 让"亮块面积"这个参照量随插值方式浮动，给判据引入本可避免的噪声
    ps.set(QStringLiteral("interpolation"), QStringLiteral("nearest_neighbor"));
    return ps;
}

}   // namespace

TEST_CASE("ImageTransform 09-18: 旋转 180° 把像素精确搬到对角，图幅不变") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTransform(registry);
    REQUIRE(pTool);
    // 100×100，亮块在 行 10..19、列 20..29，重心 (14.5, 24.5)
    const HImage img = blockImage(100, 100, 10.0, 20.0, 19.0, 29.0);

    ParamSet ps = basePs(QStringLiteral("rotate"));
    ps.set(QStringLiteral("angleDeg"), 180.0);
    const Out o = runTransform(pTool.get(), ps, img);
    REQUIRE(o.st == ToolStatus::Ok);
    // 20260918 ZJH 绕中心转半圈：(r, c) → (H−1−r, W−1−c)。这条公式与旋转方向的正负无关，
    // 所以它钉死的是"绕的是图像中心、角度单位是度"这两件事
    CHECK(o.dRow == doctest::Approx(99.0 - 14.5).epsilon(0.02));
    CHECK(o.dCol == doctest::Approx(99.0 - 24.5).epsilon(0.02));
    CHECK(o.nW == 100);          // 缺省保持原图幅：下游 ROI 的坐标系不变
    CHECK(o.nH == 100);
    CHECK(o.img.Width().L() == o.nW);    // 读数与实际图幅必须一致
    CHECK(o.img.Height().L() == o.nH);
}

TEST_CASE("ImageTransform 09-18: 旋转 90° 挪得动、再转回来回得去") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTransform(registry);
    REQUIRE(pTool);
    const HImage img = blockImage(100, 100, 10.0, 20.0, 19.0, 29.0);

    ParamSet ps90 = basePs(QStringLiteral("rotate"));
    ps90.set(QStringLiteral("angleDeg"), 90.0);
    const Out o90 = runTransform(pTool.get(), ps90, img);
    REQUIRE(o90.st == ToolStatus::Ok);
    // 确实挪动了：不加这一条的话，一个"什么都不做"的实现也能通过下面的可逆性检查
    CHECK(((o90.dRow - 14.5) * (o90.dRow - 14.5) + (o90.dCol - 24.5) * (o90.dCol - 24.5)) > 100.0);

    ParamSet psBack = basePs(QStringLiteral("rotate"));
    psBack.set(QStringLiteral("angleDeg"), -90.0);
    const Out oBack = runTransform(pTool.get(), psBack, o90.img);
    REQUIRE(oBack.st == ToolStatus::Ok);
    CHECK(oBack.dRow == doctest::Approx(14.5).epsilon(0.05));
    CHECK(oBack.dCol == doctest::Approx(24.5).epsilon(0.05));
}

TEST_CASE("ImageTransform 09-18: 镜像是重排像素——位置按公式翻，灰度一个值都不变") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTransform(registry);
    REQUIRE(pTool);
    // 120 宽 × 80 高：非正方形才照得出行列有没有搞混
    const HImage img = blockImage(120, 80, 10.0, 20.0, 19.0, 29.0);   // 重心 (14.5, 24.5)

    ParamSet psCol = basePs(QStringLiteral("mirror"));
    psCol.set(QStringLiteral("mirrorMode"), QStringLiteral("column"));
    const Out oCol = runTransform(pTool.get(), psCol, img);
    REQUIRE(oCol.st == ToolStatus::Ok);
    CHECK(oCol.dRow == doctest::Approx(14.5).epsilon(0.01));            // 左右翻：行不动
    CHECK(oCol.dCol == doctest::Approx(119.0 - 24.5).epsilon(0.01));    // 列按 W−1−c 翻
    CHECK(oCol.nW == 120);
    CHECK(oCol.nH == 80);

    ParamSet psRow = basePs(QStringLiteral("mirror"));
    psRow.set(QStringLiteral("mirrorMode"), QStringLiteral("row"));
    const Out oRow = runTransform(pTool.get(), psRow, img);
    REQUIRE(oRow.st == ToolStatus::Ok);
    CHECK(oRow.dRow == doctest::Approx(79.0 - 14.5).epsilon(0.01));     // 上下翻：行按 H−1−r 翻
    CHECK(oRow.dCol == doctest::Approx(24.5).epsilon(0.01));            // 列不动

    // 20260918 ZJH 灰度一个值都不变：镜像不该经过插值。最大灰度仍是 200，
    // 亮块面积仍是 100 px（插值过的话边界会出现中间灰度，面积随阈值浮动）
    HTuple htMin, htMax, htRange;
    oCol.img.MinMaxGray(oCol.img, 0, &htMin, &htMax, &htRange);
    CHECK(htMax[0].D() == doctest::Approx(kFg));
    CHECK(oCol.img.Threshold(100.0, 255.0).Area()[0].L() == 100);
}

TEST_CASE("ImageTransform 09-18: 缩放改图幅，读数与实际图幅一致") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTransform(registry);
    REQUIRE(pTool);
    const HImage img = blockImage(120, 80, 10.0, 20.0, 19.0, 29.0);

    ParamSet ps = basePs(QStringLiteral("resize"));
    ps.set(QStringLiteral("outWidth"), 60);
    ps.set(QStringLiteral("outHeight"), 40);
    const Out o = runTransform(pTool.get(), ps, img);
    REQUIRE(o.st == ToolStatus::Ok);
    CHECK(o.nW == 60);
    CHECK(o.nH == 40);
    CHECK(o.img.Width().L() == 60);
    CHECK(o.img.Height().L() == 40);
    // 各方向缩一半，所以亮块重心的坐标也大致减半
    CHECK(o.dRow == doctest::Approx(14.5 * 0.5).epsilon(0.15));
    CHECK(o.dCol == doctest::Approx(24.5 * 0.5).epsilon(0.15));
}

TEST_CASE("ImageTransform 09-18: 四点透视把梯形铺满输出图") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTransform(registry);
    REQUIRE(pTool);

    // 20260918 ZJH 在 200×200 的黑底上画一个**梯形**（上窄下宽），模拟斜着拍到的矩形标签。
    // 四个角：左上 (40,70)、右上 (40,130)、右下 (160,180)、左下 (160,20)
    HImage img;
    img.GenImageConst("byte", 200, 200);
    img = img.ScaleImage(0.0, 0.0);
    HTuple htRows, htCols;
    const double arrR[4] = {40.0, 40.0, 160.0, 160.0};
    const double arrC[4] = {70.0, 130.0, 180.0, 20.0};
    for (int i = 0; i < 4; ++i) { htRows.Append(arrR[i]); htCols.Append(arrC[i]); }
    HRegion quad;
    quad.GenRegionPolygonFilled(htRows, htCols);
    img = img.PaintRegion(quad, kFg, HTuple("fill"));

    ParamSet ps = basePs(QStringLiteral("projective"));
    ps.set(QStringLiteral("outWidth"), 100);
    ps.set(QStringLiteral("outHeight"), 100);
    const char* arrKeyR[4] = {"srcRow1", "srcRow2", "srcRow3", "srcRow4"};
    const char* arrKeyC[4] = {"srcCol1", "srcCol2", "srcCol3", "srcCol4"};
    for (int i = 0; i < 4; ++i) {
        ps.set(QString::fromUtf8(arrKeyR[i]), arrR[i]);
        ps.set(QString::fromUtf8(arrKeyC[i]), arrC[i]);
    }
    const Out o = runTransform(pTool.get(), ps, img);
    REQUIRE(o.st == ToolStatus::Ok);
    CHECK(o.nW == 100);
    CHECK(o.nH == 100);
    // 20260918 ZJH 判据：梯形被拉成矩形之后应当**铺满**输出图。亮像素占比 > 0.97
    // ——源点与目标点写反的话图会被拉到画面外，这里会是 0，是唯一能照出方向搞反的判据
    const double dBright = static_cast<double>(o.img.Threshold(100.0, 255.0).Area()[0].L());
    CHECK(dBright > 100.0 * 100.0 * 0.97);
    // 重心落在输出图正中：铺满了自然就在中间
    CHECK(o.dRow == doctest::Approx(49.5).epsilon(0.05));
    CHECK(o.dCol == doctest::Approx(49.5).epsilon(0.05));
}

TEST_CASE("ImageTransform 09-18: 四点重合当场拒绝；没有输入图报键名；JSON 往返") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTransform(registry);
    REQUIRE(pTool);
    QString strErr;

    // 20260918 ZJH 两个角重合 → 四点不再张成四边形 → HALCON 求出退化矩阵 → 结果一片糊。
    // 跑得通但全错，必须在参数这一关拦住
    ParamSet psDup = basePs(QStringLiteral("projective"));
    psDup.set(QStringLiteral("srcRow2"), 0.0);
    psDup.set(QStringLiteral("srcCol2"), 0.0);   // 与缺省的第 ① 点 (0,0) 重合
    CHECK_FALSE(pTool->applyParams(psDup, &strErr));
    CHECK(strErr.contains(QStringLiteral("重合")));

    // 没有输入图：报出键名
    ParamSet psOk = basePs(QStringLiteral("mirror"));
    REQUIRE(pTool->applyParams(psOk, &strErr));
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("图像变换");
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    CHECK(ctx.strError.contains(QStringLiteral("图像源.image")));

    // JSON 往返
    ParamSet psFull = basePs(QStringLiteral("rotate"));
    psFull.set(QStringLiteral("angleDeg"), 37.5);
    psFull.set(QStringLiteral("keepSize"), false);
    psFull.set(QStringLiteral("outWidth"), 640);
    psFull.set(QStringLiteral("srcRow3"), 123.0);
    REQUIRE(pTool->applyParams(psFull, &strErr));
    QJsonObject o;
    pTool->save(o);
    CHECK(o.value(QStringLiteral("angleDeg")).toDouble() == doctest::Approx(37.5));
    CHECK(o.value(QStringLiteral("keepSize")).toBool() == false);
    CHECK(o.value(QStringLiteral("outWidth")).toInt() == 640);
    CHECK(o.value(QStringLiteral("srcRow3")).toDouble() == doctest::Approx(123.0));
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("ImageTransform"));
    REQUIRE(pOther);
    pOther->load(o);
    QJsonObject o2;
    pOther->save(o2);
    CHECK(o2 == o);
}

// ============================================================================
// 20260929 ZJH 讲义精读 P2（TDD）：四点透视 + 加权插值
// ============================================================================
// 插值参数三种模式共用，下拉框里有「加权（缩小时抗锯齿）」。但四点透视走的 projective_trans_image_size
// 只认 bilinear / nearest_neighbor（26.05 文档 List of values）——选了加权，参数照收，运行时每帧抛异常、
// 节点判 Failed。应当在参数这一关就拒绝并说清原因，旋转 / 缩放两种模式照常收加权
TEST_CASE("ImageTransform 讲义精读 P2: 四点透视不收加权插值——参数这一关就拒绝并说清，旋转 / 缩放照常收") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTransform(registry);
    REQUIRE(pTool);
    QString strErr;
    ParamSet psProj = basePs(QStringLiteral("projective"));
    psProj.set(QStringLiteral("interpolation"), QStringLiteral("weighted"));
    CHECK_FALSE(pTool->applyParams(psProj, &strErr));   // 修复前：照收，运行时才炸
    CHECK(strErr.contains(QStringLiteral("透视")));
    CHECK(strErr.contains(QStringLiteral("加权")));
    // 20260929 ZJH 旋转与缩放用的 affine_trans_image / zoom_image_size 都认 weighted
    ParamSet psRot = basePs(QStringLiteral("rotate"));
    psRot.set(QStringLiteral("interpolation"), QStringLiteral("weighted"));
    CHECK(pTool->applyParams(psRot, &strErr));
    ParamSet psZoom = basePs(QStringLiteral("resize"));
    psZoom.set(QStringLiteral("interpolation"), QStringLiteral("weighted"));
    psZoom.set(QStringLiteral("outWidth"), 64);
    psZoom.set(QStringLiteral("outHeight"), 64);
    CHECK(pTool->applyParams(psZoom, &strErr));
}

TEST_CASE("Q16c-P4 image transform: tile two images side by side or stacked, pad the smaller one with black; missing second image or channel mismatch is bad input") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTransform(registry);
    REQUIRE(pTool);
    const HImage imgA = blockImage(100, 60, 0.0, 0.0, 59.0, 99.0);   // 20261021 ZJH 整张亮（100 × 60）
    HImage imgB;
    imgB.GenImageConst("byte", 80, 40);                              // 20261021 ZJH 整张灰 100（80 × 40）：与补边的黑分得开（评审 B-13）
    imgB = imgB.ScaleImage(0.0, 100.0);
    auto fnRun = [&](const ParamSet& ps, bool bWithB, ToolStatus* pSt, QString* pErr) {
        ResultTable table;
        table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), imgA);
        if (bWithB) table.setImage(QStringLiteral("图像源2"), QStringLiteral("image"), imgB);
        QString strErr;
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        RunContext rc;
        rc.pTable = &table;
        ToolContext ctx(rc);
        ctx.strNode = QStringLiteral("图像变换");
        *pSt = pTool->run(ctx);
        *pErr = ctx.strError;
        return *pSt == ToolStatus::Ok ? table.image(QStringLiteral("图像变换.image")) : HImage();
    };
    ParamSet ps = basePs(QStringLiteral("tile"));
    ps.set(QStringLiteral("imageFromB"), QStringLiteral("图像源2.image"));
    ToolStatus st = ToolStatus::Failed;
    QString strErr;
    HImage out = fnRun(ps, true, &st, &strErr);
    REQUIRE_MESSAGE(st == ToolStatus::Ok, strErr.toStdString());
    CHECK(out.Width().L() == 180);    // 20261021 ZJH 左右：100 + 80
    CHECK(out.Height().L() == 60);    // 20261021 ZJH 高取大的
    CHECK(out.GetGrayval(30, 50)[0].D() == doctest::Approx(kFg));   // 20261021 ZJH 左边是 A
    CHECK(out.GetGrayval(20, 100)[0].D() == doctest::Approx(100.0));  // 20261021 ZJH B 从第 100 列起（左上角对齐 A 的右边）
    CHECK(out.GetGrayval(39, 179)[0].D() == doctest::Approx(100.0));  // 20261021 ZJH B 的右下角
    CHECK(out.GetGrayval(50, 150)[0].D() == doctest::Approx(0.0));  // 20261021 ZJH B 下面补的黑边
    {
        // 20261021 ZJH 评审 A-8：补边在输出 domain 里（下游按整幅处理）
        double dR = 0.0, dC = 0.0;
        CHECK(out.GetDomain().AreaCenter(&dR, &dC) == 180 * 60);
    }
    ps.set(QStringLiteral("tileDir"), QStringLiteral("vertical"));
    out = fnRun(ps, true, &st, &strErr);
    REQUIRE(st == ToolStatus::Ok);
    CHECK(out.Width().L() == 100);
    CHECK(out.Height().L() == 100);   // 20261021 ZJH 上下：60 + 40
    CHECK(out.GetGrayval(30, 50)[0].D() == doctest::Approx(kFg));     // 20261021 ZJH 上面是 A
    CHECK(out.GetGrayval(60, 0)[0].D() == doctest::Approx(100.0));     // 20261021 ZJH B 从第 60 行起
    CHECK(out.GetGrayval(99, 79)[0].D() == doctest::Approx(100.0));    // 20261021 ZJH B 的右下角
    CHECK(out.GetGrayval(80, 90)[0].D() == doctest::Approx(0.0));      // 20261021 ZJH B 右边补的黑边
    // 20261021 ZJH 变异 I01 / I05 存活后补：第二张比第一张大（宽 120、高 80）——另一边取两张里大的，不是第一张的
    {
        const HImage imgB0 = imgB;
        imgB.GenImageConst("byte", 120, 80);
        imgB = imgB.ScaleImage(0.0, 100.0);
        out = fnRun(ps, true, &st, &strErr);   // 20261021 ZJH 竖拼：宽 max(100, 120)
        REQUIRE(st == ToolStatus::Ok);
        CHECK(out.Width().L() == 120);
        CHECK(out.Height().L() == 140);
        CHECK(out.GetGrayval(30, 110)[0].D() == doctest::Approx(0.0));   // 20261021 ZJH A 右边补的黑边
        ParamSet psH = ps;
        psH.set(QStringLiteral("tileDir"), QStringLiteral("horizontal"));
        out = fnRun(psH, true, &st, &strErr);   // 20261021 ZJH 横拼：高 max(60, 80)
        REQUIRE(st == ToolStatus::Ok);
        CHECK(out.Width().L() == 220);
        CHECK(out.Height().L() == 80);
        CHECK(out.GetGrayval(70, 50)[0].D() == doctest::Approx(0.0));    // 20261021 ZJH A 下面补的黑边
        CHECK(out.GetGrayval(79, 219)[0].D() == doctest::Approx(100.0));  // 20261021 ZJH B 的右下角
        imgB = imgB0;
    }
    // 20261021 ZJH 评审 A-8：像素类型不一样（8 位 + 16 位）：输入错、说像素类型（不是算子异常）
    {
        const HImage imgB8 = imgB;
        imgB = imgB.ConvertImageType("uint2");
        fnRun(ps, true, &st, &strErr);
        CHECK(st == ToolStatus::BadInput);
        CHECK(strErr.contains(QStringLiteral("像素类型")));
        imgB = imgB8;
    }
    // 20261021 ZJH 没有第二张图 / 通道数不一样：接线错误
    fnRun(ps, false, &st, &strErr);
    CHECK(st == ToolStatus::BadInput);
    CHECK(strErr.contains(QStringLiteral("第二张图")));
    imgB = imgB.Compose3(imgB, imgB);
    fnRun(ps, true, &st, &strErr);
    CHECK(st == ToolStatus::BadInput);
    CHECK(strErr.contains(QStringLiteral("通道数")));
}
