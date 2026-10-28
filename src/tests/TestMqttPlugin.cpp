// 20261020 ZJH Q15d-P2 MQTT 插件的端到端用例（设计 docs/superpowers/specs/2026-10-20-quartz-q15d-mqtt-design.md R3–R8、R10，取舍 D-b…D-j）：
// 真宿主 + 假产线 + plugins/comm 的真 DLL；用例自己当 broker（QTcpServer + MqttCodec.h）：连接与订阅、连上整批发 retained 状态、动作经 QoS 1 / 2 进来（QoS 2 重发去重）、
// 结果与错误主题、QoS 2 发布的四步、断线重连重发 retained、broker 拒绝连接只报一次、只监视不订阅、配方表变了重发配方主题。
// Q15d 评审补：缺省客户端 ID 带计算机名、闪断提示、删配方清 isPrepared、只控制什么都不发、retained / 空动作不执行、发布开关、
// 起作业配方号不对的错误四主题、接管模式、content/{i}/value、在途窗口 64、断线不补发、保活 ping 与超时
#include <doctest/doctest.h>
#include "CommPluginHost.h"   // 宿主
#include "MqttCodec.h"        // 用例当 broker

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>

#include <functional>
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
namespace mq = quartz::mqtt;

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
void pumpFor(int nMs) { pumpUntil([] { return false; }, nMs); }

