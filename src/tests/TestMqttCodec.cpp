// 20261020 ZJH Q15d-P1 / P2 MQTT 插件纯逻辑的用例（设计 docs/superpowers/specs/2026-10-20-quartz-q15d-mqtt-design.md R2 / R4–R9，取舍 D-b）：
// 编解码按 MQTT 3.1.1 标准的字节写死（剩余长度边界、CONNECT / PUBLISH / 应答 / SUBSCRIBE / PING / DISCONNECT）、拆包与坏包；
// 工具头的 jsonDump；动作 JSON 转换、状态 / 配方 / 结果 / 错误的载荷、brief 抽取、参数校验
#include <doctest/doctest.h>
#include "CommPluginKit.h"   // 被测
#include "MqttCodec.h"       // 被测
#include "MqttProtocol.h"    // 被测

#include <string>
#include <vector>

namespace kit = quartz::commkit;
namespace mq = quartz::mqtt;
namespace mp = quartz::mqttplugin;

namespace {   // 20261020 ZJH 本文件私有

// 20261020 ZJH 十六进制写出字节（失败信息好读）
std::string hex(const std::string& s) {
    static const char* const s_digits = "0123456789ABCDEF";
    std::string out;
    for (const char c : s) {
        const unsigned char b = static_cast<unsigned char>(c);
        if (!out.empty()) out.push_back(' ');
        out.push_back(s_digits[b >> 4]);
        out.push_back(s_digits[b & 0xF]);
    }
    return out;
}

// 20261020 ZJH 字节串（初始化列表写字节）
std::string bytes(std::initializer_list<int> lst) {
    std::string s;
    for (const int b : lst) s.push_back(static_cast<char>(b));
    return s;
}

kit::JsonValue parsed(const std::string& s) {
    kit::JsonValue v;
    std::string strErr;
    INFO(s);
    REQUIRE_MESSAGE(kit::parseJson(s, &v, &strErr), strErr);
    return v;
}

kit::InstanceConfig configOf(const std::string& strParams) {
    kit::InstanceConfig c;
    REQUIRE(kit::parseInstanceConfig((R"({"id":3,"name":"m","access":"both","logLevel":"info","params":)" + strParams + "}").c_str(), &c));
    return c;
}

}   // namespace

// ===========================================================================
// 编解码
// ===========================================================================
TEST_CASE("Q15d-P1 mqtt codec: remaining length encodes and decodes at every byte boundary of the standard") {
    const std::pair<std::uint32_t, std::string> aCases[] = {
        {0, bytes({0x00})}, {127, bytes({0x7F})}, {128, bytes({0x80, 0x01})}, {16383, bytes({0xFF, 0x7F})}, {16384, bytes({0x80, 0x80, 0x01})},
        {2097151, bytes({0xFF, 0xFF, 0x7F})}, {2097152, bytes({0x80, 0x80, 0x80, 0x01})}, {268435455, bytes({0xFF, 0xFF, 0xFF, 0x7F})},
    };
    for (const auto& c : aCases) {
        INFO(c.first);
        CHECK(hex(mq::encodeRemaining(c.first)) == hex(c.second));
        std::uint32_t n = 0;
        std::size_t nUsed = 0;
        REQUIRE(mq::decodeRemaining(c.second, &n, &nUsed) == mq::Decode::Ok);
        CHECK(n == c.first);
        CHECK(nUsed == c.second.size());
    }
    std::uint32_t n = 0;
    std::size_t nUsed = 0;
    CHECK(mq::decodeRemaining(bytes({0x80}), &n, &nUsed) == mq::Decode::NeedMore);
    CHECK(mq::decodeRemaining(bytes({0xFF, 0xFF, 0xFF, 0xFF, 0x01}), &n, &nUsed) == mq::Decode::Bad);   // 20261020 ZJH 第 4 个字节还说「还有」
}

