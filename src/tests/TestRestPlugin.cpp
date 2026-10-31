// 20261020 ZJH Q15e-P3 REST 插件的端到端用例（设计 docs/superpowers/specs/2026-10-20-quartz-q15e-rest-design.md R1 / R2 / R5–R9，取舍 E-a…E-h）：
// 真宿主 + 假产线 + plugins/comm 的真 DLL；用例当 HTTP 客户端（QTcpSocket，边转事件循环边读、按 Content-Length 收完就停——CLAUDE.md Qt 陷阱 11）：
// 状态机 / 配方 / 会话头、动作 → 作业 → 结果 → 错误、开始作业等结论带 job_id、管线化与 keep-alive、Connection: close、坏请求 400 后关、
// HEAD、只监视 403、端口占着起不来、连接满了 503
#include <winsock2.h>   // 20261020 ZJH Q15e 评审 B-I5：阻塞的原始套接字客户端（读的时候不转事件循环 = 宿主执行不了动作）；先于别的头
#include <ws2tcpip.h>
#include <doctest/doctest.h>
#include "CommPluginHost.h"   // 宿主

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>

#include <cctype>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace quartz::app;   // 20261020 ZJH 宿主在应用层
using quartz::vision::LineCaller;
using quartz::vision::LineCommand;
using quartz::vision::LineResult;
using quartz::vision::LineRuntime;
using quartz::vision::LineSource;
using quartz::vision::LineSteps;

