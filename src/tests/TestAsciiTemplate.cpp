// 20260913 ZJH M4-P2 Task8：自定义 ASCII 模板。
// 两个校验算法用**公认测试向量**钉住，不做自洽往返：自己算自己验照不出「我和对方算得不一样」，
// 而校验一旦算得不同，报文就完全不通——这是通信里最难查的一类不通，因为报文肉眼看着全对
#include <doctest/doctest.h>
#include "协议/AsciiTemplate.h"

using namespace quartz::comm;

TEST_CASE("CRC16-Modbus 对公认测试向量") {
    // 20260913 ZJH "123456789" 的 CRC-16/MODBUS 是 0x4B37，这是 CRC 目录里的标准检查值。
    // 若实现误用左移配 0x8005（CCITT 族），这里会得到完全不同的数
    CHECK(crc16ModbusOf(QByteArrayLiteral("123456789")) == 0x4B37);
    CHECK(crc16ModbusOf(QByteArray()) == 0xFFFF);            // 空输入返回初值
    // 20260913 ZJH 下面四个值由一份**独立的** Python 参考实现算出，不是从本实现反推的。
    // 反推等于让被测代码给自己出题，一旦实现有系统性偏差就永远照不出来
    CHECK(crc16ModbusOf(QByteArray(1, '\0')) == 0x40BF);
    CHECK(crc16ModbusOf(QByteArray(2, '\0')) == 0xB001);
    CHECK(crc16ModbusOf(QByteArrayLiteral("OK")) == 0xB775);
    CHECK(crc16ModbusOf(QByteArrayLiteral("AB")) == 0xD1B1);
}

TEST_CASE("BCC 是逐字节异或") {
    CHECK(bccOf(QByteArrayLiteral("\x01\x02")) == 0x03);
    CHECK(bccOf(QByteArrayLiteral("ABC")) == (0x41 ^ 0x42 ^ 0x43));
    CHECK(bccOf(QByteArray()) == 0x00);
    // 20260913 ZJH 同一个字节出现两次会互相抵消，这是异或校验的固有弱点，钉一条免得日后误改成加和
    CHECK(bccOf(QByteArrayLiteral("AA")) == 0x00);
}

TEST_CASE("ASCII 模板：分帧靠结束符，多字节结束符也要对") {
    AsciiTemplateOptions o;
    o.strEnd = QByteArrayLiteral("\r\n");
    AsciiTemplate p(o);
    const IProtocol::Pending pend{};
    CHECK(p.frameLength(QByteArrayLiteral("AB\r"), pend) == -1);        // 只有半个结束符
    CHECK(p.frameLength(QByteArrayLiteral("AB\r\n"), pend) == 4);       // 帧长含整个结束符
    CHECK(p.frameLength(QByteArrayLiteral("AB\r\nCD\r\n"), pend) == 4);  // 粘包只切第一帧
    CHECK(p.frameLength(QByteArray(), pend) == -1);
}

TEST_CASE("ASCII 模板：结束符为空时兜底成 CR，不让分帧永远失败") {
    AsciiTemplateOptions o;
    o.strEnd = QByteArray();
    AsciiTemplate p(o);
    CHECK(p.options().strEnd == QByteArrayLiteral("\r"));
    const IProtocol::Pending pend{};
    CHECK(p.frameLength(QByteArrayLiteral("AB\r"), pend) == 3);
}

TEST_CASE("ASCII 模板：无校验时 wrap 只加起止符") {
    AsciiTemplateOptions o;
    o.strEnd = QByteArrayLiteral("\r\n");
    AsciiTemplate p(o);
    CHECK(p.wrap(QByteArrayLiteral("1,2,3")) == QByteArrayLiteral("1,2,3\r\n"));
}

TEST_CASE("ASCII 模板：BCC 加在结束符前，两位大写十六进制") {
    AsciiTemplateOptions o;
    o.strStart = QByteArrayLiteral("\x02");
    o.strEnd   = QByteArrayLiteral("\x03");
    o.checksum = AsciiTemplateOptions::Checksum::Bcc;
    AsciiTemplate p(o);
    // 20260913 ZJH 载荷 "AB" 的 BCC = 0x41^0x42 = 0x03 → "03"。
    // 校验只算载荷，**不含起止符**——把 STX 也算进去是常见错误
    CHECK(p.wrap(QByteArrayLiteral("AB")) == QByteArrayLiteral("\x02" "AB" "03" "\x03"));
}

TEST_CASE("ASCII 模板：CRC16 四位大写十六进制，高位在前") {
    AsciiTemplateOptions o;
    o.strEnd   = QByteArrayLiteral("\r");
    o.checksum = AsciiTemplateOptions::Checksum::Crc16;
    AsciiTemplate p(o);
    const quint16 nCrc = crc16ModbusOf(QByteArrayLiteral("OK"));
    const QByteArray expect = QByteArrayLiteral("OK")
        + QStringLiteral("%1").arg(nCrc, 4, 16, QLatin1Char('0')).toUpper().toLatin1()
        + QByteArrayLiteral("\r");
    CHECK(p.wrap(QByteArrayLiteral("OK")) == expect);
    // 20260913 ZJH 长度必须是固定四位：不补零的实现在 CRC 小于 0x1000 时会短一位，
    // 对方按定长切字段就整条错位
    CHECK(p.wrap(QByteArrayLiteral("OK")).size() == 2 + 4 + 1);
}

TEST_CASE("ASCII 模板：明确拒绝字读写并说明去处") {
    AsciiTemplate p({});
    QVector<quint16> out;
    QString strErr;
    CHECK(p.encodeReadWords(QStringLiteral("D1"), 1).isEmpty());
    CHECK(p.encodeWriteWords(QStringLiteral("D1"), {1}).isEmpty());
    CHECK_FALSE(p.decodeReadWords(QByteArrayLiteral("x"), 1, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("不支持字读写")));
    CHECK(strErr.contains(QStringLiteral("发送结果")));      // 文案要指出该用什么
    CHECK_FALSE(p.decodeWriteAck(QByteArrayLiteral("x"), &strErr));
    CHECK(p.maxWordsPerRequest() == 0);
    CHECK(p.name() == QStringLiteral("ascii"));
}
