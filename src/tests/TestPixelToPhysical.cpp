// 20260913 ZJH M5-T3 像素转物理节点。六组用例，每组照住一个设计选择：
//   ① 单位与判定——输出与上下限都走**物理单位**（缺省 µm），面积的换算系数是长度系数的**平方**、
//      单位后缀带 ²。漏平方是面积换算最典型的错，而量纲看着还挺像，必须专门照一条。
//   ② **精确档确实是精确的**（本文件最要紧的一条）：非线性标定下，两点距离必须等于
//      「两端各自映到世界再求距离」，而**不等于**「像素距离 × 标称比例」。若哪天有人把 twoPoints
//      简化成后者，这条立刻红——而在无畸变的合成标定下两者恒等，所以这一组必须用带畸变的标定。
//   ③ 圆直径也走精确档：各向异性标定下「半径 × 比例」与「两条对径弦的平均」明显不同。
//   ④ 没有标定 → ConfigError，**不退化成 1 mm/px**。退化会给出一个量纲对、数值全错的读数。
//   ⑤ 上游接线错误（缺字段）判 BadInput，上游没量到（NaN）判**业务 NG**——两者性质不同，
//      前者是设备/配置故障要停机查，后者是这一件不合格要继续跑。
//   ⑥ 参数校验：上游节点名必填、长度/面积必须指定字段名。
#include <doctest/doctest.h>
#include "CalibTable.h"
#include "CheckItem.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QVariantMap>
#include <cmath>

using namespace quartz::vision;
using namespace quartz::abi;

namespace {

constexpr double kPi = 3.14159265358979323846;

std::unique_ptr<ITool> loadTool(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("PixelToPhysical"));
}

// 20260913 ZJH 节点名走 QString::fromUtf8：源文件是 UTF-8，用 QLatin1String 会把中文的多字节按
// Latin-1 逐字节解释成乱码，写进表里的键与算子按参数查的键对不上，表现是「明明喂了数据却报上游缺字段」
QString node(const char* sz) { return QString::fromUtf8(sz); }

void putScalar(ResultTable& table, const char* szNode, const char* szField, double dValue) {
    table.setScalar(node(szNode), QString::fromUtf8(szField), {dValue});
}

// 20260913 ZJH 一份带真实畸变的标定（与 TestCalibTable 的合成相机同一套参数）：
// 8 mm 镜头、7.4 µm 像元、652×494、世界平面在光轴前 300 mm，κ=−1000
CalibTable distortedCalib() {
    CalibPlateData plate;
    plate.strCameraType = QStringLiteral("area_scan_division");
    plate.vecCamPar = {0.008, -1000.0, 7.4e-6, 7.4e-6, 326.0, 247.0, 652.0, 494.0};
    plate.vecPose   = {0.0, 0.0, 0.3, 0.0, 0.0, 0.0, 0.0};
    plate.nImageWidth = 652;
    plate.nImageHeight = 494;
    CalibTable calib;
    QString strErr;
    REQUIRE_MESSAGE(calib.setPlate(plate, &strErr), strErr.toStdString());
    return calib;
}

// 20260913 ZJH 各向异性的九点标定：X（沿列）0.05 mm/px、Y（沿行）0.02 mm/px
CalibTable anisotropicCalib() {
    QVector<CalibPointPair> vec;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            CalibPointPair p;
            p.dRow = 30.0 + i * 150.0;
            p.dCol = 40.0 + j * 150.0;
            p.dXMm = p.dCol * 0.05;
            p.dYMm = p.dRow * 0.02;
            vec.push_back(p);
        }
    }
    CalibTable calib;
    QString strErr;
    REQUIRE_MESSAGE(calib.setNPoint(vec, false, &strErr), strErr.toStdString());
    return calib;
}

// 20260913 ZJH 跑一轮：装参数、接标定、执行。返回状态，结果留在传进来的表里
ToolStatus runTool(ITool& tool, ResultTable& table, const ICalibView* pCalib, const ParamSet& ps,
                   QString* pErr = nullptr) {
    QString strErr;
    if (!tool.applyParams(ps, &strErr)) {
        if (pErr) *pErr = strErr;
        return ToolStatus::ConfigError;
    }
    RunContext rc;
    rc.pTable = &table;
    rc.pCalib = pCalib;
    ToolContext ctx(rc);
    ctx.strNode = node("换算");
    const ToolStatus st = tool.run(ctx);
    if (pErr) *pErr = ctx.strError;
    return st;
}

double scalarOf(const ResultTable& table, const char* szField) {
    const QVariantList lst = table.scalar(ResultTable::keyOf(node("换算"), QString::fromUtf8(szField)));
    return lst.isEmpty() ? std::numeric_limits<double>::quiet_NaN() : lst[0].toDouble();
}

