// 20260913 ZJH M4 串口切片：串口传输。
//
// 【为什么分两组】串口传输的一半逻辑（参数字符串解析、错误路径、幂等）不需要任何硬件，
// 这一组无条件跑。真实收发需要一对相连的串口，本机没有，所以第二组靠环境变量
// **QUARTZ_TEST_SERIAL_PAIR=COM10,COM11** 开启——装好 com0com 建出串口对后设上它，
// 这一组自动生效，不用改一行代码。
//
// 没设环境变量时第二组会**明确报告自己被跳过**，不是静默通过。静默通过的用例比没有用例更糟：
// 它会让人以为这条路已经验过。
#include <doctest/doctest.h>
#include "SerialTransport.h"
#include <QByteArray>
#include <QSerialPort>
#include <QString>
#include <QtGlobal>
#include <cstdio>

using namespace quartz::comm;

namespace {

// 20260913 ZJH 读环境变量拿串口对。格式 "COM10,COM11"；未设或格式不对返回 false。
// 用 qEnvironmentVariable 而不是 std::getenv：后者在 MSVC 上报 C4996（本项目零警告），
// 且 Qt 这个版本顺带处理了编码
bool serialPairFromEnv(QString* pA, QString* pB) {
    const QString strEnv = qEnvironmentVariable("QUARTZ_TEST_SERIAL_PAIR");
    if (strEnv.trimmed().isEmpty()) return false;
    const QStringList parts = strEnv.split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (parts.size() != 2) return false;
    *pA = parts[0].trimmed();
    *pB = parts[1].trimmed();
    return !pA->isEmpty() && !pB->isEmpty();
}

void reportSkipped(const char* szWhat) {
    std::printf("\n[跳过] %s —— 未设 QUARTZ_TEST_SERIAL_PAIR。\n"
                "        装好虚拟串口对后设为形如 COM10,COM11 即可自动启用本组用例。\n", szWhat);
    std::fflush(stdout);
}

}   // namespace

// ===================== 不需要硬件的一组 =====================

TEST_CASE("串口传输：三个参数字符串的解析口径") {
    QSerialPort::Parity parity{};
    CHECK(SerialTransport::parityFromText(QStringLiteral("none"), &parity));
    CHECK(parity == QSerialPort::NoParity);
    CHECK(SerialTransport::parityFromText(QString(), &parity));          // 空按 none
    CHECK(parity == QSerialPort::NoParity);
    CHECK(SerialTransport::parityFromText(QStringLiteral("EVEN"), &parity));   // 大小写不敏感
    CHECK(parity == QSerialPort::EvenParity);
    CHECK(SerialTransport::parityFromText(QStringLiteral("odd"), &parity));
    CHECK(parity == QSerialPort::OddParity);
    // 20260913 ZJH 认不出就明确失败，不许猜一个默认值——串口参数配错的表现是收到一堆乱码，
    // 比明确报错难查得多
    CHECK_FALSE(SerialTransport::parityFromText(QStringLiteral("mark"), &parity));

    QSerialPort::StopBits stop{};
    CHECK(SerialTransport::stopBitsFromText(QStringLiteral("1"), &stop));
    CHECK(stop == QSerialPort::OneStop);
    CHECK(SerialTransport::stopBitsFromText(QStringLiteral("1.5"), &stop));
    CHECK(stop == QSerialPort::OneAndHalfStop);
    CHECK(SerialTransport::stopBitsFromText(QStringLiteral("2"), &stop));
    CHECK(stop == QSerialPort::TwoStop);
    CHECK_FALSE(SerialTransport::stopBitsFromText(QStringLiteral("3"), &stop));

    QSerialPort::FlowControl flow{};
    CHECK(SerialTransport::flowControlFromText(QStringLiteral("none"), &flow));
    CHECK(flow == QSerialPort::NoFlowControl);
    CHECK(SerialTransport::flowControlFromText(QStringLiteral("hardware"), &flow));
    CHECK(flow == QSerialPort::HardwareControl);
    CHECK(SerialTransport::flowControlFromText(QStringLiteral("software"), &flow));
    CHECK(flow == QSerialPort::SoftwareControl);
    CHECK_FALSE(SerialTransport::flowControlFromText(QStringLiteral("xonxoff"), &flow));
}

