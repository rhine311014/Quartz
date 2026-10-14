// 20261011 ZJH Q3-T4 装配看板的行（设计 docs/superpowers/specs/2026-10-11-quartz-q3-a-face-design.md §1.3）。
//
// 为什么非测不可：看板是操作员在生产态唯一看装配的地方——
//   · 运动输出的增量算反（当前 − 目标）或在没有当前轴位时照算（拿 0 当当前），会让人以为平台要走一大步；
//   · 残差门限外的计数数错，Q7 的 EWMA 与报警会建在错的数上；
//   · 最近触发的顺序反了（最旧在前），双击跳到的是另一轮。
#include <doctest/doctest.h>

#include "AsmDashboardRows.h"   // 被测
#include "AsmSlots.h"           // assembly::kRecordOwnerKey
#include "AsmTrunk.h"           // assembly::kPositionOwnerKey
#include "Solution.h"

#include <QDateTime>

using namespace quartz;
using namespace quartz::ui;
using assembly::AsmAction;

namespace {

// 20261011 ZJH 一条追踪（轮次号、动作、结局）
assembly::AsmTraceEntry traceOf(quint64 nSeq, bool bOk, bool bHasFrame = true, bool bAborted = false) {
    assembly::AsmTraceEntry e;
    e.nRunSeq = nSeq;
    e.eAction = AsmAction::Full;
    e.eSource = assembly::AsmSource::Manual;
    e.nWallMs = QDateTime(QDate(2026, 10, 11), QTime(19, 30, static_cast<int>(nSeq))).toMSecsSinceEpoch();
    e.nTotalUs = 12345;
    e.bOk = bOk;
    e.bHasFrame = bHasFrame;
    e.bAborted = bAborted;
    return e;
}

// 20261011 ZJH 引擎变量里有一个目标 Mark（= 拍过照：当前轴位有效）
void addTargetMark(AsmStatusView* pV) {
    assembly::AsmMark m;
    m.bValid = true;
    pV->vars.mapTargets.insert(1, m);
}

}   // namespace

TEST_CASE("Q3-T4 本节拍判定：没触发过写明；OK 带动作 / 来源 / 请求号；NG 带原因（判不合格说 NG + 错误码、干不成只说错误码），附运行器原因") {
    AsmStatusView v;
    AsmVerdictLines l = asmVerdictLines(v);
    CHECK_FALSE(l.bHasRun);
    CHECK(l.strHead.contains(QStringLiteral("还没有触发")));
    v.last.nReqId = 12;
    v.last.req.eAction = AsmAction::Full;
    v.last.req.eSource = assembly::AsmSource::Manual;
    v.last.bOk = true;
    v.last.nLoops = 2;
    l = asmVerdictLines(v);
    CHECK(l.bHasRun);
    CHECK(l.bOk);
    CHECK(l.strHead == QStringLiteral("OK"));
    CHECK(l.strDetail.contains(QStringLiteral("全流程")));
    CHECK(l.strDetail.contains(QStringLiteral("手动")));
    CHECK(l.strDetail.contains(QStringLiteral("#12")));
    CHECK(l.strDetail.contains(QStringLiteral("闭环 2 次")));
    CHECK(l.strReason.isEmpty());
    // 20261011 ZJH 判不合格：复检超差
    v.last.bOk = false;
    v.last.eErr = assembly::AsmErr::RecheckOutOfTol;
    v.last.strErr = QStringLiteral("|ΔX| 0.031 mm 超 0.020");
    l = asmVerdictLines(v);
    CHECK(l.strHead == QStringLiteral("NG"));
    CHECK(l.strReason.contains(assembly::errText(assembly::AsmErr::RecheckOutOfTol)));
    CHECK(l.strReason.contains(QStringLiteral("0.031")));
    // 20261011 ZJH 干不成：拍照失败（没有运行器原因时只说错误码）
    v.last.eErr = assembly::AsmErr::CaptureFailed;
    v.last.strErr.clear();
    l = asmVerdictLines(v);
    CHECK(l.strHead == QStringLiteral("NG"));
    CHECK(l.strReason == assembly::errText(assembly::AsmErr::CaptureFailed));
}

TEST_CASE("Q3-T4 世界引导量：产品偏差 P 三行（ΔX / ΔY 4 位 mm、Δθ 3 位 °）；没算过三行都是「—」") {
    AsmStatusView v;
    QVector<AsmValueRow> rows = asmGuidanceRows(assembly::AssemblyDef(), v);   // 20261013 ZJH Q9c-T6 带定义（只拾取另取一份）
    REQUIRE(rows.size() == 3);
    for (const AsmValueRow& r : rows) CHECK(r.strValue == QStringLiteral("—"));
    CHECK(rows.at(0).strName.contains(QStringLiteral("ΔX")));
    CHECK(rows.at(1).strName.contains(QStringLiteral("ΔY")));
    CHECK(rows.at(2).strName.contains(QStringLiteral("Δθ")));
    v.vars.bHasOutput = true;
    v.vars.poseProduct = align::Pose{0.01234, -0.5, 0.1234};
    rows = asmGuidanceRows(assembly::AssemblyDef(), v);
    REQUIRE(rows.size() == 3);
    CHECK(rows.at(0).strValue == QStringLiteral("0.0123 mm"));
    CHECK(rows.at(1).strValue == QStringLiteral("-0.5000 mm"));
    CHECK(rows.at(2).strValue == QStringLiteral("0.123°"));
}

