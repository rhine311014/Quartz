// 20261010 ZJH Q1-7 触发中枢与 PLC 通用映射（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.1、§5.5、§5.6）的规格用例。
//
// 压舱的四条：
//   ① 中枢：只认动作 1–5；同一时刻只跑一个动作（忙拒、回复后才放）；品种号先换再跑、越界拒；回复的四种结局各自映射错误码；
//      动作与来源经 requestRun 的临时参数下发（跑完自动恢复），件号随请求走；
//   ② 结果：计算取运动输出的目标轴位与判定的产品偏差（20261011 ZJH Q2a-T3），全流程取闭环的目标轴位、复检的残差与闭环次数；第一个判 NG 的工步定错误码；
//   ③ PLC 握手：命令字 0 → 非 0 才接；状态 0 → 1 → 2 / 3 / 4；结果字先于状态字写；PLC 清命令字后状态回 0；忙时来的命令回 4 / 忙；
//   ④ 轮询线程起停干净，读失败不乱写。
#include <doctest/doctest.h>
#include "AsmPlcCodec.h"      // 地址表
#include "AsmMemoryLineIo.h"  // 20261012 ZJH Q9a-T4 内存里的一行一问一答（机器人请求）
#include "AsmIoListener.h"    // 20261018 ZJH Q13e-T4 被测：数字 I/O 触发
#include "AsmPlcPoller.h"     // 被测：PLC 命令字轮询
#include "IoDevice.h"         // 20261018 ZJH Q13e-T4 监听器借的设备
#include "MemIo.h"            // 20261018 ZJH Q13e-T4 内存 IO 函数表（用例直接设输入）
#include "AsmRobotListener.h"  // 20261012 ZJH Q9a-T4 被测：机器人请求
#include "AsmTestSupport.h"   // 内存寄存器
#include "AsmTriggerHub.h"    // 被测：触发中枢
#include "AsmTrunk.h"         // 主干节点名
#include "Logger.h"           // 20261013 ZJH Q9c-T4 审计收进内存
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>
#include <limits>
#include <QElapsedTimer>
#include <QMutex>
#include <QTemporaryDir>
#include <QThread>
#include <QSet>      // 20261106 ZJH 现场简化 P4：没训的 Mark 集合
#include <functional>
#include <memory>
#include <string>

using namespace quartz::assembly;
using quartz::align::Axis3;
using quartz::test::AsmMemoryIo;
using quartz::vision::RunOutcome;
using quartz::vision::RunReply;
using quartz::vision::RunReplyFn;
using quartz::vision::RunRequest;

namespace {

constexpr int kB = 100;   // 20261010 ZJH 用例基址

// 20261010 ZJH 假运行口：记下请求与回调，用例手动回复（确定性地造忙、造各种结局）
class FakeRunPort : public IAsmRunPort {
public:
    bool requestRun(const RunRequest& req, RunReplyFn fn, QString* pErr) override {
        QMutexLocker lock(&m_mutex);
        if (m_bReject) { if (pErr) *pErr = QStringLiteral("工位没在跑"); return false; }
        m_vecReq.push_back(req);
        m_fnPending = std::move(fn);
        return true;
    }
    void abortRequest(quint64 nReqId) override { QMutexLocker lock(&m_mutex); m_vecAborted.push_back(nReqId); }
    // 20261010 ZJH 回复最近一个请求
    void reply(RunOutcome outcome, const QHash<QString, QVariantList>& scalars = {}, bool bOk = true) {
        RunReplyFn fn;
        RunReply r;
        {
            QMutexLocker lock(&m_mutex);
            fn = std::move(m_fnPending);
            m_fnPending = nullptr;
            r.nReqId = m_vecReq.isEmpty() ? 0 : m_vecReq.last().nReqId;
        }
        r.outcome = outcome;
        r.scalars = scalars;
        r.rec.bOk = bOk;
        r.rec.nRunSeq = 42;
        if (fn) fn(r);
    }
    // 20261011 ZJH Q2a-T6 用指定请求号回复（造晚到的上一单 / 错号回复）；回调留着，之后还能正常回复
    void replyWithId(quint64 nReqId, RunOutcome outcome, const QHash<QString, QVariantList>& scalars = {}, bool bOk = true) {
        RunReplyFn fn;
        {
            QMutexLocker lock(&m_mutex);
            fn = m_fnPending;   // 20261011 ZJH 拷一份，不取走
        }
        RunReply r;
        r.nReqId = nReqId;
        r.outcome = outcome;
        r.scalars = scalars;
        r.rec.bOk = bOk;
        r.rec.nRunSeq = 42;
        if (fn) fn(r);
    }
    int requests() { QMutexLocker lock(&m_mutex); return static_cast<int>(m_vecReq.size()); }
    // 20261011 ZJH 有没有在途请求（回调还没被取走）。轮询器先写「忙」再把请求交给中枢：用例看到「忙」就回复会抢在请求进端口之前、回复被丢
    bool hasPending() { QMutexLocker lock(&m_mutex); return static_cast<bool>(m_fnPending); }
    RunRequest lastRequest() { QMutexLocker lock(&m_mutex); return m_vecReq.last(); }
    QVector<quint64> aborted() { QMutexLocker lock(&m_mutex); return m_vecAborted; }
    void setReject(bool b) { QMutexLocker lock(&m_mutex); m_bReject = b; }
private:
    QMutex m_mutex;
    QVector<RunRequest> m_vecReq;
    QVector<quint64> m_vecAborted;
    RunReplyFn m_fnPending;
    bool m_bReject = false;
};

// 20261010 ZJH 中枢夹具：两个品种的运行时 + 假运行口
struct HubRig {
    QTemporaryDir tmp;
    std::shared_ptr<AsmRuntime> pRt;
    FakeRunPort port;
    std::unique_ptr<AsmTriggerHub> pHub;
    // 20261011 ZJH Q2e-T2：可带可选工段（缺省两段都生成）；Q4-T4：可带物理平台（UVW / θXY 时逻辑轴向 +1）
    explicit HubRig(AsmSections sections = AsmSections(), const quartz::align::StageParam& stage = quartz::align::StageParam{}) {
        AssemblyDef def;
        def.lstProducts = {QStringLiteral("A"), QStringLiteral("B")};
        def.sections = sections;
        def.stage = stage;
        if (stage.eKind != quartz::align::StageKind::Xyd) def.platform.sign = quartz::align::AxisSign{1, 1, 1};
        pRt = std::make_shared<AsmRuntime>(QStringLiteral("装配1"), def, tmp.path() + QStringLiteral("/装配1"));
        QStringList lstWarn;
        pRt->open(&lstWarn);
        pHub = std::make_unique<AsmTriggerHub>(pRt, &port);
    }
};

// 20261010 ZJH 临时参数里某个键的值（没有返回无效）
QVariant overrideOf(const RunRequest& req, const QString& strNode, const QString& strKey) {
    for (const quartz::vision::RunOverride& ov : req.vecOverrides) {
        if (ov.strNode == strNode && ov.strKey == strKey) return ov.value;
    }
    return QVariant();
}

// 20261010 ZJH 一个标量
QVariantList v(const QVariant& x) { return QVariantList{x}; }

bool waitUntil(const std::function<bool()>& fn, int nMaxMs = 3000) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMaxMs) {
        if (fn()) return true;
        QThread::msleep(2);
    }
    return fn();
}

}   // namespace

TEST_CASE("Q1-7 中枢: 合法动作经临时参数下发（动作、来源、件号、回传节点），忙时拒，回复后放") {
    HubRig rig;
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Compute, AsmSource::Plc, -1, 77}, &nReq, &eErr, &strMsg));
    CHECK(nReq != 0);
    CHECK(rig.pHub->busy());
    REQUIRE(rig.port.requests() == 1);
    const RunRequest req = rig.port.lastRequest();
    CHECK(req.nReqId == nReq);
    CHECK(req.nPartNo == 77);
    CHECK(req.bFire);
    CHECK(overrideOf(req, trunk::kAction, QStringLiteral("action")).toInt() == 3);
    CHECK(overrideOf(req, trunk::kAction, QStringLiteral("source")).toInt() == static_cast<int>(AsmSource::Plc));
    CHECK(req.lstCaptureNodes.contains(trunk::kJudge));       // 20261011 ZJH Q2a-T3：P 在判定
    CHECK(req.lstCaptureNodes.contains(trunk::kMotionOut));   // 20261011 ZJH Q2a-T3：A 在运动输出
    CHECK(req.lstCaptureNodes.contains(trunk::kLoop));
    CHECK(req.lstCaptureNodes.contains(trunk::kRecheck));
    // 20261010 ZJH 忙：再来一个被拒
    CHECK_FALSE(rig.pHub->fire(AsmRequest{AsmAction::Target, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    CHECK(eErr == AsmErr::Busy);
    CHECK(rig.port.requests() == 1);
    // 20261010 ZJH 回复：放开，完成记录与监听都拿到
    AsmCompletion got;
    int nCalls = 0;
    rig.pHub->addListener([&](const AsmCompletion& c) { got = c; ++nCalls; });
    // 20261011 ZJH Q2a-T3：计算段五个工步都出 ok；A 在运动输出、P 在判定
    rig.port.reply(RunOutcome::Done, {{QStringLiteral("像素转世界.ok"), v(true)}, {QStringLiteral("补偿.ok"), v(true)}, {QStringLiteral("对位求解.ok"), v(true)},
                                      {QStringLiteral("超限与精度判定.ok"), v(true)}, {QStringLiteral("运动输出.ok"), v(true)},
                                      {QStringLiteral("运动输出.axisX"), v(1.5)}, {QStringLiteral("运动输出.axisY"), v(-2.0)}, {QStringLiteral("运动输出.axisD"), v(0.25)},
                                      {QStringLiteral("超限与精度判定.dX"), v(0.1)}, {QStringLiteral("超限与精度判定.dY"), v(0.2)},
                                      {QStringLiteral("超限与精度判定.dD"), v(0.3)}});
    CHECK_FALSE(rig.pHub->busy());
    CHECK(nCalls == 1);
    CHECK(got.bOk);
    CHECK(got.eErr == AsmErr::None);
    CHECK(got.bHasAxis);
    CHECK(got.axisOut.dX == doctest::Approx(1.5));
    CHECK(got.axisOut.dD == doctest::Approx(0.25));
    CHECK(got.bHasDev);
    CHECK(got.poseDev.dY == doctest::Approx(0.2));
    CHECK(rig.pHub->last().nReqId == nReq);
    CHECK(rig.pHub->fire(AsmRequest{AsmAction::Target, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));   // 20261010 ZJH 放开后能再触发
}

TEST_CASE("Q1-7 中枢: 动作 0 / 9 回未知命令、不下发；没生成拾取段时 7 回「工位没生成这一段」（20261013 ZJH Q9c-T3）") {
    HubRig rig;
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    CHECK_FALSE(rig.pHub->fire(AsmRequest{AsmAction::None, AsmSource::Plc, -1, 0}, &nReq, &eErr, &strMsg));
    CHECK(eErr == AsmErr::UnknownCommand);
    CHECK_FALSE(rig.pHub->fire(AsmRequest{static_cast<AsmAction>(9), AsmSource::Plc, -1, 0}, &nReq, &eErr, &strMsg));   // 20261011 ZJH Q2a-T5：6 是标定；20261013 ZJH Q9c-T3 9 才越界
    CHECK(eErr == AsmErr::UnknownCommand);
    CHECK_FALSE(rig.pHub->fire(AsmRequest{AsmAction::PickTeach, AsmSource::Plc, -1, 0}, &nReq, &eErr, &strMsg));   // 20261013 ZJH Q9c-T3 认得、但这个工位没拾取段
    CHECK(eErr == AsmErr::SectionAbsent);
    CHECK(strMsg.contains(QStringLiteral("拾取段")));
    CHECK(rig.port.requests() == 0);
    CHECK_FALSE(rig.pHub->busy());
}

TEST_CASE("Q2a-T6 中枢（Q1 M11）：回复的请求号对不上（晚到的上一单 / 别人的）——丢掉，中枢仍忙、监听不收到；对上号的照常收尾") {
    HubRig rig;
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Target, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    int nCalls = 0;   // 20261011 ZJH 监听收到几次
    rig.pHub->addListener([&nCalls](const AsmCompletion&) { ++nCalls; });
    rig.port.replyWithId(nReq + 100, RunOutcome::Done, {{QStringLiteral("拍照定位·目标.ok"), v(true)}});   // 20261011 ZJH 错号
    CHECK(rig.pHub->busy());
    CHECK(nCalls == 0);
    CHECK(rig.pHub->last().nReqId == 0);   // 20261011 ZJH 没被当成完成记下
    rig.port.replyWithId(nReq, RunOutcome::Done, {{QStringLiteral("拍照定位·目标.ok"), v(true)}});   // 20261011 ZJH 对上号
    CHECK_FALSE(rig.pHub->busy());
    CHECK(nCalls == 1);
    CHECK(rig.pHub->last().nReqId == nReq);
    CHECK(rig.pHub->last().bOk);
}

// 20261102 ZJH 第 2 刀 P2（U1：品种并进配方；用户 11-02 拍 D3）：报文里的品种字段只认「不换」——−1（报文 0）、0（报文 1）、或装配定义里记着的那个；
// 别的回品种号越界（3）、说清换型走配方号，不下发、不忙；引擎变量不切
TEST_CASE("k2-P2 (D3) hub: the product field only means keep — 0, 1 or the product recorded in the definition run; any other is refused with 3 naming the recipe number, not dispatched, not busy") {
    HubRig rig;
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    const QString strOwner = rig.pRt->vars().owner();   // 20261102 ZJH 引擎变量是这一份，不切
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Target, AsmSource::Plc, -1, 0}, &nReq, &eErr, &strMsg));   // 20261102 ZJH 报文写 0
    rig.port.reply(RunOutcome::Done);
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Target, AsmSource::Plc, 0, 0}, &nReq, &eErr, &strMsg));    // 20261102 ZJH 报文写 1（现在的 PLC 程序常写它）
    rig.port.reply(RunOutcome::Done);
    CHECK(rig.port.requests() == 2);
    CHECK_FALSE(rig.pHub->fire(AsmRequest{AsmAction::Target, AsmSource::Plc, 1, 0}, &nReq, &eErr, &strMsg));   // 20261102 ZJH 报文写 2
    CHECK(eErr == AsmErr::ProductOutOfRange);
    CHECK(strMsg.contains(QStringLiteral("品种号 2")));
    CHECK(strMsg.contains(QStringLiteral("配方号")));
    CHECK(rig.port.requests() == 2);   // 20261102 ZJH 不下发
    CHECK_FALSE(rig.pHub->busy());     // 20261102 ZJH 忙放开了
    CHECK(rig.pRt->def().nProduct == 0);
    CHECK(rig.pRt->vars().owner() == strOwner);
    // 20261102 ZJH 老方案当前品种不是第一个：PLC 一直写它也照常（不换）
    AssemblyDef d = rig.pRt->def();
    d.nProduct = 1;
    rig.pRt->setDef(d);
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Target, AsmSource::Plc, 1, 0}, &nReq, &eErr, &strMsg));
    rig.port.reply(RunOutcome::Done);
    CHECK(rig.port.requests() == 3);
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Target, AsmSource::Plc, 0, 0}, &nReq, &eErr, &strMsg));   // 20261102 ZJH 报文写 1 照样不换
    rig.port.reply(RunOutcome::Done);
    CHECK(rig.port.requests() == 4);
    CHECK_FALSE(rig.pHub->fire(AsmRequest{AsmAction::Target, AsmSource::Plc, 4, 0}, &nReq, &eErr, &strMsg));
    CHECK(eErr == AsmErr::ProductOutOfRange);
}

