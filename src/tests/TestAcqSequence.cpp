// 20261014 ZJH Q10c-T1 采集序列的模型与校验（设计 docs/superpowers/specs/2026-10-14-quartz-q10c-acq-sequence-design.md §1–§3，
// 计划 docs/superpowers/plans/2026-10-14-q10c-acq-sequence.md）：MERLIC v2 序列文件原样读入与往返、Quartz 扩展（Io 通道、SetLight）、
// 读入点名到路径、六类问题各一、屏障死锁三种、方案采集段与相机参数集的读写往返、老方案不多出段
#include <doctest/doctest.h>
#include "AcqSequence.h"   // 被测
#include "CameraSpec.h"    // 被测：参数集
#include "Solution.h"      // 被测：采集段
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <string>

using namespace quartz::vision;

namespace {

// 20261014 ZJH 文本 → JSON 对象（用例里写序列文件用）
QJsonObject obj(const char* pszJson) {
    return QJsonDocument::fromJson(QByteArray(pszJson)).object();   // 20261014 ZJH 坏 JSON 得到空对象，用例会在后面的断言上露出来
}

// 20261014 ZJH 读一条序列（必须读得进）
AcqSequence parsed(const QJsonObject& o) {
    AcqSequence seq;                                                     // 20261014 ZJH 输出
    QString strErr;                                                      // 20261014 ZJH 读入错误
    const bool bOk = acqSequenceFromJson(QStringLiteral("seq"), o, &seq, &strErr);   // 20261014 ZJH 读
    INFO(strErr.toStdString());
    REQUIRE(bOk);                                                        // 20261014 ZJH 读不进就停：后面全取不到
    return seq;                                                          // 20261014 ZJH 交回
}

// 20261014 ZJH 读一条序列（必须读不进），交回错误文字
std::string parseError(const QJsonObject& o) {
    AcqSequence seq;                                                     // 20261014 ZJH 输出（不用）
    QString strErr;                                                      // 20261014 ZJH 读入错误
    CHECK_FALSE(acqSequenceFromJson(QStringLiteral("seq"), o, &seq, &strErr));   // 20261014 ZJH 要拒
    return strErr.toStdString();                                         // 20261014 ZJH 交回原因
}

// 20261014 ZJH 问题列表里有没有一条含某段文字的
bool hasProblem(const QStringList& lst, const QString& strPart) {
    for (const QString& s : lst) {
        if (s.contains(strPart)) return true;   // 20261014 ZJH 找到
    }
    return false;                               // 20261014 ZJH 没有
}

// 20261014 ZJH MERLIC 26.03 手册「采集序列示例」两图像源那一份（原样）
const char* s_pszMerlicTwo = R"({
  "$schema": "http://download.mvtec.com/acquisition-sequence-v2.0.schema.json",
  "Version": "2.0",
  "Lanes": [
    {"DeviceType": "ImageSource", "DeviceId": "TopCamera", "AlternativeParameterSet": null,
     "Actions": [
       {"Type": "AcquireImage", "Attributes": {"ImageName": "Image1"}},
       {"Type": "SetParameter", "Attributes": {"ParameterName": "[Consumer]exposure", "ParameterValue": 1000.0}},
       {"Type": "AcquireImage", "Attributes": {"ImageName": "Image3"}}]},
    {"DeviceType": "ImageSource", "DeviceId": "SideCamera", "AlternativeParameterSet": null,
     "Actions": [
       {"Type": "AcquireImage", "Attributes": {"ImageName": "Image2"}}]}
  ]
})";

// 20261014 ZJH MERLIC 26.03 手册「采集序列示例」三图像源那一份（手册原文第三条通道两处 "ParameterName": "Light" 后少逗号，
// 是坏 JSON；这里补上逗号，其余原样）：光源是第三条通道，靠三道屏障排「暗图 → 开灯 → 亮图 → 关灯」
const char* s_pszMerlicThree = R"({
  "$schema": "http://download.mvtec.com/acquisition-sequence-v2.0.schema.json",
  "Version": "2.0",
  "Lanes": [
    {"DeviceType": "ImageSource", "DeviceId": "TopCamera", "AlternativeParameterSet": null,
     "Actions": [
       {"Type": "AcquireImage", "Attributes": {"ImageName": "Image1"}},
       {"Type": "Barrier", "Attributes": {"BarrierName": "DarkImageReady"}},
       {"Type": "SetParameter", "Attributes": {"ParameterName": "[Consumer]exposure", "ParameterValue": 200.0}},
       {"Type": "Barrier", "Attributes": {"BarrierName": "LightOn"}},
       {"Type": "AcquireImage", "Attributes": {"ImageName": "Image2"}},
       {"Type": "Barrier", "Attributes": {"BarrierName": "LightImageReady"}}]},
    {"DeviceType": "ImageSource", "DeviceId": "SideCamera", "AlternativeParameterSet": null,
     "Actions": [
       {"Type": "Barrier", "Attributes": {"BarrierName": "LightOn"}},
       {"Type": "AcquireImage", "Attributes": {"ImageName": "ImageSide"}},
       {"Type": "Barrier", "Attributes": {"BarrierName": "LightImageReady"}}]},
    {"DeviceType": "ImageSource", "DeviceId": "Light", "AlternativeParameterSet": null,
     "Actions": [
       {"Type": "Barrier", "Attributes": {"BarrierName": "DarkImageReady"}},
       {"Type": "SetParameter", "Attributes": {"ParameterName": "Light", "ParameterValue": "On"}},
       {"Type": "Barrier", "Attributes": {"BarrierName": "LightOn"}},
       {"Type": "Barrier", "Attributes": {"BarrierName": "LightImageReady"}},
       {"Type": "SetParameter", "Attributes": {"ParameterName": "Light", "ParameterValue": "Off"}}]}
  ]
})";