TEST_CASE("Q3-T4 运动输出：XYθ 三行「绝对目标 A · 增量 A − 当前」；没有当前轴位只写目标；没算过写「—」；直线驱动 D 按 mm；平台不是 XYθ 一行写出处；脚注按运动输出种类") {
    assembly::AssemblyDef def;   // 20261011 ZJH 缺省：XYD 直接驱动、没有运动输出
    AsmStatusView v;
    QString strNote;
    // 20261011 ZJH 没算过：目标与增量都是「—」
    QVector<AsmMotionRow> rows = asmMotionRows(def, v, &strNote);
    REQUIRE(rows.size() == 3);
    for (const AsmMotionRow& r : rows) {
        CHECK(r.strTarget == QStringLiteral("—"));
        CHECK(r.strDelta == QStringLiteral("—"));
    }
    CHECK(strNote.contains(QStringLiteral("没有运动输出")));
    // 20261011 ZJH 算过、拍过照（当前轴位有效）：增量 = A − 当前，带正负号
    v.vars.bHasOutput = true;
    v.vars.axisOutput = align::Axis3{10.0, 20.0, 1.5};
    v.vars.axisCurrent = align::Axis3{9.0, 21.0, 1.0};
    addTargetMark(&v);
    rows = asmMotionRows(def, v, &strNote);
    REQUIRE(rows.size() == 3);
    CHECK(rows.at(0).strAxis == QStringLiteral("X"));
    CHECK(rows.at(0).strTarget == QStringLiteral("10.0000 mm"));
    CHECK(rows.at(0).strDelta == QStringLiteral("+1.0000 mm"));
    CHECK(rows.at(1).strTarget == QStringLiteral("20.0000 mm"));
    CHECK(rows.at(1).strDelta == QStringLiteral("-1.0000 mm"));
    CHECK(rows.at(2).strAxis == QStringLiteral("θ"));
    CHECK(rows.at(2).strTarget == QStringLiteral("1.500°"));
    CHECK(rows.at(2).strDelta == QStringLiteral("+0.500°"));
    // 20261011 ZJH 没有当前轴位（引擎变量里一个 Mark 都没有：没拍过照，当前轴位是缺省 0）：只写目标
    AsmStatusView vNoCur = v;
    vNoCur.vars.mapTargets.clear();
    vNoCur.vars.mapObjects.clear();
    rows = asmMotionRows(def, vNoCur, &strNote);
    REQUIRE(rows.size() == 3);
    CHECK(rows.at(0).strTarget == QStringLiteral("10.0000 mm"));
    CHECK(rows.at(0).strDelta == QStringLiteral("—"));
    // 20261011 ZJH 直线驱动：D 是推杆行程（mm，4 位）
    assembly::AssemblyDef defLine = def;
    defLine.platform.eDDrive = align::DDriveType::Line;
    rows = asmMotionRows(defLine, v, &strNote);
    REQUIRE(rows.size() == 3);
    CHECK(rows.at(2).strAxis == QStringLiteral("D"));
    CHECK(rows.at(2).strTarget == QStringLiteral("1.5000 mm"));
    CHECK(rows.at(2).strDelta == QStringLiteral("+0.5000 mm"));
    // 20261011 ZJH 脚注：PLC（带通道）/ 仿真
    assembly::AssemblyDef defPlc = def;
    defPlc.motion.eKind = assembly::AsmMotionKind::Plc;
    defPlc.motion.strChannel = QStringLiteral("plc1");
    asmMotionRows(defPlc, v, &strNote);
    CHECK(strNote.contains(QStringLiteral("PLC")));
    CHECK(strNote.contains(QStringLiteral("plc1")));
    assembly::AssemblyDef defSim = def;
    defSim.motion.eKind = assembly::AsmMotionKind::Sim;
    asmMotionRows(defSim, v, &strNote);
    CHECK(strNote.contains(QStringLiteral("仿真")));
    // 20261011 ZJH Q4-T7 UVW（X1X2Y 固定滑块）：按实轴列——轴名 X1 / X2 / Y，目标 = IK(A)，增量 = IK(A) − IK(当前)（BV 测试向量与增量例）
    assembly::AssemblyDef defUvw = def;
    defUvw.stage.eKind = align::StageKind::Uvw;
    defUvw.stage.uvw = align::uvwDefaultParam(align::UvwLayout::X1X2Y);
    defUvw.platform.sign = align::AxisSign{1, 1, 1};
    AsmStatusView vu = v;
    vu.vars.axisOutput = align::Axis3{1.2, -0.7, 0.3};
    vu.vars.axisCurrent = align::Axis3{1.1, -0.75, 0.1};
    rows = asmMotionRows(defUvw, vu, &strNote);
    REQUIRE(rows.size() == 3);
    CHECK(rows.at(0).strAxis == QStringLiteral("X1"));
    CHECK(rows.at(0).strTarget == QStringLiteral("0.8988 mm"));
    CHECK(rows.at(0).strDelta == QStringLiteral("-0.1005 mm"));
    CHECK(rows.at(1).strAxis == QStringLiteral("X2"));
    CHECK(rows.at(1).strTarget == QStringLiteral("1.4957 mm"));
    CHECK(rows.at(1).strDelta == QStringLiteral("+0.2974 mm"));
    CHECK(rows.at(2).strAxis == QStringLiteral("Y"));
    CHECK(rows.at(2).strTarget == QStringLiteral("1.0057 mm"));
    CHECK(rows.at(2).strDelta == QStringLiteral("+0.1542 mm"));
    // 20261011 ZJH 四轴：四行，第四根叫 Y2
    defUvw.stage.uvw = align::uvwDefaultParam(align::UvwLayout::X1X2Y1Y2);
    rows = asmMotionRows(defUvw, vu, &strNote);
    REQUIRE(rows.size() == 4);
    CHECK(rows.at(3).strAxis == QStringLiteral("Y2"));
    // 20261011 ZJH 没有当前轴位：只写目标
    AsmStatusView vuNoCur = vu;
    vuNoCur.vars.mapTargets.clear();
    vuNoCur.vars.mapObjects.clear();
    rows = asmMotionRows(defUvw, vuNoCur, &strNote);
    REQUIRE(rows.size() == 4);
    CHECK(rows.at(0).strDelta == QStringLiteral("—"));
    // 20261011 ZJH 转不到（目标转角超出允许 ±10°）：一行写原因，不算数
    AsmStatusView vuFar = vu;
    vuFar.vars.axisOutput.dD = 12.0;
    rows = asmMotionRows(defUvw, vuFar, &strNote);
    REQUIRE(rows.size() == 1);
    CHECK(rows.at(0).strTarget.contains(QStringLiteral("允许")));
    // 20261011 ZJH θXY：X / Y 用 mm、θ 用度；R(−90°)(3, 4) = (4, −3)
    assembly::AssemblyDef defDxy = def;
    defDxy.stage.eKind = align::StageKind::Dxy;
    defDxy.stage.dxySign = align::AxisSign{1, 1, 1};
    defDxy.platform.sign = align::AxisSign{1, 1, 1};
    AsmStatusView vd = v;
    vd.vars.axisOutput = align::Axis3{3.0, 4.0, 90.0};
    vd.vars.axisCurrent = align::Axis3{0.0, 0.0, 0.0};
    rows = asmMotionRows(defDxy, vd, &strNote);
    REQUIRE(rows.size() == 3);
    CHECK(rows.at(0).strTarget == QStringLiteral("4.0000 mm"));
    CHECK(rows.at(1).strTarget == QStringLiteral("-3.0000 mm"));
    CHECK(rows.at(2).strAxis == QStringLiteral("θ"));
    CHECK(rows.at(2).strTarget == QStringLiteral("90.000°"));
    CHECK(rows.at(2).strDelta == QStringLiteral("+90.000°"));
}

