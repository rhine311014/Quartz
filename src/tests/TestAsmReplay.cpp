// 20261011 ZJH Q2a-T7 胶囊与重放（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §5）的规格用例。
//
// 压舱的几条：
//   ① 计算段五个工步与标定求解：生产轮里各打一份胶囊（输入、用的参数、输出），输出与结果表逐位相同；参数不变重放 == 在线（逐位，差异为空）；
//   ② 改补偿组 / 精度之后重放按新值：差异点名变了的字段，新值与「改参之后在线算一次」逐位相同；重放不写引擎变量、不动平台；
//   ③ 拍照定位、闭环对位、复检、标定走位、存标定不能重放（说明要拍照 / 动平台 / 写标定）；没在生产轮跑过的节点说没有胶囊。
#include <doctest/doctest.h>
#include "AsmReplay.h"        // 被测：胶囊、重放、字段比对
#include "AsmTestSupport.h"   // 工步夹具
#include <cmath>              // std::nextafter
#include <limits>             // NaN
#include <string>

using namespace quartz::assembly;
using quartz::test::AsmStepRig;

namespace {

// 20261011 ZJH 计算段五个工步
const QStringList& computeNodes() {
    static const QStringList s_lst = {trunk::kPixelToWorld, trunk::kCompensate, trunk::kAlignSolve, trunk::kJudge, trunk::kMotionOut};
    return s_lst;
}

// 20261011 ZJH 拍目标 → 拍对象 → 计算（结果表交回）
void computeOnce(AsmStepRig& rig, quartz::abi::ResultTable* pTable) {
    REQUIRE(rig.run(AsmAction::Target).bOk);
    REQUIRE(rig.run(AsmAction::Object).bOk);
    REQUIRE(rig.run(AsmAction::Compute, pTable).bOk);
}

// 20261011 ZJH 胶囊的输出与结果表逐键逐位相同
void checkSameAsTable(const QString& strNode, const AsmFields& fields, const quartz::abi::ResultTable& t) {
    for (auto it = fields.cbegin(); it != fields.cend(); ++it) {
        INFO(strNode.toStdString(), ".", it.key().toStdString());
        CHECK(asmFieldsEqual(it.value(), t.scalar(strNode + QLatin1Char('.') + it.key())));
    }
}

}   // namespace

TEST_CASE("Q2a-T7 胶囊: 「计算」一轮之后五个计算工步各有一份胶囊——输入非空、输出与结果表逐位相同、带上用的参数；参数不变重放 == 在线（差异为空）") {
    AsmStepRig rig(2);
    quartz::abi::ResultTable t;
    computeOnce(rig, &t);
    for (const QString& strNode : computeNodes()) {
        INFO(strNode.toStdString());
        AsmCapsule cap;
        REQUIRE(rig.pRt->capsule(strNode, &cap));
        CHECK(cap.strNode == strNode);
        CHECK(cap.nRunSeq == rig.nSeq);
        CHECK(cap.nTsMs > 0);
        CHECK(cap.bOk);
        CHECK(cap.nErr == 0);
        CHECK(cap.bReplayable);
        CHECK_FALSE(cap.inputs.isEmpty());
        REQUIRE_FALSE(cap.outputs.isEmpty());
        checkSameAsTable(strNode, cap.outputs, t);
        const AsmReplayResult rr = asmReplay(*rig.pRt, strNode);
        REQUIRE_MESSAGE(rr.bOk, rr.strWhy.toStdString());
        INFO("变了：", rr.lstChanged.join(QLatin1Char(',')).toStdString());
        CHECK(rr.lstChanged.isEmpty());
        CHECK(asmFieldsDiff(rr.fields, cap.outputs).isEmpty());
    }
    // 20261011 ZJH 用的参数：补偿的组号、判定的精度（没改过也按缺省记下）
    AsmCapsule capComp, capJudge;
    REQUIRE(rig.pRt->capsule(trunk::kCompensate, &capComp));
    CHECK(capComp.params.value(QStringLiteral("group")).toInt() == 0);
    REQUIRE(rig.pRt->capsule(trunk::kJudge, &capJudge));
    CHECK(capJudge.params.value(QStringLiteral("precX")).toDouble() == doctest::Approx(0.005));
}

