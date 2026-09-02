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
