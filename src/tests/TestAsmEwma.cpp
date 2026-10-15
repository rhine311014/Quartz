// 20261012 ZJH Q7-T1 贴后复检闭环——EWMA 偏置的滤波核心与引擎变量（设计 docs/superpowers/specs/2026-10-12-quartz-q7-recheck-ewma-design.md）。
// 压舱：增量写法 B_k = B_{k−1} + λ·E_k 配「剔掉 B 的复检残差」E_k = d − B_{k−1} 收敛到 d；原稿的 (1−λ)B + λE 同样的 E 只到 d / 2（验收：d 收敛到 d，不是 d/2）
#include <doctest/doctest.h>
#include "AlignOutput.h"
#include "AsmEwma.h"
#include "AsmStepCore.h"     // 20261012 ZJH Q7-T2：pipelineSettingsOf
#include "AsmTestSupport.h"   // 20261012 ZJH Q7-T3：步进夹具（场景端口 + 仿真平台）
#include "AsmTrunk.h"
#include "AsmVars.h"
#include "Logger.h"          // 20261012 ZJH Q7-T4：审计收进内存
#include "ResultTable.h"

#include <QDir>
#include <QFile>
#include <QJsonObject>
#include <QMutex>
#include <QUuid>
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
    d.baseOffset = quartz::align::OffsetEntry{0.5, -0.5, 0.05};   // 20261012 ZJH Q7 评审 A-M8：人工补偿（EWMA 段读坏时它要留着）
    QJsonObject o;
    QString strErr;
    REQUIRE(d.toJson(&o, &strErr));
    CHECK_FALSE(o.contains(QStringLiteral("ewma")));   // 20261012 ZJH 全零不写：关着的工位文件逐字节不变
    d.ewma.poseBias = Pose{0.012, -0.003, 0.004};
    d.ewma.nUpdates = 7;
    d.ewma.bHasLast = true;
    d.ewma.poseLastE = Pose{0.001, 0.002, -0.0005};
    d.ewma.nUpdatedMs = 1760000000123;
    d.ewma.strCalibKey = QStringLiteral("0123456789abcdef");   // 20261012 ZJH Q7 评审 A-I3：标定指纹
    d.ewma.bAimValid = true;                                   // 20261012 ZJH Q7 评审 A-I1：瞄准令牌
    d.ewma.poseAimBias = Pose{0.01, 0.0, -0.002};
    d.ewma.nResetKind = static_cast<int>(AsmEwmaReset::Manual);   // 20261012 ZJH Q7 评审 A-M7：归零说明
    d.ewma.nResetMs = 1760000000999;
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
    CHECK(back.ewma.strCalibKey == d.ewma.strCalibKey);
    CHECK(back.ewma.bAimValid);
    CHECK(back.ewma.poseAimBias.dX == d.ewma.poseAimBias.dX);
    CHECK(back.ewma.poseAimBias.dDeg == d.ewma.poseAimBias.dDeg);
    CHECK(back.ewma.nResetKind == d.ewma.nResetKind);
    CHECK(back.ewma.nResetMs == d.ewma.nResetMs);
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
    // 20261012 ZJH Q7 评审 A-M8：EWMA 段读坏（件数不是整数 / 时刻超出范围 / 段不是对象）只丢这一段、告警，人工补偿照读
    const QVector<QPair<QString, QJsonValue>> vecBad = {{QStringLiteral("n"), 2.5}, {QStringLiteral("tsMs"), -5.0}, {QStringLiteral("tsMs"), 1e300}};
    for (const auto& bad2 : vecBad) {
        INFO(bad2.first.toStdString());
        QJsonObject oN = o;
        QJsonObject oE = oN.value(QStringLiteral("ewma")).toObject();
        oE.insert(bad2.first, bad2.second);
        oN.insert(QStringLiteral("ewma"), oE);
        AsmVarsData soft;
        QString strWarn;
        REQUIRE_MESSAGE(AsmVarsData::fromJson(oN, &soft, &strErr, &strWarn), strErr.toStdString());
        CHECK(soft.ewma.isEmpty());
        CHECK(strWarn.contains(QStringLiteral("EWMA")));
        CHECK(soft.baseOffset.dX == 0.5);   // 20261012 ZJH 人工补偿没被连坐
    }
    QJsonObject oNotObj = o;
    oNotObj.insert(QStringLiteral("ewma"), 3);
    AsmVarsData soft2;
    QString strWarn2;
    REQUIRE(AsmVarsData::fromJson(oNotObj, &soft2, &strErr, &strWarn2));
    CHECK(soft2.ewma.isEmpty());
    CHECK_FALSE(strWarn2.isEmpty());
    CHECK(soft2.baseOffset.dY == -0.5);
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
    const QString strKey = rig.pRt->calibFingerprint();   // 20261012 ZJH Q7 评审 A-I3：现在这份标定的指纹
    REQUIRE_FALSE(strKey.isEmpty());
    onePart(rig, quartz::align::Axis3{});   // 20261012 ZJH 没有贴后偏移
    const AsmVarsData v = rig.pRt->vars().snapshot();
    REQUIRE(v.ewma.bHasLast);
    CHECK(v.ewma.strCalibKey == strKey);   // 20261012 ZJH 进了滤波就记下这份标定的指纹
    CHECK_FALSE(v.ewma.bAimValid);         // 20261012 ZJH 令牌用掉了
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
                    CHECK(sub.strNote.contains(QStringLiteral("贴合之前")));   // 20261012 ZJH Q7 评审 A-I1：全流程的复检缺省不进
                }
            }
        }
        CHECK(bFound);
        // 20261012 ZJH 开了「全流程的复检也学」：闭环没成的这一件照样不进，说闭环没成
        rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaFullRecheck"), true);
        rig.run(AsmAction::Full, &t);
        AsmTraceSub sub2;
        bool bFound2 = false;
        const QVector<AsmTraceEntry> vecTrace2 = rig.pRt->trace().snapshot();   // 20261012 ZJH 先存一份（别在临时容器上取元素：range-for 只延长最外层临时量）
        REQUIRE_FALSE(vecTrace2.isEmpty());
        for (const AsmTraceNode& n : vecTrace2.last().vecNodes) {
            if (n.strNode != trunk::kRecheck) continue;
            for (const AsmTraceSub& s : n.vecSub) {
                if (s.strStep == QStringLiteral("EWMA 偏置")) { sub2 = s; bFound2 = true; }
            }
        }
        REQUIRE(bFound2);
        CHECK_FALSE(sub2.bOk);
        CHECK(sub2.strNote.contains(QStringLiteral("这一轮闭环没成")));
        CHECK(rig.pRt->vars().snapshot().ewma.nUpdates == 0);
    }
    {
        quartz::test::AsmStepRig rig(2);   // 20261012 ZJH 关着（缺省）
        rig.run(AsmAction::Target);
        rig.run(AsmAction::Object);
        rig.run(AsmAction::Compute);       // 20261012 ZJH Q7 评审：关着时「计算」也不记令牌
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

namespace {

// 20261012 ZJH Q7-T4 审计收进内存（同 TestAsmCreate 的做法；结束时复位日志单例并删目录）
struct EwmaAuditCapture {
    struct MemorySink : quartz::foundation::ILogSink {
        void write(const quartz::foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
        QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }
        mutable QMutex mutex;
        QStringList lines;
    };
    EwmaAuditCapture() : strDir(QDir::tempPath() + QStringLiteral("/quartz_asmewma_log_") + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);
        quartz::foundation::Logger::instance().resetForTests();
        pMem = std::make_shared<MemorySink>();
        quartz::foundation::Logger::instance().addSink(pMem);
        quartz::foundation::LoggerConfig c;
        c.strDir = strDir;
        REQUIRE(quartz::foundation::Logger::instance().start(c));
    }
    ~EwmaAuditCapture() {
        quartz::foundation::Logger::instance().resetForTests();
        QDir(strDir).removeRecursively();
    }
    // 20261012 ZJH 含 strKey 的审计条数
    int count(const QString& strKey) {
        REQUIRE(quartz::foundation::Logger::instance().flush());
        int n = 0;
        for (const QString& l : pMem->snapshot()) {
            if (l.contains(QStringLiteral("audit")) && l.contains(strKey)) ++n;
        }
        return n;
    }
    // 20261012 ZJH 最后一条含 strKey 的审计原文
    QString last(const QString& strKey) {
        REQUIRE(quartz::foundation::Logger::instance().flush());
        QString s;
        for (const QString& l : pMem->snapshot()) {
            if (l.contains(QStringLiteral("audit")) && l.contains(strKey)) s = l;
        }
        return s;
    }
    QString strDir;
    std::shared_ptr<MemorySink> pMem;
};

// 20261012 ZJH Q7-T4 一份学过的 EWMA 状态（件数、最近一次 E、更新时刻、标定指纹都有）
AsmEwmaState learnedState(const Pose& b, int nUpdates, const QString& strCalibKey) {
    AsmEwmaState st;
    st.poseBias = b;
    st.nUpdates = nUpdates;
    st.bHasLast = true;
    st.poseLastE = Pose{0.001, -0.001, 0.0};
    st.nUpdatedMs = 1760000000000;
    st.strCalibKey = strCalibKey;
    return st;
}

// 20261012 ZJH Q7-T4 各位置的标定时刻都设成 nTsMs（标定本身照真标定）
void stampCalib(quartz::test::AsmStepRig& rig, qint64 nTsMs) {
    for (const AsmPosition& pos : rig.def.vecPositions) {
        AsmCalibExtra ex;
        ex.nTsMs = nTsMs;
        rig.pRt->calib().setCalibFor(pos.strCamera, pos.eRole, rig.scene.trueCalib(pos.nPoint, quartz::align::Axis3{}), ex);
    }
}

// 20261012 ZJH Q7-T4 工位的数据目录（同 AsmStepRig 的构造）
QString dataDir(quartz::test::AsmStepRig& rig) { return rig.tmp.path() + QStringLiteral("/装配1"); }

// 20261012 ZJH Q7-T4 盘上某个品种的引擎变量（另开一个存取对象读，不碰运行时那份）
AsmVarsData onDisk(quartz::test::AsmStepRig& rig, const QString& strProduct) {
    AsmVarsStore store(dataDir(rig));
    QString strWarn;
    store.load(strProduct, &strWarn);
    return store.snapshot();
}

// 20261012 ZJH Q7-T4 写某个品种盘上的 EWMA 状态（其余照盘上原样）
void writeOnDisk(quartz::test::AsmStepRig& rig, const QString& strProduct, const AsmEwmaState& st) {
    AsmVarsStore store(dataDir(rig));
    QString strWarn;
    store.load(strProduct, &strWarn);
    store.update([&st](AsmVarsData& d) { d.ewma = st; });
    QString strErr;
    REQUIRE_MESSAGE(store.save(&strErr), strErr.toStdString());
}

// 20261012 ZJH Q7-T4 工位改成两个品种「甲」「乙」，当前甲
void twoProducts(quartz::test::AsmStepRig& rig) {
    AssemblyDef d = rig.pRt->def();
    d.lstProducts = QStringList{QStringLiteral("甲"), QStringLiteral("乙")};
    d.nProduct = 0;
    rig.pRt->setDef(d);
    QString strErr;
    REQUIRE_MESSAGE(rig.pRt->selectProduct(0, &strErr), strErr.toStdString());
}

// 20261012 ZJH Q7-T4 最近一轮追踪里某个节点下名为 strStep 的子步（没有返回 false）
bool lastSub(quartz::test::AsmStepRig& rig, const QString& strNode, const QString& strStep, AsmTraceSub* pOut) {
    const QVector<AsmTraceEntry> vecTrace = rig.pRt->trace().snapshot();
    if (vecTrace.isEmpty()) return false;
    for (const AsmTraceNode& n : vecTrace.last().vecNodes) {
        if (n.strNode != strNode) continue;
        for (const AsmTraceSub& sub : n.vecSub) {
            if (sub.strStep == strStep) {
                *pOut = sub;
                return true;
            }
        }
    }
    return false;
}

}   // namespace

