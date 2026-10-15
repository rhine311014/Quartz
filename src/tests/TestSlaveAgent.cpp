// 20260913 ZJH HC6-T6：从机代理（架构文档 §8.3）。从机那端的总机——收命令、派给本机工位、
// 送回结果、断网时缓着重连后补发。
//
// 十组判据，压舱的是失联缓冲那三条（⑥⑦⑧）：它们决定「网断过一段之后，主机手里的数据
// 到底是全的还是有洞的，以及主机**知不知道**有洞」。追溯时「这一段没有数据」是可接受的
// 结论，「这一段的数据是全的」而其实不全则是事故。
//
//   ① 三条命令派到对的工位，参数值的类型不丢；
//   ② 本机没有那个工位时**明确拒绝并点名**，不静默丢；
//   ③ 每条命令都回 Ack 且 seq 对得上（主机唯一能知道「做成了没有」的途径）；
//   ④ 不认识的控制动作原样说出名字被拒；没接控制回调时也说清楚；
//   ⑤ 在线时结果直接上送，像素不上线而 bHasFrame 照实；
//   ⑥ 断网时缓着，重连后**按原顺序**补发；
//   ⑦ 补发每拍有上限，不会把重连那一拍变成长阻塞；
//   ⑧ 缓冲满丢最旧，且丢了多少**随心跳上报**；
//   ⑨ 取图按片发，片序/片数/字节都对，拼回来与原图一致；没接取图回调时明确拒绝；
//   ⑩ 时间同步把 t1 原样回带（主机靠它对上号），t2/t3 分开取。
#include <doctest/doctest.h>
#include "FakeLinkTransport.h"
#include "LinkConfig.h"   // 20260914 ZJH HC10：flowFingerprint
#include "SlaveAgent.h"
#include <QVariant>
#include <vector>

using namespace quartz::link;
using namespace quartz::link::test;
using namespace quartz::vision;

namespace {

// 20260913 ZJH 工位替身：只记下「被要求做了什么」。用真 StationRunner 的话，判据会被
// 相机、流程、线程时序搅浑，而这一轮要钉的是**派发与应答**，不是工位怎么跑
struct FakeExecutor : public IStationExecutor {
    QString strName;
    bool    bReady = true;
    bool    bFailNext = false;      // 注入「工位拒绝」
    QByteArray lastFlow;
    quint32 nLastFlowVer = 0;
    QString lastNode, lastKey;
    QVariant lastValue;
    quint64 nLastPartNo = 0;
    qint64  nLastMasterTsUs = 0;
    int     nPush = 0, nParam = 0, nTrigger = 0;

    explicit FakeExecutor(const QString& s) : strName(s) {}
    QString station() const override { return strName; }
    bool isReady() const override { return bReady; }
    bool pushFlow(const QByteArray& j, quint32 v, QString* pErr) override {
        ++nPush; lastFlow = j; nLastFlowVer = v;
        if (bFailNext) { if (pErr) *pErr = QStringLiteral("工位拒收"); return false; }
        return true;
    }
    bool setParam(const QString& n, const QString& k, const QVariant& v, QString* pErr) override {
        ++nParam; lastNode = n; lastKey = k; lastValue = v;
        if (bFailNext) { if (pErr) *pErr = QStringLiteral("参数越界"); return false; }
        return true;
    }
    bool trigger(quint64 nPartNo, qint64 nTsUs, QString* pErr) override {
        ++nTrigger; nLastPartNo = nPartNo; nLastMasterTsUs = nTsUs;
        if (bFailNext) { if (pErr) *pErr = QStringLiteral("工位没运行"); return false; }
        return true;
    }
    void setRecordSink(RecordPublisher) override {}
};

// 20260913 ZJH 一对握好手的会话 + 挂在从机那端的代理。主机那端只收帧、不做解释
struct Rig {
    FakeWire wire;
    std::unique_ptr<LinkSession> pMaster, pSlave;
    std::unique_ptr<SlaveAgent>  pAgent;
    std::vector<LinkFrame> vecMasterGot;

