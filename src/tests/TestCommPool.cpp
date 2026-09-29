// 20260913 ZJH M4-P4 Task12/13：方案 comm 段解析与通道池。
//
// 最要紧的一条是**空段合法**：default.json 与 grid_demo.json 都没有 comm 段，
// 它们的无头闸门一个字节都不能因此受影响。
//
// 通道池这一侧照三件事：按名寻址、未知通道名给出**能自救**的错误文案（列出有哪些通道）、
// 反复建停不泄漏
#include <doctest/doctest.h>
#include "CommConfig.h"
#include "CommPool.h"
#include <QJsonDocument>

using namespace quartz::comm;

namespace {

QJsonObject obj(const char* szJson) {
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(QByteArray(szJson), &err);
    REQUIRE_MESSAGE(err.error == QJsonParseError::NoError, err.errorString().toStdString());
    return doc.object();
}

CommConfig slaveOnlyCfg(int nRegisterSize = 64) {
    CommConfig cfg;
    ChannelConfig c;
    c.strName       = QStringLiteral("s1");
    c.bSlave        = true;
    c.strTransport  = QStringLiteral("tcpServer");
    c.nPort         = 0;                    // 让 OS 挑端口，用例不撞占用
    c.strProtocol   = QStringLiteral("modbusTcp");
    c.nRegisterSize = nRegisterSize;
    cfg.channels.append(c);
    return cfg;
}

}   // namespace

// ===================== CommConfig =====================

TEST_CASE("comm 段：空段合法且通道表为空") {
    CommConfig cfg;
    QString strErr;
    // 20260913 ZJH 这一条是整组用例里最要紧的：绝大多数方案没有 comm 段，
    // 它们不能因此装配失败
    REQUIRE(CommConfig::fromJson(QJsonObject(), &cfg, &strErr));
    CHECK(cfg.channels.isEmpty());
    REQUIRE(CommConfig::fromJson(obj(R"({"channels":[]})"), &cfg, &strErr));
    CHECK(cfg.channels.isEmpty());
    // 20260913 ZJH 有 comm 段但没有 channels 键，也当空段
    REQUIRE(CommConfig::fromJson(obj(R"({"note":"以后再配"})"), &cfg, &strErr));
    CHECK(cfg.channels.isEmpty());
}

TEST_CASE("comm 段：主站与从站各解析一条") {
    CommConfig cfg;
    QString strErr;
    REQUIRE_MESSAGE(CommConfig::fromJson(obj(R"({"channels":[
        {"name":"plc1","kind":"master",
         "transport":{"type":"tcpClient","host":"127.0.0.1","port":502},
         "protocol":{"type":"modbusTcp","unitId":3},
         "requestTimeoutMs":800,"addrPrefix":"D"},
        {"name":"plc2","kind":"slave",
         "transport":{"type":"tcpServer","port":5020},
         "protocol":{"type":"modbusTcp"},"registerSize":256}
    ]})"), &cfg, &strErr), strErr.toStdString());
    REQUIRE(cfg.channels.size() == 2);
    CHECK(cfg.channels[0].strName == QStringLiteral("plc1"));
    CHECK_FALSE(cfg.channels[0].bSlave);
    CHECK(cfg.channels[0].strHost == QStringLiteral("127.0.0.1"));
    CHECK(cfg.channels[0].nPort == 502);
    CHECK(cfg.channels[0].nUnitId == 3);
    CHECK(cfg.channels[0].nRequestTimeoutMs == 800);
    CHECK(cfg.channels[0].strAddrPrefix == QStringLiteral("D"));
    CHECK(cfg.channels[1].bSlave);
    CHECK(cfg.channels[1].nPort == 5020);
    CHECK(cfg.channels[1].nRegisterSize == 256);
}

