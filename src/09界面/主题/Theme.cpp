#include "Theme.h"
#include "Icons.h"      // 20261028 ZJH P3-b：切主题时清图标位图缓存
#include "QuartzStyle.h"   // 20261028 ZJH P3-d：原生控件补主题的代理样式
#include <QApplication>
#include <QCoreApplication>
#include <QEvent>       // 20261022 ZJH 界面 P1-f：顶层窗口显示时套标题栏深浅
#include <QWidget>
#ifdef Q_OS_WIN         // 20261031 ZJH 只在 Windows 上编译：标题栏深浅要用系统窗口接口
#ifndef NOMINMAX        // 20261031 ZJH 别处没定义过才定义，免得重复定义告警
#define NOMINMAX        // 20261022 ZJH 不让 windows.h 的 min / max 宏撞 std::min / std::max
#endif
#ifndef WIN32_LEAN_AND_MEAN  // 20261031 ZJH 同上，别处没定义过才定义
#define WIN32_LEAN_AND_MEAN  // 20261031 ZJH 精简 windows.h，少拉不用的系统头
#endif
#include <windows.h>    // 20261022 ZJH 界面 P1-f：DwmSetWindowAttribute（运行时从 dwmapi.dll 取，不加链接库）
#endif
#include <QPalette>
#include <QSettings>

