#pragma once
// 20260913 ZJH 宿主核心：**活在 DLL 自己那条 Qt 线程上**的那一半。
// 它持有应用实例与整套内核；HostApi 的每个导出函数把调用编组过来再同步等结果。
//
// 【为什么要自己的线程】内核建在 WorkerHost / QTimer / 信号槽上，全都要事件循环。
// 上位机（C# WinForms）自己的消息循环不是 Qt 的，指望不上，只能自己起一条。
#include "HostResultQueue.h"
#include <QString>
#include <QStringList>
#include <functional>
#include <memory>

namespace quartz::host {

// 20261031 ZJH 宿主核心：持有 DLL 自己的 Qt 线程、应用实例与整套内核，各个动词都编组到那条线程上执行
class HostCore {
public:
    HostCore();  // 20261031 ZJH 构造：只建内部状态，Qt 线程要等 start 才起
    ~HostCore();  // 20261031 ZJH 析构：同步停掉 Qt 线程
    HostCore(const HostCore&)            = delete;  // 20261031 ZJH 禁止拷贝：线程与内核只能有一份
    HostCore& operator=(const HostCore&) = delete;  // 20261031 ZJH 禁止拷贝赋值，原因同上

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

    // 20260913 ZJH Qt 线程是否在跑。与「方案有没有启动」是两件事，别混
    bool isRunning() const;

    // ---- 动词。下面每一个都**自己**编组到 Qt 线程，调用方不必再包 invokeSync ----
    // 20260913 ZJH 把编组放在这一层而不是 HostApi，是因为它保护的状态就长在这个类里：
    // 谁将来加第七个动词，照抄前六个就自动是线程安全的，不会漏包一层

    // 20260913 ZJH 开方案 / 换型。**换型的失败语义分两段，见 .cpp 里的注释**：
    // 装载失败旧方案原封不动；装配失败旧方案已被拆掉，此后视为「没有方案」
    bool        openRecipe(const QString& strPath, QString* pErr);
    QString     recipePath();  // 20261031 ZJH 当前方案文件路径，没打开方案时为空串
    QStringList stationNames();  // 20261031 ZJH 已装配的工位名列表

    bool        startAll(QString* pErr);  // 20261031 ZJH 启动方案：相机开始取流、工位线程开始跑
    void        stopAll();                // 20261031 ZJH 停止方案运行（相机与工位）
    // 20260913 ZJH 方案有没有在跑。qz_running 报的是这个，不是 isRunning()
    bool        isStarted();

    // 20260913 ZJH 软触发一个工位。**只对 trigger.mode = Software 的工位有效**，
    // 其余模式（连续、硬触发、通信）由它们自己的源驱动，这里明确报错而不是假装成功
    bool        trigger(const QString& strStation, QString* pErr);

    // 20260913 ZJH 在线改参。返回值区分三种情况，因为上位机对它们的处置完全不同：
    //   kOk        改成了（可能带钳制修正，见 pCorrections）
    //   kNotFound  工位/节点/参数键**不存在**——是上位机写错了名字，重试没用
    //   kFailed    存在但值不合法（枚举值不在表内之类），原因在 pErr 里
    enum class ParamRc { Ok, NotFound, Failed };
    // 20261031 ZJH 读一个参数的当前值写进 pOut。返回值区分成功、找不到（名字写错）和失败（含宿主没起），原因写进 pErr
    ParamRc paramGet(const QString& strStation, const QString& strNode, const QString& strKey,
                     QString* pOut, QString* pErr);
    // 20261031 ZJH 改一个参数的值（字符串交内核校验并钳制）。返回值含义同上
    ParamRc paramSet(const QString& strStation, const QString& strNode, const QString& strKey,
                     const QString& strValue, QString* pErr);

    // 20260913 ZJH 结果队列。poll / item / release **有意不经 invokeSync**——
    // 队列自己是线程安全的，而 poll 要按调用方给的超时阻塞，
    // 拿 BlockingQueuedConnection 去阻塞 Qt 线程会把整个内核卡住那么久
    bool             pollResult(HostResultQueue::Entry* pOut, int nTimeoutMs);
    HostResultQueue& queue();  // 20261031 ZJH 取结果队列本身（队列自带锁，所以不经编组）

    // 20260913 ZJH 本 DLL 所在目录。root 缺省与 Qt 插件搜索路径都靠它
    static QString dllDirectory();

    // 20260929 ZJH 规范审查 P0-2：启动超时后被弃、还没退出的线程数。不为 0 时它可能还握着本进程唯一的 Qt 应用实例，
    // qz_create 据此先拒并说清原因（原来报的是误导人的「本进程已存在 Qt 应用实例」）
    static int abandonedStartsAlive();

private:
    struct Impl;  // 20261031 ZJH 内部实现体，这里只前置声明，定义在实现文件里
    // 20260929 ZJH 规范审查 P0-2：unique_ptr 改 shared_ptr——Qt 线程自己也持一份。启动超时时线程被 detach、
    // 本对象随即析构，原来 Impl 跟着释放，线程若只是慢，醒来就写已释放的内存；现在 Impl 活到线程退出
    std::shared_ptr<Impl> m_pImpl;
};

}   // namespace quartz::host
