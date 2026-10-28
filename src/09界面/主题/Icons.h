#pragma once
// 20261028 ZJH P3-b 视觉体系（设计 2026-10-28-quartz-p3-visual-system-design.md §2，审核 V6 / V15）：界面图标。
//
// 图标是 resources/icons 下的 Lucide SVG（stroke="currentColor"），编进资源 :/icons/<名字>.svg。这里负责三件事：
//   着色——把 currentColor 换成令牌色（按「语气」取：正文 / 次要 / 强调 / OK / NG / 警示 / 彩底白字）；
//   按屏幕缩放比渲染——150% 屏上按 24 物理像素画 16 逻辑像素的图标，不拉伸、不发糊；
//   缓存——（名字, 颜色, 尺寸, 缩放比）一份位图，切主题时清掉。
// 按钮用 themedIcon：图标引擎在**画的那一刻**按当前主题取色，切深浅不用逐个按钮重设图标；禁用态自动取禁用字色、选中（勾上的分段按钮，
// 主色实心底）自动取彩底白字。只要一张位图的地方（QLabel、自绘）用 iconImage
#include "ThemeTokens.h"

#include <QColor>
#include <QIcon>
#include <QImage>
#include <QString>
#include <QStringList>

namespace quartz::ui {

// 20261028 ZJH 图标的语气：取令牌里的哪个颜色
enum class IconTone { Text, Dim, Faint, Accent, Ok, Ng, Warn, OnAccent, OnWarn };   // 20261028 ZJH 评审：OnWarn = 琥珀实心底上的深色

QColor iconToneColor(const ThemeTokens& t, IconTone tone);   // 20261028 ZJH 语气 → 令牌色（纯函数）
bool iconExists(const QString& strName);                     // 20261028 ZJH 资源里有没有这个图标
QStringList iconNames();                                     // 20261028 ZJH 资源里全部图标名（排序）

// 20261028 ZJH 着色后渲染成位图：nSizePx 是逻辑像素边长，dDpr 是屏幕缩放比（位图实际边长 = nSizePx × dDpr，并记下缩放比）。
// 名字不存在返回空图（只警告一次，不崩）。只在主线程用
QImage iconImage(const QString& strName, const QColor& color, int nSizePx = 16, qreal dDpr = 1.0);

// 20261028 ZJH 跟主题走的图标：tone 是平时的颜色，toneChecked 是勾上（QIcon::On）时的颜色；禁用一律禁用字色
QIcon themedIcon(const QString& strName, IconTone tone = IconTone::Text, IconTone toneChecked = IconTone::OnAccent);

int iconCacheSize();     // 20261028 ZJH 缓存里有几张位图（测试用）
void clearIconCache();   // 20261028 ZJH 清缓存（Theme::apply 切主题时调）

}
