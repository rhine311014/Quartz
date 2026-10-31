#pragma once
#include "ThemeTokens.h"
#include <QFont>     // 20261022 ZJH 界面 P1-a：appFont 的返回类型
#include <QObject>

namespace quartz::ui {

// 20260906 ZJH 主题单例：apply 生成 QSS + QPalette 应用到 qApp，发 changed；QSettings("Quartz","Quartz") 键 ui/theme 记住。
// 只在主线程用（QSS/QPalette 的应用本来就只能在主线程）
class Theme : public QObject {
    Q_OBJECT
public:
    static Theme& instance();                   // 20261031 ZJH 取全程序唯一的主题对象
    void apply(ThemeKind kind);                 // 生成并应用；kind 相同也重新应用（控件可能新建）
    void applyFromSettings();                   // 读 QSettings，缺省 Dark
    void toggle();                              // Dark ↔ Light 并记住
    ThemeKind current() const { return m_tokens.kind; }     // 20261031 ZJH 当前是深色还是浅色
    const ThemeTokens& tokens() const { return m_tokens; }  // 20261031 ZJH 当前这一套颜色与尺寸令牌
    static QString buildStyleSheet(const ThemeTokens& t);   // 20260906 ZJH 纯函数，测试直接调
    static QFont appFont(const ThemeTokens& t);              // 20261022 ZJH 界面 P1-a：应用正文字体（字族 + 正文字号），apply 里设给 QApplication
    static QFont fontFor(const ThemeTokens& t, FontRole role);   // 20261028 ZJH P3-a：按角色取字体（纯函数，测试直接调）
    static void setSettingsScope(const QString& strOrg, const QString& strApp);   // 20260906 ZJH 测试用：换到临时作用域，不污染用户设置
signals:
    void changed(const quartz::ui::ThemeTokens& tokens);         // 20261031 ZJH 主题应用完后发出，带新一套令牌，自绘控件据此重画
private:
    Theme() = default;                       // 20261031 ZJH 只能经 instance 取，不许外部构造
    // 20261022 ZJH 界面 P1-f：对话框的系统标题栏随主题深浅（Windows 上设 DWM 深色标题栏属性；只动标题栏，不碰控件的原生画法）
    static void installTitleBarFollower();   // 装应用级事件过滤：顶层窗口显示时套一次（只装一次）
    static void applyTitleBars(bool bDark);  // 此刻已显示的顶层窗口跟着换（切主题时）
    ThemeTokens m_tokens = darkTokens();     // 20261031 ZJH 当前令牌，启动时先按深色
    static QString s_strOrg, s_strApp;       // 20261031 ZJH 读写设置用的组织名与应用名，测试可换成临时作用域
};

}
