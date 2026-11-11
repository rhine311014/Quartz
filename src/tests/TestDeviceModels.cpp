// 20260929 ZJH M9 C4b（设备窗口的两块纯逻辑，先红后绿）：参数表模型、工位绑定模型；另验结构 / 触发参数判断（挪到相机模块后）
#include "CameraSpec.h"
#include "DeviceFeatureModel.h"
#include "StationBindingModel.h"
#include "StationFrameSource.h"   // 20261004 ZJH 加入即绑定：绑到文件来源工位后核对来源确实成了相机
#include <doctest/doctest.h>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

using namespace quartz::vision;
using namespace quartz::ui;

namespace {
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
StationDef fileStationOf(const QString& strName) {
    StationDef def;
    QString strErr;
    REQUIRE(def.fromJson(QJsonDocument::fromJson(R"({"name": "x", "cameras": ["Sim1"], "trigger": {"mode": "Continuous"},
        "flow": {"nodes": [{"name": "图像源", "type": "ImageSource", "params": {"source": "file", "imageFile": "a.png"}}], "edges": []}})").object(), &strErr));
    def.strName = strName;
    return def;
}
FeatureInfo intInfo(double dMin, double dMax, double dInc, const QString& strValue) {
    FeatureInfo fi;
    fi.strType = QStringLiteral("int");
    fi.bHasRange = true;
    fi.dMin = dMin; fi.dMax = dMax; fi.dInc = dInc;
    fi.strValue = strValue;
    fi.strAccess = QStringLiteral("rw");
    return fi;
}
}

TEST_CASE("M9 C4b 参数分类挪到相机模块：结构参数与触发参数") {
    CHECK(isStructuralFeature(QStringLiteral("PixelFormat")));
    CHECK(isStructuralFeature(QStringLiteral("OffsetY")));
    CHECK_FALSE(isStructuralFeature(QStringLiteral("ExposureTime")));
    CHECK(isTriggerFeature(QStringLiteral("TriggerDelay")));
    CHECK_FALSE(isTriggerFeature(QStringLiteral("Gain")));
}

TEST_CASE("M9 C4b 参数清单：曝光打头、有像素格式与宽高偏移、不列触发参数、名字不重复") {
    const QVector<DeviceFeatureItem> vec = deviceFeatureCatalog();
    REQUIRE_FALSE(vec.isEmpty());
    CHECK(vec.front().strKey == QStringLiteral("ExposureTime"));
    QSet<QString> setKeys;
    for (const DeviceFeatureItem& it : vec) {
        CHECK_FALSE(it.strLabel.isEmpty());
        CHECK_FALSE(isTriggerFeature(it.strKey));
        setKeys.insert(it.strKey);
    }
    CHECK(setKeys.size() == vec.size());
    for (const char* sz : {"PixelFormat", "Width", "Height", "OffsetX", "OffsetY", "Gain"}) CHECK(setKeys.contains(QString::fromLatin1(sz)));
}

TEST_CASE("M9 C4b 改动分组：即时参数与结构参数分开；与方案值、相机当前值都相同的不进（数按数比）") {
    QVector<DeviceFeatureRow> rows(3);
    rows[0].strKey = QStringLiteral("ExposureTime"); rows[0].strPlanValue = QStringLiteral("8000");
    rows[0].bHasInfo = true; rows[0].info.strValue = QStringLiteral("8000");
    rows[1].strKey = QStringLiteral("Width"); rows[1].strPlanValue = QStringLiteral("4024"); rows[1].bStructural = true;
    rows[1].bHasInfo = true; rows[1].info.strValue = QStringLiteral("4024");
    rows[2].strKey = QStringLiteral("Gain"); rows[2].strPlanValue = QStringLiteral("2");
    rows[2].bHasInfo = true; rows[2].info.strValue = QStringLiteral("2");
    QMap<QString, QString> mapEdited;
    mapEdited.insert(QStringLiteral("ExposureTime"), QStringLiteral("12000"));
    mapEdited.insert(QStringLiteral("Width"), QStringLiteral("2048"));
    mapEdited.insert(QStringLiteral("Gain"), QStringLiteral("2.0"));      // 与 "2" 是同一个数：没改
    const FeatureEdits ed = splitEdits(rows, mapEdited);
    REQUIRE(ed.vecLive.size() == 1);
    CHECK(ed.vecLive[0].first == QStringLiteral("ExposureTime"));
    CHECK(ed.vecLive[0].second == QStringLiteral("12000"));
    REQUIRE(ed.vecStructural.size() == 1);
    CHECK(ed.vecStructural[0].first == QStringLiteral("Width"));
    rows[2].info.strValue = QStringLiteral("5");                           // 相机当前值与方案不一致：填回方案值也算改（要把相机拉回来）
    const FeatureEdits ed2 = splitEdits(rows, mapEdited);
    CHECK(ed2.vecLive.size() == 2);
}

TEST_CASE("M9 C4b 输入吸附：整数钳范围并按步长取整、浮点钳范围、枚举必须是其中一项、布尔规范化、非数拒绝") {
    QString strV = QStringLiteral("100"), strNote;
    REQUIRE(snapToInfo(intInfo(16, 4096, 16, QStringLiteral("64")), &strV, &strNote));
    CHECK(strV == QStringLiteral("96"));                                  // 16 + round((100-16)/16)×16
    CHECK_FALSE(strNote.isEmpty());
    strV = QStringLiteral("5000"); strNote.clear();
    REQUIRE(snapToInfo(intInfo(16, 4096, 16, QStringLiteral("64")), &strV, &strNote));
    CHECK(strV == QStringLiteral("4096"));
    strV = QStringLiteral("64"); strNote.clear();
    REQUIRE(snapToInfo(intInfo(16, 4096, 16, QStringLiteral("64")), &strV, &strNote));
    CHECK(strV == QStringLiteral("64"));
    CHECK(strNote.isEmpty());                                             // 本来就合法：不说话
    FeatureInfo fl;
    fl.strType = QStringLiteral("float"); fl.bHasRange = true; fl.dMin = 20.0; fl.dMax = 1000000.0;
    strV = QStringLiteral("5"); strNote.clear();
    REQUIRE(snapToInfo(fl, &strV, &strNote));
    CHECK(strV.toDouble() == doctest::Approx(20.0));
    strV = QStringLiteral("abc");
    CHECK_FALSE(snapToInfo(fl, &strV, &strNote));
    FeatureInfo en;
    en.strType = QStringLiteral("enum"); en.lstEntries = QStringList{QStringLiteral("Mono8"), QStringLiteral("Mono12")};
    strV = QStringLiteral("Mono12");
    CHECK(snapToInfo(en, &strV, &strNote));
    strV = QStringLiteral("Mono10");
    CHECK_FALSE(snapToInfo(en, &strV, &strNote));
    CHECK(strNote.contains(QStringLiteral("Mono8")));                     // 说清能选哪些
    FeatureInfo bo;
    bo.strType = QStringLiteral("bool");
    strV = QStringLiteral("1");
    REQUIRE(snapToInfo(bo, &strV, &strNote));
    CHECK(strV == QStringLiteral("true"));
}

TEST_CASE("M9 C4b 绑定表取行：第一台相机、触发、相机的触发线（缺省 Line0）、文件来源与从机标记") {
    Solution solution = Solution::makeEmpty(QStringLiteral("绑定"));
    QJsonObject cam;
    cam.insert(QStringLiteral("brand"), QStringLiteral("Hik"));
    cam.insert(QStringLiteral("triggerLine"), QStringLiteral("Line2"));
    solution.cameras.insert(QStringLiteral("Cam1"), cam);
    solution.stations.push_back(stationOf(QStringLiteral("工位1"), QStringLiteral("Cam1"), TriggerMode::Hardware));
    solution.stations.push_back(fileStationOf(QStringLiteral("工位2")));
    StationDef remote = stationOf(QStringLiteral("工位3"), QStringLiteral("Cam9"), TriggerMode::Software);
    remote.strExecutor = QStringLiteral("slave:从机1");
    solution.stations.push_back(remote);
    const QVector<StationBindingRow> rows = bindingRowsOf(solution);
    REQUIRE(rows.size() == 3);
    CHECK(rows[0].strCamera == QStringLiteral("Cam1"));
    CHECK(rows[0].mode == TriggerMode::Hardware);
    CHECK(rows[0].strTriggerLine == QStringLiteral("Line2"));
    CHECK_FALSE(rows[0].bFileSource);
    CHECK(rows[1].bFileSource);
    CHECK(rows[1].strTriggerLine == QStringLiteral("Line0"));             // Sim1 不在 cameras 段：缺省 Line0
    CHECK(rows[2].bRemote);
}

TEST_CASE("M9 C4b 绑定表应用：改相机 / 触发 / 触发线写进方案并计数；预检不过不动真方案；从机行跳过") {
    Solution solution = Solution::makeEmpty(QStringLiteral("绑定"));
    QJsonObject cam;
    cam.insert(QStringLiteral("brand"), QStringLiteral("Hik"));
    solution.cameras.insert(QStringLiteral("Cam1"), cam);
    solution.cameras.insert(QStringLiteral("Cam2"), cam);
    solution.stations.push_back(stationOf(QStringLiteral("工位1"), QStringLiteral("Cam1"), TriggerMode::Continuous));
    solution.stations.push_back(fileStationOf(QStringLiteral("工位2")));
    StationDef remote = stationOf(QStringLiteral("从机工位"), QStringLiteral("Cam9"), TriggerMode::Software);
    remote.strExecutor = QStringLiteral("slave:从机1");
    solution.stations.push_back(remote);
    solution.clearDirty();
    QVector<StationBindingRow> rows = bindingRowsOf(solution);
    REQUIRE(rows.size() == 3);
    rows[2].mode = TriggerMode::Continuous;                                // 从机行：改了也不写（本机不装配它）
    rows[2].strCamera = QStringLiteral("Cam1");
    rows[0].strCamera = QStringLiteral("Cam2");
    rows[0].mode = TriggerMode::Hardware;
    rows[0].strTriggerLine = QStringLiteral("Line1");
    rows[0].strActivation = QStringLiteral("FallingEdge");
    int nChanged = 0;
    const QString strProblem = applyBindingRows(&solution, rows, &nChanged);
    CHECK_MESSAGE(strProblem.isEmpty(), strProblem.toStdString());
    CHECK(nChanged == 3);                                                  // 相机、触发、触发线各一项
    CHECK(solution.isDirty());
    const StationDef* pDef = solution.station(QStringLiteral("工位1"));
    REQUIRE(pDef != nullptr);
    CHECK(pDef->lstCameras == QStringList{QStringLiteral("Cam2")});
    CHECK(pDef->trigger == TriggerMode::Hardware);
    CHECK(pDef->strTriggerActivation == QStringLiteral("FallingEdge"));
    CHECK(solution.cameras.value(QStringLiteral("Cam2")).toObject().value(QStringLiteral("triggerLine")).toString() == QStringLiteral("Line1"));
    CHECK(solution.station(QStringLiteral("从机工位"))->trigger == TriggerMode::Software);          // 从机行没动
    CHECK(solution.station(QStringLiteral("从机工位"))->lstCameras == QStringList{QStringLiteral("Cam9")});
    // 预检不过：文件来源工位改硬触发——真方案一点不动
    solution.clearDirty();
    QVector<StationBindingRow> bad = bindingRowsOf(solution);
    bad[1].mode = TriggerMode::Hardware;
    nChanged = -1;
    CHECK_FALSE(applyBindingRows(&solution, bad, &nChanged).isEmpty());
    CHECK(nChanged == 0);
    CHECK_FALSE(solution.isDirty());
    CHECK(solution.station(QStringLiteral("工位2"))->trigger == TriggerMode::Continuous);
    // 什么都没改：0 项、不置脏
    CHECK(applyBindingRows(&solution, bindingRowsOf(solution), &nChanged).isEmpty());
    CHECK(nChanged == 0);
    CHECK_FALSE(solution.isDirty());
}

TEST_CASE("M9 C4b 设备窗口列哪些相机：cameras 段全部（没工位用的也列）+ 本机相机来源工位引用的；文件来源、从机工位引用的不列") {
    Solution solution = Solution::makeEmpty(QStringLiteral("列相机"));
    QJsonObject cam;
    cam.insert(QStringLiteral("brand"), QStringLiteral("Fake"));
    solution.cameras.insert(QStringLiteral("Cam1"), cam);
    solution.cameras.insert(QStringLiteral("Spare"), cam);                                                    // 刚加入方案、还没绑工位
    solution.stations.push_back(stationOf(QStringLiteral("工位1"), QStringLiteral("Cam1"), TriggerMode::Continuous));
    solution.stations.push_back(stationOf(QStringLiteral("工位2"), QStringLiteral("Implicit"), TriggerMode::Software));   // 没写进 cameras 段：装配按缺省模拟相机建
    solution.stations.push_back(stationOf(QStringLiteral("工位2b"), QStringLiteral("Implicit"), TriggerMode::Software));  // 两个工位共用：只列一次
    solution.stations.push_back(fileStationOf(QStringLiteral("工位3")));                                      // 引用 Sim1，但文件来源不开相机
    StationDef remote = stationOf(QStringLiteral("从机工位"), QStringLiteral("Cam9"), TriggerMode::Software);
    remote.strExecutor = QStringLiteral("slave:从机1");
    solution.stations.push_back(remote);
    const QStringList lst = deviceCameraNames(solution);
    CHECK(lst.contains(QStringLiteral("Cam1")));
    CHECK(lst.contains(QStringLiteral("Spare")));
    CHECK(lst.contains(QStringLiteral("Implicit")));
    CHECK_FALSE(lst.contains(QStringLiteral("Sim1")));
    CHECK_FALSE(lst.contains(QStringLiteral("Cam9")));
    CHECK(lst.size() == 3);
}

TEST_CASE("M9 C6d 绑定表带 IO 触发与结果输出：取行、应用写进方案并计数；指到方案里没有的 IO 设备预检不过；单字段不合法在预检就拒、真方案一点不动；采集步数只读") {
    Solution solution = Solution::makeEmpty(QStringLiteral("绑定 IO"));
    QJsonObject dev;
    dev.insert(QStringLiteral("brand"), QStringLiteral("Fake"));
    dev.insert(QStringLiteral("device"), QStringLiteral("sim"));
    QJsonObject devices;
    devices.insert(QStringLiteral("IO1"), dev);
    solution.io.insert(QStringLiteral("devices"), devices);
    solution.stations.push_back(stationOf(QStringLiteral("工位1"), QStringLiteral("Cam1"), TriggerMode::Software));
    StationDef cap = stationOf(QStringLiteral("工位2"), QStringLiteral("Cam2"), TriggerMode::Software);
    cap.vecCaptureSteps.resize(3);
    solution.stations.push_back(cap);
    solution.clearDirty();
    QVector<StationBindingRow> rows = bindingRowsOf(solution);
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].strIoDevice.isEmpty());
    CHECK(rows[0].strOutputDevice.isEmpty());
    CHECK(rows[0].nOkLine == -1);
    CHECK(rows[0].nCaptureSteps == 0);
    CHECK(rows[1].nCaptureSteps == 3);
    rows[0].mode = TriggerMode::Io;
    rows[0].strIoDevice = QStringLiteral("IO1");
    rows[0].nIoLine = 2;
    rows[0].strIoEdge = QStringLiteral("FallingEdge");
    rows[0].strOutputDevice = QStringLiteral("IO1");
    rows[0].nOkLine = 0;
    rows[0].nNgLine = 1;
    rows[0].nPulseMs = 30;
    int nChanged = 0;
    const QString strProblem = applyBindingRows(&solution, rows, &nChanged);
    CHECK_MESSAGE(strProblem.isEmpty(), strProblem.toStdString());
    CHECK(nChanged == 3);                                                  // 触发模式、IO 触发、结果输出各一项
    CHECK(solution.isDirty());
    const StationDef* pDef = solution.station(QStringLiteral("工位1"));
    REQUIRE(pDef != nullptr);
    CHECK(pDef->trigger == TriggerMode::Io);
    CHECK(pDef->strIoDevice == QStringLiteral("IO1"));
    CHECK(pDef->nIoLine == 2);
    CHECK(pDef->strIoEdge == QStringLiteral("FallingEdge"));
    CHECK(pDef->strOutputDevice == QStringLiteral("IO1"));
    CHECK(pDef->nOkLine == 0);
    CHECK(pDef->nNgLine == 1);
    CHECK(pDef->nOutputPulseMs == 30);
    const QVector<StationBindingRow> back = bindingRowsOf(solution);       // 取回来的行带着刚写进去的值
    REQUIRE(back.size() == 2);
    CHECK(back[0].strIoDevice == QStringLiteral("IO1"));
    CHECK(back[0].nIoLine == 2);
    CHECK(back[0].strIoEdge == QStringLiteral("FallingEdge"));
    CHECK(back[0].strOutputDevice == QStringLiteral("IO1"));
    CHECK(back[0].nOkLine == 0);
    CHECK(back[0].nNgLine == 1);
    CHECK(back[0].nPulseMs == 30);
    // 指到方案里没有的 IO 设备：预检不过，真方案不动
    solution.clearDirty();
    QVector<StationBindingRow> bad = bindingRowsOf(solution);
    REQUIRE(bad.size() == 2);
    bad[0].strIoDevice = QStringLiteral("IO9");
    nChanged = -1;
    CHECK(applyBindingRows(&solution, bad, &nChanged).contains(QStringLiteral("IO9")));
    CHECK(nChanged == 0);
    CHECK_FALSE(solution.isDirty());
    // 单字段不合法（脉冲 0 ms）：预检就拒——不能等写回接口拒掉时，前面几项已经写进真方案了
    QVector<StationBindingRow> bad2 = bindingRowsOf(solution);
    REQUIRE(bad2.size() == 2);
    bad2[0].nIoLine = 5;                                                   // 这一项本来写得进去
    bad2[0].nPulseMs = 0;                                                  // 这一项写不进去
    CHECK_FALSE(applyBindingRows(&solution, bad2, &nChanged).isEmpty());
    CHECK_FALSE(solution.isDirty());
    CHECK(solution.station(QStringLiteral("工位1"))->nIoLine == 2);
    // 什么都没改：0 项、不置脏
    CHECK(applyBindingRows(&solution, bindingRowsOf(solution), &nChanged).isEmpty());
    CHECK(nChanged == 0);
    CHECK_FALSE(solution.isDirty());
}

