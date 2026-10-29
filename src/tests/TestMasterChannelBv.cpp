// 20261005 ZJH BetterVision 对位复刻 P1-2（A 阶段 第 4、5 条）：主站通道的三处扩展。
//   ① 每笔事务**发送之前**清接收方向（S-FRM-05，BV 发送前清空接收队列）：替身传输记录调用顺序钉住先后，
//      真 TCP 上用「迟到的重复应答」钉住效果——不清的话下一笔会把上一笔的迟到帧当成自己的应答；
//   ② 读写失败的分类 CommErrorKind（LinkDown / Timeout / PlcNak / Encode / Decode）：每一类都有一条用例造出来；
//   ③ 通道暴露单帧上限（主站 = 协议上限，从站 = 映像字数）与固定重连间隔（S-FRM-05「下次心跳重连」）
#include <doctest/doctest.h>
#include "CommConfig.h"      // 20261005 ZJH 评审 R1/R2：keepLinkOnTimeout 经通道池生效
#include "CommErrorKind.h"
#include "CommPool.h"        // 20261005 ZJH 同上
#include "FakePlc.h"
#include "MasterChannel.h"
#include "SlaveChannel.h"
#include "TcpClientTransport.h"
#include "协议/KeyencePcLink.h"
#include "协议/KeyencePcLinkBv.h"
#include "协议/MitsubishiMc3e.h"
#include "协议/ModbusTcp.h"
#include <QElapsedTimer>
#include <QJsonDocument>     // 20261005 ZJH 评审 R1/R2：通道池配置
#include <QJsonObject>
#include <QMutex>
#include <QStringList>
#include <QThread>
#include <memory>
#include <string>
#include <thread>            // 20261029 ZJH 审核 A4-3：两个调用方共用一个通道（另一个调用方在自己的线程里投递）
#include <utility>           // 20261005 ZJH std::pair：带延时的脚本应答

using namespace quartz::comm;
using quartz::test::FakePlc;

namespace {

// 20261005 ZJH 分类名转 std::string（doctest 对 const char* 打地址）
std::string kindName(CommErrorKind eKind) { return commErrorKindName(eKind); }

// 20261005 ZJH 替身传输与用例共享的记录：传输活在通道线程，用例线程在调用返回后读，所以加锁
struct RecordShared {
    QMutex            mtx;       // 护住下面两项
    QStringList       events;    // 调用顺序：open / discard / write:<报文> / read / close
    QList<QByteArray> replies;   // 脚本应答，readAvailable 按顺序吐出
};

// 20261005 ZJH 记录调用顺序的替身传输。不进网络，应答按脚本给
class RecordingTransport final : public ITransport {
public:
    explicit RecordingTransport(std::shared_ptr<RecordShared> p) : m_p(std::move(p)) {}
    bool open(QString*) override { m_bOpen = true; log(QStringLiteral("open")); return true; }
    void close() override { m_bOpen = false; log(QStringLiteral("close")); }
    bool isOpen() const override { return m_bOpen; }
    LinkState state() const override { return m_bOpen ? LinkState::Connected : LinkState::Offline; }
    bool writeAll(const QByteArray& data, int, QString*) override {
        log(QStringLiteral("write:") + QString::fromLatin1(data.trimmed()));   // 去掉结束符便于比对
        return true;
    }
    bool readAvailable(QByteArray* pBuf, int, QString* pErr) override {
        QByteArray reply;   // 这一次吐出的应答
        {
            QMutexLocker lk(&m_p->mtx);
            if (!m_p->replies.isEmpty()) reply = m_p->replies.takeFirst();
        }
        log(QStringLiteral("read"));
        if (reply.isEmpty()) {   // 脚本用完：按读超时报（用例写错了脚本才会走到这里）
            if (pErr) *pErr = QStringLiteral("脚本没有更多应答");
            return false;
        }
        pBuf->append(reply);
        return true;
    }
    qint64 discardInput() override { log(QStringLiteral("discard")); return 0; }

private:
    void log(const QString& s) {
        QMutexLocker lk(&m_p->mtx);
        m_p->events << s;
    }
    std::shared_ptr<RecordShared> m_p;   // 与用例共享
    bool m_bOpen = false;                // 只在通道线程里碰
};

// 20261005 ZJH 接到 FakePlc 的通道：协议由调用方给，地址前缀按协议（MC 用 D，上位链路用 DM）
std::unique_ptr<MasterChannel> channelTo(FakePlc& plc, std::unique_ptr<IProtocol> pProto, const QString& strPrefix,
                                         int nTimeoutMs = 300, int nReconnectMs = 0, bool bKeepLinkOnTimeout = false) {
    MasterChannelOptions o;
    o.nRequestTimeoutMs = nTimeoutMs;
    o.strAddrPrefix = strPrefix;
    o.nReconnectIntervalMs = nReconnectMs;
    o.bKeepLinkOnTimeout = bKeepLinkOnTimeout;   // 20261005 ZJH 评审 R1/R2
    return std::make_unique<MasterChannel>(
        QStringLiteral("plc"),
        std::make_unique<TcpClientTransport>(QStringLiteral("127.0.0.1"), plc.port(), 1000),
        std::move(pProto), o);
}

// 20261005 ZJH 评审 F2：应答按脚本**延时**到达的替身传输（不进网络）。每条脚本 = (多少 ms 后到, 内容)；
// 延时超过本次给的时限就等满时限报读超时（这条应答作废）；脚本用完同样等满时限报读超时（PLC 不应答）
struct DelayShared {
    QMutex                              mtx;       // 护住下面两项
    QList<std::pair<int, QByteArray>>   replies;   // 脚本应答
    QStringList                         events;    // write:<报文> / read
    int                                 nWriteDelayMs = 0;   // 20261029 ZJH 审核 A4-9：每次写阻塞多久（串口 CTS 拉低 / TCP 对端零窗口）；超过本次给的时限按写超时失败
};
class DelayTransport final : public ITransport {
public:
    explicit DelayTransport(std::shared_ptr<DelayShared> p) : m_p(std::move(p)) {}
    bool open(QString*) override { m_bOpen = true; return true; }
    void close() override { m_bOpen = false; }
    bool isOpen() const override { return m_bOpen; }
    LinkState state() const override { return m_bOpen ? LinkState::Connected : LinkState::Offline; }
    bool writeAll(const QByteArray& data, int nTimeoutMs, QString* pErr) override {
        int nDelayMs = 0;   // 20261029 ZJH 审核 A4-9：这一次写要阻塞多久
        {
            QMutexLocker lk(&m_p->mtx);
            m_p->events << (QStringLiteral("write:") + QString::fromLatin1(data.trimmed()));
            nDelayMs = m_p->nWriteDelayMs;   // 20261029 ZJH 在锁里取，锁外睡（读方向的用例线程不被挡）
        }
        // 20261029 ZJH 阻塞比给的时限还长：等满时限按写超时失败（与真传输 waitForBytesWritten 到点同形）
        if (nDelayMs > nTimeoutMs) {
            QThread::msleep(static_cast<unsigned long>(nTimeoutMs > 0 ? nTimeoutMs : 0));   // 20261029 ZJH 等满时限
            if (pErr) *pErr = QStringLiteral("写超时");   // 20261029 ZJH 替身的原因文字（用例不判它）
            return false;   // 20261029 ZJH 写不出去
        }
        // 20261029 ZJH 时限内写得完：阻塞这么久再算写完
        if (nDelayMs > 0) QThread::msleep(static_cast<unsigned long>(nDelayMs));
        return true;   // 20261029 ZJH 写完
    }
    bool readAvailable(QByteArray* pBuf, int nTimeoutMs, QString* pErr) override {
        std::pair<int, QByteArray> next{-1, QByteArray()};   // 这一次的脚本应答；-1 = 没有
        {
            QMutexLocker lk(&m_p->mtx);
            m_p->events << QStringLiteral("read");
            if (!m_p->replies.isEmpty()) next = m_p->replies.takeFirst();
        }
        if (next.first < 0 || next.first > nTimeoutMs) {   // 没有应答或来得比时限晚：等满时限报超时
            QThread::msleep(static_cast<unsigned long>(nTimeoutMs > 0 ? nTimeoutMs : 0));
            if (pErr) *pErr = QStringLiteral("读超时");
            return false;
        }
        QThread::msleep(static_cast<unsigned long>(next.first));   // 应答在这么久之后到
        pBuf->append(next.second);
        return true;
    }
    qint64 discardInput() override { return 0; }

private:
    std::shared_ptr<DelayShared> m_p;   // 与用例共享
    bool m_bOpen = false;               // 只在通道线程里碰
};

}   // namespace

