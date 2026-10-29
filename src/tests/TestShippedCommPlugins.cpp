// 20261020 ZJH Q15c-P1 / P2 出厂通讯插件的端到端用例（设计 docs/superpowers/specs/2026-10-20-quartz-q15c-tcp-text-design.md R3 / R4 / R8）：
// 真宿主 + 假产线（运行时 + 汇集器）+ 从 <程序目录>/plugins/comm 加载的真 DLL（事件记录、TCP 文本），QTcpSocket / QTcpServer 当对端。
// 事件记录：事件进实例日志、按日写文件、只记结果；TCP 文本：服务端命令与应答、动作等 ActionDone 再回（带作业号）、结果按模板推、
// 监视实例拒控制、状态推送、超长行、行结束符、满员、端口占着起不来、改参数重起后端口能再绑、停实例关连接、客户端模式连对端与断线重连；
// 20261020 ZJH 评审修正补：动作应答只回发命令的连接 / 当场被拒当场回、FAULT 推送与开关、积压 1 MiB 断开、其余命令、对端半关照样收到应答、
// 事件记录三档过滤 / 不写文件 / 文件名非法字符 / 写不进只报一次、客户端连不上只报一次且对端起来后自己连上、经 DLL 校验、脚手架模板锚点与 DryRun
#include <winsock2.h>   // 20261020 ZJH 半关（::shutdown SD_SEND）——QTcpSocket 没有半关的接口；先于别的头
#include <doctest/doctest.h>
#include "CommPluginHost.h"   // 宿主

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QHostAddress>
#include <QLibrary>
#include <QProcess>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>

#include <functional>
#include <memory>
#include <string>

using namespace quartz::app;   // 20261020 ZJH 宿主在应用层
using quartz::vision::LineCaller;
using quartz::vision::LineCommand;
using quartz::vision::LineResult;
using quartz::vision::LineRuntime;
using quartz::vision::LineSource;
using quartz::vision::LineSteps;