// ============================================================================
// 20261004 ZJH 用户 10-04「相机加入方案显示未装配」：装配器按工位建相机，没绑到本机相机来源工位的相机不会被打开。
// 方案 A：「加入方案」后紧接着问绑到哪个工位，选了就绑、文件 / 文件夹来源一并改成相机取图、再重装
// ============================================================================

TEST_CASE("10-04 加入即绑定: 候选只列本机工位，带现绑相机与文件来源标记") {
    Solution solution = Solution::makeEmpty(QStringLiteral("候选"));
    solution.stations.push_back(stationOf(QStringLiteral("工位1"), QStringLiteral("Sim1"), TriggerMode::Continuous));
    solution.stations.push_back(fileStationOf(QStringLiteral("工位2")));   // 文件来源：绑相机要一并改来源
    StationDef remote = stationOf(QStringLiteral("从机工位"), QStringLiteral("Cam9"), TriggerMode::Software);
    remote.strExecutor = QStringLiteral("slave:从机1");
    solution.stations.push_back(remote);                                     // 从机：本机不装配，不列
    const QVector<BindChoice> vec = bindChoicesOf(solution);
    REQUIRE(vec.size() == 2);
    CHECK(vec[0].strStation == QStringLiteral("工位1"));
    CHECK(vec[0].strCurrentCamera == QStringLiteral("Sim1"));
    CHECK_FALSE(vec[0].bFileSource);
    CHECK(vec[1].strStation == QStringLiteral("工位2"));
    CHECK(vec[1].bFileSource);
}