// 20261012 ZJH Q7-T4 手动清零（检查器「清零」）：整段归零、立即落盘、审计记「B 与件数 → 清零」；本来就是零的再清不记
TEST_CASE("Q7-T4 manual clear: the whole EWMA state goes to zero, is saved at once and audited; clearing nothing records nothing") {
    EwmaAuditCapture audit;
    quartz::test::AsmStepRig rig(1);
    const QString strProduct = rig.pRt->vars().product();   // 20261012 ZJH 缺省品种
    rig.pRt->vars().update([](AsmVarsData& d) { d.ewma = learnedState(Pose{0.012, -0.034, 0.056}, 7, QString()); });
    QString strErr;
    REQUIRE(rig.pRt->vars().save(&strErr));
    REQUIRE(asmEwmaLearned(onDisk(rig, strProduct).ewma));   // 20261012 ZJH 盘上有一份学过的
    // 20261012 ZJH Q7 评审 A-M4 / B-Q1：界面上看的不是这个品种（PLC 刚换了）——拒、不改
    CHECK_FALSE(rig.pRt->clearBias(QStringLiteral("别的品种"), &strErr));
    CHECK(strErr.contains(QStringLiteral("品种")));
    CHECK(asmEwmaLearned(rig.pRt->vars().snapshot().ewma));
    REQUIRE_MESSAGE(rig.pRt->clearBias(strProduct, &strErr), strErr.toStdString());
    const AsmEwmaState after = rig.pRt->vars().snapshot().ewma;
    CHECK_FALSE(asmEwmaLearned(after));
    CHECK(after.nResetKind == static_cast<int>(AsmEwmaReset::Manual));   // 20261012 ZJH Q7 评审 A-M7：留下归零说明
    CHECK(after.nResetMs > 0);
    CHECK_FALSE(asmEwmaLearned(onDisk(rig, strProduct).ewma));   // 20261012 ZJH 立即落盘
    CHECK(onDisk(rig, strProduct).ewma.nResetKind == static_cast<int>(AsmEwmaReset::Manual));
    const QString strKey = QStringLiteral("EWMA 偏置 装配1/") + strProduct;
    CHECK(audit.count(strKey) == 1);
    const QString strLine = audit.last(strKey);
    CHECK(strLine.contains(QStringLiteral("7 件")));
    CHECK(strLine.contains(QStringLiteral("0.0120")));
    CHECK(strLine.contains(QStringLiteral("清零")));
    // 20261012 ZJH 再清一次：本来就是零，不记
    REQUIRE(rig.pRt->clearBias(strProduct, &strErr));
    CHECK(audit.count(strKey) == 1);
}