TEST_CASE("Q1-7 中枢: 回复结局映射——超时 / 被拒为配置错、中止为被中止；工位拒绝上膛时不忙") {
    HubRig rig;
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Target, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    rig.port.reply(RunOutcome::Timeout);
    CHECK(rig.pHub->last().eErr == AsmErr::Config);
    CHECK_FALSE(rig.pHub->last().bOk);
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Target, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    rig.port.reply(RunOutcome::Aborted);
    CHECK(rig.pHub->last().eErr == AsmErr::Aborted);
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Target, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    rig.port.reply(RunOutcome::Rejected);
    CHECK(rig.pHub->last().eErr == AsmErr::Config);
    rig.port.setReject(true);
    CHECK_FALSE(rig.pHub->fire(AsmRequest{AsmAction::Target, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    CHECK(eErr == AsmErr::Config);
    CHECK_FALSE(rig.pHub->busy());
}

TEST_CASE("Q1-7 中枢: 全流程取闭环的轴位与次数、复检的残差；第一个判 NG 的工步定错误码；中止转给工位") {
    HubRig rig;
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Full, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    rig.pHub->abort();
    CHECK(rig.port.aborted() == QVector<quint64>{nReq});
    rig.port.reply(RunOutcome::Done,
                   {{QStringLiteral("拍照定位·目标.ok"), v(true)},
                    {QStringLiteral("闭环对位.ok"), v(true)}, {QStringLiteral("闭环对位.loops"), v(3)},
                    {QStringLiteral("闭环对位.axisX"), v(10.0)}, {QStringLiteral("闭环对位.axisY"), v(20.0)}, {QStringLiteral("闭环对位.axisD"), v(0.5)},
                    {QStringLiteral("复检.ok"), v(false)}, {QStringLiteral("复检.err"), v(static_cast<int>(AsmErr::RecheckOutOfTol))},
                    {QStringLiteral("复检.dX"), v(0.007)}, {QStringLiteral("复检.dY"), v(-0.001)}, {QStringLiteral("复检.dD"), v(0.0)}},
                   false);
    const AsmCompletion c = rig.pHub->last();
    CHECK_FALSE(c.bOk);
    CHECK(c.eErr == AsmErr::RecheckOutOfTol);
    CHECK(c.nLoops == 3);
    CHECK(c.bHasAxis);
    CHECK(c.axisOut.dY == doctest::Approx(20.0));
    CHECK(c.bHasDev);
    CHECK(c.poseDev.dX == doctest::Approx(0.007));
}

TEST_CASE("Q1-7 PLC 握手: 命令 3 → 忙 1、回显 3、件号 / 品种带进中枢；完成后先写结果再写状态 2；清命令字后状态回 0") {
    HubRig rig;
    AsmMemoryIo io;
    AsmPlcPoller poller(rig.pHub.get(), &io, kB, 5);
    poller.pollOnce();                             // 20261010 ZJH 评审 I1：第一拍看见命令字 0 才进空闲（起轮询时遗留的非 0 不接）
    io.poke(kB + plcmap::kProduct, {1});           // 20261010 ZJH 品种 2（1 起）= 下标 1；20261102 ZJH 第 2 刀：品种并进配方，写 1 = 不换（写 2 起回错误码 3）
    io.poke(kB + plcmap::kPartNo, {77, 0});        // 20261010 ZJH 件号 77
    io.poke(kB + plcmap::kCmd, {3});               // 20261010 ZJH 计算
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusBusy);
    CHECK(io.peek(kB + plcmap::kEcho) == 3);
    REQUIRE(rig.port.requests() == 1);
    CHECK(rig.port.lastRequest().nPartNo == 77);
    CHECK(rig.pRt->def().nProduct == 0);   // 20261102 ZJH 第 2 刀：不切品种
    poller.pollOnce();   // 20261010 ZJH 还没完成：不动
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusBusy);
    io.clearWriteLog();
    // 20261011 ZJH Q2a-T3：计算段五个工步都出 ok；A 在运动输出、P 在判定
    rig.port.reply(RunOutcome::Done, {{QStringLiteral("像素转世界.ok"), v(true)}, {QStringLiteral("补偿.ok"), v(true)}, {QStringLiteral("对位求解.ok"), v(true)},
                                      {QStringLiteral("超限与精度判定.ok"), v(true)}, {QStringLiteral("运动输出.ok"), v(true)},
                                      {QStringLiteral("运动输出.axisX"), v(1.234)}, {QStringLiteral("运动输出.axisY"), v(0.0)}, {QStringLiteral("运动输出.axisD"), v(-0.5)},
                                      {QStringLiteral("超限与精度判定.dX"), v(0.0)}, {QStringLiteral("超限与精度判定.dY"), v(0.0)},
                                      {QStringLiteral("超限与精度判定.dD"), v(0.0)}});
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusOk);
    CHECK(io.peek(kB + plcmap::kErr) == 0);
    Axis3 out;
    REQUIRE(decodeAxis(io.peek(kB + plcmap::kAxisOut, 6), 0, &out));
    CHECK(out.dX == doctest::Approx(1.234));
    CHECK(out.dD == doctest::Approx(-0.5));
    // 20261010 ZJH 写序：结果块（B+20）在状态字（B+10）之前
    const auto log = io.writeLog();
    int nResultAt = -1, nStatusAt = -1;
    for (int i = 0; i < log.size(); ++i) {
        if (log.at(i).first == kB + plcmap::kAxisOut && nResultAt < 0) nResultAt = i;
        if (log.at(i).first == kB + plcmap::kStatus && nStatusAt < 0) nStatusAt = i;   // 20261010 ZJH 第一次写状态字（提前写一次也算错）
    }
    CHECK(nResultAt >= 0);
    CHECK(nStatusAt > nResultAt);
    // 20261010 ZJH 命令字没清：保持 2；清了：回 0
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusOk);
    io.poke(kB + plcmap::kCmd, {0});
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusIdle);
    CHECK(rig.port.requests() == 1);   // 20261010 ZJH 同一个命令只接一次
}

// 20261106 ZJH 现场简化 P4：命令字回复的结果块（目标轴位 / 偏差）按整数倍率写（×10）
TEST_CASE("FieldSimplify P4 PLC handshake: the result block is written with the integer multiplier") {
    HubRig rig;
    AsmMemoryIo io;
    AsmPlcPoller poller(rig.pHub.get(), &io, kB, 5);
    poller.setIntExp(1);   // 20261106 ZJH ×10
    poller.pollOnce();
    io.poke(kB + plcmap::kCmd, {3});
    poller.pollOnce();
    REQUIRE(rig.port.requests() == 1);
    rig.port.reply(RunOutcome::Done, {{QStringLiteral("像素转世界.ok"), v(true)}, {QStringLiteral("补偿.ok"), v(true)}, {QStringLiteral("对位求解.ok"), v(true)},
                                      {QStringLiteral("超限与精度判定.ok"), v(true)}, {QStringLiteral("运动输出.ok"), v(true)},
                                      {QStringLiteral("运动输出.axisX"), v(1.234)}, {QStringLiteral("运动输出.axisY"), v(0.0)}, {QStringLiteral("运动输出.axisD"), v(-0.5)},
                                      {QStringLiteral("超限与精度判定.dX"), v(0.35)}, {QStringLiteral("超限与精度判定.dY"), v(0.0)},
                                      {QStringLiteral("超限与精度判定.dD"), v(0.0)}});
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusOk);
    const QVector<quint16> w = io.peek(kB + plcmap::kAxisOut, 12);   // 20261106 ZJH 目标轴位六个字 + 偏差六个字
    CHECK(getI32(w, 0) == 12);    // 20261106 ZJH 1.234 × 10
    CHECK(getI32(w, 4) == -5);    // 20261106 ZJH -0.5 × 10
    CHECK(getI32(w, 6) == 4);     // 20261106 ZJH 偏差 0.35 × 10 = 3.5 → 4
}

TEST_CASE("Q1-7 PLC 握手: 未知命令回 4 / 2；NG 回 3 / 错误码；中枢忙时回 4 / 1") {
    HubRig rig;
    AsmMemoryIo io;
    AsmPlcPoller poller(rig.pHub.get(), &io, kB, 5);
    poller.pollOnce();   // 20261010 ZJH 评审 I1：第一拍看见命令字 0 才进空闲
    io.poke(kB + plcmap::kCmd, {10});   // 20261013 ZJH Q9c 评审 A-I2：9 成了记抓取位，未知命令改用 10
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusError);
    CHECK(io.peek(kB + plcmap::kErr) == static_cast<int>(AsmErr::UnknownCommand));
    io.poke(kB + plcmap::kCmd, {0});
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusIdle);
    // 20261010 ZJH NG：超限
    io.poke(kB + plcmap::kCmd, {3});
    poller.pollOnce();
    rig.port.reply(RunOutcome::Done, {{QStringLiteral("超限与精度判定.ok"), v(false)}, {QStringLiteral("超限与精度判定.err"), v(static_cast<int>(AsmErr::OverRun))}},
                   false);   // 20261011 ZJH Q2a-T3：超限由判定节点报
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusNg);
    CHECK(io.peek(kB + plcmap::kErr) == static_cast<int>(AsmErr::OverRun));
    io.poke(kB + plcmap::kCmd, {0});
    poller.pollOnce();
    // 20261010 ZJH 中枢被手动动作占着：PLC 命令回 4 / 忙
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Target, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    io.poke(kB + plcmap::kCmd, {1});
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusError);
    CHECK(io.peek(kB + plcmap::kErr) == static_cast<int>(AsmErr::Busy));
}

TEST_CASE("Q2a 评审 I4 PLC 握手：卡槽判 NG 回 3 / 15（工件不合格，不是出错）；同拍还有位置没定位上回 4 / 4") {
    HubRig rig;
    AsmMemoryIo io;
    AsmPlcPoller poller(rig.pHub.get(), &io, kB, 5);
    poller.pollOnce();   // 20261011 ZJH 第一拍看见命令字 0 才进空闲
    io.poke(kB + plcmap::kCmd, {2});   // 20261011 ZJH 拍对象
    poller.pollOnce();
    rig.port.reply(RunOutcome::Done, {{QStringLiteral("拍照定位·对象.ok"), v(false)}, {QStringLiteral("拍照定位·对象.err"), v(static_cast<int>(AsmErr::SlotNg))}}, false);
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusNg);
    CHECK(io.peek(kB + plcmap::kErr) == static_cast<int>(AsmErr::SlotNg));
    io.poke(kB + plcmap::kCmd, {0});
    poller.pollOnce();
    io.poke(kB + plcmap::kCmd, {2});
    poller.pollOnce();
    rig.port.reply(RunOutcome::Done, {{QStringLiteral("拍照定位·对象.ok"), v(false)}, {QStringLiteral("拍照定位·对象.err"), v(static_cast<int>(AsmErr::CaptureFailed))}}, false);
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusError);
    CHECK(io.peek(kB + plcmap::kErr) == static_cast<int>(AsmErr::CaptureFailed));
}

TEST_CASE("Q2a-T5 PLC 握手: 命令 6 = 标定——忙 1、回显 6、临时参数动作 6；三个标定工步都成回 2；标定求解失败回 4 / 14（标定失败，不是 NG）") {
    HubRig rig;
    AsmMemoryIo io;
    AsmPlcPoller poller(rig.pHub.get(), &io, kB, 5);
    poller.pollOnce();                        // 20261011 ZJH 第一拍看见命令字 0 才进空闲
    io.poke(kB + plcmap::kCmd, {6});          // 20261011 ZJH 标定
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusBusy);
    CHECK(io.peek(kB + plcmap::kEcho) == 6);
    REQUIRE(rig.port.requests() == 1);
    CHECK(overrideOf(rig.port.lastRequest(), trunk::kAction, QStringLiteral("action")).toInt() == 6);
    CHECK(rig.port.lastRequest().lstCaptureNodes.contains(trunk::kCalibSolve));   // 20261011 ZJH 回传标定工步的标量
    rig.port.reply(RunOutcome::Done, {{QStringLiteral("标定走位.ok"), v(true)}, {QStringLiteral("标定求解.ok"), v(true)}, {QStringLiteral("存标定.ok"), v(true)}});
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusOk);
    CHECK(io.peek(kB + plcmap::kErr) == 0);
    io.poke(kB + plcmap::kCmd, {0});
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusIdle);
    // 20261011 ZJH 求不出：第一个判 NG 的是标定求解，错误码 14，状态 4（干不成，不是工艺上的不合格）
    io.poke(kB + plcmap::kCmd, {6});
    poller.pollOnce();
    rig.port.reply(RunOutcome::Done, {{QStringLiteral("标定走位.ok"), v(true)}, {QStringLiteral("标定求解.ok"), v(false)},
                                      {QStringLiteral("标定求解.err"), v(static_cast<int>(AsmErr::CalibFailed))}, {QStringLiteral("存标定.ok"), v(false)},
                                      {QStringLiteral("存标定.err"), v(static_cast<int>(AsmErr::CalibFailed))}},
                   false);
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusError);
    CHECK(io.peek(kB + plcmap::kErr) == static_cast<int>(AsmErr::CalibFailed));
    // 20261011 ZJH 三个标定工步少跑一个（门被改过）：不回 OK
    io.poke(kB + plcmap::kCmd, {0});
    poller.pollOnce();
    io.poke(kB + plcmap::kCmd, {6});
    poller.pollOnce();
    rig.port.reply(RunOutcome::Done, {{QStringLiteral("标定走位.ok"), v(true)}, {QStringLiteral("标定求解.ok"), v(true)}});
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusError);
    CHECK(io.peek(kB + plcmap::kErr) == static_cast<int>(AsmErr::Config));
}

TEST_CASE("Q1-7 PLC 握手: 读失败这一拍什么都不写；轮询线程起停干净、自己走完一次握手") {
    HubRig rig;
    AsmMemoryIo io;
    AsmPlcPoller poller(rig.pHub.get(), &io, kB, 2);
    io.poke(kB + plcmap::kCmd, {1});
    io.setFailRead(true);
    io.clearWriteLog();
    poller.pollOnce();
    CHECK(io.writeLog().isEmpty());
    io.setFailRead(false);
    io.poke(kB + plcmap::kCmd, {0});   // 20261010 ZJH 评审 I1：起轮询时命令字是 0（遗留的非 0 不接，见下一条用例）
    io.poke(kB + plcmap::kStatus, {7});   // 20261010 ZJH 状态块里的旧值：起轮询第一拍要清成 0
    QString strErr;
    REQUIRE(poller.start(&strErr));
    REQUIRE(waitUntil([&] { return io.peek(kB + plcmap::kStatus) == plcmap::kStatusIdle; }));
    io.poke(kB + plcmap::kCmd, {1});   // 20261010 ZJH 0 → 1 的沿
    REQUIRE(waitUntil([&] { return io.peek(kB + plcmap::kStatus) == plcmap::kStatusBusy; }));
    REQUIRE(waitUntil([&] { return rig.port.hasPending(); }));   // 20261011 ZJH 请求真进了端口再回复（「忙」写在交请求之前：只等「忙」会偶发丢回复，10 次约红 1 次）
    rig.port.reply(RunOutcome::Done, {{QStringLiteral("拍照定位·目标.ok"), v(true)}});
    REQUIRE(waitUntil([&] { return io.peek(kB + plcmap::kStatus) == plcmap::kStatusOk; }));
    io.poke(kB + plcmap::kCmd, {0});
    REQUIRE(waitUntil([&] { return io.peek(kB + plcmap::kStatus) == plcmap::kStatusIdle; }));
    poller.stop();
    poller.stop();   // 20261010 ZJH 幂等
}

TEST_CASE("Q1 评审 C2 中枢：本动作该跑的工步没跑（门被改过 / 头节点被停用）回配置错并点名那一步；计算、全流程没有轴位不回 OK") {
    HubRig rig;
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    // 20261010 ZJH ① 计算：计算段工步没跑（结果里没有它们的 ok），工位判定照样是 OK
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Compute, AsmSource::Plc, -1, 0}, &nReq, &eErr, &strMsg));
    rig.port.reply(RunOutcome::Done, {{QStringLiteral("动作.ok"), v(true)}}, true);
    AsmCompletion c = rig.pHub->last();
    CHECK_FALSE(c.bOk);
    CHECK(c.eErr == AsmErr::Config);
    CHECK(c.strErr.contains(trunk::kPixelToWorld));   // 20261011 ZJH Q2a-T3：计算段第一个工步没跑
    // 20261010 ZJH ② 全流程：三步都自报 ok，但闭环没给目标轴位
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Full, AsmSource::Plc, -1, 0}, &nReq, &eErr, &strMsg));
    rig.port.reply(RunOutcome::Done, {{QStringLiteral("拍照定位·目标.ok"), v(true)}, {QStringLiteral("闭环对位.ok"), v(true)},
                                      {QStringLiteral("复检.ok"), v(true)}, {QStringLiteral("复检.dX"), v(0.0)}, {QStringLiteral("复检.dY"), v(0.0)},
                                      {QStringLiteral("复检.dD"), v(0.0)}}, true);
    c = rig.pHub->last();
    CHECK_FALSE(c.bOk);
    CHECK(c.eErr == AsmErr::Config);
    // 20261010 ZJH ③ 复检：复检没跑
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Recheck, AsmSource::Plc, -1, 0}, &nReq, &eErr, &strMsg));
    rig.port.reply(RunOutcome::Done, {}, true);
    c = rig.pHub->last();
    CHECK_FALSE(c.bOk);
    CHECK(c.eErr == AsmErr::Config);
    CHECK(c.strErr.contains(trunk::kRecheck));
    // 20261010 ZJH ④ 拍目标：该跑的跑了、ok 真 → OK（不多要别的）
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Target, AsmSource::Plc, -1, 0}, &nReq, &eErr, &strMsg));
    rig.port.reply(RunOutcome::Done, {{QStringLiteral("拍照定位·目标.ok"), v(true)}}, true);
    CHECK(rig.pHub->last().bOk);
}

TEST_CASE("Q1 评审 C2 PLC：计算没跑出目标轴位不回状态 2（回 4 / 配置错），PLC 不会拿全零轴位去走") {
    HubRig rig;
    AsmMemoryIo io;
    AsmPlcPoller poller(rig.pHub.get(), &io, kB, 5);
    poller.pollOnce();                     // 20261010 ZJH 起轮询第一拍（命令字 0）
    io.poke(kB + plcmap::kCmd, {3});
    poller.pollOnce();
    REQUIRE(io.peek(kB + plcmap::kStatus) == plcmap::kStatusBusy);
    rig.port.reply(RunOutcome::Done, {{QStringLiteral("动作.ok"), v(true)}}, true);
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusError);
    CHECK(io.peek(kB + plcmap::kErr) == static_cast<int>(AsmErr::Config));
}

