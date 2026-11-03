// 20261010 ZJH Q1-13 阶段板与工步追踪的显示文字（纯函数 AsmBoardRows，设计 §6）。
// 钉住四件事：主干按阶段排成四列、门画成段标题且写明跑在哪些动作；卡片状态（OK / 判不合格 NG / 不适用 / 失败 / 没跑）；
// 卡片逐行细节（拍照逐位置、计算 A / P、闭环逐轮子步、复检残差）；动作条最近结果与追踪列表 / 时间轴（门不上轴、子步跟在复合节点后）。
#include <doctest/doctest.h>

#include "AsmBoardRows.h"   // 被测
#include "AsmInspectorRows.h"   // 20261011 ZJH Q2a-T8 被测：检查器的显示文字
#include "AsmTrunk.h"       // trunk::k…：主干节点名
#include "AsmReplay.h"      // 20261021 ZJH Q17 评审 T23：各工步写胶囊输入的字段构造函数（对照表防漂移）

#include <QDateTime>        // 20261013 ZJH Q9c-T6 抓取位的时刻

using namespace quartz::ui;
namespace qa = quartz::assembly;

namespace {

// 20261010 ZJH 造一个节点记录
qa::AsmTraceNode traceNode(const QString& strNode, qint64 nStartUs, qint64 nUs, quartz::abi::ToolStatus status = quartz::abi::ToolStatus::Ok,
                           const QString& strErr = QString(), quartz::vision::SkipReason skip = quartz::vision::SkipReason::None) {
    qa::AsmTraceNode n;      // 20261010 ZJH 结果
    n.strNode = strNode;     // 20261010 ZJH 名字
    n.nStartUs = nStartUs;   // 20261010 ZJH 开始偏移
    n.nUs = nUs;             // 20261010 ZJH 耗时
    n.status = status;       // 20261010 ZJH 状态
    n.strErr = strErr;       // 20261010 ZJH 原因
    n.skip = skip;           // 20261010 ZJH 跳过原因
    return n;                // 20261010 ZJH 交回
}

// 20261010 ZJH 造一个子步
qa::AsmTraceSub traceSub(int nRound, const QString& strStep, qint64 nStartUs, qint64 nUs) {
    qa::AsmTraceSub s;       // 20261010 ZJH 结果
    s.nRound = nRound;       // 20261010 ZJH 轮
    s.strStep = strStep;     // 20261010 ZJH 子步名
    s.nStartUs = nStartUs;   // 20261010 ZJH 开始偏移
    s.nUs = nUs;             // 20261010 ZJH 耗时
    return s;                // 20261010 ZJH 交回
}

// 20261010 ZJH 一次全流程：动作 → 门·拍目标 → 拍目标 → 门·拍对象（不适用之后的对象段）→ 门·计算 → 门·闭环 → 闭环（两轮子步）→ 门·复检 → 复检
qa::AsmTraceEntry fullEntry() {
    qa::AsmTraceEntry e;                          // 20261010 ZJH 结果
    e.nRunSeq = 7;                                // 20261010 ZJH 轮次
    e.eAction = qa::AsmAction::Full;              // 20261010 ZJH 全流程
    e.eSource = qa::AsmSource::Manual;            // 20261010 ZJH 手动
    e.nTotalUs = 225200;                          // 20261010 ZJH 总耗时
    e.bOk = true;                                 // 20261010 ZJH 判定
    using quartz::abi::ToolStatus;
    using quartz::vision::SkipReason;
    e.vecNodes.push_back(traceNode(qa::trunk::kAction, 0, 50));
    e.vecNodes.push_back(traceNode(qa::trunk::kGateTarget, 60, 5));
    e.vecNodes.push_back(traceNode(qa::trunk::kCapTarget, 70, 12000));
    e.vecNodes.push_back(traceNode(qa::trunk::kGateObject, 12080, 3));
    e.vecNodes.push_back(traceNode(qa::trunk::kCapObject, -1, 0, ToolStatus::Skipped, QString(), SkipReason::Branch));
    e.vecNodes.push_back(traceNode(qa::trunk::kGateCompute, 12090, 3));
    for (const QString& strNode : {qa::trunk::kPixelToWorld, qa::trunk::kCompensate, qa::trunk::kAlignSolve, qa::trunk::kJudge, qa::trunk::kMotionOut}) {
        e.vecNodes.push_back(traceNode(strNode, -1, 0, ToolStatus::Skipped, QString(), SkipReason::Branch));   // 20261011 ZJH Q2a-T3 计算段五个工步
    }
    e.vecNodes.push_back(traceNode(qa::trunk::kGateLoop, 12095, 3));
    qa::AsmTraceNode loop = traceNode(qa::trunk::kLoop, 12100, 200000);   // 20261010 ZJH 闭环：两轮
    loop.vecSub.push_back(traceSub(1, QStringLiteral("拍对象"), 12100, 12000));
    loop.vecSub.push_back(traceSub(1, QStringLiteral("计算"), 24100, 100));
    loop.vecSub.push_back(traceSub(1, QStringLiteral("下发并等到位"), 24200, 175000));
    loop.vecSub.push_back(traceSub(2, QStringLiteral("拍对象"), 199200, 12000));
    loop.vecSub.push_back(traceSub(2, QStringLiteral("计算"), 211200, 100));
    e.vecNodes.push_back(loop);
    e.vecNodes.push_back(traceNode(qa::trunk::kGateRecheck, 212150, 3));
    e.vecNodes.push_back(traceNode(qa::trunk::kRecheck, 212200, 13000));
    return e;   // 20261010 ZJH 交回
}

}   // namespace

TEST_CASE("Q1-13 阶段板五列（20261011 ZJH Q2a-T5 加「标定」列）：来料预检只占卡槽、核心装配引导三段，门画成段标题并写明跑在哪些动作") {
    const QVector<AsmBoardColumn> cols = asmBoardColumns(qa::AssemblyDef());
    REQUIRE(cols.size() == 5);
    // 20261011 ZJH 第五列「标定」：门 + 标定走位 / 标定求解 / 存标定，门标题写明只跑在「标定」
    CHECK(cols[4].nStage == 5);
    CHECK(cols[4].strTitle.contains(QStringLiteral("标定")));
    REQUIRE(cols[4].vecItems.size() == 4);
    CHECK(cols[4].vecItems[0].bGate);
    CHECK(cols[4].vecItems[0].strTitle.contains(QStringLiteral("标定")));
    CHECK_FALSE(cols[4].vecItems[0].strTitle.contains(QStringLiteral("全流程")));
    CHECK(cols[4].vecItems[1].strNode == qa::trunk::kCalibWalk);
    CHECK(cols[4].vecItems[2].strNode == qa::trunk::kCalibSolve);
    CHECK(cols[4].vecItems[3].strNode == qa::trunk::kCalibSave);
    CHECK(cols[4].strSlotNote.isEmpty());
    CHECK(cols[0].nStage == 1);
    CHECK(cols[0].strTitle.contains(QStringLiteral("来料预检")));
    CHECK(cols[0].vecItems.isEmpty());          // 20261010 ZJH Q1 主干没有来料预检的工步
    CHECK_FALSE(cols[0].strSlotNote.isEmpty());  // 20261010 ZJH 只摆卡槽占位（Q2）
    CHECK(cols[1].strTitle.contains(QStringLiteral("核心装配引导")));
    // 20261011 ZJH Q2a-T3：计算段五个工步跟在「门·计算」后面
    const QStringList lstCol2 = {qa::trunk::kGateTarget, qa::trunk::kCapTarget, qa::trunk::kGateObject, qa::trunk::kCapObject, qa::trunk::kGateCompute,
                                 qa::trunk::kPixelToWorld, qa::trunk::kCompensate, qa::trunk::kAlignSolve, qa::trunk::kJudge, qa::trunk::kMotionOut};
    REQUIRE(cols[1].vecItems.size() == lstCol2.size());
    for (int i = 0; i < lstCol2.size(); ++i) {
        INFO("第 " << i << " 项");
        CHECK(cols[1].vecItems[i].strNode == lstCol2[i]);
        CHECK(cols[1].vecItems[i].bGate == (i == 0 || i == 2 || i == 4));   // 20261011 ZJH 三个门
    }
    // 20261010 ZJH 门的标题写明跑在哪些动作：拍目标段 = 拍目标 / 全流程；闭环段只在全流程
    CHECK(cols[1].vecItems[0].strTitle.contains(QStringLiteral("拍目标")));
    CHECK(cols[1].vecItems[0].strTitle.contains(QStringLiteral("全流程")));
    REQUIRE(cols[2].vecItems.size() == 2);
    CHECK(cols[2].strTitle.contains(QStringLiteral("机构动作")));
    CHECK(cols[2].vecItems[0].bGate);
    CHECK(cols[2].vecItems[0].strTitle.contains(QStringLiteral("全流程")));
    CHECK_FALSE(cols[2].vecItems[0].strTitle.contains(QStringLiteral("计算")));
    CHECK(cols[2].vecItems[1].strNode == qa::trunk::kLoop);
    REQUIRE(cols[3].vecItems.size() == 2);
    CHECK(cols[3].strTitle.contains(QStringLiteral("贴后质检")));
    CHECK(cols[3].vecItems[1].strNode == qa::trunk::kRecheck);
    CHECK_FALSE(cols[3].vecItems[1].bGate);
    CHECK(cols[3].vecItems[1].strTitle == qa::trunk::kRecheck);   // 20261010 ZJH 卡片标题就是节点名
    // 20261010 ZJH 门的判别：五个门是、工步与头节点不是
    CHECK(asmIsGate(qa::trunk::kGateLoop));
    CHECK_FALSE(asmIsGate(qa::trunk::kLoop));
    CHECK_FALSE(asmIsGate(qa::trunk::kAction));
}

