#include "Theme.h"
#include <QApplication>
#include <QCoreApplication>
#include <QEvent>       // 20261022 ZJH 界面 P1-f：顶层窗口显示时套标题栏深浅
#include <QWidget>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX        // 20261022 ZJH 不让 windows.h 的 min / max 宏撞 std::min / std::max
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>    // 20261022 ZJH 界面 P1-f：DwmSetWindowAttribute（运行时从 dwmapi.dll 取，不加链接库）
#endif
#include <QPalette>
#include <QSettings>

namespace quartz::ui {

// 20260906 ZJH 缺省作用域 "Quartz"/"Quartz"：正式运行时的用户设置落在这里；测试用 setSettingsScope 换成
// 临时作用域，避免每次跑测试都把开发机上真实用户的主题选择改掉
QString Theme::s_strOrg = QStringLiteral("Quartz");
QString Theme::s_strApp = QStringLiteral("Quartz");

namespace {

// 20260906 ZJH ui/theme 设置键存的字符串值只有这两个合法取值；两个方向（枚举<->字符串）的转换都收在这一处，
// 避免同一个拼写在多个文件里各写一遍、以后改名漏改
constexpr const char* kThemeNameDark = "dark";
constexpr const char* kThemeNameLight = "light";
constexpr const char* kSettingsKeyTheme = "ui/theme";

}   // namespace

// ============================================================================
// 令牌表：颜色值照 U1 设计 §4 表逐条填，字段顺序跟 ThemeTokens 声明顺序一致方便肉眼核对不漏项。
// 这是全项目唯一允许出现颜色十六进制字面量的地方——buildStyleSheet 和其它任何界面代码都只准读 ThemeTokens
// 的字段，不准自己再写一遍 "#xxxxxx"，否则深浅切换时会漏改，颜色就和令牌表对不上
// ============================================================================

ThemeTokens darkTokens() {
    ThemeTokens t;
    t.kind = ThemeKind::Dark;
    t.colorBg = QColor(QStringLiteral("#151922"));
    t.colorPanel = QColor(QStringLiteral("#1C2230"));
    t.colorBorder = QColor(QStringLiteral("#2A3140"));
    t.colorText = QColor(QStringLiteral("#D6DBE6"));
    t.colorTextDim = QColor(QStringLiteral("#8FA4BF"));
    t.colorPrimary = QColor(QStringLiteral("#2B5FA8"));
    t.colorAccent = QColor(QStringLiteral("#4DA3FF"));
    t.colorOk = QColor(QStringLiteral("#0F7A3A"));
    t.colorNg = QColor(QStringLiteral("#A11F2B"));
    t.colorMissing = QColor(QStringLiteral("#B8860B"));
    // 20261022 ZJH 界面 P1-e（审核 V8）：选中改蓝（原 #FFB84D 琥珀）——原来选中与「超时 / 刚出了超时」共用这一种琥珀，两者对比 1.04、根本分不开；
    // 琥珀从此只表示警示（超时那几处改用 colorWarnText）。取强调色同值：选中、拉框、悬停描边都是「我正在看 / 正在动的这一个」
    t.colorSelected = QColor(QStringLiteral("#4DA3FF"));
    t.colorNodeAcquire = QColor(QStringLiteral("#2B5FA8"));
    t.colorNodeLocate = QColor(QStringLiteral("#6B46C1"));
    t.colorNodeMeasure = QColor(QStringLiteral("#0E8A8A"));
    t.colorNodeCode = QColor(QStringLiteral("#3B7A57"));
    t.colorNodeJudge = QColor(QStringLiteral("#C46A12"));
    t.colorNodeOther = QColor(QStringLiteral("#5B6B80"));
    t.colorImageBg = QColor(QStringLiteral("#0B0D12"));
    // 20261004 ZJH 画布：深色主题取原值（原来借图像区底色 + colorBorder 画网点），视觉不变
    t.colorCanvasBg = QColor(QStringLiteral("#0B0D12"));
    t.colorCanvasLine = QColor(QStringLiteral("#2A3140"));
    // 20261004 ZJH 图边描边：深色主题不画（全透明），深底与图像天然分得开；端口描边取原来借的图像区底色，视觉不变
    t.colorImageEdge = QColor(0, 0, 0, 0);
    t.colorPortStroke = QColor(QStringLiteral("#0B0D12"));
    t.colorScopeSolution = QColor(QStringLiteral("#8E99AD"));   // 20261024 ZJH P2-a5：小标「方案」（原型 --scope-p）
    t.colorScopeRecipe = QColor(QStringLiteral("#C79BFF"));     // 20261024 ZJH P2-a5：小标「配方」（原型 --scope-r）
    t.colorOnAccent = QColor(QStringLiteral("#FFFFFF"));   // 20260907 ZJH U1-b Task 2：彩底之上的文字色，深色主题也是纯白
    // 20260925 ZJH A5a：面板上的状态文字/细线。实算对面板 #1C2230：OK 7.97、NG 5.73、警示 8.88（均 ≥ 4.5）
    t.colorOkText = QColor(QStringLiteral("#3FCF8E"));
    t.colorNgText = QColor(QStringLiteral("#FF6B6B"));
    t.colorWarnText = QColor(QStringLiteral("#F2B84B"));
    // 20260925 ZJH B4：琥珀实心按钮。深色字压琥珀约 9:1
    t.colorWarnFill = QColor(QStringLiteral("#F2B84B"));
    t.colorOnWarn = QColor(QStringLiteral("#151922"));
    // 20260906 ZJH nRadiusPx/nSpacingPx/nFontPt/nTitleFontPt/nVerdictFontPt/strFontFamily 不赋值：
    // 两套主题这些尺寸字段本就同值（设计 §4：深浅只换颜色不换尺寸），用结构体默认成员初始值即可
    return t;
}

ThemeTokens lightTokens() {
    ThemeTokens t;
    t.kind = ThemeKind::Light;
    t.colorBg = QColor(QStringLiteral("#F4F6FA"));
    t.colorPanel = QColor(QStringLiteral("#FFFFFF"));
    t.colorBorder = QColor(QStringLiteral("#D9DFE8"));
    t.colorText = QColor(QStringLiteral("#1C2230"));
    t.colorTextDim = QColor(QStringLiteral("#5B6B80"));
    t.colorPrimary = QColor(QStringLiteral("#2B5FA8"));   // 20260906 ZJH 主色两套同值（设计 §4），故意和深色写一样的字面量
    t.colorAccent = QColor(QStringLiteral("#1F7FE0"));
    t.colorOk = QColor(QStringLiteral("#137A3B"));   // 20260925 ZJH A5a：原 #1A9B4B 上压白字只有 3.60:1，压暗到 5.42
    t.colorNg = QColor(QStringLiteral("#C62839"));
    t.colorMissing = QColor(QStringLiteral("#D9A300"));
    t.colorSelected = QColor(QStringLiteral("#1F7FE0"));   // 20261022 ZJH 界面 P1-e：选中改蓝（原 #E69A1A 琥珀），同深色主题那条的理由；取浅色强调色同值
    t.colorNodeAcquire = QColor(QStringLiteral("#2B5FA8"));
    t.colorNodeLocate = QColor(QStringLiteral("#6B46C1"));
    t.colorNodeMeasure = QColor(QStringLiteral("#0E8A8A"));
    t.colorNodeCode = QColor(QStringLiteral("#3B7A57"));
    t.colorNodeJudge = QColor(QStringLiteral("#C46A12"));
    t.colorNodeOther = QColor(QStringLiteral("#5B6B80"));
    // 20261004 ZJH 用户 10-04「要变浅」：原 #2A2F3A 深灰 → 浅灰。取值实算（WCAG）：对白面板 1.33、对页面底色 1.23
    // （空视图不至于看成一片空白）；叠加 OK 4.07、NG 4.19、强调色 3.05（HALCON 写字没有底衬）。
    // 两头都卡着：再深强调色掉到 3 以下（#D8DEE4 实算 2.996），再浅与白面板 / 页面底色分不开（低于用例门槛 1.3 / 1.2）
    t.colorImageBg = QColor(QStringLiteral("#DAE0E6"));
    // 20261004 ZJH 画布：浅灰底 + 灰网点 / 卡片描边。实算描边对画布 1.56、对白卡片 1.78；连线蓝对画布 3.59
    t.colorCanvasBg = QColor(QStringLiteral("#EDF0F4"));
    t.colorCanvasLine = QColor(QStringLiteral("#BAC3CF"));
    // 20261004 ZJH 图边描边（浅色主题才画）：对留白带 2.31、对白图 3.07——白底 / 背光图也看得出图到哪为止。
    // 端口描边取原来借的图像区底色 #2A2F3A，画布上的端口视觉不变
    t.colorImageEdge = QColor(QStringLiteral("#8A94A3"));
    t.colorPortStroke = QColor(QStringLiteral("#2A2F3A"));
    t.colorScopeSolution = QColor(QStringLiteral("#5F6B7E"));   // 20261024 ZJH P2-a5：小标「方案」（浅底上加深）
    t.colorScopeRecipe = QColor(QStringLiteral("#7B3FD6"));     // 20261024 ZJH P2-a5：小标「配方」（浅底上加深）
    t.colorOnAccent = QColor(QStringLiteral("#FFFFFF"));   // 20260907 ZJH U1-b Task 2：浅色主题下也是纯白（两套同值，见字段注释）
    // 20260925 ZJH A5a：面板上的状态文字/细线。实算对白底：OK 5.42、NG 5.58、警示 5.54（均 ≥ 4.5）
    t.colorOkText = QColor(QStringLiteral("#137A3B"));
    t.colorNgText = QColor(QStringLiteral("#C62839"));
    t.colorWarnText = QColor(QStringLiteral("#8A6100"));
    // 20260925 ZJH B4：琥珀实心按钮。近黑字压琥珀约 7:1
    t.colorWarnFill = QColor(QStringLiteral("#E6A21E"));
    t.colorOnWarn = QColor(QStringLiteral("#1C2230"));
    return t;
}

const char* themeKindName(ThemeKind kind) {
    // 20260906 ZJH 只有两个取值，三目直接返回；返回的是字符串字面量的地址（静态存储期，程序全程有效），
    // 调用方不用管释放，也不该把它当可写内存改
    return (kind == ThemeKind::Dark) ? kThemeNameDark : kThemeNameLight;
}

bool themeKindFromName(const QString& strName, ThemeKind* pOut) {
    // 20260906 ZJH 忽略大小写：QSettings 里可能是历史版本写的、或用户手改配置文件，大小写不保证统一
    const QString strLower = strName.toLower();
    if (strLower == QLatin1String(kThemeNameDark)) {
        if (pOut) *pOut = ThemeKind::Dark;   // 20260906 ZJH pOut 判空：调用方传 nullptr 时只想问"合不合法"，不必强制要输出
        return true;
    }
    if (strLower == QLatin1String(kThemeNameLight)) {
        if (pOut) *pOut = ThemeKind::Light;
        return true;
    }
    // 20260906 ZJH 非法名：不碰 *pOut，调用方必须按返回值 false 判断，不能假设输出参数被写过
    return false;
}

// ============================================================================
// Theme 单例
// ============================================================================

Theme& Theme::instance() {
    // 20260906 ZJH Meyers 单例：函数内 static 局部对象，C++11 起标准保证首次调用时的初始化线程安全；
    // 类头注释已写明本类只在主线程用，这里不需要再加锁
    static Theme s_instance;
    return s_instance;
}

void Theme::apply(ThemeKind kind) {
    // 20260906 ZJH kind 和当前相同也要重新生成并应用：调用方可能是在新建了一批控件之后想统一刷一遍样式，
    // 不能因为枚举值没变就提前 return 短路掉，那样新控件会停在 Qt 默认外观上
    m_tokens = (kind == ThemeKind::Dark) ? darkTokens() : lightTokens();

    // 20260906 ZJH 测试进程（TestMain.cpp）只起 QCoreApplication，没有 QApplication；qobject_cast 在类型
    // 不匹配时返回 nullptr（不抛异常），headless/测试场景据此安全跳过下面这两步——它们是 QApplication
    // （继承自 QGuiApplication）才具备的能力，QCoreApplication 没有 setStyleSheet/setPalette
    if (auto* pApp = qobject_cast<QApplication*>(QCoreApplication::instance())) {
        // 20261022 ZJH 界面 P1-f（审核 D3）：对话框的系统标题栏随主题深浅——原来一律是浅色标题栏，压在暗色主题上很割裂。
        // 不用 QStyleHints::setColorScheme：实机看过，它把 Windows 原生样式整个切到深色变体，勾选框画成「_|」、树的展开符号也变了
        // （这两样走原生样式、与我们的样式表叠在一起画坏）。只给顶层窗口设 DWM 的深色标题栏属性，控件的画法一点不动
        installTitleBarFollower();
        applyTitleBars(kind == ThemeKind::Dark);
        // 20261022 ZJH 界面 P1-a（审核 V1）：正文字体走应用字体而不是样式表——样式表里的字号会压掉控件自己的 setFont。
        // 先设字体再设样式表：设样式表时各控件重新 polish，拿到的就是新的应用字体
        pApp->setFont(appFont(m_tokens));
        // 20260906 ZJH QSS 覆盖大多数自绘/常规控件的外观
        pApp->setStyleSheet(buildStyleSheet(m_tokens));

        // 20260906 ZJH QPalette 兜底：部分原生绘制的控件片段（如某些系统对话框按钮、未命中 QSS 选择器的角色）
        // 仍然读 QPalette 取色，两条腿走路才不会露出没换肤的 Qt 默认灰
        QPalette pal = pApp->palette();
        pal.setColor(QPalette::Window, m_tokens.colorBg);
        pal.setColor(QPalette::WindowText, m_tokens.colorText);
        pal.setColor(QPalette::Base, m_tokens.colorPanel);
        // 20260907 ZJH 终审 Ruling 23：交替行底色。这一句只管**没被样式表接管**的原生绘制路径；被 QSS 设过
        // background-color 的那些表（PropertyPanel/StatsPanel 都开了 setAlternatingRowColors）另需 QSS 里的
        // alternate-background-color，见 buildStyleSheet 的 QTableWidget/QTreeWidget/QListWidget 段。两处取值同源
        pal.setColor(QPalette::AlternateBase, m_tokens.colorBg);
        pal.setColor(QPalette::Text, m_tokens.colorText);
        pal.setColor(QPalette::Button, m_tokens.colorPanel);
        pal.setColor(QPalette::ButtonText, m_tokens.colorText);
        pal.setColor(QPalette::Highlight, m_tokens.colorPrimary);
        // 20260907 ZJH T5 终审 I1：原 m_tokens.colorText 在浅色主题下是近黑字（约 #1C2230），压在 colorPrimary
        // 这块中等亮度蓝底（两套主题同值 #2B5FA8）上对比度约 2.4:1，选中行文字几乎读不出来。两套主题选中底色
        // 相同，白色是唯一在深浅两套主题下都读得清的写法——同 QTabBar::tab:selected（本文件靠下一带）与
        // RailBar.cpp 告警行白字同一条道理。U1-b Task 2：这三处字面量收拢进 colorOnAccent 令牌，改引它
        pal.setColor(QPalette::HighlightedText, m_tokens.colorOnAccent);
        pal.setColor(QPalette::ToolTipBase, m_tokens.colorPanel);
        pal.setColor(QPalette::ToolTipText, m_tokens.colorText);
        pal.setColor(QPalette::PlaceholderText, m_tokens.colorTextDim);
        // 20260906 ZJH Disabled 组：禁用态三个最常显形的角色（窗口文字/普通文字/按钮文字）统一用次要文字色，
        // 只设一个很容易漏掉另外两个在某个控件上仍显示成默认黑/白的情况
        pal.setColor(QPalette::Disabled, QPalette::WindowText, m_tokens.colorTextDim);
        pal.setColor(QPalette::Disabled, QPalette::Text, m_tokens.colorTextDim);
        pal.setColor(QPalette::Disabled, QPalette::ButtonText, m_tokens.colorTextDim);
        pApp->setPalette(pal);
    }

    // 20260906 ZJH 设置持久化：不管有没有 QApplication 都要写——headless/测试进程一样需要"记住上次选择"，
    // 下次 applyFromSettings 才读得到
    // 20260914 ZJH M0（缺口存档 U-09）：改四参构造并显式传 QSettings::defaultFormat()，与 AppSettings 同一口径。
    // 两参构造在 Qt 6 里**写死 NativeFormat**（Windows 上是注册表），测试里的
    // setDefaultFormat(IniFormat)+setPath 对它一概不起作用——于是一跑主题相关的用例就把测试值写进使用者
    // 真实的注册表，还读不回来（读的那一侧若用了四参就落在 ini 上，两边各说各话）。生产环境 defaultFormat
    // 缺省仍是 Native，行为一个字节都不变
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp)
        .setValue(QLatin1String(kSettingsKeyTheme), QString::fromLatin1(themeKindName(kind)));

