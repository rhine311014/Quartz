// 20260927 ZJH ③ P1（对照猫头鹰「试跑时输出默认只预览，外加一个开关」）：本地试跑的通信替身（TrialCommAccess）纯逻辑。
// 假校验件按通道名表决定在不在 / 能不能真发 / 校验过不过；假真通道记下收到的每一次调用。
// 钉住四件事：拦截模式写发拦下、读失败；报错与产线同文（通道名写错不去碰真通道）；真发只走能主动去连的主站并当场审计；
// 撤销令牌置位后同一轮剩下的调用改走拦截
#include <doctest/doctest.h>

#include "FakeTrialComm.h"   // 假校验件 / 假真通道（与 TestLocalFlowRunner 共用）
#include "TrialComm.h"

#include <QStringList>

using namespace quartz;
using namespace quartz::ui;
using quartz::test::FakeDryRun;
using quartz::test::FakeLive;

namespace {

TrialCommPlan interceptPlan() {
    TrialCommPlan plan;
    plan.pDryRun = std::make_shared<FakeDryRun>();
    return plan;
}

}   // namespace

TEST_CASE("③ 试跑通信: 拦截模式——写、发拦下并记下上线字节，读失败且说清楚，通道名写错照产线原文") {
    TrialCommAccess acc(interceptPlan(), QStringLiteral("工位1"));
    acc.setNode(QStringLiteral("PLC写"));
    QString strErr;
    CHECK(acc.writeWords(QStringLiteral("plc1"), 10, {1, 2}, &strErr));   // 拦下：校验通过即成功
    acc.setNode(QStringLiteral("发送"));
    CHECK(acc.sendBytes(QStringLiteral("plc1"), QByteArray("OK,1.5"), &strErr));
    acc.setNode(QStringLiteral("PLC读"));
    QVector<quint16> vecOut{99};   // 先放一个旧值：失败时必须清空，不留半份数据
    CHECK_FALSE(acc.readWords(QStringLiteral("plc1"), 20, 3, &vecOut, &strErr));
    CHECK(vecOut.isEmpty());
    CHECK(strErr.contains(QStringLiteral("试跑不读 PLC")));
    CHECK(strErr.contains(QStringLiteral("试跑真发")));   // 告诉人怎么才能读到真值
    const QVector<TrialOutput>& vec = acc.outputs();
    REQUIRE(vec.size() == 3);
    CHECK(vec.at(0).strNode == QStringLiteral("PLC写"));
    CHECK(vec.at(0).kind == TrialOutput::Kind::WriteWords);
    CHECK(vec.at(0).words == QVector<quint16>{1, 2});
    CHECK_FALSE(vec.at(0).bLive);
    CHECK(vec.at(0).bOk);
    CHECK(vec.at(1).strNode == QStringLiteral("发送"));
    CHECK(vec.at(1).bytes == QByteArray("<OK,1.5>"));   // 记的是套壳后的上线字节
    CHECK(vec.at(2).strNode == QStringLiteral("PLC读"));
    CHECK_FALSE(vec.at(2).bOk);
    // 通道名写错：照产线原文失败（列出全部通道），也记一条
    CHECK_FALSE(acc.writeWords(QStringLiteral("plc9"), 0, {1}, &strErr));
    CHECK(strErr == QStringLiteral("通道 plc9 不存在，本方案有：plc1、s1"));
    CHECK_FALSE(acc.sendBytes(QStringLiteral("plc9"), QByteArray("x"), &strErr));
    CHECK_FALSE(acc.readWords(QStringLiteral("plc9"), 0, 1, &vecOut, &strErr));
    CHECK(strErr.contains(QStringLiteral("plc9 不存在")));
    // 校验不过（越界）：产线也会失败——照原文
    CHECK_FALSE(acc.writeWords(QStringLiteral("s1"), 99, {1, 2}, &strErr));
    CHECK(strErr.contains(QStringLiteral("超出映像大小")));
    CHECK(acc.outputs().size() == 7);
}

