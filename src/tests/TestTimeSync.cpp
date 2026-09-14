// 20260913 ZJH HC6-T7：时钟偏移估计（架构文档 §8.4 的四时间戳往返法）。
//
// 用例全部**自己造四个时间戳**，不依赖真时钟也不睡秒——于是每一条钉的都是那个公式本身，
// 而不是本机这一刻的调度运气。
//
//   ① 两端同钟、对称延迟 ⇒ 偏移 0；
//   ② 从机快 5 秒 ⇒ 偏移 +5 s，且**与对称延迟多大无关**（这正是四时间戳法的意义）；
//   ③ **非对称延迟测不出来**：去程 10 ms 回程 0 ms 会让估计偏 5 ms。这是方法本身的局限，
//      钉住它是为了不让后来者把它当 bug 去「修」；
//   ④ 取往返最小的样本：一个排过队的坏样本不污染估计（取平均就会被永久掺进去）；
//   ⑤ 往返超上限、以及负往返（对端时间戳自相矛盾）都不采纳但要计数；
//   ⑥ 对不上号的应答不采纳；
//   ⑦ tick 按周期发，不到点不发，没上线不发；
//   ⑧ 在途表有界；
//   ⑨ toMasterUs 折算方向对，且没有估计时原样返回。
#include <doctest/doctest.h>
#include "FakeLinkTransport.h"
#include "TimeSync.h"
#include <vector>

using namespace quartz::link;
using namespace quartz::link::test;

namespace {

struct Rig {
    FakeWire wire;
    std::unique_ptr<LinkSession> pMaster, pSlave;
    std::unique_ptr<TimeSync>    pSync;

    explicit Rig(const TimeSync::Config& cfg = TimeSync::Config{}) {
        pMaster = std::make_unique<LinkSession>(masterCfg(), std::make_unique<FakeTransport>(&wire, true));
        pSlave  = std::make_unique<LinkSession>(slaveCfg(),  std::make_unique<FakeTransport>(&wire, false));
        pSync   = std::make_unique<TimeSync>(cfg, *pMaster);
    }
    void handshake() {
        REQUIRE(pSlave->start(0, nullptr));
        REQUIRE(pMaster->start(0, nullptr));
        pump(pMaster.get(), pSlave.get(), 0);
        REQUIRE(pMaster->state() == SessionState::Online);
    }
    // 20260913 ZJH 造一条应答帧。t1 是主机发的那一刻，dSlaveOffset 是从机时钟比主机快多少，
    // 去程/回程时延分开给——判据 ③ 全靠这两个能分别设
    static LinkFrame ackFrame(qint64 t1, qint64 nSlaveOffsetUs, qint64 nUpUs, qint64 nDownUs,
                              qint64 nSlaveWorkUs, qint64* pT4) {
        const qint64 t2 = t1 + nUpUs + nSlaveOffsetUs;            // 从机收到（从机自己的钟）
        const qint64 t3 = t2 + nSlaveWorkUs;                      // 从机回包（从机自己的钟）
        *pT4 = t1 + nUpUs + nSlaveWorkUs + nDownUs;               // 主机收到（主机的钟）
        TimeSyncAckMsg a;
        a.nT1Us = t1; a.nT2Us = t2; a.nT3Us = t3;
        LinkFrame f;
        f.type = LinkMsgType::TimeSyncAck;
        f.nSeq = 1;
        f.payload = a.toPayload();
        return f;
    }
    // 20260913 ZJH 发一次请求并喂回一条应答。返回主机收到应答的时刻
    qint64 roundTrip(qint64 t1, qint64 nSlaveOffsetUs, qint64 nUpUs, qint64 nDownUs, qint64 nSlaveWorkUs = 0) {
        pSync->tick(t1);
        qint64 t4 = 0;
        const LinkFrame f = ackFrame(t1, nSlaveOffsetUs, nUpUs, nDownUs, nSlaveWorkUs, &t4);
        CHECK(pSync->dispatch(f, t4));
        return t4;
    }
};

}

