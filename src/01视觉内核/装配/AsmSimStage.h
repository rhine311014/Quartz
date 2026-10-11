#pragma once
// 20261010 ZJH Q1-6 仿真平台（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.7、§7）。
// 内存里的 XYD 轴位：下发即按走到率走过去（可设耗时模拟机构动作、走到率 < 1 模拟欠冲），到位后调「已移动」回调
//（虚拟场景据此重画各相机的图）。线程安全：工位线程下发，界面读轴位
// 20261011 ZJH Q4-T3：存的是**实轴**（1–4 根），走到率在实轴空间逐轴插值；XYθ 时 3 根实轴 = X / Y / D，数值与原来逐位相同。
// 同时当 IAsmMotion（XYθ 直接用）与 IAsmAxisDrive（UVW / θXY 经 AsmStageMotion 用）
#include "AsmMotion.h"
#include "AssemblyDef.h"   // AsmSimDef
#include <QMutex>
#include <functional>

namespace quartz::assembly {

class AsmSimStage : public IAsmMotion, public IAsmAxisDrive {
public:
    // 20261010 ZJH XYθ：3 根实轴，起点 = def.axisStart
    explicit AsmSimStage(const AsmSimDef& def);
    // 20261011 ZJH Q4-T3 任意轴数：起点 = start（1–4 根；UVW / θXY 由组合根把 def.axisStart 逆解成实轴传进来）
    AsmSimStage(const AsmSimDef& def, const align::AxisVec& start);

    align::Axis3 axis() const;                 // 当前轴位（XYθ 用：前三根实轴）
    void setAxis(const align::Axis3& axis);     // 直接摆到某个轴位（用例造起始偏差；只改前三根）
    align::AxisVec axes() const;                // 20261011 ZJH Q4-T3 当前实轴
    void setAxes(const align::AxisVec& axes);   // 20261011 ZJH Q4-T3 直接摆到某组实轴（轴数要对，不对不动）
    void setGain(double dGain);                // 走到率
    void setDelayMs(int nDelayMs);             // 每次运动的耗时
    // 20261011 ZJH Q4-T3 到位后调（锁外），交实轴（XYθ 时就是 X / Y / D）
    using MovedFn = std::function<void(const align::AxisVec&)>;
    void setMovedFn(MovedFn fn);
    int moveCount() const;                     // 下发次数

    // ---- IAsmMotion（XYθ：实轴 = 虚拟轴；轴数不是 3 时拒——要经平台换算） ----
    bool moveAbsolute(const align::Axis3& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) override;
    bool currentAxis(align::Axis3* pOut, QString* pErr) override;
    // ---- IAsmAxisDrive ----
    int axisCount() const override;
    bool moveAxes(const align::AxisVec& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) override;
    bool readAxes(align::AxisVec* pOut, QString* pErr) override;

private:
    mutable QMutex  m_mutex;     // 保护下面全部
    align::AxisVec  m_axes;      // 20261011 ZJH Q4-T3 当前实轴（原 m_axis）
    double          m_dGain;     // 走到率
    int             m_nDelayMs;  // 耗时
    MovedFn         m_fnMoved;   // 已移动回调
    int             m_nMoves = 0;   // 下发次数
};

}   // namespace quartz::assembly
