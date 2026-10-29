// 20260913 ZJH HC6-T3：主从消息集（架构文档 §8.5）。
//
// 真正有决策含量的是**握手**：版本怎么比、插件清单怎么比、口令算不算安全。
// 这几条定错了要到联机那天才暴露，所以这里逐条钉住：
//   ① 各消息 JSON 往返一致；
//   ② 握手三个版本**任一不同即拒**（架构文档 §8.4 的明文），且报文说清楚是哪一个不同；
//   ③ 口令不对即拒，且**报文与日志里绝不出现口令本身**；
//   ④ 推方案前比对插件清单，**缺算子就拒推**并点名缺哪个；
//   ⑤ 同协议版本下**多出来的 JSON 字段要被忽略而不是报错**（滚动升级的前提）；
//   ⑥ 坏 JSON / 缺字段 / 类型不对一律返回失败并给原因，绝不崩；
//   ⑦ ImageChunk 走**二进制**而不是 JSON——像素塞进 JSON 会膨胀三分之一还慢。
#include "LinkMessage.h"
#include <doctest/doctest.h>
#include <QVariant>
#include <QByteArray>
#include <QStringList>

using namespace quartz::link;

TEST_CASE("消息集 ①: 各消息 JSON 往返一致") {
    {
        HelloMsg m;
        m.nProtocolVersion = 1;
        m.strSoftwareVersion = QStringLiteral("0.9.3");
        m.strHalconVersion = QStringLiteral("26.5");
        m.strPassword = QStringLiteral("line-A-secret");
        HelloMsg got;
        QString strErr;
        REQUIRE_MESSAGE(HelloMsg::fromPayload(m.toPayload(), &got, &strErr), strErr.toStdString());
        CHECK(got.nProtocolVersion == 1);
        CHECK(got.strSoftwareVersion == QStringLiteral("0.9.3"));
        CHECK(got.strHalconVersion == QStringLiteral("26.5"));
        CHECK(got.strPassword == QStringLiteral("line-A-secret"));
    }
    {
        HelloAckMsg m;
        m.nProtocolVersion = 1;
        m.strSoftwareVersion = QStringLiteral("0.9.3");
        m.strHalconVersion = QStringLiteral("26.5");
        m.lstTools = {QStringLiteral("ImageSource"), QStringLiteral("Caliper"), QStringLiteral("Judge")};
        HelloAckMsg got;
        QString strErr;
        REQUIRE(HelloAckMsg::fromPayload(m.toPayload(), &got, &strErr));
        CHECK(got.lstTools.size() == 3);
        CHECK(got.lstTools.contains(QStringLiteral("Caliper")));
    }
    {
        TriggerMsg m;
        m.strStation = QStringLiteral("工位1");
        m.nPartNo = 1001;
        m.nMasterTsUs = 123456789;
        TriggerMsg got;
        QString strErr;
        REQUIRE(TriggerMsg::fromPayload(m.toPayload(), &got, &strErr));
        CHECK(got.strStation == QStringLiteral("工位1"));
        CHECK(got.nPartNo == 1001);
        CHECK(got.nMasterTsUs == 123456789);
    }
    {
        RunRecordMsg m;
        m.strStation = QStringLiteral("工位2");
        m.nPartNo = 1001;
        m.nRunSeq = 7;
        m.bOk = false;
        m.nTotalUs = 5432;
        m.nDoneTsUs = 999;
        RunRecordMsg got;
        QString strErr;
        REQUIRE(RunRecordMsg::fromPayload(m.toPayload(), &got, &strErr));
        CHECK(got.strStation == QStringLiteral("工位2"));
        CHECK(got.nPartNo == 1001);
        CHECK_FALSE(got.bOk);
        CHECK(got.nTotalUs == 5432);
    }
    {
        // 20260913 ZJH 四时间戳往返法（架构文档 §8.4）：t1 主发、t2 从收、t3 从回、t4 主收
        TimeSyncAckMsg m;
        m.nT1Us = 1000;
        m.nT2Us = 1500;
        m.nT3Us = 1600;
        TimeSyncAckMsg got;
        QString strErr;
        REQUIRE(TimeSyncAckMsg::fromPayload(m.toPayload(), &got, &strErr));
        CHECK(got.nT1Us == 1000);
        CHECK(got.nT2Us == 1500);
        CHECK(got.nT3Us == 1600);
    }
    {
        AckMsg m;
        m.nAckSeq = 33;
        m.bOk = false;
        m.strError = QStringLiteral("工位不存在：工位9");
        AckMsg got;
        QString strErr;
        REQUIRE(AckMsg::fromPayload(m.toPayload(), &got, &strErr));
        CHECK(got.nAckSeq == 33);
        CHECK_FALSE(got.bOk);
        CHECK(got.strError.contains(QStringLiteral("工位9")));
    }
}