    emit changed(m_tokens);
}

void Theme::applyFromSettings() {
    // 20260906 ZJH 缺省 Dark：键不存在（第一次启动、从没 apply 过）或值非法（配置文件被手改成认不出的名字）
    // 都要落到这一支，不能让界面因为一个坏配置值而起不来
    // 20260914 ZJH M0（U-09）：四参构造，理由同 apply() 里那一处——两参构造写死 NativeFormat，测试隔离不了
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);
    const QString strValue = settings.value(QLatin1String(kSettingsKeyTheme)).toString();
    ThemeKind kind = ThemeKind::Dark;
    if (!themeKindFromName(strValue, &kind)) {
        kind = ThemeKind::Dark;
    }
    apply(kind);
}

void Theme::toggle() {
    // 20260906 ZJH 只有两个取值，直接取反；apply 内部会重新写设置、发 changed 信号，这里不用重复做
    apply((m_tokens.kind == ThemeKind::Dark) ? ThemeKind::Light : ThemeKind::Dark);
}

void Theme::setSettingsScope(const QString& strOrg, const QString& strApp) {
    // 20260906 ZJH 测试专用：把后续 QSettings 的组织名/应用名换成调用方指定的作用域（通常是临时目录+专用组织名），
    // 不影响开发机上真实的 "Quartz"/"Quartz" 用户设置
    s_strOrg = strOrg;
    s_strApp = strApp;
}

