// 20260913 ZJH HC6-T5：工位执行器（架构文档 §8.3）。
//
// 这一块要证明的就一句话：**「单机是主从的特例」在代码里成立**——主机侧的调度只认
// `IStationExecutor`，本机工位走 `LocalExecutor`（一行网络代码都不碰），远程工位走
// `RemoteExecutor`（把四个动作编成消息），两者可以换着用而调用方一个字不改。
//
// 九组判据：
//   ① 本地：触发带件号，**记录回来时带着同一个件号**（没有它主机就没法把结果与触发对上）；
//   ② 本地：帧自己带了件号时**以帧为准**（硬触发/PLC 打的号比主机猜的准）；
//   ③ 本地：改参直达工位，下一轮生效；
//   ④ 本地：没接流程应用回调时 pushFlow 明确拒绝并说清楚缺什么，不假装成功；
//   ⑤ 本地：工位没跑起来时 isReady 为假且触发失败；
//   ⑥ 远程：四个动作编成正确的消息发出去，从机那头解得出来；
//   ⑦ 远程：会话没上线时一律拒绝，**且一个字节都不发**；
//   ⑧ 远程：从机上报的记录变回 `vision::RunRecord`，**不是自己工位的不收**；
//   ⑨ 同一段主机侧代码驱动本地与远程两者，行为一致。
#include <doctest/doctest.h>
#include "FakeLinkTransport.h"
#include "FrameBuilder.h"
#include "HalconEngine.h"
#include "LocalExecutor.h"
#include "PluginHost.h"
#include "RemoteExecutor.h"
#include "SimCamera.h"
#include "StationRunner.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QThread>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace quartz::link;
using namespace quartz::link::test;

namespace {

ToolRegistry& templateRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}

StationDef templateStation(const QString& strName, TriggerMode mode) {
    StationDef def;
    QString strErr;
    REQUIRE(def.fromJson(QJsonDocument::fromJson(R"({
        "name": "工位1", "cameras": ["Sim1"],
        "trigger": {"mode": "Continuous", "timeoutMs": 200},
        "queue": {"capacity": 4, "policy": "DropOldest", "maxAgeMs": 500},
        "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}
    })").object(), &strErr));
    def.strName = strName;
    def.trigger = mode;
    return def;
}

struct Collector {
    QMutex mutex;
    std::vector<RunRecord> vec;
    RecordPublisher publisher() {
        return [this](const RunRecord& r) {
            RunRecord copy = r;
            copy.pFrame.reset();   // 囤记录会把相机池占空，存之前放掉帧
            QMutexLocker l(&mutex);
            vec.push_back(std::move(copy));
        };
    }
    size_t count() { QMutexLocker l(&mutex); return vec.size(); }
    RunRecord at(size_t i) { QMutexLocker l(&mutex); return vec.at(i); }
};

bool waitCount(Collector& c, size_t n, int nMaxMs) {
    for (int i = 0; i < nMaxMs / 10; ++i) { if (c.count() >= n) return true; QThread::msleep(10); }
    return c.count() >= n;
}

// 20260913 ZJH 把模拟相机的帧灌进工位队列。nPartNo 参数为「帧自己带的件号」，用于判据 ②
struct CamFeed {
    SimCamera cam;
    quint64   nStampPartNo = 0;
    explicit CamFeed(double dFps, bool bTrigger)
        : cam([&] { SimCameraConfig c; c.strName = "Sim1"; c.nWidth = 64; c.nHeight = 48; c.dFps = dFps; c.nPoolBlocks = 8; return c; }()) {
        QString strErr;
        REQUIRE(cam.open("Sim1", &strErr));
        if (bTrigger) REQUIRE(cam.setFeature("TriggerMode", "On", &strErr));
    }
    void feed(StationRunner& runner) {
        QString strErr;
        REQUIRE(cam.startGrab([this, &runner](const RawFrame& raw) {
            FramePtr p = buildFrame(raw, cam.pool(), "Sim1", TriggerSource::Software, nullptr);
            // 20260913 ZJH FramePtr 是 shared_ptr<const Frame>，而 buildFrame 不打件号
            // （今天只有 FrameClock 那条文件回放路径打）。这里 const_pointer_cast 是**用例专用**，
            // 模拟将来硬触发/PLC 把件号打在帧上的那条路；生产代码里谁都不许这么做
            if (p) {
                if (nStampPartNo != 0) std::const_pointer_cast<Frame>(p)->nPartNo = nStampPartNo;
                runner.queue().push(std::move(p));
            }
        }, &strErr));
    }
};

// 20260913 ZJH 判据 ⑨ 的「主机侧代码」：它只认接口，不认识本地还是远程
struct DriveResult { bool bReady = false; bool bParam = false; bool bTrigger = false; };
DriveResult driveOne(IStationExecutor& ex) {
    DriveResult r;
    QString strErr;
    r.bReady   = ex.isReady();
    r.bParam   = ex.setParam(QStringLiteral("模板"), QStringLiteral("delayMs"), 3, &strErr);
    r.bTrigger = ex.trigger(77, 0, &strErr);
    return r;
}

}