TEST_CASE("S-FRM-05 每笔事务发送之前先清接收方向（替身传输记录调用顺序，含开链路那一笔）") {
    auto pShared = std::make_shared<RecordShared>();
    pShared->replies = {QByteArrayLiteral("0001\r"), QByteArrayLiteral("OK\r"),
                        QByteArrayLiteral("E1\r"), QByteArrayLiteral("CC\r")};
    KeyencePcLinkBvOptions opts;
    opts.bOpenLinkOnE1 = true;   // 串口 62：E1 后补一笔开链路，那一笔发送前同样要清
    MasterChannelOptions o;
    o.strAddrPrefix = QStringLiteral("DM");
    MasterChannel ch(QStringLiteral("rec"), std::make_unique<RecordingTransport>(pShared),
                     std::make_unique<KeyencePcLinkBv>(opts), o);
    QString strErr;
    REQUIRE(ch.start(&strErr));
    QVector<quint16> out;
    REQUIRE_MESSAGE(ch.readWords(100, 1, &out, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(ch.writeWords(100, {0}, &strErr), strErr.toStdString());
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(ch.readWords(100, 1, &out, &strErr, &eKind));   // E1：本笔作废
    CHECK(kindName(eKind) == "PlcNak");
    ch.stop();

    QStringList events;
    {
        QMutexLocker lk(&pShared->mtx);
        events = pShared->events;
    }
    const QStringList expect = {
        QStringLiteral("open"),
        QStringLiteral("discard"), QStringLiteral("write:RDS DM00100.H 0001"), QStringLiteral("read"),
        QStringLiteral("discard"), QStringLiteral("write:WRS DM00100.H 0001 0000"), QStringLiteral("read"),
        QStringLiteral("discard"), QStringLiteral("write:RDS DM00100.H 0001"), QStringLiteral("read"),
        QStringLiteral("discard"), QStringLiteral("write:CR"), QStringLiteral("read"),
        QStringLiteral("close"),
    };
    INFO("实际顺序：", events.join(QStringLiteral(" | ")).toStdString());
    CHECK(events == expect);
}

TEST_CASE("S-FRM-05 迟到的重复应答不会被下一笔当成自己的（真 TCP：发送前清接收方向）") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.poke(100, {0x1111});
    plc.setLateDuplicateMs(40);   // 每笔应答 40 ms 后再来一遍（迟到帧）
    auto pCh = channelTo(plc, std::make_unique<KeyencePcLinkBv>(), QStringLiteral("DM"), 800);
    REQUIRE(pCh->start(&strErr));
    QVector<quint16> out;
    REQUIRE(pCh->readWords(100, 1, &out, &strErr));
    REQUIRE(out.size() == 1);
    CHECK(out[0] == 0x1111);
    QThread::msleep(150);         // 迟到帧到达本机，躺在接收方向上
    plc.poke(100, {0x2222});      // PLC 侧的值变了
    out.clear();
    REQUIRE_MESSAGE(pCh->readWords(100, 1, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 1);
    CHECK(out[0] == 0x2222);      // 发送前不清的话，这里读到的是迟到的 0x1111
    // 20261005 ZJH 写方向同理：迟到的 OK 不能冒充下一笔写的应答（下一笔写被拒时必须报失败）
    REQUIRE(pCh->writeWords(100, {0}, &strErr));
    QThread::msleep(150);
    plc.setExceptionCode(4);      // 下一笔回 E4
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->writeWords(100, {1}, &strErr, &eKind));
    CHECK(kindName(eKind) == "PlcNak");
    pCh->stop();
    plc.stop();
}

TEST_CASE("S-FRM-05 错误分类：成功 None；通道没在跑 LinkDown") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    auto pCh = channelTo(plc, std::make_unique<KeyencePcLinkBv>(), QStringLiteral("DM"));
    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr, &eKind));   // 还没 start
    CHECK(kindName(eKind) == "LinkDown");
    eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->writeWords(100, {1}, &strErr, &eKind));
    CHECK(kindName(eKind) == "LinkDown");

    REQUIRE(pCh->start(&strErr));
    eKind = CommErrorKind::Timeout;
    CHECK(pCh->readWords(100, 1, &out, &strErr, &eKind));
    CHECK(kindName(eKind) == "None");
    eKind = CommErrorKind::Timeout;
    CHECK(pCh->writeWords(100, {1}, &strErr, &eKind));
    CHECK(kindName(eKind) == "None");
    eKind = CommErrorKind::Timeout;
    CHECK(pCh->writeWords(100, {}, &strErr, &eKind));             // 写零个字直接成功
    CHECK(kindName(eKind) == "None");
    pCh->stop();
    plc.stop();
}

