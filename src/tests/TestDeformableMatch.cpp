// 20260916 ZJH M6e P5 形变匹配（书 11.4.5–11.4.7）：这一组用例照的是三个设计选择——
// (1) 三种模式一个节点、同一套输出口径：row/col/score 永远有；angle 局部形变为 NaN；hom 只有透视/描述符给；
// (2) base 的口径：局部 = 纯平移；透视/描述符 = 单应在模型区域四角上的最小二乘仿射逼近，中心点误差小于 1 px；
// (3) 资产链路与 NCC 同款：.dfm/.dsm + .model.json（带模式），第二个实例只给 modelFile 也能重建同一个 base；模式不符拒装
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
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
#include <algorithm>
#include <cmath>
using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;
namespace {
constexpr double kPi = 3.14159265358979323846;
void loadPlugins(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
}
struct DirGuard { QString strDir; ~DirGuard() { QDir(strDir).removeRecursively(); } };
QString tempDir(const char* szTag) {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_dfm_") + QLatin1String(szTag) + QLatin1Char('_') + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(strDir);
    return strDir;
}
// 合成「芯片」：260×260 灰 90 底，rows/cols 60..149 上 9×9 个 10 px 方格、灰度由 LCG 定（30..230），角点几十个、边缘上百条、
// 无旋转对称；再加一个暗圆 (45,190) r 7 在格子外打破任何残余对称。GaussFilter(3) 让边缘有过渡
HImage synthChip() {
    HImage img;
    img.GenImageConst("byte", 260, 260);
    img = img.ScaleImage(0.0, 90.0);
    unsigned int nSeed = 12345u;
    for (int r = 0; r < 9; ++r) {
        for (int c = 0; c < 9; ++c) {
            nSeed = nSeed * 1103515245u + 12345u;
            const double dGray = 30.0 + static_cast<double>((nSeed >> 16) % 201);
            HRegion cell; cell.GenRectangle1(60.0 + r * 10, 60.0 + c * 10, 69.0 + r * 10, 69.0 + c * 10);
            img = img.PaintRegion(cell, dGray, "fill");
        }
    }
    HRegion dot; dot.GenCircle(45.0, 190.0, 7.0);
    img = img.PaintRegion(dot, 20.0, "fill");
    return img.GaussFilter(3);
}
// 绕模型区域中心 (105,105) 转 dAngleDeg 再平移 (dRow, dCol)
HHomMat2D moveMat(double dRow, double dCol, double dAngleDeg) {
    HHomMat2D mat;
    mat.HomMat2dIdentity();
    mat = mat.HomMat2dRotate(dAngleDeg * kPi / 180.0, 105.0, 105.0);
    return mat.HomMat2dTranslate(dRow, dCol);
}
// 带轻微透视的单应：模型区域四角 (50,50)(50,160)(160,160)(160,50) → 一个略呈梯形、整体右移下移并转过一点的四边形
HHomMat2D perspMat() {
    HTuple px, py, qx, qy;
    px.Append(50.0).Append(50.0).Append(160.0).Append(160.0);
    py.Append(50.0).Append(160.0).Append(160.0).Append(50.0);
    qx.Append(62.0).Append(58.0).Append(176.0).Append(180.0);
    qy.Append(70.0).Append(184.0).Append(178.0).Append(66.0);
    HHomMat2D h;
    h.VectorToProjHomMat2d(px, py, qx, qy, "normalized_dlt", HTuple(), HTuple(), HTuple(), HTuple(), HTuple(), HTuple());
    return h;
}
QPointF projRC(const HHomMat2D& h, double dRow, double dCol) {
    double dQy = 0, dQw = 1;
    const double dQx = h.ProjectiveTransPoint2d(dRow, dCol, 1.0, &dQy, &dQw);
    return QPointF(dQx / dQw, dQy / dQw);   // x=row y=col
}
QVariantMap roi(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }
struct Rig {
    ResultTable table;
    std::shared_ptr<Frame> pFrame = std::make_shared<Frame>();
    RunContext rc;
    ToolContext ctx;
    QString strNode = QStringLiteral("形变匹配");
    explicit Rig(const HImage& img) : ctx(rc) {
        pFrame->hoImage = img;
        table.setImage("图像源", "image", img);
        rc.frame = pFrame; rc.pTable = &table;
        ctx.strNode = strNode;
    }
    void setImage(const HImage& img) { table.setImage("图像源", "image", img); }
    QVariantList lst(const char* szField) const { return table.scalar(strNode + QLatin1Char('.') + QLatin1String(szField)); }
    double d(const char* szField) const { const QVariantList l = lst(szField); return l.isEmpty() ? std::nan("") : l[0].toDouble(); }
    bool b(const char* szField) const { const QVariantList l = lst(szField); return !l.isEmpty() && l[0].toBool(); }
    int n(const char* szField) const { const QVariantList l = lst(szField); return l.isEmpty() ? -1 : l[0].toInt(); }
};
}   // namespace

