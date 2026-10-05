// 20261005 ZJH BetterVision 对位复刻 P1-2（A 阶段 第 3、6 条）：UDP 传输（BV 协议号 36 = 三菱 MC 3E 二进制走 UDP）。
// 对端用 FakePlc 的 UDP 形态（每个数据报一笔请求、应答发回来源），端口由 OS 挑。
// 判据：G2 #1 / #2 的帧经 UDP 逐字节一致；写进去再从 PLC 那一侧 peek 核对（不是回声）；迟到数据报在下一笔发送前被丢掉；
// 不应答按 Timeout 分类且只发一次；配置 transport.type = "udp" 往返、通道池建得出、试跑可真发
#include <doctest/doctest.h>
#include "CommConfig.h"
#include "CommDryRun.h"
#include "CommErrorKind.h"
#include "CommPool.h"
#include "FakePlc.h"
#include "MasterChannel.h"
#include "UdpTransport.h"
#include "协议/MitsubishiMc3e.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThread>
#include <string>

using namespace quartz::comm;
using quartz::test::FakePlc;

namespace {

// 20261005 ZJH 分类名转 std::string（doctest 对 const char* 打地址）
std::string kindName(CommErrorKind eKind) { return commErrorKindName(eKind); }

// 20261005 ZJH 一条接到 FakePlc（UDP 形态）的 MC 3E 主站通道，地址前缀 D
std::unique_ptr<MasterChannel> udpMc3eChannel(FakePlc& plc, int nTimeoutMs = 500) {
    MasterChannelOptions o;
    o.nRequestTimeoutMs = nTimeoutMs;
    o.strAddrPrefix = QStringLiteral("D");
    return std::make_unique<MasterChannel>(
        QStringLiteral("bv_udp"),
        std::make_unique<UdpTransport>(QStringLiteral("127.0.0.1"), plc.port(), 1000),
        std::make_unique<MitsubishiMc3e>(), o);
}

}   // namespace

TEST_CASE("S-FRM-01 协议 36：UDP 上的 MC 3E 写进去再读回来，值落在 PLC 那一侧") {
    FakePlc plc(FakePlc::Dialect::Mc3e, 2048);
    QString strErr;
    REQUIRE_MESSAGE(plc.listenUdp(&strErr), strErr.toStdString());
    REQUIRE(plc.port() != 0);
    auto pCh = udpMc3eChannel(plc);
    REQUIRE_MESSAGE(pCh->start(&strErr), strErr.toStdString());
    CHECK(pCh->state() == LinkState::Connected);   // UDP 的「连上」只是 socket 就绪
    CHECK(pCh->maxWordsPerRequest() == 960);

    REQUIRE_MESSAGE(pCh->writeWords(264, {5103, 0, 8747, 0, 4932, 0}, &strErr), strErr.toStdString());
    const QVector<quint16> inner = plc.peek(264, 6);   // 从 PLC 那一侧核对
    REQUIRE(inner.size() == 6);
    CHECK(inner[0] == 5103);
    CHECK(inner[2] == 8747);
    CHECK(inner[4] == 4932);
    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::Timeout;
    REQUIRE_MESSAGE(pCh->readWords(264, 6, &out, &strErr, &eKind), strErr.toStdString());
    CHECK(kindName(eKind) == "None");
    REQUIRE(out.size() == 6);
    CHECK(out[2] == 8747);
    pCh->stop();
    plc.stop();
}