// 20261013 ZJH Q9c 评审 B-M2：此刻的品种没学过、界面上带的是别的品种——照样拒（原来先看此刻那份没学过就回「清了」，没认品种：
// 检查器上膛之后 PLC 换了品种，第二下说「已清零」，上膛时那个品种的偏置原样留着）
TEST_CASE("Q9cR-B clearing another product's bias is refused even when the current product has nothing learned") {
    quartz::test::AsmStepRig rig(1);
    QString strErr;
    REQUIRE_FALSE(asmEwmaLearned(rig.pRt->vars().snapshot().ewma));
    CHECK_FALSE(rig.pRt->clearBias(QStringLiteral("别的品种"), &strErr));
    CHECK(strErr.contains(QStringLiteral("品种刚换了")));
    CHECK(rig.pRt->clearBias(rig.pRt->vars().product(), &strErr));   // 20261013 ZJH 同品种、没学过：没什么可清，算成
}

// 20261012 ZJH Q7-T4 按「标定」走一遍：当前品种的 B 归零，审计写「重新标定」，存标定节点下记「EWMA 偏置」子步；
// 标定节点记下了标定时刻。B 已是零时再标：不记审计、没有这个子步
TEST_CASE("Q7-T4 recalibration zeroes the current product's bias with an audit and a trace sub-step; nothing to zero records nothing") {
    EwmaAuditCapture audit;
    quartz::test::AsmStepRig rig(2);
    rig.pRt->vars().update([](AsmVarsData& d) { d.ewma = learnedState(Pose{0.02, 0.01, -0.03}, 4, QString()); });
    quartz::abi::ResultTable t;
    REQUIRE(rig.run(AsmAction::Calibrate, &t).bOk);
    CHECK_FALSE(asmEwmaLearned(rig.pRt->vars().snapshot().ewma));
    CHECK(rig.pRt->vars().snapshot().ewma.nResetKind == static_cast<int>(AsmEwmaReset::Recalibrated));
    CHECK_FALSE(rig.pRt->calibFingerprint().isEmpty());   // 20261012 ZJH 标定库里有标定
    const QString strKey = QStringLiteral("EWMA 偏置 装配1/");
    CHECK(audit.count(strKey) == 1);
    CHECK(audit.last(strKey).contains(QStringLiteral("重新标定")));
    CHECK(audit.last(strKey).contains(QStringLiteral("系统（重新标定）")));   // 20261012 ZJH Q7 评审 B-Q2：记在系统头上
    CHECK(audit.last(strKey).contains(QStringLiteral("4 件")));
    AsmTraceSub sub;
    REQUIRE(lastSub(rig, trunk::kCalibSave, QStringLiteral("EWMA 偏置"), &sub));
    CHECK(sub.bOk);
    CHECK(sub.strNote.contains(QStringLiteral("4")));
    // 20261012 ZJH B 已是零：再标一次不记、没有子步
    REQUIRE(rig.run(AsmAction::Calibrate).bOk);
    CHECK(audit.count(strKey) == 1);
    CHECK_FALSE(lastSub(rig, trunk::kCalibSave, QStringLiteral("EWMA 偏置"), &sub));
}

// 20261012 ZJH Q7-T4（裁定 Q7-R6）切品种读进来的 B：在旧标定（4000）或「更新」的标定（6000：标定换回了旧的 / 时钟回拨）下学的都归零——
// 审计、立即落盘；在现在这份（5000）下学的留着；只记了最近一次 E（B 还是零）的不动、不记审计
TEST_CASE("Q7-T4 a product read in with a bias learned under another calibration is zeroed; one learned under the current calibration is kept") {
    EwmaAuditCapture audit;
    quartz::test::AsmStepRig rig(1);
    twoProducts(rig);
    stampCalib(rig, 5000);   // 20261012 ZJH 现在这份标定
    QString strErr;
    // ---- 乙：4000 那份标定下学的 ----
    const QString strNow = rig.pRt->calibFingerprint();   // 20261012 ZJH Q7 评审 A-I3：现在这份标定的指纹
    writeOnDisk(rig, QStringLiteral("乙"), learnedState(Pose{0.03, 0.0, 0.0}, 3, QStringLiteral("old-calib")));
    REQUIRE(rig.pRt->selectProduct(1, &strErr));
    CHECK_FALSE(asmEwmaLearned(rig.pRt->vars().snapshot().ewma));
    CHECK(rig.pRt->vars().snapshot().ewma.nResetKind == static_cast<int>(AsmEwmaReset::CalibChanged));
    CHECK_FALSE(asmEwmaLearned(onDisk(rig, QStringLiteral("乙")).ewma));   // 20261012 ZJH 立即落盘
    CHECK(audit.count(QStringLiteral("EWMA 偏置 装配1/乙")) == 1);
    CHECK(audit.last(QStringLiteral("EWMA 偏置 装配1/乙")).contains(QStringLiteral("标定已换")));
    // ---- 甲：就是 5000 那份标定下学的，留着 ----
    writeOnDisk(rig, QStringLiteral("甲"), learnedState(Pose{0.01, 0.02, 0.0}, 5, strNow));
    REQUIRE(rig.pRt->selectProduct(0, &strErr));
    CHECK(rig.pRt->vars().snapshot().ewma.nUpdates == 5);
    CHECK(rig.pRt->vars().snapshot().ewma.poseBias.dX == 0.01);
    CHECK(audit.count(QStringLiteral("EWMA 偏置 装配1/甲")) == 0);
    // ---- 乙：6000（比现在这份还新）下学的——不是同一份，也归零 ----
    writeOnDisk(rig, QStringLiteral("乙"), learnedState(Pose{0.03, 0.0, 0.0}, 3, QStringLiteral("newer-calib")));
    REQUIRE(rig.pRt->selectProduct(1, &strErr));
    CHECK_FALSE(asmEwmaLearned(rig.pRt->vars().snapshot().ewma));
    CHECK(audit.count(QStringLiteral("EWMA 偏置 装配1/乙")) == 2);
    // ---- 甲：只记了最近一次 E（B 还是零）——不动、不记 ----
    AsmEwmaState onlyLast;
    onlyLast.bHasLast = true;
    onlyLast.poseLastE = Pose{0.4, 0.0, 0.0};
    writeOnDisk(rig, QStringLiteral("甲"), onlyLast);
    REQUIRE(rig.pRt->selectProduct(0, &strErr));
    CHECK(rig.pRt->vars().snapshot().ewma.bHasLast);
    CHECK(audit.count(QStringLiteral("EWMA 偏置 装配1/甲")) == 0);
}

