// 20260927 ZJH ③ P2（对照猫头鹰「试跑时输出默认只预览，外加一个开关」）：试跑校验件 CommDryRun 与试跑自有真通道池。
//
// 校验件的全部价值在于「与产线一字不差」——所以每条报错都拿**真通道**的报错逐字对照，而不是对照一句写死的字符串：
// 从站用一个起来了的真 CommPool（监听 port 0），主站用假 PLC 当对端。套壳后的上线字节也拿真服务端收到的字节对照。
// 试跑自有池：只建能主动去连的主站，写入要真落到假 PLC 的寄存器上
#include <doctest/doctest.h>

#include "CommConfig.h"
#include "CommDryRun.h"
#include "CommPool.h"
#include "FakePlc.h"
#include "TrialCommAdapter.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>

using namespace quartz;
using namespace quartz::comm;

namespace {

ChannelConfig slaveChannel(const QString& strName, int nRegs) {
    ChannelConfig c;
    c.strName = strName;
    c.bSlave = true;
    c.strTransport = QStringLiteral("tcpServer");
    c.nPort = 0;   // 让 OS 挑端口：用例并行跑时不撞占用
    c.nRegisterSize = nRegs;
    return c;
}

ChannelConfig masterChannel(const QString& strName, quint16 nPort, const QString& strProtocol = QStringLiteral("modbusTcp")) {
    ChannelConfig c;
    c.strName = strName;
    c.strTransport = QStringLiteral("tcpClient");
    c.strHost = QStringLiteral("127.0.0.1");
    c.nPort = nPort;
    c.strProtocol = strProtocol;
    return c;
}

}   // namespace

TEST_CASE("③ 试跑校验件: 从站——越界、从站不发字节、查不到通道都与真通道逐字一致；空写成功") {
    CommConfig cfg;
    cfg.channels << slaveChannel(QStringLiteral("s1"), 64);
    CommPool pool;   // 真通道（起来的）当对照
    QString strErr;
    REQUIRE(pool.build(cfg, &strErr));
    REQUIRE_MESSAGE(pool.startAll(&strErr), strErr.toStdString());
    CommDryRun dry;
    dry.build(cfg);

    const QVector<quint16> vecTen(10, 1);   // 地址 60 起写 10 个：越过 64 字的映像
    QString strReal, strDry;
    CHECK_FALSE(pool.writeWords(QStringLiteral("s1"), 60, vecTen, &strReal));
    CHECK_FALSE(dry.checkWrite(QStringLiteral("s1"), 60, vecTen, &strDry));
    CHECK(strDry == strReal);
    CHECK_FALSE(pool.sendBytes(QStringLiteral("s1"), QByteArray("x"), &strReal));
    QByteArray wire;
    CHECK_FALSE(dry.checkSend(QStringLiteral("s1"), QByteArray("x"), &wire, &strDry));
    CHECK(strDry == strReal);
    QVector<quint16> vecOut;
    CHECK_FALSE(pool.readWords(QStringLiteral("s1"), 60, 10, &vecOut, &strReal));
    CHECK_FALSE(dry.checkRead(QStringLiteral("s1"), 60, 10, &strDry));
    CHECK(strDry == strReal);
    CHECK_FALSE(pool.writeWords(QStringLiteral("zz"), 0, {1}, &strReal));
    CHECK_FALSE(dry.hasChannel(QStringLiteral("zz"), &strDry));
    CHECK(strDry == strReal);   // 「通道 zz 不存在，本方案有：s1」
    CHECK(dry.checkWrite(QStringLiteral("s1"), 0, {}, &strDry));   // 空写：产线直接成功
    CHECK(dry.checkWrite(QStringLiteral("s1"), 0, {1, 2}, &strDry));
    pool.stopAll();

    // comm 段为空：产线的装配器照样注入一个空池，报「没有定义任何通道」——不是「未配置通信」
    CommPool poolEmpty;
    REQUIRE(poolEmpty.build(CommConfig{}, &strErr));
    CommDryRun dryEmpty;
    dryEmpty.build(CommConfig{});
    CHECK_FALSE(poolEmpty.writeWords(QStringLiteral("plc1"), 0, {1}, &strReal));
    CHECK_FALSE(dryEmpty.hasChannel(QStringLiteral("plc1"), &strDry));
    CHECK(strDry == strReal);
    CHECK(strDry.contains(QStringLiteral("没有定义任何通道")));
}

