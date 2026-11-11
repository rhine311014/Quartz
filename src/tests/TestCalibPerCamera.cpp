// 20261111 ZJH P4（用户 11-11：多路检测工位每台相机各自一份标定）的内核与工具层用例。
//
// 判据（每组照住一条设计口径）：
//   ① 节点 → 来源相机的静态解析（CalibSet）：沿节点参数点名的上游追到图像源；一台相机给它、跨相机给主相机键 + 多路径、
//      经过几何校正的记在路径上、找不到图像源按主相机、成环不挂死；
//   ② 绑定（bindingOf）：这一路有标定用这一路的、没有就明说「这一路（相机 X）没有标定」并且**不借用别的路**、
//      跨相机说「先各自换算成毫米再合并」、单相机工位与 P4 之前逐位相同；
//   ③ 工位定义与方案：cameraCalibrations 只在非空时写（老方案存盘逐字节不变）、读回恒等、主相机键并进老键；
//   ④ 标定文件的最低版本写法与「复制自」；
//   ⑤ 防重复校正：几何校正之后量到的是校正图坐标，像素转物理按校正节点的像素尺寸 / 原点换算，不再去畸变；校正再校正拒绝；
//   ⑥ 改名：每台相机的标定文件各自跟着搬。
#include <doctest/doctest.h>
#include "CalibSet.h"
#include "CalibTable.h"
#include "CheckItem.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "RunContext.h"
#include "Solution.h"
#include "Station.h"
#include "StationRename.h"
#include "StationRunner.h"
#include "ToolRegistry.h"
#include <HalconCpp.h>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <cmath>
#include <memory>

using namespace quartz::vision;
using namespace quartz::abi;

namespace {

// 20261111 ZJH 造一个流程节点
FlowNode makeNode(const QString& strName, const QString& strType, const QVariantMap& mapParams = {}) {
    FlowNode n;   // 20261111 ZJH 节点
    n.strName = strName;
    n.strType = strType;
    for (auto it = mapParams.constBegin(); it != mapParams.constEnd(); ++it) n.params.set(it.key(), it.value());   // 20261111 ZJH 逐个参数
    return n;
}

// 20261111 ZJH 评审 I1：引用解析走内核的 referencedNodes，需要真实算子的参数规格——用真实注册表
ToolRegistry& registryForSpecs() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}
ParamSpecsFn specsFn() { return paramSpecsOf(registryForSpecs()); }

// 20261111 ZJH 两台相机（cam1 主、cam2 另一台）的检测流程（真实算子类型）：覆盖解析的各种边角
Flow twoCamFlow() {
    Flow f;
    f.nodes << makeNode(QStringLiteral("srcA"), QStringLiteral("ImageSource"), {{"source", "camera"}, {"camera", "cam1"}});
    f.nodes << makeNode(QStringLiteral("srcB"), QStringLiteral("ImageSource"), {{"source", "camera"}, {"camera", "cam2"}});
    f.nodes << makeNode(QStringLiteral("srcF"), QStringLiteral("ImageSource"), {{"source", "file"}, {"camera", "cam2"}});   // 读盘、指明是 cam2 拍的
    f.nodes << makeNode(QStringLiteral("srcF0"), QStringLiteral("ImageSource"), {{"source", "file"}});                      // 读盘、没指明相机
    f.nodes << makeNode(QStringLiteral("calA"), QStringLiteral("Caliper"), {{"imageFrom", "srcA.image"}});
    f.nodes << makeNode(QStringLiteral("calB"), QStringLiteral("Caliper"), {{"imageFrom", "srcB.image"}});
    f.nodes << makeNode(QStringLiteral("calF0"), QStringLiteral("Caliper"), {{"imageFrom", "srcF0.image"}});
    f.nodes << makeNode(QStringLiteral("p2pA"), QStringLiteral("PixelToPhysical"), {{"nodeA", "calA"}});
    f.nodes << makeNode(QStringLiteral("p2pB"), QStringLiteral("PixelToPhysical"), {{"nodeA", "calB"}});
    f.nodes << makeNode(QStringLiteral("p2pF0"), QStringLiteral("PixelToPhysical"), {{"nodeA", "calF0"}});
    f.nodes << makeNode(QStringLiteral("mix"), QStringLiteral("PixelToPhysical"), {{"nodeA", "calA"}, {"nodeB", "calB"}});   // 跨相机
    f.nodes << makeNode(QStringLiteral("expr"), QStringLiteral("Calc"), {{"rules", R"([{"name":"d","expr":"{calA.value} - {calB.value}"}])"}});   // 表达式跨相机
    f.nodes << makeNode(QStringLiteral("exprA"), QStringLiteral("Calc"), {{"rules", R"([{"name":"d","expr":"{calA.value} * 2"}])"}});             // 表达式单相机
    f.nodes << makeNode(QStringLiteral("rect"), QStringLiteral("Rectify"), {{"mode", "calib"}, {"imageFrom", "srcB.image"}});
    f.nodes << makeNode(QStringLiteral("rectAlign"), QStringLiteral("Rectify"), {{"mode", "align"}, {"imageFrom", "srcB.image"}});   // 不是按标定校正
    f.nodes << makeNode(QStringLiteral("calR"), QStringLiteral("Caliper"), {{"imageFrom", "rect.image"}});
    f.nodes << makeNode(QStringLiteral("calAl"), QStringLiteral("Caliper"), {{"imageFrom", "rectAlign.image"}});
    f.nodes << makeNode(QStringLiteral("p2pR"), QStringLiteral("PixelToPhysical"), {{"nodeA", "calR"}});
    f.nodes << makeNode(QStringLiteral("p2pAl"), QStringLiteral("PixelToPhysical"), {{"nodeA", "calAl"}});
    f.nodes << makeNode(QStringLiteral("mixR"), QStringLiteral("PixelToPhysical"), {{"nodeA", "calR"}, {"nodeB", "calB"}});   // 一路校正一路没有
    f.nodes << makeNode(QStringLiteral("rect2"), QStringLiteral("Rectify"), {{"mode", "calib"}, {"imageFrom", "rect.image"}});     // 校正再校正
    f.nodes << makeNode(QStringLiteral("orphan"), QStringLiteral("PixelToPhysical"), {{"nodeA", "nobody"}});                       // 点名的节点不存在
    f.nodes << makeNode(QStringLiteral("cycA"), QStringLiteral("Calc"), {{"rules", R"([{"name":"d","expr":"{cycB.d}"}])"}});      // 成环
    f.nodes << makeNode(QStringLiteral("cycB"), QStringLiteral("Calc"), {{"rules", R"([{"name":"d","expr":"{cycA.d}"}])"}});
    f.nodes << makeNode(QStringLiteral("seqB"), QStringLiteral("Judge"));   // 参数里什么都没点名：靠连线
    f.edges << FlowEdge{QStringLiteral("srcB"), QStringLiteral("seqB"), QString()};
    return f;
}