// 20261012 ZJH Q7-T4 开机读当前品种也判：B 不是在盘上这份标定下学的 → 归零、告警里说、立即落盘
TEST_CASE("Q7-T4 opening the station zeroes a stale bias of the current product and says so in the warnings") {
    quartz::test::AsmStepRig rig(1);
    stampCalib(rig, 5000);
    QString strErr;
    REQUIRE_MESSAGE(rig.pRt->calib().save(&strErr), strErr.toStdString());   // 20261012 ZJH 标定落盘（新开的运行时从盘上读）
    const QString strProduct = rig.pRt->vars().product();
    writeOnDisk(rig, strProduct, learnedState(Pose{0.03, 0.0, 0.0}, 3, QStringLiteral("old-calib")));
    AsmRuntime rt(QStringLiteral("装配1"), rig.def, dataDir(rig));
    QStringList lstWarn;
    rt.open(&lstWarn);
    CHECK_FALSE(asmEwmaLearned(rt.vars().snapshot().ewma));
    CHECK(lstWarn.join(QStringLiteral("\n")).contains(QStringLiteral("EWMA")));
    CHECK_FALSE(asmEwmaLearned(onDisk(rig, strProduct).ewma));   // 20261012 ZJH 立即落盘
    // 20261012 ZJH 盘上这份就是现在这份标定下学的：开机不动、不告警
    writeOnDisk(rig, strProduct, learnedState(Pose{0.03, 0.0, 0.0}, 3, rig.pRt->calibFingerprint()));
    AsmRuntime rt2(QStringLiteral("装配1"), rig.def, dataDir(rig));
    QStringList lstWarn2;
    rt2.open(&lstWarn2);
    CHECK(rt2.vars().snapshot().ewma.nUpdates == 3);
    CHECK_FALSE(lstWarn2.join(QStringLiteral("\n")).contains(QStringLiteral("EWMA")));
    // 20261012 ZJH 标定文件没了（还没标 / 读坏了）：先不判，B 留着、不告警（修好换回来还能接着用）
    writeOnDisk(rig, strProduct, learnedState(Pose{0.03, 0.0, 0.0}, 3, QStringLiteral("old-calib")));
    REQUIRE(QFile::remove(dataDir(rig) + QStringLiteral("/calib.json")));
    AsmRuntime rt3(QStringLiteral("装配1"), rig.def, dataDir(rig));
    QStringList lstWarn3;
    rt3.open(&lstWarn3);
    CHECK(rt3.calibFingerprint().isEmpty());
    CHECK(rt3.vars().snapshot().ewma.nUpdates == 3);
    CHECK_FALSE(lstWarn3.join(QStringLiteral("\n")).contains(QStringLiteral("EWMA")));
}

// 20261012 ZJH Q7-T4 B 按工位 × 品种存：换品种换 B，换回来原样；计算加的是当前品种的 B（补偿工步的输出 biasX）
TEST_CASE("Q7-T4 each product keeps its own bias: switching swaps B and the compute step adds the current product's B") {
    quartz::test::AsmStepRig rig(2);
    twoProducts(rig);
    rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaOn"), true);
    const Pose b1{0.02, -0.01, 0.05};    // 20261012 ZJH 甲的 B
    const Pose b2{-0.03, 0.04, -0.02};   // 20261012 ZJH 乙的 B
    const QString strKey = rig.pRt->calibFingerprint();   // 20261012 ZJH 两份 B 都是在现在这份标定下学的（切回来不作废）
    rig.pRt->vars().update([&b1, &strKey](AsmVarsData& d) { d.ewma = learnedState(b1, 6, strKey); });
    QString strErr;
    REQUIRE(rig.pRt->selectProduct(1, &strErr));
    CHECK(rig.pRt->vars().snapshot().ewma.isEmpty());   // 20261012 ZJH 乙还没学过
    rig.pRt->vars().update([&b2, &strKey](AsmVarsData& d) { d.ewma = learnedState(b2, 2, strKey); });
    REQUIRE(rig.pRt->selectProduct(0, &strErr));
    CHECK(rig.pRt->vars().snapshot().ewma.poseBias.dX == b1.dX);
    CHECK(rig.pRt->vars().snapshot().ewma.nUpdates == 6);
    // 20261012 ZJH 计算加的是甲的 B
    rig.run(AsmAction::Target);
    rig.run(AsmAction::Object);
    quartz::abi::ResultTable t;
    rig.run(AsmAction::Compute, &t);
    REQUIRE_FALSE(t.scalar(quartz::abi::ResultTable::keyOf(trunk::kCompensate, QStringLiteral("biasX"))).isEmpty());
    CHECK(t.scalar(quartz::abi::ResultTable::keyOf(trunk::kCompensate, QStringLiteral("biasX"))).value(0).toDouble() == b1.dX);
    CHECK(t.scalar(quartz::abi::ResultTable::keyOf(trunk::kCompensate, QStringLiteral("biasD"))).value(0).toDouble() == b1.dDeg);
    REQUIRE(rig.pRt->selectProduct(1, &strErr));
    CHECK(rig.pRt->vars().snapshot().ewma.poseBias.dY == b2.dY);
    CHECK(rig.pRt->vars().snapshot().ewma.nUpdates == 2);
}

// 20261012 ZJH Q7-T4「学过」的判据：件数大于零或 B 不是零（手改过文件、件数丢了也算）；全零、只记了最近一次 E 的都不算
TEST_CASE("Q7-T4 learned means a positive count or a non-zero B; only a last E recorded is not learned") {
    AsmEwmaState st;
    CHECK_FALSE(asmEwmaLearned(st));
    st.bHasLast = true;
    st.poseLastE = Pose{0.3, 0.0, 0.0};
    st.nUpdatedMs = 1760000000000;
    CHECK_FALSE(asmEwmaLearned(st));   // 20261012 ZJH 只记了最近一次 E：B 还是零
    AsmEwmaState n;
    n.nUpdates = 1;
    CHECK(asmEwmaLearned(n));
    for (int nAxis = 0; nAxis < 3; ++nAxis) {
        INFO("axis " << nAxis);
        AsmEwmaState b;   // 20261012 ZJH 件数为零、B 某一轴不是零
        if (nAxis == 0) b.poseBias.dX = 1e-6;
        if (nAxis == 1) b.poseBias.dY = -1e-6;
        if (nAxis == 2) b.poseBias.dDeg = 1e-6;
        CHECK(asmEwmaLearned(b));
    }
}

