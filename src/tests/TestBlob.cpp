// 20260904 ZJH 斑点：合成三个实心圆 → 个数 3、总面积≈3πr²；面积筛选剔掉小斑；随基准系平移；
// ROI 出图判业务 NG；无输入图 BadInput；load(save()) 恒等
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
    // 20260904 ZJH 修复轮 2（评审 Important 2）：circle 与 rect2 的检测路径此前从未被 run() 断言覆盖过，
    // 只在修复轮 1 的持久化回归里出现过 shape 名字，从没验证过实际检测。circle ROI：圆心 (100,100)、
    // 半径 50，覆盖两个大斑（(80,80)/(120,120)，各半径 10，距圆心 28.28+10=38.28<50，留有余量）；
    // 断言个数与总面积与 rect1 那次一致——同样的斑、换个框法，结果应当相同
    ps.set("shape", QStringLiteral("circle"));
    ps.set("roiCircle", QVariantMap{{"row", 100.0}, {"col", 100.0}, {"radius", 50.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("斑点.count")[0].toDouble() == doctest::Approx(2.0));
    CHECK(table.scalar("斑点.areaSum")[0].toDouble() == doctest::Approx(628.0).epsilon(0.05));
    // 20260904 ZJH rect2 且 phi≠0：专门验 GenRectangle2 的 phi 符号有没有写反。中心 (100,100)，
    // len1=45（长轴）/len2=15（短轴），phi=-π/4——两个大斑的连线正好落在这条对角线上，phi 符号一旦搞反，
    // 长轴会转到垂直方向，两个斑一个都框不住（count 会是 0 而不是 2）。这个符号已经用一次性诊断程序实测
    // 过（HRegion::TestRegionPoint + GenRectangle2 直接验证：phi=+π/4 两个斑都框不住，phi=-π/4 两个斑
    // 整盘都在框内，不是手推三角函数猜的）
    const double dPhi = -std::acos(-1.0) / 4.0;
    ps.set("shape", QStringLiteral("rect2"));
    ps.set("roiRect2", QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", dPhi}, {"len1", 45.0}, {"len2", 15.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("斑点.count")[0].toDouble() == doctest::Approx(2.0));
    // 20260904 ZJH 修复轮 2（评审 Minor 3）：面积筛选把所有斑都滤掉时，count/areaSum 都是「零个斑」的
    // 合法读数（0），但 areaMax 是「未定义」，必须是 NaN——不能留在循环前初始化的 0 上，否则现场会把它
    // 误读成「最大斑面积恰好是 0」。areaMin 设成 1e6（单个大斑面积≈314，远小于 1e6），全部斑被滤掉
    ps.set("areaMin", 1e6);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("斑点.count")[0].toDouble() == doctest::Approx(0.0));
    CHECK(table.scalar("斑点.areaSum")[0].toDouble() == doctest::Approx(0.0));
    CHECK(std::isnan(table.scalar("斑点.areaMax")[0].toDouble()));
    // 20260904 ZJH 复位回 rect1/areaMin=50：后续几段沿用最初的形状与筛选阈值，roiRect1 一直没被覆盖
    // 过，仍是测试开头设的 (40,40,160,160)
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("areaMin", 50.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    // 20260904 ZJH 放开面积下限，半径 3 的小斑回来 → 个数 3，撞上限 2 判不合格
    ps.set("areaMin", 10.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("斑点.count")[0].toDouble() == doctest::Approx(3.0));
    CHECK_FALSE(table.scalar("斑点.ok")[0].toBool());
    // 20260906 ZJH Minor 2：个数超上限判 NG 时，斑的轮廓叠加要跟着显示 NG 色——spec §5.1「Ok/Ng 配色」，
    // 追溯三个算子（一维码/二维码/OCR）的符号框都随整体判定走，斑点这里之前恒为 Ok 色，是本条要修的问题。
    // ROI 框（Rect/Circle，Info 色）不受这条约束，只检查斑轮廓（Polyline）
    {
        int nPolyline = 0;
        for (const OverlayItem& ovIt : overlaysFromList(table.scalar("斑点.overlay"))) {
            if (ovIt.kind == OverlayKind::Polyline) { ++nPolyline; CHECK(ovIt.color == OverlayColor::Ng); }
            else { CHECK(ovIt.color == OverlayColor::Info); }   // ROI 框恒 Info，不随判定变色
        }
        CHECK(nPolyline == 3);   // 3 个斑都通过了面积筛选（areaMin=10 时半径 3 的小斑也进 SelectShape），各画一条轮廓
    }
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
    // 20260905 ZJH 修复轮 3（评审发现的缺口）：全项目至今没有一条用例给基准系加过旋转——卡尺、找圆、
    // 斑点此前都只测过 HomMat2dTranslate。placeRoi() 的 p.dPhi += abi::rotationOfBase(hoBase) 这一行会被 Task 2
    // 的 placeRoi() 与 Task 3 的 placeLine() 原样照抄，符号写反了 ROI 方向就会跟着基准系反着转，现场表现
    // 正是「零件一平移能跟上、一旋转 ROI 就跑偏」。用绕 (100,100) 旋转 θ=30°（不取 45°/90° 这种对称到符号
    // 错了也可能碰巧对上的角度）的刚体基准系验证：ROI 中心 (100,100) 取在旋转中心（像素口径下它也会整体挪约 0.37 px，见下），
    // 真正受考验的是方向——len1=45/len2=15 的窄长矩形只有方向跟对了才罩得住两个斑
    // 20260905 ZJH 两个斑的实际位置用同一个 hoRot 变换算出来，不是自己手推三角函数摆坐标：这样测试的
    // 正确性只取决于 rotationOfBase(hoBase) 与 transformBasePoint 对同一个 hoBase 内部自洽，不依赖我猜对
    // HomMat2dRotate 的参数顺序/符号约定——旋转中心取 (100,100)（行列相等），Px/Py 顺序错了也无影响
    // 20260909 ZJH T2 P1 修复轮 1：摆斑点改走 transformBasePoint（像素口径），与算子 placeRoi() 同一条路径。
    // 注意像素口径下旋转中心**不是**不动点（它把点映到 M·(p+0.5)−0.5，30° 时中心整体挪约 0.37 px），
    // 但 ROI 中心与两个斑经的是同一个仿射映射，相对位置分毫不差，所以窄长矩形照样罩住两个斑；
    // 反过来说，算子若改回 point_2d 口径，ROI 与斑点就会错开这 0.37 px——这条用例因此同时钉住了落点口径
    const double dTheta = std::acos(-1.0) / 6.0;   // 30°，非对称角度
    HHomMat2D hoRot; hoRot.HomMat2dIdentity();
    hoRot = hoRot.HomMat2dRotate(dTheta, 100.0, 100.0);
    const BasePoint ptRotA = transformBasePoint(hoRot, 80.0, 80.0);
    const BasePoint ptRotB = transformBasePoint(hoRot, 120.0, 120.0);
    const double dRowRotA = ptRotA.dRow, dColRotA = ptRotA.dCol;
    const double dRowRotB = ptRotB.dRow, dColRotB = ptRotB.dCol;
    HImage imgRot; imgRot.GenImageConst("byte", 200, 200); imgRot = imgRot.ScaleImage(0.0, 200.0);
    HRegion regRotA, regRotB;
    regRotA.GenCircle(dRowRotA, dColRotA, 10.0);
    regRotB.GenCircle(dRowRotB, dColRotB, 10.0);
    table.setImage("图像源", "image", imgRot.PaintRegion(regRotA.Union2(regRotB), 20.0, "fill"));
    ps.set("shape", QStringLiteral("rect2"));
    ps.set("roiRect2", QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", dPhi}, {"len1", 45.0}, {"len2", 15.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    ctx.hoBase = hoRot;
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("斑点.count")[0].toDouble() == doctest::Approx(2.0));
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