// ============================================================================
// ============================================================================ 20261022 ZJH 界面 P1-f：标题栏随主题深浅
namespace {

// 20261022 ZJH 给一个顶层窗口设 DWM 深色标题栏属性（Windows 10 20H1 起是 20 号属性，更早的 Windows 10 是 19 号）；非 Windows 什么都不做
void setTitleBarDark(QWidget* pWindow, bool bDark) {
#ifdef Q_OS_WIN
    using DwmSetFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);   // 20261022 ZJH DwmSetWindowAttribute 的签名
    // 20261022 ZJH 运行时取一次（dwmapi.dll 是系统自带的，取不到就当没有这个功能、什么都不做）
    static const DwmSetFn s_fnSet = [] {
        HMODULE hDwm = ::LoadLibraryW(L"dwmapi.dll");   // 20261022 ZJH 进程内常驻（系统 DLL，不卸）
        return hDwm ? reinterpret_cast<DwmSetFn>(::GetProcAddress(hDwm, "DwmSetWindowAttribute")) : nullptr;
    }();
    if (!s_fnSet || !pWindow || !pWindow->isWindow()) return;          // 20261022 ZJH 没有这个函数 / 不是顶层窗口：不做
    if (!pWindow->testAttribute(Qt::WA_WState_Created)) return;        // 20261022 ZJH 原生窗口还没建：不为了它提前建（显示时会再来）
    const BOOL bValue = bDark ? TRUE : FALSE;                          // 20261022 ZJH 深 / 浅
    HWND hWnd = reinterpret_cast<HWND>(pWindow->winId());              // 20261022 ZJH 原生句柄（已建，不会触发新建）
    if (FAILED(s_fnSet(hWnd, 20, &bValue, sizeof(bValue)))) s_fnSet(hWnd, 19, &bValue, sizeof(bValue));   // 20261022 ZJH 20 号不认（老 Windows 10）退 19 号
#else
    Q_UNUSED(pWindow);
    Q_UNUSED(bDark);
#endif
}