TEST_CASE("Q1-13 卡片状态：跑了 OK、干成了但判不合格 NG 带原因、不适用、干不成、还没有触发") {
    qa::AsmTraceEntry e = fullEntry();
    // 20261010 ZJH 复检判不合格（Ok + 原因）、闭环换成运动超时（Failed）
    e.vecNodes.last().strErr = QStringLiteral("残差 (0.01, 0, 0) 超出容差");
    for (qa::AsmTraceNode& n : e.vecNodes) {
        if (n.strNode == qa::trunk::kLoop) { n.status = quartz::abi::ToolStatus::Failed; n.strErr = QStringLiteral("运动超时"); }
    }
    const AsmCardState sTarget = asmCardState(qa::trunk::kCapTarget, &e);
    CHECK(sTarget.strStatus == QStringLiteral("OK"));
    CHECK(sTarget.eTone == ResultTone::Ok);
    CHECK(sTarget.strTime == QStringLiteral("12.0 ms"));
    CHECK(sTarget.strWhy.isEmpty());
    const AsmCardState sRecheck = asmCardState(qa::trunk::kRecheck, &e);
    CHECK(sRecheck.strStatus == QStringLiteral("NG"));
    CHECK(sRecheck.eTone == ResultTone::Ng);
    CHECK(sRecheck.strWhy.contains(QStringLiteral("超出容差")));
    const AsmCardState sObject = asmCardState(qa::trunk::kCapObject, &e);
    CHECK(sObject.strStatus == QStringLiteral("不适用"));
    CHECK(sObject.eTone == ResultTone::Dim);
    CHECK(sObject.strTime.isEmpty());
    const AsmCardState sLoop = asmCardState(qa::trunk::kLoop, &e);
    CHECK(sLoop.strStatus == QStringLiteral("失败"));
    CHECK(sLoop.eTone == ResultTone::Ng);
    CHECK(sLoop.strWhy == QStringLiteral("运动超时"));
    // 20261010 ZJH 没有触发过 / 这一轮记录里没有这个节点：「—」
    CHECK(asmCardState(qa::trunk::kAlignSolve, nullptr).strStatus == QStringLiteral("—"));
    qa::AsmTraceEntry eEmpty;
    CHECK(asmCardState(qa::trunk::kAlignSolve, &eEmpty).strStatus == QStringLiteral("—"));
}

TEST_CASE("Q1-13 卡片细节：拍照卡逐位置一行（没找到写明）、运动输出卡 A、判定卡 P、闭环卡逐轮子步、复检卡残差、动作卡本轮动作") {
    AsmStatusView v;
    v.bHasRuntime = true;
    qa::AsmMark m1;
    m1.bValid = true;
    m1.dX = 1224.5;
    m1.dY = 1024.25;
    m1.dAngle = 0.5;
    m1.dScore = 0.91;
    m1.strPosition = QStringLiteral("目标1");
    qa::AsmMark m2;
    m2.bValid = false;
    m2.strPosition = QStringLiteral("目标2");
    v.vars.mapTargets.insert(1, m1);
    v.vars.mapTargets.insert(2, m2);
    const QStringList lstTarget = asmCardLines(qa::trunk::kCapTarget, v, nullptr);
    REQUIRE(lstTarget.size() == 2);
    CHECK(lstTarget[0].contains(QStringLiteral("目标1")));
    CHECK(lstTarget[0].contains(QStringLiteral("1224.50")));
    CHECK(lstTarget[0].contains(QStringLiteral("1024.25")));
    CHECK(lstTarget[0].contains(QStringLiteral("0.91")));
    CHECK(lstTarget[1].contains(QStringLiteral("目标2")));
    CHECK(lstTarget[1].contains(QStringLiteral("没找到")));
    CHECK(asmCardLines(qa::trunk::kCapObject, v, nullptr).isEmpty());   // 20261010 ZJH 对象还没拍过：没有行
    // 20261010 ZJH 计算：A 与 P（mm 四位小数、度四位小数）
    v.vars.bHasOutput = true;
    v.vars.axisOutput = quartz::align::Axis3{0.1, -0.05, 0.02};
    v.vars.poseProduct.dX = 0.3;
    v.vars.poseProduct.dY = -0.2;
    v.vars.poseProduct.dDeg = 0.8;
    // 20261011 ZJH Q2a-T3：A 在运动输出卡、P 在判定卡
    const QStringList lstOut = asmCardLines(qa::trunk::kMotionOut, v, nullptr);
    REQUIRE(lstOut.size() == 1);
    CHECK(lstOut[0].contains(QStringLiteral("0.1000")));
    CHECK(lstOut[0].contains(QStringLiteral("-0.0500")));
    const QStringList lstJudge = asmCardLines(qa::trunk::kJudge, v, nullptr);
    REQUIRE(lstJudge.size() == 1);
    CHECK(lstJudge[0].contains(QStringLiteral("0.3000")));
    CHECK(lstJudge[0].contains(QStringLiteral("0.8000")));
    // 20261010 ZJH 闭环：最近一次触发里的子步，一轮一行
    const qa::AsmTraceEntry e = fullEntry();
    const QStringList lstLoop = asmCardLines(qa::trunk::kLoop, v, &e);
    REQUIRE(lstLoop.size() == 2);
    CHECK(lstLoop[0].contains(QStringLiteral("1")));
    CHECK(lstLoop[0].contains(QStringLiteral("下发并等到位")));
    CHECK(lstLoop[0].contains(QStringLiteral("175.0 ms")));
    CHECK_FALSE(lstLoop[1].contains(QStringLiteral("下发并等到位")));   // 20261010 ZJH 第 2 轮达标收尾，没下发
    // 20261010 ZJH 复检：残差
    v.vars.bHasResidual = true;
    v.vars.poseResidual.dX = 0.001;
    v.vars.poseResidual.dY = -0.002;
    v.vars.poseResidual.dDeg = 0.003;
    const QStringList lstRecheck = asmCardLines(qa::trunk::kRecheck, v, nullptr);
    REQUIRE(lstRecheck.size() == 1);
    CHECK(lstRecheck[0].contains(QStringLiteral("0.0010")));
    CHECK(lstRecheck[0].contains(QStringLiteral("-0.0020")));
    // 20261010 ZJH 动作：本轮动作与来源
    const QStringList lstAction = asmCardLines(qa::trunk::kAction, v, &e);
    REQUIRE(lstAction.size() == 1);
    CHECK(lstAction[0].contains(QStringLiteral("全流程")));
    CHECK(lstAction[0].contains(QStringLiteral("手动")));
}

