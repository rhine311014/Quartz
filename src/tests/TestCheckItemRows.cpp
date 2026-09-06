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

TEST_CASE("无限范围的显示") {
    CHECK(formatRange(-1e9, 1e9, QString()) == QStringLiteral("—"));
    CHECK(formatRange(8.0, 1e9, QString()) == QStringLiteral("≥ 8"));
    CHECK(formatRange(-1e9, 0.2, QStringLiteral("mm")) == QStringLiteral("≤ 0.2 mm"));
}

TEST_CASE("按节点过滤") {
    const auto rows = checkItemRows({item("找圆", "外径", 1, 0, 2, true), item("卡尺", "边距", 1, 0, 2, true)}, QStringLiteral("卡尺"));
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].strName == QStringLiteral("边距"));
    CHECK(rows[0].strIndex == QStringLiteral("1"));   // 过滤后序号重排
}
