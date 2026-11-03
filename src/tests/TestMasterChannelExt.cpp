// 20261005 ZJH BetterVision 对位复刻 P1-2（A 阶段 第 4、5 条）：主站通道的三处扩展。
//   ① 每笔事务**发送之前**清接收方向（S-FRM-05，BV 发送前清空接收队列）：替身传输记录调用顺序钉住先后，
//      真 TCP 上用「迟到的重复应答」钉住效果——不清的话下一笔会把上一笔的迟到帧当成自己的应答；
//   ② 读写失败的分类 CommErrorKind（LinkDown / Timeout / PlcNak / Encode / Decode）：每一类都有一条用例造出来；
//   ③ 通道暴露单帧上限（主站 = 协议上限，从站 = 映像字数）与固定重连间隔（S-FRM-05「下次心跳重连」）
// 20261102 ZJH 第 3 刀 P3（D2）：原 TestMasterChannelBv.cpp。基恩士上位链路的 BV 口径方言随 BV 删了，用例改用普通上位链路
//（KeyencePcLink，十进制口径）驱动，钉的仍是主站通道本身的行为；「读被拒后补发开链路」那条通道路径只为 BV 口径存在，
// 随之删了，钉它的用例（评审 R3 / F2）一并删
#include <doctest/doctest.h>
#include "CommConfig.h"      // 20261102 ZJH 老配置里已删的 keepLinkOnTimeout 经通道池照常装载
#include "CommErrorKind.h"
#include "CommPool.h"        // 20261102 ZJH 同上
#include "FakePlc.h"
#include "MasterChannel.h"
#include "SlaveChannel.h"
#include "TcpClientTransport.h"
#include "协议/KeyencePcLink.h"
#include "协议/MitsubishiMc3e.h"
#include "协议/ModbusTcp.h"
#include <QElapsedTimer>
#include <QJsonArray>        // 20261102 ZJH 写回的通道表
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
// 20261102 ZJH 「超时不断链」的开关随 BV 删了，参数一并去掉
std::unique_ptr<MasterChannel> channelTo(FakePlc& plc, std::unique_ptr<IProtocol> pProto, const QString& strPrefix,
                                         int nTimeoutMs = 300, int nReconnectMs = 0) {
    MasterChannelOptions o;
    o.nRequestTimeoutMs = nTimeoutMs;
    o.strAddrPrefix = strPrefix;
    o.nReconnectIntervalMs = nReconnectMs;
    return std::make_unique<MasterChannel>(
        QStringLiteral("plc"),
        std::make_unique<TcpClientTransport>(QStringLiteral("127.0.0.1"), plc.port(), 1000),
        std::move(pProto), o);
}

