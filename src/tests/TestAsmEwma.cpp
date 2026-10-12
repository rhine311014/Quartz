// 20261012 ZJH Q7-T1 贴后复检闭环——EWMA 偏置的滤波核心与引擎变量（设计 docs/superpowers/specs/2026-10-12-quartz-q7-recheck-ewma-design.md）。
// 压舱：增量写法 B_k = B_{k−1} + λ·E_k 配「剔掉 B 的复检残差」E_k = d − B_{k−1} 收敛到 d；原稿的 (1−λ)B + λE 同样的 E 只到 d / 2（验收：d 收敛到 d，不是 d/2）
#include <doctest/doctest.h>
#include "AlignOutput.h"
#include "AsmEwma.h"
#include "AsmStepCore.h"     // 20261012 ZJH Q7-T2：pipelineSettingsOf
#include "AsmTestSupport.h"   // 20261012 ZJH Q7-T3：步进夹具（场景端口 + 仿真平台）
#include "AsmTrunk.h"
#include "AsmVars.h"
#include "ResultTable.h"

#include <QJsonObject>
#include <cmath>
#include <limits>

using namespace quartz::assembly;
using quartz::align::Pose;

namespace {

// 20261012 ZJH 限幅放大到不碰的设置（只看公式）
AsmEwmaSettings wideSettings() {
    AsmEwmaSettings s;
    s.bOn = true;
    s.dLambda = 0.2;
    s.dRangeMm = 10.0;
    s.dRangeDeg = 10.0;
    s.dStepMm = 10.0;
    s.dStepDeg = 10.0;
    s.dMaxMm = 10.0;
    s.dMaxDeg = 10.0;
    return s;
}

}   // namespace

TEST_CASE("Q7-T1 EWMA incremental form converges to d; the classic form stops at d/2") {
    const Pose d{0.03, -0.02, 0.01};   // 20261012 ZJH 真实系统偏差（实际 − 理想）
    const AsmEwmaSettings set = wideSettings();
    AsmEwmaState st;
    Pose classic;                      // 20261012 ZJH 原稿写法 B = (1−λ)B + λE 的对照
    for (int k = 0; k < 30; ++k) {
        // 20261012 ZJH 补偿生效后复检看到的残差：E_k = d − B_{k−1}（复检剔掉 B、对位瞄准理想 − B）
        const Pose e{d.dX - st.poseBias.dX, d.dY - st.poseBias.dY, d.dDeg - st.poseBias.dDeg};
        const AsmEwmaStep step = asmEwmaUpdate(st, e, set, 1000 + k);
        REQUIRE(step.bUsed);
        CHECK_FALSE(step.bClamped);
        st = step.state;
        const Pose eClassic{d.dX - classic.dX, d.dY - classic.dY, d.dDeg - classic.dDeg};
        classic = Pose{0.8 * classic.dX + 0.2 * eClassic.dX, 0.8 * classic.dY + 0.2 * eClassic.dY, 0.8 * classic.dDeg + 0.2 * eClassic.dDeg};
    }
    // 20261012 ZJH 30 件：误差 0.8^30 ≈ 0.12%（< 1%）
    CHECK(std::fabs(st.poseBias.dX - d.dX) < 0.01 * std::fabs(d.dX));
    CHECK(std::fabs(st.poseBias.dY - d.dY) < 0.01 * std::fabs(d.dY));
    CHECK(std::fabs(st.poseBias.dDeg - d.dDeg) < 0.01 * std::fabs(d.dDeg));
    CHECK(std::fabs(classic.dX - d.dX / 2.0) < 0.01 * std::fabs(d.dX));   // 20261012 ZJH 经典写法停在一半
    CHECK(st.nUpdates == 30);
    CHECK(st.nUpdatedMs == 1029);
    CHECK(st.bHasLast);
}

