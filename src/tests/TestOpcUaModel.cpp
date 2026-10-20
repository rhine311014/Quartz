// 20261020 ZJH Q15g-P2 OPC UA 插件纯逻辑的用例（设计 docs/superpowers/specs/2026-10-20-quartz-q15g-opcua-design.md R3–R6，取舍 G-b…G-j）：
// 参数缺省与映射、校验（地址、端口、对外提醒、压灰）、宿主状态 → 三个状态机与 SystemInfo、各状态可调的方法（照 MERLIC 的表）、
// 类型映射、结果拆值与命名结果、结果状态号、Results 环形、Deque 队列、号的解析、Error 输出、错误事件的 Severity
#include <doctest/doctest.h>
#include "OpcUaModel.h"   // 20261020 ZJH 被测

#include <string>

namespace kit = quartz::commkit;
namespace op = quartz::opcua;

namespace {   // 20261020 ZJH 本文件私有

kit::InstanceConfig configOf(const std::string& strParams) {
    kit::InstanceConfig c;   // 20261020 ZJH 结果
    REQUIRE(kit::parseInstanceConfig((R"({"id":1,"name":"o","access":"both","logLevel":"info","params":)" + strParams + "}").c_str(), &c));
    return c;
}

kit::JsonValue parsed(const std::string& s) {
    kit::JsonValue v;
    std::string strErr;
    INFO(s);
    REQUIRE_MESSAGE(kit::parseJson(s, &v, &strErr), strErr);
    return v;
}

}   // namespace

TEST_CASE("Q15g-P2 opcua model: settings default like MERLIC, map their names and validate address and port") {
    op::Settings s = op::settingsOf(configOf("{}"));
    CHECK(s.strBind == "127.0.0.1");
    CHECK(s.nPort == 48010);
    CHECK(s.strSystemName == "VisionSystem");
    CHECK(s.nResultsCount == 10);
    CHECK(s.bShowRecipes);
    CHECK_FALSE(s.bNamedResults);
    CHECK(s.bVisionCompanion);
    CHECK(s.eMode == op::Mode::Deque);
    CHECK(s.nTimeoutMs == 1000);
    CHECK(s.nQueueSize == 10);
    CHECK_FALSE(s.bUseTimeoutArg);
    CHECK_FALSE(s.bUseMeasIdArg);
    CHECK_FALSE(s.bUsePartIdArg);
    s = op::settingsOf(configOf(R"({"mode":"sync","systemName":"","resultsCount":5000,"queueSize":-3,"useMeasIdArg":true})"));
    CHECK(s.eMode == op::Mode::Sync);
    CHECK(s.strSystemName == "VisionSystem");   // 20261020 ZJH 空 = 缺省
    CHECK(s.nResultsCount == 1000);             // 20261020 ZJH 钳到上限
    CHECK(s.nQueueSize == 0);
    CHECK(s.bUseMeasIdArg);
    CHECK(op::settingsOf(configOf(R"({"mode":"freeRunning"})")).eMode == op::Mode::FreeRunning);
    CHECK(op::settingsOf(configOf(R"({"mode":"x"})")).eMode == op::Mode::Deque);
    // 20261020 ZJH 声明：14 个参数、端口下限 1024
    const kit::JsonValue specs = parsed(op::paramSpecsJson());
    CHECK(specs.size() == 14);
    CHECK(specs.at(1)["min"].toInt() == 1024);
    // 20261020 ZJH 校验：本机地址没消息；对外黄；写错 / 端口 < 1024 红；VisionCompanion 关着时 JobExecutor 一类压灰
    CHECK(parsed(op::validateJson(configOf("{}")))["messages"].size() == 0);
    CHECK(parsed(op::validateJson(configOf(R"({"bindAddress":"0.0.0.0"})")))["fields"]["bindAddress"].toStr() == "warning");
    CHECK(parsed(op::validateJson(configOf(R"({"bindAddress":"localhost"})")))["fields"]["bindAddress"].toStr() == "error");
    CHECK(parsed(op::validateJson(configOf(R"({"bindAddress":"010.0.0.1"})")))["fields"]["bindAddress"].toStr() == "error");
    CHECK(parsed(op::validateJson(configOf(R"({"port":80})")))["fields"]["port"].toStr() == "error");
    CHECK(parsed(op::validateJson(configOf(R"({"port":1024})")))["messages"].size() == 0);
    CHECK(parsed(op::validateJson(configOf("{}")))["disabled"].size() == 0);
    CHECK(parsed(op::validateJson(configOf(R"({"visionCompanion":false})")))["disabled"].size() == 7);
    CHECK(op::isIpv4("192.168.1.10"));
    CHECK_FALSE(op::isIpv4("192.168.1"));
    CHECK_FALSE(op::isIpv4("192.168.1.256"));
    CHECK_FALSE(op::isIpv4("1.2.3.4.5"));
}

