// 20261020 ZJH Q15e-P2 REST 插件纯逻辑的用例（设计 docs/superpowers/specs/2026-10-20-quartz-q15e-rest-design.md R3–R8、R11，取舍 E-b…E-g）：
// 内存数据库（号、容量与保留率回收、分页四种组合、会话 UUID）；事件 → 库（作业起止、结果、错误、状态变化、动作结论）；
// 请求 → 应答（每个端点的 JSON 照 MERLIC 字段名、400 / 403 / 404 / 405 / 503、动作体校验 → 宿主动作 JSON）；参数与校验
#include <doctest/doctest.h>
#include "RestApi.h"   // 20261020 ZJH 被测

#include <string>
#include <vector>

namespace kit = quartz::commkit;
namespace rh = quartz::resthttp;
namespace rs = quartz::reststore;
namespace ra = quartz::restapi;

namespace {   // 20261020 ZJH 本文件私有

kit::JsonValue parsed(const std::string& s) {
    kit::JsonValue v;
    std::string strErr;
    INFO(s);
    REQUIRE_MESSAGE(kit::parseJson(s, &v, &strErr), strErr);
    return v;
}

// 20261020 ZJH 拼一个请求（方法 + 目标 + 体）
rh::Request request(const std::string& strMethod, const std::string& strTarget, const std::string& strBody = std::string(), const std::string& strExtra = std::string()) {
    std::string s = strMethod + " " + strTarget + " HTTP/1.1\r\nHost: 127.0.0.1:8040\r\n" + strExtra;   // 20261020 ZJH 请求文字（评审 A-I1：HTTP/1.1 要带 Host）
    if (strMethod == "POST") s += "Content-Type: application/json\r\nContent-Length: " + std::to_string(strBody.size()) + "\r\n";   // 20261020 ZJH POST 要是 JSON、带长度
    s += "\r\n" + strBody;
    rh::Request req;
    std::size_t nUsed = 0;
    int nStatus = 0;
    std::string strWhy;
    REQUIRE(rh::takeRequest(s, &req, &nUsed, &nStatus, &strWhy) == rh::Parse::Ok);
    return req;
}

// 20261020 ZJH 假宿主：状态、配方表可改；入队的动作记下，返回码可设
struct FakeHost {
    std::string strStatus = R"({"state":"Ready","recipeNo":1,"jobId":0,"takenOver":false})";
    std::string strRecipes = R"([{"recipeNo":1,"name":"甲","prepared":true},{"recipeNo":2,"name":"乙","prepared":false}])";
    std::vector<std::string> vecQueued;   // 20261020 ZJH 入队的宿主动作 JSON
    int nRc = 0;                          // 20261020 ZJH 入队的返回码
    ra::HostPort port() {
        ra::HostPort h;
        h.fnStatus = [this] { return strStatus; };
        h.fnRecipes = [this] { return strRecipes; };
        h.fnQueue = [this](const std::string& s, std::string* pErr) {
            if (nRc != 0) { *pErr = "refused " + std::to_string(nRc); return nRc; }
            vecQueued.push_back(s);
            return 0;
        };
        return h;
    }
};

ra::Model freshModel() {
    ra::Model m;
    m.reset(ra::Settings(), "11111111-2222-4333-8444-555555555555");
    return m;
}

void feed(ra::Model& m, int nType, const std::string& strJson) { m.onEvent(nType, parsed(strJson)); }

}   // namespace

// ===========================================================================
// 内存数据库
// ===========================================================================
TEST_CASE("Q15e-P2 rest store: entries stay ordered by id, are replaced in place and reclaimed from the oldest down to the retention rate") {
    rs::Store st(1000, 50);   // 20261020 ZJH 1000 字节、留 50 %
    for (unsigned long long i = 1; i <= 5; ++i) st.put(rs::Entry{i, -1, -1, std::string(36, 'x')});   // 20261020 ZJH 每条 36 + 64 = 100 字节
    CHECK(st.size() == 5);
    CHECK(st.bytes() == 500);
    st.put(rs::Entry{3, -1, -1, "y"});   // 20261020 ZJH 同号换掉
    CHECK(st.size() == 5);
    CHECK(st.find(3)->strJson == "y");
    CHECK(st.bytes() == 465);
    for (unsigned long long i = 6; i <= 10; ++i) st.put(rs::Entry{i, -1, -1, std::string(36, 'x')});
    CHECK(st.size() == 10);   // 20261020 ZJH 965 字节：没超
    st.put(rs::Entry{11, -1, -1, std::string(36, 'x')});   // 20261020 ZJH 1065：超了 → 丢到 <= 500
    CHECK(st.bytes() <= 500);
    CHECK(st.find(1) == nullptr);
    CHECK(st.find(11) != nullptr);
    CHECK(st.oldestId() == 7);   // 20261020 ZJH 1–6 丢了（3 号只有 65 字节，所以多丢到 6）
    st.put(rs::Entry{2, -1, -1, "late"});   // 20261020 ZJH 号比现有的小（不该有）：按号插到前面
    CHECK(st.oldestId() == 2);
    st.clear();
    CHECK(st.size() == 0);
    CHECK(st.bytes() == 0);
}

TEST_CASE("Q15e-P2 rest store: pagination takes limit entries from the chosen end inside the open after/before range") {
    rs::Store st(1 << 20, 70);
    for (unsigned long long i = 1; i <= 10; ++i) st.put(rs::Entry{i, static_cast<long long>(i % 2), -1, std::to_string(i)});
    const auto ids = [](const std::vector<const rs::Entry*>& v) {
        std::string s;   // 20261020 ZJH 号连起来
        for (const rs::Entry* e : v) s += (s.empty() ? "" : ",") + std::to_string(e->nId);
        return s;
    };
    rs::PageQuery q;
    q.nLimit = 3;
    CHECK(ids(st.page(q)) == "10,9,8");   // 20261020 ZJH 缺省 new_to_old：最新的三条、从新到旧
    q.bOldToNew = true;
    CHECK(ids(st.page(q)) == "1,2,3");
    q.bHasAfter = true;
    q.nAfter = 4;
    CHECK(ids(st.page(q)) == "5,6,7");   // 20261020 ZJH after 开区间
    q.bHasBefore = true;
    q.nBefore = 7;
    q.nLimit = 10;
    CHECK(ids(st.page(q)) == "5,6");     // 20261020 ZJH before 开区间
    q.bOldToNew = false;
    CHECK(ids(st.page(q)) == "6,5");
    q.nAfter = 7;
    CHECK(ids(st.page(q)).empty());      // 20261020 ZJH 区间空
    rs::PageQuery q2;
    q2.nLimit = 2;
    CHECK(ids(st.page(q2, [](const rs::Entry& e) { return e.nRecipe == 1; })) == "9,7");   // 20261020 ZJH 先筛再取
    CHECK(st.any([](const rs::Entry& e) { return e.nRecipe == 0; }));
    CHECK_FALSE(st.any([](const rs::Entry& e) { return e.nRecipe == 5; }));
}

