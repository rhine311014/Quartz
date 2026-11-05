// 20260904 ZJH 斑点：合成三个实心圆 → 个数 3、总面积≈3πr²；面积筛选剔掉小斑；随基准系平移；
// ROI 出图判业务 NG；无输入图 BadInput；load(save()) 恒等
// 20260910 ZJH T2 P1 Task5 追加第二条用例：四种分割方式（固定/自动/动态/方差）、开闭运算、
// 圆度/各向异性/矩形度三条形状筛选、maskSize 奇数校验、老配方缺新键回落缺省、11 个新键往返
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "BaseTransform.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include "ParamSpec.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <QStringList>
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>
#include <limits>
#include <string>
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
// 20260910 ZJH 修复轮 1（评审 Critical）：把某个键的显示条件摊成一句 "依赖键=取值1,取值2" 的
// std::string——doctest 对 QString/QVariantList 只会打印 {?}，摊成 std::string 后断言失败时
// 两边的实际内容能直接读出来，不用再去翻代码猜哪个取值写漏了。键不存在时返回 "<无此键>"，
// 与「依赖键为空」区分得开
std::string showWhenOf(const ITool& tool, const char* szKey) {
    const QString strKey = QString::fromLatin1(szKey);
    for (const ParamSpec& sp : tool.paramSpecs()) {
        if (sp.strKey != strKey) continue;
        QStringList lstValues;
        for (const QVariant& varShow : sp.lstShowWhen) lstValues << varShow.toString();
        return (sp.strDependKey + QStringLiteral("=") + lstValues.join(QLatin1Char(','))).toStdString();
    }
    return std::string("<无此键>");
}
// 20260910 ZJH T2 P1 Task5 取值器：ResultTable::scalar 对缺键返回**空表**，直接 [0] 会越界崩溃。
// 新字段（usedThreshold）在实现落地之前必须让用例「断言失败」而不是「整个测试进程挂掉」——
// TDD 的红灯要能读出来才有用。缺键一律当 NaN，NaN 参与任何比较都是 false，红灯天然成立
double scalarAt0(const ResultTable& table, const char* szKey) {
    const QVariantList lstValues = table.scalar(QString::fromUtf8(szKey));
    return lstValues.isEmpty() ? std::numeric_limits<double>::quiet_NaN() : lstValues[0].toDouble();
}
// 20260910 ZJH T2 P1 Task5 场景一：暗底 30 上放三块亮 220 的矩形 + 一个孤立亮噪点（1 px）。
// 三块的形状特征故意拉开：20×20 方与 40×40 方的圆度≈0.7、各向异性≈1，10×60 长条的圆度≈0.21、各向异性≈6，
// 于是「圆度下限 0.5」与「各向异性上限 2」各自只淘汰长条、都得到 2——两条筛选各自真的生效，
// 不是「换了个参数碰巧还是数对了」。噪点只有 1 px，是开运算半径 1.5 唯一该吃掉的东西
HImage blobScene() {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 30.0);
    HRegion a; a.GenRectangle1(20.0, 20.0, 39.0, 39.0);      // 20×20 = 400 px
    HRegion b; b.GenRectangle1(60.0, 60.0, 99.0, 99.0);      // 40×40 = 1600 px
    HRegion c; c.GenRectangle1(150.0, 20.0, 159.0, 79.0);    // 10×60 = 600 px 长条
    HRegion n; n.GenRectangle1(120.0, 150.0, 120.0, 150.0);  // 单像素噪点
    return img.PaintRegion(a.Union2(b).Union2(c).Union2(n), 220.0, "fill");
}
// 20260910 ZJH T2 P1 Task5 场景二：列向斜坡底（灰度=列号，0→199）上放三块「当地底色 + 40」的 20×20 亮方。
// 三块的绝对灰度分别落在 70–89 / 140–159 / 200–219：任何一个固定灰度区间都不可能只框住这三块——
// 区间一旦覆盖某一块，与它同灰度的那一整条斜坡列也跟着进来。这正是动态阈值/方差阈值存在的理由，
// 也是本用例先用固定阈值断言「只取到最亮那一块」、再让 dyn/var 断言「三块全取到」的原因。
// 亮方用「整幅 +40 → ReduceDomain 到三块 → PaintGray 贴回斜坡」生成，逐像素跟着当地底色走，不是画常数
HImage rampScene() {
    HImage ramp; ramp.GenImageSurfaceFirstOrder("byte", 0.0, 1.0, 0.0, 0.0, 0.0, 200, 200);
    HRegion s1; s1.GenRectangle1(30.0, 30.0, 49.0, 49.0);
    HRegion s2; s2.GenRectangle1(30.0, 100.0, 49.0, 119.0);
    HRegion s3; s3.GenRectangle1(30.0, 160.0, 49.0, 179.0);
    return ramp.ScaleImage(1.0, 40.0).ReduceDomain(s1.Union2(s2).Union2(s3)).PaintGray(ramp);
}
// 20260910 ZJH T2 P1 Task5 场景三：一块 20×20 的亮方被 2 px 宽的暗缝劈成左右两半（各 20×9=180 px）。
// 不做闭运算是 2 个斑；闭运算半径 2（结构元直径 5 > 缝宽 2）把缝填上就并成 1 个斑。
// 闭运算的行为只能这样验——参数往返只能证明它存得住，证明不了它接进了流水线
HImage gapScene() {
    HImage img; img.GenImageConst("byte", 100, 100); img = img.ScaleImage(0.0, 30.0);
    HRegion l; l.GenRectangle1(40.0, 40.0, 59.0, 48.0);      // 左半：行 40–59、列 40–48
    HRegion r; r.GenRectangle1(40.0, 51.0, 59.0, 59.0);      // 右半：行 40–59、列 51–59（中间空出列 49、50）
    return img.PaintRegion(l.Union2(r), 220.0, "fill");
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
    // 20260913 ZJH M6c Task 2：检查项从两条变四条——追加了「最大斑面积」与「面积占比」。
    // 新的两条**加在既有两条之后**，既有行的位置与名字一个不动：检查项的行数与顺序在配方之间
    // 要稳定，插在中间会让现场看板与外发报文的行错位
    REQUIRE(items.size() == 4);
    CHECK(items[0].strName == "个数");
    CHECK(items[1].strName == "总面积");
    CHECK(items[2].strName == "最大斑面积");
    CHECK(items[3].strName == "面积占比");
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
// 20260910 ZJH T2 P1 Task5（设计 §5.3）：分割方式四选一 + 开闭运算 + 三条形状筛选。
// 每一段都换掉**一个**参数再断言计数，这样计数变了只可能是那一个参数造成的；
// 断言全部是精确值（不写 >=1 这类糊弄判据），三块矩形的面积也一并钉住，防止「数对了但形状被啃坏了」
TEST_CASE("斑点 P1: 固定/自动/动态/方差分割、开闭运算、圆度/各向异性/矩形度筛选、maskSize 校验、老配方回落、往返") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBlob(registry);
    REQUIRE(pTool);
    // ---- 面板显示条件（设计 §5.3 的「显示」列）：切分割方式时该出现/收起哪几行
    // 20260910 ZJH 修复轮 1（评审 Critical）：maskSize 原本漏了 strDependKey/lstShowWhen——实现能跑、
    // 用例全绿，只有对着规格表逐行核对才看得出来，因为显示条件是**纯界面元数据**，运行路径一个字都不碰它。
    // 补上这一组断言之后它从此有回归保护：现场表现是「切到固定阈值，掩码尺寸这一行还挂在面板上、
    // 调它没有任何反应」，比参数藏起来更容易让人怀疑软件坏了
    CHECK(showWhenOf(*pTool, "grayMin") == "segMode=fixed");
    CHECK(showWhenOf(*pTool, "grayMax") == "segMode=fixed");
    // 20260913 ZJH M6c：分段均值差同样要分亮暗（一块比邻块亮还是暗），所以 block 也进了显示条件
    // 20260916 ZJH M6e P3：区域生长与分水岭同样按极性挑斑
    CHECK(showWhenOf(*pTool, "polarity") == "segMode=auto,dyn,var,block,regionGrow,watershed");
    CHECK(showWhenOf(*pTool, "maskSize") == "segMode=dyn,var");
    CHECK(showWhenOf(*pTool, "dynOffset") == "segMode=dyn");
    CHECK(showWhenOf(*pTool, "varStdDev") == "segMode=var");
    CHECK(showWhenOf(*pTool, "varAbsThreshold") == "segMode=var");
    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 199.0}, {"c2", 199.0}});   // ROI 覆盖全图
    ps.set("grayMin", 200.0); ps.set("grayMax", 255.0);      // 固定阈值取亮块（220）
    ps.set("areaMin", 1.0); ps.set("areaMax", 1e9);          // 面积不设限：1 px 噪点要留到开运算那一段才被淘汰
    QString strErr;
    ResultTable table;
    table.setImage("图像源", "image", blobScene());
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "斑点";
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    // ---- 固定阈值（缺省 segMode）：三块矩形 + 1 px 噪点 = 4
    CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(4.0));
    // 20260910 ZJH usedThreshold 只有自动阈值模式才有意义，其余三种模式必须是 NaN：留 0 会被现场读成
    // 「自动阈值算出来是 0」，留上一轮的值更糟——切回固定阈值后面板上还挂着一个早已失效的读数
    CHECK(std::isnan(scalarAt0(table, "斑点.usedThreshold")));
    // ---- 自动阈值（大津 max_separability，亮斑）：同样 4 块，并给出实际用的阈值
    ps.set("segMode", QStringLiteral("auto")); ps.set("polarity", QStringLiteral("light"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(4.0));
    // 20260910 ZJH 图上只有 30 与 220 两个灰度，大津阈值必然落在「背景灰度 ≤ t < 斑点灰度」这一段：
    // 实测 HALCON 26.05 返回 30，也就是**暗类的最后一个灰度级**（取的是「比它更亮的」那一侧），
    // 所以下界是闭的。不写死 30 是因为版本之间可能改成返回类间的中点；但落到 0 / 220 / 255 / NaN
    // 都说明 UsedThreshold 根本没接上，这个区间照样拦得住
    const double dUsed = scalarAt0(table, "斑点.usedThreshold");
    CHECK(dUsed >= 30.0);
    CHECK(dUsed < 220.0);
    // ---- 极性 dark：同一张图、同一个自动阈值，取暗的那一侧——背景连成一整块（四块亮区是它的洞）
    // 20260910 ZJH 这一段是 polarity 唯一的行为证据：它只在三种自适应阈值模式下起作用，
    // 参数往返只能证明它存得住，证明不了它被传进了 binary_threshold 的 LightDark
    ps.set("polarity", QStringLiteral("dark"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(1.0));
    CHECK(scalarAt0(table, "斑点.areaSum") == doctest::Approx(37399.0));   // 200×200 − (400+1600+600+1)
    ps.set("polarity", QStringLiteral("light"));
    // ---- 开运算半径 1.5：吃掉 1 px 噪点
    ps.set("openRadius", 1.5);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(3.0));
    // 20260910 ZJH 「只去噪、不伤形」的证据：三块矩形 400+1600+600=2600，实测每块被削掉 4 个直角尖角
    // 各 1 px（3×4=12），剩 2588。圆形结构元削直角是它的固有行为、不是缺陷——半径 1.5 的圆形结构元
    // 盖不住 90° 尖角。这条断言写死 2588 的意义在于：半径给大了会把 10 px 宽的长条整体啃细、甚至啃断成
    // 两截（面积会掉几十上百），只断言个数的话那种情况仍然是 3，看不出来
    CHECK(scalarAt0(table, "斑点.areaSum") == doctest::Approx(2588.0));
    // ---- 圆度下限 0.5：长条圆度≈0.21 被筛掉，两块方还在
    ps.set("circularityMin", 0.5);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(2.0));
    CHECK(scalarAt0(table, "斑点.areaSum") == doctest::Approx(1992.0));   // (400−4)+(1600−4)，被筛掉的正是长条那 596
    // ---- 各向异性上限 2：长条≈6 被筛掉，方≈1 留下（换一条筛选，结果同样是那两块方）
    ps.set("circularityMin", 0.0); ps.set("anisometryMax", 2.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(2.0));
    CHECK(scalarAt0(table, "斑点.areaSum") == doctest::Approx(1992.0));
    // 20260910 ZJH 退化设置必须拦在参数层：anisometry 恒 ≥1，上限填 0.5 让筛选区间 [1,0.5] 成空集。
    // 本条断言的由来是实测——先写成「筛光所有斑但状态仍是 Ok」跑了一遍，结果 run() 返回 Failed：
    // HALCON 26.05 的 select_shape 在 Min > Max 时直接抛异常，而不是温和地筛出 0 个。参数填得没道理是
    // 业务问题、不是设备故障，让节点变故障色会把现场引去查相机和光源，所以改成 applyParams 当场拒绝。
    // 拒绝之后工具的参数必须一个字都没变（下一行重跑仍是 2 块方，证明这一点）
    ps.set("anisometryMax", 0.5);
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains(QStringLiteral("各向异性")));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(2.0));
    // ---- 矩形度下限 0.9：三块都是正矩形，一块都不该掉——反向证明筛选不是「开了就少一块」
    ps.set("anisometryMax", 0.0); ps.set("rectangularityMin", 0.9);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(3.0));
    CHECK(scalarAt0(table, "斑点.areaSum") == doctest::Approx(2588.0));
    // ---- 闭运算：2 px 暗缝劈开的两半，闭运算半径 2 把缝填上并成一块
    ps.set("rectangularityMin", 0.0); ps.set("openRadius", 0.0);
    ps.set("segMode", QStringLiteral("fixed"));
    ps.set("roiRect1", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 99.0}, {"c2", 99.0}});   // 这张图是 100×100
    ps.set("areaMin", 50.0);
    table.setImage("图像源", "image", gapScene());
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(2.0));        // 闭运算关着：左右两半各算一个斑
    CHECK(scalarAt0(table, "斑点.areaSum") == doctest::Approx(360.0));    // 180+180
    ps.set("closeRadius", 2.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(1.0));
    // 20260910 ZJH 闭运算会在缝的两端留下小缺口（半径 2 的圆能从上下探进缝口一两个像素），
    // 所以面积不写死：必须大于两半之和 360（缝确实被填了），又不会超过外接的 20×20=400（没有凭空长大）
    const double dClosedArea = scalarAt0(table, "斑点.areaSum");
    CHECK(dClosedArea > 360.0);
    CHECK(dClosedArea <= 400.0);
    // ---- 斜坡底：固定阈值只能取到最亮的那一块
    ps.set("closeRadius", 0.0);
    ps.set("roiRect1", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 199.0}, {"c2", 199.0}});
    ps.set("areaMin", 100.0);
    table.setImage("图像源", "image", rampScene());
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    // 20260910 ZJH 三块亮方的绝对灰度是 70–89 / 140–159 / 200–219，固定区间 [200,255] 只够着最右那块；
    // 想同时够着另两块就必须把下限压到 70，可那样整条斜坡的右半幅（列 ≥70）会连成一大片，更不是 3。
    // 这一条断言就是「为什么需要动态/方差阈值」的现场证据
    CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(1.0));
    // ---- 动态阈值：mean_image(31×31) 作参照，高出当地均值 15 灰度的才算——三块全取到
    ps.set("segMode", QStringLiteral("dyn")); ps.set("maskSize", 31); ps.set("dynOffset", 15.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(3.0));
    // 20260910 ZJH 三块各 20×20=400，总面积 1200：给 5% 余量是因为 31×31 掩码在方块边缘会有一两个
    // 像素的进出，但整块被取全这件事必须成立——只断言个数的话，每块只取到中心几个像素也是 3
    CHECK(scalarAt0(table, "斑点.areaSum") == doctest::Approx(1200.0).epsilon(0.05));
    // ---- 方差阈值：同一张图，换一条通路（局部均值 + 标准差）同样取到三块
    ps.set("segMode", QStringLiteral("var")); ps.set("varStdDev", 0.5); ps.set("varAbsThreshold", 15.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(3.0));
    CHECK(scalarAt0(table, "斑点.areaSum") == doctest::Approx(1200.0).epsilon(0.05));
    CHECK(std::isnan(scalarAt0(table, "斑点.usedThreshold")));   // 非自动模式，阈值读数仍是 NaN
    // ---- maskSize 偶数：applyParams 拒绝，且**一个字都没改**（拒绝语义见 ParamSet::validate 终审 I4）
    ps.set("maskSize", 30);
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains(QStringLiteral("奇数")));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(3.0));   // 仍按被拒之前的 maskSize=31 跑
    ps.set("maskSize", 31);
    REQUIRE(pTool->applyParams(ps, &strErr));
    // ---- 往返：11 个新键全部落盘，load(save()) 恒等
    QJsonObject o; pTool->save(o);
    CHECK(o.value(QStringLiteral("segMode")).toString() == QStringLiteral("var"));
    CHECK(o.value(QStringLiteral("maskSize")).toInt() == 31);
    CHECK(o.value(QStringLiteral("varStdDev")).toDouble() == doctest::Approx(0.5));
    std::unique_ptr<ITool> pOther = registry.create("Blob");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
    // ---- 老配方兼容：把 11 个新键从 JSON 里全删掉再 load，必须逐个回落到缺省（行为等价于本任务之前的斑点）
    QJsonObject oLegacy = o;
    const QStringList lstNewKeys = {QStringLiteral("segMode"), QStringLiteral("polarity"), QStringLiteral("maskSize"),
                                    QStringLiteral("dynOffset"), QStringLiteral("varStdDev"), QStringLiteral("varAbsThreshold"),
                                    QStringLiteral("openRadius"), QStringLiteral("closeRadius"), QStringLiteral("circularityMin"),
                                    QStringLiteral("anisometryMax"), QStringLiteral("rectangularityMin")};
    for (const QString& strKey : lstNewKeys) oLegacy.remove(strKey);
    std::unique_ptr<ITool> pLegacy = registry.create("Blob");
    pLegacy->load(oLegacy);
    QJsonObject oBack; pLegacy->save(oBack);
    CHECK(oBack.value(QStringLiteral("segMode")).toString() == QStringLiteral("fixed"));
    CHECK(oBack.value(QStringLiteral("polarity")).toString() == QStringLiteral("light"));
    CHECK(oBack.value(QStringLiteral("maskSize")).toInt() == 15);
    CHECK(oBack.value(QStringLiteral("dynOffset")).toDouble() == doctest::Approx(15.0));
    CHECK(oBack.value(QStringLiteral("varStdDev")).toDouble() == doctest::Approx(2.0));
    CHECK(oBack.value(QStringLiteral("varAbsThreshold")).toDouble() == doctest::Approx(15.0));
    CHECK(oBack.value(QStringLiteral("openRadius")).toDouble() == doctest::Approx(0.0));
    CHECK(oBack.value(QStringLiteral("closeRadius")).toDouble() == doctest::Approx(0.0));
    CHECK(oBack.value(QStringLiteral("circularityMin")).toDouble() == doctest::Approx(0.0));
    CHECK(oBack.value(QStringLiteral("anisometryMax")).toDouble() == doctest::Approx(0.0));
    CHECK(oBack.value(QStringLiteral("rectangularityMin")).toDouble() == doctest::Approx(0.0));
}