// 20261014 ZJH 设计 §1 的样例：相机通道 + Quartz 扩展的 Io 通道（先开背光、等 5 ms、再放相机拍）
const char* s_pszQuartzIo = R"({
  "Version": "2.0",
  "Lanes": [
    {"DeviceType": "ImageSource", "DeviceId": "Cam1", "AlternativeParameterSet": "Back",
     "Actions": [
       {"Type": "SetParameter", "Attributes": {"ParameterName": "ExposureTime", "ParameterValue": 800, "ExcludeFromRollback": true}},
       {"Type": "Barrier", "Attributes": {"BarrierName": "BackLit"}},
       {"Type": "AcquireImage", "Attributes": {"ImageName": "Target1"}}]},
    {"DeviceType": "Io", "DeviceId": "IO1",
     "Actions": [
       {"Type": "SetLight", "Attributes": {"Channel": 2, "Level": 800}},
       {"Type": "Delay", "Attributes": {"Milliseconds": 5}},
       {"Type": "Barrier", "Attributes": {"BarrierName": "BackLit"}}]}
  ]
})";

// 20261014 ZJH 校验上下文：相机 Cam1 / Cam2（Cam1 有参数集 Back = {ExposureTime}、Wide = {Width}）+ IO 设备 IO1
AcqCheckContext ctxBasic() {
    AcqCheckContext ctx;                                                                    // 20261014 ZJH 新上下文
    ctx.lstCameras = {QStringLiteral("Cam1"), QStringLiteral("Cam2")};                      // 20261014 ZJH 两台相机
    ctx.mapParamSets[QStringLiteral("Cam1")][QStringLiteral("Back")] = {QStringLiteral("ExposureTime")};   // 20261014 ZJH 合法参数集
    ctx.mapParamSets[QStringLiteral("Cam1")][QStringLiteral("Wide")] = {QStringLiteral("Width")};          // 20261014 ZJH 含结构参数的参数集
    ctx.lstIoDevices = {QStringLiteral("IO1")};                                             // 20261014 ZJH 一台 IO 设备
    return ctx;                                                                             // 20261014 ZJH 交回
}

// 20261014 ZJH 只有屏障的一条通道（死锁用例用）
AcqLane barrierLane(const QString& strCam, const QStringList& lstBarriers) {
    AcqLane lane;                                     // 20261014 ZJH 新通道
    lane.strDevice = strCam;                          // 20261014 ZJH 相机名
    for (const QString& strName : lstBarriers) {      // 20261014 ZJH 逐个屏障
        AcqAction a;                                  // 20261014 ZJH 屏障动作
        a.eType = AcqActionType::Barrier;
        a.strBarrier = strName;
        lane.vecActions << a;
    }
    return lane;                                      // 20261014 ZJH 交回
}

}   // namespace

TEST_CASE("AcqSequence: MERLIC two-lane sample parses and round-trips unchanged") {
    const QJsonObject o = obj(s_pszMerlicTwo);                        // 20261014 ZJH 手册样例原文
    REQUIRE_FALSE(o.isEmpty());
    const AcqSequence seq = parsed(o);                                // 20261014 ZJH 读入
    REQUIRE(seq.vecLanes.size() == 2);                                // 20261014 ZJH 两条通道，顺序保持
    CHECK(seq.vecLanes[0].strDevice == QStringLiteral("TopCamera"));
    CHECK(seq.vecLanes[0].eDevice == AcqDeviceType::ImageSource);
    CHECK(seq.vecLanes[0].strParamSet.isEmpty());                     // 20261014 ZJH null = 主参数集
    REQUIRE(seq.vecLanes[0].vecActions.size() == 3);
    CHECK(seq.vecLanes[0].vecActions[1].eType == AcqActionType::SetParameter);
    CHECK(seq.vecLanes[0].vecActions[1].strParam == QStringLiteral("[Consumer]exposure"));
    CHECK(seq.vecLanes[0].vecActions[1].strValue == QStringLiteral("1000"));   // 20261014 ZJH 数字照 features 口径转文本（不出 1000.000000）
    CHECK_FALSE(seq.vecLanes[0].vecActions[1].bNoRollback);           // 20261014 ZJH 缺省回滚
    CHECK(acqImageNames(seq) == QStringList{QStringLiteral("Image1"), QStringLiteral("Image3"), QStringLiteral("Image2")});
    CHECK(acqSequenceToJson(seq) == o);                               // 20261014 ZJH 写回与原文相等（$schema 原样留、null 原样写）
}

