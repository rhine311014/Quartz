// 20261010 ZJH Q1-6 仿真平台（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.7、§7）
#include "AsmSimStage.h"
#include "Clock.h"            // foundation::nowUs：耗时与超时
#include <QCoreApplication>   // QCoreApplication::translate
#include <QMutexLocker>
#include <QThread>            // 分片睡

namespace quartz::assembly {

AsmSimStage::AsmSimStage(const AsmSimDef& def) : m_axis(def.axisStart), m_dGain(def.dGain), m_nDelayMs(def.nDelayMs) {}

align::Axis3 AsmSimStage::axis() const {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    return m_axis;                 // 20261010 ZJH 拷贝
}

void AsmSimStage::setAxis(const align::Axis3& axis) {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    m_axis = axis;                 // 20261010 ZJH 直接摆过去
}

void AsmSimStage::setGain(double dGain) {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    m_dGain = dGain;               // 20261010 ZJH 走到率
}

void AsmSimStage::setDelayMs(int nDelayMs) {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    m_nDelayMs = nDelayMs;         // 20261010 ZJH 耗时
}

void AsmSimStage::setMovedFn(MovedFn fn) {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    m_fnMoved = std::move(fn);     // 20261010 ZJH 回调
}

int AsmSimStage::moveCount() const {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    return m_nMoves;               // 20261010 ZJH 下发次数
}

bool AsmSimStage::moveAbsolute(const align::Axis3& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) {
    if (pbTimeout) *pbTimeout = false;   // 20261010 ZJH 先当没超时
    int nDelay = 0;                      // 20261010 ZJH 这一次的耗时
    { QMutexLocker lock(&m_mutex); nDelay = m_nDelayMs; }
    // 20261010 ZJH 机构动作比允许的还慢：报超时、不动（真机上就是 PLC 迟迟不报到位）
    if (nDelay > nTimeoutMs) {
        QThread::msleep(static_cast<unsigned long>(nTimeoutMs > 0 ? nTimeoutMs : 0));   // 20261010 ZJH 等满超时（与真机同样耗时）
        if (pbTimeout) *pbTimeout = true;
        if (pErr) *pErr = QCoreApplication::translate("AsmSimStage", "仿真平台 %1 ms 内没到位").arg(nTimeoutMs);
        return false;
    }
    // 20261010 ZJH 模拟耗时：分片睡，停止旗来了立刻退
    const qint64 nEndUs = foundation::nowUs() + static_cast<qint64>(nDelay) * 1000;
    while (true) {
        if (pStop && pStop->load()) {
            if (pErr) *pErr = QCoreApplication::translate("AsmSimStage", "运动被中止");
            return false;   // 20261010 ZJH 不动
        }
        const qint64 nLeftUs = nEndUs - foundation::nowUs();   // 20261010 ZJH 还剩多久
        if (nLeftUs <= 0) break;                               // 20261010 ZJH 到时间了
        QThread::msleep(static_cast<unsigned long>(qMin<qint64>(5, nLeftUs / 1000 + 1)));   // 20261010 ZJH 最多睡 5 ms 一片
    }
    align::Axis3 now;   // 20261010 ZJH 到位后的轴位
    MovedFn fn;         // 20261010 ZJH 回调（锁外调）
    {
        QMutexLocker lock(&m_mutex);
        // 20261010 ZJH 按走到率走：走到率 1 一步到位；< 1 欠冲（闭环要多走几轮）
        m_axis.dX += m_dGain * (target.dX - m_axis.dX);
        m_axis.dY += m_dGain * (target.dY - m_axis.dY);
        m_axis.dD += m_dGain * (target.dD - m_axis.dD);
        ++m_nMoves;
        now = m_axis;
        fn = m_fnMoved;
    }
    if (fn) fn(now);   // 20261010 ZJH 虚拟场景据此重画（到位后、返回前：下一次拍照一定看到新位置）
    return true;       // 20261010 ZJH 到位
}

bool AsmSimStage::currentAxis(align::Axis3* pOut, QString* pErr) {
    Q_UNUSED(pErr);   // 20261010 ZJH 仿真平台读轴位不会失败
    if (pOut) *pOut = axis();   // 20261010 ZJH 当前轴位
    return true;
}

}   // namespace quartz::assembly