TEST_CASE("10-04 加入即绑定: 相机来源工位只换第一台相机；文件来源工位一并改成相机取图；置脏") {
    Solution solution = Solution::makeEmpty(QStringLiteral("绑定"));
    QJsonObject cam;
    cam.insert(QStringLiteral("brand"), QStringLiteral("Hik"));
    solution.cameras.insert(QStringLiteral("Cam1"), cam);
    solution.cameras.insert(QStringLiteral("Cam2"), cam);
    StationDef two = stationOf(QStringLiteral("工位1"), QStringLiteral("Sim1"), TriggerMode::Continuous);
    two.lstCameras << QStringLiteral("Side");   // 多相机工位：只换第一台，其余原样
    solution.stations.push_back(two);
    solution.stations.push_back(fileStationOf(QStringLiteral("工位2")));
    solution.clearDirty();

    CHECK(bindCameraToStation(&solution, QStringLiteral("Cam1"), QStringLiteral("工位1")).isEmpty());
    CHECK(solution.station(QStringLiteral("工位1"))->lstCameras == QStringList({QStringLiteral("Cam1"), QStringLiteral("Side")}));
    CHECK(solution.isDirty());

    // 文件来源工位：绑上 Cam2，同时图像源改成相机取图——不改的话绑了也不开相机，还是「未装配」
    solution.clearDirty();
    CHECK(bindCameraToStation(&solution, QStringLiteral("Cam2"), QStringLiteral("工位2")).isEmpty());
    const StationDef* pTwo = solution.station(QStringLiteral("工位2"));
    REQUIRE(pTwo != nullptr);
    CHECK(pTwo->lstCameras.first() == QStringLiteral("Cam2"));
    CHECK(frameSourceOf(*pTwo).kind == FrameSourceKind::Camera);
    REQUIRE(pTwo->flow.node(QStringLiteral("图像源")) != nullptr);
    CHECK(pTwo->flow.node(QStringLiteral("图像源"))->params.value(QStringLiteral("source")).toString() == QStringLiteral("camera"));
    CHECK(pTwo->flow.node(QStringLiteral("图像源"))->params.value(QStringLiteral("imageFile")).toString() == QStringLiteral("a.png"));   // 别的参数不动
    CHECK(solution.isDirty());

    // useCameraSource 自己：已是相机取图 / 没有图像源节点——什么都不改；未知工位拒绝
    solution.clearDirty();
    QString strErr;   // 失败原因
    CHECK(solution.useCameraSource(QStringLiteral("工位2"), &strErr));   // 已是相机
    CHECK(solution.useCameraSource(QStringLiteral("工位1"), &strErr));   // 流程里只有模板节点：本来就按相机采集
    CHECK_FALSE(solution.isDirty());
    CHECK_FALSE(solution.useCameraSource(QStringLiteral("没有这个工位"), &strErr));
    CHECK(strErr.contains(QStringLiteral("工位")));
}