TEST_CASE("Q1-13 动作条最近结果：没装配 / 还没有动作 / 全流程 OK 带闭环次数与残差 / 计算超限 NG 带原因 / 被中止") {
    AsmStatusView v;
    ResultTone tone = ResultTone::Ok;
    CHECK(asmLastText(v, &tone).contains(QStringLiteral("没装配")));
    CHECK(tone == ResultTone::Warn);
    v.bHasRuntime = true;
    CHECK(asmLastText(v, &tone).contains(QStringLiteral("还没有")));
    CHECK(tone == ResultTone::Dim);
    v.last.nReqId = 3;
    v.last.req.eAction = qa::AsmAction::Full;
    v.last.outcome = quartz::vision::RunOutcome::Done;
    v.last.bOk = true;
    v.last.nLoops = 2;
    v.last.bHasDev = true;
    v.last.poseDev.dX = 0.001;
    v.last.poseDev.dY = -0.002;
    v.last.poseDev.dDeg = 0.003;
    QString str = asmLastText(v, &tone);
    CHECK(str.contains(QStringLiteral("全流程")));
    CHECK(str.contains(QStringLiteral("OK")));
    CHECK(str.contains(QStringLiteral("2")));
    CHECK(str.contains(QStringLiteral("0.0010")));
    CHECK(tone == ResultTone::Ok);
    v.last.req.eAction = qa::AsmAction::Compute;
    v.last.bOk = false;
    v.last.eErr = qa::AsmErr::OverRun;
    v.last.strErr = QStringLiteral("平台偏差 (9, 0, 0) 超出限位，不下发");
    v.last.bHasDev = false;
    str = asmLastText(v, &tone);
    CHECK(str.contains(QStringLiteral("计算")));
    CHECK(str.contains(QStringLiteral("NG")));
    CHECK(str.contains(QStringLiteral("超出限位")));
    CHECK(tone == ResultTone::Ng);
    // 20261010 ZJH 干不成（被中止）：不说 NG，说错误码的话
    v.last.eErr = qa::AsmErr::Aborted;
    v.last.outcome = quartz::vision::RunOutcome::Aborted;
    v.last.strErr = QString();
    str = asmLastText(v, &tone);
    CHECK(str.contains(QStringLiteral("被中止")));
    CHECK_FALSE(str.contains(QStringLiteral("NG")));
    CHECK(tone == ResultTone::Ng);
}

TEST_CASE("Q1-15 动作条状态：没接上 / 没装配 / 产线停着（先按顶栏启动）/ 忙 / 空闲；只有装配上、产线在跑、不忙才能发动作") {
    AsmStatusView v;
    ResultTone tone = ResultTone::Ok;
    CHECK(asmStateText(v, false, &tone) == QStringLiteral("没接上"));
    CHECK(tone == ResultTone::Warn);
    CHECK(asmStateText(v, true, &tone) == QStringLiteral("没装配"));
    CHECK(tone == ResultTone::Warn);
    CHECK_FALSE(asmCanFire(v));
    v.bHasRuntime = true;   // 20261010 ZJH 装配上了，但产线停着
    CHECK(asmStateText(v, true, &tone).contains(QStringLiteral("产线停着")));
    CHECK(asmStateText(v, true, &tone).contains(QStringLiteral("启动")));
    CHECK(tone == ResultTone::Warn);
    CHECK_FALSE(asmCanFire(v));
    v.bLineRunning = true;
    v.bBusy = true;
    CHECK(asmStateText(v, true, &tone) == QStringLiteral("忙"));
    CHECK(tone == ResultTone::Warn);
    CHECK_FALSE(asmCanFire(v));
    v.bBusy = false;
    CHECK(asmStateText(v, true, &tone) == QStringLiteral("空闲"));
    CHECK(tone == ResultTone::Ok);
    CHECK(asmCanFire(v));
}

TEST_CASE("Q1-13 工步追踪：列表一行（动作 / 来源 / 结果 / 耗时）；时间轴门不上轴、没跑的不上、子步缩进跟在复合节点后、跨度取最晚结束") {
    qa::AsmTraceEntry e = fullEntry();
    const AsmTraceListRow row = asmTraceListRow(e);
    CHECK(row.strAction == QStringLiteral("全流程"));
    CHECK(row.strSource == QStringLiteral("手动"));
    CHECK(row.strResult == QStringLiteral("OK"));
    CHECK(row.eTone == ResultTone::Ok);
    CHECK(row.strCost == QStringLiteral("225.2 ms"));
    qint64 nSpan = 0;
    const QVector<AsmTimelineBar> bars = asmTimelineBars(e, &nSpan);
    // 20261010 ZJH 动作、拍照定位·目标、闭环对位 + 5 个子步、复检 = 9 条
    REQUIRE(bars.size() == 9);
    CHECK(bars[0].strLabel == qa::trunk::kAction);
    CHECK(bars[1].strLabel == qa::trunk::kCapTarget);
    CHECK(bars[2].strLabel == qa::trunk::kLoop);
    CHECK_FALSE(bars[2].bSub);
    CHECK(bars[3].bSub);
    CHECK(bars[3].strLabel.contains(QStringLiteral("拍对象")));
    CHECK(bars[5].strLabel.contains(QStringLiteral("下发并等到位")));
    CHECK(bars[5].nUs == 175000);
    CHECK(bars[7].bSub);
    CHECK(bars[8].strLabel == qa::trunk::kRecheck);
    CHECK_FALSE(bars[8].bSub);
    CHECK(nSpan == 225200);   // 20261010 ZJH 复检 212200 + 13000
    // 20261010 ZJH 被中止的一轮：结果「被中止」；等帧超时（一个节点都没跑）：「没跑」
    e.bAborted = true;
    e.bOk = false;
    CHECK(asmTraceListRow(e).strResult == QStringLiteral("被中止"));
    qa::AsmTraceEntry eTimeout;
    eTimeout.bHasFrame = false;
    CHECK(asmTraceListRow(eTimeout).strResult == QStringLiteral("没跑"));
    CHECK(asmTimelineBars(eTimeout, nullptr).isEmpty());
    // 20261010 ZJH 耗时文字
    CHECK(asmUsText(12345) == QStringLiteral("12.3 ms"));
    CHECK(asmUsText(50) == QStringLiteral("0.05 ms"));
}

TEST_CASE("Q2a-T5 卡片细节：标定走位卡写走了几步；标定求解卡、存标定卡逐条子步一行（相机 / 键 + 说明）；没跑过没有细节") {
    qa::AsmTraceEntry e;                       // 20261011 ZJH 一次标定
    e.eAction = qa::AsmAction::Calibrate;
    qa::AsmTraceNode walk = traceNode(qa::trunk::kCalibWalk, 0, 1500000);
    for (int k = 1; k <= 12; ++k) walk.vecSub.push_back(traceSub(k, QStringLiteral("走位"), 1000 * k, 900));
    e.vecNodes.push_back(walk);
    qa::AsmTraceNode solve = traceNode(qa::trunk::kCalibSolve, 1500000, 800);
    qa::AsmTraceSub s1 = traceSub(1, QStringLiteral("相机1"), 1500000, 300);
    s1.strNote = QStringLiteral("分辨率 0.0100 mm/px · φ 0.300° · 最大残差 0.0000 mm · 评价 OK");
    solve.vecSub.push_back(s1);
    e.vecNodes.push_back(solve);
    qa::AsmTraceNode save = traceNode(qa::trunk::kCalibSave, 1500900, 200);
    qa::AsmTraceSub s2 = traceSub(1, QStringLiteral("相机1/object"), 1500900, 100);
    s2.strNote = QStringLiteral("已存");
    save.vecSub.push_back(s2);
    e.vecNodes.push_back(save);
    const AsmStatusView view;   // 20261011 ZJH 标定卡不看引擎变量
    const QStringList lstWalk = asmCardLines(qa::trunk::kCalibWalk, view, &e);
    REQUIRE(lstWalk.size() == 1);
    CHECK(lstWalk[0].contains(QStringLiteral("12")));
    const QStringList lstSolve = asmCardLines(qa::trunk::kCalibSolve, view, &e);
    REQUIRE(lstSolve.size() == 1);
    CHECK(lstSolve[0].contains(QStringLiteral("相机1")));
    CHECK(lstSolve[0].contains(QStringLiteral("评价 OK")));
    const QStringList lstSave = asmCardLines(qa::trunk::kCalibSave, view, &e);
    REQUIRE(lstSave.size() == 1);
    CHECK(lstSave[0].contains(QStringLiteral("相机1/object")));
    CHECK(asmCardLines(qa::trunk::kCalibSolve, view, nullptr).isEmpty());   // 20261011 ZJH 还没有触发
}

// ============================================================================
// 20261011 ZJH Q2a-T8 检查器与卡片逐段亮起（设计 §5）
// ============================================================================