TEST_CASE("AcqSequence: MERLIC three-lane sample is valid and does not deadlock") {
    const AcqSequence seq = parsed(obj(s_pszMerlicThree));            // 20261014 ZJH 手册样例（补逗号）
    AcqCheckContext ctx;                                              // 20261014 ZJH 三台「图像源」（光源在 MERLIC 里也算图像源）
    ctx.lstCameras = {QStringLiteral("TopCamera"), QStringLiteral("SideCamera"), QStringLiteral("Light")};
    for (const QString& strCam : ctx.lstCameras) ctx.mapCameraBrand.insert(strCam, QStringLiteral("GenICam"));   // 20261014 ZJH 评审 B-I6：MERLIC 的 [Consumer]exposure 走 HALCON 采集接口才认
    const QStringList lst = acqSequenceProblems(seq, ctx);            // 20261014 ZJH 校验
    INFO(lst.join(QStringLiteral(" | ")).toStdString());
    CHECK(lst.isEmpty());                                             // 20261014 ZJH 手册样例可用
    ctx.mapCameraBrand.insert(QStringLiteral("TopCamera"), QStringLiteral("Hik"));   // 20261014 ZJH 换成海康：认不得 [Consumer]exposure，点名该写的 SFNC 名
    const QStringList lstHik = acqSequenceProblems(seq, ctx);
    INFO(lstHik.join(QStringLiteral(" | ")).toStdString());
    CHECK(lstHik.size() == 1);
    CHECK(hasProblem(lstHik, QStringLiteral("ExposureTime")));
    CHECK(hasProblem(lstHik, QStringLiteral("Hik")));
    QString strWhy;                                                   // 20261014 ZJH 死锁原因
    CHECK_FALSE(acqBarrierDeadlock(seq, &strWhy));                    // 20261014 ZJH 三道屏障按序放得开
}

TEST_CASE("AcqSequence: Quartz Io lane with SetLight round-trips") {
    const QJsonObject o = obj(s_pszQuartzIo);                         // 20261014 ZJH 设计样例
    REQUIRE_FALSE(o.isEmpty());
    const AcqSequence seq = parsed(o);                                // 20261014 ZJH 读入
    REQUIRE(seq.vecLanes.size() == 2);
    CHECK(seq.vecLanes[0].strParamSet == QStringLiteral("Back"));     // 20261014 ZJH 备选参数集
    CHECK(seq.vecLanes[0].vecActions[0].bNoRollback);                 // 20261014 ZJH ExcludeFromRollback
    CHECK(seq.vecLanes[0].vecActions[0].strValue == QStringLiteral("800"));
    CHECK(seq.vecLanes[1].eDevice == AcqDeviceType::Io);              // 20261014 ZJH Quartz 扩展
    REQUIRE(seq.vecLanes[1].vecActions.size() == 3);
    CHECK(seq.vecLanes[1].vecActions[0].eType == AcqActionType::SetLight);
    CHECK(seq.vecLanes[1].vecActions[0].nChannel == 2);
    CHECK(seq.vecLanes[1].vecActions[0].nLevel == 800);
    CHECK(seq.vecLanes[1].vecActions[1].nDelayMs == 5);
    CHECK(acqSequenceToJson(seq) == o);                               // 20261014 ZJH 写回相等（Io 通道不写 AlternativeParameterSet）
    CHECK(acqSequenceProblems(seq, ctxBasic()).isEmpty());            // 20261014 ZJH 在上下文里可用
}

TEST_CASE("AcqSequence: sequence built in code writes MERLIC keys") {
    AcqSequence seq;                                                  // 20261014 ZJH 代码里拼的序列（没有原样 JSON 值）
    AcqLane lane;                                                     // 20261014 ZJH 一条相机通道
    lane.strDevice = QStringLiteral("Cam1");
    AcqAction a;                                                      // 20261014 ZJH 写参数
    a.eType = AcqActionType::SetParameter;
    a.strParam = QStringLiteral("Gain");
    a.strValue = QStringLiteral("3.5");
    lane.vecActions << a;
    seq.vecLanes << lane;
    const QJsonObject o = acqSequenceToJson(seq);                     // 20261014 ZJH 写
    CHECK(o.value(QStringLiteral("Version")).toString() == QStringLiteral("2.0"));
    const QJsonObject l = o.value(QStringLiteral("Lanes")).toArray().at(0).toObject();
    CHECK(l.value(QStringLiteral("DeviceType")).toString() == QStringLiteral("ImageSource"));
    CHECK(l.value(QStringLiteral("AlternativeParameterSet")).isNull());   // 20261014 ZJH 相机通道照 MERLIC 写 null
    const QJsonObject at = l.value(QStringLiteral("Actions")).toArray().at(0).toObject().value(QStringLiteral("Attributes")).toObject();
    CHECK(at.value(QStringLiteral("ParameterValue")).toString() == QStringLiteral("3.5"));   // 20261014 ZJH 没有原样值时写文本
    CHECK_FALSE(at.contains(QStringLiteral("ExcludeFromRollback")));  // 20261014 ZJH 缺省不写
    const AcqSequence back = parsed(o);                               // 20261014 ZJH 再读回
    CHECK(back.vecLanes[0].vecActions[0].strValue == QStringLiteral("3.5"));

    AcqLane io;                                                       // 20261014 ZJH 一条 IO 通道：光源排除回滚
    io.eDevice = AcqDeviceType::Io;
    io.strDevice = QStringLiteral("IO1");
    AcqAction light;                                                  // 20261014 ZJH 设光源
    light.eType = AcqActionType::SetLight;
    light.nChannel = 1;
    light.nLevel = 500;
    light.bNoRollback = true;
    io.vecActions << light;
    seq.vecLanes << io;
    const QJsonObject l2 = acqSequenceToJson(seq).value(QStringLiteral("Lanes")).toArray().at(1).toObject();   // 20261014 ZJH 第二条通道
    CHECK_FALSE(l2.contains(QStringLiteral("AlternativeParameterSet")));   // 20261014 ZJH IO 通道不写参数集
    const QJsonObject at2 = l2.value(QStringLiteral("Actions")).toArray().at(0).toObject().value(QStringLiteral("Attributes")).toObject();
    CHECK(at2.value(QStringLiteral("ExcludeFromRollback")).toBool());   // 20261014 ZJH 排除回滚写出
    CHECK(parsed(acqSequenceToJson(seq)).vecLanes[1].vecActions[0].bNoRollback);   // 20261014 ZJH 读回仍排除

    const AcqSequence seqMinor = parsed(obj(R"({"Version": "2.1", "Lanes": []})"));   // 20261014 ZJH 次版本号原样留
    CHECK(acqSequenceToJson(seqMinor).value(QStringLiteral("Version")).toString() == QStringLiteral("2.1"));
}

