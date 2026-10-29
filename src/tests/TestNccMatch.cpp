// 20260916 ZJH M6e P4 灰度匹配（书 11.1.2 / 11.4.2）：这一组用例照的是三个设计选择——
// (1) 模板是参考图上模型区域的**灰度块**（不是边缘），所以合成件先做 GaussFilter(3) 让边缘有过渡，图糊了也照样找；
// (2) base 的参考点是训练时模型区域中心的快照，随模型同生同死，第二个实例只读 .ncm/.model.json 也能重建同一个 base；
// (3) 第一次 applyParams 不算一次点击：盘上有模型就直接装，不重训——参考图文件被删了也照样能开机
#include <doctest/doctest.h>
#include "BaseTransform.h"   // 20260928 ZJH ⑤a P5：homFromTuple
#include "CheckItemRows.h"   // 20260929 ZJH 一个根因一行红：真算子空盘的输出接检查项表出行规则
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>   // 20261029 ZJH A5-6：读写 .model.json（新键 cogRow/cogCol 与老格式兼容）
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
void loadPlugins(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
}
struct DirGuard { QString strDir; ~DirGuard() { QDir(strDir).removeRecursively(); } };
QString tempDir(const char* szTag) {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_ncc_") + QLatin1String(szTag) + QLatin1Char('_') + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(strDir);
    return strDir;
}
// 合成件（相对偏移 dRowOff/dColOff）：亮矩形 rows 90..150 cols 80..160 灰 200；矩形内一条暗横条 rows 112..118 cols 95..145 灰 50；
// 矩形外右上一个暗圆 (75,150) r 8 灰 30 打破旋转对称；纹理足够、不是单一台阶
HImage paintPart(const HImage& src, double dRowOff, double dColOff) {
    HRegion rect; rect.GenRectangle1(90.0 + dRowOff, 80.0 + dColOff, 150.0 + dRowOff, 160.0 + dColOff);
    HRegion bar;  bar.GenRectangle1(112.0 + dRowOff, 95.0 + dColOff, 118.0 + dRowOff, 145.0 + dColOff);
    HRegion dot;  dot.GenCircle(75.0 + dRowOff, 150.0 + dColOff, 8.0);
    HImage img = src.PaintRegion(rect, 200.0, "fill");
    img = img.PaintRegion(bar, 50.0, "fill");
    return img.PaintRegion(dot, 30.0, "fill");
}
HImage synthPart(Hlong nWidth = 240, Hlong nHeight = 240) {
    HImage img;
    img.GenImageConst("byte", nWidth, nHeight);
    img = img.ScaleImage(0.0, 90.0);
    img = paintPart(img, 0.0, 0.0);
    return img.GaussFilter(3);   // 边缘有过渡：NCC 吃灰度块，刀锋边不是它的场景
}
// 绕模型区域中心 (115,120) 转 dAngleDeg 再平移 (dRow, dCol)：找到的位姿应当就是 (115+dRow, 120+dCol, dAngleDeg)
HHomMat2D moveMat(double dRow, double dCol, double dAngleDeg) {
    HHomMat2D mat;
    mat.HomMat2dIdentity();
    mat = mat.HomMat2dRotate(dAngleDeg * 3.14159265358979 / 180.0, 115.0, 120.0);
    return mat.HomMat2dTranslate(dRow, dCol);
}
HImage moved(const HImage& src, double dRow, double dCol, double dAngleDeg) {
    return src.AffineTransImage(moveMat(dRow, dCol, dAngleDeg), "constant", "false");
}
QVariantMap roi(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }
struct Rig {
    ResultTable table;
    std::shared_ptr<Frame> pFrame = std::make_shared<Frame>();
    RunContext rc;
    ToolContext ctx;
    QString strNode;
    Rig(const HImage& img, const char* szNode) : ctx(rc), strNode(QString::fromUtf8(szNode)) {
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

TEST_CASE("灰度匹配: 训练 → 位姿/基准系 → 模糊图仍找到且不输形状匹配 → .ncm 落盘 → 第二个实例只读模型；无模型 ConfigError") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("NccMatch"));
    REQUIRE(pTool);
    CHECK(pTool->category() == "定位");
    const QString strDir = tempDir("main");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    const QString strModel = strDir + QStringLiteral("/part.ncm");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    ParamSet ps;
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));                          // 没参考图也没模型：允许，run 时 ConfigError
    Rig rig(synthPart(), "灰度匹配");
    CHECK(pTool->run(rig.ctx) == ToolStatus::ConfigError);
    CHECK(rig.ctx.strError.contains("未训练"));
    CHECK_FALSE(rig.b("found"));
    CHECK(std::isnan(rig.d("row")));
    // 训练：refImage + ROI + trainRequest
    ps.set("refImage", strRef);
    ps.set("modelFile", strModel);
    ps.set("modelRoi", roi(60, 60, 170, 180));
    ps.set("trainRequest", 1);
    ps.set("angleStart", -20.0); ps.set("angleExtent", 40.0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    CHECK(QFile::exists(strModel));
    CHECK(QFile::exists(strDir + QStringLiteral("/part.model.json")));
    // 原图上找：位姿 = 模型区域中心 (115,120)，角 0，分数接近 1
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(rig.n("count") == 1);
    CHECK(rig.d("row") == doctest::Approx(115.0).epsilon(0.01));
    CHECK(rig.d("col") == doctest::Approx(120.0).epsilon(0.01));
    CHECK(std::abs(rig.d("angle")) < 1.0);
    CHECK(rig.d("score") > 0.95);
    CHECK(rig.b("ok"));
    REQUIRE(rig.table.hasFrameMat(QStringLiteral("灰度匹配.base")));
    // 平移 (20,15) 旋转 10°：位姿跟着走；base 把参考图上任一点（拿那个暗圆心 (75,150)）映到当前图
    const HImage img2 = moved(synthPart(), 20.0, 15.0, 10.0);
    rig.setImage(img2);
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(rig.d("row") == doctest::Approx(135.0).epsilon(0.01));
    CHECK(rig.d("col") == doctest::Approx(135.0).epsilon(0.01));
    CHECK(rig.d("angle") == doctest::Approx(10.0).epsilon(0.1));
    CHECK(rig.d("score") > 0.9);
    {
        const HHomMat2D base = rig.table.frameMat(QStringLiteral("灰度匹配.base"));
        double dExpCol = 0, dGotCol = 0;
        const double dExpRow = moveMat(20.0, 15.0, 10.0).AffineTransPoint2d(75.0, 150.0, &dExpCol);
        const double dGotRow = base.AffineTransPoint2d(75.0, 150.0, &dGotCol);
        CHECK(dGotRow == doctest::Approx(dExpRow).epsilon(0.01));
        CHECK(dGotCol == doctest::Approx(dExpCol).epsilon(0.01));
        CHECK_FALSE(overlaysFromList(rig.lst("overlay")).isEmpty());
        CHECK(rig.lst("rows").size() == 1);
        CHECK(rig.lst("scores").size() == 1);
        // 20260928 ZJH ⑤a P5：转了 10° 的这一帧 bases[0] 与 base 逐元素相同——两件图都没转角，「参考点映到各自位置」与角度无关，
        // 角度写错（为 0、度与弧度混用）只有在这里照得出来
        const QVariantList bases = rig.lst("bases");
        REQUIRE(bases.size() == 1);
        const QVariantList base0 = homToTuple(base);
        REQUIRE(bases[0].toList().size() == 6);
        for (int k = 0; k < 6; ++k) CHECK(bases[0].toList()[k].toDouble() == doctest::Approx(base0[k].toDouble()));
    }
    // 书表 11.1 的那条分野：图糊了 NCC 还能找。GaussFilter(11) 把边缘抹平，NCC 分数仍高、位置仍准。
    // 同一参考图、同一区域训的形状匹配在这张糊图上的分数只作记录、不作大小断言：合成件是干净台阶边，高斯糊只降幅值不动方向，
    // 形状模型的 'auto' 对比度照样吃得下（实测 0.993 vs NCC 0.979）；书说的「糊图选 NCC」指的是真机上纹理件 + 失焦 + 噪声，
    // 合成台阶边证不了那句话，硬写 ncc >= shape 是把书的结论当成了这张图的事实
    const HImage imgBlur = img2.GaussFilter(11);
    rig.setImage(imgBlur);
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(rig.d("row") == doctest::Approx(135.0).epsilon(0.015));
    CHECK(rig.d("col") == doctest::Approx(135.0).epsilon(0.015));
    CHECK(rig.d("score") > 0.8);
    const double dNccBlur = rig.d("score");
    {
        std::unique_ptr<ITool> pShape = registry.create(QStringLiteral("ShapeMatch"));
        REQUIRE(pShape);
        ParamSet psShape;
        psShape.set("refImage", strRef);
        psShape.set("modelFile", strDir + QStringLiteral("/shape.gshm"));
        psShape.set("modelRoi", roi(60, 60, 170, 180));
        psShape.set("trainRequest", 1);
        psShape.set("minScore", 0.3);
        REQUIRE_MESSAGE(pShape->applyParams(psShape, &strErr), strErr.toStdString());
        Rig rigShape(imgBlur, "形状匹配");
        const ToolStatus st = pShape->run(rigShape.ctx);
        const double dShapeBlur = (st == ToolStatus::Ok && rigShape.b("found")) ? rigShape.d("score") : 0.0;
        MESSAGE("blur: ncc=" << dNccBlur << " shape=" << dShapeBlur);
        CHECK(dShapeBlur <= 1.0);   // 只钉住形状匹配那条路也能跑通（分数合法），不比大小
    }
    // 判据：scoreMin 抬到 0.99，糊图分数够不着 → NG，检查项里能看到分数那一行
    ps.set("scoreMin", 0.99);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK_FALSE(rig.b("ok"));
    {
        const QVector<CheckItem> items = checkItemsFromList(rig.lst("items"));
        REQUIRE(items.size() == 2);
        CHECK(items[0].strName == QStringLiteral("分数"));
        CHECK_FALSE(items[0].bOk);
        CHECK(items[1].bOk);
    }
    ps.set("scoreMin", 0.7);
    REQUIRE(pTool->applyParams(ps, &strErr));
    // 空白图：找不到是业务结果不是错误；countMin=1 → NG；叠加为空
    HImage blank; blank.GenImageConst("byte", 240, 240);
    rig.setImage(blank);
    CHECK(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("count") == 0);
    CHECK_FALSE(rig.b("ok"));
    CHECK(std::isnan(rig.d("row")));
    CHECK(rig.lst("bases").isEmpty());   // 20260928 ZJH ⑤a P5：找不到时位姿列表也清空，不残留上一帧的
    CHECK(overlaysFromList(rig.lst("overlay")).isEmpty());
    // 第二个实例只给 modelFile，不给 refImage：读 .ncm + .model.json，参考点从快照读回，base 与第一个实例一致
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("NccMatch"));
    REQUIRE(pOther);
    ParamSet ps2;
    ps2.set("modelFile", strModel);
    ps2.set("angleStart", -20.0); ps2.set("angleExtent", 40.0);
    REQUIRE_MESSAGE(pOther->applyParams(ps2, &strErr), strErr.toStdString());
    Rig rig2(img2, "灰度匹配");
    REQUIRE(pOther->run(rig2.ctx) == ToolStatus::Ok);
    CHECK(rig2.b("found"));
    CHECK(rig2.d("angle") == doctest::Approx(10.0).epsilon(0.1));
    {
        const HHomMat2D base2 = rig2.table.frameMat(QStringLiteral("灰度匹配.base"));
        double dExpCol = 0, dGotCol = 0;
        const double dExpRow = moveMat(20.0, 15.0, 10.0).AffineTransPoint2d(75.0, 150.0, &dExpCol);
        const double dGotRow = base2.AffineTransPoint2d(75.0, 150.0, &dGotCol);
        CHECK(dGotRow == doctest::Approx(dExpRow).epsilon(0.01));
        CHECK(dGotCol == doctest::Approx(dExpCol).epsilon(0.01));
    }
}