TEST_CASE("Q1 评审 I1 起轮询时命令字已经非 0（上次停机遗留）：不接这一单、回 4 / 12 并回显；PLC 清命令字后回 0，下一个沿才接") {
    HubRig rig;
    AsmMemoryIo io;
    io.poke(kB + plcmap::kCmd, {5});        // 20261010 ZJH 停机前那一单的命令字还挂着
    io.poke(kB + plcmap::kStatus, {2});     // 20261010 ZJH 状态块里是上一单的 OK
    AsmPlcPoller poller(rig.pHub.get(), &io, kB, 5);
    poller.pollOnce();
    CHECK(rig.port.requests() == 0);
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusError);
    CHECK(io.peek(kB + plcmap::kErr) == static_cast<int>(AsmErr::Aborted));
    CHECK(io.peek(kB + plcmap::kEcho) == 5);
    poller.pollOnce();                       // 20261010 ZJH 命令字没清：照样不接
    CHECK(rig.port.requests() == 0);
    io.poke(kB + plcmap::kCmd, {0});
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusIdle);
    io.poke(kB + plcmap::kCmd, {3});         // 20261010 ZJH 新的沿
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusBusy);
    CHECK(rig.port.requests() == 1);
}

TEST_CASE("Q1 评审 I1 起轮询时命令字是 0：状态块清成 0 / 0 / 0（上次留下的状态不让 PLC 误读）") {
    HubRig rig;
    AsmMemoryIo io;
    io.poke(kB + plcmap::kStatus, {2, 9, 4});   // 20261010 ZJH 状态、错误码、回显都是旧值
    AsmPlcPoller poller(rig.pHub.get(), &io, kB, 5);
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusIdle);
    CHECK(io.peek(kB + plcmap::kErr) == 0);
    CHECK(io.peek(kB + plcmap::kEcho) == 0);
    CHECK(rig.port.requests() == 0);
}

TEST_CASE("Q1 评审 I1 停轮询时动作在跑：先把被中止回给 PLC（4 / 12）再停；中枢一直不回也照样回；空闲时停什么都不写") {
    // 20261010 ZJH ① 中枢回了「被中止」
    {
        HubRig rig;
        AsmMemoryIo io;
        AsmPlcPoller poller(rig.pHub.get(), &io, kB, 5);
        poller.pollOnce();
        io.poke(kB + plcmap::kCmd, {5});
        poller.pollOnce();
        REQUIRE(io.peek(kB + plcmap::kStatus) == plcmap::kStatusBusy);
        rig.port.reply(RunOutcome::Aborted);
        poller.stop();
        CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusError);
        CHECK(io.peek(kB + plcmap::kErr) == static_cast<int>(AsmErr::Aborted));
        CHECK(io.peek(kB + plcmap::kEcho) == 5);
    }
    // 20261010 ZJH ② 中枢一直没回（卡住）：停的时候照样回 4 / 12
    {
        HubRig rig;
        AsmMemoryIo io;
        AsmPlcPoller poller(rig.pHub.get(), &io, kB, 5);
        poller.pollOnce();
        io.poke(kB + plcmap::kCmd, {5});
        poller.pollOnce();
        REQUIRE(io.peek(kB + plcmap::kStatus) == plcmap::kStatusBusy);
        poller.stop();
        CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusError);
        CHECK(io.peek(kB + plcmap::kErr) == static_cast<int>(AsmErr::Aborted));
        poller.stop();   // 20261010 ZJH 幂等：不重写
    }
    // 20261010 ZJH ③ 空闲时停：什么都不写
    {
        HubRig rig;
        AsmMemoryIo io;
        AsmPlcPoller poller(rig.pHub.get(), &io, kB, 5);
        poller.pollOnce();
        io.clearWriteLog();
        poller.stop();
        CHECK(io.writeLog().isEmpty());
    }
}

