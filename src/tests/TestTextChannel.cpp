// 20261012 ZJH Q9a-T3 文本通道（设计 §1.5、裁定 Q9a-R4 / R8）：真 TCP 回环，对端是假机械手（FakeRobot）。
// 判据看对端**收到了什么**（原始字节、几行、几次连接），不是只看本端拿到的应答——「不重发」「丢旧」「结束符」只有对端看得见
#include <doctest/doctest.h>

#include "CommConfig.h"
#include "CommDryRun.h"
#include "CommPool.h"
#include "FakeRobot.h"
#include "TcpClientTransport.h"
#include "TcpServerTransport.h"
#include "TextChannel.h"
#include "TrialCommAdapter.h"

#include <QElapsedTimer>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>          // 20261012 ZJH Q9a 评审 A-T2：慢传输记下写出去的
#include <QMutexLocker>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>

#include <atomic>
#include <functional>
#include <thread>

using namespace quartz;
using namespace quartz::comm;
using quartz::test::AsmScriptLine;
using quartz::test::FakeRobot;

namespace {

// 20261012 ZJH 轮询等条件成立（通道与假机械手都在自己的线程上跑，用例线程不需要事件循环）
bool waitUntil(const std::function<bool()>& fn, int nMaxMs = 3000) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMaxMs) {
        if (fn()) return true;
        QThread::msleep(5);
    }
    return fn();   // 20261012 ZJH 到点再看一眼
}

// 20261012 ZJH 客户端传输工厂：连本机某端口
TextChannel::TransportFactory clientTo(quint16 nPort) {
    return [nPort] { return std::make_unique<TcpClientTransport>(QStringLiteral("127.0.0.1"), nPort, 500); };
}

// 20261012 ZJH 用例用的选项：重连固定 100 ms（不等退避表的 1 s 起步）
TextChannelOptions fastOpts(TextTerminator e = TextTerminator::CrLf) {
    TextChannelOptions o;
    o.eTerminator = e;
    o.nConnectTimeoutMs = 500;
    o.nReconnectIntervalMs = 100;
    return o;
}

// 20261012 ZJH 问 OS 要一个此刻空闲的端口（服务端用例：传输在通道线程上现造，拿不到它的 boundPort）
quint16 freePort() {
    QTcpServer server;   // 20261012 ZJH 临时听一下拿端口
    if (!server.listen(QHostAddress::LocalHost, 0)) return 0;
    const quint16 nPort = server.serverPort();   // 20261012 ZJH 记下再关掉
    server.close();
    return nPort;        // 20261012 ZJH 交回
}

// 20261012 ZJH 假机械手的缺省应答：PING → PONG，SLOW → 300 ms 后 LATE
QVector<AsmScriptLine> pingPong(const QByteArray& line) {
    if (line == "PING") return {{0, QByteArrayLiteral("PONG")}};
    if (line == "SLOW") return {{300, QByteArrayLiteral("LATE")}};
    return {};
}

// 20261012 ZJH 起一台假机械手 + 连上它的客户端文本通道（两边都确认连上）
struct Loop {
    FakeRobot   robot;
    std::unique_ptr<TextChannel> pCh;
    QString     strErr;

    explicit Loop(TextChannelOptions o = fastOpts()) {
        REQUIRE_MESSAGE(robot.listen(&strErr), strErr.toStdString());
        robot.setResponder(pingPong);
        pCh = std::make_unique<TextChannel>(QStringLiteral("arm1"), clientTo(robot.port()), o);
        REQUIRE_MESSAGE(pCh->start(&strErr), strErr.toStdString());
        REQUIRE(waitUntil([this] { return pCh->state() == LinkState::Connected && robot.connected(); }));
    }
};

}   // namespace