// 20260913 ZJH M6c Task 1：分段均值差（A-21 并入斑点的第一样）。
// 用既有的 rampScene()：列向斜坡底（灰度=列号 0→199）上放三块「当地底色 +40」的 20×20 亮方。
// 三块的绝对灰度分别落在 70–89 / 140–159 / 200–219，任何固定灰度区间都不可能只框住这三块。
//
// 本档的判别力自证有两条，缺一不可：
//   · 三块全取到（说明它能检出「比邻域亮 40」的东西）；
//   · **纯斜坡上一个都不报**（说明它确实是与邻域比、不是与全局比）。
//     只有第一条的话，一个「与全局中位数比」的错误实现也能通过——那种实现会把斜坡两端
//     整片报成缺陷，而那正是这一档存在的理由所反对的
TEST_CASE("斑点: 分段均值差——三块全取到，且纯斜坡上不误报") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBlob(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable table;
    table.setImage("图像源", "image", rampScene());
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "斑点";

    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 199.0}, {"c2", 199.0}});
    ps.set("segMode", QStringLiteral("block"));
    ps.set("blockRows", 20);          // 200/20 ⇒ 每格 10 px，20×20 的亮方正好覆盖 2×2 格
    ps.set("blockCols", 20);
    ps.set("blockOffset", 20.0);      // 亮方比邻域高 40，斜坡相邻格只差 10 ⇒ 20 分得开
    ps.set("polarity", QStringLiteral("light"));
    ps.set("openRadius", 0.0);
    ps.set("areaMin", 50.0);
    ps.set("areaMax", 1e9);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    const ToolStatus stFirst = pTool->run(ctx);
    REQUIRE_MESSAGE(stFirst == ToolStatus::Ok, ctx.strError.toStdString());

    INFO("分段均值差检出 " << scalarAt0(table, "斑点.count") << " 个（三块亮方，斜坡本身不该算）");
    CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(3.0));

    // **与邻域比、不与全局比**的判据：把亮方全部拿掉，只剩纯斜坡，必须一个都检不出。
    // 「与全局中位数比」的实现会在这里把斜坡两端整片报出来
    HImage pureRamp;
    pureRamp.GenImageSurfaceFirstOrder("byte", 0.0, 1.0, 0.0, 0.0, 0.0, 200, 200);
    table.setImage("图像源", "image", pureRamp);
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    INFO("纯斜坡检出 " << scalarAt0(table, "斑点.count") << " 个（必须为 0——这一条照的是「与邻域比」）");
    CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(0.0));

    // 极性：换成 dark，同一张带亮方的图应当一个都检不出
    table.setImage("图像源", "image", rampScene());
    ps.set("polarity", QStringLiteral("dark"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(0.0));

    // 20260913 ZJH 格子数越界不是「拒绝」而是**静默钳到 varMin**——ParamSet::validate 对超出
    // [varMin, varMax] 的值一律钳到边界，不返回失败。所以 blockRows=1 会变成 2 而不是报错。
    // 这一条断言的是**真实行为**：写这条用例时先按"应当拒绝"写，红了才发现 validate 在前面就钳掉了，
    // 算子里那条 `< 2 就拒绝` 的判断是永远进不去的死代码，已删（BlobParams.cpp 里记了原委）
    ps.set("polarity", QStringLiteral("light"));
    ps.set("blockRows", 1);
    REQUIRE(pTool->applyParams(ps, &strErr));
    {
        QJsonObject oClamped; pTool->save(oClamped);
        CHECK(oClamped.value("blockRows").toInt() == 2);   // 1 被钳到 varMin=2
    }

    // JSON 往返：三个新键都落盘
    ps.set("blockRows", 20);
    ps.set("blockOffset", 22.5);
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o; pTool->save(o);
    CHECK(o.value("segMode").toString() == QStringLiteral("block"));
    CHECK(o.value("blockRows").toInt() == 20);
    CHECK(o.value("blockCols").toInt() == 20);
    CHECK(o.value("blockOffset").toDouble() == doctest::Approx(22.5));
}