TEST_CASE("消息集 ②: 握手三个版本任一不同即拒，且说清楚是哪一个") {
    // 20260913 ZJH 架构文档 §8.4 的明文：「握手交换协议版本、软件版本、HALCON 版本，
    // 任一不同拒绝并记日志」。严到这个程度是有道理的——主从两端跑同一份方案，
    // HALCON 版本不同意味着同一张图可能算出不同的数，那种「结果对不上」最难查
    HelloMsg local;
    local.nProtocolVersion = 1;
    local.strSoftwareVersion = QStringLiteral("0.9.3");
    local.strHalconVersion = QStringLiteral("26.5");
    local.strPassword = QStringLiteral("pw");

    HelloAckMsg remote;
    remote.nProtocolVersion = 1;
    remote.strSoftwareVersion = QStringLiteral("0.9.3");
    remote.strHalconVersion = QStringLiteral("26.5");

    QString strWhy;
    CHECK(handshakeCompatible(local, remote, &strWhy));
    CHECK(strWhy.isEmpty());

    // 协议版本不同
    remote.nProtocolVersion = 2;
    CHECK_FALSE(handshakeCompatible(local, remote, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("协议")));
    CHECK(strWhy.contains(QStringLiteral("2")));
    remote.nProtocolVersion = 1;

    // 软件版本不同
    remote.strSoftwareVersion = QStringLiteral("0.9.4");
    CHECK_FALSE(handshakeCompatible(local, remote, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("软件")));
    CHECK(strWhy.contains(QStringLiteral("0.9.4")));
    remote.strSoftwareVersion = QStringLiteral("0.9.3");

    // HALCON 版本不同
    remote.strHalconVersion = QStringLiteral("25.11");
    CHECK_FALSE(handshakeCompatible(local, remote, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("HALCON")));
    CHECK(strWhy.contains(QStringLiteral("25.11")));
}

TEST_CASE("消息集 ③: 口令不对即拒，且报文里绝不出现口令本身") {
    // 20260913 ZJH 口令**不是安全机制**（v1 明确不加密，明文过局域网），它是**配错机器的护栏**：
    // 防止把这台从机接到隔壁那条线的主机上。但即便如此，报文与日志里也绝不该带上它——
    // 日志会被拷来拷去、截图发群里，口令跟着走就成了真问题
    QString strWhy;
    CHECK(passwordAccepted(QStringLiteral("secret-A"), QStringLiteral("secret-A"), &strWhy));
    CHECK(strWhy.isEmpty());

    CHECK_FALSE(passwordAccepted(QStringLiteral("secret-A"), QStringLiteral("secret-B"), &strWhy));
    CHECK_FALSE(strWhy.isEmpty());
    // **报文里不许出现任何一方的口令**
    CHECK_FALSE(strWhy.contains(QStringLiteral("secret-A")));
    CHECK_FALSE(strWhy.contains(QStringLiteral("secret-B")));

    // 两端都没配口令 ⇒ 放行（单机/实验室场景不该被护栏挡住）
    CHECK(passwordAccepted(QString(), QString(), &strWhy));
    // 一端配了一端没配 ⇒ 拒（多半是漏配，正是护栏要挡的）
    CHECK_FALSE(passwordAccepted(QStringLiteral("secret-A"), QString(), &strWhy));
}

