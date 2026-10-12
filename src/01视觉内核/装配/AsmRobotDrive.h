#pragma once
// ============================================================================
// 20261012 ZJH Q9a 机械手实轴驱动（设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §1.4、裁定 Q9a-R4 / R6）。
// 3 根实轴 = 控制器 X / Y / Rz（平台 ↔ 控制器的换算在外面那层 AsmStageMotion 里做）。
// 下发：发 MOVE → 应答（≤ 应答时限）是「接了」才算接了（「拒了」说原因、别的说看不懂）→ 等到位：
//   等 DONE（对端主动来的一行；中途来「出错」行就失败）或轮询 GETPOS 到位；总时限 = 调用方给的 nTimeoutMs。
// 等的时候至多 50 ms 一片看停止旗——**停止旗只停「等」、停不了机械手**（报原因时说清）；**任何一步失败都不重发**。
// 读当前：GETPOS → POS 解析。只认 IAsmLineIo（01 不含 04）
// ============================================================================
#include "AsmLineIo.h"          // 发一行等一行 / 取一行
#include "AsmMotion.h"          // IAsmAxisDrive
#include "AsmRobotProtocol.h"   // 协议设置与编解码

namespace quartz::assembly {

class AsmRobotDrive : public IAsmAxisDrive {
public:
    // 20261012 ZJH pIo 借用（组合根保证活得比本对象久）；def 是方案里的协议（组合根已校验）
    AsmRobotDrive(IAsmLineIo* pIo, AsmRobotMotionDef def);

    int axisCount() const override { return 3; }   // 20261012 ZJH X / Y / Rz
    bool moveAxes(const align::AxisVec& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) override;
    bool readAxes(align::AxisVec* pOut, QString* pErr) override;

private:
    // 20261012 ZJH 等 DONE（对端主动来的行）到截止时刻；停止旗、出错行、超时各说原因
    bool waitDone(qint64 nDeadlineMs, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr);
    // 20261012 ZJH 轮询 GETPOS 到位到截止时刻
    bool pollInPos(const align::AxisVec& target, qint64 nDeadlineMs, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr);

    IAsmLineIo*       m_pIo;   // 20261012 ZJH 文本通道（借用）
    AsmRobotMotionDef m_def;   // 20261012 ZJH 协议
};

}   // namespace quartz::assembly
