// 20261005 ZJH BetterVision 对位复刻 P1-2（A 阶段 第 7 条）：FakePlc 新能力的自测。
// 夹具自己先得可信，后面的 golden 回放（S-FRM-06）、MMVA 到位（S-MV-02）、错误分类（S-FRM-05）才站得住。
// 这里用**裸 QTcpSocket** 当客户端（不经 MasterChannel），这样请求原文完全由用例决定，夹具的应答也原样看得见。
#include <doctest/doctest.h>
#include "FakePlc.h"
#include <QElapsedTimer>
#include <QHostAddress>
#include <QNetworkDatagram>
#include <QTcpSocket>
#include <QThread>
#include <QUdpSocket>
#include <atomic>
#include <memory>
#include <string>

using quartz::test::FakePlc;

namespace {

// 20261005 ZJH 裸 TCP 客户端：发一条请求，读到以 strEnd 结尾或超时为止（夹具在自己的线程里应答，这里阻塞等）
class RawClient {
public:
    bool connectTo(quint16 nPort) {
        m_sock.connectToHost(QHostAddress::LocalHost, nPort);   // 连夹具
        return m_sock.waitForConnected(1000);                   // 本机回环，1 s 足够
    }
    // 20261005 ZJH 发 req，收到以 strEnd 结尾的应答为止；nTimeoutMs 内没收全返回已收到的部分（可能为空）
    QByteArray ask(const QByteArray& req, const QByteArray& strEnd, int nTimeoutMs = 1000) {
        m_sock.write(req);                                      // 发请求
        m_sock.waitForBytesWritten(1000);
        return readUntil(strEnd, nTimeoutMs);
    }
    // 20261005 ZJH 只收不发：用来等迟到 / 延时的应答
    QByteArray readUntil(const QByteArray& strEnd, int nTimeoutMs) {
        QByteArray buf;                                         // 累积缓冲
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < nTimeoutMs) {
            if (!strEnd.isEmpty() && buf.endsWith(strEnd)) break;   // 收全了
            if (m_sock.bytesAvailable() > 0 || m_sock.waitForReadyRead(20)) buf += m_sock.readAll();
            if (m_sock.state() != QAbstractSocket::ConnectedState && m_sock.bytesAvailable() == 0) break;   // 对端断了
        }
        return buf;
    }
    bool connected() const { return m_sock.state() == QAbstractSocket::ConnectedState; }
    QTcpSocket& sock() { return m_sock; }

private:
    QTcpSocket m_sock;   // 只在用例线程里用
};

}   // namespace

TEST_CASE("S-FRM-02 夹具：PcLink 按 .H 后缀回 4 位大写十六进制，无后缀照旧回 5 位十进制，结束符可配") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.poke(100, {10, 0xEC78});
    RawClient c;
    REQUIRE(c.connectTo(plc.port()));
    // 20261005 ZJH 无后缀：原有口径，一字不变（5 位十进制，CR 结尾）
    CHECK(c.ask(QByteArrayLiteral("RDS DM100 2\r"), QByteArrayLiteral("\r")) == QByteArrayLiteral("00010 60536\r"));
    // 20261005 ZJH .H：BV 口径（4 位大写十六进制）
    CHECK(c.ask(QByteArrayLiteral("RDS DM00100.H 0002\r"), QByteArrayLiteral("\r")) == QByteArrayLiteral("000A EC78\r"));
    // 20261005 ZJH 写也按后缀解：.H 的 1388 是 5000
    CHECK(c.ask(QByteArrayLiteral("WRS DM00164.H 0002 1388 FFFF\r"), QByteArrayLiteral("\r")) == QByteArrayLiteral("OK\r"));
    const QVector<quint16> v = plc.peek(164, 2);
    REQUIRE(v.size() == 2);
    CHECK(v[0] == 5000);
    CHECK(v[1] == 0xFFFF);
    // 20261005 ZJH 结束符改成 CR LF；请求带 CR LF 也按一笔算（LF 不被当成下一笔）
    plc.setPcLinkTerminator(QByteArrayLiteral("\r\n"));
    CHECK(c.ask(QByteArrayLiteral("RDS DM00100.H 0001\r\n"), QByteArrayLiteral("\r\n")) == QByteArrayLiteral("000A\r\n"));
    CHECK(c.ask(QByteArrayLiteral("WRS DM00100.H 0001 0000\r\n"), QByteArrayLiteral("\r\n")) == QByteArrayLiteral("OK\r\n"));
    CHECK(plc.requestCount() == 5);   // 两笔 CR LF 请求各算一笔
    const QList<QByteArray> req = plc.requestLog();
    REQUIRE(req.size() == 5);
    CHECK(req[3] == QByteArrayLiteral("RDS DM00100.H 0001\r\n"));   // 请求原文含 LF
    // 20261005 ZJH 不支持的后缀（.D）回 E0
    CHECK(c.ask(QByteArrayLiteral("RDS DM00100.D 0001\r"), QByteArrayLiteral("\r\n")) == QByteArrayLiteral("E0\r\n"));
    plc.stop();
}