TEST_CASE("Q7-T1 EWMA protections: step and total clamps, range and non-finite rejection, off and bad settings") {
    AsmEwmaSettings set;   // 20261012 ZJH 缺省：λ 0.2、范围 0.5、单次 0.02、总量 0.1
    set.bOn = true;
    AsmEwmaState st;
    // 20261012 ZJH 单次限幅：E = 0.4 mm → λE = 0.08，截到 0.02
    AsmEwmaStep r = asmEwmaUpdate(st, Pose{0.4, 0.0, 0.0}, set, 1);
    REQUIRE(r.bUsed);
    CHECK(r.bClamped);
    CHECK(r.state.poseBias.dX == doctest::Approx(0.02));
    CHECK(r.state.poseBias.dY == 0.0);
    CHECK(r.strWhy.contains(QStringLiteral("单次")));
    // 20261012 ZJH 总量限幅：B 已在 0.095，再加 0.02 截到 0.1
    st.poseBias = Pose{0.095, 0.0, 0.0};
    r = asmEwmaUpdate(st, Pose{0.1, 0.0, 0.0}, set, 2);
    REQUIRE(r.bUsed);
    CHECK(r.bClamped);
    CHECK(r.state.poseBias.dX == doctest::Approx(0.1));
    CHECK(r.strWhy.contains(QStringLiteral("总量")));
    // 20261012 ZJH 负方向同样截
    st.poseBias = Pose{};
    r = asmEwmaUpdate(st, Pose{0.0, -0.4, -0.3}, set, 3);
    CHECK(r.state.poseBias.dY == doctest::Approx(-0.02));
    CHECK(r.state.poseBias.dDeg == doctest::Approx(-0.02));
    // 20261012 ZJH 合理范围外：不进，B 不动，但记下最近一次 E
    r = asmEwmaUpdate(st, Pose{0.6, 0.0, 0.0}, set, 4);
    CHECK_FALSE(r.bUsed);
    CHECK(r.state.poseBias.dX == 0.0);
    CHECK(r.state.bHasLast);
    CHECK(r.state.poseLastE.dX == doctest::Approx(0.6));
    CHECK(r.strWhy.contains(QStringLiteral("合理范围")));
    r = asmEwmaUpdate(st, Pose{0.0, 0.0, 0.6}, set, 5);   // 20261012 ZJH 角度超
    CHECK_FALSE(r.bUsed);
    // 20261012 ZJH 非有限数：不进，也不记成「最近一次 E」
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    r = asmEwmaUpdate(st, Pose{dNaN, 0.0, 0.0}, set, 6);
    CHECK_FALSE(r.bUsed);
    CHECK_FALSE(r.state.bHasLast);
    CHECK(r.strWhy.contains(QStringLiteral("有限数")));
    // 20261012 ZJH 没开：不进、说没开
    AsmEwmaSettings off = set;
    off.bOn = false;
    r = asmEwmaUpdate(st, Pose{0.01, 0.0, 0.0}, off, 7);
    CHECK_FALSE(r.bUsed);
    CHECK(r.state.poseBias.dX == 0.0);
    CHECK(r.strWhy.contains(QStringLiteral("没开")));
    // 20261012 ZJH 设置不合法：当没开、说原因
    for (double dLambda : {0.0, -0.1, 1.5}) {
        AsmEwmaSettings bad = set;
        bad.dLambda = dLambda;
        QString strWhy;
        CHECK_FALSE(asmEwmaSettingsValid(bad, &strWhy));
        r = asmEwmaUpdate(st, Pose{0.01, 0.0, 0.0}, bad, 8);
        CHECK_FALSE(r.bUsed);
        CHECK(r.strWhy.contains(QStringLiteral("λ")));
    }
    AsmEwmaSettings badRange = set;
    badRange.dStepDeg = 0.0;
    CHECK_FALSE(asmEwmaSettingsValid(badRange, nullptr));
    CHECK(asmEwmaSettingsValid(set, nullptr));
    CHECK(asmEwmaSettingsValid(AsmEwmaSettings(), nullptr));   // 20261012 ZJH 缺省值本身合法（只是关着）
}

