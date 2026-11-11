// 20261111 ZJH P4 评审修复（.tmp_test/fix/review_calib_p4.md）：
//   S1 标定归属一律按相机名（移除 / 替换 / 重排第一台相机后，谁也不白拿别人的标定）；
//   S2 产线运行器的「节点 → 相机」绑定随热改参重算；
//   I1 来源解析复用内核的 NodeRefs::referencedNodes（只算当前模式下生效的引用、缺省 imageFrom 按规格缺省值）；
//   I2 读盘图像源不借用主相机的标定；
//   I3 试跑标定缓存不无限增长；
//   I4 向导底图来源不明时回退标志置位。
#include <doctest/doctest.h>
#include "CalibHost.h"
#include "CalibSet.h"
#include "CalibTable.h"
#include "CalibWizardLogic.h"
#include "LocalFlowRunner.h"
#include "PluginHost.h"
#include "Solution.h"
#include "StationRename.h"
#include "Station.h"
#include "StationRunner.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonObject>
#include <QTemporaryDir>
#include <cmath>
#include <QThread>

using namespace quartz::vision;

namespace {

ToolRegistry& realRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}

FlowNode mk(const QString& strName, const QString& strType, const QVariantMap& mapParams = {}) {
    FlowNode n;
    n.strName = strName;
    n.strType = strType;
    for (auto it = mapParams.constBegin(); it != mapParams.constEnd(); ++it) n.params.set(it.key(), it.value());
    return n;
}

// 20261111 ZJH 两台相机、真实算子类型的检测流程：每台相机一条 图像源 → 卡尺 → 像素转物理
Flow realTwoCamFlow() {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource"), {{"source", "camera"}, {"camera", "cam1"}});
    f.nodes << mk(QStringLiteral("图像源 2"), QStringLiteral("ImageSource"), {{"source", "camera"}, {"camera", "cam2"}});
    f.nodes << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"), {{"imageFrom", "图像源.image"}});
    f.nodes << mk(QStringLiteral("卡尺2"), QStringLiteral("Caliper"), {{"imageFrom", "图像源 2.image"}});
    f.nodes << mk(QStringLiteral("换算"), QStringLiteral("PixelToPhysical"), {{"nodeA", "卡尺"}});
    f.nodes << mk(QStringLiteral("换算2"), QStringLiteral("PixelToPhysical"), {{"nodeA", "卡尺2"}});
    f.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("卡尺"), QString()} << FlowEdge{QStringLiteral("卡尺"), QStringLiteral("换算"), QString()};
    f.edges << FlowEdge{QStringLiteral("图像源 2"), QStringLiteral("卡尺2"), QString()} << FlowEdge{QStringLiteral("卡尺2"), QStringLiteral("换算2"), QString()};
    return f;
}

QString writeScale(const QTemporaryDir& tmp, const QString& strName, double dMmPerPx) {
    const QString strPath = tmp.path() + QLatin1Char('/') + strName;
    CalibTable t;
    QString strErr;
    REQUIRE(t.setScale(dMmPerPx, &strErr));
    REQUIRE_MESSAGE(t.save(strPath, &strErr), strErr.toStdString());
    return strPath;
}

StationDef twoCamStation(const QTemporaryDir& tmp) {
    StationDef def;
    def.strName = QStringLiteral("检测1");
    def.lstCameras = {QStringLiteral("cam1"), QStringLiteral("cam2")};
    def.flow = realTwoCamFlow();
    def.strCalibration = writeScale(tmp, QStringLiteral("c1.json"), 0.01);
    def.mapCameraCalibrations.insert(QStringLiteral("cam2"), writeScale(tmp, QStringLiteral("c2.json"), 0.02));
    return def;
}

}   // namespace