TEST_CASE("Q15g-P2 opcua model: host states map onto the vision, automatic and frontend state machines and SystemInfo ids") {
    op::StateView v = op::stateViewOf("Ready", false);
    CHECK(v.strVision == "Operational");
    CHECK(v.strAutomatic == "Ready");
    CHECK_FALSE(v.bFrontend);
    CHECK(v.strCompanion == "Ready");
    CHECK(v.nCompanionId == 6);
    CHECK(op::stateViewOf("Initialized", false).nCompanionId == 5);
    CHECK(op::stateViewOf("SingleExecution", false).nCompanionId == 7);
    CHECK(op::stateViewOf("ContinuousExecution", false).nCompanionId == 8);
    v = op::stateViewOf("Halted", false);   // 20261020 ZJH 停机：自动模式不活动
    CHECK(v.strVision == "Halted");
    CHECK(v.strAutomatic.empty());
    CHECK(v.nCompanionId == 2);
    CHECK(op::stateViewOf("Preoperational", false).nCompanionId == 1);
    CHECK(op::stateViewOf("Error", false).nCompanionId == 3);
    CHECK(op::stateViewOf("Whatever", false).strVision == "Error");   // 20261020 ZJH 认不出：按出错
    v = op::stateViewOf("ContinuousExecution", true);   // 20261020 ZJH 接管 = FrontendAccess
    CHECK(v.strVision == "Preoperational");
    CHECK(v.strAutomatic.empty());
    CHECK(v.bFrontend);
    CHECK(v.strCompanion == "FrontendAccess");
    CHECK(v.nCompanionId == 100);
}

TEST_CASE("Q15g-P2 opcua model: methods are callable only in the states of MERLIC's table and never while taken over") {
    using M = op::Method;
    const char* arrStates[] = {"Preoperational", "Initialized", "Ready", "SingleExecution", "ContinuousExecution", "Error", "Halted"};
    // 20261020 ZJH 期望表（台账 §5.1）：每行一个方法，七列 = 上面七个状态
    struct Row { M m; bool b[7]; };
    const Row rows[] = {
        {M::Abort, {false, false, false, true, true, false, false}},
        {M::Stop, {false, false, false, true, true, false, false}},
        {M::GetRecipeList, {false, true, true, true, true, false, false}},
        {M::GetResult, {false, true, true, true, true, false, false}},
        {M::PrepareRecipe, {false, true, true, true, true, false, false}},
        {M::UnprepareRecipe, {false, true, true, true, true, false, false}},
        {M::Halt, {true, true, true, true, true, true, false}},
        {M::Reset, {false, true, true, true, true, true, true}},
        {M::SelectModeAutomatic, {true, false, false, false, false, false, false}},
        {M::StartSingleJob, {false, false, true, false, false, false, false}},
        {M::StartContinuous, {false, false, true, false, false, false, false}},
    };
    for (const Row& r : rows) {   // 20261020 ZJH 逐个方法逐个状态
        for (int i = 0; i < 7; ++i) {
            INFO(op::actionNameOf(r.m) << " in " << arrStates[i]);
            CHECK(op::canCall(r.m, arrStates[i], false) == r.b[i]);
            CHECK_FALSE(op::canCall(r.m, arrStates[i], true));   // 20261020 ZJH 接管：都不能
        }
    }
    CHECK(std::string(op::actionNameOf(M::StartContinuous)) == "StartContinuous");
    CHECK(std::string(op::actionNameOf(M::GetResult)).empty());   // 20261020 ZJH 查询类没有动作
}

