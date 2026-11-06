#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "PathExpand.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDateTime>   // 20261105 ZJH P6 评审 1：模型文件时刻（没重训）
#include <QFileInfo>
#include <QThread>     // 20261105 ZJH P6 评审 1：等过文件时刻分辨率
#include <QUuid>
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>
using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;
namespace {
std::unique_ptr<ITool> loadShapeMatch(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("ShapeMatch"));
}
struct DirGuard { QString strDir; ~DirGuard() { QDir(strDir).removeRecursively(); } };
QString tempDir(const char* szTag) {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_sm_") + QLatin1String(szTag) + QLatin1Char('_') + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(strDir);
    return strDir;
}
// 20260907 ZJH 合成零件（与 TestShapeMatch.cpp 同一份）：200×200 暗底（30），中央 60×40 亮矩形 + 右上角亮圆打破旋转对称
HImage synthPart() {
    HImage img;
    img.GenImageConst("byte", 200, 200);
    img = img.ScaleImage(0.0, 30.0);
    HRegion rect; rect.GenRectangle1(80.0, 70.0, 119.0, 129.0);
    HRegion dot;  dot.GenCircle(70.0, 140.0, 8.0);
    img = img.PaintRegion(rect, 220.0, "fill");
    img = img.PaintRegion(dot, 220.0, "fill");
    return img;
}
// 20260907 ZJH 绕 (100,100) 转 dAngleDeg、按 dScale 缩放、再平移 (dRow, dCol)。HomMat2dTranslate(Tx,Ty) 的 Tx 对应行（TestShapeMatch.cpp 已证）
HImage moved(const HImage& src, double dRow, double dCol, double dAngleDeg, double dScale = 1.0) {
    HHomMat2D mat;
    mat.HomMat2dIdentity();
    mat = mat.HomMat2dRotate(dAngleDeg * 3.14159265358979 / 180.0, 100.0, 100.0);
    mat = mat.HomMat2dScale(dScale, dScale, 100.0, 100.0);
    mat = mat.HomMat2dTranslate(dRow, dCol);
    return src.AffineTransImage(mat, "constant", "false");
}
QVariantMap roi(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }
// 20260907 ZJH 一套「训练完可跑」的上下文：表 + 帧 + 上下文，节点名固定「形状匹配」
struct Rig {
    ResultTable table;
    std::shared_ptr<Frame> pFrame = std::make_shared<Frame>();
    RunContext rc;
    ToolContext ctx;
    explicit Rig(const HImage& img) : ctx(rc) {
        pFrame->hoImage = img;
        table.setImage("图像源", "image", img);
        rc.frame = pFrame; rc.pTable = &table;
        ctx.strNode = "形状匹配";
    }
    void setImage(const HImage& img) { table.setImage("图像源", "image", img); }
    double d(const char* szField) const { return table.scalar(QStringLiteral("形状匹配.") + QLatin1String(szField))[0].toDouble(); }
    bool b(const char* szField) const { return table.scalar(QStringLiteral("形状匹配.") + QLatin1String(szField))[0].toBool(); }
    int n(const char* szField) const { return table.scalar(QStringLiteral("形状匹配.") + QLatin1String(szField))[0].toInt(); }
    QVariantList lst(const char* szField) const { return table.scalar(QStringLiteral("形状匹配.") + QLatin1String(szField)); }
};
}
namespace {
// 20260907 ZJH 把算子写出的模型轮廓搬回参考图坐标（平移到原点位置），转成区域——"轮廓有没有落进某块区域"用面积精确回答
HRegion contoursOnRef(const QString& strStem) {
    HXLDCont cont;
    cont.ReadObject((strStem + QStringLiteral(".contours.hobj")).toStdString().c_str());
    QFile f(strStem + QStringLiteral(".model.json"));
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    const double dRow = o.value("domainCentroidRow").toDouble() + o.value("originRow").toDouble();
    const double dCol = o.value("domainCentroidCol").toDouble() + o.value("originCol").toDouble();
    HHomMat2D t; t.HomMat2dIdentity(); t = t.HomMat2dTranslate(dRow, dCol);
    return cont.AffineTransContourXld(t).GenRegionContourXld("margin").Union1();
}
Hlong area(const HRegion& r) { double a = 0, b = 0; return r.AreaCenter(&a, &b); }
}
TEST_CASE("形状匹配 掩模: 盖住亮圆后模型轮廓与掩模区域面积交集为 0；不盖时 > 0；训练区全被掩住报错") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = tempDir("mask");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    // 20260907 ZJH 掩模 (58,131)-(82,152)：整个盖住亮圆（行 62–78、列 132–148），与亮矩形（行 80–119、列 70–129）隔一列
    HRegion mask; mask.GenRectangle1(58.0, 131.0, 82.0, 152.0);
    const QString strMask = strDir + QStringLiteral("/mask.hobj");
    mask.WriteRegion(strMask.toStdString().c_str());
    ParamSet ps;
    ps.set("refImage", strRef); ps.set("modelRoi", roi(60, 60, 140, 160)); ps.set("trainRequest", 1); ps.set("minScore", 0.5);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    CHECK(area(contoursOnRef(strDir + QStringLiteral("/ref")).Intersection(mask)) > 0);   // 不掩：圆的轮廓在掩模区里
    ps.set("maskFile", strMask);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());   // 建模输入变了：当场重训
    CHECK(area(contoursOnRef(strDir + QStringLiteral("/ref")).Intersection(mask)) == 0);
    // 掩了圆之后，只有矩形的图也能找到，且原点 = 剩余训练域重心（不再是 ROI 中心）
    HImage rectOnly; rectOnly.GenImageConst("byte", 200, 200); rectOnly = rectOnly.ScaleImage(0.0, 30.0);
    HRegion rect; rect.GenRectangle1(80.0, 70.0, 119.0, 129.0);
    rectOnly = rectOnly.PaintRegion(rect, 220.0, "fill");
    Rig rig(rectOnly);
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    HRegion roiReg; roiReg.GenRectangle1(60.0, 60.0, 140.0, 160.0);
    double dCr = 0, dCc = 0; roiReg.Difference(mask).AreaCenter(&dCr, &dCc);
    CHECK(rig.d("row") == doctest::Approx(dCr).epsilon(0.01));
    CHECK(rig.d("col") == doctest::Approx(dCc).epsilon(0.01));
    // 训练区全被掩住
    HRegion all; all.GenRectangle1(0.0, 0.0, 199.0, 199.0);
    all.WriteRegion((strDir + QStringLiteral("/all.hobj")).toStdString().c_str());
    ps.set("maskFile", strDir + QStringLiteral("/all.hobj"));
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains("训练区为空"));
    // 掩模超出参考图
    // 20260907 ZJH 裁定 T4-1 校正（HSystem.h:49 SetSystem(const char*,const char*) 确认）：上一轮把这里的现象误诊成
    // 「无正式许可/水印限制」——实际是 HALCON 文档化的系统参数 clip_region（默认 'true'）：区域会被裁剪到进程迄今处理过
    // 的最大图像尺寸（get_system('width'/'height')），负坐标同理裁到 0；与许可无关（本文件其余用例、全量 219 条用例都
    // 在正常跑 HALCON 算子，license_cti.dat 就是生效中的许可）。原方案画负坐标矩形会被 clip_region 裁回参考图内，测不出
    // 「超出参考图」。实测发现 clip_region 不只在 GenRectangle1 生成时起作用，ReadRegion 落盘再读回同样会按当时生效的
    // clip_region 重新裁剪一遍（写盘时哪怕临时关掉，若在 pTool->applyParams 读这份文件之前就把它转回 'true'，算子内部
    // ReadRegion 时又会把 (150,150)-(250,250) 裁回 (150,150)-(199,199)，测不出越界）——所以这里把关闭窗口一路延伸到
    // 算子读完这份掩模文件（即 applyParams 调用完）才转回 'true'，而不是只包住 GenRectangle1 那一行
    // 20261106 ZJH 订正：裁剪范围按线程算（本线程第一次碰 HALCON 时抄全局值、之后只随本线程建的图长），不是全进程见过的最大图——这里先建图管用，是因为用例与算子在同一条线程上（见 TestRegionClipThread.cpp）
    HalconCpp::HSystem::SetSystem("clip_region", "false");
    HRegion outside; outside.GenRectangle1(150.0, 150.0, 250.0, 250.0);
    outside.WriteRegion((strDir + QStringLiteral("/out.hobj")).toStdString().c_str());
    ps.set("maskFile", strDir + QStringLiteral("/out.hobj"));
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    HalconCpp::HSystem::SetSystem("clip_region", "true");
    CHECK(strErr.contains("超出参考图"));
    // 掩模文件不存在
    ps.set("maskFile", strDir + QStringLiteral("/nope.hobj"));
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains("nope.hobj"));
}
// 20261105 ZJH P6-3（用户 11-05 拍板）：与轮廓相交 / 过近的负区域不再训练失败——自动让开轮廓再训；整块贴着轮廓的让掉、不带负区域训
TEST_CASE("形状匹配 负区域: 区域内有杂波则剔除、无杂波则找到且 clutterScore 有限；与轮廓相交的负区域自动让开") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = tempDir("clutter");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    HRegion clutter; clutter.GenRectangle1(80.0, 160.0, 120.0, 190.0);   // 零件右侧空白处
    const QString strClutter = strDir + QStringLiteral("/clutter.hobj");
    clutter.WriteRegion(strClutter.toStdString().c_str());
    ParamSet ps;
    ps.set("refImage", strRef); ps.set("modelRoi", roi(60, 60, 140, 160)); ps.set("trainRequest", 1); ps.set("minScore", 0.5);
    ps.set("clutterFile", strClutter); ps.set("maxClutter", 0.1);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    Rig rig(synthPart());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK_FALSE(std::isnan(rig.d("clutterScore")));
    CHECK(rig.d("clutterScore") < 0.1);
    // 20260907 ZJH 几何假设校正：原方案画一个半径 8 的小圆（面积约占负区域 16%），实测 clutterScore≈0.072，仍低于
    // maxClutter=0.1，不足以触发 HALCON 的杂波剔除——是 brief 的杂波强度假设偏弱，不是算子缺陷。改成整块填满负区域，
    // 确保杂波贡献显著越过阈值，才能验证「剔除」这一支
    HRegion blob; blob.GenRectangle1(80.0, 160.0, 120.0, 190.0);
    rig.setImage(synthPart().PaintRegion(blob, 220.0, "fill"));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    // 第二个实例只靠 .gshm + clutterFile 读回（V1 成立时 use_clutter=true 直接可用；否则会走重训——两种路径结果一致）
    std::unique_ptr<ITool> pOther = registry.create("ShapeMatch");
    REQUIRE_MESSAGE(pOther->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pOther->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    // 与轮廓相交
    HRegion bad; bad.GenRectangle1(75.0, 65.0, 90.0, 80.0);   // 压住矩形左上角
    bad.WriteRegion((strDir + QStringLiteral("/bad.hobj")).toStdString().c_str());
    ps.set("clutterFile", strDir + QStringLiteral("/bad.hobj"));
    // 20260907 ZJH 裁定 T4-2：这个相交程度下 HALCON 自己在 TrainGenericShapeModel 里先抛 #8515（H_ERR_SM_CL_CONT）——
    // 20261105 ZJH P6-3：不再拒，先不带负区域训一份拿轮廓、负区域扣掉轮廓外扩一圈再训：训成、干净件照样找到、负区域还在（剩下的那块在亮矩形内部的平坦处）
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    rig.setImage(synthPart());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK_FALSE(std::isnan(rig.d("clutterScore")));   // 20261105 ZJH 还带着负区域
    // 20261105 ZJH 整块贴着轮廓（亮矩形上沿那条边上一窄条）：让开后一点不剩——不带负区域训，照样找到（clutterScore = NaN）
    HRegion hug; hug.GenRectangle1(79.0, 90.0, 81.0, 100.0);
    hug.WriteRegion((strDir + QStringLiteral("/hug.hobj")).toStdString().c_str());
    ps.set("clutterFile", strDir + QStringLiteral("/hug.hobj"));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(std::isnan(rig.d("clutterScore")));
    // 20261105 ZJH P6 评审 1：摘要记着「整块让掉」；新实例读回盘上那份（不重训：模型文件不被重写），照样找到
    QString strGshm, strJson;
    for (const QFileInfo& fi : QDir(strDir).entryInfoList(QDir::Files)) {
        if (fi.fileName().endsWith(QStringLiteral(".gshm")) && !fi.fileName().contains(QStringLiteral(".tmp"))) strGshm = fi.absoluteFilePath();
        if (fi.fileName().endsWith(QStringLiteral(".model.json"))) strJson = fi.absoluteFilePath();
    }
    REQUIRE_FALSE(strGshm.isEmpty());
    REQUIRE_FALSE(strJson.isEmpty());
    {
        QFile f(strJson);
        REQUIRE(f.open(QIODevice::ReadOnly));
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        CHECK(o.value(QStringLiteral("clutterDropped")).toBool());
        CHECK(o.value(QStringLiteral("clutterTrimPx")).toInt() >= 3);
    }
    const QDateTime tBefore = QFileInfo(strGshm).lastModified();
    QThread::msleep(1100);   // 20261105 ZJH 文件时刻分辨率：重写了时刻一定变
    std::unique_ptr<ITool> pFresh = registry.create("ShapeMatch");
    REQUIRE_MESSAGE(pFresh->applyParams(ps, &strErr), strErr.toStdString());
    CHECK(QFileInfo(strGshm).lastModified() == tBefore);   // 20261105 ZJH 没重训
    REQUIRE(pFresh->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
}