TEST_CASE("Q2a-T7 重放: 改补偿组（组 1 有补偿量）后重放补偿——差异点名补偿量与对象点，新值与改参后在线算的逐位相同；改精度后重放判定——精度内翻了；重放不写引擎变量、不动平台") {
    AsmStepRig rig(2);
    quartz::abi::ResultTable t0;
    computeOnce(rig, &t0);
    rig.pRt->vars().update([](AsmVarsData& d) { d.vecOffsetGroups[1] = quartz::align::OffsetEntry{0.01, -0.02, 0.05}; });   // 20261011 ZJH 组 1 有补偿量
    const quint64 nRev = rig.pRt->vars().revision();          // 20261011 ZJH 引擎变量的改动计数
    const quartz::align::Axis3 a0 = rig.pStage->axis();       // 20261011 ZJH 平台此刻的轴位
    rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("group"), 1);   // 20261011 ZJH 只改镜像（同方案改参经装配器那条路）
    const AsmReplayResult rr = asmReplay(*rig.pRt, trunk::kCompensate);
    REQUIRE_MESSAGE(rr.bOk, rr.strWhy.toStdString());
    CHECK(rr.lstChanged.contains(QStringLiteral("offX")));
    CHECK(rr.lstChanged.contains(QStringLiteral("objX")));
    CHECK(rr.lstChanged.contains(QStringLiteral("group")));
    CHECK(rr.fields.value(QStringLiteral("group")) == QVariantList{1});
    CHECK(rig.pRt->vars().revision() == nRev);    // 20261011 ZJH 重放不写引擎变量
    CHECK(rig.pStage->axis().dX == a0.dX);        // 20261011 ZJH 不动平台
    CHECK(rig.pStage->axis().dD == a0.dD);
    // 20261011 ZJH 改参之后在线再算一次：与重放逐位相同
    rig.setParams(trunk::kCompensate, {{QStringLiteral("group"), 1}});
    quartz::abi::ResultTable t1;
    REQUIRE(rig.run(AsmAction::Compute, &t1).bOk);
    checkSameAsTable(trunk::kCompensate, rr.fields, t1);
    // 20261011 ZJH 判定：起始偏差 (0.3, −0.2, 0.8°) 远在缺省精度 0.005 之外；精度放宽到 10 之后重放就在精度内
    AsmCapsule capJudge;
    REQUIRE(rig.pRt->capsule(trunk::kJudge, &capJudge));
    REQUIRE(capJudge.outputs.value(QStringLiteral("precOk")) == QVariantList{false});
    for (const char* sz : {"precX", "precY", "precD"}) rig.pRt->setNodeParam(trunk::kJudge, QLatin1String(sz), 10.0);
    const AsmReplayResult rj = asmReplay(*rig.pRt, trunk::kJudge);
    REQUIRE_MESSAGE(rj.bOk, rj.strWhy.toStdString());
    CHECK(rj.lstChanged.contains(QStringLiteral("precOk")));
    CHECK(rj.fields.value(QStringLiteral("precOk")) == QVariantList{true});
}

TEST_CASE("Q2a-T7 重放: 拍照定位、闭环对位、复检、标定走位、存标定不能重放（说明为什么）；没在生产轮跑过的节点说没有胶囊") {
    AsmStepRig rig(1);
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
    REQUIRE(rig.run(AsmAction::Full).bOk);        // 20261011 ZJH 拍目标 → 闭环 → 复检
    REQUIRE(rig.run(AsmAction::Calibrate).bOk);   // 20261011 ZJH 走位 → 求解 → 存
    for (const QString& strNode : {trunk::kCapTarget, trunk::kLoop, trunk::kRecheck, trunk::kCalibWalk, trunk::kCalibSave}) {
        INFO(strNode.toStdString());
        AsmCapsule cap;
        REQUIRE(rig.pRt->capsule(strNode, &cap));   // 20261011 ZJH 胶囊照打（检查器要看上次输出）
        CHECK_FALSE(cap.bReplayable);
        CHECK_FALSE(cap.outputs.isEmpty());
        const AsmReplayResult rr = asmReplay(*rig.pRt, strNode);
        CHECK_FALSE(rr.bOk);
        CHECK(rr.strWhy.contains(QStringLiteral("不能重放")));
    }
    // 20261011 ZJH 全流程不跑拍对象段：没有胶囊
    AsmCapsule capObj;
    CHECK_FALSE(rig.pRt->capsule(trunk::kCapObject, &capObj));
    const AsmReplayResult rr = asmReplay(*rig.pRt, trunk::kCapObject);
    CHECK_FALSE(rr.bOk);
    CHECK(rr.strWhy.contains(QStringLiteral("没有")));
}