CheckItem itemOf(const ResultTable& table) {
    const QVariantList lst = table.scalar(ResultTable::keyOf(node("换算"), QLatin1String(kFieldItems)));
    REQUIRE(lst.size() == 1);
    return CheckItem::fromVariant(lst[0].toMap());
}

}   // namespace

// ============================================================================
// ① 单位与判定
// ============================================================================
TEST_CASE("像素转物理 ①: 输出与判定都走物理单位，面积按平方换算") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "PixelToPhysical");
    CHECK(pTool->category() == "测量");

    CalibTable calib;
    QString strErr;
    REQUIRE(calib.setScale(0.002, &strErr));        // 2 µm/px

    SUBCASE("两点距离，缺省 µm") {
        ResultTable table;
        putScalar(table, "卡尺", "row1", 100.0);
        putScalar(table, "卡尺", "col1", 100.0);
        putScalar(table, "卡尺", "row2", 100.0);
        putScalar(table, "卡尺", "col2", 200.0);     // 水平 100 px
        ParamSet ps;
        ps.set("kind", QStringLiteral("twoPoints"));
        ps.set("nodeA", node("卡尺"));
        REQUIRE(runTool(*pTool, table, &calib, ps, &strErr) == ToolStatus::Ok);
        // 100 px × 2 µm/px = 200 µm
        CHECK(scalarOf(table, "value") == doctest::Approx(200.0).epsilon(1e-9));
        const CheckItem it = itemOf(table);
        CHECK(it.strUnit == "um");
        CHECK(it.strName == "两点距离");
        CHECK(it.bOk);                               // 没填上下限 = 不判，恒通过
    }
    SUBCASE("切成 mm，同一段读数差 1000 倍") {
        ResultTable table;
        putScalar(table, "卡尺", "row1", 100.0);
        putScalar(table, "卡尺", "col1", 100.0);
        putScalar(table, "卡尺", "row2", 100.0);
        putScalar(table, "卡尺", "col2", 200.0);
        ParamSet ps;
        ps.set("kind", QStringLiteral("twoPoints"));
        ps.set("nodeA", node("卡尺"));
        ps.set("unit", QStringLiteral("mm"));
        REQUIRE(runTool(*pTool, table, &calib, ps, &strErr) == ToolStatus::Ok);
        CHECK(scalarOf(table, "value") == doctest::Approx(0.2).epsilon(1e-9));
        CHECK(itemOf(table).strUnit == "mm");
    }
    SUBCASE("面积按**平方**换算，单位后缀带 ²") {
        ResultTable table;
        putScalar(table, "斑点", "area", 10000.0);   // px²
        putScalar(table, "斑点", "row", 200.0);
        putScalar(table, "斑点", "col", 300.0);
        ParamSet ps;
        ps.set("kind", QStringLiteral("area"));
        ps.set("nodeA", node("斑点"));
        ps.set("valueField", QStringLiteral("area"));
        REQUIRE(runTool(*pTool, table, &calib, ps, &strErr) == ToolStatus::Ok);
        // 10000 px² × (2 µm/px)² = 40000 µm²。若漏了平方会得到 20000，两者都是「像模像样」的数
        CHECK(scalarOf(table, "value") == doctest::Approx(40000.0).epsilon(1e-9));
        CHECK(itemOf(table).strUnit == "um²");
    }
    SUBCASE("上下限按物理单位判") {
        ResultTable table;
        putScalar(table, "卡尺", "row1", 100.0);
        putScalar(table, "卡尺", "col1", 100.0);
        putScalar(table, "卡尺", "row2", 100.0);
        putScalar(table, "卡尺", "col2", 200.0);     // 200 µm
        ParamSet ps;
        ps.set("kind", QStringLiteral("twoPoints"));
        ps.set("nodeA", node("卡尺"));
        ps.set("valueMin", 190.0);
        ps.set("valueMax", 210.0);
        REQUIRE(runTool(*pTool, table, &calib, ps, &strErr) == ToolStatus::Ok);
        CHECK(itemOf(table).bOk);
        CHECK(table.scalar(ResultTable::keyOf(node("换算"), QLatin1String(kFieldOk)))[0].toBool());
        // 收紧到 205–210：同一个读数变 NG，但**算子仍然返回 Ok**——量到了一个不合格的值不是算子失败
        ps.set("valueMin", 205.0);
        REQUIRE(runTool(*pTool, table, &calib, ps, &strErr) == ToolStatus::Ok);
        CHECK_FALSE(itemOf(table).bOk);
    }
}

