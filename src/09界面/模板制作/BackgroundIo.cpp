// 20261015 ZJH Q12c-T3 界面层的后台读写线程（见头文件）
#include "BackgroundIo.h"

#include "CrashGuard.h"   // 线程入口装崩溃守卫（MSVC 的 set_terminate 按线程生效）；异常描述
#include "Logger.h"       // QZ_LOGW

#include <QCoreApplication>   // 收尾投回 qApp 所在线程（界面线程）
#include <QMetaObject>
#include <QThread>            // 20261015 ZJH Q12c 评审 A-M8：断言 post / shutdown 在界面线程上调

#include <algorithm>            // std::max
#include <chrono>               // 限时等
#include <condition_variable>   // 有活 / 收工
#include <deque>                // 排队的活
#include <exception>            // std::current_exception
#include <mutex>
#include <utility>              // std::move / std::pair

namespace quartz::ui {

// 20261015 ZJH 与线程共享的状态：BackgroundIo 与它的线程各持一份 shared_ptr，谁后走谁放
struct BackgroundIoState {
    std::mutex mtx;                    // 20261015 ZJH 保护下面除两个原子量之外的全部
    std::condition_variable cvWork;    // 20261015 ZJH 有活 / 要停
    std::condition_variable cvExit;    // 20261015 ZJH 线程函数退出了
    std::deque<std::pair<BackgroundIo::Work, BackgroundIo::Failed>> deqWork;   // 20261015 ZJH 排队的活（先来先跑）
    bool bStop = false;                // 20261015 ZJH 要停：线程看到就退，没开始的活不跑
    bool bClosed = false;              // 20261015 ZJH 信箱关了：收尾一律不投，已投出去的到了也不跑
    bool bExited = false;              // 20261015 ZJH 线程函数已退出
    QString strName;                   // 20261015 ZJH 名字（日志用）
    std::atomic_bool bCancel{false};   // 20261015 ZJH 取消标志（活自己看；停的时候置位）
    std::atomic_int nOutstanding{0};   // 20261015 ZJH 没了结的活：排队 + 在跑 + 投出去还没跑的收尾（用例等它归零）
};

namespace {

// 20261015 ZJH Q12c 评审 A-M8：post / shutdown 必须在 qApp 所在的线程上调（收尾的「看信箱 → 跑」与关信箱同线程才不交错）。没有 qApp 时不查
bool onAppThread() {
    QCoreApplication* pApp = QCoreApplication::instance();   // 20261015 ZJH 界面线程 = qApp 所在线程
    return !pApp || QThread::currentThread() == pApp->thread();   // 20261015 ZJH 没有 qApp（纯单元台架）也放过
}

// 20261015 ZJH 把收尾投回界面线程。信箱关了、没有 qApp、没有收尾：就地了结（计数减一）。
// 持着共享锁投递——与 shutdown 关信箱互斥：shutdown 返回之后不会再有新的投递
void deliver(const std::shared_ptr<BackgroundIoState>& pState, BackgroundIo::Done fnDone) {
    const std::lock_guard<std::mutex> guard(pState->mtx);   // 20261015 ZJH 与关信箱互斥
    // 20261015 ZJH 先看信箱关没关、再取 qApp：放手之后的线程走到这里时宿主早没了，qApp 可能正在析构，关了就不去碰它
    QCoreApplication* pApp = (pState->bClosed || !fnDone) ? nullptr : QCoreApplication::instance();   // 20261015 ZJH qApp 住在界面线程，收尾排进它的事件队列
    if (!pApp) {   // 20261015 ZJH 不投（信箱关了 / 没有收尾 / 没有 qApp）：这件活就此了结
        pState->nOutstanding.fetch_sub(1);  // 20261031 ZJH 不投也要把计数减掉，用例才等得到归零
        return;    // 20261031 ZJH 就地了结，不再往下投
    }
    // 20261031 ZJH 排队投到界面线程的事件循环里跑收尾
    QMetaObject::invokeMethod(
        pApp,
        [pState, fnDone = std::move(fnDone)]() {   // 20261015 ZJH 界面线程上跑
            bool bClosed = false;                  // 20261015 ZJH 排队期间宿主可能已经析构（关了信箱）
            {
                const std::lock_guard<std::mutex> guard2(pState->mtx);  // 20261031 ZJH 只为读一眼信箱状态短暂加锁
                bClosed = pState->bClosed;         // 20261031 ZJH 抄出来，锁外再决定跑不跑
            }
            if (!bClosed) fnDone();                // 20261015 ZJH 宿主还在：收尾（可能又 post 一件，计数先加后减，不会瞬间归零）
            pState->nOutstanding.fetch_sub(1);     // 20261015 ZJH 这件活了结
        },
        Qt::QueuedConnection);
}

// 20261015 ZJH 线程函数：等活、跑活、投收尾；要停就退。只碰共享状态（放手之后宿主可能已经没了）
void runLoop(std::shared_ptr<BackgroundIoState> pState) {
    foundation::CrashGuard::installForCurrentThread();   // 20261015 ZJH 本线程出事也有 dump 与遗言（同 TemplateBacktestJob 的作业线程）
    for (;;) {   // 20261015 ZJH 一件一件跑，直到要停
        BackgroundIo::Work fnWork;       // 20261015 ZJH 这一件
        BackgroundIo::Failed fnFailed;   // 20261015 ZJH 它的出错收尾
        {
            std::unique_lock<std::mutex> lk(pState->mtx);           // 20261031 ZJH 等活要用可解锁的锁
            pState->cvWork.wait(lk, [&pState] { return pState->bStop || !pState->deqWork.empty(); });   // 20261015 ZJH 等活或等停
            if (pState->bStop) break;    // 20261015 ZJH 要停：排队的已被 shutdown 清掉
            fnWork = std::move(pState->deqWork.front().first);      // 20261015 ZJH 取最早的那件
            fnFailed = std::move(pState->deqWork.front().second);   // 20261015 ZJH 连同它的出错收尾
            pState->deqWork.pop_front();                            // 20261015 ZJH 出队
        }
        BackgroundIo::Done fnDone;   // 20261015 ZJH 交回的收尾
        try {                        // 20261031 ZJH 跑活，接住它可能抛的任何异常
            fnDone = fnWork(pState->bCancel);   // 20261015 ZJH 跑活（读写盘在这里）
        } catch (...) {   // 20261015 ZJH 活不该抛；万一抛了，接住（异常逃出线程函数就是 std::terminate，整个进程跟着没了）
            const QString strWhy = foundation::CrashGuard::describeException(std::current_exception());   // 20261015 ZJH 认得 HALCON 异常的描述
            const QString strName = pState->strName;   // 20261015 ZJH 名字抄出来（收尾里记日志用）
            // 20261015 ZJH 改投「出错收尾」：界面线程上记日志并交给宿主（宿主借它清掉「在途」，不会一直卡着）
            fnDone = [fnFailed, strWhy, strName] {
                QZ_LOGW("BackgroundIo", QStringLiteral("%1：后台活抛了异常：%2").arg(strName, strWhy));   // 20261015 ZJH 界面线程上记一行
                if (fnFailed) fnFailed(strWhy);   // 20261015 ZJH 交给宿主收拾「在途」
            };
        }
        fnWork = nullptr;     // 20261015 ZJH 活抓的东西（快照可能不小）在本线程放掉，不拖到界面线程
        fnFailed = nullptr;                   // 20261031 ZJH 出错收尾同样在本线程放掉
        deliver(pState, std::move(fnDone));   // 20261015 ZJH 投回界面线程（或就地了结）
    }
    {
        const std::lock_guard<std::mutex> guard(pState->mtx);  // 20261031 ZJH 改退出标志要持锁，与限时等互斥
        pState->bExited = true;   // 20261015 ZJH 收工
    }
    pState->cvExit.notify_all();   // 20261015 ZJH 叫醒在限时等的 shutdown
}

}   // namespace

// 20261031 ZJH 构造：建共享状态并立刻起线程
BackgroundIo::BackgroundIo(const QString& strName) : m_pState(std::make_shared<BackgroundIoState>()), m_strName(strName) {
    m_pState->strName = strName;               // 20261015 ZJH 日志里认得是哪一条
    m_thread = std::thread(runLoop, m_pState);  // 20261015 ZJH 线程持一份共享状态
}

// 20261031 ZJH 析构：限时停线程
BackgroundIo::~BackgroundIo() {
    shutdown();   // 20261015 ZJH 限时停（之后的收尾一律不跑：宿主正在析构）
}

// 20261031 ZJH 排一件后台活，界面线程上调
void BackgroundIo::post(Work fnWork, Failed fnFailed) {
    Q_ASSERT(onAppThread());   // 20261015 ZJH Q12c 评审 A-M8：只在界面线程上排活
    if (!fnWork) return;   // 20261015 ZJH 空活：不排
    {
        const std::lock_guard<std::mutex> guard(m_pState->mtx);                   // 20261031 ZJH 入队要持共享锁
        if (m_pState->bStop) return;   // 20261015 ZJH 已停：丢掉（宿主在析构路上）
        m_pState->nOutstanding.fetch_add(1);   // 20261015 ZJH 记一件没了结的
        m_pState->deqWork.emplace_back(std::move(fnWork), std::move(fnFailed));   // 20261015 ZJH 入队
    }
    m_pState->cvWork.notify_one();   // 20261015 ZJH 叫醒线程
}

// 20261031 ZJH 限时停：关信箱、清掉没开始的活、置取消，再等线程收工，等不到就放手
void BackgroundIo::shutdown(int nWaitMs) {
    if (!m_thread.joinable()) return;   // 20261015 ZJH 已停过（join 了或放手了）
    Q_ASSERT(onAppThread());   // 20261015 ZJH Q12c 评审 A-M8：关信箱与收尾在同一条线程上
    std::deque<std::pair<Work, Failed>> deqDropped;   // 20261015 ZJH 没开始的活：挪出来在锁外放掉
    {
        const std::lock_guard<std::mutex> guard(m_pState->mtx);  // 20261031 ZJH 改停止标志与清队要持锁
        m_pState->bStop = true;          // 20261015 ZJH 线程看到就退
        m_pState->bClosed = true;        // 20261015 ZJH 关信箱：之后的收尾一律不投、已投的到了也不跑
        m_pState->bCancel.store(true);   // 20261015 ZJH 在跑的那件自己看到就收手
        m_pState->nOutstanding.fetch_sub(static_cast<int>(m_pState->deqWork.size()));   // 20261015 ZJH 没开始的就此了结
        deqDropped.swap(m_pState->deqWork);   // 20261015 ZJH 挪出来（锁外放掉）
    }
    m_pState->cvWork.notify_all();   // 20261015 ZJH 叫醒在等活的线程
    deqDropped.clear();              // 20261015 ZJH 放掉没开始的活
    bool bExited = false;            // 20261015 ZJH 限时内收没收工
    {
        std::unique_lock<std::mutex> lk(m_pState->mtx);  // 20261031 ZJH 限时等要用可解锁的锁
        // 20261031 ZJH 最多等 nWaitMs 毫秒（负数当 0），线程置了退出标志就提前醒
        bExited = m_pState->cvExit.wait_for(lk, std::chrono::milliseconds(std::max(0, nWaitMs)), [this] { return m_pState->bExited; });
    }
    if (bExited) {   // 20261015 ZJH 收工了：正常回收
        m_thread.join();  // 20261031 ZJH 线程已退出，正常回收
        return;           // 20261031 ZJH 正常停完
    }
    // 20261015 ZJH 等不到（网络盘卡住）：放手。线程把手上那件跑完、看到要停就退；只碰共享状态，进程退出时由系统收走
    QZ_LOGW("BackgroundIo", QStringLiteral("%1：后台线程 %2 ms 内没收工（盘卡住？），放手让它自己收尾").arg(m_strName).arg(nWaitMs));
    m_thread.detach();  // 20261031 ZJH 放手：线程自己跑完退出，本对象不再管它
    m_bDetached = true;  // 20261031 ZJH 记下放手了（用例读）
}

// 20261031 ZJH 是否闲着：所有没了结的活都已了结
bool BackgroundIo::idle() const {
    return m_pState->nOutstanding.load() == 0;   // 20261015 ZJH 排队、在跑、投出去还没跑的收尾都没有
}

}   // namespace quartz::ui