// 20261111 ZJH 一份比例标定表
std::shared_ptr<const CalibTable> scaleTable(double dMmPerPx) {
    auto p = std::make_shared<CalibTable>();   // 20261111 ZJH 表
    QString strErr;
    REQUIRE_MESSAGE(p->setScale(dMmPerPx, &strErr), strErr.toStdString());
    return p;
}

// 20261111 ZJH 两台相机各一份比例（cam1 0.01、cam2 0.02 mm/px）装好的标定集
CalibSet twoCamSet() {
    QMap<QString, std::shared_ptr<const CalibTable>> mapTables;   // 20261111 ZJH 相机键 → 表
    mapTables.insert(QString(), scaleTable(0.01));
    mapTables.insert(QStringLiteral("cam2"), scaleTable(0.02));
    CalibSet set;
    set.assemble(twoCamFlow(), QStringLiteral("cam1"), 2, mapTables, specsFn());
    return set;
}

}   // namespace

// ============================================================================
// ① 节点 → 来源相机
// ============================================================================
TEST_CASE("标定 P4 ①: 节点 → 来源相机——追到图像源、跨相机给多相机、经过几何校正记路径、读盘算主相机、找不到按主相机、成环不挂死") {
    const Flow f = twoCamFlow();
    const QString strPrim = QStringLiteral("cam1");
    // 20261111 ZJH 一台相机的单路径
    CHECK(calibOriginOf(f, QStringLiteral("p2pA"), strPrim, specsFn()).cameras() == QStringList{QString()});                // cam1 = 主相机键（空）
    CHECK(calibOriginOf(f, QStringLiteral("p2pB"), strPrim, specsFn()).cameras() == QStringList{QStringLiteral("cam2")});   // 非主相机用原名
    CHECK(calibCameraKeyOf(f, QStringLiteral("p2pA"), strPrim, specsFn()).isEmpty());
    CHECK(calibCameraKeyOf(f, QStringLiteral("p2pB"), strPrim, specsFn()) == QStringLiteral("cam2"));
    CHECK(calibCameraKeyOf(f, QStringLiteral("calB"), strPrim, specsFn()) == QStringLiteral("cam2"));                        // 图类节点也一样
    CHECK(calibCameraKeyOf(f, QStringLiteral("srcB"), strPrim, specsFn()) == QStringLiteral("cam2"));                        // 图像源自己
    // 20261111 ZJH 表达式里 {节点.字段} 也算上游
    CHECK(calibCameraKeyOf(f, QStringLiteral("exprA"), strPrim, specsFn()).isEmpty());
    CHECK(calibOriginOf(f, QStringLiteral("expr"), strPrim, specsFn()).cameras().size() == 2);
    // 20261111 ZJH 跨相机：两台都在来源里；给界面的键退回主相机（空）
    const CalibOrigin mix = calibOriginOf(f, QStringLiteral("mix"), strPrim, specsFn());
    CHECK(mix.cameras().size() == 2);
    CHECK(mix.cameras().contains(QString()));
    CHECK(mix.cameras().contains(QStringLiteral("cam2")));
    CHECK(calibCameraKeyOf(f, QStringLiteral("mix"), strPrim, specsFn()).isEmpty());
    // 20261111 ZJH 评审 I2：读盘的图像源 camera 指明了就按那台相机；没指明的不算任何一台（多相机工位里无法换算）
    CHECK(calibCameraKeyOf(f, QStringLiteral("srcF"), strPrim, specsFn()) == QStringLiteral("cam2"));
    CHECK(calibOriginOf(f, QStringLiteral("srcF0"), strPrim, specsFn()).hasDiskNoCamera());
    CHECK(calibOriginOf(f, QStringLiteral("srcF0"), strPrim, specsFn()).cameras().isEmpty());
    CHECK(calibOriginOf(f, QStringLiteral("p2pF0"), strPrim, specsFn()).hasDiskNoCamera());
    // 20261111 ZJH 经过 mode = calib 的几何校正：路径上记下校正节点；mode = align 不记
    const CalibOrigin oR = calibOriginOf(f, QStringLiteral("p2pR"), strPrim, specsFn());
    REQUIRE(oR.vecPaths.size() == 1);
    CHECK(oR.vecPaths[0].strCamera == QStringLiteral("cam2"));
    CHECK(oR.vecPaths[0].strRectify == QStringLiteral("rect"));
    const CalibOrigin oAl = calibOriginOf(f, QStringLiteral("p2pAl"), strPrim, specsFn());
    REQUIRE(oAl.vecPaths.size() == 1);
    CHECK(oAl.vecPaths[0].strRectify.isEmpty());
    // 20261111 ZJH 校正节点自己的来源不含「自己」这一次校正（校正再校正才记第一次）
    CHECK(calibOriginOf(f, QStringLiteral("rect"), strPrim, specsFn()).vecPaths[0].strRectify.isEmpty());
    CHECK(calibOriginOf(f, QStringLiteral("rect2"), strPrim, specsFn()).vecPaths[0].strRectify == QStringLiteral("rect"));
    // 20261111 ZJH 点名的节点不存在 / 没有图像源：没有来源（界面键按主相机；多相机工位的绑定报错，见 ②）
    CHECK(calibOriginOf(f, QStringLiteral("orphan"), strPrim, specsFn()).vecPaths.isEmpty());
    CHECK(calibCameraKeyOf(f, QStringLiteral("orphan"), strPrim, specsFn()).isEmpty());
    CHECK(calibOriginOf(f, QStringLiteral("没有这个节点"), strPrim, specsFn()).vecPaths.isEmpty());
    // 20261111 ZJH 参数里没点名：退回连线的上游
    CHECK(calibCameraKeyOf(f, QStringLiteral("seqB"), strPrim, specsFn()) == QStringLiteral("cam2"));
    // 20261111 ZJH 成环：不挂死、也给得出结果（没有图像源 = 空来源）
    CHECK(calibOriginOf(f, QStringLiteral("cycA"), strPrim, specsFn()).vecPaths.isEmpty());
    CHECK(calibOriginOf(f, QStringLiteral("cycB"), strPrim, specsFn()).vecPaths.isEmpty());
}