TEST_CASE("Q2e-T2 中枢：没生成闭环段——全流程回「没生成这一段」、不下发、不忙，原因指路「计算」；计算照常下发") {
    AsmSections sec;
    sec.bLoop = false;
    HubRig rig(sec);
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    CHECK_FALSE(rig.pHub->fire(AsmRequest{AsmAction::Full, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    CHECK(eErr == AsmErr::SectionAbsent);
    CHECK_MESSAGE(strMsg.contains(QStringLiteral("计算")), strMsg.toStdString());
    CHECK(rig.port.requests() == 0);
    CHECK_FALSE(rig.pHub->busy());
    CHECK(rig.pHub->fire(AsmRequest{AsmAction::Compute, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    CHECK(rig.port.requests() == 1);
    CHECK_FALSE(rig.port.lastRequest().lstCaptureNodes.contains(trunk::kLoop));   // 20261011 ZJH 回传节点也只列生成了的
}

TEST_CASE("Q2e-T2 中枢：没生成复检段——复检回「没生成这一段」，全流程照常") {
    AsmSections sec;
    sec.bRecheck = false;
    HubRig rig(sec);
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    CHECK_FALSE(rig.pHub->fire(AsmRequest{AsmAction::Recheck, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    CHECK(eErr == AsmErr::SectionAbsent);
    CHECK(rig.port.requests() == 0);
    CHECK(rig.pHub->fire(AsmRequest{AsmAction::Full, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
}

TEST_CASE("Q2e-T2 PLC 握手：没生成闭环段时命令 5 回 4 / 16（工位没生成这一段），清命令字后回 0") {
    AsmSections sec;
    sec.bLoop = false;
    HubRig rig(sec);
    AsmMemoryIo io;
    AsmPlcPoller poller(rig.pHub.get(), &io, kB, 5);
    poller.pollOnce();   // 20261011 ZJH 第一拍看见命令字 0 才进空闲
    io.poke(kB + plcmap::kCmd, {5});
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusError);
    CHECK(io.peek(kB + plcmap::kErr) == static_cast<int>(AsmErr::SectionAbsent));
    CHECK(rig.port.requests() == 0);
    io.poke(kB + plcmap::kCmd, {0});
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusIdle);
}

namespace {

// 20261011 ZJH Q2e 评审 S1：全流程里该跑的工步都自报 ok、闭环给了轴位与次数的回复标量（bResidual = 复检也给残差）
QHash<QString, QVariantList> fullOkScalars(const AssemblyDef& def, bool bResidual) {
    QHash<QString, QVariantList> sc;
    for (const AsmTrunkStep& st : trunkSteps(def)) {
        if (st.bGate || st.nStage == 0 || !st.vecActions.contains(AsmAction::Full)) continue;   // 20261011 ZJH 门与头节点不出 ok
        sc.insert(st.strNode + QStringLiteral(".ok"), v(true));
    }
    sc.insert(trunk::kLoop + QStringLiteral(".axisX"), v(1.0));
    sc.insert(trunk::kLoop + QStringLiteral(".axisY"), v(2.0));
    sc.insert(trunk::kLoop + QStringLiteral(".axisD"), v(0.5));
    sc.insert(trunk::kLoop + QStringLiteral(".loops"), v(2));
    if (bResidual) {
        sc.insert(trunk::kRecheck + QStringLiteral(".dX"), v(0.001));
        sc.insert(trunk::kRecheck + QStringLiteral(".dY"), v(0.002));
        sc.insert(trunk::kRecheck + QStringLiteral(".dD"), v(0.003));
    }
    return sc;
}

}   // namespace

TEST_CASE("Q2e 评审 S1 中枢：没生成复检段的全流程——闭环给了轴位就回 OK（不要残差）；生成了复检段的全流程照旧要残差") {
    AsmSections sec;
    sec.bRecheck = false;
    HubRig rig(sec);
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Full, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    rig.port.reply(RunOutcome::Done, fullOkScalars(rig.pRt->def(), false), true);
    const AsmCompletion c = rig.pHub->last();
    CHECK_MESSAGE(c.bOk, c.strErr.toStdString());
    CHECK(c.eErr == AsmErr::None);
    CHECK(c.bHasAxis);
    CHECK_FALSE(c.bHasDev);   // 20261011 ZJH 没复检：没有残差（PLC 结果块的残差字写零）
    CHECK(c.nLoops == 2);
    // 20261011 ZJH 两段都生成：缺残差照旧不回 OK（Q1 评审 C2 的口径不变）；给了残差就 OK
    HubRig rig2;
    REQUIRE(rig2.pHub->fire(AsmRequest{AsmAction::Full, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    rig2.port.reply(RunOutcome::Done, fullOkScalars(rig2.pRt->def(), false), true);
    CHECK_FALSE(rig2.pHub->last().bOk);
    CHECK(rig2.pHub->last().strErr.contains(trunk::kRecheck));
    REQUIRE(rig2.pHub->fire(AsmRequest{AsmAction::Full, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    rig2.port.reply(RunOutcome::Done, fullOkScalars(rig2.pRt->def(), true), true);
    CHECK_MESSAGE(rig2.pHub->last().bOk, rig2.pHub->last().strErr.toStdString());
}

namespace {

// 20261011 ZJH Q3-T1：某个动作该跑的工步都自报 ok 的回复标量；计算带轴位与产品偏差，全流程带闭环轴位，复检 / 全流程带残差（dX = dDev）
QHash<QString, QVariantList> okScalarsQ3(const AssemblyDef& def, AsmAction eA, double dDev) {
    QHash<QString, QVariantList> sc;
    for (const AsmTrunkStep& st : trunkSteps(def)) {
        if (st.bGate || st.nStage == 0 || !st.vecActions.contains(eA)) continue;   // 20261011 ZJH 门与头节点不出 ok
        sc.insert(st.strNode + QStringLiteral(".ok"), v(true));
    }
    if (eA == AsmAction::Compute) {
        sc.insert(trunk::kMotionOut + QStringLiteral(".axisX"), v(1.0));
        sc.insert(trunk::kMotionOut + QStringLiteral(".axisY"), v(2.0));
        sc.insert(trunk::kMotionOut + QStringLiteral(".axisD"), v(0.5));
        sc.insert(trunk::kJudge + QStringLiteral(".dX"), v(dDev));
        sc.insert(trunk::kJudge + QStringLiteral(".dY"), v(-dDev));
        sc.insert(trunk::kJudge + QStringLiteral(".dD"), v(0.01));
    }
    if (eA == AsmAction::Full) {
        sc.insert(trunk::kLoop + QStringLiteral(".axisX"), v(1.0));
        sc.insert(trunk::kLoop + QStringLiteral(".axisY"), v(2.0));
        sc.insert(trunk::kLoop + QStringLiteral(".axisD"), v(0.5));
        sc.insert(trunk::kLoop + QStringLiteral(".loops"), v(1));
    }
    if (eA == AsmAction::Recheck || eA == AsmAction::Full) {
        sc.insert(trunk::kRecheck + QStringLiteral(".dX"), v(dDev));
        sc.insert(trunk::kRecheck + QStringLiteral(".dY"), v(-dDev));
        sc.insert(trunk::kRecheck + QStringLiteral(".dD"), v(0.01));
    }
    return sc;
}

}   // namespace

TEST_CASE("Q3-T1 中枢残差环：成功的复检 / 全流程带残差才追加（判 NG、计算都不追加），超出 50 丢最旧，最旧在前") {
    HubRig rig;
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    CHECK(rig.pHub->residualHistory().isEmpty());
    auto fireReply = [&](AsmAction eA, double dDev, bool bOk) {
        REQUIRE(rig.pHub->fire(AsmRequest{eA, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
        rig.port.reply(RunOutcome::Done, okScalarsQ3(rig.pRt->def(), eA, dDev), bOk);
    };
    fireReply(AsmAction::Recheck, 0.001, true);    // 20261011 ZJH ① 复检成功带残差：追加
    REQUIRE(rig.pHub->last().bOk);
    QVector<quartz::align::Pose> vec = rig.pHub->residualHistory();
    REQUIRE(vec.size() == 1);
    CHECK(vec.first().dX == doctest::Approx(0.001));
    CHECK(vec.first().dY == doctest::Approx(-0.001));
    fireReply(AsmAction::Recheck, 0.009, false);   // 20261011 ZJH ② 工位判 NG：不追加（残差不可信）
    CHECK(rig.pHub->residualHistory().size() == 1);
    fireReply(AsmAction::Compute, 0.5, true);      // 20261011 ZJH ③ 计算的偏差是产品偏差、不是残差：不追加
    REQUIRE(rig.pHub->last().bOk);
    CHECK(rig.pHub->residualHistory().size() == 1);
    fireReply(AsmAction::Full, 0.002, true);       // 20261011 ZJH ④ 全流程成功带残差：追加
    REQUIRE(rig.pHub->last().bOk);
    CHECK(rig.pHub->residualHistory().size() == 2);
    for (int i = 0; i < 55; ++i) fireReply(AsmAction::Recheck, 100.0 + i, true);   // 20261011 ZJH ⑤ 再来 55 件：一共 57，留最后 50
    vec = rig.pHub->residualHistory();
    REQUIRE(vec.size() == AsmTriggerHub::kResidualHistory);
    CHECK(vec.first().dX == doctest::Approx(105.0));   // 20261011 ZJH 最旧在前：丢掉前 7 个
    CHECK(vec.last().dX == doctest::Approx(154.0));
}

// ============================================================================
// 20261011 ZJH Q4-T4 计算 / 全流程的回复按实轴写（设计 docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md §2.3）
// ============================================================================

TEST_CASE("Q4-T4 PLC 握手：计算回复按实轴写——UVW 四轴前三根写 B+20..25、第 4 根写 B+50..51（在状态字之前）；UVW 回复没给实轴不回 OK") {
    quartz::align::StageParam st;   // 20261011 ZJH 四轴 UVW
    st.eKind = quartz::align::StageKind::Uvw;
    st.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y1Y2);
    HubRig rig(AsmSections(), st);
    AsmMemoryIo io;
    AsmPlcPoller poller(rig.pHub.get(), &io, kB, 5, 4);   // 20261011 ZJH 四根实轴
    poller.pollOnce();                                     // 20261011 ZJH 第一拍看见命令字 0 才进空闲
    io.poke(kB + plcmap::kCmd, {3});                       // 20261011 ZJH 计算
    poller.pollOnce();
    REQUIRE(rig.port.requests() == 1);
    REQUIRE(waitUntil([&] { return rig.port.hasPending(); }));
    io.clearWriteLog();
    QHash<QString, QVariantList> sc = okScalarsQ3(rig.pRt->def(), AsmAction::Compute, 0.0);   // 20261011 ZJH 虚拟 A = (1, 2, 0.5)
    sc.insert(trunk::kMotionOut + QStringLiteral(".stageAxisCount"), v(4));
    sc.insert(trunk::kMotionOut + QStringLiteral(".stageAxis1"), v(0.9));
    sc.insert(trunk::kMotionOut + QStringLiteral(".stageAxis2"), v(1.49));
    sc.insert(trunk::kMotionOut + QStringLiteral(".stageAxis3"), v(0.41));
    sc.insert(trunk::kMotionOut + QStringLiteral(".stageAxis4"), v(1.0));
    rig.port.reply(RunOutcome::Done, sc);
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusOk);
    Axis3 out;   // 20261011 ZJH B+20..25：前三根实轴（不是虚拟 A）
    REQUIRE(decodeAxis(io.peek(kB + plcmap::kAxisOut, 6), 0, &out));
    CHECK(out.dX == doctest::Approx(0.9));
    CHECK(out.dY == doctest::Approx(1.49));
    CHECK(out.dD == doctest::Approx(0.41));
    CHECK(intToScale(getI32(io.peek(kB + plcmap::kAxisOut4, 2), 0)) == doctest::Approx(1.0));   // 20261011 ZJH 第 4 根
    const auto log = io.writeLog();
    int nAxis4At = -1, nStatusAt = -1;   // 20261011 ZJH 第 4 根要在状态字之前写
    for (int i = 0; i < log.size(); ++i) {
        if (log.at(i).first == kB + plcmap::kAxisOut4 && nAxis4At < 0) nAxis4At = i;
        if (log.at(i).first == kB + plcmap::kStatus && nStatusAt < 0) nStatusAt = i;
    }
    CHECK(nAxis4At >= 0);
    CHECK(nStatusAt > nAxis4At);
    // 20261011 ZJH 第二单：UVW 的回复没给实轴（只有虚拟 A）——不回 OK（PLC 不能拿虚拟位姿当实轴去走）
    io.poke(kB + plcmap::kCmd, {0});
    poller.pollOnce();
    io.poke(kB + plcmap::kCmd, {3});
    poller.pollOnce();
    REQUIRE(rig.port.requests() == 2);
    REQUIRE(waitUntil([&] { return rig.port.hasPending(); }));
    rig.port.reply(RunOutcome::Done, okScalarsQ3(rig.pRt->def(), AsmAction::Compute, 0.0));
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusError);
    CHECK(io.peek(kB + plcmap::kErr) == static_cast<quint16>(AsmErr::Config));
    CHECK(rig.pHub->last().strErr.contains(QStringLiteral("实轴")));
    CHECK(getI32(io.peek(kB + plcmap::kAxisOut4, 2), 0) == 0);   // 20261011 ZJH 没结果：第 4 根也写零，不留上一单的
}

TEST_CASE("Q4-T4 中枢：XYθ 回复照旧取虚拟 A；全流程取闭环的实轴") {
    HubRig rig;   // 20261011 ZJH XYθ
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Compute, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    rig.port.reply(RunOutcome::Done, okScalarsQ3(rig.pRt->def(), AsmAction::Compute, 0.0));
    REQUIRE(rig.pHub->last().bOk);
    CHECK(rig.pHub->last().axisOut.dY == 2.0);
    quartz::align::StageParam st;   // 20261011 ZJH 三轴 UVW 的全流程
    st.eKind = quartz::align::StageKind::Uvw;
    st.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y);
    HubRig ru(AsmSections(), st);
    REQUIRE(ru.pHub->fire(AsmRequest{AsmAction::Full, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    QHash<QString, QVariantList> sc = okScalarsQ3(ru.pRt->def(), AsmAction::Full, 0.001);
    sc.insert(trunk::kLoop + QStringLiteral(".stageAxisCount"), v(3));
    sc.insert(trunk::kLoop + QStringLiteral(".stageAxis1"), v(0.7));
    sc.insert(trunk::kLoop + QStringLiteral(".stageAxis2"), v(0.8));
    sc.insert(trunk::kLoop + QStringLiteral(".stageAxis3"), v(0.9));
    ru.port.reply(RunOutcome::Done, sc);
    REQUIRE(ru.pHub->last().bOk);
    REQUIRE(ru.pHub->last().bHasStageAxes);
    CHECK(ru.pHub->last().stageAxes.nCount == 3);
    CHECK(ru.pHub->last().stageAxes.arrV[2] == 0.9);
}

// ============================================================================
// 20261012 ZJH Q4 整分支评审修正（B-3 / B-10 = A-6）
// ============================================================================

TEST_CASE("Q4R-B3 PLC 握手：UVW 的回复不是 OK 又没给实轴（转不到判 NG）——结果块 B+20..25 写零，不把虚拟 (x, y, D) 当 X1 / X2 / Y 写进去") {
    quartz::align::StageParam st;   // 20261012 ZJH 三轴 UVW
    st.eKind = quartz::align::StageKind::Uvw;
    st.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y);
    HubRig rig(AsmSections(), st);
    AsmMemoryIo io;
    AsmPlcPoller poller(rig.pHub.get(), &io, kB, 5, 3);
    poller.pollOnce();                   // 20261012 ZJH 第一拍看见命令字 0 才进空闲
    io.poke(kB + plcmap::kCmd, {3});     // 20261012 ZJH 计算
    poller.pollOnce();
    REQUIRE(waitUntil([&] { return rig.port.hasPending(); }));
    QHash<QString, QVariantList> sc = okScalarsQ3(rig.pRt->def(), AsmAction::Compute, 0.0);
    sc.insert(trunk::kMotionOut + QStringLiteral(".ok"), v(false));                                  // 20261012 ZJH 运动输出判 NG
    sc.insert(trunk::kMotionOut + QStringLiteral(".err"), v(static_cast<int>(AsmErr::OverRun)));     // 20261012 ZJH 转不到（8）
    sc.insert(trunk::kMotionOut + QStringLiteral(".axisD"), v(12.0));                                // 20261012 ZJH 只有虚拟 A
    rig.port.reply(RunOutcome::Done, sc, false);
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusNg);
    CHECK(io.peek(kB + plcmap::kErr) == static_cast<quint16>(AsmErr::OverRun));
    const QVector<quint16> w = io.peek(kB + plcmap::kAxisOut, 6);   // 20261012 ZJH 结果块前六个字（X1 / X2 / Y）
    for (quint16 x : w) CHECK(x == 0);
}

TEST_CASE("Q4R-B10 PLC 握手：四轴第 4 根编不进 32 位——同前三根一样整块清零、改报 4 / 计算失败（不静默写 0 还回 OK）") {
    quartz::align::StageParam st;   // 20261012 ZJH 四轴 UVW
    st.eKind = quartz::align::StageKind::Uvw;
    st.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y1Y2);
    HubRig rig(AsmSections(), st);
    AsmMemoryIo io;
    AsmPlcPoller poller(rig.pHub.get(), &io, kB, 5, 4);
    poller.pollOnce();
    io.poke(kB + plcmap::kCmd, {3});
    poller.pollOnce();
    REQUIRE(waitUntil([&] { return rig.port.hasPending(); }));
    QHash<QString, QVariantList> sc = okScalarsQ3(rig.pRt->def(), AsmAction::Compute, 0.0);
    sc.insert(trunk::kMotionOut + QStringLiteral(".stageAxisCount"), v(4));
    sc.insert(trunk::kMotionOut + QStringLiteral(".stageAxis1"), v(0.9));
    sc.insert(trunk::kMotionOut + QStringLiteral(".stageAxis2"), v(1.49));
    sc.insert(trunk::kMotionOut + QStringLiteral(".stageAxis3"), v(0.41));
    sc.insert(trunk::kMotionOut + QStringLiteral(".stageAxis4"), v(3.0e6));   // 20261012 ZJH × 1000 超出 32 位
    rig.port.reply(RunOutcome::Done, sc);
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusError);
    CHECK(io.peek(kB + plcmap::kErr) == static_cast<quint16>(AsmErr::ComputeFailed));
    for (quint16 x : io.peek(kB + plcmap::kAxisOut, 6)) CHECK(x == 0);
    CHECK(getI32(io.peek(kB + plcmap::kAxisOut4, 2), 0) == 0);
}

TEST_CASE("Q6-T4 中枢借用：借出时 fire 回忙并点名借用者、不下发；第二个借用者被拒；还了 fire 恢复；动作在跑时借不到、没借的人还不放别人的忙") {
    HubRig rig;
    QString strWhy;
    REQUIRE(rig.pHub->borrow(QStringLiteral("精度体检"), &strWhy));
    CHECK(rig.pHub->busy());
    CHECK(rig.pHub->borrower() == QStringLiteral("精度体检"));
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    CHECK_FALSE(rig.pHub->fire(AsmRequest{AsmAction::Compute, AsmSource::Plc, -1, 0}, &nReq, &eErr, &strMsg));
    CHECK(eErr == AsmErr::Busy);
    CHECK(strMsg.contains(QStringLiteral("精度体检")));   // 20261012 ZJH 点名借用者
    CHECK(rig.port.requests() == 0);                      // 20261012 ZJH 不下发
    // 20261102 ZJH 第 2 刀 P2（U1）：切品种去掉了（原来这里核借出期间切品种也回忙）
    CHECK_FALSE(rig.pHub->borrow(QStringLiteral("别人"), &strWhy));
    CHECK(strWhy.contains(QStringLiteral("精度体检")));
    rig.pHub->giveBack(QStringLiteral("别人"));   // 20261012 ZJH 评审 A-M2：不是借用者本人还：不放
    CHECK(rig.pHub->busy());
    CHECK(rig.pHub->borrower() == QStringLiteral("精度体检"));
    rig.pHub->giveBack(QStringLiteral("精度体检"));
    CHECK_FALSE(rig.pHub->busy());
    CHECK(rig.pHub->borrower().isEmpty());
    rig.pHub->giveBack(QStringLiteral("精度体检"));   // 20261012 ZJH 重复还：无害
    CHECK_FALSE(rig.pHub->busy());
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Compute, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    CHECK_FALSE(rig.pHub->borrow(QStringLiteral("精度体检"), &strWhy));   // 20261012 ZJH 动作在跑：借不到
    CHECK_FALSE(strWhy.isEmpty());
    rig.pHub->giveBack(QStringLiteral("精度体检"));   // 20261012 ZJH 没借到的人还一次：不能把正在跑的动作的忙放掉
    CHECK(rig.pHub->busy());
}

// ============================================================================
// 20261012 ZJH Q9a-T4 机器人请求（设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §1.6）
// ============================================================================

namespace {

// 20261012 ZJH 计算段五个工步都成：A 在运动输出、P 在判定（同 Q1-7 PLC 握手的回复）
QHash<QString, QVariantList> computeOk(double dX, double dY, double dD) {
    return {{QStringLiteral("像素转世界.ok"), v(true)}, {QStringLiteral("补偿.ok"), v(true)}, {QStringLiteral("对位求解.ok"), v(true)},
            {QStringLiteral("超限与精度判定.ok"), v(true)}, {QStringLiteral("运动输出.ok"), v(true)},
            {QStringLiteral("运动输出.axisX"), v(dX)}, {QStringLiteral("运动输出.axisY"), v(dY)}, {QStringLiteral("运动输出.axisD"), v(dD)},
            {QStringLiteral("超限与精度判定.dX"), v(0.0)}, {QStringLiteral("超限与精度判定.dY"), v(0.0)}, {QStringLiteral("超限与精度判定.dD"), v(0.0)}};
}

}   // namespace

TEST_CASE("Q9a-T4 robot request: REQ <action> [product] [part] parses numbers and names case-insensitively; not-a-request and bad requests are told apart and echo the action; OK / NG replies fill the templates") {
    const AsmRobotReqDef def;
    AsmRequest r;
    QString strCmd, strErr;
    REQUIRE(asmRobotParseRequest(def, "REQ 5 2 123", &r, &strCmd, &strErr) == AsmRobotReqParse::Ok);
    CHECK(r.eAction == AsmAction::Full);
    CHECK(r.nProduct == 1);   // 20261012 ZJH 品种 1 起
    CHECK(r.nPartNo == 123);
    CHECK(strCmd == QStringLiteral("5"));
    REQUIRE(asmRobotParseRequest(def, "req,full", &r, &strCmd, &strErr) == AsmRobotReqParse::Ok);
    CHECK(r.eAction == AsmAction::Full);
    CHECK(r.nProduct == -1);
    CHECK(r.nPartNo == 0);
    CHECK(strCmd == QStringLiteral("full"));
    REQUIRE(asmRobotParseRequest(def, "REQ calib 0", &r, &strCmd, &strErr) == AsmRobotReqParse::Ok);
    CHECK(r.eAction == AsmAction::Calibrate);
    CHECK(r.nProduct == -1);   // 20261012 ZJH 0 = 不换
    CHECK(asmRobotParseRequest(def, "REQUEST 5", &r, &strCmd, &strErr) == AsmRobotReqParse::NotRequest);   // 20261012 ZJH 词边界
    CHECK(asmRobotParseRequest(def, "HELLO", &r, &strCmd, &strErr) == AsmRobotReqParse::NotRequest);
    CHECK(asmRobotParseRequest(def, "REQ 10", &r, &strCmd, &strErr) == AsmRobotReqParse::Bad);   // 20261013 ZJH Q9c 评审 A-I2：9 成了记抓取位
    CHECK(strCmd == QStringLiteral("10"));
    CHECK(strErr.contains(QStringLiteral("10")));
    CHECK(asmRobotParseRequest(def, "REQ", &r, &strCmd, &strErr) == AsmRobotReqParse::Bad);
    CHECK(strCmd.isEmpty());
    CHECK(asmRobotParseRequest(def, "REQ 5 x", &r, &strCmd, &strErr) == AsmRobotReqParse::Bad);
    CHECK(strErr.contains(QStringLiteral("x")));
    CHECK(asmRobotParseRequest(def, "REQ 5 -1", &r, &strCmd, &strErr) == AsmRobotReqParse::Bad);
    CHECK(asmRobotParseRequest(def, "REQ 5 1 abc", &r, &strCmd, &strErr) == AsmRobotReqParse::Bad);
    CHECK(strErr.contains(QStringLiteral("abc")));
    CHECK(asmRobotParseRequest(def, "REQ 5 1 2 3", &r, &strCmd, &strErr) == AsmRobotReqParse::Bad);
    // 20261012 ZJH 回复：实轴优先，没实轴取虚拟轴位，都没有写 0
    AsmCompletion c;
    c.bOk = true;
    c.bHasStageAxes = true;
    c.stageAxes.nCount = 3;
    c.stageAxes.arrV = {12.5, -3.125, 0.5, 0.0};
    c.bHasAxis = true;
    c.axisOut = Axis3{99.0, 99.0, 99.0};
    c.bHasDev = true;
    c.poseDev = quartz::align::Pose{0.001, -0.002, 0.0};
    c.nLoops = 2;
    c.req.nPartNo = 123;
    CHECK(asmRobotFormatOk(def, QStringLiteral("5"), c) == QByteArrayLiteral("OK 5 12.500,-3.125,0.500,0.001,-0.002,0.000,2"));
    AsmCompletion vNo = c;
    vNo.bHasStageAxes = false;
    CHECK(asmRobotFormatOk(def, QStringLiteral("5"), vNo).startsWith("OK 5 99.000,99.000,99.000,"));
    AsmCompletion n;
    n.bOk = true;
    CHECK(asmRobotFormatOk(def, QStringLiteral("1"), n) == QByteArrayLiteral("OK 1 0.000,0.000,0.000,0.000,0.000,0.000,0"));
    AsmRobotReqDef t = def;
    t.strOk = QStringLiteral("FIN {cmd} {part} {x}");
    t.nDecimals = 1;
    CHECK(asmRobotFormatOk(t, QStringLiteral("FULL"), c) == QByteArrayLiteral("FIN FULL 123 12.5"));
    CHECK(asmRobotFormatNg(def, QStringLiteral("5"), AsmErr::Busy, 0) == QByteArrayLiteral("NG 5 1"));
    CHECK(asmRobotFormatNg(def, QString(), AsmErr::UnknownCommand, 0) == QByteArrayLiteral("NG ? 2"));
    AsmRobotReqDef g = def;
    g.strNg = QStringLiteral("NG {cmd} {err} {part}");
    CHECK(asmRobotFormatNg(g, QStringLiteral("3"), AsmErr::OverRun, 77) == QByteArrayLiteral("NG 3 8 77"));
}

TEST_CASE("Q9a-T4 robot request listener: a request fires the hub with source robot, product and part; the reply goes out on completion; while busy another request gets NG busy; NG and errors carry the code; other lines are ignored") {
    HubRig rig;
    quartz::test::AsmMemoryLineIo io;
    AsmRobotListener lis(rig.pHub.get(), &io, AsmRobotReqDef{});
    lis.pollOnce();   // 20261012 ZJH 第一拍：队列是空的 → 空闲
    io.push(0, "REQ 3 1 77");   // 20261102 ZJH 第 2 刀：品种写 1 = 不换（写 2 起回 NG 3）
    lis.pollOnce();
    REQUIRE(rig.port.requests() == 1);
    const RunRequest req = rig.port.lastRequest();
    CHECK(req.nPartNo == 77);
    CHECK(overrideOf(req, trunk::kAction, QStringLiteral("action")).toInt() == 3);
    CHECK(overrideOf(req, trunk::kAction, QStringLiteral("source")).toInt() == static_cast<int>(AsmSource::Robot));
    CHECK(rig.pRt->def().nProduct == 0);   // 20261102 ZJH 第 2 刀：不切品种
    CHECK(lis.busy());
    CHECK(io.sent().isEmpty());   // 20261012 ZJH 没做完不回
    io.push(0, "REQ 5");          // 20261012 ZJH 忙：当场回 NG 忙，手上那一单照等
    lis.pollOnce();
    REQUIRE(io.sent().size() == 1);
    CHECK(io.sent().at(0) == QByteArrayLiteral("NG 5 1"));
    CHECK(rig.port.requests() == 1);
    io.push(0, "HELLO");          // 20261012 ZJH 不是请求：不回
    lis.pollOnce();
    CHECK(io.sent().size() == 1);
    rig.port.reply(RunOutcome::Done, computeOk(1.234, 0.0, -0.5));
    lis.pollOnce();
    REQUIRE(io.sent().size() == 2);
    INFO(io.sent().at(1).toStdString());
    CHECK(io.sent().at(1).startsWith("OK 3 1.234,0.000,-0.500,"));
    CHECK_FALSE(lis.busy());
    CHECK(lis.lastRequestText().contains(QStringLiteral("REQ 3 1 77")));
    CHECK(lis.lastRequestText().contains(QStringLiteral("OK 3")));
    // 20261012 ZJH 判 NG：超限 → NG 3 8
    io.push(0, "REQ 3");
    lis.pollOnce();
    rig.port.reply(RunOutcome::Done, {{QStringLiteral("超限与精度判定.ok"), v(false)}, {QStringLiteral("超限与精度判定.err"), v(static_cast<int>(AsmErr::OverRun))}}, false);
    lis.pollOnce();
    CHECK(io.sent().last() == QByteArrayLiteral("NG 3 8"));
    // 20261012 ZJH 认不出 → NG 10 2（20261013 ZJH Q9c 评审 A-I2：9 成了记抓取位）；品种越界 → NG 5 3（中枢拒，不下发）
    io.push(0, "REQ 10");
    lis.pollOnce();
    CHECK(io.sent().last() == QByteArrayLiteral("NG 10 2"));
    io.push(0, "REQ 5 9");
    lis.pollOnce();
    CHECK(io.sent().last() == QByteArrayLiteral("NG 5 3"));
    CHECK(rig.port.requests() == 2);
}

TEST_CASE("Q9a-T4 robot request listener: requests queued before it started are answered aborted and not run; after quiesce new requests are answered aborted; stopping while busy answers aborted, or the completion if it already came; the thread runs a whole exchange") {
    {
        HubRig rig;
        quartz::test::AsmMemoryLineIo io;
        AsmRobotListener lis(rig.pHub.get(), &io, AsmRobotReqDef{});
        io.push(0, "REQ 5 1 9");   // 20261012 ZJH 上次留下的
        lis.pollOnce();
        CHECK(io.sent() == QList<QByteArray>{QByteArrayLiteral("NG 5 12")});
        CHECK(rig.port.requests() == 0);
        lis.quiesce();             // 20261012 ZJH 拆工位中
        io.push(0, "REQ 5");
        lis.pollOnce();
        CHECK(io.sent().last() == QByteArrayLiteral("NG 5 12"));
        CHECK(rig.port.requests() == 0);
    }
    {
        HubRig rig;
        quartz::test::AsmMemoryLineIo io;
        AsmRobotReqDef def;
        def.strNg = QStringLiteral("NG {cmd} {err} {part}");
        AsmRobotListener lis(rig.pHub.get(), &io, def);
        lis.pollOnce();
        io.push(0, "REQ 5 0 42");
        lis.pollOnce();
        REQUIRE(lis.busy());
        lis.stop();   // 20261012 ZJH 中枢还没回：回被中止（带件号）
        CHECK(io.sent() == QList<QByteArray>{QByteArrayLiteral("NG 5 12 42")});
        CHECK_FALSE(lis.busy());
        lis.stop();   // 20261012 ZJH 幂等：不再回
        CHECK(io.sent().size() == 1);
    }
    {
        HubRig rig;
        quartz::test::AsmMemoryLineIo io;
        AsmRobotListener lis(rig.pHub.get(), &io, AsmRobotReqDef{});
        lis.pollOnce();
        io.push(0, "REQ 3");
        lis.pollOnce();
        rig.port.reply(RunOutcome::Done, computeOk(1.0, 2.0, 0.0));   // 20261012 ZJH 完成到了、还没轮到回
        lis.stop();
        REQUIRE(io.sent().size() == 1);
        CHECK(io.sent().at(0).startsWith("OK 3 1.000,2.000,"));
    }
    {
        HubRig rig;
        quartz::test::AsmMemoryLineIo io;
        AsmRobotListener lis(rig.pHub.get(), &io, AsmRobotReqDef{});
        io.push(0, "REQ 6");   // 20261012 ZJH 起之前就在队列里的：start 当场回被中止
        QString strErr;
        REQUIRE(lis.start(&strErr));
        CHECK(io.sent() == QList<QByteArray>{QByteArrayLiteral("NG 6 12")});
        CHECK_FALSE(lis.start(&strErr));   // 20261012 ZJH 已在跑
        io.push(0, "REQ 3");                // 20261012 ZJH 起之后马上到的：照常接
        REQUIRE(waitUntil([&] { return rig.port.hasPending(); }));
        rig.port.reply(RunOutcome::Done, computeOk(0.5, 0.0, 0.0));
        REQUIRE(waitUntil([&] { return io.sent().size() == 2; }));
        CHECK(io.sent().last().startsWith("OK 3 0.500,"));
        lis.stop();
    }
}

// ============================================================================
// 20261012 ZJH Q9a 整分支评审修正（第 1 批）：别的来源的完成不冲掉本单、回复里偏差的轴向、回复发不出去
// ============================================================================

namespace {

// 20261012 ZJH 计算段五个工步都成、判定给出产品偏差 (devX, devY, devD)
QHash<QString, QVariantList> computeOkDev(double dX, double dY, double dD, double dDevX, double dDevY, double dDevD) {
    QHash<QString, QVariantList> sc = computeOk(dX, dY, dD);   // 20261012 ZJH 先拿缺省（偏差 0）
    sc.insert(QStringLiteral("超限与精度判定.dX"), v(dDevX));
    sc.insert(QStringLiteral("超限与精度判定.dY"), v(dDevY));
    sc.insert(QStringLiteral("超限与精度判定.dD"), v(dDevD));
    return sc;   // 20261012 ZJH 交回
}

}   // namespace

TEST_CASE("Q9a review A-I7 PLC handshake / robot request: a completion from another source between ours and the next beat does not wipe ours - the PLC still gets status 2, the robot still gets its reply") {
    {   // 20261012 ZJH PLC 命令字
        HubRig rig;
        AsmMemoryIo io;
        AsmPlcPoller poller(rig.pHub.get(), &io, kB, 5);
        poller.pollOnce();                    // 20261012 ZJH 第一拍看见命令字 0 才进空闲
        io.poke(kB + plcmap::kCmd, {3});      // 20261012 ZJH 计算
        poller.pollOnce();
        REQUIRE(io.peek(kB + plcmap::kStatus) == plcmap::kStatusBusy);
        REQUIRE(waitUntil([&] { return rig.port.hasPending(); }));
        rig.port.reply(RunOutcome::Done, computeOk(1.234, 0.0, -0.5));   // 20261012 ZJH PLC 这一单完成（轮询还没轮到写）
        quint64 nUi = 0;                      // 20261012 ZJH 界面抢着发一个动作、很快完成
        AsmErr eErr = AsmErr::None;
        QString strWhy;
        REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Compute, AsmSource::Manual, -1, 0}, &nUi, &eErr, &strWhy));
        rig.port.reply(RunOutcome::Done, computeOk(9.0, 9.0, 0.0));
        poller.pollOnce();
        CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusOk);   // 20261012 ZJH 原来：「最后一次」被界面那单冲掉，一直忙
        Axis3 out;
        REQUIRE(decodeAxis(io.peek(kB + plcmap::kAxisOut, 6), 0, &out));
        CHECK(out.dX == doctest::Approx(1.234));   // 20261012 ZJH 写的是 PLC 那一单
    }
    {   // 20261012 ZJH 机器人请求
        HubRig rig;
        quartz::test::AsmMemoryLineIo io;
        AsmRobotListener lis(rig.pHub.get(), &io, AsmRobotReqDef{});
        lis.pollOnce();
        io.push(0, "REQ 3");
        lis.pollOnce();
        REQUIRE(lis.busy());
        rig.port.reply(RunOutcome::Done, computeOk(1.0, 2.0, 0.0));   // 20261012 ZJH 机器人这一单完成（监听线程还没轮到回）
        quint64 nUi = 0;
        AsmErr eErr = AsmErr::None;
        QString strWhy;
        REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Compute, AsmSource::Manual, -1, 0}, &nUi, &eErr, &strWhy));
        rig.port.reply(RunOutcome::Done, computeOk(5.0, 6.0, 0.0));
        lis.pollOnce();
        REQUIRE(io.sent().size() == 1);
        CHECK(io.sent().at(0).startsWith("OK 3 1.000,2.000,"));   // 20261012 ZJH 回的是机器人那一单
        CHECK_FALSE(lis.busy());
    }
}

TEST_CASE("Q9a review A-I4 robot request: the OK reply's dx / dy / dd use the same axes as x / y / rz - the robot stage's controller sign (default +1 -1 -1); other stages stay in platform coordinates") {
    AsmCompletion c;   // 20261012 ZJH 一次成功的计算
    c.bOk = true;
    c.bHasStageAxes = true;
    c.stageAxes.nCount = 3;
    c.stageAxes.arrV = {10.0, -20.0, 1.5, 0.0};
    c.bHasDev = true;
    c.poseDev = quartz::align::Pose{0.2, 0.3, 0.1};
    CHECK(asmRobotFormatOk(AsmRobotReqDef{}, QStringLiteral("3"), c, quartz::align::AxisSign{1, -1, -1}) == QByteArrayLiteral("OK 3 10.000,-20.000,1.500,0.200,-0.300,-0.100,0"));
    CHECK(asmRobotFormatOk(AsmRobotReqDef{}, QStringLiteral("3"), c) == QByteArrayLiteral("OK 3 10.000,-20.000,1.500,0.200,0.300,0.100,0"));
    // 20261012 ZJH 轴向从哪来：机械手平台取控制器轴向，别的平台 +1
    AssemblyDef d;
    d.stage.eKind = quartz::align::StageKind::Robot;
    d.stage.robot.sign = quartz::align::AxisSign{-1, 1, -1};
    const quartz::align::AxisSign sR = asmControllerSign(d);
    CHECK((sR.nX == -1 && sR.nY == 1 && sR.nD == -1));
    d.stage.eKind = quartz::align::StageKind::Uvw;
    const quartz::align::AxisSign sU = asmControllerSign(d);
    CHECK((sU.nX == 1 && sU.nY == 1 && sU.nD == 1));
    // 20261012 ZJH 监听器把轴向带进回复
    HubRig rig;
    quartz::test::AsmMemoryLineIo io;
    AsmRobotListener lis(rig.pHub.get(), &io, AsmRobotReqDef{}, quartz::align::AxisSign{1, -1, -1});
    lis.pollOnce();
    io.push(0, "REQ 3");
    lis.pollOnce();
    rig.port.reply(RunOutcome::Done, computeOkDev(1.0, 2.0, 0.0, 0.2, 0.3, 0.1));
    lis.pollOnce();
    REQUIRE(io.sent().size() == 1);
    INFO(io.sent().at(0).toStdString());
    CHECK(io.sent().at(0).endsWith(",0.200,-0.300,-0.100,0"));
}

TEST_CASE("Q9a review A-T10 robot request listener: a reply that cannot be sent (link down) is noted as not sent, the listener goes idle and takes the next request") {
    HubRig rig;
    quartz::test::AsmMemoryLineIo io;
    AsmRobotListener lis(rig.pHub.get(), &io, AsmRobotReqDef{});
    lis.pollOnce();
    io.push(0, "REQ 3");
    lis.pollOnce();
    REQUIRE(lis.busy());
    io.setLinkUp(false);   // 20261012 ZJH 回复之前链路断了
    rig.port.reply(RunOutcome::Done, computeOk(1.0, 2.0, 0.0));
    lis.pollOnce();
    CHECK_FALSE(lis.busy());
    CHECK(io.sent().isEmpty());
    CHECK(lis.lastRequestText().contains(QStringLiteral("没发出去")));
    io.setLinkUp(true);    // 20261012 ZJH 链路回来：下一单照接
    io.push(0, "REQ 1");
    lis.pollOnce();
    CHECK(rig.port.requests() == 2);
    CHECK(lis.busy());
}

// ============================================================================
// 20261013 ZJH Q9c-T4 拾取的回复、记抓取位与清槽（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §3.5、§5、裁定 Q9c-R5 / R14）
// ============================================================================

namespace {

// 20261013 ZJH 拾取段开着的可选工段
AsmSections pickSections() {
    AsmSections s;
    s.bPick = true;
    return s;
}

// 20261013 ZJH 拾取成了的回复：拍料、拾取求解都出 ok，抓取位姿与料偏差在拾取求解
QHash<QString, QVariantList> pickOk(double dX, double dY, double dD) {
    return {{QStringLiteral("拍照定位·料.ok"), v(true)}, {QStringLiteral("拾取求解.ok"), v(true)},
            {QStringLiteral("拾取求解.axisX"), v(dX)}, {QStringLiteral("拾取求解.axisY"), v(dY)}, {QStringLiteral("拾取求解.axisD"), v(dD)},
            {QStringLiteral("拾取求解.devX"), v(0.25)}, {QStringLiteral("拾取求解.devY"), v(-0.5)}, {QStringLiteral("拾取求解.devD"), v(10.0)}};
}

// 20261013 ZJH 审计收进内存（同 TestAsmCreate 的做法；结束时复位日志单例并删目录）
struct PickAuditCapture {
    struct MemorySink : quartz::foundation::ILogSink {
        void write(const quartz::foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
        QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }
        mutable QMutex mutex;
        QStringList lines;
    };
    PickAuditCapture() : strDir(QDir::tempPath() + QStringLiteral("/quartz_asmpick_log_") + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);
        quartz::foundation::Logger::instance().resetForTests();
        pMem = std::make_shared<MemorySink>();
        quartz::foundation::Logger::instance().addSink(pMem);
        quartz::foundation::LoggerConfig c;
        c.strDir = strDir;
        REQUIRE(quartz::foundation::Logger::instance().start(c));
    }
    ~PickAuditCapture() {
        quartz::foundation::Logger::instance().resetForTests();
        QDir(strDir).removeRecursively();
    }
    // 20261013 ZJH 含 strKey 的审计行
    QStringList lines(const QString& strKey) {
        REQUIRE(quartz::foundation::Logger::instance().flush());
        QStringList lst;
        for (const QString& s : pMem->snapshot()) {
            if (s.contains(QStringLiteral("audit")) && s.contains(strKey)) lst << s;
        }
        return lst;
    }
    QString strDir;
    std::shared_ptr<MemorySink> pMem;
};

// 20261013 ZJH 读不到位姿的运动输出
class BrokenMotion : public IAsmMotion {
public:
    bool moveAbsolute(const Axis3&, int, const std::atomic_bool*, bool*, QString* pErr) override {
        if (pErr) *pErr = QStringLiteral("断线");
        return false;
    }
    bool currentAxis(Axis3*, QString* pErr) override {
        if (pErr) *pErr = QStringLiteral("断线");
        return false;
    }
};

}   // namespace

TEST_CASE("Q9c-T4 hub: action 8 takes the pick pose, the real axes and the part deviation from the pick solve; a missing pose is not OK; teach (7) replies OK without a pose") {
    HubRig rig(pickSections());
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Pick, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    QHash<QString, QVariantList> s = pickOk(12.5, -3.0, 7.0);
    s.insert(QStringLiteral("拾取求解.stageAxisCount"), v(3));
    s.insert(QStringLiteral("拾取求解.stageAxis1"), v(12.5));
    s.insert(QStringLiteral("拾取求解.stageAxis2"), v(-3.0));
    s.insert(QStringLiteral("拾取求解.stageAxis3"), v(7.0));
    rig.port.reply(RunOutcome::Done, s);
    AsmCompletion c = rig.pHub->last();
    CHECK_MESSAGE(c.bOk, c.strErr.toStdString());
    CHECK(c.bHasAxis);
    CHECK(c.axisOut.dX == 12.5);
    CHECK(c.axisOut.dD == 7.0);
    CHECK(c.bHasStageAxes);
    CHECK(c.stageAxes.nCount == 3);
    CHECK(c.bHasDev);
    CHECK(c.poseDev.dY == -0.5);
    CHECK(c.poseDev.dDeg == 10.0);
    // 20261013 ZJH 没给抓取位姿：不回 OK，点名拾取求解
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Pick, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    rig.port.reply(RunOutcome::Done, {{QStringLiteral("拍照定位·料.ok"), v(true)}, {QStringLiteral("拾取求解.ok"), v(true)}});
    c = rig.pHub->last();
    CHECK_FALSE(c.bOk);
    CHECK(c.eErr == AsmErr::Config);
    CHECK(c.strErr.contains(QStringLiteral("拾取求解")));
    // 20261013 ZJH 示教：只要两步都跑了，OK、不带位姿
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::PickTeach, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    rig.port.reply(RunOutcome::Done, {{QStringLiteral("拍照定位·料.ok"), v(true)}, {QStringLiteral("拾取求解.ok"), v(true)}});
    c = rig.pHub->last();
    CHECK_MESSAGE(c.bOk, c.strErr.toStdString());
    CHECK_FALSE(c.bHasAxis);
    // 20261013 ZJH 拾取没示教：错误码 17 原样回（第一个判 NG 的工步定错误码）
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Pick, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    rig.port.reply(RunOutcome::Done, {{QStringLiteral("拍照定位·料.ok"), v(true)}, {QStringLiteral("拾取求解.ok"), v(false)},
                                      {QStringLiteral("拾取求解.err"), v(static_cast<int>(AsmErr::PickNotTaught))}}, false);
    c = rig.pHub->last();
    CHECK_FALSE(c.bOk);
    CHECK(c.eErr == AsmErr::PickNotTaught);
}

TEST_CASE("Q9c-T4 hub on a UVW stage: action 8 without the real axes is not OK (the PLC cannot walk a virtual pose)") {
    quartz::align::StageParam uvw;
    uvw.eKind = quartz::align::StageKind::Uvw;
    HubRig rig(pickSections(), uvw);
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Pick, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    rig.port.reply(RunOutcome::Done, pickOk(1.0, 2.0, 3.0));
    const AsmCompletion c = rig.pHub->last();
    CHECK_FALSE(c.bOk);
    CHECK(c.strErr.contains(QStringLiteral("拾取求解")));
    CHECK(c.strErr.contains(QStringLiteral("实轴")));
}

TEST_CASE("Q9c-T4 PLC: command 8 writes the pick pose and the part deviation into the result block; command 7 writes a zero pose") {
    HubRig rig(pickSections());
    AsmMemoryIo io;
    AsmPlcPoller poller(rig.pHub.get(), &io, kB, 5);
    poller.pollOnce();
    io.poke(kB + plcmap::kCmd, {8});
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kEcho) == 8);
    REQUIRE(rig.port.requests() == 1);
    rig.port.reply(RunOutcome::Done, pickOk(21.5, -7.25, 13.0));
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusOk);
    Axis3 out;
    REQUIRE(decodeAxis(io.peek(kB + plcmap::kAxisOut, 6), 0, &out));
    CHECK(out.dX == doctest::Approx(21.5));
    CHECK(out.dY == doctest::Approx(-7.25));
    CHECK(out.dD == doctest::Approx(13.0));
    Axis3 dev;
    REQUIRE(decodeAxis(io.peek(kB + plcmap::kDev, 6), 0, &dev));
    CHECK(dev.dX == doctest::Approx(0.25));
    CHECK(dev.dD == doctest::Approx(10.0));
    io.poke(kB + plcmap::kCmd, {0});
    poller.pollOnce();
    io.poke(kB + plcmap::kCmd, {7});   // 20261013 ZJH 示教：结果块写零
    poller.pollOnce();
    REQUIRE(rig.port.requests() == 2);
    rig.port.reply(RunOutcome::Done, {{QStringLiteral("拍照定位·料.ok"), v(true)}, {QStringLiteral("拾取求解.ok"), v(true)}});
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusOk);
    REQUIRE(decodeAxis(io.peek(kB + plcmap::kAxisOut, 6), 0, &out));
    CHECK(out.dX == 0.0);
    CHECK(out.dD == 0.0);
}

TEST_CASE("Q9c-T4 robot request: PICK / TEACH / PICKTEACH and 7 / 8 parse; the OK reply carries the pick pose and the deviation in controller axes") {
    const AsmRobotReqDef def;
    AsmRequest r;
    QString strCmd, strErr;
    REQUIRE(asmRobotParseRequest(def, "REQ pick 1 9", &r, &strCmd, &strErr) == AsmRobotReqParse::Ok);
    CHECK(r.eAction == AsmAction::Pick);
    CHECK(r.nPartNo == 9);
    REQUIRE(asmRobotParseRequest(def, "REQ TEACH", &r, &strCmd, &strErr) == AsmRobotReqParse::Ok);
    CHECK(r.eAction == AsmAction::PickTeach);
    REQUIRE(asmRobotParseRequest(def, "REQ PickTeach", &r, &strCmd, &strErr) == AsmRobotReqParse::Ok);
    CHECK(r.eAction == AsmAction::PickTeach);
    REQUIRE(asmRobotParseRequest(def, "REQ 8", &r, &strCmd, &strErr) == AsmRobotReqParse::Ok);
    CHECK(r.eAction == AsmAction::Pick);
    REQUIRE(asmRobotParseRequest(def, "REQ 7", &r, &strCmd, &strErr) == AsmRobotReqParse::Ok);
    CHECK(r.eAction == AsmAction::PickTeach);
    CHECK(asmRobotParseRequest(def, "REQ PICKUP", &r, &strCmd, &strErr) == AsmRobotReqParse::Bad);
    CHECK(strErr.contains(QStringLiteral("PICK")));
    CHECK(strErr.contains(QStringLiteral("1–9")));   // 20261013 ZJH Q9c 评审 A-I2：9 = 记抓取位（GRIP）
    AsmCompletion c;   // 20261013 ZJH 机械手平台：实轴 = 控制器坐标；偏差按控制器轴向 (+1, −1, −1) 换
    c.bOk = true;
    c.bHasStageAxes = true;
    c.stageAxes.nCount = 3;
    c.stageAxes.arrV = {150.0, -20.5, 90.0, 0.0};
    c.bHasDev = true;
    c.poseDev = quartz::align::Pose{0.25, -0.5, 10.0};
    CHECK(asmRobotFormatOk(def, QStringLiteral("PICK"), c, quartz::align::AxisSign{1, -1, -1})
          == QByteArrayLiteral("OK PICK 150.000,-20.500,90.000,0.250,0.500,-10.000,0"));
}

TEST_CASE("Q9c-T4 record grip: the hub borrows, reads the motion output, writes the grip into the vars (saved, audited) and gives back; refused while busy, without motion, or when the read fails") {
    PickAuditCapture audit;
    HubRig rig(pickSections());
    Axis3 axis;
    QString strWhy;
    CHECK_FALSE(rig.pHub->recordGrip(QStringLiteral("记抓取位"), &axis, &strWhy));   // 20261013 ZJH 没有运动输出
    CHECK(strWhy.contains(QStringLiteral("运动输出")));
    CHECK_FALSE(rig.pHub->busy());
    auto pSim = std::make_shared<AsmSimStage>(AsmSimDef());
    pSim->setAxis(Axis3{3.0, -4.0, 5.0});
    rig.pRt->setMotion(pSim);
    quint64 nReq = 0;   // 20261013 ZJH 动作在跑：借不到
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Target, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    CHECK_FALSE(rig.pHub->recordGrip(QStringLiteral("记抓取位"), &axis, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("动作在跑")));
    CHECK_FALSE(rig.pRt->vars().snapshot().pick.bHasGrip);
    rig.port.reply(RunOutcome::Done, {{QStringLiteral("拍照定位·目标.ok"), v(true)}});
    REQUIRE_MESSAGE(rig.pHub->recordGrip(QStringLiteral("记抓取位"), &axis, &strWhy), strWhy.toStdString());
    CHECK(axis.dX == 3.0);
    CHECK(axis.dD == 5.0);
    CHECK_FALSE(rig.pHub->busy());   // 20261013 ZJH 还了
    CHECK(rig.pHub->borrower().isEmpty());
    const AsmVarsData d = rig.pRt->vars().snapshot();
    CHECK(d.pick.bHasGrip);
    CHECK(d.pick.axisGrip.dY == -4.0);
    CHECK(d.pick.nGripMs > 0);
    QFile f(rig.pRt->vars().filePath());   // 20261013 ZJH 当场落盘
    REQUIRE(f.open(QIODevice::ReadOnly));
    CHECK(f.readAll().contains("\"grip\""));
    const QStringList lst = audit.lines(QStringLiteral("记抓取位/装配1/"));
    REQUIRE(lst.size() == 1);
    CHECK(lst.at(0).contains(QStringLiteral("(3.000,-4.000,5.000)")));
    rig.pRt->setMotion(std::make_shared<BrokenMotion>());   // 20261013 ZJH 读不到：拒、照样还
    CHECK_FALSE(rig.pHub->recordGrip(QStringLiteral("记抓取位"), &axis, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("断线")));
    CHECK_FALSE(rig.pHub->busy());
    CHECK_FALSE(rig.pRt->recordGrip(Axis3{std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0}, &strWhy));   // 20261013 ZJH 非有限数不记
}

TEST_CASE("Q9c-T4 clear a teach slot: out of range is refused; an empty slot is a no-op without audit; a taught slot is cleared, saved and audited") {
    PickAuditCapture audit;
    HubRig rig(pickSections());
    QString strWhy;
    const QString strA = rig.pRt->vars().owner();   // 20261013 ZJH Q9c-T6 界面上看到的品种（20261102 ZJH 第 2 刀：这份引擎变量是谁的）
    CHECK_FALSE(rig.pRt->clearPickSlot(strA, -1, &strWhy));
    CHECK_FALSE(rig.pRt->clearPickSlot(strA, kAsmPickSlots, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("越界")));
    CHECK(rig.pRt->clearPickSlot(strA, 2, &strWhy));   // 20261013 ZJH 本来就空
    CHECK(audit.lines(QStringLiteral("拾取示教/装配1/")).isEmpty());
    rig.pRt->vars().update([](AsmVarsData& d) {
        d.pick.vecSlots[2].bValid = true;
        d.pick.vecSlots[2].frame.nMarks = 1;
        d.pick.vecSlots[3].bValid = true;
        d.pick.vecSlots[3].frame.nMarks = 1;
    });
    // 20261013 ZJH Q9c-T6 界面上看的是别的品种（PLC 刚换了）：拒、一槽不动、不记审计（20261102 ZJH 第 2 刀：换过配方）
    CHECK_FALSE(rig.pRt->clearPickSlot(QStringLiteral("assets/别的配方"), 2, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("换过配方")));
    CHECK(rig.pRt->vars().snapshot().pick.vecSlots.at(2).bValid);
    CHECK(audit.lines(QStringLiteral("拾取示教/装配1/")).isEmpty());
    REQUIRE(rig.pRt->clearPickSlot(strA, 2, &strWhy));
    const AsmVarsData d = rig.pRt->vars().snapshot();
    CHECK_FALSE(d.pick.vecSlots.at(2).bValid);
    CHECK(d.pick.vecSlots.at(3).bValid);   // 20261013 ZJH 别的槽不动
    const QStringList lst = audit.lines(QStringLiteral("拾取示教/装配1/"));
    REQUIRE(lst.size() == 1);
    CHECK(lst.at(0).contains(QStringLiteral("槽2")));
    CHECK(lst.at(0).contains(QStringLiteral("清掉")));
    QFile f(rig.pRt->vars().filePath());   // 20261013 ZJH 当场落盘：槽 3 还在、槽 2 没了
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QJsonArray arrSlots = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("pick")).toObject().value(QStringLiteral("slots")).toArray();
    REQUIRE(arrSlots.size() == 1);
    CHECK(arrSlots.at(0).toObject().value(QStringLiteral("slot")).toInt() == 3);
}

// 20261013 ZJH Q9c 评审 A-I2：远程记抓取位（换产时 PLC / 机器人自己示教，缺省来源「记下的」要有入口）——
// PLC 命令字 9：记下来、结果块的轴位写记下的位姿、回 2；中枢忙回 4 / 1、没拾取段回 4 / 16、没运动输出回 4 / 13；示教没记时错误码 18（不是配置错）
TEST_CASE("Q9cR-A PLC command 9 records the grip: the result block carries the recorded pose; busy, no pick section and no motion answer 4 with their codes") {
    {
        HubRig rig(pickSections());
        AsmMemoryIo io;
        AsmPlcPoller poller(rig.pHub.get(), &io, kB, 5);
        poller.pollOnce();
        io.poke(kB + plcmap::kCmd, {9});   // 20261013 ZJH 没运动输出
        poller.pollOnce();
        CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusError);
        CHECK(io.peek(kB + plcmap::kErr) == static_cast<int>(AsmErr::Config));
        CHECK(io.peek(kB + plcmap::kEcho) == 9);
        io.poke(kB + plcmap::kCmd, {0});
        poller.pollOnce();
        auto pSim = std::make_shared<AsmSimStage>(AsmSimDef());
        pSim->setAxis(Axis3{3.0, -4.0, 5.0});
        rig.pRt->setMotion(pSim);
        io.poke(kB + plcmap::kCmd, {9});
        poller.pollOnce();
        CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusOk);
        Axis3 out;
        REQUIRE(decodeAxis(io.peek(kB + plcmap::kAxisOut, 6), 0, &out));
        CHECK(out.dX == doctest::Approx(3.0));
        CHECK(out.dY == doctest::Approx(-4.0));
        CHECK(out.dD == doctest::Approx(5.0));
        CHECK(rig.pRt->vars().snapshot().pick.bHasGrip);
        CHECK(rig.port.requests() == 0);   // 20261013 ZJH 不是主干动作：不跑工位
        CHECK_FALSE(rig.pHub->busy());     // 20261013 ZJH 借了又还
        io.poke(kB + plcmap::kCmd, {0});
        poller.pollOnce();
        quint64 nReq = 0;                  // 20261013 ZJH 动作在跑：借不到 → 4 / 1
        AsmErr eErr = AsmErr::None;
        QString strMsg;
        REQUIRE(rig.pHub->fire(AsmRequest{AsmAction::Target, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
        io.poke(kB + plcmap::kCmd, {9});
        poller.pollOnce();
        CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusError);
        CHECK(io.peek(kB + plcmap::kErr) == static_cast<int>(AsmErr::Busy));
    }
    {
        HubRig rig;   // 20261013 ZJH 没有拾取段 → 4 / 16
        auto pSim = std::make_shared<AsmSimStage>(AsmSimDef());
        rig.pRt->setMotion(pSim);
        AsmMemoryIo io;
        AsmPlcPoller poller(rig.pHub.get(), &io, kB, 5);
        poller.pollOnce();
        io.poke(kB + plcmap::kCmd, {9});
        poller.pollOnce();
        CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusError);
        CHECK(io.peek(kB + plcmap::kErr) == static_cast<int>(AsmErr::SectionAbsent));
        CHECK_FALSE(rig.pRt->vars().snapshot().pick.bHasGrip);
    }
    CHECK(errText(AsmErr::GripNotRecorded).contains(QStringLiteral("抓取位")));
    CHECK(static_cast<int>(AsmErr::GripNotRecorded) == 18);
}

