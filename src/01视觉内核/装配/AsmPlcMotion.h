#pragma once
// 20261010 ZJH Q1-6 PLC 寄存器运动输出（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.5、§5.7）。
// 四相握手：写目标（B+40..45）→ 请求 1（B+46）→ 等 PLC 置到位 1（B+47）→ 请求 0 → 等到位清 0。
// 20261011 ZJH Q2a-T6 前面加第 0 相（Q1 M1）：到位字残留 1（上一次没清）先等它回 0，等不到报超时、一个字都不写。
// 最后一相保证下一次下发从干净状态起（上一次的到位 1 还没清时不会被误当成这一次到位）。当前轴位读 B+4..9（PLC 维护）。
// 20261011 ZJH Q4-T3 实轴 3 / 4 根：前三根照旧占 X / Y / D 的字；第 4 根（四轴 UVW）当前值 B+48..49、下发目标 B+52..53（扩展字，裁定 Q4-R8）
// 只认 vision::IWordIo（字读写接口，01 不含 04）；接到通信通道的适配器在组合根
#include "AsmMotion.h"
#include "AsmPlcCodec.h"   // 20261106 ZJH 现场简化 P4：kPlcIntExpDefault
#include "IWordIo.h"

namespace quartz::assembly {

// 20261031 ZJH PLC 寄存器运动输出：既当虚拟接口（XYθ）又当实轴驱动，四相握手下发
class AsmPlcMotion : public IAsmMotion, public IAsmAxisDrive {
public:
    // 20261010 ZJH pIo 借用（组合根保证活得比本对象久）；nPollMs 等到位的轮询周期；20261011 ZJH Q4-T3 nAxes 实轴根数（3 或 4）。
    // 20261014 ZJH Q11a-T1（Q4 A-7）：eKind = 接的构型（组合根照实传）；不是 XYθ 时拒虚拟接口。
    // 20261014 ZJH 评审 A-M2：任意轴数的构造构型必填（缺省 XYθ 是失效开放：漏传构型的三轴驱动会照收虚拟接口）；三轴 XYθ 用下面那个构造
    AsmPlcMotion(vision::IWordIo* pIo, int nBase, int nPollMs, int nAxes, align::StageKind eKind);
    // 20261014 ZJH 三轴 XYθ（3 根实轴 = X / Y / D）
    explicit AsmPlcMotion(vision::IWordIo* pIo, int nBase, int nPollMs = 10);
    // 20261106 ZJH 现场简化 P4：整数倍率 ×10^n 的 n（AsmPlcDef::nIntExp；缺省 3）。组合根建好就设、在用之前（不加锁）
    void setIntExp(int nExp) { m_nIntExp = nExp; }

    // ---- IAsmMotion（XYθ：3 根实轴 = X / Y / D；四轴或接的不是 XYθ（20261014 ZJH Q11a-T1）时拒——要经平台换算） ----
    bool moveAbsolute(const align::Axis3& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) override;
    bool currentAxis(align::Axis3* pOut, QString* pErr) override;  // 20261031 ZJH 读 PLC 维护的当前轴位（XYθ 才收）
    AsmDriveInfo driveInfo() const override;   // 20261014 ZJH Q11a-T1 PLC 寄存器、停不住（被停只撤运动请求，PLC 停不停轴由 PLC 程序定）
    // ---- IAsmAxisDrive ----
    int axisCount() const override { return m_nAxes; }
    bool moveAxes(const align::AxisVec& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) override;  // 20261031 ZJH 下发实轴目标，走四相握手等到位（不重发）
    bool readAxes(align::AxisVec* pOut, QString* pErr) override;  // 20261031 ZJH 读当前实轴（B+4 起，四轴多读扩展字）

    // 20261014 ZJH 评审 A-M6：单笔最多读写的字数（三轴 6：目标 / 当前轴位各 6 个字；四轴 46：当前轴位一次读完 B+4..49）——组合根拿它核通道上限
    static int requestWords(int nAxes);

private:
    // 20261010 ZJH 等到位字变成 nWant：到了 true；超时 *pbTimeout = true；停止旗 / 读失败返回 false。
    // 20261014 ZJH 评审 A-M3：两次读之间按片睡（≤ 50 ms 一片、不越过截止），片间看停止旗
    bool waitInPos(quint16 nWant, qint64 nDeadlineMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr);
    bool writeOne(int nOff, quint16 nValue, QString* pErr);   // 写一个字

    vision::IWordIo* m_pIo;      // 字读写（借用）
    int               m_nBase;    // 基址
    int               m_nPollMs;  // 轮询周期
    int               m_nAxes;    // 20261011 ZJH Q4-T3 实轴根数（3 或 4）
    align::StageKind  m_eKind;    // 20261014 ZJH Q11a-T1 接的构型（XYθ 才能当虚拟接口用）
    int               m_nIntExp = kPlcIntExpDefault;   // 20261106 ZJH 现场简化 P4：整数倍率指数
};

}   // namespace quartz::assembly
