// 20260914 ZJH HC8-T1：线级件号源（架构文档 §8.6，用户 2026-09-14 裁定走 PLC 件号寄存器）。
//
// 九条判据里压舱的是 ④ 与 ⑤：
//   ④ **件号跳变要算漏件并报**——漏了而没人知道，等于给一批没检过的件盖了合格章；
//   ⑤ **件号倒退要照常出件**——复位/换班清零/16 位回绕都会让它变小，把它当错误丢掉的话，
//      现场看到的是「按了复位反而整条线全停」。
//
//   ① 值变了才算新件（边沿检测），重复值不触发；
//   ② 首次读到就是一件，不算漏；
//   ③ 空闲值（缺省 0）不触发——多数线体在两件之间会把寄存器清零；
//   ④ 跳变 ⇒ 漏件计数 = 跳过的件数，但这一件**照常出**；
//   ⑤ 倒退 ⇒ 计数并照常出件；
//   ⑥ 读失败**不改变状态**，PLC 恢复后第一件不会被当成重复而漏掉；
//   ⑦ 32 位件号按配置的字序拼；字数不够一律算读失败，不「按有多少算多少」；
//   ⑧ 轮询周期生效：没到点不读寄存器；
//   ⑨ 出件时带的是**读到它的那一刻**（主机时钟），供从机按时钟偏移折算。
#include <doctest/doctest.h>
#include "PlcPartSource.h"
#include <QVector>
#include <vector>

using namespace quartz::link;

namespace {

// 20260914 ZJH 通信替身。用真 CommPool + FakePlc 的话，判据会被网络时序搅浑，
// 而这一组要钉的是**边沿与计数的规则**，不是 Modbus 编解码（那是通讯线自己的用例）。
// 整条栈的联测另有一条（见 TestLinkAssembler）
class FakeComm : public quartz::abi::ICommAccess {
public:
    QVector<quint16> words{0};
    bool bFail = false;
    int  nReads = 0;
    QString strLastChannel;
    int nLastAddress = -1, nLastCount = -1;

    bool readWords(const QString& strChannel, int nAddress, int nCount, QVector<quint16>* pOut, QString* pErr) override {
        ++nReads;
        strLastChannel = strChannel; nLastAddress = nAddress; nLastCount = nCount;
        if (bFail) { if (pErr) *pErr = QStringLiteral("模拟 PLC 掉线"); return false; }
        *pOut = words.mid(0, nCount);
        return true;
    }
    bool writeWords(const QString&, int, const QVector<quint16>&, QString*) override { return true; }
    bool sendBytes(const QString&, const QByteArray&, QString*) override { return true; }
};

struct Rig {
    FakeComm comm;
    std::vector<quint64> vecParts;
    std::vector<qint64>  vecAtUs;
    std::unique_ptr<PlcPartSource> pSrc;

    explicit Rig(PlcPartSource::Config cfg = {}) {
        if (cfg.strChannel.isEmpty()) cfg.strChannel = QStringLiteral("PLC1");
        pSrc = std::make_unique<PlcPartSource>(cfg, comm);
        pSrc->setPartSink([this](quint64 n, qint64 at) { vecParts.push_back(n); vecAtUs.push_back(at); });
    }
    // 20260914 ZJH 把寄存器设成某个值再推一拍。nNowUs 每次往前走足够一个轮询周期
    void feed(quint64 nValue, qint64 nNowUs) {
        comm.words = {static_cast<quint16>(nValue & 0xFFFF)};
        pSrc->tick(nNowUs);
    }
};

}

