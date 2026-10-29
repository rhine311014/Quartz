// 20260916 ZJH M6e P5 形变匹配（书 11.4.5–11.4.7）：这一组用例照的是三个设计选择——
// (1) 三种模式一个节点、同一套输出口径：row/col/score 永远有；angle 局部形变为 NaN；hom 只有透视/描述符给；
// (2) base 的口径：局部 = 纯平移；透视/描述符 = 单应在模型区域四角上的最小二乘仿射逼近，中心点误差小于 1 px；
// (3) 资产链路与 NCC 同款：.dfm/.dsm + .model.json（带模式），第二个实例只给 modelFile 也能重建同一个 base；模式不符拒装
#include <doctest/doctest.h>
#include "BaseTransform.h"   // 20260928 ZJH ⑤a P5：homFromTuple / homToTuple
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>      // 20260928 ZJH ⑤b P5b：穴位 JSON
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointF>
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
    {   // 20260928 ZJH ⑤b：逐实例角度列表（逐个检测的视图要它）——局部档只回位置，与标量 angle 同为 NaN
        const QVariantList angles = rig.lst("angles");
        REQUIRE(angles.size() == 1);
        CHECK(std::isnan(angles[0].toDouble()));
    }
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
    CHECK(rig.lst("bases").isEmpty());   // 20260928 ZJH ⑤a P5：找不到时位姿列表也清空，不残留上一帧的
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

// 20260928 ZJH ⑤a P3：找多个时「分数」项看全部实例（取最低分，原先只判第 1 个）、来源指向全部分数、每个实例标序号
TEST_CASE("⑤a 形变匹配·局部: 一图两件——「分数」项取两件里的最低分、来源是全部分数、每件标序号") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("DeformableMatch"));
    REQUIRE(pTool);
    const QString strDir = tempDir("multi");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthChip().WriteImage("png", 0, strRef.toStdString().c_str());
    ParamSet ps;
    ps.set("mode", QStringLiteral("local"));
    ps.set("refImage", strRef);
    ps.set("modelRoi", roi(50, 50, 160, 160));
    ps.set("angleStart", -20.0); ps.set("angleExtent", 40.0);
    ps.set("numMatches", 2);
    ps.set("trainRequest", 1);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    const HImage chip = synthChip();
    const HImage two = chip.ConcatObj(chip).TileImages(2, "horizontal");   // 两块芯片左右并排
    Rig rig(two);
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    REQUIRE(rig.n("count") == 2);
    const QVariantList scores = rig.lst("scores");
    REQUIRE(scores.size() == 2);
    const QVector<CheckItem> items = checkItemsFromList(rig.lst("items"));
    REQUIRE_FALSE(items.isEmpty());
    CHECK(items[0].strName == QStringLiteral("分数"));
    CHECK(items[0].dValue == doctest::Approx(std::min(scores[0].toDouble(), scores[1].toDouble())));
    CHECK(items[0].strSource == QStringLiteral("形变匹配.scores"));
    QStringList lstTags;
    for (const OverlayItem& it : overlaysFromList(rig.lst("overlay"))) if (it.kind == OverlayKind::Text) lstTags << it.strText;
    CHECK(lstTags == QStringList{QStringLiteral("#1"), QStringLiteral("#2")});   // 20260928 ZJH ⑤b P3a：序号写 #k（R1）
    {   // 20260928 ZJH ⑤b P3a：开了逐个检测只找到一个也标「#1」（只改查找个数不重训）
        ParamSet psOne = ps;
        psOne.set("numMatches", 1);
        psOne.set("perInstance", true);
        psOne.set("trainRequest", 0);
        REQUIRE_MESSAGE(pTool->applyParams(psOne, &strErr), strErr.toStdString());
        Rig rigOne(two);
        REQUIRE(pTool->run(rigOne.ctx) == ToolStatus::Ok);
        QStringList lstOne;
        for (const OverlayItem& it : overlaysFromList(rigOne.lst("overlay"))) if (it.kind == OverlayKind::Text) lstOne << it.strText;
        CHECK(lstOne == QStringList{QStringLiteral("#1")});
        ParamSet psBack = ps;
        psBack.set("trainRequest", 0);
        REQUIRE_MESSAGE(pTool->applyParams(psBack, &strErr), strErr.toStdString());   // 还原查找个数，后面的断言照旧
    }
    // 20260928 ZJH ⑤a P5：bases——局部档是纯平移，两件各一个，把同一个参考点映到各自的位置；bases[0] 与 base 相同
    {
        const QVariantList bases = rig.lst("bases");
        REQUIRE(bases.size() == 2);
        // 20260928 ZJH ⑤b：逐实例角度与 bases 同序等长，局部档两件都是 NaN
        const QVariantList angles = rig.lst("angles");
        REQUIRE(angles.size() == 2);
        CHECK(std::isnan(angles[0].toDouble()));
        CHECK(std::isnan(angles[1].toDouble()));
        const QVariantList base0 = homToTuple(rig.table.frameMat(QStringLiteral("形变匹配.base")));
        for (int k = 0; k < 6; ++k) CHECK(bases[0].toList()[k].toDouble() == doctest::Approx(base0[k].toDouble()));
        double dRefCol = 0;
        const double dRefRow = homFromTuple(bases[0].toList()).HomMat2dInvert().AffineTransPoint2d(rig.lst("rows")[0].toDouble(), rig.lst("cols")[0].toDouble(), &dRefCol);
        double dCol1 = 0;
        const double dRow1 = homFromTuple(bases[1].toList()).AffineTransPoint2d(dRefRow, dRefCol, &dCol1);
        CHECK(dRow1 == doctest::Approx(rig.lst("rows")[1].toDouble()));
        CHECK(dCol1 == doctest::Approx(rig.lst("cols")[1].toDouble()));
    }
    {   // 两块一模一样时「最低分」与「第 1 个」分不出来：给右边那块抹掉一角格子，让它分数明显低
        HRegion scar; scar.GenRectangle1(60.0, 320.0, 79.0, 339.0);
        Rig rigScar(two.PaintRegion(scar, 90.0, "fill"));
        REQUIRE(pTool->run(rigScar.ctx) == ToolStatus::Ok);
        const QVariantList sc = rigScar.lst("scores");
        REQUIRE(sc.size() == 2);
        REQUIRE(std::abs(sc[0].toDouble() - sc[1].toDouble()) > 0.01);
        const QVector<CheckItem> itScar = checkItemsFromList(rigScar.lst("items"));
        REQUIRE_FALSE(itScar.isEmpty());
        CHECK(itScar[0].dValue == doctest::Approx(std::min(sc[0].toDouble(), sc[1].toDouble())));
    }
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
        // 20260928 ZJH ⑤a P5：透视档的 bases 是每个实例各自的四角仿射逼近——只找到一个时 bases[0] 就是 base
        const QVariantList bases = rig.lst("bases");
        REQUIRE(bases.size() == 1);
        const QVariantList base0 = homToTuple(base);
        REQUIRE(bases[0].toList().size() == 6);
        for (int k = 0; k < 6; ++k) CHECK(bases[0].toList()[k].toDouble() == doctest::Approx(base0[k].toDouble()));
        // 20260928 ZJH ⑤b：透视档逐实例角度 = 这个实例四角逼近的转角，只找到一个时与标量 angle 相同（且不是 NaN）
        const QVariantList angles = rig.lst("angles");
        REQUIRE(angles.size() == 1);
        CHECK_FALSE(std::isnan(angles[0].toDouble()));
        CHECK(angles[0].toDouble() == doctest::Approx(rig.d("angle")));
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

