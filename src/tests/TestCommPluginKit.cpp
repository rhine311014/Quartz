// 20261020 ZJH Q15c-P1 / P2 通讯插件工具头与 TCP 文本协议纯逻辑的用例（设计 docs/superpowers/specs/2026-10-20-quartz-q15c-tcp-text-design.md R2 / R4 / R8）：
// JSON 解析（转义、\u 与代理对、数、嵌套、深度上限、坏输入）、写（转义、往返）、实例配置取值；命令解析、动作 JSON、应答、模板展开、校验
#include <doctest/doctest.h>
#include "CommPluginKit.h"     // 被测
#include "TcpTextProtocol.h"   // 被测

#include <limits>
#include <string>
#include <vector>

namespace kit = quartz::commkit;
namespace tt = quartz::tcptext;

namespace {   // 20261020 ZJH 本文件私有

// 20261020 ZJH 解析一段，断言成功
kit::JsonValue parsed(const std::string& s) {
    kit::JsonValue v;
    std::string strErr;
    INFO(s);
    REQUIRE_MESSAGE(kit::parseJson(s, &v, &strErr), strErr);
    return v;
}

// 20261020 ZJH 一份实例配置（params 用 JSON 文字给）
kit::InstanceConfig configOf(const std::string& strParams) {
    kit::InstanceConfig c;
    REQUIRE(kit::parseInstanceConfig((R"({"id":3,"name":"产线","access":"both","logLevel":"info","params":)" + strParams + "}").c_str(), &c));
    return c;
}

// 20261020 ZJH 一条结果记录（同宿主 RESULT_READY 的形状）
kit::JsonValue sampleResult() {
    return parsed(R"({"resultId":7,"jobId":12,"recipeNo":3,"state":"Completed","judge":"NG","station":"甲","timestamp":"2026-10-20T01:02:03.004Z",)"
                  R"("jobStart":null,"measId":"M-1","partId":"","values":[{"name":"宽","type":"REAL","slot":1,"valid":true,"value":2.50},)"
                  R"({"name":"有","type":"BOOL","slot":2,"valid":true,"value":false},{"name":"坏","type":"INT","slot":3,"valid":false,"value":null},)"
                  R"({"name":"多","type":"DINT","slot":4,"valid":true,"value":1,"values":[1,2,3]}]})");
}

}   // namespace

// ===========================================================================
// 工具头
// ===========================================================================
TEST_CASE("Q15c-P1 comm kit: JSON parses objects, arrays, numbers, literals and keeps member order and number text") {
    const kit::JsonValue v = parsed(R"( {"b": [1, -2.5e1, 0.125, true, false, null], "a": {"x": "y"}, "b2": 3} )");
    REQUIRE(v.isObject());
    CHECK(v.size() == 3);
    CHECK(v.keyAt(0) == "b");
    CHECK(v.keyAt(1) == "a");
    const kit::JsonValue& arr = v["b"];
    REQUIRE(arr.isArray());
    REQUIRE(arr.size() == 6);
    CHECK(arr.at(0).toInt() == 1);
    CHECK(arr.at(1).toDouble() == -25.0);
    CHECK(arr.at(1).numberText() == "-2.5e1");   // 20261020 ZJH 原文
    CHECK(arr.at(2).toDouble() == 0.125);
    CHECK(arr.at(3).toBool());
    CHECK(arr.at(4).isBool());
    CHECK_FALSE(arr.at(4).toBool(true));
    CHECK(arr.at(5).isNull());
    CHECK(arr.at(9).isNull());                  // 20261020 ZJH 越界 = null
    CHECK(v["a"]["x"].toStr() == "y");
    CHECK(v["nope"]["deeper"].isNull());        // 20261020 ZJH 缺的一路取下去都是 null
    CHECK(v["b2"].toInt() == 3);
    CHECK(v["a"].toInt(9) == 9);                // 20261020 ZJH 类型不对 = 缺省
    CHECK(arr.at(2).toInt(-1) == -1);           // 20261020 ZJH 不是整数 = 缺省
    CHECK(parsed(R"({"k":1,"k":2})")["k"].toInt() == 2);   // 20261020 ZJH 同名键取最后一个
    CHECK(parsed("[]").size() == 0);
    CHECK(parsed("{}").isObject());
}

