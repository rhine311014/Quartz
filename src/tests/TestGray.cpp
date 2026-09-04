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
    // 这一行。ROI 中心取旋转轴心 (100,100)（AffineTransPoint2d 后中心不动，受考验的只有方向）。
    // 20260905 ZJH 修复轮 1（评审 Important）：判据从「均值 > 经验阈值 110」改成解析预测的 min/max/range。
    // 原判据不是没有区分力（评审独立复核过：正确时圆与 ROI 重叠≈66%、均值≈112.7，与实测 113.2 吻合；
    // 符号翻转时角度误差 2×30°=60°、垂直偏移 60·sin60°≈51.96>半宽 25+半径 20=45，零重叠、均值恰为
    // 背景 100），问题是阈值 110 本身是跑出来再拍的经验常数，离下界 100 只有 10、离实测上界 113.2 只有
    // 3.2，余量不对称。评审建议改成解析预测值，并给了方向：把正确值推到 150+、缺口做到 ≥40。
    // 20260905 ZJH 但对「ROI 中心=旋转轴心、窄长臂伸向偏心目标」这类能测出 phi 符号的几何，「均值≥150」
    // 与「符号翻转时零重叠」两个目标在数学上互斥，不是没试对参数：均值高需要圆几乎撑满 ROI（面积比大），
    // 但 ROI 中心钉死在旋转轴心、目标在距轴心 d 处，容纳整个圆需要 len1≥d+r、len2≥r，臂越短面积比才能越
    // 高；而符号翻转时要保证零重叠，需要 d·sin(2θ)>len2+r，臂越短这条越难满足。两者对 d 的要求方向相反。
    // 求解这对约束的最优解（θ 取最优的 45°、安全余量取到 0 的极限）：len1=len2=r 时 ratio=πr/(4·(d+r))
    // 在 d=2r 时最大，algebraic 上限是 mean=100+100·π/12≈126.18——连 40 的缺口都做不到，更别说 150；
    // 该数值上限已用穷举脚本核验（θ∈[1°,89°]、安全余量 M∈[1.0,1.3]，全局最大值 126.18，θ=45°、M=1.0 处取得）。
    // 20260905 ZJH 换成 min/max/range 后这个矛盾直接消失：这三个统计量只反映「ROI 内出现过哪些像素值」，
    // 不看「多大比例」——只要 ROI 沾到亮斑哪怕一个像素，max 就精确是 200、range 精确是 100，不依赖重叠
    // 面积多少；符号翻转、零重叠时 min=max=100、range=0，差距是精确的 100 点，远超 40，也不需要解一个
    // 「圆被矩形斜切」的面积公式，比均值路线更简单也更强健。
    // 20260905 ZJH 「正确时命中」是一条可逐行验算的不等式，不是面积比：ROI 的 nominal 参数是
    // row=100,col=100,phi=0,len1=65,len2=25，亮斑的 nominal 位置是 (100,160)——在 ROI 自身局部坐标系里
    // （phi=0 时 Length1 沿列、Length2 沿行，见 C4），亮斑中心的局部坐标就是（沿轴 160-100=60，垂直
    // 100-100=0）。hoRot 是刚体变换（只有旋转，无缩放无斜切），刚体变换保持任意两点的相对位置关系不变；
    // 只要 placeRoi() 对 ROI 方向与亮斑实际位置用的是同一个 hoRot（亮斑位置用
    // hoRot.AffineTransPoint2d(100,160,...) 算，ROI 方向靠 p.dPhi += rotationOf(hoRot) 累加），亮斑相对
    // ROI 局部坐标系的位置就必然还是 (60,0)——与 theta 取值无关。60<65=len1 且 0<25=len2，亮斑圆心严格
    // 落在矩形内部；ROI 面积 4·65·25=6500 远大于圆面积 π·20²≈1257，矩形里必然还剩大片纯背景像素——
    // 所以 min=100、max=200、range=100 是解析推出来的，不是量出来再抄的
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
    // 20260905 ZJH 三条都是解析预测值（推导见上），epsilon 只吸收 HALCON 栅格化的边界像素归属误差——
    // min/max/range 是精确离散值 100/200，不是面积加权平均，理论上应当分毫不差，0.001 纯粹是浮点安全网
    CHECK(table.scalar("浓淡.min")[0].toDouble() == doctest::Approx(100.0).epsilon(0.001));
    CHECK(table.scalar("浓淡.max")[0].toDouble() == doctest::Approx(200.0).epsilon(0.001));
    CHECK(table.scalar("浓淡.range")[0].toDouble() == doctest::Approx(100.0).epsilon(0.001));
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
