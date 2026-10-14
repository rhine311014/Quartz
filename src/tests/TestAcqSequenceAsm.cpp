// 20261014 ZJH Q10c-T3 采集序列接进装配（设计 docs/superpowers/specs/2026-10-14-quartz-q10c-acq-sequence-design.md §5、§7，裁定 Q10c-R6 / R7 / R9 / R12）：
// 装配定义按拍照阶段选序列（读写往返、只写设了的、阶段写法认不得拒、硬触发同步下拒）、拍照组请求带序列名与图像名（= 位置名）、
// 位置端口执行序列：同一台相机两个位置各取各的那一张（亮度不同）、序列里没有通道的相机按基本拍一张、位置名对不上取第一张、
// 一拍里序列名不一致 / 没装配的序列整拍拒、被戳时刻取各自那张图、执行完曝光回到原值
#include <doctest/doctest.h>
#include "AcqSequenceRunner.h"       // 被测：执行模板
#include "AssemblerPositionPort.h"   // 被测：位置端口的序列路径
#include "AssemblyDef.h"             // 被测：acqSequences
#include "AsmImageRig.h"            // 图像级夹具（组合根全流程）
#include "AsmTestSupport.h"          // 步进夹具（场景端口记下请求）
#include "AssemblyAssembler.h"       // 被测：组合根装配期核序列
#include "CameraPluginHost.h"        // 假插件相机
#include "HalconEngine.h"
#include "IoPluginHost.h"            // 假 IO
#include "PluginHost.h"              // 算子插件
#include "SolutionAssembler.h"       // 装配器
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QThread>
#include <QVariant>
#include <atomic>
#include <functional>
#include <map>

using namespace quartz::assembly;
using namespace quartz::vision;
namespace qal = quartz::align;
using quartz::app::SolutionAssembler;
using quartz::test::AsmRigPos;
using quartz::test::AsmStepRig;
using quartz::test::AsmVirtualScene;

namespace {

// 20261014 ZJH 算子注册表（各测试文件的匿名命名空间互不可见，只能各留一份）
ToolRegistry& seqRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}

// 20261014 ZJH 相机插件宿主
CameraPluginHost& seqCamHost() {
    static CameraPluginHost s_host;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras")); s_bLoaded = true; }
    return s_host;
}

// 20261014 ZJH IO 插件宿主
IoPluginHost& seqIoHost() {
    static IoPluginHost s_host;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/io")); s_bLoaded = true; }
    return s_host;
}

// 20261014 ZJH 每个工位最近一帧左上角的灰度（发布回调写；回调写入目标声明在装配器之前）
struct GrayBox {
    QMutex                    mutex;
    std::map<QString, int>    mapGray;   // 工位 → 灰度
    std::map<QString, int>    mapCount;  // 工位 → 收到几条
    RecordPublisher publisher() {
        return [this](const RunRecord& r) {
            int nGray = -1;   // 20261014 ZJH 没帧 = -1
            if (r.pFrame) nGray = static_cast<int>(r.pFrame->hoImage.GetGrayval(0, 0).D());
            QMutexLocker l(&mutex);
            mapGray[r.strStation] = nGray;
            ++mapCount[r.strStation];
        };
    }
    int grayOf(const QString& strStation) { QMutexLocker l(&mutex); auto it = mapGray.find(strStation); return it == mapGray.end() ? -2 : it->second; }
};

