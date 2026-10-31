// 20261005 ZJH BetterVision 对位复刻 P1-2（B 阶段 第 5 条）：golden 回放（05 章 §12 G1–G6，S-FRM-06、05-AC-31）。
//
// 做法：FakePlc 进回放模式，脚本是「期望收到的请求原文 → 固定应答原文」；被测侧是**真链路**——
// BvLink → 本文件的适配器（IBvWordIo → 04 通道）→ MasterChannel → TCP → FakePlc。由测试按 BV 引擎的步骤驱动 BvLink
// （轮询 → 清触发 → 读轴 → MMVA ×n → 回复），FakePlc 逐笔比对请求原文，不符即记录并停止应答。
// G1–G3 的帧抄自 BetterVision 的真实运行日志（Bin/x64/VSLog/WS0、WS1 的 OriginalCommInfo.txt，行号写在每步后面）；
// 只抄成本文件的常量，**用例不读 BV 目录**。日志不打印结束符：请求按 CR、应答按 CR LF（05 §2.3.1【推断】，待 QF-05 抓包）。
// G4、G5 是 05 章按源码推算的帧（单字、缺省倍率），G6 是反例（不得出现 16 位三值的 MMVA）。
// 适配器（IBvWordIo → ICommChannel）只在本测试里；生产版在组合根（P1-4）
#include <doctest/doctest.h>
#include "BvLink.h"
#include "BvParamDecode.h"
#include "CommErrorKind.h"
#include "FakePlc.h"
#include "ICommChannel.h"
#include "MasterChannel.h"
#include "TcpClientTransport.h"
#include "UdpTransport.h"   // 20261005 ZJH 评审 R1：MMVA 真链路用例也跑 UDP（协议号 36）
#include "协议/KeyencePcLinkBv.h"
#include "协议/MitsubishiMc3e.h"
#include <QByteArray>
#include <QList>
#include <atomic>
#include <memory>
#include <string>
#include <vector>

using namespace quartz::align;
using quartz::comm::CommErrorKind;
using quartz::comm::ICommChannel;
using quartz::comm::MasterChannel;
using quartz::comm::MasterChannelOptions;
using quartz::test::FakePlc;

namespace {

// 20261005 ZJH 04 的失败分类 → 01 的失败分类（逐值同名映射）
BvIoError toBvError(CommErrorKind eKind) {
    switch (eKind) {                                              // 20261005 ZJH 枚举全覆盖、不写 default
        case CommErrorKind::None:     return BvIoError::None;     // 20261005 ZJH 成功
        case CommErrorKind::LinkDown: return BvIoError::LinkDown;  // 20261005 ZJH 链路不通
        case CommErrorKind::Timeout:  return BvIoError::Timeout;  // 20261005 ZJH 超时
        case CommErrorKind::PlcNak:   return BvIoError::PlcNak;   // 20261005 ZJH PLC 拒绝
        case CommErrorKind::Encode:   return BvIoError::Encode;   // 20261005 ZJH 编码失败
        case CommErrorKind::Decode:   return BvIoError::Decode;   // 20261005 ZJH 解码失败
    }
    return BvIoError::LinkDown;   // 20261005 ZJH 兜底（已全覆盖）
}

// 20261005 ZJH 适配器：BvLink 的字读写 → 04 通道（地址前缀由通道按配置补，DM / D）
class ChannelWordIo final : public IBvWordIo {
public:
    explicit ChannelWordIo(ICommChannel* pChannel) : m_pChannel(pChannel) {}   // 20261005 ZJH 借用通道

    // 20261005 ZJH 普通读（MMVA 等到位、读轴位、读绝对区）：被拒不补开链路（评审 R3）
    bool readWords(int nAddr, int nCount, QVector<quint16>* pOut, BvIoError* pError, QString* pMsg) override {
        CommErrorKind eKind = CommErrorKind::None;                                  // 20261005 ZJH 失败分类
        QString strErr;                                                             // 20261005 ZJH 失败原文
        const bool bOk = m_pChannel->readWordsNoLinkOpen(nAddr, nCount, pOut, &strErr, &eKind);   // 20261005 ZJH 一笔读（不重发）
        if (pError != nullptr) *pError = toBvError(eKind);                         // 20261005 ZJH 分类
        if (!bOk && pMsg != nullptr) *pMsg = strErr;                               // 20261005 ZJH 原文
        return bOk;
    }
    // 20261005 ZJH 轮询读指令块：被拒（串口 62 的 E1）时允许通道补发开链路
    bool readWordsOpenLinkOnReject(int nAddr, int nCount, QVector<quint16>* pOut, BvIoError* pError, QString* pMsg) override {
        CommErrorKind eKind = CommErrorKind::None;                                  // 20261005 ZJH 失败分类
        QString strErr;                                                             // 20261005 ZJH 失败原文
        const bool bOk = m_pChannel->readWords(nAddr, nCount, pOut, &strErr, &eKind);   // 20261005 ZJH 通道的普通读会按协议补开链路
        if (pError != nullptr) *pError = toBvError(eKind);                         // 20261005 ZJH 分类
        if (!bOk && pMsg != nullptr) *pMsg = strErr;                               // 20261005 ZJH 原文
        return bOk;
    }
    // 20261005 ZJH 心跳的 ReOpenComm：转给通道（只投递不等）
    void reopenIfFaulted() override { m_pChannel->reopenIfFaulted(); }
    bool writeWords(int nAddr, const QVector<quint16>& vecWords, BvIoError* pError, QString* pMsg) override {
        CommErrorKind eKind = CommErrorKind::None;                                     // 20261005 ZJH 失败分类
        QString strErr;                                                                // 20261005 ZJH 失败原文
        const bool bOk = m_pChannel->writeWords(nAddr, vecWords, &strErr, &eKind);    // 20261005 ZJH 一笔写（等写应答）
        if (pError != nullptr) *pError = toBvError(eKind);
        if (!bOk && pMsg != nullptr) *pMsg = strErr;
        return bOk;
    }

private:
    ICommChannel* m_pChannel = nullptr;   // 20261005 ZJH 被借用的通道
};

// 20261005 ZJH 一条接到 FakePlc 的 BV 口径通道：基恩士上位链路（65，DM 区）或 MC 3E 二进制（34，D 区）
std::unique_ptr<MasterChannel> makeChannel(FakePlc& plc, bool bKeyence) {
    MasterChannelOptions o;                                                // 20261005 ZJH 通道选项
    o.nRequestTimeoutMs = 800;                                             // 20261005 ZJH BV 寄存器事务的接收超时
    o.strAddrPrefix = bKeyence ? QStringLiteral("DM") : QStringLiteral("D");   // 20261005 ZJH 区
    std::unique_ptr<quartz::comm::IProtocol> pProto;                       // 20261005 ZJH 协议
    if (bKeyence) {
        pProto = std::make_unique<quartz::comm::KeyencePcLinkBv>();        // 20261005 ZJH .H 方言，CR 结束符
    } else {
        pProto = std::make_unique<quartz::comm::MitsubishiMc3e>();         // 20261005 ZJH 3E 二进制缺省构造
    }
    return std::make_unique<MasterChannel>(
        QStringLiteral("bv_golden"),
        std::make_unique<quartz::comm::TcpClientTransport>(QStringLiteral("127.0.0.1"), plc.port(), 1000),
        std::move(pProto), o);
}

// 20261005 ZJH 回放结束后的统一核对：没有不符、脚本恰好走完、请求原文逐笔等于脚本
void checkReplay(const FakePlc& plc, const QList<FakePlc::ReplayStep>& steps) {
    const QStringList errs = plc.replayErrors();   // 20261005 ZJH 不符记录
    INFO(errs.join(QLatin1Char('\n')).toStdString());
    CHECK(errs.isEmpty());
    CHECK(plc.replayConsumed() == steps.size());
    const QList<QByteArray> req = plc.requestLog();   // 20261005 ZJH 实收请求
    REQUIRE(req.size() == steps.size());
    for (qsizetype i = 0; i < steps.size(); ++i) {
        INFO(("step " + std::to_string(i + 1) + ": " + FakePlc::printable(req[i]).toStdString()));
        CHECK(req[i] == steps[i].expectRequest);
    }
}

// 20261005 ZJH 按引擎的样子跑完一次 MMVA：下发 → 等到位（失败直接让用例停下）
void runMmva(BvLink& link, const Axis3& axisAbs, const Axis3* pPrev) {
    BvMmvaWait w;                                              // 20261005 ZJH 上下文
    REQUIRE(link.startMmva(axisAbs, pPrev, &w));               // 20261005 ZJH 下发
    while (link.waitMmva(&w, nullptr) == BvMmvaState::Waiting) {}   // 20261005 ZJH 分片等
    INFO(std::string(bvMmvaStateName(w.eState)));
    REQUIRE(w.eState == BvMmvaState::Arrived);
}

// 20261005 ZJH 回放用例的共同选项：MMVA 超时调到 3 s（帧不符时 FakePlc 停止应答，不让用例卡 30 s）
BvLinkOptions goldenOpts(int nBase, BvRegMode eMode, bool bCombined, BvUnitExp exp) {
    BvLinkOptions o;              // 20261005 ZJH 缺省
    o.nBaseAddr = nBase;          // 20261005 ZJH 基址
    o.eMode = eMode;              // 20261005 ZJH 字宽
    o.bCombined = bCombined;      // 20261005 ZJH 分体 / 合帧
    o.exp = exp;                  // 20261005 ZJH 生效指数
    o.nMmvaTimeoutMs = 3000;      // 20261005 ZJH 见函数注释
    return o;
}

}  // namespace

