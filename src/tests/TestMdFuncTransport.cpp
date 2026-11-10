// 20261110 ZJH 三菱 MELSEC 板卡传输（transport.type = "melsecBoard"，桥接 MC 3E 帧 ↔ MdFunc32 调用）。
// 假板卡：一张假函数表 + 按（网络号, 站号, 软元件类型, 编号）存字的内存，可指定下一笔返回码。
// 判据：经 MasterChannel 读写落到假板卡的目标站与软元件类型上；正数返回码归 PlcNak 且不断链；负数返回码归 Timeout、
// 断链后重新 mdOpen；同一通道两个传输只 mdOpen / mdClose 一次；认不出的请求回 0xC059；配置往返与装配期拒绝。
// 实机用例在 ccl_real 套件里，缺省跳过，到装了板卡的工控机上手动跑：quartz_tests -ts=ccl_real --no-skip
#include <doctest/doctest.h>
#include "CommConfig.h"
#include "CommErrorKind.h"
#include "CommPool.h"
#include "MasterChannel.h"
#include "MdFuncTransport.h"
#include "协议/MitsubishiMc3e.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QElapsedTimer>
#include <QThread>
#include <atomic>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <tuple>

using namespace quartz::comm;

namespace {

// 20261110 ZJH 假板卡的全部状态（函数表只能是普通函数指针，所以状态放全局，每个用例开头 reset）
struct FakeBoard {
    std::map<std::tuple<long, long, long, long>, quint16> mem;   // （网络号, 站号, 软元件类型, 编号）→ 字
    int  nOpenCalls = 0;      // mdOpen 调了几次
    int  nCloseCalls = 0;     // mdClose 调了几次
    short nOpenRc = 0;        // 下一次 mdOpen 的返回码
    long nNextRc = 0;         // 下一笔读写的返回码（用一次即归零）
    long nLastNet = -1;       // 最近一笔的网络号
    long nLastSt = -1;        // 最近一笔的站号
    long nLastDevType = -1;   // 最近一笔的软元件类型
    long nLastDevNo = -1;     // 最近一笔的首编号
    long nLastSize = -1;      // 最近一笔请求的字节数
    int  nIoCalls = 0;        // 读写一共调了几次
};
FakeBoard g_board;            // 20261110 ZJH 用例共用的假板卡
std::map<std::tuple<long, long, long>, bool> g_bits;   // 20261110 ZJH 位软元件 M 的内存：（网络号, 站号, 编号）→ 位
std::atomic<int> g_nBlockMs{0};   // 20261110 ZJH 下一笔读写先睡这么久再返回（模拟目标站不在线时驱动卡住；用一次即归零）
constexpr long kFakeDevM = 4;     // 20261110 ZJH Mdfunc.h 的 DevM

// 20261110 ZJH 每个用例开头把假板卡清干净
void resetBoard() {
    g_board = FakeBoard{};
    g_bits.clear();
    g_nBlockMs = 0;
}

// 20261110 ZJH 假 mdOpen：句柄 = 通道号（与真驱动 11-10 实测一致）
short fakeOpen(short nChannel, short, long* pPath) {
    ++g_board.nOpenCalls;     // 20261110 ZJH 记次数
    if (g_board.nOpenRc != 0) return g_board.nOpenRc;   // 20261110 ZJH 指定了失败
    *pPath = nChannel;        // 20261110 ZJH 交回句柄
    return 0;                 // 20261110 ZJH 成功
}

// 20261110 ZJH 假 mdClose：只记次数
short fakeClose(long) {
    ++g_board.nCloseCalls;    // 20261110 ZJH 记次数
    return 0;                 // 20261110 ZJH 成功
}

// 20261110 ZJH 记下一笔的参数，取走指定的返回码
long takeRc(long nNet, long nSt, long nDevType, long nDevNo, long nSize) {
    ++g_board.nIoCalls;
    g_board.nLastNet = nNet; g_board.nLastSt = nSt; g_board.nLastDevType = nDevType;
    g_board.nLastDevNo = nDevNo; g_board.nLastSize = nSize;
    const long nRc = g_board.nNextRc;   // 20261110 ZJH 指定的返回码
    g_board.nNextRc = 0;                // 20261110 ZJH 用一次即归零
    const int nBlock = g_nBlockMs.exchange(0);   // 20261110 ZJH 指定了卡住：取走并归零
    if (nBlock > 0) QThread::msleep(nBlock);     // 20261110 ZJH 像真驱动那样阻塞在调用里
    return nRc;
}

// 20261110 ZJH 假 mdReceiveEx：从内存按字取出
long fakeReceive(long, long nNet, long nSt, long nDevType, long nDevNo, long* pSize, void* pData) {
    const long nRc = takeRc(nNet, nSt, nDevType, nDevNo, *pSize);
    if (nRc != 0) return nRc;           // 20261110 ZJH 指定了错误
    auto* p = static_cast<quint16*>(pData);
    if (nDevType == kFakeDevM) {        // 20261110 ZJH 位软元件：照真驱动，首编号不是 8 的倍数返回 -2（11-10 实测）
        if (nDevNo % 8 != 0) return -2;
        for (long i = 0; i < *pSize / 2; ++i) {   // 20261110 ZJH 16 个位拼一个字，低位在前
            quint16 w = 0;
            for (int b = 0; b < 16; ++b) if (g_bits[{nNet, nSt, nDevNo + i * 16 + b}]) w = static_cast<quint16>(w | (1u << b));
            p[i] = w;
        }
        return 0;
    }
    for (long i = 0; i < *pSize / 2; ++i) p[i] = g_board.mem[{nNet, nSt, nDevType, nDevNo + i}];   // 20261110 ZJH 没写过的按 0
    return 0;
}

// 20261110 ZJH 假 mdSendEx：按字写进内存
long fakeSend(long, long nNet, long nSt, long nDevType, long nDevNo, long* pSize, void* pData) {
    const long nRc = takeRc(nNet, nSt, nDevType, nDevNo, *pSize);
    if (nRc != 0) return nRc;           // 20261110 ZJH 指定了错误
    const auto* p = static_cast<const quint16*>(pData);
    if (nDevType == kFakeDevM) {        // 20261110 ZJH 位软元件：同样要求首编号是 8 的倍数
        if (nDevNo % 8 != 0) return -2;
        for (long i = 0; i < *pSize / 2; ++i) {
            for (int b = 0; b < 16; ++b) g_bits[{nNet, nSt, nDevNo + i * 16 + b}] = ((p[i] >> b) & 1) != 0;
        }
        return 0;
    }
    for (long i = 0; i < *pSize / 2; ++i) g_board.mem[{nNet, nSt, nDevType, nDevNo + i}] = p[i];
    return 0;
}

// 20261110 ZJH 假 mdDevSetEx / mdDevRstEx：单点置位 / 复位
long fakeDevSet(long, long nNet, long nSt, long nDevType, long nDevNo) {
    const long nRc = takeRc(nNet, nSt, nDevType, nDevNo, 0);
    if (nRc != 0) return nRc;
    g_bits[{nNet, nSt, nDevNo}] = true;
    return 0;
}
long fakeDevRst(long, long nNet, long nSt, long nDevType, long nDevNo) {
    const long nRc = takeRc(nNet, nSt, nDevType, nDevNo, 0);
    if (nRc != 0) return nRc;
    g_bits[{nNet, nSt, nDevNo}] = false;
    return 0;
}

// 20261110 ZJH 假函数表
const MdFuncApi* fakeApi() {
    static MdFuncApi api;
    api.mdOpen = &fakeOpen; api.mdClose = &fakeClose; api.mdReceiveEx = &fakeReceive; api.mdSendEx = &fakeSend;
    api.mdDevSetEx = &fakeDevSet; api.mdDevRstEx = &fakeDevRst;
    return &api;
}

// 20261110 ZJH 分类名转 std::string（doctest 对 const char* 打地址）
std::string kindName(CommErrorKind eKind) { return commErrorKindName(eKind); }

// 20261110 ZJH 一条接到假板卡的 MC 3E 主站通道（通道 151，网络 1 站 1）
std::unique_ptr<MasterChannel> boardChannel(const QString& strPrefix = QStringLiteral("D")) {
    MasterChannelOptions o;
    o.nRequestTimeoutMs = 500;
    o.strAddrPrefix = strPrefix;
    o.nReconnectIntervalMs = 100;   // 20261110 ZJH 断链后 100 ms 就重连，用例不用等退避表的 1 s
    return std::make_unique<MasterChannel>(QStringLiteral("ccl_test"),
        std::make_unique<MdFuncTransport>(MdFuncTarget{151, 1, 1}, fakeApi()),
        std::make_unique<MitsubishiMc3e>(), o);
}

}   // namespace