TEST_CASE("Q2a-T8 卡片逐段亮起（Q1 M5）：本轮已开跑的节点里最后一个是「进行中」，前面的是「本轮已跑」；没开跑的照上一轮的结果；一轮收尾后按结果着色") {
    const qa::AsmTraceEntry e = fullEntry();   // 20261011 ZJH 上一轮：拍目标 OK
    const QStringList lstLive = {qa::trunk::kAction, qa::trunk::kGateTarget, qa::trunk::kCapTarget};   // 20261011 ZJH 本轮开跑到拍目标
    const AsmCardState sRun = asmCardState(qa::trunk::kCapTarget, &e, lstLive);
    CHECK(sRun.strStatus.contains(QStringLiteral("进行中")));
    CHECK(sRun.eTone == ResultTone::Warn);
    CHECK(sRun.strWhy.isEmpty());
    const AsmCardState sDone = asmCardState(qa::trunk::kAction, &e, lstLive);
    CHECK(sDone.strStatus.contains(QStringLiteral("本轮已跑")));
    CHECK(sDone.eTone == ResultTone::Dim);
    const AsmCardState sOld = asmCardState(qa::trunk::kRecheck, &e, lstLive);   // 20261011 ZJH 没开跑：上一轮的 OK
    CHECK(sOld.strStatus == QStringLiteral("OK"));
    CHECK(asmCardState(qa::trunk::kCapTarget, &e, QStringList()).strStatus == QStringLiteral("OK"));   // 20261011 ZJH 收尾后：按结果
}

TEST_CASE("Q2a-T8 检查器: 值文字——浮点四位小数、布尔是 / 否、整数原样、字符串原样、多个值逗号分隔；字段行按键升序，变了的标出来") {
    CHECK(asmValueText(QVariantList{1.23456}) == QStringLiteral("1.2346"));
    CHECK(asmValueText(QVariantList{true}) == QStringLiteral("是"));
    CHECK(asmValueText(QVariantList{false}) == QStringLiteral("否"));
    CHECK(asmValueText(QVariantList{7}) == QStringLiteral("7"));
    CHECK(asmValueText(QVariantList{QStringLiteral("mm")}) == QStringLiteral("mm"));
    CHECK(asmValueText(QVariantList{1.0, -2.5}) == QStringLiteral("1.0000, -2.5000"));
    CHECK(asmValueText(QVariantList()) == QStringLiteral("—"));
    qa::AsmFields f;
    f.insert(QStringLiteral("offX"), {0.01});
    f.insert(QStringLiteral("group"), {1});
    const QVector<AsmFieldRow> rows = asmFieldRows(f, QStringList{QStringLiteral("offX")});
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].strKey == QStringLiteral("group"));   // 20261011 ZJH 键升序
    CHECK_FALSE(rows[0].bChanged);
    CHECK(rows[1].strKey == QStringLiteral("offX"));
    CHECK(rows[1].strValue == QStringLiteral("0.0100"));
    CHECK(rows[1].bChanged);
}

TEST_CASE("Q2a-T8 检查器: 参数行——上次用的值；现在改过的写「旧 → 新」并标出来；现在多出来的键也列") {
    quartz::abi::ParamSet used, now;
    used.set(QStringLiteral("group"), 0);
    used.set(QStringLiteral("coord"), 0);
    now.set(QStringLiteral("group"), 1);
    now.set(QStringLiteral("coord"), 0);
    now.set(QStringLiteral("revX"), true);
    const QVector<AsmFieldRow> rows = asmParamRows(used, now);
    REQUIRE(rows.size() == 3);
    CHECK(rows[0].strKey == QStringLiteral("coord"));
    CHECK_FALSE(rows[0].bChanged);
    CHECK(rows[0].strValue == QStringLiteral("0"));
    CHECK(rows[1].strKey == QStringLiteral("group"));
    CHECK(rows[1].bChanged);
    CHECK(rows[1].strValue == QStringLiteral("0 → 1"));
    CHECK(rows[2].strKey == QStringLiteral("revX"));
    CHECK(rows[2].bChanged);
    CHECK(rows[2].strValue.contains(QStringLiteral("是")));
}

TEST_CASE("Q2a-T8 检查器: 实现说明——主干每个工步都有一句（门、头节点也有）；不认识的节点给通用说明") {
    for (const qa::AsmTrunkStep& st : qa::trunkSteps(qa::AssemblyDef())) {
        INFO(st.strNode.toStdString());
        CHECK(asmNodeDescription(st.strNode).size() >= 8);
    }
    CHECK_FALSE(asmNodeDescription(QStringLiteral("某个卡槽工具")).isEmpty());
    CHECK(asmNodeDescription(qa::trunk::kCompensate) != asmNodeDescription(qa::trunk::kJudge));
}

TEST_CASE("Q2a-T8 检查器: 最近改动——只认这个工位这个节点的参数审计（「补偿」不吃「补偿组」）、最新在前、最多 N 条，显示时刻 / 人 / 键 / 旧 → 新") {
    const QStringList lst = {
        QStringLiteral("2026-10-11 02:30:01.123 [INFO] [audit] [main] 张三 | 参数 装配1/补偿.group | 0 -> 1"),
        QStringLiteral("2026-10-11 02:30:02.000 [INFO] [audit] [main] 张三 | 参数 装配1/补偿组.x | 0 -> 1"),         // 20261011 ZJH 别的节点
        QStringLiteral("2026-10-11 02:30:03.000 [INFO] [audit] [main] 李四 | 参数 装配2/补偿.group | 0 -> 2"),         // 20261011 ZJH 别的工位
        QStringLiteral("2026-10-11 02:30:04.000 [INFO] [audit] [main] 李四 | 参数 装配1/补偿.coord | 0 -> 2"),
        QStringLiteral("2026-10-11 02:30:05.000 [INFO] [main] [main] 普通日志 参数 装配1/补偿.group"),               // 20261011 ZJH 不是审计行
        QStringLiteral("2026-10-11 02:30:06.000 [INFO] [audit] [main] 王五 | 参数 装配1/补偿 | 批量 -> 编辑目标切到 品种 2")};
    const QStringList rows = asmAuditRows(lst, QStringLiteral("装配1"), QStringLiteral("补偿"), 2);
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].contains(QStringLiteral("王五")));      // 20261011 ZJH 最新在前
    CHECK(rows[0].contains(QStringLiteral("02:30:06")));
    CHECK(rows[1].contains(QStringLiteral("coord")));
    CHECK(rows[1].contains(QStringLiteral("0 → 2")));
    const QStringList all = asmAuditRows(lst, QStringLiteral("装配1"), QStringLiteral("补偿"), 10);
    CHECK(all.size() == 3);
    for (const QString& s : all) CHECK_FALSE(s.contains(QStringLiteral("补偿组")));
}

TEST_CASE("Q2a-T8 检查器: 附加内容——判定节点列超限值；拍照定位逐位置一行；其余没有；胶囊抬头写轮次、时刻与结论") {
    qa::AssemblyDef def;
    def.limits.dMaxX = 2.0;
    def.limits.dMinX = -2.0;
    qa::AsmCapsule cap;
    cap.strNode = qa::trunk::kJudge;
    const QStringList lstJudge = asmExtraLines(qa::trunk::kJudge, cap, def);
    REQUIRE_FALSE(lstJudge.isEmpty());
    CHECK(lstJudge.join(QLatin1Char('\n')).contains(QStringLiteral("2.0000")));
    qa::AsmCapsule capCap;
    capCap.strNode = qa::trunk::kCapTarget;
    capCap.outputs.insert(QStringLiteral("position"), {QStringLiteral("目标1"), QStringLiteral("目标2")});
    capCap.outputs.insert(QStringLiteral("x"), {100.5, 200.25});
    capCap.outputs.insert(QStringLiteral("y"), {50.0, 60.0});
    capCap.outputs.insert(QStringLiteral("found"), {true, false});
    const QStringList lstCap = asmExtraLines(qa::trunk::kCapTarget, capCap, def);
    REQUIRE(lstCap.size() == 2);
    CHECK(lstCap[0].contains(QStringLiteral("目标1")));
    CHECK(lstCap[1].contains(QStringLiteral("没找到")));
    CHECK(asmExtraLines(qa::trunk::kCompensate, cap, def).isEmpty());
    qa::AsmCapsule head;
    head.nRunSeq = 12;
    head.nTsMs = 1760000000000;
    head.bOk = false;
    head.strErr = QStringLiteral("上游没算成");
    ResultTone eTone = ResultTone::Ok;
    const QString strHead = asmCapsuleHead(head, &eTone);
    CHECK(strHead.contains(QStringLiteral("12")));
    CHECK(strHead.contains(QStringLiteral("上游没算成")));
    CHECK(eTone == ResultTone::Ng);
}