// ===========================================================================
// 20260922 ZJH 三件一起：① 建模输入判据去掉三个 HALCON 在 create 期根本不看的键；
// ② 列向缩放单独成键；③ 补上搜索区域。起因是用户问「形变匹配为什么 2657 ms/帧、调什么能提速」，
// 查下来这三处都是真缺陷（详见 DEVLOG 09-22）。
// ===========================================================================
TEST_CASE("形变匹配 09-22: 只改角度窗/缩放上限不该重训（HALCON create 期根本不看这三个）") {
    // 判据用**删掉模型文件**而不是比时间戳：重训了它会重新出现，不重训就还是不存在——
    // 确定性观测量，不受文件系统时间粒度影响
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("DeformableMatch"));
    REQUIRE(pTool);
    const QString strDir = tempDir("rebuild");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    const QString strModel = strDir + QStringLiteral("/chip.dfm");
    synthChip().WriteImage("png", 0, strRef.toStdString().c_str());

    ParamSet ps;
    QString strErr;
    ps.set("mode", QStringLiteral("local"));
    ps.set("refImage", strRef); ps.set("modelFile", strModel);
    ps.set("modelRoi", roi(50, 50, 160, 160));
    ps.set("angleStart", -20.0); ps.set("angleExtent", 40.0);
    ps.set("trainRequest", 1);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(QFile::exists(strModel));

    // ---- ① 只改**角度窗**：HALCON 文档在 create_local_deformable_model 的参数表里对
    //         AngleStart / AngleExtent 写着「This parameter is not used」——范围是 find_* 时给的。
    //         所以这里不该重训
    REQUIRE(QFile::remove(strModel));
    ps.set("angleStart", -5.0); ps.set("angleExtent", 10.0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    INFO("只改角度窗之后，模型文件是否被重写 = " << QFile::exists(strModel));
    CHECK_FALSE(QFile::exists(strModel));   // 改之前这里会重新出现 = 白付一次完整重训

    // ---- ② 只改**缩放上限**：同上，ScaleRMax / ScaleCMax 在 create 期也是 not used ----
    ps.set("scaleMax", 1.3);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    CHECK_FALSE(QFile::exists(strModel));

    // ---- ③ 反过来：改**真正的建模输入**必须重训，否则这道判据就形同虚设 ----
    ps.set("modelRoi", roi(55, 55, 155, 155));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    INFO("改模型区之后，模型文件是否被重写 = " << QFile::exists(strModel));
    CHECK(QFile::exists(strModel));

    // ---- ④ 缩放**下限**是 create 期真在用的（ScaleRMin / ScaleCMin），也必须重训 ----
    REQUIRE(QFile::remove(strModel));
    ps.set("scaleMin", 0.85);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    CHECK(QFile::exists(strModel));

    // 模型一直可用：上面那几次"不重训"没有把内存里的模型弄丢
    Rig rig(synthChip());
    REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
    CHECK(rig.b("found"));
}