// 20260913 ZJH M6c Task 1 补判据：**掩码尺寸决定多大的东西才算缺陷**。
// 这条性质与直觉相反（大的反而检不出），是现场最容易踩的坑，既有用例只覆盖了 maskSize 的
// 奇数校验与显示条件，没覆盖这个行为，补上。
//
// 定量推导（写在这里是因为判据里的那些数字全从它来）：背景 B、缺陷灰度 B+Δ、边长 s、掩码 m（m<s）。
// 距缺陷边缘 d 处，掩码窗口落在缺陷外的比例约 (m/2−d)/m，参考值 ≈ B+Δ − Δ·(m/2−d)/m，
// 于是 img−ref ≈ Δ·(m/2−d)/m。它超过 offset 的条件是 d < (m/2)·(1 − offset/Δ)。
// 本用例 Δ=120、offset=30 ⇒ 这一圈宽约 m/4。
//   · 掩码 121 > 边长 60：整块都满足 ⇒ 面积 ≈ 3600；
//   · 掩码 21：只剩宽约 5 px 的一圈 ⇒ 面积 ≈ 60²−50² = 1100，不足整块的一半。
// 注意**不是**「检不出」——高对比度下沿边那一圈仍在，count 仍是 1。判面积才照得准
TEST_CASE("斑点: 掩码比缺陷小就只框到一圈边——大的反而检不出") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBlob(registry);
    REQUIRE(pTool);
    QString strErr;
    // 平底 100，中间一块 60×60（行列 70–129）的亮方 220（Δ=120，面积 3600）
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 100.0);
    HRegion sq; sq.GenRectangle1(70.0, 70.0, 129.0, 129.0);
    img = img.PaintRegion(sq, 220.0, "fill");
    ResultTable table;
    table.setImage("图像源", "image", img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "斑点";

    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 199.0}, {"c2", 199.0}});
    ps.set("segMode", QStringLiteral("dyn"));
    ps.set("polarity", QStringLiteral("light"));
    ps.set("dynOffset", 30.0);
    ps.set("openRadius", 0.0); ps.set("closeRadius", 0.0);
    ps.set("areaMin", 50.0); ps.set("areaMax", 1e9);

    // 掩码 121（约为缺陷的 2 倍）：整块检出
    ps.set("maskSize", 121);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(pTool->run(ctx) == ToolStatus::Ok, ctx.strError.toStdString());
    const double dBig = scalarAt0(table, "斑点.areaSum");
    INFO("掩码 121：面积 " << dBig << "（整块 3600）");
    CHECK(dBig == doctest::Approx(3600.0).epsilon(0.12));

    // 掩码 21（比缺陷小得多）：只剩沿边一圈，面积掉到不足一半
    ps.set("maskSize", 21);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE_MESSAGE(pTool->run(ctx) == ToolStatus::Ok, ctx.strError.toStdString());
    const double dSmall = scalarAt0(table, "斑点.areaSum");
    INFO("掩码 21：面积 " << dSmall << "（只剩一圈，应不足 " << dBig << " 的一半）");
    CHECK(dSmall < dBig * 0.5);
    // 仍然"检得出"一个连通域——这正是"彻底消失"这个说法不准的地方
    CHECK(scalarAt0(table, "斑点.count") >= 1.0);
}