TEST_CASE("AcqSequence: parse rejects bad structure and names the path") {
    // 20261014 ZJH 主版本不是 2（MERLIC 5.x 的版本 1 文件）
    CHECK(parseError(obj(R"({"Version": "1.0", "Lanes": []})")).find("1.0") != std::string::npos);
    // 20261014 ZJH 没有 Lanes
    CHECK(parseError(obj(R"({"Version": "2.0"})")).find("Lanes") != std::string::npos);
    // 20261014 ZJH 设备种类认不得
    CHECK(parseError(obj(R"({"Lanes": [{"DeviceType": "Robot", "DeviceId": "R", "Actions": []}]})")).find("Lanes[0].DeviceType") != std::string::npos);
    // 20261014 ZJH 动作类型认不得（不忽略：忽略一个动作会悄悄改变时序）
    CHECK(parseError(obj(R"({"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "C", "Actions": [
        {"Type": "AcquireImage", "Attributes": {"ImageName": "a"}}, {"Type": "Wait", "Attributes": {}}]}]})")).find("Lanes[0].Actions[1].Type") != std::string::npos);
    // 20261014 ZJH 图像名不是字符串
    CHECK(parseError(obj(R"({"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "C", "Actions": [
        {"Type": "AcquireImage", "Attributes": {"ImageName": 3}}]}]})")).find("Lanes[0].Actions[0].Attributes.ImageName") != std::string::npos);
    // 20261014 ZJH 拼错的可选键（ExcludeFromRolback）拒，不悄悄回滚
    CHECK(parseError(obj(R"({"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "C", "Actions": [
        {"Type": "SetParameter", "Attributes": {"ParameterName": "Gain", "ParameterValue": 1, "ExcludeFromRolback": true}}]}]})")).find("ExcludeFromRolback") != std::string::npos);
    // 20261014 ZJH 参数值是对象
    CHECK(parseError(obj(R"({"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "C", "Actions": [
        {"Type": "SetParameter", "Attributes": {"ParameterName": "Gain", "ParameterValue": {"v": 1}}}]}]})")).find("ParameterValue") != std::string::npos);
    // 20261014 ZJH 延时不是整数
    CHECK(parseError(obj(R"({"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "C", "Actions": [
        {"Type": "Delay", "Attributes": {"Milliseconds": 2.5}}]}]})")).find("Milliseconds") != std::string::npos);
    // 20261014 ZJH ExcludeFromRollback 不是布尔
    CHECK(parseError(obj(R"({"Lanes": [{"DeviceType": "Io", "DeviceId": "IO1", "Actions": [
        {"Type": "SetLight", "Attributes": {"Channel": 0, "Level": 1, "ExcludeFromRollback": "yes"}}]}]})")).find("ExcludeFromRollback") != std::string::npos);
    // 20261014 ZJH 参数集名是数字
    CHECK(parseError(obj(R"({"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "C", "AlternativeParameterSet": 1, "Actions": []}]})")).find("AlternativeParameterSet") != std::string::npos);
}

TEST_CASE("AcqSequence: problems class 1 lanes and devices") {
    const AcqCheckContext ctx = ctxBasic();                                // 20261014 ZJH 上下文
    AcqSequence seqEmpty;                                                  // 20261014 ZJH 没有通道
    CHECK(acqSequenceProblems(seqEmpty, ctx).size() == 1);
    // 20261014 ZJH 通道没有动作 + 相机不在方案 + IO 设备不在方案 + 同一台相机两条通道
    const AcqSequence seq = parsed(obj(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": []},
        {"DeviceType": "ImageSource", "DeviceId": "CamX", "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "a"}}]},
        {"DeviceType": "Io", "DeviceId": "IOX", "Actions": [{"Type": "Delay", "Attributes": {"Milliseconds": 1}}]},
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "b"}}]}]})"));
    const QStringList lst = acqSequenceProblems(seq, ctx);                 // 20261014 ZJH 校验
    INFO(lst.join(QStringLiteral(" | ")).toStdString());
    CHECK(lst.size() == 4);                                                // 20261014 ZJH 四条全部列出
    CHECK(hasProblem(lst, QStringLiteral("CamX")));                        // 20261014 ZJH 点名不在方案的相机
    CHECK(hasProblem(lst, QStringLiteral("IOX")));                         // 20261014 ZJH 点名不在方案的 IO 设备
}

TEST_CASE("AcqSequence: problems class 2 image names and lane kinds") {
    const AcqSequence seq = parsed(obj(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [
            {"Type": "AcquireImage", "Attributes": {"ImageName": ""}},
            {"Type": "AcquireImage", "Attributes": {"ImageName": "Same"}},
            {"Type": "SetLight", "Attributes": {"Channel": 0, "Level": 10}}]},
        {"DeviceType": "ImageSource", "DeviceId": "Cam2", "Actions": [
            {"Type": "AcquireImage", "Attributes": {"ImageName": "Same"}}]},
        {"DeviceType": "Io", "DeviceId": "IO1", "Actions": [
            {"Type": "AcquireImage", "Attributes": {"ImageName": "Lit"}},
            {"Type": "SetParameter", "Attributes": {"ParameterName": "Gain", "ParameterValue": 1}}]}]})"));
    const QStringList lst = acqSequenceProblems(seq, ctxBasic());          // 20261014 ZJH 校验
    INFO(lst.join(QStringLiteral(" | ")).toStdString());
    CHECK(lst.size() == 5);                                                // 20261014 ZJH 空名、重名、相机通道 SetLight、IO 通道两种
    CHECK(hasProblem(lst, QStringLiteral("Same")));                        // 20261014 ZJH 点名重名的图像名
}

