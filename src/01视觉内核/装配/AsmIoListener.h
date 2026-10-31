#pragma once
// 20261018 ZJH Q13e-T4 装配工位的数字 I/O 触发（设计 docs/superpowers/specs/2026-10-18-quartz-q13e-io-control-design.md R8–R10）。
// 照 PLC 命令字轮询器的四相握手：自己一条线程按周期读动作输入线（电平；不抢装配器的沿处理器——那个槽给工位的 IO 触发）。
// 空闲时有动作输入为 1 → 先清上一单的 OK / NG / 出错、置忙 → 交触发中枢（来源 IO）→ 中枢完成 → 写 OK / NG / 出错 → 忙 0 → 完成 1 →
// 等全部动作输入回 0 → 完成 0、回空闲。几根同时为 1 取动作码最小的那根；OK / NG / 出错保持到下一单开始。
// 起监听时已经是 1 的（上次停机遗留）、拆工位中来的、中枢拒的（忙、配置错、品种）：不做 / 没做成，回出错 + 完成，等全部回 0（同 PLC 命令字回 4）。
// 只认来源 IO 的完成（中枢的忙是全局的，别的来源的完成不能冲掉本单）；监听中枢完成只记下（中枢回调在工位线程上），写线都在自己线程上做，
// 写失败下一拍重写
#include "AsmTriggerHub.h"   // 20261018 ZJH 触发中枢
#include "AssemblyDef.h"     // 20261018 ZJH AsmIoDef
#include "IoDevice.h"        // 20261018 ZJH IO 设备

#include <QHash>     // 20261018 ZJH 写成了的输出表（线号 → 值）
#include <QMutex>    // 20261018 ZJH 中枢回调与轮询线程之间的锁
#include <QString>   // 20261018 ZJH 失败原因

#include <atomic>   // 20261018 ZJH 停止旗、拆工位旗
#include <functional>   // 20261018 ZJH Q13e 评审 A-M7：用例钩子
#include <thread>   // 20261018 ZJH 轮询线程

namespace quartz::assembly {   // 20261018 ZJH 装配工艺命名空间

// 20261018 ZJH 装配工位的数字 I/O 触发监听器：一个装配工位一个，轮询动作输入线、经触发中枢发动作、按四相握手写输出线
class AsmIoListener {
public:
    // 20261018 ZJH pHub / pDevice 借用（组合根保证活得比监听器久：设备是装配器这一代开的，拆工位钩子里先停本监听器、装配器后关设备）
    AsmIoListener(AsmTriggerHub* pHub, vision::IoDevice* pDevice, const AsmIoDef& def);
    ~AsmIoListener();   // 20261018 ZJH 停线程、摘监听
    AsmIoListener(const AsmIoListener&) = delete;              // 20261018 ZJH 禁拷贝：持着轮询线程、登记着中枢监听
    AsmIoListener& operator=(const AsmIoListener&) = delete;   // 20261018 ZJH 禁拷贝赋值（同上）

    bool start(QString* pErr);   // 20261018 ZJH 起轮询线程（已起 / 设备没开返回假）；状态机回到「起监听第一拍」
    // 20261018 ZJH 停并等线程退出（幂等）。动作在跑时不一走了之：中枢已回完成就照常写回，没回就回出错 + 完成
    void stop();
    // 20261018 ZJH 拆工位第一步——不再接新动作（新来的当场回出错 + 完成）。之后中止中枢、等收尾，最后 stop
    void quiesce();
    void pollOnce();             // 20261018 ZJH 走一拍状态机（轮询线程调；用例在不起线程时同步调）
    // 20261018 ZJH Q13e 评审 A-M7：只给用例——过了「拆工位中」检查、交中枢之前调一次（在窗口里造出拆工位的时序）
    void setBeforeFireForTest(std::function<void()> fn) { m_fnBeforeFire = std::move(fn); }

private:
    // 20261018 ZJH 起监听第一拍 / 空闲 / 动作在跑 / 已回复、等动作输入全部回 0
    enum class Phase { Init, Idle, Busy, Done };
    bool readActions(bool* pAny, AsmAction* pAction, QString* pErr) const;   // 20261018 ZJH 读全部动作线：有没有为 1 的、动作码最小的那根
    void finish(bool bOk, AsmErr eErr);   // 20261018 ZJH 要写的：OK / NG / 出错按完成定、忙 0、完成 1
    bool flush();                         // 20261018 ZJH 按写序（OK → NG → 出错 → 忙 → 完成）写变了的输出；有一根写失败返回假（下一拍重写）
    bool put(int nLine, bool bOn);        // 20261018 ZJH 写一根（变了才写；失败把它记成「不知道」）

    AsmTriggerHub*      m_pHub;              // 20261018 ZJH 中枢（借用）
    vision::IoDevice*   m_pDevice;           // 20261018 ZJH IO 设备（借用）
    AsmIoDef            m_def;               // 20261018 ZJH 线号与周期
    int                 m_nListener = -1;    // 20261018 ZJH 中枢监听登记号
    // ---- 轮询线程独占（线程停了以后 stop 独占）----
    Phase               m_phase = Phase::Init;   // 20261018 ZJH 状态机
    quint64             m_nReqId = 0;        // 20261018 ZJH 在等的请求号
    AsmAction           m_eAction = AsmAction::None;   // 20261018 ZJH 在跑的动作（日志）
    bool                m_bBusyOut = false;  // 20261018 ZJH 要写的「忙」
    bool                m_bDoneOut = false;  // 20261018 ZJH 要写的「完成」
    bool                m_bOkOut = false;    // 20261018 ZJH 要写的 OK
    bool                m_bNgOut = false;    // 20261018 ZJH 要写的 NG
    bool                m_bErrOut = false;   // 20261018 ZJH 要写的「出错」
    QHash<int, bool>    m_hashWritten;       // 20261018 ZJH 写成了的输出（线号 → 值；不在 = 不知道，下一拍必写）
    int                 m_nReadFailLogged = 0;   // 20261018 ZJH 连续读失败已记的日志条数（限频）
    // ---- 跨线程 ----
    QMutex              m_mutex;             // 20261018 ZJH 保护 m_bHaveDone / m_done
    bool                m_bHaveDone = false;  // 20261018 ZJH 中枢已完成、还没写线
    AsmCompletion       m_done;              // 20261018 ZJH 那一次完成
    std::thread         m_thread;            // 20261018 ZJH 轮询线程
    std::atomic<bool>   m_bStop{false};      // 20261018 ZJH 停止旗
    std::atomic<bool>   m_bQuiesce{false};   // 20261018 ZJH 拆工位中，不接新动作
    std::function<void()> m_fnBeforeFire;    // 20261018 ZJH Q13e 评审 A-M7：用例钩子（空 = 不调）
};

}   // namespace quartz::assembly
