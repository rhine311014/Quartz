// 20261021 ZJH HC13-P2：界面线程上的慢等待不冻界面（见 ResponsiveWait.h 头注）
#include "ResponsiveWait.h"

#include <QCoreApplication>
#include <QEvent>
#include <QEventLoop>
#include <QMetaObject>
#include <QPointer>
#include <QThread>
#include <QVector>

#include <atomic>
#include <exception>
#include <thread>

namespace quartz::foundation {

namespace {

std::atomic<bool> s_bEnabled{false};   // 20261021 ZJH 组合根开没开
// 20261021 ZJH 主线程上嵌套了几层等待（只在主线程上改；评审 A-N9：别的线程会经 active() 读它——无头 / 用例里装配器的重入闸——用原子免得数据竞争）
std::atomic<int> s_nDepth{0};

// 20261021 ZJH 局部循环期间装在应用对象上的过滤器：吞掉**合成的**用户输入（QTest / 自动化脚本 sendEvent 不经系统消息队列，
// ExcludeUserInputEvents 管不到它们）、推迟关窗。真实的鼠标键盘由 ExcludeUserInputEvents 留在系统消息队列里，等完之后照常处理
//（评审 A-N9：是「推迟」不是「丢」——等完之后那一下点击落在已经变了的界面上，按钮此刻多半是灰的或换了字，按现状处理）。
// 等待做完（bDone）之后一律放行：局部循环里要是有人弹了模态框，等待一做完那个框就能点（否则框关不掉、栈退不回来，局部循环永远等不到返回）
class WaitGate : public QObject {
public:
    explicit WaitGate(const std::atomic<bool>* pDone) : m_pDone(pDone) {}

    // 20261021 ZJH 被推迟的关窗请求，等完之后补投一次 close()（QWidget / QWindow 都有这个槽；本类只依赖 QtCore，按名字调）
    void replayDeferredCloses() {
        for (const QPointer<QObject>& p : m_vecClose) {
            if (p) QMetaObject::invokeMethod(p.data(), "close", Qt::QueuedConnection);   // 20261021 ZJH 还活着才补
        }
        m_vecClose.clear();
    }

protected:
    bool eventFilter(QObject* pObj, QEvent* pEv) override {
        if (m_pDone->load()) return false;   // 20261021 ZJH 等待做完了：什么都不挡
        switch (pEv->type()) {
            // 20261021 ZJH 用户输入（鼠标 / 键盘 / 滚轮 / 触摸 / 手写笔 / 快捷键 / 右键菜单 / 拖放）：吞掉
            case QEvent::MouseButtonPress:
            case QEvent::MouseButtonRelease:
            case QEvent::MouseButtonDblClick:
            case QEvent::MouseMove:
            case QEvent::KeyPress:
            case QEvent::KeyRelease:
            case QEvent::ShortcutOverride:
            case QEvent::Shortcut:
            case QEvent::Wheel:
            case QEvent::TouchBegin:
            case QEvent::TouchUpdate:
            case QEvent::TouchEnd:
            case QEvent::TabletPress:
            case QEvent::TabletRelease:
            case QEvent::TabletMove:
            case QEvent::ContextMenu:
            case QEvent::DragEnter:
            case QEvent::DragMove:
            case QEvent::Drop:
                return true;   // 20261021 ZJH 吞掉
            case QEvent::Close:
                // 20261021 ZJH 关窗（标题栏 ×、系统要求关）：推迟——等待做完才补投；窗口与控件两种都可能先收到
                if (pObj->isWidgetType() || pObj->isWindowType()) {
                    pEv->ignore();                        // 20261021 ZJH 这一次不关
                    m_vecClose.push_back(QPointer<QObject>(pObj));   // 20261021 ZJH 记下来，等完补投
                    return true;                          // 20261021 ZJH 不往下交
                }
                return false;
            default:
                return false;   // 20261021 ZJH 定时器、排队调用、重画、系统消息照常
        }
    }

private:
    const std::atomic<bool>* m_pDone;   // 20261021 ZJH 等待做完没有（借用，比本对象活得久）
    QVector<QPointer<QObject>> m_vecClose;   // 20261021 ZJH 被推迟的关窗请求
};

}   // namespace

void ResponsiveWait::setEnabled(bool bOn) { s_bEnabled.store(bOn); }

bool ResponsiveWait::enabled() { return s_bEnabled.load(); }

bool ResponsiveWait::active() { return s_nDepth.load() > 0; }

void ResponsiveWait::run(const std::function<void()>& fn) {
    QCoreApplication* pApp = QCoreApplication::instance();   // 20261021 ZJH 应用对象（没有 = 不能开局部循环）
    const bool bOnMain = pApp && QThread::currentThread() == pApp->thread();   // 20261021 ZJH 在不在主线程
    // 20261021 ZJH 没打开 / 不在主线程 / 已经在一个等待里（嵌套的等待就地做：外层那个已经在挡输入了，再开一层只是多一条线程）
    if (!s_bEnabled.load() || !bOnMain || s_nDepth.load() > 0) {
        fn();     // 20261021 ZJH 与原来逐字相同
        return;
    }
    ++s_nDepth;   // 20261021 ZJH 进等待（关窗、统计据此避让）
    struct DepthScope { ~DepthScope() { --s_nDepth; } } depthScope;   // 20261021 ZJH 不论怎么出去都减回来
    std::atomic<bool> bDone{false};   // 20261021 ZJH 临时线程跑完没有
    std::exception_ptr pEx;           // 20261021 ZJH 临时线程上抛出的异常（跑完之后才读：join 保证可见）
    QEventLoop loop;                  // 20261021 ZJH 局部循环（比临时线程活得久：下面先 join 再出作用域）
    WaitGate gate(&bDone);            // 20261021 ZJH 输入闸
    pApp->installEventFilter(&gate);  // 20261021 ZJH 装上
    std::thread worker([&fn, &bDone, &pEx, &loop] {
        try {
            fn();   // 20261021 ZJH 纯等待
        } catch (...) {
            pEx = std::current_exception();   // 20261021 ZJH 留给调用线程重抛
        }
        bDone.store(true);   // 20261021 ZJH 做完了（闸门从此放行）
        // 20261021 ZJH 叫醒局部循环：排队调用在局部循环开跑之前到也不丢（开跑时就处理）；循环对象在 join 之后才析构
        QMetaObject::invokeMethod(&loop, "quit", Qt::QueuedConnection);
    });
    // 20261021 ZJH 局部循环：排除用户输入（系统消息队列里的点击按键留着，等完再处理）。
    // 返回了却没做完 = 有人叫全部循环退出（QCoreApplication::exit）：不空转，下面 join 同步等完
    if (!bDone.load()) loop.exec(QEventLoop::ExcludeUserInputEvents);
    worker.join();                    // 20261021 ZJH 等临时线程彻底退出
    pApp->removeEventFilter(&gate);   // 20261021 ZJH 摘掉输入闸
    gate.replayDeferredCloses();      // 20261021 ZJH 被推迟的关窗补投
    if (pEx) std::rethrow_exception(pEx);   // 20261021 ZJH 异常原样交回调用线程
}

}