// 20261022 ZJH 应用级事件过滤：任何顶层窗口显示的那一刻，按当前主题套一次标题栏深浅（对话框都是用到时才建、才显示）
class TitleBarFollower : public QObject {
public:
    using QObject::QObject;
protected:
    bool eventFilter(QObject* pObj, QEvent* pEvent) override {
        // 20261022 ZJH 先比事件类型（最便宜）：原生窗口刚建好（WinIdChange，显示之前，标题栏一出来就是对的）与显示的那一刻（兜底）
        const QEvent::Type eType = pEvent->type();
        if ((eType == QEvent::WinIdChange || eType == QEvent::Show) && pObj->isWidgetType()) {
            auto* pWidget = static_cast<QWidget*>(pObj);
            if (pWidget->isWindow()) setTitleBarDark(pWidget, Theme::instance().current() == ThemeKind::Dark);   // 20261022 ZJH 顶层窗口
        }
        return false;   // 20261022 ZJH 不吞事件
    }
};

}  // namespace

void Theme::installTitleBarFollower() {
    static bool s_bInstalled = false;   // 20261022 ZJH 只装一次（apply 每次切主题都会调）
    if (s_bInstalled) return;
    auto* pApp = qobject_cast<QApplication*>(QCoreApplication::instance());
    if (!pApp) return;   // 20261022 ZJH 没有 QApplication（测试进程）：不装
    pApp->installEventFilter(new TitleBarFollower(pApp));   // 20261022 ZJH 以应用为父，随应用析构
    s_bInstalled = true;
}

