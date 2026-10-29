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
#include <QHostAddress>   // 20261029 ZJH 审核 S6 / A4-5：裸 TCP 主站连本机回环地址
#include <QTcpSocket>     // 20261029 ZJH 审核 S6 / A4-5：裸 TCP 主站（不自动重连、能发畸形 / 超规范报文）
#include <QThread>
#include <atomic>

using namespace quartz::comm;

namespace {

// 20261029 ZJH 审核 S6 / A4-5：用裸 TCP 发一条 Modbus 请求，等到一整帧应答，交回应答的 PDU。
// 自家主站通道会在客户端就把超规范数量挡掉（FC03 > 125 直接不发），要验从站自己的边界只能绕开它。
// 参数：sock - 已连上从站的裸 socket；nTrans - 事务号；pdu - 功能码 + 数据；nWaitMs - 等应答的上限
// 返回：应答的 PDU（功能码 + 数据）；超时 / 连接断了 / 帧解不开时返回空
QByteArray rawTransact(QTcpSocket& sock, quint16 nTrans, const QByteArray& pdu, int nWaitMs = 2000) {
    sock.write(ModbusTcp::buildMbap(nTrans, 1, pdu));   // 20261029 ZJH 单元号 1 与 slaveOpts 缺省一致
    sock.flush();                                        // 20261029 ZJH 立即推到网络上，不等事件循环
    QByteArray rx;                                       // 20261029 ZJH 累积收到的字节
    QElapsedTimer t;                                     // 20261029 ZJH 总等待计时
    t.start();                                           // 20261029 ZJH 从发完开始计
    // 20261029 ZJH 循环收，直到凑够 MBAP 长度字段声明的整帧，或超时
    while (t.elapsed() < nWaitMs) {
        // 20261029 ZJH 已有 6 字节头：按长度字段判断整帧是否到齐
        if (rx.size() >= 6) {
            const int nTotal = 6 + ((static_cast<quint8>(rx[4]) << 8) | static_cast<quint8>(rx[5]));   // 20261029 ZJH 头 6 字节 + 长度字段
            // 20261029 ZJH 到齐了：拆出 PDU 交回
            if (rx.size() >= nTotal) {
                quint16 nGotTrans = 0;   // 20261029 ZJH 应答事务号（这里不核）
                quint8  nGotUnit = 0;    // 20261029 ZJH 应答单元号（这里不核）
                QByteArray pduOut;       // 20261029 ZJH 应答 PDU
                QString strErr;          // 20261029 ZJH 拆帧错误文案（不用）
                // 20261029 ZJH 拆不开就当没收到，交回空让用例断言失败
                if (!ModbusTcp::parseMbap(rx.left(nTotal), &nGotTrans, &nGotUnit, &pduOut, &strErr)) return QByteArray();
                return pduOut;   // 20261029 ZJH 交回应答 PDU
            }
        }
        // 20261029 ZJH 还没到齐：最多再等 50 ms 一小段，连接断了就别等了
        if (!sock.waitForReadyRead(50) && sock.state() != QAbstractSocket::ConnectedState) break;
        rx += sock.readAll();   // 20261029 ZJH 收下这一段
    }
    return QByteArray();   // 20261029 ZJH 超时或断开：空
}

// 20261029 ZJH 审核 A4-5：拼一条 FC03 读保持寄存器的 PDU（地址、数量都是大端 16 位）
QByteArray pduRead(int nAddr, int nQty) {
    QByteArray p;                                                // 20261029 ZJH PDU 缓冲
    p.append(static_cast<char>(0x03));                           // 20261029 ZJH 功能码 03
    p.append(static_cast<char>((nAddr >> 8) & 0xFF));            // 20261029 ZJH 起始地址高字节
    p.append(static_cast<char>(nAddr & 0xFF));                   // 20261029 ZJH 起始地址低字节
    p.append(static_cast<char>((nQty >> 8) & 0xFF));             // 20261029 ZJH 数量高字节
    p.append(static_cast<char>(nQty & 0xFF));                    // 20261029 ZJH 数量低字节
    return p;                                                    // 20261029 ZJH 交回拼好的 PDU
}

// 20261029 ZJH 审核 A4-5：拼一条 FC16 写多个寄存器的 PDU。nByteCount 单独给，好拼「字节计数与数量不符」的畸形帧；
// 数据区按 nDataWords 个字填 0x1111
QByteArray pduWriteMulti(int nAddr, int nQty, int nByteCount, int nDataWords) {
    QByteArray p;                                                // 20261029 ZJH PDU 缓冲
    p.append(static_cast<char>(0x10));                           // 20261029 ZJH 功能码 16
    p.append(static_cast<char>((nAddr >> 8) & 0xFF));            // 20261029 ZJH 起始地址高字节
    p.append(static_cast<char>(nAddr & 0xFF));                   // 20261029 ZJH 起始地址低字节
    p.append(static_cast<char>((nQty >> 8) & 0xFF));             // 20261029 ZJH 数量高字节
    p.append(static_cast<char>(nQty & 0xFF));                    // 20261029 ZJH 数量低字节
    p.append(static_cast<char>(nByteCount & 0xFF));              // 20261029 ZJH 字节计数（一个字节）
    // 20261029 ZJH 填数据区：每个字两字节
    for (int i = 0; i < nDataWords; ++i) {
        p.append(static_cast<char>(0x11));                       // 20261029 ZJH 高字节
        p.append(static_cast<char>(0x11));                       // 20261029 ZJH 低字节
    }
    return p;                                                    // 20261029 ZJH 交回拼好的 PDU
}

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

// 20261029 ZJH 审核 S6（A4 第 1 条）：「新踢旧」时旧 socket 的 abort() 同步发 disconnected，
// 原实现的 lambda 当场把 m_pSock 置空，随后对空指针 deleteLater → 通道线程访问违例、整个进程退出。
// 现场形态：PLC 掉电 / 拔网线后旧 TCP 半开，PLC 重启后重连；或两台主站同时来连
TEST_CASE("审核 S6 从站通道：第二条主站连接顶掉第一条——进程不崩、旧连接被关、新连接照常读写" * doctest::timeout(60)) {
    SlaveChannel slave(QStringLiteral("s"), slaveOpts());   // 20261029 ZJH 128 个寄存器的从站
    QString strErr;                                          // 20261029 ZJH 各步的错误文案
    REQUIRE_MESSAGE(slave.start(&strErr), strErr.toStdString());   // 20261029 ZJH 起监听
    REQUIRE(slave.writeWords(3, {0x0102}, &strErr));         // 20261029 ZJH 算子侧预置一个值，新连接读它

    // 20261029 ZJH 第一条连接用裸 TCP：自家主站通道被顶掉后会自动重连、回头再顶第二条，用例就成了乒乓
    QTcpSocket sockOld;
    sockOld.connectToHost(QHostAddress::LocalHost, slave.boundPort());   // 20261029 ZJH 连从站
    REQUIRE(sockOld.waitForConnected(2000));                             // 20261029 ZJH 等连上
    // 20261029 ZJH 先问一条正常的 FC03：拿到应答说明从站已把它认作「当前连接」（m_pSock 指着它）
    const QByteArray pduFirst = rawTransact(sockOld, 1, pduRead(3, 1));
    REQUIRE(pduFirst.size() == 4);                           // 20261029 ZJH 功能码 + 字节计数 + 一个字
    CHECK(static_cast<quint8>(pduFirst[0]) == 0x03);         // 20261029 ZJH 正常应答

    // 20261029 ZJH 第二条连接：自家主站通道。它一连上，从站就要「新踢旧」——原实现在这里崩
    auto pM = masterTo(slave.boundPort());
    REQUIRE(pM->start(&strErr));                             // 20261029 ZJH 起主站（连接在它的线程上建）
    QVector<quint16> out;                                    // 20261029 ZJH 读回值
    REQUIRE_MESSAGE(pM->readWords(3, 1, &out, &strErr), strErr.toStdString());   // 20261029 ZJH 新连接能读
    REQUIRE(out.size() == 1);
    CHECK(out[0] == 0x0102);                                 // 20261029 ZJH 读到算子预置的值
    REQUIRE_MESSAGE(pM->writeWords(4, {77}, &strErr), strErr.toStdString());     // 20261029 ZJH 新连接能写
    out.clear();                                             // 20261029 ZJH 清掉上一次读数
    REQUIRE(slave.readWords(4, 1, &out, &strErr));           // 20261029 ZJH 算子侧读回
    CHECK(out[0] == 77);                                     // 20261029 ZJH 写进了映像
    CHECK(slave.state() == LinkState::Connected);            // 20261029 ZJH 顶旧之后仍是「已连」，不被旧连接的断开改成离线

    // 20261029 ZJH 旧连接要被从站关掉：要么已经是未连接，要么在 2 s 内收到断开
    const bool bOldClosed = sockOld.state() == QAbstractSocket::UnconnectedState || sockOld.waitForDisconnected(2000);
    CHECK_MESSAGE(bOldClosed, "被顶掉的旧连接没有被从站关掉");

    pM->stop();     // 20261029 ZJH 停主站
    slave.stop();   // 20261029 ZJH 停从站
}

// 20261029 ZJH 审核 A4-5：FC03 数量规范上限 125、FC16 上限 123 且字节计数必须等于 2×数量，超出回异常码 3（非法数据值）。
// 原实现只核映像边界：FC03 读 200 字时字节计数 400 被截成一个字节 144、后面却跟 400 字节数据——主站按字节数解就错位
TEST_CASE("审核 A4-5 从站通道：FC03 / FC16 数量超规范或字节计数不符回异常码 3，规范边界照常应答" * doctest::timeout(60)) {
    SlaveChannel slave(QStringLiteral("s"), slaveOpts(512));   // 20261029 ZJH 512 字映像：超规范的数量仍在映像范围内，排除「越界回 2」的干扰
    QString strErr;                                             // 20261029 ZJH 各步的错误文案
    REQUIRE_MESSAGE(slave.start(&strErr), strErr.toStdString());   // 20261029 ZJH 起监听
    QTcpSocket sock;                                            // 20261029 ZJH 裸 TCP 主站：自家主站会在客户端就挡掉超规范数量
    sock.connectToHost(QHostAddress::LocalHost, slave.boundPort());   // 20261029 ZJH 连从站
    REQUIRE(sock.waitForConnected(2000));                       // 20261029 ZJH 等连上

    // 20261029 ZJH 判「回了异常码 3」：PDU 正好两字节，功能码带 0x80，异常码 3
    auto isExc3 = [](const QByteArray& pdu, quint8 nFc) {
        return pdu.size() == 2 && static_cast<quint8>(pdu[0]) == (nFc | 0x80) && static_cast<quint8>(pdu[1]) == 3;
    };

    // 20261029 ZJH FC03 读 200 字（规范上限 125）：必须拒
    const QByteArray pdu200 = rawTransact(sock, 10, pduRead(0, 200));
    CHECK_MESSAGE(isExc3(pdu200, 0x03), "FC03 读 200 字没回异常码 3，应答 PDU 长 " << pdu200.size()
                                         << "，功能码 " << (pdu200.isEmpty() ? -1 : static_cast<int>(static_cast<quint8>(pdu200[0]))));
    // 20261029 ZJH FC03 读 126 字：刚过上限，同样拒
    CHECK(isExc3(rawTransact(sock, 11, pduRead(0, 126)), 0x03));
    // 20261029 ZJH FC03 读 0 字：数量不在 1–125，是「非法数据值」（3）而不是「非法地址」（2）
    CHECK(isExc3(rawTransact(sock, 12, pduRead(0, 0)), 0x03));
    // 20261029 ZJH FC03 读 125 字：规范上限，照常应答，字节计数 250 正好一个字节放得下
    const QByteArray pdu125 = rawTransact(sock, 13, pduRead(0, 125));
    REQUIRE(pdu125.size() == 2 + 250);                          // 20261029 ZJH 功能码 + 字节计数 + 250 字节数据
    CHECK(static_cast<quint8>(pdu125[0]) == 0x03);              // 20261029 ZJH 正常应答
    CHECK(static_cast<quint8>(pdu125[1]) == 250);               // 20261029 ZJH 字节计数没被截

    // 20261029 ZJH FC16 写 124 字（规范上限 123）：必须拒，映像一个字都不许落
    CHECK(isExc3(rawTransact(sock, 20, pduWriteMulti(100, 124, 248, 124)), 0x10));
    QVector<quint16> out;                                       // 20261029 ZJH 读回映像
    REQUIRE(slave.readWords(100, 1, &out, &strErr));            // 20261029 ZJH 被拒的写不许落
    CHECK(out[0] == 0);
    // 20261029 ZJH FC16 字节计数与数量不符（数量 2、字节计数 5、数据 4 字节）：畸形帧，拒
    CHECK(isExc3(rawTransact(sock, 21, pduWriteMulti(200, 2, 5, 2)), 0x10));
    out.clear();                                                // 20261029 ZJH 清掉上一次读数
    REQUIRE(slave.readWords(200, 1, &out, &strErr));            // 20261029 ZJH 被拒的写不许落
    CHECK(out[0] == 0);
    // 20261029 ZJH FC16 写 0 字：数量不在 1–123，拒（原实现也拒，钉住口径不回退）
    CHECK(isExc3(rawTransact(sock, 22, pduWriteMulti(300, 0, 0, 0)), 0x10));
    // 20261029 ZJH FC16 写 123 字：规范上限、字节计数正确，照常应答（回显地址与数量）
    const QByteArray pdu123 = rawTransact(sock, 23, pduWriteMulti(300, 123, 246, 123));
    REQUIRE(pdu123.size() == 5);                                // 20261029 ZJH 功能码 + 地址 + 数量
    CHECK(static_cast<quint8>(pdu123[0]) == 0x10);              // 20261029 ZJH 正常应答
    out.clear();                                                // 20261029 ZJH 清掉上一次读数
    REQUIRE(slave.readWords(300, 1, &out, &strErr));            // 20261029 ZJH 写进了映像
    CHECK(out[0] == 0x1111);

    sock.disconnectFromHost();   // 20261029 ZJH 断开裸主站
    slave.stop();                // 20261029 ZJH 停从站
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