TEST_CASE("形变匹配·局部: 训练 → 原图/平移旋转图上找到，角度 NaN、base 纯平移、叠加是变形轮廓 → .dfm 落盘 → 第二个实例只读模型；无模型 ConfigError") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("DeformableMatch"));
    REQUIRE(pTool);
    CHECK(pTool->category() == "定位");
    const QString strDir = tempDir("local");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    const QString strModel = strDir + QStringLiteral("/chip.dfm");
    synthChip().WriteImage("png", 0, strRef.toStdString().c_str());
    ParamSet ps;
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    Rig rig(synthChip());
    CHECK(pTool->run(rig.ctx) == ToolStatus::ConfigError);
    CHECK(rig.ctx.strError.contains("未训练"));
    ps.set("mode", QStringLiteral("local"));
    ps.set("refImage", strRef); ps.set("modelFile", strModel);
    ps.set("modelRoi", roi(50, 50, 160, 160));
    ps.set("angleStart", -20.0); ps.set("angleExtent", 40.0);
    ps.set("trainRequest", 1);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    CHECK(QFile::exists(strModel));
    CHECK(QFile::exists(strDir + QStringLiteral("/chip.model.json")));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(rig.n("count") == 1);
    CHECK(rig.d("row") == doctest::Approx(105.0).epsilon(0.015));
    CHECK(rig.d("col") == doctest::Approx(105.0).epsilon(0.015));
    CHECK(std::isnan(rig.d("angle")));
    CHECK(rig.d("score") > 0.9);
    CHECK(rig.b("ok"));
    CHECK(rig.lst("hom").isEmpty());
    CHECK_FALSE(overlaysFromList(rig.lst("overlay")).isEmpty());   // 变形后的模型轮廓
    REQUIRE(rig.table.hasFrameMat(QStringLiteral("形变匹配.base")));
    // 平移 (15,-10) 转 8°：位置跟着走（局部形变模型的角度范围内），base 只有平移——把 (105,105) 映到 (120,95)
    const HImage img2 = synthChip().AffineTransImage(moveMat(15.0, -10.0, 8.0), "constant", "false");
    rig.setImage(img2);
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(rig.d("row") == doctest::Approx(120.0).epsilon(0.015));
    CHECK(rig.d("col") == doctest::Approx(95.0).epsilon(0.02));
    CHECK(rig.d("score") > 0.7);
    {
        const HHomMat2D base = rig.table.frameMat(QStringLiteral("形变匹配.base"));
        double dCol = 0;
        const double dRow = base.AffineTransPoint2d(105.0, 105.0, &dCol);
        CHECK(dRow == doctest::Approx(120.0).epsilon(0.015));
        CHECK(dCol == doctest::Approx(95.0).epsilon(0.02));
    }
    // 空白图：找不到是业务结果
    HImage blank; blank.GenImageConst("byte", 260, 260);
    rig.setImage(blank);
    CHECK(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK_FALSE(rig.b("ok"));
    CHECK(std::isnan(rig.d("row")));
    // 第二个实例只给 modelFile：从 .dfm + .model.json 重建，base 与第一个实例一致
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("DeformableMatch"));
    REQUIRE(pOther);
    ParamSet ps2;
    ps2.set("mode", QStringLiteral("local"));
    ps2.set("modelFile", strModel);
    ps2.set("modelRoi", roi(50, 50, 160, 160));
    ps2.set("angleStart", -20.0); ps2.set("angleExtent", 40.0);
    REQUIRE_MESSAGE(pOther->applyParams(ps2, &strErr), strErr.toStdString());
    Rig rig2(img2);
    REQUIRE(pOther->run(rig2.ctx) == ToolStatus::Ok);
    CHECK(rig2.b("found"));
    CHECK(rig2.d("row") == doctest::Approx(120.0).epsilon(0.015));
    // 模式不符：同一个 .dfm 按「透视」装 → 拒装，run 报 ConfigError 且说明原因
    std::unique_ptr<ITool> pWrong = registry.create(QStringLiteral("DeformableMatch"));
    REQUIRE(pWrong);
    ps2.set("mode", QStringLiteral("planar"));
    REQUIRE(pWrong->applyParams(ps2, &strErr));
    CHECK(pWrong->run(rig2.ctx) == ToolStatus::ConfigError);
    CHECK(rig2.ctx.strError.contains("模式"));
}