namespace {

// 20261011 ZJH Q2a-T11 造一个卡槽
qa::AsmSlot boardSlot(const QString& strName, int nStage, const QString& strPos, const QString& strType, qa::AsmSlotMode eMode) {
    qa::AsmSlot s;             // 20261011 ZJH 结果
    s.strName = strName;
    s.nStage = nStage;
    s.strPosition = strPos;
    s.strToolType = strType;
    s.eMode = eMode;
    return s;                  // 20261011 ZJH 交回
}

// 20261011 ZJH Q2a-T11 两点四位置（目标1 / 对象1 / 目标2 / 对象2，位置工位按生成规则起名）
qa::AssemblyDef boardSlotDef() {
    qa::AssemblyDef d;
    for (int p = 1; p <= 2; ++p) {
        for (bool bTarget : {true, false}) {
            qa::AsmPosition pos;
            pos.strName = (bTarget ? QStringLiteral("目标%1") : QStringLiteral("对象%1")).arg(p);
            pos.strCamera = QStringLiteral("相机%1").arg(p);
            pos.eRole = bTarget ? qa::AsmRole::Target : qa::AsmRole::Object;
            pos.nPoint = p;
            pos.strStation = QStringLiteral("装配1·") + pos.strName;
            d.vecPositions.push_back(pos);
        }
    }
    return d;
}

}   // namespace

TEST_CASE("Q2a-T11 卡槽卡片：标题「卡槽名 · 工具」、一行位置与挂法；状态取挂载处工位最近一条记录里这个节点——没有「—」、跳过、OK、NG 带原因、失败") {
    const qa::AsmSlot s = boardSlot(QStringLiteral("读码"), 1, QStringLiteral("对象1"), QStringLiteral("DataCode"), qa::AsmSlotMode::Affect);
    AsmSlotCardView v = asmSlotCard(s, QStringLiteral("二维码"), nullptr);
    CHECK(v.strTitle == QStringLiteral("读码 · 二维码"));
    CHECK(v.strLine.contains(QStringLiteral("对象1")));
    CHECK(v.strLine.contains(QStringLiteral("影响回复")));
    CHECK(v.state.strStatus == QStringLiteral("—"));
    CHECK(v.state.eTone == ResultTone::Dim);
    quartz::vision::NodeBrief b;   // 20261011 ZJH 挂载处工位最近一条记录里的这个节点
    b.strNode = QStringLiteral("读码");
    b.status = quartz::abi::ToolStatus::Ok;
    b.bOk = false;
    b.strError = QStringLiteral("读不到码");
    v = asmSlotCard(s, QStringLiteral("二维码"), &b);
    CHECK(v.state.strStatus == QStringLiteral("NG"));
    CHECK(v.state.eTone == ResultTone::Ng);
    CHECK(v.state.strWhy.contains(QStringLiteral("读不到码")));
    b.bOk = true;
    b.strError.clear();
    v = asmSlotCard(s, QStringLiteral("二维码"), &b);
    CHECK(v.state.strStatus == QStringLiteral("OK"));
    CHECK(v.state.eTone == ResultTone::Ok);
    b.status = quartz::abi::ToolStatus::Skipped;
    b.skipReason = quartz::vision::SkipReason::Branch;
    v = asmSlotCard(s, QStringLiteral("二维码"), &b);
    CHECK(v.state.strStatus == QStringLiteral("跳过"));
    CHECK(v.state.eTone == ResultTone::Dim);
    b.status = quartz::abi::ToolStatus::Failed;
    b.bOk = false;
    b.strError = QStringLiteral("没有输入图");
    v = asmSlotCard(s, QStringLiteral("二维码"), &b);
    CHECK(v.state.strStatus == QStringLiteral("失败"));
    CHECK(v.state.eTone == ResultTone::Ng);
    CHECK(v.state.strWhy.contains(QStringLiteral("没有输入图")));
    const qa::AsmSlot r = boardSlot(QStringLiteral("缺陷"), 4, QStringLiteral("对象2"), QStringLiteral("Blob"), qa::AsmSlotMode::Record);
    v = asmSlotCard(r, QStringLiteral("斑点"), nullptr);
    CHECK(v.strLine.contains(QStringLiteral("对象2")));
    CHECK(v.strLine.contains(QStringLiteral("只记录")));
}

TEST_CASE("Q2a-T11 新卡槽的缺省：名字 = 工具显示名（撞了卡槽名 / 固定节点名加序号）；挂法读码识别类影响回复、其余只记录；位置 = 第一个对象位置；挂载处工位；挂上的提示写明输入图与跟随") {
    qa::AssemblyDef d = boardSlotDef();
    CHECK(asmSlotDefaultPosition(d) == QStringLiteral("对象1"));
    d.vecSlots = {boardSlot(QStringLiteral("二维码"), 1, QStringLiteral("对象1"), QStringLiteral("DataCode"), qa::AsmSlotMode::Affect)};
    CHECK(asmSlotNewName(d, QStringLiteral("二维码")) == QStringLiteral("二维码2"));
    CHECK(asmSlotNewName(d, QStringLiteral("斑点")) == QStringLiteral("斑点"));
    CHECK(asmSlotNewName(d, QStringLiteral("Mark")) == QStringLiteral("Mark2"));             // 20261011 ZJH 定位节点名
    CHECK(asmSlotNewName(d, qa::slotnode::kShotPhase) == qa::slotnode::kShotPhase + QStringLiteral("2"));
    CHECK(asmSlotDefaultMode(QStringLiteral("DataCode")) == qa::AsmSlotMode::Affect);
    CHECK(asmSlotDefaultMode(QStringLiteral("BarCode")) == qa::AsmSlotMode::Affect);
    CHECK(asmSlotDefaultMode(QStringLiteral("Ocr")) == qa::AsmSlotMode::Affect);
    CHECK(asmSlotDefaultMode(QStringLiteral("Blob")) == qa::AsmSlotMode::Record);
    CHECK(asmSlotDefaultMode(QStringLiteral("Gray")) == qa::AsmSlotMode::Record);
    const qa::AsmSlot a = boardSlot(QStringLiteral("读码"), 1, QStringLiteral("对象1"), QStringLiteral("DataCode"), qa::AsmSlotMode::Affect);
    const qa::AsmSlot r = boardSlot(QStringLiteral("缺陷"), 1, QStringLiteral("对象1"), QStringLiteral("Blob"), qa::AsmSlotMode::Record);
    CHECK(asmSlotHost(QStringLiteral("装配1"), d, a) == QStringLiteral("装配1·对象1"));
    CHECK(asmSlotHost(QStringLiteral("装配1"), d, r) == QStringLiteral("装配1·对象1·记录"));
    const QString strHint = asmSlotMountedHint(d, a);
    CHECK(strHint.contains(QStringLiteral("对象1")));
    CHECK(strHint.contains(QStringLiteral("图像源.image")));
    CHECK(strHint.contains(QStringLiteral("Mark")));
    CHECK(asmSlotMountedHint(d, r).contains(QStringLiteral("记录工位")));
}

// 20261012 ZJH Q7 评审 B-M6：补偿节点页的「最近改动」再收这个工位的 EWMA 偏置与补偿量两类审计（别的节点不收、别的工位不收）
TEST_CASE("Q7R-B the compensate page's recent changes also collect EWMA bias and offset audits") {
    const QStringList lst = {
        QStringLiteral("2026-10-12 12:00:01.000 [INFO] [audit] [main] 张三 | EWMA 偏置 装配1/甲 | B = (0.0100, 0.0000, 0.0000°)，3 件 -> 清零"),
        QStringLiteral("2026-10-12 12:00:02.000 [INFO] [audit] [main] 张三 | 补偿量 装配1/甲/组4.X | 0 -> 0.125"),
        QStringLiteral("2026-10-12 12:00:03.000 [INFO] [audit] [main] 李四 | EWMA 偏置 装配2/甲 | B = (0.0200, 0.0000, 0.0000°)，2 件 -> 清零")};   // 20261012 ZJH 别的工位
    const QStringList rows = asmAuditRows(lst, QStringLiteral("装配1"), qa::trunk::kCompensate, 10);
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].contains(QStringLiteral("补偿量（甲/组4.X）")));     // 20261012 ZJH 最新在前
    CHECK(rows[1].contains(QStringLiteral("EWMA 偏置（甲）")));
    CHECK(rows[1].contains(QStringLiteral("清零")));
    CHECK(asmAuditRows(lst, QStringLiteral("装配1"), qa::trunk::kJudge, 10).isEmpty());   // 20261012 ZJH 别的节点不收
}

