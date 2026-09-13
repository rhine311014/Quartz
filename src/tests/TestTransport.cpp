// 20260913 ZJH M4-P1 Task1/2：TCP 传输层。用例自带最小回声服务端，不依赖 FakePlc——
// 那个夹具要到 P2 Task9 才有，传输层不该等它。
// 这一组照的是传输自己的三件事：连得上/连不上都给得出原因、写全再读回、
// 以及服务端模式「只保留一个活动连接，新连接踢旧」这条架构文档的明文要求
#include <doctest/doctest.h>
#include "ITransport.h"
#include "TcpClientTransport.h"
#include "TcpServerTransport.h"
#include <QCoreApplication>
#include <QHostAddress>
#include <QMutex>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QWaitCondition>

using namespace quartz::comm;

namespace {

// 20260913 ZJH 回声服务端：收到什么原样送回。
// **必须活在自己的线程上**，这一点踩过：QAbstractSocket::waitForReadyRead 并不跑完整事件循环，
// 它只推进自己那一个 socket 的引擎。所以服务端若与被测传输同处一条线程，它的 newConnection /
// readyRead 永远派发不到，被测方就一直读超时——看着像传输有 bug，其实是用例自己把两边挤在了一条线程上。
// 放到独立线程也更贴近真实：现场的 PLC 本来就是另一个进程
class EchoServerThread final : public QThread {
public:
    // 20260913 ZJH 起线程并等它把端口定下来再返回，免得用例拿到 0 号端口去连
    bool startAndWait() {
        start();
        QMutexLocker locker(&m_mutex);
        while (m_nPort == 0 && !m_bFailed) m_cond.wait(&m_mutex);
        return !m_bFailed;
    }
    quint16 port() {
        QMutexLocker locker(&m_mutex);
        return m_nPort;
    }
    void stopAndWait() {
        quit();       // 20260913 ZJH 让 run() 里的 exec() 返回
        wait();
    }
    ~EchoServerThread() override { stopAndWait(); }

protected:
    void run() override {
        // 20260913 ZJH 服务端与它接出来的 socket 都在本线程创建，线程亲和才对得上
        QTcpServer server;
        if (!server.listen(QHostAddress::LocalHost, 0)) {
            QMutexLocker locker(&m_mutex);
            m_bFailed = true;
            m_cond.wakeAll();
            return;
        }
        QObject::connect(&server, &QTcpServer::newConnection, &server, [&server] {
            QTcpSocket* pSock = server.nextPendingConnection();
            QObject::connect(pSock, &QTcpSocket::readyRead, pSock,
                             [pSock] { pSock->write(pSock->readAll()); });
            QObject::connect(pSock, &QTcpSocket::disconnected, pSock, &QObject::deleteLater);
        });
        {
            QMutexLocker locker(&m_mutex);
            m_nPort = server.serverPort();
            m_cond.wakeAll();
        }
        exec();   // 事件循环：连接与回声都靠它派发
    }

private:
    QMutex         m_mutex;
    QWaitCondition m_cond;
    quint16        m_nPort = 0;
    bool           m_bFailed = false;
};

}   // namespace

TEST_CASE("TCP 客户端传输：连上、发出、读回") {
    EchoServerThread srv;
    REQUIRE(srv.startAndWait());

    TcpClientTransport tr(QStringLiteral("127.0.0.1"), srv.port(), 1000);
    CHECK(tr.state() == LinkState::Offline);   // 20260913 ZJH 构造之后还没连
    CHECK_FALSE(tr.isOpen());

    QString strErr;
    REQUIRE_MESSAGE(tr.open(&strErr), strErr.toStdString());
    CHECK(tr.isOpen());
    CHECK(tr.state() == LinkState::Connected);
    CHECK(tr.open(&strErr));                   // 20260913 ZJH 幂等：再 open 一次仍成功且不重连

    const QByteArray payload = QByteArrayLiteral("\x01\x02\x03\x04");
    REQUIRE_MESSAGE(tr.writeAll(payload, 1000, &strErr), strErr.toStdString());

    QByteArray buf;
    REQUIRE_MESSAGE(tr.readAvailable(&buf, 1000, &strErr), strErr.toStdString());
    CHECK(buf == payload);

    // 20260913 ZJH readAvailable 是**追加**语义：再收一轮，缓冲里应当是两份，不是被覆盖成一份
    REQUIRE(tr.writeAll(payload, 1000, &strErr));
    REQUIRE(tr.readAvailable(&buf, 1000, &strErr));
    CHECK(buf == payload + payload);

    tr.close();
    CHECK_FALSE(tr.isOpen());
    tr.close();                                // 20260913 ZJH 幂等：关两次不许崩
}

