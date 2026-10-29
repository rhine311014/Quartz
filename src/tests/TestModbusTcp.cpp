// 20260913 ZJH M4-P2 Task5：Modbus TCP。用例分三组——
// ① 报文**逐字节**（编码方向）：往返自洽的用例照不出「我和别人算得不一样」，
//    而协议一旦和对方长得不一样就完全不通，所以这里把手册上的报文原样钉住；
// ② 分帧：不足 / 刚好 / 粘包 / 半包；
// ③ 解码：正常 / 异常码 / 字节数不符。
// 十六进制串用 QByteArray::fromHex，它忽略空格，可以留空格分组提高可读性
#include <doctest/doctest.h>
#include "协议/ModbusTcp.h"

using namespace quartz::comm;

namespace {
QByteArray hx(const char* sz) { return QByteArray::fromHex(sz); }
}   // namespace

TEST_CASE("Modbus TCP：FC03 读请求逐字节") {
    ModbusTcp p(1);
    // 20260913 ZJH 读地址 100（0x0064）2 个字。长度字段 0x0006 = 单元号 1 + PDU 5
    CHECK(p.encodeReadWords(QStringLiteral("100"), 2) == hx("0001 0000 0006 01 03 0064 0002"));
}

TEST_CASE("Modbus TCP：长度字段算的是「单元号 + PDU」") {
    ModbusTcp p(1);
    const QByteArray f = p.encodeReadWords(QStringLiteral("100"), 2);
    REQUIRE(f.size() == 12);
    const int nLen = (static_cast<quint8>(f[4]) << 8) | static_cast<quint8>(f[5]);
    CHECK(nLen == 6);
    // 20260913 ZJH 总长 = 6 + 长度，**不是** 7 + 长度：长度字段自己前面只有 6 个字节。
    // 这一处差一是本协议最常见的错
    CHECK(f.size() == 6 + nLen);
}

TEST_CASE("Modbus TCP：FC06 与 FC16 按字数分流") {
    ModbusTcp p(1);
    CHECK(p.encodeWriteWords(QStringLiteral("100"), {0x00FF}) == hx("0001 0000 0006 01 06 0064 00FF"));
    ModbusTcp q(1);
    CHECK(q.encodeWriteWords(QStringLiteral("100"), {0x1234, 0x5678})
          == hx("0001 0000 000B 01 10 0064 0002 04 1234 5678"));
}

TEST_CASE("Modbus TCP：forceFc16 让单字也走 FC16") {
    ModbusTcp p(1, /*bForceFc16=*/true);
    const QByteArray f = p.encodeWriteWords(QStringLiteral("100"), {0x00FF});
    REQUIRE(f.size() >= 8);
    CHECK(static_cast<quint8>(f[7]) == 0x10);
}

TEST_CASE("Modbus TCP：单元号进报文第 7 字节") {
    ModbusTcp p(9);
    const QByteArray f = p.encodeReadWords(QStringLiteral("0"), 1);
    REQUIRE(f.size() > 6);
    CHECK(static_cast<quint8>(f[6]) == 9);
    CHECK(p.unitId() == 9);
}

TEST_CASE("Modbus TCP：事务号逐次自增") {
    ModbusTcp p(1);
    const QByteArray a = p.encodeReadWords(QStringLiteral("1"), 1);
    const QByteArray b = p.encodeReadWords(QStringLiteral("1"), 1);
    REQUIRE(a.size() >= 2);
    REQUIRE(b.size() >= 2);
    const quint16 nA = static_cast<quint16>((static_cast<quint8>(a[0]) << 8) | static_cast<quint8>(a[1]));
    const quint16 nB = static_cast<quint16>((static_cast<quint8>(b[0]) << 8) | static_cast<quint8>(b[1]));
    CHECK(nB == static_cast<quint16>(nA + 1));
}