TEST_CASE("S-FRM-05 错误分类：PLC 不应答 Timeout，且只发一次（不重发）") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.setSilent(true);
    auto pCh = channelTo(plc, std::make_unique<KeyencePcLinkBv>(), QStringLiteral("DM"), 200);
    REQUIRE(pCh->start(&strErr));
    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 7, &out, &strErr, &eKind));
    CHECK(kindName(eKind) == "Timeout");
    CHECK(plc.requestCount() == 1);
    pCh->stop();
    plc.stop();
}

TEST_CASE("S-FRM-05 错误分类：E 码 / MC 结束码 / Modbus 异常 → PlcNak（读写两个方向）") {
    SUBCASE("基恩士上位链路 BV 口径 E4") {
        FakePlc plc(FakePlc::Dialect::PcLink);
        QString strErr;
        REQUIRE(plc.listen(&strErr));
        plc.setExceptionCode(4);
        auto pCh = channelTo(plc, std::make_unique<KeyencePcLinkBv>(), QStringLiteral("DM"));
        REQUIRE(pCh->start(&strErr));
        QVector<quint16> out;
        CommErrorKind eKind = CommErrorKind::None;
        CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr, &eKind));
        CHECK(kindName(eKind) == "PlcNak");
        CHECK(strErr.contains(QStringLiteral("E4")));
        eKind = CommErrorKind::None;
        CHECK_FALSE(pCh->writeWords(100, {1}, &strErr, &eKind));
        CHECK(kindName(eKind) == "PlcNak");
        CHECK(pCh->state() == LinkState::Connected);   // PLC 拒绝不断连
        pCh->stop();
        plc.stop();
    }
    SUBCASE("三菱 MC 3E 结束码 0x4004") {
        FakePlc plc(FakePlc::Dialect::Mc3e);
        QString strErr;
        REQUIRE(plc.listen(&strErr));
        plc.setExceptionCode(4);   // 夹具回结束码 0x4000 + 4
        auto pCh = channelTo(plc, std::make_unique<MitsubishiMc3e>(), QStringLiteral("D"));
        REQUIRE(pCh->start(&strErr));
        QVector<quint16> out;
        CommErrorKind eKind = CommErrorKind::None;
        CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr, &eKind));
        CHECK(kindName(eKind) == "PlcNak");
        eKind = CommErrorKind::None;
        CHECK_FALSE(pCh->writeWords(100, {1}, &strErr, &eKind));
        CHECK(kindName(eKind) == "PlcNak");
        pCh->stop();
        plc.stop();
    }
    SUBCASE("Modbus TCP 异常应答（异常码 2）") {
        FakePlc plc(FakePlc::Dialect::ModbusTcp);
        QString strErr;
        REQUIRE(plc.listen(&strErr));
        plc.setExceptionCode(2);   // 夹具回功能码最高位置 1 的异常应答
        auto pCh = channelTo(plc, std::make_unique<ModbusTcp>(1), QString());
        REQUIRE(pCh->start(&strErr));
        QVector<quint16> out;
        CommErrorKind eKind = CommErrorKind::None;
        CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr, &eKind));
        CHECK(kindName(eKind) == "PlcNak");
        eKind = CommErrorKind::None;
        CHECK_FALSE(pCh->writeWords(100, {1, 2}, &strErr, &eKind));
        CHECK(kindName(eKind) == "PlcNak");
        pCh->stop();
        plc.stop();
    }
    SUBCASE("现有十进制 pcLink 方言 E0（只加分类，报文不变）") {
        FakePlc plc(FakePlc::Dialect::PcLink);
        QString strErr;
        REQUIRE(plc.listen(&strErr));
        plc.setExceptionCode(1);
        auto pCh = channelTo(plc, std::make_unique<KeyencePcLink>(), QStringLiteral("DM"));
        REQUIRE(pCh->start(&strErr));
        QVector<quint16> out;
        CommErrorKind eKind = CommErrorKind::None;
        CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr, &eKind));
        CHECK(kindName(eKind) == "PlcNak");
        CHECK(plc.requestLog().value(0) == QByteArrayLiteral("RD DM100\r"));   // 原方言照旧
        CHECK(plc.requestCount() == 1);   // 原方言不开链路，E1 也不补 CR
        pCh->stop();
        plc.stop();
    }
}