TEST_CASE("Q15e-P2 rest store: page parameters follow MERLIC's limits and names; the session id is a UUID v4") {
    const auto parse = [](std::vector<std::pair<std::string, std::string>> vec, rs::PageQuery* pQ, std::string* pWhy) {
        return rs::parsePage([&vec](const char* szKey, bool* pFound) {
            for (const auto& pr : vec) {
                if (pr.first == szKey) { *pFound = true; return pr.second; }
            }
            *pFound = false;
            return std::string();
        }, pQ, pWhy);
    };
    rs::PageQuery q;
    std::string strWhy;
    CHECK_FALSE(parse({}, &q, &strWhy));
    CHECK(strWhy.find("'limit' is required") != std::string::npos);   // 20261020 ZJH limit 必填（Q15e 变异 S07：核原因，不只是「被拒」）
    CHECK_FALSE(parse({{"limit", "0"}}, &q, &strWhy));
    CHECK_FALSE(parse({{"limit", "1001"}}, &q, &strWhy));
    CHECK_FALSE(parse({{"limit", "5x"}}, &q, &strWhy));
    CHECK_FALSE(parse({{"limit", "5"}, {"after", "-1"}}, &q, &strWhy));
    CHECK_FALSE(parse({{"limit", "5"}, {"before", ""}}, &q, &strWhy));
    CHECK_FALSE(parse({{"limit", "5"}, {"direction", "up"}}, &q, &strWhy));
    REQUIRE(parse({{"limit", "1000"}, {"after", "3"}, {"before", "9"}, {"direction", "old_to_new"}}, &q, &strWhy));
    CHECK(q.nLimit == 1000);
    CHECK(q.bHasAfter);
    CHECK(q.nAfter == 3);
    CHECK(q.bHasBefore);
    CHECK(q.nBefore == 9);
    CHECK(q.bOldToNew);
    REQUIRE(parse({{"limit", "1"}, {"direction", "new_to_old"}}, &q, &strWhy));
    CHECK_FALSE(q.bOldToNew);
    CHECK_FALSE(q.bHasAfter);
    CHECK(rs::newSessionId(0, 0) == "00000000-0000-4000-8000-000000000000");   // 20261020 ZJH 版本位 4、变体位 10
    CHECK(rs::newSessionId(~0ull, ~0ull) == "ffffffff-ffff-4fff-bfff-ffffffffffff");
    const std::string s1 = rs::newSessionId();
    CHECK(s1.size() == 36);
    CHECK(s1[14] == '4');
    CHECK(s1 != rs::newSessionId());
}

