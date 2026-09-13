// 20260913 ZJH HC6-T4：主从会话（架构文档 §8.4 的握手、心跳、退避重连）。
//
// 传输是**注入**的，测试用替身而不是真 socket——不占端口、不靠时序、不会偶发红灯。
// 会话也**不自己起线程**：靠调用方 poll(nNowUs) 推进，与 PartAggregator 同一路数，
// 于是心跳与退避这些「跟时间有关」的行为全部是确定性的，一条用例都不睡秒。
//
// 八组判据：
//   ① 主从握手走通 → 两端都 Online，且从机的插件清单到了主机手里；
//   ② 版本不一致 → 拒绝并**主动断开**，不是挂在半握手状态；
//   ③ 口令不对 → 同样拒绝，且报文不含口令；
//   ④ 握手完成前不许发业务消息（防止「还没确认对端是谁就把方案推过去」）；
//   ⑤ 心跳按周期发，**连续漏 3 次判失联**；
//   ⑥ 失联后按 100ms→200→400… 退避重连，封顶 5s；
//   ⑦ 重连成功后重新握手，退避**归位**；
//   ⑧ 收到的帧派发给回调，序号自增且不重复。
#include "LinkSession.h"
#include <doctest/doctest.h>
#include <QByteArray>
#include <QSet>
#include <QVector>

using namespace quartz::link;

namespace {

// 20260913 ZJH 传输替身：两端各持一条「线」，A 写进去的字节 B 读得到。
// 断线、连不上都能注入——那是真 socket 上最难在用例里造出来的两种情形
struct FakeWire {
    QByteArray toA, toB;
    bool bBreakOnWrite = false;   // 注入「写一半断了」
};

class FakeTransport : public ILinkTransport {
public:
    // 20260913 ZJH nOpenFailures 记在**传输**上而不是线上：线是两端共用的，
    // 记在线上的话「主机前三次连不上」会把从机那一次 open 也吃掉一格
    FakeTransport(FakeWire* pWire, bool bSideA, int nOpenFailures = 0)
        : m_pWire(pWire), m_bSideA(bSideA), m_nOpenFailures(nOpenFailures) {}
    bool open(QString* pErr) override {
        if (m_nOpenFailures > 0) {
            --m_nOpenFailures;
            if (pErr) *pErr = QStringLiteral("模拟连不上");
            return false;
        }
        m_bOpen = true;
        return true;
    }
    void close() override { m_bOpen = false; }
    bool isOpen() const override { return m_bOpen; }
    bool writeAll(const QByteArray& data, QString* pErr) override {
        if (!m_bOpen) { if (pErr) *pErr = QStringLiteral("未连接"); return false; }
        if (m_pWire->bBreakOnWrite) { m_bOpen = false; if (pErr) *pErr = QStringLiteral("模拟断线"); return false; }
        (m_bSideA ? m_pWire->toB : m_pWire->toA).append(data);
        return true;
    }
    bool readAvailable(QByteArray* pBuf, QString* pErr) override {
        if (!m_bOpen) { if (pErr) *pErr = QStringLiteral("未连接"); return false; }
        QByteArray& src = m_bSideA ? m_pWire->toA : m_pWire->toB;
        pBuf->append(src);
        src.clear();
        return true;
    }
private:
    FakeWire* m_pWire;
    bool m_bSideA;
    int  m_nOpenFailures = 0;
    bool m_bOpen = false;
};

LinkSession::Config masterCfg(const QString& strPw = QString()) {
    LinkSession::Config c;
    c.bIsMaster = true;
    c.hello.nProtocolVersion = 1;
    c.hello.strSoftwareVersion = QStringLiteral("0.9.3");
    c.hello.strHalconVersion = QStringLiteral("26.5");
    c.hello.strPassword = strPw;
    return c;
}

LinkSession::Config slaveCfg(const QString& strPw = QString(), const QStringList& lstTools = {}) {
    LinkSession::Config c = masterCfg(strPw);
    c.bIsMaster = false;
    c.lstLocalTools = lstTools;
    return c;
}

// 20260913 ZJH 把两端各推一次，直到不再有字节在飞（握手是几个来回，一次 poll 推不完）
void pump(LinkSession* pA, LinkSession* pB, qint64 nNowUs, int nRounds = 6) {
    for (int i = 0; i < nRounds; ++i) { pA->poll(nNowUs); pB->poll(nNowUs); }
}

}