TEST_CASE("S-FRM-05 错误分类：超单帧上限 / 数量不为正 → Encode，一个字节都不发") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    auto pCh = channelTo(plc, std::make_unique<KeyencePcLinkBv>(), QStringLiteral("DM"));
    REQUIRE(pCh->start(&strErr));
    CHECK(pCh->maxWordsPerRequest() == 200);
    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 201, &out, &strErr, &eKind));   // 通道不自动拆包
    CHECK(kindName(eKind) == "Encode");
    eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 0, &out, &strErr, &eKind));
    CHECK(kindName(eKind) == "Encode");
    eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->writeWords(100, QVector<quint16>(201, 0), &strErr, &eKind));
    CHECK(kindName(eKind) == "Encode");
    eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100000, 1, &out, &strErr, &eKind));  // 地址超 5 位
    CHECK(kindName(eKind) == "Encode");
    CHECK(plc.requestCount() == 0);
    pCh->stop();
    plc.stop();
}

TEST_CASE("S-FRM-05 错误分类：应答格式坏 → Decode（回放夹具回一帧十进制五位）") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.setReplay({
        {QByteArrayLiteral("RDS DM00100.H 0001\r"), QByteArrayLiteral("00123\r\n")},            // 十进制五位：格式错
        {QByteArrayLiteral("RDS DM00100.H 0002\r"), QByteArrayLiteral("0001\r\n")},             // 点数少
        {QByteArrayLiteral("WRS DM00100.H 0001 0001\r"), QByteArrayLiteral("WHAT\r\n")},        // 写应答认不出
    });
    auto pCh = channelTo(plc, std::make_unique<KeyencePcLinkBv>(), QStringLiteral("DM"));
    REQUIRE(pCh->start(&strErr));
    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr, &eKind));
    CHECK(kindName(eKind) == "Decode");
    eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 2, &out, &strErr, &eKind));
    CHECK(kindName(eKind) == "Decode");
    eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->writeWords(100, {1}, &strErr, &eKind));
    CHECK(kindName(eKind) == "Decode");
    CHECK(plc.replayErrors().isEmpty());
    CHECK(plc.replayConsumed() == 3);
    pCh->stop();
    plc.stop();
}

TEST_CASE("S-FRM-05 错误分类：PLC 断开 → LinkDown；之后链路未连接也 → LinkDown") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.failNth(1, FakePlc::FailKind::Drop);   // 第 1 笔：不回并拔线
    auto pCh = channelTo(plc, std::make_unique<KeyencePcLinkBv>(), QStringLiteral("DM"), 800);
    REQUIRE(pCh->start(&strErr));
    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr, &eKind));
    CHECK(kindName(eKind) == "LinkDown");
    eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr, &eKind));   // 退避中：快速失败
    CHECK(kindName(eKind) == "LinkDown");
    pCh->stop();
    plc.stop();
}

TEST_CASE("S-FRM-02 通道暴露单帧上限：主站 = 协议上限，从站 = 映像字数") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    KeyencePcLinkBvOptions opts;
    opts.nMaxWordsPerRequest = 150;
    CHECK(channelTo(plc, std::make_unique<KeyencePcLinkBv>(opts), QStringLiteral("DM"))->maxWordsPerRequest() == 150);
    CHECK(channelTo(plc, std::make_unique<KeyencePcLink>(), QStringLiteral("DM"))->maxWordsPerRequest() == 64);
    CHECK(channelTo(plc, std::make_unique<MitsubishiMc3e>(), QStringLiteral("D"))->maxWordsPerRequest() == 960);
    // 20261005 ZJH 起停之后上限不变（协议已交给工作线程，通道手里是构造时抄的副本）
    auto pCh = channelTo(plc, std::make_unique<KeyencePcLinkBv>(opts), QStringLiteral("DM"));
    REQUIRE(pCh->start(&strErr));
    CHECK(pCh->maxWordsPerRequest() == 150);
    pCh->stop();
    CHECK(pCh->maxWordsPerRequest() == 150);

    SlaveChannelOptions so;
    so.nPort = 0;
    so.nRegisterSize = 300;
    SlaveChannel slave(QStringLiteral("s"), so);   // 不启动：只用映像
    CHECK(slave.maxWordsPerRequest() == 300);
    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(slave.readWords(299, 2, &out, &strErr, &eKind));   // 越界
    CHECK(kindName(eKind) == "Encode");
    eKind = CommErrorKind::Timeout;
    CHECK(slave.readWords(0, 300, &out, &strErr, &eKind));
    CHECK(kindName(eKind) == "None");
    eKind = CommErrorKind::None;
    CHECK_FALSE(slave.writeWords(300, {1}, &strErr, &eKind));
    CHECK(kindName(eKind) == "Encode");
    plc.stop();
}

TEST_CASE("S-FRM-05 固定重连间隔：断线后按配置的间隔重连，不走 1 s 起步的退避表") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.poke(100, {0x00AA});
    auto pCh = channelTo(plc, std::make_unique<KeyencePcLinkBv>(), QStringLiteral("DM"), 500, 100);   // 100 ms 一次
    REQUIRE(pCh->start(&strErr));
    plc.failNth(1, FakePlc::FailKind::Drop);
    QVector<quint16> out;
    CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr));   // 断线，进重连
    QElapsedTimer t;
    t.start();
    // 20261005 ZJH 退避表的第一档是 1000 ms；配了 100 ms 就该远早于它连回来（留足负载余量，上限 900 ms）
    while (pCh->state() != LinkState::Connected && t.elapsed() < 900) QThread::msleep(10);
    CHECK(pCh->state() == LinkState::Connected);
    CHECK(t.elapsed() < 900);
    out.clear();
    REQUIRE_MESSAGE(pCh->readWords(100, 1, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 1);
    CHECK(out[0] == 0x00AA);
    pCh->stop();
    plc.stop();
}

// ============================================================================
// 20261005 ZJH P1-2 评审修正（R1 / R2 / R3 / F2）
// ============================================================================