TEST_CASE("形变匹配 09-22: 列向缩放单独成键，缺省各向同性") {
    // 20260922 ZJH 此前行列共用 scaleMin/scaleMax，缺省 0.9~1.1 于是变成**二维各向异性**搜索，
    // 而界面上根本没有钮能把它关掉。HALCON 文档原话：「ScaleCMin and ScaleCMax should be set to 1.0.
    // The search is then performed with isotropic scaling only, **which is much faster**.」
    // 实测（20 MP 真图、600×600 模板）：4108 ms/帧 → 154 ms，27 倍。故缺省给 1.0/1.0。
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("DeformableMatch"));
    REQUIRE(pTool);

    // ---- 规格里确有这两个键，且缺省就是各向同性 ----
    bool bFoundMin = false, bFoundMax = false;
    for (const ParamSpec& sp : pTool->paramSpecs()) {
        if (sp.strKey == QStringLiteral("scaleColMin")) { bFoundMin = true; CHECK(sp.varDefault.toDouble() == doctest::Approx(1.0)); }
        if (sp.strKey == QStringLiteral("scaleColMax")) { bFoundMax = true; CHECK(sp.varDefault.toDouble() == doctest::Approx(1.0)); }
    }
    CHECK(bFoundMin);
    CHECK(bFoundMax);

    const QString strDir = tempDir("scalecol");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthChip().WriteImage("png", 0, strRef.toStdString().c_str());
    ParamSet ps;
    QString strErr;
    ps.set("mode", QStringLiteral("local"));
    ps.set("refImage", strRef); ps.set("modelFile", strDir + QStringLiteral("/chip.dfm"));
    ps.set("modelRoi", roi(50, 50, 160, 160));
    ps.set("trainRequest", 1);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    Rig rig(synthChip());
    REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
    CHECK(rig.b("found"));   // 缺省（列向钉死 1.0）下照样找得到

    // ---- 越界值走**钳位**而不是拒绝（ParamSet::validate 的既有语义），照样能跑 ----
    // 20260922 ZJH 这里原先我写的是"上限低于下限要被拒绝"，跑出来是绿的——因为够不着：
    // scaleColMin 的范围是 [0.1, 1.0]、scaleColMax 是 [1.0, 10.0]，validate 先把 0.8 钳成 1.0，
    // 两者**永远不可能交叉**，fromSet 里那条跨键校验是不可达的死代码（既有的 scaleMin/scaleMax
    // 那条同理）。本项目的纪律是「单键范围交给 varMin/varMax，fromSet 里只写真正跨键的约束」，
    // 所以这里钉的是钳位这个真实行为，不是那条永不触发的分支
    ps.set("scaleColMax", 0.8);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    {
        Rig rig2(synthChip());
        REQUIRE_MESSAGE(pTool->run(rig2.ctx) == ToolStatus::Ok, rig2.ctx.strError.toStdString());
        CHECK(rig2.b("found"));   // 钳回 1.0，仍是各向同性，照样找得到
    }
    // ---- 持久化往返：两个新键必须进 toJson 并读得回来 ----
    ps.set("scaleColMin", 0.8); ps.set("scaleColMax", 1.4);
    ps.set("trainRequest", 2);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    {
        Rig rig3(synthChip());
        REQUIRE_MESSAGE(pTool->run(rig3.ctx) == ToolStatus::Ok, rig3.ctx.strError.toStdString());
        CHECK(rig3.b("found"));   // 放开列向也照样找得到
    }

    // 20260922 ZJH **这里不写"关掉列向缩放就找不到被拉宽的件"那种判据** —— 我试过，它是绿的，
    // 但绿得没有意义：形变模型**本来就把缩放当成形变的一部分吸收掉**
    // （HALCON SG II-B §3.3 原话：orientation and scale are interpreted as part of the deformation），
    // 所以行列都钉死 1.0 时它照样能在列向拉伸 1.25 倍的图上找到。
    // 也就是说 ScaleC 这条线**在本算子上不是"找得到/找不到"这个量能观测的**，
    // 它影响的是**搜索空间大小 = 耗时**。耗时判据放单测里会飘，故不写；
    // 真实证据是 20 MP 现场图上的实测：行列都 0.9~1.1 是 4108 ms/帧，列钉成 1.0 后 154 ms（27 倍），
    // 数字记在 DEVLOG 09-22。本用例能钉住的是"键在、缺省是各向同性、值能存能读、放开了不至于崩"。
}