namespace {   // 20261020 ZJH 本文件私有

// 20261020 ZJH 出厂插件的目录（主程序旁的真目录；用例程序与 quartz.exe 同一个输出目录）
QString shippedDir() {
    return QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/comm");
}

// 20261020 ZJH 转事件循环直到条件成立或超时
bool pumpUntil(const std::function<bool()>& fn, int nMaxMs) {
    QElapsedTimer t;
    t.start();
    while (!fn()) {
        if (t.elapsed() > nMaxMs) return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    return true;
}

// 20261020 ZJH 一个空闲端口（开一下就关；本机测试够用）
quint16 freePort() {
    QTcpServer s;
    REQUIRE(s.listen(QHostAddress::LocalHost, 0));
    return s.serverPort();
}

// 20261020 ZJH 假产线（同 TestCommPluginHost 的 CommLine：起停都成）
struct ShipLine {
    bool bStarted = false;   // 20261020 ZJH 在跑
    bool bStartOk = true;    // 20261020 ZJH 起不起得来（假 = 起的时候报错：产线出错 → Error 事件）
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

// 20261020 ZJH 一套：汇集器 + 运行时 + 宿主（加载出厂插件）
struct ShipRig {
    quartz::vision::LineResultHub hub;   // 20261020 ZJH 汇集器
    ShipLine                      line;  // 20261020 ZJH 假产线
    LineRuntime                   rt;    // 20261020 ZJH 运行时
    std::unique_ptr<CommPluginHost> pHost;   // 20261020 ZJH 宿主

    ShipRig() {
        rt.setSteps(line.steps());
        rt.setResultHub(&hub);
        pHost = std::make_unique<CommPluginHost>(&rt, &hub);
        pHost->loadAll(shippedDir());
        pHost->setRecipeSource([] { return QVector<CommRecipeEntry>{{1, QStringLiteral("甲 型"), false}, {2, QStringLiteral("b"), false}}; });
        pHost->refreshRecipes();
        REQUIRE(rt.boot(false, nullptr));
    }
    ~ShipRig() { pHost.reset(); }   // 20261020 ZJH 宿主先停全部实例
    // 20261020 ZJH 加一个实例并起（起不来 = 用例失败，原因进消息）
    int add(int nId, const char* szPlugin, quint32 nAccess, const QJsonObject& objParams, const QString& strName = QString()) {
        CommInstanceConfig c;
        c.nId = nId;
        c.strPlugin = QString::fromLatin1(szPlugin);
        c.strName = strName.isEmpty() ? QStringLiteral("%1-%2").arg(c.strPlugin).arg(nId) : strName;
        c.nAccess = nAccess;
        c.objParams = objParams;
        QString strErr;
        REQUIRE_MESSAGE(pHost->addInstance(c, &strErr) == nId, strErr.toStdString());
        REQUIRE_MESSAGE(pHost->startInstance(nId, &strErr), strErr.toStdString());
        return nId;
    }
    // 20261020 ZJH 一个工位交来一条有帧的记录（连续运行中 = 一条结果）
    void feed(bool bOk) {
        quartz::vision::RunRecord r;
        r.strStation = QStringLiteral("甲");
        r.bHasFrame = true;
        r.bOk = bOk;
        hub.onRecord(r);
    }
    // 20261020 ZJH 界面下一条命令并等它完成
    void run(LineCommand eCmd) {
        bool bDone = false;
        rt.submit(eCmd, LineCaller{LineSource::Ui, QStringLiteral("tester")}, quartz::vision::LineArgs{}, [&](const LineResult&) { bDone = true; });
        REQUIRE(pumpUntil([&bDone] { return bDone; }, 5000));
    }
    QString log(int nId) const { return pHost->instanceLog(nId).join(QLatin1Char('\n')); }
};

// 20261020 ZJH 一个对端：按行收（行尾的 CR LF 去掉）
struct Peer {
    QTcpSocket* pSock = nullptr;   // 20261020 ZJH 套接字（自己的或服务端收下的）
    std::unique_ptr<QTcpSocket> pOwn;   // 20261020 ZJH 自己连出去的那个
    QStringList lstLines;          // 20261020 ZJH 收到还没取的行

    // 20261020 ZJH 只发起连接、不等（满员时对端当场关：等不到「连上」这一态）
    void start(quint16 nPort) {
        pOwn = std::make_unique<QTcpSocket>();
        pSock = pOwn.get();
        pSock->connectToHost(QHostAddress::LocalHost, nPort);
    }
    bool connectTo(quint16 nPort) {
        start(nPort);
        return pumpUntil([this] { return pSock->state() == QAbstractSocket::ConnectedState; }, 3000);
    }
    void send(const QByteArray& ba) {
        pSock->write(ba);
        pSock->flush();
    }
    void drain() {
        while (pSock->canReadLine()) {
            QByteArray ba = pSock->readLine();
            while (ba.endsWith('\n') || ba.endsWith('\r')) ba.chop(1);
            lstLines << QString::fromUtf8(ba);
        }
    }
    // 20261020 ZJH 等下一行（超时 = 空、并记一条失败）
    QString next(int nMs = 3000) {
        const bool bGot = pumpUntil([this] { drain(); return !lstLines.isEmpty(); }, nMs);
        return bGot ? lstLines.takeFirst() : QString();
    }
    // 20261020 ZJH 等到一行以 strPrefix 开头（中间别的行丢掉）
    QString waitFor(const QString& strPrefix, int nMs = 3000) {
        QString strHit;
        pumpUntil([&] {
            drain();
            while (!lstLines.isEmpty()) {
                const QString s = lstLines.takeFirst();
                if (s.startsWith(strPrefix)) { strHit = s; return true; }
            }
            return false;
        }, nMs);
        return strHit;
    }
    // 20261020 ZJH 发一行、等一行
    QString ask(const QByteArray& baLine) {
        send(baLine + "\r\n");
        return next();
    }
    bool disconnected(int nMs = 3000) {
        return pumpUntil([this] { return pSock->state() == QAbstractSocket::UnconnectedState; }, nMs);
    }
    // 20261020 ZJH 半关：只关发送方向（对端读到 EOF），自己还能收
    void halfClose() {
        pSock->flush();
        ::shutdown(static_cast<SOCKET>(pSock->socketDescriptor()), SD_SEND);
    }
};

// 20261020 ZJH TCP 文本服务端实例的参数
QJsonObject serverParams(quint16 nPort, const QJsonObject& objMore = QJsonObject()) {
    QJsonObject o{{QStringLiteral("mode"), QStringLiteral("server")}, {QStringLiteral("bind"), QStringLiteral("127.0.0.1")}, {QStringLiteral("port"), nPort}};
    for (auto it = objMore.begin(); it != objMore.end(); ++it) o.insert(it.key(), it.value());
    return o;
}

}   // namespace

// ===========================================================================
// 事件记录
// ===========================================================================
TEST_CASE("Q15c-P1 shipped comm plugins: both load from the real plugins folder with name, version and capabilities") {
    ShipRig rig;
    bool bLogger = false, bTcp = false;
    for (const CommPluginRecord& r : rig.pHost->plugins()) {
        const std::string strWhich = r.strFile.toStdString() + " " + r.strReason.toStdString();   // 20261020 ZJH 先拼好：INFO 宏里写 a + b 展开后不成立
        INFO(strWhich);
        CHECK(r.bLoaded);
        if (r.strName == QStringLiteral("eventlogger")) {
            bLogger = true;
            CHECK(r.nCapabilities == kCommAccessMonitor);
            CHECK(r.strVersion == QStringLiteral("1.0.0"));
        }
        if (r.strName == QStringLiteral("tcptext")) {
            bTcp = true;
            CHECK(r.nCapabilities == kCommAccessBoth);
        }
    }
    CHECK(bLogger);
    CHECK(bTcp);
}

TEST_CASE("Q15c-P1 shipped comm plugins: the event logger writes every event to the instance log and a daily file, or only results when asked") {
    ShipRig rig;
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    rig.add(1, "eventlogger", kCommAccessMonitor, QJsonObject{{QStringLiteral("toFile"), true}, {QStringLiteral("dir"), dir.path()}});
    rig.add(2, "eventlogger", kCommAccessMonitor, QJsonObject{{QStringLiteral("events"), QStringLiteral("results")}});
    rig.run(LineCommand::StartContinuous);
    rig.feed(true);
    REQUIRE(pumpUntil([&] { return rig.log(1).contains(QStringLiteral("ResultReady")) && rig.log(2).contains(QStringLiteral("ResultReady")); }, 3000));
    CHECK(rig.log(1).contains(QStringLiteral("StateChanged")));
    CHECK(rig.log(1).contains(QStringLiteral("JobStarted")));
    CHECK_FALSE(rig.log(2).contains(QStringLiteral("StateChanged")));   // 20261020 ZJH 只记结果
    CHECK_FALSE(rig.log(2).contains(QStringLiteral("JobStarted")));
    // 20261020 ZJH 文件：<目录>/<实例名>_年月日.log，一行一个事件。插件先写实例日志、后写文件：等文件里也有了再看
    QString strFile;   // 20261020 ZJH 文件内容（每次重读）
    const auto readLog = [&dir, &strFile] {
        const QStringList lst = QDir(dir.path()).entryList({QStringLiteral("eventlogger-1_*.log")}, QDir::Files);
        if (lst.size() != 1) return false;
        QFile f(dir.filePath(lst.first()));
        if (!f.open(QIODevice::ReadOnly)) return false;
        strFile = QString::fromUtf8(f.readAll());
        return strFile.contains(QStringLiteral("ResultReady {"));
    };
    CHECK(pumpUntil(readLog, 3000));
    CHECK(QDir(dir.path()).entryList({QStringLiteral("eventlogger-1_*.log")}, QDir::Files).size() == 1);   // 20261020 ZJH 当天一个文件
    CHECK(strFile.contains(QStringLiteral("\"judge\":\"OK\"")));
    // 20261020 ZJH 校验：不写文件时目录压灰
    CommInstanceConfig c;
    c.strPlugin = QStringLiteral("eventlogger");
    c.nAccess = kCommAccessMonitor;
    const CommValidation v = rig.pHost->validateInstance(c, nullptr);
    CHECK(v.lstDisabled == QStringList{QStringLiteral("dir")});
}

// ===========================================================================
// TCP 文本：服务端
// ===========================================================================
TEST_CASE("Q15c-P2 shipped comm plugins: tcp text server answers queries, runs actions after ActionDone and pushes results by template") {
    ShipRig rig;
    const quint16 nPort = freePort();
    rig.add(1, "tcptext", kCommAccessBoth, serverParams(nPort, QJsonObject{{QStringLiteral("resultTemplate"), QStringLiteral("R {resultId} {judge} {measId}")}}));
    Peer a;
    REQUIRE(a.connectTo(nPort));
    CHECK(a.ask("PING") == QStringLiteral("OK PING"));
    CHECK(a.ask("help").startsWith(QStringLiteral("OK HELP AUTO")));
    CHECK(a.ask("STATUS").startsWith(QStringLiteral("OK STATUS Ready ")));
    CHECK(a.ask("RECIPES") == QStringLiteral("OK RECIPES 2"));
    CHECK(a.next() == QStringLiteral("RECIPE 1 0 甲 型"));
    CHECK(a.next() == QStringLiteral("RECIPE 2 0 b"));
    CHECK(a.ask("fly away") == QStringLiteral("ERR FLY 0 unknown command"));
    CHECK(a.ask("PREPARE x") == QStringLiteral("ERR PREPARE 0 bad recipe number"));
    CHECK(a.ask("RESULT") == QStringLiteral("ERR RESULT 0 no result"));
    // 20261020 ZJH 动作：等 ActionDone 再回，起作业的带作业号
    CHECK(a.ask("START M-7") == QStringLiteral("OK START 1"));
    rig.feed(false);
    CHECK(a.next() == QStringLiteral("R 1 NG M-7"));   // 20261020 ZJH 结果按模板推
    CHECK(a.ask("RESULT") == QStringLiteral("OK RESULT R 1 NG M-7"));   // 20261020 ZJH 评审 B-I2：应答带 OK RESULT，与推送分得开
    CHECK(a.ask("RESULT 1") == QStringLiteral("OK RESULT R 1 NG M-7"));
    CHECK(a.ask("RESULT 99") == QStringLiteral("ERR RESULT 0 no result"));
    CHECK(a.ask("STATUS").startsWith(QStringLiteral("OK STATUS ContinuousExecution ")));
    CHECK(a.ask("START").startsWith(QStringLiteral("ERR START 0x")));   // 20261020 ZJH 产线拒（已在跑）：码十六进制、原因照宿主原文
    CHECK(a.ask("HALT") == QStringLiteral("OK HALT"));
    // 20261020 ZJH 评审 B-M1：其余命令走一遍——复位、选自动、单次（带作业号、结果按模板推），其余的回 OK 或产线拒（ERR … 0x）
    CHECK(a.ask("RESET") == QStringLiteral("OK RESET"));
    CHECK(a.ask("STATUS").startsWith(QStringLiteral("OK STATUS Ready ")));
    {
        const QString s = a.ask("AUTO");
        CHECK_MESSAGE((s == QStringLiteral("OK AUTO") || s.startsWith(QStringLiteral("ERR AUTO 0x"))), s.toStdString());
    }
    CHECK(a.ask("SINGLE S-1") == QStringLiteral("OK SINGLE 2"));
    rig.feed(true);
    CHECK(a.next() == QStringLiteral("R 2 OK S-1"));
    for (const char* sz : {"STOP", "ABORT", "UNPREPARE", "PREPARE 1"}) {
        const QString strVerb = QString::fromLatin1(sz).section(QLatin1Char(' '), 0, 0);
        const QString s = a.ask(sz);
        INFO(s.toStdString());
        CHECK((s == QStringLiteral("OK ") + strVerb || s.startsWith(QStringLiteral("ERR ") + strVerb + QStringLiteral(" 0x"))));
    }
    // 20261020 ZJH 行结束符：CR、LF 都认；空行不回
    a.send("PING\rPING\n\r\n");
    CHECK(a.next() == QStringLiteral("OK PING"));
    CHECK(a.next() == QStringLiteral("OK PING"));
    // 20261020 ZJH 超长行：回一次错误、丢到下一个行结束，之后照常
    a.send(QByteArray(5000, 'x'));
    CHECK(a.next() == QStringLiteral("ERR - 0 line too long"));
    a.send(QByteArray(3000, 'y') + "\nPING\n");
    CHECK(a.next() == QStringLiteral("OK PING"));
    // 20261020 ZJH 评审 A-M4 / B-I1：带行结束的超长行（分两次 recv 到齐）也拒，不当命令
    a.send(QByteArray(5000, 'z') + "\r\n");
    CHECK(a.next() == QStringLiteral("ERR - 0 line too long"));
    CHECK(a.ask("PING") == QStringLiteral("OK PING"));
    CHECK(rig.log(1).contains(QStringLiteral("连上")));
}

TEST_CASE("Q15c-P2 shipped comm plugins: a monitor tcp instance refuses actions, pushes state lines and turns away clients beyond the limit") {
    ShipRig rig;
    const quint16 nPort = freePort();
    rig.add(1, "tcptext", kCommAccessMonitor,
            serverParams(nPort, QJsonObject{{QStringLiteral("stateTemplate"), QStringLiteral("S {to}")}, {QStringLiteral("maxClients"), 1}}));
    Peer a;
    REQUIRE(a.connectTo(nPort));
    CHECK(a.ask("STOP") == QStringLiteral("ERR STOP 1 monitor only"));
    CHECK(a.ask("PING") == QStringLiteral("OK PING"));
    rig.run(LineCommand::StartContinuous);
    CHECK(a.waitFor(QStringLiteral("S ")) == QStringLiteral("S ContinuousExecution"));
    // 20261020 ZJH 满员：第二个回一行错误就被关
    Peer b;
    b.start(nPort);   // 20261020 ZJH 插件收下、回一行、马上关：读缓冲里的那一行断开后照样读得到
    CHECK(b.next() == QStringLiteral("ERR - 0 too many clients"));
    CHECK(b.disconnected());
    CHECK(a.ask("PING") == QStringLiteral("OK PING"));   // 20261020 ZJH 原来的不受影响
    // 20261020 ZJH 停实例：连接被关
    rig.pHost->stopInstance(1);
    CHECK(a.disconnected());
}

// 20261029 ZJH 审核 A4-6：满员拒绝原来每拒一个记一条 Warn（连接洪泛时每秒上千行）。照 REST（评审 A-I2）：10 s 汇总一条
TEST_CASE("审核 A4-6 TCP 文本：满员拒绝的日志 10 s 汇总一条，不是每拒一个记一条") {
    ShipRig rig;                              // 20261029 ZJH 真宿主 + 出厂 DLL
    const quint16 nPort = freePort();         // 20261029 ZJH 空闲端口
    rig.add(1, "tcptext", kCommAccessMonitor, serverParams(nPort, QJsonObject{{QStringLiteral("maxClients"), 1}}));
    Peer a;                                   // 20261029 ZJH 占住唯一名额的那个（刚说过话：不会被当空闲踢）
    REQUIRE(a.connectTo(nPort));
    CHECK(a.ask("PING") == QStringLiteral("OK PING"));
    Peer b, c, d;                             // 20261029 ZJH 接连来的三个，都该被拒
    for (Peer* p : {&b, &c, &d}) {
        p->start(nPort);
        CHECK(p->next() == QStringLiteral("ERR - 0 too many clients"));   // 20261029 ZJH 照旧回一行再关
    }
    // 20261029 ZJH 等日志到宿主那边，再多转一会儿（让每拒一条的旧写法把三条都记上）
    REQUIRE(pumpUntil([&rig] { return rig.log(1).contains(QStringLiteral("连接满了")); }, 3000));
    pumpUntil([] { return false; }, 300);
    const int nLines = static_cast<int>(rig.log(1).count(QStringLiteral("连接满了")));   // 20261029 ZJH 满员日志的条数
    CHECK(nLines == 1);                       // 20261029 ZJH 修复前：3 条（每拒一个一条）
    CHECK(a.ask("PING") == QStringLiteral("OK PING"));   // 20261029 ZJH 原来那个不受影响
    rig.pHost->stopInstance(1);
}

// 20261029 ZJH 审核 A4-6：没有空闲踢除时，几个只连不发的客户端就能长期占满名额，真 PLC 再连只收到 ERR。
// 照 REST 的 evictIdle：满员时踢最久没说话的空闲连接——但 5 s 内说过话的不踢（TCP 文本是长连接，正在对话的不能被一个新来的顶掉，
// 上面那条「刚说过话的照样占着名额」就是钉这一点的）
TEST_CASE("审核 A4-6 TCP 文本：满员时踢掉久不说话的空闲连接，给新来的腾名额") {
    ShipRig rig;                              // 20261029 ZJH 真宿主 + 出厂 DLL
    const quint16 nPort = freePort();         // 20261029 ZJH 空闲端口
    rig.add(1, "tcptext", kCommAccessMonitor, serverParams(nPort, QJsonObject{{QStringLiteral("maxClients"), 1}}));
    Peer a;                                   // 20261029 ZJH 连上之后不再说话的那个
    REQUIRE(a.connectTo(nPort));
    CHECK(a.ask("PING") == QStringLiteral("OK PING"));
    pumpUntil([] { return false; }, 5600);    // 20261029 ZJH 一句话都不说，过了 5 s 的「刚说过话」保护
    Peer b;                                   // 20261029 ZJH 新来的（PLC 重启后重连）
    REQUIRE(b.connectTo(nPort));              // 20261029 ZJH 修复前：插件收下就回一行 ERR 再关，「连上」这一态都等不到
    const QString strReply = b.ask("PING");   // 20261029 ZJH 新来的问一句
    CHECK_MESSAGE(strReply == QStringLiteral("OK PING"), strReply.toStdString());   // 20261029 ZJH 修复前：ERR - 0 too many clients
    CHECK(a.disconnected());                  // 20261029 ZJH 久不说话的被踢
    rig.pHost->stopInstance(1);
}

TEST_CASE("Q15c-P2 shipped comm plugins: a tcp server cannot start on a taken port, and rebinds at once after a restart with clients connected") {
    ShipRig rig;
    QTcpServer taken;
    REQUIRE(taken.listen(QHostAddress::LocalHost, 0));
    CommInstanceConfig c;
    c.nId = 1;
    c.strPlugin = QStringLiteral("tcptext");
    c.nAccess = kCommAccessBoth;
    c.objParams = serverParams(taken.serverPort());
    QString strErr;
    REQUIRE(rig.pHost->addInstance(c, &strErr) == 1);
    CHECK_FALSE(rig.pHost->startInstance(1, &strErr));
    CHECK(QString(strErr).contains(QStringLiteral("打不开")));
    // 20261020 ZJH 换一个端口起来、连上，再改参数（运行中改 = 停了再起）：端口马上能再绑、能再连
    const quint16 nPort = freePort();
    c.objParams = serverParams(nPort);
    REQUIRE(rig.pHost->updateInstance(c, &strErr));
    REQUIRE_MESSAGE(rig.pHost->startInstance(1, &strErr), strErr.toStdString());
    Peer a;
    REQUIRE(a.connectTo(nPort));
    CHECK(a.ask("PING") == QStringLiteral("OK PING"));
    c.objParams = serverParams(nPort, QJsonObject{{QStringLiteral("terminator"), QStringLiteral("lf")}});
    REQUIRE_MESSAGE(rig.pHost->updateInstance(c, &strErr), strErr.toStdString());   // 20261020 ZJH 照原样再起
    CHECK(a.disconnected());
    Peer b;
    REQUIRE(b.connectTo(nPort));
    b.send("PING\n");
    REQUIRE(pumpUntil([&] { return b.pSock->bytesAvailable() >= 8; }, 3000));
    CHECK(b.pSock->readAll() == QByteArray("OK PING\n"));   // 20261020 ZJH 新的行结束符
}

// ===========================================================================
// TCP 文本：客户端
// ===========================================================================
TEST_CASE("Q15c-P2 shipped comm plugins: a tcp client connects to the peer, answers commands, pushes results and reconnects after a drop") {
    ShipRig rig;
    QTcpServer server;
    REQUIRE(server.listen(QHostAddress::LocalHost, 0));
    rig.add(1, "tcptext", kCommAccessBoth,
            QJsonObject{{QStringLiteral("mode"), QStringLiteral("client")}, {QStringLiteral("host"), QStringLiteral("127.0.0.1")},
                        {QStringLiteral("port"), server.serverPort()}, {QStringLiteral("reconnectSec"), 0.5}, {QStringLiteral("sendErrors"), false}});
    REQUIRE(pumpUntil([&] { return server.hasPendingConnections(); }, 3000));
    Peer p;
    p.pSock = server.nextPendingConnection();
    CHECK(p.ask("PING") == QStringLiteral("OK PING"));
    CHECK(p.ask("START") == QStringLiteral("OK START 1"));
    rig.feed(true);
    CHECK(p.next() == QStringLiteral("RESULT 1 OK "));   // 20261020 ZJH 缺省模板；没有开放结果时 {values} 为空（行尾留一个空格，模板原样）
    // 20261020 ZJH 对端断开：插件按间隔重连
    p.pSock->abort();
    REQUIRE(pumpUntil([&] { return server.hasPendingConnections(); }, 4000));
    Peer q;
    q.pSock = server.nextPendingConnection();
    CHECK(q.ask("PING") == QStringLiteral("OK PING"));
    CHECK(rig.log(1).contains(QStringLiteral("连上")));
}

// ===========================================================================
// 20261020 ZJH Q15c 评审修正补的端到端用例
// ===========================================================================
TEST_CASE("Q15c review shipped comm plugins: action replies go only to the issuing connection, immediate refusals answer at once, and a vanished issuer breaks nothing") {
    ShipRig rig;
    const quint16 nPort = freePort();
    rig.add(1, "tcptext", kCommAccessBoth, serverParams(nPort));
    Peer a, b;
    REQUIRE(a.connectTo(nPort));
    REQUIRE(b.connectTo(nPort));
    // 20261020 ZJH 宿主当场拒（测量号超过 256 字符 → 码 3）：当场回，不等 ActionDone
    const QString strRefused = a.ask("START " + QByteArray(300, 'm'));
    CHECK_MESSAGE(strRefused.startsWith(QStringLiteral("ERR START 3 ")), strRefused.toStdString());
    // 20261020 ZJH 做成了：只回发命令的那个连接；另一个连接的下一行是它自己的应答
    CHECK(a.ask("START") == QStringLiteral("OK START 1"));
    CHECK(b.ask("PING") == QStringLiteral("OK PING"));
    // 20261020 ZJH 发命令的那个马上断了：不回（也回不了）、插件照常
    Peer c;
    REQUIRE(c.connectTo(nPort));
    c.send("HALT\r\n");
    c.pSock->abort();
    pumpUntil([] { return false; }, 300);   // 20261020 ZJH 让 ActionDone 回来（回给已经不在的连接）
    CHECK(b.ask("PING") == QStringLiteral("OK PING"));
    CHECK(rig.pHost->instances().first().eState == CommInstanceState::Running);
}

TEST_CASE("Q15c review shipped comm plugins: line faults push FAULT lines unless sendErrors is off") {
    ShipRig rig;
    const quint16 nPort1 = freePort();
    const quint16 nPort2 = freePort();
    rig.add(1, "tcptext", kCommAccessMonitor, serverParams(nPort1));
    rig.add(2, "tcptext", kCommAccessMonitor, serverParams(nPort2, QJsonObject{{QStringLiteral("sendErrors"), false}}));
    Peer a, b;
    REQUIRE(a.connectTo(nPort1));
    REQUIRE(b.connectTo(nPort2));
    CHECK(a.ask("PING") == QStringLiteral("OK PING"));
    CHECK(b.ask("PING") == QStringLiteral("OK PING"));
    rig.line.bStartOk = false;   // 20261020 ZJH 界面启动起不来 → 产线出错 → Error 事件
    rig.run(LineCommand::StartContinuous);
    const QString strFault = a.waitFor(QStringLiteral("FAULT "));
    CHECK_MESSAGE(strFault.startsWith(QStringLiteral("FAULT 0x")), strFault.toStdString());
    CHECK(strFault.contains(QStringLiteral("camera failed")));
    pumpUntil([] { return false; }, 200);
    CHECK(b.ask("PING") == QStringLiteral("OK PING"));   // 20261020 ZJH 关了推错误：下一行就是自己的应答
}

TEST_CASE("Q15c review shipped comm plugins: a peer that stops reading is cut off after 1 MiB of backlog") {
    ShipRig rig;
    const quint16 nPort = freePort();
    // 20261020 ZJH 每条结果推 4 KB 左右：几百条就能把对端的接收窗口、本机的发送缓冲与 1 MiB 积压都塞满
    rig.add(1, "tcptext", kCommAccessMonitor, serverParams(nPort, QJsonObject{{QStringLiteral("resultTemplate"), QString(4000, QLatin1Char('x')) + QStringLiteral(" {resultId}")}}));
    Peer a;
    REQUIRE(a.connectTo(nPort));
    a.pSock->setSocketOption(QAbstractSocket::ReceiveBufferSizeSocketOption, 4096);   // 20261020 ZJH 对端不收：内核接收窗口压小
    a.pSock->setReadBufferSize(1);                                                     // 20261020 ZJH Qt 也不往上读
    rig.run(LineCommand::StartContinuous);
    bool bCut = false;   // 20261020 ZJH 插件断开了它
    for (int nBatch = 0; nBatch < 150 && !bCut; ++nBatch) {
        for (int k = 0; k < 25; ++k) rig.feed(true);
        pumpUntil([] { return false; }, 20);
        bCut = rig.log(1).contains(QStringLiteral("积压超过 1 MiB"));
    }
    CHECK(bCut);
    a.pSock->setReadBufferSize(0);   // 20261020 ZJH 放开读：Qt 读缓冲满时不读套接字，看不到插件发来的 RST
    CHECK(pumpUntil([&a] { a.pSock->readAll(); return a.pSock->state() == QAbstractSocket::UnconnectedState; }, 8000));
}

TEST_CASE("Q15c review shipped comm plugins: after the peer half-closes it still gets every answer, including the last unterminated line and pending actions") {
    ShipRig rig;
    const quint16 nPort = freePort();
    rig.add(1, "tcptext", kCommAccessBoth, serverParams(nPort));
    Peer a;
    REQUIRE(a.connectTo(nPort));
    a.send("PING\r\nSTATUS");   // 20261020 ZJH 最后一行没有行结束
    a.halfClose();
    CHECK(a.next() == QStringLiteral("OK PING"));
    CHECK(a.next().startsWith(QStringLiteral("OK STATUS Ready ")));
    CHECK(a.disconnected());   // 20261020 ZJH 说完了插件才关
    Peer b;
    REQUIRE(b.connectTo(nPort));
    b.send("START\r\n");
    b.halfClose();
    CHECK(b.next() == QStringLiteral("OK START 1"));   // 20261020 ZJH 在途动作的应答等到了才关（评审 A-I1：原来收到 EOF 当场 RST）
    CHECK(b.disconnected());
    CHECK(rig.log(1).count(QStringLiteral("对端关了")) == 2);   // 20261020 ZJH 半关的不再读：每个连接只记一次（变异 N22：原来会每轮读到 0 再记）
}

TEST_CASE("Q15c review shipped comm plugins: the event logger filters state events, writes no file when off, cleans file names and reports an unwritable folder once") {
    ShipRig rig;
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strDirOff = dir.filePath(QStringLiteral("off"));
    const QString strNotADir = dir.filePath(QStringLiteral("plain.txt"));   // 20261020 ZJH 一个普通文件当目录：建不了、写不进
    {
        QFile f(strNotADir);
        REQUIRE(f.open(QIODevice::WriteOnly));
    }
    rig.add(1, "eventlogger", kCommAccessMonitor,
            QJsonObject{{QStringLiteral("events"), QStringLiteral("state")}, {QStringLiteral("toFile"), true}, {QStringLiteral("dir"), dir.path()}}, QStringLiteral("a/b:c"));
    rig.add(2, "eventlogger", kCommAccessMonitor, QJsonObject{{QStringLiteral("toFile"), false}, {QStringLiteral("dir"), strDirOff}});
    rig.add(3, "eventlogger", kCommAccessMonitor, QJsonObject{{QStringLiteral("toFile"), true}, {QStringLiteral("dir"), strNotADir}});
    rig.run(LineCommand::StartContinuous);
    rig.feed(true);
    rig.feed(false);
    REQUIRE(pumpUntil([&] { return rig.log(2).count(QStringLiteral("ResultReady")) >= 2 && rig.log(3).count(QStringLiteral("ResultReady")) >= 2; }, 3000));
    // 20261020 ZJH 只记状态、配方与错误
    CHECK(rig.log(1).contains(QStringLiteral("StateChanged")));
    CHECK_FALSE(rig.log(1).contains(QStringLiteral("ResultReady")));
    CHECK_FALSE(rig.log(1).contains(QStringLiteral("JobStarted")));
    // 20261020 ZJH 文件名里的非法字符换成下划线
    CHECK(pumpUntil([&] { return QDir(dir.path()).entryList({QStringLiteral("a_b_c_*.log")}, QDir::Files).size() == 1; }, 3000));
    CHECK_FALSE(QFileInfo::exists(strDirOff));   // 20261020 ZJH 不写文件：目录都不建
    CHECK(rig.log(3).count(QStringLiteral("写不进日志文件")) == 1);   // 20261020 ZJH 写不进：只报一次
}

TEST_CASE("Q15c review shipped comm plugins: a tcp client reports a refused connection once and connects by itself when the peer comes up") {
    ShipRig rig;
    const quint16 nPort = freePort();   // 20261020 ZJH 先没人听
    rig.add(1, "tcptext", kCommAccessMonitor,
            QJsonObject{{QStringLiteral("mode"), QStringLiteral("client")}, {QStringLiteral("host"), QStringLiteral("localhost")}, {QStringLiteral("port"), nPort},
                        {QStringLiteral("reconnectSec"), 0.5}});
    REQUIRE(pumpUntil([&] { return rig.log(1).contains(QStringLiteral("连不上")); }, 8000));
    pumpUntil([] { return false; }, 2500);   // 20261020 ZJH 再试几轮
    CHECK(rig.log(1).count(QStringLiteral("连不上")) == 1);   // 20261020 ZJH 只报一次
    QTcpServer server;
    REQUIRE(server.listen(QHostAddress::LocalHost, nPort));
    REQUIRE(pumpUntil([&] { return server.hasPendingConnections(); }, 8000));
    Peer p;
    p.pSock = server.nextPendingConnection();
    CHECK(p.ask("PING") == QStringLiteral("OK PING"));
    CHECK(rig.log(1).contains(QStringLiteral("连上")));
}

TEST_CASE("Q15c review shipped comm plugins: validate through the DLL reports an unreadable config and a client without a host") {
    // 20261020 ZJH 直接调 DLL 的函数表（宿主从不给坏配置：这条分支只能这样走到）
    using VtFn = const QuartzCommVTable* (*)();
    for (const char* sz : {"quartz_comm_tcptext.dll", "quartz_comm_eventlogger.dll"}) {
        INFO(std::string(sz));
        QLibrary lib(shippedDir() + QLatin1Char('/') + QString::fromLatin1(sz));   // 20261020 ZJH 不 unload（同模块多半已被宿主加载）
        REQUIRE(lib.load());
        const auto fn = reinterpret_cast<VtFn>(lib.resolve("quartzCommVTable"));
        REQUIRE(fn);
        const QuartzCommVTable* pVt = fn();
        REQUIRE(pVt->validate);
        char buf[4096] = {};
        REQUIRE(pVt->validate("not json", buf, static_cast<int>(sizeof(buf))) > 0);
        CHECK(QString::fromUtf8(buf).contains(QStringLiteral("配置读不出")));
    }
    QLibrary lib(shippedDir() + QStringLiteral("/quartz_comm_tcptext.dll"));
    REQUIRE(lib.load());
    const QuartzCommVTable* pVt = reinterpret_cast<VtFn>(lib.resolve("quartzCommVTable"))();
    char buf[4096] = {};
    REQUIRE(pVt->validate(R"({"id":1,"name":"x","access":"both","logLevel":"info","params":{"mode":"client","host":""}})", buf, static_cast<int>(sizeof(buf))) > 0);
    CHECK(QString::fromUtf8(buf).contains(QStringLiteral("\"host\":\"error\"")));
}

// 20261020 ZJH 评审 B-I9：脚手架没有自动用例——模板一改、锚点对不上要等下一个人跑才发现
TEST_CASE("Q15c review shipped comm plugins: the scaffold's template anchors exist once and its dry run lists the files, writes nothing and refuses bad names") {
    const QString strRepo = QDir(QString::fromUtf8(QUARTZ_REPO_RECIPES) + QStringLiteral("/..")).absolutePath();   // 20261020 ZJH 仓库根
    QFile fTpl(strRepo + QStringLiteral("/src/12通讯插件/插件/事件记录/EventLogger.cpp"));
    REQUIRE(fTpl.open(QIODevice::ReadOnly));
    const QString strTpl = QString::fromUtf8(fTpl.readAll());
    for (const QString& a : {QStringLiteral("constexpr const char* kName = \"eventlogger\";"), QStringLiteral("constexpr const char* kVersion = \"1.0.0\";"),
                             QStringLiteral("\"事件记录（示例）：每个事件写进实例日志，可选按日写文件\""), QStringLiteral("return QUARTZ_COMM_ACCESS_MONITOR; }")}) {
        INFO(a.toStdString());
        CHECK(strTpl.count(a) == 1);   // 20261020 ZJH 脚手架的 Replace-Once 锚点
    }
    CHECK(strTpl.contains(QStringLiteral("LoggerInst")));
    QFile fRoot(strRepo + QStringLiteral("/CMakeLists.txt"));
    REQUIRE(fRoot.open(QIODevice::ReadOnly));
    int nAnchor = 0;   // 20261020 ZJH 根 CMake 里以 TCP文本那一行开头的行数
    for (const QString& l : QString::fromUtf8(fRoot.readAll()).split(QLatin1Char('\n'))) {
        if (l.trimmed().startsWith(QStringLiteral("add_subdirectory(src/12通讯插件/插件/TCP文本)"))) ++nAnchor;
    }
    CHECK(nAnchor == 1);
    // 20261020 ZJH 跑脚手架（DryRun）：退出码、列出的文件、什么都没写；坏名字拒
    const auto runScaffold = [&strRepo](const QStringList& lstArgs, QString* pOut) {
        QProcess proc;
        proc.setWorkingDirectory(strRepo);
        proc.setProcessChannelMode(QProcess::MergedChannels);
        proc.start(QStringLiteral("powershell"), QStringList{QStringLiteral("-NoProfile"), QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"), QStringLiteral("-File"),
                                                            strRepo + QStringLiteral("/scripts/new_comm_plugin.ps1")} + lstArgs);
        if (!proc.waitForFinished(60000)) return -1;
        if (pOut) *pOut = QString::fromLocal8Bit(proc.readAll());
        return proc.exitCode();
    };
    QString strOut;
    const int rc = runScaffold({QStringLiteral("-Name"), QStringLiteral("GateProbe"), QStringLiteral("-Display"), QStringLiteral("GateProbeDir"), QStringLiteral("-Control"),
                                QStringLiteral("-DryRun")}, &strOut);
    CHECK_MESSAGE(rc == 0, strOut.toStdString());
    CHECK(strOut.contains(QStringLiteral("quartz_comm_gateprobe")));
    CHECK(strOut.contains(QStringLiteral("GateProbe.cpp")));
    CHECK(strOut.contains(QStringLiteral("DryRun")));
    CHECK_FALSE(QFileInfo::exists(strRepo + QStringLiteral("/src/12通讯插件/插件/GateProbeDir")));
    CHECK(runScaffold({QStringLiteral("-Name"), QStringLiteral("GateProbe"), QStringLiteral("-Display"), QStringLiteral("GateProbeDir"), QStringLiteral("-PluginName"),
                       QStringLiteral("tcptext"), QStringLiteral("-DryRun")}, nullptr) != 0);   // 20261020 ZJH 出厂插件的名字
    CHECK(runScaffold({QStringLiteral("-Name"), QStringLiteral("GateProbe"), QStringLiteral("-Display"), QStringLiteral("Gate Dir"), QStringLiteral("-DryRun")}, nullptr) != 0);   // 20261020 ZJH 目录带空格
    CHECK(runScaffold({QStringLiteral("-Name"), QStringLiteral("gateProbe"), QStringLiteral("-Display"), QStringLiteral("GateProbeDir"), QStringLiteral("-DryRun")}, nullptr) != 0);   // 20261020 ZJH 不是 PascalCase
}