TEST_CASE("10-04 加入即绑定: 预检不过真方案一点不动——未知工位、从机工位、与别的工位触发冲突") {
    Solution solution = Solution::makeEmpty(QStringLiteral("预检"));
    QJsonObject cam;
    cam.insert(QStringLiteral("brand"), QStringLiteral("Hik"));
    solution.cameras.insert(QStringLiteral("Cam1"), cam);
    solution.stations.push_back(stationOf(QStringLiteral("工位1"), QStringLiteral("Cam1"), TriggerMode::Continuous));
    solution.stations.push_back(stationOf(QStringLiteral("工位3"), QStringLiteral("Sim3"), TriggerMode::Software));
    StationDef remote = stationOf(QStringLiteral("从机工位"), QStringLiteral("Cam9"), TriggerMode::Software);
    remote.strExecutor = QStringLiteral("slave:从机1");
    solution.stations.push_back(remote);
    solution.clearDirty();

    CHECK_FALSE(bindCameraToStation(&solution, QStringLiteral("Cam1"), QStringLiteral("没有这个工位")).isEmpty());
    CHECK_FALSE(bindCameraToStation(&solution, QStringLiteral("Cam1"), QStringLiteral("从机工位")).isEmpty());
    // Cam1 已被连续模式的工位1 用着，再绑给软触发的工位3：一台相机只有一份触发设置，装配会拒——预检就拦下
    CHECK_FALSE(bindCameraToStation(&solution, QStringLiteral("Cam1"), QStringLiteral("工位3")).isEmpty());
    CHECK_FALSE(solution.isDirty());
    CHECK(solution.station(QStringLiteral("工位3"))->lstCameras == QStringList{QStringLiteral("Sim3")});
    CHECK(solution.station(QStringLiteral("从机工位"))->lstCameras == QStringList{QStringLiteral("Cam9")});
}