TEST_CASE("Q9b-T3 新卡槽的缺省位置：没有对象位置时取第一个不是标定点的位置（标定点上挂卡槽永远跑不了）") {
    qa::AssemblyDef d;
    qa::AsmPosition c;   // 20261012 ZJH 表里第一行是标定点
    c.strName = QStringLiteral("标定1");
    c.strCamera = QStringLiteral("相机1");
    c.eRole = qa::AsmRole::Calib;
    c.nPoint = 0;
    qa::AsmPosition t;   // 20261012 ZJH 第二行是目标
    t.strName = QStringLiteral("目标1");
    t.strCamera = QStringLiteral("相机1");
    t.eRole = qa::AsmRole::Target;
    d.vecPositions = {c, t};
    CHECK(asmSlotDefaultPosition(d) == QStringLiteral("目标1"));
    d.vecPositions = {c};   // 20261012 ZJH 只剩标定点：没有能挂的
    CHECK(asmSlotDefaultPosition(d).isEmpty());
}

// 20261013 ZJH Q9c-T6 拾取段的显示文字（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §7、裁定 Q9c-R11 / R13 / R14）：
// 门·拾取认得出（不上时间轴）；拍料卡逐个料 Mark（写「Mark k」不写「点」）；拾取求解卡写抓取位姿与槽、料偏差、抓取位与示教；「最近结果」里拾取的偏差叫料偏差
TEST_CASE("Q9c-T6 board rows for the pick section: gate recognised, part marks by index, pick-solve lines, part deviation in the last result, grip line") {
    CHECK(asmIsGate(qa::trunk::kGatePick));
    CHECK_FALSE(asmIsGate(qa::trunk::kPickSolve));
    CHECK_FALSE(asmIsGate(qa::trunk::kCapPart));
    CHECK(asmIsGate(qa::trunk::kGateRecheck));   // 20261013 ZJH 可选段的门照样认
    // 20261013 ZJH 时间轴：门·拾取不上轴，拍料与拾取求解上
    qa::AsmTraceEntry e;
    e.bHasFrame = true;
    e.eAction = qa::AsmAction::Pick;
    e.vecNodes = {traceNode(qa::trunk::kAction, 0, 10), traceNode(qa::trunk::kGatePick, 10, 5), traceNode(qa::trunk::kCapPart, 15, 1000),
                  traceNode(qa::trunk::kPickSolve, 1015, 50)};
    QStringList lstLabels;   // 20261013 ZJH 上轴的
    for (const AsmTimelineBar& b : asmTimelineBars(e, nullptr)) lstLabels << b.strLabel;
    CHECK(lstLabels == QStringList{qa::trunk::kAction, qa::trunk::kCapPart, qa::trunk::kPickSolve});
    // 20261013 ZJH 拍料卡：逐个料 Mark（序号升序），没找到写明
    AsmStatusView v;
    qa::AsmMark m1;
    m1.bValid = true;
    m1.dX = 320.5;
    m1.dY = 240.25;
    m1.dAngle = 3.0;
    m1.dScore = 0.97;
    m1.strPosition = QStringLiteral("料1");
    qa::AsmMark m2;
    m2.strPosition = QStringLiteral("料2");
    v.vars.mapParts.insert(2, m2);
    v.vars.mapParts.insert(1, m1);
    const QStringList lstCap = asmCardLines(qa::trunk::kCapPart, v, nullptr);
    REQUIRE(lstCap.size() == 2);
    CHECK(lstCap[0].startsWith(QStringLiteral("Mark 1 · 料1")));
    CHECK(lstCap[0].contains(QStringLiteral("320.50")));
    CHECK(lstCap[1].startsWith(QStringLiteral("Mark 2 · 料2")));
    CHECK(lstCap[1].contains(QStringLiteral("没找到")));
    // 20261013 ZJH 拾取求解卡：没拾取过只有抓取位一句
    QStringList lstSolve = asmCardLines(qa::trunk::kPickSolve, v, nullptr);
    REQUIRE(lstSolve.size() == 1);
    CHECK(lstSolve[0] == QStringLiteral("抓取位没记 · 已示教 0 槽"));
    v.vars.pick.bHasLast = true;
    v.vars.pick.axisLast = quartz::align::Axis3{1.5, -2.0, 0.5};
    v.vars.pick.nLastSlot = 2;
    v.vars.pick.poseLastDev = quartz::align::Pose{0.01, 0.02, -0.5};
    v.vars.pick.vecSlots[2].bValid = true;
    v.vars.pick.vecSlots[3].bValid = true;
    v.vars.pick.bHasGrip = true;
    v.vars.pick.axisGrip = quartz::align::Axis3{3.0, 4.0, 5.0};
    v.vars.pick.nGripMs = QDateTime(QDate(2026, 10, 13), QTime(8, 12, 30)).toMSecsSinceEpoch();
    lstSolve = asmCardLines(qa::trunk::kPickSolve, v, nullptr);
    REQUIRE(lstSolve.size() == 3);
    CHECK(lstSolve[0] == QStringLiteral("抓取位姿 (1.5000, -2.0000, 0.5000°) · 槽 2"));
    CHECK(lstSolve[1] == QStringLiteral("料偏差 (0.0100, 0.0200, -0.5000°)"));
    CHECK(lstSolve[2] == QStringLiteral("抓取位已记 (3.0000, 4.0000, 5.0000°) 08:12:30 · 已示教 2 槽"));
    CHECK(asmGripText(v.vars.pick) == lstSolve[2]);
    // 20261013 ZJH 最近结果：拾取的偏差是料相对示教（裁定 Q9c-R14），不叫残差
    v.bHasRuntime = true;
    v.last.nReqId = 5;
    v.last.req.eAction = qa::AsmAction::Pick;
    v.last.outcome = quartz::vision::RunOutcome::Done;
    v.last.bOk = true;
    v.last.bHasDev = true;
    v.last.poseDev = quartz::align::Pose{0.01, 0.02, -0.5};
    ResultTone tone = ResultTone::Dim;
    const QString strLast = asmLastText(v, &tone);
    CHECK(strLast.contains(QStringLiteral("料偏差 (0.0100, 0.0200, -0.5000°)")));
    CHECK_FALSE(strLast.contains(QStringLiteral("残差")));
    CHECK(tone == ResultTone::Ok);
}

// 20261013 ZJH Q9c-T6 检查器里的拾取段：三个节点有各自的说明（不落到通用那句）；拍料的附加内容逐位置；示教槽表——不分槽一行、分槽四行说朝向，
// 示教过的写时刻 / 抓取位姿 / 料坐标系（两个 Mark 带间距），没示教的「—」
// 20261013 ZJH Q10a-T3（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §3）：拍照卡片的节拍两行——
// 逐位置出帧时延（戳了没出帧写明）；偏差 = 帧到达偏移的最晚 − 最早；整拍 = 节点耗时。没有子步不写；卡片在 Mark 行之后接这两行
TEST_CASE("Q10a-T3 capture card timing lines: per-position latency, skew from frame arrival offsets, shot time; nothing without sub-steps") {
    qa::AsmTraceNode n;
    n.strNode = qa::trunk::kCapTarget;
    n.nStartUs = 0;
    n.nUs = 25000;
    n.vecSub.push_back(qa::AsmTraceSub{0, QStringLiteral("目标1"), 100, 12000, true, QString()});
    n.vecSub.push_back(qa::AsmTraceSub{0, QStringLiteral("目标2"), 600, 15000, true, QString()});
    n.vecSub.push_back(qa::AsmTraceSub{0, QStringLiteral("目标3"), 100, 0, false, QStringLiteral("没出帧")});
    const QStringList lst = asmShotLines(&n);
    REQUIRE(lst.size() == 2);
    CHECK(lst.at(0) == QStringLiteral("出帧 目标1 12.0 ms · 目标2 15.0 ms · 目标3 没出帧"));
    CHECK(lst.at(1) == QStringLiteral("偏差 3.5 ms"));   // 20261013 ZJH 帧到达 12100 / 15600：差 3500 µs（20261014 ZJH 评审 B-M7：尾行只留偏差）
    qa::AsmTraceNode none;
    none.strNode = qa::trunk::kCapTarget;
    CHECK(asmShotLines(&none).isEmpty());
    CHECK(asmShotLines(nullptr).isEmpty());
    // 20261013 ZJH 全没出帧：偏差写「—」
    qa::AsmTraceNode lost = n;
    lost.vecSub = {qa::AsmTraceSub{0, QStringLiteral("目标1"), 100, 0, false, QString()}};
    CHECK(asmShotLines(&lost).value(1) == QStringLiteral("偏差 —"));
    // 20261013 ZJH 卡片：Mark 行之后接这两行
    AsmStatusView v;
    qa::AsmMark m;
    m.bValid = true;
    m.strPosition = QStringLiteral("目标1");
    v.vars.mapTargets.insert(1, m);
    qa::AsmTraceEntry e;
    e.vecNodes.push_back(n);
    const QStringList lstCard = asmCardLines(qa::trunk::kCapTarget, v, &e);
    REQUIRE(lstCard.size() == 3);
    CHECK(lstCard.at(0).startsWith(QStringLiteral("点 1 · 目标1")));
    CHECK(lstCard.at(1).startsWith(QStringLiteral("出帧 ")));
    CHECK(lstCard.at(2).startsWith(QStringLiteral("偏差 ")));
    CHECK(asmCardLines(qa::trunk::kCapTarget, v, nullptr).size() == 1);   // 20261013 ZJH 没有追踪：只有 Mark 行
}