TEST_CASE("形变匹配 09-22: 搜索区域——框住件才找得到，框在别处就找不到") {
    // 20260922 ZJH 此前把**整帧**直接喂给 find_*：20 MP 图上找 600×600 的模板，
    // 每个角度 × 每个缩放档都要把整幅扫一遍。HALCON 的提速清单里「把搜索限制到 ROI」排第一条。
    // 判据取「框在别处就找不到」——它同时证明了 ReduceDomain 真的生效，
    // 而不是参数收下了却没往下传（那正是本仓一路在防的「静默无效」）。
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("DeformableMatch"));
    REQUIRE(pTool);
    const QString strDir = tempDir("searchroi");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthChip().WriteImage("png", 0, strRef.toStdString().c_str());

    ParamSet ps;
    QString strErr;
    ps.set("mode", QStringLiteral("local"));
    ps.set("refImage", strRef); ps.set("modelFile", strDir + QStringLiteral("/chip.dfm"));
    ps.set("modelRoi", roi(50, 50, 160, 160));
    ps.set("trainRequest", 1);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());

    // ---- ① 整幅：找得到（前提） ----
    {
        Rig rig(synthChip());
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
        CHECK(rig.b("found"));
    }
    // ---- ② 搜索区框住件（件中心在 105,105）：仍然找得到 ----
    ps.set("searchMode", QStringLiteral("roi"));
    ps.set("searchRoi", roi(40, 40, 170, 170));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    {
        Rig rig(synthChip());
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
        CHECK(rig.b("found"));
    }
    // ---- ③ 搜索区挪到角落（件不在里面）：必须找不到 ----
    //      判据是**实例中心**落在框内，所以这个框要离 (105,105) 足够远
    ps.set("searchRoi", roi(200, 200, 255, 255));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    {
        Rig rig(synthChip());
        const ToolStatus st = pTool->run(rig.ctx);
        INFO("框挪到角落之后：status = " << static_cast<int>(st)
             << " found = " << rig.b("found") << " err = " << rig.ctx.strError.toStdString());
        CHECK(st == ToolStatus::Ok);       // 找不到是业务结果，不是故障
        CHECK_FALSE(rig.b("found"));       // 改之前这里是 true——参数收下了却没往下传
    }
    // ---- ④ 改回整幅：又找得到（证明是搜索区在起作用，不是模型坏了） ----
    ps.set("searchMode", QStringLiteral("full"));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    {
        Rig rig(synthChip());
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
        CHECK(rig.b("found"));
    }
}

