// 20261020 ZJH Q15f-P2 存结果插件纯逻辑的用例（设计 docs/superpowers/specs/2026-10-20-quartz-q15f-save-results-design.md R3–R5，取舍 F-c…F-f）：
// 参数缺省与映射、校验（目录空 / 展不开的变量 / 相对路径 / 按配方号覆盖的提醒）、环境变量展开、三种文件名（含 UTC 换算与另开的后缀）、
// 表头与行照 MERLIC 的格式串（全字段加引号、可选列、引号转义、无效值、多值、没有计时）
#include <doctest/doctest.h>
#include "SaveResultsCsv.h"   // 20261020 ZJH 被测

#include <map>
#include <string>
#include <vector>

namespace kit = quartz::commkit;
namespace sr = quartz::saveresults;

namespace {   // 20261020 ZJH 本文件私有

kit::InstanceConfig configOf(const std::string& strParams) {
    kit::InstanceConfig c;   // 20261020 ZJH 结果
    REQUIRE(kit::parseInstanceConfig((R"({"id":1,"name":"s","access":"monitor","logLevel":"info","params":)" + strParams + "}").c_str(), &c));
    return c;
}

kit::JsonValue parsed(const std::string& s) {
    kit::JsonValue v;
    std::string strErr;
    INFO(s);
    REQUIRE_MESSAGE(kit::parseJson(s, &v, &strErr), strErr);
    return v;
}

// 20261020 ZJH 假环境变量
std::string lookup(const std::string& strName, bool* pFound) {
    static const std::map<std::string, std::string> s_vars = {{"LOCALAPPDATA", "C:\\Users\\op\\AppData\\Local"}, {"DATA", "D:\\data"}, {"PCT", "D:\\100%"}};
    const auto it = s_vars.find(strName);
    *pFound = it != s_vars.end();
    return *pFound ? it->second : std::string();
}

}   // namespace

TEST_CASE("Q15f-P2 save results: settings default like MERLIC and map their names") {
    sr::Settings s = sr::settingsOf(configOf("{}"));
    CHECK_FALSE(s.bAddMeasId);
    CHECK_FALSE(s.bAddPartId);
    CHECK_FALSE(s.bAddTiming);
    CHECK(s.cDelim == ',');
    CHECK(s.eFileName == sr::FileName::TimeAndRecipe);
    CHECK(s.strDirectory == "%LOCALAPPDATA%\\Quartz\\results");
    s = sr::settingsOf(configOf(R"({"addMeasId":true,"addPartId":true,"addTiming":true,"delimiter":"tab","fileName":"dateAndRecipe","directory":"D:\\x"})"));
    CHECK(s.bAddMeasId);
    CHECK(s.bAddPartId);
    CHECK(s.bAddTiming);
    CHECK(s.cDelim == '\t');
    CHECK(s.eFileName == sr::FileName::DateAndRecipe);
    CHECK(s.strDirectory == "D:\\x");
    CHECK(sr::settingsOf(configOf(R"({"delimiter":"semicolon"})")).cDelim == ';');
    CHECK(sr::settingsOf(configOf(R"({"delimiter":"space"})")).cDelim == ' ');
    CHECK(sr::settingsOf(configOf(R"({"fileName":"recipe"})")).eFileName == sr::FileName::Recipe);
    // 20261020 ZJH 参数声明：6 个，目录的缺省里反斜杠是 JSON 转义过的
    const kit::JsonValue specs = parsed(sr::paramSpecsJson());
    REQUIRE(specs.size() == 6);
    CHECK(specs.at(4)["default"].toStr() == "%LOCALAPPDATA%\\Quartz\\results");
}

