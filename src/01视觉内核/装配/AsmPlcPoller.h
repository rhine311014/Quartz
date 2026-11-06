#pragma once
// 20261010 ZJH Q1-7 PLC 命令字触发（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.5）。
// 自己一条线程按周期读 B+0..9：状态空闲时命令字由 0 变非 0 → 状态 1、回显 → 交触发中枢 → 完成后先写结果（B+20..32）、再写错误码与回显、最后写状态 2 / 3 / 4
// → PLC 读完把命令字清 0 → 状态回 0。监听中枢完成只记下、不写 PLC（中枢回调在工位线程上，不许写 PLC），写都在自己线程上做
#include "AsmTriggerHub.h"
#include "IWordIo.h"
#include <QMutex>
#include <atomic>
#include <thread>

namespace quartz::assembly {

// 20261031 ZJH PLC 命令字轮询器：自己一条线程读命令字、交中枢、按序写回结果
class AsmPlcPoller {
public:
    // 20261010 ZJH pHub / pIo 借用（组合根保证活得比轮询器久）；20261011 ZJH Q4-T4 nStageAxes 实轴根数（4 = 四轴 UVW，回复多写第 4 根 B+50..51）
    AsmPlcPoller(AsmTriggerHub* pHub, vision::IWordIo* pIo, int nBase, int nPollMs, int nStageAxes = 3);
    ~AsmPlcPoller();  // 20261031 ZJH 析构时停轮询线程并等它退出，再摘掉中枢监听
    AsmPlcPoller(const AsmPlcPoller&) = delete;  // 20261031 ZJH 禁止拷贝：持有线程与中枢登记号
    AsmPlcPoller& operator=(const AsmPlcPoller&) = delete;  // 20261031 ZJH 禁止拷贝赋值
    // 20261014 ZJH Q11a 评审 A-M6：单笔最多读写的字数（回复一次写 B+20..32 共 13 个字）——组合根拿它核通道上限
    static int requestWords();
    // 20261106 ZJH 现场简化 P4：整数倍率 ×10^n 的 n（AsmPlcDef::nIntExp；缺省 3）。start 之前设（轮询线程读）
    void setIntExp(int nExp) { m_nIntExp = nExp; }

    bool start(QString* pErr);   // 起轮询线程（已起返回 false）；状态机回到「起轮询第一拍」
    // 20261010 ZJH 评审 I1：停并等线程退出（幂等）。动作在跑时不一走了之：中枢已回完成就照常写回，没回就回 4 / 中止
    void stop();
    // 20261010 ZJH 评审 I1：拆工位第一步——不再接新命令（新来的当场回 4 / 中止）。之后中止中枢、等收尾，最后 stop
    void quiesce();
    void pollOnce();             // 走一拍状态机（轮询线程调；用例可同步调）

private:
    // 20261010 ZJH 起轮询第一拍（评审 I1）/ 空闲 / 动作在跑 / 已回复、等 PLC 清命令字
    enum class Phase { Init, Idle, Busy, Done };
    void finishWith(int nStatus, AsmErr eErr, int nEcho, const AsmCompletion* pResult);   // 写结果 → 错误码与回显 → 状态
    void writeCompletion(const AsmCompletion& c);   // 20261010 ZJH 按中枢的完成写回（状态 2 / 3 / 4）

    AsmTriggerHub*      m_pHub;              // 中枢（借用）
    vision::IWordIo*   m_pIo;               // 字读写（借用）
    int                 m_nBase;             // 基址
    int                 m_nPollMs;           // 轮询周期
    int                 m_nStageAxes;        // 20261011 ZJH Q4-T4 实轴根数（3 / 4）
    int                 m_nIntExp = 3;       // 20261106 ZJH 现场简化 P4：整数倍率指数（同 kPlcIntExpDefault）
    int                 m_nListener = -1;    // 中枢监听登记号
    Phase               m_phase = Phase::Init;   // 状态机（只在轮询线程上改；线程停了以后 stop 独占）
    quint64             m_nReqId = 0;        // 在等的请求号
    int                 m_nEcho = 0;         // 在回复的命令字
    QMutex              m_mutex;             // 保护 m_bHaveDone / m_done
    bool                m_bHaveDone = false;  // 中枢已完成、还没写回 PLC
    AsmCompletion       m_done;              // 那一次完成
    std::thread         m_thread;            // 轮询线程
    std::atomic<bool>   m_bStop{false};      // 停止旗
    std::atomic<bool>   m_bQuiesce{false};   // 20261010 ZJH 评审 I1：拆工位中，不接新命令
};

}   // namespace quartz::assembly
