// 20260913 ZJH M4-P1 Task4：主站通道。照的是通道**自己**的四件事，与具体协议无关：
//   ① 请求跨线程编组后能一来一回；
//   ② 半包能拼齐（每轮给剩余超时而不是满超时）；
//   ③ 超时只断连**不重发**——这条用「服务端只该收到一次请求」来钉，是本文件最要紧的一条判据，
//      重发会让 PLC 侧的写操作重复执行；
//   ④ 断线后靠退避定时器自愈。
// 协议用测试替身：真协议在 P2，通道不该等它。替身刻意选**行尾分帧**而不是长度前缀，
// 因为行尾最容易暴露「粘包时多吃了下一帧」这类错误
#include <doctest/doctest.h>
#include "MasterChannel.h"
#include "IProtocol.h"
#include "TcpClientTransport.h"
#include <QHostAddress>
#include <QMutex>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QWaitCondition>
#include <atomic>

using namespace quartz::comm;

namespace {

// 20260913 ZJH 替身协议。报文形状：
//   读请求 "R<addr>,<count>\n"   应答 "<v1>,<v2>,...\n"
//   写请求 "W<addr>,<v1>,...\n"  应答 "OK\n"
class LineProtocol final : public IProtocol {
public:
    QString name() const override { return QStringLiteral("line"); }

    int frameLength(const QByteArray& buf, const Pending&) const override {
        const qsizetype nIdx = buf.indexOf('\n');   // 20260929 ZJH 换行的位置，-1 = 还没收到
        return nIdx < 0 ? -1 : static_cast<int>(nIdx + 1);   // 含换行本身（接口按 int 报帧长；测试报文几十字节）
    }

    QByteArray encodeReadWords(const QString& strAddr, int nCount) const override {
        return QStringLiteral("R%1,%2\n").arg(strAddr).arg(nCount).toLatin1();
    }

    bool decodeReadWords(const QByteArray& frame, int nCount, QVector<quint16>* pOut, QString* pErr) const override {
        const QList<QByteArray> parts = frame.trimmed().split(',');
        if (parts.size() != nCount) {
            if (pErr) *pErr = QStringLiteral("字数不符：要 %1 得 %2").arg(nCount).arg(parts.size());
            return false;
        }
        pOut->clear();
        for (const QByteArray& p : parts) pOut->append(static_cast<quint16>(p.toUInt()));
        return true;
    }

    QByteArray encodeWriteWords(const QString& strAddr, const QVector<quint16>& data) const override {
        QString s = QStringLiteral("W%1").arg(strAddr);
        for (quint16 w : data) s += QStringLiteral(",%1").arg(w);
        return (s + QStringLiteral("\n")).toLatin1();
    }

    bool decodeWriteAck(const QByteArray& frame, QString* pErr) const override {
        if (frame.trimmed() == QByteArrayLiteral("OK")) return true;
        if (pErr) *pErr = QStringLiteral("应答不是 OK：%1").arg(QString::fromLatin1(frame.trimmed()));
        return false;
    }

    int maxWordsPerRequest() const override { return 8; }
};

// 20260913 ZJH 配套服务端，**跑在自己的线程上**。理由与 TestTransport 里那个一样：
// QAbstractSocket::waitForReadyRead 不跑完整事件循环，服务端与被测方同线程时信号派发不到。
// 三个原子开关分别造「不应答」「半包」「粘包」
class LineServerThread final : public QThread {
public:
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
    void stopAndWait() { quit(); wait(); }
    ~LineServerThread() override { stopAndWait(); }

    // 20260913 ZJH dropNow 要在服务端线程里执行，不能从用例线程直接碰 socket
    void dropNow() {
        QMetaObject::invokeMethod(m_pCtx, [this] {
            if (m_pSock) { m_pSock->abort(); m_pSock = nullptr; }
        }, Qt::QueuedConnection);
    }

