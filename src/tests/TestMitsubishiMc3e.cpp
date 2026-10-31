// 20260913 ZJH M4-P2 Task6：三菱 MC 3E 二进制。这个协议最容易错的两处，用例专门照：
// ① 副头之后一律**小端**——刚写完全大端的 Modbus 接着写它，最容易顺手写成大端；
// ② **请求数据长算的是「它自己之后」的字节数**，不含头部那 9 个字节。
// 两处都不是「往返自洽」能照出来的：自己编自己解，两头一起错照样过
#include <doctest/doctest.h>
#include "协议/MitsubishiMc3e.h"

using namespace quartz::comm;

namespace {
QByteArray hx(const char* sz) { return QByteArray::fromHex(sz); }
}   // namespace

TEST_CASE("MC 3E：读 D100 两点的请求逐字节") {
    MitsubishiMc3e p;
    CHECK(p.encodeReadWords(QStringLiteral("D100"), 2)
          == hx("5000 00 FF FF03 00 0C00 1000 0104 0000 640000 A8 0200"));
    CHECK(p.name() == QStringLiteral("mc3e"));
}

TEST_CASE("MC 3E：请求数据长是它之后的字节数") {
    MitsubishiMc3e p;
    const QByteArray f = p.encodeReadWords(QStringLiteral("D100"), 2);
    REQUIRE(f.size() == 21);
    const int nLen = static_cast<quint8>(f[7]) | (static_cast<quint8>(f[8]) << 8);
    // 20260913 ZJH 12 = 定时器 2 + 指令 2 + 子指令 2 + 首软元件 3 + 代码 1 + 点数 2
    CHECK(nLen == 12);
    CHECK(f.size() == 9 + nLen);
}

TEST_CASE("MC 3E：字段位置与小端字节序") {
    MitsubishiMc3e p;
    const QByteArray f = p.encodeReadWords(QStringLiteral("D100"), 2);
    REQUIRE(f.size() == 21);
    // 20260913 ZJH 逐字段核对下标。头 9 字节之后：9,10 定时器 / 11,12 指令 / 13,14 子指令 /
    // 15,16,17 首软元件 / 18 软元件代码 / 19,20 点数
    CHECK(static_cast<quint8>(f[0]) == 0x50);                     // 副头按 50 00 上线
    CHECK(static_cast<quint8>(f[1]) == 0x00);
    CHECK(static_cast<quint8>(f[3]) == 0xFF);                     // PC 号
    CHECK(static_cast<quint8>(f[4]) == 0xFF);                     // IO 号 0x03FF 小端 → FF 03
    CHECK(static_cast<quint8>(f[5]) == 0x03);
    CHECK(static_cast<quint8>(f[11]) == 0x01);                    // 指令 0x0401 小端 → 01 04
    CHECK(static_cast<quint8>(f[12]) == 0x04);
    CHECK(static_cast<quint8>(f[15]) == 0x64);                    // 首软元件 100 = 0x000064 三字节小端
    CHECK(static_cast<quint8>(f[16]) == 0x00);
    CHECK(static_cast<quint8>(f[17]) == 0x00);
    CHECK(static_cast<quint8>(f[18]) == 0xA8);                    // D 的软元件代码
    CHECK(static_cast<quint8>(f[19]) == 0x02);                    // 点数 2 小端
    CHECK(static_cast<quint8>(f[20]) == 0x00);
}

TEST_CASE("MC 3E：软元件代码表") {
    MitsubishiMc3e p;
    CHECK(static_cast<quint8>(p.encodeReadWords(QStringLiteral("D1"),  1).at(18)) == 0xA8);
    CHECK(static_cast<quint8>(p.encodeReadWords(QStringLiteral("W1"),  1).at(18)) == 0xB4);
    CHECK(static_cast<quint8>(p.encodeReadWords(QStringLiteral("R1"),  1).at(18)) == 0xAF);
    CHECK(static_cast<quint8>(p.encodeReadWords(QStringLiteral("M1"),  1).at(18)) == 0x90);
    // 20260913 ZJH ZR 是**两个字母**：只看第一个字符的实现会把它当 Z 而认不出
    CHECK(static_cast<quint8>(p.encodeReadWords(QStringLiteral("ZR1"), 1).at(18)) == 0xB0);
    CHECK(static_cast<quint8>(p.encodeReadWords(QStringLiteral("1"),   1).at(18)) == 0xA8);   // 无前缀按 D
    CHECK(static_cast<quint8>(p.encodeReadWords(QStringLiteral("d1"),  1).at(18)) == 0xA8);   // 小写也认

    // 20260913 ZJH 认不出的前缀交出空报文，绝不按 D 猜——那会往完全不同的区域写数
    CHECK(p.encodeReadWords(QStringLiteral("QQ1"), 1).isEmpty());
    CHECK(p.encodeReadWords(QStringLiteral("D"), 1).isEmpty());        // 只有前缀没编号
    CHECK(p.encodeReadWords(QStringLiteral("D1x"), 1).isEmpty());
}

