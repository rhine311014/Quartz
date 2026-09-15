// 20260915 ZJH M8-T3 第三刀（U-01 控件库）的纯逻辑：按来源键找检查项（显示名兜底）、值的显示格式、按钮动作键往返
#include <doctest/doctest.h>

#include "BoundLookup.h"

#include <cmath>

using namespace quartz;       // abi:: 在 quartz 下，全局作用域里裸写 abi:: 找不到（同 TestHistoryStore 踩过的坑）
using namespace quartz::ui;

static abi::CheckItem item(const char* szName, const char* szSource, double dValue, bool bOk, const char* szUnit = "") {
    abi::CheckItem ci;
    ci.strName = QString::fromUtf8(szName); ci.strSource = QString::fromUtf8(szSource);
    ci.dValue = dValue; ci.bOk = bOk; ci.strUnit = QString::fromUtf8(szUnit);
    return ci;
}

TEST_CASE("BoundLookup: 先按来源键精确找，再按显示名兜底，都没有返回空；空键返回空") {
    const QVector<abi::CheckItem> vec = {item("直径", "找圆.diameter", 402.1, true, "mm"), item("边距", "卡尺.width", 7.9, false)};
    REQUIRE(findCheckItem(vec, QStringLiteral("找圆.diameter")));
    CHECK(findCheckItem(vec, QStringLiteral("找圆.diameter"))->strName == "直径");
    REQUIRE(findCheckItem(vec, QStringLiteral("边距")));
    CHECK(findCheckItem(vec, QStringLiteral("边距"))->strSource == "卡尺.width");
    CHECK(findCheckItem(vec, QStringLiteral("没有.这项")) == nullptr);
    CHECK(findCheckItem(vec, QString()) == nullptr);
}

TEST_CASE("BoundLookup: 值的显示——带单位、无单位不带空格、NaN 是破折号") {
    CHECK(formatBoundValue(item("直径", "a.b", 402.1, true, "mm")) == QStringLiteral("402.1 mm"));
    CHECK(formatBoundValue(item("个数", "a.c", 3, true)) == QStringLiteral("3"));
    CHECK(formatBoundValue(item("孔径", "a.d", std::nan(""), false, "px")) == QStringLiteral("—"));
}

TEST_CASE("BoundLookup: 按钮动作键存取往返，认不出的键返回假") {
    for (BoundAction a : allActions()) {
        BoundAction back = BoundAction::NextFrame;
        REQUIRE(actionFromKey(actionKey(a), &back));
        CHECK(back == a);
        CHECK_FALSE(actionTitle(a).isEmpty());
    }
    CHECK(actionKey(BoundAction::ToggleRun) == "toggleRun");
    CHECK_FALSE(actionFromKey(QStringLiteral("selfDestruct"), nullptr));
    CHECK(allActions().size() == 3);
}