TEST_CASE("件号源 ①: 值变了才算新件，重复值不触发") {
    Rig rig;
    rig.feed(41, 0);
    rig.feed(41, 100'000);
    rig.feed(41, 200'000);
    rig.feed(42, 300'000);
    REQUIRE(rig.vecParts.size() == 2);
    CHECK(rig.vecParts[0] == 41u);
    CHECK(rig.vecParts[1] == 42u);
    CHECK(rig.pSrc->stats().nDuplicates == 2);
    CHECK(rig.pSrc->stats().nParts == 2);
    // 通道名与地址如实传给了通信层
    CHECK(rig.comm.strLastChannel == QStringLiteral("PLC1"));
    CHECK(rig.comm.nLastCount == 1);
}

TEST_CASE("件号源 ②: 首次读到就是一件，不算漏") {
    // 20260914 ZJH 软件是中途启动的，PLC 那边的计数早就跑到几万了。
    // 把「第一次读到 50000」当成漏了 49999 件的话，一开机就是一条假报警
    Rig rig;
    rig.feed(50'000, 0);
    REQUIRE(rig.vecParts.size() == 1);
    CHECK(rig.vecParts[0] == 50'000u);
    CHECK(rig.pSrc->stats().nMissed == 0);
}

TEST_CASE("件号源 ③: 空闲值不触发") {
    // 20260914 ZJH 多数线体在两件之间把寄存器清零。不排除 0 的话，每两件之间多触发一次，
    // 而那一次的件号是 0——件号汇总对 0 的约定是「未知」，于是那些结果全被扔掉
    Rig rig;
    rig.feed(0, 0);
    CHECK(rig.vecParts.empty());
    rig.feed(7, 100'000);
    rig.feed(0, 200'000);
    rig.feed(8, 300'000);
    REQUIRE(rig.vecParts.size() == 2);
    CHECK(rig.vecParts[0] == 7u);
    CHECK(rig.vecParts[1] == 8u);
}

TEST_CASE("件号源 ④: 件号跳变算漏件并报，但这一件照常出") {
    // 20260914 ZJH 架构文档 §7 对 CommTrigger 的要求是「漏触发计数必须在屏上可见」，
    // 线级件号同理：漏了而没人知道，等于给一批没检过的件盖了合格章。
    // 但漏了**不等于这一件不该检**——照常出件
    Rig rig;
    rig.feed(10, 0);
    rig.feed(13, 100'000);        // 跳过 11、12
    REQUIRE(rig.vecParts.size() == 2);
    CHECK(rig.vecParts[1] == 13u);
    CHECK(rig.pSrc->stats().nMissed == 2);

    rig.feed(20, 200'000);        // 再跳过 14..19，共 6 件
    CHECK(rig.pSrc->stats().nMissed == 8);
    CHECK(rig.pSrc->stats().nParts == 3);
}

TEST_CASE("件号源 ⑤: 件号倒退照常出件") {
    // 20260914 ZJH PLC 复位 / 换班清零 / 16 位回绕都会让它变小。把它当错误丢掉的话，
    // 复位之后整条线再也不出件——现场看到的是「按了复位反而全停」，那比多一条告警糟糕得多
    Rig rig;
    rig.feed(500, 0);
    rig.feed(1, 100'000);          // 复位
    REQUIRE(rig.vecParts.size() == 2);
    CHECK(rig.vecParts[1] == 1u);
    CHECK(rig.pSrc->stats().nRewinds == 1);
    CHECK(rig.pSrc->stats().nMissed == 0);   // 倒退不算漏件，两码事

    rig.feed(2, 200'000);          // 复位之后照常往下走
    CHECK(rig.vecParts.size() == 3);
    CHECK(rig.pSrc->stats().nParts == 3);
}

TEST_CASE("件号源 ⑥: 读失败不改变状态，PLC 恢复后第一件不会被当成重复") {
    // 20260914 ZJH 把读失败当成「没有件」而清掉 last 的话，恢复后读到的还是 42，
    // 会被当成「与上一件相同」而挡掉——那一件就此消失
    Rig rig;
    rig.feed(42, 0);
    REQUIRE(rig.vecParts.size() == 1);

    rig.comm.bFail = true;
    rig.pSrc->tick(100'000);
    rig.pSrc->tick(200'000);
    CHECK(rig.pSrc->stats().nReadFailures == 2);
    CHECK(rig.vecParts.size() == 1);         // 读不到就不出件

    rig.comm.bFail = false;
    rig.feed(42, 300'000);                   // PLC 回来了，件号还是 42（那一件还在工位上）
    CHECK(rig.vecParts.size() == 1);         // 仍然是同一件，不该重复出
    rig.feed(43, 400'000);
    CHECK(rig.vecParts.size() == 2);
    CHECK(rig.pSrc->stats().nMissed == 0);   // 断线期间件号没跳，不算漏
}

TEST_CASE("件号源 ⑦: 32 位件号按配置字序拼；字数不够算读失败") {
    PlcPartSource::Config cfg;
    cfg.strChannel = QStringLiteral("PLC1");
    cfg.nWords = 2;
    cfg.bHighWordFirst = true;
    Rig rig(cfg);
    rig.comm.words = {0x0001, 0x86A0};       // 高字在前：0x000186A0 = 100000
    rig.pSrc->tick(0);
    REQUIRE(rig.vecParts.size() == 1);
    CHECK(rig.vecParts[0] == 100'000u);
    CHECK(rig.comm.nLastCount == 2);

    PlcPartSource::Config cfgLo = cfg;
    cfgLo.bHighWordFirst = false;
    Rig rigLo(cfgLo);
    rigLo.comm.words = {0x86A0, 0x0001};     // 低字在前，同一个数
    rigLo.pSrc->tick(0);
    REQUIRE(rigLo.vecParts.size() == 1);
    CHECK(rigLo.vecParts[0] == 100'000u);

    // 20260914 ZJH 只读回一个字：算**读失败**，不「按有多少算多少」——
    // 少高 16 位的话读数看着正常，实际差 65536 的整数倍，是最难查的那种错
    Rig rigShort(cfg);
    rigShort.comm.words = {0x86A0};
    rigShort.pSrc->tick(0);
    CHECK(rigShort.vecParts.empty());
    CHECK(rigShort.pSrc->stats().nReadFailures == 1);
}

TEST_CASE("件号源 ⑧: 没到轮询周期就不读寄存器") {
    // 20260914 ZJH 拥有者那条线程的节拍可能比 nPollMs 勤得多。每拍都去读的话，
    // 主站通道上就是每拍一次网络往返——那条通道还要给算子用
    PlcPartSource::Config cfg;
    cfg.strChannel = QStringLiteral("PLC1");
    cfg.nPollMs = 20;
    Rig rig(cfg);
    rig.comm.words = {1};
    rig.pSrc->tick(0);
    CHECK(rig.comm.nReads == 1);
    rig.pSrc->tick(5'000);        // 才过 5 ms
    rig.pSrc->tick(19'000);       // 19 ms
    CHECK(rig.comm.nReads == 1);
    rig.pSrc->tick(20'000);       // 到点
    CHECK(rig.comm.nReads == 2);
}

TEST_CASE("件号源 ⑨: 出件时带读到它的那一刻") {
    // 20260914 ZJH 这个时刻随触发一起发给从机，从机按时钟偏移折算（TimeSync 那一套的消费点）
    Rig rig;
    rig.feed(1, 7'000'000);
    REQUIRE(rig.vecAtUs.size() == 1);
    CHECK(rig.vecAtUs[0] == 7'000'000);
    CHECK(rig.pSrc->stats().nLastPartUs == 7'000'000);
    CHECK(rig.pSrc->stats().nLastPartNo == 1u);
}
