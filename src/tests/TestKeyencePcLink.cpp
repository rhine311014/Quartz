// 20260913 ZJH M4-P2 Task7：基恩士 PC-Link。核心判据是「应答数值是**十进制定宽五位**」——
// 当成十六进制解，00123 会读成 291 而不是 123，量纲对、数值全错，产线上极难发现。
// 所以这里逐字符钉住报文字面量，不做「自己编再自己解」的往返：那种往返两头一起错照样过
#include <doctest/doctest.h>
#include "协议/KeyencePcLink.h"

using namespace quartz::comm;

TEST_CASE("PC-Link：读请求按点数分流 RD 与 RDS") {
    KeyencePcLink p;
    CHECK(p.encodeReadWords(QStringLiteral("DM100"), 1) == QByteArrayLiteral("RD DM100\r"));
    CHECK(p.encodeReadWords(QStringLiteral("DM100"), 2) == QByteArrayLiteral("RDS DM100 2\r"));
    // 20260913 ZJH 无前缀补 DM，与 MC 3E 无前缀补 D 是同一类约定
    CHECK(p.encodeReadWords(QStringLiteral("100"), 1) == QByteArrayLiteral("RD DM100\r"));
    CHECK(p.name() == QStringLiteral("pcLink"));
}

TEST_CASE("PC-Link：写请求按点数分流 WR 与 WRS") {
    KeyencePcLink p;
    CHECK(p.encodeWriteWords(QStringLiteral("DM100"), {123}) == QByteArrayLiteral("WR DM100 123\r"));
    CHECK(p.encodeWriteWords(QStringLiteral("DM100"), {1, 2}) == QByteArrayLiteral("WRS DM100 2 1 2\r"));
    CHECK(p.encodeWriteWords(QStringLiteral("DM1"), {0}) == QByteArrayLiteral("WR DM1 0\r"));
}

TEST_CASE("PC-Link：应答数值是十进制不是十六进制") {
    KeyencePcLink p;
    QVector<quint16> out;
    QString strErr;
    REQUIRE_MESSAGE(p.decodeReadWords(QByteArrayLiteral("00123\r"), 1, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 1);
    // 20260913 ZJH 十进制 123。按十六进制解会得到 0x123 = 291
    CHECK(out[0] == 123);

    out.clear();
    REQUIRE(p.decodeReadWords(QByteArrayLiteral("00123 00456\r"), 2, &out, &strErr));
    REQUIRE(out.size() == 2);
    CHECK(out[0] == 123);
    CHECK(out[1] == 456);
}

TEST_CASE("PC-Link：前导零不许被当成八进制") {
    KeyencePcLink p;
    QVector<quint16> out;
    QString strErr;
    // 20260913 ZJH 这一条专照 toUInt 的基数：写成 toUInt(&bOk, 0) 会让 "0017" 按八进制解成 15。
    // 而定宽五位前补零的应答里前导零是**常态**，这类错会静默发生在每一个小于 10000 的读数上
    REQUIRE(p.decodeReadWords(QByteArrayLiteral("00017\r"), 1, &out, &strErr));
    CHECK(out[0] == 17);
    out.clear();
    REQUIRE(p.decodeReadWords(QByteArrayLiteral("00008\r"), 1, &out, &strErr));
    CHECK(out[0] == 8);   // 八进制里根本没有 8，按八进制解会直接失败
}

TEST_CASE("PC-Link：满量程与零值") {
    KeyencePcLink p;
    QVector<quint16> out;
    QString strErr;
    REQUIRE(p.decodeReadWords(QByteArrayLiteral("65535\r"), 1, &out, &strErr));
    CHECK(out[0] == 65535);
    out.clear();
    REQUIRE(p.decodeReadWords(QByteArrayLiteral("00000\r"), 1, &out, &strErr));
    CHECK(out[0] == 0);
    // 20260913 ZJH 超出 16 位要拒，不许回绕
    out.clear();
    CHECK_FALSE(p.decodeReadWords(QByteArrayLiteral("65536\r"), 1, &out, &strErr));
}

TEST_CASE("PC-Link：分帧靠行尾") {
    KeyencePcLink p;
    const IProtocol::Pending pend{IProtocol::Pending::Kind::Read, 1};
    CHECK(p.frameLength(QByteArrayLiteral("0012"), pend) == -1);
    CHECK(p.frameLength(QByteArrayLiteral("00123\r"), pend) == 6);
    CHECK(p.frameLength(QByteArrayLiteral("00123\r00456\r"), pend) == 6);   // 粘包只切第一帧
    CHECK(p.frameLength(QByteArray(), pend) == -1);
}

TEST_CASE("PC-Link：写应答与错误码") {
    KeyencePcLink p;
    QString strErr;
    CHECK(p.decodeWriteAck(QByteArrayLiteral("OK\r"), &strErr));
    CHECK_FALSE(p.decodeWriteAck(QByteArrayLiteral("E1\r"), &strErr));
    CHECK(strErr.contains(QStringLiteral("E1")));       // 文案带原始 E 码，现场靠它查手册
    CHECK_FALSE(p.decodeWriteAck(QByteArrayLiteral("E4\r"), &strErr));
    CHECK(strErr.contains(QStringLiteral("E4")));
    CHECK_FALSE(p.decodeWriteAck(QByteArrayLiteral("WHAT\r"), &strErr));

    QVector<quint16> out;
    CHECK_FALSE(p.decodeReadWords(QByteArrayLiteral("E0\r"), 1, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("E0")));
}

TEST_CASE("PC-Link：应答点数与请求不符要拒绝") {
    KeyencePcLink p;
    QVector<quint16> out;
    QString strErr;
    CHECK_FALSE(p.decodeReadWords(QByteArrayLiteral("00123\r"), 2, &out, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(p.decodeReadWords(QByteArrayLiteral("00123 00456\r"), 1, &out, &strErr));
    CHECK_FALSE(p.decodeReadWords(QByteArrayLiteral("\r"), 1, &out, &strErr));
}

TEST_CASE("PC-Link：点数越界与地址归一") {
    KeyencePcLink p;
    CHECK(p.encodeReadWords(QStringLiteral("DM0"), 0).isEmpty());
    CHECK(p.encodeReadWords(QStringLiteral("DM0"), 65).isEmpty());
    CHECK(p.encodeWriteWords(QStringLiteral("DM0"), {}).isEmpty());
    CHECK(p.maxWordsPerRequest() == 64);
    CHECK(KeyencePcLink::normalizeAddr(QStringLiteral("100")) == QStringLiteral("DM100"));
    CHECK(KeyencePcLink::normalizeAddr(QStringLiteral("dm100")) == QStringLiteral("DM100"));
    CHECK(KeyencePcLink::normalizeAddr(QStringLiteral("R500")) == QStringLiteral("R500"));
}