TEST_CASE("Q15d-P1 mqtt codec: client packets match the bytes of the standard") {
    mq::ConnectOptions o;   // 20261020 ZJH 客户端 ID q、保活 30、清会话
    o.strClientId = "q";
    o.nKeepAliveSec = 30;
    CHECK(hex(mq::encodeConnect(o)) == hex(bytes({0x10, 0x0D, 0x00, 0x04, 'M', 'Q', 'T', 'T', 0x04, 0x02, 0x00, 0x1E, 0x00, 0x01, 'q'})));
    o.bHasUser = true;   // 20261020 ZJH 带用户名 u、密码 pw：标志 0xC2
    o.strUser = "u";
    o.bHasPassword = true;
    o.strPassword = "pw";
    CHECK(hex(mq::encodeConnect(o)) == hex(bytes({0x10, 0x14, 0x00, 0x04, 'M', 'Q', 'T', 'T', 0x04, 0xC2, 0x00, 0x1E, 0x00, 0x01, 'q', 0x00, 0x01, 'u', 0x00, 0x02, 'p', 'w'})));
    CHECK(hex(mq::encodePublish("a/b", "x", 0, true, false, 0)) == hex(bytes({0x31, 0x06, 0x00, 0x03, 'a', '/', 'b', 'x'})));
    CHECK(hex(mq::encodePublish("a/b", "x", 1, false, true, 10)) == hex(bytes({0x3A, 0x08, 0x00, 0x03, 'a', '/', 'b', 0x00, 0x0A, 'x'})));
    CHECK(hex(mq::encodePublish("a/b", "x", 0, false, true, 0)) == hex(bytes({0x30, 0x06, 0x00, 0x03, 'a', '/', 'b', 'x'})));   // 20261020 ZJH QoS 0 的 DUP 必须 0
    CHECK(hex(mq::encodePublish("t", "", 2, true, false, 1)) == hex(bytes({0x35, 0x05, 0x00, 0x01, 't', 0x00, 0x01})));
    CHECK(hex(mq::encodeAck(mq::PacketType::Puback, 1)) == hex(bytes({0x40, 0x02, 0x00, 0x01})));
    CHECK(hex(mq::encodeAck(mq::PacketType::Pubrec, 258)) == hex(bytes({0x50, 0x02, 0x01, 0x02})));
    CHECK(hex(mq::encodeAck(mq::PacketType::Pubrel, 1)) == hex(bytes({0x62, 0x02, 0x00, 0x01})));   // 20261020 ZJH PUBREL 标志 0010
    CHECK(hex(mq::encodeAck(mq::PacketType::Pubcomp, 1)) == hex(bytes({0x70, 0x02, 0x00, 0x01})));
    CHECK(hex(mq::encodeSubscribe(2, "t", 1)) == hex(bytes({0x82, 0x06, 0x00, 0x02, 0x00, 0x01, 't', 0x01})));
    CHECK(hex(mq::encodePingreq()) == hex(bytes({0xC0, 0x00})));
    CHECK(hex(mq::encodeDisconnect()) == hex(bytes({0xE0, 0x00})));
    CHECK(hex(mq::encodeConnack(false, 5)) == hex(bytes({0x20, 0x02, 0x00, 0x05})));
    CHECK(hex(mq::encodeSuback(2, 1)) == hex(bytes({0x90, 0x03, 0x00, 0x02, 0x01})));
    CHECK(hex(mq::encodePingresp()) == hex(bytes({0xD0, 0x00})));
    const std::string strBig(200, 'z');   // 20261020 ZJH 体超过 127 字节：剩余长度两个字节
    const std::string strPub = mq::encodePublish("t", strBig, 0, false, false, 0);
    CHECK(hex(strPub.substr(0, 3)) == hex(bytes({0x30, 0xCB, 0x01})));   // 20261020 ZJH 2 + 1 + 200 = 203 = 0xCB 0x01
}

TEST_CASE("Q15d-P1 mqtt codec: the stream splitter takes whole packets, waits for more and rejects bad ones") {
    const std::string strTwo = mq::encodeAck(mq::PacketType::Puback, 7) + mq::encodePublish("t", "hi", 1, true, false, 9);
    mq::Packet pk;
    std::size_t nUsed = 0;
    REQUIRE(mq::takePacket(strTwo, &pk, &nUsed) == mq::Decode::Ok);
    CHECK(pk.eType == mq::PacketType::Puback);
    CHECK(nUsed == 4);
    std::uint16_t nId = 0;
    REQUIRE(mq::parseAckId(pk, &nId));
    CHECK(nId == 7);
    REQUIRE(mq::takePacket(std::string_view(strTwo).substr(nUsed), &pk, &nUsed) == mq::Decode::Ok);
    mq::PublishInfo pub;
    REQUIRE(mq::parsePublish(pk, &pub));
    CHECK(pub.strTopic == "t");
    CHECK(pub.strPayload == "hi");
    CHECK(pub.nQos == 1);
    CHECK(pub.bRetain);
    CHECK(pub.nPacketId == 9);
    // 20261020 ZJH 半个包：等
    const std::string strPub = mq::encodePublish("topic", "payload", 0, false, false, 0);
    for (std::size_t n = 0; n < strPub.size(); ++n) CHECK(mq::takePacket(std::string_view(strPub).substr(0, n), &pk, &nUsed) == mq::Decode::NeedMore);
    // 20261020 ZJH 坏包：保留类型 0 / 15、PUBREL 标志不是 0010、PUBLISH QoS 3、PINGRESP 带标志、体超上限
    CHECK(mq::takePacket(bytes({0x00, 0x00}), &pk, &nUsed) == mq::Decode::Bad);
    CHECK(mq::takePacket(bytes({0xF0, 0x00}), &pk, &nUsed) == mq::Decode::Bad);
    CHECK(mq::takePacket(bytes({0x60, 0x02, 0x00, 0x01}), &pk, &nUsed) == mq::Decode::Bad);
    CHECK(mq::takePacket(bytes({0x36, 0x03, 0x00, 0x01, 't'}), &pk, &nUsed) == mq::Decode::Bad);
    CHECK(mq::takePacket(bytes({0xD1, 0x00}), &pk, &nUsed) == mq::Decode::Bad);
    CHECK(mq::takePacket(strPub, &pk, &nUsed, 4) == mq::Decode::Bad);
    // 20261020 ZJH 解析的边界：QoS 1 包号 0 不合规、CONNACK 保留位、应答体长不是 2
    CHECK_FALSE(mq::parsePublish(mq::Packet{mq::PacketType::Publish, 0x02, bytes({0x00, 0x01, 't', 0x00, 0x00})}, &pub));
    bool bSession = false;
    std::uint8_t nRc = 0;
    CHECK_FALSE(mq::parseConnack(mq::Packet{mq::PacketType::Connack, 0, bytes({0x02, 0x00})}, &bSession, &nRc));
    REQUIRE(mq::parseConnack(mq::Packet{mq::PacketType::Connack, 0, bytes({0x01, 0x04})}, &bSession, &nRc));
    CHECK(bSession);
    CHECK(nRc == 4);
    CHECK(std::string(mq::connackText(4)) == "bad user name or password");
    CHECK_FALSE(mq::parseAckId(mq::Packet{mq::PacketType::Puback, 0, bytes({0x00})}, &nId));
}