TEST_CASE("执行器 ①: 本地触发带件号，记录回来时带着同一个件号") {
    // 20260913 ZJH 没有这一条，主机根本没法把「我触发了第 42 件」与「回来的这条结果」对上，
    // PartAggregator 那一整套按件号汇总就落空了
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(templateStation("工位E1", TriggerMode::Software), templateRegistry(), 1);
    Collector col;
    LocalExecutor ex(QStringLiteral("工位E1"), runner);
    runner.setPublisher(col.publisher());
    QString strErr;
    REQUIRE(runner.start(&strErr));
    CamFeed feed(100.0, true);
    runner.setTriggerFn([&feed] { return feed.cam.softTrigger(); });
    feed.feed(runner);

    REQUIRE(ex.trigger(4242, 0, &strErr));
    REQUIRE(waitCount(col, 1, 3000));
    runner.stop();
    CHECK(col.at(0).nPartNo == 4242);
}

TEST_CASE("执行器 ②: 帧自己带了件号时以帧为准") {
    // 20260913 ZJH 硬触发/PLC 打在帧上的件号比主机「我以为这是第几件」更接近真相——
    // 帧是在那一刻被那个信号打下来的，主机的计数可能因为丢帧而错位
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(templateStation("工位E2", TriggerMode::Software), templateRegistry(), 1);
    Collector col;
    LocalExecutor ex(QStringLiteral("工位E2"), runner);
    runner.setPublisher(col.publisher());
    QString strErr;
    REQUIRE(runner.start(&strErr));
    CamFeed feed(100.0, true);
    feed.nStampPartNo = 999;                 // 帧上已经有号
    runner.setTriggerFn([&feed] { return feed.cam.softTrigger(); });
    feed.feed(runner);

    REQUIRE(ex.trigger(4242, 0, &strErr));   // 主机说是 4242
    REQUIRE(waitCount(col, 1, 3000));
    runner.stop();
    CHECK(col.at(0).nPartNo == 999);         // 以帧为准
}

TEST_CASE("执行器 ③: 本地改参直达工位") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(templateStation("工位E3", TriggerMode::Continuous), templateRegistry(), 1);
    LocalExecutor ex(QStringLiteral("工位E3"), runner);
    QString strErr;
    REQUIRE(runner.start(&strErr));
    CHECK(ex.setParam(QStringLiteral("模板"), QStringLiteral("delayMs"), 7, &strErr));
    // 不存在的键要被工位自己的校验拦下，执行器不能把它吞掉变成「成功」
    CHECK_FALSE(ex.setParam(QStringLiteral("模板"), QStringLiteral("没这个键"), 1, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    runner.stop();
}

TEST_CASE("执行器 ④: 本地没接流程应用回调时，pushFlow 明确拒绝") {
    // 20260913 ZJH 「换流程」在本机等于改方案再重装配，那是组合根的事。
    // 执行器不该自己发明一套——但更不该**假装成功**：主机会以为新方案已经在跑了
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(templateStation("工位E4", TriggerMode::Continuous), templateRegistry(), 1);
    LocalExecutor ex(QStringLiteral("工位E4"), runner);
    QString strErr;
    CHECK_FALSE(ex.pushFlow(QByteArrayLiteral("{\"nodes\":[],\"edges\":[]}"), 5, &strErr));
    CHECK_FALSE(strErr.isEmpty());

    // 接上之后：JSON 与版本号**原样**转交，执行器不解释内容
    QByteArray gotJson;
    quint32 nGotVer = 0;
    QString strGotStation;
    ex.setFlowApply([&](const QString& s, const QByteArray& j, quint32 v, QString*) {
        strGotStation = s; gotJson = j; nGotVer = v; return true;
    });
    const QByteArray flow = QByteArrayLiteral("{\"nodes\":[{\"name\":\"甲\",\"type\":\"Template\"}],\"edges\":[]}");
    CHECK(ex.pushFlow(flow, 5, &strErr));
    CHECK(gotJson == flow);
    CHECK(nGotVer == 5u);
    CHECK(strGotStation == QStringLiteral("工位E4"));
}

TEST_CASE("执行器 ⑤: 工位没跑起来时 isReady 为假且触发失败") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(templateStation("工位E5", TriggerMode::Software), templateRegistry(), 1);
    LocalExecutor ex(QStringLiteral("工位E5"), runner);
    QString strErr;
    CHECK_FALSE(ex.isReady());
    CHECK_FALSE(ex.trigger(1, 0, &strErr));
    CHECK_FALSE(strErr.isEmpty());
}