TEST_CASE("Q9a-T3 text channel: request sends one CRLF line and returns the next line; lines that arrived before the request are discarded, not taken as its reply") {
    Loop l;
    l.robot.push(0, QByteArrayLiteral("STALE 1"));   // 20261012 ZJH 先到一行陈旧的
    REQUIRE(waitUntil([&] { return l.pCh->queuedLines() == 1; }));
    QByteArray reply;
    bool bTimeout = true;
    REQUIRE_MESSAGE(l.pCh->request(QByteArrayLiteral("PING"), &reply, 1000, &l.strErr, &bTimeout), l.strErr.toStdString());
    CHECK(reply == QByteArrayLiteral("PONG"));
    CHECK_FALSE(bTimeout);
    CHECK(l.robot.rawReceived() == QByteArrayLiteral("PING\r\n"));   // 20261012 ZJH 对端只收到这一行，带 CRLF
    CHECK(l.pCh->queuedLines() == 0);
}

TEST_CASE("Q9a-T3 text channel: a timed-out request is not resent, the link stays up, and the late reply is dropped before the next request") {
    Loop l;
    QByteArray reply;
    bool bTimeout = false;
    CHECK_FALSE(l.pCh->request(QByteArrayLiteral("SLOW"), &reply, 100, &l.strErr, &bTimeout));
    CHECK(bTimeout);
    CHECK(l.strErr.contains(QStringLiteral("等应答超时")));
    CHECK_FALSE(l.strErr.contains(QStringLiteral("不重发")));   // 20261012 ZJH Q9a 评审 B-M6：「不重发」由上层（机械手驱动）说一次
    REQUIRE(waitUntil([&] { return l.pCh->queuedLines() == 1; }));   // 20261012 ZJH 迟到的 LATE 躺在队列里
    CHECK(l.pCh->state() == LinkState::Connected);                   // 20261012 ZJH 超时不断链
    REQUIRE(l.pCh->request(QByteArrayLiteral("PING"), &reply, 1000, &l.strErr, &bTimeout));
    CHECK(reply == QByteArrayLiteral("PONG"));                       // 20261012 ZJH 不是 LATE
    CHECK(l.robot.countReceived(QByteArrayLiteral("SLOW")) == 1);    // 20261012 ZJH 没重发
    CHECK(l.robot.connections() == 1);                               // 20261012 ZJH 没重连
}

TEST_CASE("Q9a-T3 text channel: unsolicited lines queue in arrival order; with nobody taking them the queue keeps the newest nQueueMax and counts the dropped") {
    TextChannelOptions o = fastOpts();
    o.nQueueMax = 16;   // 20261012 ZJH 下限
    Loop l(o);
    for (int i = 1; i <= 20; ++i) l.robot.push(0, QByteArrayLiteral("REQ ") + QByteArray::number(i));
    REQUIRE(waitUntil([&] { return l.pCh->queuedLines() == 16 && l.pCh->droppedLines() == 4; }));
    QByteArray line;
    REQUIRE(l.pCh->takeLine(&line, 0));
    CHECK(line == QByteArrayLiteral("REQ 5"));   // 20261012 ZJH 最旧的四行被丢
    REQUIRE(l.pCh->takeLine(&line, 0));
    CHECK(line == QByteArrayLiteral("REQ 6"));
    l.pCh->discardLines();
    QElapsedTimer t;
    t.start();
    CHECK_FALSE(l.pCh->takeLine(&line, 100));   // 20261012 ZJH 空了：等满时限返回假
    CHECK(t.elapsed() >= 90);
}