TEST_CASE("Q15g-P2 opcua model: result values carry their OPC UA types, invalid ones are flagged, named results read name=value") {
    CHECK(op::uaTypeOf("BOOL") == op::UaType::Boolean);
    CHECK(op::uaTypeOf("INT") == op::UaType::Int16);
    CHECK(op::uaTypeOf("DINT") == op::UaType::Int32);
    CHECK(op::uaTypeOf("REAL") == op::UaType::Float);
    CHECK(op::uaTypeOf("STRING") == op::UaType::String);
    CHECK(op::uaTypeOf("??") == op::UaType::String);
    CHECK(std::string(op::uaTypeName(op::UaType::Int16)) == "Int16");
    const std::vector<op::LayoutItem> lay = op::layoutOf(parsed(R"([{"name":"宽","type":"REAL","slot":0},{"name":"码","type":"STRING","slot":0}])"));
    REQUIRE(lay.size() == 2);
    CHECK(lay[0].strName == "宽");
    CHECK(lay[0].eType == op::UaType::Float);
    CHECK(op::layoutOf(parsed("{}")).empty());
    const kit::JsonValue rec = parsed(R"({"values":[{"name":"宽","type":"REAL","valid":true,"value":2.5},{"name":"坏","type":"DINT","valid":false,"value":null},)"
                                      R"({"name":"多","type":"DINT","valid":true,"value":1,"values":[1,2]},{"name":"空","type":"REAL","valid":true,"value":null}]})");
    const std::vector<op::ResultValue> vals = op::resultValuesOf(rec);
    REQUIRE(vals.size() == 4);
    CHECK(vals[0].bValid);
    CHECK(vals[0].eType == op::UaType::Float);
    CHECK_FALSE(vals[1].bValid);
    CHECK(vals[2].bMulti);
    CHECK(vals[2].value.size() == 2);
    CHECK_FALSE(vals[3].bValid);   // 20261020 ZJH 有效但值是 null（NaN 等）：当无效
    CHECK(op::namedText(vals[0]) == "宽=2.5");
    CHECK(op::namedText(vals[1]) == "坏=");
    CHECK(op::namedText(vals[2]) == "多=[1,2]");
    CHECK(op::resultStateCode("Completed") == 1);
    CHECK(op::resultStateCode("Processing") == 2);
    CHECK(op::resultStateCode("Aborted") == 3);
    CHECK(op::resultStateCode("Failed") == 4);
    CHECK(op::resultStateCode("") == 0);
}

TEST_CASE("Q15g-P2 opcua model: the results ring evicts the oldest, the deque queue drops the oldest and counts it") {
    op::ResultRing ring(2);   // 20261020 ZJH 两条
    CHECK(ring.push(1) == 0);
    CHECK(ring.push(2) == 0);
    CHECK(ring.push(3) == 1);   // 20261020 ZJH 挤掉 1
    CHECK(ring.ids().front() == 2);
    op::ResultRing none(0);     // 20261020 ZJH 0 = 不建文件夹：什么都不收
    CHECK(none.push(5) == 0);
    CHECK(none.ids().empty());
    op::ResultQueue q(2);   // 20261020 ZJH 队列两条
    q.push(parsed(R"({"resultId":1})"));
    q.push(parsed(R"({"resultId":2})"));
    q.push(parsed(R"({"resultId":3})"));   // 20261020 ZJH 满了：丢 1
    CHECK(q.size() == 2);
    CHECK(q.dropped() == 1);
    kit::JsonValue one;
    REQUIRE(q.pop(&one));
    CHECK(one["resultId"].toInt() == 2);   // 20261020 ZJH 最旧的先出
    REQUIRE(q.pop(&one));
    CHECK_FALSE(q.pop(&one));
    op::ResultQueue z(0);   // 20261020 ZJH 长度 0：来一条丢一条
    z.push(parsed("{}"));
    CHECK(z.size() == 0);
    CHECK(z.dropped() == 1);
    z.clear();
    CHECK(z.dropped() == 0);
}

TEST_CASE("Q15g-P2 opcua model: ids parse as positive decimals, errors become negative codes and error events take their severity from the code") {
    long long n = 0;
    CHECK(op::parseId("3", &n));
    CHECK(n == 3);
    CHECK(op::parseId("2147483647", &n));
    CHECK_FALSE(op::parseId("0", &n));
    CHECK_FALSE(op::parseId("", &n));
    CHECK_FALSE(op::parseId("-1", &n));
    CHECK_FALSE(op::parseId("3a", &n));
    CHECK_FALSE(op::parseId("2147483648", &n));
    CHECK_FALSE(op::parseId("03", &n));   // 20261020 ZJH Q15g 评审 A-M14：前导零不收（"03" 与 "3" 不是两种写法）
    CHECK_FALSE(op::parseId("00", &n));
    // 20261020 ZJH Q15g 评审 B-M3：Brief 同 MQTT——到第一个「：」/「。」/ 换行，最多 80 个字符
    CHECK(op::briefOf("相机掉线：甲工位") == "相机掉线");
    CHECK(op::briefOf("等帧超时。请查触发") == "等帧超时");
    CHECK(op::briefOf("line one\r\nline two") == "line one");
    CHECK(op::briefOf(std::string(100, 'x')).size() == 80);
    CHECK(op::errorOutputOf(true, 0x2404) == 0);
    CHECK(op::errorOutputOf(false, 0x2404) == -0x2404);
    CHECK(op::errorOutputOf(false, 0) == -0x2D01);   // 20261020 ZJH 没给码：当「没执行」
    CHECK(op::severityOfCode(0x1110) == 900);   // 20261020 ZJH 关键
    CHECK(op::severityOfCode(0x2404) == 700);   // 20261020 ZJH 错误
    CHECK(op::severityOfCode(0x4801) == 400);   // 20261020 ZJH 警告
    CHECK(op::severityOfCode(0) == 700);
}