// 20261014 ZJH 方案：Cam1 / Cam2（假相机，亮度随曝光：Mono8 常数 = 50 × 曝光 / 5000；Cam1 方案曝光 3000）、IO1，
// 三个软触发位置工位 位置A / 位置B（Cam1）、位置C（Cam2），一条序列「双曝光」：Cam1 先 2000 拍「位置A」、再 10000 拍「位置B」；IO1 开灯等 5 ms 再放 Cam1
Solution seqSolution() {
    Solution sol;
    QString strErr;
    REQUIRE_MESSAGE(sol.fromJson(QJsonDocument::fromJson(R"({"name": "序列装配",
        "cameras": {"Cam1": {"brand": "Fake", "features": {"Width": "64", "Height": "48", "ExposureBrightness": "1", "ExposureTime": 3000}},
                    "Cam2": {"brand": "Fake", "features": {"Width": "64", "Height": "48", "ExposureBrightness": "1"}}},
        "io": {"devices": {"IO1": {"brand": "Fake", "device": "sim"}}},
        "stations": [
          {"name": "位置A", "cameras": ["Cam1"], "trigger": {"mode": "Software", "timeoutMs": 1000},
           "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}},
          {"name": "位置B", "cameras": ["Cam1"], "trigger": {"mode": "Software", "timeoutMs": 1000},
           "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}},
          {"name": "位置C", "cameras": ["Cam2"], "trigger": {"mode": "Software", "timeoutMs": 1000},
           "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}}],
        "acquisition": {"sequences": {"双曝光": {"Version": "2.0", "Lanes": [
          {"DeviceType": "ImageSource", "DeviceId": "Cam1", "AlternativeParameterSet": null, "Actions": [
            {"Type": "Barrier", "Attributes": {"BarrierName": "灯亮"}},
            {"Type": "SetParameter", "Attributes": {"ParameterName": "ExposureTime", "ParameterValue": 2000}},
            {"Type": "AcquireImage", "Attributes": {"ImageName": "位置A"}},
            {"Type": "SetParameter", "Attributes": {"ParameterName": "ExposureTime", "ParameterValue": 10000}},
            {"Type": "AcquireImage", "Attributes": {"ImageName": "位置B"}}]},
          {"DeviceType": "Io", "DeviceId": "IO1", "Actions": [
            {"Type": "SetLight", "Attributes": {"Channel": 0, "Level": 600}},
            {"Type": "Delay", "Attributes": {"Milliseconds": 5}},
            {"Type": "Barrier", "Attributes": {"BarrierName": "灯亮"}}]}]},
          "灯坏": {"Lanes": [
          {"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [
            {"Type": "Barrier", "Attributes": {"BarrierName": "X"}},
            {"Type": "AcquireImage", "Attributes": {"ImageName": "位置A"}}]},
          {"DeviceType": "Io", "DeviceId": "IO1", "Actions": [
            {"Type": "SetLight", "Attributes": {"Channel": 9, "Level": 100}},
            {"Type": "Barrier", "Attributes": {"BarrierName": "X"}}]}]}}}})").object(), &strErr), strErr.toStdString());
    return sol;
}

// 20261014 ZJH 一个位置请求
qal::PosRequest seqReq(int nPos, const QString& strStation, const QString& strSeq, const QString& strImage) {
    qal::PosRequest q;
    q.nPosition = nPos;
    q.strStation = strStation;
    q.strMarkNode = QStringLiteral("模板");
    q.strAcqSequence = strSeq;
    q.strImage = strImage;
    return q;
}

// 20261014 ZJH 等条件成立（最多 nMs 毫秒，2 ms 一看）
bool waitFor(const std::function<bool()>& fn, int nMs) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMs) {
        if (fn()) return true;   // 20261014 ZJH 成了
        QThread::msleep(2);
    }
    return fn();                 // 20261014 ZJH 最后再看一次
}

// 20261014 ZJH 曝光现值
double exposureOf(SolutionAssembler& sa, const QString& strCam) {
    QVariant v;
    QString strErr;
    REQUIRE_MESSAGE(sa.cameraFeature(strCam, QStringLiteral("ExposureTime"), &v, &strErr), strErr.toStdString());
    return v.toDouble();
}

}   // namespace

TEST_CASE("Q10c-T3 assembly definition: acqSequences per shot round-trip, only set ones are written, unknown shot keys and hardware sync are refused") {
    for (int n = 0; n <= kAsmMaxShot; ++n) CHECK(asmShotOfKey(asmShotKey(static_cast<AsmShot>(n))) == n);   // 20261014 ZJH 写法往返
    CHECK(asmShotOfKey(QStringLiteral("final")) == -1);
    AssemblyDef d;                                                          // 20261014 ZJH 缺省定义
    CHECK_FALSE(d.toJson().contains(QStringLiteral("acqSequences")));       // 20261014 ZJH 没设不写
    d.mapAcqSequences.insert(static_cast<int>(AsmShot::Target), QStringLiteral("双曝光"));
    d.mapAcqSequences.insert(static_cast<int>(AsmShot::Recheck), QStringLiteral("复检光"));
    QJsonObject o = d.toJson();                                             // 20261014 ZJH 写
    const QJsonObject oSeq = o.value(QStringLiteral("acqSequences")).toObject();
    CHECK(oSeq.size() == 2);
    CHECK(oSeq.value(QStringLiteral("target")).toString() == QStringLiteral("双曝光"));
    CHECK(oSeq.value(QStringLiteral("recheck")).toString() == QStringLiteral("复检光"));
    AssemblyDef back;                                                       // 20261014 ZJH 读回
    QString strErr;
    REQUIRE_MESSAGE(AssemblyDef::fromJson(o, &back, &strErr), strErr.toStdString());
    CHECK(back.mapAcqSequences == d.mapAcqSequences);
    CHECK(back.acqSequenceOf(AsmShot::Target) == QStringLiteral("双曝光"));
    CHECK(back.acqSequenceOf(AsmShot::Object).isEmpty());
    CHECK_FALSE(back.extra.contains(QStringLiteral("acqSequences")));       // 20261014 ZJH 认识的键不进 extra

    o.insert(QStringLiteral("acqSequences"), QJsonObject{{QStringLiteral("object"), QString()}});   // 20261014 ZJH 空串 = 没设
    REQUIRE(AssemblyDef::fromJson(o, &back, &strErr));
    CHECK(back.mapAcqSequences.isEmpty());
    o.insert(QStringLiteral("acqSequences"), QJsonObject{{QStringLiteral("final"), QStringLiteral("x")}});   // 20261014 ZJH 认不得的阶段
    CHECK_FALSE(AssemblyDef::fromJson(o, &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("final")));
    o.insert(QStringLiteral("acqSequences"), QJsonObject{{QStringLiteral("target"), 3}});   // 20261014 ZJH 值不是文字
    CHECK_FALSE(AssemblyDef::fromJson(o, &back, &strErr));

    d.sync.bIo = true;                                                      // 20261014 ZJH 硬触发同步 + 序列：拒（裁定 Q10c-R7）
    d.sync.strDevice = QStringLiteral("IO1");
    CHECK_FALSE(d.validate(&strErr));
    CHECK(strErr.contains(QStringLiteral("双曝光")));
}

TEST_CASE("Q10c-T3 capture requests carry the shot's sequence and the position name as image name") {
    // 20261014 ZJH 一个点（目标1 / 对象1 都在相机1），拍目标用「双曝光」，拍对象没设
    AsmStepRig rig([](AsmVirtualScene& s) { s.setupPoints(1, 0.3, -0.2, 0.8); },
                   QVector<AsmRigPos>{
                       [] { AsmRigPos p; p.strName = QStringLiteral("目标1"); p.strCamera = QStringLiteral("相机1"); p.nCam = 1;
                            p.eRole = AsmRole::Target; p.nPoint = 1; p.nScenePoint = 1; p.bTargetMark = true; return p; }(),
                       [] { AsmRigPos p; p.strName = QStringLiteral("对象1"); p.strCamera = QStringLiteral("相机1"); p.nCam = 1;
                            p.eRole = AsmRole::Object; p.nPoint = 1; p.nScenePoint = 1; p.bTargetMark = false; return p; }()},
                   true, qal::StageParam{}, [](AssemblyDef& d) { d.mapAcqSequences.insert(static_cast<int>(AsmShot::Target), QStringLiteral("双曝光")); });
    rig.run(AsmAction::Target);                                             // 20261014 ZJH 拍目标
    QVector<qal::PosRequest> vecReq = rig.pPort->lastRequests();
    REQUIRE_FALSE(vecReq.isEmpty());
    for (const qal::PosRequest& q : vecReq) {
        CHECK(q.strAcqSequence == QStringLiteral("双曝光"));
        CHECK(q.strImage == QStringLiteral("目标1"));                       // 20261014 ZJH 图像名 = 位置名
    }
    rig.run(AsmAction::Object);                                             // 20261014 ZJH 拍对象：没设序列
    vecReq = rig.pPort->lastRequests();
    REQUIRE_FALSE(vecReq.isEmpty());
    for (const qal::PosRequest& q : vecReq) {
        CHECK(q.strAcqSequence.isEmpty());
        CHECK(q.strImage == QStringLiteral("对象1"));
    }
}

TEST_CASE("Q10c-T3 position port runs the sequence: two positions on one camera get their own exposure, a camera without a lane shoots once, exposure rolls back") {
    REQUIRE(HalconEngine::init(nullptr));
    GrayBox box;                                                            // 20261014 ZJH 回调写入目标声明在装配器之前
    SolutionAssembler assembler(seqRegistry(), &seqCamHost());
    assembler.setIoHost(&seqIoHost());
    const Solution sol = seqSolution();
    QString strErr;
    SimCameraConfig camTemplate;
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), strErr.toStdString());
    assembler.setPublisher(box.publisher());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    quartz::app::AssemblerPositionPort port;                                // 20261014 ZJH 被测
    quartz::app::AcqRunInput tpl;                                           // 20261014 ZJH 执行模板
    REQUIRE_MESSAGE(quartz::app::acqRunInputOf(sol, QStringLiteral("双曝光"), &tpl, &strErr), strErr.toStdString());
    quartz::app::AcqRunInput tplBad;                                        // 20261014 ZJH 半路会失败的序列（假 IO 只有 4 路光源，通道 9 设不上）
    REQUIRE_MESSAGE(quartz::app::acqRunInputOf(sol, QStringLiteral("灯坏"), &tplBad, &strErr), strErr.toStdString());
    port.setAcqSequences({{QStringLiteral("双曝光"), tpl}, {QStringLiteral("灯坏"), tplBad}});
    port.open(&assembler);
    const std::atomic<bool> bStop{false};
    QVector<qal::PosRequest> vecReq{seqReq(0, QStringLiteral("位置A"), QStringLiteral("双曝光"), QStringLiteral("位置A")),
                                    seqReq(1, QStringLiteral("位置B"), QStringLiteral("双曝光"), QStringLiteral("位置B")),
                                    seqReq(2, QStringLiteral("位置C"), QStringLiteral("双曝光"), QStringLiteral("位置C"))};
    QVector<qal::PosResult> vecRes;
    REQUIRE_MESSAGE(port.snapAndSearch(vecReq, &vecRes, bStop, 3000, &strErr), strErr.toStdString());
    REQUIRE(vecRes.size() == 3);
    for (const qal::PosResult& r : vecRes) {
        INFO(r.strErr.toStdString());
        CHECK(r.eSnap == qal::PosSnapStatus::Ok);
        CHECK(r.nTrigUs > 0);
        CHECK(r.nFrameTsUs >= r.nTrigUs);                                   // 20261014 ZJH 帧不早于自己那张图的戳
    }
    CHECK(vecRes[1].nTrigUs > vecRes[0].nFrameTsUs);                        // 20261014 ZJH B 那张在 A 的帧到了之后才戳（同一台相机按序）
    REQUIRE(waitFor([&] { return box.grayOf(QStringLiteral("位置A")) >= 0 && box.grayOf(QStringLiteral("位置B")) >= 0 && box.grayOf(QStringLiteral("位置C")) >= 0; }, 3000));
    CHECK(box.grayOf(QStringLiteral("位置A")) == 20);                       // 20261014 ZJH 50 × 2000 / 5000
    CHECK(box.grayOf(QStringLiteral("位置B")) == 100);                      // 20261014 ZJH 50 × 10000 / 5000
    CHECK(box.grayOf(QStringLiteral("位置C")) == 50);                       // 20261014 ZJH 序列里没有 Cam2：按方案曝光（缺省 5000）基本拍一张
    CHECK(exposureOf(assembler, QStringLiteral("Cam1")) == 3000.0);         // 20261014 ZJH 执行完回到方案值
    int nLevel = -1;                                                        // 20261014 ZJH 光源回滚
    REQUIRE(assembler.ioDevice(QStringLiteral("IO1"))->getLight(0, &nLevel, &strErr));
    CHECK(nLevel == 0);

    // 20261014 ZJH 位置名对不上：取这台相机通道的第一张（位置A 那张，亮度 20），不拒
    QVector<qal::PosRequest> vecOdd{seqReq(0, QStringLiteral("位置B"), QStringLiteral("双曝光"), QStringLiteral("没有这张"))};
    REQUIRE_MESSAGE(port.snapAndSearch(vecOdd, &vecRes, bStop, 3000, &strErr), strErr.toStdString());
    CHECK(vecRes[0].eSnap == qal::PosSnapStatus::Ok);
    REQUIRE(waitFor([&] { return box.grayOf(QStringLiteral("位置B")) == 20; }, 3000));

    // 20261014 ZJH 一拍里序列名不一致：整拍拒；没装配的序列：整拍拒
    QVector<qal::PosRequest> vecMixed{seqReq(0, QStringLiteral("位置A"), QStringLiteral("双曝光"), QStringLiteral("位置A")),
                                      seqReq(1, QStringLiteral("位置C"), QString(), QStringLiteral("位置C"))};
    CHECK_FALSE(port.snapAndSearch(vecMixed, &vecRes, bStop, 3000, &strErr));
    REQUIRE(vecRes.size() == 2);
    CHECK(vecRes[0].eSnap == qal::PosSnapStatus::Rejected);
    CHECK(vecRes[1].eSnap == qal::PosSnapStatus::Rejected);
    QVector<qal::PosRequest> vecNone{seqReq(0, QStringLiteral("位置A"), QStringLiteral("没装配"), QStringLiteral("位置A"))};
    CHECK_FALSE(port.snapAndSearch(vecNone, &vecRes, bStop, 3000, &strErr));
    CHECK(vecRes[0].eSnap == qal::PosSnapStatus::Rejected);
    CHECK(vecRes[0].strErr.contains(QStringLiteral("没装配")));
    // 20261014 ZJH 序列半路失败（设光源失败）：相机通道在屏障上被放开，位置A 那张没拍到——拒并点名，不挂到总超时
    QVector<qal::PosRequest> vecBadLight{seqReq(0, QStringLiteral("位置A"), QStringLiteral("灯坏"), QStringLiteral("位置A"))};
    CHECK_FALSE(port.snapAndSearch(vecBadLight, &vecRes, bStop, 3000, &strErr));
    REQUIRE(vecRes.size() == 1);
    CHECK(vecRes[0].eSnap == qal::PosSnapStatus::Rejected);
    CHECK(vecRes[0].strErr.contains(QStringLiteral("没拍到")));
    port.close();
    assembler.stopAll();
}

