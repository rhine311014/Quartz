#include "AppSettings.h"
#include <QSettings>
namespace quartz::ui {
// 20260909 ZJH 与 Theme.cpp 同一组织/应用名：注册表落在 HKCU\Software\Quartz\Quartz 下，键里的 "/" 成为子键
// （run 子键、autoStart 值），与 ui/theme 并列，方便现场人员手改
QString AppSettings::s_strOrg = QStringLiteral("Quartz");
QString AppSettings::s_strApp = QStringLiteral("Quartz");
namespace {
constexpr const char* kKeyAutoStart = "run/autoStart";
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
}
bool AppSettings::autoStart() {
    // 20260909 ZJH 用四参构造并显式传 QSettings::defaultFormat()：两参构造在 Qt 6 里写死 NativeFormat（Windows 注册表），
    // 测试里 setDefaultFormat(IniFormat)+setPath 对它不起作用、会把测试值写进真实注册表（TestAppSettings 首版踩坑）；
    // 生产缺省 defaultFormat 仍是 Native，行为不变
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);
    // 20260909 ZJH 缺键 → true：老安装没有这个键时行为与从前一致（开机自动运行）；值存在时按 QVariant::toBool
    // （注册表里是字符串 "true"/"false"，toBool 认 "true"/"1"）
    return settings.value(QLatin1String(kKeyAutoStart), true).toBool();
}
void AppSettings::setAutoStart(bool bEnabled) {
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp).setValue(QLatin1String(kKeyAutoStart), bEnabled);   // 同 autoStart() 的格式口径
}
QString AppSettings::viewEngine() {
    // 20260913 ZJH 格式口径同 autoStart()（四参构造 + defaultFormat），理由见那里的注释。
    // 缺键 → "halcon"：老安装与新安装都从久经验证的那条路径开始
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);
    return settings.value(QLatin1String(kKeyViewEngine), QStringLiteral("halcon")).toString();
}
void AppSettings::setViewEngine(const QString& strEngine) {
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp).setValue(QLatin1String(kKeyViewEngine), strEngine);
}
// 20260925 ZJH B6：闲置降权的两个键。四参构造的理由同本文件其余几处
bool AppSettings::idleLogoutEnabled() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);
    return settings.value(QLatin1String(kKeyIdleLogout), false).toBool();   // 缺键 → 关（Ruling B6）
}
void AppSettings::setIdleLogoutEnabled(bool bEnabled) {
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp).setValue(QLatin1String(kKeyIdleLogout), bEnabled);
}
int AppSettings::idleLogoutMinutes() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);
    bool bOk = false;
    const int nMinutes = settings.value(QLatin1String(kKeyIdleMinutes), 15).toInt(&bOk);
    if (!bOk) return 15;                    // 被手改成认不出的字符串：回缺省
    return qBound(1, nMinutes, 240);        // 钳住：见头文件
}
void AppSettings::setIdleLogoutMinutes(int nMinutes) {
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp).setValue(QLatin1String(kKeyIdleMinutes), qBound(1, nMinutes, 240));
}
QString AppSettings::language() {
    // 20260929 ZJH P6a：缺键 → "zh"（老安装与新安装都是中文）；格式口径同 autoStart()。认不出的值不在这里回落（i18n::normalized 管）
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);
    return settings.value(QLatin1String(kKeyLanguage), QStringLiteral("zh")).toString();
}
void AppSettings::setLanguage(const QString& strCode) {
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp).setValue(QLatin1String(kKeyLanguage), strCode);
}
QStringList AppSettings::weakPasswordLaterUsers() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);
    return settings.value(QLatin1String(kKeyWeakPwdLater)).toStringList();   // 缺键 → 空表
}
void AppSettings::setWeakPasswordLaterUsers(const QStringList& lstUsers) {
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp).setValue(QLatin1String(kKeyWeakPwdLater), lstUsers);
}

void AppSettings::setSettingsScope(const QString& strOrg, const QString& strApp) {
    s_strOrg = strOrg;
    s_strApp = strApp;
}

QString AppSettings::startupMode() {
    // 20260914 ZJH 四参构造，理由同本文件其余几处：两参构造在 Qt 6 里写死 NativeFormat，测试隔离不了
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);
    // 20260914 ZJH 缺省空串（不是 "run"）：空串与"手改成一个认不出的名字"在 AppMode 那边走同一支回落，
    // 这里替它猜一个缺省反而会让"从没存过"和"存过 run"两种情形分不开
    return settings.value(QLatin1String(kKeyStartupMode)).toString();
}

void AppSettings::setStartupMode(const QString& strMode) {
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp)
        .setValue(QLatin1String(kKeyStartupMode), strMode);
}

QString AppSettings::screenLayoutJson() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);
    return settings.value(QLatin1String(kKeyScreenLayout)).toString();
}

void AppSettings::setScreenLayoutJson(const QString& strJson) {
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp)
        .setValue(QLatin1String(kKeyScreenLayout), strJson);
}

QString AppSettings::trainSisterExe() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);
    return settings.value(QLatin1String(kKeyTrainExe)).toString();
}

void AppSettings::setTrainSisterExe(const QString& strExe) {
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp).setValue(QLatin1String(kKeyTrainExe), strExe);
}

QString AppSettings::trainSharedRoot() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);
    return settings.value(QLatin1String(kKeyTrainShare)).toString();
}

void AppSettings::setTrainSharedRoot(const QString& strDir) {
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp).setValue(QLatin1String(kKeyTrainShare), strDir);
}

QString AppSettings::trainWhere() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);
    // 20261027 ZJH 只认 local；别的（含没设、手改坏）一律训练机
    return settings.value(QLatin1String(kKeyTrainWhere)).toString() == QLatin1String("local") ? QStringLiteral("local") : QStringLiteral("shared");
}

void AppSettings::setTrainWhere(const QString& strWhere) {
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp).setValue(QLatin1String(kKeyTrainWhere), strWhere);
}

QString AppSettings::imageSetDir() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);
    return settings.value(QLatin1String(kKeyImageSetDir)).toString();
}

void AppSettings::setImageSetDir(const QString& strDir) {
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp)
        .setValue(QLatin1String(kKeyImageSetDir), strDir);
}

bool AppSettings::autoRunOnChange() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);
    return settings.value(QLatin1String(kKeyAutoRunOnChange), true).toBool();   // 缺省开（D3）
}

void AppSettings::setAutoRunOnChange(bool bEnabled) {
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp)
        .setValue(QLatin1String(kKeyAutoRunOnChange), bEnabled);
}
bool AppSettings::firstRunDone() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);
    return settings.value(QLatin1String(kKeyFirstRunDone), false).toBool();   // 缺省假：第一次打开要看引导
}

void AppSettings::setFirstRunDone(bool bDone) {
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp).setValue(QLatin1String(kKeyFirstRunDone), bDone);
}

}
