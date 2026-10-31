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
#include "FakeLinkTransport.h"
#include <doctest/doctest.h>
#include <QByteArray>
#include <QSet>
#include <QVector>

using namespace quartz::link;
using namespace quartz::link::test;   // 传输替身与 masterCfg/slaveCfg/pump，见 FakeLinkTransport.h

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

// 20261029 ZJH 审核 A3-5（README ⑨ 与「退避 100 ms 起，翻倍，封顶 5 s」）：口令 / 版本配错时 TCP 每次都连得上、握手每次都被拒——
// 原来 TCP 一打开退避就归位，被拒之后永远 100 ms 重连一次（两端每秒十几行日志）。现在被拒走翻倍后的退避，上线才归位
TEST_CASE("审核 A3-5 会话：握手被拒后的重连也退避——翻倍、封顶 5 s，上线才归位") {
    FakeWire wire;
    LinkSession::Config cfg = masterCfg();
    cfg.nBackoffStartMs = 100;
    cfg.nBackoffMaxMs = 5000;
    LinkSession master(cfg, std::make_unique<FakeTransport>(&wire, true));   // 20261029 ZJH TCP 每次都连得上
    REQUIRE(master.start(0, nullptr));           // 20261029 ZJH 连上、发出 Hello
    AckMsg nak;                                  // 20261029 ZJH 对端每次都回「拒绝握手」
    nak.bOk = false;
    nak.strError = QStringLiteral("口令不对");
    LinkFrame fNak;
    fNak.type = LinkMsgType::Ack;
    fNak.nSeq = 1;
    fNak.payload = nak.toPayload();
    QVector<qint64> vecGaps;                     // 20261029 ZJH 每次被拒之后等多久才重连
    qint64 nNow = 0;                             // 20261029 ZJH 用例时钟
    for (int i = 0; i < 8; ++i) {
        wire.toA.append(encodeFrame(fNak));      // 20261029 ZJH 对端的拒绝到了
        master.poll(nNow);                       // 20261029 ZJH 照办断开、进退避
        REQUIRE(master.state() == SessionState::Connecting);
        const qint64 nNext = master.nextAttemptUs();
        vecGaps.push_back(nNext - nNow);
        nNow = nNext;
        wire.toB.clear();                        // 20261029 ZJH 主机发过去的 Hello 不管
        master.poll(nNow);                       // 20261029 ZJH 到点重连：TCP 又通了，重新握手
        REQUIRE(master.state() == SessionState::Handshaking);
    }
    INFO(vecGaps[0] << " " << vecGaps[1] << " " << vecGaps[2]);
    CHECK(vecGaps[0] == 200'000);                // 20261029 ZJH 被拒一次就翻倍（原来永远 100 ms）
    CHECK(vecGaps[1] == 400'000);
    CHECK(vecGaps[2] == 800'000);
    CHECK(vecGaps.last() == 5'000'000);          // 20261029 ZJH 封顶
    CHECK(master.stats().nHandshakeRejects == 8);
    // 20261029 ZJH 终于握手成了（对端改好了配置）：上线这一刻退避归位
    HelloAckMsg ack;
    ack.nProtocolVersion = cfg.hello.nProtocolVersion;
    ack.strSoftwareVersion = cfg.hello.strSoftwareVersion;
    ack.strHalconVersion = cfg.hello.strHalconVersion;
    LinkFrame fAck;
    fAck.type = LinkMsgType::HelloAck;
    fAck.nSeq = 2;
    fAck.payload = ack.toPayload();
    wire.toA.append(encodeFrame(fAck));
    master.poll(nNow);
    REQUIRE(master.state() == SessionState::Online);
    CHECK(master.backoffMs() == cfg.nBackoffStartMs);
}

// 20261029 ZJH 审核 P3c（P2b 报）：A3-5 只让「握手被拒」翻倍；握手阶段的其它断开（发 Hello 失败、刚连上就被对端断开、从机回 HelloAck 时断了）
// 20261029 ZJH 原来按当前间隔重连——对端「一连就断」时（上线归位后）永远 100 ms 一次，两端日志刷屏。现在凡没走到 goOnline 就断都算一次失败：翻倍、封顶 5 s；
// 20261029 ZJH 上线之后的断开不翻倍（退避在 goOnline 已归位，断网恢复后要快重连）
TEST_CASE("审核 P3c 会话：握手阶段的其它断开也翻倍退避——发 Hello 失败、刚连上就被断开、从机回 HelloAck 失败；上线后断开照旧快重连") {
    LinkSession::Config cfg = masterCfg();   // 20261029 ZJH 主机配置
    cfg.nBackoffStartMs = 100;               // 20261029 ZJH 退避起点
    cfg.nBackoffMaxMs = 5000;                // 20261029 ZJH 封顶
    SUBCASE("主机：TCP 每次都通，Hello 一写就断") {
        FakeWire wire;                       // 20261029 ZJH 一条线
        wire.bBreakOnWrite = true;           // 20261029 ZJH 每次一写就断
        LinkSession master(cfg, std::make_unique<FakeTransport>(&wire, true));   // 20261029 ZJH TCP 每次都打得开
        CHECK_FALSE(master.start(0, nullptr));   // 20261029 ZJH 连上了、Hello 发不出去
        REQUIRE(master.state() == SessionState::Connecting);
        QVector<qint64> vecGaps;             // 20261029 ZJH 每次失败之后等多久才重连
        qint64 nNow = 0;                     // 20261029 ZJH 用例时钟
        // 20261029 ZJH 连着失败 8 次，记下每次的间隔
        for (int i = 0; i < 8; ++i) {
            const qint64 nNext = master.nextAttemptUs();   // 20261029 ZJH 下一次尝试的时刻
            vecGaps.push_back(nNext - nNow);               // 20261029 ZJH 这一次等了多久
            nNow = nNext;                                  // 20261029 ZJH 到点
            master.poll(nNow);                             // 20261029 ZJH 重连：TCP 又通了、Hello 又发不出去
            REQUIRE(master.state() == SessionState::Connecting);
        }
        INFO(vecGaps[0] << " " << vecGaps[1] << " " << vecGaps[2]);
        CHECK(vecGaps[0] == 200'000);        // 20261029 ZJH 失败一次就翻倍（原来永远 100 ms）
        CHECK(vecGaps[1] == 400'000);
        CHECK(vecGaps[2] == 800'000);
        CHECK(vecGaps.last() == 5'000'000);  // 20261029 ZJH 封顶
    }
    SUBCASE("主机：刚连上、对端还没回 HelloAck 就断了；握手成了之后再断照旧快重连") {
        FakeWire wire;                       // 20261029 ZJH 一条线
        auto pOwned = std::make_unique<FakeTransport>(&wire, true);   // 20261029 ZJH 主机这端的传输
        FakeTransport* pT = pOwned.get();    // 20261029 ZJH 用例留个手柄：替对端把连接断掉（会话持有它，比这个指针活得久）
        LinkSession master(cfg, std::move(pOwned));
        REQUIRE(master.start(0, nullptr));   // 20261029 ZJH 连上、发出 Hello
        QVector<qint64> vecGaps;             // 20261029 ZJH 每次被断之后等多久才重连
        qint64 nNow = 0;                     // 20261029 ZJH 用例时钟
        // 20261029 ZJH 连着 8 次「一连就断」
        for (int i = 0; i < 8; ++i) {
            pT->close();                     // 20261029 ZJH 对端还没回 HelloAck 就断了
            master.poll(nNow);               // 20261029 ZJH 看到断了：进退避
            REQUIRE(master.state() == SessionState::Connecting);
            const qint64 nNext = master.nextAttemptUs();   // 20261029 ZJH 下一次尝试的时刻
            vecGaps.push_back(nNext - nNow);               // 20261029 ZJH 这一次等了多久
            nNow = nNext;                                  // 20261029 ZJH 到点
            wire.toB.clear();                // 20261029 ZJH 主机发过去的 Hello 不管
            master.poll(nNow);               // 20261029 ZJH 重连：TCP 又通了，重发 Hello
            REQUIRE(master.state() == SessionState::Handshaking);
        }
        INFO(vecGaps[0] << " " << vecGaps[1] << " " << vecGaps[2]);
        CHECK(vecGaps[0] == 200'000);        // 20261029 ZJH 断一次就翻倍（原来永远 100 ms）
        CHECK(vecGaps[1] == 400'000);
        CHECK(vecGaps[2] == 800'000);
        CHECK(vecGaps.last() == 5'000'000);  // 20261029 ZJH 封顶
        // 20261029 ZJH 终于握手成了：退避归位；之后再断（在线时断开）不翻倍，起点 100 ms 后就重连
        HelloAckMsg ack;                     // 20261029 ZJH 对端的握手应答（版本与本端一致）
        ack.nProtocolVersion = cfg.hello.nProtocolVersion;
        ack.strSoftwareVersion = cfg.hello.strSoftwareVersion;
        ack.strHalconVersion = cfg.hello.strHalconVersion;
        LinkFrame fAck;                      // 20261029 ZJH 装成一帧
        fAck.type = LinkMsgType::HelloAck;
        fAck.nSeq = 1;
        fAck.payload = ack.toPayload();
        wire.toA.append(encodeFrame(fAck));  // 20261029 ZJH 应答到了
        master.poll(nNow);                   // 20261029 ZJH 上线
        REQUIRE(master.state() == SessionState::Online);
        pT->close();                         // 20261029 ZJH 在线时断了（网线抖一下）
        master.poll(nNow);                   // 20261029 ZJH 看到断了：进退避
        REQUIRE(master.state() == SessionState::Connecting);
        CHECK(master.nextAttemptUs() - nNow == 100'000);   // 20261029 ZJH 在线后断开：照起点快重连，不翻倍
    }
    SUBCASE("从机：收到 Hello、回 HelloAck 时断了") {
        FakeWire wire;                       // 20261029 ZJH 一条线
        LinkSession slave(slaveCfg(), std::make_unique<FakeTransport>(&wire, false));   // 20261029 ZJH 从机（退避同缺省：100 ms 起）
        REQUIRE(slave.start(0, nullptr));    // 20261029 ZJH 开着等主机的 Hello
        LinkFrame fHello;                    // 20261029 ZJH 主机的 Hello（版本、口令都对得上）
        fHello.type = LinkMsgType::Hello;
        fHello.nSeq = 1;
        fHello.payload = masterCfg().hello.toPayload();
        wire.toB.append(encodeFrame(fHello));   // 20261029 ZJH Hello 到了
        wire.bBreakOnWrite = true;           // 20261029 ZJH 回 HelloAck 时断了
        slave.poll(0);                       // 20261029 ZJH 收 Hello、回 HelloAck 失败
        REQUIRE(slave.state() == SessionState::Connecting);
        CHECK(slave.nextAttemptUs() == 200'000);   // 20261029 ZJH 翻倍（原来 100 ms）
    }
}
