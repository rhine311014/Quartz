// 20260909 ZJH 应用设置：run/autoStart 缺键为 true（老安装行为不变），写 false/true 能读回；作用域换到临时目录不污染用户设置
#include <doctest/doctest.h>
#include "AppSettings.h"
#include <QSettings>
#include <QTemporaryDir>
using namespace quartz::ui;
namespace {
// 20260909 ZJH 同 TestTheme.cpp：QSettings::setPath 登记的自定义路径是进程级、无法撤销，目录必须活到进程退出
static QTemporaryDir s_tmpSettingsDir;
}
TEST_CASE("AppSettings: autoStart 缺省真、写入后可读回") {
    REQUIRE(s_tmpSettingsDir.isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, s_tmpSettingsDir.path());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    AppSettings::setSettingsScope(QStringLiteral("QuartzTest"), QStringLiteral("AppSettingsCase"));
    // 20260909 ZJH 失败时打印实际落到的文件与缺省格式（首版用两参构造落进了真实注册表，见 AppSettings.cpp 注释）
    INFO("settings file: ", QSettings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("QuartzTest"), QStringLiteral("AppSettingsCase")).fileName().toStdString(), " defaultFormat=", static_cast<int>(QSettings::defaultFormat()));
    CHECK(AppSettings::autoStart());          // 缺键 → true
    AppSettings::setAutoStart(false);
    CHECK_FALSE(AppSettings::autoStart());
    AppSettings::setAutoStart(true);
    CHECK(AppSettings::autoStart());
    // 值被人手改成非法字符串：QVariant::toBool 只把 "false"/"0"/空 认成假，其余非空字符串为真——与缺键同样落到
    // "自动运行"这一侧（明确写下这个口径，避免以后误以为非法值会关掉自动运行）
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("QuartzTest"), QStringLiteral("AppSettingsCase")).setValue(QStringLiteral("run/autoStart"), QStringLiteral("maybe"));
    CHECK(AppSettings::autoStart());
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("QuartzTest"), QStringLiteral("AppSettingsCase")).setValue(QStringLiteral("run/autoStart"), QStringLiteral("0"));
    CHECK_FALSE(AppSettings::autoStart());
}

TEST_CASE("AppSettings: firstRunDone 缺省假、写入后可读回") {
    REQUIRE(s_tmpSettingsDir.isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, s_tmpSettingsDir.path());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    AppSettings::setSettingsScope(QStringLiteral("QuartzTest"), QStringLiteral("AppSettingsFirstRun"));
    CHECK_FALSE(AppSettings::firstRunDone());
    AppSettings::setFirstRunDone(true);
    CHECK(AppSettings::firstRunDone());
}

// 20260925 ZJH B6：闲置降权缺省**关**、分钟数缺省 15 并钳到 1..240、非法值回缺省；「稍后改口令」名单能存能读
TEST_CASE("AppSettings B6: 闲置降权缺省关、分钟数钳位，稍后名单往返") {
    REQUIRE(s_tmpSettingsDir.isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, s_tmpSettingsDir.path());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    AppSettings::setSettingsScope(QStringLiteral("QuartzTest"), QStringLiteral("AppSettingsIdle"));
    CHECK_FALSE(AppSettings::idleLogoutEnabled());         // 缺键 → 关（Ruling B6）
    CHECK(AppSettings::idleLogoutMinutes() == 15);         // 缺键 → 15
    AppSettings::setIdleLogoutEnabled(true);
    CHECK(AppSettings::idleLogoutEnabled());
    AppSettings::setIdleLogoutMinutes(30);
    CHECK(AppSettings::idleLogoutMinutes() == 30);
    AppSettings::setIdleLogoutMinutes(0);                  // 写入也钳
    CHECK(AppSettings::idleLogoutMinutes() == 1);
    const QSettings::Format fmt = QSettings::defaultFormat();
    QSettings(fmt, QSettings::UserScope, QStringLiteral("QuartzTest"), QStringLiteral("AppSettingsIdle")).setValue(QStringLiteral("security/idleMinutes"), 100000);
    CHECK(AppSettings::idleLogoutMinutes() == 240);        // 手改成离谱的大数：钳到上限
    QSettings(fmt, QSettings::UserScope, QStringLiteral("QuartzTest"), QStringLiteral("AppSettingsIdle")).setValue(QStringLiteral("security/idleMinutes"), QStringLiteral("abc"));
    CHECK(AppSettings::idleLogoutMinutes() == 15);         // 认不出：回缺省
    CHECK(AppSettings::weakPasswordLaterUsers().isEmpty());
    AppSettings::setWeakPasswordLaterUsers({QStringLiteral("engineer"), QStringLiteral("张工/二线")});   // 名字里带「/」也不变成子键
    CHECK(AppSettings::weakPasswordLaterUsers() == QStringList{QStringLiteral("engineer"), QStringLiteral("张工/二线")});
}
