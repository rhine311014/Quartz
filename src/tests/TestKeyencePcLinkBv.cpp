// 20261005 ZJH BetterVision 对位复刻 P1-2（A 阶段 第 1、2、6 条）：基恩士上位链路 BV 口径方言 KeyencePcLinkBv。
// 判据全部是**报文字面量逐字节比对**（期望值抄自 05 章 §2.3.1 与 §12 G1 的日志原文），不做自编自解的往返——
// 那种往返在「十进制 / 十六进制弄反」「地址没补零」时两头一起错照样过。
// 用例名以规格编号开头（S-FRM-01/02、05-AC-02、G1、G6）；端到端的几条接真 TCP 上的 FakePlc（PcLink 方言按 .H 后缀回十六进制）
#include <doctest/doctest.h>
#include "CommConfig.h"
#include "CommErrorKind.h"
#include "CommPool.h"
#include "FakePlc.h"
#include "MasterChannel.h"
#include "TcpClientTransport.h"
#include "协议/KeyencePcLink.h"
#include "协议/KeyencePcLinkBv.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <string>

using namespace quartz::comm;
using quartz::test::FakePlc;

namespace {

// 20261005 ZJH 分类名转 std::string：doctest 的 INFO / CHECK 遇到 const char* 会打成指针地址
std::string kindName(CommErrorKind eKind) { return commErrorKindName(eKind); }

// 20261005 ZJH 一个接到 FakePlc 的 BV 口径通道（地址前缀 DM，与 BV 现场的区序号 0 一致）
std::unique_ptr<MasterChannel> bvChannel(FakePlc& plc, KeyencePcLinkBvOptions opts = KeyencePcLinkBvOptions(), int nTimeoutMs = 800) {
    MasterChannelOptions o;                     // 通道选项
    o.nRequestTimeoutMs = nTimeoutMs;           // BV 寄存器事务的接收超时是 800 ms（05 §1.4）
    o.strAddrPrefix = QStringLiteral("DM");     // 数字地址 → DM 软元件
    return std::make_unique<MasterChannel>(
        QStringLiteral("bv"),
        std::make_unique<TcpClientTransport>(QStringLiteral("127.0.0.1"), plc.port(), 1000),
        std::make_unique<KeyencePcLinkBv>(opts), o);
}

}   // namespace

TEST_CASE("S-FRM-02 读帧：RDS DM{5 位地址}.H {4 位字数} + CR（G1 #1、#5）") {
    KeyencePcLinkBv p;   // 缺省：CR 结束符、上限 200、不开链路
    CHECK(p.name() == QStringLiteral("pcLinkBv"));
    // 20261005 ZJH G1 #1：轮询读 B=DM100 起 7 个双字（14 个字）
    CHECK(p.encodeReadWords(QStringLiteral("DM100"), 14) == QByteArrayLiteral("RDS DM00100.H 0014\r"));
    // 20261005 ZJH G1 #5：寄存器版 MNPS 读 B+14 起 3 个双字
    CHECK(p.encodeReadWords(QStringLiteral("DM114"), 6) == QByteArrayLiteral("RDS DM00114.H 0006\r"));
    // 20261005 ZJH 合帧读块 10 个双字（20 个字）
    CHECK(p.encodeReadWords(QStringLiteral("DM100"), 20) == QByteArrayLiteral("RDS DM00100.H 0020\r"));
}