// ===========================================================================
// 事件 → 库
// ===========================================================================
TEST_CASE("Q15e-P2 rest api: host events become jobs, results, errors and events in MERLIC's shapes") {
    ra::Model m = freshModel();
    FakeHost host;
    feed(m, QUARTZ_COMM_EVENT_STATE_CHANGED, R"({"from":"Initialized","to":"Ready","stateCode":0,"busy":false,"takenOver":false})");
    feed(m, QUARTZ_COMM_EVENT_JOB_STARTED, R"({"jobId":7,"recipeNo":1,"continuous":true,"measId":"M-1","partId":""})");
    feed(m, QUARTZ_COMM_EVENT_RESULT_READY,
         R"({"resultId":41,"jobId":7,"recipeNo":1,"state":"Completed","judge":"OK","timestamp":"2026-10-20T01:02:03.004Z","measId":"M-1","partId":"",)"
         R"("values":[{"name":"宽","valid":true,"value":2.50},{"name":"坏","valid":false,"value":null},{"name":"多","valid":true,"value":1,"values":[1,2]},{"name":"宽","valid":true,"value":"x"}]})");
    feed(m, QUARTZ_COMM_EVENT_ERROR, R"({"code":10241,"why":"区域读写不成：重连中","source":"Plc"})");   // 20261020 ZJH 0x2801：C 位 8（通道）→ Communicator
    // 20261020 ZJH 作业：Executing、连续、measId 原样、partId 空串 = null
    rh::Request req = request("GET", "/api/v1/jobs/7");
    ra::Reply r = m.handle(req, host.port(), true, true);
    CHECK(r.nStatus == 200);
    CHECK(r.strBody == R"({"job_id":7,"recipe_id":1,"status":"Executing","job_type":"ContinuousJob","parameters":[],"meas_id":"M-1","part_id":null})");
    // 20261020 ZJH 结果：content 按名字、无效的不写、多值数组、同名第二个加 #2；没有计时与图像
    r = m.handle(request("GET", "/api/v1/results/41"), host.port(), true, true);
    CHECK(r.strBody == R"({"result_id":41,"recipe_id":1,"job_id":7,"result_state":"Completed","meas_id":"M-1","part_id":null,"processing_times":null,)"
                       R"("creation_date_rfc3339":"2026-10-20T01:02:03.004Z","content":{"宽":2.50,"多":[1,2],"宽#2":"x"},"data_components":{}})");
    // 20261020 ZJH Q15f-P1：宿主带了计时 → processing_times 照 MERLIC 的四个键（数照原文）
    CHECK(ra::visionResultJson(parsed(R"({"resultId":42,"jobId":7,"recipeNo":1,"state":"Completed","timestamp":"t","measId":"","partId":"",)"
                                      R"("timing":{"execStart":"2026-10-20T01:02:02.900Z","execEnd":"2026-10-20T01:02:03.004Z","acqMs":0.368,"procMs":103.5},"values":[]})"))
              .find(R"("processing_times":{"execution_start_date_rfc3339":"2026-10-20T01:02:02.900Z","execution_end_date_rfc3339":"2026-10-20T01:02:03.004Z",)"
                    R"("acquisition_duration_ms":0.368,"processing_duration_ms":103.5})") != std::string::npos);
    CHECK(ra::processingTimesJson(parsed("null")) == "null");
    // 20261020 ZJH 错误：组件按码（评审 A-M3 / B-I6）、brief 到第一个冒号、cause / action_id 为 null
    r = m.handle(request("GET", "/api/v1/errors/1"), host.port(), true, true);
    CHECK(r.strBody == R"({"error_id":1,"severity":"Error","component":"Communicator","code":10241,"cause":null,"action_id":null,"brief":"区域读写不成","message":"区域读写不成：重连中"})");
    // 20261020 ZJH 事件：StateChanged、JobStarted、ResultReady、Error 依次 1–4 号
    r = m.handle(request("GET", "/api/v1/events?limit=10&direction=old_to_new"), host.port(), true, true);
    const kit::JsonValue ev = parsed(r.strBody);
    REQUIRE(ev.size() == 4);
    CHECK(kit::jsonDump(ev.at(0)) ==R"({"event_id":1,"data":{"kind":"StateChanged","from":"Initialized","to":"Ready","action_cause":null},"cause":{"action_id":null,"origin":{"kind":"VisionSystem","origin_id":null}}})");
    CHECK(ev.at(1)["data"]["kind"].toStr() == "JobStarted");
    CHECK(ev.at(1)["data"]["job_id"].toInt() == 7);
    CHECK(ev.at(2)["data"]["kind"].toStr() == "ResultReady");
    CHECK(ev.at(2)["data"]["result_id"].toInt() == 41);
    CHECK(ev.at(3)["data"]["error_id"].toInt() == 1);
    // 20261020 ZJH Ready{7}：作业结束；Ready{0}（开机 / 复位 / 准备配方之后进就绪）不记（评审 B-I2：照 MERLIC 只在作业结束时）
    feed(m, QUARTZ_COMM_EVENT_READY, R"({"jobId":7})");
    CHECK(parsed(m.handle(request("GET", "/api/v1/jobs/7"), host.port(), true, true).strBody)["status"].toStr() == "Finished");
    CHECK(parsed(m.handle(request("GET", "/api/v1/events/5"), host.port(), true, true).strBody)["data"]["job_id"].toInt() == 7);
    feed(m, QUARTZ_COMM_EVENT_READY, R"({"jobId":0})");
    CHECK(m.handle(request("GET", "/api/v1/events/6"), host.port(), true, true).nStatus == 404);
    CHECK(m.events().size() == 5);
}

// ===========================================================================
// 请求 → 应答
// ===========================================================================
TEST_CASE("Q15e-P2 rest api: the state machine and recipe list are read from the host when requested") {
    ra::Model m = freshModel();
    FakeHost host;
    ra::Reply r = m.handle(request("GET", "/api/v1/state_machine"), host.port(), true, true);
    CHECK(r.nStatus == 200);
    CHECK(r.strContentType == "application/json");
    CHECK(r.strBody == R"({"state":"Ready","prepared_recipes":[1],"running_job":null})");
    host.strStatus = R"({"state":"ContinuousExecution","recipeNo":0,"jobId":9,"takenOver":false})";
    CHECK(m.handle(request("GET", "/api/v1/state_machine"), host.port(), true, true).strBody == R"({"state":"ContinuousExecution","prepared_recipes":[0],"running_job":9})");   // 20261020 ZJH 评审 B-I1：方案不在方案库也照报 0 号
    host.strStatus = R"({"state":"Initialized","recipeNo":0,"jobId":0,"takenOver":false})";
    CHECK(m.handle(request("GET", "/api/v1/state_machine"), host.port(), true, true).strBody == R"({"state":"Initialized","prepared_recipes":[],"running_job":null})");   // 20261020 ZJH 没装方案：空
    host.strStatus = R"({"state":"Ready","recipeNo":1,"jobId":9,"takenOver":true})";
    CHECK(m.handle(request("GET", "/api/v1/state_machine"), host.port(), true, true).strBody == R"({"state":"FrontendAccess","prepared_recipes":[1],"running_job":null})");
    r = m.handle(request("GET", "/api/v1/recipes"), host.port(), true, true);
    CHECK(r.strBody == R"([{"recipe_id":1,"description":"甲","is_prepared":true,"acquisition_sequence":null,"inputs":[],"outputs":[],"output_data":[]},)"
                       R"({"recipe_id":2,"description":"乙","is_prepared":false,"acquisition_sequence":null,"inputs":[],"outputs":[],"output_data":[]}])");
    host.strStatus = "not json";   // 20261020 ZJH 宿主快照读不出：503
    CHECK(m.handle(request("GET", "/api/v1/state_machine"), host.port(), true, true).nStatus == 503);
}

TEST_CASE("Q15e-P2 rest api: actions are validated, queued as host actions with a rest user id, and their status follows ActionDone") {
    ra::Model m = freshModel();
    FakeHost host;
    // 20261020 ZJH 状态机动作：立即回 action_id
    ra::Reply r = m.handle(request("POST", "/api/v1/state_machine/actions", R"({"action":"Halt"})"), host.port(), true, true);
    CHECK(r.nStatus == 200);
    CHECK(r.strBody == R"({"action_id":1})");
    REQUIRE(host.vecQueued.size() == 1);
    CHECK(host.vecQueued[0] == R"({"action":"Halt","userId":"rest:1"})");
    CHECK(m.handle(request("GET", "/api/v1/state_machine/actions/1/status"), host.port(), true, true).strBody == R"({"status":"Pending","errors":[]})");
    CHECK_FALSE(m.actionSettled(1));
    feed(m, QUARTZ_COMM_EVENT_ACTION_DONE, R"({"actionId":5,"jobId":0,"userId":"rest:1","action":"Halt","ok":true,"code":0,"why":""})");
    CHECK(m.actionSettled(1));
    CHECK(m.handle(request("GET", "/api/v1/recipes/actions/1/status"), host.port(), true, true).strBody == R"({"status":"Succeeded","errors":[]})");   // 20261020 ZJH 两个 status 端点查同一个库
    // 20261020 ZJH 准备配方：宿主动作带 recipeId，回 {action_id, job_id: null}
    r = m.handle(request("POST", "/api/v1/recipes/actions", R"({"action":"PrepareRecipe","recipe_id":2})"), host.port(), true, true);
    CHECK(r.strBody == R"({"action_id":2,"job_id":null})");
    CHECK(r.nWaitAction == 0);
    CHECK(host.vecQueued[1] == R"({"action":"PrepareRecipe","recipeId":2,"userId":"rest:2"})");
    // 20261020 ZJH 开始作业：带 measId / partId 交宿主，挂起等结论（取舍 E-e）；结论带作业号 → job_id
    r = m.handle(request("POST", "/api/v1/recipes/actions", R"({"action":"StartSingleJob","recipe_id":1,"parameters":[],"meas_id":"M-9","part_id":null})"), host.port(), true, true);
    CHECK(r.nWaitAction == 3);
    CHECK(r.strBody.empty());
    CHECK(host.vecQueued[2] == R"({"action":"StartSingleJob","recipeId":1,"measId":"M-9","userId":"rest:3"})");
    CHECK(m.recipeActionReply(3) == R"({"action_id":3,"job_id":null})");   // 20261020 ZJH 等不到：null
    feed(m, QUARTZ_COMM_EVENT_ACTION_DONE, R"({"actionId":7,"jobId":12,"userId":"rest:3","action":"StartSingleJob","ok":true,"code":0,"why":""})");
    CHECK(m.recipeActionReply(3) == R"({"action_id":3,"job_id":12})");
    // 20261020 ZJH 失败：Failed、记一条错误（cause = 动作、action_id = 本插件的号、VisionSystem）并列在 status 的 errors 里
    m.handle(request("POST", "/api/v1/recipes/actions", R"({"action":"StartContinuous","recipe_id":2})"), host.port(), true, true);
    feed(m, QUARTZ_COMM_EVENT_ACTION_DONE, R"({"actionId":8,"jobId":0,"userId":"rest:4","action":"StartContinuous","ok":false,"code":9218,"why":"配方 2 没准备（准备着的是 1）"})");
    const kit::JsonValue st = parsed(m.handle(request("GET", "/api/v1/recipes/actions/4/status"), host.port(), true, true).strBody);
    CHECK(st["status"].toStr() == "Failed");
    REQUIRE(st["errors"].size() == 1);
    CHECK(kit::jsonDump(st["errors"].at(0)) == R"({"error_id":1,"severity":"Error","component":"VisionSystem","code":9218,"cause":"StartContinuous","action_id":4,"brief":"配方 2 没准备（准备着的是 1）","message":"配方 2 没准备（准备着的是 1）"})");
    // 20261020 ZJH SelectModeAutomatic 失败：cause 写 MERLIC 的 SelectMode
    m.handle(request("POST", "/api/v1/state_machine/actions", R"({"action":"SelectModeAutomatic"})"), host.port(), true, true);
    feed(m, QUARTZ_COMM_EVENT_ACTION_DONE, R"({"actionId":9,"jobId":0,"userId":"rest:5","action":"SelectModeAutomatic","ok":false,"code":9218,"why":"x"})");
    CHECK(parsed(m.handle(request("GET", "/api/v1/errors/2"), host.port(), true, true).strBody)["cause"].toStr() == "SelectMode");
    // 20261020 ZJH 别的插件的 ActionDone（userId 不是 rest:）不认
    feed(m, QUARTZ_COMM_EVENT_ACTION_DONE, R"({"actionId":10,"jobId":0,"userId":"mqtt:1","action":"Halt","ok":false,"code":1,"why":"y"})");
    CHECK(m.errors().size() == 2);
}

TEST_CASE("Q15e-P2 rest api: bad action bodies, a monitor-only instance and host refusals get 400 / 403 / 503") {
    ra::Model m = freshModel();
    FakeHost host;
    const auto post = [&](const char* szPath, const std::string& strBody) { return m.handle(request("POST", szPath, strBody), host.port(), true, true); };
    CHECK(post("/api/v1/state_machine/actions", "nope").nStatus == 400);
    CHECK(post("/api/v1/state_machine/actions", "[1]").nStatus == 400);
    CHECK(post("/api/v1/state_machine/actions", R"({"action":"PrepareRecipe"})").nStatus == 400);   // 20261020 ZJH 不是这个端点的动作
    CHECK(post("/api/v1/recipes/actions", R"({"action":"Halt","recipe_id":1})").nStatus == 400);
    CHECK(post("/api/v1/recipes/actions", R"({"action":"PrepareRecipe"})").nStatus == 400);         // 20261020 ZJH 缺 recipe_id
    CHECK(post("/api/v1/recipes/actions", R"({"action":"PrepareRecipe","recipe_id":"2"})").nStatus == 400);   // 20261020 ZJH 串不行（规格是整数）
    CHECK(post("/api/v1/recipes/actions", R"({"action":"PrepareRecipe","recipe_id":-1})").nStatus == 400);
    CHECK(post("/api/v1/recipes/actions", R"({"action":"PrepareRecipe","recipe_id":1.5})").nStatus == 400);
    CHECK(post("/api/v1/recipes/actions", R"({"action":"StartSingleJob","recipe_id":1,"parameters":[3.5]})").nStatus == 400);   // 20261020 ZJH 迭代参数不支持
    CHECK(post("/api/v1/recipes/actions", R"({"action":"StartSingleJob","recipe_id":1,"parameters":{}})").nStatus == 400);
    CHECK(post("/api/v1/recipes/actions", R"({"action":"StartSingleJob","recipe_id":1,"meas_id":5})").nStatus == 400);
    CHECK(post("/api/v1/recipes/actions", std::string(R"({"action":"StartSingleJob","recipe_id":1,"meas_id":")") + "\xBC\xD7" + "\"}").nStatus == 400);   // 20261020 ZJH 不是 UTF-8
    CHECK(host.vecQueued.empty());   // 20261020 ZJH 一个都没交宿主
    const kit::JsonValue err = parsed(post("/api/v1/recipes/actions", R"({"action":"PrepareRecipe"})").strBody);
    CHECK(err["kind"].toStr() == "BadRequest");
    CHECK(err["message"].toStr().find("recipe_id") != std::string::npos);
    // 20261020 ZJH 只有监视权限：403
    CHECK(m.handle(request("POST", "/api/v1/state_machine/actions", R"({"action":"Halt"})"), host.port(), false, true).nStatus == 403);
    // 20261020 ZJH 宿主当场拒：3 → 400，别的 → 503；被拒的不占号
    host.nRc = 3;
    CHECK(post("/api/v1/state_machine/actions", R"({"action":"Halt"})").nStatus == 400);
    host.nRc = 5;
    const ra::Reply r = post("/api/v1/state_machine/actions", R"({"action":"Halt"})");
    CHECK(r.nStatus == 503);
    CHECK(parsed(r.strBody)["message"].toStr() == "refused 5");
    host.nRc = 0;
    CHECK(post("/api/v1/state_machine/actions", R"({"action":"Halt"})").strBody == R"({"action_id":1})");
}

TEST_CASE("Q15e-P2 rest api: lists are paged and filtered by recipe or job; unknown ids, paths and methods get 404 / 400 / 405") {
    ra::Model m = freshModel();
    FakeHost host;
    feed(m, QUARTZ_COMM_EVENT_JOB_STARTED, R"({"jobId":1,"recipeNo":1,"continuous":false,"measId":"","partId":""})");
    feed(m, QUARTZ_COMM_EVENT_JOB_STARTED, R"({"jobId":2,"recipeNo":2,"continuous":true,"measId":"","partId":""})");
    for (int i = 1; i <= 5; ++i) {   // 20261020 ZJH 结果 1–5：单数属作业 1 / 配方 1，双数属作业 2 / 配方 2
        const int nJob = i % 2 ? 1 : 2;
        feed(m, QUARTZ_COMM_EVENT_RESULT_READY, R"({"resultId":)" + std::to_string(i) + R"(,"jobId":)" + std::to_string(nJob) + R"(,"recipeNo":)" + std::to_string(nJob) +
                                                    R"(,"state":"Completed","timestamp":"t","measId":"","partId":"","values":[]})");
    }
    const auto ids = [&](const std::string& strTarget, const char* szKey) {
        const ra::Reply r = m.handle(request("GET", strTarget), host.port(), true, true);
        INFO(strTarget);
        REQUIRE(r.nStatus == 200);
        const kit::JsonValue arr = parsed(r.strBody);
        std::string s;   // 20261020 ZJH 号连起来
        for (std::size_t i = 0; i < arr.size(); ++i) s += (s.empty() ? "" : ",") + arr.at(i)[szKey].numberText();
        return s;
    };
    CHECK(ids("/api/v1/results?limit=2", "result_id") == "5,4");
    CHECK(ids("/api/v1/results?limit=10&after=1&before=5&direction=old_to_new", "result_id") == "2,3,4");
    CHECK(ids("/api/v1/recipes/1/results?limit=10", "result_id") == "5,3,1");
    CHECK(ids("/api/v1/jobs/2/results?limit=10&direction=old_to_new", "result_id") == "2,4");
    CHECK(ids("/api/v1/jobs?limit=10", "job_id") == "2,1");
    CHECK(ids("/api/v1/recipes/2/jobs?limit=10", "job_id") == "2");
    CHECK(ids("/api/v1/recipes/2/results?limit=10&after=4", "result_id").empty());
    // 20261020 ZJH 404：没有的号、没有的配方 / 作业、图像、没有的路径（结尾多一个 / 也算）
    const auto status = [&](const std::string& strMethod, const std::string& strTarget) { return m.handle(request(strMethod, strTarget), host.port(), true, true).nStatus; };
    CHECK(status("GET", "/api/v1/results/99") == 404);
    CHECK(status("GET", "/api/v1/jobs/99") == 404);
    CHECK(status("GET", "/api/v1/jobs/99/results?limit=1") == 404);
    CHECK(status("GET", "/api/v1/recipes/9/results?limit=1") == 404);   // 20261020 ZJH 配方表里没有、库里也没有
    CHECK(status("GET", "/api/v1/recipes/9/jobs?limit=1") == 404);
    CHECK(status("GET", "/api/v1/errors/1") == 404);
    CHECK(status("GET", "/api/v1/events/99") == 404);
    CHECK(status("GET", "/api/v1/state_machine/actions/1/status") == 404);
    CHECK(status("GET", "/api/v1/results/1/data/0.png") == 404);
    CHECK(status("GET", "/api/v1/results/1/data/0.jpg") == 404);
    CHECK(status("GET", "/api/v1/results/") == 404);
    CHECK(status("GET", "/api/v2/results") == 404);
    CHECK(status("GET", "/favicon.ico") == 404);
    // 20261020 ZJH 400：号不是数、分页参数不对
    CHECK(status("GET", "/api/v1/results/abc") == 400);
    CHECK(status("GET", "/api/v1/jobs/-1") == 400);
    CHECK(status("GET", "/api/v1/results") == 400);   // 20261020 ZJH 缺 limit
    CHECK(status("GET", "/api/v1/results?limit=5&direction=sideways") == 400);
    // 20261020 ZJH 405 + Allow：方法不对；HEAD 同 GET
    const ra::Reply r = m.handle(request("POST", "/api/v1/results?limit=1"), host.port(), true, true);
    CHECK(r.nStatus == 405);
    CHECK(r.strExtraHeaders == "\r\nAllow: GET, HEAD");
    CHECK(m.handle(request("GET", "/api/v1/state_machine/actions"), host.port(), true, true).strExtraHeaders == "\r\nAllow: POST");
    CHECK(status("DELETE", "/api/v1/jobs/1") == 405);
    CHECK(status("HEAD", "/api/v1/jobs/1") == 200);
    CHECK(parsed(m.handle(request("GET", "/nope"), host.port(), true, true).strBody)["kind"].toStr() == "NotFound");
}

TEST_CASE("Q15e-P2 rest api: state changes are recorded once, a take-over reads as FrontendAccess, and leaving execution finishes running jobs") {
    ra::Model m = freshModel();
    FakeHost host;
    feed(m, QUARTZ_COMM_EVENT_STATE_CHANGED, R"({"from":"Ready","to":"ContinuousExecution","stateCode":0,"busy":false,"takenOver":false})");
    feed(m, QUARTZ_COMM_EVENT_JOB_STARTED, R"({"jobId":3,"recipeNo":1,"continuous":true,"measId":"","partId":""})");
    feed(m, QUARTZ_COMM_EVENT_STATE_CHANGED, R"({"from":"ContinuousExecution","to":"ContinuousExecution","stateCode":0,"busy":true,"takenOver":false})");   // 20261020 ZJH 只变忙：不记
    feed(m, QUARTZ_COMM_EVENT_STATE_CHANGED, R"({"from":"ContinuousExecution","to":"ContinuousExecution","stateCode":264,"busy":false,"takenOver":true})");   // 20261020 ZJH 接管
    feed(m, QUARTZ_COMM_EVENT_STATE_CHANGED, R"({"from":"ContinuousExecution","to":"Halted","stateCode":0,"busy":false,"takenOver":false})");   // 20261020 ZJH 停机：没有 Ready
    const kit::JsonValue ev = parsed(m.handle(request("GET", "/api/v1/events?limit=10&direction=old_to_new"), host.port(), true, true).strBody);
    REQUIRE(ev.size() == 4);   // 20261020 ZJH StateChanged ×3 + JobStarted
    CHECK(ev.at(2)["data"]["from"].toStr() == "ContinuousExecution");
    CHECK(ev.at(2)["data"]["to"].toStr() == "FrontendAccess");
    CHECK(ev.at(3)["data"]["from"].toStr() == "FrontendAccess");
    CHECK(ev.at(3)["data"]["to"].toStr() == "Halted");
    CHECK(parsed(m.handle(request("GET", "/api/v1/jobs/3"), host.port(), true, true).strBody)["status"].toStr() == "Finished");
    // 20261020 ZJH 换会话：库清空、号从 1 起
    m.reset(ra::Settings(), "other");
    CHECK(m.session() == "other");
    CHECK(m.events().size() == 0);
    CHECK(m.jobs().size() == 0);
    feed(m, QUARTZ_COMM_EVENT_ERROR, R"({"code":1,"why":"a","source":"Boot"})");
    CHECK(parsed(m.handle(request("GET", "/api/v1/errors/1"), host.port(), true, true).strBody)["component"].toStr() == "VisionSystem");
}

TEST_CASE("Q15e-P2 rest api: the web app and OpenAPI document are served; the web app can be switched off") {
    ra::Model m = freshModel();
    FakeHost host;
    ra::Reply r = m.handle(request("GET", "/"), host.port(), true, true);
    CHECK(r.nStatus == 200);
    CHECK(r.strContentType == "text/html; charset=utf-8");
    CHECK(r.strBody.find("<title>Quartz REST</title>") != std::string::npos);
    CHECK(r.strBody.find("/state_machine/actions") != std::string::npos);
    CHECK(m.handle(request("GET", "/index.html"), host.port(), true, true).nStatus == 200);
    CHECK(m.handle(request("GET", "/"), host.port(), true, false).nStatus == 404);   // 20261020 ZJH 关了
    CHECK(m.handle(request("POST", "/", "{}"), host.port(), true, true).nStatus == 405);
    CHECK(r.strExtraHeaders.find("X-Frame-Options: DENY") != std::string::npos);   // 20261020 ZJH 评审 A-M7：不许被别的页面套住
    CHECK(r.strExtraHeaders.find("frame-ancestors 'none'") != std::string::npos);
    // 20261020 ZJH 评审 B-I3：规格是合法 JSON（也是合法 YAML）；网页关了文档照给；两个名字同一份
    r = m.handle(request("GET", "/api/v1/openapi.json"), host.port(), true, false);
    CHECK(r.nStatus == 200);
    CHECK(r.strContentType == "application/json");
    const ra::Reply rYaml = m.handle(request("GET", "/api/v1/openapi.yaml"), host.port(), true, false);
    CHECK(rYaml.strBody == r.strBody);
    CHECK(rYaml.strContentType == "application/yaml; charset=utf-8");
    const kit::JsonValue spec = parsed(r.strBody);
    CHECK(spec["openapi"].toStr() == "3.1.0");
    const kit::JsonValue& paths = spec["paths"];
    // 20261020 ZJH 路径集合 = 路由表
    const std::vector<std::string> vecWant = {"/state_machine", "/state_machine/actions", "/state_machine/actions/{action_id}/status", "/recipes", "/recipes/actions",
                                              "/recipes/actions/{action_id}/status", "/recipes/{recipe_id}/jobs", "/recipes/{recipe_id}/results", "/jobs", "/jobs/{job_id}",
                                              "/jobs/{job_id}/results", "/events", "/events/{event_id}", "/results", "/results/{result_id}", "/errors", "/errors/{error_id}"};
    REQUIRE(paths.size() == vecWant.size());
    for (std::size_t i = 0; i < paths.size(); ++i) {
        INFO(paths.keyAt(i));
        CHECK(std::find(vecWant.begin(), vecWant.end(), paths.keyAt(i)) != vecWant.end());
        const kit::JsonValue& item = paths.at(i);
        for (std::size_t k = 0; k < item.size(); ++k) {
            const kit::JsonValue& op = item.at(k);   // 20261020 ZJH 一个 Operation：只许认得的键、每个应答有 description 或 $ref
            for (std::size_t j = 0; j < op.size(); ++j) {
                const std::string& strKey = op.keyAt(j);
                CHECK((strKey == "summary" || strKey == "description" || strKey == "parameters" || strKey == "requestBody" || strKey == "responses"));
            }
            const kit::JsonValue& resp = op["responses"];
            REQUIRE(resp.size() > 0);
            for (std::size_t j = 0; j < resp.size(); ++j) CHECK((resp.at(j).has("description") || resp.at(j).has("$ref")));
        }
    }
    // 20261020 ZJH Q15f-P1：VisionResult 的 processing_times 是 null 或 ProcessingTimes（四个键都必填），引用的模式在
    const kit::JsonValue& schemas = spec["components"]["schemas"];   // 20261020 ZJH 全部模式
    const kit::JsonValue& pt = schemas["VisionResult"]["properties"]["processing_times"]["oneOf"];   // 20261020 ZJH 两种取值
    REQUIRE(pt.size() == 2);
    CHECK(pt.at(0)["type"].toStr() == "null");
    CHECK(pt.at(1)["$ref"].toStr() == "#/components/schemas/ProcessingTimes");
    CHECK(schemas["ProcessingTimes"]["required"].size() == 4);
}

TEST_CASE("Q15e-P2 rest api: settings default like MERLIC and validation flags the address") {
    kit::InstanceConfig cfg;
    REQUIRE(kit::parseInstanceConfig(R"({"id":2,"name":"r","access":"both","logLevel":"info","params":{}})", &cfg));
    const ra::Settings s = ra::settingsOf(cfg);
    CHECK(s.strBind == "127.0.0.1");
    CHECK(s.nPort == 8040);
    CHECK(s.bServeWebApp);
    CHECK(s.nEventMb == 64);
    CHECK(s.nResultMb == 128);
    CHECK(s.nErrorMb == 16);
    CHECK(s.nRetainPercent == 70);
    CHECK(parsed(ra::validateJson(cfg))["messages"].size() == 0);
    REQUIRE(kit::parseInstanceConfig(R"({"id":2,"name":"r","access":"both","logLevel":"info","params":{"bindAddress":"host.local"}})", &cfg));
    CHECK(parsed(ra::validateJson(cfg))["fields"]["bindAddress"].toStr() == "error");
    REQUIRE(kit::parseInstanceConfig(R"({"id":2,"name":"r","access":"both","logLevel":"info","params":{"bindAddress":"0.0.0.0"}})", &cfg));
    CHECK(parsed(ra::validateJson(cfg))["fields"]["bindAddress"].toStr() == "warning");   // 20261020 ZJH 对外开放：提醒没有认证
    CHECK(parsed(ra::paramSpecsJson()).size() == 9);
    CHECK(s.dStartWaitSec == 3.0);
    CHECK(s.dIdleTimeoutSec == 60.0);
    CHECK_FALSE(ra::isIpv4("010.0.0.1"));   // 20261020 ZJH 评审 A-M12a：前导零
    CHECK(ra::isIpv4("10.0.0.0"));
    CHECK(ra::isIpv4("192.168.1.10"));
    CHECK_FALSE(ra::isIpv4("192.168.1"));
    CHECK_FALSE(ra::isIpv4("256.1.1.1"));
    CHECK(ra::briefOf("产线忙：另一个动作") == "产线忙");
    // 20261020 ZJH 组件与严重级按码 0xSCNN（评审 A-M3 / B-I6 / B-M7）
    CHECK(ra::componentOfCode(0x2801) == std::string("Communicator"));
    CHECK(ra::componentOfCode(0x2402) == std::string("VisionSystem"));
    CHECK(ra::componentOfCode(0x2110) == std::string("VisionSystem"));
    CHECK(ra::componentOfCode(0x2201) == std::string("VisionSystem"));
    CHECK(ra::severityOfCode(0x4112) == std::string("Warning"));
    CHECK(ra::severityOfCode(0x1101) == std::string("Critical"));
    CHECK(ra::severityOfCode(0x2402) == std::string("Error"));
    CHECK(ra::severityOfCode(0x2D01) == std::string("Error"));
    // 20261020 ZJH brief 的三种断法与 80 字（评审 B-M12）
    CHECK(ra::briefOf("相机掉线。重连中") == "相机掉线");
    CHECK(ra::briefOf("line one\nline two") == "line one");
    CHECK(ra::briefOf(std::string(100, 'x')).size() == 80);
}

// ===========================================================================
// 20261020 ZJH Q15e 评审补的用例
// ===========================================================================
TEST_CASE("Q15e review rest api: Host, Content-Type and cross-site checks stop browser-borne requests (CSRF, DNS rebinding)") {
    ra::Model m = freshModel();
    FakeHost host;
    const auto raw = [&](const std::string& strText) {   // 20261020 ZJH 原样的请求文字
        rh::Request req;
        std::size_t nUsed = 0;
        int nStatus = 0;
        std::string strWhy;
        REQUIRE(rh::takeRequest(strText, &req, &nUsed, &nStatus, &strWhy) == rh::Parse::Ok);
        return m.handle(req, host.port(), true, true);
    };
    const std::string strBody = R"({"action":"Halt"})";   // 20261020 ZJH 体
    const std::string strLen = "Content-Length: " + std::to_string(strBody.size()) + "\r\n";
    // 20261020 ZJH 表单 enctype=text/plain / no-cors fetch 发的：415，宿主一个都没收到
    CHECK(raw("POST /api/v1/state_machine/actions HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: text/plain\r\n" + strLen + "\r\n" + strBody).nStatus == 415);
    CHECK(raw("POST /api/v1/state_machine/actions HTTP/1.1\r\nHost: 127.0.0.1\r\n" + strLen + "\r\n" + strBody).nStatus == 415);   // 20261020 ZJH 不带类型
    CHECK(host.vecQueued.empty());
    CHECK(raw("POST /api/v1/state_machine/actions HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: Application/JSON; charset=utf-8\r\n" + strLen + "\r\n" + strBody).nStatus == 200);   // 20261020 ZJH 不分大小写、带参数照收
    // 20261020 ZJH Host：缺 → 400；别的名字（DNS 重绑定）→ 421；IPv4 / localhost（带不带端口）照收；1.0 可以不带
    CHECK(raw("GET /api/v1/state_machine HTTP/1.1\r\n\r\n").nStatus == 400);
    CHECK(raw("GET /api/v1/state_machine HTTP/1.1\r\nHost: evil.example:8040\r\n\r\n").nStatus == 421);
    CHECK(raw("GET /api/v1/state_machine HTTP/1.1\r\nHost: 127.0.0.1:x\r\n\r\n").nStatus == 421);
    CHECK(raw("GET /api/v1/state_machine HTTP/1.1\r\nHost: LOCALHOST:8040\r\n\r\n").nStatus == 200);
    CHECK(raw("GET /api/v1/state_machine HTTP/1.1\r\nHost: 192.168.1.20\r\n\r\n").nStatus == 200);
    CHECK(raw("GET /api/v1/state_machine HTTP/1.0\r\n\r\n").nStatus == 200);
    // 20261020 ZJH 浏览器标了跨站的：403
    CHECK(raw("GET /api/v1/results?limit=1 HTTP/1.1\r\nHost: 127.0.0.1\r\nSec-Fetch-Site: cross-site\r\n\r\n").nStatus == 403);
    CHECK(raw("GET /api/v1/results?limit=1 HTTP/1.1\r\nHost: 127.0.0.1\r\nSec-Fetch-Site: same-origin\r\n\r\n").nStatus == 200);
}

TEST_CASE("Q15e review rest api: a recipe that is not in the library reads as recipe 0 while it is loaded") {
    ra::Model m = freshModel();
    FakeHost host;
    host.strStatus = R"({"state":"Ready","recipeNo":0,"jobId":0,"takenOver":false})";
    CHECK(m.handle(request("GET", "/api/v1/state_machine"), host.port(), true, true).strBody == R"({"state":"Ready","prepared_recipes":[0],"running_job":null})");
    const kit::JsonValue arr = parsed(m.handle(request("GET", "/api/v1/recipes"), host.port(), true, true).strBody);
    REQUIRE(arr.size() == 3);   // 20261020 ZJH 0 号 + 方案库里的两个
    CHECK(arr.at(0)["recipe_id"].toInt() == 0);
    CHECK(arr.at(0)["is_prepared"].toBool());
    CHECK(m.handle(request("GET", "/api/v1/recipes/0/jobs?limit=5"), host.port(), true, true).strBody == "[]");   // 20261020 ZJH 0 号「装着」：还没跑过 → []、不是 404
    host.strStatus = R"({"state":"Initialized","recipeNo":0,"jobId":0,"takenOver":false})";
    CHECK(parsed(m.handle(request("GET", "/api/v1/recipes"), host.port(), true, true).strBody).size() == 2);
    CHECK(m.handle(request("GET", "/api/v1/recipes/0/jobs?limit=5"), host.port(), true, true).nStatus == 404);
}

TEST_CASE("Q15e review rest api: both halves of the per-recipe and per-job 404 rule") {
    ra::Model m = freshModel();
    FakeHost host;
    host.strRecipes = R"([{"recipeNo":1,"name":"甲","prepared":true},{"recipeNo":3,"name":"丙","prepared":false}])";
    host.strStatus = R"({"state":"Initialized","recipeNo":0,"jobId":0,"takenOver":false})";
    // 20261020 ZJH 配方表里有、库里没有：200 []
    CHECK(m.handle(request("GET", "/api/v1/recipes/3/results?limit=5"), host.port(), true, true).strBody == "[]");
    CHECK(m.handle(request("GET", "/api/v1/recipes/3/jobs?limit=5"), host.port(), true, true).strBody == "[]");
    // 20261020 ZJH 配方表里没有、库里有（删掉的方案 / 0 号跑出来的）：200 有这一条
    feed(m, QUARTZ_COMM_EVENT_RESULT_READY, R"({"resultId":5,"jobId":4,"recipeNo":7,"state":"Completed","timestamp":"t","measId":"","partId":"","values":[]})");
    CHECK(parsed(m.handle(request("GET", "/api/v1/recipes/7/results?limit=5"), host.port(), true, true).strBody).size() == 1);
    // 20261020 ZJH 作业在、还没出结果：200 []；作业不在、结果在：200 有这一条
    feed(m, QUARTZ_COMM_EVENT_JOB_STARTED, R"({"jobId":9,"recipeNo":1,"continuous":false,"measId":"","partId":""})");
    CHECK(m.handle(request("GET", "/api/v1/jobs/9/results?limit=5"), host.port(), true, true).strBody == "[]");
    CHECK(parsed(m.handle(request("GET", "/api/v1/jobs/4/results?limit=5"), host.port(), true, true).strBody).size() == 1);
    CHECK(m.handle(request("GET", "/api/v1/jobs/4"), host.port(), true, true).nStatus == 404);
}

TEST_CASE("Q15e review rest api: a failed action claims the error event it caused; warnings of successful actions are kept") {
    ra::Model m = freshModel();
    FakeHost host;
    // 20261020 ZJH 插件发的开始作业起不来：宿主先发 Error（source Plugin）、再发 ActionDone 失败 → 只有一条错误，带 cause 与 action_id（评审 A-M3 / B-I6）
    m.handle(request("POST", "/api/v1/recipes/actions", R"({"action":"StartSingleJob","recipe_id":1})"), host.port(), true, true);
    feed(m, QUARTZ_COMM_EVENT_ERROR, R"({"code":8464,"why":"启动失败：相机起不来","source":"Plugin"})");
    feed(m, QUARTZ_COMM_EVENT_ACTION_DONE, R"({"actionId":1,"jobId":0,"userId":"rest:1","action":"StartSingleJob","ok":false,"code":8464,"why":"启动失败：相机起不来"})");
    REQUIRE(m.errors().size() == 1);
    CHECK(m.handle(request("GET", "/api/v1/errors/1"), host.port(), true, true).strBody ==
          R"({"error_id":1,"severity":"Error","component":"VisionSystem","code":8464,"cause":"StartSingleJob","action_id":1,"brief":"启动失败","message":"启动失败：相机起不来"})");
    CHECK(parsed(m.handle(request("GET", "/api/v1/recipes/actions/1/status"), host.port(), true, true).strBody)["errors"].size() == 1);
    // 20261020 ZJH 别人（PLC）引起的同码错误不被认领：另记一条
    m.handle(request("POST", "/api/v1/state_machine/actions", R"({"action":"Reset"})"), host.port(), true, true);
    feed(m, QUARTZ_COMM_EVENT_ERROR, R"({"code":8465,"why":"x","source":"Plc"})");
    feed(m, QUARTZ_COMM_EVENT_ACTION_DONE, R"({"actionId":2,"jobId":0,"userId":"rest:2","action":"Reset","ok":false,"code":8465,"why":"x"})");
    CHECK(m.errors().size() == 3);
    // 20261020 ZJH 做成了但带警告码（停止超时按中止收尾 0x4112）：Succeeded + 一条 Warning（评审 B-M7）
    m.handle(request("POST", "/api/v1/state_machine/actions", R"({"action":"Stop"})"), host.port(), true, true);
    feed(m, QUARTZ_COMM_EVENT_ACTION_DONE, R"({"actionId":3,"jobId":0,"userId":"rest:3","action":"Stop","ok":true,"code":16658,"why":"优雅停止超时：已按中止收尾"})");
    const kit::JsonValue st = parsed(m.handle(request("GET", "/api/v1/state_machine/actions/3/status"), host.port(), true, true).strBody);
    CHECK(st["status"].toStr() == "Succeeded");
    REQUIRE(st["errors"].size() == 1);
    CHECK(st["errors"].at(0)["severity"].toStr() == "Warning");
    CHECK(st["errors"].at(0)["cause"].toStr() == "Stop");
    // 20261020 ZJH 动作已被回收（或不认得）也照记错误（评审 A-M12b）
    feed(m, QUARTZ_COMM_EVENT_ACTION_DONE, R"({"actionId":9,"jobId":0,"userId":"rest:99","action":"Halt","ok":false,"code":9218,"why":"y"})");
    CHECK(m.errors().size() == 5);
}

TEST_CASE("Q15e review rest api: null values are left out of content, names repeat as #2 / #3, and seeding picks up the running job") {
    ra::Model m = freshModel();
    FakeHost host;
    feed(m, QUARTZ_COMM_EVENT_RESULT_READY,
         R"({"resultId":1,"jobId":1,"recipeNo":1,"state":"Completed","timestamp":"t","measId":"","partId":"",)"
         R"("values":[{"name":"a","valid":true,"value":null},{"name":"b","valid":true,"value":1},{"name":"b","valid":true,"value":2},{"name":"b","valid":true,"value":3}]})");
    CHECK(parsed(m.handle(request("GET", "/api/v1/results/1"), host.port(), true, true).strBody)["content"].has("a") == false);   // 20261020 ZJH 评审 A-M8 / B-M8
    CHECK(kit::jsonDump(parsed(m.handle(request("GET", "/api/v1/results/1"), host.port(), true, true).strBody)["content"]) == R"({"b":1,"b#2":2,"b#3":3})");
    // 20261020 ZJH 起实例时接管着、作业 4 在跑（评审 A-M2 / B-M10）：交还记 FrontendAccess → ContinuousExecution；/jobs/4 查得到
    ra::Model m2 = freshModel();
    m2.seed(R"({"state":"ContinuousExecution","recipeNo":2,"jobId":4,"takenOver":true})");
    CHECK(parsed(m2.handle(request("GET", "/api/v1/jobs/4"), host.port(), true, true).strBody)["status"].toStr() == "Executing");
    feed(m2, QUARTZ_COMM_EVENT_STATE_CHANGED, R"({"from":"ContinuousExecution","to":"ContinuousExecution","stateCode":0,"busy":false,"takenOver":false})");
    const kit::JsonValue ev = parsed(m2.handle(request("GET", "/api/v1/events?limit=5"), host.port(), true, true).strBody);
    REQUIRE(ev.size() == 1);
    CHECK(ev.at(0)["data"]["from"].toStr() == "FrontendAccess");
    CHECK(ev.at(0)["data"]["to"].toStr() == "ContinuousExecution");
    // 20261020 ZJH 起来后第一次只变状态码：不记自转移
    ra::Model m3 = freshModel();
    m3.seed(R"({"state":"Ready","recipeNo":1,"jobId":0,"takenOver":false})");
    feed(m3, QUARTZ_COMM_EVENT_STATE_CHANGED, R"({"from":"Ready","to":"Ready","stateCode":5,"busy":true,"takenOver":false})");
    CHECK(m3.events().size() == 0);
}

TEST_CASE("Q15e review rest api: a page stops at about 2 MiB; recipe ids are capped; parameters null is accepted") {
    ra::Model m = freshModel();
    FakeHost host;
    const std::string strBig(600 * 1024, 'x');   // 20261020 ZJH 一条约 600 KiB 的结果
    for (int i = 1; i <= 5; ++i) {
        feed(m, QUARTZ_COMM_EVENT_RESULT_READY, R"({"resultId":)" + std::to_string(i) + R"(,"jobId":1,"recipeNo":1,"state":"Completed","timestamp":"t","measId":"","partId":"","values":[{"name":"s","valid":true,"value":")" + strBig + R"("}]})");
    }
    const kit::JsonValue arr = parsed(m.handle(request("GET", "/api/v1/results?limit=5"), host.port(), true, true).strBody);
    CHECK(arr.size() == 3);   // 20261020 ZJH 3 × 600 KiB 已到 2 MiB 边上：第 4 条不放（评审 A-I4）；客户端按 before 接着翻
    CHECK(arr.at(2)["result_id"].toInt() == 3);
    CHECK(parsed(m.handle(request("GET", "/api/v1/results?limit=5&before=3"), host.port(), true, true).strBody).size() == 2);
    // 20261020 ZJH 单条超预算也给（至少一条）
    ra::Model m2 = freshModel();
    feed(m2, QUARTZ_COMM_EVENT_RESULT_READY, R"({"resultId":1,"jobId":1,"recipeNo":1,"state":"Completed","timestamp":"t","measId":"","partId":"","values":[{"name":"s","valid":true,"value":")" + std::string(3 * 1024 * 1024, 'y') + R"("}]})");
    CHECK(parsed(m2.handle(request("GET", "/api/v1/results?limit=5"), host.port(), true, true).strBody).size() == 1);
    // 20261020 ZJH recipe_id 超 int 上限 → 400；parameters: null 照收（同不给）
    CHECK(m.handle(request("POST", "/api/v1/recipes/actions", R"({"action":"PrepareRecipe","recipe_id":2147483648})"), host.port(), true, true).nStatus == 400);
    CHECK(m.handle(request("POST", "/api/v1/recipes/actions", R"({"action":"PrepareRecipe","recipe_id":2147483647})"), host.port(), true, true).nStatus == 200);
    CHECK(m.handle(request("POST", "/api/v1/recipes/actions", R"({"action":"StartSingleJob","recipe_id":1,"parameters":null})"), host.port(), true, true).nWaitAction != 0);
}