// ============================================================================
// ② 精确档确实是精确的 —— 本文件最要紧的一条
// ============================================================================
// 20260913 ZJH 判据：带畸变的标定下，twoPoints 的读数必须等于「两端各自映到世界再求距离」，
// 而与「像素距离 × 标称比例」明显不同。后者正是把这一步做成近似的写法。
// 无畸变时两者恒等，所以这一组**必须**用带畸变的标定——用 scale 标定是照不出来的。
TEST_CASE("像素转物理 ②: 畸变下两点距离走精确映射，不是「像素距离 × 比例」") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    const CalibTable calib = distortedCalib();

    // 20260913 ZJH 取**画面角落上的一小段**，不取横跨全图的长对角线。理由：近似档用的是画面中心的
    // 标称比例，而长线段会把中心附近与边缘的偏差**互相抵消**（实测横跨全图只差 0.66%），
    // 角落上的短段则整段都处在局部比例与标称比例相差最大的地方，差异才显出来。
    // 这也正是「近似档在什么情况下会坑人」的现实写照：小尺寸、偏离视场中心的量测
    const double dR1 = 25.0, dC1 = 25.0, dR2 = 25.0, dC2 = 125.0;
    ResultTable table;
    putScalar(table, "拟合线", "row1", dR1);
    putScalar(table, "拟合线", "col1", dC1);
    putScalar(table, "拟合线", "row2", dR2);
    putScalar(table, "拟合线", "col2", dC2);
    ParamSet ps;
    ps.set("kind", QStringLiteral("twoPoints"));
    ps.set("nodeA", node("拟合线"));
    ps.set("unit", QStringLiteral("mm"));
    QString strErr;
    REQUIRE(runTool(*pTool, table, &calib, ps, &strErr) == ToolStatus::Ok);
    const double dGot = scalarOf(table, "value");

    // 地面真值：两端各自映到世界再求距离（这就是「精确」的定义）
    double dX1 = 0.0, dY1 = 0.0, dX2 = 0.0, dY2 = 0.0;
    REQUIRE(calib.pixelToWorldMm(dR1, dC1, &dX1, &dY1));
    REQUIRE(calib.pixelToWorldMm(dR2, dC2, &dX2, &dY2));
    const double dExact = std::hypot(dX2 - dX1, dY2 - dY1);
    // 对照：把它做成近似会得到的数
    const double dNaive = std::hypot(dR2 - dR1, dC2 - dC1) * calib.mmPerPixel();
    INFO("精确 ", dExact, " mm；节点给出 ", dGot, " mm；若按「像素距离 × 标称比例」会是 ", dNaive, " mm");
    CHECK(dGot == doctest::Approx(dExact).epsilon(1e-9));
    // 两者必须拉得开，否则这一组用例本身没有分辨力。
    // 实测：精确 28.12 mm、近似 27.75 mm，差 0.37 mm = **1.32%**；门槛取 0.5%，留 2.6 倍余量。
    // 对照：同一套标定换成横跨全图的长对角线只差 0.66%（中心与边缘的偏差互相抵消了），
    // 所以这一段必须选在角落——这也是「近似档什么时候会坑人」的答案：小尺寸、偏离视场中心的量测
    CHECK(std::fabs(dExact - dNaive) > dExact * 0.005);
    // 顺带：非线性标志要如实报上去，界面据此提示「这套标定含畸变校正」
    CHECK(table.scalar(ResultTable::keyOf(node("换算"), QStringLiteral("nonlinear")))[0].toBool());
}

// ============================================================================
// ③ 圆直径也走精确档
// ============================================================================
// 20260913 ZJH 各向异性标定（横 0.05、竖 0.02 mm/px）下，「半径 × 标称比例 × 2」给的是几何平均，
// 与真实的横竖直径都不等。本节点取两条对径弦的平均——那才是这个圆在物理世界里的代表直径。
// 找圆是测量类最常用的一个，这条差别在现场直接体现为「量出来的孔径不对」
TEST_CASE("像素转物理 ③: 各向异性下圆直径取两条对径弦的平均，不是半径×比例") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    const CalibTable calib = anisotropicCalib();

    const double dRadius = 100.0;
    ResultTable table;
    putScalar(table, "找圆", "row", 200.0);
    putScalar(table, "找圆", "col", 300.0);
    putScalar(table, "找圆", "radius", dRadius);
    ParamSet ps;
    ps.set("kind", QStringLiteral("circle"));
    ps.set("nodeA", node("找圆"));
    ps.set("unit", QStringLiteral("mm"));
    QString strErr;
    REQUIRE(runTool(*pTool, table, &calib, ps, &strErr) == ToolStatus::Ok);

    // 横直径 = 200 px × 0.05 = 10 mm；竖直径 = 200 px × 0.02 = 4 mm；平均 7 mm
    const double dExpect = 0.5 * (2 * dRadius * 0.05 + 2 * dRadius * 0.02);
    // 对照：半径 × 标称比例（几何平均 √(0.05×0.02) ≈ 0.0316）× 2 ≈ 6.32 mm
    const double dNaive = 2 * dRadius * calib.mmPerPixel();
    INFO("节点给出 ", scalarOf(table, "value"), " mm；两弦平均应为 ", dExpect,
         "；若按半径×标称比例会是 ", dNaive);
    CHECK(scalarOf(table, "value") == doctest::Approx(dExpect).epsilon(1e-6));
    CHECK(std::fabs(dExpect - dNaive) > 0.5);        // 两者相差 0.68 mm，用例有分辨力
    CHECK(itemOf(table).strName == "直径");
}