TEST_CASE("Q9a-T3 text channel: half lines are joined across reads and empty lines skipped; CR splits on CR and sends CR; LF sends LF and strips a trailing CR") {
    {
        Loop l;   // 20261012 ZJH CRLF：半行分两次到
        l.robot.pushRaw(0, QByteArrayLiteral("PA"));
        l.robot.pushRaw(150, QByteArrayLiteral("RT 1\r\n\r\nNEXT\r\n"));
        // 20261012 ZJH Q9a 评审 B-T7：空行后面再跟一行——等到它，空行一定处理过（原来睡 50 ms 再看，字节没读到也照样过）
        REQUIRE(waitUntil([&] { return l.pCh->queuedLines() == 2; }));
        QByteArray line;
        REQUIRE(l.pCh->takeLine(&line, 0));
        CHECK(line == QByteArrayLiteral("PART 1"));
        REQUIRE(l.pCh->takeLine(&line, 0));
        CHECK(line == QByteArrayLiteral("NEXT"));   // 20261012 ZJH 空行没进队列
        CHECK(l.pCh->queuedLines() == 0);
    }
    {
        Loop l(fastOpts(TextTerminator::Cr));
        l.robot.pushRaw(0, QByteArrayLiteral("A\rB\r"));
        REQUIRE(waitUntil([&] { return l.pCh->queuedLines() == 2; }));
        QByteArray line;
        REQUIRE(l.pCh->takeLine(&line, 0));
        CHECK(line == QByteArrayLiteral("A"));
        REQUIRE(l.pCh->takeLine(&line, 0));
        CHECK(line == QByteArrayLiteral("B"));
        REQUIRE(l.pCh->sendLine(QByteArrayLiteral("X"), &l.strErr));
        REQUIRE(waitUntil([&] { return l.robot.rawReceived() == QByteArrayLiteral("X\r"); }));
    }
    {
        Loop l(fastOpts(TextTerminator::Lf));
        l.robot.pushRaw(0, QByteArrayLiteral("C\r\nD\n"));
        REQUIRE(waitUntil([&] { return l.pCh->queuedLines() == 2; }));
        QByteArray line;
        REQUIRE(l.pCh->takeLine(&line, 0));
        CHECK(line == QByteArrayLiteral("C"));
        REQUIRE(l.pCh->sendLine(QByteArrayLiteral("Y"), &l.strErr));
        REQUIRE(waitUntil([&] { return l.robot.rawReceived() == QByteArrayLiteral("Y\n"); }));
        // 20261012 ZJH 发字节原样（不加结束符）
        REQUIRE(l.pCh->sendBytes(QByteArrayLiteral("Z"), &l.strErr));
        REQUIRE(waitUntil([&] { return l.robot.rawReceived() == QByteArrayLiteral("Y\nZ"); }));
    }
}

TEST_CASE("Q9a-T3 text channel: a dropped link reconnects by itself; with nobody listening start still succeeds and a request fails fast without a timeout") {
    {
        Loop l;
        l.robot.dropNow();   // 20261012 ZJH 拔网线
        REQUIRE(waitUntil([&] { return l.robot.connections() == 2 && l.pCh->state() == LinkState::Connected && l.robot.connected(); }, 5000));
        QByteArray reply;
        REQUIRE_MESSAGE(l.pCh->request(QByteArrayLiteral("PING"), &reply, 1000, &l.strErr), l.strErr.toStdString());
        CHECK(reply == QByteArrayLiteral("PONG"));
    }
    {
        const quint16 nPort = freePort();   // 20261012 ZJH 没人听的端口
        REQUIRE(nPort != 0);
        TextChannel ch(QStringLiteral("arm2"), clientTo(nPort), fastOpts());
        QString strErr;
        REQUIRE_MESSAGE(ch.start(&strErr), strErr.toStdString());   // 20261012 ZJH 首连不上不算失败
        CHECK(ch.state() != LinkState::Connected);
        QByteArray reply;
        bool bTimeout = true;
        QElapsedTimer t;
        t.start();
        CHECK_FALSE(ch.request(QByteArrayLiteral("PING"), &reply, 1000, &strErr, &bTimeout));
        CHECK_FALSE(bTimeout);                              // 20261012 ZJH 没发出去，不是超时
        CHECK(strErr.contains(QStringLiteral("arm2")));
        CHECK(t.elapsed() < 1500);   // 20261012 ZJH 最坏排在一次连接尝试（500 ms）之后
        ch.stop();
    }
}