    std::atomic_bool bSilent{false};
    std::atomic_bool bSplit{false};
    std::atomic_bool bCoalesce{false};
    std::atomic_int  nRequests{0};

protected:
    void run() override {
        QTcpServer server;
        QObject ctx;                       // 20260913 ZJH 给 dropNow 的排队调用当接收者
        m_pCtx = &ctx;
        if (!server.listen(QHostAddress::LocalHost, 0)) {
            QMutexLocker locker(&m_mutex);
            m_bFailed = true;
            m_cond.wakeAll();
            return;
        }
        QObject::connect(&server, &QTcpServer::newConnection, &server, [this, &server] {
            m_pSock = server.nextPendingConnection();
            m_buf.clear();
            QObject::connect(m_pSock, &QTcpSocket::readyRead, m_pSock, [this] { onData(); });
        });
        {
            QMutexLocker locker(&m_mutex);
            m_nPort = server.serverPort();
            m_cond.wakeAll();
        }
        exec();
        m_pCtx = nullptr;
    }

private:
    void onData() {
        if (!m_pSock) return;
        m_buf += m_pSock->readAll();
        qsizetype nIdx;   // 20260929 ZJH 缓冲里下一个换行的位置
        while ((nIdx = m_buf.indexOf('\n')) >= 0) {
            const QByteArray req = m_buf.left(nIdx + 1);
            m_buf.remove(0, nIdx + 1);
            nRequests.fetch_add(1);
            if (bSilent.load()) continue;                    // 造超时：收下但不回

            QByteArray resp;
            if (req.startsWith('R')) {
                const int nCount = req.trimmed().split(',').last().toInt();
                QStringList vals;
                for (int i = 0; i < nCount; ++i) vals << QString::number(1000 + i);
                resp = (vals.join(QStringLiteral(",")) + QStringLiteral("\n")).toLatin1();
            } else {
                resp = QByteArrayLiteral("OK\n");
            }

            if (bCoalesce.load()) {
                // 20260913 ZJH 造粘包：一次 write 里塞两帧。客户端必须按 frameLength 只切走第一帧，
                // 且余量不许污染下一次请求
                m_pSock->write(resp + resp);
                m_pSock->flush();
            } else if (bSplit.load() && resp.size() > 1) {
                // 20260913 ZJH 造半包：拆两半，中间隔一拍，逼客户端走累积路径
                m_pSock->write(resp.left(1));
                m_pSock->flush();
                QThread::msleep(20);
                m_pSock->write(resp.mid(1));
                m_pSock->flush();
            } else {
                m_pSock->write(resp);
                m_pSock->flush();
            }
        }
    }

    QMutex         m_mutex;
    QWaitCondition m_cond;
    quint16        m_nPort = 0;
    bool           m_bFailed = false;
    QTcpSocket*    m_pSock = nullptr;
    QByteArray     m_buf;
    QObject*       m_pCtx = nullptr;
};

// 20260929 ZJH ③ 修复（P0-1）：连接时卡住的传输——open 睡 1.5 s（连接超时配得很长、PLC 不应答那种），
// 通道线程卡在首连里处理不了停机投递，停机等不到就被强杀
class HangTransport final : public ITransport {
public:
    bool open(QString* pErr) override {
        QThread::msleep(1500);
        if (pErr) *pErr = QStringLiteral("连不上");
        return false;
    }
    void close() override {}
    bool isOpen() const override { return false; }
    LinkState state() const override { return LinkState::Offline; }
    bool writeAll(const QByteArray&, int, QString* pErr) override {
        if (pErr) *pErr = QStringLiteral("未连接");
        return false;
    }
    bool readAvailable(QByteArray*, int, QString* pErr) override {
        if (pErr) *pErr = QStringLiteral("未连接");
        return false;
    }
};

std::unique_ptr<MasterChannel> makeChannel(quint16 nPort, int nTimeoutMs = 1000) {
    MasterChannelOptions o;
    o.nRequestTimeoutMs = nTimeoutMs;
    return std::make_unique<MasterChannel>(
        QStringLiteral("plc1"),
        std::make_unique<TcpClientTransport>(QStringLiteral("127.0.0.1"), nPort, 1000),
        std::make_unique<LineProtocol>(), o);
}

}   // namespace

// 20260929 ZJH ③ 修复（P0-1，先红后绿）：停机时通道线程被强杀——被杀的线程可能正持着传输句柄（socket / COM 口）与内部锁，
// 原来下一次 start 照样用工厂现造一份：旧句柄泄漏、同一台 PLC 双开。照工位（StationRunner）的先例置毒：拒绝再启动，说清要重启进程
TEST_CASE("主站通道 ③ 修复：停机时被强杀之后拒绝再启动，说清要重启进程" * doctest::timeout(30)) {
    MasterChannelOptions o;
    o.nConnectTimeoutMs = 100;   // start 只等 600 ms 首连结果（等不到也返回真）
    o.nStopTimeoutMs = 200;      // 停机只等 200 ms：通道线程还卡在 open 里 → 强杀
    const auto fnHang = [] { return std::unique_ptr<ITransport>(new HangTransport); };
    MasterChannel ch(QStringLiteral("卡住"), fnHang(), std::make_unique<LineProtocol>(), o);
    ch.setRestartFactories(fnHang, [] { return std::unique_ptr<IProtocol>(new LineProtocol); });
    QString strErr;
    REQUIRE(ch.start(&strErr));
    ch.stop();
    CHECK_FALSE(ch.isRunning());
    CHECK_FALSE(ch.start(&strErr));                          // 缺陷时照样现造一份、返回真
    CHECK(strErr.contains(QStringLiteral("强制终止")));
    CHECK(strErr.contains(QStringLiteral("重启")));
    CHECK_FALSE(ch.isRunning());
}

