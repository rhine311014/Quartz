// 20261020 ZJH Q15e-P1 REST 插件 HTTP/1.1 编解码的用例（设计 docs/superpowers/specs/2026-10-20-quartz-q15e-rest-design.md R2，取舍 E-a）：
// 请求拆包（请求行、头、Content-Length 取体、半包、管线化、只有 LF 的行、前导空行）、上限（431 / 413 / 414）、坏请求（400 / 501 / 505）、
// 百分号解码与查询参数、keep-alive 规则、应答字节
#include <doctest/doctest.h>
#include "RestHttp.h"   // 20261020 ZJH 被测

#include <string>
#include <vector>

namespace rh = quartz::resthttp;

namespace {   // 20261020 ZJH 本文件私有

// 20261020 ZJH 取一个请求，期望出错：返回状态码（不是出错返回 0）
int errorOf(const std::string& s) {
    rh::Request req;           // 20261020 ZJH 出参
    std::size_t nUsed = 0;     // 20261020 ZJH 出参
    int nStatus = 0;           // 20261020 ZJH 出参
    std::string strWhy;        // 20261020 ZJH 出参
    return rh::takeRequest(s, &req, &nUsed, &nStatus, &strWhy) == rh::Parse::Error ? nStatus : 0;
}

}   // namespace

TEST_CASE("Q15e-P1 rest http: a GET with headers and query parses; the path and query are percent-decoded") {
    const std::string s = "GET /api/v1/results?limit=10&direction=old_to_new&x=a%20b+c HTTP/1.1\r\nHost: 127.0.0.1:8040\r\nAccept:  application/json \r\n\r\n";
    rh::Request req;
    std::size_t nUsed = 0;
    int nStatus = 0;
    std::string strWhy;
    REQUIRE(rh::takeRequest(s, &req, &nUsed, &nStatus, &strWhy) == rh::Parse::Ok);
    CHECK(nUsed == s.size());
    CHECK(req.strMethod == "GET");
    CHECK(req.strPath == "/api/v1/results");
    CHECK(req.nMinor == 1);
    CHECK(req.query("limit") == "10");
    CHECK(req.query("direction") == "old_to_new");
    CHECK(req.query("x") == "a b c");   // 20261020 ZJH 查询串里 + 是空格
    bool bFound = true;
    CHECK(req.query("before", &bFound).empty());
    CHECK_FALSE(bFound);
    CHECK(req.header("accept") == "application/json");   // 20261020 ZJH 名字转小写、值去两头空白
    CHECK(req.header("host") == "127.0.0.1:8040");
    CHECK(req.bKeepAlive);
    CHECK(req.strBody.empty());
    // 20261020 ZJH 路径里的 + 不是空格、%2F 解成 /
    REQUIRE(rh::takeRequest("GET /a+b/%2Fc HTTP/1.1\r\n\r\n", &req, &nUsed, &nStatus, &strWhy) == rh::Parse::Ok);
    CHECK(req.strPath == "/a+b//c");
}

TEST_CASE("Q15e-P1 rest http: a POST body is taken by Content-Length; half requests wait; pipelined requests come out one by one") {
    const std::string strPost = "POST /api/v1/state_machine/actions HTTP/1.1\r\nContent-Type: application/json\r\nContent-Length: 16\r\n\r\n{\"action\":\"Halt\"}";
    const std::string strGet = "GET /api/v1/state_machine HTTP/1.1\r\n\r\n";
    // 20261020 ZJH 体是 17 字节、Content-Length 写 16：只取 16，剩下的 1 字节算下一个请求的开头
    rh::Request req;
    std::size_t nUsed = 0;
    int nStatus = 0;
    std::string strWhy;
    const std::string strBoth = strPost + strGet;
    REQUIRE(rh::takeRequest(strBoth, &req, &nUsed, &nStatus, &strWhy) == rh::Parse::Ok);
    CHECK(req.strMethod == "POST");
    CHECK(req.strBody == "{\"action\":\"Halt\"");
    CHECK(req.header("content-type") == "application/json");
    CHECK(nUsed == strPost.size() - 1);
    CHECK(rh::takeRequest(std::string_view(strBoth).substr(nUsed), &req, &nUsed, &nStatus, &strWhy) == rh::Parse::Error);   // 20261020 ZJH 剩下的 "}GET …" 不是合法请求行
    // 20261020 ZJH 正确的管线化：两个请求连着，逐个取
    const std::string strOk = "POST /a HTTP/1.1\r\nContent-Length: 2\r\n\r\n{}" + strGet;
    REQUIRE(rh::takeRequest(strOk, &req, &nUsed, &nStatus, &strWhy) == rh::Parse::Ok);
    CHECK(req.strBody == "{}");
    const std::size_t nFirst = nUsed;   // 20261020 ZJH 第一个请求的字节数
    REQUIRE(rh::takeRequest(std::string_view(strOk).substr(nFirst), &req, &nUsed, &nStatus, &strWhy) == rh::Parse::Ok);
    CHECK(req.strPath == "/api/v1/state_machine");
    CHECK(nFirst + nUsed == strOk.size());
    // 20261020 ZJH 半个请求（任何一个字节处截断）：等
    for (std::size_t n = 0; n < strPost.size() - 1; ++n) {
        INFO(n);
        CHECK(rh::takeRequest(std::string_view(strPost).substr(0, n), &req, &nUsed, &nStatus, &strWhy) == rh::Parse::NeedMore);
    }
}