TEST_CASE("MELSEC 板卡：经通道读写落到目标站与软元件类型上（D → 13、W → 24）") {
    resetBoard();
    g_board.mem[{1, 1, 13, 100}] = 0x1234;   // 20261110 ZJH 网络 1 站 1 的 D100
    g_board.mem[{1, 1, 13, 101}] = 0xBEEF;   // 20261110 ZJH D101
    auto pCh = boardChannel();
    QString strErr;
    REQUIRE_MESSAGE(pCh->start(&strErr), strErr.toStdString());
    CHECK(pCh->state() == LinkState::Connected);

    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::Timeout;
    REQUIRE_MESSAGE(pCh->readWords(100, 2, &out, &strErr, &eKind), strErr.toStdString());
    CHECK(kindName(eKind) == "None");
    REQUIRE(out.size() == 2);
    CHECK(out[0] == 0x1234);
    CHECK(out[1] == 0xBEEF);
    CHECK(g_board.nLastNet == 1);      // 20261110 ZJH 网络号取传输配置，不取 3E 头里的 0
    CHECK(g_board.nLastSt == 1);       // 20261110 ZJH 站号同上
    CHECK(g_board.nLastDevType == 13); // 20261110 ZJH DevD
    CHECK(g_board.nLastDevNo == 100);
    CHECK(g_board.nLastSize == 4);     // 20261110 ZJH 两个字 = 4 字节

    REQUIRE_MESSAGE(pCh->writeWords(9000, {7, 8, 9}, &strErr), strErr.toStdString());
    CHECK(g_board.mem[{1, 1, 13, 9000}] == 7);   // 20261110 ZJH 从板卡那一侧核对，不是回声
    CHECK(g_board.mem[{1, 1, 13, 9002}] == 9);
    pCh->stop();

    auto pW = boardChannel(QStringLiteral("W"));   // 20261110 ZJH W 前缀走 DevW
    REQUIRE(pW->start(&strErr));
    REQUIRE(pW->writeWords(16, {42}, &strErr));
    CHECK(g_board.nLastDevType == 24);
    CHECK(g_board.mem[{1, 1, 24, 16}] == 42);
    pW->stop();
}