TEST_CASE("S-FRM-02 写帧：WRS DM{地址}.H {字数} {4 位大写十六进制}…（G1 #3 / #7 / #8 / #9 / #12 / 结果块）") {
    KeyencePcLinkBv p;
    // 20261005 ZJH G1 #3：清 PLC 触发 B+0=0（1 个双字 = 2 个字）
    CHECK(p.encodeWriteWords(QStringLiteral("DM100"), {0, 0}) == QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r"));
    // 20261005 ZJH G1 #7：MMVA 第 0 点，B+64/66/68 = 0
    CHECK(p.encodeWriteWords(QStringLiteral("DM164"), {0, 0, 0, 0, 0, 0})
          == QByteArrayLiteral("WRS DM00164.H 0006 0000 0000 0000 0000 0000 0000\r"));
    // 20261005 ZJH G1 #8 / #9：B+52=3（MMVA 码）、B+50=1（视觉触发）
    CHECK(p.encodeWriteWords(QStringLiteral("DM152"), {3, 0}) == QByteArrayLiteral("WRS DM00152.H 0002 0003 0000\r"));
    CHECK(p.encodeWriteWords(QStringLiteral("DM150"), {1, 0}) == QByteArrayLiteral("WRS DM00150.H 0002 0001 0000\r"));
    // 20261005 ZJH G1 #12：X=5000（0x00001388）、Y=−5000（0xFFFFEC78）、D=0，低字在前、**大写**十六进制
    CHECK(p.encodeWriteWords(QStringLiteral("DM164"), {0x1388, 0x0000, 0xEC78, 0xFFFF, 0x0000, 0x0000})
          == QByteArrayLiteral("WRS DM00164.H 0006 1388 0000 EC78 FFFF 0000 0000\r"));
    // 20261005 ZJH G1 第 n 帧：结果块 B+52=[10, 0]（FCLB 码、R=0）
    CHECK(p.encodeWriteWords(QStringLiteral("DM152"), {0x000A, 0, 0, 0}) == QByteArrayLiteral("WRS DM00152.H 0004 000A 0000 0000 0000\r"));
    // 20261005 ZJH G5 示意：FACO 平台偏移 123 / −5000 / 1000（缺省指数 4/4/5）
    CHECK(p.encodeWriteWords(QStringLiteral("DM164"), {0x007B, 0x0000, 0xEC78, 0xFFFF, 0x03E8, 0x0000})
          == QByteArrayLiteral("WRS DM00164.H 0006 007B 0000 EC78 FFFF 03E8 0000\r"));
}

TEST_CASE("S-FRM-02 字数为 1 也用 RDS / WRS（不分流成 RD / WR，与现有 pcLink 方言不同）") {
    KeyencePcLinkBv p;
    CHECK(p.encodeReadWords(QStringLiteral("DM100"), 1) == QByteArrayLiteral("RDS DM00100.H 0001\r"));
    CHECK(p.encodeWriteWords(QStringLiteral("DM100"), {0}) == QByteArrayLiteral("WRS DM00100.H 0001 0000\r"));
    // 20261005 ZJH 对照：现有 pcLink 方言单字仍走 RD / WR，缺省行为一字未改
    KeyencePcLink old;
    CHECK(old.encodeReadWords(QStringLiteral("DM100"), 1) == QByteArrayLiteral("RD DM100\r"));
    CHECK(old.encodeWriteWords(QStringLiteral("DM100"), {123}) == QByteArrayLiteral("WR DM100 123\r"));
}

TEST_CASE("G6 反例：MMVA ±50000 必须是 6 个字的双字帧，不是 16 位三值") {
    KeyencePcLinkBv p;
    // 20261005 ZJH +50000 = 0x0000C350、−50000 = 0xFFFF3CB0，按「低字 高字」拆成 6 个字
    const QByteArray frame = p.encodeWriteWords(QStringLiteral("DM164"), {0xC350, 0x0000, 0x3CB0, 0xFFFF, 0x0000, 0x0000});
    CHECK(frame == QByteArrayLiteral("WRS DM00164.H 0006 C350 0000 3CB0 FFFF 0000 0000\r"));
    // 20261005 ZJH 老版错误帧（05 §12 G6）绝不能出现：3 个值、8 位十六进制
    CHECK_FALSE(frame.startsWith(QByteArrayLiteral("WRS DM00164.H 0003")));
    CHECK_FALSE(frame.contains(QByteArrayLiteral("FFFF3CB0")));
}

TEST_CASE("S-FRM-02 应答按 4 位十六进制解析（G1 #2；0010 是 16 不是 10）") {
    KeyencePcLinkBv p;
    QVector<quint16> out;   // 解出的字
    QString strErr;         // 失败原因
    // 20261005 ZJH G1 #2 原文：触发=1、指令=10（000A）、P1=1、P2=1，其余 0；BV 应答以 CR LF 收尾
    REQUIRE_MESSAGE(p.decodeReadWords(QByteArrayLiteral("0001 0000 000A 0000 0001 0000 0001 0000 0000 0000 0000 0000 0000 0000\r\n"),
                                      14, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 14);
    CHECK(out[0] == 1);
    CHECK(out[2] == 10);   // 000A：按十进制解会直接失败
    CHECK(out[4] == 1);
    CHECK(out[6] == 1);
    CHECK(out[13] == 0);

    // 20261005 ZJH 最阴险的一类：全是数字的十六进制字。0010 = 16、0100 = 256，按十进制解会静默读成 10、100
    out.clear();
    REQUIRE(p.decodeReadWords(QByteArrayLiteral("0010 0100\r"), 2, &out, &strErr));
    REQUIRE(out.size() == 2);
    CHECK(out[0] == 16);
    CHECK(out[1] == 256);

    // 20261005 ZJH G1 #12 的回读：EC78 FFFF（−5000 的低字、高字）；小写也收，值不变
    out.clear();
    REQUIRE(p.decodeReadWords(QByteArrayLiteral("1388 0000 ec78 FFFF\r\n"), 4, &out, &strErr));
    REQUIRE(out.size() == 4);
    CHECK(out[0] == 0x1388);
    CHECK(out[2] == 0xEC78);
    CHECK(out[3] == 0xFFFF);
}

TEST_CASE("S-FRM-02 应答格式不对要拒绝（十进制五位、非十六进制、点数不符、空）且归「格式错」不归「PLC 拒绝」") {
    KeyencePcLinkBv p;
    QVector<quint16> out;
    QString strErr;
    // 20261005 ZJH 误配成无后缀十进制口径时 PLC 回的是 5 位十进制：必须报错，不能将错就错
    CHECK_FALSE(p.decodeReadWords(QByteArrayLiteral("00123\r"), 1, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("00123")));
    CHECK_FALSE(p.decodeReadWords(QByteArrayLiteral("00G1\r"), 1, &out, &strErr));      // 非十六进制字符
    CHECK_FALSE(p.decodeReadWords(QByteArrayLiteral("0001\r"), 2, &out, &strErr));      // 点数少
    CHECK_FALSE(p.decodeReadWords(QByteArrayLiteral("0001 0002\r"), 1, &out, &strErr));  // 点数多
    CHECK_FALSE(p.decodeReadWords(QByteArrayLiteral("\r\n"), 1, &out, &strErr));        // 空
    CHECK(out.isEmpty());                                                                // 失败不留半截结果
    // 20261005 ZJH 这些都是格式问题，不是 PLC 拒绝（错误分类 Decode）
    CHECK_FALSE(p.isRejectFrame(QByteArrayLiteral("00123\r")));
    // 20261005 ZJH EC78 是合法的十六进制数据，不能被当成 E 码
    CHECK_FALSE(p.isRejectFrame(QByteArrayLiteral("EC78\r")));
}

TEST_CASE("S-FRM-02 写应答 OK 为成功；E 码判为 PLC 拒绝并带原码") {
    KeyencePcLinkBv p;
    QString strErr;
    CHECK(p.decodeWriteAck(QByteArrayLiteral("OK\r\n"), &strErr));   // G1：每帧写都有 OK 应答
    CHECK(p.decodeWriteAck(QByteArrayLiteral("OK\r"), &strErr));
    CHECK_FALSE(p.decodeWriteAck(QByteArrayLiteral("E4\r\n"), &strErr));
    CHECK(strErr.contains(QStringLiteral("E4")));                     // 文案带原始 E 码，现场靠它查手册
    CHECK(p.isRejectFrame(QByteArrayLiteral("E4\r\n")));
    CHECK_FALSE(p.decodeWriteAck(QByteArrayLiteral("NG\r"), &strErr));
    CHECK_FALSE(p.isRejectFrame(QByteArrayLiteral("NG\r")));          // 认不出的应答是格式错，不冒充 PLC 拒绝

    QVector<quint16> out;
    CHECK_FALSE(p.decodeReadWords(QByteArrayLiteral("E0\r\n"), 1, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("E0")));
    CHECK(p.isRejectFrame(QByteArrayLiteral("E0\r\n")));
}

TEST_CASE("S-FRM-02 结束符 CR / CRLF 可配：发送带配置的结束符，应答按它分帧") {
    const IProtocol::Pending pend{IProtocol::Pending::Kind::Read, 1};   // 分帧不看它，照传
    KeyencePcLinkBv pCr;   // CR 口径
    KeyencePcLinkBvOptions oCrLf;
    oCrLf.bCrLf = true;
    KeyencePcLinkBv pCrLf(oCrLf);   // CRLF 口径

    // 20261005 ZJH 发送：BV 配置 "CRLF" 时命令以 0D 0A 收尾
    CHECK(pCr.terminator() == QByteArrayLiteral("\r"));
    CHECK(pCrLf.terminator() == QByteArrayLiteral("\r\n"));
    CHECK(pCrLf.encodeReadWords(QStringLiteral("DM100"), 14) == QByteArrayLiteral("RDS DM00100.H 0014\r\n"));
    CHECK(pCrLf.encodeWriteWords(QStringLiteral("DM150"), {1, 0}) == QByteArrayLiteral("WRS DM00150.H 0002 0001 0000\r\n"));

    // 20261005 ZJH CRLF 口径：只有 CR 还不够一帧，见到 CR LF 才切；粘包只切第一帧
    CHECK(pCrLf.frameLength(QByteArrayLiteral("OK\r"), pend) == -1);
    CHECK(pCrLf.frameLength(QByteArrayLiteral("OK\r\n"), pend) == 4);
    CHECK(pCrLf.frameLength(QByteArrayLiteral("OK\r\nOK\r\n"), pend) == 4);
    CHECK(pCrLf.frameLength(QByteArray(), pend) == -1);

    // 20261005 ZJH CR 口径：见到 CR 就切；CR 后面的 LF 已经到了就一起切走（KV 应答实为 CR LF）
    CHECK(pCr.frameLength(QByteArrayLiteral("OK"), pend) == -1);
    CHECK(pCr.frameLength(QByteArrayLiteral("OK\r"), pend) == 3);
    CHECK(pCr.frameLength(QByteArrayLiteral("OK\r\n"), pend) == 4);
    CHECK(pCr.frameLength(QByteArrayLiteral("OK\r\nOK\r\n"), pend) == 4);
    // 20261005 ZJH 上一笔残留的 LF 落在开头也能切出一帧，且解码前 trimmed 容忍
    CHECK(pCr.frameLength(QByteArrayLiteral("\nOK\r"), pend) == 4);
    QString strErr;
    CHECK(pCr.decodeWriteAck(QByteArrayLiteral("\nOK\r"), &strErr));
}

TEST_CASE("S-FRM-02 区只认 DM / EM，地址补零到 5 位，认不出就编不出报文") {
    KeyencePcLinkBv p;
    CHECK(p.encodeReadWords(QStringLiteral("EM200"), 2) == QByteArrayLiteral("RDS EM00200.H 0002\r"));   // 区序号 1
    CHECK(p.encodeReadWords(QStringLiteral("100"), 2) == QByteArrayLiteral("RDS DM00100.H 0002\r"));     // 无前缀按 DM
    CHECK(p.encodeReadWords(QStringLiteral("dm5"), 2) == QByteArrayLiteral("RDS DM00005.H 0002\r"));     // 小写前缀归一
    CHECK(p.encodeReadWords(QStringLiteral("DM99999"), 1) == QByteArrayLiteral("RDS DM99999.H 0001\r"));  // 5 位上限
    CHECK(p.encodeReadWords(QStringLiteral("DM100000"), 1).isEmpty());   // 6 位：编不出 BV 帧
    CHECK(p.encodeReadWords(QStringLiteral("R100"), 1).isEmpty());       // 别的区：绝不按 DM 猜
    CHECK(p.encodeReadWords(QStringLiteral("ZF100"), 1).isEmpty());
    CHECK(p.encodeReadWords(QStringLiteral("DM100.H"), 1).isEmpty());    // 后缀由方言自己加，传进来的不认
    CHECK(p.encodeWriteWords(QStringLiteral("-1"), {1}).isEmpty());

    QString strZone;   // 区名
    int nNum = -1;     // 编号
    REQUIRE(KeyencePcLinkBv::parseDevice(QStringLiteral(" em 7 "), &strZone, &nNum));
    CHECK(strZone == QStringLiteral("EM"));
    CHECK(nNum == 7);
}

TEST_CASE("S-FRM-02 单帧上限可配（缺省 200 = BV 的 MaxRead/WriteRegAddrNum），钳到 1…1000") {
    KeyencePcLinkBv p;   // 缺省 200
    CHECK(p.maxWordsPerRequest() == 200);
    CHECK_FALSE(p.encodeReadWords(QStringLiteral("DM0"), 200).isEmpty());
    CHECK(p.encodeReadWords(QStringLiteral("DM0"), 201).isEmpty());
    CHECK(p.encodeReadWords(QStringLiteral("DM0"), 0).isEmpty());
    CHECK(p.encodeWriteWords(QStringLiteral("DM0"), QVector<quint16>(201, 0)).isEmpty());
    CHECK(p.encodeWriteWords(QStringLiteral("DM0"), {}).isEmpty());

    KeyencePcLinkBvOptions o;
    o.nMaxWordsPerRequest = 50;
    CHECK(KeyencePcLinkBv(o).maxWordsPerRequest() == 50);
    CHECK(KeyencePcLinkBv(o).encodeReadWords(QStringLiteral("DM0"), 51).isEmpty());
    o.nMaxWordsPerRequest = 0;   // 钳到 1
    CHECK(KeyencePcLinkBv(o).maxWordsPerRequest() == 1);
    o.nMaxWordsPerRequest = 5000;   // 钳到 KV 硬上限 1000
    CHECK(KeyencePcLinkBv(o).maxWordsPerRequest() == 1000);
}

TEST_CASE("S-FRM-02 串口 62 开链路：只有开关打开且应答恰为 E1 时给出 CR + 结束符") {
    KeyencePcLinkBvOptions o;
    o.bOpenLinkOnE1 = true;
    KeyencePcLinkBv p62(o);   // 串口 62
    CHECK(p62.linkOpenRequest(QByteArrayLiteral("E1\r\n")) == QByteArrayLiteral("CR\r"));
    CHECK(p62.linkOpenRequest(QByteArrayLiteral("E0\r\n")).isEmpty());   // 别的 E 码开链路解决不了
    CHECK(p62.linkOpenRequest(QByteArrayLiteral("E10\r\n")).isEmpty());  // BV 是整串比较 == "E1"
    o.bCrLf = true;
    CHECK(KeyencePcLinkBv(o).linkOpenRequest(QByteArrayLiteral("E1\r\n")) == QByteArrayLiteral("CR\r\n"));
    // 20261005 ZJH 网口 65（开关关）与其余协议一律不补
    CHECK(KeyencePcLinkBv().linkOpenRequest(QByteArrayLiteral("E1\r\n")).isEmpty());
    CHECK(KeyencePcLink().linkOpenRequest(QByteArrayLiteral("E1\r")).isEmpty());
}

TEST_CASE("05-AC-02 G1 帧序列：真通道发出的每一帧与日志逐字节一致，应答按十六进制解回") {
    FakePlc plc(FakePlc::Dialect::PcLink, 1024);   // PcLink 方言：收到 .H 后缀回 4 位十六进制
    plc.setPcLinkTerminator(QByteArrayLiteral("\r\n"));   // BV 现场应答以 CR LF 收尾
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    // 20261005 ZJH G1 #2 的 PLC 侧：触发=1、指令=10、P1=1、P2=1（低字在前的 14 个字）
    plc.poke(100, {1, 0, 10, 0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0});
    auto pCh = bvChannel(plc);
    REQUIRE_MESSAGE(pCh->start(&strErr), strErr.toStdString());

    QVector<quint16> out;   // 读块
    CommErrorKind eKind = CommErrorKind::Timeout;   // 先填个非 None 的值，确认成功时被改回 None
    REQUIRE_MESSAGE(pCh->readWords(100, 14, &out, &strErr, &eKind), strErr.toStdString());   // #1
    CHECK(kindName(eKind) == "None");
    REQUIRE(out.size() == 14);
    CHECK(out[2] == 10);                                                   // FCLB
    REQUIRE(pCh->writeWords(100, {0, 0}, &strErr));                         // #3 清触发
    QVector<quint16> axis;
    REQUIRE(pCh->readWords(114, 6, &axis, &strErr));                        // #5 读当前轴位
    REQUIRE(pCh->writeWords(164, {0, 0, 0, 0, 0, 0}, &strErr));             // #7 MMVA 第 0 点
    REQUIRE(pCh->writeWords(152, {3, 0}, &strErr));                         // #8
    REQUIRE(pCh->writeWords(150, {1, 0}, &strErr));                         // #9
    REQUIRE(pCh->writeWords(164, {0x1388, 0, 0xEC78, 0xFFFF, 0, 0}, &strErr));   // #12

    const QList<QByteArray> req = plc.requestLog();    // 夹具收到的请求原文
    const QList<QByteArray> resp = plc.responseLog();  // 夹具发出的应答原文
    const QList<QByteArray> expectReq = {
        QByteArrayLiteral("RDS DM00100.H 0014\r"),
        QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r"),
        QByteArrayLiteral("RDS DM00114.H 0006\r"),
        QByteArrayLiteral("WRS DM00164.H 0006 0000 0000 0000 0000 0000 0000\r"),
        QByteArrayLiteral("WRS DM00152.H 0002 0003 0000\r"),
        QByteArrayLiteral("WRS DM00150.H 0002 0001 0000\r"),
        QByteArrayLiteral("WRS DM00164.H 0006 1388 0000 EC78 FFFF 0000 0000\r"),
    };
    REQUIRE(req.size() == expectReq.size());
    for (int i = 0; i < expectReq.size(); ++i) {
        INFO("第 ", i + 1, " 帧：实发 ", FakePlc::printable(req[i]).toStdString());
        CHECK(req[i] == expectReq[i]);
    }
    REQUIRE(resp.size() == expectReq.size());
    // 20261005 ZJH G1 #2 应答原文（夹具按 .H 口径回的，与日志一字不差）
    CHECK(resp[0] == QByteArrayLiteral("0001 0000 000A 0000 0001 0000 0001 0000 0000 0000 0000 0000 0000 0000\r\n"));
    CHECK(resp[1] == QByteArrayLiteral("OK\r\n"));
    // 20261005 ZJH 写进去的值落到了 PLC 那一侧（不是回声）：B+64 = 0x1388, 0, 0xEC78, 0xFFFF
    const QVector<quint16> inner = plc.peek(164, 4);
    REQUIRE(inner.size() == 4);
    CHECK(inner[0] == 0x1388);
    CHECK(inner[2] == 0xEC78);
    CHECK(inner[3] == 0xFFFF);
    pCh->stop();
    plc.stop();
}

TEST_CASE("S-FRM-02 串口 62 开链路端到端：E1 → 发 CR → 收 CC，本笔作废（PlcNak）、下一笔正常") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    plc.setPcLinkTerminator(QByteArrayLiteral("\r\n"));
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.poke(100, {0x1234});
    plc.setLinkClosed(true);   // PLC 重启后链路未开
    KeyencePcLinkBvOptions o;
    o.bOpenLinkOnE1 = true;    // 协议号 62
    auto pCh = bvChannel(plc, o);
    REQUIRE(pCh->start(&strErr));

    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr, &eKind));   // 本轮作废
    CHECK(kindName(eKind) == "PlcNak");
    CHECK(strErr.contains(QStringLiteral("E1")));
    const QList<QByteArray> req = plc.requestLog();
    REQUIRE(req.size() == 2);
    CHECK(req[0] == QByteArrayLiteral("RDS DM00100.H 0001\r"));
    CHECK(req[1] == QByteArrayLiteral("CR\r"));                    // 开链路
    const QList<QByteArray> resp = plc.responseLog();
    REQUIRE(resp.size() == 2);
    CHECK(resp[0] == QByteArrayLiteral("E1\r\n"));
    CHECK(resp[1] == QByteArrayLiteral("CC\r\n"));

    // 20261005 ZJH 下一轮照常读到
    out.clear();
    REQUIRE_MESSAGE(pCh->readWords(100, 1, &out, &strErr, &eKind), strErr.toStdString());
    CHECK(kindName(eKind) == "None");
    REQUIRE(out.size() == 1);
    CHECK(out[0] == 0x1234);
    CHECK(pCh->state() == LinkState::Connected);   // 开链路是 PLC 拒绝的善后，不断连
    pCh->stop();
    plc.stop();
}

