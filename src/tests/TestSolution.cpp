// 20260903 ZJH 方案：四层未知键往返、setParam 校验回显与回调、缺省方案可实例化、空方案与坏文件
#include <doctest/doctest.h>
#include "FlowEngine.h"
#include "HalconEngine.h"
#include "PluginHost.h"
#include "Solution.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUuid>

using namespace quartz::vision;

namespace {
ToolRegistry& templateRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { PluginHost host; host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry); s_bLoaded = true; }
    return s_registry;
}
// 20260903 ZJH 终审 M11：临时 .json 原来只靠用例末尾的 QFile::remove 清理，中途任何 REQUIRE 失败都会直接跳出，
// %TEMP% 里就留下 quartz_solution_*.json。改用与 TestHeadless 的 RootGuard 同一个思路：作用域守卫，析构必删
struct FileGuard { QString strPath; ~FileGuard() { QFile::remove(strPath); } };
QString tempFile(const char* szTag) {
    return QDir::tempPath() + QStringLiteral("/quartz_solution_") + QLatin1String(szTag) + QLatin1Char('_') + QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral(".json");
}
}

TEST_CASE("Solution: load(save()) 恒等且四层未知键保留") {
    const QByteArray json = R"({
        "version": 1, "name": "示例线", "site": "车间A",
        "stations": [{
            "name": "工位1", "executor": "local", "cameras": ["Cam1"], "operatorNote": "keep",
            "trigger": {"mode": "Hardware", "timeoutMs": 500},
            "queue": {"capacity": 4, "policy": "DropOldest", "maxAgeMs": 500},
            "calibration": "calib/工位1.json",
            "flow": {"layout": "grid", "nodes": [{"name": "图像源", "type": "ImageSource", "params": {}, "color": "red"}], "edges": []}
        }],
        "comm": {"channels": []}, "assets": {"models": [], "templates": []}
    })";
    Solution s;
    QString strErr;
    REQUIRE_MESSAGE(s.fromJson(QJsonDocument::fromJson(json).object(), &strErr), strErr.toStdString());
    CHECK(s.strName == "示例线");
    REQUIRE(s.stations.size() == 1);
    CHECK(s.stations[0].trigger == TriggerMode::Hardware);
    CHECK(s.stations[0].strCalibration == "calib/工位1.json");
    CHECK(s.extra.value("site").toString() == "车间A");
    CHECK(s.stations[0].extra.value("operatorNote").toString() == "keep");
    CHECK(s.stations[0].flow.extra.value("layout").toString() == "grid");
    CHECK(s.stations[0].flow.nodes[0].extra.value("color").toString() == "red");
    // 20260903 ZJH S1：相机段一起往返（Task 9），确认 fps/folder 存取正确、cameras 是已知键不落进 extra
    s.cameras = QJsonObject{{"Sim1", QJsonObject{{"folder", "${HALCONEXAMPLES}/images/brake_disk"}, {"fps", 10.0}, {"loop", true}}}};
    const QString strPath = tempFile("rt");
    FileGuard guardPath{strPath};
    REQUIRE(s.save(strPath, &strErr));
    Solution back;
    REQUIRE(back.load(strPath, &strErr));
    CHECK(back.toJson() == s.toJson());                                      // 20260903 ZJH load(save()) 恒等
    const QJsonObject o = back.toJson();
    CHECK(o.value("site").toString() == "车间A");
    CHECK(o.value("stations").toArray().at(0).toObject().value("operatorNote").toString() == "keep");
    CHECK(back.cameras.value("Sim1").toObject().value("fps").toDouble() == doctest::Approx(10.0));
    CHECK(back.cameras.value("Sim1").toObject().value("folder").toString() == "${HALCONEXAMPLES}/images/brake_disk");
    CHECK_FALSE(back.extra.contains("cameras"));   // 20260903 ZJH 已是已知键，不进 extra
}

