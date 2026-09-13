// 20260913 ZJH M4-P3 Task10/11：寄存器映像与从站通道。
//
// 从站用例一律用**一条自己写的主站通道当客户端**去连它。这是有意的：两边都是自家实现，
// 能互通才说明主从对同一份报文规格的理解一致。若从站另写一套解析器，两边一起错也照样"通过"。
//
// 最要紧的两条判据：
//   ① 一次 write 的 N 个字对读方是原子的（PLC 要么看到全旧要么看到全新，绝不半新半旧）；
//   ② 算子侧写映像不进网络——这是从站形态相对主站形态的全部价值。
#include <doctest/doctest.h>
#include "MasterChannel.h"
#include "RegisterImage.h"
#include "SlaveChannel.h"
#include "TcpClientTransport.h"
#include "协议/ModbusTcp.h"
#include <QElapsedTimer>
#include <QThread>
#include <atomic>

using namespace quartz::comm;

namespace {

std::unique_ptr<MasterChannel> masterTo(quint16 nPort, int nTimeoutMs = 1000) {
    MasterChannelOptions o;
    o.nRequestTimeoutMs = nTimeoutMs;
    return std::make_unique<MasterChannel>(
        QStringLiteral("m"),
        std::make_unique<TcpClientTransport>(QStringLiteral("127.0.0.1"), nPort, 1000),
        std::make_unique<ModbusTcp>(1), o);
}

SlaveChannelOptions slaveOpts(int nRegs = 128) {
    SlaveChannelOptions o;
    o.nPort = 0;                   // 让 OS 挑端口，用例不撞占用
    o.nRegisterSize = nRegs;
    return o;
}

}   // namespace

// ===================== RegisterImage =====================

TEST_CASE("寄存器映像：写进去读回来，未写过的是零") {
    RegisterImage img(64);
    CHECK(img.size() == 64);
    QString strErr;
    REQUIRE(img.write(10, {1, 2, 3}, &strErr));
    QVector<quint16> out;
    REQUIRE(img.read(10, 3, &out, &strErr));
    REQUIRE(out.size() == 3);
    CHECK(out[0] == 1);
    CHECK(out[2] == 3);
    out.clear();
    REQUIRE(img.read(0, 2, &out, &strErr));
    CHECK(out[0] == 0);
    CHECK(out[1] == 0);
}

TEST_CASE("寄存器映像：越界拒绝，不夹紧、不留半份") {
    RegisterImage img(16);
    QString strErr;
    QVector<quint16> out;
    CHECK_FALSE(img.read(14, 4, &out, &strErr));      // 14+4 > 16
    CHECK(strErr.contains(QStringLiteral("16")));     // 文案带映像大小，现场据此改配置
    CHECK(out.isEmpty());                             // 失败不许留半份数据
    CHECK_FALSE(img.read(-1, 1, &out, &strErr));
    CHECK_FALSE(img.read(0, 0, &out, &strErr));       // 数量必须为正
    CHECK_FALSE(img.write(15, {1, 2}, &strErr));

    // 20260913 ZJH 被拒绝的写**一个字都不许落**。「能写多少写多少」会让 PLC 读到
    // 一半新一半旧的数，那比直接报错危险得多——它看着像一次成功的写入
    QVector<quint16> chk;
    REQUIRE(img.read(15, 1, &chk, &strErr));
    CHECK(chk[0] == 0);
}

