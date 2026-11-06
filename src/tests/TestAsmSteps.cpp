// 20261103 ZJH P5：对位工位调机六步的判据与主干卡（src/09界面/装配/AsmSteps.h）。
//
// 为什么值得测：步骤条打不打勾、主干卡亮什么点，全由这里算；「标了一半该黄」「试跑有一次不过该黄」
// 「看不到训没训不能打勾」这类话靠截图验不住。本文件不依赖部件，只有 QCoreApplication 也能跑。
// 用例名用英文：Windows 上 -tc=中文 过滤一例不跑（记忆 doctest-chinese-filter-matches-nothing）
#include <doctest/doctest.h>

#include "AsmSteps.h"
#include "AsmTrunk.h"   // trunk 节点名

using namespace quartz::ui;
namespace qa = quartz::assembly;

namespace {

// 20261103 ZJH 造一份「六步都做完」的事实，各用例往回退一项（意图一眼可见：只差这一项）
AsmStepFacts full() {
    AsmStepFacts f;
    f.bAttached = true;
    f.nShots = 4;
    f.nPoints = 2;
    f.nCameras = 2;
    f.nGrabbed = 4;
    f.nCalibCan = 2;
    f.nCalibDone = 2;
    f.nMarks = 4;
    f.nMarksTrained = 4;
    f.bAlignOkSeen = true;   // 20261106 ZJH 现场简化 P4：试跑撤了，④ 看这一回成功算过
    f.strTriggerId = QStringLiteral("plc");
    f.strMotionId = QStringLiteral("plc");
    f.strTriggerText = QStringLiteral("PLC 命令字");
    f.strMotionText = QStringLiteral("PLC");
    return f;
}

// 20261103 ZJH 引导对位 + 复检的定义（缺省两点四个位置）
qa::AssemblyDef guideDef(bool bLoop, bool bRecheck, bool bPick) {
    qa::AssemblyDef d;
    d.strTemplate = qa::kAsmTemplateGuide;
    d.sections.bLoop = bLoop;
    d.sections.bRecheck = bRecheck;
    d.sections.bPick = bPick;
    return d;
}

}   // namespace

TEST_CASE("AsmSteps: six steps in order with circled titles") {
    REQUIRE(kAsmStepCount == 6);
    CHECK(asmStepTitle(AsmStep::Shots) == QStringLiteral("① 拍照位置"));
    CHECK(asmStepTitle(AsmStep::Calib) == QStringLiteral("② 标定"));
    CHECK(asmStepTitle(AsmStep::Mark) == QStringLiteral("③ 产品 Mark"));
    CHECK(asmStepTitle(AsmStep::Loop) == QStringLiteral("④ 闭环试对"));
    CHECK(asmStepTitle(AsmStep::Plc) == QStringLiteral("⑤ PLC 指令"));
    CHECK(asmStepTitle(AsmStep::Run) == QStringLiteral("⑥ 运行"));
    CHECK(asmStepTitle(AsmStep::Count).isEmpty());
}

TEST_CASE("AsmSteps: no station means every step is todo and says add one") {
    AsmStepFacts f = full();
    f.bAttached = false;
    for (int k = 0; k < kAsmStepCount; ++k) {
        CHECK(asmStepState(static_cast<AsmStep>(k), f) == AsmStepState::Todo);
        CHECK(asmStepHint(static_cast<AsmStep>(k), f).contains(QStringLiteral("加一个对位工位")));
    }
}

TEST_CASE("AsmSteps: everything done means run is done and next step is run") {
    const AsmStepFacts f = full();
    for (int k = 0; k < kAsmStepCount; ++k) CHECK(asmStepState(static_cast<AsmStep>(k), f) == AsmStepState::Done);
    CHECK(asmNextStep(f) == AsmStep::Run);
    CHECK(asmStepHint(AsmStep::Run, f).contains(QStringLiteral("全部就绪")));
}