TEST_CASE("comm 段：坏配置逐条拒绝，文案带通道名") {
    CommConfig cfg;
    QString strErr;
    auto bad = [&](const char* szJson, const char* szExpectInMsg) {
        strErr.clear();
        CHECK_FALSE(CommConfig::fromJson(obj(szJson), &cfg, &strErr));
        CHECK_FALSE(strErr.isEmpty());
        if (szExpectInMsg) {
            // 20260913 ZJH 必须 fromUtf8 不能 QLatin1String：源文件是 UTF-8，
            // QLatin1String 会把「重复」这类中文的 UTF-8 字节按 Latin-1 逐字节解释成乱码，
            // 于是**永远匹配不上**——而实现的文案其实完全正确。踩过一次
            CHECK_MESSAGE(strErr.contains(QString::fromUtf8(szExpectInMsg)), strErr.toStdString());
        }
    };
    bad(R"({"channels":[{"kind":"master"}]})", "name");                                    // 缺 name
    bad(R"({"channels":[{"name":"a","kind":"???"}]})", "a");                               // kind 不认识
    bad(R"({"channels":[{"name":"a","kind":"master","transport":{"type":"tcpClient","host":"h","port":1}},
            {"name":"a","kind":"master","transport":{"type":"tcpClient","host":"h","port":2}}]})", "重复");
    bad(R"({"channels":[{"name":"a","kind":"master","transport":{"type":"tcpClient","port":502}}]})", "host");
    bad(R"({"channels":[{"name":"a","kind":"slave","transport":{"type":"tcpClient","host":"h","port":1}}]})", "从站");
    bad(R"({"channels":[{"name":"a","kind":"master","transport":{"type":"tcpClient","host":"h","port":99999},
            "protocol":{"type":"modbusTcp"}}]})", "port");
    bad(R"({"channels":[{"name":"a","kind":"master","transport":{"type":"tcpClient","host":"h","port":1},
            "protocol":{"type":"nope"}}]})", "nope");
    // 20260913 ZJH 从站本切片只实现了 Modbus。明说比让它跑起来后不应答强
    bad(R"({"channels":[{"name":"a","kind":"slave","transport":{"type":"tcpServer","port":0},
            "protocol":{"type":"pcLink"}}]})", "从站");
    // 20260913 ZJH 串口在下一切片，现在配了要给出「下一切片」这个信息，不要只说不认识
    bad(R"({"channels":[{"name":"a","kind":"master","transport":{"type":"serial","port":1},
            "protocol":{"type":"modbusTcp"}}]})", "串口");
    bad(R"({"channels":"不是数组"})", nullptr);
}

TEST_CASE("comm 段：超时与映像大小被钳制") {
    CommConfig cfg;
    QString strErr;
    REQUIRE(CommConfig::fromJson(obj(R"({"channels":[
        {"name":"a","kind":"master","transport":{"type":"tcpClient","host":"h","port":1,"connectTimeoutMs":999999},
         "protocol":{"type":"modbusTcp"},"requestTimeoutMs":999999,"registerSize":999999}
    ]})"), &cfg, &strErr));
    // 20260913 ZJH 上限 2000：必须小于 WorkerHost::stop 的 3000 缺省，
    // 否则一次卡住的请求能把停机拖成强制终止
    CHECK(cfg.channels[0].nRequestTimeoutMs == 2000);
    CHECK(cfg.channels[0].nRegisterSize == 65536);
    // 20260929 ZJH ③ 修复（P0-1）：连接超时同一个上限（原来 10000）——首连卡在 open 里的通道线程处理不了停机投递，
    // 超过 WorkerHost::stop 的 3000 就被强杀；试跑自有池早就钳到 2000，两池同口径
    CHECK(cfg.channels[0].nConnectTimeoutMs == 2000);
}

TEST_CASE("comm 段：ASCII 模板的起止符与校验") {
    CommConfig cfg;
    QString strErr;
    REQUIRE_MESSAGE(CommConfig::fromJson(obj(R"({"channels":[
        {"name":"up","kind":"master","transport":{"type":"tcpClient","host":"h","port":9000},
         "protocol":{"type":"ascii","end":"\r\n","sep":";","checksum":"crc16"}}
    ]})"), &cfg, &strErr), strErr.toStdString());
    REQUIRE(cfg.channels.size() == 1);
    CHECK(cfg.channels[0].ascii.strEnd == QByteArrayLiteral("\r\n"));
    CHECK(cfg.channels[0].ascii.strSep == QByteArrayLiteral(";"));
    CHECK(cfg.channels[0].ascii.checksum == AsciiTemplateOptions::Checksum::Crc16);

    CommConfig bad;
    CHECK_FALSE(CommConfig::fromJson(obj(R"({"channels":[
        {"name":"up","kind":"master","transport":{"type":"tcpClient","host":"h","port":9000},
         "protocol":{"type":"ascii","checksum":"md5"}}
    ]})"), &bad, &strErr));
    CHECK(strErr.contains(QStringLiteral("checksum")));
}

TEST_CASE("comm 段：未知键原样保留，往返不丢") {
    CommConfig cfg;
    QString strErr;
    REQUIRE(CommConfig::fromJson(obj(R"({"channels":[
        {"name":"a","kind":"master","transport":{"type":"tcpClient","host":"h","port":1},
         "protocol":{"type":"modbusTcp"},"futureKey":42}
    ]})"), &cfg, &strErr));
    CHECK(cfg.channels[0].extra.value(QStringLiteral("futureKey")).toInt() == 42);

    // 20260913 ZJH 往返：老版本软件打开新版本方案不该把未知配置丢掉
    CommConfig back;
    QString strErr2;
    REQUIRE(CommConfig::fromJson(cfg.toJson(), &back, &strErr2));
    REQUIRE(back.channels.size() == 1);
    CHECK(back.channels[0].extra.value(QStringLiteral("futureKey")).toInt() == 42);
    CHECK(back.channels[0].strName == QStringLiteral("a"));
    CHECK(back.channels[0].nPort == 1);
    CHECK(back.channels[0].nUnitId == 1);
}

