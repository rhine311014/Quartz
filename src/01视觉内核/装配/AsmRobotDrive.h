#pragma once
// ============================================================================
// 20261012 ZJH Q9a 机械手实轴驱动（设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §1.4、裁定 Q9a-R4 / R6）。
// 3 根实轴 = 控制器 X / Y / Rz（平台 ↔ 控制器的换算在外面那层 AsmStageMotion 里做）。
// 下发：发 MOVE → 应答（≤ 应答时限）是「接了」才算接了（「拒了」说原因、别的说看不懂）→ 等到位：
//   等 DONE（对端主动来的一行；中途来「出错」行就失败；来了之后读一次位姿核对，没到这一笔的目标就改轮询——迟到的上一笔 DONE 不算数）
//   或轮询 GETPOS 到位（某一问没回音不算失败，到截止才按超时报）；核到位拿按小数位取整过的目标（机械手收到的就是它）；
//   总时限 = 调用方给的 nTimeoutMs（单调时钟），读位姿那一问也不超过剩下的。
// 等的时候至多 50 ms 一片看停止旗——**停止旗只停「等」、停不了机械手**（报原因时说清）；**任何一步失败都不重发**（运动命令）。
// 读当前：GETPOS → POS 解析；拿到的是迟到的上一笔「接了」/「到位」行时再问一次（读位姿不改机械手状态，可以重问）。
// 应答窗口里来的别的行（心跳、调试输出、迟到的到位行）一律说看不懂、运动失败（裁定 Q9a-R4；运动通道上机器人程序不要主动发别的行）。
// 只认 IAsmLineIo（01 不含 04）
// ============================================================================
#include "AsmLineIo.h"          // 发一行等一行 / 取一行
#include "AsmMotion.h"          // IAsmAxisDrive
#include "AsmRobotProtocol.h"   // 协议设置与编解码

namespace quartz::assembly {

// 20261031 ZJH 机械手实轴驱动：经文本协议发 MOVE、等 DONE 或轮询位姿到位
class AsmRobotDrive : public IAsmAxisDrive {
public:
    // 20261012 ZJH pIo 借用（组合根保证活得比本对象久）；def 是方案里的协议（组合根已校验）
    AsmRobotDrive(IAsmLineIo* pIo, AsmRobotMotionDef def);

    int axisCount() const override { return 3; }   // 20261012 ZJH X / Y / Rz
    bool moveAxes(const align::AxisVec& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) override;  // 20261031 ZJH 下发 X / Y / Rz 目标并等到位，失败不重发
    bool readAxes(align::AxisVec* pOut, QString* pErr) override;  // 20261031 ZJH 发 GETPOS 读当前位姿（可重问）
    AsmDriveInfo driveInfo() const override;   // 20261014 ZJH Q11a-T1 机械手文本协议、停不住（停止旗只停「等」）

private:
    // 20261012 ZJH 等 DONE（对端主动来的行）到截止时刻；停止旗、出错行、超时各说原因。
    // 20261012 ZJH Q9a 评审 A-I1：到位行没有序号，上一笔迟到的到位行也长这样——来了之后读一次位姿核对，没到这一笔的目标就改轮询到位
    bool waitDone(const align::AxisVec& sent, qint64 nDeadlineMs, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr);
    // 20261012 ZJH 轮询 GETPOS 到位到截止时刻（sent = 机械手收到的目标，按小数位取整过）。
    // 20261012 ZJH Q9a 评审 B-A4：某一问没回音（超时 / 没发成）或拿到迟到的上一笔行不算失败，隔一个周期再问；拒了、看不懂立刻失败
    bool pollInPos(const align::AxisVec& sent, qint64 nDeadlineMs, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr);
    // 20261012 ZJH 读位姿一问的结局：读到 / 没回音（超时或没发成）/ 拿到迟到的上一笔应答或到位行 / 拒了或看不懂（协议配错）
    enum class PosRead { Ok, NoReply, Stale, Bad };
    // 20261012 ZJH 读位姿（GETPOS → POS），nTimeoutMs 是这一问的时限；不是 Ok 时 *pErr 说原因
    PosRead readPos(align::AxisVec* pOut, int nTimeoutMs, QString* pErr, bool* pbTimeout = nullptr);   // 20261013 ZJH Q9b 评审 A-M3：*pbTimeout = 这一问超时

    IAsmLineIo*       m_pIo;   // 20261012 ZJH 文本通道（借用）
    AsmRobotMotionDef m_def;   // 20261012 ZJH 协议
};

}   // namespace quartz::assembly