// 20261102 ZJH 轮询等通道连上（最多 nMaxMs 毫秒，每 10 ms 看一次）：断链之后等重连定时器把它连回来
bool waitConnected(const ICommChannel& ch, int nMaxMs) {
    QElapsedTimer t;   // 20261102 ZJH 计时
    t.start();
    // 20261102 ZJH 没连上且没到时限就接着等
    while (ch.state() != LinkState::Connected && t.elapsed() < nMaxMs) QThread::msleep(10);
    return ch.state() == LinkState::Connected;   // 20261102 ZJH 交回最后一次看到的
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

TEST_CASE("S-FRM-05 每笔事务发送之前先清接收方向（替身传输记录调用顺序，被拒那一笔也一样）") {
    auto pShared = std::make_shared<RecordShared>();
    // 20261102 ZJH 普通上位链路的应答：读回 5 位十进制、写回 OK、第三笔回 E1（PLC 拒绝）
    pShared->replies = {QByteArrayLiteral("00001\r"), QByteArrayLiteral("OK\r"), QByteArrayLiteral("E1\r")};
    MasterChannelOptions o;
    o.strAddrPrefix = QStringLiteral("DM");
    MasterChannel ch(QStringLiteral("rec"), std::make_unique<RecordingTransport>(pShared),
                     std::make_unique<KeyencePcLink>(), o);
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
        QStringLiteral("discard"), QStringLiteral("write:RD DM100"), QStringLiteral("read"),
        QStringLiteral("discard"), QStringLiteral("write:WR DM100 0"), QStringLiteral("read"),
        QStringLiteral("discard"), QStringLiteral("write:RD DM100"), QStringLiteral("read"),   // 20261102 ZJH 被拒只算本笔失败，不另发报文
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
    auto pCh = channelTo(plc, std::make_unique<KeyencePcLink>(), QStringLiteral("DM"), 800);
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
    auto pCh = channelTo(plc, std::make_unique<KeyencePcLink>(), QStringLiteral("DM"));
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
    auto pCh = channelTo(plc, std::make_unique<KeyencePcLink>(), QStringLiteral("DM"), 200);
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
    SUBCASE("基恩士上位链路 E4") {
        FakePlc plc(FakePlc::Dialect::PcLink);
        QString strErr;
        REQUIRE(plc.listen(&strErr));
        plc.setExceptionCode(4);
        auto pCh = channelTo(plc, std::make_unique<KeyencePcLink>(), QStringLiteral("DM"));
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
    SUBCASE("基恩士上位链路 E1：报文照旧、只发一笔") {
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
        CHECK(plc.requestCount() == 1);   // 20261102 ZJH 被拒只算本笔失败，不另发报文
        pCh->stop();
        plc.stop();
    }
}

TEST_CASE("S-FRM-05 错误分类：超单帧上限 / 数量不为正 → Encode，一个字节都不发") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    auto pCh = channelTo(plc, std::make_unique<KeyencePcLink>(), QStringLiteral("DM"));
    REQUIRE(pCh->start(&strErr));
    CHECK(pCh->maxWordsPerRequest() == 64);   // 20261102 ZJH 普通上位链路一帧最多 64 字
    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 65, &out, &strErr, &eKind));   // 通道不自动拆包
    CHECK(kindName(eKind) == "Encode");
    eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 0, &out, &strErr, &eKind));
    CHECK(kindName(eKind) == "Encode");
    eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->writeWords(100, QVector<quint16>(65, 0), &strErr, &eKind));
    CHECK(kindName(eKind) == "Encode");
    CHECK(plc.requestCount() == 0);
    pCh->stop();
    plc.stop();
}

TEST_CASE("S-FRM-05 错误分类：应答格式坏 → Decode（回放夹具回非十进制数 / 点数不符 / 认不出的写应答）") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.setReplay({
        {QByteArrayLiteral("RD DM100\r"), QByteArrayLiteral("12AB\r")},         // 20261102 ZJH 不是十进制数：格式错
        {QByteArrayLiteral("RDS DM100 2\r"), QByteArrayLiteral("00001\r")},     // 点数少
        {QByteArrayLiteral("WR DM100 1\r"), QByteArrayLiteral("WHAT\r")},       // 写应答认不出
    });
    auto pCh = channelTo(plc, std::make_unique<KeyencePcLink>(), QStringLiteral("DM"));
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
    auto pCh = channelTo(plc, std::make_unique<KeyencePcLink>(), QStringLiteral("DM"), 800);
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
    // 20261102 ZJH 三种协议三个上限：通道报的就是协议的那一个
    CHECK(channelTo(plc, std::make_unique<KeyencePcLink>(), QStringLiteral("DM"))->maxWordsPerRequest() == 64);
    CHECK(channelTo(plc, std::make_unique<MitsubishiMc3e>(), QStringLiteral("D"))->maxWordsPerRequest() == 960);
    CHECK(channelTo(plc, std::make_unique<ModbusTcp>(1), QString())->maxWordsPerRequest() == 123);
    // 20261005 ZJH 起停之后上限不变（协议已交给工作线程，通道手里是构造时抄的副本）
    auto pCh = channelTo(plc, std::make_unique<KeyencePcLink>(), QStringLiteral("DM"));
    REQUIRE(pCh->start(&strErr));
    CHECK(pCh->maxWordsPerRequest() == 64);
    pCh->stop();
    CHECK(pCh->maxWordsPerRequest() == 64);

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
    auto pCh = channelTo(plc, std::make_unique<KeyencePcLink>(), QStringLiteral("DM"), 500, 100);   // 100 ms 一次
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
// 20261102 ZJH 超时即断链。评审 R1/R2（10-05）加的「超时不断链」口径与心跳重开 reopenIfFaulted、审核 A4-2（10-29）加的
// 迟到应答防护随 BV 删了（决定 U2），钉它们的用例一并删；这一节改钉缺省口径：超时断链、按间隔重连、在新连接上照常读写
// ============================================================================

