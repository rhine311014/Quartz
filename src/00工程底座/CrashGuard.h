#pragma once
#include "FoundationExport.h"   // 20260902 ZJH CrashGuard 的实现随 quartz_abi.dll 迁走，全部静态方法需要导出宏跨边界可见
#include <QString>
#include <exception>   // 20260929 ZJH 规范审查 P0-6：std::exception_ptr
#include <functional>

namespace quartz::foundation {

// 20261031 ZJH 崩溃守卫的配置：崩溃目录与遗言里的上下文
struct CrashGuardConfig {
    QString strCrashDir;                                  // 20260902 ZJH 空则 Paths::logs() + "/crash"
    std::function<QString()> contextProvider;             // 20260902 ZJH 返回「当前方案名与版本」一类的上下文，写进遗言
};

// 20260902 ZJH 崩溃守卫（设计文档 §4.5）：进程级最后一道。未处理异常与 std::terminate 都落到同一处：
// 先写 minidump（纯 Win32 API），再写「遗言」文本（原因、时间、上下文、各线程最近心跳、最后 200 行日志）；
// 遗言路径会用 Qt 字符串与堆，堆损坏型崩溃可能拿不到遗言，g_bHandling 保证不会二次挂死，S0 接受。
// 不做进程内自动重启，交给外部守护
// 20260902 ZJH 启动契约：configure/install 都只在主线程、其它线程起来之前各调一次；install 之后配置冻结，崩溃线程无锁读它。
// 20260902 ZJH 两个钩子的作用域不一样，别记混（终审 C1 实测）：
//   SetUnhandledExceptionFilter 是进程级的，install() 装一次全进程有效；
//   std::set_terminate 在 MSVC 上是每线程的，只对调用 install() 的那个线程生效——别的线程走到 std::terminate
//   （工作线程里逃逸的异常最常见）时处理器根本不执行，进程直接 0xC0000409 __fastfail，既无 dump 也无遗言。
//   所以每条线程都必须自己调一次 installForCurrentThread()：底座自己起的三条线程（日志写线程、看门狗巡检线程、
//   WorkerHost 工作线程）已经自动调了，应用另起的线程要在线程函数开头自己调
class CrashGuard {
public:
    QUARTZ_FOUNDATION_API static void configure(const CrashGuardConfig& cfg);                    // 20260902 ZJH 只记配置，不装钩子（测试进程内用）
    QUARTZ_FOUNDATION_API static bool install(const CrashGuardConfig& cfg, QString* pErr = nullptr);   // 20260902 ZJH configure + 装钩子 + 关系统错误弹框
    // 20260902 ZJH 只做 set_terminate，幂等，可在任意线程反复调；未 install() 的进程里装了也无害（处理器会直接 abort）
    QUARTZ_FOUNDATION_API static void installForCurrentThread();
    QUARTZ_FOUNDATION_API static bool isInstalled();  // 20261031 ZJH 钩子是否已装
    QUARTZ_FOUNDATION_API static QString crashDir();  // 20261031 ZJH 实际用的崩溃目录（没配时是日志目录下的 crash）
    QUARTZ_FOUNDATION_API static QString writeLastWords(const QString& strReason);               // 20260902 ZJH 新建时间戳目录写遗言，返回路径；失败空串
    QUARTZ_FOUNDATION_API static QString writeMiniDump(void* pExceptionPointers, const QString& strTag);   // 20260902 ZJH 新建时间戳目录写 dump；返回路径

    // 20260929 ZJH 规范审查 P0-6：异常描述钩子。底座不认识 HALCON，而 HALCON 的 HException 不派生自 std::exception——
    // 工作线程逃逸、std::terminate 遇到它时原来只写得出「non-std exception」。组合根在 install 之后注入认得它的版本
    // （vision::describeException）；没注入时只认 std::exception。用函数指针而不是 std::function：崩溃处理里不能分配
    using ExceptionDescriber = QString (*)(const std::exception_ptr&) noexcept;
    QUARTZ_FOUNDATION_API static void setExceptionDescriber(ExceptionDescriber fn);  // 20261031 ZJH 注入异常描述函数，传空指针退回只认 std::exception
    // 20260929 ZJH 用当前钩子描述一个异常（WorkerHost 的逃逸日志、terminate 处理器共用）。自己绝不抛
    QUARTZ_FOUNDATION_API static QString describeException(const std::exception_ptr& p) noexcept;
};

}