TEST_CASE("Solution: setParam 校验修正回显、拒绝未知工位/节点/键、回调与脏标记") {
    REQUIRE(HalconEngine::init(nullptr));
    Solution s = Solution::makeDefault();
    QString strErr;
    QStringList fixes;
    struct Seen { QString strStation, strNode, strKey; QVariant value; int nCalls = 0; } seen;
    s.setParamChanged([&seen](const QString& a, const QString& b, const QString& c, const QVariant& v) { seen = {a, b, c, v, seen.nCalls + 1}; });
    CHECK_FALSE(s.isDirty());
    REQUIRE(s.setParam("工位1", "模板", "delayMs", 5000, templateRegistry(), &strErr, &fixes));
    REQUIRE(fixes.size() == 1);
    CHECK(fixes[0] == "delayMs: 5000 -> 1000");
    CHECK(s.station("工位1")->flow.node("模板")->params.value("delayMs").toInt() == 1000);
    CHECK(seen.nCalls == 1);
    CHECK(seen.strStation == "工位1");
    CHECK(seen.strNode == "模板");
    CHECK(seen.value.toInt() == 1000);                                       // 回调拿修正后的值
    CHECK(s.isDirty());
    CHECK_FALSE(s.setParam("没有", "模板", "delayMs", 1, templateRegistry(), &strErr));
    CHECK(strErr.contains("工位不存在"));
    CHECK_FALSE(s.setParam("工位1", "没有", "delayMs", 1, templateRegistry(), &strErr));
    CHECK_FALSE(s.setParam("工位1", "模板", "nope", 1, templateRegistry(), &strErr));
    CHECK(strErr.contains("没有参数"));
    CHECK(seen.nCalls == 1);                                                 // 被拒绝的不回调
    const QString strPath = tempFile("dirty");
    FileGuard guardPath{strPath};
    REQUIRE(s.save(strPath, &strErr));
    CHECK_FALSE(s.isDirty());                                                // 存过就不脏
}

TEST_CASE("Solution: 缺省方案通过校验并能实例化") {
    REQUIRE(HalconEngine::init(nullptr));
    const Solution s = Solution::makeDefault();
    REQUIRE(s.stations.size() == 1);
    CHECK(s.stations[0].strName == "工位1");
    CHECK(s.stations[0].lstCameras == QStringList{"Sim1"});
    CHECK(s.stations[0].nQueueCapacity == kDefaultFrameQueueCapacity);
    QString strErr;
    CHECK(Flow::validate(s.stations[0].flow, &templateRegistry(), &strErr));
    FlowInstance inst;
    CHECK_MESSAGE(FlowEngine::instantiate(s.stations[0].flow, templateRegistry(), inst, &strErr), strErr.toStdString());
    CHECK(inst.order == QStringList{"模板"});
    CHECK(Solution::defaultPath().endsWith("/recipes/default.json"));
}

TEST_CASE("Solution: 空方案往返；文件缺失与 JSON 损坏报错；工位重名拒绝") {
    Solution empty = Solution::makeEmpty("空");
    CHECK(empty.stations.isEmpty());
    Solution back;
    QString strErr;
    REQUIRE(back.fromJson(empty.toJson(), &strErr));
    CHECK(back.strName == "空");
    CHECK(back.toJson() == empty.toJson());
    CHECK_FALSE(back.load(QDir::tempPath() + "/quartz_no_such_solution.json", &strErr));
    CHECK(strErr.contains("打不开"));
    const QString strBad = tempFile("bad");
    FileGuard guardBad{strBad};
    { QFile f(strBad); REQUIRE(f.open(QIODevice::WriteOnly)); f.write("{ not json"); }
    CHECK_FALSE(back.load(strBad, &strErr));
    CHECK(strErr.contains("无效"));
    Solution dup;
    CHECK_FALSE(dup.fromJson(QJsonDocument::fromJson(R"({"stations":[{"name":"x","flow":{}},{"name":"x","flow":{}}]})").object(), &strErr));
    CHECK(strErr.contains("重复"));
}

// 20260930 ZJH 审计栏的值文本：ROI（QVariantMap）原先经 QVariant::toString 记成空串，「在图上框」一次改动前后两栏都是空的。
// 复合值要记成能看懂、能比对的 JSON；标量照旧
TEST_CASE("审计值文本 09-30: ROI 这类复合值记成紧凑 JSON，标量照旧") {
    QVariantMap roi;   // 一个与图像轴平行的矩形 ROI（rect1 的四个键）
    roi.insert(QStringLiteral("r1"), 10.0);
    roi.insert(QStringLiteral("c1"), 20.0);
    roi.insert(QStringLiteral("r2"), 110.0);
    roi.insert(QStringLiteral("c2"), 220.0);
    const QString strRoi = auditValueText(QVariant(roi));
    CHECK_FALSE(strRoi.isEmpty());                                                          // 原先的缺口：空串
    CHECK(strRoi == QStringLiteral(R"({"c1":20,"c2":220,"r1":10,"r2":110})"));             // 键序固定，改前改后能逐字比对
    const QVariantList lstRows = {1.0, 2.5, 3.0};                                           // 多边形顶点表这类列表
    CHECK(auditValueText(QVariant(lstRows)) == QStringLiteral("[1,2.5,3]"));
    CHECK(auditValueText(QVariant(0.7)) == QStringLiteral("0.7"));                          // 标量不变
    CHECK(auditValueText(QVariant(QStringLiteral("rect1"))) == QStringLiteral("rect1"));
    CHECK(auditValueText(QVariant()).isEmpty());                                            // 没有值：空串（同原行为）
}
