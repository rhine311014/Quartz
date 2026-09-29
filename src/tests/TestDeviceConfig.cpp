// 20260929 ZJH M9 C4（设备窗口的数据层，先红后绿）：工位触发的边沿与延时、方案写回（相机参数 / 触发线 / 工位触发 / 绑定相机）、绑定校验
#include "SolutionAssembler.h"
#include "Solution.h"
#include <doctest/doctest.h>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using namespace quartz::vision;
using quartz::app::SolutionAssembler;

namespace {
// 20260929 ZJH 一个最小工位（只有模板节点：图像来源 = 相机）
StationDef stationOf(const QString& strName, const QString& strCamera, TriggerMode mode) {
    StationDef def;
    QString strErr;
    REQUIRE(def.fromJson(QJsonDocument::fromJson(R"({"name": "x", "cameras": ["c"], "trigger": {"mode": "Continuous"},
        "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}})").object(), &strErr));
    def.strName = strName;
    def.lstCameras = QStringList{strCamera};
    def.trigger = mode;
    return def;
}
// 20260929 ZJH 同上，但图像源是文件（frameSourceOf 认 File）
StationDef fileStationOf(const QString& strName, TriggerMode mode) {
    StationDef def;
    QString strErr;
    REQUIRE(def.fromJson(QJsonDocument::fromJson(R"({"name": "x", "cameras": ["Sim1"], "trigger": {"mode": "Continuous"},
        "flow": {"nodes": [{"name": "图像源", "type": "ImageSource", "params": {"source": "file", "imageFile": "a.png"}}], "edges": []}})").object(), &strErr));
    def.strName = strName;
    def.trigger = mode;
    return def;
}
int indexOf(const QVector<QPair<QString, QString>>& vec, const QString& strKey) {
    for (int i = 0; i < vec.size(); ++i) if (vec[i].first == strKey) return i;
    return -1;
}
}

TEST_CASE("M9 C4 工位触发：边沿与延时从 JSON 读出、只在非缺省时写回（老方案文件逐字不变）；非法值拒绝") {
    StationDef def;
    QString strErr;
    REQUIRE(def.fromJson(QJsonDocument::fromJson(R"({"name": "工位1", "cameras": ["Cam1"],
        "trigger": {"mode": "Hardware", "timeoutMs": 300, "activation": "FallingEdge", "delayUs": 250},
        "flow": {"nodes": [], "edges": []}})").object(), &strErr));
    CHECK(def.strTriggerActivation == QStringLiteral("FallingEdge"));
    CHECK(def.nTriggerDelayUs == 250);
    const QJsonObject trig = def.toJson().value(QStringLiteral("trigger")).toObject();
    CHECK(trig.value(QStringLiteral("activation")).toString() == QStringLiteral("FallingEdge"));
    CHECK(trig.value(QStringLiteral("delayUs")).toInt() == 250);
    StationDef plain = stationOf(QStringLiteral("工位2"), QStringLiteral("Cam1"), TriggerMode::Continuous);
    CHECK(plain.strTriggerActivation == QStringLiteral("RisingEdge"));   // 缺键 = 上升沿
    CHECK(plain.nTriggerDelayUs == 0);
    const QJsonObject trigPlain = plain.toJson().value(QStringLiteral("trigger")).toObject();
    CHECK_FALSE(trigPlain.contains(QStringLiteral("activation")));        // 缺省值不写：老方案存盘后逐字不变
    CHECK_FALSE(trigPlain.contains(QStringLiteral("delayUs")));
    StationDef bad;
    CHECK_FALSE(bad.fromJson(QJsonDocument::fromJson(R"({"name": "工位3", "trigger": {"mode": "Hardware", "activation": "BothEdges"},
        "flow": {"nodes": [], "edges": []}})").object(), &strErr));
    CHECK(strErr.contains(QStringLiteral("边沿")));
    CHECK_FALSE(bad.fromJson(QJsonDocument::fromJson(R"({"name": "工位3", "trigger": {"mode": "Hardware", "delayUs": -5},
        "flow": {"nodes": [], "edges": []}})").object(), &strErr));
    CHECK(strErr.contains(QStringLiteral("延时")));
}

TEST_CASE("M9 C4 触发序列：硬触发带边沿、延时 > 0 时追加 TriggerDelay（排在触发源之后）；软触发也带延时；延时 0 不下发") {
    const auto vecHw = SolutionAssembler::triggerFeatureSequence(TriggerMode::Hardware, QStringLiteral("Line2"), QStringLiteral("FallingEdge"), 500);
    REQUIRE(indexOf(vecHw, QStringLiteral("TriggerActivation")) >= 0);
    CHECK(vecHw[indexOf(vecHw, QStringLiteral("TriggerActivation"))].second == QStringLiteral("FallingEdge"));
    REQUIRE(indexOf(vecHw, QStringLiteral("TriggerDelay")) >= 0);
    CHECK(vecHw[indexOf(vecHw, QStringLiteral("TriggerDelay"))].second == QStringLiteral("500"));
    CHECK(indexOf(vecHw, QStringLiteral("TriggerDelay")) > indexOf(vecHw, QStringLiteral("TriggerSource")));   // 触发打开之后才写得进
    const auto vecSw = SolutionAssembler::triggerFeatureSequence(TriggerMode::Software, QStringLiteral("Line0"), QStringLiteral("RisingEdge"), 100);
    CHECK(indexOf(vecSw, QStringLiteral("TriggerDelay")) >= 0);
    CHECK(indexOf(vecSw, QStringLiteral("TriggerActivation")) < 0);        // 软触发没有边沿
    const auto vecNoDelay = SolutionAssembler::triggerFeatureSequence(TriggerMode::Hardware, QStringLiteral("Line0"));
    CHECK(indexOf(vecNoDelay, QStringLiteral("TriggerDelay")) < 0);
    CHECK(vecNoDelay[indexOf(vecNoDelay, QStringLiteral("TriggerActivation"))].second == QStringLiteral("RisingEdge"));
    const auto vecCont = SolutionAssembler::triggerFeatureSequence(TriggerMode::Continuous, QStringLiteral("Line0"), QStringLiteral("FallingEdge"), 500);
    CHECK(vecCont.size() == 1);                                            // 连续模式只关触发
    CHECK(SolutionAssembler::isTriggerFeature(QStringLiteral("TriggerDelay")));   // 延时归工位触发配置，不许当相机参数直写
}

TEST_CASE("M9 C4 方案写回相机参数与触发线：写进 cameras 段、置脏；值没变不置脏；没有的相机拒绝") {
    Solution solution = Solution::makeEmpty(QStringLiteral("写回"));
    QJsonObject cam;
    cam.insert(QStringLiteral("brand"), QStringLiteral("Hik"));
    QJsonObject feats;
    feats.insert(QStringLiteral("ExposureTime"), 8000);
    cam.insert(QStringLiteral("features"), feats);
    solution.cameras.insert(QStringLiteral("Cam1"), cam);
    QString strErr;
    solution.clearDirty();
    REQUIRE_MESSAGE(solution.setCameraFeature(QStringLiteral("Cam1"), QStringLiteral("ExposureTime"), QStringLiteral("8000"), &strErr), strErr.toStdString());
    CHECK_FALSE(solution.isDirty());                                       // 数值 8000 与文本 "8000" 是同一个值：没变
    REQUIRE_MESSAGE(solution.setCameraFeature(QStringLiteral("Cam1"), QStringLiteral("ExposureTime"), QStringLiteral("12000"), &strErr), strErr.toStdString());
    CHECK(solution.isDirty());
    const QJsonObject featsNow = solution.cameras.value(QStringLiteral("Cam1")).toObject().value(QStringLiteral("features")).toObject();
    CHECK(featsNow.value(QStringLiteral("ExposureTime")).toVariant().toString() == QStringLiteral("12000"));
    REQUIRE_MESSAGE(solution.setCameraFeature(QStringLiteral("Cam1"), QStringLiteral("Gain"), QStringLiteral("2.5"), &strErr), strErr.toStdString());   // 新键
    REQUIRE_MESSAGE(solution.setCameraTriggerLine(QStringLiteral("Cam1"), QStringLiteral("Line2"), &strErr), strErr.toStdString());
    CHECK(solution.cameras.value(QStringLiteral("Cam1")).toObject().value(QStringLiteral("triggerLine")).toString() == QStringLiteral("Line2"));
    strErr.clear();
    CHECK_FALSE(solution.setCameraFeature(QStringLiteral("NoCam"), QStringLiteral("Gain"), QStringLiteral("1"), &strErr));
    CHECK(strErr.contains(QStringLiteral("NoCam")));
}

TEST_CASE("M9 C4 方案写回工位触发与绑定相机：置脏、往返不丢；非法值拒绝且方案不变") {
    Solution solution = Solution::makeEmpty(QStringLiteral("写回"));
    solution.stations.push_back(stationOf(QStringLiteral("工位1"), QStringLiteral("Cam1"), TriggerMode::Continuous));
    solution.clearDirty();
    QString strErr;
    REQUIRE_MESSAGE(solution.setStationTrigger(QStringLiteral("工位1"), TriggerMode::Hardware, 800, QStringLiteral("FallingEdge"), 300, &strErr), strErr.toStdString());
    CHECK(solution.isDirty());
    const StationDef* pDef = solution.station(QStringLiteral("工位1"));
    REQUIRE(pDef != nullptr);
    CHECK(pDef->trigger == TriggerMode::Hardware);
    CHECK(pDef->nTriggerTimeoutMs == 800);
    CHECK(pDef->strTriggerActivation == QStringLiteral("FallingEdge"));
    CHECK(pDef->nTriggerDelayUs == 300);
    strErr.clear();
    CHECK_FALSE(solution.setStationTrigger(QStringLiteral("工位1"), TriggerMode::Hardware, 800, QStringLiteral("Both"), 0, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK(solution.station(QStringLiteral("工位1"))->strTriggerActivation == QStringLiteral("FallingEdge"));   // 拒绝时不动
    strErr.clear();
    CHECK_FALSE(solution.setStationTrigger(QStringLiteral("工位1"), TriggerMode::Hardware, 800, QStringLiteral("RisingEdge"), -1, &strErr));
    REQUIRE_MESSAGE(solution.setStationCameras(QStringLiteral("工位1"), QStringList{QStringLiteral("Cam2")}, &strErr), strErr.toStdString());
    CHECK(solution.station(QStringLiteral("工位1"))->lstCameras == QStringList{QStringLiteral("Cam2")});
    strErr.clear();
    CHECK_FALSE(solution.setStationCameras(QStringLiteral("工位1"), QStringList{QStringLiteral("Cam2"), QStringLiteral("Cam2")}, &strErr));   // 重复
    CHECK_FALSE(solution.setStationCameras(QStringLiteral("工位1"), QStringList{QString()}, &strErr));                                        // 空名
    CHECK_FALSE(solution.setStationCameras(QStringLiteral("没有这个工位"), QStringList{QStringLiteral("Cam1")}, &strErr));
}

TEST_CASE("M9 C4 绑定校验：文件来源硬触发、共用相机触发模式不一致、共用相机边沿 / 延时不一致、通信触发都报；合法的返回空") {
    Solution ok = Solution::makeEmpty(QStringLiteral("合法"));
    ok.stations.push_back(stationOf(QStringLiteral("工位1"), QStringLiteral("Cam1"), TriggerMode::Hardware));
    ok.stations.push_back(stationOf(QStringLiteral("工位2"), QStringLiteral("Cam1"), TriggerMode::Hardware));
    CHECK(ok.bindingProblem().isEmpty());
    Solution fileHw = Solution::makeEmpty(QStringLiteral("文件硬触发"));
    fileHw.stations.push_back(fileStationOf(QStringLiteral("工位1"), TriggerMode::Hardware));
    CHECK(fileHw.bindingProblem().contains(QStringLiteral("工位1")));
    Solution mixed = Solution::makeEmpty(QStringLiteral("模式不一致"));
    mixed.stations.push_back(stationOf(QStringLiteral("连续工位"), QStringLiteral("Cam1"), TriggerMode::Continuous));
    mixed.stations.push_back(stationOf(QStringLiteral("软触发工位"), QStringLiteral("Cam1"), TriggerMode::Software));
    CHECK(mixed.bindingProblem().contains(QStringLiteral("Cam1")));
    Solution edge = Solution::makeEmpty(QStringLiteral("边沿不一致"));
    edge.stations.push_back(stationOf(QStringLiteral("工位1"), QStringLiteral("Cam1"), TriggerMode::Hardware));
    edge.stations.push_back(stationOf(QStringLiteral("工位2"), QStringLiteral("Cam1"), TriggerMode::Hardware));
    edge.stations[1].strTriggerActivation = QStringLiteral("FallingEdge");
    CHECK(edge.bindingProblem().contains(QStringLiteral("边沿")));
    Solution comm = Solution::makeEmpty(QStringLiteral("通信触发"));
    comm.stations.push_back(stationOf(QStringLiteral("工位1"), QStringLiteral("Cam1"), TriggerMode::Comm));
    CHECK_FALSE(comm.bindingProblem().isEmpty());
}

TEST_CASE("M9 C4b 方案加相机：写进 cameras 段、置脏；名字为空 / 被占用 / 品牌为空拒绝；空闲名避开 cameras 段与工位引用") {
    Solution solution = Solution::makeEmpty(QStringLiteral("加相机"));
    QJsonObject cam;
    cam.insert(QStringLiteral("brand"), QStringLiteral("Hik"));
    solution.cameras.insert(QStringLiteral("Cam1"), cam);
    solution.stations.push_back(stationOf(QStringLiteral("工位1"), QStringLiteral("Cam2"), TriggerMode::Continuous));   // Cam2 被工位引用着（隐式模拟相机）
    CHECK(solution.freeCameraName() == QStringLiteral("Cam3"));
    solution.clearDirty();
    QString strErr;
    REQUIRE_MESSAGE(solution.addCamera(QStringLiteral("Cam3"), QStringLiteral("Hik"), QStringLiteral("DA4634385"), &strErr), strErr.toStdString());
    CHECK(solution.isDirty());
    const QJsonObject added = solution.cameras.value(QStringLiteral("Cam3")).toObject();
    CHECK(added.value(QStringLiteral("brand")).toString() == QStringLiteral("Hik"));
    CHECK(added.value(QStringLiteral("serial")).toString() == QStringLiteral("DA4634385"));
    CHECK_FALSE(solution.addCamera(QStringLiteral("Cam1"), QStringLiteral("Hik"), QString(), &strErr));   // 已有
    CHECK_FALSE(solution.addCamera(QStringLiteral("Cam2"), QStringLiteral("Hik"), QString(), &strErr));   // 被工位引用着
    CHECK_FALSE(solution.addCamera(QString(), QStringLiteral("Hik"), QString(), &strErr));
    CHECK_FALSE(solution.addCamera(QStringLiteral("Cam9"), QString(), QString(), &strErr));
}