TEST_CASE("Q3-T4 残差摘要：件数、门限外件数（|ΔX| 或 |ΔY| 超门限，等于不算）、最大 |Δ| µm；没有写明") {
    AsmResidualSummary s = asmResidualSummary({}, 0.020);
    CHECK(s.nCount == 0);
    CHECK(s.nOutside == 0);
    CHECK(s.strText.contains(QStringLiteral("还没有")));
    const QVector<align::Pose> vec{{0.005, 0.001, 0.0}, {0.025, 0.0, 0.0}, {0.0, -0.030, 0.0}, {0.020, -0.020, 0.0}};
    s = asmResidualSummary(vec, 0.020);
    CHECK(s.nCount == 4);
    CHECK(s.nOutside == 2);   // 20261011 ZJH 0.025 与 −0.030；恰好 0.020 不算
    CHECK(s.dMaxUm == doctest::Approx(30.0));
    CHECK(s.strText.contains(QStringLiteral("4")));
    CHECK(s.strText.contains(QStringLiteral("2")));
    CHECK(s.strText.contains(QStringLiteral("30.0")));
}

TEST_CASE("Q3-T4 最近触发：最新在前、至多 nMax 条，带轮次号；结果词与 B 面追踪列表同一份") {
    QVector<assembly::AsmTraceEntry> vec;
    for (quint64 i = 1; i <= 10; ++i) vec << traceOf(i, i % 2 == 0);   // 20261011 ZJH 最旧在前（追踪环快照的顺序）
    vec[7] = traceOf(8, false, false);         // 20261011 ZJH 第 8 轮没跑（等帧超时）
    vec[8] = traceOf(9, false, true, true);    // 20261011 ZJH 第 9 轮被中止
    const QVector<AsmRecentTriggerRow> rows = asmRecentTriggerRows(vec, 8);
    REQUIRE(rows.size() == 8);
    CHECK(rows.at(0).nRunSeq == 10);
    CHECK(rows.at(7).nRunSeq == 3);
    CHECK(rows.at(0).row.strResult == QStringLiteral("OK"));
    CHECK(rows.at(1).row.strResult == asmTraceListRow(vec.at(8)).strResult);   // 20261011 ZJH 被中止
    CHECK(rows.at(2).row.strResult == asmTraceListRow(vec.at(7)).strResult);   // 20261011 ZJH 没跑
    CHECK(rows.at(0).row.strTime == QStringLiteral("19:30:10"));
    CHECK(asmRecentTriggerRows(vec, 0).isEmpty());
    CHECK(asmRecentTriggerRows({}, 8).isEmpty());
    CHECK(asmRecentTriggerRows(vec.mid(0, 3), 8).size() == 3);
}

TEST_CASE("Q3-T4 单次触发：有闭环段发「全流程」；没有闭环段发「计算」并说明") {
    assembly::AssemblyDef def;
    QString strWhy;
    CHECK(asmSingleTriggerAction(def, &strWhy) == AsmAction::Full);
    CHECK(strWhy.contains(QStringLiteral("全流程")));
    def.sections.bLoop = false;
    CHECK(asmSingleTriggerAction(def, &strWhy) == AsmAction::Compute);
    CHECK(strWhy.contains(QStringLiteral("计算")));
    CHECK(strWhy.contains(QStringLiteral("闭环")));
    CHECK(asmSingleTriggerAction(def, nullptr) == AsmAction::Compute);   // 20261011 ZJH 不要说明也行
}