// 20260913 ZJH 近似档的方向参数确实在起作用：各向异性下，同一段长度横着量与竖着量必须不同。
// 若有人把 lengthMmAt 的方向丢掉、退化成「长度 × 标称比例」，这条立刻红
TEST_CASE("像素转物理 ③: 近似档的长度按方向换算") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    const CalibTable calib = anisotropicCalib();

    ResultTable table;
    putScalar(table, "卡尺", "width", 200.0);
    putScalar(table, "卡尺", "row", 200.0);
    putScalar(table, "卡尺", "col", 300.0);
    ParamSet ps;
    ps.set("kind", QStringLiteral("length"));
    ps.set("nodeA", node("卡尺"));
    ps.set("valueField", QStringLiteral("width"));
    ps.set("unit", QStringLiteral("mm"));
    QString strErr;

    ps.set("dirDeg", 0.0);                            // 沿列（水平）→ 0.05 mm/px
    REQUIRE(runTool(*pTool, table, &calib, ps, &strErr) == ToolStatus::Ok);
    CHECK(scalarOf(table, "value") == doctest::Approx(200.0 * 0.05).epsilon(1e-6));
    ps.set("dirDeg", 90.0);                           // 沿行（竖直）→ 0.02 mm/px
    REQUIRE(runTool(*pTool, table, &calib, ps, &strErr) == ToolStatus::Ok);
    CHECK(scalarOf(table, "value") == doctest::Approx(200.0 * 0.02).epsilon(1e-6));
}

// ============================================================================
// ④ 没有标定
// ============================================================================
// 20260913 ZJH 这一条守的是一条**产品决定**：宁可报错，也不给一个「量纲看着对、数值全错」的读数。
// 退化成 1 mm/px 的后果是每一件都判 NG（或都判 OK），而没有任何一条信息指向「这个工位没标定」
TEST_CASE("像素转物理 ④: 没有标定报配置错，不退化成 1 mm/px") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);

    ResultTable table;
    putScalar(table, "卡尺", "row1", 100.0);
    putScalar(table, "卡尺", "col1", 100.0);
    putScalar(table, "卡尺", "row2", 100.0);
    putScalar(table, "卡尺", "col2", 200.0);
    ParamSet ps;
    ps.set("kind", QStringLiteral("twoPoints"));
    ps.set("nodeA", node("卡尺"));
    QString strErr;

    // 完全没接标定
    CHECK(runTool(*pTool, table, nullptr, ps, &strErr) == ToolStatus::ConfigError);
    CHECK(strErr.contains(QStringLiteral("没有标定")));
    CHECK(std::isnan(scalarOf(table, "value")));      // 没有写出任何读数

    // 接了一个空的 CalibTable（hasScale 为假）——同样要挡住，不能因为「指针非空」就往下走
    const CalibTable empty;
    CHECK(runTool(*pTool, table, &empty, ps, &strErr) == ToolStatus::ConfigError);
    CHECK(std::isnan(scalarOf(table, "value")));
}

