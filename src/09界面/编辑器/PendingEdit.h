#pragma once
// 20260925 ZJH P1 复查 R4：**按快捷键试跑之前，先把正在输入的那个值提交掉**。
//
// 属性面板的输入框在 editingFinished（失焦或回车）时才提交——这是有意的，逐字提交会把每次按键都下发一遍。
// 鼠标点「试跑」按钮时，按钮抢走焦点，输入框失焦、先提交，没问题；
// 而 A4 加的 F5/F6 是窗口级快捷键，**焦点还留在输入框里**：阈值从 40 敲成 60 没回车、直接按 F5，
// 跑的还是 40，画面上看起来"改了没用"——工程师会顺着这个错觉去改别的参数。
//
// 做法：把焦点拿走（输入框收到 FocusOut → editingFinished → 同步提交），再还给它。
// 只在**用户按键/点按钮触发的试跑入口**调，绝不放进 runLocal：改参数后的自动试跑也走 runLocal，
// 那时用户可能正在下一个框里打字，拿走焦点就把他敲了一半的值提交了
#include <QApplication>
#include <QPointer>
#include <QWidget>

namespace quartz::ui {

inline void commitPendingEdit() {
    // 20260925 ZJH QPointer：失焦提交可能连锁关掉编辑器（项视图的委托编辑器失焦即销毁），还焦点前要确认它还在
    const QPointer<QWidget> pFocus = QApplication::focusWidget();
    if (!pFocus) return;   // 没有焦点控件：没有在输入的东西
    pFocus->clearFocus();  // FocusOut → QLineEdit / QAbstractSpinBox 发 editingFinished → 属性面板同步提交
    // 20260925 ZJH 还回去，光标留在原处，用户可以接着改；已隐藏/禁用（提交触发了重摆）就不还了
    if (pFocus && pFocus->isVisible() && pFocus->isEnabled()) pFocus->setFocus(Qt::OtherFocusReason);
}

}
