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

// 20261029 ZJH 审核 A2-9：方案 JSON 的 trigger.timeoutMs 小于 1（0 / 负数）要拒绝并点名——与界面入口 Solution::setStationTrigger 同口径；
// 原来照收，软触发截止就是当下或已过，每件一次 pop(50) 落空就判超时（无帧 NG）。缺键仍是 500、1 ms 是下界照收
TEST_CASE("Audit A2-9 station JSON: trigger.timeoutMs below 1 is refused by name like setStationTrigger; a missing key is still 500") {
    QString strErr;   // 20261029 ZJH 拒的原因
    // 20261029 ZJH 这段测：0 与负数都拒，原因点名工位与键
    for (const char* szJson : {R"({"name": "工位9", "trigger": {"mode": "Software", "timeoutMs": 0}, "flow": {"nodes": [], "edges": []}})",
                               R"({"name": "工位9", "trigger": {"mode": "Software", "timeoutMs": -20}, "flow": {"nodes": [], "edges": []}})"}) {   // 20261029 ZJH 两种非法值逐个过
        StationDef bad;   // 20261029 ZJH 每次新造一个，免得上一次读到一半的字段干扰
        strErr.clear();   // 20261029 ZJH 清掉上一次的原因
        CHECK_FALSE(bad.fromJson(QJsonDocument::fromJson(szJson).object(), &strErr));   // 20261029 ZJH 非法值要拒（原来照收）
        CHECK(strErr.contains(QStringLiteral("工位9")));       // 20261029 ZJH 原因点名工位
        CHECK(strErr.contains(QStringLiteral("timeoutMs")));   // 20261029 ZJH 原因点名键
    }
    // 20261029 ZJH 这段测：缺键 = 500（老方案语义不变）、1 ms 是下界照收
    StationDef plain;   // 20261029 ZJH 缺键的工位
    REQUIRE(plain.fromJson(QJsonDocument::fromJson(R"({"name": "工位9", "trigger": {"mode": "Software"}, "flow": {"nodes": [], "edges": []}})").object(), &strErr));   // 20261029 ZJH 缺键照收
    CHECK(plain.nTriggerTimeoutMs == 500);   // 20261029 ZJH 缺省 500 ms
    StationDef edge;   // 20261029 ZJH 下界的工位
    REQUIRE(edge.fromJson(QJsonDocument::fromJson(R"({"name": "工位9", "trigger": {"mode": "Software", "timeoutMs": 1}, "flow": {"nodes": [], "edges": []}})").object(), &strErr));   // 20261029 ZJH 1 ms 照收
    CHECK(edge.nTriggerTimeoutMs == 1);   // 20261029 ZJH 原样读出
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

namespace {
// 20260929 ZJH M9 C6b：解析一段工位 JSON（流程只有一个模板节点），失败把原因带出来
bool parseStation(const char* szJson, StationDef* pDef, QString* pErr) {
    return pDef->fromJson(QJsonDocument::fromJson(QByteArray(szJson)).object(), pErr);
}
}

TEST_CASE("M9 C6b 工位 IO 触发：JSON 读写（ioDevice / ioLine / ioEdge）、帧的触发来源同软触发、非法拒绝；不是 IO 触发的工位存盘不多键") {
    StationDef def;
    QString strErr;
    REQUIRE_MESSAGE(parseStation(R"({"name": "工位1", "cameras": ["Cam1"],
        "trigger": {"mode": "Io", "timeoutMs": 300, "ioDevice": "IO1", "ioLine": 2, "ioEdge": "FallingEdge"},
        "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}})", &def, &strErr), strErr.toStdString());
    CHECK(def.trigger == TriggerMode::Io);
    CHECK(def.strIoDevice == QStringLiteral("IO1"));
    CHECK(def.nIoLine == 2);
    CHECK(def.strIoEdge == QStringLiteral("FallingEdge"));
    CHECK(QString::fromLatin1(triggerModeName(TriggerMode::Io)) == QStringLiteral("Io"));
    CHECK(triggerSourceOf(TriggerMode::Io) == quartz::abi::TriggerSource::Software);   // 相机侧就是软触发：不改算子插件接口
    const QJsonObject trig = def.toJson().value(QStringLiteral("trigger")).toObject();
    CHECK(trig.value(QStringLiteral("mode")).toString() == QStringLiteral("Io"));
    CHECK(trig.value(QStringLiteral("ioDevice")).toString() == QStringLiteral("IO1"));
    CHECK(trig.value(QStringLiteral("ioLine")).toInt(-1) == 2);
    CHECK(trig.value(QStringLiteral("ioEdge")).toString() == QStringLiteral("FallingEdge"));
    StationDef bad;
    CHECK_FALSE(parseStation(R"({"name": "工位1", "trigger": {"mode": "Io"}, "flow": {"nodes": [], "edges": []}})", &bad, &strErr));
    CHECK(strErr.contains(QStringLiteral("IO")));
    CHECK_FALSE(parseStation(R"({"name": "工位1", "trigger": {"mode": "Io", "ioDevice": "IO1", "ioLine": -1}, "flow": {"nodes": [], "edges": []}})", &bad, &strErr));
    CHECK_FALSE(parseStation(R"({"name": "工位1", "trigger": {"mode": "Io", "ioDevice": "IO1", "ioEdge": "Both"}, "flow": {"nodes": [], "edges": []}})", &bad, &strErr));
    StationDef plain;
    REQUIRE(parseStation(R"({"name": "工位2", "trigger": {"mode": "Software"}, "flow": {"nodes": [], "edges": []}})", &plain, &strErr));
    const QJsonObject o = plain.toJson();
    const QJsonObject trig2 = o.value(QStringLiteral("trigger")).toObject();
    CHECK_FALSE(trig2.contains(QStringLiteral("ioDevice")));
    CHECK_FALSE(trig2.contains(QStringLiteral("ioLine")));
    CHECK_FALSE(trig2.contains(QStringLiteral("ioEdge")));
    CHECK_FALSE(o.contains(QStringLiteral("outputs")));
}

TEST_CASE("M9 C6b 工位结果信号：outputs 读写（device / okLine / ngLine / pulseMs）、非法拒绝、不进 extra") {
    StationDef def;
    QString strErr;
    REQUIRE_MESSAGE(parseStation(R"({"name": "工位1", "trigger": {"mode": "Software"},
        "outputs": {"device": "IO1", "okLine": 3, "ngLine": 4, "pulseMs": 80},
        "flow": {"nodes": [], "edges": []}})", &def, &strErr), strErr.toStdString());
    CHECK(def.strOutputDevice == QStringLiteral("IO1"));
    CHECK(def.nOkLine == 3);
    CHECK(def.nNgLine == 4);
    CHECK(def.nOutputPulseMs == 80);
    CHECK_FALSE(def.extra.contains(QStringLiteral("outputs")));   // 认识的键不许再躺进 extra（存盘会写两遍）
    const QJsonObject outs = def.toJson().value(QStringLiteral("outputs")).toObject();
    CHECK(outs.value(QStringLiteral("device")).toString() == QStringLiteral("IO1"));
    CHECK(outs.value(QStringLiteral("okLine")).toInt(-9) == 3);
    CHECK(outs.value(QStringLiteral("ngLine")).toInt(-9) == 4);
    CHECK(outs.value(QStringLiteral("pulseMs")).toInt(-9) == 80);
    StationDef bad;
    CHECK_FALSE(parseStation(R"({"name": "工位1", "outputs": {"device": "IO1", "okLine": 3, "pulseMs": 0}, "flow": {"nodes": [], "edges": []}})", &bad, &strErr));
    CHECK_FALSE(parseStation(R"({"name": "工位1", "outputs": {"device": "IO1", "okLine": -2}, "flow": {"nodes": [], "edges": []}})", &bad, &strErr));
    CHECK_FALSE(parseStation(R"({"name": "工位1", "outputs": {"device": "IO1"}, "flow": {"nodes": [], "edges": []}})", &bad, &strErr));
    CHECK(strErr.contains(QStringLiteral("至少")));
}

TEST_CASE("M9 C6b 方案 io 段：原样读写、列出设备名；空段不写（老方案存盘逐字不变）") {
    Solution sol;
    QString strErr;
    REQUIRE(sol.fromJson(QJsonDocument::fromJson(R"({"name": "s", "stations": [],
        "io": {"devices": {"IO1": {"brand": "Fake", "device": "sim"}, "L1": {"brand": "Fake", "device": "sim"}}, "tower": {"device": "IO1", "green": 5}}})").object(), &strErr));
    CHECK(sol.ioDeviceNames() == QStringList{QStringLiteral("IO1"), QStringLiteral("L1")});
    CHECK_FALSE(sol.extra.contains(QStringLiteral("io")));
    CHECK(sol.toJson().value(QStringLiteral("io")).toObject().value(QStringLiteral("tower")).toObject().value(QStringLiteral("green")).toInt(-1) == 5);
    Solution empty;
    REQUIRE(empty.fromJson(QJsonDocument::fromJson(R"({"name": "s", "stations": []})").object(), &strErr));
    CHECK(empty.ioDeviceNames().isEmpty());
    CHECK_FALSE(empty.toJson().contains(QStringLiteral("io")));
}

TEST_CASE("M9 C6b 绑定校验：IO 触发、结果信号、塔灯指到方案里没有的 IO 设备都拒绝并点名；都在就过") {
    Solution sol;
    QString strErr;
    REQUIRE(sol.fromJson(QJsonDocument::fromJson(R"({"name": "s",
        "io": {"devices": {"IO1": {"brand": "Fake", "device": "sim"}}},
        "stations": [{"name": "工位1", "cameras": ["Cam1"], "trigger": {"mode": "Io", "ioDevice": "IO1", "ioLine": 0},
                      "outputs": {"device": "IO1", "okLine": 3, "ngLine": 4},
                      "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}}]})").object(), &strErr));
    CHECK(sol.bindingProblem().isEmpty());
    Solution s2 = sol;
    s2.stations[0].strIoDevice = QStringLiteral("IO9");
    CHECK(s2.bindingProblem().contains(QStringLiteral("IO9")));
    Solution s3 = sol;
    s3.stations[0].strOutputDevice = QStringLiteral("IO8");
    CHECK(s3.bindingProblem().contains(QStringLiteral("IO8")));
    Solution s4 = sol;
    QJsonObject tower;
    tower.insert(QStringLiteral("device"), QStringLiteral("IO7"));
    s4.io.insert(QStringLiteral("tower"), tower);
    CHECK(s4.bindingProblem().contains(QStringLiteral("IO7")));
}

TEST_CASE("M9 C6c 工位多帧采集：capture.steps 读写（相机参数、光源「设备:通道」）、非法拒绝；没配就不写这个键") {
    StationDef def;
    QString strErr;
    REQUIRE_MESSAGE(parseStation(R"({"name": "工位1", "cameras": ["Cam1"], "trigger": {"mode": "Software"},
        "capture": {"steps": [{"features": {"ExposureTime": 2000}, "lights": {"IO1:0": 100}},
                              {"features": {"ExposureTime": 5000, "Gain": "1.5"}, "lights": {"IO1:0": 500, "IO1:1": 0}},
                              {"lights": {"IO1:0": 1000}}]},
        "flow": {"nodes": [], "edges": []}})", &def, &strErr), strErr.toStdString());
    REQUIRE(def.vecCaptureSteps.size() == 3);
    CHECK(def.vecCaptureSteps[0].mapFeatures.value(QStringLiteral("ExposureTime")) == QStringLiteral("2000"));
    CHECK(def.vecCaptureSteps[1].mapFeatures.value(QStringLiteral("Gain")) == QStringLiteral("1.5"));
    CHECK(def.vecCaptureSteps[1].mapLights.value(QStringLiteral("IO1:1"), -1) == 0);
    CHECK(def.vecCaptureSteps[2].mapFeatures.isEmpty());
    CHECK(def.vecCaptureSteps[2].mapLights.value(QStringLiteral("IO1:0")) == 1000);
    CHECK_FALSE(def.extra.contains(QStringLiteral("capture")));
    StationDef back;
    REQUIRE(back.fromJson(def.toJson(), &strErr));   // 往返
    REQUIRE(back.vecCaptureSteps.size() == 3);
    CHECK(back.vecCaptureSteps[1].mapLights.value(QStringLiteral("IO1:0")) == 500);
    CHECK(back.vecCaptureSteps[0].mapFeatures.value(QStringLiteral("ExposureTime")) == QStringLiteral("2000"));
    StationDef bad;
    CHECK_FALSE(parseStation(R"({"name": "工位1", "capture": {"steps": []}, "flow": {"nodes": [], "edges": []}})", &bad, &strErr));
    CHECK_FALSE(parseStation(R"({"name": "工位1", "capture": {"steps": [{"features": {"Width": 1024}}]}, "flow": {"nodes": [], "edges": []}})", &bad, &strErr));
    CHECK(strErr.contains(QStringLiteral("Width")));
    CHECK_FALSE(parseStation(R"({"name": "工位1", "capture": {"steps": [{"features": {"TriggerMode": "On"}}]}, "flow": {"nodes": [], "edges": []}})", &bad, &strErr));
    CHECK_FALSE(parseStation(R"({"name": "工位1", "capture": {"steps": [{"lights": {"IO1": 100}}]}, "flow": {"nodes": [], "edges": []}})", &bad, &strErr));
    CHECK_FALSE(parseStation(R"({"name": "工位1", "capture": {"steps": [{"lights": {"IO1:0": 1001}}]}, "flow": {"nodes": [], "edges": []}})", &bad, &strErr));
    StationDef plain;
    REQUIRE(parseStation(R"({"name": "工位2", "flow": {"nodes": [], "edges": []}})", &plain, &strErr));
    CHECK(plain.vecCaptureSteps.isEmpty());
    CHECK_FALSE(plain.toJson().contains(QStringLiteral("capture")));
    // 同一个对象重新解析一份没配采集的：上一份的步骤不能残留（界面改完回写会走这条路）
    REQUIRE(parseStation(R"({"name": "工位1", "flow": {"nodes": [], "edges": []}})", &def, &strErr));
    CHECK(def.vecCaptureSteps.isEmpty());
}

TEST_CASE("M9 C6c 绑定校验：多帧采集只许外部触发的相机来源工位、相机不许共用、光源设备要在方案里") {
    Solution sol;
    QString strErr;
    REQUIRE(sol.fromJson(QJsonDocument::fromJson(R"({"name": "s",
        "io": {"devices": {"IO1": {"brand": "Fake", "device": "sim"}}},
        "stations": [{"name": "工位1", "cameras": ["Cam1"], "trigger": {"mode": "Software"},
                      "capture": {"steps": [{"lights": {"IO1:0": 100}}, {"lights": {"IO1:0": 900}}]},
                      "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}},
                     {"name": "工位2", "cameras": ["Cam2"], "trigger": {"mode": "Continuous"},
                      "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}}]})").object(), &strErr));
    CHECK(sol.bindingProblem().isEmpty());
    Solution s2 = sol;
    s2.stations[0].trigger = TriggerMode::Continuous;
    CHECK(s2.bindingProblem().contains(QStringLiteral("多帧采集")));
    Solution s3 = sol;
    s3.stations[1].lstCameras = QStringList{QStringLiteral("Cam1")};   // 工位2 也用 Cam1
    s3.stations[1].trigger = TriggerMode::Software;                     // 触发一致，排除别的判据
    CHECK(s3.bindingProblem().contains(QStringLiteral("工位2")));
    Solution s4 = sol;
    REQUIRE(s4.stations[0].vecCaptureSteps.size() == 2);   // 先判长度再取下标：Debug 版 Qt 容器越界弹模态框、测试静默挂住
    s4.stations[0].vecCaptureSteps[1].mapLights.insert(QStringLiteral("L9:0"), 5);
    CHECK(s4.bindingProblem().contains(QStringLiteral("L9")));
    // 文件来源的工位配了采集：没有相机可逐帧改参
    Solution s5;
    REQUIRE_MESSAGE(s5.fromJson(QJsonDocument::fromJson(R"({"name": "s",
        "stations": [{"name": "工位1", "trigger": {"mode": "Software"},
                      "capture": {"steps": [{"features": {"ExposureTime": 2000}}]},
                      "flow": {"nodes": [{"name": "图像源", "type": "ImageSource", "params": {"source": "file", "imageFile": "a.bmp"}}], "edges": []}}]})").object(), &strErr),
        strErr.toStdString());
    CHECK(s5.bindingProblem().contains(QStringLiteral("不能多帧采集")));
}

TEST_CASE("M9 C6d 方案写回：工位 IO 触发（设备 / 输入线 / 沿）与结果输出（设备 / OK、NG 线 / 脉冲）置脏；非法拒绝不动；没变不置脏；撤掉结果信号不写键") {
    Solution solution = Solution::makeEmpty(QStringLiteral("写回"));
    solution.stations.push_back(stationOf(QStringLiteral("工位1"), QStringLiteral("Cam1"), TriggerMode::Software));
    solution.clearDirty();
    QString strErr;
    REQUIRE_MESSAGE(solution.setStationIoTrigger(QStringLiteral("工位1"), QStringLiteral("IO1"), 3, QStringLiteral("FallingEdge"), &strErr), strErr.toStdString());
    CHECK(solution.isDirty());
    const StationDef* pDef = solution.station(QStringLiteral("工位1"));
    REQUIRE(pDef != nullptr);
    CHECK(pDef->strIoDevice == QStringLiteral("IO1"));
    CHECK(pDef->nIoLine == 3);
    CHECK(pDef->strIoEdge == QStringLiteral("FallingEdge"));
    solution.clearDirty();
    REQUIRE(solution.setStationIoTrigger(QStringLiteral("工位1"), QStringLiteral("IO1"), 3, QStringLiteral("FallingEdge"), &strErr));   // 没变
    CHECK_FALSE(solution.isDirty());
    CHECK_FALSE(solution.setStationIoTrigger(QStringLiteral("工位1"), QStringLiteral("IO1"), -1, QStringLiteral("RisingEdge"), &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(solution.setStationIoTrigger(QStringLiteral("工位1"), QStringLiteral("IO1"), 0, QStringLiteral("Both"), &strErr));
    CHECK_FALSE(solution.setStationIoTrigger(QStringLiteral("没有这个工位"), QStringLiteral("IO1"), 0, QStringLiteral("RisingEdge"), &strErr));
    CHECK(solution.station(QStringLiteral("工位1"))->nIoLine == 3);   // 拒绝时不动
    CHECK_FALSE(solution.isDirty());
    REQUIRE_MESSAGE(solution.setStationOutputs(QStringLiteral("工位1"), QStringLiteral("IO2"), 4, 5, 80, &strErr), strErr.toStdString());
    CHECK(solution.isDirty());
    pDef = solution.station(QStringLiteral("工位1"));
    CHECK(pDef->strOutputDevice == QStringLiteral("IO2"));
    CHECK(pDef->nOkLine == 4);
    CHECK(pDef->nNgLine == 5);
    CHECK(pDef->nOutputPulseMs == 80);
    solution.clearDirty();
    REQUIRE(solution.setStationOutputs(QStringLiteral("工位1"), QStringLiteral("IO2"), 4, 5, 80, &strErr));   // 没变
    CHECK_FALSE(solution.isDirty());
    CHECK_FALSE(solution.setStationOutputs(QStringLiteral("工位1"), QStringLiteral("IO2"), 4, 5, 0, &strErr));    // 脉冲 0
    CHECK_FALSE(solution.setStationOutputs(QStringLiteral("工位1"), QStringLiteral("IO2"), -2, 5, 50, &strErr));   // OK 线 < -1
    CHECK_FALSE(solution.setStationOutputs(QStringLiteral("工位1"), QStringLiteral("IO2"), 4, -2, 50, &strErr));   // NG 线 < -1
    CHECK_FALSE(solution.setStationOutputs(QStringLiteral("没有这个工位"), QStringLiteral("IO2"), 4, 5, 50, &strErr));
    CHECK(solution.station(QStringLiteral("工位1"))->nOutputPulseMs == 80);
    CHECK(solution.station(QStringLiteral("工位1"))->nOkLine == 4);
    CHECK_FALSE(solution.isDirty());
    REQUIRE(solution.setStationOutputs(QStringLiteral("工位1"), QString(), -1, -1, 50, &strErr));   // 撤掉结果信号
    CHECK(solution.isDirty());
    CHECK(solution.station(QStringLiteral("工位1"))->strOutputDevice.isEmpty());
    CHECK_FALSE(solution.station(QStringLiteral("工位1"))->toJson().contains(QStringLiteral("outputs")));
}

// 20261013 ZJH Q10a-T4（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §2、裁定 Q10a-R2）：硬触发同步工位的 JSON——
// syncDevice / syncLine / syncPulseMs 只在这个模式读写；帧的触发来源是硬件；等触发（同软触发）；非法拒绝；别的模式存盘不多键
TEST_CASE("Q10a-T4 hardware-sync station JSON: sync keys read and written only in this mode, frames are hardware-triggered, the station waits for a trigger; bad values rejected") {
    StationDef def;
    QString strErr;
    REQUIRE_MESSAGE(parseStation(R"({"name": "工位1", "cameras": ["Cam1"],
        "trigger": {"mode": "HardwareSync", "timeoutMs": 300, "syncDevice": "IO1", "syncLine": 2, "syncPulseMs": 8},
        "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}})", &def, &strErr), strErr.toStdString());
    CHECK(def.trigger == TriggerMode::HwSync);
    CHECK(def.strSyncDevice == QStringLiteral("IO1"));
    CHECK(def.nSyncLine == 2);
    CHECK(def.nSyncPulseMs == 8);
    CHECK(QString::fromLatin1(triggerModeName(TriggerMode::HwSync)) == QStringLiteral("HardwareSync"));
    CHECK(triggerSourceOf(TriggerMode::HwSync) == quartz::abi::TriggerSource::Hardware);
    CHECK(waitsForTrigger(TriggerMode::HwSync));
    const QJsonObject trig = def.toJson().value(QStringLiteral("trigger")).toObject();
    CHECK(trig.value(QStringLiteral("mode")).toString() == QStringLiteral("HardwareSync"));
    CHECK(trig.value(QStringLiteral("syncDevice")).toString() == QStringLiteral("IO1"));
    CHECK(trig.value(QStringLiteral("syncLine")).toInt(-1) == 2);
    CHECK(trig.value(QStringLiteral("syncPulseMs")).toInt(-1) == 8);
    StationDef bad;
    CHECK_FALSE(parseStation(R"({"name": "工位1", "trigger": {"mode": "HardwareSync"}, "flow": {"nodes": [], "edges": []}})", &bad, &strErr));
    CHECK(strErr.contains(QStringLiteral("syncDevice")));
    CHECK_FALSE(parseStation(R"({"name": "工位1", "trigger": {"mode": "HardwareSync", "syncDevice": "IO1", "syncLine": -1}, "flow": {"nodes": [], "edges": []}})", &bad, &strErr));
    CHECK_FALSE(parseStation(R"({"name": "工位1", "trigger": {"mode": "HardwareSync", "syncDevice": "IO1", "syncPulseMs": 0}, "flow": {"nodes": [], "edges": []}})", &bad, &strErr));
    CHECK_FALSE(parseStation(R"({"name": "工位1", "trigger": {"mode": "HardwareSync", "syncDevice": "IO1", "syncPulseMs": 1001}, "flow": {"nodes": [], "edges": []}})", &bad, &strErr));
    StationDef plain;
    REQUIRE(parseStation(R"({"name": "工位2", "trigger": {"mode": "Software"}, "flow": {"nodes": [], "edges": []}})", &plain, &strErr));
    const QJsonObject trig2 = plain.toJson().value(QStringLiteral("trigger")).toObject();
    CHECK_FALSE(trig2.contains(QStringLiteral("syncDevice")));
    CHECK_FALSE(trig2.contains(QStringLiteral("syncLine")));
    CHECK_FALSE(trig2.contains(QStringLiteral("syncPulseMs")));
}

// 20261014 ZJH Q10a 评审 B-I8 / B-I9：绑定校验与装配同口径——文件来源的硬触发同步工位照收（装配按节拍器出帧）；
// 两个硬触发同步工位共用一台相机、边沿不同要拒（相机只有一份触发边沿）
TEST_CASE("Q10a review binding check: a file-source hardware-sync station is accepted; two hardware-sync stations sharing a camera must agree on the edge") {
    Solution sol;
    QString strErr;
    REQUIRE_MESSAGE(sol.fromJson(QJsonDocument::fromJson(R"({"name": "同步", "cameras": {"Cam1": {"brand": "Fake"}},
        "io": {"devices": {"IO1": {"brand": "Fake", "device": "sim"}}},
        "stations": [
          {"name": "位置1", "cameras": ["Cam1"], "trigger": {"mode": "HardwareSync", "syncDevice": "IO1", "syncLine": 1, "activation": "RisingEdge"},
           "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}},
          {"name": "记录1", "cameras": ["Cam1"], "trigger": {"mode": "HardwareSync", "syncDevice": "IO1", "syncLine": 1, "activation": "RisingEdge"},
           "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}},
          {"name": "离线", "cameras": [], "trigger": {"mode": "HardwareSync", "syncDevice": "IO1", "syncLine": 1},
           "flow": {"nodes": [{"name": "图", "type": "ImageSource", "params": {"source": "folder", "folder": "C:/nowhere"}},
                              {"name": "模板", "type": "Template", "params": {}}], "edges": []}}]})").object(), &strErr), strErr.toStdString());
    CHECK_MESSAGE(sol.bindingProblem().isEmpty(), sol.bindingProblem().toStdString());   // 20261014 ZJH 文件来源的「离线」照收
    sol.stations[1].strTriggerActivation = QStringLiteral("FallingEdge");   // 20261014 ZJH 记录工位改成下降沿：与位置工位冲突
    CHECK(sol.bindingProblem().contains(QStringLiteral("Cam1")));
}

// 20261025 ZJH P2-b3：撤销即时相机参数——方案里的原值原样放回（数还是数），原来没设的删掉（删空不留 features 段），没变不置脏
TEST_CASE("P2-b3 restoreCameraFeature: puts back the original JSON value, removes a key that was not set (no empty features left), no-op when equal") {
    Solution s = Solution::makeEmpty(QStringLiteral("dev"));
    s.cameras.insert(QStringLiteral("C1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Sim")}, {QStringLiteral("features"), QJsonObject{{QStringLiteral("ExposureTime"), 8000}}}});
    s.cameras.insert(QStringLiteral("C2"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Sim")}});
    const QJsonObject oBefore = s.toJson();
    QString strErr;
    REQUIRE(s.setCameraFeature(QStringLiteral("C1"), QStringLiteral("ExposureTime"), QStringLiteral("9000"), &strErr));
    REQUIRE(s.setCameraFeature(QStringLiteral("C2"), QStringLiteral("Gain"), QStringLiteral("3"), &strErr));
    s.clearDirty();
    REQUIRE(s.restoreCameraFeature(QStringLiteral("C1"), QStringLiteral("ExposureTime"), QJsonValue(8000), &strErr));
    REQUIRE(s.restoreCameraFeature(QStringLiteral("C2"), QStringLiteral("Gain"), QJsonValue(QJsonValue::Undefined), &strErr));
    CHECK(s.isDirty());
    CHECK(s.toJson() == oBefore);   // 20261025 ZJH 逐字节回到改之前（8000 是数、C2 没有 features 段）
    s.clearDirty();
    REQUIRE(s.restoreCameraFeature(QStringLiteral("C1"), QStringLiteral("ExposureTime"), QJsonValue(8000), &strErr));
    CHECK_FALSE(s.isDirty());       // 20261025 ZJH 一样：不置脏
    CHECK_FALSE(s.restoreCameraFeature(QStringLiteral("C9"), QStringLiteral("Gain"), QJsonValue(1), &strErr));
}
