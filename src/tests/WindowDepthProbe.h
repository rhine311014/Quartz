#pragma once
// 20261027 ZJH P2-h1（设计 docs/superpowers/specs/2026-10-27-quartz-p2h-window-flatten-design.md §1）：窗口层级量尺——界面子进程场景里装一个应用级事件过滤器，
// 每次有顶层窗口露面时数一下此刻露着的应用窗口（主窗口、对话框、消息框、选文件框、Qt::Window 部件；不算提示气泡、弹出菜单、启动画面），记最大值。
// 用法：WindowDepthProbe probe; ……做一串调机动作……; expect(probe.maxDepth() <= 2, …)；reset() 从此刻重新记
#include <QApplication>
#include <QEvent>
#include <QObject>
#include <QStringList>
#include <QWidget>

namespace quartz::test {

class WindowDepthProbe : public QObject {
public:
    WindowDepthProbe() { qApp->installEventFilter(this); reset(); }
    ~WindowDepthProbe() override { qApp->removeEventFilter(this); }
    void reset() {
        m_nMax = depthNow();
        m_lstAtMax = windowsNow();
    }
    int maxDepth() const { return m_nMax; }
    QStringList windowsAtMax() const { return m_lstAtMax; }   // 最深那一刻露着哪些窗口（类名 / 对象名，失败信息用）
    // 此刻露着的应用窗口数
    static int depthNow() { return static_cast<int>(windowsNow().size()); }
    static QStringList windowsNow() {
        QStringList lst;
        for (QWidget* w : QApplication::topLevelWidgets()) {
            if (!w->isVisible() || !w->isWindow()) continue;
            const Qt::WindowType eType = w->windowType();
            if (eType == Qt::ToolTip || eType == Qt::Popup || eType == Qt::SplashScreen || eType == Qt::Desktop) continue;   // 气泡 / 菜单 / 启动画面不算
            lst << QStringLiteral("%1(%2)").arg(QString::fromLatin1(w->metaObject()->className()), w->objectName());
        }
        return lst;
    }

protected:
    bool eventFilter(QObject* pObj, QEvent* pEv) override {
        if (pEv->type() == QEvent::Show) {
            auto* w = qobject_cast<QWidget*>(pObj);
            if (w && w->isWindow()) {
                const QStringList lst = windowsNow();
                if (lst.size() > m_nMax) {
                    m_nMax = static_cast<int>(lst.size());
                    m_lstAtMax = lst;
                }
            }
        }
        return QObject::eventFilter(pObj, pEv);
    }

private:
    int m_nMax = 0;
    QStringList m_lstAtMax;
};

}   // namespace quartz::test