// 20261013 ZJH Q9c 评审 A-I2：机器人请求 GRIP / 9 = 记抓取位：回 OK，{x}{y}{rz} = 记下的位姿；没运动输出回 NG 与 13
TEST_CASE("Q9cR-A robot request GRIP (or 9) records the grip and answers OK with the recorded pose; without motion it answers NG 13") {
    const AsmRobotReqDef def;
    AsmRequest r;
    QString strCmd, strErr;
    CHECK(asmRobotParseRequest(def, "REQ GRIP", &r, &strCmd, &strErr) == AsmRobotReqParse::RecordGrip);
    CHECK(asmRobotParseRequest(def, "REQ grip 0 5", &r, &strCmd, &strErr) == AsmRobotReqParse::RecordGrip);
    CHECK(r.nPartNo == 5);
    CHECK(asmRobotParseRequest(def, "REQ 9", &r, &strCmd, &strErr) == AsmRobotReqParse::RecordGrip);
    HubRig rig(pickSections());
    quartz::test::AsmMemoryLineIo io;
    AsmRobotListener lis(rig.pHub.get(), &io, AsmRobotReqDef{});
    lis.pollOnce();
    io.push(0, "REQ GRIP");   // 20261013 ZJH 没运动输出
    lis.pollOnce();
    REQUIRE(io.sent().size() == 1);
    CHECK(io.sent().at(0) == QByteArrayLiteral("NG GRIP 13"));
    auto pSim = std::make_shared<AsmSimStage>(AsmSimDef());
    pSim->setAxis(Axis3{3.0, -4.0, 5.0});
    rig.pRt->setMotion(pSim);
    io.push(0, "REQ GRIP");
    lis.pollOnce();
    REQUIRE(io.sent().size() == 2);
    INFO(io.sent().at(1).toStdString());
    CHECK(io.sent().at(1).startsWith("OK GRIP 3.000,-4.000,5.000,"));
    CHECK(rig.pRt->vars().snapshot().pick.bHasGrip);
    CHECK(rig.port.requests() == 0);   // 20261013 ZJH 不跑工位
    CHECK_FALSE(lis.busy());
}