// ============================================================================
// ② 绑定
// ============================================================================
TEST_CASE("标定 P4 ②: 绑定——每一路用自己的标定、跨相机 / 一路校正一路没有拒绝、这一路没标定明说且不借用别的路、单相机工位行为不变") {
    const CalibSet set = twoCamSet();
    // 20261111 ZJH 各用各的
    const CalibBinding bA = set.bindingOf(QStringLiteral("p2pA"));
    REQUIRE(bA.pCalib != nullptr);
    CHECK(bA.strWhy.isEmpty());
    CHECK(bA.pCalib->mmPerPixel() == doctest::Approx(0.01));
    CHECK(bA.strCamera == QStringLiteral("cam1"));
    const CalibBinding bB = set.bindingOf(QStringLiteral("p2pB"));
    REQUIRE(bB.pCalib != nullptr);
    CHECK(bB.pCalib->mmPerPixel() == doctest::Approx(0.02));
    CHECK(bB.strCamera == QStringLiteral("cam2"));
    // 20261111 ZJH 跨相机：不给标定，原因点名「先各自换算成毫米再合并」与两台相机名
    const CalibBinding bMix = set.bindingOf(QStringLiteral("mix"));
    CHECK(bMix.pCalib == nullptr);
    CHECK(bMix.strWhy.contains(QStringLiteral("先各自换算成毫米再合并")));
    CHECK(bMix.strWhy.contains(QStringLiteral("cam1")));
    CHECK(bMix.strWhy.contains(QStringLiteral("cam2")));
    CHECK(set.bindingOf(QStringLiteral("expr")).pCalib == nullptr);
    // 20261111 ZJH 经过校正：给出校正节点名；校正节点本身（输入不是校正图）没有
    const CalibBinding bR = set.bindingOf(QStringLiteral("p2pR"));
    REQUIRE(bR.pCalib != nullptr);
    CHECK(bR.strRectifyNode == QStringLiteral("rect"));
    CHECK(bR.pCalib->mmPerPixel() == doctest::Approx(0.02));   // 仍是 cam2 的标定（Rectify 的内参层照旧用它）
    CHECK(set.bindingOf(QStringLiteral("rect")).strRectifyNode.isEmpty());
    CHECK(set.bindingOf(QStringLiteral("rect2")).strRectifyNode == QStringLiteral("rect"));   // 校正再校正：工具据此拒绝
    // 20261111 ZJH 一路校正、一路没有：拒绝
    const CalibBinding bMixR = set.bindingOf(QStringLiteral("mixR"));
    CHECK(bMixR.pCalib == nullptr);
    CHECK(bMixR.strWhy.contains(QStringLiteral("几何校正")));
    // 20261111 ZJH 对齐类校正（mode = align）不算
    CHECK(set.bindingOf(QStringLiteral("p2pAl")).strRectifyNode.isEmpty());
    // 20261111 ZJH 评审 m3：多相机工位里追不到图像源（点名的节点不存在）——不借主相机，说找不到来源相机
    CHECK(set.bindingOf(QStringLiteral("orphan")).pCalib == nullptr);
    CHECK(set.bindingOf(QStringLiteral("orphan")).strWhy.contains(QStringLiteral("找不到这个节点的来源相机")));
    // 20261111 ZJH 评审 I2：读盘指明了 cam2 → 用 cam2 的；没指明 → 报错不借 cam1
    CHECK(set.bindingOf(QStringLiteral("p2pF0")).pCalib == nullptr);
    CHECK(set.bindingOf(QStringLiteral("p2pF0")).strWhy.contains(QStringLiteral("没有指明相机")));
    // 20261111 ZJH 不在流程里的节点名：同样追不到来源，不抛
    CHECK(set.bindingOf(QStringLiteral("不存在")).pCalib == nullptr);

    SUBCASE("cam2 没标定：这一路明说、不借用 cam1 的；cam1 不受影响") {
        QMap<QString, std::shared_ptr<const CalibTable>> mapTables;   // 只有主相机那一份
        mapTables.insert(QString(), scaleTable(0.01));
        CalibSet only1;
        only1.assemble(twoCamFlow(), QStringLiteral("cam1"), 2, mapTables, specsFn());
        const CalibBinding b2 = only1.bindingOf(QStringLiteral("p2pB"));
        CHECK(b2.pCalib == nullptr);   // 绝不借用 cam1 的 0.01
        CHECK(b2.strWhy.contains(QStringLiteral("这一路（相机 cam2）没有标定")));
        CHECK(only1.bindingOf(QStringLiteral("p2pA")).pCalib != nullptr);
        CHECK(only1.tableOf(QStringLiteral("cam2")) == nullptr);
    }
    SUBCASE("主相机没标定、cam2 标了：主相机这一路明说没有、也不借 cam2 的") {
        QMap<QString, std::shared_ptr<const CalibTable>> mapTables;   // 只有 cam2
        mapTables.insert(QStringLiteral("cam2"), scaleTable(0.02));
        CalibSet only2;
        only2.assemble(twoCamFlow(), QStringLiteral("cam1"), 2, mapTables, specsFn());
        const CalibBinding b1 = only2.bindingOf(QStringLiteral("p2pA"));
        CHECK(b1.pCalib == nullptr);
        CHECK(b1.strWhy.contains(QStringLiteral("这一路（相机 cam1）没有标定")));
    }
    SUBCASE("单相机工位（相机数 < 2）：所有节点都用那一份，图像源 camera 写了别的名字也不当成另一台；没标定时不说「这一路」（老句子由工具说）") {
        QMap<QString, std::shared_ptr<const CalibTable>> mapTables;
        mapTables.insert(QString(), scaleTable(0.01));
        CalibSet single;
        single.assemble(twoCamFlow(), QStringLiteral("cam1"), 1, mapTables, specsFn());
        CHECK(single.bindingOf(QStringLiteral("p2pB")).pCalib != nullptr);
        CHECK(single.bindingOf(QStringLiteral("p2pB")).pCalib->mmPerPixel() == doctest::Approx(0.01));
        CHECK(single.bindingOf(QStringLiteral("mix")).strWhy.isEmpty());   // 不会因「跨相机」被拒
        CalibSet none;
        none.assemble(twoCamFlow(), QStringLiteral("cam1"), 1, {}, specsFn());
        CHECK(none.bindingOf(QStringLiteral("p2pA")).pCalib == nullptr);
        CHECK(none.bindingOf(QStringLiteral("p2pA")).strWhy.isEmpty());
    }
}