TEST_CASE("串口传输：坏参数在 open 时就拒绝，文案指出是哪一项") {
    QString strErr;
    auto openWith = [&](SerialPortSettings s) {
        SerialTransport tr(s);
        strErr.clear();
        return tr.open(&strErr);
    };

    SerialPortSettings base;
    base.strPort = QStringLiteral("COM_NOT_EXIST_9999");

    SerialPortSettings badParity = base;
    badParity.strParity = QStringLiteral("mark");
    CHECK_FALSE(openWith(badParity));
    CHECK(strErr.contains(QString::fromUtf8("校验位")));

    SerialPortSettings badStop = base;
    badStop.strStopBits = QStringLiteral("3");
    CHECK_FALSE(openWith(badStop));
    CHECK(strErr.contains(QString::fromUtf8("停止位")));

    SerialPortSettings badFlow = base;
    badFlow.strFlowControl = QStringLiteral("xonxoff");
    CHECK_FALSE(openWith(badFlow));
    CHECK(strErr.contains(QString::fromUtf8("流控")));

    SerialPortSettings badBits = base;
    badBits.nDataBits = 9;
    CHECK_FALSE(openWith(badBits));
    CHECK(strErr.contains(QString::fromUtf8("数据位")));

    SerialPortSettings noPort;
    CHECK_FALSE(openWith(noPort));
    CHECK(strErr.contains(QString::fromUtf8("串口名为空")));
}

TEST_CASE("串口传输：打不开的端口给出带端口名与参数的原因，且不留半开对象") {
    SerialPortSettings s;
    s.strPort = QStringLiteral("COM_NOT_EXIST_9999");
    s.nBaudRate = 19200;
    SerialTransport tr(s);

    CHECK(tr.state() == LinkState::Offline);
    CHECK_FALSE(tr.isOpen());

    QString strErr;
    CHECK_FALSE(tr.open(&strErr));
    // 20260913 ZJH 文案要能定位：现场同时接几个串口设备时，只写「打开失败」既不知道是哪个口，
    // 也不知道是不是参数配错
    CHECK(strErr.contains(QStringLiteral("COM_NOT_EXIST_9999")));
    CHECK(strErr.contains(QStringLiteral("19200")));
    CHECK_FALSE(tr.isOpen());

    // 没打开时收发都要拒绝，且不许崩
    QByteArray buf;
    CHECK_FALSE(tr.writeAll(QByteArrayLiteral("x"), 100, &strErr));
    CHECK_FALSE(tr.readAvailable(&buf, 100, &strErr));
    tr.close();      // 幂等：没开过也能关
    tr.close();
}

// ===================== 需要虚拟串口对的一组 =====================

TEST_CASE("串口传输：虚拟串口对上真实收发（需 QUARTZ_TEST_SERIAL_PAIR）") {
    QString strA, strB;
    if (!serialPairFromEnv(&strA, &strB)) {
        reportSkipped("串口真实收发");
        return;
    }

    SerialPortSettings sa;
    sa.strPort = strA;
    sa.nBaudRate = 115200;
    SerialPortSettings sb = sa;
    sb.strPort = strB;

    SerialTransport a(sa);
    SerialTransport b(sb);
    QString strErr;
    REQUIRE_MESSAGE(a.open(&strErr), strErr.toStdString());
    REQUIRE_MESSAGE(b.open(&strErr), strErr.toStdString());
    CHECK(a.state() == LinkState::Connected);
    CHECK(a.open(&strErr));   // 幂等

    const QByteArray payload = QByteArrayLiteral("\x01\x03\x00\x64\x00\x02\x85\xD4");
    REQUIRE_MESSAGE(a.writeAll(payload, 1000, &strErr), strErr.toStdString());

    QByteArray got;
    // 20260913 ZJH 串口按字节流到达，一次 readAvailable 未必收全，要累积到期望长度
    for (int i = 0; i < 20 && got.size() < payload.size(); ++i) {
        b.readAvailable(&got, 200, &strErr);
    }
    CHECK(got == payload);

    // 20260913 ZJH 追加语义：再收一轮，缓冲里应当是两份而不是被覆盖成一份
    REQUIRE(a.writeAll(payload, 1000, &strErr));
    for (int i = 0; i < 20 && got.size() < payload.size() * 2; ++i) {
        b.readAvailable(&got, 200, &strErr);
    }
    CHECK(got == payload + payload);

    a.close();
    b.close();
}

TEST_CASE("串口传输：同一端口被占用时第二次打开要失败（需 QUARTZ_TEST_SERIAL_PAIR）") {
    QString strA, strB;
    if (!serialPairFromEnv(&strA, &strB)) {
        reportSkipped("串口独占");
        return;
    }
    SerialPortSettings s;
    s.strPort = strA;
    SerialTransport first(s);
    QString strErr;
    REQUIRE_MESSAGE(first.open(&strErr), strErr.toStdString());

    // 20260913 ZJH 串口是独占资源。第二个使用者必须拿到明确的失败，
    // 而不是「打开成功但收不到数据」——后者在现场极难查
    SerialTransport second(s);
    QString strErr2;
    CHECK_FALSE(second.open(&strErr2));
    CHECK(strErr2.contains(strA));
    first.close();
}