// =====================================================================================
// 20261018 ZJH Q13e-T4 数字 I/O 触发（设计 docs/superpowers/specs/2026-10-18-quartz-q13e-io-control-design.md R8、R9）：
// 中枢夹具 + 内存 IO（用例直接设输入）同步一拍一拍核四相握手
// =====================================================================================
namespace {

// 20261018 ZJH 输入 0 = 计算（3）、1 = 全流程（5）、2 = 拍目标（1）；输出 1 忙、2 完成、3 OK、4 NG、5 出错
AsmIoDef ioTrigDef() {
    AsmIoDef d;
    d.bEnabled = true;
    d.strDevice = QStringLiteral("IO1");
    d.nPollMs = 2;
    d.vecActions = {AsmIoAction{3, 0}, AsmIoAction{5, 1}, AsmIoAction{1, 2}};
    d.nBusy = 1;
    d.nDone = 2;
    d.nOk = 3;
    d.nNg = 4;
    d.nError = 5;
    return d;
}

// 20261018 ZJH 中枢 + 内存 IO 板子 + 被测监听器
struct IoTrigRig {
    HubRig                         rig;      // 20261018 ZJH 中枢与假运行口
    quartz::test::MemIoBoard&      board;    // 20261018 ZJH 板子（用例设输入、读输出）
    quartz::vision::IoDevice       dev{quartz::test::memIoVTable(), QStringLiteral("IO1")};   // 20261018 ZJH 监听器借的设备
    std::unique_ptr<AsmIoListener> pLis;     // 20261018 ZJH 被测
    explicit IoTrigRig(const AsmIoDef& def = ioTrigDef()) : board(quartz::test::memIoFresh("asm-io")) {
        REQUIRE(dev.open(QStringLiteral("asm-io"), nullptr));
        pLis = std::make_unique<AsmIoListener>(rig.pHub.get(), &dev, def);
    }
    ~IoTrigRig() { pLis.reset(); }   // 20261018 ZJH 先毁监听器再关设备
    int out(int nLine) { return board.output(nLine); }   // 20261018 ZJH 线上的输出
    // 20261018 ZJH 写序里某根线第一次写成某值是第几笔（没有 = -1）
    static int indexOf(const std::vector<std::pair<int, int>>& vec, int nLine, int nValue) {
        for (size_t i = 0; i < vec.size(); ++i) {
            if (vec[i].first == nLine && vec[i].second == nValue) return static_cast<int>(i);
        }
        return -1;
    }
};

}   // namespace