TEST_CASE("Modbus TCP：地址与字数非法时交出空报文，绝不猜") {
    ModbusTcp p(1);
    CHECK(p.encodeReadWords(QStringLiteral("abc"), 1).isEmpty());     // 不是数字
    CHECK(p.encodeReadWords(QStringLiteral("70000"), 1).isEmpty());   // 超出 16 位
    CHECK(p.encodeReadWords(QStringLiteral("0"), 0).isEmpty());       // 数量非正
    CHECK(p.encodeReadWords(QStringLiteral("0"), 126).isEmpty());     // 超 FC03 上限 125
    CHECK(p.encodeWriteWords(QStringLiteral("0"), {}).isEmpty());     // 空数据
    QVector<quint16> tooMany(124, 0);
    CHECK(p.encodeWriteWords(QStringLiteral("0"), tooMany).isEmpty());   // 超 FC16 上限 123
}

TEST_CASE("Modbus TCP：分帧") {
    ModbusTcp p(1);
    const IProtocol::Pending pend{IProtocol::Pending::Kind::Read, 2};
    CHECK(p.frameLength(hx("0001 0000"), pend) == -1);                   // 不足 6 字节，读不出长度
    const QByteArray resp = hx("0001 0000 0007 01 03 04 1234 5678");
    REQUIRE(resp.size() == 13);
    CHECK(p.frameLength(resp, pend) == resp.size());                     // 刚好一帧
    CHECK(p.frameLength(resp + resp, pend) == resp.size());              // 粘包只切出第一帧
    CHECK(p.frameLength(resp.left(resp.size() - 1), pend) == -1);        // 半包
}

TEST_CASE("Modbus TCP：读应答解码") {
    ModbusTcp p(1);
    QVector<quint16> out;
    QString strErr;
    REQUIRE_MESSAGE(p.decodeReadWords(hx("0001 0000 0007 01 03 04 1234 5678"), 2, &out, &strErr),
                    strErr.toStdString());
    REQUIRE(out.size() == 2);
    CHECK(out[0] == 0x1234);
    CHECK(out[1] == 0x5678);
}

TEST_CASE("Modbus TCP：异常应答的文案带原始异常码") {
    ModbusTcp p(1);
    QVector<quint16> out;
    QString strErr;
    CHECK_FALSE(p.decodeReadWords(hx("0001 0000 0003 01 83 02"), 2, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("83")));                    // 原始功能码
    CHECK(strErr.contains(QStringLiteral("非法数据地址")));            // 中文说明
    // 20260913 ZJH 四个标准异常码的说明各查一次
    CHECK(ModbusTcp::exceptionText(1) == QStringLiteral("非法功能码"));
    CHECK(ModbusTcp::exceptionText(2) == QStringLiteral("非法数据地址"));
    CHECK(ModbusTcp::exceptionText(3) == QStringLiteral("非法数据值"));
    CHECK(ModbusTcp::exceptionText(4) == QStringLiteral("从站设备故障"));
    CHECK(ModbusTcp::exceptionText(99) == QStringLiteral("未知异常码"));
}

TEST_CASE("Modbus TCP：字节数与请求字数不符要拒绝") {
    ModbusTcp p(1);
    QVector<quint16> out;
    QString strErr;
    // 20260913 ZJH 应答只带 1 个字，却是按 2 个字问的。不校验的话上层会拿着短一截的数组继续算，
    // 错得毫无痕迹——这正是要挡住的
    CHECK_FALSE(p.decodeReadWords(hx("0001 0000 0005 01 03 02 1234"), 2, &out, &strErr));
    CHECK_FALSE(strErr.isEmpty());
}