TEST_CASE("AcqSequence: problems class 3 structural and trigger parameters") {
    const AcqSequence seq = parsed(obj(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "AlternativeParameterSet": "Wide", "Actions": [
            {"Type": "SetParameter", "Attributes": {"ParameterName": "PixelFormat", "ParameterValue": "Mono8"}},
            {"Type": "SetParameter", "Attributes": {"ParameterName": "TriggerMode", "ParameterValue": "On"}},
            {"Type": "SetParameter", "Attributes": {"ParameterName": "", "ParameterValue": 1}},
            {"Type": "SetParameter", "Attributes": {"ParameterName": "ExposureTime", "ParameterValue": 500}},
            {"Type": "AcquireImage", "Attributes": {"ImageName": "a"}}]}]})"));
    const QStringList lst = acqSequenceProblems(seq, ctxBasic());          // 20261014 ZJH 校验
    INFO(lst.join(QStringLiteral(" | ")).toStdString());
    CHECK(lst.size() == 4);                                                // 20261014 ZJH 结构、触发、空名、参数集里的 Width；曝光可以改
    CHECK(hasProblem(lst, QStringLiteral("PixelFormat")));
    CHECK(hasProblem(lst, QStringLiteral("TriggerMode")));
    CHECK(hasProblem(lst, QStringLiteral("Width")));                       // 20261014 ZJH 参数集里的结构参数也拒
}

TEST_CASE("AcqSequence: problems class 4 parameter sets") {
    const AcqSequence seq = parsed(obj(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "AlternativeParameterSet": "Back", "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "a"}}]},
        {"DeviceType": "ImageSource", "DeviceId": "Cam2", "AlternativeParameterSet": "Back", "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "b"}}]},
        {"DeviceType": "Io", "DeviceId": "IO1", "AlternativeParameterSet": "Back", "Actions": [{"Type": "Delay", "Attributes": {"Milliseconds": 0}}]}]})"));
    const QStringList lst = acqSequenceProblems(seq, ctxBasic());          // 20261014 ZJH 校验
    INFO(lst.join(QStringLiteral(" | ")).toStdString());
    CHECK(lst.size() == 2);                                                // 20261014 ZJH Cam2 没有 Back；IO 通道不收参数集；Cam1 的 Back 可用
    CHECK(hasProblem(lst, QStringLiteral("Cam2")));
    CHECK(hasProblem(lst, QStringLiteral("IO 通道")));                    // 20261014 ZJH IO 通道那条说的是「IO 通道不能用参数集」，不是「相机上没有」
}

TEST_CASE("AcqSequence: problems class 5 ranges") {
    const AcqSequence seq = parsed(obj(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [
            {"Type": "Delay", "Attributes": {"Milliseconds": -1}},
            {"Type": "Delay", "Attributes": {"Milliseconds": 0}},
            {"Type": "Delay", "Attributes": {"Milliseconds": 10000}},
            {"Type": "Delay", "Attributes": {"Milliseconds": 10001}},
            {"Type": "Barrier", "Attributes": {"BarrierName": ""}},
            {"Type": "AcquireImage", "Attributes": {"ImageName": "a"}}]},
        {"DeviceType": "Io", "DeviceId": "IO1", "Actions": [
            {"Type": "SetLight", "Attributes": {"Channel": -1, "Level": 0}},
            {"Type": "SetLight", "Attributes": {"Channel": 0, "Level": 1000}},
            {"Type": "SetLight", "Attributes": {"Channel": 0, "Level": 1001}},
            {"Type": "SetLight", "Attributes": {"Channel": 0, "Level": -1}}]}]})"));
    const QStringList lst = acqSequenceProblems(seq, ctxBasic());          // 20261014 ZJH 校验
    INFO(lst.join(QStringLiteral(" | ")).toStdString());
    CHECK(lst.size() == 6);                                                // 20261014 ZJH -1 / 10001 ms、空屏障名、通道 -1、亮度 1001 / -1；边界值 0 / 10000 / 1000 收
    CHECK(hasProblem(lst, QStringLiteral("10001")));
    CHECK(hasProblem(lst, QStringLiteral("1001")));
}