// ============================================================================
// ③ 工位定义与方案
// ============================================================================
TEST_CASE("标定 P4 ③: 工位定义——cameraCalibrations 只在非空时写、读回恒等、主相机键并进老键、空路径不收；方案写口只动指定相机") {
    StationDef def;
    def.strName = QStringLiteral("检测1");
    def.lstCameras = {QStringLiteral("cam1"), QStringLiteral("cam2"), QStringLiteral("cam3")};
    def.strCalibration = QStringLiteral("检测1.calib.json");

    // 20261111 ZJH 老方案：没有其余相机的标定 → 存盘不出现新键（逐字节不变的前提）
    CHECK_FALSE(def.toJson().contains(QStringLiteral("cameraCalibrations")));
    CHECK(def.toJson().value(QStringLiteral("calibration")).toString() == QStringLiteral("检测1.calib.json"));

    // 20261111 ZJH 相机名 → 标定键：空 / 主相机 = 空串
    CHECK(def.calibKeyOf(QString()).isEmpty());
    CHECK(def.calibKeyOf(QStringLiteral("cam1")).isEmpty());
    CHECK(def.calibKeyOf(QStringLiteral(" cam1 ")).isEmpty());
    CHECK(def.calibKeyOf(QStringLiteral("cam2")) == QStringLiteral("cam2"));
    CHECK(def.calibrationOf(QString()) == QStringLiteral("检测1.calib.json"));
    CHECK(def.calibrationOf(QStringLiteral("cam1")) == QStringLiteral("检测1.calib.json"));
    CHECK(def.calibrationOf(QStringLiteral("cam2")).isEmpty());   // 没做的那一路没有标定，不自动给主相机的

    def.setCalibrationOf(QStringLiteral("cam2"), QStringLiteral("检测1.cam2.calib.json"));
    def.setCalibrationOf(QStringLiteral("cam3"), QStringLiteral("检测1.cam3.calib.json"));
    CHECK(def.calibrationOf(QStringLiteral("cam2")) == QStringLiteral("检测1.cam2.calib.json"));
    CHECK(def.strCalibration == QStringLiteral("检测1.calib.json"));   // 主相机那一份没被动
    def.setCalibrationOf(QStringLiteral("cam3"), QString());           // 空路径 = 删这一份
    CHECK_FALSE(def.mapCameraCalibrations.contains(QStringLiteral("cam3")));
    def.setCalibrationOf(QStringLiteral("cam1"), QStringLiteral("新主.calib.json"));   // 主相机名写的是老键
    CHECK(def.strCalibration == QStringLiteral("新主.calib.json"));
    CHECK(def.mapCameraCalibrations.size() == 1);

    // 20261111 ZJH 读回恒等
    QJsonObject o = def.toJson();
    REQUIRE(o.contains(QStringLiteral("cameraCalibrations")));
    CHECK(o.value(QStringLiteral("cameraCalibrations")).toObject().value(QStringLiteral("cam2")).toString() == QStringLiteral("检测1.cam2.calib.json"));
    StationDef back;
    QString strErr;
    REQUIRE_MESSAGE(back.fromJson(o, &strErr), strErr.toStdString());
    CHECK(back.strCalibration == def.strCalibration);
    CHECK(back.mapCameraCalibrations == def.mapCameraCalibrations);
    CHECK(back.toJson() == o);   // 再写一遍字节不变

    // 20261111 ZJH 手改的文件：主相机键、空路径不收；老文件（没有这个键）读成空表
    QJsonObject oCams;
    oCams.insert(QStringLiteral("cam1"), QStringLiteral("不该收.json"));   // 主相机键
    oCams.insert(QStringLiteral("cam2"), QString());                       // 空路径
    oCams.insert(QStringLiteral("cam3"), QStringLiteral("x.cam3.json"));
    o.insert(QStringLiteral("cameraCalibrations"), oCams);
    StationDef odd;
    REQUIRE(odd.fromJson(o, &strErr));
    CHECK(odd.mapCameraCalibrations.size() == 1);
    CHECK(odd.mapCameraCalibrations.value(QStringLiteral("cam3")) == QStringLiteral("x.cam3.json"));
    o.remove(QStringLiteral("cameraCalibrations"));
    StationDef old;
    REQUIRE(old.fromJson(o, &strErr));
    CHECK(old.mapCameraCalibrations.isEmpty());

    // 20261111 ZJH 方案写口：只动指定相机、置脏、工位不存在拒
    Solution sol;
    sol.stations.push_back(def);
    CHECK_FALSE(sol.isDirty());
    REQUIRE(sol.setStationCameraCalibration(QStringLiteral("检测1"), QStringLiteral("cam3"), QStringLiteral("c3.json"), &strErr));
    CHECK(sol.isDirty());
    CHECK(sol.station(QStringLiteral("检测1"))->calibrationOf(QStringLiteral("cam3")) == QStringLiteral("c3.json"));
    CHECK(sol.station(QStringLiteral("检测1"))->strCalibration == QStringLiteral("新主.calib.json"));
    CHECK_FALSE(sol.setStationCameraCalibration(QStringLiteral("没有"), QStringLiteral("cam3"), QStringLiteral("c3.json"), &strErr));
    // 20261111 ZJH 老写口 setStationCalibration 仍只写主相机
    REQUIRE(sol.setStationCalibration(QStringLiteral("检测1"), QStringLiteral("老口.json"), &strErr));
    CHECK(sol.station(QStringLiteral("检测1"))->strCalibration == QStringLiteral("老口.json"));
    CHECK(sol.station(QStringLiteral("检测1"))->calibrationOf(QStringLiteral("cam3")) == QStringLiteral("c3.json"));
}