// ============================================================================
// ⑤ 接线错误 vs 业务 NG
// ============================================================================
// 20260913 ZJH 两者性质完全不同，处置也不同：接线错误是配置/设备问题，要停机去查；
// 上游没量到是这一件不合格，产线要继续跑。混成同一种状态会让现场要么把故障当废品、要么把废品当故障
TEST_CASE("像素转物理 ⑤: 上游缺字段判接线错误，上游 NaN 判业务 NG") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    CalibTable calib;
    QString strErr;
    REQUIRE(calib.setScale(0.002, &strErr));

    SUBCASE("节点名写错 → BadInput") {
        ResultTable table;
        putScalar(table, "卡尺", "row1", 100.0);
        ParamSet ps;
        ps.set("kind", QStringLiteral("twoPoints"));
        ps.set("nodeA", node("卡尺写错了"));
        CHECK(runTool(*pTool, table, &calib, ps, &strErr) == ToolStatus::BadInput);
        CHECK(strErr.contains(QStringLiteral("上游缺字段")));
    }
    SUBCASE("上游字段是字符串 → BadInput（不能静默当 0）") {
        ResultTable table;
        table.setScalar(node("读码"), QStringLiteral("row"), {QStringLiteral("ABC123")});
        table.setScalar(node("读码"), QStringLiteral("col"), {QStringLiteral("ABC123")});
        ParamSet ps;
        ps.set("kind", QStringLiteral("point"));
        ps.set("nodeA", node("读码"));
        CHECK(runTool(*pTool, table, &calib, ps, &strErr) == ToolStatus::BadInput);
        CHECK(strErr.contains(QStringLiteral("不是数值")));
    }
    // 20260928 ZJH ⑤a：取值字段指着多值字段（卡尺阵列的 values、匹配的 scores……）不取第一个——报接线错误并点名几个值
    SUBCASE("⑤a 取值字段是多值 → BadInput（不静默取第一个）") {
        ResultTable table;
        table.setScalar(node("阵列"), QStringLiteral("values"), {10.0, 11.0, 12.0});
        putScalar(table, "阵列", "row", 100.0);
        putScalar(table, "阵列", "col", 100.0);
        ParamSet ps;
        ps.set("kind", QStringLiteral("length"));
        ps.set("nodeA", node("阵列"));
        ps.set("valueField", QStringLiteral("values"));
        CHECK(runTool(*pTool, table, &calib, ps, &strErr) == ToolStatus::BadInput);
        CHECK(strErr.contains(QStringLiteral("3 个值")));
    }
    SUBCASE("⑤a 近似档的锚点 row/col 是多值 → BadInput（不静默退回画面中心）") {
        ResultTable table;
        putScalar(table, "卡尺", "width", 200.0);
        table.setScalar(node("卡尺"), QStringLiteral("row"), {100.0, 200.0});
        putScalar(table, "卡尺", "col", 300.0);
        ParamSet ps;
        ps.set("kind", QStringLiteral("length"));
        ps.set("nodeA", node("卡尺"));
        ps.set("valueField", QStringLiteral("width"));
        CHECK(runTool(*pTool, table, &calib, ps, &strErr) == ToolStatus::BadInput);
        CHECK(strErr.contains(QStringLiteral("2 个值")));
    }
    SUBCASE("上游这一帧没量到（NaN）→ 算子成功，判定 NG") {
        const double dNaN = std::numeric_limits<double>::quiet_NaN();
        ResultTable table;
        putScalar(table, "找圆", "row", dNaN);
        putScalar(table, "找圆", "col", dNaN);
        putScalar(table, "找圆", "radius", dNaN);
        ParamSet ps;
        ps.set("kind", QStringLiteral("circle"));
        ps.set("nodeA", node("找圆"));
        // 20260913 ZJH 状态是 Ok（设备没毛病），但 ok 字段为假（这一件不合格）。
        // NaN 永远不在范围内是 CheckItem::inRange 的契约，不是这里另立的规矩
        CHECK(runTool(*pTool, table, &calib, ps, &strErr) == ToolStatus::Ok);
        CHECK(std::isnan(scalarOf(table, "value")));
        CHECK_FALSE(itemOf(table).bOk);
        CHECK_FALSE(table.scalar(ResultTable::keyOf(node("换算"), QLatin1String(kFieldOk)))[0].toBool());
    }
}

// ============================================================================
// ⑥ 参数校验
// ============================================================================
TEST_CASE("像素转物理 ⑥: 必填项在装载参数时就挡住") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    QString strErr;

    // 20260913 ZJH 上游节点名留空不能等到运行期才报「上游缺字段：.row」——那句话看不出是没填还是填错
    ParamSet ps;
    ps.set("kind", QStringLiteral("twoPoints"));
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains(QStringLiteral("上游节点名")));

    ps.set("nodeA", node("卡尺"));
    ps.set("kind", QStringLiteral("length"));
    ps.set("valueField", QString());
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains(QStringLiteral("字段名")));

    ps.set("valueField", QStringLiteral("width"));
    CHECK(pTool->applyParams(ps, &strErr));

    // save/load 恒等：方案存盘再读回来，参数一个不丢
    QJsonObject o;
    pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("PixelToPhysical"));
    REQUIRE(pOther);
    pOther->load(o);
    QJsonObject o2;
    pOther->save(o2);
    CHECK(o == o2);
}

// ============================================================================
// 20260929 ZJH ③ 修复（P4-1）：近似档的锚点不依赖本轮的帧
// ============================================================================
// 产线文件 / 文件夹来源工位的 rc.frame 是节拍帧（有壳、hoImage 没初始化），原来上游没有 row/col 时锚点退到「本轮图的中心」，
// Height() 抛异常 → 每件 Failed；而试跑、批跑的帧有图，照样出数——同一份方案试跑好好的、上线全挂。卡尺偏偏没有 row/col（只有两条边），
// 「卡尺 → 像素转物理」必中。现在锚点依次取：row/col → 两端点中点（拟合直线）→ 两条边中点（卡尺）→ 结果表里图像源的图幅中心 → 本轮的图（先判有没有图）
namespace {
// 20260929 ZJH 跑一轮，rc.frame 给产线那种节拍帧（有壳、没图）
ToolStatus runToolTick(ITool& tool, ResultTable& table, const ICalibView* pCalib, const ParamSet& ps, QString* pErr = nullptr) {
    QString strErr;
    if (!tool.applyParams(ps, &strErr)) {
        if (pErr) *pErr = strErr;
        return ToolStatus::ConfigError;
    }
    RunContext rc;
    rc.pTable = &table;
    rc.pCalib = pCalib;
    rc.frame = std::make_shared<Frame>();   // 节拍帧：hoImage 没初始化
    ToolContext ctx(rc);
    ctx.strNode = node("换算");
    const ToolStatus st = tool.run(ctx);
    if (pErr) *pErr = ctx.strError;
    return st;
}
ParamSet lengthOf(const char* szNode) {
    ParamSet ps;
    ps.set("kind", QStringLiteral("length"));
    ps.set("nodeA", node(szNode));
    ps.set("valueField", QStringLiteral("value"));
    ps.set("unit", QStringLiteral("mm"));
    return ps;
}
}   // namespace

