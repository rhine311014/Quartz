// 20260904 ZJH 浓淡检测：均匀底 100 上一个亮斑 200。纯背景 ROI → 均值 100、标准差 0、极差 0；
// 覆盖亮斑的 ROI → 均值升高、极差 100；统计量切换；随基准系平移；出图判 NG；无输入图 BadInput；load(save()) 恒等
// 20260905 ZJH 追加覆盖（继承任务 1 斑点三轮评审定下的标准，不重蹈只验 rect1 的缺口）：circle 与 rect2
// 也真的调过 run()；基准系带旋转的用例（斑点那条是全项目第一条，这是第二条）；切形状不冲掉另一形状
// 已调好的框（C4 明确要求要有回归用例守住）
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
std::unique_ptr<ITool> loadGray(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("Gray"));
}
// 20260904 ZJH 底 100、半径 20 的亮斑 200：左上角 40x40 纯背景，中心区域含斑。
// 两个 ROI 就能把「统计量确实是按 ROI 内像素算的」验死，不依赖浮点巧合
HImage grayImage(double dOffRow, double dOffCol) {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 100.0);
    HRegion spot; spot.GenCircle(100.0 + dOffRow, 100.0 + dOffCol, 20.0);
    return img.PaintRegion(spot, 200.0, "fill");
}
}
TEST_CASE("浓淡检测: 均值/标准差/极差、统计量切换、随基准系平移、出图判 NG、无输入图 BadInput、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadGray(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "Gray");
    CHECK(pTool->category() == "检测");
    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 10.0}, {"c1", 10.0}, {"r2", 50.0}, {"c2", 50.0}});   // 纯背景
    ps.set("statistic", QStringLiteral("mean"));
    ps.set("valueMin", 99.0); ps.set("valueMax", 101.0);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    table.setImage("图像源", "image", grayImage(0.0, 0.0));
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "浓淡";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("浓淡.mean")[0].toDouble() == doctest::Approx(100.0).epsilon(0.001));
    CHECK(table.scalar("浓淡.deviation")[0].toDouble() == doctest::Approx(0.0).scale(1.0));
    CHECK(table.scalar("浓淡.range")[0].toDouble() == doctest::Approx(0.0).scale(1.0));
    CHECK(table.scalar("浓淡.value")[0].toDouble() == doctest::Approx(100.0).epsilon(0.001));
    CHECK(table.scalar("浓淡.ok")[0].toBool());
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("浓淡.items"));
    REQUIRE(items.size() == 1);
    CHECK(items[0].bOk);
    // 20260905 ZJH 三种形状都要真的调用 run()（不能只验 rect1，斑点评审 Important 2 点名过的缺口）：
    // circle 覆盖纯背景，验证与 rect1 的背景读数一致；rect2 覆盖亮斑，验证极差确实是 100——
    // 同一批像素换个框法，统计量应当一致
    ps.set("shape", QStringLiteral("circle"));
    ps.set("roiCircle", QVariantMap{{"row", 30.0}, {"col", 30.0}, {"radius", 15.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("浓淡.mean")[0].toDouble() == doctest::Approx(100.0).epsilon(0.001));
    CHECK(table.scalar("浓淡.ok")[0].toBool());
    ps.set("shape", QStringLiteral("rect2"));
    ps.set("roiRect2", QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 40.0}, {"len2", 40.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("浓淡.range")[0].toDouble() == doctest::Approx(100.0).epsilon(0.001));
    CHECK(table.scalar("浓淡.mean")[0].toDouble() > 100.0);
    // 20260905 ZJH 复位回 rect1：roiRect1 一直没被覆盖过，仍是测试开头设的 (10,10,50,50)
    ps.set("shape", QStringLiteral("rect1"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    // 20260904 ZJH ROI 挪到覆盖亮斑：均值必然高于 100，极差正好 100（200-100）
    ps.set("roiRect1", QVariantMap{{"r1", 80.0}, {"c1", 80.0}, {"r2", 120.0}, {"c2", 120.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("浓淡.mean")[0].toDouble() > 100.0);
    CHECK(table.scalar("浓淡.range")[0].toDouble() == doctest::Approx(100.0).epsilon(0.001));
    CHECK_FALSE(table.scalar("浓淡.ok")[0].toBool());          // 均值已超出 [99,101]
    // 20260904 ZJH 统计量切到极差：value 应等于 range 而不是 mean
    ps.set("statistic", QStringLiteral("range"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("浓淡.value")[0].toDouble() == doctest::Approx(100.0).epsilon(0.001));
    CHECK(table.scalar("浓淡.ok")[0].toBool());
    // 20260904 ZJH 基准系平移 (+20,+15)：亮斑与 ROI 同步移动，均值应与平移前一致
    ps.set("statistic", QStringLiteral("mean")); ps.set("valueMin", -1e9); ps.set("valueMax", 1e9);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    const double dBefore = table.scalar("浓淡.mean")[0].toDouble();
    table.setImage("图像源", "image", grayImage(20.0, 15.0));
    ctx.hoBase.HomMat2dIdentity();
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(20.0, 15.0);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("浓淡.mean")[0].toDouble() == doctest::Approx(dBefore).epsilon(0.02));
    // 20260904 ZJH ROI 被推出图外：业务 NG（状态仍 Ok）、数值 NaN、ROI 框照画
    ctx.hoBase.HomMat2dIdentity();
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(9000.0, 9000.0);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("浓淡.value")[0].toDouble()));
    CHECK_FALSE(table.scalar("浓淡.ok")[0].toBool());
    CHECK(overlaysFromList(table.scalar("浓淡.overlay")).size() >= 1);
    // 20260904 ZJH 无输入图：BadInput 且 strError 指名缺哪个键
    ResultTable empty;
    RunContext rc2; rc2.pTable = &empty;
    ToolContext ctx2(rc2); ctx2.strNode = "浓淡";
    CHECK(pTool->run(ctx2) == ToolStatus::BadInput);
    CHECK(ctx2.strError.contains("图像源.image"));
    // 20260905 ZJH 基准系带旋转（全项目第二条，第一条见 TestBlob.cpp 修复轮 3）：placeRoi() 是从 Task 1
    // 逐字照抄来的，同一份代码手抄进新文件最怕的就是抄漏一个符号——这条用例专门守住 p.dPhi += rotationOf(hoBase)
    // 这一行。ROI 中心取旋转轴心 (100,100)（AffineTransPoint2d 后中心不动，受考验的只有方向），
    // 用窄长 rect2（phi=0 时沿列轴指向 nominal (100,160)）去够一个「实际画在旋转后位置」的亮斑：
    // 亮斑的真实像素位置与 ROI 的实际方向都由同一个 hoRot 算出来，不依赖我手推三角函数——只要
    // rotationOf()/AffineTransPoint2d 内部自洽，方向符号一旦抄错，旋转后 ROI 会指向完全相反的方位，
    // 亮斑与窄框错开（弧偏移 ≈60·sin60°≈52，远大于半宽+半径 25+20=45），均值会掉回纯背景的 100
    const double dTheta = std::acos(-1.0) / 6.0;   // 30°，非对称角度
    HHomMat2D hoRot; hoRot.HomMat2dIdentity();
    hoRot = hoRot.HomMat2dRotate(dTheta, 100.0, 100.0);
    double dColRotSpot = 0.0;
    const double dRowRotSpot = hoRot.AffineTransPoint2d(100.0, 160.0, &dColRotSpot);
    HImage imgRot; imgRot.GenImageConst("byte", 200, 200); imgRot = imgRot.ScaleImage(0.0, 100.0);
    HRegion regRotSpot; regRotSpot.GenCircle(dRowRotSpot, dColRotSpot, 20.0);
    table.setImage("图像源", "image", imgRot.PaintRegion(regRotSpot, 200.0, "fill"));
    ps.set("shape", QStringLiteral("rect2"));
    ps.set("roiRect2", QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 65.0}, {"len2", 25.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    ctx.hoBase = hoRot;
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    // 20260905 ZJH 实测均值≈113.2（HALCON 离散化下的窄条与圆的实际重叠比预估保守，量出来再定阈值，
    // 不是手推面积拍脑袋）：110 comfortably 低于实测值、又远高于「方向反了/没重叠」时的纯背景基线 100，
    // 阈值本身就是这条用例要验的东西——旋转符号一旦写反，这里会掉回 ~100 而不是保持在 110 以上
    CHECK(table.scalar("浓淡.mean")[0].toDouble() > 110.0);
    // 20260905 ZJH 修复轮 1 回归（BlobParams.h 头注记录的教训，C4 明确要求「这条要有回归用例守住」）：
    // 切形状不该冲掉另一个形状已经调好的框。rect2 中心调到 A(300,400) 存一次；切到 circle 圆心调到
    // B(55,66) 存一次；再切回 rect2（roiRect2 仍传 A，模拟界面回显的还是用户自己调过的框而非重新输入）
    // 存第三次——单次 load(save()) 恒等测不出这个 bug，因为它全程只用一个 shape，问题只在「切走再切回」时才会现形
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
    std::unique_ptr<ITool> pOther = registry.create("Gray");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}