TEST_CASE("Q9a-T3 text channel: server mode listens, the newest robot connection replaces the old one, lines flow both ways; a taken port fails start") {
    const quint16 nPort = freePort();
    REQUIRE(nPort != 0);
    TextChannelOptions o = fastOpts();
    o.bServer = true;
    TextChannel ch(QStringLiteral("arm3"), [nPort] { return std::make_unique<TcpServerTransport>(nPort, QStringLiteral("arm3")); }, o);
    QString strErr;
    REQUIRE_MESSAGE(ch.start(&strErr), strErr.toStdString());
    QTcpSocket c1;   // 20261012 ZJH 机械手一号连接（用例线程上同步用）
    c1.connectToHost(QHostAddress::LocalHost, nPort);
    REQUIRE(c1.waitForConnected(2000));
    c1.write("REQ 1\r\n");
    c1.flush();
    QByteArray line;
    REQUIRE(ch.takeLine(&line, 2000));
    CHECK(line == QByteArrayLiteral("REQ 1"));
    CHECK(ch.state() == LinkState::Connected);
    REQUIRE(ch.sendLine(QByteArrayLiteral("ACK 1"), &strErr));
    REQUIRE(c1.waitForReadyRead(2000));
    CHECK(c1.readAll() == QByteArrayLiteral("ACK 1\r\n"));
    QTcpSocket c2;   // 20261012 ZJH 机械手重连（上一条半开）：新踢旧
    c2.connectToHost(QHostAddress::LocalHost, nPort);
    REQUIRE(c2.waitForConnected(2000));
    CHECK(c1.waitForDisconnected(2000));
    c2.write("REQ 2\r\n");
    c2.flush();
    REQUIRE(ch.takeLine(&line, 2000));
    CHECK(line == QByteArrayLiteral("REQ 2"));
    ch.stop();
    // 20261012 ZJH 端口被占：start 失败并说明起不来
    QTcpServer hog;
    REQUIRE(hog.listen(QHostAddress::Any, 0));
    const quint16 nTaken = hog.serverPort();
    TextChannel ch2(QStringLiteral("arm4"), [nTaken] { return std::make_unique<TcpServerTransport>(nTaken, QStringLiteral("arm4")); }, o);
    CHECK_FALSE(ch2.start(&strErr));
    CHECK(strErr.contains(QStringLiteral("arm4")));
    CHECK_FALSE(ch2.isRunning());
}

TEST_CASE("Q9a-T3 text channel: words are refused naming the channel; stop wakes a waiting takeLine at once; the channel restarts after stop") {
    Loop l;
    QVector<quint16> vec;
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(l.pCh->readWords(0, 1, &vec, &l.strErr, &eKind));
    CHECK(l.strErr == TextChannel::wordsRefusedText(QStringLiteral("arm1")));
    CHECK(eKind == CommErrorKind::Encode);
    CHECK_FALSE(l.pCh->writeWords(0, {1}, &l.strErr));
    CHECK(l.strErr.contains(QStringLiteral("arm1")));
    CHECK(l.pCh->maxWordsPerRequest() == 0);
    std::atomic<qint64> nWaitedMs{-1};   // 20261012 ZJH 等行的人等了多久
    std::atomic_bool bGot{true};
    std::thread waiter([&] {
        QElapsedTimer t;
        t.start();
        QByteArray line;
        bGot.store(l.pCh->takeLine(&line, 5000));
        nWaitedMs.store(t.elapsed());
    });
    QThread::msleep(100);
    l.pCh->stop();
    waiter.join();
    CHECK_FALSE(bGot.load());
    CHECK(nWaitedMs.load() < 2000);   // 20261012 ZJH 被叫醒，不是等满 5 s
    CHECK_FALSE(l.pCh->isRunning());
    REQUIRE_MESSAGE(l.pCh->start(&l.strErr), l.strErr.toStdString());   // 20261012 ZJH 停线再启动
    REQUIRE(waitUntil([&] { return l.pCh->state() == LinkState::Connected && l.robot.connections() == 2; }));
    QByteArray reply;
    REQUIRE(l.pCh->request(QByteArrayLiteral("PING"), &reply, 1000, &l.strErr));
    CHECK(reply == QByteArrayLiteral("PONG"));
}