namespace {   // 20261020 ZJH 本文件私有

bool pumpUntil(const std::function<bool()>& fn, int nMaxMs) {
    QElapsedTimer t;
    t.start();
    while (!fn()) {
        if (t.elapsed() > nMaxMs) return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    return true;
}

// 20261020 ZJH 假产线（起停都成）
struct RsLine {
    bool bStarted = false;
    LineSteps steps() {
        LineSteps s;
        s.fnAssemble = [this](QString*) { bStarted = false; return true; };
        s.fnStart = [this](bool, QString*) { bStarted = true; return true; };
        s.fnStop = [this] { bStarted = false; };
        s.fnRelease = [this] { bStarted = false; };
        s.fnStarted = [this] { return bStarted; };
        s.fnHasStations = [] { return true; };
        s.fnBusyAction = [] { return QString(); };
        s.fnQuiesce = [] {};
        s.fnJobStations = [] { return QStringList{QStringLiteral("甲")}; };
        s.fnSingleStart = [this](const QStringList&, QString*) { bStarted = true; return true; };
        s.fnSingleStop = [this] { bStarted = false; };
        s.fnSetIterParams = [](const QVector<quartz::vision::LineIterParam>&, QString*) { return true; };
        return s;
    }
};

// 20261020 ZJH 宿主 + 运行时 + 汇集器（加载出厂插件）
struct RsRig {
    quartz::vision::LineResultHub hub;
    RsLine                        line;
    LineRuntime                   rt;
    std::unique_ptr<CommPluginHost> pHost;
    QVector<CommRecipeEntry>      vecRecipes{{1, QStringLiteral("甲"), false}};
    RsRig() {
        rt.setSteps(line.steps());
        rt.setResultHub(&hub);
        pHost = std::make_unique<CommPluginHost>(&rt, &hub);
        pHost->loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/comm"));
        pHost->setRecipeSource([this] { return vecRecipes; });
        pHost->refreshRecipes();
        REQUIRE(rt.boot(false, nullptr));
    }
    ~RsRig() { pHost.reset(); }
    // 20261020 ZJH 加一个 rest 实例并起（返回起没起成；pErr 原因）
    bool add(int nId, quint32 nAccess, quint16 nPort, QString* pErr, const QJsonObject& objMore = QJsonObject()) {
        CommInstanceConfig c;
        c.nId = nId;
        c.strPlugin = QStringLiteral("rest");
        c.strName = QStringLiteral("rest-%1").arg(nId);
        c.nAccess = nAccess;
        c.strLogLevel = QStringLiteral("debug");   // 20261020 ZJH 每个请求的处理都进实例日志（失败时看）
        c.objParams = QJsonObject{{QStringLiteral("bindAddress"), QStringLiteral("127.0.0.1")}, {QStringLiteral("port"), nPort}};
        for (auto it = objMore.begin(); it != objMore.end(); ++it) c.objParams.insert(it.key(), it.value());
        REQUIRE_MESSAGE(pHost->addInstance(c, pErr) == nId, pErr->toStdString());
        return pHost->startInstance(nId, pErr);
    }
    void feed(bool bOk) {
        quartz::vision::RunRecord r;
        r.strStation = QStringLiteral("甲");
        r.bHasFrame = true;
        r.bOk = bOk;
        r.nFrameTsUs = 1000000;        // 20261020 ZJH Q15f-P1：帧到 → 跑完 12 ms、流程 9 ms（采集 3 ms）
        r.nDoneTsUs = 1012000;
        r.report.nTotalUs = 9000;
        hub.onRecord(r);
    }
    QString log(int nId) const { return pHost->instanceLog(nId).join(QLatin1Char('\n')); }
};

// 20261020 ZJH 找一个现在没人用的端口（让系统分一个再放掉）
quint16 freePort() {
    QTcpServer s;
    REQUIRE(s.listen(QHostAddress::LocalHost, 0));
    return s.serverPort();
}

// 20261020 ZJH 一个应答
struct HttpReply {
    int                                nStatus = 0;   // 20261020 ZJH 状态码
    std::map<std::string, std::string> mapHeaders;    // 20261020 ZJH 头（名字小写）
    std::string                        strBody;       // 20261020 ZJH 体
    QJsonDocument json() const { return QJsonDocument::fromJson(QByteArray::fromStdString(strBody)); }
};

// 20261020 ZJH 用例当的 HTTP 客户端：一个 keep-alive 连接，边转事件循环边读，按 Content-Length 取应答
struct HttpClient {
    QTcpSocket  sock;
    std::string strBuf;           // 20261020 ZJH 收到还没成应答的字节
    bool        bConnected = false;   // 20261020 ZJH 连上过（服务器回完 503 马上关：连上与被关可能在同一次事件处理里，光看 state 会错过）
    HttpClient() {
        // 20261020 ZJH 字节一到就收进缓冲（被关之后 Qt 不一定还让读）
        QObject::connect(&sock, &QTcpSocket::readyRead, [this] {
            const QByteArray ba = sock.readAll();
            strBuf.append(ba.constData(), static_cast<std::size_t>(ba.size()));
        });
        QObject::connect(&sock, &QTcpSocket::connected, [this] { bConnected = true; });
    }
    bool connectTo(quint16 nPort) {
        sock.connectToHost(QHostAddress::LocalHost, nPort);
        return pumpUntil([this] { return bConnected; }, 3000);
    }
    void sendRaw(const std::string& s) {
        sock.write(s.data(), static_cast<qint64>(s.size()));
        sock.flush();
    }
    void request(const std::string& strMethod, const std::string& strTarget, const std::string& strBody = std::string(), const std::string& strExtra = std::string()) {
        std::string s = strMethod + " " + strTarget + " HTTP/1.1\r\nHost: 127.0.0.1\r\n" + strExtra;   // 20261020 ZJH 请求文字
        if (!strBody.empty() || strMethod == "POST") s += "Content-Type: application/json\r\nContent-Length: " + std::to_string(strBody.size()) + "\r\n";
        sendRaw(s + "\r\n" + strBody);
    }
    // 20261020 ZJH 试着从缓冲里取一个完整的应答（bHead = 这是 HEAD 的应答：没有体）
    bool tryTake(HttpReply* pOut, bool bHead) {
        const std::size_t nHeadEnd = strBuf.find("\r\n\r\n");
        if (nHeadEnd == std::string::npos) return false;
        HttpReply r;
        std::size_t nPos = 0;
        std::size_t nEol = strBuf.find("\r\n");
        const std::string strStatus = strBuf.substr(0, nEol);   // 20261020 ZJH HTTP/1.1 200 OK
        r.nStatus = std::atoi(strStatus.substr(9, 3).c_str());
        nPos = nEol + 2;
        while (nPos < nHeadEnd) {
            nEol = strBuf.find("\r\n", nPos);
            const std::string line = strBuf.substr(nPos, nEol - nPos);
            const std::size_t nColon = line.find(':');
            std::string strName = line.substr(0, nColon);
            for (char& c : strName) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            r.mapHeaders[strName] = line.substr(nColon + 2);
            nPos = nEol + 2;
        }
        const std::size_t nLen = bHead ? 0 : static_cast<std::size_t>(std::atoll(r.mapHeaders["content-length"].c_str()));   // 20261020 ZJH 体长
        if (strBuf.size() < nHeadEnd + 4 + nLen) return false;
        r.strBody = strBuf.substr(nHeadEnd + 4, nLen);
        strBuf.erase(0, nHeadEnd + 4 + nLen);
        *pOut = std::move(r);
        return true;
    }
    bool read(HttpReply* pOut, int nMs = 5000, bool bHead = false) {
        return pumpUntil([&] { return tryTake(pOut, bHead); }, nMs);   // 20261020 ZJH 字节由 readyRead 收进缓冲
    }
    // 20261020 ZJH 发一个请求、等它的应答
    HttpReply call(const std::string& strMethod, const std::string& strTarget, const std::string& strBody = std::string()) {
        request(strMethod, strTarget, strBody);
        HttpReply r;
        const bool bOk = read(&r, 5000, strMethod == "HEAD");
        const std::string strWhy = strTarget + " | state " + std::to_string(static_cast<int>(sock.state())) + " | buffered: " + strBuf;   // 20261020 ZJH 先拼好：doctest 的消息参数里不能写 a + b
        REQUIRE_MESSAGE(bOk, strWhy);
        return r;
    }
    // 20261020 ZJH 对端关了没有（边转边读）
    bool waitClosed(int nMs = 3000) {
        return pumpUntil([this] { return sock.state() == QAbstractSocket::UnconnectedState; }, nMs);
    }
};

}   // namespace

TEST_CASE("Q15e-P3 rest plugin: serves the state machine, recipes, the web app and the session header; a taken port fails the start") {
    RsRig rig;
    const quint16 nPort = freePort();
    QString strErr;
    REQUIRE_MESSAGE(rig.add(1, kCommAccessBoth, nPort, &strErr), strErr.toStdString());
    HttpClient cli;
    REQUIRE(cli.connectTo(nPort));
    HttpReply r = cli.call("GET", "/api/v1/state_machine");
    CHECK(r.nStatus == 200);
    CHECK(r.mapHeaders["content-type"] == "application/json");
    CHECK(r.mapHeaders["cache-control"] == "no-store");
    CHECK(r.mapHeaders["connection"] == "keep-alive");
    const std::string strSession = r.mapHeaders["x-event-session-id"];   // 20261020 ZJH 会话号
    CHECK(strSession.size() == 36);
    CHECK(r.strBody == R"({"state":"Ready","prepared_recipes":[0],"running_job":null})");   // 20261020 ZJH 没接方案库：就绪的是 0 号（评审 B-I1）
    r = cli.call("GET", "/api/v1/recipes");   // 20261020 ZJH 同一个连接（keep-alive）
    CHECK(r.strBody == R"([{"recipe_id":0,"description":"当前方案（不在方案库）","is_prepared":true,"acquisition_sequence":null,"inputs":[],"outputs":[],"output_data":[]},)"
                       R"({"recipe_id":1,"description":"甲","is_prepared":false,"acquisition_sequence":null,"inputs":[],"outputs":[],"output_data":[]}])");
    CHECK(r.mapHeaders["x-event-session-id"] == strSession);
    r = cli.call("GET", "/");
    CHECK(r.nStatus == 200);
    CHECK(r.mapHeaders["content-type"] == "text/html; charset=utf-8");
    CHECK(r.strBody.find("Quartz REST") != std::string::npos);
    r = cli.call("HEAD", "/api/v1/state_machine");   // 20261020 ZJH HEAD：头一样、没有体
    CHECK(r.nStatus == 200);
    CHECK(r.mapHeaders["content-length"] == "59");
    CHECK(r.strBody.empty());
    CHECK(cli.call("GET", "/api/v1/nope").nStatus == 404);
    // 20261020 ZJH 第二个实例用同一个端口：起不来、原因说端口
    QString strErr2;
    CHECK_FALSE(rig.add(2, kCommAccessMonitor, nPort, &strErr2));
    CHECK(strErr2.contains(QString::number(nPort)));
    // 20261020 ZJH 实例重起：新会话号
    rig.pHost->stopInstance(1);
    REQUIRE(rig.pHost->startInstance(1, &strErr));
    HttpClient cli2;
    REQUIRE(cli2.connectTo(nPort));
    CHECK(cli2.call("GET", "/api/v1/state_machine").mapHeaders["x-event-session-id"] != strSession);
}

TEST_CASE("Q15e-P3 rest plugin: a start action answers with its job id once it ran; results, jobs and errors follow") {
    RsRig rig;
    const quint16 nPort = freePort();
    QString strErr;
    REQUIRE_MESSAGE(rig.add(1, kCommAccessBoth, nPort, &strErr), strErr.toStdString());
    INFO(rig.log(1).toStdString());   // 20261020 ZJH 失败时才取（doctest 的 INFO 是惰性的）：插件实例日志
    HttpClient cli;
    REQUIRE(cli.connectTo(nPort));
    // 20261020 ZJH 开始连续运行（配方号 0 = 此刻准备着的：没准备）：应答等动作做完、带作业号（取舍 E-e）
    HttpReply r = cli.call("POST", "/api/v1/recipes/actions", R"({"action":"StartContinuous","recipe_id":0,"meas_id":"LOT-1"})");
    REQUIRE(r.nStatus == 200);
    const QJsonObject oStart = r.json().object();   // 20261020 ZJH {action_id, job_id}
    CHECK(oStart.value(QStringLiteral("action_id")).toInt() == 1);
    const int nJob = oStart.value(QStringLiteral("job_id")).toInt();   // 20261020 ZJH 作业号
    REQUIRE(nJob > 0);
    CHECK(cli.call("GET", "/api/v1/state_machine/actions/1/status").strBody == R"({"status":"Succeeded","errors":[]})");
    CHECK(cli.call("GET", "/api/v1/state_machine").json().object().value(QStringLiteral("state")).toString() == QStringLiteral("ContinuousExecution"));
    // 20261020 ZJH 作业：Executing、连续、测量号
    REQUIRE(pumpUntil([&] { return cli.call("GET", "/api/v1/jobs?limit=5").strBody != "[]"; }, 3000));
    QJsonObject oJob = cli.call("GET", "/api/v1/jobs/" + std::to_string(nJob)).json().object();
    CHECK(oJob.value(QStringLiteral("status")).toString() == QStringLiteral("Executing"));
    CHECK(oJob.value(QStringLiteral("job_type")).toString() == QStringLiteral("ContinuousJob"));
    CHECK(oJob.value(QStringLiteral("meas_id")).toString() == QStringLiteral("LOT-1"));
    // 20261020 ZJH 结果：一条进库，按作业查得到
    rig.feed(true);
    REQUIRE(pumpUntil([&] { return cli.call("GET", "/api/v1/results?limit=5").strBody != "[]"; }, 3000));
    const QJsonObject oRes = cli.call("GET", "/api/v1/jobs/" + std::to_string(nJob) + "/results?limit=5").json().array().at(0).toObject();
    CHECK(oRes.value(QStringLiteral("job_id")).toInt() == nJob);
    CHECK(oRes.value(QStringLiteral("meas_id")).toString() == QStringLiteral("LOT-1"));
    CHECK(oRes.value(QStringLiteral("result_state")).toString() == QStringLiteral("Completed"));
    // 20261020 ZJH Q15f-P1：宿主算的每件计时经 RESULT_READY 到了插件（tracer：汇集器 → 宿主 JSON → REST）
    const QJsonObject oPt = oRes.value(QStringLiteral("processing_times")).toObject();
    CHECK(oPt.value(QStringLiteral("acquisition_duration_ms")).toDouble() == 3.0);
    CHECK(oPt.value(QStringLiteral("processing_duration_ms")).toDouble() == 9.0);
    CHECK(oPt.value(QStringLiteral("execution_end_date_rfc3339")).toString() == oRes.value(QStringLiteral("creation_date_rfc3339")).toString());   // 20261020 ZJH 连续：结束 = 出结果
    CHECK(oPt.value(QStringLiteral("execution_start_date_rfc3339")).toString() < oPt.value(QStringLiteral("execution_end_date_rfc3339")).toString());   // 20261020 ZJH ISO 同格式：字典序 = 时间序
    // 20261020 ZJH 再开始（已在跑）：动作 Failed，错误进库、status 里列着
    r = cli.call("POST", "/api/v1/recipes/actions", R"({"action":"StartContinuous","recipe_id":0})");
    CHECK(r.json().object().value(QStringLiteral("job_id")).isNull());
    const QJsonObject oSt = cli.call("GET", "/api/v1/recipes/actions/2/status").json().object();
    CHECK(oSt.value(QStringLiteral("status")).toString() == QStringLiteral("Failed"));
    REQUIRE(oSt.value(QStringLiteral("errors")).toArray().size() == 1);
    CHECK(oSt.value(QStringLiteral("errors")).toArray().at(0).toObject().value(QStringLiteral("cause")).toString() == QStringLiteral("StartContinuous"));
    CHECK(cli.call("GET", "/api/v1/errors?limit=5").json().array().size() == 1);
    // 20261020 ZJH 配方号不是准备着的：宿主执行时拒（Q15d D-v）
    r = cli.call("POST", "/api/v1/recipes/actions", R"({"action":"StartSingleJob","recipe_id":1})");
    CHECK(r.nStatus == 200);
    const QJsonObject oSt3 = cli.call("GET", "/api/v1/recipes/actions/3/status").json().object();
    CHECK(oSt3.value(QStringLiteral("status")).toString() == QStringLiteral("Failed"));
    CHECK(oSt3.value(QStringLiteral("errors")).toArray().at(0).toObject().value(QStringLiteral("code")).toInt() == 0x2402);
    // 20261020 ZJH 停止：作业结束
    r = cli.call("POST", "/api/v1/state_machine/actions", R"({"action":"Stop"})");
    CHECK(r.strBody == R"({"action_id":4})");
    REQUIRE(pumpUntil([&] { return cli.call("GET", "/api/v1/jobs/" + std::to_string(nJob)).json().object().value(QStringLiteral("status")).toString() == QStringLiteral("Finished"); }, 3000));
    // 20261020 ZJH 事件里有 StateChanged / JobStarted / ResultReady / Error / Ready
    const QJsonArray arrEv = cli.call("GET", "/api/v1/events?limit=100&direction=old_to_new").json().array();
    QStringList lstKinds;   // 20261020 ZJH 事件种类
    for (const QJsonValue& v : arrEv) lstKinds << v.toObject().value(QStringLiteral("data")).toObject().value(QStringLiteral("kind")).toString();
    const std::string strKinds = lstKinds.join(QLatin1Char(',')).toStdString();   // 20261020 ZJH 先拼好：doctest 的消息参数里不能写 a + b
    INFO(strKinds);
    for (const char* sz : {"StateChanged", "JobStarted", "ResultReady", "Error", "Ready"}) CHECK(lstKinds.contains(QString::fromLatin1(sz)));
}

TEST_CASE("Q15e-P3 rest plugin: pipelined requests are answered in order; Connection: close and bad requests close the connection") {
    RsRig rig;
    const quint16 nPort = freePort();
    QString strErr;
    REQUIRE_MESSAGE(rig.add(1, kCommAccessBoth, nPort, &strErr), strErr.toStdString());
    HttpClient cli;
    REQUIRE(cli.connectTo(nPort));
    // 20261020 ZJH 三个请求一次发出：按序回三个应答
    cli.sendRaw("GET /api/v1/recipes HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\nGET /api/v1/nope HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\nGET /api/v1/state_machine HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
    HttpReply r1, r2, r3;
    REQUIRE(cli.read(&r1));
    REQUIRE(cli.read(&r2));
    REQUIRE(cli.read(&r3));
    CHECK(r1.strBody.find("recipe_id") != std::string::npos);
    CHECK(r2.nStatus == 404);
    CHECK(r3.strBody.find("state") != std::string::npos);
    // 20261020 ZJH Connection: close：回完就关
    cli.request("GET", "/api/v1/state_machine", std::string(), "Connection: close\r\n");
    HttpReply r4;
    REQUIRE(cli.read(&r4));
    CHECK(r4.mapHeaders["connection"] == "close");
    CHECK(cli.waitClosed());
    // 20261020 ZJH 坏请求：400 + 关
    HttpClient cli2;
    REQUIRE(cli2.connectTo(nPort));
    cli2.sendRaw("GET /x HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n");
    HttpReply r5;
    REQUIRE(cli2.read(&r5));
    CHECK(r5.nStatus == 501);
    CHECK(r5.json().object().value(QStringLiteral("kind")).toString() == QStringLiteral("Generic"));
    CHECK(cli2.waitClosed());
    // 20261020 ZJH 体分几次到：等全了再处理
    HttpClient cli3;
    REQUIRE(cli3.connectTo(nPort));
    cli3.sendRaw("POST /api/v1/state_machine/actions HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\nContent-Length: 17\r\n\r\n{\"action\":");
    pumpUntil([] { return false; }, 200);
    cli3.sendRaw("\"Halt\"}");
    HttpReply r6;
    REQUIRE(cli3.read(&r6));
    CHECK(r6.strBody == R"({"action_id":1})");
}

TEST_CASE("Q15e-P3 rest plugin: a monitor-only instance refuses actions; a full server evicts the oldest idle connection, and with none idle the next one gets 503") {
    RsRig rig;
    const quint16 nPort = freePort();
    QString strErr;
    REQUIRE_MESSAGE(rig.add(1, kCommAccessMonitor, nPort, &strErr), strErr.toStdString());
    INFO(rig.log(1).toStdString());   // 20261020 ZJH 失败时才取：插件实例日志
    HttpClient cli;
    REQUIRE(cli.connectTo(nPort));
    const HttpReply r = cli.call("POST", "/api/v1/state_machine/actions", R"({"action":"Halt"})");
    CHECK(r.nStatus == 403);
    CHECK(cli.call("GET", "/api/v1/state_machine").nStatus == 200);   // 20261020 ZJH 查询照常
    // 20261020 ZJH 再开 31 个（共 32）都能用
    std::vector<std::unique_ptr<HttpClient>> vecMore;
    for (int i = 0; i < 31; ++i) {
        vecMore.push_back(std::make_unique<HttpClient>());
        REQUIRE(vecMore.back()->connectTo(nPort));
        CHECK(vecMore.back()->call("GET", "/api/v1/state_machine").nStatus == 200);
    }
    // 20261029 ZJH 审核 P3c：满员时只踢至少 5 s 没有收发的空闲连接（刚说过话的不算空闲，下一条用例钉这一点）——先一句话都不说，过了这道门槛
    pumpUntil([] { return false; }, 5600);   // 20261029 ZJH 32 个连接都不动 5.6 s
    // 20261020 ZJH 第 33 个：都空闲着 → 踢掉最久没动的（cli），新来的照常服务（评审 A-I2：不让空闲连接占满名额）
    vecMore.push_back(std::make_unique<HttpClient>());
    REQUIRE(vecMore.back()->connectTo(nPort));
    CHECK(vecMore.back()->call("GET", "/api/v1/state_machine").nStatus == 200);
    CHECK(cli.waitClosed());
    // 20261020 ZJH 32 个都收着半截请求（不算空闲）：再来的回 503 并关
    for (auto& pc : vecMore) pc->sendRaw("GET /api/v1/state_machine HTTP/1.1\r\n");
    pumpUntil([] { return false; }, 200);
    HttpClient cliOver;
    REQUIRE(cliOver.connectTo(nPort));
    HttpReply rOver;
    const bool bOver = cliOver.read(&rOver);   // 20261020 ZJH 收到 503 没有
    const std::string strOverWhy = "state " + std::to_string(static_cast<int>(cliOver.sock.state())) + " | buffered: " + cliOver.strBuf;
    REQUIRE_MESSAGE(bOver, strOverWhy);
    CHECK(rOver.nStatus == 503);
    CHECK(cliOver.waitClosed());
}

// 20261029 ZJH 审核 P3c（P2c 报）：evictIdle 原来没有最短空闲门槛——满员时新来的一个连接就把最久没动的那个顶掉，哪怕它半秒前刚问过（内置网页每 0.5–3 s 轮询一次，
// 20261029 ZJH 正在用的客户端会被一个新来的踢断）。照 TCP 文本（审核 A4-6）的口径：只踢至少 5 s 没有收发的空闲连接；没有可踢的就按满员回 503
TEST_CASE("Audit P3c rest plugin: a full server does not evict a connection that spoke within the last 5 s; the newcomer gets 503 and the oldest keeps working") {
    RsRig rig;                                   // 20261029 ZJH 真宿主 + 出厂 DLL
    const quint16 nPort = freePort();            // 20261029 ZJH 空闲端口
    QString strErr;                              // 20261029 ZJH 起不来的原因
    REQUIRE_MESSAGE(rig.add(1, kCommAccessMonitor, nPort, &strErr), strErr.toStdString());   // 20261029 ZJH 起一个 REST 实例
    INFO(rig.log(1).toStdString());              // 20261029 ZJH 失败时才取：插件实例日志
    HttpClient cli;                              // 20261029 ZJH 最早连上的那个（满员时最久没动的就是它）
    REQUIRE(cli.connectTo(nPort));               // 20261029 ZJH 连上
    CHECK(cli.call("GET", "/api/v1/state_machine").nStatus == 200);   // 20261029 ZJH 刚问过一句：正在用
    std::vector<std::unique_ptr<HttpClient>> vecMore;   // 20261029 ZJH 另外 31 个（共 32 个 = 满员）
    // 20261029 ZJH 再开 31 个，各问一句（全部在 5 s 内说过话）
    for (int i = 0; i < 31; ++i) {
        vecMore.push_back(std::make_unique<HttpClient>());   // 20261029 ZJH 新客户端
        REQUIRE(vecMore.back()->connectTo(nPort));          // 20261029 ZJH 连上
        CHECK(vecMore.back()->call("GET", "/api/v1/state_machine").nStatus == 200);   // 20261029 ZJH 能用
    }
    // 20261029 ZJH 第 33 个：32 个都刚说过话、没有可踢的 → 回 503 并关（修复前：顶掉 cli，新来的拿到 200）
    HttpClient cliOver;                          // 20261029 ZJH 新来的
    REQUIRE(cliOver.connectTo(nPort));           // 20261029 ZJH TCP 连得上（插件收下再回 503）
    cliOver.request("GET", "/api/v1/state_machine");   // 20261029 ZJH 问一句：修复后读到的是收下时就回的 503，修复前是这一问的 200
    HttpReply rOver;                             // 20261029 ZJH 收到的应答
    const bool bOver = cliOver.read(&rOver);     // 20261029 ZJH 收到应答没有
    const std::string strOverWhy = "state " + std::to_string(static_cast<int>(cliOver.sock.state())) + " | buffered: " + cliOver.strBuf;   // 20261029 ZJH 先拼好：doctest 的消息参数里不能写 a + b
    REQUIRE_MESSAGE(bOver, strOverWhy);          // 20261029 ZJH 一定有应答（503 或修复前的 200）
    CHECK(rOver.nStatus == 503);                 // 20261029 ZJH 满员拒绝
    CHECK_FALSE(cli.waitClosed(300));            // 20261029 ZJH 最早那个没被踢（修复前：被踢，连接关了）
    CHECK(cli.call("GET", "/api/v1/state_machine").nStatus == 200);   // 20261029 ZJH 照常能用
}

namespace {   // 20261020 ZJH 本文件私有：阻塞的原始套接字客户端

// 20261020 ZJH 从原始套接字读应答，直到收齐 nWant 个（按 Content-Length）或超时；返回各应答的 (状态码, 体)
std::vector<std::pair<int, std::string>> rawReplies(SOCKET s, std::size_t nWant) {
    std::vector<std::pair<int, std::string>> vecOut;   // 20261020 ZJH 结果
    std::string strBuf;                                // 20261020 ZJH 收到的字节
    char szBuf[4096];
    while (vecOut.size() < nWant) {
        const std::size_t nHeadEnd = strBuf.find("\r\n\r\n");
        if (nHeadEnd != std::string::npos) {
            const std::size_t nCl = strBuf.find("Content-Length: ");
            const std::size_t nLen = nCl < nHeadEnd ? static_cast<std::size_t>(std::atoll(strBuf.c_str() + nCl + 16)) : 0;
            if (strBuf.size() >= nHeadEnd + 4 + nLen) {
                vecOut.emplace_back(std::atoi(strBuf.substr(9, 3).c_str()), strBuf.substr(nHeadEnd + 4, nLen));
                strBuf.erase(0, nHeadEnd + 4 + nLen);
                continue;
            }
        }
        const int nGot = ::recv(s, szBuf, static_cast<int>(sizeof(szBuf)), 0);   // 20261020 ZJH 阻塞读（SO_RCVTIMEO 兜底）
        if (nGot <= 0) break;
        strBuf.append(szBuf, static_cast<std::size_t>(nGot));
    }
    return vecOut;
}

// 20261020 ZJH 连一个阻塞套接字（收超时 nTimeoutMs）
SOCKET rawConnect(quint16 nPort, int nTimeoutMs) {
    SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    REQUIRE(s != INVALID_SOCKET);
    DWORD nTo = static_cast<DWORD>(nTimeoutMs);
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&nTo), static_cast<int>(sizeof(nTo)));
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(nPort);
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    REQUIRE(::connect(s, reinterpret_cast<const sockaddr*>(&addr), static_cast<int>(sizeof(addr))) == 0);
    return s;
}

}   // namespace