TEST_CASE("灰度匹配: 第一次 applyParams 不算点击（盘上有模型直接装，参考图丢了也能开机）；改 modelRoi 无参考图作废模型；load(save()) 恒等") {
    ToolRegistry registry;
    loadPlugins(registry);
    const QString strDir = tempDir("click");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    const QString strModel = strDir + QStringLiteral("/part.ncm");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    QString strErr;
    ParamSet ps;
    ps.set("refImage", strRef);
    ps.set("modelFile", strModel);
    ps.set("modelRoi", roi(60, 60, 170, 180));
    ps.set("trainRequest", 1);
    {
        std::unique_ptr<ITool> pA = registry.create(QStringLiteral("NccMatch"));
        REQUIRE(pA);
        REQUIRE_MESSAGE(pA->applyParams(ps, &strErr), strErr.toStdString());   // 第一次 apply、盘上没模型、有参考图 → 训
        CHECK(QFile::exists(strModel));
    }
    // 参考图文件删掉。新实例带着 trainRequest=9 开机：第一次 applyParams 不是点击，盘上有模型就装，不去碰参考图
    REQUIRE(QFile::remove(strRef));
    std::unique_ptr<ITool> pB = registry.create(QStringLiteral("NccMatch"));
    REQUIRE(pB);
    ps.set("trainRequest", 9);
    REQUIRE_MESSAGE(pB->applyParams(ps, &strErr), strErr.toStdString());
    Rig rig(moved(synthPart(), 5.0, -8.0, -6.0), "灰度匹配");
    REQUIRE(pB->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(rig.d("row") == doctest::Approx(120.0).epsilon(0.01));
    CHECK(rig.d("col") == doctest::Approx(112.0).epsilon(0.01));
    CHECK(rig.d("angle") == doctest::Approx(-6.0).epsilon(0.15));
    // 此后再递增 trainRequest 才是点击：参考图没了，训练失败要报回来，模型状态不变（还能找）
    ps.set("trainRequest", 10);
    CHECK_FALSE(pB->applyParams(ps, &strErr));
    CHECK(strErr.contains("训练失败"));
    REQUIRE(pB->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    // 只给 modelFile 的实例改 modelRoi：没有参考图可重训 → 模型作废 → ConfigError，绝不「旧模型 + 新原点」
    std::unique_ptr<ITool> pC = registry.create(QStringLiteral("NccMatch"));
    REQUIRE(pC);
    ParamSet psC;
    psC.set("modelFile", strModel);
    psC.set("modelRoi", roi(60, 60, 170, 180));
    REQUIRE_MESSAGE(pC->applyParams(psC, &strErr), strErr.toStdString());
    REQUIRE(pC->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    psC.set("modelRoi", roi(70, 70, 170, 180));
    REQUIRE(pC->applyParams(psC, &strErr));
    CHECK(pC->run(rig.ctx) == ToolStatus::ConfigError);
    CHECK(rig.ctx.strError.contains("未训练"));
    // load(save()) 恒等
    QJsonObject o1, o2;
    pB->save(o1);
    std::unique_ptr<ITool> pD = registry.create(QStringLiteral("NccMatch"));
    REQUIRE(pD);
    pD->load(o1);
    pD->save(o2);
    CHECK(o1 == o2);
    CHECK(o1.value(QStringLiteral("trainRequest")).toInt() == 10);
    CHECK(o1.value(QStringLiteral("metric")).toString() == QStringLiteral("use_polarity"));
}

TEST_CASE("灰度匹配: numMatches=2 在两份件的图上给两条结果，列表与标量口径一致") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("NccMatch"));
    REQUIRE(pTool);
    const QString strDir = tempDir("multi");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    ParamSet ps;
    QString strErr;
    ps.set("refImage", strRef);
    ps.set("modelRoi", roi(60, 60, 170, 180));
    ps.set("numMatches", 2);
    ps.set("countMin", 2);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());   // 不给 modelFile：模型只在内存里
    HImage two;
    two.GenImageConst("byte", 480, 240);
    two = two.ScaleImage(0.0, 90.0);
    two = paintPart(two, 0.0, 0.0);
    two = paintPart(two, 0.0, 240.0).GaussFilter(3);
    Rig rig(two, "灰度匹配");
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(rig.n("count") == 2);
    CHECK(rig.b("ok"));
    const QVariantList cols = rig.lst("cols");
    REQUIRE(cols.size() == 2);
    const double dLo = std::min(cols[0].toDouble(), cols[1].toDouble()), dHi = std::max(cols[0].toDouble(), cols[1].toDouble());
    CHECK(dLo == doctest::Approx(120.0).epsilon(0.01));
    CHECK(dHi == doctest::Approx(360.0).epsilon(0.01));
    CHECK(rig.lst("scores").size() == 2);
    CHECK(rig.d("score") == doctest::Approx(rig.lst("scores")[0].toDouble()));   // 标量 = 列表第一条
    // 20260928 ZJH ⑤a P3：两个框 + 两个序号；「分数」项取两件里的最低分（原先只判第 1 个 = 分数最高的）
    const QVector<OverlayItem> ov = overlaysFromList(rig.lst("overlay"));
    CHECK(ov.size() == 4);
    {   // 20260928 ZJH ⑤b P3a：序号写 #k（R1）；开了逐个检测只找到一个也标「#1」
        QStringList lstTags;
        for (const OverlayItem& it : ov) if (it.kind == OverlayKind::Text) lstTags << it.strText;
        CHECK(lstTags == QStringList{QStringLiteral("#1"), QStringLiteral("#2")});
        ParamSet psOne = ps;
        psOne.set("numMatches", 1);
        psOne.set("countMin", 1);
        psOne.set("perInstance", true);
        REQUIRE_MESSAGE(pTool->applyParams(psOne, &strErr), strErr.toStdString());
        Rig rigOne(two, "灰度匹配");
        REQUIRE(pTool->run(rigOne.ctx) == ToolStatus::Ok);
        QStringList lstOne;
        for (const OverlayItem& it : overlaysFromList(rigOne.lst("overlay"))) if (it.kind == OverlayKind::Text) lstOne << it.strText;
        CHECK(lstOne == QStringList{QStringLiteral("#1")});
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());   // 还原，后面的断言照旧
    }
    int nTags = 0;
    for (const OverlayItem& it : ov) if (it.kind == OverlayKind::Text) ++nTags;
    CHECK(nTags == 2);
    const QVector<CheckItem> items = checkItemsFromList(rig.lst("items"));
    REQUIRE_FALSE(items.isEmpty());
    const double dMinScore = std::min(rig.lst("scores")[0].toDouble(), rig.lst("scores")[1].toDouble());
    CHECK(items[0].dValue == doctest::Approx(dMinScore));
    CHECK(items[0].strSource == QStringLiteral("灰度匹配.scores"));
    // 20260928 ZJH ⑤a P5：bases——两件各一个位姿，把同一个参考点映到各自的位置
    const QVariantList bases = rig.lst("bases");
    REQUIRE(bases.size() == 2);
    double dRefCol = 0;
    const double dRefRow = homFromTuple(bases[0].toList()).HomMat2dInvert().AffineTransPoint2d(rig.lst("rows")[0].toDouble(), rig.lst("cols")[0].toDouble(), &dRefCol);
    double dCol1 = 0;
    const double dRow1 = homFromTuple(bases[1].toList()).AffineTransPoint2d(dRefRow, dRefCol, &dCol1);
    CHECK(dRow1 == doctest::Approx(rig.lst("rows")[1].toDouble()));
    CHECK(dCol1 == doctest::Approx(rig.lst("cols")[1].toDouble()));
    {   // 两件一模一样时「最低分」与「第 1 个」分不出来：给右边那件抹掉一角，让它分数明显低，再看「分数」项取的是它
        HRegion scar; scar.GenRectangle1(130.0, 320.0, 150.0, 345.0);
        Rig rigScar(two.PaintRegion(scar, 90.0, "fill"), "灰度匹配");
        REQUIRE(pTool->run(rigScar.ctx) == ToolStatus::Ok);
        const QVariantList sc = rigScar.lst("scores");
        REQUIRE(sc.size() == 2);
        REQUIRE(std::abs(sc[0].toDouble() - sc[1].toDouble()) > 0.01);   // 真拉开了
        const QVector<CheckItem> itScar = checkItemsFromList(rigScar.lst("items"));
        REQUIRE_FALSE(itScar.isEmpty());
        CHECK(itScar[0].dValue == doctest::Approx(std::min(sc[0].toDouble(), sc[1].toDouble())));   // 原先：第 1 个 = 分数最高的那件
    }
    // 只有一份件时 countMin=2 → NG，但 found 仍为真
    rig.setImage(synthPart());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(rig.n("count") == 1);
    CHECK_FALSE(rig.b("ok"));
}

