// 20260917 ZJH 形状匹配·纹理模板（用户 09-17：20 MP 红外同轴光图上训出来的模型「干扰太多」——549243 点 / 89610 条轮廓，全是点阵纹理）。
// 这一组用例照的是三个设计选择：
// (1) **缺省自动**：HALCON 自动训完若模型首层点数超过模型区域周长的 10 倍（纹理特征），自动改成「平滑逐级 3→9 × 分位数 p99.5→p96
//     定高阈、0.7× 低阈、周长/80 最小段长」重训，合格候选 = 点数 ≥ 100、平均段长 ≥ 12 px、点数 ≤ 周长 3 倍，各档按平均段长选优；
//     干净的件一个数都不变；
// (2) 训练时用了平滑，查找时对输入图做同样的平滑，且平滑尺寸随模型落盘（.model.json 的 smoothApplied），只给 modelFile 的第二个实例同样照做；
// (3) textureMode=off 回到纯 HALCON 行为；templateSmooth / minSize / contrast 手填的数值优先于自动。
// 真机数：同一区域自动 → 816 点 / 15 条轮廓、8 层、顶层 27 点，±180° 一次查找 0.011 s，参考图 0.993、另一件 0.912（HALCON 自动是 2 层、51 s、超时）
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>
#include <QVariantMap>
#include <HalconCpp.h>
#include <algorithm>
#include <cmath>
using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;
namespace {
constexpr double kPi = 3.14159265358979323846;
std::unique_ptr<ITool> loadShapeMatch(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("ShapeMatch"));
}
struct DirGuard { QString strDir; ~DirGuard() { QDir(strDir).removeRecursively(); } };
QString tempDir(const char* szTag) {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_smtex_") + QLatin1String(szTag) + QLatin1Char('_') + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(strDir);
    return strDir;
}
// 纹理件：800×800 灰 30 底，圆角矩形（rows 200..700 / cols 250..750，圆角 r=120）灰 200，**轮廓先糊过**（GaussFilter 7，像过曝的软边）；
// 件内每 5 px 一个 r=1.5 的暗点（灰 80）尖锐地盖在上面，再 GaussFilter(3)——与现场那批图同一种病：纹理的梯度和轮廓在一个量级。
// 校准（scratch 里跑 HALCON 自动）：自动阈值 20/21，首层 18607 点 / 4547 条轮廓，点数是区域周长的 15 倍；点画成灰 100 或 110 时
// HALCON 自动恰好能分开（1 条轮廓、431 点），那种图触发不了纹理模式，用例照不出问题——HALCON 的自动估计对灰度并不单调
HImage synthTextured() {
    HImage img; img.GenImageConst("byte", 800, 800); img = img.ScaleImage(0.0, 30.0);
    HRegion a; a.GenRectangle1(200.0, 370.0, 700.0, 630.0);
    HRegion b; b.GenRectangle1(320.0, 250.0, 580.0, 750.0);
    HRegion body = a.Union2(b);
    for (double r : {320.0, 580.0}) for (double c : {370.0, 630.0}) { HRegion k; k.GenCircle(r, c, 120.0); body = body.Union2(k); }
    img = img.PaintRegion(body, 200.0, "fill").GaussFilter(7);
    HRegion grid; grid.GenGridRegion(5, 5, "points", 800, 800);
    const HRegion dots = grid.DilationCircle(1.5).Intersection(body.ErosionCircle(5.5));
    img = img.PaintRegion(dots, 80.0, "fill");
    return img.GaussFilter(3);
}
// 干净件：与 TestShapeMatch 的 synthPart 同款——200×200 暗底，60×40 亮矩形 + 右上角亮圆
HImage synthClean() {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 30.0);
    HRegion rect; rect.GenRectangle1(80.0, 70.0, 119.0, 129.0);
    HRegion dot; dot.GenCircle(70.0, 140.0, 8.0);
    img = img.PaintRegion(rect, 220.0, "fill");
    return img.PaintRegion(dot, 220.0, "fill");
}
HImage moved(const HImage& src, double dRow, double dCol, double dAngleDeg, double dCenterRow, double dCenterCol) {
    HHomMat2D mat; mat.HomMat2dIdentity();
    mat = mat.HomMat2dRotate(dAngleDeg * kPi / 180.0, dCenterRow, dCenterCol);
    mat = mat.HomMat2dTranslate(dRow, dCol);
    return src.AffineTransImage(mat, "constant", "false");
}
QVariantMap roi(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }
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
};
// 模型资产：首层轮廓（.contours.hobj）的条数与点数，训练摘要（.model.json）
struct ModelStats { qint64 nContours = 0, nPoints = 0; QJsonObject json; };
ModelStats readStats(const QString& strStem) {
    ModelStats s;
    HXLDCont cont; cont.ReadObject((strStem + QStringLiteral(".contours.hobj")).toStdString().c_str());
    s.nContours = cont.CountObj();
    for (Hlong i = 1; i <= s.nContours; ++i) { HTuple r, c; cont.SelectObj(i).GetContourXld(&r, &c); s.nPoints += r.Length(); }
    QFile f(strStem + QStringLiteral(".model.json"));
    if (f.open(QIODevice::ReadOnly)) s.json = QJsonDocument::fromJson(f.readAll()).object();
    return s;
}
}   // namespace