TEST_CASE("Q15c-P1 comm kit: JSON strings decode escapes, \\u escapes and surrogate pairs into UTF-8") {
    CHECK(parsed(R"("a\"b\\c\/d\n\r\t\b\f")").toStr() == "a\"b\\c/d\n\r\t\b\f");
    CHECK(parsed(R"("\u0041\u00e9\u4e2d")").toStr() == "A\xC3\xA9\xE4\xB8\xAD");          // 20261020 ZJH A é 中
    CHECK(parsed(R"("\ud83d\ude00")").toStr() == "\xF0\x9F\x98\x80");                      // 20261020 ZJH 😀（代理对）
    CHECK(parsed("\"中文原样\"").toStr() == "中文原样");                                     // 20261020 ZJH UTF-8 原样
}

TEST_CASE("Q15c-P1 comm kit: bad JSON is rejected with a byte position, including deep nesting") {
    const char* const aBad[] = {"", "{", "[1,]", "{\"a\":1,}", "{\"a\" 1}", "tru", "nul", "01", "1.", "-", "1e", "\"abc", "\"a\nb\"", "\"\\x\"",
                                "\"\\ud83d\"", "\"\\ude00\"", "\"\\ud83d\\u0041\"", "\"\\u12G4\"", "{} x", "[1 2]", "{1:2}"};
    for (const char* sz : aBad) {
        INFO(std::string(sz));   // 20261020 ZJH std::string：doctest 的 INFO 对 const char* 只打地址
        kit::JsonValue v;
        std::string strErr;
        CHECK_FALSE(kit::parseJson(sz, &v, &strErr));
        CHECK(strErr.find("byte ") == 0);
    }
    std::string strDeep(200, '[');   // 20261020 ZJH 嵌套 200 层：超过上限 64
    strDeep += std::string(200, ']');
    std::string strErr;
    CHECK_FALSE(kit::parseJson(strDeep, nullptr, &strErr));
    CHECK(strErr.find("deep") != std::string::npos);
    std::string strOk(60, '[');      // 20261020 ZJH 60 层：照收
    strOk += std::string(60, ']');
    CHECK(kit::parseJson(strOk, nullptr));
}

TEST_CASE("Q15c-P1 comm kit: the writer escapes strings, writes members in call order and round-trips through the parser") {
    CHECK(kit::jsonQuote("a\"b\\c\nd\x01") == R"("a\"b\\c\nd\u0001")");
    CHECK(kit::jsonQuote("中") == "\"中\"");
    const std::string s = kit::JsonObjectWriter().str("t", "x\"y").num("n", -3).real("r", 0.1).boolean("b", true).raw("a", "[1,2]").real("inf", std::numeric_limits<double>::infinity()).text();
    CHECK(s == R"({"t":"x\"y","n":-3,"r":0.1,"b":true,"a":[1,2],"inf":null})");
    const kit::JsonValue v = parsed(s);
    CHECK(v["t"].toStr() == "x\"y");
    CHECK(v["r"].toDouble() == 0.1);
    CHECK(v["a"].size() == 2);
}

TEST_CASE("Q15c-P1 comm kit: the instance config exposes id, name, access, log level and typed params with defaults") {
    const kit::InstanceConfig c = configOf(R"({"port":2000,"rate":2.5,"auth":true,"host":"h"})");
    CHECK(c.nId == 3);
    CHECK(c.strName == "产线");
    CHECK(c.strAccess == "both");
    CHECK(c.strLogLevel == "info");
    CHECK(c.paramInt("port") == 2000);
    CHECK(c.paramReal("rate") == 2.5);
    CHECK(c.paramBool("auth"));
    CHECK(c.paramStr("host") == "h");
    CHECK(c.paramStr("missing", "dflt") == "dflt");
    CHECK(c.paramInt("host", 7) == 7);   // 20261020 ZJH 类型不对 = 缺省
    kit::InstanceConfig bad;
    std::string strErr;
    CHECK_FALSE(kit::parseInstanceConfig("[1]", &bad, &strErr));
    CHECK_FALSE(kit::parseInstanceConfig(nullptr, &bad, &strErr));
    CHECK(std::string(kit::eventName(QUARTZ_COMM_EVENT_RESULT_READY)) == "ResultReady");
    CHECK(std::string(kit::eventName(99)) == "Unknown");
}