TEST_CASE("Q15e review rest plugin: a start that cannot run answers job_id null at the wait limit, the request behind it waits its turn, and a waiting connection is not idle") {
    RsRig rig;
    const quint16 nPort = freePort();
    QString strErr;
    // 20261020 ZJH 等结论 0.8 s、空闲 0.3 s：挂起的连接等得比空闲上限久也不能被关（评审 B-I5）
    REQUIRE_MESSAGE(rig.add(1, kCommAccessBoth, nPort, &strErr, QJsonObject{{QStringLiteral("startWaitSec"), 0.8}, {QStringLiteral("idleTimeoutSec"), 0.3}}), strErr.toStdString());
    // 20261020 ZJH 阻塞读期间本线程（= 界面线程）不转事件循环：宿主排到界面线程的动作执行不了，插件只能等到点
    const std::string strBody = R"({"action":"StartContinuous","recipe_id":0})";
    const std::string strPost = "POST /api/v1/recipes/actions HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\nContent-Length: " + std::to_string(strBody.size()) + "\r\n\r\n" + strBody;
    const std::string strGet = "GET /api/v1/state_machine HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";
    // 20261020 ZJH 第一段：只发开始作业。等 0.8 s 比空闲上限 0.3 s 长、收件缓冲是空的——挂起的连接不能被当成空闲关掉（Q15e 变异 M03）
    const SOCKET s1 = rawConnect(nPort, 5000);
    QElapsedTimer t;
    t.start();
    ::send(s1, strPost.data(), static_cast<int>(strPost.size()), 0);
    const auto vec1 = rawReplies(s1, 1);
    const qint64 nMs = t.elapsed();   // 20261020 ZJH 应答用了多久
    ::closesocket(s1);
    REQUIRE(vec1.size() == 1);
    CHECK(vec1[0].first == 200);
    CHECK(vec1[0].second == R"({"action_id":1,"job_id":null})");   // 20261020 ZJH 等不到：null
    CHECK(nMs >= 700);
    CHECK(nMs < 3000);
    // 20261020 ZJH 第二段：开始作业挂起之后 200 ms 再发查询（新到的字节）：查询的应答也要排在开始作业的后面（Q15e 变异 M02：原来一次发出绕开了）
    const SOCKET s2 = rawConnect(nPort, 5000);
    ::send(s2, strPost.data(), static_cast<int>(strPost.size()), 0);
    ::Sleep(200);
    ::send(s2, strGet.data(), static_cast<int>(strGet.size()), 0);
    const auto vec = rawReplies(s2, 2);
    ::closesocket(s2);
    REQUIRE(vec.size() == 2);
    CHECK(vec[0].second == R"({"action_id":2,"job_id":null})");
    CHECK(vec[1].first == 200);   // 20261020 ZJH 后一个请求排在它后面回，次序对
    CHECK(vec[1].second.find(R"("state":"Ready")") != std::string::npos);
    // 20261020 ZJH 放开事件循环：排着的动作照样执行（取舍 E-e：动作照样在队里）
    HttpClient cli;
    REQUIRE(cli.connectTo(nPort));
    CHECK(pumpUntil([&] { return cli.call("GET", "/api/v1/state_machine").strBody.find("ContinuousExecution") != std::string::npos; }, 3000));
    CHECK(cli.call("GET", "/api/v1/recipes/actions/1/status").strBody == R"({"status":"Succeeded","errors":[]})");
    CHECK(pumpUntil([&] { return cli.call("GET", "/api/v1/recipes/actions/2/status").strBody.find("Failed") != std::string::npos; }, 3000));   // 20261020 ZJH 第二个开始：已在跑，不执行
    // 20261020 ZJH 空闲 0.3 s：不说话的连接被关
    CHECK(cli.waitClosed(3000));
}