TEST_CASE("形状匹配·纹理模板: 缺省自动——纹理件训出来只剩轮廓、平移旋转后仍找到；第二个实例只读模型同样带平滑；干净件一个数不变") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = tempDir("auto");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/tex.png");
    const QString strStem = strDir + QStringLiteral("/tex");
    const HImage img = synthTextured();
    img.WriteImage("png", 0, strRef.toStdString().c_str());
    // 模型区域：左上圆角附近 300×300，周长 1200；件内点阵每 5 px 一个，区域里有上千个点
    ParamSet ps;
    ps.set("refImage", strRef); ps.set("modelFile", strStem + QStringLiteral(".gshm"));
    ps.set("modelRoi", roi(150, 200, 450, 500)); ps.set("trainRequest", 1);
    ps.set("angleStart", -30.0); ps.set("angleExtent", 60.0); ps.set("minScore", 0.5);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    const ModelStats st = readStats(strStem);
    INFO("contours=" << st.nContours << " points=" << st.nPoints << " json=" << QJsonDocument(st.json).toJson(QJsonDocument::Compact).toStdString());
    CHECK(st.json.value("textureMode").toBool());
    CHECK(st.json.value("smoothApplied").toInt() >= 3);
    CHECK(st.nContours <= 60);                    // 轮廓：一段圆弧 + 两条直边被低对比处切成的若干长段（真图 30 条）
    CHECK(st.nPoints / std::max<qint64>(1, st.nContours) >= 12);   // 平均段长 ≥ 12 px：长段是轮廓，碎段是纹理（真图 26 vs 4）
    CHECK(st.nPoints <= 3 * 1200);                // 点数落到周长 3 倍以内（纹理模式的收敛判据）
    CHECK(st.nPoints >= 200);                     // 但不能只剩零星几个点（那样位姿靠不住）
    // 原图：位姿 = 训练域重心 (300,350)
    Rig rig(img);
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(rig.d("row") == doctest::Approx(300.0).epsilon(0.01));
    CHECK(rig.d("col") == doctest::Approx(350.0).epsilon(0.01));
    CHECK(rig.d("score") > 0.9);
    // 平移 (12.3,-7.6) 转 5°（绕重心）：位姿到 1 px / 0.3°，分数 > 0.85
    rig.setImage(moved(img, 12.3, -7.6, 5.0, 300.0, 350.0));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(std::abs(rig.d("row") - 312.3) < 1.0);
    CHECK(std::abs(rig.d("col") - 342.4) < 1.0);
    CHECK(std::abs(rig.d("angle") - 5.0) < 0.3);
    CHECK(rig.d("score") > 0.85);
    // 第二个实例只给 modelFile：平滑尺寸从 .model.json 读回，查找时同样平滑，分数与第一个实例同档
    std::unique_ptr<ITool> pOther = registry.create("ShapeMatch");
    REQUIRE(pOther);
    ParamSet ps2;
    ps2.set("modelFile", strStem + QStringLiteral(".gshm")); ps2.set("modelRoi", roi(150, 200, 450, 500));
    ps2.set("angleStart", -30.0); ps2.set("angleExtent", 60.0); ps2.set("minScore", 0.5);
    REQUIRE_MESSAGE(pOther->applyParams(ps2, &strErr), strErr.toStdString());
    Rig rig2(moved(img, 12.3, -7.6, 5.0, 300.0, 350.0));
    REQUIRE(pOther->run(rig2.ctx) == ToolStatus::Ok);
    CHECK(rig2.b("found"));
    CHECK(std::abs(rig2.d("row") - 312.3) < 1.0);
    CHECK(rig2.d("score") > 0.85);
    // 干净件：自动训练不进纹理模式，模型与以前一样（两条轮廓、HALCON 自己估的对比度、不平滑）
    std::unique_ptr<ITool> pClean = registry.create("ShapeMatch");
    REQUIRE(pClean);
    const QString strRefC = strDir + QStringLiteral("/clean.png");
    const QString strStemC = strDir + QStringLiteral("/clean");
    synthClean().WriteImage("png", 0, strRefC.toStdString().c_str());
    ParamSet psC;
    psC.set("refImage", strRefC); psC.set("modelFile", strStemC + QStringLiteral(".gshm"));
    // 20260921 ZJH 显式给 contrast=0（自动）：本用例钉的就是"HALCON 自动估的高阈"那条路。
    // 用户 09-21 把对比度缺省定成 20，不写这一句就不再走自动，断言 >60 自然不成立 ——
    // 红的原因会变成"缺省改了"而不是"自动估错了"
    psC.set("contrast", 0);
    psC.set("modelRoi", roi(60, 60, 140, 160)); psC.set("trainRequest", 1);
    REQUIRE_MESSAGE(pClean->applyParams(psC, &strErr), strErr.toStdString());
    const ModelStats sc = readStats(strStemC);
    INFO("clean contours=" << sc.nContours << " points=" << sc.nPoints);
    CHECK_FALSE(sc.json.value("textureMode").toBool());
    CHECK(sc.json.value("smoothApplied").toInt() == 0);
    CHECK(sc.nContours == 2);
    CHECK(sc.json.value("contrastHigh").toDouble() > 60.0);   // HALCON 自动估的高阈（干净台阶边约 110），不是纹理规则算的
}