TEST_CASE("S-FRM-02 夹具：链路未开时除 CR 外一律回 E1，收到 CR 回 CC 并打开") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.poke(100, {7});
    plc.setLinkClosed(true);
    RawClient c;
    REQUIRE(c.connectTo(plc.port()));
    CHECK(c.ask(QByteArrayLiteral("RDS DM00100.H 0001\r"), QByteArrayLiteral("\r")) == QByteArrayLiteral("E1\r"));
    CHECK(c.ask(QByteArrayLiteral("WRS DM00100.H 0001 0001\r"), QByteArrayLiteral("\r")) == QByteArrayLiteral("E1\r"));
    CHECK(plc.peek(100, 1).value(0) == 7);   // 链路没开时写不进去
    CHECK(c.ask(QByteArrayLiteral("CR\r"), QByteArrayLiteral("\r")) == QByteArrayLiteral("CC\r"));
    CHECK(c.ask(QByteArrayLiteral("RDS DM00100.H 0001\r"), QByteArrayLiteral("\r")) == QByteArrayLiteral("0007\r"));
    plc.stop();
}

TEST_CASE("S-FRM-06 夹具：请求与应答原文按笔记录，clearLogs 清零") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    RawClient c;
    REQUIRE(c.connectTo(plc.port()));
    c.ask(QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r"), QByteArrayLiteral("\r"));
    c.ask(QByteArrayLiteral("RDS DM00100.H 0002\r"), QByteArrayLiteral("\r"));
    const QList<QByteArray> req = plc.requestLog();
    const QList<QByteArray> resp = plc.responseLog();
    REQUIRE(req.size() == 2);
    REQUIRE(resp.size() == 2);
    CHECK(req[0] == QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r"));
    CHECK(resp[0] == QByteArrayLiteral("OK\r"));
    CHECK(req[1] == QByteArrayLiteral("RDS DM00100.H 0002\r"));
    CHECK(resp[1] == QByteArrayLiteral("0000 0000\r"));
    CHECK(FakePlc::printable(req[0]) == QStringLiteral("WRS DM00100.H 0002 0000 0000\\r"));   // 控制符转义可读
    CHECK(FakePlc::printable(QByteArray::fromHex("5000FF")) == QStringLiteral("50 00 FF"));    // 二进制按十六进制
    plc.clearLogs();
    CHECK(plc.requestLog().isEmpty());
    CHECK(plc.responseLog().isEmpty());
    plc.stop();
}

TEST_CASE("S-FRM-06 夹具：回放吻合时按脚本逐笔应答、不碰寄存器") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.poke(100, {0x5555});   // 回放模式下寄存器不参与
    plc.setReplay({
        {QByteArrayLiteral("RDS DM00100.H 0014\r"),
         QByteArrayLiteral("0001 0000 000A 0000 0001 0000 0001 0000 0000 0000 0000 0000 0000 0000\r\n")},
        {QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r"), QByteArrayLiteral("OK\r\n")},
    });
    RawClient c;
    REQUIRE(c.connectTo(plc.port()));
    CHECK(c.ask(QByteArrayLiteral("RDS DM00100.H 0014\r"), QByteArrayLiteral("\r\n"))
          == QByteArrayLiteral("0001 0000 000A 0000 0001 0000 0001 0000 0000 0000 0000 0000 0000 0000\r\n"));
    CHECK(c.ask(QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r"), QByteArrayLiteral("\r\n")) == QByteArrayLiteral("OK\r\n"));
    CHECK(plc.replayConsumed() == 2);
    CHECK(plc.replayErrors().isEmpty());
    CHECK(plc.peek(100, 1).value(0) == 0x5555);   // 写请求没有落进寄存器
    plc.stop();
}

TEST_CASE("S-FRM-06 夹具：回放不符即记录并停止应答；多出的请求也记录") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.setReplay({{QByteArrayLiteral("RDS DM00100.H 0014\r"), QByteArrayLiteral("OK\r\n")}});
    RawClient c;
    REQUIRE(c.connectTo(plc.port()));
    // 20261005 ZJH 结束符差一个 LF 也算不符（逐字节比）
    CHECK(c.ask(QByteArrayLiteral("RDS DM00100.H 0014\r\n"), QByteArrayLiteral("\r\n"), 200).isEmpty());   // 不回
    const QStringList errs = plc.replayErrors();
    REQUIRE(errs.size() == 1);
    INFO(errs.join(QLatin1Char('\n')).toStdString());
    CHECK(errs[0].contains(QStringLiteral("RDS DM00100.H 0014\\r\\n")));   // 实收原文（转义后）
    CHECK(plc.replayConsumed() == 0);
    // 20261005 ZJH 之后一律不回，第一处不符留在记录里
    CHECK(c.ask(QByteArrayLiteral("RDS DM00100.H 0014\r"), QByteArrayLiteral("\r\n"), 200).isEmpty());
    CHECK(plc.replayErrors().size() == 1);

    // 20261005 ZJH 多出的请求：脚本走完之后再来一笔
    FakePlc plc2(FakePlc::Dialect::PcLink);
    REQUIRE(plc2.listen(&strErr));
    plc2.setReplay({{QByteArrayLiteral("CR\r"), QByteArrayLiteral("CC\r\n")}});
    RawClient c2;
    REQUIRE(c2.connectTo(plc2.port()));
    CHECK(c2.ask(QByteArrayLiteral("CR\r"), QByteArrayLiteral("\r\n")) == QByteArrayLiteral("CC\r\n"));
    CHECK(c2.ask(QByteArrayLiteral("RDS DM00100.H 0001\r"), QByteArrayLiteral("\r\n"), 200).isEmpty());
    REQUIRE(plc2.replayErrors().size() == 1);
    CHECK(plc2.replayErrors()[0].contains(QStringLiteral("超出")));
    plc.stop();
    plc2.stop();
}

TEST_CASE("S-MV-02 夹具：写入钩子 + 延时改寄存器，模拟 PLC 收到 MMVA 后走位、到位写指令块") {
    // 20261005 ZJH 双字分体：B=100。视觉写 B+50=1（触发）时若 B+52==3（MMVA），PLC 走位 80 ms 后在自己的块写
    // B+0=1、B+2=3、B+4=0（成功），并清 B+50（05 §7.4.2 PLC 侧契约）
    // 20261005 ZJH 钩子写入的目标必须声明在夹具（线程宿主）**之前**：用例中途 REQUIRE 失败时析构倒序，
    // 先析构夹具（停线程）再析构计数器，夹具线程不会碰到已析构的计数器
    std::atomic_int nHookCalls{0};   // 钩子被调了几次
    FakePlc plc(FakePlc::Dialect::PcLink, 512);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    FakePlc* pPlc = &plc;            // 钩子里改寄存器
    plc.setWriteHook([&nHookCalls, pPlc](int nAddr, const QVector<quint16>& words) {
        nHookCalls.fetch_add(1);
        if (nAddr != 150 || words.isEmpty() || words[0] != 1) return;     // 只关心视觉触发 B+50=1
        if (pPlc->peek(152, 1).value(0) != 3) return;                       // 不是 MMVA 就不动
        pPlc->poke(150, {0, 0});                                            // PLC 清 B+50
        pPlc->pokeAfter(80, 100, {1, 0, 3, 0, 0, 0});                       // 走位 80 ms 后到位
    });
    RawClient c;
    REQUIRE(c.connectTo(plc.port()));
    CHECK(c.ask(QByteArrayLiteral("WRS DM00164.H 0006 1388 0000 EC78 FFFF 0000 0000\r"), QByteArrayLiteral("\r")) == QByteArrayLiteral("OK\r"));
    CHECK(c.ask(QByteArrayLiteral("WRS DM00152.H 0002 0003 0000\r"), QByteArrayLiteral("\r")) == QByteArrayLiteral("OK\r"));
    CHECK(c.ask(QByteArrayLiteral("WRS DM00150.H 0002 0001 0000\r"), QByteArrayLiteral("\r")) == QByteArrayLiteral("OK\r"));
    CHECK(nHookCalls.load() == 3);
    CHECK(plc.peek(150, 1).value(0) == 0);   // 钩子在应答之前就跑完了
    // 20261005 ZJH 刚触发：还没到位
    CHECK(c.ask(QByteArrayLiteral("RDS DM00100.H 0006\r"), QByteArrayLiteral("\r")) == QByteArrayLiteral("0000 0000 0000 0000 0000 0000\r"));
    // 20261005 ZJH 轮询到位（上限 2 s，每 10 ms 一次——夹具自测，不照 BV 的 1 ms 节拍）
    QElapsedTimer t;
    t.start();
    QByteArray last;
    while (t.elapsed() < 2000) {
        last = c.ask(QByteArrayLiteral("RDS DM00100.H 0006\r"), QByteArrayLiteral("\r"));
        if (last == QByteArrayLiteral("0001 0000 0003 0000 0000 0000\r")) break;
        QThread::msleep(10);
    }
    CHECK(last == QByteArrayLiteral("0001 0000 0003 0000 0000 0000\r"));
    CHECK(t.elapsed() >= 50);   // 不是立即到位：延时生效
    plc.setWriteHook(nullptr);  // 取消钩子
    plc.stop();
}

TEST_CASE("S-FRM-05 夹具：第 N 笔失败——静默不回、拒绝回 E0、断开拔线；其余照常") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.failNth(2, FakePlc::FailKind::Silent);
    plc.failNth(3, FakePlc::FailKind::Nak);
    plc.failNth(5, FakePlc::FailKind::Drop);
    RawClient c;
    REQUIRE(c.connectTo(plc.port()));
    CHECK(c.ask(QByteArrayLiteral("RDS DM00100.H 0001\r"), QByteArrayLiteral("\r")) == QByteArrayLiteral("0000\r"));   // 第 1 笔
    CHECK(c.ask(QByteArrayLiteral("RDS DM00100.H 0001\r"), QByteArrayLiteral("\r"), 200).isEmpty());                 // 第 2 笔：静默
    CHECK(c.ask(QByteArrayLiteral("RDS DM00100.H 0001\r"), QByteArrayLiteral("\r")) == QByteArrayLiteral("E0\r"));   // 第 3 笔：拒绝
    CHECK(c.ask(QByteArrayLiteral("RDS DM00100.H 0001\r"), QByteArrayLiteral("\r")) == QByteArrayLiteral("0000\r"));   // 第 4 笔
    CHECK(c.ask(QByteArrayLiteral("RDS DM00100.H 0001\r"), QByteArrayLiteral("\r"), 500).isEmpty());                 // 第 5 笔：断开
    CHECK_FALSE(c.connected());
    CHECK(plc.requestCount() == 5);
    const QList<QByteArray> resp = plc.responseLog();
    REQUIRE(resp.size() == 5);
    CHECK(resp[1].isEmpty());   // 不回的记空
    CHECK(resp[2] == QByteArrayLiteral("E0\r"));
    plc.stop();
}

TEST_CASE("S-FRM-05 夹具：应答延时与迟到重复帧") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.poke(100, {0x00AB});
    plc.setResponseDelayMs(120);
    RawClient c;
    REQUIRE(c.connectTo(plc.port()));
    QElapsedTimer t;
    t.start();
    CHECK(c.ask(QByteArrayLiteral("RDS DM00100.H 0001\r"), QByteArrayLiteral("\r")) == QByteArrayLiteral("00AB\r"));
    CHECK(t.elapsed() >= 100);   // 延时生效（留 20 ms 定时器抖动余量）

    plc.setResponseDelayMs(0);
    plc.setLateDuplicateMs(60);
    CHECK(c.ask(QByteArrayLiteral("RDS DM00100.H 0001\r"), QByteArrayLiteral("\r")) == QByteArrayLiteral("00AB\r"));
    // 20261005 ZJH 60 ms 后同一应答再来一遍（不算一笔新请求、不进应答记录）
    CHECK(c.readUntil(QByteArrayLiteral("\r"), 1000) == QByteArrayLiteral("00AB\r"));
    CHECK(plc.requestCount() == 2);
    CHECK(plc.responseLog().size() == 2);
    plc.stop();
}