TEST_CASE("Q13e-T4 io trigger: an action input fires the hub with source IO; busy, then OK before done; done clears when the inputs drop; OK holds until the next job") {
    IoTrigRig r;
    r.pLis->pollOnce();   // 20261018 ZJH 第一拍：清握手输出、进空闲
    CHECK(r.out(1) == 0);
    CHECK(r.out(2) == 0);
    r.board.setInput(0, true);   // 20261018 ZJH 计算
    r.pLis->pollOnce();
    CHECK(r.out(1) == 1);   // 20261018 ZJH 忙
    CHECK(r.out(2) == 0);
    REQUIRE(r.rig.port.requests() == 1);
    CHECK(overrideOf(r.rig.port.lastRequest(), trunk::kAction, QStringLiteral("action")).toInt() == 3);
    CHECK(overrideOf(r.rig.port.lastRequest(), trunk::kAction, QStringLiteral("source")).toInt() == static_cast<int>(AsmSource::Io));
    r.pLis->pollOnce();   // 20261018 ZJH 还没完成：不动
    CHECK(r.out(1) == 1);
    r.board.takeWriteLog();
    r.rig.port.reply(RunOutcome::Done, computeOk(1.0, 2.0, 0.5));
    r.pLis->pollOnce();
    CHECK(r.out(3) == 1);   // 20261018 ZJH OK
    CHECK(r.out(4) == 0);
    CHECK(r.out(5) == 0);
    CHECK(r.out(1) == 0);   // 20261018 ZJH 忙落
    CHECK(r.out(2) == 1);   // 20261018 ZJH 完成
    const auto vecLog = r.board.takeWriteLog();
    const int nOkAt = IoTrigRig::indexOf(vecLog, 3, 1);     // 20261018 ZJH OK 置 1 的那一笔
    const int nDoneAt = IoTrigRig::indexOf(vecLog, 2, 1);   // 20261018 ZJH 完成置 1 的那一笔
    REQUIRE(nOkAt >= 0);
    REQUIRE(nDoneAt >= 0);
    CHECK(nOkAt < nDoneAt);   // 20261018 ZJH PLC 看到完成时结果一定写好了
    CHECK(IoTrigRig::indexOf(vecLog, 1, 0) < nDoneAt);   // 20261018 ZJH 忙先落
    // 20261018 ZJH 输入还按着：保持完成、不接下一单
    r.pLis->pollOnce();
    CHECK(r.rig.port.requests() == 1);
    CHECK(r.out(2) == 1);
    r.board.setInput(0, false);
    r.pLis->pollOnce();
    CHECK(r.out(2) == 0);   // 20261018 ZJH 撤了：完成清
    CHECK(r.out(3) == 1);   // 20261018 ZJH OK 保持到下一单开始
    // 20261018 ZJH 下一单（全流程）：开单先清 OK
    r.board.setInput(1, true);
    r.pLis->pollOnce();
    CHECK(r.out(3) == 0);
    CHECK(r.out(1) == 1);
    REQUIRE(r.rig.port.requests() == 2);
    CHECK(overrideOf(r.rig.port.lastRequest(), trunk::kAction, QStringLiteral("action")).toInt() == 5);
}