    explicit Rig(const SlaveAgent::Config& cfg = SlaveAgent::Config{}) {
        pMaster = std::make_unique<LinkSession>(masterCfg(), std::make_unique<FakeTransport>(&wire, true));
        pSlave  = std::make_unique<LinkSession>(slaveCfg(),  std::make_unique<FakeTransport>(&wire, false));
        pAgent  = std::make_unique<SlaveAgent>(cfg, *pSlave);
        pMaster->setFrameSink([this](const LinkFrame& f) { vecMasterGot.push_back(f); });
        pSlave->setFrameSink([this](const LinkFrame& f) { pAgent->dispatch(f); });
        // 20260914 ZJH HC7：心跳载荷由**拥有者**接上去。代理现在只认 ILinkSender，
        // 碰不到会话那些只属于链路线程的 setter——生产上这一句在组合根里
        pSlave->setHeartbeatPayload([this] { return pAgent->heartbeatPayload(); });
    }
    void handshake() {
        REQUIRE(pSlave->start(0, nullptr));
        REQUIRE(pMaster->start(0, nullptr));
        pump(pMaster.get(), pSlave.get(), 0);
        REQUIRE(pMaster->state() == SessionState::Online);
        REQUIRE(pSlave->state() == SessionState::Online);
    }
    // 20260913 ZJH 主机发一条命令，推到从机、让从机处理、再把应答推回来。返回命令帧的 seq
    void masterSend(LinkMsgType type, const QByteArray& payload, qint64 nNowUs = 0) {
        QString strErr;
        REQUIRE_MESSAGE(pMaster->send(type, payload, &strErr), strErr.toStdString());
        pump(pMaster.get(), pSlave.get(), nNowUs);
    }
    void flush(qint64 nNowUs = 0) { pump(pMaster.get(), pSlave.get(), nNowUs); }

    // 20260913 ZJH 断网要**两端一起断**，且把线上在飞的字节丢掉——真 TCP 断开就是这样。
    // 只断从机那一侧的话，主机（是它主动连的）不会察觉，重连后会一直等一条永远不来的 Hello，
    // 而那是替身与真链路的差异造成的假象，不该拿它当判据
    void drop() {
        pMaster->stop();
        pSlave->stop();
        wire.toA.clear();
        wire.toB.clear();
    }
    void reconnect() {
        REQUIRE(pSlave->start(0, nullptr));
        REQUIRE(pMaster->start(0, nullptr));
        flush();
        REQUIRE(pSlave->state() == SessionState::Online);
    }

    std::vector<AckMsg> acks() const {
        std::vector<AckMsg> v;
        for (const LinkFrame& f : vecMasterGot) {
            if (f.type != LinkMsgType::Ack) continue;
            AckMsg a; QString e;
            if (AckMsg::fromPayload(f.payload, &a, &e)) v.push_back(a);
        }
        return v;
    }
    std::vector<RunRecordMsg> records() const {
        std::vector<RunRecordMsg> v;
        for (const LinkFrame& f : vecMasterGot) {
            if (f.type != LinkMsgType::RunRecord) continue;
            RunRecordMsg m; QString e;
            if (RunRecordMsg::fromPayload(f.payload, &m, &e)) v.push_back(m);
        }
        return v;
    }
};

RunRecord makeRecord(const QString& strStation, quint64 nPartNo, bool bOk, bool bHasFrame = true) {
    RunRecord r;
    r.strStation = strStation;
    r.nPartNo = nPartNo;
    r.nRunSeq = nPartNo;
    r.bOk = bOk;
    r.bHasFrame = bHasFrame;
    r.report.nTotalUs = 1000;
    r.nDoneTsUs = 5'000'000;
    return r;
}

}

