#pragma once
// 20261010 ZJH Q1-6 仿真平台（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.7、§7）。
// 内存里的 XYD 轴位：下发即按走到率走过去（可设耗时模拟机构动作、走到率 < 1 模拟欠冲），到位后调「已移动」回调
//（虚拟场景据此重画各相机的图）。线程安全：工位线程下发，界面读轴位
#include "AsmMotion.h"
#include "AssemblyDef.h"   // AsmSimDef
#include <QMutex>
#include <functional>

namespace quartz::assembly {

class AsmSimStage : public IAsmMotion {
public:
    explicit AsmSimStage(const AsmSimDef& def);

    align::Axis3 axis() const;                 // 当前轴位
    void setAxis(const align::Axis3& axis);     // 直接摆到某个轴位（用例造起始偏差）
    void setGain(double dGain);                // 走到率
    void setDelayMs(int nDelayMs);             // 每次运动的耗时
    using MovedFn = std::function<void(const align::Axis3&)>;
    void setMovedFn(MovedFn fn);               // 到位后调（锁外）
    int moveCount() const;                     // 下发次数

    bool moveAbsolute(const align::Axis3& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) override;
    bool currentAxis(align::Axis3* pOut, QString* pErr) override;

private:
    mutable QMutex m_mutex;     // 保护下面全部
    align::Axis3   m_axis;      // 当前轴位
    double         m_dGain;     // 走到率
    int            m_nDelayMs;  // 耗时
    MovedFn        m_fnMoved;   // 已移动回调
    int            m_nMoves = 0;   // 下发次数
};

}   // namespace quartz::assembly