// 20260928 ZJH ⑤b P5b（R9）：形变匹配的固定穴位——局部档：两块芯片 + 一个没有件的穴，按穴对齐、base 取第一个有料穴（纯平移）、单应载荷照旧空；
// 透视档：一穴有件一穴空，单应载荷与 base 取的是有料那一穴（与变长模式同一个值）
TEST_CASE("⑤b P5b 形变匹配·穴位: 局部档按穴对齐、base 取第一个有料穴；透视档单应载荷与 base 取有料那一穴") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("DeformableMatch"));
    REQUIRE(pTool);
    const QString strDir = tempDir("cavity");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthChip().WriteImage("png", 0, strRef.toStdString().c_str());
    QString strErr;
    const auto cavJson = [](const QVector<QPointF>& vecRc) {   // x = 行、y = 列（这里按行列写，省得绕）
        QJsonArray arr;
        for (const QPointF& p : vecRc) arr.append(QJsonObject{{"r", p.x()}, {"c", p.y()}});
        return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
    };
    SUBCASE("局部档") {
        ParamSet ps;
        ps.set("mode", QStringLiteral("local"));
        ps.set("refImage", strRef);
        ps.set("modelRoi", roi(50, 50, 160, 160));
        ps.set("angleStart", -20.0); ps.set("angleExtent", 40.0);
        ps.set("numMatches", 3);
        ps.set("trainRequest", 1);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        const HImage chip = synthChip();
        const HImage two = chip.ConcatObj(chip).TileImages(2, "horizontal");   // 两块芯片左右并排
        Rig rigVar(two);
        REQUIRE(pTool->run(rigVar.ctx) == ToolStatus::Ok);
        const QVariantList rows = rigVar.lst("rows");
        const QVariantList cols = rigVar.lst("cols");
        REQUIRE(rows.size() == 2);
        // 穴位顺序故意与找到的顺序相反（1 号穴放找到的第 2 块）：base 与标量取的是 1 号穴那一块才对
        ps.set("cavities", cavJson({QPointF(rows[1].toDouble(), cols[1].toDouble()), QPointF(rows[0].toDouble(), cols[0].toDouble()),
                                    QPointF(rows[0].toDouble(), std::max(cols[0].toDouble(), cols[1].toDouble()) + 200.0)}));   // 第 3 穴：没有件
        ps.set("trainRequest", 1);   // 与上面同一个计数：不重训
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        Rig rig(two);
        REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
        CHECK(rig.lst("cavityFilled") == QVariantList{true, true, false});
        CHECK(rig.n("filled") == 2);
        for (const char* sz : {"rows", "cols", "scores", "angles", "bases"}) {
            INFO(sz);
            const QVariantList lst = rig.lst(sz);
            REQUIRE(lst.size() == 3);
            CHECK_FALSE(lst[2].isValid());
        }
        CHECK(rig.d("col") == doctest::Approx(cols[1].toDouble()));   // 标量取第一个有料的穴（1 号穴 = 找到的第 2 块）
        CHECK(rig.b("found"));
        CHECK_FALSE(rig.b("ok"));
        REQUIRE(rig.table.hasFrameMat(QStringLiteral("形变匹配.base")));   // base = 1 号穴那一个的位姿（局部档纯平移）
        const QVariantList base0 = homToTuple(rig.table.frameMat(QStringLiteral("形变匹配.base")));
        const QVariantList pose0 = rig.lst("bases")[0].toList();
        REQUIRE(pose0.size() == 6);
        for (int k = 0; k < 6; ++k) CHECK(base0[k].toDouble() == doctest::Approx(pose0[k].toDouble()));
        CHECK(rig.lst("hom").isEmpty());   // 局部档没有单应载荷
        const QVector<CheckItem> items = checkItemsFromList(rig.lst("items"));
        REQUIRE(items.size() == 3);
        CHECK(items[1].strName == QStringLiteral("有料穴数"));
        CHECK(items[1].strNote == QStringLiteral("空：3 号"));
        // 20260929 ZJH 一个根因一行红（先红后绿）：空盘时分数缺值带上与节点提示同一句「未找到」
        HImage blank;
        blank.GenImageConst("byte", two.Width(), two.Height());
        Rig rigBlank(blank.ScaleImage(0.0, 90.0));
        REQUIRE(pTool->run(rigBlank.ctx) == ToolStatus::Ok);
        const QVector<CheckItem> itBlank = checkItemsFromList(rigBlank.lst("items"));
        REQUIRE(itBlank.size() == 3);
        CHECK(std::isnan(itBlank[0].dValue));
        CHECK(itBlank[0].strNote.startsWith(QStringLiteral("未找到（minScore=")));
        CHECK(rigBlank.ctx.strError.contains(itBlank[0].strNote));
        // 20260929 ZJH 一个根因一行红：找到了、但全在穴位外（只示教那个空的 3 号穴：单穴容差 = 模型区短边一半 55，两块都离它 200 以上）——
        // 分数缺值的说明是它自己那一句，不是「未找到」
        ps.set("cavities", cavJson({QPointF(rows[0].toDouble(), std::max(cols[0].toDouble(), cols[1].toDouble()) + 200.0)}));
        ps.set("trainRequest", 1);   // 同一个计数：不重训
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        Rig rigOut(two);
        REQUIRE(pTool->run(rigOut.ctx) == ToolStatus::Ok);
        CHECK(rigOut.n("filled") == 0);
        CHECK(rigOut.n("outside") == 2);
        const QVector<CheckItem> itOut = checkItemsFromList(rigOut.lst("items"));
        REQUIRE(itOut.size() == 3);
        CHECK(std::isnan(itOut[0].dValue));
        CHECK(itOut[0].strNote == QStringLiteral("穴位里一个件都没有，没有分数可评"));
        CHECK_FALSE(rigOut.ctx.strError.contains(QStringLiteral("未找到")));
    }
    SUBCASE("透视档") {
        ParamSet ps;
        ps.set("mode", QStringLiteral("planar"));
        ps.set("refImage", strRef);
        ps.set("modelRoi", roi(50, 50, 160, 160));
        ps.set("angleStart", -20.0); ps.set("angleExtent", 40.0);
        ps.set("minScore", 0.4);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        const HImage imgP = synthChip().ProjectiveTransImage(perspMat(), "bilinear", "false", "false");
        Rig rigVar(imgP);
        REQUIRE(pTool->run(rigVar.ctx) == ToolStatus::Ok);
        REQUIRE(rigVar.b("found"));
        const QVariantList homVar = rigVar.lst("hom");
        REQUIRE(homVar.size() == 9);
        const double dRow = rigVar.d("row"), dCol = rigVar.d("col");
        ps.set("cavities", cavJson({QPointF(dRow + 400.0, dCol), QPointF(dRow, dCol)}));   // 1 号穴空（远处），2 号穴有件
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        Rig rig(imgP);
        REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
        CHECK(rig.lst("cavityFilled") == QVariantList{false, true});
        const QVariantList hom = rig.lst("hom");
        REQUIRE(hom.size() == 9);   // 单应载荷是有料那一穴（2 号穴）的
        for (int k = 0; k < 9; ++k) CHECK(hom[k].toDouble() == doctest::Approx(homVar[k].toDouble()));
        CHECK(rig.d("row") == doctest::Approx(dRow));
        CHECK(rig.table.hasFrameMat(QStringLiteral("形变匹配.base")));
    }
    SUBCASE("透视档两件：1 号穴放找到的第 2 件，单应载荷把模型原点投到的正是它（不是第一个找到的）") {
        ParamSet ps;
        ps.set("mode", QStringLiteral("planar"));
        ps.set("refImage", strRef);
        ps.set("modelRoi", roi(50, 50, 160, 160));
        ps.set("angleStart", -20.0); ps.set("angleExtent", 40.0);
        ps.set("minScore", 0.4);
        ps.set("numMatches", 2);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        const HImage imgP = synthChip().ProjectiveTransImage(perspMat(), "bilinear", "false", "false");
        const HImage two = imgP.ConcatObj(imgP).TileImages(2, "horizontal");   // 两件透视芯片左右并排
        Rig rigVar(two);
        REQUIRE(pTool->run(rigVar.ctx) == ToolStatus::Ok);
        const QVariantList rows = rigVar.lst("rows");
        const QVariantList cols = rigVar.lst("cols");
        REQUIRE(rows.size() == 2);
        ps.set("cavities", cavJson({QPointF(rows[1].toDouble(), cols[1].toDouble()), QPointF(rows[0].toDouble(), cols[0].toDouble())}));
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        Rig rig(two);
        REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
        CHECK(rig.lst("cavityFilled") == QVariantList{true, true});
        const QVariantList hom = rig.lst("hom");
        REQUIRE(hom.size() == 9);
        HTuple ht;
        for (const QVariant& v : hom) ht.Append(v.toDouble());
        const QPointF ptOrigin = projRC(HHomMat2D(ht), 0.0, 0.0);   // 模型原点（参考点）投到图上
        CHECK(ptOrigin.x() == doctest::Approx(rows[1].toDouble()).epsilon(0.001));
        CHECK(ptOrigin.y() == doctest::Approx(cols[1].toDouble()).epsilon(0.001));
    }
}