TEST_CASE("AcqSequence: barrier deadlock crossed, unequal counts, single lane") {
    QString strWhy;                                                        // 20261014 ZJH 死锁原因
    AcqSequence seqCross;                                                  // 20261014 ZJH 交叉：一条先 X 后 Y，另一条先 Y 后 X
    seqCross.vecLanes << barrierLane(QStringLiteral("Cam1"), {QStringLiteral("X"), QStringLiteral("Y")})
                      << barrierLane(QStringLiteral("Cam2"), {QStringLiteral("Y"), QStringLiteral("X")});
    CHECK(acqBarrierDeadlock(seqCross, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("Cam1")));                        // 20261014 ZJH 点名卡住的两条通道
    CHECK(strWhy.contains(QStringLiteral("Cam2")));

    AcqSequence seqCount;                                                  // 20261014 ZJH 次数不等：一条两次 X，另一条一次
    seqCount.vecLanes << barrierLane(QStringLiteral("Cam1"), {QStringLiteral("X"), QStringLiteral("X")})
                      << barrierLane(QStringLiteral("Cam2"), {QStringLiteral("X")});
    strWhy.clear();
    CHECK(acqBarrierDeadlock(seqCount, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("X")));

    AcqSequence seqSingle;                                                 // 20261014 ZJH 单通道多屏障（同名两次）：没人可等，不算死锁
    seqSingle.vecLanes << barrierLane(QStringLiteral("Cam1"), {QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("X")})
                       << barrierLane(QStringLiteral("Cam2"), {});
    CHECK_FALSE(acqBarrierDeadlock(seqSingle, &strWhy));

    AcqSequence seqChain;                                                  // 20261014 ZJH 三条通道接力（X 在 1、2 之间，Y 在 2、3 之间）：放得开
    seqChain.vecLanes << barrierLane(QStringLiteral("Cam1"), {QStringLiteral("X")})
                      << barrierLane(QStringLiteral("Cam2"), {QStringLiteral("X"), QStringLiteral("Y")})
                      << barrierLane(QStringLiteral("Cam3"), {QStringLiteral("Y")});
    CHECK_FALSE(acqBarrierDeadlock(seqChain, &strWhy));

    AcqCheckContext ctx;                                                   // 20261014 ZJH 死锁进问题列表
    ctx.lstCameras = {QStringLiteral("Cam1"), QStringLiteral("Cam2")};
    const QStringList lst = acqSequenceProblems(seqCross, ctx);
    CHECK(lst.size() == 1);                                                // 20261014 ZJH 只有死锁这一条（只有屏障的通道不算「没有动作」）
}

TEST_CASE("AcqSequence: camera paramSets parse and reject bad values") {
    CameraSpec spec;                                                       // 20261014 ZJH 输出
    QString strErr;                                                        // 20261014 ZJH 错误
    REQUIRE(CameraSpec::fromJson(QStringLiteral("Cam1"), obj(R"({"features": {"ExposureTime": 1000},
        "paramSets": {"Back": {"ExposureTime": 800, "Gain": 2.5}, "Dark": {"ReverseX": true}}})"), &spec, &strErr));
    REQUIRE(spec.mapParamSets.size() == 2);                                // 20261014 ZJH 两个参数集
    CHECK(spec.mapParamSets.value(QStringLiteral("Back")).value(QStringLiteral("ExposureTime")) == QStringLiteral("800"));
    CHECK(spec.mapParamSets.value(QStringLiteral("Back")).value(QStringLiteral("Gain")) == QStringLiteral("2.5"));
    CHECK(spec.mapParamSets.value(QStringLiteral("Dark")).value(QStringLiteral("ReverseX")) == QStringLiteral("true"));
    CHECK(spec.mapFeatures.value(QStringLiteral("ExposureTime")) == QStringLiteral("1000"));   // 20261014 ZJH 主参数集不受影响

    CHECK_FALSE(CameraSpec::fromJson(QStringLiteral("Cam1"), obj(R"({"paramSets": []})"), &spec, &strErr));
    CHECK(strErr.contains(QStringLiteral("paramSets")));
    CHECK_FALSE(CameraSpec::fromJson(QStringLiteral("Cam1"), obj(R"({"paramSets": {"Back": 1}})"), &spec, &strErr));
    CHECK(strErr.contains(QStringLiteral("Back")));
    CHECK_FALSE(CameraSpec::fromJson(QStringLiteral("Cam1"), obj(R"({"paramSets": {"Back": {"Gain": null}}})"), &spec, &strErr));
    CHECK(strErr.contains(QStringLiteral("paramSets.Back.Gain")));         // 20261014 ZJH 点名到参数
}

TEST_CASE("AcqSequence: solution acquisition section round-trips and old solutions gain nothing") {
    // 20261014 ZJH 老方案（没有采集段）：存一次不多出 acquisition
    Solution solOld;                                                       // 20261014 ZJH 老方案
    QString strErr;                                                        // 20261014 ZJH 错误
    REQUIRE(solOld.fromJson(obj(R"({"version": 1, "name": "old", "stations": [], "cameras": {"Cam1": {}}})"), &strErr));
    const QJsonObject jOld = solOld.toJson();                              // 20261014 ZJH 写
    CHECK_FALSE(jOld.contains(QStringLiteral("acquisition")));
    CHECK(acqSequenceNames(solOld).isEmpty());

    // 20261014 ZJH 有采集段的方案：读写往返、按名取、带方案上下文校验
    QJsonObject jSol = obj(R"({"version": 1, "name": "seq", "stations": [],
        "cameras": {"Cam1": {"paramSets": {"Back": {"ExposureTime": 800}}}, "Cam2": {}},
        "io": {"devices": {"IO1": {"brand": "Fake", "device": "sim"}}}})");
    QJsonObject jSeqs;                                                     // 20261014 ZJH 两条序列
    jSeqs.insert(QStringLiteral("Lit"), obj(s_pszQuartzIo));               // 20261014 ZJH 可用
    jSeqs.insert(QStringLiteral("Bad"), obj(R"({"Lanes": []})"));          // 20261014 ZJH 读得进、不可用（没有通道）
    jSeqs.insert(QStringLiteral("Broken"), obj(R"({"Lanes": 3})"));        // 20261014 ZJH 读不进
    QJsonObject jAcq;                                                      // 20261014 ZJH 采集段
    jAcq.insert(QStringLiteral("sequences"), jSeqs);
    jSol.insert(QStringLiteral("acquisition"), jAcq);
    Solution sol;                                                          // 20261014 ZJH 新方案
    REQUIRE(sol.fromJson(jSol, &strErr));
    CHECK(sol.toJson().value(QStringLiteral("acquisition")).toObject() == jAcq);   // 20261014 ZJH 原样往返
    CHECK_FALSE(sol.extra.contains(QStringLiteral("acquisition")));                // 20261014 ZJH 进了专门的段，不在 extra
    CHECK(acqSequenceNames(sol) == QStringList{QStringLiteral("Bad"), QStringLiteral("Broken"), QStringLiteral("Lit")});   // 20261014 ZJH 升序

    AcqSequence seq;                                                       // 20261014 ZJH 按名取
    CHECK(acqSequenceOf(sol, QStringLiteral("Lit"), &seq, &strErr));
    CHECK(seq.strName == QStringLiteral("Lit"));
    CHECK_FALSE(acqSequenceOf(sol, QStringLiteral("None"), &seq, &strErr));        // 20261014 ZJH 没有这条
    CHECK(strErr.contains(QStringLiteral("None")));

    CHECK(acqSequenceProblemsIn(sol, QStringLiteral("Lit")).isEmpty());            // 20261014 ZJH 方案上下文里可用（Cam1 有 Back、IO1 在）
    CHECK(acqSequenceProblemsIn(sol, QStringLiteral("Bad")).size() == 1);          // 20261014 ZJH 没有通道
    CHECK(acqSequenceProblemsIn(sol, QStringLiteral("Broken")).size() == 1);       // 20261014 ZJH 读不进算一条
    CHECK(acqSequenceProblemsIn(sol, QStringLiteral("None")).size() == 1);         // 20261014 ZJH 没有这条算一条

    const AcqCheckContext ctx = acqCheckContextOf(sol);                            // 20261014 ZJH 上下文取自方案
    CHECK(ctx.lstCameras == QStringList{QStringLiteral("Cam1"), QStringLiteral("Cam2")});
    CHECK(ctx.mapParamSets.value(QStringLiteral("Cam1")).value(QStringLiteral("Back")) == QStringList{QStringLiteral("ExposureTime")});
    CHECK(ctx.lstIoDevices == QStringList{QStringLiteral("IO1")});
}