// ======================= 远程 =======================

namespace {

// 20260913 ZJH 起一对握好手的会话，返回主从两端。远程执行器的用例全部建立在这上面——
// 走的是真 LinkSession 与真编解码，只有传输是替身
struct LinkPair {
    FakeWire wire;
    std::unique_ptr<LinkSession> pMaster, pSlave;
    std::vector<LinkFrame> vecSlaveGot;

    LinkPair() {
        pMaster = std::make_unique<LinkSession>(masterCfg(), std::make_unique<FakeTransport>(&wire, true));
        pSlave  = std::make_unique<LinkSession>(slaveCfg(),  std::make_unique<FakeTransport>(&wire, false));
        pSlave->setFrameSink([this](const LinkFrame& f) { vecSlaveGot.push_back(f); });
    }
    void handshake() {
        REQUIRE(pSlave->start(0, nullptr));
        REQUIRE(pMaster->start(0, nullptr));
        pump(pMaster.get(), pSlave.get(), 0);
        REQUIRE(pMaster->state() == SessionState::Online);
    }
    void flush() { pump(pMaster.get(), pSlave.get(), 1'000'000); }
};

}

TEST_CASE("执行器 ⑥: 远程四个动作编成正确的消息，从机那头解得出来") {
    LinkPair link;
    link.handshake();
    RemoteExecutor ex(QStringLiteral("工位R1"), *link.pMaster);
    QString strErr;

    REQUIRE(ex.pushFlow(QByteArrayLiteral("{\"nodes\":[],\"edges\":[]}"), 9, &strErr));
    // 20260914 ZJH HC10：从机不许跑 PLC 类算子（架构文档 §8.2，用户 2026-09-14 裁定「拦」）。
    // **拦在推之前**——方案根本不离开主机。拦在从机侧的话方案已经过了网，
    // 主机只收到一条「拒了」，要再翻一次日志才知道拒在哪
    const int nBeforeBad = static_cast<int>(link.wire.toB.size());
    CHECK_FALSE(ex.pushFlow(
        QByteArrayLiteral("{\"nodes\":[{\"name\":\"写PLC\",\"type\":\"PlcWrite\"}],\"edges\":[]}"), 10, &strErr));
    CHECK(strErr.contains(QStringLiteral("写PLC")));
    CHECK(link.wire.toB.size() == nBeforeBad);   // 一个字节都没发出去
    REQUIRE_MESSAGE(ex.setParam(QStringLiteral("卡尺"), QStringLiteral("阈值"), 12.5, &strErr), strErr.toStdString());
    REQUIRE(ex.trigger(31, 777'000, &strErr));
    link.flush();

    REQUIRE(link.vecSlaveGot.size() == 3);

    PushFlowMsg pf;
    REQUIRE(link.vecSlaveGot[0].type == LinkMsgType::PushFlow);
    REQUIRE(PushFlowMsg::fromPayload(link.vecSlaveGot[0].payload, &pf, &strErr));
    CHECK(pf.strStation == QStringLiteral("工位R1"));
    CHECK(pf.nFlowVersion == 9u);

    SetParamMsg sp;
    REQUIRE(link.vecSlaveGot[1].type == LinkMsgType::SetParam);
    REQUIRE(SetParamMsg::fromPayload(link.vecSlaveGot[1].payload, &sp, &strErr));
    CHECK(sp.strStation == QStringLiteral("工位R1"));
    CHECK(sp.strNode == QStringLiteral("卡尺"));
    CHECK(sp.strKey == QStringLiteral("阈值"));
    // 值走 JSON 编码，从机那头解回来必须还是 12.5 这个**数**，不是字符串 "12.5"
    QVariant v;
    REQUIRE(decodeParamValue(sp.strValueJson, &v, &strErr));
    CHECK(v.typeId() == QMetaType::Double);
    CHECK(v.toDouble() == doctest::Approx(12.5));

    TriggerMsg tg;
    REQUIRE(link.vecSlaveGot[2].type == LinkMsgType::Trigger);
    REQUIRE(TriggerMsg::fromPayload(link.vecSlaveGot[2].payload, &tg, &strErr));
    CHECK(tg.strStation == QStringLiteral("工位R1"));
    CHECK(tg.nPartNo == 31u);
    CHECK(tg.nMasterTsUs == 777'000);
}

TEST_CASE("执行器 ⑦: 会话没上线时一律拒绝，且一个字节都不发") {
    // 20260913 ZJH 这是 LinkSession「握手前不发业务消息」那道闸在执行器这一层的体现。
    // 判据特意包含「不发字节」——只看返回值的话，一个把消息塞进某个待发队列的实现也能骗过用例
    LinkPair link;
    REQUIRE(link.pMaster->start(0, nullptr));    // 起了，但没有从机应答，停在 Handshaking
    const qsizetype nAfterHello = link.wire.toB.size();   // 20260929 ZJH 握手之后线上已有的字节数
    RemoteExecutor ex(QStringLiteral("工位R2"), *link.pMaster);
    QString strErr;
    CHECK_FALSE(ex.isReady());
    CHECK_FALSE(ex.pushFlow(QByteArrayLiteral("{}"), 1, &strErr));
    CHECK_FALSE(ex.setParam(QStringLiteral("甲"), QStringLiteral("乙"), 1, &strErr));
    CHECK_FALSE(ex.trigger(1, 0, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK(link.wire.toB.size() == nAfterHello);
}

TEST_CASE("执行器 ⑧: 从机上报的记录变回 RunRecord，不是自己工位的不收") {
    // 20260913 ZJH 一条会话上可以挂多个远程工位（一台从机跑三个工位是常态），
    // 分不开的话 A 工位的结果会被算到 B 工位头上——比丢结果更糟
    LinkPair link;
    link.handshake();
    RemoteExecutor exA(QStringLiteral("工位RA"), *link.pMaster);
    RemoteExecutor exB(QStringLiteral("工位RB"), *link.pMaster);
    std::vector<RunRecord> vecA, vecB;
    exA.setRecordSink([&vecA](const RunRecord& r) { vecA.push_back(r); });
    exB.setRecordSink([&vecB](const RunRecord& r) { vecB.push_back(r); });

    RunRecordMsg m;
    m.strStation = QStringLiteral("工位RA");
    m.nPartNo = 55; m.nRunSeq = 7; m.bOk = true; m.nTotalUs = 1234; m.nDoneTsUs = 9'000'000;
    LinkFrame f;
    f.type = LinkMsgType::RunRecord;
    f.nSeq = 1;
    f.payload = m.toPayload();

    CHECK(exA.dispatch(f));
    CHECK_FALSE(exB.dispatch(f));       // 不是 B 的，不收
    REQUIRE(vecA.size() == 1);
    CHECK(vecB.empty());
    CHECK(vecA[0].strStation == QStringLiteral("工位RA"));
    CHECK(vecA[0].nPartNo == 55u);
    CHECK(vecA[0].nRunSeq == 7u);
    CHECK(vecA[0].bOk);
    CHECK(vecA[0].nDoneTsUs == 9'000'000);
    // 20260913 ZJH 像素不上线（LinkMessage.h 的明文）：pFrame 为空，而 bHasFrame 照实说
    // 「那一轮本来有帧」——这正是 07适配层/README 里已经立好的契约，远程记录沿用它
    CHECK(vecA[0].bHasFrame);
    CHECK(vecA[0].pFrame == nullptr);

    // 从机那边是超时记录（压根没拍到图）时，主机要分得出「没检到」与「检出不合格」
    m.bHasFrame = false;
    m.bOk = false;
    f.payload = m.toPayload();
    CHECK(exA.dispatch(f));
    REQUIRE(vecA.size() == 2);
    CHECK_FALSE(vecA[1].bHasFrame);
}

// 20261029 ZJH 审核 A3（05主从 README ⑧「对时只报偏移……消费者自己加偏移」）：从机上报记录的完成时刻是从机自己的单调时钟——
// 接了对时就按偏移折算成主机时钟再交出（原来原样交给判定回调与记录视图，TimeSync::toMasterUs 生产代码里没有一处调用）；
// 还没对上时原样交出（TestTimeSync ⑨）；0 = 老版本没给，照留 0
TEST_CASE("执行器 ⑧b: 远程记录的完成时刻按对时偏移折算成主机时钟；没对上时原样") {
    LinkPair link;
    link.handshake();
    TimeSync sync(TimeSync::Config{}, *link.pMaster);   // 20261029 ZJH 这条链路的对时
    RemoteExecutor ex(QStringLiteral("工位RT"), *link.pMaster);
    ex.setTimeSync(&sync);
    std::vector<RunRecord> vec;
    ex.setRecordSink([&vec](const RunRecord& r) { vec.push_back(r); });
    RunRecordMsg m;
    m.strStation = QStringLiteral("工位RT");
    m.nPartNo = 9;
    m.nDoneTsUs = 9'000'000;                             // 20261029 ZJH 从机钟上的完成时刻
    LinkFrame f;
    f.type = LinkMsgType::RunRecord;
    f.nSeq = 1;
    f.payload = m.toPayload();
    // 20261029 ZJH ① 还没对上：原样
    REQUIRE(ex.dispatch(f));
    REQUIRE(vec.size() == 1);
    CHECK(vec[0].nDoneTsUs == 9'000'000);
    // 20261029 ZJH ② 对上了：从机钟比主机快 5 s（往返对称 2 ms）
    sync.tick(1'000'000);                                // 20261029 ZJH t1：主机发对时
    TimeSyncAckMsg a;
    a.nT1Us = 1'000'000;
    a.nT2Us = 1'000'000 + 1'000 + 5'000'000;             // 20261029 ZJH 从机收到（从机钟）
    a.nT3Us = a.nT2Us;                                   // 20261029 ZJH 从机当场回
    LinkFrame fAck;
    fAck.type = LinkMsgType::TimeSyncAck;
    fAck.nSeq = 2;
    fAck.payload = a.toPayload();
    REQUIRE(sync.dispatch(fAck, 1'002'000));             // 20261029 ZJH t4：主机收到
    REQUIRE(sync.offsetUs() == 5'000'000);
    REQUIRE(ex.dispatch(f));
    REQUIRE(vec.size() == 2);
    CHECK(vec[1].nDoneTsUs == 4'000'000);                // 20261029 ZJH 折成主机时钟（原来照搬从机钟的 9 s）
    // 20261029 ZJH ③ 老版本从机没给完成时刻（0）：照留 0，不折出一个负的时刻
    m.nDoneTsUs = 0;
    f.payload = m.toPayload();
    REQUIRE(ex.dispatch(f));
    REQUIRE(vec.size() == 3);
    CHECK(vec[2].nDoneTsUs == 0);
}

TEST_CASE("执行器 ⑨: 同一段主机侧代码驱动本地与远程两者") {
    // 20260913 ZJH 这一条就是「单机是主从的特例」的可执行形式：driveOne 只认 IStationExecutor
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(templateStation("工位E9", TriggerMode::Software), templateRegistry(), 1);
    LocalExecutor exLocal(QStringLiteral("工位E9"), runner);
    QString strErr;
    REQUIRE(runner.start(&strErr));
    CamFeed feed(100.0, true);
    runner.setTriggerFn([&feed] { return feed.cam.softTrigger(); });
    feed.feed(runner);

    LinkPair link;
    link.handshake();
    RemoteExecutor exRemote(QStringLiteral("工位E9"), *link.pMaster);

    const DriveResult rLocal  = driveOne(exLocal);
    const DriveResult rRemote = driveOne(exRemote);
    runner.stop();

    CHECK(rLocal.bReady);   CHECK(rRemote.bReady);
    CHECK(rLocal.bParam);   CHECK(rRemote.bParam);
    CHECK(rLocal.bTrigger); CHECK(rRemote.bTrigger);
}

// ======================= HC10：方案版本戳 =======================

TEST_CASE("执行器 ⑩: 从机上报的记录带着别的方案指纹时丢弃，未知不算错") {
    // 20260914 ZJH 架构文档 §8.7。一条用旧方案算出来的记录进了汇总，就是给一个按旧规格检的件
    // 盖了新规格的章。丢弃的判据要窄：**只有两边都有指纹且不一样**才丢——0 是「未知」，
    // 老版本从机的记录照收
    LinkPair link;
    link.handshake();
    RemoteExecutor ex(QStringLiteral("工位RA"), *link.pMaster);
    std::vector<RunRecord> vec;
    ex.setRecordSink([&vec](const RunRecord& r) { vec.push_back(r); });
    std::vector<std::pair<quint32, quint32>> vecStale;
    ex.setStaleRecordSink([&vecStale](quint32 nGot, quint32 nExp) { vecStale.emplace_back(nGot, nExp); });

    RunRecordMsg m;
    m.strStation = QStringLiteral("工位RA");
    m.nPartNo = 1; m.bOk = true;
    LinkFrame f;
    f.type = LinkMsgType::RunRecord;

    // ① 没设期望 ⇒ 什么都不比，带任何指纹都收
    m.nFlowVersion = 0xABCD;  f.payload = m.toPayload();
    CHECK(ex.dispatch(f));
    CHECK(vec.size() == 1);

    // ② 设了期望：一样的收，不一样的丢；丢了要计数、要回调、**但仍返回 true**（它确实是这个工位的帧）
    ex.setExpectedFlowVersion(0x1234);
    m.nFlowVersion = 0x1234;  f.payload = m.toPayload();
    CHECK(ex.dispatch(f));
    CHECK(vec.size() == 2);
    m.nFlowVersion = 0xABCD;  f.payload = m.toPayload();
    CHECK(ex.dispatch(f));                  // 消化掉了（不该让给下一个执行器去猜）
    CHECK(vec.size() == 2);                 // 但没进 sink
    CHECK(ex.staleRecords() == 1);
    REQUIRE(vecStale.size() == 1);
    CHECK(vecStale[0].first == 0xABCDu);
    CHECK(vecStale[0].second == 0x1234u);

    // ③ 记录上是 0（老版本从机没这个键）⇒ 未知不算错，照收
    m.nFlowVersion = 0;  f.payload = m.toPayload();
    CHECK(ex.dispatch(f));
    CHECK(vec.size() == 3);
    CHECK(ex.staleRecords() == 1);

    // ④ 不是我的工位 ⇒ 一个字都不动，也不算丢
    m.strStation = QStringLiteral("工位RB");
    m.nFlowVersion = 0xABCD;  f.payload = m.toPayload();
    CHECK_FALSE(ex.dispatch(f));
    CHECK(ex.staleRecords() == 1);
}

TEST_CASE("执行器 ⑪: 推方案前过规格闸，闸说不行就不推、原因原样往外传、一个字节都不发") {
    // 20260914 ZJH HC11（用户裁定「参数规格不一致 ⇒ 拒绝推送，报明哪个算子哪些键」）。
    // 闸怎么判由拥有者定（它手里才有两端的签名表），本类只保证**方案不离开主机**
    LinkPair link;
    link.handshake();
    RemoteExecutor ex(QStringLiteral("工位RG"), *link.pMaster);
    const QByteArray flow = QByteArrayLiteral(R"({"nodes":[{"name":"卡","type":"Caliper","params":{}}],"edges":[]})");
    QString strErr;

    // 没接闸 ⇒ 照推
    REQUIRE(ex.pushFlow(flow, 1, &strErr));
    const qsizetype nAfterFirst = link.wire.toB.size();   // 20260929 ZJH 第一次推送之后线上已有的字节数

    int nAsked = 0;
    ex.setPushGate([&](const QByteArray& j, QString* pErr) {
        ++nAsked;
        CHECK(j == flow);
        if (pErr) *pErr = QStringLiteral("算子 Caliper：键 threshold 主机 Double|0|50、从机 Double|0|100");
        return false;
    });
    CHECK_FALSE(ex.pushFlow(flow, 2, &strErr));
    CHECK(nAsked == 1);
    CHECK(strErr.contains(QStringLiteral("算子 Caliper")));
    CHECK(strErr.contains(QStringLiteral("键 threshold")));
    CHECK(link.wire.toB.size() == nAfterFirst);   // 一个字节都没发

    ex.setPushGate([&](const QByteArray&, QString*) { ++nAsked; return true; });
    CHECK(ex.pushFlow(flow, 3, &strErr));
    CHECK(nAsked == 2);
    CHECK(link.wire.toB.size() > nAfterFirst);
}