namespace quartz::ui {

// 20260906 ZJH 缺省作用域 "Quartz"/"Quartz"：正式运行时的用户设置落在这里；测试用 setSettingsScope 换成
// 临时作用域，避免每次跑测试都把开发机上真实用户的主题选择改掉
QString Theme::s_strOrg = QStringLiteral("Quartz");
QString Theme::s_strApp = QStringLiteral("Quartz");  // 20261031 ZJH 缺省的应用名，与组织名一起定设置的落点

namespace {

// 20260906 ZJH ui/theme 设置键存的字符串值只有这两个合法取值；两个方向（枚举<->字符串）的转换都收在这一处，
// 避免同一个拼写在多个文件里各写一遍、以后改名漏改
constexpr const char* kThemeNameDark = "dark";
constexpr const char* kThemeNameLight = "light";  // 20261031 ZJH 浅色主题在设置里存的名字
constexpr const char* kSettingsKeyTheme = "ui/theme";  // 20261031 ZJH 主题选择在设置里的键

}   // namespace

// ============================================================================
// 令牌表：颜色值照 U1 设计 §4 表逐条填，字段顺序跟 ThemeTokens 声明顺序一致方便肉眼核对不漏项。
// 这是全项目唯一允许出现颜色十六进制字面量的地方——buildStyleSheet 和其它任何界面代码都只准读 ThemeTokens
// 的字段，不准自己再写一遍 "#xxxxxx"，否则深浅切换时会漏改，颜色就和令牌表对不上
// ============================================================================

ThemeTokens darkTokens() {
    ThemeTokens t;  // 20261031 ZJH 待填的深色令牌，尺寸字段沿用结构体缺省值
    t.kind = ThemeKind::Dark;  // 20261031 ZJH 标记为深色这一套
    // 20261028 ZJH P3-a（用户选原型 A 蓝灰层次）：页面 #151922 → #0B0E13、面板 #1C2230 → #1A212E、边框 #2A3140 → #465267——
    // 原来面板对页面 1.11、边框对面板 1.22，整屏像一块平板；实算边框对面板 2.05、对页面 2.45
    t.colorBg = QColor(QStringLiteral("#0B0E13"));         // 20261028 ZJH 页面底（P3-a 加深，与面板拉开层次）
    t.colorPanel = QColor(QStringLiteral("#1A212E"));      // 20261028 ZJH 面板底
    t.colorBorder = QColor(QStringLiteral("#465267"));     // 20261028 ZJH 边框（对面板 2.05）
    t.colorText = QColor(QStringLiteral("#DDE3EE"));       // 20261028 ZJH P3-a：#D6DBE6 → #DDE3EE，对面板 12.5
    t.colorTextDim = QColor(QStringLiteral("#97A6BC"));    // 20261028 ZJH P3-a：#8FA4BF → #97A6BC，对面板 6.5、对凸起 5.4
    t.colorPrimary = QColor(QStringLiteral("#2B5FA8"));    // 20261031 ZJH 主色：主按钮与选中行底
    t.colorAccent = QColor(QStringLiteral("#4DA3FF"));     // 20261031 ZJH 强调色：选中、拉框、悬停描边
    t.colorOk = QColor(QStringLiteral("#0F7A3A"));         // 20261031 ZJH 合格填充色，上面压白字
    t.colorNg = QColor(QStringLiteral("#B42332"));         // 20261028 ZJH P3-a：#A11F2B → #B42332，页面更深后红块要亮一点才压得住（白字 6.5）
    t.colorMissing = QColor(QStringLiteral("#B8860B"));    // 20261031 ZJH 缺值填充色
    // 20261022 ZJH 界面 P1-e（审核 V8）：选中改蓝（原 #FFB84D 琥珀）——原来选中与「超时 / 刚出了超时」共用这一种琥珀，两者对比 1.04、根本分不开；
    // 琥珀从此只表示警示（超时那几处改用 colorWarnText）。取强调色同值：选中、拉框、悬停描边都是「我正在看 / 正在动的这一个」
    t.colorSelected = QColor(QStringLiteral("#4DA3FF"));
    t.colorNodeAcquire = QColor(QStringLiteral("#2B5FA8"));  // 20261031 ZJH 采集类节点色
    t.colorNodeLocate = QColor(QStringLiteral("#6B46C1"));   // 20261031 ZJH 定位类节点色，匹配类也借它
    t.colorNodeMeasure = QColor(QStringLiteral("#0E8A8A"));  // 20261031 ZJH 测量类节点色
    t.colorNodeCode = QColor(QStringLiteral("#3B7A57"));     // 20261031 ZJH 读码类节点色
    t.colorNodeJudge = QColor(QStringLiteral("#C46A12"));    // 20261031 ZJH 判定类节点色
    t.colorNodeOther = QColor(QStringLiteral("#5B6B80"));    // 20261031 ZJH 其它类节点色，模板、通信、逻辑都借它
    t.colorImageBg = QColor(QStringLiteral("#0B0D12"));      // 20261031 ZJH 图像视图底色，深色主题近黑
    // 20261004 ZJH 画布：深色主题取原值（原来借图像区底色 + colorBorder 画网点），视觉不变
    t.colorCanvasBg = QColor(QStringLiteral("#0B0D12"));
    t.colorCanvasLine = QColor(QStringLiteral("#2A3140"));   // 20261031 ZJH 画布网点与节点卡片描边
    // 20261004 ZJH 图边描边：深色主题不画（全透明），深底与图像天然分得开；端口描边取原来借的图像区底色，视觉不变
    t.colorImageEdge = QColor(0, 0, 0, 0);
    t.colorPortStroke = QColor(QStringLiteral("#0B0D12"));      // 20261031 ZJH 画布端口圆点的描边
    t.colorScopeSolution = QColor(QStringLiteral("#8E99AD"));   // 20261024 ZJH P2-a5：小标「方案」（原型 --scope-p）
    t.colorScopeRecipe = QColor(QStringLiteral("#C79BFF"));     // 20261024 ZJH P2-a5：小标「配方」（原型 --scope-r）
    t.colorOnAccent = QColor(QStringLiteral("#FFFFFF"));   // 20260907 ZJH U1-b Task 2：彩底之上的文字色，深色主题也是纯白
    // 20260925 ZJH A5a：面板上的状态文字/细线。实算对面板 #1C2230：OK 7.97、NG 5.73、警示 8.88（均 ≥ 4.5）
    // （20261028 ZJH P3-a 面板改 #1A212E 后：OK 8.09、NG 5.82、警示 9.02）
    t.colorOkText = QColor(QStringLiteral("#3FCF8E"));
    t.colorNgText = QColor(QStringLiteral("#FF6B6B"));  // 20261031 ZJH 面板上的不合格文字与细线
    t.colorWarnText = QColor(QStringLiteral("#F2B84B"));  // 20261031 ZJH 面板上的警示文字与细线
    // 20260925 ZJH B4：琥珀实心按钮。深色字压琥珀约 9:1
    t.colorWarnFill = QColor(QStringLiteral("#F2B84B"));
    t.colorOnWarn = QColor(QStringLiteral("#151922"));   // 20261031 ZJH 压在琥珀按钮上的深色字
    // 20261028 ZJH P3-a：凸起（按钮 / 表头 / 区块标题条，对面板 1.20）、凹陷（输入框，比面板深）、禁用字（对面板 3.0）
    t.colorRaised = QColor(QStringLiteral("#262F40"));   // 20261028 ZJH 凸起底（按钮 / 表头 / 区块标题条）
    t.colorSunken = QColor(QStringLiteral("#0E1219"));   // 20261028 ZJH 凹陷底（输入框，比面板深）
    t.colorTextFaint = QColor(QStringLiteral("#5F6C81"));   // 20261028 ZJH 禁用字（对面板 3.0）
    // 20261028 ZJH P3-a：横幅淡底 = 强调 / 警示 / NG 文字色按 14% 叠在面板上（正文压上去 9.4–10.3）
    t.colorBannerInfoBg = QColor(QStringLiteral("#21334B"));   // 20261028 ZJH 提示横幅淡底
    t.colorBannerWarnBg = QColor(QStringLiteral("#383632"));   // 20261028 ZJH 警示横幅淡底
    t.colorBannerErrorBg = QColor(QStringLiteral("#3A2B37"));  // 20261028 ZJH 出错横幅淡底
    // 20261028 ZJH P3-a：叠加色（两套同值，见 lightTokens 同一段）。暗图上 #00E676 11.4、#FF3B3B 5.4；中灰零件上靠黑衬（5.3）
    t.colorOverlayOk = QColor(QStringLiteral("#00E676"));      // 20261028 ZJH 叠加 OK：亮绿
    t.colorOverlayNg = QColor(QStringLiteral("#FF3B3B"));      // 20261028 ZJH 叠加 NG：亮红
    t.colorOverlayInfo = QColor(QStringLiteral("#29B6F6"));    // 20261028 ZJH 叠加参考信息：亮青
    t.colorOverlayWarn = QColor(QStringLiteral("#FFB300"));    // 20261028 ZJH 叠加警示：琥珀
    t.colorOverlayEdit = QColor(QStringLiteral("#29B6F6"));    // 20261028 ZJH 叠加编辑图形（ROI 拖框、画笔、选点）：亮蓝
    t.colorOverlayHalo = QColor(QStringLiteral("#000000"));    // 20261028 ZJH 叠加衬边：黑
    t.colorRowAlt = QColor(QStringLiteral("#161C28"));   // 20261028 ZJH P3-a：隔行底色，比面板略深一点
    // 20260906 ZJH nRadiusPx/nSpacingPx/nFontPt/nTitleFontPt/nVerdictFontPt/strFontFamily 不赋值：
    // 两套主题这些尺寸字段本就同值（设计 §4：深浅只换颜色不换尺寸），用结构体默认成员初始值即可
    return t;
}

// 20261031 ZJH 浅色主题的整套令牌，字段与深色一一对应
ThemeTokens lightTokens() {
    ThemeTokens t;  // 20261031 ZJH 待填的浅色令牌
    t.kind = ThemeKind::Light;  // 20261031 ZJH 标记为浅色这一套
    // 20261028 ZJH P3-a（原型 A 浅色）：页面 #F4F6FA → #E8ECF1（白面板对它 1.19，原来 1.08）、边框 #D9DFE8 → #98A4B5（对白面板 2.53，原来 1.34）。
    // 页面再深一点状态文字压在页面上就掉到 4.5 以下（#E3E8EF 时 OK 只有 4.40），#E8ECF1 是卡住的值
    t.colorBg = QColor(QStringLiteral("#E8ECF1"));        // 20261028 ZJH 页面底（P3-a 加深一档）
    t.colorPanel = QColor(QStringLiteral("#FFFFFF"));     // 20261031 ZJH 面板底：纯白
    t.colorBorder = QColor(QStringLiteral("#98A4B5"));    // 20261028 ZJH 边框（对白面板 2.53）
    t.colorText = QColor(QStringLiteral("#16202E"));      // 20261028 ZJH P3-a：#1C2230 → #16202E
    t.colorTextDim = QColor(QStringLiteral("#55657B"));   // 20261028 ZJH P3-a：#5B6B80 → #55657B（对页面 5.0）
    t.colorPrimary = QColor(QStringLiteral("#2B5FA8"));   // 20260906 ZJH 主色两套同值（设计 §4），故意和深色写一样的字面量
    t.colorAccent = QColor(QStringLiteral("#1F7FE0"));    // 20261028 ZJH P3-a 曾试 #1F6FD1（对白 4.9），但画布端口圆点的深描边 #2A2F3A 压它只剩 2.7、不到 3——保持原值（对白 3.9）
    t.colorOk = QColor(QStringLiteral("#137A3B"));   // 20260925 ZJH A5a：原 #1A9B4B 上压白字只有 3.60:1，压暗到 5.42
    t.colorNg = QColor(QStringLiteral("#C62839"));   // 20261031 ZJH 不合格填充色，上面压白字
    t.colorMissing = QColor(QStringLiteral("#D9A300"));    // 20261031 ZJH 缺值填充色
    t.colorSelected = QColor(QStringLiteral("#1F7FE0"));   // 20261022 ZJH 界面 P1-e：选中改蓝（原 #E69A1A 琥珀），同深色主题那条的理由；取浅色强调色同值
    t.colorNodeAcquire = QColor(QStringLiteral("#2B5FA8"));  // 20261031 ZJH 采集类节点色，两套同值
    t.colorNodeLocate = QColor(QStringLiteral("#6B46C1"));   // 20261031 ZJH 定位类节点色
    t.colorNodeMeasure = QColor(QStringLiteral("#0E8A8A"));  // 20261031 ZJH 测量类节点色
    t.colorNodeCode = QColor(QStringLiteral("#3B7A57"));     // 20261031 ZJH 读码类节点色
    t.colorNodeJudge = QColor(QStringLiteral("#C46A12"));    // 20261031 ZJH 判定类节点色
    t.colorNodeOther = QColor(QStringLiteral("#5B6B80"));    // 20261031 ZJH 其它类节点色
    // 20261004 ZJH 用户 10-04「要变浅」：原 #2A2F3A 深灰 → 浅灰。取值实算（WCAG）：对白面板 1.33、对页面底色 1.23
    // （空视图不至于看成一片空白）；叠加 OK 4.07、NG 4.19、强调色 3.05（HALCON 写字没有底衬）。
    // 两头都卡着：再深强调色掉到 3 以下（#D8DEE4 实算 2.996），再浅与白面板 / 页面底色分不开（低于用例门槛 1.3 / 1.2）
    t.colorImageBg = QColor(QStringLiteral("#DAE0E6"));
    // 20261004 ZJH 画布：浅灰底 + 灰网点 / 卡片描边。实算描边对画布 1.56、对白卡片 1.78；连线蓝对画布 3.59
    t.colorCanvasBg = QColor(QStringLiteral("#EDF0F4"));
    t.colorCanvasLine = QColor(QStringLiteral("#BAC3CF"));  // 20261031 ZJH 画布网点与节点卡片描边
    // 20261004 ZJH 图边描边（浅色主题才画）：对留白带 2.31、对白图 3.07——白底 / 背光图也看得出图到哪为止。
    // 端口描边取原来借的图像区底色 #2A2F3A，画布上的端口视觉不变
    t.colorImageEdge = QColor(QStringLiteral("#8A94A3"));
    t.colorPortStroke = QColor(QStringLiteral("#2A2F3A"));      // 20261031 ZJH 画布端口圆点的描边
    t.colorScopeSolution = QColor(QStringLiteral("#5F6B7E"));   // 20261024 ZJH P2-a5：小标「方案」（浅底上加深）
    t.colorScopeRecipe = QColor(QStringLiteral("#7B3FD6"));     // 20261024 ZJH P2-a5：小标「配方」（浅底上加深）
    t.colorOnAccent = QColor(QStringLiteral("#FFFFFF"));   // 20260907 ZJH U1-b Task 2：浅色主题下也是纯白（两套同值，见字段注释）
    // 20260925 ZJH A5a：面板上的状态文字/细线。实算对白底：OK 5.42、NG 5.58、警示 5.54（均 ≥ 4.5）
    t.colorOkText = QColor(QStringLiteral("#137A3B"));
    t.colorNgText = QColor(QStringLiteral("#C62839"));     // 20261031 ZJH 面板上的不合格文字与细线
    t.colorWarnText = QColor(QStringLiteral("#8A6100"));   // 20261031 ZJH 面板上的警示文字与细线
    // 20260925 ZJH B4：琥珀实心按钮。近黑字压琥珀约 7:1
    t.colorWarnFill = QColor(QStringLiteral("#E6A21E"));
    t.colorOnWarn = QColor(QStringLiteral("#1C2230"));      // 20261031 ZJH 压在琥珀按钮上的近黑字
    // 20261028 ZJH P3-a：浅色里「凸起」是比白面板略灰的按钮底、「凹陷」是近白的输入框底（靠描边与内阴影分）
    t.colorRaised = QColor(QStringLiteral("#F1F4F8"));      // 20261028 ZJH 凸起底（比白面板略灰的按钮底）
    t.colorSunken = QColor(QStringLiteral("#F8FAFC"));      // 20261028 ZJH 凹陷底（近白的输入框底）
    t.colorTextFaint = QColor(QStringLiteral("#8793A5"));   // 20261028 ZJH P3-a 评审：#929EAF 在页面 / 凸起 / 凹陷上掉到 2.3–2.6；#8793A5 对白 3.1、页面 2.6、输入框 3.0
    // 20261028 ZJH P3-a：横幅淡底（强调 / 警示 / NG 文字色 14% 叠在白面板上）
    t.colorBannerInfoBg = QColor(QStringLiteral("#E0EDFB"));   // 20261028 ZJH 提示横幅淡底
    t.colorBannerWarnBg = QColor(QStringLiteral("#EFE9DB"));   // 20261028 ZJH 警示横幅淡底
    t.colorBannerErrorBg = QColor(QStringLiteral("#F7E1E3"));  // 20261028 ZJH 出错横幅淡底
    // 20261028 ZJH P3-a：叠加色两套同值——画在图像上，图的明暗与界面深浅无关（故意和深色写一样的字面量）
    t.colorOverlayOk = QColor(QStringLiteral("#00E676"));      // 20261028 ZJH 叠加 OK：亮绿（两套同值）
    t.colorOverlayNg = QColor(QStringLiteral("#FF3B3B"));      // 20261028 ZJH 叠加 NG：亮红
    t.colorOverlayInfo = QColor(QStringLiteral("#29B6F6"));    // 20261028 ZJH 叠加参考信息：亮青
    t.colorOverlayWarn = QColor(QStringLiteral("#FFB300"));    // 20261028 ZJH 叠加警示：琥珀
    t.colorOverlayEdit = QColor(QStringLiteral("#29B6F6"));    // 20261028 ZJH 叠加编辑图形：亮蓝
    t.colorOverlayHalo = QColor(QStringLiteral("#000000"));    // 20261028 ZJH 叠加衬边：黑
    t.colorRowAlt = QColor(QStringLiteral("#F5F7FA"));   // 20261028 ZJH P3-a：隔行底色，比白面板略灰一点
    return t;  // 20261031 ZJH 交回浅色这一套令牌
}

// 20261031 ZJH 主题种类到设置里存的名字
const char* themeKindName(ThemeKind kind) {
    // 20260906 ZJH 只有两个取值，三目直接返回；返回的是字符串字面量的地址（静态存储期，程序全程有效），
    // 调用方不用管释放，也不该把它当可写内存改
    return (kind == ThemeKind::Dark) ? kThemeNameDark : kThemeNameLight;
}

// 20261031 ZJH 设置里的名字认回主题种类，认不出返回假且不写输出
bool themeKindFromName(const QString& strName, ThemeKind* pOut) {
    // 20260906 ZJH 忽略大小写：QSettings 里可能是历史版本写的、或用户手改配置文件，大小写不保证统一
    const QString strLower = strName.toLower();
    if (strLower == QLatin1String(kThemeNameDark)) {  // 20261031 ZJH 是深色的名字
        if (pOut) *pOut = ThemeKind::Dark;   // 20260906 ZJH pOut 判空：调用方传 nullptr 时只想问"合不合法"，不必强制要输出
        return true;  // 20261031 ZJH 认出来了
    }
    if (strLower == QLatin1String(kThemeNameLight)) {  // 20261031 ZJH 是浅色的名字
        if (pOut) *pOut = ThemeKind::Light;            // 20261031 ZJH 输出浅色，调用方只问合不合法时可传空
        return true;  // 20261031 ZJH 认出来了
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
    return s_instance;  // 20261031 ZJH 交回全程序唯一的主题对象
}

// 20261031 ZJH 切到指定主题：换令牌、清图标缓存、给应用设字体样式表调色板、记进设置、发通知
void Theme::apply(ThemeKind kind) {
    // 20260906 ZJH kind 和当前相同也要重新生成并应用：调用方可能是在新建了一批控件之后想统一刷一遍样式，
    // 不能因为枚举值没变就提前 return 短路掉，那样新控件会停在 Qt 默认外观上
    m_tokens = (kind == ThemeKind::Dark) ? darkTokens() : lightTokens();
    clearIconCache();   // 20261028 ZJH P3-b：旧主题颜色的图标位图用不上了（图标引擎按当前令牌重新取色、重新渲染）

    // 20260906 ZJH 测试进程（TestMain.cpp）只起 QCoreApplication，没有 QApplication；qobject_cast 在类型
    // 不匹配时返回 nullptr（不抛异常），headless/测试场景据此安全跳过下面这两步——它们是 QApplication
    // （继承自 QGuiApplication）才具备的能力，QCoreApplication 没有 setStyleSheet/setPalette
    if (auto* pApp = qobject_cast<QApplication*>(QCoreApplication::instance())) {
        // 20261022 ZJH 界面 P1-f（审核 D3）：对话框的系统标题栏随主题深浅——原来一律是浅色标题栏，压在暗色主题上很割裂。
        // 不用 QStyleHints::setColorScheme：实机看过，它把 Windows 原生样式整个切到深色变体，勾选框画成「_|」、树的展开符号也变了
        // （这两样走原生样式、与我们的样式表叠在一起画坏）。只给顶层窗口设 DWM 的深色标题栏属性，控件的画法一点不动
        installTitleBarFollower();
        applyTitleBars(kind == ThemeKind::Dark);  // 20261031 ZJH 已显示的顶层窗口标题栏按新主题换深浅
        // 20261028 ZJH P3-d（审核 V11）：代理样式按令牌画勾选框、单选框、树箭头、下拉箭头。只装一次；装样式会重置调色板，
        // 所以排在下面设字体、样式表、调色板之前
        QuartzStyle::installOnApplication();
        // 20261022 ZJH 界面 P1-a（审核 V1）：正文字体走应用字体而不是样式表——样式表里的字号会压掉控件自己的 setFont。
        // 先设字体再设样式表：设样式表时各控件重新 polish，拿到的就是新的应用字体
        pApp->setFont(appFont(m_tokens));
        // 20261111 ZJH 样式表挪到调色板之后设（见本段末尾 setStyleSheet 处的说明）

        // 20260906 ZJH QPalette 兜底：部分原生绘制的控件片段（如某些系统对话框按钮、未命中 QSS 选择器的角色）
        // 仍然读 QPalette 取色，两条腿走路才不会露出没换肤的 Qt 默认灰
        QPalette pal = pApp->palette();
        pal.setColor(QPalette::Window, m_tokens.colorBg);  // 20261031 ZJH 窗口底色取页面色
        pal.setColor(QPalette::WindowText, m_tokens.colorText);  // 20261031 ZJH 窗口文字取正文字色
        pal.setColor(QPalette::Base, m_tokens.colorPanel);       // 20261031 ZJH 输入框等底色取面板色
        // 20260907 ZJH 终审 Ruling 23：交替行底色。这一句只管**没被样式表接管**的原生绘制路径；被 QSS 设过
        // background-color 的那些表（PropertyPanel/StatsPanel 都开了 setAlternatingRowColors）另需 QSS 里的
        // alternate-background-color，见 buildStyleSheet 的 QTableWidget/QTreeWidget/QListWidget 段。两处取值同源
        pal.setColor(QPalette::AlternateBase, m_tokens.colorRowAlt);   // 20261028 ZJH P3-a：原 colorBg，页面加深后隔行太重，改专用令牌（与 QSS 同源）
        pal.setColor(QPalette::Text, m_tokens.colorText);              // 20261031 ZJH 普通文字取正文字色
        pal.setColor(QPalette::Button, m_tokens.colorRaised);          // 20261028 ZJH P3-a：按钮凸起底（与 QSS 同源）
        pal.setColor(QPalette::ButtonText, m_tokens.colorText);        // 20261031 ZJH 按钮文字取正文字色
        pal.setColor(QPalette::Highlight, m_tokens.colorPrimary);      // 20261031 ZJH 选中底色取主色
        // 20260907 ZJH T5 终审 I1：原 m_tokens.colorText 在浅色主题下是近黑字（约 #1C2230），压在 colorPrimary
        // 这块中等亮度蓝底（两套主题同值 #2B5FA8）上对比度约 2.4:1，选中行文字几乎读不出来。两套主题选中底色
        // 相同，白色是唯一在深浅两套主题下都读得清的写法——同 QTabBar::tab:selected（本文件靠下一带）与
        // RailBar.cpp 告警行白字同一条道理。U1-b Task 2：这三处字面量收拢进 colorOnAccent 令牌，改引它
        pal.setColor(QPalette::HighlightedText, m_tokens.colorOnAccent);
        pal.setColor(QPalette::ToolTipBase, m_tokens.colorRaised);     // 20261028 ZJH P3-a：浮层用凸起底（与 QSS QToolTip 同源）
        pal.setColor(QPalette::ToolTipText, m_tokens.colorText);            // 20261031 ZJH 浮层文字取正文字色
        pal.setColor(QPalette::PlaceholderText, m_tokens.colorTextFaint);   // 20261028 ZJH P3-a：占位字取禁用字那一档
        // 20260906 ZJH Disabled 组：禁用态三个最常显形的角色（窗口文字/普通文字/按钮文字）统一用次要文字色，
        // 只设一个很容易漏掉另外两个在某个控件上仍显示成默认黑/白的情况
        // 20261028 ZJH P3-a：改取禁用字令牌（比次要字再暗一档，原来禁用与次要说明同色、一样亮）
        pal.setColor(QPalette::Disabled, QPalette::WindowText, m_tokens.colorTextFaint);   // 20261028 ZJH 禁用窗口字：禁用字令牌
        pal.setColor(QPalette::Disabled, QPalette::Text, m_tokens.colorTextFaint);         // 20261028 ZJH 禁用普通字：禁用字令牌
        pal.setColor(QPalette::Disabled, QPalette::ButtonText, m_tokens.colorTextFaint);   // 20261028 ZJH 禁用按钮字：禁用字令牌
        pApp->setPalette(pal);  // 20261031 ZJH 调色板整份交给应用
        // 20260906 ZJH QSS 覆盖大多数自绘/常规控件的外观
        // 20261111 ZJH 必须排在 setPalette 之后（用户 11-11 实机报：切主题后右栏滚动区底色停在上一套主题）。根因：套了应用样式表后，
        // 每个控件都带 WA_StyleSheet，应用调色板一换，Qt 只通知顶层窗口（QApplicationPrivate::handlePaletteChanged 用
        // inherits(nullptr) 过滤，一个子控件都不发），顶层往下传播又跳过带 WA_StyleSheet 的子控件——子控件的调色板只在样式表 repolish 时
        // 按「此刻的应用调色板」重取。原来先设样式表后设调色板，repolish 取到的是**上一套**主题的调色板，之后再没人刷新；
        // 自己按调色板 Window 填底、样式表又管不着的控件（滚动区视口：Qt 把视口当成滚动区的一部分，样式表规则落不到它身上）
        // 就一直画上一套主题的页面色。先换调色板再设样式表，repolish 时每个控件拿到的就是这一套
        pApp->setStyleSheet(buildStyleSheet(m_tokens));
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

    emit changed(m_tokens);  // 20261031 ZJH 通知自绘控件按新令牌重画
}

// 20261031 ZJH 启动时按设置里记的主题应用，没记或认不出就用深色
void Theme::applyFromSettings() {
    // 20260906 ZJH 缺省 Dark：键不存在（第一次启动、从没 apply 过）或值非法（配置文件被手改成认不出的名字）
    // 都要落到这一支，不能让界面因为一个坏配置值而起不来
    // 20260914 ZJH M0（U-09）：四参构造，理由同 apply() 里那一处——两参构造写死 NativeFormat，测试隔离不了
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, s_strOrg, s_strApp);
    const QString strValue = settings.value(QLatin1String(kSettingsKeyTheme)).toString();  // 20261031 ZJH 读出记着的主题名
    ThemeKind kind = ThemeKind::Dark;  // 20261031 ZJH 缺省深色
    if (!themeKindFromName(strValue, &kind)) {  // 20261031 ZJH 名字认不出时
        kind = ThemeKind::Dark;                 // 20261031 ZJH 退回深色
    }
    apply(kind);  // 20261031 ZJH 应用选定的主题
}

// 20261031 ZJH 深浅互换，并经 apply 记住、发通知
void Theme::toggle() {
    // 20260906 ZJH 只有两个取值，直接取反；apply 内部会重新写设置、发 changed 信号，这里不用重复做
    apply((m_tokens.kind == ThemeKind::Dark) ? ThemeKind::Light : ThemeKind::Dark);
}

// 20261031 ZJH 换设置的组织名与应用名，测试用来隔离真实用户设置
void Theme::setSettingsScope(const QString& strOrg, const QString& strApp) {
    // 20260906 ZJH 测试专用：把后续 QSettings 的组织名/应用名换成调用方指定的作用域（通常是临时目录+专用组织名），
    // 不影响开发机上真实的 "Quartz"/"Quartz" 用户设置
    s_strOrg = strOrg;
    s_strApp = strApp;  // 20261031 ZJH 应用名也换掉
}

// ============================================================================
// ============================================================================ 20261022 ZJH 界面 P1-f：标题栏随主题深浅
namespace {

// 20261022 ZJH 给一个顶层窗口设 DWM 深色标题栏属性（Windows 10 20H1 起是 20 号属性，更早的 Windows 10 是 19 号）；非 Windows 什么都不做
void setTitleBarDark(QWidget* pWindow, bool bDark) {
#ifdef Q_OS_WIN  // 20261031 ZJH 只在 Windows 上编译：调系统的标题栏深色属性
    using DwmSetFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);   // 20261022 ZJH DwmSetWindowAttribute 的签名
    // 20261022 ZJH 运行时取一次（dwmapi.dll 是系统自带的，取不到就当没有这个功能、什么都不做）
    static const DwmSetFn s_fnSet = [] {
        HMODULE hDwm = ::LoadLibraryW(L"dwmapi.dll");   // 20261022 ZJH 进程内常驻（系统 DLL，不卸）
        // 20261031 ZJH 拿到 DLL 就取函数地址，拿不到给空
        return hDwm ? reinterpret_cast<DwmSetFn>(::GetProcAddress(hDwm, "DwmSetWindowAttribute")) : nullptr;
    }();
    if (!s_fnSet || !pWindow || !pWindow->isWindow()) return;          // 20261022 ZJH 没有这个函数 / 不是顶层窗口：不做
    if (!pWindow->testAttribute(Qt::WA_WState_Created)) return;        // 20261022 ZJH 原生窗口还没建：不为了它提前建（显示时会再来）
    const BOOL bValue = bDark ? TRUE : FALSE;                          // 20261022 ZJH 深 / 浅
    HWND hWnd = reinterpret_cast<HWND>(pWindow->winId());              // 20261022 ZJH 原生句柄（已建，不会触发新建）
    if (FAILED(s_fnSet(hWnd, 20, &bValue, sizeof(bValue)))) s_fnSet(hWnd, 19, &bValue, sizeof(bValue));   // 20261022 ZJH 20 号不认（老 Windows 10）退 19 号
#else  // 20261031 ZJH 非 Windows 平台：没有这项功能
    Q_UNUSED(pWindow);  // 20261031 ZJH 不用的参数，免得未使用告警
    Q_UNUSED(bDark);    // 20261031 ZJH 同上
#endif
}

// 20261022 ZJH 应用级事件过滤：任何顶层窗口显示的那一刻，按当前主题套一次标题栏深浅（对话框都是用到时才建、才显示）
class TitleBarFollower : public QObject {
public:
    using QObject::QObject;  // 20261031 ZJH 沿用 QObject 的构造函数
protected:
    // 20261031 ZJH 顶层窗口建好原生句柄或显示时，按当前主题套标题栏深浅
    bool eventFilter(QObject* pObj, QEvent* pEvent) override {
        // 20261022 ZJH 先比事件类型（最便宜）：原生窗口刚建好（WinIdChange，显示之前，标题栏一出来就是对的）与显示的那一刻（兜底）
        const QEvent::Type eType = pEvent->type();
        if ((eType == QEvent::WinIdChange || eType == QEvent::Show) && pObj->isWidgetType()) {                   // 20261031 ZJH 只看原生窗口建好与显示两种事件，且只看控件
            auto* pWidget = static_cast<QWidget*>(pObj);  // 20261031 ZJH 已确认是控件，转成控件指针
            if (pWidget->isWindow()) setTitleBarDark(pWidget, Theme::instance().current() == ThemeKind::Dark);   // 20261022 ZJH 顶层窗口
        }
        return false;   // 20261022 ZJH 不吞事件
    }
};

}  // namespace

// 20261031 ZJH 装一次应用级事件过滤，让之后显示的顶层窗口标题栏跟主题走
void Theme::installTitleBarFollower() {
    static bool s_bInstalled = false;   // 20261022 ZJH 只装一次（apply 每次切主题都会调）
    if (s_bInstalled) return;           // 20261031 ZJH 装过就不再装
    auto* pApp = qobject_cast<QApplication*>(QCoreApplication::instance());  // 20261031 ZJH 取应用对象，测试进程里为空
    if (!pApp) return;   // 20261022 ZJH 没有 QApplication（测试进程）：不装
    pApp->installEventFilter(new TitleBarFollower(pApp));   // 20261022 ZJH 以应用为父，随应用析构
    s_bInstalled = true;  // 20261031 ZJH 记下已装
}

// 20261031 ZJH 此刻已显示的顶层窗口按深浅换标题栏
void Theme::applyTitleBars(bool bDark) {
    if (!qobject_cast<QApplication*>(QCoreApplication::instance())) return;   // 20261022 ZJH 测试进程：没有顶层窗口
    for (QWidget* pTop : QApplication::topLevelWidgets()) {   // 20261022 ZJH 此刻已有的顶层窗口（切主题时开着的对话框跟着变）
        if (pTop->isVisible()) setTitleBarDark(pTop, bDark);  // 20261031 ZJH 只处理看得见的窗口，没显示的到显示时再套
    }
}

// 20261022 ZJH 界面 P1-a（审核 V1）：正文字体——字族与字号取令牌。纯函数（只构造 QFont 值），测试可以直接调
QFont Theme::appFont(const ThemeTokens& t) {
    QFont f(t.strFontFamily);     // 20261022 ZJH 字族：微软雅黑 UI（中英混排都用它）
    f.setPointSize(t.nFontPt);    // 20261022 ZJH 正文字号（10pt）；标题、大数在各控件上按它放大
    return f;                     // 20261022 ZJH 交给 QApplication::setFont
}

// 20261028 ZJH P3-a 字号角色：控件报角色，这里换成令牌里的字号与粗细。字族一律正文字族
QFont Theme::fontFor(const ThemeTokens& t, FontRole role) {
    QFont f = appFont(t);   // 20261028 ZJH 从正文字体出发（字族、正文字号）
    switch (role) {         // 20261028 ZJH 按字号角色分派
    case FontRole::Caption:   f.setPointSize(t.nCaptionPt); break;                       // 20261028 ZJH 辅助：说明、单位、时间戳
    case FontRole::Body:      break;                                                     // 20261028 ZJH 正文：原样
    case FontRole::Subtitle:  f.setPointSize(t.nSubtitlePt); f.setBold(true); break;     // 20261028 ZJH 小标题：分组名、区块标题条
    case FontRole::Title:     f.setPointSize(t.nTitleFontPt); f.setBold(true); break;    // 20261028 ZJH 标题：页面 / 对话框标题
    case FontRole::BigNumber: f.setPointSize(t.nBigNumberPt); break;                     // 20261028 ZJH 大数：数值面板、节拍
    }
    return f;   // 20261028 ZJH 调用方 setFont
}

// QSS 生成：纯静态函数，只读 t，不碰任何全局状态，测试可以脱离 QApplication 直接调。
// 逐段拼接，每段只负责一类控件；每一处颜色值都写 t.colorXxx.name()，绝不在这里出现十六进制颜色字面量——
// 深浅切换只靠传入不同的 t，这个函数本身对深浅无感知
// ============================================================================

// 20261031 ZJH 按令牌拼出整份应用样式表，纯函数
QString Theme::buildStyleSheet(const ThemeTokens& t) {
    QString str;  // 20261031 ZJH 逐段往里追加的样式表文本

    // ---- QWidget 基底：整个界面默认的底色、文字色，其余控件段都是在此之上叠加差异 ----
    // 20261022 ZJH 界面 P1-a（审核 V1）：这里**不再写 font-family / font-size**。样式表里的字体属性一旦命中控件，
    // 就压过控件自己 setFont() 设的字号（Qt 在 polish 时用样式表的字体覆盖）——原来一条 QWidget{font-size:10pt}
    // 把全程序 28pt 大数、16pt 标题、界面设计器的「字号」属性统统打回 10pt。正文字体改由 Theme::apply 设成应用字体
    // （appFont），各控件再在它之上放大缩小才生效；要按选择器改字号的（QLabel#title）照旧写在各自的段里
    // 20261028 ZJH P3-a（审核 V5）：基底规则**只给文字色**。原来「QWidget { background-color: 页面色 }」让每个 QLabel / QFrame / 页签页
    // 都画一块页面底色——压在彩色容器（琥珀「未连」页签、蓝色卡片头）上出深色字块，页签页比页签还暗。页面底色改给窗口级（下一条），
    // 普通容器不画底、露出父控件；滚动区视口照调色板（Window = 页面色）自己填
    str += QStringLiteral(
        "QWidget {"
        "  color: %1;"
        "}"
        "QMainWindow, QDialog {"
        "  background-color: %2;"
        "}"
        // 20261028 ZJH 标签类显式透明：它们自己的样式表或对象名规则（QLabel#chip）特异度更高，照样能上底色
        "QLabel, QCheckBox, QRadioButton, QGroupBox {"
        "  background-color: transparent;"
        "}"
        // 20261028 ZJH P3-a 评审：滚动区的视口与内容页都是「自动填底」的，按调色板 Window（页面色）填——基底不画底之后，
        // 它们在面板 / 页签页里成了一块最深色的坑。两层都透明，露出所在区块的面板底（要自己底色的控件用自己的样式表，优先级更高）
        "QScrollArea > QWidget#qt_scrollarea_viewport, QScrollArea > QWidget > QWidget {"
        "  background-color: transparent;"
        "}"
    ).arg(t.colorText.name(), t.colorBg.name());   // 20261028 ZJH %1 正文色、%2 页面底（只给窗口级）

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
        // 20261028 ZJH P3-a（审核 V9）：危险档——删除、清空、退出。平时透明底红描边红字，悬停才红底白字（「这一下是要命的」）
        "QPushButton[tone=\"danger\"] {"
        "  background-color: transparent;"
        "  color: %13;"
        "  border: 1px solid %13;"
        "}"
        "QPushButton[tone=\"danger\"]:hover {"
        "  background-color: %15;"
        "  color: %10;"
        "  border-color: %15;"
        "}"
        // 20261028 ZJH P3-a（审核 V7）：产线启动绿实心、停止红实心（原来和普通按钮一个样）。悬停描边取同色系的文字色
        "QPushButton[tone=\"go\"] {"
        "  background-color: %14;"
        "  color: %10;"
        "  border: 1px solid %14;"
        "  font-weight: bold;"
        "}"
        "QPushButton[tone=\"go\"]:hover {"
        "  border-color: %16;"
        "}"
        "QPushButton[tone=\"stop\"] {"
        "  background-color: %15;"
        "  color: %10;"
        "  border: 1px solid %15;"
        "  font-weight: bold;"
        "}"
        "QPushButton[tone=\"stop\"]:hover {"
        "  border-color: %13;"
        "}"
        // 20261028 ZJH P3-a 评审：① 对话框里的缺省键（QDialog QPushButton:default，特异度 0,1,2）高于语气规则（0,1,1）——
        // 缺省键是「删除」时会变成主色蓝。对话框里再写一遍语气（同特异度、排在后面赢）。
        // ② 语气规则把底色写死，通用的 :pressed 主色底被盖掉、按下没有反馈——按下时文字下沉 1 px（不靠颜色，深浅两套通用）
        "QDialog QPushButton[tone=\"danger\"] {"
        "  background-color: transparent;"
        "  color: %13;"
        "  border: 1px solid %13;"
        "}"
        "QDialog QPushButton[tone=\"go\"] {"
        "  background-color: %14;"
        "  color: %10;"
        "  border: 1px solid %14;"
        "}"
        "QDialog QPushButton[tone=\"stop\"] {"
        "  background-color: %15;"
        "  color: %10;"
        "  border: 1px solid %15;"
        "}"
        "QDialog QPushButton[tone=\"warn\"] {"
        "  background-color: %11;"
        "  color: %12;"
        "  border-color: %11;"
        "}"
        "QPushButton[tone=\"danger\"]:pressed, QPushButton[tone=\"go\"]:pressed, QPushButton[tone=\"stop\"]:pressed, QPushButton[tone=\"warn\"]:pressed {"
        "  padding-top: %17px;"
        "  padding-bottom: %18px;"
        "}"
        // 20260925 ZJH B4：**禁用态写在全部属性规则之后**，并且对主色 / 琥珀 / 缺省按钮逐一写一遍。
        // 原先它排在 [primary] 前面、两者特异度相同，于是后写的主色规则赢——禁用的主按钮照样蓝底白字，看着能点。
        // 透明底 + 虚线框 + 次要字色：和实心的普通按钮一眼分得开（原先只改字色，禁用键与次按钮几乎一样）
        // 20261028 ZJH P3-a：三档新语气也逐一写进来；字色 %9 改传禁用字令牌（比次要字暗一档）。
        // 注意 QString::arg 按「现存最小编号」逐个填：%9 不出现在串里，第 9 个实参就会落到 %10 上、后面全错一位——所以 %9 留着、改传值
        "QPushButton:disabled, QPushButton[primary=\"true\"]:disabled, QPushButton[tone=\"warn\"]:disabled,"
        " QPushButton[tone=\"danger\"]:disabled, QPushButton[tone=\"go\"]:disabled, QPushButton[tone=\"stop\"]:disabled,"
        " QDialog QPushButton[tone=\"danger\"]:disabled, QDialog QPushButton[tone=\"go\"]:disabled, QDialog QPushButton[tone=\"stop\"]:disabled,"
        " QDialog QPushButton[tone=\"warn\"]:disabled, QDialog QPushButton:default:disabled {"
        "  background-color: transparent;"
        "  color: %9;"
        "  border: 1px dashed %3;"
        "}"
    ).arg(t.colorRaised.name()).arg(t.colorText.name()).arg(t.colorBorder.name())   // 20261028 ZJH P3-a：%1 按钮底由面板改凸起
     .arg(t.nRadiusPx).arg(t.nSpacingPx / 2).arg(t.nSpacingPx)
     .arg(t.colorAccent.name()).arg(t.colorPrimary.name()).arg(t.colorTextFaint.name())   // 20261028 ZJH P3-a：%9 禁用字（原次要字）
     .arg(t.colorOnAccent.name()).arg(t.colorWarnFill.name()).arg(t.colorOnWarn.name())   // 20261028 ZJH %10 彩底白字、%11 琥珀填充、%12 琥珀上的深字
     .arg(t.colorNgText.name()).arg(t.colorOk.name()).arg(t.colorNg.name())          // 20261028 ZJH P3-a：%13 NG 文字色、%14 OK 填充、%15 NG 填充
     .arg(t.colorOkText.name())                                                      // 20261028 ZJH P3-a：%16 OK 文字色
     .arg(t.nSpacingPx / 2 + 1).arg(qMax(0, t.nSpacingPx / 2 - 1));                  // 20261028 ZJH P3-a 评审：%17 / %18 按下时上下内边距（文字下沉 1 px）

