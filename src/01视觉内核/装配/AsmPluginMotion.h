#pragma once
// ============================================================================
// 20261014 ZJH Q11b-T3 运动插件实轴驱动（设计 docs/superpowers/specs/2026-10-14-quartz-q11b-motion-plugins-design.md §4，裁定 Q11b-R4 / R5；ADR 0023）。
// 借用一台运动设备（vision::MotionDevice，方案 motion.devices 里的一台，装配器开机时打开），按轴映射用其中几根轴：
//   下发：轴数不对 / 没接设备 / 已在停 / 目标不是有限数 → 不调插件；读状态（故障 → 拒并点名故障码；没就绪 → 拒）→ moveAbs（插件返回前清这几根轴的到位）→
//         按轮询周期读状态（等待按片睡 ≤ 50 ms、不越过截止）：到位 → 成功；故障 → 中止、点名故障码；读状态失败 → 中止；停止旗 → 中止、按中止报；
//         截止 → 中止、按超时报（超时也停轴，同 Q11a 周期交换的口径）。每次中止的结果如实进报错；中止失败时驱动自述临时改报停不住，
//         下一次中止成功或走到位后恢复（裁定 Q11b-R5）。运动命令不重发。
//   20261014 ZJH Q11b 评审：下发被拒时补发一次中止（A-I1：网络型 SDK 应答超时报错时控制器可能已收下；结果不计入「停不住」自述）；
//         途中掉了就绪（掉使能 / 急停只清就绪位时）按故障同口径中止（A-M9）；设备被设备窗口「停止」锁存时当场收手（A-S2，裁定 Q11b-R10）；
//         轴映射项数要在 1..kStageAxisMax 里，超了下发 / 读轴都拒（A-M6）。
//   读当前：readPos（按轴映射），非有限数拒并点名轴。
// 线程：调用方由触发中枢的借用互斥（AsmMotion.h 契约）；设备本身线程安全（MotionAbi.h 约定），设备窗口回读可以同时调
// ============================================================================
#include "AsmMotion.h"      // IAsmAxisDrive
#include "MotionDevice.h"   // 运动设备（03 相机 / 设备模块）
#include <QVector>
#include <atomic>

namespace quartz::assembly {

// 20261031 ZJH 运动插件实轴驱动：借一台运动设备，按轴映射用其中几根轴
class AsmPluginMotion : public IAsmAxisDrive {
public:
    // 20261014 ZJH pDev 借用（组合根保证活得比本对象久：装配器清容器之前先拆组合根）；vecAxisMap 第 k 根实轴用设备的哪根轴
    // （组合根已核在设备轴数内）；nPollMs 轮询周期（ms，至少 1）
    AsmPluginMotion(vision::MotionDevice* pDev, const QVector<int>& vecAxisMap, int nPollMs);
    bool mapOk() const { return m_bMapOk; }   // 20261014 ZJH 评审 A-M6 轴映射项数在 1..kStageAxisMax 里

    int axisCount() const override { return static_cast<int>(m_vecAxisMap.size()); }   // 20261014 ZJH 实轴根数 = 轴映射项数
    bool moveAxes(const align::AxisVec& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) override;  // 20261031 ZJH 下发实轴目标并轮询到位，故障、被停、超时都中止轴
    bool readAxes(align::AxisVec* pOut, QString* pErr) override;                       // 20261031 ZJH 按轴映射读各轴当前位置，非有限数拒
    // 20261014 ZJH 运动插件（品牌）；停得住 = 插件有中止且最近一次中止成功
    AsmDriveInfo driveInfo() const override;

    const QVector<int>& axisMap() const { return m_vecAxisMap; }   // 20261014 ZJH 轴映射（看板、用例）

private:
    bool haltNow(QString* pErr);                                          // 20261014 ZJH 中止这几根轴；结果记进 m_bHaltFailed
    QString haltOutcome(bool bHalted, const QString& strHaltErr) const;   // 20261014 ZJH 「已中止」/「中止也失败：…（运动设备可能还在走）」
    bool waitPoll(qint64 nDeadlineMs, const std::atomic_bool* pStop) const;   // 20261014 ZJH 隔一个轮询周期（按片睡、不越过截止）；被停返回假
    bool mapRefused(QString* pErr) const;   // 20261014 ZJH 评审 A-M6 轴映射项数不对：说清、返回真（不调插件）

    vision::MotionDevice* m_pDev;                 // 20261014 ZJH 运动设备（借用）
    QVector<int>          m_vecAxisMap;           // 20261014 ZJH 第 k 根实轴 → 设备轴号
    int                   m_nPollMs;              // 20261014 ZJH 轮询周期（ms）
    std::atomic<bool>     m_bHaltFailed{false};   // 20261014 ZJH 最近一次中止失败了（驱动自述据此报停不住）
    bool                  m_bMapOk = false;       // 20261014 ZJH 评审 A-M6 轴映射项数合格（构造时定）
};

}   // namespace quartz::assembly