TEST_CASE("MELSEC 板卡：驱动返回正数（PLC 侧的错）归 PlcNak、文案带原码、不断链") {
    resetBoard();
    auto pCh = boardChannel();
    QString strErr;
    REQUIRE(pCh->start(&strErr));
    g_board.nNextRc = 0x4031;          // 20261110 ZJH 软元件越界（与 MC 结束代码同一套编号）
    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(99999, 1, &out, &strErr, &eKind));
    CHECK(kindName(eKind) == "PlcNak");
    CHECK(strErr.contains(QStringLiteral("4031")));
    CHECK(pCh->state() == LinkState::Connected);   // 20261110 ZJH 拒绝不是链路问题
    CHECK(g_board.nCloseCalls == 0);
    REQUIRE_MESSAGE(pCh->readWords(0, 1, &out, &strErr), strErr.toStdString());   // 20261110 ZJH 下一笔照常
    // 20261110 ZJH 驱动本地拒掉的参数错（-2 编号越界，11-10 实机读 D9999999 的返回码）：同样归 PlcNak、不断链，文案是 0x4031
    g_board.nNextRc = -2;
    eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(9999999, 1, &out, &strErr, &eKind));
    CHECK(kindName(eKind) == "PlcNak");
    CHECK(strErr.contains(QStringLiteral("4031")));
    g_board.nNextRc = -3;              // 20261110 ZJH 软元件类型不对 → 0x4030
    CHECK_FALSE(pCh->readWords(0, 1, &out, &strErr, &eKind));
    CHECK(strErr.contains(QStringLiteral("4030")));
    CHECK(pCh->state() == LinkState::Connected);
    CHECK(g_board.nCloseCalls == 0);   // 20261110 ZJH 没有白白重开通道
    pCh->stop();
}

TEST_CASE("MELSEC 板卡：驱动返回负数归 Timeout、文案带返回码，断链后重新 mdOpen 并恢复") {
    resetBoard();
    auto pCh = boardChannel();
    QString strErr;
    REQUIRE(pCh->start(&strErr));
    CHECK(g_board.nOpenCalls == 1);
    // 20261110 ZJH 小于 0x4000 的正数是网络路由一侧的错（11-10 实测：网络号不存在返回 101），不是 PLC 的结束代码：同样归 Timeout
    g_board.nNextRc = 101;
    QVector<quint16> outRoute;
    CommErrorKind eRoute = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(0, 1, &outRoute, &strErr, &eRoute));
    CHECK(kindName(eRoute) == "Timeout");
    CHECK(strErr.contains(QStringLiteral("101")));
    for (int i = 0; i < 40 && pCh->state() != LinkState::Connected; ++i) QThread::msleep(50);   // 20261110 ZJH 等它重连回来再测下一种
    REQUIRE(pCh->state() == LinkState::Connected);
    const int nOpenBefore = g_board.nOpenCalls;   // 20261110 ZJH 这一轮开始前 mdOpen 的次数
    const int nCloseBefore = g_board.nCloseCalls; // 20261110 ZJH 这一轮开始前 mdClose 的次数
    g_board.nNextRc = -16;             // 20261110 ZJH 网络号 / 站号错（11-10 实测码）
    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(0, 1, &out, &strErr, &eKind));
    CHECK(kindName(eKind) == "Timeout");
    CHECK(strErr.contains(QStringLiteral("-16")));
    CHECK(g_board.nCloseCalls == nCloseBefore + 1);   // 20261110 ZJH 断链即交还句柄
    // 20261110 ZJH 等重连（固定间隔 100 ms）：一直等到真的重新 mdOpen，最多 2 s
    for (int i = 0; i < 40 && g_board.nOpenCalls < nOpenBefore + 1; ++i) QThread::msleep(50);
    CHECK(g_board.nOpenCalls == nOpenBefore + 1);
    for (int i = 0; i < 40 && pCh->state() != LinkState::Connected; ++i) QThread::msleep(50);
    REQUIRE_MESSAGE(pCh->readWords(0, 1, &out, &strErr), strErr.toStdString());   // 20261110 ZJH 恢复后照常读
    pCh->stop();
}