TEST_CASE("S-FRM-05 评审 R1/R2：超时不断链——读超时只作废本笔、连接不重建；迟到的应答在下一笔发送前被丢掉") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.poke(100, {0x1111});
    plc.setResponseDelayMs(300);   // 20261005 ZJH 每笔应答推迟 300 ms：比 150 ms 的时限晚，造「超时之后才到的迟到应答」
    auto pCh = channelTo(plc, std::make_unique<KeyencePcLinkBv>(), QStringLiteral("DM"), 150, 1500, true);
    REQUIRE(pCh->start(&strErr));
    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr, &eKind));
    CHECK(kindName(eKind) == "Timeout");
    CHECK(pCh->state() == LinkState::Connected);   // 20261005 ZJH 链路保持（BV 接收超时不关套接字）
    CHECK(pCh->retryCount() == 0);                 // 20261005 ZJH 没进重连
    QThread::msleep(400);                          // 20261005 ZJH 迟到的 0x1111 到达本机，躺在接收方向上
    plc.setResponseDelayMs(0);
    plc.poke(100, {0x2222});
    out.clear();
    eKind = CommErrorKind::Timeout;
    REQUIRE_MESSAGE(pCh->readWords(100, 1, &out, &strErr, &eKind), strErr.toStdString());   // 20261005 ZJH 同一条连接上照常读
    CHECK(kindName(eKind) == "None");
    REQUIRE(out.size() == 1);
    CHECK(out[0] == 0x2222);                       // 20261005 ZJH 迟到帧被 discardInput 丢掉，不冒充这一笔
    CHECK(plc.connectionCount() == 1);             // 20261005 ZJH 从头到尾一条连接
    // 20261005 ZJH 写超时同理：链路保持
    plc.failNth(plc.requestCount() + 1, FakePlc::FailKind::Silent);
    eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->writeWords(100, {1}, &strErr, &eKind));
    CHECK(kindName(eKind) == "Timeout");
    CHECK(pCh->state() == LinkState::Connected);
    REQUIRE(pCh->writeWords(100, {2}, &strErr));
    CHECK(plc.peek(100, 1).value(0) == 2);
    CHECK(plc.connectionCount() == 1);
    // 20261005 ZJH 对端真断开照样断链重连（超时不断链只管超时）
    plc.failNth(plc.requestCount() + 1, FakePlc::FailKind::Drop);
    eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr, &eKind));
    CHECK(kindName(eKind) == "LinkDown");
    CHECK(pCh->state() != LinkState::Connected);
    pCh->stop();
    plc.stop();
}

TEST_CASE("S-FRM-05 评审 R1/R2：对照——缺省口径（超时即断链）不变：读超时后链路断开、下一笔快速失败 LinkDown") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.failNth(1, FakePlc::FailKind::Silent);
    auto pCh = channelTo(plc, std::make_unique<KeyencePcLinkBv>(), QStringLiteral("DM"), 150, 1500, false);
    REQUIRE(pCh->start(&strErr));
    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr, &eKind));
    CHECK(kindName(eKind) == "Timeout");
    CHECK(pCh->state() != LinkState::Connected);
    eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr, &eKind));   // 20261005 ZJH 1.5 s 重连间隔内快速失败
    CHECK(kindName(eKind) == "LinkDown");
    pCh->reopenIfFaulted();                                        // 20261005 ZJH 缺省口径下什么都不做
    pCh->stop();
    plc.stop();
}

TEST_CASE("S-FRM-05 评审 R1/R2：reopenIfFaulted（BV 心跳的 ReOpenComm）只在上一笔超时且至今没恢复时关掉重开") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.poke(100, {0x0042});
    auto pCh = channelTo(plc, std::make_unique<KeyencePcLinkBv>(), QStringLiteral("DM"), 150, 1500, true);
    REQUIRE(pCh->start(&strErr));
    QVector<quint16> out;
    // 20261005 ZJH 健康时：心跳不动链路
    REQUIRE(pCh->readWords(100, 1, &out, &strErr));
    pCh->reopenIfFaulted();
    REQUIRE(pCh->readWords(100, 1, &out, &strErr));
    CHECK(plc.connectionCount() == 1);
    // 20261005 ZJH 一笔超时、之后又成功了一笔：已恢复，心跳不动链路
    plc.failNth(plc.requestCount() + 1, FakePlc::FailKind::Silent);
    CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr));
    REQUIRE(pCh->readWords(100, 1, &out, &strErr));
    pCh->reopenIfFaulted();
    REQUIRE(pCh->readWords(100, 1, &out, &strErr));
    CHECK(plc.connectionCount() == 1);
    // 20261005 ZJH 一笔超时、到心跳时还没恢复：关掉重开，随后的读在新连接上成功
    plc.failNth(plc.requestCount() + 1, FakePlc::FailKind::Silent);
    CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr));
    pCh->reopenIfFaulted();                        // 20261005 ZJH 只投递；下一笔读排在它后面
    out.clear();
    REQUIRE_MESSAGE(pCh->readWords(100, 1, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 1);
    CHECK(out[0] == 0x0042);
    CHECK(plc.connectionCount() == 2);
    CHECK(pCh->state() == LinkState::Connected);
    CHECK(pCh->retryCount() == 0);
    // 20261005 ZJH 重开之后已健康：再心跳不动链路
    pCh->reopenIfFaulted();
    REQUIRE(pCh->readWords(100, 1, &out, &strErr));
    CHECK(plc.connectionCount() == 2);
    pCh->stop();
    plc.stop();
}

