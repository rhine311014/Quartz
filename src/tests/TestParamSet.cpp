// 20260902 ZJH 参数校验是热更新的闸门：钳制、缺省、奇数、枚举拒绝、JSON 往返
#include <doctest/doctest.h>
#include "ParamSet.h"

using namespace quartz::abi;

static QVector<ParamSpec> makeSpecs() {
    ParamSpec a; a.strKey = "threshold"; a.strLabel = "阈值"; a.tier = ParamTier::Field;  a.strGroup = "边缘"; a.type = ParamType::Int;    a.varDefault = 30;     a.varMin = 1;   a.varMax = 255;
    ParamSpec b; b.strKey = "kernel";    b.strLabel = "核";   b.tier = ParamTier::Expert; b.strGroup = "滤波"; b.type = ParamType::Int;    b.varDefault = 3;      b.varMin = 1;   b.varMax = 31; b.bOddOnly = true;
    ParamSpec c; c.strKey = "mode";      c.strLabel = "模式"; c.tier = ParamTier::Field;  c.strGroup = "通用"; c.type = ParamType::Enum;   c.varDefault = "fast"; c.lstEnumText = {"快", "准"}; c.lstEnumValue = {"fast", "accurate"};
    ParamSpec d; d.strKey = "score";     d.strLabel = "分数"; d.tier = ParamTier::Judge;  d.strGroup = "判定"; d.type = ParamType::Double; d.varDefault = 0.7;    d.varMin = 0.0; d.varMax = 1.0;
    return {a, b, c, d};
}

TEST_CASE("ParamSet: 缺省填入与范围钳制并回显修正") {
    ParamSet ps;
    ps.set("threshold", 999);
    ps.set("score", -0.5);
    QString strErr; QStringList fixes;
    REQUIRE(ParamSet::validate(makeSpecs(), ps, &strErr, &fixes));
    CHECK(ps.value("threshold").toInt() == 255);
    CHECK(ps.value("score").toDouble() == doctest::Approx(0.0));
    CHECK(ps.value("kernel").toInt() == 3);                  // 20260902 ZJH 缺省填入
    CHECK(ps.value("mode").toString() == "fast");
    REQUIRE(fixes.size() == 2);
    CHECK(fixes[0].contains("threshold"));
    CHECK(fixes[1].contains("score"));
}

TEST_CASE("ParamSet: 枚举值不在表内拒绝并给原因") {
    ParamSet ps;
    ps.set("mode", "turbo");
    QString strErr;
    CHECK_FALSE(ParamSet::validate(makeSpecs(), ps, &strErr));
    CHECK(strErr.contains("mode"));
    CHECK(strErr.contains("turbo"));
    // 20260903 ZJH 终审 I4：拒绝必须是「什么都没变」。原来边改边校验，走到枚举那条之前 threshold/kernel 的
    // 缺省已经填进去了，界面回显的是一份既没被接受也不等于用户输入的参数
    CHECK(ps.keys().size() == 1);                            // 只有用户自己写的那一个键
    CHECK(ps.value("mode").toString() == "turbo");           // 连他写的非法值也原样留着，好让界面标红
}

TEST_CASE("ParamSet: 奇数约束偶数加一；JSON 往返恒等") {
    ParamSet ps;
    ps.set("kernel", 4);
    ps.set("extra", "keep me");                               // 20260902 ZJH 未知键原样保留
    QString strErr; QStringList fixes;
    REQUIRE(ParamSet::validate(makeSpecs(), ps, &strErr, &fixes));
    CHECK(ps.value("kernel").toInt() == 5);
    CHECK(ps.value("extra").toString() == "keep me");
    REQUIRE(fixes.size() == 1);
    CHECK(fixes[0] == "kernel: 4 -> 5");
    const QJsonObject o = ps.toJson();
    const ParamSet back = ParamSet::fromJson(o);
    CHECK(back.toJson() == o);
    CHECK(back.keys().size() == 5);
}

// 20260922 ZJH **参数回滚判据**（用户 09-22：「参数调整要实时生效，但是不进最终保存，
// 只有点击确定才保存」）。节点设置窗口的做法是开窗存快照、点「取消」逐键写回。
//
// 为什么这几行非单测不可：写错会**静默改坏用户的配方**——那是"点了取消，反而把原来好好的值弄丢了"
// 这种最难查的故障。多写一个键 = 把一个本来没动过的参数无谓地下发一轮；
// 少写一个键 = 那个改动偷偷留在了方案里，而用户以为自己取消了。
TEST_CASE("参数回滚: 只退真的变过的，多退少退都是事故") {
    ParamSet snap;
    snap.set("threshold", 20.0);
    snap.set("numMeasures", 30);
    snap.set("transition", QStringLiteral("all"));

    SUBCASE("什么都没改：空表——调用方据此可以一句提示都不用出") {
        ParamSet cur = snap;
        CHECK(paramsToRollback(snap, cur).isEmpty());
    }

    SUBCASE("改过的退回旧值；**没改的一个都不许进表**") {
        ParamSet cur = snap;
        cur.set("threshold", 60.0);
        const QVariantMap back = paramsToRollback(snap, cur);
        CHECK(back.size() == 1);                       // 只有这一个
        CHECK(back.value("threshold").toDouble() == doctest::Approx(20.0));
        // 无差别把整份快照写回去会让每个键都走一遍 setParam（置脏、审计、热更新下发），
        // 把一次"什么都没改的取消"变成一整轮参数下发
        CHECK_FALSE(back.contains("numMeasures"));
        CHECK_FALSE(back.contains("transition"));
    }

    SUBCASE("改了好几个就退好几个") {
        ParamSet cur = snap;
        cur.set("threshold", 60.0);
        cur.set("numMeasures", 8);
        const QVariantMap back = paramsToRollback(snap, cur);
        CHECK(back.size() == 2);
        CHECK(back.value("numMeasures").toInt() == 30);
    }

    SUBCASE("键被删掉了也要退回去") {
        ParamSet cur;
        cur.set("numMeasures", 30);
        cur.set("transition", QStringLiteral("all"));   // threshold 没了
        const QVariantMap back = paramsToRollback(snap, cur);
        CHECK(back.contains("threshold"));
        CHECK(back.value("threshold").toDouble() == doctest::Approx(20.0));
    }

    SUBCASE("**快照里没有、现在多出来的键：不管**") {
        // 没有"删掉一个参数键"这种操作；凭空写一个空值进去比留着它更糟
        ParamSet cur = snap;
        cur.set("outputProfile", true);
        const QVariantMap back = paramsToRollback(snap, cur);
        CHECK(back.isEmpty());
        CHECK_FALSE(back.contains("outputProfile"));
    }

    SUBCASE("字符串型与数值型一样按值比，不按类型名") {
        ParamSet cur = snap;
        cur.set("transition", QStringLiteral("positive"));
        const QVariantMap back = paramsToRollback(snap, cur);
        CHECK(back.size() == 1);
        CHECK(back.value("transition").toString() == QStringLiteral("all"));
    }

    SUBCASE("空快照：没什么可退的，不许凭空造键") {
        ParamSet cur;
        cur.set("threshold", 60.0);
        CHECK(paramsToRollback(ParamSet(), cur).isEmpty());
    }
}