    // ---- 20261028 ZJH P3-c 顶栏（设计 §3，原型 A）：组间竖分隔线、只留图标的透明按钮、分段组接缝 ----
    // 透明按钮（[ghost="true"]）：平时无底无框，悬停露出凸起底与边框；禁用时也不画虚线框（只留图标的按钮套虚线框像个空格子），
    // 所以它的禁用规则写在这一段（排在通用禁用规则之后）。分段组（[segment]）：相邻两颗之间去掉接缝处的圆角
    str += QStringLiteral(
        "QFrame#tbSep {"
        "  background-color: %1;"
        "  border: none;"
        "}"
        "QPushButton[ghost=\"true\"] {"
        "  background-color: transparent;"
        "  border-color: transparent;"
        "  padding: %3px;"
        "}"
        "QPushButton[ghost=\"true\"]:hover {"
        "  background-color: %2;"
        "  border-color: %1;"
        "}"
        "QPushButton[ghost=\"true\"]:disabled {"
        "  background-color: transparent;"
        "  border-color: transparent;"
        "}"
        "QPushButton[segment=\"first\"] {"
        "  border-top-right-radius: 0px;"
        "  border-bottom-right-radius: 0px;"
        "}"
        "QPushButton[segment=\"middle\"] {"
        "  border-radius: 0px;"
        "  border-left: none;"
        "}"
        "QPushButton[segment=\"last\"] {"
        "  border-top-left-radius: 0px;"
        "  border-bottom-left-radius: 0px;"
        "  border-left: none;"
        "}"
        // 20261102 ZJH P4-5（用户 11-01 现场走查第 14 条）：顶栏调机页入口窄了也要带字（不收成只有图标）——分段组里左右内边距收到刻度 4，
        // 六个入口省下约 50 px，1280 宽的屏上带字也排得下（上下内边距照通用规则）
        "QWidget#tbPageGroup QPushButton {"
        "  padding-left: %3px;"
        "  padding-right: %3px;"
        "}"
    ).arg(t.colorBorder.name()).arg(t.colorRaised.name()).arg(t.nSpace1);   // 20261028 ZJH %1 竖线与悬停边框色、%2 悬停凸起底、%3 透明按钮内边距（刻度 4）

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
     .arg(t.colorRaised.name()).arg(t.colorAccent.name()).arg(t.colorPrimary.name())   // 20261028 ZJH P3-a：悬停底由面板改凸起
     .arg(t.colorTextFaint.name());                                                    // 20261028 ZJH P3-a：禁用字