TEST_CASE("③ 修复 像素转物理: 近似档锚点不依赖本轮的帧——两条边 / 两端点中点、图像源图幅，节拍帧也不失败") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    const CalibTable calib = anisotropicCalib();   // x = 列 × 0.05、y = 行 × 0.02：输出的 x / y 反推锚点落在哪
    QString strErr;
    SUBCASE("卡尺上游（没有 row/col，只有两条边）：锚点取两条边的中点") {
        ResultTable table;
        putScalar(table, "卡尺", "value", 200.0);
        putScalar(table, "卡尺", "edge1Row", 100.0);
        putScalar(table, "卡尺", "edge1Col", 250.0);
        putScalar(table, "卡尺", "edge2Row", 100.0);
        putScalar(table, "卡尺", "edge2Col", 450.0);
        REQUIRE_MESSAGE(runToolTick(*pTool, table, &calib, lengthOf("卡尺"), &strErr) == ToolStatus::Ok, strErr.toStdString());
        CHECK(scalarOf(table, "x") == doctest::Approx(350.0 * 0.05).epsilon(1e-6));   // 锚点 (100, 350)
        CHECK(scalarOf(table, "y") == doctest::Approx(100.0 * 0.02).epsilon(1e-6));
        CHECK(scalarOf(table, "value") == doctest::Approx(200.0 * 0.05).epsilon(1e-6));
    }
    SUBCASE("拟合直线那种上游（两端点）：锚点取两端点中点") {
        ResultTable table;
        putScalar(table, "线", "value", 100.0);
        putScalar(table, "线", "row1", 300.0);
        putScalar(table, "线", "col1", 100.0);
        putScalar(table, "线", "row2", 300.0);
        putScalar(table, "线", "col2", 300.0);
        REQUIRE_MESSAGE(runToolTick(*pTool, table, &calib, lengthOf("线"), &strErr) == ToolStatus::Ok, strErr.toStdString());
        CHECK(scalarOf(table, "x") == doctest::Approx(200.0 * 0.05).epsilon(1e-6));   // 锚点 (300, 200)
        CHECK(scalarOf(table, "y") == doctest::Approx(300.0 * 0.02).epsilon(1e-6));
    }
    SUBCASE("上游一个位置都没有：用结果表里图像源的图幅中心") {
        ResultTable table;
        putScalar(table, "量", "value", 100.0);
        table.setScalar(node("图像源"), QStringLiteral("width"), {qlonglong(640)});
        table.setScalar(node("图像源"), QStringLiteral("height"), {qlonglong(480)});
        REQUIRE_MESSAGE(runToolTick(*pTool, table, &calib, lengthOf("量"), &strErr) == ToolStatus::Ok, strErr.toStdString());
        CHECK(scalarOf(table, "x") == doctest::Approx(320.0 * 0.05).epsilon(1e-6));   // 锚点 (240, 320)
        CHECK(scalarOf(table, "y") == doctest::Approx(240.0 * 0.02).epsilon(1e-6));
    }
    SUBCASE("什么都没有、本轮是节拍帧：说清要一个位置（接线问题），不是 HALCON 异常") {
        ResultTable table;
        putScalar(table, "量", "value", 100.0);
        CHECK(runToolTick(*pTool, table, &calib, lengthOf("量"), &strErr) == ToolStatus::BadInput);
        CHECK(strErr.contains(QStringLiteral("要一个位置")));
    }
    SUBCASE("这一件没量到（NaN）：直接业务 NG，不去找锚点") {
        ResultTable table;
        putScalar(table, "量", "value", std::numeric_limits<double>::quiet_NaN());
        CHECK(runToolTick(*pTool, table, &calib, lengthOf("量"), &strErr) == ToolStatus::Ok);
        CHECK(std::isnan(scalarOf(table, "value")));
        CHECK_FALSE(itemOf(table).bOk);
    }
    SUBCASE("两条边一条没量到（NaN）：不取这一对，退到下一种") {
        ResultTable table;
        putScalar(table, "卡尺", "value", 200.0);
        putScalar(table, "卡尺", "edge1Row", 100.0);
        putScalar(table, "卡尺", "edge1Col", 250.0);
        putScalar(table, "卡尺", "edge2Row", std::numeric_limits<double>::quiet_NaN());
        putScalar(table, "卡尺", "edge2Col", std::numeric_limits<double>::quiet_NaN());
        table.setScalar(node("图像源"), QStringLiteral("width"), {qlonglong(640)});
        table.setScalar(node("图像源"), QStringLiteral("height"), {qlonglong(480)});
        REQUIRE_MESSAGE(runToolTick(*pTool, table, &calib, lengthOf("卡尺"), &strErr) == ToolStatus::Ok, strErr.toStdString());
        CHECK(scalarOf(table, "x") == doctest::Approx(320.0 * 0.05).epsilon(1e-6));   // 图幅中心
    }
}