TEST_CASE("Q2a-T7 胶囊: 算不成的一轮也交胶囊——结论、错误码随胶囊带着；不能重放，原因写「上次没算成」与本轮的错") {
    AsmStepRig rig(1);
    REQUIRE(rig.run(AsmAction::Target).bOk);
    REQUIRE(rig.run(AsmAction::Object).bOk);
    for (const AsmPosition& p : rig.def.vecPositions) rig.pRt->calib().setCalibFor(p.strCamera, p.eRole, quartz::align::CalibInfo());   // 20261011 ZJH 作废标定
    rig.run(AsmAction::Compute);
    AsmCapsule cap;
    REQUIRE(rig.pRt->capsule(trunk::kPixelToWorld, &cap));
    CHECK_FALSE(cap.bOk);
    CHECK(cap.nErr == static_cast<int>(AsmErr::NoCalib));
    CHECK_FALSE(cap.strErr.isEmpty());
    CHECK_FALSE(cap.bReplayable);
    CHECK(cap.strNoReplay.contains(QStringLiteral("没算成")));
    CHECK(cap.strNoReplay.contains(QStringLiteral("标定")));
    const AsmReplayResult rr = asmReplay(*rig.pRt, trunk::kPixelToWorld);
    CHECK_FALSE(rr.bOk);
    CHECK(rr.strWhy.contains(QStringLiteral("不能重放")));
}

TEST_CASE("Q2a-T7 重放: 标定求解——参数不变重放 == 在线；H 自由度改成相似（定位带噪声）后重放差异点名分辨率与残差") {
    AsmStepRig rig(1);
    rig.scene.dNoisePx = 0.05;   // 20261011 ZJH 带噪声：射影与相似拟合的结果才不同
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
    quartz::abi::ResultTable t;
    REQUIRE(rig.run(AsmAction::Calibrate, &t).bOk);
    AsmCapsule cap;
    REQUIRE(rig.pRt->capsule(trunk::kCalibSolve, &cap));
    CHECK(cap.bReplayable);
    checkSameAsTable(trunk::kCalibSolve, cap.outputs, t);
    AsmReplayResult rr = asmReplay(*rig.pRt, trunk::kCalibSolve);
    REQUIRE_MESSAGE(rr.bOk, rr.strWhy.toStdString());
    CHECK(rr.lstChanged.isEmpty());
    rig.pRt->setNodeParam(trunk::kCalibSolve, QStringLiteral("dof"), 1);   // 20261011 ZJH 相似（4 自由度）
    rr = asmReplay(*rig.pRt, trunk::kCalibSolve);
    REQUIRE_MESSAGE(rr.bOk, rr.strWhy.toStdString());
    CHECK(rr.lstChanged.contains(QStringLiteral("maxResidual")));
}

TEST_CASE("Q2a-T7 字段比对: 逐位比——差一个 ulp 也算不同；NaN 与 NaN 算相同；列表长度不同算不同；整数 1 与浮点 1.0 算不同（类型也是输出的一部分）") {
    CHECK(asmFieldsEqual(QVariantList{1.0, 2.0}, QVariantList{1.0, 2.0}));
    CHECK_FALSE(asmFieldsEqual(QVariantList{0.1}, QVariantList{std::nextafter(0.1, 1.0)}));
    const double dNan = std::numeric_limits<double>::quiet_NaN();
    CHECK(asmFieldsEqual(QVariantList{dNan}, QVariantList{dNan}));
    CHECK_FALSE(asmFieldsEqual(QVariantList{1.0}, QVariantList{1.0, 2.0}));
    CHECK_FALSE(asmFieldsEqual(QVariantList{1}, QVariantList{1.0}));
    CHECK(asmFieldsEqual(QVariantList{QStringLiteral("相机1"), true}, QVariantList{QStringLiteral("相机1"), true}));
    AsmFields a, b;
    a.insert(QStringLiteral("x"), {1.0});
    a.insert(QStringLiteral("y"), {2.0});
    b.insert(QStringLiteral("x"), {1.0});
    b.insert(QStringLiteral("z"), {3.0});
    CHECK(asmFieldsDiff(a, b) == QStringList{QStringLiteral("y"), QStringLiteral("z")});   // 20261011 ZJH 一边有一边没有也算变了
}

