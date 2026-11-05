// 20260904 ZJH 浓淡检测：均匀底 100 上一个亮斑 200。纯背景 ROI → 均值 100、标准差 0、极差 0；
// 覆盖亮斑的 ROI → 均值升高、极差 100；统计量切换；随基准系平移；出图判 NG；无输入图 BadInput；load(save()) 恒等
// 20260905 ZJH 追加覆盖（继承任务 1 斑点三轮评审定下的标准，不重蹈只验 rect1 的缺口）：circle 与 rect2
// 也真的调过 run()；基准系带旋转的用例（斑点那条是全项目第一条，这是第二条）；切形状不冲掉另一形状
// 已调好的框（C4 明确要求要有回归用例守住）
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "BaseTransform.h"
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
    // 20260905 ZJH 基准系带旋转（全项目第二条，第一条见 TestBlob.cpp 修复轮 3）：placeRoi() 从 Task 1
    // 逐字照抄，这条用例专门守住 p.dPhi += abi::rotationOfBase(hoBase) 的符号；ROI 中心取旋转轴心 (100,100)。
    // 20260909 ZJH T2 P1 修复轮 1：ROI 中心与亮斑都经 transformBasePoint（像素口径）这同一个仿射映射。
    // 像素口径下旋转中心并非不动点（映射是 M·(p+0.5)−0.5，30° 时整体挪约 0.37 px），但两者挪的是同一个量，
    // 亮斑相对 ROI 的位置分毫不差，故下面那段「局部坐标恒为 (60,0)」的推导依旧成立，受考验的仍只有方向
    // 20260905 ZJH 判据用 min/max/range（精确离散值 200/100 对 100/100，差距精确 100 点，免疫栅格化）
    // 而非 mean：mean 路线并非做不到更大缺口（修复轮 2：反例 r=20/d=26/len1=46/len2=3 时 mean≈143，
    // 见 DEVLOG），只是期望值要靠圆缺面积闭式解才算得出，断言里没人愿意验算，权衡后选离散值。
    // 20260905 ZJH 正确时必命中：ROI nominal 参数 row=100,col=100,phi=0,len1=65,len2=25，亮斑 nominal
    // 位置 (100,160)，其 ROI 局部坐标（phi=0 时 Length1 沿列）是 (60,0)。hoRot 是刚体变换保持相对
    // 位置不变，ROI 方向与亮斑位置用同一个 hoRot 算，故亮斑局部坐标恒为 (60,0)，与 theta 无关：
    // 60<65=len1 且 0<25=len2 → 圆心落在矩形内 → max=200；ROI 面积 6500≫圆面积 1257 → 必剩背景 →
    // min=100。翻转时角度误差 2×30°=60°，垂直偏移 60·sin60°≈51.96>半宽+半径 25+20=45，圆落在 ROI
    // 宽度带外 → min=max=100、range=0。
    const double dTheta = std::acos(-1.0) / 6.0;   // 30°，非对称角度
    HHomMat2D hoRot; hoRot.HomMat2dIdentity();
    hoRot = hoRot.HomMat2dRotate(dTheta, 100.0, 100.0);
    const BasePoint ptRotSpot = transformBasePoint(hoRot, 100.0, 160.0);
    const double dRowRotSpot = ptRotSpot.dRow, dColRotSpot = ptRotSpot.dCol;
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