TEST_CASE("Q7-T1 EWMA conventions: E = -P_raw; B drawn in the residual (output) frame") {
    const Pose raw{0.05, -0.02, 0.3};   // 20261012 ZJH 原始产品偏差（目标 − 对象）
    const Pose e = asmEwmaEOfRaw(raw);
    CHECK(e.dX == doctest::Approx(-0.05));
    CHECK(e.dY == doctest::Approx(0.02));
    CHECK(e.dDeg == doctest::Approx(-0.3));
    quartz::align::PlatformParam plat;
    plat.sign = quartz::align::AxisSign{1, -1, -1};   // 20261012 ZJH 出厂轴向
    const Pose b{0.01, 0.02, 0.03};
    const Pose shown = asmEwmaBiasAsResidual(b, plat);
    // 20261012 ZJH 不补偿时原始产品偏差 ≈ −B，输出版 ×轴向：(−0.01·1, −0.02·−1, −0.03·−1)
    CHECK(shown.dX == doctest::Approx(-0.01));
    CHECK(shown.dY == doctest::Approx(0.02));
    CHECK(shown.dDeg == doctest::Approx(0.03));
    const Pose viaOutput = quartz::align::productOffsetOutput(Pose{-b.dX, -b.dY, -b.dDeg}, plat);   // 20261012 ZJH 与输出版同一条换算
    CHECK(shown.dX == viaOutput.dX);
    CHECK(shown.dY == viaOutput.dY);
    CHECK(shown.dDeg == viaOutput.dDeg);
}

TEST_CASE("Q7-T1 engine variables carry the EWMA state; empty state writes no key; bad values are refused") {
    AsmVarsData d;
    QJsonObject o;
    QString strErr;
    REQUIRE(d.toJson(&o, &strErr));
    CHECK_FALSE(o.contains(QStringLiteral("ewma")));   // 20261012 ZJH 全零不写：关着的工位文件逐字节不变
    d.ewma.poseBias = Pose{0.012, -0.003, 0.004};
    d.ewma.nUpdates = 7;
    d.ewma.bHasLast = true;
    d.ewma.poseLastE = Pose{0.001, 0.002, -0.0005};
    d.ewma.nUpdatedMs = 1760000000123;
    d.ewma.nCalibTsMs = 1760000000000;
    REQUIRE(d.toJson(&o, &strErr));
    REQUIRE(o.contains(QStringLiteral("ewma")));
    AsmVarsData back;
    REQUIRE_MESSAGE(AsmVarsData::fromJson(o, &back, &strErr), strErr.toStdString());
    CHECK(back.ewma.poseBias.dX == d.ewma.poseBias.dX);
    CHECK(back.ewma.poseBias.dY == d.ewma.poseBias.dY);
    CHECK(back.ewma.poseBias.dDeg == d.ewma.poseBias.dDeg);
    CHECK(back.ewma.nUpdates == 7);
    CHECK(back.ewma.bHasLast);
    CHECK(back.ewma.poseLastE.dDeg == d.ewma.poseLastE.dDeg);
    CHECK(back.ewma.nUpdatedMs == d.ewma.nUpdatedMs);
    CHECK(back.ewma.nCalibTsMs == d.ewma.nCalibTsMs);
    CHECK_FALSE(back.extra.contains(QStringLiteral("ewma")));   // 20261012 ZJH 认识的键不进 extra
    // 20261012 ZJH 老文件（没有 ewma 段）：全零
    QJsonObject oOld = o;
    oOld.remove(QStringLiteral("ewma"));
    AsmVarsData old;
    REQUIRE(AsmVarsData::fromJson(oOld, &old, &strErr));
    CHECK(old.ewma.isEmpty());
    // 20261012 ZJH 非有限数拒写并点名；件数不是非负整数拒读
    AsmVarsData bad = d;
    bad.ewma.poseBias.dY = std::numeric_limits<double>::infinity();
    QJsonObject oBad;
    CHECK_FALSE(bad.toJson(&oBad, &strErr));
    CHECK(strErr.contains(QStringLiteral("ewma")));
    QJsonObject oN = o;
    QJsonObject oE = oN.value(QStringLiteral("ewma")).toObject();
    oE.insert(QStringLiteral("n"), 2.5);
    oN.insert(QStringLiteral("ewma"), oE);
    CHECK_FALSE(AsmVarsData::fromJson(oN, &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("ewma.n")));
}