// 20260913 ZJH M6c Task 2：面积占比与最大斑面积判定（A-23，与 A-21 一起并进斑点）。
// 两条新判定各管一件事，用例分别照住：
//   · **面积占比** → 「有无判定」最直接的形态：占比低于下限即"没装上"。
//     判据取精确可算的组合：ROI 100×100 = 10000 px，一块 40×40 = 1600 px 的亮方 ⇒ 占比 0.16。
//   · **最大斑面积** → 「有没有哪一个特别大」。它**不是总面积的马甲**：
//     一块 1600 与四块各 400 的总面积同为 1600、占比同为 0.16，但最大斑从 1600 掉到 400。
//     「最大斑面积上限 1000」在前者判 NG、在后者判 OK——这一条就是两者不同的证明。
TEST_CASE("斑点: 面积占比与最大斑面积——两条新判定各管一件事") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBlob(registry);
    REQUIRE(pTool);
    QString strErr;
    // 暗底 30；ROI 取 (50,50)-(149,149) = 100×100 = 10000 px
    HImage imgOne; imgOne.GenImageConst("byte", 200, 200); imgOne = imgOne.ScaleImage(0.0, 30.0);
    HRegion sq; sq.GenRectangle1(80.0, 80.0, 119.0, 119.0);      // 40×40 = 1600 px
    imgOne = imgOne.PaintRegion(sq, 220.0, "fill");
    ResultTable table;
    table.setImage("图像源", "image", imgOne);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "斑点";

    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 50.0}, {"c1", 50.0}, {"r2", 149.0}, {"c2", 149.0}});
    ps.set("segMode", QStringLiteral("fixed"));
    ps.set("grayMin", 128.0); ps.set("grayMax", 255.0);
    ps.set("openRadius", 0.0); ps.set("closeRadius", 0.0);
    ps.set("areaMin", 100.0); ps.set("areaMax", 1e9);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(pTool->run(ctx) == ToolStatus::Ok, ctx.strError.toStdString());

    INFO("占比 " << scalarAt0(table, "斑点.areaRatio") << "（真值 1600/10000 = 0.16）");
    CHECK(scalarAt0(table, "斑点.areaRatio") == doctest::Approx(0.16).epsilon(0.01));
    CHECK(scalarAt0(table, "斑点.areaMax") == doctest::Approx(1600.0).epsilon(0.01));

    // 检查项从两条变四条，顺序固定（新的两条**追加在既有两条之后**，不插在中间——
    // 检查项的行数与顺序在配方之间要稳定，插在中间会让现场看板的行错位）
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("斑点.items"));
    REQUIRE(items.size() == 4);
    CHECK(items[0].strName == "个数");
    CHECK(items[1].strName == "总面积");
    CHECK(items[2].strName == "最大斑面积");
    CHECK(items[3].strName == "面积占比");
    CHECK(items[2].dValue == doctest::Approx(1600.0).epsilon(0.01));
    CHECK(items[3].dValue == doctest::Approx(0.16).epsilon(0.01));
    CHECK(CheckItem::unlimited(items[2].dMax));   // 缺省不判，界面显示「不限」
    CHECK(CheckItem::unlimited(items[3].dMax));

    // 「有无判定」：占比下限 0.2 ⇒ 判 NG（"没装上"）；下限 0.1 ⇒ 判 OK
    ps.set("areaRatioMin", 0.2);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar("斑点.ok")[0].toBool());
    CHECK_FALSE(checkItemsFromList(table.scalar("斑点.items"))[3].bOk);
    ps.set("areaRatioMin", 0.1);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("斑点.ok")[0].toBool());

    // **最大斑面积不是总面积的马甲**：一块 1600 vs 四块各 400，
    // 总面积与占比完全相同，只有最大斑面积分得开
    ps.set("areaRatioMin", -1e9);
    ps.set("areaMaxLimit", 1000.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    INFO("一块 1600：最大斑 " << scalarAt0(table, "斑点.areaMax") << "，上限 1000 ⇒ 应判 NG");
    CHECK_FALSE(table.scalar("斑点.ok")[0].toBool());
    CHECK_FALSE(checkItemsFromList(table.scalar("斑点.items"))[2].bOk);

    HImage imgFour; imgFour.GenImageConst("byte", 200, 200); imgFour = imgFour.ScaleImage(0.0, 30.0);
    HRegion q1; q1.GenRectangle1(60.0, 60.0, 79.0, 79.0);        // 20×20 = 400，四块共 1600
    HRegion q2; q2.GenRectangle1(60.0, 110.0, 79.0, 129.0);
    HRegion q3; q3.GenRectangle1(110.0, 60.0, 129.0, 79.0);
    HRegion q4; q4.GenRectangle1(110.0, 110.0, 129.0, 129.0);
    imgFour = imgFour.PaintRegion(q1.Union2(q2).Union2(q3).Union2(q4), 220.0, "fill");
    table.setImage("图像源", "image", imgFour);
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    INFO("四块各 400：总面积 " << scalarAt0(table, "斑点.areaSum")
         << "，占比 " << scalarAt0(table, "斑点.areaRatio")
         << "，最大斑 " << scalarAt0(table, "斑点.areaMax") << " ⇒ 同样的上限应判 OK");
    CHECK(scalarAt0(table, "斑点.areaSum") == doctest::Approx(1600.0).epsilon(0.01));
    CHECK(scalarAt0(table, "斑点.areaRatio") == doctest::Approx(0.16).epsilon(0.01));
    CHECK(scalarAt0(table, "斑点.areaMax") == doctest::Approx(400.0).epsilon(0.01));
    CHECK(table.scalar("斑点.ok")[0].toBool());

    // 一个斑都没有时：areaSum 与 areaRatio 是 0（有意义的读数），areaMax 是 NaN（没有"最大的那一个"）。
    // 挂了最大斑上限也必须判**合格**——「没有缺陷」是最好的结果，不能因为 NaN 就判 NG
    HImage blank; blank.GenImageConst("byte", 200, 200); blank = blank.ScaleImage(0.0, 30.0);
    table.setImage("图像源", "image", blank);
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(scalarAt0(table, "斑点.areaSum") == doctest::Approx(0.0));
    CHECK(scalarAt0(table, "斑点.areaRatio") == doctest::Approx(0.0));
    CHECK(std::isnan(scalarAt0(table, "斑点.areaMax")));
    CHECK(checkItemsFromList(table.scalar("斑点.items"))[2].bOk);

    // JSON 往返
    ps.set("areaRatioMax", 0.75);
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o; pTool->save(o);
    CHECK(o.value("areaMaxLimit").toDouble() == doctest::Approx(1000.0));
    CHECK(o.value("areaRatioMax").toDouble() == doctest::Approx(0.75));
}