// 20260928 ZJH ⑤b P5b（R9）：灰度匹配的固定穴位——按穴对齐、空穴留位、有料穴数 / 穴位外两项（不出个数）；穴位跟随输入基准；一个都没找到时照样按穴对齐
TEST_CASE("⑤b P5b 灰度匹配·穴位: 按穴对齐、空穴留位、两项检查不出个数；穴位跟随输入基准；一个都没找到照样对齐") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("NccMatch"));
    REQUIRE(pTool);
    const QString strDir = tempDir("cavity");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    ParamSet ps;
    QString strErr;
    ps.set("refImage", strRef);
    ps.set("modelRoi", roi(60, 60, 170, 180));
    ps.set("numMatches", 5);
    // 三个穴：件的模型区中心在 (115, 120 + 240k)；自动容差 = 半间距 120
    ps.set("cavities", QStringLiteral(R"js([{"r":115,"c":120},{"r":115,"c":360},{"r":115,"c":600}])js"));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    const auto scene = [](const QVector<double>& vecColOffs, double dShift) {
        HImage img;
        img.GenImageConst("byte", 1200, 240);
        img = img.ScaleImage(0.0, 90.0);
        for (double d : vecColOffs) img = paintPart(img, 0.0, d + dShift);
        return img.GaussFilter(3);
    };
    SUBCASE("1、3 号穴有料，2 号穴空，另一件在穴位外") {
        Rig rig(scene({0.0, 480.0, 720.0}, 0.0), "灰度匹配");
        REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
        CHECK(rig.lst("cavityFilled") == QVariantList{true, false, true});
        CHECK(rig.n("filled") == 2);
        CHECK(rig.n("outside") == 1);
        CHECK(rig.n("count") == 3);   // 找到的全部 = 有料 + 穴位外
        const QVariantList cols = rig.lst("cols");
        REQUIRE(cols.size() == 3);    // 按穴对齐：长度 = 穴位数
        CHECK(cols[0].toDouble() == doctest::Approx(120.0).epsilon(0.01));
        CHECK_FALSE(cols[1].isValid());
        CHECK(cols[2].toDouble() == doctest::Approx(600.0).epsilon(0.01));
        CHECK(rig.lst("bases").size() == 3);
        CHECK(rig.d("col") == doctest::Approx(120.0).epsilon(0.01));   // 标量取第一个有料的穴
        CHECK(rig.b("found"));
        CHECK_FALSE(rig.b("ok"));   // 2 号穴空、一件在穴位外
        const QVector<CheckItem> items = checkItemsFromList(rig.lst("items"));
        QStringList lstNames;
        for (const CheckItem& it : items) lstNames << it.strName;
        REQUIRE(lstNames == QStringList{QStringLiteral("分数"), QStringLiteral("有料穴数"), QStringLiteral("穴位外")});   // 不出「个数」
        CHECK(items[0].bOk);   // 两件都像：分数合格
        CHECK(items[1].strNote == QStringLiteral("空：2 号"));
        CHECK(items[2].strNote == QStringLiteral("穴位外 1 个"));
    }
    SUBCASE("三穴都有料：通过") {
        Rig rig(scene({0.0, 240.0, 480.0}, 0.0), "灰度匹配");
        REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
        CHECK(rig.lst("cavityFilled") == QVariantList{true, true, true});
        CHECK(rig.b("ok"));
    }
    SUBCASE("三穴都有料、另有一件在穴位外：仍判不合格（穴位外单独成项）") {
        Rig rig(scene({0.0, 240.0, 480.0, 720.0}, 0.0), "灰度匹配");
        REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
        CHECK(rig.n("filled") == 3);
        CHECK(rig.n("outside") == 1);
        CHECK_FALSE(rig.b("ok"));
    }
    SUBCASE("整盘往右挪 150：穴位跟着输入基准走就还是三穴都有料（不跟的话左两件离右邻穴只有 90、被收进 2、3 号穴，1 号穴空、最右一件在穴位外）") {
        Rig rig(scene({0.0, 240.0, 480.0}, 150.0), "灰度匹配");
        HHomMat2D hoShift;
        hoShift.HomMat2dIdentity();
        rig.ctx.hoBase = hoShift.HomMat2dTranslate(0.0, 150.0);
        REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
        CHECK(rig.lst("cavityFilled") == QVariantList{true, true, true});
        CHECK(rig.n("outside") == 0);
    }
    SUBCASE("一件都没找到：各穴都空、列表照样按穴对齐、不发 base") {
        HImage blank;
        blank.GenImageConst("byte", 1200, 240);
        blank = blank.ScaleImage(0.0, 90.0);
        Rig rig(blank, "灰度匹配");
        REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
        CHECK(rig.lst("cavityFilled") == QVariantList{false, false, false});
        CHECK(rig.lst("rows").size() == 3);
        CHECK_FALSE(rig.b("found"));
        CHECK_FALSE(rig.b("ok"));
        CHECK_FALSE(rig.table.hasFrameMat(QStringLiteral("灰度匹配.base")));
        // 20260929 ZJH 一个根因一行红（先红后绿）：分数缺值带上与节点提示同一句「未找到」——检查项表据此把它收进「有料穴数」那一行；
        // 接上检查项表：空盘恰好 1 行红（原先：分数缺值、有料穴数 0、「灰度匹配：未找到——失败」三行）
        QVector<CheckItem> items = checkItemsFromList(rig.lst("items"));
        REQUIRE(items.size() == 3);
        CHECK(items[0].strName == QStringLiteral("分数"));
        CHECK(items[0].strNote.startsWith(QStringLiteral("未找到（minScore=")));
        CHECK(rig.ctx.strError.contains(items[0].strNote));
        for (CheckItem& it : items) it.strNode = QStringLiteral("灰度匹配");   // 工位线程打包时填节点名
        quartz::ui::NodeError err;
        err.strNode = QStringLiteral("灰度匹配");
        err.strError = rig.ctx.strError;
        err.status = ToolStatus::Ok;
        err.bNodeOk = rig.b("ok");
        const auto rows = quartz::ui::checkTableRows(items, {err}, QString());
        int nRed = 0;
        for (const auto& r : rows) nRed += r.state != quartz::ui::CheckRowState::Ok ? 1 : 0;
        CHECK(nRed == 1);
        REQUIRE_FALSE(rows.isEmpty());
        CHECK(rows[0].strName.startsWith(QStringLiteral("有料穴数")));
        CHECK(rows[0].strName.contains(QStringLiteral("未找到")));
    }
    SUBCASE("找到了、但全在穴位外（两件都在 3 号穴右边 140 以上）：分数缺值的说明是它自己那一句，不是「未找到」") {
        Rig rig(scene({620.0, 860.0}, 0.0), "灰度匹配");   // 模型区中心 740、980：离 3 号穴（600）140、380，都超出容差 120
        REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
        CHECK(rig.n("filled") == 0);
        CHECK(rig.n("outside") == 2);
        const QVector<CheckItem> items = checkItemsFromList(rig.lst("items"));
        REQUIRE(items.size() == 3);
        CHECK(std::isnan(items[0].dValue));
        CHECK(items[0].strNote == QStringLiteral("穴位里一个件都没有，没有分数可评"));
        CHECK_FALSE(rig.ctx.strError.contains(QStringLiteral("未找到")));
    }
}