// ============================================================================
// S1：标定归属按相机名
// ============================================================================
TEST_CASE("P4 评审 S1: 移除第一台相机——cam2 仍用自己的标定，不继承 cam1 的；读回不丢；重新加回 cam1 找得回它的标定") {
    Solution sol;
    StationDef def;
    def.strName = QStringLiteral("检测1");
    def.lstCameras = {QStringLiteral("cam1"), QStringLiteral("cam2")};
    def.strCalibration = QStringLiteral("检测1.calib.json");
    def.mapCameraCalibrations.insert(QStringLiteral("cam2"), QStringLiteral("检测1.cam2.calib.json"));
    sol.stations.push_back(def);
    QString strErr;
    REQUIRE_MESSAGE(sol.setStationCameras(QStringLiteral("检测1"), {QStringLiteral("cam2")}, &strErr), strErr.toStdString());
    const StationDef* p = sol.station(QStringLiteral("检测1"));
    REQUIRE(p != nullptr);
    CHECK(p->calibrationOf(QStringLiteral("cam2")) == QStringLiteral("检测1.cam2.calib.json"));   // 缺陷时这里是 检测1.calib.json（cam1 的）
    CHECK(p->calibrationOf(QString()) == QStringLiteral("检测1.cam2.calib.json"));                 // 空相机 = 新的第一台
    // 存盘读回：cam2 的标定不丢，也不会因为键等于主相机被丢弃
    StationDef back;
    REQUIRE_MESSAGE(back.fromJson(p->toJson(), &strErr), strErr.toStdString());
    CHECK(back.calibrationOf(QStringLiteral("cam2")) == QStringLiteral("检测1.cam2.calib.json"));
    CHECK(back.calibrationOf(QStringLiteral("cam1")) == QStringLiteral("检测1.calib.json"));       // cam1 的标定留在方案里（按名字，不丢）
    // 再把 cam1 加回去（排在 cam2 后面）：它仍是自己那份
    REQUIRE(sol.setStationCameras(QStringLiteral("检测1"), {QStringLiteral("cam2"), QStringLiteral("cam1")}, &strErr));
    p = sol.station(QStringLiteral("检测1"));
    CHECK(p->calibrationOf(QStringLiteral("cam1")) == QStringLiteral("检测1.calib.json"));
    CHECK(p->calibrationOf(QStringLiteral("cam2")) == QStringLiteral("检测1.cam2.calib.json"));
}

TEST_CASE("P4 评审 S1: 重排 / 替换第一台——每台相机的标定跟着名字走；新相机未标定、不白拿别人的") {
    Solution sol;
    StationDef def;
    def.strName = QStringLiteral("检测1");
    def.lstCameras = {QStringLiteral("cam1"), QStringLiteral("cam2")};
    def.strCalibration = QStringLiteral("m.json");
    def.mapCameraCalibrations.insert(QStringLiteral("cam2"), QStringLiteral("c2.json"));
    sol.stations.push_back(def);
    QString strErr;
    // 对调顺序
    REQUIRE(sol.setStationCameras(QStringLiteral("检测1"), {QStringLiteral("cam2"), QStringLiteral("cam1")}, &strErr));
    const StationDef* p = sol.station(QStringLiteral("检测1"));
    CHECK(p->calibrationOf(QStringLiteral("cam1")) == QStringLiteral("m.json"));
    CHECK(p->calibrationOf(QStringLiteral("cam2")) == QStringLiteral("c2.json"));
    StationDef back;
    REQUIRE(back.fromJson(p->toJson(), &strErr));
    CHECK(back.calibrationOf(QStringLiteral("cam1")) == QStringLiteral("m.json"));
    CHECK(back.calibrationOf(QStringLiteral("cam2")) == QStringLiteral("c2.json"));
    // 把第一台换成没标过的新相机 cam3：它没有标定，cam2 仍是自己的
    REQUIRE(sol.setStationCameras(QStringLiteral("检测1"), {QStringLiteral("cam3"), QStringLiteral("cam2")}, &strErr));
    p = sol.station(QStringLiteral("检测1"));
    CHECK(p->calibrationOf(QStringLiteral("cam3")).isEmpty());   // 缺陷时 cam3 拿到 cam1 的 m.json
    CHECK(p->calibrationOf(QString()).isEmpty());
    CHECK(p->calibrationOf(QStringLiteral("cam2")) == QStringLiteral("c2.json"));
    // 单相机工位换相机：新相机同样不继承旧相机的标定
    StationDef one;
    one.strName = QStringLiteral("单");
    one.lstCameras = {QStringLiteral("camA")};
    one.strCalibration = QStringLiteral("a.json");
    sol.stations.push_back(one);
    REQUIRE(sol.setStationCameras(QStringLiteral("单"), {QStringLiteral("camB")}, &strErr));
    CHECK(sol.station(QStringLiteral("单"))->calibrationOf(QStringLiteral("camB")).isEmpty());
    CHECK(sol.station(QStringLiteral("单"))->calibrationOf(QStringLiteral("camA")) == QStringLiteral("a.json"));   // 旧相机的标定按名字留着
}