TEST_CASE("Q15e-P1 rest http: bare LF line endings and leading empty lines are accepted; keep-alive follows the version and Connection") {
    rh::Request req;
    std::size_t nUsed = 0;
    int nStatus = 0;
    std::string strWhy;
    const std::string s = "\r\n\nGET /x HTTP/1.1\nConnection: Upgrade, close\n\n";
    REQUIRE(rh::takeRequest(s, &req, &nUsed, &nStatus, &strWhy) == rh::Parse::Ok);
    CHECK(nUsed == s.size());
    CHECK(req.strPath == "/x");
    CHECK_FALSE(req.bKeepAlive);   // 20261020 ZJH 1.1 + close：关
    REQUIRE(rh::takeRequest("GET /x HTTP/1.0\r\n\r\n", &req, &nUsed, &nStatus, &strWhy) == rh::Parse::Ok);
    CHECK(req.nMinor == 0);
    CHECK_FALSE(req.bKeepAlive);   // 20261020 ZJH 1.0 缺省关
    REQUIRE(rh::takeRequest("GET /x HTTP/1.0\r\nConnection: Keep-Alive\r\n\r\n", &req, &nUsed, &nStatus, &strWhy) == rh::Parse::Ok);
    CHECK(req.bKeepAlive);         // 20261020 ZJH 1.0 + keep-alive：留（不分大小写）
    REQUIRE(rh::takeRequest("HEAD /x HTTP/1.1\r\n\r\n", &req, &nUsed, &nStatus, &strWhy) == rh::Parse::Ok);
    CHECK(req.strMethod == "HEAD");
    CHECK(req.bKeepAlive);         // 20261020 ZJH 1.1 缺省留
}

TEST_CASE("Q15e-P1 rest http: malformed or oversized requests get the right status") {
    CHECK(errorOf("GET  /x HTTP/1.1\r\n\r\n") == 400);              // 20261020 ZJH 两个空格
    CHECK(errorOf("GET /x\r\n\r\n") == 400);                        // 20261020 ZJH 没有版本
    CHECK(errorOf("GET /x HTTP/1.1 extra\r\n\r\n") == 400);         // 20261020 ZJH 多一段
    CHECK(errorOf("G@T /x HTTP/1.1\r\n\r\n") == 400);               // 20261020 ZJH 方法里有非 token 字符
    CHECK(errorOf("GET x HTTP/1.1\r\n\r\n") == 400);                // 20261020 ZJH 目标不是 / 开头
    CHECK(errorOf("GET /x HTTP/2.0\r\n\r\n") == 505);               // 20261020 ZJH 版本不支持
    CHECK(errorOf("GET /x FTP/1.1\r\n\r\n") == 400);
    CHECK(errorOf("GET /%zz HTTP/1.1\r\n\r\n") == 400);             // 20261020 ZJH 坏的百分号
    CHECK(errorOf("GET /%4 HTTP/1.1\r\n\r\n") == 400);              // 20261020 ZJH 百分号后不够两位
    CHECK(errorOf("GET /a%00b HTTP/1.1\r\n\r\n") == 400);           // 20261020 ZJH 解出 NUL
    CHECK(errorOf("GET /x?a=%G1 HTTP/1.1\r\n\r\n") == 400);         // 20261020 ZJH 查询串里坏的百分号
    CHECK(errorOf("GET /x HTTP/1.1\r\nBad Name: 1\r\n\r\n") == 400);   // 20261020 ZJH 名字里有空格
    CHECK(errorOf("GET /x HTTP/1.1\r\nName : 1\r\n\r\n") == 400);   // 20261020 ZJH 名字后面有空白
    CHECK(errorOf("GET /x HTTP/1.1\r\n: 1\r\n\r\n") == 400);        // 20261020 ZJH 没有名字
    CHECK(errorOf("GET /x HTTP/1.1\r\nA: 1\r\n folded\r\n\r\n") == 400);   // 20261020 ZJH 折行
    CHECK(errorOf("POST /x HTTP/1.1\r\nContent-Length: 1x\r\n\r\n") == 400);
    CHECK(errorOf("POST /x HTTP/1.1\r\nContent-Length: 2\r\nContent-Length: 3\r\n\r\n") == 400);   // 20261020 ZJH 两个对不上
    CHECK(errorOf("POST /x HTTP/1.1\r\nContent-Length: 2\r\nContent-Length: 2\r\n\r\n{}") == 0);   // 20261020 ZJH 两个一样：照收
    CHECK(errorOf("POST /x HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n") == 501);
    CHECK(errorOf("POST /x HTTP/1.1\r\nContent-Length: 65537\r\n\r\n") == 413);
    CHECK(errorOf("POST /x HTTP/1.1\r\nContent-Length: 65536\r\n\r\n") == 0);   // 20261020 ZJH 正好上限：等体（不是错）
    CHECK(errorOf("GET /" + std::string(4096, 'a') + " HTTP/1.1\r\n\r\n") == 414);
    CHECK(errorOf("GET /x HTTP/1.1\r\nA: " + std::string(rh::kMaxHeaderBytes, 'a') + "\r\n\r\n") == 431);
    CHECK(errorOf("GET /x HTTP/1.1\r\nA: " + std::string(rh::kMaxHeaderBytes, 'a')) == 431);   // 20261020 ZJH 头还没完就超了：不等
    std::string strMany = "GET /x HTTP/1.1\r\n";   // 20261020 ZJH 头太多
    for (std::size_t i = 0; i <= rh::kMaxHeaders; ++i) strMany += "A: 1\r\n";
    CHECK(errorOf(strMany + "\r\n") == 431);
    CHECK(errorOf(std::string(rh::kMaxHeaderBytes + 1, '\n') + "GET /x HTTP/1.1\r\n\r\n") == 400);   // 20261020 ZJH 灌空行
}

