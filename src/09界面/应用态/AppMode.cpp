#include "AppMode.h"

#include "AppSettings.h"

namespace quartz::ui {

namespace {
// 20260914 ZJH 落盘用的态名。小写、稳定，不随枚举顺序变——同 AppSettings::viewEngine 的既有口径
constexpr const char* kNameRun = "run";
constexpr const char* kNameSetup = "setup";
}   // namespace

AppMode& AppMode::instance() {
    // 20260914 ZJH 函数内 static：构造顺序由第一次调用决定，不依赖翻译单元的初始化次序（同 Theme::instance）
    static AppMode s_instance;
    return s_instance;
}

const char* AppMode::modeName(Mode mode) {
    return mode == Mode::Setup ? kNameSetup : kNameRun;
}

bool AppMode::modeFromName(const QString& strName, Mode* pOut) {
    // 20260914 ZJH 大小写不敏感：配置文件可能是历史版本写的，或者用户手改过（同 Theme::themeKindFromName）
    const QString strLower = strName.trimmed().toLower();
    if (strLower == QLatin1String(kNameRun))   { if (pOut) *pOut = Mode::Run;   return true; }
    if (strLower == QLatin1String(kNameSetup)) { if (pOut) *pOut = Mode::Setup; return true; }
    return false;   // 20260914 ZJH 认不出：交给调用方决定回落到哪一档，本函数不替它选
}

void AppMode::setMode(Mode mode) {
    if (m_mode == mode) return;   // 见头文件：设成原值不许触发布局重排，否则用户正在填的输入框会失焦
    m_mode = mode;
    // 20260914 ZJH 先落盘再发信号：槽里若崩了（或者干脆退出了程序），用户这一次的选择也已经存住了
    AppSettings::setStartupMode(QString::fromLatin1(modeName(mode)));
    emit modeChanged(m_mode);
}

void AppMode::forceMode(Mode mode) {
    if (m_mode == mode) return;   // 同 setMode：设成原值不许触发布局重排
    m_mode = mode;
    // 20260925 ZJH 不调 setStartupMode：理由见头文件（不擦工程师存的偏好）
    emit modeChanged(m_mode);
}

void AppMode::setBusy(bool bBusy, const QString& strWhat) {
    // 20260914 ZJH 文案也算状态的一部分：同样是"忙"，从「换型中：方案 3」变成「换型中：方案 5」
    // 也得让界面跟着换那句话，所以不能只比 bBusy
    if (m_bBusy == bBusy && m_strBusyWhat == strWhat) return;
    m_bBusy = bBusy;
    m_strBusyWhat = strWhat;
    emit busyChanged(m_bBusy, m_strBusyWhat);
}

AppMode::Mode AppMode::loadStartupMode() {
    // 20260914 ZJH 设计 §3.2：autoStart 为真时恒 Run，且**不擦**存的值（理由见头文件）
    if (AppSettings::autoStart()) return Mode::Run;
    Mode mode = Mode::Run;
    if (!modeFromName(AppSettings::startupMode(), &mode)) {
        // 20260914 ZJH 键不存在（第一次启动）或值非法（配置被手改成认不出的名字）都落到这里。
        // 回落 Run 而不是 Setup：Run 是"只看不改"的那一态，对一台不知道自己该是什么样的机器，
        // 少给能力比多给安全（同 Theme::applyFromSettings 对坏值回落 Dark 的既有口径）
        return Mode::Run;
    }
    return mode;
}

}