TEST_CASE("P4 评审 S1: 没动过相机表的老方案存盘逐字节不变（不多出新键）") {
    StationDef def;
    def.strName = QStringLiteral("检测1");
    def.lstCameras = {QStringLiteral("cam1"), QStringLiteral("cam2")};
    def.strCalibration = QStringLiteral("m.json");
    const QJsonObject o = def.toJson();
    StationDef back;
    QString strErr;
    REQUIRE(back.fromJson(o, &strErr));
    CHECK(back.toJson() == o);
    CHECK_FALSE(o.contains(QStringLiteral("cameraCalibrations")));
}

// ============================================================================
// S2：热改参后绑定重算
// ============================================================================
TEST_CASE("P4 评审 S2: 产线热改 imageFrom 后，节点的相机绑定跟着重算（不再用构造时的旧绑定）") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    StationDef def = twoCamStation(tmp);
    def.trigger = TriggerMode::Continuous;
    StationRunner runner(def, realRegistry(), 1);
    CHECK(runner.calibBindingOf(QStringLiteral("换算")).strCamera == QStringLiteral("cam1"));
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    // 属性面板把「卡尺」的输入图改成「图像源 2」（cam2）
    REQUIRE_MESSAGE(runner.setParam(QStringLiteral("卡尺"), QStringLiteral("imageFrom"), QStringLiteral("图像源 2.image"), &strErr), strErr.toStdString());
    const quint64 nSeq = runner.paramsQueuedSeq();
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 3000 && runner.paramsAppliedState(0, nSeq, nullptr) != 1) QThread::msleep(10);
    REQUIRE(runner.paramsAppliedState(0, nSeq, nullptr) == 1);
    const quartz::abi::CalibBinding b = runner.calibBindingOf(QStringLiteral("换算"));
    CHECK(b.strCamera == QStringLiteral("cam2"));    // 缺陷时仍是 cam1：产线用 cam1 的标定换算 cam2 的像素
    REQUIRE(b.pCalib != nullptr);
    CHECK(b.pCalib->mmPerPixel() == doctest::Approx(0.02));
    // 改回去：绑定也改回去（同一条通路）
    REQUIRE(runner.setParam(QStringLiteral("卡尺"), QStringLiteral("imageFrom"), QStringLiteral("图像源.image"), &strErr));
    const quint64 nSeq2 = runner.paramsQueuedSeq();
    t.restart();
    while (t.elapsed() < 3000 && runner.paramsAppliedState(0, nSeq2, nullptr) != 1) QThread::msleep(10);
    CHECK(runner.calibBindingOf(QStringLiteral("换算")).strCamera == QStringLiteral("cam1"));
    // 停线再起线：重启后仍是镜像里生效的值（这里是 cam1）
    runner.stop();
    REQUIRE(runner.setParam(QStringLiteral("卡尺"), QStringLiteral("imageFrom"), QStringLiteral("图像源 2.image"), &strErr));
    REQUIRE(runner.start(&strErr));
    CHECK(runner.calibBindingOf(QStringLiteral("换算")).strCamera == QStringLiteral("cam2"));
    runner.stop();
}