TEST_CASE("Q15e-P1 rest http: percent decoding, query splitting and comma lists") {
    std::string strOut;
    REQUIRE(rh::percentDecode("%E4%B8%AD%2b+", true, &strOut));
    CHECK(strOut == "中+ ");   // 20261020 ZJH %2b 是加号本身；裸 + 是空格
    REQUIRE(rh::percentDecode("a+b", false, &strOut));
    CHECK(strOut == "a+b");
    CHECK_FALSE(rh::percentDecode("%", false, &strOut));
    CHECK_FALSE(rh::percentDecode("ab%4", false, &strOut));
    std::vector<std::pair<std::string, std::string>> vec;
    REQUIRE(rh::parseQuery("a=1&&b&c=&=v&a=2", &vec));
    REQUIRE(vec.size() == 5);
    CHECK(vec[0] == std::pair<std::string, std::string>{"a", "1"});
    CHECK(vec[1] == std::pair<std::string, std::string>{"b", ""});    // 20261020 ZJH 没有 = 的值为空
    CHECK(vec[2] == std::pair<std::string, std::string>{"c", ""});
    CHECK(vec[3] == std::pair<std::string, std::string>{"", "v"});
    CHECK(vec[4] == std::pair<std::string, std::string>{"a", "2"});   // 20261020 ZJH 重复的都留着（取第一个）
    REQUIRE(rh::parseQuery("", &vec));
    CHECK(vec.empty());
    CHECK(rh::hasToken("keep-alive, Upgrade", "upgrade"));
    CHECK_FALSE(rh::hasToken("keep-alive-x", "keep-alive"));
}

TEST_CASE("Q15e-P1 rest http: responses carry the status line, length, no-store, session id and connection header") {
    CHECK(rh::response(200, "application/json", "{}", "abc", true) ==
          "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: 2\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nx-event-session-id: abc\r\nConnection: keep-alive\r\n\r\n{}");
    CHECK(rh::response(404, "application/json", "x", "", false) ==
          "HTTP/1.1 404 Not Found\r\nContent-Type: application/json\r\nContent-Length: 1\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\nx");
    // 20261020 ZJH HEAD：头照写、Content-Length 是体长、不写体；额外的头接在最后
    CHECK(rh::response(405, "text/plain", "no", "s", true, true, "\r\nAllow: GET") ==
          "HTTP/1.1 405 Method Not Allowed\r\nContent-Type: text/plain\r\nContent-Length: 2\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nx-event-session-id: s\r\nConnection: keep-alive\r\nAllow: GET\r\n\r\n");
    for (const int n : {200, 400, 403, 404, 405, 408, 411, 413, 414, 415, 421, 431, 500, 501, 503, 505}) {
        INFO(n);
        CHECK(std::string(rh::reasonPhrase(n)) != "Unknown");
    }
}