// 20260916 ZJH M6e P3（书 6.2 / 6.3）。两档新分割各一条判别力用例，判据都是「固定阈值做不到、这一档做得到」：
//   区域生长：目标内部从 60 缓变到 110（阴影/曲面反光的样子），固定阈值 [0,100] 只能框住 80%，
//             生长按「邻居像不像」整块拿到 ≈100%；
//   分水岭：两个相切的亮圆，固定阈值是 1 个连通域，分水岭从颈部切成 2 个。
TEST_CASE("斑点: 区域生长整块拿到内部有渐变的目标，固定阈值只框住一半（书 6.2）") {
    ToolRegistry registry; std::unique_ptr<ITool> pTool = loadBlob(registry); REQUIRE(pTool);
    // 底 200；目标 rows 40..139 × cols 40..139，灰度 = 60 + 0.5×(col−40)，即 60→109.5
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 200.0);
    HImage ramp; ramp.GenImageSurfaceFirstOrder("byte", 0.0, 0.5, 0.0, 0.0, 0.0, 200, 200);   // 灰度 = 0.5×col
    HRegion obj; obj.GenRectangle1(40.0, 40.0, 139.0, 139.0);
    img = ramp.ScaleImage(1.0, 40.0).ReduceDomain(obj).PaintGray(img);                          // 目标内：0.5×col + 40 = 60..109.5
    QString strErr;
    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 199.0}, {"c2", 199.0}});
    ps.set("areaMin", 100.0);
    ResultTable table; table.setImage("图像源", "image", img);
    RunContext rc; rc.pTable = &table; ToolContext ctx(rc); ctx.strNode = "斑点";
    // 固定阈值 [0,100]：只有灰度 ≤100 的那 80 列进来
    ps.set("segMode", QStringLiteral("fixed")); ps.set("grayMin", 0.0); ps.set("grayMax", 100.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    const double dFixed = table.scalar("斑点.areaSum")[0].toDouble();
    // 区域生长：容差 6 ≫ 相邻像素差 0.5，整块长出来；极性 dark、与全区均值差 ≥ 20
    ps.set("segMode", QStringLiteral("regionGrow")); ps.set("polarity", QStringLiteral("dark"));
    ps.set("growRaster", 1); ps.set("growTolerance", 6.0); ps.set("growMinSize", 100); ps.set("segMargin", 20.0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    const double dGrow = table.scalar("斑点.areaSum")[0].toDouble();
    const double dGrowCount = table.scalar("斑点.count")[0].toDouble();   // 20261103 ZJH 先拷出来：INFO 是惰性的，下面同一张表换极性重跑，再有断言失败时会回头读重跑后的表（缺键就是空表取 [0]、Debug 断言弹框挂住整个进程）
    INFO("目标真面积 10000：固定阈值 " << dFixed << "，区域生长 " << dGrow << "，个数 " << dGrowCount);
    CHECK(dFixed < 9000.0);
    CHECK(dGrow == doctest::Approx(10000.0).epsilon(0.03));
    CHECK(table.scalar("斑点.count")[0].toDouble() == doctest::Approx(1.0));
    // 极性反了（light）：目标比全区暗，一个都不该选出来
    ps.set("polarity", QStringLiteral("light"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("斑点.count")[0].toDouble() == doctest::Approx(0.0));
}

TEST_CASE("斑点: 分水岭把两个相切的亮圆切成两个，固定阈值只数出一个（书 6.3）") {
    ToolRegistry registry; std::unique_ptr<ITool> pTool = loadBlob(registry); REQUIRE(pTool);
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 30.0);
    HRegion c1; c1.GenCircle(100.0, 80.0, 21.0);
    HRegion c2; c2.GenCircle(100.0, 120.0, 21.0);   // 圆心距 40 < 2×21：相切并有 2 px 重叠的颈部
    img = img.PaintRegion(c1.Union2(c2), 220.0, "fill");
    QString strErr;
    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 199.0}, {"c2", 199.0}});
    ps.set("areaMin", 100.0);
    ResultTable table; table.setImage("图像源", "image", img);
    RunContext rc; rc.pTable = &table; ToolContext ctx(rc); ctx.strNode = "斑点";
    ps.set("segMode", QStringLiteral("fixed")); ps.set("grayMin", 128.0); ps.set("grayMax", 255.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("斑点.count")[0].toDouble() == doctest::Approx(1.0));
    const double dAreaFixed = table.scalar("斑点.areaSum")[0].toDouble();
    ps.set("segMode", QStringLiteral("watershed")); ps.set("polarity", QStringLiteral("light"));
    ps.set("watershedThresh", 3); ps.set("segMargin", 0.0);   // 距离变换上的颈深：两圆颈部半宽 6.4，切得开
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    INFO("分水岭：个数 " << table.scalar("斑点.count")[0].toDouble() << "，总面积 " << table.scalar("斑点.areaSum")[0].toDouble() << "（固定阈值 " << dAreaFixed << "）");
    CHECK(table.scalar("斑点.count")[0].toDouble() == doctest::Approx(2.0));
    // 切掉的只是一条 1–2 px 的分水岭线（膨胀 1.5）：总面积掉不到 5%
    CHECK(table.scalar("斑点.areaSum")[0].toDouble() > dAreaFixed * 0.95);
    // JSON 往返带上五个新键
    QJsonObject o; pTool->save(o);
    CHECK(o.value("segMode").toString() == QStringLiteral("watershed"));
    CHECK(o.value("watershedThresh").toInt() == 3);
    CHECK(o.value("growTolerance").toDouble() == doctest::Approx(6.0));
}

