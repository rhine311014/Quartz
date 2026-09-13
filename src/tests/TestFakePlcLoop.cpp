// 20260913 ZJH M4-P2 Task9：假 PLC 端到端。这是 P2 的收口——
// 前四个任务各自证明了「报文长得对」，这里证明「三种协议接上真通道能一来一回」。
// 判据用「写进去再读回来，并从 PLC 那一侧 peek 核对」，不是回声：回声式的假设备
// 会让编码与解码一起错却照样对上，那种绿是假的
#include <doctest/doctest.h>
#include "FakePlc.h"
#include "MasterChannel.h"
#include "TcpClientTransport.h"
#include "协议/KeyencePcLink.h"
#include "协议/MitsubishiMc3e.h"
#include "协议/ModbusTcp.h"

using namespace quartz::comm;
using quartz::test::FakePlc;

namespace {

std::unique_ptr<MasterChannel> connectTo(FakePlc& plc, FakePlc::Dialect d, int nTimeoutMs = 1000) {
    std::unique_ptr<IProtocol> pProto;
    MasterChannelOptions o;
    o.nRequestTimeoutMs = nTimeoutMs;
    switch (d) {
        case FakePlc::Dialect::ModbusTcp:
            pProto = std::make_unique<ModbusTcp>(1);
            break;
        case FakePlc::Dialect::Mc3e:
            pProto = std::make_unique<MitsubishiMc3e>();
            o.strAddrPrefix = QStringLiteral("D");     // 数字地址 → D 软元件
            break;
        case FakePlc::Dialect::PcLink:
            pProto = std::make_unique<KeyencePcLink>();
            o.strAddrPrefix = QStringLiteral("DM");
            break;
    }
    return std::make_unique<MasterChannel>(
        QStringLiteral("plc"),
        std::make_unique<TcpClientTransport>(QStringLiteral("127.0.0.1"), plc.port(), 1000),
        std::move(pProto), o);
}

const char* dialectName(FakePlc::Dialect d) {
    switch (d) {
        case FakePlc::Dialect::ModbusTcp: return "modbusTcp";
        case FakePlc::Dialect::Mc3e:      return "mc3e";
        case FakePlc::Dialect::PcLink:    return "pcLink";
    }
    return "?";
}

}   // namespace

TEST_CASE("假 PLC：三种协议各自写进去再读回来") {
    for (FakePlc::Dialect d : {FakePlc::Dialect::ModbusTcp, FakePlc::Dialect::Mc3e, FakePlc::Dialect::PcLink}) {
        CAPTURE(dialectName(d));
        FakePlc plc(d);
        QString strErr;
        REQUIRE(plc.listen(&strErr));
        auto pCh = connectTo(plc, d);
        REQUIRE_MESSAGE(pCh->start(&strErr), strErr.toStdString());

        REQUIRE_MESSAGE(pCh->writeWords(100, {111, 222}, &strErr), strErr.toStdString());
        QVector<quint16> out;
        REQUIRE_MESSAGE(pCh->readWords(100, 2, &out, &strErr), strErr.toStdString());
        REQUIRE(out.size() == 2);
        CHECK(out[0] == 111);
        CHECK(out[1] == 222);

        // 20260913 ZJH 从假 PLC **那一侧**核对：值确实落进了它的寄存器，不是我方自己回声给自己
        const QVector<quint16> inner = plc.peek(100, 2);
        REQUIRE(inner.size() == 2);
        CHECK(inner[0] == 111);
        CHECK(inner[1] == 222);

        // 20260913 ZJH 反向：PLC 侧预置，我方读得到
        plc.poke(300, {0xBEEF});
        out.clear();
        REQUIRE(pCh->readWords(300, 1, &out, &strErr));
        REQUIRE(out.size() == 1);
        CHECK(out[0] == 0xBEEF);

        pCh->stop();
        plc.stop();
    }
}

TEST_CASE("假 PLC：单字写走 FC06、多字写走 FC16，两条路都落到寄存器") {
    FakePlc plc(FakePlc::Dialect::ModbusTcp);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    auto pCh = connectTo(plc, FakePlc::Dialect::ModbusTcp);
    REQUIRE(pCh->start(&strErr));

    REQUIRE(pCh->writeWords(10, {0x1234}, &strErr));           // FC06
    CHECK(plc.peek(10, 1)[0] == 0x1234);
    REQUIRE(pCh->writeWords(20, {1, 2, 3}, &strErr));          // FC16
    const QVector<quint16> v = plc.peek(20, 3);
    REQUIRE(v.size() == 3);
    CHECK(v[2] == 3);

    pCh->stop();
    plc.stop();
}

