// 20260903 ZJH 形状匹配：合成参考图训练（applyParams 里的唯一重活）→ 平移旋转后的图上找到并给出位姿/基准系；
// .shm 落盘后第二个实例只靠 modelFile 就能用；无模型 ConfigError；load(save()) 恒等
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
#include <QJsonObject>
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
// 20260903 ZJH 合成零件：200×200 暗底，中央一块 60×40 亮矩形 + 右上角一个亮圆（打破旋转对称，角度才唯一）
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
// 20260903 ZJH 绕 (100,100) 转 angleDeg 再平移 (dRow, dCol)：HALCON 自己的约定生成，找到的角度就该等于 angleDeg
HImage moved(const HImage& src, double dRow, double dCol, double dAngleDeg) {
    HHomMat2D mat;
    mat.HomMat2dIdentity();
    mat = mat.HomMat2dRotate(dAngleDeg * 3.14159265358979 / 180.0, 100.0, 100.0);
    mat = mat.HomMat2dTranslate(dRow, dCol);
    return src.AffineTransImage(mat, "constant", "false");
}
QVariantMap roi(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }
}
TEST_CASE("形状匹配: 训练 → 位姿与基准系正确 → .shm 落盘 → 第二个实例直接读模型；无模型 ConfigError") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    CHECK(pTool->category() == "定位");
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_shapematch_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    const QString strModel = strDir + QStringLiteral("/model.shm");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    ParamSet ps;
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));                          // 没参考图也没模型：允许，run 时 ConfigError
    auto pFrame = std::make_shared<Frame>();
    pFrame->hoImage = synthPart();
    ResultTable table;
    table.setImage("图像源", "image", pFrame->hoImage);
    RunContext rc; rc.frame = pFrame; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "形状匹配";
    CHECK(pTool->run(ctx) == ToolStatus::ConfigError);
    CHECK(ctx.strError.contains("未训练"));
    // 20260903 ZJH 训练：refImage + ROI + trainRequest 变化
    ps.set("refImage", strRef);
    ps.set("modelFile", strModel);
    ps.set("modelRoi", roi(60, 60, 140, 160));
    ps.set("trainRequest", 1);
    ps.set("minScore", 0.6);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    CHECK(QFile::exists(strModel));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);                          // 原图上找：位姿 (100,100,0)
    CHECK(table.scalar("形状匹配.found")[0].toBool());
    CHECK(table.scalar("形状匹配.row")[0].toDouble() == doctest::Approx(100.0).epsilon(0.02));
    CHECK(table.scalar("形状匹配.col")[0].toDouble() == doctest::Approx(110.0).epsilon(0.02));   // ROI 几何中心 (100,110)
    CHECK(std::abs(table.scalar("形状匹配.angle")[0].toDouble()) < 1.0);
    CHECK(table.scalar("形状匹配.score")[0].toDouble() > 0.9);
    CHECK(table.scalar("形状匹配.ok")[0].toBool());
    REQUIRE(table.hasFrameMat("形状匹配.base"));
    // 20260903 ZJH 平移 (20,15) 旋转 10°：位姿跟着走，base 把参考图上的点映射到当前图
    HImage img2 = moved(synthPart(), 20.0, 15.0, 10.0);
    table.setImage("图像源", "image", img2);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("形状匹配.found")[0].toBool());
    CHECK(table.scalar("形状匹配.angle")[0].toDouble() == doctest::Approx(10.0).epsilon(0.15));
    CHECK(table.scalar("形状匹配.score")[0].toDouble() > 0.8);
    const HHomMat2D base = table.frameMat("形状匹配.base");
    // 20260903 ZJH HALCON 偏差（HHomMat2D.h 确认）：double 重载是 double AffineTransPoint2d(double Px, double Py, double* Qy) const——
    // 只带一个出参 Qy，变换后的第一个坐标由返回值给出，不是原计划的 (Px,Py,*Qx,*Qy) 四参数形式。Px/Py 仍按本项目一贯的 row/col
    // 顺序传入（base 由 VectorAngleToRigid(Row,Column,...) 构造），故返回值对应 RowTrans、*Qy 对应 ColTrans
    double dCol = 0;
    const double dRow = base.AffineTransPoint2d(100.0, 100.0, &dCol);      // 旋转中心 (100,100) 只平移
    CHECK(dRow == doctest::Approx(120.0).epsilon(0.02));
    CHECK(dCol == doctest::Approx(115.0).epsilon(0.02));
    const QVector<OverlayItem> ov = overlaysFromList(table.scalar("形状匹配.overlay"));
    REQUIRE(!ov.isEmpty());
    CHECK(ov[0].kind == OverlayKind::Polyline);
    CHECK(ov[0].color == OverlayColor::Ok);
    CHECK(ov[0].pts.size() >= 20);
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("形状匹配.items"));
    REQUIRE(items.size() == 1);
    CHECK(items[0].strName == "分数");
    CHECK(items[0].bOk);
    // 20260903 ZJH 找不到：空白图 → found=false、ok=false、状态仍 Ok（业务结果）、轮廓红色画在上一次位姿? 不——不画
    HImage blank; blank.GenImageConst("byte", 200, 200);
    table.setImage("图像源", "image", blank);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar("形状匹配.found")[0].toBool());
    CHECK_FALSE(table.scalar("形状匹配.ok")[0].toBool());
    CHECK(overlaysFromList(table.scalar("形状匹配.overlay")).isEmpty());
    // 20260903 ZJH 第二个实例：只给 modelFile 与 ROI（重建 base 用的参考原点），不给 refImage，直接读 .shm
    std::unique_ptr<ITool> pOther = registry.create("ShapeMatch");
    ParamSet ps2;
    ps2.set("modelFile", strModel);
    ps2.set("modelRoi", roi(60, 60, 140, 160));
    ps2.set("minScore", 0.6);
    REQUIRE_MESSAGE(pOther->applyParams(ps2, &strErr), strErr.toStdString());
    table.setImage("图像源", "image", img2);
    ToolContext ctx2(rc); ctx2.strNode = "形状匹配";
    CHECK(pOther->run(ctx2) == ToolStatus::Ok);
    CHECK(table.scalar("形状匹配.found")[0].toBool());
    CHECK(table.scalar("形状匹配.angle")[0].toDouble() == doctest::Approx(10.0).epsilon(0.15));
}
// 20260904 ZJH 终审 C1 回归：base 的参考原点必须**跟着当前这份模型走**。旧实现里，只改 modelRoi 而不递增 trainRequest 时，
// applyParams 会把按**旧区域**训出来的 .shm 原样读回来，run() 却拿**新区域**中心当参考原点算 base ——
// 找得到、分数正常、一条错都不报，但 base 平白多出两个区域中心之差的常量平移，下游卡尺/找圆的 ROI 全体偏移。
// 本用例钉死两条允许的出路：有参考图就当场重训；没有参考图就作废模型报 ConfigError。「旧模型 + 新原点」一条也不许留
TEST_CASE("形状匹配: 改 modelRoi 不重训——有参考图当场重训、无参考图 ConfigError，绝不复用旧模型") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_shapematch_roi_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    const QString strModel = strDir + QStringLiteral("/model.shm");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    // 20260904 ZJH 区域 A：外接矩形 (60,60)-(140,160)，中心 (100,110) —— HALCON 把模型原点放在这里，找到的 row/col 就是它
    ParamSet ps;
    ps.set("refImage", strRef);
    ps.set("modelFile", strModel);
    ps.set("modelRoi", roi(60, 60, 140, 160));
    ps.set("trainRequest", 1);
    ps.set("minScore", 0.6);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    auto pFrame = std::make_shared<Frame>();
    pFrame->hoImage = synthPart();
    ResultTable table;
    table.setImage("图像源", "image", pFrame->hoImage);
    RunContext rc; rc.frame = pFrame; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "形状匹配";
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("形状匹配.col")[0].toDouble() == doctest::Approx(110.0).epsilon(0.02));   // 原点 = 区域 A 中心
    // 20260904 ZJH 区域 B：外接矩形 (60,50)-(140,160)，中心 (100,105) —— 只改 modelRoi，trainRequest 一动不动。
    // 参考图还在，所以正确行为是「当场按区域 B 重训」，找到的原点随之变成 105
    ps.set("modelRoi", roi(60, 50, 140, 160));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("形状匹配.row")[0].toDouble() == doctest::Approx(100.0).epsilon(0.02));
    CHECK(table.scalar("形状匹配.col")[0].toDouble() == doctest::Approx(105.0).epsilon(0.02));   // 旧实现这里仍是 110
    // 20260904 ZJH 决定性断言：参考图与当前图是同一张，模型又是按当前区域训的，所以 base 必须是单位阵。
    // 旧实现的 base = VectorAngleToRigid(区域B中心, 找到的旧模型原点) = 列方向 +5 的平移，这条会当场炸
    const HHomMat2D base = table.frameMat("形状匹配.base");
    double dColOut = 0;
    const double dRowOut = base.AffineTransPoint2d(30.0, 40.0, &dColOut);
    CHECK(dRowOut == doctest::Approx(30.0).epsilon(0.01));
    CHECK(dColOut == doctest::Approx(40.0).epsilon(0.01));
    // 20260904 ZJH 另一半：没有参考图可重训时必须作废模型。第二个实例只给 modelFile + 区域 B（与盘上那份 .shm 配套），
    // 先跑通一轮证明模型读得动；再把区域改回 A 而不递增 trainRequest —— 这时只能报 ConfigError，绝不许静默复用
    std::unique_ptr<ITool> pOther = registry.create("ShapeMatch");
    ParamSet ps2;
    ps2.set("modelFile", strModel);
    ps2.set("modelRoi", roi(60, 50, 140, 160));
    ps2.set("minScore", 0.6);
    REQUIRE_MESSAGE(pOther->applyParams(ps2, &strErr), strErr.toStdString());
    ToolContext ctx2(rc); ctx2.strNode = "形状匹配";
    REQUIRE(pOther->run(ctx2) == ToolStatus::Ok);
    CHECK(table.scalar("形状匹配.col")[0].toDouble() == doctest::Approx(105.0).epsilon(0.02));
    ps2.set("modelRoi", roi(60, 60, 140, 160));
    REQUIRE_MESSAGE(pOther->applyParams(ps2, &strErr), strErr.toStdString());   // 参数本身合法，applyParams 不算失败
    CHECK(pOther->run(ctx2) == ToolStatus::ConfigError);                        // 不合格的是「当前没有可用模型」这个状态
    CHECK(ctx2.strError.contains("模型区域"));
    CHECK_FALSE(table.scalar("形状匹配.ok")[0].toBool());                        // 提前 return 也留下显式的 ok=false
    CHECK_FALSE(table.scalar("形状匹配.found")[0].toBool());
}
TEST_CASE("形状匹配: 参数分层与 load(save()) 恒等；坏参考图路径报错但不崩") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    int nField = 0, nExpert = 0, nJudge = 0;
    bool bRoiShape = false;
    for (const ParamSpec& s : pTool->paramSpecs()) {
        if (s.tier == ParamTier::Field) ++nField; else if (s.tier == ParamTier::Expert) ++nExpert; else if (s.tier == ParamTier::Judge) ++nJudge;
        if (s.strKey == "modelRoi") { CHECK(s.type == ParamType::Roi); bRoiShape = !s.lstEnumText.isEmpty() && s.lstEnumText[0] == "rect1"; }
        CHECK_FALSE(s.strGroup.isEmpty());
    }
    CHECK(nField == 18);   // 模型5(modelRoi train editMask editClutter inspect) + 查找6(minScore angleStart angleExtent maxOverlap numMatches sortBy) + 缩放7(scaleMode iso×2 row×2 col×2)
    CHECK(nExpert == 19);  // 输入1 + 模型5(refImage modelFile maskFile clutterFile trainRequest) + 建模6(numLevels contrast contrastLow minContrast polarity maxDeformation) + 查找3(greediness subpixel timeoutMs) + 原点2 + 负区域2
    CHECK(nJudge == 2);    // scoreMin countMin
    CHECK(bRoiShape);
    ParamSet ps;
    ps.set("minScore", 5.0);                                            // 钳到 1
    ps.set("angleExtent", 360.0);
    ps.set("subpixel", "least_squares");
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o; pTool->save(o);
    CHECK(o.value("minScore").toDouble() == doctest::Approx(1.0));
    std::unique_ptr<ITool> pOther = registry.create("ShapeMatch");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
    ps.set("refImage", "Z:/nope/nothing.png");
    ps.set("modelRoi", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 50.0}, {"c2", 50.0}});
    ps.set("trainRequest", 7);
    CHECK_FALSE(pTool->applyParams(ps, &strErr));                       // 读不到参考图：applyParams 报错，不抛
    CHECK(strErr.contains("nothing.png"));
    // 20260907 ZJH SM Task 2：两键区间关系 validate 管不了，fromSet 自己补；文案要点名键
    ParamSet psBad;
    psBad.set("scaleMode", "iso"); psBad.set("isoScaleMin", 1.2); psBad.set("isoScaleMax", 0.8);
    CHECK_FALSE(pTool->applyParams(psBad, &strErr));
    CHECK(strErr.contains("isoScaleMin"));
    ParamSet psBad2;
    psBad2.set("contrastLow", 50); psBad2.set("contrast", 20);
    CHECK_FALSE(pTool->applyParams(psBad2, &strErr));
    CHECK(strErr.contains("contrastLow"));
    // 20260907 ZJH 修复轮 1（终审 Important）：fromJson 没有返回值通道给调用方，fromSet 拒绝时必须原地保留旧参数，
    // 不能在成员被逐个覆盖到一半时就地报废。先记一份"坏值加载之前"的快照：contrast/contrastLow 走到这里都还没
    // 被显式设过，仍是缺省值 0——先坐实这一点，后面的相等断言才不是巧合
    QJsonObject oBeforeBadLoad; pTool->save(oBeforeBadLoad);
    const int nContrastBefore = oBeforeBadLoad.value("contrast").toInt();
    const int nContrastLowBefore = oBeforeBadLoad.value("contrastLow").toInt();
    CHECK(nContrastBefore == 0);
    CHECK(nContrastLowBefore == 0);
    QJsonObject badJson = oBeforeBadLoad;
    badJson["contrastLow"] = 50; badJson["contrast"] = 20;   // 违反 contrastLow ≤ contrast
    pTool->load(badJson);                                     // load() 没有返回值通道，坏值只能被拒绝并原地保留旧参数
    QJsonObject o3; pTool->save(o3);
    CHECK(o3.value("contrast").toInt() == nContrastBefore);
    CHECK(o3.value("contrastLow").toInt() == nContrastLowBefore);
    CHECK(o3.value("contrast").toInt() == 0);
    CHECK(o3.value("contrastLow").toInt() == 0);
    // 20260907 ZJH 修复轮 1：补齐此前没测到的两条区间关系——aniso 的行/列缩放范围、clutterContrast≥minContrast
    ParamSet psBad3;
    psBad3.set("scaleMode", "aniso"); psBad3.set("scaleRowMin", 1.2); psBad3.set("scaleRowMax", 0.8);
    CHECK_FALSE(pTool->applyParams(psBad3, &strErr));
    CHECK(strErr.contains("scaleRowMin"));
    ParamSet psBad4;
    psBad4.set("scaleMode", "aniso"); psBad4.set("scaleColMin", 1.2); psBad4.set("scaleColMax", 0.8);
    CHECK_FALSE(pTool->applyParams(psBad4, &strErr));
    CHECK(strErr.contains("scaleColMin"));
    ParamSet psBad5;
    psBad5.set("clutterContrast", 10); psBad5.set("minContrast", 20);
    CHECK_FALSE(pTool->applyParams(psBad5, &strErr));
    CHECK(strErr.contains("clutterContrast"));
    // 20260907 ZJH 修复轮 1：拒绝之后紧跟一次合法调用必须照常成功——证明局部对象没有把工具卡在半成品状态。
    // 用一个全新工具实例单独验证（不复用 pTool），避免与本用例前面 refImage/trainRequest 的历史状态互相干扰
    // （pTool 此刻 trainRequest 还停在第 224 行那次失败训练遗留的 7，若在它上面接一个没写 trainRequest 的
    // ParamSet，validate() 会把 trainRequest 填回缺省 0，被 applyParams 误判成"trainRequest 变了"而触发重训，
    // 这是与本次修复无关的既有调用惯例，不是 fromSet 半成品的证据，所以换一个从未成功过的干净实例来测）
    std::unique_ptr<ITool> pClean = registry.create("ShapeMatch");
    ParamSet psCleanBad;
    psCleanBad.set("scaleMode", "iso"); psCleanBad.set("isoScaleMin", 1.2); psCleanBad.set("isoScaleMax", 0.8);
    CHECK_FALSE(pClean->applyParams(psCleanBad, &strErr));
    ParamSet psGood;
    psGood.set("minScore", 0.6);
    CHECK(pClean->applyParams(psGood, &strErr));
}
