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

// 20261031 ZJH 滚轮守卫：装在控件上，控件没焦点时把滚轮让给外层滚动区
class WheelGuard : public QObject {
public:
    using QObject::QObject;  // 20261031 ZJH 沿用 QObject 的构造，父对象即被守卫的控件
    // 20261031 ZJH 事件过滤：没焦点时吞掉滚轮并标成 ignore，返回真表示这条事件到此为止
    bool eventFilter(QObject* pObj, QEvent* pEvent) override {
        // 20261012 ZJH 只管滚轮
        if (pEvent->type() == QEvent::Wheel) {
            auto* pWidget = qobject_cast<QWidget*>(pObj);   // 20261012 ZJH 装在谁身上
            if (pWidget && !pWidget->hasFocus()) { pEvent->ignore(); return true; }   // 吞掉，交给外层滚动
        }
        return QObject::eventFilter(pObj, pEvent);   // 20261012 ZJH 别的事件照常
    }
};

// 20261112 ZJH 走查修复二（评审建议 8）：装守卫的两步合成一个内联函数——先把焦点策略改成 StrongFocus（点击或 Tab 才拿焦点；不改的话控件自己的缺省策略可能是
// WheelFocus，QApplication 在过滤器之前就按滚轮把焦点给了它，守卫就拦不住），再装 WheelGuard（以控件为父对象，随控件销毁）。
// 别处各自留着的同名做法（guardWheel）不动
inline void installWheelGuard(QWidget* pWidget) {
    pWidget->setFocusPolicy(Qt::StrongFocus);          // 20261112 ZJH 点击 / Tab 才拿焦点，滚轮不给焦点
    pWidget->installEventFilter(new WheelGuard(pWidget));   // 20261112 ZJH 没焦点的滚轮让给外层滚动区
}

}  // namespace quartz::ui
