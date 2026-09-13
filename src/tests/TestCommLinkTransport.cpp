// 20260913 ZJH HC6-T8：把 04通信 的 TCP 传输接到主从会话上。
//
// 这是整条主从链路上**唯一必须用真 socket 测**的一块——它存在的全部意义就是「接真 socket」，
// 用替身测等于什么都没测。其余每一块都走注入的替身（不占端口、不靠时序、不会偶发红灯）。
//
// 五条判据里压舱的是 ③：`comm::ITransport` 对「这一拍没数据」与「断了」都返回 false
// （它的调用方是请求-应答式的通道，超时本来就是失败），而会话是轮询式的、绝大多数拍本来
// 就没数据。照搬 false 的话，会话每一拍都以为断线、每一拍都重连——链路看着永远连不上。
#include <doctest/doctest.h>
#include "CommLinkTransport.h"
#include "LinkFrame.h"
#include "LinkMessage.h"
#include <vector>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>

using namespace quartz;
using namespace quartz::link;

namespace {

// 20260913 ZJH 本机回环的对端。端口取 0 让系统分配——写死端口的用例会在开发机上
// 与别的进程撞车，而那种红灯看上去像代码坏了
struct LoopbackPeer {
    QTcpServer server;
    QTcpSocket* pPeer = nullptr;

    quint16 listen() {
        REQUIRE(server.listen(QHostAddress::LocalHost, 0));
        return server.serverPort();
    }
    bool accept(int nMs = 2000) {
        if (!server.waitForNewConnection(nMs)) return false;
        pPeer = server.nextPendingConnection();
        return pPeer != nullptr;
    }
    QByteArray readAll(int nMs = 1000) {
        QByteArray got;
        if (pPeer->bytesAvailable() > 0) got += pPeer->readAll();
        if (got.isEmpty() && pPeer->waitForReadyRead(nMs)) got += pPeer->readAll();
        return got;
    }
};

}

TEST_CASE("链路传输 ①: 连上并把字节原样送到对端") {
    LoopbackPeer peer;
    const quint16 nPort = peer.listen();
    auto pT = app::makeTcpLinkTransport(QStringLiteral("127.0.0.1"), nPort, 2000);
    QString strErr;
    REQUIRE_MESSAGE(pT->open(&strErr), strErr.toStdString());
    REQUIRE(peer.accept());
    CHECK(pT->isOpen());

    LinkFrame f;
    f.type = LinkMsgType::Heartbeat;
    f.nSeq = 7;
    f.payload = QByteArrayLiteral("{}");
    const QByteArray wire = encodeFrame(f);
    REQUIRE_MESSAGE(pT->writeAll(wire, &strErr), strErr.toStdString());
    CHECK(peer.readAll() == wire);
}

TEST_CASE("链路传输 ②: 对端发来的字节拆得出完整帧") {
    LoopbackPeer peer;
    const quint16 nPort = peer.listen();
    auto pT = app::makeTcpLinkTransport(QStringLiteral("127.0.0.1"), nPort, 2000);
    QString strErr;
    REQUIRE(pT->open(&strErr));
    REQUIRE(peer.accept());

    LinkFrame f;
    f.type = LinkMsgType::Ack;
    f.nSeq = 3;
    f.payload = QByteArrayLiteral("{\"ackSeq\":1,\"ok\":true}");
    peer.pPeer->write(encodeFrame(f));
    REQUIRE(peer.pPeer->waitForBytesWritten(1000));

    // 20260913 ZJH 会话那一层就是这么用的：反复 readAvailable 往同一个缓冲里追加，再交给拆帧器
    FrameParser parser;
    QByteArray buf;
    LinkFrame got;
    bool bGot = false;
    for (int i = 0; i < 100 && !bGot; ++i) {
        buf.clear();
        REQUIRE(pT->readAvailable(&buf, &strErr));
        if (!buf.isEmpty()) parser.append(buf);
        bGot = parser.next(&got);
        if (!bGot) QThread::msleep(10);
    }
    REQUIRE(bGot);
    CHECK(got.type == LinkMsgType::Ack);
    CHECK(got.nSeq == 3u);
    CHECK(got.payload == f.payload);
}