TEST_CASE("Q15f-P2 save results: environment variables expand and the directory is validated") {
    CHECK(sr::expandVars("%LOCALAPPDATA%\\Quartz", lookup) == "C:\\Users\\op\\AppData\\Local\\Quartz");
    CHECK(sr::expandVars("%DATA%\\%DATA%", lookup) == "D:\\data\\D:\\data");
    CHECK(sr::expandVars("%NOPE%\\x", lookup) == "%NOPE%\\x");   // 20261020 ZJH 找不到：原样
    CHECK(sr::expandVars("100%% ok", lookup) == "100% ok");
    CHECK(sr::expandVars("a%b", lookup) == "a%b");              // 20261020 ZJH 落单的 %
    CHECK(sr::isAbsolutePath("D:\\a"));
    CHECK(sr::isAbsolutePath("d:/a"));
    CHECK(sr::isAbsolutePath("\\\\server\\share"));
    CHECK_FALSE(sr::isAbsolutePath("results"));
    CHECK_FALSE(sr::isAbsolutePath("D:results"));
    CHECK(parsed(sr::validateJson(configOf("{}"), lookup))["messages"].size() == 0);
    CHECK(parsed(sr::validateJson(configOf(R"({"directory":""})"), lookup))["fields"]["directory"].toStr() == "error");
    CHECK(parsed(sr::validateJson(configOf(R"({"directory":"%NOPE%\\r"})"), lookup))["fields"]["directory"].toStr() == "error");
    CHECK(parsed(sr::validateJson(configOf(R"({"directory":"results"})"), lookup))["fields"]["directory"].toStr() == "error");
    CHECK(parsed(sr::validateJson(configOf(R"({"fileName":"recipe"})"), lookup))["fields"]["fileName"].toStr() == "warning");
    // 20261020 ZJH 评审 A-M7：找不到的变量报出来；%% 与变量值里本来的 % 都合法（不再在结果里找 %）
    bool bMissing = false;
    CHECK(sr::expandVars("%NOPE%\\x", lookup, &bMissing) == "%NOPE%\\x");
    CHECK(bMissing);
    CHECK(sr::expandVars("%DATA%\\100%%", lookup, &bMissing) == "D:\\data\\100%");
    CHECK_FALSE(bMissing);
    CHECK(parsed(sr::validateJson(configOf(R"({"directory":"D:\\data\\100%%"})"), lookup))["messages"].size() == 0);
    CHECK(parsed(sr::validateJson(configOf(R"({"directory":"%PCT%\\r"})"), lookup))["messages"].size() == 0);
    // 20261020 ZJH 起实例与校验共用的判据：问题文字、展开后的目录
    std::string strDir;
    CHECK(sr::directoryProblem("%DATA%\\r", lookup, &strDir).empty());
    CHECK(strDir == "D:\\data\\r");
    CHECK(sr::directoryProblem("", lookup, nullptr) == "目录不能空");
    CHECK(sr::directoryProblem("%NOPE%\\r", lookup, nullptr).find("找不到的环境变量") != std::string::npos);
    CHECK(sr::directoryProblem("r", lookup, nullptr).find("完整路径") != std::string::npos);
    // 20261020 ZJH 评审 B-I3：目录参数带「选目录」的控件提示
    CHECK(parsed(sr::paramSpecsJson()).at(4)["widget"].toStr() == "directory");
}