// 20260919 ZJH 叠加层轮廓抽稀（用户 09-19「压到 ms 级」）：大斑点的轮廓只用于显示，点太多纯是负担。
// 20 MP 上一个件的轮廓实测 15457 点、搬进 OverlayItem 要 1.15 ms，而件定位整个节点才 4.6 ms。
// 判据两条：① 点数被压到上限以内；② 抽稀之后仍然是**同一条闭合轮廓**——首尾点不能丢，
// 不然画出来差一小段合不拢；而且每个点都得落在斑点的外接框里（抽错索引会取到别处的坐标）
TEST_CASE("斑点: 大斑的叠加层轮廓按上限抽稀，首尾点仍在、形状不跑偏") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBlob(registry);
    REQUIRE(pTool);
    // 一个半径 500 的暗圆：HALCON 的区域轮廓走的是像素边界，一圈下来上万个点，足以越过 4000 的上限
    HImage img; img.GenImageConst("byte", 1400, 1400); img = img.ScaleImage(0.0, 200.0);
    HRegion big; big.GenCircle(700.0, 700.0, 500.0);
    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("roiRect1", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 1399.0}, {"c2", 1399.0}});
    ps.set("grayMin", 0.0); ps.set("grayMax", 100.0);    // 暗斑（底色 200）
    ps.set("areaMin", 1000.0);
    ps.set("countMin", 1.0); ps.set("countMax", 1.0);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    table.setImage("图像源", "image", img.PaintRegion(big, 20.0, "fill"));
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "斑点";
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    REQUIRE(table.scalar("斑点.count")[0].toDouble() == doctest::Approx(1.0));

    int nPolyline = 0;
    for (const OverlayItem& ovIt : overlaysFromList(table.scalar("斑点.overlay"))) {
        if (ovIt.kind != OverlayKind::Polyline) continue;   // ROI 框不算
        ++nPolyline;
        // ① 上限：抽稀后允许比上限多一个（补回的末点）
        CHECK(ovIt.pts.size() <= 4001);
        CHECK(ovIt.pts.size() > 100);          // 没被压成几个点——那样界面上就不成形了
        // ② 闭合：首尾两点应当相邻（同一条闭合轮廓的起点与终点）。抽稀把末点丢掉的话这里会是一大段
        REQUIRE(ovIt.pts.size() >= 2);
        const QPointF ptFirst = ovIt.pts.first(), ptLast = ovIt.pts.last();
        CHECK(std::hypot(ptFirst.x() - ptLast.x(), ptFirst.y() - ptLast.y()) < 5.0);
        // ③ 每个点都得落在圆的环带上（半径 500 ± 5）：抽错索引会取到别处的坐标，
        // 而那种错光看点数是照不出来的
        double dRMin = 1e9, dRMax = -1e9;
        for (const QPointF& pt : ovIt.pts) {
            const double dR = std::hypot(pt.x() - 700.0, pt.y() - 700.0);
            if (dR < dRMin) dRMin = dR;
            if (dR > dRMax) dRMax = dR;
        }
        CHECK(dRMin > 494.0);
        CHECK(dRMax < 506.0);
    }
    CHECK(nPolyline == 1);
}