// ============================================================================
// I1：解析走 referencedNodes
// ============================================================================
TEST_CASE("P4 评审 I1: 隐藏槽里残留的另一路节点不算上游；缺省 imageFrom 按规格缺省值（读「图像源」= 主相机），不退回连线绑到别的相机") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    StationDef def = twoCamStation(tmp);
    // ① 像素转物理切到「圆」：nodeB 是隐藏槽，里面残留着 cam2 的卡尺——不该被算进来
    FlowNode* pConv = def.flow.node(QStringLiteral("换算"));
    REQUIRE(pConv != nullptr);
    pConv->params.set(QStringLiteral("kind"), QStringLiteral("circle"));
    pConv->params.set(QStringLiteral("nodeB"), QStringLiteral("卡尺2"));
    // ② 卡尺 3 没写 imageFrom 键（规格缺省 图像源.image），连线却挂在「图像源 2」后面
    def.flow.nodes << mk(QStringLiteral("卡尺3"), QStringLiteral("Caliper"));
    def.flow.nodes << mk(QStringLiteral("换算3"), QStringLiteral("PixelToPhysical"), {{"nodeA", "卡尺3"}});
    def.flow.edges << FlowEdge{QStringLiteral("图像源 2"), QStringLiteral("卡尺3"), QString()} << FlowEdge{QStringLiteral("卡尺3"), QStringLiteral("换算3"), QString()};
    StationRunner runner(def, realRegistry(), 1);
    const quartz::abi::CalibBinding b1 = runner.calibBindingOf(QStringLiteral("换算"));
    CHECK(b1.strWhy.isEmpty());                                    // 缺陷时：误报「输入来自 2 台不同相机」
    CHECK(b1.strCamera == QStringLiteral("cam1"));
    const quartz::abi::CalibBinding b3 = runner.calibBindingOf(QStringLiteral("换算3"));
    CHECK(b3.strCamera == QStringLiteral("cam1"));                 // 缺陷时：按连线绑到 cam2
    // ③ 点名了一个不存在的节点（悬空引用）：引擎会在那里报没有输入——这里也追不到图像源，不退回连线去借「图像源 2」的相机
    def.flow.nodes << mk(QStringLiteral("卡尺4"), QStringLiteral("Caliper"), {{"imageFrom", "没有这个节点.image"}});
    def.flow.nodes << mk(QStringLiteral("换算4"), QStringLiteral("PixelToPhysical"), {{"nodeA", "卡尺4"}});
    def.flow.edges << FlowEdge{QStringLiteral("图像源 2"), QStringLiteral("卡尺4"), QString()} << FlowEdge{QStringLiteral("卡尺4"), QStringLiteral("换算4"), QString()};
    StationRunner runner4(def, realRegistry(), 1);
    const quartz::abi::CalibBinding b4 = runner4.calibBindingOf(QStringLiteral("换算4"));
    CHECK(b4.pCalib == nullptr);
    CHECK(b4.strWhy.contains(QStringLiteral("找不到这个节点的来源相机")));   // 缺陷时按连线绑到 cam2
    // 切回「两点」：nodeB 生效，跨相机照报（上面往 def.flow.nodes 里加过节点，指针要重取）
    def.flow.node(QStringLiteral("换算"))->params.set(QStringLiteral("kind"), QStringLiteral("twoPoints"));
    StationRunner runner2(def, realRegistry(), 1);
    CHECK(runner2.calibBindingOf(QStringLiteral("换算")).strWhy.contains(QStringLiteral("先各自换算成毫米再合并")));
}

