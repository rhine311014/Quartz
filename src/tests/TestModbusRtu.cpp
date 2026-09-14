// 20260913 ZJH M4 串口切片：Modbus RTU 协议。与 TCP 是同一套功能码，但报文形状与分帧规则
// 完全不同，三处实质差异正是本文件要钉住的：
//   ① 没有 MBAP 头，CRC 覆盖前面全部字节；
//   ② CRC 追加时**低字节在前**（与 AsciiTemplate 的十六进制文本高位在前相反，最容易写混）；
//   ③ 分帧没有长度字段也没有结束符——从**请求**推期望长度，而**异常应答比正常应答短**。
//
// 报文的期望值由一份独立 Python 参考实现算出，不从被测代码反推
#include <doctest/doctest.h>
#include "协议/AsciiTemplate.h"
#include "协议/ModbusRtu.h"

using namespace quartz::comm;

namespace {
QByteArray hx(const char* sz) { return QByteArray::fromHex(sz); }
}   // namespace

TEST_CASE("Modbus RTU：FC03 读请求逐字节，CRC 低字节在前") {
    ModbusRtu p(1);
    // 20260913 ZJH 从站 1 读地址 100（0x0064）两个字。载荷 01 03 0064 0002 的
    // CRC-16/MODBUS 是 0xD485，**低字节在前**即 85 D4
    CHECK(p.encodeReadWords(QStringLiteral("100"), 2) == hx("01 03 0064 0002 85D4"));
    CHECK(p.name() == QStringLiteral("modbusRtu"));
    CHECK(p.slaveId() == 1);
}

TEST_CASE("Modbus RTU：CRC 字节序写反会得到完全不同的报文") {
    // 20260913 ZJH 这一条是为了让「低字节在前」这件事有一条**对照**：
    // 若实现写成高位在前，末两字节会是 D4 85 而不是 85 D4。
    // 没有对照的话，一条自洽的往返用例照不出字节序错——两头一起反照样对上
    const QByteArray body = hx("01 03 0064 0002");
    const quint16 nCrc = crc16ModbusOf(body);
    CHECK(nCrc == 0xD485);
    const QByteArray right = body + QByteArray(1, static_cast<char>(nCrc & 0xFF))
                                  + QByteArray(1, static_cast<char>((nCrc >> 8) & 0xFF));
    const QByteArray wrong = body + QByteArray(1, static_cast<char>((nCrc >> 8) & 0xFF))
                                  + QByteArray(1, static_cast<char>(nCrc & 0xFF));
    CHECK(right != wrong);
    ModbusRtu p(1);
    CHECK(p.encodeReadWords(QStringLiteral("100"), 2) == right);
}

TEST_CASE("Modbus RTU：从站地址进报文第一个字节") {
    ModbusRtu p(9);
    // 20260913 ZJH 从站 9 读地址 0 一个字
    CHECK(p.encodeReadWords(QStringLiteral("0"), 1) == hx("09 03 0000 0001 8542"));
}

TEST_CASE("Modbus RTU：FC06 与 FC16 按字数分流") {
    ModbusRtu p(1);
    CHECK(p.encodeWriteWords(QStringLiteral("100"), {0x00FF}) == hx("01 06 0064 00FF 8855"));
    ModbusRtu q(1);
    CHECK(q.encodeWriteWords(QStringLiteral("100"), {0x1234, 0x5678})
          == hx("01 10 0064 0002 04 1234 5678 8F40"));
}

TEST_CASE("Modbus RTU：forceFc16 让单字也走 FC16") {
    ModbusRtu p(1, /*bForceFc16=*/true);
    const QByteArray f = p.encodeWriteWords(QStringLiteral("100"), {0x00FF});
    REQUIRE(f.size() >= 2);
    CHECK(static_cast<quint8>(f[1]) == 0x10);
}

TEST_CASE("Modbus RTU：地址与字数非法时交出空报文") {
    ModbusRtu p(1);
    CHECK(p.encodeReadWords(QStringLiteral("abc"), 1).isEmpty());
    CHECK(p.encodeReadWords(QStringLiteral("70000"), 1).isEmpty());
    CHECK(p.encodeReadWords(QStringLiteral("0"), 0).isEmpty());
    CHECK(p.encodeReadWords(QStringLiteral("0"), 126).isEmpty());
    CHECK(p.encodeWriteWords(QStringLiteral("0"), {}).isEmpty());
    QVector<quint16> tooMany(124, 0);
    CHECK(p.encodeWriteWords(QStringLiteral("0"), tooMany).isEmpty());
    CHECK(p.maxWordsPerRequest() == 123);
}