TEST_CASE("S-FRM-05 超时即断链：读超时后链路断开、下一笔快速失败 LinkDown，超时那一笔只发一次") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.failNth(1, FakePlc::FailKind::Silent);
    auto pCh = channelTo(plc, std::make_unique<KeyencePcLink>(), QStringLiteral("DM"), 150, 1500);
    REQUIRE(pCh->start(&strErr));
    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr, &eKind));
    CHECK(kindName(eKind) == "Timeout");
    CHECK(pCh->state() != LinkState::Connected);
    eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr, &eKind));   // 20261005 ZJH 1.5 s 重连间隔内快速失败
    CHECK(kindName(eKind) == "LinkDown");
    CHECK(plc.requestCount() == 1);   // 20261102 ZJH 超时不重发，快速失败的那一笔一个字节都没发
    pCh->stop();
    plc.stop();
}

// 20261102 ZJH 缺省口径的另一半：断链之后重连定时器按间隔把链路连回来，读写在新连接上照常（连接数每超时一次加一）
TEST_CASE("S-FRM-05 超时即断链：读 / 写超时后按重连间隔连回来，在新连接上照常读写") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.poke(100, {0x0042});
    plc.failNth(1, FakePlc::FailKind::Silent);   // 20261102 ZJH 第 1 笔读：收下不回
    auto pCh = channelTo(plc, std::make_unique<KeyencePcLink>(), QStringLiteral("DM"), 150, 100);   // 20261102 ZJH 100 ms 一次重连
    REQUIRE(pCh->start(&strErr));
    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr, &eKind));
    CHECK(kindName(eKind) == "Timeout");
    REQUIRE(waitConnected(*pCh, 900));   // 20261102 ZJH 退避表第一档是 1000 ms；配了 100 ms 就该远早于它连回来
    out.clear();
    REQUIRE_MESSAGE(pCh->readWords(100, 1, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 1);
    CHECK(out[0] == 0x0042);
    CHECK(plc.connectionCount() == 2);   // 20261102 ZJH 超时断了旧连接，这一笔走的是新连接
    // 20261102 ZJH 写超时同理：断链、连回来、照常写
    plc.failNth(plc.requestCount() + 1, FakePlc::FailKind::Silent);
    eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->writeWords(100, {1}, &strErr, &eKind));
    CHECK(kindName(eKind) == "Timeout");
    REQUIRE(waitConnected(*pCh, 900));
    REQUIRE_MESSAGE(pCh->writeWords(100, {2}, &strErr), strErr.toStdString());
    CHECK(plc.peek(100, 1).value(0) == 2);
    CHECK(plc.connectionCount() == 3);
    pCh->stop();
    plc.stop();
}