// 20261011 ZJH Q3-T5 看板跟随与生产网格（设计 §2.1「跟随工位」、§2.0 第 6 条「生产网格只摆有图的格」）
namespace {

// 20261011 ZJH 方案：检测工位「检测」、装配工位「装配A」「装配B」、装配A 的位置工位与记录工位
vision::Solution followSolution() {
    vision::Solution sol = vision::Solution::makeEmpty(QStringLiteral("跟随"));
    vision::StationDef plain;
    plain.strName = QStringLiteral("检测");
    sol.stations.push_back(plain);
    for (const char* sz : {"装配A", "装配B"}) {
        vision::StationDef st;
        st.strName = QString::fromUtf8(sz);
        assembly::storeAssemblyDef(&st, assembly::AssemblyDef());
        sol.stations.push_back(st);
    }
    vision::StationDef pos;
    pos.strName = QStringLiteral("装配A·目标1");
    pos.extra.insert(QLatin1String(assembly::kPositionOwnerKey), QStringLiteral("装配A"));
    sol.stations.push_back(pos);
    vision::StationDef rec;
    rec.strName = QStringLiteral("装配A·目标1·记录");
    rec.extra.insert(QLatin1String(assembly::kRecordOwnerKey), QStringLiteral("装配A"));
    sol.stations.push_back(rec);
    return sol;
}

}   // namespace

TEST_CASE("Q3-T5 看板跟随的装配工位：选中装配工位看它；位置 / 记录工位看它的装配工位；普通工位看第一个装配工位；方案里没有装配工位为空") {
    const vision::Solution sol = followSolution();
    CHECK(asmDashboardStation(sol, QStringLiteral("装配B")) == QStringLiteral("装配B"));
    CHECK(asmDashboardStation(sol, QStringLiteral("装配A·目标1")) == QStringLiteral("装配A"));
    CHECK(asmDashboardStation(sol, QStringLiteral("装配A·目标1·记录")) == QStringLiteral("装配A"));
    CHECK(asmDashboardStation(sol, QStringLiteral("检测")) == QStringLiteral("装配A"));
    CHECK(asmDashboardStation(sol, QString()) == QStringLiteral("装配A"));
    CHECK(asmDashboardStation(sol, QStringLiteral("不存在")) == QStringLiteral("装配A"));
    // 20261011 ZJH 归属指向的装配工位已经没了（方案坏了）：退回第一个装配工位
    vision::Solution solStale = sol;
    solStale.stations[3].extra.insert(QLatin1String(assembly::kPositionOwnerKey), QStringLiteral("装配Z"));
    CHECK(asmDashboardStation(solStale, QStringLiteral("装配A·目标1")) == QStringLiteral("装配A"));
    // 20261011 ZJH 没有装配工位
    vision::Solution solPlain = vision::Solution::makeEmpty(QStringLiteral("纯检测"));
    solPlain.stations.push_back(sol.stations.at(0));
    CHECK(asmDashboardStation(solPlain, QStringLiteral("检测")).isEmpty());
}

TEST_CASE("Q3-T5 生产网格只摆有图的格：装配工位（节拍帧）与记录工位（同相机的重复图）不摆；检测工位、位置工位摆") {
    const vision::Solution sol = followSolution();
    CHECK(asmGridShowsStation(sol.stations.at(0)));         // 20261011 ZJH 检测
    CHECK_FALSE(asmGridShowsStation(sol.stations.at(1)));   // 20261011 ZJH 装配A
    CHECK_FALSE(asmGridShowsStation(sol.stations.at(2)));   // 20261011 ZJH 装配B
    CHECK(asmGridShowsStation(sol.stations.at(3)));         // 20261011 ZJH 位置工位
    CHECK_FALSE(asmGridShowsStation(sol.stations.at(4)));   // 20261011 ZJH 记录工位
}

// ============================================================================
// 20261012 ZJH Q4 整分支评审修正（B-9）
// ============================================================================

TEST_CASE("Q4R-B9 看板运动输出脚注：UVW 仿真说「实轴」不说「XYθ 轴位」；四轴 PLC 提第 4 根的扩展字地址") {
    assembly::AssemblyDef def;
    def.stage.eKind = align::StageKind::Uvw;
    def.stage.uvw = align::uvwDefaultParam(align::UvwLayout::X1X2Y);
    def.platform.sign = align::AxisSign{1, 1, 1};
    def.motion.eKind = assembly::AsmMotionKind::Sim;
    AsmStatusView v;
    QString strNote;
    asmMotionRows(def, v, &strNote);
    INFO(strNote.toStdString());
    CHECK_FALSE(strNote.contains(QStringLiteral("XYθ 轴位")));
    CHECK(strNote.contains(QStringLiteral("实轴")));
    def.stage.uvw = align::uvwDefaultParam(align::UvwLayout::X1X2Y1Y2);
    def.motion.eKind = assembly::AsmMotionKind::Plc;
    def.motion.strChannel = QStringLiteral("plc1");
    def.motion.nBase = 100;
    asmMotionRows(def, v, &strNote);
    CHECK(strNote.contains(QStringLiteral("B+48")));
    def.stage.uvw = align::uvwDefaultParam(align::UvwLayout::X1X2Y);   // 20261012 ZJH 三轴 PLC：不提扩展字
    asmMotionRows(def, v, &strNote);
    CHECK_FALSE(strNote.contains(QStringLiteral("B+48")));
}