TEST_CASE("Modbus RTU：分帧从请求推期望长度") {
    ModbusRtu p(1);
    const IProtocol::Pending pendRead2{IProtocol::Pending::Kind::Read, 2};
    const QByteArray resp = hx("01 03 04 1234 5678 8107");
    REQUIRE(resp.size() == 9);   // 5 + 2×2

    CHECK(p.frameLength(hx("01"), pendRead2) == -1);              // 不足 2 字节，看不到功能码
    CHECK(p.frameLength(resp.left(8), pendRead2) == -1);          // 差一个字节
    CHECK(p.frameLength(resp, pendRead2) == 9);
    CHECK(p.frameLength(resp + resp, pendRead2) == 9);            // 粘包只切第一帧

    // 20260913 ZJH 读一个字时期望 7 字节，读三个字时期望 11——长度**随请求变**，
    // 这正是 RTU 与 TCP 的根本差别：报文里没有任何长度信息
    const IProtocol::Pending pendRead1{IProtocol::Pending::Kind::Read, 1};
    const IProtocol::Pending pendRead3{IProtocol::Pending::Kind::Read, 3};
    CHECK(p.frameLength(QByteArray(20, '\x03').replace(1, 1, QByteArrayLiteral("\x03")), pendRead1) == 7);
    CHECK(p.frameLength(QByteArray(20, '\x03').replace(1, 1, QByteArrayLiteral("\x03")), pendRead3) == 11);
}

TEST_CASE("Modbus RTU：异常应答比正常应答短，分帧必须先认它") {
    ModbusRtu p(1);
    // 20260913 ZJH 这是本协议最容易挂死的一处。按 2 个字问出去，正常应答 9 字节，
    // 而异常应答只有 5 字节。若 frameLength 不先看功能码最高位，就会一直等到第 9 个字节——
    // 永远等不到，最后超时。用户看到「PLC 没回」，而其实它明确回了「地址非法」
    const IProtocol::Pending pendRead2{IProtocol::Pending::Kind::Read, 2};
    const QByteArray exc = hx("01 83 02 C0F1");
    REQUIRE(exc.size() == 5);
    CHECK(p.frameLength(exc, pendRead2) == 5);

    QVector<quint16> out;
    QString strErr;
    CHECK_FALSE(p.decodeReadWords(exc, 2, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("83")));
    CHECK(strErr.contains(QString::fromUtf8("非法数据地址")));
}

TEST_CASE("Modbus RTU：写应答定长 8 字节") {
    ModbusRtu p(1);
    const IProtocol::Pending pendWrite{IProtocol::Pending::Kind::Write, 2};
    const QByteArray ack = hx("01 10 0064 0002 0017");
    REQUIRE(ack.size() == 8);
    CHECK(p.frameLength(ack.left(7), pendWrite) == -1);
    CHECK(p.frameLength(ack, pendWrite) == 8);

    QString strErr;
    CHECK(p.decodeWriteAck(ack, &strErr));
    CHECK(p.decodeWriteAck(hx("01 06 0064 00FF 8855"), &strErr));   // FC06 原样回显
}

TEST_CASE("Modbus RTU：读应答解码") {
    ModbusRtu p(1);
    QVector<quint16> out;
    QString strErr;
    REQUIRE_MESSAGE(p.decodeReadWords(hx("01 03 04 1234 5678 8107"), 2, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 2);
    CHECK(out[0] == 0x1234);   // 数据仍是大端，只有 CRC 是低字节在前
    CHECK(out[1] == 0x5678);
}

TEST_CASE("Modbus RTU：CRC 错要拒绝，且文案给出收到与算出两个值") {
    ModbusRtu p(1);
    QByteArray bad = hx("01 03 04 1234 5678 8107");
    bad[bad.size() - 1] = static_cast<char>(0x00);   // 改坏 CRC 高字节
    QVector<quint16> out;
    QString strErr;
    CHECK_FALSE(p.decodeReadWords(bad, 2, &out, &strErr));
    // 20260913 ZJH 两个值都要给：只说「CRC 错」没法判断是线路噪声还是字节序写反了，
    // 而这两种病因的处置完全不同（换线 vs 改代码）
    CHECK(strErr.contains(QStringLiteral("0781")));   // 算出的
    CHECK(strErr.contains(QStringLiteral("0081")));   // 收到的
}

TEST_CASE("Modbus RTU：从站地址不符要拒绝——半双工总线上会收到别人的应答") {
    ModbusRtu p(1);
    // 20260913 ZJH 一条 RS-485 上挂多台从站，时序错开时真会收到别人的应答。
    // 不校验从站地址的话，会把别的设备的数据当成自己的用——这是 RTU 独有的坑，TCP 上不存在
    const QByteArray fromSlave2 = ModbusRtu::withCrc(hx("02 03 04 1234 5678"));
    QVector<quint16> out;
    QString strErr;
    CHECK_FALSE(p.decodeReadWords(fromSlave2, 2, &out, &strErr));
    CHECK(strErr.contains(QString::fromUtf8("从站 2")));
}

TEST_CASE("Modbus RTU：应答字节数与请求字数不符要拒绝") {
    ModbusRtu p(1);
    QVector<quint16> out;
    QString strErr;
    const QByteArray oneWord = ModbusRtu::withCrc(hx("01 03 02 1234"));
    CHECK_FALSE(p.decodeReadWords(oneWord, 2, &out, &strErr));
    CHECK_FALSE(strErr.isEmpty());
}

TEST_CASE("Modbus RTU：CRC 工具函数往返") {
    const QByteArray body = hx("01 03 0064 0002");
    const QByteArray framed = ModbusRtu::withCrc(body);
    CHECK(framed.size() == body.size() + 2);
    QByteArray back;
    QString strErr;
    REQUIRE(ModbusRtu::stripCrc(framed, &back, &strErr));
    CHECK(back == body);
    // 20260913 ZJH 过短的帧要拒
    CHECK_FALSE(ModbusRtu::stripCrc(hx("0103"), &back, &strErr));
}