TEST_CASE("标定 P4 ③: 工位运行器按相机装标定文件——主相机走老键、其余走表；坏文件只让这一台没标定；没标定的那台明说、不借用") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strMain = tmp.path() + QStringLiteral("/main.calib.json");
    const QString strCam2 = tmp.path() + QStringLiteral("/cam2.calib.json");
    CalibTable t1, t2;
    QString strErr;
    REQUIRE(t1.setScale(0.01, &strErr));
    REQUIRE(t2.setScaleXY(0.02, 0.03, &strErr));
    REQUIRE_MESSAGE(t1.save(strMain, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(t2.save(strCam2, &strErr), strErr.toStdString());

    ToolRegistry& registry = registryForSpecs();   // 20261111 评审 I1：绑定解析要真实算子规格
    StationDef def;
    def.strName = QStringLiteral("站P4");
    def.lstCameras = {QStringLiteral("cam1"), QStringLiteral("cam2")};
    def.flow = twoCamFlow();
    def.strCalibration = strMain;
    def.mapCameraCalibrations.insert(QStringLiteral("cam2"), strCam2);

    SUBCASE("两台都标了") {
        StationRunner runner(def, registry);
        REQUIRE(runner.calibration() != nullptr);
        CHECK(runner.calibration()->mmPerPixel() == doctest::Approx(0.01));
        REQUIRE(runner.calibrationOf(QStringLiteral("cam2")) != nullptr);
        CHECK(runner.calibrationOf(QStringLiteral("cam2"))->mmPerPixel() == doctest::Approx(std::sqrt(0.02 * 0.03)));
        CHECK(runner.calibrationOf(QStringLiteral("cam1")) == runner.calibration());   // 主相机名也认
        CHECK(runner.calibrationOf(QString()) == runner.calibration());
        // 按节点取：cam1 的卡尺链用 0.01，cam2 的用 X ≠ Y 那份
        CHECK(runner.calibBindingOf(QStringLiteral("p2pA")).pCalib == runner.calibration());
        CHECK(runner.calibBindingOf(QStringLiteral("p2pB")).pCalib == runner.calibrationOf(QStringLiteral("cam2")));
        CHECK(runner.calibBindingOf(QStringLiteral("mix")).strWhy.contains(QStringLiteral("先各自换算成毫米再合并")));
    }
    SUBCASE("cam2 的文件坏了：只有 cam2 没标定，工位照样建得出来，主相机不受影响") {
        def.mapCameraCalibrations.insert(QStringLiteral("cam2"), tmp.path() + QStringLiteral("/不存在.calib.json"));
        StationRunner runner(def, registry);
        CHECK(runner.calibration() != nullptr);
        CHECK(runner.calibrationOf(QStringLiteral("cam2")) == nullptr);
        const CalibBinding b = runner.calibBindingOf(QStringLiteral("p2pB"));
        CHECK(b.pCalib == nullptr);
        CHECK(b.strWhy.contains(QStringLiteral("这一路（相机 cam2）的标定文件装不上")));   // 评审 m2：文件坏了和没标过分开说，不误导人去重标
        CHECK(b.strWhy.contains(QStringLiteral("不会借用别的相机")));
    }
    SUBCASE("没给 cam2 标定（老方案升级上来）：cam2 这一路没有标定，绝不自动用主相机的") {
        def.mapCameraCalibrations.clear();
        StationRunner runner(def, registry);
        CHECK(runner.calibration() != nullptr);
        CHECK(runner.calibrationOf(QStringLiteral("cam2")) == nullptr);
        CHECK(runner.calibBindingOf(QStringLiteral("p2pB")).pCalib == nullptr);
    }
    SUBCASE("单相机工位：与 P4 之前逐位相同（只有主相机那一份，所有节点都用它）") {
        def.lstCameras = {QStringLiteral("cam1")};
        def.mapCameraCalibrations.clear();
        StationRunner runner(def, registry);
        CHECK(runner.calibration() != nullptr);
        CHECK(runner.calibBindingOf(QStringLiteral("p2pB")).pCalib == runner.calibration());
    }
}

// ============================================================================
// ④ 标定文件：最低版本写法与「复制自」
// ============================================================================
TEST_CASE("标定 P4 ④: 复制自——单层 X = Y 原始像素写 v1（已发布的 1.0.0 读得了）并带复制记录；状态说明点名来源；任何一层被替换 / 清除就不再是复制品") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    CalibTable t;
    QString strErr;
    REQUIRE(t.setScale(0.01, &strErr));
    t.setCopiedFrom(QStringLiteral("cam1"), QStringLiteral("2026-11-11T10:00:00"));
    CHECK(t.statusNote().contains(QStringLiteral("复制自 cam1")));
    CHECK(t.statusNote().contains(QStringLiteral("2026-11-11 10:00")));   // 给人看的写法
    const QJsonObject o = t.toJson();
    CHECK(o.value(QStringLiteral("version")).toInt() == 1);   // 单层 X = Y 原始像素：写 v1
    CHECK(o.contains(QStringLiteral("mode")));                // v1 的顶层键，1.0.0 的读法
    CHECK_FALSE(o.contains(QStringLiteral("intrinsics")));
    CHECK_FALSE(o.contains(QStringLiteral("mapping")));
    CHECK(o.value(QStringLiteral("copiedFrom")).toObject().value(QStringLiteral("camera")).toString() == QStringLiteral("cam1"));
    // 20261111 ZJH 存盘 → 读回：复制记录跟着文件走
    const QString strFile = tmp.path() + QStringLiteral("/c.calib.json");
    REQUIRE_MESSAGE(t.save(strFile, &strErr), strErr.toStdString());
    CalibTable back;
    REQUIRE_MESSAGE(back.load(strFile, &strErr), strErr.toStdString());
    CHECK(back.copiedFromCamera() == QStringLiteral("cam1"));
    CHECK(back.copiedFromTime() == QStringLiteral("2026-11-11T10:00:00"));
    CHECK(back.mmPerPixel() == doctest::Approx(0.01));
    // 20261111 ZJH 重新做一次映射层：不再是复制品
    REQUIRE(back.setScale(0.02, &strErr));
    CHECK(back.copiedFromCamera().isEmpty());
    CHECK_FALSE(back.statusNote().contains(QStringLiteral("复制自")));
    // 20261111 ZJH 需要 v2 的（X ≠ Y）也带得上复制记录
    CalibTable xy;
    REQUIRE(xy.setScaleXY(0.01, 0.02, &strErr));
    xy.setCopiedFrom(QStringLiteral("camX"), QStringLiteral("2026-11-11T11:00:00"));
    const QJsonObject oXy = xy.toJson();
    CHECK(oXy.value(QStringLiteral("version")).toInt() == 2);
    CHECK(oXy.value(QStringLiteral("copiedFrom")).toObject().value(QStringLiteral("camera")).toString() == QStringLiteral("camX"));
    CalibTable xyBack;
    REQUIRE(xyBack.fromJson(oXy, &strErr));
    CHECK(xyBack.copiedFromCamera() == QStringLiteral("camX"));
    // 20261111 ZJH 没复制过的文件：不出现这个键（字节与 P4 之前相同）
    CalibTable plain;
    REQUIRE(plain.setScale(0.01, &strErr));
    CHECK_FALSE(plain.toJson().contains(QStringLiteral("copiedFrom")));
}

