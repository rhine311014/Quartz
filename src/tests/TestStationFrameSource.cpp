// 20260909 ZJH U1-e A（设计 §3.1/§3.6）：frameSourceOf 是「这个工位的图从哪来」的唯一判据，装配器（要不要
// 建相机、要不要建节拍器）与运行画面（相机 chip 写什么）都只问它。纯函数、不碰线程/相机/HALCON，本用例
// 只需要 StationDef 这一个数据结构。守三件事：三种来源各自认得出、fps 缺省与读取、没有图像源节点退回相机
#include <doctest/doctest.h>
#include "StationFrameSource.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using namespace quartz::vision;

namespace {

// 20260909 ZJH 造一个只有一个图像源节点的工位。走 StationDef::fromJson 而不是手搭结构体：队列/触发的缺省值
// 与真方案一致，且能顺带证明「方案文件里这么写就是这个效果」——本函数的入参就是方案 JSON 里 params 那一段
StationDef makeStationWithImageSource(const QJsonObject& params) {
    QJsonObject node;
    node.insert(QStringLiteral("name"), QStringLiteral("图像源"));
    node.insert(QStringLiteral("type"), QStringLiteral("ImageSource"));
    node.insert(QStringLiteral("params"), params);
    QJsonObject flow;
    flow.insert(QStringLiteral("nodes"), QJsonArray{node});
    flow.insert(QStringLiteral("edges"), QJsonArray{});
    QJsonObject o;
    o.insert(QStringLiteral("name"), QStringLiteral("工位1"));
    o.insert(QStringLiteral("cameras"), QJsonArray{QStringLiteral("Sim1")});
    o.insert(QStringLiteral("flow"), flow);
    StationDef def;
    QString strErr;
    REQUIRE_MESSAGE(def.fromJson(o, &strErr), strErr.toStdString());
    return def;
}

}