TEST_CASE("S-FRM-02 网口 65 不开链路：E1 只按 PLC 拒绝失败，不补发 CR") {
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.setLinkClosed(true);
    auto pCh = bvChannel(plc);   // 开关缺省关
    REQUIRE(pCh->start(&strErr));
    QVector<quint16> out;
    CommErrorKind eKind = CommErrorKind::None;
    CHECK_FALSE(pCh->readWords(100, 1, &out, &strErr, &eKind));
    CHECK(kindName(eKind) == "PlcNak");
    CHECK(plc.requestLog().size() == 1);   // 只有那一笔读
    pCh->stop();
    plc.stop();
}

TEST_CASE("S-FRM-01 配置：protocol.type = pcLinkBv 往返，makeProtocol 造出 BV 方言；坏结束符装配期就拒") {
    const QByteArray json = R"js({"channels":[{"name":"bv_ws0","kind":"master",
        "transport":{"type":"serial","port":"COM3","baudRate":115200},
        "protocol":{"type":"pcLinkBv","terminator":"crlf","maxWords":120,"openLinkOnE1":true},
        "requestTimeoutMs":800,"addrPrefix":"DM","reconnectIntervalMs":1500,"keepLinkOnTimeout":true}]})js";
    CommConfig cfg;
    QString strErr;
    REQUIRE_MESSAGE(CommConfig::fromJson(QJsonDocument::fromJson(json).object(), &cfg, &strErr), strErr.toStdString());
    REQUIRE(cfg.channels.size() == 1);
    const ChannelConfig& c = cfg.channels[0];
    CHECK(c.strProtocol == QStringLiteral("pcLinkBv"));
    CHECK(c.pcLinkBv.bCrLf);                       // 大小写不论
    CHECK(c.pcLinkBv.nMaxWordsPerRequest == 120);
    CHECK(c.pcLinkBv.bOpenLinkOnE1);
    CHECK(c.nReconnectIntervalMs == 1500);
    CHECK(c.bKeepLinkOnTimeout);                   // 20261005 ZJH 评审 R1/R2：超时不断链
    CHECK(c.extra.isEmpty());                      // 新键都是显式字段，不落进 extra

    // 20261005 ZJH 通道池与试跑校验件共用的工厂造得出来，选项带进去了
    const std::unique_ptr<IProtocol> pProto = makeProtocol(c);
    REQUIRE(pProto);
    CHECK(pProto->name() == QStringLiteral("pcLinkBv"));
    CHECK(pProto->maxWordsPerRequest() == 120);
    CHECK(pProto->encodeReadWords(QStringLiteral("DM100"), 1) == QByteArrayLiteral("RDS DM00100.H 0001\r\n"));

    // 20261005 ZJH 往返：toJson 写出的再读回来，字段一个不丢（protocol 子对象的未知键会丢，所以必须是显式字段）
    const QJsonObject back = cfg.toJson();
    const QJsonObject pr = back.value(QStringLiteral("channels")).toArray().at(0).toObject().value(QStringLiteral("protocol")).toObject();
    CHECK(pr.value(QStringLiteral("terminator")).toString() == QStringLiteral("CRLF"));
    CHECK(pr.value(QStringLiteral("maxWords")).toInt() == 120);
    CHECK(pr.value(QStringLiteral("openLinkOnE1")).toBool());
    CommConfig cfg2;
    REQUIRE(CommConfig::fromJson(back, &cfg2, &strErr));
    REQUIRE(cfg2.channels.size() == 1);
    CHECK(cfg2.channels[0].pcLinkBv.bCrLf);
    CHECK(cfg2.channels[0].pcLinkBv.nMaxWordsPerRequest == 120);
    CHECK(cfg2.channels[0].pcLinkBv.bOpenLinkOnE1);
    CHECK(cfg2.channels[0].nReconnectIntervalMs == 1500);
    CHECK(cfg2.channels[0].bKeepLinkOnTimeout);

    // 20261005 ZJH 坏结束符：装配期就拒，文案带通道名与出错的键
    const QByteArray bad = R"js({"channels":[{"name":"x","transport":{"type":"tcpClient","host":"127.0.0.1","port":8501},
        "protocol":{"type":"pcLinkBv","terminator":"LF"}}]})js";
    CHECK_FALSE(CommConfig::fromJson(QJsonDocument::fromJson(bad).object(), &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("x")));
    CHECK(strErr.contains(QStringLiteral("terminator")));

    // 20261005 ZJH 缺省值：不写三个键 = CR、200、不开链路；上限超 1000 钳到 1000；重连间隔不配不写出
    const QByteArray dflt = R"js({"channels":[{"name":"y","transport":{"type":"tcpClient","host":"127.0.0.1","port":8501},
        "protocol":{"type":"pcLinkBv","maxWords":5000}}]})js";
    REQUIRE(CommConfig::fromJson(QJsonDocument::fromJson(dflt).object(), &cfg, &strErr));
    REQUIRE(cfg.channels.size() == 1);
    CHECK_FALSE(cfg.channels[0].pcLinkBv.bCrLf);
    CHECK(cfg.channels[0].pcLinkBv.nMaxWordsPerRequest == 1000);
    CHECK_FALSE(cfg.channels[0].pcLinkBv.bOpenLinkOnE1);
    CHECK(cfg.channels[0].nReconnectIntervalMs == 0);
    CHECK_FALSE(cfg.toJson().value(QStringLiteral("channels")).toArray().at(0).toObject().contains(QStringLiteral("reconnectIntervalMs")));
    CHECK_FALSE(cfg.channels[0].bKeepLinkOnTimeout);   // 20261005 ZJH 缺省 = 原行为（超时即断链）
    CHECK_FALSE(cfg.toJson().value(QStringLiteral("channels")).toArray().at(0).toObject().contains(QStringLiteral("keepLinkOnTimeout")));
}