// 20261029 ZJH 全仓审核 A5 第 8 条（先红后绿）：透视 / 描述符档逐实例的四角仿射逼近有 try 接住（坏的写六个 NaN），
// 可第 0 个实例又在 try 之外**再算一遍**给标量 base——同一组退化的点在那里抛出来，冒到外层 catch 把整个节点打成 Failed，
// 其余结果全丢；HALCON 不抛而给出 NaN 矩阵时则会发一个含 NaN 的 base（下游每个 ROI 都变 NaN）。
// 真实查找给不出可控的退化单应（原点投影 w≈0 那种），这里改走另一条能稳定触发同一段代码的路：把元数据里的模型半宽 / 半高
// 改成 0（手改坏的 / 残缺的 .model.json），四角退化成同一个点，四角仿射逼近必然失败——逐实例那次被接住，第 0 个那次原先没人接
TEST_CASE("形变匹配·透视 A5-8: 第 0 个实例的四角仿射逼近失败时不把整节点打成 Failed、不发 base，第 0 个按未找到处理") {
    ToolRegistry registry;                                                     // 20261029 ZJH 本用例独占的注册表
    loadPlugins(registry);                                                     // 20261029 ZJH 装插件
    const QString strDir = tempDir("degenerate");                              // 20261029 ZJH 临时目录，DirGuard 收尾删除
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");                // 20261029 ZJH 参考图
    const QString strModel = strDir + QStringLiteral("/chip.dfm");             // 20261029 ZJH 模型文件
    const QString strJson = strDir + QStringLiteral("/chip.model.json");       // 20261029 ZJH 它的元数据
    synthChip().WriteImage("png", 0, strRef.toStdString().c_str());            // 20261029 ZJH 合成芯片落盘
    QString strErr;                                                            // 20261029 ZJH applyParams 的拒绝原因
    ParamSet ps;                                                               // 20261029 ZJH 透视档参数（与「形变匹配·透视」用例同一组）
    ps.set("mode", QStringLiteral("planar"));
    ps.set("modelFile", strModel);
    ps.set("modelRoi", roi(50, 50, 160, 160));
    ps.set("angleStart", -20.0); ps.set("angleExtent", 40.0);
    ps.set("minScore", 0.4);
    {
        std::unique_ptr<ITool> pTrain = registry.create(QStringLiteral("DeformableMatch"));   // 20261029 ZJH 先训一份落盘
        REQUIRE(pTrain);
        ParamSet psTrain = ps;                                                 // 20261029 ZJH 训练时带参考图
        psTrain.set("refImage", strRef);
        REQUIRE_MESSAGE(pTrain->applyParams(psTrain, &strErr), strErr.toStdString());
    }
    // 20261029 ZJH 元数据里的模型半宽 / 半高改成 0：四角全落在模型原点上
    QJsonObject o;                                                             // 20261029 ZJH 元数据
    {
        QFile f(strJson);
        REQUIRE(f.open(QIODevice::ReadOnly));
        o = QJsonDocument::fromJson(f.readAll()).object();
    }
    o.insert(QStringLiteral("refLen1"), 0.0);
    o.insert(QStringLiteral("refLen2"), 0.0);
    {
        QFile f(strJson);
        REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        REQUIRE(f.write(QJsonDocument(o).toJson()) > 0);
    }
    // 20261029 ZJH 新实例只给模型文件（不给参考图）：从改坏的元数据装
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("DeformableMatch"));
    REQUIRE(pTool);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    Rig rig(synthChip().ProjectiveTransImage(perspMat(), "bilinear", "false", "false"));   // 20261029 ZJH 带透视的当前图
    const ToolStatus st = pTool->run(rig.ctx);                                 // 20261029 ZJH 跑一帧
    INFO("状态 " << static_cast<int>(st) << "，报文：" << rig.ctx.strError.toStdString());
    // 20261029 ZJH 关键判据 1：查找本身成功了，一个实例位姿逼近不出来不是设备故障——不许整节点 Failed
    REQUIRE(st == ToolStatus::Ok);
    // 20261029 ZJH 关键判据 2：不发 base（发含 NaN 的矩阵会让下游每个 ROI 都变 NaN；缺键时下游拿单位阵、停在参考位置）
    CHECK_FALSE(rig.table.hasFrameMat(QStringLiteral("形变匹配.base")));
    // 20261029 ZJH 第 0 个按未找到处理：标量 found 假、row/col/angle 留 NaN，节点判不通过（不发 base 的那一帧必须让判定收走）
    CHECK_FALSE(rig.b("found"));
    CHECK(std::isnan(rig.d("row")));
    CHECK(std::isnan(rig.d("col")));
    CHECK(std::isnan(rig.d("angle")));
    CHECK_FALSE(rig.b("ok"));
    CHECK(rig.ctx.strError.contains(QStringLiteral("基准未发布")));
    // 20261029 ZJH 逐实例的结果照旧保留：HALCON 找到的个数、各自位置与分数，坏的那个位姿是六个 NaN
    CHECK(rig.n("count") >= 1);
    const QVariantList rows = rig.lst("rows");                                 // 20261029 ZJH 逐实例位置
    REQUIRE_FALSE(rows.isEmpty());
    CHECK(std::isfinite(rows[0].toDouble()));                                  // 20261029 ZJH 模型原点的投影本身没坏
    const QVariantList bases = rig.lst("bases");                               // 20261029 ZJH 逐实例位姿
    REQUIRE(bases.size() == rows.size());
    const QVariantList lstPose0 = bases[0].toList();                           // 20261029 ZJH 第 0 个的位姿
    REQUIRE(lstPose0.size() == 6);
    for (const QVariant& v : lstPose0) CHECK(std::isnan(v.toDouble()));        // 20261029 ZJH 六个 NaN
}