TEST_CASE("Q13e-T4 io trigger: an NG result sets NG, other failures set error, and a busy hub is answered error + done without running") {
    IoTrigRig r;
    r.pLis->pollOnce();
    // 20261018 ZJH 超限：NG
    r.board.setInput(0, true);
    r.pLis->pollOnce();
    r.rig.port.reply(RunOutcome::Done, {{QStringLiteral("超限与精度判定.ok"), v(false)}, {QStringLiteral("超限与精度判定.err"), v(static_cast<int>(AsmErr::OverRun))}}, false);
    r.pLis->pollOnce();
    CHECK(r.out(4) == 1);
    CHECK(r.out(5) == 0);
    CHECK(r.out(3) == 0);
    CHECK(r.out(2) == 1);
    r.board.setInput(0, false);
    r.pLis->pollOnce();
    // 20261018 ZJH 被中止：出错
    r.board.setInput(0, true);
    r.pLis->pollOnce();
    r.rig.port.reply(RunOutcome::Aborted);
    r.pLis->pollOnce();
    CHECK(r.out(5) == 1);
    CHECK(r.out(4) == 0);   // 20261018 ZJH 上一单的 NG 在开单时清了
    CHECK(r.out(2) == 1);
    r.board.setInput(0, false);
    r.pLis->pollOnce();
    // 20261018 ZJH 中枢被手动动作占着：不跑、出错 + 完成
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    REQUIRE(r.rig.pHub->fire(AsmRequest{AsmAction::Target, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    const int nBefore = r.rig.port.requests();
    r.board.setInput(0, true);
    r.pLis->pollOnce();
    CHECK(r.rig.port.requests() == nBefore);
    CHECK(r.out(5) == 1);
    CHECK(r.out(2) == 1);
    CHECK(r.out(1) == 0);
}

TEST_CASE("Q13e-T4 io trigger: a completion from another source between ours and the next beat does not wipe ours") {
    IoTrigRig r;
    r.pLis->pollOnce();
    r.board.setInput(0, true);
    r.pLis->pollOnce();
    REQUIRE(r.out(1) == 1);
    r.rig.port.reply(RunOutcome::Done, computeOk(1.0, 2.0, 0.0));   // 20261018 ZJH 我们这一单完成（还没轮到写线）
    quint64 nUi = 0;   // 20261018 ZJH 界面抢着发一个动作、很快判 NG
    AsmErr eErr = AsmErr::None;
    QString strWhy;
    REQUIRE(r.rig.pHub->fire(AsmRequest{AsmAction::Compute, AsmSource::Manual, -1, 0}, &nUi, &eErr, &strWhy));
    r.rig.port.reply(RunOutcome::Done, {{QStringLiteral("超限与精度判定.ok"), v(false)}, {QStringLiteral("超限与精度判定.err"), v(static_cast<int>(AsmErr::OverRun))}}, false);
    r.pLis->pollOnce();
    CHECK(r.out(3) == 1);   // 20261018 ZJH 写的是我们那一单（OK），不是界面那单（NG）
    CHECK(r.out(4) == 0);
    CHECK(r.out(2) == 1);
}

TEST_CASE("Q13e-T4 io trigger: an input already high at start is answered error + done and not run; several inputs pick the lowest action code; after quiesce new actions are answered error + done") {
    IoTrigRig r;
    r.board.setInput(1, true);   // 20261018 ZJH 上次停机遗留的全流程
    r.pLis->pollOnce();
    CHECK(r.rig.port.requests() == 0);
    CHECK(r.out(5) == 1);
    CHECK(r.out(2) == 1);
    r.pLis->pollOnce();
    CHECK(r.rig.port.requests() == 0);   // 20261018 ZJH 按着不算新的一单
    r.board.setInput(1, false);
    r.pLis->pollOnce();
    CHECK(r.out(2) == 0);
    // 20261018 ZJH 计算（3）与拍目标（1）同时：取 1
    r.board.setInput(0, true);
    r.board.setInput(2, true);
    r.pLis->pollOnce();
    REQUIRE(r.rig.port.requests() == 1);
    CHECK(overrideOf(r.rig.port.lastRequest(), trunk::kAction, QStringLiteral("action")).toInt() == 1);
    CHECK(r.out(5) == 0);   // 20261018 ZJH 开单清了上一单的出错
    r.rig.port.reply(RunOutcome::Aborted);
    r.pLis->pollOnce();
    r.board.setInput(0, false);
    r.board.setInput(2, false);
    r.pLis->pollOnce();
    // 20261018 ZJH 拆工位中：不接、出错 + 完成
    r.pLis->quiesce();
    r.board.setInput(0, true);
    r.pLis->pollOnce();
    CHECK(r.rig.port.requests() == 1);
    CHECK(r.out(5) == 1);
    CHECK(r.out(2) == 1);
}

TEST_CASE("Q13e-T4 io trigger: stopping while busy writes the completion if it came, otherwise error + done; a read failure does nothing; a busy that cannot be written holds the job") {
    {   // 20261018 ZJH 中枢一直没回：出错 + 完成
        IoTrigRig r;
        r.pLis->pollOnce();
        r.board.setInput(0, true);
        r.pLis->pollOnce();
        REQUIRE(r.out(1) == 1);
        r.pLis->stop();
        CHECK(r.out(5) == 1);
        CHECK(r.out(2) == 1);
        CHECK(r.out(1) == 0);
        r.pLis->stop();   // 20261018 ZJH 幂等
    }
    {   // 20261018 ZJH 完成已到、还没写：照常写回
        IoTrigRig r;
        r.pLis->pollOnce();
        r.board.setInput(0, true);
        r.pLis->pollOnce();
        r.rig.port.reply(RunOutcome::Done, computeOk(1.0, 2.0, 0.0));
        r.pLis->stop();
        CHECK(r.out(3) == 1);
        CHECK(r.out(2) == 1);
    }
    {   // 20261018 ZJH 读不到：这一拍不接；恢复后照接
        IoTrigRig r;
        r.pLis->pollOnce();
        {
            std::lock_guard<std::mutex> lock(r.board.mutex);
            r.board.nFailReadLine = 1;
        }
        r.board.setInput(0, true);
        r.pLis->pollOnce();
        CHECK(r.rig.port.requests() == 0);
        {
            std::lock_guard<std::mutex> lock(r.board.mutex);
            r.board.nFailReadLine = -1;
        }
        r.pLis->pollOnce();
        CHECK(r.rig.port.requests() == 1);
    }
    {   // 20261018 ZJH 忙写不进：这一单不交中枢；写得进了才交
        IoTrigRig r;
        r.pLis->pollOnce();
        {
            std::lock_guard<std::mutex> lock(r.board.mutex);
            r.board.nFailWriteLine = 1;
        }
        r.board.setInput(0, true);
        r.pLis->pollOnce();
        CHECK(r.rig.port.requests() == 0);
        {
            std::lock_guard<std::mutex> lock(r.board.mutex);
            r.board.nFailWriteLine = -1;
        }
        r.pLis->pollOnce();
        CHECK(r.rig.port.requests() == 1);
        CHECK(r.out(1) == 1);
    }
}

TEST_CASE("Q13e-T4 io trigger: the polling thread runs a whole exchange; start refuses twice and refuses a closed device") {
    IoTrigRig r;
    REQUIRE(r.pLis->start(nullptr));
    QString strErr;
    CHECK_FALSE(r.pLis->start(&strErr));
    CHECK_FALSE(strErr.isEmpty());
    // 20261018 ZJH 等第一拍走完（它把握手输出全写一遍 0）再置输入——第一拍就看到 1 会当成上次遗留、回出错 + 完成
    REQUIRE(waitUntil([&] { return !r.board.takeWriteLog().empty(); }));
    r.board.setInput(0, true);
    REQUIRE(waitUntil([&] { return r.rig.port.hasPending(); }));
    r.rig.port.reply(RunOutcome::Done, computeOk(1.0, 2.0, 0.0));
    REQUIRE(waitUntil([&] { return r.out(2) == 1; }));
    CHECK(r.out(3) == 1);
    r.board.setInput(0, false);
    REQUIRE(waitUntil([&] { return r.out(2) == 0; }));
    r.pLis->stop();
    // 20261018 ZJH 设备没开：拒
    quartz::vision::IoDevice closed(quartz::test::memIoVTable(), QStringLiteral("IO9"));
    AsmIoListener lis(r.rig.pHub.get(), &closed, ioTrigDef());
    CHECK_FALSE(lis.start(&strErr));
    CHECK_FALSE(strErr.isEmpty());
}

// 20261018 ZJH Q13e 评审修正（review-a / review-b）：读不到输入时完成照写、第一拍先清握手输出、写失败不置完成、忙落回、NG 码、拆工位窗口里 fire 的那一单当场中止
TEST_CASE("Q13e review io trigger: a completion is written even while the inputs cannot be read (A-M3); the first beat clears handshake outputs left high even if it cannot read (L5)") {
    {
        IoTrigRig r;
        r.pLis->pollOnce();
        r.board.setInput(0, true);
        r.pLis->pollOnce();
        REQUIRE(r.out(1) == 1);
        {
            std::lock_guard<std::mutex> lock(r.board.mutex);
            r.board.bFailRead = true;   // 20261018 ZJH 输入模块掉了、输出模块好的
        }
        r.rig.port.reply(RunOutcome::Done, computeOk(1.0, 2.0, 0.0));
        r.pLis->pollOnce();
        CHECK(r.out(3) == 1);           // 20261018 ZJH OK
        CHECK(r.out(2) == 1);           // 20261018 ZJH 完成
        CHECK(r.out(1) == 0);
    }
    {
        quartz::test::MemIoBoard& b = quartz::test::memIoFresh("asm-io");
        {
            std::lock_guard<std::mutex> lock(b.mutex);
            b.vecOut[2] = 1;            // 20261018 ZJH 上次停线留在线上的完成 / OK
            b.vecOut[3] = 1;
            b.bFailRead = true;
        }
        quartz::vision::IoDevice dev(quartz::test::memIoVTable(), QStringLiteral("IO1"));
        REQUIRE(dev.open(QStringLiteral("asm-io"), nullptr));
        HubRig rig;
        AsmIoListener lis(rig.pHub.get(), &dev, ioTrigDef());
        lis.pollOnce();                 // 20261018 ZJH 读不到也先清
        CHECK(b.output(2) == 0);
        CHECK(b.output(3) == 0);
        CHECK(rig.port.requests() == 0);
    }
}

TEST_CASE("Q13e review io trigger: with an OK write failing, done is not set until the next beat writes OK (L4); a busy that could not be written falls back when the input drops (L7); not converged and recheck out of tolerance are NG (T2)") {
    {
        IoTrigRig r;
        r.pLis->pollOnce();
        r.board.setInput(0, true);
        r.pLis->pollOnce();
        {
            std::lock_guard<std::mutex> lock(r.board.mutex);
            r.board.nFailWriteLine = 3;   // 20261018 ZJH OK 线写不进
        }
        r.rig.port.reply(RunOutcome::Done, computeOk(1.0, 2.0, 0.0));
        r.pLis->pollOnce();
        CHECK(r.out(2) == 0);             // 20261018 ZJH 结果没写好：先不置完成
        {
            std::lock_guard<std::mutex> lock(r.board.mutex);
            r.board.nFailWriteLine = -1;
        }
        r.pLis->pollOnce();
        CHECK(r.out(3) == 1);
        CHECK(r.out(2) == 1);
    }
    {
        IoTrigRig r;
        r.pLis->pollOnce();
        r.board.setInput(0, true);        // 20261018 ZJH 先做成一单：OK = 1
        r.pLis->pollOnce();
        r.rig.port.reply(RunOutcome::Done, computeOk(1.0, 2.0, 0.0));
        r.pLis->pollOnce();
        r.board.setInput(0, false);
        r.pLis->pollOnce();
        REQUIRE(r.out(3) == 1);
        {
            std::lock_guard<std::mutex> lock(r.board.mutex);
            r.board.nFailWriteLine = 3;   // 20261018 ZJH 下一单开单时清 OK 写不进：忙已写成 1、这一单没交中枢
        }
        r.board.setInput(0, true);
        r.pLis->pollOnce();
        CHECK(r.rig.port.requests() == 1);
        CHECK(r.out(1) == 1);
        {
            std::lock_guard<std::mutex> lock(r.board.mutex);
            r.board.nFailWriteLine = -1;
        }
        r.board.setInput(0, false);       // 20261018 ZJH PLC 撤了
        r.pLis->pollOnce();
        CHECK(r.out(1) == 0);             // 20261018 ZJH 忙落回 0（不挂着一个没交出去的忙）
        CHECK(r.rig.port.requests() == 1);
    }
    for (const AsmErr e : {AsmErr::NotConverged, AsmErr::RecheckOutOfTol}) {
        CAPTURE(static_cast<int>(e));
        IoTrigRig r;
        r.pLis->pollOnce();
        r.board.setInput(0, true);        // 20261018 ZJH 计算（判定节点报这个码）
        r.pLis->pollOnce();
        r.rig.port.reply(RunOutcome::Done, {{QStringLiteral("超限与精度判定.ok"), v(false)}, {QStringLiteral("超限与精度判定.err"), v(static_cast<int>(e))}}, false);
        r.pLis->pollOnce();
        CHECK(r.out(4) == 1);             // 20261018 ZJH NG
        CHECK(r.out(5) == 0);
    }
}

TEST_CASE("Q13e review io trigger: an action fired inside the quiesce window is aborted at once (A-M7)") {
    IoTrigRig r;
    r.pLis->pollOnce();
    // 20261018 ZJH 只给用例的钩子：过了 quiesce 检查、发动作之前，拆工位的人恰好 quiesce + 中止中枢
    r.pLis->setBeforeFireForTest([&r] {
        r.pLis->quiesce();
        r.rig.pHub->abort();
    });
    r.board.setInput(0, true);
    r.pLis->pollOnce();
    REQUIRE(r.rig.port.requests() == 1);
    CHECK_FALSE(r.rig.port.aborted().isEmpty());   // 20261018 ZJH 发出去的这一单当场中止了
    r.rig.port.reply(RunOutcome::Aborted);
    r.pLis->pollOnce();
    CHECK(r.out(5) == 1);
    CHECK(r.out(2) == 1);
}

// 20261018 ZJH Q13e 变异 L5（评审 A-M3）：同一个监听器停了再起——stop 不清握手输出的值、start 只把相位拨回第一拍；
// 第一拍必须把上一单留下的 OK 清 0（新建的监听器标志本来就是 0，照不出这一条）
TEST_CASE("Q13e review io trigger: a listener started again after a stop clears the OK left by its previous job on the first beat (L5)") {
    IoTrigRig r;
    r.pLis->pollOnce();                  // 20261018 ZJH 第一拍：进空闲
    r.board.setInput(0, true);           // 20261018 ZJH 计算
    r.pLis->pollOnce();                  // 20261018 ZJH 忙、交中枢
    r.rig.port.reply(RunOutcome::Done, computeOk(1.0, 2.0, 0.0));
    r.pLis->pollOnce();                  // 20261018 ZJH OK、完成
    REQUIRE(r.out(3) == 1);
    r.board.setInput(0, false);
    r.pLis->pollOnce();                  // 20261018 ZJH 撤了：完成落、回空闲（OK 保持到下一单）
    REQUIRE(r.out(2) == 0);
    REQUIRE(r.out(3) == 1);
    r.pLis->stop();                      // 20261018 ZJH 停（没起过线程：只置停止旗）
    QString strErr;
    REQUIRE_MESSAGE(r.pLis->start(&strErr), strErr.toStdString());   // 20261018 ZJH 再起：拨回第一拍
    QElapsedTimer t;
    t.start();
    while (r.out(3) != 0 && t.elapsed() < 3000) QThread::msleep(2);   // 20261018 ZJH 等第一拍
    CHECK(r.out(3) == 0);                // 20261018 ZJH 上一单的 OK 第一拍就清了
    r.pLis->stop();
}

// 20261026 ZJH P2-g1（裁定 P2g-5）：要算偏差的动作（计算 / 全流程 / 复检）有目标+对象位置没设基准——当场拒（19、点名位置），不下发、不忙；拍照照发
// 20261102 ZJH 第 2 刀 P2（U1）：基准随配方（这个运行时那一份），不再随品种切
TEST_CASE("P2-g1 hub: a compute, full or recheck with a target+object position lacking a reference is refused with 19; shots still go; once set it is dispatched") {
    QTemporaryDir tmp;
    AssemblyDef def;
    AsmPosition p;
    p.strName = QStringLiteral("上料1");
    p.strCamera = QStringLiteral("相机1");
    p.eRole = AsmRole::TargetRef;
    p.nPoint = 1;
    p.strStation = QStringLiteral("装配1·上料1");
    def.vecPositions = {p};
    auto pRt = std::make_shared<AsmRuntime>(QStringLiteral("装配1"), def, tmp.path() + QStringLiteral("/装配1"));
    QStringList lstWarn;
    pRt->open(&lstWarn);
    FakeRunPort port;
    AsmTriggerHub hub(pRt, &port);
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    for (AsmAction e : {AsmAction::Compute, AsmAction::Full, AsmAction::Recheck}) {
        INFO(static_cast<int>(e));
        CHECK_FALSE(hub.fire(AsmRequest{e, AsmSource::Plc, -1, 0}, &nReq, &eErr, &strMsg));   // 20261026 ZJH 没设基准
        CHECK(eErr == AsmErr::NoReference);
        CHECK(strMsg.contains(QStringLiteral("上料1")));
        CHECK(strMsg.contains(QStringLiteral("检查器")));   // 20261102 ZJH 第 2 刀 P1：指路检查器（原来指向导第 4 步）
        CHECK_FALSE(hub.busy());
    }
    CHECK(port.requests() == 0);
    REQUIRE(hub.fire(AsmRequest{AsmAction::Object, AsmSource::Plc, -1, 0}, &nReq, &eErr, &strMsg));   // 20261026 ZJH 拍对象照发
    port.reply(RunOutcome::Done);
    CHECK(port.requests() == 1);
    QString strErr;
    REQUIRE_MESSAGE(pRt->setReference(pRt->vars().owner(), QStringLiteral("上料1"), quartz::align::Pose{320.0, 240.0, 0.0}, &strErr), strErr.toStdString());
    REQUIRE(hub.fire(AsmRequest{AsmAction::Compute, AsmSource::Plc, 0, 0}, &nReq, &eErr, &strMsg));   // 20261102 ZJH 设了：照发
    CHECK(port.requests() == 2);
}

// ============================================================================
// 20261029 ZJH 审核 A3-4：拆工位时间窗——中枢在「抢到忙 → 交给工位」之间 abort 不落空；PLC 命令字轮询、机器人请求监听交出动作后再看一眼 quiesce
// ============================================================================

namespace {

// 20261029 ZJH 交给工位的那一下里来了中止：此刻工位还没登记这个请求号（StationRunner 对不认识的号什么都不做）——
// 用例的假口照这个口径：只认已经登记过的号
class AbortInsideRequestPort final : public FakeRunPort {
public:
    std::function<void()> fnInside;   // 20261029 ZJH 登记之前调一下（造「交给工位途中来了中止」）
    bool requestRun(const RunRequest& req, RunReplyFn fn, QString* pErr) override {
        if (fnInside) fnInside();                                    // 20261029 ZJH 还没登记就来了中止
        return FakeRunPort::requestRun(req, std::move(fn), pErr);    // 20261029 ZJH 再登记
    }
    void abortRequest(quint64 nReqId) override {
        if (requests() > 0 && lastRequest().nReqId == nReqId) FakeRunPort::abortRequest(nReqId);   // 20261029 ZJH 认得的号才记
    }
};

}   // namespace

// 20261102 ZJH 第 2 刀 P2（U1）：「抢到忙 → 交给工位」之间中止不落空——原来靠换品种的回调把中止夹进这一段；不再切品种，
// 这一段只剩核基准（纯读快照、没有回调），夹不进去了。待中止的同一套机制由下一条「交的途中来了中止」覆盖
TEST_CASE("audit A3-4 hub: an abort arriving while the request is being handed to the station is applied once it is registered") {
    QTemporaryDir tmp;
    AssemblyDef def;
    def.lstProducts = {QStringLiteral("A")};
    auto pRt = std::make_shared<AsmRuntime>(QStringLiteral("装配1"), def, tmp.path() + QStringLiteral("/装配1"));
    QStringList lstWarn;
    pRt->open(&lstWarn);
    AbortInsideRequestPort port;
    AsmTriggerHub hub(pRt, &port);
    port.fnInside = [&hub] { hub.abort(); };     // 20261029 ZJH 交给工位途中（工位还没登记这个号）来了中止
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    REQUIRE(hub.fire(AsmRequest{AsmAction::Target, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    CHECK(port.aborted() == QVector<quint64>{nReq});   // 20261029 ZJH 登记之后补了一次中止（原来中止落空、照跑）
    port.fnInside = nullptr;
    port.reply(RunOutcome::Aborted);
    CHECK(hub.last().eErr == AsmErr::Aborted);
    REQUIRE(hub.fire(AsmRequest{AsmAction::Target, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));   // 20261029 ZJH 下一单不受影响
    CHECK(port.aborted().size() == 1);
}

TEST_CASE("audit A3-4 PLC poller: an action fired inside the quiesce window is aborted at once (same as the io trigger A-M7)") {
    HubRig rig;
    AsmMemoryIo io;
    AsmPlcPoller poller(rig.pHub.get(), &io, kB, 5);
    poller.pollOnce();                           // 20261029 ZJH 第一拍：命令字 0，进空闲
    // 20261029 ZJH 过了「拆工位中」检查、写「忙」（一次 PLC 往返，最长 2 s）的时候，拆工位的人 quiesce + 中止中枢——那一刻还没有在跑的请求
    io.setHook([&poller, &rig](AsmMemoryIo&, int nAddr, const QVector<quint16>& vec) {
        if (nAddr != kB + plcmap::kStatus || vec.value(0) != plcmap::kStatusBusy) return;   // 20261029 ZJH 只看写「忙」那一笔
        poller.quiesce();
        rig.pHub->abort();
    });
    io.poke(kB + plcmap::kCmd, {3});             // 20261029 ZJH 计算
    poller.pollOnce();
    REQUIRE(rig.port.requests() == 1);           // 20261029 ZJH 交出去了
    CHECK_FALSE(rig.port.aborted().isEmpty());   // 20261029 ZJH 交出去之后看见在拆：当场中止（原来照跑）
    rig.port.reply(RunOutcome::Aborted);
    poller.pollOnce();
    CHECK(io.peek(kB + plcmap::kStatus) == plcmap::kStatusError);                 // 20261029 ZJH 回 4
    CHECK(io.peek(kB + plcmap::kErr) == static_cast<quint16>(AsmErr::Aborted));   // 20261029 ZJH 被中止
}

TEST_CASE("audit A3-4 robot request listener: a request fired inside the quiesce window is aborted at once (same as the io trigger A-M7)") {
    HubRig rig;
    quartz::test::AsmMemoryLineIo io;
    AsmRobotListener lis(rig.pHub.get(), &io, AsmRobotReqDef{});
    lis.pollOnce();                              // 20261029 ZJH 第一拍：队列空 → 空闲
    // 20261029 ZJH 只给用例的钩子：过了 quiesce 检查、交中枢之前，拆工位的人恰好 quiesce + 中止中枢
    lis.setBeforeFireForTest([&lis, &rig] {
        lis.quiesce();
        rig.pHub->abort();
    });
    io.push(0, "REQ 3");
    lis.pollOnce();
    REQUIRE(rig.port.requests() == 1);           // 20261029 ZJH 交出去了
    CHECK_FALSE(rig.port.aborted().isEmpty());   // 20261029 ZJH 当场中止（原来照跑）
    rig.port.reply(RunOutcome::Aborted);
    lis.pollOnce();
    REQUIRE(io.sent().size() == 1);
    CHECK(io.sent().at(0) == QByteArrayLiteral("NG 3 12"));   // 20261029 ZJH 回被中止
}

// ============================================================================
// 20261106 ZJH 现场简化 P4（用户 11-06「全套流程执行应该是PLC触发控制，软件上只需要做好模板……」）：PLC 发标定（动作 6）先核标定来源的 Mark——
// 没训的当场拒、回 20 并点名位置，不下发、不忙；训过照发。被拒的与跑完的都记进「最近一次标定」（调机页 ② 状态行看它）
// ============================================================================

namespace {

// 20261106 ZJH 两台固定相机各一个对象位置：「对象1」没写位置工位（按装配工位名拼）、「对象2」写了
AssemblyDef calibGateDef() {
    AssemblyDef def;
    AsmPosition a;
    a.strName = QStringLiteral("对象1");
    a.strCamera = QStringLiteral("相机1");
    a.eRole = AsmRole::Object;
    AsmPosition b;
    b.strName = QStringLiteral("对象2");
    b.strCamera = QStringLiteral("相机2");
    b.eRole = AsmRole::Object;
    b.strStation = QStringLiteral("装配1·右");
    b.strMarkNode = QStringLiteral("右Mark");
    def.vecPositions = {a, b};
    return def;
}

}   // namespace

TEST_CASE("FieldSimplify P4 hub: a calibration whose source Mark is untrained is refused with 20 naming the position; trained ones are dispatched") {
    QTemporaryDir tmp;
    auto pRt = std::make_shared<AsmRuntime>(QStringLiteral("装配1"), calibGateDef(), tmp.path() + QStringLiteral("/装配1"));
    QStringList lstWarn;
    pRt->open(&lstWarn);
    FakeRunPort port;
    AsmTriggerHub hub(pRt, &port);
    CHECK(static_cast<int>(AsmErr::TemplateNotTrained) == 20);                // 20261106 ZJH 码只能在末尾追加
    CHECK(errText(AsmErr::TemplateNotTrained) == QStringLiteral("标定模板没训"));
    CHECK(hub.lastCalib().nTsMs == 0);                                        // 20261106 ZJH 开机还没发过标定
    QStringList lstAsked;                                                     // 20261106 ZJH 中枢问过的「位置工位|节点」
    QSet<QString> setUntrained{QStringLiteral("装配1·对象1|Mark")};           // 20261106 ZJH 对象1 没训
    hub.setMarkTrainedFn([&lstAsked, &setUntrained](const QString& strSt, const QString& strNode) {
        lstAsked << strSt + QLatin1Char('|') + strNode;
        return !setUntrained.contains(strSt + QLatin1Char('|') + strNode);
    });
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    CHECK_FALSE(hub.fire(AsmRequest{AsmAction::Calibrate, AsmSource::Plc, -1, 0}, &nReq, &eErr, &strMsg));
    CHECK(eErr == AsmErr::TemplateNotTrained);
    CHECK(strMsg.contains(QStringLiteral("「对象1」")));    // 20261106 ZJH 点名没训的
    CHECK_FALSE(strMsg.contains(QStringLiteral("对象2")));  // 20261106 ZJH 训过的不点
    CHECK(strMsg.contains(QStringLiteral("模板制作")));     // 20261106 ZJH 说出路
    CHECK(lstAsked.contains(QStringLiteral("装配1·对象1|Mark")));    // 20261106 ZJH 没写位置工位：按装配工位名拼
    CHECK(lstAsked.contains(QStringLiteral("装配1·右|右Mark")));     // 20261106 ZJH 写了：用它，节点也用它的
    CHECK_FALSE(hub.busy());                                 // 20261106 ZJH 不占忙
    CHECK(port.requests() == 0);                             // 20261106 ZJH 没下发：平台不动
    const AsmCompletion cRej = hub.lastCalib();              // 20261106 ZJH 记进最近一次标定
    CHECK(cRej.nTsMs > 0);
    CHECK(cRej.nReqId == 0);
    CHECK_FALSE(cRej.bOk);
    CHECK(cRej.eErr == AsmErr::TemplateNotTrained);
    CHECK(cRej.req.eSource == AsmSource::Plc);
    CHECK(cRej.strErr == strMsg);
    CHECK(hub.last().nReqId == 0);                           // 20261106 ZJH 「最近一次完成」不受影响
    // 20261106 ZJH 别的动作不核 Mark
    lstAsked.clear();
    REQUIRE(hub.fire(AsmRequest{AsmAction::Object, AsmSource::Plc, -1, 0}, &nReq, &eErr, &strMsg));
    CHECK(lstAsked.isEmpty());
    port.reply(RunOutcome::Done);
    CHECK(hub.lastCalib().eErr == AsmErr::TemplateNotTrained);   // 20261106 ZJH 拍对象的完成不顶掉「最近一次标定」
    // 20261106 ZJH 训好了：照发；跑完记成最近一次标定
    setUntrained.clear();
    REQUIRE(hub.fire(AsmRequest{AsmAction::Calibrate, AsmSource::Plc, -1, 0}, &nReq, &eErr, &strMsg));
    CHECK(port.requests() == 2);
    port.reply(RunOutcome::Done);
    const AsmCompletion cDone = hub.lastCalib();
    CHECK(cDone.nReqId == nReq);
    CHECK(cDone.nTsMs >= cRej.nTsMs);
    CHECK(cDone.req.eAction == AsmAction::Calibrate);
    // 20261106 ZJH 没接判法 = 不核（无头运行器）
    hub.setMarkTrainedFn(nullptr);
    setUntrained.insert(QStringLiteral("装配1·对象1|Mark"));
    REQUIRE(hub.fire(AsmRequest{AsmAction::Calibrate, AsmSource::Plc, -1, 0}, &nReq, &eErr, &strMsg));
    port.reply(RunOutcome::Done);
}

// 20261106 ZJH 现场简化 P4：忙的时候先回忙（标定门在抢到忙之后判，同没设基准），被拒的忙也记进最近一次标定
TEST_CASE("FieldSimplify P4 hub: a calibration fired while busy answers busy before the Mark gate and is still recorded") {
    QTemporaryDir tmp;
    auto pRt = std::make_shared<AsmRuntime>(QStringLiteral("装配1"), calibGateDef(), tmp.path() + QStringLiteral("/装配1"));
    QStringList lstWarn;
    pRt->open(&lstWarn);
    FakeRunPort port;
    AsmTriggerHub hub(pRt, &port);
    int nAsked = 0;   // 20261106 ZJH 问了几次
    hub.setMarkTrainedFn([&nAsked](const QString&, const QString&) { ++nAsked; return false; });
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    REQUIRE(hub.fire(AsmRequest{AsmAction::Object, AsmSource::Plc, -1, 0}, &nReq, &eErr, &strMsg));   // 20261106 ZJH 占住忙
    CHECK_FALSE(hub.fire(AsmRequest{AsmAction::Calibrate, AsmSource::Plc, -1, 0}, &nReq, &eErr, &strMsg));
    CHECK(eErr == AsmErr::Busy);
    CHECK(nAsked == 0);                                   // 20261106 ZJH 忙时不核
    CHECK(hub.lastCalib().eErr == AsmErr::Busy);          // 20261106 ZJH 记下：PLC 发的 6 因为忙没接
    port.reply(RunOutcome::Done);
}