TEST_CASE("TCP 客户端传输：连不上给出带地址的原因，不崩") {
    // 20260913 ZJH 端口 1 在回环上几乎必然无人监听。即使本机恰好有，open 失败仍是本例期望
    TcpClientTransport tr(QStringLiteral("127.0.0.1"), 1, 300);
    QString strErr;
    CHECK_FALSE(tr.open(&strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK(strErr.contains(QStringLiteral("127.0.0.1")));   // 文案要能定位到是哪条链路
    CHECK(tr.state() == LinkState::Offline);

    // 20260913 ZJH 没连上时收发都要拒绝，且不许崩
    QByteArray buf;
    CHECK_FALSE(tr.writeAll(QByteArrayLiteral("x"), 100, &strErr));
    CHECK_FALSE(tr.readAvailable(&buf, 100, &strErr));
}

TEST_CASE("TCP 服务端传输：单活动连接，新连接踢旧") {
    TcpServerTransport srv(0);                 // 20260913 ZJH 0 = 让 OS 挑端口
    QString strErr;
    REQUIRE_MESSAGE(srv.open(&strErr), strErr.toStdString());
    const quint16 nPort = srv.boundPort();
    REQUIRE(nPort != 0);
    CHECK(srv.state() == LinkState::Offline);  // 20260913 ZJH 监听着但没人连 = Offline

    QTcpSocket cliA;
    cliA.connectToHost(QHostAddress::LocalHost, nPort);
    REQUIRE(cliA.waitForConnected(1000));
    cliA.write(QByteArrayLiteral("A"));
    REQUIRE(cliA.waitForBytesWritten(1000));

    QByteArray buf;
    REQUIRE_MESSAGE(srv.readAvailable(&buf, 1000, &strErr), strErr.toStdString());
    CHECK(buf == QByteArrayLiteral("A"));
    CHECK(srv.state() == LinkState::Connected);

    // 20260913 ZJH 第二个客户端连上来：旧连接必须被踢掉，服务端此后只跟新的说话。
    // 这是架构文档 §7.2 的明文要求——留着多个连接会让「谁的应答对应谁的请求」无解
    QTcpSocket cliB;
    cliB.connectToHost(QHostAddress::LocalHost, nPort);
    REQUIRE(cliB.waitForConnected(1000));
    cliB.write(QByteArrayLiteral("B"));
    REQUIRE(cliB.waitForBytesWritten(1000));

    buf.clear();
    REQUIRE_MESSAGE(srv.readAvailable(&buf, 1000, &strErr), strErr.toStdString());
    CHECK(buf == QByteArrayLiteral("B"));
    // 20260913 ZJH 服务端已经 abort 了旧连接，但**客户端那一侧**要等自己的 socket 引擎被推进
    // 才会察觉：RST 到达内核缓冲不等于 QAbstractSocket 的状态机已经跟进。所以要给 cliA 机会去发现，
    // 不能 abort 完立刻断言它的 state。直接 CHECK 会偶发红，且红得像服务端没踢——是最难查的那种假红
    for (int i = 0; i < 20 && cliA.state() == QAbstractSocket::ConnectedState; ++i) {
        cliA.waitForDisconnected(100);
    }
    CHECK(cliA.state() != QAbstractSocket::ConnectedState);   // 旧的被服务端断掉了

    // 20260913 ZJH 服务端也要能往回写
    REQUIRE(srv.writeAll(QByteArrayLiteral("ack"), 1000, &strErr));
    REQUIRE(cliB.waitForReadyRead(1000));
    CHECK(cliB.readAll() == QByteArrayLiteral("ack"));

    srv.close();
    CHECK_FALSE(srv.isOpen());
    srv.close();                               // 幂等
}

TEST_CASE("TCP 服务端传输：没有客户端时读写都拒绝") {
    TcpServerTransport srv(0);
    QString strErr;
    REQUIRE(srv.open(&strErr));
    QByteArray buf;
    // 20260913 ZJH 超时给小值：这条只是要确认「没客户端时不假装成功」，不必真等一秒
    CHECK_FALSE(srv.readAvailable(&buf, 100, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(srv.writeAll(QByteArrayLiteral("x"), 100, &strErr));
    srv.close();
}

TEST_CASE("链路状态名三档齐全") {
    CHECK(QLatin1String(linkStateName(LinkState::Offline))    == QLatin1String("Offline"));
    CHECK(QLatin1String(linkStateName(LinkState::Connecting)) == QLatin1String("Connecting"));
    CHECK(QLatin1String(linkStateName(LinkState::Connected))  == QLatin1String("Connected"));
}