// 20261012 ZJH Q7-T5 EWMA 偏置一行（设计 docs/superpowers/specs/2026-10-12-quartz-q7-recheck-ewma-design.md §8）：没开（学没学过两种说法）、
// 开着没学、开着学过——十字 = B 换成残差口径（按这个工位的轴向；不是缺省平台）
TEST_CASE("Q7-T5 EWMA line: off, on but not learned, on and learned (marker at B in residual scale with the station's axis signs)") {
    assembly::AssemblyDef def;
    def.platform.sign = align::AxisSign{-1, 1, 1};   // 20261012 ZJH X 轴反向：十字要乘轴向
    assembly::AsmEwmaState st;
    abi::ParamSet psOff;   // 20261012 ZJH 补偿节点参数：关着
    abi::ParamSet psOn;    // 20261012 ZJH 开着
    psOn.set(QStringLiteral("ewmaOn"), true);
    AsmEwmaLine l = asmEwmaLine(def, st, psOff, true);
    CHECK_FALSE(l.bMarker);
    CHECK(l.strText.contains(QStringLiteral("没开")));
    l = asmEwmaLine(def, st, psOn, true);
    CHECK_FALSE(l.bMarker);
    CHECK(l.strText.contains(QStringLiteral("还没学")));
    st.poseBias = align::Pose{0.02, -0.01, 0.03};
    st.nUpdates = 12;
    l = asmEwmaLine(def, st, psOn, true);
    REQUIRE(l.bMarker);
    const align::Pose want = assembly::asmEwmaBiasAsResidual(st.poseBias, def.platform);
    CHECK(l.poseMarker.dX == want.dX);
    CHECK(l.poseMarker.dY == want.dY);
    const align::Pose wantDefault = assembly::asmEwmaBiasAsResidual(st.poseBias, align::PlatformParam{});
    CHECK(want.dX != wantDefault.dX);   // 20261012 ZJH 轴向确实起作用（拿缺省平台会画到另一边）
    CHECK(l.strText.contains(QStringLiteral("20.0")));   // 20261012 ZJH Q7 评审 B-M4：µm
    CHECK(l.strText.contains(QStringLiteral("µm")));
    CHECK(l.strText.contains(QStringLiteral("12 件")));
    CHECK_FALSE(l.bWarn);   // 20261012 ZJH 没到总量限幅
    // 20261012 ZJH 学过但关了：不画十字，说一声还存着
    l = asmEwmaLine(def, st, psOff, true);
    CHECK_FALSE(l.bMarker);
    CHECK(l.strText.contains(QStringLiteral("没开")));
    CHECK(l.strText.contains(QStringLiteral("12 件")));
}

// 20261012 ZJH Q7 评审 B-M1–M3 / B-M7 / A-M7：EWMA 一行的其余说法——没装配上、没生成复检段、只记了最近一次 E、到了总量限幅（警示）、上次归零
TEST_CASE("Q7R-B EWMA line: no runtime, no recheck section, only a last E, at the total limit, last reset") {
    assembly::AssemblyDef def;
    abi::ParamSet psOn;
    psOn.set(QStringLiteral("ewmaOn"), true);
    assembly::AsmEwmaState st;
    CHECK(asmEwmaLine(def, st, psOn, false).strText.contains(QStringLiteral("没装配上")));
    assembly::AssemblyDef defNoRecheck = def;
    defNoRecheck.sections.bRecheck = false;
    CHECK(asmEwmaLine(defNoRecheck, st, psOn, true).strText.contains(QStringLiteral("没生成复检段")));
    // 20261012 ZJH 只记了最近一次 E：说那一次的 E 与原因去哪看，不画十字
    st.bHasLast = true;
    st.poseLastE = align::Pose{0.4, 0.0, 0.0};
    AsmEwmaLine l = asmEwmaLine(def, st, psOn, true);
    CHECK_FALSE(l.bMarker);
    CHECK(l.strText.contains(QStringLiteral("400.0")));
    CHECK(l.strText.contains(QStringLiteral("子步")));
    // 20261012 ZJH 上次归零（没学过时说）
    st.nResetKind = static_cast<int>(assembly::AsmEwmaReset::Recalibrated);
    st.nResetMs = QDateTime(QDate(2026, 10, 12), QTime(9, 30)).toMSecsSinceEpoch();
    CHECK(asmEwmaLine(def, st, psOn, true).strText.contains(QStringLiteral("重新标定")));
    st.nResetKind = static_cast<int>(assembly::AsmEwmaReset::CalibChanged);
    CHECK(asmEwmaLine(def, st, psOn, true).strText.contains(QStringLiteral("标定或拍照位置换了")));
    // 20261012 ZJH 到了总量限幅：警示
    assembly::AsmEwmaState full;
    full.poseBias = align::Pose{0.1, 0.0, 0.0};   // 20261012 ZJH 缺省总量限幅 0.1 mm
    full.nUpdates = 40;
    l = asmEwmaLine(def, full, psOn, true);
    CHECK(l.bWarn);
    CHECK(l.strText.contains(QStringLiteral("总量限幅")));
    abi::ParamSet psBig = psOn;
    psBig.set(QStringLiteral("ewmaMaxMm"), 0.5);   // 20261012 ZJH 限幅放大：不再警示
    CHECK_FALSE(asmEwmaLine(def, full, psBig, true).bWarn);
}

// 20261012 ZJH Q7 评审 B-I1：散点量程只看门限与残差点（十字不撑量程）；十字出了量程钉在边上
TEST_CASE("Q7R-B scatter range ignores the marker and pins an outside marker to the edge") {
    const QVector<align::Pose> vecPts = {align::Pose{0.002, -0.001, 0.0}, align::Pose{-0.003, 0.004, 0.0}};
    AsmScatterRange r = asmScatterRange(vecPts, 0.020, true, align::Pose{-0.1, 0.05, 0.0});
    CHECK(r.dRangeMm == doctest::Approx(0.030));   // 20261012 ZJH 门限 × 1.5（点都在门限里）
    CHECK(r.bMarkerPinned);
    CHECK(std::fabs(r.poseMarkerShown.dX) <= r.dRangeMm);
    CHECK(r.poseMarkerShown.dX < 0.0);             // 20261012 ZJH 钉在同一侧
    CHECK(std::fabs(r.poseMarkerShown.dY) <= r.dRangeMm);
    r = asmScatterRange(vecPts, 0.020, true, align::Pose{-0.012, 0.008, 0.0});
    CHECK_FALSE(r.bMarkerPinned);                  // 20261012 ZJH 量程里：原样
    CHECK(r.poseMarkerShown.dX == -0.012);
    r = asmScatterRange({align::Pose{0.05, 0.0, 0.0}}, 0.020, false, align::Pose{});
    CHECK(r.dRangeMm == doctest::Approx(0.055));   // 20261012 ZJH 点更远：最远点 × 1.1
}

