// 20260913 ZJH HC6-T2：主从链路的帧格式（架构文档 §8.4）。
//
// 格式本身文档已经定死：magic "QZLK"(4) | ver u16 | type u16 | seq u32 | len u32 | payload | crc32。
// 这一组用例真正照的是**健壮性**——一条 7×24 的链路上，网线抖一下、对端半路重启、
// 有人往端口上灌垃圾，都是迟早会发生的事：
//   ① 往返一致；
//   ② **CRC-32 与公开向量对得上**（不然两台机各算各的，永远不通）；
//   ③ 按任意边界切开重组，逐字节喂也要能拼回来；
//   ④ 一次到达多帧要能全取出来；
//   ⑤ 前面有垃圾时**向前找下一个 magic 重新对齐**，不是就此卡死；
//   ⑥ CRC 坏的帧丢掉，而且流要能继续——坏一帧不能毁掉整条链路；
//   ⑦ 长度字段被污染成天文数字时**不分配内存**就拒掉；
//   ⑧ 版本不认识的帧跳过，但**流仍然对齐**（长度是可信的，所以跳得准）。
#include "LinkFrame.h"
#include <doctest/doctest.h>
#include <QByteArray>

using namespace quartz::link;

namespace {

LinkFrame frameOf(LinkMsgType type, quint32 nSeq, const QByteArray& payload) {
    LinkFrame f;
    f.type = type;
    f.nSeq = nSeq;
    f.payload = payload;
    return f;
}

}

TEST_CASE("链路帧 ①: 编码解码往返一致") {
    const QByteArray body = QByteArrayLiteral("{\"station\":\"工位1\",\"ok\":true}");
    const QByteArray wire = encodeFrame(frameOf(LinkMsgType::RunRecord, 42, body));
    CHECK(wire.size() == LinkFrame::kHeaderBytes + body.size() + LinkFrame::kCrcBytes);
    CHECK(wire.left(4) == QByteArrayLiteral("QZLK"));

    FrameParser parser;
    parser.append(wire);
    LinkFrame got;
    REQUIRE(parser.next(&got));
    CHECK(got.type == LinkMsgType::RunRecord);
    CHECK(got.nSeq == 42);
    CHECK(got.payload == body);
    CHECK(got.nVersion == LinkFrame::kProtocolVersion);
    CHECK_FALSE(parser.next(&got));        // 只有一帧
    CHECK(parser.buffered() == 0);         // 取完不留残渣
    CHECK(parser.stats().nFrames == 1);

    // 空载荷也要能过（心跳就是空的）
    FrameParser p2;
    p2.append(encodeFrame(frameOf(LinkMsgType::Heartbeat, 1, QByteArray())));
    LinkFrame hb;
    REQUIRE(p2.next(&hb));
    CHECK(hb.type == LinkMsgType::Heartbeat);
    CHECK(hb.payload.isEmpty());
}

TEST_CASE("链路帧 ②: CRC-32 与公开向量对得上") {
    // 20260913 ZJH 这一条是**互通性**的根：CRC-32/IEEE 对 "123456789" 的校验值是
    // 0xCBF43926，这是各家实现都会拿来自检的标准向量。对不上就意味着我们这一份是自创的，
    // 将来跟任何别的实现（甚至我们自己换个库）都不通，而且要到联机那天才发现
    CHECK(crc32Of(QByteArrayLiteral("123456789")) == 0xCBF43926u);
    CHECK(crc32Of(QByteArray()) == 0u);
    // 差一个位就要变：这条挡住「算了但算错了还恰好自洽」
    CHECK(crc32Of(QByteArrayLiteral("123456789")) != crc32Of(QByteArrayLiteral("123456780")));
}

TEST_CASE("链路帧 ③: 按任意边界切开，逐字节喂也能拼回来") {
    // 20260913 ZJH TCP 不保证边界。半包、粘包是常态而不是异常
    const QByteArray body = QByteArrayLiteral("0123456789abcdefghij");
    const QByteArray wire = encodeFrame(frameOf(LinkMsgType::PushFlow, 7, body));

    FrameParser parser;
    LinkFrame got;
    for (int i = 0; i < wire.size(); ++i) {
        parser.append(wire.mid(i, 1));
        if (i < wire.size() - 1) {
            CHECK_FALSE(parser.next(&got));   // 最后一个字节到达之前，一帧都不该出
        }
    }
    REQUIRE(parser.next(&got));
    CHECK(got.payload == body);
    CHECK(got.nSeq == 7);
}

TEST_CASE("链路帧 ④: 一次到达多帧，全部取得出来") {
    QByteArray wire;
    for (quint32 i = 1; i <= 5; ++i) {
        wire += encodeFrame(frameOf(LinkMsgType::Trigger, i, QByteArray::number(static_cast<int>(i))));
    }
    FrameParser parser;
    parser.append(wire);
    for (quint32 i = 1; i <= 5; ++i) {
        LinkFrame got;
        REQUIRE(parser.next(&got));
        CHECK(got.nSeq == i);
        CHECK(got.payload == QByteArray::number(static_cast<int>(i)));
    }
    LinkFrame none;
    CHECK_FALSE(parser.next(&none));
    CHECK(parser.stats().nFrames == 5);
}