TEST_CASE("MELSEC 板卡：循环传送的配法——网络 0 站 255 加 W 前缀，读写落在板卡本站的链接寄存器上") {
    resetBoard();
    g_board.mem[{0, 255, 24, 0x1F0}] = 1234;   // 20261110 ZJH 本站 LW1F0（PLC 那一段刷过来的值）
    MasterChannelOptions o;
    o.nRequestTimeoutMs = 500;
    o.strAddrPrefix = QStringLiteral("W");     // 20261110 ZJH 链接寄存器
    MasterChannel ch(QStringLiteral("ccl_cyclic"), std::make_unique<MdFuncTransport>(MdFuncTarget{151, 0, 255}, fakeApi()),
                     std::make_unique<MitsubishiMc3e>(), o);
    QString strErr;
    REQUIRE_MESSAGE(ch.start(&strErr), strErr.toStdString());
    QVector<quint16> out;
    REQUIRE_MESSAGE(ch.readWords(0x1F0, 1, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 1);
    CHECK(out[0] == 1234);
    CHECK(g_board.nLastNet == 0);      // 20261110 ZJH 本站：网络号 0
    CHECK(g_board.nLastSt == 255);     // 20261110 ZJH 本站：站号 255
    CHECK(g_board.nLastDevType == 24); // 20261110 ZJH DevW
    REQUIRE_MESSAGE(ch.writeWords(0x3F0, {5678}, &strErr), strErr.toStdString());   // 20261110 ZJH 板卡自己那一段
    CHECK(g_board.mem[{0, 255, 24, 0x3F0}] == 5678);
    ch.stop();
}

TEST_CASE("MELSEC 板卡：同一通道两个传输只 mdOpen / mdClose 一次；关两次不崩；open 失败带返回码") {
    resetBoard();
    QString strErr;
    MdFuncTransport a(MdFuncTarget{151, 1, 1}, fakeApi());
    MdFuncTransport b(MdFuncTarget{151, 1, 2}, fakeApi());   // 20261110 ZJH 同一块板卡、另一个站
    REQUIRE(a.open(&strErr));
    REQUIRE(b.open(&strErr));
    CHECK(a.open(&strErr));            // 20261110 ZJH 幂等
    CHECK(g_board.nOpenCalls == 1);    // 20261110 ZJH 共用一个句柄
    a.close();
    CHECK(g_board.nCloseCalls == 0);   // 20261110 ZJH b 还在用：不许真关
    CHECK(b.isOpen());
    b.close();
    CHECK(g_board.nCloseCalls == 1);   // 20261110 ZJH 最后一个交还才关
    b.close();                         // 20261110 ZJH 幂等
    CHECK(g_board.nCloseCalls == 1);

    g_board.nOpenRc = -8;              // 20261110 ZJH 打开失败
    MdFuncTransport c(MdFuncTarget{152, 1, 1}, fakeApi());
    CHECK_FALSE(c.open(&strErr));
    CHECK(strErr.contains(QStringLiteral("152")));
    CHECK(strErr.contains(QStringLiteral("-8")));
    CHECK_FALSE(c.isOpen());
    g_board.nOpenRc = 0;
    REQUIRE(c.open(&strErr));          // 20261110 ZJH 失败不留残记录：下次照常 mdOpen
    c.close();
}

TEST_CASE("MELSEC 板卡：认不出的请求回 0xC059 拒绝帧；没打开时收发报错") {
    resetBoard();
    QString strErr;
    MdFuncTransport t(MdFuncTarget{151, 1, 1}, fakeApi());
    QByteArray buf;
    CHECK_FALSE(t.writeAll(QByteArrayLiteral("x"), 100, &strErr));   // 20261110 ZJH 没开：报错不崩
    CHECK_FALSE(t.readAvailable(&buf, 100, &strErr));
    REQUIRE(t.open(&strErr));

    // 20261110 ZJH 位单位成批读（子指令 0001）：本传输只做字单位
    const QByteArray bitRead = QByteArray::fromHex("500000FFFF03000C00100001040100640000A80100");
    REQUIRE(t.writeAll(bitRead, 100, &strErr));
    REQUIRE(t.readAvailable(&buf, 100, &strErr));
    MitsubishiMc3e proto;
    CHECK(proto.isRejectFrame(buf));
    CHECK(buf.mid(9, 2) == QByteArray::fromHex("59C0"));   // 20261110 ZJH 结束代码小端上线
    CHECK(g_board.nIoCalls == 0);      // 20261110 ZJH 没碰驱动

    // 20261110 ZJH 短得不像样的帧也一样拒，不越界读
    buf.clear();
    REQUIRE(t.writeAll(QByteArrayLiteral("\x50\x00"), 100, &strErr));
    REQUIRE(t.readAvailable(&buf, 100, &strErr));
    CHECK(proto.isRejectFrame(buf));
    CHECK(t.discardInput() == 0);

    CHECK(MdFuncTransport::devTypeOfMcCode(0xA8) == 13);    // D
    CHECK(MdFuncTransport::devTypeOfMcCode(0xAF) == 22);    // R
    CHECK(MdFuncTransport::devTypeOfMcCode(0x90) == 4);     // M
    CHECK(MdFuncTransport::devTypeOfMcCode(0xB0) == 220);   // ZR
    CHECK(MdFuncTransport::devTypeOfMcCode(0x9C) == 0);     // X：不认
    t.close();
}

TEST_CASE("MELSEC 板卡配置：melsecBoard 往返、协议只许 mc3e、越界装配期就拒、通道池建得出") {
    QString strErr;
    const QByteArray good = R"js({"channels":[{"name":"ccl1","kind":"master",
        "transport":{"type":"melsecBoard","channel":151,"network":1,"station":2},
        "protocol":{"type":"mc3e"},"addrPrefix":"D"}]})js";
    CommConfig cfg;
    REQUIRE_MESSAGE(CommConfig::fromJson(QJsonDocument::fromJson(good).object(), &cfg, &strErr), strErr.toStdString());
    REQUIRE(cfg.channels.size() == 1);
    CHECK(cfg.channels[0].strTransport == QStringLiteral("melsecBoard"));
    CHECK(cfg.channels[0].nBoardChannel == 151);
    CHECK(cfg.channels[0].nBoardStation == 2);
    const QJsonObject tr = cfg.toJson().value(QStringLiteral("channels")).toArray().at(0).toObject()
                               .value(QStringLiteral("transport")).toObject();
    CHECK(tr.value(QStringLiteral("type")).toString() == QStringLiteral("melsecBoard"));
    CHECK(tr.value(QStringLiteral("channel")).toInt() == 151);
    CHECK(tr.value(QStringLiteral("network")).toInt() == 1);
    CHECK(tr.value(QStringLiteral("station")).toInt() == 2);
    CHECK_FALSE(tr.contains(QStringLiteral("host")));   // 20261110 ZJH 板卡没有主机与端口

    // 20261110 ZJH 通道池建得出（这台机器没装驱动时首连失败进重连，不算建失败）
    CommPool pool;
    REQUIRE_MESSAGE(pool.build(cfg, &strErr), strErr.toStdString());
    pool.stopAll();

    const QByteArray wrongProto = R"js({"channels":[{"name":"c2","transport":{"type":"melsecBoard"},"protocol":{"type":"modbusTcp"}}]})js";
    CHECK_FALSE(CommConfig::fromJson(QJsonDocument::fromJson(wrongProto).object(), &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("c2")));
    CHECK(strErr.contains(QStringLiteral("mc3e")));
    const QByteArray badStation = R"js({"channels":[{"name":"c3","transport":{"type":"melsecBoard","station":300},"protocol":{"type":"mc3e"}}]})js";
    CHECK_FALSE(CommConfig::fromJson(QJsonDocument::fromJson(badStation).object(), &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("station")));
    const QByteArray slave = R"js({"channels":[{"name":"s","kind":"slave","transport":{"type":"melsecBoard"}}]})js";
    CHECK_FALSE(CommConfig::fromJson(QJsonDocument::fromJson(slave).object(), &cfg, &strErr));   // 20261110 ZJH 从站必须监听
}