TEST_CASE("S-FRM-02 评审 R7：读 1 个字的应答正文恰好是 4 位十六进制，E890 / E123 是数据不是 E 码；只有「E + 一位数字」才是 PLC 拒绝") {
    KeyencePcLinkBv p;
    QVector<quint16> out;
    QString strErr;
    // 20261005 ZJH −6000 = 0xE890：后三位全是十进制数字，原判据会误判成错误行
    REQUIRE_MESSAGE(p.decodeReadWords(QByteArrayLiteral("E890\r\n"), 1, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 1);
    CHECK(out[0] == 0xE890);
    CHECK_FALSE(p.isRejectFrame(QByteArrayLiteral("E890\r\n")));
    REQUIRE(p.decodeReadWords(QByteArrayLiteral("E123\r"), 1, &out, &strErr));
    REQUIRE(out.size() == 1);
    CHECK(out[0] == 0xE123);
    CHECK_FALSE(p.isRejectFrame(QByteArrayLiteral("E100\r\n")));
    // 20261005 ZJH 真正的 E 码照旧判 PLC 拒绝（KV 上位链路只有 E0/E1/E2/E4/E5/E6）
    for (const char* psz : {"E0\r\n", "E1\r\n", "E4\r", "E6\r\n"}) {
        INFO(std::string(psz));
        CHECK(p.isRejectFrame(QByteArray(psz)));
        CHECK_FALSE(p.decodeReadWords(QByteArray(psz), 1, &out, &strErr));
    }
    // 20261005 ZJH 三位的 E12 既不是 E 码也不是 4 位十六进制字：格式错（Decode），不冒充 PLC 拒绝
    CHECK_FALSE(p.decodeReadWords(QByteArrayLiteral("E12\r\n"), 1, &out, &strErr));
    CHECK_FALSE(p.isRejectFrame(QByteArrayLiteral("E12\r\n")));

    // 20261005 ZJH 端到端：PLC 那个字的值是 0xE890，经真通道读回来是成功、分类 None
    FakePlc plc(FakePlc::Dialect::PcLink);
    REQUIRE(plc.listen(&strErr));
    plc.poke(100, {0xE890});
    auto pCh = bvChannel(plc);
    REQUIRE(pCh->start(&strErr));
    CommErrorKind eKind = CommErrorKind::PlcNak;
    out.clear();
    REQUIRE_MESSAGE(pCh->readWords(100, 1, &out, &strErr, &eKind), strErr.toStdString());
    CHECK(kindName(eKind) == "None");
    REQUIRE(out.size() == 1);
    CHECK(out[0] == 0xE890);
    CHECK(plc.requestLog().value(0) == QByteArrayLiteral("RDS DM00100.H 0001\r"));
    pCh->stop();
    plc.stop();
}