TEST_CASE("从机 ①: 三条命令派到对的工位，参数值类型不丢") {
    Rig rig;
    FakeExecutor ex(QStringLiteral("工位S1"));
    rig.pAgent->addStation(QStringLiteral("工位S1"), &ex);
    rig.handshake();

    PushFlowMsg pf;
    pf.strStation = QStringLiteral("工位S1");
    pf.flowJson = QByteArrayLiteral("{\"nodes\":[],\"edges\":[]}");
    pf.nFlowVersion = 12;
    rig.masterSend(LinkMsgType::PushFlow, pf.toPayload());

    SetParamMsg sp;
    sp.strStation = QStringLiteral("工位S1");
    sp.strNode = QStringLiteral("卡尺");
    sp.strKey = QStringLiteral("阈值");
    sp.strValueJson = encodeParamValue(QVariant(12.5));
    rig.masterSend(LinkMsgType::SetParam, sp.toPayload());

    TriggerMsg tg;
    tg.strStation = QStringLiteral("工位S1");
    tg.nPartNo = 88;
    tg.nMasterTsUs = 4'000'000;
    rig.masterSend(LinkMsgType::Trigger, tg.toPayload());

    CHECK(ex.nPush == 1);
    CHECK(ex.lastFlow == pf.flowJson);
    CHECK(ex.nLastFlowVer == 12u);
    CHECK(ex.nParam == 1);
    CHECK(ex.lastNode == QStringLiteral("卡尺"));
    // 20260913 ZJH 类型丢了的话从机会把「阈值 12.5」当字符串或截成 12，而那台机会照着跑
    CHECK(ex.lastValue.toDouble() == doctest::Approx(12.5));
    CHECK(ex.nTrigger == 1);
    CHECK(ex.nLastPartNo == 88u);
    CHECK(ex.nLastMasterTsUs == 4'000'000);
}

TEST_CASE("从机 ②: 本机没有那个工位时明确拒绝并点名") {
    // 20260913 ZJH 静默丢的话主机会以为从机照做了——方案版本、参数、件号从此全线错位
    Rig rig;
    rig.handshake();
    TriggerMsg tg;
    tg.strStation = QStringLiteral("不存在的工位");
    tg.nPartNo = 1;
    rig.masterSend(LinkMsgType::Trigger, tg.toPayload());

    const auto vecAck = rig.acks();
    REQUIRE(vecAck.size() == 1);
    CHECK_FALSE(vecAck[0].bOk);
    CHECK(vecAck[0].strError.contains(QStringLiteral("不存在的工位")));
    CHECK(rig.pAgent->stats().nCmdRejected == 1);
}

TEST_CASE("从机 ③: 每条命令都回 Ack 且 seq 对得上") {
    // 20260913 ZJH 主机 send() 的 true 只是「发出去了」。Ack 是它唯一能知道「做成了没有」的途径，
    // 而 seq 对不上就等于收到一堆不知道在答什么的回执
    Rig rig;
    FakeExecutor ex(QStringLiteral("工位S3"));
    rig.pAgent->addStation(QStringLiteral("工位S3"), &ex);
    rig.handshake();

    std::vector<quint32> vecCmdSeq;
    for (int i = 0; i < 3; ++i) {
        TriggerMsg tg;
        tg.strStation = QStringLiteral("工位S3");
        tg.nPartNo = static_cast<quint64>(i + 1);
        const size_t nBefore = rig.vecMasterGot.size();
        rig.masterSend(LinkMsgType::Trigger, tg.toPayload());
        REQUIRE(rig.vecMasterGot.size() > nBefore);
    }
    const auto vecAck = rig.acks();
    REQUIRE(vecAck.size() == 3);
    for (const AckMsg& a : vecAck) CHECK(a.bOk);
    // seq 各不相同且递增——主机据此把回执与自己发的那三条命令一一对上
    CHECK(vecAck[0].nAckSeq < vecAck[1].nAckSeq);
    CHECK(vecAck[1].nAckSeq < vecAck[2].nAckSeq);

    // 工位自己拒绝时，原因要原样带回主机
    ex.bFailNext = true;
    TriggerMsg tg;
    tg.strStation = QStringLiteral("工位S3");
    rig.masterSend(LinkMsgType::Trigger, tg.toPayload());
    const auto vecAck2 = rig.acks();
    REQUIRE(vecAck2.size() == 4);
    CHECK_FALSE(vecAck2[3].bOk);
    CHECK(vecAck2[3].strError.contains(QStringLiteral("工位没运行")));
}

