#pragma once
// 20261010 ZJH Q1-6 PLC 寄存器运动输出（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.5、§5.7）。
// 四相握手：写目标（B+40..45）→ 请求 1（B+46）→ 等 PLC 置到位 1（B+47）→ 请求 0 → 等到位清 0。
// 20261011 ZJH Q2a-T6 前面加第 0 相（Q1 M1）：到位字残留 1（上一次没清）先等它回 0，等不到报超时、一个字都不写。
// 最后一相保证下一次下发从干净状态起（上一次的到位 1 还没清时不会被误当成这一次到位）。当前轴位读 B+4..9（PLC 维护）。
// 只认 align::IBvWordIo（字读写接口，01 不含 04）；接到通信通道的适配器在组合根
#include "AsmMotion.h"
#include "IBvWordIo.h"

namespace quartz::assembly {

class AsmPlcMotion : public IAsmMotion {
public:
    // 20261010 ZJH pIo 借用（组合根保证活得比本对象久）；nPollMs 等到位的轮询周期
    AsmPlcMotion(align::IBvWordIo* pIo, int nBase, int nPollMs = 10);

    bool moveAbsolute(const align::Axis3& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) override;
    bool currentAxis(align::Axis3* pOut, QString* pErr) override;

private:
    // 20261010 ZJH 等到位字变成 nWant：到了 true；超时 *pbTimeout = true；停止旗 / 读失败返回 false
    bool waitInPos(quint16 nWant, qint64 nDeadlineMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr);
    bool writeOne(int nOff, quint16 nValue, QString* pErr);   // 写一个字

    align::IBvWordIo* m_pIo;      // 字读写（借用）
    int               m_nBase;    // 基址
    int               m_nPollMs;  // 轮询周期
};

}   // namespace quartz::assembly