TEST_CASE("寄存器映像：并发读写不撕裂" * doctest::timeout(60)) {
    RegisterImage img(8);
    std::atomic_bool bStop{false};
    std::atomic_int  nTorn{0};
    std::atomic_int  nReads{0};

    // 20260913 ZJH 写线程反复把两个字写成同一个值，读线程反复读这两个字。
    // 只要 write 的整段在一把写锁内完成，读到的两个字就必然相等。不等即撕裂——
    // 对「X 坐标 + Y 坐标」这类成对的量，撕裂意味着机械手会走到一个从未存在过的点
    QThread* pWriter = QThread::create([&] {
        QString strErr;
        quint16 k = 1;
        while (!bStop.load()) {
            img.write(2, {k, k}, &strErr);
            if (++k == 0) k = 1;
        }
    });
    QThread* pReader = QThread::create([&] {
        QString strErr;
        QVector<quint16> out;
        while (!bStop.load()) {
            out.clear();
            if (img.read(2, 2, &out, &strErr) && out.size() == 2) {
                nReads.fetch_add(1);
                if (out[0] != out[1]) nTorn.fetch_add(1);
            }
        }
    });
    pWriter->start();
    pReader->start();
    QThread::msleep(500);
    bStop = true;
    pWriter->wait();
    pReader->wait();
    delete pWriter;
    delete pReader;

    CHECK(nTorn.load() == 0);
    CHECK(nReads.load() > 1000);   // 20260913 ZJH 确认真跑了足够多轮，不是零次读出来的假绿
}

// ===================== SlaveChannel =====================