TEST_CASE("从机 ④: 不认识的控制动作原样说出名字被拒") {
    // 20260913 ZJH 动作用字符串而不是枚举值就是为了这一条：老版本收到新动作要能说
    // 「不认识 XXX」，而不是把一个陌生的整数当成某个已知动作执行
    Rig rig;
    rig.handshake();
    ControlMsg c;
    c.strAction = QStringLiteral("自毁");
    rig.masterSend(LinkMsgType::Control, c.toPayload());
    auto vecAck = rig.acks();
    REQUIRE(vecAck.size() == 1);
    CHECK_FALSE(vecAck[0].bOk);
    CHECK(vecAck[0].strError.contains(QStringLiteral("自毁")));

    // 认识的动作但没接回调：也要说清楚，不能装作做了
    c.strAction = QStringLiteral("Stop");
    rig.masterSend(LinkMsgType::Control, c.toPayload());
    vecAck = rig.acks();
    REQUIRE(vecAck.size() == 2);
    CHECK_FALSE(vecAck[1].bOk);
    CHECK(vecAck[1].strError.contains(QStringLiteral("Stop")));

    // 接上之后照做
    QString strGotAction, strGotArg;
    rig.pAgent->setControl([&](const QString& a, const QString& g, QString*) {
        strGotAction = a; strGotArg = g; return true;
    });
    c.strAction = QStringLiteral("SwitchProduct");
    c.strArg = QStringLiteral("方案B");
    rig.masterSend(LinkMsgType::Control, c.toPayload());
    vecAck = rig.acks();
    REQUIRE(vecAck.size() == 3);
    CHECK(vecAck[2].bOk);
    CHECK(strGotAction == QStringLiteral("SwitchProduct"));
    CHECK(strGotArg == QStringLiteral("方案B"));
}

TEST_CASE("从机 ⑤: 结果经 poll 上送，bHasFrame 照实") {
    // 20260914 ZJH HC7 起 onRecord **一律先进缓冲**，真正发出去由 poll() 在链路线程上做。
    // 改这一条不是为了让用例好过：onRecord 跑在工位线程上，而链路的 socket 只许链路线程碰。
    // HC6 那版「在线就直发」在替身上一路全绿，接上真 socket 那天才会炸
    Rig rig;
    rig.handshake();
    rig.pAgent->onRecord(makeRecord(QStringLiteral("工位S5"), 7, true));
    rig.pAgent->onRecord(makeRecord(QStringLiteral("工位S5"), 8, false, /*bHasFrame*/false));
    CHECK(rig.pAgent->stats().nRecordsBuffered == 2);   // 还没 poll，两条都在缓冲里
    rig.pAgent->poll(0);
    rig.flush();

    const auto vec = rig.records();
    REQUIRE(vec.size() == 2);
    CHECK(vec[0].nPartNo == 7u);
    CHECK(vec[0].bOk);
    CHECK(vec[0].bHasFrame);
    // 20260913 ZJH 第二条是「压根没拍到图」，主机必须分得出它与一条真判了不合格的记录
    CHECK(vec[1].nPartNo == 8u);
    CHECK_FALSE(vec[1].bOk);
    CHECK_FALSE(vec[1].bHasFrame);
    CHECK(rig.pAgent->stats().nRecordsSent == 2);
    CHECK(rig.pAgent->stats().nRecordsBuffered == 0);
}

TEST_CASE("从机 ⑥: 断网时缓着，重连后按原顺序补发") {
    // 20260913 ZJH 顺序是判据的一部分：乱序补发会让主机的件号汇总把后来的件当成迟到的旧件
    Rig rig;
    rig.handshake();
    rig.drop();                               // 断网
    for (int i = 1; i <= 5; ++i) rig.pAgent->onRecord(makeRecord(QStringLiteral("工位S6"), static_cast<quint64>(i), true));
    CHECK(rig.pAgent->stats().nRecordsBuffered == 5);
    CHECK(rig.records().empty());

    rig.reconnect();
    rig.pAgent->poll(0);
    rig.flush();

    const auto vec = rig.records();
    REQUIRE(vec.size() == 5);
    for (int i = 0; i < 5; ++i) CHECK(vec[static_cast<size_t>(i)].nPartNo == static_cast<quint64>(i + 1));
    CHECK(rig.pAgent->stats().nRecordsBuffered == 0);
}

