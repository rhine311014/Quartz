// 20261102 ZJH 决定 U2 删 BV：通信通道 → 字读写适配器 ChannelWordIo（原 AlignAssembler 里的 BvChannelWordIo，装配工位与产线控制服务用）。
// 用例从已删除的 TestAlignAssembler.cpp 原样搬来（S-FRM-05）：FakePlc（基恩士上位链路 BV 方言、真 TCP）+ 真主站通道。
// 过滤用 ASCII 文件名：build/Debug/quartz_tests.exe -sf="*TestChannelWordIo*"。
#include <doctest/doctest.h>
#include "ChannelWordIo.h"          // 被测
#include "FakePlc.h"                // 假 PLC
#include "HalconEngine.h"           // HALCON 初始化（同原用例）
#include "MasterChannel.h"          // 真主站通道
#include "TcpClientTransport.h"     // TCP 传输
#include "协议/KeyencePcLinkBv.h"   // 基恩士上位链路 BV 方言
#include <QElapsedTimer>
#include <QThread>
#include <QVector>
#include <functional>
#include <memory>

using quartz::align::BvIoError;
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
    BvIoError eErr = BvIoError::None;
    QString strMsg;
    QVector<quint16> vecOut;
    // 20261006 ZJH ① 没绑：链路不通，原文点名通道
    CHECK_FALSE(io.readWords(100, 4, &vecOut, &eErr, &strMsg));
    CHECK(eErr == BvIoError::LinkDown);
    CHECK(strMsg.contains(QStringLiteral("bv_test")));
    CHECK(io.maxWords() == 0);
    // 20261006 ZJH ② 绑一条单帧 16 字的 BV 方言主站
    quartz::comm::MasterChannelOptions o;
    o.nRequestTimeoutMs = 300;
    o.strAddrPrefix = QStringLiteral("DM");
    o.bKeepLinkOnTimeout = true;
    quartz::comm::KeyencePcLinkBvOptions bvOpts;
    bvOpts.nMaxWordsPerRequest = 16;
    quartz::comm::MasterChannel ch(QStringLiteral("bv_test"),
                                   std::make_unique<quartz::comm::TcpClientTransport>(QStringLiteral("127.0.0.1"), plc.port(), 1000),
                                   std::make_unique<quartz::comm::KeyencePcLinkBv>(bvOpts), o);
    REQUIRE_MESSAGE(ch.start(&strErr), strErr.toStdString());
    io.bind(&ch);
    CHECK(io.maxWords() == 16);
    // 20261006 ZJH 往返：写进去读回来（FakePlc 自己维护寄存器，不是回声）
    REQUIRE(waitFor([&] { return io.writeWords(200, {1, 2, 3, 0xFFFF}, &eErr, &strMsg); }, 3000));
    CHECK(eErr == BvIoError::None);
    REQUIRE(io.readWords(200, 4, &vecOut, &eErr, &strMsg));
    CHECK(vecOut == QVector<quint16>{1, 2, 3, 0xFFFF});
    CHECK(plc.peek(200, 4) == QVector<quint16>{1, 2, 3, 0xFFFF});
    // 20261006 ZJH ③ 超过单帧上限：不发、编码失败
    const int nReqBefore = plc.requestCount();
    CHECK_FALSE(io.writeWords(200, QVector<quint16>(17, 7), &eErr, &strMsg));
    CHECK(eErr == BvIoError::Encode);
    CHECK_FALSE(io.readWords(200, 17, &vecOut, &eErr, &strMsg));
    CHECK(eErr == BvIoError::Encode);
    CHECK(plc.requestCount() == nReqBefore);   // 20261006 ZJH 一笔都没发
    // 20261006 ZJH ④ PLC 拒绝：下一笔回 E0
    plc.failNth(plc.requestCount() + 1, FakePlc::FailKind::Nak);
    CHECK_FALSE(io.readWords(200, 4, &vecOut, &eErr, &strMsg));
    CHECK(eErr == BvIoError::PlcNak);
    // 20261006 ZJH ⑤ 收下不回：超时（超时不断链，下一笔照常）
    plc.failNth(plc.requestCount() + 1, FakePlc::FailKind::Silent);
    CHECK_FALSE(io.readWordsOpenLinkOnReject(200, 4, &vecOut, &eErr, &strMsg));
    CHECK(eErr == BvIoError::Timeout);
    REQUIRE(waitFor([&] { return io.readWords(200, 4, &vecOut, &eErr, &strMsg); }, 3000));
    CHECK(eErr == BvIoError::None);
    io.reopenIfFaulted();   // 20261006 ZJH 只投递，不阻塞
    io.bind(nullptr);       // 20261006 ZJH 解绑：之后按链路不通
    CHECK_FALSE(io.writeWords(200, {1}, &eErr, &strMsg));
    CHECK(eErr == BvIoError::LinkDown);
    ch.stop();
    plc.stop();
}