TEST_CASE("10-04 未装配的原因: 在用的不报；没绑工位 / 只绑在文件来源工位 / 只有从机在用 各说一句") {
    Solution solution = Solution::makeEmpty(QStringLiteral("原因"));
    QJsonObject cam;
    cam.insert(QStringLiteral("brand"), QStringLiteral("Hik"));
    solution.cameras.insert(QStringLiteral("Cam1"), cam);
    solution.cameras.insert(QStringLiteral("Spare"), cam);
    solution.stations.push_back(stationOf(QStringLiteral("工位1"), QStringLiteral("Cam1"), TriggerMode::Continuous));
    solution.stations.push_back(fileStationOf(QStringLiteral("工位2")));   // 引用 Sim1，但文件来源不开相机
    StationDef remote = stationOf(QStringLiteral("从机工位"), QStringLiteral("Cam9"), TriggerMode::Software);
    remote.strExecutor = QStringLiteral("slave:从机1");
    solution.stations.push_back(remote);

    CHECK(cameraIdleReason(solution, QStringLiteral("Cam1")).isEmpty());                 // 本机相机来源工位在用：装配器会建
    const QString strSpare = cameraIdleReason(solution, QStringLiteral("Spare"));        // 刚加入、还没绑
    CHECK(strSpare.contains(QStringLiteral("没绑")));
    const QString strFile = cameraIdleReason(solution, QStringLiteral("Sim1"));          // 只绑在文件来源工位
    CHECK(strFile.contains(QStringLiteral("工位2")));
    CHECK(strFile.contains(QStringLiteral("文件")));
    const QString strRemote = cameraIdleReason(solution, QStringLiteral("Cam9"));        // 只有从机工位在用
    CHECK(strRemote.contains(QStringLiteral("从机")));
}