TEST_CASE("S-FRM-05 评审 R1/R2：配置键 keepLinkOnTimeout 经通道池交给主站通道（超时后同一条连接照常读）") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.poke(100, {0x0077});
    plc.failNth(1, FakePlc::FailKind::Silent);
    const QByteArray json = QString::fromLatin1(
        R"js({"channels":[{"name":"bv","kind":"master","transport":{"type":"tcpClient","host":"127.0.0.1","port":%1},
        "protocol":{"type":"pcLinkBv"},"requestTimeoutMs":150,"addrPrefix":"DM","reconnectIntervalMs":1500,
        "keepLinkOnTimeout":true}]})js").arg(plc.port()).toUtf8();
    CommConfig cfg;
    REQUIRE_MESSAGE(CommConfig::fromJson(QJsonDocument::fromJson(json).object(), &cfg, &strErr), strErr.toStdString());
    CommPool pool;
    REQUIRE_MESSAGE(pool.build(cfg, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(pool.startAll(&strErr), strErr.toStdString());
    ICommChannel* pCh = pool.channel(QStringLiteral("bv"));
    REQUIRE(pCh != nullptr);
    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr, &eKind));
    CHECK(kindName(eKind) == "Timeout");
    CHECK(pCh->state() == LinkState::Connected);
    REQUIRE_MESSAGE(pCh->readWords(100, 1, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 1);
    CHECK(out[0] == 0x0077);
    CHECK(plc.connectionCount() == 1);
    pool.stopAll();
    plc.stop();
}

TEST_CASE("S-FRM-02 评审 R3：readWordsNoLinkOpen 收到 E1 只算本笔失败、不补发 CR；readWords 照补") {
    auto pShared = std::make_shared<RecordShared>();
    pShared->replies = {QByteArrayLiteral("E1\r"), QByteArrayLiteral("E1\r"), QByteArrayLiteral("CC\r")};
    KeyencePcLinkBvOptions opts;
    opts.bOpenLinkOnE1 = true;   // 串口 62
    MasterChannelOptions o;
    o.strAddrPrefix = QStringLiteral("DM");
    MasterChannel ch(QStringLiteral("rec"), std::make_unique<RecordingTransport>(pShared),
                     std::make_unique<KeyencePcLinkBv>(opts), o);
    QString strErr;
    REQUIRE(ch.start(&strErr));
    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(ch.readWordsNoLinkOpen(100, 7, &out, &strErr, &eKind));   // 20261005 ZJH MMVA 等到位读 / 读轴位的形态
    CHECK(kindName(eKind) == "PlcNak");
    eKind = CommErrorKind::None;
    CHECK_FALSE(ch.readWords(100, 7, &out, &strErr, &eKind));             // 20261005 ZJH 轮询读指令块的形态
    CHECK(kindName(eKind) == "PlcNak");
    ch.stop();
    QStringList events;
    {
        QMutexLocker lk(&pShared->mtx);
        events = pShared->events;
    }
    const QStringList expect = {
        QStringLiteral("open"),
        QStringLiteral("discard"), QStringLiteral("write:RDS DM00100.H 0007"), QStringLiteral("read"),   // 20261005 ZJH 不补 CR
        QStringLiteral("discard"), QStringLiteral("write:RDS DM00100.H 0007"), QStringLiteral("read"),
        QStringLiteral("discard"), QStringLiteral("write:CR"), QStringLiteral("read"),                   // 20261005 ZJH 补 CR
        QStringLiteral("close"),
    };
    INFO("实际顺序：", events.join(QStringLiteral(" | ")).toStdString());
    CHECK(events == expect);
}

TEST_CASE("S-FRM-02 评审 F2：开链路那一问一答只用读交换剩下的时限，整次投递不超过一个请求时限") {
    auto pShared = std::make_shared<DelayShared>();
    // 20261005 ZJH E1 临到时限（300 ms 里的第 250 ms）才到；之后的 CR 永远不回
    pShared->replies = {{250, QByteArrayLiteral("E1\r")}};
    KeyencePcLinkBvOptions opts;
    opts.bOpenLinkOnE1 = true;
    MasterChannelOptions o;
    o.strAddrPrefix = QStringLiteral("DM");
    o.nRequestTimeoutMs = 300;
    MasterChannel ch(QStringLiteral("delay"), std::make_unique<DelayTransport>(pShared),
                     std::make_unique<KeyencePcLinkBv>(opts), o);
    QString strErr;
    REQUIRE(ch.start(&strErr));
    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::None;
    QElapsedTimer t;
    t.start();
    CHECK_FALSE(ch.readWords(100, 1, &out, &strErr, &eKind));
    const qint64 nMs = t.elapsed();   // 20261005 ZJH 整次投递的耗时
    // 20261005 ZJH 修正前：250 + 300（CR 给满一个时限）≈ 550 ms，调用方等 300 + 250 = 550 ms 会先放弃；
    // 修正后：CR 只给剩下的约 50 ms，整次 ≈ 300 ms。上限留 120 ms 调度余量
    CHECK(nMs < 420);
    CHECK(kindName(eKind) == "Timeout");   // 20261005 ZJH 开链路本身超时：改报更严重的那个原因（不是调用方放弃）
    QStringList events;
    {
        QMutexLocker lk(&pShared->mtx);
        events = pShared->events;
    }
    INFO("实际顺序：", events.join(QStringLiteral(" | ")).toStdString());
    CHECK(events.contains(QStringLiteral("write:CR")));   // 20261005 ZJH 时限还剩，CR 照发
    ch.stop();
}

// ============================================================================
// 20261029 ZJH 全仓审核 A4（通信）第 2、3、9 条
// ============================================================================