TEST_CASE("Q15c-P1 comm kit: the query loop grows the buffer until the answer fits and gives up on nothing") {
    const std::string strBig(5000, 'x');   // 20261020 ZJH 比第一次的 1 KiB 大
    int nCalls = 0;
    const std::string s = kit::hostQuery([&](char* pOut, int n) {
        ++nCalls;
        return quartzCommPutStr(pOut, n, strBig.c_str());
    });
    CHECK(s == strBig);
    CHECK(nCalls == 2);
    CHECK(kit::hostQuery([](char*, int) { return 0; }).empty());   // 20261020 ZJH 查不到
}

// ===========================================================================
// TCP 文本：命令与应答
// ===========================================================================
TEST_CASE("Q15c-P2 tcp text: commands parse case-insensitively with arguments, and malformed ones carry the reason") {
    tt::Command c = tt::parseCommand("  start\tM-1  P-9 ");
    CHECK(c.eVerb == tt::Verb::Start);
    CHECK(c.strVerb == "START");
    CHECK(c.vecArgs == std::vector<std::string>{"M-1", "P-9"});
    CHECK(c.strError.empty());
    c = tt::parseCommand("prepare 12");
    CHECK(c.eVerb == tt::Verb::Prepare);
    CHECK(c.nNumber == 12);
    CHECK(tt::parseCommand("").strVerb.empty());        // 20261020 ZJH 空行
    CHECK(tt::parseCommand("   ").strVerb.empty());
    CHECK(tt::parseCommand("FLY").strError == "unknown command");
    CHECK(tt::parseCommand("FLY").strVerb == "FLY");
    CHECK(tt::parseCommand("PREPARE").strError == "recipe number required");
    CHECK(tt::parseCommand("PREPARE x").strError == "bad recipe number");
    CHECK(tt::parseCommand("PREPARE -1").strError == "bad recipe number");
    CHECK(tt::parseCommand("PREPARE 99999999999999999999").strError == "bad recipe number");   // 20261020 ZJH 超范围
    CHECK(tt::parseCommand("STOP now").strError == "too many arguments");
    CHECK(tt::parseCommand("SINGLE a b c").strError == "too many arguments");
    CHECK(tt::parseCommand("RESULT 5").nNumber == 5);
    CHECK(tt::parseCommand("RESULT").nNumber == 0);
    CHECK(tt::parseCommand("RESULT z").strError == "bad result id");
    for (const char* sz : {"AUTO", "PREPARE 1", "UNPREPARE", "SINGLE", "START", "HALT", "STOP", "ABORT", "RESET"}) {
        INFO(std::string(sz));
        CHECK(tt::isAction(tt::parseCommand(sz).eVerb));
    }
    for (const char* sz : {"STATUS", "RECIPES", "RESULT", "PING", "HELP"}) {
        INFO(std::string(sz));
        CHECK_FALSE(tt::isAction(tt::parseCommand(sz).eVerb));
    }
}

TEST_CASE("Q15c-P2 tcp text: verbs map to host actions with recipe, measurement and part ids and the user id") {
    const auto json = [](const char* sz) {
        kit::JsonValue v;
        REQUIRE(kit::parseJson(tt::actionJson(tt::parseCommand(sz), "4:9"), &v));
        return v;
    };
    CHECK(json("AUTO")["action"].toStr() == "SelectModeAutomatic");
    CHECK(json("PREPARE 7")["action"].toStr() == "PrepareRecipe");
    CHECK(json("PREPARE 7")["recipeId"].toInt() == 7);
    CHECK(json("UNPREPARE")["action"].toStr() == "UnprepareRecipe");
    CHECK(json("SINGLE")["action"].toStr() == "StartSingleJob");
    CHECK_FALSE(json("SINGLE").has("measId"));
    CHECK(json("SINGLE M1")["measId"].toStr() == "M1");
    CHECK_FALSE(json("SINGLE M1").has("partId"));
    CHECK(json("START M1 P1")["action"].toStr() == "StartContinuous");
    CHECK(json("START M1 P1")["partId"].toStr() == "P1");
    CHECK(json("HALT")["action"].toStr() == "Halt");
    CHECK(json("STOP")["action"].toStr() == "Stop");
    CHECK(json("ABORT")["action"].toStr() == "Abort");
    CHECK(json("RESET")["action"].toStr() == "Reset");
    CHECK(json("RESET")["userId"].toStr() == "4:9");
    CHECK_FALSE(json("STOP").has("recipeId"));
}