// 20261012 ZJH Q7-T3 复检「EWMA 偏置」子步的备注：E 与 B 的前 → 后（看追踪就知道这一件把 B 从哪拉到了哪）。
// B = (0.03, −0.02, 0.01°)、没有贴后偏移：E ≈ −B，B → 0.8B
TEST_CASE("Q7-T3 the recheck sub-step note shows B before -> after") {
    quartz::test::AsmStepRig rig(2);
    rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaOn"), true);
    rig.run(AsmAction::Target);
    rig.pRt->vars().update([](AsmVarsData& d) { d.ewma.poseBias = Pose{0.03, -0.02, 0.01}; });
    onePart(rig, quartz::align::Axis3{});
    AsmTraceSub sub;
    REQUIRE(lastSub(rig, trunk::kRecheck, QStringLiteral("EWMA 偏置"), &sub));
    INFO(sub.strNote.toStdString());
    CHECK(sub.bOk);
    CHECK(sub.strNote.contains(QStringLiteral("(0.0300, -0.0200, 0.0100°) → (0.0240, -0.0160, 0.0080°)")));
}

namespace {

// 20261012 ZJH Q7 评审：一件「全流程」——平台回零位 → 全流程（拍目标、闭环对位到「理想 − B」、全流程里的复检）；交回结果表
quartz::abi::ResultTable fullPart(quartz::test::AsmStepRig& rig) {
    rig.pStage->setAxis(quartz::align::Axis3{});
    quartz::abi::ResultTable t;
    rig.run(AsmAction::Full, &t);
    return t;
}

// 20261012 ZJH Q7 评审：贴合（平台从停点再多偏 δ）→ 单独的「复检」
quartz::abi::ResultTable placeAndRecheck(quartz::test::AsmStepRig& rig, const quartz::align::Axis3& delta) {
    const quartz::align::Axis3 a = rig.pStage->axis();   // 20261012 ZJH 闭环停点 / 计算的目标轴位
    rig.pStage->setAxis(quartz::align::Axis3{a.dX + delta.dX, a.dY + delta.dY, a.dD + delta.dD});
    quartz::abi::ResultTable t;
    rig.run(AsmAction::Recheck, &t);
    return t;
}

// 20261012 ZJH Q7 评审：最近一轮复检下的「EWMA 偏置」子步备注（没有 = 空）
QString recheckNote(quartz::test::AsmStepRig& rig) {
    AsmTraceSub sub;
    return lastSub(rig, trunk::kRecheck, QStringLiteral("EWMA 偏置"), &sub) ? sub.strNote : QString();
}

}   // namespace

// 20261012 ZJH Q7 评审 A-I1 / A-T1：全流程里闭环瞄准「理想 − B」（复检量到 E ≈ −B）、那一拍在贴合之前不进滤波、令牌留给贴合之后的单独复检
TEST_CASE("Q7R-A1 the full flow aims at ideal - B; its recheck is before placement and does not feed, the aim waits for the standalone recheck") {
    quartz::test::AsmStepRig rig(2);
    rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaOn"), true);
    const Pose b{0.03, -0.02, 0.01};
    rig.pRt->vars().update([&b](AsmVarsData& d) { d.ewma.poseBias = b; d.ewma.nUpdates = 3; });
    const quartz::abi::ResultTable t = fullPart(rig);
    REQUIRE(t.scalar(QStringLiteral("闭环对位.converged")).value(0).toBool());
    CHECK_FALSE(t.scalar(QStringLiteral("复检.ewma")).value(0).toBool());
    CHECK(recheckNote(rig).contains(QStringLiteral("贴合之前")));
    const AsmEwmaState st = rig.pRt->vars().snapshot().ewma;
    CHECK(st.nUpdates == 3);                       // 20261012 ZJH 没进
    REQUIRE(st.bHasLast);
    CHECK(std::fabs(st.poseLastE.dX + b.dX) < 1e-6);   // 20261012 ZJH 闭环停在「理想 − B」：E ≈ −B（闭环里确实扣了 B）
    CHECK(std::fabs(st.poseLastE.dY + b.dY) < 1e-6);
    CHECK(std::fabs(st.poseLastE.dDeg + b.dDeg) < 1e-6);
    CHECK(st.bAimValid);                           // 20261012 ZJH 令牌留着
    CHECK(st.poseAimBias.dX == b.dX);
    // 20261012 ZJH 贴合之后单独复检：进、用掉令牌
    const quartz::abi::ResultTable t2 = placeAndRecheck(rig, quartz::align::Axis3{});
    CHECK(t2.scalar(QStringLiteral("复检.ewma")).value(0).toBool());
    CHECK(rig.pRt->vars().snapshot().ewma.nUpdates == 4);
    CHECK_FALSE(rig.pRt->vars().snapshot().ewma.bAimValid);
}

// 20261012 ZJH Q7 评审 A-I1 验收：每件「全流程 → 贴合（多偏 δ）→ 单独复检」30 件——B 收敛到 d（不是全流程的复检也进时的 d / 2）
TEST_CASE("Q7R-A1 thirty parts of full flow, placement offset and standalone recheck converge to d, not d/2") {
    quartz::test::AsmStepRig rig(2);
    rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaOn"), true);
    const quartz::align::Axis3 delta{0.02, -0.015, 0.008};   // 20261012 ZJH 贴后偏移
    Pose e0;     // 20261012 ZJH 第一件（B = 0）单独复检的 E：就是 d
    Pose eLast;  // 20261012 ZJH 最后一件
    for (int k = 0; k < 30; ++k) {
        INFO("part " << k);
        const quartz::abi::ResultTable tFull = fullPart(rig);
        REQUIRE(tFull.scalar(QStringLiteral("闭环对位.converged")).value(0).toBool());
        REQUIRE_FALSE(tFull.scalar(QStringLiteral("复检.ewma")).value(0).toBool());
        const quartz::abi::ResultTable t = placeAndRecheck(rig, delta);
        REQUIRE(t.scalar(QStringLiteral("复检.ewma")).value(0).toBool());
        if (k == 0) e0 = rig.pRt->vars().snapshot().ewma.poseLastE;
        eLast = rig.pRt->vars().snapshot().ewma.poseLastE;
    }
    const AsmEwmaState st = rig.pRt->vars().snapshot().ewma;
    const double dE0 = std::hypot(e0.dX, e0.dY);
    REQUIRE(dE0 > 0.01);
    CHECK(st.nUpdates == 30);   // 20261012 ZJH 每件只进一次
    CHECK(std::fabs(st.poseBias.dX - e0.dX) < 0.01 * dE0);
    CHECK(std::fabs(st.poseBias.dY - e0.dY) < 0.01 * dE0);
    CHECK(std::fabs(st.poseBias.dDeg - e0.dDeg) < 0.01 * std::fabs(e0.dDeg) + 1e-6);
    CHECK(std::hypot(eLast.dX, eLast.dY) < 0.01 * dE0);
}