// ============================================================================
// I2：读盘图像源不借用主相机
// ============================================================================
TEST_CASE("P4 评审 I2: 读盘图像源——camera 指明了就按那台取标定；没指明（多相机工位）报「没有指明相机」，不借主相机；单相机工位照旧") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    StationDef def = twoCamStation(tmp);
    // 「图像源 2」改成读文件，camera 仍写着 cam2
    def.flow.node(QStringLiteral("图像源 2"))->params.set(QStringLiteral("source"), QStringLiteral("file"));
    StationRunner r1(def, realRegistry(), 1);
    const quartz::abi::CalibBinding b = r1.calibBindingOf(QStringLiteral("换算2"));
    CHECK(b.strCamera == QStringLiteral("cam2"));                  // 缺陷时：读盘一律算主相机（cam1）
    REQUIRE(b.pCalib != nullptr);
    CHECK(b.pCalib->mmPerPixel() == doctest::Approx(0.02));
    // camera 没填：不许悄悄用主相机的
    def.flow.node(QStringLiteral("图像源 2"))->params.set(QStringLiteral("camera"), QString());
    StationRunner r2(def, realRegistry(), 1);
    const quartz::abi::CalibBinding b2 = r2.calibBindingOf(QStringLiteral("换算2"));
    CHECK(b2.pCalib == nullptr);
    CHECK(b2.strWhy.contains(QStringLiteral("读盘")));
    CHECK(b2.strWhy.contains(QStringLiteral("没有指明相机")));
    // 单相机工位：读盘图像源照旧用那一份
    StationDef one = def;
    one.lstCameras = {QStringLiteral("cam1")};
    one.mapCameraCalibrations.clear();
    StationRunner r3(one, realRegistry(), 1);
    CHECK(r3.calibBindingOf(QStringLiteral("换算2")).pCalib != nullptr);
    CHECK(r3.calibBindingOf(QStringLiteral("换算2")).strWhy.isEmpty());
}

// ============================================================================
// I3：试跑标定缓存有界
// ============================================================================
TEST_CASE("P4 评审 I3: 试跑标定缓存——同一路径文件反复改写，缓存里始终只留最新一份；换工位清掉旧的") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strCal = tmp.path() + QStringLiteral("/a.calib.json");
    CalibTable t;
    QString strErr;
    REQUIRE(t.setScale(0.05, &strErr));
    REQUIRE_MESSAGE(t.save(strCal, &strErr), strErr.toStdString());
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource"), {{"source", "file"}});
    quartz::ui::LocalFlowRunner r(realRegistry());
    quartz::ui::LocalRunRequest q;
    q.flow = f;
    q.strStation = QStringLiteral("工位1");
    q.strCalibration = strCal;
    for (int i = 0; i < 10; ++i) {
        REQUIRE(t.setScale(0.05 + 0.001 * (i + 1), &strErr));
        REQUIRE_MESSAGE(t.save(strCal, &strErr), strErr.toStdString());
        QFile file(strCal);
        REQUIRE(file.open(QIODevice::ReadWrite));
        REQUIRE(file.setFileTime(QDateTime::currentDateTime().addSecs(60 + i), QFileDevice::FileModificationTime));
        file.close();
        r.runSync(q);
    }
    CHECK(r.calibCacheEntries() == 1);   // 缺陷时是 10
    // 换到别的工位、没有标定：旧表不再留着
    quartz::ui::LocalRunRequest q2;
    q2.flow = f;
    q2.strStation = QStringLiteral("工位2");
    r.runSync(q2);
    CHECK(r.calibCacheEntries() == 0);
}

// ============================================================================
// I4：来源不明的底图要让人看见
// ============================================================================
TEST_CASE("P4 评审 I4: 向导底图——来源不明的单帧（读盘的调机图）在标某台相机时置回退标志，宿主据此在向导里明说") {
    auto pDisk = std::make_shared<quartz::abi::Frame>();   // 盘上的图：没有相机名、没有同组帧
    const quartz::abi::FramePtr pFrame = pDisk;
    bool bFallback = false;
    const quartz::abi::FramePtr pOut = quartz::ui::calibFrameOfCamera(pFrame, QStringLiteral("cam2"), &bFallback);
    CHECK(pOut == pFrame);          // 不拦：照用
    CHECK(bFallback);               // 缺陷时：false，任何相机都照用且不提示
}