TEST_CASE("③ 试跑通信: 空写 / 空发与产线一样不发不记；从站发字节恒失败；读数量不对照产线原文") {
    TrialCommAccess acc(interceptPlan(), QStringLiteral("工位1"));
    QString strErr;
    CHECK(acc.writeWords(QStringLiteral("plc1"), 10, {}, &strErr));        // 写零个字：直接成功
    CHECK(acc.sendBytes(QStringLiteral("plc1"), QByteArray(), &strErr));   // 主站空载荷：直接成功
    CHECK(acc.outputs().isEmpty());                                        // 产线一个字节都不发：不记
    CHECK_FALSE(acc.sendBytes(QStringLiteral("s1"), QByteArray(), &strErr));   // 从站：空载荷也失败（产线同）
    CHECK(strErr.contains(QStringLiteral("从站通道 s1 不发字节")));
    QVector<quint16> vecOut;
    CHECK_FALSE(acc.readWords(QStringLiteral("plc1"), 0, 0, &vecOut, &strErr));
    CHECK(strErr == QStringLiteral("读取数量必须为正，收到 0"));
    CHECK(acc.outputs().size() == 2);
}

TEST_CASE("③ 试跑通信: 真发模式——能主动去连的主站走真通道并当场审计；从站只拦截；读回真值") {
    auto pLive = std::make_shared<FakeLive>();
    QStringList lstAudit;   // 收集审计：(操作人|做了什么|从|到)
    TrialCommPlan plan = interceptPlan();
    plan.pLive = pLive;
    plan.pGate = std::make_shared<TrialLiveGate>();
    plan.strActor = QStringLiteral("工程师甲");
    plan.fnAudit = [&lstAudit](const QString& u, const QString& w, const QString& f, const QString& t) { lstAudit << (u + "|" + w + "|" + f + "|" + t); };
    TrialCommAccess acc(plan, QStringLiteral("工位1"));
    acc.setNode(QStringLiteral("PLC写"));
    QString strErr;
    CHECK(acc.writeWords(QStringLiteral("plc1"), 10, {1, 2}, &strErr));
    CHECK(acc.sendBytes(QStringLiteral("plc1"), QByteArray("OK"), &strErr));
    CHECK(pLive->lstCalls == QStringList{QStringLiteral("write plc1 10 2"), QStringLiteral("send plc1 OK")});
    REQUIRE(acc.outputs().size() == 2);
    CHECK(acc.outputs().at(0).bLive);
    CHECK(acc.outputs().at(1).bytes == QByteArray("<OK>"));   // 记录与审计用上线字节
    // 审计当场写、记在派工时的操作人头上，写明工位 / 节点 / 通道与内容
    REQUIRE(lstAudit.size() == 2);
    CHECK(lstAudit.at(0).startsWith(QStringLiteral("工程师甲|试跑真发|工位1/PLC写 → 通道 plc1|写地址 10 共 2 字：1,2")));
    CHECK(lstAudit.at(1).contains(QStringLiteral("发 4 字节：<OK>")));
    // 从站：真发模式下仍只拦截，注明原因；不碰真通道、不进审计
    CHECK(acc.writeWords(QStringLiteral("s1"), 1, {5}, &strErr));
    CHECK(acc.outputs().last().strNote == QStringLiteral("从站通道：试跑不开监听"));
    CHECK_FALSE(acc.outputs().last().bLive);
    QVector<quint16> vecOut;
    CHECK_FALSE(acc.readWords(QStringLiteral("s1"), 1, 1, &vecOut, &strErr));   // 从站读：失败并说清楚
    CHECK(strErr.contains(QStringLiteral("试跑没有读通道 s1")));
    // 主站真读：拿到真值，读不进审计
    CHECK(acc.readWords(QStringLiteral("plc1"), 20, 3, &vecOut, &strErr));
    CHECK(vecOut == QVector<quint16>{7, 8, 9});
    CHECK(acc.outputs().last().words == QVector<quint16>{7, 8, 9});
    CHECK(pLive->lstCalls.size() == 3);
    CHECK(lstAudit.size() == 2);
    // 通道名写错：不去碰真通道，照产线原文（列出全部通道，含从站）
    CHECK_FALSE(acc.writeWords(QStringLiteral("plc9"), 0, {1}, &strErr));
    CHECK(strErr.contains(QStringLiteral("plc1、s1")));
    CHECK(pLive->lstCalls.size() == 3);
    CHECK(plan.pGate->nInFlight.load() == 0);   // 在途登记收干净
}