TEST_CASE("Modbus TCP：写应答与上限") {
    ModbusTcp p(1);
    QString strErr;
    CHECK(p.decodeWriteAck(hx("0001 0000 0006 01 10 0064 0002"), &strErr));   // FC16 应答
    CHECK(p.decodeWriteAck(hx("0001 0000 0006 01 06 0064 00FF"), &strErr));   // FC06 原样回显
    CHECK_FALSE(p.decodeWriteAck(hx("0001 0000 0003 01 90 02"), &strErr));    // 0x90 = 0x10|0x80
    CHECK(strErr.contains(QStringLiteral("非法数据地址")));
    CHECK(p.maxWordsPerRequest() == 123);
    CHECK(p.name() == QStringLiteral("modbusTcp"));
}

TEST_CASE("Modbus TCP：MBAP 工具函数往返") {
    // 20260913 ZJH buildMbap / parseMbap 是从站与假 PLC 共用的那一份。共用是有意的：
    // 两边各写一份解析器的话，一起写错也照样能互通，用例反而照不出来
    const QByteArray pdu = hx("03 04 1234 5678");
    REQUIRE(pdu.size() == 6);
    // 20260913 ZJH 长度 = 单元号 1 + PDU 6 = 7。这一行第一版写成 6 而红过一次，
    // 正是本协议最容易差一的那处，留着这条注释提醒
    const QByteArray frame = ModbusTcp::buildMbap(0x1234, 7, pdu);
    CHECK(frame == hx("1234 0000 0007 07 03 04 1234 5678"));

    quint16 nTrans = 0;
    quint8  nUnit = 0;
    QByteArray back;
    QString strErr;
    REQUIRE(ModbusTcp::parseMbap(frame, &nTrans, &nUnit, &back, &strErr));
    CHECK(nTrans == 0x1234);
    CHECK(nUnit == 7);
    CHECK(back == pdu);

    // 20260913 ZJH 过短与「声明长度大于实收」两种坏帧都要拒
    CHECK_FALSE(ModbusTcp::parseMbap(hx("0001 0000 00"), nullptr, nullptr, nullptr, &strErr));
    CHECK_FALSE(ModbusTcp::parseMbap(hx("0001 0000 00FF 01 03"), nullptr, nullptr, nullptr, &strErr));
}

// 20261029 ZJH 审核 A4-2：写应答原来只核功能码——迟到的别的写应答（起址 / 数量不同）会冒充本笔写成功。
// 编过一笔写之后，应答的功能码、起址与「数量（FC16）/ 值（FC06）」都要与这一笔对得上
TEST_CASE("审核 A4-2 Modbus TCP：写应答要回显本笔的功能码、起址与数量，别的写的应答不认") {
    QString strErr;   // 20261029 ZJH 失败原因
    ModbusTcp p(1);   // 20261029 ZJH FC16：起址 100、2 个字
    p.setLateReplyGuard(true);   // 20261029 ZJH 主控收窄：回显只在开了防护（通道 keepLink 口径）时核
    REQUIRE_FALSE(p.encodeWriteWords(QStringLiteral("100"), {0x1234, 0x5678}).isEmpty());
    CHECK(p.decodeWriteAck(hx("0001 0000 0006 01 10 0064 0002"), &strErr));         // 20261029 ZJH 本笔的应答
    CHECK_FALSE(p.decodeWriteAck(hx("0001 0000 0006 01 10 00C8 0002"), &strErr));   // 20261029 ZJH 起址 200：别的写
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(p.decodeWriteAck(hx("0001 0000 0006 01 10 0064 0003"), &strErr));   // 20261029 ZJH 数量 3：别的写
    CHECK_FALSE(p.decodeWriteAck(hx("0001 0000 0006 01 06 0064 0002"), &strErr));   // 20261029 ZJH 功能码 06：别的写
    ModbusTcp q(1);   // 20261029 ZJH FC06：起址 100、值 0x00FF（应答原样回显）
    q.setLateReplyGuard(true);   // 20261029 ZJH 同上
    REQUIRE_FALSE(q.encodeWriteWords(QStringLiteral("100"), {0x00FF}).isEmpty());
    CHECK(q.decodeWriteAck(hx("0001 0000 0006 01 06 0064 00FF"), &strErr));         // 20261029 ZJH 本笔的回显
    CHECK_FALSE(q.decodeWriteAck(hx("0001 0000 0006 01 06 0064 0001"), &strErr));   // 20261029 ZJH 值不同：别的写
    CHECK_FALSE(q.decodeWriteAck(hx("0001 0000 0006 01 06 0065 00FF"), &strErr));   // 20261029 ZJH 起址不同：别的写
    // 20261029 ZJH 主控收窄：没开防护（缺省口径）照旧只核功能码——回显不符照收（钉住兼容，原行为逐字不变）
    ModbusTcp r(1);   // 20261029 ZJH 缺省：防护关
    REQUIRE_FALSE(r.encodeWriteWords(QStringLiteral("100"), {0x1234, 0x5678}).isEmpty());
    CHECK(r.decodeWriteAck(hx("0001 0000 0006 01 10 00C8 0003"), &strErr));         // 20261029 ZJH 起址、数量都不符也照收
    CHECK_FALSE(r.decodeWriteAck(hx("0001 0000 0003 01 90 02"), &strErr));          // 20261029 ZJH 异常应答照旧拒
}