TEST_CASE("Q15e review rest http: 411 without Content-Length, absolute-form targets, UTF-8 paths, 100-continue and the exact limits") {
    // 20261020 ZJH 评审 A-M6：POST 不带 Content-Length → 411（不当空体：体字节会接到下一个请求前面）；GET 不带照常
    CHECK(errorOf("POST /x HTTP/1.1\r\n\r\n{\"a\":1}") == 411);
    CHECK(errorOf("GET /x HTTP/1.1\r\n\r\n") == 0);
    // 20261020 ZJH 评审 B-M11：absolute-form 去掉方案与主机
    rh::Request req;
    std::size_t nUsed = 0;
    int nStatus = 0;
    std::string strWhy;
    REQUIRE(rh::takeRequest("GET http://127.0.0.1:8040/api/v1/jobs?limit=1 HTTP/1.1\r\n\r\n", &req, &nUsed, &nStatus, &strWhy) == rh::Parse::Ok);
    CHECK(req.strPath == "/api/v1/jobs");
    CHECK(req.query("limit") == "1");
    REQUIRE(rh::takeRequest("GET HTTP://host HTTP/1.1\r\n\r\n", &req, &nUsed, &nStatus, &strWhy) == rh::Parse::Ok);
    CHECK(req.strPath == "/");
    // 20261020 ZJH 评审 A-M4：解出来的路径不是 UTF-8 → 400；日志里的目标只留可见 ASCII
    CHECK(errorOf("GET /%FF HTTP/1.1\r\n\r\n") == 400);
    CHECK(errorOf("GET /%E4%B8%AD HTTP/1.1\r\n\r\n") == 0);
    CHECK(rh::printableTarget("/a\x1b[2J\xE4") == "/a?[2J?");
    // 20261020 ZJH 评审 A-M5：头收全、带 Expect: 100-continue、体没到 → 告诉调用方先回 100；体到了就照常
    bool bContinue = false;
    const std::string strHead = "POST /x HTTP/1.1\r\nExpect: 100-Continue\r\nContent-Length: 2\r\n\r\n";
    CHECK(rh::takeRequest(strHead, &req, &nUsed, &nStatus, &strWhy, &bContinue) == rh::Parse::NeedMore);
    CHECK(bContinue);
    CHECK(rh::takeRequest(strHead.substr(0, 20), &req, &nUsed, &nStatus, &strWhy, &bContinue) == rh::Parse::NeedMore);
    CHECK_FALSE(bContinue);   // 20261020 ZJH 头还没收全
    CHECK(rh::takeRequest(strHead + "{}", &req, &nUsed, &nStatus, &strWhy, &bContinue) == rh::Parse::Ok);
    CHECK_FALSE(bContinue);
    CHECK(rh::takeRequest("POST /x HTTP/1.1\r\nContent-Length: 2\r\n\r\n", &req, &nUsed, &nStatus, &strWhy, &bContinue) == rh::Parse::NeedMore);
    CHECK_FALSE(bContinue);   // 20261020 ZJH 没有 Expect
    // 20261020 ZJH 评审 B-M12：正好在上限上的都收（> 改成 >= 会红）
    CHECK(errorOf("GET /" + std::string(4095, 'a') + " HTTP/1.1\r\n\r\n") == 0);   // 20261020 ZJH 目标正好 4096
    std::string strHundred = "GET /x HTTP/1.1\r\n";   // 20261020 ZJH 正好 100 个头
    for (std::size_t i = 0; i < rh::kMaxHeaders; ++i) strHundred += "A: 1\r\n";
    CHECK(errorOf(strHundred + "\r\n") == 0);
    const std::string strLine = "GET /x HTTP/1.1\r\n";   // 20261020 ZJH 头正好 16 KiB（含最后的空行）
    const std::string strFill = "A: " + std::string(rh::kMaxHeaderBytes - strLine.size() - 7, 'a') + "\r\n";
    CHECK((strLine + strFill + "\r\n").size() == rh::kMaxHeaderBytes);
    CHECK(errorOf(strLine + strFill + "\r\n") == 0);
    CHECK(errorOf(strLine + "A: " + std::string(rh::kMaxHeaderBytes - strLine.size() - 7 + 1, 'a') + "\r\n\r\n") == 431);
    CHECK(errorOf("POST /x HTTP/1.1\r\nContent-Length: 65536\r\n\r\n" + std::string(65536, 'x')) == 0);   // 20261020 ZJH 体正好 64 KiB
}