TEST_CASE("AsmSteps: shots follow how many positions were grabbed") {
    AsmStepFacts f = full();
    f.nGrabbed = 0;
    CHECK(asmStepState(AsmStep::Shots, f) == AsmStepState::Todo);
    f.nGrabbed = 2;
    CHECK(asmStepState(AsmStep::Shots, f) == AsmStepState::Warn);
    CHECK(asmStepHint(AsmStep::Shots, f).contains(QStringLiteral("拍到了 2 个")));
    f.nGrabbed = -1;   // 看不到：只按表判
    CHECK(asmStepState(AsmStep::Shots, f) == AsmStepState::Done);
    CHECK(asmStepHint(AsmStep::Shots, f) == QStringLiteral("4 个位置 · 2 个点 · 2 台相机"));
    f.nShots = 0;
    CHECK(asmStepState(AsmStep::Shots, f) == AsmStepState::Todo);
    CHECK(asmNextStep(f) == AsmStep::Shots);
}

TEST_CASE("AsmSteps: calibration is done only when every calibratable row is") {
    AsmStepFacts f = full();
    f.nCalibDone = 1;
    CHECK(asmStepState(AsmStep::Calib, f) == AsmStepState::Warn);
    CHECK(asmStepHint(AsmStep::Calib, f).contains(QStringLiteral("1 / 2")));
    // 20261106 ZJH 现场走查：「全部开始」P4 撤了——提示改说让 PLC 发标定
    CHECK(asmStepHint(AsmStep::Calib, f).contains(QStringLiteral("命令字 6")));
    CHECK_FALSE(asmStepHint(AsmStep::Calib, f).contains(QStringLiteral("全部开始")));
    f.nCalibDone = 0;
    CHECK(asmStepState(AsmStep::Calib, f) == AsmStepState::Todo);
    CHECK(asmNextStep(f) == AsmStep::Calib);
    f.nCalibCan = 0;   // 一台都标不了：不算做完
    CHECK(asmStepState(AsmStep::Calib, f) == AsmStepState::Todo);
    CHECK(asmStepHint(AsmStep::Calib, f).contains(QStringLiteral("没有能标的相机")));
}

TEST_CASE("AsmSteps: marks need training and references, unknown never ticks") {
    AsmStepFacts f = full();
    f.nMarksTrained = 2;
    CHECK(asmStepState(AsmStep::Mark, f) == AsmStepState::Warn);
    CHECK(asmStepHint(AsmStep::Mark, f).contains(QStringLiteral("2 / 4")));
    f.nMarksTrained = 0;
    CHECK(asmStepState(AsmStep::Mark, f) == AsmStepState::Todo);
    f.nMarksTrained = 4;
    f.lstRefMissing = {QStringLiteral("上料1")};   // 训完只差基准：黄、点名
    CHECK(asmStepState(AsmStep::Mark, f) == AsmStepState::Warn);
    CHECK(asmStepHint(AsmStep::Mark, f).contains(QStringLiteral("上料1")));
    f.lstRefMissing.clear();
    f.bRefUnknown = true;   // 20261104 ZJH 训完了、基准看不到（产线没装配上）：不打勾、黄，说先启动
    CHECK(asmStepState(AsmStep::Mark, f) == AsmStepState::Warn);
    CHECK(asmStepHint(AsmStep::Mark, f).contains(QStringLiteral("启动")));
    CHECK(asmNextStep(f) == AsmStep::Mark);
    f.bRefUnknown = false;
    f.nMarksTrained = -1;   // 看不到：不打勾
    CHECK(asmStepState(AsmStep::Mark, f) == AsmStepState::Todo);
    f.nMarks = 0;           // 一个都不用训（都找顶点）
    f.nMarksTrained = 0;
    CHECK(asmStepState(AsmStep::Mark, f) == AsmStepState::Done);
    CHECK(asmStepHint(AsmStep::Mark, f).contains(QStringLiteral("没有要训的")));
}

