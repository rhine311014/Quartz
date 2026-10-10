// 20260914 ZJH HC7-T2：一条链路一条线程（架构文档 §9）。
//
// **这一组必须用真 socket**：本类存在的全部理由就是「托管一个有线程亲和的 socket」，
// 拿替身测等于把要钉的那件事绕开了。端口一律由系统分配（工厂里 bind 0 再把实际端口
// 发布出来），不写死——写死端口的用例会在开发机上与别的进程撞车，而那种红灯看着像代码坏了。
//
// 七条判据：
//   ① 传输是在**工作线程**上造出来的，不是在构造它的线程上造好再搬过去；
//   ② 两条链路在真 TCP 上握手上线；
//   ③ **别的线程 send** → 入队、由链路线程代发、对端收到（这是 HC6 那个跨线程写 socket 的正解）；
//   ④ **链路线程自己 send** → 直发，不走队列；
//   ⑤ 待发队列满时明确返回 false 并计数，不悄悄丢；
//   ⑥ 未启动 / 已停止时 send 明确拒绝；
//   ⑦ tick 回调跑在链路线程上（从机代理与对时都靠这一条才敢碰会话）。
#include <doctest/doctest.h>
#include "CommLinkTransport.h"
#include "LinkWorker.h"
#include <QThread>
#include <atomic>
#include <vector>

using namespace quartz;
using namespace quartz::link;

namespace {

LinkSession::Config sessionCfg(bool bIsMaster) {
    LinkSession::Config c;
    c.bIsMaster = bIsMaster;
    c.hello.strSoftwareVersion = QStringLiteral("0.9.3");
    c.hello.strHalconVersion = QStringLiteral("26.5");
    if (!bIsMaster) c.lstLocalTools = {QStringLiteral("Caliper")};
    return c;
}

// 20260914 ZJH 等一个条件成立，最多等 nMaxMs。判据是「会发生」而不是「几毫秒内发生」——
// 后者在真 socket 上是一条看运气的用例
template <class Fn>
bool waitFor(Fn fn, int nMaxMs = 3000) {
    for (int i = 0; i < nMaxMs / 5; ++i) { if (fn()) return true; QThread::msleep(5); }
    return fn();
}

// 20260914 ZJH 一对真 TCP 上的链路。从机那一端在**自己的工作线程里** bind 0 拿到端口，
// 用原子发布出来；主机等到端口出来再起。这样既不写死端口，也不靠「先 bind 再 close 再赌没人抢」
struct Pair {
    std::atomic<quint16>   nPort{0};
    std::atomic<QThread*>  pSlaveFactoryThread{nullptr};
    std::unique_ptr<LinkWorker> pSlave, pMaster;
    std::vector<LinkFrame> vecMasterGot, vecSlaveGot;
    QMutex mutexGot;

    // 20260929 ZJH 析构体先于成员析构跑。成员按声明逆序析构：mutexGot / vecXxxGot 先死、pSlave / pMaster 后死，
    // 而两条链路线程的 frameSink 正往这两个容器里写。用例中途 REQUIRE 抛出会跳过末尾显式的 stopAll()，
    // 靠这一条保证线程在回调目标析构之前停掉（与 TestLinkAssembler 的 AlignRig / SpecRig 同款兜底）。stop 幂等
    ~Pair() { stopAll(); }

    void startSlave(int nTickMs = 5) {
        LinkWorker::Config cfg;
        cfg.strName = QStringLiteral("从机侧");
        cfg.session = sessionCfg(false);
        cfg.nTickMs = nTickMs;
        pSlave = std::make_unique<LinkWorker>(cfg, [this] {
            pSlaveFactoryThread.store(QThread::currentThread());
            quint16 n = 0;
            auto p = app::makeTcpLinkAcceptor(0, &n);
            nPort.store(n);
            return p;
        });
        pSlave->setFrameSink([this](const LinkFrame& f) { QMutexLocker l(&mutexGot); vecSlaveGot.push_back(f); });
        REQUIRE(pSlave->start());
        REQUIRE(waitFor([this] { return nPort.load() != 0; }));
    }

