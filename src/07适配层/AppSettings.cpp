#include "AppSettings.h"
#include <QSettings>
namespace quartz::ui {
// 20260909 ZJH 与 Theme.cpp 同一组织/应用名：注册表落在 HKCU\Software\Quartz\Quartz 下，键里的 "/" 成为子键
// （run 子键、autoStart 值），与 ui/theme 并列，方便现场人员手改
QString AppSettings::s_strOrg = QStringLiteral("Quartz");
QString AppSettings::s_strApp = QStringLiteral("Quartz");  // 20261031 ZJH 应用名，测试可经 setSettingsScope 换掉
namespace {
constexpr const char* kKeyAutoStart = "run/autoStart";  // 20261031 ZJH 启动后自动运行工位的开关键
constexpr const char* kKeyViewEngine = "view/engine";   // 20260913 ZJH H1 P3
constexpr const char* kKeyFirstRunDone = "app/firstRunDone";   // 20260916 ZJH M8-T5（U-10）
constexpr const char* kKeyStartupMode = "app/mode";    // 20260914 ZJH M1-T1
constexpr const char* kKeyScreenLayout = "ui/screenLayout";   // 20260914 ZJH 用户 09-14「界面编辑」
constexpr const char* kKeyAutoRunOnChange = "setup/autoRunOnChange";   // 20260914 ZJH M1-T4（D3）
constexpr const char* kKeyImageSetDir = "imageSet/lastDir";   // 20260915 ZJH M3-T3
constexpr const char* kKeyIdleLogout = "security/idleLogout";   // 20260925 ZJH B6
constexpr const char* kKeyIdleMinutes = "security/idleMinutes";   // 20260925 ZJH B6
constexpr const char* kKeyWeakPwdLater = "security/weakPwdLater";   // 20260925 ZJH B6
constexpr const char* kKeyLanguage = "ui/language";   // 20260929 ZJH P6a：界面语言（与 ui/theme 并列）
constexpr const char* kKeyTrainExe = "train/sisterExe";     // 20261027 ZJH A4：姊妹项目 exe
constexpr const char* kKeyTrainShare = "train/sharedRoot";  // 20261027 ZJH A4：训练机共享目录
constexpr const char* kKeyTrainWhere = "train/where";       // 20261027 ZJH A4：训练在哪
constexpr const char* kKeyShifts = "stats/shifts";          // 20261109 ZJH CPK 统计 P3：班次表（JSON）
}
// 20261109 ZJH 读班次表原值（缺键 = 空串 = 没设过，调用方用缺省两班）
QString AppSettings::shiftsJson() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);  // 20261109 ZJH 四参构造，格式口径同 autoStart
    return settings.value(QLatin1String(kKeyShifts)).toString();   // 20261109 ZJH 缺键交空串
}
// 20261109 ZJH 写班次表原值
void AppSettings::setShiftsJson(const QString& strJson) {
    // 20261109 ZJH 写进 stats/shifts 键
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp).setValue(QLatin1String(kKeyShifts), strJson);
}
// 20261031 ZJH 读「启动后自动运行工位」开关，缺键为真
bool AppSettings::autoStart() {
    // 20260909 ZJH 用四参构造并显式传 QSettings::defaultFormat()：两参构造在 Qt 6 里写死 NativeFormat（Windows 注册表），
    // 测试里 setDefaultFormat(IniFormat)+setPath 对它不起作用、会把测试值写进真实注册表（TestAppSettings 首版踩坑）；
    // 生产缺省 defaultFormat 仍是 Native，行为不变
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);
    // 20260909 ZJH 缺键 → true：老安装没有这个键时行为与从前一致（开机自动运行）；值存在时按 QVariant::toBool
    // （注册表里是字符串 "true"/"false"，toBool 认 "true"/"1"）
    return settings.value(QLatin1String(kKeyAutoStart), true).toBool();
}
// 20261031 ZJH 写「启动后自动运行工位」开关
void AppSettings::setAutoStart(bool bEnabled) {
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp).setValue(QLatin1String(kKeyAutoStart), bEnabled);   // 同 autoStart() 的格式口径
}
// 20261031 ZJH 读工位格用的图像引擎名，缺键为 halcon
QString AppSettings::viewEngine() {
    // 20260913 ZJH 格式口径同 autoStart()（四参构造 + defaultFormat），理由见那里的注释。
    // 缺键 → "halcon"：老安装与新安装都从久经验证的那条路径开始
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);
    return settings.value(QLatin1String(kKeyViewEngine), QStringLiteral("halcon")).toString();  // 20261031 ZJH 缺键给 halcon，存的值原样交回
}
// 20261031 ZJH 写工位格用的图像引擎名
void AppSettings::setViewEngine(const QString& strEngine) {
    // 20261031 ZJH 临时设置对象写完即析构，析构时把改动写回存储
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp).setValue(QLatin1String(kKeyViewEngine), strEngine);
}
// 20260925 ZJH B6：闲置降权的两个键。四参构造的理由同本文件其余几处
bool AppSettings::idleLogoutEnabled() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);  // 20261031 ZJH 四参构造，格式口径同 autoStart
    return settings.value(QLatin1String(kKeyIdleLogout), false).toBool();   // 缺键 → 关（Ruling B6）
}
// 20261031 ZJH 写闲置自动退回开关
void AppSettings::setIdleLogoutEnabled(bool bEnabled) {
    // 20261031 ZJH 写进 security/idleLogout 键
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp).setValue(QLatin1String(kKeyIdleLogout), bEnabled);
}
// 20261031 ZJH 读闲置分钟数：认不出回缺省 15，读出来钳到 1 到 240
int AppSettings::idleLogoutMinutes() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);  // 20261031 ZJH 四参构造，格式口径同 autoStart
    bool bOk = false;                       // 20261031 ZJH 读出来的是不是合法整数
    const int nMinutes = settings.value(QLatin1String(kKeyIdleMinutes), 15).toInt(&bOk);             // 20261031 ZJH 缺键给 15 分钟
    if (!bOk) return 15;                    // 被手改成认不出的字符串：回缺省
    return qBound(1, nMinutes, 240);        // 钳住：见头文件
}
// 20261031 ZJH 写闲置分钟数，写之前先钳到 1 到 240
void AppSettings::setIdleLogoutMinutes(int nMinutes) {
    // 20261031 ZJH 钳过的分钟数写进 security/idleMinutes 键
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp).setValue(QLatin1String(kKeyIdleMinutes), qBound(1, nMinutes, 240));
}
// 20261031 ZJH 读界面语言代码，缺键为 zh
QString AppSettings::language() {
    // 20260929 ZJH P6a：缺键 → "zh"（老安装与新安装都是中文）；格式口径同 autoStart()。认不出的值不在这里回落（i18n::normalized 管）
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);
    return settings.value(QLatin1String(kKeyLanguage), QStringLiteral("zh")).toString();  // 20261031 ZJH 缺键给 zh，存的值原样交回
}
// 20261031 ZJH 写界面语言代码（重启后生效）
void AppSettings::setLanguage(const QString& strCode) {
    // 20261031 ZJH 写进 ui/language 键
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp).setValue(QLatin1String(kKeyLanguage), strCode);
}
// 20261031 ZJH 读点过「稍后」的弱口令用户名单
QStringList AppSettings::weakPasswordLaterUsers() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);  // 20261031 ZJH 四参构造，格式口径同 autoStart
    return settings.value(QLatin1String(kKeyWeakPwdLater)).toStringList();   // 缺键 → 空表
}
// 20261031 ZJH 写弱口令「稍后」名单，整个列表存成一个值
void AppSettings::setWeakPasswordLaterUsers(const QStringList& lstUsers) {
    // 20261031 ZJH 写进 security/weakPwdLater 键
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp).setValue(QLatin1String(kKeyWeakPwdLater), lstUsers);
}