// 20261029 ZJH 审核 A4-2：事务号在分帧之后核（通道据此丢掉迟到帧、接着收）：等于最近一次编出的请求才算本笔的。
// 拆不开 MBAP 的不在这里拦——交给解码报格式错，免得一帧坏报文变成「一直等到超时」、原因看不见
TEST_CASE("审核 A4-2 Modbus TCP：应答的事务号等于最近一次请求的才算本笔的，上一笔的迟到帧认得出") {
    ModbusTcp p(1);   // 20261029 ZJH 被测协议
    p.setLateReplyGuard(true);                                                    // 20261029 ZJH 主控收窄：事务号只在开了防护时核
    REQUIRE_FALSE(p.encodeReadWords(QStringLiteral("100"), 1).isEmpty());        // 20261029 ZJH 事务号 1
    CHECK(p.answersLastRequest(hx("0001 0000 0005 01 03 02 1111")));             // 20261029 ZJH 本笔的应答
    REQUIRE_FALSE(p.encodeReadWords(QStringLiteral("200"), 1).isEmpty());        // 20261029 ZJH 事务号 2
    CHECK_FALSE(p.answersLastRequest(hx("0001 0000 0005 01 03 02 1111")));       // 20261029 ZJH 上一笔超时后迟到的应答
    CHECK(p.answersLastRequest(hx("0002 0000 0005 01 03 02 2222")));             // 20261029 ZJH 本笔的应答
    CHECK(p.answersLastRequest(hx("0002 0000 0003 01 83 02")));                  // 20261029 ZJH 异常应答同样回显事务号
    REQUIRE_FALSE(p.encodeWriteWords(QStringLiteral("100"), {1}).isEmpty());     // 20261029 ZJH 写也占事务号（3）
    CHECK_FALSE(p.answersLastRequest(hx("0002 0000 0005 01 03 02 2222")));       // 20261029 ZJH 读的迟到应答不冒充写的
    CHECK(p.answersLastRequest(hx("0003 0000 0006 01 06 0064 0001")));           // 20261029 ZJH 写的应答
    CHECK(p.answersLastRequest(hx("0001 00")));                                  // 20261029 ZJH 拆不开：放给解码报格式错
    // 20261029 ZJH 主控收窄：没开防护（缺省口径）任何事务号都当本笔的——不回显事务号（恒回 0）的网关照常通
    ModbusTcp q(1);   // 20261029 ZJH 缺省：防护关
    REQUIRE_FALSE(q.encodeReadWords(QStringLiteral("100"), 1).isEmpty());        // 20261029 ZJH 事务号 1
    CHECK(q.answersLastRequest(hx("0000 0000 0005 01 03 02 1111")));             // 20261029 ZJH 事务号 0 也收
}
