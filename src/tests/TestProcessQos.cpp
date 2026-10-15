// ============================================================================
// 20261014 ZJH Q12a-T3 C1 进程的节能调度设定（设计 docs/superpowers/specs/2026-10-14-quartz-q12a-latency-design.md §4，裁定 Q12a-R5、R6、R10）：
// 设了能读回同样的设定；环境变量解析；起程序那一下按环境变量设、该告警的告警。
// 20261014 ZJH Q12a 评审 A-m2 / A-m4：测试程序入口已经退出了节能调度——用例收尾还原成开始时读到的值（不是一律交回系统）；
// 系统读不回这一类（较早的 Windows）时提示后跳过，不当失败。
// ============================================================================
#include "ProcessQos.h"          // 20261014 ZJH 被测
#include <doctest/doctest.h>
#include <QByteArray>            // 20261014 ZJH 环境变量原值
#include <QString>               // 20261014 ZJH 失败原因
#include <QtGlobal>              // 20261014 ZJH qputenv / qunsetenv

using quartz::foundation::PowerThrottling;

namespace {
// 20261014 ZJH 用例开始时读一次本进程的设定，收尾（含 REQUIRE 失败退出）设回去；读不回时 bReadable 为假（调用方提示后跳过）
struct QosRestore {
    PowerThrottling eOrig = PowerThrottling::System;   // 20261014 ZJH 开始时的设定
    bool bReadable = false;                            // 20261014 ZJH 这个系统读得回
    QosRestore() { bReadable = quartz::foundation::processPowerThrottling(&eOrig); }
    ~QosRestore() {
        if (bReadable) quartz::foundation::setProcessPowerThrottling(eOrig);   // 20261014 ZJH 设回开始时的值
    }
};
}   // namespace

TEST_CASE("Q12a-T3 process power throttling: Off, On and System each read back as set, and the original setting is restored at the end") {
    const QosRestore restore;   // 20261014 ZJH 收尾还原
    if (!restore.bReadable) {   // 20261014 ZJH 较早的系统读不回这一类：提示后跳过（设定本身照样能设）
        MESSAGE("this Windows cannot read the process power throttling state back; skipped");
        return;
    }
    for (PowerThrottling e : {PowerThrottling::Off, PowerThrottling::On, PowerThrottling::System}) {
        INFO("setting " << static_cast<int>(e));
        QString strErr;   // 20261014 ZJH 失败原因
        REQUIRE_MESSAGE(quartz::foundation::setProcessPowerThrottling(e, &strErr), strErr.toStdString());
        PowerThrottling eRead = PowerThrottling::On;   // 20261014 ZJH 读回（先放一个不同的值，读不回就看得出）
        if (e == PowerThrottling::On) eRead = PowerThrottling::Off;
        REQUIRE_MESSAGE(quartz::foundation::processPowerThrottling(&eRead, &strErr), strErr.toStdString());
        CHECK(eRead == e);
    }
}

// 20261014 ZJH Q12a-T3 C1（裁定 Q12a-R10）：环境变量 QUARTZ_POWER_THROTTLING 的值——空 / off 退出（缺省）、system 交回、on 进入；大小写与首尾空白不计；认不得按 off 并报不认得
TEST_CASE("Q12a-T3 QUARTZ_POWER_THROTTLING parsing: empty and off opt out, system and on as named, case and blanks ignored, anything else falls back to off and is flagged") {
    bool bKnown = false;   // 20261014 ZJH 认不认得
    CHECK(quartz::foundation::parsePowerThrottling(QString(), &bKnown) == PowerThrottling::Off);
    CHECK(bKnown);
    CHECK(quartz::foundation::parsePowerThrottling(QStringLiteral("off"), &bKnown) == PowerThrottling::Off);
    CHECK(bKnown);
    CHECK(quartz::foundation::parsePowerThrottling(QStringLiteral(" System "), &bKnown) == PowerThrottling::System);
    CHECK(bKnown);
    CHECK(quartz::foundation::parsePowerThrottling(QStringLiteral("ON"), &bKnown) == PowerThrottling::On);
    CHECK(bKnown);
    CHECK(quartz::foundation::parsePowerThrottling(QStringLiteral("fast"), &bKnown) == PowerThrottling::Off);
    CHECK_FALSE(bKnown);
}

// 20261014 ZJH Q12a-T3 C1：起程序那一下——没设环境变量 = 退出节能调度；设了按它；认不得按 off；日志说清设成了什么。
// 20261014 ZJH Q12a 评审 A-m4：该告警的是认不得、设成了进节能调度（会降性能）；退出与交回系统不告警（评审 B 变异 16：on 那一支也走一遍）
TEST_CASE("Q12a-T3 startup power throttling: opts the process out by default, follows QUARTZ_POWER_THROTTLING, and warns on 'on' and on an unknown value") {
    const QosRestore restore;   // 20261014 ZJH 收尾还原进程设定
    const QByteArray baOld = qgetenv("QUARTZ_POWER_THROTTLING");   // 20261014 ZJH 环境变量原值（收尾还原）
    const bool bHadOld = qEnvironmentVariableIsSet("QUARTZ_POWER_THROTTLING");
    struct EnvRestore {
        QByteArray baOld;   // 20261014 ZJH 原值
        bool bHadOld;       // 20261014 ZJH 原来设没设
        ~EnvRestore() {
            if (bHadOld) qputenv("QUARTZ_POWER_THROTTLING", baOld);
            else qunsetenv("QUARTZ_POWER_THROTTLING");
        }
    } envRestore{baOld, bHadOld};
    // 20261014 ZJH 一种取值：设、核告警与日志、读回（读得回的系统才核读回）
    const auto fnCase = [&restore](const char* szEnv, bool bWantWarn, const QString& strWantInLog, PowerThrottling eWant) {
        INFO("env " << (szEnv ? szEnv : "(unset)"));
        if (szEnv) qputenv("QUARTZ_POWER_THROTTLING", szEnv);
        else qunsetenv("QUARTZ_POWER_THROTTLING");
        bool bWarn = !bWantWarn;   // 20261014 ZJH 先放相反的值
        const QString strLog = quartz::foundation::applyStartupPowerThrottling(&bWarn);
        INFO(strLog.toStdString());
        CHECK(bWarn == bWantWarn);
        CHECK(strLog.contains(strWantInLog));
        if (restore.bReadable) {
            PowerThrottling eRead = PowerThrottling::System;   // 20261014 ZJH 读回
            REQUIRE(quartz::foundation::processPowerThrottling(&eRead));
            CHECK(eRead == eWant);
        }
    };
    fnCase(nullptr, false, QStringLiteral("已退出"), PowerThrottling::Off);                                      // 20261014 ZJH 缺省
    fnCase("system", false, QStringLiteral("QUARTZ_POWER_THROTTLING=system"), PowerThrottling::System);        // 20261014 ZJH 现场对照：交回系统
    fnCase("on", true, QStringLiteral("已进入"), PowerThrottling::On);                                          // 20261014 ZJH 进节能调度：告警
    fnCase("fast", true, QStringLiteral("认不得"), PowerThrottling::Off);                                       // 20261014 ZJH 认不得：按 off、告警
}