// ============================================================================
// ⑤ 防重复校正（工具层）
// ============================================================================
namespace {

std::unique_ptr<ITool> loadToolByName(ToolRegistry& registry, const char* szName) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QString::fromLatin1(szName));
}

}   // namespace

TEST_CASE("标定 P4 ⑤: 像素转物理——跨相机 / 这一路没标定 / 校正混接报配置错并说人话；经过几何校正的按校正图的像素尺寸 / 原点换算，不再去畸变") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadToolByName(registry, "PixelToPhysical");
    REQUIRE(pTool);
    const CalibSet set = twoCamSet();

    // 20261111 ZJH 跑一轮 p2p 节点：strNode = 流程里的节点名（绑定按它查），参数 = twoPoints 取 nodeA 的 row1..col2
    const auto fnRun = [&](const CalibSet& cs, const QString& strNode, const QString& strNodeA, const QString& strNodeB, ResultTable& table, QString* pErr) {
        ParamSet ps;
        ps.set(QStringLiteral("kind"), QStringLiteral("twoPoints"));
        ps.set(QStringLiteral("nodeA"), strNodeA);
        if (!strNodeB.isEmpty()) ps.set(QStringLiteral("nodeB"), strNodeB);
        ps.set(QStringLiteral("unit"), QStringLiteral("mm"));
        QString strErr;
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        RunContext rc;
        rc.pTable = &table;
        rc.pCalibs = &cs;
        ToolContext ctx(rc);
        ctx.strNode = strNode;
        const ToolStatus st = pTool->run(ctx);
        if (pErr) *pErr = ctx.strError;
        return st;
    };
    // 20261111 ZJH 上游 calA / calB 都给一条 (0,0)-(0,100) 的线段：像素长 100
    const auto fnFeed = [](ResultTable& t, const char* szNode) {
        const QString n = QString::fromUtf8(szNode);
        t.setScalar(n, QStringLiteral("row1"), {0.0});
        t.setScalar(n, QStringLiteral("col1"), {0.0});
        t.setScalar(n, QStringLiteral("row2"), {0.0});
        t.setScalar(n, QStringLiteral("col2"), {100.0});
    };
    const auto fnValue = [](const ResultTable& t, const QString& strNode) {
        const QVariantList lst = t.scalar(ResultTable::keyOf(strNode, QStringLiteral("value")));
        return lst.isEmpty() ? std::numeric_limits<double>::quiet_NaN() : lst[0].toDouble();
    };

    SUBCASE("各自用各自的比例：同样的 100 px，cam1 = 1 mm、cam2 = 2 mm") {
        ResultTable tA, tB;
        fnFeed(tA, "calA");
        fnFeed(tB, "calB");
        QString strErr;
        REQUIRE(fnRun(set, QStringLiteral("p2pA"), QStringLiteral("calA"), QString(), tA, &strErr) == ToolStatus::Ok);
        REQUIRE(fnRun(set, QStringLiteral("p2pB"), QStringLiteral("calB"), QString(), tB, &strErr) == ToolStatus::Ok);
        CHECK(fnValue(tA, QStringLiteral("p2pA")) == doctest::Approx(1.0).epsilon(1e-9));
        CHECK(fnValue(tB, QStringLiteral("p2pB")) == doctest::Approx(2.0).epsilon(1e-9));
    }
    SUBCASE("跨相机的合并换算：ConfigError，原因说先各自换算成毫米再合并；值保持 NaN") {
        ResultTable t;
        fnFeed(t, "calA");
        fnFeed(t, "calB");
        QString strErr;
        CHECK(fnRun(set, QStringLiteral("mix"), QStringLiteral("calA"), QStringLiteral("calB"), t, &strErr) == ToolStatus::ConfigError);
        CHECK(strErr.contains(QStringLiteral("先各自换算成毫米再合并")));
        CHECK(std::isnan(fnValue(t, QStringLiteral("mix"))));
    }
    SUBCASE("这一路没标定：ConfigError 点名相机，不退化成借用别的路的比例") {
        QMap<QString, std::shared_ptr<const CalibTable>> mapTables;
        mapTables.insert(QString(), scaleTable(0.01));
        CalibSet only1;
        only1.assemble(twoCamFlow(), QStringLiteral("cam1"), 2, mapTables, specsFn());
        ResultTable t;
        fnFeed(t, "calB");
        QString strErr;
        CHECK(fnRun(only1, QStringLiteral("p2pB"), QStringLiteral("calB"), QString(), t, &strErr) == ToolStatus::ConfigError);
        CHECK(strErr.contains(QStringLiteral("这一路（相机 cam2）没有标定")));
        CHECK(std::isnan(fnValue(t, QStringLiteral("p2pB"))));
    }
    SUBCASE("一路校正一路没有：ConfigError") {
        ResultTable t;
        fnFeed(t, "calR");
        fnFeed(t, "calB");
        QString strErr;
        CHECK(fnRun(set, QStringLiteral("mixR"), QStringLiteral("calR"), QStringLiteral("calB"), t, &strErr) == ToolStatus::ConfigError);
        CHECK(strErr.contains(QStringLiteral("几何校正")));
    }
    SUBCASE("经过几何校正：按校正节点的像素尺寸 / 原点换算（正方形像素、不用标定的比例）——线段 100 校正像素 × 0.25 = 25 mm，点 = (列 − 原点列) × 像素尺寸") {
        ResultTable t;
        fnFeed(t, "calR");
        t.setScalar(QStringLiteral("rect"), QStringLiteral("pixelSize"), {0.25});   // 校正图每像素 0.25 mm（cam2 标定的名义比例 0.02，两者故意不同）
        t.setScalar(QStringLiteral("rect"), QStringLiteral("originRow"), {40.0});
        t.setScalar(QStringLiteral("rect"), QStringLiteral("originCol"), {60.0});
        QString strErr;
        REQUIRE_MESSAGE(fnRun(set, QStringLiteral("p2pR"), QStringLiteral("calR"), QString(), t, &strErr) == ToolStatus::Ok, strErr.toStdString());
        CHECK(fnValue(t, QStringLiteral("p2pR")) == doctest::Approx(25.0).epsilon(1e-9));
        // 起点 (0, 0) 的世界坐标 = ((0 − 60) × 0.25, (0 − 40) × 0.25) = (−15, −10)
        const QVariantList lstX = t.scalar(ResultTable::keyOf(QStringLiteral("p2pR"), QStringLiteral("x")));
        const QVariantList lstY = t.scalar(ResultTable::keyOf(QStringLiteral("p2pR"), QStringLiteral("y")));
        REQUIRE((lstX.size() == 1 && lstY.size() == 1));
        CHECK(lstX[0].toDouble() == doctest::Approx(-15.0).epsilon(1e-9));
        CHECK(lstY[0].toDouble() == doctest::Approx(-10.0).epsilon(1e-9));
        // 标称比例写的是校正图的像素尺寸，不是原图标定的
        CHECK(t.scalar(ResultTable::keyOf(QStringLiteral("p2pR"), QStringLiteral("mmPerPixel")))[0].toDouble() == doctest::Approx(0.25));
        CHECK_FALSE(t.scalar(ResultTable::keyOf(QStringLiteral("p2pR"), QStringLiteral("nonlinear")))[0].toBool());
    }
    SUBCASE("经过几何校正但校正节点这一轮没出图（像素尺寸 NaN）：ConfigError 点名校正节点") {
        ResultTable t;
        fnFeed(t, "calR");
        t.setScalar(QStringLiteral("rect"), QStringLiteral("pixelSize"), {std::numeric_limits<double>::quiet_NaN()});
        QString strErr;
        CHECK(fnRun(set, QStringLiteral("p2pR"), QStringLiteral("calR"), QString(), t, &strErr) == ToolStatus::ConfigError);
        CHECK(strErr.contains(QStringLiteral("rect")));
    }
    SUBCASE("面积与近似长度也按校正图：面积 = 像素面积 × 像素尺寸²") {
        ParamSet ps;
        ps.set(QStringLiteral("kind"), QStringLiteral("area"));
        ps.set(QStringLiteral("nodeA"), QStringLiteral("calR"));
        ps.set(QStringLiteral("valueField"), QStringLiteral("area"));
        ps.set(QStringLiteral("unit"), QStringLiteral("mm"));
        QString strErr;
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        ResultTable t;
        t.setScalar(QStringLiteral("calR"), QStringLiteral("area"), {400.0});
        t.setScalar(QStringLiteral("calR"), QStringLiteral("row"), {10.0});
        t.setScalar(QStringLiteral("calR"), QStringLiteral("col"), {20.0});
        t.setScalar(QStringLiteral("rect"), QStringLiteral("pixelSize"), {0.25});
        t.setScalar(QStringLiteral("rect"), QStringLiteral("originRow"), {0.0});
        t.setScalar(QStringLiteral("rect"), QStringLiteral("originCol"), {0.0});
        RunContext rc;
        rc.pTable = &t;
        rc.pCalibs = &set;
        ToolContext ctx(rc);
        ctx.strNode = QStringLiteral("p2pR");
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(fnValue(t, QStringLiteral("p2pR")) == doctest::Approx(400.0 * 0.25 * 0.25).epsilon(1e-9));
    }
    SUBCASE("老宿主没给按节点问标定的口子（pCalibs 为空）：仍按 pCalib 走，行为与 P4 之前相同") {
        auto pTab = scaleTable(0.01);
        ParamSet ps;
        ps.set(QStringLiteral("kind"), QStringLiteral("twoPoints"));
        ps.set(QStringLiteral("nodeA"), QStringLiteral("calA"));
        ps.set(QStringLiteral("unit"), QStringLiteral("mm"));
        QString strErr;
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable t;
        fnFeed(t, "calA");
        RunContext rc;
        rc.pTable = &t;
        rc.pCalib = pTab.get();
        ToolContext ctx(rc);
        ctx.strNode = QStringLiteral("p2pB");   // 即便节点名对应 cam2，也不看 pCalibs
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(fnValue(t, QStringLiteral("p2pB")) == doctest::Approx(1.0).epsilon(1e-9));
    }
}