// 20261012 ZJH Q7 评审 A-I1 / A-Q1：一次瞄准只给一次复检——同一件再复检、没瞄准就复检、瞄准之后清零了，都不进
TEST_CASE("Q7R-A1 one aim feeds one recheck: a repeated recheck, a recheck without an aim and a recheck after clearing do not feed") {
    quartz::test::AsmStepRig rig(2);
    rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaOn"), true);
    rig.run(AsmAction::Target);
    // 20261012 ZJH 没瞄准就复检
    rig.run(AsmAction::Object);
    quartz::abi::ResultTable t0;
    rig.run(AsmAction::Recheck, &t0);
    CHECK_FALSE(t0.scalar(QStringLiteral("复检.ewma")).value(0).toBool());
    CHECK(recheckNote(rig).contains(QStringLiteral("没有对应的对位")));
    // 20261012 ZJH 一次瞄准 → 复检进；同一件再复检不进
    CHECK(onePart(rig, quartz::align::Axis3{0.01, 0.0, 0.0}).scalar(QStringLiteral("复检.ewma")).value(0).toBool());
    quartz::abi::ResultTable t2;
    rig.run(AsmAction::Recheck, &t2);
    CHECK_FALSE(t2.scalar(QStringLiteral("复检.ewma")).value(0).toBool());
    CHECK(recheckNote(rig).contains(QStringLiteral("没有对应的对位")));
    CHECK(rig.pRt->vars().snapshot().ewma.nUpdates == 1);
    // 20261012 ZJH 瞄准之后清零：令牌跟着没了
    rig.pStage->setAxis(quartz::align::Axis3{});
    rig.run(AsmAction::Object);
    rig.run(AsmAction::Compute);
    REQUIRE(rig.pRt->vars().snapshot().ewma.bAimValid);
    QString strErr;
    REQUIRE_MESSAGE(rig.pRt->clearBias(rig.pRt->vars().product(), &strErr), strErr.toStdString());
    CHECK_FALSE(rig.pRt->vars().snapshot().ewma.bAimValid);
    quartz::abi::ResultTable t3;
    rig.run(AsmAction::Recheck, &t3);
    CHECK_FALSE(t3.scalar(QStringLiteral("复检.ewma")).value(0).toBool());
    CHECK(rig.pRt->vars().snapshot().ewma.nUpdates == 0);
}

// 20261012 ZJH Q7 评审 A-I1：「计算」判超限（不下发）不记令牌——之后的复检不进
TEST_CASE("Q7R-A1 an overrun compute leaves no aim, so the following recheck does not feed") {
    quartz::test::AsmStepRig rig(2);
    rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaOn"), true);
    // 20261012 ZJH 先成功瞄准一次：有令牌（下一次计算开跑时要把它作废）
    rig.run(AsmAction::Target);
    rig.run(AsmAction::Object);
    rig.run(AsmAction::Compute);
    REQUIRE(rig.pRt->vars().snapshot().ewma.bAimValid);
    AssemblyDef d = rig.pRt->def();
    d.limits.dMaxX = 0.01;    // 20261012 ZJH 超限极小：对象偏 0.3 mm 必超
    d.limits.dMinX = -0.01;
    d.limits.dMaxY = 0.01;
    d.limits.dMinY = -0.01;
    rig.pRt->setDef(d);
    rig.run(AsmAction::Target);
    rig.run(AsmAction::Object);
    quartz::abi::ResultTable t;
    rig.run(AsmAction::Compute, &t);
    REQUIRE(t.scalar(QStringLiteral("超限与精度判定.overrun")).value(0).toBool());
    CHECK_FALSE(rig.pRt->vars().snapshot().ewma.bAimValid);
    quartz::abi::ResultTable t2;
    rig.run(AsmAction::Recheck, &t2);
    CHECK_FALSE(t2.scalar(QStringLiteral("复检.ewma")).value(0).toBool());
}

// 20261012 ZJH Q7 评审 A-I1：开了「全流程的复检也学」——全流程里的复检进、用掉令牌，之后的单独复检不再进
TEST_CASE("Q7R-A1 with full-flow recheck learning on, the full-flow recheck feeds and uses up the aim") {
    quartz::test::AsmStepRig rig(2);
    rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaOn"), true);
    rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaFullRecheck"), true);
    const quartz::abi::ResultTable t = fullPart(rig);
    CHECK(t.scalar(QStringLiteral("复检.ewma")).value(0).toBool());
    CHECK(rig.pRt->vars().snapshot().ewma.nUpdates == 1);
    const quartz::abi::ResultTable t2 = placeAndRecheck(rig, quartz::align::Axis3{});
    CHECK_FALSE(t2.scalar(QStringLiteral("复检.ewma")).value(0).toBool());
    CHECK(rig.pRt->vars().snapshot().ewma.nUpdates == 1);
}

// 20261012 ZJH Q7 评审 A-I2：施加时截到当前总量限幅（改小当场生效）；设置不合法不加（与更新「当没开」同口径）
TEST_CASE("Q7R-A2 the applied bias is clamped to the current total limit and not applied with invalid settings") {
    quartz::test::AsmStepRig rig(2);
    rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaOn"), true);
    rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaMaxMm"), 0.5);
    rig.pRt->vars().update([](AsmVarsData& d) { d.ewma.poseBias = Pose{0.3, -0.3, 0.0}; d.ewma.nUpdates = 9; });
    rig.run(AsmAction::Target);
    rig.run(AsmAction::Object);
    const QString strBiasX = quartz::abi::ResultTable::keyOf(trunk::kCompensate, QStringLiteral("biasX"));
    const QString strBiasY = quartz::abi::ResultTable::keyOf(trunk::kCompensate, QStringLiteral("biasY"));
    quartz::abi::ResultTable t;
    rig.run(AsmAction::Compute, &t);
    CHECK(t.scalar(strBiasX).value(0).toDouble() == 0.3);   // 20261012 ZJH 限幅 0.5：原样扣
    rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaMaxMm"), 0.05);   // 20261012 ZJH 改小
    quartz::abi::ResultTable t2;
    rig.run(AsmAction::Compute, &t2);
    CHECK(t2.scalar(strBiasX).value(0).toDouble() == 0.05);    // 20261012 ZJH 当场截到 0.05
    CHECK(t2.scalar(strBiasY).value(0).toDouble() == -0.05);
    CHECK(rig.pRt->vars().snapshot().ewma.poseAimBias.dX == 0.05);   // 20261012 ZJH 令牌记的是实际扣的
    // 20261012 ZJH 按 A 摆好（没有贴后偏移）复检：E ≈ −0.05，B ← 0.05 + 0.2·(−0.05) = 0.04（从存着的 0.3 起学会截回 0.05）
    rig.pStage->setAxis(rig.pRt->vars().snapshot().axisOutput);
    quartz::abi::ResultTable tr;
    rig.run(AsmAction::Recheck, &tr);
    REQUIRE(tr.scalar(QStringLiteral("复检.ewma")).value(0).toBool());
    CHECK(rig.pRt->vars().snapshot().ewma.poseBias.dX == doctest::Approx(0.04).epsilon(1e-6));
    rig.run(AsmAction::Object);   // 20261012 ZJH 下面再算要新拍对象
    rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaLambda"), 0.0);   // 20261012 ZJH 设置不合法
    quartz::abi::ResultTable t3;
    rig.run(AsmAction::Compute, &t3);
    CHECK(t3.scalar(strBiasX).value(0).toDouble() == 0.0);     // 20261012 ZJH 不加
}