// 20261029 ZJH 审核 A4-2：超时不断链口径下，上一笔的迟到应答落在「下一笔已经发出、它自己的应答还没到」这段窗口里。
// 发送前的 discardInput 清不到它（那一刻它还在路上）；Modbus TCP 有事务号，必须认出它不是本笔的、丢掉接着收。
// 时间线（时限 400 ms）：第 1 笔 0 ms 发出、应答 600 ms 才到 → 400 ms 超时（链路保持）→ 第 2 笔约 400 ms 发出、应答 300 ms 后（约 700 ms）到；
// 第 1 笔的迟到应答约 600 ms 到 —— 正好落在第 2 笔发出之后、它自己的应答之前（原用例 msleep(400) 让迟到帧在下一笔之前到，照不出这一段）
TEST_CASE("审核 A4-2：超时不断链下，上一笔的迟到应答落在下一笔发出之后——Modbus TCP 核事务号丢掉它，读数不错位") {
    FakePlc plc(FakePlc::Dialect::ModbusTcp);   // 20261029 ZJH Modbus TCP 方言（应答回显事务号）
    QString strErr;                              // 20261029 ZJH 失败原因
    REQUIRE(plc.listen(&strErr));
    plc.poke(100, {0x1111});                     // 20261029 ZJH 第 1 笔读的地址
    plc.poke(200, {0x2222});                     // 20261029 ZJH 第 2 笔读的地址：两笔的值不同，错位一眼看得出
    plc.setResponseDelayMs(600);                 // 20261029 ZJH 第 1 笔的应答 600 ms 后才到（比 400 ms 的时限晚）
    auto pCh = channelTo(plc, std::make_unique<ModbusTcp>(1), QString(), 400, 1500, true);   // 20261029 ZJH 超时不断链
    REQUIRE(pCh->start(&strErr));
    QVector<quint16> out;                        // 20261029 ZJH 读出的字
    CommErrorKind eKind = CommErrorKind::None;   // 20261029 ZJH 失败分类
    CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr, &eKind));   // 20261029 ZJH 第 1 笔超时
    CHECK(kindName(eKind) == "Timeout");
    CHECK(pCh->state() == LinkState::Connected);  // 20261029 ZJH 链路保持
    plc.setResponseDelayMs(300);                 // 20261029 ZJH 第 2 笔的应答 300 ms 后到（第 1 笔的迟到应答已排在约 600 ms 处）
    out.clear();
    eKind = CommErrorKind::Timeout;
    REQUIRE_MESSAGE(pCh->readWords(200, 1, &out, &strErr, &eKind), strErr.toStdString());
    CHECK(kindName(eKind) == "None");
    REQUIRE(out.size() == 1);
    CHECK(out[0] == 0x2222);                     // 20261029 ZJH 修复前这里读到的是第 1 笔迟到的 0x1111
    CHECK(plc.connectionCount() == 1);           // 20261029 ZJH 从头到尾一条连接
    pCh->stop();
    plc.stop();
}

// 20261029 ZJH 审核 A4-2（主控收窄影响面）：事务号与写回显只在 keepLinkOnTimeout 下核。缺陷只存在于这个口径——
// 不开时超时即断链，迟到应答到不了新连接；现场有不回显事务号（恒回 0）的网关，缺省口径下升级后不许整条通讯变超时。
// 回放夹具按字节比请求、回固定应答：事务号恒 0、FC06 回显的值也不对
TEST_CASE("审核 A4-2 兼容：keepLinkOnTimeout 关时事务号 / 写回显不一致照收；开时事务号不一致的被丢弃、写回显不符报 Decode") {
    ModbusTcp ref(1);   // 20261029 ZJH 照通道的编码算期望请求（事务号从 1 起，两个通道各自从 1 起）
    const QByteArray reqRead = ref.encodeReadWords(QStringLiteral("100"), 1);         // 20261029 ZJH 事务号 1
    const QByteArray reqWrite = ref.encodeWriteWords(QStringLiteral("100"), {7});     // 20261029 ZJH 事务号 2（FC06）
    const QByteArray rspRead0 = ModbusTcp::buildMbap(0, 1, QByteArray::fromHex("03021234"));      // 20261029 ZJH 事务号恒 0 的读应答
    const QByteArray rspWrite0 = ModbusTcp::buildMbap(0, 1, QByteArray::fromHex("0600640008"));   // 20261029 ZJH 事务号 0、回显值 8（不是 7）
    const QByteArray rspWrite2 = ModbusTcp::buildMbap(2, 1, QByteArray::fromHex("0600640008"));   // 20261029 ZJH 事务号对、回显值不对
    QString strErr;   // 20261029 ZJH 失败原因
    {
        // 20261029 ZJH 缺省口径（keepLink 关）：照旧不核，两笔都成
        FakePlc plc(FakePlc::Dialect::ModbusTcp);
        REQUIRE(plc.listen(&strErr));
        plc.setReplay({{reqRead, rspRead0}, {reqWrite, rspWrite0}});
        auto pCh = channelTo(plc, std::make_unique<ModbusTcp>(1), QString(), 300, 1500, false);
        REQUIRE(pCh->start(&strErr));
        QVector<quint16> out;                        // 20261029 ZJH 读出的字
        CommErrorKind eKind = CommErrorKind::Timeout;   // 20261029 ZJH 失败分类
        REQUIRE_MESSAGE(pCh->readWords(100, 1, &out, &strErr, &eKind), strErr.toStdString());   // 20261029 ZJH 事务号 0 照收
        REQUIRE(out.size() == 1);
        CHECK(out[0] == 0x1234);
        eKind = CommErrorKind::Timeout;
        CHECK_MESSAGE(pCh->writeWords(100, {7}, &strErr, &eKind), strErr.toStdString());   // 20261029 ZJH 事务号 0、回显不符照收
        CHECK(kindName(eKind) == "None");
        INFO("回放不符：", plc.replayErrors().join(QStringLiteral(" | ")).toStdString());
        CHECK(plc.replayErrors().isEmpty());
        pCh->stop();
        plc.stop();
    }
    {
        // 20261029 ZJH keepLink 口径：事务号不一致的是迟到帧，丢掉等到超时；写回显不符报 Decode（不冒充写成功）
        FakePlc plc(FakePlc::Dialect::ModbusTcp);
        REQUIRE(plc.listen(&strErr));
        plc.setReplay({{reqRead, rspRead0}, {reqWrite, rspWrite2}});
        auto pCh = channelTo(plc, std::make_unique<ModbusTcp>(1), QString(), 300, 1500, true);
        REQUIRE(pCh->start(&strErr));
        QVector<quint16> out;                        // 20261029 ZJH 读出的字
        CommErrorKind eKind = CommErrorKind::None;   // 20261029 ZJH 失败分类
        CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr, &eKind));
        CHECK(kindName(eKind) == "Timeout");         // 20261029 ZJH 事务号 0 ≠ 1：被丢弃，等满时限
        eKind = CommErrorKind::None;
        CHECK_FALSE(pCh->writeWords(100, {7}, &strErr, &eKind));
        CHECK(kindName(eKind) == "Decode");          // 20261029 ZJH 回显值 8 ≠ 7：不是本笔写的应答
        INFO("回放不符：", plc.replayErrors().join(QStringLiteral(" | ")).toStdString());
        CHECK(plc.replayErrors().isEmpty());
        pCh->stop();
        plc.stop();
    }
}