TEST_CASE("Q9c-T6 inspector rows for the pick section: descriptions, part capture extra lines, slot table rows") {
    const QString strGeneric = asmNodeDescription(QStringLiteral("某个卡槽工具"));
    CHECK(asmNodeDescription(qa::trunk::kCapPart) != strGeneric);
    CHECK(asmNodeDescription(qa::trunk::kPickSolve) != strGeneric);
    CHECK(asmNodeDescription(qa::trunk::kPickSolve).contains(QStringLiteral("示教")));
    CHECK(asmNodeDescription(qa::trunk::kGatePick).contains(QStringLiteral("门")));
    CHECK(asmNodeDescription(qa::trunk::kAction).contains(QStringLiteral("拾取示教")));   // 20261013 ZJH Q9c 评审 B-M6：头节点带上 7 / 8
    qa::AsmCapsule cap;
    cap.strNode = qa::trunk::kCapPart;
    cap.outputs.insert(QStringLiteral("position"), {QStringLiteral("料1"), QStringLiteral("料2")});
    cap.outputs.insert(QStringLiteral("x"), {100.5, 200.25});
    cap.outputs.insert(QStringLiteral("y"), {50.0, 60.0});
    cap.outputs.insert(QStringLiteral("found"), {true, false});
    const QStringList lstExtra = asmExtraLines(qa::trunk::kCapPart, cap, qa::AssemblyDef());
    REQUIRE(lstExtra.size() == 2);
    CHECK(lstExtra[0].contains(QStringLiteral("料1")));
    CHECK(lstExtra[1].contains(QStringLiteral("没找到")));
    // 20261013 ZJH 示教槽表
    qa::AsmPickVars pick;
    QVector<AsmPickSlotRow> rows = asmPickSlotRows(pick, false);
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].strSlot == QStringLiteral("槽 0"));
    CHECK(rows[0].strTime == QStringLiteral("—"));
    CHECK(rows[0].strGrip == QStringLiteral("—"));
    CHECK_FALSE(rows[0].bTaught);
    pick.vecSlots[1].bValid = true;
    pick.vecSlots[1].axisGrip = quartz::align::Axis3{1.5, -2.0, 90.5};
    pick.vecSlots[1].frame.vOrigin = quartz::align::Vec2{10.0, 20.0};
    pick.vecSlots[1].frame.dDeg = 91.25;
    pick.vecSlots[1].frame.nMarks = 2;
    pick.vecSlots[1].frame.dSpanMm = 8.0;
    pick.vecSlots[1].nTsMs = QDateTime(QDate(2026, 10, 13), QTime(8, 12, 30)).toMSecsSinceEpoch();
    rows = asmPickSlotRows(pick, true);
    REQUIRE(rows.size() == qa::kAsmPickSlots);
    CHECK(rows[0].strSlot.contains(QStringLiteral("槽 0")));
    CHECK(rows[1].strSlot.contains(QStringLiteral("90°")));
    CHECK(rows[1].strSlot.contains(QStringLiteral("槽 1")));
    CHECK(rows[1].bTaught);
    CHECK(rows[1].strTime == QStringLiteral("10-13 08:12:30"));
    CHECK(rows[1].strGrip == QStringLiteral("(1.5000, -2.0000, 90.5000°)"));
    CHECK(rows[1].strFrame.startsWith(QStringLiteral("(10.0000, 20.0000) 91.250°")));
    CHECK(rows[1].strFrame.contains(QStringLiteral("间距 8.0000 mm")));
    CHECK_FALSE(rows[0].bTaught);
    CHECK_FALSE(rows[2].bTaught);
    for (int k = 0; k < rows.size(); ++k) CHECK(rows[k].nSlot == k);   // 20261013 ZJH 分槽时行号就是槽号
    // 20261013 ZJH 不分槽：槽 0 在前；示教过的槽 1 也列出来、写明用不到（Q9c 评审 B-M10：原来不列，阶段板数着它、检查器却看不到也清不了）
    rows = asmPickSlotRows(pick, false);
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].nSlot == 0);
    CHECK(rows[0].strSlot == QStringLiteral("槽 0"));
    CHECK_FALSE(rows[0].bTaught);
    CHECK(rows[1].nSlot == 1);
    CHECK(rows[1].strSlot.contains(QStringLiteral("槽 1")));
    CHECK(rows[1].strSlot.contains(QStringLiteral("用不到")));
    CHECK(rows[1].bTaught);
    CHECK(rows[1].strGrip == QStringLiteral("(1.5000, -2.0000, 90.5000°)"));
}

// 20261013 ZJH Q9c 评审 B-M6：空着的列按阶段说为什么空——只有阶段 1 说挂卡槽；没生成闭环段 / 复检段的按模板说原因
TEST_CASE("Q9cR-B empty board columns say why they are empty: only stage 1 offers a slot; no loop / no recheck name the reason") {
    qa::AssemblyDef dPlace;   // 20261013 ZJH 贴装、关了复检：阶段 3、4 都空
    dPlace.strTemplate = qa::kAsmTemplatePlace;
    dPlace.sections.bRecheck = false;
    const QVector<AsmBoardColumn> cols = asmBoardColumns(dPlace);
    REQUIRE(cols.size() == 5);
    CHECK(cols[0].vecItems.isEmpty());
    CHECK(cols[0].strSlotNote.contains(QStringLiteral("挂卡槽")));
    REQUIRE(cols[2].vecItems.isEmpty());
    CHECK(cols[2].strSlotNote.contains(QStringLiteral("闭环段")));
    CHECK(cols[2].strSlotNote.contains(QStringLiteral("贴装")));
    CHECK_FALSE(cols[2].strSlotNote.contains(QStringLiteral("挂卡槽")));
    REQUIRE(cols[3].vecItems.isEmpty());
    CHECK(cols[3].strSlotNote.contains(QStringLiteral("复检段")));
    CHECK(cols[3].strSlotNote.contains(QStringLiteral("设置里关了")));
    CHECK_FALSE(cols[3].strSlotNote.contains(QStringLiteral("＋")));
    qa::AssemblyDef dGuide;   // 20261013 ZJH 引导对位关了闭环：说是设置里关的（不说贴装）
    dGuide.sections.bLoop = false;
    const QVector<AsmBoardColumn> colsGuide = asmBoardColumns(dGuide);
    REQUIRE(colsGuide.size() == 5);
    REQUIRE(colsGuide[2].vecItems.isEmpty());
    CHECK(colsGuide[2].strSlotNote.contains(QStringLiteral("设置里关了")));
    CHECK_FALSE(colsGuide[3].vecItems.isEmpty());   // 20261013 ZJH 复检还开着
    qa::AssemblyDef dPick;   // 20261013 ZJH 只拾取：拾取段在阶段 2；闭环、复检都说只拾取
    dPick.strTemplate = qa::kAsmTemplatePick;
    dPick.sections.bPick = true;
    const QVector<AsmBoardColumn> colsPick = asmBoardColumns(dPick);
    REQUIRE(colsPick.size() == 5);
    CHECK_FALSE(colsPick[1].vecItems.isEmpty());
    CHECK(colsPick[2].strSlotNote.contains(QStringLiteral("只拾取")));
    CHECK(colsPick[3].strSlotNote.contains(QStringLiteral("只拾取")));
}