TEST_CASE("MELSEC 板卡：驱动卡住时读在时限内报超时，卡完自动恢复；卡着时停线不被拖住") {
    resetBoard();
    MasterChannelOptions o;
    o.nRequestTimeoutMs = 300;         // 20261110 ZJH 一笔请求最多等 300 ms
    o.strAddrPrefix = QStringLiteral("D");
    o.nReconnectIntervalMs = 100;      // 20261110 ZJH 断链后每 100 ms 试一次重连
    auto pCh = std::make_unique<MasterChannel>(QStringLiteral("ccl_block"),
        std::make_unique<MdFuncTransport>(MdFuncTarget{151, 1, 1}, fakeApi()), std::make_unique<MitsubishiMc3e>(), o);
    QString strErr;
    REQUIRE(pCh->start(&strErr));
    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::None;

    // 20261110 ZJH ① 驱动这一笔卡 1200 ms：读必须在时限附近返回超时，而不是等驱动
    g_nBlockMs = 1200;
    QElapsedTimer t;
    t.start();
    CHECK_FALSE(pCh->readWords(0, 1, &out, &strErr, &eKind));
    CHECK(t.elapsed() < 900);          // 20261110 ZJH 时限 300 ms + 调用方多等的 250 ms，留余量；远小于 1200
    CHECK(kindName(eKind) == "Timeout");
    // 20261110 ZJH 卡着的时候重连一直失败（上一笔还没返回）；卡完之后自己连回来，照常读
    for (int i = 0; i < 80 && pCh->state() != LinkState::Connected; ++i) QThread::msleep(50);
    REQUIRE(pCh->state() == LinkState::Connected);
    CHECK(t.elapsed() >= 1100);        // 20261110 ZJH 确实是等驱动返回之后才连回来的，没有在它卡着时硬连
    REQUIRE_MESSAGE(pCh->readWords(0, 1, &out, &strErr), strErr.toStdString());

    // 20261110 ZJH ② 再卡 1500 ms，卡着的时候停线并销毁通道：不许被驱动拖住
    const int nCloseBefore = g_board.nCloseCalls;   // 20261110 ZJH 此前 mdClose 的次数
    g_nBlockMs = 1500;
    CHECK_FALSE(pCh->readWords(0, 1, &out, &strErr, &eKind));
    t.restart();
    pCh->stop();
    pCh.reset();                       // 20261110 ZJH 传输析构：工作线程还在驱动里，放手
    CHECK(t.elapsed() < 800);          // 20261110 ZJH 远小于还剩的一秒多
    // 20261110 ZJH 被放手的那一笔返回后自己把句柄关掉（使用者都走了）；等它做完再结束用例，免得它碰到下一个用例的假板卡
    for (int i = 0; i < 60 && g_board.nCloseCalls == nCloseBefore; ++i) QThread::msleep(50);
    CHECK(g_board.nCloseCalls == nCloseBefore + 1);
}