namespace {

// 20261012 ZJH Q7-T3 一件：平台回零位（新的一件带着初始偏差）→ 拍对象 → 计算（含 B）→ 按 A 摆平台再多偏 δ（贴合之后的系统偏移）→ 复检
quartz::abi::ResultTable onePart(quartz::test::AsmStepRig& rig, const quartz::align::Axis3& delta) {
    rig.pStage->setAxis(quartz::align::Axis3{});
    rig.run(AsmAction::Object);
    rig.run(AsmAction::Compute);
    const quartz::align::Axis3 a = rig.pRt->vars().snapshot().axisOutput;   // 20261012 ZJH 算出的目标轴位（含 B）
    rig.pStage->setAxis(quartz::align::Axis3{a.dX + delta.dX, a.dY + delta.dY, a.dD + delta.dD});
    quartz::abi::ResultTable t;
    rig.run(AsmAction::Recheck, &t);
    return t;
}

}   // namespace

// 20261012 ZJH Q7-T3 验收（路线表 Q7 行）：贴合之后每件都多偏 δ（复检之前），开 EWMA 跑 30 件——B 收敛到「不补偿时复检看到的偏差」d，
// 不是 d / 2；残差趋零。复检每件都进滤波、输出带 B
TEST_CASE("Q7-T3 recheck learns a post-placement bias: B converges to d (not d/2) and the residual goes to zero") {
    quartz::test::AsmStepRig rig(2);
    rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaOn"), true);
    rig.run(AsmAction::Target);
    const quartz::align::Axis3 delta{0.02, -0.015, 0.008};   // 20261012 ZJH 贴后偏移（加在平台轴位上）
    Pose e0;          // 20261012 ZJH 第一件（B = 0）的 E：就是要学的 d
    Pose eLast;       // 20261012 ZJH 最后一件的 E
    for (int k = 0; k < 30; ++k) {
        const quartz::abi::ResultTable t = onePart(rig, delta);
        INFO("part " << k);
        REQUIRE(t.scalar(QStringLiteral("复检.ewma")).value(0).toBool());
        const AsmVarsData v = rig.pRt->vars().snapshot();
        REQUIRE(v.ewma.bHasLast);
        if (k == 0) e0 = v.ewma.poseLastE;
        eLast = v.ewma.poseLastE;
    }
    const AsmVarsData v = rig.pRt->vars().snapshot();
    CHECK(v.ewma.nUpdates == 30);
    const double dE0 = std::hypot(e0.dX, e0.dY);
    MESSAGE("d = (" << e0.dX << ", " << e0.dY << ", " << e0.dDeg << ")  B = (" << v.ewma.poseBias.dX << ", " << v.ewma.poseBias.dY << ", " << v.ewma.poseBias.dDeg << ")");
    REQUIRE(dE0 > 0.01);   // 20261012 ZJH 偏差够大（不是零在收敛）
    // 20261012 ZJH B → d（0.8^30 ≈ 0.12%；留 1%）；经典写法会停在一半
    CHECK(std::fabs(v.ewma.poseBias.dX - e0.dX) < 0.01 * dE0);
    CHECK(std::fabs(v.ewma.poseBias.dY - e0.dY) < 0.01 * dE0);
    CHECK(std::fabs(v.ewma.poseBias.dDeg - e0.dDeg) < 0.01 * std::fabs(e0.dDeg) + 1e-6);
    // 20261012 ZJH 残差趋零
    CHECK(std::hypot(eLast.dX, eLast.dY) < 0.01 * dE0);
    // 20261012 ZJH 复检输出带更新后的 B。逐位相等：doctest::Approx 缺省 scale 1，对 0.0x mm 的量差 1e-5 mm 也认相等（变异 W5 曾因此存活）
    const double dBefore = rig.pRt->vars().snapshot().ewma.poseBias.dX;   // 20261012 ZJH 这一件之前的 B
    const quartz::abi::ResultTable t = onePart(rig, delta);
    const double dAfter = rig.pRt->vars().snapshot().ewma.poseBias.dX;    // 20261012 ZJH 这一件之后的 B
    REQUIRE(dAfter != dBefore);   // 20261012 ZJH 这一件确实改了 B（更新前、后才分得出）
    CHECK(t.scalar(QStringLiteral("复检.biasX")).value(0).toDouble() == dAfter);
}