TEST_CASE("MC 3E：写字指令 0x1401，数据也是小端") {
    MitsubishiMc3e p;
    const QByteArray f = p.encodeWriteWords(QStringLiteral("D100"), {0x1234});
    REQUIRE(f.size() == 23);
    CHECK(static_cast<quint8>(f[11]) == 0x01);                    // 0x1401 小端 → 01 14
    CHECK(static_cast<quint8>(f[12]) == 0x14);
    CHECK(static_cast<quint8>(f[21]) == 0x34);                    // 数据 0x1234 小端 → 34 12
    CHECK(static_cast<quint8>(f[22]) == 0x12);
    // 20260913 ZJH 写两个字时数据长要跟着长 4
    const QByteArray f2 = p.encodeWriteWords(QStringLiteral("D100"), {1, 2});
    const int nLen2 = static_cast<quint8>(f2[7]) | (static_cast<quint8>(f2[8]) << 8);
    CHECK(nLen2 == 16);
    CHECK(f2.size() == 9 + nLen2);
}

TEST_CASE("MC 3E：字数越界交出空报文") {
    MitsubishiMc3e p;
    CHECK(p.encodeReadWords(QStringLiteral("D0"), 0).isEmpty());
    CHECK(p.encodeReadWords(QStringLiteral("D0"), 961).isEmpty());
    CHECK(p.encodeWriteWords(QStringLiteral("D0"), {}).isEmpty());
    CHECK(p.maxWordsPerRequest() == 960);
}

TEST_CASE("MC 3E：分帧靠长度前缀") {
    MitsubishiMc3e p;
    const IProtocol::Pending pend{IProtocol::Pending::Kind::Read, 2};
    const QByteArray resp = hx("D000 00 FF FF03 00 0600 0000 3412 7856");
    REQUIRE(resp.size() == 15);
    CHECK(p.frameLength(resp.left(8), pend) == -1);              // 不足 9 字节，读不出长度
    CHECK(p.frameLength(resp, pend) == resp.size());
    CHECK(p.frameLength(resp + resp, pend) == resp.size());      // 粘包只切第一帧
    CHECK(p.frameLength(resp.left(resp.size() - 1), pend) == -1);  // 半包
}

TEST_CASE("MC 3E：读应答解码，值是小端") {
    MitsubishiMc3e p;
    QVector<quint16> out;
    QString strErr;
    REQUIRE_MESSAGE(p.decodeReadWords(hx("D000 00 FF FF03 00 0600 0000 3412 7856"), 2, &out, &strErr),
                    strErr.toStdString());
    REQUIRE(out.size() == 2);
    // 20260913 ZJH 线上 34 12 → 0x1234。按大端解会得到 0x3412 = 13330，量纲对数值全错
    CHECK(out[0] == 0x1234);
    CHECK(out[1] == 0x5678);
}

TEST_CASE("MC 3E：结束代码非零，文案带还原后的原值") {
    MitsubishiMc3e p;
    QVector<quint16> out;
    QString strErr;
    // 20260913 ZJH 线上小端 59 C0，人读的顺序是 0xC059（指令错误）。文案要还原，
    // 直接把线上字节序打出来会让人对不上手册
    CHECK_FALSE(p.decodeReadWords(hx("D000 00 FF FF03 00 0200 59C0"), 2, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("C059")));

    QString strErr2;
    CHECK(p.decodeWriteAck(hx("D000 00 FF FF03 00 0200 0000"), &strErr2));
    CHECK_FALSE(p.decodeWriteAck(hx("D000 00 FF FF03 00 0200 3140"), &strErr2));
    CHECK(strErr2.contains(QStringLiteral("4031")));             // 软元件越界
}

TEST_CASE("MC 3E：应答点数与请求不符要拒绝") {
    MitsubishiMc3e p;
    QVector<quint16> out;
    QString strErr;
    // 20260913 ZJH 只带 1 个字却按 2 个字问的
    CHECK_FALSE(p.decodeReadWords(hx("D000 00 FF FF03 00 0400 0000 3412"), 2, &out, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    // 20260913 ZJH 过短的帧
    CHECK_FALSE(p.decodeReadWords(hx("D000 00 FF"), 1, &out, &strErr));
}

TEST_CASE("MC 3E：软元件解析器可单独调用") {
    quint8 nCode = 0;
    quint32 nNum = 0;
    REQUIRE(MitsubishiMc3e::parseDevice(QStringLiteral("ZR4095"), &nCode, &nNum));
    CHECK(nCode == 0xB0);
    CHECK(nNum == 4095);
    CHECK_FALSE(MitsubishiMc3e::parseDevice(QStringLiteral("XY1"), &nCode, &nNum));
}