TEST_CASE("MELSEC 板卡：自己的站卡到超时后进冷却、连续卡住翻倍；被连带拖慢的不冷却；成功一笔即清零") {
    resetBoard();
    QString strErr;
    QByteArray buf;
    const QByteArray req = MitsubishiMc3e().encodeReadWords(QStringLiteral("D0"), 1);   // 20261110 ZJH 一笔合法的读请求
    MdFuncTarget target{151, 1, 5};
    target.nStallCooldownMs = 600;     // 20261110 ZJH 冷却基数调短到 600 ms
    MdFuncTransport t(target, fakeApi());
    REQUIRE(t.open(&strErr));
    // 20261110 ZJH 让这一笔卡 250 ms 后回链路类错（真驱动访问掉线的站约 5 s 后回 -6672）；读只等 100 ms
    const auto stall = [&](long nRc) {
        g_board.nNextRc = nRc;
        g_nBlockMs = 250;
        REQUIRE(t.writeAll(req, 100, &strErr));
        CHECK_FALSE(t.readAvailable(&buf, 100, &strErr));   // 20261110 ZJH 到点没返回
        t.close();                                          // 20261110 ZJH 通道此时会断链
        QThread::msleep(300);                               // 20261110 ZJH 等那一笔从驱动返回
    };
    QElapsedTimer timer;

    // 20261110 ZJH ① 自己的站掉线：卡完了也不许马上连，文案说冷却
    stall(-6672);
    timer.start();
    CHECK_FALSE(t.open(&strErr));
    CHECK(strErr.contains(QString::fromUtf8("冷却")));
    CHECK(g_board.nOpenCalls == 1);    // 20261110 ZJH 冷却中没碰驱动
    while (timer.elapsed() < 400) QThread::msleep(20);      // 20261110 ZJH 从超时算起约 700 ms，过了 600 ms 的冷却
    REQUIRE_MESSAGE(t.open(&strErr), strErr.toStdString());

    // 20261110 ZJH ② 紧接着又卡一次：冷却翻倍到 1200 ms，700 ms 时还连不上
    stall(-6672);
    timer.restart();
    while (timer.elapsed() < 400) QThread::msleep(20);      // 20261110 ZJH 从超时算起约 700 ms
    CHECK_FALSE(t.open(&strErr));
    while (timer.elapsed() < 1000) QThread::msleep(20);     // 20261110 ZJH 约 1300 ms：过了
    REQUIRE_MESSAGE(t.open(&strErr), strErr.toStdString());

    // 20261110 ZJH ③ 成功一笔：计数清零，下一次卡住又从 600 ms 起
    REQUIRE(t.writeAll(req, 500, &strErr));
    REQUIRE(t.readAvailable(&buf, 500, &strErr));
    stall(-6672);
    timer.restart();
    while (timer.elapsed() < 400) QThread::msleep(20);      // 20261110 ZJH 约 700 ms：基数冷却已过
    REQUIRE_MESSAGE(t.open(&strErr), strErr.toStdString());

    // 20261110 ZJH ④ 被连带拖慢：那一笔迟到但正常做完（返回 0）——不冷却，卡完马上能连
    stall(0);
    REQUIRE_MESSAGE(t.open(&strErr), strErr.toStdString());
    t.close();
}

