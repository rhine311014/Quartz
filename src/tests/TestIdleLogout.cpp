// 20260925 ZJH B6：闲置自动退回操作员的判定——开关、角色、预警线（到点前 30 秒）、到点、非法分钟数、32 位 tick 回绕；
// 以及口令规矩（缺省式弱口令的判据、新口令的三道检查）。都是纯函数
#include <doctest/doctest.h>
#include "IdleLogout.h"
#include "PasswordPolicy.h"

using namespace quartz::ui;

TEST_CASE("B6 闲置判定: 关着、操作员、非法分钟数一律不管") {
    const quint32 nHour = 3600u * 1000u;   // 闲置一小时，远超任何分钟数
    CHECK(decideIdle(nHour, false, 15, true).action == IdleAction::None);   // 开关关着（缺省）
    CHECK(decideIdle(nHour, true, 15, false).action == IdleAction::None);   // 本来就是操作员
    CHECK(decideIdle(nHour, true, 0, true).action == IdleAction::None);     // 分钟数被手改成 0：当关处理
    CHECK(decideIdle(nHour, true, -5, true).action == IdleAction::None);
}

TEST_CASE("B6 闲置判定: 预警线与到点") {
    const quint32 nLimit = 15u * 60000u;   // 15 分钟
    CHECK(decideIdle(nLimit - 31000u, true, 15, true).action == IdleAction::None);   // 还剩 31 秒：还没进预警窗
    const IdleDecision warn30 = decideIdle(nLimit - 30000u, true, 15, true);         // 恰好 30 秒：进预警
    CHECK(warn30.action == IdleAction::Warn);
    CHECK(warn30.nSecondsLeft == 30);
    const IdleDecision warnFrac = decideIdle(nLimit - 400u, true, 15, true);         // 剩 0.4 秒：写「1 秒」不写「0 秒」
    CHECK(warnFrac.action == IdleAction::Warn);
    CHECK(warnFrac.nSecondsLeft == 1);
    CHECK(decideIdle(nLimit, true, 15, true).action == IdleAction::Logout);          // 恰好到点
    CHECK(decideIdle(nLimit + 5000u, true, 15, true).action == IdleAction::Logout);  // 过了点（10 秒一查，总会晚几秒）
    // 分钟数很大也不溢出（64 位算）
    CHECK(decideIdle(0xFFFFFFFFu, true, 240, true).action == IdleAction::Logout);   // 约 49.7 天 > 240 分钟
}

TEST_CASE("B6 闲置时长: 32 位 tick 回绕后差值照样对") {
    CHECK(idleMsBetween(5000u, 2000u) == 3000u);
    // 最后一次输入在回绕前（接近 2^32），现在已经回绕到小数：真实间隔 = 16 + 5 = 21 毫秒
    CHECK(idleMsBetween(5u, 0xFFFFFFF0u) == 21u);
    CHECK(idleMsBetween(7u, 7u) == 0u);   // 刚动过
}

TEST_CASE("B6 口令规矩: 缺省式弱口令") {
    CHECK(isDefaultLikePassword(QStringLiteral("admin"), QStringLiteral("admin")));     // 出厂缺省
    CHECK(isDefaultLikePassword(QStringLiteral("Admin"), QStringLiteral("admin")));     // 不分大小写
    CHECK(isDefaultLikePassword(QStringLiteral("engineer"), QStringLiteral(" engineer ")));   // 首尾空白不算数
    CHECK(isDefaultLikePassword(QStringLiteral("engineer"), QString()));                // 空口令更弱
    CHECK_FALSE(isDefaultLikePassword(QStringLiteral("engineer"), QStringLiteral("eng-2026")));
}

TEST_CASE("B6 口令规矩: 新口令的三道检查") {
    CHECK(newPasswordProblem(QStringLiteral("engineer"), QStringLiteral("abcd1"), QStringLiteral("abcd2")).contains(QStringLiteral("不一致")));
    CHECK(newPasswordProblem(QStringLiteral("engineer"), QStringLiteral("abc"), QStringLiteral("abc")).contains(QStringLiteral("至少")));
    CHECK(newPasswordProblem(QStringLiteral("engineer"), QString(), QString()).contains(QStringLiteral("至少")));   // 空口令算太短
    CHECK(newPasswordProblem(QStringLiteral("engineer"), QStringLiteral("Engineer"), QStringLiteral("Engineer")).contains(QStringLiteral("用户名")));
    CHECK(newPasswordProblem(QStringLiteral("engineer"), QStringLiteral("eng-2026"), QStringLiteral("eng-2026")).isEmpty());   // 合格
}