// 20260913 ZJH M6c Task 8：直方图与熵（A-24）。
// 直方图用**二值合成图**判：只有两个非零桶，桶高精确等于各自的像素数——
// 这种判据不给浮点容差留余地，接错了图或算错了区域立刻就露。
// 开关缺省**关**，与卡尺的幅值曲线同一条理由：每帧 256 个数，产线运行时没人看，
// 开着白占结果表与显示包的带宽；调参时打开。熵**恒算**（一个数，代价可忽略）。
// 20260929 ZJH 16 位图（先红后绿）：entropy_gray 只收 byte（文档），16 位图原来整节点 Failed（HALCON #9001；例图 smd 就是 16 位）。
// 现在均值 / 标准差 / 极值照原图的 16 位数算（判定上下限按它填）；熵与直方图按「最小..最大拉到 0..255」的 8 位副本算——
// 与 gray_histo 对非 byte 图的做法同一个映射，两者口径一致
TEST_CASE("浓淡 16 位图: 统计量照 16 位的数；熵与直方图按最小..最大拉到 8 位，不再 Failed") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadGray(registry);
    REQUIRE(pTool);
    QString strErr;
    // 同「直方图与熵」那条的几何：ROI 100x100，里面 2500 px 是 3000、7500 px 是 1000（16 位的数）
    HImage img;
    img.GenImageConst("uint2", 200, 200);
    img = img.ScaleImage(1.0, 1000.0);
    HRegion sq;
    sq.GenRectangle1(50.0, 50.0, 99.0, 99.0);
    img = img.PaintRegion(sq, 3000.0, "fill");
    ResultTable table;
    table.setImage("图像源", "image", img);
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = "浓淡";
    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 50.0}, {"c1", 50.0}, {"r2", 149.0}, {"c2", 149.0}});
    ps.set("statistic", QStringLiteral("mean"));
    ps.set("valueMin", -1e9);
    ps.set("valueMax", 1e9);
    ps.set("outputHistogram", true);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE_MESSAGE(pTool->run(ctx) == ToolStatus::Ok, ctx.strError.toStdString());   // 缺陷时 Failed
    CHECK(table.scalar("浓淡.mean")[0].toDouble() == doctest::Approx(1500.0).epsilon(0.001));   // 0.75*1000 + 0.25*3000
    CHECK(table.scalar("浓淡.min")[0].toDouble() == doctest::Approx(1000.0));
    CHECK(table.scalar("浓淡.max")[0].toDouble() == doctest::Approx(3000.0));
    CHECK(table.scalar("浓淡.range")[0].toDouble() == doctest::Approx(2000.0));
    REQUIRE(table.scalar("浓淡.entropy").size() == 1);
    CHECK(table.scalar("浓淡.entropy")[0].toDouble() == doctest::Approx(0.8113).epsilon(0.01));   // 两个灰度、占比 0.75 / 0.25
    const QVariantList lstHisto = table.scalar("浓淡.histogram");
    REQUIRE(lstHisto.size() == 256);
    CHECK(lstHisto[0].toDouble() == doctest::Approx(7500.0));     // 1000 → 0
    CHECK(lstHisto[255].toDouble() == doctest::Approx(2500.0));   // 3000 → 255
    CHECK(table.scalar("浓淡.ok")[0].toBool());
}