    // ---- 20261028 ZJH P3-e（审核 V9）：工具条上的「删除」（QToolButton）也走危险语气——平时红字、悬停红底白字 ----
    // 工具条按钮平时透明无框，所以不加红描边（一排里只它带框太跳），只换字色；禁用时照通用禁用规则回灰字
    str += QStringLiteral(
        "QToolButton[tone=\"danger\"] {"
        "  color: %1;"
        "}"
        "QToolButton[tone=\"danger\"]:hover {"
        "  background-color: %2;"
        "  color: %3;"
        "  border-color: %2;"
        "}"
        "QToolButton[tone=\"danger\"]:disabled {"
        "  color: %4;"
        "}"
    ).arg(t.colorNgText.name()).arg(t.colorNg.name()).arg(t.colorOnAccent.name())   // 20261028 ZJH %1 NG 文字色、%2 NG 填充、%3 填充上的字
     .arg(t.colorTextFaint.name());                                                  // 20261028 ZJH %4 禁用字（特异度比通用禁用规则高，得在这里再写一遍）

    // ---- 输入框三种 + QComboBox（含下拉按钮）：面板底、边框、圆角，focus 时强调色描边 ----
    // 20261028 ZJH P3-z（设计 §4「样式表补 … QSpinBox 上下钮」）：**故意不写** QSpinBox::up-button / ::down-button——写了底色，QStyleSheetStyle
    // 就改画 ::up-arrow / ::down-arrow 规则（没有 image 什么都不画），不再调代理样式画箭头，箭头整个丢掉。钮的悬停 / 按下 / 禁用底色
    // 由 QuartzStyle::drawSpinButton 画（同时盖掉原来那块 Win95 式立体钮），箭头仍是代理样式画的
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
        "  width: 12px;"
        "  height: 12px;"
        "}"
    ).arg(t.colorSunken.name()).arg(t.colorText.name()).arg(t.colorBorder.name())   // 20261028 ZJH P3-a：%1 输入框底由面板改凹陷
     .arg(t.nRadiusSm).arg(t.nSpacingPx / 2).arg(t.colorAccent.name()).arg(t.colorTextFaint.name())   // 20261028 ZJH P3-a：圆角取小档、%7 禁用字
     .arg(t.colorNgText.name()).arg(t.colorWarnText.name());   // 20261022 ZJH 界面 P1-e：%8 NG 文字色、%9 警示文字色

    // ---- 20261028 ZJH P3-d（审核 V11）：原来没有规则、走 Windows 原生画法的几样——多行文本凹陷底、分组框标题嵌在线上、
    // 滑条细槽 + 强调色已走段 + 圆把手、进度条凹陷槽 + 强调色块。勾选框 / 单选框 / 树箭头不在这里写（写了 ::indicator 就归样式表画，
    // 要图片文件），归代理样式 QuartzStyle 按令牌画 ----
    str += QStringLiteral(
        "QPlainTextEdit, QTextEdit {"
        "  background-color: %1;"
        "  color: %2;"
        "  border: 1px solid %3;"
        "  border-radius: %4px;"
        "}"
        "QPlainTextEdit:focus, QTextEdit:focus {"
        "  border: 1px solid %5;"
        "}"
        // 20261028 ZJH 评审次要 8：标题放在边框线上方的外边距里（外边距 ≥ 一行字高），线不从字中间穿过；不给标题底色——分组框可能在面板上也可能在对话框底上
        "QGroupBox {"
        "  border: 1px solid %3;"
        "  border-radius: %6px;"
        "  margin-top: 20px;"
        "  padding-top: 4px;"
        "}"
        "QGroupBox::title {"
        "  subcontrol-origin: margin;"
        "  subcontrol-position: top left;"
        "  left: 8px;"
        "  top: 0px;"
        "  padding: 0px 2px;"
        "  color: %7;"
        "}"
        "QSlider::groove:horizontal {"
        "  height: 4px;"
        "  background-color: %3;"
        "  border-radius: 2px;"
        "}"
        "QSlider::sub-page:horizontal {"
        "  background-color: %5;"
        "  border-radius: 2px;"
        "}"
        "QSlider::handle:horizontal {"
        "  width: 14px;"
        "  height: 14px;"
        "  margin: -6px 0px;"
        "  border-radius: 8px;"
        "  background-color: %8;"
        "  border: 2px solid %5;"
        "}"
        "QSlider::groove:vertical {"
        "  width: 4px;"
        "  background-color: %3;"
        "  border-radius: 2px;"
        "}"
        "QSlider::add-page:vertical {"
        "  background-color: %5;"
        "  border-radius: 2px;"
        "}"
        "QSlider::handle:vertical {"
        "  width: 14px;"
        "  height: 14px;"
        "  margin: 0px -6px;"
        "  border-radius: 8px;"
        "  background-color: %8;"
        "  border: 2px solid %5;"
        "}"
        "QSlider::handle:disabled {"
        "  border-color: %9;"
        "}"
        "QSlider::sub-page:horizontal:disabled, QSlider::add-page:vertical:disabled {"
        "  background-color: %9;"
        "}"
        "QProgressBar {"
        "  background-color: %1;"
        "  color: %2;"
        "  border: 1px solid %3;"
        "  border-radius: %4px;"
        "  text-align: center;"
        "}"
        "QProgressBar::chunk {"
        "  background-color: %5;"
        "  border-radius: %4px;"
        "}"
    ).arg(t.colorSunken.name()).arg(t.colorText.name()).arg(t.colorBorder.name()).arg(t.nRadiusSm)   // 20261028 ZJH %1 凹陷底、%2 正文色、%3 边框色、%4 小圆角
     .arg(t.colorAccent.name()).arg(t.nRadiusPx).arg(t.colorTextDim.name()).arg(t.colorRaised.name())   // 20261028 ZJH %5 强调色、%6 中圆角、%7 分组标题次要字、%8 滑块把手凸起底
     .arg(t.colorTextFaint.name());   // 20261028 ZJH %9 禁用字

    // ---- 20261028 ZJH P3-e / g / h / i 部件（ThemedWidgets.h）：行内横幅三档（淡底 + 左 3 px 色条）、空状态的标题 / 说明字色、
    // 区块标题条（凸起底 + 下边线 + 粗字）。都用对象名选择器（类在 quartz::ui 命名空间里，裸类名选择器不命中——UIP1-qss-selectors）----
    str += QStringLiteral(
        "QFrame#inlineBanner {"
        "  border: none;"
        "  border-left: 3px solid %1;"
        "  border-radius: %2px;"
        "  background-color: %3;"
        "}"
        "QFrame#inlineBanner[level=\"warn\"] {"
        "  border-left: 3px solid %4;"
        "  background-color: %5;"
        "}"
        "QFrame#inlineBanner[level=\"error\"] {"
        "  border-left: 3px solid %6;"
        "  background-color: %7;"
        "}"
        "QLabel#emptyTitle {"
        "  color: %8;"
        "}"
        "QLabel#emptyDesc {"
        "  color: %9;"
        "}"
        "QFrame#regionHeader {"
        "  background-color: %10;"
        "  border: none;"
        "  border-bottom: 1px solid %11;"
        "}"
        "QLabel#regionTitle {"
        "  color: %8;"
        "}"
    ).arg(t.colorAccent.name()).arg(t.nRadiusSm).arg(t.colorBannerInfoBg.name())   // 20261028 ZJH %1 提示色条（强调色）、%2 小圆角、%3 提示淡底
     .arg(t.colorWarnText.name()).arg(t.colorBannerWarnBg.name())                  // 20261028 ZJH %4 警示色条、%5 警示淡底
     .arg(t.colorNgText.name()).arg(t.colorBannerErrorBg.name())                   // 20261028 ZJH %6 出错色条（NG 文字色）、%7 出错淡底
     .arg(t.colorText.name()).arg(t.colorTextDim.name())                           // 20261028 ZJH %8 空状态标题与区块标题的正文色、%9 空状态说明次要字
     .arg(t.colorRaised.name()).arg(t.colorBorder.name());                         // 20261028 ZJH %10 区块标题条凸起底、%11 下边线边框色

    // ---- 20261104 ZJH S2（设计 2026-11-03-quartz-field-layout-design §4 P1，原型 .chip）：工具库标题条下那一排常用签——胶囊、凸起底、细边，
    // 悬停强调色描边与字、按下凹底；签前那句「常用」次要字色。字号由控件 setFont 给（样式表不写字号，见 UIP1-theme-font）
    str += QStringLiteral(
        "QPushButton[chip=\"true\"] {"
        "  background-color: %1;"
        "  border: 1px solid %2;"
        "  border-radius: %3px;"
        "  padding: 1px %4px;"
        "}"
        "QPushButton[chip=\"true\"]:hover {"
        "  border-color: %5;"
        "  color: %5;"
        "}"
        "QPushButton[chip=\"true\"]:pressed {"
        "  background-color: %6;"
        "}"
        "QLabel#toolBoxQuickLabel {"
        "  color: %7;"
        "}"
    ).arg(t.colorRaised.name()).arg(t.colorBorder.name()).arg(t.nRadiusLg).arg(t.nSpace2)   // 20261104 ZJH %1 凸起底、%2 细边、%3 大圆角（签高约 20：胶囊）、%4 左右内边距 8
     .arg(t.colorAccent.name()).arg(t.colorSunken.name()).arg(t.colorTextDim.name());       // 20261104 ZJH %5 悬停强调色、%6 按下凹底、%7 「常用」次要字色

    // ---- 20261104 ZJH 调机界面重排 P4（设计 2026-11-03-quartz-field-layout-design §4 P4，原型 .camchip）：新建方案框检测行的相机小签——
    // 凸起底、细边、小圆角（不是按钮：点字不做事，只有右边的 × 去掉）；字号跟框里别的字（样式表不写字号，见 UIP1-theme-font）
    str += QStringLiteral(
        "QFrame[camChip=\"true\"] {"
        "  background-color: %1;"
        "  border: 1px solid %2;"
        "  border-radius: %3px;"
        "}"
    ).arg(t.colorRaised.name()).arg(t.colorBorder.name()).arg(t.nRadiusSm);   // 20261104 ZJH %1 凸起底、%2 细边（边框色）、%3 小圆角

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
        // 20261028 ZJH P3-a（原型 A）：页签不再是一块块带框的「贴纸」、选中整块主色实心——改成透明底、次要字，
        // 选中的那一张下沿 2 px 强调色 + 正文字色。选中态不改字重：粗字更宽，Qt 按常规字算的页签宽会把粗字切掉
        "QTabBar::tab {"
        "  background-color: transparent;"
        "  color: %5;"
        "  border: none;"
        "  border-bottom: 2px solid transparent;"
        "  border-top-left-radius: %3px;"
        "  border-top-right-radius: %3px;"
        "  padding: %6px %7px;"
        "}"
        "QTabBar::tab:selected {"
        // 20260907 ZJH U1-b Task 2：原来这格是刻意写死的 "color: white" 字面量……（P3-a 起选中态不再是主色实心，白字随之取消）
        "  color: %4;"
        "  border-bottom: 2px solid %8;"
        "}"
        "QTabBar::tab:!selected:hover {"
        "  color: %4;"
        "  background-color: %9;"
        "}"
    ).arg(t.colorPanel.name()).arg(t.colorBorder.name()).arg(t.nRadiusSm).arg(t.colorText.name())   // 20261028 ZJH %1 页签页面板底、%2 边框色、%3 小圆角、%4 正文字
     .arg(t.colorTextDim.name()).arg(t.nSpacingPx / 2).arg(t.nSpacingPx + t.nSpace1 / 2)   // 20261028 ZJH P3-a：%5 次要字、%6/%7 内边距
     .arg(t.colorAccent.name()).arg(t.colorRaised.name());                                 // 20261028 ZJH P3-a：%8 下划线强调色、%9 悬停底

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
        // （20261028 ZJH P3-a：页面底色加深后改取专用的 colorRowAlt，调色板那一句同步改了，仍同源）
        "  alternate-background-color: %7;"
        "}"
        // 20260907 ZJH T5 终审 I1 双保险：QPalette::HighlightedText 只覆盖原生绘制路径，QSS 的
        // color 属性优先级更高——不少这些控件的选中态实际吃的是这条规则而不是 QPalette，两处都要改，
        // 少一处就会出现"改了调色板、某个表格选中行字色却纹丝不动"的半修状态。U1-b Task 2：字面量改引 colorOnAccent（%6）
        "QTableWidget::item:selected, QTreeWidget::item:selected, QListWidget::item:selected {"
        "  background-color: %4;"
        "  color: %6;"
        "}"
        // 20261028 ZJH P3-a：表头凸起底（%8），与表身分得开（原来同是面板底）
        "QHeaderView::section {"
        "  background-color: %8;"
        "  color: %2;"
        "  border: 1px solid %3;"
        "  padding: %5px;"
        "  font-weight: bold;"
        "}"
    ).arg(t.colorPanel.name()).arg(t.colorText.name()).arg(t.colorBorder.name())
     .arg(t.colorPrimary.name()).arg(t.nSpacingPx / 2).arg(t.colorOnAccent.name())
     .arg(t.colorRowAlt.name())   // 20260907 ZJH 终审 Ruling 23：%7 交替行底色，追加在链尾、已有 %1-%6 序号一个没动（20261028 ZJH P3-a：改取隔行令牌）
     .arg(t.colorRaised.name());  // 20261028 ZJH P3-a：%8 表头凸起底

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
    ).arg(QStringLiteral("transparent")).arg(t.colorRaised.name()).arg(t.colorBorder.name()).arg(qMax(2, t.nRadiusPx / 2));   // 20261028 ZJH P3-a：槽透明（原来页面底色，面板里一条黑槽太重）、把手凸起底

    // ---- QToolTip：面板底、边框 ----
    str += QStringLiteral(
        "QToolTip {"
        "  background-color: %1;"
        "  color: %2;"
        "  border: 1px solid %3;"
        "  padding: %4px;"
        "}"
    ).arg(t.colorRaised.name()).arg(t.colorText.name()).arg(t.colorBorder.name()).arg(t.nSpacingPx / 2);   // 20261028 ZJH P3-a：浮层凸起底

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
    // 20261028 ZJH P3-c 评审：顶栏用户 chip 要按对象名找（tbUser），同一套样式
    str += QStringLiteral(
        "QLabel#chip, QLabel#tbUser {"
        "  background-color: %1;"
        "  border: 1px solid %2;"
        "  border-radius: %3px;"
        "  color: %4;"
        "  padding: 2px %5px;"
        "}"
    ).arg(t.colorPanel.name()).arg(t.colorBorder.name()).arg(t.nRadiusLg)   // 20261028 ZJH P3-a：小圆角标签改大圆角（近胶囊，原型 A）
     .arg(t.colorTextDim.name()).arg(t.nSpacingPx);

    // ---- QLabel#title：面板标题，字号用 nTitleFontPt（比正文大一档），颜色仍是主文字色、加粗突出层级 ----
    str += QStringLiteral(
        "QLabel#title {"
        "  font-size: %1pt;"
        "  font-weight: bold;"
        "  color: %2;"
        "}"
    ).arg(t.nTitleFontPt).arg(t.colorText.name());

    return str;  // 20261031 ZJH 交回拼好的样式表
}

}
