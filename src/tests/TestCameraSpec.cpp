#include "CameraSpec.h"
#include <doctest/doctest.h>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>   // 20260929 ZJH M9 C4

using namespace quartz::vision;

static QJsonObject obj(const char* szJson) {
    return QJsonDocument::fromJson(QByteArray(szJson)).object();
}

TEST_CASE("缺 brand 即模拟相机，S1 的键一字不改地读出来") {
    CameraSpec spec; QString strErr;
    REQUIRE(CameraSpec::fromJson(QStringLiteral("Sim1"),
        obj(R"({"folder":"D:/img","fps":10,"loop":false,"startIndex":3})"), &spec, &strErr));
    CHECK(spec.isSim());
    CHECK(spec.strName == QStringLiteral("Sim1"));
    CHECK(spec.strFolder == QStringLiteral("D:/img"));
    CHECK(spec.dFps == doctest::Approx(10.0));
    CHECK_FALSE(spec.bLoop);
    CHECK(spec.nStartIndex == 3);
}

TEST_CASE("真相机段解析出品牌序列号与特征表") {
    CameraSpec spec; QString strErr;
    REQUIRE(CameraSpec::fromJson(QStringLiteral("Cam1"),
        obj(R"({"brand":"Hik","serial":"DA4634385","poolBlocks":8,"triggerLine":"Line2",
                "features":{"PixelFormat":"Mono8","ExposureTime":8000,"Gain":2.0}})"), &spec, &strErr));
    CHECK_FALSE(spec.isSim());
    CHECK(spec.strBrand == QStringLiteral("Hik"));
    CHECK(spec.strSerial == QStringLiteral("DA4634385"));
    CHECK(spec.nPoolBlocks == 8);
    CHECK(spec.strTriggerLine == QStringLiteral("Line2"));
    // 20260904 ZJH 数值必须按不带指数、不带多余零的形式转字符串：插件那侧是 atof/atoi，
    // "8e+03" 这种写法在部分厂商 SDK 的字符串接口上会被拒
    CHECK(spec.mapFeatures.value(QStringLiteral("ExposureTime")) == QStringLiteral("8000"));
    CHECK(spec.mapFeatures.value(QStringLiteral("Gain")) == QStringLiteral("2"));
    CHECK(spec.mapFeatures.value(QStringLiteral("PixelFormat")) == QStringLiteral("Mono8"));
}

TEST_CASE("布尔特征转成 On/Off 之外的原样字符串") {
    CameraSpec spec; QString strErr;
    REQUIRE(CameraSpec::fromJson(QStringLiteral("Cam1"),
        obj(R"({"brand":"Hik","features":{"ReverseX":true}})"), &spec, &strErr));
    CHECK(spec.mapFeatures.value(QStringLiteral("ReverseX")) == QStringLiteral("true"));
}

TEST_CASE("坏值被拒并给出人看得懂的原因") {
    CameraSpec spec; QString strErr;
    CHECK_FALSE(CameraSpec::fromJson(QStringLiteral("Cam1"), obj(R"({"brand":"Hik","poolBlocks":0})"), &spec, &strErr));
    CHECK(strErr.contains(QStringLiteral("poolBlocks")));
    strErr.clear();
    CHECK_FALSE(CameraSpec::fromJson(QStringLiteral("Cam1"), obj(R"({"brand":"Hik","features":[1,2]})"), &spec, &strErr));
    CHECK(strErr.contains(QStringLiteral("features")));
}

TEST_CASE("缺省值就是设计文档 D-S2-4 那一档") {
    CameraSpec spec; QString strErr;
    REQUIRE(CameraSpec::fromJson(QStringLiteral("Cam1"), obj(R"({"brand":"Hik"})"), &spec, &strErr));
    CHECK(spec.nPoolBlocks == 8);
    CHECK(spec.strTriggerLine == QStringLiteral("Line0"));
    CHECK(spec.dExpectedFps == doctest::Approx(0.0));
}

// 20260929 ZJH M9 C4（裁定 M9-g，先红后绿）：参数下发顺序
namespace {
QStringList orderText(const CameraSpec& spec) {
    QStringList lst;
    for (const QPair<QString, QString>& kv : spec.orderedFeatures()) lst << kv.first + QLatin1Char('=') + kv.second;
    return lst;
}
}

TEST_CASE("M9 C4 参数下发顺序：像素格式 → 偏移归零 → 宽高 → 偏移 → 其余按字母序；没有 ROI 键不插偏移归零") {
    CameraSpec spec;
    spec.mapFeatures.insert(QStringLiteral("Gain"), QStringLiteral("2"));
    spec.mapFeatures.insert(QStringLiteral("OffsetX"), QStringLiteral("16"));
    spec.mapFeatures.insert(QStringLiteral("Width"), QStringLiteral("1024"));
    spec.mapFeatures.insert(QStringLiteral("Height"), QStringLiteral("768"));
    spec.mapFeatures.insert(QStringLiteral("PixelFormat"), QStringLiteral("Mono12"));
    spec.mapFeatures.insert(QStringLiteral("ExposureTime"), QStringLiteral("8000"));
    CHECK(orderText(spec) == QStringList{QStringLiteral("PixelFormat=Mono12"), QStringLiteral("OffsetX=0"), QStringLiteral("OffsetY=0"),
                                         QStringLiteral("Width=1024"), QStringLiteral("Height=768"), QStringLiteral("OffsetX=16"),
                                         QStringLiteral("ExposureTime=8000"), QStringLiteral("Gain=2")});
    CameraSpec plain;
    plain.mapFeatures.insert(QStringLiteral("Gain"), QStringLiteral("2"));
    plain.mapFeatures.insert(QStringLiteral("ExposureTime"), QStringLiteral("8000"));
    CHECK(orderText(plain) == QStringList{QStringLiteral("ExposureTime=8000"), QStringLiteral("Gain=2")});
}

TEST_CASE("M9 C5 通用 GenICam 相机段：品牌判断忽略大小写；接口 / 设备 / 相机类型的缺省与解析；类型不对点名拒绝") {
    CameraSpec spec; QString strErr;
    REQUIRE(CameraSpec::fromJson(QStringLiteral("G1"),
        obj(R"({"brand":"genicam","serial":"SN1","interface":"File","device":"dev0","cameraType":"C:/img/a.png"})"), &spec, &strErr));
    CHECK(spec.isGenICam());
    CHECK_FALSE(spec.isSim());
    CHECK(spec.strInterface == QStringLiteral("File"));
    CHECK(spec.strDevice == QStringLiteral("dev0"));
    CHECK(spec.strCameraType == QStringLiteral("C:/img/a.png"));
    CameraSpec def;
    REQUIRE(CameraSpec::fromJson(QStringLiteral("G2"), obj(R"({"brand":"GenICam"})"), &def, &strErr));
    CHECK(def.strInterface == QStringLiteral("GenICamTL"));
    CHECK(def.strDevice.isEmpty());
    CHECK(def.strCameraType == QStringLiteral("default"));
    CameraSpec bad;
    CHECK_FALSE(CameraSpec::fromJson(QStringLiteral("G3"), obj(R"({"brand":"GenICam","interface":5})"), &bad, &strErr));
    CHECK(strErr.contains(QStringLiteral("interface")));
    CameraSpec hik;
    REQUIRE(CameraSpec::fromJson(QStringLiteral("C1"), obj(R"({"brand":"Hik"})"), &hik, &strErr));
    CHECK_FALSE(hik.isGenICam());
}