TEST_CASE("形变匹配·透视: 带透视的图上找到，位置 = 单应映射的模型原点，hom 与真值一致，base 是四角仿射逼近；改模式无参考图作废模型") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("DeformableMatch"));
    REQUIRE(pTool);
    const QString strDir = tempDir("planar");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthChip().WriteImage("png", 0, strRef.toStdString().c_str());
    ParamSet ps;
    QString strErr;
    ps.set("mode", QStringLiteral("planar"));
    ps.set("refImage", strRef);
    ps.set("modelRoi", roi(50, 50, 160, 160));
    ps.set("angleStart", -20.0); ps.set("angleExtent", 40.0);
    ps.set("minScore", 0.4);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());   // 不给 modelFile：只在内存里
    const HHomMat2D h = perspMat();
    const HImage imgP = synthChip().ProjectiveTransImage(h, "bilinear", "false", "false");
    Rig rig(imgP);
    const ToolStatus stP = pTool->run(rig.ctx);
    MESSAGE("planar run: status " << static_cast<int>(stP) << " err=" << rig.ctx.strError.toStdString() << " score=" << rig.d("score"));
    REQUIRE(stP == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(rig.d("score") > 0.5);
    const QPointF ptExp = projRC(h, 105.0, 105.0);
    INFO("期望 (" << ptExp.x() << "," << ptExp.y() << ")，得到 (" << rig.d("row") << "," << rig.d("col") << ")");
    CHECK(rig.d("row") == doctest::Approx(ptExp.x()).epsilon(0.015));
    CHECK(rig.d("col") == doctest::Approx(ptExp.y()).epsilon(0.015));
    CHECK(std::isfinite(rig.d("angle")));
    // hom：9 个数，把模型相对坐标（原点在区域中心）映到当前图——拿左上角 (50,50) 即相对 (-55,-55) 核对
    const QVariantList hom = rig.lst("hom");
    REQUIRE(hom.size() == 9);
    {
        HTuple ht;
        for (const QVariant& v : hom) ht.Append(v.toDouble());
        const HHomMat2D got(ht);
        const QPointF ptGot = projRC(got, -55.0, -55.0), ptTrue = projRC(h, 50.0, 50.0);
        INFO("左上角真值 (" << ptTrue.x() << "," << ptTrue.y() << ")，hom 给 (" << ptGot.x() << "," << ptGot.y() << ")");
        CHECK(std::abs(ptGot.x() - ptTrue.x()) < 2.0);
        CHECK(std::abs(ptGot.y() - ptTrue.y()) < 2.0);
    }
    // base（仿射逼近）：中心点误差 < 1.5 px，四角误差 < 3 px（透视留下的残差）
    {
        REQUIRE(rig.table.hasFrameMat(QStringLiteral("形变匹配.base")));
        const HHomMat2D base = rig.table.frameMat(QStringLiteral("形变匹配.base"));
        double dCol = 0;
        const double dRow = base.AffineTransPoint2d(105.0, 105.0, &dCol);
        CHECK(std::abs(dRow - ptExp.x()) < 1.5);
        CHECK(std::abs(dCol - ptExp.y()) < 1.5);
        double dColLT = 0;
        const double dRowLT = base.AffineTransPoint2d(50.0, 50.0, &dColLT);
        const QPointF ptLT = projRC(h, 50.0, 50.0);
        CHECK(std::abs(dRowLT - ptLT.x()) < 3.0);
        CHECK(std::abs(dColLT - ptLT.y()) < 3.0);
        const QVector<OverlayItem> ov = overlaysFromList(rig.lst("overlay"));
        REQUIRE(ov.size() == 1);
        CHECK(ov[0].pts.size() == 5);   // 闭合四边形
    }
    // 改模式（建模输入）而没有参考图：模型作废 → ConfigError；再给回参考图当场重训
    ps.set("refImage", QString());
    REQUIRE(pTool->applyParams(ps, &strErr));   // 只是把参考图清空，没改建模输入，模型还在
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    ps.set("mode", QStringLiteral("local"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(rig.ctx) == ToolStatus::ConfigError);
    CHECK(rig.ctx.strError.contains("未训练"));
    ps.set("refImage", strRef);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(std::isnan(rig.d("angle")));   // 现在是局部形变
}

TEST_CASE("形变匹配·描述符: 角点 + 描述符在透视图上找到，分数是内点比例，.dsm 落盘可复用；load(save()) 恒等") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("DeformableMatch"));
    REQUIRE(pTool);
    const QString strDir = tempDir("desc");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    const QString strModel = strDir + QStringLiteral("/chip.dsm");
    synthChip().WriteImage("png", 0, strRef.toStdString().c_str());
    ParamSet ps;
    QString strErr;
    ps.set("mode", QStringLiteral("descriptor"));
    ps.set("refImage", strRef); ps.set("modelFile", strModel);
    ps.set("modelRoi", roi(50, 50, 160, 160));
    ps.set("minScore", 0.2); ps.set("scoreMin", 0.3);
    ps.set("trainRequest", 1);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    CHECK(QFile::exists(strModel));
    const HHomMat2D h = perspMat();
    const HImage imgP = synthChip().ProjectiveTransImage(h, "bilinear", "false", "false");
    Rig rig(imgP);
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    const QPointF ptExp = projRC(h, 105.0, 105.0);
    INFO("期望 (" << ptExp.x() << "," << ptExp.y() << ")，得到 (" << rig.d("row") << "," << rig.d("col") << ")，分数 " << rig.d("score"));
    CHECK(std::abs(rig.d("row") - ptExp.x()) < 2.5);
    CHECK(std::abs(rig.d("col") - ptExp.y()) < 2.5);
    CHECK(rig.d("score") > 0.3);
    CHECK(rig.d("score") <= 1.0);
    CHECK(rig.lst("hom").size() == 9);
    CHECK(std::isfinite(rig.d("angle")));
    CHECK(rig.b("ok"));
    // 原图（无透视）也找得到，位置就是区域中心
    rig.setImage(synthChip());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(std::abs(rig.d("row") - 105.0) < 2.0);
    CHECK(std::abs(rig.d("col") - 105.0) < 2.0);
    CHECK(std::abs(rig.d("angle")) < 2.0);
    // 第二个实例只给 modelFile（参考图删掉也无妨）
    REQUIRE(QFile::remove(strRef));
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("DeformableMatch"));
    REQUIRE(pOther);
    ParamSet ps2;
    ps2.set("mode", QStringLiteral("descriptor"));
    ps2.set("modelFile", strModel);
    ps2.set("modelRoi", roi(50, 50, 160, 160));
    ps2.set("minScore", 0.2); ps2.set("scoreMin", 0.3);
    REQUIRE_MESSAGE(pOther->applyParams(ps2, &strErr), strErr.toStdString());
    Rig rig2(imgP);
    REQUIRE(pOther->run(rig2.ctx) == ToolStatus::Ok);
    CHECK(rig2.b("found"));
    CHECK(std::abs(rig2.d("row") - ptExp.x()) < 2.5);
    // load(save()) 恒等
    QJsonObject o1, o2;
    pTool->save(o1);
    std::unique_ptr<ITool> pD = registry.create(QStringLiteral("DeformableMatch"));
    REQUIRE(pD);
    pD->load(o1);
    pD->save(o2);
    CHECK(o1 == o2);
    CHECK(o1.value(QStringLiteral("mode")).toString() == QStringLiteral("descriptor"));
    CHECK(o1.value(QStringLiteral("detector")).toString() == QStringLiteral("harris_binomial"));
    // 跨键（拿一个没有参考图/模型文件的新实例验，别让改建模参数触发重训）：scaleMin == scaleMax 允许；模型区域小于 16×16 拒绝
    std::unique_ptr<ITool> pE = registry.create(QStringLiteral("DeformableMatch"));
    REQUIRE(pE);
    ParamSet psBad;
    psBad.set("scaleMin", 1.0); psBad.set("scaleMax", 1.0);
    CHECK(pE->applyParams(psBad, &strErr));
    psBad.set("modelRoi", roi(50, 50, 60, 60));
    CHECK_FALSE(pE->applyParams(psBad, &strErr));
    CHECK(strErr.contains("16"));
}