namespace {
// 20261021 ZJH Q16a-P1：两行三列的暗方块（大小各异、行略有错落），给逐斑列表与四种排序用。
// 中心（行, 列）与边长：A(39,150) 12、B(42,30) 10、C(37,90) 8 | D(100,90) 14、E(103,150) 6、F(98,30) 16
HImage gridScene() {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 200.0);
    const double aR[] = {39.0, 42.0, 37.0, 100.0, 103.0, 98.0};      // 20261021 ZJH 中心行
    const double aC[] = {150.0, 30.0, 90.0, 90.0, 150.0, 30.0};      // 20261021 ZJH 中心列
    const double aS[] = {12.0, 10.0, 8.0, 14.0, 6.0, 16.0};          // 20261021 ZJH 边长
    HRegion all;
    all.GenEmptyRegion();
    for (int i = 0; i < 6; ++i) {
        HRegion sq;
        sq.GenRectangle1(aR[i] - aS[i] / 2.0, aC[i] - aS[i] / 2.0, aR[i] + aS[i] / 2.0 - 1.0, aC[i] + aS[i] / 2.0 - 1.0);
        all = all.Union2(sq);
    }
    return img.PaintRegion(all, 20.0, "fill");
}
// 20261021 ZJH Q16a-P1：列表转 std::vector<double>（doctest 打得出来）
std::vector<double> listOf(const ResultTable& table, const char* szKey) {
    std::vector<double> v;
    for (const QVariant& x : table.scalar(QString::fromUtf8(szKey))) v.push_back(x.toDouble());
    return v;
}
// 20261021 ZJH Q16a-P1：按 10 px 取整（中心有半像素偏移，排序只看大致位置）
std::vector<int> rounded(const std::vector<double>& v) {
    std::vector<int> out;
    for (double d : v) out.push_back(static_cast<int>(std::lround(d / 10.0) * 10));
    return out;
}
}

TEST_CASE("Q16a-P1 blob: per-blob rows / cols / areas lists follow the chosen order, stay parallel and are capped at 5000") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBlob(registry);
    REQUIRE(pTool);
    // 20261021 ZJH 输出声明：三个列表同轴 blob（不是 instance：斑点不是逐个检测的实例源，Q16-R3）
    int nBlobAxis = 0;
    for (const FieldDesc& fd : pTool->outputFields()) {
        if (fd.strName == QLatin1String("rows") || fd.strName == QLatin1String("cols") || fd.strName == QLatin1String("areas")) {
            CHECK(fd.strAxis == QStringLiteral("blob"));
            CHECK(fd.bMultiRow);
            ++nBlobAxis;
        }
    }
    CHECK(nBlobAxis == 3);
    auto runWith = [&](const char* szSort, ResultTable& table) {   // 20261021 ZJH 按某种排序跑一帧
        ParamSet ps;
        ps.set("shape", QStringLiteral("rect1"));
        ps.set("roiRect1", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 199.0}, {"c2", 199.0}});
        ps.set("grayMin", 0.0); ps.set("grayMax", 128.0);
        ps.set("sortBy", QString::fromLatin1(szSort));
        QString strErr;
        REQUIRE(pTool->applyParams(ps, &strErr));
        table.setImage("图像源", "image", gridScene());
        RunContext rc; rc.pTable = &table;
        ToolContext ctx(rc); ctx.strNode = "斑点";
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        REQUIRE(scalarAt0(table, "斑点.count") == doctest::Approx(6.0));
        REQUIRE(table.scalar("斑点.rows").size() == 6);
        REQUIRE(table.scalar("斑点.cols").size() == 6);
        REQUIRE(table.scalar("斑点.areas").size() == 6);
    };
    {   // 20261021 ZJH 面积从大到小：F 256、D 196、A 144、B 100、C 64、E 36
        ResultTable table;
        runWith("areaDesc", table);
        CHECK(listOf(table, "斑点.areas") == std::vector<double>{256.0, 196.0, 144.0, 100.0, 64.0, 36.0});
        CHECK(rounded(listOf(table, "斑点.cols")) == std::vector<int>{30, 90, 150, 30, 90, 150});
        // 20261021 ZJH 老字段不变：row / col 仍是最大斑（F）
        CHECK(scalarAt0(table, "斑点.row") == doctest::Approx(97.5));
        CHECK(scalarAt0(table, "斑点.col") == doctest::Approx(29.5));
    }
    {   // 20261021 ZJH 阅读顺序：行差 ≤ 中位斑高一半（12 / 2 = 6）的归一行——上排 B C A、下排 F D E
        ResultTable table;
        runWith("rowCol", table);
        CHECK(rounded(listOf(table, "斑点.cols")) == std::vector<int>{30, 90, 150, 30, 90, 150});
        CHECK(listOf(table, "斑点.areas") == std::vector<double>{100.0, 64.0, 144.0, 256.0, 196.0, 36.0});
    }
    {   // 20261021 ZJH 先列后行：左列 B F、中列 C D、右列 A E
        ResultTable table;
        runWith("colRow", table);
        CHECK(listOf(table, "斑点.areas") == std::vector<double>{100.0, 256.0, 64.0, 196.0, 144.0, 36.0});
    }
    {   // 20261021 ZJH 不排：连通域原序——三个列表的第 i 项是同一个斑
        ResultTable table;
        runWith("none", table);
        const std::vector<double> vecA = listOf(table, "斑点.areas"), vecC = listOf(table, "斑点.cols");
        for (std::size_t i = 0; i < vecA.size(); ++i) {
            if (vecA[i] == 256.0) CHECK(std::lround(vecC[i]) == 30);    // 20261021 ZJH F 在左列
            if (vecA[i] == 36.0) CHECK(std::lround(vecC[i]) == 150);    // 20261021 ZJH E 在右列
        }
    }
    {   // 20261021 ZJH 参数往返：sortBy 落盘、老配方缺键回落 none
        QJsonObject o; pTool->save(o);
        CHECK(o.value(QStringLiteral("sortBy")).toString() == QStringLiteral("none"));
        o.remove(QStringLiteral("sortBy"));
        std::unique_ptr<ITool> pOld = registry.create("Blob");
        pOld->load(o);
        QJsonObject o2; pOld->save(o2);
        CHECK(o2.value(QStringLiteral("sortBy")).toString() == QStringLiteral("none"));
    }
    {   // 20261021 ZJH 上限（取舍 A-b）：300×300 每隔 3 px 一个孤点 = 10000 个斑——个数照报全数、列表只给 5000
        HImage img; img.GenImageConst("byte", 300, 300); img = img.ScaleImage(0.0, 200.0);
        HTuple htR, htC;
        for (int r = 0; r < 300; r += 3) {
            for (int c = 0; c < 300; c += 3) { htR.Append(r); htC.Append(c); }
        }
        HRegion dots;
        dots.GenRegionPoints(htR, htC);
        ParamSet ps;
        ps.set("shape", QStringLiteral("rect1"));
        ps.set("roiRect1", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 299.0}, {"c2", 299.0}});
        ps.set("grayMin", 0.0); ps.set("grayMax", 128.0);
        ps.set("areaMin", 1.0);
        ps.set("sortBy", QStringLiteral("rowCol"));
        QString strErr;
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable table;
        table.setImage("图像源", "image", img.PaintRegion(dots, 20.0, "fill"));
        RunContext rc; rc.pTable = &table;
        ToolContext ctx(rc); ctx.strNode = "斑点";
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(10000.0));
        CHECK(table.scalar("斑点.rows").size() == 5000);
        CHECK(table.scalar("斑点.areas").size() == 5000);
        CHECK(table.scalar("斑点.rows").front().toDouble() == doctest::Approx(0.0));   // 20261021 ZJH 阅读顺序：从左上角起
        CHECK(table.scalar("斑点.cols").at(1).toDouble() == doctest::Approx(3.0));
    }
}