TEST_CASE("StationFrameSource: 三种来源识别、fps 缺省与读取、无图像源节点退回相机") {
    SUBCASE("source 缺键（老方案）→ 相机采集") {
        const StationFrameSource src = frameSourceOf(makeStationWithImageSource(QJsonObject{{QStringLiteral("toGray"), true}}));
        CHECK(src.kind == FrameSourceKind::Camera);
    }
    SUBCASE("source=camera → 相机采集") {
        const StationFrameSource src = frameSourceOf(makeStationWithImageSource(QJsonObject{{QStringLiteral("source"), QStringLiteral("camera")}}));
        CHECK(src.kind == FrameSourceKind::Camera);
    }
    SUBCASE("source=file → 文件来源，节点名点得出，fps 缺省 10") {
        const StationFrameSource src = frameSourceOf(makeStationWithImageSource(QJsonObject{{QStringLiteral("source"), QStringLiteral("file")}}));
        CHECK(src.kind == FrameSourceKind::File);
        CHECK(src.strNode == QStringLiteral("图像源"));
        CHECK(src.dFps == doctest::Approx(10.0));
    }
    SUBCASE("source=folder → 文件夹来源，fps 读方案里写的值") {
        QJsonObject params;
        params.insert(QStringLiteral("source"), QStringLiteral("folder"));
        params.insert(QStringLiteral("fps"), 25.0);
        const StationFrameSource src = frameSourceOf(makeStationWithImageSource(params));
        CHECK(src.kind == FrameSourceKind::Folder);
        CHECK(src.dFps == doctest::Approx(25.0));
    }
    SUBCASE("fps 越界/非法：钳进 [0.1,200]，0 与负数退回缺省 10") {
        QJsonObject params;
        params.insert(QStringLiteral("source"), QStringLiteral("file"));
        params.insert(QStringLiteral("fps"), 1000.0);
        CHECK(frameSourceOf(makeStationWithImageSource(params)).dFps == doctest::Approx(200.0));
        params.insert(QStringLiteral("fps"), 0.0);   // 20260909 ZJH 0 fps = 永不出帧，工位会安静地不工作，必须退回缺省而不是照单全收
        CHECK(frameSourceOf(makeStationWithImageSource(params)).dFps == doctest::Approx(10.0));
        params.insert(QStringLiteral("fps"), -5.0);
        CHECK(frameSourceOf(makeStationWithImageSource(params)).dFps == doctest::Approx(10.0));
    }
    SUBCASE("流程里没有图像源节点 → 相机采集") {
        StationDef def;
        QString strErr;
        REQUIRE(def.fromJson(QJsonDocument::fromJson(R"({
            "name": "工位1", "cameras": ["Sim1"],
            "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}
        })").object(), &strErr));
        const StationFrameSource src = frameSourceOf(def);
        CHECK(src.kind == FrameSourceKind::Camera);
        CHECK(src.strNode.isEmpty());
    }
    SUBCASE("多个图像源节点：取第一个（书写顺序最靠前的那个）") {
        StationDef def;
        QString strErr;
        REQUIRE(def.fromJson(QJsonDocument::fromJson(R"({
            "name": "工位1", "cameras": ["Sim1"],
            "flow": {"nodes": [
                {"name": "源A", "type": "ImageSource", "params": {"source": "file", "fps": 5.0}},
                {"name": "源B", "type": "ImageSource", "params": {"source": "camera"}}
            ], "edges": []}
        })").object(), &strErr));
        const StationFrameSource src = frameSourceOf(def);
        CHECK(src.kind == FrameSourceKind::File);
        CHECK(src.strNode == QStringLiteral("源A"));
        CHECK(src.dFps == doctest::Approx(5.0));
    }
}

// 20261111 ZJH 多图像源工位的「路」：imageSourceRoutesOf 的取舍。两个文件夹源算多源且按流程顺序（不是节点名排序）；
// 单源、相机来源在前、其中一个停用只剩一个、装配工位都交空表；路的帧标签与判别
TEST_CASE("imageSourceRoutesOf: two or more enabled file/folder sources are routes in flow order; single source, camera first, one disabled leaving one, and assembly stations give none") {
    // 20261111 ZJH 用方案 JSON 造工位：节点名故意让「名字排序」与「流程顺序」不一致（Z 源在前、A 源在后）
    auto fnMake = [](const char* szJson) {
        StationDef def;   // 20261111 ZJH 造出来的工位
        QString strErr;   // 20261111 ZJH 解析失败的原因
        REQUIRE_MESSAGE(def.fromJson(QJsonDocument::fromJson(szJson).object(), &strErr), strErr.toStdString());
        return def;       // 20261111 ZJH 交回
    };
    SUBCASE("two folder sources: routes in flow order, not sorted by name") {
        const StationDef def = fnMake(R"({"name": "工位1", "flow": {"nodes": [
            {"name": "Z源", "type": "ImageSource", "params": {"source": "folder"}},
            {"name": "检测", "type": "Template", "params": {}},
            {"name": "A源", "type": "ImageSource", "params": {"source": "file"}}
        ], "edges": []}})");
        CHECK(imageSourceRoutesOf(def) == QStringList{QStringLiteral("Z源"), QStringLiteral("A源")});   // 20261111 ZJH 文件与文件夹混着算，流程顺序
    }
    SUBCASE("a single file source: no routes") {
        const StationDef def = fnMake(R"({"name": "工位1", "flow": {"nodes": [
            {"name": "源", "type": "ImageSource", "params": {"source": "file"}}], "edges": []}})");
        CHECK(imageSourceRoutesOf(def).isEmpty());
    }
    SUBCASE("camera source first: no routes even when a later source is a folder") {
        const StationDef def = fnMake(R"({"name": "工位1", "cameras": ["Sim1"], "flow": {"nodes": [
            {"name": "源A", "type": "ImageSource", "params": {"source": "camera"}},
            {"name": "源B", "type": "ImageSource", "params": {"source": "folder"}},
            {"name": "源C", "type": "ImageSource", "params": {"source": "folder"}}], "edges": []}})");
        CHECK(imageSourceRoutesOf(def).isEmpty());   // 20261111 ZJH 混合来源不在本次范围：frameSourceOf 说是相机，就是相机工位
    }
    SUBCASE("one of two sources disabled: only one left, no routes") {
        const StationDef def = fnMake(R"({"name": "工位1", "flow": {"nodes": [
            {"name": "源A", "type": "ImageSource", "params": {"source": "folder"}},
            {"name": "源B", "type": "ImageSource", "enabled": false, "params": {"source": "folder"}}], "edges": []}})");
        CHECK(imageSourceRoutesOf(def).isEmpty());
    }
    SUBCASE("a disabled source in the middle is skipped, three sources leave two routes") {
        const StationDef def = fnMake(R"({"name": "工位1", "flow": {"nodes": [
            {"name": "源A", "type": "ImageSource", "params": {"source": "folder"}},
            {"name": "源B", "type": "ImageSource", "enabled": false, "params": {"source": "folder"}},
            {"name": "源C", "type": "ImageSource", "params": {"source": "file"}}], "edges": []}})");
        CHECK(imageSourceRoutesOf(def) == QStringList{QStringLiteral("源A"), QStringLiteral("源C")});
    }
    SUBCASE("assembly station: no routes") {
        StationDef def = fnMake(R"({"name": "装配", "assembly": {}, "flow": {"nodes": [
            {"name": "源A", "type": "ImageSource", "params": {"source": "folder"}},
            {"name": "源B", "type": "ImageSource", "params": {"source": "folder"}}], "edges": []}})");
        REQUIRE(isAssemblyStation(def));   // 20261111 ZJH 夹具自检：确实是装配工位
        CHECK(imageSourceRoutesOf(def).isEmpty());
    }
    // 20261111 ZJH 多图像源评审 L5：第一个图像源停用——frameSourceOf、imageSourceRoutesOf、enabledImageSourcesOf 认的第一路是同一个（第一个启用的）
    SUBCASE("first source disabled: the first route is the first enabled source everywhere") {
        const StationDef def = fnMake(R"({"name": "工位1", "flow": {"nodes": [
            {"name": "源A", "type": "ImageSource", "enabled": false, "params": {"source": "folder"}},
            {"name": "源B", "type": "ImageSource", "params": {"source": "folder"}},
            {"name": "源C", "type": "ImageSource", "params": {"source": "folder"}}], "edges": []}})");
        CHECK(enabledImageSourcesOf(def.flow) == QStringList{QStringLiteral("源B"), QStringLiteral("源C")});
        CHECK(imageSourceRoutesOf(def) == QStringList{QStringLiteral("源B"), QStringLiteral("源C")});
        CHECK(frameSourceOf(def).strNode == QStringLiteral("源B"));   // 20261111 ZJH 认定来源的是第一个启用的，不是停用的源A
    }
    SUBCASE("no source enabled: frameSourceOf falls back to the first source as before") {
        const StationDef def = fnMake(R"({"name": "工位1", "flow": {"nodes": [
            {"name": "源A", "type": "ImageSource", "enabled": false, "params": {"source": "folder"}}], "edges": []}})");
        CHECK(enabledImageSourcesOf(def.flow).isEmpty());
        CHECK(frameSourceOf(def).strNode == QStringLiteral("源A"));
        CHECK(frameSourceOf(def).kind == FrameSourceKind::Folder);
    }
    SUBCASE("route frame tag round trip") {
        CHECK(routeFrameTag(QStringLiteral("源A")) == QStringLiteral("@route/源A"));
        CHECK(isRouteFrameTag(QStringLiteral("@route/源A")));
        CHECK_FALSE(isRouteFrameTag(QStringLiteral("源A")));
        CHECK_FALSE(isRouteFrameTag(QStringLiteral("Cam1")));
        CHECK_FALSE(isRouteFrameTag(QString()));
    }
}