TEST_CASE("消息集 ④: 推方案前比对插件清单，缺算子就拒推并点名") {
    // 20260913 ZJH 架构文档 §8.4：「主机推方案前逐节点比对，缺算子即拒绝推送」。
    // 不比对的话，方案推过去、从机跑到那个节点才报错——那时产线已经在跑了
    const QStringList lstRemote = {QStringLiteral("ImageSource"), QStringLiteral("Caliper"), QStringLiteral("Judge")};

    QStringList lstMissing = missingTools({QStringLiteral("ImageSource"), QStringLiteral("Judge")}, lstRemote);
    CHECK(lstMissing.isEmpty());

    lstMissing = missingTools({QStringLiteral("ImageSource"), QStringLiteral("ShapeMatch"), QStringLiteral("Ocr")}, lstRemote);
    REQUIRE(lstMissing.size() == 2);
    CHECK(lstMissing.contains(QStringLiteral("ShapeMatch")));
    CHECK(lstMissing.contains(QStringLiteral("Ocr")));
    // 20260913 ZJH 结果**去重且有序**：同一个算子在流程里用了三次，报文不该说三遍
    lstMissing = missingTools({QStringLiteral("Ocr"), QStringLiteral("Ocr"), QStringLiteral("Ocr")}, lstRemote);
    CHECK(lstMissing.size() == 1);
}

TEST_CASE("消息集 ⑤: 同协议版本下多出来的字段被忽略而不是报错") {
    // 20260913 ZJH 滚动升级的前提：新版本给某条消息加了字段，老版本收到时必须照常工作。
    // 协议大版本不变时，**未知字段一律忽略**——报错的话，任何一次加字段都变成一次停线升级
    const QByteArray payload = QByteArrayLiteral(
        "{\"station\":\"工位1\",\"partNo\":77,\"masterTsUs\":5,\"futureField\":{\"a\":[1,2,3]},\"另一个\":\"值\"}");
    TriggerMsg got;
    QString strErr;
    REQUIRE_MESSAGE(TriggerMsg::fromPayload(payload, &got, &strErr), strErr.toStdString());
    CHECK(got.strStation == QStringLiteral("工位1"));
    CHECK(got.nPartNo == 77);
    CHECK(got.nMasterTsUs == 5);
}

TEST_CASE("消息集 ⑥: 坏 JSON / 缺字段 / 类型不对都给原因，绝不崩") {
    TriggerMsg got;
    QString strErr;

    CHECK_FALSE(TriggerMsg::fromPayload(QByteArrayLiteral("{不是合法 JSON"), &got, &strErr));
    CHECK_FALSE(strErr.isEmpty());

    CHECK_FALSE(TriggerMsg::fromPayload(QByteArrayLiteral("[1,2,3]"), &got, &strErr));   // 顶层不是对象
    CHECK_FALSE(strErr.isEmpty());

    CHECK_FALSE(TriggerMsg::fromPayload(QByteArray(), &got, &strErr));                   // 空载荷
    CHECK_FALSE(strErr.isEmpty());

    // 20260913 ZJH 缺**必填**字段要拒：工位名为空的触发消息没有意义，
    // 静默当成空字符串会让从机去触发一个不存在的工位
    CHECK_FALSE(TriggerMsg::fromPayload(QByteArrayLiteral("{\"partNo\":1}"), &got, &strErr));
    CHECK(strErr.contains(QStringLiteral("station")));

    // 类型不对也要拒，不要靠 Qt 的静默退化（toInt 对字符串返回 0）
    CHECK_FALSE(TriggerMsg::fromPayload(
        QByteArrayLiteral("{\"station\":\"A\",\"partNo\":\"不是数字\"}"), &got, &strErr));
    CHECK_FALSE(strErr.isEmpty());

    // pOut 为空也不能崩
    CHECK_FALSE(TriggerMsg::fromPayload(QByteArrayLiteral("{\"station\":\"A\"}"), nullptr, &strErr));
}