// 20261029 ZJH 审核 A4-3：两个调用方共用一个主站通道。甲的读把通道线程占满一个时限，乙的写排在后面；
// 乙开始发的时候离它自己投递已经过了约一个时限，再等应答 450 ms 就越过了调用方「投递起 T + 250 ms」的等待。
// 修复前：调用方到点置弃置就返回「没写成」，通道线程却照样把写发完、PLC 执行了；
// 修复后（三态 CAS）：调用方抢弃置抢不到（通道线程已在做）就接着等，拿到真结论「写成了」
TEST_CASE("审核 A4-3：调用方等不及时这一笔已经在发——不报「没写成」，接着等通道线程给真结论") {
    auto pShared = std::make_shared<DelayShared>();   // 20261029 ZJH 替身传输的脚本与记录
    // 20261029 ZJH 第 1 条（甲的读）：永远不来，通道线程等满 500 ms；第 2 条（乙的写）：450 ms 后回 OK
    pShared->replies = {{100000, QByteArray()}, {450, QByteArrayLiteral("OK\r")}};
    MasterChannelOptions o;                          // 20261029 ZJH 通道选项
    o.strAddrPrefix = QStringLiteral("DM");
    o.nRequestTimeoutMs = 500;
    o.bKeepLinkOnTimeout = true;                     // 20261029 ZJH 甲超时后链路保持，乙才走得到发送那一步
    MasterChannel ch(QStringLiteral("shared"), std::make_unique<DelayTransport>(pShared),
                     std::make_unique<KeyencePcLinkBv>(), o);
    QString strErr;                                  // 20261029 ZJH 失败原因
    REQUIRE(ch.start(&strErr));
    // 20261029 ZJH 甲在自己的线程里读（先投递）
    std::thread thA([&ch] {
        QVector<quint16> outA;   // 20261029 ZJH 甲读出的字（不判：甲注定超时）
        QString strErrA;         // 20261029 ZJH 甲的原因
        (void)ch.readWords(100, 1, &outA, &strErrA);
    });
    QThread::msleep(50);                             // 20261029 ZJH 让甲先投递、先占住通道线程
    CommErrorKind eKind = CommErrorKind::Timeout;    // 20261029 ZJH 乙的失败分类
    const bool bOk = ch.writeWords(100, {7}, &strErr, &eKind);   // 20261029 ZJH 乙写
    thA.join();
    CHECK_MESSAGE(bOk, strErr.toStdString());        // 20261029 ZJH 修复前：报「请求超时」，而写其实已经发出、PLC 回了 OK
    CHECK(kindName(eKind) == "None");
    QStringList events;                              // 20261029 ZJH 替身记下的调用
    {
        QMutexLocker lk(&pShared->mtx);
        events = pShared->events;
    }
    INFO("实际顺序：", events.join(QStringLiteral(" | ")).toStdString());
    CHECK(events.contains(QStringLiteral("write:WRS DM00100.H 0001 0007")));   // 20261029 ZJH 写确实发出去了
    ch.stop();
}

// 20261029 ZJH 审核 A4-9：写阶段卡住（串口 CTS 拉低、TCP 对端零窗口）时，写与读各给满一个时限 → 一笔最坏 2T，越过停机预算。
// 修复后写与读共用一个截止：写卡了 250 ms，读只剩约 50 ms，整笔约 300 ms
TEST_CASE("审核 A4-9：写阶段阻塞时写与读共用一个截止，一笔交换不超过一个请求时限") {
    auto pShared = std::make_shared<DelayShared>();   // 20261029 ZJH 替身传输的脚本与记录
    pShared->nWriteDelayMs = 250;                    // 20261029 ZJH 每次写阻塞 250 ms；没有脚本应答 = PLC 不回
    MasterChannelOptions o;                          // 20261029 ZJH 通道选项
    o.strAddrPrefix = QStringLiteral("DM");
    o.nRequestTimeoutMs = 300;
    MasterChannel ch(QStringLiteral("slowwrite"), std::make_unique<DelayTransport>(pShared),
                     std::make_unique<KeyencePcLinkBv>(), o);
    QString strErr;                                  // 20261029 ZJH 失败原因
    REQUIRE(ch.start(&strErr));
    QVector<quint16> out;                            // 20261029 ZJH 读出的字（注定读不到）
    CommErrorKind eKind = CommErrorKind::None;       // 20261029 ZJH 失败分类
    QElapsedTimer t;                                 // 20261029 ZJH 整次投递的耗时
    t.start();
    CHECK_FALSE(ch.readWords(100, 1, &out, &strErr, &eKind));
    const qint64 nMs = t.elapsed();                  // 20261029 ZJH 整次投递用了多久
    INFO("耗时 ms：", nMs);
    // 20261029 ZJH 修复前：写 250 + 读给满 300 ≈ 550 ms；修复后 ≈ 300 ms。上限留 120 ms 调度余量（同评审 F2 那条）
    CHECK(nMs < 420);
    CHECK(kindName(eKind) == "Timeout");             // 20261029 ZJH 读应答超时（不是调用方放弃）
    ch.stop();
}