TEST_CASE("S-FRM-01 夹具：UDP 形态每个数据报一笔、应答发回来源") {
    FakePlc plc(FakePlc::Dialect::Mc3e, 512);
    QString strErr;
    REQUIRE(plc.listenUdp(&strErr));
    plc.poke(200, {0x1388});
    QUdpSocket udp;   // 用例线程里的裸 UDP 客户端
    REQUIRE(udp.bind(QHostAddress::LocalHost, 0));
    // 20261005 ZJH 读 D200 1 个字：50 00 | 00 | FF | FF 03 | 00 | 0C 00 | 10 00 | 01 04 | 00 00 | C8 00 00 | A8 | 01 00
    const QByteArray req = QByteArray::fromHex("500000FFFF03000C00100001040000C80000A80100");
    REQUIRE(udp.writeDatagram(req, QHostAddress::LocalHost, plc.port()) == req.size());
    QElapsedTimer t;
    t.start();
    while (!udp.hasPendingDatagrams() && t.elapsed() < 1000) udp.waitForReadyRead(20);
    REQUIRE(udp.hasPendingDatagrams());
    const QByteArray resp = udp.receiveDatagram().data();
    // 20261005 ZJH 应答：D0 00 00 FF FF 03 00 | 长 04 00 | 结束码 00 00 | 88 13（5000 小端）
    CHECK(FakePlc::printable(resp) == QStringLiteral("D0 00 00 FF FF 03 00 04 00 00 00 88 13"));
    CHECK(plc.requestCount() == 1);
    plc.stop();
}