TEST_CASE("Q15d-P1 mqtt codec: the broker side parses CONNECT and SUBSCRIBE back") {
    mq::ConnectOptions o;
    o.strClientId = "quartz-3";
    o.nKeepAliveSec = 45;
    o.bHasUser = true;
    o.strUser = "op";
    o.bHasPassword = true;
    o.strPassword = "s3";
    mq::Packet pk;
    std::size_t nUsed = 0;
    REQUIRE(mq::takePacket(mq::encodeConnect(o), &pk, &nUsed) == mq::Decode::Ok);
    mq::ConnectOptions back;
    REQUIRE(mq::parseConnect(pk, &back));
    CHECK(back.strClientId == "quartz-3");
    CHECK(back.nKeepAliveSec == 45);
    CHECK(back.bCleanSession);
    CHECK(back.strUser == "op");
    CHECK(back.strPassword == "s3");
    REQUIRE(mq::takePacket(mq::encodeSubscribe(5, "quartz/action", 1), &pk, &nUsed) == mq::Decode::Ok);
    std::uint16_t nId = 0;
    std::vector<std::pair<std::string, int>> vecTopics;
    REQUIRE(mq::parseSubscribe(pk, &nId, &vecTopics));
    CHECK(nId == 5);
    REQUIRE(vecTopics.size() == 1);
    CHECK(vecTopics[0].first == "quartz/action");
    CHECK(vecTopics[0].second == 1);
}

// ===========================================================================
// 工具头 jsonDump
// ===========================================================================
TEST_CASE("Q15d-P1 comm kit: jsonDump writes compact or indented JSON keeping member order, number text and escapes") {
    const kit::JsonValue v = parsed(R"({"b":[1,2.50,"x\"y"],"a":{"n":null,"t":true},"e":[],"o":{}})");
    CHECK(kit::jsonDump(v, 0) == R"({"b":[1,2.50,"x\"y"],"a":{"n":null,"t":true},"e":[],"o":{}})");
    CHECK(kit::jsonDump(v, 2) == "{\n  \"b\": [\n    1,\n    2.50,\n    \"x\\\"y\"\n  ],\n  \"a\": {\n    \"n\": null,\n    \"t\": true\n  },\n  \"e\": [],\n  \"o\": {}\n}");
    CHECK(kit::jsonDump(parsed("\"中\""), 4) == "\"中\"");
}

