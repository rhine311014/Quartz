#pragma once
#include "ThemeTokens.h"
#include <QObject>

namespace quartz::ui {

// 20260906 ZJH 主题单例：apply 生成 QSS + QPalette 应用到 qApp，发 changed；QSettings("Quartz","Quartz") 键 ui/theme 记住。
// 只在主线程用（QSS/QPalette 的应用本来就只能在主线程）
class Theme : public QObject {
    Q_OBJECT
public:
    static Theme& instance();
    void apply(ThemeKind kind);                 // 生成并应用；kind 相同也重新应用（控件可能新建）
    void applyFromSettings();                   // 读 QSettings，缺省 Dark
    void toggle();                              // Dark ↔ Light 并记住
    ThemeKind current() const { return m_tokens.kind; }
    const ThemeTokens& tokens() const { return m_tokens; }
    static QString buildStyleSheet(const ThemeTokens& t);   // 20260906 ZJH 纯函数，测试直接调
    static void setSettingsScope(const QString& strOrg, const QString& strApp);   // 20260906 ZJH 测试用：换到临时作用域，不污染用户设置
signals:
    void changed(const quartz::ui::ThemeTokens& tokens);
private:
    Theme() = default;
    ThemeTokens m_tokens = darkTokens();
    static QString s_strOrg, s_strApp;
};

}