TEST_CASE("③ 试跑通信: 撤销令牌置位后，同一轮剩下的调用改走拦截、不碰真通道、不进审计") {
    auto pLive = std::make_shared<FakeLive>();
    int nAudit = 0;
    TrialCommPlan plan = interceptPlan();
    plan.pLive = pLive;
    plan.pGate = std::make_shared<TrialLiveGate>();
    plan.fnAudit = [&nAudit](const QString&, const QString&, const QString&, const QString&) { ++nAudit; };
    TrialCommAccess acc(plan, QStringLiteral("工位1"));
    QString strErr;
    CHECK(acc.writeWords(QStringLiteral("plc1"), 1, {1}, &strErr));   // 撤销前：真写
    plan.pGate->bRevoked.store(true);                                  // 开关弹起（产线启动 / 换人 / 关开关……）
    CHECK(acc.writeWords(QStringLiteral("plc1"), 2, {2}, &strErr));   // 撤销后：拦下
    CHECK(acc.outputs().last().strNote.contains(QStringLiteral("真发已关闭")));
    CHECK_FALSE(acc.outputs().last().bLive);
    QVector<quint16> vecOut;
    CHECK_FALSE(acc.readWords(QStringLiteral("plc1"), 3, 1, &vecOut, &strErr));   // 撤销后：不读
    CHECK(strErr.contains(QStringLiteral("真发已关闭")));
    CHECK(pLive->lstCalls.size() == 1);
    CHECK(nAudit == 1);
    CHECK(plan.pGate->nInFlight.load() == 0);
}

TEST_CASE("③ 试跑通信: decideTrialComm——只有手点 + 开关开 + 产线停 + 不是从机才真发") {
    // 16 种组合里只有一种是真发；Auto（改参自动重跑、节点设置窗口、图集批跑）任何组合都拦截
    int nLive = 0;
    for (int nMask = 0; nMask < 16; ++nMask) {
        const TrialOrigin origin = (nMask & 1) ? TrialOrigin::User : TrialOrigin::Auto;
        const bool bOn = (nMask & 2) != 0;
        const bool bRunning = (nMask & 4) != 0;
        const bool bSlave = (nMask & 8) != 0;
        const TrialCommMode mode = decideTrialComm(origin, bOn, bRunning, bSlave);
        const bool bExpectLive = origin == TrialOrigin::User && bOn && !bRunning && !bSlave;
        CHECK_MESSAGE((mode == TrialCommMode::Live) == bExpectLive, nMask);
        nLive += mode == TrialCommMode::Live ? 1 : 0;
    }
    CHECK(nLive == 1);
}

TEST_CASE("③ 试跑通信: 给人看的一行——拦下 / 已发出 / 失败，字节里的控制符看得见，超长截断") {
    TrialOutput w;
    w.kind = TrialOutput::Kind::WriteWords;
    w.strChannel = QStringLiteral("plc1");
    w.nAddress = 100;
    w.words = {1, 2};
    CHECK(describeTrialOutput(w) == QStringLiteral("通道 plc1 写地址 100 共 2 字：1,2（拦下，未发送）"));
    TrialOutput s;
    s.kind = TrialOutput::Kind::SendBytes;
    s.strChannel = QStringLiteral("plc1");
    s.bytes = QByteArray("OK\r\n");
    s.bLive = true;
    CHECK(describeTrialOutput(s) == QStringLiteral("通道 plc1 发 4 字节：OK\\r\\n（已发出）"));
    TrialOutput r;
    r.kind = TrialOutput::Kind::ReadWords;
    r.strChannel = QStringLiteral("plc1");
    r.nCount = 2;
    r.bOk = false;
    r.strError = QStringLiteral("试跑不读 PLC");
    CHECK(describeTrialOutput(r).endsWith(QStringLiteral("（失败：试跑不读 PLC）")));
    QVector<quint16> vecMany(20, 3);
    CHECK(trialWordsText(vecMany, 16).endsWith(QStringLiteral("…（共 20 个）")));
    CHECK(trialBytesText(QByteArray("\x02" "A"), 64) == QStringLiteral("\\x02A"));
}