// ===========================================================================
// 插件纯逻辑
// ===========================================================================
TEST_CASE("Q15d-P2 mqtt plugin: MERLIC-style action JSON maps to host actions, and anything unsupported carries a reason") {
    mp::ActionParse a = mp::parseAction(R"({"actionType":"StartSingleJob","measId":"M-1","partId":"P-9","recipeId":null})", "mqtt:1");
    REQUIRE(a.bOk);
    kit::JsonValue h = parsed(a.strHostJson);
    CHECK(h["action"].toStr() == "StartSingleJob");
    CHECK(h["measId"].toStr() == "M-1");
    CHECK(h["partId"].toStr() == "P-9");
    CHECK(h["userId"].toStr() == "mqtt:1");
    CHECK_FALSE(h.has("recipeId"));
    a = mp::parseAction(R"({"actionType":"PrepareRecipe","recipeId":"3"})", "u");
    REQUIRE(a.bOk);
    CHECK(parsed(a.strHostJson)["recipeId"].toInt() == 3);
    CHECK(parsed(mp::parseAction(R"({"actionType":"PrepareRecipe","recipeId":4})", "u").strHostJson)["recipeId"].toInt() == 4);
    CHECK(parsed(mp::parseAction(R"({"actionType":"SelectMode","mode":"Automatic"})", "u").strHostJson)["action"].toStr() == "SelectModeAutomatic");
    for (const char* sz : {"Halt", "Reset", "Stop", "Abort", "UnprepareRecipe", "StartContinuous"}) {
        INFO(std::string(sz));
        a = mp::parseAction(std::string(R"({"actionType":")") + sz + "\"}", "u");
        REQUIRE(a.bOk);
        CHECK(parsed(a.strHostJson)["action"].toStr() == sz);
        CHECK(a.strActionType == sz);
    }
    CHECK(mp::parseAction(R"({"actionType":"StartSingleJob","parameters":[]})", "u").bOk);   // 20261020 ZJH 空参数表照收
    // 20261020 ZJH 做不了的：原因、cause
    a = mp::parseAction(R"({"actionType":"StartSingleJob","parameters":[42]})", "u");
    CHECK_FALSE(a.bOk);
    CHECK(a.strError.find("parameters") != std::string::npos);
    CHECK(a.strActionType == "StartSingleJob");
    a = mp::parseAction(R"({"actionType":"SelectMode","mode":"FrontendAccess"})", "u");
    CHECK_FALSE(a.bOk);
    CHECK(a.strActionType == "SelectMode");
    a = mp::parseAction(R"({"actionType":"PrepareRecipe"})", "u");
    CHECK_FALSE(a.bOk);
    CHECK(mp::parseAction(R"({"actionType":"PrepareRecipe","recipeId":"x3"})", "u").strError.find("x3") != std::string::npos);
    CHECK_FALSE(mp::parseAction(R"({"actionType":"PrepareRecipe","recipeId":-1})", "u").bOk);
    a = mp::parseAction(R"({"actionType":"Fly"})", "u");
    CHECK_FALSE(a.bOk);
    CHECK(a.strActionType.empty());   // 20261020 ZJH cause 只能是认得的动作名
    CHECK(a.strError.find("Fly") != std::string::npos);
    CHECK_FALSE(mp::parseAction(R"({"mode":"x"})", "u").bOk);
    CHECK_FALSE(mp::parseAction("not json", "u").bOk);
    CHECK_FALSE(mp::parseAction("[1]", "u").bOk);
}

TEST_CASE("Q15d-P2 mqtt plugin: status topics follow the host snapshot, with FrontendAccess while taken over") {
    mp::StatusTopics t = mp::statusTopics(parsed(R"({"state":"Ready","recipeNo":3,"jobId":7,"takenOver":false})"));
    CHECK(t.strState == "\"Ready\"");
    CHECK(t.strMode == "\"Automatic\"");
    CHECK(t.strRunningJobId == "null");   // 20261020 ZJH 没在跑：没有运行中的作业
    CHECK(t.strPreparedIds == "[\"3\"]");
    t = mp::statusTopics(parsed(R"({"state":"ContinuousExecution","recipeNo":0,"jobId":12,"takenOver":false})"));
    CHECK(t.strState == "\"ContinuousExecution\"");
    CHECK(t.strRunningJobId == "12");
    CHECK(t.strPreparedIds == "[]");
    t = mp::statusTopics(parsed(R"({"state":"Ready","recipeNo":1,"jobId":0,"takenOver":true})"));
    CHECK(t.strState == "\"FrontendAccess\"");   // 20261020 ZJH 取舍 D-d
    CHECK(t.strMode == "\"FrontendAccess\"");
    CHECK(mp::statusTopics(parsed(R"({"state":"SingleExecution","jobId":4})")).strRunningJobId == "4");
}