    void startMaster(int nTickMs = 5) {
        LinkWorker::Config cfg;
        cfg.strName = QStringLiteral("主机侧");
        cfg.session = sessionCfg(true);
        cfg.nTickMs = nTickMs;
        const quint16 n = nPort.load();
        pMaster = std::make_unique<LinkWorker>(cfg, [n] {
            return app::makeTcpLinkTransport(QStringLiteral("127.0.0.1"), n, 2000);
        });
        pMaster->setFrameSink([this](const LinkFrame& f) { QMutexLocker l(&mutexGot); vecMasterGot.push_back(f); });
        REQUIRE(pMaster->start());
    }

    bool bothOnline() {
        return pMaster->state() == SessionState::Online && pSlave->state() == SessionState::Online;
    }
    size_t slaveGotCount() { QMutexLocker l(&mutexGot); return vecSlaveGot.size(); }
    void stopAll() {
        if (pMaster) pMaster->stop();
        if (pSlave) pSlave->stop();
    }
};

}

TEST_CASE("链路线程 ①: 传输在工作线程上造，不是在构造它的线程上") {
    // 20260914 ZJH 在别的线程 open 出一个 socket 再搬给工作线程，Debug 版 Qt 会直接断言，
    // Release 版是数据竞争。所以工厂必须是**在工作线程上**被调的
    Pair pair;
    pair.startSlave();
    QThread* pFactoryThread = pair.pSlaveFactoryThread.load();
    REQUIRE(pFactoryThread != nullptr);
    CHECK(pFactoryThread != QThread::currentThread());
    pair.stopAll();
}

TEST_CASE("链路线程 ②: 两条链路在真 TCP 上握手上线") {
    Pair pair;
    pair.startSlave();
    pair.startMaster();
    REQUIRE(waitFor([&pair] { return pair.bothOnline(); }));
    CHECK(pair.pMaster->sessionStats().nSent > 0);
    pair.stopAll();
    // 停了就回 Offline
    CHECK(pair.pMaster->state() == SessionState::Offline);
    CHECK(pair.pSlave->state() == SessionState::Offline);
}

TEST_CASE("链路线程 ③: 别的线程 send，入队后由链路线程代发") {
    // 20260914 ZJH 这一条是 HC6 那个跨线程写 socket 的正解：上层照常在自己的线程上调 send，
    // 而 socket 始终只被链路线程碰
    Pair pair;
    pair.startSlave();
    pair.startMaster();
    REQUIRE(waitFor([&pair] { return pair.bothOnline(); }));

    TriggerMsg m;
    m.strStation = QStringLiteral("工位1");
    m.nPartNo = 4242;
    QString strErr;
    REQUIRE_MESSAGE(pair.pMaster->send(LinkMsgType::Trigger, m.toPayload(), &strErr), strErr.toStdString());
    REQUIRE(waitFor([&pair] { return pair.slaveGotCount() >= 1; }));

    QMutexLocker l(&pair.mutexGot);
    REQUIRE(pair.vecSlaveGot.size() >= 1);
    TriggerMsg got;
    REQUIRE(TriggerMsg::fromPayload(pair.vecSlaveGot[0].payload, &got, &strErr));
    CHECK(got.nPartNo == 4242u);
    l.unlock();

    const LinkWorker::Stats st = pair.pMaster->stats();
    CHECK(st.nSentQueued >= 1);      // 走的是队列
    CHECK(st.nSentDirect == 0);      // 主线程发起的，不该是直发
    pair.stopAll();
}

TEST_CASE("链路线程 ④: 链路线程自己 send 走直发，不进队列") {
    Pair pair;
    pair.startSlave();
    pair.startMaster();
    REQUIRE(waitFor([&pair] { return pair.bothOnline(); }));

    // 20260914 ZJH 从 tick 回调里发——那正是 SlaveAgent::poll 与 TimeSync::tick 所处的位置
    std::atomic<int> nSentFromTick{0};
    LinkWorker* pM = pair.pMaster.get();
    pM->stop();                                   // 换 tick 要在 start 之前接，所以重起一条
    LinkWorker::Config cfg;
    cfg.strName = QStringLiteral("主机侧2");
    cfg.session = sessionCfg(true);
    const quint16 nPort = pair.nPort.load();
    LinkWorker master2(cfg, [nPort] { return app::makeTcpLinkTransport(QStringLiteral("127.0.0.1"), nPort, 2000); });
    master2.addTick([&master2, &nSentFromTick](qint64) {
        if (master2.state() != SessionState::Online || nSentFromTick.load() >= 1) return;
        HeartbeatMsg hb;
        QString e;
        if (master2.send(LinkMsgType::Heartbeat, hb.toPayload(), &e)) ++nSentFromTick;
    });
    REQUIRE(master2.start());
    REQUIRE(waitFor([&nSentFromTick] { return nSentFromTick.load() >= 1; }));

    const LinkWorker::Stats st = master2.stats();
    CHECK(st.nSentDirect >= 1);
    CHECK(st.nSentQueued == 0);
    master2.stop();
    pair.stopAll();
}