// 20260929 ZJH ③ 修复（顺带）：取值字段缺省原来是「width」、提示写「卡尺的 width」——卡尺出的叫 value（全仓只有图像源出 width）
TEST_CASE("③ 修复 像素转物理: 取值字段缺省是 value（卡尺的量测值），不写也能接卡尺") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    const CalibTable calib = anisotropicCalib();
    ResultTable table;
    putScalar(table, "卡尺", "value", 200.0);
    putScalar(table, "卡尺", "row", 200.0);
    putScalar(table, "卡尺", "col", 300.0);
    ParamSet ps;
    ps.set("kind", QStringLiteral("length"));
    ps.set("nodeA", node("卡尺"));
    ps.set("unit", QStringLiteral("mm"));
    QString strErr;
    REQUIRE_MESSAGE(runTool(*pTool, table, &calib, ps, &strErr) == ToolStatus::Ok, strErr.toStdString());
    CHECK(scalarOf(table, "value") == doctest::Approx(200.0 * 0.05).epsilon(1e-6));
}

// ============================================================================
// ⑦ 20261111 P1：手填像素当量（比例标定 X ≠ Y）走完整个节点——长度 / 直径 / 面积 / 点
// ============================================================================
TEST_CASE("像素转物理 ⑦ P1: 比例标定 X ≠ Y——两点距离按方向、圆直径取两弦平均、面积乘 sx·sy、点各乘各的") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    CalibTable calib;
    QString strErr;
    REQUIRE_MESSAGE(calib.setScaleXY(0.05, 0.02, &strErr), strErr.toStdString());   // X 沿列 0.05、Y 沿行 0.02 mm/px

    {   // 两点距离：Δrow = 100、Δcol = 200 → hypot(200·0.05, 100·0.02)
        ResultTable table;
        putScalar(table, "线", "row1", 10.0); putScalar(table, "线", "col1", 20.0);
        putScalar(table, "线", "row2", 110.0); putScalar(table, "线", "col2", 220.0);
        ParamSet ps;
        ps.set("kind", QStringLiteral("twoPoints"));
        ps.set("nodeA", node("线"));
        ps.set("unit", QStringLiteral("mm"));
        REQUIRE_MESSAGE(runTool(*pTool, table, &calib, ps, &strErr) == ToolStatus::Ok, strErr.toStdString());
        CHECK(scalarOf(table, "value") == doctest::Approx(std::hypot(200.0 * 0.05, 100.0 * 0.02)).epsilon(1e-9));
        CHECK(scalarOf(table, "mmPerPixel") == doctest::Approx(std::sqrt(0.05 * 0.02)).epsilon(1e-12));   // 标称比例 = 几何平均
        CHECK_FALSE(table.scalar(ResultTable::keyOf(node("换算"), QStringLiteral("nonlinear")))[0].toBool());
    }
    {   // 圆直径：两条对径弦（横 200 px → 10 mm、竖 200 px → 4 mm）平均 = 7 mm
        ResultTable table;
        putScalar(table, "找圆", "row", 200.0); putScalar(table, "找圆", "col", 300.0); putScalar(table, "找圆", "radius", 100.0);
        ParamSet ps;
        ps.set("kind", QStringLiteral("circle"));
        ps.set("nodeA", node("找圆"));
        ps.set("unit", QStringLiteral("mm"));
        REQUIRE_MESSAGE(runTool(*pTool, table, &calib, ps, &strErr) == ToolStatus::Ok, strErr.toStdString());
        CHECK(scalarOf(table, "value") == doctest::Approx(7.0).epsilon(1e-9));
    }
    {   // 面积：1000 px² × sx·sy
        ResultTable table;
        putScalar(table, "斑点", "area", 1000.0); putScalar(table, "斑点", "row", 50.0); putScalar(table, "斑点", "col", 60.0);
        ParamSet ps;
        ps.set("kind", QStringLiteral("area"));
        ps.set("nodeA", node("斑点"));
        ps.set("valueField", QStringLiteral("area"));
        ps.set("unit", QStringLiteral("mm"));
        REQUIRE_MESSAGE(runTool(*pTool, table, &calib, ps, &strErr) == ToolStatus::Ok, strErr.toStdString());
        CHECK(scalarOf(table, "value") == doctest::Approx(1000.0 * 0.05 * 0.02).epsilon(1e-9));
    }
    {   // 点：x = 列 × 0.05、y = 行 × 0.02；value = 离原点距离
        ResultTable table;
        putScalar(table, "点", "row", 200.0); putScalar(table, "点", "col", 100.0);
        ParamSet ps;
        ps.set("kind", QStringLiteral("point"));
        ps.set("nodeA", node("点"));
        ps.set("unit", QStringLiteral("mm"));
        REQUIRE_MESSAGE(runTool(*pTool, table, &calib, ps, &strErr) == ToolStatus::Ok, strErr.toStdString());
        CHECK(scalarOf(table, "x") == doctest::Approx(5.0).epsilon(1e-9));
        CHECK(scalarOf(table, "y") == doctest::Approx(4.0).epsilon(1e-9));
        CHECK(scalarOf(table, "value") == doctest::Approx(std::hypot(5.0, 4.0)).epsilon(1e-9));
    }
}