TEST_CASE("Q15e review rest plugin: Expect: 100-continue gets an interim reply before the body; a text/plain POST is refused") {
    RsRig rig;
    const quint16 nPort = freePort();
    QString strErr;
    REQUIRE_MESSAGE(rig.add(1, kCommAccessBoth, nPort, &strErr), strErr.toStdString());
    HttpClient cli;
    REQUIRE(cli.connectTo(nPort));
    cli.sendRaw("POST /api/v1/state_machine/actions HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\nExpect: 100-continue\r\nContent-Length: 17\r\n\r\n");
    REQUIRE(pumpUntil([&] { return cli.strBuf.find("HTTP/1.1 100 Continue\r\n\r\n") == 0; }, 3000));
    cli.strBuf.erase(0, 25);
    cli.sendRaw(R"({"action":"Halt"})");
    HttpReply r;
    REQUIRE(cli.read(&r));
    CHECK(r.nStatus == 200);
    CHECK(r.strBody == R"({"action_id":1})");
    // 20261020 ZJH 跨站表单那种 text/plain：415，不执行（评审 A-I1）
    cli.sendRaw("POST /api/v1/state_machine/actions HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: text/plain\r\nContent-Length: 17\r\n\r\n{\"action\":\"Halt\"}");
    HttpReply r2;
    REQUIRE(cli.read(&r2));
    CHECK(r2.nStatus == 415);
}