// 20260929 ZJH ③ 修复（TRIAL-PA-4 / PA-3，先红后绿）：真写 / 真发失败时报文可能已经上线（通道先写出再等应答，超时的那种），
// 记「失败」会让人以为 PLC 那边什么都没发生——记「未确认」、原因照原话（原因分得清没发出与发了没应答）；
// 作废提示的条数按「尝试 / 成功」说，不把失败的也说成已真发
TEST_CASE("③ 修复 试跑通信: 真发失败记「未确认」；真发条数分尝试与成功") {
    auto pLive = std::make_shared<FakeLive>();
    pLive->bFail = true;
    QStringList lstAudit;   // 收集审计的「到」那一栏
    TrialCommPlan plan = interceptPlan();
    plan.pLive = pLive;
    plan.pGate = std::make_shared<TrialLiveGate>();
    plan.fnAudit = [&lstAudit](const QString&, const QString&, const QString&, const QString& t) { lstAudit << t; };
    TrialCommAccess acc(plan, QStringLiteral("工位1"));
    QString strErr;
    CHECK_FALSE(acc.writeWords(QStringLiteral("plc1"), 10, {1}, &strErr));
    CHECK(strErr == QStringLiteral("读应答超时（1000 ms，已收 0 字节）"));   // 给算子的原因照原话
    REQUIRE(lstAudit.size() == 1);
    CHECK(lstAudit.first().endsWith(QStringLiteral("（未确认：读应答超时（1000 ms，已收 0 字节））")));   // 缺陷时是「（失败：…）」
    REQUIRE(acc.outputs().size() == 1);
    CHECK(describeTrialOutput(acc.outputs().first()).endsWith(QStringLiteral("（未确认：读应答超时（1000 ms，已收 0 字节））")));
    CHECK_FALSE(acc.sendBytes(QStringLiteral("plc1"), QByteArray("OK"), &strErr));
    REQUIRE(lstAudit.size() == 2);
    CHECK(lstAudit.last().endsWith(QStringLiteral("（未确认：读应答超时（1000 ms，已收 0 字节））")));
    // 拦下时校验不过仍叫失败（根本没上线）；真读失败也仍叫失败（读不改 PLC 的状态）
    TrialOutput f;
    f.kind = TrialOutput::Kind::WriteWords;
    f.strChannel = QStringLiteral("plc1");
    f.bOk = false;
    f.strError = QStringLiteral("越界");
    CHECK(describeTrialOutput(f).endsWith(QStringLiteral("（失败：越界）")));
    TrialOutput rd;
    rd.kind = TrialOutput::Kind::ReadWords;
    rd.strChannel = QStringLiteral("plc1");
    rd.bLive = true;
    rd.bOk = false;
    rd.strError = QStringLiteral("超时");
    CHECK(describeTrialOutput(rd).endsWith(QStringLiteral("（失败：超时）")));
    // 条数：只数上了真通道的写与发；全成功说「已真发」，有失败的说「真发尝试 / 成功」
    TrialOutput ok;
    ok.kind = TrialOutput::Kind::SendBytes;
    ok.bLive = true;
    TrialOutput bad = ok;
    bad.bOk = false;
    TrialOutput held;   // 拦下的写
    held.kind = TrialOutput::Kind::WriteWords;
    CHECK(trialLiveSentText({}).isEmpty());
    CHECK(trialLiveSentText({held, rd}).isEmpty());
    CHECK(trialLiveSentText({ok, ok, held}) == QStringLiteral("已真发 2 条"));
    CHECK(trialLiveSentText({ok, bad, rd}) == QStringLiteral("真发尝试 2 条（成功 1 条，其余未确认）"));
}

TEST_CASE("③ 试跑通信: 小结只数写与发——拦下几条、真发几条；读与失败不算；什么都没有给空串") {
    CHECK(trialOutputsSummary({}).isEmpty());
    TrialOutput w;   // 拦下的写
    w.kind = TrialOutput::Kind::WriteWords;
    TrialOutput s;   // 真发的发
    s.kind = TrialOutput::Kind::SendBytes;
    s.bLive = true;
    TrialOutput r;   // 没读（失败）
    r.kind = TrialOutput::Kind::ReadWords;
    r.bOk = false;
    TrialOutput f;   // 校验不过的写
    f.kind = TrialOutput::Kind::WriteWords;
    f.bOk = false;
    CHECK(trialOutputsSummary({w, w}) == QStringLiteral("拦下 2 条输出（未发送）"));
    CHECK(trialOutputsSummary({w, s, r, f}) == QStringLiteral("拦下 1 条输出（未发送）、已发出 1 条（真发）"));
    CHECK(trialOutputsSummary({r, f}).isEmpty());
}

