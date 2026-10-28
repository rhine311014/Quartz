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

}