// 20261031 ZJH 测试用：换组织名与应用名，让读写落到临时作用域
void AppSettings::setSettingsScope(const QString& strOrg, const QString& strApp) {
    s_strOrg = strOrg;  // 20261031 ZJH 之后的读写都用这个组织名
    s_strApp = strApp;  // 20261031 ZJH 之后的读写都用这个应用名
}

// 20261031 ZJH 读界面启动态（run 或 setup），缺键为空串，不做回落
QString AppSettings::startupMode() {
    // 20260914 ZJH 四参构造，理由同本文件其余几处：两参构造在 Qt 6 里写死 NativeFormat，测试隔离不了
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);
    // 20260914 ZJH 缺省空串（不是 "run"）：空串与"手改成一个认不出的名字"在 AppMode 那边走同一支回落，
    // 这里替它猜一个缺省反而会让"从没存过"和"存过 run"两种情形分不开
    return settings.value(QLatin1String(kKeyStartupMode)).toString();
}

// 20261031 ZJH 写界面启动态原值
void AppSettings::setStartupMode(const QString& strMode) {
    // 20261031 ZJH 临时设置对象，写进 app/mode 键后析构落盘
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp)
        .setValue(QLatin1String(kKeyStartupMode), strMode);
}

// 20261031 ZJH 读生产态屏幕布局 JSON，空串表示没自定义过、用出厂布局
QString AppSettings::screenLayoutJson() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);  // 20261031 ZJH 四参构造，格式口径同 autoStart
    return settings.value(QLatin1String(kKeyScreenLayout)).toString();  // 20261031 ZJH 缺键交空串
}