TEST_CASE("形状匹配·纹理模板: textureMode=off 回到纯 HALCON 行为（纹理全进模型）；手填 templateSmooth/对比度/minSize 时按手填的来；load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = tempDir("off");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/tex.png");
    const QString strStem = strDir + QStringLiteral("/tex");
    const HImage img = synthTextured();
    img.WriteImage("png", 0, strRef.toStdString().c_str());
    ParamSet ps;
    ps.set("refImage", strRef); ps.set("modelFile", strStem + QStringLiteral(".gshm"));
    ps.set("modelRoi", roi(150, 200, 450, 500)); ps.set("trainRequest", 1);
    ps.set("textureMode", QStringLiteral("off"));
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    const ModelStats stOff = readStats(strStem);
    INFO("off: contours=" << stOff.nContours << " points=" << stOff.nPoints);
    CHECK_FALSE(stOff.json.value("textureMode").toBool());
    CHECK(stOff.json.value("smoothApplied").toInt() == 0);
    CHECK(stOff.nContours > 100);                 // 纹理点阵全进了模型：这就是用户看到的「干扰太多」
    // 手填：平滑 7 + 对比度 40/28 + 最小段长 30，纹理模式关着也能训出干净模型——这条是给知道自己要什么的人留的
    // 20260921 ZJH 角度窗也在这里一起给：下面合成的是转 -4° 的件，而用户 09-21 把缺省定成
    // 起始角 0 / 角度范围 5（搜索窗 0..5°），-4° 落在窗外。
    // 注意必须加进**这一份** ps 再整体提交——applyParams 吃的是整份参数集，
    // 另起一个只有两个键的 ParamSet 去调，会把这里手填的平滑/对比度/最小段长全冲成缺省
    ps.set("angleStart", -15.0); ps.set("angleExtent", 30.0);
    ps.set("templateSmooth", 7); ps.set("contrast", 40); ps.set("contrastLow", 28); ps.set("minSize", 30);
    ps.set("trainRequest", 2);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    const ModelStats stManual = readStats(strStem);
    INFO("manual: contours=" << stManual.nContours << " points=" << stManual.nPoints);
    CHECK(stManual.json.value("smoothApplied").toInt() == 7);
    CHECK(stManual.json.value("contrastHigh").toDouble() == doctest::Approx(40.0));
    CHECK(stManual.json.value("contrastLow").toDouble() == doctest::Approx(28.0));
    CHECK(stManual.nPoints / std::max<qint64>(1, stManual.nContours) >= 12);
    Rig rig(moved(img, 5.0, 3.0, -4.0, 300.0, 350.0));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(std::abs(rig.d("angle") + 4.0) < 0.3);
    // 三个新键进 JSON 且 load(save()) 恒等；缺省值分别是 auto / 0 / 0
    QJsonObject o1; pTool->save(o1);
    CHECK(o1.value("textureMode").toString() == QStringLiteral("off"));
    CHECK(o1.value("templateSmooth").toInt() == 7);
    CHECK(o1.value("minSize").toInt() == 30);
    std::unique_ptr<ITool> pCopy = registry.create("ShapeMatch");
    REQUIRE(pCopy);
    pCopy->load(o1);
    QJsonObject o2; pCopy->save(o2);
    CHECK(o1 == o2);
    std::unique_ptr<ITool> pFresh = registry.create("ShapeMatch");
    REQUIRE(pFresh);
    QJsonObject oDef; pFresh->save(oDef);
    CHECK(oDef.value("textureMode").toString() == QStringLiteral("auto"));
    CHECK(oDef.value("templateSmooth").toInt() == 0);
    CHECK(oDef.value("minSize").toInt() == 0);
    // 平滑尺寸只认奇数：填 4 被拒并点名
    ParamSet psBad = ps; psBad.set("templateSmooth", 4);
    CHECK_FALSE(pTool->applyParams(psBad, &strErr));
    CHECK(strErr.contains("templateSmooth"));
}