// 20261004 ZJH 实机暴露：绑上真相机后重装，相机打不开（MV_E_NETER 0x80000206：网卡与相机不在一个网段）——装配失败会清空全部工位，
// 方案又已改成「工位1 用 Cam1、相机取图」，产线从此起不来。绑定必须能原样退回：相机列表、图像源来源都回到绑之前
TEST_CASE("10-04 加入即绑定: 重装失败要能退回——相机列表与图像源来源回到绑之前") {
    Solution solution = Solution::makeEmpty(QStringLiteral("退回"));
    QJsonObject cam;
    cam.insert(QStringLiteral("brand"), QStringLiteral("Hik"));
    solution.cameras.insert(QStringLiteral("Cam1"), cam);
    StationDef file = fileStationOf(QStringLiteral("工位1"));   // 文件来源、绑着 Sim1
    file.lstCameras << QStringLiteral("Side");
    solution.stations.push_back(file);
    solution.clearDirty();

    BindUndo undo;   // 绑之前的样子
    REQUIRE(bindCameraToStation(&solution, QStringLiteral("Cam1"), QStringLiteral("工位1"), &undo).isEmpty());
    CHECK(undo.strStation == QStringLiteral("工位1"));
    CHECK(undo.lstOldCameras == QStringList({QStringLiteral("Sim1"), QStringLiteral("Side")}));
    CHECK(undo.strOldSource == QStringLiteral("file"));
    REQUIRE(frameSourceOf(*solution.station(QStringLiteral("工位1"))).kind == FrameSourceKind::Camera);

    CHECK(undoBindCamera(&solution, undo).isEmpty());
    const StationDef* pDef = solution.station(QStringLiteral("工位1"));
    REQUIRE(pDef != nullptr);
    CHECK(pDef->lstCameras == QStringList({QStringLiteral("Sim1"), QStringLiteral("Side")}));
    CHECK(frameSourceOf(*pDef).kind == FrameSourceKind::File);
    CHECK(pDef->flow.node(QStringLiteral("图像源"))->params.value(QStringLiteral("source")).toString() == QStringLiteral("file"));
    CHECK(solution.cameras.contains(QStringLiteral("Cam1")));   // 相机本身还在方案里（用户加的），只是不再绑工位

    // 绑到本来就是相机取图的工位：来源没改，退回也不碰来源
    solution.stations.push_back(stationOf(QStringLiteral("工位2"), QStringLiteral("Sim2"), TriggerMode::Continuous));
    BindUndo undo2;
    REQUIRE(bindCameraToStation(&solution, QStringLiteral("Cam1"), QStringLiteral("工位2"), &undo2).isEmpty());
    CHECK(undo2.strOldSource.isEmpty());
    CHECK(undoBindCamera(&solution, undo2).isEmpty());
    CHECK(solution.station(QStringLiteral("工位2"))->lstCameras == QStringList{QStringLiteral("Sim2")});

    // 空的退回信息：什么都不做
    solution.clearDirty();
    CHECK(undoBindCamera(&solution, BindUndo()).isEmpty());
    CHECK_FALSE(solution.isDirty());

    // setFrameSourceKey 只认 camera / file / folder
    QString strErr;   // 拒绝原因
    CHECK_FALSE(solution.setFrameSourceKey(QStringLiteral("工位1"), QStringLiteral("usb"), &strErr));
    CHECK_FALSE(strErr.isEmpty());
}

// 20261004 ZJH 用户 10-04「相机界面改了不实时生效」：参数表改一格就写一格。这一格该怎么生效——与 splitEdits / snapToInfo 同一口径
TEST_CASE("10-04 相机参数改了就生效: 即时 / 只写方案 / 结构 / 没变 / 吸附 / 非法") {
    FeatureInfo expo;   // 曝光：浮点、可写
    expo.strType = QStringLiteral("float");
    expo.bHasRange = true;
    expo.dMin = 34;
    expo.dMax = 1999433;
    expo.strValue = QStringLiteral("80800");
    expo.strAccess = QStringLiteral("rw");
    DeviceFeatureRow rowExpo;
    rowExpo.strKey = QStringLiteral("ExposureTime");
    rowExpo.bHasInfo = true;
    rowExpo.info = expo;
    rowExpo.bEditable = true;

    // 即时参数改了：在线直写
    FeatureEditPlan p = planFeatureEdit(rowExpo, QStringLiteral("120000"));
    CHECK(p.kind == FeatureEditKind::Live);
    CHECK(p.strValue == QStringLiteral("120000"));
    // 超范围：钳进范围、照样写，说明改成了什么
    p = planFeatureEdit(rowExpo, QStringLiteral("5000000"));
    CHECK(p.kind == FeatureEditKind::Live);
    CHECK(p.strValue.toDouble() == doctest::Approx(1999433));
    CHECK_FALSE(p.strNote.isEmpty());
    // 与方案值、相机当前值都一样（数按数比）：没变
    rowExpo.strPlanValue = QStringLiteral("80800");
    CHECK(planFeatureEdit(rowExpo, QStringLiteral("80800.0")).kind == FeatureEditKind::NoChange);

    // 结构参数（宽）：按步长吸附，攒起来重装
    DeviceFeatureRow rowW;
    rowW.strKey = QStringLiteral("Width");
    rowW.bHasInfo = true;
    rowW.info = intInfo(32, 4024, 4, QStringLiteral("4024"));
    rowW.bStructural = true;
    rowW.bEditable = true;
    p = planFeatureEdit(rowW, QStringLiteral("1001"));
    CHECK(p.kind == FeatureEditKind::Structural);
    CHECK(p.strValue == QStringLiteral("1000"));
    CHECK_FALSE(p.strNote.isEmpty());
    // 不是数：不写，说为什么
    p = planFeatureEdit(rowW, QStringLiteral("abc"));
    CHECK(p.kind == FeatureEditKind::Invalid);
    CHECK_FALSE(p.strNote.isEmpty());

    // 相机没开（没有描述）：即时参数只写方案；结构参数照样走重装那条（装上就按新值开）
    DeviceFeatureRow rowGain;
    rowGain.strKey = QStringLiteral("Gain");
    rowGain.strPlanValue = QStringLiteral("2");
    p = planFeatureEdit(rowGain, QStringLiteral("5"));
    CHECK(p.kind == FeatureEditKind::PlanOnly);
    CHECK(p.strValue == QStringLiteral("5"));
    CHECK(planFeatureEdit(rowGain, QStringLiteral("2.0")).kind == FeatureEditKind::NoChange);   // 与方案一样：没变
    DeviceFeatureRow rowH;
    rowH.strKey = QStringLiteral("Height");
    rowH.bStructural = true;
    CHECK(planFeatureEdit(rowH, QStringLiteral("2000")).kind == FeatureEditKind::Structural);
}

