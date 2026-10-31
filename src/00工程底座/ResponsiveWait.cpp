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
    explicit WaitGate(const std::atomic<bool>* pDone) : m_pDone(pDone) {}  // 20261031 ZJH pDone 指向等待做完的标志，做完之后一律放行

    // 20261021 ZJH 被推迟的关窗请求，等完之后补投一次 close()（QWidget / QWindow 都有这个槽；本类只依赖 QtCore，按名字调）
    void replayDeferredCloses() {
        // 20261031 ZJH 逐个补投被推迟的关窗
        for (const QPointer<QObject>& p : m_vecClose) {
            if (p) QMetaObject::invokeMethod(p.data(), "close", Qt::QueuedConnection);   // 20261021 ZJH 还活着才补
        }
        m_vecClose.clear();  // 20261031 ZJH 补投过了，清空
    }

protected:
    // 20261031 ZJH 应用对象上的事件过滤：等待没做完时吞掉用户输入、推迟关窗
    bool eventFilter(QObject* pObj, QEvent* pEv) override {
        if (m_pDone->load()) return false;   // 20261021 ZJH 等待做完了：什么都不挡
        // 20261031 ZJH 按事件类型分别处置
        switch (pEv->type()) {
            // 20261021 ZJH 用户输入（鼠标 / 键盘 / 滚轮 / 触摸 / 手写笔 / 快捷键 / 右键菜单 / 拖放）：吞掉
            case QEvent::MouseButtonPress:   // 20261031 ZJH 鼠标按下
            case QEvent::MouseButtonRelease:  // 20261031 ZJH 鼠标松开
            case QEvent::MouseButtonDblClick:  // 20261031 ZJH 鼠标双击
            case QEvent::MouseMove:            // 20261031 ZJH 鼠标移动
            case QEvent::KeyPress:             // 20261031 ZJH 按键按下
            case QEvent::KeyRelease:           // 20261031 ZJH 按键松开
            case QEvent::ShortcutOverride:     // 20261031 ZJH 快捷键预判
            case QEvent::Shortcut:             // 20261031 ZJH 快捷键
            case QEvent::Wheel:                // 20261031 ZJH 滚轮
            case QEvent::TouchBegin:           // 20261031 ZJH 触摸开始
            case QEvent::TouchUpdate:          // 20261031 ZJH 触摸移动
            case QEvent::TouchEnd:             // 20261031 ZJH 触摸结束
            case QEvent::TabletPress:          // 20261031 ZJH 手写笔按下
            case QEvent::TabletRelease:        // 20261031 ZJH 手写笔抬起
            case QEvent::TabletMove:           // 20261031 ZJH 手写笔移动
            case QEvent::ContextMenu:          // 20261031 ZJH 右键菜单
            case QEvent::DragEnter:            // 20261031 ZJH 拖入
            case QEvent::DragMove:             // 20261031 ZJH 拖动中
            case QEvent::Drop:                 // 20261031 ZJH 放下
                return true;   // 20261021 ZJH 吞掉
            case QEvent::Close:                // 20261031 ZJH 关窗请求
                // 20261021 ZJH 关窗（标题栏 ×、系统要求关）：推迟——等待做完才补投；窗口与控件两种都可能先收到
                if (pObj->isWidgetType() || pObj->isWindowType()) {
                    pEv->ignore();                        // 20261021 ZJH 这一次不关
                    m_vecClose.push_back(QPointer<QObject>(pObj));   // 20261021 ZJH 记下来，等完补投
                    return true;                          // 20261021 ZJH 不往下交
                }
                return false;   // 20261031 ZJH 不是窗口也不是控件：照常交下去
            default:            // 20261031 ZJH 其余事件
                return false;   // 20261021 ZJH 定时器、排队调用、重画、系统消息照常
        }
    }

private:
    const std::atomic<bool>* m_pDone;   // 20261021 ZJH 等待做完没有（借用，比本对象活得久）
    QVector<QPointer<QObject>> m_vecClose;   // 20261021 ZJH 被推迟的关窗请求
};

}   // namespace

void ResponsiveWait::setEnabled(bool bOn) { s_bEnabled.store(bOn); }  // 20261031 ZJH 开或关，组合根调

bool ResponsiveWait::enabled() { return s_bEnabled.load(); }          // 20261031 ZJH 此刻开着没有

bool ResponsiveWait::active() { return s_nDepth.load() > 0; }         // 20261031 ZJH 嵌套深度大于 0 = 正在局部等待里

// 20261031 ZJH 跑一段会阻塞的纯等待：条件满足时放临时线程、主线程局部循环里等，否则就地调
void ResponsiveWait::run(const std::function<void()>& fn) {
    QCoreApplication* pApp = QCoreApplication::instance();   // 20261021 ZJH 应用对象（没有 = 不能开局部循环）
    const bool bOnMain = pApp && QThread::currentThread() == pApp->thread();   // 20261021 ZJH 在不在主线程
    // 20261021 ZJH 没打开 / 不在主线程 / 已经在一个等待里（嵌套的等待就地做：外层那个已经在挡输入了，再开一层只是多一条线程）
    if (!s_bEnabled.load() || !bOnMain || s_nDepth.load() > 0) {
        fn();     // 20261021 ZJH 与原来逐字相同
        return;   // 20261031 ZJH 就地做完，直接返回
    }
    ++s_nDepth;   // 20261021 ZJH 进等待（关窗、统计据此避让）
    struct DepthScope { ~DepthScope() { --s_nDepth; } } depthScope;   // 20261021 ZJH 不论怎么出去都减回来
    std::atomic<bool> bDone{false};   // 20261021 ZJH 临时线程跑完没有
    std::exception_ptr pEx;           // 20261021 ZJH 临时线程上抛出的异常（跑完之后才读：join 保证可见）
    QEventLoop loop;                  // 20261021 ZJH 局部循环（比临时线程活得久：下面先 join 再出作用域）
    WaitGate gate(&bDone);            // 20261021 ZJH 输入闸
    pApp->installEventFilter(&gate);  // 20261021 ZJH 装上
    // 20261031 ZJH 临时线程：跑纯等待，异常留给调用线程，跑完叫醒局部循环
    std::thread worker([&fn, &bDone, &pEx, &loop] {
        // 20261031 ZJH 接住 fn 抛出的任何异常
        try {
            fn();   // 20261021 ZJH 纯等待
        } catch (...) {                       // 20261031 ZJH fn 抛了异常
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
