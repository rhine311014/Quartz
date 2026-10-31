#pragma once
// ============================================================================
// 20261014 ZJH Q11a-T3 周期交换（现场总线 / 网关式）实轴驱动（设计 docs/superpowers/specs/2026-10-14-quartz-q11a-motion-adapters-design.md §3，
// 裁定 Q11a-R3 / R4 / R5；映射与执行机构侧约定见 AsmCyclicMap.h、ADR 0022）。
// 下发（一个截止时刻，单调时钟；20261014 ZJH 整分支评审 A-S1 / A-I1 / A-I2 / A-I3 / B-S1 后改成下面这样）：
//   ⓪ 读输入块与输出块头（控制字、序号）：故障位 1 → 失败、点名故障码、一个字都不写；没就绪且停止位没置着 → 失败、不写；
//   ① 一笔写 O+1..O+1+2n：序号写成此刻的回显（序号 = 回显 = 没有新指令；输出块里悬着的上一笔没送出去的序号也随之作废）、全部目标——控制字不碰；
//   ①b 停止位置着（上一笔被停 / 超时 / 故障留下的，或装配时预置的）：先单独清停止位（约定：停止是「中止」，清 0 不续走），再等就绪
//       （MC_Stop 一类写法停止位为 1 时掉就绪，评审 B-S1）；
//   ② 一笔写 O+0..O+1 = {0, 新序号}：新序号 = 回显 + 1（回绕、跳过 0），撞上输出块里悬着的序号就再 + 1（评审 A-I2：上一笔没送出去的序号
//       可能在 ⓪ 与 ① 之间被执行机构收下，新序号与它不同，迟到的那一笔不会被当成这一笔）；
//   ③ 一次读完输入块轮询：回显 == 新序号 且 到位 → 成功；故障 → 置停止位；停止旗 → 置停止位、按中止报；截止到 → 置停止位、按超时报。
//   ② 写失败也置停止位（主站应答超时不等于没送到，评审 A-I3）；每次置停止位的结果如实进报错（评审 A-I4 / B-I1）。
// 停止旗停得住执行机构（靠停止位）；最近一次置停止位失败时驱动自述如实改报「停不住」，下一次置成功或走到位后恢复。
// 等待按片睡（至多 50 ms 一片、不越过截止），片间看停止旗（评审 A-M3）。运动命令不重发；读当前 = 一次读完输入块、解实际位置。
// 只认 align::IBvWordIo（01 不含 04）；主站 / 从站通道都能跑，接通道的适配器在组合根
// ============================================================================
#include "AsmCyclicMap.h"   // 映射与设置
#include "AsmMotion.h"      // IAsmAxisDrive
#include "IBvWordIo.h"      // 字读写
#include <atomic>           // 最近一次置停止位的结果

namespace quartz::assembly {

// 20261031 ZJH 周期交换实轴驱动：按序号、回显、停止位握手下发目标，读输入块拿实际位置
class AsmCyclicMotion : public IAsmAxisDrive {
public:
    // 20261014 ZJH pIo 借用（组合根保证活得比本对象久）；def 是方案里的设置（组合根已校验）；nAxes 实轴根数（3 或 4）；nPollMs 轮询周期
    AsmCyclicMotion(align::IBvWordIo* pIo, const AsmCyclicDef& def, int nAxes, int nPollMs);

    int axisCount() const override { return m_nAxes; }   // 20261014 ZJH 实轴根数
    bool moveAxes(const align::AxisVec& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) override;  // 20261031 ZJH 下发实轴目标并等到位（序号握手，不重发）
    bool readAxes(align::AxisVec* pOut, QString* pErr) override;  // 20261031 ZJH 一次读完输入块，解出各轴实际位置
    // 20261014 ZJH 周期交换；停得住（停止位）——最近一次置停止位失败时如实报停不住（评审 A-I4：标定走位被停的说法跟着它）
    AsmDriveInfo driveInfo() const override;

    // 20261014 ZJH 装配时预置输出块头 {控制字 = 停止, 序号 = 0}（评审 A-S1：从站映像每次重装都清零；预置停止位，下一笔下发时再清）
    bool primeHalt(QString* pErr);

    // 20261014 ZJH 序号的下一个值：+1，回绕时跳过 0（0 永远不算指令）
    static quint16 nextSeq(quint16 nEcho);
    // 20261014 ZJH 评审 A-I2 新序号：回显的下一个；撞上输出块里此刻的序号（上一笔悬着没送出去的）就再下一个
    static quint16 pickSeq(quint16 nEcho, quint16 nOutSeq);

private:
    // 20261014 ZJH 一次读完的输入块（同一拍的状态、回显、故障码、实际位置）
    struct InBlock {
        quint16        nStatus = 0;         // 20261014 ZJH 状态字
        quint16        nEcho = 0;           // 20261014 ZJH 回显序号
        quint16        nFault = 0;          // 20261014 ZJH 故障码
        align::AxisVec actual;              // 20261014 ZJH 实际位置（bActualOk 时有效）
        bool           bActualOk = false;   // 20261014 ZJH 实际位置解得出
        int            nBadAxis = -1;       // 20261014 ZJH 解不出的那根（0 起；解得出时 −1）
    };
    bool readIn(InBlock* pOut, QString* pErr);                             // 20261014 ZJH 一次读完输入块；读失败写原因
    bool readOutHead(quint16* pCtrl, quint16* pSeq, QString* pErr);        // 20261014 ZJH 读输出块头（控制字、序号）
    bool writeHalt(QString* pErr);                                         // 20261014 ZJH 置停止位（控制字 = 停止）；结果记进 m_bHaltFailed
    QString haltOutcome(bool bHalted, const QString& strHaltErr) const;    // 20261014 ZJH 「已置停止位」/「置停止位也失败：…（执行机构可能还在走）」
    QString statusText(const InBlock& in) const;                           // 20261014 ZJH 「状态字 0x0005、回显 7」（报错带上，现场对照监视）
    // 20261014 ZJH 隔一个轮询周期：按片睡（≤ 50 ms 一片、不越过截止）；被停返回假
    bool waitPoll(qint64 nDeadlineMs, const std::atomic_bool* pStop) const;

    align::IBvWordIo* m_pIo;                    // 20261014 ZJH 字读写（借用）
    AsmCyclicDef      m_def;                    // 20261014 ZJH 设置
    int               m_nAxes;                  // 20261014 ZJH 实轴根数（3 或 4）
    int               m_nPollMs;                // 20261014 ZJH 轮询周期（ms）
    std::atomic<bool> m_bHaltFailed{false};     // 20261014 ZJH 最近一次置停止位失败了（驱动自述据此报停不住）
};

}   // namespace quartz::assembly