// 20261012 ZJH Q7 评审 A-T1：UVW 物理平台——B 加在逻辑 XYD 的目标上、运动输出层再换实轴：全流程闭环停在「理想 − B」
TEST_CASE("Q7R-A2 on a UVW stage the bias is applied on the logical XYD target") {
    quartz::align::StageParam stage;
    stage.eKind = quartz::align::StageKind::Uvw;
    stage.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y);
    quartz::test::AsmStepRig rig(2, 0.3, -0.2, 0.8, true, stage);
    rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaOn"), true);
    const Pose b{0.03, -0.02, 0.01};
    rig.pRt->vars().update([&b](AsmVarsData& d) { d.ewma.poseBias = b; d.ewma.nUpdates = 2; });
    quartz::abi::ResultTable t;
    rig.run(AsmAction::Full, &t);
    REQUIRE(t.scalar(QStringLiteral("闭环对位.converged")).value(0).toBool());
    const AsmEwmaState st = rig.pRt->vars().snapshot().ewma;
    REQUIRE(st.bHasLast);
    CHECK(std::fabs(st.poseLastE.dX + b.dX) < 1e-4);   // 20261012 ZJH 物理平台正逆解有数值误差：留 0.1 µm
    CHECK(std::fabs(st.poseLastE.dY + b.dY) < 1e-4);
    CHECK(std::fabs(st.poseLastE.dDeg + b.dDeg) < 1e-4);
}

// 20261012 ZJH Q7 评审 A-I3：标定指纹——同一份标定读回来不变；局部换了一台（时刻一样、数值不同）、拍照位置增删都变；读入时 B 跟着作废
TEST_CASE("Q7R-A3 the calibration fingerprint changes with a partial calibration swap and with the position set, not with a reload") {
    quartz::test::AsmStepRig rig(2);
    twoProducts(rig);
    stampCalib(rig, 5000);
    const QString strK0 = rig.pRt->calibFingerprint();
    REQUIRE_FALSE(strK0.isEmpty());
    // 20261012 ZJH 同一份标定落盘再读：指纹不变
    QString strErr;
    REQUIRE(rig.pRt->calib().save(&strErr));
    REQUIRE(rig.pRt->calib().load(&strErr));
    CHECK(rig.pRt->calibFingerprint() == strK0);
    // 20261012 ZJH 局部换一台：相机2 的对象标定数值变了、时刻还是 5000（最新时刻没变）——指纹变
    {
        quartz::align::CalibInfo info;
        REQUIRE(rig.pRt->calib().calibFor(QStringLiteral("相机2"), AsmRole::Object, &info));
        info.vBenchPlatform.dX += 0.001;
        AsmCalibExtra ex;
        ex.nTsMs = 5000;
        rig.pRt->calib().setCalibFor(QStringLiteral("相机2"), AsmRole::Object, info, ex);
    }
    const QString strK1 = rig.pRt->calibFingerprint();
    CHECK(strK1 != strK0);
    // 20261012 ZJH 乙的 B 是在 K0 下学的：切过去作废
    writeOnDisk(rig, QStringLiteral("乙"), learnedState(Pose{0.03, 0.0, 0.0}, 3, strK0));
    REQUIRE(rig.pRt->selectProduct(1, &strErr));
    CHECK_FALSE(asmEwmaLearned(rig.pRt->vars().snapshot().ewma));
    // 20261012 ZJH 拍照位置删掉第 2 点：指纹变
    AssemblyDef d = rig.pRt->def();
    QVector<AsmPosition> vecKeep;
    for (const AsmPosition& p : d.vecPositions) {
        if (p.nPoint == 1) vecKeep.push_back(p);
    }
    d.vecPositions = vecKeep;
    rig.pRt->setDef(d);
    CHECK(rig.pRt->calibFingerprint() != strK1);
}

// 20261012 ZJH Q7 评审 A-T5：补偿节点的 λ 与合理范围真的进了复检的更新
TEST_CASE("Q7R-A5 lambda and the plausible range from the node params drive the recheck update") {
    quartz::test::AsmStepRig rig(2);
    rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaOn"), true);
    rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaLambda"), 0.5);
    rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaRangeMm"), 0.01);
    rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaRangeDeg"), 0.01);
    rig.run(AsmAction::Target);
    // 20261012 ZJH 第一件偏得小：进，B = 0.5·E
    REQUIRE(onePart(rig, quartz::align::Axis3{0.004, 0.0, 0.0}).scalar(QStringLiteral("复检.ewma")).value(0).toBool());
    const AsmEwmaState st = rig.pRt->vars().snapshot().ewma;
    // 20261012 ZJH 绝对容差（Approx 的 scale(0) 在两边都是 0 时容差也是 0，0 与 −0 判不等）
    CHECK(std::fabs(st.poseBias.dX - 0.5 * st.poseLastE.dX) < 1e-15);
    CHECK(std::fabs(st.poseBias.dY - 0.5 * st.poseLastE.dY) < 1e-15);
    CHECK(std::fabs(st.poseLastE.dX) > 1e-4);   // 20261012 ZJH 偏差确实不是零（λ 读错了照得出）
    // 20261012 ZJH 第二件偏得大：超合理范围、不进，说原因
    CHECK_FALSE(onePart(rig, quartz::align::Axis3{0.03, 0.0, 0.0}).scalar(QStringLiteral("复检.ewma")).value(0).toBool());
    CHECK(recheckNote(rig).contains(QStringLiteral("合理范围")));
    CHECK(rig.pRt->vars().snapshot().ewma.nUpdates == 1);
}