TEST_CASE("Q15f review save results: when a result switches files and which events close the open file") {
    sr::Settings s;   // 20261020 ZJH 缺省：时间格式
    sr::OpenState cur;   // 20261020 ZJH 开着的：3 号配方、20261020、两个值、后缀 0
    cur.bOpen = true;
    cur.nRecipe = 3;
    cur.strDate = "20261020";
    cur.vecNames = {"a", "b"};
    // 20261020 ZJH 没开着：从后缀 0 开
    sr::FileDecision d = sr::decideFile(s, sr::OpenState(), 3, "20261020", {"a"});
    CHECK(d.szCloseWhy == nullptr);
    CHECK(d.nNextSuffix == 0);
    // 20261020 ZJH 同配方同名单：接着写（时间格式跨天也不换）
    CHECK(sr::decideFile(s, cur, 3, "20261021", {"a", "b"}).szCloseWhy == nullptr);
    // 20261020 ZJH 配方变了：关，新配方从后缀 0 起（名单也变了也一样）
    d = sr::decideFile(s, cur, 4, "20261020", {"x"});
    REQUIRE(d.szCloseWhy != nullptr);
    CHECK(std::string(d.szCloseWhy) == "配方变了");
    CHECK(d.nNextSuffix == 0);
    // 20261020 ZJH 按日格式过了零点：关，后缀 0
    s.eFileName = sr::FileName::DateAndRecipe;
    d = sr::decideFile(s, cur, 3, "20261021", {"a", "b"});
    REQUIRE(d.szCloseWhy != nullptr);
    CHECK(std::string(d.szCloseWhy) == "换了一天");
    CHECK(d.nNextSuffix == 0);
    CHECK(sr::decideFile(s, cur, 3, "20261020", {"a", "b"}).szCloseWhy == nullptr);
    // 20261020 ZJH 名单变了：关，后缀 0 → 2、2 → 3（名单只换了次序也算变）
    d = sr::decideFile(s, cur, 3, "20261020", {"b", "a"});
    REQUIRE(d.szCloseWhy != nullptr);
    CHECK(std::string(d.szCloseWhy) == "结果的值名单变了");
    CHECK(d.nNextSuffix == 2);
    cur.nSuffix = 2;
    CHECK(sr::decideFile(s, cur, 3, "20261020", {"a"}).nNextSuffix == 3);
    CHECK(sr::nextSuffix(0) == 2);
    CHECK(sr::nextSuffix(1) == 2);
    CHECK(sr::nextSuffix(5) == 6);
    // 20261020 ZJH 事件：卸载关；准备别的配方关、准备同一个不关；离开就绪与运行关；别的不管
    CHECK(std::string(sr::closeReasonOfEvent(QUARTZ_COMM_EVENT_RECIPE_UNPREPARED, parsed(R"({"recipeNo":3})"), 3)) == "卸载了配方");
    CHECK(std::string(sr::closeReasonOfEvent(QUARTZ_COMM_EVENT_RECIPE_PREPARED, parsed(R"({"recipeNo":4})"), 3)) == "准备了别的配方");
    CHECK(sr::closeReasonOfEvent(QUARTZ_COMM_EVENT_RECIPE_PREPARED, parsed(R"({"recipeNo":3})"), 3) == nullptr);
    for (const char* szTo : {"Ready", "SingleExecution", "ContinuousExecution"}) {   // 20261020 ZJH 就绪与运行：不关
        CHECK(sr::closeReasonOfEvent(QUARTZ_COMM_EVENT_STATE_CHANGED, parsed(std::string(R"({"to":")") + szTo + "\"}"), 3) == nullptr);
    }
    for (const char* szTo : {"Halted", "Error", "Preoperational", "Initialized"}) {   // 20261020 ZJH 停机、出错、复位：关
        const char* szWhy = sr::closeReasonOfEvent(QUARTZ_COMM_EVENT_STATE_CHANGED, parsed(std::string(R"({"to":")") + szTo + "\"}"), 3);
        REQUIRE(szWhy != nullptr);
        CHECK(std::string(szWhy) == "产线停了");
    }
    CHECK(sr::closeReasonOfEvent(QUARTZ_COMM_EVENT_JOB_STARTED, parsed("{}"), 3) == nullptr);
    CHECK(sr::closeReasonOfEvent(QUARTZ_COMM_EVENT_READY, parsed("{}"), 3) == nullptr);
    // 20261020 ZJH 新的准备期：只有准备 / 卸载配方
    CHECK(sr::startsPreparePeriod(QUARTZ_COMM_EVENT_RECIPE_PREPARED));
    CHECK(sr::startsPreparePeriod(QUARTZ_COMM_EVENT_RECIPE_UNPREPARED));
    CHECK_FALSE(sr::startsPreparePeriod(QUARTZ_COMM_EVENT_STATE_CHANGED));
    CHECK_FALSE(sr::startsPreparePeriod(QUARTZ_COMM_EVENT_RESULT_READY));
}