// 20261106 ZJH 现场简化 P4（用户 11-06「试跑也撤掉」）：④ 只看这一回成功算过没有；没算过时说让 PLC 发「计算」（只拾取：示教后「拾取」）
TEST_CASE("AsmSteps: loop is done once an alignment was computed this run; otherwise it says to let the PLC send compute") {
    AsmStepFacts f = full();
    f.bAlignOkSeen = false;
    CHECK(asmStepState(AsmStep::Loop, f) == AsmStepState::Todo);
    CHECK(asmStepHint(AsmStep::Loop, f).contains(QStringLiteral("命令字 3")));
    CHECK_FALSE(asmStepHint(AsmStep::Loop, f).contains(QStringLiteral("试跑")));
    // 20261106 ZJH 现场走查：PLC 发过、没算成——说最近那次的错误码与原因，不再说「让 PLC 发一次」；不打勾
    f.strAlignNg = QStringLiteral("错误码 11 复检超差：残差超出容差");
    CHECK(asmStepState(AsmStep::Loop, f) == AsmStepState::Todo);
    CHECK(asmStepHint(AsmStep::Loop, f).contains(QStringLiteral("错误码 11")));
    CHECK(asmStepHint(AsmStep::Loop, f).contains(QStringLiteral("最近一次")));
    CHECK_FALSE(asmStepHint(AsmStep::Loop, f).contains(QStringLiteral("命令字 3")));
    f.bAlignOkSeen = true;
    CHECK(asmStepState(AsmStep::Loop, f) == AsmStepState::Done);
    CHECK(asmStepHint(AsmStep::Loop, f).contains(QStringLiteral("成功算过")));   // 20261106 ZJH 成功算过之后不看没成的那次（strAlignNg 还留着）
    f.strAlignNg.clear();
    f.bAlignOkSeen = false;
    f.bHasCore = false;
    CHECK(asmStepHint(AsmStep::Loop, f).contains(QStringLiteral("示教")));
    CHECK(asmStepHint(AsmStep::Loop, f).contains(QStringLiteral("拾取")));
}

// 20261106 ZJH 现场走查（加工位缺省触发是手动，② 却说「等 PLC 发标定」；对位2 触发改了 PLC、运动还是仿真）：
// ② 就绪时等谁发按触发来源说；有外部触发、运动却是仿真才提醒（手动 + 仿真是演示方案，不提醒）
TEST_CASE("AsmSteps: the calibration wait text follows the trigger source; simulated motion is warned only with an external trigger") {
    qa::AssemblyDef d;   // 缺省：手动触发、运动「无」（按仿真）
    CHECK(asmCalibWaitText(d).contains(QStringLiteral("阶段板")));
    CHECK(asmCalibWaitText(d).contains(QStringLiteral("「标定」")));
    CHECK(asmCalibSimMotionWarn(d).isEmpty());
    d.plc.bEnabled = true;
    CHECK(asmCalibWaitText(d) == QStringLiteral("等 PLC 发标定（命令字 6）"));
    CHECK(asmCalibSimMotionWarn(d).contains(QStringLiteral("仿真")));
    d.motion.eKind = qa::AsmMotionKind::Sim;
    CHECK_FALSE(asmCalibSimMotionWarn(d).isEmpty());
    d.motion.eKind = qa::AsmMotionKind::Plc;   // 接了真运动：不提醒
    CHECK(asmCalibSimMotionWarn(d).isEmpty());
    d.motion.eKind = qa::AsmMotionKind::None;
    d.plc.bEnabled = false;
    d.robotReq.bEnabled = true;
    CHECK(asmCalibWaitText(d).contains(QStringLiteral("机器人请求")));
    CHECK_FALSE(asmCalibSimMotionWarn(d).isEmpty());
    d.robotReq.bEnabled = false;
    d.io.bEnabled = true;
    CHECK(asmCalibWaitText(d).contains(QStringLiteral("数字 I/O")));
    CHECK_FALSE(asmCalibSimMotionWarn(d).isEmpty());
}

TEST_CASE("AsmSteps: plc is done only with a real trigger and a real motion output") {
    AsmStepFacts f = full();
    f.strTriggerId = QStringLiteral("manual");
    CHECK(asmStepState(AsmStep::Plc, f) == AsmStepState::Warn);
    f.strMotionId = QStringLiteral("sim");
    CHECK(asmStepState(AsmStep::Plc, f) == AsmStepState::Todo);
    f.strTriggerId = QStringLiteral("io");
    CHECK(asmStepState(AsmStep::Plc, f) == AsmStepState::Warn);
    f.strMotionId = QStringLiteral("robot");
    CHECK(asmStepState(AsmStep::Plc, f) == AsmStepState::Done);
    CHECK(asmStepHint(AsmStep::Plc, f).contains(QStringLiteral("触发")));
}