TEST_CASE("Q10c-T3 composition root: a referenced sequence must exist and be usable; a usable one goes to the port and a target shot runs through it") {
    REQUIRE(HalconEngine::init(nullptr));
    quartz::test::AsmImageRig rig(1);                                       // 20261014 ZJH 一个点：目标1 / 对象1 都在相机1
    QJsonObject jSeqs;                                                      // 20261014 ZJH 方案采集段的两条序列
    jSeqs.insert(QStringLiteral("好"), QJsonDocument::fromJson(R"({"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "相机1",
        "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "目标1"}}]}]})").object());
    jSeqs.insert(QStringLiteral("坏"), QJsonDocument::fromJson(R"({"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "没有的相机",
        "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "目标1"}}]}]})").object());
    rig.sol.acquisition.insert(QStringLiteral("sequences"), jSeqs);
    QString strErr;
    // 20261014 ZJH 拍目标引用某条序列（写回方案里的装配工位）
    const auto fnUse = [&](const QString& strName) {
        StationDef* pSt = rig.sol.station(QStringLiteral("装配1"));
        REQUIRE(pSt != nullptr);
        AssemblyDef d;
        REQUIRE(assemblyDefOf(*pSt, &d, &strErr));
        d.mapAcqSequences.insert(static_cast<int>(AsmShot::Target), strName);
        storeAssemblyDef(pSt, d);
    };
    // 20261014 ZJH 装一遍（不跑），交回组合根 build 成没成
    const auto fnBuild = [&]() -> bool {
        if (rig.pAsm) rig.pAsm->beforeTeardown();                          // 20261014 ZJH 上一遍先拆：组合根挂着装配器的钩子，先拆组合根再换装配器（同夹具析构）
        rig.pAsm.reset();
        rig.pSa.reset();
        rig.pSa = std::make_unique<SolutionAssembler>(rig.registry);
        rig.pAsm = std::make_unique<quartz::app::AssemblyAssembler>(rig.pDir);
        rig.pAsm->setDataRoot(rig.strRoot);
        REQUIRE_MESSAGE(rig.pAsm->prepare(rig.sol, &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(rig.pSa->build(rig.sol, SimCameraConfig(), &strErr), strErr.toStdString());
        strErr.clear();
        return rig.pAsm->build(rig.sol, *rig.pSa, &strErr);
    };
    fnUse(QStringLiteral("坏"));                                            // 20261014 ZJH 不可用（相机不在方案）：装配期拒、点名
    CHECK_FALSE(fnBuild());
    CHECK(strErr.contains(QStringLiteral("坏")));
    CHECK(strErr.contains(QStringLiteral("没有的相机")));
    fnUse(QStringLiteral("没这条"));                                        // 20261014 ZJH 方案里没有：装配期拒、点名
    CHECK_FALSE(fnBuild());
    CHECK(strErr.contains(QStringLiteral("没这条")));
    fnUse(QStringLiteral("好"));                                            // 20261014 ZJH 可用：交给端口
    REQUIRE_MESSAGE(fnBuild(), strErr.toStdString());
    CHECK(rig.pAsm->acqSequenceNames() == QStringList{QStringLiteral("好")});
    REQUIRE_MESSAGE(rig.pSa->startAll(&strErr), strErr.toStdString());
    REQUIRE_MESSAGE(rig.pAsm->start(&strErr), strErr.toStdString());
    const AsmCompletion c = rig.fire(AsmAction::Target);                    // 20261014 ZJH 拍目标经序列取图，照常完成
    INFO(c.strErr.toStdString());
    CHECK(c.bOk);
    CHECK(c.eErr == AsmErr::None);
}