// 20261031 ZJH 写生产态屏幕布局 JSON
void AppSettings::setScreenLayoutJson(const QString& strJson) {
    // 20261031 ZJH 临时设置对象，写进 ui/screenLayout 键后析构落盘
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp)
        .setValue(QLatin1String(kKeyScreenLayout), strJson);
}

// 20261031 ZJH 读姊妹训练程序的路径，空串表示没配
QString AppSettings::trainSisterExe() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);  // 20261031 ZJH 四参构造，格式口径同 autoStart
    return settings.value(QLatin1String(kKeyTrainExe)).toString();  // 20261031 ZJH 缺键交空串
}

// 20261031 ZJH 写姊妹训练程序的路径
void AppSettings::setTrainSisterExe(const QString& strExe) {
    // 20261031 ZJH 写进 train/sisterExe 键
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp).setValue(QLatin1String(kKeyTrainExe), strExe);
}

// 20261031 ZJH 读训练机共享目录，缺键为空串
QString AppSettings::trainSharedRoot() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);  // 20261031 ZJH 四参构造，格式口径同 autoStart
    return settings.value(QLatin1String(kKeyTrainShare)).toString();  // 20261031 ZJH 缺键交空串
}

// 20261031 ZJH 写训练机共享目录
void AppSettings::setTrainSharedRoot(const QString& strDir) {
    // 20261031 ZJH 写进 train/sharedRoot 键
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp).setValue(QLatin1String(kKeyTrainShare), strDir);
}

// 20261031 ZJH 读训练在哪：只认 local，别的一律当训练机（shared）
QString AppSettings::trainWhere() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);  // 20261031 ZJH 四参构造，格式口径同 autoStart
    // 20261027 ZJH 只认 local；别的（含没设、手改坏）一律训练机
    return settings.value(QLatin1String(kKeyTrainWhere)).toString() == QLatin1String("local") ? QStringLiteral("local") : QStringLiteral("shared");
}

// 20261031 ZJH 写训练在哪的原值
void AppSettings::setTrainWhere(const QString& strWhere) {
    // 20261031 ZJH 写进 train/where 键
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp).setValue(QLatin1String(kKeyTrainWhere), strWhere);
}

// 20261031 ZJH 读上一次用的图集目录，缺键为空串
QString AppSettings::imageSetDir() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);  // 20261031 ZJH 四参构造，格式口径同 autoStart
    return settings.value(QLatin1String(kKeyImageSetDir)).toString();  // 20261031 ZJH 缺键交空串
}

// 20261031 ZJH 写上一次用的图集目录
void AppSettings::setImageSetDir(const QString& strDir) {
    // 20261031 ZJH 临时设置对象，写进 imageSet/lastDir 键后析构落盘
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp)
        .setValue(QLatin1String(kKeyImageSetDir), strDir);
}

// 20261031 ZJH 读改参后是否自动运行到此，缺键为开
bool AppSettings::autoRunOnChange() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);  // 20261031 ZJH 四参构造，格式口径同 autoStart
    return settings.value(QLatin1String(kKeyAutoRunOnChange), true).toBool();   // 缺省开（D3）
}

// 20261031 ZJH 写改参后是否自动运行到此
void AppSettings::setAutoRunOnChange(bool bEnabled) {
    // 20261031 ZJH 临时设置对象，写进 setup/autoRunOnChange 键后析构落盘
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp)
        .setValue(QLatin1String(kKeyAutoRunOnChange), bEnabled);
}
// 20261031 ZJH 读首次运行引导看过没有，缺键为没看过
bool AppSettings::firstRunDone() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);  // 20261031 ZJH 四参构造，格式口径同 autoStart
    return settings.value(QLatin1String(kKeyFirstRunDone), false).toBool();   // 缺省假：第一次打开要看引导
}

// 20261031 ZJH 写首次运行引导看过没有
void AppSettings::setFirstRunDone(bool bDone) {
    // 20261031 ZJH 写进 app/firstRunDone 键
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp).setValue(QLatin1String(kKeyFirstRunDone), bDone);
}

}
