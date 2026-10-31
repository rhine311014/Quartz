// 20261010 ZJH Q1-6 仿真平台（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.7、§7）
// 20261011 ZJH Q4-T3：内部存实轴（1–4 根），XYθ 时 3 根实轴 = X / Y / D（设计 docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md §2.2）
#include "AsmSimStage.h"
#include "AsmStageMotion.h"   // 20261014 ZJH Q11a-T1 构型名（拒虚拟接口时点名）
#include "Clock.h"            // foundation::nowUs：耗时与超时
#include <QCoreApplication>   // QCoreApplication::translate
#include <QMutexLocker>
#include <QThread>            // 分片睡
#include <algorithm>          // 20261012 ZJH std::clamp（构造时夹轴数）

namespace quartz::assembly {

namespace {

// 20261011 ZJH Q4-T3 XYθ 轴位 → 3 根实轴
align::AxisVec axesOf(const align::Axis3& a) {
    align::AxisVec v;                                // 20261011 ZJH 新实轴
    v.nCount = 3;                                    // 20261011 ZJH X / Y / D
    v.arrV = {a.dX, a.dY, a.dD, 0.0};                // 20261031 ZJH 前三根取 X / Y / D，第 4 根空着置 0
    return v;  // 20261031 ZJH 交回 3 根实轴
}

}   // namespace

// 20261031 ZJH XYθ 构造：起点按 3 根实轴存，走到率与耗时取方案设置
AsmSimStage::AsmSimStage(const AsmSimDef& def) : m_axes(axesOf(def.axisStart)), m_dGain(def.dGain), m_nDelayMs(def.nDelayMs) {}

// 20261014 ZJH Q11a-T1 任意轴数：构型必填
AsmSimStage::AsmSimStage(const AsmSimDef& def, const align::AxisVec& start, align::StageKind eKind)
    : m_axes(start), m_dGain(def.dGain), m_nDelayMs(def.nDelayMs), m_eKind(eKind) {   // 20261014 ZJH Q11a-T1 记住构型
    // 20261012 ZJH Q4 评审 A-7：根数夹进 1–4——越界的起点会让逐轴插值写出 std::array 的边
    m_axes.nCount = std::clamp(m_axes.nCount, 1, align::kStageAxisMax);
}

// 20261031 ZJH 读前三根实轴当 XYθ 轴位
align::Axis3 AsmSimStage::axis() const {
    QMutexLocker lock(&m_mutex);                                    // 20261010 ZJH 锁
    return align::Axis3{m_axes.arrV[0], m_axes.arrV[1], m_axes.arrV[2]};   // 20261011 ZJH 前三根实轴（XYθ 就是 X / Y / D）
}

// 20261031 ZJH 直接摆到某个 XYθ 轴位（用例造起始偏差）
void AsmSimStage::setAxis(const align::Axis3& axis) {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    m_axes.arrV[0] = axis.dX;      // 20261010 ZJH 直接摆过去（只改前三根）
    m_axes.arrV[1] = axis.dY;      // 20261031 ZJH Y
    m_axes.arrV[2] = axis.dD;      // 20261031 ZJH D（第 4 根不动）
}

// 20261031 ZJH 读全部实轴（锁内拷一份）
align::AxisVec AsmSimStage::axes() const {
    QMutexLocker lock(&m_mutex);   // 20261011 ZJH 锁
    return m_axes;                 // 20261011 ZJH 拷贝
}

// 20261031 ZJH 直接摆到某组实轴，轴数要一样
void AsmSimStage::setAxes(const align::AxisVec& axes) {
    QMutexLocker lock(&m_mutex);                 // 20261011 ZJH 锁
    if (axes.nCount != m_axes.nCount) return;    // 20261011 ZJH 轴数不对：不动（防御；用例造偏差用）
    m_axes = axes;                               // 20261011 ZJH 直接摆过去
}

// 20261031 ZJH 改走到率（1 一步到位，小于 1 欠冲）
void AsmSimStage::setGain(double dGain) {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    m_dGain = dGain;               // 20261010 ZJH 走到率
}

// 20261031 ZJH 改每次运动的模拟耗时
void AsmSimStage::setDelayMs(int nDelayMs) {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    m_nDelayMs = nDelayMs;         // 20261010 ZJH 耗时
}

// 20261031 ZJH 设到位后回调（虚拟场景重画用）
void AsmSimStage::setMovedFn(MovedFn fn) {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    m_fnMoved = std::move(fn);     // 20261010 ZJH 回调
}

// 20261031 ZJH 读下发次数（用例核有没有下发）
int AsmSimStage::moveCount() const {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    return m_nMoves;               // 20261010 ZJH 下发次数
}

// 20261031 ZJH 读实轴根数
int AsmSimStage::axisCount() const {
    QMutexLocker lock(&m_mutex);   // 20261011 ZJH 锁
    return m_axes.nCount;          // 20261011 ZJH 实轴根数
}

// 20261014 ZJH Q11a-T1 驱动自述：停得住（停止旗当场停）
AsmDriveInfo AsmSimStage::driveInfo() const {
    return AsmDriveInfo{QCoreApplication::translate("AsmSimStage", "仿真平台"), true};   // 20261014 ZJH Q11a-T1 被停就不动：停得住
}

// 20261031 ZJH 虚拟接口下发：只有 XYθ 构型收，转成 3 根实轴走 moveAxes
bool AsmSimStage::moveAbsolute(const align::Axis3& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) {
    if (pbTimeout) *pbTimeout = false;   // 20261014 ZJH 先当没超时
    // 20261014 ZJH Q11a-T1（Q4 A-7）：接的不是 XYθ 平台——三根实轴不是虚拟 X / Y / D，直接下发会把虚拟位姿当实轴走；拒、不动
    if (m_eKind != align::StageKind::Xyd) {
        // 20261014 ZJH 点名构型、说要经平台换算
        if (pErr) *pErr = QCoreApplication::translate("AsmSimStage", "仿真平台接的是 %1 平台的实轴：要经平台换算才能当虚拟 XYθ 用").arg(asmStageKindNameOf(m_eKind));
        return false;   // 20261014 ZJH 不动
    }
    // 20261011 ZJH Q4-T3 XYθ：虚拟轴就是 3 根实轴；轴数不是 3 的仿真平台（UVW 四轴）要经平台换算，在 moveAxes 里按轴数不对拒
    return moveAxes(axesOf(target), nTimeoutMs, pStop, pbTimeout, pErr);
}

// 20261031 ZJH 实轴下发：核轴数、按耗时分片等、按走到率插值，到位后锁外调回调
bool AsmSimStage::moveAxes(const align::AxisVec& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) {
    if (pbTimeout) *pbTimeout = false;   // 20261010 ZJH 先当没超时
    int nDelay = 0;                      // 20261010 ZJH 这一次的耗时
    int nAxes = 0;                       // 20261011 ZJH 实轴根数
    {
        QMutexLocker lock(&m_mutex);     // 20261031 ZJH 只在锁里抄设置，睡的时候不持锁
        nDelay = m_nDelayMs;             // 20261031 ZJH 抄下这一次的耗时
        nAxes = m_axes.nCount;           // 20261031 ZJH 抄下实轴根数
    }
    // 20261011 ZJH Q4-T3 轴数不对：拒、不动（四轴平台被当 XYθ 下发、或换算层给错了轴数）
    if (target.nCount != nAxes) {
        // 20261031 ZJH 点名两边各几根
        if (pErr) *pErr = QCoreApplication::translate("AsmSimStage", "仿真平台有 %1 根实轴，下发的目标有 %2 根（轴数不对）").arg(nAxes).arg(target.nCount);
        return false;  // 20261031 ZJH 轴数不对：不动
    }
    // 20261010 ZJH 机构动作比允许的还慢：报超时、不动（真机上就是 PLC 迟迟不报到位）
    if (nDelay > nTimeoutMs) {
        QThread::msleep(static_cast<unsigned long>(nTimeoutMs > 0 ? nTimeoutMs : 0));   // 20261010 ZJH 等满超时（与真机同样耗时）
        if (pbTimeout) *pbTimeout = true;  // 20261031 ZJH 告诉调用方是超时
        if (pErr) *pErr = QCoreApplication::translate("AsmSimStage", "仿真平台 %1 ms 内没到位").arg(nTimeoutMs);  // 20261031 ZJH 原因：多少 ms 内没到位
        return false;                      // 20261031 ZJH 超时：不动
    }
    // 20261010 ZJH 模拟耗时：分片睡，停止旗来了立刻退
    const qint64 nEndUs = foundation::nowUs() + static_cast<qint64>(nDelay) * 1000;
    while (true) {          // 20261031 ZJH 分片睡到耗时满，片间看停止旗
        if (pStop && pStop->load()) {  // 20261031 ZJH 停止旗来了：当场退、不动
            if (pErr) *pErr = QCoreApplication::translate("AsmSimStage", "运动被中止");  // 20261031 ZJH 原因：被中止
            return false;   // 20261010 ZJH 不动
        }
        const qint64 nLeftUs = nEndUs - foundation::nowUs();   // 20261010 ZJH 还剩多久
        if (nLeftUs <= 0) break;                               // 20261010 ZJH 到时间了
        QThread::msleep(static_cast<unsigned long>(qMin<qint64>(5, nLeftUs / 1000 + 1)));   // 20261010 ZJH 最多睡 5 ms 一片
    }
    align::AxisVec now;   // 20261010 ZJH 到位后的实轴
    MovedFn fn;           // 20261010 ZJH 回调（锁外调）
    {
        QMutexLocker lock(&m_mutex);  // 20261031 ZJH 改轴位与计数都在锁里
        // 20261010 ZJH 按走到率走：走到率 1 一步到位；< 1 欠冲（闭环要多走几轮）。20261011 ZJH Q4-T3 逐根实轴插值（UVW 在实轴空间欠冲）
        for (int i = 0; i < m_axes.nCount; ++i) {
            const std::size_t k = static_cast<std::size_t>(i);  // 20261031 ZJH 下标转成无符号，取数组元素
            m_axes.arrV[k] += m_dGain * (target.arrV[k] - m_axes.arrV[k]);  // 20261031 ZJH 向目标走一个走到率的比例
        }
        ++m_nMoves;  // 20261031 ZJH 下发次数加一
        now = m_axes;  // 20261031 ZJH 抄下到位后的实轴，锁外交给回调
        fn = m_fnMoved;  // 20261031 ZJH 抄下回调，锁外调（回调里可能再读轴位）
    }
    if (fn) fn(now);   // 20261010 ZJH 虚拟场景据此重画（到位后、返回前：下一次拍照一定看到新位置）
    return true;       // 20261010 ZJH 到位
}

// 20261031 ZJH 虚拟接口读轴位：只有 XYθ 构型且 3 根实轴才收
bool AsmSimStage::currentAxis(align::Axis3* pOut, QString* pErr) {
    // 20261014 ZJH Q11a-T1（Q4 A-7）：接的不是 XYθ 平台——实轴读数不是虚拟位姿，拒（拍照随之失败，不会拿实轴当位姿用）
    if (m_eKind != align::StageKind::Xyd) {
        // 20261014 ZJH 点名构型、说要经平台换算
        if (pErr) *pErr = QCoreApplication::translate("AsmSimStage", "仿真平台接的是 %1 平台的实轴：要经平台换算才能读虚拟轴位").arg(asmStageKindNameOf(m_eKind));
        return false;   // 20261014 ZJH 读不了
    }
    // 20261011 ZJH Q4-T3 XYθ 才能直接当虚拟轴读；四轴仿真平台要经平台换算
    if (axisCount() != 3) {
        // 20261031 ZJH 点名有几根实轴
        if (pErr) *pErr = QCoreApplication::translate("AsmSimStage", "仿真平台有 %1 根实轴，要经平台换算才能读虚拟轴位").arg(axisCount());
        return false;           // 20261031 ZJH 读不了虚拟轴位
    }
    if (pOut) *pOut = axis();   // 20261010 ZJH 当前轴位
    return true;                // 20261031 ZJH 读成
}

// 20261031 ZJH 读全部实轴（仿真不会失败）
bool AsmSimStage::readAxes(align::AxisVec* pOut, QString* pErr) {
    Q_UNUSED(pErr);              // 20261011 ZJH 仿真平台读实轴不会失败
    if (pOut) *pOut = axes();    // 20261011 ZJH 当前实轴
    return true;                 // 20261031 ZJH 读成
}

}   // namespace quartz::assembly