// ============================================================================
// 20261012 ZJH Q4 整分支评审修正（A-8）
// ============================================================================

TEST_CASE("Q4R-A8 运动输出在线转不到（判 NG）的胶囊照样能重放：重放走同一分支（只写虚拟字段），与在线逐位相同，不报「算不成」") {
    quartz::align::StageParam st;
    st.eKind = quartz::align::StageKind::Uvw;
    st.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y);
    AsmStepRig rig(2, 0.3, -0.2, 12.0, true, st);   // 20261012 ZJH 产品转了 12°：A 超出允许 10°
    rig.def.limits.dMaxD = 20.0;                    // 20261012 ZJH 超限放宽，靠允许转角兜底
    rig.def.limits.dMinD = -20.0;
    rig.pRt->setDef(rig.def);
    REQUIRE(rig.run(AsmAction::Target).bOk);
    REQUIRE(rig.run(AsmAction::Object).bOk);
    quartz::abi::ResultTable t;
    rig.run(AsmAction::Compute, &t);
    REQUIRE(t.scalar(trunk::kMotionOut + QStringLiteral(".err")).value(0).toInt() == static_cast<int>(AsmErr::OverRun));
    AsmCapsule cap;
    REQUIRE(rig.pRt->capsule(trunk::kMotionOut, &cap));
    CHECK(cap.bReplayable);
    CHECK_FALSE(cap.outputs.contains(QStringLiteral("stageAxis1")));
    const AsmReplayResult rr = asmReplay(*rig.pRt, trunk::kMotionOut);
    REQUIRE_MESSAGE(rr.bOk, rr.strWhy.toStdString());
    CHECK_FALSE(rr.fields.contains(QStringLiteral("stageAxis1")));
    INFO("变了：", rr.lstChanged.join(QLatin1Char(',')).toStdString());
    CHECK(asmFieldsDiff(rr.fields, cap.outputs).isEmpty());
}

TEST_CASE("Q9b-T1 重放: 标定求解按拟合口径——读回口径（走到率 0.98）参数不变重放 == 在线；fitAxes 改成命令步长后重放差异点名口径与最大残差") {
    AsmStepRig rig(1);
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
    rig.setParams(trunk::kCalibSolve, {{QStringLiteral("fitAxes"), 2}});   // 20261012 ZJH 读回轴位
    rig.pStage->setGain(0.98);   // 20261012 ZJH 走不到位：两种口径的结果才不同
    quartz::abi::ResultTable t;
    REQUIRE(rig.run(AsmAction::Calibrate, &t).bOk);
    AsmCapsule cap;
    REQUIRE(rig.pRt->capsule(trunk::kCalibSolve, &cap));
    checkSameAsTable(trunk::kCalibSolve, cap.outputs, t);
    CHECK(t.scalar(QStringLiteral("标定求解.fit")).value(0).toString() == QStringLiteral("读回轴位"));
    AsmReplayResult rr = asmReplay(*rig.pRt, trunk::kCalibSolve);
    REQUIRE_MESSAGE(rr.bOk, rr.strWhy.toStdString());
    CHECK(rr.lstChanged.isEmpty());   // 20261012 ZJH 重放也按读回口径
    rig.pRt->setNodeParam(trunk::kCalibSolve, QStringLiteral("fitAxes"), 1);   // 20261012 ZJH 改成命令步长
    rr = asmReplay(*rig.pRt, trunk::kCalibSolve);
    REQUIRE_MESSAGE(rr.bOk, rr.strWhy.toStdString());
    CHECK(rr.lstChanged.contains(QStringLiteral("fit")));
    CHECK(rr.lstChanged.contains(QStringLiteral("maxResidual")));
    CHECK(rr.fields.value(QStringLiteral("fit")).toList().value(0).toString() == QStringLiteral("命令步长"));
}