TEST_CASE("Q16a review blob: a slanted row stays one row in reading order, the cap applies after sorting, and the lists clear on a failed run") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadBlob(registry);
    REQUIRE(pTool);
    QString strErr;
    {   // 20261021 ZJH 评审 A-A5：两行各三个 16×16 的方块、每行往右上斜（行 50 / 45 / 40、列 30 / 130 / 230）——锚定带首会把 c30 切到下一行
        HImage img; img.GenImageConst("byte", 260, 260); img = img.ScaleImage(0.0, 200.0);
        HRegion all; all.GenEmptyRegion();
        const double aR[] = {50.0, 45.0, 40.0, 150.0, 145.0, 140.0};
        const double aC[] = {30.0, 130.0, 230.0, 30.0, 130.0, 230.0};
        for (int i = 0; i < 6; ++i) {
            HRegion sq; sq.GenRectangle1(aR[i] - 8.0, aC[i] - 8.0, aR[i] + 7.0, aC[i] + 7.0);
            all = all.Union2(sq);
        }
        ParamSet ps;
        ps.set("shape", QStringLiteral("rect1"));
        ps.set("roiRect1", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 259.0}, {"c2", 259.0}});
        ps.set("grayMin", 0.0); ps.set("grayMax", 128.0);
        ps.set("sortBy", QStringLiteral("rowCol"));
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable table;
        table.setImage("图像源", "image", img.PaintRegion(all, 20.0, "fill"));
        RunContext rc; rc.pTable = &table;
        ToolContext ctx(rc); ctx.strNode = "斑点";
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(rounded(listOf(table, "斑点.cols")) == std::vector<int>{30, 130, 230, 30, 130, 230});
        // 20261021 ZJH 评审 B §2：先跑出斑、再跑一帧没有输入图——三个列表清空（不留上一帧的斑）
        ResultTable table2 = table;
        table2.setImage("别的", "image", img);
        ps.set("imageFrom", QStringLiteral("没有这个.image"));
        REQUIRE(pTool->applyParams(ps, &strErr));
        RunContext rc2; rc2.pTable = &table2;
        ToolContext ctx2(rc2); ctx2.strNode = "斑点";
        CHECK(pTool->run(ctx2) == ToolStatus::BadInput);
        CHECK(table2.scalar("斑点.rows").isEmpty());
        CHECK(table2.scalar("斑点.areas").isEmpty());
    }
    {   // 20261021 ZJH 评审 B §2：先排序再截 5000——10000 个孤点，最下面一行改成 2×2（面积 4）；面积从大到小时它们排在最前（先截再排就截没了）
        HImage img; img.GenImageConst("byte", 300, 300); img = img.ScaleImage(0.0, 200.0);
        HTuple htR, htC;
        for (int r = 0; r < 297; r += 3) {
            for (int c = 0; c < 300; c += 3) { htR.Append(r); htC.Append(c); }
        }
        HRegion dots; dots.GenRegionPoints(htR, htC);
        for (int c = 0; c < 300; c += 3) {   // 20261021 ZJH 最下面一行：2×2
            HRegion sq; sq.GenRectangle1(297.0, c, 298.0, c + 1.0);
            dots = dots.Union2(sq);
        }
        ParamSet ps;
        ps.set("shape", QStringLiteral("rect1"));
        ps.set("roiRect1", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 299.0}, {"c2", 299.0}});
        ps.set("grayMin", 0.0); ps.set("grayMax", 128.0);
        ps.set("areaMin", 1.0);
        ps.set("sortBy", QStringLiteral("areaDesc"));
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable table;
        table.setImage("图像源", "image", img.PaintRegion(dots, 20.0, "fill"));
        RunContext rc; rc.pTable = &table;
        ToolContext ctx(rc); ctx.strNode = "斑点";
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(scalarAt0(table, "斑点.count") == doctest::Approx(10000.0));
        REQUIRE(table.scalar("斑点.areas").size() == 5000);
        CHECK(table.scalar("斑点.areas").front().toDouble() == doctest::Approx(4.0));
        CHECK(table.scalar("斑点.areas").at(99).toDouble() == doctest::Approx(4.0));
        CHECK(table.scalar("斑点.areas").at(100).toDouble() == doctest::Approx(1.0));
        CHECK(table.scalar("斑点.rows").front().toDouble() == doctest::Approx(297.5));
    }
    {   // 20261021 ZJH 评审 B §2：分带容差钉在「中位斑高 × 0.5」——两个 16×16 的方块（容差 8），右边的高一点：
        //   行差 7 归同一带（按列：左先），行差 9 分两带（按行：高的先）。原有用例对系数 0.32–3 倍都绿
        for (const int nDiff : {7, 9}) {
            INFO("row diff " << nDiff);
            HImage img; img.GenImageConst("byte", 260, 120); img = img.ScaleImage(0.0, 200.0);
            HRegion left, right;
            left.GenRectangle1(50.0 + nDiff, 42.0, 65.0 + nDiff, 57.0);   // 20261021 ZJH 左块（低的那个）
            right.GenRectangle1(50.0, 192.0, 65.0, 207.0);                // 20261021 ZJH 右块
            ParamSet ps;
            ps.set("shape", QStringLiteral("rect1"));
            ps.set("roiRect1", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 119.0}, {"c2", 259.0}});
            ps.set("grayMin", 0.0); ps.set("grayMax", 128.0);
            ps.set("sortBy", QStringLiteral("rowCol"));
            REQUIRE(pTool->applyParams(ps, &strErr));
            ResultTable table;
            table.setImage("图像源", "image", img.PaintRegion(left.Union2(right), 20.0, "fill"));
            RunContext rc; rc.pTable = &table;
            ToolContext ctx(rc); ctx.strNode = "斑点";
            REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
            CHECK(rounded(listOf(table, "斑点.cols")) == (nDiff == 7 ? std::vector<int>{50, 200} : std::vector<int>{200, 50}));
        }
    }
}