// 20261102 ZJH 老方案 / 机台配置里的通道还写着 keepLinkOnTimeout: true：照常装载（CommConfig 当未知键留进 extra、写回不丢），
// 但不再起作用——超时照样断链、按间隔重连后照常读（原用例钉的是「经通道池生效、超时后同一条连接照常读」，反过来了）
TEST_CASE("U2 删 BV：老配置里的 keepLinkOnTimeout 照常装载、不再起作用——超时照样断链，重连后照常读") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.poke(100, {0x0077});
    plc.failNth(1, FakePlc::FailKind::Silent);
    // 20261102 ZJH 老配置：通道级还写着 keepLinkOnTimeout（重连间隔改 100 ms，用例不必等 1.5 s）
    const QByteArray json = QString::fromLatin1(
        R"js({"channels":[{"name":"kv","kind":"master","transport":{"type":"tcpClient","host":"127.0.0.1","port":%1},
        "protocol":{"type":"pcLink"},"requestTimeoutMs":150,"addrPrefix":"DM","reconnectIntervalMs":100,
        "keepLinkOnTimeout":true}]})js").arg(plc.port()).toUtf8();
    CommConfig cfg;
    REQUIRE_MESSAGE(CommConfig::fromJson(QJsonDocument::fromJson(json).object(), &cfg, &strErr), strErr.toStdString());
    REQUIRE(cfg.channels.size() == 1);
    CHECK(cfg.channels[0].extra.value(QStringLiteral("keepLinkOnTimeout")).toBool());   // 20261102 ZJH 当未知键原样留着
    // 20261102 ZJH 写回不丢（与别的未知键同一条前向兼容规则）
    CHECK(cfg.toJson().value(QStringLiteral("channels")).toArray().at(0).toObject().value(QStringLiteral("keepLinkOnTimeout")).toBool());
    CommPool pool;
    REQUIRE_MESSAGE(pool.build(cfg, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(pool.startAll(&strErr), strErr.toStdString());
    ICommChannel* pCh = pool.channel(QStringLiteral("kv"));
    REQUIRE(pCh != nullptr);
    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr, &eKind));
    CHECK(kindName(eKind) == "Timeout");
    REQUIRE(waitConnected(*pCh, 900));   // 20261102 ZJH 超时断了链，等重连定时器连回来
    REQUIRE_MESSAGE(pCh->readWords(100, 1, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 1);
    CHECK(out[0] == 0x0077);
    CHECK(plc.connectionCount() == 2);   // 20261102 ZJH 键不起作用：超时之后走的是新连接
    pool.stopAll();
    plc.stop();
}

// ============================================================================
// 20261029 ZJH 全仓审核 A4（通信）第 2、3、9 条（20261102 ZJH 第 2 条的迟到应答防护随 BV 删了，只留下面这条缺省口径的兼容钉）
// ============================================================================