TEST_CASE("浓淡: 直方图与熵——开关缺省关，打开后桶高精确可算") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadGray(registry);
    REQUIRE(pTool);
    QString strErr;
    // ROI 取 (50,50)-(149,149) = 100x100 = 10000 px。
    // 里面放一块 (50,50)-(99,99) 的 50x50 = 2500 px 亮方（灰 200），其余 7500 px 是底色 50。
    // 两个灰度、占比 0.25 / 0.75
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 50.0);
    HRegion sq; sq.GenRectangle1(50.0, 50.0, 99.0, 99.0);
    img = img.PaintRegion(sq, 200.0, "fill");
    ResultTable table;
    table.setImage("图像源", "image", img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "浓淡";

    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 50.0}, {"c1", 50.0}, {"r2", 149.0}, {"c2", 149.0}});
    ps.set("statistic", QStringLiteral("mean"));
    ps.set("valueMin", -1e9); ps.set("valueMax", 1e9);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);

    // 缺省：直方图为空表（开关没开）
    CHECK(table.scalar("浓淡.histogram").isEmpty());
    // 熵恒算。两个灰度、占比 0.75 / 0.25 => H = -0.75*log2(0.75) - 0.25*log2(0.25) = 0.8113
    // 20260913 ZJH 先判长度再按下标取，**必须用 REQUIRE**：Debug 版 Qt 容器越界是 Q_ASSERT，
    // 在 Windows 上是模态对话框，CHECK 不中断会让整个测试进程静默挂死十几分钟
    REQUIRE(table.scalar("浓淡.entropy").size() == 1);
    CHECK(table.scalar("浓淡.entropy")[0].toDouble() == doctest::Approx(0.8113).epsilon(0.01));
    // 均值也顺手对一下，确认 ROI 框对了：0.75*50 + 0.25*200 = 87.5
    CHECK(table.scalar("浓淡.mean")[0].toDouble() == doctest::Approx(87.5).epsilon(0.001));

    // 打开开关：长度 256，第 50 桶 = 7500、第 200 桶 = 2500，其余全 0
    ps.set("outputHistogram", true);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    const QVariantList lstHisto = table.scalar("浓淡.histogram");
    REQUIRE(lstHisto.size() == 256);
    CHECK(lstHisto[50].toDouble() == doctest::Approx(7500.0));
    CHECK(lstHisto[200].toDouble() == doctest::Approx(2500.0));
    CHECK(lstHisto[100].toDouble() == doctest::Approx(0.0));
    CHECK(lstHisto[0].toDouble() == doctest::Approx(0.0));

    // 判定**不受影响**：熵与直方图是调参辅助不是判据，检查项条数不变
    CHECK(checkItemsFromList(table.scalar("浓淡.items")).size() == 1);

    // ROI 出图时：直方图与熵都停在「没量到」的样子，不留上一帧的值
    ps.set("roiRect1", QVariantMap{{"r1", 500.0}, {"c1", 500.0}, {"r2", 600.0}, {"c2", 600.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("浓淡.histogram").isEmpty());
    REQUIRE(table.scalar("浓淡.entropy").size() == 1);
    CHECK(std::isnan(table.scalar("浓淡.entropy")[0].toDouble()));

    // JSON 往返
    QJsonObject o; pTool->save(o);
    CHECK(o.value("outputHistogram").toBool());
}

// 20261029 ZJH 审核 P3b2（P3b1 报的相邻问题；主控裁定口径）：多通道 8 位彩图。修前 intensity / min_max_gray / entropy_gray / gray_histo
// 都只看第 1 通道——均值、标准差、极差、熵、直方图全是红通道的，绿 / 蓝上的浓淡一概看不见。裁定照二值化的做法：多通道先 Rgb1ToGray
// 转成亮度灰度图再统计（不拒收：现场彩色相机直连本节点时升级后不至于整站停判）。钉住：彩图的每个读数 = 同一张图先转灰度再进节点的读数
TEST_CASE("浓淡 P3b2: 多通道彩图先转亮度灰度再统计——读数与同图的灰度版逐项一致") {
    ToolRegistry registry;                                                     // 20261029 ZJH 本用例独占的注册表
    std::unique_ptr<ITool> pTool = loadGray(registry);                         // 20261029 ZJH 被测实例
    REQUIRE(pTool);
    QString strErr;                                                            // 20261029 ZJH applyParams 的拒绝原因
    ParamSet ps;                                                               // 20261029 ZJH ROI 罩住亮斑一角（底与斑混着：标准差 / 极差非零）
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 80.0}, {"c1", 80.0}, {"r2", 120.0}, {"c2", 120.0}});
    ps.set("statistic", QStringLiteral("deviation"));
    ps.set("valueMin", -1e9); ps.set("valueMax", 1e9);
    ps.set("outputHistogram", true);                                           // 20261029 ZJH 直方图也比
    REQUIRE(pTool->applyParams(ps, &strErr));
    // 20261029 ZJH 三通道 8 位：R = 底 100 带亮斑 200（与单通道用例同一张），G 恒 30、B 恒 220
    const HImage imgR = grayImage(0.0, 0.0);                                   // 20261029 ZJH 红：底 100、亮斑 200
    HImage imgG; imgG.GenImageConst("byte", 200, 200); imgG = imgG.ScaleImage(0.0, 30.0);    // 20261029 ZJH 绿：恒 30
    HImage imgB; imgB.GenImageConst("byte", 200, 200); imgB = imgB.ScaleImage(0.0, 220.0);   // 20261029 ZJH 蓝：恒 220
    const HImage imgRgb = imgR.Compose3(imgG, imgB);                           // 20261029 ZJH 合成三通道
    const HImage imgGray = imgRgb.Rgb1ToGray();                                // 20261029 ZJH 期望口径：同一张图的亮度灰度版
    // 20261029 ZJH 跑一张图、把读数收进结果表
    auto fnRun = [&pTool](const HImage& img, ResultTable* pTable) {
        pTable->setImage("图像源", "image", img);                              // 20261029 ZJH 输入图
        RunContext rc; rc.pTable = pTable;
        ToolContext ctx(rc); ctx.strNode = "浓淡";
        const ToolStatus st = pTool->run(ctx);                                 // 20261029 ZJH 跑一帧
        INFO(ctx.strError.toStdString());                                      // 20261029 ZJH 失败时带上报文
        CHECK(st == ToolStatus::Ok);                                           // 20261029 ZJH 彩图也照常出数（不拒收）
    };
    ResultTable tGray; fnRun(imgGray, &tGray);                                 // 20261029 ZJH 灰度版：期望值
    ResultTable tRgb; fnRun(imgRgb, &tRgb);                                    // 20261029 ZJH 彩图：被测
    // 20261029 ZJH 逐个标量比（先判长度再取下标：Debug 版 Qt 越界会弹框挂住）
    for (const char* szKey : {"mean", "deviation", "min", "max", "range", "entropy", "value"}) {
        const QString strKey = QStringLiteral("浓淡.") + QLatin1String(szKey);   // 20261029 ZJH 结果键
        REQUIRE(tGray.scalar(strKey).size() == 1);
        REQUIRE(tRgb.scalar(strKey).size() == 1);
        const double dGray = tGray.scalar(strKey)[0].toDouble();               // 20261029 ZJH 灰度版读数
        const double dRgb = tRgb.scalar(strKey)[0].toDouble();                 // 20261029 ZJH 彩图读数
        INFO("读数 " << std::string(szKey) << "：彩图 " << dRgb << "，灰度版 " << dGray);   // 20261029 ZJH 转 std::string（doctest 把 const char* 变量打成地址）
        CHECK(dRgb == doctest::Approx(dGray).epsilon(1e-9));                   // 20261029 ZJH 彩图读数 = 灰度版读数（修前是红通道的）
    }
    CHECK(tGray.scalar("浓淡.deviation")[0].toDouble() > 1.0);                 // 20261029 ZJH 前提：ROI 里底与斑混着，不是平的
    CHECK(tRgb.scalar("浓淡.histogram") == tGray.scalar("浓淡.histogram"));    // 20261029 ZJH 直方图逐桶一致
}