void Theme::applyTitleBars(bool bDark) {
    if (!qobject_cast<QApplication*>(QCoreApplication::instance())) return;   // 20261022 ZJH 测试进程：没有顶层窗口
    for (QWidget* pTop : QApplication::topLevelWidgets()) {   // 20261022 ZJH 此刻已有的顶层窗口（切主题时开着的对话框跟着变）
        if (pTop->isVisible()) setTitleBarDark(pTop, bDark);
    }
}

// 20261022 ZJH 界面 P1-a（审核 V1）：正文字体——字族与字号取令牌。纯函数（只构造 QFont 值），测试可以直接调
QFont Theme::appFont(const ThemeTokens& t) {
    QFont f(t.strFontFamily);     // 20261022 ZJH 字族：微软雅黑 UI（中英混排都用它）
    f.setPointSize(t.nFontPt);    // 20261022 ZJH 正文字号（10pt）；标题、大数在各控件上按它放大
    return f;                     // 20261022 ZJH 交给 QApplication::setFont
}

// QSS 生成：纯静态函数，只读 t，不碰任何全局状态，测试可以脱离 QApplication 直接调。
// 逐段拼接，每段只负责一类控件；每一处颜色值都写 t.colorXxx.name()，绝不在这里出现十六进制颜色字面量——
// 深浅切换只靠传入不同的 t，这个函数本身对深浅无感知
// ============================================================================