// 20261012 ZJH Q9a-T2 看板：机械手文本协议的运动输出——脚注说通道与等到位 / 轮询；运动输出行按控制器 X / Y / Rz
TEST_CASE("Q9a-T2 dashboard motion: robot text protocol footnote names the channel and the in-position mode; rows use the controller axes X / Y / Rz") {
    assembly::AssemblyDef def;
    def.stage.eKind = align::StageKind::Robot;
    def.platform.sign = align::AxisSign{1, 1, 1};
    def.motion.eKind = assembly::AsmMotionKind::Robot;
    def.motion.strChannel = QStringLiteral("arm1");
    AsmStatusView v;
    QString strNote;
    const QVector<AsmMotionRow> rows = asmMotionRows(def, v, &strNote);
    INFO(strNote.toStdString());
    CHECK(strNote.contains(QStringLiteral("机械手")));
    CHECK(strNote.contains(QStringLiteral("arm1")));
    CHECK(strNote.contains(QStringLiteral("等到位行")));
    REQUIRE(rows.size() == 3);
    CHECK(rows[2].strAxis.contains(QStringLiteral("Rz")));
    def.motion.robot.bWaitDone = false;
    asmMotionRows(def, v, &strNote);
    CHECK(strNote.contains(QStringLiteral("轮询到位")));
}

// 20261013 ZJH Q9c-T6 只拾取工位的看板：单次触发发「拾取」；世界引导量 = 最近一次拾取的料偏差（引导对位留下的产品偏差不冒充）；
// 运动输出 = 抓取位姿、不算增量（脚注说明，不说「还没拍过照」）；引导对位 + 拾取照旧取计算那一份
TEST_CASE("Q9c-T6 dashboard on a pick-only station: single trigger fires pick, guidance shows the part deviation, motion shows the pick pose without a delta") {
    assembly::AssemblyDef def;
    def.strTemplate = assembly::kAsmTemplatePick;
    QString strWhy;
    CHECK(asmSingleTriggerAction(def, &strWhy) == AsmAction::Pick);
    CHECK(strWhy.contains(QStringLiteral("拾取")));
    AsmStatusView v;
    QVector<AsmValueRow> rows = asmGuidanceRows(def, v);   // 20261013 ZJH 没拾取过：三行「—」
    REQUIRE(rows.size() == 3);
    for (const AsmValueRow& r : rows) CHECK(r.strValue == QStringLiteral("—"));
    v.vars.bHasOutput = true;                               // 20261013 ZJH 计算留下的数不当成料偏差
    v.vars.poseProduct = align::Pose{9.0, 9.0, 9.0};
    v.vars.axisOutput = align::Axis3{1.0, 2.0, 3.0};
    v.vars.axisCurrent = align::Axis3{9.0, 21.0, 1.0};
    addTargetMark(&v);
    rows = asmGuidanceRows(def, v);
    CHECK(rows.at(0).strValue == QStringLiteral("—"));
    v.vars.pick.bHasLast = true;
    v.vars.pick.poseLastDev = align::Pose{0.0123, -0.25, 1.5};
    v.vars.pick.axisLast = align::Axis3{10.0, 20.0, 1.5};
    rows = asmGuidanceRows(def, v);
    REQUIRE(rows.size() == 3);
    CHECK(rows.at(0).strValue == QStringLiteral("0.0123 mm"));
    CHECK(rows.at(1).strValue == QStringLiteral("-0.2500 mm"));
    CHECK(rows.at(2).strValue == QStringLiteral("1.500°"));
    QString strNote;
    QVector<AsmMotionRow> m = asmMotionRows(def, v, &strNote);
    REQUIRE(m.size() == 3);
    CHECK(m.at(0).strTarget == QStringLiteral("10.0000 mm"));
    CHECK(m.at(1).strTarget == QStringLiteral("20.0000 mm"));
    CHECK(m.at(2).strTarget == QStringLiteral("1.500°"));
    for (const AsmMotionRow& r : m) CHECK(r.strDelta == QStringLiteral("—"));   // 20261013 ZJH 有当前轴位也不算增量
    CHECK(strNote.contains(QStringLiteral("只拾取")));
    CHECK_FALSE(strNote.contains(QStringLiteral("还没拍过照")));
    // 20261013 ZJH UVW（X1X2Y）只拾取：实轴目标 = IK(抓取位姿)、不算增量（BV 测试向量：IK(1.2, −0.7, 0.3°) = 0.8988 / 1.4957 / 1.0057）
    assembly::AssemblyDef defUvw = def;
    defUvw.stage.eKind = align::StageKind::Uvw;
    defUvw.stage.uvw = align::uvwDefaultParam(align::UvwLayout::X1X2Y);
    defUvw.platform.sign = align::AxisSign{1, 1, 1};
    AsmStatusView vu = v;
    vu.vars.pick.axisLast = align::Axis3{1.2, -0.7, 0.3};
    vu.vars.axisOutput = align::Axis3{5.0, 5.0, 0.0};   // 20261013 ZJH 计算留下的目标不当成抓取位姿
    m = asmMotionRows(defUvw, vu, &strNote);
    REQUIRE(m.size() == 3);
    CHECK(m.at(0).strTarget == QStringLiteral("0.8988 mm"));
    CHECK(m.at(1).strTarget == QStringLiteral("1.4957 mm"));
    CHECK(m.at(2).strTarget == QStringLiteral("1.0057 mm"));
    for (const AsmMotionRow& r : m) CHECK(r.strDelta == QStringLiteral("—"));
    CHECK(strNote.contains(QStringLiteral("只拾取")));
    CHECK_FALSE(strNote.contains(QStringLiteral("还没拍过照")));
    // 20261013 ZJH 引导对位 + 拾取：单次触发、引导量、运动输出照旧
    assembly::AssemblyDef defGuide;
    defGuide.sections.bPick = true;
    CHECK(asmSingleTriggerAction(defGuide, nullptr) == AsmAction::Full);
    rows = asmGuidanceRows(defGuide, v);
    CHECK(rows.at(0).strValue == QStringLiteral("9.0000 mm"));
    m = asmMotionRows(defGuide, v, &strNote);
    REQUIRE(m.size() == 3);
    CHECK(m.at(0).strTarget == QStringLiteral("1.0000 mm"));
    CHECK(m.at(0).strDelta == QStringLiteral("-8.0000 mm"));
    CHECK_FALSE(strNote.contains(QStringLiteral("只拾取")));
    // 20261013 ZJH 贴装（没有闭环）：单次触发发计算
    assembly::AssemblyDef defPlace;
    defPlace.strTemplate = assembly::kAsmTemplatePlace;
    CHECK(asmSingleTriggerAction(defPlace, nullptr) == AsmAction::Compute);
}