TEST_CASE("AcqSequence: MERLIC style parameter names map to SFNC; trigger ones refused everywhere; an IO device written as a camera gets a hint") {
    CHECK(acqSfncNameOf(QStringLiteral("[Consumer]exposure")) == QStringLiteral("ExposureTime"));   // 20261014 ZJH 评审 B-I6 EasyParams
    CHECK(acqSfncNameOf(QStringLiteral("[Consumer]trigger_delay")) == QStringLiteral("TriggerDelay"));
    CHECK(acqSfncNameOf(QStringLiteral("[Device]TriggerMode")) == QStringLiteral("TriggerMode"));   // 20261014 ZJH 别的模块：去前缀
    CHECK(acqSfncNameOf(QStringLiteral("Gain")) == QStringLiteral("Gain"));                         // 20261014 ZJH 普通写法原样
    CHECK(acqSfncNameOf(QStringLiteral("[Consumer")) == QStringLiteral("[Consumer"));               // 20261014 ZJH 括号不成对原样
    bool bPrefixed = false;
    acqSfncNameOf(QStringLiteral("[Consumer]gain"), &bPrefixed);
    CHECK(bPrefixed);
    AcqCheckContext ctx = ctxBasic();                                      // 20261014 ZJH Cam1 / Cam2 / IO1
    ctx.mapCameraBrand.insert(QStringLiteral("Cam1"), QStringLiteral("GenICam"));   // 20261014 ZJH Cam1 走 HALCON 采集接口
    ctx.mapCameraBrand.insert(QStringLiteral("Cam2"), QStringLiteral("Hik"));       // 20261014 ZJH Cam2 是海康插件
    ctx.mapParamSets[QStringLiteral("Cam1")][QStringLiteral("Trig")] = {QStringLiteral("[Consumer]trigger")};   // 20261014 ZJH 参数集里的触发参数
    const AcqSequence seq = parsed(obj(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "AlternativeParameterSet": "Trig", "Actions": [
            {"Type": "SetParameter", "Attributes": {"ParameterName": "[Consumer]exposure", "ParameterValue": 200}},
            {"Type": "SetParameter", "Attributes": {"ParameterName": "[Consumer]trigger", "ParameterValue": "on"}},
            {"Type": "SetParameter", "Attributes": {"ParameterName": "[Device]TriggerMode", "ParameterValue": "On"}},
            {"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}]},
        {"DeviceType": "ImageSource", "DeviceId": "Cam2", "Actions": [
            {"Type": "SetParameter", "Attributes": {"ParameterName": "[Consumer]gain", "ParameterValue": 2}},
            {"Type": "AcquireImage", "Attributes": {"ImageName": "B"}}]},
        {"DeviceType": "ImageSource", "DeviceId": "IO1", "Actions": [
            {"Type": "SetParameter", "Attributes": {"ParameterName": "Light", "ParameterValue": "On"}}]}]})"));
    const QStringList lst = acqSequenceProblems(seq, ctx);                 // 20261014 ZJH 校验
    INFO(lst.join(QStringLiteral(" | ")).toStdString());
    CHECK(lst.size() == 5);                                                // 20261014 ZJH 集里的触发、两个触发写法、海康认不得、IO 设备写成相机；GenICam 的曝光可用
    CHECK(hasProblem(lst, QStringLiteral("[Consumer]trigger 是触发参数")));
    CHECK(hasProblem(lst, QStringLiteral("[Device]TriggerMode 是触发参数")));
    CHECK(hasProblem(lst, QStringLiteral("改成 Gain")));                    // 20261014 ZJH 海康：点名该写的名字
    CHECK(hasProblem(lst, QStringLiteral("DeviceType 改成 Io")));            // 20261014 ZJH 光源写成相机：说怎么改
    CHECK_FALSE(hasProblem(lst, QStringLiteral("[Consumer]exposure")));     // 20261014 ZJH GenICam 相机的 EasyParams 照用
}

TEST_CASE("AcqSequence: light channel within the known light count of the IO device; unknown count not checked") {
    const AcqSequence seq = parsed(obj(R"({"Lanes": [
        {"DeviceType": "Io", "DeviceId": "IO1", "Actions": [
            {"Type": "SetLight", "Attributes": {"Channel": 3, "Level": 100}},
            {"Type": "SetLight", "Attributes": {"Channel": 4, "Level": 100}}]}]})"));
    AcqCheckContext ctx = ctxBasic();                                      // 20261014 ZJH 不知道路数：只核负数
    CHECK(acqSequenceProblems(seq, ctx).isEmpty());
    ctx.mapIoLights.insert(QStringLiteral("IO1"), 4);                      // 20261014 ZJH 装配好的 IO1 有 4 路光源（0–3）
    const QStringList lst = acqSequenceProblems(seq, ctx);
    INFO(lst.join(QStringLiteral(" | ")).toStdString());
    REQUIRE(lst.size() == 1);
    CHECK(lst[0].contains(QStringLiteral("光源路数 4")));
    CHECK(lst[0].contains(QStringLiteral("动作 2")));                       // 20261014 ZJH 点名第 2 个动作（通道 4）

    Solution sol;                                                          // 20261014 ZJH 方案层同一口径（acqSequenceProblemsIn 带路数）
    QString strErr;
    QJsonObject jSol = obj(R"({"version": 1, "name": "l", "stations": [], "cameras": {}, "io": {"devices": {"IO1": {"brand": "Fake", "device": "sim"}}}})");
    QJsonObject jSeqs;
    jSeqs.insert(QStringLiteral("灯"), acqSequenceToJson(seq));
    jSol.insert(QStringLiteral("acquisition"), QJsonObject{{QStringLiteral("sequences"), jSeqs}});
    REQUIRE(sol.fromJson(jSol, &strErr));
    CHECK(acqSequenceProblemsIn(sol, QStringLiteral("灯")).isEmpty());
    CHECK(acqSequenceProblemsIn(sol, QStringLiteral("灯"), {{QStringLiteral("IO1"), 4}}).size() == 1);
}