TEST_CASE("AsmSteps: run names the steps still missing") {
    AsmStepFacts f = full();
    f.nCalibDone = 0;
    f.strMotionId = QStringLiteral("sim");
    CHECK(asmStepState(AsmStep::Run, f) == AsmStepState::Todo);
    const QString strHint = asmStepHint(AsmStep::Run, f);
    CHECK(strHint.contains(QStringLiteral("② 标定")));
    CHECK(strHint.contains(QStringLiteral("⑤ PLC 指令")));
    CHECK_FALSE(strHint.contains(QStringLiteral("① 拍照位置")));
    CHECK(asmNextStep(f) == AsmStep::Calib);
}

TEST_CASE("AsmSteps: trunk cards follow the generated sections") {
    const AsmStepFacts f = full();
    // 引导对位 + 闭环 + 复检：六张（无拾取）
    QVector<AsmTrunkCardRow> v = asmTrunkCards(guideDef(true, true, false), f);
    REQUIRE(v.size() == 6);
    CHECK(v.at(0).eCard == AsmTrunkCard::Shots);
    CHECK(v.at(1).eCard == AsmTrunkCard::Calib);
    CHECK(v.at(2).eCard == AsmTrunkCard::Marks);
    CHECK(v.at(3).eCard == AsmTrunkCard::Solve);
    CHECK(v.at(3).strTitle == QStringLiteral("对位求解与闭环"));
    CHECK(v.at(3).lstNodes.contains(qa::trunk::kLoop));
    CHECK(v.at(3).lstNodes.contains(qa::trunk::kAlignSolve));
    CHECK(v.at(4).eCard == AsmTrunkCard::Recheck);
    CHECK(v.at(4).eStep == AsmStep::Loop);
    CHECK(v.at(5).eCard == AsmTrunkCard::Plc);
    CHECK(v.at(5).lstNodes.contains(qa::trunk::kAction));
    CHECK(v.at(1).lstNodes.contains(qa::trunk::kCalibWalk));
    CHECK(v.at(2).lstNodes.isEmpty());   // Mark 在位置工位里
    // 关闭环、关复检、开拾取：求解卡不带闭环、没有复检卡、多一张拾取卡
    v = asmTrunkCards(guideDef(false, false, true), f);
    REQUIRE(v.size() == 6);
    CHECK(v.at(3).strTitle == QStringLiteral("对位求解"));
    CHECK_FALSE(v.at(3).lstNodes.contains(qa::trunk::kLoop));
    CHECK(v.at(4).eCard == AsmTrunkCard::Pick);
    CHECK(v.at(4).lstNodes.contains(qa::trunk::kPickSolve));
    // 只拾取：没有求解卡，拍照位置卡背后没有核心段节点
    qa::AssemblyDef dPick = guideDef(false, false, true);
    dPick.strTemplate = qa::kAsmTemplatePick;
    v = asmTrunkCards(dPick, f);
    bool bSolve = false;
    for (const AsmTrunkCardRow& r : v) bSolve = bSolve || r.eCard == AsmTrunkCard::Solve;
    CHECK_FALSE(bSolve);
    CHECK(v.at(0).lstNodes.isEmpty());
}

TEST_CASE("AsmSteps: trunk card state and summary follow their step") {
    AsmStepFacts f = full();
    f.nMarksTrained = 1;
    const QVector<AsmTrunkCardRow> v = asmTrunkCards(guideDef(true, true, false), f);
    CHECK(v.at(2).eState == AsmStepState::Warn);
    CHECK(v.at(2).strSub.contains(QStringLiteral("1 / 4")));
    CHECK(v.at(0).eState == AsmStepState::Done);
    CHECK(v.at(4).strSub.contains(QStringLiteral("复检")) == false);   // 复检卡写它做什么
    CHECK(v.at(4).strSub.contains(QStringLiteral("超差")));
}
