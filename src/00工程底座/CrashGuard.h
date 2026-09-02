#pragma once
#include <QString>
#include <functional>

namespace quartz::foundation {

struct CrashGuardConfig {
    QString strCrashDir;                                  // 空则 Paths::logs() + "/crash"
    std::function<QString()> contextProvider;             // 返回「当前方案名与版本」一类的上下文，写进遗言
};

// 20260902 ZJH 崩溃守卫（设计文档 §4.5）：进程级最后一道。未处理异常与 std::terminate 都落到同一处：
// 先写 minidump（纯 Win32 API），再写「遗言」文本（原因、时间、上下文、各线程最近心跳、最后 200 行日志）；
// 遗言路径会用 Qt 字符串与堆，堆损坏型崩溃可能拿不到遗言，g_bHandling 保证不会二次挂死，S0 接受。
// 不做进程内自动重启，交给外部守护
// 20260902 ZJH 启动契约：configure/install 都只在主线程、其它线程起来之前各调一次；install 之后配置冻结，崩溃线程无锁读它
class CrashGuard {
public:
    static void configure(const CrashGuardConfig& cfg);                    // 只记配置，不装钩子（测试进程内用）
    static bool install(const CrashGuardConfig& cfg, QString* pErr = nullptr);   // configure + 装钩子 + 关系统错误弹框
    static bool isInstalled();
    static QString crashDir();
    static QString writeLastWords(const QString& strReason);               // 新建时间戳目录写遗言，返回路径；失败空串
    static QString writeMiniDump(void* pExceptionPointers, const QString& strTag);   // 新建时间戳目录写 dump；返回路径
};

}
