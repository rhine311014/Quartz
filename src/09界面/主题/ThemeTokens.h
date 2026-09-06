#pragma once
#include <QColor>
#include <QMetaType>
#include <QString>

namespace quartz::ui {

enum class ThemeKind { Dark, Light };

// 20260906 ZJH 主题令牌（U1 设计 §4）：所有界面颜色与尺寸只从这里取，QSS 由它生成，自绘控件订阅它。
// 两套主题只换值不换字段，所以任何控件写一次就同时支持深浅
struct ThemeTokens {
    ThemeKind kind = ThemeKind::Dark;
    QColor colorBg, colorPanel, colorBorder, colorText, colorTextDim;
    QColor colorPrimary, colorAccent;
    QColor colorOk, colorNg, colorMissing, colorSelected;
    QColor colorNodeAcquire, colorNodeLocate, colorNodeMeasure, colorNodeCode, colorNodeJudge, colorNodeOther;
    QColor colorImageBg;          // 图像视图底色（深色纯黑、浅色深灰，图像区永远是暗的）
    int    nRadiusPx = 6;
    int    nSpacingPx = 8;
    int    nFontPt = 10;          // 正文
    int    nTitleFontPt = 12;     // 面板标题
    int    nVerdictFontPt = 72;   // 判定块，架构 §10 下限
    QString strFontFamily = QStringLiteral("Microsoft YaHei UI");
};

ThemeTokens darkTokens();
ThemeTokens lightTokens();
const char* themeKindName(ThemeKind kind);              // "dark" / "light"
bool themeKindFromName(const QString& strName, ThemeKind* pOut);

}

// 20260906 ZJH 放命名空间外（Qt 元类型注册宏本身要求全局作用域可见的完整类型名）：changed 信号带
// ThemeTokens 值语义参数，QueuedConnection（跨线程/事件循环排队投递）场景要求参数类型已注册元类型，
// 现在信号连接都在主线程直连用不到，但注册一次成本为零、以后要用不必回头补
Q_DECLARE_METATYPE(quartz::ui::ThemeTokens)