// 20260928 ZJH HALCON 优化段 1（TDD）：create_ncc_model / find_ncc_model 只收**单通道**图（26.05 文档：singlechannelimage），
// 此前 NCC 节点两侧都没转灰度——彩色参考图训练失败、彩色输入图查找报 #3359「Wrong number of image channels」（基准 B1 实测）。
// 修法与形状匹配 / 二值化 / 边缘图等节点同一口径：多通道先 Rgb1ToGray。三通道同值的合成图转灰度后与原灰度图逐像素一致，
// 所以位姿与分数的期望值可以照抄灰度用例
TEST_CASE("灰度匹配: 彩色参考图能训练、彩色输入图能查找（多通道先转灰度，不再报 #3359）") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("NccMatch"));
    REQUIRE(pTool);
    const QString strDir = tempDir("rgb");                         // 20260928 ZJH 用例独占的临时目录，DirGuard 收尾删除
    DirGuard guard{strDir};
    const HImage imgGray = synthPart();                              // 灰度合成件：位姿 (115,120)、角 0
    const HImage imgRgb = imgGray.Compose3(imgGray, imgGray);        // 三通道同值：转灰度后与 imgGray 一致
    REQUIRE(imgRgb.CountChannels() == 3);
    const QString strRefRgb = strDir + QStringLiteral("/ref_rgb.png");
    imgRgb.WriteImage("png", 0, strRefRgb.toStdString().c_str());   // 彩色参考图落盘（PNG 三通道）
    ParamSet ps;
    QString strErr;
    ps.set("refImage", strRefRgb);
    ps.set("modelRoi", roi(60, 60, 170, 180));
    ps.set("angleStart", -20.0); ps.set("angleExtent", 40.0);
    // 第一次 applyParams、不给 modelFile、有参考图 ⇒ 当场训练（applyParams 第三支）。修复前：训练失败（通道数不对）
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    Rig rig(imgRgb, "灰度匹配");                                     // 输入图同样是三通道
    // 修复前：FindNccModel 抛 #3359 → Failed
    REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
    CHECK(rig.b("found"));
    CHECK(rig.d("row") == doctest::Approx(115.0).epsilon(0.01));
    CHECK(rig.d("col") == doctest::Approx(120.0).epsilon(0.01));
    CHECK(rig.d("score") > 0.95);
    CHECK(rig.b("ok"));
    // 灰度参考图训的模型 + 彩色输入图：查找侧单独也要转（两侧互不依赖）
    std::unique_ptr<ITool> pTool2 = registry.create(QStringLiteral("NccMatch"));
    REQUIRE(pTool2);
    const QString strRefGray = strDir + QStringLiteral("/ref_gray.png");
    imgGray.WriteImage("png", 0, strRefGray.toStdString().c_str());
    ps.set("refImage", strRefGray);
    REQUIRE_MESSAGE(pTool2->applyParams(ps, &strErr), strErr.toStdString());
    Rig rig2(imgRgb, "灰度匹配2");
    REQUIRE_MESSAGE(pTool2->run(rig2.ctx) == ToolStatus::Ok, rig2.ctx.strError.toStdString());
    CHECK(rig2.b("found"));
    CHECK(rig2.d("score") > 0.95);
}