TEST_CASE("Q15e review rest plugin: an instance started while a job runs knows the job and the state it starts from") {
    RsRig rig;
    // 20261020 ZJH 还没有控制实例：界面开连续运行
    bool bDone = false;
    rig.rt.submit(LineCommand::StartContinuous, LineCaller{LineSource::Ui, QStringLiteral("tester")}, quartz::vision::LineArgs{}, [&](const LineResult&) { bDone = true; });
    REQUIRE(pumpUntil([&bDone] { return bDone; }, 5000));
    const quint32 nJob = rig.rt.runningJobId();   // 20261020 ZJH 在跑的作业
    REQUIRE(nJob > 0);
    const quint16 nPort = freePort();
    QString strErr;
    REQUIRE_MESSAGE(rig.add(1, kCommAccessMonitor, nPort, &strErr), strErr.toStdString());
    HttpClient cli;
    REQUIRE(cli.connectTo(nPort));
    // 20261020 ZJH 起实例时按宿主快照补上在跑的作业（Q15e 变异 M08 / 评审 A-M2）
    const HttpReply r = cli.call("GET", "/api/v1/jobs/" + std::to_string(nJob));
    CHECK(r.nStatus == 200);
    CHECK(r.json().object().value(QStringLiteral("status")).toString() == QStringLiteral("Executing"));
    CHECK(r.json().object().value(QStringLiteral("job_type")).toString() == QStringLiteral("ContinuousJob"));
    // 20261020 ZJH 界面停：StateChanged 的 from 是起来时对齐的 ContinuousExecution
    bDone = false;
    rig.rt.submit(LineCommand::Halt, LineCaller{LineSource::Ui, QStringLiteral("tester")}, quartz::vision::LineArgs{}, [&](const LineResult&) { bDone = true; });
    REQUIRE(pumpUntil([&bDone] { return bDone; }, 5000));
    REQUIRE(pumpUntil([&] { return cli.call("GET", "/api/v1/events?limit=10").strBody.find("StateChanged") != std::string::npos; }, 3000));
    const QJsonArray arr = cli.call("GET", "/api/v1/events?limit=10&direction=old_to_new").json().array();
    CHECK(arr.at(0).toObject().value(QStringLiteral("data")).toObject().value(QStringLiteral("from")).toString() == QStringLiteral("ContinuousExecution"));
    CHECK(cli.call("GET", "/api/v1/jobs/" + std::to_string(nJob)).json().object().value(QStringLiteral("status")).toString() == QStringLiteral("Finished"));
}