TEST_CASE("MELSEC 板卡：共用句柄时，出错后没人成功过才真的重开；别的通道成功过就不动句柄") {
    resetBoard();
    QString strErr;
    QByteArray buf;
    const QByteArray req = MitsubishiMc3e().encodeReadWords(QStringLiteral("D0"), 1);   // 20261110 ZJH 一笔合法的读请求
    MdFuncTransport a(MdFuncTarget{151, 1, 9}, fakeApi());   // 20261110 ZJH 站号配错的那条
    MdFuncTransport b(MdFuncTarget{151, 1, 1}, fakeApi());   // 20261110 ZJH 正常的那条
    REQUIRE(a.open(&strErr));
    REQUIRE(b.open(&strErr));
    CHECK(g_board.nOpenCalls == 1);

    // 20261110 ZJH ① a 出链路类错，随后 b 成功过一笔：句柄是好的，a 重连不许动它
    g_board.nNextRc = -16;
    REQUIRE(a.writeAll(req, 500, &strErr));
    CHECK_FALSE(a.readAvailable(&buf, 500, &strErr));
    REQUIRE(b.writeAll(req, 500, &strErr));
    REQUIRE(b.readAvailable(&buf, 500, &strErr));
    a.close();
    REQUIRE(a.open(&strErr));
    CHECK(g_board.nOpenCalls == 1);    // 20261110 ZJH 没有重开
    CHECK(g_board.nCloseCalls == 0);

    // 20261110 ZJH ② a 再出错，之后谁都没成功过：重连时真的 mdClose / mdOpen 一遍，b 不用重连也照常能用
    g_board.nNextRc = -16;
    REQUIRE(a.writeAll(req, 500, &strErr));
    CHECK_FALSE(a.readAvailable(&buf, 500, &strErr));
    a.close();
    REQUIRE(a.open(&strErr));
    CHECK(g_board.nCloseCalls == 1);   // 20261110 ZJH 真关了一次
    CHECK(g_board.nOpenCalls == 2);    // 20261110 ZJH 真开了一次
    buf.clear();
    REQUIRE(b.writeAll(req, 500, &strErr));
    REQUIRE_MESSAGE(b.readAvailable(&buf, 500, &strErr), strErr.toStdString());   // 20261110 ZJH b 拿新句柄继续
    a.close();
    b.close();
    CHECK(g_board.nCloseCalls == 2);   // 20261110 ZJH 最后一个交还才关
}