TEST_CASE("Q15d-P2 mqtt plugin: recipes, results and errors take MERLIC's JSON shapes") {
    std::vector<std::pair<std::string, bool>> vecPrepared;
    const std::string strRecipes = mp::recipesPayload(parsed(R"([{"recipeNo":1,"name":"甲","prepared":true},{"recipeNo":2,"name":"b","prepared":false}])"), &vecPrepared);
    CHECK(strRecipes == R"([{"id":"1","description":"甲","inputs":[],"outputs":[],"outputData":[]},{"id":"2","description":"b","inputs":[],"outputs":[],"outputData":[]}])");
    REQUIRE(vecPrepared.size() == 2);
    CHECK(vecPrepared[0] == std::pair<std::string, bool>{"1", true});
    CHECK(vecPrepared[1] == std::pair<std::string, bool>{"2", false});
    const mp::ResultTopics r = mp::resultTopics(parsed(
        R"({"resultId":7,"jobId":12,"recipeNo":3,"state":"Completed","judge":"NG","station":"甲","timestamp":"2026-10-20T01:02:03.004Z","jobStart":null,"measId":"M-1","partId":"",)"
        R"("values":[{"name":"宽","type":"REAL","valid":true,"value":2.50},{"name":"坏","type":"INT","valid":false,"value":null},{"name":"多","type":"DINT","valid":true,"value":1,"values":[1,2]}]})"));
    CHECK(r.strRecipeId == "3");
    CHECK(r.strResult == R"({"id":7,"recipeId":"3","jobId":12,"measId":"M-1","partId":null,"timestamp":"2026-10-20T01:02:03.004Z","processingTimes":null,"resultState":"Completed",)"
                         R"("content":[{"name":"宽","value":2.50},{"name":"坏","value":null},{"name":"多","value":[1,2]}]})");
    REQUIRE(r.vecValues.size() == 3);
    CHECK(r.vecValues[0] == std::pair<std::string, std::string>{"result/content/0/value", "2.50"});
    CHECK(r.vecValues[1].second == "null");
    CHECK(r.vecValues[2].second == "[1,2]");
    // 20261020 ZJH Q15f-P1：宿主带了计时 → processingTimes 照 MERLIC 的四个键（数照原文）；timing 为 null 时仍写 null（上面那条）
    const mp::ResultTopics rt = mp::resultTopics(parsed(
        R"({"resultId":8,"jobId":12,"recipeNo":3,"state":"Completed","timestamp":"2026-10-20T01:02:03.004Z","measId":"","partId":"",)"
        R"("timing":{"execStart":"2026-10-20T01:02:02.900Z","execEnd":"2026-10-20T01:02:03.004Z","acqMs":0.368,"procMs":103.5},"values":[]})"));
    CHECK(rt.strResult.find(R"("processingTimes":{"executionStartTime":"2026-10-20T01:02:02.900Z","executionEndTime":"2026-10-20T01:02:03.004Z",)"
                            R"("acquisitionDurationMillis":0.368,"processingDurationMillis":103.5})") != std::string::npos);
    CHECK(mp::processingTimesJson(parsed("null")) == "null");
    // 20261020 ZJH 错误：brief 到第一个「：」/「。」/ 换行，最多 80 字符；code 钳到 0–65535；cause 空 = null
    CHECK(mp::briefOf("产线由 PLC 控制：接管后才能在本机操作") == "产线由 PLC 控制");
    CHECK(mp::briefOf("相机掉线。重连中") == "相机掉线");
    CHECK(mp::briefOf("line one\nline two") == "line one");
    CHECK(mp::briefOf(std::string(100, 'x')).size() == 80);
    CHECK(mp::errorPayload(0x2404, "StartContinuous", "产线忙：另一个动作在进行") ==
          R"({"code":9220,"severity":"Error","cause":"StartContinuous","brief":"产线忙","message":"产线忙：另一个动作在进行"})");
    CHECK(parsed(mp::errorPayload(-5, "", "x"))["cause"].isNull());
    CHECK(parsed(mp::errorPayload(-5, "", "x"))["code"].toInt() == 0);
    CHECK(parsed(mp::errorPayload(70000, "", "x"))["code"].toInt() == 65535);
    mp::Settings s;   // 20261020 ZJH 紧凑 / 缩进
    CHECK(mp::formatJson(R"({"a":1})", s) == R"({"a":1})");
    s.bCompactJson = false;
    CHECK(mp::formatJson(R"({"a":1})", s) == "{\n  \"a\": 1\n}");
    CHECK(mp::topicOf(s, "recipes/3/result") == "quartz/recipes/3/result");
}

TEST_CASE("Q15d-P2 mqtt plugin: settings default like MERLIC, and validation flags the host, prefix, missing user and long client ids") {
    mp::Settings s = mp::settingsOf(configOf("{}"));
    CHECK(s.strHost == "localhost");
    CHECK(s.nPort == 1883);
    CHECK(s.strClientId == "quartz-3");   // 20261020 ZJH 取舍 D-m
    CHECK(s.strPrefix == "quartz");
    CHECK(s.nQosStatus == 1);
    CHECK(s.nQosErrors == 2);
    CHECK(s.nQosRecipes == 2);
    CHECK(s.nQosResults == 0);
    CHECK(mp::settingsOf(configOf(R"({"qosResults":7})")).nQosResults == 2);   // 20261020 ZJH 钳
    kit::JsonValue v = parsed(mp::validateJson(configOf("{}")));
    CHECK(v["messages"].size() == 0);
    CHECK(v["disabled"].size() == 3);   // 20261020 ZJH 用户名、密码、缩进
    v = parsed(mp::validateJson(configOf(R"({"hostname":"broker.local"})")));
    CHECK(v["fields"]["hostname"].toStr() == "error");
    for (const char* sz : {"", "a/#", "a/+/b", "/a", "a/", "a//b"}) {
        INFO(std::string(sz));
        v = parsed(mp::validateJson(configOf(std::string(R"({"topicPrefix":")") + sz + "\"}")));
        CHECK(v["fields"]["topicPrefix"].toStr() == "error");
    }
    v = parsed(mp::validateJson(configOf(R"({"topicPrefix":"plant/line1/vision"})")));
    CHECK_FALSE(v["fields"].has("topicPrefix"));
    v = parsed(mp::validateJson(configOf(R"({"auth":true})")));
    CHECK(v["fields"]["username"].toStr() == "error");
    CHECK(v["disabled"].size() == 1);   // 20261020 ZJH 认证开：只剩缩进压灰
    v = parsed(mp::validateJson(configOf(R"({"clientId":"a-very-long-client-identifier-x"})")));
    CHECK(v["fields"]["clientId"].toStr() == "warning");
    v = parsed(mp::validateJson(configOf(R"({"compactJson":false})")));
    CHECK(v["disabled"].size() == 2);
    const kit::JsonValue specs = parsed(mp::paramSpecsJson());
    CHECK(specs.size() == 19);   // 20261021 ZJH HC13-P5：多了「断线补发结果」（18 → 19）
}