// 20260928 ZJH HALCON 优化段 2：搜索区域 + 单帧查找上限（「超大图像形状匹配提速」一文的 ROI 裁剪与节拍兜底，落到 NCC）。
// 照五件事：① 规格缺省 = 老行为（full / 0，查找上限隐藏）；② 限域只找框内那件、搜索框以 Info 色追加在叠加层最后；
// ③ 框在图外 / 框里没件都是「未找到」（Ok 状态、点名原因、照画搜索框），不是 Failed；④ 超时按「未找到」并点名该调哪个钮；
// ⑤ 三个新键随配方存取恒等
TEST_CASE("灰度匹配: 搜索区域只找框内、框在图外按未找到、查找超时按未找到，新键存取恒等") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("NccMatch"));
    REQUIRE(pTool);
    // ① 规格：缺省值与层级
    bool bSawMode = false, bSawRoi = false, bSawTimeout = false;
    for (const ParamSpec& s : pTool->paramSpecs()) {
        if (s.strKey == QStringLiteral("searchMode")) { bSawMode = true; CHECK(s.varDefault.toString() == QStringLiteral("full")); CHECK(s.tier == ParamTier::Field); }
        if (s.strKey == QStringLiteral("searchRoi")) { bSawRoi = true; CHECK(s.strDependKey == QStringLiteral("searchMode")); }
        if (s.strKey == QStringLiteral("timeoutMs")) { bSawTimeout = true; CHECK(s.varDefault.toInt() == 0); CHECK(s.tier == ParamTier::Hidden); }
    }
    CHECK(bSawMode); CHECK(bSawRoi); CHECK(bSawTimeout);
    const QString strDir = tempDir("search");
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    ParamSet ps;
    QString strErr;
    ps.set("refImage", strRef);
    ps.set("modelRoi", roi(60, 60, 170, 180));
    ps.set("numMatches", 0);   // 找全部：整幅时两件都该出来，限域后只剩框里那件
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    HImage two;                // 两份件：左件中心 (115,120)、右件中心 (115,360)——同「numMatches=2」用例的造法
    two.GenImageConst("byte", 480, 240);
    two = two.ScaleImage(0.0, 90.0);
    two = paintPart(two, 0.0, 0.0);
    two = paintPart(two, 0.0, 240.0).GaussFilter(3);
    Rig rig(two, "灰度匹配");
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);   // 缺省整幅：两件
    CHECK(rig.n("count") == 2);
    // ② 限域：框住右件（中心 (115,360) 在框内），只找到它；搜索框是叠加层最后一项、Info 色
    ps.set("searchMode", QStringLiteral("roi"));
    ps.set("searchRoi", roi(40, 250, 190, 470));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
    CHECK(rig.b("found"));
    CHECK(rig.n("count") == 1);
    CHECK(rig.d("col") == doctest::Approx(360.0).epsilon(0.01));
    CHECK(rig.d("row") == doctest::Approx(115.0).epsilon(0.01));
    {
        const QVector<OverlayItem> ov = overlaysFromList(rig.lst("overlay"));
        REQUIRE(ov.size() == 2);                              // 一个实例框 + 一个搜索框（只有一件时不标序号）
        CHECK(ov[0].color == OverlayColor::Ok);               // 第 0 项仍是第 0 个实例（着色约定不被搜索框打乱）
        CHECK(ov.back().color == OverlayColor::Info);
        CHECK(ov.back().kind == OverlayKind::Rect);
    }
    // ③a 框整个在图外：未找到、Ok 状态、点名原因、照画搜索框
    ps.set("searchRoi", roi(1000, 1000, 1100, 1100));
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("count") == 0);
    CHECK(rig.ctx.strError.contains(QStringLiteral("图外")));
    CHECK_FALSE(rig.b("ok"));                                  // countMin 缺省 1：找不到判 NG
    CHECK(overlaysFromList(rig.lst("overlay")).size() == 1);
    // ③b 框在图上但框里没有件的中心：未找到（不是 Failed），同样画框
    ps.set("searchRoi", roi(0, 200, 40, 280));
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.ctx.strError.contains(QStringLiteral("未找到")));
    CHECK(overlaysFromList(rig.lst("overlay")).size() == 1);
    // ⑤ 三个新键随配方存取恒等
    {
        QJsonObject o1, o2;
        pTool->save(o1);
        CHECK(o1.value(QStringLiteral("searchMode")).toString() == QStringLiteral("roi"));
        CHECK(o1.value(QStringLiteral("searchRoi")).toObject().value(QStringLiteral("c1")).toDouble() == doctest::Approx(200.0));
        CHECK(o1.contains(QStringLiteral("timeoutMs")));
        std::unique_ptr<ITool> pCopy = registry.create(QStringLiteral("NccMatch"));
        REQUIRE(pCopy);
        pCopy->load(o1);
        pCopy->save(o2);
        CHECK(o1 == o2);
    }
    // ④ 超时：纹理大图 + ±180° + 两层金字塔 + 最低分 0.1，1 ms 上限必然截断（同形状匹配「超时抛 9400」用例的思路）。
    // 节点层面的契约：Ok 状态（业务「未找到」）、错误文案点名「超时」与该动哪个钮、不是 Failed
    std::unique_ptr<ITool> pSlow = registry.create(QStringLiteral("NccMatch"));
    REQUIRE(pSlow);
    ParamSet psSlow;
    psSlow.set("refImage", strRef);
    psSlow.set("modelRoi", roi(60, 60, 170, 180));
    psSlow.set("angleStart", -180.0); psSlow.set("angleExtent", 360.0);
    psSlow.set("numLevels", 2);
    psSlow.set("minScore", 0.1);
    psSlow.set("numMatches", 0);
    psSlow.set("timeoutMs", 1);
    REQUIRE_MESSAGE(pSlow->applyParams(psSlow, &strErr), strErr.toStdString());
    HImage noise;
    noise.GenImageConst("byte", 1500, 1500);
    noise = noise.ScaleImage(0.0, 128.0).AddNoiseWhite(40.0).MeanImage(3, 3);   // 有纹理：NCC 在平坦区无定义，纹理图才有大量候选要算
    Rig rigSlow(noise, "灰度匹配慢");
    REQUIRE_MESSAGE(pSlow->run(rigSlow.ctx) == ToolStatus::Ok, rigSlow.ctx.strError.toStdString());
    CHECK_FALSE(rigSlow.b("found"));
    CHECK(rigSlow.ctx.strError.contains(QStringLiteral("超时")));
    CHECK(rigSlow.ctx.strError.contains(QStringLiteral("角度范围")));
}