TEST_CASE("S-FRM-03 G2 #1 / #2 经 UDP 逐字节一致：读 D200 起 14 个字") {
    FakePlc plc(FakePlc::Dialect::Mc3e, 2048);
    QString strErr;
    REQUIRE(plc.listenUdp(&strErr));
    // 20261005 ZJH G2 #2 的块：[1, 26(FOBC), 5, 1, 0, 0, 1]，每个双字低字在前
    plc.poke(200, {1, 0, 26, 0, 5, 0, 1, 0, 0, 0, 0, 0, 1, 0});
    auto pCh = udpMc3eChannel(plc);
    REQUIRE(pCh->start(&strErr));
    QVector<quint16> out;
    REQUIRE_MESSAGE(pCh->readWords(200, 14, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 14);
    CHECK(out[2] == 26);
    CHECK(out[12] == 1);

    const QList<QByteArray> req = plc.requestLog();
    const QList<QByteArray> resp = plc.responseLog();
    REQUIRE(req.size() == 1);
    REQUIRE(resp.size() == 1);
    // 20261005 ZJH G2 #1 原文（05 §12）：一个数据报就是一整帧
    CHECK(FakePlc::printable(req[0]) == QStringLiteral("50 00 00 FF FF 03 00 0C 00 10 00 01 04 00 00 C8 00 00 A8 0E 00"));
    // 20261005 ZJH G2 #2 原文：结束码 0、数据长 0x1E
    CHECK(FakePlc::printable(resp[0]) == QStringLiteral("D0 00 00 FF FF 03 00 1E 00 00 00 01 00 00 00 1A 00 00 00 05 00 00 00 "
                                                        "01 00 00 00 00 00 00 00 00 00 00 00 01 00 00 00"));
    pCh->stop();
    plc.stop();
}

TEST_CASE("S-FRM-05 UDP：迟到的重复数据报在下一笔发送前被丢掉，不会被当成下一笔的应答") {
    FakePlc plc(FakePlc::Dialect::Mc3e, 1024);
    QString strErr;
    REQUIRE(plc.listenUdp(&strErr));
    plc.poke(100, {0x1111});
    plc.setLateDuplicateMs(40);   // 每笔应答 40 ms 后再来一遍
    auto pCh = udpMc3eChannel(plc);
    REQUIRE(pCh->start(&strErr));
    QVector<quint16> out;
    REQUIRE(pCh->readWords(100, 1, &out, &strErr));
    REQUIRE(out.size() == 1);
    CHECK(out[0] == 0x1111);
    QThread::msleep(150);         // 等迟到的那份到达本机
    plc.poke(100, {0x2222});      // PLC 侧的值变了
    out.clear();
    REQUIRE_MESSAGE(pCh->readWords(100, 1, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 1);
    CHECK(out[0] == 0x2222);      // 不清接收队列的话这里读到的是迟到的 0x1111
    pCh->stop();
    plc.stop();
}

TEST_CASE("S-FRM-05 UDP：PLC 不应答按 Timeout 分类，且只发一次（寄存器协议不重发）") {
    FakePlc plc(FakePlc::Dialect::Mc3e, 1024);
    QString strErr;
    REQUIRE(plc.listenUdp(&strErr));
    plc.setSilent(true);
    auto pCh = udpMc3eChannel(plc, 300);
    REQUIRE(pCh->start(&strErr));
    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 2, &out, &strErr, &eKind));
    CHECK(kindName(eKind) == "Timeout");
    QThread::msleep(100);               // 给可能的重发留出时间，再数
    CHECK(plc.requestCount() == 1);
    pCh->stop();
    plc.stop();
}

TEST_CASE("S-FRM-01 UDP 传输：open 不发任何报文；未打开时收发报错；关两次不崩") {
    FakePlc plc(FakePlc::Dialect::Mc3e, 64);
    QString strErr;
    REQUIRE(plc.listenUdp(&strErr));
    UdpTransport t(QStringLiteral("127.0.0.1"), plc.port(), 1000);
    CHECK_FALSE(t.isOpen());
    CHECK_FALSE(t.writeAll(QByteArrayLiteral("x"), 100, &strErr));   // 没开就发：报错不崩
    CHECK_FALSE(strErr.isEmpty());
    QByteArray buf;
    CHECK_FALSE(t.readAvailable(&buf, 50, &strErr));
    CHECK(t.discardInput() == 0);

    REQUIRE_MESSAGE(t.open(&strErr), strErr.toStdString());
    CHECK(t.isOpen());
    CHECK(t.state() == LinkState::Connected);
    CHECK(t.localPort() != 0);
    CHECK(t.open(&strErr));            // 幂等
    QThread::msleep(50);
    CHECK(plc.requestCount() == 0);    // UDP 的「连接」一个字节都不发

    // 20261005 ZJH 没人应答：读等满时限后报超时
    CHECK_FALSE(t.readAvailable(&buf, 80, &strErr));
    CHECK(strErr.contains(QStringLiteral("80")));
    t.close();
    t.close();                         // 幂等
    CHECK_FALSE(t.isOpen());
    CHECK(t.localPort() == 0);
    plc.stop();
}

