// 20261012 ZJH Q7-T1 贴后复检闭环——EWMA 偏置的滤波核心与引擎变量（设计 docs/superpowers/specs/2026-10-12-quartz-q7-recheck-ewma-design.md）。
// 压舱：增量写法 B_k = B_{k−1} + λ·E_k 配「剔掉 B 的复检残差」E_k = d − B_{k−1} 收敛到 d；原稿的 (1−λ)B + λE 同样的 E 只到 d / 2（验收：d 收敛到 d，不是 d/2）
#include <doctest/doctest.h>
#include "AlignOutput.h"
#include "AsmEwma.h"
#include "AsmVars.h"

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
