#pragma once
// ============================================================================
// 20260927 ZJH ②：引用类下拉（输入图键）没焦点时不吃滚轮——滚动属性表经过它，选中项会被滚轮换掉并立刻热更新到产线
//（顶栏配方下拉早就挡过同一个坑）。有焦点时照常：用户点进去再滚是有意的
// 20261012 ZJH Q8 评审 B-I2：从 PropertyPanel.cpp 挪成公共头，机台页设置栏的数值框也装（滚设置栏时指针经过数值框，
// 滚一格就改值、写方案、记审计）。
// 用法：控件先 setFocusPolicy(Qt::StrongFocus)（缺省 WheelFocus 时 QApplication 在过滤器之前就把焦点给了它，守卫拦不住），
// 再 installEventFilter(new WheelGuard(控件))。吞掉的滚轮标成 ignore：QApplication 接着交给父控件，外层滚动区照常滚
// ============================================================================
#include <QEvent>
#include <QObject>
#include <QWidget>

namespace quartz::ui {

class WheelGuard : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject* pObj, QEvent* pEvent) override {
        // 20261012 ZJH 只管滚轮
        if (pEvent->type() == QEvent::Wheel) {
            auto* pWidget = qobject_cast<QWidget*>(pObj);   // 20261012 ZJH 装在谁身上
            if (pWidget && !pWidget->hasFocus()) { pEvent->ignore(); return true; }   // 吞掉，交给外层滚动
        }
        return QObject::eventFilter(pObj, pEvent);   // 20261012 ZJH 别的事件照常
    }
};

}  // namespace quartz::ui