TEST_CASE("Q9a-T3 comm config: protocol text reads CRLF / CR / LF and round-trips; slave, udp / serial transports and unknown terminators are refused by name") {
    auto parse = [](const QByteArray& json, CommConfig* pCfg, QString* pErr) {
        return CommConfig::fromJson(QJsonDocument::fromJson(json).object(), pCfg, pErr);
    };
    CommConfig cfg;
    QString strErr;
    REQUIRE_MESSAGE(parse(R"({"channels":[{"name":"arm1","transport":{"type":"tcpClient","host":"10.0.0.5","port":6000},"protocol":{"type":"text","terminator":"cr"}}]})", &cfg, &strErr),
                    strErr.toStdString());
    REQUIRE(cfg.channels.size() == 1);
    CHECK(cfg.channels[0].strProtocol == QStringLiteral("text"));
    CHECK(cfg.channels[0].eTextTerminator == TextTerminator::Cr);
    CommConfig back;   // 20261012 ZJH 往返
    REQUIRE(CommConfig::fromJson(cfg.toJson(), &back, &strErr));
    CHECK(back.channels[0].eTextTerminator == TextTerminator::Cr);
    CHECK(cfg.toJson().value(QStringLiteral("channels")).toArray()[0].toObject().value(QStringLiteral("protocol")).toObject().value(QStringLiteral("terminator")).toString() == QStringLiteral("CR"));
    REQUIRE(parse(R"({"channels":[{"name":"arm1","transport":{"type":"tcpServer","port":6001},"protocol":{"type":"text"}}]})", &cfg, &strErr));
    CHECK(cfg.channels[0].eTextTerminator == TextTerminator::CrLf);   // 20261012 ZJH 缺省
    CHECK(textOptionsOf(cfg.channels[0]).bServer);                     // 20261012 ZJH tcpServer = 机械手连进来
    REQUIRE(parse(R"({"channels":[{"name":"arm1","transport":{"type":"tcpClient","host":"h","port":1},"protocol":{"type":"text","terminator":"LF"}}]})", &cfg, &strErr));
    CHECK(textOptionsOf(cfg.channels[0]).eTerminator == TextTerminator::Lf);
    CHECK_FALSE(textOptionsOf(cfg.channels[0]).bServer);
    CHECK_FALSE(parse(R"({"channels":[{"name":"arm1","transport":{"type":"udp","host":"h","port":1},"protocol":{"type":"text"}}]})", &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("arm1")));
    CHECK(strErr.contains(QStringLiteral("udp")));
    CHECK_FALSE(parse(R"({"channels":[{"name":"arm1","transport":{"type":"tcpClient","host":"h","port":1},"protocol":{"type":"text","terminator":"ETX"}}]})", &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("ETX")));
    CHECK_FALSE(parse(R"({"channels":[{"name":"arm1","kind":"slave","transport":{"type":"tcpServer","port":1},"protocol":{"type":"text"}}]})", &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("从站")));
}

