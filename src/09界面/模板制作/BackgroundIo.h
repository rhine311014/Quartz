#pragma once
// ============================================================================
// 20261015 ZJH Q12c-T3 界面层的后台读写线程（设计 docs/superpowers/specs/2026-10-15-quartz-q12c-ui-thread-io-design.md §2、§4；见 TestTemplateStatusService.cpp）。
// 模板状态服务、模板制作页控制器各起一条：读写盘的活挪出界面线程，结果回界面线程收尾。
//
// 用法：post(活, 出错收尾)。「活」在后台线程上按先后一件件跑，拿到取消标志、交回一个「收尾」；收尾经 qApp 排队投回界面线程跑。
// 四条约定（宿主照着写才安全）：
//   · post / shutdown（含析构）只在 qApp 所在的线程（界面线程）上调——收尾「看信箱没关 → 跑」与「关信箱」在同一条线程上才不会交错（Debug 下断言钉住）；
//   · 活里只碰自己按值抓进去的东西（快照、shared_ptr 持有的缓存），**不解引用宿主的指针**——线程可能比宿主活得久（见下）；宿主指针可以按值带进收尾；
//   · 收尾可以用宿主：它只在界面线程上跑，且本对象（以及持有它的宿主）析构之后一律不跑；
//   · 活不该抛异常；万一抛了，接住，界面线程上调「出错收尾」(说明)——宿主借它清掉「在途」之类的状态，不会卡死。
// 停：析构（或 shutdown）先关信箱（之后的收尾一律不投）、清掉没开始的活、置取消，再限时等线程收工；
// 网络盘卡住等不到就放手（detach）——线程把手上那一件跑完、看到取消就退，只碰共享状态，不碰宿主。
// 进程退出时还在跑的放手线程由系统强杀：正在写的文件可能留下半截（模板页的候选与存图各自写在不会被误用的名字 / 子目录里，见控制器）。
// ============================================================================
#include <QString>

#include <atomic>
#include <functional>
#include <memory>
#include <thread>

namespace quartz::ui {

struct BackgroundIoState;   // 20261015 ZJH 与线程共享的状态（定义在 .cpp）

// 20261031 ZJH 界面层的一条后台读写线程：活在后台按先后跑，收尾排队回界面线程（约定见文件头）
class BackgroundIo {
public:
    using Done = std::function<void()>;                           // 20261015 ZJH 界面线程上的收尾（可空 = 不用收尾）
    using Work = std::function<Done(const std::atomic_bool&)>;    // 20261015 ZJH 后台跑的活：参数是取消标志，交回收尾
    using Failed = std::function<void(const QString& strWhy)>;    // 20261015 ZJH 活抛了异常：界面线程上收到说明（可空）
    static constexpr int kStopWaitMs = 1500;                      // 20261015 ZJH 析构限时等多久（毫秒）：本地盘上一件活远短于此，网络盘卡住就放手

    explicit BackgroundIo(const QString& strName);   // 20261015 ZJH 起线程（名字进日志）
    ~BackgroundIo();                                 // 20261015 ZJH 限时停（见文件头）
    BackgroundIo(const BackgroundIo&) = delete;      // 20261031 ZJH 持有线程与共享状态，不许拷贝
    BackgroundIo& operator=(const BackgroundIo&) = delete;  // 20261031 ZJH 同上，不许拷贝赋值

    void post(Work fnWork, Failed fnFailed = Failed());   // 20261015 ZJH 排一件活（界面线程调）；已停则丢掉
    void shutdown(int nWaitMs = kStopWaitMs);             // 20261015 ZJH 限时停（析构自动调；可提前调，重复调无害）
    bool idle() const;      // 20261015 ZJH 没有排队的、没有在跑的、也没有投出去还没跑的收尾（用例等它）
    bool detached() const { return m_bDetached; }   // 20261015 ZJH 停的时候等不到、放手了（用例读）

private:
    std::shared_ptr<BackgroundIoState> m_pState;   // 20261015 ZJH 共享状态（线程也持一份：放手之后线程照样有得用）
    std::thread m_thread;                          // 20261015 ZJH 线程
    QString m_strName;                             // 20261015 ZJH 名字（日志用）
    bool m_bDetached = false;                      // 20261015 ZJH 停的时候放手了
};

}   // namespace quartz::ui