TEST_CASE("从站通道：算子写映像，PLC 侧读得到") {
    SlaveChannel slave(QStringLiteral("s"), slaveOpts());
    QString strErr;
    REQUIRE_MESSAGE(slave.start(&strErr), strErr.toStdString());
    CHECK(slave.state() == LinkState::Offline);        // 监听着但没人连
    REQUIRE(slave.boundPort() != 0);

    REQUIRE(slave.writeWords(20, {0x1234, 0x5678}, &strErr));   // 算子侧直写映像

    auto pM = masterTo(slave.boundPort());
    REQUIRE(pM->start(&strErr));
    QVector<quint16> out;
    REQUIRE_MESSAGE(pM->readWords(20, 2, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 2);
    CHECK(out[0] == 0x1234);
    CHECK(out[1] == 0x5678);
    CHECK(slave.state() == LinkState::Connected);

    pM->stop();
    slave.stop();
}

TEST_CASE("从站通道：PLC 侧写进来，算子读得到（FC06 与 FC16 两条路）") {
    SlaveChannel slave(QStringLiteral("s"), slaveOpts());
    QString strErr;
    REQUIRE(slave.start(&strErr));
    auto pM = masterTo(slave.boundPort());
    REQUIRE(pM->start(&strErr));

    REQUIRE(pM->writeWords(5, {99}, &strErr));             // 单字 → FC06
    QVector<quint16> out;
    REQUIRE(slave.readWords(5, 1, &out, &strErr));
    CHECK(out[0] == 99);

    REQUIRE(pM->writeWords(30, {7, 8, 9}, &strErr));       // 多字 → FC16
    out.clear();
    REQUIRE(slave.readWords(30, 3, &out, &strErr));
    REQUIRE(out.size() == 3);
    CHECK(out[0] == 7);
    CHECK(out[2] == 9);

    pM->stop();
    slave.stop();
}

TEST_CASE("从站通道：越界请求回异常码 2，链路仍可用") {
    SlaveChannel slave(QStringLiteral("s"), slaveOpts(16));
    QString strErr;
    REQUIRE(slave.start(&strErr));
    auto pM = masterTo(slave.boundPort(), 500);
    REQUIRE(pM->start(&strErr));

    QVector<quint16> out;
    CHECK_FALSE(pM->readWords(14, 4, &out, &strErr));      // 14+4 > 16
    CHECK(strErr.contains(QStringLiteral("非法数据地址")));
    // 20260913 ZJH 报了异常之后连接必须还活着，下一条正常请求要能通——
    // 异常应答是「正常收到的一帧」，不是链路故障
    out.clear();
    CHECK(pM->readWords(0, 2, &out, &strErr));
    CHECK(pM->state() == LinkState::Connected);

    pM->stop();
    slave.stop();
}

TEST_CASE("从站通道：单元号不符回异常而不是静默丢弃") {
    SlaveChannelOptions o = slaveOpts();
    o.nUnitId = 9;
    SlaveChannel slave(QStringLiteral("s"), o);
    QString strErr;
    REQUIRE(slave.start(&strErr));

    // 20260913 ZJH 主站用单元号 1 去问单元号 9 的从站。静默丢弃会让对方一直等到超时，
    // 而超时的原因是「你问错了单元」——回一个异常码远比让他猜有用
    MasterChannelOptions mo;
    mo.nRequestTimeoutMs = 500;
    MasterChannel m(QStringLiteral("m"),
                    std::make_unique<TcpClientTransport>(QStringLiteral("127.0.0.1"), slave.boundPort(), 1000),
                    std::make_unique<ModbusTcp>(1), mo);
    REQUIRE(m.start(&strErr));
    QVector<quint16> out;
    CHECK_FALSE(m.readWords(0, 1, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("非法数据地址")));
    CHECK_FALSE(strErr.contains(QStringLiteral("超时")));   // 不是超时，是明确的异常应答

    m.stop();
    slave.stop();
}

TEST_CASE("从站通道：算子写不进网络，一千次应当极快") {
    SlaveChannel slave(QStringLiteral("s"), slaveOpts());
    QString strErr;
    REQUIRE(slave.start(&strErr));

    // 20260913 ZJH 一千次写只碰内存与一把锁。门槛 50 ms 是留足余量的**粗**判据，
    // 它要照的是「没有偷偷走网络或换线程」这件事——真走网络的话一千次至少几百毫秒。
    // 精确的延迟数字留给 P6 的基准程序，这里只要一条回归护栏
    QElapsedTimer t;
    t.start();
    for (int i = 0; i < 1000; ++i) {
        REQUIRE(slave.writeWords(0, {static_cast<quint16>(i)}, &strErr));
    }
    const qint64 nMs = t.elapsed();
    CHECK_MESSAGE(nMs < 50, ("一千次从站写耗时 " + std::to_string(nMs) + " ms").c_str());

    QVector<quint16> out;
    REQUIRE(slave.readWords(0, 1, &out, &strErr));
    CHECK(out[0] == 999);
    slave.stop();
}

TEST_CASE("从站通道：不发字节，且说清为什么") {
    SlaveChannel slave(QStringLiteral("s"), slaveOpts());
    QString strErr;
    REQUIRE(slave.start(&strErr));
    CHECK_FALSE(slave.sendBytes(QByteArrayLiteral("x"), &strErr));
    CHECK(strErr.contains(QStringLiteral("不发字节")));
    slave.stop();
}

TEST_CASE("从站通道：端口被占用时 start 失败并给原因") {
    // 20260913 ZJH 与主站不同，从站的监听失败**要报出去**：端口占用是我方的配置问题，
    // 不是「对方还没上电」，装配层必须看得见
    SlaveChannel first(QStringLiteral("s1"), slaveOpts());
    QString strErr;
    REQUIRE(first.start(&strErr));
    const quint16 nPort = first.boundPort();

    SlaveChannelOptions o = slaveOpts();
    o.nPort = nPort;
    SlaveChannel second(QStringLiteral("s2"), o);
    QString strErr2;
    CHECK_FALSE(second.start(&strErr2));
    CHECK_FALSE(strErr2.isEmpty());
    CHECK(strErr2.contains(QString::number(nPort)));

    first.stop();
}

TEST_CASE("从站通道：反复起停不泄漏" * doctest::timeout(60)) {
    for (int i = 0; i < 20; ++i) {
        SlaveChannel slave(QStringLiteral("s"), slaveOpts(32));
        QString strErr;
        REQUIRE(slave.start(&strErr));
        REQUIRE(slave.writeWords(0, {static_cast<quint16>(i)}, &strErr));
        slave.stop();
    }
    // 20260913 ZJH 不 stop 直接析构也要干净：异常路径下没人调 stop
    {
        SlaveChannel slave(QStringLiteral("s"), slaveOpts(32));
        QString strErr;
        REQUIRE(slave.start(&strErr));
    }
    CHECK(true);
}
