#include "CheckItemRows.h"
#include <doctest/doctest.h>
#include <cmath>

using namespace quartz;
using namespace quartz::ui;

static abi::CheckItem item(const char* szNode, const char* szName, double dValue, double dMin, double dMax, bool bOk, const char* szUnit = "") {
    abi::CheckItem ci;
    ci.strNode = QString::fromUtf8(szNode); ci.strName = QString::fromUtf8(szName);
    ci.dValue = dValue; ci.dMin = dMin; ci.dMax = dMax; ci.bOk = bOk; ci.strUnit = QString::fromUtf8(szUnit);
    return ci;
}

TEST_CASE("五列文本与序号") {
    const auto rows = checkItemRows({item("找圆", "外径", 402.1, 385, 420, true, "mm"), item("卡尺", "边距", 7.9, 8.0, 9.0, false)}, QString());
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].strIndex == QStringLiteral("1"));
    CHECK(rows[0].strName == QStringLiteral("外径"));
    CHECK(rows[0].strValue == QStringLiteral("402.1 mm"));
    CHECK(rows[0].strRange == QStringLiteral("385 ~ 420 mm"));
    CHECK(rows[0].strVerdict == QStringLiteral("OK"));
    CHECK(rows[0].state == CheckRowState::Ok);
    CHECK(rows[1].strVerdict == QStringLiteral("NG"));
    CHECK(rows[1].state == CheckRowState::Ng);
}

TEST_CASE("NaN 是缺值：值显示破折号、状态 Missing、判定 NG") {
    const auto rows = checkItemRows({item("找圆", "孔径", std::nan(""), 10, 12, false)}, QString());
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].strValue == QStringLiteral("—"));
    CHECK(rows[0].state == CheckRowState::Missing);
    CHECK(rows[0].strVerdict == QStringLiteral("NG"));
}

TEST_CASE("NaN 值即使算子误报 bOk=true 仍强制判 NG（GeoCalcTool/OcrTool 依赖的交叉验证不变量）") {
    // 20260907 ZJH T5 终审 m5（D9a）：上面那条"NaN 是缺值"用例传的是 bOk=false，即使没有 "!bMissing" 这一半
    // （只看 !bOk）也会走到 NG，钉不住 checkItemRows() 真正的安全网。GeoCalcTool.cpp:199-209（intersect 求交点
    // 用 dValue=1.0 而不是恒 NaN，注释原话就是为了不撞上这条规则）与 OcrTool.cpp:211-215（charCount==0 时干脆
    // 不发置信度这一项，而不是发一条 dValue=NaN、bOk=true 的）两处都明确点名依赖
    // "strVerdict=(bOk && !bMissing)?OK:NG" 这条交叉验证：算子哪怕自己误判成 bOk=true，只要 dValue 是 NaN，
    // 面板也必须画红——这条防线专防"上游漏判"，必须由 bOk=true 的这组输入才能真正验证到
    const auto rows = checkItemRows({item("找圆", "半径", std::nan(""), 10, 12, true)}, QString());
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].strValue == QStringLiteral("—"));
    CHECK(rows[0].state == CheckRowState::Missing);
    CHECK(rows[0].strVerdict == QStringLiteral("NG"));   // 核心断言：bOk=true 也压不过 NaN
}

TEST_CASE("无限范围的显示") {
    CHECK(formatRange(-1e9, 1e9, QString()) == QStringLiteral("—"));
    CHECK(formatRange(8.0, 1e9, QString()) == QStringLiteral("≥ 8"));
    CHECK(formatRange(-1e9, 0.2, QStringLiteral("mm")) == QStringLiteral("≤ 0.2 mm"));
}

TEST_CASE("两边不限时范围列破折号不接单位") {
    // 20260907 ZJH T5 终审 m5（D9b）：上面"无限范围的显示"用例第一条 formatRange(-1e9,1e9,QString()) 传的单位
    // 本来就是空串，测不出"两边都不限时单位被正确丢弃"——传空串和"丢弃了非空单位"在断言结果上没有区别。
    // 只有传一个非空单位、断言它没有出现在结果里，才能把"有意丢弃"与"单位恰好是空串所以什么都没差"区分开：
    // CheckItemRows.cpp 的 formatRange 两边都不限那一支提前 return "—"，根本不会走到追加单位的 if 分支
    CHECK(formatRange(-1e9, 1e9, QStringLiteral("mm")) == QStringLiteral("—"));
}

TEST_CASE("按节点过滤") {
    const auto rows = checkItemRows({item("找圆", "外径", 1, 0, 2, true), item("卡尺", "边距", 1, 0, 2, true)}, QStringLiteral("卡尺"));
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].strName == QStringLiteral("边距"));
    CHECK(rows[0].strIndex == QStringLiteral("1"));   // 过滤后序号重排
}