TEST_CASE("③ 试跑校验件: 主站——字数超协议上限编不出报文、读数量不为正，文案与真通道逐字一致") {
    test::FakePlc plc(test::FakePlc::Dialect::ModbusTcp);
    QString strErr;
    REQUIRE_MESSAGE(plc.listen(&strErr), strErr.toStdString());
    CommConfig cfg;
    cfg.channels << masterChannel(QStringLiteral("m1"), plc.port());
    CommPool pool;
    REQUIRE(pool.build(cfg, &strErr));
    REQUIRE_MESSAGE(pool.startAll(&strErr), strErr.toStdString());
    CommDryRun dry;
    dry.build(cfg);

    const QVector<quint16> vecMany(200, 1);   // Modbus FC16 一次最多 123 个字
    QString strReal, strDry;
    CHECK_FALSE(pool.writeWords(QStringLiteral("m1"), 0, vecMany, &strReal));
    CHECK_FALSE(dry.checkWrite(QStringLiteral("m1"), 0, vecMany, &strDry));
    CHECK(strDry == strReal);
    QVector<quint16> vecOut;
    CHECK_FALSE(pool.readWords(QStringLiteral("m1"), 0, 0, &vecOut, &strReal));
    CHECK_FALSE(dry.checkRead(QStringLiteral("m1"), 0, 0, &strDry));
    CHECK(strDry == strReal);
    CHECK_FALSE(pool.readWords(QStringLiteral("m1"), 0, 200, &vecOut, &strReal));
    CHECK_FALSE(dry.checkRead(QStringLiteral("m1"), 0, 200, &strDry));
    CHECK(strDry == strReal);
    // 编得出来的：两边都成功（真通道真写进了假 PLC）
    CHECK(pool.writeWords(QStringLiteral("m1"), 3, {9}, &strReal));
    CHECK(dry.checkWrite(QStringLiteral("m1"), 3, {9}, &strDry));
    CHECK(plc.peek(3, 1) == QVector<quint16>{9});
    // 主站空载荷：直接成功、没有上线字节
    QByteArray wire("stale");
    CHECK(dry.checkSend(QStringLiteral("m1"), QByteArray(), &wire, &strDry));
    CHECK(wire.isEmpty());
    pool.stopAll();
    plc.stop();
}

TEST_CASE("③ 试跑校验件: ASCII 通道套壳后的上线字节，与真服务端收到的逐字节一致") {
    QTcpServer srv;   // 收报文的服务端
    REQUIRE(srv.listen(QHostAddress::LocalHost, 0));
    QByteArray received;
    QObject::connect(&srv, &QTcpServer::newConnection, &srv, [&srv, &received] {
        QTcpSocket* pPeer = srv.nextPendingConnection();
        QObject::connect(pPeer, &QTcpSocket::readyRead, pPeer, [pPeer, &received] { received += pPeer->readAll(); });
    });
    ChannelConfig c = masterChannel(QStringLiteral("up"), srv.serverPort(), QStringLiteral("ascii"));
    c.ascii.strStart = QByteArrayLiteral("\x02");   // 起始符 STX
    c.ascii.strEnd = QByteArrayLiteral("\r");       // 结束符 CR
    c.ascii.checksum = AsciiTemplateOptions::Checksum::Bcc;   // 带校验：套壳不是恒等
    CommConfig cfg;
    cfg.channels << c;
    CommPool pool;
    QString strErr;
    REQUIRE(pool.build(cfg, &strErr));
    REQUIRE_MESSAGE(pool.startAll(&strErr), strErr.toStdString());
    CommDryRun dry;
    dry.build(cfg);
    QByteArray wire;
    REQUIRE(dry.checkSend(QStringLiteral("up"), QByteArray("OK,1.5"), &wire, &strErr));
    CHECK(wire != QByteArray("OK,1.5"));   // 真的套了壳
    REQUIRE(pool.sendBytes(QStringLiteral("up"), QByteArray("OK,1.5"), &strErr));
    QElapsedTimer t;   // 等字节到（必须给时间：机器忙时空转几下收不全）
    t.start();
    while (received.size() < wire.size() && t.elapsed() < 3000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(5);
    }
    CHECK(received == wire);
    pool.stopAll();
}

