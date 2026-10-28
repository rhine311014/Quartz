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

// 20260928 ZJH ⑤b P3c：逐个检测的项（同节点「卡尺」、同来源「卡尺.value」、同名「宽度」，限 11 ~ 13）
static abi::CheckItem inst(double dValue, bool bOk, int nInst) {
    abi::CheckItem ci = item("宽度", "卡尺.value", dValue, bOk, "mm");
    ci.strNode = QStringLiteral("卡尺");
    ci.dMin = 11.0;
    ci.dMax = 13.0;
    ci.nInstance = nInst;
    return ci;
}

TEST_CASE("⑤b P3c BoundLookup: 取全组——同节点同来源同名的逐个项收齐；显示最差的（有不合格取最差、都合格取离限值最近的）") {
    const QVector<abi::CheckItem> vec = {item("直径", "找圆.diameter", 402.1, true, "mm"), inst(12.0, true, 0), inst(13.6, false, 1), inst(10.2, false, 2)};
    const BoundGroup g = findBoundGroup(vec, QStringLiteral("卡尺.value"));
    REQUIRE(g.vecItems.size() == 3);
    CHECK(g.bPerInstance);
    CHECK(g.nOk == 1);
    CHECK(g.nShow == 2);   // 10.2 低于下限 0.8，比 13.6 超上限 0.6 多
    const BoundGroup gOk = findBoundGroup({inst(12.0, true, 0), inst(12.8, true, 1), inst(11.5, true, 2)}, QStringLiteral("宽度"));   // 显示名兜底
    REQUIRE(gOk.vecItems.size() == 3);
    CHECK(gOk.nShow == 1);   // 12.8 离上限 0.2 最近
    const BoundGroup gLow = findBoundGroup({inst(12.0, true, 0), inst(12.8, true, 1), inst(11.1, true, 2)}, QStringLiteral("卡尺.value"));
    CHECK(gLow.nShow == 2);   // 11.1 离下限 0.1 更近
    const BoundGroup gTie = findBoundGroup({inst(12.0, true, 0), inst(12.0, true, 1)}, QStringLiteral("卡尺.value"));
    CHECK(gTie.nShow == 0);   // 一样近：取先出现的
    const BoundGroup gMiss = findBoundGroup({inst(13.6, false, 0), inst(std::nan(""), false, 1)}, QStringLiteral("卡尺.value"));
    CHECK(gMiss.nShow == 1);  // 没量到的最差
    const BoundGroup gOne = findBoundGroup(vec, QStringLiteral("找圆.diameter"));
    REQUIRE(gOne.vecItems.size() == 1);
    CHECK_FALSE(gOne.bPerInstance);
    CHECK(gOne.nShow == 0);
    CHECK(findBoundGroup(vec, QStringLiteral("没有.这项")).vecItems.isEmpty());
}