TEST_CASE("标定 P4 ⑤: 几何校正——输入已经是校正图时拒绝再校正（二次去畸变）；输入来自没标定的那一路时说这一路没有标定") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadToolByName(registry, "Rectify");
    REQUIRE(pTool);
    const CalibSet set = twoCamSet();
    const auto fnRunRect = [&](const CalibSet& cs, const QString& strNode, const QString& strImageFrom, QString* pErr) {
        ParamSet ps;
        ps.set(QStringLiteral("mode"), QStringLiteral("calib"));
        ps.set(QStringLiteral("imageFrom"), strImageFrom + QStringLiteral(".image"));   // 图像键 = 节点名.image
        QString strErr;
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        ResultTable t;
        t.setImage(strImageFrom, QStringLiteral("image"), HalconCpp::HImage("byte", 64, 48));   // 一张小灰度图
        RunContext rc;
        rc.pTable = &t;
        rc.pCalibs = &cs;
        ToolContext ctx(rc);
        ctx.strNode = strNode;
        const ToolStatus st = pTool->run(ctx);
        if (pErr) *pErr = ctx.strError;
        return st;
    };
    QString strErr;
    // 20261111 ZJH rect2 的输入是 rect 的输出：再校正一次 = 二次去畸变，拒绝并点名
    CHECK(fnRunRect(set, QStringLiteral("rect2"), QStringLiteral("rect"), &strErr) == ToolStatus::ConfigError);
    CHECK(strErr.contains(QStringLiteral("rect")));
    CHECK(strErr.contains(QStringLiteral("不能再按标定校正")));
    // 20261111 ZJH cam2 没标定：这一路没有标定
    QMap<QString, std::shared_ptr<const CalibTable>> mapTables;
    mapTables.insert(QString(), scaleTable(0.01));
    CalibSet only1;
    only1.assemble(twoCamFlow(), QStringLiteral("cam1"), 2, mapTables, specsFn());
    CHECK(fnRunRect(only1, QStringLiteral("rect"), QStringLiteral("srcB"), &strErr) == ToolStatus::ConfigError);
    CHECK(strErr.contains(QStringLiteral("这一路（相机 cam2）没有标定")));
}

