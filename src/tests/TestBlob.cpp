// 20260904 ZJH 斑点：合成三个实心圆 → 个数 3、总面积≈3πr²；面积筛选剔掉小斑；随基准系平移；
// ROI 出图判业务 NG；无输入图 BadInput；load(save()) 恒等
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>
using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;
namespace {
std::unique_ptr<ITool> loadBlob(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("Blob"));
}
// 20260904 ZJH 亮底（200）上挖三个暗斑（20）：两个半径 10、一个半径 3。
// 面积下限设在两者之间就能验证筛选确实生效，而不是「碰巧数对了」
HImage blobImage(double dOffRow, double dOffCol) {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 200.0);
    HRegion a, b, c;
    a.GenCircle(80.0 + dOffRow, 80.0 + dOffCol, 10.0);
    b.GenCircle(120.0 + dOffRow, 120.0 + dOffCol, 10.0);
    c.GenCircle(100.0 + dOffRow, 100.0 + dOffCol, 3.0);
    return img.PaintRegion(a.Union2(b).Union2(c), 20.0, "fill");
}
}
TEST_CASE("斑点: 计数与总面积、面积筛选、随基准系平移、出图判 NG、无输入图 BadInput、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBlob(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "Blob");
    CHECK(pTool->category() == "检测");
    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 40.0}, {"c1", 40.0}, {"r2", 160.0}, {"c2", 160.0}});
    ps.set("grayMin", 0.0); ps.set("grayMax", 128.0);
    ps.set("areaMin", 50.0);                      // 半径 3 的斑面积≈28，被这条剔掉
    ps.set("countMin", 2.0); ps.set("countMax", 2.0);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    table.setImage("图像源", "image", blobImage(0.0, 0.0));
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "斑点";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("斑点.count")[0].toDouble() == doctest::Approx(2.0));
    // 20260904 ZJH 两个半径 10 的圆：面积≈2×π×100≈628。离散化误差给 5% 余量
    CHECK(table.scalar("斑点.areaSum")[0].toDouble() == doctest::Approx(628.0).epsilon(0.05));
    CHECK(table.scalar("斑点.ok")[0].toBool());
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("斑点.items"));
    REQUIRE(items.size() == 2);
    CHECK(items[0].strName == "个数");
    CHECK(items[1].strName == "总面积");
    // 20260904 ZJH 放开面积下限，半径 3 的小斑回来 → 个数 3，撞上限 2 判不合格
    ps.set("areaMin", 10.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("斑点.count")[0].toDouble() == doctest::Approx(3.0));
    CHECK_FALSE(table.scalar("斑点.ok")[0].toBool());
    // 20260904 ZJH 基准系平移 (+20,+15)：斑点跟着移，ROI 也跟着移，计数应回到平移前的结果
    ps.set("areaMin", 50.0); ps.set("countMax", 2.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    table.setImage("图像源", "image", blobImage(20.0, 15.0));
    ctx.hoBase.HomMat2dIdentity();
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(20.0, 15.0);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("斑点.count")[0].toDouble() == doctest::Approx(2.0));
    CHECK(table.scalar("斑点.ok")[0].toBool());
    // 20260904 ZJH ROI 被推出图外：业务 NG（状态仍是 Ok），数值 NaN，但 ROI 框照画
    ctx.hoBase.HomMat2dIdentity();
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(9000.0, 9000.0);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("斑点.areaSum")[0].toDouble()));
    CHECK_FALSE(table.scalar("斑点.ok")[0].toBool());
    CHECK(overlaysFromList(table.scalar("斑点.overlay")).size() >= 1);
    // 20260904 ZJH 无输入图：BadInput 且 strError 指名缺哪个键
    ResultTable empty;
    RunContext rc2; rc2.pTable = &empty;
    ToolContext ctx2(rc2); ctx2.strNode = "斑点";
    CHECK(pTool->run(ctx2) == ToolStatus::BadInput);
    CHECK(ctx2.strError.contains("图像源.image"));
    // 20260904 ZJH 修复轮 1 回归：切形状不该冲掉另一个形状已经调好的框（BlobParams.h 头注记录的教训——
    // ShapeRoi 原来让 rect2 与 circle 共用一对 dRow/dCol，toJson() 写 roiRect2 与 roiCircle 时读的是
    // 同一份字段，后写的把先写的冲掉）。rect2 中心调到 A(300,400) 存一次；切到 circle 圆心调到 B(55,66) 存一次；
    // 再切回 rect2（roiRect2 仍传 A，模拟界面回显的还是用户自己调过的框而非重新输入）存第三次——
    // 单次 load(save()) 恒等测不出这个 bug，因为它全程只用一个 shape，问题只在「切走再切回」时才会现形
    ps.set("shape", QStringLiteral("rect2"));
    ps.set("roiRect2", QVariantMap{{"row", 300.0}, {"col", 400.0}, {"phi", 0.0}, {"len1", 40.0}, {"len2", 40.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    ps.set("shape", QStringLiteral("circle"));
    ps.set("roiCircle", QVariantMap{{"row", 55.0}, {"col", 66.0}, {"radius", 40.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    ps.set("shape", QStringLiteral("rect2"));
    ps.set("roiRect2", QVariantMap{{"row", 300.0}, {"col", 400.0}, {"phi", 0.0}, {"len1", 40.0}, {"len2", 40.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject oShapeSwitch; pTool->save(oShapeSwitch);
    const QJsonObject oSavedRect2 = oShapeSwitch.value(QStringLiteral("roiRect2")).toObject();
    const QJsonObject oSavedCircle = oShapeSwitch.value(QStringLiteral("roiCircle")).toObject();
    CHECK(oSavedRect2.value(QStringLiteral("row")).toDouble() == doctest::Approx(300.0));
    CHECK(oSavedRect2.value(QStringLiteral("col")).toDouble() == doctest::Approx(400.0));
    CHECK(oSavedCircle.value(QStringLiteral("row")).toDouble() == doctest::Approx(55.0));
    CHECK(oSavedCircle.value(QStringLiteral("col")).toDouble() == doctest::Approx(66.0));
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("Blob");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}