QString Theme::buildStyleSheet(const ThemeTokens& t) {
    QString str;

    // ---- QWidget 基底：整个界面默认的底色、文字色，其余控件段都是在此之上叠加差异 ----
    // 20261022 ZJH 界面 P1-a（审核 V1）：这里**不再写 font-family / font-size**。样式表里的字体属性一旦命中控件，
    // 就压过控件自己 setFont() 设的字号（Qt 在 polish 时用样式表的字体覆盖）——原来一条 QWidget{font-size:10pt}
    // 把全程序 28pt 大数、16pt 标题、界面设计器的「字号」属性统统打回 10pt。正文字体改由 Theme::apply 设成应用字体
    // （appFont），各控件再在它之上放大缩小才生效；要按选择器改字号的（QLabel#title）照旧写在各自的段里
    str += QStringLiteral(
        "QWidget {"
        "  background-color: %1;"
        "  color: %2;"
        "}"
    ).arg(t.colorBg.name(), t.colorText.name());

    // ---- QMainWindow::separator：主窗口内可拖拽的分隔条 ----
    str += QStringLiteral(
        "QMainWindow::separator {"
        "  background-color: %1;"
        "  width: 2px;"
        "  height: 2px;"
        "}"
    ).arg(t.colorBorder.name());

    // ---- QPushButton 四态：底色/边框/圆角 + hover 强调描边 + pressed/checked 主色 + disabled 次文字色 ----
    str += QStringLiteral(
        "QPushButton {"
        "  background-color: %1;"
        "  color: %2;"
        "  border: 1px solid %3;"
        "  border-radius: %4px;"
        "  padding: %5px %6px;"
        "}"
        "QPushButton:hover {"
        "  border: 1px solid %7;"
        "}"
        "QPushButton:pressed {"
        "  background-color: %8;"
        "}"
        "QPushButton:checked {"
        "  background-color: %8;"
        "}"
        // 20260925 ZJH B4：禁用态挪到本段末尾（见下面那条注释），这里不再写
        // 20260907 ZJH U1-b Task 4：EditorToolBar「应用到运行」高亮态——setApplyPending(true) 内部
        // setProperty("primary", true) + style()->unpolish/polish 触发这条属性选择器。只在链尾追加 %10
        // （colorOnAccent）这一个新占位，不改前面 %1-%9 的既有编号（Task 2 评审核过这一点）；background-color/
        // border-color 复用已存在的 %8（colorPrimary，QPushButton:pressed/:checked 也是它），不必再引入新占位
        "QPushButton[primary=\"true\"] {"
        "  background-color: %8;"
        "  color: %10;"
        "  border-color: %8;"
        "}"
        // 20260925 ZJH B4：对话框里的缺省按钮（「确定」、消息框的缺省键）一律主色——
        // 「按回车会做什么」一眼看得出，也不用每个对话框各自标一遍
        "QDialog QPushButton:default {"
        "  background-color: %8;"
        "  color: %10;"
        "  border-color: %8;"
        "}"
        // 20260925 ZJH B4：琥珀档——现在不是在正常检测（预览停检）。与主色分开，不再和一个普通选中段长得一样
        "QPushButton[tone=\"warn\"] {"
        "  background-color: %11;"
        "  color: %12;"
        "  border-color: %11;"
        "}"
        // 20260925 ZJH B4：**禁用态写在全部属性规则之后**，并且对主色 / 琥珀 / 缺省按钮逐一写一遍。
        // 原先它排在 [primary] 前面、两者特异度相同，于是后写的主色规则赢——禁用的主按钮照样蓝底白字，看着能点。
        // 透明底 + 虚线框 + 次要字色：和实心的普通按钮一眼分得开（原先只改字色，禁用键与次按钮几乎一样）
        "QPushButton:disabled, QPushButton[primary=\"true\"]:disabled, QPushButton[tone=\"warn\"]:disabled,"
        " QDialog QPushButton:default:disabled {"
        "  background-color: transparent;"
        "  color: %9;"
        "  border: 1px dashed %3;"
        "}"
    ).arg(t.colorPanel.name()).arg(t.colorText.name()).arg(t.colorBorder.name())
     .arg(t.nRadiusPx).arg(t.nSpacingPx / 2).arg(t.nSpacingPx)
     .arg(t.colorAccent.name()).arg(t.colorPrimary.name()).arg(t.colorTextDim.name())
     .arg(t.colorOnAccent.name()).arg(t.colorWarnFill.name()).arg(t.colorOnWarn.name());

    // ---- QToolButton：工具条按钮，默认透明底，hover/pressed/checked 时才显形 ----
    str += QStringLiteral(
        "QToolButton {"
        "  background-color: transparent;"
        "  color: %1;"
        "  border: 1px solid transparent;"
        "  border-radius: %2px;"
        "  padding: %3px;"
        "}"
        "QToolButton:hover {"
        "  background-color: %4;"
        "  border: 1px solid %5;"
        "}"
        "QToolButton:pressed, QToolButton:checked {"
        "  background-color: %6;"
        "}"
        "QToolButton:disabled {"
        "  color: %7;"
        "}"
    ).arg(t.colorText.name()).arg(t.nRadiusPx).arg(t.nSpacingPx / 2)
     .arg(t.colorPanel.name()).arg(t.colorAccent.name()).arg(t.colorPrimary.name())
     .arg(t.colorTextDim.name());

    // ---- 输入框三种 + QComboBox（含下拉按钮）：面板底、边框、圆角，focus 时强调色描边 ----
    str += QStringLiteral(
        "QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox {"
        "  background-color: %1;"
        "  color: %2;"
        "  border: 1px solid %3;"
        "  border-radius: %4px;"
        "  padding: %5px;"
        "}"
        "QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus {"
        "  border: 1px solid %6;"
        "}"
        "QLineEdit:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled, QComboBox:disabled {"
        "  color: %7;"
        "}"
        // 20260927 ZJH ① 截图发现：勾选框 / 单选框原先没有禁用态规则，基底规则的主文字色盖过了调色板的禁用色，
        // 禁用的勾选框看着和能点的一样（存储设置里「NG 仍然全存」只在抽样模式可用，截图上却是亮的）。与输入框同一口径：禁用即次要字色
        "QCheckBox:disabled, QRadioButton:disabled {"
        "  color: %7;"
        "}"
        // 20261012 ZJH Q5-T6：取样 / 一键调优刚写过的参数（属性面板给编辑器贴 tuned，3 秒）：强调色描边与字；区域行是复合控件，摘要标签跟着变色
        "QLineEdit[tuned=\"true\"], QSpinBox[tuned=\"true\"], QDoubleSpinBox[tuned=\"true\"], QComboBox[tuned=\"true\"] {"
        "  border: 1px solid %6;"
        "  color: %6;"
        "}"
        // 20261012 ZJH Q5 评审 B-5：区域行摘要标签的规则只管属性面板（树里的编辑器）——工作区页签本体也带 tuned，放开会把页签里的数字
        // 染上色，而后代选择器只在子控件重新套样式时求值，到期摘了描边、数字还是蓝的
        "QCheckBox[tuned=\"true\"], QTreeWidget QWidget[tuned=\"true\"] QLabel {"
        "  color: %6;"
        "}"
        // 20261020 ZJH Q15b：通讯页参数的单项校验着色（插件 validate 报的级别）：错误红框、警告琥珀框；颜色是信号本身的含义，不跟主题（同页脚出错的红）
        // 20261022 ZJH 界面 P1-e（审核 V8）：红框 / 琥珀框改取主题的 NG 文字色（%8）与警示文字色（%9）——原来写死 #d9534f / #d29922，与别处的红、琥珀不是一套
        "QLineEdit[commLevel=\"error\"], QSpinBox[commLevel=\"error\"], QDoubleSpinBox[commLevel=\"error\"], QComboBox[commLevel=\"error\"] {"
        "  border: 1px solid %8;"
        "}"
        "QLineEdit[commLevel=\"warning\"], QSpinBox[commLevel=\"warning\"], QDoubleSpinBox[commLevel=\"warning\"], QComboBox[commLevel=\"warning\"] {"
        "  border: 1px solid %9;"
        "}"
        // 20261020 ZJH Q15b 评审 B-M4：参数树里的勾选框没有文字，着色要落在勾选框本身
        "QCheckBox[commLevel=\"error\"]::indicator {"
        "  border: 1px solid %8;"
        "}"
        "QCheckBox[commLevel=\"warning\"]::indicator {"
        "  border: 1px solid %9;"
        "}"
        "QComboBox::drop-down {"
        "  border: none;"
        "  width: 20px;"
        "}"
        "QComboBox::down-arrow {"
        "  width: 8px;"
        "  height: 8px;"
        "}"
    ).arg(t.colorPanel.name()).arg(t.colorText.name()).arg(t.colorBorder.name())
     .arg(t.nRadiusPx).arg(t.nSpacingPx / 2).arg(t.colorAccent.name()).arg(t.colorTextDim.name())
     .arg(t.colorNgText.name()).arg(t.colorWarnText.name());   // 20261022 ZJH 界面 P1-e：%8 NG 文字色、%9 警示文字色

    // ---- QComboBox 下拉弹出列表：独立顶层窗口，不受 QWidget 基底规则限制，要单独给底色/文字/边框 ----
    str += QStringLiteral(
        "QComboBox QAbstractItemView {"
        "  background-color: %1;"
        "  color: %2;"
        "  border: 1px solid %3;"
        "  outline: none;"
        "  selection-background-color: %4;"
        "}"
    ).arg(t.colorPanel.name()).arg(t.colorText.name()).arg(t.colorBorder.name()).arg(t.colorPrimary.name());

    // ---- QTabWidget/QTabBar：未选中用面板色、选中用主色底；主色两套主题同值，选中态文字用 colorOnAccent
    // （彩底之上的文字色，两套都白，U1-b Task 2 收拢进令牌表），圆角只留上沿贴合"贴纸"观感 ----
    str += QStringLiteral(
        "QTabWidget::pane {"
        "  background-color: %1;"
        "  border: 1px solid %2;"
        "  border-radius: %3px;"
        "  top: -1px;"
        "}"
        "QTabBar::tab {"
        "  background-color: %1;"
        "  color: %4;"
        "  border: 1px solid %2;"
        "  border-top-left-radius: %3px;"
        "  border-top-right-radius: %3px;"
        "  padding: %5px %6px;"
        "}"
        "QTabBar::tab:selected {"
        // 20260907 ZJH U1-b Task 2：原来这格是刻意写死的 "color: white" 字面量（colorPrimary 深浅两套主题
        // 取值相同、选中态背景两套主题都是同一块中等亮度蓝，此前令牌表没有"主色底专用文字色"字段）。
        // 现在改引 colorOnAccent（%9），视觉结果不变（两套令牌都是 #FFFFFF），只是把字面量收拢进令牌表
        "  background-color: %7;"
        "  color: %9;"
        "}"
        "QTabBar::tab:!selected:hover {"
        "  border: 1px solid %8;"
        "}"
    ).arg(t.colorPanel.name()).arg(t.colorBorder.name()).arg(t.nRadiusPx).arg(t.colorText.name())
     .arg(t.nSpacingPx / 2).arg(t.nSpacingPx).arg(t.colorPrimary.name()).arg(t.colorAccent.name())
     .arg(t.colorOnAccent.name());

    // ---- QTableWidget/QTreeWidget/QListWidget + 表头：面板底、网格线用边框色、选中用主色、表头加粗 ----
    str += QStringLiteral(
        "QTableWidget, QTreeWidget, QListWidget {"
        "  background-color: %1;"
        "  color: %2;"
        "  border: 1px solid %3;"
        "  gridline-color: %3;"
        // 20260907 ZJH 终审 Ruling 23（U1-a 遗留）：交替行底色必须在 QSS 里显式给出。上面 apply() 里那句
        // pal.setColor(QPalette::AlternateBase, colorBg) 只管原生绘制路径——一旦某个 QAbstractItemView 被
        // 样式表接管了 background-color，Qt 的 QSS 引擎就不再回落到调色板的 AlternateBase，而是用它自己的
        // 缺省值（实测浅色主题下是近黑），于是 PropertyPanel/StatsPanel 开了 setAlternatingRowColors(true)
        // 的那些表，隔行底色发黑、深色文字压在上面完全读不出来（深色主题因为底本来就深，看不出问题）。
        // 取 colorBg（%7）与调色板那一句同源同值，深浅两套都是"比面板底稍微区分一档"的那个令牌
        "  alternate-background-color: %7;"
        "}"
        // 20260907 ZJH T5 终审 I1 双保险：QPalette::HighlightedText 只覆盖原生绘制路径，QSS 的
        // color 属性优先级更高——不少这些控件的选中态实际吃的是这条规则而不是 QPalette，两处都要改，
        // 少一处就会出现"改了调色板、某个表格选中行字色却纹丝不动"的半修状态。U1-b Task 2：字面量改引 colorOnAccent（%6）
        "QTableWidget::item:selected, QTreeWidget::item:selected, QListWidget::item:selected {"
        "  background-color: %4;"
        "  color: %6;"
        "}"
        "QHeaderView::section {"
        "  background-color: %1;"
        "  color: %2;"
        "  border: 1px solid %3;"
        "  padding: %5px;"
        "  font-weight: bold;"
        "}"
    ).arg(t.colorPanel.name()).arg(t.colorText.name()).arg(t.colorBorder.name())
     .arg(t.colorPrimary.name()).arg(t.nSpacingPx / 2).arg(t.colorOnAccent.name())
     .arg(t.colorBg.name());   // 20260907 ZJH 终审 Ruling 23：%7 交替行底色，追加在链尾、已有 %1-%6 序号一个没动

    // ---- QScrollBar：细窄、把手用边框色描边、无箭头（add/sub-line 高宽清零 + 背景透明） ----
    str += QStringLiteral(
        "QScrollBar:vertical {"
        "  background-color: %1;"
        "  width: 10px;"
        "  margin: 0px;"
        "}"
        "QScrollBar::handle:vertical {"
        "  background-color: %2;"
        "  border: 1px solid %3;"
        "  border-radius: %4px;"
        "  min-height: 20px;"
        "}"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {"
        "  height: 0px;"
        "  background: none;"
        "  border: none;"
        "}"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {"
        "  background: none;"
        "}"
        "QScrollBar:horizontal {"
        "  background-color: %1;"
        "  height: 10px;"
        "  margin: 0px;"
        "}"
        "QScrollBar::handle:horizontal {"
        "  background-color: %2;"
        "  border: 1px solid %3;"
        "  border-radius: %4px;"
        "  min-width: 20px;"
        "}"
        "QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {"
        "  width: 0px;"
        "  background: none;"
        "  border: none;"
        "}"
        "QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {"
        "  background: none;"
        "}"
    ).arg(t.colorBg.name()).arg(t.colorPanel.name()).arg(t.colorBorder.name()).arg(qMax(2, t.nRadiusPx / 2));

    // ---- QToolTip：面板底、边框 ----
    str += QStringLiteral(
        "QToolTip {"
        "  background-color: %1;"
        "  color: %2;"
        "  border: 1px solid %3;"
        "  padding: %4px;"
        "}"
    ).arg(t.colorPanel.name()).arg(t.colorText.name()).arg(t.colorBorder.name()).arg(t.nSpacingPx / 2);

    // ---- QSplitter::handle：边框色 ----
    str += QStringLiteral(
        "QSplitter::handle {"
        "  background-color: %1;"
        "}"
        "QSplitter::handle:horizontal {"
        "  width: 2px;"
        "}"
        "QSplitter::handle:vertical {"
        "  height: 2px;"
        "}"
    ).arg(t.colorBorder.name());

    // ---- QStatusBar：面板底、次文字色（状态栏一贯是次要信息），顶边框分隔正文 ----
    str += QStringLiteral(
        "QStatusBar {"
        "  background-color: %1;"
        "  color: %2;"
        "  border-top: 1px solid %3;"
        "}"
    ).arg(t.colorPanel.name()).arg(t.colorTextDim.name()).arg(t.colorBorder.name());

    // ---- QMenu：面板底、边框，选中项主色底 ----
    str += QStringLiteral(
        "QMenu {"
        "  background-color: %1;"
        "  color: %2;"
        "  border: 1px solid %3;"
        "}"
        "QMenu::item {"
        "  padding: %4px %5px;"
        "}"
        "QMenu::item:selected {"
        "  background-color: %6;"
        "}"
        "QMenu::separator {"
        "  background-color: %3;"
        "  height: 1px;"
        "}"
    ).arg(t.colorPanel.name()).arg(t.colorText.name()).arg(t.colorBorder.name())
     .arg(t.nSpacingPx / 2).arg(t.nSpacingPx).arg(t.colorPrimary.name());

    // ---- QLabel#chip：Task 3 顶栏用的小圆角标签（相机状态/告警计数等），面板底+边框+圆角+次文字色 ----
    str += QStringLiteral(
        "QLabel#chip {"
        "  background-color: %1;"
        "  border: 1px solid %2;"
        "  border-radius: %3px;"
        "  color: %4;"
        "  padding: 2px %5px;"
        "}"
    ).arg(t.colorPanel.name()).arg(t.colorBorder.name()).arg(t.nRadiusPx)
     .arg(t.colorTextDim.name()).arg(t.nSpacingPx);

    // ---- QLabel#title：面板标题，字号用 nTitleFontPt（比正文大一档），颜色仍是主文字色、加粗突出层级 ----
    str += QStringLiteral(
        "QLabel#title {"
        "  font-size: %1pt;"
        "  font-weight: bold;"
        "  color: %2;"
        "}"
    ).arg(t.nTitleFontPt).arg(t.colorText.name());

    return str;
}

}