// ============================================================================
// ⑥ 改名：每台相机的标定文件各自跟着搬
// ============================================================================
TEST_CASE("标定 P4 ⑥: 工位改名——主相机与其它相机各自的标定文件按各自的名字搬；手工指定的路径不动") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const auto fnWrite = [&](const QString& strRel) {
        QFile f(tmp.path() + QLatin1Char('/') + strRel);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("{}");
    };
    fnWrite(QStringLiteral("检测1.calib.json"));
    fnWrite(QStringLiteral("检测1.cam2.calib.json"));
    fnWrite(QStringLiteral("手工.calib.json"));

    quartz::app::RenamePlanInput in;
    in.strRecipeDir = tmp.path();
    in.strCalibration = QStringLiteral("检测1.calib.json");
    in.mapCameraCalibrations.insert(QStringLiteral("cam2"), QStringLiteral("检测1.cam2.calib.json"));
    in.mapCameraCalibrations.insert(QStringLiteral("cam3"), QStringLiteral("手工.calib.json"));   // 手工指定的：不动
    quartz::app::RenameDiskPlan plan;
    QString strErr;
    REQUIRE_MESSAGE(quartz::app::planStationRename(in, Solution(), QStringLiteral("检测1"), QStringLiteral("终检"), &plan, nullptr, &strErr), strErr.toStdString());
    CHECK(plan.strNewCalibration == QStringLiteral("终检.calib.json"));
    CHECK(plan.mapNewCameraCalibrations.value(QStringLiteral("cam2")) == QStringLiteral("终检.cam2.calib.json"));
    CHECK_FALSE(plan.mapNewCameraCalibrations.contains(QStringLiteral("cam3")));
    std::function<void()> fnUndo;
    REQUIRE_MESSAGE(quartz::app::applyStationRenamePlan(plan, &strErr, &fnUndo), strErr.toStdString());
    CHECK(QFile::exists(tmp.path() + QStringLiteral("/终检.calib.json")));
    CHECK(QFile::exists(tmp.path() + QStringLiteral("/终检.cam2.calib.json")));
    CHECK_FALSE(QFile::exists(tmp.path() + QStringLiteral("/检测1.cam2.calib.json")));
    CHECK(QFile::exists(tmp.path() + QStringLiteral("/手工.calib.json")));
    fnUndo();   // 退回：两份都回到老名
    CHECK(QFile::exists(tmp.path() + QStringLiteral("/检测1.calib.json")));
    CHECK(QFile::exists(tmp.path() + QStringLiteral("/检测1.cam2.calib.json")));
    CHECK_FALSE(QFile::exists(tmp.path() + QStringLiteral("/终检.cam2.calib.json")));

    // 20261111 ZJH 新名下 cam2 的目标文件已存在：整体拒（盘上一个字节不动）
    {   // 目标里已有一份内容不同的（字节相同会被当成「撤销一次拷出去的改名」收回源，不在本条范围）
        QFile f(tmp.path() + QStringLiteral("/终检.cam2.calib.json"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("{\"别人的\":1}");
    }
    CHECK_FALSE(quartz::app::planStationRename(in, Solution(), QStringLiteral("检测1"), QStringLiteral("终检"), &plan, nullptr, &strErr));
    CHECK(strErr.contains(QStringLiteral("终检.cam2.calib.json")));
    CHECK(QFile::exists(tmp.path() + QStringLiteral("/检测1.calib.json")));
}
