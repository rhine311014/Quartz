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