TEST_CASE("③ P3 试跑通信: makeTrialPlan——没注入校验件整个为空；开关开着也只有手点能拿到真通道；产线在跑 / 从机一律拦截") {
    const TrialDryRunFn fnDryRun = [] { return std::make_shared<FakeDryRun>(); };
    const auto pLive = std::make_shared<FakeLive>();
    const auto pGate = std::make_shared<TrialLiveGate>();
    // 没注入校验件（单测 / 旧路径）：整个安排为空，执行器不注入替身
    const TrialCommPlan none = makeTrialPlan(TrialOrigin::User, TrialDryRunFn(), pLive, pGate, false, false, QStringLiteral("甲"));
    CHECK(none.pDryRun.get() == nullptr);
    CHECK(none.pLive.get() == nullptr);
    // 开关关着（pLive 空）：拦截
    const TrialCommPlan off = makeTrialPlan(TrialOrigin::User, fnDryRun, nullptr, nullptr, false, false, QStringLiteral("甲"));
    CHECK(off.pDryRun.get() != nullptr);
    CHECK(off.pLive.get() == nullptr);
    // 开关开着 + 手点 + 产线停 + 非从机：真发，连同令牌与操作人
    const TrialCommPlan live = makeTrialPlan(TrialOrigin::User, fnDryRun, pLive, pGate, false, false, QStringLiteral("甲"));
    CHECK(live.pLive.get() == pLive.get());
    CHECK(live.pGate.get() == pGate.get());
    CHECK(live.strActor == QStringLiteral("甲"));
    // 自动路径（改参自动重跑 / 节点设置窗口 / 批跑）：开关开着也拦截
    CHECK(makeTrialPlan(TrialOrigin::Auto, fnDryRun, pLive, pGate, false, false, QString()).pLive.get() == nullptr);
    // 产线在跑 / 从机进程：拦截
    CHECK(makeTrialPlan(TrialOrigin::User, fnDryRun, pLive, pGate, true, false, QString()).pLive.get() == nullptr);
    CHECK(makeTrialPlan(TrialOrigin::User, fnDryRun, pLive, pGate, false, true, QString()).pLive.get() == nullptr);
    // 每次新建一份校验件（从站的试跑映像不跨请求共享）
    CHECK(makeTrialPlan(TrialOrigin::User, fnDryRun, nullptr, nullptr, false, false, QString()).pDryRun.get() != off.pDryRun.get());
}

// 20260929 ZJH ③ 修复（TRIAL-LIVE-01 / 02）：真发只发这次点的范围里的节点（只运行本节点 = 它自己；运行到此 = 它与它的上游）；
// 范围外的写 / 发只拦截并注明（同一轮顺带跑到的并行支路）；读不改 PLC 的状态，不受范围限制；范围空 = 不限（试跑一帧）
TEST_CASE("③ 修复 试跑通信: 真发范围——范围里的写 / 发真发，范围外只拦截并注明；读不受限；范围空不限") {
    auto pLive = std::make_shared<FakeLive>();
    int nAudit = 0;
    TrialCommPlan plan = interceptPlan();
    plan.pLive = pLive;
    plan.pGate = std::make_shared<TrialLiveGate>();
    plan.fnAudit = [&nAudit](const QString&, const QString&, const QString&, const QString&) { ++nAudit; };
    plan.setLiveNodes = {QStringLiteral("PLC写"), QStringLiteral("源")};
    TrialCommAccess acc(plan, QStringLiteral("工位1"));
    QString strErr;
    acc.setNode(QStringLiteral("PLC写"));
    CHECK(acc.writeWords(QStringLiteral("plc1"), 10, {1}, &strErr));   // 范围里：真写
    CHECK(acc.outputs().last().bLive);
    acc.setNode(QStringLiteral("别支写"));
    CHECK(acc.writeWords(QStringLiteral("plc1"), 20, {2}, &strErr));   // 范围外：拦下（校验通过即成功）
    CHECK_FALSE(acc.outputs().last().bLive);
    CHECK(acc.outputs().last().strNote.contains(QStringLiteral("不在这次点的范围里")));
    CHECK(acc.sendBytes(QStringLiteral("plc1"), QByteArray("X"), &strErr));
    CHECK_FALSE(acc.outputs().last().bLive);
    CHECK(acc.outputs().last().strNote.contains(QStringLiteral("不在这次点的范围里")));
    QVector<quint16> vecOut;
    CHECK(acc.readWords(QStringLiteral("plc1"), 30, 2, &vecOut, &strErr));   // 读不受范围限制：真读
    CHECK(vecOut == QVector<quint16>{7, 8});
    CHECK(pLive->lstCalls == QStringList{QStringLiteral("write plc1 10 1"), QStringLiteral("read plc1 30 2")});
    CHECK(nAudit == 1);   // 只有真写的那一条进审计
    // 范围空：不限（试跑一帧整条）
    TrialCommPlan planAll = plan;
    planAll.setLiveNodes.clear();
    TrialCommAccess accAll(planAll, QStringLiteral("工位1"));
    accAll.setNode(QStringLiteral("别支写"));
    CHECK(accAll.writeWords(QStringLiteral("plc1"), 40, {4}, &strErr));
    CHECK(accAll.outputs().last().bLive);
}