// ===========================================================================
// 20261020 ZJH Q15d 评审补的用例（B-M6、A-I3、A-I4、A-M7、A-M10、A-M11、B-M3）
// ===========================================================================
TEST_CASE("Q15d review mqtt codec: SUBACK codes, UNSUBSCRIBE flags, short PUBLISH bodies, a password without a user and a CONNECT with a will") {
    std::uint16_t nId = 0;                // 20261020 ZJH 包号
    std::vector<std::uint8_t> vecCodes;   // 20261020 ZJH SUBACK 的返回码
    REQUIRE(mq::parseSuback(mq::Packet{mq::PacketType::Suback, 0, bytes({0x00, 0x05, 0x01, 0x80})}, &nId, &vecCodes));
    CHECK(nId == 5);
    CHECK(vecCodes == std::vector<std::uint8_t>{0x01, 0x80});   // 20261020 ZJH 0x80 = 拒绝（插件据此报「收不到动作」）
    CHECK_FALSE(mq::parseSuback(mq::Packet{mq::PacketType::Suback, 0, bytes({0x00, 0x05})}, &nId, &vecCodes));         // 20261020 ZJH 没有返回码
    CHECK_FALSE(mq::parseSuback(mq::Packet{mq::PacketType::Puback, 0, bytes({0x00, 0x05, 0x01})}, &nId, &vecCodes));   // 20261020 ZJH 类型不对
    // 20261020 ZJH UNSUBSCRIBE 标志必须 0010（同 SUBSCRIBE / PUBREL），UNSUBACK 必须 0
    mq::Packet pk;
    std::size_t nUsed = 0;
    CHECK(mq::takePacket(bytes({0xA2, 0x02, 0x00, 0x01}), &pk, &nUsed) == mq::Decode::Ok);
    CHECK(mq::takePacket(bytes({0xA0, 0x02, 0x00, 0x01}), &pk, &nUsed) == mq::Decode::Bad);
    CHECK(mq::takePacket(bytes({0x80, 0x02, 0x00, 0x01}), &pk, &nUsed) == mq::Decode::Bad);   // 20261020 ZJH SUBSCRIBE 0000
    CHECK(mq::takePacket(bytes({0xB0, 0x02, 0x00, 0x01}), &pk, &nUsed) == mq::Decode::Ok);
    CHECK(mq::takePacket(bytes({0xB1, 0x02, 0x00, 0x01}), &pk, &nUsed) == mq::Decode::Bad);
    // 20261020 ZJH PUBLISH 体太短：主题长度说 3 只给 1 字节、QoS 1 缺包号
    mq::PublishInfo pub;
    CHECK_FALSE(mq::parsePublish(mq::Packet{mq::PacketType::Publish, 0x00, bytes({0x00, 0x03, 't'})}, &pub));
    CHECK_FALSE(mq::parsePublish(mq::Packet{mq::PacketType::Publish, 0x02, bytes({0x00, 0x01, 't', 0x00})}, &pub));
    REQUIRE(mq::parsePublish(mq::Packet{mq::PacketType::Publish, 0x00, bytes({0x00, 0x01, 't'})}, &pub));   // 20261020 ZJH 零字节载荷合规
    CHECK(pub.strPayload.empty());
    // 20261020 ZJH 有密码没用户名：密码不写（标准 3.1.2.9：用户名标志 0 时密码标志必须 0）
    mq::ConnectOptions o;
    o.strClientId = "q";
    o.bHasPassword = true;
    o.strPassword = "pw";
    CHECK(hex(mq::encodeConnect(o)) == hex(bytes({0x10, 0x0D, 0x00, 0x04, 'M', 'Q', 'T', 'T', 0x04, 0x02, 0x00, 0x1E, 0x00, 0x01, 'q'})));
    // 20261020 ZJH broker 侧解析带遗嘱的 CONNECT（别的客户端会带；用例的 broker 要认得）
    const std::string strWill = bytes({0x10, 0x15, 0x00, 0x04, 'M', 'Q', 'T', 'T', 0x04, 0x06, 0x00, 0x0A, 0x00, 0x01, 'w', 0x00, 0x02, 'w', 't', 0x00, 0x02, 'b', 'y'});
    REQUIRE(mq::takePacket(strWill, &pk, &nUsed) == mq::Decode::Ok);
    mq::ConnectOptions back;
    REQUIRE(mq::parseConnect(pk, &back));
    CHECK(back.strClientId == "w");
    CHECK(back.nKeepAliveSec == 10);
    CHECK_FALSE(back.bHasUser);
    std::string strCut = strWill.substr(0, strWill.size() - 1);   // 20261020 ZJH 遗嘱消息少一个字节、剩余长度跟着改
    strCut[1] = '\x14';
    REQUIRE(mq::takePacket(strCut, &pk, &nUsed) == mq::Decode::Ok);
    CHECK_FALSE(mq::parseConnect(pk, &back));
}