// 20261012 ZJH Q7 评审 A-M1：关着时复检输出的 B 是零（不扣）——哪怕引擎变量里还存着学过的 B
TEST_CASE("Q7R-M1 with EWMA off the recheck reports a zero bias even when a learned B is stored") {
    quartz::test::AsmStepRig rig(2);
    rig.pRt->vars().update([](AsmVarsData& d) { d.ewma.poseBias = Pose{0.03, 0.0, 0.0}; d.ewma.nUpdates = 5; });
    rig.run(AsmAction::Target);
    const quartz::abi::ResultTable t = onePart(rig, quartz::align::Axis3{});
    CHECK(t.scalar(QStringLiteral("复检.biasX")).value(0).toDouble() == 0.0);
    CHECK(t.scalar(quartz::abi::ResultTable::keyOf(trunk::kCompensate, QStringLiteral("biasX"))).isEmpty());   // 20261012 ZJH 计算段没跑在这一轮
    CHECK(rig.pRt->vars().snapshot().ewma.poseBias.dX == 0.03);   // 20261012 ZJH 存着的 B 不动
}

// 20261012 ZJH Q7 评审 A-M2：只记了最近一次 E（没学过）时重新标定——不归零、不记审计、没有子步，只作废令牌
TEST_CASE("Q7R-M2 recalibration with nothing learned writes no audit and no sub-step and only drops the aim") {
    EwmaAuditCapture audit;
    quartz::test::AsmStepRig rig(2);
    rig.pRt->vars().update([](AsmVarsData& d) {
        d.ewma.bHasLast = true;
        d.ewma.poseLastE = Pose{0.4, 0.0, 0.0};
        d.ewma.bAimValid = true;
    });
    REQUIRE(rig.run(AsmAction::Calibrate).bOk);
    const AsmEwmaState st = rig.pRt->vars().snapshot().ewma;
    CHECK(st.bHasLast);                 // 20261012 ZJH 最近一次 E 留着
    CHECK_FALSE(st.bAimValid);          // 20261012 ZJH 令牌作废
    CHECK(st.nResetKind == 0);          // 20261012 ZJH 没归零
    CHECK(audit.count(QStringLiteral("EWMA 偏置 装配1/")) == 0);
    AsmTraceSub sub;
    CHECK_FALSE(lastSub(rig, trunk::kCalibSave, QStringLiteral("EWMA 偏置"), &sub));
}

// 20261012 ZJH Q7 评审 A-T3：读入判失效时落盘失败——内存已归零、日志说落盘失败；能写之后一轮收尾补落
TEST_CASE("Q7R-T3 a stale bias dropped on product switch is saved at the next cycle end when the immediate save fails") {
    EwmaAuditCapture audit;
    quartz::test::AsmStepRig rig(1);
    twoProducts(rig);
    stampCalib(rig, 5000);
    writeOnDisk(rig, QStringLiteral("乙"), learnedState(Pose{0.03, 0.0, 0.0}, 3, QStringLiteral("old-calib")));
    AsmVarsStore probe(dataDir(rig));
    QString strWarn;
    probe.load(QStringLiteral("乙"), &strWarn);
    const QString strFile = probe.filePath();   // 20261012 ZJH 乙的文件
    REQUIRE(QFile::exists(strFile));
    REQUIRE(QFile::setPermissions(strFile, QFileDevice::ReadOwner | QFileDevice::ReadUser));   // 20261012 ZJH 只读：落盘失败
    QString strErr;
    REQUIRE(rig.pRt->selectProduct(1, &strErr));
    CHECK_FALSE(asmEwmaLearned(rig.pRt->vars().snapshot().ewma));    // 20261012 ZJH 内存已归零
    CHECK(asmEwmaLearned(onDisk(rig, QStringLiteral("乙")).ewma));   // 20261012 ZJH 盘上还是旧的
    REQUIRE(quartz::foundation::Logger::instance().flush());
    bool bLogged = false;   // 20261012 ZJH 日志说了落盘失败
    for (const QString& l : audit.pMem->snapshot()) {
        if (l.contains(QStringLiteral("EWMA 偏置归零后落盘失败"))) bLogged = true;
    }
    CHECK(bLogged);
    REQUIRE(QFile::setPermissions(strFile, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadUser | QFileDevice::WriteUser));
    rig.run(AsmAction::Target);   // 20261012 ZJH 跑一轮：收尾时补落
    CHECK_FALSE(asmEwmaLearned(onDisk(rig, QStringLiteral("乙")).ewma));
}

// 20261012 ZJH Q7 评审 A-T4：存标定时落盘失败——动作判失败，但内存里标定已换上，B 照样归零、记审计
TEST_CASE("Q7R-T4 recalibration zeroes the bias even when the calibration file cannot be saved") {
    EwmaAuditCapture audit;
    quartz::test::AsmStepRig rig(2);
    rig.pRt->vars().update([](AsmVarsData& d) { d.ewma.poseBias = Pose{0.02, 0.0, 0.0}; d.ewma.nUpdates = 4; });
    QString strErr;
    REQUIRE(rig.pRt->calib().save(&strErr));   // 20261012 ZJH 先有一份标定文件
    const QString strCalib = dataDir(rig) + QStringLiteral("/calib.json");
    REQUIRE(QFile::setPermissions(strCalib, QFileDevice::ReadOwner | QFileDevice::ReadUser));
    quartz::abi::ResultTable t;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate, &t);
    REQUIRE(QFile::setPermissions(strCalib, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadUser | QFileDevice::WriteUser));
    CHECK_FALSE(t.scalar(quartz::abi::ResultTable::keyOf(trunk::kCalibSave, QStringLiteral("ok"))).value(0).toBool());
    CHECK_FALSE(asmEwmaLearned(rig.pRt->vars().snapshot().ewma));
    CHECK(audit.count(QStringLiteral("EWMA 偏置 装配1/")) == 1);
    (void)rep;
}


// 20261012 ZJH Q7 评审 B-T3：「不扣 B」的十字的定义——还没学（B = 0）时复检对外的残差，就是把这一件的 E 当 B 换成残差口径（asmEwmaBiasAsResidual）
TEST_CASE("Q7R-B the residual-scale bias equals what the recheck reports without any bias") {
    quartz::test::AsmStepRig rig(2);
    rig.pRt->setNodeParam(trunk::kCompensate, QStringLiteral("ewmaOn"), true);
    rig.run(AsmAction::Target);
    const quartz::abi::ResultTable t = onePart(rig, quartz::align::Axis3{0.02, -0.015, 0.008});
    const AsmEwmaState st = rig.pRt->vars().snapshot().ewma;
    REQUIRE(st.bHasLast);
    const Pose asRes = asmEwmaBiasAsResidual(st.poseLastE, rig.pRt->def().platform);
    CHECK(t.scalar(QStringLiteral("复检.dX")).value(0).toDouble() == asRes.dX);
    CHECK(t.scalar(QStringLiteral("复检.dY")).value(0).toDouble() == asRes.dY);
    CHECK(t.scalar(QStringLiteral("复检.dD")).value(0).toDouble() == asRes.dDeg);
}