TEST_CASE("Q15c-P2 tcp text: replies are one line, OK with job ids for runs, ERR with code and reason") {
    CHECK(tt::okReply("PING") == "OK PING");
    CHECK(tt::okReply("START", "12") == "OK START 12");
    CHECK(tt::errReply("STOP", "1", "monitor only") == "ERR STOP 1 monitor only");
    CHECK(tt::errReply("", "0", "line too long") == "ERR - 0 line too long");
    CHECK(tt::errReply("X", "0", "a\r\nb") == "ERR X 0 a  b");   // 20261020 ZJH 一行
    CHECK(tt::hexCode(0x2404) == "0x2404");
    CHECK(tt::actionDoneReply("START", parsed(R"({"ok":true,"jobId":12})")) == "OK START 12");
    CHECK(tt::actionDoneReply("SINGLE", parsed(R"({"ok":true,"jobId":0})")) == "OK SINGLE");
    CHECK(tt::actionDoneReply("HALT", parsed(R"({"ok":true,"jobId":5})")) == "OK HALT");   // 20261020 ZJH 只有起作业的带作业号
    CHECK(tt::actionDoneReply("START", parsed(R"({"ok":false,"code":9220,"why":"忙"})")) == "ERR START 0x2404 忙");
    CHECK(tt::statusReply(parsed(R"({"state":"Ready","stateName":"就绪","recipeNo":3,"jobId":8,"busy":false,"takenOver":true,"remote":true,"lastResultId":41})")) ==
          "OK STATUS Ready 3 8 0 1 1 41");   // 20261020 ZJH 评审 B-I4：带最近结果号（断线后按它补）
    CHECK(tt::statusReply(kit::JsonValue()) == "ERR STATUS 0 no status");
    const std::vector<std::string> rec = tt::recipesReply(parsed(R"([{"recipeNo":1,"name":"甲 乙","prepared":true},{"recipeNo":2,"name":"b","prepared":false}])"));
    CHECK(rec == std::vector<std::string>{"OK RECIPES 2", "RECIPE 1 1 甲 乙", "RECIPE 2 0 b"});
    CHECK(tt::recipesReply(kit::JsonValue()) == std::vector<std::string>{"OK RECIPES 0"});
    CHECK(tt::helpReply().find("OK HELP AUTO PREPARE") == 0);
}

// ===========================================================================
// TCP 文本：模板
// ===========================================================================
TEST_CASE("Q15c-P2 tcp text: the result template fills every field, single values, multi values, invalid values and all values") {
    const kit::JsonValue r = sampleResult();
    CHECK(tt::expandResult(tt::kDefaultResultTemplate, r) == "RESULT 7 NG 宽=2.50;有=false;坏=;多=1,2,3");
    CHECK(tt::expandResult("{resultId}|{jobId}|{recipeNo}|{state}|{judge}|{station}|{time}|{jobStart}|{measId}|{partId}", r) ==
          "7|12|3|Completed|NG|甲|2026-10-20T01:02:03.004Z||M-1|");
    CHECK(tt::expandResult("{v:宽} {v:多} [{v:坏}] [{v:没有}]", r) == "2.50 1,2,3 [] []");
    CHECK(tt::expandResult("{{literal}} {nope} {resultId", r) == "{literal} {nope} {resultId");   // 20261020 ZJH 花括号、认不出、没闭合
    CHECK(tt::expandResult("a\nb{station}", r) == "a b甲");   // 20261020 ZJH 一行
    CHECK(tt::expandState("STATE {from}>{to} {stateCode} {x}", parsed(R"({"from":"Ready","to":"ContinuousExecution","stateCode":48})")) ==
          "STATE Ready>ContinuousExecution 48 {x}");
    CHECK(tt::unknownPlaceholders("{resultId} {nope} {v:x} {values} {bad}", true) == std::vector<std::string>{"{nope}", "{bad}"});
    CHECK(tt::unknownPlaceholders("{from} {judge}", false) == std::vector<std::string>{"{judge}"});
    CHECK(tt::unknownPlaceholders("", true).empty());
}