TEST_CASE("Q15d review mqtt plugin: the default client id carries the machine name; long ids only warn when typed in; publish switches grey out their QoS") {
    CHECK(mp::settingsOf(configOf("{}"), "PC-7").strClientId == "quartz-PC-7-3");   // 20261020 ZJH 取舍 D-q（评审 A-I3）
    CHECK(mp::settingsOf(configOf(R"({"clientId":"cam"})"), "PC-7").strClientId == "cam");
    CHECK(mp::settingsOf(configOf(R"({"keepAliveSec":1})")).nKeepAliveSec == 1);
    // 20261020 ZJH 缺省 ID 超过 23 字节也不提醒（用户没填）；填了的才提醒
    const kit::InstanceConfig cfgDefault = configOf("{}");
    CHECK(mp::settingsOf(cfgDefault, "A-VERY-LONG-MACHINE-NAME").strClientId.size() > 23);
    CHECK_FALSE(parsed(mp::validateJson(cfgDefault))["fields"].has("clientId"));
    // 20261020 ZJH 发布开关关着：对应的 QoS 压灰（评审 B-M3）
    kit::JsonValue v = parsed(mp::validateJson(configOf(R"({"publishErrors":false,"publishRecipes":false,"publishResults":false})")));
    REQUIRE(v["disabled"].size() == 7);   // 20261021 ZJH HC13-P5：发结果关着时「断线补发结果」也压灰（6 → 7）
    CHECK(v["disabled"].at(3).toStr() == "qosErrors");
    CHECK(v["disabled"].at(4).toStr() == "qosRecipes");
    CHECK(v["disabled"].at(5).toStr() == "qosResults");
    CHECK(v["disabled"].at(6).toStr() == "offlineResults");
    v = parsed(mp::validateJson(configOf(R"({"publishResults":false})")));
    REQUIRE(v["disabled"].size() == 5);   // 20261021 ZJH HC13-P5：4 → 5（同上）
    CHECK(v["disabled"].at(3).toStr() == "qosResults");
    CHECK(v["disabled"].at(4).toStr() == "offlineResults");
    CHECK(mp::settingsOf(configOf("{}")).nOfflineResults == 1000);                                   // 20261021 ZJH HC13-P5：缺省攒 1000 条
    CHECK(mp::settingsOf(configOf(R"({"offlineResults":-5})")).nOfflineResults == 0);                // 20261021 ZJH 负数钳到 0（不补）
    CHECK(mp::settingsOf(configOf(R"({"offlineResults":999999})")).nOfflineResults == 100000);       // 20261021 ZJH 钳到上限
    mp::OfflineResults buf;                                                                          // 20261021 ZJH 补发缓冲：满了丢最旧并计数
    buf.nCap = 2;
    CHECK(buf.push("a/result", "1"));
    CHECK(buf.push("a/result", "2"));
    CHECK(buf.push("a/result", "3"));
    REQUIRE(buf.deq.size() == 2);
    CHECK(buf.deq.front().second == "2");
    CHECK(buf.nDropped == 1);
    CHECK(buf.nBytes == std::string("a/result").size() * 2 + 2);                                    // 20261021 ZJH 字节数随丢最旧一并扣
    const auto prFirst = buf.popFront();                                                             // 20261021 ZJH 补发取最早
    CHECK(prFirst.second == "2");
    CHECK(buf.nBytes == std::string("a/result").size() + 1);
    mp::OfflineResults front;                                                                        // 20261021 ZJH 评审 A-I5 b：断线时在途的那批插到最前
    front.nCap = 3;
    front.push("a/result", "later");
    front.pushFront("a/result", "earlier");
    REQUIRE(front.deq.size() == 2);
    CHECK(front.deq.front().second == "earlier");
    front.push("a/result", "x");
    CHECK(front.pushFront("a/result", "oldest"));                                                    // 20261021 ZJH 满了：它就是最旧的，按丢最旧不收
    CHECK(front.deq.size() == 3);
    CHECK(front.deq.front().second == "earlier");
    CHECK(front.nDropped == 1);
    mp::OfflineResults off;                                                                          // 20261021 ZJH 上限 0 = 不攒
    CHECK_FALSE(off.push("a/result", "1"));
    CHECK(mp::isResultTopic("quartz/recipes/3/result"));
    CHECK_FALSE(mp::isResultTopic("quartz/recipes/3/result/content/0/value"));
    CHECK_FALSE(mp::isResultTopic("/result"));
    // 20261020 ZJH broker 地址：四段 0–255 的 IPv4
    CHECK(mp::isIpv4("10.0.0.255"));
    CHECK_FALSE(mp::isIpv4("10.0.0.256"));
    CHECK_FALSE(mp::isIpv4("10.0.0"));
    CHECK_FALSE(mp::isIpv4("10.0.0.1.2"));
    CHECK_FALSE(mp::isIpv4("10.0.0.1234"));
    // 20261020 ZJH 主题前缀 1000 字节以内（评审 B-M6）
    CHECK_FALSE(parsed(mp::validateJson(configOf(R"({"topicPrefix":")" + std::string(1000, 'a') + "\"}")))["fields"].has("topicPrefix"));
    CHECK(parsed(mp::validateJson(configOf(R"({"topicPrefix":")" + std::string(1001, 'a') + "\"}")))["fields"]["topicPrefix"].toStr() == "error");
    // 20261020 ZJH 无效的值一律写 null，不看 value 里有什么（宿主现在给 null；Q15d 变异 P19：别把旧值当真值发出去）
    const mp::ResultTopics rInvalid = mp::resultTopics(parsed(R"({"resultId":1,"jobId":1,"recipeNo":1,"state":"Completed","timestamp":"t","measId":"","partId":"","values":[{"name":"x","valid":false,"value":5}]})"));
    REQUIRE(rInvalid.vecValues.size() == 1);
    CHECK(rInvalid.vecValues[0].second == "null");
    CHECK(rInvalid.strResult.find(R"({"name":"x","value":null})") != std::string::npos);
    // 20261020 ZJH 还在启动：mode 是 null（评审 A-M10）；接管着照样 FrontendAccess
    CHECK(mp::statusTopics(parsed(R"({"state":"Preoperational","takenOver":false})")).strMode == "null");
    CHECK(mp::statusTopics(parsed(R"({"state":"Preoperational","takenOver":true})")).strMode == "\"FrontendAccess\"");
}