// ============================================================================
// 宿主接线（CalibHost）：标哪台相机 / 存哪个文件 / 复制来源（评审 T7）
// ============================================================================
TEST_CASE("P4 评审 T7: 宿主定标定目标——按相机名认、文件不撞别的相机、复制来源只列已标定的其它相机、对位整站不按相机分") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strP1 = writeScale(tmp, QStringLiteral("p1.json"), 0.01);
    StationDef def;
    def.strName = QStringLiteral("检测1");
    def.lstCameras = {QStringLiteral("cam1"), QStringLiteral("cam2")};
    def.strCalibration = strP1;                                                    // cam1（绝对路径：复制来源要核文件在）
    // ① 标 cam2：多相机工位里写真名；文件是 <工位>.<相机>.calib.json；可复制来源 = cam1
    quartz::app::CalibTarget t = quartz::app::planCalibTarget(def, QStringLiteral("检测1"), QStringLiteral("cam2"));
    CHECK(t.strCamName == QStringLiteral("cam2"));
    CHECK(t.strFileRel == QStringLiteral("检测1.cam2.calib.json"));
    CHECK(t.strOldPath.isEmpty());
    REQUIRE(t.copySources.size() == 1);
    CHECK(t.copySources[0].strCamera == QStringLiteral("cam1"));
    CHECK(t.copySources[0].strFile == strP1);
    // ② 标主相机（入口没带相机）：也写真名，文件沿用老名字 <工位>.calib.json，旧路径 = 方案里的
    def.strCalibration = QStringLiteral("检测1.calib.json");
    t = quartz::app::planCalibTarget(def, QStringLiteral("检测1"), QString());
    CHECK(t.strCamName == QStringLiteral("cam1"));
    CHECK(t.strFileRel == QStringLiteral("检测1.calib.json"));
    CHECK(t.strOldPath == QStringLiteral("检测1.calib.json"));
    CHECK(t.copySources.isEmpty());   // cam2 没有标定
    // ③ 移除 cam1 后（S1）：cam2 成了唯一一台，它的标定文件是带相机名写法；默认名 检测1.calib.json 被 cam1 的孤儿项占着，不许写到它头上
    Solution sol;
    StationDef two = def;
    two.mapCameraCalibrations.insert(QStringLiteral("cam2"), QStringLiteral("检测1.cam2.calib.json"));
    sol.stations.push_back(two);
    QString strErr;
    REQUIRE(sol.setStationCameras(QStringLiteral("检测1"), {QStringLiteral("cam2")}, &strErr));
    const StationDef* pOne = sol.station(QStringLiteral("检测1"));
    t = quartz::app::planCalibTarget(*pOne, QStringLiteral("检测1"), QString());
    CHECK(t.strCamName.isEmpty());                                   // 单相机工位：向导不说「标哪台」
    CHECK(t.strFileRel == QStringLiteral("检测1.cam2.calib.json"));  // 沿用 cam2 自己的文件，缺陷时是 检测1.calib.json（cam1 的）
    CHECK(t.strOldPath == QStringLiteral("检测1.cam2.calib.json"));
    // ④ 没有现成文件、默认名被别的相机的孤儿项占着：换成带相机名的
    StationDef three;
    three.strName = QStringLiteral("检测1");
    three.lstCameras = {QStringLiteral("camX"), QStringLiteral("cam2")};
    three.mapCameraCalibrations.insert(QStringLiteral("cam1"), QStringLiteral("检测1.calib.json"));   // 被移走的旧第一台
    t = quartz::app::planCalibTarget(three, QStringLiteral("检测1"), QStringLiteral("camX"));
    CHECK(t.strFileRel == QStringLiteral("检测1.camX.calib.json"));
    // ⑥ 方案里写着 cam1 的标定路径、盘上没有这个文件：不当复制来源（复制会读不到）
    StationDef ghost;
    ghost.strName = QStringLiteral("检测1");
    ghost.lstCameras = {QStringLiteral("cam1"), QStringLiteral("cam2")};
    ghost.strCalibration = tmp.path() + QStringLiteral("/不在盘上.calib.json");
    t = quartz::app::planCalibTarget(ghost, QStringLiteral("检测1"), QStringLiteral("cam2"));
    CHECK(t.copySources.isEmpty());
    // ⑤ 对位整站：相机再多也不按相机分（装配器不读 cameraCalibrations）
    StationDef asmDef;
    asmDef.strName = QStringLiteral("对位");
    asmDef.lstCameras = {QStringLiteral("c1"), QStringLiteral("c2")};
    asmDef.extra.insert(QLatin1String(kAssemblyKey), QJsonObject());
    t = quartz::app::planCalibTarget(asmDef, QStringLiteral("对位"), QStringLiteral("c2"));
    CHECK(t.strCamName.isEmpty());
    CHECK(t.copySources.isEmpty());
}