TEST_CASE("会话 ①: 握手走通，两端 Online，插件清单到了主机手里") {
    FakeWire wire;
    LinkSession master(masterCfg(), std::make_unique<FakeTransport>(&wire, true));
    LinkSession slave(slaveCfg(QString(), {QStringLiteral("ImageSource"), QStringLiteral("Caliper")}),
                      std::make_unique<FakeTransport>(&wire, false));
    REQUIRE(slave.start(0, nullptr));
    REQUIRE(master.start(0, nullptr));

    pump(&master, &slave, 1'000'000);
    CHECK(master.state() == SessionState::Online);
    CHECK(slave.state() == SessionState::Online);
    // 主机拿到了从机的插件清单——推方案前比对就靠它
    REQUIRE(master.remoteTools().size() == 2);
    CHECK(master.remoteTools().contains(QStringLiteral("Caliper")));
}

TEST_CASE("会话 ②: 版本不一致时拒绝并主动断开") {
    // 20260913 ZJH 不能只是「不上线」——要**断开**。挂在半握手状态的话，对端会一直等，
    // 而现场看到的是「连上了但什么都不动」，比干脆断开难查得多
    FakeWire wire;
    LinkSession::Config cfgM = masterCfg();
    LinkSession::Config cfgS = slaveCfg();
    cfgS.hello.strHalconVersion = QStringLiteral("25.11");   // 从机 HALCON 版本不同
    LinkSession master(cfgM, std::make_unique<FakeTransport>(&wire, true));
    LinkSession slave(cfgS, std::make_unique<FakeTransport>(&wire, false));
    REQUIRE(slave.start(0, nullptr));
    REQUIRE(master.start(0, nullptr));

    pump(&master, &slave, 1'000'000);
    CHECK(master.state() != SessionState::Online);
    CHECK_FALSE(master.lastError().isEmpty());
    CHECK(master.lastError().contains(QStringLiteral("HALCON")));
    CHECK(master.stats().nHandshakeRejects == 1);
}

TEST_CASE("会话 ③: 口令不对时拒绝，且报文不含口令") {
    FakeWire wire;
    LinkSession master(masterCfg(QStringLiteral("secret-A")), std::make_unique<FakeTransport>(&wire, true));
    LinkSession slave(slaveCfg(QStringLiteral("secret-B")), std::make_unique<FakeTransport>(&wire, false));
    REQUIRE(slave.start(0, nullptr));
    REQUIRE(master.start(0, nullptr));

    pump(&master, &slave, 1'000'000);
    CHECK(slave.state() != SessionState::Online);
    CHECK_FALSE(slave.lastError().isEmpty());
    // 20260913 ZJH 口令绝不进报文——日志会被拷来拷去
    CHECK_FALSE(slave.lastError().contains(QStringLiteral("secret-A")));
    CHECK_FALSE(slave.lastError().contains(QStringLiteral("secret-B")));
}