TEST_CASE("Q15d review mqtt plugin: actions that are not UTF-8 or have mistyped fields are refused with a reason; a start's recipe id goes to the host") {
    // 20261020 ZJH 起作业带配方号：交给宿主在执行那一刻核（评审 A-I4 / B-I1）
    mp::ActionParse a = mp::parseAction(R"({"actionType":"StartSingleJob","recipeId":"7"})", "u");
    REQUIRE(a.bOk);
    CHECK(parsed(a.strHostJson)["recipeId"].toInt() == 7);
    a = mp::parseAction(R"({"actionType":"StartContinuous","recipeId":2})", "u");
    REQUIRE(a.bOk);
    CHECK(parsed(a.strHostJson)["recipeId"].toInt() == 2);
    CHECK_FALSE(parsed(mp::parseAction(R"({"actionType":"Halt","recipeId":2})", "u").strHostJson).has("recipeId"));   // 20261020 ZJH 别的动作不带
    // 20261020 ZJH 不是 UTF-8（GBK 的「甲」）：不解析（评审 A-M7）
    a = mp::parseAction(std::string(R"({"actionType":"StartSingleJob","measId":")") + "\xBC\xD7" + "\"}", "u");
    CHECK_FALSE(a.bOk);
    CHECK(a.strError.find("UTF-8") != std::string::npos);
    // 20261020 ZJH parameters 不是数组也不是 null、measId / partId 不是串也不是 null：说清楚（原来静默忽略）
    a = mp::parseAction(R"({"actionType":"StartSingleJob","parameters":{"a":1}})", "u");
    CHECK_FALSE(a.bOk);
    CHECK(a.strError.find("parameters") != std::string::npos);
    CHECK(mp::parseAction(R"({"actionType":"StartSingleJob","parameters":null})", "u").bOk);
    for (const char* sz : {"measId", "partId"}) {
        INFO(std::string(sz));
        a = mp::parseAction(std::string(R"({"actionType":"StartContinuous",")") + sz + R"(":12})", "u");
        CHECK_FALSE(a.bOk);
        CHECK(a.strError.find(sz) != std::string::npos);
        CHECK(a.strActionType == "StartContinuous");
        CHECK(mp::parseAction(std::string(R"({"actionType":"StartContinuous",")") + sz + R"(":null})", "u").bOk);
    }
    // 20261020 ZJH 工具头的 UTF-8 判定（TCP 文本与 MQTT 共用）
    CHECK(kit::isValidUtf8("ascii 中文 \xF0\x9F\x98\x80"));
    CHECK_FALSE(kit::isValidUtf8("\xC0\x80"));          // 20261020 ZJH 过长编码
    CHECK_FALSE(kit::isValidUtf8("\xED\xA0\x80"));      // 20261020 ZJH 代理区
    CHECK_FALSE(kit::isValidUtf8("\xE4\xB8"));          // 20261020 ZJH 截断
    CHECK_FALSE(kit::isValidUtf8("\xF4\x90\x80\x80"));  // 20261020 ZJH 超过 U+10FFFF
    // 20261020 ZJH 事件名：新加的 RecipesChanged / LayoutChanged 认得（评审 A-M11 / B-I4；Q15g 评审 B-I6）；没有的类型 Unknown
    CHECK(std::string(kit::eventName(QUARTZ_COMM_EVENT_RECIPES_CHANGED)) == "RecipesChanged");
    CHECK(std::string(kit::eventName(QUARTZ_COMM_EVENT_LAYOUT_CHANGED)) == "LayoutChanged");
    for (int n = QUARTZ_COMM_EVENT_STATE_CHANGED; n <= QUARTZ_COMM_EVENT_LAYOUT_CHANGED; ++n) {
        INFO(n);
        CHECK(std::string(kit::eventName(n)) != "Unknown");
    }
    CHECK(std::string(kit::eventName(QUARTZ_COMM_EVENT_LAYOUT_CHANGED + 1)) == "Unknown");
}