TEST_CASE("对时 ①: 两端同钟、对称延迟，偏移为 0") {
    Rig rig;
    rig.handshake();
    rig.roundTrip(/*t1*/1'000'000, /*从机偏移*/0, /*去程*/2000, /*回程*/2000);
    REQUIRE(rig.pSync->hasEstimate());
    CHECK(rig.pSync->offsetUs() == 0);
    CHECK(rig.pSync->rttUs() == 4000);
    CHECK(rig.pSync->stats().nMatched == 1);
}

TEST_CASE("对时 ②: 从机快 5 秒，偏移与对称延迟多大无关") {
    // 20260913 ZJH 这一条就是四时间戳法存在的理由：只要来回对称，延迟多大都被减掉
    Rig rig;
    rig.handshake();
    rig.roundTrip(1'000'000, /*从机快 5 s*/5'000'000, /*去程*/1000, /*回程*/1000);
    CHECK(rig.pSync->offsetUs() == 5'000'000);

    Rig rig2;
    rig2.handshake();
    rig2.roundTrip(1'000'000, 5'000'000, /*去程*/50'000, /*回程*/50'000, /*从机处理*/7000);
    CHECK(rig2.pSync->offsetUs() == 5'000'000);
    CHECK(rig2.pSync->rttUs() == 100'000);   // 往返里不含从机的处理时间
}

TEST_CASE("对时 ③: 非对称延迟测不出来——已知局限，不是缺陷") {
    // 20260913 ZJH 去程 10 ms、回程 0 ms，两端其实同钟。四个时间戳里没有任何信息能
    // 把这种不对称分辨出来，于是估计恰好偏「半个不对称量」= 5 ms。
    // 钉住它是为了不让后来者把它当 bug 去修：要更准只能换物理层手段（硬触发同步线、
    // PTP 硬件时间戳），那是另一个数量级的工程
    Rig rig;
    rig.handshake();
    rig.roundTrip(1'000'000, /*真实偏移*/0, /*去程*/10'000, /*回程*/0);
    CHECK(rig.pSync->offsetUs() == 5000);
    CHECK(rig.pSync->rttUs() == 10'000);
}

TEST_CASE("对时 ④: 取往返最小的样本，坏样本不污染估计") {
    // 20260913 ZJH 取平均的话，一次 GC 停顿或网络抖动就把估计整体带偏，而且**再也回不来**
    TimeSync::Config cfg;
    cfg.nIntervalMs = 1;
    cfg.nWindow = 8;
    Rig rig(cfg);
    rig.handshake();

    // 三个干净样本（往返 2 ms，两端同钟）+ 一个排过队的（去程排了 200 ms）
    for (int i = 0; i < 3; ++i) rig.roundTrip(1'000'000 + i * 10'000, 0, 1000, 1000);
    CHECK(rig.pSync->offsetUs() == 0);
    rig.roundTrip(2'000'000, 0, /*去程排队*/200'000, /*回程*/1000);
    // 坏样本的偏移是 +99.5 ms，但它的往返是 201 ms——比干净样本大得多，不会被选中
    CHECK(rig.pSync->offsetUs() == 0);
    CHECK(rig.pSync->rttUs() == 2000);
    CHECK(rig.pSync->stats().nMatched == 4);
}

TEST_CASE("对时 ⑤: 往返超上限与负往返都不采纳但要计数") {
    TimeSync::Config cfg;
    cfg.nIntervalMs = 1;
    cfg.nMaxRttUs = 100'000;
    Rig rig(cfg);
    rig.handshake();

    rig.roundTrip(1'000'000, 0, /*去程*/300'000, /*回程*/300'000);   // 往返 600 ms，超上限
    CHECK_FALSE(rig.pSync->hasEstimate());
    CHECK(rig.pSync->stats().nRejected == 1);

    // 20260913 ZJH 负往返 = 对端的 t2/t3 自相矛盾（时钟被拨过，或报文被伪造）。
    // 不加这道闸的话，它会算出一个看着很「精确」（往返小）的偏移而被 ④ 的最小往返优先选中
    rig.pSync->tick(2'000'000);
    TimeSyncAckMsg a;
    a.nT1Us = 2'000'000;
    a.nT2Us = 2'000'000;
    a.nT3Us = 2'000'000 + 999'999;   // 从机声称自己处理了 1 秒，而主机 1 ms 就收到了
    LinkFrame f;
    f.type = LinkMsgType::TimeSyncAck;
    f.payload = a.toPayload();
    CHECK(rig.pSync->dispatch(f, 2'001'000));
    CHECK_FALSE(rig.pSync->hasEstimate());
    CHECK(rig.pSync->stats().nRejected == 2);
}

TEST_CASE("对时 ⑥: 对不上号的应答不采纳") {
    // 20260913 ZJH 超时被淘汰的旧请求迟到了（它的往返含着那段停顿，偏移不可信），
    // 或者一条重复应答。t1 回带就是为了能认出它们
    Rig rig;
    rig.handshake();
    rig.pSync->tick(1'000'000);
    qint64 t4 = 0;
    const LinkFrame f = Rig::ackFrame(/*别人的 t1*/999'999, 0, 1000, 1000, 0, &t4);
    CHECK(rig.pSync->dispatch(f, t4));
    CHECK_FALSE(rig.pSync->hasEstimate());
    CHECK(rig.pSync->stats().nUnmatched == 1);

    // 同一条应答喂两次：第二次已经从在途表里摘掉了，认得出来
    qint64 t4b = 0;
    const LinkFrame g = Rig::ackFrame(1'000'000, 0, 1000, 1000, 0, &t4b);
    CHECK(rig.pSync->dispatch(g, t4b));
    CHECK(rig.pSync->stats().nMatched == 1);
    CHECK(rig.pSync->dispatch(g, t4b));
    CHECK(rig.pSync->stats().nUnmatched == 2);
    CHECK(rig.pSync->stats().nMatched == 1);
}

TEST_CASE("对时 ⑦: 按周期发，不到点不发，没上线不发") {
    TimeSync::Config cfg;
    cfg.nIntervalMs = 1000;
    Rig rig(cfg);
    // 还没握手：一条都不该发出去
    rig.pSync->tick(0);
    CHECK(rig.pSync->stats().nSent == 0);

    rig.handshake();
    rig.pSync->tick(1'000'000);
    CHECK(rig.pSync->stats().nSent == 1);
    rig.pSync->tick(1'500'000);            // 不到点
    CHECK(rig.pSync->stats().nSent == 1);
    rig.pSync->tick(2'000'000);
    CHECK(rig.pSync->stats().nSent == 2);
}

TEST_CASE("对时 ⑧: 在途表有界") {
    // 20260913 ZJH 对端不回（升级中、丢包）时在途表会一直涨——与本项目每一跳一样必须有界
    TimeSync::Config cfg;
    cfg.nIntervalMs = 1;
    cfg.nMaxOutstanding = 4;
    Rig rig(cfg);
    rig.handshake();
    for (int i = 0; i < 20; ++i) rig.pSync->tick(1'000'000 + i * 10'000);
    CHECK(rig.pSync->stats().nSent == 20);

    // 最旧的那些已经被淘汰：拿第一条的 t1 来应答会对不上号
    qint64 t4 = 0;
    const LinkFrame f = Rig::ackFrame(1'000'000, 0, 1000, 1000, 0, &t4);
    CHECK(rig.pSync->dispatch(f, t4));
    CHECK(rig.pSync->stats().nUnmatched == 1);

    // 最近四条还在
    qint64 t4b = 0;
    const LinkFrame g = Rig::ackFrame(1'000'000 + 19 * 10'000, 0, 1000, 1000, 0, &t4b);
    CHECK(rig.pSync->dispatch(g, t4b));
    CHECK(rig.pSync->stats().nMatched == 1);
}

TEST_CASE("对时 ⑨: toMasterUs 折算方向对，没有估计时原样返回") {
    Rig rig;
    rig.handshake();
    // 还没对上：原样返回。返回 0 或报错只会让调用方写出更难查的代码
    CHECK(rig.pSync->toMasterUs(123456) == 123456);

    rig.roundTrip(1'000'000, /*从机快 5 s*/5'000'000, 1000, 1000);
    REQUIRE(rig.pSync->offsetUs() == 5'000'000);
    // 从机说「我这边是 8 秒」，主机这边其实是 3 秒
    CHECK(rig.pSync->toMasterUs(8'000'000) == 3'000'000);
}