// 20261021 ZJH Q17-P4（设计 R4、取舍 D-e）：检查器键名换中文的纯函数
TEST_CASE("Q17-P4 inspector labels: inputs fall back to the lookup table, registry labels win, enum values are replaced on both sides of old -> new, unknown keys keep no label") {
    // 20261021 ZJH 输入对照表：认得的给中文，不认得的空
    CHECK(asmInputLabel(QStringLiteral("objX")) == QStringLiteral("对象 X"));
    CHECK(asmInputLabel(QStringLiteral("tarU")) == QStringLiteral("目标像素 u"));
    CHECK(asmInputLabel(QStringLiteral("calibOk")) == QStringLiteral("标定可用"));
    CHECK(asmInputLabel(QStringLiteral("noSuchKey")).isEmpty());
    // 20261021 ZJH 贴名：注册表的显示名优先；输入表才查对照表；都没有就空（界面写原键）
    const QVector<AsmFieldRow> rows{AsmFieldRow{QStringLiteral("objX"), QStringLiteral("1.0000"), false},
                                    AsmFieldRow{QStringLiteral("coord"), QStringLiteral("0 → 1"), true},
                                    AsmFieldRow{QStringLiteral("mystery"), QStringLiteral("7"), false}};
    const QHash<QString, QString> mapLabels{{QStringLiteral("coord"), QStringLiteral("坐标系")}, {QStringLiteral("objX"), QStringLiteral("补偿后对象 X（mm）")}};
    QHash<QString, QHash<QString, QString>> mapEnums;   // 20261021 ZJH coord：0 平台、1 产品
    mapEnums[QStringLiteral("coord")].insert(QStringLiteral("0"), QStringLiteral("平台"));
    mapEnums[QStringLiteral("coord")].insert(QStringLiteral("1"), QStringLiteral("产品"));
    QVector<AsmFieldRow> rowsIn = rows;
    asmLabelRows(&rowsIn, {}, mapEnums, true);
    CHECK(rowsIn[0].strLabel == QStringLiteral("对象 X"));      // 20261021 ZJH 输入：对照表
    CHECK(rowsIn[1].strLabel.isEmpty());                       // 20261021 ZJH 对照表里没有 coord
    CHECK(rowsIn[1].strValue == QStringLiteral("平台 → 产品"));   // 20261021 ZJH 「旧 → 新」两头都换
    CHECK(rowsIn[2].strLabel.isEmpty());
    CHECK(rowsIn[2].strValue == QStringLiteral("7"));           // 20261021 ZJH 不是枚举：值不动
    QVector<AsmFieldRow> rowsOut = rows;
    asmLabelRows(&rowsOut, mapLabels, {}, false);
    CHECK(rowsOut[0].strLabel == QStringLiteral("补偿后对象 X（mm）"));   // 20261021 ZJH 注册表优先
    CHECK(rowsOut[1].strLabel == QStringLiteral("坐标系"));
    CHECK(rowsOut[1].strValue == QStringLiteral("0 → 1"));              // 20261021 ZJH 没给枚举表：值不动
    CHECK(rowsOut[1].strKey == QStringLiteral("coord"));                // 20261021 ZJH 原键留着（改过的键、悬停都读它）
    QVector<AsmFieldRow> rowsUnknownEnum{AsmFieldRow{QStringLiteral("coord"), QStringLiteral("5"), false}};
    asmLabelRows(&rowsUnknownEnum, {}, mapEnums, false);
    CHECK(rowsUnknownEnum[0].strValue == QStringLiteral("5"));          // 20261021 ZJH 枚举表里没有的值：原样
    asmLabelRows(nullptr, mapLabels, mapEnums, true);                   // 20261021 ZJH 空指针：不崩
}

// 20261021 ZJH Q17 评审 T23：输入对照表不漂移——各工步写胶囊输入的字段构造函数出的每个键都有中文（新加键忘了补对照表，这里先红）
TEST_CASE("Q17 review: every key the capsule input builders emit has a Chinese label") {
    QStringList lstKeys;   // 20261021 ZJH 全部输入键
    for (const QString& strK : qa::asmComputeInFields(qa::AsmComputeIn()).keys()) lstKeys << strK;
    for (const QString& strK : qa::asmWorldFields(qa::AsmWorldPoints()).keys()) lstKeys << strK;
    for (const QString& strK : qa::asmCompInFields(qa::AsmWorldPoints(), qa::AsmCompensated()).keys()) lstKeys << strK;
    for (const QString& strK : qa::asmSolveFields(qa::AsmSolved()).keys()) lstKeys << strK;
    for (const QString& strK : qa::asmCalibWalkFields(qa::AsmCalibWalk()).keys()) lstKeys << strK;
    for (const QString& strK : qa::asmCalibSolveFields(QVector<qa::AsmCalibCamResult>{qa::AsmCalibCamResult()}).keys()) lstKeys << strK;
    // 20261021 ZJH 拾取求解直接 insert 的那几个（AsmToolsPick.cpp）
    lstKeys << QStringLiteral("originX") << QStringLiteral("originY") << QStringLiteral("originDeg") << QStringLiteral("span")
            << QStringLiteral("shotX") << QStringLiteral("shotY") << QStringLiteral("shotD") << QStringLiteral("slot");
    REQUIRE(lstKeys.size() > 20);
    QStringList lstMissing;   // 20261021 ZJH 没有中文的
    for (const QString& strK : lstKeys) {
        if (asmInputLabel(strK).isEmpty()) lstMissing << strK;
    }
    INFO(lstMissing.join(QLatin1Char(',')).toStdString());
    CHECK(lstMissing.isEmpty());
}

// 20261027 ZJH A1-a1a（设计 2026-10-27-quartz-a1-ai-ocr-design.md 裁定 A1-3）：卡槽工具下拉收 AI 类；OCR 搬进 AI 类照旧缺省影响回复、同类的深度学习工具照旧只记录
TEST_CASE("A1-a1a slot tools: the AI tools are offered; OCR still defaults to affect, the DL tools to record") {
    CHECK(asmSlotDefaultMode(QStringLiteral("Ocr")) == qa::AsmSlotMode::Affect);
    CHECK(asmSlotDefaultMode(QStringLiteral("DlClassify")) == qa::AsmSlotMode::Record);
    CHECK(asmSlotToolOffered(ToolCatalog::info(QStringLiteral("DlClassify"))));
    CHECK(asmSlotToolOffered(ToolCatalog::info(QStringLiteral("DlSegment"))));
    CHECK(asmSlotToolOffered(ToolCatalog::info(QStringLiteral("Ocr"))));
    CHECK(asmSlotToolOffered(ToolCatalog::info(QStringLiteral("Blob"))));
    CHECK(asmSlotToolOffered(ToolCatalog::info(QStringLiteral("DataCode"))));
    CHECK_FALSE(asmSlotToolOffered(ToolCatalog::info(QStringLiteral("Judge"))));
    CHECK_FALSE(asmSlotToolOffered(ToolCatalog::info(QStringLiteral("Template"))));
}

// 20261102 ZJH 第 2 刀 P3（对照 A8，原型的基准十字）：位置工位那一格的基准——横竖两段过基准点、臂长按图幅长边的 6%（至少 20 px，不知道按 1000 px）、
// 一段字点名位置；都是信息色
TEST_CASE("k2-P3 reference crosshair overlays: two lines through the reference sized by the image, a label naming the position, info colour") {
    const qa::AsmRefPose ref{320.0, 240.0, 0.0, QStringLiteral("相机1"), QString()};
    const QVector<quartz::abi::OverlayItem> vec = asmRefOverlays(ref, QStringLiteral("上料1"), 2000, 1000);
    REQUIRE(vec.size() == 3);
    CHECK(vec[0].kind == quartz::abi::OverlayKind::Polyline);
    REQUIRE(vec[0].pts.size() == 2);
    CHECK(vec[0].pts[0] == QPointF(200.0, 240.0));   // 20261102 ZJH 臂长 2000 × 6% = 120
    CHECK(vec[0].pts[1] == QPointF(440.0, 240.0));
    REQUIRE(vec[1].pts.size() == 2);
    CHECK(vec[1].pts[0] == QPointF(320.0, 120.0));
    CHECK(vec[1].pts[1] == QPointF(320.0, 360.0));
    CHECK(vec[2].kind == quartz::abi::OverlayKind::Text);
    CHECK(vec[2].strText.contains(QStringLiteral("上料1")));
    for (const quartz::abi::OverlayItem& it : vec) CHECK(it.color == quartz::abi::OverlayColor::Info);
    CHECK(asmRefOverlays(ref, QStringLiteral("上料1"), 0, 0)[0].pts[0] == QPointF(260.0, 240.0));    // 20261102 ZJH 不知道图幅：按 1000 px
    CHECK(asmRefOverlays(ref, QStringLiteral("上料1"), 100, 80)[0].pts[0] == QPointF(300.0, 240.0));  // 20261102 ZJH 小图：至少 20 px
}