TEST_CASE("MELSEC 板卡：M 的首编号不是 8 的倍数也能读写，写不碰相邻的位") {
    resetBoard();
    MasterChannelOptions o;
    o.nRequestTimeoutMs = 1000;
    o.strAddrPrefix = QStringLiteral("M");
    MasterChannel ch(QStringLiteral("ccl_m"), std::make_unique<MdFuncTransport>(MdFuncTarget{151, 1, 1}, fakeApi()),
                     std::make_unique<MitsubishiMc3e>(), o);
    QString strErr;
    REQUIRE(ch.start(&strErr));
    const auto setBit = [](long nNo, bool b) { g_bits[{1, 1, nNo}] = b; };   // 20261110 ZJH 直接改假板卡里的位
    const auto bit = [](long nNo) { return g_bits[{1, 1, nNo}]; };           // 20261110 ZJH 直接看假板卡里的位

    // 20261110 ZJH 读：M5 起两个字。第 k 位 = M(5 + k)
    const quint16 kW0 = 0xA5C3, kW1 = 0x0F1E;
    for (int k = 0; k < 16; ++k) { setBit(5 + k, ((kW0 >> k) & 1) != 0); setBit(21 + k, ((kW1 >> k) & 1) != 0); }
    QVector<quint16> out;
    REQUIRE_MESSAGE(ch.readWords(5, 2, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 2);
    CHECK(out[0] == kW0);
    CHECK(out[1] == kW1);
    CHECK(g_board.nLastDevNo == 0);    // 20261110 ZJH 向驱动要的是对齐位置 M0
    CHECK(g_board.nLastSize == 6);     // 20261110 ZJH 多读了一个字

    // 20261110 ZJH 对齐的 M8 走老路：一次成批读，不多读
    REQUIRE(ch.readWords(8, 1, &out, &strErr));
    CHECK(g_board.nLastDevNo == 8);
    CHECK(g_board.nLastSize == 2);

    // 20261110 ZJH 写：M101 起三个字。先把前后相邻的位全置 1，写完它们必须原样
    for (long n = 96; n < 101; ++n) setBit(n, true);          // 20261110 ZJH 前面 5 位
    for (long n = 149; n < 160; ++n) setBit(n, true);         // 20261110 ZJH 后面 11 位
    const QVector<quint16> vecWrite{0x8001, 0x5A5A, 0xFFFE};
    const int nIoBefore = g_board.nIoCalls;                   // 20261110 ZJH 写之前驱动调用的次数
    REQUIRE_MESSAGE(ch.writeWords(101, vecWrite, &strErr), strErr.toStdString());
    for (int w = 0; w < 3; ++w) {
        for (int k = 0; k < 16; ++k) {
            CAPTURE(w); CAPTURE(k);
            CHECK(bit(101 + w * 16 + k) == (((vecWrite[w] >> k) & 1) != 0));
        }
    }
    for (long n = 96; n < 101; ++n) CHECK(bit(n));            // 20261110 ZJH 前邻没被盖
    for (long n = 149; n < 160; ++n) CHECK(bit(n));           // 20261110 ZJH 后邻没被盖
    CHECK(g_board.nIoCalls - nIoBefore == 17);                // 20261110 ZJH 头 3 位 + 尾 13 位逐位，中间两个字一次成批
    REQUIRE(ch.readWords(101, 3, &out, &strErr));             // 20261110 ZJH 再经通道读回
    CHECK(out == vecWrite);
    ch.stop();
}

// 20261110 ZJH 实机：工控机 DESKTOP-CGNQ5A7 的 CC-Link IE 控制网板卡（通道 151）→ 网络 1 站 1 的 Q06UDVCPU。
// 只读：连读两次 SD412（每秒加 1 的计数器），隔 1.5 s 应当变大。写测试要用户给出可写地址后再加
TEST_SUITE("ccl_real" * doctest::skip()) {
TEST_CASE("真机：板卡通道 151 读网络 1 站 1 的 SD412 秒计数器在走") {
    MasterChannelOptions o;
    o.nRequestTimeoutMs = 2000;
    o.strAddrPrefix = QStringLiteral("D");
    MasterChannel ch(QStringLiteral("ccl_real"), std::make_unique<MdFuncTransport>(MdFuncTarget{151, 1, 1}),
                     std::make_unique<MitsubishiMc3e>(), o);
    QString strErr;
    REQUIRE_MESSAGE(ch.start(&strErr), strErr.toStdString());
    REQUIRE_MESSAGE(ch.state() == LinkState::Connected, "板卡没打开（看日志里的 mdOpen 返回码）");
    // 20261110 ZJH SD 不在 MitsubishiMc3e 的五种软元件里：先读 D0 证明链路通，再直接用传输读 SD412
    QVector<quint16> out;
    REQUIRE_MESSAGE(ch.readWords(0, 10, &out, &strErr), strErr.toStdString());
    CHECK(out.size() == 10);
    ch.stop();

    MdFuncTransport t(MdFuncTarget{151, 1, 1});
    REQUIRE_MESSAGE(t.open(&strErr), strErr.toStdString());
    const MdFuncApi* pApi = systemMdFuncApi(&strErr);
    REQUIRE(pApi);
    long nPath = 0;
    REQUIRE(pApi->mdOpen(151, -1, &nPath) == 0);   // 20261110 ZJH 同进程再开同一通道：驱动交回同一句柄
    quint16 n1 = 0, n2 = 0;
    long nSize = 2;
    REQUIRE(pApi->mdReceiveEx(nPath, 1, 1, 14, 412, &nSize, &n1) == 0);   // 20261110 ZJH 14 = DevSD
    QThread::msleep(1500);
    nSize = 2;
    REQUIRE(pApi->mdReceiveEx(nPath, 1, 1, 14, 412, &nSize, &n2) == 0);
    MESSAGE("SD412: " << n1 << " -> " << n2);
    CHECK(static_cast<quint16>(n2 - n1) >= 1);
    t.close();
}
}