// 20261020 ZJH 假产线（起停都成）
struct MqLine {
    bool bStarted = false;
    bool bStartOk = true;   // 20261020 ZJH 假 = 起的时候报错
    LineSteps steps() {
        LineSteps s;
        s.fnAssemble = [this](QString*) { bStarted = false; return true; };
        s.fnStart = [this](bool, QString* pErr) {
            if (!bStartOk) {
                if (pErr) *pErr = QStringLiteral("camera failed");
                return false;
            }
            bStarted = true;
            return true;
        };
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
struct MqRig {
    quartz::vision::LineResultHub hub;
    MqLine                        line;
    LineRuntime                   rt;
    std::unique_ptr<CommPluginHost> pHost;
    QVector<CommRecipeEntry>      vecRecipes{{1, QStringLiteral("甲"), false}};   // 20261020 ZJH 配方表（用例可改）
    MqRig() {
        rt.setSteps(line.steps());
        rt.setResultHub(&hub);
        pHost = std::make_unique<CommPluginHost>(&rt, &hub);
        pHost->loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/comm"));
        pHost->setRecipeSource([this] { return vecRecipes; });
        pHost->refreshRecipes();
        REQUIRE(rt.boot(false, nullptr));
    }
    ~MqRig() { pHost.reset(); }
    void add(int nId, quint32 nAccess, quint16 nPort, const QJsonObject& objMore = QJsonObject()) {
        CommInstanceConfig c;
        c.nId = nId;
        c.strPlugin = QStringLiteral("mqtt");
        c.strName = QStringLiteral("mqtt-%1").arg(nId);
        c.nAccess = nAccess;
        c.objParams = QJsonObject{{QStringLiteral("hostname"), QStringLiteral("127.0.0.1")}, {QStringLiteral("port"), nPort}, {QStringLiteral("reconnectSec"), 0.5}};
        for (auto it = objMore.begin(); it != objMore.end(); ++it) c.objParams.insert(it.key(), it.value());
        QString strErr;
        REQUIRE_MESSAGE(pHost->addInstance(c, &strErr) == nId, strErr.toStdString());
        REQUIRE_MESSAGE(pHost->startInstance(nId, &strErr), strErr.toStdString());
    }
    void feed(bool bOk) {
        quartz::vision::RunRecord r;
        r.strStation = QStringLiteral("甲");
        r.bHasFrame = true;
        r.bOk = bOk;
        hub.onRecord(r);
    }
    void run(LineCommand eCmd) {
        bool bDone = false;
        rt.submit(eCmd, LineCaller{LineSource::Ui, QStringLiteral("tester")}, quartz::vision::LineArgs{}, [&](const LineResult&) { bDone = true; });
        REQUIRE(pumpUntil([&bDone] { return bDone; }, 5000));
    }
    QString log(int nId) const { return pHost->instanceLog(nId).join(QLatin1Char('\n')); }
};

// 20261020 ZJH 用例当的 broker（一次只接一个客户端）：记下收到的包，按标准回应答
struct FakeBroker {
    struct Msg {
        std::string strTopic;    // 20261020 ZJH 主题
        std::string strPayload;  // 20261020 ZJH 载荷
        int         nQos = 0;    // 20261020 ZJH QoS
        bool        bRetain = false;
    };
    QTcpServer              server;
    QTcpSocket*             pSock = nullptr;   // 20261020 ZJH 当前连接
    std::string             strIn;             // 20261020 ZJH 收到还没成包的字节
    int                     nConnects = 0;     // 20261020 ZJH 收到几次 CONNECT
    mq::ConnectOptions      lastConnect;       // 20261020 ZJH 最近一次 CONNECT
    std::vector<std::string> vecSubscribed;    // 20261020 ZJH 订阅过的主题
    std::vector<Msg>        vecMsgs;           // 20261020 ZJH 插件发布的
    std::vector<std::uint16_t> vecPubacks;     // 20261020 ZJH 插件回的 PUBACK 包号
    std::vector<std::uint16_t> vecPubrecs;     // 20261020 ZJH 插件回的 PUBREC 包号
    std::vector<std::uint16_t> vecPubcomps;    // 20261020 ZJH 插件回的 PUBCOMP 包号
    int                     nPubrels = 0;      // 20261020 ZJH 插件发的 PUBREL 个数
    int                     nPings = 0;        // 20261020 ZJH 插件发的 PINGREQ 个数
    std::uint8_t            nConnackCode = 0;  // 20261020 ZJH CONNACK 回什么（0 = 接受）
    bool                    bAnswerPings = true;    // 20261020 ZJH Q15d 评审：假 = 不回 PINGRESP（保活超时）
    bool                    bAckPublishes = true;   // 20261020 ZJH Q15d 评审：假 = 插件的 QoS 1 / 2 发布先扣着不回应答（在途窗口）
    std::vector<std::pair<int, std::uint16_t>> vecHeld;   // 20261020 ZJH 扣着的应答：(QoS, 包号)，releaseHeld 补回
    int                     nDisconnects = 0;       // 20261020 ZJH 插件发的 DISCONNECT 个数

    FakeBroker() { REQUIRE(server.listen(QHostAddress::LocalHost, 0)); }
    quint16 port() const { return server.serverPort(); }
    void send(const std::string& s) {
        if (pSock) {
            pSock->write(s.data(), static_cast<qint64>(s.size()));
            pSock->flush();
        }
    }
    // 20261020 ZJH 收新连接、读包、回应答（在 pumpUntil 的条件里调）
    void poll() {
        while (server.hasPendingConnections()) {
            if (pSock) pSock->deleteLater();
            pSock = server.nextPendingConnection();
            strIn.clear();
        }
        if (!pSock) return;
        const QByteArray ba = pSock->readAll();
        strIn.append(ba.constData(), static_cast<std::size_t>(ba.size()));
        for (;;) {
            mq::Packet pk;
            std::size_t nUsed = 0;
            if (mq::takePacket(strIn, &pk, &nUsed) != mq::Decode::Ok) break;
            strIn.erase(0, nUsed);
            handle(pk);
        }
    }
    void handle(const mq::Packet& pk) {
        std::uint16_t nId = 0;
        switch (pk.eType) {
            case mq::PacketType::Connect:
                ++nConnects;
                REQUIRE(mq::parseConnect(pk, &lastConnect));
                send(mq::encodeConnack(false, nConnackCode));
                break;
            case mq::PacketType::Subscribe: {
                std::vector<std::pair<std::string, int>> vecTopics;
                REQUIRE(mq::parseSubscribe(pk, &nId, &vecTopics));
                for (const auto& t : vecTopics) vecSubscribed.push_back(t.first);
                send(mq::encodeSuback(nId, 1));
                break;
            }
            case mq::PacketType::Publish: {
                mq::PublishInfo pub;
                REQUIRE(mq::parsePublish(pk, &pub));
                vecMsgs.push_back(Msg{pub.strTopic, pub.strPayload, pub.nQos, pub.bRetain});
                if (!bAckPublishes) {   // 20261020 ZJH 扣着：记下，releaseHeld 时补回
                    if (pub.nQos > 0) vecHeld.emplace_back(pub.nQos, pub.nPacketId);
                    break;
                }
                if (pub.nQos == 1) send(mq::encodeAck(mq::PacketType::Puback, pub.nPacketId));
                if (pub.nQos == 2) send(mq::encodeAck(mq::PacketType::Pubrec, pub.nPacketId));
                break;
            }
            case mq::PacketType::Pubrel:
                ++nPubrels;
                REQUIRE(mq::parseAckId(pk, &nId));
                send(mq::encodeAck(mq::PacketType::Pubcomp, nId));
                break;
            case mq::PacketType::Puback: REQUIRE(mq::parseAckId(pk, &nId)); vecPubacks.push_back(nId); break;
            case mq::PacketType::Pubrec: REQUIRE(mq::parseAckId(pk, &nId)); vecPubrecs.push_back(nId); break;
            case mq::PacketType::Pubcomp: REQUIRE(mq::parseAckId(pk, &nId)); vecPubcomps.push_back(nId); break;
            case mq::PacketType::Pingreq:
                ++nPings;
                if (bAnswerPings) send(mq::encodePingresp());
                break;
            case mq::PacketType::Disconnect: ++nDisconnects; break;
            default: break;
        }
    }
    // 20261020 ZJH 等到某主题出现一条（返回最新的那一条的载荷；等不到 = 空）
    bool waitTopic(const std::string& strTopic, int nMs = 5000) {
        return pumpUntil([&] {
            poll();
            for (const Msg& m : vecMsgs) {
                if (m.strTopic == strTopic) return true;
            }
            return false;
        }, nMs);
    }
    const Msg* last(const std::string& strTopic) const {
        for (auto it = vecMsgs.rbegin(); it != vecMsgs.rend(); ++it) {
            if (it->strTopic == strTopic) return &*it;
        }
        return nullptr;
    }
    int count(const std::string& strTopic) const {
        int n = 0;
        for (const Msg& m : vecMsgs) n += m.strTopic == strTopic ? 1 : 0;
        return n;
    }
    // 20261020 ZJH 等到某主题的最新一条载荷等于 strPayload
    bool waitValue(const std::string& strTopic, const std::string& strPayload, int nMs = 5000) {
        return pumpUntil([&] {
            poll();
            const Msg* p = last(strTopic);
            return p && p->strPayload == strPayload;
        }, nMs);
    }
    // 20261020 ZJH 把扣着的应答按收到的次序补回（QoS 1 回 PUBACK、QoS 2 回 PUBREC），之后照常应答
    void releaseHeld() {
        bAckPublishes = true;
        for (const auto& pr : vecHeld) send(mq::encodeAck(pr.first == 1 ? mq::PacketType::Puback : mq::PacketType::Pubrec, pr.second));
        vecHeld.clear();
    }
    // 20261020 ZJH 只转事件循环、边转边读包（不读的话插件发来的应答留在套接字里没人看）
    void pumpFor(int nMs) {
        pumpUntil([this] { poll(); return false; }, nMs);
    }
    // 20261020 ZJH 某主题收到过的全部载荷（失败信息用）
    std::string history(const std::string& strTopic) const {
        std::string s;
        for (const Msg& m : vecMsgs) {
            if (m.strTopic == strTopic) s += m.strPayload + " | ";
        }
        return s;
    }
    bool waitConnected(int nMs = 5000) {
        return pumpUntil([&] { poll(); return nConnects > 0 && !vecSubscribed.empty(); }, nMs);
    }
};

}   // namespace

TEST_CASE("Q15d-P2 mqtt plugin: connects, subscribes to the action topic and publishes the retained state on connect") {
    MqRig rig;
    FakeBroker broker;
    rig.add(1, kCommAccessBoth, broker.port());
    REQUIRE(broker.waitConnected());
    // 20261020 ZJH 缺省客户端 ID = quartz-<计算机名>-<实例编号>（取舍 D-q：两台 Quartz 共用一个 broker 不撞；计算机名里字母数字与 - _ 以外的换成 _）
    std::string strMachine = qEnvironmentVariable("COMPUTERNAME").toStdString();
    for (char& c : strMachine) {
        const bool bOk = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_';
        if (!bOk) c = '_';
    }
    CHECK(broker.lastConnect.strClientId == (strMachine.empty() ? std::string("quartz-1") : "quartz-" + strMachine + "-1"));
    CHECK(broker.lastConnect.bCleanSession);
    CHECK(broker.lastConnect.nKeepAliveSec == 30);
    CHECK(broker.vecSubscribed == std::vector<std::string>{"quartz/action"});
    REQUIRE(broker.waitValue("quartz/state", "\"Ready\""));
    CHECK(broker.last("quartz/state")->bRetain);
    CHECK(broker.last("quartz/state")->nQos == 1);
    CHECK(broker.waitValue("quartz/mode", "\"Automatic\""));
    CHECK(broker.waitValue("quartz/status/runningJobId", "null"));
    CHECK(broker.waitValue("quartz/preparedRecipeIds", "[]"));
    REQUIRE(broker.waitTopic("quartz/recipes"));
    CHECK(broker.last("quartz/recipes")->strPayload == R"([{"id":"1","description":"甲","inputs":[],"outputs":[],"outputData":[]}])");
    CHECK(broker.last("quartz/recipes")->nQos == 2);
    CHECK(broker.waitValue("quartz/recipes/1/isPrepared", "false"));
    broker.pumpFor(300);
    CHECK(broker.count("quartz/state") == 1);   // 20261020 ZJH 值没变不重发
    CHECK(broker.nPubrels >= 1);                // 20261020 ZJH 配方是 QoS 2：PUBREC 之后插件发了 PUBREL
    // 20261020 ZJH 停实例：先发 DISCONNECT 再关（broker 当正常下线；评审 A-M5）
    rig.pHost->stopInstance(1);
    CHECK(pumpUntil([&] { broker.poll(); return broker.nDisconnects == 1; }, 3000));
}

TEST_CASE("Q15d-P2 mqtt plugin: actions arrive on the action topic, results and errors go out on their topics") {
    MqRig rig;
    FakeBroker broker;
    rig.add(1, kCommAccessBoth, broker.port());
    REQUIRE(broker.waitConnected());
    REQUIRE(broker.waitValue("quartz/state", "\"Ready\""));
    // 20261020 ZJH QoS 1 的动作：回 PUBACK、执行
    broker.send(mq::encodePublish("quartz/action", R"({"actionType":"StartContinuous","measId":"M-1"})", 1, false, false, 11));
    REQUIRE(broker.waitValue("quartz/state", "\"ContinuousExecution\""));
    CHECK(broker.vecPubacks == std::vector<std::uint16_t>{11});
    CHECK(broker.waitValue("quartz/status/runningJobId", "1"));
    // 20261020 ZJH 结果：recipes/0/result（没准备配方）、content/{i}/value；QoS 0、不 retained
    rig.feed(false);
    REQUIRE(broker.waitTopic("quartz/recipes/0/result"));
    const FakeBroker::Msg* pRes = broker.last("quartz/recipes/0/result");
    CHECK_FALSE(pRes->bRetain);
    CHECK(pRes->nQos == 0);
    CHECK(pRes->strPayload.find(R"("id":1,"recipeId":"0","jobId":1,"measId":"M-1","partId":null)") != std::string::npos);
    CHECK(pRes->strPayload.find(R"("resultState":"Completed")") != std::string::npos);
    // 20261020 ZJH Q15f 评审 B-M10：有帧的结果带宿主算的计时（这条记录没给帧时刻与流程耗时：按兜底，采集 0、处理 0）
    CHECK(pRes->strPayload.find(R"("acquisitionDurationMillis":0,"processingDurationMillis":0})") != std::string::npos);
    CHECK(pRes->strPayload.find(R"("processingTimes":{"executionStartTime":")") != std::string::npos);
    // 20261020 ZJH 动作做不成（已在跑再启动）：error 主题，cause = 动作名，QoS 2
    broker.send(mq::encodePublish("quartz/action", R"({"actionType":"StartContinuous"})", 0, false, false, 0));
    REQUIRE(broker.waitTopic("quartz/error"));
    CHECK(broker.last("quartz/error")->strPayload.find(R"("cause":"StartContinuous")") != std::string::npos);
    CHECK(broker.last("quartz/error")->nQos == 2);
    CHECK(broker.waitTopic("quartz/error/brief"));
    CHECK(broker.waitTopic("quartz/error/code"));
    CHECK(broker.waitTopic("quartz/error/message"));
    // 20261020 ZJH 认不出的动作：error，cause = null
    const int nErrors = broker.count("quartz/error");
    broker.send(mq::encodePublish("quartz/action", R"({"actionType":"Fly"})", 0, false, false, 0));
    REQUIRE(pumpUntil([&] { broker.poll(); return broker.count("quartz/error") > nErrors; }, 5000));
    CHECK(broker.last("quartz/error")->strPayload.find(R"("cause":null)") != std::string::npos);
    CHECK(broker.last("quartz/error")->strPayload.find(R"("code":11521)") != std::string::npos);   // 20261020 ZJH 插件没执行 = 0x2D01（评审 A-M6：不发 0）
    // 20261020 ZJH QoS 2 的动作重发（DUP）：回两次 PUBREC，只执行一次；PUBREL → PUBCOMP
    // 20261020 ZJH 停机经 MQTT 发（运行着的控制实例 = 受控来源：界面要先接管才能停）
    broker.send(mq::encodePublish("quartz/action", R"({"actionType":"Halt"})", 1, false, false, 12));
    const bool bHalted = broker.waitValue("quartz/state", "\"Halted\"");
    const std::string strWhy = broker.history("quartz/state") + " // " + rig.log(1).toStdString();   // 20261020 ZJH 先拼好：doctest 的消息参数里不能写 a + b
    REQUIRE_MESSAGE(bHalted, strWhy);
    const quint64 nActionsBefore = rig.pHost->actionsArrivedForTest();   // 20261020 ZJH 到了界面线程的动作数
    broker.send(mq::encodePublish("quartz/action", R"({"actionType":"Reset"})", 2, false, false, 21));
    broker.send(mq::encodePublish("quartz/action", R"({"actionType":"Reset"})", 2, false, true, 21));
    REQUIRE(pumpUntil([&] { broker.poll(); return broker.vecPubrecs.size() == 2; }, 5000));
    broker.send(mq::encodeAck(mq::PacketType::Pubrel, 21));
    REQUIRE(pumpUntil([&] { broker.poll(); return broker.vecPubcomps == std::vector<std::uint16_t>{21}; }, 5000));
    REQUIRE(broker.waitValue("quartz/state", "\"Ready\""));
    broker.pumpFor(300);
    CHECK(rig.pHost->actionsArrivedForTest() == nActionsBefore + 1);   // 20261020 ZJH 重发的没再执行（取舍 D-i）
    CHECK(rig.log(1).count(QStringLiteral("动作没执行")) == 1);       // 20261020 ZJH 只有 Fly 那一条
    CHECK(broker.count("quartz/mode") == 1);   // 20261020 ZJH 状态刷了十几次、mode 一直是 Automatic：只发过一次（评审 B-I6，取舍 D-c）
}

TEST_CASE("Q15d-P2 mqtt plugin: reconnects after the broker drops it and republishes the retained state; a refused CONNACK is reported once") {
    MqRig rig;
    FakeBroker broker;
    rig.add(1, kCommAccessBoth, broker.port());
    REQUIRE(broker.waitConnected());
    REQUIRE(broker.waitValue("quartz/state", "\"Ready\""));
    // 20261020 ZJH broker 断开：插件按间隔重连，retained 状态整批重发（取舍 D-c）
    broker.pSock->abort();
    REQUIRE(pumpUntil([&] { broker.poll(); return broker.nConnects >= 2 && broker.count("quartz/state") >= 2; }, 8000));
    CHECK(rig.log(1).contains(QStringLiteral("和 broker 断开")));
    // 20261020 ZJH broker 拒绝（返回码 5）：只报一次、照样重试（评审 A-M13：按拒绝之后的 CONNECT 数等）
    broker.nConnackCode = 5;
    const int nBeforeRefusal = broker.nConnects;   // 20261020 ZJH 拒绝之前连过几次
    broker.pSock->abort();
    REQUIRE(pumpUntil([&] { broker.poll(); return broker.nConnects >= nBeforeRefusal + 3; }, 10000));
    CHECK(rig.log(1).count(QStringLiteral("not authorized")) == 1);
    const qsizetype nUpBefore = rig.log(1).count(QStringLiteral("连上 broker"));   // 20261020 ZJH 放行之前连上过几次（评审 A-M13：原来 >= 2 拒绝前就满足）
    broker.nConnackCode = 0;   // 20261020 ZJH 放行：又连上
    REQUIRE(pumpUntil([&] { broker.poll(); return rig.log(1).count(QStringLiteral("连上 broker")) > nUpBefore; }, 10000));
    // 20261020 ZJH 连上不到 3 s 就被断开、连着 3 次（前两次断开也是刚连上）：提示客户端 ID 可能重复（评审 A-I3：broker 踢旧连接的样子）
    CHECK_FALSE(rig.log(1).contains(QStringLiteral("同一个客户端 ID")));
    broker.pSock->abort();
    REQUIRE(pumpUntil([&] { broker.poll(); return rig.log(1).contains(QStringLiteral("同一个客户端 ID")); }, 5000));
}

TEST_CASE("Q15d-P2 mqtt plugin: a monitor-only instance does not subscribe; a recipe list change republishes the recipe topics") {
    MqRig rig;
    FakeBroker broker;
    rig.add(1, kCommAccessMonitor, broker.port(), QJsonObject{{QStringLiteral("topicPrefix"), QStringLiteral("plant/v1")}, {QStringLiteral("compactJson"), false}});
    REQUIRE(pumpUntil([&] { broker.poll(); return broker.nConnects > 0 && broker.count("plant/v1/state") > 0; }, 5000));
    broker.pumpFor(300);
    CHECK(broker.vecSubscribed.empty());   // 20261020 ZJH 只监视：不订阅动作（照 MERLIC）
    CHECK(broker.last("plant/v1/recipes")->strPayload.find("\n  {") != std::string::npos);   // 20261020 ZJH 不紧凑：缩进
    // 20261020 ZJH 配方表变了（宿主发 RecipesChanged）：配方主题重发
    rig.vecRecipes.push_back(CommRecipeEntry{2, QStringLiteral("乙"), false});
    rig.pHost->refreshRecipes();
    CHECK(broker.waitTopic("plant/v1/recipes/2/isPrepared"));
    CHECK(broker.last("plant/v1/recipes")->strPayload.find("乙") != std::string::npos);
    // 20261020 ZJH 删了 1 号：它的 isPrepared 发零字节的 retained（broker 删掉留着的旧值；评审 A-M2 / B-I3）
    rig.vecRecipes.removeFirst();
    rig.pHost->refreshRecipes();
    REQUIRE(broker.waitValue("plant/v1/recipes/1/isPrepared", ""));
    CHECK(broker.last("plant/v1/recipes/1/isPrepared")->bRetain);
    CHECK(broker.last("plant/v1/recipes")->strPayload.find("甲") == std::string::npos);
    // 20261020 ZJH 只监视的实例不让产线受控：界面照常起停，状态跟着发
    rig.run(LineCommand::StartContinuous);
    CHECK(broker.waitValue("plant/v1/state", "\"ContinuousExecution\""));
    rig.run(LineCommand::Halt);
    CHECK(broker.waitValue("plant/v1/state", "\"Halted\""));
}

TEST_CASE("Q15d review mqtt plugin: a control-only instance publishes nothing; retained or empty messages on the action topic are acknowledged but not executed") {
    MqRig rig;
    FakeBroker broker;
    rig.add(1, kCommAccessControl, broker.port());
    REQUIRE(broker.waitConnected());
    broker.pumpFor(300);
    CHECK(broker.vecMsgs.empty());   // 20261020 ZJH 只有控制：状态 / 配方 / 结果 / 错误都不发（取舍 D-u）
    // 20261020 ZJH 订阅时 broker 推来的 retained 旧动作、别人清 retained 的零字节：回 PUBACK，不执行（评审 A-I2：原来重连一次就再开跑一次）
    const quint64 nBefore = rig.pHost->actionsArrivedForTest();   // 20261020 ZJH 到了界面线程的动作数
    broker.send(mq::encodePublish("quartz/action", R"({"actionType":"StartContinuous"})", 1, true, false, 7));
    broker.send(mq::encodePublish("quartz/action", "", 1, false, false, 8));
    REQUIRE(pumpUntil([&] { broker.poll(); return broker.vecPubacks.size() == 2; }, 5000));
    broker.pumpFor(300);
    CHECK(rig.pHost->actionsArrivedForTest() == nBefore);
    CHECK_FALSE(rig.line.bStarted);
    CHECK(rig.log(1).contains(QStringLiteral("retained 消息：不执行")));
    CHECK_FALSE(rig.log(1).contains(QStringLiteral("动作没执行")));   // 20261020 ZJH 零字节的连解析都不做（不是坏动作）
    // 20261020 ZJH 正常的动作照样执行；动作失败也不发错误（没有监视权限）
    broker.send(mq::encodePublish("quartz/action", R"({"actionType":"StartContinuous"})", 1, false, false, 9));
    REQUIRE(pumpUntil([&] { broker.poll(); return rig.line.bStarted; }, 5000));
    broker.send(mq::encodePublish("quartz/action", R"({"actionType":"Fly"})", 0, false, false, 0));
    REQUIRE(pumpUntil([&] { broker.poll(); return rig.log(1).contains(QStringLiteral("动作没执行")); }, 5000));
    broker.pumpFor(300);
    CHECK(broker.vecMsgs.empty());
}

TEST_CASE("Q15d review mqtt plugin: publish switches, a start with a recipe that is not prepared, the error sub-topics and the take-over mode") {
    MqRig rig;
    FakeBroker broker;
    rig.add(1, kCommAccessBoth, broker.port(), QJsonObject{{QStringLiteral("publishRecipes"), false}, {QStringLiteral("publishResults"), false}});
    REQUIRE(broker.waitConnected());
    REQUIRE(broker.waitValue("quartz/state", "\"Ready\""));
    // 20261020 ZJH 起作业带的配方号不是准备着的（没准备 = 0）：宿主执行那一刻拒（码 0x2402 = 9218），错误四个主题齐、不 retained（评审 A-I4 / B-I1）
    broker.send(mq::encodePublish("quartz/action", R"({"actionType":"StartSingleJob","recipeId":"7"})", 1, false, false, 3));
    REQUIRE(broker.waitTopic("quartz/error/message"));
    const std::string strErr = broker.last("quartz/error")->strPayload;   // 20261020 ZJH error.json
    INFO(strErr);
    CHECK(strErr.find(R"("code":9218)") != std::string::npos);
    CHECK(strErr.find(R"("cause":"StartSingleJob")") != std::string::npos);
    CHECK(strErr.find("配方 7 没准备") != std::string::npos);
    CHECK_FALSE(broker.last("quartz/error")->bRetain);
    CHECK(broker.last("quartz/error/code")->strPayload == "9218");
    CHECK(broker.last("quartz/error/message")->strPayload.find("配方 7 没准备") != std::string::npos);
    REQUIRE(broker.waitTopic("quartz/error/brief"));
    CHECK(broker.last("quartz/error/brief")->strPayload.front() == '"');   // 20261020 ZJH JSON 串
    CHECK_FALSE(rig.line.bStarted);
    // 20261020 ZJH 错误是 QoS 2：再来 20 条（80 个包，超过在途窗口 64）全都到——PUBCOMP 回来在途就腾出（QoS 2 发布的四步走完）
    const int nErrBefore = broker.count("quartz/error");   // 20261020 ZJH 之前的错误条数
    for (int k = 0; k < 20; ++k) broker.send(mq::encodePublish("quartz/action", R"({"actionType":"Fly"})", 0, false, false, 0));
    const bool bAllErrors = pumpUntil([&] { broker.poll(); return broker.count("quartz/error/message") >= nErrBefore + 20; }, 8000);
    const std::string strPubrels = std::to_string(broker.nPubrels);   // 20261020 ZJH 先拼好：doctest 的消息参数里不能写 a + b
    CHECK_MESSAGE(bAllErrors, strPubrels);
    // 20261020 ZJH 发布配方 / 结果关着：没有配方主题、跑起来喂结果也没有结果主题
    broker.send(mq::encodePublish("quartz/action", R"({"actionType":"StartContinuous"})", 1, false, false, 4));
    REQUIRE(broker.waitValue("quartz/state", "\"ContinuousExecution\""));
    rig.feed(true);
    broker.pumpFor(300);
    CHECK(broker.count("quartz/recipes/0/result") == 0);
    CHECK(broker.count("quartz/recipes") == 0);
    CHECK(broker.count("quartz/recipes/1/isPrepared") == 0);
    // 20261020 ZJH 界面接管：mode 与 state 都是 FrontendAccess；交还变回 Automatic
    QString strWhy;
    REQUIRE_MESSAGE(rig.rt.takeOver(QStringLiteral("eng"), quartz::vision::TakeOverOrigin::Manual, &strWhy), strWhy.toStdString());
    CHECK(broker.waitValue("quartz/mode", "\"FrontendAccess\""));
    CHECK(broker.waitValue("quartz/state", "\"FrontendAccess\""));
    rig.rt.release(quartz::vision::ReleaseReason::Manual);
    CHECK(broker.waitValue("quartz/mode", "\"Automatic\""));
    CHECK(broker.waitValue("quartz/state", "\"ContinuousExecution\""));
}

TEST_CASE("Q15d review mqtt plugin: values go to content/{i}/value; QoS 1 results stop at 64 in flight and the unacknowledged ones are not resent after a reconnect") {
    MqRig rig;
    quartz::vision::ExposeItem it;   // 20261020 ZJH 结果区一项：甲.测.width → 宽度（DINT 0）
    it.eKind = quartz::vision::ExposeKind::Result;
    it.strStation = QStringLiteral("甲");
    it.strNode = QStringLiteral("测");
    it.strRef = QStringLiteral("width");
    it.strName = QStringLiteral("宽度");
    it.eType = quartz::vision::ExposeType::DInt;
    it.nSlot = 0;
    rig.hub.setLayout({it});
    FakeBroker broker;
    // 20261021 ZJH HC13-P5：断线补发结果缺省开（1000 条）；这一条钉的是 MERLIC 原样的「不补发」，所以显式关掉（offlineResults = 0）
    rig.add(1, kCommAccessBoth, broker.port(), QJsonObject{{QStringLiteral("qosResults"), 1}, {QStringLiteral("publishErrors"), false}, {QStringLiteral("offlineResults"), 0}});
    REQUIRE(broker.waitConnected());
    REQUIRE(broker.waitValue("quartz/state", "\"Ready\""));
    broker.send(mq::encodePublish("quartz/action", R"({"actionType":"StartContinuous"})", 1, false, false, 5));
    REQUIRE(broker.waitValue("quartz/state", "\"ContinuousExecution\""));
    // 20261020 ZJH 发布错误关着：认不出的动作只记日志，不发 error 主题
    broker.send(mq::encodePublish("quartz/action", R"({"actionType":"Fly"})", 0, false, false, 0));
    REQUIRE(pumpUntil([&] { broker.poll(); return rig.log(1).contains(QStringLiteral("动作没执行")); }, 5000));
    broker.pumpFor(200);
    CHECK(broker.count("quartz/error") == 0);
    // 20261020 ZJH 一条带值的结果：result 的 content 与 content/0/value
    quartz::vision::RunRecord r;
    r.strStation = QStringLiteral("甲");
    r.bHasFrame = true;
    r.bOk = true;
    quartz::vision::ExposedValue ev;
    ev.strNode = QStringLiteral("测");
    ev.strRef = QStringLiteral("width");
    ev.value = 42;
    ev.nFlags = quartz::vision::exposeflag::kValid | quartz::vision::exposeflag::kComputed;
    r.vecExposed = {ev};
    rig.hub.onRecord(r);
    REQUIRE(broker.waitValue("quartz/recipes/0/result/content/0/value", "42"));
    CHECK(broker.last("quartz/recipes/0/result/content/0/value")->nQos == 1);
    CHECK(broker.last("quartz/recipes/0/result")->strPayload.find(R"("content":[{"name":"宽度","value":42}])") != std::string::npos);
    // 20261020 ZJH broker 扣着应答：在途到 64 条为止，其余排队（取舍 D-j）
    broker.pumpFor(200);
    broker.bAckPublishes = false;
    const std::size_t nBase = broker.vecMsgs.size();   // 20261020 ZJH 扣应答之前收到的条数
    for (int k = 0; k < 50; ++k) rig.hub.onRecord(r);   // 20261020 ZJH 50 条结果 × 2 个主题 = 100 条 QoS 1
    broker.pumpFor(800);
    CHECK(broker.vecMsgs.size() - nBase == 64);
    // 20261020 ZJH 排着时状态变了两回（接管、交还）：队列里同主题的 retained 只留最新值，FrontendAccess 不会再发出去（取舍 D-p，评审 A-I1 / B-I2）
    QString strWhy;
    REQUIRE_MESSAGE(rig.rt.takeOver(QStringLiteral("eng"), quartz::vision::TakeOverOrigin::Manual, &strWhy), strWhy.toStdString());
    broker.pumpFor(200);
    rig.rt.release(quartz::vision::ReleaseReason::Manual);
    broker.pumpFor(200);
    CHECK(broker.vecMsgs.size() - nBase == 64);   // 20261020 ZJH 还是 64：状态也在排队
    broker.releaseHeld();   // 20261020 ZJH 补回应答：排着的 36 条结果 + 最新的状态发出来
    REQUIRE(pumpUntil([&] { broker.poll(); return broker.count("quartz/recipes/0/result") == 51; }, 5000));
    broker.pumpFor(300);
    CHECK(broker.count("quartz/recipes/0/result/content/0/value") == 51);
    CHECK(broker.last("quartz/state")->strPayload == "\"ContinuousExecution\"");
    for (const FakeBroker::Msg& m : broker.vecMsgs) CHECK(m.strPayload != "\"FrontendAccess\"");
    // 20261020 ZJH 再扣一批后断线：没确认的结果不补发（取舍 D-o：clean session，结果只给当时的订阅者）；retained 状态照发
    broker.bAckPublishes = false;
    const std::size_t nBase2 = broker.vecMsgs.size();   // 20261020 ZJH 第二批之前收到的条数
    for (int k = 0; k < 50; ++k) rig.hub.onRecord(r);
    broker.pumpFor(800);
    CHECK(broker.vecMsgs.size() - nBase2 == 64);
    broker.bAckPublishes = true;
    broker.vecHeld.clear();   // 20261020 ZJH 扣着的不补了（连接要断）
    const int nStateBefore = broker.count("quartz/state");
    broker.pSock->abort();
    REQUIRE(pumpUntil([&] { broker.poll(); return broker.nConnects >= 2 && broker.count("quartz/state") > nStateBefore; }, 8000));
    broker.pumpFor(500);
    bool bResent = false;   // 20261020 ZJH 重连后又收到结果
    for (std::size_t i = nBase2 + 64; i < broker.vecMsgs.size(); ++i) bResent = bResent || broker.vecMsgs[i].strTopic.find("/result") != std::string::npos;
    CHECK_FALSE(bResent);
    CHECK(rig.log(1).contains(QStringLiteral("100 条结果 / 错误没确认送达")));
}

TEST_CASE("Q15d review mqtt plugin: keep-alive pings while results stream out and drops the link when the broker stops answering") {
    MqRig rig;
    FakeBroker broker;
    // 20261020 ZJH 地址写 localhost：插件不解析主机名，按 127.0.0.1 连
    rig.add(1, kCommAccessBoth, broker.port(), QJsonObject{{QStringLiteral("keepAliveSec"), 1}, {QStringLiteral("hostname"), QStringLiteral("localhost")}});
    REQUIRE(broker.waitConnected());
    CHECK(broker.lastConnect.nKeepAliveSec == 1);
    REQUIRE(broker.waitValue("quartz/state", "\"Ready\""));
    broker.send(mq::encodePublish("quartz/action", R"({"actionType":"StartContinuous"})", 0, false, false, 0));
    REQUIRE(broker.waitValue("quartz/state", "\"ContinuousExecution\""));
    // 20261020 ZJH 连续发 QoS 0 结果 2.5 s（发送一直不空闲、broker 什么都不回）：照样 ping、不断线（评审 A-C1：原来按发送空闲判，永远不 ping，接收空闲到 1.5 倍自己断线）
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 2500) {
        rig.feed(true);
        broker.pumpFor(100);
    }
    CHECK(broker.nPings >= 1);
    CHECK(broker.nConnects == 1);
    CHECK_FALSE(rig.log(1).contains(QStringLiteral("保活超时")));
    // 20261020 ZJH broker 不回 PINGRESP：保活秒数内没有任何回应就断开、照样重连
    broker.bAnswerPings = false;
    REQUIRE(pumpUntil([&] { broker.poll(); return rig.log(1).contains(QStringLiteral("保活超时")); }, 6000));
    broker.bAnswerPings = true;
    REQUIRE(pumpUntil([&] { broker.poll(); return broker.nConnects >= 2; }, 5000));
}

// 20261021 ZJH HC13-P5（设计 docs/superpowers/specs/2026-10-21-quartz-hc13-audit-hardening-design.md R5-3）：断线补发结果——
// broker 断开期间的结果整条先攒着（有上限、满了丢最旧），重连后按先后补发；补发上限之外丢掉的有一句提示
TEST_CASE("HC13-mqtt-offline-results: results produced while the broker is gone are buffered and replayed after the reconnect") {
    MqRig rig;
    FakeBroker broker;
    rig.add(1, kCommAccessBoth, broker.port(), QJsonObject{{QStringLiteral("offlineResults"), 3}});   // 20261021 ZJH 上限 3：多出来的丢最旧
    REQUIRE(broker.waitConnected());
    REQUIRE(broker.waitValue("quartz/state", "\"Ready\""));
    broker.send(mq::encodePublish("quartz/action", R"({"actionType":"StartContinuous"})", 0, false, false, 0));
    REQUIRE(broker.waitValue("quartz/state", "\"ContinuousExecution\""));
    rig.feed(true);                                                   // 20261021 ZJH 连着时的一条：照常发
    REQUIRE(pumpUntil([&] { broker.poll(); return broker.count("quartz/recipes/0/result") == 1; }, 5000));
    broker.pSock->abort();                                            // 20261021 ZJH 断开
    REQUIRE(pumpUntil([&] { broker.poll(); return rig.log(1).contains(QStringLiteral("和 broker 断开")); }, 5000));
    for (int k = 0; k < 5; ++k) rig.feed(k % 2 == 0);                 // 20261021 ZJH 断开期间来了 5 条结果（重连要等 0.5 s）
    REQUIRE(pumpUntil([&] { broker.poll(); return rig.log(1).contains(QStringLiteral("结果先攒着")); }, 5000));
    REQUIRE(pumpUntil([&] { broker.poll(); return broker.nConnects >= 2 && broker.count("quartz/recipes/0/result") >= 4; }, 8000));
    broker.pumpFor(300);
    CHECK(broker.count("quartz/recipes/0/result") == 4);              // 20261021 ZJH 1 条连着时的 + 补发 3 条（上限）
    CHECK(rig.log(1).contains(QStringLiteral("补发断线期间的结果 3 条")));
    CHECK(rig.log(1).contains(QStringLiteral("没能留住")));             // 20261021 ZJH 最旧的 2 条超了上限
}