// 20261102 ZJH 决定 U2 删 BV：迟到应答防护（审核 A4-2：核事务号、核写回显）只为「超时不断链」口径存在，随它删了。
// 钉住缺省口径照旧不核：超时即断链，迟到应答到不了新连接；现场有不回显事务号（恒回 0）的网关，不许整条通讯变超时。
// 回放夹具按字节比请求、回固定应答：事务号恒 0、FC06 回显的值也不对
TEST_CASE("审核 A4-2 兼容：主站通道不核事务号与写回显——事务号恒 0、写回显不符的应答照收") {
    ModbusTcp ref(1);   // 20261029 ZJH 照通道的编码算期望请求（事务号从 1 起，通道也从 1 起）
    const QByteArray reqRead = ref.encodeReadWords(QStringLiteral("100"), 1);         // 20261029 ZJH 事务号 1
    const QByteArray reqWrite = ref.encodeWriteWords(QStringLiteral("100"), {7});     // 20261029 ZJH 事务号 2（FC06）
    const QByteArray rspRead0 = ModbusTcp::buildMbap(0, 1, QByteArray::fromHex("03021234"));      // 20261029 ZJH 事务号恒 0 的读应答
    const QByteArray rspWrite0 = ModbusTcp::buildMbap(0, 1, QByteArray::fromHex("0600640008"));   // 20261029 ZJH 事务号 0、回显值 8（不是 7）
    QString strErr;   // 20261029 ZJH 失败原因
    FakePlc plc(FakePlc::Dialect::ModbusTcp);
    REQUIRE(plc.listen(&strErr));
    plc.setReplay({{reqRead, rspRead0}, {reqWrite, rspWrite0}});
    auto pCh = channelTo(plc, std::make_unique<ModbusTcp>(1), QString(), 300, 1500);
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

// 20261029 ZJH 审核 A4-3：两个调用方共用一个主站通道。甲的读占住通道线程，乙的写排在后面；
// 乙开始发的时候离它自己投递已经过了约 400 ms，再等应答 450 ms 就越过了调用方「投递起 T + 250 ms」的等待。
// 修复前：调用方到点置弃置就返回「没写成」，通道线程却照样把写发完、PLC 执行了；
// 修复后（三态 CAS）：调用方抢弃置抢不到（通道线程已在做）就接着等，拿到真结论「写成了」
// 20261102 ZJH 「超时不断链」删了：原来让甲超时（链路保持）占满一个时限，现在超时即断链、乙走不到发送那一步，
// 改成甲的应答 450 ms 才到（时限 500 ms 以内，链路照常）——时间线：甲 0–450 ms，乙约 50 ms 投递、450 ms 开始、约 900 ms 收到 OK，
// 乙的调用方约 800 ms 到点时这一笔正在发
TEST_CASE("审核 A4-3：调用方等不及时这一笔已经在发——不报「没写成」，接着等通道线程给真结论") {
    auto pShared = std::make_shared<DelayShared>();   // 20261029 ZJH 替身传输的脚本与记录
    // 20261102 ZJH 第 1 条（甲的读）：450 ms 后回一个字；第 2 条（乙的写）：450 ms 后回 OK
    pShared->replies = {{450, QByteArrayLiteral("00001\r")}, {450, QByteArrayLiteral("OK\r")}};
    MasterChannelOptions o;                          // 20261029 ZJH 通道选项
    o.strAddrPrefix = QStringLiteral("DM");
    o.nRequestTimeoutMs = 500;
    MasterChannel ch(QStringLiteral("shared"), std::make_unique<DelayTransport>(pShared),
                     std::make_unique<KeyencePcLink>(), o);
    QString strErr;                                  // 20261029 ZJH 失败原因
    REQUIRE(ch.start(&strErr));
    // 20261029 ZJH 甲在自己的线程里读（先投递）
    std::thread thA([&ch] {
        QVector<quint16> outA;   // 20261102 ZJH 甲读出的字（不判：甲只用来占住通道线程约 450 ms）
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
    CHECK(events.contains(QStringLiteral("write:WR DM100 7")));   // 20261029 ZJH 写确实发出去了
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
                     std::make_unique<KeyencePcLink>(), o);
    QString strErr;                                  // 20261029 ZJH 失败原因
    REQUIRE(ch.start(&strErr));
    QVector<quint16> out;                            // 20261029 ZJH 读出的字（注定读不到）
    CommErrorKind eKind = CommErrorKind::None;       // 20261029 ZJH 失败分类
    QElapsedTimer t;                                 // 20261029 ZJH 整次投递的耗时
    t.start();
    CHECK_FALSE(ch.readWords(100, 1, &out, &strErr, &eKind));
    const qint64 nMs = t.elapsed();                  // 20261029 ZJH 整次投递用了多久
    INFO("耗时 ms：", nMs);
    // 20261029 ZJH 修复前：写 250 + 读给满 300 ≈ 550 ms；修复后 ≈ 300 ms。上限留 120 ms 调度余量
    CHECK(nMs < 420);
    CHECK(kindName(eKind) == "Timeout");             // 20261029 ZJH 读应答超时（不是调用方放弃）
    ch.stop();
}