TEST_CASE("G1 基恩士 65 · 双字分体 · FCLB 标定 12 次 MMVA：发出的 65 帧与日志逐字节一致（S-FRM-06、05-AC-31、05-AC-02）") {
    const QList<FakePlc::ReplayStep> steps = {
        {QByteArrayLiteral("RDS DM00100.H 0014\r"), QByteArrayLiteral("0001 0000 000A 0000 0001 0000 0001 0000 0000 0000 0000 0000 0000 0000\r\n")},   // 20261005 ZJH 日志行 12645 / 12648
        {QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12651 / 12654
        {QByteArrayLiteral("RDS DM00114.H 0006\r"), QByteArrayLiteral("0000 0000 0000 0000 0000 0000\r\n")},   // 20261005 ZJH 日志行 12657 / 12660
        {QByteArrayLiteral("WRS DM00164.H 0006 0000 0000 0000 0000 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12663 / 12666
        {QByteArrayLiteral("WRS DM00152.H 0002 0003 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12669 / 12672
        {QByteArrayLiteral("WRS DM00150.H 0002 0001 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12675 / 12678
        {QByteArrayLiteral("RDS DM00100.H 0014\r"), QByteArrayLiteral("0001 0000 0003 0000 0000 0000 0001 0000 0000 0000 0000 0000 0000 0000\r\n")},   // 20261005 ZJH 日志行 12681 / 12684
        {QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12687 / 12690
        {QByteArrayLiteral("WRS DM00164.H 0006 1388 0000 EC78 FFFF 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12693 / 12696
        {QByteArrayLiteral("WRS DM00152.H 0002 0003 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12699 / 12702
        {QByteArrayLiteral("WRS DM00150.H 0002 0001 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12705 / 12708
        {QByteArrayLiteral("RDS DM00100.H 0014\r"), QByteArrayLiteral("0001 0000 0003 0000 0000 0000 0001 0000 0000 0000 0000 0000 0000 0000\r\n")},   // 20261005 ZJH 日志行 12711 / 12714
        {QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12717 / 12720
        {QByteArrayLiteral("WRS DM00164.H 0006 1388 0000 0000 0000 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12723 / 12726
        {QByteArrayLiteral("WRS DM00152.H 0002 0003 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12729 / 12732
        {QByteArrayLiteral("WRS DM00150.H 0002 0001 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12735 / 12738
        {QByteArrayLiteral("RDS DM00100.H 0014\r"), QByteArrayLiteral("0001 0000 0003 0000 0000 0000 0001 0000 0000 0000 0000 0000 0000 0000\r\n")},   // 20261005 ZJH 日志行 12741 / 12744
        {QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12747 / 12750
        {QByteArrayLiteral("WRS DM00164.H 0006 1388 0000 1388 0000 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12753 / 12756
        {QByteArrayLiteral("WRS DM00152.H 0002 0003 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12759 / 12762
        {QByteArrayLiteral("WRS DM00150.H 0002 0001 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12765 / 12768
        {QByteArrayLiteral("RDS DM00100.H 0014\r"), QByteArrayLiteral("0001 0000 0003 0000 0000 0000 0001 0000 0000 0000 0000 0000 0000 0000\r\n")},   // 20261005 ZJH 日志行 12771 / 12774
        {QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12777 / 12780
        {QByteArrayLiteral("WRS DM00164.H 0006 0000 0000 1388 0000 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12783 / 12786
        {QByteArrayLiteral("WRS DM00152.H 0002 0003 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12789 / 12792
        {QByteArrayLiteral("WRS DM00150.H 0002 0001 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12795 / 12798
        {QByteArrayLiteral("RDS DM00100.H 0014\r"), QByteArrayLiteral("0001 0000 0003 0000 0000 0000 0001 0000 0000 0000 0000 0000 0000 0000\r\n")},   // 20261005 ZJH 日志行 12801 / 12804
        {QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12807 / 12810
        {QByteArrayLiteral("WRS DM00164.H 0006 EC78 FFFF 1388 0000 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12813 / 12816
        {QByteArrayLiteral("WRS DM00152.H 0002 0003 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12819 / 12822
        {QByteArrayLiteral("WRS DM00150.H 0002 0001 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12825 / 12828
        {QByteArrayLiteral("RDS DM00100.H 0014\r"), QByteArrayLiteral("0001 0000 0003 0000 0000 0000 0001 0000 0000 0000 0000 0000 0000 0000\r\n")},   // 20261005 ZJH 日志行 12831 / 12834
        {QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12837 / 12840
        {QByteArrayLiteral("WRS DM00164.H 0006 EC78 FFFF 0000 0000 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12843 / 12846
        {QByteArrayLiteral("WRS DM00152.H 0002 0003 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12849 / 12852
        {QByteArrayLiteral("WRS DM00150.H 0002 0001 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12855 / 12858
        {QByteArrayLiteral("RDS DM00100.H 0014\r"), QByteArrayLiteral("0001 0000 0003 0000 0000 0000 0001 0000 0000 0000 0000 0000 0000 0000\r\n")},   // 20261005 ZJH 日志行 12861 / 12864
        {QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12867 / 12870
        {QByteArrayLiteral("WRS DM00164.H 0006 EC78 FFFF EC78 FFFF 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12873 / 12876
        {QByteArrayLiteral("WRS DM00152.H 0002 0003 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12879 / 12882
        {QByteArrayLiteral("WRS DM00150.H 0002 0001 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12885 / 12888
        {QByteArrayLiteral("RDS DM00100.H 0014\r"), QByteArrayLiteral("0001 0000 0003 0000 0000 0000 0001 0000 0000 0000 0000 0000 0000 0000\r\n")},   // 20261005 ZJH 日志行 12891 / 12894
        {QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12897 / 12900
        {QByteArrayLiteral("WRS DM00164.H 0006 0000 0000 EC78 FFFF 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12903 / 12906
        {QByteArrayLiteral("WRS DM00152.H 0002 0003 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12909 / 12912
        {QByteArrayLiteral("WRS DM00150.H 0002 0001 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12915 / 12918
        {QByteArrayLiteral("RDS DM00100.H 0014\r"), QByteArrayLiteral("0001 0000 0003 0000 0000 0000 0001 0000 0000 0000 0000 0000 0000 0000\r\n")},   // 20261005 ZJH 日志行 12921 / 12924
        {QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12927 / 12930
        {QByteArrayLiteral("WRS DM00164.H 0006 0000 0000 0000 0000 1F40 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12933 / 12936
        {QByteArrayLiteral("WRS DM00152.H 0002 0003 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12939 / 12942
        {QByteArrayLiteral("WRS DM00150.H 0002 0001 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12945 / 12948
        {QByteArrayLiteral("RDS DM00100.H 0014\r"), QByteArrayLiteral("0001 0000 0003 0000 0000 0000 0001 0000 0000 0000 0000 0000 0000 0000\r\n")},   // 20261005 ZJH 日志行 12951 / 12954
        {QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12957 / 12960
        {QByteArrayLiteral("WRS DM00164.H 0006 0000 0000 0000 0000 E0C0 FFFF\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12963 / 12966
        {QByteArrayLiteral("WRS DM00152.H 0002 0003 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12969 / 12972
        {QByteArrayLiteral("WRS DM00150.H 0002 0001 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12975 / 12978
        {QByteArrayLiteral("RDS DM00100.H 0014\r"), QByteArrayLiteral("0001 0000 0003 0000 0000 0000 0001 0000 0000 0000 0000 0000 0000 0000\r\n")},   // 20261005 ZJH 日志行 12981 / 12984
        {QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12987 / 12990
        {QByteArrayLiteral("WRS DM00164.H 0006 0000 0000 0000 0000 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12993 / 12996
        {QByteArrayLiteral("WRS DM00152.H 0002 0003 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 12999 / 13002
        {QByteArrayLiteral("WRS DM00150.H 0002 0001 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 13005 / 13008
        {QByteArrayLiteral("RDS DM00100.H 0014\r"), QByteArrayLiteral("0001 0000 0003 0000 0000 0000 0001 0000 0000 0000 0000 0000 0000 0000\r\n")},   // 20261005 ZJH 日志行 13011 / 13014
        {QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 13017 / 13020
        {QByteArrayLiteral("WRS DM00152.H 0004 000A 0000 0000 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 13023 / 13026
        {QByteArrayLiteral("WRS DM00150.H 0002 0001 0000\r"), QByteArrayLiteral("OK\r\n")},   // 20261005 ZJH 日志行 13029 / 13032
    };
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.setReplay(steps);
    auto pCh = makeChannel(plc, true);
    REQUIRE_MESSAGE(pCh->start(&strErr), strErr.toStdString());
    ChannelWordIo io(pCh.get());
    BvLink link(&io, goldenOpts(100, BvRegMode::DoubleWord, false, BvUnitExp{3, 3, 3, 0}));   // 20261005 ZJH WS0：B=DM100，3/3/3

    BvCommand cmd;
    REQUIRE(link.pollCommand(&cmd) == BvPollStatus::Command);   // 20261005 ZJH #1–#4：读块、清触发
    CHECK(cmd.eCmd == BvCmd::FCLB);
    CHECK(cmd.anP[0] == 1);   // 20261005 ZJH Mark 类型 1（对象）
    CHECK(cmd.anP[1] == 1);   // 20261005 ZJH 标定号 1
    Axis3 base;
    REQUIRE(link.readCurrentAxis(&base));   // 20261005 ZJH #5–#6：寄存器版 MNPS
    // 20261005 ZJH 12 个走位点（九宫格 + ±θ + 回零；XYD 发绝对计划点，日志 12663…12993）
    const std::vector<Axis3> vecPts = {
        {0, 0, 0}, {5, -5, 0}, {5, 0, 0}, {5, 5, 0}, {0, 5, 0}, {-5, 5, 0},
        {-5, 0, 0}, {-5, -5, 0}, {0, -5, 0}, {0, 0, 8}, {0, 0, -8}, {0, 0, 0},
    };
    for (const Axis3& p : vecPts) runMmva(link, p, nullptr);   // 20261005 ZJH 每次：轴位 → 码 → 触发 → 读到位 → 清触发
    REQUIRE(link.replyResult(BvCmd::FCLB, BvResultKind::Ok).bOk);   // 20261005 ZJH 结果块 [10, 0] → 触发

    checkReplay(plc, steps);
    // 20261005 ZJH 验收要点：没有任何一帧把 B+50 写回 0
    for (const QByteArray& r : plc.requestLog()) CHECK_FALSE(r.startsWith("WRS DM00150.H 0002 0000"));
    pCh->stop();
    plc.stop();
}

TEST_CASE("G2 三菱 MC 3E 二进制 34 · 双字分体 · FOBC + 拍完即对位（P5=1）+ 跨工位写：写序与字节逐笔一致（05-AC-03、05-AC-31）") {
    const QList<FakePlc::ReplayStep> steps = {
        {QByteArray::fromHex("500000FFFF03000C00100001040000C80000A80E00"), QByteArray::fromHex("D00000FFFF03001E000000010000001A0000000500000001000000000000000000000001000000")},   // 20261005 ZJH 日志行 2322 / 2325
        {QByteArray::fromHex("500000FFFF03001000100001140000C80000A8020000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 2328 / 2331
        {QByteArray::fromHex("500000FFFF03000C00100001040000D60000A80600"), QByteArray::fromHex("D00000FFFF03000E000000000000000000000000000000")},   // 20261005 ZJH 日志行 2334 / 2337
        {QByteArray::fromHex("500000FFFF03002000100001140000E80300A80A000200000001D8FFFF9AD5FFFF114B000063DEFFFF"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 2340 / 2343
        {QByteArray::fromHex("500000FFFF03001800100001140000080100A80600EF1300002B22000044130000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 2346 / 2349
        {QByteArray::fromHex("500000FFFF03001400100001140000FC0000A804001A00000000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 2352 / 2355
        {QByteArray::fromHex("500000FFFF03001000100001140000FA0000A8020001000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 2358 / 2361
    };
    FakePlc plc(FakePlc::Dialect::Mc3e);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.setReplay(steps);
    auto pCh = makeChannel(plc, false);
    REQUIRE_MESSAGE(pCh->start(&strErr), strErr.toStdString());
    ChannelWordIo io(pCh.get());
    BvLinkOptions o = goldenOpts(200, BvRegMode::DoubleWord, false, BvUnitExp{3, 3, 3, 0});   // 20261005 ZJH WS0 的 MC 通道：B=D200
    o.areas.nRwObjAddr = 1000;   // 20261005 ZJH RWObjAddr = D1000
    BvLink link(&io, o);

    BvCommand cmd;
    REQUIRE(link.pollCommand(&cmd) == BvPollStatus::Command);
    REQUIRE(cmd.eCmd == BvCmd::FOBC);
    CHECK(cmd.anP[0] == 5);   // 20261005 ZJH 位置码 4 = 全部
    CHECK(cmd.anP[1] == 1);   // 20261005 ZJH 起始候补 0
    const BvAlignAfterSearch after = bvDecodeAlignAfterSearch(cmd.anP[4], true);   // 20261005 ZJH P5 = 1
    CHECK(after.eType == BvAlignAfterSearchType::Absolute);
    CHECK(after.nOffsetIndex == 0);
    Axis3 base;
    REQUIRE(link.readCurrentAxis(&base));   // 20261005 ZJH 读 D214 起 6 个字
    BvFrame rwobj;   // 20261005 ZJH 跨工位区 [N=2, X0, Y0, X1, Y1]（X、Y 都乘 10^e_X，引擎算好的整数）
    REQUIRE(link.frameAbsoluteDwords(link.map().areas().nRwObjAddr, {2, -10239, -10854, 19217, -8605}, &rwobj));
    // 20261005 ZJH 写序：跨工位 → 轴位（B+64）→ 结果 [26, 0]（B+52）→ 触发（B+50）
    REQUIRE(link.replyResultWithAxis(BvCmd::FOBC, BvResultKind::Ok, Axis3{5.103, 8.747, 4.932}, {rwobj}).bOk);

    checkReplay(plc, steps);
    pCh->stop();
    plc.stop();
}

TEST_CASE("G3 三菱 MC 3E 二进制 · 双字合帧 · FCLB 中 12 次 MMVA（相对走位）：每次一帧写 10 个双字、P2…P5 为 0，结果 [1,10,0]") {
    const QList<FakePlc::ReplayStep> steps = {
        {QByteArray::fromHex("500000FFFF03000C00100001040000640000A81400"), QByteArray::fromHex("D00000FFFF03002A000000010000000A0000000100000001000000000000000000000000000000000000000000000000000000")},   // 20261005 ZJH 日志行 72 / 75
        {QByteArray::fromHex("500000FFFF03001000100001140000640000A8020000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 78 / 81
        {QByteArray::fromHex("500000FFFF03003400100001140000960000A8140001000000030000000000000000000000000000000000000000000000000000000000000000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 84 / 87
        {QByteArray::fromHex("500000FFFF03000C00100001040000640000A81400"), QByteArray::fromHex("D00000FFFF03002A00000001000000030000000000000001000000000000000000000000000000000000000000000000000000")},   // 20261005 ZJH 日志行 90 / 93
        {QByteArray::fromHex("500000FFFF03001000100001140000640000A8020000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 96 / 99
        {QByteArray::fromHex("500000FFFF03003400100001140000960000A81400010000000300000000000000000000000000000000000000000000008813000078ECFFFF00000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 102 / 105
        {QByteArray::fromHex("500000FFFF03000C00100001040000640000A81400"), QByteArray::fromHex("D00000FFFF03002A000000010000000300000000000000010000000000000000000000000000008813000078ECFFFF00000000")},   // 20261005 ZJH 日志行 108 / 111
        {QByteArray::fromHex("500000FFFF03001000100001140000640000A8020000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 114 / 117
        {QByteArray::fromHex("500000FFFF03003400100001140000960000A8140001000000030000000000000000000000000000000000000000000000000000008813000000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 120 / 123
        {QByteArray::fromHex("500000FFFF03000C00100001040000640000A81400"), QByteArray::fromHex("D00000FFFF03002A00000001000000030000000000000001000000000000000000000000000000000000008813000000000000")},   // 20261005 ZJH 日志行 126 / 129
        {QByteArray::fromHex("500000FFFF03001000100001140000640000A8020000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 132 / 135
        {QByteArray::fromHex("500000FFFF03003400100001140000960000A8140001000000030000000000000000000000000000000000000000000000000000008813000000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 138 / 141
        {QByteArray::fromHex("500000FFFF03000C00100001040000640000A81400"), QByteArray::fromHex("D00000FFFF03002A00000001000000030000000000000001000000000000000000000000000000000000008813000000000000")},   // 20261005 ZJH 日志行 144 / 147
        {QByteArray::fromHex("500000FFFF03001000100001140000640000A8020000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 150 / 153
        {QByteArray::fromHex("500000FFFF03003400100001140000960000A814000100000003000000000000000000000000000000000000000000000078ECFFFF0000000000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 156 / 159
        {QByteArray::fromHex("500000FFFF03000C00100001040000640000A81400"), QByteArray::fromHex("D00000FFFF03002A0000000100000003000000000000000100000000000000000000000000000078ECFFFF0000000000000000")},   // 20261005 ZJH 日志行 162 / 165
        {QByteArray::fromHex("500000FFFF03001000100001140000640000A8020000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 168 / 171
        {QByteArray::fromHex("500000FFFF03003400100001140000960000A814000100000003000000000000000000000000000000000000000000000078ECFFFF0000000000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 174 / 177
        {QByteArray::fromHex("500000FFFF03000C00100001040000640000A81400"), QByteArray::fromHex("D00000FFFF03002A0000000100000003000000000000000100000000000000000000000000000078ECFFFF0000000000000000")},   // 20261005 ZJH 日志行 180 / 183
        {QByteArray::fromHex("500000FFFF03001000100001140000640000A8020000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 186 / 189
        {QByteArray::fromHex("500000FFFF03003400100001140000960000A81400010000000300000000000000000000000000000000000000000000000000000078ECFFFF00000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 192 / 195
        {QByteArray::fromHex("500000FFFF03000C00100001040000640000A81400"), QByteArray::fromHex("D00000FFFF03002A000000010000000300000000000000010000000000000000000000000000000000000078ECFFFF00000000")},   // 20261005 ZJH 日志行 198 / 201
        {QByteArray::fromHex("500000FFFF03001000100001140000640000A8020000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 204 / 207
        {QByteArray::fromHex("500000FFFF03003400100001140000960000A81400010000000300000000000000000000000000000000000000000000000000000078ECFFFF00000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 210 / 213
        {QByteArray::fromHex("500000FFFF03000C00100001040000640000A81400"), QByteArray::fromHex("D00000FFFF03002A000000010000000300000000000000010000000000000000000000000000000000000078ECFFFF00000000")},   // 20261005 ZJH 日志行 216 / 219
        {QByteArray::fromHex("500000FFFF03001000100001140000640000A8020000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 222 / 225
        {QByteArray::fromHex("500000FFFF03003400100001140000960000A8140001000000030000000000000000000000000000000000000000000000881300000000000000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 228 / 231
        {QByteArray::fromHex("500000FFFF03000C00100001040000640000A81400"), QByteArray::fromHex("D00000FFFF03002A00000001000000030000000000000001000000000000000000000000000000881300000000000000000000")},   // 20261005 ZJH 日志行 234 / 237
        {QByteArray::fromHex("500000FFFF03001000100001140000640000A8020000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 240 / 243
        {QByteArray::fromHex("500000FFFF03003400100001140000960000A8140001000000030000000000000000000000000000000000000000000000000000008813000088130000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 246 / 249
        {QByteArray::fromHex("500000FFFF03000C00100001040000640000A81400"), QByteArray::fromHex("D00000FFFF03002A00000001000000030000000000000001000000000000000000000000000000000000008813000088130000")},   // 20261005 ZJH 日志行 252 / 255
        {QByteArray::fromHex("500000FFFF03001000100001140000640000A8020000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 258 / 261
        {QByteArray::fromHex("500000FFFF03003400100001140000960000A81400010000000300000000000000000000000000000000000000000000000000000000000000F0D8FFFF"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 264 / 267
        {QByteArray::fromHex("500000FFFF03000C00100001040000640000A81400"), QByteArray::fromHex("D00000FFFF03002A000000010000000300000000000000010000000000000000000000000000000000000000000000F0D8FFFF")},   // 20261005 ZJH 日志行 270 / 273
        {QByteArray::fromHex("500000FFFF03001000100001140000640000A8020000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 276 / 279
        {QByteArray::fromHex("500000FFFF03003400100001140000960000A8140001000000030000000000000000000000000000000000000000000000000000000000000088130000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 282 / 285
        {QByteArray::fromHex("500000FFFF03000C00100001040000640000A81400"), QByteArray::fromHex("D00000FFFF03002A00000001000000030000000000000001000000000000000000000000000000000000000000000088130000")},   // 20261005 ZJH 日志行 288 / 291
        {QByteArray::fromHex("500000FFFF03001000100001140000640000A8020000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 294 / 297
        {QByteArray::fromHex("500000FFFF03001800100001140000960000A80600010000000A00000000000000"), QByteArray::fromHex("D00000FFFF030002000000")},   // 20261005 ZJH 日志行 300 / 303
    };
    FakePlc plc(FakePlc::Dialect::Mc3e);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.setReplay(steps);
    auto pCh = makeChannel(plc, false);
    REQUIRE_MESSAGE(pCh->start(&strErr), strErr.toStdString());
    ChannelWordIo io(pCh.get());
    BvLink link(&io, goldenOpts(100, BvRegMode::DoubleWord, true, BvUnitExp{3, 3, 3, 0}));   // 20261005 ZJH WS1：B=D100，合帧

    BvCommand cmd;
    REQUIRE(link.pollCommand(&cmd) == BvPollStatus::Command);   // 20261005 ZJH 读 D100 起 20 个字 → 清触发
    REQUIRE(cmd.eCmd == BvCmd::FCLB);
    REQUIRE(cmd.bHasAxis);   // 20261005 ZJH 合帧：用块尾轴位，不再读 B+14
    // 20261005 ZJH 标定走位（相对模式，C-15）：日志里的载荷是逐点增量；这里按绝对计划点 + 前一位置下发，由 BvLink 算差
    const std::vector<Axis3> vecPts = {
        {0, 0, 0}, {5, -5, 0}, {5, 0, 0}, {5, 5, 0}, {0, 5, 0}, {-5, 5, 0},
        {-5, 0, 0}, {-5, -5, 0}, {0, -5, 0}, {0, 0, 5}, {0, 0, -5}, {0, 0, 0},
    };
    Axis3 prev = cmd.axis;   // 20261005 ZJH 起点 = 指令自带轴位 (0, 0, 0)
    for (const Axis3& p : vecPts) {
        runMmva(link, p, &prev);   // 20261005 ZJH 载荷 = p − prev
        prev = p;
    }
    REQUIRE(link.replyResult(BvCmd::FCLB, BvResultKind::Ok).bOk);   // 20261005 ZJH 合帧结果 D150 起 [1, 10, 0]，没有单独的触发帧

    checkReplay(plc, steps);
    pCh->stop();
    plc.stop();
}

TEST_CASE("G4 单字合帧 · FTGT 拍完即对位（绝对目标、缺省指数 4/4/5）：B+20 起一帧 12 个单字（基恩士帧）") {
    const QList<FakePlc::ReplayStep> steps = {
        // 20261005 ZJH PLC 块：[触发, 6(FTGT 单字码), P1=1, P2, P3, P4=1, 当前轴位 0…]
        {QByteArrayLiteral("RDS DM00100.H 0012\r"),
         QByteArrayLiteral("0001 0006 0001 0000 0000 0001 0000 0000 0000 0000 0000 0000\r\n")},
        // 20261005 ZJH 单字模式清触发：1 个字
        {QByteArrayLiteral("WRS DM00100.H 0001 0000\r"), QByteArrayLiteral("OK\r\n")},
        // 20261005 ZJH [1, 6, 1, 0, 0, 0, −7616, 1, −15000, −1, 12345, 0]：第 7–12 个字 E240 0001 C568 FFFF 3039 0000
        {QByteArrayLiteral("WRS DM00120.H 0012 0001 0006 0001 0000 0000 0000 E240 0001 C568 FFFF 3039 0000\r"),
         QByteArrayLiteral("OK\r\n")},
    };
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.setReplay(steps);
    auto pCh = makeChannel(plc, true);
    REQUIRE_MESSAGE(pCh->start(&strErr), strErr.toStdString());
    ChannelWordIo io(pCh.get());
    BvLink link(&io, goldenOpts(100, BvRegMode::SingleWord, true, BvUnitExp{4, 4, 5, 0}));

    BvCommand cmd;
    REQUIRE(link.pollCommand(&cmd) == BvPollStatus::Command);
    REQUIRE(cmd.eCmd == BvCmd::FTGT);
    const BvAlignAfterSearch after = bvDecodeAlignAfterSearch(cmd.anP[3], true);   // 20261005 ZJH FTGT 的 P4
    CHECK(after.eType == BvAlignAfterSearchType::Absolute);
    REQUIRE(link.replyResultWithAxis(BvCmd::FTGT, BvResultKind::Ok, Axis3{12.3456, -1.5, 0.12345}).bOk);

    checkReplay(plc, steps);
    pCh->stop();
    plc.stop();
}

TEST_CASE("G5 FACO（缺省指数 4/4/5）三种形态：双字分体 B+64 → B+52 → B+50；双字合帧一帧 10 个；单字合帧一帧 12 个") {
    struct Variant {
        const char* pszName;                     // 20261005 ZJH 形态名
        BvRegMode eMode;                         // 20261005 ZJH 字宽
        bool bCombined;                          // 20261005 ZJH 合帧
        QList<FakePlc::ReplayStep> steps;        // 20261005 ZJH 期望帧
    };
    const QByteArray ok = QByteArrayLiteral("OK\r\n");   // 20261005 ZJH 写应答
    const std::vector<Variant> vecVariants = {
        {"dword split", BvRegMode::DoubleWord, false, {
            {QByteArrayLiteral("RDS DM00100.H 0014\r"),
             QByteArrayLiteral("0001 0000 001E 0000 0001 0000 0000 0000 0000 0000 0000 0000 0000 0000\r\n")},
            {QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r"), ok},
            {QByteArrayLiteral("WRS DM00164.H 0006 007B 0000 EC78 FFFF 03E8 0000\r"), ok},
            {QByteArrayLiteral("WRS DM00152.H 0004 001E 0000 0000 0000\r"), ok},
            {QByteArrayLiteral("WRS DM00150.H 0002 0001 0000\r"), ok}}},
        {"dword combined", BvRegMode::DoubleWord, true, {
            {QByteArrayLiteral("RDS DM00100.H 0020\r"),
             QByteArrayLiteral("0001 0000 001E 0000 0001 0000 0000 0000 0000 0000 0000 0000 0000 0000 0000 0000 0000 0000 0000 0000\r\n")},
            {QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r"), ok},
            {QByteArrayLiteral("WRS DM00150.H 0020 0001 0000 001E 0000 0000 0000 0000 0000 0000 0000 0000 0000 0000 0000 007B 0000 EC78 FFFF 03E8 0000\r"), ok}}},
        {"word combined", BvRegMode::SingleWord, true, {
            {QByteArrayLiteral("RDS DM00100.H 0012\r"),
             QByteArrayLiteral("0001 000D 0001 0000 0000 0000 0000 0000 0000 0000 0000 0000\r\n")},
            {QByteArrayLiteral("WRS DM00100.H 0001 0000\r"), ok},
            {QByteArrayLiteral("WRS DM00120.H 0012 0001 000D 0001 0000 0000 0000 007B 0000 EC78 FFFF 03E8 0000\r"), ok}}},
    };
    for (const Variant& v : vecVariants) {
        INFO(std::string(v.pszName));
        FakePlc plc(FakePlc::Dialect::PcLink);
        QString strErr;
        REQUIRE(plc.listen(&strErr));
        plc.setReplay(v.steps);
        auto pCh = makeChannel(plc, true);
        REQUIRE_MESSAGE(pCh->start(&strErr), strErr.toStdString());
        ChannelWordIo io(pCh.get());
        BvLink link(&io, goldenOpts(100, v.eMode, v.bCombined, BvUnitExp{4, 4, 5, 0}));
        BvCommand cmd;
        REQUIRE(link.pollCommand(&cmd) == BvPollStatus::Command);
        REQUIRE(cmd.eCmd == BvCmd::FACO);
        // 20261005 ZJH 平台偏移 Δ=(0.0123 mm, −0.5 mm, 0.01°)：123（122.99999…+0.5 截断）、−5000、1000
        REQUIRE(link.replyResultWithAxis(BvCmd::FACO, BvResultKind::Ok, Axis3{0.0123, -0.5, 0.01}).bOk);
        checkReplay(plc, v.steps);
        pCh->stop();
        plc.stop();
    }
}

TEST_CASE("G6 反例：MMVA 的 ±50000 必须是 6 个字的双字帧，绝不出现 16 位三值（`WRS DM00164.H 0003 …`），S-FRM-06") {
    const QByteArray ok = QByteArrayLiteral("OK\r\n");   // 20261005 ZJH 写应答
    const QList<FakePlc::ReplayStep> steps = {
        {QByteArrayLiteral("WRS DM00164.H 0006 C350 0000 3CB0 FFFF 0000 0000\r"), ok},   // 20261005 ZJH 05 §12 G6 的正确写法
        {QByteArrayLiteral("WRS DM00152.H 0002 0003 0000\r"), ok},
        {QByteArrayLiteral("WRS DM00150.H 0002 0001 0000\r"), ok},
    };
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.setReplay(steps);
    auto pCh = makeChannel(plc, true);
    REQUIRE_MESSAGE(pCh->start(&strErr), strErr.toStdString());
    ChannelWordIo io(pCh.get());
    BvLink link(&io, goldenOpts(100, BvRegMode::DoubleWord, false, BvUnitExp{3, 3, 3, 0}));
    BvMmvaWait w;
    REQUIRE(link.startMmva(Axis3{50, -50, 0}, nullptr, &w));   // 20261005 ZJH 只看下发三帧
    checkReplay(plc, steps);
    for (const QByteArray& r : plc.requestLog()) {
        CHECK_FALSE(r.contains("DM00164.H 0003"));   // 20261005 ZJH 16 位三值的旧帧
    }
    pCh->stop();
    plc.stop();
    // 20261005 ZJH 单字模式同样按 32 位写（B+26 起 6 个字），不是 3 个字
    BvLinkOptions os = goldenOpts(100, BvRegMode::SingleWord, false, BvUnitExp{3, 3, 3, 0});
    BvFrame f;
    BvLink sw(nullptr, os);
    REQUIRE(sw.frameMovePos(Axis3{50, -50, 0}, true, &f));
    CHECK(f.nAddr == 126);
    CHECK(f.vecWords.size() == 6);
}

// ============================================================================
// 20261006 ZJH P2-2c 单字模式 golden（【推算】：05 §12 只有 G4 / G5 两个单字样本，下面按 05 §3.2 / §3.4 / §6.5 / §7.4 与 XYD.cpp 的单字分支推算，
// 帧形与字序待 QF-05 单字现场抓包确认；单字 MMVA 一律 32 位，不得出现 G6 式 16 位三值）
// ============================================================================

TEST_CASE("G4b 单字分体 · 基恩士 65 · FCLB 两点 MMVA【推算】：读块 6 个字、清触发 1 个字、读轴 B+6、MMVA B+26 六个字 → B+21 [10] → B+20 [1]、"
          "到位 [1,10,1]、结果 B+21 [5,1] + 触发；没有任何 16 位三值的轴位帧") {
    const QByteArray ok = QByteArrayLiteral("OK\r\n");   // 20261006 ZJH 写应答
    const QByteArray arrive = QByteArrayLiteral("0001 000A 0001 0001 0000 0000\r\n");   // 20261006 ZJH PLC 到位：[1, 10, 1]（P2 = 1 是上一条残留）
    const QList<FakePlc::ReplayStep> steps = {
        {QByteArrayLiteral("RDS DM00100.H 0006\r"), QByteArrayLiteral("0001 0005 0001 0001 0000 0000\r\n")},   // 20261006 ZJH FCLB 单字码 5，P1=1、P2=1
        {QByteArrayLiteral("WRS DM00100.H 0001 0000\r"), ok},                                                    // 20261006 ZJH 清 PLC 触发：1 个字
        {QByteArrayLiteral("RDS DM00106.H 0006\r"), QByteArrayLiteral("0000 0000 0000 0000 0000 0000\r\n")},   // 20261006 ZJH 寄存器版 MNPS：B+6 起 3 个 32 位
        {QByteArrayLiteral("WRS DM00126.H 0006 0000 0000 0000 0000 0000 0000\r"), ok},                          // 20261006 ZJH MMVA 第 0 点：B+26 三个 32 位
        {QByteArrayLiteral("WRS DM00121.H 0001 000A\r"), ok},                                                    // 20261006 ZJH B+21 = 10（MMVA 单字码）
        {QByteArrayLiteral("WRS DM00120.H 0001 0001\r"), ok},                                                    // 20261006 ZJH B+20 = 1
        {QByteArrayLiteral("RDS DM00100.H 0006\r"), arrive},                                                     // 20261006 ZJH 到位
        {QByteArrayLiteral("WRS DM00100.H 0001 0000\r"), ok},                                                    // 20261006 ZJH 清触发
        {QByteArrayLiteral("WRS DM00126.H 0006 1388 0000 EC78 FFFF 0000 0000\r"), ok},                          // 20261006 ZJH MMVA 第 1 点 (5, −5, 0)
        {QByteArrayLiteral("WRS DM00121.H 0001 000A\r"), ok},
        {QByteArrayLiteral("WRS DM00120.H 0001 0001\r"), ok},
        {QByteArrayLiteral("RDS DM00100.H 0006\r"), arrive},
        {QByteArrayLiteral("WRS DM00100.H 0001 0000\r"), ok},
        {QByteArrayLiteral("WRS DM00121.H 0002 0005 0001\r"), ok},                                               // 20261006 ZJH 结果块 [5, 1]（单字成功码 1）
        {QByteArrayLiteral("WRS DM00120.H 0001 0001\r"), ok},                                                    // 20261006 ZJH 视觉触发
    };
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.setReplay(steps);
    auto pCh = makeChannel(plc, true);
    REQUIRE_MESSAGE(pCh->start(&strErr), strErr.toStdString());
    ChannelWordIo io(pCh.get());
    BvLink link(&io, goldenOpts(100, BvRegMode::SingleWord, false, BvUnitExp{3, 3, 3, 0}));
    BvCommand cmd;
    REQUIRE(link.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(cmd.eCmd == BvCmd::FCLB);
    CHECK(cmd.nParamCount == 4);
    Axis3 base;
    REQUIRE(link.readCurrentAxis(&base));
    runMmva(link, Axis3{0, 0, 0}, nullptr);
    runMmva(link, Axis3{5, -5, 0}, nullptr);
    REQUIRE(link.replyResult(BvCmd::FCLB, BvResultKind::Ok).bOk);
    checkReplay(plc, steps);
    for (const QByteArray& r : plc.requestLog()) {
        CHECK_FALSE(r.contains("DM00126.H 0003"));   // 20261006 ZJH G6 反例：单字 MMVA 也不是 16 位三值
        CHECK_FALSE(r.startsWith("WRS DM00120.H 0001 0000"));   // 20261006 ZJH 视觉从不把 B+20 写回 0（S-HSK-05）
    }
    pCh->stop();
    plc.stop();
}

TEST_CASE("G4c 单字合帧 · 三菱 MC 3E 二进制 · FCLB 一点 MMVA【推算】：读 D100 起 12 个字；MMVA 一帧 D120 起 12 个字 [1,10,0×4,XL,XH,YL,YH,DL,DH]（字内小端）；"
          "结果一帧 D120 起 [1,5,1]、没有单独的触发帧") {
    const QByteArray okW = QByteArray::fromHex("D00000FFFF030002000000");                       // 20261006 ZJH 写应答（结束码 0）
    const QByteArray rd = QByteArray::fromHex("500000FFFF03000C00100001040000640000A80C00");    // 20261006 ZJH 读 D100 起 12 个字
    const QByteArray clr = QByteArray::fromHex("500000FFFF03000E00100001140000640000A801000000");   // 20261006 ZJH 写 D100 = 0（1 个字，长度 12+2）
    const QList<FakePlc::ReplayStep> steps = {
        // 20261006 ZJH PLC 块 [1, 5(FCLB), 1, 1, 0, 0, 轴位 0…]：应答长度 2 + 24 = 0x1A
        {rd, QByteArray::fromHex("D00000FFFF0300" "1A00"     // 20261006 ZJH 应答头 + 长度（2 + 24）
                                 "0000"                      // 20261006 ZJH 结束码 0
                                 "0100" "0500" "0100" "0100" "0000" "0000"   // 20261006 ZJH 触发、码、P1..P4
                                 "0000" "0000" "0000" "0000" "0000" "0000")},   // 20261006 ZJH 块尾轴位 0, 0, 0
        {clr, okW},
        // 20261006 ZJH MMVA 合帧：D120（0x78）起 12 个字，长度 12 + 24 = 0x24；X = 5000 → 88 13 00 00，Y = −5000 → 78 EC FF FF
        {QByteArray::fromHex("500000FFFF0300" "2400" "1000" "0114" "0000" "780000" "A8" "0C00"   // 20261006 ZJH 请求头
                             "0100" "0A00" "0000" "0000" "0000" "0000"                          // 20261006 ZJH [1, 10, 0, 0, 0, 0]
                             "8813" "0000" "78EC" "FFFF" "0000" "0000"),                        // 20261006 ZJH X、Y、D 各 32 位低字在前
         okW},
        // 20261006 ZJH 到位：[1, 10, 1, 1, 0, 0, 块尾回显当前轴位]
        {rd, QByteArray::fromHex("D00000FFFF0300" "1A00" "0000"
                                 "0100" "0A00" "0100" "0100" "0000" "0000"
                                 "8813" "0000" "78EC" "FFFF" "0000" "0000")},
        {clr, okW},
        // 20261006 ZJH 合帧结果：D120 起 [1, 5, 1]（3 个字，长度 12 + 6 = 0x12）
        {QByteArray::fromHex("500000FFFF0300" "1200" "1000" "0114" "0000" "780000" "A8" "0300" "0100" "0500" "0100"), okW},
    };
    FakePlc plc(FakePlc::Dialect::Mc3e);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.setReplay(steps);
    auto pCh = makeChannel(plc, false);
    REQUIRE_MESSAGE(pCh->start(&strErr), strErr.toStdString());
    ChannelWordIo io(pCh.get());
    BvLink link(&io, goldenOpts(100, BvRegMode::SingleWord, true, BvUnitExp{3, 3, 3, 0}));
    BvCommand cmd;
    REQUIRE(link.pollCommand(&cmd) == BvPollStatus::Command);
    REQUIRE(cmd.eCmd == BvCmd::FCLB);
    CHECK(cmd.bHasAxis);                                        // 20261006 ZJH 合帧：块尾 6 个字是轴位
    runMmva(link, Axis3{5, -5, 0}, nullptr);
    REQUIRE(link.replyResult(BvCmd::FCLB, BvResultKind::Ok).bOk);
    checkReplay(plc, steps);
    pCh->stop();
    plc.stop();
}

TEST_CASE("G4d X-27 单字分体 · FACO 一次对位精度未达【推算】：B+26 偏差（G5 的值）→ B+20 [1, 13, 3] → B+20 再写一次 1（BV 照抄两次触发）") {
    const QByteArray ok = QByteArrayLiteral("OK\r\n");   // 20261006 ZJH 写应答
    const QList<FakePlc::ReplayStep> steps = {
        {QByteArrayLiteral("RDS DM00100.H 0006\r"), QByteArrayLiteral("0001 000D 0001 0000 0000 0000\r\n")},   // 20261006 ZJH FACO 单字码 13
        {QByteArrayLiteral("WRS DM00100.H 0001 0000\r"), ok},
        {QByteArrayLiteral("WRS DM00126.H 0006 007B 0000 EC78 FFFF 03E8 0000\r"), ok},   // 20261006 ZJH 偏差 123 / −5000 / 1000（指数 4/4/5）
        {QByteArrayLiteral("WRS DM00120.H 0003 0001 000D 0003\r"), ok},                 // 20261006 ZJH FACOOver：[1, 13, 3]（帧自带触发）
        {QByteArrayLiteral("WRS DM00120.H 0001 0001\r"), ok},                           // 20261006 ZJH 分体调用方又写一次触发
    };
    FakePlc plc(FakePlc::Dialect::PcLink);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    plc.setReplay(steps);
    auto pCh = makeChannel(plc, true);
    REQUIRE_MESSAGE(pCh->start(&strErr), strErr.toStdString());
    ChannelWordIo io(pCh.get());
    BvLink link(&io, goldenOpts(100, BvRegMode::SingleWord, false, BvUnitExp{4, 4, 5, 0}));
    BvCommand cmd;
    REQUIRE(link.pollCommand(&cmd) == BvPollStatus::Command);
    REQUIRE(cmd.eCmd == BvCmd::FACO);
    BvFrame mp;
    REQUIRE(link.frameMovePos(Axis3{0.0123, -0.5, 0.01}, true, &mp));
    REQUIRE(link.replyResult(BvCmd::FACO, BvResultKind::PrecisionRetry, {mp}).bOk);
    checkReplay(plc, steps);
    pCh->stop();
    plc.stop();
}

// ============================================================================
// 20261005 ZJH P1-2 评审修正：BvLink 经真通道（MasterChannel + FakePlc）的叠加行为（R1 / R3）
// ============================================================================

namespace {

// 20261005 ZJH 接到 FakePlc 的 BV 口径通道：TCP + 上位链路（65 / 62）或 UDP + MC 3E（36）；时限 200 ms 让超时用例跑得快
std::unique_ptr<MasterChannel> makeBvChannel(FakePlc& plc, bool bUdp, bool bKeepLink,
                                             quartz::comm::KeyencePcLinkBvOptions pcOpts = quartz::comm::KeyencePcLinkBvOptions()) {
    MasterChannelOptions o;                                                  // 20261005 ZJH 通道选项
    o.nRequestTimeoutMs = 200;                                               // 20261005 ZJH 请求时限
    o.nReconnectIntervalMs = 1500;                                           // 20261005 ZJH BV 心跳周期（断链后 1.5 s 才重连）
    o.bKeepLinkOnTimeout = bKeepLink;                                        // 20261005 ZJH 评审 R1：超时不断链
    o.strAddrPrefix = bUdp ? QStringLiteral("D") : QStringLiteral("DM");     // 20261005 ZJH 区
    std::unique_ptr<quartz::comm::ITransport> pTr;                           // 20261005 ZJH 传输
    std::unique_ptr<quartz::comm::IProtocol> pProto;                         // 20261005 ZJH 协议
    if (bUdp) {
        pTr = std::make_unique<quartz::comm::UdpTransport>(QStringLiteral("127.0.0.1"), plc.port(), 1000);
        pProto = std::make_unique<quartz::comm::MitsubishiMc3e>();
    } else {
        pTr = std::make_unique<quartz::comm::TcpClientTransport>(QStringLiteral("127.0.0.1"), plc.port(), 1000);
        pProto = std::make_unique<quartz::comm::KeyencePcLinkBv>(pcOpts);
    }
    return std::make_unique<MasterChannel>(QStringLiteral("bv_e2e"), std::move(pTr), std::move(pProto), o);
}

// 20261005 ZJH 脚本 PLC（双字分体，B=100）：视觉写 B+50=1 且 B+52==3（MMVA）时，nArriveMs 后在自己的块写 [1, 3, 0]（到位成功）
void armMmvaScript(FakePlc& plc, int nArriveMs) {
    FakePlc* pPlc = &plc;   // 20261005 ZJH 钩子里改寄存器
    plc.setWriteHook([pPlc, nArriveMs](int nAddr, const QVector<quint16>& words) {
        if (nAddr != 150 || words.isEmpty() || words[0] != 1) return;   // 20261005 ZJH 只看视觉触发 B+50=1
        if (pPlc->peek(152, 1).value(0) != 3) return;                     // 20261005 ZJH 不是 MMVA 不动
        pPlc->pokeAfter(nArriveMs, 100, {1, 0, 3, 0, 0, 0});              // 20261005 ZJH 走位后到位
    });
}

// 20261005 ZJH 请求原文里有几条等于 strFrame（上位链路是文本帧）
int countRequests(const FakePlc& plc, const QByteArray& strFrame) {
    int n = 0;   // 20261005 ZJH 计数
    for (const QByteArray& r : plc.requestLog()) {
        if (r == strFrame) ++n;
    }
    return n;
}

}  // namespace

TEST_CASE("S-MV-02 评审 R1 真链路：等到位期间一笔读超时，超时不断链的通道上下一笔照常读、最终到位且只清一次 B+0（TCP 65 / UDP 36）") {
    for (bool bUdp : {false, true}) {
        INFO((std::string(bUdp ? "UDP + MC 3E" : "TCP + PC-Link(BV)")));
        FakePlc plc(bUdp ? FakePlc::Dialect::Mc3e : FakePlc::Dialect::PcLink, 512);
        QString strErr;
        REQUIRE(bUdp ? plc.listenUdp(&strErr) : plc.listen(&strErr));
        armMmvaScript(plc, 30);
        plc.failNth(4, FakePlc::FailKind::Silent);   // 20261005 ZJH 下发三帧之后的第 1 笔到位读：PLC 不应答（真实超时）
        auto pCh = makeBvChannel(plc, bUdp, true);
        REQUIRE_MESSAGE(pCh->start(&strErr), strErr.toStdString());
        ChannelWordIo io(pCh.get());
        BvLink link(&io, goldenOpts(100, BvRegMode::DoubleWord, false, BvUnitExp{3, 3, 3, 0}));
        BvMmvaWait w;
        REQUIRE(link.startMmva(Axis3{1, 2, 3}, nullptr, &w));
        std::atomic<bool> bStop{false};
        while (link.waitMmva(&w, &bStop) == BvMmvaState::Waiting) {}
        INFO(std::string(bvMmvaStateName(w.eState)));
        CHECK(w.eState == BvMmvaState::Arrived);          // 20261005 ZJH BV 同样继续等、到位完成（VA.cpp:40083-40104）
        CHECK(w.nPolls == 2);                             // 20261005 ZJH 第 1 笔超时，第 2 笔读到到位
        CHECK(plc.requestCount() == 6);                   // 20261005 ZJH 三帧下发 + 两笔读 + 一笔清零
        CHECK(plc.peek(100, 2) == QVector<quint16>({0, 0}));   // 20261005 ZJH B+0 已清
        CHECK(plc.connectionCount() == 1);                // 20261005 ZJH 没有重连
        CHECK(pCh->retryCount() == 0);
        if (!bUdp) {
            CHECK(countRequests(plc, QByteArrayLiteral("WRS DM00100.H 0002 0000 0000\r")) == 1);   // 20261005 ZJH 只清一次
        }
        pCh->stop();
        plc.setWriteHook(nullptr);
        plc.stop();
    }
}

TEST_CASE("S-MV-02 评审 R1 真链路对照：通道不开「超时不断链」时，一笔读超时就让 MMVA 判 LinkDown（BV 口径通道必须打开它）") {
    FakePlc plc(FakePlc::Dialect::PcLink, 512);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    armMmvaScript(plc, 30);
    plc.failNth(4, FakePlc::FailKind::Silent);
    auto pCh = makeBvChannel(plc, false, false);
    REQUIRE_MESSAGE(pCh->start(&strErr), strErr.toStdString());
    ChannelWordIo io(pCh.get());
    BvLink link(&io, goldenOpts(100, BvRegMode::DoubleWord, false, BvUnitExp{3, 3, 3, 0}));
    BvMmvaWait w;
    REQUIRE(link.startMmva(Axis3{1, 2, 3}, nullptr, &w));
    while (link.waitMmva(&w, nullptr) == BvMmvaState::Waiting) {}
    CHECK(w.eState == BvMmvaState::LinkDown);   // 20261005 ZJH 超时当场断链 → 下一笔读快速失败 → MMVA 失败（评审 R1 描述的缺陷）
    CHECK(plc.peek(100, 2) == QVector<quint16>({1, 0}));   // 20261005 ZJH 没清 B+0
    pCh->stop();
    plc.setWriteHook(nullptr);
    plc.stop();
}

TEST_CASE("S-FRM-02 评审 R3 真链路：串口 62 口径下 MMVA 等到位读收到 E1 不补 CR、照样等到超时；轮询读指令块收到 E1 才补 CR") {
    FakePlc plc(FakePlc::Dialect::PcLink, 512);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    quartz::comm::KeyencePcLinkBvOptions pc;   // 20261005 ZJH 协议号 62 的形态（这里用 TCP 承载，帧与串口相同）
    pc.bOpenLinkOnE1 = true;
    auto pCh = makeBvChannel(plc, false, true, pc);
    REQUIRE_MESSAGE(pCh->start(&strErr), strErr.toStdString());
    ChannelWordIo io(pCh.get());
    BvLinkOptions o = goldenOpts(100, BvRegMode::DoubleWord, false, BvUnitExp{3, 3, 3, 0});
    o.nMmvaTimeoutMs = 150;                    // 20261005 ZJH 生产 30 s，用例调短
    BvLink link(&io, o);
    BvMmvaWait w;
    REQUIRE(link.startMmva(Axis3{1, 2, 3}, nullptr, &w));
    plc.setLinkClosed(true);                   // 20261005 ZJH 下发之后 PLC 重启：此后除 CR 外一律回 E1
    while (link.waitMmva(&w, nullptr) == BvMmvaState::Waiting) {}
    CHECK(w.eState == BvMmvaState::TimedOut);  // 20261005 ZJH E1 只算「这一轮没读到」，等满上限（X-60：不清 B+0）
    CHECK(w.nPolls >= 2);
    CHECK(countRequests(plc, QByteArrayLiteral("CR\r")) == 0);   // 20261005 ZJH MMVA 期间一条 CR 都没发（VA.cpp:40085-40107）
    // 20261005 ZJH 回到主循环：轮询读指令块收到 E1 → 补 CR → 收 CC，本轮作废；下一轮正常
    BvCommand cmd;
    CHECK(link.pollCommand(&cmd) == BvPollStatus::ReadFailed);
    CHECK(countRequests(plc, QByteArrayLiteral("CR\r")) == 1);
    const QList<QByteArray> req = plc.requestLog();
    REQUIRE(req.size() >= 2);
    CHECK(req[req.size() - 2] == QByteArrayLiteral("RDS DM00100.H 0014\r"));   // 20261005 ZJH 紧跟在轮询读之后
    CHECK(req[req.size() - 1] == QByteArrayLiteral("CR\r"));
    CHECK(link.pollCommand(&cmd) == BvPollStatus::NoTrigger);   // 20261005 ZJH 链路已开、B+0 为 0
    pCh->stop();
    plc.stop();
}