TEST_CASE("AcqSequence: a numeric Version is written back as it was; null Version refused") {
    const AcqSequence seqNum = parsed(obj(R"({"Version": 2.96, "Lanes": []})"));   // 20261014 ZJH 评审 A-M8：原来被格成 "3.0" 写回、再读被拒
    const QJsonValue jv = acqSequenceToJson(seqNum).value(QStringLiteral("Version"));
    CHECK(jv.isDouble());
    CHECK(jv.toDouble() == 2.96);
    CHECK(parsed(acqSequenceToJson(seqNum)).jvVersion.toDouble() == 2.96);   // 20261014 ZJH 再读照收
    const AcqSequence seqTwo = parsed(obj(R"({"Version": 2, "Lanes": []})"));
    CHECK(acqSequenceToJson(seqTwo).value(QStringLiteral("Version")).toDouble() == 2.0);   // 20261014 ZJH 数字 2 不改成字符串
    CHECK(acqSequenceToJson(seqTwo).value(QStringLiteral("Version")).isDouble());
    CHECK(parseError(obj(R"({"Version": null, "Lanes": []})")).find("Version") != std::string::npos);
    CHECK(parseError(obj(R"({"Version": 3.0, "Lanes": []})")).find("3") != std::string::npos);
}

// 20261014 ZJH 评审 B-m1：相机与 IO 设备同名（方案里两个段各有一个「Dev」）不算同一台设备的两条通道；同名同种照样点名
TEST_CASE("AcqSequence: a camera and an IO device with the same name are two devices; the same camera twice is still named") {
    AcqCheckContext ctx = ctxBasic();
    ctx.lstCameras << QStringLiteral("Dev");                               // 20261014 ZJH 相机 Dev
    ctx.lstIoDevices << QStringLiteral("Dev");                             // 20261014 ZJH IO 设备也叫 Dev
    const AcqSequence seq = parsed(obj(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Dev", "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "a"}}]},
        {"DeviceType": "Io", "DeviceId": "Dev", "Actions": [{"Type": "SetLight", "Attributes": {"Channel": 0, "Level": 100}}]}]})"));
    QStringList lst = acqSequenceProblems(seq, ctx);
    INFO(lst.join(QStringLiteral(" | ")).toStdString());
    CHECK(lst.isEmpty());                                                  // 20261014 ZJH 两台设备，不重复
    const AcqSequence seqTwice = parsed(obj(R"({"Lanes": [
        {"DeviceType": "Io", "DeviceId": "Dev", "Actions": [{"Type": "SetLight", "Attributes": {"Channel": 0, "Level": 100}}]},
        {"DeviceType": "Io", "DeviceId": "Dev", "Actions": [{"Type": "SetLight", "Attributes": {"Channel": 1, "Level": 100}}]}]})"));
    lst = acqSequenceProblems(seqTwice, ctx);
    REQUIRE(lst.size() == 1);                                              // 20261014 ZJH 同一台 IO 设备两条通道：点名
    CHECK(lst.first().contains(QStringLiteral("同一台设备")));
}