// 20261013 ZJH Q9c 评审 B-M4：引导量那一段的标题按模板——只拾取时下面的数是料偏差（不是产品偏差 P）
TEST_CASE("Q9cR-B the guidance section title follows the template: product deviation P with a core, part deviation for pick only") {
    assembly::AssemblyDef d;
    CHECK(asmGuidanceTitle(d).contains(QStringLiteral("产品偏差 P")));
    d.strTemplate = assembly::kAsmTemplatePlace;
    d.sections.bPick = true;
    CHECK(asmGuidanceTitle(d).contains(QStringLiteral("产品偏差 P")));
    d.strTemplate = assembly::kAsmTemplatePick;
    CHECK(asmGuidanceTitle(d).contains(QStringLiteral("料偏差")));
    CHECK_FALSE(asmGuidanceTitle(d).contains(QStringLiteral("产品偏差")));
}

// 20261013 ZJH Q10a-T6（设计 §3、§5）：看板「拍照」一行——取最新的、拍照节点带子步的那一条：台数、最慢出帧、偏差（帧到达偏移最晚 − 最早）；
// 戳了没出帧的另说；追踪里没有写「还没有」
TEST_CASE("Q10a-T6 dashboard shot line: newest capture node with sub-steps gives cameras, slowest frame and skew; lost frames counted; none yet") {
    CHECK(asmShotSummary({}).contains(QStringLiteral("还没有")));
    assembly::AsmTraceEntry older;
    assembly::AsmTraceNode n1;
    n1.strNode = assembly::trunk::kCapTarget;
    n1.nStartUs = 0;   // 20261014 ZJH Q10a 评审 B-I5：跑过（没跑的拍照节点不算）
    n1.vecSub.push_back(assembly::AsmTraceSub{0, QStringLiteral("目标1"), 100, 30000, true, QString()});
    older.vecNodes.push_back(n1);
    assembly::AsmTraceEntry newer;
    assembly::AsmTraceNode n2;
    n2.strNode = assembly::trunk::kCapObject;
    n2.nStartUs = 0;
    n2.vecSub.push_back(assembly::AsmTraceSub{0, QStringLiteral("对象1"), 100, 12000, true, QString()});
    n2.vecSub.push_back(assembly::AsmTraceSub{0, QStringLiteral("对象2"), 600, 15000, true, QString()});
    n2.vecSub.push_back(assembly::AsmTraceSub{0, QStringLiteral("对象3"), 100, 0, false, QString()});
    newer.vecNodes.push_back(n2);
    assembly::AsmTraceEntry plain;   // 20261013 ZJH 最新一条没有拍照（计算）：往回找
    assembly::AsmTraceNode n3;
    n3.strNode = assembly::trunk::kAlignSolve;
    plain.vecNodes.push_back(n3);
    const QString str = asmShotSummary({older, newer, plain});
    CHECK(str.contains(QStringLiteral("拍照 3 个位置")));   // 20261014 ZJH Q10a 评审 B-I6：数位置
    CHECK(str.contains(QStringLiteral("最慢出帧 15.0 ms")));
    CHECK(str.contains(QStringLiteral("偏差 3.5 ms")));
    CHECK(str.contains(QStringLiteral("1 个没出帧")));
    CHECK(asmShotSummary({older}).contains(QStringLiteral("最慢出帧 30.0 ms")));
}