TEST_CASE("S-FRM-01 配置：transport.type = udp 往返、缺主机装配期就拒、通道池建得出、试跑可真发") {
    FakePlc plc(FakePlc::Dialect::Mc3e, 1024);
    QString strErr;
    REQUIRE(plc.listenUdp(&strErr));
    const QString strJson = QStringLiteral(R"js({"channels":[{"name":"bv_ws1","kind":"master",
        "transport":{"type":"udp","host":"127.0.0.1","port":%1},
        "protocol":{"type":"mc3e"},"addrPrefix":"D","requestTimeoutMs":800}]})js").arg(plc.port());
    CommConfig cfg;
    REQUIRE_MESSAGE(CommConfig::fromJson(QJsonDocument::fromJson(strJson.toUtf8()).object(), &cfg, &strErr), strErr.toStdString());
    REQUIRE(cfg.channels.size() == 1);
    CHECK(cfg.channels[0].strTransport == QStringLiteral("udp"));
    CHECK(cfg.channels[0].nPort == plc.port());

    // 20261005 ZJH 往返：host / port 都写回
    const QJsonObject tr = cfg.toJson().value(QStringLiteral("channels")).toArray().at(0).toObject()
                               .value(QStringLiteral("transport")).toObject();
    CHECK(tr.value(QStringLiteral("type")).toString() == QStringLiteral("udp"));
    CHECK(tr.value(QStringLiteral("host")).toString() == QStringLiteral("127.0.0.1"));
    CHECK(tr.value(QStringLiteral("port")).toInt() == plc.port());

    // 20261005 ZJH 通道池按配置建 UDP 通道，经 abi 那一层写进 PLC
    CommPool pool;
    REQUIRE_MESSAGE(pool.build(cfg, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(pool.startAll(&strErr), strErr.toStdString());
    REQUIRE_MESSAGE(pool.writeWords(QStringLiteral("bv_ws1"), 250, {1, 0}, &strErr), strErr.toStdString());
    const QVector<quint16> inner = plc.peek(250, 2);
    REQUIRE(inner.size() == 2);
    CHECK(inner[0] == 1);
    pool.stopAll();

    // 20261005 ZJH 试跑：udp 主站归「主动去连」，可以真发
    CommDryRun dry;
    dry.build(cfg);
    QString strWhy;
    CHECK(dry.liveCapable(QStringLiteral("bv_ws1"), &strWhy));

    // 20261005 ZJH 缺主机：装配期就拒，文案带通道名
    const QByteArray bad = R"js({"channels":[{"name":"chNoHost","transport":{"type":"udp","port":5000},"protocol":{"type":"mc3e"}}]})js";
    CHECK_FALSE(CommConfig::fromJson(QJsonDocument::fromJson(bad).object(), &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("chNoHost")));
    CHECK(strErr.contains(QStringLiteral("host")));
    // 20261005 ZJH 从站不许用 udp（从站必须监听）
    const QByteArray slave = R"js({"channels":[{"name":"s","kind":"slave","transport":{"type":"udp","host":"127.0.0.1","port":5000}}]})js";
    CHECK_FALSE(CommConfig::fromJson(QJsonDocument::fromJson(slave).object(), &cfg, &strErr));
    plc.stop();
}