TEST_CASE("链路传输 ③: 这一拍没数据要返回 true 而不是 false") {
    // 20260913 ZJH 整个适配器唯一有决策含量的地方。底层对「没数据」与「断了」都返回 false，
    // 照搬的话会话每一拍都以为断线、每一拍都重连，现场看到的是「链路永远连不上」
    LoopbackPeer peer;
    const quint16 nPort = peer.listen();
    auto pT = app::makeTcpLinkTransport(QStringLiteral("127.0.0.1"), nPort, 2000);
    QString strErr;
    REQUIRE(pT->open(&strErr));
    REQUIRE(peer.accept());

    QByteArray buf;
    for (int i = 0; i < 5; ++i) {
        CHECK(pT->readAvailable(&buf, &strErr));   // 对端一个字节都没发
        CHECK(buf.isEmpty());                      // 也确实没往缓冲里加东西
    }
    CHECK(pT->isOpen());
}

TEST_CASE("链路传输 ④: 对端断开后返回 false，会话据此进重连") {
    LoopbackPeer peer;
    const quint16 nPort = peer.listen();
    auto pT = app::makeTcpLinkTransport(QStringLiteral("127.0.0.1"), nPort, 2000);
    QString strErr;
    REQUIRE(pT->open(&strErr));
    REQUIRE(peer.accept());
    peer.pPeer->disconnectFromHost();
    peer.pPeer->waitForDisconnected(1000);

    // 20260913 ZJH 断开要几拍才被本端察觉（内核收到 FIN 之前 socket 还是 Connected），
    // 所以循环等——判据是「最终返回 false 并给原因」，不是「立刻」
    QByteArray buf;
    bool bFailed = false;
    for (int i = 0; i < 100 && !bFailed; ++i) {
        if (!pT->readAvailable(&buf, &strErr)) bFailed = true;
        else QThread::msleep(10);
    }
    CHECK(bFailed);
    CHECK_FALSE(strErr.isEmpty());
}