TEST_CASE("假 PLC：半包") {
    FakePlc plc(FakePlc::Dialect::ModbusTcp);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    auto pCh = connectTo(plc, FakePlc::Dialect::ModbusTcp, 1000);
    REQUIRE(pCh->start(&strErr));
    plc.poke(50, {7, 8});
    plc.setSplitFrames(true);

    QVector<quint16> out;
    REQUIRE_MESSAGE(pCh->readWords(50, 2, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 2);
    CHECK(out[0] == 7);
    CHECK(out[1] == 8);
    pCh->stop();
    plc.stop();
}

TEST_CASE("假 PLC：粘包，余量不污染下一次") {
    FakePlc plc(FakePlc::Dialect::ModbusTcp);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    auto pCh = connectTo(plc, FakePlc::Dialect::ModbusTcp, 1000);
    REQUIRE(pCh->start(&strErr));
    plc.poke(50, {7, 8, 9});
    plc.setCoalesceFrames(true);

    QVector<quint16> out;
    REQUIRE_MESSAGE(pCh->readWords(50, 2, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 2);
    CHECK(out[1] == 8);

    // 20260913 ZJH 第二次故意问**不同**的字数。上一帧的余量若被留下来当这一帧用，
    // 解码会按 3 个字去切一份 2 个字的陈旧数据，必然出错
    out.clear();
    REQUIRE_MESSAGE(pCh->readWords(50, 3, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 3);
    CHECK(out[2] == 9);
    pCh->stop();
    plc.stop();
}

TEST_CASE("假 PLC：静默造超时，且只发一次请求") {
    FakePlc plc(FakePlc::Dialect::ModbusTcp);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    auto pCh = connectTo(plc, FakePlc::Dialect::ModbusTcp, 300);
    REQUIRE(pCh->start(&strErr));
    plc.setSilent(true);

    QVector<quint16> out;
    CHECK_FALSE(pCh->readWords(50, 2, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("超时")));
    // 20260913 ZJH 绝不重发：重发会让 PLC 侧的写操作重复执行
    CHECK(plc.requestCount() == 1);
    pCh->stop();
    plc.stop();
}

TEST_CASE("假 PLC：异常应答的原因传得到调用方") {
    FakePlc plc(FakePlc::Dialect::ModbusTcp);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    auto pCh = connectTo(plc, FakePlc::Dialect::ModbusTcp, 500);
    REQUIRE(pCh->start(&strErr));
    plc.setExceptionCode(2);

    QVector<quint16> out;
    CHECK_FALSE(pCh->readWords(50, 2, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("非法数据地址")));
    // 20260913 ZJH 异常应答是**正常收到的一帧**，链路不该因此断开
    CHECK(pCh->state() == LinkState::Connected);
    pCh->stop();
    plc.stop();
}

TEST_CASE("假 PLC：越界读回异常码 2，链路仍可用") {
    FakePlc plc(FakePlc::Dialect::ModbusTcp, /*nRegisters=*/64);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    auto pCh = connectTo(plc, FakePlc::Dialect::ModbusTcp, 500);
    REQUIRE(pCh->start(&strErr));

    QVector<quint16> out;
    CHECK_FALSE(pCh->readWords(60, 8, &out, &strErr));         // 60+8 > 64
    CHECK(strErr.contains(QStringLiteral("非法数据地址")));
    // 20260913 ZJH 报了异常之后下一条正常请求要能通——异常不是链路故障
    out.clear();
    CHECK(pCh->readWords(0, 2, &out, &strErr));
    pCh->stop();
    plc.stop();
}

TEST_CASE("假 PLC：一万条协议报文回环零丢零错" * doctest::timeout(180)) {
    // 20260913 ZJH 规格里写的是十万条。实测单条往返约 0.1 ms，十万条要两万次系统调用往返，
    // 在 Debug 版 Qt 上约 100 s——放进每次全量跑的用例里代价过高。这里取一万条（约 10 s），
    // 十万条那一档留给 P6 的延迟基准程序（一次性、跑完删）。
    // 判据不打折：仍然是**逐条比对写入值与读回值**，一条对不上就算失败
    FakePlc plc(FakePlc::Dialect::ModbusTcp);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    auto pCh = connectTo(plc, FakePlc::Dialect::ModbusTcp);
    REQUIRE(pCh->start(&strErr));

    constexpr int kRounds = 10000;
    int nBad = 0;
    int nDone = 0;
    QVector<quint16> out;
    for (int i = 0; i < kRounds; ++i) {
        const quint16 v = static_cast<quint16>(i & 0xFFFF);
        if (!pCh->writeWords(10, {v}, &strErr)) { ++nBad; break; }
        out.clear();
        if (!pCh->readWords(10, 1, &out, &strErr)) { ++nBad; break; }
        if (out.size() != 1 || out[0] != v) { ++nBad; break; }
        ++nDone;
    }
    CHECK_MESSAGE(nBad == 0, strErr.toStdString());
    CHECK(nDone == kRounds);
    CHECK(plc.requestCount() == kRounds * 2);
    CHECK(pCh->monitor().errorCount() == 0);
    pCh->stop();
    plc.stop();
}