TEST_CASE("消息集 ⑦: ImageChunk 走二进制而不是 JSON") {
    // 20260913 ZJH 像素塞进 JSON 要先 base64——体积涨三分之一，编解码还慢。
    // 所以这一条消息的载荷是「定长头 + 裸字节」，与其余控制消息的 JSON 分开
    ImageChunkMsg m;
    m.strStation = QStringLiteral("工位1");
    m.nFrameId = 42;
    m.nChunkIndex = 2;
    m.nChunkCount = 5;
    QByteArray raw(1024, '\0');
    for (int i = 0; i < raw.size(); ++i) raw[i] = static_cast<char>(i & 0xFF);
    m.bytes = raw;

    const QByteArray payload = m.toPayload();
    // 20260913 ZJH 载荷里应当能**直接看到**原始字节（没有 base64 膨胀）
    CHECK(payload.size() < raw.size() + 128);
    CHECK(payload.contains(raw));

    ImageChunkMsg got;
    QString strErr;
    REQUIRE_MESSAGE(ImageChunkMsg::fromPayload(payload, &got, &strErr), strErr.toStdString());
    CHECK(got.strStation == QStringLiteral("工位1"));
    CHECK(got.nFrameId == 42);
    CHECK(got.nChunkIndex == 2);
    CHECK(got.nChunkCount == 5);
    CHECK(got.bytes == raw);

    // 截断的载荷要拒而不是读越界
    CHECK_FALSE(ImageChunkMsg::fromPayload(payload.left(payload.size() / 2), &got, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(ImageChunkMsg::fromPayload(QByteArray(), &got, &strErr));
}

// 20260913 ZJH HC6-T5 追加两组：参数值的 JSON 往返，与运行记录的 hasFrame 位。

TEST_CASE("消息 ⑩: 参数值 JSON 往返，类型不丢、转义不坏") {
    // 20260913 ZJH 改参是主 → 从最常走的一条。值的类型丢了的话，从机会把「阈值 12.5」
    // 当成字符串或截成 12——而那台机会照着跑，没有任何地方会报错
    QString strErr;
    const QVariant vecIn[] = {
        QVariant(12.5), QVariant(3), QVariant(-7), QVariant(true), QVariant(false),
        QVariant(QStringLiteral("普通字符串")),
        // 20260913 ZJH 这三个是手写转义表的经典翻车点，现场的参数值里都出现得了
        QVariant(QStringLiteral("带\"引号\"的")),
        QVariant(QStringLiteral("带\\反斜杠\\的")),
        QVariant(QStringLiteral("换行\n与制表\t")),
    };
    for (const QVariant& in : vecIn) {
        const QString strJson = encodeParamValue(in);
        CHECK_FALSE(strJson.isEmpty());
        QVariant out;
        REQUIRE_MESSAGE(decodeParamValue(strJson, &out, &strErr), strErr.toStdString());
        if (in.typeId() == QMetaType::QString) {
            CHECK(out.typeId() == QMetaType::QString);
            CHECK(out.toString() == in.toString());
        } else if (in.typeId() == QMetaType::Bool) {
            CHECK(out.typeId() == QMetaType::Bool);
            CHECK(out.toBool() == in.toBool());
        } else {
            CHECK(out.toDouble() == doctest::Approx(in.toDouble()));
        }
    }
    // 数字要在线上真的是**数字**，不是被引号包起来的字符串
    CHECK(encodeParamValue(QVariant(12.5)) == QStringLiteral("12.5"));
    CHECK(encodeParamValue(QVariant(true)) == QStringLiteral("true"));
    CHECK(encodeParamValue(QVariant(QStringLiteral("甲"))).startsWith(QLatin1Char('"')));

    // 坏输入一律给原因，不退化成缺省值
    QVariant out;
    CHECK_FALSE(decodeParamValue(QString(), &out, &strErr));
    CHECK_FALSE(decodeParamValue(QStringLiteral("{不是 JSON"), &out, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(decodeParamValue(QStringLiteral("1,2"), &out, &strErr));   // 两个值
    // 20260913 ZJH null 不是「没配」而是配错了：放过去的话算子会拿到那个类型的零值
    CHECK_FALSE(decodeParamValue(QStringLiteral("null"), &out, &strErr));
}

TEST_CASE("消息 ⑪: 运行记录带 hasFrame，缺字段时按「有帧」读") {
    // 20260913 ZJH 架构文档 §16-4：报文要让人一眼分得清「没检」与「检出不合格」。
    // 从机的软触发超时记录压根没拍到图，不带这一位的话它与一条真判了不合格的记录完全一样
    QString strErr;
    RunRecordMsg m;
    m.strStation = QStringLiteral("工位1");
    m.nPartNo = 42; m.nRunSeq = 7; m.bOk = false; m.nTotalUs = 900; m.nDoneTsUs = 123456;
    m.bHasFrame = false;                       // 超时记录
    RunRecordMsg got;
    REQUIRE_MESSAGE(RunRecordMsg::fromPayload(m.toPayload(), &got, &strErr), strErr.toStdString());
    CHECK_FALSE(got.bHasFrame);
    CHECK(got.nPartNo == 42u);

    m.bHasFrame = true;
    REQUIRE(RunRecordMsg::fromPayload(m.toPayload(), &got, &strErr));
    CHECK(got.bHasFrame);

    // 老版本发来的报文没有这个键：按「有帧」读（绝大多数是正常记录；判不判合格由 ok 说了算）
    got = RunRecordMsg{};
    const QByteArray old = QByteArrayLiteral(
        R"({"station":"工位1","partNo":42,"runSeq":7,"ok":true,"totalUs":900,"doneTsUs":123456})");
    REQUIRE_MESSAGE(RunRecordMsg::fromPayload(old, &got, &strErr), strErr.toStdString());
    CHECK(got.bHasFrame);
    CHECK(got.bOk);
}

// ======================= HC11：参数指纹 =======================

TEST_CASE("报文 ⑧: HelloAck 带每个算子的参数签名表，往返不丢；缺键就是空表") {
    // 20260914 ZJH 只比算子名字挡不住版本漂移（同名 Caliper 装着旧版插件握手照过），
    // 所以 HelloAck 连参数规格签名一起报。零个参数的算子也要占一格——「有这个算子但没参数」
    // 与「没这个算子」是两回事，主机据此分得出「从机没装」与「规格不同」
    HelloAckMsg m;
    m.nProtocolVersion = 1;
    m.strSoftwareVersion = QStringLiteral("0.9.3");
    m.strHalconVersion = QStringLiteral("26.5");
    m.lstTools = {QStringLiteral("Caliper"), QStringLiteral("Judge")};
    m.mapToolSpecs.insert(QStringLiteral("Caliper"), {{QStringLiteral("threshold"), QStringLiteral("Double|0|100")},
                                                      {QStringLiteral("mode"), QStringLiteral("Enum|~|~")}});
    m.mapToolSpecs.insert(QStringLiteral("Judge"), {});
    HelloAckMsg got;
    QString strErr;
    REQUIRE_MESSAGE(HelloAckMsg::fromPayload(m.toPayload(), &got, &strErr), strErr.toStdString());
    REQUIRE(got.mapToolSpecs.size() == 2);
    CHECK(got.mapToolSpecs.value(QStringLiteral("Caliper")).value(QStringLiteral("threshold")) == QStringLiteral("Double|0|100"));
    CHECK(got.mapToolSpecs.value(QStringLiteral("Caliper")).value(QStringLiteral("mode")) == QStringLiteral("Enum|~|~"));
    CHECK(got.mapToolSpecs.contains(QStringLiteral("Judge")));
    CHECK(got.mapToolSpecs.value(QStringLiteral("Judge")).isEmpty());

    // 老版本从机的 HelloAck 没有这个键 ⇒ 空表（主机对空表不判）
    HelloAckMsg old;
    old.nProtocolVersion = 1;
    old.strSoftwareVersion = QStringLiteral("0.9.3");
    old.strHalconVersion = QStringLiteral("26.5");
    REQUIRE(HelloAckMsg::fromPayload(old.toPayload(), &got, &strErr));
    CHECK(got.mapToolSpecs.isEmpty());

    // 形状错要报错，不静默当成空
    CHECK_FALSE(HelloAckMsg::fromPayload(QByteArrayLiteral(R"({"protocol":1,"software":"0.9.3","halcon":"26.5","toolSpecs":[1]})"), &got, &strErr));
    CHECK(strErr.contains(QStringLiteral("toolSpecs")));
}

// 20261018 ZJH Q13f-T1（设计 docs/superpowers/specs/2026-10-18-quartz-q13f-master-slave-design.md R3）：心跳的产线状态段
TEST_CASE("Q13f-T1 heartbeat line section: round trip, missing means unknown, wrong types are refused") {
    HeartbeatMsg hb;
    hb.nFrames = 3;
    hb.bHasLine = true;
    hb.nLineCode = 40;                    // 20261018 ZJH 就绪
    hb.nLineBits = 0x0001;                // 20261018 ZJH 就绪位
    HeartbeatMsg back;
    QString strErr;
    REQUIRE_MESSAGE(HeartbeatMsg::fromPayload(hb.toPayload(), &back, &strErr), strErr.toStdString());
    CHECK(back.bHasLine);
    CHECK(back.nLineCode == 40);
    CHECK(back.nLineBits == 0x0001);
    CHECK(back.strLineError.isEmpty());   // 20261018 ZJH 没出错：不写 error
    CHECK(back.nFrames == 3u);            // 20261018 ZJH 老字段照旧
    // 20261018 ZJH 出错态带原因
    hb.nLineCode = 4;
    hb.nLineBits = 0x0004;
    hb.strLineError = QStringLiteral("相机掉线");
    REQUIRE(HeartbeatMsg::fromPayload(hb.toPayload(), &back, &strErr));
    CHECK(back.nLineCode == 4);
    CHECK(back.strLineError == QStringLiteral("相机掉线"));
    // 20261018 ZJH 老版本从机不带 line 段：不知道
    HeartbeatMsg old;
    REQUIRE(HeartbeatMsg::fromPayload(old.toPayload(), &back, &strErr));
    CHECK_FALSE(back.bHasLine);
    CHECK_FALSE(old.toPayload().contains("\"line\""));   // 20261018 ZJH 没设过不写这一段
    // 20261018 ZJH 类型不对：拒并说出是哪个字段
    const auto bad = [&strErr](const char* szJson) {
        HeartbeatMsg m;
        return !HeartbeatMsg::fromPayload(QByteArray(szJson), &m, &strErr);
    };
    CHECK(bad(R"({"line": 3})"));
    CHECK(strErr.contains(QStringLiteral("应为对象")));   // 20261019 ZJH Q13f 评审 B 变异 #2：认准「不是对象」那一句（只认 "line" 时别的判断也兜得住）
    CHECK(bad(R"({"line": {"code": "x", "bits": 1}})"));
    CHECK(strErr.contains(QStringLiteral("line.code")));
    CHECK(bad(R"({"line": {"code": 40}})"));
    CHECK(bad(R"({"line": {"code": 40, "bits": 1, "error": 5}})"));
    CHECK(strErr.contains(QStringLiteral("line.error")));
    // 20261019 ZJH Q13f 评审 B-M8：code 不是 int 范围的整数、bits 不是 0–65535 的整数：拒（原来 toInt 静默回 0、bits 静默截断）
    CHECK(bad(R"({"line": {"code": 40.5, "bits": 1}})"));
    CHECK(strErr.contains(QStringLiteral("line.code")));
    CHECK(bad(R"({"line": {"code": 4294967296, "bits": 1}})"));
    CHECK(strErr.contains(QStringLiteral("line.code")));
    CHECK(bad(R"({"line": {"code": 40, "bits": 65536}})"));
    CHECK(strErr.contains(QStringLiteral("line.bits")));
    CHECK(bad(R"({"line": {"code": 40, "bits": -1}})"));
    CHECK(strErr.contains(QStringLiteral("line.bits")));
    CHECK(bad(R"({"line": {"code": 40, "bits": 2.5}})"));
    CHECK(strErr.contains(QStringLiteral("line.bits")));
    // 20261019 ZJH 边界照收：16 位全满、接管码
    hb.nLineCode = 264;
    hb.nLineBits = 0xFFFF;
    REQUIRE(HeartbeatMsg::fromPayload(hb.toPayload(), &back, &strErr));
    CHECK(back.nLineCode == 264);
    CHECK(back.nLineBits == 0xFFFF);
}

// 20261029 ZJH 审核 A3-7：线上来的整数字段原来直接 static_cast（超出目标类型是未定义行为，MSVC 上成 0x8000…；负的件号静默变 0）——
// 现在先判是不是范围内的整数（无符号 0–2^53 / 32 位的按 32 位；有符号的时间戳按 ±2^53），越界、不是整数按坏报文拒收并点名字段
TEST_CASE("audit A3-7 messages: integer fields out of range or not whole are refused and named; in-range edges are accepted") {
    QString strErr;
    // 20261029 ZJH 拒收的：返回假且原因里点名那个字段
    const auto refused = [&strErr](bool bOk, const char* szKey) {
        INFO(szKey << " -> " << strErr.toStdString());
        CHECK_FALSE(bOk);
        CHECK(strErr.contains(QLatin1String(szKey)));
    };
    TriggerMsg t;
    refused(TriggerMsg::fromPayload(QByteArray(R"({"station":"A","partNo":1e20})"), &t, &strErr), "partNo");
    refused(TriggerMsg::fromPayload(QByteArray(R"({"station":"A","partNo":-1})"), &t, &strErr), "partNo");
    refused(TriggerMsg::fromPayload(QByteArray(R"({"station":"A","partNo":2.5})"), &t, &strErr), "partNo");
    refused(TriggerMsg::fromPayload(QByteArray(R"({"station":"A","masterTsUs":1e19})"), &t, &strErr), "masterTsUs");
    RunRecordMsg r;
    refused(RunRecordMsg::fromPayload(QByteArray(R"({"station":"A","doneTsUs":1e30})"), &r, &strErr), "doneTsUs");
    refused(RunRecordMsg::fromPayload(QByteArray(R"({"station":"A","totalUs":-1e30})"), &r, &strErr), "totalUs");
    refused(RunRecordMsg::fromPayload(QByteArray(R"({"station":"A","runSeq":1e300})"), &r, &strErr), "runSeq");
    refused(RunRecordMsg::fromPayload(QByteArray(R"({"station":"A","flowVersion":4294967296})"), &r, &strErr), "flowVersion");
    PushFlowMsg pf;
    refused(PushFlowMsg::fromPayload(QByteArray(R"({"station":"A","flow":"{}","flowVersion":5e9})"), &pf, &strErr), "flowVersion");
    PartBaseMsg pb;
    refused(PartBaseMsg::fromPayload(QByteArray(R"({"station":"A","nextPartNo":1e19})"), &pb, &strErr), "nextPartNo");
    RequestImageMsg ri;
    refused(RequestImageMsg::fromPayload(QByteArray(R"({"station":"A","frameId":-3})"), &ri, &strErr), "frameId");
    refused(RequestImageMsg::fromPayload(QByteArray(R"({"station":"A","quality":1e12})"), &ri, &strErr), "quality");
    HeartbeatMsg hb;
    refused(HeartbeatMsg::fromPayload(QByteArray(R"({"flowVersion":1e10})"), &hb, &strErr), "flowVersion");
    refused(HeartbeatMsg::fromPayload(QByteArray(R"({"frames":1e300})"), &hb, &strErr), "frames");
    refused(HeartbeatMsg::fromPayload(QByteArray(R"({"lastPartNo":{"A":-1}})"), &hb, &strErr), "lastPartNo.A");
    refused(HeartbeatMsg::fromPayload(QByteArray(R"({"flowVersions":{"A":1e12}})"), &hb, &strErr), "flowVersions.A");
    TimeSyncMsg ts;
    refused(TimeSyncMsg::fromPayload(QByteArray(R"({"t1Us":1e19})"), &ts, &strErr), "t1Us");
    TimeSyncAckMsg ta;
    refused(TimeSyncAckMsg::fromPayload(QByteArray(R"({"t1Us":1,"t2Us":1e30,"t3Us":3})"), &ta, &strErr), "t2Us");
    AckMsg ack;
    refused(AckMsg::fromPayload(QByteArray(R"({"ackSeq":4294967296})"), &ack, &strErr), "ackSeq");
    refused(AckMsg::fromPayload(QByteArray(R"({"ackSeq":-1})"), &ack, &strErr), "ackSeq");
    HelloMsg h;
    refused(HelloMsg::fromPayload(QByteArray(R"({"protocol":1e30,"software":"x","halcon":"y"})"), &h, &strErr), "protocol");
    // 20261029 ZJH 边界照收：2^53 的件号、32 位满的应答序号、负的对时时刻（从机钟比主机慢时 t2 / t3 可以是负数）
    REQUIRE_MESSAGE(TriggerMsg::fromPayload(QByteArray(R"({"station":"A","partNo":9007199254740992})"), &t, &strErr), strErr.toStdString());
    CHECK(t.nPartNo == 9007199254740992ull);
    REQUIRE_MESSAGE(AckMsg::fromPayload(QByteArray(R"({"ackSeq":4294967295})"), &ack, &strErr), strErr.toStdString());
    CHECK(ack.nAckSeq == 4294967295u);
    REQUIRE_MESSAGE(TimeSyncAckMsg::fromPayload(QByteArray(R"({"t1Us":1000,"t2Us":-5000000,"t3Us":-4999000})"), &ta, &strErr), strErr.toStdString());
    CHECK(ta.nT2Us == -5000000);
    // 20261029 ZJH 缺键照旧取缺省（可选字段）
    REQUIRE_MESSAGE(RunRecordMsg::fromPayload(QByteArray(R"({"station":"A"})"), &r, &strErr), strErr.toStdString());
    CHECK(r.nDoneTsUs == 0);
    CHECK(r.nFlowVersion == 0u);
}