TEST_CASE("主站通道：读字与写字跨线程往返") {
    LineServerThread srv;
    REQUIRE(srv.startAndWait());
    auto pCh = makeChannel(srv.port());
    QString strErr;
    REQUIRE_MESSAGE(pCh->start(&strErr), strErr.toStdString());
    CHECK(pCh->state() == LinkState::Connected);

    QVector<quint16> out;
    REQUIRE_MESSAGE(pCh->readWords(100, 3, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 3);
    CHECK(out[0] == 1000);
    CHECK(out[2] == 1002);

    REQUIRE_MESSAGE(pCh->writeWords(200, {7, 8}, &strErr), strErr.toStdString());

    // 20260913 ZJH 收发都进了流水：现场排障靠它
    CHECK(pCh->monitor().totalCount() >= 4);   // 两次请求各一发一收
    CHECK(pCh->monitor().errorCount() == 0);

    pCh->stop();
    CHECK(pCh->state() == LinkState::Offline);
}

TEST_CASE("主站通道：读取数量非正直接拒绝，不打扰 PLC") {
    LineServerThread srv;
    REQUIRE(srv.startAndWait());
    auto pCh = makeChannel(srv.port());
    QString strErr;
    REQUIRE(pCh->start(&strErr));
    QVector<quint16> out;
    CHECK_FALSE(pCh->readWords(0, 0, &out, &strErr));
    CHECK_FALSE(pCh->readWords(0, -1, &out, &strErr));
    CHECK(srv.nRequests.load() == 0);          // 一条报文都不该发出去
    pCh->stop();
}

TEST_CASE("主站通道：半包能拼齐") {
    LineServerThread srv;
    REQUIRE(srv.startAndWait());
    srv.bSplit = true;
    auto pCh = makeChannel(srv.port());
    QString strErr;
    REQUIRE(pCh->start(&strErr));
    QVector<quint16> out;
    REQUIRE_MESSAGE(pCh->readWords(100, 2, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 2);
    CHECK(out[0] == 1000);
    CHECK(out[1] == 1001);
    pCh->stop();
}

TEST_CASE("主站通道：粘包只切第一帧，余量不污染下一次") {
    LineServerThread srv;
    REQUIRE(srv.startAndWait());
    srv.bCoalesce = true;
    auto pCh = makeChannel(srv.port());
    QString strErr;
    REQUIRE(pCh->start(&strErr));

    QVector<quint16> out;
    REQUIRE_MESSAGE(pCh->readWords(100, 2, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 2);
    CHECK(out[1] == 1001);

    // 20260913 ZJH 关键：第二次读要问**不同**的字数。上一帧的余量若被留下来当这一帧用，
    // 解码会按 3 个字去切一份 2 个字的陈旧数据，必然出错——这正是要照住的
    out.clear();
    REQUIRE_MESSAGE(pCh->readWords(100, 3, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 3);
    CHECK(out[2] == 1002);
    pCh->stop();
}

TEST_CASE("主站通道：超时只断连不重发") {
    LineServerThread srv;
    REQUIRE(srv.startAndWait());
    srv.bSilent = true;
    auto pCh = makeChannel(srv.port(), 300);
    QString strErr;
    REQUIRE(pCh->start(&strErr));

    QVector<quint16> out;
    CHECK_FALSE(pCh->readWords(100, 2, &out, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    // 20260913 ZJH 本文件最要紧的一条：服务端只该收到**一次**请求。
    // 重发会让 PLC 侧的写操作重复执行——同一条「进给 5 mm」发两次就是走了 10 mm
    CHECK(srv.nRequests.load() == 1);
    // 20260913 ZJH 超时之后链路必须已经断开并进入重连，不能装作还连着
    CHECK(pCh->state() != LinkState::Connected);
    pCh->stop();
}

TEST_CASE("主站通道：断线后靠退避自愈" * doctest::timeout(60)) {
    LineServerThread srv;
    REQUIRE(srv.startAndWait());
    auto pCh = makeChannel(srv.port());
    QString strErr;
    REQUIRE(pCh->start(&strErr));
    QVector<quint16> out;
    REQUIRE(pCh->readWords(100, 1, &out, &strErr));

    srv.dropNow();
    // 20260913 ZJH 断线后第一次请求必然失败（那一次负责发现链路已断）。
    //
    // 预算给 25 s，不是 8 s。被测行为是「**最终**能自愈」，不是「必须几秒内」：退避是
    // 1/2/4/8 秒累进，只要有一次重连尝试没赶上（连接建立本身也要时间），累计就到 15 s。
    // 按 8 s 卡会得到一条**跑间不稳**的用例——实测就红过一次、绿过一次，同样的代码。
    // 不稳的用例比没有用例更糟：它会训练人把红灯当噪声
    pCh->readWords(100, 1, &out, &strErr);
    bool bRecovered = false;
    QString strLast;
    for (int i = 0; i < 125 && !bRecovered; ++i) {
        QThread::msleep(200);
        out.clear();
        strErr.clear();
        bRecovered = pCh->readWords(100, 1, &out, &strErr);
        if (!bRecovered) strLast = strErr;
    }
    // 20260913 ZJH 失败时把最后一次的原因带出来。不带的话只看到一个 false，
    // 分不清是「重连没成」「重连成了但读失败」还是「压根没进重连」
    CHECK_MESSAGE(bRecovered, strLast.toStdString());
    CHECK(out.size() == 1);
    pCh->stop();
}

TEST_CASE("主站通道：PLC 未上电时启动仍成功，通上后自己接上" * doctest::timeout(60)) {
    // 20260913 ZJH 产线常态：视觉先开机、PLC 后上电。绝不能因为 PLC 还没通电就让方案起不来。
    // 先连一个没人监听的端口，start 必须返回 true 且进入重连
    LineServerThread srv;
    REQUIRE(srv.startAndWait());
    const quint16 nPort = srv.port();
    srv.stopAndWait();                       // 先把服务端关掉，制造「PLC 还没上电」

    auto pCh = makeChannel(nPort, 300);
    QString strErr;
    REQUIRE_MESSAGE(pCh->start(&strErr), strErr.toStdString());   // 关键：仍然成功
    QVector<quint16> out;
    CHECK_FALSE(pCh->readWords(0, 1, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("重连中")));
    pCh->stop();
}

TEST_CASE("主站通道：链路在两次请求之间静默断掉也能自愈" * doctest::timeout(90)) {
    // 20260913 ZJH 这条专照一个**曾经永久卡死**的路径：onLinkBroken 只在「请求过程中失败」时
    // 被调用，而链路完全可能在两次请求**之间**断掉（对端进程退出、网线拔掉）。若此时上一次重连
    // 刚成功过（计数归零、单次定时器已打完），就没有任何人再去安排重连——通道从此永远连不回来，
    // 而错误文案还一直写「重连中」。修法是 ensureLink 发现没有重连在排队时自己武装一次定时器。
    //
    // 与上一条「断线后靠退避自愈」的区别：那条在断线后**立刻发请求**，由请求失败触发 onLinkBroken；
    // 这条断线后**先静置**，让状态回到「没人排队重连」，再发请求
    LineServerThread srv;
    REQUIRE(srv.startAndWait());
    auto pCh = makeChannel(srv.port(), 300);
    QString strErr;
    REQUIRE(pCh->start(&strErr));
    QVector<quint16> out;
    REQUIRE(pCh->readWords(100, 1, &out, &strErr));
    CHECK(pCh->retryCount() == 0);        // 首连成功，计数为零、定时器没在跑

    srv.dropNow();
    QThread::msleep(300);                 // 静置：断线期间**不发任何请求**

    bool bRecovered = false;
    QString strLast;
    for (int i = 0; i < 125 && !bRecovered; ++i) {
        QThread::msleep(200);
        out.clear();
        strErr.clear();
        bRecovered = pCh->readWords(100, 1, &out, &strErr);
        if (!bRecovered) strLast = strErr;
    }
    CHECK_MESSAGE(bRecovered, strLast.toStdString());
    CHECK(out.size() == 1);
    pCh->stop();
}