// ===========================================================================
// TCP 文本：设置与校验
// ===========================================================================
TEST_CASE("Q15c-P2 tcp text: settings come from the params with defaults; terminators map to bytes") {
    tt::Settings s = tt::settingsOf(configOf("{}"));
    CHECK(s.bServer);
    CHECK(s.nPort == 23000);
    CHECK(s.strTerm == "\r\n");
    CHECK(s.strResultTemplate == tt::kDefaultResultTemplate);
    CHECK(s.bSendErrors);
    s = tt::settingsOf(configOf(R"({"mode":"client","host":"10.0.0.2","port":502,"terminator":"lf","resultTemplate":"","stateTemplate":"S {to}","sendErrors":false,"reconnectSec":0.5})"));
    CHECK_FALSE(s.bServer);
    CHECK(s.strHost == "10.0.0.2");
    CHECK(s.nPort == 502);
    CHECK(s.strTerm == "\n");
    CHECK(s.strResultTemplate.empty());   // 20261020 ZJH 空 = 不推
    CHECK(s.strStateTemplate == "S {to}");
    CHECK_FALSE(s.bSendErrors);
    CHECK(s.dReconnectSec == 0.5);
    CHECK(tt::settingsOf(configOf(R"({"terminator":"cr"})")).strTerm == "\r");
    CHECK(tt::isIpv4("0.0.0.0"));
    CHECK(tt::isIpv4("192.168.1.255"));
    for (const char* sz : {"", "1.2.3", "1.2.3.4.5", "256.1.1.1", "a.b.c.d", "1..2.3", "1.2.3.4 ", "1234.1.1.1"}) {
        INFO(std::string(sz));
        CHECK_FALSE(tt::isIpv4(sz));
    }
}

TEST_CASE("Q15c-P2 tcp text: validation flags the client host, bind address, privileged ports and unknown placeholders and greys the other mode") {
    // 20261029 ZJH 审核 A4-6：监听全部网卡要给黄色提醒，这几条看别的项，监听地址改成只许本机（不带进那条提醒）
    kit::JsonValue v = parsed(tt::validateJson(configOf(R"({"bind":"127.0.0.1"})")));
    CHECK(v["messages"].size() == 0);
    CHECK(v["disabled"].size() == 2);
    CHECK(v["disabled"].at(0).toStr() == "host");
    v = parsed(tt::validateJson(configOf(R"({"mode":"client","host":""})")));
    CHECK(v["fields"]["host"].toStr() == "error");
    CHECK(v["disabled"].at(0).toStr() == "bind");
    v = parsed(tt::validateJson(configOf(R"({"mode":"client","host":"plc.local"})")));
    CHECK(v["fields"]["host"].toStr() == "error");   // 20261020 ZJH 不解析主机名（取舍 C-m）
    v = parsed(tt::validateJson(configOf(R"({"mode":"client","host":"localhost"})")));
    CHECK_FALSE(v["fields"].has("host"));
    v = parsed(tt::validateJson(configOf(R"({"bind":"any"})")));
    CHECK(v["fields"]["bind"].toStr() == "error");
    v = parsed(tt::validateJson(configOf(R"({"mode":"client","host":"1.2.3.4","bind":"any"})")));
    CHECK_FALSE(v["fields"].has("bind"));   // 20261020 ZJH 客户端不看监听地址
    v = parsed(tt::validateJson(configOf(R"({"bind":"127.0.0.1","port":80,"resultTemplate":"{x}","stateTemplate":"{y} {to}"})")));   // 20261029 ZJH 只许本机：同上
    CHECK(v["fields"]["port"].toStr() == "warning");
    CHECK(v["fields"]["resultTemplate"].toStr() == "warning");
    CHECK(v["fields"]["stateTemplate"].toStr() == "warning");
    CHECK(v["messages"].size() == 3);
    CHECK(v["messages"].at(1)["text"].toStr().find("{x}") != std::string::npos);
    v = parsed(tt::validateJson(configOf(R"({"bind":"127.0.0.1","resultTemplate":""})")));   // 20261029 ZJH 只许本机：同上
    REQUIRE(v["messages"].size() == 1);
    CHECK(v["messages"].at(0)["level"].toStr() == "info");
    // 20261020 ZJH 参数声明本身是合法 JSON，键齐
    const kit::JsonValue specs = parsed(tt::paramSpecsJson());
    REQUIRE(specs.isArray());
    std::vector<std::string> vecKeys;
    for (size_t i = 0; i < specs.size(); ++i) vecKeys.push_back(specs.at(i)["key"].toStr());
    CHECK(vecKeys == std::vector<std::string>{"mode", "bind", "host", "port", "maxClients", "reconnectSec", "terminator", "resultTemplate", "stateTemplate", "sendErrors"});
}

