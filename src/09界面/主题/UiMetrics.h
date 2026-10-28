#pragma once
// 20261028 ZJH P3-a 视觉体系（设计 2026-10-28-quartz-p3-visual-system-design.md §1.3）：刻度与字号角色的小帮手。
// 界面代码要放大缩小字、留边距时报角色 / 刻度档位，不再自己写磅数和像素数（审核 V1 / V10：边距 25 种组合、字号各写各的）
#include "Theme.h"

#include <QMargins>
#include <QWidget>

namespace quartz::ui {

// 20261028 ZJH 按角色设字体（字号取令牌；深浅两套字号相同，切主题不必重设）
inline void applyFontRole(QWidget* pWidget, FontRole role) {
    if (!pWidget) return;                                                       // 20261028 ZJH 空指针：什么都不做
    pWidget->setFont(Theme::fontFor(Theme::instance().tokens(), role));         // 20261028 ZJH 换成令牌里的字号与粗细
}

// 20261028 ZJH 四边同宽的边距（n 取 nSpace1..5 之一）
inline QMargins uniformMargins(int n) {
    return QMargins(n, n, n, n);   // 20261028 ZJH 左上右下
}

// 20261028 ZJH P3-i：左右一样、上下一样的边距（nH 左右、nV 上下，各取 nSpace1..5 之一或 0）
inline QMargins hvMargins(int nH, int nV) {   // 20261028 ZJH 返回左右 nH、上下 nV 的边距
    return QMargins(nH, nV, nH, nV);   // 20261028 ZJH 左上右下
}

// 20261028 ZJH P3-i（审核 V10）：取刻度令牌的简写——界面代码留边距 / 间隔 / 圆角时写 uiTokens().nSpace2、uiTokens().nRadiusSm，
// 不再写 4 / 6 / 8 这类字面量。刻度在深浅两套主题里同值，构造时取一次即可，不必订阅切主题（颜色不在此列：颜色要跟主题）
inline const ThemeTokens& uiTokens() {   // 20261028 ZJH 返回当前令牌
    return Theme::instance().tokens();   // 20261028 ZJH 当前主题的令牌（返回引用：Theme 单例常驻）
}

}
