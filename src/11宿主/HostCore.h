#pragma once
// 20260913 ZJH 宿主核心：**活在 DLL 自己那条 Qt 线程上**的那一半。
// 它持有应用实例与整套内核；HostApi 的每个导出函数把调用编组过来再同步等结果。
//
// 【为什么要自己的线程】内核建在 WorkerHost / QTimer / 信号槽上，全都要事件循环。
// 上位机（C# WinForms）自己的消息循环不是 Qt 的，指望不上，只能自己起一条。
#include <QString>
#include <functional>
#include <memory>

namespace quartz::host {

class HostCore {
public:
    HostCore();
    ~HostCore();
    HostCore(const HostCore&)            = delete;
    HostCore& operator=(const HostCore&) = delete;

    // 20260913 ZJH 起线程、在那条线程上建应用实例与内核，等它就绪后返回。
    // strRoot 为空时用**本 DLL 所在目录**（不是 applicationDirPath——那是宿主 EXE 的目录）。
    // 失败时 pErr 给出人读的原因
    bool start(const QString& strRoot, QString* pErr);
    // 20260913 ZJH **同步**停：等 Qt 线程真正退出才返回。不等的话上位机卸载 DLL 时线程还在跑，必崩。
    // 幂等，可重复调
    void stop();

    // 20260913 ZJH 把一件事编组到 Qt 线程上执行并等它做完。所有动词都经它。
    // 返回 false 表示线程没在跑（fn 未被执行）
    bool invokeSync(const std::function<void()>& fn);

    // 20260913 ZJH 线程是否在跑。qz_* 的状态校验用它
    bool isRunning() const;

    // 20260913 ZJH 本 DLL 所在目录。root 缺省与 Qt 插件搜索路径都靠它
    static QString dllDirectory();

private:
    struct Impl;
    std::unique_ptr<Impl> m_pImpl;
};

}   // namespace quartz::host