// ===========================================================================
// 20261020 ZJH Q15c 评审修正补的用例
// ===========================================================================
TEST_CASE("Q15c review comm kit: integer, out-of-range and depth limits behave at their edges, and the query loop gives up after eight tries") {
    CHECK(parsed("1e19").toInt(-7) == -7);                 // 20261020 ZJH 超出 long long：缺省
    CHECK(parsed("-9000000000000000000").toInt() == -9000000000000000000LL);
    CHECK(std::isinf(parsed("1e999").toDouble()));         // 20261020 ZJH 超范围交给 strtod：±inf
    CHECK(parsed("-1e999").toDouble() < 0.0);
    CHECK(parsed("1e-999").toDouble() == 0.0);             // 20261020 ZJH 下溢：0
    CHECK(parsed("1e-999").numberText() == "1e-999");
    std::string str65(65, '[');                             // 20261020 ZJH 65 层：最深一层的深度是 64，照收
    str65 += std::string(65, ']');
    CHECK(kit::parseJson(str65, nullptr));
    std::string str66(66, '[');                             // 20261020 ZJH 66 层：超过上限
    str66 += std::string(66, ']');
    CHECK_FALSE(kit::parseJson(str66, nullptr));
    int nCalls = 0;   // 20261020 ZJH 永远放不下：试 8 次放弃
    CHECK(kit::hostQuery([&nCalls](char*, int n) { ++nCalls; return n + 100; }).empty());
    CHECK(nCalls == 8);
    const int aTypes[] = {QUARTZ_COMM_EVENT_STATE_CHANGED, QUARTZ_COMM_EVENT_READY, QUARTZ_COMM_EVENT_RECIPE_PREPARED, QUARTZ_COMM_EVENT_RECIPE_UNPREPARED,
                          QUARTZ_COMM_EVENT_JOB_STARTED, QUARTZ_COMM_EVENT_RESULT_READY, QUARTZ_COMM_EVENT_ERROR, QUARTZ_COMM_EVENT_ACTION_DONE, QUARTZ_COMM_EVENT_SHUTDOWN};
    const char* const aNames[] = {"StateChanged", "Ready", "RecipePrepared", "RecipeUnprepared", "JobStarted", "ResultReady", "Error", "ActionDone", "Shutdown"};
    for (int i = 0; i < 9; ++i) CHECK(std::string(kit::eventName(aTypes[i])) == aNames[i]);
}

TEST_CASE("Q15c review tcp text: ids are range-checked, arguments must be UTF-8, and the new reply and push lines have their documented shape") {
    CHECK(tt::parseCommand("PREPARE 2147483647").strError.empty());
    CHECK(tt::parseCommand("PREPARE 2147483648").strError == "bad recipe number");
    CHECK(tt::parseCommand("RESULT 4294967295").nNumber == 4294967295LL);
    CHECK(tt::parseCommand("RESULT 4294967297").strError == "bad result id");   // 20261020 ZJH 评审 A-M4：不回绕成 1 号
    CHECK(tt::parseCommand("START \xD6\xD0").strError == "arguments must be UTF-8");   // 20261020 ZJH GBK 的「中」（评审 A-M6）
    CHECK(tt::parseCommand("START 中文 P-1").strError.empty());
    CHECK(tt::isValidUtf8("A\xC3\xA9\xE4\xB8\xAD\xF0\x9F\x98\x80"));
    for (const char* sz : {"\x80", "\xC3", "\xC0\x80", "\xE0\x80\x80", "\xED\xA0\x80", "\xF4\x90\x80\x80", "\xF8\x88\x80\x80\x80", "\xE4\xB8"}) {
        INFO(std::string(sz).size());
        CHECK_FALSE(tt::isValidUtf8(sz));   // 20261020 ZJH 孤立续字节、截断、过长编码、代理区、超出 U+10FFFF、5 字节
    }
    CHECK(tt::resultReply("R {resultId}", sampleResult()) == "OK RESULT R 7");   // 20261020 ZJH 评审 B-I2：应答一律 OK / ERR 开头
    CHECK(tt::faultLine(0x2401, "相机\n掉线") == "FAULT 0x2401 相机 掉线");      // 20261020 ZJH 评审 B-M9：不叫 ERROR（与 ERR 前缀相同）
    CHECK(tt::faultLine(5, "") == "FAULT 0x5");
    CHECK(tt::droppedLine(3) == "DROPPED 3");
    CHECK(tt::helpReply() == "OK HELP AUTO PREPARE UNPREPARE SINGLE START HALT STOP ABORT RESET STATUS RECIPES RESULT PING HELP");
    kit::JsonValue v = parsed(tt::validateJson(configOf(R"({"mode":"client","host":"0.0.0.0"})")));
    CHECK(v["fields"]["host"].toStr() == "error");   // 20261020 ZJH 评审 A-M5：0.0.0.0 不是能连的对端
}