TEST_CASE("⑤b P3c BoundLookup: 指示灯——逐个的要全组合格 且 节点没出错的个 且 项数齐全；不是逐个的照旧看那一条；灯下「2/3 个」；标题「 · 最差 #2」") {
    const BoundGroup gAll = findBoundGroup({inst(12.0, true, 0), inst(12.5, true, 1), inst(12.1, true, 2)}, QStringLiteral("卡尺.value"));
    CHECK(boundLight(gAll, true, 3) == BoundLight::Ok);
    CHECK(boundLight(gAll, false, 3) == BoundLight::Ng);   // 节点这一件有出错的个
    CHECK(boundLight(gAll, true, 4) == BoundLight::Ng);    // 少了一项（有一个没出这一项）
    CHECK(boundLight(gAll, true, -1) == BoundLight::Ok);   // 不知道个数：只看全组
    CHECK(boundCountText(gAll, 3) == QStringLiteral("3/3 个"));
    const BoundGroup gNg = findBoundGroup({inst(12.0, true, 0), inst(13.6, false, 1), inst(12.1, true, 2)}, QStringLiteral("卡尺.value"));
    CHECK(boundLight(gNg, true, 3) == BoundLight::Ng);
    CHECK(boundCountText(gNg, 3) == QStringLiteral("2/3 个"));
    CHECK(boundCountText(gNg, 4) == QStringLiteral("2/4 个"));   // 分母取项数与节点个数里大的
    CHECK(boundWorstSuffix(gNg) == QStringLiteral(" · 最差 #2"));
    const BoundGroup gOne = findBoundGroup({item("直径", "找圆.diameter", 402.1, false, "mm")}, QStringLiteral("找圆.diameter"));
    CHECK(boundLight(gOne, true, -1) == BoundLight::Ng);   // 不是逐个的：照旧看那一条的判定
    const BoundGroup gOneOk = findBoundGroup({item("直径", "找圆.diameter", 402.1, true, "mm")}, QStringLiteral("找圆.diameter"));
    CHECK(boundLight(gOneOk, false, -1) == BoundLight::Ok);   // 不是逐个的不看节点状态（与原来逐字一样）
    CHECK(boundCountText(gOne, -1).isEmpty());
    CHECK(boundWorstSuffix(gOne).isEmpty());
    CHECK(boundLight(BoundGroup{}, true, -1) == BoundLight::None);
    const BoundGroup gSingle = findBoundGroup({inst(12.0, true, 0)}, QStringLiteral("卡尺.value"));
    CHECK(boundWorstSuffix(gSingle).isEmpty());   // 只有一个：不说「最差」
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
    CHECK(allActions().size() == 4);   // 20261019 ZJH Q14b：加金标巡检
    CHECK(actionKey(BoundAction::GoldenPatrol) == "goldenPatrol");   // 20261019 ZJH 存进布局的键
    CHECK(actionTitle(BoundAction::GoldenPatrol) == QStringLiteral("金标巡检"));
}

// 20260929 ZJH P5d-3（表达式判定 裁定 P5-l / P5-o，先红后绿）：绑定控件的「提示」——单项的灯（NG 压过提示）、不是逐个的看那一条、
// 逐个的全组合格且有提示是琥珀、另有不合格或节点出错照旧 NG；计数与「显示哪一个」把提示算合格
TEST_CASE("P5d BoundLookup: 提示——单项的灯（NG 压过提示）；逐个的全组合格且有提示是琥珀，另有不合格 / 节点出错照旧 NG；计数把提示算合格") {
    abi::CheckItem warn = item("偏移", "计算.value2", 0.8, true);
    warn.bWarn = true;
    CHECK(itemLight(warn) == BoundLight::Warn);
    abi::CheckItem both = warn;
    both.bOk = false;
    CHECK(itemLight(both) == BoundLight::Ng);                   // NG 压过提示
    CHECK(itemLight(item("间距", "计算.value1", 3, true)) == BoundLight::Ok);
    CHECK(itemLight(item("间距", "计算.value1", 9, false)) == BoundLight::Ng);
    const BoundGroup gOne = findBoundGroup({warn}, QStringLiteral("计算.value2"));
    CHECK(boundLight(gOne, true, -1) == BoundLight::Warn);      // 不是逐个的：看那一条
    const BoundGroup gBoth = findBoundGroup({both}, QStringLiteral("计算.value2"));
    CHECK(boundLight(gBoth, true, -1) == BoundLight::Ng);
    abi::CheckItem instWarn = inst(13.4, true, 1);
    instWarn.bWarn = true;
    const BoundGroup gInst = findBoundGroup({inst(12.0, true, 0), instWarn, inst(12.1, true, 2)}, QStringLiteral("卡尺.value"));
    CHECK(gInst.nOk == 3);
    CHECK(gInst.nWarn == 1);
    CHECK(boundLight(gInst, true, 3) == BoundLight::Warn);
    CHECK(boundLight(gInst, false, 3) == BoundLight::Ng);      // 节点这一件有出错的个：NG 照旧压过
    CHECK(boundLight(gInst, true, 4) == BoundLight::Ng);       // 少了一项
    CHECK(boundCountText(gInst, 3) == QStringLiteral("3/3 个"));
    CHECK(gInst.nShow == 1);                                    // 都合格取离限值最近的——越限的提示项在限外，最近
    const BoundGroup gNg = findBoundGroup({instWarn, inst(13.6, false, 2)}, QStringLiteral("卡尺.value"));
    CHECK(boundLight(gNg, true, 2) == BoundLight::Ng);
}