TEST_CASE("链路传输 ⑤: 没人监听时 open 失败并给原因") {
    LoopbackPeer peer;
    const quint16 nPort = peer.listen();
    peer.server.close();                            // 端口刚被放掉，多半没人监听
    auto pT = app::makeTcpLinkTransport(QStringLiteral("127.0.0.1"), nPort, 300);
    QString strErr;
    CHECK_FALSE(pT->open(&strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(pT->isOpen());
}

TEST_CASE("链路传输 ⑥: 监听端还没人连进来时也算「开着」") {
    // 20260913 ZJH 底层 TcpServerTransport 的 isOpen() 判据是「有活动连接」。照搬的话，
    // 从机侧的会话每一拍都会以为链路断了，于是 close 掉监听、退避、再重新监听——
    // 一直在自己踹自己，而且每次 close 都可能踢掉一个正要连进来的主机
    quint16 nPort = 0;
    auto pAcc = app::makeTcpLinkAcceptor(0, &nPort);
    CHECK(nPort != 0);
    CHECK(pAcc->isOpen());                       // 还没人连进来
    QByteArray buf;
    QString strErr;
    CHECK(pAcc->readAvailable(&buf, &strErr));   // 也不该报错
    CHECK(buf.isEmpty());
}

TEST_CASE("链路传输 ⑦: 两个真会话在真 socket 上握手、发业务消息、收结果") {
    // 20260913 ZJH 本切片的收口判据：前面每一块都走注入的替身，这一条把整条栈
    // （会话 → 帧 → 消息 → 传输 → 真 TCP）串起来跑一遍。少了它，「替身上全绿」
    // 与「真链路上能通」之间始终隔着一层没人验过的假设
    quint16 nPort = 0;
    auto pSlaveT  = app::makeTcpLinkAcceptor(0, &nPort);
    REQUIRE(nPort != 0);
    auto pMasterT = app::makeTcpLinkTransport(QStringLiteral("127.0.0.1"), nPort, 2000);

    LinkSession::Config cfgM;
    cfgM.bIsMaster = true;
    cfgM.hello.strSoftwareVersion = QStringLiteral("0.9.3");
    cfgM.hello.strHalconVersion = QStringLiteral("26.5");
    LinkSession::Config cfgS = cfgM;
    cfgS.bIsMaster = false;
    cfgS.lstLocalTools = {QStringLiteral("Caliper")};

    LinkSession slave(cfgS, std::move(pSlaveT));
    LinkSession master(cfgM, std::move(pMasterT));
    QString strErr;
    REQUIRE_MESSAGE(slave.start(0, &strErr), strErr.toStdString());     // 开始监听
    REQUIRE_MESSAGE(master.start(0, &strErr), strErr.toStdString());    // 连上去并发 Hello

    // 20260913 ZJH 真 socket 上字节不是瞬间到的，所以按拍推进直到两端都上线。
    // 判据是「会握上」，不是「几拍之内握上」——后者会变成一条看运气的用例
    qint64 nNowUs = 0;
    for (int i = 0; i < 200 && !(master.state() == SessionState::Online && slave.state() == SessionState::Online); ++i) {
        master.poll(nNowUs);
        slave.poll(nNowUs);
        QThread::msleep(5);
        nNowUs += 5000;
    }
    REQUIRE_MESSAGE(master.state() == SessionState::Online, master.lastError().toStdString());
    REQUIRE_MESSAGE(slave.state() == SessionState::Online, slave.lastError().toStdString());
    CHECK(master.remoteTools().contains(QStringLiteral("Caliper")));

    // 主 → 从：一条触发
    std::vector<LinkFrame> vecSlaveGot;
    slave.setFrameSink([&vecSlaveGot](const LinkFrame& f) { vecSlaveGot.push_back(f); });
    TriggerMsg tg;
    tg.strStation = QStringLiteral("工位1");
    tg.nPartNo = 4242;
    REQUIRE(master.send(LinkMsgType::Trigger, tg.toPayload(), &strErr));

    // 从 → 主：一条结果
    std::vector<LinkFrame> vecMasterGot;
    master.setFrameSink([&vecMasterGot](const LinkFrame& f) { vecMasterGot.push_back(f); });
    RunRecordMsg rr;
    rr.strStation = QStringLiteral("工位1");
    rr.nPartNo = 4242;
    rr.bOk = true;

    bool bSlaveGotTrigger = false, bMasterGotRecord = false;
    for (int i = 0; i < 200 && !bMasterGotRecord; ++i) {
        master.poll(nNowUs);
        slave.poll(nNowUs);
        if (!bSlaveGotTrigger && !vecSlaveGot.empty()) {
            bSlaveGotTrigger = true;
            REQUIRE(slave.send(LinkMsgType::RunRecord, rr.toPayload(), &strErr));
        }
        if (!vecMasterGot.empty()) bMasterGotRecord = true;
        QThread::msleep(5);
        nNowUs += 5000;
    }
    REQUIRE(bSlaveGotTrigger);
    REQUIRE(bMasterGotRecord);

    TriggerMsg gotTg;
    REQUIRE(TriggerMsg::fromPayload(vecSlaveGot[0].payload, &gotTg, &strErr));
    CHECK(gotTg.nPartNo == 4242u);
    RunRecordMsg gotRr;
    REQUIRE(RunRecordMsg::fromPayload(vecMasterGot[0].payload, &gotRr, &strErr));
    CHECK(gotRr.nPartNo == 4242u);
    CHECK(gotRr.bOk);

    master.stop();
    slave.stop();
}