TEST_CASE("P4 评审 T7: 撤销按相机名写回——标 cam2 之后移走 cam1，撤销仍只动 cam2 那一份，不碰 cam1 的标定") {
    Solution sol;
    StationDef def;
    def.strName = QStringLiteral("检测1");
    def.lstCameras = {QStringLiteral("cam1"), QStringLiteral("cam2")};
    def.strCalibration = QStringLiteral("检测1.calib.json");
    sol.stations.push_back(def);
    QString strErr;
    const quartz::app::CalibTarget t = quartz::app::planCalibTarget(*sol.station(QStringLiteral("检测1")), QStringLiteral("检测1"), QStringLiteral("cam2"));
    // 向导保存：按相机名写进方案
    REQUIRE(sol.setStationCameraCalibration(QStringLiteral("检测1"), t.strCamName, t.strFileRel, &strErr));
    CHECK(sol.station(QStringLiteral("检测1"))->calibrationOf(QStringLiteral("cam2")) == QStringLiteral("检测1.cam2.calib.json"));
    CHECK(sol.station(QStringLiteral("检测1"))->strCalibration == QStringLiteral("检测1.calib.json"));   // 主相机那份没动
    // 之后在图像源页移走 cam1：cam2 成了第一台
    REQUIRE(sol.setStationCameras(QStringLiteral("检测1"), {QStringLiteral("cam2")}, &strErr));
    // 撤销（宿主 fnPutCalib 写回「标之前的路径」= 空，按相机名）：只清 cam2 的，cam1 的标定仍按名字留着
    REQUIRE(sol.setStationCameraCalibration(QStringLiteral("检测1"), t.strCamName, t.strOldPath, &strErr));
    const StationDef* p = sol.station(QStringLiteral("检测1"));
    CHECK(p->calibrationOf(QStringLiteral("cam2")).isEmpty());
    CHECK(p->calibrationOf(QStringLiteral("cam1")) == QStringLiteral("检测1.calib.json"));   // 缺陷时 cam1 的标定被当成 cam2 的清掉
}

// ============================================================================
// 图像源页按相机取像素当量与状态说明（评审 T10）
// ============================================================================
TEST_CASE("P4 评审 T10: 图像源页按相机取——各取各的；没标定的相机交 0 / 空，不显示别的相机的数；运行器没起来交 0") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    StationDef def = twoCamStation(tmp);
    // cam2 换成 X ≠ Y 的比例（状态说明要带出两个比例）
    CalibTable t2;
    QString strErr;
    REQUIRE(t2.setScaleXY(0.02, 0.03, &strErr));
    REQUIRE(t2.save(def.calibrationOf(QStringLiteral("cam2")), &strErr));
    StationRunner runner(def, realRegistry(), 1);
    CHECK(quartz::app::calibMmPerPixelOf(&runner, QStringLiteral("cam1")) == doctest::Approx(0.01));
    CHECK(quartz::app::calibMmPerPixelOf(&runner, QString()) == doctest::Approx(0.01));            // 空 = 主相机
    CHECK(quartz::app::calibMmPerPixelOf(&runner, QStringLiteral("cam2")) == doctest::Approx(std::sqrt(0.02 * 0.03)));
    CHECK(quartz::app::calibNoteOf(&runner, QStringLiteral("cam2")).contains(QStringLiteral("比例 X")));
    CHECK(quartz::app::calibNoteOf(&runner, QStringLiteral("cam1")).isEmpty());
    // cam2 没标定：0 / 空，绝不是 cam1 的 0.01
    def.mapCameraCalibrations.clear();
    StationRunner r2(def, realRegistry(), 1);
    CHECK(quartz::app::calibMmPerPixelOf(&r2, QStringLiteral("cam2")) == 0.0);
    CHECK(quartz::app::calibNoteOf(&r2, QStringLiteral("cam2")).isEmpty());
    CHECK(quartz::app::calibMmPerPixelOf(nullptr, QStringLiteral("cam1")) == 0.0);                  // 运行器没起来
    CHECK(quartz::app::calibNoteOf(nullptr, QStringLiteral("cam1")).isEmpty());
}