TEST_CASE("Q15f-P2 save results: file names follow the three formats; a changed header gets a numbered file") {
    sr::Settings s;
    // 20261020 ZJH 2023-01-20T17:03:27Z = 1674234207 s（同 MERLIC 手册的例子）
    CHECK(sr::fileNameOf(s, 2, 1674234207000LL, "20230121", 0) == "20230120T170327Z-2.csv");
    CHECK(sr::fileNameOf(s, 2, 1674234207999LL, "20230121", 2) == "20230120T170327Z-2-2.csv");
    CHECK(sr::fileNameOf(s, 0, 0, "", 0) == "19700101T000000Z-0.csv");
    CHECK(sr::fileNameOf(s, 7, 951782400000LL, "", 0) == "20000229T000000Z-7.csv");   // 20261020 ZJH 闰日
    s.eFileName = sr::FileName::Recipe;
    CHECK(sr::fileNameOf(s, 3, 1674234207000LL, "20230121", 0) == "Quartz_recipe-3.csv");
    CHECK(sr::fileNameOf(s, 3, 1674234207000LL, "20230121", 3) == "Quartz_recipe-3-3.csv");
    s.eFileName = sr::FileName::DateAndRecipe;
    CHECK(sr::fileNameOf(s, 3, 1674234207000LL, "20230121", 0) == "20230121-3.csv");   // 20261020 ZJH 本地日期（东八区已是 21 号）
}

TEST_CASE("Q15f-P2 save results: header and rows follow MERLIC's quoted format with optional columns") {
    const kit::JsonValue rec = parsed(
        R"({"resultId":41,"jobId":12,"recipeNo":3,"state":"Completed","timestamp":"2026-10-20T01:02:03.004Z","measId":"LOT \"7\"","partId":"",)"
        R"("timing":{"execStart":"2026-10-20T01:02:02.900Z","execEnd":"2026-10-20T01:02:03.004Z","acqMs":0.368,"procMs":103.5},)"
        R"("values":[{"name":"宽","valid":true,"value":2.50},{"name":"坏","valid":false,"value":null},{"name":"多","valid":true,"value":1,"values":[1,2]},{"name":"码","valid":true,"value":"A,1"},{"name":"通过","valid":true,"value":true}]})");
    sr::Settings s;
    const std::vector<std::string> vecNames = sr::valueNames(rec);
    REQUIRE(vecNames.size() == 5);
    CHECK(sr::headerLine(s, vecNames) == R"("Result ID","Recipe ID","Job ID","Status","Timestamp","宽","坏","多","码","通过")");
    CHECK(sr::rowLine(s, rec) == R"("41","3","12","Completed","2026-10-20T01:02:03.004Z","2.50","","[1,2]","A,1","true")");
    s.bAddMeasId = true;
    s.bAddPartId = true;
    s.bAddTiming = true;
    s.cDelim = ';';
    CHECK(sr::headerLine(s, {"x"}) ==
          R"("Result ID";"Recipe ID";"Job ID";"Status";"Measurement ID";"Part ID";"Timestamp";"Execution start";"Execution end";"Acquisition duration [ms]";"Processing duration [ms]";"x")");
    const std::string strPrefix = R"("41";"3";"12";"Completed";"LOT ""7""";"";"2026-10-20T01:02:03.004Z";"2026-10-20T01:02:02.900Z";"2026-10-20T01:02:03.004Z";"0.368";"103.5";)";
    CHECK(sr::rowLine(s, rec).compare(0, strPrefix.size(), strPrefix) == 0);   // 20261020 ZJH 测量号里的引号写两个、零件号空串、计时四列
    // 20261020 ZJH 没有计时：四个空串；没有状态：<unknown-result-state>（同 MERLIC）
    const kit::JsonValue recBare = parsed(R"({"resultId":1,"jobId":1,"recipeNo":0,"timestamp":"t","measId":"","partId":"","timing":null,"values":[]})");
    CHECK(sr::rowLine(s, recBare) == R"("1";"0";"1";"<unknown-result-state>";"";"";"t";"";"";"";"")");
    CHECK(sr::field("a\"b") == "\"a\"\"b\"");
    // 20261020 ZJH 评审 B-M10：制表符 / 空格分隔的整行（值里的空格靠引号区分）
    sr::Settings sTab;
    sTab.cDelim = '\t';
    CHECK(sr::rowLine(sTab, recBare) == "\"1\"\t\"0\"\t\"1\"\t\"<unknown-result-state>\"\t\"t\"");
    sr::Settings sSpace;
    sSpace.cDelim = ' ';
    CHECK(sr::headerLine(sSpace, {"a b"}) == R"("Result ID" "Recipe ID" "Job ID" "Status" "Timestamp" "a b")");
}