TEST_CASE("链路线程 ⑤: 待发队列满时明确返回 false 并计数") {
    // 20260914 ZJH 悄悄丢一条命令，上层会以为它发出去了。造「队列满」的办法是让链路线程
    // 在 tick 里卡住一会儿（那期间队列不会被排空），主线程趁机塞满
    Pair pair;
    pair.startSlave();
    LinkWorker::Config cfg;
    cfg.strName = QStringLiteral("主机侧");
    cfg.session = sessionCfg(true);
    cfg.nOutboxMax = 4;
    const quint16 nPort = pair.nPort.load();
    LinkWorker master(cfg, [nPort] { return app::makeTcpLinkTransport(QStringLiteral("127.0.0.1"), nPort, 2000); });
    std::atomic<bool> bBlocked{false}, bRelease{false};
    master.addTick([&bBlocked, &bRelease](qint64) {
        if (bBlocked.exchange(true)) return;        // 只卡第一拍
        while (!bRelease.load()) QThread::msleep(5);
    });
    REQUIRE(master.start());
    REQUIRE(waitFor([&bBlocked] { return bBlocked.load(); }));

    QString strErr;
    HeartbeatMsg hb;
    for (int i = 0; i < 4; ++i) CHECK(master.send(LinkMsgType::Heartbeat, hb.toPayload(), &strErr));
    CHECK_FALSE(master.send(LinkMsgType::Heartbeat, hb.toPayload(), &strErr));   // 第 5 条，满了
    CHECK(strErr.contains(QStringLiteral("已满")));
    CHECK(master.stats().nOutboxRejected >= 1);
    CHECK(master.stats().nOutboxPeak == 4);

    bRelease.store(true);
    master.stop();
    pair.stopAll();
}

TEST_CASE("链路线程 ⑥: 未启动与已停止时 send 明确拒绝") {
    LinkWorker::Config cfg;
    cfg.strName = QStringLiteral("没起来的链路");
    cfg.session = sessionCfg(true);
    LinkWorker w(cfg, [] { return app::makeTcpLinkTransport(QStringLiteral("127.0.0.1"), 1, 100); });
    QString strErr;
    HeartbeatMsg hb;
    CHECK_FALSE(w.send(LinkMsgType::Heartbeat, hb.toPayload(), &strErr));
    CHECK(strErr.contains(QStringLiteral("没起来的链路")));   // 点名是哪一条链路
    CHECK(w.state() == SessionState::Offline);
    CHECK_FALSE(w.isRunning());

    REQUIRE(w.start());
    CHECK(w.isRunning());
    w.stop();
    CHECK_FALSE(w.isRunning());
    CHECK_FALSE(w.send(LinkMsgType::Heartbeat, hb.toPayload(), &strErr));
}

TEST_CASE("链路线程 ⑦: tick 回调跑在链路线程上") {
    // 20260914 ZJH 从机代理与对时都是挂在 tick 上的，它们会去碰会话与 socket。
    // 这一条不成立的话，那两个类就全都在跨线程碰 socket
    Pair pair;
    pair.startSlave();
    LinkWorker::Config cfg;
    cfg.strName = QStringLiteral("主机侧");
    cfg.session = sessionCfg(true);
    const quint16 nPort = pair.nPort.load();
    LinkWorker master(cfg, [nPort] { return app::makeTcpLinkTransport(QStringLiteral("127.0.0.1"), nPort, 2000); });
    std::atomic<QThread*> pTickThread{nullptr};
    master.addTick([&pTickThread](qint64) { pTickThread.store(QThread::currentThread()); });
    REQUIRE(master.start());
    REQUIRE(waitFor([&pTickThread] { return pTickThread.load() != nullptr; }));
    CHECK(pTickThread.load() != QThread::currentThread());
    CHECK(master.stats().nTicks >= 1);
    master.stop();
    pair.stopAll();
}