// 20261111 ZJH 混合工位（相机来源 + 启用着的读盘图像源）的「读盘路」：diskRoutesOfCameraStation 的取舍。
// 相机来源且有相机时，按流程顺序交回启用的 file / folder 图像源（≥1 条就交）；纯相机、纯读盘、单源、停用的读盘源、对位工位都交空表
TEST_CASE("diskRoutesOfCameraStation: camera station with enabled file/folder sources gives them in flow order; pure camera, pure disk, single source, disabled disk source and assembly stations give none") {
    // 20261111 ZJH 用方案 JSON 造工位
    auto fnMake = [](const char* szJson) {
        StationDef def;   // 20261111 ZJH 造出来的工位
        QString strErr;   // 20261111 ZJH 解析失败的原因
        REQUIRE_MESSAGE(def.fromJson(QJsonDocument::fromJson(szJson).object(), &strErr), strErr.toStdString());
        return def;       // 20261111 ZJH 交回
    };
    SUBCASE("camera + one folder source: one disk route") {
        const StationDef def = fnMake(R"({"name": "工位1", "cameras": ["Sim1"], "flow": {"nodes": [
            {"name": "相机源", "type": "ImageSource", "params": {"source": "camera"}},
            {"name": "盘源", "type": "ImageSource", "params": {"source": "folder"}}], "edges": []}})");
        CHECK(diskRoutesOfCameraStation(def) == QStringList{QStringLiteral("盘源")});   // 20261111 ZJH 单条也交（相机路已占一格，读盘路再占一格）
    }
    SUBCASE("camera + two disk sources: both, in flow order not name order") {
        const StationDef def = fnMake(R"({"name": "工位1", "cameras": ["Sim1", "Sim2"], "flow": {"nodes": [
            {"name": "相机源", "type": "ImageSource", "params": {"source": "camera"}},
            {"name": "Z盘", "type": "ImageSource", "params": {"source": "file"}},
            {"name": "A盘", "type": "ImageSource", "params": {"source": "folder"}}], "edges": []}})");
        CHECK(diskRoutesOfCameraStation(def) == QStringList{QStringLiteral("Z盘"), QStringLiteral("A盘")});
    }
    SUBCASE("a second camera-source node is not a disk route") {
        const StationDef def = fnMake(R"({"name": "工位1", "cameras": ["Sim1", "Sim2"], "flow": {"nodes": [
            {"name": "相机源1", "type": "ImageSource", "params": {"source": "camera", "camera": "Sim1"}},
            {"name": "相机源2", "type": "ImageSource", "params": {"source": "camera", "camera": "Sim2"}},
            {"name": "盘源", "type": "ImageSource", "params": {"source": "file"}}], "edges": []}})");
        CHECK(diskRoutesOfCameraStation(def) == QStringList{QStringLiteral("盘源")});
    }
    SUBCASE("pure camera station (single and multi camera): none") {
        const StationDef def = fnMake(R"({"name": "工位1", "cameras": ["Sim1", "Sim2"], "flow": {"nodes": [
            {"name": "相机源1", "type": "ImageSource", "params": {"source": "camera"}},
            {"name": "相机源2", "type": "ImageSource", "params": {"source": "camera"}}], "edges": []}})");
        CHECK(diskRoutesOfCameraStation(def).isEmpty());
        const StationDef defNoSource = fnMake(R"({"name": "工位1", "cameras": ["Sim1"], "flow": {"nodes": [
            {"name": "检测", "type": "Template", "params": {}}], "edges": []}})");
        CHECK(diskRoutesOfCameraStation(defNoSource).isEmpty());
    }
    SUBCASE("pure disk station (single and multi source): none, those are imageSourceRoutesOf's business") {
        const StationDef def = fnMake(R"({"name": "工位1", "flow": {"nodes": [
            {"name": "源A", "type": "ImageSource", "params": {"source": "folder"}},
            {"name": "源B", "type": "ImageSource", "params": {"source": "folder"}}], "edges": []}})");
        CHECK(diskRoutesOfCameraStation(def).isEmpty());
        const StationDef defOne = fnMake(R"({"name": "工位1", "flow": {"nodes": [
            {"name": "源A", "type": "ImageSource", "params": {"source": "file"}}], "edges": []}})");
        CHECK(diskRoutesOfCameraStation(defOne).isEmpty());
    }
    SUBCASE("disabled disk source does not count") {
        const StationDef def = fnMake(R"({"name": "工位1", "cameras": ["Sim1"], "flow": {"nodes": [
            {"name": "相机源", "type": "ImageSource", "params": {"source": "camera"}},
            {"name": "盘源", "type": "ImageSource", "enabled": false, "params": {"source": "folder"}}], "edges": []}})");
        CHECK(diskRoutesOfCameraStation(def).isEmpty());
    }
    SUBCASE("camera source but the station has no camera: none") {
        const StationDef def = fnMake(R"({"name": "工位1", "flow": {"nodes": [
            {"name": "相机源", "type": "ImageSource", "params": {"source": "camera"}},
            {"name": "盘源", "type": "ImageSource", "params": {"source": "folder"}}], "edges": []}})");
        CHECK(diskRoutesOfCameraStation(def).isEmpty());
    }
    SUBCASE("assembly station: none") {
        const StationDef def = fnMake(R"({"name": "装配", "assembly": {}, "cameras": ["Sim1"], "flow": {"nodes": [
            {"name": "相机源", "type": "ImageSource", "params": {"source": "camera"}},
            {"name": "盘源", "type": "ImageSource", "params": {"source": "folder"}}], "edges": []}})");
        REQUIRE(isAssemblyStation(def));   // 20261111 ZJH 夹具自检
        CHECK(diskRoutesOfCameraStation(def).isEmpty());
    }
    SUBCASE("disk source first (reverse mix): station is a file station, not this function's business") {
        const StationDef def = fnMake(R"({"name": "工位1", "cameras": ["Sim1"], "flow": {"nodes": [
            {"name": "盘源", "type": "ImageSource", "params": {"source": "folder"}},
            {"name": "相机源", "type": "ImageSource", "params": {"source": "camera"}}], "edges": []}})");
        CHECK(diskRoutesOfCameraStation(def).isEmpty());
    }
}