// 20261013 ZJH Q10a-T6：绑定表认得硬触发同步——取行带出这个模式；原样应用不改方案（同步线的设置不丢、不计改动）
TEST_CASE("Q10a-T6 binding rows keep a hardware-sync station: the row carries the mode, applying it unchanged changes nothing") {
    Solution sol;
    QString strErr;
    REQUIRE_MESSAGE(sol.fromJson(QJsonDocument::fromJson(R"({"name": "同步", "cameras": {"Cam1": {"brand": "Fake"}},
        "io": {"devices": {"IO1": {"brand": "Fake", "device": "sim"}}},
        "stations": [{"name": "位置1", "cameras": ["Cam1"], "trigger": {"mode": "HardwareSync", "timeoutMs": 800, "syncDevice": "IO1", "syncLine": 2, "syncPulseMs": 9},
                      "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}}]})").object(), &strErr), strErr.toStdString());
    const QVector<StationBindingRow> rows = bindingRowsOf(sol);
    REQUIRE(rows.size() == 1);
    CHECK(rows.first().mode == TriggerMode::HwSync);
    int nChanged = -1;
    CHECK(applyBindingRows(&sol, rows, &nChanged).isEmpty());
    CHECK(nChanged == 0);
    const StationDef* pSt = sol.station(QStringLiteral("位置1"));
    REQUIRE(pSt != nullptr);
    CHECK(pSt->trigger == TriggerMode::HwSync);
    CHECK(pSt->strSyncDevice == QStringLiteral("IO1"));
    CHECK(pSt->nSyncLine == 2);
    CHECK(pSt->nSyncPulseMs == 9);
}

// 20261013 ZJH Q10a-T6：绑定表触发模式下拉列哪几项——硬触发同步只在本来就是它时列（别的工位选不到它，它自己也不会被下拉改丢）；
// IO 触发有 IO 设备或本来就是它；通信只在本来就是它；顺序固定
TEST_CASE("Q10a-T6 binding mode choices: hardware sync only when the station already is one; IO when offered or current; comm only when current") {
    using M = TriggerMode;
    // 20261014 ZJH Q10a 评审 B-I4：硬触发同步的工位只有它自己（在装配向导里改，设备窗口改不走）
    CHECK(bindingModeChoices(M::HwSync, false) == QVector<M>{M::HwSync});
    CHECK(bindingModeChoices(M::HwSync, true) == QVector<M>{M::HwSync});
    CHECK(bindingModeChoices(M::Software, true) == QVector<M>{M::Continuous, M::Software, M::Hardware, M::Io});
    CHECK(bindingModeChoices(M::Software, false) == QVector<M>{M::Continuous, M::Software, M::Hardware});
    CHECK(bindingModeChoices(M::Io, false) == QVector<M>{M::Continuous, M::Software, M::Hardware, M::Io});
    CHECK(bindingModeChoices(M::Comm, false) == QVector<M>{M::Continuous, M::Software, M::Hardware, M::Comm});
}

// 20261014 ZJH Q10a 评审 B-I10 / B-M6：硬触发同步的行带出同步线（只读显示）；在设备窗口改这一行的超时与边沿，同步线设置照旧在
TEST_CASE("Q10a review binding rows: a hardware-sync row shows its sync line; editing its timeout and edge keeps the sync settings") {
    Solution sol;
    QString strErr;
    REQUIRE_MESSAGE(sol.fromJson(QJsonDocument::fromJson(R"({"name": "同步", "cameras": {"Cam1": {"brand": "Fake"}},
        "io": {"devices": {"IO1": {"brand": "Fake", "device": "sim"}}},
        "stations": [{"name": "位置1", "cameras": ["Cam1"], "trigger": {"mode": "HardwareSync", "timeoutMs": 800, "syncDevice": "IO1", "syncLine": 2, "syncPulseMs": 9},
                      "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}}]})").object(), &strErr), strErr.toStdString());
    QVector<StationBindingRow> rows = bindingRowsOf(sol);
    REQUIRE(rows.size() == 1);
    CHECK(rows.first().strSyncDevice == QStringLiteral("IO1"));
    CHECK(rows.first().nSyncLine == 2);
    rows[0].nTimeoutMs = 1200;
    rows[0].strActivation = QStringLiteral("FallingEdge");
    int nChanged = 0;
    REQUIRE_MESSAGE(applyBindingRows(&sol, rows, &nChanged).isEmpty(), "apply refused");
    CHECK(nChanged > 0);
    const StationDef* pSt = sol.station(QStringLiteral("位置1"));
    REQUIRE(pSt != nullptr);
    CHECK(pSt->trigger == TriggerMode::HwSync);
    CHECK(pSt->nTriggerTimeoutMs == 1200);
    CHECK(pSt->strTriggerActivation == QStringLiteral("FallingEdge"));
    CHECK(pSt->strSyncDevice == QStringLiteral("IO1"));
    CHECK(pSt->nSyncLine == 2);
    CHECK(pSt->nSyncPulseMs == 9);
}

// 20261111 ZJH 写入方与读口径对齐：认来源的是「第一个启用的图像源」（frameSourceOf），绑相机 / 写来源也要写它，不能写被停用的第一个
namespace {
// 20261111 ZJH 两个读盘图像源的工位；bFirstOn 为 false 时第一个停用（第二个启用）
StationDef twoSourceStationOf(const QString& strName, bool bFirstOn) {
    StationDef def = fileStationOf(strName);   // 20261111 ZJH 先有一个读盘图像源「图像源」
    FlowNode second;                           // 20261111 ZJH 第二个图像源
    second.strName = QStringLiteral("图像源 2");
    second.strType = QStringLiteral("ImageSource");
    second.params.set(QStringLiteral("source"), QStringLiteral("file"));
    second.params.set(QStringLiteral("imageFile"), QStringLiteral("b.png"));
    def.flow.nodes << second;
    def.flow.nodes[0].bEnabled = bFirstOn;     // 20261111 ZJH 第一个是否启用
    return def;
}
// 20261111 ZJH 某节点的 source 参数
QString sourceOf(const StationDef* pDef, const QString& strNode) {
    const FlowNode* pNode = pDef ? pDef->flow.node(strNode) : nullptr;
    return pNode ? pNode->params.value(QStringLiteral("source")).toString() : QStringLiteral("<none>");
}
}

TEST_CASE("write side follows the first enabled image source: useCameraSource / setFrameSourceKey / bindCameraToStation") {
    QJsonObject cam;
    cam.insert(QStringLiteral("brand"), QStringLiteral("Hik"));
    // 20261111 ZJH 第一个停用：三个入口改写的都是第二个
    {
        Solution solution = Solution::makeEmpty(QStringLiteral("w1"));
        solution.cameras.insert(QStringLiteral("Cam1"), cam);
        solution.stations.push_back(twoSourceStationOf(QStringLiteral("工位"), false));
        QString strErr;
        REQUIRE(solution.useCameraSource(QStringLiteral("工位"), &strErr));
        const StationDef* pDef = solution.station(QStringLiteral("工位"));
        CHECK(sourceOf(pDef, QStringLiteral("图像源")) == QStringLiteral("file"));      // 被停用的不动
        CHECK(sourceOf(pDef, QStringLiteral("图像源 2")) == QStringLiteral("camera"));  // 启用的被改
        CHECK(frameSourceOf(*pDef).kind == FrameSourceKind::Camera);
        REQUIRE(solution.setFrameSourceKey(QStringLiteral("工位"), QStringLiteral("folder"), &strErr));
        CHECK(sourceOf(pDef, QStringLiteral("图像源")) == QStringLiteral("file"));
        CHECK(sourceOf(pDef, QStringLiteral("图像源 2")) == QStringLiteral("folder"));
        CHECK(frameSourceOf(*pDef).kind == FrameSourceKind::Folder);
    }
    {
        Solution solution = Solution::makeEmpty(QStringLiteral("w2"));
        solution.cameras.insert(QStringLiteral("Cam1"), cam);
        solution.stations.push_back(twoSourceStationOf(QStringLiteral("工位"), false));
        BindUndo undo;
        REQUIRE(bindCameraToStation(&solution, QStringLiteral("Cam1"), QStringLiteral("工位"), &undo).isEmpty());
        const StationDef* pDef = solution.station(QStringLiteral("工位"));
        CHECK(sourceOf(pDef, QStringLiteral("图像源")) == QStringLiteral("file"));
        CHECK(sourceOf(pDef, QStringLiteral("图像源 2")) == QStringLiteral("camera"));
        CHECK(frameSourceOf(*pDef).kind == FrameSourceKind::Camera);
        CHECK(undo.strOldSource == QStringLiteral("file"));
        CHECK(undoBindCamera(&solution, undo).isEmpty());                                // 退回：写回的也是第二个
        CHECK(sourceOf(solution.station(QStringLiteral("工位")), QStringLiteral("图像源 2")) == QStringLiteral("file"));
    }
    // 20261111 ZJH 都启用：改的仍是第一个
    {
        Solution solution = Solution::makeEmpty(QStringLiteral("w3"));
        solution.cameras.insert(QStringLiteral("Cam1"), cam);
        solution.stations.push_back(twoSourceStationOf(QStringLiteral("工位"), true));
        QString strErr;
        REQUIRE(solution.useCameraSource(QStringLiteral("工位"), &strErr));
        const StationDef* pDef = solution.station(QStringLiteral("工位"));
        CHECK(sourceOf(pDef, QStringLiteral("图像源")) == QStringLiteral("camera"));
        CHECK(sourceOf(pDef, QStringLiteral("图像源 2")) == QStringLiteral("file"));
        REQUIRE(solution.setFrameSourceKey(QStringLiteral("工位"), QStringLiteral("folder"), &strErr));
        CHECK(sourceOf(pDef, QStringLiteral("图像源")) == QStringLiteral("folder"));
        CHECK(sourceOf(pDef, QStringLiteral("图像源 2")) == QStringLiteral("file"));
    }
}
