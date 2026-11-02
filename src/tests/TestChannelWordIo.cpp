// 20261102 ZJH 决定 U2 删 BV：通信通道 → 字读写适配器 ChannelWordIo（原 AlignAssembler 里的 BvChannelWordIo，装配工位与产线控制服务用）。
// 用例从已删除的 TestAlignAssembler.cpp 原样搬来（S-FRM-05）：FakePlc（基恩士上位链路、真 TCP）+ 真主站通道。
// 20261102 ZJH 第 3 刀 P3（D2）：BV 口径方言删了，主站改用普通基恩士上位链路（一帧 64 字）。
// 过滤用 ASCII 文件名：build/Debug/quartz_tests.exe -sf="*TestChannelWordIo*"。
#include <doctest/doctest.h>
#include "ChannelWordIo.h"          // 被测
#include "FakePlc.h"                // 假 PLC
#include "HalconEngine.h"           // HALCON 初始化（同原用例）
#include "MasterChannel.h"          // 真主站通道
#include "TcpClientTransport.h"     // TCP 传输
#include "协议/KeyencePcLink.h"     // 20261102 ZJH 基恩士上位链路（十进制口径，一帧 64 字）
#include <QElapsedTimer>
#include <QThread>
#include <QVector>
#include <functional>
#include <memory>

using quartz::vision::WordIoError;   // 20261102 ZJH 第 3 刀 P3（D3）：原 align::BvIoError 改名
using quartz::app::ChannelWordIo;
using quartz::test::FakePlc;

namespace {

// 20261006 ZJH 轮询等条件成立（最多 nMaxMs 毫秒，每 5 ms 看一次），超时再看最后一次
bool waitFor(const std::function<bool()>& fn, int nMaxMs) {
    QElapsedTimer t;      // 20261006 ZJH 计时
    t.start();
    // 20261006 ZJH 没到时限就一直看
    while (t.elapsed() < nMaxMs) {
        if (fn()) return true;   // 20261006 ZJH 成立了
        QThread::msleep(5);      // 20261006 ZJH 歇一下再看
    }
    return fn();   // 20261006 ZJH 时限到了最后看一次
}

}  // namespace

TEST_CASE("S-FRM-05 ChannelWordIo: unbound is link down, over the frame limit is not sent (encode), real channel round trip, PLC reject is PlcNak, timeout is Timeout") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    FakePlc plc(FakePlc::Dialect::PcLink, 1024);
    QString strErr;
    REQUIRE_MESSAGE(plc.listen(&strErr), strErr.toStdString());
    ChannelWordIo io(QStringLiteral("bv_test"));
    WordIoError eErr = WordIoError::None;
    QString strMsg;
    QVector<quint16> vecOut;
    // 20261006 ZJH ① 没绑：链路不通，原文点名通道
    CHECK_FALSE(io.readWords(100, 4, &vecOut, &eErr, &strMsg));
    CHECK(eErr == WordIoError::LinkDown);
    CHECK(strMsg.contains(QStringLiteral("bv_test")));
    CHECK(io.maxWords() == 0);
    // 20261102 ZJH ② 绑一条基恩士上位链路主站（单帧固定 64 字）
    quartz::comm::MasterChannelOptions o;
    o.nRequestTimeoutMs = 300;
    o.strAddrPrefix = QStringLiteral("DM");
    o.nReconnectIntervalMs = 100;   // 20261102 ZJH 「超时不断链」随 BV 删了：超时即断链，100 ms 一次重连，⑤ 不必等 1 s 的退避
    quartz::comm::MasterChannel ch(QStringLiteral("bv_test"),
                                   std::make_unique<quartz::comm::TcpClientTransport>(QStringLiteral("127.0.0.1"), plc.port(), 1000),
                                   std::make_unique<quartz::comm::KeyencePcLink>(), o);
    REQUIRE_MESSAGE(ch.start(&strErr), strErr.toStdString());
    io.bind(&ch);
    CHECK(io.maxWords() == 64);   // 20261102 ZJH 适配器报的是通道的单帧上限
    // 20261006 ZJH 往返：写进去读回来（FakePlc 自己维护寄存器，不是回声）
    REQUIRE(waitFor([&] { return io.writeWords(200, {1, 2, 3, 0xFFFF}, &eErr, &strMsg); }, 3000));
    CHECK(eErr == WordIoError::None);
    REQUIRE(io.readWords(200, 4, &vecOut, &eErr, &strMsg));
    CHECK(vecOut == QVector<quint16>{1, 2, 3, 0xFFFF});
    CHECK(plc.peek(200, 4) == QVector<quint16>{1, 2, 3, 0xFFFF});
    // 20261006 ZJH ③ 超过单帧上限：不发、编码失败
    const int nReqBefore = plc.requestCount();
    CHECK_FALSE(io.writeWords(200, QVector<quint16>(65, 7), &eErr, &strMsg));   // 20261102 ZJH 65 > 64
    CHECK(eErr == WordIoError::Encode);
    CHECK_FALSE(io.readWords(200, 65, &vecOut, &eErr, &strMsg));   // 20261102 ZJH 65 > 64
    CHECK(eErr == WordIoError::Encode);
    CHECK(plc.requestCount() == nReqBefore);   // 20261006 ZJH 一笔都没发
    // 20261006 ZJH ④ PLC 拒绝：下一笔回 E0
    plc.failNth(plc.requestCount() + 1, FakePlc::FailKind::Nak);
    CHECK_FALSE(io.readWords(200, 4, &vecOut, &eErr, &strMsg));
    CHECK(eErr == WordIoError::PlcNak);
    // 20261102 ZJH ⑤ 收下不回：超时（超时即断链，重连之后下一笔照常）
    plc.failNth(plc.requestCount() + 1, FakePlc::FailKind::Silent);
    CHECK_FALSE(io.readWords(200, 4, &vecOut, &eErr, &strMsg));   // 20261102 ZJH 第 3 刀 P3：「被拒补发开链路的读」随 BV 协议层删了，改用普通读
    CHECK(eErr == WordIoError::Timeout);
    // 20261102 ZJH 重连之前的读快速失败（链路不通），等重连定时器连回来就成
    REQUIRE(waitFor([&] { return io.readWords(200, 4, &vecOut, &eErr, &strMsg); }, 3000));
    CHECK(eErr == WordIoError::None);
    io.bind(nullptr);       // 20261006 ZJH 解绑：之后按链路不通
    CHECK_FALSE(io.writeWords(200, {1}, &eErr, &strMsg));
    CHECK(eErr == WordIoError::LinkDown);
    ch.stop();
    plc.stop();
}