// ============================================================================
// ⑧ 20261111 P3：两层共存——映射叠用内参去畸变；映射基于旧内参、内参变了就不许算
// ============================================================================
TEST_CASE("像素转物理 ⑧ P3: 映射叠用内参去畸变时两点距离是真长度；内参变了（映射过期）报配置错并说人话原因，不静默算") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry);
    REQUIRE(pTool);
    QString strErr;
    CalibTable truth = distortedCalib();   // 只有内参层：板标定的精确映射（κ = −1000）
    // 叠用：同一份内参 + 比例在去畸变后的像素上建立（正对针孔：0.2775 mm/px）
    CalibTable calib = distortedCalib();
    REQUIRE_MESSAGE(calib.setScaleXY(7.4e-6 * 0.3 / 0.008 * 1000.0, 7.4e-6 * 0.3 / 0.008 * 1000.0, &strErr, true), strErr.toStdString());

    ResultTable table;
    putScalar(table, "线", "row1", 10.0); putScalar(table, "线", "col1", 12.0);
    putScalar(table, "线", "row2", 20.0); putScalar(table, "线", "col2", 600.0);   // 角上到角上：畸变最大处
    ParamSet ps;
    ps.set("kind", QStringLiteral("twoPoints"));
    ps.set("nodeA", node("线"));
    ps.set("unit", QStringLiteral("mm"));
    REQUIRE_MESSAGE(runTool(*pTool, table, &calib, ps, &strErr) == ToolStatus::Ok, strErr.toStdString());
    double dX1 = 0.0, dY1 = 0.0, dX2 = 0.0, dY2 = 0.0;
    REQUIRE(truth.pixelToWorldMm(10.0, 12.0, &dX1, &dY1));
    REQUIRE(truth.pixelToWorldMm(20.0, 600.0, &dX2, &dY2));
    CHECK(scalarOf(table, "value") == doctest::Approx(std::hypot(dX2 - dX1, dY2 - dY1)).epsilon(1e-6));   // 叠用：与板标定真值一致
    CHECK(table.scalar(ResultTable::keyOf(node("换算"), QStringLiteral("nonlinear")))[0].toBool());          // 含畸变校正

    // 内参重做过（κ 换了）：映射还是按旧内参去畸变后做的 → 不可用
    CalibPlateData plate2;
    plate2.strCameraType = QStringLiteral("area_scan_division");
    plate2.vecCamPar = {0.008, -2000.0, 7.4e-6, 7.4e-6, 326.0, 247.0, 652.0, 494.0};
    plate2.vecPose = {0.0, 0.0, 0.3, 0.0, 0.0, 0.0, 0.0};
    plate2.nImageWidth = 652;
    plate2.nImageHeight = 494;
    REQUIRE(calib.setPlate(plate2, &strErr));
    ResultTable table2;
    putScalar(table2, "线", "row1", 10.0); putScalar(table2, "线", "col1", 12.0);
    putScalar(table2, "线", "row2", 20.0); putScalar(table2, "线", "col2", 600.0);
    const ToolStatus st = runTool(*pTool, table2, &calib, ps, &strErr);
    CHECK(st == ToolStatus::ConfigError);
    CHECK(strErr.contains(QStringLiteral("内参变了，映射要重做")));      // 人话原因，不是笼统的「没有标定」
    CHECK(std::isnan(scalarOf(table2, "value")));                       // 不写任何读数
    // 对照：真的没有标定，仍是原来那句
    ResultTable table3;
    putScalar(table3, "线", "row1", 10.0); putScalar(table3, "线", "col1", 12.0);
    putScalar(table3, "线", "row2", 20.0); putScalar(table3, "线", "col2", 600.0);
    CHECK(runTool(*pTool, table3, nullptr, ps, &strErr) == ToolStatus::ConfigError);
    CHECK(strErr.contains(QStringLiteral("本工位没有标定")));
}