TEST_CASE("会话 ④: 握手完成前不许发业务消息") {
    // 20260913 ZJH 「还没确认对端是谁就把方案推过去」是必须挡住的：
    // 万一接错了机器，推过去的是别条线的方案
    FakeWire wire;
    LinkSession master(masterCfg(), std::make_unique<FakeTransport>(&wire, true));
    REQUIRE(master.start(0, nullptr));
    QString strErr;
    CHECK_FALSE(master.send(LinkMsgType::PushFlow, QByteArrayLiteral("{}"), &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK(master.stats().nSent == 1);   // 只发过 Hello，没发出业务消息
}

TEST_CASE("会话 ⑤: 心跳按周期发，连续漏 3 次判失联") {
    FakeWire wire;
    LinkSession::Config cfgM = masterCfg();
    cfgM.nHeartbeatMs = 500;
    cfgM.nMissesToLose = 3;
    LinkSession::Config cfgS = slaveCfg();
    cfgS.nHeartbeatMs = 500;
    LinkSession master(cfgM, std::make_unique<FakeTransport>(&wire, true));
    LinkSession slave(cfgS, std::make_unique<FakeTransport>(&wire, false));
    REQUIRE(slave.start(0, nullptr));
    REQUIRE(master.start(0, nullptr));
    pump(&master, &slave, 0);
    REQUIRE(master.state() == SessionState::Online);

    // 从机按周期发心跳，主机一直收得到 ⇒ 一直 Online
    for (int i = 1; i <= 6; ++i) pump(&master, &slave, static_cast<qint64>(i) * 500'000);
    CHECK(master.state() == SessionState::Online);
    CHECK(slave.stats().nHeartbeatsSent >= 5);
    CHECK(master.stats().nHeartbeatsGot >= 5);

    // 从机不再发（只推主机）：漏满 3 个周期才判失联，早一拍都不行
    const qint64 nBase = 6 * 500'000;
    master.poll(nBase + 500'000 * 2);
    CHECK(master.state() == SessionState::Online);       // 才漏 2 次
    master.poll(nBase + 500'000 * 3);
    CHECK(master.state() != SessionState::Online);       // 漏满 3 次
    CHECK(master.stats().nLost == 1);
}

TEST_CASE("会话 ⑥: 退避重连 100→200→400…，封顶 5s") {
    FakeWire wire;
    LinkSession::Config cfg = masterCfg();
    cfg.nBackoffStartMs = 100;
    cfg.nBackoffMaxMs = 5000;
    // 一直连不上，专看退避节奏
    LinkSession master(cfg, std::make_unique<FakeTransport>(&wire, true, 100));
    CHECK_FALSE(master.start(0, nullptr));       // 第一次就连不上
    CHECK(master.state() == SessionState::Connecting);

    // 20260913 ZJH 退避的判据是「下一次尝试在什么时候」，用 nextAttemptUs 直接看，
    // 比数尝试次数稳——后者会被 poll 的调用频率带偏
    QVector<qint64> vecGaps;
    qint64 nNow = 0;
    for (int i = 0; i < 8; ++i) {
        const qint64 nNext = master.nextAttemptUs();
        vecGaps.push_back(nNext - nNow);
        nNow = nNext;
        master.poll(nNow);                    // 到点再试一次，仍然失败
    }
    CHECK(vecGaps[0] == 100'000);
    CHECK(vecGaps[1] == 200'000);
    CHECK(vecGaps[2] == 400'000);
    CHECK(vecGaps[3] == 800'000);
    // 封顶之后不再翻倍
    CHECK(vecGaps.last() == 5'000'000);
    CHECK(master.stats().nReconnectAttempts >= 8);
}

TEST_CASE("会话 ⑦: 重连成功后重新握手，退避归位") {
    FakeWire wire;
    LinkSession::Config cfg = masterCfg();
    cfg.nBackoffStartMs = 100;
    // 前三次连不上，第四次通
    LinkSession master(cfg, std::make_unique<FakeTransport>(&wire, true, 3));
    LinkSession slave(slaveCfg(), std::make_unique<FakeTransport>(&wire, false));
    REQUIRE(slave.start(0, nullptr));
    CHECK_FALSE(master.start(0, nullptr));

    qint64 nNow = 0;
    for (int i = 0; i < 5; ++i) { nNow = master.nextAttemptUs(); pump(&master, &slave, nNow); }
    CHECK(master.state() == SessionState::Online);
    // 20260913 ZJH 退避必须**归位**：不归位的话，一次长时间断网之后即使网络恢复，
    // 下一次抖动也要等满 5 秒才重连
    CHECK(master.backoffMs() == cfg.nBackoffStartMs);
}

TEST_CASE("会话 ⑧: 收到的帧派发给回调，序号自增不重复") {
    FakeWire wire;
    LinkSession master(masterCfg(), std::make_unique<FakeTransport>(&wire, true));
    LinkSession slave(slaveCfg(), std::make_unique<FakeTransport>(&wire, false));
    QVector<LinkFrame> vecGot;
    master.setFrameSink([&vecGot](const LinkFrame& f) { vecGot.push_back(f); });
    REQUIRE(slave.start(0, nullptr));
    REQUIRE(master.start(0, nullptr));
    pump(&master, &slave, 0);
    REQUIRE(master.state() == SessionState::Online);
    vecGot.clear();

    QString strErr;
    for (int i = 0; i < 4; ++i) {
        RunRecordMsg m;
        m.strStation = QStringLiteral("工位1");
        m.nPartNo = static_cast<quint64>(100 + i);
        REQUIRE_MESSAGE(slave.send(LinkMsgType::RunRecord, m.toPayload(), &strErr), strErr.toStdString());
    }
    pump(&master, &slave, 1'000'000);

    REQUIRE(vecGot.size() == 4);
    QSet<quint32> setSeq;
    for (int i = 0; i < 4; ++i) {
        CHECK(vecGot[i].type == LinkMsgType::RunRecord);
        RunRecordMsg got;
        REQUIRE(RunRecordMsg::fromPayload(vecGot[i].payload, &got, &strErr));
        CHECK(got.nPartNo == static_cast<quint64>(100 + i));
        setSeq.insert(vecGot[i].nSeq);
    }
    CHECK(setSeq.size() == 4);   // 序号不重复
}