// ===========================================================================
// 20261029 ZJH 全仓审核 A4（通讯插件）第 6、7 条
// ===========================================================================
// 20261029 ZJH 审核 A4-6：服务端缺省监听 0.0.0.0、没有认证就能 START / ABORT / HALT，校验页原来一个字不提（REST 与 OPC UA 对外开放时都给黄色提醒）。
// 缺省值**不改**：实例配置里没写 bind 键时宿主按声明的缺省补（CommPluginModel tidyCommParams），改缺省会把现场对外监听的实例悄悄改成只许本机、PLC 连不上
TEST_CASE("审核 A4-6 TCP 文本：服务端监听非本机地址时校验给黄色提醒（没有认证、不加密、对外可启停）；只许本机与客户端不提醒") {
    kit::JsonValue v = parsed(tt::validateJson(configOf("{}")));   // 20261029 ZJH 缺省：0.0.0.0
    CHECK(v["fields"]["bind"].toStr() == "warning");
    REQUIRE(v["messages"].size() == 1);
    CHECK(v["messages"].at(0)["level"].toStr() == "warning");
    CHECK(v["messages"].at(0)["text"].toStr().find("认证") != std::string::npos);   // 20261029 ZJH 说清没有认证
    CHECK(v["messages"].at(0)["text"].toStr().find("启停") != std::string::npos);   // 20261029 ZJH 说清对外可启停
    v = parsed(tt::validateJson(configOf(R"({"bind":"192.168.1.5"})")));   // 20261029 ZJH 某一块网卡：同样对外
    CHECK(v["fields"]["bind"].toStr() == "warning");
    v = parsed(tt::validateJson(configOf(R"({"bind":"127.0.0.1"})")));    // 20261029 ZJH 只许本机：不提醒
    CHECK_FALSE(v["fields"].has("bind"));
    CHECK(v["messages"].size() == 0);
    v = parsed(tt::validateJson(configOf(R"({"mode":"client","host":"1.2.3.4"})")));   // 20261029 ZJH 客户端不监听：不提醒
    CHECK_FALSE(v["fields"].has("bind"));
    CHECK(tt::settingsOf(configOf("{}")).strBind == "0.0.0.0");   // 20261029 ZJH 缺省照旧（理由见用例头注）
}

// 20261029 ZJH 审核 A4-7：「推错误」的参数提示写的是「ERROR <码> <原因>」，实际推的是 FAULT（评审 B-M9 改过名）——照提示写解析的对端永远等不到
TEST_CASE("审核 A4-7 TCP 文本：「推错误」的参数提示与实际推送的前缀一致（FAULT，不是 ERROR）") {
    const kit::JsonValue specs = parsed(tt::paramSpecsJson());   // 20261029 ZJH 参数声明
    REQUIRE(specs.isArray());
    std::string strHint;   // 20261029 ZJH sendErrors 的提示
    for (size_t i = 0; i < specs.size(); ++i) {
        if (specs.at(i)["key"].toStr() == "sendErrors") strHint = specs.at(i)["hint"].toStr();   // 20261029 ZJH 找到那一项
    }
    REQUIRE_FALSE(strHint.empty());
    CHECK(strHint.find("FAULT") != std::string::npos);    // 20261029 ZJH 提示里写的前缀
    CHECK(strHint.find("ERROR") == std::string::npos);    // 20261029 ZJH 旧名不许再出现
    CHECK(tt::faultLine(1, "x").rfind("FAULT ", 0) == 0);  // 20261029 ZJH 实际推送就是这个前缀
}