// 20261012 ZJH Q7-T3 复检在「理想」位置上算（剔掉 B）、计算瞄准「理想 − B」：已有 B、没有贴后偏移时，复检看到的 E = −B；
// 若复检也加 B，E 恒为 0、B 永远学不对（裁定 Q7-R1）
TEST_CASE("Q7-T3 recheck measures against the ideal (B excluded) while compute aims at ideal - B") {
    quartz::test::AsmStepRig rig(2);
    rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaOn"), true);
    rig.run(AsmAction::Target);
    const Pose b{0.03, -0.02, 0.0};
    rig.pRt->vars().update([&b](AsmVarsData& d) { d.ewma.poseBias = b; });
    // 20261012 ZJH 各位置的标定时刻不同：对象1 最新、又不是最后一个位置（取最大、不是取最后；裁定 Q7-R6 读入时比它）
    for (const AsmPosition& pos : rig.def.vecPositions) {
        AsmCalibExtra ex;   // 20261012 ZJH 目标1 2000、对象1 5000、目标2 3000、对象2 3500
        ex.nTsMs = pos.strName == QStringLiteral("对象1") ? 5000 : 1000 + pos.nPoint * 1000 + (pos.eRole == AsmRole::Object ? 500 : 0);
        rig.pRt->calib().setCalibFor(pos.strCamera, pos.eRole, rig.scene.trueCalib(pos.nPoint, quartz::align::Axis3{}), ex);
    }
    CHECK(rig.pRt->latestCalibTsMs() == 5000);
    onePart(rig, quartz::align::Axis3{});   // 20261012 ZJH 没有贴后偏移
    const AsmVarsData v = rig.pRt->vars().snapshot();
    REQUIRE(v.ewma.bHasLast);
    CHECK(v.ewma.nCalibTsMs == 5000);   // 20261012 ZJH 进了滤波就记下这份标定的时刻
    CHECK(v.ewma.poseLastE.dX == doctest::Approx(-b.dX).epsilon(1e-6));
    CHECK(v.ewma.poseLastE.dY == doctest::Approx(-b.dY).epsilon(1e-6));
    // 20261012 ZJH 更新：B ← B + 0.2·(−B) = 0.8B
    CHECK(v.ewma.poseBias.dX == doctest::Approx(0.8 * b.dX).epsilon(1e-6));
}