// ===================== CommPool =====================

TEST_CASE("通道池：按名寻址，读写落到从站映像") {
    CommPool pool;
    QString strErr;
    REQUIRE_MESSAGE(pool.build(slaveOnlyCfg(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(pool.startAll(&strErr), strErr.toStdString());
    CHECK(pool.channelNames() == QStringList{QStringLiteral("s1")});
    REQUIRE(pool.channel(QStringLiteral("s1")) != nullptr);
    CHECK_FALSE(pool.isEmpty());

    REQUIRE(pool.writeWords(QStringLiteral("s1"), 4, {42}, &strErr));
    QVector<quint16> out;
    REQUIRE(pool.readWords(QStringLiteral("s1"), 4, 1, &out, &strErr));
    REQUIRE(out.size() == 1);
    CHECK(out[0] == 42);
    pool.stopAll();
}

TEST_CASE("通道池：未知通道名的文案要列出有哪些") {
    CommPool pool;
    QString strErr;
    REQUIRE(pool.build(slaveOnlyCfg(), &strErr));
    REQUIRE(pool.startAll(&strErr));

    QVector<quint16> out;
    CHECK_FALSE(pool.readWords(QStringLiteral("nope"), 0, 1, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("nope")));
    // 20260913 ZJH 光说「找不到」还得让人去翻方案文件。列出有哪些，现场看一眼就知道是拼错了
    CHECK(strErr.contains(QStringLiteral("s1")));
    CHECK_FALSE(pool.writeWords(QStringLiteral("nope"), 0, {1}, &strErr));
    CHECK_FALSE(pool.sendBytes(QStringLiteral("nope"), QByteArrayLiteral("x"), &strErr));
    CHECK(pool.channel(QStringLiteral("nope")) == nullptr);
    pool.stopAll();
}

TEST_CASE("通道池：空配置合法，池为空且寻址给出恰当文案") {
    CommPool pool;
    QString strErr;
    REQUIRE(pool.build(CommConfig(), &strErr));
    REQUIRE(pool.startAll(&strErr));
    CHECK(pool.channelNames().isEmpty());
    CHECK(pool.isEmpty());
    QVector<quint16> out;
    CHECK_FALSE(pool.readWords(QStringLiteral("any"), 0, 1, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("没有定义任何通道")));
    pool.stopAll();
}

TEST_CASE("通道池：从站不发字节的原因透得出来") {
    CommPool pool;
    QString strErr;
    REQUIRE(pool.build(slaveOnlyCfg(), &strErr));
    REQUIRE(pool.startAll(&strErr));
    CHECK_FALSE(pool.sendBytes(QStringLiteral("s1"), QByteArrayLiteral("x"), &strErr));
    CHECK(strErr.contains(QStringLiteral("不发字节")));
    pool.stopAll();
}

TEST_CASE("通道池：主站配到没人监听的端口，startAll 仍成功") {
    // 20260913 ZJH PLC 后上电是产线常态。整个方案不该因为 PLC 还没通电就起不来
    CommConfig cfg;
    ChannelConfig c;
    c.strName      = QStringLiteral("m1");
    c.strTransport = QStringLiteral("tcpClient");
    c.strHost      = QStringLiteral("127.0.0.1");
    c.nPort        = 1;                       // 几乎必然无人监听
    c.strProtocol  = QStringLiteral("modbusTcp");
    c.nConnectTimeoutMs = 200;
    c.nRequestTimeoutMs = 200;
    cfg.channels.append(c);

    CommPool pool;
    QString strErr;
    REQUIRE(pool.build(cfg, &strErr));
    REQUIRE_MESSAGE(pool.startAll(&strErr), strErr.toStdString());
    QVector<quint16> out;
    CHECK_FALSE(pool.readWords(QStringLiteral("m1"), 0, 1, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("重连中")));
    pool.stopAll();
}

TEST_CASE("通道池：反复建停不泄漏" * doctest::timeout(90)) {
    for (int i = 0; i < 20; ++i) {
        CommPool pool;
        QString strErr;
        REQUIRE(pool.build(slaveOnlyCfg(), &strErr));
        REQUIRE(pool.startAll(&strErr));
        REQUIRE(pool.writeWords(QStringLiteral("s1"), 0, {static_cast<quint16>(i)}, &strErr));
        pool.stopAll();
    }
    // 20260913 ZJH 不 stopAll 直接析构也要干净：异常路径下没人调它
    {
        CommPool pool;
        QString strErr;
        REQUIRE(pool.build(slaveOnlyCfg(), &strErr));
        REQUIRE(pool.startAll(&strErr));
    }
    CHECK(true);
}

TEST_CASE("通道池：重复 build 会把上一套通道收干净") {
    CommPool pool;
    QString strErr;
    REQUIRE(pool.build(slaveOnlyCfg(), &strErr));
    REQUIRE(pool.startAll(&strErr));
    // 20260913 ZJH 换一套配置重建：旧通道必须已经停掉并释放端口，否则第二次 startAll 会撞占用
    REQUIRE(pool.build(slaveOnlyCfg(32), &strErr));
    REQUIRE_MESSAGE(pool.startAll(&strErr), strErr.toStdString());
    CHECK(pool.channelNames() == QStringList{QStringLiteral("s1")});
    pool.stopAll();
}

TEST_CASE("comm 段：串口通道解析") {
    CommConfig cfg;
    QString strErr;
    REQUIRE_MESSAGE(CommConfig::fromJson(obj(R"({"channels":[
        {"name":"rtu1","kind":"master",
         "transport":{"type":"serial","port":"COM7","baudRate":19200,"dataBits":8,
                      "parity":"even","stopBits":"1","flowControl":"none"},
         "protocol":{"type":"modbusRtu","unitId":3}}
    ]})"), &cfg, &strErr), strErr.toStdString());
    REQUIRE(cfg.channels.size() == 1);
    const ChannelConfig& c = cfg.channels[0];
    CHECK(c.strTransport == QStringLiteral("serial"));
    CHECK(c.strProtocol == QStringLiteral("modbusRtu"));
    // 20260913 ZJH 串口的 port 是**串口名**不是数字端口，与 TCP 复用同一个键名、类型不同
    CHECK(c.serial.strPort == QStringLiteral("COM7"));
    CHECK(c.serial.nBaudRate == 19200);
    CHECK(c.serial.strParity == QStringLiteral("even"));
    CHECK(c.nUnitId == 3);   // RTU 拿 unitId 当从站地址

    // 20260913 ZJH 往返不丢
    CommConfig back;
    QString e2;
    REQUIRE(CommConfig::fromJson(cfg.toJson(), &back, &e2));
    REQUIRE(back.channels.size() == 1);
    CHECK(back.channels[0].serial.strPort == QStringLiteral("COM7"));
    CHECK(back.channels[0].serial.nBaudRate == 19200);
    CHECK(back.channels[0].serial.strParity == QStringLiteral("even"));
}

TEST_CASE("comm 段：串口坏参数在装配期就拒绝") {
    CommConfig cfg;
    QString strErr;
    auto bad = [&](const char* szJson, const char* szExpect) {
        strErr.clear();
        CHECK_FALSE(CommConfig::fromJson(obj(szJson), &cfg, &strErr));
        CHECK_MESSAGE(strErr.contains(QString::fromUtf8(szExpect)), strErr.toStdString());
    };
    // 20260913 ZJH 串口参数配错的现场表现是收到一堆乱码，比一句明确的配置错难查得多，
    // 所以三个字符串枚举都要在装配期拦住，不留到 open() 才发现
    bad(R"({"channels":[{"name":"a","kind":"master","transport":{"type":"serial"},
            "protocol":{"type":"modbusRtu"}}]})", "串口名");
    bad(R"({"channels":[{"name":"a","kind":"master","transport":{"type":"serial","port":"COM7","parity":"mark"},
            "protocol":{"type":"modbusRtu"}}]})", "校验位");
    bad(R"({"channels":[{"name":"a","kind":"master","transport":{"type":"serial","port":"COM7","stopBits":"3"},
            "protocol":{"type":"modbusRtu"}}]})", "停止位");
    bad(R"({"channels":[{"name":"a","kind":"master","transport":{"type":"serial","port":"COM7","flowControl":"xon"},
            "protocol":{"type":"modbusRtu"}}]})", "流控");
    bad(R"({"channels":[{"name":"a","kind":"master","transport":{"type":"serial","port":"COM7","dataBits":9},
            "protocol":{"type":"modbusRtu"}}]})", "数据位");
    // 20260913 ZJH 从站是被动应答，配成串口是概念错
    bad(R"({"channels":[{"name":"a","kind":"slave","transport":{"type":"serial","port":"COM7"},
            "protocol":{"type":"modbusTcp"}}]})", "从站");
}