TEST_CASE("链路帧 ⑤: 前面有垃圾时向前找下一个 magic 重新对齐") {
    // 20260913 ZJH 对端半路重启、端口上被灌了别的协议的数据，都会让流里出现非帧字节。
    // 正确的行为是**向前扫**找下一个 magic，而不是就此卡死或把整条链路判死
    const QByteArray body = QByteArrayLiteral("payload-after-garbage");
    QByteArray wire = QByteArrayLiteral("这里是一段垃圾数据XYZ");
    const qsizetype nGarbage = wire.size();   // 20260929 ZJH 垃圾字节数：解析器应当恰好丢掉这么多
    wire += encodeFrame(frameOf(LinkMsgType::Alarm, 99, body));

    FrameParser parser;
    parser.append(wire);
    LinkFrame got;
    REQUIRE(parser.next(&got));
    CHECK(got.type == LinkMsgType::Alarm);
    CHECK(got.payload == body);
    CHECK(parser.stats().nResyncs >= 1);
    CHECK(parser.stats().nDiscardedBytes == static_cast<quint64>(nGarbage));
}

TEST_CASE("链路帧 ⑥: CRC 坏的帧丢掉，但流要能继续") {
    // 20260913 ZJH 坏一帧不能毁掉整条链路——重连的代价远大于丢一帧
    const QByteArray good1 = encodeFrame(frameOf(LinkMsgType::Heartbeat, 1, QByteArrayLiteral("a")));
    QByteArray bad = encodeFrame(frameOf(LinkMsgType::Heartbeat, 2, QByteArrayLiteral("b")));
    bad[bad.size() - 1] = static_cast<char>(bad.at(bad.size() - 1) ^ 0xFF);   // 翻掉 CRC 的最后一字节
    const QByteArray good2 = encodeFrame(frameOf(LinkMsgType::Heartbeat, 3, QByteArrayLiteral("c")));

    FrameParser parser;
    parser.append(good1 + bad + good2);
    LinkFrame got;
    REQUIRE(parser.next(&got));
    CHECK(got.nSeq == 1);
    REQUIRE(parser.next(&got));
    CHECK(got.nSeq == 3);              // 坏的那帧被跳过，好的那帧照样拿得到
    CHECK(parser.stats().nBadCrc == 1);
    CHECK(parser.stats().nFrames == 2);
}

TEST_CASE("链路帧 ⑦: 长度字段被污染时不分配内存就拒掉") {
    // 20260913 ZJH 长度字段是**从线上来的不可信数据**。污染成 4 GB 时若先按它分配再校验，
    // 一个坏字节就能把进程打爆——必须在分配之前就按上限拒掉
    QByteArray wire = encodeFrame(frameOf(LinkMsgType::ImageChunk, 5, QByteArrayLiteral("x")));
    // 长度字段在 magic(4) + ver(2) + type(2) + seq(4) 之后，大端 u32
    const int nLenAt = 12;
    wire[nLenAt]     = static_cast<char>(0x7F);
    wire[nLenAt + 1] = static_cast<char>(0xFF);
    wire[nLenAt + 2] = static_cast<char>(0xFF);
    wire[nLenAt + 3] = static_cast<char>(0xFF);

    FrameParser parser;
    parser.append(wire);
    LinkFrame got;
    CHECK_FALSE(parser.next(&got));
    CHECK(parser.stats().nOversized == 1);
    // 拒掉之后要能继续：后面来的好帧仍然取得到
    parser.append(encodeFrame(frameOf(LinkMsgType::Heartbeat, 6, QByteArray())));
    REQUIRE(parser.next(&got));
    CHECK(got.nSeq == 6);
}

TEST_CASE("链路帧 ⑧: 版本不认识的帧跳过，但流仍然对齐") {
    // 20260913 ZJH 版本不对时长度字段本身仍是可信的（格式的前 16 字节是跨版本稳定的），
    // 所以能**精确跳过**这一帧而不是去扫 magic——跳得准，后面那帧一个字节不丢。
    // 这是将来滚动升级（主从两端版本不一致）时不至于整条链路瘫痪的前提
    QByteArray odd = encodeFrame(frameOf(LinkMsgType::Hello, 1, QByteArrayLiteral("future-payload")));
    odd[4] = static_cast<char>(0x00);
    odd[5] = static_cast<char>(0x63);   // ver = 99，我们不认识
    // 20260913 ZJH 改了版本号就要把 CRC 重算，否则这一条测的会变成 ⑥ 的坏 CRC 路径
    rewriteCrcForTest(&odd);

    const QByteArray good = encodeFrame(frameOf(LinkMsgType::Heartbeat, 2, QByteArrayLiteral("ok")));
    FrameParser parser;
    parser.append(odd + good);
    LinkFrame got;
    REQUIRE(parser.next(&got));
    CHECK(got.nSeq == 2);               // 直接拿到后面那帧
    CHECK(got.payload == QByteArrayLiteral("ok"));
    CHECK(parser.stats().nBadVersion == 1);
    CHECK(parser.stats().nResyncs == 0);   // 是**精确跳过**，不是扫 magic 找回来的
}