TEST_CASE("③ 试跑校验件: 真发资格——tcpClient / serial 主站能，从站与监听型主站不能并说清楚；comm 段有误每个调用都报") {
    ChannelConfig serial = masterChannel(QStringLiteral("m2"), 0, QStringLiteral("modbusRtu"));
    serial.strTransport = QStringLiteral("serial");
    ChannelConfig listening = masterChannel(QStringLiteral("m3"), 0);
    listening.strTransport = QStringLiteral("tcpServer");
    CommConfig cfg;
    cfg.channels << masterChannel(QStringLiteral("m1"), 1) << serial << slaveChannel(QStringLiteral("s1"), 16) << listening;
    CommDryRun dry;
    dry.build(cfg);
    QString strWhy;
    CHECK(dry.liveCapable(QStringLiteral("m1"), &strWhy));
    CHECK(dry.liveCapable(QStringLiteral("m2"), &strWhy));
    CHECK_FALSE(dry.liveCapable(QStringLiteral("s1"), &strWhy));
    CHECK(strWhy.contains(QStringLiteral("从站")));
    CHECK_FALSE(dry.liveCapable(QStringLiteral("m3"), &strWhy));
    CHECK(strWhy.contains(QStringLiteral("监听型主站")));
    CHECK(dry.channelNames() == QStringList({QStringLiteral("m1"), QStringLiteral("m2"), QStringLiteral("s1"), QStringLiteral("m3")}));
    // comm 段解析失败：之后每个调用都报同一个原因
    const std::shared_ptr<ui::ICommDryRun> pBad = app::makeCommDryRun(QJsonObject{{QStringLiteral("channels"), QStringLiteral("不是数组")}});
    QString strErr;
    CHECK_FALSE(pBad->hasChannel(QStringLiteral("m1"), &strErr));
    CHECK(strErr.startsWith(QStringLiteral("方案 comm 段有误：")));
    // comm 段为空：零通道，报产线原文
    const std::shared_ptr<ui::ICommDryRun> pEmpty = app::makeCommDryRun(QJsonObject{});
    CHECK_FALSE(pEmpty->hasChannel(QStringLiteral("m1"), &strErr));
    CHECK(strErr.contains(QStringLiteral("没有定义任何通道")));
}

TEST_CASE("③ 试跑自有池: 只建能主动去连的主站；写入真落到假 PLC；状态点名没连上的") {
    test::FakePlc plc(test::FakePlc::Dialect::ModbusTcp);
    QString strErr;
    REQUIRE_MESSAGE(plc.listen(&strErr), strErr.toStdString());
    // 主站 m1 连假 PLC；从站 s1、监听型主站 m3 不该进试跑池（开监听会与产线抢端口）。m3 的端口只为过配置校验（主站不收 0），
    // 它不进试跑池、从不监听
    const QJsonObject comm = QJsonDocument::fromJson(QStringLiteral(R"({"channels":[
        {"name":"m1","kind":"master","transport":{"type":"tcpClient","host":"127.0.0.1","port":%1,"connectTimeoutMs":9000},
         "protocol":{"type":"modbusTcp"}},
        {"name":"s1","kind":"slave","transport":{"type":"tcpServer","port":0},"protocol":{"type":"modbusTcp"},"registerSize":16},
        {"name":"m3","kind":"master","transport":{"type":"tcpServer","port":50999},"protocol":{"type":"modbusTcp"}}]})")
                                                             .arg(plc.port())
                                                             .toUtf8())
                                  .object();
    const std::shared_ptr<CommPool> pPool = app::openTrialLivePool(comm, &strErr);
    REQUIRE_MESSAGE(pPool != nullptr, strErr.toStdString());
    CHECK(pPool->channelNames() == QStringList{QStringLiteral("m1")});
    REQUIRE(pPool->writeWords(QStringLiteral("m1"), 5, {42}, &strErr));
    CHECK(plc.peek(5, 1) == QVector<quint16>{42});
    bool bAll = false;
    CHECK(app::trialLivePoolStatus(*pPool, &bAll) == QStringLiteral("主站 1 条 / 已连 1 条"));
    CHECK(bAll);
    pPool->stopAll();
    plc.stop();
    // 只有从站：没有能真发的通道
    const QJsonObject slaveOnly = QJsonDocument::fromJson(QByteArray(R"({"channels":[
        {"name":"s1","kind":"slave","transport":{"type":"tcpServer","port":0},"protocol":{"type":"modbusTcp"},"registerSize":16}]})"))
                                      .object();
    CHECK(app::openTrialLivePool(slaveOnly, &strErr) == nullptr);
    CHECK(strErr.contains(QStringLiteral("没有能主动去连的主站通道")));
    // 连不上的主站：池照样建起来（PLC 后上电是常态），状态里点名
    const QJsonObject down = QJsonDocument::fromJson(QByteArray(R"({"channels":[
        {"name":"m9","kind":"master","transport":{"type":"tcpClient","host":"127.0.0.1","port":1,"connectTimeoutMs":200},
         "protocol":{"type":"modbusTcp"}}]})"))
                                 .object();
    const std::shared_ptr<CommPool> pDown = app::openTrialLivePool(down, &strErr);
    REQUIRE_MESSAGE(pDown != nullptr, strErr.toStdString());
    CHECK(app::trialLivePoolStatus(*pDown, &bAll).contains(QStringLiteral("未连：m9")));
    CHECK_FALSE(bAll);
    pDown->stopAll();
}