TEST_CASE("从机 ⑦: 补发每拍有上限") {
    // 20260913 ZJH 重连那一瞬间把几百条一次灌出去，等于刚恢复就先把节拍拖垮一次
    SlaveAgent::Config cfg;
    cfg.nResendPerPoll = 3;
    Rig rig(cfg);
    rig.handshake();
    rig.drop();
    for (int i = 1; i <= 7; ++i) rig.pAgent->onRecord(makeRecord(QStringLiteral("工位S7"), static_cast<quint64>(i), true));
    rig.reconnect();

    rig.pAgent->poll(0);
    rig.flush();
    CHECK(rig.records().size() == 3);      // 一拍只补 3 条
    rig.pAgent->poll(0);
    rig.flush();
    CHECK(rig.records().size() == 6);
    rig.pAgent->poll(0);
    rig.flush();
    CHECK(rig.records().size() == 7);
}

TEST_CASE("从机 ⑧: 缓冲满丢最旧，且丢了多少随心跳上报") {
    // 20260913 ZJH 这一条是整块里最要紧的：「主机知道自己缺了几条」与「主机以为拿到了全部」
    // 是完全不同的两件事——追溯时前者是可接受的结论，后者是事故
    SlaveAgent::Config cfg;
    cfg.nMaxBufferedRecords = 3;
    Rig rig(cfg);
    rig.handshake();
    rig.drop();
    for (int i = 1; i <= 10; ++i) rig.pAgent->onRecord(makeRecord(QStringLiteral("工位S8"), static_cast<quint64>(i), true));
    CHECK(rig.pAgent->stats().nRecordsBuffered == 3);
    CHECK(rig.pAgent->stats().nRecordsDropped == 7);

    rig.reconnect();
    rig.pAgent->poll(0);
    rig.flush();
    const auto vec = rig.records();
    REQUIRE(vec.size() == 3);
    CHECK(vec[0].nPartNo == 8u);          // 丢的是最旧的 1..7
    CHECK(vec[2].nPartNo == 10u);

    // 心跳把丢弃数带上去。
    // 20260913 ZJH 心跳**不会**进主机的 frameSink（LinkSession 有意不派发：心跳是链路的事，
    // 不是业务的事），所以这里直接看线上的字节——让从机单独推一拍，主机还没来得及读走
    REQUIRE(rig.wire.toA.isEmpty());
    rig.pSlave->poll(600'000);             // 跨过一个心跳周期
    FrameParser parser;
    parser.append(rig.wire.toA);
    bool bSawDropped = false;
    LinkFrame f;
    while (parser.next(&f)) {
        if (f.type != LinkMsgType::Heartbeat) continue;
        HeartbeatMsg hb; QString e;
        REQUIRE_MESSAGE(HeartbeatMsg::fromPayload(f.payload, &hb, &e), e.toStdString());
        if (hb.nUplinkDropped == 7) bSawDropped = true;
    }
    CHECK(bSawDropped);
}

TEST_CASE("从机 ⑨: 取图按片发，拼回来与原图一致") {
    SlaveAgent::Config cfg;
    cfg.nImageChunkBytes = 1024;
    Rig rig(cfg);
    rig.handshake();

    RequestImageMsg req;
    req.strStation = QStringLiteral("工位S9");
    req.nFrameId = 314;
    req.nQuality = 70;
    // 没接取图回调：明确拒绝，不能静默不理（主机界面上的「取图」会永远转圈）
    rig.masterSend(LinkMsgType::RequestImage, req.toPayload());
    auto vecAck = rig.acks();
    REQUIRE(vecAck.size() == 1);
    CHECK_FALSE(vecAck[0].bOk);
    CHECK_FALSE(vecAck[0].strError.isEmpty());

    // 接上之后按片发。取 2500 字节 ⇒ 1024+1024+452 三片
    QByteArray img(2500, '\0');
    for (int i = 0; i < img.size(); ++i) img[i] = static_cast<char>(i % 251);
    int nGotQuality = 0;
    rig.pAgent->setImageProvider([&](const QString&, quint64, int q, QByteArray* pOut, QString*) {
        nGotQuality = q; *pOut = img; return true;
    });
    rig.masterSend(LinkMsgType::RequestImage, req.toPayload());
    CHECK(nGotQuality == 70);

    QByteArray rebuilt;
    quint32 nCount = 0, nSeen = 0;
    for (const LinkFrame& f : rig.vecMasterGot) {
        if (f.type != LinkMsgType::ImageChunk) continue;
        ImageChunkMsg c; QString e;
        REQUIRE_MESSAGE(ImageChunkMsg::fromPayload(f.payload, &c, &e), e.toStdString());
        CHECK(c.nFrameId == 314u);
        CHECK(c.nChunkIndex == nSeen);       // 片序连续
        nCount = c.nChunkCount;
        ++nSeen;
        rebuilt += c.bytes;
    }
    CHECK(nSeen == 3u);
    CHECK(nCount == 3u);
    CHECK(rebuilt == img);
    vecAck = rig.acks();
    REQUIRE(vecAck.size() == 2);
    CHECK(vecAck[1].bOk);                    // 发完了再回一条成功的 Ack
}

TEST_CASE("从机 ⑩: 时间同步把 t1 原样回带，t2/t3 分开取") {
    // 20260913 ZJH t1 回带不是冗余：主机自己有 t1 与 t4，但要靠回包里的 t1 把
    // 乱序/重复的应答**对上号**。t2/t3 分开取是为了把从机自己的处理时间从往返里减掉
    Rig rig;
    rig.handshake();
    TimeSyncMsg ts;
    ts.nT1Us = 123'456'789;
    rig.masterSend(LinkMsgType::TimeSync, ts.toPayload());

    bool bFound = false;
    for (const LinkFrame& f : rig.vecMasterGot) {
        if (f.type != LinkMsgType::TimeSyncAck) continue;
        TimeSyncAckMsg a; QString e;
        REQUIRE(TimeSyncAckMsg::fromPayload(f.payload, &a, &e));
        CHECK(a.nT1Us == 123'456'789);
        CHECK(a.nT2Us > 0);
        CHECK(a.nT3Us >= a.nT2Us);
        bFound = true;
    }
    CHECK(bFound);
}

// ======================= HC10：方案版本戳 =======================

TEST_CASE("从机 ⑪: 记录盖上本站的方案指纹、心跳按工位上报，推方案成功后从推来的那份重算") {
    // 20260914 ZJH 架构文档 §8.7。从机报的必须是**实际在跑的**那份的指纹：装配时从本机方案算，
    // 主机推方案成功后从推来的那份重算——不拿主机在消息里写的版本号当真
    Rig rig;
    rig.handshake();
    FakeExecutor exA(QStringLiteral("工位S11"));
    rig.pAgent->addStation(exA.strName, &exA);

    // ① 没登记过 ⇒ 记录上是 0（未知），心跳不带这一站
    rig.pAgent->onRecord(makeRecord(exA.strName, 1, true));
    rig.pAgent->poll(0);
    rig.flush();
    REQUIRE(rig.records().size() == 1);
    CHECK(rig.records()[0].nFlowVersion == 0u);
    {
        HeartbeatMsg hb; QString e;
        REQUIRE(HeartbeatMsg::fromPayload(rig.pAgent->heartbeatPayload(), &hb, &e));
        CHECK_FALSE(hb.mapFlowVersion.contains(exA.strName));
    }

    // ② 登记之后：每条记录盖上它，心跳按工位报它
    rig.pAgent->setFlowVersion(exA.strName, 0x5EED);
    rig.pAgent->onRecord(makeRecord(exA.strName, 2, true));
    rig.pAgent->poll(0);
    rig.flush();
    REQUIRE(rig.records().size() == 2);
    CHECK(rig.records()[1].nFlowVersion == 0x5EEDu);
    {
        HeartbeatMsg hb; QString e;
        REQUIRE(HeartbeatMsg::fromPayload(rig.pAgent->heartbeatPayload(), &hb, &e));
        CHECK(hb.mapFlowVersion.value(exA.strName) == 0x5EEDu);
    }

    // ③ 主机推了一份新方案且工位收下了 ⇒ 指纹从**推来的那份**重算，而不是消息里写的版本号
    PushFlowMsg pf;
    pf.strStation = exA.strName;
    pf.flowJson = QByteArrayLiteral(R"({"nodes":[{"name":"甲","type":"Template","params":{"delayMs":7}}],"edges":[]})");
    pf.nFlowVersion = 99;   // 主机随便写的一个数，从机不该拿它当真
    rig.masterSend(LinkMsgType::PushFlow, pf.toPayload());
    REQUIRE(exA.nPush == 1);
    const quint32 nExpect = flowFingerprint(pf.flowJson);
    CHECK(nExpect != 99u);
    CHECK(nExpect != 0u);
    rig.pAgent->onRecord(makeRecord(exA.strName, 3, true));
    rig.pAgent->poll(0);
    rig.flush();
    REQUIRE(rig.records().size() == 3);
    CHECK(rig.records()[2].nFlowVersion == nExpect);

    // ④ 工位**拒收**那份方案 ⇒ 指纹不变：报的永远是实际在跑的
    exA.bFailNext = true;
    pf.flowJson = QByteArrayLiteral(R"({"nodes":[],"edges":[]})");
    rig.masterSend(LinkMsgType::PushFlow, pf.toPayload());
    exA.bFailNext = false;
    rig.pAgent->onRecord(makeRecord(exA.strName, 4, true));
    rig.pAgent->poll(0);
    rig.flush();
    REQUIRE(rig.records().size() == 4);
    CHECK(rig.records()[3].nFlowVersion == nExpect);
}

TEST_CASE("Q13a review A-C2: with an asynchronous flow apply the agent keeps reporting the running flow's fingerprint after accepting a push") {
    // 20261015 ZJH 组合根注入了「收到推送之后怎么办」时应用是异步的（投到主线程重装，产线正忙时要等忙完）——收下推送的当下不改指纹，
    // 等真装上了由 LinkAssembler::buildSlave 按方案登记；不然从收下到装上这段，旧流程的记录盖着新指纹被主机收下
    SlaveAgent::Config cfg;
    cfg.bFlowVersionOnPush = false;
    Rig rig(cfg);
    rig.handshake();
    FakeExecutor exA(QStringLiteral("工位A-C2"));
    rig.pAgent->addStation(exA.strName, &exA);
    rig.pAgent->setFlowVersion(exA.strName, 0x01D0u);
    PushFlowMsg pf;
    pf.strStation = exA.strName;
    pf.flowJson = QByteArrayLiteral(R"({"nodes":[{"name":"甲","type":"Template","params":{"delayMs":7}}],"edges":[]})");
    pf.nFlowVersion = 99;
    rig.masterSend(LinkMsgType::PushFlow, pf.toPayload());
    REQUIRE(exA.nPush == 1);   // 20261015 ZJH 收下了
    rig.pAgent->onRecord(makeRecord(exA.strName, 1, true));
    rig.pAgent->poll(0);
    rig.flush();
    REQUIRE_FALSE(rig.records().empty());
    CHECK(rig.records().back().nFlowVersion == 0x01D0u);   // 20261015 ZJH 仍是在跑的那份
    rig.pAgent->setFlowVersion(exA.strName, flowFingerprint(pf.flowJson));   // 20261015 ZJH 真装上了：组合根登记
    rig.pAgent->onRecord(makeRecord(exA.strName, 2, true));
    rig.pAgent->poll(0);
    rig.flush();
    CHECK(rig.records().back().nFlowVersion == flowFingerprint(pf.flowJson));
}