// 20261012 ZJH Q7-T3 全流程里闭环没成（没接运动输出）：复检照跑、这一件不进滤波（记最近一次 E、追踪说原因）；
// 关着时引擎变量一个字不写（文件逐字节不变），输出 ewma 为假
TEST_CASE("Q7-T3 a failed closed loop does not feed the filter; with EWMA off nothing is written to the engine variables") {
    {
        quartz::test::AsmStepRig rig(2, 0.3, -0.2, 0.8, false);   // 20261012 ZJH 没接运动输出：闭环失败
        rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaOn"), true);
        quartz::abi::ResultTable t;
        rig.run(AsmAction::Full, &t);
        REQUIRE_FALSE(t.scalar(QStringLiteral("闭环对位.ok")).isEmpty());
        CHECK_FALSE(t.scalar(QStringLiteral("闭环对位.ok")).value(0).toBool());
        CHECK_FALSE(t.scalar(QStringLiteral("复检.ewma")).value(0).toBool());
        const AsmVarsData v = rig.pRt->vars().snapshot();
        CHECK(v.ewma.nUpdates == 0);
        CHECK(v.ewma.bHasLast);
        const QVector<AsmTraceEntry> vecTrace = rig.pRt->trace().snapshot();
        REQUIRE_FALSE(vecTrace.isEmpty());
        bool bFound = false;
        for (const AsmTraceNode& n : vecTrace.last().vecNodes) {
            if (n.strNode != trunk::kRecheck) continue;
            for (const AsmTraceSub& sub : n.vecSub) {
                if (sub.strStep == QStringLiteral("EWMA 偏置")) {
                    bFound = true;
                    CHECK_FALSE(sub.bOk);
                    CHECK(sub.strNote.contains(QStringLiteral("闭环")));
                }
            }
        }
        CHECK(bFound);
    }
    {
        quartz::test::AsmStepRig rig(2);   // 20261012 ZJH 关着（缺省）
        rig.run(AsmAction::Target);
        quartz::abi::ResultTable t;
        rig.run(AsmAction::Recheck, &t);
        CHECK_FALSE(t.scalar(QStringLiteral("复检.ewma")).value(0).toBool());
        CHECK(rig.pRt->vars().snapshot().ewma.isEmpty());
    }
}

// 20261012 ZJH Q7-T2 补偿节点「EWMA 偏置」一组参数逐个读进计算段设置（键名拼错会静默回缺省），B 取引擎变量；开关关着不加
TEST_CASE("Q7-T2 compensate node params feed the EWMA settings; B comes from the engine variables") {
    quartz::test::AsmStepRig rig(2);
    const Pose b{0.011, -0.022, 0.033};   // 20261012 ZJH 引擎变量里的 B
    rig.pRt->vars().update([&b](AsmVarsData& d) { d.ewma.poseBias = b; });
    {
        AsmPipelineSettings set;
        QString strWhy;
        REQUIRE(pipelineSettingsOf(*rig.pRt, rig.pRt->vars().snapshot(), &set, &strWhy) == AsmErr::None);
        CHECK_FALSE(set.ewma.bOn);     // 20261012 ZJH 缺省关
        CHECK_FALSE(set.comp.bBias);   // 20261012 ZJH 关着不加
    }
    // 20261012 ZJH 每个都给一个不是缺省的值
    const QVariantMap map{{QStringLiteral("ewmaOn"), true},        {QStringLiteral("ewmaLambda"), 0.35},  {QStringLiteral("ewmaRangeMm"), 0.7},
                          {QStringLiteral("ewmaRangeDeg"), 0.8},  {QStringLiteral("ewmaStepMm"), 0.03},  {QStringLiteral("ewmaStepDeg"), 0.04},
                          {QStringLiteral("ewmaMaxMm"), 0.2},     {QStringLiteral("ewmaMaxDeg"), 0.3}};
    for (auto it = map.cbegin(); it != map.cend(); ++it) rig.pRt->setNodeParam(trunk::kCompensate, it.key(), it.value());
    AsmPipelineSettings set;
    QString strWhy;
    REQUIRE(pipelineSettingsOf(*rig.pRt, rig.pRt->vars().snapshot(), &set, &strWhy) == AsmErr::None);
    CHECK(set.ewma.bOn);
    CHECK(set.ewma.dLambda == 0.35);
    CHECK(set.ewma.dRangeMm == 0.7);
    CHECK(set.ewma.dRangeDeg == 0.8);
    CHECK(set.ewma.dStepMm == 0.03);
    CHECK(set.ewma.dStepDeg == 0.04);
    CHECK(set.ewma.dMaxMm == 0.2);
    CHECK(set.ewma.dMaxDeg == 0.3);
    CHECK(set.comp.bBias);                    // 20261012 ZJH 开着就加
    CHECK(set.comp.poseBias.dX == b.dX);      // 20261012 ZJH B 取引擎变量
    CHECK(set.comp.poseBias.dY == b.dY);
    CHECK(set.comp.poseBias.dDeg == b.dDeg);
}