// ============================================================================
// 改名：带相机名写法的第一台相机文件、孤儿项
// ============================================================================
TEST_CASE("P4 评审 S1: 改名认两种写法——第一台相机的文件是带相机名写法、被移走的旧第一台留着主相机式写法，各自搬、各保持原写法") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const auto fnWrite = [&](const QString& strRel, const char* sz) {
        QFile f(tmp.path() + QLatin1Char('/') + strRel);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(sz);
    };
    fnWrite(QStringLiteral("检测1.cam2.calib.json"), "{\"a\":1}");   // 现在的第一台 cam2（带相机名写法）
    fnWrite(QStringLiteral("检测1.calib.json"), "{\"b\":1}");        // 被移走的旧第一台 cam1（主相机式写法）
    quartz::app::RenamePlanInput in;
    in.strRecipeDir = tmp.path();
    in.strPrimaryCamera = QStringLiteral("cam2");
    in.strCalibration = QStringLiteral("检测1.cam2.calib.json");
    in.mapCameraCalibrations.insert(QStringLiteral("cam1"), QStringLiteral("检测1.calib.json"));
    quartz::app::RenameDiskPlan plan;
    QString strErr;
    REQUIRE_MESSAGE(quartz::app::planStationRename(in, Solution(), QStringLiteral("检测1"), QStringLiteral("终检"), &plan, nullptr, &strErr), strErr.toStdString());
    CHECK(plan.strNewCalibration == QStringLiteral("终检.cam2.calib.json"));                                  // 缺陷时：带相机名写法认不出，不搬
    CHECK(plan.mapNewCameraCalibrations.value(QStringLiteral("cam1")) == QStringLiteral("终检.calib.json"));
}

// ============================================================================
// 评审待核 Q4：来源解析的耗时（所有节点共用一份记忆）
// ============================================================================
TEST_CASE("P4 评审 Q4: 一百多个节点的流程装一次标定集（解析每个节点的来源）在 Debug 下也远小于一秒") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource"), {{"source", "camera"}, {"camera", "cam1"}});
    f.nodes << mk(QStringLiteral("图像源 2"), QStringLiteral("ImageSource"), {{"source", "camera"}, {"camera", "cam2"}});
    for (int i = 0; i < 50; ++i) {   // 50 组 卡尺 → 像素转物理，奇数组读第二台
        const QString strSrc = (i % 2) ? QStringLiteral("图像源 2.image") : QStringLiteral("图像源.image");
        f.nodes << mk(QStringLiteral("卡尺%1").arg(i), QStringLiteral("Caliper"), {{"imageFrom", strSrc}});
        f.nodes << mk(QStringLiteral("换算%1").arg(i), QStringLiteral("PixelToPhysical"), {{"nodeA", QStringLiteral("卡尺%1").arg(i)}});
    }
    CalibSet set;
    QElapsedTimer t;
    t.start();
    set.assemble(f, QStringLiteral("cam1"), 2, {}, paramSpecsOf(realRegistry()));
    const qint64 nMs = t.elapsed();
    INFO("assemble 102 nodes took ", nMs, " ms");
    CHECK(nMs < 1000);
    CHECK(set.bindingOf(QStringLiteral("换算1")).strCamera == QStringLiteral("cam2"));   // 解析结果也对
    CHECK(set.bindingOf(QStringLiteral("换算2")).strCamera == QStringLiteral("cam1"));
}