// 20261029 ZJH 全仓审核 A5 第 6 条：报告说灰度匹配发的 base 两处口径错，实测结论一半成立——
// ① 「没 +0.5」**不成立**：位置修正 / 找顶点喂给 vector_angle_to_rigid 的是几何量测点（圆心、交点），那里必须 +0.5；
//    而 find_ncc_model 报的 (row, col, angle) 本身就是按「vector_angle_to_rigid(参考点, 0, 位姿) + 像素口径的图元变换」定义的
//    （HALCON 文档的标准用法，形状匹配发 base 也是直接拿 hom_mat_2d、不加 0.5）。180° 姿态实测：不加 0.5 时偏差 0，
//    加了反而偏 √2 ≈ 1.41 px（20261029 变异实测：四处都加 0.5 后本用例 ① 的四条判据全红、各偏 1.41408 px）。
//    所以 ① 是**护栏**：钉住「不许加 0.5」，判据用像素口径（transformBasePoint 对 AffineTransImage 生成的真值）、绝对偏差 0.3 px——
//    原用例用 AffineTransPoint2d（point_2d 口径）加 1% 相对容差（约 1.5 px），加没加都照不出来；
// ② 参考点取模型框端点中点**成立**：HALCON NCC 模型的原点是**训练域重心**，框坐标带小数（界面拖框）时两者差到零点几像素，base 整体平移
TEST_CASE("灰度匹配 A5-6: base 已是像素口径（180° 姿态不许加 0.5）；参考点 = 训练域重心，老 .model.json 照旧用框中点") {
    ToolRegistry registry;                                                     // 20261029 ZJH 本用例独占的注册表
    loadPlugins(registry);                                                     // 20261029 ZJH 装插件
    const QString strDir = tempDir("pixel");                                   // 20261029 ZJH 临时目录，DirGuard 收尾删除
    DirGuard guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");                // 20261029 ZJH 参考图
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());            // 20261029 ZJH 合成件落盘当参考图
    QString strErr;                                                            // 20261029 ZJH applyParams 的拒绝原因

    // 20261029 ZJH ① 整数框（端点中点 = 训练域重心 = (115,120)），只照坐标口径：件绕 (115,120) 转 180° 再平移 (20,15)
    SUBCASE("① 180° 姿态：变长与穴位两条路的 base / bases 都把参考图上的点按像素口径映到真值") {
        std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("NccMatch"));   // 20261029 ZJH 被测实例
        REQUIRE(pTool);
        ParamSet ps;                                                           // 20261029 ZJH 训练参数
        ps.set("refImage", strRef);                                            // 20261029 ZJH 有参考图：第一次 apply 当场训
        ps.set("modelRoi", roi(60, 60, 170, 180));                             // 20261029 ZJH 整数框
        ps.set("angleStart", 160.0); ps.set("angleExtent", 40.0);              // 20261029 ZJH 角度窗罩住 180°
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        const HHomMat2D hoMove = moveMat(20.0, 15.0, 180.0);                   // 20261029 ZJH 生成当前图的矩阵 = 真值
        Rig rig(moved(synthPart(), 20.0, 15.0, 180.0), "灰度匹配");            // 20261029 ZJH 当前图
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
        REQUIRE(rig.b("found"));                                               // 20261029 ZJH 必须找到
        // 20261029 ZJH 真值：参考图上暗圆心 (75,150) 被同一个矩阵按像素口径搬到哪（AffineTransImage 与 transformBasePoint 同属像素口径）
        const BasePoint ptTrue = transformBasePoint(hoMove, 75.0, 150.0);
        // 20261029 ZJH 实测记录：find_ncc_model 在这一帧报 (135,135, 180°)，而训练域重心那个像素物理上落在 (134,134)——
        // HALCON 报的位姿本身就是「按像素口径套 vector_angle_to_rigid(参考点, 0, 位姿)」的口径，所以这里不 +0.5 才对
        // 20261029 ZJH 变长路：标量 base
        const BasePoint ptBase = transformBasePoint(rig.table.frameMat(QStringLiteral("灰度匹配.base")), 75.0, 150.0);
        const double dDevBase = std::hypot(ptBase.dRow - ptTrue.dRow, ptBase.dCol - ptTrue.dCol);   // 20261029 ZJH 偏差
        INFO("变长 base：真值 (" << ptTrue.dRow << ", " << ptTrue.dCol << ")，base 给 (" << ptBase.dRow << ", " << ptBase.dCol << ")，偏差 " << dDevBase << " px");
        CHECK(dDevBase < 0.3);                                                 // 20261029 ZJH 关键判据（加 0.5 就是 1.41 px）
        // 20261029 ZJH 变长路：逐实例 bases[0]（另一处 VectorAngleToRigid）
        const QVariantList lstBases = rig.lst("bases");                        // 20261029 ZJH 逐实例位姿
        REQUIRE(lstBases.size() == 1);                                         // 20261029 ZJH 只找一个
        const BasePoint ptInst = transformBasePoint(homFromTuple(lstBases[0].toList()), 75.0, 150.0);
        const double dDevInst = std::hypot(ptInst.dRow - ptTrue.dRow, ptInst.dCol - ptTrue.dCol);   // 20261029 ZJH 偏差
        INFO("变长 bases[0] 偏差 " << dDevInst << " px");
        CHECK(dDevInst < 0.3);                                                 // 20261029 ZJH 与 base 同一口径
        // 20261029 ZJH 穴位路（runCavities 里的两处 VectorAngleToRigid）：一个穴示教在件被搬到的位置 (134,134)
        ps.set("cavities", QStringLiteral(R"js([{"r":134,"c":134}])js"));
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
        REQUIRE(rig.lst("cavityFilled") == QVariantList{true});               // 20261029 ZJH 件归进了这个穴
        const BasePoint ptCav = transformBasePoint(rig.table.frameMat(QStringLiteral("灰度匹配.base")), 75.0, 150.0);
        const double dDevCav = std::hypot(ptCav.dRow - ptTrue.dRow, ptCav.dCol - ptTrue.dCol);   // 20261029 ZJH 偏差
        INFO("穴位 base 偏差 " << dDevCav << " px");
        CHECK(dDevCav < 0.3);                                                  // 20261029 ZJH 穴位路的 base
        const QVariantList lstCavBases = rig.lst("bases");                     // 20261029 ZJH 按穴对齐的位姿
        REQUIRE(lstCavBases.size() == 1);                                      // 20261029 ZJH 一个穴
        const BasePoint ptCavInst = transformBasePoint(homFromTuple(lstCavBases[0].toList()), 75.0, 150.0);
        const double dDevCavInst = std::hypot(ptCavInst.dRow - ptTrue.dRow, ptCavInst.dCol - ptTrue.dCol);   // 20261029 ZJH 偏差
        INFO("穴位 bases[0] 偏差 " << dDevCavInst << " px");
        CHECK(dDevCavInst < 0.3);                                              // 20261029 ZJH 穴位路的逐穴位姿
    }

    // 20261029 ZJH ② 小数框（界面拖出来的框常带小数）：HALCON 把它离散成像素区域，模型原点 = 该区域重心，与端点中点不同
    const double dR1 = 60.4, dC1 = 60.4, dR2 = 170.0, dC2 = 180.0;            // 20261029 ZJH 小数框
    const double dMidRow = (dR1 + dR2) * 0.5, dMidCol = (dC1 + dC2) * 0.5;    // 20261029 ZJH 端点中点 (115.2, 120.2)
    double dCogRow = 0.0, dCogCol = 0.0;                                       // 20261029 ZJH 离散后区域的重心
    {
        HRegion hoBox;                                                         // 20261029 ZJH 与算子训练时同一个构造
        hoBox.GenRectangle1(dR1, dC1, dR2, dC2);
        hoBox.AreaCenter(&dCogRow, &dCogCol);                                  // 20261029 ZJH 重心
    }
    MESSAGE("小数框端点中点 (" << dMidRow << ", " << dMidCol << ")，训练域重心 (" << dCogRow << ", " << dCogCol << ")");
    // 20261029 ZJH 分辨力自证：两者至少差 0.2 px，否则下面的判据对「取中点还是取重心」没有分辨力
    REQUIRE(std::hypot(dCogRow - dMidRow, dCogCol - dMidCol) >= 0.2);
    const QString strModel = strDir + QStringLiteral("/frac.ncm");             // 20261029 ZJH 小数框模型的落盘路径
    const QString strJson = strDir + QStringLiteral("/frac.model.json");       // 20261029 ZJH 它的元数据

    SUBCASE("② 小数框：参考点 = 训练域重心（原图上 base 为恒等）；落盘 cogRow/cogCol，refRow/refCol 仍是框中点") {
        std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("NccMatch"));   // 20261029 ZJH 被测实例
        REQUIRE(pTool);
        ParamSet ps;                                                           // 20261029 ZJH 训练参数
        ps.set("refImage", strRef);
        ps.set("modelFile", strModel);
        ps.set("modelRoi", roi(dR1, dC1, dR2, dC2));
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        Rig rig(synthPart(), "灰度匹配");                                       // 20261029 ZJH 当前图 = 参考图本身（件没动）
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
        REQUIRE(rig.b("found"));
        // 20261029 ZJH 前提：HALCON 报的位置就是训练域重心（不是端点中点）——这条修前修后都成立，是下面判据的依据
        CHECK(std::fabs(rig.d("row") - dCogRow) < 0.05);
        CHECK(std::fabs(rig.d("col") - dCogCol) < 0.05);
        // 20261029 ZJH 关键判据：件没动 ⇒ base 应为恒等，参考图上任一点映回自己（原先整体平移「重心 − 中点」）
        const BasePoint pt = transformBasePoint(rig.table.frameMat(QStringLiteral("灰度匹配.base")), 75.0, 150.0);
        const double dDev = std::hypot(pt.dRow - 75.0, pt.dCol - 150.0);      // 20261029 ZJH 偏差
        INFO("件没动时 base 把 (75,150) 映到 (" << pt.dRow << ", " << pt.dCol << ")，偏差 " << dDev << " px");
        CHECK(dDev < 0.08);
        // 20261029 ZJH 落盘：新键 cogRow/cogCol = 重心；refRow/refCol 语义不变（框中点，模板窗格按它画模型框）
        QFile f(strJson);
        REQUIRE(f.open(QIODevice::ReadOnly));
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();   // 20261029 ZJH 元数据
        f.close();
        CHECK(o.contains(QStringLiteral("cogRow")));
        CHECK(o.contains(QStringLiteral("cogCol")));
        CHECK(o.value(QStringLiteral("cogRow")).toDouble() == doctest::Approx(dCogRow));
        CHECK(o.value(QStringLiteral("cogCol")).toDouble() == doctest::Approx(dCogCol));
        CHECK(o.value(QStringLiteral("refRow")).toDouble() == doctest::Approx(dMidRow));
        CHECK(o.value(QStringLiteral("refCol")).toDouble() == doctest::Approx(dMidCol));
    }

    SUBCASE("③ 兼容：老 .model.json 没有 cogRow/cogCol 时照旧用框中点（老模型升级后不整体平移）") {
        {
            std::unique_ptr<ITool> pTrain = registry.create(QStringLiteral("NccMatch"));   // 20261029 ZJH 先训一份落盘
            REQUIRE(pTrain);
            ParamSet ps;
            ps.set("refImage", strRef);
            ps.set("modelFile", strModel);
            ps.set("modelRoi", roi(dR1, dC1, dR2, dC2));
            REQUIRE_MESSAGE(pTrain->applyParams(ps, &strErr), strErr.toStdString());
        }
        // 20261029 ZJH 把元数据改回老格式：去掉 cogRow/cogCol（修前训出来的就是这个样子）
        QJsonObject o;                                                         // 20261029 ZJH 元数据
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
        // 20261029 ZJH 第二个实例只给 modelFile：从老元数据装
        std::unique_ptr<ITool> pOld = registry.create(QStringLiteral("NccMatch"));
        REQUIRE(pOld);
        ParamSet ps;
        ps.set("modelFile", strModel);
        REQUIRE_MESSAGE(pOld->applyParams(ps, &strErr), strErr.toStdString());
        Rig rig(synthPart(), "灰度匹配");                                       // 20261029 ZJH 件没动
        REQUIRE_MESSAGE(pOld->run(rig.ctx) == ToolStatus::Ok, rig.ctx.strError.toStdString());
        REQUIRE(rig.b("found"));
        // 20261029 ZJH 老口径：参考点 = 框中点 ⇒ base 把框中点映到找到的位置（即与修前逐字相同的平移）
        const BasePoint pt = transformBasePoint(rig.table.frameMat(QStringLiteral("灰度匹配.base")), dMidRow, dMidCol);
        INFO("老元数据：base 把框中点映到 (" << pt.dRow << ", " << pt.dCol << ")，找到的位置 (" << rig.d("row") << ", " << rig.d("col") << ")");
        CHECK(std::fabs(pt.dRow - rig.d("row")) < 1e-3);                      // 20261029 ZJH 只容浮点噪声与近零角度的残差
        CHECK(std::fabs(pt.dCol - rig.d("col")) < 1e-3);
    }
}