// 20261014 ZJH Q10a 评审 B-I5 / B-I6：看板「拍照」一行取最近跑过的那个拍照节点——一条追踪里拍目标后拍对象取拍对象；
// 跑过但没有子步（一个都没戳出去 / 文件来源）就说没戳出，不往回找上一拍的好数据；门没放行（没跑）的拍照节点跳过
TEST_CASE("Q10a review dashboard shot line: newest node that ran, even within one entry; no sub-steps says nothing was triggered; skipped nodes ignored") {
    assembly::AsmTraceEntry good;   // 20261014 ZJH 早些时候的一拍好数据
    assembly::AsmTraceNode g;
    g.strNode = assembly::trunk::kCapTarget;
    g.nStartUs = 0;
    g.vecSub.push_back(assembly::AsmTraceSub{0, QStringLiteral("目标1"), 100, 12000, true, QString()});
    good.vecNodes.push_back(g);
    assembly::AsmTraceEntry full;   // 20261014 ZJH 一条全流程：拍目标（两台）→ 拍对象（一台）
    assembly::AsmTraceNode t;
    t.strNode = assembly::trunk::kCapTarget;
    t.nStartUs = 0;
    t.vecSub.push_back(assembly::AsmTraceSub{0, QStringLiteral("目标1"), 100, 12000, true, QString()});
    t.vecSub.push_back(assembly::AsmTraceSub{0, QStringLiteral("目标2"), 100, 14000, true, QString()});
    full.vecNodes.push_back(t);
    assembly::AsmTraceNode o;
    o.strNode = assembly::trunk::kCapObject;
    o.nStartUs = 20000;
    o.vecSub.push_back(assembly::AsmTraceSub{0, QStringLiteral("对象1"), 20100, 9000, true, QString()});
    full.vecNodes.push_back(o);
    const QString strFull = asmShotSummary({good, full});
    CHECK(strFull.contains(QStringLiteral("拍照 1 个位置")));        // 20261014 ZJH 拍对象那一拍
    CHECK(strFull.contains(QStringLiteral("最慢出帧 9.0 ms")));
    assembly::AsmTraceEntry none;   // 20261014 ZJH 最近一拍拍照节点跑了、一个都没戳出去
    assembly::AsmTraceNode e;
    e.strNode = assembly::trunk::kCapObject;
    e.nStartUs = 0;
    none.vecNodes.push_back(e);
    CHECK(asmShotSummary({good, none}).contains(QStringLiteral("没有戳出相机")));
    assembly::AsmTraceEntry gated;  // 20261014 ZJH 门没放行：拍照节点没跑（nStartUs = −1）——往回找
    assembly::AsmTraceNode s;
    s.strNode = assembly::trunk::kCapObject;
    gated.vecNodes.push_back(s);
    CHECK(asmShotSummary({good, gated}).contains(QStringLiteral("最慢出帧 12.0 ms")));
}

// 20261014 ZJH Q11a-T5（设计 §6）：看板运动输出脚注——周期交换点名通道、两块基址、格式与字序；物理平台补一句目标逆解成实轴
TEST_CASE("Q11a-T5 dashboard motion: the cyclic exchange footnote names the channel, both block bases, the format and the word order; a physical stage adds the inverse note") {
    assembly::AssemblyDef def;
    def.motion.eKind = assembly::AsmMotionKind::Cyclic;
    def.motion.strChannel = QStringLiteral("gw");
    def.motion.cyclic.nOutBase = 300;
    def.motion.cyclic.nInBase = 320;
    def.motion.cyclic.eFormat = assembly::AsmWordFormat::I32k;
    def.motion.cyclic.eOrder = assembly::AsmWordOrder::HighFirst;
    AsmStatusView v;
    QString strNote;
    asmMotionRows(def, v, &strNote);
    INFO(strNote.toStdString());
    CHECK(strNote.contains(QStringLiteral("周期交换")));
    CHECK(strNote.contains(QStringLiteral("gw")));
    CHECK(strNote.contains(QStringLiteral("300")));
    CHECK(strNote.contains(QStringLiteral("320")));
    CHECK(strNote.contains(assembly::asmWordFormatText(assembly::AsmWordFormat::I32k)));
    CHECK(strNote.contains(assembly::asmWordOrderText(assembly::AsmWordOrder::HighFirst)));
    CHECK_FALSE(strNote.contains(QStringLiteral("目标逆解成实轴下发")));   // 20261014 ZJH XYθ：不说逆解
    def.stage.eKind = align::StageKind::Uvw;                               // 20261014 ZJH 物理平台
    def.stage.uvw = align::uvwDefaultParam(align::UvwLayout::X1X2Y);
    def.platform.sign = align::AxisSign{1, 1, 1};
    asmMotionRows(def, v, &strNote);
    // 20261014 ZJH Q11a 变异 Q-E07 存活后改：核整句——UVW 时看板别的说明里本来就有「实轴」两个字，只核这两个字照不出脚注丢了那半句
    CHECK(strNote.contains(QStringLiteral("目标逆解成实轴下发")));
}

// 20261014 ZJH Q11b-T4：看板运动输出脚注——运动插件点名设备与实际用的轴；物理平台补一句目标逆解成实轴
TEST_CASE("Q11b-T4 dashboard motion: the plugin footnote names the device and the axes it uses; a physical stage adds the inverse note") {
    assembly::AssemblyDef def;
    def.motion.eKind = assembly::AsmMotionKind::Plugin;
    def.motion.strDevice = QStringLiteral("M1");
    def.motion.vecAxisMap = {4, 0, 2};
    AsmStatusView v;
    QString strNote;
    asmMotionRows(def, v, &strNote);
    INFO(strNote.toStdString());
    CHECK(strNote.contains(QStringLiteral("运动插件")));
    CHECK(strNote.contains(QStringLiteral("M1")));
    CHECK(strNote.contains(QStringLiteral("4 / 0 / 2")));
    CHECK_FALSE(strNote.contains(QStringLiteral("目标逆解成实轴下发")));    // 20261014 ZJH XYθ：不说逆解
    def.stage.eKind = align::StageKind::Uvw;                               // 20261014 ZJH 物理平台
    def.stage.uvw = align::uvwDefaultParam(align::UvwLayout::X1X2Y);
    def.platform.sign = align::AxisSign{1, 1, 1};
    asmMotionRows(def, v, &strNote);
    CHECK(strNote.contains(QStringLiteral("目标逆解成实轴下发")));
}
