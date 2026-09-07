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
// 20260907 ZJH 三个零件：原点（训练域重心）分别在 (100,110)、(250,110)、(100,260)——行相同的两个靠列区分，列相同的靠行区分，三种排序结果都唯一
HImage threeParts() {
    HImage img; img.GenImageConst("byte", 400, 400); img = img.ScaleImage(0.0, 30.0);
    const double offs[3][2] = {{0.0, 0.0}, {150.0, 0.0}, {0.0, 150.0}};
    for (const auto& o : offs) {
        HRegion rect; rect.GenRectangle1(80.0 + o[0], 70.0 + o[1], 119.0 + o[0], 129.0 + o[1]);
        HRegion dot;  dot.GenCircle(70.0 + o[0], 140.0 + o[1], 8.0);
        img = img.PaintRegion(rect, 220.0, "fill").PaintRegion(dot, 220.0, "fill");
    }
    return img;
}
std::unique_ptr<ITool> trained(ToolRegistry& registry, const QString& strDir, ParamSet* pPs) {
    std::unique_ptr<ITool> pTool = loadShapeMatch(registry);
    REQUIRE(pTool);
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    pPs->set("refImage", strRef); pPs->set("modelRoi", roi(60, 60, 140, 160)); pPs->set("trainRequest", 1); pPs->set("minScore", 0.5);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(*pPs, &strErr), strErr.toStdString());
    return pTool;
}
void checkPositions(const Rig& rig, const double exp[3][2]) {
    const QVariantList rows = rig.lst("rows"), cols = rig.lst("cols");
    REQUIRE(rows.size() == 3);
    REQUIRE(cols.size() == 3);
    for (int i = 0; i < 3; ++i) {
        CHECK(rows[i].toDouble() == doctest::Approx(exp[i][0]).epsilon(0.005));   // 0.5 px
        CHECK(cols[i].toDouble() == doctest::Approx(exp[i][1]).epsilon(0.005));
    }
    CHECK(rig.d("row") == doctest::Approx(rows[0].toDouble()));   // 标量 = 列表第 1 个
    CHECK(rig.d("col") == doctest::Approx(cols[0].toDouble()));
}
}
TEST_CASE("形状匹配 多实例: 找到 3 个、三种排序顺序精确、numMatches 截断") {
    ToolRegistry registry;
    const QString strDir = tempDir("multi");
    DirGuard guard{strDir};
    ParamSet ps;
    ps.set("numMatches", 5);
    std::unique_ptr<ITool> pTool = trained(registry, strDir, &ps);
    Rig rig(threeParts());
    QString strErr;
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.n("count") == 3);
    CHECK(rig.lst("scores").size() == 3);
    CHECK(rig.lst("angles").size() == 3);
    ps.set("sortBy", "row");
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    const double byRow[3][2] = {{100.0, 110.0}, {100.0, 260.0}, {250.0, 110.0}};
    checkPositions(rig, byRow);
    ps.set("sortBy", "col");
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    const double byCol[3][2] = {{100.0, 110.0}, {250.0, 110.0}, {100.0, 260.0}};
    checkPositions(rig, byCol);
    ps.set("sortBy", "score");
    ps.set("numMatches", 2);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.n("count") == 2);
    CHECK(rig.lst("rows").size() == 2);
    // 叠加：2 个实例各一组轮廓 + 原点十字 2 条；第 1 个 Ok 色、其余 Info 色
    const QVector<OverlayItem> ov = overlaysFromList(rig.lst("overlay"));
    REQUIRE(ov.size() >= 4);
    CHECK(ov.front().color == OverlayColor::Ok);
    int nInfo = 0; for (const OverlayItem& it : ov) if (it.color == OverlayColor::Info) ++nInfo;
    CHECK(nInfo >= 1);
}
TEST_CASE("形状匹配 个数判定: countMin 决定 ok 与「个数」检查项；countMin=0 不生成该项") {
    ToolRegistry registry;
    const QString strDir = tempDir("count");
    DirGuard guard{strDir};
    ParamSet ps;
    ps.set("numMatches", 5); ps.set("countMin", 3);
    std::unique_ptr<ITool> pTool = trained(registry, strDir, &ps);
    Rig rig(threeParts());
    QString strErr;
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("ok"));
    QVector<CheckItem> items = checkItemsFromList(rig.lst("items"));
    REQUIRE(items.size() == 2);
    CHECK(items[1].strName == "个数");
    CHECK(items[1].dValue == doctest::Approx(3.0));
    CHECK(items[1].bOk);
    ps.set("countMin", 4);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("ok"));
    items = checkItemsFromList(rig.lst("items"));
    REQUIRE(items.size() == 2);
    CHECK_FALSE(items[1].bOk);
    ps.set("countMin", 0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("ok"));
    CHECK(checkItemsFromList(rig.lst("items")).size() == 1);
    // 未找到 + countMin=0 仍然 ok=false（「未找到 = 不通过」的旧契约）
    HImage blank; blank.GenImageConst("byte", 200, 200);
    rig.setImage(blank);
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK_FALSE(rig.b("ok"));
    CHECK(rig.n("count") == 0);
    CHECK(std::isnan(rig.d("row")));
    CHECK(rig.lst("rows").isEmpty());
}
TEST_CASE("形状匹配 超时: timeoutMs=1 大图 → 状态 Ok、found=false、文案含「超时」") {
    ToolRegistry registry;
    const QString strDir = tempDir("timeout");
    DirGuard guard{strDir};
    ParamSet ps;
    // 20260907 ZJH 任务偏差（brief 字面代码 vs 「Facts you need」注记二选一时，以后者为准）：trained() 内部在拷贝
    // 调用方 ParamSet 之后会强制把 minScore 覆写成 0.5（供训练期用的默认分数门槛），若像 brief 字面代码那样在调用
    // trained() 之前就把 minScore/greediness/timeoutMs 塞进 ps，trained() 返回时 minScore 早被打回 0.5——Task 1
    // 验证过的「timeoutMs=1、minScore=0.1、greediness=0」这一组在 3000×3000 空白图上触发 HALCON #9400 的组合就凑不齐
    // 了（0.5 的分数门槛会让搜索提前剪枝，够不到超时）。改成先 trained() 拿到默认模型，再把这三个查找期键重新 set
    // 一遍并单独 applyParams 一次——timeoutMs/minScore/greediness 都是查找期键，不会触发重训（见 applyParams 里
    // bBuildInputsChanged 只看 refImage/modelRoi 等建模输入，不含这三个）
    std::unique_ptr<ITool> pTool = trained(registry, strDir, &ps);
    ps.set("timeoutMs", 1); ps.set("minScore", 0.1); ps.set("greediness", 0.0);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    HImage big; big.GenImageConst("byte", 3000, 3000); big = big.ScaleImage(0.0, 30.0);
    Rig rig(big);
    CHECK(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.ctx.strError.contains("超时"));
    ps.set("timeoutMs", 0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    rig.setImage(synthPart());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
}