TEST_CASE("Q9a-T3 comm pool: builds, starts, stops and restarts a text channel; textChannel() refuses other kinds; dry run refuses words and sends raw; trials never connect to the robot") {
    FakeRobot robot;
    QString strErr;
    REQUIRE(robot.listen(&strErr));
    robot.setResponder(pingPong);
    const quint16 nDead = freePort();   // 20261012 ZJH Modbus 主站连一个没人的口（首连失败不算失败）
    const QJsonObject comm = QJsonDocument::fromJson(QStringLiteral(R"({"channels":[
        {"name":"arm1","transport":{"type":"tcpClient","host":"127.0.0.1","port":%1,"connectTimeoutMs":500},"protocol":{"type":"text"},"reconnectIntervalMs":100},
        {"name":"plc1","transport":{"type":"tcpClient","host":"127.0.0.1","port":%2,"connectTimeoutMs":100},"protocol":{"type":"modbusTcp"}}]})")
                                                             .arg(robot.port())
                                                             .arg(nDead)
                                                             .toUtf8())
                                  .object();
    CommConfig cfg;
    REQUIRE_MESSAGE(CommConfig::fromJson(comm, &cfg, &strErr), strErr.toStdString());
    CommPool pool;
    REQUIRE_MESSAGE(pool.build(cfg, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(pool.startAll(&strErr), strErr.toStdString());
    TextChannel* pArm = pool.textChannel(QStringLiteral("arm1"), &strErr);
    REQUIRE(pArm != nullptr);
    REQUIRE(waitUntil([&] { return pArm->state() == LinkState::Connected && robot.connected(); }));
    QByteArray reply;
    REQUIRE_MESSAGE(pArm->request(QByteArrayLiteral("PING"), &reply, 1000, &strErr), strErr.toStdString());
    CHECK(reply == QByteArrayLiteral("PONG"));
    CHECK(pool.textChannel(QStringLiteral("plc1"), &strErr) == nullptr);
    CHECK(strErr.contains(QStringLiteral("不是文本通道")));
    CHECK(pool.textChannel(QStringLiteral("nope"), &strErr) == nullptr);
    CHECK(strErr.contains(QStringLiteral("arm1")));   // 20261012 ZJH 查不到时列出有哪些
    REQUIRE(pool.sendBytes(QStringLiteral("arm1"), QByteArrayLiteral("RAW\r\n"), &strErr));
    REQUIRE(waitUntil([&] { return robot.countReceived(QByteArrayLiteral("RAW")) == 1; }));
    QString strWordsErr;
    CHECK_FALSE(pool.writeWords(QStringLiteral("arm1"), 0, {1}, &strWordsErr));
    pool.stopAll();
    CHECK_FALSE(pArm->isRunning());
    REQUIRE(pool.startAll(&strErr));   // 20261012 ZJH 停线再启动：通道对象不换
    REQUIRE(waitUntil([&] { return pArm->state() == LinkState::Connected && robot.connections() == 2; }));
    pool.stopAll();
    // 20261012 ZJH 试跑校验件：与通道同一句、原样发、不真连
    CommDryRun dry;
    dry.build(cfg);
    QString strDryErr;
    CHECK_FALSE(dry.checkWrite(QStringLiteral("arm1"), 0, {1}, &strDryErr));
    CHECK(strDryErr == strWordsErr);
    CHECK_FALSE(dry.checkRead(QStringLiteral("arm1"), 0, 1, &strDryErr));
    CHECK(strDryErr == strWordsErr);
    QByteArray wire;
    REQUIRE(dry.checkSend(QStringLiteral("arm1"), QByteArrayLiteral("MOVE 1"), &wire, &strDryErr));
    CHECK(wire == QByteArrayLiteral("MOVE 1"));
    QString strWhy;
    CHECK_FALSE(dry.liveCapable(QStringLiteral("arm1"), &strWhy));
    CHECK(strWhy.contains(QStringLiteral("机械手")));
    CHECK(dry.liveCapable(QStringLiteral("plc1"), &strWhy));
    // 20261012 ZJH 试跑自有池只收 plc1，不收 arm1
    const std::shared_ptr<CommPool> pTrial = app::openTrialLivePool(comm, &strErr);
    REQUIRE_MESSAGE(pTrial != nullptr, strErr.toStdString());
    CHECK(pTrial->channelNames() == QStringList{QStringLiteral("plc1")});
    pTrial->stopAll();
}

// ============================================================================
// 20261012 ZJH Q9a 整分支评审修正（第 1 批）：发完就断的行、换连接的半行、等应答时停了、弃置的一笔不发
// ============================================================================

namespace {

// 20261012 ZJH Q9a 评审 A-T2：第一次写要 1.5 s 的传输（通道线程卡在写上），记下写出去的每一段；从不来数据
class SlowTransport final : public ITransport {
public:
    SlowTransport(std::shared_ptr<QList<QByteArray>> pLog, std::shared_ptr<QMutex> pMtx) : m_pLog(std::move(pLog)), m_pMtx(std::move(pMtx)) {}
    bool open(QString*) override {
        m_bOpen = true;   // 20261012 ZJH 一连就通
        return true;
    }
    void close() override { m_bOpen = false; }
    bool isOpen() const override { return m_bOpen; }
    LinkState state() const override { return m_bOpen ? LinkState::Connected : LinkState::Offline; }
    bool writeAll(const QByteArray& data, int, QString*) override {
        if (m_nWrites++ == 0) QThread::msleep(1500);   // 20261012 ZJH 第一笔写得很慢
        QMutexLocker lk(m_pMtx.get());
        m_pLog->append(data);                          // 20261012 ZJH 记下写出去的
        return true;
    }
    bool readAvailable(QByteArray*, int, QString* pErr) override {
        if (pErr) *pErr = QStringLiteral("no data");   // 20261012 ZJH 从不来数据
        return false;
    }

private:
    std::shared_ptr<QList<QByteArray>> m_pLog;   // 20261012 ZJH 写出去的（用例读）
    std::shared_ptr<QMutex>            m_pMtx;   // 20261012 ZJH 护 m_pLog
    bool                               m_bOpen = false;   // 20261012 ZJH 开着
    int                                m_nWrites = 0;     // 20261012 ZJH 写了几笔（只在通道线程上碰）
};

}   // namespace

TEST_CASE("Q9a review A-I3 text channel: a line the robot sends right before closing the socket is still taken (client), and the channel reconnects") {
    Loop l;
    for (int i = 1; i <= 3; ++i) {   // 20261012 ZJH 多来几回：断开可能落在同一拍里，也可能落在两拍之间
        INFO("第 ", i, " 回");
        const QByteArray what = QByteArrayLiteral("ERR E-STOP ") + QByteArray::number(i);   // 20261012 ZJH 这一回的最后一行
        l.robot.pushAndClose(what);
        QByteArray line;
        REQUIRE(l.pCh->takeLine(&line, 2000));
        CHECK(line == what);
        REQUIRE(waitUntil([&] { return l.robot.connections() == i + 1 && l.robot.connected() && l.pCh->state() == LinkState::Connected; }, 5000));
    }
}

TEST_CASE("Q9a review A-M3 text channel server: a new connection does not inherit the old one's half line; a line sent right before the old connection closed is still taken") {
    const quint16 nPort = freePort();
    REQUIRE(nPort != 0);
    TextChannelOptions o = fastOpts();
    o.bServer = true;
    TextChannel ch(QStringLiteral("arm5"), [nPort] { return std::make_unique<TcpServerTransport>(nPort, QStringLiteral("arm5")); }, o);
    QString strErr;
    REQUIRE_MESSAGE(ch.start(&strErr), strErr.toStdString());
    QTcpSocket c1;   // 20261012 ZJH 旧连接：发了半行就不发了（机器人程序崩在发送中途）
    c1.connectToHost(QHostAddress::LocalHost, nPort);
    REQUIRE(c1.waitForConnected(2000));
    c1.write("RE");
    c1.flush();
    REQUIRE(waitUntil([&] { return ch.state() == LinkState::Connected; }));
    QThread::msleep(150);   // 20261012 ZJH 让通道把半行收进去
    QTcpSocket c2;          // 20261012 ZJH 机器人重连：新踢旧
    c2.connectToHost(QHostAddress::LocalHost, nPort);
    REQUIRE(c2.waitForConnected(2000));
    CHECK(c1.waitForDisconnected(2000));
    c2.write("REQ 1\r\n");
    c2.flush();
    QByteArray line;
    REQUIRE(ch.takeLine(&line, 2000));
    CHECK(line == QByteArrayLiteral("REQ 1"));   // 20261012 ZJH 原来拼成「REREQ 1」
    // 20261012 ZJH 这一条发完一行马上关、紧接着来新连接：那一行照收（原来旧连接断了就不读，新连接一来连缓冲一起丢）
    c2.write("REQ 2\r\n");
    c2.flush();
    c2.waitForBytesWritten(1000);
    c2.disconnectFromHost();
    if (c2.state() != QAbstractSocket::UnconnectedState) c2.waitForDisconnected(2000);
    QTcpSocket c3;
    c3.connectToHost(QHostAddress::LocalHost, nPort);
    REQUIRE(c3.waitForConnected(2000));
    REQUIRE(ch.takeLine(&line, 2000));
    CHECK(line == QByteArrayLiteral("REQ 2"));
    ch.stop();
}

TEST_CASE("Q9a review B-A7 text channel: stopping the channel while a request waits for its reply is reported as stopped, not as a timeout") {
    Loop l;
    l.robot.setSilent(true);   // 20261012 ZJH 收下不回
    std::thread th([&l] {
        QThread::msleep(150);
        l.pCh->stop();          // 20261012 ZJH 等应答时停通道
    });
    QByteArray reply;
    bool bTimeout = true;
    QString strErr;
    QElapsedTimer t;
    t.start();
    CHECK_FALSE(l.pCh->request(QByteArrayLiteral("PING"), &reply, 2000, &strErr, &bTimeout));
    th.join();
    CHECK_FALSE(bTimeout);
    CHECK(strErr.contains(QStringLiteral("停了")));
    CHECK(strErr.contains(QStringLiteral("已经发出")));
    CHECK(t.elapsed() < 1500);   // 20261012 ZJH 被叫醒，不是等满 2 s
}

TEST_CASE("Q9a review A-T2 text channel: a line the channel thread never got to before the caller gave up is abandoned and never written (CAS)") {
    auto pLog = std::make_shared<QList<QByteArray>>();   // 20261012 ZJH 慢传输写出去的
    auto pMtx = std::make_shared<QMutex>();
    TextChannel ch(QStringLiteral("slow"), [pLog, pMtx] { return std::make_unique<SlowTransport>(pLog, pMtx); }, fastOpts());
    QString strErr;
    REQUIRE_MESSAGE(ch.start(&strErr), strErr.toStdString());
    std::atomic_bool bFirst{false};   // 20261012 ZJH 第一笔的结论
    std::thread th([&ch, &bFirst] {
        QString strE;
        bFirst.store(ch.sendLine(QByteArrayLiteral("FIRST"), &strE));   // 20261012 ZJH 通道线程卡在这一笔的写上 1.5 s
    });
    QThread::msleep(100);
    QByteArray reply;
    bool bTimeout = true;
    CHECK_FALSE(ch.request(QByteArrayLiteral("SECOND"), &reply, 500, &strErr, &bTimeout));   // 20261012 ZJH 等 1.25 s 没轮到：弃置
    th.join();
    CHECK(bFirst.load());   // 20261012 ZJH 第一笔抢到了「在做」：调用方等到了真结论
    CHECK_FALSE(bTimeout);
    INFO("原因：", strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("没发出去")));
    QThread::msleep(100);   // 20261012 ZJH 通道线程轮到弃置的那一件：不做
    {
        QMutexLocker lk(pMtx.get());
        CHECK(*pLog == QList<QByteArray>{QByteArrayLiteral("FIRST\r\n")});   // 20261012 ZJH SECOND 一个字节都没写
    }
    ch.stop();
}