// 20261029 ZJH 全仓审核 P2d1 相邻项（A5 第 6 条同款，先红后绿）：形变匹配的参考点原先取模型框的端点中点 (r1+r2)/2——HALCON 形变模型的
// 原点是**训练域重心**（模型框离散成像素区域后的 area_center），框坐标带小数（界面拖框）时两者差零点几像素，base 整体平移。
// 灰度匹配在 P2d1 已改成训练域重心（.model.json 新键 cogRow/cogCol，老文件照旧用框中点），这里照同一修法：
// ① 小数框、件没动 ⇒ base 恒等（局部 / 透视两档；描述符档定位精度约 2 px，分辨不出零点几像素，不在此照）；
// ② 落盘 cogRow/cogCol = 重心，refRow/refCol 仍是框中点（模板窗格按它 ± refLen 画框）；③ 老元数据没有 cogRow/cogCol 照旧用框中点
TEST_CASE("形变匹配 A5-6 同款: 参考点 = 训练域重心（小数框件没动时 base 恒等）；落盘 cogRow/cogCol；老 .model.json 照旧用框中点") {
    ToolRegistry registry;                                                     // 20261029 ZJH 本用例独占的注册表
    loadPlugins(registry);                                                     // 20261029 ZJH 装插件
    const QString strDir = tempDir("cog");                                     // 20261029 ZJH 临时目录，DirGuard 收尾删除
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");                // 20261029 ZJH 参考图
    synthChip().WriteImage("png", 0, strRef.toStdString().c_str());            // 20261029 ZJH 合成芯片落盘
    // 20261029 ZJH 小数框：HALCON 把它离散成像素区域，模型原点 = 该区域重心，与端点中点不同
    const double dR1 = 50.4, dC1 = 50.4, dR2 = 160.0, dC2 = 160.0;            // 20261029 ZJH 小数框
    const double dMidRow = (dR1 + dR2) * 0.5, dMidCol = (dC1 + dC2) * 0.5;    // 20261029 ZJH 端点中点
    double dCogRow = 0.0, dCogCol = 0.0;                                       // 20261029 ZJH 离散后区域的重心
    {
        HRegion hoBox;                                                         // 20261029 ZJH 与算子训练时同一个构造
        hoBox.GenRectangle1(dR1, dC1, dR2, dC2);
        hoBox.AreaCenter(&dCogRow, &dCogCol);                                  // 20261029 ZJH 重心
    }
    MESSAGE("小数框端点中点 (" << dMidRow << ", " << dMidCol << ")，训练域重心 (" << dCogRow << ", " << dCogCol << ")");
    // 20261029 ZJH 分辨力自证：两者至少差 0.2 px，否则下面的判据对「取中点还是取重心」没有分辨力
    REQUIRE(std::hypot(dCogRow - dMidRow, dCogCol - dMidCol) >= 0.2);
    // 20261029 ZJH 局部、透视两档逐个照（各自一份模型文件）
    for (const char* szMode : {"local", "planar"}) {
        const std::string strModeName(szMode);                                 // 20261029 ZJH doctest 把 const char* 打成地址，转 string 再报
        CAPTURE(strModeName);
        const QString strStem = strDir + QStringLiteral("/chip_") + QLatin1String(szMode);   // 20261029 ZJH 资产基名
        const QString strModel = strStem + QStringLiteral(".dfm");             // 20261029 ZJH 模型文件
        const QString strJson = strStem + QStringLiteral(".model.json");       // 20261029 ZJH 它的元数据
        ParamSet ps;                                                           // 20261029 ZJH 训练参数
        ps.set("mode", QString::fromLatin1(szMode));
        ps.set("refImage", strRef); ps.set("modelFile", strModel);
        ps.set("modelRoi", roi(dR1, dC1, dR2, dC2));
        ps.set("angleStart", -20.0); ps.set("angleExtent", 40.0);
        ps.set("minScore", 0.4);
        QString strErr;                                                        // 20261029 ZJH applyParams 的拒绝原因
        double dFoundRow = 0.0, dFoundCol = 0.0;                               // 20261029 ZJH 件没动时找到的位置（③ 要用）
        {
            // 20261029 ZJH ① 新训：件没动 ⇒ base 恒等
            std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("DeformableMatch"));   // 20261029 ZJH 被测实例
            REQUIRE(pTool);
            REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());   // 20261029 ZJH 第一次 apply 当场训并落盘
            Rig rig(synthChip());                                              // 20261029 ZJH 当前图 = 参考图本身（件没动）
            REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
            REQUIRE(rig.b("found"));
            dFoundRow = rig.d("row"); dFoundCol = rig.d("col");                // 20261029 ZJH 记下找到的位置
            // 20261029 ZJH 前提：HALCON 报的位置就是训练域重心（不是端点中点）——修前修后都成立，是下面判据的依据
            INFO("找到 (" << dFoundRow << ", " << dFoundCol << ")");
            CHECK(std::hypot(dFoundRow - dCogRow, dFoundCol - dCogCol) < 0.1);
            // 20261029 ZJH 关键判据：件没动 ⇒ base 应为恒等，参考图上任一点映回自己（原先整体平移「重心 − 中点」）
            const BasePoint pt = transformBasePoint(rig.table.frameMat(QStringLiteral("形变匹配.base")), 90.0, 130.0);
            const double dDev = std::hypot(pt.dRow - 90.0, pt.dCol - 130.0);  // 20261029 ZJH 偏差
            INFO("件没动时 base 把 (90,130) 映到 (" << pt.dRow << ", " << pt.dCol << ")，偏差 " << dDev << " px");
            CHECK(dDev < 0.1);
            // 20261029 ZJH 逐实例位姿 bases[0] 同一口径
            const QVariantList lstBases = rig.lst("bases");                    // 20261029 ZJH 逐实例位姿
            REQUIRE(lstBases.size() == 1);
            const BasePoint ptInst = transformBasePoint(homFromTuple(lstBases[0].toList()), 90.0, 130.0);
            CHECK(std::hypot(ptInst.dRow - 90.0, ptInst.dCol - 130.0) < 0.1);
        }
        {
            // 20261029 ZJH ② 落盘：新键 cogRow/cogCol = 重心；refRow/refCol 语义不变（框中点，模板窗格按它画模型框）
            QFile f(strJson);
            REQUIRE(f.open(QIODevice::ReadOnly));
            const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();   // 20261029 ZJH 元数据
            CHECK(o.contains(QStringLiteral("cogRow")));
            CHECK(o.contains(QStringLiteral("cogCol")));
            CHECK(o.value(QStringLiteral("cogRow")).toDouble() == doctest::Approx(dCogRow));
            CHECK(o.value(QStringLiteral("cogCol")).toDouble() == doctest::Approx(dCogCol));
            CHECK(o.value(QStringLiteral("refRow")).toDouble() == doctest::Approx(dMidRow));
            CHECK(o.value(QStringLiteral("refCol")).toDouble() == doctest::Approx(dMidCol));
        }
        {
            // 20261029 ZJH ③ 兼容：把元数据改回老格式（去掉 cogRow/cogCol，修前训出来的就是这个样子），新实例只给 modelFile 装
            QJsonObject o;                                                     // 20261029 ZJH 元数据
            {
                QFile f(strJson);
                REQUIRE(f.open(QIODevice::ReadOnly));
                o = QJsonDocument::fromJson(f.readAll()).object();
            }
            o.remove(QStringLiteral("cogRow"));
            o.remove(QStringLiteral("cogCol"));
            {
                QFile f(strJson);
                REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
                REQUIRE(f.write(QJsonDocument(o).toJson()) > 0);
            }
            std::unique_ptr<ITool> pOld = registry.create(QStringLiteral("DeformableMatch"));   // 20261029 ZJH 老元数据的实例
            REQUIRE(pOld);
            ParamSet psOld;                                                    // 20261029 ZJH 只给模式与模型文件
            psOld.set("mode", QString::fromLatin1(szMode));
            psOld.set("modelFile", strModel);
            psOld.set("angleStart", -20.0); psOld.set("angleExtent", 40.0);
            psOld.set("minScore", 0.4);
            REQUIRE_MESSAGE(pOld->applyParams(psOld, &strErr), strErr.toStdString());
            Rig rig(synthChip());                                              // 20261029 ZJH 件没动
            REQUIRE_MESSAGE(pOld->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
            REQUIRE(rig.b("found"));
            // 20261029 ZJH 老口径：参考点 = 框中点 ⇒ base 把框中点映到找到的位置（与修前逐字相同的平移）
            const BasePoint pt = transformBasePoint(rig.table.frameMat(QStringLiteral("形变匹配.base")), dMidRow, dMidCol);
            INFO("老元数据：base 把框中点映到 (" << pt.dRow << ", " << pt.dCol << ")，找到的位置 (" << rig.d("row") << ", " << rig.d("col") << ")");
            CHECK(std::abs(pt.dRow - rig.d("row")) < 1e-2);                    // 20261029 ZJH 只容浮点噪声与仿射逼近的残差
            CHECK(std::abs(pt.dCol - rig.d("col")) < 1e-2);
        }
    }
}
